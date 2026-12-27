// Native DNS for apps outside the tunnel (owner decision 2026-12-21: bypassed
// apps resolve with the native network's DNS, tunnelled ones with the VPN's).
// urnw_dns redirects a bypassed app's query to urnetworkd's forwarder
// (NativeDnsForwarder), which asks the resolvers this file picks, from the
// daemon's own sockets around the tunnel.
//
// The native resolvers are the ones the machine had before the tunnel pointed
// the system resolver at its own, read from the first source that exists:
//   1. systemd-resolved's uplink list, /run/systemd/resolve/resolv.conf: every
//      link's servers, the tun's among them;
//   2. tier 3's backup of /etc/resolv.conf (Tunnel.cpp kResolvConfBackupPath);
//   3. resolvconf's per-interface files, the tun's excepted (tier 2);
//   4. /etc/resolv.conf itself (no takeover in force).
// The tunnel resolvers are never native. Nor are loopback resolvers (the
// systemd-resolved stub, a dnsmasq at 127.0.1.1): they forward through the
// tunnel. They are asked only when no source names anything else, so an app
// outside the tunnel still resolves, with the tunnel's answer, where the
// machine had nothing but a local forwarder before the tunnel.
//
// Also the two DNS message checks the forwarder needs: whether an answer is
// the reply to the query it forwarded, and the SERVFAIL it returns when no
// native resolver answers, so a lookup fails at once instead of timing out.
//
// Pure C++17, no syscalls beyond inet_pton, so tests/NativeDnsTest.cpp runs it
// anywhere.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <arpa/inet.h>
#include <netinet/in.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace urnw::native_dns {

// At most this many native resolvers are asked, in order, as glibc's MAXNS.
inline constexpr std::size_t kMaxResolvers = 3;

// Tunables for the forwarder. A resolver gets a full slow-cellular round trip
// (very poor: 800 ms +- 300 ms with 8% loss) and a retransmit before the next
// one is asked, and the whole query ends within what a client's own resolver
// waits (glibc's default timeout is 5 s), so the client never retries into a
// query still in flight.
struct Settings {
  int resolverTimeoutMs = 2500;
  int queryTimeoutMs = 5000;
  // In flight at once; more are answered SERVFAIL rather than queued.
  std::size_t maxPendingQueries = 256;
  // TCP connections served at once, and how long one may sit idle.
  std::size_t maxTcpConnections = 16;
  int tcpIdleTimeoutMs = 10000;
  // How long a read of the sources is reused.
  int resolverCacheMs = 5000;
};

// A nameserver value a resolver can be asked at: an IPv4 or IPv6 literal, an
// IPv6 one with an interface zone ("fe80::1%eth0") included.
inline bool IsNameserverAddress(std::string_view value) {
  if (value.empty() || value.size() > 64) return false;
  const std::string text(value.substr(0, value.find('%')));
  in_addr v4{};
  in6_addr v6{};
  if (::inet_pton(AF_INET, text.c_str(), &v4) == 1) return value.find('%') == std::string::npos;
  return ::inet_pton(AF_INET6, text.c_str(), &v6) == 1;
}

// The `nameserver` lines of a resolv.conf, in order. Comments (# or ;) and any
// other option are skipped, as is a value that is not an address.
inline std::vector<std::string> ResolvConfNameservers(std::string_view text) {
  std::vector<std::string> servers;
  std::size_t at = 0;
  while (at < text.size()) {
    std::size_t end = text.find('\n', at);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(at, end - at);
    at = end + 1;
    const std::size_t comment = line.find_first_of("#;");
    if (comment != std::string_view::npos) line = line.substr(0, comment);
    const auto isSpace = [](char c) { return c == ' ' || c == '\t' || c == '\r'; };
    while (!line.empty() && isSpace(line.front())) line.remove_prefix(1);
    constexpr std::string_view kKey = "nameserver";
    if (line.substr(0, kKey.size()) != kKey) continue;
    line.remove_prefix(kKey.size());
    if (line.empty() || !isSpace(line.front())) continue;
    while (!line.empty() && isSpace(line.front())) line.remove_prefix(1);
    std::size_t valueEnd = 0;
    while (valueEnd < line.size() && !isSpace(line[valueEnd])) ++valueEnd;
    const std::string_view value = line.substr(0, valueEnd);
    if (IsNameserverAddress(value)) servers.emplace_back(value);
  }
  return servers;
}

// What the daemon read for this decision; an absent source is nullopt.
struct Sources {
  // /run/systemd/resolve/resolv.conf while systemd-resolved runs.
  std::optional<std::string> resolvedUplinks;
  // Tier 3's backup of the machine's own /etc/resolv.conf.
  std::optional<std::string> resolvConfBackup;
  // resolvconf's per-interface files: (interface name, text).
  std::vector<std::pair<std::string, std::string>> resolvconfInterfaces;
  // /etc/resolv.conf as it reads now.
  std::optional<std::string> resolvConf;
  // The tun, whose resolvconf file is the tunnel's own.
  std::string tunName;
};

// A resolver on this machine (127.0.0.0/8, ::1), which forwards through the
// tunnel while it is up.
inline bool IsLoopbackResolver(std::string_view address) {
  return address.substr(0, 4) == "127." || address == "::1";
}

