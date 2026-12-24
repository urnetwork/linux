// Waiting for approval (TM3): the devices that wait to be let in, and one of them with the
// number both devices show, which the person compares before they approve it. The same page
// lets in the person's own new device, from Other devices.
// SPDX-License-Identifier: MPL-2.0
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

using Controller = urnet::SidecarTeamWaitingViewController;
using Snapshot = urnet::SidecarTeamWaitingSnapshot;
using Device = urnet::SidecarTeamWaitingRow;
using Request = urnet::SidecarTeamWaitingRequest;

// Whose device it is: a person's own is called that where no address is known, never that
// the address is missing.
std::string DeviceName(const Device& device) {
  return device.mine && device.member_email.empty() ? T_("team_wait_own_device", "Your new device")
                                                    : PersonName(device.member_email);
}

// Who can approve a device this person can't, or what it waits for; "" where it is theirs
// to approve.
std::string WaitsFor(const std::string& reason) {
  if (reason == urnet::SidecarTeamWaitingOther)
    return T_("team_wait_other", "An Owner, Admin or IT admin has to approve this device.");
  if (reason == urnet::SidecarTeamWaitingSigned)
    return T_("other_device_pending", "Waiting for another admin");
  if (reason == urnet::SidecarTeamWaitingNoNumber)
    return T_("team_wait_no_number", "No safety number yet, so there’s nothing to compare.");
  if (reason == urnet::SidecarTeamWaitingGone)
    return T_("team_wait_gone", "This device is no longer waiting.");
  if (reason == urnet::SidecarTeamWaitingAdmitted)
    return T_("team_wait_admitted", "This device is already approved.");
  return TeamReason(reason);
}

std::string Facts(const Device& device, const std::string& reason) {
  return JoinFacts({device.mine && !device.member_email.empty() ? T_("team_people_you", "You") : "",
                    device.mine ? "" : PersonId(device.member_email, device.member_id),
                    1 < device.signatures_needed
                        ? std::string(T_("other_device_signatures", "Signatures required")) + " " +
                              CountText(device.signature_count) + "/" +
                              CountText(device.signatures_needed)
                        : std::string(),
                    reason});
}

// What the person's own device can read once it is approved, "" for a colleague's.
std::string Reads(const std::string& id) {
  if (id == urnet::SidecarTeamDeviceReadsAll)
    return T_("team_wait_reads_all",
              "Whoever has that device can then read your mail, passwords and bot sessions.");
  if (id == urnet::SidecarTeamDeviceReadsMailAndPasswords)
    return T_("team_wait_reads_mail",
              "Whoever has that device can then read your mail and passwords.");
  return {};
}

// Three lines of four groups, read left to right in every language and never in other
// digits: the person compares them with the ones on the device.
std::string NumberLines(const std::vector<std::string>& groups) {
  constexpr size_t kPerLine = 4;
  std::string lines;
  for (size_t i = 0; i < groups.size(); ++i) {
    if (i) lines += i % kPerLine ? " " : "\n";
    lines += groups[i];
  }
  return lines;
}

// One request on a page: whose device it is, the number, and what follows from it.
class RequestParts {
 public:
  explicit RequestParts(Column& column) {
    column.AddCard(device_);
    column.AddCard(warning_);
    waits_ = column.AddNote({});
    number_ = MakeParagraph({});
    number_->add_css_class("ur-sc-code");
    number_->set_direction(Gtk::TextDirection::LTR);
    number_->set_halign(Gtk::Align::START);
    column.AddBlock(*number_);
    question_ = MakeParagraph(T_("team_wait_question", "Does the new device show this number?"));
    column.AddBlock(*question_);
    person_ = column.AddNote(T_("team_wait_compare_person",
                                "Ask this person which number their new device shows. Approve "
                                "only if it’s the same."));
    reads_ = column.AddNote({});
    leave_ = column.AddNote(
        T_("team_wait_leave",
           "You can’t refuse a device yet. If you don’t know this one, leave it. It gets no "
           "access until someone approves it."));
  }

  // Null for none. `canRefuse` once the core has such an act.
  void Show(const Request* request, bool canRefuse) {
    const bool shown = request && request->row;
    const Device device = shown ? *request->row : Device{};
    const bool mismatch = shown && request->state_id == urnet::SidecarTeamStepMismatch;
    const bool offered = shown && device.reason_id.empty() && !mismatch;
    device_.Show(shown ? std::vector<std::string>{"device"} : std::vector<std::string>{},
                 [&](Row& row, size_t) {
                   row.SetTitle(DeviceName(device));
                   row.ShowWhole();
                   row.SetNote(Facts(device, {}));
                   row.SetValue(AgoText(device.raised_millis));
                 });
    warning_.Show(mismatch ? std::vector<std::string>{"warning"} : std::vector<std::string>{},
                  [](Row& row, size_t) {
                    row.SetTitle(T_("team_wait_no_match_warning",
                                    "Don’t approve it. Somebody else may be trying to get in."));
                    row.ShowWhole();
                    row.SetIcon(*MakeStatus(Dot::Caution, {}));
                  });
    Set(*waits_, mismatch ? std::string() : WaitsFor(device.reason_id));
    const std::string number =
        shown && !mismatch ? NumberLines(ValuesOf(request->safety_number)) : std::string();
    Set(*number_, number);
    urnw::kit::SetAccessibleLabel(
        *number_, std::string(T_("team_wait_number", "Safety number")) + " " + number);
    asked_ = offered
                 ? device.key + "\n" + DeviceName(device) + "\n" + number + "\n" + request->reads_id
                 : std::string();
    question_->set_visible(offered);
    // the number of a colleague's device is on a screen this person can't see
    person_->set_visible(offered && !device.mine);
    Set(*reads_, offered ? Reads(request->reads_id) : std::string());
    leave_->set_visible((offered || mismatch) && !canRefuse);
  }
  // What the person is asked about it, for Screen::SetFootRequest. "" where nothing is.
  const std::string& asked() const { return asked_; }

