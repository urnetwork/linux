// The Outbox: what was written and not sent, what waits for an approval, what did not
// go, and what is on its way. A press opens it where it was left.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <vector>

#include "I18n.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using Outbox = urnet::SidecarMailOutboxViewController;
using OutboxSnapshot = urnet::SidecarMailOutboxSnapshot;

class OutboxScreen : public Screen {
 public:
  explicit OutboxScreen(const ScreenContext& context)
      : Screen(context, T_("burner_outbox", "Outbox")) {
    page_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*page_, 2);
    column().AddBlock(*read_);
    rows_ = Gtk::make_managed<KeyedRows>();
    page_->AddCard(*rows_);
    line_ = page_->AddNote({});
  }

  void Connect() {
    Hold<Outbox, OutboxSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openMailOutboxViewController(api);
        },
        [this](const OutboxSnapshot* snapshot) { Draw(snapshot); });
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const OutboxSnapshot* snapshot) {
    if (!snapshot) {
      ReadWords words;
      words.unavailable = T_("burner_unavailable", "Mail isn’t available right now.");
      read_->Show(ViewOf(std::nullopt, words));
      return;
    }
    // on this device, or by the app alone while it is open
    line_->set_text(snapshot->kept
                        ? T_("burner_outbox_kept", "What you haven’t sent is kept on this device.")
                        : T_("burner_outbox_line", "Kept only while the app is open."));
    held_.Take(snapshot->list, snapshot->rows);
    if (held_.empty()) {
      read_->ShowMessage(T_("burner_outbox_empty", "Nothing is waiting to go out."));
    } else {
      read_->Show(ReadView{ReadBody::Content, {}, false, Staleness::None, 0});
    }
    std::vector<KeyedRows::Item> rows;
    for (const auto& message : held_.rows()) {
      rows.push_back(
          {message.key, std::to_string(message.version), [this, message](Row& row) {
             row.SetTitle(TitleOf(message));
             row.ShowWhole();
             const std::string subject = TheirText(message.subject);
             row.SetNote(subject.empty() ? T_("burner_no_subject", "No subject") : subject);
             const Line state = OutboxState(message.state);
             row.SetChip(Say_(state.words), ToneOf(state.say));
             row.OnPress([this, key = message.key] { context().open({place::kKept, key}); });
           }});
    }
    rows_->Show(rows);
  }

 private:
  static std::string TitleOf(const urnet::SidecarMailOutboxRow& message) {
    std::vector<std::string> names;
    if (message.recipients) {
      for (const std::string& address : *message.recipients) names.push_back(AddressText(address));
    }
    if (names.empty()) return T_("burner_no_recipient", "No recipient yet");
    return NamesText(names, message.recipient_count - static_cast<int64_t>(names.size()));
  }

  HeldRows<urnet::SidecarMailOutboxRow> held_;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  KeyedRows* rows_ = nullptr;
  Gtk::Label* line_ = nullptr;
};

}  // namespace

Screen* MakeOutbox(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<OutboxScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewOutbox(const ScreenContext& context, const std::string& outbox) {
  auto* screen = Gtk::make_managed<OutboxScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<OutboxSnapshot>(outbox);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
