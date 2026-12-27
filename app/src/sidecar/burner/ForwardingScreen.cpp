// Forwarding, in Mail tools: copies of new mail go to one address outside the network, after
// a code from there. Which mail goes on, how many a day and what may be done now is the
// sdk's (sidecar_mail_forwarding_view_controller.go). Nothing starts or changes where copies
// go without a question first.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerRules.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using Forwarding = urnet::SidecarMailForwardingViewController;
using ForwardingSnapshot = urnet::SidecarMailForwardingSnapshot;
using Source = urnet::SidecarMailForwardingSource;

// So many tries are left at first, and the person hears of them from the first wrong code on.
constexpr int64_t kTries = 5;

Words RefusedWords(const std::string& id) {
  if (id == urnet::SidecarMailErrorForwardAddress)
    return {"burner_forwarding_error_address", "Enter one address outside your network."};
  if (id == urnet::SidecarMailErrorForwardCode)
    return {"burner_forwarding_error_code", "That isn’t the code."};
  if (id == urnet::SidecarMailErrorForwardNoCode)
    return {"burner_forwarding_error_no_code",
            "That code doesn’t work anymore. Send a new one."};
  if (id == urnet::SidecarMailErrorForwardSource)
    return {"burner_forwarding_error_source",
            "An address you chose isn’t yours anymore. Look at the list again."};
  if (id == urnet::SidecarMailErrorForwardNotSent)
    return {"burner_forwarding_error_not_sent",
            "The code wasn’t sent. Your network can’t send mail to other networks right now."};
  return {"models_change_failed", "The change wasn’t saved. Try again."};
}

class ForwardingScreen : public Screen {
 public:
  explicit ForwardingScreen(const ScreenContext& context)
      : Screen(context, T_("burner_forwarding", "Forwarding")) {
    EnsureBurnerCss();
    column().AddNote(T_("burner_forwarding_line",
                        "Copies of new mail go to one address outside your network. The "
                        "originals stay here."));
    column().AddNote(T_("burner_forwarding_spam", "Mail marked as spam isn’t forwarded."));
    page_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*page_, 4);
    read_->OnRetry([this] { Act([](const Forwarding& c) { c.refresh(); }); });
    column().AddBlock(*read_);

    stands_ = page_->AddGroup();
    state_ = Gtk::make_managed<Row>();
    state_->ShowWhole();
    state_->SetNoteLines(-1);
    stands_->Add(*state_);

    address_ = Gtk::make_managed<TextField>(T_("burner_forwarding_address", "Forward to"));
    address_->entry().set_input_purpose(Gtk::InputPurpose::EMAIL);
    address_->entry().set_direction(Gtk::TextDirection::LTR);
    address_->onEdit = [this](const std::string& text) {
      Act([text](const Forwarding& c) { c.editAddress(text); });
    };
    page_->AddBlock(*address_);
    invalid_ = MakeNote(T_("burner_forwarding_error_address",
                           "Enter one address outside your network."));
    SetTone(*invalid_, Tone::Danger);
    page_->AddBlock(*invalid_);

