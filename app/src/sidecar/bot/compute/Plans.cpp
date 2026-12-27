// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/Plans.hpp"

#include <utility>

#include "ExternalLaunch.hpp"
#include "NetworkSpaceConfig.hpp"
#include "sidecar/ScreenWindow.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr int64_t kAskedMillis = 5000;

int64_t UptimeMillis() { return g_get_monotonic_time() / 1000; }

// The window that everything else stands over: the app's, or the one that a page has to
// itself over it.
Gtk::Window* TopWindow() {
  const auto app = std::dynamic_pointer_cast<Gtk::Application>(Gio::Application::get_default());
  Gtk::Window* window = app ? app->get_active_window() : nullptr;
  while (window && window->get_transient_for() && !dynamic_cast<ScreenWindow*>(window)) {
    window = window->get_transient_for();
  }
  return window;
}

}  // namespace

Plans::Plans(const ScreenContext& context)
    : host_(context.host),
      holder_(context.host.loops(),
              [this](const std::shared_ptr<const Snapshot>& snapshot) { Draw(snapshot); }) {
  Use(context);
  connections_.push_back(host_.signal_sidecar().connect([this] { OpenController(); }));
  connections_.push_back(host_.signal_account().connect([this] { TellAccount(); }));
  holder_.SetShown(true);
  OpenController();
}

Plans::~Plans() {
  for (sigc::connection& connection : connections_) connection.disconnect();
  active_.disconnect();
}

void Plans::Use(const ScreenContext& context) {
  open_ = context.open;
  follow_ = context.follow;
}

void Plans::OpenController() {
  const Attached attached = host_.attached();
  const auto asked = std::exchange(asked_, {});
  const bool goesOn =
      (sheet_ && sheet_->get_visible()) || UptimeMillis() - askedAt_ <= kAskedMillis;
  if (!attached.sidecar) {
    DropSheet();
    holder_.Close();
    changed_.emit();
    if (!host_.signIn()) return;
  }
  // paying needs the sign-in alone, so it never waits for a sidecar to be set up
  holder_.Open([attached, api = host_.api()] {
    const urnet::Api now = attached.sidecar ? urnet::Api() : api();
    if (!attached.sidecar && !now) return Controller();
    return attached.sidecar ? OpenPlans(attached.sidecar.get(), *attached.api)
                            : OpenPlans(nullptr, now);
  });
  TellAccount();
  if (attached.sidecar && asked && goesOn) holder_.Act(asked);
}

// What the app knows of the person's account, and a payment depends on.
void Plans::TellAccount() {
  holder_.Act([account = host_.account()](const Controller& c) {
    c.setGuest(!account.guest   ? urnet::SidecarComputeGuestUnknown
               : *account.guest ? urnet::SidecarComputeGuestYes
                                : urnet::SidecarComputeGuestNo);
    c.setProStore(account.proStore);
    if (!account.proRenewals) return;  // not read yet
    for (const char* store : {"google", "apple", "stripe"}) {
      const auto renews = account.proRenewals->find(store);
      c.setProRenewal(store, renews == account.proRenewals->end() ? 0 : renews->second);
    }
  });
}

void Plans::Ask(std::function<void(const Controller&)> open) {
  // one the person closed a moment ago is asked for again
  if (sheet_ && !sheet_->get_visible()) DropSheet();
  if (!host_.attached().sidecar) {
    asked_ = open;
    askedAt_ = UptimeMillis();
  }
  holder_.Act(std::move(open));
}

void Plans::Open(const std::string& sheet, const std::string& action) {
  Ask([sheet, action](const Controller& c) { c.open(sheet, action); });
}

void Plans::OpenEnclave(bool indexer, const std::string& why) {
  why_ = why;
  Ask([indexer](const Controller& c) {
    c.openEnclave(indexer ? urnet::SidecarComputeSheetIndexer : urnet::SidecarComputeSheetTask);
  });
}

void Plans::OpenRequest(const std::string& key) {
  Ask([key](const Controller& c) { c.openRequest(key); });
}

void Plans::Draw(const std::shared_ptr<const Snapshot>& snapshot) {
  if (snapshot) {
    // Pro and the data of a plan come with it: the app's own pages say so too
    const auto& purchase = snapshot->purchase;
    if (purchase && purchase->state == urnet::SidecarComputePurchaseDone &&
        purchase->purchase_id != paid_) {
      paid_ = purchase->purchase_id;
      host_.ReadAccount();
    }
    // a payment is on this computer's disk before its handoff is there: the sdk keeps it. A
    // handoff is taken once, whoever asks.
    holder_.Act([this, handoffs = ValuesOf(snapshot->handoffs), main = host_.loops().main,
                 alive = std::weak_ptr<bool>(alive_)](const Controller& c) {
      for (const auto& handoff : handoffs) {
        if (!c.takeHandoff(handoff.handoff_id)) continue;
        main([this, alive, handoff] {
          if (!alive.expired()) Run(handoff);
        });
      }
    });
  }
  DrawSheet();
  changed_.emit();
}

