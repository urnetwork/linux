// Connected apps (A5): the sites the person signed in to with URnetwork, those that
// may charge their data balance first. A site's page has what it may charge and what it
// used, and takes the payment or the sign-in back.
// SPDX-License-Identifier: MPL-2.0
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarConnectedAppsViewController;
using Snapshot = urnet::SidecarConnectedAppsSnapshot;
using Site = urnet::SidecarConnectedAppRow;
using Change = urnet::SidecarConnectedAppsChange;

std::string Name(const std::string& name) { return SanitizeExternalDisplayText(name); }

// When and from which device the person signed in to it.
std::string SignIn(const Site& site) {
  return JoinFacts({site.signed_in_millis ? Format(T_("sessions_signed_in", "Signed in {}"),
                                                   InSentence(DayText(site.signed_in_millis)))
                                          : std::string(),
                    Name(site.device_name)});
}

std::string Usage(const Site& site) {
  if (!site.has_usage) return {};
  return Format(T_("connected_apps_month_usage", "{0} of paid data in {1}"),
                StoredSize(site.byte_count),
                InSentence(MonthText(site.usage_year, site.usage_month)));
}

// What it may charge and what it used, "" for a site that does neither.
std::string Payment(const Site& site) {
  if (site.refreshing)
    return T_("connected_apps_charge_refreshing", "Refreshing payment and usage details");
  const std::string used = Usage(site);
  if (!site.paying) return used;
  const std::string charges =
      T_("connected_apps_charge_choice",
         "Your data balance pays for this site’s traffic only while you’re connected.");
  return used.empty() ? charges : charges + "\n" + used;
}

std::string ActWords(const std::string& act) {
  return act == urnet::SidecarConnectedAppsRevoke
             ? T_("connected_apps_revoke", "Revoke data payment")
             : T_("connected_apps_forget", "Forget site");
}

std::string EffectWords(const std::string& act) {
  return act == urnet::SidecarConnectedAppsRevoke
             ? T_("connected_apps_revoke_effect",
                  "Stop this payment authorization and keep the saved sign-in for this site.")
             : T_("connected_apps_forget_effect",
                  "Remove the saved sign-in and all data payment authorizations for this site.");
}

ReadWords WordsFor(const Snapshot* snapshot) {
  ReadWords words{T_("connected_apps_empty", "No connected apps"),
                  T_("connected_apps_failed", "Couldn’t load connected apps")};
  const std::string why = snapshot && snapshot->read ? snapshot->read->error_id : "";
  if (why == urnet::SidecarConnectedAppsWrongNetwork)
    words.unavailable = T_("connected_apps_wrong_network", "The sign-in is for another network");
  if (why == urnet::SidecarConnectedAppsSignedOut)
    words.unavailable =
        T_("team_standing",
           "This network is a team now. Sign in again to see its people and settings.");
  return words;
}