    page_->AddTitle(T_("burner_forwarding_sources", "Mail that came to"));
    search_ = MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& query) {
      Act([query](const Forwarding& c) { c.search(query); });
    });
    page_->AddBlock(*search_);
    page_->AddCard(sources_);
    more_ = Gtk::make_managed<MoreRows>([this] { Act([](const Forwarding& c) { c.loadMore(); }); });
    page_->AddBlock(*more_);

    said_ = MakeNote({});
    page_->AddBlock(*said_);
    send_ = MakeButton(ButtonKind::Primary,
                       {T_("burner_forwarding_send_code", "Send code"), [this] {
                          Ask(address_->text(), [](const Forwarding& c) { c.sendCode(); });
                        }});
    save_ = MakeButton(ButtonKind::Primary, {T_("save", "Save"), [this] {
                                               Ask(to_, [](const Forwarding& c) { c.save(); });
                                             }});
    MakeCodePart();
    off_ = MakeButton(ButtonKind::Secondary,
                      {T_("burner_forwarding_turn_off", "Turn off forwarding"),
                       [this] { Act([](const Forwarding& c) { c.turnOff(); }); }});
    for (Gtk::Widget* each : {static_cast<Gtk::Widget*>(send_), static_cast<Gtk::Widget*>(save_),
                              static_cast<Gtk::Widget*>(&code_), static_cast<Gtk::Widget*>(off_)})
      page_->AddBlock(*each);
  }

  void Connect() {
    forwarding_ = &Hold<Forwarding, ForwardingSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openMailForwardingViewController(api);
        },
        [this](const ForwardingSnapshot* snapshot) { Draw(snapshot); });
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const ForwardingSnapshot* snapshot) {
    ReadWords words;
    words.empty = words.unavailable =
        T_("burner_unavailable", "Mail isn’t available right now.");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    read_->Show(ViewOf(snapshot ? snapshot->read : std::nullopt, words));
    if (!snapshot) return;
    to_ = snapshot->to;
    DrawState(*snapshot);
    if (address_->text() != snapshot->address && !gtk_widget_has_focus(Inside()))
      address_->Fill(snapshot->address);
    invalid_->set_visible(snapshot->address_invalid);
    DrawSources(*snapshot);
    DrawActs(*snapshot);
  }

 private:
  void Act(std::function<void(const Forwarding&)> act) {
    if (forwarding_) forwarding_->Act(std::move(act));
  }

  // The field's own text widget, which has the focus while the person types.
  GtkWidget* Inside() {
    GtkEditable* inside = gtk_editable_get_delegate(GTK_EDITABLE(address_->entry().gobj()));
    return inside ? GTK_WIDGET(inside) : GTK_WIDGET(address_->entry().gobj());
  }

  // Copies of the person's mail leave the network with it.
  void Ask(const std::string& address, std::function<void(const Forwarding&)> act) {
    Confirm(*this,
            {Format(T_("burner_forwarding_ask", "Forward mail to {}?"), AddressText(address)),
             T_("burner_forwarding_ask_line",
                "Whoever reads that mailbox can read these copies. They leave your network and "
                "its protection."),
             T_("settings_confirm_do", "Confirm")},
            [this, act = std::move(act)] { Act(act); });
  }

  void MakeCodePart() {
    sent_ = MakeNote({});
    code_.append(*sent_);
    typed_ = Gtk::make_managed<TextField>(T_("code", "Code"));
    typed_->entry().set_input_purpose(Gtk::InputPurpose::DIGITS);
    typed_->entry().set_direction(Gtk::TextDirection::LTR);
    const auto confirm = [this] {
      const std::string code = typed_->text();
      if (confirm_->get_sensitive() && !code.empty())
        Act([code](const Forwarding& c) { c.confirm(code); });
    };
    typed_->onEnter = confirm;
    code_.append(*typed_);
    tries_ = MakeNote({});
    code_.append(*tries_);
    auto* foot = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    confirm_ = MakeButton(ButtonKind::Primary, {T_("save", "Save"), confirm});
    drop_ = MakeButton(ButtonKind::Text,
                       {T_("burner_forwarding_drop_code", "Don’t use this code"),
                        [this] { Act([](const Forwarding& c) { c.dropCode(); }); }});
    foot->append(*confirm_);
    foot->append(*drop_);
    code_.append(*foot);
    code_.set_visible(false);
  }

  void DrawState(const ForwardingSnapshot& snapshot) {
    const bool on = snapshot.state_id == urnet::SidecarMailForwardingOn;
    const bool paused = snapshot.state_id == urnet::SidecarMailForwardingPaused;
    stands_->set_visible(on || paused);
    if (!on && !paused) return;
    const std::string to = AddressText(snapshot.to);
    state_->SetTitle(Format(T_("burner_forwarding_to", "New mail goes to {}."), to));
    std::string note;
    if (on) {
      note = Format(T_("burner_forwarding_today", "Today: {0} of {1}"),
                    CountText(snapshot.today_count), CountText(snapshot.limit_count));
      if (0 < snapshot.left_count)
        note += "\n" + Format(T_("burner_forwarding_left",
                                 "Not forwarded today, because the limit is reached: {}"),
                              CountText(snapshot.left_count));
    } else if (snapshot.paused_reason_id == urnet::SidecarMailForwardingStopped) {
      note = Format(T_("burner_forwarding_paused_stopped",
                       "Paused, because {} asked to stop. To start again, send a new code."),
                    to);
    } else if (snapshot.paused_reason_id == urnet::SidecarMailForwardingRefused) {
      note = Format(T_("burner_forwarding_paused_refused",
                       "Paused, because the mail server of {} refused the last messages. To "
                       "start again, send a new code."),
                    to);
    } else {
      note = T_("burner_paused", "Paused");
    }
    state_->SetNote(note);
  }

  void DrawSources(const ForwardingSnapshot& snapshot) {
    held_.Take(snapshot.list, snapshot.sources);
    search_->set_visible(snapshot.can_search);
    std::vector<KeyedRows::Item> rows;
    // the sdk's own order: addresses, then categories
    for (const Source& source : held_.rows()) {
      rows.push_back({source.key, std::to_string(source.version), [this, source](Row& row) {
                        const std::string name = TheirText(source.name);
                        row.ShowWhole();
                        row.SetTitle(name.empty() ? AddressText(source.address) : name);
                        row.SetNote(name.empty() ? std::string() : AddressText(source.address));
                        row.SetSwitch(source.on, [this, key = source.key](bool on) {
                          Act([key, on](const Forwarding& c) { c.setSource(key, on); });
                        });
                      }});
    }
    sources_.Show(rows);
    more_->Show(held_.end());
  }

  void DrawActs(const ForwardingSnapshot& snapshot) {
    const bool runs = snapshot.task && snapshot.task->state == urnet::SidecarMailTaskRunning;
    const auto show = [&](Gtk::Button& button, bool can, const char* kind) {
      const bool busy = runs && snapshot.task_kind == kind;
      button.set_visible(can || busy);
      button.set_sensitive(can && !runs);
      SetButtonBusy(button, busy);
    };
    show(*send_, snapshot.can_send_code, urnet::SidecarMailForwardingTaskSendCode);
    show(*save_, snapshot.can_save, urnet::SidecarMailForwardingTaskSave);
    show(*off_, snapshot.can_turn_off, urnet::SidecarMailForwardingTaskTurnOff);
    ShowSaid(*said_, TaskText(snapshot.task, {{"burner_group_write_unknown",
                                               "Couldn’t confirm the change."},
                                              RefusedWords}));
    if (codeTo_ != snapshot.code_to) {
      codeTo_ = snapshot.code_to;
      typed_->Fill("");
    }
    code_.set_visible(!codeTo_.empty());
    if (codeTo_.empty()) return;
    sent_->set_text(Format(T_("burner_forwarding_code_sent",
                              "A code was sent to {}. Enter it on this device."),
                           AddressText(codeTo_)));
    tries_->set_text(Format(T_("burner_forwarding_tries", "Tries left: {}"),
                            CountText(snapshot.tries_left)));
    tries_->set_visible(snapshot.tries_left < kTries);
    confirm_->set_sensitive(snapshot.can_confirm && !runs);
    SetButtonBusy(*confirm_, runs && snapshot.task_kind == urnet::SidecarMailForwardingTaskConfirm);
    drop_->set_sensitive(!runs);
  }

  ControllerHolder<Forwarding, ForwardingSnapshot>* forwarding_ = nullptr;
  HeldRows<Source> held_;
  std::string to_;
  std::string codeTo_;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  Group* stands_ = nullptr;
  Row* state_ = nullptr;
  TextField* address_ = nullptr;
  Gtk::Label* invalid_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  KeyedRows sources_;
  MoreRows* more_ = nullptr;
  Gtk::Label* said_ = nullptr;
  Gtk::Button* send_ = nullptr;
  Gtk::Button* save_ = nullptr;
  Gtk::Box code_{Gtk::Orientation::VERTICAL, 12};
  Gtk::Label* sent_ = nullptr;
  TextField* typed_ = nullptr;
  Gtk::Label* tries_ = nullptr;
  Gtk::Button* confirm_ = nullptr;
  Gtk::Button* drop_ = nullptr;
  Gtk::Button* off_ = nullptr;
};

}  // namespace

std::string ForwardingWords(const std::string& id) {
  if (id == urnet::SidecarMailForwardingOff) return T_("off", "Off");
  if (id == urnet::SidecarMailForwardingOn) return T_("on", "On");
  if (id == urnet::SidecarMailForwardingPaused) return T_("burner_paused", "Paused");
  return {};
}

Screen* MakeForwarding(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<ForwardingScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewForwarding(const ScreenContext& context, const std::string& forwarding) {
  auto* screen = Gtk::make_managed<ForwardingScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<ForwardingSnapshot>(forwarding);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
