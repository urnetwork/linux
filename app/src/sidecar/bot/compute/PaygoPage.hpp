// Pay as you go (T7): whether credit is added by itself, with which limits, and what the
// person may do about it here. The form to turn it on or to change its limits, and the
// question to turn it off, stand over the page. The sdk says all of it (PaygoView.hpp):
// nothing here works out an amount, a limit, a role or what came of it.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <sigc++/sigc++.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/compute/PaygoView.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// What is asked of the plans' controller, each by its method of that name.
struct PaygoWays {
  using Controller = urnet::SidecarComputePlansViewController;

  std::function<void()> refresh;
  std::function<void()> closePaygo;
  std::function<void(const std::string& kind)> askPaygo;
  std::function<void(const std::string& limitId, const std::string& text)> setPaygoLimit;
  std::function<void(const std::string& revision)> sendPaygo;
  std::function<void()> openPaygoWeb;
  std::function<void()> openBilling;
};
PaygoWays PaygoWaysOf(std::function<void(std::function<void(const PaygoWays::Controller&)>)> act);

// The state in words, for the row and the page. "" for none.
std::string PaygoStateWords(PaygoState state, int64_t blockNanoUsd, int64_t addedNanoUsd,
                            int64_t capNanoUsd);

// The limits, as the person types them. The card company's page follows, and is the
// confirmation with this form.
class PaygoLimitsSheet : public LiveSheet {
 public:
  PaygoLimitsSheet(Gtk::Widget& over, const PaygoWays& ways, std::function<void()> left);
  void Show(const urnet::SidecarComputePaygo& paygo, const urnet::SidecarComputePaygoAsk& ask);

 private:
  struct Field {
    const char* limitId;
    std::string urnet::SidecarComputePaygoAsk::* text;
    account::LineField* line;
  };

  const std::function<void(const std::string&)> send_;
  FailedLine failed_;
  Gtk::Label* opened_ = nullptr;
  std::vector<Field> fields_;
  Gtk::Label* blocks_ = nullptr;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* act_ = nullptr;
  std::string revision_;
  std::string state_;
  bool filled_ = false;
};

class PaygoOffSheet : public LiveSheet {
 public:
  PaygoOffSheet(Gtk::Widget& over, const PaygoWays& ways, std::function<void()> left);
  void Show(const urnet::SidecarComputePaygoAsk& ask);

 private:
  const std::function<void(const std::string&)> send_;
  FailedLine failed_;
  Gtk::Label* unknown_ = nullptr;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* leave_ = nullptr;
  Gtk::Button* act_ = nullptr;
  std::string revision_;
  std::string state_;
};

class PaygoPage : public Column {
 public:
  explicit PaygoPage(PaygoWays ways);
  ~PaygoPage() override;
  // Null while it isn't open: then nothing stands over it either.
  void Show(const urnet::SidecarComputePaygo* paygo);
  // The person leaves the page, at any time: what was sent goes on.
  void Leave();

 private:
  void DrawPage(const urnet::SidecarComputePaygo& paygo);
  void DrawAsk(const urnet::SidecarComputePaygo& paygo);
  void Ask(const char* kind);
  // Reads again as the person comes back to it from the card company's page.
  void Follow(Gtk::Window& sheet);

  const PaygoWays ways_;
  HeadRead read_;
  Gtk::Label* state_ = nullptr;
  FailedLine refused_;
  Gtk::Label* signIn_ = nullptr;  // why the buttons under it ask for the sign-in
  Gtk::Button* pay_ = nullptr;
  Gtk::Label* rule_ = nullptr;
  Group limits_;
  Row* threshold_ = nullptr;
  Row* billAt_ = nullptr;
  Row* cap_ = nullptr;
  Gtk::Button* setUp_ = nullptr;
  KeyedGroup acts_;
  Gtk::Label* why_ = nullptr;
  Group billing_;
  Row* billingRow_ = nullptr;
  FailedLine notOpened_;

  bool left_ = false;  // the form or the question was closed, and the sdk has it still
  std::unique_ptr<PaygoLimitsSheet> limitsSheet_;
  std::unique_ptr<PaygoOffSheet> offSheet_;
  sigc::connection active_;
};

}  // namespace urnw::sidecar::bot