void Plans::DrawSheet() {
  const Snapshot* now = snapshot();
  if (!now || now->sheet.empty()) {
    DropSheet();
    return;
  }
  // closed, and another one follows: what a plan was bought for
  if (sheet_ && !sheet_->get_visible() && sheet_->kind() != now->sheet) DropSheet();
  const auto tiers = [this, now] {
    KeepTiers(tiers_, now->launch && now->launch->needs_tiers && sheet_->get_visible(), *sheet_,
              host_, [this] { holder_.Act([](const Controller& c) { c.cancelStart(); }); });
  };
  if (sheet_) {
    sheet_->SetLaunchWhy(why_);
    sheet_->Show(*now);
    tiers();
    return;
  }
  Gtk::Window* window = TopWindow();
  if (!window) return;
  // back from the page where the person pays
  active_.disconnect();
  active_ = window->property_is_active().signal_changed().connect([this] {
    if (sheet_) holder_.Act([](const Controller& c) { c.refresh(); });
  });
  sheet_ = std::make_unique<PlanSheet>(
      *window, PlanSheet::Actions{[this](std::function<void(const Controller&)> act) {
                                    holder_.Act(std::move(act));
                                  },
                                  [](const std::string& url) { ext_launch::OpenUri(url); },
                                  [this] {
                                    holder_.Act([](const Controller& c) { c.dismiss(); });
                                    if (open_) open_(CloudSetupRoute());
                                  },
                                  [this] {
                                    if (follow_) follow_(Section::Support, {});
                                  }});
  sheet_->SetLaunchWhy(why_);
  sheet_->Show(*now);
  sheet_->present();
  tiers();
}

// What stands over the sheet goes first.
void Plans::DropSheet() {
  tiers_.reset();
  sheet_.reset();
}

void Plans::Run(const urnet::SidecarComputeHandoff& handoff) {
  const Snapshot* now = snapshot();
  const bool buys = now && now->purchase &&
                    now->purchase->state == urnet::SidecarComputePurchaseAccountSignIn;
  RunHandoff(host_, handoff,
             buys ? Host::AccountSignInFor::Buying : Host::AccountSignInFor::Paygo,
             [this, alive = std::weak_ptr<bool>(alive_), id = handoff.handoff_id,
              kind = handoff.kind](const char* outcome) {
               if (alive.expired()) return;
               holder_.Act([id, kind, outcome = std::string(outcome)](const Controller& c) {
                 c.handoffDone(id, kind, outcome);
               });
             });
}

// Each is answered, so that no press waits for nothing. This app sells through no store:
// what one would do has failed.
void RunHandoff(Host& host, const urnet::SidecarComputeHandoff& handoff,
                Host::AccountSignInFor why, std::function<void(const char* outcome)> done) {
  if (handoff.kind == urnet::SidecarComputeHandoffOpenUrl) {
    done(ext_launch::OpenUri(handoff.url) ? urnet::SidecarComputeOutcomeDone
                                          : urnet::SidecarComputeOutcomeFailed);
  } else if (handoff.kind == urnet::SidecarComputeHandoffAddSignIn) {
    // the payment goes on by itself once a sign-in is added
    host.AddSignIn([done](bool added) {
      done(added ? urnet::SidecarComputeOutcomeDone : urnet::SidecarComputeOutcomeCancelled);
    });
  } else if (handoff.kind == urnet::SidecarComputeHandoffAccountSignIn) {
    // for this handoff alone, which only the person's press makes. What waited goes on by
    // itself once it was kept, and nothing is pressed for the person
    host.SignInToAccount(why, [done](bool kept) {
      done(kept ? urnet::SidecarComputeOutcomeDone : urnet::SidecarComputeOutcomeCancelled);
    });
  } else if (handoff.kind == urnet::SidecarComputeHandoffCheckGuest) {
    host.ReadAccount();
  } else if (handoff.kind == urnet::SidecarComputeHandoffReadStore ||
             handoff.kind == urnet::SidecarComputeHandoffBuyInStore) {
    done(urnet::SidecarComputeOutcomeFailed);
  }
}

urnet::SidecarComputePlansViewController OpenPlans(const urnet::Sidecar* sidecar,
                                                   const urnet::Api& api) {
  auto plans = sidecar ? sidecar->openComputePlansViewController(api)
                       : api.openSidecarComputePlansViewController();
  if (!plans) return plans;
  plans.setBuild(UrDistribution(), false);
  return plans;
}

Plans& PlansFor(const BotLinkPtr& link, const ScreenContext& context) {
  if (!link->plans) {
    link->plans = std::make_shared<Plans>(context);
  } else {
    link->plans->Use(context);
  }
  return *link->plans;
}

}  // namespace urnw::sidecar::bot
