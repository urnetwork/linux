// SPDX-License-Identifier: MPL-2.0
#include "CryptoInvoiceView.hpp"
#include "ExternalLaunch.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include <gio/gio.h>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "PaymentMethodRow.hpp"  // PaymentMethodName
#include "Ui.hpp"

namespace urnw {
namespace {

// The code is drawn ink on paper whatever the theme: a scanner reads dark on
// light (ExtenderShareSheet.cpp's rule).
constexpr Rgba kPaper{1.0, 1.0, 1.0, 1.0};
constexpr Rgba kInk{0.0, 0.0, 0.0, 1.0};
// how long a Copy button reads "Copied"
constexpr unsigned kCopiedMillis = 1500;

Gtk::Label* MakeLine(const char* cssClass = nullptr) {
  auto* label = Gtk::make_managed<Gtk::Label>();
  label->set_xalign(0);
  label->set_wrap(true);
  label->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  if (cssClass) label->add_css_class(cssClass);
  return label;
}

}  // namespace

CryptoInvoiceView::CryptoInvoiceView() : Gtk::Box(Gtk::Orientation::VERTICAL, 12) {
  EnsureDrawerCss();

  // 1. the network to send on, named before anything is asked for
  network_ = MakeLine("title-2");
  append(*network_);
  // a coin with no payment link (TAO): nothing fills the amount in for the
  // payer, so the invoice says to send exactly this amount to this address
  byHandLine_ = MakeLine();
  byHandLine_->set_text(T_("crypto_invoice_send_exactly_to_address",
                           "Send exactly this amount to this address."));
  byHandLine_->set_visible(false);
  append(*byHandLine_);

  // 2. the SDK's qr text as a QR (a checked payment URI, or TAO's address
  // alone, with the note saying so), and Open in wallet
  qr_ = Gtk::make_managed<Gtk::DrawingArea>();
  qr_->set_content_width(crypto_pay::kQrMinSide);
  qr_->set_content_height(crypto_pay::kQrMinSide);
  qr_->set_halign(Gtk::Align::CENTER);
  qr_->set_margin_top(4);
  qr_->set_draw_func([this](const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
    DrawQr(cr, width, height);
  });
  // the amount and the address say the same thing to a screen reader
  kit::MarkDecorative(*qr_);
  qr_->set_visible(false);
  append(*qr_);
  noLinkNote_ = MakeLine("dim-label");
  noLinkNote_->add_css_class("caption");
  noLinkNote_->set_justify(Gtk::Justification::CENTER);
  noLinkNote_->set_xalign(0.5f);
  noLinkNote_->set_visible(false);
  append(*noLinkNote_);
  openWallet_ = Gtk::make_managed<Gtk::Button>(T_("crypto_invoice_open_wallet", "Open in wallet"));
  openWallet_->add_css_class("suggested-action");
  openWallet_->add_css_class("pill");
  openWallet_->set_halign(Gtk::Align::CENTER);
  openWallet_->signal_clicked().connect([this] { OpenInWallet(); });
  openWallet_->set_visible(false);
  append(*openWallet_);

  // 3. what to send, where to (with the coin's network warning: a transfer on
  // another network is not credited), and the memo of a coin on Solana
  BuildCopyRow(amount_, T_("crypto_invoice_send_exactly", "Send exactly"));
  BuildCopyRow(address_, T_("crypto_invoice_to_address", "To this address"));
  networkWarning_ = MakeLine("ur-amber");
  networkWarning_->add_css_class("caption");
  networkWarning_->set_visible(false);
  append(*networkWarning_);
  BuildCopyRow(memo_, T_("crypto_invoice_memo", "Memo, if you send by hand"));

  // 4. the quote's time, or its end, with Refresh quote
  countdownRow_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
  countdown_ = MakeLine();
  countdown_->set_hexpand(true);
  countdown_->set_valign(Gtk::Align::CENTER);
  countdownRow_->append(*countdown_);
  expired_ = MakeLine();
  expired_->set_hexpand(true);
  expired_->set_valign(Gtk::Align::CENTER);
  expired_->set_text(T_("crypto_invoice_quote_expired",
                        "This quote expired. Refresh it for a new amount."));
  countdownRow_->append(*expired_);
  // through Bitcoin's confirmation grace (mmm/BTCPAY.md §16.8) the coin's
  // line where the expired one would be, with no Refresh quote: a payment
  // sent before the quote expired may still confirm, at this price
  awaiting_ = MakeLine();
  awaiting_->set_hexpand(true);
  awaiting_->set_valign(Gtk::Align::CENTER);
  awaiting_->set_visible(false);
  countdownRow_->append(*awaiting_);
  refresh_ = Gtk::make_managed<Gtk::Button>(T_("crypto_invoice_refresh_quote", "Refresh quote"));
  refresh_->set_valign(Gtk::Align::CENTER);
  refresh_->signal_clicked().connect([this] {
    if (on_refresh) on_refresh();
  });
  countdownRow_->append(*refresh_);
  countdownRow_->set_visible(false);
  append(*countdownRow_);
  // under the countdown, the coin's line on how long its payment takes to
  // confirm, and that one sent before the quote expires is credited at this
  // price (Bitcoin's)
  confirmationNote_ = MakeLine("dim-label");
  confirmationNote_->add_css_class("caption");
  confirmationNote_->set_visible(false);
  append(*confirmationNote_);

  // 5. the status steps, what is left to send, or the review copy
  steps_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  for (StepRow& row : stepRows_) {
    row.root = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    row.dot = Gtk::make_managed<Gtk::Label>();
    row.dot->set_valign(Gtk::Align::START);
    kit::MarkDecorative(*row.dot);  // the text carries the step
    row.root->append(*row.dot);
    row.text = MakeLine();
    row.text->set_hexpand(true);
    row.root->append(*row.text);
    steps_->append(*row.root);
  }
  steps_->set_visible(false);
  append(*steps_);
  remaining_ = MakeLine();
  remaining_->set_visible(false);
  append(*remaining_);
  review_ = MakeLine();
  review_->set_text(T_("crypto_status_review",
                       "We received a payment that needs a manual check. Contact support and "
                       "we'll sort it out."));
  review_->set_visible(false);
  append(*review_);

  // 6. the wallets that work, and Zcash's exchange note
  wallets_ = MakeLine("dim-label");
  wallets_->add_css_class("caption");
  wallets_->set_visible(false);
  append(*wallets_);
  zcashNote_ = MakeLine("dim-label");
  zcashNote_->add_css_class("caption");
  zcashNote_->set_text(T_("crypto_invoice_zcash_exchange_note",
                          "Exchanges such as Coinbase and Robinhood can't send to this shielded "
                          "address. Send from a shielded wallet."));
  zcashNote_->set_visible(false);
  append(*zcashNote_);
  notice_ = MakeLine("ur-error-text");
  notice_->add_css_class("caption");
  notice_->set_visible(false);
  append(*notice_);

  // 7. the refund code, with Copy, why to keep it, and Save as a text file
  refundCode_ = Gtk::make_managed<RefundCodeView>();
  append(*refundCode_);

  // 8. Pay another way and Close
  auto* actions = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  actions->set_margin_top(8);
  payAnotherWay_ =
      Gtk::make_managed<Gtk::Button>(T_("crypto_invoice_pay_another_way", "Pay another way"));
  payAnotherWay_->add_css_class("flat");
  payAnotherWay_->set_halign(Gtk::Align::START);
  payAnotherWay_->set_hexpand(true);
  payAnotherWay_->signal_clicked().connect([this] {
    if (on_pay_another_way) on_pay_another_way();
  });
  actions->append(*payAnotherWay_);
  close_ = Gtk::make_managed<Gtk::Button>(T_("close", "Close"));
  // right-aligned whether or not Pay another way shows beside it
  close_->set_halign(Gtk::Align::END);
  close_->set_hexpand(true);
  close_->signal_clicked().connect([this] {
    if (on_close) on_close();
  });
  actions->append(*close_);
  append(*actions);
}

CryptoInvoiceView::~CryptoInvoiceView() {
  // a pending "Copied" -> "Copy" must not outlive its button
  for (CopyRow* row : {&amount_, &address_, &memo_}) row->reset.disconnect();
}

void CryptoInvoiceView::BuildCopyRow(CopyRow& row, const Glib::ustring& caption) {
  row.root = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  auto* title = MakeLine("dim-label");
  title->add_css_class("caption");
  title->set_text(caption);
  row.root->append(*title);
  auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  row.value = MakeLine("ur-mono-13");
  row.value->set_hexpand(true);
  row.value->set_valign(Gtk::Align::CENTER);
  row.value->set_selectable(true);
  // A long address or memo breaks anywhere rather than overflowing the sheet,
  // and never with a hyphen: Pango adds one where it breaks a word, and a
  // hyphen read into an address is a wrong address.
  row.value->set_wrap_mode(Pango::WrapMode::CHAR);
  Pango::AttrList attributes;
  auto noHyphens = Pango::Attribute::create_attr_insert_hyphens(false);
  attributes.insert(noHyphens);
  row.value->set_attributes(attributes);
  line->append(*row.value);
  row.copy = Gtk::make_managed<Gtk::Button>(T_("crypto_invoice_copy", "Copy"));
  row.copy->set_valign(Gtk::Align::CENTER);
  // three Copy buttons: each says what it copies to a screen reader
  gtk_accessible_update_property(GTK_ACCESSIBLE(row.copy->gobj()),
                                 GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, caption.c_str(), -1);
  CopyRow* target = &row;
  row.copy->signal_clicked().connect([this, target] { Copy(*target); });
  line->append(*row.copy);
  row.root->append(*line);
  row.root->set_visible(false);
  append(*row.root);
}

void CryptoInvoiceView::SetCopyText(CopyRow& row, const std::string& shown,
                                    const std::string& copied) {
  // the countdown re-renders every second: leave an unchanged value (and its
  // selection) alone
  if (row.value->get_text().raw() != shown) row.value->set_text(shown);
  row.text = copied;
}

Glib::ustring CryptoInvoiceView::IdleCopyLabel(const CopyRow& row) const {
  // a coin paid by hand carries two values over to the wallet: each button
  // names its own
  if (copySaysWhat_ && &row == &amount_) return T_("crypto_invoice_copy_amount", "Copy amount");
  if (copySaysWhat_ && &row == &address_) return T_("crypto_invoice_copy_address", "Copy address");
  return T_("crypto_invoice_copy", "Copy");
}

void CryptoInvoiceView::Copy(CopyRow& row) {
  if (row.text.empty()) return;
  row.copy->get_clipboard()->set_text(row.text);
  row.copy->set_label(T_("crypto_invoice_copied", "Copied"));
  row.reset.disconnect();
  CopyRow* target = &row;
  row.reset = Glib::signal_timeout().connect(
      [this, target] {
        target->copy->set_label(IdleCopyLabel(*target));
        return false;
      },
      kCopiedMillis);
}

void CryptoInvoiceView::Render(const crypto_pay::InvoiceView& invoice) {
  const crypto_pay::InvoicePresentation p = crypto_pay::PresentInvoice(invoice);

  // the coin's lines are the SDK's, looked up as its labels are
  const crypto_pay::CoinLine& network = invoice.lines.networkLine;
  network_->set_text(LabelText(network.key, network.english));
  network_->set_visible(!network.key.empty());
  byHandLine_->set_visible(p.showByHandLine);

  // Only the SDK's qr text is drawn (p.qrText: a URI the SDK's check accepted,
  // or TAO's address alone), and only a checked URI is opened
  // (p.showOpenWallet). The code is encoded once per text, and the canvas
  // sized from its modules so every module is a whole number of pixels.
  const std::string qrText = p.qrText;
  if (qrText != qrText_) {
    qrText_ = qrText;
    qrModules_ = crypto_pay::EncodePaymentQr(qrText);
    const int side = crypto_pay::QrCanvasSide(qrModules_.count);
    qr_->set_content_width(side);
    qr_->set_content_height(side);
    qr_->queue_draw();
  }
  const bool qrDrawn = p.showQr && 0 < qrModules_.count;
  qr_->set_visible(qrDrawn);
  const crypto_pay::CoinLine& note = p.noPaymentLinkNote;
  noLinkNote_->set_text(LabelText(note.key, note.english));
  noLinkNote_->set_visible(qrDrawn && !note.key.empty());
  openUri_ = p.showOpenWallet ? invoice.uri : std::string();
  openWallet_->set_visible(p.showOpenWallet);

  if (p.noPaymentLink != copySaysWhat_) {
    copySaysWhat_ = p.noPaymentLink;
    // a button showing "Copied" takes its label back when its moment ends
    for (CopyRow* row : {&amount_, &address_, &memo_}) {
      if (!row->reset.connected()) row->copy->set_label(IdleCopyLabel(*row));
    }
  }
  // the amount is copied without its ticker: a wallet's amount field takes a
  // number
  SetCopyText(amount_, p.amountText, invoice.amount);
  amount_.root->set_visible(p.showAmount);
  SetCopyText(address_, invoice.address, invoice.address);
  address_.root->set_visible(p.showAddress);
  const crypto_pay::CoinLine& warning = p.networkWarning;
  networkWarning_->set_text(LabelText(warning.key, warning.english));
  networkWarning_->set_visible(p.showNetworkWarning);
  SetCopyText(memo_, invoice.memo, invoice.memo);
  memo_.root->set_visible(p.showMemo);

  countdownRow_->set_visible(p.showCountdown || p.expired || p.showAwaitingConfirmationNote ||
                             p.showRefresh);
  countdown_->set_visible(p.showCountdown);
  if (p.showCountdown) {
    countdown_->set_text(
        Format(T_("crypto_invoice_expires_in", "Quote expires in {}"), p.countdownText));
  }
  expired_->set_visible(p.expired);
  // Bitcoin's confirmation grace: its awaiting line in place of the expired
  // one, and no Refresh quote (p.showRefresh is false through it)
  const crypto_pay::CoinLine& awaiting = p.awaitingConfirmationNote;
  awaiting_->set_text(LabelText(awaiting.key, awaiting.english));
  awaiting_->set_visible(p.showAwaitingConfirmationNote);
  refresh_->set_visible(p.showRefresh);
  refresh_->set_sensitive(p.refreshEnabled);
  const crypto_pay::CoinLine& confirmation = p.confirmationNote;
  confirmationNote_->set_text(LabelText(confirmation.key, confirmation.english));
  confirmationNote_->set_visible(p.showConfirmationNote);

  RenderSteps(p);
  remaining_->set_visible(p.showRemaining);
  if (p.showRemaining) {
    remaining_->set_text(
        Format(T_("crypto_invoice_remaining", "{} more to send"), p.remainingText));
  }
  review_->set_visible(p.review);

  wallets_->set_visible(p.showWallets);
  if (p.showWallets) {
    wallets_->set_text(
        Format(T_("crypto_invoice_wallets", "Wallets that work: {}"), p.walletsText));
  }
  zcashNote_->set_visible(p.zcashNote);

  switch (p.notice) {
    case crypto_pay::InvoiceNotice::None:
      notice_->set_visible(false);
      break;
    case crypto_pay::InvoiceNotice::Unavailable:
      notice_->set_text(Format(T_("crypto_invoice_unavailable",
                                  "Paying with {} is temporarily unavailable. Try again later, or "
                                  "pay another way."),
                               PaymentMethodName(invoice.asset).raw()));
      notice_->set_visible(true);
      break;
    case crypto_pay::InvoiceNotice::Failed:
      notice_->set_text(T_("something_went_wrong_please_try_again_later",
                           "Something went wrong. Please try again later."));
      notice_->set_visible(true);
      break;
  }
  // from the moment the invoice exists while it is open, and once paid while
  // the state still carries it; never for an invoice the server no longer knows
  refundCode_->SetCode(p.showRefundCode ? p.refundCode : std::string());
  payAnotherWay_->set_visible(p.showPayAnotherWay);
}

// ---- the refund code -----------------------------------------------------------

RefundCodeView::RefundCodeView() : Gtk::Box(Gtk::Orientation::VERTICAL, 8) {
  set_margin_top(4);
  // set off from what is above it by a hairline, as ur.io's is
  auto* rule = Gtk::make_managed<Gtk::Separator>(Gtk::Orientation::HORIZONTAL);
  rule->set_margin_bottom(8);
  append(*rule);
  auto* title = MakeLine("heading");
  title->set_text(T_("crypto_refund_code_label", "Your refund code"));
  append(*title);
  auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  value_ = MakeLine("ur-mono-13");
  value_->set_hexpand(true);
  value_->set_valign(Gtk::Align::CENTER);
  value_->set_selectable(true);
  // one long word: it breaks anywhere rather than overflowing, never with a
  // hyphen (a hyphen read into a code is a wrong code), and reads left to
  // right in a right-to-left language too
  value_->set_wrap_mode(Pango::WrapMode::CHAR);
  Pango::AttrList attributes;
  auto noHyphens = Pango::Attribute::create_attr_insert_hyphens(false);
  attributes.insert(noHyphens);
  value_->set_attributes(attributes);
  value_->set_direction(Gtk::TextDirection::LTR);
  line->append(*value_);
  copy_ = Gtk::make_managed<Gtk::Button>(T_("crypto_invoice_copy", "Copy"));
  copy_->set_valign(Gtk::Align::CENTER);
  // the invoice's other Copy buttons beside it: this one says what it copies
  gtk_accessible_update_property(GTK_ACCESSIBLE(copy_->gobj()),
                                 GTK_ACCESSIBLE_PROPERTY_DESCRIPTION,
                                 T_("crypto_refund_code_label", "Your refund code"), -1);
  copy_->signal_clicked().connect([this] { Copy(); });
  line->append(*copy_);
  append(*line);
  // why to keep it: the one line a buyer must not miss
  auto* why = MakeLine();
  why->set_text(T_("crypto_refund_code_why",
                   "Keep it. It's the only way to get a refund: once your payment is final, it "
                   "isn't linked to your account."));
  append(*why);
  auto* save = Gtk::make_managed<Gtk::Button>(T_("crypto_refund_code_save", "Save as a text file"));
  save->add_css_class("flat");
  save->set_halign(Gtk::Align::START);
  save->signal_clicked().connect([this] { Save(); });
  append(*save);
  saveFailed_ = MakeLine("ur-error-text");
  saveFailed_->add_css_class("caption");
  saveFailed_->set_text(T_("something_went_wrong", "Something went wrong."));
  saveFailed_->set_visible(false);
  append(*saveFailed_);
  set_visible(false);
}

RefundCodeView::~RefundCodeView() {
  *alive_ = false;
  // a pending "Copied" -> "Copy" must not outlive its button
  reset_.disconnect();
}

void RefundCodeView::SetCode(const std::string& code) {
  const std::string trimmed = crypto_pay::TrimmedRefundCode(code);
  if (trimmed != code_) {
    code_ = trimmed;
    taken_ = false;
    // the countdown re-renders every second: an unchanged code (and its
    // selection) is left alone
    value_->set_text(code_);
    saveFailed_->set_visible(false);
  }
  set_visible(!code_.empty());
}

void RefundCodeView::Copy() {
  if (code_.empty()) return;
  copy_->get_clipboard()->set_text(code_);
  taken_ = true;
  copy_->set_label(T_("crypto_invoice_copied", "Copied"));
  reset_.disconnect();
  reset_ = Glib::signal_timeout().connect(
      [this] {
        copy_->set_label(T_("crypto_invoice_copy", "Copy"));
        return false;
      },
      kCopiedMillis);
}

void RefundCodeView::Save() {
  if (code_.empty()) return;
  auto* root = dynamic_cast<Gtk::Window*>(get_root());
  if (root == nullptr) return;
  // composed now, in the app's language, from the code on screen
  const std::string text = crypto_pay::RefundCodeFileText(
      T_("crypto_refund_code_label", "Your refund code"), code_,
      T_("crypto_refund_code_why",
         "Keep it. It's the only way to get a refund: once your payment is final, it isn't "
         "linked to your account."));
  saveFailed_->set_visible(false);
  GtkFileDialog* dialog = gtk_file_dialog_new();
  gtk_file_dialog_set_title(dialog, T_("crypto_refund_code_save", "Save as a text file"));
  gtk_file_dialog_set_initial_name(dialog, crypto_pay::kRefundCodeFileName);
  struct SavePayload {
    RefundCodeView* view;
    std::shared_ptr<bool> alive;
    std::string text;
  };
  auto* payload = new SavePayload{this, alive_, text};
  gtk_file_dialog_save(
      dialog, GTK_WINDOW(root->gobj()), nullptr,
      +[](GObject* source, GAsyncResult* result, gpointer data) {
        std::unique_ptr<SavePayload> owned(static_cast<SavePayload*>(data));
        GFile* target = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(source), result, nullptr);
        if (target == nullptr) return;  // dismissed: a cancel is never a failure
        GError* error = nullptr;
        // owner-only, as the SDK keeps its saved invoice: the code claims a refund
        const bool ok =
            g_file_replace_contents(target, owned->text.data(), owned->text.size(), nullptr,
                                    FALSE, G_FILE_CREATE_PRIVATE, nullptr, nullptr,
                                    &error) != FALSE;
        if (!ok) {
          // the error's words only: the code is never logged
          g_warning("crypto invoice: saving the refund code failed: %s",
                    error != nullptr ? error->message : "(no error text)");
        }
        g_clear_error(&error);
        g_object_unref(target);
        if (!*owned->alive) return;  // the view went meanwhile
        owned->view->saveFailed_->set_visible(!ok);
        if (ok) owned->view->taken_ = true;
      },
      payload);
  g_object_unref(dialog);
}

