// The GUI leaves outside the tunnel, the whole process (owner decision
// 2026-12-15, parity P20: "all apps' API calls should not go through the
// tunnel"; on Linux "exempt the whole GUI process").
//
// HOW. The GUI moves itself, at start and before its SDK opens a socket, into
// a scope of its own under its user's systemd manager (GuiScope.cpp):
//
//   user.slice/user-<uid>.slice/user@<uid>.service/urnetwork.slice/
//       urnetwork-gui-<pid>.scope
//
// (a Flatpak GUI keeps the scope flatpak made for it, app-flatpak-
// com.bringyour.network-<n>.scope under app.slice). It then asks urnetworkd,
// over the control socket, for `exempt_gui`. The daemon takes nothing from the
// request: it reads the peer (SO_PEERCRED, the /proc/<pid> directory pinned by
// its start time) and attaches its own four-instruction sock_create program
// (EgressSocketMarker, Tunnel.hpp) to THAT process's cgroup. Every IP socket
// born in the scope from then on carries kEgressMark, which is everything the
// daemon's own sockets carry:
//   * the capture rule (`ip rule not fwmark kEgressMark table 51821`) never
//     sends it into the tunnel's table, so connect() picks the physical route
//     and source address;
//   * urnw_out's rank-1 `meta mark kEgressMark accept` takes it above the DNS
//     floor, the armed name floor, the off-tunnel v6 block and the kill-switch
//     floor, in every state the ruleset has (NftRuleset.cpp);
//   * connect's Linux resolver (egress_resolver_linux.go egressSelfMarked)
//     sees a fresh socket born marked, so the SDK's own lookups go to the
//     physical link's resolvers on marked sockets instead of into the tunnel
//     through systemd-resolved.
//
// WHAT KEEPS IT TO THE GUI. Only sockets born in that one scope are marked.
// Anything the GUI starts outside itself (a browser, a mail client, a file
// manager, GNOME Settings) goes through ExternalLaunch: the desktop portal,
// whose service starts the program in its own cgroup, or `systemd-run --user
// --scope`, which moves itself into a new scope BEFORE it execs the program. A
// systemd unit can never be created inside a scope, so the new scope is never
// below the GUI's and never inherits its program. Neither available: the
// launch is refused (ExternalLaunch.hpp).
//
// Dependency-free: tests/GuiExemptionTest.cpp runs every rule here on any
// machine, and the daemon's handler (ControlServer::HandleExemptGui) only
// gathers the facts these rules decide on.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace urnw::gui_exempt {

// The slice the GUI's scope is created in, beside urnetwork-exclude.slice.
inline constexpr const char* kGuiSlice = "urnetwork.slice";
inline constexpr std::string_view kGuiScopePrefix = "urnetwork-gui-";
inline constexpr std::string_view kScopeSuffix = ".scope";
// flatpak run's scope for this app (flatpak-run.c: "app-flatpak-%s-%d.scope")
inline constexpr std::string_view kFlatpakScopePrefix = "app-flatpak-com.bringyour.network-";

// The unit the GUI asks its systemd user manager for, named by its own pid so
// one GUI can never be pointed at another's scope.
inline std::string GuiScopeUnitName(int64_t pid) {
  return std::string(kGuiScopePrefix) + std::to_string(pid) + std::string(kScopeSuffix);
}

// The user manager's own subtree: "user.slice/user-<uid>.slice/user@<uid>.service".
inline std::string UserManagerCgroupPath(int64_t uid) {
  const std::string id = std::to_string(uid);
  return "user.slice/user-" + id + ".slice/user@" + id + ".service";
}

// Where the scope GuiScopeUnitName(pid) lands for `uid` (as /proc/<pid>/cgroup
// prints it, without the leading slash).
inline std::string GuiScopeCgroupPath(int64_t uid, int64_t pid) {
  return UserManagerCgroupPath(uid) + "/" + kGuiSlice + "/" + GuiScopeUnitName(pid);
}

namespace detail {
inline bool AllDigits(std::string_view s) {
  if (s.empty() || s.size() > 19) return false;
  for (const char c : s) {
    if (c < '0' || '9' < c) return false;
  }
  return true;
}
}  // namespace detail

