// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/goapps/GoAppWords.hpp"

#include <algorithm>

#include "I18n.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

ReadWords GoAppReadWords(const std::optional<urnet::SidecarReadState>& read,
                         const std::string& empty, const std::string& failed,
                         const std::string& unavailable) {
  ReadWords words{empty, failed};
  // without a read the common line says that nothing can be read here
  if (read) {
    words.unavailable = read->error_id == urnet::SidecarViewNotBuilt
                            ? T_("go_app_not_here",
                                 "This device can’t build or run Go apps. Use a computer of "
                                 "yours.")
                            : unavailable;
  }
  return words;
}

std::string GoAppStateWords(const std::string& state) {
  if (state == urnet::SidecarGoAppStateNotRun) return T_("go_app_state_not_run", "Not run yet");
  if (state == urnet::SidecarGoAppStateRunning) return T_("go_app_state_running", "Running");
  if (state == urnet::SidecarGoAppStateWaiting)
    return T_("go_app_state_waiting", "Waiting for you");
  if (state == urnet::SidecarGoAppStateStopped) return T_("go_app_state_stopped", "Stopped");
  if (state == urnet::SidecarGoAppStateFinished) return T_("go_app_state_finished", "Finished");
  if (state == urnet::SidecarGoAppStateFailed)
    return T_("go_app_state_failed", "Ended with an error");
  return T_("go_app_state_not_built", "Not built yet");
}

std::string GoAppRunStateWords(const urnet::SidecarGoAppRun& run) {
  return run.state_id == urnet::SidecarGoAppStateWaiting
             ? std::string(T_("go_app_state_starting", "Waiting to start"))
             : GoAppStateWords(run.state_id);
}

Dot GoAppDot(const std::string& state, bool away) {
  if (away) return Dot::Offline;
  if (state == urnet::SidecarGoAppStateRunning) return Dot::Good;
  if (state == urnet::SidecarGoAppStateWaiting) return Dot::Waiting;
  if (state == urnet::SidecarGoAppStateFailed) return Dot::Failed;
  return Dot::Idle;
}

std::string GoAppDeviceWords(const std::string& name, bool thisDevice) {
  return thisDevice || name.empty()
             ? std::string(T_("manage_devices_this_device", "This device"))
             : Shown(name);
}

std::string GoAppAreaWords(const std::optional<urnet::SidecarGoAppArea>& area) {
  const std::string id = area ? area->id : std::string();
  if (id == urnet::SidecarGoAppAreaTls) return T_("go_app_area_tls", "Publishes web addresses.");
  if (id == urnet::SidecarGoAppAreaEvs)
    return T_("go_app_area_evs", "Reads and writes files in EVS.");
  if (id == urnet::SidecarGoAppAreaMail) return T_("go_app_area_mail", "Sends mail.");
  if (id == urnet::SidecarGoAppAreaCalendars)
    return T_("go_app_area_calendars", "Reads and changes calendars.");
  if (id == urnet::SidecarGoAppAreaSearch) return T_("go_app_area_search", "Searches the web.");
  if (id == urnet::SidecarGoAppAreaFetch) return T_("go_app_area_fetch", "Opens web pages.");
  if (id == urnet::SidecarGoAppAreaRecord)
    return T_("go_app_area_record", "Reads the record of what was done.");
  if (id == urnet::SidecarGoAppAreaDns)
    return T_("go_app_area_dns", "Reads and changes DNS records.");
  if (id == urnet::SidecarGoAppAreaAgents) return T_("go_app_area_agents", "Runs agents.");
  if (id == urnet::SidecarGoAppAreaEnclaves)
    return T_("go_app_area_enclaves", "Creates and uses enclaves.");
  if (id == urnet::SidecarGoAppAreaModels) return T_("go_app_area_models", "Asks AI models.");
  if (id == urnet::SidecarGoAppAreaDial)
    return T_("go_app_area_dial", "Connects to your network’s devices.");
  if (id == urnet::SidecarGoAppAreaInternet)
    return T_("go_app_area_internet", "Connects to the internet.");
  if (id == urnet::SidecarGoAppAreaListen)
    return T_("go_app_area_listen", "Takes connections from your network’s devices.");
  if (id == urnet::SidecarGoAppAreaNet)
    return T_("go_app_area_net", "Connects to other computers and takes connections.");
  return Format(T_("go_app_area_other", "Uses “{}”, which this app doesn’t know."),
                Within(!area || area->name.empty() ? id : area->name));
}

