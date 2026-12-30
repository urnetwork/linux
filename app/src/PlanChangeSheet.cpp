// SPDX-License-Identifier: MPL-2.0
#include "PlanChangeSheet.hpp"

#include <glib.h>

#include <exception>
#include <string>
#include <string_view>
#include <utility>

#include "ExternalLaunch.hpp"
#include "Formatters.hpp"  // LocalDate
#include "I18n.hpp"
#include "SubscriptionState.hpp"  // PriceText
#include "Ui.hpp"

namespace urnw {
namespace {

using plan_change::Command;
using plan_change::Copy;
using plan_change::Leave;
using plan_change::PlanChangeView;

// PlanChange.hpp has every phase and message the sdk's controller names
static_assert(urnet::PlanChangePhaseNone == plan_change::kPhaseNone);
static_assert(urnet::PlanChangePhaseLoading == plan_change::kPhaseLoading);
static_assert(urnet::PlanChangePhaseLoadFailed == plan_change::kPhaseLoadFailed);
static_assert(urnet::PlanChangePhaseReady == plan_change::kPhaseReady);
static_assert(urnet::PlanChangePhasePaying == plan_change::kPhasePaying);
static_assert(urnet::PlanChangePhaseConfirm == plan_change::kPhaseConfirm);
static_assert(urnet::PlanChangePhaseChanged == plan_change::kPhaseChanged);
static_assert(urnet::PlanChangePhasePastDue == plan_change::kPhasePastDue);
static_assert(urnet::PlanChangePhaseUnavailable == plan_change::kPhaseUnavailable);
static_assert(std::string_view(urnet::PaymentFailedMessageNotCharged) ==
              plan_change::kMessageCopies[0].key);
static_assert(std::string_view(urnet::PaymentFailedMessageOutcomeUnknown) ==
              plan_change::kMessageCopies[1].key);
static_assert(std::string_view(urnet::PaymentFailedMessageNotStarted) ==
              plan_change::kMessageNotStarted);

std::optional<plan_change::Amount> AmountFromSdk(const std::optional<urnet::SubscriptionPrice>& price) {
  if (!price) return std::nullopt;
  return plan_change::Amount{price->amount_micros, price->currency};
}

PlanChangeView ViewFromSdk(const std::optional<urnet::PlanChangeState>& state) {
  PlanChangeView view;
  if (!state) return view;
  view.phase = state->phase;
  view.amountDue = AmountFromSdk(state->amount_due);
  view.credit = AmountFromSdk(state->credit);
  view.endTimeMillis = state->end_time_millis;
  view.renewPrice = AmountFromSdk(state->renew_price);
  view.confirmUrl = state->confirm_url;
  view.messageKey = state->message_key;
  return view;
}

// {amount}, as the plan cards print a price
std::string AmountText(const plan_change::Amount& amount) {
  return subscription_state::PriceText(true, amount.amountMicros, amount.currency);
}

// The year's end takes the date and then the price, the others the amount.
std::string LineText(const plan_change::Line& line) {
  const char* words = T_(line.copy.key, line.copy.english);
  return line.endTimeMillis
             ? Format(words, LocalDate(*line.endTimeMillis / 1000), AmountText(line.amount))
             : Format(words, AmountText(line.amount));
}

}  // namespace

PlanChangeSheet::PlanChangeSheet(Gtk::Window& parent, SdkHost& host) : host_(host) {
  const char* title = T_(plan_change::kTitle.key, plan_change::kTitle.english);
  set_title(title);
  set_transient_for(parent);
  set_modal(true);
  set_default_size(440, -1);
  set_resizable(false);
  set_hide_on_close(true);
  CloseOnDismiss(*this);

  auto* root = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 16);
  root->set_margin(24);
  set_child(*root);

  auto* heading = Gtk::make_managed<Gtk::Label>(title);
  heading->add_css_class("title-2");
  heading->set_xalign(0);
  root->append(*heading);

  lines_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  root->append(*lines_);

  ring_ = Gtk::make_managed<Gtk::Spinner>();
  ring_->set_halign(Gtk::Align::CENTER);
  ring_->set_valign(Gtk::Align::CENTER);
  ring_->set_halign(Gtk::Align::START);
  ring_->set_size_request(24, 24);
  root->append(*ring_);

  message_ = Gtk::make_managed<Gtk::Label>();
  message_->set_xalign(0);
  message_->set_wrap(true);
  root->append(*message_);

  auto* actions = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  actions->set_halign(Gtk::Align::END);
  auto* cancel = Gtk::make_managed<Gtk::Button>(T_("cancel", "Cancel"));
  cancel->signal_clicked().connect([this] { set_visible(false); });
  actions->append(*cancel);
  command_ = Gtk::make_managed<Gtk::Button>();
  command_->add_css_class("suggested-action");
  command_->signal_clicked().connect([this] { RunCommand(); });
  actions->append(*command_);
  root->append(*actions);

