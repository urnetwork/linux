// ST7 to ST16: what moves and where to, a clash at a time, how it goes, and what
// came of it. Every step is this one page; the controller says which it is at.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <memory>
#include <utility>

#include "I18n.hpp"
#include "sidecar/InSight.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/StayAwake.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/storage/Storage.hpp"
#include "sidecar/storage/StorageMoveRules.hpp"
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

// The words of an id with a value in place, "" for none.
template <typename Value>
std::string Say(const Words& words, const Value& value) {
  return words.key ? Format(T_(words.key, words.english), value) : std::string();
}

std::string TheirDevice(const std::string& name) {
  return InSentence(SanitizeExternalDisplayText(name));
}

// Whether the device that does the moving is away. One that hasn't answered for a day is.
bool IsAway(const Move& move) {
  return move.waits || move.waits_for_id == urnet::SidecarStorageMoveWaitsForDevice ||
         move.step_id == urnet::SidecarStorageMoveStepLost;
}

// What a move that runs here or elsewhere waits for, "" for nothing.
std::string WaitText(const Move& move) {
  if (IsAway(move)) return {};  // the device's own line says it
  const Words words = MoveWaitWords(move.waits_for_id, !move.not_here);
  if (move.waits_for_id == urnet::SidecarStorageMoveWaitsForCredit)
    return Say(words, InSentence(MoneyText(move.need_nano_usd, Money::Balance)));
  return Say(words,
             SizeInSentence(std::max<int64_t>(0, move.byte_count - move.moved_byte_count)));
}

