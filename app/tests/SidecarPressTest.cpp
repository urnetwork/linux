// The main things of sidecar/EVERY-APP.md, each on the app's own screen: the person's press
// asks for the row's call of the sdk, and what the controller answers, or refuses, is shown.
// Without a display it is skipped (exit 77).
// SPDX-License-Identifier: MPL-2.0
#include "SidecarPress.hpp"
#include "SubscriptionBalance.hpp"
#include "UpgradeSheet.hpp"
#include "sidecar/account/SignOutAsk.hpp"
#include "sidecar/storage/StorageLines.hpp"

extern "C" {
void urnet_free_string(char* text) { std::free(text); }
bool urnet_release(uint64_t) { return true; }

PRESS_CONTROLLER(mail_blocked)
PRESS_ACT_TEXT(mail_blocked, unblock)
PRESS_ACT_TEXT(mail_blocked, show)
PRESS_ACT(mail_blocked, refresh)

PRESS_CONTROLLER(mail_search)
PRESS_ACT_TEXT(mail_search, set_text)
PRESS_ACT(mail_search, clear)
void urnet_sidecar_mail_search_view_controller_set_scope(uint64_t, const char*, const char*,
                                                         const char*) {}

PRESS_CONTROLLER(mail_compose)
PRESS_ACT_TEXT(mail_compose, write)
PRESS_ACT(mail_compose, send)
PRESS_ACT_FLAG(mail_compose, set_send_when_approved)

PRESS_CONTROLLER(mail_list)
void urnet_sidecar_mail_list_view_controller_set_time_zone(uint64_t, const char*, int64_t) {}
PRESS_ACT(mail_list, show_all_inboxes)
PRESS_ACT_TEXT(mail_list, show_inbox)

PRESS_CONTROLLER(mail_message)
PRESS_ACT_TEXT(mail_message, show_message)

PRESS_CONTROLLER(burner_home)
void urnet_sidecar_burner_home_view_controller_close_new_inbox(uint64_t) {}
PRESS_ACT(burner_home, create_address)
PRESS_ACT(burner_home, open_new_inbox)
PRESS_ACT(burner_home, create_inbox)
PRESS_ACT_TEXT(burner_home, edit_name)

PRESS_CONTROLLER(mail_inbox_edit)
PRESS_ACT_TEXT(mail_inbox_edit, show_inbox)
PRESS_ACT(mail_inbox_edit, save)
PRESS_ACT_TEXT(mail_inbox_edit, delete)

PRESS_CONTROLLER(storage)
PRESS_ACT(storage, refresh)
PRESS_ACT(storage, resume_export)
PRESS_ACT_TEXT(storage, start_export)
void urnet_sidecar_storage_view_controller_save_cap(uint64_t, const char* part, int64_t bytes) {
  press::Asked(std::string("storage save_cap ") + part + " " + std::to_string(bytes));
}
char* urnet_sidecar_storage_view_controller_get_cap_effect(uint64_t, int64_t) {
  return ::strdup("");
}

PRESS_CONTROLLER(storage_restore)
PRESS_ACT_TEXT(storage_restore, check)

PRESS_CONTROLLER(storage_move)
void urnet_sidecar_storage_move_view_controller_press(uint64_t, int64_t version, const char* key,
                                                      const char* action) {
  press::Asked("storage_move press " + std::to_string(version) + " " + key + " " + action);
}

PRESS_CONTROLLER(storage_bring_back)
PRESS_ACT(storage_bring_back, bring)
PRESS_ACT_TEXT(storage_bring_back, check)

PRESS_CONTROLLER(storage_copies)
PRESS_ACT_TEXT(storage_copies, add)
PRESS_ACT_TEXT(storage_copies, ask_take_over)

PRESS_READS(sign_out)
PRESS_ACT(sign_out, ask)
PRESS_ACT_FLAG(sign_out, set_shows_removed)
PRESS_ACT_NUMBER(sign_out, sign_out)
PRESS_ACT_NUMBER(sign_out, delete_storage_and_sign_out)
void urnet_sidecar_daemon_unlock(uint64_t, const char* pass) {
  press::Asked(std::string("daemon unlock ") + pass);
}

PRESS_CONTROLLER(disclosures)
PRESS_ACT_TEXT(disclosures, open)
PRESS_ACT_NUMBER(disclosures, acknowledge)

PRESS_CONTROLLER(waiting_devices)
PRESS_ACT_TEXT(waiting_devices, open)
PRESS_ACT(waiting_devices, shown)

PRESS_CONTROLLER(other_devices)
PRESS_ACT_TEXT(other_devices, choose)
PRESS_ACT_TEXT(other_devices, answer)
PRESS_ACT_NUMBER(other_devices, preview)
PRESS_ACT_NUMBER(other_devices, revoke)

PRESS_CONTROLLER(approvals)
PRESS_ACT_TEXT(approvals, open)
void urnet_sidecar_approvals_view_controller_decide(uint64_t, int64_t, const char* decision) {
  press::Asked(std::string("approvals decide ") + decision);
}
void urnet_sidecar_approvals_view_controller_set_compared(uint64_t, int64_t, bool compared) {
  press::Asked(std::string("approvals set_compared ") + (compared ? "on" : "off"));
}

uint64_t urnet_new_client_event_queue(uint64_t, const char*, const char*, const char*) {
  return 0;
}
uint64_t urnet_new_purchase_attempt(const char*, const char*, const char*, bool, double,
                                    const char*) {
  return 0;
}
void urnet_api_stripe_payment_sheet(uint64_t, const char* args, urnet_stripe_payment_sheet_cb done,
                                    void* data) {
  press::Asked(std::string("api checkout sheet ") + args);
  if (done) done(data, R"({"error":{"message":"Payments are closed for now."}})", nullptr);
}
void urnet_api_create_stripe_checkout_session(uint64_t, const char* args,
                                              urnet_stripe_create_checkout_session_cb done,
                                              void* data) {
  press::Asked(std::string("api checkout ") + args);
  if (done) done(data, R"({"error":{"message":"Payments are closed for now."}})", nullptr);
}

PRESS_CONTROLLER(compute)
void urnet_sidecar_compute_view_controller_set_build(uint64_t, const char*, bool) {}
PRESS_ACT_TEXT(compute, set_window)
PRESS_ACT_TEXT(compute, accept_terms)

PRESS_READS(bot_run)
uint64_t urnet_sidecar_open_bot_run_view_controller(uint64_t, uint64_t, const char*, bool) {
  return press::Handle();
}
PRESS_ACT(bot_run, send)
PRESS_ACT(bot_run, stop_turn)
PRESS_ACT_TEXT(bot_run, go_on)
PRESS_ACT_TEXT(bot_run, set_draft)

PRESS_CONTROLLER(run_questions)
PRESS_ACT_TEXT(run_questions, set_agent)
PRESS_ACT_TEXT(run_questions, send)
void urnet_sidecar_run_questions_view_controller_choose(uint64_t, const char* key, int64_t part,
                                                        int64_t option, bool chosen) {
  press::Asked(std::string("run_questions choose ") + key + " " + std::to_string(part) + " " +
               std::to_string(option) + (chosen ? " on" : " off"));
}

PRESS_CONTROLLER(left_open)
PRESS_ACT_TEXT(left_open, open_item)
PRESS_ACT_TWO(left_open, finish)
PRESS_ACT_TWO(left_open, drop)
PRESS_ACT_TWO(left_open, restore)

PRESS_CONTROLLER(attached_runs)
PRESS_ACT_TEXT(attached_runs, open_run)
PRESS_ACT_TEXT(attached_runs, stop_run)
void urnet_sidecar_attached_runs_view_controller_answer(uint64_t, const char* run, const char* id,
                                                        bool allow) {
  press::Asked(std::string("attached_runs answer ") + run + " " + id + (allow ? " allow" : " deny"));
}

PRESS_CONTROLLER(compute_plans)
PRESS_ACT(compute_plans, open_paygo)
PRESS_ACT_TEXT(compute_plans, ask_paygo)
PRESS_ACT_TWO(compute_plans, set_paygo_limit)
PRESS_ACT_TEXT(compute_plans, send_paygo)
PRESS_ACT(compute_plans, open_change)
PRESS_ACT_TEXT(compute_plans, ask_change)
PRESS_ACT_TEXT(compute_plans, send_change)
PRESS_ACT_TWO(compute_plans, open)
PRESS_ACT_TEXT(compute_plans, choose)
PRESS_ACT_TEXT(compute_plans, proceed)

PRESS_CONTROLLER(set_up)
PRESS_ACT(set_up, set_up)
PRESS_ACT(set_up, wrote_down)
PRESS_ACT_FLAG(set_up, set_offline)
char* urnet_sidecar_set_up_view_controller_words(uint64_t) {
  return ::strdup(R"(["abandon","ability","able","about","above","absent","absorb","abstract","absurd","abuse","access","accident"])");
}

PRESS_CONTROLLER(waiting)
PRESS_ACT_FLAG(waiting, set_offline)
void urnet_sidecar_waiting_view_controller_enter_code(uint64_t, const uint8_t* words, int32_t n) {
  press::Asked("waiting enter_code " + std::string(reinterpret_cast<const char*>(words), n));
}

PRESS_READS(lost_keys)
uint64_t urnet_sidecar_daemon_open_lost_keys_view_controller(uint64_t, bool) {
  return press::Handle();
}
PRESS_ACT(lost_keys, refresh)
PRESS_ACT(lost_keys, start_new)
PRESS_ACT_FLAG(lost_keys, set_offline)
void urnet_sidecar_lost_keys_view_controller_unlock(uint64_t, const uint8_t* words, int32_t n) {
  press::Asked("lost_keys unlock " + std::string(reinterpret_cast<const char*>(words), n));
}
}

