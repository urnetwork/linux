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
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/storage/EnclaveCard.hpp"
#include "sidecar/storage/Storage.hpp"
#include "sidecar/storage/StorageBrought.hpp"
#include "sidecar/storage/StorageLines.hpp"
#include "sidecar/storage/StorageMoveRules.hpp"
#include "sidecar/support/SupportText.hpp"
#include "sidecar/storage/StorageWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {
namespace {

using Controller = urnet::SidecarStorageMoveViewController;
using Snapshot = urnet::SidecarStorageMoveSnapshot;
using Move = urnet::SidecarStorageMove;
using MoveDevice = urnet::SidecarStorageMoveDeviceRow;
using Clash = urnet::SidecarStorageMoveClash;
using Place = urnet::SidecarStorageMovePlace;
using Repo = urnet::SidecarStorageMoveRepoRow;
using Left = urnet::SidecarStorageMoveLeftRow;
using TurnOn = urnet::SidecarStorageMoveTurnOnRow;

// The device the app runs on.
bool IsHere(const std::optional<Place>& place) {
  return place && (place->this_device || (place->name.empty() &&
                                          place->store_id == urnet::SidecarStorageStoreIsland));
}

std::string PlaceName(const std::optional<Place>& place) {
  if (!place) return {};
  if (IsHere(place)) return T_("manage_devices_this_device", "This device");
  if (!place->name.empty()) return SanitizeExternalDisplayText(place->name);
  if (place->store_id == urnet::SidecarStorageStoreHosted)
    return T_("storage_hosted", "Hosted storage");
  if (place->store_id == urnet::SidecarStorageStoreExport)
    return T_("storage_move_from_export", "An export");
  return T_("storage_indexer", "Store indexer");
}

// Where it can go, in the list: our servers by our name, as every device by its own.
std::string PlaceTitle(const Place& place) {
  return place.name.empty() && place.store_id == urnet::SidecarStorageStoreHosted
             ? std::string("URnetwork")
             : PlaceName(place);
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
                "It stays only on this device until you move or delete it here, or until a member who also manages it brings it along");
    return Format(
        T_("storage_clash_skip_means", "It stays only on {} until you move or delete it there, or until a member who also manages it brings it along"),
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

std::string ClashReason(const std::string& reason) {
  if (reason == "singleton")
    return T_("storage_clash_singleton", "Your network keeps only one of these");
  if (reason == "name") return T_("storage_clash_name", "The name is taken where it goes");
  if (reason == "git")
    return T_("storage_clash_git", "This version can’t merge git repositories yet");
  if (reason == "no_admin") return T_("storage_clash_no_admin", "This device may not move it");
  if (reason == "mismatch") return T_("storage_clash_mismatch", "What arrived isn’t what was sent");
  if (reason == "no_room")
    return T_("storage_move_no_room", "There isn’t enough room where it goes");
  return T_("storage_clash_changed", "It changed in both places");
}

// "about 12 min left", "" while it isn't known.
std::string TimeLeft(const Move& move) {
  return move.remaining_millis <= 0
             ? std::string()
             : Format(T_("program_status_time_left", "about {} left"),
                      bot::WaitText(std::max<int64_t>(60'000, move.remaining_millis)));
}

FactsCard::Facts PlanFacts(const Move& move) {
  FactsCard::Facts facts = {{T_("bot_sessions_switch_from", "From"), PlaceName(move.from)}};
  if (move.to) facts.push_back({T_("bot_sessions_switch_to", "To"), PlaceName(move.to)});
  facts.push_back(
      {T_("storage_move_size", "Size"), JoinFacts({Size(move.byte_count), TimeLeft(move)})});
  if (0 <= move.room_byte_count)
    facts.push_back({T_("storage_move_room", "Room there"), Size(move.room_byte_count)});
  return facts;
}

// What a folder that can't be kept is called: this device seldom knows its name.
std::string LeftName(const Left& left) {
  return SanitizeExternalDisplayText(left.name.empty() ? left.key : left.name);
}

std::string LeftWhy(const Left& left, const Move& move) {
  return left.keyless ? Format(T_("storage_move_left_keyless", "Only {} can read it"),
                               DeviceIn(move.done_by_name))
                      : std::string(T_("storage_move_left_broken",
                                       "It didn’t arrive whole, or it’s someone else’s"));
}

// What a device needs that has to be on first: a phone's app has to be open, too.
std::string TurnOnHow(const TurnOn& device) {
  return JoinFacts({device.phone ? T_("storage_move_turn_on_phone", "Open URnetwork on it") : "",
                    device.heard_at_millis <= 0
                        ? std::string()
                        : Format(T_("storage_move_heard", "Last heard from it: {}"),
                                 InSentence(AgoText(device.heard_at_millis)))});
}

// How far a device is with its part.
std::string PartText(const MoveDevice& device) {
  if (device.state_id == urnet::SidecarStorageMoveDeviceMoving) {
    return device.byte_count <= 0
               ? std::string()
               : Format(T_("storage_move_device_progress", "{0} of {1}"),
                        SizeInSentence(device.moved_byte_count), SizeInSentence(device.byte_count));
  }
  const Words words = MovePartWords(device.state_id, device.waits_for_id);
  return words.key ? T_(words.key, words.english) : std::string();
}

// Contact Support's text, which the person reads and sends. It is sent as it stands here, so
// it takes no marks of direction.
std::string SupportText(const Move& move) {
  return urnw::Format(
      T_("storage_move_support_text",
         "The move of my storage to URnetwork stopped on {0}. Reason: {1}"),
      move.done_by_name.empty() ? std::string(T_("manage_devices_this_device", "This device"))
                                : SanitizeExternalDisplayText(move.done_by_name),
      move.support_id);
}

const SaidLine* TitleOf(const std::vector<SaidLine>& lines) {
  return !lines.empty() && lines.front().tone_id == urnet::SidecarStorageLineToneTitle
             ? &lines.front()
             : nullptr;
}

class StorageMoveScreen : public ListScreen<Controller, Snapshot, Repo> {
 public:
  explicit StorageMoveScreen(const ScreenContext& context)
      : ListScreen(context, T_("storage_move_title", "Move storage")) {
    // a page that asks for a yes to all of it knows what was read
    column().AddCard(offerNotice_);
    column().AddBlock(offerLines_);
    column().AddCard(offerEnclave_);
    column().AddCard(offerPlaces_);
    column().AddBlock(offerButtons_);

    head().AddCard(notice_);
    head().AddBlock(read());
    movesTitle_ = head().AddTitle(T_("storage_move_which", "Which move"));
    head().AddCard(moves_);
    head().AddCard(facts_);
    head().AddBlock(lines_);
    settings_ = head().AddNote(
        T_("storage_move_settings",
           "The network’s settings wait for someone who may change them. The rest moves without "
           "them."));
    ends_ = head().AddNote({});
    head().AddCard(enclaveCard_);
    placesTitle_ = head().AddTitle(T_("storage_move_where", "Where to"));
    head().AddCard(places_);
    head().AddCard(choices_);
    turnOnSays_ = MakeParagraph(
        T_("storage_move_turn_on_first",
           "Turn these on first, for a few minutes, or remove those that won’t come back."));
    head().AddBlock(*turnOnSays_);
    head().AddCard(turnOn_);
    // where one that won't come back is removed
    others_ = MakeButton(ButtonKind::Text, {T_("other_device_title", "Other devices"), [this] {
                                              this->context().open(Route{"other_devices"});
                                            }});
    others_->set_halign(Gtk::Align::START);
    head().AddBlock(*others_);
    leftTitle_ = head().AddTitle({});
    head().AddCard(left_);
    head().AddBlock(textButtons_);
    devicesTitle_ = head().AddTitle(T_("storage_move_devices_title", "Your devices"));
    head().AddCard(devices_);
    list().MakeCards([](Row& row, const Repo& repo) {
      const std::string kind = RepoKind(repo.kind_id);
      row.SetTitle(repo.name.empty() ? (kind.empty() ? T_("storage_kind_files", "Files") : kind)
                                     : SanitizeExternalDisplayText(repo.name));
      row.SetNote(JoinFacts({kind, Size(repo.byte_count), SanitizeExternalDisplayText(repo.text)}));
      row.SetValue(RepoState(repo.state_id));
    });
    // each controller is asked once for the move that the page was opened for, and not again as
    // the page comes back into sight
    // the computer that has the storage, or gets it: its unlock and why that failed
    enclave_ = &Hold<EnclaveCard::Controller, EnclaveCard::Snapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openStorageEnclaveViewController(api);
        },
        [this](const EnclaveCard::Snapshot* enclave) {
          unlocking_ = enclave && enclave->is_unlocking;
          enclaveShown_ = enclave ? std::optional<EnclaveCard::Snapshot>(*enclave) : std::nullopt;
          ShowEnclave();
          if (shown_) ShowButtons();
        });
    const auto looks = std::make_shared<bool>(false);
    const std::string of = route().argument;
    Open(
        [looks](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          *looks = true;
          return sidecar.openStorageMoveViewController(api);
        },
        [looks, of](const Controller& c) {
          if (!std::exchange(*looks, false)) return;
          if (of == kMoveForTeam) c.lookForTeam();
          if (of == kMoveForPro) c.lookForPro();
          if (of == kMoveHome) c.lookForHome();
          if (of == kMoveToDevice) c.lookForDevice();
        });
  }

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
    PasswordRefused(snapshot && snapshot->notice_id == urnet::SidecarStorageNoticeNoUnlock);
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
  bool At(const char* step) const { return move() && move()->step_id == step; }
  bool Idle() const { return shown_ && shown_->act_id.empty(); }
  // Whether it asks for a yes to all that the page says: at the offer, and for what this
  // device stores itself.
  bool AsksForYes() const {
    return At(urnet::SidecarStorageMoveStepOffer) ||
           (At(urnet::SidecarStorageMoveStepAsk) && !move()->not_here);
  }

  void ShowMove() {
    const Clash* clash = this->clash();
    // the choice doesn't outlive what it was made of
    const int64_t clashVersion = clash ? clash->version : 0;
    if (clashVersion != choiceOf_) {
      choiceOf_ = clashVersion;
      choice_.clear();
    }
    ShowLines();
    ShowMoves();
    ShowClash();
    ShowPlaces(AsksForYes() ? offerPlaces_ : places_, AsksForYes() ? places_ : offerPlaces_);
    ShowTurnOn();
    ShowLeft();
    told_ = move() != nullptr;
    ShowDevices();
    ShowEnclave();
    ShowButtons();
    KeepAwake();
  }

  // Whatever the move waits for: one out of a locked enclave waits for a device, and nothing else
  // here would unlock it. The button for that is the move's where it has one.
  void ShowEnclave() {
    const EnclaveCard::Snapshot* now = move() && enclaveShown_ ? &*enclaveShown_ : nullptr;
    const auto& buttons = move() ? ValuesOf(move()->buttons) : kNoButtons;
    const bool unlocks = std::any_of(buttons.begin(), buttons.end(), [](const StorageButton& each) {
      return each.action_id == urnet::SidecarStorageActionUnlockEnclave;
    });
    offerEnclave_.Show(AsksForYes() ? now : nullptr, std::nullopt, !unlocks);
    enclaveCard_.Show(AsksForYes() ? nullptr : now, std::nullopt, !unlocks);
    // its last reading can be a minute old, from before it started again, and Unlock would stay
    // off until the next one
    if (!std::exchange(unlocks_, unlocks) && unlocks && enclave_)
      enclave_->Act([](const EnclaveCard::Controller& c) { c.refresh(); });
  }

  void ShowLines() {
    const Move* move = this->move();
    const std::vector<SaidLine>& lines = move ? ValuesOf(move->lines) : kNoLines;
    const SaidLine* title = TitleOf(lines);
    place_ = move ? SaidPlace{PlaceName(move->to), IsHere(move->to)} : SaidPlace{};
    const std::string from = move ? PlaceName(move->from) : std::string();
    const std::string words = title ? LineText(*title, place_, from) : std::string();
    SetTitle(words.empty() ? T_("storage_move_title", "Move storage") : words);
    const std::vector<SaidLine> rest(lines.begin() + (title ? 1 : 0), lines.end());
    const bool asks = AsksForYes();
    ShowBody(asks ? nullptr : &list());
    offerLines_.Show(asks ? rest : kNoLines, place_);
    lines_.Show(asks ? kNoLines : rest, place_, from);
  }

  // The filled button and the way out stand at the foot, the others under the lines.
  void ShowButtons() {
    offerButtons_.Clear();
    textButtons_.Clear();
    const Move* move = this->move();
    if (const Clash* clash = this->clash()) {
      SetFootRequest({});
      AsksPassword(false);
      ShowFoot({{ButtonKind::Primary,
                 {T_("continue_txt", "Continue"),
                  [this, version = clash->version] {
                    Act([version, id = choice_](const Controller& c) { c.answer(version, id); });
                  },
                  false, !choice_.empty()},
                 !Idle()}});
      return;
    }
    const bool asks = AsksForYes();
    std::vector<FootButton> foot;
    std::string request;
    // its Unlock is the move's button or stands in its card
    bool presence = move && enclaveShown_ && enclaveShown_->can_unlock;
    const StorageButtonsHost host{*this, place_, shown_ ? shown_->act_id : std::string(), Idle(),
                                  [this](const StorageButton& button) { Press(button); }};
    for (const StorageButton& button : move ? ValuesOf(move->buttons) : kNoButtons) {
      if (ButtonText(button.word_id).empty() || !IsKnownAction(button.action_id)) continue;
      Action action = ActionOf(button, host);
      // that computer's own controller says when it can be unlocked
      const bool unlocks = button.action_id == urnet::SidecarStorageActionUnlockEnclave;
      if (unlocks) action.enabled = enclaveShown_ && enclaveShown_->can_unlock;
      const bool busy =
          (!Idle() && shown_->act_id == button.action_id) || (unlocks && unlocking_);
      if (button.primary && asks) {
        action.approves = true;
        // another plan is another question, whose end has to be seen
        if (button.enabled) request = move->step_id + " " + std::to_string(move->plan_version);
      }
      presence = presence || button.asks_presence;
      if (button.primary || button.action_id == urnet::SidecarStorageActionLeave) {
        FootButton made{button.primary ? ButtonKind::Primary : ButtonKind::Secondary, action, busy};
        // the filled one is the last
        if (button.primary) {
          foot.push_back(made);
        } else {
          foot.insert(foot.begin(), made);
        }
        continue;
      }
      auto* made = MakeButton(ButtonKind::Text, action);
      SetButtonBusy(*made, busy);
      WrapButton(*made);
      (asks ? offerButtons_ : textButtons_).Append(*made);
    }
    SetFootRequest(request);
    AsksPassword(presence ||
                 (shown_ && shown_->notice_id == urnet::SidecarStorageNoticeNoUnlock));
    ShowFoot(foot);
  }

  // The sdk does it, or it opens a page of the app's.
  void Press(const StorageButton& button) {
    const Move* move = this->move();
    if (!move) return;
    const std::string& id = button.action_id;
    if (id == urnet::SidecarStorageActionLeave) {
      Leave();
    } else if (id == urnet::SidecarStorageActionOpenPayment) {
      GoToPurchase();
    } else if (id == urnet::SidecarStorageActionOpenSupport) {
      // the person reads what is filled in there, and sends it or not
      support::WriteNext(SupportText(*move));
      context().follow(Section::Support, {});
    } else if (id == urnet::SidecarStorageActionUnlockEnclave) {
      if (enclave_ && CanAskPassword())
        enclave_->Act([](const EnclaveCard::Controller& c) { c.unlock(); });
    } else if (const std::optional<Route> route = RouteOfAction(id)) {
      OpenAction(context(), *route);
    } else if (!button.asks_presence || CanAskPassword()) {
      Act([version = move->plan_version, key = move->key, id](const Controller& c) {
        c.press(version, key, id);
      });
    }
  }

  // Back to the purchase that the move was for. It reads anew what may be bought.
  void GoToPurchase() {
    if (move() && IsForPro(move()->plan_id)) {
      // Pro or a compute plan isn't paid: Account, with its Plan
      context().follow(Section::Account, {Route{"account"}});
    } else if (route().argument == kMoveForTeam) {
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

  // The devices that have to be on before anybody can say what is lost.
  void ShowTurnOn() {
    static const std::vector<TurnOn> kNone;
    const auto& rows =
        At(urnet::SidecarStorageMoveStepLost) ? ValuesOf(move()->turn_on) : kNone;
    std::vector<std::string> keys;
    for (const TurnOn& device : rows) keys.push_back(device.key);
    if (told_ && !keys.empty() && !turnOnSays_->get_visible())
      Announce(*this, turnOnSays_->get_text());
    turnOnSays_->set_visible(!keys.empty());
    others_->set_visible(!keys.empty());
    turnOn_.Show(keys, [&rows](Row& row, size_t index) {
      const TurnOn& device = rows[index];
      row.SetTitle(device.name.empty() ? std::string(T_("remote_harnesses_unnamed",
                                                        "Unnamed device"))
                                       : SanitizeExternalDisplayText(device.name));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(TurnOnHow(device));
    });
  }

  // What of that device can't be kept.
  void ShowLeft() {
    static const std::vector<Left> kNone;
    const Move* move = this->move();
    const auto& rows = At(urnet::SidecarStorageMoveStepLost) ? ValuesOf(move->left) : kNone;
    std::vector<std::string> keys;
    for (const Left& left : rows) keys.push_back(left.key);
    const std::string title =
        keys.empty() ? std::string()
                     : Format(T_("storage_move_left_title", "These folders from {} can’t be kept"),
                              DeviceIn(move->done_by_name));
    if (told_ && !title.empty() && leftTitle_->get_text().raw() != title) Announce(*this, title);
    if (leftTitle_->get_text().raw() != title) leftTitle_->set_text(title);
    leftTitle_->set_visible(!title.empty());
    left_.Show(keys, [move, &rows](Row& row, size_t index) {
      row.SetTitle(LeftName(rows[index]));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(LeftWhy(rows[index], *move));
    });
  }

  // The computer stays awake while this app itself moves the storage in front of the person.
  void KeepAwake() {
    const Move* move = this->move();
    const bool runs = move && move->keep_open && move->waits_for_id.empty() &&
                      (At(urnet::SidecarStorageMoveStepAccount) ||
                       At(urnet::SidecarStorageMoveStepMoving));
    awake_.Set(*this, runs && get_mapped(), T_("storage_move_title", "Move storage"));
  }

  // Each device that brings a storage in, this one first.
  void ShowDevices() {
    const Move* move = this->move();
    static const std::vector<MoveDevice> kNone;
    const auto& devices =
        move && !At(urnet::SidecarStorageMoveStepOffer) ? ValuesOf(move->devices) : kNone;
    std::vector<std::string> keys;
    if (devices.size() > 1) {
      for (const MoveDevice& device : devices) keys.push_back(device.key);
    }
    devicesTitle_->set_visible(!keys.empty());
    devices_.Show(keys, [&devices](Row& row, size_t index) {
      const MoveDevice& device = devices[index];
      row.SetTitle(device.this_device ? std::string(T_("manage_devices_this_device", "This device"))
                                      : SanitizeExternalDisplayText(device.name));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(PartText(device));
    });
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

  // What it is about, where the sdk's lines don't say it: a move that brings two storages
  // together, before it starts, and the network's settings that wait for somebody.
  bool HasPlan() const {
    return At(urnet::SidecarStorageMoveStepSettings) ||
           (move() && move()->direction_id == urnet::SidecarStorageMoveDirectionNone &&
            (At(urnet::SidecarStorageMoveStepNew) || At(urnet::SidecarStorageMoveStepReview)));
  }

  void ShowClash() {
    FactsCard::Facts facts;
    if (HasPlan()) facts = PlanFacts(*move());
    if (const Clash* clash = this->clash()) {
      const std::string kind = RepoKind(clash->kind_id);
      facts = {
          {T_("storage_clash_choice", "Choice"),
           Format(T_("program_status_progress_count", "{0} of {1}"), clash->number, clash->count)},
          {kind.empty() ? T_("storage_kind_files", "Files") : kind,
           SanitizeExternalDisplayText(clash->repo_name)},
          {PlaceName(move()->from), Size(clash->byte_count)},
          {T_("approval_field_reason", "Reason"), ClashReason(clash->reason_id)}};
    }
    facts_.Show(facts);
    settings_->set_visible(At(urnet::SidecarStorageMoveStepSettings));
    const int64_t ends = move() ? move()->grace_ends_at_millis : 0;
    ends_->set_visible(ends != 0);
    if (ends != 0)
      ends_->set_text(Format(T_("storage_ends_on", "This storage ends on {} unless you move it."),
                             InSentence(DayText(ends))));
    ShowChoices();
  }

  // Where it can go: the sdk's list in its order, with why one can't be chosen now.
  void ShowPlaces(KeyedGroup& group, KeyedGroup& other) {
    const Move* move = this->move();
    const std::vector<Place> places = move ? ValuesOf(move->places) : std::vector<Place>{};
    std::vector<std::string> keys;
    if (!clash() && places.size() > 1) {
      for (const Place& place : places) keys.push_back(place.key);
    }
    other.Show({}, [](Row&, size_t) {});
    // over the offer's, a line of the sdk's asks for the choice
    placesTitle_->set_visible(&group == &places_ && !keys.empty());
    group.Show(keys, [&](Row& row, size_t index) {
      const Place& place = places[index];
      row.SetTitle(PlaceTitle(place));
      row.ShowWhole();
      row.SetPill(place.enclave
                      ? std::optional<Pill>(Pill{T_("cloud_machines_title", "Cloud machines")})
                      : std::nullopt);
      row.SetNoteLines(-1);
      row.SetNote(JoinFacts(
          {place.heard_at_millis <= 0
               ? std::string()
               : Format(T_("storage_move_heard", "Last heard from it: {}"),
                        InSentence(AgoText(place.heard_at_millis)))}));
      row.SetChoice(move->to && move->to->key == place.key);
      row.set_sensitive(Idle() && place.blocked_id.empty());
      row.OnPress([this, key = place.key] {
        Act([key](const Controller& c) { c.choosePlace(key); });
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

  inline static const std::vector<SaidLine> kNoLines;
  inline static const std::vector<StorageButton> kNoButtons;

  EnclaveCard::Acts EnclaveActs() {
    return {[this](std::function<void(const EnclaveCard::Controller&)> act) {
              if (enclave_) enclave_->Act(std::move(act));
            },
            [this] { return CanAskPassword(); },
            [this](const Route& route) { this->context().open(route); }};
  }

  std::optional<Snapshot> shown_;
  SaidPlace place_;
  int64_t choiceOf_ = 0;
  std::string choice_;

  MessageCard notice_;
  Gtk::Label* movesTitle_ = nullptr;
  KeyedGroup moves_;
  FactsCard facts_;
  LinesView lines_;
  Gtk::Label* settings_ = nullptr;
  Gtk::Label* ends_ = nullptr;
  Gtk::Label* placesTitle_ = nullptr;
  KeyedGroup places_;
  KeyedGroup choices_;
  // what both lists mean, read out where it comes while the page is open
  bool told_ = false;
  Gtk::Label* turnOnSays_ = nullptr;
  KeyedGroup turnOn_;
  Gtk::Button* others_ = nullptr;
  Gtk::Label* leftTitle_ = nullptr;
  KeyedGroup left_;
  EnclaveCard enclaveCard_{EnclaveActs()};
  ControllerHolder<EnclaveCard::Controller, EnclaveCard::Snapshot>* enclave_ = nullptr;
  std::optional<EnclaveCard::Snapshot> enclaveShown_;
  bool unlocking_ = false;
  // whether the move offered Unlock when it was drawn last
  bool unlocks_ = false;
  WrapBox textButtons_;
  Gtk::Label* devicesTitle_ = nullptr;
  KeyedGroup devices_;

  MessageCard offerNotice_;
  LinesView offerLines_;
  EnclaveCard offerEnclave_{EnclaveActs()};
  KeyedGroup offerPlaces_;
  WrapBox offerButtons_;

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

SaidLine Say(const char* word, const char* tone = urnet::SidecarStorageLineToneNone,
                const char* name = "") {
  SaidLine line;
  line.word_id = word;
  line.tone_id = tone;
  line.name = name;
  line.byte_count = 4'100'000'000;
  line.total_byte_count = 12'400'000'000;
  line.count = 2;
  line.millis = 20 * 60'000;
  line.at_millis = 1'766'000'000'000;
  line.nano_usd = 4'000'000'000;
  line.names = urnet::StringList{"claude", "build-server"};
  line.button_word_id = "storage_move_to_urnetwork";
  return line;
}

StorageButton Press(const char* action, const char* word, bool primary = false) {
  StorageButton button;
  button.action_id = action;
  button.word_id = word;
  button.primary = primary;
  button.enabled = true;
  return button;
}

Snapshot Page(const char* step, std::vector<SaidLine> lines,
              std::vector<StorageButton> buttons = {}, int repos = 0) {
  Snapshot sample = Sample(step, repos);
  sample.move->plan_version = 7;
  sample.move->lines = std::move(lines);
  sample.move->buttons = std::move(buttons);
  return sample;
}

urnet::SidecarStorageMoveDeviceRowList DevicesSample() {
  MoveDevice here;
  here.key = "this";
  here.this_device = true;
  here.state_id = urnet::SidecarStorageMoveDeviceMoving;
  here.byte_count = 12'400'000'000;
  here.moved_byte_count = 4'100'000'000;
  MoveDevice phone;
  phone.key = "phone";
  phone.name = "sam-phone";
  phone.phone = true;
  phone.state_id = urnet::SidecarStorageMoveDeviceWaiting;
  phone.waits_for_id = urnet::SidecarStorageMoveWaitsForDevice;
  return {here, phone};
}

void AddPreviews(Areas& areas) {
  constexpr const char* kTitle = urnet::SidecarStorageLineToneTitle;
  constexpr const char* kQuiet = urnet::SidecarStorageLineToneQuiet;
  constexpr const char* kCaution = urnet::SidecarStorageLineToneCaution;
  constexpr const char* kGood = urnet::SidecarStorageLineToneGood;
  constexpr const char* kWaiting = urnet::SidecarStorageLineToneWaiting;
  constexpr const char* kBar = urnet::SidecarStorageLineToneProgress;
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview("storage-" + name,
                     {Section::Account, {}, MakesSample<StorageMoveScreen>(sample)});
  };
  const StorageButton start =
      Press(urnet::SidecarStorageActionStart, "storage_move_title", true);
  const StorageButton notNow = Press(urnet::SidecarStorageActionLeave, "not_now");
  const StorageButton pause = Press(urnet::SidecarStorageActionPause, "storage_move_pause");
  StorageButton cancel = Press(urnet::SidecarStorageActionCancel, "storage_move_cancel");
  cancel.danger = true;
  cancel.confirm_lines = std::vector<SaidLine>{Say("storage_move_cancel_title"),
                                                  Say("storage_move_cancel_body")};
  Snapshot home = Page(
      urnet::SidecarStorageMoveStepOffer,
      {Say("storage_home_row", kTitle), Say("storage_home_offer_size"),
       Say("storage_home_offer_time"), Say("storage_home_offer_reach"),
       Say("storage_home_offer_one_copy", kCaution), Say("storage_home_offer_proof", kQuiet)},
      {start, notNow});
  add("home", home);
  Snapshot device = home;
  device.move->lines = std::vector<SaidLine>{Say("storage_device_row", kTitle),
                                                Say("storage_device_choose")};
  device.move->buttons->front().enabled = false;
  device.move->to.reset();
  Place nas{"b", urnet::SidecarStorageStoreNetwork, "nas"};
  Place cloud{"c", urnet::SidecarStorageStoreNetwork, "cloud-1"};
  cloud.enclave = true;
  Place away{"d", urnet::SidecarStorageStoreNetwork, "a-computer-with-a-name-that-is-long"};
  away.heard_at_millis = 1'766'000'000'000;
  away.blocked_id = "device";
  device.move->places = std::vector<Place>{nas, cloud, away};
  add("device-choice", device);
  add("home-blocked",
      Page(urnet::SidecarStorageMoveStepOffer,
           {Say("storage_home_row", kTitle), Say("storage_home_blocked_plan", kCaution)},
           {Press(urnet::SidecarStorageActionOpenPlan, "storage_end_renew", true), notNow}));
  Snapshot copying = Page(urnet::SidecarStorageMoveStepMoving,
                          {Say("storage_move_copying", kBar), Say("storage_move_time_left", kQuiet),
                           Say("storage_export_open_app", kQuiet)},
                          {pause, cancel}, 400);
  copying.move->devices = DevicesSample();
  add("moving", copying);
  for (const char* waits :
       {"storage_move_wait_connection", "storage_move_wait_room", "storage_move_wait_server",
        "storage_move_wait_credit", "storage_move_wait_payment", "storage_move_wait_session"})
    add(std::string("moving-") + waits,
        Page(urnet::SidecarStorageMoveStepMoving,
             {Say("storage_move_copying", kBar), Say(waits, kWaiting, "sam-phone")},
             {Press(urnet::SidecarStorageActionPauseSession, "storage_move_pause_session"), pause}));
  add("switching", Page(urnet::SidecarStorageMoveStepMoving,
                        {Say("storage_move_switch", kWaiting), Say("storage_move_checking")}));
  add("move-failed",
      Page(urnet::SidecarStorageMoveStepFailed,
           {Say("storage_move_stopped", kCaution), Say("storage_move_still_works")},
           {Press(urnet::SidecarStorageActionResume, "retry", true),
            Press(urnet::SidecarStorageActionOpenSupport, "storage_move_support")}));
  add("home-done",
      Page(urnet::SidecarStorageMoveStepDone,
           {Say("storage_home_done", kGood), Say("storage_home_second_title", kTitle),
            Say("storage_home_second_copy")},
           {Press(urnet::SidecarStorageActionOpenExport, "storage_home_second_export", true),
            Press(urnet::SidecarStorageActionLeave, "done")}));
  StorageButton without =
      Press(urnet::SidecarStorageActionGoOnWithout, "storage_move_lost_go_on");
  without.danger = true;
  without.confirm_lines =
      std::vector<SaidLine>{Say("storage_move_lost_title", kTitle, "nas"),
                               Say("storage_move_lost_gone", kCaution, "nas")};
  without.stay_word_id = "storage_move_lost_wait";
  Snapshot lost = Page(urnet::SidecarStorageMoveStepLost,
                       {Say("storage_move_lost_body", kCaution, "nas")}, {without});
  lost.move->done_by_name = "nas";
  add("lost", lost);
  Snapshot turnOn = lost;
  TurnOn studio;
  studio.key = "studio";
  studio.name = "studio";
  studio.heard_at_millis = 1'766'000'000'000;
  TurnOn tablet;
  tablet.key = "tablet";
  tablet.name = "sam-tablet";
  tablet.phone = true;
  TurnOn unnamed;
  unnamed.key = "unnamed";
  turnOn.move->turn_on = std::vector<TurnOn>{studio, tablet, unnamed};
  add("team-lost-turn-on", turnOn);
  Snapshot left = lost;
  Left keyless;
  keyless.key = "01944f2e-7c1a-7b52-9f0e-3a6d1c5b8e27";
  keyless.keyless = true;
  Left broken;
  broken.key = "f3";
  broken.name = "client-site";
  left.move->left = std::vector<Left>{keyless, broken};
  StorageButton again = without;
  again.confirm_lines =
      std::vector<SaidLine>{Say("storage_move_left_ask", kTitle),
                            Say("storage_move_left_body", kCaution, "nas")};
  left.move->buttons = std::vector<StorageButton>{again};
  add("team-lost-left", left);

  Snapshot two = Page(urnet::SidecarStorageMoveStepReview,
                      {Say("storage_move_title", kTitle), Say("storage_move_kept_until", kQuiet)},
                      {start}, 5);
  two.move->grace_ends_at_millis = 1'799'000'000'000;
  two.move->places = std::vector<Place>{nas, cloud};
  add("move-review", two);
  Snapshot settings = Page(urnet::SidecarStorageMoveStepSettings, {}, {}, 5);
  add("move-settings", settings);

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
  add("clash", clash);
  Snapshot none;
  none.read = SampleRead<urnet::SidecarReadState>("empty");
  add("move-none", none);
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
