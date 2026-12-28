// Privacy (T40, T41): the secrets found in runs with what was decided about each,
// and the ones the person saved. No secret is on it, only its masked form.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <array>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/settings/ApprovalKey.hpp"
#include "sidecar/settings/PrivacyParts.hpp"
#include "sidecar/settings/RecordErase.hpp"
#include "sidecar/settings/SecretSaveSheet.hpp"
#include "sidecar/settings/Settings.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Reading = urnet::SidecarPrivacySnapshot;
using Found = urnet::SidecarPrivacyRow;
using Flag = urnet::SidecarPrivacyTeamFlag;

// The controller gives its whole list at once, so it has no "since": this gives it
// the shape ControllerHolder reads. A reading's version stands for all of it.
struct Snapshot {
  int64_t version = 0;
  Reading now;
};

class Controller {
 public:
  explicit Controller(urnet::SidecarPrivacyViewController controller)
      : controller_(std::move(controller)) {}
  explicit operator bool() const { return static_cast<bool>(controller_); }
  auto addListener(std::function<void()> heard) const {
    return controller_.addListener(std::move(heard));
  }
  std::optional<Snapshot> getSnapshotSince(int64_t version) const {
    std::optional<Reading> now = controller_.getSnapshot();
    if (!now || now->Version <= version) return std::nullopt;
    const int64_t read = now->Version;
    return Snapshot{read, *std::move(now)};
  }
  void start() const { controller_.start(); }
  void stop() const { controller_.stop(); }
  void close() const { controller_.close(); }
  void refresh() const { controller_.refresh(); }
  void setSearch(const std::string& text) const { controller_.setSearch(text); }
  void decide(int64_t version, int64_t index, bool keep, bool all) const {
    controller_.decide(version, index, keep, all);
  }
  void erase(int64_t version, int64_t index) const { controller_.erase(version, index); }
  void searchStores(int64_t version, int64_t index) const {
    controller_.searchStores(version, index);
  }
  void redactStore(int64_t version, int64_t index, bool all) const {
    controller_.redactStore(version, index, all);
  }

 private:
  urnet::SidecarPrivacyViewController controller_;
};

bool Asks(const Found& found) { return found.CanKeep || found.CanRedact; }

std::string Text(const std::string& text) { return SanitizeExternalDisplayText(text); }

// The inner page of the files of harnesses, and those of the entries flagged in the Team's
// record: no found value's key is one of these.
constexpr const char* kFiles = "files";
constexpr const char* kFlag = "flag ";

// What a redaction leaves as it is, before it and after it (T39).
const char* NoteWords(const std::string& id) {
  if (id != urnet::SidecarPrivacyNoteCommits) return "";
  return T_("private_commits",
            "Commits aren’t changed. If this text is in one, change the password or key.");
}

class PrivacyScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit PrivacyScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("private_title", "Privacy")) {
    column().AddCard(unread_);
    reading_ = MakeSkeletonRows(4);
    column().AddBlock(*reading_);
    for (Gtk::Label*& note : notices_) {
      note = column().AddNote({});
      note->set_visible(false);
    }
    search_ = MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& text) {
      Act([text](const Controller& c) { c.setSearch(text); });
    });
    column().AddBlock(*search_);
    foundTitle_ = column().AddTitle(T_("private_redacted", "Redacted"));
    column().AddCard(foundNone_);
    column().AddCard(found_);
    savedTitle_ = column().AddTitle(T_("private_saved", "Saved secrets"));
    column().AddCard(savedNone_);
    column().AddCard(saved_);
    column().AddCard(saveRow_);
    // always there: nothing on this page has to be read for it
    eraseRow_.Show({"erase"}, [this](Row& row, size_t) {
      row.SetTitle(T_("record_erase_title", "Erase from the record"));
      row.SetNote(T_("record_erase_line",
                     "Erases for good what your record holds of a session or a message, on every "
                     "device that has it."));
      row.SetNoteLines(-1);
      row.SetGo();
      row.OnPress([this] { this->context().open(RecordEraseRoute()); });
    });
    column().AddCard(eraseRow_);
    column().AddCard(filesRow_);
    column().AddBlock(key_);
    flagsTitle_ = column().AddTitle(T_("private_flags_title", "Flagged in the Team’s record"));
    column().AddCard(flags_);
    flagsMore_ = column().AddNote({});

    recommended_ = inner().AddNote({});
    leaves_ = inner().AddNote({});
    inner().AddCard(facts_);
    copiesTitle_ = inner().AddTitle(T_("private_recipients", "Sent to"));
    inner().AddCard(copies_);
    note_ = inner().AddNote({});
    inner().AddBlock(files_);
    inner().AddBlock(flag_);
    ShowParts(false);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api&) {
      return Controller(sidecar.openPrivacyViewController());
    });
    if (!ApprovalKeyPart::CanBeHere()) return;
    key_.SetHolder(Hold<ApprovalKeyController, ApprovalKeyPart::Snapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return ApprovalKeyController(sidecar.openPresenceKeyViewController(api));
        },
        [this](const ApprovalKeyPart::Snapshot* snapshot) { key_.Show(snapshot); }));
  }

