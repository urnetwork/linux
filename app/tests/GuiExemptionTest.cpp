// The GUI's exemption from the tunnel (src/GuiExemption.hpp; parity P20): which
// peer the daemon marks and which it refuses, and the wiring of the daemon's
// handler, the control client and the GUI's startup. The every-mode firewall
// side is LocalRoutesMatrix_TheGuisOwnTrafficLeavesInEveryMode.
// SPDX-License-Identifier: MPL-2.0
#include "ControlProtocol.hpp"
#include "GuiExemption.hpp"
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

namespace ge = urnw::gui_exempt;
namespace wiring = urnw::testing::wiring;

namespace {

constexpr int64_t kUid = 1000;
constexpr int64_t kPid = 4242;

ge::Facts Good() {
  ge::Facts f;
  f.peerUid = kUid;
  f.peerPid = kPid;
  f.ownerUid = kUid;
  f.otherUidLive = false;
  f.sameProcess = true;
  f.procRealUid = kUid;
  f.procEffectiveUid = kUid;
  f.exe = "/tmp/.mount_URnetwAbC123/usr/bin/urnetwork-gui";
  f.cgroupPath = ge::GuiScopeCgroupPath(kUid, kPid);
  f.cgroupDirUid = kUid;
  return f;
}

}  // namespace

UR_TEST(GuiExemption_TheScopeIsNamedByThePid) {
  UR_EXPECT_TRUE(std::string("urnetwork-gui-4242.scope") == ge::GuiScopeUnitName(kPid));
  UR_EXPECT_TRUE(std::string("user.slice/user-1000.slice/user@1000.service/urnetwork.slice/"
                           "urnetwork-gui-4242.scope") ==
               ge::GuiScopeCgroupPath(kUid, kPid));
}

UR_TEST(GuiExemption_OnlyThePeersOwnScope) {
  UR_EXPECT_TRUE(ge::ScopeAllowed(ge::GuiScopeCgroupPath(kUid, kPid), kUid, kPid));
  // another pid's scope, another user's, the slice itself, a child, a session
  UR_EXPECT_FALSE(ge::ScopeAllowed(ge::GuiScopeCgroupPath(kUid, kPid + 1), kUid, kPid));
  UR_EXPECT_FALSE(ge::ScopeAllowed(ge::GuiScopeCgroupPath(1001, kPid), kUid, kPid));
  UR_EXPECT_FALSE(ge::ScopeAllowed(
      "user.slice/user-1000.slice/user@1000.service/urnetwork.slice", kUid, kPid));
  UR_EXPECT_FALSE(ge::ScopeAllowed(ge::GuiScopeCgroupPath(kUid, kPid) + "/child", kUid, kPid));
  UR_EXPECT_FALSE(ge::ScopeAllowed("user.slice/user-1000.slice/session-2.scope", kUid, kPid));
  UR_EXPECT_FALSE(ge::ScopeAllowed(
      "user.slice/user-1000.slice/user@1000.service/urnetwork.slice/urnetwork-exclude.slice", kUid,
      kPid));
  UR_EXPECT_FALSE(ge::ScopeAllowed("system.slice/urnetworkd.service", kUid, kPid));
  UR_EXPECT_FALSE(ge::ScopeAllowed("", kUid, kPid));
  UR_EXPECT_FALSE(ge::ScopeAllowed(ge::GuiScopeCgroupPath(0, kPid), 0, kPid));
  // flatpak's scope for this app, digits only, under the same user's app.slice
  const std::string flatpak = "user.slice/user-1000.slice/user@1000.service/app.slice/"
                              "app-flatpak-com.bringyour.network-31337.scope";
  UR_EXPECT_TRUE(ge::ScopeAllowed(flatpak, kUid, kPid));
  UR_EXPECT_FALSE(ge::ScopeAllowed(flatpak, 1001, kPid));
  UR_EXPECT_FALSE(ge::ScopeAllowed("user.slice/user-1000.slice/user@1000.service/app.slice/"
                                   "app-flatpak-org.example.browser-31337.scope",
                                   kUid, kPid));
  UR_EXPECT_FALSE(ge::ScopeAllowed("user.slice/user-1000.slice/user@1000.service/app.slice/"
                                   "app-flatpak-com.bringyour.network-31x37.scope",
                                   kUid, kPid));
  UR_EXPECT_FALSE(ge::ScopeAllowed("user.slice/user-1000.slice/user@1000.service/app.slice/"
                                   "app-flatpak-com.bringyour.network-.scope",
                                   kUid, kPid));
  UR_EXPECT_FALSE(ge::ScopeAllowed(flatpak + "/sub", kUid, kPid));
}

