// The Team's audit log, newest first under the day it was on, and an Owner's webhooks,
// which it is sent to. A webhook's signing key is given once.
// SPDX-License-Identifier: MPL-2.0
#include <cstdio>
#include <map>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamAuditViewController;
using Snapshot = urnet::SidecarTeamAuditSnapshot;
using Event = urnet::SidecarTeamAuditRow;
using Webhook = urnet::SidecarTeamWebhookRow;
using Change = urnet::SidecarTeamWebhookChange;

// What an event was, by the sdk's word for it (sidecar_team_audit_words.go).
struct EventWord {
  const char* id;
  const char* key;
  const char* english;
};
const std::vector<EventWord>& EventWords() {
  static const std::vector<EventWord> words = {
      {urnet::SidecarTeamAuditTeamCreated, "team_audit_team_created", "Team created"},
      {urnet::SidecarTeamAuditNetworkRenamed, "team_audit_network_renamed", "Network renamed"},
      {urnet::SidecarTeamAuditNetworkNameReturned, "team_audit_network_name_returned",
       "Network name restored"},
      {urnet::SidecarTeamAuditNetworkAliasChanged, "team_audit_network_alias_changed",
       "Network alias changed"},
      {urnet::SidecarTeamAuditNameClaimed, "team_audit_name_claimed",
       "Name of another network claimed"},
      {urnet::SidecarTeamAuditNameClaimWithdrawn, "team_audit_name_claim_withdrawn",
       "Claim to a name taken back"},
      {urnet::SidecarTeamAuditNameClaimObjected, "team_audit_name_claim_objected",
       "Objected to a claim to the name"},
      {urnet::SidecarTeamAuditNameMoved, "team_audit_name_moved",
       "Name moved from one network to another"},
      {urnet::SidecarTeamAuditNameCaseAnswered, "team_audit_name_case_answered",
       "Answered a claim to the name"},
      {urnet::SidecarTeamAuditNameCaseAppealed, "team_audit_name_case_appealed",
       "Appealed a decision about a name"},
      {urnet::SidecarTeamAuditPersonInvited, "team_audit_person_invited", "Person invited"},
      {urnet::SidecarTeamAuditInviteRevoked, "team_audit_invite_revoked", "Invite taken back"},
      {urnet::SidecarTeamAuditDeviceRefused, "team_audit_device_refused",
       "Waiting device refused"},
      {urnet::SidecarTeamAuditPersonAdded, "team_audit_person_added", "Person added"},
      {urnet::SidecarTeamAuditPersonApproved, "team_audit_person_approved", "Person approved"},
      {urnet::SidecarTeamAuditPersonRemoved, "team_audit_person_removed", "Person removed"},
      {urnet::SidecarTeamAuditPersonLeft, "team_audit_person_left", "Person left"},
      {urnet::SidecarTeamAuditPersonSuspended, "team_audit_person_suspended",
       "Person’s access suspended"},
      {urnet::SidecarTeamAuditPersonRestored, "team_audit_person_restored",
       "Person’s access given back"},
      {urnet::SidecarTeamAuditPersonAsked, "team_audit_person_asked", "Person requested"},
      {urnet::SidecarTeamAuditPersonWithdrawn, "team_audit_person_withdrawn",
       "Person request withdrawn"},
      {urnet::SidecarTeamAuditGroupChanged, "team_audit_group_changed", "Directory group changed"},
      {urnet::SidecarTeamAuditRolesChanged, "team_audit_roles_changed", "Roles changed"},
      {urnet::SidecarTeamAuditRoleFollow, "team_audit_role_follow",
       "Changed whether a role follows a group"},
      {urnet::SidecarTeamAuditRoleLeave, "team_audit_role_leave",
       "Took a role from somebody who left its group"},
      {urnet::SidecarTeamAuditRemovalSigned, "team_audit_removal_signed", "Removal signed"},
      {urnet::SidecarTeamAuditPersonAccessEnded, "team_audit_person_access_ended",
       "Person’s access ended"},
      {urnet::SidecarTeamAuditDeviceAccessEnded, "team_audit_device_access_ended",
       "Device’s access ended"},
      {urnet::SidecarTeamAuditAccessSuspended, "team_audit_access_suspended",
       "Device or person suspended"},
      {urnet::SidecarTeamAuditDeviceOwnerChanged, "team_audit_device_owner_changed",
       "Device’s owner changed"},
      {urnet::SidecarTeamAuditPreapprovalAdded, "team_audit_preapproval_added",
       "Pre-approval added"},
      {urnet::SidecarTeamAuditPreapprovalRemoved, "team_audit_preapproval_removed",
       "Pre-approval removed"},
      {urnet::SidecarTeamAuditChangeProposed, "team_audit_change_proposed", "Change proposed"},
      {urnet::SidecarTeamAuditChangeSigned, "team_audit_change_signed", "Change signed"},
      {urnet::SidecarTeamAuditChangeDue, "team_audit_change_due", "Planned change made"},
      {urnet::SidecarTeamAuditCheckoutOpened, "team_audit_checkout_opened",
       "Payment page for the plan opened"},
      {urnet::SidecarTeamAuditSeatsAdded, "team_audit_seats_added", "Seats added"},
      {urnet::SidecarTeamAuditSeatsRemoved, "team_audit_seats_removed", "Seats removed"},
      {urnet::SidecarTeamAuditChargesOn, "team_audit_charges_on",
       "Paying for data on other sites turned on"},
      {urnet::SidecarTeamAuditChargesOff, "team_audit_charges_off",
       "Paying for data on other sites turned off"},
      {urnet::SidecarTeamAuditAppDisconnected, "team_audit_app_disconnected",
       "A person’s app was disconnected"},
      {urnet::SidecarTeamAuditAuthKeyCreated, "team_audit_auth_key_created", "Auth key created"},
      {urnet::SidecarTeamAuditAuthKeyRevoked, "team_audit_auth_key_revoked", "Auth key revoked"},
      {urnet::SidecarTeamAuditApiKeyCreated, "team_audit_api_key_created", "API key created"},
      {urnet::SidecarTeamAuditApiKeyDeleted, "team_audit_api_key_deleted", "API key deleted"},
      {urnet::SidecarTeamAuditOauthClientCreated, "team_audit_oauth_client_created",
       "OAuth client created"},
      {urnet::SidecarTeamAuditOauthClientRevoked, "team_audit_oauth_client_revoked",
       "OAuth client revoked"},
      {urnet::SidecarTeamAuditProviderSecretChanged, "team_audit_provider_secret_changed",
       "Identity provider’s client secret changed"},
      {urnet::SidecarTeamAuditProviderRemoved, "team_audit_provider_removed",
       "Identity provider removed"},
      {urnet::SidecarTeamAuditProviderKeyMade, "team_audit_provider_key_made",
       "Sign-in key for the identity provider made"},
      {urnet::SidecarTeamAuditProviderKeyUsed, "team_audit_provider_key_used",
       "Sign-in key for the identity provider changed"},
      {urnet::SidecarTeamAuditSignInRequired, "team_audit_sign_in_required",
       "Provider’s sign-in required"},
      {urnet::SidecarTeamAuditSignInNotRequired, "team_audit_sign_in_not_required",
       "Other ways to sign in allowed"},
      {urnet::SidecarTeamAuditSignInDeadlineLifted, "team_audit_sign_in_deadline_lifted",
       "Deadline to sign in again lifted"},
      {urnet::SidecarTeamAuditSignInRepaired, "team_audit_sign_in_repaired",
       "Owner opened the repair of the sign-in"},
      {urnet::SidecarTeamAuditPersonLetBackIn, "team_audit_person_let_back_in",
       "Person let back in"},
      {urnet::SidecarTeamAuditProviderAdded, "team_audit_provider_added",
       "Identity provider added"},
      {urnet::SidecarTeamAuditSyncTokenCreated, "team_audit_sync_token_created",
       "Directory sync token created"},
      {urnet::SidecarTeamAuditSyncTurnedOff, "team_audit_sync_turned_off",
       "Directory sync turned off"},
      {urnet::SidecarTeamAuditWebhookAdded, "team_audit_webhook_added", "Webhook added"},
      {urnet::SidecarTeamAuditWebhookRemoved, "team_audit_webhook_removed", "Webhook removed"},
      {urnet::SidecarTeamAuditWebhookSkipped, "team_audit_webhook_skipped",
       "Webhook missed events"},
      {urnet::SidecarTeamAuditDomainAdded, "team_audit_domain_added", "Domain added"},
      {urnet::SidecarTeamAuditDomainVerified, "team_audit_domain_verified", "Domain verified"},
      {urnet::SidecarTeamAuditDomainRemoved, "team_audit_domain_removed", "Domain removed"},
      {urnet::SidecarTeamAuditDomainDropped, "team_audit_domain_dropped", "Domain dropped"},
      {urnet::SidecarTeamAuditWebNameAdded, "team_audit_web_name_added", "Public name added"},
      {urnet::SidecarTeamAuditWebNameRemoved, "team_audit_web_name_removed", "Public name removed"},
      {urnet::SidecarTeamAuditWebNameChecked, "team_audit_web_name_checked", "Public name checked"},
      {urnet::SidecarTeamAuditRecordsChanged, "team_audit_records_changed", "DNS records changed"},
      {urnet::SidecarTeamAuditRecordsPaused, "team_audit_records_paused", "DNS records paused"},
      {urnet::SidecarTeamAuditRecordsResumed, "team_audit_records_resumed", "DNS records resumed"},
      {urnet::SidecarTeamAuditRecordsRestored, "team_audit_records_restored",
       "DNS records changed by a restore"},
      {urnet::SidecarTeamAuditCertificateChanged, "team_audit_certificate_changed",
       "Custom certificate changed"},
      {urnet::SidecarTeamAuditCertificateDue, "team_audit_certificate_due",
       "Custom certificate needs renewal"},
      {urnet::SidecarTeamAuditMailRecordsChanged, "team_audit_mail_records_changed",
       "Mail records changed"},
      {urnet::SidecarTeamAuditMailOff, "team_audit_mail_off", "Mail turned off for the network"},
      {urnet::SidecarTeamAuditMailOn, "team_audit_mail_on", "Mail turned on for the network"},
      {urnet::SidecarTeamAuditMailRecordsFault, "team_audit_mail_records_fault",
       "Mail records need a fix"},
      {urnet::SidecarTeamAuditMailRecordsFixed, "team_audit_mail_records_fixed",
       "Mail records fixed"},
      {urnet::SidecarTeamAuditMailRecordsAsked, "team_audit_mail_records_asked",
       "Mail record fix requested"},
      {urnet::SidecarTeamAuditProjectNotRestored, "team_audit_project_not_restored",
       "Project not restored"},
      {urnet::SidecarTeamAuditProjectPartlyRestored, "team_audit_project_partly_restored",
       "Project partly restored"},
      {urnet::SidecarTeamAuditIndexerRestarted, "team_audit_indexer_restarted",
       "Indexer started again on a new computer"},
      {urnet::SidecarTeamAuditRestrictionAdded, "team_audit_restriction_added",
       "Restriction added"},
      {urnet::SidecarTeamAuditRestrictionLifted, "team_audit_restriction_lifted",
       "Restriction lifted"},
  };
  return words;
}

