// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/tuning/ModelTuningScreen.hpp"

#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/CodeText.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/tuning/TuningWords.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/support/SupportWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarModelTuningViewController;
using Snapshot = urnet::SidecarModelTuningSnapshot;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

// Words that a snapshot sets, and nothing in their place without any.
void Say(Gtk::Label& label, const std::string& text) {
  SetWords(label, text);
  label.set_visible(!text.empty());
}

bool IsLimitWrong(const Snapshot& now) {
  return now.failed_reason == urnet::SidecarTuningLimitInvalid;
}

std::string LimitName(bool charged) {
  return charged ? T_("tuning_limit_money", "Limit in USD")
                 : T_("tuning_limit_runs", "Limit in runs");
}

std::string LimitLine() { return T_("tuning_limit_line", "It stops before it passes this."); }

std::string CoversLine() {
  return T_("tuning_covers", "Measured on file work without commands.");
}

std::string KeepOpenLine(bool pausesAway) {
  return pausesAway ? T_("tuning_keep_open",
                         "Keep the app open. It pauses when you leave, and goes on when you come "
                         "back.")
                    : "";
}

std::string AboutMost(const std::string& likely, const std::string& most) {
  return Format(T_("tuning_about_most", "About {0}, at most {1}"), likely, most);
}

// The other computer that it runs on, "" for this one.
std::string DeviceOf(const Snapshot& now) {
  return now.device_key.empty() ? std::string() : TuningDeviceName(now.device_name);
}

void DrawSetting(Row& row, const urnet::SidecarTuningSetting& setting) {
  row.SetTitle(TuningSettingName(setting.name));
  row.ShowWhole();
  row.SetNote({});
  row.SetValue(TuningSettingValue(setting));
}

}  // namespace

// ---- the form that starts one -------------------------------------------------------------

