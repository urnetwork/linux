// The ways into the Team (TM2), its auth keys (TM4) and its OAuth clients for programs.
// What is made of them is a secret given once: copied, or read by a camera, and gone with
// the page.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <cstdlib>
#include <map>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamAddViewController;
using Snapshot = urnet::SidecarTeamAddSnapshot;
using Way = urnet::SidecarTeamWay;
using Form = urnet::SidecarTeamAddForm;
using End = urnet::SidecarTeamKeyEnd;

constexpr int64_t kDaySeconds = 24 * 60 * 60;

std::string WayTitle(const std::string& id) {
  if (id == urnet::SidecarTeamWayInvite) return T_("team_invite_email", "Invite a person");
  if (id == urnet::SidecarTeamWayQrCode) return T_("team_qr_code", "QR code");
  if (id == urnet::SidecarTeamWayAuthKey) return T_("team_auth_keys", "Auth keys");
  if (id == urnet::SidecarTeamWayMdmProfile) return T_("team_mdm_profile", "MDM profile");
  if (id == urnet::SidecarTeamWayOauthClient) return T_("team_oauth_clients", "OAuth clients");
  if (id == urnet::SidecarTeamWayIdentityProvider)
    return T_("team_identity_provider", "Identity provider");
  return T_("waiting_for_approval", "Waiting for approval");
}

std::string ScopeTitle(const std::string& id) {
  if (id == urnet::SidecarTeamScopeDevices) return T_("devices", "Devices");
  if (id == urnet::SidecarTeamScopeAuthKeys) return T_("team_auth_keys", "Auth keys");
  if (id == urnet::SidecarTeamScopePolicy) return T_("team_scope_policy", "Access rules");
  if (id == urnet::SidecarTeamScopeLogs) return T_("team_audit_log", "Audit log");
  return T_("team_scope_all", "Everything");
}

std::vector<Option> DayOptions(const std::vector<int64_t>& days, int64_t most) {
  std::vector<Option> options;
  for (const int64_t each : days) {
    if (each <= most) options.push_back({std::to_string(each), DaysText(each)});
  }
  return options;
}

// The fields of a way's form.
class FormFields : public Gtk::Box {
 public:
  using Send = std::function<void(std::function<void(const Controller&, int64_t id)>)>;

