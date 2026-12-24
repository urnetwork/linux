// The Team's identity provider and its directory sync (TM8). The sync's token is given
// once: copied from the sheet, and gone with it.
// SPDX-License-Identifier: MPL-2.0
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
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

  ProviderFields(const Form& form, Send send)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 12),
        send_(std::move(send)),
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
    append(secret_);
    append(why_);
    append(refused_);
    Show(form);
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
        sync_(*this) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    column().AddCard(providers_);
    waits_ = column().AddNote(
        T_("team_provider_note",
           "People sign in with your provider. A new device still waits for approval."));
    syncTitle_ = column().AddTitle(T_("team_sync", "Directory sync"));
    column().AddCard(directory_);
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
    ShowDirectory(shown ? snapshot : nullptr);
    std::vector<FootButton> foot;
    if (snapshot && ValuesOf(snapshot->providers).empty() &&
        snapshot->change_reason_id != urnet::SidecarTeamNotRole)
      foot.push_back({ButtonKind::Primary,
                      {T_("team_provider_connect", "Connect a provider"),
                       [this] { Act([](const Controller& c) { c.openConnect(); }); }, false,
                       snapshot->change_reason_id.empty()}});
    ShowFoot(foot, foot.empty() ? std::string() : TeamReason(snapshot->change_reason_id));
    ShowForm(snapshot ? snapshot->form : std::nullopt);
    ShowSync(snapshot ? snapshot->sync : std::nullopt);
  }

 private:
  void ShowProviders(const Snapshot* snapshot) {
    std::vector<std::string> keys;
    if (snapshot) {
      for (const auto& provider : ValuesOf(snapshot->providers)) keys.push_back(provider.id);
      if (keys.empty()) keys.push_back({});
    }
    providers_.Show(keys, [&](Row& row, size_t i) {
      if (keys[i].empty()) {
        row.SetTitle(T_("team_provider_none", "No provider connected"));
        return;
      }
      const auto& provider = snapshot->providers->at(i);
      row.SetTitle(Outside(provider.issuer));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(JoinFacts(
          {Outside(provider.client_id), snapshot->required_known && snapshot->required
                                            ? T_("team_provider_required", "Required to sign in")
                                            : ""}));
    });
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
        });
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
  Gtk::Label* waits_ = nullptr;
  Gtk::Label* syncTitle_ = nullptr;
  KeyedGroup directory_;
  ActSheet form_;
  ActSheet sync_;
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
    snapshot.providers = {provider};
    snapshot.required_known = snapshot.required = true;
    snapshot.sync_on = true;
    snapshot.sync_url = "https://example.com/scim/v2/northwind";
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
