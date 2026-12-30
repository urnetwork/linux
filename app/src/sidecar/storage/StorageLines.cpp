// SPDX-License-Identifier: MPL-2.0
#include "sidecar/storage/StorageLines.hpp"

#include <algorithm>
#include <string_view>

#include "I18n.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/storage/Storage.hpp"
#include "sidecar/storage/StorageBrought.hpp"
#include "sidecar/storage/StorageWords.hpp"

namespace urnw::sidecar::storage {
namespace {

// The shared words by their key: the English, its plural where it counts, and which field of
// the line each place in the text takes, in their order:
// B size, T total, C count, N name, S names, D duration, Y day, W time, U money, K button,
// P where it goes, F where it comes from.
struct LineWords {
  const char* key;
  const char* one;
  const char* other;
  const char* places;
};
constexpr LineWords kWords[] = {
    {"account_compute_balance",
     "Compute balance",
     nullptr, ""},
    {"cancel",
     "Cancel",
     nullptr, ""},
    {"done",
     "Done",
     nullptr, ""},
    {"enclave_reopen_unlock",
     "Unlock",
     nullptr, ""},
    {"not_now",
     "Not now",
     nullptr, ""},
    {"other_device_signs_out",
     "It’s also signed out of URnetwork. Its VPN and providing stop until you sign in there "
     "again.",
     nullptr, ""},
    {"other_device_signs_out_unless",
     "It’s also signed out of URnetwork, unless you’ve set up Sidecar there again. Its VPN and "
     "providing then stop until you sign in there again.",
     nullptr, ""},
    {"plan",
     "Plan",
     nullptr, ""},
    {"refresh",
     "Refresh",
     nullptr, ""},
    {"retry",
     "Retry",
     nullptr, ""},
    {"storage_copy_title",
     "Full copies",
     nullptr, ""},
    {"storage_device_blocked_away",
     "{} isn’t online. Open URnetwork there, then try again.",
     nullptr, "N"},
    {"storage_device_blocked_none",
     "None of your other devices can hold your storage. Add a phone or a computer first.",
     nullptr, ""},
    {"storage_device_choose",
     "Choose the device that will hold your storage.",
     nullptr, ""},
    {"storage_device_offer_admin",
     "{} will also be able to manage what your other devices made, and your Team’s mail settings "
     "if nobody else can anymore. That stays so after the move.",
     nullptr, "N"},
    {"storage_device_offer_enclave",
     "{} then holds it, encrypted so that only your devices can read it. Before you delete that "
     "cloud computer or stop paying for it, move the storage away, or everything that’s only "
     "there is lost.",
     nullptr, "N"},
    {"storage_device_offer_enclave_add_device",
     "Add a second device",
     nullptr, ""},
    {"storage_device_offer_enclave_ends",
     "{0} can hold your storage only until {1}. Move your storage out by then, or it’s lost for "
     "good.",
     nullptr, "NY"},
    {"storage_device_offer_enclave_ends_title",
     "Your storage has to leave again by {}",
     nullptr, "Y"},
    {"storage_device_offer_enclave_keep_on",
     "Keep URnetwork open on the device that has your storage now, until it has moved.",
     nullptr, ""},
    {"storage_device_offer_enclave_locks",
     "Your cloud provider can restart {} at any time. Your storage then stays locked until you "
     "unlock it.",
     nullptr, "N"},
    {"storage_device_offer_enclave_restart",
     "{} restarts once first, to show that your storage opens there again. That takes a few "
     "minutes, and then you unlock it on one of your devices.",
     nullptr, "N"},
    {"storage_device_offer_enclave_two_devices",
     "After a restart, only one of your own devices can unlock it. If you lose your only device, "
     "everything on it is lost, and a recovery code doesn’t help. Add a second device or export "
     "a copy first.",
     nullptr, ""},
    {"storage_device_offer_one_copy",
     "From then on {} alone holds it. If it breaks or gets lost, everything that’s only there is "
     "lost too.",
     nullptr, "N"},
    {"storage_device_offer_reach",
     "Your other devices can open it while {} is on and online.",
     nullptr, "N"},
    {"storage_device_offer_reach_phone",
     "Your other devices can open it only while URnetwork is open on {}.",
     nullptr, "N"},
    {"storage_device_offer_servers",
     "From here they go on to URnetwork by themselves, if you have a plan with storage. Without "
     "one they stay on this device.",
     nullptr, ""},
    {"storage_device_offer_size",
     "Your settings, mail, sessions and files move to {0} ({1}).",
     nullptr, "NB"},
    {"storage_device_row",
     "Move to another device",
     nullptr, ""},
    {"storage_device_wait",
     "{} isn’t online. Open URnetwork there, and the move goes on.",
     nullptr, "N"},
    {"storage_end_days",
     "{} day left",
     "{} days left", "C"},
    {"storage_end_deleted",
     "What was stored with URnetwork has been deleted.",
     nullptr, ""},
    {"storage_end_held",
     "URnetwork still has what you stored. No day is set for deleting it, and we’ll email you "
     "before one is.",
     nullptr, ""},
    {"storage_end_kept", "URnetwork keeps what you stored until {}. Then it’s deleted for good.",
     nullptr, "Y"},
    {"storage_end_moving",
     "Your storage is moving to a device of yours. Nothing is deleted meanwhile.",
     nullptr, ""},
    {"storage_end_read_only",
     "You can still read everything. New mail and files need a plan or credit.",
     nullptr, ""},
    {"storage_end_renew",
     "Choose a plan",
     nullptr, ""},
    {"storage_end_title",
     "Your plan has ended",
     nullptr, ""},
    {"storage_end_today",
     "The last day has come. URnetwork can delete what you stored at any moment.",
     nullptr, ""},
    {"storage_end_what",
     "That’s your files and mail, your agents’ sessions and notes, and the passwords and keys you "
     "saved. Your account, devices and settings stay.",
     nullptr, ""},
    {"storage_export_open_app",
     "It runs while the app is open, and goes on when you open it again.",
     nullptr, ""},
    {"storage_home_blocked_device",
     "Open URnetwork on the phone or computer that should hold your storage, and move it there.",
     nullptr, ""},
    {"storage_home_blocked_plan",
     "Your plan keeps its storage with URnetwork. Once the plan has ended, you can move it to a "
     "device of yours.",
     nullptr, ""},
    {"storage_home_done",
     "Your storage is on this device now.",
     nullptr, ""},
    {"storage_home_done_there",
     "Your storage is on {} now.",
     nullptr, "N"},
    {"storage_home_offer_admin",
     "This device will also be able to manage what your other devices made, and your Team’s mail "
     "settings if nobody else can anymore. That stays so after the move.",
     nullptr, ""},
    {"storage_home_offer_one_copy",
     "From then on this device alone holds it. If it breaks or gets lost, everything that’s only "
     "there is lost too.",
     nullptr, ""},
    {"storage_home_offer_proof",
     "The copy where it is now is deleted only once the new one was read back whole and both are "
     "the same.",
     nullptr, ""},
    {"storage_home_offer_reach",
     "Your other devices can open it while this device is on and online.",
     nullptr, ""},
    {"storage_home_offer_reach_phone",
     "Your other devices can open it only while URnetwork is open on this phone.",
     nullptr, ""},
    {"storage_home_offer_size",
     "Your settings, mail, sessions and files come to this device ({}).",
     nullptr, "B"},
    {"storage_home_offer_time",
     "It takes about {}, and you can use everything meanwhile. Near the end, changes wait until "
     "it’s done.",
     nullptr, "D"},
    {"storage_home_row",
     "Move to this device",
     nullptr, ""},
    {"storage_home_second_copy",
     "Keep a second copy: export it to a drive, or turn on full copies on another of your "
     "devices.",
     nullptr, ""},
    {"storage_home_second_export",
     "Export a copy",
     nullptr, ""},
    {"storage_home_second_title",
     "Make a second copy",
     nullptr, ""},
    {"storage_move_account",
     "Moving your settings and your list of devices",
     nullptr, ""},
    {"storage_move_ask_action",
     "Move this device’s storage",
     nullptr, ""},
    {"storage_move_ask_body",
     "What’s on this device ({}) then joins what’s already there, encrypted so that only your "
     "devices can read it. Your network’s settings count. This device’s own rules, tags and "
     "groups don’t come over; you can still read them in a file.",
     nullptr, "B"},
    {"storage_move_ask_title",
     "Move this device’s storage to URnetwork too?",
     nullptr, ""},
    {"storage_move_blocked_busy",
     "Another move isn’t finished yet. Finish it first.",
     nullptr, ""},
    {"storage_move_blocked_device",
     "Only {} can move it. Open URnetwork there and choose Team again.",
     nullptr, "N"},
    {"storage_move_blocked_device_pro",
     "Only {0} can move it. Open URnetwork there and choose “{1}” under Storage.",
     nullptr, "NK"},
    {"storage_move_blocked_let_in",
     "Let {} into your network first, or remove it.",
     nullptr, "N"},
    {"storage_move_blocked_owner",
     "Only an Owner of this network can move its storage.",
     nullptr, ""},
    {"storage_move_blocked_refused",
     "URnetwork can’t take this storage over. Nothing is lost, and it stays where it is.",
     nullptr, ""},
    {"storage_move_blocked_room",
     "Free up {} on this device first. The move needs the space for a short time.",
     nullptr, "B"},
    {"storage_move_blocked_update",
     "Update URnetwork on {} first.",
     nullptr, "N"},
    {"storage_move_cancel",
     "Cancel the move",
     nullptr, ""},
    {"storage_move_cancel_body",
     "Your storage stays where it is. What was copied for the move is deleted again.",
     nullptr, ""},
    {"storage_move_cancel_title",
     "Cancel the move?",
     nullptr, ""},
    {"storage_move_changing_over",
     "Changing over. What you write now is saved on your devices and sent afterwards.",
     nullptr, ""},
    {"storage_move_checking",
     "Checking that nothing is missing",
     nullptr, ""},
    {"storage_move_clearing",
     "Deleting the old copy",
     nullptr, ""},
    {"storage_move_closed",
     "Changes to {} wait until then. You can read it.",
     nullptr, "N"},
    {"storage_move_copying",
     "Copying everything",
     nullptr, ""},
    {"storage_move_depositing",
     "Until you’ve connected them again, these can’t deliver into this device’s folders: {}",
     nullptr, "S"},
    {"storage_move_device_progress",
     "{0} of {1}",
     nullptr, "BT"},
    {"storage_move_done",
     "Moved {0} to {1}",
     nullptr, "BP"},
    {"storage_move_done_by",
     "{} does the moving. You can close this.",
     nullptr, "N"},
    {"storage_move_done_by_phone",
     "{} does the moving. Keep URnetwork open there.",
     nullptr, "N"},
    {"storage_move_done_here",
     "Moved {} to this device",
     nullptr, "B"},
    {"storage_move_enclave_back",
     "The move was taken back. Your storage is where it was.",
     nullptr, ""},
    {"storage_move_enclave_gone",
     "{} was deleted before your storage was there. Your storage is where it was, and nothing is "
     "lost.",
     nullptr, "N"},
    {"storage_move_enclave_unconfirmed",
     "{} didn’t open your storage again after its restart. Your storage is where it was, and "
     "nothing is lost.",
     nullptr, "N"},
    {"storage_move_freeing",
     "Freeing {0} on {1}",
     nullptr, "NF"},
    {"storage_move_freeing_here",
     "Freeing {} on this device",
     nullptr, "N"},
    {"storage_move_heard",
     "Last heard from it: {}",
     nullptr, "W"},
    {"storage_move_kept",
     "Some of it couldn’t be read or compared and stays on this device ({}).",
     nullptr, "B"},
    {"storage_move_kept_until",
     "Everything stays where it is until it’s checked where it goes.",
     nullptr, ""},
    {"storage_move_left_ask",
     "Continue without these folders too?",
     nullptr, ""},
    {"storage_move_left_body",
     "Yours go to the trash for 7 days. If you can still turn {} on, do that instead, and the "
     "move goes on by itself.",
     nullptr, "N"},
    {"storage_move_listed_first",
     "What moves is listed first. If something needs a look, you’re asked before anything moves.",
     nullptr, ""},
    {"storage_move_lost_body",
     "The move stopped halfway, and {0} hasn’t answered since {1}. Only continue if it’s lost or "
     "won’t be used again. It will be removed from your network.",
     nullptr, "NW"},
    {"storage_move_lost_changes",
     "Changes made after {} could be missing too: people or devices you added or removed, and "
     "settings. Your other devices bring back what they have seen, so keep them on until this is "
     "done. Afterwards, check your list of devices and people.",
     nullptr, "W"},
    {"storage_move_lost_go_on",
     "Continue without it",
     nullptr, ""},
    {"storage_move_lost_gone",
     "What was only on {} is gone: mail, sessions and files that no other device of yours has.",
     nullptr, "N"},
    {"storage_move_lost_title",
     "Continue without {}?",
     nullptr, "N"},
    {"storage_move_lost_wait",
     "Keep waiting",
     nullptr, ""},
    {"storage_move_no_room",
     "There isn’t enough room where it goes",
     nullptr, ""},
    {"storage_move_now",
     "Moving {}",
     nullptr, "N"},
    {"storage_move_offer_action",
     "Move and continue",
     nullptr, ""},
    {"storage_move_offer_cost",
     "What’s above that is paid from your credit: about {} a month.",
     nullptr, "U"},
    {"storage_move_offer_files",
     "Your mail, sessions and files follow after you’ve paid. You can use everything meanwhile.",
     nullptr, ""},
    {"storage_move_offer_files_pro",
     "Your mail, sessions and files follow right after. You can use everything meanwhile.",
     nullptr, ""},
    {"storage_move_offer_files_time",
     "Your mail, sessions and files follow after you’ve paid. It takes about {}, and you can use "
     "everything meanwhile.",
     nullptr, "D"},
    {"storage_move_offer_files_time_pro",
     "Your mail, sessions and files follow right after. It takes about {}, and you can use "
     "everything meanwhile.",
     nullptr, "D"},
    {"storage_move_offer_follows",
     "What’s on {0} follows once you open URnetwork there and agree. Until then, everything on it "
     "goes on working as before. What was deleted on {0} in the last 7 days can’t be restored "
     "after that.",
     nullptr, "N"},
    {"storage_move_offer_here",
     "A Team’s settings, mail, sessions and files are kept with URnetwork. Your mail, sessions "
     "and files are encrypted so that only your devices can read them. They’re on this device "
     "now ({}).",
     nullptr, "B"},
    {"storage_move_offer_here_pro",
     "Pro includes {0} with URnetwork. Your mail, sessions and files are encrypted so that only "
     "your devices can read them. They’re on this device now ({1}).",
     nullptr, "TB"},
    {"storage_move_offer_included",
     "{} of storage with URnetwork is included in your plan.",
     nullptr, "T"},
    {"storage_move_offer_keep_on",
     "Keep this device on and online until it’s done.",
     nullptr, ""},
    {"storage_move_offer_keep_open",
     "Keep URnetwork open on this device until it’s done. If it closes, it goes on when you open "
     "it again.",
     nullptr, ""},
    {"storage_move_offer_let_in",
     "{} gets full access: it can then read all your mail, sessions and files. To take that "
     "back, you remove the device.",
     nullptr, "N"},
    {"storage_move_offer_no_charge",
     "Nothing goes to URnetwork until you choose “{}”, and you pay nothing before your settings "
     "have arrived. If you stop there, they stay with URnetwork, and your mail, sessions and "
     "files stay on this device.",
     nullptr, "K"},
    {"storage_move_offer_nothing_yet",
     "Nothing goes to URnetwork until you choose “{}”.",
     nullptr, "K"},
    {"storage_move_offer_paired",
     "Paired on {}",
     nullptr, "W"},
    {"storage_move_offer_plan_end",
     "When your plan ends, new mail and files need credit. Without credit, you can still read "
     "what you’ve stored for 90 days, or for 30 if you ended the plan yourself. Then we delete "
     "it. We’ll email you first.",
     nullptr, ""},
    {"storage_move_offer_second",
     "Another admin has to approve it too.",
     nullptr, ""},
    {"storage_move_offer_settings",
     "Your settings and your list of devices move now. It usually takes about a minute. "
     "URnetwork can read the list, but not your settings’ names or texts.",
     nullptr, ""},
    {"storage_move_offer_there",
     "A Team’s settings, mail, sessions and files are kept with URnetwork. Your mail, sessions "
     "and files are encrypted so that only your devices can read them. They’re on {} now.",
     nullptr, "N"},
    {"storage_move_offer_there_pro",
     "Pro includes {0} with URnetwork. Your mail, sessions and files are encrypted so that only "
     "your devices can read them. They’re on {1} now.",
     nullptr, "TN"},
    {"storage_move_offer_title",
     "Your storage moves to URnetwork first",
     nullptr, ""},
    {"storage_move_offer_title_pro",
     "Move your storage to URnetwork",
     nullptr, ""},
    {"storage_move_offer_way_back",
     "Once your plan has ended, you can move it back to a device of yours.",
     nullptr, ""},
    {"storage_move_open_there",
     "Open URnetwork on {} and keep it open until your storage has moved.",
     nullptr, "N"},
    {"storage_move_pause",
     "Pause",
     nullptr, ""},
    {"storage_move_pause_session",
     "Pause it",
     nullptr, ""},
    {"storage_move_paused",
     "Paused",
     nullptr, ""},
    {"storage_move_place_lost",
     "If {} is lost, the device that had your storage before can go on with it.",
     nullptr, "N"},
    {"storage_move_readers",
     "By your network’s rules, these can read this device’s folders once they’re there: {}",
     nullptr, "S"},
    {"storage_move_readmit",
     "Agents and servers that only the old storage let in need to be admitted again.",
     nullptr, ""},
    {"storage_move_reconnect",
     "Connect these again afterwards: {}",
     nullptr, "S"},
    {"storage_move_removed_body",
     "You removed {} on this device, but it’s still in your network’s list. Should it leave your "
     "network too?",
     nullptr, "N"},
    {"storage_move_removed_keep",
     "Keep it in the network",
     nullptr, ""},
    {"storage_move_removed_remove",
     "Remove it",
     nullptr, ""},
    {"storage_move_removed_title",
     "{} is still in your network",
     nullptr, "N"},
    {"storage_move_still_works",
     "What hasn’t moved yet stays on this device and works as before.",
     nullptr, ""},
    {"storage_move_still_works_there",
     "What hasn’t moved yet stays on {} and works as before.",
     nullptr, "N"},
    {"storage_move_stopped",
     "The move stopped. Nothing is lost.",
     nullptr, ""},
    {"storage_move_stopped_there",
     "The move stopped on {}. Open URnetwork there to go on.",
     nullptr, "N"},
    {"storage_move_support",
     "Contact Support",
     nullptr, ""},
    {"storage_move_switch",
     "This device is changing over, which takes about a minute. You can read everything. What "
     "you write now is saved here and sent afterwards.",
     nullptr, ""},
    {"storage_move_then_servers",
     "Once everything is on this device, it goes on to URnetwork by itself.",
     nullptr, ""},
    {"storage_move_time_left",
     "About {} left",
     nullptr, "D"},
    {"storage_move_title",
     "Move storage",
     nullptr, ""},
    {"storage_move_to_urnetwork",
     "Move to URnetwork",
     nullptr, ""},
    {"storage_move_together",
     "Bringing your sessions and mail together",
     nullptr, ""},
    {"storage_move_trash",
     "These are still in the trash on this device and can’t be restored once it has changed "
     "over: {}. Restore now what you want to keep.",
     nullptr, "S"},
    {"storage_move_unpaid",
     "Your settings and your list of devices are with URnetwork now. Your mail, sessions and "
     "files stay on this device until you’ve paid for the Team. Everything works as before.",
     nullptr, ""},
    {"storage_move_unpaid_action",
     "Continue to payment",
     nullptr, ""},
    {"storage_move_unpaid_there",
     "Your settings and your list of devices are with URnetwork now. Your mail, sessions and "
     "files stay on {} until you’ve paid for the Team. Everything works as before.",
     nullptr, "N"},
    {"storage_move_wait_approval",
     "Waiting for another admin to approve it.",
     nullptr, ""},
    {"storage_move_wait_connection",
     "You’re offline. The move goes on when you’re connected again.",
     nullptr, ""},
    {"storage_move_wait_credit",
     "Your credit doesn’t cover the storage yet. Add {}, and the move goes on.",
     nullptr, "U"},
    {"storage_move_wait_enclave",
     "{} restarts once, to show that your storage opens there again. After a few minutes, unlock "
     "it.",
     nullptr, "N"},
    {"storage_move_wait_first",
     "What’s on this device follows once your first device’s storage has moved.",
     nullptr, ""},
    {"storage_move_wait_payment",
     "Your plan isn’t paid. What hasn’t moved yet stays where it is and goes on working. The "
     "move goes on once you’ve paid.",
     nullptr, ""},
    {"storage_move_wait_room",
     "This device is almost full. Free up some space, and the move goes on.",
     nullptr, ""},
    {"storage_move_wait_room_there",
     "{} is almost full. Free up some space there, and the move goes on.",
     nullptr, "N"},
    {"storage_move_wait_server",
     "URnetwork doesn’t answer right now. It tries again by itself.",
     nullptr, ""},
    {"storage_move_wait_session",
     "This device changes over once this session is paused or finished: {}",
     nullptr, "N"},
    {"storage_move_wait_session_more",
     "This device changes over once these sessions are paused or finished: {0} and {1} more",
     nullptr, "NC"},
    {"storage_move_whole_arrival",
     "While these move, you can read them, and changes to them wait until all of it has arrived: "
     "{}",
     nullptr, "S"},
    {"storage_part_done",
     "Your own passwords, mail and sessions are on {} now.",
     nullptr, "N"},
    {"storage_part_done_urnetwork",
     "Your own passwords, mail and sessions are with URnetwork now.",
     nullptr, ""},
    {"storage_part_moving",
     "Your own passwords, mail and sessions are moving to {}, where the network’s storage is "
     "now.",
     nullptr, "N"},
    {"storage_part_moving_urnetwork",
     "Your own passwords, mail and sessions are moving to URnetwork, where the network’s "
     "storage is now.",
     nullptr, ""},
    {"storage_ready", "Your hosted storage is ready. Move {0} from {1}.", nullptr, "BN"},
    {"storage_stays_devices",
     "Some of your own folders stay with URnetwork until you open URnetwork on {}.",
     nullptr, "S"},
    {"storage_stays_devices_device",
     "Some of your own folders stay on {0} until you open URnetwork on {1}.",
     nullptr, "NS"},
    {"storage_stays_devices_unnamed",
     "Some of your own folders stay with URnetwork until you open URnetwork on the device that "
     "made them.",
     nullptr, ""},
    {"storage_stays_devices_unnamed_device",
     "Some of your own folders stay on {} until you open URnetwork on the device that made "
     "them.",
     nullptr, "N"},
    {"storage_stays_keep_on",
     "Keep {} on until then.",
     nullptr, "N"},
    {"storage_stays_lost",
     "Some folders of {} stay with URnetwork. No device that’s left can open or move them.",
     nullptr, "S"},
    {"storage_stays_lost_device",
     "Some folders of {1} stay on {0}. No device that’s left can open or move them.",
     nullptr, "NS"},
    {"storage_stays_lost_unnamed",
     "No person’s device can open or move some folders any more. They stay with URnetwork.",
     nullptr, ""},
    {"storage_stays_lost_unnamed_device",
     "No person’s device can open or move some folders any more. They stay on {}.",
     nullptr, "N"},
    {"storage_stays_people",
     "What only its owner can move stays with URnetwork: passwords, mail, sessions and folders "
     "of {}. It follows by itself once they open URnetwork on a device of theirs.",
     nullptr, "S"},
    {"storage_stays_people_device",
     "What only its owner can move stays on {0}: passwords, mail, sessions and folders of {1}. "
     "It follows by itself once they open URnetwork on a device of theirs.",
     nullptr, "NS"},
    {"storage_stays_people_unnamed",
     "What only its owner can move stays with URnetwork: passwords, mail, sessions and folders "
     "of other members. It follows by itself once they open URnetwork on a device of theirs.",
     nullptr, ""},
    {"storage_stays_people_unnamed_device",
     "What only its owner can move stays on {}: passwords, mail, sessions and folders of other "
     "members. It follows by itself once they open URnetwork on a device of theirs.",
     nullptr, "N"},
    {"storage_stays_until",
     "URnetwork deletes what’s still there on {}.",
     nullptr, "Y"},
    {"takeout_title",
     "Take everything out",
     nullptr, ""},
    {"templates_resume",
     "Resume",
     nullptr, ""},
    {"try_again",
     "Try again",
     nullptr, ""},
};

const LineWords* WordsOf(std::string_view id) {
  // a computer's Wi-Fi isn't what its mobile data waits for: it is offline for the move
  if (id == "storage_move_wait_unmetered") id = "storage_move_wait_connection";
  for (const LineWords& each : kWords) {
    if (id == each.key) return &each;
  }
  return nullptr;
}

const char* TextOf(const LineWords& words, int64_t count) {
  if (!words.other) return T_(words.key, words.one);
  return CountedText(words.key, words.one, words.other,
                     static_cast<unsigned long>(std::max<int64_t>(0, count)));
}

std::string NamesOf(const std::optional<urnet::StringList>& names) {
  std::string text;
  for (const std::string& name : ValuesOf(names)) {
    if (!text.empty()) text += OwnZero().empty() ? ", " : "\u060C ";
    text += DeviceIn(name);
  }
  return text;
}

std::string ValueOf(char place, const SaidLine& line, const std::string& to,
                    const std::string& from) {
  switch (place) {
    case 'B':
      return SizeInSentence(line.byte_count);
    case 'T':
      return SizeInSentence(line.total_byte_count);
    case 'C':
      return CountText(line.count);
    case 'N':
      return DeviceIn(line.name);
    case 'S':
      return NamesOf(line.names);
    case 'D':
      return InSentence(bot::WaitText(line.millis));
    case 'Y':
      return InSentence(DayText(line.at_millis));
    case 'W':
      return InSentence(AgoText(line.at_millis));
    case 'U':
      return InSentence(MoneyText(line.nano_usd, Money::Balance));
    case 'K':
      return InSentence(ButtonText(line.button_word_id));
    case 'F':
      return InSentence(from);
    default:
      return InSentence(to);
  }
}

}  // namespace

std::string LineText(const SaidLine& line, const SaidPlace& place, const std::string& from) {
  const LineWords* words = WordsOf(place.here && line.word_id == "storage_move_done"
                                       ? std::string_view("storage_move_done_here")
                                       : std::string_view(line.word_id));
  if (!words) return {};
  std::vector<std::string> values;
  for (const char* each = words->places; *each; ++each)
    values.push_back(ValueOf(*each, line, place.name, from));
  return InAppDirection(FormatArgs(TextOf(*words, line.count), values));
}

std::string ButtonText(const std::string& wordId) {
  const LineWords* words = WordsOf(wordId);
  return words && !*words->places ? T_(words->key, words->one) : std::string();
}

LinesView::LinesView() : Gtk::Box(Gtk::Orientation::VERTICAL, kGapTight) { set_visible(false); }

void LinesView::Show(const std::vector<SaidLine>& lines, const SaidPlace& place,
                     const std::string& from) {
  struct Part {
    std::string text;
    std::string tone;
    ProgressBar bar;
  };
  std::vector<Part> parts;
  std::string shown, news;
  for (const SaidLine& line : lines) {
    Part part{LineText(line, place, from), line.tone_id, {}};
    if (part.text.empty()) continue;
    shown += line.tone_id + "\n" + part.text + "\n";
    if (line.tone_id == urnet::SidecarStorageLineToneProgress) {
      part.bar = ProgressOfCount(line.byte_count, 0, line.total_byte_count);
      shown += std::to_string(line.byte_count) + "/" + std::to_string(line.total_byte_count);
    }
    if (line.tone_id == urnet::SidecarStorageLineToneCaution ||
        line.tone_id == urnet::SidecarStorageLineToneWaiting ||
        line.tone_id == urnet::SidecarStorageLineToneGood)
      news += (news.empty() ? "" : "\n") + part.text;
    parts.push_back(std::move(part));
  }
  if (shown == shown_) return;
  const bool first = shown_.empty();
  shown_ = shown;
  set_visible(!parts.empty());
  while (auto* child = get_first_child()) remove(*child);
  for (const Part& part : parts) {
    if (part.tone == urnet::SidecarStorageLineToneTitle) {
      append(*MakeSectionTitle(part.text));
    } else if (part.tone == urnet::SidecarStorageLineToneQuiet) {
      append(*MakeNote(part.text));
    } else if (part.tone == urnet::SidecarStorageLineToneCaution) {
      append(*MakeStatus(Dot::Caution, part.text));
    } else if (part.tone == urnet::SidecarStorageLineToneGood) {
      append(*MakeStatus(Dot::Good, part.text));
    } else if (part.tone == urnet::SidecarStorageLineToneWaiting) {
      append(*MakeStatus(Dot::Waiting, part.text));
    } else if (part.tone == urnet::SidecarStorageLineToneProgress) {
      auto* progress = Gtk::make_managed<Progress>();
      progress->Show(part.bar, part.text);
      append(*progress);
    } else if (part.tone == urnet::SidecarStorageLineToneCard) {
      auto* card = Gtk::make_managed<MessageCard>();
      card->Show(part.text);
      append(*card);
    } else {
      append(*MakeParagraph(part.text));
    }
  }
  if (news != news_) {
    news_ = news;
    if (!first && !news.empty()) Announce(*this, news);
  }
}

Action ActionOf(const StorageButton& button, const StorageButtonsHost& host) {
  Action action{ButtonText(button.word_id), {}, button.danger, button.enabled && host.idle};
  const auto& lines = ValuesOf(button.confirm_lines);
  if (lines.empty()) {
    action.run = [press = host.press, button] { press(button); };
    return action;
  }
  Question question;
  question.title = LineText(lines.front(), host.place);
  std::string body;
  for (size_t i = 1; i < lines.size(); ++i)
    body += (body.empty() ? "" : "\n\n") + LineText(lines[i], host.place);
  question.body = body;
  question.act = ButtonText(button.word_id);
  question.danger = button.danger;
  question.stay = ButtonText(button.stay_word_id);
  action.run = [&over = host.over, question, press = host.press, button] {
    Confirm(over, question, [press, button] { press(button); });
  };
  return action;
}

std::optional<Route> RouteOfAction(const std::string& actionId) {
  if (actionId == urnet::SidecarStorageActionOpenPlan) return Route{"account"};
  if (actionId == urnet::SidecarStorageActionOpenCredit) return Route{"T7"};
  if (actionId == urnet::SidecarStorageActionOpenHome) return Route{"ST7", kMoveHome};
  if (actionId == urnet::SidecarStorageActionOpenTakeout) return Route{kTakeout};
  if (actionId == urnet::SidecarStorageActionOpenExport) return Route{"ST3", kExport};
  if (actionId == urnet::SidecarStorageActionOpenDevices) return Route{"other_devices"};
  if (actionId == urnet::SidecarStorageActionOpenCopies) return Route{kStorageCopies};
  return std::nullopt;
}

void OpenAction(const ScreenContext& context, const Route& route) {
  if (route == Route{"account"}) {
    // the section's own page, with the Plan
    context.follow(Section::Account, {route});
  } else {
    context.open(route);
  }
}

bool IsKnownAction(const std::string& actionId) {
  if (RouteOfAction(actionId)) return true;
  for (const char* known :
       {urnet::SidecarStorageActionStart, urnet::SidecarStorageActionPause,
        urnet::SidecarStorageActionResume, urnet::SidecarStorageActionCancel,
        urnet::SidecarStorageActionRefresh, urnet::SidecarStorageActionMobileData,
        urnet::SidecarStorageActionPauseSession, urnet::SidecarStorageActionRemoveDevice,
        urnet::SidecarStorageActionKeepDevice, urnet::SidecarStorageActionGoOnWithout,
        urnet::SidecarStorageActionUnlockEnclave,
        urnet::SidecarStorageActionOpenPayment, urnet::SidecarStorageActionOpenSupport,
        urnet::SidecarStorageActionLeave}) {
    if (actionId == known) return true;
  }
  return false;
}

PlanEndCard::PlanEndCard(std::function<void(const Route&)> open) : open_(std::move(open)) {
  content_.append(lines_);
  content_.append(buttons_);
  AddBlock(content_);
  set_visible(false);
}

void PlanEndCard::Show(const std::optional<urnet::SidecarStoragePlanEnd>& end) {
  set_visible(end.has_value());
  if (!end) return;
  lines_.Show(ValuesOf(end->lines));
  std::string shown;
  for (const StorageButton& button : ValuesOf(end->buttons))
    shown += button.action_id + (button.enabled ? "+" : "-") + button.word_id + "\n";
  if (shown == shown_) return;
  shown_ = shown;
  buttons_.Clear();
  for (const StorageButton& button : ValuesOf(end->buttons)) {
    const std::optional<Route> route = RouteOfAction(button.action_id);
    if (!route || ButtonText(button.word_id).empty()) continue;
    auto* made = MakeButton(button.primary ? ButtonKind::Primary : ButtonKind::Text,
                            {ButtonText(button.word_id),
                             [open = open_, to = *route] { open(to); }, button.danger,
                             button.enabled});
    WrapButton(*made);
    buttons_.Append(*made);
  }
}

}  // namespace urnw::sidecar::storage