namespace {

using namespace press;

const std::string kContent = R"("read":{"state":"content"})";
std::string OneRow(const std::string& row, const std::string& list = "list", const std::string& rows = "rows") {
  return "\"" + list + R"(":{"count":1,"total_count":1,"reset":true,"edits":[{"start":0,"removed":0,"added":1}]},")" +
         rows + "\":[" + row + "]";
}

void AListIsUnblockedFromItsRow(Shell& shell) {
  Shown screen(shell, "B25");
  const std::string sender =
      R"({"key":"k1","version":1,"name":"Weekly Offers","kind":"list","state":"blocked","can_unblock":true})";
  Says_("mail_blocked", kContent + ",\"can_change\":true,\"blocked_count\":1," + OneRow(sender));
  PressRow("Weekly Offers");
  Press("Unblock");
  ExpectAsked("mail_blocked unblock k1");
  ExpectNotShown("Couldn’t load");
  Says_("mail_blocked", R"("read":{"state":"failed","can_retry":true})");
  ExpectShown("Couldn’t load");
}

void WhatIsTypedIsSearchedAndTheMatchIsShown(Shell& shell) {
  Shown screen(shell, "B5");
  Says_("mail_search", kContent);
  Type("Search mail and categories", "offer");
  ExpectAsked("mail_search set_text offer");
  const std::string match =
      R"({"key":"m1","version":1,"message_id":"m1","sender_name":"Shop","subject":"An offer for you","inbox_name":"sam"})";
  Says_("mail_search", kContent + R"(,"text":"offer","done":true,)" + OneRow(match, "list", "matches"));
  ExpectShown("An offer for you");
  ExpectNotShown("Search is unavailable right now.");
  Says_("mail_search", kContent + R"(,"text":"offer","done":true,"error_id":"unavailable")");
  ExpectShown("Search is unavailable right now.");
}

void AMessageIsSentAndARefusalIsSaid(Shell& shell) {
  Shown screen(shell, "compose");
  Says_("mail_compose", kContent + R"(,"state":"form","from":"sam@ur.xyz","can_send":true,"offers_send_when_approved":true)");
  Press("Send");
  ExpectAsked("mail_compose send");
  ExpectNotShown("Not sent");
  Says_("mail_compose", kContent + R"(,"state":"form","refused":true,"error_id":"x")");
  ExpectShown("Not sent");
  Says_("mail_compose", kContent + R"(,"state":"form","can_send":true,"offers_send_when_approved":true)");
  OpenMenu("Send when approved");
  Press("Send when approved");
  ExpectAsked("mail_compose set_send_when_approved on");
  Says_("mail_compose", kContent + R"(,"state":"form","on_approval":true)");
  ExpectShown("Approving sends this message.");
}

void MailThatCameIsListedAndReadOnItsPage(Shell& shell) {
  {
    Shown list(shell, "B3");
    const std::string row =
        R"({"key":"m1","version":1,"sender_name":"Alex","subject":"Lunch on Friday","unread":true})";
    Says_("mail_list", kContent + R"(,"place":"all",)" + OneRow(row));
    PressRow("Lunch on Friday");
    Expect(Until([&] { return !shell.opened.empty() && shell.opened.back() == "B12"; }),
           "the message's page is opened");
  }
  Shown page(shell, "B12", "m1");
  ExpectAsked("mail_message show_message m1");
  Says_("mail_message",
        kContent + R"(,"id":"m1","message":{"id":"m1","sender_name":"Alex","subject":"Lunch on Friday","address":"sam@ur.xyz"})");
  ExpectShown("Lunch on Friday");
  ExpectNotShown("Couldn’t load");
  Says_("mail_message", R"("id":"m1","read":{"state":"failed","can_retry":true})");
  ExpectShown("Couldn’t load");
}

void TheFirstAddressIsChosenAndMade(Shell& shell) {
  Shown home(shell, "B1");
  const std::string form = R"("body":"mail","logins_need_mail":false,"create":{"suffix":"@ur.xyz","can_create":true)";
  Says_("burner_home", kContent + "," + form + "}");
  Type("", "sam");
  ExpectAsked("burner_home edit_name sam");
  Press("Create address");
  ExpectAsked("burner_home create_address");
  ExpectNotShown("Couldn’t create the address.");
  Says_("burner_home", kContent + "," + form + R"(,"text":"sam","result":"refused","result_error_id":"x"})");
  ExpectShown("Couldn’t create the address.");
}

void AnotherInboxIsMade(Shell& shell) {
  Shown home(shell, "B1");
  Says_("burner_home", kContent + R"(,"body":"mail","can_add_inbox":true,"inbox_count":1,)" +
                           OneRow(R"({"key":"sam@ur.xyz","version":1,"address":"sam@ur.xyz","name":"sam"})", "inbox_list", "inboxes"));
  Press("Add inbox");
  ExpectAsked("burner_home open_new_inbox");
  const std::string form = R"("body":"mail","can_add_inbox":true,"new_inbox":{"form":{"text":"sam","suffix":"@ur.xyz","can_create":true)";
  Says_("burner_home", kContent + "," + form + "}}");
  Press("Create inbox");
  ExpectAsked("burner_home create_inbox");
  ExpectNotShown("Couldn’t create the address.");
  Says_("burner_home", kContent + "," + form + R"(,"result":"refused","result_error_id":"x"}})");
  ExpectShown("Couldn’t create the address.");
}

void AnInboxIsChangedAndRemoved(Shell& shell) {
  Shown list(shell, "B4", "sam@ur.xyz");
  Says_("mail_list", kContent + R"(,"place":"inbox","address":"sam@ur.xyz","name":"sam@ur.xyz","can_edit_inbox":true)");
  OpenMenu("Edit inbox");
  Press("Edit inbox");
  ExpectAsked("mail_inbox_edit show_inbox sam@ur.xyz");
  const std::string inbox = R"("address":"sam@ur.xyz","name":"Sam","can_edit":true,"can_save":true,"can_delete":true)";
  Says_("mail_inbox_edit", kContent + "," + inbox);
  Press("Save");
  ExpectAsked("mail_inbox_edit save");
  ExpectNotShown("The change wasn’t saved.");
  Says_("mail_inbox_edit", kContent + "," + inbox + R"(,"act":"save","task":{"state":"refused","error_id":"x"})");
  ExpectShown("The change wasn’t saved.");
  Press("Delete address");
  Confirm();
  ExpectAsked("mail_inbox_edit delete sam@ur.xyz");
}

const std::string kPart =
    R"("where":{"id":"device"},"part":{"id":"store","used_byte_count":1048576,"cap_byte_count":0,"cap_choices":[1073741824],"disk_byte_count":10737418240,"disk_free_byte_count":5368709120},"can_export":true)";

void WhatIsStoredIsShownAndItsCapIsSaved(Shell& shell) {
  Shown screen(shell, "ST3");
  Says_("storage", kContent + "," + kPart);
  ExpectShown("Stored on this device");
  PressRow("Stored on this device");
  PressRow("1.1 GB");
  Press("Save");
  ExpectAsked("storage save_cap store 1073741824");
  ExpectNotShown("No answer came for that change.");
  Says_("storage", kContent + "," + kPart + R"(,"notice_id":"unsure","notice_act_id":"cap")");
  ExpectShown("No answer came for that change.");
}

void TheStorageIsExportedToAFolder(Shell& shell) {
  Shown screen(shell, "ST3", "export");
  Says_("storage", kContent + "," + kPart);
  Press("Choose a folder");
  Pick("/tmp");
  ExpectAsked("storage start_export /tmp");
  ExpectNotShown("The disk is full");
  Says_("storage", kContent + "," + kPart + R"(,"export":{"state_id":"failed","error_text":"The disk is full"})");
  ExpectShown("The disk is full");
  Press("Resume");
  ExpectAsked("storage resume_export");
}

void AnExportIsBroughtBack(Shell& shell) {
  Shown screen(shell, "storage_restore");
  Says_("storage_restore", kContent + R"(,"offered":true,"state_id":"ready")");
  Press("Choose the export’s folder");
  Pick("/tmp");
  ExpectAsked("storage_restore check /tmp");
  ExpectNotShown("This isn’t a whole export of your network.");
  Says_("storage_restore", kContent + R"(,"offered":true,"state_id":"ready","error_id":"files","error_act_id":"check")");
  ExpectShown("This isn’t a whole export of your network.");
}

void ADeviceIsSetUpAndShowsItsWords(Shell& shell) {
  for (const bool ownStore : {true, false}) {
    Shown screen(shell, "set_up");
    const std::string plan = std::string(R"("own_store":)") + (ownStore ? "true" : "false");
    Says_("set_up", R"("state_id":"intro",)" + plan);
    Press("Set up");
    ExpectAsked("set_up set_up");
    ExpectNotShown("Offline");
    Says_("set_up", R"("state_id":"intro","error_id":"offline",)" + plan);
    ExpectShown("Offline");
    Says_("set_up", R"("state_id":"words","has_words":true,)" + plan);
    ExpectShown("abandon");
    ExpectShown("accident");
    Press("I wrote them down");
    ExpectAsked("set_up wrote_down");
  }
}

void TheSetUpOpenedAgainShowsWhereItStood(Shell& shell) {
  {
    Shown before(shell, "set_up");
    Says_("set_up", R"("state_id":"working")");
    ExpectShown("Setting up this device…");
  }
  // the app is opened again: a controller of its own says where the set-up is by now
  core().snapshots["set_up"] = R"({"version":1,"state_id":"words","has_words":true})";
  Shown after(shell, "set_up");
  ExpectShown("abandon");
}

void TheWordsAloneAreEnteredAndAWrongOneIsSaid(Shell& shell) {
  Shown screen(shell, "waiting");
  Says_("waiting", R"("state_id":"waiting","can_enter_code":true)");
  Press("Use your recovery code");
  Type("", "abandon ability able");
  Press("Continue");
  ExpectAsked("waiting enter_code abandon ability able");
  ExpectNotShown("A recovery code has 12 words.");
  Says_("waiting", R"("state_id":"waiting","can_enter_code":true,"error_id":"words","codes_used":1)");
  ExpectShown("A recovery code has 12 words.");
}

void ADeviceWithLostKeysOpensWithItsCodeOrStartsNew(Shell& shell) {
  Shown screen(shell, "lost_keys");
  const std::string lost = R"("state_id":"lost","has_code_field":true,"can_unlock":true,"can_start_new":true,"offers_start_new":true)";
  Says_("lost_keys", kContent + "," + lost);
  // until the first snapshot is drawn the page still has its empty form
  Expect(Until([] { return !LabelOf("Old passphrase"); }), "drawn: the code alone");
  Type("", "abandon ability able");
  Press("Open");
  ExpectAsked("lost_keys unlock abandon ability able");
  ExpectNotShown("A recovery code has 12 words.");
  Says_("lost_keys", kContent + "," + lost + R"(,"code_error_id":"RECOVERY_CODE_WORDS")");
  ExpectShown("A recovery code has 12 words.");
  Press("Start new");
  Confirm();
  ExpectAsked("lost_keys start_new");
}

void TheStorageIsMovedAwayAndBroughtHome(Shell& shell) {
  for (const auto& [argument, direction] :
       {std::pair<std::string, std::string>{"pro", "up"}, {"home", "home"}}) {
    Shown screen(shell, "ST7", argument);
    const std::string move =
        R"("move":{"key":"k1","step_id":"ready","direction_id":")" + direction +
        R"(","plan_version":1,"repo_count":2,"byte_count":1048576,"can_start":true,"buttons":[{"action_id":"start","word_id":"storage_move_title","primary":true,"enabled":true}]})";
    Says_("storage_move", kContent + "," + move);
    Press(urnw::sidecar::storage::ButtonText("storage_move_title"));
    ExpectAsked("storage_move press 1 k1 start");
    ExpectNotShown("No answer came for that change.");
    Says_("storage_move", kContent + "," + move + R"(,"notice_id":"unsure")");
    ExpectShown("No answer came for that change.");
  }
}