// What it was in words, else the server's own word.
std::string EventTitle(const Event& event) {
  for (const EventWord& word : EventWords()) {
    if (event.word_id == word.id) return T_(word.key, word.english);
  }
  return Outside(event.action_id);
}

// An address, else the start of the id.
std::string Party(const std::string& email, const std::string& id) {
  return email.empty() ? ShortId(id) : Outside(email);
}

// A person by their address, and what is no person by what it is.
std::string Actor(const Event& event) {
  if (event.actor_kind_id == urnet::SidecarTeamAuditActorSystem) return "URnetwork";
  if (event.actor_kind_id == urnet::SidecarTeamAuditActorDirectory)
    return T_("team_sync", "Directory sync");
  if (event.actor_kind_id == urnet::SidecarTeamAuditActorApiKey)
    return T_("sessions_kind_api_key_client", "API key");
  if (event.actor_kind_id == urnet::SidecarTeamAuditActorClient ||
      event.actor_kind_id == urnet::SidecarTeamAuditActorSidecar)
    return T_("device", "Device");
  return Party(event.actor_name, event.actor_id);
}

// The address, the kind and the whole id, each where there is one.
std::string WholeParty(const std::string& email, const std::string& kind, const std::string& id) {
  std::string whole;
  for (const std::string& part : {email, kind, id}) {
    if (!part.empty()) whole += (whole.empty() ? "" : "\n") + Outside(part);
  }
  return whole;
}