  signal_hide().connect([this] {
    StopController();
    if (on_closed) on_closed(left_);
  });
}

PlanChangeSheet::~PlanChangeSheet() {
  on_closed = nullptr;
  StopController();
}

void PlanChangeSheet::Open() {
  if (get_visible()) {
    present();
    return;
  }
  left_ = Leave::Stay;
  view_ = PlanChangeView{};
  Render();
  present();
  StartController();
}

void PlanChangeSheet::StartController() {
  StopController();
  if (host_.IsLoggedIn()) {
    try {
      controller_.emplace(urnet::newPlanChangeViewController(host_.api()));
      if (!*controller_) controller_.reset();
    } catch (const std::exception& e) {
      g_warning("plan change: the controller could not be made: %s", e.what());
      controller_.reset();
    }
  }
  if (!controller_) {
    PlanChangeView failed;
    failed.phase = std::string(plan_change::kPhaseLoadFailed);
    failed.messageKey = plan_change::kMessageNotStarted;
    Apply(std::move(failed));
    return;
  }
  auto epoch = epoch_;
  const uint64_t issued = *epoch;
  // any thread, the one of the call that changed it included: only marshal
  controllerSub_.emplace(controller_->addPlanChangeListener([this, epoch, issued] {
    PostToMain([this, epoch, issued] {
      if (*epoch != issued || !controller_) return;
      try {
        Apply(ViewFromSdk(controller_->getState()));
      } catch (const std::exception& e) {
        g_warning("plan change: the state could not be read: %s", e.what());
      }
    });
  }));
  controller_->open();
}

void PlanChangeSheet::StopController() {
  ++*epoch_;
  // the listener first: nothing is posted for the controller that closes
  controllerSub_.reset();
  if (!controller_) return;
  try {
    controller_->close();
  } catch (const std::exception& e) {
    g_warning("plan change: the controller could not be closed: %s", e.what());
  }
  controller_.reset();
}

void PlanChangeSheet::Apply(PlanChangeView view) {
  const bool confirm = plan_change::OpensConfirmation(view_, view);
  view_ = std::move(view);
  Render();
  left_ = plan_change::LeaveFor(view_);
  if (left_ != Leave::Stay) {
    g_message("plan change: %s", view_.phase.c_str());
    set_visible(false);
    return;
  }
  // the bank's page, once; the button opens it again
  if (confirm) OpenConfirmation();
}

void PlanChangeSheet::Render() {
  while (Gtk::Widget* child = lines_->get_first_child()) lines_->remove(*child);
  bool first = true;
  for (const plan_change::Line& line : plan_change::LinesFor(view_)) {
    auto* label = Gtk::make_managed<Gtk::Label>(LineText(line));
    label->add_css_class(first ? "title-3" : "dim-label");
    label->set_xalign(0);
    label->set_wrap(true);
    lines_->append(*label);
    first = false;
  }
  lines_->set_visible(!first);

  const bool busy = plan_change::Busy(view_);
  ring_->set_visible(busy);
  if (busy) {
    ring_->start();
  } else {
    ring_->stop();
  }

  const Copy* message = plan_change::MessageFor(view_);
  message_->set_text(message ? T_(message->key, message->english) : "");
  message_->set_visible(message != nullptr);

  switch (plan_change::CommandFor(view_)) {
    case Command::Pay:
    case Command::Confirm:
      // the amount of today, which is what it charges
      command_->set_label(LineText({plan_change::kPay, *view_.amountDue, std::nullopt}));
      command_->set_visible(true);
      break;
    case Command::TryAgain:
      command_->set_label(T_(plan_change::kTryAgain.key, plan_change::kTryAgain.english));
      command_->set_visible(true);
      break;
    case Command::None:
      command_->set_visible(false);
      break;
  }
  command_->set_sensitive(plan_change::CommandEnabled(view_));
}

void PlanChangeSheet::RunCommand() {
  if (!plan_change::CommandEnabled(view_)) return;
  switch (plan_change::CommandFor(view_)) {
    case Command::Pay:
      if (controller_) controller_->pay();
      return;
    case Command::Confirm:
      OpenConfirmation();
      return;
    case Command::TryAgain:
      if (controller_) {
        controller_->open();
      } else {
        StartController();
      }
      return;
    case Command::None:
      return;
  }
}

void PlanChangeSheet::OpenConfirmation() {
  if (view_.confirmUrl.empty()) return;
  // the button opens it again; the link is the payment's own and never logged
  if (!ext_launch::OpenUri(view_.confirmUrl)) {
    g_warning("plan change: the bank's page did not open");
  }
}

}  // namespace urnw
