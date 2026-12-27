// The applications, such as an assistant, that the person let use their account or their
// network's sidecar at ur.io's consent page (A5): whose they are, what they may do, and the end
// of one. The list and what an end reaches are the sdk's. The name is the application's own
// word, so what the server tied it to stands with it.
// SPDX-License-Identifier: MPL-2.0
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarApplicationsViewController;
using Snapshot = urnet::SidecarApplicationsSnapshot;
using Application = urnet::SidecarApplicationRow;
using End = urnet::SidecarApplicationEnd;

std::string Name(const std::string& name) {
  const std::string shown = Outside(name);
  return shown.empty() ? std::string(T_("applications_unnamed", "An application")) : shown;
}

// Where approving it sent the person.
std::string GoesTo(const Application& application) {
  if (application.address_type_id == urnet::SidecarApplicationAddressLoopback)
    return T_("applications_from_computer", "A program on your computer");
  const std::string address = InSentence(Outside(application.address));
  if (address.empty()) return {};
  return application.address_type_id == urnet::SidecarApplicationAddressApp
             ? Format(T_("applications_from_app", "An app: {}"), address)
             : Format(T_("applications_from", "Goes to {}"), address);
}

// What it may do, by the consent page's own words. One that this version has no words for
// stands by its name.
std::string MayWords(const std::string& id) {
  if (id == "openid") return T_("site_consent_scope_openid", "Confirm your identity");
  if (id == "offline_access")
    return T_("site_consent_scope_offline_access", "Stay connected without asking you again");
  if (id == "mcp:read")
    return T_("site_consent_scope_mcp_read", "See the provider locations available on the network");
  if (id == "mcp:fetch")
    return T_("site_consent_scope_mcp_fetch",
              "Load pages from a location you choose, using your network's data. URnetwork's "
              "server loads each page for the agent and reads it and its cookies, so a site login "
              "carries across calls. This tool will be retired when Bot launches.");
  if (id == "mcp:enclave")
    return T_("site_consent_scope_mcp_enclave",
              "Start your network’s own MCP enclave, which you pay for while it runs");
  return Outside(id);
}

