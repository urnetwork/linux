// Burner's pages with values written here, beside its home (BurnerPreviews.cpp).
// Compiled into a developer's build alone (the developer_shell option): no person ever
// sees these.
// SPDX-License-Identifier: MPL-2.0
#include <functional>
#include <string>
#include <utility>

#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerPreviews.hpp"
#include "sidecar/burner/BurnerScreens.hpp"

namespace urnw::sidecar::burner {
namespace {

std::string With(const std::string& more) {
  return std::string("{\"version\":1,") + kContent + "," + more + "}";
}
std::string Only(const std::string& read) { return R"({"version":1,"read":)" + read + "}"; }

const char* const kReading = R"({"state":"loading","stale":"none"})";
const char* const kEmpty = R"({"state":"empty","stale":"none"})";
const char* const kFailed = R"({"state":"failed","stale":"none","can_retry":true})";
const char* const kRefused = R"({"state":"not_allowed","stale":"none"})";

// ---- mail ------------------------------------------------------------------------------

std::string MailRowOf(int at, const std::string& sender, const std::string& subject,
                      const std::string& snippet, int64_t minutes, const std::string& more = {}) {
  return R"({"key":"m)" + std::to_string(at) + R"(","version":1,"sender_name":")" + sender +
         R"(","sender_address":"hello@example.com","sender_initial":")" + sender.substr(0, 1) +
         R"(","sender_color":)" + std::to_string(at) + R"(,"subject":")" + subject +
         R"(","snippet":")" + snippet + R"(","time_millis":)" + Ago(minutes) + more + "}";
}

const char* const kChips = R"("chips":[{"address":"sam@lee.ur.xyz","name":"sam@lee.ur.xyz"},
  {"address":"news@lee.ur.xyz","name":"Newsletters"},{"address":"family@lee.ur.xyz","name":"Family"}])";

std::string AllMail() {
  std::string rows =
      MailRowOf(
          1, "Shop Example", "Your sign-in code",
          "Enter this code to finish signing in. It works for ten minutes.", 4,
          R"(,"unread":true,"code":"418302","code_text":"418 302","inbox_name":"shop@p4k2.lee.ur.xyz")") +
      "," +
      MailRowOf(
          2, "Dana Lee", "Saturday", "Shall we take the early train? I can bring the tickets.", 38,
          R"(,"unread":true,"flagged":true,"attachment_count":2,"inbox_name":"sam@lee.ur.xyz")") +
      "," +
      MailRowOf(3, "Trains Example with a very long name for a sender", "Your booking is changed",
                "The 08:14 now leaves from platform 4. Nothing else changes.", 60 * 26,
                R"(,"inbox_name":"travel@w3q8.lee.ur.xyz")") +
      "," + MailRowOf(4, "", "", "", 60 * 27, R"(,"inbox_name":"sam@lee.ur.xyz")");
  for (int at = 5; at < 45; ++at) {
    rows += "," + MailRowOf(at, "Newsletter " + std::to_string(at),
                            "This week, number " + std::to_string(at),
                            "Five things to read, and one to skip.", 60 * 24 * at,
                            R"(,"inbox_name":"Newsletters")");
  }
  return rows;
}

std::string MailList(const std::string& read, const std::string& more = {}) {
  return R"({"version":1,"read":)" + read +
         R"(,"place":"all","folder":"inbox","receives":true,"unread":{"count":14},"can_manage":true,)" +
         kChips + R"(,"list":)" + List(44, true) + R"(,"rows":[)" + AllMail() +
         R"(],"days":[{"day":"today","count":2},{"day":"yesterday","count":2},{"day":"week","count":2},{"day":"2025-12","count":38}])" +
         more + "}";
}

const char* const kLetter = R"(
      {"block":0,"text":"Shall we take the early train? I can bring the tickets."},
      {"block":1,"text":"The times are on "},{"block":1,"text":"the station's page","url":"https://trains.example/times?day=saturday","host":"trains.example"},{"block":1,"text":", and the café opens at seven."},
      {"block":2,"text":"Dana"})";
// a code on a line of its own, among words that read from the right and then from the left
const char* const kDigitLetter = R"(
      {"block":0,"text":"رمز تسجيل الدخول:\n418 302\nصالح لمدة عشر دقائق."},
      {"block":1,"text":"Your code:\n418 302\nor call\n+1 555 010 99 88\nIt works for ten minutes."})";

std::string Message(const std::string& more, const std::string& letter = kLetter,
                    const std::string& subject = "Saturday, and the tickets for the early train") {
  return With(
      R"("id":"m2","message":{"id":"m2","sender_name":"Dana Lee","sender_address":"dana@example.com",
    "sender_initial":"D","sender_color":3,"subject":")" +
      subject + R"(","time_millis":)" + Ago(38) +
      R"(,"address":"sam@lee.ur.xyz","unread":false,"flagged":true,"label":"validated")" + more +
      R"(},
    "content":{"parts":[)" +
      letter + R"(],
      "headers":[{"name":"From","value":"Dana Lee <dana@example.com>"},{"name":"To","value":"sam@lee.ur.xyz"},{"name":"Message-ID","value":"<4f2a@example.com>"}]},
    "file_count":2,"file_byte_count":1240000,"file_list":)" +
      List(2) + R"(,"files":[
      {"key":"f1","version":1,"number":1,"name":"tickets.pdf","type":"application/pdf","kind":"document","byte_count":240000,"format":"PDF","can_save":true,"can_open":true},
      {"key":"f2","version":1,"number":2,"name":"a photo with a long name from the station.jpg","type":"image/jpeg","kind":"image","byte_count":1000000,"format":"JPEG","can_save":true,"can_open":true}],
    "bar":[{"act":"reply"},{"act":"archive","leaves":true},{"act":"trash","leaves":true},{"act":"unread"}],
    "menu":[{"act":"forward"},{"act":"unflag"},{"act":"spam","leaves":true}])");
}

// A message as it was sent: its blocks, and what else its snapshot says.
std::string Sent(const std::string& blocks, const std::string& more,
                 const std::string& leftOut = {}, const std::string& files = {}) {
  return With(
      R"("id":"m2","message":{"id":"m2","sender_name":"Trains Example","sender_address":"news@trains.example",
    "sender_initial":"T","sender_color":1,"subject":"Your journey on Saturday","time_millis":)" +
      Ago(38) + R"(,"address":"sam@lee.ur.xyz","label":"validated"},"content":{"left_out":")" +
      leftOut + R"(","blocks":[)" + blocks +
      R"(],"headers":[{"name":"From","value":"Trains Example <news@trains.example>"}]},
    "bar":[{"act":"reply"},{"act":"archive","leaves":true},{"act":"trash","leaves":true},{"act":"unread"}],
    "menu":[{"act":"forward"},{"act":"flag"},{"act":"spam","leaves":true}],"can_show_as_text":true)" +
      more + files);
}

const char* const kSentBlocks = R"(
  {"kind":"heading","level":1,"spans":[{"text":"Your journey on Saturday"}]},
  {"kind":"paragraph","spans":[{"text":"Hello Sam, your train leaves at "},{"text":"08:14","bold":true},{"text":" from "},{"text":"platform 4","italic":true},{"text":", not "},{"text":"platform 2","strike":true},{"text":". See "},{"text":"trains.example/times","link":{"number":1,"url":"https://click.mailer.example/r/77","host":"click.mailer.example","other_host":"trains.example"}},{"text":" for more."}]},
  {"kind":"picture","picture":{"number":1,"text":"The station in the morning","width":480,"height":270,"inside":true}},
  {"kind":"heading","level":3,"spans":[{"text":"What to bring"}]},
  {"kind":"item","list":1,"number":1,"spans":[{"text":"Your ticket, on paper or on your phone"}]},
  {"kind":"item","list":1,"number":2,"spans":[{"text":"The code "},{"text":"KX-41 7","code":true}]},
  {"kind":"item","list":2,"spans":[{"text":"It opens the gate, and it works for the whole day, also if you leave the station and come back later"}]},
  {"kind":"paragraph","list":1,"spans":[{"text":"The gate closes two minutes before."}]},
  {"kind":"rule"},
  {"kind":"pre","spans":[{"text":"08:14  Northgate\n09:02  Lakeside\n09:41  Harbour"}]},
  {"kind":"picture","picture":{"number":5,"text":"A map of the way to platform 4","inside":false,"host":"img.trains.example"}},
  {"kind":"paragraph","quote":1,"spans":[{"text":"On Monday you wrote:"}]},
  {"kind":"paragraph","quote":2,"spans":[{"text":"Is the early train still running?"}]},
  {"kind":"paragraph","quote":1,"spans":[{"text":"I would like two seats by the window."}]},
  {"kind":"paragraph","spans":[{"text":"Questions? "},{"text":"Write to us","link":{"number":2,"url":"","mail_to":{"to":["help@trains.example"],"subject":"My journey"}}}]})";
