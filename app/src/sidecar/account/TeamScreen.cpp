// Team (TM1): what waits for the person first, then the Team with its people, its ways in
// and its settings, each a page of its own; and in a network of the person's own what a
// Team adds (A4). The network switcher (A3) is a page over it.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamDelete.hpp"
#include "sidecar/account/TeamLeave.hpp"
#include "sidecar/account/TeamPlan.hpp"
#include "sidecar/account/TeamRepair.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/storage/Storage.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamViewController;
using Leaving = urnet::SidecarTeamLeaveViewController;
using Snapshot = urnet::SidecarTeamSnapshot;
using TeamRow = urnet::SidecarTeamRow;
using Network = urnet::SidecarTeamNetworkRow;
using Charges = urnet::SidecarTeamCharges;
using OwnKeys = urnet::SidecarTeamOwnKeys;
using Plan = urnet::SidecarTeamPlanSnapshot;

constexpr const char* kServicesUrl = "https://ur.io/services";

std::string RowTitle(const std::string& id) {
  if (id == urnet::SidecarTeamRowPeople) return T_("team_people", "People");
  if (id == urnet::SidecarTeamRowDevices) return T_("devices", "Devices");
  if (id == urnet::SidecarTeamRowWaiting) return T_("waiting_for_approval", "Waiting for approval");
  if (id == urnet::SidecarTeamRowAuthKeys) return T_("team_auth_keys", "Auth keys");
  if (id == urnet::SidecarTeamRowOauthClients) return T_("team_oauth_clients", "OAuth clients");
  if (id == urnet::SidecarTeamRowRoles) return T_("team_roles", "Roles");
  if (id == urnet::SidecarTeamRowAccessRules) return T_("team_scope_policy", "Access rules");
  if (id == urnet::SidecarTeamRowIdentityProvider)
    return T_("team_identity_provider", "Identity provider");
  if (id == urnet::SidecarTeamRowCustomDomain) return T_("team_custom_domain", "Custom domain");
  if (id == urnet::SidecarTeamRowAuditLog) return T_("team_audit_log", "Audit log");
  if (id == urnet::SidecarTeamRowBilling) return T_("team_billing", "Billing");
  if (id == urnet::SidecarTeamRowProjects) return T_("git_repositories", "Repositories");
  if (id == urnet::SidecarTeamRowAgents) return T_("agent_access_title", "Shared sessions");
  return id;
}

// The page of a row, "" for one that has none here.
std::string RowPage(const std::string& id) {
  if (id == urnet::SidecarTeamRowPeople) return kTeamPeople;
  if (id == urnet::SidecarTeamRowWaiting) return kTeamWaiting;
  if (id == urnet::SidecarTeamRowAuthKeys) return kTeamAuthKeys;
  if (id == urnet::SidecarTeamRowOauthClients) return kTeamOauthClients;
  if (id == urnet::SidecarTeamRowRoles) return kTeamRoles;
  if (id == urnet::SidecarTeamRowAccessRules) return kTeamRules;
  if (id == urnet::SidecarTeamRowIdentityProvider) return kTeamSignIn;
  if (id == urnet::SidecarTeamRowCustomDomain) return kTeamDomains;
  if (id == urnet::SidecarTeamRowAuditLog) return kTeamAudit;
  if (id == urnet::SidecarTeamRowBilling) return kTeamPlan;
  if (id == urnet::SidecarTeamRowProjects) return kTeamProjects;
  if (id == urnet::SidecarTeamRowAgents) return kTeamAgents;
  return {};
}

std::string SectionTitle(const std::string& id) {
  if (id == urnet::SidecarTeamSectionAccess) return T_("team_access", "Access");
  if (id == urnet::SidecarTeamSectionSettings) return T_("settings", "Settings");
  return {};
}

// A tally past which the server counted no further: "100+".
std::string Tally(const TeamRow& row) {
  if (!row.has_count) return {};
  return CountText(row.count) + (row.count_over ? "+" : "");
}

class TeamScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit TeamScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("account_team", "Team")),
        charges_(*this),
        ownKeys_(*this),
        leave_(*this, {[this](int64_t id) { Leave(id); },
                       [this] { RetryLeaving(); },
                       [this] { leaving_.reset(); },
                       [this] {
                         if (const auto& backUp = this->context().host.window().backUpKey) backUp();
                       },
                       [this] { this->context().host.SignInToAccount(); }}),
        deletion_(*this, {[this](int64_t id, const std::string& name) {
                            Act([id, name](const Controller& c) { c.setDeletionName(id, name); });
                          },
                          [this](int64_t id) { Delete(id); },
                          [this](int64_t id) {
                            Act([id](const Controller& c) { c.cancelDeletion(id); });
                          },
                          [this] {
                            if (const auto& backUp = this->context().host.window().backUpKey)
                              backUp();
                          },
                          [this] { this->context().open(Route{storage::kTakeout}); }}) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    column().AddCard(short_);
    column().AddCard(waits_);
    column().AddCard(ask_);
    column().AddCard(join_);
    column().AddCard(standing_);
    plan_ = MakeParagraph(
        T_("team_create_features",
           "Add people and devices, give each role its own address range, and use your own sign-in "
           "and domain. Each seat increases the team’s limits by about one Pro plan."));
    column().AddBlock(*plan_);
    column().AddCard(aboutPlan_);
    column().AddCard(team_);
    // the sdk's order, which it keeps
    for (const char* id : {urnet::SidecarTeamSectionPeople, urnet::SidecarTeamSectionAccess,
                           urnet::SidecarTeamSectionSettings}) {
      Section& section = sections_[id];
      const std::string title = SectionTitle(id);
      if (!title.empty()) section.title = column().AddTitle(title);
      section.rows = Gtk::make_managed<KeyedGroup>();
      column().AddCard(*section.rows);
    }
    column().AddCard(more_);
    column().AddCard(last_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamViewController(api);
    });
    // whether this device is in the Team's network at all
    Hold<urnet::SidecarTeamAskViewController, urnet::SidecarTeamAskSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openTeamAskViewController(api);
        },
        [this](const urnet::SidecarTeamAskSnapshot* ask) {
          askDevice_ = ask ? ask->device_id : std::string();
          ShowAsk();
        });
    // and who lets it in
    Hold<urnet::SidecarWaitingViewController, urnet::SidecarWaitingSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openWaitingViewController(api);
        },
        [this](const urnet::SidecarWaitingSnapshot* waiting) {
          letInBy_ = waiting ? waiting->by_id : std::string();
          ShowAsk();
        });
    // and how its plan stands, for the row that opens Billing
    HoldByApi<urnet::SidecarTeamPlanViewController, Plan>(
        OpensPlan(context), [this](const Plan* plan) {
          planRead_ = plan ? std::optional(*plan) : std::nullopt;
          if (const Snapshot* last = lastSnapshot()) Draw(last);
        });
  }

