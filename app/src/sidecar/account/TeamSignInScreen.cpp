// The Team's identity provider and its directory sync (TM8). The sync's token is given
// once: copied from the sheet, and gone with it.
// SPDX-License-Identifier: MPL-2.0
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamProvider.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarTeamSignInViewController;
using Snapshot = urnet::SidecarTeamSignInSnapshot;
using Form = urnet::SidecarTeamProviderForm;
using Sync = urnet::SidecarTeamSyncChange;

std::vector<Option> AuthOptions(const Form& form) {
  std::vector<Option> options;
  for (const std::string& id : ValuesOf(form.auths)) {
    options.push_back({id, id == urnet::SidecarTeamAuthPrivateKeyJwt
                               ? T_("team_auth_private_key", "Private key")
                               : T_("team_auth_client_secret", "Client secret")});
  }
  return options;
}

// The provider's fields. Its secret is kept nowhere but in the entry.
class ProviderFields : public Gtk::Box {
 public:
  using Send = std::function<void(std::function<void(const Controller&, int64_t id)>)>;

  ProviderFields(const Form& form, Send send, KeyBlock::Acts keys)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 12),
        send_(std::move(send)),
        keys_(std::move(keys)),
        issuer_(T_("team_provider_issuer", "Issuer URL"), LineField::Kind::Address),
        client_(T_("client_id", "Client ID"), LineField::Kind::Address),
        secret_(T_("team_auth_client_secret", "Client secret"), LineField::Kind::Secret) {
    issuer_.Fill(form.issuer);
    client_.Fill(form.client_id);
    issuer_.onEdit = [this](const std::string& text) {
      send_([text](const Controller& c, int64_t id) { c.setIssuer(id, text); });
    };
    // an address is judged once the person has left the field
    issuer_.onLeave = [this] { send_([](const Controller& c, int64_t id) { c.leaveIssuer(id); }); };
    client_.onEdit = [this](const std::string& text) {
      send_([text](const Controller& c, int64_t id) { c.setClientId(id, text); });
    };
    secret_.onEdit = [this](const std::string& text) {
      send_([text](const Controller& c, int64_t id) { c.setClientSecret(id, text); });
    };
    auth_ = Gtk::make_managed<Choice>(
        T_("team_provider_connect", "Connect a provider"), AuthOptions(form),
        [this](const std::string& chosen) {
          send_([chosen](const Controller& c, int64_t id) { c.setAuth(id, chosen); });
        });
    append(issuer_);
    append(client_);
    append(*auth_);
    append(keys_);
    append(secret_);
    append(why_);
    append(refused_);
    Show(form);
  }

  void ShowKeys(const std::optional<KeyBlock::Keys>& keys,
                const std::optional<urnet::SidecarTeamSignInChange>& change) {
    keys_.Show(keys, change);
  }

  void Show(const Form& form) {
    issuer_.SetWrong(!form.issuer_error_id.empty());
    auth_->Set(form.auth_id);
    secret_.set_visible(form.needs_secret);
    // the controller let go of a refused one, so it is typed again
    if (form.state_id == urnet::SidecarTeamStepFailed && !form.has_secret && !failed_)
      secret_.Clear();
    failed_ = form.state_id == urnet::SidecarTeamStepFailed;
    why_.Show(TeamReason(form.send_reason_id));
    refused_.Show(RefusalText(form.error_id, form.error_message));
    set_sensitive(form.state_id != urnet::SidecarTeamStepSending);
  }

 private:
  const Send send_;
  KeyBlock keys_;
  LineField issuer_;
  LineField client_;
  Choice* auth_ = nullptr;
  LineField secret_;
  Why why_;
  Why refused_;
  bool failed_ = false;
};

class TeamSignInScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit TeamSignInScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("team_identity_provider", "Identity provider")),
        form_(*this),
        sync_(*this),
        change_(*this, {[this](int64_t id, const std::string& secret) {
                          Act([id, secret](const Controller& c) { c.setNewSecret(id, secret); });
                        },
                        [this](int64_t id) {
                          Act([id](const Controller& c) { c.confirmChange(id); });
                        },
                        [this](int64_t id) {
                          Act([id](const Controller& c) { c.closeChange(id); });
                        }}),
        keys_(KeyActs()) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    column().AddCard(providers_);
    column().AddBlock(keys_);
    column().AddCard(require_);
    waits_ = column().AddNote(
        T_("team_provider_note",
           "People sign in with your provider. A new device still waits for approval."));
    days_ = column().AddNote({});
    lateTitle_ = column().AddTitle(T_("team_late_title", "Access ended"));
    lateText_ = column().AddNote(T_("team_late_text",
                                    "They signed in through a provider the Team removed. Choose whom "
                                    "to let back in."));
    column().AddCard(late_);
    column().AddCard(lateActs_);
    lateWhy_ = column().AddNote({});
    lateMore_ = column().AddNote(T_("team_late_more",
                                    "There are more people than shown here. They’re listed once "
                                    "these are back in."));
    syncTitle_ = column().AddTitle(T_("team_sync", "Directory sync"));
    column().AddCard(directory_);
    column().AddCard(groups_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamSignInViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadView view = ReadViewFor(
        snapshot, snapshot ? TeamReadWords(snapshot->read) : TeamReadWords(std::string()));
    read_.Show(view);
    const bool shown = snapshot && view.body == ReadBody::Content;
    ShowProviders(shown ? snapshot : nullptr);
    waits_->set_visible(shown);
    ShowLate(shown ? snapshot : nullptr);
    ShowDirectory(shown ? snapshot : nullptr);
    std::vector<FootButton> foot;
    if (snapshot && ValuesOf(snapshot->providers).empty() &&
        snapshot->change_reason_id != urnet::SidecarTeamNotRole)
      foot.push_back({ButtonKind::Primary,
                      {T_("team_provider_connect", "Connect a provider"),
                       [this] { Act([](const Controller& c) { c.openConnect(); }); }, false,
                       snapshot->change_reason_id.empty()}});
    ShowFoot(foot, foot.empty() ? std::string() : TeamReason(snapshot->change_reason_id));
    const std::optional<urnet::SidecarTeamSignInChange> change =
        snapshot ? snapshot->change : std::nullopt;
    // each time in one place: over the page only while the form isn't open
    keys_.Show(shown && !snapshot->form && snapshot->keys && snapshot->keys->shown
                   ? snapshot->keys
                   : std::nullopt,
               change);
    ShowGroups(shown ? snapshot : nullptr);
    ShowForm(snapshot ? snapshot->form : std::nullopt);
    if (fields_ && snapshot && snapshot->form)
      fields_->ShowKeys(snapshot->form->needs_key ? snapshot->keys : std::nullopt, change);
    ShowSync(snapshot ? snapshot->sync : std::nullopt);
    change_.Show(change);
  }

 private:
  void ShowProviders(const Snapshot* snapshot) {
    const auto providers =
        snapshot ? ValuesOf(snapshot->providers) : std::vector<urnet::SidecarTeamProviderRow>{};
    const bool changes = snapshot && snapshot->change_reason_id.empty();
    if (snapshot && providers.empty()) {
      providers_.Show({"none"}, [](Row& row, size_t) {
        row.SetTitle(T_("team_provider_none", "No provider connected"));
      });
    } else {
      account::ShowProviders(
          providers_, providers, snapshot && snapshot->required_known && snapshot->required,
          {changes, changes},
          {[this](const std::string& id) {
             Act([id](const Controller& c) { c.openRenew(id); });
           },
           [this](const std::string& id) {
             Act([id](const Controller& c) { c.openRemove(id); });
           }});
    }
    // nothing to require without one, and it is never told as off where it isn't known
    const bool switches = changes && !providers.empty() && snapshot->required_known;
    require_.Show(switches ? std::vector<std::string>{"require"} : std::vector<std::string>{},
                  [&](Row& row, size_t) {
                    row.SetTitle(T_("team_provider_require", "Require this sign-in"));
                    // the switch turns once the person said yes to the question
                    row.SetSwitch(snapshot->required, [this](bool on) {
                      Act([on](const Controller& c) { c.openRequire(on); });
                    });
                  });
    const bool tells = snapshot && snapshot->tells_days && snapshot->access_days > 0;
    if (tells)
      days_->set_text(Format(
          TN_("team_provider_days",
              "Someone you turn off at your provider can keep access for up to {} day. Remove "
              "them here too to end it now.",
              "Someone you turn off at your provider can keep access for up to {} days. Remove "
              "them here too to end it now.",
              snapshot->access_days),
          CountText(snapshot->access_days)));
    days_->set_visible(tells);
  }

  // The people outside since their provider was removed: the person chooses who comes back.
  // It is never said that everybody is, since the list can go on where this one ends.
  void ShowLate(const Snapshot* snapshot) {
    const std::vector<LatePerson> people =
        snapshot ? ValuesOf(snapshot->late) : std::vector<LatePerson>{};
    const bool cannot = snapshot && !snapshot->late_reason_id.empty();
    std::vector<std::string> keys;
    int64_t open = 0;
    bool chosen = false;
    for (const LatePerson& person : people) {
      const bool fixed = cannot || !person.reason_id.empty();
      keys.push_back((fixed ? "fixed " : "") + person.member_id);
      if (fixed) continue;
      ++open;
      chosen = chosen || person.chosen;
    }
    lateTitle_->set_visible(!people.empty());
    lateText_->set_visible(!people.empty());
    late_.Show(keys, [&](Row& row, size_t i) {
      const LatePerson& person = people[i];
      row.SetTitle(PersonName(person.email));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(JoinFacts({LateLine(person), cannot ? "" : TeamReason(person.reason_id)}));
      if (cannot || !person.reason_id.empty()) return;
      row.SetSwitch(person.chosen, [this, id = person.member_id](bool on) {
        Act([id, on](const Controller& c) { c.chooseLate(id, on); });
      });
    });
    std::vector<std::string> acts;
    if (chosen) acts.push_back("chosen");
    if (open > 0) acts.push_back("all");
    lateActs_.Show(acts, [&](Row& row, size_t i) {
      const bool all = acts[i] == "all";
      row.SetTitle(all ? Format(TN_("team_late_let_in_all", "Let {} person back in",
                                    "Let {} people back in", open),
                                CountText(open))
                       : std::string(T_("team_late_let_in", "Let back in")));
      row.SetGo();
      row.OnPress([this, all] {
        Act([all](const Controller& c) {
          if (all) {
            c.openReadmitAll();
          } else {
            c.openReadmitChosen();
          }
        });
      });
    });
    const std::string why =
        cannot && !people.empty() ? TeamReason(snapshot->late_reason_id) : std::string();
    lateWhy_->set_text(why);
    lateWhy_->set_visible(!why.empty());
    lateMore_->set_visible(snapshot && snapshot->has_more_late && !people.empty());
  }

  // Not shown where it isn't known, which is never told as off.
  void ShowDirectory(const Snapshot* snapshot) {
    const bool known = snapshot && snapshot->sync_known;
    const bool on = known && snapshot->sync_on;
    std::vector<std::string> keys;
    if (known) keys.push_back(on ? "on" : "off");
    if (known && snapshot->change_reason_id.empty()) {
      keys.push_back(urnet::SidecarTeamSyncNewToken);
      if (on) keys.push_back(urnet::SidecarTeamSyncTurnOff);
    }
    syncTitle_->set_visible(known);
    directory_.Show(keys, [&](Row& row, size_t i) {
      if (i == 0) {
        if (on) {
          ShowCopyRow(row, T_("on", "On"), snapshot->sync_url, snapshot->sync_url, false);
        } else {
          row.SetTitle(T_("off", "Off"));
        }
        return;
      }
      const bool makes = keys[i] == urnet::SidecarTeamSyncNewToken;
      row.SetTitle(ActTitle(makes));
      row.SetGo();
      row.OnPress([this, makes] {
        Act([makes](const Controller& c) {
          if (makes) {
            c.openNewToken();
          } else {
            c.openTurnOff();
          }
        });
      });
    });
  }

  // The page of the roles that follow the provider's groups, with how many wait there.
  void ShowGroups(const Snapshot* snapshot) {
    const bool opens = snapshot && snapshot->groups_reason_id != urnet::SidecarTeamNotRole;
    groups_.Show(opens ? std::vector<std::string>{snapshot->groups_reason_id.empty() ? "groups"
                                                                                    : "off"}
                       : std::vector<std::string>{},
                 [&](Row& row, size_t) {
                   row.SetTitle(T_("team_groups_row", "Groups and roles"));
                   if (!snapshot->groups_reason_id.empty()) {
                     row.SetOff(TeamReason(snapshot->groups_reason_id));
                     return;
                   }
                   row.SetGo(0 < snapshot->groups_waiting_count
                                 ? CountText(snapshot->groups_waiting_count)
                                 : std::string());
                   row.OnPress([this] { context().open(Route{kTeamGroupRoles}); });
                 });
  }

  KeyBlock::Acts KeyActs() {
    return {[this] { Act([](const Controller& c) { c.makeKey(); }); },
            [this] { Act([](const Controller& c) { c.openNewKey(); }); },
            [this](const std::string& id) { Act([id](const Controller& c) { c.openUseKey(id); }); }};
  }

  static std::string ActTitle(bool makes) {
    return makes ? T_("team_sync_new_token", "Make a new token")
                 : T_("team_sync_turn_off", "Turn off sync");
  }

  void ShowForm(const std::optional<Form>& form) {
    if (!form) {
      form_.Show(std::nullopt);
      return;
    }
    const bool over = form->state_id == urnet::SidecarTeamStepDone ||
                      (form->state_id == urnet::SidecarTeamStepFailed &&
                       form->error_id == urnet::SidecarTeamErrorUnknown);
    ActSheet::Face face;
    const int64_t id = face.id = form->id;
    face.phase = over ? "over" : "form";
    face.title = T_("team_provider_connect", "Connect a provider");
    if (!over) {
      face.act = Action{T_("connect", "Connect"),
                        [this, id] { Act([id](const Controller& c) { c.connect(id); }); }, false,
                        form->can_send};
      face.busy = form->state_id == urnet::SidecarTeamStepSending;
    }
    face.left = [this, id] { Act([id](const Controller& c) { c.closeConnect(id); }); };
    if (!form_.Show(face)) {
      if (!over) fields_->Show(*form);
      return;
    }
    fields_ = nullptr;
    if (over) {
      auto* provider = Gtk::make_managed<Row>();
      provider->SetTitle(Outside(form->issuer));
      provider->ShowWhole();
      provider->SetNoteLines(-1);
      provider->SetNote(RefusalText(form->error_id, form->error_message));
      auto* card = Gtk::make_managed<Group>();
      card->Add(*provider);
      form_.column().append(*card);
      return;
    }
    fields_ = Gtk::make_managed<ProviderFields>(
        *form, [this, id](std::function<void(const Controller&, int64_t)> act) {
          Act([act = std::move(act), id](const Controller& c) { act(c, id); });
        },
        KeyActs());
    form_.column().append(*fields_);
  }

  // A new token, or the sync turned off: asked once, then the token to copy or what
  // went wrong.
  void ShowSync(const std::optional<Sync>& sync) {
    if (!sync) {
      sync_.Show(std::nullopt);
      return;
    }
    const bool makes = sync->act_id == urnet::SidecarTeamSyncNewToken;
    const bool done = sync->state_id == urnet::SidecarTeamStepDone;
    const bool told = done || sync->state_id == urnet::SidecarTeamStepFailed;
    const std::string title = ActTitle(makes);
    ActSheet::Face face;
    const int64_t id = face.id = sync->id;
    face.phase = told ? sync->state_id : "confirm";
    face.title = title;
    if (!told) {
      face.act = Action{makes ? T_("create", "Create") : title,
                        [this, id] { Act([id](const Controller& c) { c.confirmSync(id); }); },
                        !makes || sync->ends_token};
      face.busy = sync->state_id == urnet::SidecarTeamStepSending;
    }
    face.left = [this, id] { Act([id](const Controller& c) { c.closeSync(id); }); };
    if (!sync_.Show(face)) return;
    Gtk::Box& words = sync_.column();
    if (!told) {
      words.append(*MakeParagraph(
          !makes ? T_("team_sync_turn_off_effect",
                      "Your directory no longer adds or removes people. Nobody is removed now.")
          : sync->ends_token ? T_("team_sync_new_token_effect",
                                  "The current token stops working. You’ll see the new one once.")
                             : T_("team_secret_once", "Copy it now. It’s shown only once.")));
      return;
    }
    if (const std::string refused = RefusalText(sync->error_id, sync->error_message);
        !refused.empty())
      words.append(*MakeParagraph(refused));
    if (done && !sync->secret.empty()) {
      words.append(*MakeParagraph(T_("team_secret_once", "Copy it now. It’s shown only once.")));
      auto* card = Gtk::make_managed<Group>();
      auto* token = Gtk::make_managed<Row>();
      ShowCopyRow(*token, title, sync->secret, {}, true);
      card->Add(*token);
      auto* address = Gtk::make_managed<Row>();
      ShowCopyRow(*address, Outside(sync->url), sync->url, {}, false);
      card->Add(*address);
      words.append(*card);
    }
  }

  HeadRead read_;
  KeyedGroup providers_;
  KeyedGroup require_;
  Gtk::Label* waits_ = nullptr;
  Gtk::Label* days_ = nullptr;
  Gtk::Label* lateTitle_ = nullptr;
  Gtk::Label* lateText_ = nullptr;
  KeyedGroup late_;
  KeyedGroup lateActs_;
  Gtk::Label* lateWhy_ = nullptr;
  Gtk::Label* lateMore_ = nullptr;
  Gtk::Label* syncTitle_ = nullptr;
  KeyedGroup directory_;
  KeyedGroup groups_;
  ActSheet form_;
  ActSheet sync_;
  ProviderChangeSheet change_;
  KeyBlock keys_;
  ProviderFields* fields_ = nullptr;  // in form_, while it asks
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(bool connected) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.sync_known = true;
  if (connected) {
    urnet::SidecarTeamProviderRow provider;
    provider.id = "1";
    provider.issuer = "https://login.northwind.example/oauth2/default";
    provider.client_id = "0oa9f3k2urnetwork";
    snapshot.groups_waiting_count = 2;
    snapshot.providers = {provider};
    snapshot.required_known = snapshot.required = true;
    snapshot.sync_on = true;
    snapshot.sync_url = "https://example.com/scim/v2/northwind";
  }
  return snapshot;
}