 private:
  static void Set(Gtk::Label& label, const std::string& text) {
    label.set_text(text);
    label.set_visible(!text.empty());
  }

  KeyedGroup device_;
  KeyedGroup warning_;
  Gtk::Label* waits_ = nullptr;
  Gtk::Label* number_ = nullptr;
  Gtk::Label* question_ = nullptr;
  Gtk::Label* person_ = nullptr;
  Gtk::Label* reads_ = nullptr;
  Gtk::Label* leave_ = nullptr;
  std::string asked_;
};

// The buttons of a request: "It matches" is the person's word that they compared, and
// approves, once the page was seen to its end. After "It doesn't match" nothing was
// refused, and the page only warns.
struct RequestActs {
  std::function<void()> approve;
  std::function<void()> mismatch;
  std::function<void()> leave;
};
std::vector<FootButton> RequestButtons(const Request* request, const RequestActs& acts) {
  if (!request || !request->row) return {};
  if (request->state_id == urnet::SidecarTeamStepMismatch)
    return {{ButtonKind::Primary, {T_("done", "Done"), acts.leave}}};
  if (!request->row->reason_id.empty()) return {};
  Action approve{T_("team_wait_matches", "It matches. Approve"), acts.approve, false,
                 request->can_approve};
  approve.approves = true;
  return {
      {ButtonKind::Secondary,
       {T_("team_wait_no_match", "It doesn’t match"), acts.mismatch, false, request->can_approve}},
      {ButtonKind::Primary, approve, request->state_id == urnet::SidecarTeamStepSending}};
}

class TeamWaitingScreen : public ListScreen<Controller, Snapshot, Device> {
 public:
  explicit TeamWaitingScreen(const ScreenContext& context)
      : ListScreen(context, T_("waiting_for_approval", "Waiting for approval")), request_(inner()) {
    head().AddCard(approved_);
    head().AddBlock(read());
    list().onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };
    list().MakeCards([this](Row& row, const Device& device) {
      row.SetTitle(DeviceName(device));
      row.SetNote(Facts(device, WaitsFor(device.reason_id)));
      row.SetNoteLines(-1);
      row.SetGo(AgoText(device.raised_millis));
      row.SetSelected(device.key == openKey());
      row.OnPress(
          [this, key = device.key] { Act([key](const Controller& c) { c.openRequest(key); }); });
    });
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openTeamWaitingViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    ShowRows(snapshot, TeamReadWords(snapshot && snapshot->read ? snapshot->read->error_id : "",
                                     T_("team_wait_empty",
                                        "No device admissions were verified for this sign-in.")));
    ShowApproved(snapshot ? snapshot->approved_id : "");
    const Request* request = snapshot && snapshot->request ? &*snapshot->request : nullptr;
    request_.Show(request, snapshot && snapshot->refuse_reason_id.empty());
    SetFootRequest(request_.asked());
    // the request that is drawn: another one of the device has another id
    const int64_t id = request ? request->id : 0;
    const std::function<void()> leave = [this, id] {
      Act([id](const Controller& c) { c.closeRequest(id); });
    };
    if (request && request->row) {
      OpenInner(request->row->key, T_("waiting_for_approval", "Waiting for approval"), leave);
    } else {
      CloseInner();
    }
    ShowFoot(RequestButtons(
                 request,
                 {[this, id] { Act([id](const Controller& c) { c.approve(id); }); },
                  [this, id] { Act([id](const Controller& c) { c.sayMismatch(id); }); }, leave}),
             request ? RefusalText(request->error_id, request->error_message) : "");
  }

 private:
  // A card of its own: words alone would head the list of those who still wait.
  void ShowApproved(const std::string& id) {
    approved_.Show(id.empty() ? std::vector<std::string>{} : std::vector<std::string>{id},
                   [&id](Row& row, size_t) {
                     const bool waits = id == urnet::SidecarTeamApprovedSigned;
                     row.SetTitle(waits ? T_("other_device_pending", "Waiting for another admin")
                                        : T_("bot_run_approved", "Approved"));
                     row.ShowWhole();
                     row.SetNoteLines(-1);
                     row.SetNote(id == urnet::SidecarTeamApprovedColleague
                                     ? T_("team_wait_confirm_own",
                                          "Each person confirms the new device on one of their own "
                                          "before it can read their personal projects.")
                                     : "");
                     row.SetIcon(*MakeStatus(waits ? Dot::Waiting : Dot::Good, {}));
                   });
  }

  KeyedGroup approved_;
  RequestParts request_;
};

