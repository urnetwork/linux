// SPDX-License-Identifier: MPL-2.0
#include "daemon/NativeDnsForwarder.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <list>
#include <utility>

#include "daemon/DaemonLog.hpp"

namespace urnw {
namespace {

constexpr int kBindAttempts = 8;
constexpr std::size_t kMaxMessage = 65535;

int64_t NowMs() {
  timespec ts{};
  ::clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<int64_t>(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}

void CloseFd(int& fd) {
  if (fd >= 0) ::close(fd);
  fd = -1;
}

// A resolver's address on port 53; false for a value that is not a numeric
// address (a zone is resolved to its interface).
bool ResolverAddress(const std::string& resolver, sockaddr_storage* address, socklen_t* length) {
  addrinfo hints{};
  hints.ai_flags = AI_NUMERICHOST | AI_NUMERICSERV;
  hints.ai_socktype = SOCK_DGRAM;
  addrinfo* found = nullptr;
  if (::getaddrinfo(resolver.c_str(), "53", &hints, &found) != 0 || found == nullptr) return false;
  std::memcpy(address, found->ai_addr, found->ai_addrlen);
  *length = found->ai_addrlen;
  ::freeaddrinfo(found);
  return true;
}

// A loopback listener on `port` (0 picks one); -1 and errno on failure.
int Listen(int family, int type, uint16_t port) {
  const int fd = ::socket(family, type | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
  if (fd < 0) return -1;
  const int on = 1;
  if (type == SOCK_STREAM) ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
  int rc = -1;
  if (family == AF_INET) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    rc = ::bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address));
  } else {
    ::setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &on, sizeof(on));
    sockaddr_in6 address{};
    address.sin6_family = AF_INET6;
    address.sin6_port = htons(port);
    address.sin6_addr = in6addr_loopback;
    rc = ::bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address));
  }
  if (rc == 0 && type == SOCK_STREAM) rc = ::listen(fd, 32);
  if (rc != 0) {
    const int saved = errno;
    ::close(fd);
    errno = saved;
    return -1;
  }
  return fd;
}

uint16_t BoundPort(int fd) {
  sockaddr_storage address{};
  socklen_t length = sizeof(address);
  if (::getsockname(fd, reinterpret_cast<sockaddr*>(&address), &length) != 0) return 0;
  if (address.ss_family == AF_INET) {
    return ntohs(reinterpret_cast<sockaddr_in*>(&address)->sin_port);
  }
  return ntohs(reinterpret_cast<sockaddr_in6*>(&address)->sin6_port);
}

// Reads or writes exactly `size` bytes on a socket with send and receive
// timeouts; false on a timeout, an error or the peer's close.
bool ReadFully(int fd, char* data, std::size_t size) {
  while (size != 0) {
    const ssize_t n = ::recv(fd, data, size, 0);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    data += n;
    size -= static_cast<std::size_t>(n);
  }
  return true;
}

bool WriteFully(int fd, const char* data, std::size_t size) {
  while (size != 0) {
    const ssize_t n = ::send(fd, data, size, MSG_NOSIGNAL);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    data += n;
    size -= static_cast<std::size_t>(n);
  }
  return true;
}

void SetTimeouts(int fd, int timeoutMs) {
  timeval tv{};
  tv.tv_sec = timeoutMs / 1000;
  tv.tv_usec = (timeoutMs % 1000) * 1000;
  ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
}

// One DNS message over TCP (RFC 1035 4.2.2, a two-byte length first).
bool ReadTcpMessage(int fd, std::string* message) {
  unsigned char prefix[2];
  if (!ReadFully(fd, reinterpret_cast<char*>(prefix), sizeof(prefix))) return false;
  const std::size_t size = (static_cast<std::size_t>(prefix[0]) << 8) | prefix[1];
  if (size < native_dns::kHeaderSize) return false;
  message->assign(size, '\0');
  return ReadFully(fd, message->data(), size);
}

bool WriteTcpMessage(int fd, const std::string& message) {
  if (message.size() > kMaxMessage) return false;
  std::string framed;
  framed.reserve(message.size() + 2);
  framed.push_back(static_cast<char>((message.size() >> 8) & 0xff));
  framed.push_back(static_cast<char>(message.size() & 0xff));
  framed += message;
  return WriteFully(fd, framed.data(), framed.size());
}