// Without the directory sync, whose people the provider's own end reaches after days alone.
Snapshot SampleLate() {
  Snapshot snapshot = Sample(true);
  snapshot.sync_on = false;
  snapshot.sync_url.clear();
  snapshot.access_days = 7;
  snapshot.tells_days = true;
  snapshot.providers->front().can_renew = true;
  const auto person = [](const char* id, const char* email, const char* reason, bool chosen) {
    LatePerson late;
    late.member_id = id;
    late.email = email;
    late.role_id = urnet::SidecarTeamRoleMember;
    late.end_millis = 1782000000000;
    late.reason_id = reason;
    late.chosen = chosen;
    return late;
  };
  snapshot.late = {person("a1", "maria@northwind.example", "", true),
                   person("b2", "", "", false),
                   person("c3", "sam@northwind.example", urnet::SidecarTeamNotRole, false)};
  snapshot.has_more_late = true;
  return snapshot;
}

Snapshot SampleChange(const char* act, const char* step, const char* error = "") {
  Snapshot snapshot = SampleLate();
  ProviderChange& change = snapshot.change.emplace();
  change.id = 1;
  change.act_id = act;
  change.state_id = step;
  change.error_id = error;
  change.provider_id = "1";
  change.issuer = snapshot.providers->front().issuer;
  change.can_send = std::string(act) != urnet::SidecarTeamSignInRenew;
  change.needs_secret = !change.can_send;
  change.ends_required = std::string(act) == urnet::SidecarTeamSignInRemove;
  if (change.ends_required && std::string(step) != urnet::SidecarTeamStepChecking) {
    auto& removal = change.removal.emplace();
    removal.open_count = 2;
    removal.over_count = 1;
    removal.ends_sync = removal.has_more = true;
    for (const auto& [email, access] :
         {std::pair{"dana@example.com", urnet::SidecarTeamProviderAccessOpen},
          {"kim@example.com", urnet::SidecarTeamProviderAccessOver}}) {
      urnet::SidecarTeamProviderPerson person;
      person.member_id = email;
      person.email = email;
      person.role_id = urnet::SidecarTeamRoleMember;
      person.access_id = access;
      if (!removal.people) removal.people.emplace();
      removal.people->push_back(person);
    }
  }
  if (std::string(act) == urnet::SidecarTeamSignInReadmit) {
    change.people = {snapshot.late->at(0), snapshot.late->at(1)};
    change.let_in_count = 2;
  }
  return snapshot;
}