// The person's own new device, by its approval. The controller forgets the device with
// each stop, so a number is compared while it shows, and is asked for again after it.
class DeviceApprovalScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit DeviceApprovalScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("waiting_for_approval", "Waiting for approval")),
        request_(column()) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    const std::string& device = route().argument;
    const size_t slash = device.find('/');
    const std::string approval = device.substr(0, slash);
    const std::string sidecar = slash == std::string::npos ? "" : device.substr(slash + 1);
    Open([](const urnet::Sidecar& sidecar,
            const urnet::Api& api) { return sidecar.openTeamWaitingViewController(api); },
         [approval, sidecar](const Controller& c) { c.openDevice(approval, sidecar); });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const Request* request = snapshot && snapshot->request ? &*snapshot->request : nullptr;
    ReadView view = UnavailableView({});
    if (request) {
      view.body = ReadBody::Content;
    } else if (snapshot) {
      // before the device is asked for there is nothing to say of it yet
      view = snapshot->opening ? ReadViewOf(*snapshot->opening, TeamReadWords(snapshot->opening),
                                            UnavailableLine({}), LockedLine())
                               : ReadView{};
    }
    read_.Show(view);
    request_.Show(request, snapshot && snapshot->refuse_reason_id.empty());
    SetFootRequest(request_.asked());
    const auto leave = [this] {
      if (!left_) context().back();
      left_ = true;
    };
    const int64_t id = request ? request->id : 0;
    ShowFoot(RequestButtons(
                 request,
                 {[this, id] { Act([id](const Controller& c) { c.approve(id); }); },
                  [this, id] { Act([id](const Controller& c) { c.sayMismatch(id); }); }, leave}),
             request ? RefusalText(request->error_id, request->error_message) : "");
    if (snapshot && !snapshot->approved_id.empty()) {
      // not within the drawing of the page that goes
      Glib::signal_idle().connect_once(sigc::track_object(leave, *this));
    }
  }

 private:
  HeadRead read_;
  RequestParts request_;
  bool left_ = false;
};

#ifdef UR_DEVELOPER_SHELL
Device SampleDevice(const char* key, const char* email, bool mine, const char* reason = "") {
  Device device;
  device.key = key;
  device.member_id = "4be81c70-88f1-7a4f-9d10-2f6c1b7e0004";
  device.member_email = email;
  device.mine = mine;
  device.raised_millis = 1'766'000'000'000;
  device.reason_id = reason;
  return device;
}

Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.refuse_reason_id = urnet::SidecarViewNotBuilt;
  urnet::SidecarTeamWaitingRowList devices = {
      SampleDevice("1", "sam@northwind.example", true),
      SampleDevice("2", "dana@northwind.example", false),
      SampleDevice("3", "", false, urnet::SidecarTeamWaitingOther),
      SampleDevice("4", "lee@northwind.example", false, urnet::SidecarTeamWaitingSigned)};
  devices[3].signature_count = 1;
  devices[3].signatures_needed = 2;
  SampleRows(snapshot.list, snapshot.rows, std::move(devices));
  return snapshot;
}

Snapshot SampleRequest(size_t index, const char* step = urnet::SidecarTeamStepConfirm) {
  Snapshot snapshot = Sample();
  snapshot.request = Request{};
  Request& request = *snapshot.request;
  request.id = 1;
  request.row = snapshot.rows->at(index);
  request.state_id = step;
  request.can_approve = request.row->reason_id.empty();
  request.safety_number = {"48213", "90675", "11820", "64902", "37518", "20946",
                           "85163", "72094", "56381", "03927", "61450", "98276"};
  if (request.row->mine) request.reads_id = urnet::SidecarTeamDeviceReadsMailAndPasswords;
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<TeamWaitingScreen>(sample)});
  };
  add("team-waiting", Sample());
  Snapshot approved = Sample();
  approved.approved_id = urnet::SidecarTeamApprovedColleague;
  add("team-waiting-approved", approved);
  add("team-request", SampleRequest(1));
  add("team-request-own", SampleRequest(0));
  add("team-request-other", SampleRequest(2));
  add("team-request-mismatch", SampleRequest(1, urnet::SidecarTeamStepMismatch));
  areas.AddPreview("device-approval",
                   {Section::Account, {}, MakesSample<DeviceApprovalScreen>(SampleRequest(0))});
}
#endif

}  // namespace

void AddTeamWaiting(Areas& areas) {
  areas.AddScreen(kTeamWaiting, MakesScreen<TeamWaitingScreen>());
  areas.AddScreen(kDeviceApproval, MakesScreen<DeviceApprovalScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