class ApplicationsScreen : public ListScreen<Controller, Snapshot, Application> {
 public:
  explicit ApplicationsScreen(const ScreenContext& context)
      : ListScreen(context, T_("applications_title", "Applications you allowed")) {
    search_ = MakeSearch(T_("applications_search", "Search applications"),
                         [this](const std::string& query) {
                           Act([query](const Controller& c) { c.setQuery(query); });
                         });
    search_->set_visible(false);
    head().AddBlock(*search_);
    head().AddBlock(read());
    none_ = head().AddNote(T_("applications_no_matches", "No matching applications."));
    none_->set_visible(false);
    list().onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtStart(at); }); };
    list().MakeCards([this](Row& row, const Application& application) {
      row.SetTitle(Name(application.name));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(JoinFacts({GoesTo(application),
                             application.own ? std::string() : Outside(application.email)}));
      row.SetGo();
      row.SetSelected(application.key == openKey());
      row.OnPress([this, key = application.key] {
        Act([key](const Controller& c) { c.openApplication(key); });
      });
    });

    inner().AddCard(facts_);
    ownName_ = inner().AddNote(
        T_("applications_own_name", "The application gave itself this name."));
    mayTitle_ = inner().AddTitle(T_("applications_may", "What it can do"));
    inner().AddCard(may_);
    inner().AddCard(acts_);
    KeepTitleEnd();
    // they are the account's, also where `ur` isn't running
    OpenByApi([](const urnet::Api& api) { return api.openSidecarApplicationsViewController(); });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    ShowRows(snapshot, {T_("applications_empty", "You haven’t allowed any applications."),
                        T_("applications_failed", "Couldn’t load the applications.")});
    search_->set_visible(snapshot && snapshot->size_id != urnet::SidecarSizeSmall);
    none_->set_visible(snapshot && !snapshot->query.empty() &&
                       (!snapshot->list || snapshot->list->count == 0));
    if (snapshot && snapshot->application) {
      ShowApplication(*snapshot->application, snapshot->end.has_value());
    } else {
      CloseInner();
      // one that was ended, here or elsewhere, takes its page with it
      if (snapshot && !snapshot->application_key.empty() && !snapshot->end && snapshot->read &&
          snapshot->read->state != urnet::SidecarReadLoading) {
        Act([](const Controller& c) { c.closeApplication(); });
      }
    }
    ShowEnd(snapshot ? snapshot->end : std::nullopt);
  }

 private:
  void ShowApplication(const Application& application, bool asked) {
    FactsCard::Facts facts;
    const auto add = [&facts](const char* title, const std::string& value) {
      if (!value.empty()) facts.push_back({title, value});
    };
    add(T_("name_label", "Name"), Name(application.name));
    add(T_("burner_address_label", "Address"), GoesTo(application));
    if (!application.own)
      add(T_("applications_allowed_by", "Allowed by"), Outside(application.email));
    if (0 < application.allowed_at_millis)
      add(T_("applications_allowed_when", "Allowed"), DayText(application.allowed_at_millis));
    if (0 < application.renewed_at_millis)
      add(T_("applications_renewed_when", "Last renewed its access"),
          DayText(application.renewed_at_millis));
    facts_.Show(facts);
    ownName_->set_visible(!application.verified);
    const std::vector<std::string> may = ValuesOf(application.scope_ids);
    mayTitle_->set_visible(!may.empty());
    may_.Show(may, [&may](Row& row, size_t index) {
      row.SetTitle(MayWords(may[index]));
      row.ShowWhole();
    });
    acts_.Show({"end"}, [&](Row& row, size_t) {
      row.SetTitle(T_("disconnect", "Disconnect"));
      row.SetDanger(true);
      row.SetGo();
      row.set_sensitive(!asked);
      row.OnPress([this] { Act([](const Controller& c) { c.openEnd(); }); });
    });
    OpenInner(application.key, Name(application.name),
              [this] { Act([](const Controller& c) { c.closeApplication(); }); });
  }

  // Asked first, and whose it is. What the end doesn't reach is said once it is done.
  void ShowEnd(const std::optional<End>& end) {
    if (!end) {
      end_.Show(std::nullopt);
      return;
    }
    const bool done = end->state_id == urnet::SidecarApplicationEndDone;
    const bool refused = end->state_id == urnet::SidecarApplicationEndNotAllowed;
    const bool unconfirmed = end->state_id == urnet::SidecarApplicationEndUnconfirmed;
    const auto& remaining = ValuesOf(end->remaining);
    ActSheet::Face face;
    const int64_t id = face.id = end->id;
    if (done && remaining.empty() && !end->mcp_enclave_remains) {
      // nothing is left to say of it
      end_.Show(std::nullopt);
      Act([id](const Controller& c) { c.closeEnd(id); });
      return;
    }
    face.phase = done || refused ? end->state_id : unconfirmed ? "again" : "ask";
    face.title = Format(T_("connections_disconnect_title", "Disconnect {}?"),
                        InSentence(Name(end->name)));
    if (done) face.title = Name(end->name);
    if (!done && !refused) {
      face.act = Action{unconfirmed ? T_("try_again", "Try again")
                                    : T_("disconnect", "Disconnect"),
                        [this, id] { Act([id](const Controller& c) { c.confirmEnd(id); }); }, true};
      face.busy = end->state_id == urnet::SidecarApplicationEndWorking;
    }
    face.left = [this, id] { Act([id](const Controller& c) { c.closeEnd(id); }); };
    if (!end_.Show(face)) return;
    Gtk::Box& words = end_.column();
    if (refused) {
      words.append(*MakeParagraph(
          T_("applications_end_not_allowed",
             "Only the Team’s Owners and Admins can disconnect what somebody else allowed.")));
      return;
    }
    if (done) {
      for (const auto& place : remaining)
        words.append(*MakeParagraph(
            Format(T_("applications_end_until", "It can still use {0} until {1}."),
                   InSentence(Outside(place.address)),
                   InSentence(LocalDateTime(place.until_millis / 1000)))));
      if (end->mcp_enclave_remains)
        words.append(*MakeParagraph(
            T_("applications_end_enclave",
               "It could start your network’s MCP enclave. If one is running, it keeps running "
               "and costs you until someone stops it.")));
      return;
    }
    if (unconfirmed)
      words.append(*MakeParagraph(
          T_("applications_end_unconfirmed",
             "The server didn’t confirm that it is disconnected. Try again.")));
    if (!end->address.empty()) words.append(*MakeCode(Outside(end->address)));
    words.append(*MakeParagraph(
        end->own || end->email.empty()
            ? std::string(T_("applications_end_body",
                             "It loses its access at once. To get it back it has to ask you "
                             "again."))
            : Format(T_("applications_end_body_other",
                        "It loses its access to {}’s account at once. To get it back it has to "
                        "ask them again."),
                     InSentence(Outside(end->email)))));
  }

  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Label* none_ = nullptr;
  FactsCard facts_;
  Gtk::Label* ownName_ = nullptr;
  Gtk::Label* mayTitle_ = nullptr;
  KeyedGroup may_;
  KeyedGroup acts_;
  ActSheet end_{*this};
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.size_id = urnet::SidecarSizeSmall;
  Application assistant;
  assistant.key = "1";
  assistant.version = 1;
  assistant.name = "Example Assistant";
  assistant.address = "assistant.example.com";
  assistant.address_type_id = urnet::SidecarApplicationAddressWeb;
  assistant.scope_ids = {"openid", "offline_access", "mcp:read", "mcp:enclave"};
  assistant.allowed_at_millis = 1'766'000'000'000;
  assistant.renewed_at_millis = 1'766'400'000'000;
  assistant.own = true;
  Application tool = assistant;
  tool.key = "2";
  tool.version = 2;
  tool.name = "";
  tool.address_type_id = urnet::SidecarApplicationAddressLoopback;
  tool.own = false;
  tool.email = "alex@northwind.example";
  snapshot.count = 2;
  SampleRows(snapshot.list, snapshot.rows, urnet::SidecarApplicationRowList{assistant, tool});
  return snapshot;
}