  FormFields(const Form& form, Send send)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 12), send_(std::move(send)) {
    if (form.way_id == urnet::SidecarTeamWayInvite) {
      MakeInvite(form);
    } else if (form.way_id == urnet::SidecarTeamWayOauthClient) {
      append(scopes_);
    } else {
      MakeKey(form);
    }
    append(why_);
    append(refused_);
    Show(form);
  }

  void Show(const Form& form) {
    if (email_) email_->SetWrong(!form.email_error_id.empty());
    if (uses_) uses_->SetWrong(!form.uses_error_id.empty());
    if (days_) {
      days_->Set(std::to_string(form.way_id == urnet::SidecarTeamWayInvite
                                    ? form.expire_days
                                    : form.expire_seconds / kDaySeconds));
    }
    const auto& roles = ValuesOf(form.roles);
    roles_.Show(roles, [&](Row& row, size_t i) {
      row.SetTitle(TeamRole(roles[i]));
      row.SetChoice(roles[i] == form.role_id);
      row.OnPress([this, role = roles[i]] {
        send_([role](const Controller& c, int64_t id) { c.setRole(id, role); });
      });
    });
    ephemeral_.Show(
        uses_ || form.way_id == urnet::SidecarTeamWayQrCode ? std::vector<std::string>{"ephemeral"}
                                                            : std::vector<std::string>{},
        [&](Row& row, size_t) {
          row.SetTitle(T_("team_key_ephemeral", "Temporary devices"));
          row.SetNote(T_("team_key_ephemeral_note", "They leave the team when they go offline."));
          row.SetSwitch(form.ephemeral, [this](bool on) {
            send_([on](const Controller& c, int64_t id) { c.setEphemeral(id, on); });
          });
        });
    const auto& scopes = ValuesOf(form.scopes);
    const auto& chosen = ValuesOf(form.chosen_scopes);
    scopes_.Show(scopes, [&](Row& row, size_t i) {
      row.SetTitle(ScopeTitle(scopes[i]));
      row.SetSwitch(
          std::find(chosen.begin(), chosen.end(), scopes[i]) != chosen.end(),
          [this, scope = scopes[i]](bool on) {
            send_([scope, on](const Controller& c, int64_t id) { c.setScope(id, scope, on); });
          });
    });
    if (full_) full_->set_visible(form.seats_full);
    why_.Show(TeamReason(form.send_reason_id));
    refused_.Show(RefusalText(form.error_id, form.error_message));
    set_sensitive(form.state_id != urnet::SidecarTeamStepSending);
  }

 private:
  void MakeInvite(const Form& form) {
    email_ = Gtk::make_managed<LineField>(T_("site_app_email", "Email"), LineField::Kind::Email);
    email_->Fill(form.email);
    email_->onEdit = [this](const std::string& text) {
      send_([text](const Controller& c, int64_t id) { c.setEmail(id, text); });
    };
    // an address is judged once the person has left the field
    email_->onLeave = [this] { send_([](const Controller& c, int64_t id) { c.leaveEmail(id); }); };
    append(*email_);
    append(roles_);
    MakeDays({1, 7, 30}, form.max_expire_days,
             [](const Controller& c, int64_t id, int64_t days) { c.setExpireDays(id, days); });
    append(*MakeNote(T_("team_invite_send",
                        "You send the invitation yourself. Their first device waits for "
                        "approval.")));
    full_ = MakeNote(
        T_("team_seats_full",
           "Every seat is taken. Whoever accepts the invitation waits until one is free or "
           "added."));
    append(*full_);
  }

  void MakeKey(const Form& form) {
    // a code is for the one device that reads it
    if (form.way_id != urnet::SidecarTeamWayQrCode) {
      uses_ = Gtk::make_managed<LineField>(T_("settings_approval_uses", "Number of uses"),
                                           LineField::Kind::Number);
      uses_->Fill(std::to_string(form.uses));
      uses_->onEdit = [this](const std::string& text) {
        const int64_t uses = std::strtoll(text.c_str(), nullptr, 10);
        send_([uses](const Controller& c, int64_t id) { c.setUses(id, uses); });
      };
      append(*uses_);
    }
    MakeDays({1, 30, 90}, 90, [](const Controller& c, int64_t id, int64_t days) {
      c.setExpireSeconds(id, days * kDaySeconds);
    });
    append(ephemeral_);
    append(*MakeNote(
        T_("team_key_still_waits", "A device added with this key still waits for approval.")));
  }

  void MakeDays(const std::vector<int64_t>& days, int64_t most,
                std::function<void(const Controller&, int64_t, int64_t)> set) {
    days_ = Gtk::make_managed<Choice>(
        T_("expires", "Expires"), DayOptions(days, most),
        [this, set = std::move(set)](const std::string& chosen) {
          send_([set, days = std::stoll(chosen)](const Controller& c, int64_t id) {
            set(c, id, days);
          });
        });
    append(*days_);
  }

  const Send send_;
  LineField* email_ = nullptr;
  LineField* uses_ = nullptr;
  Choice* days_ = nullptr;
  Gtk::Label* full_ = nullptr;
  KeyedGroup roles_;
  KeyedGroup ephemeral_;
  KeyedGroup scopes_;
  Why why_;
  Why refused_;
};

