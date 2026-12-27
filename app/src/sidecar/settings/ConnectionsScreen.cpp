// Connected services: the accounts the person's agents may use, what an agent may
// do with each, connecting one, and ending one. Over them what removed devices may still sign
// in to, which only the person's own answer takes off the list.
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
#include "sidecar/settings/RemovedAccess.hpp"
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

// Why the last act didn't go through.
std::string RefusedWords(const std::string& error, const std::string& text) {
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
  if (error == urnet::SidecarConnectionErrorNotRevoked)
    return T_("removed_access_not_ended",
              "Some old sign-ins may have ended, but the service didn’t confirm that all of them "
              "did. Try again, or remove URnetwork in your account there.");
  return text.empty() ? T_("connections_refused", "That didn’t go through.") : text;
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
  if (id == urnet::SidecarConnectionNoticeReplaced)
    return Format(T_("removed_access_replaced",
                     "{}: you’re signed in again, and the old sign-ins have ended."),
                  name);
  if (id == urnet::SidecarConnectionNoticeReplacedOldStands)
    return Format(T_("removed_access_replaced_old_stands",
                     "{}: you’re signed in again. If you didn’t remove URnetwork in your account "
                     "there first, the old sign-in still works. Remove it there, then sign in "
                     "here once more."),
                  name);
  const std::string& error = snapshot.notice_error_id;
  if (id == urnet::SidecarConnectionNoticeReplaceUnfinished) {
    const std::string left =
        Format(T_("removed_access_replace_unfinished",
                  "{}: the old sign-ins have ended, but you haven’t signed in again. Your agents "
                  "can’t use it until you do."),
               name);
    return error.empty() ? left : left + "\n" + RefusedWords(error, snapshot.notice_text);
  }
  return RefusedWords(error, snapshot.notice_text);
}

class ConnectionsScreen : public ListScreen<Controller, Snapshot, Connection> {
 public:
  explicit ConnectionsScreen(const ScreenContext& context)
      : ListScreen(context, T_("settings_connected_services", "Connected services")) {
    head().AddCard(notice_);
    head().AddCard(page_);
    accessTitle_ = head().AddTitle(RemovedAccessTitle());
    accessIntro_ = head().AddNote(RemovedAccessIntro());
    head().AddCard(accessUnread_);
    head().AddCard(access_);
    connectTitle_ = head().AddTitle(T_("connections_connect_title", "Connect a service"));
    elsewhere_ = head().AddNote(
        T_("connections_no_browser",
           "This app can’t open a service’s sign-in. Connect it from another device."));
    head().AddBlock(servicesRead_);
    head().AddCard(services_);
    head().AddBlock(read());
    ShowAccess();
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
    inner().AddBlock(ways_);
    inner().AddCard(wayPage_);
    featuresTitle_ = inner().AddTitle(T_("connections_features", "What agents may do"));
    inner().AddCard(features_);
    // back from what was read, where the sign-in still waits for its answer
    signal_map().connect([this] {
      if (std::exchange(isReading_, false) && signIn_) signIn_->present();
    });
    std::string rest = context.route.argument;
    const auto next = [&rest] {
      const size_t end = std::min(rest.find('\n'), rest.size());
      const std::string part = rest.substr(0, end);
      rest.erase(0, end + 1);
      return part;
    };
    const std::string serviceId = next();
    const std::string featureIds = next();
    askedLabel_ = rest;
    Open([asks = askedLabel_.empty() && !serviceId.empty(), serviceId, featureIds](
             const urnet::Sidecar& sidecar, const urnet::Api& api) mutable {
      auto controller = sidecar.openConnectionsViewController(api);
      // once: what the person closed doesn't come back with a new session
      if (controller && std::exchange(asks, false)) controller.chooseAsked(serviceId, featureIds);
      return controller;
    });
  }

#ifdef UR_DEVELOPER_SHELL
  void OpenSample(const std::string& key, bool removed = false) {
    (removed ? openAccess_ : open_) = key;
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
    if (snapshot && !askedLabel_.empty()) {
      for (const Connection& row : ValuesOf(snapshot->rows)) {
        if (row.label != askedLabel_) continue;
        open_ = row.key;
        askedLabel_.clear();
        break;
      }
    }
    shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
    if (shown_) shown_->rows.reset();
    const std::string notice = snapshot ? Notice(*snapshot) : "";
    const Action dismiss{T_("dismiss", "Dismiss"),
                         [this] { Act([](const Controller& c) { c.dismissNotice(); }); }};
    notice_.Show(notice, dismiss);
    innerNotice_.Show(notice, dismiss);
    ShowProviderPage();
    ShowAccess();
    ShowServices(ReadViewFor(snapshot, Words()));
    ShowInner();
    AskSignIn();
    AskDisconnect();
  }