void AnExportIsBroughtIntoTheStorageInUse(Shell& shell) {
  Shown screen(shell, "storage_bring_back");
  Says_("storage_bring_back", kContent + R"(,"state_id":"pick","can_pick":true)");
  Press("Choose file");
  Pick("/etc/hostname");
  ExpectAsked("storage_bring_back check /etc/hostname");
  const std::string choose =
      R"("state_id":"choose","can_bring":true,"chosen_count":1,"chosen_byte_count":1048576,"has_room":true)";
  Says_("storage_bring_back", kContent + "," + choose);
  Press("Bring back 1 MB");
  ExpectAsked("storage_bring_back bring");
  ExpectNotShown("files are missing");
  Says_("storage_bring_back", kContent + "," + choose + R"(,"error_id":"files")");
  ExpectShown("files are missing");
}

void ACopyIsKeptAndTakesTheLostDevicesPlace(Shell& shell) {
  Shown screen(shell, "storage_copies");
  const std::string rows =
      R"("offered":true,"rows":[{"key":"c1","device_name":"Kitchen","action_id":"add"},{"key":"c2","device_name":"Garage","action_id":"take_over"}])";
  Says_("storage_copies", kContent + "," + rows);
  Press("Keep a copy");
  ExpectAsked("storage_copies add c1");
  Press("Use this copy");
  ExpectAsked("storage_copies ask_take_over c2");
  ExpectNotShown("No answer came for that change.");
  Says_("storage_copies", kContent + "," + rows + R"(,"notice_id":"unsure")");
  ExpectShown("No answer came for that change.");
}