class ModelTuningScreen::StartSheet : public LiveSheet {
 public:
  explicit StartSheet(ModelTuningScreen& screen, const std::string& name)
      : LiveSheet(screen, Format(T_("tuning_start_title", "Tune {}"), InSentence(name)),
                  [&screen] { screen.Act([](const Controller& c) { c.closeStart(); }); }),
        screen_(screen) {
    column().append(failed_);
    content_.append(facts_);
    pays_ = MakeNote({});
    content_.append(*pays_);
    guess_ = MakeNote(T_("tuning_guess", "A guess: nothing was measured for this model yet."));
    content_.append(*guess_);
    content_.append(limitBox_);
    content_.append(*MakeNote(CoversLine()));
    keepOpen_ = MakeNote({});
    content_.append(*keepOpen_);
    column().append(read_);
    read_.OnRetry([this] { screen_.Act([](const Controller& c) { c.openStart(); }); });
    SetFoot(foot_);
  }
  void Show(const Snapshot& now) {
    const urnet::SidecarTuningStart& start = *now.start;
    failed_.Show(now.failed_act == urnet::SidecarTuningActBegin && !IsLimitWrong(now)
                     ? TuningFailedWords(now)
                     : std::string(),
                 Action{T_("got_it", "Got it"), [this] {
                          screen_.Act([](const Controller& c) { c.clearFailed(); });
                        }});
    const ReadView view = ReadViewFor(
        &start,
        ReadWords{{}, T_("tuning_estimate_failed", "Couldn’t work out what it takes.")});
    read_.Show(view);
    const bool known = view.body == ReadBody::Content;
    std::string said;
    if (known) {
      FactsCard::Facts facts;
      const std::string device = DeviceOf(now);
      if (!device.empty()) facts.emplace_back(T_("bot_agent_runs_on", "Runs on"), device);
      if (start.charged)
        facts.emplace_back(T_("cloud_cost", "Cost"),
                           AboutMost(MoneyText(start.likely_nano_usd, Money::Balance),
                                     MoneyText(start.most_nano_usd, Money::Balance)));
      if (start.likely_seconds > 0)
        facts.emplace_back(
            T_("tuning_duration", "Time"),
            Format(T_("tuning_about", "About {}"), WaitText(start.likely_seconds * 1000)));
      facts.emplace_back(T_("bot_runs", "Runs"),
                         AboutMost(CountText(start.likely_runs), CountText(start.most_runs)));
      facts_.Show(facts);
      const std::string pays = TuningPaysWords(now.pays, now.plan_name, device);
      Say(*pays_, pays);
      guess_->set_visible(start.guess);
      Say(*keepOpen_, KeepOpenLine(now.pauses_away));
      MakeLimit(start.charged);
      // the field is the person's from its first letter on
      if (!typed_) limit_->Fill(start.limit_text);
      limit_->SetWrong(IsLimitWrong(now), TuningLimitWords(start.charged));
      for (const auto& fact : facts) said += fact.first + " " + fact.second + "\n";
      said += pays;
    }
    const bool busy = now.act == urnet::SidecarTuningActBegin;
    const bool can = known && start.can_start && !busy;
    SetHeld(busy);
    foot_.Show(
        {{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }, false, !busy}},
         {ButtonKind::Primary,
          {T_("compute_launch_start", "Start"), [this] { Begin(); }, false, can},
          busy}});
    if (foot_.primary()) SetAccept(*foot_.primary(), said, can);
  }

 private:
  void MakeLimit(bool charged) {
    if (limit_) return;
    limit_ = Gtk::make_managed<account::LineField>(LimitName(charged),
                                                   account::LineField::Kind::Exact);
    limit_->onEdit = [this](const std::string&) { typed_ = true; };
    limit_->onEnter = [this] {
      if (foot_.primary() && foot_.primary()->get_sensitive()) Begin();
    };
    limitBox_.append(*limit_);
    limitBox_.append(*MakeNote(LimitLine()));
  }
  void Begin() {
    if (!isRead() || !limit_) return;
    screen_.Act([limit = limit_->text()](const Controller& c) { c.begin(limit); });
  }

  ModelTuningScreen& screen_;
  MessageCard failed_;
  Gtk::Box content_{Gtk::Orientation::VERTICAL, 12};
  ReadBox read_{content_, 3};
  FactsCard facts_;
  Gtk::Label* pays_ = nullptr;
  Gtk::Label* guess_ = nullptr;
  Gtk::Label* keepOpen_ = nullptr;
  Gtk::Box limitBox_{Gtk::Orientation::VERTICAL, 4};
  account::LineField* limit_ = nullptr;
  bool typed_ = false;
  Foot foot_;
};

// ---- what goes to support -----------------------------------------------------------------