// A TCP connection to a resolver, made within `timeoutMs`; -1 on failure.
int ConnectTcp(const std::string& resolver, int timeoutMs) {
  sockaddr_storage address{};
  socklen_t length = 0;
  if (!ResolverAddress(resolver, &address, &length)) return -1;
  const int fd = ::socket(address.ss_family, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
  if (fd < 0) return -1;
  if (::connect(fd, reinterpret_cast<sockaddr*>(&address), length) != 0 &&
      errno != EINPROGRESS) {
    ::close(fd);
    return -1;
  }
  pollfd waitFor{fd, POLLOUT, 0};
  int error = 0;
  socklen_t errorLength = sizeof(error);
  if (::poll(&waitFor, 1, timeoutMs) != 1 ||
      ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &errorLength) != 0 || error != 0) {
    ::close(fd);
    return -1;
  }
  ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) & ~O_NONBLOCK);
  SetTimeouts(fd, timeoutMs);
  return fd;
}

}  // namespace

// A UDP query in flight: who asked, what, and which resolver it waits on.
struct NativeDnsForwarder::PendingQuery {
  int listenFd = -1;
  sockaddr_storage client{};
  socklen_t clientLength = 0;
  std::string query;
  std::vector<std::string> resolvers;
  std::size_t next = 0;
  int upstreamFd = -1;
  int64_t resolverDeadlineMs = 0;
  int64_t queryDeadlineMs = 0;
};

NativeDnsForwarder::NativeDnsForwarder(native_dns::Settings settings, ResolversSource resolvers)
    : settings_(settings), resolversSource_(std::move(resolvers)) {}

NativeDnsForwarder::~NativeDnsForwarder() { Stop(); }

bool NativeDnsForwarder::Start(std::string* error) {
  if (thread_.joinable()) return true;
  int wake[2];
  if (::pipe2(wake, O_CLOEXEC | O_NONBLOCK) != 0) {
    if (error != nullptr) *error = std::string("pipe: ") + std::strerror(errno);
    return false;
  }
  wakeRead_ = wake[0];
  wakeWrite_ = wake[1];
  // One port for both transports and both families: a port another program
  // holds for TCP or [::1] makes the attempt start over on a new one.
  for (int attempt = 0; attempt < kBindAttempts && port_.load() == 0; ++attempt) {
    udp4_ = Listen(AF_INET, SOCK_DGRAM, 0);
    const uint16_t port = udp4_ >= 0 ? BoundPort(udp4_) : 0;
    if (port == 0) break;
    tcp4_ = Listen(AF_INET, SOCK_STREAM, port);
    if (tcp4_ < 0) {
      CloseFd(udp4_);
      continue;
    }
    udp6_ = Listen(AF_INET6, SOCK_DGRAM, port);
    const int udp6Error = errno;
    tcp6_ = udp6_ >= 0 ? Listen(AF_INET6, SOCK_STREAM, port) : -1;
    const int tcp6Error = errno;
    if (udp6_ < 0 || tcp6_ < 0) {
      const bool taken = (udp6_ < 0 && udp6Error == EADDRINUSE) ||
                         (udp6_ >= 0 && tcp6_ < 0 && tcp6Error == EADDRINUSE);
      CloseFd(udp6_);
      CloseFd(tcp6_);
      if (taken) {
        CloseFd(udp4_);
        CloseFd(tcp4_);
        continue;
      }
    }
    ipv6_.store(udp6_ >= 0 && tcp6_ >= 0);
    port_.store(port);
  }
  if (port_.load() == 0) {
    if (error != nullptr) *error = std::string("no loopback port: ") + std::strerror(errno);
    CloseFd(udp4_);
    CloseFd(tcp4_);
    CloseFd(wakeRead_);
    CloseFd(wakeWrite_);
    return false;
  }
  stopping_.store(false);
  thread_ = std::thread([this] { Run(); });
  DaemonLogf("[dns] native DNS forwarder on 127.0.0.1:%u%s\n", static_cast<unsigned>(port_.load()),
             ipv6_.load() ? " and [::1]" : "");
  return true;
}

void NativeDnsForwarder::Stop() {
  if (!thread_.joinable()) return;
  stopping_.store(true);
  const char wake = 1;
  (void)!::write(wakeWrite_, &wake, 1);
  thread_.join();
  JoinTcpThreads(/*all=*/true);
  CloseFd(udp4_);
  CloseFd(udp6_);
  CloseFd(tcp4_);
  CloseFd(tcp6_);
  CloseFd(wakeRead_);
  CloseFd(wakeWrite_);
  port_.store(0);
  ipv6_.store(false);
}

