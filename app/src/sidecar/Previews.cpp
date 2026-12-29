// The kit and the shell with values written here, to look at without an account
// (URNETWORK_PREVIEW_UI=sidecar.kit, .controls, .reads, .list, .account; bin/linux-check
// --screens). Compiled into a developer's build alone (the developer_shell option).
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <memory>

#include "PaneKit.hpp"
#include "sidecar/AccountList.hpp"
#include "UsageBar.hpp"
#include "sidecar/Areas.hpp"
#include "sidecar/ComputeBar.hpp"
#include "sidecar/ComputeBarSamples.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/LimitWords.hpp"
#include "sidecar/Screen.hpp"
#include "sidecar/Unlock.hpp"
#include "sidecar/WindowedList.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {
namespace {

std::vector<Option> Options(const std::vector<std::string>& labels) {
  std::vector<Option> options;
  for (const std::string& label : labels) options.push_back({label, label});
  return options;
}

// The compute balance bar in each of its states, the first under a transfer balance's.
class ComputeBarPreview : public Screen {
 public:
  explicit ComputeBarPreview(const ScreenContext& context) : Screen(context, "Compute bar") {
    ShowsWithoutSidecar();
    for (const auto& [name, state] : ComputeBarSampleNames()) {
      column().AddTitle(name);
      auto* card = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 16);
      if (sources_.empty()) {
        auto* transfer = Gtk::make_managed<UsageBar>();
        UsageBarData data;
        data.usedByteCount = 3'100'000'000;
        data.pendingByteCount = 1'200'000'000;
        data.availableByteCount = 28'000'000'000;
        transfer->SetData(data);
        transfer->SetShowReferrals(false);
        card->append(*transfer);
      }
      sources_.push_back(std::make_unique<ComputeBarSource>());
      sources_.back()->Show(ComputeBarSample(state));
      card->append(*Gtk::make_managed<ComputeBar>(*sources_.back()));
      column().AddBlock(*card);
    }
  }
  ~ComputeBarPreview() override { column().Clear(); }  // the bars before their sources

 private:
  std::vector<std::unique_ptr<ComputeBarSource>> sources_;
};