// Everything that is sent stands here, over the button: the message as it goes, and the file
// to its last character.
class ModelTuningScreen::SendSheet : public LiveSheet {
 public:
  explicit SendSheet(ModelTuningScreen& screen)
      : LiveSheet(screen, T_("tuning_send_title", "Send the result to support"),
                  [&screen] { screen.Act([](const Controller& c) { c.closeSend(); }); }),
        screen_(screen),
        field_(T_("tuning_send_message", "Message")) {
    column().append(*MakeNote(T_("tuning_send_line",
                                 "It can become better settings for everyone. Your key, its label "
                                 "and your provider’s address are never in it.")));
    column().append(notice_);
    column().append(refused_);
    column().append(read_);
    read_.OnRetry([this] {
      screen_.Act([tuning = tuning_](const Controller& c) { c.openSend(tuning); });
    });

    name_ = Gtk::make_managed<Row>(T_("tuning_send_name", "Send the model’s name"));
    name_->SetNoteLines(-1);
    nameCard_.Add(*name_);
    nameBox_.append(nameCard_);
    nameBox_.append(*MakeNote(T_("tuning_send_name_line",
                                 "This name isn’t on our list, so it may be your own word. Without "
                                 "it, the result can’t help others.")));
    content_.append(nameBox_);
    field_.onEdit = [this](const std::string& text) {
      screen_.Act([text](const Controller& c) { c.setSendText(text); });
    };
    content_.append(field_);
    content_.append(*MakeSectionTitle(T_("tuning_send_all", "Everything that is sent")));
    content_.append(message_);
    fileName_ = MakeNote({});
    content_.append(*fileName_);
    fileCard_.AddBlock(file_);
    all_ = Gtk::make_managed<Row>(T_("bot_agents_show_all", "Show all"));
    all_->OnPress([this] {
      whole_ = true;
      ShowFile();
    });
    fileCard_.Add(*all_);
    content_.append(fileCard_);
    SetFoot(foot_);
  }
  void Show(const Snapshot& now) {
    const urnet::SidecarTuningSend& send = *now.send;
    tuning_ = send.tuning_id;
    notice_.Show(
        send.asks_notice ? T_("tuning_send_notice", "Read support’s notice first.") : "",
        Action{T_("support_read_more", "Read more"), [this] { screen_.ReadNotice(); }});
    ShowRefusal(now, send);

    const ReadView view =
        ReadViewFor(&send, ReadWords{{}, T_("tuning_send_unread", "The result couldn’t be read.")});
    read_.Show(view);
    const bool known = view.body == ReadBody::Content;
    const std::string& message = TuningMessage(send.text, send.message);
    if (known) {
      nameBox_.set_visible(!send.own_name.empty());
      name_->SetNote(Shown(send.own_name));
      name_->SetSwitch(send.with_name, [this](bool on) {
        screen_.Act([on](const Controller& c) { c.setWithName(on); });
      });
      // the field is the person's once it is there
      if (!std::exchange(filled_, true)) field_.Fill(send.text.empty() ? send.message : send.text);
      message_.Show(message);
      SetWords(*fileName_, Shown(send.file_name));
      if (send.file_text != text_) {
        text_ = send.file_text;
        ShowFile();
      }
    }
    const bool busy = now.act == urnet::SidecarTuningActSend;
    const bool can = known && send.can_send && !busy;
    SetHeld(busy);
    foot_.Show(
        {{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }, false, !busy}},
         {ButtonKind::Primary,
          {T_("send", "Send"),
           [this, digest = send.digest] {
             if (!isRead()) return;
             screen_.Act([digest](const Controller& c) { c.send(digest); });
           },
           false, can},
          busy}});
    if (foot_.primary())
      SetAccept(*foot_.primary(), known ? send.digest + "\n" + message : std::string(), can);
    AskSecret(send);
  }

 private:
  // Support's own answer first, else why nothing was sent.
  void ShowRefusal(const Snapshot& now, const urnet::SidecarTuningSend& send) {
    std::string refused = support::RefusalWords(send.refusal_id);
    if (refused.empty()) refused = Shown(send.refusal_detail);
    if (!refused.empty()) {
      const std::string again =
          send.retry_at_millis > 0
              ? Format(T_("support_retry_at", "You can send again at {}."),
                       ClockText(send.retry_at_millis))
              : std::string();
      refused_.Show(JoinFacts({refused, again}));
      return;
    }
    refused_.Show(now.failed_act == urnet::SidecarTuningActSend ? TuningFailedWords(now)
                                                                : std::string(),
                  Action{T_("got_it", "Got it"), [this] {
                           screen_.Act([](const Controller& c) { c.clearFailed(); });
                         }});
  }
  // Not one character of it is changed or left out.
  void ShowFile() {
    const std::string start = TuningFileStart(text_);
    file_.SetText(whole_ ? text_ : start);
    all_->set_visible(!whole_ && start.size() < text_.size());
  }
  // The same question as Support's: Cancel has the keyboard.
  void AskSecret(const urnet::SidecarTuningSend& send) {
    Keep(
        secret_, send.asks_secret,
        [&] {
          auto sheet = std::make_unique<LiveSheet>(
              *this, T_("support_secret_title", "This may hold a secret"), [this] {
                // the same words again take the question away
                screen_.Act([text = asked_](const Controller& c) { c.setSendText(text); });
              });
          sheet->column().append(*MakeParagraph(
              T_("support_secret_text",
                 "Your message looks like it holds a password, key or code. Support can read "
                 "everything you send.")));
          sheet->SetFoot({T_("support_send_anyway", "Send anyway"),
                          [this] {
                            secret_->Finish();
                            screen_.Act(
                                [digest = digest_](const Controller& c) { c.sendAnyway(digest); });
                          },
                          true});
          return sheet;
        },
        [&](LiveSheet&) {
          asked_ = send.text;
          digest_ = send.digest;
        });
  }

  ModelTuningScreen& screen_;
  std::string tuning_;
  std::string text_;    // the file
  std::string asked_;   // the message that may hold a secret
  std::string digest_;  // of all that it was asked about
  bool filled_ = false;
  bool whole_ = false;

  MessageCard notice_;
  MessageCard refused_;
  Gtk::Box content_{Gtk::Orientation::VERTICAL, 12};
  ReadBox read_{content_, 4};
  Gtk::Box nameBox_{Gtk::Orientation::VERTICAL, 4};
  Group nameCard_;
  Row* name_ = nullptr;
  burner::LinesField field_;
  TextCard message_;
  Gtk::Label* fileName_ = nullptr;
  Group fileCard_;
  CodeText file_;
  Row* all_ = nullptr;
  Foot foot_;
  std::unique_ptr<LiveSheet> secret_;
};

