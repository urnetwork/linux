// NativeDnsForwarder — the native DNS for apps outside the tunnel (owner
// decision 2026-12-21; NativeDns.hpp, "native DNS for apps outside the tunnel"
// in TunnelPolicy.hpp). urnw_dns redirects a bypassed app's query for a local
// stub or a tunnel resolver to this forwarder's loopback port; it asks the
// native resolvers from the daemon's own sockets, which leave around the tunnel
// and every floor, and returns the first answer that matches the query.
//
// One port on 127.0.0.1 and, where loopback has IPv6, [::1], UDP and TCP. The
// ruleset lets only kBypassMark packets reach it (NativeDnsGuardRule), so a
// program in the tunnel cannot resolve around the tunnel through it.
//
// Its own thread: one poll loop for the UDP queries, which tries each native
// resolver in turn within the settings' timeouts and answers SERVFAIL when
// none answers, and one thread per TCP connection up to the settings' cap.
// Start and Stop from one thread; Port and RunsIpv6 from any.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "NativeDns.hpp"

namespace urnw {

class NativeDnsForwarder {
 public:
  // `resolvers` is asked for the native resolvers at most once per the
  // settings' cache time, from the forwarder's thread.
  using ResolversSource = std::function<std::vector<std::string>()>;

  NativeDnsForwarder(native_dns::Settings settings, ResolversSource resolvers);
  ~NativeDnsForwarder();

  NativeDnsForwarder(const NativeDnsForwarder&) = delete;
  NativeDnsForwarder& operator=(const NativeDnsForwarder&) = delete;

  // Binds the port and starts the thread; false (and `error`) when no port
  // could be bound. Idempotent while running.
  bool Start(std::string* error);
  void Stop();

  // The bound port, 0 while stopped.
  uint16_t Port() const { return port_.load(); }
  // Whether [::1] is served too.
  bool RunsIpv6() const { return ipv6_.load(); }

 private:
  struct PendingQuery;

  void Run();
  void HandleUdpQuery(int listenFd);
  void HandleUpstreamReply(PendingQuery& query);
  // Sends to the next native resolver; false when none is left.
  bool SendToNextResolver(PendingQuery& query);
  void Answer(const PendingQuery& query, const std::string& message);
  void AcceptTcp(int listenFd);
  void ServeTcp(int clientFd);
  std::vector<std::string> Resolvers();
  void JoinTcpThreads(bool all);

  const native_dns::Settings settings_;
  const ResolversSource resolversSource_;

  std::atomic<uint16_t> port_{0};
  std::atomic<bool> ipv6_{false};
  std::atomic<bool> stopping_{false};
  int udp4_ = -1;
  int udp6_ = -1;
  int tcp4_ = -1;
  int tcp6_ = -1;
  int wakeRead_ = -1;
  int wakeWrite_ = -1;
  std::thread thread_;

  // The forwarder thread's cache of the native resolvers.
  std::vector<std::string> cachedResolvers_;
  int64_t cachedAtMs_ = -1;
  std::mutex resolversMutex_;

  // TCP connection threads and their client sockets, for Stop.
  std::mutex tcpMutex_;
  struct TcpConnection {
    std::thread thread;
    int fd = -1;
    std::shared_ptr<std::atomic<bool>> done;
  };
  std::vector<TcpConnection> tcpConnections_;
};

}  // namespace urnw
