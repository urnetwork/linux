// Erasing from the record: finding a session, a message or one entry, what goes and what
// stays, the person's yes, and what came of it. The page itself is the question, so none
// follows its button: that waits until all of what stays was on screen, and gives the
// revision that is drawn. What became of it is only what the controller's step says.
// SPDX-License-Identifier: MPL-2.0
#include <array>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AgentAccessWords.hpp"
#include "sidecar/settings/RecordErase.hpp"
#include "sidecar/settings/Settings.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Reading = urnet::SidecarRecordEraseSnapshot;
using Found = urnet::SidecarRecordEraseRow;
using Plan = urnet::SidecarRecordErasePlan;
using Line = urnet::SidecarRecordEraseLine;
using What = RecordEraseAsked::What;

// The controller gives its whole reading at once, so it has no "since": this gives it the
// shape ControllerHolder reads.
struct Snapshot {
  int64_t version = 0;
  Reading now;
};

class Controller {
 public:
  Controller(urnet::SidecarRecordEraseViewController controller, RecordEraseAsked asked)
      : controller_(std::move(controller)), asked_(std::move(asked)) {}
  explicit operator bool() const { return static_cast<bool>(controller_); }
  auto addListener(std::function<void()> heard) const {
    return controller_.addListener(std::move(heard));
  }
  std::optional<Snapshot> getSnapshotSince(int64_t version) const {
    std::optional<Reading> now = controller_.getSnapshot();
    if (!now || now->version <= version) return std::nullopt;
    const int64_t read = now->version;
    return Snapshot{read, *std::move(now)};
  }
  // What the page was opened for is opened once: a page that is shown again is where it was.
  void start() const {
    controller_.start();
    if (std::exchange(*opened_, true)) return;
    if (asked_.what == What::Session) controller_.openSession(asked_.of);
    if (asked_.what == What::Message) controller_.openMessage(asked_.of, asked_.entries);
    if (asked_.what == What::TeamEntry) controller_.openTeamEntry(asked_.of, asked_.entries);
  }
  void stop() const { controller_.stop(); }
  void close() const { controller_.close(); }
  const urnet::SidecarRecordEraseViewController& sdk() const { return controller_; }

 private:
  urnet::SidecarRecordEraseViewController controller_;
  RecordEraseAsked asked_;
  std::shared_ptr<bool> opened_ = std::make_shared<bool>(false);
};

bool Is(const std::string& step, std::initializer_list<const char*> steps) {
  for (const char* each : steps)
    if (step == each) return true;
  return false;
}

// Asked, and it can't be taken back.
bool Acts(const std::string& step) {
  return Is(step,
            {urnet::SidecarRecordEraseStepErasing, urnet::SidecarRecordEraseStepChecking});
}

std::string TitleOf(const std::string& subject) {
  if (subject == urnet::SidecarRecordEraseSession)
    return T_("record_erase_session_title", "Erase this session?");
  if (subject == urnet::SidecarRecordEraseMessage)
    return T_("record_erase_message_title", "Erase this message?");
  return T_("record_erase_entry_title", "Erase this entry?");
}

std::string DoneWords(int64_t count) {
  return Format(TN_("record_erase_done", "{} entry was erased.", "{} entries were erased.",
                    static_cast<unsigned long>(count)),
                CountText(count));
}

std::string GoesOnWords(int64_t count) {
  return Format(TN_("record_erase_goes_on",
                    "{} entry is being erased. That goes on by itself.",
                    "{} entries are being erased. That goes on by itself.",
                    static_cast<unsigned long>(count)),
                CountText(count));
}