// The three pages of the one controller, with the form or the question over them.
class AccessScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  AccessScreen(const ScreenContext& context, const Glib::ustring& title)
      : ControllerScreen(context, title), form_(*this), end_(*this) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    column().AddCard(rows_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamAddViewController(api);
    });
  }

 protected:
  using Read = std::optional<urnet::SidecarReadState>;

  // Its own read of the snapshot, and its rows where that has content.
  virtual const Read& ReadOf(const Snapshot& snapshot) const = 0;
  virtual void DrawRows(const Snapshot& snapshot) = 0;
  // The way that its primary makes one of, "" for none.
  virtual std::string NewWay() const { return {}; }

  KeyedGroup& rows() { return rows_; }

  void Draw(const Snapshot* snapshot) override {
    ReadView view = UnavailableView({});
    if (snapshot) {
      const Read& read = ReadOf(*snapshot);
      if (read)
        view = ReadViewOf(*read,
                          TeamReadWords(read, T_("compute_breakdown_empty", "Nothing to show.")));
    }
    read_.Show(view);
    if (snapshot && view.body == ReadBody::Content) {
      DrawRows(*snapshot);
    } else {
      rows_.Show({}, {});
    }
    ShowNew(snapshot);
    ShowForm(snapshot ? snapshot->form : std::nullopt);
    ShowEnd(snapshot ? snapshot->end : std::nullopt);
  }

  void OpenForm(const std::string& way) {
    Act([way](const Controller& c) { c.openForm(way); });
  }
  // Revoke at the end of a key's or a client's row, for whoever may.
  void OfferEnd(Row& row, const std::string& reason, const std::string& way,
                const std::string& target) {
    if (!reason.empty()) {
      row.SetValue({});
      return;
    }
    row.SetAction({T_("agent_prefs_revoke", "Revoke"),
                   [this, way, target] {
                     Act([way, target](const Controller& c) { c.openEnd(way, target); });
                   },
                   true});
  }

 private:
  // For a role that has the way, with why it can't be used now.
  void ShowNew(const Snapshot* snapshot) {
    const std::string way = NewWay();
    std::vector<FootButton> buttons;
    std::string why;
    if (snapshot && !way.empty()) {
      for (const Way& each : ValuesOf(snapshot->ways)) {
        if (each.id != way) continue;
        why = TeamReason(each.reason_id);
        buttons.push_back({ButtonKind::Primary,
                           {T_("create", "Create"), [this, way] { OpenForm(way); }, false,
                            each.reason_id.empty()}});
      }
    }
    ShowFoot(buttons, why);
  }

  void ShowForm(const std::optional<Form>& form) {
    if (!form) {
      form_.Show(std::nullopt);
      return;
    }
    const bool made = form->state_id == urnet::SidecarTeamStepDone;
    const bool unknown = form->state_id == urnet::SidecarTeamStepFailed &&
                         form->error_id == urnet::SidecarTeamErrorUnknown;
    ActSheet::Face face;
    const int64_t id = face.id = form->id;
    face.phase = made ? "made" : unknown ? "unknown" : "form";
    face.title = WayTitle(form->way_id);
    if (!made && !unknown) {
      face.act = Action{T_("create", "Create"),
                        [this, id] { Act([id](const Controller& c) { c.send(id); }); }, false,
                        form->can_send};
      face.busy = form->state_id == urnet::SidecarTeamStepSending;
    }
    face.left = [this, id] { Act([id](const Controller& c) { c.closeForm(id); }); };
    if (!form_.Show(face)) {
      if (!made && !unknown) fields_->Show(*form);
      return;
    }
    fields_ = nullptr;
    if (made) {
      FillMade(*form);
    } else if (unknown) {
      form_.column().append(*MakeParagraph(RefusalText(form->error_id, form->error_message)));
    } else {
      fields_ = Gtk::make_managed<FormFields>(
          *form, [this, id](std::function<void(const Controller&, int64_t)> act) {
            Act([act = std::move(act), id](const Controller& c) { act(c, id); });
          });
      form_.column().append(*fields_);
    }
  }

  // What was made, given once: a code to read, or a thing to copy. The text itself is
  // never drawn.
  void FillMade(const Form& form) {
    Gtk::Box& words = form_.column();
    const std::string name = WayTitle(form.way_id);
    if (form.way_id == urnet::SidecarTeamWayQrCode)
      words.append(*Gtk::make_managed<CodePicture>(form.secret, name));
    words.append(*MakeParagraph(T_("team_secret_once", "Copy it now. It’s shown only once.")));
    auto* card = Gtk::make_managed<Group>();
    if (!form.client_id.empty()) {
      auto* client = Gtk::make_managed<Row>();
      ShowCopyRow(*client, T_("client_id", "Client ID"), form.client_id, form.client_id, false);
      card->Add(*client);
    }
    auto* secret = Gtk::make_managed<Row>();
    ShowCopyRow(*secret,
                form.way_id == urnet::SidecarTeamWayOauthClient
                    ? T_("team_auth_client_secret", "Client secret")
                    : name,
                form.secret, {}, true);
    card->Add(*secret);
    words.append(*card);
  }

  // Asked once before a key or a client ends, and then what became of it.
  void ShowEnd(const std::optional<End>& end) {
    if (!end) {
      end_.Show(std::nullopt);
      return;
    }
    const bool told = end->state_id == urnet::SidecarTeamStepDone ||
                      end->state_id == urnet::SidecarTeamStepFailed;
    ActSheet::Face face;
    const int64_t id = face.id = end->id;
    face.phase = told ? end->state_id : "confirm";
    face.title = T_("agent_prefs_revoke", "Revoke");
    if (!told) {
      face.act = Action{T_("agent_prefs_revoke", "Revoke"),
                        [this, id] { Act([id](const Controller& c) { c.confirmEnd(id); }); }, true};
      face.busy = end->state_id == urnet::SidecarTeamStepSending;
    }
    face.left = [this, id] { Act([id](const Controller& c) { c.cancelEnd(id); }); };
    if (!end_.Show(face)) return;
    Gtk::Box& words = end_.column();
    if (!told) {
      words.append(*MakeParagraph(end->way_id == urnet::SidecarTeamWayAuthKey
                                      ? T_("team_auth_key_end_effect",
                                           "It adds no more devices. Devices already added stay.")
                                      : T_("team_oauth_client_end_effect",
                                           "Programs that use it stop working with this team.")));
      return;
    }
    const std::string refused = RefusalText(end->error_id, end->error_message);
    words.append(*MakeParagraph(refused.empty() ? T_("other_device_revoked", "Revoked") : refused));
    if (end->key_still_admits)
      words.append(*MakeParagraph(
          T_("team_remove_key_admits",
             "A copy of an auth key can still add a device until the key expires.")));
  }

  HeadRead read_;
  KeyedGroup rows_;
  ActSheet form_;
  ActSheet end_;
  FormFields* fields_ = nullptr;  // in form_, while it asks
};

