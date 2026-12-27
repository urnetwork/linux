// Waiting for approval (TM3): the devices that wait to be let in, and one of them with the
// number both devices show, which the person compares before they approve it. The same page
// lets in the person's own new device, from Other devices.
// SPDX-License-Identifier: MPL-2.0
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/settings/ApprovalWords.hpp"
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
  return JoinFacts({device.browser ? T_("waiting_device_browser", "Browser") : "",
                    device.mine && !device.member_email.empty() ? T_("team_people_you", "You") : "",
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

// What a browser lets the site's code do once it is let in, "" for any other device. In this
// app's words, and in the sdk's English where it has none for the id.
std::string BrowserNote(const Request& request) {
  if (request.browser_note_id.empty()) return {};
  const std::string words = settings::ApprovalNoteWords(request.browser_note_id, {});
  return words.empty() ? Outside(request.browser_note_text) : words;
}

// Which of their browsers go when this one is let in, whole: from two on a line for each.
std::string SignsOut(const Request& request) {
  if (request.signs_out_note_id.empty()) return {};
  const auto& browsers = ValuesOf(request.signs_out_browsers);
  const bool one = browsers.size() == 1;
  std::string text = settings::SignsOutWords(
      request.signs_out_note_id, one ? Outside(browsers.front().name) : std::string(),
      one ? DayText(browsers.front().last_use_millis) : std::string(),
      static_cast<int64_t>(browsers.size()), request.signs_out_days);
  if (text.empty()) text = Outside(request.signs_out_note_text);
  if (one) return text;
  for (const urnet::SidecarTeamSignedOutBrowser& browser : browsers)
    text += "\n" + JoinFacts({Outside(browser.name), DayText(browser.last_use_millis)});
  return text;
}

// Whether the question of the refusal is over the page: asked, or being sent.
bool Refuses(const Request& request) {
  return request.state_id == urnet::SidecarTeamStepRefuse ||
         (request.refusing && request.state_id == urnet::SidecarTeamStepSending);
}
bool RefusalFailed(const Request& request) {
  return request.refusing && request.state_id == urnet::SidecarTeamStepFailed;
}
// The device shows another number. A refusal of it that failed says so by what is left:
// nothing stands in its way, and it still can't be approved.
bool Mismatched(const Request& request) {
  return request.state_id == urnet::SidecarTeamStepMismatch ||
         (RefusalFailed(request) && !request.can_approve && request.row &&
          request.row->reason_id.empty());
}

std::string NotRefused(const Request& request) {
  if (request.error_id == urnet::SidecarTeamErrorWaitingSettled)
    return T_("team_wait_admitted", "This device is already approved.");
  if (request.error_id == urnet::SidecarTeamErrorWaitingGone)
    return T_("team_wait_gone", "This device is no longer waiting.");
  if (request.error_id == urnet::SidecarTeamErrorWaitingForbidden)
    return T_("team_wait_refuse_other", "An Owner, Admin or IT admin has to refuse this device.");
  return RefusalText(request.error_id, request.error_message);
}

std::string WentWrong(const Request* request) {
  if (!request) return {};
  // the yes takes this computer's own unlock: why that didn't come, in the approvals' words
  if (const std::string kind = urnet::sidecarUnlockKindOf(request->error_id);
      !kind.empty() && kind != urnet::SidecarUnlockKindQuiet)
    return settings::ApprovalUnlockWords(request->error_id);
  return RefusalFailed(*request) ? NotRefused(*request)
                                 : RefusalText(request->error_id, request->error_message);
}

// One request on a page: whose device it is, the number, and what follows from it.
class RequestParts {
 public:
  explicit RequestParts(Column& column) {
    column.AddCard(device_);
    column.AddCard(warning_);
    waits_ = column.AddNote({});
    number_ = MakeSafetyNumber();
    column.AddBlock(*number_);
    question_ = MakeParagraph(T_("team_wait_question", "Does the new device show this number?"));
    column.AddBlock(*question_);
    person_ = column.AddNote(T_("team_wait_compare_person",
                                "Ask this person which number their new device shows. Approve "
                                "only if it’s the same."));
    reads_ = column.AddNote({});
    other_ = column.AddNote(
        T_("team_wait_refuse_other", "An Owner, Admin or IT admin has to refuse this device."));
    letsIn_ = MakeParagraph({});
    column.AddBlock(*letsIn_);
    browser_ = bot::MakeWords({}, "ur-sc-warned");
    column.AddBlock(*browser_);
  }

  // Null for none. `notRefused` is why this person can't refuse it, "" where they can.
  void Show(const Request* request, const std::string& notRefused) {
    const bool shown = request && request->row;
    const Device device = shown ? *request->row : Device{};
    const bool mismatch = shown && Mismatched(*request);
    const bool offered = shown && device.reason_id.empty() && !mismatch && !Refuses(*request);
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
        shown && !mismatch && !Refuses(*request) ? NumberLines(ValuesOf(request->safety_number)) : std::string();
    ShowSafetyNumber(*number_, number);
    const std::string letsIn = offered ? LetsPersonIn(device) : std::string();
    Set(*letsIn_, letsIn);
    std::string browser = offered ? BrowserNote(*request) : std::string();
    if (const std::string signsOut = offered ? SignsOut(*request) : std::string();
        !signsOut.empty())
      browser += (browser.empty() ? "" : "\n\n") + signsOut;
    Set(*browser_, browser);
    asked_ = offered ? device.key + "\n" + DeviceName(device) + "\n" + number + "\n" +
                           request->reads_id + "\n" + letsIn + "\n" + browser
                     : std::string();
    question_->set_visible(offered);
    // the number of a colleague's device is on a screen this person can't see
    person_->set_visible(offered && !device.mine);
    Set(*reads_, offered ? Reads(request->reads_id) : std::string());
    other_->set_visible(shown && notRefused == urnet::SidecarTeamWaitingOther);
  }
  // What the person is asked about it, for Screen::SetFootRequest. "" where nothing is.
  const std::string& asked() const { return asked_; }
  // What a browser can do and which others it signs out stand on the page, whole and last over
  // the buttons: the sdk lets none in before it is told so, for each request anew.
  bool saysBrowser() const { return !browser_->get_text().empty(); }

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
  Gtk::Label* other_ = nullptr;
  Gtk::Label* letsIn_ = nullptr;
  Gtk::Label* browser_ = nullptr;
  std::string asked_;
};

// The buttons of a request: "It matches" is the person's word that they compared, and
// approves, once the page was seen to its end. After "It doesn't match" nothing was
// refused, and the page only warns. Refusing it is asked about, and never the primary.
struct RequestActs {
  std::function<void()> approve;
  std::function<void()> mismatch;
  std::function<void()> leave;
  std::function<void()> refuse;
};
std::vector<FootButton> RequestButtons(const Request* request, const RequestActs& acts) {
  if (!request || !request->row) return {};
  std::vector<FootButton> refusal;
  if (request->can_refuse)
    refusal.push_back({ButtonKind::Secondary, {T_("team_wait_refuse", "Refuse"), acts.refuse, true}});
  const auto with = [&refusal](std::vector<FootButton> buttons) {
    buttons.insert(buttons.begin(), refusal.begin(), refusal.end());
    return buttons;
  };
  if (Mismatched(*request))
    return with({{ButtonKind::Primary, {T_("done", "Done"), acts.leave}}});
  // the question has its own buttons, over the page
  if (Refuses(*request) || !request->row->reason_id.empty()) return refusal;
  Action approve{T_("team_wait_matches", "It matches. Approve"), acts.approve, false,
                 request->can_approve};
  approve.approves = true;
  return with({
      {ButtonKind::Secondary,
       {T_("team_wait_no_match", "It doesn’t match"), acts.mismatch, false, request->can_approve}},
      {ButtonKind::Primary, approve, request->state_id == urnet::SidecarTeamStepSending}});
}

// The question whether to refuse the device, over the page of the request. What went wrong
// with it stands in the page.
class RefusalSheet {
 public:
  explicit RefusalSheet(Gtk::Widget& over) : sheet_(over) {}

  void Show(const Request* request, const std::function<void()>& refuse,
            const std::function<void()>& cancel) {
    if (!request || !Refuses(*request)) {
      sheet_.Show(std::nullopt);
      return;
    }
    ActSheet::Face face;
    face.id = request->id;
    face.phase = "refuse";
    face.title = T_("team_wait_refuse_title", "Refuse this device?");
    face.act = Action{T_("team_wait_refuse", "Refuse"), refuse, true};
    face.busy = request->state_id == urnet::SidecarTeamStepSending;
    face.left = cancel;
    if (!sheet_.Show(face)) return;
    sheet_.column().append(*MakeParagraph(
        T_("team_wait_refuse_effect",
           "It leaves the list and gets no access. The same person can ask again.")));
  }

 private:
  ActSheet sheet_;
};

// What came of an approval, "" for none yet. A card of its own: words alone would head the
// list of those who still wait.
void ShowApproved(KeyedGroup& card, const std::string& id, bool refused = false) {
  if (refused) {
    card.Show({"refused"}, [](Row& row, size_t) {
      row.SetTitle(T_("team_wait_refused", "The device is refused. The same person can ask again."));
      row.ShowWhole();
      row.SetNote({});
      row.SetIcon(*MakeStatus(Dot::Idle, {}));
    });
    return;
  }
  card.Show(id.empty() ? std::vector<std::string>{} : std::vector<std::string>{id},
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
    ShowApproved(approved_, snapshot ? snapshot->approved_id : "", snapshot && snapshot->refused);
    const Request* request = snapshot && snapshot->request ? &*snapshot->request : nullptr;
    request_.Show(request, snapshot ? snapshot->refuse_reason_id : std::string());
    PasswordRefused(request && request->error_id == urnet::SidecarUnlockNotInstalled);
    SetFootRequest(request_.asked());
    // the request that is drawn: another one of the device has another id
    const int64_t id = request ? request->id : 0;
    if (request_.saysBrowser()) Act([id](const Controller& c) { c.sayBrowserNoteShown(id); });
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
                  [this, id] { Act([id](const Controller& c) { c.sayMismatch(id); }); }, leave,
                  [this, id] { Act([id](const Controller& c) { c.openRefusal(id); }); }}),
             WentWrong(request));
    refusal_.Show(
        request, [this, id] { Act([id](const Controller& c) { c.refuse(id); }); },
        [this, id] { Act([id](const Controller& c) { c.cancelRefusal(id); }); });
  }

 private:
  KeyedGroup approved_;
  RequestParts request_;
  RefusalSheet refusal_{*this};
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
    column().AddCard(approved_);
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
    const std::string approved = snapshot ? snapshot->approved_id : std::string();
    // signed here and not in yet: the page says so, and goes only with the person
    const bool waits = approved == urnet::SidecarTeamApprovedSigned;
    const bool refused = snapshot && snapshot->refused;
    ShowApproved(approved_, waits ? approved : std::string(), refused);
    ReadView view = UnavailableView({});
    if (request || waits || refused) {
      view.body = ReadBody::Content;
    } else if (snapshot) {
      // before the device is asked for there is nothing to say of it yet
      view = snapshot->opening ? ReadViewOf(*snapshot->opening, TeamReadWords(snapshot->opening))
                               : ReadView{};
    }
    read_.Show(view);
    request_.Show(request, snapshot ? snapshot->refuse_reason_id : std::string());
    PasswordRefused(request && request->error_id == urnet::SidecarUnlockNotInstalled);
    SetFootRequest(request_.asked());
    const auto leave = [this] {
      if (!left_) context().back();
      left_ = true;
    };
    if (!request) refusal_.Show(nullptr, {}, {});
    if (refused) {
      ShowFoot({{ButtonKind::Primary, {T_("done", "Done"), leave}}});
      return;
    }
    if (waits) {
      ShowFoot({{ButtonKind::Primary, {T_("done", "Done"), leave}}});
      return;
    }
    const int64_t id = request ? request->id : 0;
    if (request_.saysBrowser()) Act([id](const Controller& c) { c.sayBrowserNoteShown(id); });
    ShowFoot(RequestButtons(
                 request,
                 {[this, id] { Act([id](const Controller& c) { c.approve(id); }); },
                  [this, id] { Act([id](const Controller& c) { c.sayMismatch(id); }); }, leave,
                  [this, id] { Act([id](const Controller& c) { c.openRefusal(id); }); }}),
             WentWrong(request));
    refusal_.Show(
        request, [this, id] { Act([id](const Controller& c) { c.refuse(id); }); },
        [this, id] { Act([id](const Controller& c) { c.cancelRefusal(id); }); });
    if (!approved.empty()) {
      // not within the drawing of the page that goes
      Glib::signal_idle().connect_once(sigc::track_object(leave, *this));
    }
  }

 private:
  HeadRead read_;
  KeyedGroup approved_;
  RequestParts request_;
  RefusalSheet refusal_{*this};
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
  request.can_approve =
      request.row->reason_id.empty() && std::string(step) == urnet::SidecarTeamStepConfirm;
  request.can_refuse = index != 2;
  if (!request.can_refuse) snapshot.refuse_reason_id = urnet::SidecarTeamWaitingOther;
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
  add("team-request-refuse", SampleRequest(1, urnet::SidecarTeamStepRefuse));
  Snapshot failed = SampleRequest(1, urnet::SidecarTeamStepFailed);
  failed.request->refusing = true;
  failed.request->error_id = urnet::SidecarTeamErrorWaitingSettled;
  add("team-request-refuse-failed", failed);
  failed.request->refusing = false;
  failed.request->can_approve = true;
  failed.request->error_id = urnet::SidecarUnlockTooMany;
  add("team-request-not-unlocked", failed);
  Snapshot invited = SampleRequest(1);
  invited.request->row->invited = true;
  invited.request->row->invited_email = "dana@northwind.example";
  invited.request->row->gives_role_id = urnet::SidecarTeamRoleMember;
  add("team-request-invited", invited);
  Snapshot browser = SampleRequest(0);
  browser.request->row->browser = true;
  browser.request->browser_note_id = "does_admit_browser";
  browser.request->can_approve = false;  // until the page has said that the sentence stands there
  add("team-request-browser", browser);
  browser.request->signs_out_note_id = "signs_out_their_browsers";
  browser.request->signs_out_days = 90;
  browser.request->signs_out_browsers = std::vector<urnet::SidecarTeamSignedOutBrowser>{};
  for (const char* name : {"Firefox on Windows", "Chrome on macOS"}) {
    urnet::SidecarTeamSignedOutBrowser gone;
    gone.name = name;
    gone.last_use_millis = g_get_real_time() / 1000 - int64_t{120} * 24 * 3600 * 1000;
    browser.request->signs_out_browsers->push_back(gone);
  }
  add("team-request-browser-signs-out", browser);
  Snapshot refused = Sample();
  refused.refused = true;
  add("team-waiting-refused", refused);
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