std::vector<std::string> NativeDnsForwarder::Resolvers() {
  std::scoped_lock lock(resolversMutex_);
  const int64_t now = NowMs();
  if (cachedAtMs_ < 0 || now - cachedAtMs_ >= settings_.resolverCacheMs) {
    cachedResolvers_ = resolversSource_ ? resolversSource_() : std::vector<std::string>();
    cachedAtMs_ = now;
  }
  return cachedResolvers_;
}

void NativeDnsForwarder::Run() {
  std::list<PendingQuery> pending;
  std::vector<pollfd> fds;
  while (!stopping_.load()) {
    fds.clear();
    fds.push_back({wakeRead_, POLLIN, 0});
    for (const int fd : {udp4_, udp6_, tcp4_, tcp6_}) {
      if (fd >= 0) fds.push_back({fd, POLLIN, 0});
    }
    const std::size_t listeners = fds.size();
    int64_t nextDeadline = -1;
    for (const auto& query : pending) {
      fds.push_back({query.upstreamFd, POLLIN, 0});
      if (nextDeadline < 0 || query.resolverDeadlineMs < nextDeadline) {
        nextDeadline = query.resolverDeadlineMs;
      }
    }
    const int timeoutMs =
        nextDeadline < 0 ? -1 : static_cast<int>(std::max<int64_t>(0, nextDeadline - NowMs()));
    const int ready = ::poll(fds.data(), fds.size(), timeoutMs);
    if (ready < 0 && errno != EINTR) {
      DaemonLogf("[dns] native DNS forwarder poll failed: %s\n", std::strerror(errno));
      break;
    }
    if (stopping_.load()) break;

    // Upstream replies first, matched to their queries by position.
    auto it = pending.begin();
    for (std::size_t i = listeners; i < fds.size() && it != pending.end(); ++i) {
      auto current = it++;
      if ((fds[i].revents & (POLLIN | POLLERR | POLLHUP)) == 0) continue;
      HandleUpstreamReply(*current);
      if (current->upstreamFd < 0) pending.erase(current);
    }
    // Deadlines: the next resolver, or SERVFAIL once the query is out of time.
    const int64_t now = NowMs();
    for (auto query = pending.begin(); query != pending.end();) {
      if (now < query->resolverDeadlineMs) {
        ++query;
        continue;
      }
      if (now < query->queryDeadlineMs && SendToNextResolver(*query)) {
        ++query;
        continue;
      }
      Answer(*query, native_dns::ServfailFor(query->query));
      CloseFd(query->upstreamFd);
      query = pending.erase(query);
    }
    // New queries and connections.
    for (std::size_t i = 1; i < listeners; ++i) {
      if ((fds[i].revents & POLLIN) == 0) continue;
      if (fds[i].fd == tcp4_ || fds[i].fd == tcp6_) {
        AcceptTcp(fds[i].fd);
        continue;
      }
      // Drain what arrived on this socket, a datagram per query.
      for (int burst = 0; burst < 64; ++burst) {
        PendingQuery query;
        query.listenFd = fds[i].fd;
        query.clientLength = sizeof(query.client);
        std::string buffer(kMaxMessage, '\0');
        const ssize_t n = ::recvfrom(fds[i].fd, buffer.data(), buffer.size(), 0,
                                     reinterpret_cast<sockaddr*>(&query.client),
                                     &query.clientLength);
        if (n < 0) break;
        if (static_cast<std::size_t>(n) < native_dns::kHeaderSize) continue;
        buffer.resize(static_cast<std::size_t>(n));
        query.query = std::move(buffer);
        if (pending.size() >= settings_.maxPendingQueries) {
          Answer(query, native_dns::ServfailFor(query.query));
          continue;
        }
        query.resolvers = Resolvers();
        query.queryDeadlineMs = NowMs() + settings_.queryTimeoutMs;
        if (!SendToNextResolver(query)) {
          Answer(query, native_dns::ServfailFor(query.query));
          continue;
        }
        pending.push_back(std::move(query));
      }
    }
    if (fds[0].revents & POLLIN) {
      char drain[16];
      while (::read(wakeRead_, drain, sizeof(drain)) > 0) {
      }
    }
  }
  for (auto& query : pending) CloseFd(query.upstreamFd);
}