std::string GoAppAccessWords(const std::string& access) {
  if (access == urnet::SidecarGoAppAccessReadWrite)
    return T_("go_app_read_and_write", "Read and write");
  if (access == urnet::SidecarGoAppAccessRead) return T_("calendar_links_read_only", "Read only");
  if (access == urnet::SidecarGoAppAccessAllow) return T_("hotspot_proxy_allow", "Allow");
  if (access == urnet::SidecarGoAppAccessDeny) return T_("go_app_dont_allow", "Don’t allow");
  return Shown(access);
}

GoAppAllowed GoAppAllowedWords(const urnet::SidecarGoAppPermission& permission) {
  const std::string area = GoAppAreaWords(permission.area);
  const bool isFolder = permission.access_id == urnet::SidecarGoAppAccessReadWrite ||
                        permission.access_id == urnet::SidecarGoAppAccessRead;
  GoAppAllowed words;
  words.thing = permission.thing.empty() ? area : Shown(permission.thing);
  words.allows = JoinFacts({isFolder                   ? GoAppAccessWords(permission.access_id)
                            : permission.thing.empty() ? std::string()
                                                       : WithoutFullStop(area),
                            Shown(permission.device_name),
                            GoAppUntilWords(permission.expires_at_millis)});
  return words;
}

std::string GoAppAsksWords(const std::string& name, const urnet::SidecarGoAppQuestion& question) {
  if (question.kind_id == urnet::SidecarGoAppAskPublish)
    return Format(T_("go_app_publish_title", "Publish {}?"), Within(question.host));
  const std::string app = Within(name);
  const std::string thing = Within(question.thing);
  const std::string area = question.area ? question.area->id : std::string();
  if (area == urnet::SidecarGoAppAreaEvs) {
    const auto& answers = ValuesOf(question.access_ids);
    const bool writes = std::find(answers.begin(), answers.end(),
                                  urnet::SidecarGoAppAccessReadWrite) != answers.end();
    return writes ? Format(T_("go_app_ask_folder_write",
                              "{0} wants to read and write the folder {1}."),
                           app, thing)
                  : Format(T_("go_app_ask_folder_read", "{0} wants to read the folder {1}."), app,
                           thing);
  }
  if (area == urnet::SidecarGoAppAreaMail)
    return Format(T_("go_app_ask_mail", "{0} wants to send mail to {1}."), app, thing);
  if (area == urnet::SidecarGoAppAreaInternet || area == urnet::SidecarGoAppAreaDial)
    return Format(T_("go_app_ask_connect", "{0} wants to connect to {1}."), app, thing);
  if (area == urnet::SidecarGoAppAreaListen)
    return Format(T_("go_app_ask_listen", "{0} wants to take connections as {1}."), app, thing);
  return Format(T_("go_app_ask_thing", "{0} wants to use {1}."), app, thing);
}

std::string GoAppAudienceWords(const std::string& audience) {
  const std::string words = account::BridgeAudience(audience);
  return words.empty() ? Shown(audience) : words;
}

std::string GoAppLengthWords(int64_t millis) {
  constexpr int64_t kDay = 24 * int64_t{3'600'000};
  if (millis < kDay || millis % kDay != 0) return WaitText(millis);
  const auto days = static_cast<unsigned long>(millis / kDay);
  return Format(TN_("days_count", "{} day", "{} days", days), days);
}

