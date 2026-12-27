// Automatic approvals: whether this device can check requests at all, whether its check may
// approve for the person, and what it approved or left to them. Turning it on shows its
// disclosure whole first. Which button there is, and every state, is the controller's.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <string>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/settings/ApprovalWords.hpp"
#include "sidecar/settings/DisclosureView.hpp"
#include "sidecar/settings/Settings.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = urnet::SidecarAutoApprovalsViewController;
using Snapshot = urnet::SidecarAutoApprovalsSnapshot;
using Decided = urnet::SidecarAutoApprovalRow;
using Check = urnet::SidecarSafetyCheckState;
using account::DayAndTime;
using account::Outside;

std::string Notice(const std::string& id) {
  // the request's own page shows that it is marked
  if (id.empty() || id == urnet::SidecarAutoApprovalsNoticeMarked) return {};
  if (id == urnet::SidecarAutoApprovalsNoticeMarkFailed)
    return T_("auto_approvals_mark_failed", "That wasn’t saved. Try again.");
  if (id == urnet::SidecarAutoApprovalsNoticeChanged)
    return T_("settings_auto_approval_review_changed",
              "Review the current preference again. Its value or disclosure may have changed.");
  return T_("settings_auto_approval_check_result",
            "Check the current preference to see whether the change was saved.");
}

// ---- the check on this device ----

std::string CheckReason(const std::string& id) {
  if (id == urnet::SidecarSafetyCheckReasonMemory)
    return T_("auto_approvals_check_reason_memory", "It needs a device with more memory.");
  if (id == urnet::SidecarSafetyCheckReasonDevice)
    return T_("auto_approvals_check_reason_device",
              "The check isn’t made for this kind of device.");
  if (id == urnet::SidecarSafetyCheckReasonNoApprovals)
    return T_("auto_approvals_check_reason_no_approvals", "This device can’t approve for you.");
  if (id == urnet::SidecarSafetyCheckReasonOff)
    return T_("auto_approvals_check_reason_off",
              "The check is turned off in this version of the app.");
  if (id == urnet::SidecarSafetyCheckReasonOffline)
    return T_("auto_approvals_check_reason_offline", "There’s no connection to URnetwork.");
  if (id == urnet::SidecarSafetyCheckReasonSpace)
    return T_("auto_approvals_check_reason_space",
              "There isn’t enough free space on this device.");
  if (id == urnet::SidecarSafetyCheckReasonChanged)
    return T_("auto_approvals_check_reason_changed",
              "What arrived wasn’t the right file, so it was deleted.");
  if (id == urnet::SidecarSafetyCheckReasonAbsent)
    return T_("auto_approvals_check_reason_absent", "URnetwork’s servers don’t have the file.");
  if (id == urnet::SidecarSafetyCheckReasonEngine)
    return T_("auto_approvals_check_reason_engine", "The check doesn’t start on this device.");
  return {};
}

// "" while the page is loading.
std::string CheckText(const Check& check) {
  const std::string& id = check.state_id;
  const auto because = [&check](const std::string& text) {
    const std::string reason = CheckReason(check.reason_id);
    return reason.empty() ? text : text + "\n" + reason;
  };
  if (id == urnet::SidecarSafetyCheckReady)
    return T_("auto_approvals_check_ready", "The check is on this device.");
  if (id == urnet::SidecarSafetyCheckNeeded)
    return Format(T_("auto_approvals_check_needed",
                     "The check downloads when it’s first needed ({})."),
                  InSentence(StoredSize(check.byte_count)));
  if (id == urnet::SidecarSafetyCheckFailed)
    return because(T_("auto_approvals_check_failed",
                      "The check didn’t download. Until it does, you’re asked every time."));
  if (id == urnet::SidecarSafetyCheckNone)
    return because(T_("auto_approvals_check_none",
                      "Automatic approvals can’t run on this device. Agents here ask you every "
                      "time."));
  return {};
}

// ---- what it decided ----

bool Asked(const Decided& row) { return row.outcome_id == urnet::SidecarAutoApprovalAsked; }