#ifdef UR_DEVELOPER_SHELL
  // The page as the plan's own controller changes it.
  void ShowPlanSample(const Snapshot& page, const Plan& plan) {
    ShowSample(page);
    planRead_ = plan;
    Draw(&page);
  }
  // The page with the sheet over it that leaves the Team.
  void ShowLeaveSample(const Snapshot& page, const TeamLeaveSheet::Snapshot& sample,
                       bool keyAtRisk) {
    ShowSample(page);
    leave_.Open(page.network_name, keyAtRisk);
    leave_.Show(&sample);
  }
#endif

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadView view = ReadViewFor(
        snapshot, snapshot ? TeamReadWords(snapshot->read) : TeamReadWords(std::string()));
    read_.Show(view);
    const Snapshot none;
    const Snapshot& now = snapshot && view.body == ReadBody::Content ? *snapshot : none;
    const bool member = now.account_id == urnet::SidecarTeamAccountMember;
    const bool personal = now.account_id == urnet::SidecarTeamAccountPersonal;
    short_.Show(AdminsShort(now.admins_standing_id));
    ShowWaits(now);
    member_ = member;
    ShowAsk();
    join_.Show(now.show_join ? std::vector<std::string>{"join"} : std::vector<std::string>{},
               [this](Row& row, size_t) {
                 row.SetTitle(T_("team_join", "Join a Team"));
                 row.SetGo();
                 row.OnPress([this] { this->context().open(Route{kTeamJoin}); });
               });
    standing_.Show(now.account_id == urnet::SidecarTeamAccountStanding
                       ? T_("team_standing",
                            "This network is a team now. Sign in again to see its people and "
                            "settings.")
                       : "");
    plan_->set_visible(personal);
    // whether it is for sale, and at what price, is that page's to say
    aboutPlan_.Show(personal ? std::vector<std::string>{"plan"} : std::vector<std::string>{},
                    [this](Row& row, size_t) {
                      row.SetTitle(T_("team_plan_info", "About the Team plan"));
                      row.SetGo();
                      row.OnPress([this] { this->context().open(Route{kTeamPlan}); });
                    });
    ShowTeam(now, member);
    ShowSections(now, member);
    ShowMore(now, &now == snapshot);
    ShowLast(now);
    // another sidecar, or none
    if (!snapshot) EndLeaving();
    std::vector<FootButton> foot;
    if (now.show_add)
      foot.push_back(
          {ButtonKind::Primary,
           {T_("team_add", "Add to the team"), [this] { context().open(Route{kTeamAdd}); }, false,
            now.add_reason_id.empty()}});
    ShowFoot(foot, TeamReason(now.add_reason_id));
    AskCharges(now.charges ? now.charges->change : std::nullopt);
    AskOwnKeys(now.own_keys ? now.own_keys->change : std::nullopt);
    ShowDeletion(snapshot ? snapshot->deletion : std::nullopt);
  }

 private:
  struct Section {
    Gtk::Label* title = nullptr;
    KeyedGroup* rows = nullptr;
  };

  // The way to be let in, for a member's device that waits outside the Team's network until
  // an admin lets it in, whether it asked already or not.
  void ShowAsk() {
    const bool waits = askDevice_ == urnet::SidecarTeamAskWaits;
    const bool asks = member_ && letInBy_ == urnet::SidecarWaitingByAdmin &&
                      (waits || askDevice_ == urnet::SidecarTeamAskNone);
    ask_.Show(asks ? std::vector<std::string>{"ask"} : std::vector<std::string>{},
              [this, waits](Row& row, size_t) {
                row.SetTitle(T_("team_ask", "Ask to be let in"));
                row.SetNote(waits ? T_("team_ask_waits", "Waiting for somebody to let this device in")
                                  : "");
                row.SetGo();
                row.OnPress([this] { this->context().open(Route{kTeamAsk}); });
              });
  }

  // The most urgent first. A person removed at the server keeps their devices' access
  // until this one signs it, and a device waits for someone to look at it.
  void ShowWaits(const Snapshot& now) {
    // one that a later sdk adds has no words or page here
    std::vector<urnet::SidecarTeamAttention> known;
    const std::string standing = AdminsOneLeft(now.admins_standing_id);
    std::string shown;
    for (const auto& waits : ValuesOf(now.attention)) {
      if (waits.id != urnet::SidecarTeamAttentionRemovals &&
          waits.id != urnet::SidecarTeamAttentionChanges &&
          waits.id != urnet::SidecarTeamAttentionWaiting)
        continue;
      known.push_back(waits);
      shown += waits.id + " " + std::to_string(waits.count) + "\n";
      if (waits.id == urnet::SidecarTeamAttentionRemovals) shown += standing;
    }
    if (shown == shownWaits_) return;
    shownWaits_ = shown;
    while (Gtk::Widget* child = waits_.get_first_child()) waits_.remove(*child);
    for (const auto& waits : known) {
      const bool removals = waits.id == urnet::SidecarTeamAttentionRemovals;
      const bool changes = waits.id == urnet::SidecarTeamAttentionChanges;
      AttentionParts parts;
      parts.title = JoinFacts({removals  ? T_("team_removals_owed", "Removals to sign")
                               : changes ? T_("team_sign_owed", "Changes to sign")
                                         : T_("waiting_for_approval", "Waiting for approval"),
                               CountText(waits.count)});
      if (removals)
        parts.text = T_("team_removal_owed",
                        "Removed at the server. Their devices keep access until an admin signs "
                        "it.") +
                     (standing.empty() ? "" : "\n" + standing);
      parts.actions = {{T_("other_device_review", "Review"),
                        [this, page = removals ? kTeamPeople
                                      : changes ? kTeamRules
                                                : kTeamWaiting] {
                          this->context().open(Route{page});
                        }}};
      waits_.append(*MakeAttention(parts));
    }
    waits_.set_visible(!shown.empty());
  }

  void ShowTeam(const Snapshot& now, bool member) {
    team_.Show(member ? std::vector<std::string>{"team"} : std::vector<std::string>{},
               [&now](Row& row, size_t) {
                 row.SetTitle(Outside(now.network_name));
                 row.ShowWhole();
                 row.SetNoteLines(-1);
                 row.SetNote(JoinFacts(
                     {TeamRole(now.role_id), TeamTier(now.tier_id),
                      now.seats_known ? Format(T_("team_seats_used", "{0} of {1} seats used"),
                                               CountText(now.seats_used), CountText(now.seats_paid))
                                      : std::string()}));
               });
  }

  void ShowSections(const Snapshot& now, bool member) {
    for (const auto& [id, section] : sections_) {
      std::vector<const TeamRow*> rows;
      for (const auto& each : ValuesOf(now.sections)) {
        if (!member || each.id != id) continue;
        for (const TeamRow& row : ValuesOf(each.rows)) {
          if (Leads(row.id)) rows.push_back(&row);
        }
      }
      std::vector<std::string> keys;
      // a row that comes to work or stops is another one: it is pressed, or it is not
      for (const TeamRow* row : rows) keys.push_back(row->id + (row->enabled ? "" : " off"));
      section.rows->Show(keys, [&](Row& row, size_t i) { DrawRow(row, *rows[i], now); });
      if (section.title) section.title->set_visible(!rows.empty());
    }
  }

  // Whether the row does something here. One that the sdk names and this app has no page for
  // is left out, instead of an arrow that leads nowhere.
  bool Leads(const std::string& id) const {
    if (id == urnet::SidecarTeamRowCharges || id == urnet::SidecarTeamRowOwnKeys) return true;
    if (id == urnet::SidecarTeamRowDevices) {
      return static_cast<bool>(this->context().host.window().showDevices);
    }
    return !RowPage(id).empty();
  }

  void DrawRow(Row& row, const TeamRow& state, const Snapshot& now) {
    if (state.id == urnet::SidecarTeamRowCharges) {
      if (now.charges) DrawCharges(row, *now.charges);
      return;
    }
    if (state.id == urnet::SidecarTeamRowOwnKeys) {
      if (now.own_keys) DrawOwnKeys(row, *now.own_keys);
      return;
    }
    row.SetTitle(RowTitle(state.id));
    if (!state.enabled) {
      row.SetOff(TeamReason(state.reason_id));
      return;
    }
    std::string note = TeamReason(state.reason_id);
    if (state.id == urnet::SidecarTeamRowBilling && note.empty()) {
      note = BillingWords();
      row.SetNoteLines(-1);
    }
    row.SetNote(note);
    row.SetGo(Tally(state));
    row.OnPress([this, id = state.id] {
      if (id == urnet::SidecarTeamRowDevices) {
        this->context().host.window().showDevices();
      } else {
        this->context().open(Route{RowPage(id)});
      }
    });
  }

  // How the plan stands, over the page that says it whole: a payment that failed is not first
  // learned there. "" until it was read, and for one that may not read it.
  std::string BillingWords() const {
    if (!planRead_ || !planRead_->read || planRead_->read->state != urnet::SidecarReadContent)
      return {};
    const int64_t waiting = planRead_->seats ? planRead_->seats->waiting_count : 0;
    return JoinFacts(
        {planRead_->plan_on ? std::string()
                            : T_("team_plan_none",
                                 "This team has no plan. It has the limits of Community."),
         waiting > 0 ? Format(T_("team_seats_waiting", "Waiting for a seat: {}"),
                              CountText(waiting))
                     : std::string(),
         planRead_->payment_due
             ? T_("team_plan_payment_due",
                  "The last payment failed. Update the payment method to change the seats.")
             : std::string()});
  }

  // Whether the Team pays for its members' data on other people's sites. The server says
  // who may change it: for anyone else the row only shows it, and who can.
  void DrawCharges(Row& row, const Charges& charges) {
    const auto& change = charges.change;
    std::string now;
    if (change && !change->error_id.empty()) {
      now = RefusalText(change->error_id, change->error_message);
    } else if (change && change->state_id == urnet::SidecarTeamStepDone) {
      now = T_("team_charges_off_done", "Sites that are open now stop within about 10 minutes.");
    } else if (charges.reason_id == urnet::SidecarTeamNotRole) {
      now = T_("team_charges_who", "An Owner, Admin or Billing admin can change this.");
    } else if (charges.reason_id != urnet::SidecarTeamNotBusy) {
      now = TeamReason(charges.reason_id);
    }
    const std::string about =
        T_("team_charges_about",
           "Some sites ask visitors to pay for their own data. When someone on your team agrees, "
           "the team pays. Your team’s own sites aren’t affected.");
    row.SetTitle(T_("team_charges", "Pay for data on other people’s sites"));
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetNote(now.empty() ? about : about + "\n" + now);
    DrawAllowed(row, charges.allowed, charges.reason_id,
                [this](bool on) { Act([on](const Controller& c) { c.openCharges(on); }); });
  }

  // The end of a row that allows something: the switch, or what holds where it can't be changed.
  static void DrawAllowed(Row& row, bool allowed, const std::string& reasonId,
                          std::function<void(bool)> change) {
    row.SetBusy(reasonId == urnet::SidecarTeamNotBusy);
    if (reasonId.empty()) {
      row.SetSwitch(allowed, std::move(change));
    } else if (reasonId == urnet::SidecarTeamNotUnread) {
      row.SetValue({});  // neither on nor off
    } else if (reasonId != urnet::SidecarTeamNotBusy) {
      row.SetValue(allowed ? T_("on", "On") : T_("off", "Off"));
    }
  }

  // Whether members may run agents on provider keys of their own. It's in the rules that every
  // device checks, so it is changed on a device that signs them: elsewhere the row only shows it.
  void DrawOwnKeys(Row& row, const OwnKeys& keys) {
    const auto& change = keys.change;
    std::string note =
        T_("team_own_keys_about",
           "Members can run sessions on a key from their own account at a provider. The "
           "provider then bills them, not the team.");
    if (keys.some && keys.reason_id != urnet::SidecarTeamNotUnread)
      note += "\n" + std::string(T_("team_own_keys_some",
                                    "Your team’s rules allow keys of some providers only."));
    std::string now;
    if (change && !change->error_id.empty()) {
      now = RefusalText(change->error_id, {});
    } else if (keys.reason_id == urnet::SidecarTeamNotRole) {
      now = T_("team_own_keys_who", "An Owner, Admin or Network admin can change this.");
    } else if (keys.reason_id == urnet::SidecarTeamNotHere) {
      now = T_("team_own_keys_elsewhere", "An admin can change this on another device.");
    } else if (keys.reason_id != urnet::SidecarTeamNotBusy) {
      now = TeamReason(keys.reason_id);
    }
    row.SetTitle(T_("team_own_keys", "Members’ own provider keys"));
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetNote(now.empty() ? note : note + "\n" + now);
    DrawAllowed(row, keys.allowed, keys.reason_id,
                [this](bool on) { Act([on](const Controller& c) { c.openOwnKeys(on); }); });
  }

  // Only turning it off asks: agents that run on such a key stop.
  void AskOwnKeys(const std::optional<urnet::SidecarTeamOwnKeysChange>& change) {
    if (!change || change->state_id != urnet::SidecarTeamStepConfirm) {
      ownKeys_.Show(std::nullopt);
      return;
    }
    ActSheet::Face face;
    const int64_t id = face.id = change->id;
    face.title = T_("team_own_keys_off_title", "Stop members from using their own keys?");
    face.act =
        Action{T_("turn_off", "Turn off"),
               [this, id] { Act([id](const Controller& c) { c.confirmOwnKeys(id); }); }, true};
    face.left = [this, id] { Act([id](const Controller& c) { c.closeOwnKeys(id); }); };
    if (ownKeys_.Show(face)) {
      ownKeys_.column().append(*MakeParagraph(
          T_("team_own_keys_off_effect",
             "A session that runs on a member’s own key stops before its next request to a "
             "model. Members keep their keys, and can use them again once you turn this on.")));
    }
  }

  void AskCharges(const std::optional<urnet::SidecarTeamChargesChange>& change) {
    if (!change || change->state_id != urnet::SidecarTeamStepConfirm) {
      charges_.Show(std::nullopt);
      return;
    }
    ActSheet::Face face;
    const int64_t id = face.id = change->id;
    face.title = T_("team_charges_off_title", "Stop paying for other people’s sites?");
    face.act =
        Action{T_("turn_off", "Turn off"),
               [this, id] { Act([id](const Controller& c) { c.confirmCharges(id); }); }, true};
    face.left = [this, id] { Act([id](const Controller& c) { c.closeCharges(id); }); };
    if (charges_.Show(face)) {
      charges_.column().append(*MakeParagraph(
          T_("team_charges_off_effect",
             "Off also ends what members already agreed to. Turning it on again doesn’t bring "
             "that back. Sites that require visitors to pay won’t open for your team. A site "
             "that’s open now can take about 10 minutes to stop.")));
    }
  }

  void ShowMore(const Snapshot& now, bool read) {
    std::vector<std::string> keys;
    if (read) keys.push_back("switch");
    if (read && now.show_services) keys.push_back("services");
    more_.Show(keys, [&](Row& row, size_t i) {
      const bool services = keys[i] == "services";
      row.SetTitle(services ? T_("team_plan_services", "Plan it with us")
                            : T_("team_network_switch", "Switch network"));
      row.SetGo();
      row.OnPress([this, services] {
        if (services) {
          ext_launch::OpenUri(kServicesUrl);
        } else {
          this->context().open(Route{kTeamNetworks});
        }
      });
    });
  }

  // What ends the person's part in the Team, and the Team itself, which is the Owner's alone.
  void ShowLast(const Snapshot& now) {
    struct Way {
      const char* key;
      std::string reason;
    };
    std::vector<Way> ways;
    if (now.show_leave) ways.push_back({"leave", now.leave_reason_id});
    if (now.show_delete) ways.push_back({"delete", now.delete_reason_id});
    std::vector<std::string> keys;
    for (const Way& way : ways)
      keys.push_back(std::string(way.key) + (way.reason.empty() ? "" : "-off"));
    last_.Show(keys, [&](Row& row, size_t i) {
      const bool leaves = ways[i].key == std::string("leave");
      row.SetTitle(leaves ? T_("team_leave_action", "Leave the Team")
                          : T_("team_delete_action", "Delete Team"));
      if (!ways[i].reason.empty()) {
        row.SetOff(TeamReason(ways[i].reason));
        return;
      }
      row.SetGo();
      if (leaves) {
        row.OnPress([this, team = now.network_name] {
          AskKeyAtRisk([this, team] { OpenLeaving(team); });
        });
      } else {
        row.OnPress([this] {
          AskKeyAtRisk([this] { Act([](const Controller& c) { c.openDeletion(); }); });
        });
      }
    });
  }

  // Each sheet warns where this computer would lose the Team's key, so that is asked before
  // it opens.
  void AskKeyAtRisk(std::function<void()> open) {
    const auto then = [this, open = std::move(open), alive = alive()](bool atRisk) {
      if (alive.expired()) return;
      keyAtRisk_ = atRisk;
      open();
    };
    if (const auto& asks = this->context().host.window().keyAtRisk) {
      asks(then);
    } else {
      then(false);
    }
  }

  // Each opening of the sheet has a controller of its own.
  void OpenLeaving(const std::string& team) {
    EndLeaving();
    leavesTeam_ = team;
    leave_.Open(team, keyAtRisk_);
    StartLeaving();
  }

  void StartLeaving() {
    leaving_ = std::make_unique<ControllerHolder<Leaving, TeamLeaveSheet::Snapshot>>(
        this->context().host.loops(),
        [this](const std::shared_ptr<const TeamLeaveSheet::Snapshot>& now) {
          if (now) {
            leave_.Show(now.get());
            return;
          }
          // no controller to be had
          TeamLeaveSheet::Snapshot none;
          none.state_id = urnet::SidecarTeamStepFailed;
          none.error_id = urnet::SidecarTeamErrorFailed;
          leave_.Show(&none);
        });
    leaving_->SetShown(true);
    leaving_->Open([attached = this->context().host.attached()] {
      return attached.sidecar ? attached.sidecar->openTeamLeaveViewController(*attached.api)
                              : Leaving();
    });
  }

  void RetryLeaving() {
    if (leaving_ && leaving_->snapshot()) {
      leaving_->Act([](const Leaving& c) { c.retry(); });
      return;
    }
    // after the press, whose button this takes away
    this->context().host.loops().main([this, alive = alive()] {
      if (alive.expired()) return;
      leave_.Show(nullptr);
      StartLeaving();
    });
  }

  void EndLeaving() {
    leave_.Close();
    leaving_.reset();
  }

  // Sent once: the window keeps the sign-in it is sent by, and ends that one alone.
  void Leave(int64_t id) {
    const auto& begin = this->context().host.window().leaveTeam;
    if (!begin || !leaving_) return;
    leaving_->Act([id, left = begin(leavesTeam_)](const Leaving& c) { c.confirm(id, left); });
  }

  void ShowDeletion(const std::optional<urnet::SidecarTeamDeletion>& deletion) {
    deletion_.Show(deletion, keyAtRisk_);
    if (!deletion) deleting_ = 0;
    if (deletion && deletion->id == deleting_ &&
        deletion->state_id == urnet::SidecarTeamStepFailed && deletionFailed_)
      std::exchange(deletionFailed_, {})();
  }

  // Sent once: the window keeps the sign-in it is sent by, and ends that one alone.
  void Delete(int64_t id) {
    const auto& begin = this->context().host.window().deleteTeam;
    if (!begin || deleting_ == id) return;
    deleting_ = id;
    auto told = begin();
    deletionFailed_ = std::move(told.failed);
    Act([id, gone = std::move(told.gone)](const Controller& c) { c.confirmDeletion(id, gone); });
  }

  HeadRead read_;
  MessageCard short_;
  Gtk::Box waits_{Gtk::Orientation::VERTICAL, 12};
  std::string shownWaits_ = "?";
  KeyedGroup ask_;
  std::string askDevice_;  // where this device stands, "" until it was read
  std::string letInBy_;    // who lets it in, "" while that isn't known
  bool member_ = false;
  KeyedGroup join_;
  MessageCard standing_;
  Gtk::Label* plan_ = nullptr;
  std::optional<Plan> planRead_;  // what the plan's own controller says
  KeyedGroup aboutPlan_;
  KeyedGroup team_;
  std::map<std::string, Section> sections_;
  KeyedGroup more_;
  KeyedGroup last_;
  ActSheet charges_;
  ActSheet ownKeys_;
  TeamLeaveSheet leave_;
  std::unique_ptr<ControllerHolder<Leaving, TeamLeaveSheet::Snapshot>> leaving_;
  std::string leavesTeam_;  // the Team that is being left, by its name
  TeamDeleteSheet deletion_;
  bool keyAtRisk_ = false;
  int64_t deleting_ = 0;  // the deletion that was confirmed
  std::function<void()> deletionFailed_;
};

