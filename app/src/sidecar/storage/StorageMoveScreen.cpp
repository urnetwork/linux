// ST7 to ST16: what moves and where to, a clash at a time, how it goes, and what
// came of it. Every step is this one page; the controller says which it is at.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/storage/Storage.hpp"
#include "sidecar/storage/StorageWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {
namespace {

using Controller = urnet::SidecarStorageMoveViewController;
using Snapshot = urnet::SidecarStorageMoveSnapshot;
using Move = urnet::SidecarStorageMove;
using Clash = urnet::SidecarStorageMoveClash;
using Place = urnet::SidecarStorageMovePlace;
using Repo = urnet::SidecarStorageMoveRepoRow;

std::string PlaceName(const std::optional<Place>& place) {
  if (!place) return {};
  if (!place->name.empty()) return SanitizeExternalDisplayText(place->name);
  if (place->store_id == urnet::SidecarStorageStoreHosted)
    return T_("storage_hosted", "Hosted storage");
  if (place->store_id == urnet::SidecarStorageStoreIsland)
    return T_("manage_devices_this_device", "This device");
  if (place->store_id == urnet::SidecarStorageStoreExport)
    return T_("storage_move_from_export", "An export");
  return T_("storage_indexer", "Store indexer");
}

// The device the app runs on, which has no name here.
bool IsHere(const std::optional<Place>& place) {
  return place && place->name.empty() && place->store_id == urnet::SidecarStorageStoreIsland;
}

std::string PlaceInSentence(const std::optional<Place>& place) {
  return InSentence(PlaceName(place));
}

// What a repo is, where the person has a word for it.
std::string RepoKind(const std::string& kind) {
  if (kind == "general") return T_("storage_kind_files", "Files");
  if (kind == "record" || kind == "team_record" || kind == "vault")
    return T_("storage_kind_record", "History");
  if (kind == "config") return T_("settings", "Settings");
  if (kind == "directory") return T_("storage_kind_directory", "Team directory");
  if (kind == "mailcfg") return T_("bot_agent_addresses", "Addresses");
  if (kind == "mailbox") return T_("storage_kind_mail", "Mail");
  if (kind == "secret") return T_("storage_kind_secret", "Saved secret");
  if (kind == "agents" || kind == "agent") return T_("bot_agents_title", "Agents");
  if (kind == "listeners") return T_("storage_kind_listeners", "Services");
  return {};
}

std::string RepoState(const std::string& state) {
  if (state == urnet::SidecarStorageMoveRepoMoving) return T_("storage_repo_moving", "Moving");
  if (state == urnet::SidecarStorageMoveRepoFreeing) return T_("storage_repo_checked", "Checked");
  if (state == urnet::SidecarStorageMoveRepoMoved) return T_("storage_repo_moved", "Moved");
  if (state == urnet::SidecarStorageMoveRepoSkipped) return T_("storage_repo_stays", "Stays there");
  if (state == urnet::SidecarStorageMoveRepoClash) return T_("other_device_review", "Review");
  if (state == urnet::SidecarStorageMoveRepoReview) return T_("bot_work_waiting", "Waiting");
  if (state == urnet::SidecarStorageMoveRepoElsewhere)
    return T_("storage_repo_elsewhere", "From another device");
  return {};
}

std::string ChoiceTitle(const std::string& choice) {
  if (choice == urnet::SidecarMigrationKeepBoth) return T_("storage_clash_keep_both", "Keep both");
  if (choice == urnet::SidecarMigrationMerge) return T_("agent_prefs_merge", "Merge");
  if (choice == urnet::SidecarMigrationSkip) return T_("skip", "Skip");
  if (choice == urnet::SidecarMigrationRetry) return T_("try_again", "Try again");
  return choice;
}

std::string ChoiceMeans(const std::string& choice, const Clash& clash, const Move& move) {
  if (choice == urnet::SidecarMigrationKeepBoth) {
    return Format(T_("storage_clash_keep_both_as", "It comes over as {}"),
                  InSentence(clash.keep_both_name));
  }
  if (choice == urnet::SidecarMigrationMerge) {
    if (clash.kind_id == "general")
      return T_("storage_merge_files",
                "Everything from both. Where both changed the same thing, both versions are kept.");
    if (clash.kind_id == "mailbox")
      return T_("storage_merge_mail", "Every message and saved login from both, once.");
    if (clash.kind_id == "listeners") return T_("storage_merge_lists", "Both lists, together.");
    if (clash.kind_id == "config")
      return T_(
          "storage_merge_settings",
          "Device names, tags and access rules are reviewed first. Only what’s approved is added.");
    if (clash.kind_id == "mailcfg")
      return T_("storage_merge_addresses",
                "Addresses from both. One that’s on both keeps the destination’s settings.");
    return T_("storage_merge_entries", "Every entry from both, in time order.");
  }
  if (choice == urnet::SidecarMigrationSkip) {
    if (IsHere(move.from))
      return T_("storage_clash_skip_means_here",
                "It stays only on this device until you move or delete it here");
    return Format(
        T_("storage_clash_skip_means", "It stays only on {} until you move or delete it there"),
        PlaceInSentence(move.from));
  }
  return {};
}

// "nas to this device": the device the app runs on has words of its own in a sentence.
std::string MoveName(const urnet::SidecarStorageMoveRow& move) {
  if (!move.to) return PlaceName(move.from);
  if (IsHere(move.from)) {
    return Format(T_("storage_move_from_here", "This device to {}"), PlaceInSentence(move.to));
  }
  if (IsHere(move.to)) {
    return Format(T_("storage_move_to_here", "{} to this device"), PlaceInSentence(move.from));
  }
  return Format(T_("storage_move_from_to", "{0} to {1}"), PlaceInSentence(move.from),
                PlaceInSentence(move.to));
}

std::string MovedWords(const Move& move) {
  const std::string size = SizeInSentence(move.moved_byte_count);
  if (IsHere(move.to)) return Format(T_("storage_move_done_here", "Moved {} to this device"), size);
  return Format(
      T_("storage_move_done", "Moved {0} to {1}"), size,
      move.to ? PlaceInSentence(move.to) : InSentence(T_("storage_hosted", "Hosted storage")));
}

std::string ClashReason(const std::string& reason) {
  if (reason == "singleton")
    return T_("storage_clash_singleton", "Your network keeps only one of these");
  if (reason == "name") return T_("storage_clash_name", "The name is taken where it goes");
  if (reason == "no_admin") return T_("storage_clash_no_admin", "This device may not move it");
  if (reason == "mismatch") return T_("storage_clash_mismatch", "What arrived isn’t what was sent");
  if (reason == "no_room")
    return T_("storage_move_no_room", "There isn’t enough room where it goes");
  return T_("storage_clash_changed", "It changed in both places");
}

// "about 12 min left", in whole minutes and past ninety of them in hours. "" while
// it isn't known.
std::string TimeLeft(const Move& move) {
  if (move.remaining_millis <= 0) return {};
  const int64_t minutes = (move.remaining_millis + 59'999) / 60'000;
  if (minutes <= 90)
    return Format(TN_("bot_work_minutes_left", "about {} min left", "about {} min left", minutes),
                  minutes);
  const int64_t hours = (minutes + 30) / 60;
  return Format(TN_("bot_work_hours_left", "about {} h left", "about {} h left", hours), hours);
}

// What the person is to know at this step, each in its own words.
std::vector<std::string> NotesOf(const Move& move) {
  std::vector<std::string> notes;
  if (move.step_id == urnet::SidecarStorageMoveStepNew) {
    if (move.can_start)
      notes.push_back(T_("storage_move_listed_first",
                         "What moves is listed first. If something needs a look, you’re asked "
                         "before anything moves."));
  } else if (move.step_id == urnet::SidecarStorageMoveStepReview) {
    notes.push_back(T_("storage_move_kept_until",
                       "Everything stays where it is until it’s checked where it goes."));
  } else if (move.step_id == urnet::SidecarStorageMoveStepSettings) {
    notes.push_back(T_("storage_move_settings",
                       "The network’s settings wait for someone who may change them. The rest "
                       "moves without them."));
  }
  if (move.no_room)
    notes.push_back(T_("storage_move_no_room", "There isn’t enough room where it goes"));
  if (!move.done_by_name.empty()) {
    notes.push_back(
        Format(move.waits ? T_("storage_export_waits", "Waiting for {}")
                          : T_("storage_move_done_by", "{} does the moving. You can close this."),
               InSentence(move.done_by_name)));
  } else if (move.not_here) {
    notes.push_back(T_("storage_move_not_here", "This move can’t be run from this device"));
  } else if (move.can_pause) {
    notes.push_back(T_("storage_export_open_app",
                       "It runs while the app is open, and goes on when you open it again."));
  }
  if (move.grace_ends_at_millis) {
    notes.push_back(Format(T_("storage_ends_on", "This storage ends on {} unless you move it."),
                           InSentence(DayText(move.grace_ends_at_millis))));
  }
  if (move.readmit_count)
    notes.push_back(
        T_("storage_move_readmit",
           "Agents and servers that only the old storage let in need to be admitted again."));
  return notes;
}

class StorageMoveScreen : public ListScreen<Controller, Snapshot, Repo> {
 public:
  explicit StorageMoveScreen(const ScreenContext& context)
      : ListScreen(context, T_("storage_move_title", "Move storage")) {
    head().AddCard(notice_);
    head().AddBlock(read());
    movesTitle_ = head().AddTitle(T_("storage_move_which", "Which move"));
    head().AddCard(moves_);
    head().AddCard(facts_);
    progress_.set_margin_top(8);
    progress_.set_margin_bottom(4);
    progressCard_.AddBlock(progress_);
    head().AddCard(progressCard_);
    head().AddCard(stopped_);
    placesTitle_ = head().AddTitle(T_("storage_move_where", "Where to"));
    head().AddCard(places_);
    head().AddCard(choices_);
    head().AddBlock(notes_);
    list().MakeCards([](Row& row, const Repo& repo) {
      const std::string kind = RepoKind(repo.kind_id);
      row.SetTitle(repo.name.empty() ? (kind.empty() ? T_("storage_kind_files", "Files") : kind)
                                     : SanitizeExternalDisplayText(repo.name));
      row.SetNote(JoinFacts({kind, Size(repo.byte_count), SanitizeExternalDisplayText(repo.text)}));
      row.SetValue(RepoState(repo.state_id));
    });
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openStorageMoveViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    ShowRows(snapshot, {T_("storage_move_none", "Nothing to move"),
                        T_("storage_unread", "Your storage couldn't be read.")});
    shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
    // the rows are the list's
    if (shown_) shown_->rows.reset();
    notice_.Show(snapshot ? NoticeText(snapshot->notice_id, snapshot->notice_text) : "",
                 Action{T_("dismiss", "Dismiss"),
                        [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
    ShowMove();
  }

 private:
  const Move* move() const { return shown_ && shown_->move ? &*shown_->move : nullptr; }
  // None where the move can't be run from here or waits: its answer would be refused.
  const Clash* clash() const {
    const Move* move = this->move();
    if (!move || move->not_here || move->waits) return nullptr;
    return shown_->clash ? &*shown_->clash : nullptr;
  }

  void ShowMove() {
    const Move* move = this->move();
    const Clash* clash = this->clash();
    // neither choice outlives what it was made of
    const std::string of =
        move ? move->key + "/" + (move->to ? move->to->key : std::string()) : std::string();
    if (of != placeOf_) {
      placeOf_ = of;
      const auto& places = move ? ValuesOf(move->places) : std::vector<Place>{};
      placeKey_ = move && move->to     ? move->to->key
                  : places.size() == 1 ? places.front().key
                                       : std::string();
    }
    const int64_t clashVersion = clash ? clash->version : 0;
    if (clashVersion != choiceOf_) {
      choiceOf_ = clashVersion;
      choice_.clear();
    }
    ShowMoves();
    ShowState();
    ShowPlaces();
    ShowChoices();
    const std::vector<std::string> notes = move ? NotesOf(*move) : std::vector<std::string>{};
    if (notes != notesShown_) {
      notesShown_ = notes;
      while (auto* child = notes_.get_first_child()) notes_.remove(*child);
      for (const std::string& note : notes) notes_.append(*MakeNote(note));
    }
    notes_.set_visible(!notes.empty());
    ShowAct();
  }

  void ShowMoves() {
    std::vector<std::string> keys;
    const auto& moves =
        shown_ ? ValuesOf(shown_->moves) : std::vector<urnet::SidecarStorageMoveRow>{};
    if (moves.size() > 1) {
      for (const auto& each : moves) keys.push_back(each.key);
    }
    movesTitle_->set_visible(!keys.empty());
    moves_.Show(keys, [this, &moves](Row& row, size_t index) {
      const auto& each = moves[index];
      row.SetTitle(MoveName(each));
      row.ShowWhole();
      row.SetNote(Size(each.byte_count));
      row.SetChoice(move() && each.key == move()->key);
      row.OnPress([this, key = each.key] { Act([key](const Controller& c) { c.choose(key); }); });
    });
  }

  void ShowState() {
    FactsCard::Facts facts;
    bool progress = false;
    std::string stopped;
    const Move* move = this->move();
    if (const Clash* clash = this->clash(); clash && move) {
      const std::string kind = RepoKind(clash->kind_id);
      facts = {{T_("storage_clash_choice", "Choice"),
                Format(T_("program_status_progress_count", "{0} of {1}"),
                       std::to_string(clash->number), std::to_string(clash->count))},
               {kind.empty() ? T_("storage_kind_files", "Files") : kind,
                SanitizeExternalDisplayText(clash->repo_name)},
               {PlaceName(move->from), Size(clash->byte_count)},
               {T_("approval_field_reason", "Reason"), ClashReason(clash->reason_id)}};
    } else if (move) {
      const std::string moved = JoinFacts(
          {Format(T_("program_status_progress_count", "{0} of {1}"),
                  SizeInSentence(move->moved_byte_count), SizeInSentence(move->byte_count)),
           TimeLeft(*move)});
      const ProgressBar bar = ProgressOfCount(move->moved_byte_count, 0, move->byte_count);
      progress = true;
      if (move->step_id == urnet::SidecarStorageMoveStepMoving) {
        progress_.Show(bar, moved, Doing(*move));
      } else if (move->step_id == urnet::SidecarStorageMoveStepPaused) {
        progress_.Show(bar, JoinFacts({T_("burner_paused", "Paused"), moved}));
      } else if (move->step_id == urnet::SidecarStorageMoveStepFailed) {
        progress_.Show(bar, moved);
        stopped = move->error_text.empty()
                      ? T_("storage_move_stopped", "The move stopped. Nothing is lost.")
                      : move->error_text;
      } else if (move->step_id == urnet::SidecarStorageMoveStepDone) {
        progress_.Show(ProgressOfCount(1, 0, 1), MovedWords(*move));
      } else {
        progress = false;
        facts = PlanFacts(*move);
      }
    }
    facts_.Show(facts);
    progressCard_.set_visible(progress);
    stopped_.Show(stopped);
  }

  static std::string Doing(const Move& move) {
    if (move.waits)
      return Format(T_("storage_export_waits", "Waiting for {}"), InSentence(move.done_by_name));
    if (move.now_repo_name.empty()) return {};
    if (move.now_repo_state == urnet::SidecarStorageMoveRepoFreeing) {
      if (IsHere(move.from))
        return Format(T_("storage_move_freeing_here", "Freeing {} on this device"),
                      InSentence(move.now_repo_name));
      return Format(T_("storage_move_freeing", "Freeing {0} on {1}"),
                    InSentence(move.now_repo_name), PlaceInSentence(move.from));
    }
    return Format(T_("storage_move_now", "Moving {}"), InSentence(move.now_repo_name));
  }

  static FactsCard::Facts PlanFacts(const Move& move) {
    FactsCard::Facts facts = {{T_("bot_sessions_switch_from", "From"), PlaceName(move.from)}};
    if (move.to) facts.push_back({T_("bot_sessions_switch_to", "To"), PlaceName(move.to)});
    facts.push_back(
        {T_("storage_move_size", "Size"), JoinFacts({Size(move.byte_count), TimeLeft(move)})});
    if (move.room_byte_count >= 0)
      facts.push_back({T_("storage_move_room", "Room there"), Size(move.room_byte_count)});
    return facts;
  }

  bool Idle() const { return shown_ && shown_->act_id.empty(); }

  void ShowPlaces() {
    std::vector<std::string> keys;
    const Move* move = this->move();
    const auto& places = move ? ValuesOf(move->places) : std::vector<Place>{};
    if (!clash() && move && move->can_start && places.size() > 1) {
      for (const Place& place : places) keys.push_back(place.key);
    }
    placesTitle_->set_visible(!keys.empty());
    places_.Show(keys, [this, &places](Row& row, size_t index) {
      row.SetTitle(PlaceName(places[index]));
      row.ShowWhole();
      row.SetChoice(places[index].key == placeKey_);
      row.set_sensitive(Idle());
      row.OnPress([this, key = places[index].key] {
        placeKey_ = key;
        ShowMove();
      });
    });
  }

  void ShowChoices() {
    const Clash* clash = this->clash();
    const Move* move = this->move();
    const std::vector<std::string> keys =
        clash && move ? ValuesOf(clash->choice_ids) : std::vector<std::string>{};
    choices_.Show(keys, [&](Row& row, size_t index) {
      row.SetTitle(ChoiceTitle(keys[index]));
      row.ShowWhole();
      row.SetNote(ChoiceMeans(keys[index], *clash, *move));
      row.SetChoice(keys[index] == choice_);
      row.set_sensitive(Idle());
      row.OnPress([this, id = keys[index]] {
        choice_ = id;
        ShowMove();
      });
    });
  }

  // The one act of the step it is at.
  void ShowAct() {
    const Move* move = this->move();
    const bool waiting = !Idle();
    if (!move) {
      ShowFoot({});
    } else if (const Clash* clash = this->clash()) {
      ShowFoot({{ButtonKind::Primary,
                 {T_("continue_txt", "Continue"),
                  [this, version = clash->version] {
                    Act([version, id = choice_](const Controller& c) { c.answer(version, id); });
                  },
                  false, !choice_.empty()},
                 waiting}});
    } else if (move->can_start) {
      // a yes names what was shown, so one to an older plan does nothing
      ShowFoot(
          {{ButtonKind::Primary,
            {T_("migration_bar_move", "Move"),
             [this, version = move->plan_version] {
               Act([version, key = placeKey_](const Controller& c) { c.startMove(version, key); });
             },
             false, move->to || !placeKey_.empty()},
            waiting}});
    } else if (move->can_resume) {
      ShowFoot({{ButtonKind::Primary,
                 {T_("templates_resume", "Resume"),
                  [this, key = move->key] { Act([key](const Controller& c) { c.resume(key); }); }},
                 waiting}});
    } else if (move->can_pause) {
      ShowFoot({{ButtonKind::Secondary,
                 {T_("storage_move_pause", "Pause"),
                  [this, key = move->key] { Act([key](const Controller& c) { c.pause(key); }); }},
                 waiting}});
    } else {
      ShowFoot({});
    }
  }

  std::optional<Snapshot> shown_;
  std::string placeOf_;
  std::string placeKey_;
  int64_t choiceOf_ = 0;
  std::string choice_;

  MessageCard notice_;
  Gtk::Label* movesTitle_ = nullptr;
  KeyedGroup moves_;
  FactsCard facts_;
  Group progressCard_;
  Progress progress_;
  MessageCard stopped_;
  Gtk::Label* placesTitle_ = nullptr;
  KeyedGroup places_;
  KeyedGroup choices_;
  Gtk::Box notes_{Gtk::Orientation::VERTICAL, kGapTight};
  std::vector<std::string> notesShown_;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(const std::string& step, int repos) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.move = Move{};
  Move& move = *snapshot.move;
  move.key = "m";
  move.step_id = step;
  move.from = Place{"a", urnet::SidecarStorageStoreIsland, ""};
  move.to = Place{"b", urnet::SidecarStorageStoreNetwork, "nas"};
  move.byte_count = 12'400'000'000;
  move.moved_byte_count = 4'100'000'000;
  move.room_byte_count = 201'000'000'000;
  move.remaining_millis = 12 * 60'000;
  urnet::SidecarStorageMoveRepoRowList rows;
  const char* names[] = {"api", "docs", "", "site", "limiter-fix"};
  const char* kinds[] = {"general", "general", "mailbox", "record", "config"};
  const char* states[] = {"moved", "freeing", "moving", "waiting", "clash"};
  for (int i = 0; i < repos; ++i) {
    Repo repo;
    repo.key = std::to_string(i);
    repo.name = names[i % 5];
    if (i >= 5 && !repo.name.empty()) repo.name += "-" + std::to_string(i);
    repo.kind_id = kinds[i % 5];
    repo.state_id = states[i % 5];
    repo.byte_count = 40'000'000 * (i + 1);
    rows.push_back(repo);
  }
  SampleRows(snapshot.list, snapshot.rows, std::move(rows));
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<StorageMoveScreen>(sample)});
  };
  Snapshot start = Sample(urnet::SidecarStorageMoveStepNew, 5);
  start.move->to.reset();
  start.move->can_start = true;
  start.move->places =
      urnet::SidecarStorageMovePlaceList{Place{"b", urnet::SidecarStorageStoreNetwork, "nas"},
                                         Place{"c", urnet::SidecarStorageStoreHosted, ""}};
  add("storage-move", start);
  Snapshot moving = Sample(urnet::SidecarStorageMoveStepMoving, 400);
  moving.move->can_pause = true;
  moving.move->now_repo_name = "limiter-fix";
  add("storage-moving", moving);
  Snapshot clash = Sample(urnet::SidecarStorageMoveStepClash, 5);
  clash.clash = Clash{};
  clash.clash->version = 3;
  clash.clash->number = 1;
  clash.clash->count = 2;
  clash.clash->repo_name = "api";
  clash.clash->kind_id = "general";
  clash.clash->reason_id = "name";
  clash.clash->byte_count = 400'000'000;
  clash.clash->keep_both_name = "api-2";
  clash.clash->choice_ids = urnet::StringList{
      urnet::SidecarMigrationKeepBoth, urnet::SidecarMigrationMerge, urnet::SidecarMigrationSkip};
  add("storage-clash", clash);
  Snapshot failed = Sample(urnet::SidecarStorageMoveStepFailed, 5);
  failed.move->can_resume = true;
  add("storage-move-failed", failed);
  add("storage-move-done", Sample(urnet::SidecarStorageMoveStepDone, 5));
  Snapshot none;
  none.read = SampleRead<urnet::SidecarReadState>("empty");
  add("storage-move-none", none);
}
#endif

}  // namespace

void AddStorageMove(Areas& areas) {
  areas.AddScreen("ST7", MakesScreen<StorageMoveScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::storage