// The offer in its own lines, one under the other: what comes when, and what it costs.
std::vector<std::string> OfferLines(const Move& move) {
  std::vector<std::string> lines = {
      T_("storage_move_offer_settings",
         "Your settings and your list of devices move now. It takes about a minute.")};
  lines.push_back(
      0 < move.remaining_millis
          ? Format(T_("storage_move_offer_files_time",
                      "Your mail, sessions and files follow after you’ve paid. It takes about {}, "
                      "and you can use everything meanwhile."),
                   InSentence(bot::WaitText(std::max<int64_t>(60'000, move.remaining_millis))))
          : T_("storage_move_offer_files",
               "Your mail, sessions and files follow after you’ve paid. You can use everything "
               "meanwhile."));
  lines.push_back(move.keep_open
                      ? T_("storage_move_offer_keep_open",
                           "Keep URnetwork open on this device until it’s done. If it closes, it "
                           "goes on when you open it again.")
                      : T_("storage_move_offer_keep_on",
                           "Keep this device on and online until it’s done."));
  if (0 < move.month_nano_usd)
    lines.push_back(Format(T_("storage_move_offer_cost",
                              "Storage with URnetwork is paid from your credit: about {0} a month "
                              "for {1}."),
                           InSentence(MoneyText(move.month_nano_usd, Money::Balance)),
                           SizeInSentence(move.byte_count)));
  lines.push_back(T_("storage_move_offer_no_way_back",
                     "The apps can’t move it back to your own devices yet."));
  return lines;
}

// Where the storage is that has to move.
std::string OfferText(const Move& move) {
  if (move.blocked_id == urnet::SidecarStorageMoveBlockedDevice)
    return Format(T_("storage_move_offer_there",
                     "A Team keeps its settings, mail, sessions and files with URnetwork, "
                     "encrypted so that only your devices can read them. Yours are on {} now."),
                  TheirDevice(move.blocked_name));
  return Format(T_("storage_move_offer_here",
                   "A Team keeps its settings, mail, sessions and files with URnetwork, encrypted "
                   "so that only your devices can read them. Yours are on this device now ({})."),
                SizeInSentence(move.byte_count));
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
  const std::string& step = move.step_id;
  if (HasMover(step) && !move.done_by_name.empty()) {
    notes.push_back(
        Say(MoveDeviceWords(move.done_by_phone, IsAway(move)), TheirDevice(move.done_by_name)));
    if (0 < move.heard_at_millis)
      notes.push_back(Format(T_("storage_move_heard", "Last heard from it: {}"),
                             InSentence(AgoText(move.heard_at_millis))));
  } else if (move.not_here && (HasMover(step) || step == urnet::SidecarStorageMoveStepFailed)) {
    notes.push_back(T_("storage_move_not_here", "This move can’t be run from this device"));
  } else if (move.keep_open && IsMoveUnderWay(step)) {
    notes.push_back(T_("storage_export_open_app",
                       "It runs while the app is open, and goes on when you open it again."));
  }
  if (move.step_id == urnet::SidecarStorageMoveStepLost && !move.blocked_id.empty())
    notes.push_back(Say(MoveBlockedWords(move.blocked_id), TheirDevice(move.blocked_name)));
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

// Before the move goes on without the device that held the storage: that one is taken out of
// the network, and what only it had is gone.
class LostSheet : public LiveSheet {
 public:
  LostSheet(Gtk::Widget& over, const Move& move, std::function<void()> goOn)
      : LiveSheet(over,
                  Format(T_("storage_move_lost_title", "Continue without {}?"),
                         TheirDevice(move.done_by_name)),
                  {}),
        goOn_(std::move(goOn)) {
    const std::string device = TheirDevice(move.done_by_name);
    const std::string heard = InSentence(account::DayAndTime(move.heard_at_millis));
    Tell(Format(T_("storage_move_lost_body",
                   "The move stopped halfway, and {0} hasn’t answered since {1}. Only continue if "
                   "it’s lost or won’t be used again. It will be removed from your network."),
                device, heard));
    Tell(Format(T_("storage_move_lost_gone",
                   "What was only on {} is gone: mail, sessions and files that no other device of "
                   "yours has."),
                device))
        .add_css_class("danger");
    if (move.lost_changes)
      Tell(Format(T_("storage_move_lost_changes",
                     "Changes made after {} could be missing too: people or devices you added or "
                     "removed, and settings. Your other devices bring back what they have seen, so "
                     "keep them on until this is done. Afterwards, check your list of devices and "
                     "people."),
                  heard));
    foot_.set_homogeneous(true);
    auto* wait = MakeButton(ButtonKind::Secondary, {T_("storage_move_lost_wait", "Keep waiting"),
                                                    [this] { Finish(); }});
    auto* goes = MakeButton(ButtonKind::Primary, {T_("storage_move_lost_go_on",
                                                     "Continue without it"),
                                                  [this] {
                                                    if (!isRead()) return;
                                                    Finish();
                                                    goOn_();
                                                  },
                                                  true});
    for (Gtk::Button* button : {wait, goes}) {
      WrapButton(*button);
      foot_.append(*button);
    }
    SetFoot(foot_);
    SetAccept(*goes, told_, true);
    set_focus(*wait);
  }

 private:
  Gtk::Label& Tell(const std::string& text) {
    told_ += text + "\n";
    auto* label = MakeParagraph(text);
    column().append(*label);
    return *label;
  }

  const std::function<void()> goOn_;
  std::string told_;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
};

class StorageMoveScreen : public ListScreen<Controller, Snapshot, Repo> {
 public:
  explicit StorageMoveScreen(const ScreenContext& context)
      : ListScreen(context, T_("storage_move_title", "Move storage")) {
    MakeOffer();
    head().AddCard(notice_);
    head().AddBlock(read());
    movesTitle_ = head().AddTitle(T_("storage_move_which", "Which move"));
    head().AddCard(moves_);
    head().AddCard(facts_);
    under_.append(progress_);
    under_.append(mark_);
    useData_ = MakeButton(ButtonKind::Text,
                          {T_("storage_move_use_mobile_data", "Use mobile data"), [this] {
                             const Move* move = this->move();
                             if (!move) return;
                             Act([key = move->key](const Controller& c) {
                               c.useMobileData(key);
                             });
                           }});
    addCredit_ = MakeButton(ButtonKind::Text, {T_("compute_add_credit", "Add credit"), [this] {
                                                 this->context().open(Route{"T7"});
                                               }});
    for (Gtk::Button* button : {useData_, addCredit_}) {
      button->set_halign(Gtk::Align::START);
      under_.append(*button);
    }
    under_.set_margin_top(8);
    under_.set_margin_bottom(4);
    progressCard_.AddBlock(under_);
    head().AddCard(progressCard_);
    head().AddCard(stopped_);
    placesTitle_ = head().AddTitle(T_("storage_move_where", "Where to"));
    head().AddCard(places_);
    head().AddCard(choices_);
    head().AddBlock(notes_);
    goOn_ = MakeButton(ButtonKind::Text, {T_("storage_move_lost_go_on", "Continue without it"),
                                          [this] { AskGoOn(); }});
    goOn_->set_halign(Gtk::Align::START);
    head().AddBlock(*goOn_);
    list().MakeCards([](Row& row, const Repo& repo) {
      const std::string kind = RepoKind(repo.kind_id);
      row.SetTitle(repo.name.empty() ? (kind.empty() ? T_("storage_kind_files", "Files") : kind)
                                     : SanitizeExternalDisplayText(repo.name));
      row.SetNote(JoinFacts({kind, Size(repo.byte_count), SanitizeExternalDisplayText(repo.text)}));
      row.SetValue(RepoState(repo.state_id));
    });
    // each controller is asked once for the Team's move, and not again as the page comes back
    // into sight
    const auto looks = std::make_shared<bool>(false);
    Open(
        [looks, isForTeam = route().argument == kMoveForTeam](const urnet::Sidecar& sidecar,
                                                              const urnet::Api& api) {
          *looks = isForTeam;
          return sidecar.openStorageMoveViewController(api);
        },
        [looks](const Controller& c) {
          if (std::exchange(*looks, false)) c.lookForTeam();
        });
  }

#ifdef UR_DEVELOPER_SHELL
  void ShowQuestionSample() { AskGoOn(); }
  using ListScreen::alive;
#endif

 protected:
  void Draw(const Snapshot* snapshot) override {
    ShowRows(snapshot, {T_("storage_move_none", "Nothing to move"),
                        T_("storage_unread", "Your storage couldn’t be read.")});
    shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
    // the rows are the list's
    if (shown_) shown_->rows.reset();
    for (MessageCard* notice : {&notice_, &offerNotice_}) {
      notice->Show(snapshot ? NoticeText(snapshot->notice_id, snapshot->notice_text) : "",
                   Action{T_("dismiss", "Dismiss"),
                          [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
    }
    ShowMove();
    drawn_ = true;
  }

 private:
  const Move* move() const { return shown_ && shown_->move ? &*shown_->move : nullptr; }
  // None where the move can't be run from here or waits: its answer would be refused.
  const Clash* clash() const {
    const Move* move = this->move();
    if (!move || move->not_here || move->waits) return nullptr;
    return shown_->clash ? &*shown_->clash : nullptr;
  }

  bool At(const char* step) const { return move() && move()->step_id == step; }

  // The offer asks for a yes to all of it, so it stands on the page that knows what was read.
  void MakeOffer() {
    column().AddCard(offerNotice_);
    offerSays_ = MakeParagraph({});
    column().AddBlock(*offerSays_);
    column().AddCard(blocked_);
    column().AddBlock(offerLines_);
    offerFree_ = MakeParagraph(T_("storage_move_offer_no_charge",
                                  "You pay nothing before your settings have arrived."));
    column().AddBlock(*offerFree_);
  }

  void ShowOffer() {
    const bool offers = At(urnet::SidecarStorageMoveStepOffer);
    ShowBody(offers ? nullptr : &list());
    SetTitle(offers ? T_("storage_move_offer_title", "Your storage moves to URnetwork first")
                    : T_("storage_move_title", "Move storage"));
    const std::string blocked =
        offers ? Say(MoveBlockedWords(move()->blocked_id), TheirDevice(move()->blocked_name))
               : std::string();
    const bool whole = offers && blocked.empty();
    offerSays_->set_text(offers ? OfferText(*move()) : std::string());
    blocked_.Show(blocked, Action{T_("retry", "Retry"), [this] {
                                    Act([](const Controller& c) { c.refresh(); });
                                  }});
    SetLines(offerLines_, offerShown_, whole ? OfferLines(*move()) : std::vector<std::string>{});
    offerFree_->set_visible(whole);
    SetFootRequest(whole && move()->can_start ? "offer " + std::to_string(move()->plan_version)
                                              : std::string());
  }

  static void SetLines(Gtk::Box& box, std::vector<std::string>& shown,
                       std::vector<std::string> lines) {
    box.set_visible(!lines.empty());
    if (lines == shown) return;
    shown = std::move(lines);
    while (auto* child = box.get_first_child()) box.remove(*child);
    for (const std::string& line : shown) box.append(*MakeNote(line));
  }

  void AskGoOn() {
    const Move* move = this->move();
    if (!move) return;
    lostOf_ = LostOf(*move);
    // a yes names what was shown, so one to an older plan does nothing
    lost_ = std::make_unique<LostSheet>(*this, *move, [this, version = move->plan_version] {
      if (CanAskPassword()) Act([version](const Controller& c) { c.goOnWithout(version); });
    });
    lost_->present();
  }
  static std::string LostOf(const Move& move) {
    return std::to_string(move.plan_version) + "/" + std::to_string(move.heard_at_millis) +
           (move.lost_changes ? "/changes/" : "//") + move.done_by_name;
  }
  void ShowLost() {
    const bool can = At(urnet::SidecarStorageMoveStepLost) && move()->blocked_id.empty();
    goOn_->set_visible(can);
    SetButtonBusy(*goOn_, shown_ && shown_->act_id == urnet::SidecarStorageMoveActGoOnWithout);
    AsksPassword(can);
    // it asked about something that isn't so any more, or it was answered
    if (lost_ && (!can || LostOf(*move()) != lostOf_ || !lost_->get_visible())) lost_.reset();
  }

  // The computer stays awake while this app itself moves the storage in front of the person.
  void KeepAwake() {
    const Move* move = this->move();
    const bool runs = move && move->keep_open && move->waits_for_id.empty() &&
                      (At(urnet::SidecarStorageMoveStepAccount) ||
                       At(urnet::SidecarStorageMoveStepMoving));
    awake_.Set(*this, runs && get_mapped(), T_("storage_move_title", "Move storage"));
  }

  // Back to the purchase that the move was for. It reads anew what may be bought.
  void GoToPurchase() {
    if (route().argument == kMoveForTeam) {
      Leave();
    } else {
      context().open(Route{account::kTeamPlan});
    }
  }
  // The page may be gone before the call returns.
  void Leave() {
    const auto back = context().back;
    back();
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
    ShowOffer();
    ShowMoves();
    ShowState();
    ShowPlaces();
    ShowChoices();
    SetLines(notes_, notesShown_, move ? NotesOf(*move) : std::vector<std::string>{});
    ShowLost();
    ShowAct();
    KeepAwake();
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
    std::string mark;
    Dot dot = Dot::Waiting;
    const Move* move = this->move();
    if (const Clash* clash = this->clash(); clash && move) {
      const std::string kind = RepoKind(clash->kind_id);
      facts = {
          {T_("storage_clash_choice", "Choice"),
           Format(T_("program_status_progress_count", "{0} of {1}"), clash->number, clash->count)},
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
      if (move->step_id == urnet::SidecarStorageMoveStepAccount) {
        // it says no number: about a minute
        mark = WaitText(*move);
        progress_.Show({}, T_("storage_move_account",
                              "Moving your settings and your list of devices"));
      } else if (move->step_id == urnet::SidecarStorageMoveStepUnpaid) {
        dot = Dot::Good;
        mark = move->done_by_name.empty()
                   ? T_("storage_move_unpaid",
                        "Your settings and your list of devices are with URnetwork now. Your mail, "
                        "sessions and files stay on this device until you’ve paid for the Team. "
                        "Everything works as before.")
                   : Format(T_("storage_move_unpaid_there",
                               "Your settings and your list of devices are with URnetwork now. "
                               "Your mail, sessions and files stay on {} until you’ve paid for the "
                               "Team. Everything works as before."),
                            TheirDevice(move->done_by_name));
      } else if (move->step_id == urnet::SidecarStorageMoveStepMoving) {
        mark = WaitText(*move);
        progress_.Show(bar, moved, Doing(*move));
      } else if (move->step_id == urnet::SidecarStorageMoveStepLost) {
        progress_.Show(bar, moved);
      } else if (move->step_id == urnet::SidecarStorageMoveStepPaused ||
                 !IsMoveStep(move->step_id)) {
        progress_.Show(bar, JoinFacts({T_("burner_paused", "Paused"), moved}));
      } else if (move->step_id == urnet::SidecarStorageMoveStepFailed) {
        progress_.Show(bar, moved);
        // the server's words are English, and what a Team's move says is known by its id
        const Words why = MoveFailedWords(move->error_id);
        stopped = move->error_text.empty() || move->reason_id == "upgrade"
                      ? T_(why.key, why.english)
                      : move->error_text;
      } else if (move->step_id == urnet::SidecarStorageMoveStepDone) {
        progress_.Show(ProgressOfCount(1, 0, 1), MovedWords(*move));
      } else {
        progress = false;
        facts = PlanFacts(*move);
      }
    }
    facts_.Show(facts);
    progress_.set_visible(!At(urnet::SidecarStorageMoveStepUnpaid));
    ShowMark(dot, mark);
    const bool moving = At(urnet::SidecarStorageMoveStepMoving);
    useData_->set_visible(moving && move->can_use_mobile_data);
    SetButtonBusy(*useData_, shown_ && shown_->act_id == urnet::SidecarStorageMoveActMobileData);
    addCredit_->set_visible(moving &&
                            move->waits_for_id == urnet::SidecarStorageMoveWaitsForCredit);
    progressCard_.set_visible(progress);
    stopped_.Show(stopped);
  }

  // What the move waits for or has reached, with its dot.
  void ShowMark(Dot dot, const std::string& words) {
    mark_.set_visible(!words.empty());
    if (words == marked_) return;
    marked_ = words;
    while (auto* child = mark_.get_first_child()) mark_.remove(*child);
    if (words.empty()) return;
    mark_.append(*MakeStatus(dot, words));
    if (drawn_) Announce(*this, words);
  }

  static std::string Doing(const Move& move) {
    if (IsAway(move) || !move.waits_for_id.empty() || move.now_repo_name.empty()) return {};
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
    } else if (At(urnet::SidecarStorageMoveStepOffer)) {
      if (!move->can_start || !move->blocked_id.empty()) {
        ShowFoot({});
        return;
      }
      Action moves{T_("storage_move_offer_action", "Move and continue"),
                   [this, version = move->plan_version] {
                     Act([version](const Controller& c) { c.startMove(version, ""); });
                   }};
      moves.approves = true;
      ShowFoot({{ButtonKind::Secondary, {T_("not_now", "Not now"), [this] { Leave(); }}},
                {ButtonKind::Primary, moves, waiting}});
    } else if (At(urnet::SidecarStorageMoveStepUnpaid)) {
      ShowFoot({{ButtonKind::Primary, {T_("storage_move_unpaid_action", "Continue to payment"),
                                       [this] { GoToPurchase(); }}}});
    } else if (!IsMoveStep(move->step_id)) {
      ShowFoot({});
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
                 {At(urnet::SidecarStorageMoveStepFailed) ? T_("try_again", "Try again")
                                                          : T_("templates_resume", "Resume"),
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
  Gtk::Box under_{Gtk::Orientation::VERTICAL, kGapTight};  // the card's one block
  Gtk::Box mark_{Gtk::Orientation::VERTICAL, 0};
  std::string marked_;
  Gtk::Button* useData_ = nullptr;
  Gtk::Button* addCredit_ = nullptr;
  MessageCard stopped_;
  Gtk::Label* placesTitle_ = nullptr;
  KeyedGroup places_;
  KeyedGroup choices_;
  Gtk::Box notes_{Gtk::Orientation::VERTICAL, kGapTight};
  std::vector<std::string> notesShown_;
  bool drawn_ = false;

  MessageCard offerNotice_;
  Gtk::Label* offerSays_ = nullptr;
  MessageCard blocked_;
  Gtk::Box offerLines_{Gtk::Orientation::VERTICAL, kGapTight};
  std::vector<std::string> offerShown_;
  Gtk::Label* offerFree_ = nullptr;

  Gtk::Button* goOn_ = nullptr;
  std::unique_ptr<LostSheet> lost_;
  std::string lostOf_;
  StayAwake awake_;
  InSight inFront_{*this, [this](bool) { KeepAwake(); }};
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

// The move that comes before a Team is bought, from this computer to our servers.
Snapshot TeamSample(const std::string& step, int repos = 5) {
  Snapshot sample = Sample(step, repos);
  sample.move->reason_id = "upgrade";
  sample.move->plan_version = 7;
  sample.move->from = Place{"a", urnet::SidecarStorageStoreIsland, ""};
  sample.move->to = Place{"b", urnet::SidecarStorageStoreHosted, ""};
  sample.move->keep_open = true;
  return sample;
}

// The same as another of the person's devices shows it: no repos, only how much.
Snapshot ElsewhereSample(const std::string& step, bool phone) {
  Snapshot sample = TeamSample(step, 0);
  sample.move->keep_open = false;
  sample.move->not_here = true;
  sample.move->not_here_id = urnet::SidecarStorageMoveNotHereDevice;
  sample.move->done_by_name = phone ? "sam-phone" : "sam-desktop";
  sample.move->done_by_phone = phone;
  sample.move->heard_at_millis = 1'766'000'000'000;
  return sample;
}

void AddTeamPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview("storage-team-" + name,
                     {Section::Account, {}, MakesSample<StorageMoveScreen>(sample)});
  };
  Snapshot offer = TeamSample(urnet::SidecarStorageMoveStepOffer, 0);
  offer.move->can_start = true;
  offer.move->month_nano_usd = 620'000'000;
  add("offer", offer);
  offer.move->month_nano_usd = offer.move->remaining_millis = 0;
  offer.move->keep_open = false;
  add("offer-plain", offer);
  offer.move->can_start = false;
  for (const char* blocked :
       {urnet::SidecarStorageMoveBlockedDevice, urnet::SidecarStorageMoveBlockedOwner,
        urnet::SidecarStorageMoveBlockedUpdate, urnet::SidecarStorageMoveBlockedBusy,
        urnet::SidecarStorageMoveBlockedConnection, urnet::SidecarStorageMoveBlockedServer,
        urnet::SidecarStorageMoveBlockedRefused}) {
    offer.move->blocked_id = blocked;
    offer.move->blocked_name = "sam-phone";
    add(std::string("offer-") + blocked, offer);
  }
  add("account", TeamSample(urnet::SidecarStorageMoveStepAccount));
  add("unpaid", TeamSample(urnet::SidecarStorageMoveStepUnpaid));
  add("unpaid-there", ElsewhereSample(urnet::SidecarStorageMoveStepUnpaid, true));
  Snapshot moving = TeamSample(urnet::SidecarStorageMoveStepMoving);
  moving.move->can_pause = true;
  moving.move->now_repo_name = "limiter-fix";
  add("moving", moving);
  moving.move->need_nano_usd = 1'240'000'000;
  for (const char* waits :
       {urnet::SidecarStorageMoveWaitsForConnection, urnet::SidecarStorageMoveWaitsForUnmetered,
        urnet::SidecarStorageMoveWaitsForRoom, urnet::SidecarStorageMoveWaitsForServer,
        urnet::SidecarStorageMoveWaitsForCredit}) {
    moving.move->waits_for_id = waits;
    moving.move->can_use_mobile_data =
        moving.move->waits_for_id == urnet::SidecarStorageMoveWaitsForUnmetered;
    add(std::string("moving-") + waits, moving);
  }
  for (const bool phone : {false, true}) {
    const std::string device = phone ? "-phone" : "-computer";
    Snapshot there = ElsewhereSample(urnet::SidecarStorageMoveStepMoving, phone);
    add("there" + device, there);
    there.move->waits = true;
    there.move->waits_for_id = urnet::SidecarStorageMoveWaitsForDevice;
    add("away" + device, there);
  }
  Snapshot lost = ElsewhereSample(urnet::SidecarStorageMoveStepLost, true);
  lost.move->lost_changes = true;
  add("lost", lost);
  areas.AddPreview("storage-team-lost-question",
                   {Section::Account, {}, [lost](const ScreenContext& context) -> Screen* {
                      auto* screen = Gtk::make_managed<StorageMoveScreen>(context);
                      screen->ShowSample(lost);
                      Glib::signal_idle().connect_once([alive = screen->alive(), screen] {
                        if (!alive.expired()) screen->ShowQuestionSample();
                      });
                      return screen;
                    }});
  lost.move->blocked_id = urnet::SidecarStorageMoveBlockedOwner;
  add("lost-owner", lost);
  Snapshot failed = TeamSample(urnet::SidecarStorageMoveStepFailed);
  failed.move->can_resume = true;
  failed.move->error_text = "no space left on device";
  const std::pair<const char*, const char*> errors[] = {
      {"failed", ""}, {"failed-room", "STORAGE_NO_ROOM"}, {"failed-refused", "STORAGE_REFUSED"}};
  for (const auto& [name, error] : errors) {
    failed.move->error_id = error;
    add(name, failed);
  }
  add("done", TeamSample(urnet::SidecarStorageMoveStepDone));
  // one that this app doesn't know
  Snapshot unknown = TeamSample("later");
  unknown.move->can_resume = true;
  add("unknown", unknown);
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
  AddTeamPreviews(areas);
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