// ---- the person's networks (A3) --------------------------------------------------------

class TeamNetworksScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit TeamNetworksScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("team_network_switch", "Switch network")),
        wants_(context.route.argument) {
    const auto read = [this] { Act([](const Controller& c) { c.openNetworks(); }); };
    read_.OnRetry(read);
    column().AddBlock(read_);
    column().AddCard(refused_);
    column().AddCard(networks_);
    closedTitle_ = column().AddTitle(T_("team_networks_closed", "Closed to you for now"));
    column().AddCard(closed_);
    Open([](const urnet::Sidecar& sidecar,
            const urnet::Api& api) { return sidecar.openTeamViewController(api); },
         [](const Controller& c) { c.openNetworks(); });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const auto& change = snapshot ? snapshot->switching : std::nullopt;
    // the person stayed, and may choose again
    if (!change) went_ = false;
    if (change && !change->by_jwt.empty() && !went_) {
      went_ = true;
      if (const auto& go = context().host.window().switchNetwork) {
        go(
            change->by_jwt,
            [this, alive = alive()] {
              if (!alive.expired()) Act([](const Controller& c) { c.stayHere(); });
            },
            Arrival(change->network_id));
      }
    }
    ReadView view = UnavailableView({});
    if (snapshot) {
      view = snapshot->networks_read
                 ? ReadViewOf(*snapshot->networks_read, TeamReadWords(snapshot->networks_read))
                 : ReadView{};
    }
    read_.Show(view);
    const bool going = went_ || (change && change->error_id.empty());
    std::vector<Network> networks;
    if (view.body == ReadBody::Content) networks = ValuesOf(snapshot->networks);
    std::vector<std::string> keys;
    for (const Network& network : networks) keys.push_back(network.network_id);
    const std::string leaves = snapshot ? snapshot->network_name : "";
    networks_.Show(keys, [&](Row& row, size_t i) {
      const Network& network = networks[i];
      row.SetTitle(Outside(network.name));
      row.ShowWhole();
      // a network of the person's own has no roles to tell
      row.SetNote(JoinFacts(
          {network.tier_id == "team" ? TeamRole(network.role_id) : "", TeamTier(network.tier_id)}));
      row.SetBusy(going && change && change->network_id == network.network_id);
      row.SetChoice(network.current);
      row.OnPress([this, network, leaves] {
        if (!network.current) AskSwitch(network, leaves);
      });
      row.set_sensitive(!going);
    });
    ShowRefusal(change, going);
    ShowClosed(view.body == ReadBody::Content ? ValuesOf(snapshot->networks_closed)
                                              : std::vector<Closed>{},
               going, change ? change->network_id : std::string());
    if (change && change->state_id == urnet::SidecarTeamStepRepair) {
      OpenRepair();
    } else {
      repairs_ = false;
    }
    // asked once, as if its row was pressed
    for (const Network& network : networks) {
      if (network.network_id != wants_ || std::exchange(asked_, true)) continue;
      if (!network.current) AskSwitch(network, leaves);
    }
  }

 private:
  using Closed = urnet::SidecarTeamClosedNetworkRow;

  // Why a switch didn't go through, and what helps.
  void ShowRefusal(const std::optional<urnet::SidecarTeamSwitch>& change, bool going) {
    if (!change || change->error_id.empty()) {
      refused_.Show("");
      return;
    }
    if (change->error_id == urnet::SidecarTeamErrorSignInAgain) {
      refused_.Show(T_("api_error_sign_in_again", "Sign in again, then try once more."),
                    Action{T_("sign_in", "Sign in"),
                           [this] { context().host.SignInToAccount(); }});
      return;
    }
    refused_.Show(change->error_id == urnet::SidecarTeamErrorOwnProvider
                      ? T_("team_sso_open", "Sign in through your Team to open it")
                      : RefusalText(change->error_id, change->error_message),
                  change->can_repair ? std::optional<Action>(RepairAction(change->network_id, going))
                                     : std::nullopt);
  }

  // The person's Teams that they can't use now: what each waits for, and no way to it but an
  // Owner's repair of its sign-in.
  void ShowClosed(const std::vector<Closed>& closed, bool going, const std::string& changes) {
    closedTitle_->set_visible(!closed.empty());
    std::vector<std::string> keys;
    for (const Closed& team : closed) keys.push_back(team.network_id);
    closed_.Show(keys, [&](Row& row, size_t i) {
      const Closed& team = closed[i];
      row.SetTitle(Outside(team.name));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(JoinFacts({TeamRole(team.role_id), ClosedWords(team.reason_id)}));
      if (team.can_repair) row.SetAction(RepairAction(team.network_id, going));
      row.SetBusy(going && changes == team.network_id);
    });
  }

  static std::string ClosedWords(const std::string& reason) {
    if (reason == urnet::SidecarTeamClosedAwaitsAdmin)
      return T_("team_sso_waiting_text",
                "An admin has to let you in. Then sign in through your Team again.");
    if (reason == urnet::SidecarTeamClosedAwaitsSeat)
      return T_("team_seat_waiting_self",
                "Every seat in the team is taken. You get access once one is free or added.");
    if (reason == urnet::SidecarTeamClosedSignInDue)
      return T_("team_sso_access_ended", "Your access ended. Sign in through your Team again.");
    return {};
  }

  Action RepairAction(const std::string& networkId, bool going) {
    return {T_("team_repair_open", "Repair the sign-in"),
            [this, networkId] {
              Act([networkId](const Controller& c) { c.repairSignIn(networkId); });
            },
            false, !going};
  }

  // The answer to that act gave the repair, which the sdk holds until its page takes it.
  void OpenRepair() {
    if (std::exchange(repairs_, true)) return;
    const auto stay = [this, alive = alive()] {
      if (!alive.expired()) Act([](const Controller& c) { c.stayHere(); });
    };
    auto* over = dynamic_cast<Gtk::Window*>(get_root());
    const auto& api = context().host.attached().api;
    if (!over || !api) return stay();
    urnet::TeamRepairViewController repair = api->openTeamRepairViewController();
    if (!repair) return stay();
    repair_ = std::make_unique<TeamRepairWindow>(*over, context().host.loops(), std::move(repair),
                                                 stay);
    repair_->present();
  }

  // The page that led here is about that Team, so it opens there.
  std::function<std::vector<Route>()> Arrival(const std::string& networkId) const {
    if (wants_.empty() || networkId != wants_) return {};
    return [] { return std::vector<Route>{Route{kTeam}}; };
  }

  void AskSwitch(const Network& network, const std::string& leaves) {
    Confirm(*this,
            {Outside(network.name),
             Format(T_("team_switch_effect",
                       "This signs you out of {} on this device. You can switch back."),
                    InSentence(Outside(leaves))),
             T_("team_network_switch", "Switch network")},
            [this, alive = alive(), id = network.network_id] {
              if (!alive.expired()) Act([id](const Controller& c) { c.switchNetwork(id); });
            });
  }

  HeadRead read_;
  MessageCard refused_;
  KeyedGroup networks_;
  Gtk::Label* closedTitle_ = nullptr;
  KeyedGroup closed_;
  bool repairs_ = false;  // its window was opened for the act that is there now
  std::unique_ptr<TeamRepairWindow> repair_;
  bool went_ = false;  // to another network: this one's pages are on their way out
  std::string wants_;  // the network that the page was opened for, "" for none
  bool asked_ = false;
};