class ConnectedAppsScreen : public ListScreen<Controller, Snapshot, Site> {
 public:
  explicit ConnectedAppsScreen(const ScreenContext& context)
      : ListScreen(context, T_("account_connected_apps", "Connected apps")) {
    search_ =
        MakeSearch(T_("connected_apps_search", "Search sites"), [this](const std::string& query) {
          Act([query](const Controller& c) { c.setQuery(query); });
        });
    search_->set_visible(false);
    auto* applications = head().AddGroup();
    auto* row = Gtk::make_managed<Row>(T_("applications_title", "Applications you allowed"));
    row->SetNote(T_("applications_line",
                    "What can use your account without asking you each time"));
    row->ShowWhole();
    row->SetNoteLines(-1);
    row->SetGo();
    row->OnPress([this] { this->context().open(Route{kApplications}); });
    applications->Add(*row);
    head().AddBlock(*search_);
    head().AddBlock(read());
    none_ = head().AddNote({});
    none_->set_visible(false);
    list().onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtStart(at); }); };
    list().MakeCards([this](Row& row, const Site& site) { DrawSite(row, site); },
                     [](const Site& site) -> Glib::ustring {
                       return site.section_id == urnet::SidecarConnectedAppsPaying
                                  ? T_("connected_apps_paying", "Paid from your data balance")
                                  : T_("connected_apps_sign_in_only", "Sign-in only");
                     });

    inner().AddCard(site_);
    inner().AddCard(acts_);
    KeepTitleEnd();
    // the sites are the account's, also where `ur` isn't running
    OpenByApi(
        [](const urnet::Api& api) { return urnet::newSidecarConnectedAppsViewController(api); });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    ShowRows(snapshot, WordsFor(snapshot));
    search_->set_visible(snapshot && snapshot->size_id != urnet::SidecarSizeSmall);
    const std::string query = snapshot ? snapshot->query : "";
    const bool none = !query.empty() && (!snapshot->list || snapshot->list->count == 0);
    none_->set_visible(none);
    if (none)
      none_->set_text(Format(T_("search_none_found", "Nothing matches “{}”."), InSentence(query)));
    if (snapshot && snapshot->site) {
      ShowSite(*snapshot->site, snapshot->change.has_value());
    } else {
      CloseInner();
      // a site that was forgotten, here or on another device, takes its page with it
      if (snapshot && !snapshot->site_key.empty() && snapshot->read &&
          snapshot->read->state != urnet::SidecarReadLoading) {
        Act([](const Controller& c) { c.closeSite(); });
      }
    }
    ShowChange(snapshot ? snapshot->change : std::nullopt);
  }

 private:
  void DrawSite(Row& row, const Site& site) {
    row.SetTitle(Name(site.address));
    // the end of a long address says whose it is
    row.ShowWhole();
    row.SetNote(SignIn(site));
    // the charge, in short; its page and a screen reader say of what and of which month
    if (site.paying && site.has_usage) {
      row.SetGo(StoredSize(site.byte_count), Usage(site));
    } else {
      row.SetGo();
    }
    row.SetSelected(site.key == openKey());
    row.OnPress([this, key = site.key] { Act([key](const Controller& c) { c.openSite(key); }); });
  }

  void ShowSite(const Site& site, bool asked) {
    const std::string payment = Payment(site);
    std::vector<std::string> facts = {"address"};
    if (!payment.empty()) facts.push_back("payment");
    site_.Show(facts, [&](Row& row, size_t index) {
      row.ShowWhole();
      row.SetNoteLines(-1);
      // the page's name is cut where it is long, and this one never
      row.SetTitle(index == 0 ? Name(site.address)
                              : T_("connected_apps_paying", "Paid from your data balance"));
      row.SetNote(index == 0 ? SignIn(site) : payment);
    });
    std::vector<std::string> acts;
    if (site.can_revoke) acts.push_back(urnet::SidecarConnectedAppsRevoke);
    if (site.can_forget) acts.push_back(urnet::SidecarConnectedAppsForget);
    acts_.Show(acts, [&](Row& row, size_t index) {
      row.SetTitle(ActWords(acts[index]));
      row.SetNote(EffectWords(acts[index]));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetGo();
      row.set_sensitive(!asked);
      row.OnPress(
          [this, act = acts[index]] { Act([act](const Controller& c) { c.openChange(act); }); });
    });
    OpenInner(site.key, Name(site.address),
              [this] { Act([](const Controller& c) { c.closeSite(); }); });
  }

  // Taking something back is asked first and sent once. One that was closed while it
  // was sent comes back where it isn't known whether it was done.
  void ShowChange(const std::optional<Change>& change) {
    if (!change || change->state_id == urnet::SidecarConnectedAppsDone) {
      if (change) Close(change->id);
      question_.reset();
      asked_.clear();
      return;
    }
    const int64_t id = change->id;
    const bool unconfirmed = change->state_id == urnet::SidecarConnectedAppsUnconfirmed;
    const std::string asks = std::to_string(id) + (unconfirmed ? "?" : "");
    if (asked_ != asks) {
      asked_ = asks;
      question_ =
          std::make_unique<LiveSheet>(*this, Name(change->address), [this, id] { Close(id); });
      if (unconfirmed) {
        // the list is read again, and nothing is sent again
        question_->column().append(
            *MakeParagraph(T_("connected_apps_unconfirmed", "Couldn’t confirm the change")));
        question_->SetFoot(*MakeButton(ButtonKind::Primary,
                                       {T_("close", "Close"), [this] { question_->close(); }}));
      } else {
        question_->column().append(*MakeParagraph(EffectWords(change->act_id)));
        question_->SetFoot({ActWords(change->act_id),
                            [this, id] { Act([id](const Controller& c) { c.confirmChange(id); }); },
                            true});
      }
      question_->present();
    }
    if (!unconfirmed) {
      SetButtonBusy(*question_->primary(), change->state_id == urnet::SidecarConnectedAppsWorking);
    }
  }
  void Close(int64_t id) {
    Act([id](const Controller& c) { c.closeChange(id); });
  }

  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Label* none_ = nullptr;
  KeyedGroup site_;
  KeyedGroup acts_;
  std::string asked_;  // what `question_` asks, "" for nothing
  std::unique_ptr<LiveSheet> question_;
};

