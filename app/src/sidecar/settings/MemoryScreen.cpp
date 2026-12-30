// Memory (T30): what was kept from checked runs and what the person prefers, one
// line for each, all of one a press away.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <optional>
#include <string>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/settings/Settings.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = urnet::SidecarMemoryViewController;
using Snapshot = urnet::SidecarMemorySnapshot;
using Entry = urnet::SidecarMemoryRow;

// The search and the kinds stand over a list too long to read at once.
constexpr int64_t kSearchFrom = 13;
// some ten lines of a preference, and then it scrolls
constexpr int kFieldMaxHeight = 220;

std::string KindWords(const std::string& kind) {
  if (kind == urnet::SidecarMemoryPreference) return T_("amp_preference", "Preference");
  if (kind == urnet::SidecarMemorySuccess) return T_("amp_worked", "What worked");
  if (kind == urnet::SidecarMemoryRepair)
    return T_("amp_repair", "What went wrong and how it was fixed");
  return T_("plan_other", "Other");
}

// Without what the sdk takes off as it saves.
std::string Trimmed(const std::string& typed) {
  const std::string text = SanitizeExternalDisplayText(typed);
  constexpr const char* kSpace = " \t\r\n";
  const size_t first = text.find_first_not_of(kSpace);
  if (first == std::string::npos) return {};
  return text.substr(first, text.find_last_not_of(kSpace) - first + 1);
}

class MemoryScreen : public ListScreen<Controller, Snapshot, Entry> {
 public:
  explicit MemoryScreen(const ScreenContext& context)
      : ListScreen(context, T_("amp_memory", "Memory")) {
    head().AddCard(enabled_);
    head().AddCard(problem_);
    kinds_ =
        Gtk::make_managed<Filters>(T_("amp_memory", "Memory"), [this](const std::string& kind) {
          kind_ = kind == kind_ ? std::string() : kind;
          Search();
        });
    kinds_->set_visible(false);
    head().AddBlock(*kinds_);
    search_ = MakeSearch(T_("amp_search", "Search memory"), [this](const std::string& query) {
      query_ = query;
      Search();
    });
    search_->set_visible(false);
    head().AddBlock(*search_);
    head().AddBlock(read());
    none_ = head().AddNote({});
    none_->set_visible(false);
    list().onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };
    list().MakeCards([this](Row& row, const Entry& entry) {
      row.SetTitle(SanitizeExternalDisplayText(entry.text));
      row.SetNote(JoinFacts({KindWords(entry.kind), AgoText(entry.time_millis)}));
      row.SetGo();
      row.SetSelected(entry.key == openKey());
      row.OnPress([this, key = entry.key] { OpenEntry(key); });
    });

    text_.set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
    text_.set_accepts_tab(false);
    text_.set_top_margin(12);
    text_.set_bottom_margin(12);
    text_.add_css_class("ur-sc-body");
    text_.set_left_margin(16);
    text_.set_right_margin(16);
    urnw::kit::SetAccessibleLabel(text_, T_("amp_preference", "Preference"));
    text_.get_buffer()->signal_changed().connect([this] {
      if (!setting_) ShowEntryFoot();
    });
    editor_.add_css_class("ur-sc-field");
    editor_.set_overflow(Gtk::Overflow::HIDDEN);
    editor_.set_child(text_);
    inner().AddCard(refused_);
    inner().AddCard(now_);
    inner().AddCard(editor_);
    inner().AddCard(words_);
    inner().AddCard(why_);
    ambiguous_ = inner().AddNote(
        T_("amp_ambiguous",
           "Several edits were made before the check passed, so which one fixed it isn’t known."));
    inner().AddNote(T_("bot_run_untrusted_text", "Untrusted text"));
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openMemoryViewController(api);
    });
  }

#ifdef UR_DEVELOPER_SHELL
  void OpenSample(const std::string& key) { OpenEntry(key); }