const std::string kBalance =
    R"("read":{"state":"content"},"balance_nano_usd":12500000000,"available_nano_usd":11000000000,"spend_read":{"state":"content"},"spend_day_count":30,"window":"recent","plan_read":{"state":"content"},"plan":"basic","plan_name":"Basic","paygo_state":"off")";
const std::string kPlansRead = R"("read":{"state":"content"},"may_buy":true,"sales_open":true,"paygo":{"shows_off":true})";

void TheBalanceAndWhereTheMoneyWentAreShown(Shell& shell) {
  Shown screen(shell, "T7");
  Says_("compute", kBalance);
  ExpectShown("12.50");
  Press("All time");
  ExpectAsked("compute set_window all");
  ExpectNotShown("couldn’t be read");
  Says_("compute", R"("read":{"state":"failed","can_retry":true})");
  ExpectShown("couldn’t be read");
}

void AComputePlanIsChosenAndARefusalIsSaid(Shell& shell) {
  // the plans' sheet opens over the app's active window
  auto app = Gtk::Application::create("network.ur.press", Gio::Application::Flags::NON_UNIQUE);
  app->register_application();
  Shown screen(shell, "T7");
  app->add_window(screen.window);
  Says_("compute", kBalance);
  Says_("compute_plans", kPlansRead);
  Press("See plans");
  ExpectAsked("compute_plans open tiers enclave");
  const std::string plans =
      kPlansRead +
      R"(,"sheet":"tiers","plans":[{"plan":"team","name":"Studio","compute":true,"month_nano_usd":20000000000}],"choices":[{"plan":"team","name":"Studio","compute":true,"month_nano_usd":20000000000}])";
  Says_("compute_plans", plans);
  PressRow("Studio");
  ExpectAsked("compute_plans choose team");
  Says_("compute_plans", plans + R"(,"chosen_plan":"team","button":{"act":"buy_plan","state":"ready","offer_id":"o1","nano_usd":20000000000})");
  Press("Continue");
  ExpectAsked("compute_plans proceed o1");
  ExpectNotShown("Nothing was charged.");
  Says_("compute_plans", plans + R"(,"chosen_plan":"team","purchase":{"state":"failed","error_id":"x"})");
  ExpectShown("Nothing was charged.");
}