const char* const kSentRightBlocks = R"(
  {"kind":"heading","level":2,"right_to_left":true,"spans":[{"text":"رحلتك يوم السبت"}]},
  {"kind":"paragraph","right_to_left":true,"spans":[{"text":"مرحبا سام، يغادر قطارك في الساعة "},{"text":"08:14","bold":true},{"text":" من الرصيف 4."}]},
  {"kind":"paragraph","right_to_left":true,"spans":[{"text":"418 302"}]},
  {"kind":"item","list":1,"number":1,"right_to_left":true,"spans":[{"text":"تذكرتك"}]},
  {"kind":"item","list":1,"number":2,"right_to_left":true,"spans":[{"text":"بطاقة هويتك"}]},
  {"kind":"paragraph","quote":1,"right_to_left":true,"spans":[{"text":"هل ما زال القطار المبكر يعمل؟"}]},
  {"kind":"paragraph","quote":1,"spans":[{"text":"Is the early train still running?"}]},
  {"kind":"paragraph","spans":[{"text":"Trains Example"}]})";
const char* const kSentPictures = R"(
  {"kind":"paragraph","spans":[{"text":"Three pictures from the platform."}]},
  {"kind":"picture","picture":{"number":3,"text":"The clock","width":320,"height":200,"inside":true}},
  {"kind":"picture","picture":{"number":2,"text":"The old engine","inside":true}},
  {"kind":"picture","picture":{"number":4,"text":"The new timetable","inside":false,"host":"img.trains.example"},"link":{"number":1,"url":"https://trains.example/times","host":"trains.example"}})";
const char* const kOddFiles = R"(,"file_count":2,"file_byte_count":2240000,"files":[
      {"key":"f1","version":1,"number":1,"name":"tickets.pdf","type":"application/pdf","kind":"document","byte_count":240000,"format":"PDF","can_save":true,"can_open":true},
      {"key":"f2","version":1,"number":2,"name":"invoice.pdf","type":"application/pdf","kind":"program","byte_count":2000000,"format":"EXE","name_format":"PDF","disagrees":true,"runs":true,"can_save":true}],"file_list":)";

// ---- compose ------------------------------------------------------------------------------

std::string Form(const std::string& more) {
  return With(R"("kind":"new","state":"form","start_number":1,"from":"sam@lee.ur.xyz",
    "froms":["sam@lee.ur.xyz","news@lee.ur.xyz"],"recipient_max_count":100,"can_discard":true)" +
              more);
}

const char* const kBadTo = R"(,
    "to":{"entered":[{"address":"dana@example.com"},{"address":"mo@example","bad":true}],"typed":{"text":"","number":1}})";
const char* const kTo = R"(,
    "to":{"entered":[{"address":"dana@example.com"},{"address":"mo@mail.example"}],"typed":{"text":"","number":1}})";
const char* const kFields = R"(,
    "cc":{"entered":[],"typed":{"text":"","number":1}},"bcc":{"entered":[],"typed":{"text":"","number":1}},
    "subject":{"text":"Saturday","given":true,"number":1},
    "text":{"text":"The early train suits me.\n\nSam","given":true,"number":1})";

// ---- categories and groups ----------------------------------------------------------------

std::string Category(const std::string& more) {
  return With(
      R"("label":"p4k2.lee.ur.xyz","name":"p4k2.lee.ur.xyz","state":"live","created_millis":)" +
      Ago(60 * 24 * 70) + R"(,"can_manage":true,"can_add_login":true,"can_edit_logins":true,
    "addresses":[{"address":"shop@p4k2.lee.ur.xyz","label":"p4k2.lee.ur.xyz","current":true,"receives":true},
      {"address":"shop@h7d3.lee.ur.xyz","label":"h7d3.lee.ur.xyz","receives":true,"rotated_millis":)" +
      Ago(60 * 24 * 3) + R"(,"ends_millis":)" + Ago(-60 * 24 * 27) + R"(}],
    "login_count":2,"login_list":)" +
      List(2) + R"(,"logins":[
      {"key":"e1","version":1,"name":"Shop","url":"https://shop.example","username":"sam","address":"shop@p4k2.lee.ur.xyz","has_password":true,"has_notes":true,"has_code":true,"can_rotate":true,"can_end":true},
      {"key":"e2","version":1,"name":"Market","url":"https://market.example","address":"shop@p4k2.lee.ur.xyz","has_passkey":true}],
    "mail_read":{"state":"content","stale":"none"},"mail_unread":{"count":3},"mail_list":)" +
      List(1) + R"(,"mail":[)" +
      MailRowOf(1, "Shop Example", "Your sign-in code", "Enter this code to finish signing in.", 4,
                R"(,"unread":true,"code":"418302","code_text":"418 302")") +
      "]" + more);
}

const char* const kPeople =
    R"("people":{"scope":"team","read":{"state":"content","stale":"none"},"can_invite":true,"count":3,"chosen_count":2})";

std::string PeopleRows() {
  return R"("people_list":)" + List(3) + R"(,"people_rows":[
      {"key":"u4","version":1,"name":"Ana Ruiz","address":"ana@lee.ur.xyz","role":"admin","chosen":true},
      {"key":"u5","version":1,"name":"Ben","address":"ben@lee.ur.xyz","role":"member","chosen":true},
      {"key":"u6","version":1,"address":"kit@lee.ur.xyz","role":"guest"}])";
}

std::string GroupPage(const std::string& more) {
  return With(
      R"("address":"family@lee.ur.xyz","name":"Family","repo_id":"r1","receives":true,"manages":true,"can_manage":true,
    "person_count":3,"person_list":)" +
      List(3) + R"(,"persons":[
      {"key":"u1","version":1,"name":"Sam Lee","address":"sam@lee.ur.xyz","role":"owner","me":true},
      {"key":"u2","version":1,"name":"Dana Lee","address":"dana@lee.ur.xyz","role":"member","can_remove":true},
      {"key":"u3","version":1,"address":"mo@lee.ur.xyz","role":"guest","can_remove":true}],
    "mail_read":{"state":"content","stale":"none"},"mail_unread":{"count":2},"mail_list":)" +
      List(1) + R"(,"mail":[)" +
      MailRowOf(1, "Dana Lee", "Saturday", "Shall we take the early train?", 38,
                R"(,"unread":true)") +
      "]" + more);
}

std::string NewGroup(const std::string& more) {
  return With(
      R"("receiver":{"mode":"store","name":"sam-desktop","online":true},"offered":true,"private":true,
    "form":{"text":"family","fill_number":1,"suffix":"@lee.ur.xyz","check":"available","can_create":true},)" +
      std::string(kPeople) + "," + PeopleRows() + R"(,"can_create":true)" + more);
}

// ---- tools ----------------------------------------------------------------------------------

std::string Tools(const std::string& more) {
  return With(R"("target":"available","address":"sam@lee.ur.xyz","can_clean":true,"can_rule":true,"rules_on_count":1,)" + more);
}
const char* const kCalendars = R"("calendar_read":{"state":"content","stale":"none"},"calendars":[
      {"repo_id":"c1","label":"Home","calendar":"sam","host":"calendar.example","writable":true,"default":true},
      {"repo_id":"c2","label":"Work, with a name that is longer than the row has room for","host":"work.example"}])";

std::string SenderCards() {
  return R"("cards":[
      {"key":"list:news.example","name":"News Example","kind":"list","verified":true,"message_count":42,"opened_count":0,
       "subjects":["This week, number 42","This week, number 41","Our prices change in January"],
       "reason_ids":["mailing_list","never_opened"],"choice":"unsubscribe_block","primary":"unsubscribe_block"},
      {"key":"address:win@prize.example","name":"Prize Office","kind":"spam","message_count":7,"opened_count":0,
       "subjects":["You have won"],"reason_ids":["in_spam","sender_checks"],"why_id":"spam","choice":"block","primary":"block"},
      {"key":"address:lee@example.com","name":"Lee","kind":"person","verified":true,"message_count":3,"opened_count":3,
       "why_id":"not_a_list","choice":"keep","primary":"block"}])";
}

std::string Rules(const std::string& rule, const std::string& more) {
  return With(
      R"("rules":[{"key":"unopened_lists","version":1,"id":"unopened_lists","message_min_count":4,"window_days":60,"day_max_count":10,)" +
      rule + "}]" + more);
}

