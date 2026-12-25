// Connected services: the accounts the person's agents may use, what an agent may
// do with each, connecting one, and ending one.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <utility>

#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "Ui.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/SignInPage.hpp"
#include "sidecar/settings/Settings.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = urnet::SidecarConnectionsViewController;
using Snapshot = urnet::SidecarConnectionsSnapshot;
using Connection = urnet::SidecarConnectionRow;
using Service = urnet::SidecarConnectService;
using Feature = urnet::SidecarConnectionFeature;

std::string ServiceName(const Connection& connection) {
  return connection.service_name.empty() ? connection.service_id : connection.service_name;
}

std::string Label(const std::string& label) { return SanitizeExternalDisplayText(label); }

std::string FeatureWords(const Feature& feature) {
  return feature.words.empty() ? feature.id : feature.words;
}

std::string StateWords(const std::string& state) {
  if (state == urnet::SidecarConnectionActive) return T_("connected", "Connected");
  if (state == urnet::SidecarConnectionElsewhere)
    return T_("connections_elsewhere", "On another device");
  if (state == urnet::SidecarConnectionSuspended) return T_("connections_suspended", "Suspended");
  return T_("connections_rejected", "Ended");
}

// What the state means and what helps, "" while it works.
std::string StateDetail(const std::string& state) {
  if (state == urnet::SidecarConnectionRejected)
    return T_("connections_rejected_detail",
              "The service ended this connection. Reconnect so your agents can use it again.");
  if (state == urnet::SidecarConnectionSuspended)
    return T_("connections_suspended_detail",
              "The service has stopped accepting URnetwork. There is nothing you need to do.");
  if (state == urnet::SidecarConnectionElsewhere)
    return T_("connections_elsewhere_detail",
              "Connected on another device. Sign in here to use it on this device too.");
  return {};
}

// How the last act went, "" for nothing to say.
std::string Notice(const Snapshot& snapshot) {
  const std::string& id = snapshot.notice_id;
  if (id.empty()) return {};
  const std::string name = InSentence(snapshot.notice_name);
  if (id == urnet::SidecarConnectionNoticeConnected)
    return Format(T_("connections_connected", "{} is connected."), name);
  if (id == urnet::SidecarConnectionNoticeFeaturesOff) {
    return Format(T_("connections_features_off",
                     "{} is connected, but the service didn’t allow everything you chose."),
                  name);
  }
  if (id == urnet::SidecarConnectionNoticeDisconnected) {
    return Format(T_("connections_disconnected", "{} is disconnected."), name);
  }
  if (id == urnet::SidecarConnectionNoticeCheck)
    return T_("connections_check", "It may have been done. Check the list before you try again.");
  const std::string& error = snapshot.notice_error_id;
  if (error == urnet::SidecarConnectionErrorExpired)
    return T_("connections_expired", "The sign-in expired. Try again.");
  if (error == urnet::SidecarConnectionErrorMaxCount)
    return T_("connections_max",
              "You have the most services you can connect. Disconnect one first.");
  if (error == urnet::SidecarConnectionErrorChanged)
    return T_("connections_changed", "This connection changed. Review it again.");
  if (error == urnet::SidecarConnectionErrorReplaced) return SignInReplacedText();
  if (error == urnet::SidecarConnectionErrorNoBrowser)
    return T_("connections_no_browser",
              "This app can’t open a service’s sign-in. Connect it from another device.");
  return snapshot.notice_text.empty() ? T_("connections_refused", "That didn’t go through.")
                                      : snapshot.notice_text;
}

class ConnectionsScreen : public ListScreen<Controller, Snapshot, Connection> {
 public:
  explicit ConnectionsScreen(const ScreenContext& context)
      : ListScreen(context, T_("settings_connected_services", "Connected services")) {
    head().AddCard(notice_);
    head().AddCard(page_);
    connectTitle_ = head().AddTitle(T_("connections_connect_title", "Connect a service"));
    elsewhere_ = head().AddNote(
        T_("connections_no_browser",
           "This app can’t open a service’s sign-in. Connect it from another device."));
    head().AddBlock(servicesRead_);
    head().AddCard(services_);
    head().AddBlock(read());
    connectTitle_->set_visible(false);
    elsewhere_->set_visible(false);
    servicesRead_.set_visible(false);
    servicesRead_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    list().MakeCards(
        [this](Row& row, const Connection& connection) { DrawConnection(row, connection); });

    inner().AddCard(innerNotice_);
    inner().AddCard(state_);
    summary_ = inner().AddNote({});
    inner().AddCard(facts_);
    featuresTitle_ = inner().AddTitle(T_("connections_features", "What agents may do"));
    inner().AddCard(features_);
    // back from what was read, where the sign-in still waits for its answer
    signal_map().connect([this] {
      if (std::exchange(isReading_, false) && signIn_) signIn_->present();
    });
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openConnectionsViewController(api);
    });
  }

