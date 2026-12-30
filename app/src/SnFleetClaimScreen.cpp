// SPDX-License-Identifier: MPL-2.0
#include "SnFleetClaimScreen.hpp"

#include <adwaita.h>

#include <algorithm>

#include "BittensorKeyText.hpp"
#include "I18n.hpp"
#include "SnFleetClaimWords.hpp"
#include "Ui.hpp"

namespace urnw {
namespace {

constexpr int kCopiedResetMs = 2000;

}  // namespace

SnFleetClaimScreen::SnFleetClaimScreen(SnFleetClaimHost& host) : host_(host) {
  set_title(T_("top200", "Top 200"));
  column_ = key_sheet::MakeColumn(*this);
  Gtk::Box& column = *column_;
  column.append(*key_sheet::MakeLine(T_("top200", "Top 200"), "ur-step-heading"));

  // the state's place until the first answer: a title and two lines
  skeleton_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  skeleton_->append(*kit::MakeSkeletonLabel("Your spot is claimed", "ur-body-large"));
  skeleton_->append(*kit::MakeSkeletonLabel("It renews by itself if you open the app", "ur-body"));
  skeleton_->append(*kit::MakeSkeletonLabel("on this device at least once", "ur-body"));
  column.append(*skeleton_);

  title_ = key_sheet::MakeLine({}, "ur-body-large");
  title_->add_css_class("ur-key-strong");
  column.append(*title_);
  body_ = key_sheet::MakeLine({}, "ur-body");
  column.append(*body_);
  // the counts are in the body: the bar adds nothing a screen reader misses
  progress_ = Gtk::make_managed<Gtk::ProgressBar>();
  progress_->add_css_class("ur-key-progress");
  kit::MarkDecorative(*progress_);
  column.append(*progress_);
  detail_ = key_sheet::MakeLine({}, "ur-body");
  column.append(*detail_);
  stillToUpdate_ = key_sheet::MakeLine({}, "ur-body");
  column.append(*stillToUpdate_);

  warning_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  warning_->add_css_class("ur-key-notice");
  warning_->add_css_class("ur-key-notice-warn");
  auto* icon = Gtk::make_managed<Gtk::Image>();
  icon->set_from_icon_name("dialog-warning-symbolic");
  icon->set_valign(Gtk::Align::START);
  icon->add_css_class("ur-key-icon-warn");
  kit::MarkDecorative(*icon);
  warning_->append(*icon);
  warningText_ = key_sheet::MakeLine({}, "ur-body");
  warningText_->set_hexpand(true);
  warning_->append(*warningText_);
  column.append(*warning_);

  command_ = key_sheet::MakeCode();
  command_->add_css_class("ur-card-bordered");
  column.append(*command_);
  address_ = key_sheet::MakeCode();
  column.append(*address_);
  copyAddress_ = key_sheet::MakeLink(T_("crypto_invoice_copy_address", "Copy address"));
  copyAddress_->signal_clicked().connect([this] { CopyAddress(); });
  column.append(*copyAddress_);

  walletLine_ = key_sheet::MakeLine({}, "ur-body");
  column.append(*walletLine_);
  action_ = key_sheet::MakeWorkButton();
  action_.root->signal_clicked().connect([this] { OnAction(); });
  column.append(*action_.root);
  guide_ = key_sheet::MakeLink(Glib::ustring(T_("learn_more", "Learn more")) +
                               "\xC2\xA0\xE2\x86\x97");
  guide_->signal_clicked().connect([this] {
    const std::string url = host_.Snapshot().guide_url;
    if (!url.empty() && on_open_link) on_open_link(url);
  });
  column.append(*guide_);

  // this device's own place in the spot
  device_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  device_->append(*kit::MakeDivider());
  device_->append(*key_sheet::MakeLine(T_("top200_sign_this_device", "This device"), "ur-caption"));
  deviceText_ = key_sheet::MakeLine({}, "ur-body");
  device_->append(*deviceText_);
  auto* deviceLine = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  deviceAction_ = key_sheet::MakeLink({});
  deviceAction_->signal_clicked().connect([this] { OnDeviceAction(); });
  deviceLine->append(*deviceAction_);
  deviceSpinner_ = Gtk::make_managed<Gtk::Spinner>();
  deviceSpinner_->set_halign(Gtk::Align::CENTER);
  deviceSpinner_->set_valign(Gtk::Align::CENTER);
  deviceLine->append(*deviceSpinner_);
  device_->append(*deviceLine);
  column.append(*device_);

  disclaimer_ = MakeBittensorFundsDisclaimer(/*boxed=*/true);
  column.append(*disclaimer_);

  // the screen's own time on screen is what the SDK is told, whoever closes it
  // (this window's own teardown may unmap it once more: the destructor has told
  // the host by then)
  const auto shown = [host = &host_, alive = alive_](bool on) {
    if (*alive) host->SetScreenShown(on);
  };
  signal_map().connect([shown] { shown(true); });
  signal_unmap().connect([shown] { shown(false); });
  Apply();
}

SnFleetClaimScreen::~SnFleetClaimScreen() {
  *alive_ = false;
  commandCopiedReset_.disconnect();
  addressCopiedReset_.disconnect();
  if (leaveDialog_ != nullptr) {
    g_object_remove_weak_pointer(G_OBJECT(leaveDialog_), reinterpret_cast<gpointer*>(&leaveDialog_));
    gtk_window_destroy(GTK_WINDOW(leaveDialog_));
  }
  host_.SetScreenShown(false);
}

// ---- drawing ----------------------------------------------------------------------

void SnFleetClaimScreen::Apply() {
  const urnet::SnFleetClaimSnapshot& claim = host_.Snapshot();
  const bool loading = !claim.loaded || claim.screen == urnet::SnFleetClaimScreenLoading;
  skeleton_->set_visible(loading);
  kit::SetBusy(*column_, loading);
  kit::SetTextOrCollapse(*title_, FleetClaimText(claim.title_id, claim));
  kit::SetTextOrCollapse(*body_, FleetClaimText(claim.body_id, claim));
  kit::SetTextOrCollapse(*detail_, FleetClaimText(claim.detail_id, claim));
  kit::SetTextOrCollapse(*stillToUpdate_, FleetClaimStillToUpdateText(claim));
  const std::string warning = FleetClaimText(claim.warning_id, claim);
  warningText_->set_text(warning);
  warning_->set_visible(!warning.empty());
  progress_->set_visible(claim.shows_progress);
  progress_->set_fraction(claim.chosen <= 0 ? 0.0
                                            : std::clamp(static_cast<double>(claim.ready) /
                                                             static_cast<double>(claim.chosen),
                                                         0.0, 1.0));
  kit::SetTextOrCollapse(*command_, claim.wallet_command);
  kit::SetTextOrCollapse(*address_, claim.address_text);
  copyAddress_->set_visible(!claim.address_text.empty());
  guide_->set_visible(!claim.guide_url.empty());
  ApplyAction(claim);
  ApplyDevice(claim);
  SetBittensorFundsDisclaimer(*disclaimer_, claim.funds_disclaimer);
}

void SnFleetClaimScreen::ApplyAction(const urnet::SnFleetClaimSnapshot& claim) {
  const bool signing = claim.action == urnet::SnFleetClaimActionSignInWallet;
  // the wallet step is over once the claim asks for something else
  if (!signing) walletNote_.clear();
  kit::SetTextOrCollapse(*walletLine_, walletNote_);
  if (claim.action.empty()) {
    action_.Set({}, false, false);
    return;
  }
  const bool copied = commandCopied_ && claim.action == urnet::SnFleetClaimActionCopyCommand;
  action_.Set(copied ? Glib::ustring(T_("copied", "Copied!"))
                     : Glib::ustring(FleetClaimLabel(claim.action_label_id)),
              claim.action_enabled, claim.busy);
}

void SnFleetClaimScreen::ApplyDevice(const urnet::SnFleetClaimSnapshot& claim) {
  const std::string text = FleetClaimDeviceText(claim);
  device_->set_visible(!text.empty());
  deviceText_->set_text(text);
  deviceAction_->set_label(FleetClaimLabel(claim.device_action_label_id));
  deviceAction_->set_visible(!claim.device_action.empty());
  deviceAction_->set_sensitive(!claim.device_busy);
  deviceSpinner_->set_visible(claim.device_busy);
  deviceSpinner_->set_spinning(claim.device_busy);
}

void SnFleetClaimScreen::SetWalletNote(const Glib::ustring& text, bool failed) {
  walletNote_ = text;
  if (failed) {
    walletLine_->add_css_class("ur-danger-text");
  } else {
    walletLine_->remove_css_class("ur-danger-text");
  }
  Apply();
}

// ---- the actions --------------------------------------------------------------------

void SnFleetClaimScreen::OnAction() {
  const urnet::SnFleetClaimSnapshot& claim = host_.Snapshot();
  if (!claim.action_enabled || claim.busy) return;
  const std::string action = claim.action;
  if (action == urnet::SnFleetClaimActionTap) {
    host_.Tap();
  } else if (action == urnet::SnFleetClaimActionSetUpPayouts) {
    if (on_set_up_payouts) on_set_up_payouts();
  } else if (action == urnet::SnFleetClaimActionSeeBoard) {
    if (on_see_board) on_see_board();
  } else if (action == urnet::SnFleetClaimActionSignInWallet) {
    if (on_sign_in_wallet) on_sign_in_wallet();
  } else if (action == urnet::SnFleetClaimActionCopyCommand) {
    CopyCommand();
  }
}

void SnFleetClaimScreen::OnDeviceAction() {
  const urnet::SnFleetClaimSnapshot& claim = host_.Snapshot();
  if (claim.device_busy) return;
  if (claim.device_action == urnet::SnFleetClaimDeviceActionLeave) {
    ConfirmLeave();
  } else if (claim.device_action == urnet::SnFleetClaimDeviceActionRejoin) {
    host_.Rejoin();
  }
}

void SnFleetClaimScreen::CopyCommand() {
  const std::string command = host_.Snapshot().wallet_command;
  if (command.empty()) return;
  get_clipboard()->set_text(command);
  commandCopied_ = true;
  commandCopiedReset_.disconnect();
  commandCopiedReset_ = Glib::signal_timeout().connect(
      [this]() -> bool {
        commandCopied_ = false;
        Apply();
        return false;
      },
      kCopiedResetMs);
  Apply();
}

void SnFleetClaimScreen::CopyAddress() {
  const std::string address = host_.Snapshot().address_text;
  if (address.empty()) return;
  get_clipboard()->set_text(address);
  copyAddress_->set_label(T_("copied", "Copied!"));
  addressCopiedReset_.disconnect();
  addressCopiedReset_ = Glib::signal_timeout().connect(
      [this]() -> bool {
        copyAddress_->set_label(T_("crypto_invoice_copy_address", "Copy address"));
        return false;
      },
      kCopiedResetMs);
}

// Only the dialog's Take it out leaves; Cancel is the default. The app's
// AdwMessageDialog idiom, its deprecation warnings silenced here only.
void SnFleetClaimScreen::ConfirmLeave() {
  if (leaveDialog_ != nullptr) return;
  const std::string body = FleetClaimLeaveBody(host_.Snapshot());
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  GtkWidget* dialog = adw_message_dialog_new(
      GTK_WINDOW(gobj()), T_("top200_claim_leave_title", "Take this device out?"), body.c_str());
  adw_message_dialog_add_responses(ADW_MESSAGE_DIALOG(dialog), "cancel", T_("cancel", "Cancel"),
                                   "leave", T_("top200_claim_leave_confirm", "Take it out"), nullptr);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "leave",
                                             ADW_RESPONSE_DESTRUCTIVE);
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "cancel");
  adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "cancel");
  G_GNUC_END_IGNORE_DEPRECATIONS
  leaveDialog_ = dialog;
  g_object_add_weak_pointer(G_OBJECT(dialog), reinterpret_cast<gpointer*>(&leaveDialog_));
  struct Ctx {
    SnFleetClaimHost* host;
    std::shared_ptr<bool> alive;
  };
  g_signal_connect_data(
      dialog, "response", G_CALLBACK(+[](AdwMessageDialog*, const char* response, gpointer data) {
        const auto* ctx = static_cast<const Ctx*>(data);
        if (!*ctx->alive || g_strcmp0(response, "leave") != 0) return;
        ctx->host->Leave();
      }),
      new Ctx{&host_, alive_}, +[](gpointer data, GClosure*) { delete static_cast<Ctx*>(data); },
      G_CONNECT_DEFAULT);
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
}

}  // namespace urnw