#ifdef UR_DEVELOPER_SHELL
TeamRow SampleRow(const char* id, int64_t count = -1, bool over = false, const char* reason = "") {
  TeamRow row;
  row.id = id;
  row.has_count = 0 <= count;
  row.count = std::max<int64_t>(0, count);
  row.count_over = over;
  row.reason_id = reason;
  row.enabled = row.reason_id.empty();
  return row;
}

Snapshot SampleOf(const char* account) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.account_id = account;
  snapshot.network_name = "northwind";
  return snapshot;
}

Snapshot SampleTeam(const char* role) {
  Snapshot snapshot = SampleOf(urnet::SidecarTeamAccountMember);
  const bool owner = std::string(role) == urnet::SidecarTeamRoleOwner;
  snapshot.role_id = role;
  snapshot.tier_id = "team";
  snapshot.show_services = true;
  snapshot.show_leave = true;
  snapshot.show_add = snapshot.show_delete = owner;
  snapshot.sections.emplace();
  const auto add = [&snapshot](const char* id, urnet::SidecarTeamRowList rows) {
    urnet::SidecarTeamSection section;
    section.id = id;
    section.rows = std::move(rows);
    snapshot.sections->push_back(section);
  };
  add(urnet::SidecarTeamSectionPeople, {SampleRow(urnet::SidecarTeamRowPeople, 23),
                                        SampleRow(urnet::SidecarTeamRowDevices, 100, true),
                                        SampleRow(urnet::SidecarTeamRowProjects, 12),
                                        SampleRow(urnet::SidecarTeamRowAgents, 4)});
  if (owner) {
    snapshot.seats_known = true;
    snapshot.seats_paid = 25;
    snapshot.seats_used = 23;
    urnet::SidecarTeamAttention waiting;
    waiting.id = urnet::SidecarTeamAttentionWaiting;
    waiting.count = 2;
    urnet::SidecarTeamAttention removals;
    removals.id = urnet::SidecarTeamAttentionRemovals;
    removals.count = 1;
    urnet::SidecarTeamAttention changes;
    changes.id = urnet::SidecarTeamAttentionChanges;
    changes.count = 1;
    snapshot.attention = {removals, changes, waiting};
    add(urnet::SidecarTeamSectionAccess, {SampleRow(urnet::SidecarTeamRowAuthKeys, 4),
                                          SampleRow(urnet::SidecarTeamRowOauthClients),
                                          SampleRow("a_row_without_a_page")});
    add(urnet::SidecarTeamSectionSettings,
        {SampleRow(urnet::SidecarTeamRowIdentityProvider),
         SampleRow(urnet::SidecarTeamRowCustomDomain, 1), SampleRow(urnet::SidecarTeamRowAuditLog),
         SampleRow(urnet::SidecarTeamRowBilling), SampleRow(urnet::SidecarTeamRowCharges),
         SampleRow(urnet::SidecarTeamRowOwnKeys)});
  } else {
    add(urnet::SidecarTeamSectionSettings, {SampleRow(urnet::SidecarTeamRowCharges),
                                            SampleRow(urnet::SidecarTeamRowOwnKeys)});
  }
  snapshot.charges = Charges{};
  snapshot.charges->allowed = true;
  snapshot.charges->reason_id = owner ? "" : urnet::SidecarTeamNotRole;
  snapshot.own_keys = OwnKeys{};
  snapshot.own_keys->allowed = true;
  snapshot.own_keys->reason_id = snapshot.charges->reason_id;
  return snapshot;
}