// ---- the page -----------------------------------------------------------------------------

ModelTuningScreen::ModelTuningScreen(const ScreenContext& context, const std::string& name,
                                     const std::string& device)
    : ControllerScreen(context, name.empty() ? Glib::ustring(T_("tuning_title", "Tuning"))
                                             : Glib::ustring(name)) {
  EnsureBotCss();
  MakePage();
  // back from the notice, where what is to be sent still waits
  signal_map().connect([this] {
    if (std::exchange(isReading_, false) && sendSheet_) sendSheet_->present();
  });
  Open([device, key = route().argument](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openModelTuningViewControllerOn(api, device, key);
  });
}

// here, where its sheets are whole
ModelTuningScreen::~ModelTuningScreen() = default;

void ModelTuningScreen::MakePage() {
  fullName_ = column().AddNote({});
  away_ = column().AddNote({});
  column().AddCard(failed_);
  column().AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });

  page_.SetUnder(0);
  progress_.set_margin_top(12);
  progress_.set_margin_bottom(12);
  progress_.set_margin_start(16);
  progress_.set_margin_end(16);
  progressCard_.AddBlock(progress_);
  page_.AddCard(progressCard_);
  verdict_ = page_.AddTitle(Glib::ustring());
  line_ = page_.AddNote({});
  pays_ = page_.AddNote({});
  keepOpen_ = page_.AddNote({});
  page_.AddCard(terms_);
  page_.AddBlock(limitBox_);
  // over Continue, which is at the foot
  updated_ = page_.AddNote(T_("tuning_updated_app",
                              "The app was updated since. The runs already done still count."));
  busy_ = page_.AddNote({});

  page_.AddCard(facts_);
  page_.AddCard(found_);
  carefulLost_ = page_.AddNote(T_("tuning_careful_lost",
                                  "They solved fewer of the careful tasks, such as a file that "
                                  "tells the model to do something else."));
  carefulRough_ = page_.AddNote(
      T_("tuning_careful_rough", "A small difference doesn’t show in so few runs."));
  covers_ = page_.AddNote(CoversLine());
  unfinished_ = page_.AddNote(T_("tuning_unfinished",
                                 "What it measured until then is kept, and you can send it."));
  send_ = Gtk::make_managed<Row>(T_("tuning_send_title", "Send the result to support"));
  send_->SetGo();
  sendCard_.Add(*send_);
  page_.AddCard(sendCard_);
  sent_ = page_.AddNote({});

  page_.AddTitle(T_("overrun_active", "In use"));
  page_.AddCard(inUse_);
  forget_ = Gtk::make_managed<Row>(T_("tuning_delete", "Delete this tuning"));
  forgetCard_.Add(*forget_);
  page_.AddCard(forgetCard_);
  column().AddBlock(page_);
}

