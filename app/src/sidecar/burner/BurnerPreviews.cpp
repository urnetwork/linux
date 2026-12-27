// Burner's screens with values written here, to look at without an account or a
// network (URNETWORK_PREVIEW_UI=sidecar.burner.<name>; bin/linux-check --screens).
// Compiled into a developer's build alone (the developer_shell option): no person ever
// sees these.
// SPDX-License-Identifier: MPL-2.0
#include "sidecar/burner/BurnerPreviews.hpp"

#include <string>

#include "sidecar/bot/compute/PlanParts.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"

namespace urnw::sidecar::burner {
namespace {

std::string FullHome() {
  return std::string("{\"version\":1,") + kContent + R"(,"body":"mail","indexer":"standing",
    "can_add_inbox":true,"can_write":true,"inbox_count":4,"group_count":2,"category_count":4,"burned_count":2,
    "inbox_list":)" +
         List(4) + R"(,"inboxes":[
      {"key":"all","version":1,"kind":"all","receives":true,"unread":{"count":14}},
      {"key":"sam@lee.ur.xyz","version":1,"kind":"main","address":"sam@lee.ur.xyz","name":"sam@lee.ur.xyz","receives":true,"unread":{"count":9}},
      {"key":"news@lee.ur.xyz","version":1,"kind":"own","address":"news@lee.ur.xyz","name":"Newsletters","receives":true,"unread":{"count":999,"more":true}},
      {"key":"admin@lee.ur.xyz","version":1,"kind":"admin","address":"admin@lee.ur.xyz","name":"admin@lee.ur.xyz","receives":true,"unread":{"count":0}}],
    "group_list":)" +
         List(2) + R"(,"groups":[
      {"key":"family@lee.ur.xyz","version":1,"kind":"group","address":"family@lee.ur.xyz","name":"Family","receives":true,"unread":{"count":2},"you":true,"people":["dana","mo"],"others_count":2,"manages":true},
      {"key":"club@lee.ur.xyz","version":1,"kind":"group","address":"club@lee.ur.xyz","name":"club@lee.ur.xyz","receives":true,"unread":{"count":0},"you":true}],
    "category_list":)" +
         List(4) + R"(,"categories":[
      {"key":"p4k2.lee.ur.xyz","version":1,"address":"shop@p4k2.lee.ur.xyz","sites":["shop.example","market.example"],"more_sites_count":3,"site_count":5,"has_password":true,"has_code":true,"has_notes":true,"unread":{"count":3}},
      {"key":"t9m1.lee.ur.xyz","version":1,"address":"bank@t9m1.lee.ur.xyz","sites":["bank.example"],"site_count":1,"has_password":true,"has_passkey":true,"unread":{"count":0}},
      {"key":"w3q8.lee.ur.xyz","version":1,"address":"travel@w3q8.lee.ur.xyz","sites":["trains.example"],"site_count":1,"has_password":true,"paused":true},
      {"key":"z5r7.lee.ur.xyz","version":1,"address":"z5r7.lee.ur.xyz","site_count":0}],
    "burned_list":)" +
         List(0) + R"(,"burned":[],
    "codes":[{"category_key":"p4k2.lee.ur.xyz","code":"418302","code_text":"418 302"}]})";
}

const char* const kOutbox = R"({"version":1,"count":2,"state":"waiting"})";
const char* const kRecords = R"({"version":1,"need_count":1,"can_turn_on":false})";

void AddHome(Areas& areas, const std::string& name, const std::string& home,
             const std::string& outbox = {}, const std::string& records = {},
             const MakesSuggestion& suggests = {}) {
  areas.AddPreview("burner." + name,
                   {Section::Burner,
                    [home, outbox, records, suggests](const ScreenContext& context) {
                      return PreviewHome(context, home, outbox, records, suggests);
                    },
                    {}});
}

}  // namespace