UR_TEST(GuiExemption_TheExecutableIsTheGuis) {
  UR_EXPECT_TRUE(ge::GuiExecutableAllowed("/usr/bin/urnetwork-gui"));
  UR_EXPECT_TRUE(ge::GuiExecutableAllowed("/usr/local/bin/urnetwork-gui"));
  UR_EXPECT_TRUE(ge::GuiExecutableAllowed("/app/bin/urnetwork-gui"));
  UR_EXPECT_TRUE(ge::GuiExecutableAllowed("/tmp/.mount_URnetwAbC123/usr/bin/urnetwork-gui"));
  UR_EXPECT_TRUE(
      ge::GuiExecutableAllowed("/home/u/tmp/.mount_URnetwX9/usr/bin/urnetwork-gui"));
  UR_EXPECT_FALSE(ge::GuiExecutableAllowed("/usr/bin/firefox"));
  UR_EXPECT_FALSE(ge::GuiExecutableAllowed("/home/u/bin/urnetwork-gui"));
  UR_EXPECT_FALSE(ge::GuiExecutableAllowed("/tmp/x/usr/bin/urnetwork-gui"));
  UR_EXPECT_FALSE(ge::GuiExecutableAllowed("/tmp/.mount_/usr/bin/urnetwork-gui"));
  UR_EXPECT_FALSE(ge::GuiExecutableAllowed("/tmp/.mount_a/../usr/bin/urnetwork-gui"));
  UR_EXPECT_FALSE(ge::GuiExecutableAllowed("usr/bin/urnetwork-gui"));
  UR_EXPECT_FALSE(ge::GuiExecutableAllowed("/usr/bin/urnetwork-gui (deleted)"));
  UR_EXPECT_FALSE(ge::GuiExecutableAllowed(""));
}

UR_TEST(GuiExemption_TheVerdict) {
  UR_EXPECT_TRUE(ge::Decide(Good()) == ge::Verdict::Allow);
  {  // nobody has owned a tunnel since the daemon started
    ge::Facts f = Good();
    f.ownerUid = -1;
    UR_EXPECT_TRUE(ge::Decide(f) == ge::Verdict::Allow);
  }
  {  // root
    ge::Facts f = Good();
    f.peerUid = 0;
    UR_EXPECT_TRUE(ge::Decide(f) == ge::Verdict::RefuseRoot);
  }
  {  // another uid's tunnel, live or stopped
    ge::Facts f = Good();
    f.ownerUid = 1001;
    UR_EXPECT_TRUE(ge::Decide(f) == ge::Verdict::RefuseOtherOwner);
    f.ownerUid = -1;
    f.otherUidLive = true;
    UR_EXPECT_TRUE(ge::Decide(f) == ge::Verdict::RefuseOtherOwner);
  }
  {  // the pid was reused, or the process went away mid-read
    ge::Facts f = Good();
    f.sameProcess = false;
    UR_EXPECT_TRUE(ge::Decide(f) == ge::Verdict::RefuseNotSameProcess);
  }
  {  // a setuid program, or a socket passed to another user's process
    ge::Facts f = Good();
    f.procEffectiveUid = 0;
    UR_EXPECT_TRUE(ge::Decide(f) == ge::Verdict::RefuseUidMismatch);
    f = Good();
    f.procRealUid = 1001;
    UR_EXPECT_TRUE(ge::Decide(f) == ge::Verdict::RefuseUidMismatch);
  }
  {  // not the GUI's program
    ge::Facts f = Good();
    f.exe = "/usr/bin/curl";
    UR_EXPECT_TRUE(ge::Decide(f) == ge::Verdict::RefuseExecutable);
  }
  {  // still in its session, or in a scope named for another pid
    ge::Facts f = Good();
    f.cgroupPath = "user.slice/user-1000.slice/session-2.scope";
    UR_EXPECT_TRUE(ge::Decide(f) == ge::Verdict::RefuseCgroup);
    f.cgroupPath = ge::GuiScopeCgroupPath(kUid, 1);
    UR_EXPECT_TRUE(ge::Decide(f) == ge::Verdict::RefuseCgroup);
  }
  {  // a directory that is not in the user's own delegated tree
    ge::Facts f = Good();
    f.cgroupDirUid = 0;
    UR_EXPECT_TRUE(ge::Decide(f) == ge::Verdict::RefuseCgroupOwner);
  }
}

UR_TEST(GuiExemption_ProcReaders) {
  UR_EXPECT_TRUE(std::string("user.slice/user-1000.slice/user@1000.service/urnetwork.slice/"
                           "urnetwork-gui-4242.scope") ==
               ge::UnifiedCgroupPath("0::/user.slice/user-1000.slice/user@1000.service/"
                                     "urnetwork.slice/urnetwork-gui-4242.scope\n"));
  // a hybrid host lists v1 hierarchies first
  UR_EXPECT_TRUE(std::string("a/b.scope") ==
               ge::UnifiedCgroupPath("12:cpu:/x\n1:name=systemd:/y\n0::/a/b.scope\n"));
  UR_EXPECT_TRUE(std::string() == ge::UnifiedCgroupPath("0::/\n"));
  UR_EXPECT_TRUE(std::string() == ge::UnifiedCgroupPath("1:name=systemd:/y\n"));
  int64_t real = -1;
  int64_t effective = -1;
  UR_EXPECT_TRUE(ge::StatusUids("Name:\turnetwork-gui\nUid:\t1000\t1001\t1000\t1000\nGid:\t1\n",
                                &real, &effective));
  UR_EXPECT_EQ(int64_t{1000}, real);
  UR_EXPECT_EQ(int64_t{1001}, effective);
  UR_EXPECT_FALSE(ge::StatusUids("Name:\tx\n", &real, &effective));
}