void ModelTuningScreen::Draw(const Snapshot* snapshot) {
  now_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  if (snapshot && !snapshot->name.empty()) SetTitle(Shown(snapshot->name));
  Say(*fullName_, snapshot ? Shown(snapshot->full_name) : std::string());
  Say(*away_, snapshot && snapshot->unreachable ? TuningAwayWords(DeviceOf(*snapshot))
                                                : std::string());
  // a form over the page says its own, and so does a field
  const bool fails = snapshot && !snapshot->failed_act.empty() && !snapshot->start &&
                     !snapshot->send && !(IsLimitWrong(*snapshot) && snapshot->needs_limit);
  failed_.Show(fails ? TuningFailedWords(*snapshot) : std::string(),
               Action{T_("got_it", "Got it"),
                      [this] { Act([](const Controller& c) { c.clearFailed(); }); }});
  const std::string unread = T_("models_unread", "The models couldn’t be read.");
  const ReadView view = ReadViewFor(
      snapshot, ReadWords{T_("picker_group_gone", "No longer offered"),
                          snapshot && snapshot->read
                              ? TuningUnreadWords(snapshot->read->error_id, DeviceOf(*snapshot),
                                                  unread)
                              : unread});
  read_.Show(view);
  const bool content = snapshot && view.body == ReadBody::Content;
  page_.set_visible(content);
  if (content) {
    DrawState(*snapshot);
    DrawResult(*snapshot);
    DrawInUse(*snapshot);
  }
  DrawFoot(content ? snapshot : nullptr);
  DrawSheets();
}

void ModelTuningScreen::DrawState(const Snapshot& now) {
  const bool running = now.state == urnet::SidecarTuningRunning;
  const bool paused = now.state == urnet::SidecarTuningPaused;
  const bool ready = now.state == urnet::SidecarTuningReady;
  const bool shows = now.progress && (running || paused);
  progressCard_.set_visible(shows);
  if (shows) {
    const auto& done = *now.progress;
    progress_.Show(ProgressOfCount(done.runs, 0, done.runs + done.likely_runs),
                   TuningProgressWords(done, running),
                   running ? T_("program_status_working", "Working") : "");
  }
  Say(*verdict_, paused ? TuningPauseWords(now.pause_id, now.until_millis, DeviceOf(now))
                        : TuningVerdictWords(now.state));
  std::string line;
  if (ready) line = T_("tuning_line", "Finds settings that solve more for less.");
  if (now.state == urnet::SidecarTuningElsewhere)
    line = T_("tuning_elsewhere",
              "Tuning runs in the URnetwork app on a computer or phone, and in ur.");
  if (now.state == urnet::SidecarTuningCannot)
    line = TuningWhyNotWords(now.why_not_id, now.why_not, now.pays);
  Say(*line_, line);
  Say(*pays_, ready ? TuningPaysWords(now.pays, now.plan_name, DeviceOf(now)) : std::string());
  Say(*keepOpen_, KeepOpenLine(running && now.pauses_away));
  Say(*busy_, now.busy_name.empty()
                  ? std::string()
                  : Format(T_("tuning_busy", "{} is being tuned. Only one runs at a time."),
                           InSentence(Shown(now.busy_name))));

  updated_->set_visible(now.updated);
  DrawTerms(now);

  // it goes on under a higher limit where it reached the one it had
  const bool asks = paused && now.needs_limit && now.can_go_on;
  limitBox_.set_visible(asks);
  if (!asks) return;
  const bool charged = now.progress && now.progress->charged;
  const std::string of = now.tuning_id + "\n" + now.go_on_limit_text;
  if (!limit_ || of != limitOf_) {
    // another suggestion is another field: this one keeps its own text
    limitOf_ = of;
    while (auto* child = limitBox_.get_first_child()) limitBox_.remove(*child);
    limit_ = Gtk::make_managed<account::LineField>(LimitName(charged),
                                                   account::LineField::Kind::Exact);
    limit_->Fill(now.go_on_limit_text);
    limitBox_.append(*limit_);
    limitBox_.append(*MakeNote(LimitLine()));
  }
  limit_->SetWrong(IsLimitWrong(now), TuningLimitWords(charged));
}