  void OnInner() override {
    ListScreen::OnInner();
    if (!shown_) return;
    ShowAccess();
    ShowServices(ReadViewFor(&*shown_, Words()));
  }

 private:
  static ReadWords Words() {
    return {T_("connections_none", "No connected services."),
            T_("connections_failed", "Couldn’t load connected services.")};
  }
  // apart from a connection's key
  static std::string ServiceKey(const std::string& id) { return "service/" + id; }
  static std::string AccessKey(const std::string& key) { return "removed/" + key; }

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
      openAccess_.clear();
      open_ = key;
      ShowInner();
    });
    row.SetBusy(!acting_.empty() && connection.key == acting_);
  }

  // The service's own page, where what couldn't be ended here is ended.
  void ShowProviderPage() {
    const std::string url = shown_ && !shown_->ending ? shown_->page_url : "";
    page_.Show(url.empty() ? std::vector<std::string>{} : std::vector<std::string>{"page"},
               [this, &url](Row& row, size_t) { DrawProviderPage(row, url); });
  }

  void DrawProviderPage(Row& row, const std::string& url) {
    row.SetTitle(T_("connections_provider_page", "Manage access at the service"));
    row.ShowWhole();
    row.SetGo();
    row.OnPress([this, url] { OpenPage(url); });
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
        openAccess_.clear();
        Act([id](const Controller& c) { c.chooseService(id); });
      });
    });
  }

  // What removed devices may still sign in to. That it couldn't be read is said, and nothing
  // while it is read for the first time.
  void ShowAccess() {
    const RemovedAccessBody body =
        shown_ ? RemovedAccessBodyOf(shown_->replaces_read) : RemovedAccessBody::None;
    const auto entries = body == RemovedAccessBody::Listed ? ValuesOf(shown_->replaces)
                                                           : std::vector<RemovedAccess>{};
    const bool unread = body == RemovedAccessBody::Unread;
    accessTitle_->set_visible(unread || !entries.empty());
    accessIntro_->set_visible(!entries.empty());
    std::optional<Action> again;
    if (unread && shown_->replaces_read->can_retry)
      again = Action{T_("try_again", "Try again"),
                     [this] { Act([](const Controller& c) { c.refresh(); }); }};
    accessUnread_.Show(unread ? RemovedAccessUnread() : std::string(), again);
    std::vector<std::string> keys;
    for (const RemovedAccess& entry : entries) keys.push_back(entry.key);
    access_.Show(keys, [&](Row& row, size_t index) {
      const RemovedAccess& entry = entries[index];
      DrawRemovedAccess(row, entry);
      row.SetSelected(AccessKey(entry.key) == openKey());
      row.SetBusy(!acting_.empty() && entry.key == acting_);
      row.OnPress([this, key = entry.key] {
        Act([](const Controller& c) { c.closeService(); });
        open_.clear();
        openAccess_ = key;
        ShowInner();
      });
    });
  }

  const RemovedAccess* AccessOf(const std::string& key) const {
    if (key.empty() || !shown_ || !shown_->replaces ||
        RemovedAccessBodyOf(shown_->replaces_read) != RemovedAccessBody::Listed)
      return nullptr;
    const auto& entries = *shown_->replaces;
    const auto at = std::find_if(entries.begin(), entries.end(),
                                 [&key](const RemovedAccess& entry) { return entry.key == key; });
    return at == entries.end() ? nullptr : &*at;
  }

  // The part of the inner page that only a removed device's access has.
  void ShowWays(const std::vector<std::string>& ways, const std::string& url) {
    if (ways != waysShown_) {
      waysShown_ = ways;
      while (Gtk::Widget* child = ways_.get_first_child()) ways_.remove(*child);
      for (const std::string& way : ways) ways_.append(*MakeParagraph(way));
    }
    ways_.set_visible(!ways.empty());
    wayPage_.Show(url.empty() ? std::vector<std::string>{} : std::vector<std::string>{"page"},
                  [this, &url](Row& row, size_t) { DrawProviderPage(row, url); });
  }

  // Of the entry as the person read it: one that changed under the question is asked anew.
  void AskReplace(const RemovedAccess& entry) {
    Confirm(*this, ReplaceQuestion(entry), [this, key = entry.key, keeps = entry.keeps_old] {
      const RemovedAccess* now = AccessOf(key);
      // what the person read must still be so
      if (!now || !now->can_replace || now->keeps_old != keeps) return;
      Act([key](const Controller& c) { c.replace(key); });
    });
  }

  void ShowRemovedAccess(const RemovedAccess& entry) {
    const std::string key = entry.key;
    const bool idle = Idle();
    ShowState({});
    summary_->set_text(RemovedAccessHeld(entry));
    summary_->set_visible(true);
    facts_.Show(RemovedAccessFacts(entry));
    ShowWays(RemovedAccessWays(entry), IsRemovedConnection(entry) ? entry.page_url : "");
    ShowFeatures({}, {});
    const auto acts = [&](const char* act) { return shown_->act_id == act && acting_ == key; };
    std::vector<FootButton> foot = {
        {ButtonKind::Secondary,
         {T_("removed_access_dismiss", "Take off this list"),
          [this, key, question = DismissQuestion(entry)] {
            Confirm(*this, question,
                    [this, key] { Act([key](const Controller& c) { c.dismissReplace(key); }); });
          },
          false, idle},
         acts(urnet::SidecarConnectionActDismissReplace)}};
    if (IsRemovedConnection(entry) && entry.can_replace) {
      foot.push_back({ButtonKind::Primary,
                      {T_("plans_replace", "Replace"), [this, entry] { AskReplace(entry); }, false,
                       idle},
                      acts(urnet::SidecarConnectionActReplace)});
    } else if (IsRemovedCalendar(entry) && !entry.gone) {
      foot.push_back({ButtonKind::Primary,
                      {T_("calendar_row_set_again", "Set up again"),
                       [this, key] { context().open(Route{"calendars", key}); }, false, idle}});
    }
    ShowFoot(foot);
    OpenInner(AccessKey(key), Label(entry.label), [this] {
      openAccess_.clear();
      ShowInner();
    });
  }

  // The service being connected, or the connection or the access that is open, or neither.
  void ShowInner() {
    if (shown_ && shown_->service) {
      ShowConnect(*shown_->service);
    } else if (const RemovedAccess* entry = AccessOf(openAccess_)) {
      ShowRemovedAccess(*entry);
    } else if (const Connection* connection = shown_ ? list().Find(open_) : nullptr) {
      ShowConnection(*connection);
    } else {
      open_.clear();
      openAccess_.clear();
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
    ShowWays({}, {});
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
    ShowWays({}, {});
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
  std::string openAccess_;  // or that of what a removed device may still sign in to
  std::string asked_;
  // the connection that an agent asks more of, until it was read
  std::string askedLabel_;
  std::unique_ptr<LiveSheet> signIn_;
  bool isReading_ = false;  // the sheet stepped aside for what it asks to be read
  std::unique_ptr<LiveSheet> ending_;
  Gtk::Label* endingWords_ = nullptr;

  MessageCard notice_;
  KeyedGroup page_;
  Gtk::Label* accessTitle_ = nullptr;
  Gtk::Label* accessIntro_ = nullptr;
  MessageCard accessUnread_;
  KeyedGroup access_;
  Gtk::Label* connectTitle_ = nullptr;
  Gtk::Label* elsewhere_ = nullptr;
  HeadRead servicesRead_;
  KeyedGroup services_;

  MessageCard innerNotice_;
  MessageCard state_;
  Gtk::Label* summary_ = nullptr;
  FactsCard facts_;
  Gtk::Box ways_{Gtk::Orientation::VERTICAL, 12};
  std::vector<std::string> waysShown_;
  KeyedGroup wayPage_;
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

// One of each kind: a service that ends its old sign-ins, one that doesn't, a calendar with an
// app password, one with an address that is gone here, one that this device can't replace, and
// one of a kind this build doesn't know.
Snapshot SampleAccess() {
  Snapshot snapshot = Sample();
  snapshot.replaces_read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.replaces = urnet::SidecarConnectionReplaceList{};
  const auto add = [&snapshot](const char* key, const char* kind, const char* label) {
    RemovedAccess entry;
    entry.key = key;
    entry.kind_id = kind;
    entry.label = label;
    entry.device_names = urnet::StringList{"sam-phone"};
    entry.held = true;
    snapshot.replaces->push_back(entry);
    return &snapshot.replaces->back();
  };
  RemovedAccess* entry = add("a", urnet::SidecarReplaceConnection, "Work");
  entry->service_id = "microsoft";
  entry->service_name = "Microsoft";
  entry->account_name = "sam@example.com";
  entry->device_names = urnet::StringList{"sam-phone", "travel-laptop"};
  entry->lost_or_stolen = entry->can_replace = true;
  entry->keeps_old = true;  // and it names no page
  entry = add("b", urnet::SidecarReplaceConnection, "Home");
  entry->service_id = "google";
  entry->service_name = "Google";
  entry->account_name = "sam@example.org";
  entry->page_url = "https://example.com/connections";
  entry->renewed = entry->can_replace = true;
  entry = add("c", urnet::SidecarReplaceCalendar, "Family");
  entry->form_id = urnet::SidecarCalendarFormCaldav;
  entry->host = "caldav.example.com";
  entry->reach_id = urnet::SidecarCalendarReachIcloud;
  entry->device_names.reset();
  entry->held = false;
  entry = add("d", urnet::SidecarReplaceCalendar, "School terms");
  entry->form_id = urnet::SidecarCalendarFormIcs;
  entry->host = "example.org";
  entry->gone = true;
  entry = add("e", urnet::SidecarReplaceConnection, "Club");
  entry->service_id = "a-service-taken-off";
  add("f", "", "Newer than this app")->kind_id = "something_new";
  return snapshot;
}
#endif

}  // namespace

Route ConnectAskedRoute(const std::string& serviceId, const std::string& featureIds,
                        const std::string& connection) {
  return {"connected_services", serviceId + "\n" + featureIds + "\n" + connection};
}

void AddConnections(Areas& areas) {
  areas.AddScreen("connected_services", MakesScreen<ConnectionsScreen>());
#ifdef UR_DEVELOPER_SHELL
  const auto add = [&areas](const std::string& name, Snapshot sample, const std::string& open,
                            bool removed = false) {
    areas.AddPreview(name,
                     {Section::Account,
                      {},
                      [sample = std::move(sample), open,
                       removed](const ScreenContext& context) -> Screen* {
                        auto* screen = Gtk::make_managed<ConnectionsScreen>(context);
                        screen->ShowSample(sample);
                        if (!open.empty()) screen->OpenSample(open, removed);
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
  add("removed-access", SampleAccess(), "");
  for (const auto& [name, key] : {std::pair{"service", "a"},
                                  {"page", "b"},
                                  {"calendar", "c"},
                                  {"gone", "d"},
                                  {"elsewhere", "e"},
                                  {"unknown", "f"}})
    add(std::string("removed-access-") + name, SampleAccess(), key, true);
  Snapshot unread = Sample();
  unread.replaces_read = SampleRead<urnet::SidecarReadState>("failed");
  unread.replaces_read->can_retry = true;
  add("removed-access-unread", unread, "");
  Snapshot stands = SampleAccess();
  stands.notice_id = urnet::SidecarConnectionNoticeReplacedOldStands;
  stands.notice_name = "Home";
  stands.page_url = "https://example.com/connections";
  add("removed-access-stands", stands, "");
#endif
}

}  // namespace urnw::sidecar::settings
