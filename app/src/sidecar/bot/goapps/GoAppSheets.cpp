// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/goapps/GoAppSheets.hpp"

#include <algorithm>
#include <initializer_list>
#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/DiffLines.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/goapps/GoAppWords.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarGoAppViewController;
using Snapshot = urnet::SidecarGoAppSnapshot;

void SetNote(Gtk::Label& note, const std::string& text) {
  SetWords(note, text);
  note.set_visible(!text.empty());
}

template <typename Value>
std::string AllOf(const Value& value) {
  return nlohmann::json(value).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

const urnet::SidecarGoAppPlace* PickedOf(const urnet::SidecarGoAppPlaces& places) {
  for (const auto& place : ValuesOf(places.places)) {
    if (place.picked) return &place;
  }
  return nullptr;
}

}  // namespace

// ---- what they share -----------------------------------------------------------------

GoAppSheet::GoAppSheet(Gtk::Widget& over, const Glib::ustring& title, GoAppAct act,
                       std::function<void()> left)
    : LiveSheet(over, title, std::move(left)), act_(std::move(act)) {
  footBox_.append(problem_);
  footBox_.append(foot_);
  SetFoot(footBox_);
}

void GoAppSheet::ShowProblem(const Snapshot& snapshot, const std::string& act) {
  problem_.Show(snapshot.failed_id == act ? GoAppProblemWords(snapshot) : std::string());
}

void GoAppSheet::ShowButtons(std::vector<FootButton> buttons, const std::string& text) {
  foot_.set_visible(!buttons.empty());
  if (buttons.empty()) return;
  Action& yes = buttons.back().action;
  const bool can = yes.enabled && !buttons.back().busy;
  yes.run = [this, run = yes.run] {
    if (isRead()) run();
  };
  foot_.Show(buttons);
  if (auto* button = foot_.primary()) SetAccept(*button, text, can);
}

// ---- what it may do ------------------------------------------------------------------

GoAppReviewWords::GoAppReviewWords(GoAppAct act) : act_(std::move(act)) {
  set_margin(0);
  SetUnder(0);
  agent_ = MakeWords({}, "ur-sc-warned");
  AddBlock(*agent_);
  AddTitle(T_("go_app_may", "What it may do"));
  AddCard(areas_);
  budget_ = AddNote(T_("go_app_needs_budget",
                       "It can use things you pay for. Without a daily budget it can’t "
                       "spend anything."));
  changesTitle_ = AddTitle(T_("go_app_changes", "What changed in the source"));
  AddCard(changes_);
  beforeTitle_ = AddTitle(T_("go_app_allowed_before", "Allowed before"));
  before_ = AddNote(T_("go_app_allowed_before_body",
                       "This is a new file, so none of this counts for it. Turn on what "
                       "it may keep."));
  AddCard(permissions_);
}

void GoAppReviewWords::Show(const urnet::SidecarGoAppReview& review, bool held) {
  SetNote(*agent_, review.agent_name.empty()
                       ? std::string()
                       : Format(T_("go_app_agent_built",
                                   "{} built this. It may do no more than that agent’s run until "
                                   "you allow it here."),
                                Within(review.agent_name)));
  std::vector<std::string> areas;
  for (const auto& area : ValuesOf(review.areas)) areas.push_back(GoAppAreaWords(area));
  if (areas.empty()) areas.push_back(T_("go_app_may_nothing", "It asks for nothing."));
  if (const std::string all = JoinLines(areas); all != areasShown_) {
    areasShown_ = all;
    areas_.Clear();
    for (const std::string& area : areas) AddRow(areas_, area);
  }
  budget_->set_visible(review.needs_budget);
  ShowChanges(ValuesOf(review.changes));

  const auto& permissions = ValuesOf(review.permissions);
  beforeTitle_->set_visible(!permissions.empty());
  before_->set_visible(!permissions.empty());
  std::vector<std::string> keys;
  for (const auto& permission : permissions) keys.push_back(permission.key);
  permissions_.Show(keys, [&](Row& row, size_t index) {
    const auto& permission = permissions[index];
    const GoAppAllowed words = GoAppAllowedWords(permission);
    row.ShowWhole();
    row.SetTitle(words.thing);
    row.SetNoteLines(-1);
    row.SetNote(words.allows);
    row.SetSwitch(permission.kept, [this, key = permission.key](bool kept) {
      act_([key, kept](const Controller& c) { c.keepPermission(key, kept); });
    });
    row.set_sensitive(!held);
  });
}