// The kit's parts, under names the gallery uses on every platform.
class KitPreview : public Screen {
 public:
  explicit KitPreview(const ScreenContext& context) : Screen(context, "Kit") {
    ShowsWithoutSidecar();
    SetMenu({{"Rename", [] {}}, {"Delete", [] {}, true}});
    column().AddCard(*MakeAttention({"limiter-fix wants to run a command",
                                     "It has no permission for this folder.",
                                     "rm -rf ~/work/api/.cache/very-long-folder-name/build-output",
                                     {{"Allow once", [] {}}, {"Refuse", [] {}, true},
                                      {"Always allow here", [] {}}}}));
    column().AddTitle("Rows");
    Group& rows = *column().AddGroup();
    auto row = [&rows](const char* title, const char* note) -> Row& {
      auto* made = Gtk::make_managed<Row>(title);
      made->SetNote(note);
      rows.Add(*made);
      return *made;
    };
    Row& go = row("api", "This device · 9 min. ago");
    go.SetIcon(*MakeIcon(icons::kStorage));
    go.SetGo("1.2 GB");
    go.OnPress([] {});
    row("Working", "3 of 7 steps").SetStatus(Dot::Working, "Fixing the limiter");
    row("Waiting", "").SetStatus(Dot::Waiting, "Waits for you");
    row("Offline", "").SetStatus(Dot::Offline, "Offline");
    row("Pro", "").SetChip("Needs you", Tone::Caution);
    row("Keep mail on this device", "Up to 2 GB").SetSwitch(true, [](bool) {});
    row("Long value", "").SetValue(
        "A value far too long to stand beside the title of its row, which goes whole under it");
    row("Not here", "").SetOff("Only an owner can change this");
    Row& selected = row("Selected", "Its page shows beside the list");
    selected.SetGo();
    selected.SetSelected(true);
    selected.OnPress([] {});
    row("Menu", "").SetMenu({{"Move", [] {}}, {"Delete", [] {}, true}});
    row("Busy", "").SetBusy(true);
    column().AddNote("A note says what follows from the card over it, in full, on as many lines as "
                     "it takes.");
    column().AddTitle("Facts");
    Group& facts = *column().AddGroup();
    facts.AddBlock(*MakeFacts({{"Model", "claude-sonnet"},
                               {"Spent", MoneyText(12'400'000'000, Money::Balance)},
                               {"Folder", "/home/sam/work/api/services/limiter/internal/window"}}));
    auto* foot = MakeButton(ButtonKind::Primary, {"Start", [] {}});
    SetFoot(foot);
  }
};

class ControlsPreview : public Screen {
 public:
  explicit ControlsPreview(const ScreenContext& context) : Screen(context, "Controls") {
    ShowsWithoutSidecar();
    column().AddBlock(*MakeSearch("Search messages", [](const std::string&) {}));
    auto* few = Gtk::make_managed<Choice>(
        "Period", Options({"Day", "Week", "Month"}), [](const std::string&) {});
    few->Set("Week");
    column().AddBlock(*few);
    auto* wordy = Gtk::make_managed<Choice>(
        "Where",
        Options({"On this device only, never copied anywhere else",
                 "On every device of the network, sealed end to end"}),
        [](const std::string&) {});
    wordy->Set("On this device only, never copied anywhere else");
    column().AddBlock(*wordy);

    column().AddTitle("Progress");
    Group& bars = *column().AddGroup();
    auto bar = [&bars](const ProgressBar& shown, const char* words, const char* doing) {
      auto* progress = Gtk::make_managed<Progress>();
      progress->Show(shown, words, doing);
      bars.AddBlock(*progress);
    };
    bar(ProgressOfSteps({{1, 0}, {1, 1}, {0.5, 0}, {0, 0}, {0, 0}}), "2 of 5 steps, 1 failed",
        "Running the tests");
    bar(ProgressOfCount(180, 12, 400), "192 of 400 repos", "");
    bar({}, "Looks for repos", "Reading the folder");

    column().AddTitle("Groups");
    Group& counts = *column().AddGroup();
    counts.AddBlock(*MakeCountStrip(
        {{4, Tone::Info}, {60, Tone::Good}, {3, Tone::Caution}, {1, Tone::Danger}, {9, Tone::Neutral}}));
    auto* rows = Gtk::make_managed<Group>();
    rows->Add(*Gtk::make_managed<Row>("limiter-fix"));
    rows->Add(*Gtk::make_managed<Row>("docs-pass"));
    auto* fold = Gtk::make_managed<FoldSection>("Running", *rows);
    fold->SetCount(2);
    fold->SetOpen(true, true);
    column().AddCard(*fold);

    auto* filters = Gtk::make_managed<Filters>("Sessions", [this](const std::string& id) {
      if (filtersOn_.erase(id) == 0) filtersOn_.insert(id);
    });
    filters->Show({{"needs", "Needs you 3"}, {"running", "Running 12"}, {"waiting", "Waiting 4"},
                   {"finished", "Done 81"}, {"failed", "Failed 1"}, {"archived", "Archived on another device 7"}},
                  filtersOn_);
    column().AddBlock(*filters);

    column().AddTitle("Buttons");
    column().AddBlock(*MakeActions({{"Open", [] {}}, {"Copy", [this] { CopyText(*this, "copied"); }},
                                    {"Delete", [this] { Ask(); }, true},
                                    {"Send when approved", [] {}, false, true, true}}));
    column().AddBlock(*MakeButton(ButtonKind::Secondary, {"Review the move", [this] { OpenSheet(); }}));
  }

 private:
  std::set<std::string> filtersOn_ = {"running"};
  void Ask() {
    Confirm(*this,
            {"Delete limiter-fix?",
             "Its folder and its history go from this device. What it pushed stays.", "Delete", true},
            [] {});
  }
  void OpenSheet() {
    auto* sheet = new Sheet(*this, "Move 14 repos to nas");
    auto* group = Gtk::make_managed<Group>();
    for (int repo = 1; repo <= 14; ++repo) {
      auto* row = Gtk::make_managed<Row>("api-" + std::to_string(repo));
      row->SetValue("400 MB");
      group->Add(*row);
    }
    sheet->column().append(*group);
    sheet->column().append(*MakeNote("They stay on this device until nas has all of them."));
    Action move{"Move", [sheet] { sheet->close(); }};
    move.approves = true;
    sheet->SetFoot(move);
    sheet->signal_hide().connect([sheet] { delete sheet; });
    sheet->present();
  }
};

// What a read can be, one under the other.
class ReadsPreview : public Screen {
 public:
  explicit ReadsPreview(const ScreenContext& context) : Screen(context, "Reads") {
    ShowsWithoutSidecar();
    auto part = [this](const char* title, const ReadView& view, std::optional<Action> empty = {}) {
      column().AddTitle(title);
      auto* rows = Gtk::make_managed<Group>();
      auto* row = Gtk::make_managed<Row>("limiter-fix");
      row->SetNote("This device · 9 min. ago");
      rows->Add(*row);
      auto* box = Gtk::make_managed<ReadBox>(*rows, 2);
      box->Show(view, empty);
      column().AddCard(*box);
    };
    part("Loading", {});
    part("Content", {ReadBody::Content, {}, false, Staleness::None, 0});
    part("Offline", {ReadBody::Content, {}, true, Staleness::Offline, 1'766'000'000'000});
    part("Empty", {ReadBody::Message, "No sessions yet.", false, Staleness::None, 0},
         Action{"Start a session", [] {}});
    part("Failed", {ReadBody::Message, "Sessions couldn't be read.", true, Staleness::None, 0});
    part("Unavailable", {ReadBody::Message, "Not available right now", false, Staleness::None, 0});
  }
};

// A thread that grows at its foot and loads at its head, over a source of its own.
class ListPreview : public Screen {
 public:
  explicit ListPreview(const ScreenContext& context) : Screen(context, "List") {
    ShowsWithoutSidecar();
    auto* list = Gtk::make_managed<WindowedList<Line>>(ListWindow::Newest::Bottom, "Messages");
    list_ = list;
    list->make = [] {
      auto* label = Gtk::make_managed<Gtk::Label>();
      label->add_css_class("ur-sc-body");
      label->set_xalign(0);
      label->set_wrap(true);
      label->set_margin(12);
      return label;
    };
    list->draw = [](Gtk::Widget& row, const Line& line, const std::string& text) {
      static_cast<Gtk::Label&>(row).set_text(line.words + text);
    };
    list->onOlder = [this] { LoadOlder(); };
    SetBody(*list);
    ends_ = true;
    AddRows(0, 60, true);
    ticking_ = Glib::signal_timeout().connect(
        [this] {
          if (++ticks_ % 20 == 0) AddRows(count_, 1, false);
          Snapshot snapshot = Next();
          snapshot.texts = std::vector<Text>{{std::to_string(newest_), " word", true, false}};
          list_->Show(snapshot);
          return ticks_ < 200;
        },
        100);
  }
  ~ListPreview() override {
    ticking_.disconnect();
    loading_.disconnect();
  }

 private:
  struct Line {
    std::string key;
    int64_t version = 1;
    std::string words;
  };
  struct Edit {
    int64_t start = 0;
    int64_t removed = 0;
    int64_t added = 0;
  };
  struct Window {
    bool has_older = false;
    bool has_newer = false;
    std::string older = "idle";
    std::string newer = "idle";
    bool reset = false;
    std::optional<std::vector<Edit>> edits;
  };
  struct Text {
    std::string key;
    std::string text;
    bool append = false;
    bool drop = false;
  };
  struct Snapshot {
    std::optional<Window> list;
    std::optional<std::vector<Line>> rows;
    std::optional<std::vector<Text>> texts;
  };

  Snapshot Next(const char* older = "idle") const {
    Snapshot snapshot;
    snapshot.list = Window{};
    snapshot.list->has_older = ends_;
    snapshot.list->older = older;
    return snapshot;
  }
  void AddRows(int64_t at, int count, bool older) {
    Snapshot snapshot = Next();
    snapshot.list->edits = std::vector<Edit>{{at, 0, count}};
    std::vector<Line> rows;
    for (int i = 0; i < count; ++i) {
      const int number = older ? oldest_ - count + i : ++newest_;
      rows.push_back({std::to_string(number), 1, "Row " + std::to_string(number)});
    }
    if (older) oldest_ -= count;
    snapshot.rows = std::move(rows);
    count_ += count;
    list_->Show(snapshot);
  }
  void LoadOlder() {
    list_->Show(Next("loading"));
    loading_ = Glib::signal_timeout().connect(
        [this] {
          ends_ = oldest_ > -200;
          AddRows(0, 40, true);
          return false;
        },
        500);
  }

  WindowedList<Line>* list_ = nullptr;
  bool ends_ = false;  // there are older rows
  int64_t count_ = 0;
  int oldest_ = 1;
  int newest_ = 0;
  int ticks_ = 0;
  sigc::connection ticking_;
  sigc::connection loading_;
};

// The keys that the idle time locked, over what the person was writing: the dialog once,
// and the card that stays.
class UnlockPreview : public Screen {
 public:
  explicit UnlockPreview(const ScreenContext& context)
      : Screen(context, "New message"), host_(context.host) {
    ShowsWithoutSidecar();
    auto* card = Gtk::make_managed<UnlockCard>(host_);
    card->Show(host_.state(), true);
    column().AddCard(*card);
    column().AddBlock(*MakeSearch("Search messages", [](const std::string&) {}));
    column().AddNote("Thursday works for me. I bring the drawings, and we go through them");
    signal_map().connect([this] {
      if (sheet_) return;
      sheet_ = std::make_unique<UnlockSheet>(host_, *this);
      sheet_->Show(host_.state());
      sheet_->present();
    });
  }

 private:
  Host& host_;
  std::unique_ptr<UnlockSheet> sheet_;
};

// Account's list as the sdk orders it: in a team its two pages come after Account (A3).
urnet::SidecarAccountRowsSnapshot AccountRows(bool team) {
  urnet::SidecarAccountRowsSnapshot snapshot;
  snapshot.rows = urnet::SidecarAccountRowList{};
  const auto add = [&snapshot](const char* group, const char* id, const char* value = "",
                               int64_t count = 0, bool enabled = true) {
    urnet::SidecarAccountRow row;
    row.id = id;
    row.group_id = group;
    row.enabled = enabled;
    row.value_id = value;
    row.count = count;
    snapshot.rows->push_back(row);
  };
  const auto scores = [&add] {
    add("account", "leaderboard", urnet::SidecarAccountValueProjected, 173);
    add("account", "compute_balance");
  };
  add("account", "account");
  if (!team) scores();
  add("account", "team",
      team ? urnet::SidecarAccountValueWaiting : urnet::SidecarAccountValueCreateTeam, 2);
  add("account", "bridge", urnet::SidecarAccountValueDevices, 4);
  if (team) scores();
  add("account", "connected_apps", "", 0, team);
  add("account", "plans");
  add("account", "storage");
  for (const char* id : {"network", "earnings", "settings"}) add("app", id);
  if (team) add("app", "developer");
  return snapshot;
}

std::string TextOf(GtkWidget* widget) {
  if (GTK_IS_LABEL(widget)) return gtk_label_get_text(GTK_LABEL(widget));
  if (GTK_IS_TEXT(widget)) return gtk_editable_get_text(GTK_EDITABLE(widget));
  if (GTK_IS_TEXT_VIEW(widget)) {
    return Glib::wrap(gtk_text_view_get_buffer(GTK_TEXT_VIEW(widget)), true)->get_text();
  }
  return {};
}

// Words, a name or a number. A mark such as a status dot is drawn from any font that has it.
bool IsWritten(const std::string& text) {
  const Glib::ustring written(text);
  return std::any_of(written.begin(), written.end(),
                     [](gunichar each) { return g_unichar_isalnum(each) != FALSE; });
}

void ReportFontsUnder(GtkWidget* widget, const Glib::ustring& system) {
  if (!gtk_widget_get_mapped(widget)) return;
  const std::string text = TextOf(widget);
  if (IsWritten(text)) {
    const char* family = pango_font_description_get_family(
        pango_context_get_font_description(gtk_widget_get_pango_context(widget)));
    if (!family || system == family) {
      const auto classes = Glib::wrap(widget)->get_css_classes();
      std::string named = G_OBJECT_TYPE_NAME(widget);
      for (const auto& each : classes) named += "." + each;
      g_warning("preview: no font of the app's on %s: %s", named.c_str(), text.c_str());
    }
  }
  for (auto* child = gtk_widget_get_first_child(widget); child;
       child = gtk_widget_get_next_sibling(child)) {
    ReportFontsUnder(child, system);
  }
}

template <typename Made>
Areas::Factory Make() {
  return [](const ScreenContext& context) -> Screen* { return Gtk::make_managed<Made>(context); };
}

}  // namespace

void ReportFonts(const std::vector<Gtk::Widget*>& parts) {
  const Glib::ustring system =
      Pango::FontDescription(Gtk::Settings::get_default()->property_gtk_font_name().get_value())
          .get_family();
  for (Gtk::Widget* part : parts) ReportFontsUnder(part->gobj(), system);
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (window != parts.front()->get_root()) ReportFontsUnder(window->Gtk::Widget::gobj(), system);
  }
}