void AnotherPlanFromTheNextMonthIsAskedFor(Shell& shell) {
  Shown screen(shell, "T7");
  Says_("compute", kBalance);
  const std::string change =
      kPlansRead +
      R"(,"change":{"shows":true,"open":true,"state":"content","plan":{"plan":"basic","name":"Basic"},"rows":[{"plan":{"plan":"team","name":"Studio","month_nano_usd":20000000000},"at_renewal_id":"change"}])";
  Says_("compute_plans", kPlansRead + R"(,"change":{"shows":true,"state":"content"})");
  PressRow("Change plan");
  ExpectAsked("compute_plans open_change");
  Says_("compute_plans", change + "}");
  PressRow("renewal");
  ExpectAsked("compute_plans ask_change team");
  Says_("compute_plans", change + R"(,"ask":{"kind":"change","revision":"r1","to":{"plan":"team","name":"Studio"}}})");
  Press("renewal");
  ExpectAsked("compute_plans send_change r1");
  ExpectNotShown("Couldn’t confirm the change");
  Says_("compute_plans", change + R"(,"ask":{"kind":"change","revision":"r1","state":"failed","error_id":"x","to":{"plan":"team","name":"Studio"}}})");
  ExpectShown("Couldn’t confirm the change");
}

void PayAsYouGoIsTurnedOnAndOffAndItsLimitSet(Shell& shell) {
  Shown screen(shell, "T7");
  Says_("compute", kBalance);
  Says_("compute_plans", kPlansRead);
  PressRow("Pay as you go");
  ExpectAsked("compute_plans open_paygo");
  const std::string off =
      kPlansRead +
      R"(,"paygo":{"open":true,"read":{"state":"content"},"state":"off","can_turn_on":true,"block_nano_usd":10000000000,"cap_nano_usd":50000000000)";
  Says_("compute_plans", off + "}");
  Press("Set up in Stripe");
  ExpectAsked("compute_plans ask_paygo on");
  const std::string ask =
      off + R"(,"ask":{"kind":"on","revision":"r1","threshold_text":"5","bill_at_text":"20","cap_text":"50")";
  Says_("compute_plans", ask + "}}");
  Expect(FieldOf("") != nullptr, "there are limits to type");
  if (auto* cap = Find<Gtk::Editable>([](Gtk::Editable& at) { return at.get_text() == "50"; }))
    cap->set_text("80");
  ExpectAsked("compute_plans set_paygo_limit cap 80");
  Press("Set up in Stripe");
  ExpectAsked("compute_plans send_paygo r1");
  ExpectNotShown("You’re offline. Connect, then try again.");
  Says_("compute_plans", ask + R"(,"state":"failed","error_id":"offline"}})");
  ExpectShown("You’re offline. Connect, then try again.");
  const std::string on =
      kPlansRead +
      R"(,"paygo":{"open":true,"read":{"state":"content"},"state":"on","can_turn_off":true)";
  Says_("compute_plans", on + "}");
  PressRow("Turn off automatic credit");
  ExpectAsked("compute_plans ask_paygo off");
  Says_("compute_plans", on + R"(,"ask":{"kind":"off","revision":"r2"}})");
  Press("Turn off");
  ExpectAsked("compute_plans send_paygo r2");
  ExpectNotShown("It wasn’t turned off. Try again.");
  Says_("compute_plans", on + R"(,"ask":{"kind":"off","revision":"r2","state":"failed","error_id":"x"}})");
  ExpectShown("It wasn’t turned off. Try again.");
}