std::string DayTitle(const std::string& day) {
  if (day == urnet::SidecarDayToday) return T_("burner_today", "Today");
  if (day == urnet::SidecarDayYesterday) return T_("burner_yesterday", "Yesterday");
  if (day == urnet::SidecarDayWeek) return T_("burner_this_week", "This week");
  // "2026-11"
  int year = 0, month = 0;
  if (std::sscanf(day.c_str(), "%d-%d", &year, &month) != 2) return day;
  const Glib::ustring name = MonthText(year, month);
  return name.empty() ? day : std::string(name.substr(0, 1).uppercase() + name.substr(1));
}

// As much of an event's time as the day over it doesn't say.
std::string TimeUnder(const std::string& day, int64_t atMillis) {
  const bool clock = day == urnet::SidecarDayToday || day == urnet::SidecarDayYesterday;
  const bool week = day == urnet::SidecarDayWeek;
  if (!clock && !week) return DayAndTime(atMillis);
  const auto at = Glib::DateTime::create_now_local(atMillis / 1000);
  return at ? InOwnDigits(at.format(clock ? "%R" : "%a %R")) : std::string();
}

using Decided = urnet::SidecarTeamAuditDecidedRow;

// One signed change that the shortened log's own list decided.
std::string DecidedTitle(const Decided& row) {
  const std::string device = InSentence(Party(row.device_name, row.device_id));
  if (row.kind_id == urnet::SidecarTeamDecidedAddDevice)
    return Format(T_("team_audit_decided_add_device", "Add {}"), device);
  if (row.kind_id == urnet::SidecarTeamDecidedConfirmDevice)
    return Format(T_("team_audit_decided_confirm_device", "Confirm {}"), device);
  if (row.kind_id == urnet::SidecarTeamDecidedRemoveDevice)
    return Format(T_("team_audit_decided_remove_device", "Remove {}"), device);
  if (row.kind_id == urnet::SidecarTeamDecidedRemovePerson)
    return Format(T_("team_audit_decided_remove_person", "Remove {}"),
                  InSentence(Party(row.person_name, row.person_id)));
  return T_("team_audit_decided_other", "Another change");
}