#endif

 protected:
  void Draw(const Snapshot* snapshot) override {
    ShowRows(snapshot, {T_("amp_nothing_remembered", "Nothing remembered yet"),
                        T_("load_failed", "Couldn't load. Check your connection and try again.")});
    canAct_ = snapshot && snapshot->can_act;
    problem_.Show(snapshot ? MemoryProblemWords(snapshot->failed_reason) : "");
    // whether it is on isn't known before it was read
    const bool isRead = snapshot && snapshot->read && WasRead(*snapshot->read);
    enabled_.Show(
        isRead ? std::vector<std::string>{"enabled"} : std::vector<std::string>{},
        [this, snapshot](Row& row, size_t) {
          row.SetTitle(T_("amp_memory", "Memory"));
          row.SetNote(
              T_("amp_memory_line",
                 "Remembers what worked in your checked runs, so the next one starts ahead."));
          row.SetSwitch(snapshot->enabled,
                        [this](bool on) { Act([on](const Controller& c) { c.setEnabled(on); }); });
          const bool saving = snapshot->act == urnet::SidecarMemoryActSetEnabled;
          row.set_sensitive(canAct_ || saving);
          row.SetSaving(saving);
        });
    ShowSearch(snapshot);
    if (open_.empty()) return;
    const Entry* entry = list().Find(open_);
    if (!entry) {
      CloseEntry();
      return;
    }
    std::string failed;
    if (saved_ && snapshot) {
      saving_ = snapshot->act_key == open_;
      // its text alone says that it is saved: an act that failed can be over before why is here
      if (!saving_ && Trimmed(entry->text) == *saved_) {
        CloseEntry();
        return;
      }
      if (!saving_ && snapshot->failed_key == open_) failed = snapshot->failed_reason;
    }
    ShowEntry(*entry, failed);
  }

 private:
  void ShowSearch(const Snapshot* snapshot) {
    const std::vector<std::pair<std::string, int64_t>> counts =
        snapshot ? std::vector<std::pair<std::string, int64_t>>{{urnet::SidecarMemoryPreference,
                                                                 snapshot->preference_count},
                                                                {urnet::SidecarMemorySuccess,
                                                                 snapshot->success_count},
                                                                {urnet::SidecarMemoryRepair,
                                                                 snapshot->repair_count}}
                 : std::vector<std::pair<std::string, int64_t>>{};
    int64_t held = 0;
    std::vector<Option> options;
    for (const auto& [kind, count] : counts) {
      if (count == 0) continue;
      held += count;
      options.push_back({kind, JoinFacts({KindWords(kind), CountText(count)})});
    }
    const bool many = held >= kSearchFrom;
    search_->set_visible(many);
    kinds_->set_visible(many && options.size() > 1);
    if (snapshot) kind_ = snapshot->kind;
    kinds_->Show(options, kind_.empty() ? std::set<std::string>{} : std::set<std::string>{kind_});
    none_->set_visible(snapshot && snapshot->no_match);
    if (snapshot)
      none_->set_text(Format(T_("amp_none_found", "Nothing remembered matches \"{}\"."),
                             InSentence(snapshot->query)));

    revision_ = canAct_ && held ? snapshot->revision : "";
    ShowMenu();
  }

  // What is shown now is what is erased: the sdk refuses anything remembered since.
  void ShowMenu() {
    const std::string revision = open_.empty() ? revision_ : std::string();
    if (revision == erasable_) return;
    erasable_ = revision;
    SetMenu(revision.empty()
                ? std::vector<Action>{}
                : std::vector<Action>{{T_("amp_erase_all", "Erase all"),
                                       [this, revision] { AskEraseAll(revision); }, true}});
  }

  void Search() {
    Act([kind = kind_, query = query_](const Controller& c) { c.search(kind, query); });
  }

  void AskEraseAll(const std::string& revision) {
    Confirm(*this,
            {T_("amp_erase_all_title", "Erase everything remembered?"),
             T_("amp_erase_all_body", "Your sessions start without it. This can’t be undone."),
             T_("amp_erase_all", "Erase all"), true},
            [this, revision] { Act([revision](const Controller& c) { c.eraseAll(revision); }); });
  }

  void OpenEntry(const std::string& key) {
    const Entry* entry = list().Find(key);
    if (!entry) return;
    open_ = key;
    Forget();
    ShowMenu();
    ShowEntry(*entry, {});
  }

  // What was typed in the open one, and what became of it.
  void Forget() {
    from_.reset();
    saved_.reset();
    saving_ = changed_ = false;
  }

  void CloseEntry() {
    open_.clear();
    Forget();
    ShowMenu();
    ShowFoot({});
    CloseInner();
  }

  // The field takes the text of one just opened, and one that another device changed, but
  // never in place of the person's own words.
  void TakeText(const Entry& entry) {
    if (from_ == entry.text) return;
    const std::string typed = text_.get_buffer()->get_text();
    changed_ = from_ && typed != *from_ && Trimmed(typed) != Trimmed(entry.text);
    from_ = entry.text;
    if (changed_) return;
    setting_ = true;
    text_.get_buffer()->set_text(entry.text);
    setting_ = false;
  }

  // A preference can be changed; what a check found can only be erased. `failed` is why the
  // last change of it wasn't saved.
  void ShowEntry(const Entry& entry, const std::string& failed) {
    editor_.set_visible(entry.can_change);
    words_.Show(entry.can_change ? std::string() : SanitizeExternalDisplayText(entry.text));
    if (entry.can_change && !saving_) TakeText(entry);
    // over their words stands what they would write over
    const std::string whyNot =
        failed.empty() && changed_ ? std::string(urnet::SidecarMemoryChanged) : failed;
    refused_.Show(MemoryProblemWords(whyNot));
    now_.Show(whyNot == urnet::SidecarMemoryChanged ? SanitizeExternalDisplayText(entry.text)
                                                    : std::string());
    std::string why;
    for (const std::string& part : {entry.why, entry.how, entry.passed_check}) {
      if (part.empty()) continue;
      why += (why.empty() ? "" : "\n\n") + SanitizeExternalDisplayText(part);
    }
    why_.Show(why);
    ambiguous_->set_visible(entry.ambiguous);
    text_.set_editable(canAct_);
    ShowEntryFoot();
    OpenInner(entry.key, KindWords(entry.kind), [this] { CloseEntry(); });
  }

  void ShowEntryFoot() {
    const Entry* entry = list().Find(open_);
    if (!entry) return;
    const std::string typed = text_.get_buffer()->get_text();
    const std::string key = entry->key;
    const int64_t version = entry->version;
    if (entry->can_change && typed != entry->text) {
      const bool blank = typed.find_first_not_of(" \t\r\n") == std::string::npos;
      ShowFoot({{ButtonKind::Primary,
                 {T_("save", "Save"),
                  [this, key, version, typed] {
                    // it stays open until it is saved: one that is refused keeps the words
                    saved_ = Trimmed(typed);
                    Act([key, version, typed](const Controller& c) {
                      c.changePreference(key, version, typed);
                    });
                  },
                  false, (canAct_ || saving_) && !blank},
                 saving_}});
      return;
    }
    ShowFoot({{ButtonKind::Secondary,
               {T_("amp_erase", "Erase"),
                [this, key, version] {
                  Act([key, version](const Controller& c) { c.erase(key, version); });
                  CloseEntry();
                },
                true, canAct_}}});
  }

  bool canAct_ = false;
  bool setting_ = false;
  // of the open one: the text that the person began from, and what they last asked to save
  std::optional<std::string> from_;
  std::optional<std::string> saved_;
  bool saving_ = false;   // it is on its way
  bool changed_ = false;  // another device changed the text under the person's own words
  std::string open_;
  std::string kind_;
  std::string query_;
  std::string revision_;  // all of it, as shown
  std::string erasable_;  // what the menu now erases
  KeyedGroup enabled_;
  MessageCard problem_;
  MessageCard refused_;  // over the open one
  TextCard now_;         // and how it is now
  Filters* kinds_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Label* none_ = nullptr;
  GrowingField editor_{kFieldMaxHeight};
  Gtk::TextView text_;
  TextCard words_;
  TextCard why_;
  Gtk::Label* ambiguous_ = nullptr;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(int count) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>(count ? "content" : "empty");
  snapshot.enabled = true;
  snapshot.can_act = true;
  snapshot.revision = "1";
  urnet::SidecarMemoryRowList rows;
  for (int i = 0; i < count; ++i) {
    Entry entry;
    entry.key = std::to_string(i);
    entry.version = 1;
    entry.kind = i % 3 == 0   ? urnet::SidecarMemoryPreference
                 : i % 3 == 1 ? urnet::SidecarMemorySuccess
                              : urnet::SidecarMemoryRepair;
    entry.can_change = i % 3 == 0;
    entry.text = i % 3 == 0   ? "Write commit messages in the past tense."
                 : i % 3 == 1 ? "The tests need the build folder outside the checkout."
                              : "A stale lock file stopped the build; removing it fixed that.";
    entry.why = "From the run fix-login.";
    entry.passed_check = i % 3 ? "All 214 tests passed." : "";
    entry.ambiguous = i == 2;
    entry.untrusted = true;
    entry.time_millis = 1'766'000'000'000;
    rows.push_back(entry);
  }
  snapshot.preference_count = (count + 2) / 3;
  snapshot.success_count = (count + 1) / 3;
  snapshot.repair_count = count / 3;
  SampleRows(snapshot.list, snapshot.rows, std::move(rows));
  return snapshot;
}
#endif

}  // namespace

