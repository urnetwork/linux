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
  // one that `ur daemon` of this computer does has no name, and is here
  const bool here = !move.not_here || move.done_by_name.empty();
  const int64_t more = move.waits_for_count - 1;
  const Words words = MoveWaitWords(move.waits_for_id, here, more > 0);
  if (!words.key) return {};
  const char* text = T_(words.key, words.english);
  if (move.waits_for_id == urnet::SidecarStorageMoveWaitsForCredit)
    return Format(text, InSentence(MoneyText(UpToCent(move.need_nano_usd), Money::Balance)));
  if (move.waits_for_id == urnet::SidecarStorageMoveWaitsForSession) {
    const std::string name = TheirDevice(move.waits_for_name);
    return more > 0 ? Format(text, name, CountText(more)) : Format(text, name);
  }
  return Format(text, TheirDevice(move.done_by_name));
}

// Names that people gave, one after the other in a sentence.
std::string NamesText(const std::optional<urnet::StringList>& names) {
  std::string text;
  for (const std::string& name : ValuesOf(names)) {
    if (!text.empty()) text += OwnZero().empty() ? ", " : "\u060C ";
    text += TheirDevice(name);
  }
  return text;
}

// The folder whose changes wait too while the move waits, "" for none.
std::string ClosedText(const Move& move) {
  return move.closed_name.empty()
             ? std::string()
             : Format(T_("storage_move_closed",
                         "Changes to {} wait until then. You can read it."),
                      TheirDevice(move.closed_name));
}

// What it waits for, and what can't be changed until then.
std::string MarkText(const Move& move) {
  const std::string waits = WaitText(move);
  const std::string closed = waits.empty() ? waits : ClosedText(move);
  return closed.empty() ? waits : waits + "\n" + closed;
}

// The folders whose changes wait until all of them has arrived, which is said before the yes,
// "" for none.
std::string WholeArrivalText(const std::optional<urnet::SidecarStorageMoveRepoRowList>& rows) {
  urnet::StringList names;
  for (const Repo& repo : ValuesOf(rows)) {
    if (repo.whole_arrival && !repo.name.empty()) names.push_back(repo.name);
  }
  return names.empty()
             ? std::string()
             : Format(T_("storage_move_whole_arrival",
                         "While these move, you can read them, and changes to them wait until all "
                         "of it has arrived: {}"),
                      NamesText(names));
}

// What can't be brought back once this device has changed over, "" for nothing.
std::string TrashText(const Move& move) {
  const std::string names = NamesText(move.trash_names);
  return names.empty() ? names
                       : Format(T_("storage_move_trash",
                                   "These are still in the trash on this device and can’t be "
                                   "restored once it has changed over: {}. Restore now what you "
                                   "want to keep."),
                                names);
}

// What the person connects again after the move, "" for nothing.
std::string ReconnectText(const Move& move) {
  const std::string names = NamesText(move.reconnect_names);
  return names.empty()
             ? names
             : Format(T_("storage_move_reconnect", "Connect these again afterwards: {}"), names);
}

// Those of them that can't deliver into this device's folders until then, "" for none.
std::string DepositingText(const Move& move) {
  const std::string names = NamesText(move.depositing_names);
  return names.empty()
             ? names
             : Format(T_("storage_move_depositing",
                         "Until you’ve connected them again, these can’t deliver into this "
                         "device’s folders: {}"),
                      names);
}

// Who can read this device's folders once they're there, "" for nobody else.
std::string ReadersText(const Move& move) {
  const std::string names = NamesText(move.reader_names);
  return names.empty()
             ? names
             : Format(T_("storage_move_readers",
                         "By your network’s rules, these can read this device’s folders once "
                         "they’re there: {}"),
                      names);
}

// Whether the first yes to go on without the device was given, and there is something of it
// that can't be kept.
bool NamesLeft(const Move& move) { return !ValuesOf(move.left).empty(); }

// What a folder that can't be kept is called: this device seldom knows its name.
std::string LeftName(const Left& left) {
  return SanitizeExternalDisplayText(left.name.empty() ? left.key : left.name);
}