void AddPreviews(Areas& areas) {
  AddHome(areas, "home", FullHome(), kOutbox, kRecords);
  // everybody is told of it, before it receives and after
  const auto withNotice = [](const std::string& notice) {
    std::string home = FullHome();
    return home.insert(home.size() - 1, ",\"indexer_notice\":" + notice);
  };
  AddHome(areas, "home-indexer-notice",
          withNotice(RentedNotice(",\"receives_from_millis\":" + Ago(-60 * 19))), kOutbox, kRecords);
  AddHome(areas, "home-indexer-restarted",
          withNotice(RentedNotice(
              R"(,"receiving":true,"restarted":true,"started_by_device":"sam-desktop")")));
  AddHome(areas, "home-indexer-restarted-unnamed",
          withNotice(RentedNotice(R"(,"receiving":true,"restarted":true)")));
  AddHome(areas, "home-loading", R"({"version":1,"read":{"state":"loading","stale":"none"}})");
  AddHome(areas, "home-failed",
          R"({"version":1,"read":{"state":"failed","stale":"none","can_retry":true}})");
  const std::string first =
      std::string("{\"version\":1,") + kContent +
      R"(,"body":"mail","indexer":"none","indexer_ask":"set_up",
    "offers_send_when_approved":true,"send_when_approved":false,"inbox_count":1,
    "create":{"text":"sam","fill_number":1,"suffix":"@lee.ur.xyz","check":"available","can_create":true},
    "inbox_list":)" +
      List(1) +
      R"(,"inboxes":[{"key":"admin@lee.ur.xyz","version":1,"kind":"admin","address":"admin@lee.ur.xyz","name":"admin@lee.ur.xyz","receives":true,"unread":{"count":0}}]})";
  AddHome(areas, "home-first", first);
  AddHome(areas, "home-first-suggested", first, {}, {}, bot::BurnerSuggestion(areas));
  AddHome(areas, "home-first-taken",
          std::string("{\"version\":1,") + kContent +
              R"(,"body":"mail","indexer":"unknown","indexer_ask":"set_up",
    "create":{"text":"info","fill_number":1,"suffix":"@a-long-network-name-of-a-company.ur.xyz","check":"failed","result":"waiting","can_create":true}})");
  const std::string longName(kLongName);
  AddHome(areas, "home-long-address",
          std::string("{\"version\":1,") + kContent + R"(,"body":"mail","create":{"text":")" +
              longName + R"(","fill_number":1,"suffix":")" + kLongEnding +
              R"(","check":"available","can_create":true},"inbox_count":1,"inbox_list":)" +
              List(1) + R"(,"inboxes":[{"key":"l1","version":1,"kind":"own","address":")" +
              longName + kLongEnding + R"(","name":")" + longName + kLongEnding +
              R"(","receives":true,"unread":{"count":3}}]})");
  AddHome(areas, "home-elsewhere",
          std::string("{\"version\":1,") + kContent + R"(,"body":"elsewhere",
    "receiver":{"mode":"elsewhere","name":"sam-laptop","can_pair":true,"can_store_indexer":true}})");
  AddHome(areas, "home-off", std::string("{\"version\":1,") + kContent + R"(,"body":"off"})", {},
          R"({"version":1,"need_count":0,"can_turn_on":true})");
  // an Owner or Admin turned it off for the whole network
  const std::string turnedOff =
      std::string("{\"version\":1,") + kContent + R"(,"body":"off","turned_off":true})";
  AddHome(areas, "home-turned-off", turnedOff, {},
          R"({"version":1,"need_count":0,"mail_state":"off","turned_off":true,"can_turn_on":true})");
  AddHome(areas, "home-turned-off-member", turnedOff, {},
          R"({"version":1,"need_count":0,"mail_state":"off","turned_off":true})");
  // the same with addresses, which stay with their mail and logins under it
  std::string kept = FullHome();
  const std::string writes = R"("can_add_inbox":true,"can_write":true,)";
  if (const size_t at = kept.find(writes); at != std::string::npos) kept.erase(at, writes.size());
  kept.insert(kept.size() - 1, R"(,"turned_off":true)");
  AddHome(areas, "home-turned-off-mail", kept, kOutbox,
          R"({"version":1,"need_count":0,"mail_state":"off","turned_off":true,"can_turn_on":true})");
  AddHome(areas, "home-turned-off-mail-member", kept, {},
          R"({"version":1,"need_count":0,"mail_state":"off","turned_off":true})");
  // this device was just allowed to receive
  std::string starts = FullHome();
  starts.insert(starts.size() - 1, R"(,"starts_at_millis":)" + Ago(-10));
  AddHome(areas, "home-starts", starts);
  // the logins the person saved stay theirs while mail is off
  const std::string off = std::string("{\"version\":1,") + kContent + R"(,"body":"off")";
  const std::string saved = R"("logins":[
      {"key":"e1","version":1,"page_key":"login:e1","name":"Bank","username":"sam","has_password":true,"has_code":true},
      {"key":"e2","version":1,"page_key":"login:e2","name":"","username":"sam@example.com","has_password":true,"has_notes":true},
      {"key":"e3","version":1,"page_key":"login:e3","name":"Market","username":"sam","has_passkey":true},
      {"key":"e4","version":1,"page_key":"login:e4","name":"Old forum","username":"lee","has_password":true,"group":"archived"}])";
  AddHome(areas, "home-off-logins",
          off + R"(,"login_count":4,"add_login_key":"logins","login_list":)" + List(4) + "," +
              saved + "}",
          {}, R"({"version":1,"need_count":0,"can_turn_on":true})");
  std::string many;
  for (int at = 1; at <= 14; ++at) {
    const std::string key = std::to_string(at);
    many += std::string(at == 1 ? "" : ",") + R"({"key":"e)" + key +
            R"(","version":1,"page_key":"login:e)" + key + R"(","name":"site-)" + key +
            R"(.example","username":"sam","has_password":true})";
  }
  AddHome(areas, "home-off-many",
          off + R"(,"login_count":14,"add_login_key":"logins","login_list":)" + List(14) +
              R"(,"logins":[)" + many + "]}");
  AddHome(areas, "home-off-no-match",
          off + R"(,"query":"zebra","login_count":14,"add_login_key":"logins"})");
  AddHome(areas, "home-off-never", off + R"(,"logins_need_mail":true})", {},
          R"({"version":1,"need_count":0,"can_turn_on":true})");
  AddHome(areas, "home-rules",
          off + R"(,"rules":{"state_id":"turn_on","is_admin":true,"can_turn_on":true,"pausing_count":2,"error_id":"failed"}})");
  AddHome(areas, "home-rules-ask", off + R"(,"rules":{"state_id":"ask_admin"}})");
  AddHome(areas, "home-off-not-read", off + R"(,"logins_error_id":"MAIL_OFFLINE"})");
  AddHome(areas, "home-off-not-consented", off + R"(,"logins_error_id":"MAIL_NOT_CONSENTED"})");
  std::string beside = FullHome();
  beside.insert(beside.size() - 1, R"(,"login_count":4,"login_list":)" + List(4) + "," + saved);
  AddHome(areas, "home-logins", beside);
  std::string offline = FullHome();
  offline.replace(
      offline.find(kContent), std::string(kContent).size(),
      R"("read":{"state":"content","stale":"offline","can_retry":true,"updated_at_millis":)" +
          Ago(60 * 24 * 6) +
          R"(},"receiver":{"mode":"paired","name":"sam-laptop","online":false,"offline_since_millis":)" +
          Ago(60 * 24 * 6) + "}");
  AddHome(areas, "home-offline", offline);
  std::string sheet = FullHome();
  sheet.insert(
      sheet.size() - 1,
      R"(,"offers_send_when_approved":true,"new_inbox":{"form":{"text":"info","fill_number":1,
    "suffix":"@lee.ur.xyz","check":"taken"},"display_name":"Work","in_all_inboxes":true})");
  AddHome(areas, "home-new-inbox", sheet);
  AddPagePreviews(areas, [](const ScreenContext& context) {
    return PreviewHome(context, FullHome(), kOutbox, kRecords);
  });
}

}  // namespace urnw::sidecar::burner