// ---- the steps -------------------------------------------------------------------

void CryptoInvoiceView::RenderSteps(const crypto_pay::InvoicePresentation& p) {
  // the SDK's steps in its order, one row each: which steps there are (two
  // for USDC; confirming only while its count is known) and how each is drawn
  // (a step the payment skipped is done, and once paid every step is) are the
  // SDK's, and the confirming one carries its own counts
  for (StepRow& row : stepRows_) row.root->set_visible(false);
  steps_->set_visible(!p.steps.empty());
  for (size_t index = 0; index < p.steps.size() && index < stepRows_.size(); ++index) {
    const crypto_pay::Step& step = p.steps[index];
    StepRow& row = stepRows_[index];
    Glib::ustring text;
    if (step.status == crypto_pay::kStatusPending) {
      text = T_("crypto_status_waiting", "Waiting for your payment");
    } else if (step.status == crypto_pay::kStatusSeen) {
      text = T_("crypto_status_seen", "Payment seen");
    } else if (step.status == crypto_pay::kStatusConfirming) {
      text = Format(T_("crypto_status_confirming", "Confirming: {0} of {1}"), step.confirmations,
                    step.confirmationsRequired);
    } else if (step.status == crypto_pay::kStatusPaid) {
      text = T_("crypto_status_paid", "Paid. Thank you!");
    } else {
      continue;  // a step this app has no line for
    }
    const bool done = step.progress == crypto_pay::kStepDone;
    const bool current = step.progress == crypto_pay::kStepCurrent;
    const ThemedRgba* color = done ? &kUrGreen : current ? &kUrPink : &kUrTextFaint;
    const char* mark = done || current ? "●" : "○";
    row.dot->set_markup("<span foreground='" + HexForMarkup(*color) + "'>" + mark + "</span>");
    if (row.text->get_text() != text) row.text->set_text(text);
    if (current) {
      row.text->add_css_class("heading");
    } else {
      row.text->remove_css_class("heading");
    }
    if (!done && !current) {
      row.text->add_css_class("dim-label");
    } else {
      row.text->remove_css_class("dim-label");
    }
    row.root->set_visible(true);
  }
}