std::string Blocked(const std::string& more) {
  return With(
      R"("can_change":true,"blocked_count":2,"kept_count":1,"unblocked_count":1,"rule_count":1,"can_search":true,"max_count":5000,"list":)" +
      List(5, true) + R"(,"rows":[
      {"key":"list:news.example","version":1,"name":"News Example","kind":"list","state":"unsubscribed","time_millis":)" +
      Ago(300) + R"(,"can_unblock":true,"change_to":"keep"},
      {"key":"list:deals.example","version":1,"name":"Deals","kind":"list","state":"unsubscribe_failed","failure_id":"timeout","unsubscribe_url":"https://deals.example/stop","can_unblock":true},
      {"key":"address:lee@example.com","version":1,"name":"Lee","kind":"person","state":"kept","change_to":"block"},
      {"key":"list:garden.example","version":1,"name":"Garden","kind":"list","state":"unsubscribed","rule_id":"unopened_lists","can_keep":true},
      {"key":"address:mo@example.com","version":1,"name":"Mo","kind":"person","state":"unblocked"}])" +
      more);
}

// ---- the indexer ------------------------------------------------------------------------------

std::string Setup(const std::string& more) {
  return With(
      R"("indexer":"none","ask":"set_up","options_read":{"state":"content","stale":"none"},
    "options":[{"id":"computer"},{"id":"cloud"},{"id":"sellers"},{"id":"pair"},{"id":"move"}],
    "store":{"read":{"state":"content","stale":"none"},"sidecar_id":"s1","name":"sam-desktop","free_bytes":412000000000})" +
      more);
}

std::string Standing(const std::string& more) {
  return With(
      R"("indexer":"standing","domains":["lee.ur.xyz","example.com"],"inbox_count":4,"receiving":true,"serving":true,
    "can_change":true,"machine_read":{"state":"content","stale":"none"},"machines":[
      {"enclave_id":"n1","name":"mail-indexer","state":"running","shape":"cpu-1","provider":"Cathedral","label":"US East",
       "disclosure":"Cathedral runs this machine. It can see when it runs and how much it stores.",
       "month_nano_usd":4320000000,"keeper_id":"s1","keeper_name":"sam-desktop","reserved_until_millis":)" +
      Ago(-60 * 24 * 21) + R"(,"reserve_renews":true,"reserve_known":true}],
    "search_read":{"state":"content","stale":"none"},"search":[
      {"sidecar_id":"s1","name":"sam-desktop","state":"online","own":true},
      {"sidecar_id":"s2","name":"sam-laptop","state":"unreachable","own":true},
      {"sidecar_id":"s3","name":"dana-desktop","state":"online","member_id":"u2","member":"Dana Lee","allowed":true}])" +
      more);
}

// ---- mail records
// --------------------------------------------------------------------------------

std::string Records(const std::string& more) {
  return With(
      R"("mail_state":"on","can_check":true,"receiver":{"mode":"store","name":"sam-desktop"},"need_count":1,"domain_list":)" +
      List(3) + R"(,"domains":[
      {"key":"example.com","version":1,"kind":"custom","prompt_id":"fix","fix_count":2,"checked_millis":)" +
      Ago(125) + R"(},
      {"key":"lee.ur.xyz","version":1,"kind":"label","prompt_id":"set","checked_millis":)" +
      Ago(125) + R"(},
      {"key":"lee.ur.network","version":1,"kind":"alias","prompt_id":"another_device","device":"sam-laptop"}])" +
      more);
}

const char* const kRecordRows = R"(
      {"key":"mx","version":1,"purpose_id":"delivery","state_id":"set","owner":"example.com","type":"MX","want":"10 mail.lee.ur.xyz","can_copy":true},
      {"key":"spf","version":1,"purpose_id":"sender_checks","state_id":"missing","owner":"example.com","type":"TXT","want":"v=spf1 include:lee.ur.xyz -all","can_copy":true},
      {"key":"dkim","version":1,"purpose_id":"signing","state_id":"unexpected","owner":"sam._domainkey.example.com","type":"TXT","want":"v=DKIM1; k=ed25519; p=c2FtcGxlLWtleS1vbmU=","have":"v=DKIM1; k=ed25519; p=c2FtcGxlLWtleS10d28=","can_copy":true},
      {"key":"dmarc","version":1,"purpose_id":"policy","state_id":"note","owner":"_dmarc.example.com","type":"TXT","want":"v=DMARC1; p=none","can_copy":true},
      {"key":"tls","version":1,"purpose_id":"tls_reports","state_id":"unreachable","owner":"_smtp._tls.example.com","type":"TXT"})";

// Of a domain whose DNS host doesn't point its mail at URnetwork yet.
const char* const kUnsetRows = R"(
      {"key":"mx","version":1,"purpose_id":"delivery","state_id":"missing","owner":"example.com","type":"MX","want":"10 mx.lee.ur.xyz","can_copy":true},
      {"key":"ns","version":1,"purpose_id":"signing","state_id":"missing","owner":"_domainkey.example.com","type":"NS","want":"ns1.ur.xyz\nns2.ur.xyz","can_copy":true},
      {"key":"sts","version":1,"purpose_id":"secure_delivery","state_id":"missing","owner":"mta-sts.example.com","type":"CNAME","want":"mta-sts.lee.ur.xyz","can_copy":true},
      {"key":"dmarc","version":1,"purpose_id":"policy","state_id":"note","owner":"_dmarc.example.com","type":"TXT","want":"v=DMARC1; p=none","can_copy":true})";

// The person's own domain has a policy, and its records are set at its DNS host. One of the
// network's has neither, and Fix sets its records.
std::string DomainPage(const std::string& page, const std::string& more = {}, bool own = true,
                       const std::string& rows = kRecordRows, int count = 5) {
  return Records(
      std::string(R"(,"page":{"domain":{"key":"example.com","version":1,"kind":")") +
      (own ? "custom" : "scope") + R"(","prompt_id":"fix","fix_count":2,"checked_millis":)" +
      Ago(125) + (own ? R"(},"can_change":true)" : R"(},"can_fix":true)") + R"(,"record_list":)" +
      List(count) + R"(,"records":[)" + rows + R"(],"events":[
      {"purpose_id":"tls_reports","action_id":"fixed","time_millis":)" +
      Ago(400) +
      (own ? R"(},{"purpose_id":"policy","action_id":"managed","stage":"quarantine","time_millis":)" +
                 Ago(60 * 24 * 9)
           : "") +
      "}]" + page + "}" + more);
}

// ---- search ------------------------------------------------------------------------------------

std::string Found(const std::string& more) {
  return With(R"("text":"train","done":true,"scope_list":)" + List(2) + R"(,"scopes":[
      {"key":"a1","version":1,"address":"sam@lee.ur.xyz","name":"sam@lee.ur.xyz"},
      {"key":"a2","version":1,"category":"w3q8.lee.ur.xyz","name":"trains.example"}],
    "categories":[{"key":"w3q8.lee.ur.xyz","version":1,"category":"w3q8.lee.ur.xyz","name":"trains.example"}],
    "list":)" +
              List(3) + R"(,"matches":[
      {"key":"h1","version":1,"message_id":"m2","sender_name":"Dana Lee","sender_initial":"D","sender_color":3,"subject":"Saturday","snippet":"Shall we take the early train?","state":"confirmed","inbox_name":"sam@lee.ur.xyz","time_millis":)" +
              Ago(38) + R"(},
      {"key":"h2","version":1,"message_id":"m3","sender_name":"Trains Example","sender_initial":"T","sender_color":1,"subject":"Your booking is changed","snippet":"The 08:14 now leaves from platform 4.","state":"verified","by":"sam-desktop","inbox_name":"sam@lee.ur.xyz","time_millis":)" +
              Ago(60 * 26) + R"(},
      {"key":"h3","version":1,"message_id":"m9","sender_address":"events@example.com","sender_initial":"E","sender_color":5,"subject":"","snippet":"A day of training","state":"near","correction":"training","inbox_name":"Newsletters","time_millis":)" +
              Ago(60 * 24 * 40) + "}]" + more);
}

using Preview = std::function<Screen*(const ScreenContext&, const std::string&)>;

}  // namespace

