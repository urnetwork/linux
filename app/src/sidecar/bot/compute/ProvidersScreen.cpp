// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/ProvidersScreen.hpp"

#include <algorithm>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarModelProvidersViewController;
using ProviderRow = urnet::SidecarModelProviderRow;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

}  // namespace

ProvidersScreen::ProvidersScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("overrun_title", "Model providers"), std::move(link)),
      act_([this](std::function<void(const Controller&)> act) { Act(std::move(act)); }),
      question_(act_),
      calls_(ListWindow::Newest::Top, T_("overrun_title", "Model providers")) {
  const auto retry = [this] { Act([](const Controller& c) { c.refresh(); }); };
  column().AddCard(failed_);
  column().AddBlock(read_);
  read_.OnRetry(retry);
  none_ = column().AddNote(T_("overrun_none", "No stopped or paused providers."));
  // in the order that they need attention
  const std::vector<std::pair<std::string, Glib::ustring>> states = {
      {urnet::SidecarModelProviderPaused, T_("burner_paused", "Paused")},
      {urnet::SidecarModelProviderStopped, T_("bot_run_stopped", "Stopped")},
      {urnet::SidecarModelProviderKept, T_("overrun_kept", "Kept after an overrun")},
      {urnet::SidecarModelProviderInUse, T_("overrun_active", "In use")}};
  for (const auto& [id, name] : states) {
    State state{id, column().AddTitle(name), Gtk::make_managed<KeyedGroup>()};
    column().AddCard(*state.rows);
    states_.push_back(state);
  }
  admins_ = column().AddNote(T_("overrun_admins", "Your network’s admins decide"));
  hardwareTitle_ = column().AddTitle(T_("overrun_hardware", "Verified hardware"));
  column().AddCard(hardware_);
  never_ = column().AddNote(T_("overrun_never", "Never charged past a budget"));

  head_.SetUnder(12);
  head_.AddCard(openFailed_);
  head_.AddCard(question_);
  head_.AddCard(state_);
  note_ = head_.AddNote({});
  head_.AddBlock(answers_);
  total_ = head_.AddTitle({});
  head_.AddBlock(callsRead_);
  callsRead_.OnRetry(retry);
  calls_.failed = T_("overrun_calls_unread", "The calls couldn’t be read.");
  calls_.MakeCards(
      [this](Row& row, const urnet::SidecarModelOverrunRow& call) { DrawCall(row, call); });
  calls_.SetHead(head_);
  calls_.onOlder = [this] { Act([](const Controller& c) { c.loadOlder(); }); };
  calls_.onNewer = [this] { Act([](const Controller& c) { c.loadNewer(); }); };
  calls_.onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };

  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openModelProvidersViewController(api);
  });
}

void ProvidersScreen::Draw(const urnet::SidecarModelProvidersSnapshot* snapshot) {
  if (snapshot && !std::exchange(asked_, true) && !route().argument.empty()) {
    Act([provider = route().argument](const Controller& c) { c.openProvider(provider); });
  }
  DrawList(snapshot);
  if (snapshot && snapshot->open) {
    openName_ = snapshot->open->name;
    DrawOpen(*snapshot);
    OpenInner(
        snapshot->open->key, Shown(openName_),
        [this] { Act([](const Controller& c) { c.closeProvider(); }); }, &calls_);
  } else {
    CloseInner();
  }
  KeepProviderAsk(ask_, *this, snapshot, act_);
}

void ProvidersScreen::DrawList(const urnet::SidecarModelProvidersSnapshot* snapshot) {
  const ReadView view =
      ReadViewFor(snapshot, ReadWords{T_("overrun_none", "No stopped or paused providers."),
                                      T_("overrun_unread",
                                         "The providers couldn’t be "
                                         "read.")});
  const bool content = view.body == ReadBody::Content;
  read_.Show(view);
  const Action gotIt{T_("got_it", "Got it"),
                     [this] { Act([](const Controller& c) { c.clearError(); }); }};
  const std::string error =
      snapshot && !snapshot->review ? ProviderErrorWords(snapshot->error_id) : std::string();
  failed_.Show(snapshot && !snapshot->open ? error : std::string(), gotIt);
  openFailed_.Show(error, gotIt);

  static const std::vector<ProviderRow> none;
  const auto& rows = content ? ValuesOf(snapshot->rows) : none;
  none_->set_visible(!rows.empty() && snapshot->stopped_count == 0);
  for (const State& state : states_) {
    std::vector<const ProviderRow*> held;
    std::vector<std::string> keys;
    for (const ProviderRow& row : rows) {
      const bool known = std::any_of(states_.begin(), states_.end(),
                                     [&](const State& each) { return each.id == row.state; });
      // a state this build doesn't know goes with those in use
      if (row.state != state.id && (known || state.id != urnet::SidecarModelProviderInUse))
        continue;
      held.push_back(&row);
      keys.push_back(row.key);
    }
    state.title->set_visible(!held.empty());
    state.rows->Show(keys, [&](Row& line, size_t index) {
      const ProviderRow& row = *held[index];
      line.SetTitle(Shown(row.name));
      // the state on its own line, then what it cost
      const std::string total = ProviderTotalWords(row);
      line.SetNote(ProviderStateWords(row.state) + (total.empty() ? "" : "\n" + total));
      line.SetNoteLines(-1);
      line.SetGo();
      line.SetSelected(snapshot->open && snapshot->open->key == row.key);
      line.OnPress(
          [this, key = row.key] { Act([key](const Controller& c) { c.openProvider(key); }); });
    });
  }
  admins_->set_visible(content && !snapshot->can_answer);
  const std::vector<std::string> hardware =
      content ? ValuesOf(snapshot->verified_hardware) : std::vector<std::string>{};
  hardwareTitle_->set_visible(!hardware.empty());
  never_->set_visible(!hardware.empty());
  hardware_.Show(hardware, [&](Row& line, size_t index) { line.SetTitle(Shown(hardware[index])); });
}