// The person, else the device, else the start of an id.
std::string Signer(const std::string& person, const std::string& device,
                   const std::string& personId, const std::string& deviceId) {
  if (!person.empty()) return Outside(person);
  if (!device.empty()) return Outside(device);
  return ShortId(personId.empty() ? deviceId : personId);
}

std::string DecidedNote(const Decided& row) {
  std::string note = row.took ? T_("team_audit_decided_took", "Took effect")
                              : T_("team_audit_decided_not", "Didn’t take effect");
  note += "\n";
  note += row.signer_person_id.empty() && row.signer_device_id.empty()
              ? std::string(T_("team_audit_decided_recovery", "Signed with a recovery key"))
              : Format(T_("team_audit_decided_signed", "Signed by {}"),
                       InSentence(Signer(row.signer_person_name, row.signer_device_name,
                                         row.signer_person_id, row.signer_device_id)));
  note += "\n";
  note += Format(T_("team_audit_decided_list", "The list: {0}, {1}"),
                 InSentence(Signer(row.list_person_name, row.list_device_name, row.list_person_id,
                                   row.list_device_id)),
                 DayAndTime(row.list_millis));
  return note;
}

// What this device took from a log that had been shortened, for an Owner, after the log.
class DecidedPart : public Column {
 public:
  DecidedPart() {
    set_visible(false);
    AddTitle(T_("team_audit_decided_title", "Decided by the shortened log"));
    AddNote(T_("team_audit_decided_line",
               "This device joined a log that had been shortened. For these signed changes it "
               "can’t check whether they took effect, so the log’s own list decides. None of them "
               "gives anybody a role."));
    AddCard(rows_);
  }
  void Show(bool shown, const std::vector<Decided>& decided) {
    set_visible(shown && !decided.empty());
    std::vector<std::string> keys;
    for (const Decided& row : decided) keys.push_back(row.key);
    rows_.Show(keys, [&decided](Row& row, size_t i) {
      row.SetTitle(DecidedTitle(decided[i]));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(DecidedNote(decided[i]));
    });
  }