#ifdef UR_DEVELOPER_SHELL
  void OpenSample(const std::string& key) {
    open_ = key;
    ShowInner();
  }
#endif

 protected:
  void Draw(const Snapshot* snapshot) override {
    const std::string acting = snapshot ? snapshot->act_key : "";
    const bool marks = acting != acting_;
    acting_ = acting;
    ShowRows(snapshot, Words());
    if (marks) list().RedrawRows();
    shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
    if (shown_) shown_->rows.reset();
    const std::string notice = snapshot ? Notice(*snapshot) : "";
    const Action dismiss{T_("dismiss", "Dismiss"),
                         [this] { Act([](const Controller& c) { c.dismissNotice(); }); }};
    notice_.Show(notice, dismiss);
    innerNotice_.Show(notice, dismiss);
    ShowProviderPage();
    ShowServices(ReadViewFor(snapshot, Words()));
    ShowInner();
    AskSignIn();
    AskDisconnect();
  }

  void OnInner() override {
    ListScreen::OnInner();
    if (shown_) ShowServices(ReadViewFor(&*shown_, Words()));
  }

 private:
  static ReadWords Words() {
    return {T_("connections_none", "No connected services."),
            T_("connections_failed", "Couldn’t load connected services.")};
  }
  // apart from a connection's key
  static std::string ServiceKey(const std::string& id) { return "service/" + id; }

  void DrawConnection(Row& row, const Connection& connection) {
    const std::string service = ServiceName(connection);
    row.SetTitle(Label(connection.label));
    row.SetNote(
        JoinFacts({service == connection.label ? "" : service, Label(connection.account_name)}));
    if (connection.state_id == urnet::SidecarConnectionActive) {
      row.SetGo();
    } else {
      row.SetChip(
          StateWords(connection.state_id),
          connection.state_id == urnet::SidecarConnectionElsewhere ? Tone::Neutral : Tone::Caution);
    }
    row.SetSelected(connection.key == openKey());
    row.OnPress([this, key = connection.key] {
      Act([](const Controller& c) { c.closeService(); });
      open_ = key;
      ShowInner();
    });
    row.SetBusy(!acting_.empty() && connection.key == acting_);
  }

  // The service's own page, where what couldn't be ended here is ended.
  void ShowProviderPage() {
    const std::string url = shown_ && !shown_->ending ? shown_->page_url : "";
    page_.Show(url.empty() ? std::vector<std::string>{} : std::vector<std::string>{"page"},
               [this, &url](Row& row, size_t) {
                 row.SetTitle(T_("connections_provider_page", "Manage access at the service"));
                 row.ShowWhole();
                 row.SetGo();
                 row.OnPress([this, url] { OpenPage(url); });
               });
  }

  void OpenPage(const std::string& url) {
    // outside the app's own scope, or the browser would run outside the tunnel
    if (!ext_launch::OpenUri(url))
      ShowToast(*this, T_("something_went_wrong", "Something went wrong."));
  }

  // Connecting comes first where there is nothing connected.
  void ShowServices(const ReadView& page) {
    const bool answered = shown_ && (page.body == ReadBody::Content ||
                                     (shown_->read && shown_->read->state == "empty"));
    const bool can = answered && shown_->can_connect;
    connectTitle_->set_visible(answered);
    elsewhere_->set_visible(answered && !can);
    bool content = false;
    servicesRead_.set_visible(false);
    if (can) {
      const ReadWords words{
          T_("connections_no_services", "Your network offers no services to connect."),
          T_("connections_services_failed", "Couldn’t load the available services.")};
      const ReadView view = shown_->services_read ? ReadViewOf(*shown_->services_read, words)
                                                  : UnavailableView(words);
      servicesRead_.Show(view);
      content = view.body == ReadBody::Content;
    }
    std::vector<std::string> keys;
    const auto& services = shown_ ? ValuesOf(shown_->services) : std::vector<Service>{};
    if (content) {
      for (const Service& service : services) keys.push_back(service.id);
    }
    services_.Show(keys, [this, &services](Row& row, size_t index) {
      const Service& service = services[index];
      row.SetTitle(service.name);
      row.SetNote(service.summary);
      row.SetGo();
      row.SetSelected(ServiceKey(service.id) == openKey());
      row.OnPress([this, id = service.id] {
        open_.clear();
        Act([id](const Controller& c) { c.chooseService(id); });
      });
    });
  }

  // The service being connected, or the connection that is open, or neither.
  void ShowInner() {
    if (shown_ && shown_->service) {
      ShowConnect(*shown_->service);
    } else if (const Connection* connection = shown_ ? list().Find(open_) : nullptr) {
      ShowConnection(*connection);
    } else {
      open_.clear();
      ShowFoot({});
      CloseInner();
    }
  }

  bool Idle() const { return shown_->act_id.empty(); }

  // Why it doesn't work, or that its sign-in waits in the browser.
  void ShowState(const std::string& words) {
    if (shown_->sign_in_page_id == urnet::SidecarSignInPageNone) {
      state_.Show(words);
    } else {
      state_.Show(SignInPageText(), OpenSignInPageAgain([this] {
                    Act([](const Controller& c) { c.openSignInPageAgain(); });
                  }));
    }
  }

  void ShowConnection(const Connection& connection) {
    const std::string key = connection.key;
    const bool idle = Idle();
    ShowState(StateDetail(connection.state_id));
    summary_->set_visible(false);
    FactsCard::Facts facts = {{T_("connections_service", "Service"), ServiceName(connection)}};
    if (!connection.account_name.empty()) {
      facts.emplace_back(T_("account", "Account"), Label(connection.account_name));
    }
    if (connection.connected_at_millis) {
      facts.emplace_back(T_("connected", "Connected"), AgoText(connection.connected_at_millis));
    }
    // the service sees where the person is
    if (connection.direct)
      facts.emplace_back(T_("network", "Network"),
                         T_("connections_direct", "Direct, from your own IP address"));
    facts_.Show(facts);

    const auto& features = ValuesOf(connection.features);
    ShowFeatures(features, [this, key, idle](Row& row, const Feature& feature) {
      if (feature.can_add && shown_->can_connect) {
        row.SetAction({T_("add", "Add"),
                       [this, key, id = feature.id] {
                         Act([key, id](const Controller& c) { c.addFeature(key, id); });
                       },
                       false, idle});
      } else {
        row.SetValue(feature.on ? T_("on", "On") : T_("off", "Off"));
      }
      row.set_sensitive(true);
    });

    std::vector<FootButton> foot = {
        {ButtonKind::Secondary,
         {T_("disconnect", "Disconnect"),
          [this, key] { Act([key](const Controller& c) { c.askDisconnect(key); }); }, true, idle}}};
    if (shown_->can_connect && connection.state_id == urnet::SidecarConnectionRejected) {
      foot.push_back(
          {ButtonKind::Primary,
           {T_("reconnect", "Reconnect"),
            [this, key] { Act([key](const Controller& c) { c.reconnect(key); }); }, false, idle},
           shown_->act_id == urnet::SidecarConnectionActReconnect});
    } else if (shown_->can_connect && connection.state_id == urnet::SidecarConnectionElsewhere) {
      foot.push_back(
          {ButtonKind::Primary,
           {T_("connections_use_here", "Use on this device"),
            [this, key] { Act([key](const Controller& c) { c.useHere(key); }); }, false, idle},
           shown_->act_id == urnet::SidecarConnectionActUseHere});
    }
    ShowFoot(foot);
    OpenInner(connection.key, Label(connection.label), [this] {
      open_.clear();
      ShowInner();
    });
  }

  // What an agent may do with it is the person's choice, none at first.
  void ShowConnect(const Service& service) {
    const bool connecting = shown_->act_id == urnet::SidecarConnectionActConnect;
    ShowState({});
    facts_.Show({});
    summary_->set_text(service.summary);
    summary_->set_visible(!service.summary.empty());
    const auto& features = ValuesOf(service.features);
    ShowFeatures(features, [this, connecting](Row& row, const Feature& feature) {
      row.SetSwitch(feature.on, [this, id = feature.id](bool on) {
        Act([id, on](const Controller& c) { c.setFeatureOn(id, on); });
      });
      row.set_sensitive(!connecting);
    });
    const bool any = std::any_of(features.begin(), features.end(),
                                 [](const Feature& feature) { return feature.on; });
    ShowFoot({{ButtonKind::Primary,
               {T_("connect", "Connect"),
                [this, id = service.id] { Act([id](const Controller& c) { c.connect(id); }); },
                false, any},
               connecting}});
    OpenInner(ServiceKey(service.id), service.name, [this, connecting] {
      Act([connecting](const Controller& c) {
        if (connecting) {
          c.cancelSignIn();
        } else {
          c.closeService();
        }
      });
    });
  }

  void ShowFeatures(const std::vector<Feature>& features,
                    const std::function<void(Row&, const Feature&)>& draw) {
    // a connection's features and a service's have different ends
    const std::string of = shown_->service ? "service/" : "connection/";
    std::vector<std::string> keys;
    for (const Feature& feature : features) keys.push_back(of + feature.id);
    featuresTitle_->set_visible(!keys.empty());
    features_.Show(keys, [&](Row& row, size_t index) {
      row.SetTitle(FeatureWords(features[index]));
      row.ShowWhole();
      draw(row, features[index]);
    });
  }

  // What the service sees is read before the browser opens.
  void AskSignIn() {
    const std::string id = shown_ ? shown_->disclosure_id : "";
    if (id == asked_) return;
    asked_ = id;
    signIn_.reset();
    if (id.empty()) return;
    signIn_ = std::make_unique<LiveSheet>(
        *this, T_("connections_read_first", "Read first what the service sees"),
        [this] { Act([](const Controller& c) { c.cancelSignIn(); }); });
    signIn_->column().append(
        *MakeParagraph(T_("connections_read_first_body",
                          "Acknowledge this service’s disclosure, then continue to the sign-in.")));
    signIn_->column().append(*MakeButton(
        ButtonKind::Text, {T_("settings_auto_approval_review", "Review disclosures"),
                           [this, id] {
                             // it is read on a page in this one's place, which a sheet
                             // would stand over
                             isReading_ = true;
                             signIn_->Finish();
                             this->context().open(Route{"disclosures", id});
                           }}));
    signIn_->SetFoot({T_("continue_txt", "Continue"), [this] {
                        signIn_->Finish();
                        Act([](const Controller& c) { c.continueSignIn(); });
                      }});
    signIn_->present();
  }

  // Ending one is read first: which calendars go with it, and what the service
  // couldn't be told.
  void AskDisconnect() {
    const auto ending = shown_ ? shown_->ending : std::nullopt;
    if (!ending) {
      ending_.reset();
      return;
    }
    if (!ending_) {
      ending_ = std::make_unique<LiveSheet>(
          *this,
          Format(T_("connections_disconnect_title", "Disconnect {}?"), InSentence(ending->label)),
          [this] { Act([](const Controller& c) { c.keepConnection(); }); });
      endingWords_ = MakeParagraph({});
      ending_->column().append(*endingWords_);
      ending_->SetFoot({T_("disconnect", "Disconnect"),
                        [this] {
                          const auto now = shown_ ? shown_->ending : std::nullopt;
                          if (!now) return;
                          Act([version = now->version, anyway = now->not_revoked](
                                  const Controller& c) { c.disconnect(version, anyway); });
                        },
                        true});
      ending_->present();
    }
    std::string words;
    if (ending->failed) {
      words = T_("connections_ending_failed", "Couldn’t check what goes with it. Try again.");
    } else if (ending->not_revoked) {
      words = T_("connections_not_revoked",
                 "It is off, but the service didn’t confirm that its access ended. You can still "
                 "remove it here, then remove the access at the service.");
    } else {
      words = T_("connections_disconnect_body",
                 "Your agents can’t use it on any device after this. Your account at the service "
                 "stays as it is.");
      std::string calendars;
      for (const std::string& name : ValuesOf(ending->calendar_names)) {
        calendars += (calendars.empty() ? "" : ", ") + InSentence(name);
      }
      if (!calendars.empty())
        words += " " + Format(T_("connections_calendars_go", "These calendars go with it: {}."),
                              calendars);
    }
    endingWords_->set_text(words);
    Gtk::Button& act = *ending_->primary();
    act.set_label(ending->not_revoked ? T_("connections_remove_anyway", "Remove anyway")
                                      : T_("disconnect", "Disconnect"));
    const bool reading = ending->version == 0 && !ending->failed;
    SetButtonBusy(act, reading || shown_->act_id == urnet::SidecarConnectionActDisconnect);
    if (ending->failed) act.set_sensitive(false);
  }

  std::optional<Snapshot> shown_;
  std::string acting_;
  std::string open_;  // the open connection's key
  std::string asked_;
  std::unique_ptr<LiveSheet> signIn_;
  bool isReading_ = false;  // the sheet stepped aside for what it asks to be read
  std::unique_ptr<LiveSheet> ending_;
  Gtk::Label* endingWords_ = nullptr;

  MessageCard notice_;
  KeyedGroup page_;
  Gtk::Label* connectTitle_ = nullptr;
  Gtk::Label* elsewhere_ = nullptr;
  HeadRead servicesRead_;
  KeyedGroup services_;

  MessageCard innerNotice_;
  MessageCard state_;
  Gtk::Label* summary_ = nullptr;
  FactsCard facts_;
  Gtk::Label* featuresTitle_ = nullptr;
  KeyedGroup features_;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.services_read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.can_connect = true;
  const urnet::SidecarConnectionFeatureList features = {
      Feature{"read", "Read your calendars", true, false},
      Feature{"write", "Add and change events", false, true}};
  snapshot.services = urnet::SidecarConnectServiceList{
      Service{"google", "Google", features, "Calendar and mail", "google"},
      Service{"microsoft", "Microsoft", features, "Calendar and mail", "microsoft"}};
  urnet::SidecarConnectionRowList rows;
  for (const auto& [key, state] : {std::pair{"1", urnet::SidecarConnectionActive},
                                   {"2", urnet::SidecarConnectionRejected},
                                   {"3", urnet::SidecarConnectionElsewhere}}) {
    Connection connection;
    connection.key = key;
    connection.label = std::string("Work ") + key;
    connection.service_id = "google";
    connection.service_name = "Google";
    connection.account_name = "sam@example.com";
    connection.state_id = state;
    connection.features = features;
    connection.direct = true;
    connection.connected_at_millis = 1'766'000'000'000;
    rows.push_back(connection);
  }
  SampleRows(snapshot.list, snapshot.rows, std::move(rows));
  return snapshot;
}
#endif

}  // namespace