// The resolvers of the first source that names one (see the file comment),
// at most kMaxResolvers, without the tunnel resolvers, each once; loopback
// resolvers only with `loopback`.
inline std::vector<std::string> NativeResolversOf(const Sources& sources,
                                                  const std::vector<std::string>& tunnelResolvers,
                                                  bool loopback) {
  const auto pick = [&](const std::vector<std::string>& candidates) {
    std::vector<std::string> picked;
    for (const auto& server : candidates) {
      if (IsLoopbackResolver(server) != loopback) continue;
      if (std::find(tunnelResolvers.begin(), tunnelResolvers.end(), server) !=
          tunnelResolvers.end()) {
        continue;
      }
      if (std::find(picked.begin(), picked.end(), server) != picked.end()) continue;
      picked.push_back(server);
      if (picked.size() == kMaxResolvers) break;
    }
    return picked;
  };
  if (sources.resolvedUplinks) {
    auto picked = pick(ResolvConfNameservers(*sources.resolvedUplinks));
    if (!picked.empty()) return picked;
  }
  if (sources.resolvConfBackup) {
    auto picked = pick(ResolvConfNameservers(*sources.resolvConfBackup));
    if (!picked.empty()) return picked;
  }
  std::vector<std::string> interfaces;
  for (const auto& [name, text] : sources.resolvconfInterfaces) {
    if (name == sources.tunName) continue;
    for (auto& server : ResolvConfNameservers(text)) interfaces.push_back(std::move(server));
  }
  if (auto picked = pick(interfaces); !picked.empty()) return picked;
  if (sources.resolvConf) return pick(ResolvConfNameservers(*sources.resolvConf));
  return {};
}

// Every resolver off this machine that the first source with one names, however
// many: none where only a resolver on this machine is told, whose own upstream
// nothing says.
inline std::vector<std::string> OutsideResolvers(const Sources& sources,
                                                 const std::vector<std::string>& tunnelResolvers) {
  const auto pick = [&](const std::string& text) {
    std::vector<std::string> picked;
    for (const auto& server : ResolvConfNameservers(text)) {
      if (IsLoopbackResolver(server) ||
          std::find(tunnelResolvers.begin(), tunnelResolvers.end(), server) !=
              tunnelResolvers.end()) {
        continue;
      }
      picked.push_back(server.substr(0, server.find('%')));
    }
    return picked;
  };
  std::vector<std::string> texts;
  if (sources.resolvedUplinks) texts.push_back(*sources.resolvedUplinks);
  if (sources.resolvConfBackup) texts.push_back(*sources.resolvConfBackup);
  std::string interfaces;
  for (const auto& [name, text] : sources.resolvconfInterfaces) {
    if (name != sources.tunName) interfaces += text + "\n";
  }
  texts.push_back(interfaces);
  if (sources.resolvConf) texts.push_back(*sources.resolvConf);
  for (const auto& text : texts) {
    if (auto picked = pick(text); !picked.empty()) return picked;
  }
  return {};
}

// The native resolvers: the non-loopback ones of the first source that names
// any, else, so an app outside the tunnel still resolves, the loopback ones.
inline std::vector<std::string> NativeResolvers(const Sources& sources,
                                                const std::vector<std::string>& tunnelResolvers) {
  for (const bool loopback : {false, true}) {
    auto picked = NativeResolversOf(sources, tunnelResolvers, loopback);
    if (!picked.empty()) return picked;
  }
  return {};
}

// ---- DNS messages (RFC 1035 4.1) ----

inline constexpr std::size_t kHeaderSize = 12;

// The question section's end, or 0 when the query has no single well-formed
// question (no compression in a question).
inline std::size_t QuestionEnd(std::string_view message) {
  if (message.size() < kHeaderSize) return 0;
  const unsigned qdcount = (static_cast<unsigned char>(message[4]) << 8) |
                           static_cast<unsigned char>(message[5]);
  if (qdcount != 1) return 0;
  std::size_t at = kHeaderSize;
  for (int labels = 0; labels < 128; ++labels) {
    if (at >= message.size()) return 0;
    const auto length = static_cast<unsigned char>(message[at]);
    if (length == 0) {
      at += 1 + 4;  // the root label, then QTYPE and QCLASS
      return at <= message.size() ? at : 0;
    }
    if ((length & 0xc0) != 0) return 0;
    at += 1 + length;
  }
  return 0;
}

// Whether `response` answers `query`: a response (QR set) with the query's id
// and, when the query has one question, the same question.
inline bool ResponseMatches(std::string_view query, std::string_view response) {
  if (query.size() < kHeaderSize || response.size() < kHeaderSize) return false;
  if (query[0] != response[0] || query[1] != response[1]) return false;
  if ((static_cast<unsigned char>(response[2]) & 0x80) == 0) return false;
  const std::size_t end = QuestionEnd(query);
  if (end == 0) return true;
  return response.size() >= end && response.substr(kHeaderSize, end - kHeaderSize) ==
                                        query.substr(kHeaderSize, end - kHeaderSize);
}

// The SERVFAIL reply to `query`: its id, opcode, RD and question, QR and RA
// set, RCODE 2, no records. "" for a message too short to have an id.
inline std::string ServfailFor(std::string_view query) {
  if (query.size() < kHeaderSize) return std::string();
  const std::size_t end = QuestionEnd(query);
  std::string reply(query.substr(0, end == 0 ? kHeaderSize : end));
  const auto flags1 = static_cast<unsigned char>(query[2]);
  reply[2] = static_cast<char>(0x80 | (flags1 & 0x79));  // QR, opcode, RD
  reply[3] = static_cast<char>(0x80 | 0x02);             // RA, SERVFAIL
  reply[4] = 0;
  reply[5] = static_cast<char>(end == 0 ? 0 : 1);
  for (std::size_t i = 6; i < kHeaderSize; ++i) reply[i] = 0;
  return reply;
}

}  // namespace urnw::native_dns