// A row for each file, and its lines under it once it is opened.
void GoAppReviewWords::ShowChanges(const std::vector<urnet::SidecarGoAppChange>& changes) {
  changesTitle_->set_visible(!changes.empty());
  changes_.set_visible(!changes.empty());
  const bool same = std::equal(
      changes.begin(), changes.end(), held_.begin(), held_.end(),
      [](const auto& change, const Change& held) { return change.path == held.path; });
  if (!same) {
    held_.clear();
    while (auto* child = changes_.get_first_child()) changes_.remove(*child);
    for (const auto& change : changes) {
      Change held;
      held.path = change.path;
      auto* card = Gtk::make_managed<Group>();
      held.row = Gtk::make_managed<Row>();
      held.row->SetExact(Shown(change.path));
      card->Add(*held.row);
      changes_.append(*card);
      held.lines = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
      changes_.append(*held.lines);
      held_.push_back(std::move(held));
    }
  }
  for (size_t i = 0; i < changes.size(); ++i) {
    const auto& change = changes[i];
    Change& held = held_[i];
    held.row->SetNote(JoinFacts(
        {change.kind_id == urnet::SidecarGoAppChangeAdded     ? T_("programs_diff_added", "Added")
         : change.kind_id == urnet::SidecarGoAppChangeRemoved ? T_("programs_diff_removed",
                                                                   "Removed")
                                                              : T_("go_app_changed", "Changed"),
         change.added_count == 0 ? std::string() : "+" + CountText(change.added_count),
         change.removed_count == 0 ? std::string() : "\u2212" + CountText(change.removed_count)}));
    held.row->SetGo();
    const bool open = change.lines.has_value();
    held.row->OnPress([this, path = change.path, open] {
      act_([path, open](const Controller& c) { c.openChange(path, !open); });
    });
    held.lines->set_visible(open);
    const std::string all = open ? AllOf(*change.lines) : std::string();
    if (all == held.shown) continue;
    held.shown = all;
    while (auto* child = held.lines->get_first_child()) held.lines->remove(*child);
    if (open) held.lines->append(*MakeDiff(*change.lines));
  }
}

// ---- before a run --------------------------------------------------------------------

GoAppReviewSheet::GoAppReviewSheet(Gtk::Widget& over, const std::string& name, GoAppAct act,
                                   std::function<void()> left)
    : GoAppSheet(over, Format(T_("go_app_run_title", "Run {}?"), Within(name)), std::move(act),
                 std::move(left)),
      words_(act_) {
  column().append(words_);
}

void GoAppReviewSheet::Show(const Snapshot& snapshot) {
  if (!snapshot.review) return;
  const auto& review = *snapshot.review;
  words_.Show(review, !snapshot.making_id.empty());

  ShowProblem(snapshot, urnet::SidecarGoAppDoRun);
  const bool runs = snapshot.making_id == urnet::SidecarGoAppDoRun;
  SetHeld(runs);
  ShowButtons({{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }, false, !runs}},
               {ButtonKind::Primary,
                {T_("programs_run", "Run"),
                 [this, digest = review.digest] {
                   act_([digest](const Controller& c) { c.confirmRun(digest); });
                 }},
                runs}},
              review.digest);
}

// ---- a publish -----------------------------------------------------------------------

GoAppPublishSheet::GoAppPublishSheet(Gtk::Widget& over, const std::string& host, Acts acts,
                                     std::function<void()> left)
    : GoAppSheet(over, Format(T_("go_app_publish_title", "Publish {}?"), Within(host)), acts.act,
                 std::move(left)),
      acts_(std::move(acts)) {
  words_.set_margin(0);
  words_.SetUnder(0);
  device_ = words_.AddNote({});
  words_.AddTitle(T_("go_app_publish_who", "Who may open it?"));
  words_.AddCard(who_);
  words_.AddTitle(T_("go_app_publish_long", "For how long?"));
  words_.AddCard(howLong_);
  ends_ = words_.AddNote(T_("go_app_ends_with_app", "It stops when you close this app."));
  words_.AddCard(runOn_);
  strangers_ = MakeWords(T_("go_app_strangers",
                            "Strangers can reach it, so whatever it sends or spends waits for "
                            "you."),
                         "ur-sc-warned");
  words_.AddBlock(*strangers_);
  column().append(words_);
}