std::string DecidedTitle(const Decided& row) {
  const bool asked = Asked(row);
  const std::string place = InSentence(Outside(row.place_text));
  const std::string& kind = row.kind_id;
  if (kind == urnet::SidecarAutoApprovalKindSupport)
    return asked ? T_("auto_approvals_asked_support", "Asked you: write to URnetwork support")
                 : T_("auto_approvals_did_support", "Wrote to URnetwork support");
  if (!row.place_text.empty()) {
    if (kind == urnet::SidecarAutoApprovalKindAddress)
      return Format(asked ? T_("auto_approvals_asked_address", "Asked you: open an address on {}")
                          : T_("auto_approvals_did_address", "Opened an address on {}"),
                    place);
    if (kind == urnet::SidecarAutoApprovalKindEnclave)
      return Format(asked ? T_("auto_approvals_asked_enclave", "Asked you: send something to {}")
                          : T_("auto_approvals_did_enclave", "Sent something to {}"),
                    place);
    if (kind == urnet::SidecarAutoApprovalKindCalendar)
      return Format(asked ? T_("auto_approvals_asked_calendar", "Asked you: change events in {}")
                          : T_("auto_approvals_did_calendar", "Changed events in {}"),
                    place);
    if (kind == urnet::SidecarAutoApprovalKindService)
      return Format(asked
                        ? T_("auto_approvals_asked_service", "Asked you: change something in {}")
                        : T_("auto_approvals_did_service", "Changed something in {}"),
                    place);
  }
  return asked ? T_("auto_approvals_asked_other", "Asked you about a request")
               : T_("auto_approvals_did_other", "Approved a request");
}

// Why the check left it to the person, as the request's own card says it.
std::vector<std::string> ReasonLines(const Decided& row) {
  std::vector<std::string> lines;
  for (const auto& reason : ValuesOf(row.reasons)) {
    const std::string words = ApprovalNoteWords(reason.id, {});
    lines.push_back(words.empty() ? Outside(reason.text) : words);
  }
  return lines;
}

class AutoApprovalsScreen : public ListScreen<Controller, Snapshot, Decided> {
 public:
  explicit AutoApprovalsScreen(const ScreenContext& context)
      : ListScreen(context, T_("settings_auto_approval_title", "Automatic approvals")) {
    head().AddCard(notice_);
    head().AddBlock(read());
    // before the choice: nobody turns on what can't work here without having read that
    head().AddCard(check_);
    head().AddBlock(getting_);
    model_ = head().AddNote({});
    head().AddCard(modes_);
    refuses_ =
        head().AddNote(T_("auto_approvals_network_refuses",
                          "Your network doesn’t allow automatic approvals. You are always asked."));
    historyTitle_ = head().AddTitle(T_("auto_approvals_decided", "What the check decided"));
    today_ = head().AddNote({});
    head().AddBlock(historyRead_);
    partial_ =
        head().AddNote(T_("auto_approvals_history_partial",
                          "This device hasn’t read all of the record, so there may be more."));
    for (Gtk::Label* part : {model_, refuses_, historyTitle_, today_, partial_})
      part->set_visible(false);
    getting_.set_visible(false);
    historyRead_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    list().MakeCards([this](Row& row, const Decided& decided) {
      row.SetTitle(DecidedTitle(decided));
      row.SetNoteLines(-1);
      const std::vector<std::string> why = ReasonLines(decided);
      row.SetNote(Facts(decided) + (why.empty() ? "" : "\n" + why.front()));
      row.SetGo();
      row.SetSelected(decided.key == open_);
      row.OnPress([this, key = decided.key] {
        open_ = key;
        Redraw();
      });
    });
    first_ = inner().AddNote(
        T_("auto_approvals_read_first", "Read and acknowledge this under Disclosures first."));
    inner().AddBlock(text_);
    inner().AddCard(innerNotice_);
    facts_ = inner().AddNote({});
    why_ = inner().AddNote({});
    reviewText_ = inner().AddNote({});
    marked_ = inner().AddNote({});
    markMeans_ = inner().AddNote(
        T_("auto_approvals_mark_detail",
           "The check approves nothing more in that session, and nothing like it, until you "
           "approve one yourself."));
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openAutoApprovalsViewController(api);
    });
  }

#ifdef UR_DEVELOPER_SHELL
  // The page with one of its requests open.
  void ShowOpenSample(const Snapshot& sample, const std::string& key) {
    open_ = key;
    ShowSample(sample);
  }
