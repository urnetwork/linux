// The Team's own domains (TM9): each with whether the network holds it, and on its page
// the records to copy to where it was bought. A domain's mail records are Burner's page.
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

using Controller = urnet::SidecarTeamDomainsViewController;
using Snapshot = urnet::SidecarTeamDomainsSnapshot;
using Domain = urnet::SidecarTeamDomainRow;
using Record = urnet::SidecarTeamDomainRecord;
using Form = urnet::SidecarTeamDomainForm;
using DomainAct = urnet::SidecarTeamDomainAct;

// a domain's mail (TM10, TM11)
constexpr const char* kMailRecords = "B21";

std::string StateWords(const Domain& domain) {
  if (domain.state_id == urnet::SidecarTeamDomainVerified)
    return T_("burner_cleanup_verified", "Verified");
  if (domain.state_id == urnet::SidecarTeamDomainFailing)
    return Format(T_("team_domain_failing", "DNS records missing. Dropped {}."),
                  DayText(domain.drop_millis));
  if (domain.state_id == urnet::SidecarTeamDomainMissing)
    return T_("team_domain_missing", "DNS records not found yet");
  return T_("team_people_pending", "Pending");
}

std::string UseWords(const std::string& id) {
  if (id == urnet::SidecarTeamRecordOwnership)
    return T_("team_record_ownership", "Proves you own it");
  if (id == urnet::SidecarTeamRecordMailZone)
    return T_("team_mail_way", "Mail signing records");
  if (id == urnet::SidecarTeamRecordCertificate)
    return T_("team_record_certificate", "Certificate");
  return T_("team_record_mail", "Mail");
}

class TeamDomainsScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit TeamDomainsScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("team_custom_domain", "Custom domain")),
        form_(*this),
        removal_(*this) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    column().AddCard(domains_);
    verifiedOnly_ =
        column().AddNote(T_("team_domains_verified_only", "Only verified domains are shown here."));

    inner().AddCard(ownership_);
    inner().AddCard(records_);
    unread_ =
        inner().AddNote(T_("team_domain_records_unread", "Its DNS records couldn’t be read."));
    wayTitle_ = inner().AddTitle(T_("team_mail_way", "Mail signing records"));
    inner().AddCard(ways_);
    zoneSet_ = inner().AddNote(
        T_("team_mail_zone_set", "Your domain points to our name servers"));
    inner().AddCard(mail_);
    inner().AddCard(remove_);
    KeepTitleEnd();
    open_ = route().argument;
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamDomainsViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadWords words =
        TeamReadWords(snapshot && snapshot->read ? snapshot->read->error_id : "",
                      T_("compute_breakdown_empty", "Nothing to show."));
    const ReadView view = ReadViewFor(snapshot, words);
    read_.Show(view);
    const bool shown = snapshot && view.body == ReadBody::Content;
    shown_ = shown ? ValuesOf(snapshot->domains) : std::vector<Domain>{};
    check_ = snapshot ? snapshot->check : std::nullopt;
    mayChange_ = snapshot && snapshot->change_reason_id.empty();
    DrawDomains();
    verifiedOnly_->set_visible(shown && !snapshot->whole);
    std::vector<FootButton> foot;
    if (snapshot && snapshot->change_reason_id != urnet::SidecarTeamNotRole)
      foot.push_back({ButtonKind::Primary,
                      {T_("team_domain_add", "Add a domain"),
                       [this] { Act([](const Controller& c) { c.openAdd(); }); }, false,
                       mayChange_ && !snapshot->full}});
    ShowFoot(foot, foot.empty() ? std::string() : TeamReason(snapshot->change_reason_id));
    ShowForm(snapshot ? snapshot->form : std::nullopt);
    ShowRemoval(snapshot ? snapshot->removal : std::nullopt);
  }

  void OnInner() override { DrawRows(); }

 private:
  void DrawDomains() {
    DrawRows();
    // a list that no longer has it: removed here, or by someone else
    for (const Domain& domain : shown_) {
      if (domain.domain != open_) continue;
      ShowDomain(domain);
      return;
    }
    if (open_.empty()) return;
    open_.clear();
    CloseInner();
  }

  void DrawRows() {
    std::vector<std::string> keys;
    for (const Domain& domain : shown_) keys.push_back(domain.domain);
    domains_.Show(keys, [&](Row& row, size_t i) {
      row.SetTitle(Outside(shown_[i].domain));
      row.SetNote(StateWords(shown_[i]));
      row.SetNoteLines(-1);
      row.SetGo();
      row.SetSelected(keys[i] == openKey());
      row.OnPress([this, key = keys[i]] {
        open_ = key;
        DrawDomains();
      });
    });
  }

  void ShowDomain(const Domain& domain) {
    const bool verified = domain.state_id == urnet::SidecarTeamDomainVerified;
    const bool checked = check_ && check_->domain == domain.domain;
    ownership_.Show({"ownership"}, [&](Row& row, size_t) {
      row.SetTitle(StateWords(domain));
      row.ShowWhole();
      row.SetNoteLines(-1);
      std::string note = checked ? RefusalText(check_->error_id, check_->error_message) : "";
      if (note.empty() && 0 < domain.check_millis)
        note = Format(T_("burner_records_checked", "Checked {}"), AgoText(domain.check_millis));
      const bool checking = checked && check_->state_id == urnet::SidecarTeamStepSending;
      if (checking) note = T_("burner_check_checking", "Checking…");
      row.SetNote(note);
      if (mayChange_) {
        row.SetAction({T_("burner_records_check", "Check now"),
                       [this, name = domain.domain] {
                         Act([name](const Controller& c) { c.checkNow(name); });
                       },
                       false, !checking});
      }
      row.SetBusy(checking);
    });
    DrawMailWay(domain);
    const auto& records = ValuesOf(domain.records);
    std::vector<std::string> keys;
    for (const Record& record : records)
      keys.push_back(record.type + " " + record.name + " " + record.value);
    records_.Show(keys, [&](Row& row, size_t i) {
      ShowCopyRow(row, UseWords(records[i].use_id), records[i].value,
                  records[i].type + " " + records[i].name, false);
    });
    unread_->set_visible(domain.records_unread);
    mail_.Show(
        mayChange_ && verified ? std::vector<std::string>{"mail"} : std::vector<std::string>{},
        [&](Row& row, size_t) {
          row.SetTitle(T_("burner_records_title", "Mail records"));
          row.SetGo();
          row.OnPress([this, name = domain.domain] { context().open(Route{kMailRecords, name}); });
        });
    remove_.Show(mayChange_ ? std::vector<std::string>{"remove"} : std::vector<std::string>{},
                 [&](Row& row, size_t) {
                   row.SetTitle(T_("remove", "Remove"));
                   row.SetGo();
                   row.OnPress([this, name = domain.domain] {
                     Act([name](const Controller& c) { c.openRemoval(name); });
                   });
                 });
    OpenInner(domain.domain, Outside(domain.domain), [this] {
      open_.clear();
      CloseInner();
    });
  }

  // Records for the names that sign the Team's mail: one for each, or a zone handed over once.
  void DrawMailWay(const Domain& domain) {
    std::vector<std::string> ways;
    for (const std::string& way : ValuesOf(domain.mail_way_ids)) {
      if (way == urnet::SidecarTeamMailZone || way == urnet::SidecarTeamMailNames)
        ways.push_back(way);
    }
    wayTitle_->set_visible(!ways.empty());
    ways_.Show(ways, [&](Row& row, size_t i) {
      const bool zone = ways[i] == urnet::SidecarTeamMailZone;
      row.SetTitle(zone ? T_("team_mail_way_zone", "One time")
                        : T_("team_mail_way_names", "One by one"));
      row.SetNoteLines(-1);
      row.SetNote(zone ? T_("team_mail_way_zone_note",
                            "Hand _domainkey of your domain to our name servers. We keep every "
                            "later key up to date.")
                       : T_("team_mail_way_names_note",
                            "Set a record for each key. When a key changes, you set a new "
                            "record."));
      row.SetChoice(ways[i] == domain.mail_way_id);
      row.OnPress([this, name = domain.domain, way = ways[i]] {
        Act([name, way](const Controller& c) { c.setMailWay(name, way); });
      });
    });
    zoneSet_->set_visible(!ways.empty() && domain.zone_set);
  }

  void ShowForm(const std::optional<Form>& form) {
    if (!form || form->state_id == urnet::SidecarTeamStepDone) {
      form_.Show(std::nullopt);
      return;
    }
    ActSheet::Face face;
    const int64_t id = face.id = form->id;
    face.title = T_("team_domain_add", "Add a domain");
    face.act =
        Action{T_("add", "Add"), [this, id] { Act([id](const Controller& c) { c.add(id); }); },
               false, form->can_send};
    face.busy = form->state_id == urnet::SidecarTeamStepSending;
    face.left = [this, id] { Act([id](const Controller& c) { c.closeAdd(id); }); };
    if (form_.Show(face)) {
      name_ = Gtk::make_managed<LineField>(T_("team_custom_domain", "Custom domain"),
                                           LineField::Kind::Address);
      name_->Fill(form->domain);
      name_->onEdit = [this, id](const std::string& text) {
        Act([id, text](const Controller& c) { c.setDomain(id, text); });
      };
      // an address is judged once the person has left the field
      name_->onLeave = [this, id] { Act([id](const Controller& c) { c.leaveDomain(id); }); };
      why_ = Gtk::make_managed<Why>();
      refused_ = Gtk::make_managed<Why>();
      Gtk::Box& words = form_.column();
      words.append(*name_);
      words.append(*MakeNote(
          T_("team_domain_add_note", "Next you add its DNS records where you bought the domain.")));
      words.append(*why_);
      words.append(*refused_);
    }
    name_->SetWrong(!form->domain_error_id.empty());
    name_->set_sensitive(!face.busy);
    why_->Show(TeamReason(form->send_reason_id));
    refused_->Show(RefusalText(form->error_id, form->error_message));
  }

  // Asked once before a domain goes; what is lost with it is said in full.
  void ShowRemoval(const std::optional<DomainAct>& removal) {
    if (!removal || removal->state_id == urnet::SidecarTeamStepDone) {
      removal_.Show(std::nullopt);
      return;
    }
    const bool failed = removal->state_id == urnet::SidecarTeamStepFailed;
    ActSheet::Face face;
    const int64_t id = face.id = removal->id;
    face.phase = failed ? "failed" : "confirm";
    face.title =
        Format(T_("models_remove_title", "Remove {}?"), InSentence(Outside(removal->domain)));
    if (!failed) {
      face.act =
          Action{T_("remove", "Remove"),
                 [this, id] { Act([id](const Controller& c) { c.confirmRemoval(id); }); }, true};
      face.busy = removal->state_id == urnet::SidecarTeamStepSending;
    }
    face.left = [this, id] { Act([id](const Controller& c) { c.cancelRemoval(id); }); };
    if (!removal_.Show(face)) return;
    removal_.column().append(*MakeParagraph(
        failed ? RefusalText(removal->error_id, removal->error_message)
               : T_("team_domain_remove_effect",
                    "Everything that uses this domain stops working, such as sites, mail and "
                    "sign-in through it.")));
  }

  HeadRead read_;
  KeyedGroup domains_;
  Gtk::Label* verifiedOnly_ = nullptr;
  KeyedGroup ownership_;
  KeyedGroup records_;
  Gtk::Label* unread_ = nullptr;
  Gtk::Label* wayTitle_ = nullptr;
  KeyedGroup ways_;
  Gtk::Label* zoneSet_ = nullptr;
  KeyedGroup mail_;
  KeyedGroup remove_;
  ActSheet form_;
  ActSheet removal_;
  // in form_, while it asks
  LineField* name_ = nullptr;
  Why* why_ = nullptr;
  Why* refused_ = nullptr;
  std::vector<Domain> shown_;
  std::optional<DomainAct> check_;
  bool mayChange_ = false;
  std::string open_;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.whole = true;
  snapshot.domains.emplace();
  const auto add = [&snapshot](const char* name, const char* state) {
    Domain domain;
    domain.domain = name;
    domain.state_id = state;
    domain.check_millis = 1'766'000'000'000;
    domain.drop_millis = 1'766'900'000'000;
    domain.records.emplace();
    const auto record = [&domain](const char* use, const char* type, const std::string& at,
                                  const char* value) {
      Record made;
      made.use_id = use;
      made.type = type;
      made.name = at;
      made.value = value;
      domain.records->push_back(made);
    };
    record(urnet::SidecarTeamRecordOwnership, "TXT", "_urnetwork." + domain.domain,
           "ur-verify=2f6c1b7e88f17a4f");
    record(urnet::SidecarTeamRecordCertificate, "CNAME", "_acme-challenge." + domain.domain,
           "2f6c1b7e.example.com");
    if (domain.state_id == urnet::SidecarTeamDomainVerified) {
      domain.mail_way_ids =
          urnet::StringList{urnet::SidecarTeamMailZone, urnet::SidecarTeamMailNames};
      domain.mail_way_id = urnet::SidecarTeamMailZone;
      domain.zone_set = true;
      record(urnet::SidecarTeamRecordMailZone, "NS", "_domainkey." + domain.domain,
             "ns1.example.com");
    }
    snapshot.domains->push_back(domain);
  };
  add("northwind.example", urnet::SidecarTeamDomainVerified);
  add("mail.a-longer-name-for-the-second-domain.northwind.example",
      urnet::SidecarTeamDomainFailing);
  add("new.example", urnet::SidecarTeamDomainMissing);
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamDomainsScreen>(sample)});
  };
  add("team-domains", Sample());
  areas.AddPreview("team-domain", {Section::Account,
                                   {},
                                   MakesSample<TeamDomainsScreen>(Sample()),
                                   {},
                                   {Route{kTeamDomains, "northwind.example"}}});
  // a person's own network: the list may be short, and all of it can be changed
  Snapshot own = Sample();
  own.whole = false;
  own.domains->erase(own.domains->begin() + 1);
  add("own-domains", own);
  Snapshot adds = Sample();
  adds.form = Form{};
  adds.form->id = 1;
  adds.form->state_id = urnet::SidecarTeamStepEdit;
  add("team-domain-add", adds);
  Snapshot removes = Sample();
  removes.removal = DomainAct{};
  removes.removal->id = 1;
  removes.removal->domain = "northwind.example";
  removes.removal->state_id = urnet::SidecarTeamStepConfirm;
  add("team-domain-remove", removes);
}
#endif

}  // namespace

void AddTeamDomains(Areas& areas) {
  areas.AddScreen(kTeamDomains, MakesScreen<TeamDomainsScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