void GoAppPublishSheet::Show(const Snapshot& snapshot,
                             const urnet::SidecarGoAppQuestion& question) {
  const bool answers = snapshot.making_id == urnet::SidecarGoAppDoAnswer &&
                       snapshot.making_key == question.key;
  SetNote(*device_, question.device_name.empty()
                        ? std::string()
                        : Format(T_("go_app_asks_on", "It asks on {}."),
                                 Within(question.device_name)));
  // both at once, for the question that was shown
  const auto choose = [this, key = question.key, digest = question.digest](
                          const std::string& audience, int64_t millis) {
    return [this, key, digest, audience, millis] {
      act_([key, digest, audience, millis](const Controller& c) {
        c.setPublish(key, digest, audience, millis);
      });
    };
  };
  const auto& audiences = ValuesOf(question.audience_ids);
  who_.Show(audiences, [&](Row& row, size_t index) {
    row.ShowWhole();
    row.SetTitle(GoAppAudienceWords(audiences[index]));
    row.SetChoice(audiences[index] == question.audience_id);
    row.OnPress(choose(audiences[index], question.duration_millis));
    row.set_sensitive(!answers);
  });
  const auto& lengths = ValuesOf(question.durations_millis);
  std::vector<std::string> keys;
  for (const int64_t length : lengths) keys.push_back(std::to_string(length));
  howLong_.Show(keys, [&](Row& row, size_t index) {
    row.ShowWhole();
    row.SetTitle(GoAppLengthWords(lengths[index]));
    row.SetChoice(lengths[index] == question.duration_millis);
    row.OnPress(choose(question.audience_id, lengths[index]));
    row.set_sensitive(!answers);
  });
  ends_->set_visible(question.ends_with_app);
  runOn_.Show(question.can_run_on ? std::vector<std::string>{"run-on"}
                                  : std::vector<std::string>{},
              [this](Row& row, size_t) {
                row.SetTitle(T_("go_app_run_on", "Keep running on"));
                row.SetGo();
                row.OnPress([this] {
                  close();
                  acts_.runOn();
                });
              });
  strangers_->set_visible(question.strangers);

  ShowProblem(snapshot, urnet::SidecarGoAppDoAnswer);
  const auto send = [this](std::function<void(const Controller&)> act) {
    return [this, act = std::move(act)] { act_(act); };
  };
  const auto deny = send([key = question.key, digest = question.digest](const Controller& c) {
    c.answer(key, digest, urnet::SidecarGoAppAccessDeny);
  });
  ShowButtons({{ButtonKind::Secondary,
                {T_("go_app_dont_publish", "Don’t publish"),
                 [this, deny] {
                   close();
                   deny();
                 },
                 false, question.can_answer && !answers}},
               {ButtonKind::Primary,
                {T_("go_app_publish", "Publish"),
                 send([key = question.key, digest = question.digest,
                       audience = question.audience_id,
                       millis = question.duration_millis](const Controller& c) {
                   c.publish(key, digest, audience, millis);
                 }),
                 false, question.can_answer},
                answers}},
              AllOf(question));
}

// ---- keep running on -----------------------------------------------------------------

GoAppPlacesSheet::GoAppPlacesSheet(Gtk::Widget& over, bool runsHere, GoAppAct act,
                                   std::function<void()> moveStorage, std::function<void()> left)
    : GoAppSheet(over, GoAppRunOnWords(runsHere), std::move(act), std::move(left)),
      review_(act_) {
  words_.set_margin(0);
  words_.SetUnder(0);
  words_.AddBlock(read_);
  read_.OnRetry([this] { act_([](const Controller& c) { c.refresh(); }); });
  words_.AddCard(places_);
  // a file that never ran: the yes to its place is the yes to what it may do too
  words_.AddBlock(review_);
  hosts_ = words_.AddNote({});
  data_ = words_.AddNote({});
  move_ = MakeButton(ButtonKind::Text, {T_("storage_move_title", "Move storage"),
                                        [this, moveStorage = std::move(moveStorage)] {
                                          close();
                                          moveStorage();
                                        }});
  move_->set_halign(Gtk::Align::START);
  words_.AddBlock(*move_);
  column().append(words_);
}