void SigningOutAsksSignsOutAndSaysWhyNot(Shell& shell) {
  Gtk::Window window;
  Gtk::Box page;
  window.set_default_size(900, 900);
  window.set_child(page);
  window.present();
  bool signedOut = false;
  urnw::sidecar::account::SignOutAsk asks(page, shell.host);
  asks.Begin({false, [&] { signedOut = true; }, [] {}});
  ExpectAsked("sign_out ask");
  Says_("sign_out", R"("step_id":"ask")");
  Press("Sign out");
  ExpectAsked("sign_out sign_out " + std::to_string(Version()));
  ExpectNotShown("You weren’t signed out. Nothing changed. Try again.");
  Says_("sign_out", R"("step_id":"failed","error_id":"x")");
  ExpectShown("You weren’t signed out. Nothing changed. Try again.");
  // the storage that only this device holds has a yes of its own
  Says_("sign_out", R"("step_id":"storage","last_device":true,"byte_count":1048576)");
  // what is deleted is read to its end before the yes counts
  Press("More below");
  Press("Delete storage and sign out");
  ExpectAsked("sign_out delete_storage_and_sign_out " + std::to_string(Version()));
  Says_("sign_out", R"("step_id":"done")");
  Expect(Until([&] { return signedOut; }), "the app is signed out");
}

void LockedKeysOpenWithThisComputersUnlock(Shell& shell) {
  ShellState locked;
  locked.reason = "locked";
  locked.action = "unlock";
  locked.lock.needsPass = true;
  shell.host.ShowPreview(locked);
  {
    Shown screen(shell, "ST3");
    Type("", "passphrase");
    Press("Unlock");
    ExpectAsked("daemon unlock passphrase");
    locked.actionError = "wrong_pass";
    ExpectNotShown("That isn’t your passphrase for ur.");
    shell.host.ShowPreview(locked);
    ExpectShown("That isn’t your passphrase for ur.");
  }
  shell.host.ShowPreview(ShellState{});
}

void WhoCanReadIsReadAndAgreedToOrNot(Shell& shell) {
  Shown screen(shell, "disclosures");
  const std::string rows = OneRow(
      R"({"key":"d1","version":1,"group_id":"yours","disclosure_id":"x","label_text":"A search service","summary":"It reads what is searched for.","standing_id":"needed"})");
  Says_("disclosures", kContent + "," + rows);
  PressRow("A search service");
  ExpectAsked("disclosures open d1");
  const std::string detail =
      R"("detail":{"version":3,"key":"d1","group_id":"yours","standing_id":"needed","can_acknowledge":true,"text":{"id":"x","label_text":"A search service","summary":"It reads what is searched for.","asks":true,"asks_text":"May it be sent?"}})";
  Says_("disclosures", kContent + "," + rows + "," + detail);
  ExpectShown("May it be sent?");
  Press("I understand");
  Expect(WasAsked("disclosures acknowledge 3"), "asked: acknowledge what was read");
  ExpectNotShown("The acknowledgment may have been saved.");
  Says_("disclosures", kContent + "," + rows + "," + detail + R"(,"notice_id":"failed")");
  ExpectShown("The acknowledgment may have been saved.");
}

void ASecondDeviceIsLetInByTheNumberBothShow(Shell& shell) {
  {
    Shown devices(shell, "other_devices");
    Says_("waiting_devices", R"("rows":[{"key":"w1","name":"Tablet","created_at_millis":1}])");
    PressRow("Tablet");
    ExpectAsked("waiting_devices open w1");
    ExpectNotShown("This device can’t be approved. Sign out there, and sign in again.");
    Says_("waiting_devices",
          R"("rows":[{"key":"w1","name":"Tablet"}],"error_id":"unproven","error_name":"Tablet")");
    ExpectShown("This device can’t be approved. Sign out there, and sign in again.");
  }
  Shown approval(shell, "pending_approvals");
  const std::string detail =
      R"("detail":{"version":4,"key":"a1","kind_id":"device","device_name":"Tablet","safety_number":"482139827612345","asks_compare":true,"offers_approve":true,"can_deny":true)";
  Says_("approvals", kContent + "," + detail + "}");
  ExpectShown("48213");
  Flip("I compared the safety number");
  ExpectAsked("approvals set_compared on");
  Says_("approvals", kContent + "," + detail + R"(,"compared":true,"can_approve":true})");
  Press("Approve");
  ExpectAsked("approvals decide approve");
  ExpectNotShown("It was not let in.");
  Says_("approvals", kContent + "," + detail + R"(,"compared":true,"can_approve":true},"outcome_id":"failed","outcome_text":"It was not let in.")");
  ExpectShown("It was not let in.");
}

void ALostDeviceIsRemoved(Shell& shell) {
  Shown screen(shell, "other_devices");
  const std::string rows = OneRow(R"({"key":"d2","version":1,"name":"Old laptop","can_revoke":true})");
  Says_("other_devices", kContent + "," + rows);
  PressRow("Old laptop");
  ExpectAsked("other_devices choose d2");
  const std::string removal =
      kContent + "," + rows +
      R"(,"revocation":{"version":7,"device_key":"d2","device_name":"Old laptop","step_id":"plan","can_revoke":true})";
  Says_("other_devices", removal);
  Press("Revoke");
  Confirm();
  ExpectAsked("other_devices revoke 7");
  ExpectNotShown("Only an Owner can remove it.");
  Says_("other_devices",
        kContent + "," + rows +
            R"(,"revocation":{"version":8,"device_key":"d2","device_name":"Old laptop","step_id":"refused","can_revoke":true,"refusal_id":"x","refusal_text":"Only an Owner can remove it."})");
  ExpectShown("Only an Owner can remove it.");
}