bool NativeDnsForwarder::SendToNextResolver(PendingQuery& query) {
  CloseFd(query.upstreamFd);
  while (query.next < query.resolvers.size()) {
    const std::string& resolver = query.resolvers[query.next++];
    sockaddr_storage address{};
    socklen_t length = 0;
    if (!ResolverAddress(resolver, &address, &length)) continue;
    const int fd = ::socket(address.ss_family, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) continue;
    if (::connect(fd, reinterpret_cast<sockaddr*>(&address), length) != 0 ||
        ::send(fd, query.query.data(), query.query.size(), 0) < 0) {
      ::close(fd);
      continue;
    }
    query.upstreamFd = fd;
    query.resolverDeadlineMs =
        std::min(NowMs() + settings_.resolverTimeoutMs, query.queryDeadlineMs);
    return true;
  }
  return false;
}

void NativeDnsForwarder::HandleUpstreamReply(PendingQuery& query) {
  std::string reply(kMaxMessage, '\0');
  const ssize_t n = ::recv(query.upstreamFd, reply.data(), reply.size(), 0);
  if (n < 0) {
    // ICMP unreachable and the like: the next resolver at once.
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return;
    if (!SendToNextResolver(query)) {
      Answer(query, native_dns::ServfailFor(query.query));
      CloseFd(query.upstreamFd);
    }
    return;
  }
  reply.resize(static_cast<std::size_t>(n));
  // Anything but the reply to this query (a stray datagram) is ignored, and
  // the query keeps waiting for its own.
  if (!native_dns::ResponseMatches(query.query, reply)) return;
  Answer(query, reply);
  CloseFd(query.upstreamFd);
}

void NativeDnsForwarder::Answer(const PendingQuery& query, const std::string& message) {
  if (message.empty()) return;
  ::sendto(query.listenFd, message.data(), message.size(), 0,
           reinterpret_cast<const sockaddr*>(&query.client), query.clientLength);
}

void NativeDnsForwarder::AcceptTcp(int listenFd) {
  JoinTcpThreads(/*all=*/false);
  for (int burst = 0; burst < 16; ++burst) {
    const int clientFd = ::accept4(listenFd, nullptr, nullptr, SOCK_CLOEXEC);
    if (clientFd < 0) return;
    std::scoped_lock lock(tcpMutex_);
    if (tcpConnections_.size() >= settings_.maxTcpConnections) {
      ::close(clientFd);
      continue;
    }
    SetTimeouts(clientFd, settings_.tcpIdleTimeoutMs);
    TcpConnection connection;
    connection.fd = clientFd;
    connection.done = std::make_shared<std::atomic<bool>>(false);
    auto done = connection.done;
    connection.thread = std::thread([this, clientFd, done] {
      ServeTcp(clientFd);
      done->store(true);
    });
    tcpConnections_.push_back(std::move(connection));
  }
}

void NativeDnsForwarder::ServeTcp(int clientFd) {
  std::string query;
  while (!stopping_.load() && ReadTcpMessage(clientFd, &query)) {
    std::string answer;
    const int64_t deadline = NowMs() + settings_.queryTimeoutMs;
    for (const auto& resolver : Resolvers()) {
      const int64_t left = deadline - NowMs();
      if (left <= 0 || stopping_.load()) break;
      const int upstream =
          ConnectTcp(resolver, static_cast<int>(std::min<int64_t>(left, settings_.resolverTimeoutMs)));
      if (upstream < 0) continue;
      std::string reply;
      const bool answered = WriteTcpMessage(upstream, query) && ReadTcpMessage(upstream, &reply) &&
                            native_dns::ResponseMatches(query, reply);
      ::close(upstream);
      if (answered) {
        answer = std::move(reply);
        break;
      }
    }
    if (answer.empty()) answer = native_dns::ServfailFor(query);
    if (!WriteTcpMessage(clientFd, answer)) break;
  }
}

void NativeDnsForwarder::JoinTcpThreads(bool all) {
  std::vector<TcpConnection> finished;
  {
    std::scoped_lock lock(tcpMutex_);
    for (auto connection = tcpConnections_.begin(); connection != tcpConnections_.end();) {
      if (all) ::shutdown(connection->fd, SHUT_RDWR);
      if (all || connection->done->load()) {
        finished.push_back(std::move(*connection));
        connection = tcpConnections_.erase(connection);
      } else {
        ++connection;
      }
    }
  }
  for (auto& connection : finished) {
    if (connection.thread.joinable()) connection.thread.join();
    ::close(connection.fd);
  }
}

}  // namespace urnw