UR_TEST(GuiExemption_TheVerbIsAdditiveAndNeverInteractive) {
  UR_EXPECT_TRUE(urnw::ctl::VerbFromString("exempt_gui") == urnw::ctl::Verb::ExemptGui);
  UR_EXPECT_TRUE(std::string("exempt_gui") == std::string(urnw::ctl::ToString(urnw::ctl::Verb::ExemptGui)));
  UR_EXPECT_FALSE(urnw::ctl::VerbWantsInteraction(urnw::ctl::Verb::ExemptGui, false));
  // what Connect costs, never the take-over action
  UR_EXPECT_TRUE(std::string(urnw::ctl::kActionControlTunnel) ==
               std::string(urnw::ctl::ActionIdForVerb(urnw::ctl::Verb::ExemptGui, false, true)));
  UR_EXPECT_TRUE(std::string(urnw::ctl::kActionControlTunnel) ==
               std::string(urnw::ctl::ActionIdForVerb(urnw::ctl::Verb::ExemptGui, false, false)));
}

// The daemon reads everything from the peer and nothing from the request, pins
// the process before reading it, and keeps the exemption only while the
// session that asked is open and its uid owns the tunnel.
UR_TEST(GuiExemption_TheDaemonsHandler) {
  const std::string code = wiring::ReadCode("daemon/ControlServer.cpp");
  const std::string handler =
      wiring::FunctionBody(code, "nlohmann::json ControlServer::HandleExemptGui(");
  UR_EXPECT_TRUE(!handler.empty());
  UR_EXPECT_FALSE(wiring::Contains(handler, "request"));
  UR_EXPECT_TRUE(wiring::Contains(handler, "conn->peer.uid"));
  UR_EXPECT_TRUE(wiring::Contains(handler, "conn->peer.pid"));
  UR_EXPECT_TRUE(wiring::Contains(handler, "TunnelOwnedByOtherUid(conn)"));
  // the /proc/<pid> directory, opened once; every read goes through it
  UR_EXPECT_TRUE(wiring::Contains(handler, "O_DIRECTORY"));
  UR_EXPECT_TRUE(wiring::Contains(handler, "readlinkat(dirFd, \"exe\""));
  UR_EXPECT_TRUE(wiring::Contains(handler, "ReadProcFileAt(dirFd, \"cgroup\""));
  UR_EXPECT_TRUE(wiring::Contains(handler, "ReadProcFileAt(dirFd, \"status\""));
  UR_EXPECT_TRUE(wiring::Contains(handler, "conn->peer.start_time"));
  UR_EXPECT_TRUE(wiring::Before(handler, "gui_exempt::Decide(facts)", "AttachToOther("));
  UR_EXPECT_TRUE(wiring::Contains(handler, "AttachToOther(ref, kEgressMark"));
  const std::string dispatch =
      wiring::FunctionBody(code, "void ControlServer::DispatchAuthorized(");
  UR_EXPECT_TRUE(wiring::Contains(dispatch, "case ctl::Verb::ExemptGui:"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(code, "void ControlServer::CloseConnection("),
      "ReleaseGuiExemption(connId)"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(code, "void ControlServer::ClaimTunnelOwnership("),
      "ReleaseGuiExemptionsExcept(tunnelOwnerUid_)"));
}

// The GUI moves into its scope and gets its answer before the SDK opens a
// socket; every new control session of the holder asks again; label links go
// through the launcher.
UR_TEST(GuiExemption_TheGuisStartup) {
  const std::string main = wiring::ReadCode("main.cpp");
  UR_EXPECT_TRUE(wiring::Before(main, "urnw::gui_scope::EnterOwnScope()", "exemption->Start("));
  UR_EXPECT_TRUE(wiring::Before(main, "exemption->Start(", "exemption->WaitForFirstAnswer("));
  UR_EXPECT_TRUE(wiring::Before(main, "exemption->WaitForFirstAnswer(", "host->Initialize("));
  UR_EXPECT_TRUE(wiring::Before(main, "adw_init();", "urnw::ext_launch::InstallLinkHandlers()"));
  const std::string client = wiring::ReadCode("ControlClient.cpp");
  const std::string hello =
      wiring::FunctionBody(client, "DaemonSessionState ControlClient::HelloLocked(");
  UR_EXPECT_TRUE(wiring::Before(hello, "helloOk_ = true;", "if (requestGuiExemption_) ExemptGuiLocked();"));
  const std::string scope = wiring::ReadCode("GuiScope.cpp");
  UR_EXPECT_TRUE(wiring::Contains(scope, "SetRequestGuiExemption(true)"));
  UR_EXPECT_TRUE(wiring::Contains(scope, "\"StartTransientUnit\""));
  UR_EXPECT_TRUE(wiring::Contains(scope, "gui_exempt::kGuiSlice"));
}
