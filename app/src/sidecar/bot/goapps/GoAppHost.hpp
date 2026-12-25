// A screen that opens one Go app (T76) beside its list or over it: the Programs page, and
// the Go apps' own page where a hundred programs stand. It holds the Go app's controller and
// its log's, and gives them up as the page closes. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/goapps/GoAppPage.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

template <typename Base>
class GoAppHost : public Base {
 protected:
  GoAppHost(const ScreenContext& context, const Glib::ustring& title, BotLinkPtr link)
      : Base(context, title, std::move(link)),
        told_(std::make_shared<Told>()),
        goApp_(this->inner(),
               {*this, context,
                [this](std::function<void(const urnet::SidecarGoAppViewController&)> act) {
                  if (app_) app_->Act(std::move(act));
                },
                [this](const std::string& device) { ReadLogOf(device); },
                [this] { DrawParts(); }}) {}

  // Once, after the list's own controller. Each is made only while a Go app is open.
  void HoldGoApp() {
    app_ = &this->template Hold<urnet::SidecarGoAppViewController, urnet::SidecarGoAppSnapshot>(
        [told = told_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          const Which which = told->Now();
          return which.key.empty() ? urnet::SidecarGoAppViewController()
                                   : sidecar.openGoAppViewController(api, which.key);
        },
        [this](const urnet::SidecarGoAppSnapshot* snapshot) {
          if (isGoAppOpen()) goApp_.Draw(snapshot);
        });
    log_ = &this->template Hold<urnet::SidecarGoAppLogViewController,
                                urnet::SidecarGoAppLogSnapshot>(
        [told = told_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return OpenLog(sidecar, api, told->Now());
        },
        [this](const urnet::SidecarGoAppLogSnapshot* snapshot) {
          if (isGoAppOpen()) goApp_.DrawLog(snapshot);
        });
  }

  void OpenGoApp(const std::string& key, const std::string& name) {
    if (key.empty() || key == goApp_.key()) return;
    goApp_.Enter(key, name);
    told_->Tell({key, {}});
    const Attached& attached = this->context().host.attached();
    if (app_ && attached.sidecar) {
      app_->Open([attached, key] {
        return attached.sidecar->openGoAppViewController(*attached.api, key);
      });
      log_->Open([attached, key] {
        return OpenLog(*attached.sidecar, *attached.api, {key, {}});
      });
    }
    DrawParts();
  }

  // Lets it go. The page itself closes with CloseInner, where nothing opens in its place.
  void LeaveGoApp() {
    if (!isGoAppOpen()) return;
    told_->Tell({});
    if (app_) app_->Close();
    if (log_) log_->Close();
    goApp_.Leave();
  }

  bool isGoAppOpen() const { return !goApp_.key().empty(); }
  GoAppPage& goApp() { return goApp_; }

  // The page's bar and foot. `parts` is what the bar was made for, by a word of the screen's.
  void DrawGoAppParts(std::string& parts) {
    this->OpenInner("go app " + goApp_.key(), goApp_.title(), [this] {
      LeaveGoApp();
      this->CloseInner();
    });
    const std::string now = "go app " + goApp_.menuKey();
    if (std::exchange(parts, now) != now) {
      this->SetBarAction(nullptr);
      this->SetMenu(goApp_.menu());
    }
    this->ShowFoot(goApp_.foot());
  }

  // The open page's bar and foot, and else the list's.
  virtual void DrawParts() = 0;

 private:
  struct Which {
    std::string key;
    std::string device;  // whose log, "" for this one's
  };
  // For the workers that open the controllers.
  struct Told {
    void Tell(Which which) {
      std::scoped_lock lock(lock_);
      which_ = std::move(which);
    }
    Which Now() {
      std::scoped_lock lock(lock_);
      return which_;
    }

   private:
    std::mutex lock_;
    Which which_;
  };

  static urnet::SidecarGoAppLogViewController OpenLog(const urnet::Sidecar& sidecar,
                                                      const urnet::Api& api, const Which& which) {
    if (which.key.empty()) return {};
    auto log = sidecar.openGoAppLogViewController(api, which.key);
    if (log && !which.device.empty()) log.setDevice(which.device);
    return log;
  }

  void ReadLogOf(const std::string& device) {
    told_->Tell({goApp_.key(), device});
    if (!log_) return;
    log_->Act([device](const urnet::SidecarGoAppLogViewController& c) { c.setDevice(device); });
  }

  const std::shared_ptr<Told> told_;
  ControllerHolder<urnet::SidecarGoAppViewController, urnet::SidecarGoAppSnapshot>* app_ = nullptr;
  ControllerHolder<urnet::SidecarGoAppLogViewController, urnet::SidecarGoAppLogSnapshot>* log_ =
      nullptr;
  GoAppPage goApp_;
};

}  // namespace urnw::sidecar::bot
