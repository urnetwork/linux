// Disclosures: what each service could expose, the person's own and, for who may
// give them, the network's. Which there are and in what order is the sdk's.
// SPDX-License-Identifier: MPL-2.0
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/settings/DisclosureView.hpp"
#include "sidecar/settings/Settings.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = urnet::SidecarDisclosuresViewController;
using Snapshot = urnet::SidecarDisclosuresSnapshot;
using Service = urnet::SidecarDisclosureRow;
using Detail = urnet::SidecarDisclosureDetail;

std::string Notice(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarDisclosuresNoticeChanged)
    return T_("disclosures_changed", "The text changed. Read it again before you acknowledge it.");
  if (id == urnet::SidecarDisclosuresNoticeRefused)
    return T_("disclosures_refused", "The acknowledgment wasn’t accepted from this device.");
  return T_("disclosures_check",
            "The acknowledgment may have been saved. Check its status before you try again.");
}

// "" for a service that asks for no acknowledgment.
std::string Standing(const std::string& id) {
  if (id == urnet::SidecarDisclosureAsksNothing) return {};
  if (id == urnet::SidecarDisclosureAcknowledged)
    return T_("disclosures_acknowledged", "Acknowledged");
  if (id == urnet::SidecarDisclosureEarlier)
    return T_("settings_disclosure_previous", "Previous acknowledgment still applies");
  if (id == urnet::SidecarDisclosureNeeded)
    return T_("settings_disclosure_unacknowledged", "Current version needs acknowledgment");
  return T_("disclosures_standing_unknown", "Couldn’t check");
}

Glib::ustring GroupTitle(const Service& service) {
  return service.group_id == urnet::SidecarDisclosureGroupNetwork
             ? T_("your_network", "Your network")
             : T_("disclosures_yours", "For you");
}