void GoAppPlacesSheet::Show(const Snapshot& snapshot) {
  if (!snapshot.places) return;
  const auto& shown = *snapshot.places;
  const auto& places = ValuesOf(shown.places);
  const auto* picked = PickedOf(shown);
  const bool starts = !snapshot.starting_device_id.empty();
  const std::string failed = T_("go_app_run_on_failed", "Your devices couldn’t be read.");
  read_.Show(ReadViewFor(&shown, ReadWords{T_("go_app_run_on_none",
                                              "None of your computers runs ur. Install it there "
                                              "from ur.io/cli."),
                                           failed, failed, failed, failed}));
  std::vector<std::string> keys;
  for (const auto& place : places) keys.push_back(place.device_id);
  places_.Show(keys, [&](Row& row, size_t index) {
    const auto& place = places[index];
    row.ShowWhole();
    row.SetTitle(Shown(place.device_name));
    row.SetNote(JoinFacts({place.place_id == urnet::SidecarGoAppPlaceEnclave
                               ? T_("programs_place_enclave", "Enclave")
                               : "",
                           place.running ? T_("go_app_runs_there", "It runs there already") : ""}));
    row.OnPress([this, device = place.device_id] {
      act_([device](const Controller& c) { c.pickPlace(device); });
    });
    if (!place.online) {
      row.SetStatus(Dot::Offline, T_("program_status_offline", "Offline"));
    } else if (place.running) {
      row.SetValue("");
    } else {
      row.SetChoice(place.picked);
    }
    row.set_sensitive(!starts && place.can_pick);
  });
  review_.set_visible(shown.review.has_value());
  if (shown.review) review_.Show(*shown.review, starts || !snapshot.making_id.empty());
  const auto& hosts = ValuesOf(shown.hosts);
  SetNote(*hosts_, places.empty() || hosts.empty()
                       ? std::string()
                       : Format(T_("go_app_run_on_hosts",
                                   "This also lets it publish {} from there."),
                                NamesText(hosts)));
  const bool moves = shown.data_here && picked;
  SetNote(*data_, moves ? Format(T_("go_app_data_here",
                                    "Its data is stored on this device. While this app is closed, "
                                    "what it saves waits, and it can read only what was kept on "
                                    "{}."),
                                 Within(picked->device_name))
                        : std::string());
  move_->set_visible(moves && shown.can_move_data);

  ShowProblem(snapshot, urnet::SidecarGoAppDoRunOn);
  if (places.empty()) {
    ShowButtons({}, {});
    return;
  }
  const std::string device = picked ? picked->device_id : std::string();
  ShowButtons({{ButtonKind::Primary,
                {picked ? Format(T_("go_app_run_on_start", "Run on {}"),
                                 Within(picked->device_name))
                        : std::string(GoAppRunOnWords(shown.runs_here)),
                 [this, device, digest = shown.digest] {
                   act_([device, digest](const Controller& c) { c.runOn(device, digest); });
                 },
                 false, shown.can_run_on && picked},
                starts}},
              // read again to its end where what it may do changed
              picked ? shown.digest + "\n" + device +
                           (shown.review ? "\n" + shown.review->digest : std::string())
                     : std::string());
}

// ---- the budget ----------------------------------------------------------------------

GoAppBudgetSheet::GoAppBudgetSheet(Gtk::Widget& over, const Snapshot& snapshot, GoAppAct act,
                                   std::function<void()> left)
    : GoAppSheet(over, T_("overrun_daily", "Daily budget"), std::move(act), std::move(left)) {
  column().append(*MakeParagraph(
      Format(T_("go_app_budget_body",
                "What {} may spend in a day on AI models, web search and enclaves. It comes out "
                "of your balance."),
             Within(snapshot.name))));
  usd_ = Gtk::make_managed<FormField>(T_("go_app_budget_field", "USD per day"),
                                      [](const std::string&) {});
  usd_->Set(snapshot.day_budget_usd);
  column().append(*usd_);
}

