// SPDX-License-Identifier: MPL-2.0
#include "sidecar/burner/LoginEnd.hpp"

#include <utility>
#include <vector>

#include "I18n.hpp"

namespace urnw::sidecar::burner {
namespace {

using End = urnet::SidecarMailLoginEnd;

bool Runs(const std::optional<urnet::SidecarMailTask>& task) {
  return task && task->state == urnet::SidecarMailTaskRunning;
}
bool Ended(const std::optional<urnet::SidecarMailTask>& task) {
  return task && task->state == urnet::SidecarMailTaskDone;
}

Gtk::Label* MakeLine() {
  auto* label = MakeNote({});
  label->set_margin(0);
  label->set_visible(false);
  return label;
}

void Put(Gtk::Label& label, const std::string& words) {
  if (label.get_text().raw() != words) label.set_text(words);
  label.set_visible(!words.empty());
}

// Why the lists weren't left. The burn goes on whatever it is.
std::string WhyWords(const std::string& reasonId) {
  if (reasonId == urnet::SidecarMailEndReasonNoAnswer) {
    return T_("burner_end_unsubscribe_no_answer",
              "The list didn’t answer, so you may still be subscribed.");
  }
  if (reasonId == urnet::SidecarMailEndReasonOffline) {
    return T_("burner_end_unsubscribe_offline",
              "Couldn’t reach the list, so you’re still subscribed.");
  }
  return T_("burner_end_unsubscribe_refused", "The list refused to unsubscribe you.");
}

}  // namespace

LoginEndSheet::LoginEndSheet(Gtk::Widget& over, Send act, std::function<bool()> asks,
                             std::function<void(const std::string& url)> openSite)
    : Sheet(over, T_("burner_login_done", "Done with this login")),
      act_(std::move(act)),
      openSite_(std::move(openSite)) {
  EnsureBurnerCss();
  steps_ = Gtk::make_managed<Group>();
  content_.append(*steps_);
  kept_ = MakeLine();
  content_.append(*kept_);
  bounces_ = MakeLine();
  content_.append(*bounces_);
  auto* card = Gtk::make_managed<Group>();
  account_ = Gtk::make_managed<Row>();
  account_->ShowWhole();
  card->Add(*account_);
  content_.append(*card);
  read_ = Gtk::make_managed<ReadBox>(content_, 3);
  read_->OnRetry([this] {
    act_([entry = entryId_](const Controller& c) { c.reviewEnd(entry); });
  });
  column().append(*read_);
  said_ = MakeLine();
  column().append(*said_);
  SetFoot({T_("burner_end_confirm", "Burn address and delete login"),
           [this, asks = std::move(asks)] {
             if (!asks()) return;
             act_([entry = entryId_, version = version_](const Controller& c) {
               c.endLogin(entry, version);
             });
           },
           true});
}

void LoginEndSheet::Show(const End& end) {
  entryId_ = end.entry_id;
  version_ = end.version;
  const std::string site = InSentence(end.site);
  SetHeading(end.site.empty()
                 ? std::string(T_("burner_login_done", "Done with this login"))
                 : Format(T_("burner_login_done_title", "Done with {}?"), site));
  ReadWords words;
  words.empty = T_("burner_category_login_unavailable", "Login isn’t available.");
  words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
  const ReadView view = ViewOf(end.read, words);
  read_->Show(view);
  DrawSteps(end);

  std::vector<std::string> logins;
  if (end.kept_for) {
    for (const std::string& login : *end.kept_for) logins.push_back(InSentence(login));
  }
  std::string names;
  for (const std::string& login : logins) names += (names.empty() ? "" : ", ") + login;
  Put(*kept_, names.empty()
                  ? std::string()
                  : Format(T_("burner_end_kept",
                              "{0} stays, because it’s used for other logins too: {1}"),
                           AddressText(end.address), names));
  Put(*bounces_, end.burn == urnet::SidecarMailEndSkipped ? std::string() : BouncesWords());
  // the site keeps its own account of the person, which nobody but them can end
  account_->SetTitle(Format(
      T_("burner_end_account",
         "Your account at {} is still there. To delete it, open the site first."),
      site));
  if (siteUrl_ != end.site_url) {
    siteUrl_ = end.site_url;
    if (siteUrl_.empty()) {
      account_->SetValue({});
    } else {
      account_->SetAction(
          {T_("burner_end_open", "Open site"), [this] { openSite_(siteUrl_); }});
    }
  }

  // a step that failed says so on its line, and an unlock that didn't come has none
  const bool failed = end.task && !Runs(end.task) && !Ended(end.task) && !end.task->state.empty();
  const std::string errorId = failed ? end.task->error_id : std::string();
  const bool said = end.unsubscribe == urnet::SidecarMailEndFailed ||
                    end.burn == urnet::SidecarMailEndFailed ||
                    end.delete_ == urnet::SidecarMailEndFailed;
  const std::string unlock = UnlockText(errorId);
  Put(*said_, !unlock.empty()  ? unlock
              : failed && !said ? std::string(Say_(ChangeRefusalWords(
                                      end.task->state == urnet::SidecarMailTaskRefused
                                          ? errorId
                                          : std::string())))
                                : std::string());
  if (Ended(end.task)) {
    if (!done_) SetSheetDone(*this, {T_("done", "Done"), [this] { close(); }});
    done_ = true;
    return;
  }
  primary()->set_label(failed ? T_("try_again", "Try again")
                       : end.burn == urnet::SidecarMailEndSkipped
                           ? T_("burner_end_confirm_kept", "Delete login")
                           : T_("burner_end_confirm", "Burn address and delete login"));
  SetButtonBusy(*primary(), Runs(end.task));
  primary()->set_sensitive(view.body == ReadBody::Content && end.can_end && !Runs(end.task));
}

// Always in this order, and no line for a step that has nothing to do.
void LoginEndSheet::DrawSteps(const End& end) {
  if (!drawnSteps_.Changes(JoinParts({end.unsubscribe, end.burn, end.delete_,
                                      end.unsubscribe_reason_id, end.site, end.address}))) {
    return;
  }
  steps_->Clear();
  const auto step = [this](const std::string& state, const std::string& todo,
                           const std::string& done, const std::string& failed) {
    if (state.empty() || state == urnet::SidecarMailEndSkipped) return;
    auto* row = Gtk::make_managed<Row>(state == urnet::SidecarMailEndDone ? done : todo);
    row->ShowWhole();
    row->SetNoteLines(-1);
    if (state == urnet::SidecarMailEndDone) row->SetStatus(Dot::Good, T_("done", "Done"));
    if (state == urnet::SidecarMailEndWorking) row->SetBusy(true);
    if (state == urnet::SidecarMailEndFailed) row->SetNote(failed);
    steps_->Add(*row);
  };
  step(end.unsubscribe,
       Format(T_("burner_end_unsubscribe", "Unsubscribe from {}’s lists"), InSentence(end.site)),
       T_("burner_cleanup_unsubscribed", "Unsubscribed"), WhyWords(end.unsubscribe_reason_id));
  step(end.burn, Format(T_("burner_end_burn", "Burn {}"), AddressText(end.address)),
       T_("burner_end_burned", "Address burned"),
       T_("burner_end_burn_failed",
          "Couldn’t burn the address. The login stays until it’s burned."));
  step(end.delete_, T_("burner_end_delete", "Move the login to Trash for 30 days"),
       T_("burner_end_deleted", "Login in Trash for 30 days"),
       T_("burner_end_delete_failed", "Couldn’t move the login to Trash."));
}

TrashedLogins::TrashedLogins(std::function<void(const std::string& entryId)> putBack)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8),
      putBack_(std::move(putBack)),
      fold_(T_("burner_in_trash", "In Trash"), rows_) {
  said_ = MakeLine();
  append(*said_);
  fold_.SetOpen(false, true);
  fold_.onChosen = [this](bool open) {
    open_ = open;
    fold_.SetOpen(open_, true);
  };
  append(fold_);
  set_visible(false);
}