#ifdef UR_DEVELOPER_SHELL
  void ShowKey(const ApprovalKeyPart::Snapshot& key) { key_.Show(&key); }
  void ShowSave(const SecretSaveSheet::Snapshot& save) {
    SaveSecret();
    save_->Show(&save);
  }
  void OpenSample(const std::string& key) {
    open_ = key;
    ShowInner();
  }
#endif

 protected:
  void Draw(const Snapshot* snapshot) override {
    shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
    const bool busy = shown_ && shown_->now.Busy;
    reading_->set_visible(busy);
    unread_.Show(
        shown_ ? "" : T_("sidecar_state_unavailable", "Not available right now"),
        Action{T_("retry", "Retry"), [this] { Act([](const Controller& c) { c.refresh(); }); }});
    ShowParts(shown_ && !busy);
    if (shown_ && !busy) {
      ShowNotices();
      ShowFound();
      ShowSaved();
      ShowFlags();
    }
    ShowInner();
  }

  void OnInner() override {
    if (!shown_ || shown_->now.Busy) return;
    ShowFound();
    ShowSaved();
    ShowFlags();
  }

 private:
  void ShowParts(bool shown) {
    // it stays while the person types in it, whatever is found
    search_->set_visible(shown && (shown_->now.Split || !search_->get_text().empty()));
    foundTitle_->set_visible(shown);
    savedTitle_->set_visible(shown);
    saveRow_.Show(shown ? std::vector<std::string>{"save"} : std::vector<std::string>{},
                  [this](Row& row, size_t) {
                    row.SetTitle(T_("private_save_title", "Save a secret"));
                    row.SetGo();
                    row.OnPress([this] { SaveSecret(); });
                  });
    if (shown) return;
    for (Gtk::Label* note : notices_) note->set_visible(false);
    flagsTitle_->set_visible(false);
    flagsMore_->set_visible(false);
    flags_.Show({}, {});
    filesRow_.Show({}, {});
    foundNone_.Show({});
    savedNone_.Show({});
    found_.Show({}, {});
    saved_.Show({}, {});
  }

  // What is still to be done, in full: an earlier copy is never said to be gone.
  void ShowNotices() {
    const Reading& now = shown_->now;
    std::string reach;
    for (const std::string& line : ReachLines(now)) reach += (reach.empty() ? "" : "\n") + line;
    const std::array<std::pair<bool, std::string>, 8> notices = {{
        {*NoteWords(now.NoteId) != 0, NoteWords(now.NoteId)},
        {now.DeviceOnly, T_("private_local", "Only on this device")},
        {now.RewritePending,
         T_("private_copies", "Earlier copies and exports may still contain this value.")},
        {now.RescanPending, T_("private_rescan", "Checking older history on this device.")},
        {now.TeamDeliveryPending,
         T_("private_team_pending", "Team notices are pending. No notice has been sent.")},
        // the Team is said to have been told only once every notice went out
        {!now.TeamDeliveryPending && 0 < now.TeamNoticeCount,
         Format(TN_("private_team_told",
                    "{} entry of the Team’s record holds a value you redacted. Its Owners and "
                    "Admins, who can erase it, and its author were told.",
                    "{} entries of the Team’s record hold a value you redacted. Its Owners and "
                    "Admins, who can erase them, and their authors were told.",
                    static_cast<unsigned long>(now.TeamNoticeCount)),
                CountText(now.TeamNoticeCount))},
        {0 < now.TeamFlagCount,
         Format(TN_("private_team_flagged",
                    "{} entry of the Team’s record that you wrote or can erase holds a value that "
                    "somebody redacted.",
                    "{} entries of the Team’s record that you wrote or can erase hold a value "
                    "that somebody redacted.",
                    static_cast<unsigned long>(now.TeamFlagCount)),
                CountText(now.TeamFlagCount))},
        {!reach.empty(), reach},
    }};
    for (size_t i = 0; i < notices.size(); ++i) {
      notices_[i]->set_text(notices[i].second);
      notices_[i]->set_visible(notices[i].first);
    }
  }

  // A list without a row: none matches where there are some, else there is none.
  static std::string NoneWords(bool empty, int64_t all, const char* none) {
    if (!empty) return {};
    return all > 0 ? T_("private_no_matches", "Nothing matches.") : none;
  }

  // A part that couldn't be read leaves the other.
  void ShowFound() {
    const auto& rows = ValuesOf(shown_->now.Entries);
    const Reading& now = shown_->now;
    foundNone_.Show(now.ListUnavailable
                        ? T_("sidecar_state_unavailable", "Not available right now")
                        : NoneWords(rows.empty(), now.Questions + now.DecidedCount + now.KeptCount,
                                    T_("private_none", "No saved decisions.")));
    std::vector<std::string> keys;
    if (!shown_->now.ListUnavailable) {
      for (const Found& row : rows) keys.push_back(row.Key);
    }
    found_.Show(keys, [this, &rows](Row& row, size_t index) {
      const Found& found = rows[index];
      row.SetTitle(JoinFacts({FoundName(found), Text(found.Tail)}));
      row.ShowWhole();
      row.SetNote(JoinFacts({Text(found.Place), Text(found.Run), AgoText(found.FirstSeenMs)}));
      if (Asks(found)) {
        row.SetChip(T_("other_device_review", "Review"), Tone::Caution);
      } else {
        row.SetGo(found.Kept ? T_("private_kept", "Kept by you") : "");
      }
      row.SetSelected(found.Key == openKey());
      row.OnPress([this, key = found.Key] { OpenRow(key); });
    });
  }

  void ShowSaved() {
    const auto& rows = ValuesOf(shown_->now.Saved);
    savedNone_.Show(shown_->now.SavedUnavailable
                        ? T_("sidecar_state_unavailable", "Not available right now")
                        : NoneWords(rows.empty(), shown_->now.SavedCount,
                                    T_("private_saved_none", "No saved secrets.")));
    std::vector<std::string> keys;
    if (!shown_->now.SavedUnavailable) {
      for (const Found& row : rows) keys.push_back(row.Key);
    }
    saved_.Show(keys, [this, &rows](Row& row, size_t index) {
      row.SetTitle(Text(rows[index].Label));
      row.SetNote(Text(rows[index].Destination));
      row.SetGo();
      row.SetSelected(rows[index].Key == openKey());
      row.OnPress([this, key = rows[index].Key] { OpenRow(key); });
    });
  }

  // Each opening has a controller of its own, so nothing of the last one is in it.
  void SaveSecret() {
    save_ = std::make_unique<SecretSaveSheet>(
        *this, this->context().host,
        SecretSaveSheet::Acts{[this] { Act([](const Controller& c) { c.refresh(); }); },
                              [this] {
                                // after the call that closed it, whose sheet this takes away
                                this->context().host.loops().main([this, alive = alive()] {
                                  if (!alive.expired() && save_ && !save_->get_visible())
                                    save_.reset();
                                });
                              },
                              [this] { this->context().open({"connected_services"}); }});
    save_->present();
  }

  void ShowFlags() {
    const Reading& now = shown_->now;
    filesRow_.Show(PrivacyFiles::Has(now) ? std::vector<std::string>{kFiles}
                                          : std::vector<std::string>{},
                   [this, &now](Row& row, size_t) {
                     PrivacyFiles::ShowRow(row, now);
                     row.SetSelected(openKey() == kFiles);
                     row.OnPress([this] { OpenRow(kFiles); });
                   });
    const auto& flags = ValuesOf(now.TeamFlags);
    flagsTitle_->set_visible(!flags.empty());
    std::vector<std::string> keys;
    for (const Flag& flag : flags) keys.push_back(kFlag + flag.EntryId);
    flags_.Show(keys, [this, &flags, &keys](Row& row, size_t index) {
      const Flag& flag = flags[index];
      row.SetTitle(FlagName(flag));
      row.SetNote(FlagFields(flag));
      row.SetGo();
      row.SetSelected(keys[index] == openKey());
      row.OnPress([this, key = keys[index]] { OpenRow(key); });
    });
    flagsMore_->set_visible(!flags.empty() && 0 < now.TeamFlagMoreCount);
    flagsMore_->set_text(Format(TN_("private_flags_more",
                                    "{} more follows once some of these are erased.",
                                    "{} more follow once some of these are erased.",
                                    static_cast<unsigned long>(now.TeamFlagMoreCount)),
                                CountText(now.TeamFlagMoreCount)));
  }

  static std::string FlagName(const Flag& flag) {
    return Format(T_("private_flag_entry", "Entry {}"), InSentence(Text(flag.EntryId)));
  }
  static std::string FlagFields(const Flag& flag) {
    const std::string fields = FieldNames(flag.Fields);
    return fields.empty() ? fields : Format(T_("private_flag_fields", "In {}"), fields);
  }

  void OpenRow(const std::string& key) {
    open_ = key;
    ShowInner();
  }

  void ShowInner() {
    if (shown_ && open_ == kFiles &&
        (PrivacyFiles::Has(shown_->now) || shown_->now.Busy || shown_->version <= searched_))
      return ShowFiles();
    files_.Show(nullptr);
    if (shown_ && !shown_->now.Busy) {
      for (const Flag& flag : ValuesOf(shown_->now.TeamFlags)) {
        if (kFlag + flag.EntryId == open_) return ShowFlag(flag);
      }
    }
    if (shown_ && !shown_->now.Busy && !open_.empty()) {
      const auto& found = ValuesOf(shown_->now.Entries);
      for (const Found& row : found) {
        if (row.Key == open_) return ShowOne(row);
      }
      const auto& saved = ValuesOf(shown_->now.Saved);
      for (const Found& row : saved) {
        if (row.Key == open_) return ShowSecret(row);
      }
    }
    // while a decision is made the page reads again, and comes back to the same row
    if (!shown_ || !shown_->now.Busy) open_.clear();
    SetMenu({});
    ShowFoot({});
    CloseInner();
  }

  std::function<void()> Leave() {
    return [this] {
      open_.clear();
      ShowInner();
    };
  }

  // What the inner page is of: a value, the files or a flagged entry.
  void ShowPartsOf(const Gtk::Widget* part) {
    files_.set_visible(part == &files_);
    flag_.set_visible(part == &flag_);
    if (!part) return;
    for (Gtk::Label* label : {recommended_, leaves_, copiesTitle_, note_})
      label->set_visible(false);
    facts_.Show({});
    copies_.Show({}, {});
    ShowFoot({});
    SetMenu({});
  }

  void ShowFiles() {
    ShowPartsOf(&files_);
    files_.Show(&shown_->now);
    OpenInner(kFiles, T_("private_files_title", "Files of your harnesses"), Leave());
  }

  // Whole, and for who may erase it the way to the page that asks for it.
  void ShowFlag(const Flag& flag) {
    ShowPartsOf(&flag_);
    while (Gtk::Widget* child = flag_.get_first_child()) flag_.remove(*child);
    flag_.append(*MakeCode(Text(flag.EntryId)));
    if (const std::string fields = FlagFields(flag); !fields.empty())
      flag_.append(*MakeParagraph(fields));
    if (!flag.CanErase) {
      flag_.append(*MakeParagraph(T_("private_flag_others",
                                     "An Owner or Admin of the Team can erase it with ur.")));
    } else {
      auto* erase = MakeButton(
          ButtonKind::Secondary,
          {T_("record_erase_menu", "Erase…"), [this, log = flag.LogId, entry = flag.EntryId] {
             context().open(RecordEraseTeamRoute(log, entry));
           }});
      erase->set_halign(Gtk::Align::START);
      flag_.append(*erase);
    }
    OpenInner(kFlag + flag.EntryId, FlagName(flag), Leave());
  }

  // One that was found: where, who may have a copy, and the decision.
  void ShowOne(const Found& found) {
    ShowPartsOf(nullptr);
    recommended_->set_visible(found.Recommended);
    recommended_->set_text(std::string(T_("private_recommended", "Recommended")) + ": " +
                           T_("private_redact", "Redact"));
    leaves_->set_text(NoteWords(found.NoteId));
    leaves_->set_visible(!leaves_->get_text().empty());
    FactsCard::Facts facts;
    const auto add = [&facts](const char* label, const std::string& value) {
      if (!value.empty()) facts.emplace_back(label, value);
    };
    add(T_("private_ends_with", "Ends with"), Text(found.Tail));
    add(T_("private_context", "Context"), Text(found.MaskedContext));
    add(T_("private_found_in", "Found in"), Text(found.Place));
    add(T_("bot_wait_holds_run", "Run"), Text(found.Run));
    add(T_("private_found_at", "Found"), AgoText(found.FirstSeenMs));
    if (!Asks(found)) {
      add(T_("private_decision", "Decision"),
          JoinFacts(
              {found.Kept ? T_("private_kept", "Kept by you") : T_("private_redacted", "Redacted"),
               Text(found.DecidedBy), AgoText(found.DecidedMs)}));
    }
    facts_.Show(facts);

    const auto& copies = ValuesOf(found.Caveats);
    std::vector<std::string> keys;
    for (size_t i = 0; i < copies.size(); ++i) keys.push_back(std::to_string(i));
    copiesTitle_->set_visible(!keys.empty());
    copies_.Show(keys, [&copies](Row& row, size_t i) {
      row.SetTitle(
          JoinFacts({Text(copies[i].Provider), Text(copies[i].Model), Text(copies[i].Label)}));
      row.ShowWhole();
      row.SetNote(AgoText(copies[i].AtMs));
    });
    const bool rotate = std::any_of(copies.begin(), copies.end(),
                                    [](const auto& copy) { return copy.Rotate || copy.Possible; });
    note_->set_text(T_("private_sent", "A recipient may still have a copy. Rotate this secret."));
    note_->set_visible(rotate);

    // the version goes with it, so a decision is of the reading the person saw. The row's
    // own index: its place here is another one while a search narrows the list
    const auto decide = [this, version = shown_->version,
                         index = found.Index](bool keep, bool all) {
      return [this, version, index, keep, all] {
        Act([version, index, keep, all](const Controller& c) {
          c.decide(version, index, keep, all);
        });
      };
    };
    std::vector<FootButton> foot;
    if (found.CanKeep) {
      foot.push_back({ButtonKind::Secondary, {T_("private_keep", "Keep"), decide(true, false)}});
    }
    if (found.CanRedact) {
      foot.push_back({ButtonKind::Primary, {T_("private_redact", "Redact"), decide(false, false)}});
    }
    if (found.CanSearchStores) {
      foot.push_back({ButtonKind::Secondary,
                      {T_("private_files_look", "Look in your harnesses’ files"),
                       [this, version = shown_->version, index = found.Index] {
                         searched_ = version;
                         Act([version, index](const Controller& c) {
                           c.searchStores(version, index);
                         });
                         OpenRow(kFiles);
                       }}});
    }
    ShowFoot(foot);
    SetMenu(found.CanRedactAll
                ? std::vector<Action>{{T_("private_redact_all", "Redact all"), decide(false, true)}}
                : std::vector<Action>{});
    OpenInner(found.Key, FoundName(found), Leave());
  }

  // One the person saved: where it is used, and erasing it.
  void ShowSecret(const Found& secret) {
    ShowPartsOf(nullptr);
    recommended_->set_visible(false);
    leaves_->set_visible(false);
    copiesTitle_->set_visible(false);
    copies_.Show({}, {});
    facts_.Show({{T_("bridge_destination", "Destination"), Text(secret.Destination)}});
    note_->set_text(JoinFacts(
        {Format(T_("private_saved_at", "Saved {}"), InSentence(AgoText(secret.FirstSeenMs))),
         secret.LastUsedMs
             ? Format(T_("private_used_at", "Last used {}"), InSentence(AgoText(secret.LastUsedMs)))
             : std::string()}));
    note_->set_visible(true);
    SetMenu({});
    if (secret.CanErase) {
      const std::string name = Text(secret.Label) + "\n" + Text(secret.Destination);
      ShowFoot({{ButtonKind::Secondary,
                 {T_("private_erase", "Erase"),
                  [this, name, index = secret.Index, version = shown_->version] {
                    Confirm(
                        *this,
                        {T_("private_erase_check", "Erase this saved secret?"), name,
                         T_("private_erase", "Erase"), true},
                        [this, index, version] {
                          Act([index, version](const Controller& c) { c.erase(version, index); });
                        });
                  },
                  true}}});
    } else {
      ShowFoot({});
    }
    OpenInner(secret.Key, Text(secret.Label), Leave());
  }

  std::optional<Snapshot> shown_;
  std::string open_;
  MessageCard unread_;
  Gtk::Widget* reading_ = nullptr;
  std::array<Gtk::Label*, 8> notices_{};
  Gtk::Label* foundTitle_ = nullptr;
  MessageCard foundNone_;
  KeyedGroup found_;
  Gtk::Label* savedTitle_ = nullptr;
  MessageCard savedNone_;
  KeyedGroup saved_;
  KeyedGroup saveRow_;
  std::unique_ptr<SecretSaveSheet> save_;
  KeyedGroup eraseRow_;
  KeyedGroup filesRow_;
  Gtk::Label* flagsTitle_ = nullptr;
  KeyedGroup flags_;
  Gtk::Label* flagsMore_ = nullptr;
  // the reading that a search of the files was asked in: its page waits for the next one
  int64_t searched_ = 0;
  Gtk::SearchEntry* search_ = nullptr;
  ApprovalKeyPart key_{[this] { context().open(Route{account::kRecoveryCode}); }};

  Gtk::Label* recommended_ = nullptr;
  Gtk::Label* leaves_ = nullptr;
  FactsCard facts_;
  Gtk::Label* copiesTitle_ = nullptr;
  KeyedGroup copies_;
  Gtk::Label* note_ = nullptr;
  PrivacyFiles files_{*this,
                      {[this](int64_t version, int64_t index) {
                         Act([version, index](const Controller& c) {
                           c.searchStores(version, index);
                         });
                       },
                       [this](int64_t version, int64_t index, bool all) {
                         Act([version, index, all](const Controller& c) {
                           c.redactStore(version, index, all);
                         });
                       }}};
  Gtk::Box flag_{Gtk::Orientation::VERTICAL, 12};
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot snapshot;
  snapshot.version = snapshot.now.Version = 1;
  urnet::SidecarPrivacyRowList found;
  for (int i = 0; i < 4; ++i) {
    Found row;
    row.Key = "f" + std::to_string(i);
    row.Index = i;
    row.KindClass = i == 1 ? "rule" : "vendor";
    row.Kind = "GitHub token";
    row.Tail = "x7Qa";
    row.MaskedContext = "export GITHUB_TOKEN=••••";
    row.Place = "Terminal";
    row.Run = "fix-login";
    row.FirstSeenMs = 1'766'000'000'000;
    row.CanKeep = row.CanRedact = i < 2;
    row.CanRedactAll = i == 0;
    row.Recommended = i == 0;
    row.Kept = i == 2;
    row.DecidedBy = "sam-phone";
    row.DecidedMs = 1'766'000'100'000;
    if (i == 0) {
      urnet::SidecarPrivacyCaveat sent;
      sent.Provider = "SayGM";
      sent.Model = "no TEE";
      sent.AtMs = 1'766'000'000'000;
      sent.Rotate = true;
      row.Caveats = urnet::SidecarPrivacyCaveatList{sent};
    }
    found.push_back(row);
  }
  snapshot.now.Entries = std::move(found);
  Found saved;
  saved.Key = "s0";
  saved.Label = "Registry password";
  saved.Destination = "registry.example.com";
  saved.FirstSeenMs = 1'766'000'000'000;
  saved.CanErase = true;
  snapshot.now.Saved = urnet::SidecarPrivacyRowList{saved};
  snapshot.now.RewritePending = true;
  return snapshot;
}