void AddPagePreviews(Areas& areas, const Areas::Factory& home) {
  const auto add = [&areas, &home](const std::string& name, const Route& route,
                                   const Preview& preview, const std::string& snapshot) {
    std::vector<Route> path{route};
    // a message is opened from its list, and tools from the settings
    if (route.screen == place::kMessage || route.screen == place::kReply ||
        route.screen == place::kFromLink) {
      path.insert(path.begin(), {place::kAllInboxes});
    }
    areas.AddPreview("burner." + name, {Section::Burner,
                                        home,
                                        [preview, snapshot](const ScreenContext& context) {
                                          return preview(context, snapshot);
                                        },
                                        {},
                                        std::move(path)});
  };

  const Route all{place::kAllInboxes};
  const Route inbox{place::kInbox, "sam@lee.ur.xyz"};
  add("mail", all, PreviewMailList, MailList(R"({"state":"content","stale":"none"})"));
  add("mail-loading", all, PreviewMailList, Only(kReading));
  // a plan that ended is in its grace: the mailbox takes nothing in for a while
  const std::string waiting =
      R"(,"waiting_more":true,"waiting":[)" +
      MailRowOf(71, "Dana Lee", "Saturday", "", 12, R"(,"inbox_name":"sam@lee.ur.xyz")") + "," +
      MailRowOf(72, "Trains Example", "Your booking is changed", "", 60 * 26,
                R"(,"attachment_count":2)") +
      "]";
  add("mail-waits", all, PreviewMailList,
      MailList(R"({"state":"content","stale":"none"})", waiting));
  add("mail-waits-empty", inbox, PreviewMailList,
      R"({"version":1,"place":"inbox","address":"sam@lee.ur.xyz","name":"sam@lee.ur.xyz","receives":true,"folder":"inbox","read":)" +
          std::string(kEmpty) + waiting + "}");
  add("mail-empty", inbox, PreviewMailList,
      R"({"version":1,"place":"inbox","address":"sam@lee.ur.xyz","name":"sam@lee.ur.xyz","receives":true,"folder":"inbox","read":)" +
          std::string(kEmpty) + "}");
  add("mail-failed", inbox, PreviewMailList,
      R"({"version":1,"place":"inbox","address":"sam@lee.ur.xyz","name":"sam@lee.ur.xyz","receives":true,"folder":"inbox","read":)" +
          std::string(kFailed) + "}");
  add("mail-offline", all, PreviewMailList,
      MailList(
          R"({"state":"content","stale":"offline","can_retry":true,"updated_at_millis":)" +
              Ago(190) + "}",
          R"(,"receiver":{"mode":"paired","name":"sam-laptop","online":false,"offline_since_millis":)" +
              Ago(190) + "}"));
  add("mail-notice", all, PreviewMailList,
      MailList(R"({"state":"content","stale":"none"})",
               R"(,"notice":{"number":1,"change":"archive","state":"done","can_undo":true})"));
  add("mail-spam", all, PreviewMailList,
      With(R"("place":"all","receives":true,"folder":"spam","list":)" + List(3) + R"(,"rows":[)" +
           MailRowOf(1, "Prize Office", "You have won", "Send us your details today.", 50,
                     R"(,"spam_reason":"verdict","spam_percent":97,"can_not_spam":true)") +
           "," +
           MailRowOf(2, "Bank Example", "Your account", "Sign in here to keep it.", 90,
                     R"(,"spam_reason":"sender_check","can_not_spam":true)") +
           "," +
           MailRowOf(3, "Shop Example", "The sale ends", "Everything goes by Sunday.", 300,
                     R"(,"spam_reason":"filter","spam_percent":97)") +
           R"(],"days":[{"day":"today","count":3}])"));
  // the 30 days are over and the messages are still there
  add("mail-trash", all, PreviewMailList,
      With(R"("place":"all","receives":true,"folder":"trash","trash":{"state":"offline",
    "elsewhere":true,"device_name":"sam-laptop","unerased_count":3},"list":)" +
           List(1) + R"(,"rows":[)" +
           MailRowOf(1, "The Weekly", "This week", "Five things to read, and one to skip.", 60,
                     {}) +
           R"(],"days":[{"day":"today","count":1}])"));
  // digits alone, and mail that came to the longest address
  add("mail-digits", all, PreviewMailList,
      With(R"("place":"all","receives":true,"folder":"inbox","list":)" + List(2) + R"(,"rows":[)" +
           MailRowOf(
               1, "418 302", "418 302", "418 302", 4,
               R"(,"attachment_count":2,"code":"418302","code_text":"418 302","inbox_name":")" +
                   std::string(kLongName) + kLongEnding + R"(")") +
           "," +
           MailRowOf(2, "Shop Example", "418 302 is your code", "418 302 is your code", 9,
                     R"(,"inbox_name":"sam@lee.ur.xyz")") +
           R"(],"days":[{"day":"today","count":2}])"));
  add("mail-elsewhere", all, PreviewMailList,
      R"({"version":1,"place":"all","read":{"state":"unavailable","stale":"none"},"receiver":{"mode":"elsewhere","name":"sam-laptop","can_pair":true,"can_store_indexer":true}})");

  const Route letters{place::kInbox, "news@lee.ur.xyz"};
  const std::string news = With(
      R"("place":"inbox","folder":"inbox","address":"news@lee.ur.xyz","name":"Newsletters","receives":true,
    "unread":{"count":3},"can_manage":true,"can_edit_inbox":true,"list":)" +
      List(1) + R"(,"rows":[)" +
      MailRowOf(1, "The Weekly", "This week", "Five things to read, and one to skip.", 60, {}) +
      R"(],"days":[{"day":"today","count":1}])");
  add("mail-inbox", letters, PreviewMailList, news);
  const auto addEdit = [&](const char* name, std::string edit) {
    add(
        name, letters,
        [edit = std::move(edit)](const ScreenContext& context, const std::string& snapshot) {
          return PreviewEditInbox(context, snapshot, edit);
        },
        news);
  };
  addEdit(
      "inbox-edit",
      R"({"version":1,"read":{"state":"content","stale":"none"},"address":"news@lee.ur.xyz","kind":"custom","name":"Newsletters",
    "fill_number":1,"in_all_inboxes":true,"can_edit":true,"can_save":true,"can_delete":true})");
  addEdit(
      "inbox-edit-refused",
      R"({"version":1,"read":{"state":"content","stale":"none"},"address":"news@lee.ur.xyz","kind":"custom","name":"Newsletters",
    "fill_number":1,"in_all_inboxes":false,"can_edit":true,"can_save":true,"can_delete":true,"only":true,"act":"delete","task":{"state":"refused","error_id":"MAIL_OFFLINE"}})");
  const Route history{place::kCategoryInbox, "p4k2.lee.ur.xyz"};
  add("mail-category", history, PreviewMailList,
      With(
          R"("place":"category","folder":"inbox","category":"p4k2.lee.ur.xyz","name":"shop.example","receives":true,"unread":{"count":1},
    "chips":[{"address":"shop@p4k2.lee.ur.xyz","name":"p4k2.lee.ur.xyz"},{"address":"shop@h7d3.lee.ur.xyz","name":"h7d3.lee.ur.xyz"}],"list":)" +
          List(1) + R"(,"rows":[)" +
          MailRowOf(1, "Shop Example", "Your order", "It leaves today.", 60, {}) +
          R"(],"days":[{"day":"today","count":1}])"));

  const Route message{place::kMessage, "m2"};
  add("message", message, PreviewMessage, Message({}));
  const auto toldOf = [](const std::string& rest) {
    return Message(R"(,"notice":{"number":1,"state":"done",)" + rest + "}");
  };
  add("message-spam-asks", message, PreviewMessage,
      toldOf(R"("change":"spam","can_undo":true,"asks_report":true,"report_to":"provider")"));
  add("message-spam-report", message, PreviewMessage,
      toldOf(R"("change":"spam","can_undo":true,"asks_report":true,"report_to":"network","report_notice_seen":true)"));
  add("message-spam-report-waits", message, PreviewMessage,
      toldOf(R"("change":"report","report_state":"waiting","report_approval_id":"a1","report_notice_seen":true)"));
  add("message-code", message, PreviewMessage,
      Message(
          R"(,"code":"418302","code_text":"418 302","category":"p4k2.lee.ur.xyz","category_name":"shop.example","can_block_sender":true)"));
  add("message-digits", message, PreviewMessage,
      Message(R"(,"code":"418302","code_text":"418 302")", kDigitLetter, "418 302"));
  add("message-spam", message, PreviewMessage,
      Message(
          R"(,"in_spam":true,"spam_reason":"verdict","spam_percent":97,"can_block_sender":true)"));
  const std::string sent = Sent(kSentBlocks, R"(,"web_pictures":"offered")", "parts");
  add("message-sent", message, PreviewMessage, sent);
  add("message-sent-right", message, PreviewMessage, Sent(kSentRightBlocks, {}));
  add("message-sent-pictures", message, PreviewMessage,
      Sent(kSentPictures, R"(,"web_pictures":"failed","web_picture_load":1)", "end",
           kOddFiles + List(2)));
  add("message-as-text", message, PreviewMessage,
      Message({}, kLetter).insert(1, R"("can_show_as_text":true,"as_text":true,)"));
  const auto addFile = [&](const char* name, const char* file, const char* copy) {
    add(
        name, message,
        [file, copy](const ScreenContext& context, const std::string& snapshot) {
          return PreviewMessageFile(context, snapshot, file, copy);
        },
        sent);
  };
  addFile(
      "message-file",
      R"({"key":"f1","number":1,"name":"a photo with a long name from the station.jpg","format":"JPEG","byte_count":1000000,"can_save":true,"can_open":true})",
      "");
  addFile(
      "message-file-runs",
      R"({"key":"f2","number":2,"name":"invoice.pdf","format":"EXE","name_format":"PDF","byte_count":2000000,"disagrees":true,"runs":true,"can_save":true})",
      "");
  addFile(
      "message-file-offline",
      R"({"key":"f3","number":3,"name":"notes.txt","format":"","byte_count":1200,"disagrees":true,"can_save":true})",
      R"({"number":3,"error_id":"file_offline","receiver":"sam-laptop"})");
  add(
      "message-link-other", message,
      [](const ScreenContext& context, const std::string& snapshot) {
        return PreviewMessageLink(
            context, snapshot,
            R"({"number":1,"url":"https://click.mailer.example/r/77","host":"click.mailer.example","other_host":"trains.example"})");
      },
      sent);
  add("message-loading", message, PreviewMessage, Only(kReading));
  add("message-failed", message, PreviewMessage, Only(kFailed));

  const Route compose{place::kCompose, "sam@lee.ur.xyz"};
  add("compose", compose, PreviewCompose,
      Form(
          std::string(kBadTo) + kFields +
          R"(,"bad_count":1,"lines":[{"domain":"example.com","kind":"slow","delay_minute_count":20}])"));
  add("compose-upload", compose, PreviewCompose,
      Form(
          std::string(kTo) + kFields +
          R"(,"can_send":true,"lines":[{"domain":"example.com","kind":"upload","size":{"tenths":120,"unit":"megabyte"}}])"));
  add("compose-empty", compose, PreviewCompose, Form({}));
  add("compose-sending", compose, PreviewCompose,
      Form(std::string(kTo) + kFields + R"(,"locked":true,"sending":true,"can_send":true)"));
  add("compose-refused", compose, PreviewCompose,
      Form(std::string(kTo) + kFields + R"(,"refused":true,"can_send":true)"));
  add("compose-busy", compose, PreviewCompose,
      Form(std::string(kTo) + kFields +
           R"(,"refused":true,"error_id":"MAIL_BUSY","can_send":true)"));
  add("compose-waiting", compose, PreviewCompose,
      Form(
          std::string(kTo) + kFields +
          R"(,"locked":true,"waiting":true,"can_edit":true,"offers_send_when_approved":true,"send_when_approved":true,"can_send":true)"));
  const char* const kFiles =
      R"(,"kept":true,"can_attach":true,"files_max_byte_count":20971520,"file_max_count":20)";
  add("compose-files", compose, PreviewCompose,
      Form(std::string(kTo) + kFields + kFiles + R"(,"files_byte_count":240000,"files":[
      {"id":"a1","name":"tickets.pdf","kind":"document","format":"PDF","byte_count":240000},
      {"id":"a2","name":"a photo with a long name from the station.jpg","reading":true},
      {"id":"a3","name":"the way to the platform.png","missing":true}])"));
  add("compose-files-large", compose, PreviewCompose,
      Form(
          std::string(kTo) + kFields + kFiles +
          R"(,"can_send":true,"attach_error_id":"files_too_large","attach_error_name":"the whole film.mp4","files":[
      {"id":"a1","name":"tickets.pdf","kind":"document","format":"PDF","byte_count":240000}])"));
  add("compose-files-not-copied", {place::kForward, "m2"}, PreviewCompose,
      Form(std::string(kTo) + kFields + kFiles +
           R"(,"can_copy_files_again":true,"files":[
      {"id":"a1","name":"tickets.pdf","kind":"document","format":"PDF","byte_count":240000},
      {"id":"a3","name":"the way to the platform.png","missing":true}])"));
  add("compose-as-category", {place::kReply, "m2"}, PreviewCompose,
      Form(std::string(kTo) + kFields + R"(,"from_category":true,"can_send":true)"));
  add("compose-category-paused", {place::kReply, "m2"}, PreviewCompose,
      With(R"("kind":"reply","state":"category_paused")"));
  add("compose-category-ended", {place::kReply, "m2"}, PreviewCompose,
      With(R"("kind":"reply","state":"category_ended")"));
  add("compose-from-link", {place::kFromLink, JoinParts({"m2", "2"})}, PreviewCompose,
      Form(
          std::string(kTo) + kFields +
          R"(,"kept":true,"from_link":true,"can_send":true)"));
  add("compose-gone", {place::kReply, "m2"}, PreviewCompose,
      With(R"("kind":"reply","state":"gone")"));
  add("compose-sent", compose, PreviewCompose,
      With(
          R"("kind":"new","state":"sent","sent":{"state":"sent","from":"sam@lee.ur.xyz","subject":"Saturday",
    "recipients":["dana@example.com","mo@mail.example"],"read":{"state":"content","stale":"none"},"domains":[
      {"domain":"example.com","recipients":["dana@example.com"],"outcome":"sent"},
      {"domain":"mail.example","recipients":["mo@mail.example"],"outcome":"deferred","retry_at_millis":)" +
          Ago(-30) + "}]}"));

  // one waits for a computer and can be taken back, and one was never confirmed
  add("compose-sent-waits", compose, PreviewCompose,
      With(
          R"("kind":"new","state":"sent","sent":{"state":"unconfirmed","from":"sam@lee.ur.xyz","subject":"Saturday",
    "recipients":["dana@example.com","mo@mail.example"],"read":{"state":"content","stale":"none"},
    "can_cancel":true,"can_send_again":true,"cancel_error_id":"MAIL_NOT_WAITING","domains":[
      {"domain":"example.com","recipients":["dana@example.com"],"outcome":"unconfirmed"},
      {"domain":"mail.example","recipients":["mo@mail.example"],"outcome":"queued_needs_computer"}]})"));
  add("compose-again", compose, PreviewCompose,
      Form(std::string(kTo) + kFields + R"(,"again":true,"maybe_sent":true,"can_send":true)"));

  const Route outbox{place::kOutbox};
  add("outbox", outbox, PreviewOutbox,
      R"({"version":1,"count":4,"state":"waiting","list":)" + List(4) + R"(,"rows":[
      {"key":"o1","version":1,"state":"waiting","kind":"new","recipients":["dana@example.com"],"recipient_count":1,"subject":"Saturday","can_remove":true},
      {"key":"o2","version":1,"state":"maybe_sent","kind":"reply","recipients":["mo@mail.example","lee@example.com"],"recipient_count":4,"subject":"Re: The keys","can_remove":true},
      {"key":"o3","version":1,"state":"problem","kind":"new","recipients":["events@example.com"],"recipient_count":1,"subject":"","can_remove":true},
      {"key":"o4","version":1,"state":"draft","kind":"new","subject":"Prices","can_remove":true}]})");
  add("outbox-unconfirmed", outbox, PreviewOutbox,
      R"({"version":1,"count":2,"state":"unconfirmed","list":)" + List(2) + R"(,"rows":[
      {"key":"o5","version":1,"state":"unconfirmed","kind":"new","recipients":["dana@example.com"],"recipient_count":1,"subject":"Saturday","can_remove":true},
      {"key":"o6","version":1,"state":"cancelled","kind":"new","recipients":["mo@mail.example"],"recipient_count":1,"subject":"The keys","can_remove":true}]})");
  add("outbox-kept", outbox, PreviewOutbox,
      R"({"version":1,"count":1,"state":"draft","kept":true,"list":)" + List(1) + R"(,"rows":[
      {"key":"o4","version":1,"state":"draft","kind":"new","subject":"Prices","can_remove":true}]})");
  add("outbox-empty", outbox, PreviewOutbox, R"({"version":1,"count":0})");

  const Route category{place::kCategory, "p4k2.lee.ur.xyz"};
  const auto drawCategory = [](const ScreenContext& context, const std::string& snapshot) {
    return PreviewCategory(context, snapshot, {});
  };
  add("category", category, drawCategory, Category({}));
  add(
      "category-shown", category,
      [](const ScreenContext& context, const std::string& snapshot) {
        return PreviewCategory(context, snapshot, "correct horse battery");
      },
      Category(
          R"(,"reveal":{"number":1,"entry_id":"e1","secret":"password","read":{"state":"content","stale":"none"}})"));
  add("category-unavailable", category, drawCategory,
      Category(
          R"(,"reveal":{"number":1,"entry_id":"e1","secret":"password","read":{"state":"unavailable","stale":"none"}})"));
  // `ur` asked for the computer's unlock, and why nothing shows
  add("category-unlock-later", category, drawCategory,
      Category(
          R"(,"reveal":{"number":1,"entry_id":"e1","secret":"password","read":{"state":"failed","stale":"none","can_retry":true,"error_id":"UNLOCK_TOO_MANY"}})"));
  add("category-unlock-never", category, drawCategory,
      Category(
          R"(,"reveal":{"number":1,"entry_id":"e1","secret":"code","read":{"state":"failed","stale":"none","can_retry":true,"error_id":"UNLOCK_NO_AGENT"}})"));
  add(
      "category-keys-lost", category,
      [](const ScreenContext& context, const std::string& snapshot) {
        LostNetwork::Preview("Lee");
        return PreviewCategory(context, snapshot, {});
      },
      Category(
          R"(,"reveal":{"number":1,"entry_id":"e1","secret":"password","read":{"state":"failed","stale":"none","can_retry":true,"error_id":"UNLOCK_KEYS_LOST"}})"));
  add("category-locked", category, drawCategory,
      With(
          R"("label":"p4k2.lee.ur.xyz","name":"p4k2.lee.ur.xyz","state":"paused","can_manage":true,"vault_error_id":"vault_locked",
    "addresses":[{"address":"shop@p4k2.lee.ur.xyz","current":true}],"mail_read":{"state":"empty","stale":"none"})"));
  add("category-login", category, drawCategory,
      Category(
          R"(,"form":{"entry_id":"e1","address":"shop@p4k2.lee.ur.xyz","name":"Shop","username":"sam","has_password":true,"notes":{"state":"content","stale":"none"},"can_save":true})"));
  const auto end = [](const std::string& more) {
    return Category(
        R"(,"end":{"entry_id":"e1","version":2,"read":{"state":"content","stale":"none"},"site":"Shop","site_url":"https://shop.example",
    "address":"shop@p4k2.lee.ur.xyz","list_count":1,)" +
        more + "}");
  };
  add("category-end", category, drawCategory,
      end(R"("unsubscribe":"waiting","burn":"waiting","delete":"waiting","can_end":true)"));
  add("category-end-kept", category, drawCategory,
      end(R"("unsubscribe":"skipped","burn":"skipped","delete":"waiting","kept_for":["Market","Garden"],"can_end":true)"));
  add("category-end-runs", category, drawCategory,
      end(R"("unsubscribe":"failed","unsubscribe_reason_id":"no_answer","burn":"working","delete":"waiting","task":{"state":"running"})"));
  add("category-trash", category, drawCategory,
      Category(R"(,"trash":[{"key":"e9","version":1,"name":"Garden","address":"g@p4k2.lee.ur.xyz","ends_millis":)" +
               Ago(-60 * 24 * 20) + R"(,"can_put_back":true}])"));
  add("category-rotate", category, drawCategory,
      Category(
          R"(,"address_rotation":{"can_rotate":true,"previous_address":"shop@p4k2.lee.ur.xyz"})"));
  std::string many;
  for (int at = 1; at <= 14; ++at) {
    many += std::string(at == 1 ? "" : ",") + R"({"key":"l)" + std::to_string(at) +
            R"(","version":1,"name":"site-)" + std::to_string(at) +
            R"(.example","username":"sam","has_password":true,"can_rotate":true)" +
            (at > 12 ? R"(,"group":"archived"})" : "}");
  }
  add("category-many", category, drawCategory,
      With(
          R"("label":"p4k2.lee.ur.xyz","name":"p4k2.lee.ur.xyz","state":"live","can_manage":true,"can_edit_logins":true,"can_search_logins":true,
    "addresses":[{"address":"shop@p4k2.lee.ur.xyz","current":true,"receives":true}],"mail_read":{"state":"empty","stale":"none"},
    "login_count":14,"login_days":[{"day":"today","count":2},{"day":"week","count":4},{"day":"2025-11","count":6},{"day":"archived","count":2}],"login_list":)" +
          List(14) + R"(,"logins":[)" + many + "]"));
  // a sample's password, in the place of the one the controller would draw
  const auto drawPassword = [](const ScreenContext& context, const std::string& snapshot) {
    return PreviewCategory(context, snapshot, "sample-Password-4-you!!!");
  };
  const auto rotation = [](const std::string& more) {
    return Category(
        R"(,"password_rotation":{"entry_id":"e1","name":"Shop","length":24,"capital":true,"digits":true,"symbols":true)" +
        more + "}");
  };
  add("password-rotate", category, drawPassword,
      rotation(
          R"(,"drawn":{"state":"content","stale":"none"},"has_password":true,"draw_number":1,"can_draw":true,"can_rotate":true)"));
  add("password-rotated", category, drawPassword,
      rotation(
          R"(,"drawn":{"state":"content","stale":"none"},"has_password":true,"draw_number":1,"task":{"state":"done"})"));
  add("password-unknown", category, drawCategory,
      rotation(
          R"(,"drawn":{"state":"content","stale":"none"},"draw_number":1,"can_rotate":true,"task":{"state":"unknown"})"));
  add("password-unavailable", category, drawCategory,
      rotation(R"(,"drawn":{"state":"unavailable","stale":"none"})"));
  add("password-keys-lost", category, drawCategory,
      rotation(
          R"(,"drawn":{"state":"failed","stale":"none","can_retry":true,"error_id":"UNLOCK_KEYS_LOST_OTHER"})"));
  // logins that no category holds: one of them, all, and one that is gone
  add("category-one-login", {place::kCategory, "login:e1"}, drawCategory,
      With(
          R"("label":"login:e1","name":"Bank","state":"logins","can_edit_logins":true,"login_count":1,"login_list":)" +
          List(1) +
          R"(,"logins":[{"key":"e1","version":1,"name":"Bank","username":"sam","has_password":true,"has_code":true,"has_notes":true,"can_rotate":true}])"));
  add("category-logins", {place::kCategory, "logins"}, drawCategory,
      With(
          R"("label":"logins","state":"logins","can_edit_logins":true,"can_add_login":true,"login_count":2,"login_list":)" +
          List(2) +
          R"(,"logins":[{"key":"e1","version":1,"name":"Bank","username":"sam","has_password":true,"can_rotate":true},
      {"key":"e2","version":1,"name":"","username":"sam@example.com","has_passkey":true}])"));
  add("category-login-gone", {place::kCategory, "login:e9"}, drawCategory,
      R"({"version":1,"label":"login:e9","state":"logins","read":)" + std::string(kEmpty) + "}");
  add("category-loading", category, drawCategory, Only(kReading));
  add("category-failed", category, drawCategory, Only(kFailed));

  const Route newCategory{place::kNewCategory};
  add("new-category", newCategory, PreviewNewCategory,
      With(R"("can_create":true,"choice_list":)" + List(2) + R"(,"choices":[
      {"key":"p4k2.lee.ur.xyz","version":1,"name":"shop.example","address":"shop@p4k2.lee.ur.xyz"},
      {"key":"t9m1.lee.ur.xyz","version":1,"name":"bank.example","address":"bank@t9m1.lee.ur.xyz"}])"));
  add("new-category-made", newCategory, PreviewNewCategory,
      With(R"("created":{"label":"k2n8.lee.ur.xyz","address":"forum@k2n8.lee.ur.xyz"})"));
  add("new-category-partial", newCategory, PreviewNewCategory,
      With(
          R"("can_create":true,"created":{"label":"k2n8.lee.ur.xyz","address":"forum@k2n8.lee.ur.xyz","login_missing":true},"task":{"state":"refused","error_id":"not_consented"})"));

  const Route group{place::kGroup, "family@lee.ur.xyz"};
  add("group", group, PreviewGroup, GroupPage({}));
  add("group-add", group, PreviewGroup,
      GroupPage("," + std::string(kPeople) + "," + PeopleRows() + R"(,"can_add":true)"));
  std::string longGroup = GroupPage({});
  longGroup.replace(longGroup.find("family@lee.ur.xyz"), std::string("family@lee.ur.xyz").size(),
                    std::string(kLongName) + kLongEnding);
  add("group-long-address", group, PreviewGroup, longGroup);
  add("group-deleted", group, PreviewGroup, With(R"("name":"Family","deleted":true)"));
  add("group-refused", group, PreviewGroup, Only(kRefused));
  const Route newGroup{place::kNewGroup};
  add("new-group", newGroup, PreviewNewGroup, NewGroup({}));
  add("new-group-made", newGroup, PreviewNewGroup,
      NewGroup(R"(,"created":{"address":"family@lee.ur.xyz","failed_count":1})"));

  const Route tools{place::kMailTools, "sam@lee.ur.xyz"};
  add("tools", tools, PreviewMailTools,
      Tools(R"("cleanup_read":{"state":"content","stale":"none"},"cleanup_count":12,)" +
            std::string(kCalendars)));
  add("tools-counting", tools, PreviewMailTools,
      Tools(
          R"("cleanup_read":{"state":"loading","stale":"none"},"calendar_read":{"state":"failed","stale":"none","can_retry":true})"));
  add("tools-checking", tools, PreviewMailTools, With(R"("target":"checking")"));
  add("tools-inboxes", {place::kMailTools}, PreviewMailTools,
      With(R"("list":)" + List(3) + R"(,"inboxes":[
      {"key":"i1","version":1,"address":"sam@lee.ur.xyz"},
      {"key":"i2","version":1,"name":"Newsletters","address":"news@lee.ur.xyz"},
      {"key":"i3","version":1,"name":"Family","address":"family@lee.ur.xyz","group_repo_id":"r1"}])"));

  const Route rules{place::kRules};
  add("rules", rules, PreviewRules, Rules(R"("can_turn_on":true)", {}));
  add("rules-no-model", rules, PreviewRules,
      Rules(R"("not_here_id":"model_not_ready","can_get_model":true)", {}));
  add("rules-on", rules, PreviewRules,
      Rules(R"("on":true,"can_turn_off":true,"done_count":14,"today_count":2,"last_run_millis":)" +
                Ago(180),
            {}));
  add("rules-preview", rules, PreviewRules,
      Rules(R"("can_turn_on":true)",
            R"(,"preview":{"rule_id":"unopened_lists","version":3,"read":{"state":"content","stale":"none"},
    "leave_count":2,"today_count":2,"checked_count":3,"to_check_count":14,"can_turn_on":true,"list":)" +
                List(3) + R"(,"rows":[
      {"key":"l1","version":1,"name":"News Example","address":"news.example","message_count":41,"last_millis":)" +
                Ago(1500) + R"(,"leave":true},
      {"key":"l2","version":1,"name":"Deals","address":"deals.example","message_count":12,"last_millis":)" +
                Ago(4000) + R"(,"leave":true},
      {"key":"l3","version":1,"address":"garden.example","message_count":1,"last_millis":)" +
                Ago(9000) + R"(}]})"));

  const Route cleanup{place::kCleanup};
  add("cleanup", cleanup, PreviewCleanup,
      With(R"("page":"card","index":0,"resumed":true,"can_back":true,)" + SenderCards()));
  add("cleanup-summary", cleanup, PreviewCleanup,
      With(
          R"("page":"summary","blocked_count":2,"kept_count":1,"later_count":0,"unsubscribing_count":1,"review":"v1","can_finish":true,"can_back":true,)" +
          SenderCards()));
  add("cleanup-done", cleanup, PreviewCleanup,
      With(R"("page":"done","blocked_count":2,"left_count":9)"));
  add("cleanup-empty", cleanup, PreviewCleanup, Only(kEmpty));
  add("block-sender", {place::kBlockSender, "m2"}, PreviewCleanup,
      With(R"("page":"sender","index":1,)" + SenderCards()));
  const Route blocked{place::kBlocked};
  add("blocked", blocked, PreviewBlocked, Blocked({}));
  add("blocked-full", blocked, PreviewBlocked,
      Blocked(
          R"(,"full":true,"oldest":[{"key":"list:old.example","version":1,"name":"Old News","kind":"list","state":"blocked","can_unblock":true}])"));

  const Route spam{place::kSpam};
  const auto spamOf = [](const std::string& rest) {
    return R"({"read":{"state":"content","stale":"none"},"has_reports":true,"choices":[)"
           R"({"key":"filter","version":1,"kind_id":"filter","selected":true,"can_choose":true},)"
           R"({"key":"device","version":1,"id":"d","kind_id":"device","model_name":"Qwen3 4B",)"
           R"("can_choose":true},)"
           R"({"key":"sealed","version":1,"id":"s","kind_id":"sealed","model_name":"GLM 5.2",)"
           R"("tier_id":"T2","can_choose":true},)"
           R"({"key":"key","version":1,"id":"k","kind_id":"key","model_name":"Sonnet 5",)"
           R"("provider_name":"Anthropic","tier_id":"T5","can_choose":true}],)"
           R"("reports":true,"can_set_reports":true)" +
           rest + "}";
  };
  add("spam", spam, PreviewSpam, spamOf({}));
  add("spam-agree", spam, PreviewSpam, spamOf(R"(,"reports_wait":true)"));
  add("spam-refused", spam, PreviewSpam,
      spamOf(R"(,"refused_model_id":"s","refused_id":"no_balance")"));
  const Route forwarding{place::kForwarding};
  const auto forwardingOf = [](const std::string& rest) {
    return R"({"read":{"state":"content","stale":"none"},"list":)" + List(3) + R"(,"sources":[
      {"key":"s1","version":1,"kind":"address","address":"sam@lee.ur.xyz","on":true},
      {"key":"s2","version":1,"kind":"address","name":"Family","address":"family@lee.ur.xyz"},
      {"key":"s3","version":1,"kind":"category","name":"Shops","address":"k3v9@lee.ur.xyz"}])" +
           rest + "}";
  };
  add("forwarding", forwarding, PreviewForwarding,
      forwardingOf(R"(,"state_id":"off","address":"sam@example.com","can_send_code":true)"));
  add("forwarding-address-wrong", forwarding, PreviewForwarding,
      forwardingOf(R"(,"state_id":"off","address":"sam@lee.ur.xyz","address_invalid":true)"));
  add("forwarding-code", forwarding, PreviewForwarding,
      forwardingOf(
          R"(,"state_id":"off","address":"sam@example.com","code_to":"sam@example.com","tries_left":3,"can_confirm":true,"task":{"state":"refused","error_id":"MAIL_FORWARD_CODE"},"task_kind":"confirm")"));
  add("forwarding-on", forwarding, PreviewForwarding,
      forwardingOf(
          R"(,"state_id":"on","to":"sam@example.com","address":"sam@example.com","today_count":200,"limit_count":200,"left_count":12,"can_save":true,"can_turn_off":true)"));
  add("forwarding-paused", forwarding, PreviewForwarding,
      forwardingOf(
          R"(,"state_id":"paused","to":"sam@example.com","address":"sam@example.com","paused_reason_id":"refused","can_send_code":true,"can_turn_off":true)"));
  const Route passkey{place::kPasskey, "login-1"};
  add("passkey", passkey, PreviewPasskey,
      With(
          R"("site":"shop.example","username":"mara@lee.ur.xyz","url":"https://shop.example/login","ready":true)"));
  add("passkey-connect", passkey, PreviewPasskey,
      With(
          R"("site":"shop.example","username":"mara@lee.ur.xyz","url":"https://shop.example","can_connect":true)"));
  add("passkey-gone", passkey, PreviewPasskey, Only(kEmpty));

  const Route indexer{place::kIndexer};
  add("indexer-setup", indexer, PreviewIndexer, Setup({}));
  add("indexer-own-storage", indexer, PreviewIndexer,
      With(
          R"("indexer":"none","ask":"ask_admin","computer_ask":"ask_owner","options_read":{"state":"not_allowed","stale":"none"})"));
  // what a member sees who neither set it up nor may change it
  const auto told = [](const std::string& notice, const std::string& saved) {
    return With(R"("indexer":"standing","domains":["lee.ur.xyz"],"saved_mail":")" + saved +
                R"(","can_share_mail":true,"notice":)" + notice);
  };
  add("indexer-member", indexer, PreviewIndexer,
      told(RentedNotice(",\"receives_from_millis\":" + Ago(-60 * 19)), "not_shared"));
  add("indexer-member-shared", indexer, PreviewIndexer,
      told(RentedNotice(",\"receiving\":true,\"answered_at_millis\":" + Ago(3)), "shared"));
  const std::string restarted = Standing(
      R"(,"saved_mail":"not_shared","can_share_mail":true,"notice":)" +
      RentedNotice(
          R"(,"set_up_by_me":true,"receiving":true,"restarted":true,"started_by_device":"sam-desktop")"));
  add("indexer-restarted", indexer, PreviewIndexer, restarted);
  add("indexer-keeper-review", indexer, PreviewIndexer,
      Standing(
          R"(,"review":{"number":5,"kind":"keeper","on":true,"keeper_id":"s1","enclave_id":"n1","name":"mail-indexer","can_confirm":true})"));
  add("indexer-ask", indexer, PreviewIndexer,
      With(
          R"("indexer":"none","ask":"ask_admin","receiver":"sam-laptop","options_read":{"state":"not_allowed","stale":"none"})"));
  add("indexer", indexer, PreviewIndexer, Standing({}));
  add("indexer-full", indexer, PreviewIndexer,
      Standing(
          R"(,"storage_full":true,"receiver_problem":true,"mailbox_task":{"state":"refused","error_id":"indexer_pending"})"));
  add("indexer-review", indexer, PreviewIndexer,
      Standing(
          R"(,"review":{"number":4,"kind":"mailbox","on":true,"readers":"cathedral","enclave_id":"n1","name":"mail-indexer","provider":"Cathedral","label":"US East","shape":"cpu-1","commitment_known":true,"commitment_nano_usd":4320000000,"can_confirm":true},"notice":)" +
          RentedNotice(R"(,"receiving":true)")));
  // the provider's notice is longer than the sheet: Allow waits for the end of it
  std::string longNotice = Standing(
      R"(,"review":{"number":4,"kind":"mailbox","on":true,"readers":"cathedral","enclave_id":"n1","name":"mail-indexer","provider":"Cathedral","label":"US East","shape":"cpu-1","can_confirm":true})");
  const std::string notice = "It can see when it runs and how much it stores.";
  std::string longer;
  for (int at = 0; at < 24; ++at) longer += notice + " ";
  longNotice.replace(longNotice.find(notice), notice.size(), longer + "This is the end of it.");
  add("indexer-review-long", indexer, PreviewIndexer, longNotice);
  add("indexer-unknown", indexer, PreviewIndexer, With(R"("indexer":"unknown")"));

  const Route records{place::kRecords};
  const Route domain{place::kRecords, "example.com"};
  add("records", records, PreviewRecords,
      Records(R"(,"here_state":"on","can_turn_off_here":true,"others":"none","can_turn_off":true,
    "own_domains":["example.com","shop.example"])"));
  // off on this computer alone, and nobody else receives
  add("records-off-here", records, PreviewRecords,
      Records(R"(,"here_state":"off","can_turn_on_here":true,"others":"none")"));
  // just allowed to receive: mail comes in once its key is known everywhere
  add("records-receive-here", records, PreviewRecords,
      Records(R"(,"here_state":"off","can_receive_here":true,"others":"receive")"));
  const std::string on = Records(R"(,"here_state":"on","can_turn_off_here":true,"others":"none")");
  add("records-allowed-domains", records, PreviewAllowedDomains, on);
  add("records-allow-domain", records, PreviewAllowDomain, on);
  add("records-starts", records, PreviewRecords,
      Records(R"(,"here_state":"on","can_turn_off_here":true,"others":"none","starts_at_millis":)" +
              Ago(-10)));
  // turned off for the whole network by an Owner or Admin, for one of them and for a member
  add("records-turned-off", records, PreviewRecords,
      With(R"("mail_state":"off","turned_off":true,"can_turn_on":true,"own_domains":["example.com"])"));
  add("records-turned-off-member", records, PreviewRecords,
      With(R"("mail_state":"off","turned_off":true)"));
  // the sign-in was too old for it
  add("records-turn-off-sign-in", records, PreviewRecords,
      Records(R"(,"here_state":"on","can_turn_off_here":true,"can_turn_off":true,"act":"turn_off",
    "task":{"state":"refused","error_id":"sign_in_again"})"));
  add("records-turning-off", records, PreviewRecords,
      Records(R"(,"here_state":"on","act":"turn_off","task":{"state":"running"})"));
  add("records-turn-off-failed", records, PreviewRecords,
      Records(R"(,"here_state":"on","can_turn_off_here":true,"can_turn_off":true,"act":"turn_off",
    "task":{"state":"unknown"})"));
  // another device began to turn mail on and is gone
  add("records-unfinished", records, PreviewRecords,
      With(R"("mail_state":"off","unfinished":{"id":"b1","device":"dana-laptop","can_start_again":true})"));
  add("records-unfinished-member", records, PreviewRecords,
      With(R"("mail_state":"off","unfinished":{"id":"b1"})"));
  add("records-off", records, PreviewRecords, With(R"("mail_state":"off","can_turn_on":true)"));
  add("domain", domain, PreviewRecords,
      DomainPage(
          R"(,"policy":{"managed":true,"stage":"quarantine","hold_id":"unsigned","hold_count":14,"hold_network":"192.0.2.0/24","since_millis":)" +
          Ago(60 * 24 * 9) + R"(},"can_stop_managing":true)"));
  add("domain-setup", domain, PreviewRecords,
      DomainPage(R"(,"needs_set_up":true,"can_add_delivery":true,"host":{"state":"strict"},
    "policy":{"managed":false,"stage":"none"})",
                 {}, true, kUnsetRows, 4));
  add("domain-host", domain, PreviewRecords,
      DomainPage(
          R"(,"host":{"state":"review","review_id":"h1","host":"mta-sts.example.com","owner":"_acme-challenge.mta-sts.example.com","disclosure_id":"weak_host"},
    "policy":{"managed":false,"stage":"none"})"));
  add("domain-step", domain, PreviewRecords,
      DomainPage(
          R"(,"host":{"state":"approved","host":"mta-sts.example.com"},"policy":{"managed":false,"stage":"none"},
    "step":{"id":"p1","owner":"_dmarc.example.com.","current":"none","next":"quarantine"})"));
  add("domain-step-loading", domain, PreviewRecords,
      DomainPage(
          R"(,"host":{"state":"approved","host":"mta-sts.example.com"},"policy":{"managed":false,"stage":"none"},
    "step":{"loading":true})"));
  const std::string approved = DomainPage(
      R"(,"host":{"state":"approved","host":"mta-sts.example.com"},"policy":{"managed":false,"stage":"none"},
    "step":{"id":"p1","owner":"_dmarc.example.com.","current":"none","next":"quarantine",
      "record":"v=DMARC1; p=quarantine; adkim=s; rua=mailto:reports@example.com"})");
  // the clipboard took the value, and it didn't
  add("domain-step-copied", domain, PreviewCopiedStep, approved);
  add("domain-step-not-copied", domain, PreviewRecords, approved);
  add("domain-fix", domain, PreviewRecords, DomainPage({}, {}, false));
  add("records-fix-key", domain, PreviewRecords,
      DomainPage(
          {},
          R"(,"fix":{"read":{"state":"content","stale":"none"},"id":"x1","step":"key","key_number":1,"key_count":2,"can_replace":true,
    "key":{"key":"dkim","version":1,"purpose_id":"signing","state_id":"unexpected","owner":"sam._domainkey.example.com","type":"TXT","want":"v=DKIM1; k=ed25519; p=c2FtcGxlLWtleS1vbmU="}})",
          false));
  add("records-fix", domain, PreviewRecords,
      DomainPage(
          {},
          R"(,"fix":{"read":{"state":"content","stale":"none"},"id":"x1","step":"changes","can_apply":true,"changes":[
      {"key":"spf","version":1,"purpose_id":"sender_checks","state_id":"missing","owner":"example.com","type":"TXT","want":"v=spf1 include:lee.ur.xyz -all","have":"v=spf1 -all"}]})",
          false));
  add("records-copy", domain, PreviewRecords,
      DomainPage(
          R"(,"needs_set_up":true,"can_add_delivery":true,"host":{"state":"strict"},
    "policy":{"managed":false,"stage":"none"})",
          R"(,"copy":{"act":"set_up","provider":"DNS Example","apply_url":"https://dns.example/apply","apply_host":"dns.example","rows":[
      {"key":"ns","version":1,"purpose_id":"signing","state_id":"missing","owner":"mail.example.com","type":"NS","want":"ns1.ur.xyz\nns2.ur.xyz","can_copy":true}]})",
          true, kUnsetRows, 4));

  const Route search{place::kSearch};
  add("search", search, PreviewSearch,
      Found(R"(,"remote":"answered","remote_by":"sam-desktop","can_search_older":true)"));
  add("search-place", search, PreviewSearch,
      Found(
          R"(,"grouped":true,"category":"w3q8.lee.ur.xyz","scope_name":"trains.example","time":"month","limited":true,"indexer_offline":true,"indexer_offline_name":"sam-desktop")"));
  add("search-none", search, PreviewSearch,
      With(R"("text":"zebra","done":true,"can_search_older":true)"));
  add("search-start", search, PreviewSearch, With(R"("text":"")"));
  add("search-ask", search, PreviewSearch,
      With(
          R"("text":"train","older":true,"notice":{"number":2,"device":"dana-desktop","member":"Dana Lee","inbox":"family@lee.ur.xyz","can_allow":true},
    "download":{"number":3,"byte_count":48000000})"));
  add("search-off", search, PreviewSearch,
      Only(R"({"state":"unavailable","stale":"none","can_retry":true})"));
}

}  // namespace urnw::sidecar::burner