std::string MemoryProblemWords(const std::string& reason) {
  if (reason.empty()) return {};
  if (reason == urnet::SidecarMemoryChanged)
    return T_("amp_memory_changed", "It changed since you opened it. This is how it is now.");
  if (reason == urnet::SidecarMemoryNotAllowed) return T_("models_not_allowed", "Not allowed");
  if (reason == urnet::SidecarMemoryOffline)
    return T_("load_failed", "Couldn't load. Check your connection and try again.");
  if (reason == urnet::SidecarMemoryTextInvalid)
    return T_("amp_text_invalid", "Too long, or empty.");
  return T_("connected_apps_unconfirmed", "Couldn’t confirm the change");
}

void AddMemory(Areas& areas) {
  areas.AddScreen("memory", MakesScreen<MemoryScreen>());
#ifdef UR_DEVELOPER_SHELL
  const auto add = [&areas](const std::string& name, Snapshot sample, const std::string& open) {
    areas.AddPreview(name,
                     {Section::Account,
                      {},
                      [sample = std::move(sample), open](const ScreenContext& context) -> Screen* {
                        auto* screen = Gtk::make_managed<MemoryScreen>(context);
                        screen->ShowSample(sample);
                        if (!open.empty()) screen->OpenSample(open);
                        return screen;
                      }});
  };
  add("memory", Sample(5), "");
  add("memory-many", Sample(150), "");
  add("memory-none", Sample(0), "");
  add("memory-preference", Sample(5), "0");
  add("memory-repair", Sample(5), "2");
  Snapshot refused = Sample(5);
  refused.failed_reason = urnet::SidecarMemoryChanged;
  add("memory-changed", refused, "");
#endif
}

}  // namespace urnw::sidecar::settings