void AddShellPreviews(Areas& areas) {
  areas.AddPreview("kit", {Section::Account, {}, Make<KitPreview>()});
  areas.AddPreview("compute-bar", {Section::Account, {}, Make<ComputeBarPreview>()});
  areas.AddPreview("controls", {Section::Account, {}, Make<ControlsPreview>()});
  areas.AddPreview("reads", {Section::Account, {}, Make<ReadsPreview>()});
  areas.AddPreview("list", {Section::Support, {}, Make<ListPreview>()});
  ShellState state;
  state.badges = {{"burner", 7}, {"bot", 40, true}, {"support", 99, true}};
  state.bar = {"waiting", 3, 1'288'490'188, 0, "sam-phone", "nas", {}, 0, "move", "storage_move"};
  areas.AddPreview("burner", {Section::Burner, {}, {}, state});
  // the network needs a newer version, over what still works and over a bar of its own
  ShellState older = state;
  older.updateRequired = true;
  areas.AddPreview("update-required", {Section::Burner, {}, {}, older});
  // as many devices are connected as the plan allows, and this computer isn't
  ShellState held = state;
  urnet::SidecarLimitText devices;
  devices.fact_key = "limit_fact_devices";
  devices.offer_key = "limit_help_disconnect_plan";
  devices.used = devices.limit = 4;
  held.deviceLimit = LimitText(devices);
  areas.AddPreview("device-limit", {Section::Burner, {}, {}, held});
  // a computer that isn't in the network yet: why, and the way in
  ShellState outside;
  outside.state = "set_up";
  areas.AddPreview("outside-set-up", {Section::Burner, {}, {}, outside});
  outside.state = "waiting";
  outside.reason = "device";
  areas.AddPreview("outside-waiting", {Section::Bot, {}, {}, outside});
  outside.reason = "restore_words";
  areas.AddPreview("outside-restore", {Section::Burner, {}, {}, outside});
  // the first computer of a Team that nobody has paid for
  outside.state = "unavailable";
  outside.reason = "not_paired";
  outside.action = "pair";
  outside.actionError = "team_unpaid";
  areas.AddPreview("team-unpaid-buy", {Section::Account,
                                       MakesSample<AccountList>(AccountRows(true)),
                                       {},
                                       outside,
                                       {Route{"pending_approvals"}}});
  // removed from the network, and still keeping its storage
  ShellState removed;
  removed.state = "unavailable";
  removed.reason = "revoked";
  removed.signedOutStorage = true;
  areas.AddPreview("removed-storage", {Section::Burner, {}, {}, removed});
  // this computer's keys are locked
  ShellState locked;
  locked.state = "unavailable";
  locked.reason = "locked";
  locked.action = "unlock";
  locked.inApp = true;
  locked.lock = {"secret_service", "closed"};
  areas.AddPreview("unlock", {Section::Burner, {}, {}, locked});
  areas.AddPreview("unlock-dialog",
                   {Section::Burner, {}, Make<UnlockPreview>(), locked, {Route{"new_message"}}});
  ShellState asking = locked;
  asking.busy = "unlock_dialog";
  areas.AddPreview("unlock-asking", {Section::Bot, {}, {}, asking});
  ShellState away = locked;
  away.lock.wait = "unreached";
  areas.AddPreview("unlock-unreached", {Section::Bot, {}, {}, away});
  ShellState pass = locked;
  pass.lock = {"key_file", "", true};
  pass.actionError = "wrong_pass";
  areas.AddPreview("unlock-pass", {Section::Burner, {}, {}, pass});
  areas.AddPreview("unlock-pass-dialog",
                   {Section::Burner, {}, Make<UnlockPreview>(), pass, {Route{"new_message"}}});
  pass.actionError = "too_many_tries";
  pass.lock.retryAfterSeconds = 90;
  areas.AddPreview("unlock-tries", {Section::Bot, {}, {}, pass});
  ShellState working;
  working.working = {"bot", "burner"};
  working.badges = {{"bot", 3}};
  areas.AddPreview("working", {Section::Bot, {}, {}, working});
  ShellState needing;
  needing.needing = {"bot"};
  needing.badges = {{"burner", 7}};
  areas.AddPreview("needs-you-dot", {Section::Connect, {}, {}, needing});
  state.bar = {"moving", 3, 1'288'490'188, 429'496'729,   "sam-phone", "nas",
               {},       0, "open",        "storage_move"};
  for (const auto& [group, ids] : std::vector<std::pair<std::string, std::vector<std::string>>>{
           {"approvals", {"pending_approvals", "automatic_approvals", "lasting_approvals"}},
           {"privacy", {"privacy", "disclosures"}},
           {"devices", {"other_devices", "connected_services", "calendars"}},
           {"agents",
            {"agents", "models", "model_providers", "memory", "skills", "default_mentor"}}}) {
    for (const std::string& id : ids) state.settingsRows.push_back({id, group, true});
  }
  areas.AddPreview("account",
                   {Section::Account, MakesSample<AccountList>(AccountRows(false)), {}, state});
  areas.AddPreview("account-team",
                   {Section::Account, MakesSample<AccountList>(AccountRows(true)), {}, state});
  state.bar = {};
  // a page of the list, and today's Settings with the sidecar's rows
  areas.AddPreview(
      "account-storage",
      {Section::Account, MakesSample<AccountList>(AccountRows(true)), {}, state, {Route{"ST3"}}});
  areas.AddPreview("account-settings", {Section::Account,
                                        MakesSample<AccountList>(AccountRows(true)),
                                        {},
                                        state,
                                        {Route{"settings"}}});
}

}  // namespace urnw::sidecar
