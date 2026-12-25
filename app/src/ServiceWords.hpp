// The words of URnetwork's service on this computer (owner decision 1233), by the
// ids of the sdk's LinuxServiceSnapshot: the banner's, and those of each step of the
// dialog. Which state, step and button there is, is the sdk's
// (linux_service_view_controller.go). No GTK here, so tests read every one.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

#include "urnetwork_sdk.hpp"

namespace urnw::service_words {

// A text by its key, or none.
struct Text {
  const char* key = nullptr;
  const char* english = nullptr;
  explicit operator bool() const { return key != nullptr; }
};

struct Words {
  Text title;
  Text body;
  // the button; none where there is nothing to press
  Text action;
};

inline Text ActionText(const std::string& action) {
  if (action == urnet::LinuxServiceActionInstall) return {"upd_install", "Install"};
  if (action == urnet::LinuxServiceActionUpdate) return {"update", "Update"};
  if (action == urnet::LinuxServiceActionStart) return {"svc_start_action", "Start"};
  if (action == urnet::LinuxServiceActionUpdateApp)
    return {"linux_service_update_app_title", "Update the app"};
  if (action == urnet::LinuxServiceActionReopen) return {"quit", "Quit"};
  return {};
}

// The banner on a page that needs `need`, and the start of the dialog's first step.
inline Words Banner(const urnet::LinuxServiceSnapshot& snapshot, const std::string& need) {
  const Text action = ActionText(snapshot.action);
  if (snapshot.reason == urnet::LinuxServiceReasonGroup) {
    return {{"linux_service_group_title", "Service access needed"},
            {"daemon_auth_unavailable",
             "This device has no polkit authorization service, so the URnetwork system service "
             "falls back to the 'urnetwork' group. Add your user to it and sign out and back in."},
            action};
  }
  if (!snapshot.reason.empty()) {
    const Text title{"linux_service_none_title", "Can't install the service"};
    if (snapshot.reason == urnet::LinuxServiceReasonNoSystemd) {
      return {title,
              {"linux_service_no_systemd_body",
               "The service needs systemd, which this computer doesn't use. Connecting and "
               "saved passwords don't work here. The rest of the app does."},
              action};
    }
    if (snapshot.reason == urnet::LinuxServiceReasonBuild) {
      return {title,
              {"linux_service_build_body",
               "There is no released service for this build of the app. Install the service "
               "from the same build."},
              action};
    }
    return {title,
            {"linux_service_system_body",
             "The app can't install the service on this system. Connecting and saved "
             "passwords don't work here. The rest of the app does."},
            action};
  }
  if (snapshot.state == urnet::LinuxServiceStateReopen) {
    return {{"linux_service_reopen_title", "Open the app again"},
            {"linux_service_reopen_body",
             "The service is ready. Close the app and open it again to use it."},
            action};
  }
  if (snapshot.state == urnet::LinuxServiceStateNewer) {
    return {{"linux_service_update_app_title", "Update the app"},
            {"app_too_old_for_daemon",
             "This app is older than the installed URnetwork system service. Update the app to "
             "connect."},
            action};
  }
  if (snapshot.state == urnet::LinuxServiceStateStopped) {
    return {{"svc_start_title", "Start the VPN service"},
            {"svc_start_message", "The service is installed but not running."},
            action};
  }
  const bool unlock = need == urnet::LinuxServiceNeedUnlock;
  if (snapshot.action == urnet::LinuxServiceActionUpdate) {
    const Text title{"svc_update_title", "Update the VPN service"};
    if (unlock) {
      return {title,
              {"linux_service_unlock_older_body",
               "The installed service is too old to ask for this computer's password. Update it "
               "to see saved passwords."},
              action};
    }
    if (snapshot.state == urnet::LinuxServiceStateRefused) {
      return {title,
              {"linux_service_refused_body",
               "The installed service is an older one that doesn't answer this account. Update "
               "it to connect."},
              action};
    }
    return {title,
            {"daemon_too_old",
             "The URnetwork system service is out of date. Update it to connect."},
            action};
  }
  const Text title{"svc_setup_title", "Set up the VPN service"};
  if (unlock) {
    return {title,
            {"linux_service_unlock_body",
             "Some acts, such as showing a saved password, ask for this computer's password "
             "first. The service brings that window. Install it to use them."},
            action};
  }
  return {title,
          {"linux_service_missing_body",
           "URnetwork connects this computer through a system service. Install it to start "
           "connecting."},
          action};
}

// What the first step adds in the dialog: what the button does, and which window comes.
inline Text AboutMore(const urnet::LinuxServiceSnapshot& snapshot) {
  if (snapshot.action == urnet::LinuxServiceActionStart) {
    if (snapshot.by_hand) return {};
    return {"linux_service_start_note",
            "The next window is your system's, not URnetwork's. It asks for an administrator's "
            "password once, to start the service."};
  }
  if (snapshot.action != urnet::LinuxServiceActionInstall &&
      snapshot.action != urnet::LinuxServiceActionUpdate) {
    return {};
  }
  if (snapshot.by_hand) {
    return {"linux_service_about_by_hand",
            "The app downloads the service from our releases and checks its signature. It "
            "runs in a sandbox and can't install the service, so you open the package in "
            "your software app or run a command."};
  }
  return {"linux_service_about",
          "The app downloads the service from our releases and checks its signature. Your system "
          "then asks for an administrator's password once, because the service runs for the whole "
          "computer."};
}

// The dialog's step. `action` is its first button.
inline Words Step(const urnet::LinuxServiceSnapshot& snapshot) {
  if (snapshot.step == urnet::LinuxServiceStepDownloading) {
    return {{"linux_service_downloading_title", "Downloading the service"}, {}, {}};
  }
  if (snapshot.step == urnet::LinuxServiceStepPassword) {
    return {{"linux_service_password_title", "Ready to install"},
            {"linux_service_password_body",
             "The next window is your system's, not URnetwork's. It asks for an administrator's "
             "password once, to install the service. It may name urnetwork-install."},
            snapshot.action == urnet::LinuxServiceActionUpdate ? Text{"update", "Update"}
                                                               : Text{"upd_install", "Install"}};
  }
  if (snapshot.step == urnet::LinuxServiceStepInstalling) {
    return {snapshot.action == urnet::LinuxServiceActionStart
                ? Text{"linux_service_starting_title", "Starting the service"}
                : Text{"linux_service_installing_title", "Installing the service"},
            {"linux_service_installing_body",
             "Answer the window from your system. If you close this one, the work goes on."},
            {}};
  }
  if (snapshot.step == urnet::LinuxServiceStepPackage) {
    return {{"linux_service_package_title", "Open the package"},
            {"linux_service_package_body",
             "The package is checked. Open it in your software app and install it there, or run "
             "this command in a terminal."},
            {"linux_service_open_package", "Open package"}};
  }
  if (snapshot.step == urnet::LinuxServiceStepCommand) {
    return {{"linux_service_command_title", "Finish in a terminal"},
            {"linux_service_command_body",
             "Run this command in a terminal. It asks for an administrator's password."},
            {"linux_service_copy_command", "Copy command"}};
  }
  if (snapshot.step == urnet::LinuxServiceStepDone) {
    return {{"linux_service_done_title", "Service ready"},
            {"linux_service_done_body", "You can go on now. Press what you wanted again."},
            {"done", "Done"}};
  }
  Words words = Banner(snapshot, snapshot.need);
  if (snapshot.action == urnet::LinuxServiceActionInstall ||
      snapshot.action == urnet::LinuxServiceActionUpdate) {
    // the install is a press of its own, after it
    words.action = {"models_pull", "Download"};
  }
  return words;
}

// What went wrong at the step that shows.
inline Text Error(const std::string& errorId) {
  if (errorId.empty()) return {};
  if (errorId == urnet::LinuxServiceErrorDownload)
    return {"linux_service_error_download",
            "The download didn't finish. Check your connection and try again."};
  if (errorId == urnet::LinuxServiceErrorNotReleased)
    return {"linux_service_error_not_released",
            "The service for this version of the app isn't out yet. Update the app, or try again "
            "later."};
  if (errorId == urnet::LinuxServiceErrorCheck)
    return {"linux_service_error_check",
            "The package isn't the one we signed, so nothing was installed. Try again."};
  if (errorId == urnet::LinuxServiceErrorNoWindow)
    return {"linux_service_error_no_window",
            "Your desktop has no window that asks for the password."};
  if (errorId == urnet::LinuxServiceErrorNoAnswer)
    return {"linux_service_error_no_answer",
            "The service is installed, but it doesn't answer. Restart the computer, or try "
            "again."};
  return {"linux_service_error_install", "The install didn't finish."};
}

}  // namespace urnw::service_words