// A value that is redacted here, and still stands in the files of a harness.
Snapshot SampleFiles() {
  Snapshot snapshot = Sample();
  Reading& now = snapshot.now;
  now.Entries->at(3).StoresShown = now.Entries->at(3).CanSearchStores = true;
  now.StoresNoteId = urnet::SidecarPrivacyStoresNoteMore;
  now.StoresSearchId = urnet::SidecarPrivacyStoresSearchGoOn;
  now.StoresUnsearched = urnet::StringList{"Example Agent"};
  now.StoresBackups = true;
  now.StoresOfferedCount = 2;
  urnet::SidecarPrivacyStoreTool tool;
  tool.Name = "Claude Code";
  tool.AllCount = 2;
  tool.AllNoteIds = urnet::StringList{urnet::SidecarPrivacyStoreNoteSealed};
  urnet::SidecarPrivacyStoreList stores;
  const auto add = [&stores](const char* kind, const char* path, const char* status) {
    urnet::SidecarPrivacyStore store;
    store.Index = static_cast<int64_t>(stores.size());
    store.Harness = "Claude Code";
    store.Kind = kind;
    store.Path = path;
    store.Count = 3;
    store.StatusId = status;
    store.CanRedact = store.StatusId == urnet::SidecarPrivacyStoreFound;
    stores.push_back(store);
  };
  add("transcript", "/home/sam/.claude/projects/app/one.jsonl", urnet::SidecarPrivacyStoreFound);
  add("history", "/home/sam/.claude/history.jsonl", urnet::SidecarPrivacyStoreFound);
  add("debug", "/home/sam/.claude/debug/one.txt", urnet::SidecarPrivacyStoreInUse);
  stores[0].NoteIds = urnet::StringList{urnet::SidecarPrivacyStoreNoteSealed};
  tool.Stores = std::move(stores);
  now.StoreTools = urnet::SidecarPrivacyStoreToolList{tool};
  Flag flag;
  flag.EntryId = "0192f0c4-0000-7000-8000-000000000001";
  flag.Fields = urnet::StringList{"text", "title"};
  flag.CanErase = true;
  flag.LogId = "0192f0c4-0000-7000-8000-0000000000aa";
  now.TeamFlags = urnet::SidecarPrivacyTeamFlagList{flag};
  now.TeamFlagCount = 1;
  return snapshot;
}
#endif

}  // namespace