std::string LeftWhy(const Left& left, const Move& move) {
  return left.keyless ? Format(T_("storage_move_left_keyless", "Only {} can read it"),
                               TheirDevice(move.done_by_name))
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

// Why it can't be moved now, "" where it can.
std::string BlockedText(const Move& move) {
  const bool space = 0 < move.need_byte_count;
  const Words words = MoveBlockedWords(move.blocked_id, IsForPro(move.plan_id), space);
  if (!words.key) return {};
  const char* text = T_(words.key, words.english);
  if (move.blocked_id == urnet::SidecarStorageMoveBlockedRoom)
    return Format(text, SizeInSentence(move.need_byte_count));
  const std::string device = TheirDevice(move.blocked_name);
  return move.blocked_id == urnet::SidecarStorageMoveBlockedDevice && IsForPro(move.plan_id)
             ? Format(text, device,
                      InSentence(T_("storage_move_to_urnetwork", "Move to URnetwork")))
             : Format(text, device);
}

// How long the files take, or that they follow.
std::string FilesText(const Move& move) {
  const bool pro = IsForPro(move.plan_id);
  if (move.remaining_millis <= 0)
    return pro ? T_("storage_move_offer_files_pro",
                    "Your mail, sessions and files follow right after. You can use everything "
                    "meanwhile.")
               : T_("storage_move_offer_files",
                    "Your mail, sessions and files follow after you’ve paid. You can use "
                    "everything meanwhile.");
  return Format(pro ? T_("storage_move_offer_files_time_pro",
                         "Your mail, sessions and files follow right after. It takes about {}, and "
                         "you can use everything meanwhile.")
                    : T_("storage_move_offer_files_time",
                         "Your mail, sessions and files follow after you’ve paid. It takes about "
                         "{}, and you can use everything meanwhile."),
                InSentence(bot::WaitText(std::max<int64_t>(60'000, move.remaining_millis))));
}

// What this device has to do until its storage has moved.
std::string KeepOnText(const Move& move) {
  return move.keep_open ? T_("storage_move_offer_keep_open",
                             "Keep URnetwork open on this device until it’s done. If it closes, it "
                             "goes on when you open it again.")
                        : T_("storage_move_offer_keep_on",
                             "Keep this device on and online until it’s done.");
}

// Whether the yes gives another device full access.
bool LetsIn(const Move& move) {
  const auto& devices = ValuesOf(move.devices);
  return std::any_of(devices.begin(), devices.end(),
                     [](const MoveDevice& device) { return device.lets_in; });
}

// The offer in its own lines, one under the other: what comes when, what it costs, and what
// the yes does to each of the person's devices.
std::vector<std::string> OfferLines(const Move& move, const std::string& whole) {
  std::vector<std::string> lines = {
      T_("storage_move_offer_settings",
         "Your settings and your list of devices move now. It usually takes about a minute. "
         "URnetwork can read the list, but not your settings’ names or texts."),
      FilesText(move), KeepOnText(move)};
  if (0 < move.included_byte_count && !IsForPro(move.plan_id))
    lines.push_back(Format(T_("storage_move_offer_included",
                              "{} of storage with URnetwork is included in your plan."),
                           SizeInSentence(move.included_byte_count)));
  if (0 < move.month_nano_usd)
    lines.push_back(Format(T_("storage_move_offer_cost",
                              "What’s above that is paid from your credit: about {} a month."),
                           InSentence(MoneyText(move.month_nano_usd, Money::Balance))));
  lines.push_back(T_("storage_move_offer_plan_end",
                     "When your plan ends, new mail and files need credit. Without credit, you "
                     "can still read what you’ve stored for 90 days, or for 30 if you ended the "
                     "plan yourself. Then we delete it. We’ll email you first."));
  if (!whole.empty()) lines.push_back(whole);
  const auto& devices = ValuesOf(move.devices);
  for (const MoveDevice& device : devices) {
    if (device.this_device || device.state_id != urnet::SidecarStorageMoveDeviceWaiting) continue;
    lines.push_back(Format(T_("storage_move_offer_follows",
                              "What’s on {0} follows once you open URnetwork there and agree. "
                              "Until then, everything on it goes on working as before. What was "
                              "deleted on {0} in the last 7 days can’t be restored after that."),
                           TheirDevice(device.name)));
  }
  for (const MoveDevice& device : devices) {
    if (!device.lets_in) continue;
    lines.push_back(Format(T_("storage_move_offer_let_in",
                              "{} gets full access: it can then read all your mail, sessions and "
                              "files. To take that back, you remove the device."),
                           TheirDevice(device.name)));
    if (0 < device.paired_at_millis)
      lines.push_back(Format(T_("storage_move_offer_paired", "Paired on {}"),
                             InSentence(DayText(device.paired_at_millis))));
  }
  if (move.needs_second)
    lines.push_back(
        T_("storage_move_offer_second", "Another admin has to approve it too."));
  lines.push_back(T_("storage_move_offer_no_way_back",
                     "The apps can’t move it back to your own devices yet."));
  return lines;
}

// Where the storage is that has to move, "" where the page doesn't say it.
std::string OfferText(const Move& move) {
  const bool there = move.blocked_id == urnet::SidecarStorageMoveBlockedDevice;
  if (!there && !move.blocked_id.empty()) return {};
  const std::string device = TheirDevice(move.blocked_name);
  if (IsForPro(move.plan_id)) {
    if (move.included_byte_count <= 0) return {};
    const std::string included = SizeInSentence(move.included_byte_count);
    return there ? Format(T_("storage_move_offer_there_pro",
                             "Pro includes {0} with URnetwork. Your mail, sessions and files are "
                             "encrypted so that only your devices can read them. They’re on {1} "
                             "now."),
                          included, device)
                 : Format(T_("storage_move_offer_here_pro",
                             "Pro includes {0} with URnetwork. Your mail, sessions and files are "
                             "encrypted so that only your devices can read them. They’re on this "
                             "device now ({1})."),
                          included, SizeInSentence(move.byte_count));
  }
  return there ? Format(T_("storage_move_offer_there",
                           "A Team’s settings, mail, sessions and files are kept with URnetwork. "
                           "Your mail, sessions and files are encrypted so that only your devices "
                           "can read them. They’re on {} now."),
                        device)
               : Format(T_("storage_move_offer_here",
                           "A Team’s settings, mail, sessions and files are kept with URnetwork. "
                           "Your mail, sessions and files are encrypted so that only your devices "
                           "can read them. They’re on this device now ({})."),
                        SizeInSentence(move.byte_count));
}

std::string OfferAct(const Move& move) {
  return IsForPro(move.plan_id) ? T_("storage_move_title", "Move storage")
                                : T_("storage_move_offer_action", "Move and continue");
}

// What a yes sends, and what it doesn't.
std::string OfferEnd(const Move& move) {
  return Format(IsForPro(move.plan_id)
                    ? T_("storage_move_offer_nothing_yet",
                         "Nothing goes to URnetwork until you choose “{}”.")
                    : T_("storage_move_offer_no_charge",
                         "Nothing goes to URnetwork until you choose “{}”, and you pay nothing "
                         "before your settings have arrived. If you stop there, they stay with "
                         "URnetwork, and your mail, sessions and files stay on this device."),
                InSentence(OfferAct(move)));
}

// What the person's yes on their second device does with what is on it.
std::string AskText(const Move& move) {
  if (move.byte_count <= 0) return {};
  return Format(T_("storage_move_ask_body",
                   "What’s on this device ({}) then joins what’s already there, encrypted so that "
                   "only your devices can read it. Your network’s settings count. This device’s "
                   "own rules, tags and groups don’t come over; you can still read them in a "
                   "file."),
                SizeInSentence(move.byte_count));
}

// The move of one storage to our servers for a plan, and no other kind.
bool IsForPlan(const Move& move) { return move.reason_id == "upgrade"; }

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
  const bool failed = step == urnet::SidecarStorageMoveStepFailed;
  if (!move.done_by_name.empty() && (HasMover(step) || (failed && move.not_here))) {
    // what it waits for says enough of a move that stands still
    if (!failed && (IsAway(move) || move.waits_for_id.empty()))
      notes.push_back(Say(MoveDeviceWords(step, !move.not_here, move.done_by_phone, IsAway(move)),
                          TheirDevice(move.done_by_name)));
    if (0 < move.heard_at_millis)
      notes.push_back(Format(T_("storage_move_heard", "Last heard from it: {}"),
                             InSentence(AgoText(move.heard_at_millis))));
  } else if (move.not_here && (HasMover(step) || failed)) {
    notes.push_back(T_("storage_move_not_here", "This move can’t be run from this device"));
  } else if (move.keep_open && IsMoveUnderWay(step)) {
    notes.push_back(T_("storage_export_open_app",
                       "It runs while the app is open, and goes on when you open it again."));
  }
  if (step == urnet::SidecarStorageMoveStepDone && 0 < move.kept_byte_count)
    notes.push_back(Format(T_("storage_move_kept",
                              "Some of it couldn’t be read or compared and stays on this device "
                              "({})."),
                           SizeInSentence(move.kept_byte_count)));
  if (step == urnet::SidecarStorageMoveStepLost && !move.blocked_id.empty())
    notes.push_back(BlockedText(move));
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
// the network, and what only it had is gone. It asks once more where the page names folders
// that can't be kept.
class LostSheet : public LiveSheet {
 public:
  LostSheet(Gtk::Widget& over, const Move& move, std::function<void()> goOn)
      : LiveSheet(over,
                  NamesLeft(move) ? std::string(T_("storage_move_left_ask",
                                                   "Continue without these folders too?"))
                                  : Format(T_("storage_move_lost_title", "Continue without {}?"),
                                           TheirDevice(move.done_by_name)),
                  {}),
        goOn_(std::move(goOn)) {
    if (NamesLeft(move)) {
      TellLeft(move);
    } else {
      TellLost(move);
    }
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
  void TellLost(const Move& move) {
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
  }

  // The folders stand here too, since the sheet covers the page's on a small window.
  void TellLeft(const Move& move) {
    Tell(Format(T_("storage_move_left_body",
                   "Yours go to the trash for 7 days. If you can still turn {} on, do that "
                   "instead, and the move goes on by itself."),
                TheirDevice(move.done_by_name)));
    std::vector<std::string> keys;
    const auto& rows = ValuesOf(move.left);
    for (const Left& left : rows) {
      keys.push_back(left.key);
      told_ += left.key + "\n";
    }
    column().append(left_);
    left_.Show(keys, [&](Row& row, size_t index) {
      row.SetTitle(LeftName(rows[index]));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(LeftWhy(rows[index], move));
    });
  }

  Gtk::Label& Tell(const std::string& text) {
    told_ += text + "\n";
    auto* label = MakeParagraph(text);
    column().append(*label);
    return *label;
  }

  const std::function<void()> goOn_;
  std::string told_;
  KeyedGroup left_;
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
    pauseSession_ =
        MakeButton(ButtonKind::Text, {T_("storage_move_pause_session", "Pause it"), [this] {
                                        const Move* move = this->move();
                                        if (!move) return;
                                        Act([key = move->key](const Controller& c) {
                                          c.pauseSession(key);
                                        });
                                      }});
    addCredit_ = MakeButton(ButtonKind::Text, {T_("compute_add_credit", "Add credit"), [this] {
                                                 this->context().open(Route{"T7"});
                                               }});
    pay_ = MakeButton(ButtonKind::Text, {T_("storage_move_unpaid_action", "Continue to payment"),
                                         [this] { GoToPurchase(); }});
    for (Gtk::Button* button : {pauseSession_, addCredit_, pay_}) {
      button->set_halign(Gtk::Align::START);
      under_.append(*button);
    }
    under_.set_margin_top(8);
    under_.set_margin_bottom(4);
    progressCard_.AddBlock(under_);
    head().AddCard(progressCard_);
    head().AddBlock(removed_);
    head().AddCard(stopped_);
    support_ = MakeSupport();
    head().AddBlock(*support_);
    head().AddCard(trash_);
    head().AddCard(reconnect_);
    head().AddCard(depositing_);
    placesTitle_ = head().AddTitle(T_("storage_move_where", "Where to"));
    head().AddCard(places_);
    head().AddCard(choices_);
    head().AddBlock(notes_);
    turnOnSays_ = MakeParagraph(
        T_("storage_move_turn_on_first",
           "Turn these on first, for a few minutes, or remove those that won’t come back."));
    head().AddBlock(*turnOnSays_);
    head().AddCard(turnOn_);
    // a plan that isn't paid keeps nobody from their own things
    takeOut_ = MakeButton(ButtonKind::Text, {T_("takeout_title", "Take everything out"), [this] {
                                               this->context().open(Route{kTakeout});
                                             }});
    takeOut_->set_halign(Gtk::Align::START);
    head().AddBlock(*takeOut_);
    // where one that won't come back is removed
    others_ = MakeButton(ButtonKind::Text, {T_("other_device_title", "Other devices"), [this] {
                                              this->context().open(Route{"other_devices"});
                                            }});
    others_->set_halign(Gtk::Align::START);
    head().AddBlock(*others_);
    leftTitle_ = head().AddTitle({});
    head().AddCard(left_);
    goOn_ = MakeButton(ButtonKind::Text, {T_("storage_move_lost_go_on", "Continue without it"),
                                          [this] { AskGoOn(); }});
    goOn_->set_halign(Gtk::Align::START);
    head().AddBlock(*goOn_);
    devicesTitle_ = head().AddTitle(T_("storage_move_devices_title", "Your devices"));
    head().AddCard(devices_);
    list().MakeCards([](Row& row, const Repo& repo) {
      const std::string kind = RepoKind(repo.kind_id);
      row.SetTitle(repo.name.empty() ? (kind.empty() ? T_("storage_kind_files", "Files") : kind)
                                     : SanitizeExternalDisplayText(repo.name));
      row.SetNote(JoinFacts({kind, Size(repo.byte_count), SanitizeExternalDisplayText(repo.text)}));
      row.SetValue(RepoState(repo.state_id));
    });
    // each controller is asked once for the plan's move, and not again as the page comes back
    // into sight
    const auto looks = std::make_shared<bool>(false);
    const std::string plan = route().argument;
    Open(
        [looks](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          *looks = true;
          return sidecar.openStorageMoveViewController(api);
        },
        [looks, plan](const Controller& c) {
          if (!std::exchange(*looks, false)) return;
          if (plan == kMoveForTeam) c.lookForTeam();
          if (plan == kMoveForPro) c.lookForPro();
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
    wholeArrival_ = snapshot ? WholeArrivalText(snapshot->rows) : std::string();
    // the rows are the list's
    if (shown_) shown_->rows.reset();
    for (MessageCard* notice : {&notice_, &offerNotice_}) {
      notice->Show(snapshot ? NoticeText(snapshot->notice_id, snapshot->notice_text) : "",
                   Action{T_("dismiss", "Dismiss"),
                          [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
    }
    PasswordRefused(snapshot && snapshot->notice_id == urnet::SidecarStorageNoticeNoUnlock);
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

  // Whether it waits for the person's yes to what this device stores, their second one.
  bool AsksHere() const {
    return At(urnet::SidecarStorageMoveStepAsk) && !move()->not_here;
  }

  // The offer asks for a yes to all of it, so it stands on the page that knows what was read.
  // So does the question on the second device.
  void MakeOffer() {
    column().AddCard(offerNotice_);
    offerSays_ = MakeParagraph({});
    column().AddBlock(*offerSays_);
    column().AddCard(blocked_);
    offerSupport_ = MakeSupport();
    column().AddBlock(*offerSupport_);
    column().AddCard(askTrash_);
    column().AddCard(askReconnect_);
    column().AddCard(askDepositing_);
    column().AddCard(askReaders_);
    column().AddBlock(offerLines_);
    offerEnd_ = MakeParagraph({});
    column().AddBlock(*offerEnd_);
  }

  // The person reads what is filled in there, and sends it or not.
  Gtk::Button* MakeSupport() {
    auto* button =
        MakeButton(ButtonKind::Text, {T_("storage_move_support", "Contact Support"), [this] {
                                        const Move* move = this->move();
                                        if (!move || move->support_id.empty()) return;
                                        support::WriteNext(SupportText(*move));
                                        context().follow(Section::Support, {});
                                      }});
    button->set_halign(Gtk::Align::START);
    return button;
  }

  void ShowOffer() {
    const Move* offer = At(urnet::SidecarStorageMoveStepOffer) ? move() : nullptr;
    const Move* second = AsksHere() ? move() : nullptr;
    ShowBody(offer || second ? nullptr : &list());
    const bool pro = offer && IsForPro(offer->plan_id);
    SetTitle(second   ? T_("storage_move_ask_title", "Move this device’s storage to URnetwork too?")
             : !offer ? T_("storage_move_title", "Move storage")
             : pro    ? T_("storage_move_offer_title_pro", "Move your storage to URnetwork")
                      : T_("storage_move_offer_title", "Your storage moves to URnetwork first"));
    const std::string blocked = offer ? BlockedText(*offer) : std::string();
    const bool whole = offer && blocked.empty();
    SetText(*offerSays_, second  ? AskText(*second)
                         : offer ? OfferText(*offer)
                                 : std::string());
    blocked_.Show(blocked, Action{T_("retry", "Retry"), [this] {
                                    Act([](const Controller& c) { c.refresh(); });
                                  }});
    SetLines(offerLines_, offerShown_, whole    ? OfferLines(*offer, wholeArrival_)
                                       : second ? AskLines(*second)
                                                : std::vector<std::string>{});
    SetText(*offerEnd_, whole ? OfferEnd(*offer) : std::string());
    for (Gtk::Button* button : {offerSupport_, support_})
      button->set_visible(move() && !move()->support_id.empty());
    askTrash_.Show(second ? TrashText(*second) : std::string());
    askReconnect_.Show(second ? ReconnectText(*second) : std::string());
    askDepositing_.Show(second ? DepositingText(*second) : std::string());
    askReaders_.Show(second ? ReadersText(*second) : std::string());
    SetFootRequest(whole && offer->can_start ? "offer " + std::to_string(offer->plan_version)
                   : second && second->can_start
                       ? "ask " + std::to_string(second->plan_version)
                       : std::string());
  }

  std::vector<std::string> AskLines(const Move& second) const {
    std::vector<std::string> lines = {KeepOnText(second)};
    if (!wholeArrival_.empty()) lines.push_back(wholeArrival_);
    return lines;
  }

  static void SetText(Gtk::Label& label, const std::string& text) {
    label.set_text(text);
    label.set_visible(!text.empty());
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
    std::string of = std::to_string(move.plan_version) + "/" +
                     std::to_string(move.heard_at_millis) +
                     (move.lost_changes ? "/changes/" : "//") + move.done_by_name;
    for (const Left& left : ValuesOf(move.left)) of += "/" + left.key;
    return of;
  }
  void ShowLost() {
    const bool can = At(urnet::SidecarStorageMoveStepLost) && move()->blocked_id.empty();
    ShowTurnOn(can);
    ShowLeft(can);
    goOn_->set_visible(can);
    SetButtonBusy(*goOn_, shown_ && shown_->act_id == urnet::SidecarStorageMoveActGoOnWithout);
    AsksPassword((move() && (can || move()->can_start) &&
                  NeedsPassword(move()->step_id, LetsIn(*move()))) ||
                 (shown_ && shown_->notice_id == urnet::SidecarStorageNoticeNoUnlock));
    // it asked about something that isn't so any more, or it was answered
    if (lost_ && (!can || LostOf(*move()) != lostOf_ || !lost_->get_visible())) lost_.reset();
  }

  // The devices that have to be on before anybody can say what is lost, over the button that
  // asks anew.
  void ShowTurnOn(bool can) {
    static const std::vector<TurnOn> kNone;
    const Move* move = this->move();
    const auto& rows = can ? ValuesOf(move->turn_on) : kNone;
    std::vector<std::string> keys;
    for (const TurnOn& device : rows) keys.push_back(device.key);
    if (drawn_ && !keys.empty() && !turnOnSays_->get_visible())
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

  // What of that device can't be kept, over the button that asks once more.
  void ShowLeft(bool can) {
    static const std::vector<Left> kNone;
    const Move* move = this->move();
    const auto& rows = can ? ValuesOf(move->left) : kNone;
    std::vector<std::string> keys;
    for (const Left& left : rows) keys.push_back(left.key);
    const std::string title =
        keys.empty() ? std::string()
                     : Format(T_("storage_move_left_title", "These folders from {} can’t be kept"),
                              TheirDevice(move->done_by_name));
    if (drawn_ && !title.empty() && leftTitle_->get_text().raw() != title) Announce(*this, title);
    SetText(*leftTitle_, title);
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
    takeOut_->set_visible(move &&
                          move->waits_for_id == urnet::SidecarStorageMoveWaitsForPayment);
    ShowNames();
    ShowRemoved();
    ShowDevices();
    ShowAct();
    KeepAwake();
  }

  // What can't be brought back once this device has changed over, and what the person
  // connects again afterwards.
  void ShowNames() {
    const Move* move = this->move();
    const bool before =
        At(urnet::SidecarStorageMoveStepMoving) &&
        (move->phase_id == urnet::SidecarStorageMovePhaseWait ||
         move->phase_id == urnet::SidecarStorageMovePhaseFiles);
    trash_.Show(before ? TrashText(*move) : std::string());
    const bool after = before || At(urnet::SidecarStorageMoveStepDone);
    reconnect_.Show(after ? ReconnectText(*move) : std::string());
    depositing_.Show(after ? DepositingText(*move) : std::string());
  }

  // A device that was removed on this one and still stands in the network's list: neither
  // answer is the one to expect.
  void ShowRemoved() {
    const Move* move = this->move();
    const bool asks = move && !move->not_here && !At(urnet::SidecarStorageMoveStepOffer) &&
                      move->waits_for_id == urnet::SidecarStorageMoveWaitsForRemovedDevice;
    const std::string of = asks ? move->key + "/" + move->waits_for_name : std::string();
    removed_.set_visible(asks);
    removed_.set_sensitive(Idle());
    if (of == removedOf_) return;
    removedOf_ = of;
    while (auto* child = removed_.get_first_child()) removed_.remove(*child);
    if (!asks) return;
    const std::string device = TheirDevice(move->waits_for_name);
    AttentionParts parts;
    parts.title = Format(T_("storage_move_removed_title", "{} is still in your network"), device);
    parts.text = Format(T_("storage_move_removed_body",
                           "You removed {} on this device, but it’s still in your network’s list. "
                           "Should it leave your network too?"),
                        device);
    removed_.append(*MakeAttention(parts));
    auto* answers = Gtk::make_managed<WrapBox>();
    const auto answer = [&](const char* words, bool remove) {
      auto* button = MakeButton(ButtonKind::Secondary, {words, [this, key = move->key, remove] {
                                                          Act([key, remove](const Controller& c) {
                                                            c.answerRemovedDevice(key, remove);
                                                          });
                                                        }});
      WrapButton(*button);
      answers->Append(*button);
    };
    answer(T_("storage_move_removed_remove", "Remove it"), true);
    answer(T_("storage_move_removed_keep", "Keep it in the network"), false);
    removed_.append(*answers);
    if (drawn_) Announce(*this, parts.title);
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
        // it says no number: about a minute, or what it waits for
        mark = MarkText(*move);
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
        mark = MarkText(*move);
        // this device's part waits until the first one's has moved
        if (mark.empty() && move->phase_id == urnet::SidecarStorageMovePhaseWait)
          mark = PhaseText(*move);
        progress_.Show(bar, moved, mark.empty() ? Doing(*move) : std::string());
      } else if (move->step_id == urnet::SidecarStorageMoveStepLost) {
        progress_.Show(bar, moved);
      } else if (move->step_id == urnet::SidecarStorageMoveStepPaused ||
                 !IsMoveStep(move->step_id)) {
        progress_.Show(bar, JoinFacts({T_("burner_paused", "Paused"), moved}));
      } else if (move->step_id == urnet::SidecarStorageMoveStepFailed) {
        progress_.Show(bar, moved);
        stopped = StoppedText(*move);
      } else if (move->step_id == urnet::SidecarStorageMoveStepDone) {
        progress_.Show(ProgressOfCount(1, 0, 1), MovedWords(*move));
      } else {
        progress = false;
        facts = PlanFacts(*move);
      }
    }
    facts_.Show(facts);
    progress_.set_visible(!At(urnet::SidecarStorageMoveStepUnpaid) &&
                          (!At(urnet::SidecarStorageMoveStepAccount) || mark.empty()));
    ShowMark(dot, mark);
    const std::string waits = move && IsMoveUnderWay(move->step_id) ? move->waits_for_id : "";
    const bool here = move && !move->not_here;
    pauseSession_->set_visible(here && waits == urnet::SidecarStorageMoveWaitsForSession);
    SetButtonBusy(*pauseSession_,
                  shown_ && shown_->act_id == urnet::SidecarStorageMoveActPauseSession);
    addCredit_->set_visible(here && waits == urnet::SidecarStorageMoveWaitsForCredit);
    pay_->set_visible(waits == urnet::SidecarStorageMoveWaitsForPayment);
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

  // Why it stopped. The server's words are English, and what a plan's move says is known by
  // its id; what hasn't moved goes on working where it is.
  static std::string StoppedText(const Move& move) {
    const Words why = MoveFailedWords(move.error_id);
    if (!IsForPlan(move)) return move.error_text.empty() ? T_(why.key, why.english)
                                                         : move.error_text;
    if (!move.not_here || move.done_by_name.empty())
      return T_(why.key, why.english) + std::string("\n") +
             T_("storage_move_still_works",
                "What hasn’t moved yet stays on this device and works as before.");
    const std::string device = TheirDevice(move.done_by_name);
    return Say(MoveDeviceWords(move.step_id, false, move.done_by_phone, false), device) + "\n" +
           Format(T_("storage_move_still_works_there",
                     "What hasn’t moved yet stays on {} and works as before."),
                  device);
  }

  static std::string PhaseText(const Move& move) {
    const Words words = MovePhaseWords(move.phase_id);
    return words.key ? T_(words.key, words.english) : std::string();
  }

  static std::string Doing(const Move& move) {
    if (!IsAway(move) && move.waits_for_id.empty()) {
      if (std::string phase = PhaseText(move); !phase.empty()) return phase;
    }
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

  // The yes to all that the page says, and the way out of it.
  void ShowYes(const Move& move, const std::string& words) {
    Action agrees{words, [this, version = move.plan_version,
                          asks = NeedsPassword(move.step_id, LetsIn(move))] {
                    if (!asks || CanAskPassword())
                      Act([version](const Controller& c) { c.startMove(version, ""); });
                  }};
    agrees.approves = true;
    ShowFoot({{ButtonKind::Secondary, {T_("not_now", "Not now"), [this] { Leave(); }}},
              {ButtonKind::Primary, agrees, !Idle()}});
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
      ShowYes(*move, OfferAct(*move));
    } else if (AsksHere()) {
      if (move->can_start)
        ShowYes(*move, T_("storage_move_ask_action", "Move this device’s storage"));
      else
        ShowFoot({});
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
  Gtk::Button* pauseSession_ = nullptr;
  Gtk::Button* addCredit_ = nullptr;
  Gtk::Button* pay_ = nullptr;
  Gtk::Box removed_{Gtk::Orientation::VERTICAL, kGapTight};
  std::string removedOf_;
  MessageCard stopped_;
  Gtk::Button* support_ = nullptr;
  MessageCard trash_;
  MessageCard reconnect_;
  MessageCard depositing_;
  Gtk::Label* devicesTitle_ = nullptr;
  KeyedGroup devices_;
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
  std::string wholeArrival_;  // the folders that can't be changed while they move
  Gtk::Label* offerEnd_ = nullptr;
  Gtk::Button* offerSupport_ = nullptr;
  MessageCard askTrash_;
  MessageCard askReconnect_;
  MessageCard askDepositing_;
  MessageCard askReaders_;

  Gtk::Label* turnOnSays_ = nullptr;
  Gtk::Button* others_ = nullptr;
  Gtk::Button* takeOut_ = nullptr;
  KeyedGroup turnOn_;
  Gtk::Label* leftTitle_ = nullptr;
  KeyedGroup left_;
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

// This computer, a phone with a storage of its own, and one that gets full access.
urnet::SidecarStorageMoveDeviceRowList DevicesSample() {
  MoveDevice here;
  here.key = "this";
  here.this_device = true;
  here.byte_count = 12'400'000'000;
  here.moved_byte_count = 4'100'000'000;
  MoveDevice phone;
  phone.key = "phone";
  phone.name = "sam-phone";
  phone.phone = true;
  phone.state_id = urnet::SidecarStorageMoveDeviceWaiting;
  phone.waits_for_id = urnet::SidecarStorageMoveWaitsForDevice;
  phone.lets_in = true;
  phone.paired_at_millis = 1'766'000'000'000;
  return {here, phone};
}

void AddTeamPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview("storage-team-" + name,
                     {Section::Account, {}, MakesSample<StorageMoveScreen>(sample)});
  };
  Snapshot offer = TeamSample(urnet::SidecarStorageMoveStepOffer, 0);
  offer.move->can_start = true;
  offer.move->plan_id = urnet::SidecarStorageMovePlanTeam;
  offer.move->included_byte_count = 50'000'000'000;
  offer.move->month_nano_usd = 620'000'000;
  add("offer", offer);
  Snapshot more = offer;
  more.move->devices = DevicesSample();
  more.move->needs_second = true;
  add("offer-devices", more);
  Snapshot pro = more;
  pro.move->plan_id = urnet::SidecarStorageMovePlanPro;
  pro.move->included_byte_count = 10'000'000'000;
  add("offer-pro", pro);
  pro.move->can_start = false;
  pro.move->blocked_id = urnet::SidecarStorageMoveBlockedDevice;
  pro.move->blocked_name = "sam-phone";
  add("offer-pro-device", pro);
  offer.move->month_nano_usd = offer.move->remaining_millis = 0;
  offer.move->keep_open = false;
  add("offer-plain", offer);
  offer.move->can_start = false;
  for (const char* blocked :
       {urnet::SidecarStorageMoveBlockedDevice, urnet::SidecarStorageMoveBlockedOwner,
        urnet::SidecarStorageMoveBlockedUpdate, urnet::SidecarStorageMoveBlockedBusy,
        urnet::SidecarStorageMoveBlockedConnection, urnet::SidecarStorageMoveBlockedServer,
        urnet::SidecarStorageMoveBlockedLetIn, urnet::SidecarStorageMoveBlockedRepoAdmin,
        urnet::SidecarStorageMoveBlockedRoom, urnet::SidecarStorageMoveBlockedRefused}) {
    offer.move->blocked_id = blocked;
    offer.move->blocked_name = "sam-phone";
    offer.move->need_byte_count = 2'400'000'000;
    offer.move->support_id =
        blocked == std::string(urnet::SidecarStorageMoveBlockedRefused) ? "refused" : "";
    add(std::string("offer-") + blocked, offer);
  }
  add("account", TeamSample(urnet::SidecarStorageMoveStepAccount));
  add("unpaid", TeamSample(urnet::SidecarStorageMoveStepUnpaid));
  add("unpaid-there", ElsewhereSample(urnet::SidecarStorageMoveStepUnpaid, true));
  Snapshot moving = TeamSample(urnet::SidecarStorageMoveStepMoving);
  moving.move->can_pause = true;
  moving.move->now_repo_name = "limiter-fix";
  add("moving", moving);
  Snapshot both = moving;
  both.move->devices = DevicesSample();
  both.move->devices->front().state_id = urnet::SidecarStorageMoveDeviceMoving;
  both.move->trash_names = urnet::StringList{"old-site", "notes"};
  both.move->reconnect_names = urnet::StringList{"claude", "build-server"};
  for (const char* phase :
       {urnet::SidecarStorageMovePhaseWait, urnet::SidecarStorageMovePhaseFiles,
        urnet::SidecarStorageMovePhaseSwitch, urnet::SidecarStorageMovePhaseTogether}) {
    both.move->phase_id = phase;
    add(std::string("phase-") + phase, both);
  }
  moving.move->need_nano_usd = 1'234'567'890;
  moving.move->waits_for_name = "limiter-fix";
  moving.move->waits_for_count = 3;
  for (const char* waits :
       {urnet::SidecarStorageMoveWaitsForConnection, urnet::SidecarStorageMoveWaitsForRoom,
        urnet::SidecarStorageMoveWaitsForServer, urnet::SidecarStorageMoveWaitsForCredit,
        urnet::SidecarStorageMoveWaitsForPayment, urnet::SidecarStorageMoveWaitsForApproval,
        urnet::SidecarStorageMoveWaitsForSession,
        urnet::SidecarStorageMoveWaitsForRemovedDevice}) {
    moving.move->waits_for_id = waits;
    moving.move->support_id =
        waits == std::string(urnet::SidecarStorageMoveWaitsForServer) ? "server" : "";
    add(std::string("moving-") + waits, moving);
  }
  Snapshot full = ElsewhereSample(urnet::SidecarStorageMoveStepMoving, true);
  full.move->waits_for_id = urnet::SidecarStorageMoveWaitsForRoom;
  add("there-room", full);
  add("there-paused", ElsewhereSample(urnet::SidecarStorageMoveStepPaused, true));
  Snapshot stopped = ElsewhereSample(urnet::SidecarStorageMoveStepFailed, true);
  stopped.move->support_id = "failed";
  add("there-failed", stopped);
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
  const auto addQuestion = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview("storage-team-" + name,
                     {Section::Account, {}, [sample](const ScreenContext& context) -> Screen* {
                        auto* screen = Gtk::make_managed<StorageMoveScreen>(context);
                        screen->ShowSample(sample);
                        Glib::signal_idle().connect_once([alive = screen->alive(), screen] {
                          if (!alive.expired()) screen->ShowQuestionSample();
                        });
                        return screen;
                      }});
  };
  addQuestion("lost-question", lost);
  Snapshot left = lost;
  left.move->plan_version += 1;
  left.move->left = urnet::SidecarStorageMoveLeftRowList{
      Left{"01944f2e-7c1a-7b52-9f0e-3a6d1c5b8e27", "", true},
      Left{"01944f2e-7c1a-7b52-9f0e-3a6d1c5b8e28", "holiday-plans", false}};
  add("lost-left", left);
  addQuestion("lost-left-question", left);
  Snapshot turnOn = lost;
  turnOn.move->plan_version += 1;
  TurnOn nas{"nas", "nas"};
  nas.heard_at_millis = 1'766'000'000'000;
  TurnOn tablet{"tablet", "sam-tablet"};
  tablet.phone = true;
  turnOn.move->turn_on =
      urnet::SidecarStorageMoveTurnOnRowList{nas, tablet, TurnOn{"unknown", ""}};
  add("lost-turn-on", turnOn);
  lost.move->blocked_id = urnet::SidecarStorageMoveBlockedOwner;
  add("lost-owner", lost);
  Snapshot failed = TeamSample(urnet::SidecarStorageMoveStepFailed);
  failed.move->can_resume = true;
  failed.move->error_text = "no space left on device";
  failed.move->support_id = "failed";
  const std::pair<const char*, const char*> errors[] = {
      {"failed", ""}, {"failed-room", "STORAGE_NO_ROOM"}, {"failed-refused", "STORAGE_REFUSED"}};
  for (const auto& [name, error] : errors) {
    failed.move->error_id = error;
    add(name, failed);
  }
  // the person's second device, before their yes on it
  Snapshot ask = TeamSample(urnet::SidecarStorageMoveStepAsk, 0);
  ask.move->can_start = true;
  add("ask", ask);
  ask.move->trash_names = urnet::StringList{"old-site", "notes"};
  ask.move->reconnect_names = urnet::StringList{"claude", "build-server"};
  ask.move->keep_open = false;
  add("ask-names", ask);
  ask.move->depositing_names = urnet::StringList{"build-server"};
  ask.move->reader_names = urnet::StringList{"claude", "sam-desktop"};
  add("ask-readers", ask);
  Snapshot whole = TeamSample(urnet::SidecarStorageMoveStepAsk);
  whole.move->can_start = true;
  whole.rows->front().whole_arrival = true;
  add("ask-whole", whole);
  Snapshot closed = TeamSample(urnet::SidecarStorageMoveStepMoving);
  closed.move->waits_for_id = urnet::SidecarStorageMoveWaitsForServer;
  closed.move->closed_name = "limiter-fix";
  add("moving-closed", closed);
  Snapshot done = TeamSample(urnet::SidecarStorageMoveStepDone);
  done.move->devices = DevicesSample();
  done.move->devices->front().state_id = urnet::SidecarStorageMoveDeviceMoved;
  done.move->reconnect_names = urnet::StringList{"claude", "build-server"};
  done.move->kept_byte_count = 1'200'000;
  add("done", done);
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