#endif

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadView view = ReadViewFor(
        snapshot, {"", T_("auto_approvals_failed", "Couldn’t load automatic approvals.")});
    read().Show(view);
    const bool content = view.body == ReadBody::Content;
    const bool reviews = snapshot && snapshot->review && snapshot->review->disclosure;
    const Decided* open = reviews || !content ? nullptr : OpenRow(*snapshot);
    const Action gotIt{T_("dismiss", "Dismiss"),
                       [this] { Act([](const Controller& c) { c.dismissNotice(); }); }};
    const std::string notice = snapshot ? Notice(snapshot->notice_id) : "";
    notice_.Show(open ? "" : notice, gotIt);
    innerNotice_.Show(open ? notice : "", gotIt);
    ShowCheck(content && snapshot->check ? *snapshot->check : Check());
    ShowModes(content ? snapshot : nullptr);
    ShowHistory(snapshot, content);
    ShowRow(open);
    first_->set_visible(reviews && !snapshot->review->can_save);
    text_.set_visible(reviews);
    if (reviews) {
      ShowReview(*snapshot->review, snapshot->saving);
      return;
    }
    SetFootRequest({});
    if (!open) {
      ShowFoot({});
      CloseInner();
    }
  }

 private:
  static std::string Facts(const Decided& row) {
    return JoinFacts({AgoText(row.at_millis), Outside(row.device_name)});
  }

  const Decided* OpenRow(const Snapshot& snapshot) {
    for (const Decided& row : ValuesOf(snapshot.rows)) {
      if (row.key == open_) return &row;
    }
    open_.clear();
    return nullptr;
  }

  // Which row is open is this page's own. Not within the press, whose row is drawn again.
  void Redraw() {
    Glib::signal_idle().connect_once(sigc::track_object(
        [this] {
          if (const Snapshot* last = this->lastSnapshot()) Draw(last);
        },
        *this));
  }

  void ShowCheck(const Check& check) {
    const bool gets = check.state_id == urnet::SidecarSafetyCheckGetting;
    std::optional<Action> act;
    if (check.can_get) {
      act = Action{check.state_id == urnet::SidecarSafetyCheckFailed
                       ? T_("try_again", "Try again")
                       : T_("auto_approvals_check_get", "Download now"),
                   [this] { Act([](const Controller& c) { c.getCheck(); }); }};
    } else if (check.can_cancel) {
      act = Action{T_("cancel", "Cancel"),
                   [this] { Act([](const Controller& c) { c.cancelGetCheck(); }); }};
    }
    const std::string getting =
        Format(T_("auto_approvals_check_getting", "Downloading the check: {0} of {1}"),
               InSentence(StoredSize(check.done_byte_count)),
               InSentence(StoredSize(check.byte_count)));
    check_.Show(gets ? getting : CheckText(check), act);
    getting_.set_visible(gets);
    // the card has the words
    if (gets) getting_.Show(ProgressOfCount(check.done_byte_count, 0, check.byte_count), "");
    const bool named =
        check.state_id == urnet::SidecarSafetyCheckReady && !check.model_name.empty();
    model_->set_visible(named);
    if (named)
      model_->set_text(Format(T_("auto_approvals_check_model", "{0} by {1}, {2}"),
                              InSentence(Outside(check.model_name)),
                              InSentence(Outside(check.publisher_name)),
                              InSentence(Outside(check.license_name))));
    asksHere_ = check.state_id == urnet::SidecarSafetyCheckNone;
  }

  void ShowModes(const Snapshot* snapshot) {
    refuses_->set_visible(snapshot && snapshot->network_refuses);
    std::vector<std::string> keys;
    if (snapshot) keys = {urnet::SidecarAutoApprovalAsk, urnet::SidecarAutoApprovalAuto};
    modes_.Show(keys, [this, snapshot, &keys](Row& row, size_t index) {
      const bool automatic = index == 1;
      // the choice moves with the person's press, before its change is saved
      const std::string& mode =
          snapshot->changing_to_id.empty() ? snapshot->mode_id : snapshot->changing_to_id;
      row.SetTitle(automatic ? T_("auto", "Auto")
                             : T_("settings_auto_approval_ask", "Ask every time"));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(!automatic ? T_("auto_approvals_ask_detail", "You decide on every request.")
                  : !snapshot->auto_offered
                      ? T_("auto_approvals_not_offered", "Not offered in this network.")
                  : asksHere_ ? T_("auto_approvals_check_other_devices",
                                   "Your other devices can still approve automatically.")
                              : T_("auto_approvals_auto_detail",
                                   "A check on this device approves routine requests for you."));
      row.SetChoice(mode == keys[index]);
      row.OnPress([this, id = keys[index]] { Act([id](const Controller& c) { c.setMode(id); }); });
      row.set_sensitive(snapshot->can_change && (!automatic || snapshot->auto_offered));
    });
  }

  // One failure is said once: the page's own comes first.
  void ShowHistory(const Snapshot* snapshot, bool content) {
    if (snapshot && snapshot->history) list().ShowRows(*snapshot->history, snapshot->rows);
    list().failed = T_("auto_approvals_history_failed", "Couldn’t load the history.");
    historyTitle_->set_visible(content);
    historyRead_.set_visible(false);
    partial_->set_visible(false);
    // -1: not known
    const std::string today =
        !content ? std::string()
                 : JoinFacts({snapshot->today_count < 0
                                  ? std::string()
                                  : Format(T_("auto_approvals_today_approved", "Approved today: {}"),
                                           CountText(snapshot->today_count)),
                              snapshot->today_asked_count < 0
                                  ? std::string()
                                  : Format(T_("auto_approvals_today_asked", "Left to you today: {}"),
                                           CountText(snapshot->today_asked_count))});
    today_->set_text(today);
    today_->set_visible(!today.empty());
    if (!content) return;
    const ReadWords words{T_("auto_approvals_none_decided", "The check hasn’t decided anything."),
                          T_("auto_approvals_history_failed", "Couldn’t load the history.")};
    const ReadView view = snapshot->history_read ? ReadViewOf(*snapshot->history_read, words)
                                                 : UnavailableView(words);
    historyRead_.Show(view);
    partial_->set_visible(view.body == ReadBody::Content && !snapshot->history_complete);
  }

  // One request that the check decided. Saying that it should have been asked only makes the
  // check stricter, so nothing is asked first, and what it does stands under the button.
  void ShowRow(const Decided* row) {
    SetLine(*facts_, row ? JoinFacts({DayAndTime(row->at_millis), Outside(row->device_name),
                                      Outside(row->model_text)})
                         : std::string());
    std::string why;
    if (row) {
      for (const std::string& line : ReasonLines(*row)) why += (why.empty() ? "" : "\n") + line;
    }
    SetLine(*why_, why);
    SetLine(*reviewText_, row ? Outside(row->review_text) : std::string());
    const bool marked = row && row->marked_at_millis > 0;
    const bool marks = row && row->can_mark && !marked;
    SetLine(*marked_, marked ? T_("auto_approvals_marked",
                                  "You said this should have been asked. You’ll be asked next "
                                  "time.")
                             : std::string());
    markMeans_->set_visible(marks);
    if (!row) return;
    std::vector<FootButton> foot;
    if (marks)
      foot.push_back({ButtonKind::Secondary,
                      {T_("auto_approvals_mark", "This should have been asked"),
                       [this, key = row->key] {
                         Act([key](const Controller& c) { c.markShouldHaveAsked(key); });
                       }}});
    ShowFoot(foot);
    OpenInner("decided " + row->key, DecidedTitle(*row), [this] {
      open_.clear();
      Redraw();
    });
  }

  static void SetLine(Gtk::Label& label, const std::string& text) {
    label.set_text(text);
    label.set_visible(!text.empty());
  }

  void ShowReview(const urnet::SidecarAutoApprovalReview& review, bool saving) {
    text_.Show(*review.disclosure);
    if (review.can_save) {
      ShowFoot({{ButtonKind::Primary,
                 {T_("compute_auto_renew_turn_on", "Turn on"),
                  [this, version = review.version] {
                    Act([version](const Controller& c) { c.save(version); });
                  },
                  false,
                  true,
                  {},
                  true},
                 saving}});
      SetFootRequest(text_.Words());
    } else {
      ShowFoot({{ButtonKind::Primary,
                 {T_("settings_auto_approval_review", "Review disclosures"),
                  [this, id = review.disclosure->id] {
                    this->context().open(Route{"disclosures", id});
                  }}}});
      SetFootRequest({});
    }
    OpenInner("review", T_("auto_approvals_turn_on", "Turn on automatic approvals"),
              [this] { Act([](const Controller& c) { c.cancelReview(); }); });
  }

  MessageCard notice_;
  MessageCard check_;
  Progress getting_;
  Gtk::Label* model_ = nullptr;
  bool asksHere_ = false;  // this device can't check, so its agents always ask
  KeyedGroup modes_;
  Gtk::Label* refuses_ = nullptr;
  Gtk::Label* historyTitle_ = nullptr;
  Gtk::Label* today_ = nullptr;
  HeadRead historyRead_;
  Gtk::Label* partial_ = nullptr;
  Gtk::Label* first_ = nullptr;
  DisclosureView text_;
  // the request whose page is open, and that page
  std::string open_;
  MessageCard innerNotice_;
  Gtk::Label* facts_ = nullptr;
  Gtk::Label* why_ = nullptr;
  Gtk::Label* reviewText_ = nullptr;
  Gtk::Label* marked_ = nullptr;
  Gtk::Label* markMeans_ = nullptr;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(int count) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.mode_id = count ? urnet::SidecarAutoApprovalAuto : urnet::SidecarAutoApprovalAsk;
  snapshot.auto_offered = true;
  snapshot.can_change = true;
  snapshot.today_count = count ? 3 : 0;
  snapshot.today_asked_count = count ? 1 : 0;
  snapshot.check = Check{};
  snapshot.check->state_id = urnet::SidecarSafetyCheckReady;
  snapshot.check->model_name = "Prompt Guard";
  snapshot.check->publisher_name = "Example Lab";
  snapshot.check->license_name = "MIT";
  snapshot.history_read = SampleRead<urnet::SidecarReadState>(count ? "content" : "empty");
  urnet::SidecarAutoApprovalRowList rows;
  for (int i = 0; i < count; ++i) {
    constexpr const char* kKinds[] = {
        urnet::SidecarAutoApprovalKindAddress, urnet::SidecarAutoApprovalKindCalendar,
        urnet::SidecarAutoApprovalKindEnclave, urnet::SidecarAutoApprovalKindService,
        urnet::SidecarAutoApprovalKindSupport, urnet::SidecarAutoApprovalKindUnknown};
    constexpr const char* kPlaces[] = {"docs.example.com", "Work", "build-box", "Example Notes",
                                       "", ""};
    Decided decided;
    decided.key = std::to_string(i);
    decided.outcome_id = i % 5 == 4 ? urnet::SidecarAutoApprovalAsked
                                    : urnet::SidecarAutoApprovalApproved;
    decided.kind_id = kKinds[i % 6];
    decided.place_text = kPlaces[i % 6];
    decided.at_millis = 1'766'000'000'000;
    decided.device_name = "studio";
    decided.model_text = "Prompt Guard";
    decided.can_mark = !Asked(decided);
    if (i % 4 == 3) {
      decided.can_mark = false;
      decided.marked_at_millis = decided.at_millis;
    }
    if (Asked(decided)) {
      urnet::SidecarApprovalNote reason;
      reason.id = urnet::SidecarApprovalNoteCheckNewDestination;
      decided.reasons = urnet::SidecarApprovalNoteList{reason};
    }
    rows.push_back(decided);
  }
  SampleRows(snapshot.history, snapshot.rows, std::move(rows));
  return snapshot;
}
#endif

}  // namespace