std::string GoAppUntilWords(int64_t atMillis) {
  return atMillis == 0 ? std::string()
                       : Format(T_("go_app_until", "Until {}"), ClockText(atMillis));
}

std::string GoAppSeenWords(int64_t seenAtMillis) {
  return seenAtMillis == 0 ? std::string()
                           : Format(T_("go_app_last_seen", "As of {}"), AgoText(seenAtMillis));
}

const char* GoAppRunOnWords(bool runsHere) {
  return runsHere ? T_("go_app_run_on", "Keep running on")
                  : T_("go_app_run_on_other", "Run on another device");
}

bool GoAppIsBuilding(const std::optional<urnet::SidecarGoAppBuild>& build) {
  return build && !build->phase_id.empty() && !build->preparing;
}

std::string GoAppSlowWords(const urnet::SidecarGoAppRun& run) {
  if (!run.slow) return {};
  // its name can be empty there
  if (run.this_device)
    return T_("go_app_slow_here",
              "It runs slowly on this device, where ur interprets Go apps and doesn’t compile "
              "them.");
  return Format(T_("go_app_slow",
                   "It runs slowly on {}, where ur interprets Go apps and doesn’t compile them."),
                Within(run.device_name));
}

std::string GoAppPhaseWords(const urnet::SidecarGoAppBuild& build) {
  if (build.phase_id == urnet::SidecarGoAppPhaseNone) return {};
  if (build.phase_id == urnet::SidecarGoAppPhasePrepare)
    return T_("go_app_preparing", "Getting ready to build, once after an update");
  if (build.phase_id == urnet::SidecarGoAppPhaseTools)
    return T_("go_app_tools", "Downloading the build tools");
  if (build.phase_id == urnet::SidecarGoAppPhaseModules) {
    if (build.total_count == 0) return T_("go_app_fetching_some", "Fetching modules");
    return Format(TN_("go_app_fetching", "Fetching {} module", "Fetching {} modules",
                      static_cast<unsigned long>(build.total_count)),
                  CountText(build.total_count));
  }
  return T_("go_app_compiling", "Compiling");
}

std::string GoAppProblemWords(const urnet::SidecarGoAppSnapshot& snapshot) {
  if (snapshot.failed_id.empty()) return {};
  const std::string& error = snapshot.error_id;
  if (error == urnet::SidecarGoAppErrorAmount) return {};
  if (error == urnet::SidecarGoAppErrorChanged)
    return T_("go_app_error_changed", "This changed in the meantime. Look at it again.");
  if (error == urnet::SidecarGoAppErrorGone)
    return T_("go_app_error_gone", "This question was answered elsewhere, or the Go app ended.");
  if (error == urnet::SidecarGoAppErrorDeviceOffline)
    return T_("go_app_error_offline", "That device is off.");
  if (error == urnet::SidecarGoAppErrorNameTaken)
    return T_("go_app_error_name", "Another device or service has this address.");
  if (error == urnet::SidecarGoAppErrorNotAllowed)
    return T_("go_app_error_rules", "Your network’s rules don’t allow this.");
  if (error == urnet::SidecarGoAppErrorNewerApp)
    return T_("go_app_error_newer", "This file needs a newer version of the app.");
  if (error == urnet::SidecarStaleOffline)
    return T_("connected_apps_unconfirmed", "Couldn’t confirm the change");
  if (error == urnet::SidecarViewNotBuilt)
    return T_("go_app_not_here",
              "This device can’t build or run Go apps. Use a computer of yours.");
  return JoinFacts({T_("go_app_error_failed", "That didn’t work."), Shown(snapshot.error_text)});
}

std::string GoAppCannotBuildWords(const std::optional<urnet::SidecarGoAppBuild>& build) {
  if (!build || build->cannot_build_id.empty()) return {};
  return T_("go_app_cannot_build_tools",
            "This app came without the Go compiler. You can build this in URnetwork on another "
            "device of yours.");
}

}  // namespace urnw::sidecar::bot