 private:
  KeyedGroup rows_;
};

class TeamAuditScreen : public ListScreen<Controller, Snapshot, Event> {
 public:
  explicit TeamAuditScreen(const ScreenContext& context)
      : ListScreen(context, T_("team_audit_log", "Audit log")) {
    head().AddBlock(read());
    list().SetTail(decided_);
    list().onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };
    list().MakeCards([this](Row& row, const Event& event) { DrawEvent(row, event); },
                     [this](const Event& event) { return DayTitle(DayOf(event.key)); });
    Open([](const urnet::Sidecar& sidecar,
            const urnet::Api& api) { return sidecar.openTeamAuditViewController(api); },
         [](const Controller& c) {
           // the events' days are this machine's
           const Zone zone = LocalZone();
           c.setTimeZone(zone.name, zone.offsetSeconds);
         });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    if (snapshot) KeepOrder(*snapshot);
    ShowRows(snapshot, TeamReadWords(snapshot && snapshot->read ? snapshot->read->error_id : "",
                                     T_("compute_breakdown_empty", "Nothing to show.")));
    if (snapshot && NameDays(ValuesOf(snapshot->days))) {
      list().NameGroups();
      list().RedrawRows();  // each time says what its day doesn't
    }
    decided_.Show(snapshot && snapshot->show_decided,
                  snapshot ? ValuesOf(snapshot->decided) : std::vector<Decided>{});
    const bool webhooks = snapshot && snapshot->show_webhooks;
    if (webhooks == hasMenu_) return;
    hasMenu_ = webhooks;
    std::vector<Action> menu;
    if (webhooks)
      menu.push_back(
          {T_("team_webhooks", "Webhooks"), [this] { context().open(Route{kTeamWebhooks}); }});
    SetMenu(menu);
  }

 private:
  void DrawEvent(Row& row, const Event& event) {
    row.SetTitle(EventTitle(event));
    row.SetNote(JoinFacts({Actor(event),
                           event.target_shown ? Party(event.target_name, event.target_id) : "",
                           event.result_told ? "" : Outside(event.result_id)}));
    row.SetNoteLines(-1);
    row.SetGo(TimeUnder(DayOf(event.key), event.event_millis));
    row.OnPress([this, event] { ShowEvent(event); });
  }

  // All that the log holds of an event: whole ids, and the server's own words, which an
  // export has too.
  void ShowEvent(const Event& event) {
    event_ = std::make_unique<LiveSheet>(*this, EventTitle(event), [] {});
    event_->column().append(*MakeNote(DayAndTime(event.event_millis)));
    std::vector<std::pair<Glib::ustring, Glib::ustring>> facts = {
        {T_("team_audit_event", "Event"), Outside(event.action_id)}};
    const auto add = [&facts](const char* name, const std::string& value) {
      if (!value.empty()) facts.emplace_back(name, value);
    };
    add(T_("team_audit_by", "Done by"),
        WholeParty(event.actor_name, event.actor_kind_id, event.actor_id));
    add(T_("team_audit_target", "Applies to"),
        WholeParty(event.target_name, event.target_kind_id, event.target_id));
    add(T_("team_audit_result", "Result"), Outside(event.result_id));
    auto* card = Gtk::make_managed<Group>();
    card->AddBlock(*MakeFacts(facts));
    event_->column().append(*card);
    auto* done = MakeButton(ButtonKind::Primary, {T_("done", "Done"), [this] { event_->close(); }});
    done->set_hexpand(true);
    event_->SetFoot(*done);
    event_->present();
  }

  // The keys of the rows that are held, in their order, which the days count.
  void KeepOrder(const Snapshot& snapshot) {
    if (!snapshot.list) return;
    const auto& rows = ValuesOf(snapshot.rows);
    const auto splices =
        RowSplices(keys_.size(), snapshot.list->reset, ValuesOf(snapshot.list->edits), rows.size());
    if (!splices) return;
    for (const RowSplice& splice : *splices) {
      const auto at = keys_.begin() + static_cast<std::ptrdiff_t>(splice.start);
      keys_.erase(at, at + static_cast<std::ptrdiff_t>(splice.removed));
      std::vector<std::string> added;
      for (size_t i = 0; i < splice.added; ++i) added.push_back(rows[splice.from + i].key);
      keys_.insert(keys_.begin() + static_cast<std::ptrdiff_t>(splice.start), added.begin(),
                   added.end());
    }
  }

  // Whether a row's day is another one than it was.
  bool NameDays(const std::vector<urnet::SidecarTeamAuditDay>& days) {
    std::map<std::string, std::string> named;
    size_t at = 0;
    for (const auto& day : days) {
      for (int64_t i = 0; i < day.count && at < keys_.size(); ++i) named[keys_[at++]] = day.day;
    }
    if (named == days_) return false;
    days_ = std::move(named);
    return true;
  }
  std::string DayOf(const std::string& key) const {
    const auto day = days_.find(key);
    return day == days_.end() ? std::string() : day->second;
  }

  std::vector<std::string> keys_;
  std::map<std::string, std::string> days_;
  bool hasMenu_ = false;
  std::unique_ptr<LiveSheet> event_;
  DecidedPart decided_;
};