// A row for each way that the person's role has.
class TeamAddScreen : public AccessScreen {
 public:
  explicit TeamAddScreen(const ScreenContext& context)
      : AccessScreen(context, T_("team_add", "Add to the team")) {
    column().AddCard(invites_);
  }

 protected:
  const Read& ReadOf(const Snapshot& snapshot) const override { return snapshot.read; }
  void Draw(const Snapshot* snapshot) override {
    AccessScreen::Draw(snapshot);
    // whoever may invite sees whom the Team waits for
    const std::vector<Way> ways = snapshot ? ValuesOf(snapshot->ways) : std::vector<Way>{};
    const bool invites = std::any_of(ways.begin(), ways.end(), [](const Way& way) {
      return way.id == urnet::SidecarTeamWayInvite;
    });
    invites_.Show(invites ? std::vector<std::string>{"invites"} : std::vector<std::string>{},
                  [this](Row& row, size_t) {
                    row.SetTitle(T_("team_invites_open", "Open invitations"));
                    row.SetGo();
                    row.OnPress([this] { context().open(Route{kTeamInvites}); });
                  });
  }
  void DrawRows(const Snapshot& snapshot) override {
    const auto& ways = ValuesOf(snapshot.ways);
    std::vector<std::string> keys;
    for (const Way& way : ways) keys.push_back(way.id + (way.reason_id.empty() ? "" : " off"));
    rows().Show(keys, [&](Row& row, size_t i) {
      const Way& way = ways[i];
      row.SetTitle(WayTitle(way.id));
      if (!way.reason_id.empty()) {
        row.SetOff(TeamReason(way.reason_id));
        return;
      }
      const bool waits = way.id == urnet::SidecarTeamWayWaiting && 0 < snapshot.waiting_count &&
                         snapshot.has_waiting_count;
      row.SetGo(waits ? CountText(snapshot.waiting_count) : std::string());
      row.OnPress([this, id = way.id] {
        if (id == urnet::SidecarTeamWayIdentityProvider) {
          context().open(Route{kTeamSignIn});
        } else if (id == urnet::SidecarTeamWayWaiting) {
          context().open(Route{kTeamWaiting});
        } else {
          OpenForm(id);
        }
      });
    });
  }