void AddPrivacy(Areas& areas) {
  areas.AddScreen("privacy", MakesScreen<PrivacyScreen>());
#ifdef UR_DEVELOPER_SHELL
  const auto add = [&areas](const std::string& name, Snapshot sample, const std::string& open) {
    areas.AddPreview(name,
                     {Section::Account,
                      {},
                      [sample = std::move(sample), open](const ScreenContext& context) -> Screen* {
                        auto* screen = Gtk::make_managed<PrivacyScreen>(context);
                        screen->ShowSample(sample);
                        if (!open.empty()) screen->OpenSample(open);
                        return screen;
                      }});
  };
  add("privacy", Sample(), "");
  add("privacy-found", Sample(), "f0");
  add("privacy-saved", Sample(), "s0");
  add("privacy-files-row", SampleFiles(), "");
  add("privacy-files", SampleFiles(), kFiles);
  add("privacy-flag", SampleFiles(), kFlag + SampleFiles().now.TeamFlags->front().EntryId);
  Snapshot searched = Sample();
  searched.now.Split = true;
  searched.now.DecidedCount = 140;
  searched.now.Entries = urnet::SidecarPrivacyRowList{};
  add("privacy-search", searched, "");
  Snapshot none;
  none.version = none.now.Version = 1;
  none.now.SavedUnavailable = true;
  add("privacy-none", none, "");
  const auto addKey = [&areas](const std::string& name, const ApprovalKeyPart::Snapshot& key) {
    areas.AddPreview(name, {Section::Account, {}, [key](const ScreenContext& context) -> Screen* {
                              auto* screen = Gtk::make_managed<PrivacyScreen>(context);
                              screen->ShowSample(Sample());
                              screen->ShowKey(key);
                              return screen;
                            }});
  };
  const auto addSave = [&areas](const std::string& name, const SecretSaveSheet::Snapshot& save) {
    areas.AddPreview(name, {Section::Account, {}, [save](const ScreenContext& context) -> Screen* {
                              auto* screen = Gtk::make_managed<PrivacyScreen>(context);
                              screen->ShowSample(Sample());
                              screen->signal_map().connect([screen, save] {
                                Glib::signal_idle().connect_once(
                                    [screen, save] { screen->ShowSave(save); });
                              });
                              return screen;
                            }});
  };
  SecretSaveSheet::Snapshot save;
  save.version = 1;
  save.read = SampleRead<urnet::SidecarReadState>("empty");
  addSave("privacy-save-none", save);
  save.read = SampleRead<urnet::SidecarReadState>("content");
  auto& places = save.places.emplace();
  places.emplace_back().key = "p0";
  places.back().label = "Registry";
  places.back().address = "https://registry.example.com";
  places.back().chosen = true;
  places.emplace_back().key = "p1";
  places.back().label = "Printer";
  places.back().address = "http://printer.example.com";
  places.back().address_flag = urnet::SidecarHumanInputAddressPlainHttp;
  save.name = "Registry password";
  save.name_character_count = 80;
  save.name_error_id = urnet::SidecarSecretSaveNameTaken;
  addSave("privacy-save", save);
  save.name_error_id.clear();
  save.error_id = urnet::SidecarSecretSaveErrorUnsure;
  addSave("privacy-save-unsure", save);
  ApprovalKeyPart::Snapshot key;
  key.version = 1;
  key.state_id = urnet::SidecarPresenceKeyNone;
  key.can_add = true;
  addKey("privacy-key-none", key);
  key.can_add = false;
  key.changing_id = urnet::SidecarPresenceActAddKey;
  addKey("privacy-key-adding", key);
  key.changing_id.clear();
  key.can_add = true;
  key.outcome_id = urnet::SidecarPresenceKeyOutcomeNotConfirmed;
  key.outcome_presence_id = urnet::SidecarPresenceKeyUnsupported;
  addKey("privacy-key-no-security-key", key);
  key.outcome_id.clear();
  key.state_id = urnet::SidecarPresenceKeyOk;
  key.can_add = false;
  key.can_remove = true;
  key.expires_at_millis = 1'797'000'000'000;
  urnet::SidecarPresenceKeyRow phone;
  phone.key = "a1";
  phone.device_name = "sam-phone";
  phone.expires_at_millis = 1'790'000'000'000;
  key.others = urnet::SidecarPresenceKeyRowList{phone};
  addKey("privacy-key", key);
#endif
}

}  // namespace urnw::sidecar::settings