Snapshot SampleNetworks() {
  Snapshot snapshot = SampleOf(urnet::SidecarTeamAccountMember);
  snapshot.networks_read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.networks.emplace();
  const auto add = [&snapshot](const char* name, const char* role, const char* tier) {
    Network network;
    network.network_id = network.name = name;
    network.role_id = role;
    network.tier_id = tier;
    network.current = snapshot.networks->empty();
    snapshot.networks->push_back(network);
  };
  add("northwind", urnet::SidecarTeamRoleOwner, "team");
  add("sam", "", "pro");
  add("a-second-team-with-a-long-name-of-its-own", urnet::SidecarTeamRoleBillingAdmin, "team");
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamScreen>(sample)});
  };
  add("team", SampleTeam(urnet::SidecarTeamRoleOwner));
  add("team-member", SampleTeam(urnet::SidecarTeamRoleMember));
  areas.AddPreview("team-payment-due",
                   {Section::Account, {}, [](const ScreenContext& context) -> Screen* {
                      Plan due;
                      due.read = SampleRead<urnet::SidecarReadState>("content");
                      due.team = due.plan_on = due.payment_due = true;
                      due.seats = urnet::SidecarTeamPlanSeats{};
                      due.seats->waiting_count = 2;
                      auto* screen = Gtk::make_managed<TeamScreen>(context);
                      screen->ShowPlanSample(SampleTeam(urnet::SidecarTeamRoleOwner), due);
                      return screen;
                    }});
  Snapshot asks = SampleTeam(urnet::SidecarTeamRoleOwner);
  asks.charges->change = urnet::SidecarTeamChargesChange{};
  asks.charges->change->id = 1;
  asks.charges->change->state_id = urnet::SidecarTeamStepConfirm;
  add("team-charges", asks);
  Snapshot keys = SampleTeam(urnet::SidecarTeamRoleOwner);
  keys.own_keys->some = true;
  keys.own_keys->change = urnet::SidecarTeamOwnKeysChange{};
  keys.own_keys->change->id = 1;
  keys.own_keys->change->state_id = urnet::SidecarTeamStepConfirm;
  add("team-own-keys-off", keys);
  keys.own_keys->change.reset();
  keys.own_keys->reason_id = urnet::SidecarTeamNotHere;
  add("team-own-keys-elsewhere", keys);
  Snapshot off = SampleTeam(urnet::SidecarTeamRoleOwner);
  off.attention.reset();
  off.add_reason_id = urnet::SidecarTeamNotOffline;
  off.charges->allowed = false;
  off.charges->change = asks.charges->change;
  off.charges->change->state_id = urnet::SidecarTeamStepDone;
  add("team-offline", off);
  Snapshot deletes = SampleTeam(urnet::SidecarTeamRoleOwner);
  deletes.deletion = urnet::SidecarTeamDeletion{};
  deletes.deletion->id = 1;
  deletes.deletion->network_name = deletes.network_name;
  deletes.deletion->state_id = urnet::SidecarTeamStepConfirm;
  add("team-delete", deletes);
  deletes.deletion->state_id = urnet::SidecarTeamStepFailed;
  add("team-delete-failed", deletes);
  const auto leave = [&areas](const std::string& name, const char* role,
                              const TeamLeaveSheet::Snapshot& sample, bool keyAtRisk = false) {
    areas.AddPreview(name, {Section::Account, {}, [=](const ScreenContext& context) -> Screen* {
                              auto* screen = Gtk::make_managed<TeamScreen>(context);
                              screen->ShowLeaveSample(SampleTeam(role), sample, keyAtRisk);
                              return screen;
                            }});
  };
  TeamLeaveSheet::Snapshot leaves;
  leaves.id = 1;
  leaves.state_id = urnet::SidecarTeamStepConfirm;
  leaves.role_id = urnet::SidecarTeamRoleMember;
  leaves.can_confirm = true;
  leave("team-leave", urnet::SidecarTeamRoleMember, leaves);
  leave("team-leave-key", urnet::SidecarTeamRoleMember, leaves, true);
  TeamLeaveSheet::Snapshot admin = leaves;
  admin.role_id = urnet::SidecarTeamRoleAdmin;
  admin.signs_for_admins = true;
  admin.waiting_count = 2;
  leave("team-leave-admin", urnet::SidecarTeamRoleAdmin, admin);
  TeamLeaveSheet::Snapshot last = admin;
  last.role_id = urnet::SidecarTeamRoleOwner;
  last.waiting_count = 0;
  last.can_confirm = false;
  last.error_id = urnet::SidecarTeamErrorLastOwner;
  leave("team-leave-last-owner", urnet::SidecarTeamRoleOwner, last);
  leaves.state_id = urnet::SidecarTeamStepSending;
  leave("team-leave-sending", urnet::SidecarTeamRoleMember, leaves);
  leaves.state_id = urnet::SidecarTeamStepFailed;
  leaves.error_id = urnet::SidecarTeamErrorTooFewAdmins;
  leave("team-leave-refused", urnet::SidecarTeamRoleAdmin, leaves);
  leaves.error_id = urnet::SidecarTeamErrorSignInAgain;
  leave("team-leave-sign-in", urnet::SidecarTeamRoleMember, leaves);
  leaves.state_id = urnet::SidecarTeamStepUnknown;
  leaves.error_id = urnet::SidecarTeamErrorUnknown;
  leave("team-leave-lost", urnet::SidecarTeamRoleMember, leaves);
  Snapshot personal = SampleOf(urnet::SidecarTeamAccountPersonal);
  personal.show_join = true;
  personal.show_services = true;
  add("team-personal", personal);
  add("team-standing", SampleOf(urnet::SidecarTeamAccountStanding));
  areas.AddPreview("team-networks",
                   {Section::Account, {}, MakesSample<TeamNetworksScreen>(SampleNetworks())});
  Snapshot refused = SampleNetworks();
  refused.switching = urnet::SidecarTeamSwitch{};
  refused.switching->error_id = urnet::SidecarTeamErrorChanged;
  areas.AddPreview("team-networks-refused",
                   {Section::Account, {}, MakesSample<TeamNetworksScreen>(refused)});
  Snapshot closed = SampleNetworks();
  const auto shut = [](const char* id, const char* name, const char* role, const char* reason,
                       bool repair) {
    urnet::SidecarTeamClosedNetworkRow row;
    row.network_id = id;
    row.name = name;
    row.role_id = role;
    row.reason_id = reason;
    row.can_repair = repair;
    return row;
  };
  closed.networks_closed = {
      shut("n7", "contoso", urnet::SidecarTeamRoleOwner, urnet::SidecarTeamClosedSignInDue, true),
      shut("n8", "fabrikam", urnet::SidecarTeamRoleMember, urnet::SidecarTeamClosedAwaitsAdmin,
           false)};
  closed.switching = urnet::SidecarTeamSwitch{};
  closed.switching->network_id = "n7";
  closed.switching->state_id = urnet::SidecarTeamStepFailed;
  closed.switching->error_id = urnet::SidecarTeamErrorOwnProvider;
  areas.AddPreview("team-networks-closed",
                   {Section::Account, {}, MakesSample<TeamNetworksScreen>(closed)});
}
#endif

}  // namespace

void AddTeam(Areas& areas) {
  areas.AddScreen(kTeam, MakesScreen<TeamScreen>());
  areas.AddScreen(kTeamNetworks, MakesScreen<TeamNetworksScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