Snapshot SampleEnd(const char* state) {
  Snapshot snapshot = Sample();
  snapshot.application = snapshot.rows->front();
  snapshot.application_key = snapshot.application->key;
  End& end = snapshot.end.emplace();
  end.id = 1;
  end.key = snapshot.application_key;
  end.name = snapshot.application->name;
  end.address = snapshot.application->address;
  end.own = true;
  end.state_id = state;
  if (end.state_id == urnet::SidecarApplicationEndDone) {
    urnet::SidecarApplicationRemaining place;
    place.address = "mcp.example.com";
    place.until_millis = 1'766'500'000'000;
    end.remaining = urnet::SidecarApplicationRemainingList{place};
    end.mcp_enclave_remains = true;
  }
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<ApplicationsScreen>(sample)});
  };
  add("applications", Sample());
  Snapshot open = SampleEnd(urnet::SidecarApplicationEndConfirm);
  open.end.reset();
  add("application", open);
  for (const char* state :
       {urnet::SidecarApplicationEndConfirm, urnet::SidecarApplicationEndUnconfirmed,
        urnet::SidecarApplicationEndNotAllowed, urnet::SidecarApplicationEndDone})
    add(std::string("application-end-") + state, SampleEnd(state));
}
#endif

}  // namespace

void AddApplications(Areas& areas) {
  areas.AddScreen(kApplications, MakesScreen<ApplicationsScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