// The only cgroups the daemon will mark for a peer of `uid` whose pid is `pid`:
//   * its own scope, by exactly that pid (GuiScopeCgroupPath), or
//   * flatpak's scope for this app under the same user's app.slice.
// Never a slice, never another user's tree, never a path with a component
// more or less. The path comes from /proc/<pid>/cgroup, which the kernel
// writes; the match is exact so nothing a process can name itself widens it.
inline bool ScopeAllowed(const std::string& cgroupPath, int64_t uid, int64_t pid) {
  if (uid <= 0 || pid <= 0) return false;
  if (cgroupPath == GuiScopeCgroupPath(uid, pid)) return true;
  const std::string flatpakParent = UserManagerCgroupPath(uid) + "/app.slice/";
  if (cgroupPath.compare(0, flatpakParent.size(), flatpakParent) != 0) return false;
  std::string_view unit(cgroupPath);
  unit.remove_prefix(flatpakParent.size());
  if (unit.compare(0, kFlatpakScopePrefix.size(), kFlatpakScopePrefix) != 0) return false;
  unit.remove_prefix(kFlatpakScopePrefix.size());
  if (unit.size() <= kScopeSuffix.size() ||
      unit.compare(unit.size() - kScopeSuffix.size(), kScopeSuffix.size(), kScopeSuffix) != 0) {
    return false;
  }
  unit.remove_suffix(kScopeSuffix.size());
  return detail::AllDigits(unit);
}

// The GUI's executable as the daemon sees it (/proc/<pid>/exe). The daemon
// knows the ways it is shipped and takes no path from the caller:
//   * the AppImage: its runtime mounts the image at <TMPDIR>/.mount_<id> and
//     runs <mount>/usr/bin/urnetwork-gui (packaging/make-appimage.sh);
//   * the Flatpak: /app/bin/urnetwork-gui, seen through the sandbox's mounts;
//   * a build installed by meson: <prefix>/bin/urnetwork-gui under /usr or
//     /usr/local.
// THIS IS A LABEL, NOT A BOUNDARY, and it says so here so nobody leans on it:
// the AppImage lives in the user's own files and its mount is the user's, so
// a process of the same uid can present any program under that name. What
// bounds the exemption is whose process it is (the tunnel's owner) and where
// it lives (ScopeAllowed); this keeps a stray tool of the owner's from asking
// for an exemption by accident.
inline bool GuiExecutableAllowed(const std::string& exe) {
  if (exe == "/usr/bin/urnetwork-gui" || exe == "/usr/local/bin/urnetwork-gui" ||
      exe == "/app/bin/urnetwork-gui") {
    return true;
  }
  static constexpr std::string_view kAppImageTail = "/usr/bin/urnetwork-gui";
  if (exe.size() <= kAppImageTail.size() || exe.front() != '/') return false;
  if (exe.compare(exe.size() - kAppImageTail.size(), kAppImageTail.size(), kAppImageTail) != 0) {
    return false;
  }
  if (exe.find("/../") != std::string::npos || exe.find("/./") != std::string::npos) return false;
  // the mount directory is the component right before usr/bin
  const std::string mount = exe.substr(0, exe.size() - kAppImageTail.size());
  const size_t slash = mount.rfind('/');
  return mount.compare(slash + 1, 7, ".mount_") == 0 && mount.size() > slash + 8;
}

// Everything the daemon read about the asking process, and the one verdict.
struct Facts {
  int64_t peerUid = -1;    // SO_PEERCRED
  int64_t peerPid = -1;    // SO_PEERCRED
  // The tunnel's owner (ControlServer::tunnelOwnerUid_, kept after the tunnel
  // stops), -1 before any tunnel since the daemon started.
  int64_t ownerUid = -1;
  // Another uid's tunnel or provider is live right now (TunnelOwnedByOtherUid).
  bool otherUidLive = false;
  // /proc/<pid> was opened and its start time matched the one taken at
  // accept(), so every read below is of the process that connected.
  bool sameProcess = false;
  int64_t procRealUid = -1;       // /proc/<pid>/status Uid: real
  int64_t procEffectiveUid = -1;  // /proc/<pid>/status Uid: effective
  std::string exe;                // /proc/<pid>/exe
  std::string cgroupPath;         // /proc/<pid>/cgroup, the unified line
  int64_t cgroupDirUid = -1;      // owner of /sys/fs/cgroup/<cgroupPath>
};