// One provider: its state, who decided it, what can be decided now, and its calls that
// went past a budget.
void ProvidersScreen::DrawOpen(const urnet::SidecarModelProvidersSnapshot& snapshot) {
  const ProviderRow& row = *snapshot.open;
  const bool question = row.question && snapshot.can_answer;
  question_.set_visible(question);
  if (question) question_.Show(row);
  state_.Show(question ? std::vector<std::string>{} : std::vector<std::string>{"state"},
              [&](Row& line, size_t) {
                line.ShowWhole();
                line.SetTitle(ProviderStateWords(row.state));
                line.SetNote(JoinFacts({Shown(row.answered_by), ClockText(row.answer_millis)}));
                line.SetNoteLines(-1);
              });
  const std::string note = question ? std::string()
                           : !snapshot.can_answer
                               ? std::string(T_("overrun_admins", "Your network’s admins decide"))
                           : row.stop_unknown ? std::string(T_("overrun_stop_unknown",
                                                               "It can’t be stopped from "
                                                               "here now: this device can’t "
                                                               "tell what a stop would "
                                                               "change."))
                                              : std::string();
  SetWords(*note_, note);
  note_->set_visible(!note.empty());

  std::vector<FootButton> buttons;
  if (!question && snapshot.can_answer) {
    const auto answer = [&](bool can, const char* id) {
      if (!can) return;
      FootButton button{
          ButtonKind::Secondary,
          {ProviderAnswerWords(id),
           [this, key = row.key, id] { Act([key, id](const Controller& c) { c.ask(key, id); }); }},
          row.sending};
      buttons.push_back(std::move(button));
    };
    answer(row.can_stop, urnet::SidecarModelProviderStop);
    answer(row.can_keep, urnet::SidecarModelProviderKeep);
    answer(row.can_resume, urnet::SidecarModelProviderResume);
    if (buttons.size() == 2) buttons.back().kind = ButtonKind::Primary;
  }
  answers_.Show(buttons);
  answers_.set_visible(!buttons.empty());

  const std::string total = ProviderTotalWords(row);
  SetWords(*total_, total);
  total_->set_visible(!total.empty());
  const ReadWords words{T_("overrun_calls_none", "No call went past a budget in the last 30 days."),
                        T_("overrun_calls_unread",
                           "The calls "
                           "couldn’t be "
                           "read.")};
  callsRead_.Show(snapshot.overruns_read ? ReadViewOf(*snapshot.overruns_read, words,
                                                      UnavailableLine({}), LockedLine())
                                         : UnavailableView(words));
  if (snapshot.window) calls_.ShowRows(*snapshot.window, snapshot.overruns);
}

// The model, when, and what it cost past which budget, whole.
void ProvidersScreen::DrawCall(Row& row, const urnet::SidecarModelOverrunRow& call) {
  row.ShowWhole();
  row.SetTitle(Shown(call.model));
  const std::string charged =
      Format(T_("overrun_charged", "{0} charged {1}. {2} over budget · {3}"),
             InSentence(Shown(openName_)), MoneyText(call.amount_nano_usd, Money::Exact),
             MoneyText(call.overrun_nano_usd, Money::Exact), InSentence(BudgetWords(call, true)));
  row.SetNote(call.asked_model.empty()
                  ? charged
                  : charged + "\n" +
                        Format(T_("overrun_served", "Served {0} · Declared {1}"),
                               InSentence(Shown(call.model)), InSentence(Shown(call.asked_model))));
  row.SetNoteLines(-1);
  row.SetValue(ClockText(call.settle_millis));
}

}  // namespace urnw::sidecar::bot
