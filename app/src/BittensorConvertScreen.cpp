// SPDX-License-Identifier: MPL-2.0
#include "BittensorConvertScreen.hpp"

#include <string>
#include <utility>

#include "BittensorConvertText.hpp"
#include "BittensorKeyText.hpp"
#include "I18n.hpp"
#include "Ui.hpp"

namespace urnw {
namespace {

// The words of an id with the snapshot's amounts in them; "" for none.
std::string ConvertText(const std::string& id, const urnet::BittensorConvertSnapshot& snapshot) {
  const bittensor_convert::Text* text = bittensor_convert::TextFor(id);
  if (text == nullptr) return {};
  const char* words = g_dpgettext2(GETTEXT_PACKAGE, text->key, text->english);
  switch (text->arg) {
    case bittensor_convert::Arg::None:
      break;
    case bittensor_convert::Arg::SoldThenReceived:
      return Format(words, snapshot.sold_text, snapshot.received_text);
    case bittensor_convert::Arg::Fee:
      return Format(words, snapshot.fee_text);
    case bittensor_convert::Arg::Remainder:
      return Format(words, snapshot.remainder_text);
    case bittensor_convert::Arg::Error:
      return Format(words, snapshot.error_text);
  }
  return words;
}

// What shows until the SDK's first snapshot: its own loading state.
urnet::BittensorConvertSnapshot BeforeTheFirst() {
  urnet::BittensorConvertSnapshot snapshot;
  snapshot.screen = urnet::BittensorConvertScreenLoading;
  snapshot.title_id = "bittensor_convert_title";
  snapshot.body_id = "bittensor_convert_body";
  snapshot.action = urnet::BittensorConvertActionConfirm;
  snapshot.action_label_id = "bittensor_convert_confirm";
  return snapshot;
}

}  // namespace

BittensorConvertScreen::BittensorConvertScreen(SdkHost& host)
    : host_(host), snapshot_(BeforeTheFirst()) {
  set_title(T_("bittensor_convert_title", "Convert SN25α to TAO"));
  column_ = key_sheet::MakeColumn(*this);
  Gtk::Box& column = *column_;
  title_ = key_sheet::MakeLine({}, "ur-step-heading");
  column.append(*title_);
  body_ = key_sheet::MakeLine({}, "ur-body");
  column.append(*body_);

  form_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 10);
  balance_ = AddFigure(*form_, T_("bittensor_convert_balance", "On this key"));
  form_->append(*key_sheet::MakeLine(T_("amount", "Amount"), "ur-input-label"));
  auto* field = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  amount_ = Gtk::make_managed<Gtk::Entry>();
  amount_->add_css_class("ur-input");
  amount_->set_hexpand(true);
  amount_->set_input_purpose(Gtk::InputPurpose::NUMBER);
  kit::SetAccessibleLabel(*amount_, T_("amount", "Amount"));
  amount_->signal_changed().connect([this] {
    if (settingAmount_ || !box_) return;
    box_->controller->setAmount(amount_->get_text().raw());
    // the button is for the numbers of the amount in the field
    ApplyAction();
  });
  field->append(*amount_);
  max_ = key_sheet::MakeLink(T_("bittensor_convert_max", "Max"));
  max_->set_valign(Gtk::Align::CENTER);
  max_->signal_clicked().connect([this] {
    if (box_) box_->controller->useMax();
  });
  field->append(*max_);
  form_->append(*field);
  column.append(*form_);
  // under the field on the form, and the body of a screen without one
  error_ = key_sheet::MakeLine({}, "ur-body");
  column.append(*error_);
  figures_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 10);
  receive_ = AddFigure(*figures_, T_("bittensor_convert_receive", "You get about"));
  minimum_ = AddFigure(*figures_, T_("bittensor_convert_minimum", "Sells for at least"));
  fee_ = AddFigure(*figures_, T_("bittensor_convert_fee", "Network fee"));
  price_ = AddFigure(*figures_, T_("bittensor_convert_price", "Price of 1 SN25α"));
  feeNote_ = key_sheet::MakeLine({}, "ur-body");
  figures_->append(*feeNote_);
  remainderNote_ = key_sheet::MakeLine({}, "ur-body");
  figures_->append(*remainderNote_);
  column.append(*figures_);

  action_ = key_sheet::MakeWorkButton();
  action_.root->signal_clicked().connect([this] { OnAction(); });
  column.append(*action_.root);
  disclaimer_ = MakeBittensorFundsDisclaimer(/*boxed=*/true);
  column.append(*disclaimer_);
  Apply();
}

BittensorConvertScreen::~BittensorConvertScreen() {
  *alive_ = false;
  if (!box_) return;
  if (box_->sub) box_->sub->close();
  box_->controller->close();
  host_.KeepClosed(std::move(box_));
}