bool GoAppBudgetSheet::Show(const Snapshot& snapshot) {
  const bool saves = snapshot.making_id == urnet::SidecarGoAppDoBudget;
  const bool refused = snapshot.failed_id == urnet::SidecarGoAppDoBudget;
  // one that was on its way as Save was pressed says nothing of that yet
  const std::string stands = snapshot.making_id + "\n" + snapshot.failed_id + "\n" +
                             std::to_string(snapshot.day_budget_nano_usd);
  if (saves) sentAt_ = "on its way";
  const bool answered = isSent_ && !saves && stands != sentAt_;
  if (answered && !refused) return false;
  // refused, it stays with the reason
  if (answered) isSent_ = false;
  usd_->SetWhy(refused && snapshot.error_id == urnet::SidecarGoAppErrorAmount
                   ? T_("go_app_budget_bad", "Enter an amount, such as 2.50.")
                   : "");
  ShowProblem(snapshot, urnet::SidecarGoAppDoBudget);
  ShowButtons({{ButtonKind::Primary,
                {T_("save", "Save"),
                 [this, stands] {
                   isSent_ = true;
                   sentAt_ = stands;
                   act_([usd = usd_->text()](const Controller& c) { c.setDayBudget(usd); });
                 },
                 false, snapshot.making_id.empty()},
                saves}},
              {});
  return true;
}

// ---- all of them ---------------------------------------------------------------------

void GoAppSheets::Show(const Snapshot& snapshot) {
  shown_ = snapshot;
  if (shown_->faults) shown_->faults->rows.reset();
  Keep(
      review_, snapshot.review.has_value(),
      [&] {
        return std::make_unique<GoAppReviewSheet>(over_, snapshot.name, acts_.act, [this] {
          acts_.act([](const Controller& c) { c.cancelRun(); });
        });
      },
      [&](GoAppReviewSheet& sheet) { sheet.Show(snapshot); });
  Keep(
      places_, snapshot.places.has_value(),
      [&] {
        return std::make_unique<GoAppPlacesSheet>(over_, snapshot.places->runs_here, acts_.act, acts_.moveStorage, [this] {
          acts_.act([](const Controller& c) { c.openPlaces(false); });
        });
      },
      [&](GoAppPlacesSheet& sheet) { sheet.Show(snapshot); });

  // a question that was answered, or sent, asks nothing more
  const urnet::SidecarGoAppQuestion* asked = nullptr;
  for (const auto& question : ValuesOf(snapshot.questions)) {
    if (question.key == publishing_ && question.approval_id.empty() &&
        question.kind_id == urnet::SidecarGoAppAskPublish)
      asked = &question;
  }
  if (!asked) publishing_.clear();
  Keep(
      publish_, asked != nullptr,
      [&] {
        return std::make_unique<GoAppPublishSheet>(
            over_, asked->host,
            GoAppPublishSheet::Acts{
                acts_.act,
                [this] { acts_.act([](const Controller& c) { c.openPlaces(true); }); }},
            [this] { publishing_.clear(); });
      },
      [&](GoAppPublishSheet& sheet) { sheet.Show(snapshot, *asked); });

  bool budgets = isBudgeting_;
  Keep(
      budget_, isBudgeting_,
      [&] {
        return std::make_unique<GoAppBudgetSheet>(over_, snapshot, acts_.act,
                                                  [this] { isBudgeting_ = false; });
      },
      [&](GoAppBudgetSheet& sheet) { budgets = sheet.Show(snapshot); });
  if (isBudgeting_ && !budgets) {
    isBudgeting_ = false;
    budget_->Finish();
  }
}

void GoAppSheets::OpenPublish(const std::string& question) {
  publishing_ = question;
  // one that was closed stays so until it is let go
  publish_.reset();
  if (shown_) Show(*shown_);
}

void GoAppSheets::OpenBudget() {
  isBudgeting_ = true;
  budget_.reset();
  if (shown_) Show(*shown_);
}

void GoAppSheets::Clear() {
  shown_.reset();
  publishing_.clear();
  isBudgeting_ = false;
  review_.reset();
  publish_.reset();
  places_.reset();
  budget_.reset();
}

LiveSheet* GoAppSheets::open() const {
  for (LiveSheet* sheet : std::initializer_list<LiveSheet*>{review_.get(), publish_.get(),
                                                            places_.get(), budget_.get()}) {
    if (sheet && sheet->get_visible()) return sheet;
  }
  return nullptr;
}

}  // namespace urnw::sidecar::bot