// What a step says in one place: nothing for finding, for a count and for a review.
std::string StepWords(const Reading& now) {
  const std::string& step = now.step;
  std::vector<std::string> lines;
  if (step == urnet::SidecarRecordEraseStepDone) lines = {DoneWords(now.erased_count)};
  if (step == urnet::SidecarRecordEraseStepGoesOn) lines = {GoesOnWords(now.pending_count)};
  if (step == urnet::SidecarRecordEraseStepPartial) {
    lines = {T_("record_erase_partial", "Not everything was erased.")};
    if (now.erased_count != 0) lines.push_back(DoneWords(now.erased_count));
    if (now.pending_count != 0) lines.push_back(GoesOnWords(now.pending_count));
    if (now.left_count != 0)
      lines.push_back(Format(TN_("record_erase_left", "{} entry is as it was.",
                                 "{} entries are as they were.",
                                 static_cast<unsigned long>(now.left_count)),
                             CountText(now.left_count)));
  }
  if (step == urnet::SidecarRecordEraseStepFailed)
    lines = {T_("record_erase_failed", "Nothing was erased.")};
  if (step == urnet::SidecarRecordEraseStepUnsure)
    lines = {T_("record_erase_unsure",
                "It isn’t known what was erased. This page keeps checking.")};
  if (step == urnet::SidecarRecordEraseStepRefused || (!now.error_id.empty() && !lines.empty()))
    lines.push_back(RecordEraseErrorWords(now.error_id));
  std::string words;
  for (const std::string& line : lines) words += (words.empty() ? "" : "\n") + line;
  return words;
}

class RecordEraseScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit RecordEraseScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("record_erase_title", "Erase from the record")),
        asked_(RecordEraseAskedOf(context.route)) {
    MakeFinding();
    MakeStep();
    MakeReview();
    // a yes is a press of its own on the button, and never the Enter that chose a row
    auto keys = Gtk::EventControllerKey::create();
    keys->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    keys->signal_key_pressed().connect(
        [this](guint key, guint, Gdk::ModifierType) {
          if (key != GDK_KEY_Return && key != GDK_KEY_KP_Enter && key != GDK_KEY_ISO_Enter)
            return false;
          Gtk::Root* root = get_root();
          Gtk::Widget* focus = root ? root->get_focus() : nullptr;
          return focus && focus->has_css_class("danger");
        },
        false);
    add_controller(keys);
    ShowReview(nullptr, false);
    ShowTeam({}, nullptr);
    ShowFinding(false, nullptr);
    about_->set_visible(finds_);
    read_.set_visible(finds_);
    read_.Show(ReadView{});
    ShowStep(finds_ ? urnet::SidecarRecordEraseStepFind : urnet::SidecarRecordEraseStepPlanning,
             nullptr);
    Open([asked = asked_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return Controller(sidecar.openRecordEraseViewController(api), asked);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const Reading* now = snapshot ? &snapshot->now : nullptr;
    std::string step = now ? now->step : urnet::SidecarRecordEraseStepFind;
    // a menu named what to erase, and it is on its way to be counted
    if (now && asked_.what != What::Nothing && step == urnet::SidecarRecordEraseStepFind)
      step = urnet::SidecarRecordEraseStepPlanning;
    const bool finds = step == urnet::SidecarRecordEraseStepFind;
    ShowFinding(finds, now);
    ShowStep(step, now);
    const Plan* plan = now && now->plan && Is(step, {urnet::SidecarRecordEraseStepPlanning,
                                                     urnet::SidecarRecordEraseStepReview})
                           ? &*now->plan
                           : nullptr;
    ShowReview(plan, step == urnet::SidecarRecordEraseStepPlanning);
    SetTitle(plan ? TitleOf(plan->subject) : T_("record_erase_title", "Erase from the record"));
    ShowTeam(step, now);
    ShowYes(step, now);
    // from a menu, or while it is erased, Back leaves the page: an erasure goes on
    SetStepBack(finds || Acts(step) || asked_.what != What::Nothing
                    ? std::function<void()>()
                    : [this] { Act([](const Controller& c) { c.sdk().back(); }); });
    if (std::exchange(finds_, finds) != finds) ShowTop();
  }

 private:
  // ---- finding ----

  void MakeFinding() {
    about_ = column().AddNote(
        T_("record_erase_line",
           "Erases for good what your record holds of a session or a message, on every device "
           "that has it."));
    search_ = MakeSearch(
        T_("record_erase_search", "Search sessions, or paste an entry’s ID"),
        [this](const std::string& query) {
          Act([query](const Controller& c) { c.sdk().setQuery(query); });
        });
    search_->set_hexpand(true);
    searching_.set_visible(false);
    searching_.set_halign(Gtk::Align::CENTER);
    searching_.set_valign(Gtk::Align::CENTER);
    kit::MarkDecorative(searching_);
    searchLine_.append(*search_);
    searchLine_.append(searching_);
    column().AddBlock(searchLine_);
    column().AddCard(searchSaid_);
    read_.OnRetry([this] { Act([](const Controller& c) { c.sdk().refresh(); }); });
    column().AddBlock(read_);
    column().AddCard(rows_);
    more_ = column().AddNote({});
  }

  void ShowFinding(bool finds, const Reading* now) {
    about_->set_visible(finds);
    searchLine_.set_visible(finds && now);
    read_.set_visible(finds);
    if (!finds) {
      searchSaid_.Show({});
      rows_.Show({}, {});
      more_->set_visible(false);
      return;
    }
    const bool searches = now && now->search == urnet::SidecarSessionSearchRunning;
    searching_.set_visible(searches);
    searching_.set_spinning(searches);
    ShowSearch(now ? now->search : std::string());
    ReadWords words;
    words.empty = T_("record_erase_empty", "Your record has no sessions.");
    words.failed = T_("bot_sessions_list_failed", "Sessions couldn’t be read.");
    ReadView view = ReadViewFor(now, words);
    static const std::vector<Found> none;
    const std::vector<Found>& rows = now ? ValuesOf(now->rows) : none;
    if (now && rows.empty() && !now->query.empty() && view.body == ReadBody::Content) {
      view.body = searches ? ReadBody::Loading : ReadBody::Message;
      view.message = T_("record_erase_no_match", "No session matches.");
    }
    read_.Show(view);
    std::vector<std::string> keys;
    for (const Found& row : rows) keys.push_back(row.kind + " " + row.key);
    rows_.Show(keys, [this, &rows](Row& row, size_t index) { DrawFound(row, rows[index]); });
    const int64_t more = now ? now->more_count : 0;
    more_->set_visible(more != 0);
    more_->set_text(Format(TN_("record_erase_more", "{} more. Search to find it.",
                               "{} more. Search to find them.", static_cast<unsigned long>(more)),
                           CountText(more)));
  }

  // The rows stay whatever comes of the search: names are found without it.
  void ShowSearch(const std::string& search) {
    if (search == urnet::SidecarSessionSearchPartial) {
      searchSaid_.Show(T_("record_erase_search_partial",
                          "Some of your history couldn’t be searched."));
    } else if (Is(search, {urnet::SidecarSessionSearchFailed,
                           urnet::SidecarSessionSearchUnavailable})) {
      searchSaid_.Show(
          T_("record_erase_search_failed", "Your history couldn’t be searched."),
          Action{T_("retry", "Retry"),
                 [this] { Act([](const Controller& c) { c.sdk().searchAgain(); }); }});
    } else {
      searchSaid_.Show({});
    }
  }

  void DrawFound(Row& row, const Found& found) {
    if (found.kind == urnet::SidecarRecordEraseEntry) {
      row.SetTitle(Format(T_("record_erase_entry", "Entry {}"), InSentence(found.key)));
      row.ShowWhole();
      row.SetNote({});
    } else {
      row.SetTitle(LabelOf(found.label));
      row.SetNote(JoinFacts(
          {NameOf(found.device_name), AgoText(found.last_millis),
           0 < found.byte_count ? StoredSize(found.byte_count) : std::string(),
           found.helper ? T_("record_erase_helper", "A helper’s session") : "",
           found.in_use ? T_("record_erase_in_use", "Open now") : ""}));
      row.SetNoteLines(-1);
    }
    row.SetGo();
    row.OnPress([this, key = found.key] {
      Act([key](const Controller& c) { c.sdk().choose(key); });
    });
  }

  // A person's or a model's text: plain, on one line, and in its own direction beside others.
  static std::string NameOf(const std::string& text) {
    return InSentence(account::OneLineOf(text));
  }
  static std::string LabelOf(const std::string& label) {
    const std::string line = account::OneLineOf(label);
    return line.find_first_not_of(' ') == std::string::npos
               ? std::string(T_("record_erase_session_unnamed", "Session without a name"))
               : line;
  }

  // ---- what a step says ----

  void MakeStep() {
    column().AddBlock(working_);
    column().AddCard(said_);
  }

  void ShowStep(const std::string& step, const Reading* now) {
    const std::string words =
        step == urnet::SidecarRecordEraseStepPlanning
            ? T_("record_erase_counting", "Counting what goes…")
        : step == urnet::SidecarRecordEraseStepErasing ? T_("record_erase_working", "Erasing…")
        : step == urnet::SidecarRecordEraseStepChecking
            ? T_("record_erase_checking", "Checking what was erased…")
            : "";
    if (std::exchange(workingWords_, words) != words) {
      while (Gtk::Widget* child = working_.get_first_child()) working_.remove(*child);
      if (!words.empty()) working_.append(*MakeStatus(Dot::Working, words));
    }
    working_.set_visible(!words.empty());
    const std::string said = now ? StepWords(*now) : std::string();
    if (said.empty() || !now->can_retry) {
      said_.Show(said);
      return;
    }
    const bool unsure = step == urnet::SidecarRecordEraseStepUnsure;
    // it counts or looks again, and erases nothing
    said_.Show(said, Action{unsure ? T_("waiting_look_again", "Look again") : T_("retry", "Retry"),
                            [this] { Act([](const Controller& c) { c.sdk().retry(); }); }});
  }

  // ---- the review ----

  void MakeReview() {
    of_ = column().AddNote({});
    for (Gtk::Label*& note : notes_) note = column().AddNote({});
    scopeTitle_ = column().AddTitle(T_("record_erase_scope", "What to erase"));
    column().AddBlock(scope_);
    column().AddCard(helpers_);
    goesTitle_ = column().AddTitle(T_("record_erase_goes", "This goes"));
    column().AddCard(goes_);
    others_ = column().AddNote({});
    before_ = column().AddNote({});
    staysTitle_ = column().AddTitle(T_("record_erase_stays", "This stays"));
    column().AddCard(stays_);
    session_ = MakeButton(
        ButtonKind::Secondary,
        {T_("record_erase_take_session", "Erase the whole session instead"),
         [this] { Act([](const Controller& c) { c.sdk().takeSession(); }); }});
    team_ = MakeButton(ButtonKind::Secondary,
                       {T_("record_erase_take_team", "See what your Team’s record holds"),
                        [this] { Act([](const Controller& c) { c.sdk().takeTeam(); }); }});
    for (Gtk::Button* button : {session_, team_}) {
      button->set_halign(Gtk::Align::START);
      column().AddBlock(*button);
    }
    undone_ = column().AddNote(T_("record_erase_undone", "Erasing can’t be undone."));
  }

  static void SetLine(Gtk::Label& label, const std::string& text) {
    label.set_text(text);
    label.set_visible(!text.empty());
  }

  // `counts`: what is drawn is the last count, and the next is on its way.
  void ShowReview(const Plan* plan, bool counts) {
    const bool shown = plan != nullptr;
    asks_.clear();
    std::string of;
    if (plan) {
      of = JoinFacts(
          {NameOf(plan->label), NameOf(plan->device_name), AgoText(plan->last_millis)});
      asks_ = std::to_string(plan->revision) + "\n" + of;
    }
    SetLine(*of_, of);
    SetLine(*notes_[0],
            plan && plan->team ? T_("record_erase_team_line", "This is in your Team’s record.")
                               : "");
    SetLine(*notes_[1], plan && plan->subject == urnet::SidecarRecordEraseMessage
                            ? T_("record_erase_message_whole",
                                 "The whole message goes, with the tool calls in it.")
                            : "");
    const bool scopes = plan && plan->can_choose_scope;
    scopeTitle_->set_visible(scopes);
    scope_.set_visible(scopes);
    if (scopes) scope_.Set(plan->scope_id);
    helpers_.Show(plan && plan->helper_count != 0 ? std::vector<std::string>{"helpers"}
                                                  : std::vector<std::string>{},
                  [this, plan](Row& row, size_t) {
                    row.SetTitle(Format(TN_("record_erase_helpers", "Also its helper’s session",
                                            "Also the sessions of its {} helpers",
                                            static_cast<unsigned long>(plan->helper_count)),
                                        CountText(plan->helper_count)));
                    row.ShowWhole();
                    row.SetSwitch(plan->with_helpers, [this](bool on) {
                      Act([on](const Controller& c) { c.sdk().setHelpers(on); });
                    });
                  });
    goesTitle_->set_visible(shown);
    ShowLines(goes_, plan ? plan->goes : std::nullopt, RecordEraseGoesWords);
    const int64_t others = plan ? plan->others_count : 0;
    SetLine(*others_, others == 0
                          ? std::string()
                          : Format(TN_("record_erase_others",
                                       "Another person wrote {} of them.",
                                       "Other people wrote {} of them.",
                                       static_cast<unsigned long>(others)),
                                   CountText(others)));
    const int64_t before = plan ? plan->before_count : 0;
    SetLine(*before_, before == 0
                          ? std::string()
                          : Format(TN_("record_erase_before", "{} entry of it is erased already.",
                                       "{} entries of it are erased already.",
                                       static_cast<unsigned long>(before)),
                                   CountText(before)));
    staysTitle_->set_visible(shown);
    ShowLines(stays_, plan ? plan->stays : std::nullopt, RecordEraseStaysWords);
    session_->set_visible(plan && plan->can_take_session);
    session_->set_sensitive(!counts);
    undone_->set_visible(shown);
    for (Gtk::Widget* each : std::initializer_list<Gtk::Widget*>{
             of_, goesTitle_, &goes_, others_, before_, staysTitle_, &stays_, undone_})
      each->set_opacity(counts ? 0.5 : 1);
  }

  // Every line is on the page: nobody opens anything to learn what isn't erased. A line of
  // a later version, which this one has no words for, is left out.
  void ShowLines(KeyedGroup& group,
                 const std::optional<urnet::SidecarRecordEraseLineList>& lines,
                 std::string (*wordsOf)(const std::string&, int64_t)) {
    std::vector<std::string> keys;
    std::vector<std::string> shown;
    for (const Line& line : ValuesOf(lines)) {
      std::string words = wordsOf(line.id, line.count);
      if (words.empty()) continue;
      asks_ += "\n" + words;
      keys.push_back(line.id);
      shown.push_back(std::move(words));
    }
    group.Show(keys, [&shown](Row& row, size_t index) {
      row.SetTitle(shown[index]);
      row.ShowWhole();
    });
  }

  void ShowTeam(const std::string& step, const Reading* now) {
    const bool can = now && now->plan && now->plan->can_take_team;
    team_->set_visible(can && Is(step, {urnet::SidecarRecordEraseStepPlanning,
                                        urnet::SidecarRecordEraseStepReview,
                                        urnet::SidecarRecordEraseStepDone}));
    team_->set_sensitive(step != urnet::SidecarRecordEraseStepPlanning);
  }

  // The one button that erases. It gives the revision that is drawn, once.
  void ShowYes(const std::string& step, const Reading* now) {
    const bool can = now && now->plan && now->can_erase &&
                     step == urnet::SidecarRecordEraseStepReview;
    SetFootWarning(can ? T_("record_erase_undone", "Erasing can’t be undone.") : "");
    // while the next count is on its way the last one stays read as it is
    if (step != urnet::SidecarRecordEraseStepPlanning) SetFootRequest(can ? asks_ : "");
    if (!can) {
      ShowFoot({});
      return;
    }
    const int64_t revision = now->plan->revision;
    Action yes{T_("record_erase_yes", "Erase for good"), [this, revision] { Erase(revision); }};
    yes.danger = true;
    yes.approves = true;
    yes.enabled = yesTo_ != revision;
    ShowFoot({{ButtonKind::Secondary, yes, yesTo_ == revision}});
  }

  void Erase(int64_t revision) {
    if (std::exchange(yesTo_, revision) == revision) return;
    Act([revision](const Controller& c) { c.sdk().erase(revision); });
  }

  const RecordEraseAsked asked_;
  bool finds_ = asked_.what == What::Nothing;

  Gtk::Label* about_ = nullptr;
  Gtk::Box searchLine_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Spinner searching_;
  MessageCard searchSaid_;
  HeadRead read_;
  KeyedGroup rows_;
  Gtk::Label* more_ = nullptr;

  Gtk::Box working_{Gtk::Orientation::VERTICAL, 0};
  std::string workingWords_;
  MessageCard said_;

  Gtk::Label* of_ = nullptr;
  std::array<Gtk::Label*, 2> notes_{};
  Gtk::Label* scopeTitle_ = nullptr;
  Choice scope_{T_("record_erase_scope", "What to erase"),
                {{urnet::SidecarRecordEraseScopeAll, T_("record_erase_scope_all", "Everything")},
                 {urnet::SidecarRecordEraseScopeContext,
                  T_("record_erase_scope_context", "Messages and files")},
                 {urnet::SidecarRecordEraseScopeFiles,
                  T_("record_erase_scope_blobs", "Only files and long outputs")}},
                [this](const std::string& id) {
                  Act([id](const Controller& c) { c.sdk().chooseScope(id); });
                }};
  KeyedGroup helpers_;
  Gtk::Label* goesTitle_ = nullptr;
  KeyedGroup goes_;
  Gtk::Label* others_ = nullptr;
  Gtk::Label* before_ = nullptr;
  Gtk::Label* staysTitle_ = nullptr;
  KeyedGroup stays_;
  Gtk::Button* session_ = nullptr;
  Gtk::Button* team_ = nullptr;
  Gtk::Label* undone_ = nullptr;
  std::string asks_;       // all that the review says, by its revision
  int64_t yesTo_ = -1;  // the revision that the person said yes to
};

#ifdef UR_DEVELOPER_SHELL
constexpr int64_t kThen = 1'766'000'000'000;

Snapshot SampleFind() {
  Snapshot snapshot;
  Reading& now = snapshot.now;
  snapshot.version = now.version = 1;
  now.step = urnet::SidecarRecordEraseStepFind;
  now.search = urnet::SidecarSessionSearchNone;
  now.read.emplace().state = urnet::SidecarReadContent;
  urnet::SidecarRecordEraseRowList rows;
  const auto add = [&rows](const char* label, const char* device, int64_t bytes) -> Found& {
    Found row;
    row.key = "0192f0c4-0000-7000-8000-00000000000" + std::to_string(rows.size());
    row.kind = urnet::SidecarRecordEraseSession;
    row.label = label;
    row.device_name = device;
    row.last_millis = kThen;
    row.byte_count = bytes;
    rows.push_back(row);
    return rows.back();
  };
  add("fix-login", "sam-laptop", 4'200'000).in_use = true;
  add("سجل الأسبوع\nالثاني", "sam-phone", 310'000);
  add("", "sam-laptop", 52'000).helper = true;
  now.rows = std::move(rows);
  now.more_count = 38;
  return snapshot;
}

Snapshot SampleSearch(const char* search) {
  Snapshot snapshot = SampleFind();
  snapshot.now.query = "0192f0c4";
  snapshot.now.search = search;
  Found entry;
  entry.key = "0192f0c4-0000-7000-8000-000000000009";
  entry.kind = urnet::SidecarRecordEraseEntry;
  snapshot.now.rows = urnet::SidecarRecordEraseRowList{entry};
  snapshot.now.more_count = 0;
  return snapshot;
}

Snapshot SampleReview(const char* step) {
  Snapshot snapshot = SampleFind();
  Reading& now = snapshot.now;
  now.step = step;
  now.can_erase = now.step == urnet::SidecarRecordEraseStepReview;
  Plan plan;
  plan.revision = 3;
  plan.subject = urnet::SidecarRecordEraseSession;
  plan.label = "fix-login";
  plan.device_name = "sam-laptop";
  plan.last_millis = kThen;
  plan.scope_id = urnet::SidecarRecordEraseScopeAll;
  plan.can_choose_scope = true;
  plan.helper_count = 2;
  plan.with_helpers = true;
  plan.others_count = 1;
  plan.before_count = 3;
  const auto line = [](const char* id, int64_t count) {
    Line made;
    made.id = id;
    made.count = count;
    return made;
  };
  plan.goes = urnet::SidecarRecordEraseLineList{line(urnet::SidecarRecordEraseGoesMessages, 42),
                                                line(urnet::SidecarRecordEraseGoesFiles, 7),
                                                line(urnet::SidecarRecordEraseGoesTools, 118),
                                                line(urnet::SidecarRecordEraseGoesModels, 1)};
  plan.stays = urnet::SidecarRecordEraseLineList{line(urnet::SidecarRecordEraseStaysRuns, 1),
                                                 line(urnet::SidecarRecordEraseStaysOpen, 0),
                                                 line(urnet::SidecarRecordEraseStaysMemory, 0),
                                                 line(urnet::SidecarRecordEraseStaysWords, 0),
                                                 line(urnet::SidecarRecordEraseStaysCopies, 0),
                                                 line(urnet::SidecarRecordEraseStaysFacts, 0)};
  plan.can_take_team = true;
  now.plan = plan;
  return snapshot;
}

Snapshot SampleMessage() {
  Snapshot snapshot = SampleReview(urnet::SidecarRecordEraseStepReview);
  Plan& plan = *snapshot.now.plan;
  plan.subject = urnet::SidecarRecordEraseMessage;
  plan.can_choose_scope = plan.can_take_team = false;
  plan.helper_count = plan.others_count = plan.before_count = 0;
  plan.can_take_session = true;
  return snapshot;
}

Snapshot SampleEnd(const char* step, const char* error) {
  Snapshot snapshot = SampleReview(step);
  Reading& now = snapshot.now;
  now.erased_count = 160;
  now.pending_count = 5;
  now.left_count = 3;
  now.error_id = error;
  now.can_retry = !now.error_id.empty();
  return snapshot;
}
#endif

}  // namespace

void AddRecordErase(Areas& areas) {
  areas.AddScreen(RecordEraseRoute().screen, MakesScreen<RecordEraseScreen>());
#ifdef UR_DEVELOPER_SHELL
  const auto add = [&areas](const std::string& name, Snapshot sample) {
    areas.AddPreview(name, {Section::Account,
                            {},
                            [sample = std::move(sample)](const ScreenContext& context) -> Screen* {
                              auto* screen = Gtk::make_managed<RecordEraseScreen>(context);
                              screen->ShowSample(sample);
                              return screen;
                            }});
  };
  add("record-erase", SampleFind());
  add("record-erase-entry", SampleSearch(urnet::SidecarSessionSearchPartial));
  add("record-erase-search-failed", SampleSearch(urnet::SidecarSessionSearchFailed));
  add("record-erase-counting", SampleReview(urnet::SidecarRecordEraseStepPlanning));
  add("record-erase-review", SampleReview(urnet::SidecarRecordEraseStepReview));
  add("record-erase-message", SampleMessage());
  add("record-erase-refused", SampleEnd(urnet::SidecarRecordEraseStepRefused,
                                        urnet::SidecarRecordEraseErrorTooLarge));
  add("record-erase-erasing", SampleReview(urnet::SidecarRecordEraseStepErasing));
  add("record-erase-done", SampleEnd(urnet::SidecarRecordEraseStepDone, ""));
  add("record-erase-goes-on", SampleEnd(urnet::SidecarRecordEraseStepGoesOn, ""));
  add("record-erase-partial", SampleEnd(urnet::SidecarRecordEraseStepPartial,
                                        urnet::SidecarRecordEraseErrorIndex));
  add("record-erase-unsure", SampleEnd(urnet::SidecarRecordEraseStepUnsure,
                                       urnet::SidecarRecordEraseErrorOffline));
#endif
}

}  // namespace urnw::sidecar::settings