class DisclosuresScreen : public ListScreen<Controller, Snapshot, Service> {
 public:
  explicit DisclosuresScreen(const ScreenContext& context)
      : ListScreen(context, T_("disclosures_title", "Disclosures")) {
    head().AddCard(notice_);
    partial_ = head().AddNote(
        T_("disclosures_network_failed", "Couldn’t load the network’s disclosures."));
    partial_->set_visible(false);
    head().AddBlock(read());
    list().MakeCards([this](Row& row, const Service& service) { DrawService(row, service); },
                     GroupTitle);
    inner().AddCard(innerNotice_);
    inner().AddCard(standing_);
    inner().AddBlock(text_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openDisclosuresViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    if (!opening_.empty() && snapshot && snapshot->read && snapshot->read->state == "content") {
      Act([id = opening_](const Controller& c) { c.openDisclosure(id); });
      opening_.clear();
    }
    ShowRows(snapshot, {T_("disclosures_empty", "No disclosures."),
                        T_("disclosures_failed", "Couldn’t load disclosures.")});
    // the network's group shows only for a person who may give it
    partial_->set_visible(snapshot && snapshot->network_read &&
                          snapshot->network_read->state == "failed");
    const std::string notice = snapshot ? Notice(snapshot->notice_id) : "";
    const Action dismiss{T_("dismiss", "Dismiss"),
                         [this] { Act([](const Controller& c) { c.dismissNotice(); }); }};
    notice_.Show(notice, dismiss);
    if (!snapshot || !snapshot->detail || !snapshot->detail->text) {
      ShowFoot({});
      SetFootRequest({});
      CloseInner();
      return;
    }
    innerNotice_.Show(notice, dismiss);
    ShowDetail(*snapshot->detail);
  }

 private:
  // A service, what it could expose in its one line, and a chip only where the
  // person has something to read.
  void DrawService(Row& row, const Service& service) {
    const bool needed = service.standing_id == urnet::SidecarDisclosureNeeded;
    const std::string updated =
        service.changed ? T_("settings_disclosure_changed", "Updated text") : "";
    const bool hasSubject = !DisclosureSubject(service.disclosure_id).empty();
    const bool bySentence = GoesBySentence(service.disclosure_id, service.label_text);
    row.SetTitle(DisclosureTitle(service.disclosure_id, service.label_text, service.summary));
    if (bySentence) {
      row.ShowWhole();
    } else {
      row.SetTitleLines(1);
    }
    row.SetNote(JoinFacts({hasSubject ? service.label_text : "", bySentence ? "" : service.summary,
                           needed ? updated : ""}));
    if (needed) {
      row.SetChip(T_("disclosures_to_read", "To read"), Tone::Caution);
    } else if (!updated.empty()) {
      row.SetChip(updated, Tone::Neutral);
    } else {
      row.SetGo();
    }
    row.SetSelected(service.key == openKey());
    row.OnPress([this, key = service.key] { Act([key](const Controller& c) { c.open(key); }); });
  }

  void ShowDetail(const Detail& detail) {
    FactsCard::Facts facts;
    const std::string standing = Standing(detail.standing_id);
    if (!standing.empty()) facts.emplace_back(T_("disclosures_standing", "Status"), standing);
    if (detail.acknowledged_at_millis) {
      facts.emplace_back(T_("disclosures_acknowledged_at", "Acknowledged"),
                         AgoText(detail.acknowledged_at_millis));
    }
    if (!detail.acknowledged_device_name.empty()) {
      facts.emplace_back(T_("device", "Device"),
                         SanitizeExternalDisplayText(detail.acknowledged_device_name));
    }
    standing_.Show(facts);
    const bool bySentence = GoesBySentence(detail.text->id, detail.text->label_text);
    text_.Show(*detail.text, bySentence);

    const bool network = detail.group_id == urnet::SidecarDisclosureGroupNetwork;
    if (detail.can_acknowledge || detail.acknowledging) {
      const std::string act = network
                                  ? T_("network_disclosures_ack", "Acknowledge for this network")
                                  : T_("bot_run_understand", "I understand");
      // the version goes with it, so it is of the words the person read
      const auto acknowledge = [this, version = detail.version] {
        Act([version](const Controller& c) { c.acknowledge(version); });
      };
      const auto ask = [this, act, acknowledge] {
        Confirm(*this,
                {T_("disclosures_network_confirm", "Acknowledge for the whole network?"),
                 T_("disclosures_network_effect",
                    "It is recorded under your name in the network’s log and stands for everyone "
                    "in it."),
                 act},
                acknowledge);
      };
      ShowFoot({{ButtonKind::Primary,
                 {act,
                  network ? std::function<void()>(ask) : std::function<void()>(acknowledge),
                  false,
                  detail.can_acknowledge,
                  {},
                  true},
                 detail.acknowledging}});
      SetFootRequest(text_.Words());
    } else {
      ShowFoot({});
      SetFootRequest({});
    }
    ShowTitleWhole(bySentence);
    OpenInner(detail.key,
              DisclosureTitle(detail.text->id, detail.text->label_text, detail.text->summary),
              [this] { Act([](const Controller& c) { c.closeDetail(); }); });
  }

  // opened at one of them, from what asks for it to be read
  std::string opening_ = route().screen == "disclosures" ? route().argument : std::string();
  MessageCard notice_;
  Gtk::Label* partial_ = nullptr;
  MessageCard innerNotice_;
  FactsCard standing_;
  DisclosureView text_;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  urnet::SidecarDisclosureRowList rows;
  const auto add = [&rows](const char* key, const char* group, const char* label,
                           const char* summary, const char* standing, bool changed) {
    Service service;
    service.key = key;
    service.group_id = group;
    service.disclosure_id = key;
    service.label_text = label;
    service.summary = summary;
    service.standing_id = standing;
    service.changed = changed;
    rows.push_back(service);
  };
  add("support:urnetwork", "person", "", "What you send is read by URnetwork's support.",
      "acknowledged", false);
  add("search:brave", "person", "Brave",
      "The search provider sees what an agent searches for.", "needed", false);
  add("search:parallel", "person", "Parallel",
      "The search provider sees what an agent searches for.", "needed", true);
  add("inference:sample", "person", "No TEE", "A model provider sees the conversation.",
      "acknowledged", true);
  add("later:sample", "person", "",
      "A service this version doesn't know sees what an agent sends to it.", "needed", false);
  add("mail", urnet::SidecarDisclosureGroupNetwork, "Mail",
      "Mail servers on the way see who writes to whom.", "needed", false);
  SampleRows(snapshot.list, snapshot.rows, std::move(rows));
  return snapshot;
}
#endif

}  // namespace

void AddDisclosures(Areas& areas) {
  areas.AddScreen("disclosures", MakesScreen<DisclosuresScreen>());
#ifdef UR_DEVELOPER_SHELL
  areas.AddPreview("disclosures", {Section::Account, {}, MakesSample<DisclosuresScreen>(Sample())});
  Snapshot open = Sample();
  open.detail = Detail{};
  open.detail->version = 2;
  open.detail->group_id = urnet::SidecarDisclosureGroupPerson;
  open.detail->standing_id = urnet::SidecarDisclosureNeeded;
  open.detail->can_acknowledge = true;
  open.detail->text = SampleDisclosure<urnet::SidecarDisclosureText>();
  areas.AddPreview("disclosure", {Section::Account, {}, MakesSample<DisclosuresScreen>(open)});
  open.detail->text->id = "later:sample";
  open.detail->text->label_text = "";
  areas.AddPreview("disclosure-later",
                   {Section::Account, {}, MakesSample<DisclosuresScreen>(open)});
#endif
}

}  // namespace urnw::sidecar::settings