 private:
  KeyedGroup invites_;
};

class TeamAuthKeysScreen : public AccessScreen {
 public:
  explicit TeamAuthKeysScreen(const ScreenContext& context)
      : AccessScreen(context, T_("team_auth_keys", "Auth keys")) {}

 protected:
  const Read& ReadOf(const Snapshot& snapshot) const override { return snapshot.auth_keys_read; }
  std::string NewWay() const override { return urnet::SidecarTeamWayAuthKey; }
  void DrawRows(const Snapshot& snapshot) override {
    const auto& all = ValuesOf(snapshot.auth_keys);
    std::vector<std::string> keys;
    for (const auto& key : all) keys.push_back(key.id);
    rows().Show(keys, [&](Row& row, size_t i) {
      const auto& key = all[i];
      row.SetTitle(Outside(key.id));
      row.SetNoteLines(-1);
      row.SetNote(JoinFacts({key.mine ? T_("team_people_you", "You") : "",
                             Format(T_("team_key_used", "Used {0} of {1}"), CountText(key.uses),
                                    CountText(key.max_uses)),
                             0 < key.expire_millis ? std::string(T_("expires", "Expires")) + " " +
                                                         DayText(key.expire_millis)
                                                   : std::string(),
                             key.ephemeral ? T_("team_key_ephemeral", "Temporary devices") : ""}));
      OfferEnd(row, key.revoke_reason_id, urnet::SidecarTeamWayAuthKey, key.id);
    });
  }
};

class TeamOauthClientsScreen : public AccessScreen {
 public:
  explicit TeamOauthClientsScreen(const ScreenContext& context)
      : AccessScreen(context, T_("team_oauth_clients", "OAuth clients")) {}

 protected:
  const Read& ReadOf(const Snapshot& snapshot) const override {
    return snapshot.oauth_clients_read;
  }
  std::string NewWay() const override { return urnet::SidecarTeamWayOauthClient; }
  void DrawRows(const Snapshot& snapshot) override {
    const auto& all = ValuesOf(snapshot.oauth_clients);
    std::vector<std::string> keys;
    for (const auto& client : all) keys.push_back(client.id);
    rows().Show(keys, [&](Row& row, size_t i) {
      const auto& client = all[i];
      row.SetTitle(Outside(client.client_id));
      row.SetNoteLines(-1);
      std::string scopes;
      for (const std::string& scope : ValuesOf(client.scopes))
        scopes += (scopes.empty() ? "" : ", ") + Outside(scope);
      row.SetNote(scopes);
      OfferEnd(row, client.revoke_reason_id, urnet::SidecarTeamWayOauthClient, client.id);
    });
  }
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.auth_keys_read = snapshot.oauth_clients_read = snapshot.read;
  snapshot.has_waiting_count = true;
  snapshot.waiting_count = 2;
  snapshot.ways.emplace();
  for (const char* id :
       {urnet::SidecarTeamWayInvite, urnet::SidecarTeamWayQrCode, urnet::SidecarTeamWayAuthKey,
        urnet::SidecarTeamWayMdmProfile, urnet::SidecarTeamWayOauthClient,
        urnet::SidecarTeamWayIdentityProvider, urnet::SidecarTeamWayWaiting}) {
    Way way;
    way.id = id;
    snapshot.ways->push_back(way);
  }
  urnet::SidecarTeamAuthKeyRow key;
  key.id = "tskey-7f3a91c2";
  key.mine = true;
  key.uses = 3;
  key.max_uses = 10;
  key.expire_millis = 1'768'000'000'000;
  urnet::SidecarTeamAuthKeyRow other = key;
  other.id = "tskey-0b44e8d1";
  other.mine = false;
  other.ephemeral = true;
  other.uses = 0;
  other.max_uses = 1;
  other.revoke_reason_id = urnet::SidecarTeamNotRole;
  snapshot.auth_keys = {key, other};
  urnet::SidecarTeamOauthClientRow client;
  client.id = "1";
  client.client_id = "urn-client-2f6c1b7e";
  client.scopes = urnet::StringList{urnet::SidecarTeamScopeDevices, urnet::SidecarTeamScopeLogs};
  snapshot.oauth_clients = {client};
  return snapshot;
}