Snapshot SampleForm() {
  Snapshot snapshot = Sample(false);
  snapshot.form = Form{};
  snapshot.form->id = 1;
  snapshot.form->state_id = urnet::SidecarTeamStepEdit;
  snapshot.form->issuer = "login.northwind";
  snapshot.form->issuer_error_id = "invalid";
  snapshot.form->auths =
      urnet::StringList{urnet::SidecarTeamAuthPrivateKeyJwt, urnet::SidecarTeamAuthClientSecret};
  snapshot.form->auth_id = urnet::SidecarTeamAuthClientSecret;
  snapshot.form->needs_secret = true;
  return snapshot;
}

Snapshot SampleSync(const char* act, const char* step) {
  Snapshot snapshot = Sample(true);
  snapshot.sync = Sync{};
  snapshot.sync->id = 1;
  snapshot.sync->act_id = act;
  snapshot.sync->state_id = step;
  snapshot.sync->ends_token = true;
  if (std::string(step) == urnet::SidecarTeamStepDone) {
    snapshot.sync->secret = "a-sample-that-opens-nothing";
    snapshot.sync->url = snapshot.sync_url;
  }
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamSignInScreen>(sample)});
  };
  add("team-sign-in", Sample(true));
  add("team-sign-in-none", Sample(false));
  add("team-sign-in-form", SampleForm());
  add("team-sign-in-late", SampleLate());
  add("team-provider-renew",
      SampleChange(urnet::SidecarTeamSignInRenew, urnet::SidecarTeamStepConfirm));
  add("team-provider-remove",
      SampleChange(urnet::SidecarTeamSignInRemove, urnet::SidecarTeamStepConfirm));
  add("team-provider-remove-checks",
      SampleChange(urnet::SidecarTeamSignInRemove, urnet::SidecarTeamStepChecking));
  add("team-provider-removed",
      SampleChange(urnet::SidecarTeamSignInRemove, urnet::SidecarTeamStepDone));
  add("team-provider-require",
      SampleChange(urnet::SidecarTeamSignInRequire, urnet::SidecarTeamStepFailed,
                   urnet::SidecarTeamErrorOwnSignInFirst));
  add("team-late-confirm",
      SampleChange(urnet::SidecarTeamSignInReadmit, urnet::SidecarTeamStepConfirm));
  add("team-late-done", SampleChange(urnet::SidecarTeamSignInReadmit, urnet::SidecarTeamStepDone));
  add("team-sync-new", SampleSync(urnet::SidecarTeamSyncNewToken, urnet::SidecarTeamStepConfirm));
  add("team-sync-token", SampleSync(urnet::SidecarTeamSyncNewToken, urnet::SidecarTeamStepDone));
}
#endif

}  // namespace

void AddTeamSignIn(Areas& areas) {
  areas.AddScreen(kTeamSignIn, MakesScreen<TeamSignInScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