#ifdef UR_DEVELOPER_SHELL
Site SampleSite(int64_t number, const std::string& address, const std::string& device,
                int64_t byteCount) {
  Site site;
  site.key = "https://" + address;
  site.version = number;
  site.address = address;
  site.device_name = device;
  site.signed_in_millis = 1'766'000'000'000 - number * 86'400'000;
  site.can_forget = true;
  site.paying = site.has_usage = site.can_revoke = 0 < byteCount;
  site.section_id =
      site.paying ? urnet::SidecarConnectedAppsPaying : urnet::SidecarConnectedAppsSignIns;
  site.byte_count = byteCount;
  site.usage_year = 2025;
  site.usage_month = 12;
  return site;
}

Snapshot SampleOf(urnet::SidecarConnectedAppRowList sites) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>(sites.empty() ? "empty" : "content");
  snapshot.size_id = sites.size() < 13 ? urnet::SidecarSizeSmall : "medium";
  snapshot.site_count = static_cast<int64_t>(sites.size());
  SampleRows(snapshot.list, snapshot.rows, std::move(sites));
  return snapshot;
}

Snapshot Sample() {
  return SampleOf(
      {SampleSite(1, "video.example.com", "Pixel 9", 12'400'000'000),
       SampleSite(2, "files.example.org:8443", "Work laptop", 310'000'000),
       SampleSite(3, "notes.example.net", "Pixel 9", 0),
       SampleSite(4, "a-longer-name-that-does-not-fit-on-one-line-of-a-narrow-page.example.com", "",
                  0)});
}

Snapshot SampleMany() {
  urnet::SidecarConnectedAppRowList sites;
  for (int64_t i = 0; i < 40; ++i) {
    sites.push_back(SampleSite(i + 1, "site" + std::to_string(i + 1) + ".example.com",
                               i % 3 == 0 ? "Work laptop" : "Pixel 9",
                               i < 6 ? (i + 1) * 740'000'000 : 0));
  }
  return SampleOf(std::move(sites));
}

Snapshot SampleOpen(size_t index) {
  Snapshot snapshot = Sample();
  snapshot.site = snapshot.rows->at(index);
  snapshot.site_key = snapshot.site->key;
  return snapshot;
}

Snapshot SampleChange(const char* act, const char* state) {
  Snapshot snapshot = SampleOpen(0);
  Change change;
  change.id = 1;
  change.key = snapshot.site_key;
  change.address = snapshot.site->address;
  change.act_id = act;
  change.state_id = state;
  snapshot.change = change;
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<ConnectedAppsScreen>(sample)});
  };
  add("connected-apps", Sample());
  add("connected-apps-many", SampleMany());
  add("connected-apps-none", SampleOf({}));
  Snapshot none = SampleMany();
  none.query = "bank";
  SampleRows(none.list, none.rows, urnet::SidecarConnectedAppRowList{});
  add("connected-apps-no-match", none);
  add("connected-app", SampleOpen(0));
  add("connected-app-long", SampleOpen(3));
  Snapshot refreshing = SampleOpen(0);
  refreshing.site->refreshing = true;
  refreshing.site->can_revoke = false;
  add("connected-app-refreshing", refreshing);
  add("connected-app-revoke",
      SampleChange(urnet::SidecarConnectedAppsRevoke, urnet::SidecarConnectedAppsConfirm));
  add("connected-app-unconfirmed",
      SampleChange(urnet::SidecarConnectedAppsForget, urnet::SidecarConnectedAppsUnconfirmed));
  Snapshot other;
  other.read = SampleRead<urnet::SidecarReadState>("unavailable");
  other.read->error_id = urnet::SidecarConnectedAppsWrongNetwork;
  add("connected-apps-wrong-network", other);
}
#endif

}  // namespace

void AddConnectedApps(Areas& areas) {
  areas.AddScreen(kConnectedApps, MakesScreen<ConnectedAppsScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