void AnAgentsAskIsAnsweredYesOrNo(Shell& shell) {
  for (const std::string decision : {"approve", "deny"}) {
    Shown screen(shell, "pending_approvals");
    const std::string detail =
        R"("detail":{"version":2,"key":"a2","kind_id":"request","text":"Raise the spending limit to $20","offers_approve":true,"can_approve":true,"can_deny":true})";
    Says_("approvals", kContent + "," + detail);
    ExpectShown("Raise the spending limit to $20");
    Press(decision == "approve" ? "Approve" : "Deny");
    ExpectAsked("approvals decide " + decision);
    ExpectNotShown("The answer was not taken.");
    Says_("approvals", kContent + "," + detail + R"(,"outcome_id":"failed","outcome_text":"The answer was not taken.")");
    ExpectShown("The answer was not taken.");
  }
}

void AMessageIsSentTheTurnStoppedAndGoneOnWith(Shell& shell) {
  Shown screen(shell, "T1");
  const std::string run = kContent + R"(,"draft":"Plan the week","draft_version":1)";
  Says_("bot_run", run + R"(,"can_send":true)");
  Press("Send");
  ExpectAsked("bot_run send");
  Says_("bot_run", run + R"(,"can_stop":true)");
  OpenMenu("Stop");
  Press("Stop");
  ExpectAsked("bot_run stop_turn");
  Says_("bot_run", run + R"(,"can_go_on":true,"session":{"agent_id":"a","run_id":"r","cut_off":true})");
  Press("Go on");
  Expect(Until([] {
           std::scoped_lock held(core().lock);
           for (const auto& each : core().asked)
             if (each.rfind("bot_run go_on", 0) == 0) return true;
           return false;
         }),
         "asked: go on");
  ExpectNotShown("Your message wasn’t sent");
  Says_("bot_run", run + R"(,"notice":{"id":"send_failed"})");
  ExpectShown("Your message wasn’t sent");
}

void AnAgentsQuestionIsAnsweredAlsoAfterARestart(Shell& shell) {
  const std::string question =
      R"("read":{"state":"content"},"agent_id":"a","run_id":"r","questions":[{"key":"q1","version":1,"state":"waiting","can_send":true,"parts":[{"question":"Which day?","options":[{"option":0,"label":"Monday"},{"option":1,"label":"Friday"}]}]}])";
  // what the app finds as it is opened: the question that was asked before
  core().snapshots["run_questions"] = "{\"version\":1," + question + "}";
  Shown screen(shell, "T1");
  Says_("bot_run", kContent + R"(,"session":{"agent_id":"a","run_id":"r"})");
  Says_("run_questions", question);
  ExpectShown("Which day?");
  PressRow("Friday");
  ExpectAsked("run_questions choose q1 0 1 on");
  Press("Send");
  ExpectAsked("run_questions send q1");
  ExpectNotShown("offline. Nothing was done.");
  Says_("run_questions",
        R"("read":{"state":"content"},"agent_id":"a","run_id":"r","questions":[{"key":"q1","version":2,"state":"waiting","failed_reason":"offline","can_send":true,"parts":[{"question":"Which day?"}]}])");
  ExpectShown("offline. Nothing was done.");
}

void TheSearchTermsAreAcceptedAndARefusalIsSaid(Shell& shell) {
  Shown screen(shell, "T7");
  const std::string terms =
      kBalance +
      R"(,"terms_read":{"state":"content"},"terms_version":"v1","terms_text":"Searches are sent to a search service.","terms_may_accept":true)";
  Says_("compute", terms);
  ExpectShown("Searches are sent to a search service.");
  Press("Accept the terms");
  ExpectAsked("compute accept_terms v1");
  ExpectNotShown("The terms weren’t accepted.");
  Says_("compute", terms + R"(,"accept_state":"failed","accept_error_id":"offline")");
  ExpectShown("The terms weren’t accepted.");
}

void WhatIsLeftOpenIsFinishedDroppedAndBroughtBack(Shell& shell) {
  Shown screen(shell, "T35");
  const std::string row =
      R"({"key":"l1","version":1,"revision":"r1","kind":"branch","title":"A branch of work","can_finish":true,"can_drop":true})";
  const std::string list = kContent + R"(,"open_count":1,)" + OneRow(row);
  Says_("left_open", list);
  PressRow("A branch of work");
  ExpectAsked("left_open open_item l1");
  Says_("left_open", list + R"(,"item":{"row":)" + row + "}");
  Press("Finish");
  ExpectAsked("left_open finish l1 r1");
  Press("Drop");
  ExpectAsked("left_open drop l1 r1");
  Says_("left_open", list + R"(,"item":{"row":{"key":"l1","version":2,"revision":"r2","title":"A branch of work","can_restore":true}},"outcome":{"id":"failed"})");
  Press("Restore");
  ExpectAsked("left_open restore l1 r2");
}

void AnAttachedRunAsksAndIsAnswered(Shell& shell) {
  Shown screen(shell, "T19");
  const std::string row =
      R"({"key":"h1","version":1,"harness":"Codex","device":"Desk","task":"Tidy the tests","state":"needs_you"})";
  const std::string list = kContent + R"(,"run_count":1,)" + OneRow(row);
  Says_("attached_runs", list);
  PressRow("Tidy the tests");
  ExpectAsked("attached_runs open_run h1");
  const std::string run =
      R"("run":{"key":"h1","harness":"Codex","device":"Desk","task":"Tidy the tests","state":"needs_you","prompt":{"id":"p1","text":"Run the tests?","device":"Desk","state":"answer","can_answer":true}})";
  Says_("attached_runs", list + "," + run);
  ExpectShown("Run the tests?");
  Press("Allow");
  ExpectAsked("attached_runs answer h1 p1 allow");
  ExpectNotShown("offline. Nothing was done.");
  Says_("attached_runs",
        list +
            R"(,"run":{"key":"h1","harness":"Codex","task":"Tidy the tests","state":"needs_you","failed_act":"answer","failed_reason":"offline"})");
  ExpectShown("offline. Nothing was done.");
}

