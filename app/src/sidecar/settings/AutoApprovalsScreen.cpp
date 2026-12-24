// Automatic approvals: whether this device's check may approve for the person, and
// what it approved. Turning it on shows its disclosure whole first.
// SPDX-License-Identifier: MPL-2.0
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/settings/ApprovalWords.hpp"
#include "sidecar/settings/DisclosureView.hpp"
#include "sidecar/settings/Settings.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = urnet::SidecarAutoApprovalsViewController;
using Snapshot = urnet::SidecarAutoApprovalsSnapshot;
using Approved = urnet::SidecarAutoApprovalRow;

std::string Notice(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarAutoApprovalsNoticeChanged)
    return T_("settings_auto_approval_review_changed",
              "Review the current preference again. Its value or disclosure may have changed.");
  return T_("settings_auto_approval_check_result",
            "Check the current preference to see whether the change was saved.");
}

class AutoApprovalsScreen : public ListScreen<Controller, Snapshot, Approved> {
 public:
  explicit AutoApprovalsScreen(const ScreenContext& context)
      : ListScreen(context, T_("settings_auto_approval_title", "Automatic approvals")) {
    head().AddCard(notice_);
    head().AddBlock(read());
    head().AddCard(modes_);
    refuses_ =
        head().AddNote(T_("auto_approvals_network_refuses",
                          "Your network doesn’t allow automatic approvals. You are always asked."));
    historyTitle_ = head().AddTitle(T_("auto_approvals_history", "Approved automatically"));
    today_ = head().AddNote({});
    head().AddBlock(historyRead_);
    partial_ =
        head().AddNote(T_("auto_approvals_history_partial",
                          "This device hasn’t read all of the record, so there may be more."));
    for (Gtk::Label* part : {refuses_, historyTitle_, today_, partial_}) part->set_visible(false);
    historyRead_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    list().MakeCards([](Row& row, const Approved& approved) {
      row.SetTitle(ApprovalTitle(urnet::SidecarApprovalKindRequest, approved.action_id));
      row.SetNote(
          JoinFacts({UnnamedApprovalAct(urnet::SidecarApprovalKindRequest, approved.action_id),
                     AgoText(approved.at_millis), SanitizeExternalDisplayText(approved.device_name),
                     SanitizeExternalDisplayText(approved.review_text)}));
    });
    first_ = inner().AddNote(
        T_("auto_approvals_read_first", "Read and acknowledge this under Disclosures first."));
    inner().AddBlock(text_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openAutoApprovalsViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadView view = ReadViewFor(
        snapshot, {"", T_("auto_approvals_failed", "Couldn’t load automatic approvals.")});
    read().Show(view);
    const bool content = view.body == ReadBody::Content;
    notice_.Show(snapshot ? Notice(snapshot->notice_id) : "",
                 Action{T_("dismiss", "Dismiss"),
                        [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
    ShowModes(content ? snapshot : nullptr);
    ShowHistory(snapshot, content);
    if (!snapshot || !snapshot->review || !snapshot->review->disclosure) {
      ShowFoot({});
      SetFootRequest({});
      CloseInner();
      return;
    }
    ShowReview(*snapshot->review, snapshot->saving);
  }

 private:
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
      row.SetNote(!automatic ? T_("auto_approvals_ask_detail", "You decide on every request.")
                  : snapshot->auto_offered
                      ? T_("auto_approvals_auto_detail",
                           "A check on this device approves routine requests for you.")
                      : T_("auto_approvals_not_offered", "Not offered in this network."));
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
    today_->set_visible(content && snapshot->today_count > 0);
    if (!content) return;
    today_->set_text(Format(T_("auto_approvals_today", "Today: {}"), snapshot->today_count));
    const ReadWords words{T_("auto_approvals_none", "Nothing was approved automatically."),
                          T_("auto_approvals_history_failed", "Couldn’t load the history.")};
    const ReadView view = snapshot->history_read ? ReadViewOf(*snapshot->history_read, words,
                                                              UnavailableLine(words), LockedLine())
                                                 : UnavailableView(words);
    historyRead_.Show(view);
    partial_->set_visible(view.body == ReadBody::Content && !snapshot->history_complete);
  }

  void ShowReview(const urnet::SidecarAutoApprovalReview& review, bool saving) {
    first_->set_visible(!review.can_save);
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
  KeyedGroup modes_;
  Gtk::Label* refuses_ = nullptr;
  Gtk::Label* historyTitle_ = nullptr;
  Gtk::Label* today_ = nullptr;
  HeadRead historyRead_;
  Gtk::Label* partial_ = nullptr;
  Gtk::Label* first_ = nullptr;
  DisclosureView text_;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(int count) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.mode_id = count ? urnet::SidecarAutoApprovalAuto : urnet::SidecarAutoApprovalAsk;
  snapshot.auto_offered = true;
  snapshot.can_change = true;
  snapshot.today_count = count ? 3 : 0;
  snapshot.history_read = SampleRead<urnet::SidecarReadState>(count ? "content" : "empty");
  urnet::SidecarAutoApprovalRowList rows;
  for (int i = 0; i < count; ++i) {
    Approved approved;
    approved.key = std::to_string(i);
    approved.action_id = i % 2 ? "fetch_unlisted_url" : "mail_send";
    approved.at_millis = 1'766'000'000'000;
    approved.device_name = "studio";
    rows.push_back(approved);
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