// Where the log is sent, for an Owner.
class TeamWebhooksScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit TeamWebhooksScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("team_webhooks", "Webhooks")), change_(*this) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    column().AddCard(webhooks_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamAuditViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    ReadView view = UnavailableView({});
    if (snapshot && snapshot->show_webhooks && snapshot->webhooks_read) {
      view = ReadViewOf(
          *snapshot->webhooks_read,
          TeamReadWords(snapshot->webhooks_read, T_("compute_breakdown_empty", "Nothing to show.")));
    } else if (snapshot) {
      // the Team's own read says why there are none for this person
      view = ReadViewFor(snapshot, TeamReadWords(snapshot->read));
      if (view.body == ReadBody::Content) view = ReadView{};
    }
    read_.Show(view);
    const bool may = snapshot && snapshot->webhooks_reason_id.empty();
    std::vector<Webhook> webhooks;
    if (snapshot && view.body == ReadBody::Content) webhooks = ValuesOf(snapshot->webhooks);
    std::vector<std::string> keys;
    for (const Webhook& webhook : webhooks) keys.push_back(webhook.id);
    webhooks_.Show(keys, [&](Row& row, size_t i) {
      row.SetTitle(Outside(webhooks[i].url));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(0 < webhooks[i].fail_millis
                      ? Format(T_("team_webhook_failing", "Failing since {}"),
                               DayAndTime(webhooks[i].fail_millis))
                      : std::string());
      if (may) {
        row.SetAction(
            {T_("remove", "Remove"),
             [this, id = keys[i]] { Act([id](const Controller& c) { c.openRemoveWebhook(id); }); },
             true});
      } else {
        row.SetValue({});
      }
    });
    std::vector<FootButton> foot;
    if (snapshot && snapshot->show_webhooks)
      foot.push_back({ButtonKind::Primary,
                      {T_("team_webhook_add", "Add a webhook"),
                       [this] { Act([](const Controller& c) { c.openAddWebhook(); }); }, false,
                       may && !snapshot->webhooks_full}});
    ShowFoot(foot, foot.empty() ? std::string() : TeamReason(snapshot->webhooks_reason_id));
    ShowChange(snapshot ? snapshot->change : std::nullopt);
  }

 private:
  void ShowChange(const std::optional<Change>& change) {
    const bool done = change && change->state_id == urnet::SidecarTeamStepDone;
    const bool removes = change && change->act_id == urnet::SidecarTeamWebhookRemove;
    if (!change || (removes && done)) {
      change_.Show(std::nullopt);
      return;
    }
    const bool failed = change->state_id == urnet::SidecarTeamStepFailed;
    // one that was refused is corrected in place, and one that isn't known is not
    const bool over =
        done || (failed && (removes || change->error_id == urnet::SidecarTeamErrorUnknown));
    ActSheet::Face face;
    const int64_t id = face.id = change->id;
    face.phase = over ? "over" : "asks";
    face.title =
        removes ? Format(T_("models_remove_title", "Remove {}?"), InSentence(Outside(change->url)))
                : std::string(T_("team_webhook_add", "Add a webhook"));
    if (!over) {
      face.act = Action{removes ? T_("remove", "Remove") : T_("add", "Add"),
                        [this, id] { Act([id](const Controller& c) { c.confirmChange(id); }); },
                        removes, removes || change->can_send};
      face.busy = change->state_id == urnet::SidecarTeamStepSending;
    }
    face.left = [this, id] { Act([id](const Controller& c) { c.closeChange(id); }); };
    if (change_.Show(face)) {
      url_ = nullptr;
      why_ = refused_ = nullptr;
      if (done) {
        FillSecret(change->secret);
      } else if (removes || over) {
        change_.column().append(*MakeParagraph(
            over ? RefusalText(change->error_id, change->error_message)
                 : T_("team_webhook_remove_effect", "The audit log is no longer sent there.")));
      } else {
        FillAddress(id, change->url);
      }
    }
    if (!url_) return;
    url_->SetWrong(!change->url_error_id.empty());
    url_->set_sensitive(!face.busy);
    why_->Show(TeamReason(change->send_reason_id));
    refused_->Show(RefusalText(change->error_id, change->error_message));
  }

  void FillSecret(const std::string& secret) {
    change_.column().append(
        *MakeParagraph(T_("team_secret_once", "Copy it now. It’s shown only once.")));
    auto* card = Gtk::make_managed<Group>();
    auto* row = Gtk::make_managed<Row>();
    // the webhook's key is here this once: only Done closes the sheet until it was copied
    change_.sheet().SetGivesOnce();
    ShowCopyRow(*row, T_("private_extender_secret", "Secret"), secret, {}, true,
                [this] { change_.sheet().Taken(); });
    card->Add(*row);
    change_.column().append(*card);
  }

  void FillAddress(int64_t id, const std::string& url) {
    url_ = Gtk::make_managed<LineField>(T_("burner_address_label", "Address"),
                                        LineField::Kind::Address);
    url_->Fill(url);
    url_->onEdit = [this, id](const std::string& text) {
      Act([id, text](const Controller& c) { c.setWebhookUrl(id, text); });
    };
    // an address is judged once the person has left the field
    url_->onLeave = [this, id] { Act([id](const Controller& c) { c.leaveWebhookUrl(id); }); };
    why_ = Gtk::make_managed<Why>();
    refused_ = Gtk::make_managed<Why>();
    change_.column().append(*url_);
    change_.column().append(*why_);
    change_.column().append(*refused_);
  }

  HeadRead read_;
  KeyedGroup webhooks_;
  ActSheet change_;
  // in change_, while it asks for an address
  LineField* url_ = nullptr;
  Why* why_ = nullptr;
  Why* refused_ = nullptr;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.show_webhooks = true;
  snapshot.webhooks_read = snapshot.read;
  std::vector<Event> events;
  const int64_t now = g_get_real_time() / 1000;
  constexpr int64_t kHour = 60 * 60 * 1000;
  const auto add = [&](const char* word, const char* action, const char* kind, const char* actor,
                       const char* target, int64_t hoursAgo) {
    Event event;
    event.key = std::to_string(events.size() + 1);
    event.event_millis = now - hoursAgo * kHour;
    event.word_id = word;
    event.action_id = action;
    event.actor_kind_id = kind;
    event.actor_id = "0190a1f2-88f1-7a4f-9d10-2f6c1b7e0001";
    event.actor_name = actor;
    event.target_kind_id = "member";
    event.target_id = "4be81c70-88f1-7a4f-9d10-2f6c1b7e0004";
    event.target_name = target;
    event.target_shown = *target != 0;
    event.result_id = "ok";
    event.result_told = true;
    events.push_back(event);
  };
  add(urnet::SidecarTeamAuditPersonInvited, "member.invite", "member", "sam@northwind.example",
      "somebody.with-a-very-long-address@design.northwind.example", 0);
  add(urnet::SidecarTeamAuditPersonAdded, "member.add", urnet::SidecarTeamAuditActorDirectory, "",
      "dana@northwind.example", 0);
  add("", "policy.simulate", urnet::SidecarTeamAuditActorApiKey, "", "", 30);
  events.back().result_id = "refused";
  events.back().result_told = false;
  add(urnet::SidecarTeamAuditDomainVerified, "domain.verify", urnet::SidecarTeamAuditActorSystem,
      "", "northwind.example", 75);
  add(urnet::SidecarTeamAuditTeamCreated, "network.create", "member", "sam@northwind.example", "",
      1100);
  SampleRows(snapshot.list, snapshot.rows, std::move(events));
  const auto day = [](const char* name, int64_t count) {
    urnet::SidecarTeamAuditDay made;
    made.day = name;
    made.count = count;
    return made;
  };
  snapshot.days = {day(urnet::SidecarDayToday, 2), day(urnet::SidecarDayYesterday, 1),
                   day(urnet::SidecarDayWeek, 1), day("2025-11", 1)};
  Webhook webhook;
  webhook.id = "1";
  webhook.url = "https://hooks.northwind.example/urnetwork/audit";
  Webhook fails = webhook;
  fails.id = "2";
  fails.url = "https://siem.northwind.example/in";
  fails.fail_millis = now - 5 * kHour;
  snapshot.webhooks = {webhook, fails};
  return snapshot;
}