void ProIsBoughtFromItsSheetAndARefusalIsSaid(Shell& shell) {
  shell.sdk.SignedInForTests(urnet::Api(Handle()));
  urnw::SubscriptionBalanceStore balance(shell.sdk);
  Gtk::Window window;
  window.present();
  urnw::UpgradeSheet sheet(window, shell.sdk, balance);
  sheet.Open();
  sheet.present();
  ExpectNotShown("Payments are closed for now.");
  Press("Subscribe");
  Expect(Until([] {
           std::scoped_lock held(core().lock);
           for (const auto& each : core().asked)
             if (each.rfind("api checkout ", 0) == 0 && each.find("yearly") != std::string::npos)
               return true;
           return false;
         }),
         "asked: a checkout for the yearly plan");
  ExpectShown("Payments are closed for now.");
}

struct Case {
  const char* name;
  void (*run)(Shell&);
};
const Case kCases[] = {
    {"AListIsUnblockedFromItsRow", AListIsUnblockedFromItsRow},
    {"WhatIsTypedIsSearchedAndTheMatchIsShown", WhatIsTypedIsSearchedAndTheMatchIsShown},
    {"AMessageIsSentAndARefusalIsSaid", AMessageIsSentAndARefusalIsSaid},
    {"MailThatCameIsListedAndReadOnItsPage", MailThatCameIsListedAndReadOnItsPage},
    {"TheFirstAddressIsChosenAndMade", TheFirstAddressIsChosenAndMade},
    {"AnotherInboxIsMade", AnotherInboxIsMade},
    {"AnInboxIsChangedAndRemoved", AnInboxIsChangedAndRemoved},
    {"WhatIsStoredIsShownAndItsCapIsSaved", WhatIsStoredIsShownAndItsCapIsSaved},
    {"TheStorageIsExportedToAFolder", TheStorageIsExportedToAFolder},
    {"AnExportIsBroughtBack", AnExportIsBroughtBack},
    {"TheStorageIsMovedAwayAndBroughtHome", TheStorageIsMovedAwayAndBroughtHome},
    {"AnExportIsBroughtIntoTheStorageInUse", AnExportIsBroughtIntoTheStorageInUse},
    {"ACopyIsKeptAndTakesTheLostDevicesPlace", ACopyIsKeptAndTakesTheLostDevicesPlace},
    {"TheBalanceAndWhereTheMoneyWentAreShown", TheBalanceAndWhereTheMoneyWentAreShown},
    {"AComputePlanIsChosenAndARefusalIsSaid", AComputePlanIsChosenAndARefusalIsSaid},
    {"AnotherPlanFromTheNextMonthIsAskedFor", AnotherPlanFromTheNextMonthIsAskedFor},
    {"PayAsYouGoIsTurnedOnAndOffAndItsLimitSet", PayAsYouGoIsTurnedOnAndOffAndItsLimitSet},
    {"SigningOutAsksSignsOutAndSaysWhyNot", SigningOutAsksSignsOutAndSaysWhyNot},
    {"LockedKeysOpenWithThisComputersUnlock", LockedKeysOpenWithThisComputersUnlock},
    {"WhoCanReadIsReadAndAgreedToOrNot", WhoCanReadIsReadAndAgreedToOrNot},
    {"ASecondDeviceIsLetInByTheNumberBothShow", ASecondDeviceIsLetInByTheNumberBothShow},
    {"ALostDeviceIsRemoved", ALostDeviceIsRemoved},
    {"AnAgentsAskIsAnsweredYesOrNo", AnAgentsAskIsAnsweredYesOrNo},
    {"AMessageIsSentTheTurnStoppedAndGoneOnWith", AMessageIsSentTheTurnStoppedAndGoneOnWith},
    {"AnAgentsQuestionIsAnsweredAlsoAfterARestart", AnAgentsQuestionIsAnsweredAlsoAfterARestart},
    {"TheSearchTermsAreAcceptedAndARefusalIsSaid", TheSearchTermsAreAcceptedAndARefusalIsSaid},
    {"WhatIsLeftOpenIsFinishedDroppedAndBroughtBack", WhatIsLeftOpenIsFinishedDroppedAndBroughtBack},
    {"AnAttachedRunAsksAndIsAnswered", AnAttachedRunAsksAndIsAnswered},
    {"ProIsBoughtFromItsSheetAndARefusalIsSaid", ProIsBoughtFromItsSheetAndARefusalIsSaid},
    {"ADeviceIsSetUpAndShowsItsWords", ADeviceIsSetUpAndShowsItsWords},
    {"TheSetUpOpenedAgainShowsWhereItStood", TheSetUpOpenedAgainShowsWhereItStood},
    {"TheWordsAloneAreEnteredAndAWrongOneIsSaid", TheWordsAloneAreEnteredAndAWrongOneIsSaid},
    {"ADeviceWithLostKeysOpensWithItsCodeOrStartsNew", ADeviceWithLostKeysOpensWithItsCodeOrStartsNew},
};

}  // namespace

extern "C" int __wrap_main(int argc, char** argv) {
  gtk_disable_setlocale();
  if (!gtk_init_check()) {
    std::printf("skipped: no display\n");
    return 77;
  }
  adw_init();
  Gtk::init_gtkmm_internals();
  press::EnsureKitCss();
  const std::string only = argc > 1 ? argv[1] : "";
  for (const Case& each : kCases) {
    if (!only.empty() && only != each.name) continue;
    const int before = failures();
    std::printf("---- %s\n", each.name);
    std::fflush(stdout);
    Shell shell;  // nothing of one case is there in the next
    each.run(shell);
    std::printf("%s %s\n", failures() == before ? "PASSED" : "FAILED", each.name);
  }
  std::printf("%d failed\n", failures());
  return failures() ? 1 : 0;
}