void BittensorConvertScreen::Adopt(
    std::shared_ptr<urnet::BittensorConvertViewController> controller) {
  if (box_ || !controller) return;
  auto box = std::make_shared<Box>();
  box->controller = std::move(controller);
  std::weak_ptr<bool> alive = alive_;
  box->sub = box->controller->addListener(
      [this, alive](std::optional<urnet::BittensorConvertSnapshot>) {
        PostToMain([this, alive] {
          const std::shared_ptr<bool> live = alive.lock();
          if (live && *live) Refresh();
        });
      });
  box_ = std::move(box);
  Refresh();
}

void BittensorConvertScreen::CheckNow() {
  if (box_) box_->controller->checkNow();
}

void BittensorConvertScreen::Refresh() {
  if (!box_) return;
  // the controller's own copy, never older than the one the listener carried
  auto snapshot = box_->controller->getSnapshot();
  if (!snapshot) return;
  // a confirm is answered by a snapshot made after it
  if (snapshot->version != snapshot_.version) confirmed_ = false;
  snapshot_ = std::move(*snapshot);
  Apply();
}

// ---- drawing ----------------------------------------------------------------------

BittensorConvertScreen::Figure BittensorConvertScreen::AddFigure(Gtk::Box& box,
                                                                 const Glib::ustring& label) {
  auto* row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  auto* name = key_sheet::MakeLine(label, "ur-key");
  name->set_hexpand(true);
  row->append(*name);
  Figure figure;
  figure.value = Gtk::make_managed<Gtk::Label>();
  figure.value->add_css_class("ur-value");
  figure.value->set_xalign(1);
  row->append(*figure.value);
  box.append(*row);
  return figure;
}

void BittensorConvertScreen::SetFigure(const Figure& figure, const std::string& text,
                                       bool waiting) {
  // the bar takes a figure's width and stands for one on its way; a figure there
  // is nothing to say about yet stays empty
  figure.value->set_text(waiting ? std::string("0.000000 TAO") : text);
  kit::SetAccessibleLabel(*figure.value, waiting ? std::string("…") : text);
  kit::SetSkeleton(*figure.value, waiting);
}

void BittensorConvertScreen::Apply() {
  const urnet::BittensorConvertSnapshot& convert = snapshot_;
  const bool loading = convert.screen == urnet::BittensorConvertScreenLoading;
  const bool form = loading || convert.screen == urnet::BittensorConvertScreenForm;
  kit::SetBusy(*column_, loading);
  kit::SetTextOrCollapse(*title_, ConvertText(convert.title_id, convert));
  kit::SetTextOrCollapse(*body_, ConvertText(convert.body_id, convert));

  form_->set_visible(form);
  figures_->set_visible(form);
  if (drawnGeneration_ != convert.amount_generation) {
    drawnGeneration_ = convert.amount_generation;
    settingAmount_ = true;
    amount_->set_text(convert.amount_text);
    amount_->set_position(-1);
    settingAmount_ = false;
  }
  amount_->set_sensitive(convert.can_edit);
  max_->set_sensitive(convert.can_use_max);
  SetFigure(balance_, convert.balance_text, convert.balance_text.empty() && loading);
  SetFigure(receive_, convert.receive_text, convert.estimating);
  SetFigure(minimum_, convert.minimum_text, convert.estimating);
  SetFigure(fee_, convert.fee_text, convert.estimating);
  SetFigure(price_, convert.price_text,
            convert.price_text.empty() && (loading || convert.estimating));
  kit::SetTextOrCollapse(*feeNote_, ConvertText(convert.fee_note_id, convert));
  kit::SetTextOrCollapse(*remainderNote_, ConvertText(convert.remainder_note_id, convert));

  kit::SetTextOrCollapse(*error_, ConvertText(convert.error_id, convert));
  ApplyAction();
  SetBittensorFundsDisclaimer(*disclaimer_, convert.funds_disclaimer);
}

void BittensorConvertScreen::ApplyAction() {
  action_.Set(snapshot_.action.empty() ? std::string()
                                       : ConvertText(snapshot_.action_label_id, snapshot_),
              ActionReady(), snapshot_.busy);
}

bool BittensorConvertScreen::ActionReady() const {
  if (!snapshot_.action_enabled || confirmed_) return false;
  // a snapshot carries the amount it is for, exactly as it was typed: until the
  // one for the newest edit is here, Convert would sell another amount
  return snapshot_.action != urnet::BittensorConvertActionConfirm ||
         amount_->get_text().raw() == snapshot_.amount_text;
}

// ---- the action ---------------------------------------------------------------------

void BittensorConvertScreen::OnAction() {
  if (!ActionReady() || snapshot_.busy) return;
  const std::string action = snapshot_.action;
  if (action == urnet::BittensorConvertActionDone) {
    close();
    return;
  }
  if (!box_) return;
  if (action == urnet::BittensorConvertActionConfirm) {
    // off from here until a newer snapshot: a second press has nothing to confirm
    confirmed_ = true;
    ApplyAction();
    box_->controller->confirm();
  } else if (action == urnet::BittensorConvertActionStartOver) {
    box_->controller->startOver();
  } else if (action == urnet::BittensorConvertActionRetry) {
    box_->controller->checkNow();
  }
}

}  // namespace urnw