Snapshot SampleChange(const char* act, const char* step) {
  Snapshot snapshot = Sample();
  snapshot.change = Change{};
  snapshot.change->id = 1;
  snapshot.change->act_id = act;
  snapshot.change->state_id = step;
  if (std::string(act) == urnet::SidecarTeamWebhookRemove)
    snapshot.change->url = snapshot.webhooks->at(0).url;
  if (std::string(step) == urnet::SidecarTeamStepDone)
    snapshot.change->secret = "a-sample-that-opens-nothing";
  return snapshot;
}

void AddPreviews(Areas& areas) {
  areas.AddPreview("team-audit", {Section::Account, {}, MakesSample<TeamAuditScreen>(Sample())});
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamWebhooksScreen>(sample)});
  };
  add("team-webhooks", Sample());
  add("team-webhook-add", SampleChange(urnet::SidecarTeamWebhookAdd, urnet::SidecarTeamStepEdit));
  add("team-webhook-made", SampleChange(urnet::SidecarTeamWebhookAdd, urnet::SidecarTeamStepDone));
  add("team-webhook-remove",
      SampleChange(urnet::SidecarTeamWebhookRemove, urnet::SidecarTeamStepConfirm));
}
#endif

}  // namespace

void AddTeamAudit(Areas& areas) {
  areas.AddScreen(kTeamAudit, MakesScreen<TeamAuditScreen>());
  areas.AddScreen(kTeamWebhooks, MakesScreen<TeamWebhooksScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