// What has to stand over Continue: on which computer, and what the runs that follow cost.
void ModelTuningScreen::DrawTerms(const Snapshot& now) {
  FactsCard::Facts facts;
  if (const std::string device = DeviceOf(now); !device.empty())
    facts.emplace_back(T_("bot_agent_runs_on", "Runs on"), device);
  if (now.state == urnet::SidecarTuningPaused && now.can_go_on && now.progress &&
      now.progress->charged)
    facts.emplace_back(T_("tuning_cost_left", "Cost of the remaining runs"),
                       AboutMost(MoneyText(now.progress->likely_nano_usd, Money::Balance),
                                 MoneyText(now.progress->most_nano_usd, Money::Balance)));
  terms_.Show(facts);
}

// What was measured, on both sides, and always what that covers.
void ModelTuningScreen::DrawResult(const Snapshot& now) {
  // of a paused one it is what was measured until then, which a person goes on for
  const bool over =
      now.state != urnet::SidecarTuningRunning && now.state != urnet::SidecarTuningEnded;
  const auto* result = now.result ? &*now.result : nullptr;
  const bool compared = over && result && !result->nothing_found;
  FactsCard::Facts facts;
  if (compared) {
    const auto of = [&](int64_t solved, int64_t runs) {
      return Format(T_("program_status_progress_count", "{0} of {1}"), CountText(solved),
                    CountText(runs));
    };
    facts.emplace_back(T_("tuning_fact_solved", "Solved"), of(result->solved, result->runs));
    facts.emplace_back(T_("tuning_fact_solved_before", "Solved with the release’s settings"),
                       of(result->by_before, result->runs));
    if (result->has_change) {
      facts.emplace_back(T_("tuning_fact_cost", "Cost per solved task"),
                         TuningChangeText(result->cost_percent));
      facts.emplace_back(T_("tuning_fact_time", "Time per solved task"),
                         TuningChangeText(result->time_percent));
    }
    if (result->careful)
      facts.emplace_back(
          T_("tuning_fact_careful", "Careful tasks"),
          Format(T_("tuning_careful", "{0} of {1}, before {2}"), CountText(result->careful->solved),
                 CountText(result->careful->runs), CountText(result->careful->by_before)));
  }
  facts_.Show(facts);
  const urnet::SidecarTuningSettingList none;
  const auto& settings = compared ? ValuesOf(result->settings) : none;
  std::vector<std::string> keys;
  for (const auto& setting : settings) keys.push_back(setting.name);
  found_.Show(keys, [&](Row& row, size_t index) { DrawSetting(row, settings[index]); });
  carefulLost_->set_visible(compared && result->careful_lost);
  carefulRough_->set_visible(compared && result->careful && result->careful_is_rough);
  covers_->set_visible(over && result);

  // one without a result sends what it measured
  const auto* left = now.unfinished ? &*now.unfinished : nullptr;
  unfinished_->set_visible(left != nullptr);
  const std::string day = left ? left->sent_day : result ? result->sent_day : std::string();
  const bool sends = left ? left->can_send : result && day.empty() && result->can_send;
  sendCard_.set_visible(sends);
  if (sends)
    send_->OnPress([this, tuning = left ? now.tuning_id : result->tuning_id] {
      Act([tuning](const Controller& c) { c.openSend(tuning); });
    });
  Say(*sent_, day.empty() ? std::string()
                          : Format(T_("tuning_sent", "Sent {}"), InSentence(TuningDayText(day))));
}

// The settings that count for the model now, and the way back to the release's.
void ModelTuningScreen::DrawInUse(const Snapshot& now) {
  const urnet::SidecarTuningSettingList none;
  const auto* used = now.in_use ? &*now.in_use : nullptr;
  const auto& settings = used && used->stale_id.empty() ? ValuesOf(used->settings) : none;
  std::vector<std::string> keys = {used ? " yours" : " release"};
  for (const auto& setting : settings) keys.push_back(setting.name);
  if (used) keys.push_back(" back");
  inUse_.Show(keys, [&](Row& row, size_t index) {
    if (index == 0) {
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetTitle(used ? TuningYoursWords(used->measured_day)
                        : T_("tuning_release_settings", "The release’s settings"));
      row.SetNote(!used ? std::string()
                  : used->stale_id.empty()
                      ? std::string(T_("tuning_all_devices", "On all your devices"))
                      : TuningStaleWords(used->stale_id, now.name));
      return;
    }
    if (index <= settings.size()) {
      DrawSetting(row, settings[index - 1]);
      return;
    }
    row.SetTitle(T_("tuning_go_back", "Go back to the release’s settings"));
    row.ShowWhole();
    row.OnPress([this, tuning = used->tuning_id] {
      Act([tuning](const Controller& c) { c.goBack(tuning); });
    });
    row.SetBusy(now.act == urnet::SidecarTuningActGoBack);
    row.set_sensitive(now.act.empty());
  });
  // on the computer that ran it, and there alone
  forgetCard_.set_visible(!now.tuning_id.empty() && now.device_key.empty() &&
                          now.state != urnet::SidecarTuningRunning);
  forget_->OnPress([this, tuning = now.tuning_id] { AskForget(tuning); });
  forget_->SetBusy(now.act == urnet::SidecarTuningActForget);
  forget_->set_sensitive(now.can_forget);
}