void CryptoInvoiceView::DrawQr(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) {
  const int side = std::min(width, height);
  if (side <= 0) return;
  cr->set_source_rgba(kPaper.r, kPaper.g, kPaper.b, kPaper.a);
  cr->rectangle(0, 0, side, side);
  cr->fill();
  const int count = qrModules_.count;
  // whole pixels per module, or the edges antialias and the code stops
  // scanning (crypto_pay::QrModulePixels)
  const int unit = crypto_pay::QrModulePixels(side, count);
  if (unit < 1) return;  // no room: the address and amount carry the invoice
  const int drawn = unit * (count + 2 * crypto_pay::kQrQuietModules);
  const double origin = std::floor((side - drawn) / 2.0);
  cr->set_source_rgba(kInk.r, kInk.g, kInk.b, kInk.a);
  for (int y = 0; y < count; ++y) {
    for (int x = 0; x < count; ++x) {
      if (!qrModules_.Dark(x, y)) continue;
      cr->rectangle(origin + (x + crypto_pay::kQrQuietModules) * unit,
                    origin + (y + crypto_pay::kQrQuietModules) * unit, unit, unit);
    }
  }
  cr->fill();
}

void CryptoInvoiceView::OpenInWallet() {
  // only a URI that passed the SDK's check is ever handed on (Render)
  if (openUri_.empty()) return;
  // the desktop's handler for the coin's scheme (monero:, zcash:, solana:),
  // through the OpenURI portal or a scope of its own, never this app's
  // (ExternalLaunch.hpp). No wallet app takes it: the QR stays on screen for a
  // phone, and nothing alarming is said.
  if (!ext_launch::OpenUri(openUri_)) {
    g_debug("crypto invoice: no wallet app opened");
  }
}

}  // namespace urnw