Snapshot SampleForm(const char* way, const char* step = urnet::SidecarTeamStepConfirm) {
  Snapshot snapshot = Sample();
  snapshot.form = Form{};
  Form& form = *snapshot.form;
  form.id = 1;
  form.way_id = way;
  form.state_id = step;
  form.roles = urnet::StringList{urnet::SidecarTeamRoleMember, urnet::SidecarTeamRoleAdmin,
                                 urnet::SidecarTeamRoleItAdmin, urnet::SidecarTeamRoleAuditor};
  if (std::string(way) != urnet::SidecarTeamWayInvite) form.roles.reset();
  form.role_id = urnet::SidecarTeamRoleMember;
  form.expire_days = 7;
  form.max_expire_days = 30;
  form.uses = 1;
  form.expire_seconds = 30 * kDaySeconds;
  if (std::string(way) == urnet::SidecarTeamWayOauthClient) {
    form.scopes = urnet::StringList{urnet::SidecarTeamScopeDevices, urnet::SidecarTeamScopeAuthKeys,
                                    urnet::SidecarTeamScopePolicy, urnet::SidecarTeamScopeLogs,
                                    urnet::SidecarTeamScopeAll};
    form.chosen_scopes = urnet::StringList{urnet::SidecarTeamScopeLogs};
  }
  form.can_send = true;
  if (std::string(step) == urnet::SidecarTeamStepDone) {
    form.secret = "https://example.com/c#this-is-a-sample-and-opens-nothing";
    if (std::string(way) == urnet::SidecarTeamWayOauthClient)
      form.client_id = "urn-client-2f6c1b7e";
  }
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamAddScreen>(sample)});
  };
  add("team-add", Sample());
  add("team-invite", SampleForm(urnet::SidecarTeamWayInvite));
  Snapshot wrong = SampleForm(urnet::SidecarTeamWayInvite);
  wrong.form->email = "dana@";
  wrong.form->email_error_id = "invalid";
  wrong.form->can_send = false;
  wrong.form->seats_full = true;
  add("team-invite-wrong", wrong);
  add("team-invite-made", SampleForm(urnet::SidecarTeamWayInvite, urnet::SidecarTeamStepDone));
  add("team-key", SampleForm(urnet::SidecarTeamWayAuthKey));
  add("team-code", SampleForm(urnet::SidecarTeamWayQrCode, urnet::SidecarTeamStepDone));
  add("team-client", SampleForm(urnet::SidecarTeamWayOauthClient));
  add("team-client-made", SampleForm(urnet::SidecarTeamWayOauthClient, urnet::SidecarTeamStepDone));
  areas.AddPreview("team-keys", {Section::Account, {}, MakesSample<TeamAuthKeysScreen>(Sample())});
  Snapshot end = Sample();
  end.end = End{};
  end.end->id = 1;
  end.end->way_id = urnet::SidecarTeamWayAuthKey;
  end.end->state_id = urnet::SidecarTeamStepConfirm;
  areas.AddPreview("team-key-end", {Section::Account, {}, MakesSample<TeamAuthKeysScreen>(end)});
  areas.AddPreview("team-clients",
                   {Section::Account, {}, MakesSample<TeamOauthClientsScreen>(Sample())});
}
#endif

}  // namespace

void AddTeamAccess(Areas& areas) {
  areas.AddScreen(kTeamAdd, MakesScreen<TeamAddScreen>());
  areas.AddScreen(kTeamAuthKeys, MakesScreen<TeamAuthKeysScreen>());
  areas.AddScreen(kTeamOauthClients, MakesScreen<TeamOauthClientsScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