void AddConnections(Areas& areas) {
  areas.AddScreen("connected_services", MakesScreen<ConnectionsScreen>());
#ifdef UR_DEVELOPER_SHELL
  const auto add = [&areas](const std::string& name, Snapshot sample, const std::string& open) {
    areas.AddPreview(name,
                     {Section::Account,
                      {},
                      [sample = std::move(sample), open](const ScreenContext& context) -> Screen* {
                        auto* screen = Gtk::make_managed<ConnectionsScreen>(context);
                        screen->ShowSample(sample);
                        if (!open.empty()) screen->OpenSample(open);
                        return screen;
                      }});
  };
  add("connections", Sample(), "");
  add("connection", Sample(), "2");
  Snapshot none = Sample();
  none.list.reset();
  none.rows.reset();
  none.read = SampleRead<urnet::SidecarReadState>("empty");
  add("connections-none", none, "");
  Snapshot connect = Sample();
  connect.service = connect.services->front();
  add("connect-service", connect, "");
  Snapshot unavailable;
  unavailable.read = SampleRead<urnet::SidecarReadState>("unavailable");
  add("connections-unavailable", unavailable, "");
  connect.act_id = urnet::SidecarConnectionActConnect;
  connect.sign_in_page_id = urnet::SidecarSignInPageOpened;
  add("connect-service-browser", connect, "");
#endif
}

}  // namespace urnw::sidecar::settings