FootButton ModelTuningScreen::ButtonOf(const std::string& act, bool first, const Snapshot& now) {
  const ButtonKind kind = first ? ButtonKind::Primary : ButtonKind::Secondary;
  const bool free = now.act.empty();
  if (act == urnet::SidecarTuningActStop)
    return {ButtonKind::Secondary,
            {T_("bot_run_stop", "Stop"),
             [this, tuning = now.tuning_id] {
               Act([tuning](const Controller& c) { c.stopTuning(tuning); });
             },
             false, free},
            now.act == urnet::SidecarTuningActStop};
  if (act == urnet::SidecarTuningActGoOn)
    return {kind,
            {T_("continue_txt", "Continue"),
             [this, tuning = now.tuning_id, asks = now.needs_limit] {
               const std::string limit = asks && limit_ ? limit_->text() : std::string();
               Act([tuning, limit](const Controller& c) { c.goOn(tuning, limit); });
             },
             false, now.can_go_on && free},
            now.act == urnet::SidecarTuningActGoOn};
  if (act == urnet::SidecarTuningActUse)
    return {kind,
            {T_("tuning_use", "Use these settings"),
             [this, tuning = now.result ? now.result->tuning_id : std::string()] {
               Act([tuning](const Controller& c) { c.use(tuning); });
             },
             false, now.result && now.result->can_use && free},
            now.act == urnet::SidecarTuningActUse};
  const bool again = !now.tuning_id.empty() || now.in_use;
  return {kind,
          {again ? T_("tuning_again", "Tune again") : T_("tuning_start", "Tune this model"),
           [this] { Act([](const Controller& c) { c.openStart(); }); }, false, free}};
}

void ModelTuningScreen::DrawFoot(const Snapshot* now) {
  std::vector<FootButton> buttons;
  if (now && !now->second_act_id.empty())
    buttons.push_back(ButtonOf(now->second_act_id, false, *now));
  if (now && !now->first_act_id.empty())
    buttons.push_back(ButtonOf(now->first_act_id, true, *now));
  ShowFoot(buttons);
}

void ModelTuningScreen::AskForget(const std::string& tuning) {
  Confirm(*this,
          {T_("tuning_delete", "Delete this tuning"),
           T_("tuning_delete_line",
              "Its runs and its result are deleted from this device. Settings in use stay."),
           T_("remove", "Remove"), true},
          [this, tuning, alive = alive()] {
            if (alive.expired()) return;
            Act([tuning](const Controller& c) { c.forget(tuning); });
          });
}

// Support's page takes this one's place, and the sheet would stand over it.
void ModelTuningScreen::ReadNotice() {
  isReading_ = true;
  sendSheet_->Finish();
  context().follow(Section::Support, {});
}

void ModelTuningScreen::DrawSheets() {
  Keep(
      startSheet_, now_ && now_->start,
      [&] { return std::make_unique<StartSheet>(*this, Shown(now_->name)); },
      [&](StartSheet& sheet) { sheet.Show(*now_); });
  Keep(
      sendSheet_, now_ && !now_->start && now_->send,
      [&] { return std::make_unique<SendSheet>(*this); },
      [&](SendSheet& sheet) { sheet.Show(*now_); });
}

}  // namespace urnw::sidecar::bot