void TrashedLogins::Show(const std::optional<urnet::SidecarMailTrashedLoginList>& trash,
                         const std::optional<urnet::SidecarMailTask>& task,
                         bool returnedBurned) {
  const std::string failed = TaskText(
      task, {{"burner_category_write_unknown",
              "Couldn’t confirm the change. Check the category before trying again."},
             ChangeRefusalWords});
  Put(*said_, !failed.empty()  ? failed
              : returnedBurned ? std::string(T_("burner_login_back_burned",
                                                "The login is back. Its address stays burned."))
                               : std::string());
  std::vector<KeyedRows::Item> rows;
  if (trash) {
    for (const auto& login : *trash) {
      rows.push_back({login.key, std::to_string(login.version) + (Runs(task) ? "w" : ""),
                      [this, login, working = Runs(task)](Row& row) {
                        row.SetTitle(LoginTitle(login.name, {}, login.address));
                        row.ShowWhole();
                        row.SetNote(Format(T_("burner_login_trash_ends", "Deleted for good on {}"),
                                           DateText(login.ends_millis)));
                        if (login.can_put_back) {
                          row.SetAction({T_("burner_put_back", "Put back"),
                                         [this, key = login.key] { putBack_(key); }});
                        } else {
                          row.SetValue({});
                        }
                        row.set_sensitive(!working);
                      }});
    }
  }
  fold_.SetCount(static_cast<int64_t>(rows.size()));
  fold_.set_visible(!rows.empty());
  rows_.Show(rows);
  set_visible(!rows.empty() || said_->get_visible());
}

}  // namespace urnw::sidecar::burner