enum class Verdict {
  Allow,
  RefuseRoot,          // a GUI never runs as root, and root needs no exemption asked
  RefuseOtherOwner,    // another uid owns the tunnel: its owner decides what leaves it
  RefuseNotSameProcess,
  RefuseUidMismatch,   // the process is not the peer's uid (setuid, or a passed socket)
  RefuseExecutable,
  RefuseCgroup,
  RefuseCgroupOwner,   // the scope is not in the peer's own delegated tree
};

inline Verdict Decide(const Facts& f) {
  if (f.peerUid <= 0) return Verdict::RefuseRoot;
  // The tunnel owner's, or nobody's yet. Another uid's: never, live or not —
  // the exemption outlives a tunnel stop, and the owner's kill switch is the
  // owner's (the same rule as urnetwork-exclude, TunnelPolicy.hpp).
  if (f.otherUidLive || (0 <= f.ownerUid && f.ownerUid != f.peerUid)) {
    return Verdict::RefuseOtherOwner;
  }
  if (!f.sameProcess) return Verdict::RefuseNotSameProcess;
  if (f.procRealUid != f.peerUid || f.procEffectiveUid != f.peerUid) {
    return Verdict::RefuseUidMismatch;
  }
  if (!GuiExecutableAllowed(f.exe)) return Verdict::RefuseExecutable;
  if (!ScopeAllowed(f.cgroupPath, f.peerUid, f.peerPid)) return Verdict::RefuseCgroup;
  if (f.cgroupDirUid != f.peerUid) return Verdict::RefuseCgroupOwner;
  return Verdict::Allow;
}

inline const char* ToString(Verdict v) {
  switch (v) {
    case Verdict::Allow: return "allowed";
    case Verdict::RefuseRoot: return "root_or_unknown_uid";
    case Verdict::RefuseOtherOwner: return "another_user_owns_the_tunnel";
    case Verdict::RefuseNotSameProcess: return "process_changed";
    case Verdict::RefuseUidMismatch: return "uid_mismatch";
    case Verdict::RefuseExecutable: return "not_the_gui";
    case Verdict::RefuseCgroup: return "not_the_gui_scope";
    case Verdict::RefuseCgroupOwner: return "scope_not_the_users";
  }
  return "refused";
}

// The unified-hierarchy line of /proc/<pid>/cgroup ("0::/<path>"), without the
// leading slash; "" when there is none or it is the root.
inline std::string UnifiedCgroupPath(std::string_view procCgroup) {
  for (size_t at = 0; at < procCgroup.size();) {
    size_t end = procCgroup.find('\n', at);
    if (end == std::string_view::npos) end = procCgroup.size();
    std::string_view line = procCgroup.substr(at, end - at);
    at = end + 1;
    if (line.compare(0, 3, "0::") != 0) continue;
    line.remove_prefix(3);
    while (!line.empty() && line.front() == '/') line.remove_prefix(1);
    while (!line.empty() && (line.back() == '/' || line.back() == '\r')) line.remove_suffix(1);
    return std::string(line);
  }
  return std::string();
}

// "Uid:\t<real>\t<effective>\t<saved>\t<fs>" of /proc/<pid>/status.
inline bool StatusUids(std::string_view status, int64_t* real, int64_t* effective) {
  const size_t at = status.find("\nUid:");
  const size_t start = status.compare(0, 4, "Uid:") == 0 ? 4 : (at == std::string_view::npos
                                                                    ? std::string_view::npos
                                                                    : at + 5);
  if (start == std::string_view::npos) return false;
  int64_t values[2] = {-1, -1};
  size_t pos = start;
  for (int i = 0; i < 2; ++i) {
    while (pos < status.size() && (status[pos] == ' ' || status[pos] == '\t')) ++pos;
    size_t digits = pos;
    while (digits < status.size() && '0' <= status[digits] && status[digits] <= '9') ++digits;
    if (digits == pos || digits - pos > 10) return false;
    values[i] = std::stoll(std::string(status.substr(pos, digits - pos)));
    pos = digits;
  }
  *real = values[0];
  *effective = values[1];
  return true;
}

}  // namespace urnw::gui_exempt