void AddAutoApprovals(Areas& areas) {
  areas.AddScreen("automatic_approvals", MakesScreen<AutoApprovalsScreen>());
#ifdef UR_DEVELOPER_SHELL
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<AutoApprovalsScreen>(sample)});
  };
  add("automatic", Sample(30));
  add("automatic-ask", Sample(0));
  const auto checks = [&add](const char* name, const char* state, const char* reason, bool gets,
                             bool cancels) {
    Snapshot sample = Sample(0);
    sample.check = Check{};
    sample.check->state_id = state;
    sample.check->reason_id = reason;
    sample.check->byte_count = 285'000'000;
    sample.check->done_byte_count = cancels ? 96'000'000 : 0;
    sample.check->can_get = gets;
    sample.check->can_cancel = cancels;
    sample.today_count = sample.today_asked_count = -1;
    add(name, sample);
  };
  checks("automatic-check-needed", urnet::SidecarSafetyCheckNeeded, "", true, false);
  checks("automatic-check-getting", urnet::SidecarSafetyCheckGetting, "", false, true);
  checks("automatic-check-failed", urnet::SidecarSafetyCheckFailed,
         urnet::SidecarSafetyCheckReasonSpace, true, false);
  checks("automatic-check-none", urnet::SidecarSafetyCheckNone,
         urnet::SidecarSafetyCheckReasonMemory, false, false);
  const auto opened = [&areas](const char* name, const char* key) {
    areas.AddPreview(name, {Section::Account, {}, [key](const ScreenContext& context) -> Screen* {
                              auto* screen = Gtk::make_managed<AutoApprovalsScreen>(context);
                              screen->ShowOpenSample(Sample(30), key);
                              return screen;
                            }});
  };
  opened("automatic-approved", "0");
  opened("automatic-marked", "3");
  opened("automatic-asked", "4");
  Snapshot off = Sample(0);
  off.auto_offered = false;
  off.network_refuses = true;
  off.notice_id = "changed";
  add("automatic-off", off);
  Snapshot review = Sample(0);
  review.changing_to_id = urnet::SidecarAutoApprovalAuto;
  review.review = urnet::SidecarAutoApprovalReview{};
  review.review->disclosure = SampleDisclosure<urnet::SidecarDisclosureText>();
  review.review->can_save = true;
  add("automatic-review", review);
#endif
}

}  // namespace urnw::sidecar::settings
