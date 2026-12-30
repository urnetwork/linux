// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/LeftOpenScreen.hpp"

#include <algorithm>
#include <set>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/Measure.hpp"
#include "sidecar/MoreBelow.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/EffectCard.hpp"

namespace urnw::sidecar::bot {
namespace {

using Snapshot = urnet::SidecarLeftOpenSnapshot;
using Controller = urnet::SidecarLeftOpenViewController;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string Counted(const std::string& name, int64_t count) {
  return Format(T_("bot_sessions_group_count", "{0} ({1})"), name, CountText(count));
}

std::string GroupWords(const urnet::SidecarLeftOpenGroup& group) {
  if (group.kind == urnet::SidecarLeftOpenWaiting) return T_("bot_thr_waiting", "Waiting on you");
  if (group.kind == urnet::SidecarLeftOpenOthers) return T_("bot_thr_others", "Waiting on others");
  if (group.kind == urnet::SidecarLeftOpenClosed) return T_("bot_thr_closed", "Recently closed");
  if (group.kind == urnet::SidecarLeftOpenDropped) return T_("bot_thr_dropped", "Dropped");
  const std::string repository = Shown(group.repository);
  if (group.kind == urnet::SidecarLeftOpenBacklog) {
    return Format(T_("bot_thr_backlog", "Older work in {}"), InSentence(repository));
  }
  return repository.empty() ? std::string(T_("plan_other", "Other")) : repository;
}

// What an item is besides open. "" for that.
std::string StateWords(const std::string& state) {
  if (state == urnet::SidecarLeftOpenStateFinishing) return T_("bot_thr_finishing", "Finishing");
  if (state == urnet::SidecarLeftOpenStateGone)
    return T_("bot_thr_lost", "Its branch or folder is gone");
  return {};
}

// What became of an agent's action that the person dropped. "" for anything else.
std::string DropWords(const urnet::SidecarLeftOpenRow& row) {
  if (row.drop_unconfirmed)
    return T_("bot_thr_drop_unconfirmed",
              "The request is taken back. The other device hasn’t confirmed it yet.");
  if (row.closed_by == "taken_back") return T_("bot_thr_drop_taken", "Its request was taken back.");
  if (row.closed_by == "started")
    return T_("bot_thr_drop_late", "The action had already started.");
  return {};
}

// Why a decision wasn't made, by its SidecarLeftOpenOutcome* id.
std::string FailureWords(const std::string& outcome) {
  if (outcome == urnet::SidecarLeftOpenOutcomeChanged)
    return T_("bot_thr_changed",
              "It changed since this was "
              "shown, and nothing was done. "
              "Read it again.");
  if (outcome == urnet::SidecarLeftOpenOutcomeOffline)
    return T_("bot_thr_offline",
              "You’re offline. Nothing was "
              "done.");
  if (outcome == urnet::SidecarLeftOpenOutcomeUnknown)
    return T_("bot_thr_unsure",
              "No answer came, so this may "
              "be done. Look at the list "
              "before you try again.");
  return T_("bot_thr_refused", "This couldn’t be done. Read it again.");
}

// What came of a decision whose review closed.
std::string OutcomeWords(const urnet::SidecarLeftOpenOutcome& outcome) {
  const std::string title = Shown(outcome.title);
  if (outcome.outcome_id != urnet::SidecarLeftOpenOutcomeDone) {
    return JoinFacts({title, FailureWords(outcome.outcome_id)});
  }
  if (outcome.verb == urnet::SidecarLeftOpenDrop) {
    return Format(T_("bot_thr_done_drop", "Dropped: {}"), InSentence(title));
  }
  if (outcome.verb == urnet::SidecarLeftOpenRestore) {
    return Format(T_("bot_thr_done_restore", "Restored: {}"), InSentence(title));
  }
  return Format(T_("bot_thr_done_finish", "Finished: {}"), InSentence(title));
}

std::string VerbWords(const urnet::SidecarLeftOpenReview& review) {
  if (review.verb == urnet::SidecarLeftOpenDrop) return T_("bot_thr_drop", "Drop");
  if (review.verb == urnet::SidecarLeftOpenRestore) return T_("bot_thr_restore", "Restore");
  return FinishWords(review.kind);
}

// Why a review can't be made as it is. "" for nothing in its way.
std::string BlockedWords(const urnet::SidecarLeftOpenReview& review) {
  const std::string& blocked = review.blocked_id;
  const bool practice = review.need_id == urnet::SidecarLeftOpenNeedPractice;
  if (blocked.empty()) {
    return practice && !review.can_set_practice
               ? T_("bot_thr_one_repository", "Choose a practice in each repository first")
               : "";
  }
  if (blocked == "answer") return T_("bot_thr_blocked_answer", "Choose or write an answer first.");
  if (blocked == "no_session")
    return T_("bot_thr_blocked_session", "Its run isn’t open on this device.");
  if (blocked == "run_busy")
    return T_("bot_thr_blocked_busy", "Its run isn’t open here, or it’s working.");
  // a device's name, which may not be known here
  const std::string device =
      review.blocked_text.empty() ? T_("burner_provider_other_device", "another device")
                                  : InSentence(Shown(review.blocked_text));
  if (blocked == "open_harness")
    return Format(T_("bot_thr_blocked_harness", "No harness with URnetwork is open on {}."),
                  device);
  if (blocked == "practice") {
    return review.can_set_practice
               ? T_("bot_thr_blocked_practice", "Choose how this repository’s work is finished.")
               : T_("bot_thr_one_repository", "Choose a practice in each repository first");
  }
  if (blocked == "approval")
    return T_("bot_thr_blocked_approval", "Decide its request first.");
  if (blocked == "changed")
    return T_("bot_thr_blocked_changed",
              "This changed since it was found. Open it alone to see how.");
  if (blocked == "unreadable")
    return T_("bot_thr_blocked_unreadable", "Its repository can’t be read on this device now.");
  const std::string where = InSentence(Shown(review.blocked_text));
  if (blocked == "agent_folder")
    return Format(T_("bot_thr_blocked_agent_folder",
                     "{} isn’t in your network’s storage. Ask the agent that left this to merge it "
                     "there."),
                  where);
  if (blocked == "returning")
    return Format(T_("bot_thr_blocked_returning",
                     "It’s on its way back to {}, which goes on with it by itself."),
                  device);
  if (blocked == "enclave")
    return Format(T_("bot_thr_blocked_enclave", "The enclave {} can’t be reached now."), where);
  if (blocked == "other_device")
    return Format(T_("bot_thr_blocked_other_device", "Only {} can restore this. Do it there."),
                  device);
  if (blocked == "needs_branch")
    return Format(T_("bot_thr_blocked_needs_branch",
                     "The changes in {} aren’t on a branch of their own, so they can’t be merged "
                     "yet."),
                  where);
  if (blocked == "other_first")
    return Format(T_("bot_thr_blocked_other_first", "Other work goes into {} first."), where);
  return T_("sidecar_state_unavailable", "Not available right now");
}

// A fact of a review, by the core's name for it. One that a newer core gives and this app
// can't say is not left out.
std::string NoteWords(const urnet::SidecarLeftOpenNote& note) {
  const std::string text = InSentence(Shown(note.text));
  const std::string count = CountText(note.count);
  const std::string& id = note.id;
  if (id == "continue_run")
    return Format(T_("bot_thr_note_continue", "The run goes on with: {}"), text);
  if (id == "default_stands")
    return Format(T_("bot_thr_note_stands", "Already going on with: {}"), text);
  if (id == "question_dropped")
    return Format(T_("bot_thr_note_question_dropped",
                     "The question is dropped and its run doesn’t "
                     "go on. You can restore it for {} days."),
                  count);
  if (id == "fixed")
    return Format(T_("bot_thr_note_fixed", "Marks it fixed. Runs that reported it: {}."), count);
  if (id == "reopened") return T_("bot_thr_note_reopened", "Opens it again.");
  if (id == "reopened_pull")
    return T_("bot_thr_note_reopened_pull",
              "Opens it again. Its pull request stays as it is on its "
              "host.");
  // of an open jj change too: its branch and files are jj's, and stay
  if (id == "pull_dropped" || id == "change_dropped") {
    return Format(T_("bot_thr_note_pull_dropped",
                     "Drops only this entry, no branch or file. You can restore it for {} days."),
                  count);
  }
  if (id == "pull_open")
    return T_("bot_thr_note_pull_open", "The pull request stays open. Close it on its host.");
  if (id == "pull_left")
    return Format(T_("bot_thr_note_pull_left", "Pull request {} stays open."), text);
  if (id == "pull_closes")
    return Format(T_("bot_thr_note_pull_closes",
                     "After this you’re asked to close pull request {}. "
                     "Restore can’t reopen it."),
                  text);
  if (id == "action_dropped")
    return T_("bot_thr_note_action_dropped",
              "An approval given later does nothing. The agent has to ask again.");
  if (id == "drop_waits")
    return Format(T_("bot_thr_note_waits", "{} does this, and asks there first."), text);
  if (id == "archived")
    return Format(T_("bot_thr_note_archived",
                     "Archived for {0} days, except ignored files. Only {1} "
                     "can restore it."),
                  count, text);
  if (id == "restores")
    return Format(T_("bot_thr_note_restores", "Comes back on {}, over no other work."), text);
  if (id == "archive_bytes") {
    return Format(T_("bot_thr_note_archive_bytes", "The archive takes {}."),
                  StoredSize(note.count));
  }
  if (id == "standing")
    return Format(T_("bot_thr_note_standing", "{} finishes without asking."), text);
  if (id == "archive_partial")
    return T_("bot_thr_note_archive_partial",
              "The repository is too large to archive whole. To restore this, you need the "
              "repository too.");
  if (id == "enclave_ends")
    return Format(T_("bot_thr_note_enclave_ends",
                     "You can restore this only until the enclave {} is stopped."),
                  text);
  if (id == "stays_open")
    return Format(T_("bot_thr_note_stays_open", "{} stays open. Open it alone to see why."), text);
  std::string words = id;
  for (char& letter : words) {
    if (letter == '_') letter = ' ';
  }
  return JoinFacts({Shown(words), Shown(note.text)});
}

// "" for no bytes.
std::string SizeWords(int64_t bytes) { return bytes > 0 ? StoredSize(bytes) : std::string(); }

// What a line's text is.
std::string EffectWords(const urnet::SidecarLeftOpenEffect& effect) {
  std::string kind;
  if (effect.kind == urnet::SidecarLeftOpenEffectCommitFile) {
    kind = T_("bot_thr_effect_commit_file", "Will be committed");
  } else if (effect.kind == urnet::SidecarLeftOpenEffectCheck) {
    kind = T_("bot_thr_effect_check", "Check");
  } else if (effect.kind == urnet::SidecarLeftOpenEffectCommand) {
    kind = T_("bot_thr_effect_command", "Command");
  } else if (effect.kind == urnet::SidecarLeftOpenEffectIgnoredFile) {
    kind = T_("bot_thr_effect_ignored", "Ignored, not archived");
  } else if (effect.kind == urnet::SidecarLeftOpenEffectCommit) {
    kind = T_("bot_thr_effect_commit", "Commit");
  } else if (effect.kind == urnet::SidecarLeftOpenEffectStash) {
    kind = T_("bot_thr_effect_stash", "Stash");
  } else if (effect.kind == urnet::SidecarLeftOpenEffectOther) {
    kind = T_("bot_thr_effect_other", "Your words");
  }
  std::string change;
  if (effect.change == "untracked") change = T_("bot_thr_change_untracked", "Untracked");
  if (effect.change == "staged") change = T_("bot_thr_change_staged", "Staged");
  if (effect.change == "unstaged") change = T_("bot_thr_change_unstaged", "Not staged");
  if (effect.change == "staged_unstaged") change = T_("bot_thr_change_partly", "Partly staged");
  return JoinFacts({kind, change, effect.deleted ? T_("bot_thr_change_deleted", "Deleted") : ""});
}

std::string UntilWords(int64_t atMillis) {
  return atMillis > 0 ? Format(T_("bot_thr_until", "Until {}"), DayText(atMillis)) : std::string();
}

// The conflict first, then what is done and where.
std::string StepWords(const urnet::SidecarLeftOpenStep& step) {
  const std::string branch = InSentence(Shown(step.branch));
  const std::string target = InSentence(Shown(step.target));
  std::string act;
  if (step.practice == urnet::SidecarLeftOpenPracticePull) {
    act = Format(T_("bot_thr_step_pull", "Pull request from {0} to {1}"), branch, target);
  } else if (step.remote.empty()) {
    act = Format(T_("bot_thr_step_merge", "Merge {0} into {1}"), branch, target);
  } else {
    act = Format(T_("bot_thr_step_push", "Merge {0} into {1}, then push to {2}"), branch, target,
                 InSentence(Shown(step.remote)));
  }
  return JoinFacts({step.conflict ? T_("bot_thr_step_conflict", "Conflict to resolve") : "", act,
                    Shown(step.destination),
                    step.update ? T_("bot_thr_step_update", "Brought up to date first") : "",
                    step.after_branch.empty()
                        ? std::string()
                        : Format(T_("bot_thr_step_after", "After {} is merged"),
                                 InSentence(Shown(step.after_branch))),
                    Shown(step.where), Shown(step.session)});
}

Gtk::Label* MakeUntrusted() {
  auto* chip = MakeChip(T_("bot_thr_untrusted", "Untrusted content"), Tone::Caution);
  chip->set_halign(Gtk::Align::START);
  chip->set_visible(false);
  return chip;
}

Gtk::Label* MakeHeading() {
  auto* label = MakeOutside({});
  g_object_set(label->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_HEADING, nullptr);
  label->set_visible(false);
  return label;
}

void Say(Gtk::Label& label, const std::string& text) {
  SetWords(label, text);
  label.set_visible(!text.empty());
}

std::string Undashed(std::string id) {
  id.erase(std::remove(id.begin(), id.end(), '-'), id.end());
  return id;
}

// How many runs report one problem, in its row and over the list of them.
std::string ReportsText(int64_t count) {
  return Format(TN_("bot_thr_run_reports", "{} run reports this problem",
                    "{} runs report this problem", static_cast<unsigned long>(count)),
                CountText(count));
}

}  // namespace

std::string FinishWords(const std::string& kind) {
  if (kind == urnet::SidecarLeftOpenProblem) return T_("bot_thr_fixed", "Fixed");
  if (kind == urnet::SidecarLeftOpenQuestion) return T_("bot_thr_reply", "Reply");
  return T_("bot_thr_finish", "Finish");
}

LeftOpenScreen::LeftOpenScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("bot_thr_title", "Left open"), std::move(link)),
      asked_(LeftOpenItemOf(context.route)),
      opened_(asked_.item.empty()),
      rows_(ListWindow::Newest::Top, T_("bot_thr_title", "Left open")),
      requests_(*this, context, link_),
      waits_(*this, context, link_, false),
      effects_(ListWindow::Newest::Top, T_("bot_thr_review", "Review")),
      question_({[this](int64_t part, int64_t option, bool chosen) {
                   Act([=](const Controller& c) { c.choose(part, option, chosen); });
                 },
                 [this](int64_t part, bool chosen, const std::string& text) {
                   Act([=](const Controller& c) { c.setOther(part, chosen, text); });
                 }}) {
  head_.SetUnder(12);
  head_.AddCard(said_);
  head_.AddCard(kept_);
  head_.AddCard(requests_);
  head_.AddBlock(waits_);
  using Providers = urnet::SidecarModelProvidersViewController;
  auto* providers = &Hold<Providers, urnet::SidecarModelProvidersSnapshot>(
      [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return sidecar.openModelProvidersViewController(api);
      },
      [this](const urnet::SidecarModelProvidersSnapshot* snapshot) {
        if (providers_) providers_->Show(snapshot);
      });
  providers_ = Gtk::make_managed<ProviderCards>(
      [providers](std::function<void(const Providers&)> act) { providers->Act(std::move(act)); },
      false,
      [this](const std::string& provider) { this->context().open(ProvidersRoute(provider)); });
  head_.AddBlock(*providers_);
  head_.AddBlock(person_);
  Hold<urnet::SidecarGitViewController, urnet::SidecarGitSnapshot>(
      [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return sidecar.openGitViewController(api);
      },
      [this](const urnet::SidecarGitSnapshot* snapshot) { person_.Show(snapshot); });
  search_ =
      MakeSearch(T_("bot_thr_search", "Search what’s left open"), [this](const std::string& query) {
        query_ = query;
        Act([group = group_, query](const Controller& c) { c.search(group, query); });
      });
  search_->set_visible(false);
  head_.AddBlock(*search_);
  groups_ =
      Gtk::make_managed<Filters>(T_("bot_thr_title", "Left open"), [this](const std::string& id) {
        group_ = id == group_ ? std::string() : id;
        Act([group = group_, query = query_](const Controller& c) { c.search(group, query); });
      });
  groups_->set_visible(false);
  head_.AddBlock(*groups_);
  head_.AddCard(none_);
  head_.AddCard(batches_);
  head_.AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.retry(); }); });

  rows_.failed = T_("something_went_wrong", "Something went wrong.");
  rows_.MakeCards([this](Row& row, const RowT& value) { DrawRow(row, value); },
                  [this](const RowT& value) { return GroupName(value.group_key); });
  rows_.SetHead(head_);
  rows_.onOlder = [this] { Act([](const Controller& c) { c.loadOlder(); }); };
  rows_.onNewer = [this] { Act([](const Controller& c) { c.loadNewer(); }); };
  rows_.onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };
  SetBody(rows_);

  MakeItem();
  MakeReview();

  footSaid_.add_css_class("ur-sc-detail");
  footSaid_.set_wrap(true);
  footSaid_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  footSaid_.set_xalign(0);
  g_object_set(footSaid_.gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_STATUS, nullptr);
  footBox_.append(footSaid_);
  footBox_.append(more_);
  footBox_.append(foot_);

  Open([](const urnet::Sidecar& sidecar,
          const urnet::Api& api) { return sidecar.openLeftOpenViewController(api); },
       // the person looks at the list, not only at how much there is
       [](const Controller& c) { c.setLooking(true); });
  signal_unmap().connect([this] { Act([](const Controller& c) { c.setLooking(false); }); });
  // the rows' times
  minute_ = Glib::signal_timeout().connect_seconds(
      [this] {
        if (get_mapped() && shown_) rows_.RedrawRows();
        return true;
      },
      60);
}

LeftOpenScreen::~LeftOpenScreen() { minute_.disconnect(); }

void LeftOpenScreen::MakeItem() {
  inner().AddCard(gone_);
  untrusted_ = MakeUntrusted();
  inner().AddBlock(*untrusted_);
  title_ = MakeHeading();
  inner().AddBlock(*title_);
  inner().AddCard(dropped_);
  inner().AddCard(facts_);
  inner().AddCard(held_);
  runsTitle_ = inner().AddTitle({});
  runsTitle_->set_visible(false);
  inner().AddCard(runs_);
  inner().AddCard(paths_);
}

void LeftOpenScreen::MakeReview() {
  reviewHead_.SetUnder(12);
  reviewUntrusted_ = MakeUntrusted();
  reviewHead_.AddBlock(*reviewUntrusted_);
  reviewTitle_ = MakeHeading();
  reviewHead_.AddBlock(*reviewTitle_);
  reviewHead_.AddBlock(reviewRead_);
  reviewRead_.OnRetry([this] { Act([](const Controller& c) { c.retryReview(); }); });
  reviewHead_.AddCard(counts_);
  reviewHead_.AddBlock(notes_);
  practice_ = Gtk::make_managed<Choice>(
      T_("bot_thr_blocked_practice", "Choose how this repository’s work is finished."),
      std::vector<Option>{
          {urnet::SidecarLeftOpenPracticeMerge, T_("bot_thr_merge", "Merge and push")},
          {urnet::SidecarLeftOpenPracticePull, T_("bot_thr_pull", "Open a pull request")}},
      [this](const std::string& practice) {
        if (!review()) return;
        Act([practice, version = review()->version](const Controller& c) {
          c.setPractice(version, practice);
        });
      });
  reviewHead_.AddBlock(*practice_);
  reviewHead_.AddBlock(question_);
  answer_ = Gtk::make_managed<AnswerField>(
      T_("bot_thr_reply", "Reply"), [this](const std::string& answer) {
        Act([answer](const Controller& c) { c.setAnswer(answer); });
      });
  reviewHead_.AddBlock(*answer_);
  closePull_ = Gtk::make_managed<Row>(T_("bot_thr_close_pull", "Close the pull request too"));
  closePull_->ShowWhole();
  changes_.Add(*closePull_);
  always_ = Gtk::make_managed<Row>(T_("bot_thr_always", "Always for this repository"));
  always_->ShowWhole();
  changes_.Add(*always_);
  reviewHead_.AddCard(changes_);
  searchReview_ = MakeSearch(
      T_("bot_thr_review_search", "Search this review"), [this](const std::string& query) {
        reviewQuery_ = query;
        if (!review() || review()->query == query) return;
        Act([kind = review()->filter, query](const Controller& c) { c.searchReview(kind, query); });
      });
  reviewHead_.AddBlock(*searchReview_);
  kinds_ =
      Gtk::make_managed<Filters>(T_("bot_thr_review", "Review"), [this](const std::string& kind) {
        if (!review()) return;
        Act([kind = kind == review()->filter ? std::string() : kind,
             query = reviewQuery_](const Controller& c) { c.searchReview(kind, query); });
      });
  reviewHead_.AddBlock(*kinds_);

  effects_.failed = T_("something_went_wrong", "Something went wrong.");
  effects_.MakeCards([](Row&, const Effect&) {});
  effects_.make = [] { return Gtk::make_managed<EffectCard>(); };
  effects_.draw = [this](Gtk::Widget& card, const Effect& effect, const std::string&) {
    DrawEffect(card, effect);
  };
  effects_.SetHead(reviewHead_);
  effects_.onOlder = [this] { Act([](const Controller& c) { c.loadOlderOfReview(); }); };
  effects_.onNewer = [this] { Act([](const Controller& c) { c.loadNewerOfReview(); }); };
  effects_.onAtNewest = [this](bool at) {
    Act([at](const Controller& c) { c.setAtNewestOfReview(at); });
  };
  effects_.set_vexpand(true);
  reviewCover_.set_child(effects_);
  reviewMore_ = MakeMoreBelow([this] { effects_.JumpToFoot(); });
  reviewMore_->add_css_class("on-page");
  reviewMore_->set_visible(false);
  reviewCover_.add_overlay(*reviewMore_);
  reviewCover_.signal_get_child_position().connect(
      [this](Gtk::Widget* child, Gdk::Rectangle& at) {
        if (child != reviewMore_) return false;
        const int wide = reviewCover_.get_width(), high = reviewCover_.get_height();
        const int line = MeasureOf(*reviewMore_, Gtk::Orientation::VERTICAL, wide, true);
        // no line over it is cut in part
        const int from = std::max(
            static_cast<int>(WholeLinesTo(effects_, reviewCover_, std::max(high - line, 0))), 0);
        at = Gdk::Rectangle(0, from, wide, high - from);
        return true;
      },
      false);
  effects_.onPlace = [this](double viewEnd, double height, bool isThrough) {
    if (!reviewIsWhole_) return;
    const bool waited = seen_.isWaiting();
    seen_.LaidOut(viewEnd, height, isThrough);
    ShowMoreOfReview();
    if (reviewMore_->get_visible()) reviewCover_.queue_allocate();
    if (seen_.isWaiting() != waited) DrawFoot();
  };
}

void LeftOpenScreen::ShowMoreOfReview() {
  const bool isMore = reviewIsWhole_ && seen_.isMore();
  // the arrow keys go on from where it was
  if (!isMore && reviewMore_->has_focus()) effects_.child_focus(Gtk::DirectionType::TAB_FORWARD);
  reviewMore_->set_visible(isMore);
}

const LeftOpenScreen::Review* LeftOpenScreen::review() const {
  return shown_ && shown_->review ? &*shown_->review : nullptr;
}

void LeftOpenScreen::Draw(const Snapshot* snapshot) {
  if (snapshot) {
    groupNames_.clear();
    for (const auto& group : ValuesOf(snapshot->groups)) {
      groupNames_[group.key] = Counted(GroupWords(group), group.row_count);
    }
    group_ = snapshot->group_key;
  }
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  if (shown_) {
    shown_->rows.reset();
    if (shown_->review) shown_->review->rows.reset();
    rows_.Show(*snapshot);
    rows_.NameGroups();
    if (snapshot->review && snapshot->review->list) {
      effects_.ShowRows(*snapshot->review->list, snapshot->review->rows);
    }
    if (!opened_) {
      opened_ = true;
      Act([asked = asked_](const Controller& c) {
        if (asked.program.empty()) {
          c.openWork(asked.run, asked.agent, asked.item);
        } else {
          c.openProblem(asked.program, asked.item);
        }
      });
    }
  }
  DrawHead();
  if (review()) {
    DrawReview();
  } else if (shown_ && (shown_->item || shown_->opening || shown_->gone)) {
    DrawItem();
  } else {
    CloseInner();
  }
  DrawFoot();
}

// ---- the list ---------------------------------------------------------------------------

Glib::ustring LeftOpenScreen::GroupName(const std::string& key) const {
  const auto named = groupNames_.find(key);
  return named == groupNames_.end() ? std::string() : named->second;
}

void LeftOpenScreen::DrawHead() {
  const auto* shown = shown_ ? &*shown_ : nullptr;
  const bool content = shown && shown->read && shown->read->state == urnet::SidecarReadContent;
  const bool narrowed = shown && (!shown->query.empty() || !shown->group_key.empty());

  const std::string said = shown && shown->outcome ? OutcomeWords(*shown->outcome) : "";
  said_.Show(said);
  if (shown && shown->outcome && shown->outcome->number != outcome_) {
    outcome_ = shown->outcome->number;
    Announce(*this, said);
  }
  search_->set_visible(content && (shown->can_search || !query_.empty()));
  groups_->set_visible(content && shown->can_search);
  if (content && shown->can_search) {
    std::vector<Option> options;
    for (const auto& group : ValuesOf(shown->groups)) {
      options.push_back({group.key, GroupName(group.key)});
    }
    groups_->Show(options, narrowed && !shown->group_key.empty()
                               ? std::set<std::string>{shown->group_key}
                               : std::set<std::string>{});
  }
  none_.Show(content && shown->no_match ? T_("bot_agents_no_match", "Nothing here matches.") : "");

  // a batch takes a whole group, so it is offered only while all of it is listed; one of
  // the whole list is the page's own
  std::vector<urnet::SidecarLeftOpenGroup> batches;
  if (content && !narrowed) {
    for (const auto& group : ValuesOf(shown->groups)) {
      if (group.can_drop_all ||
          (group.finish_count > 1 && group.finish_count < shown->finish_count)) {
        batches.push_back(group);
      }
    }
  }
  std::vector<std::string> keys;
  for (const auto& group : batches) {
    keys.push_back(group.key + (group.can_drop_all ? "/drop" : "/finish"));
  }
  batches_.Show(keys, [&](Row& row, size_t index) {
    const auto& group = batches[index];
    row.SetTitle(
        Counted(GroupWords(group), group.can_drop_all ? group.row_count : group.finish_count));
    row.ShowWhole();
    // a key's act is always the same, and a button made anew would lose the focus
    if (row.has_css_class("ur-bot-batch")) return;
    row.add_css_class("ur-bot-batch");
    if (group.can_drop_all) {
      row.SetAction({T_("bot_thr_drop", "Drop"), [this, key = group.key] {
                       Act([key](const Controller& c) { c.dropAll(key); });
                     }});
    } else {
      row.SetAction({T_("bot_thr_all", "Finish all"), [this, key = group.key] {
                       Act([key](const Controller& c) { c.finishAll(key); });
                     }});
    }
  });
  // what this computer keeps isn't in the list, whatever became of the list's own read
  const std::string kept = shown ? KeptWords(shown->kept_id) : std::string();
  kept_.Show(kept.empty() ? std::vector<std::string>{} : std::vector<std::string>{"kept"},
             [&](Row& row, size_t) {
               row.SetTitle(kept);
               row.ShowWhole();
               row.SetValue(shown->kept_id == urnet::SidecarLeftOpenKeptWork
                                ? CountText(shown->kept_count)
                                : std::string());
               row.SetGo();
               row.OnPress([this] { context().open({"T85"}); });
             });
  ReadView read =
      ReadViewFor(shown, ReadWords{T_("bot_thr_zero", "Nothing left behind"),
                                   T_("something_went_wrong", "Something went wrong.")});
  // an empty list alone doesn't say that nothing is left behind: it only stays empty
  if (shown && shown->read && shown->read->state == urnet::SidecarReadEmpty &&
      !shown->nothing_left) {
    read.body = ReadBody::Content;
  }
  read_.Show(read);
}

// Its words, where it is, and since when it waits.
void LeftOpenScreen::DrawRow(Row& row, const RowT& value) {
  row.SetTitle(Shown(value.title));
  // a question and a problem say what they are in their title, where work has a name
  row.SetTitleLines(value.kind == urnet::SidecarLeftOpenWork ? 1 : 2);
  const std::string dropped = DropWords(value);
  const std::string facts = JoinFacts(
      {value.untrusted ? T_("bot_thr_untrusted", "Untrusted content") : "", StateWords(value.state),
       value.kind == urnet::SidecarLeftOpenProblem ? ReportsText(value.run_count) : std::string(),
       Shown(value.branch), Shown(value.device_name), Shown(value.from_name)});
  row.SetNote(dropped.empty() ? facts : facts.empty() ? dropped : facts + "\n" + dropped);
  if (value.amber && value.since_millis > 0) {
    row.SetStatus(Dot::Caution, AgoText(value.since_millis), true);
  } else {
    row.SetGo(AgoText(value.closed_millis > 0 ? value.closed_millis : value.since_millis));
  }
  row.OnPress([this, key = value.key] { Act([key](const Controller& c) { c.openItem(key); }); });
  const std::string open = !openKey().empty() && shown_ && shown_->item && shown_->item->row
                               ? shown_->item->row->key
                               : (review() ? review()->item_key : std::string());
  row.SetSelected(!open.empty() && open == value.key);
}

// ---- an item ----------------------------------------------------------------------------

void LeftOpenScreen::DrawItem() {
  ReadDevice();
  const auto* item = shown_->item && shown_->item->row ? &*shown_->item : nullptr;
  OpenInner(item ? "item " + item->row->key : std::string("item"), T_("bot_thr_title", "Left open"),
            [this] { Act([](const Controller& c) { c.back(); }); });
  const bool failed =
      !item && shown_->opening && shown_->read && shown_->read->state == urnet::SidecarReadFailed;
  gone_.Show(
      item              ? ""
      : failed          ? T_("something_went_wrong", "Something went wrong.")
      : shown_->opening ? T_("loading", "Loading...")
                        : T_("bot_thr_gone", "This isn’t open any more."),
      failed ? std::optional<Action>(Action{
                   T_("retry", "Retry"), [this] { Act([](const Controller& c) { c.retry(); }); }})
             : std::nullopt);
  untrusted_->set_visible(item && item->row->untrusted);
  Say(*title_, item ? Shown(item->row->title) : "");
  if (!item) {
    dropped_.Show("");
    facts_.Show({});
    held_.Show("");
    runsTitle_->set_visible(false);
    runs_.Show({}, {});
    paths_.Show({}, {});
    return;
  }
  const RowT& row = *item->row;
  dropped_.Show(DropWords(row));
  FactsCard::Facts facts;
  const auto add = [&facts](const char* label, const std::string& value) {
    if (value.find_first_not_of(" \t\n") != std::string::npos) facts.emplace_back(label, value);
  };
  add(T_("bot_thr_why", "Why it’s open"), Shown(item->why));
  add(T_("next", "Next"), JoinFacts({StateWords(row.state), Shown(item->next)}));
  add(T_("bot_thr_goes_on", "Going on with"), Shown(item->standing));
  if (row.closed_millis > 0) {
    add(T_("bot_agents_closed", "Closed"),
        JoinFacts({Shown(item->closed), AgoText(row.closed_millis)}));
  }
  if (row.can_restore) add(T_("bot_thr_restore", "Restore"), UntilWords(row.restore_until_millis));
  add(T_("programs_repository", "Repository"), Shown(row.repository));
  add(T_("templates_branch", "Branch"), Shown(row.branch));
  add(T_("bot_thr_folder", "Folder"), Shown(item->worktree));
  add(T_("device", "Device"), Shown(row.device_name));
  add(T_("bot_sessions_switch_from", "From"), Shown(row.from_name));
  if (row.since_millis > 0) add(T_("bot_thr_waiting", "Waiting on you"), AgoText(row.since_millis));
  facts_.Show(facts);

  const bool acts = row.can_finish || row.can_drop || row.can_restore ||
                    row.page_id == urnet::SidecarLeftOpenPagePrivacy || DraftRoute();
  held_.Show(!acts && row.closed_millis <= 0
                 ? T_("sidecar_state_unavailable", "Not available right now")
                 : "");

  const auto show = [](KeyedGroup& group, std::vector<std::string> lines) {
    // one line for each, however often it is named
    std::set<std::string> seen;
    std::vector<std::string> each;
    for (std::string& line : lines) {
      if (seen.insert(line).second) each.push_back(std::move(line));
    }
    group.Show(each, [&](Row& line, size_t index) {
      line.SetTitle(Shown(each[index]));
      line.ShowWhole();
    });
    return !each.empty();
  };
  const bool problem = row.kind == urnet::SidecarLeftOpenProblem;
  const bool runs = show(runs_, problem ? ValuesOf(item->run_ids) : std::vector<std::string>());
  runsTitle_->set_text(ReportsText(row.run_count));
  runsTitle_->set_visible(runs);
  show(paths_, ValuesOf(item->paths));
}

// ---- a review ---------------------------------------------------------------------------

void LeftOpenScreen::DrawReview() {
  const Review& now = *review();
  const std::string key = "review " + now.verb + " " + now.group_key + " " + now.item_key;
  if (key != reviewKey_) {
    reviewKey_ = key;
    reviewQuery_ = now.query;
    searchReview_->set_text(now.query);
  }
  OpenInner(
      key, VerbWords(now), [this] { Act([](const Controller& c) { c.back(); }); }, &reviewCover_);

  reviewUntrusted_->set_visible(now.untrusted);
  Say(*reviewTitle_, Shown(now.title));
  const std::string state = now.read ? now.read->state : "";
  const bool content = state == urnet::SidecarReadContent || state == urnet::SidecarReadEmpty;
  ReadView view =
      ReadViewFor(&now, ReadWords{"", T_("something_went_wrong", "Something went wrong.")});
  if (state == urnet::SidecarReadEmpty) view.body = ReadBody::Content;
  reviewRead_.Show(view);
  // what is loading asks for nothing yet, and what changed is read again
  seen_.Show(content ? key + " " + std::to_string(now.version) : std::string());
  reviewIsWhole_ = content && now.query.empty() && now.filter.empty();
  ShowMoreOfReview();
  effects_.Measure();

  // how much it takes: the conflicts first, then what is committed, or what is lost
  FactsCard::Facts facts;
  const auto add = [&facts](const char* label, int64_t count, const std::string& size = {}) {
    if (count > 0) facts.emplace_back(label, JoinFacts({CountText(count), size}));
  };
  if (content) {
    add(T_("bot_thr_conflicts", "Conflicts"), now.conflict_count);
    if (now.step_count > 1) add(T_("bot_thr_branches", "Branches"), now.step_count);
    add(T_("bot_thr_commit_files", "Files to commit"), now.commit_file_count);
    add(T_("bot_thr_commits", "Commits"), now.commit_count);
    add(T_("bot_thr_files", "Files"), now.file_count);
    add(T_("bot_thr_stashes", "Stashes"), now.stash_count);
    add(T_("bot_thr_ignored", "Ignored files, not archived"), now.ignored_count,
        SizeWords(now.ignored_bytes));
  }
  counts_.Show(facts);

  std::string notes;
  std::vector<std::string> lines;
  for (const auto& note : ValuesOf(now.notes)) {
    lines.push_back(NoteWords(note));
    notes += lines.back() + "\n";
  }
  if (notes != notesDigest_) {
    notesDigest_ = notes;
    while (auto* child = notes_.get_first_child()) notes_.remove(*child);
    for (const std::string& line : lines) notes_.append(*MakeNote(line));
  }
  notes_.set_visible(content && !lines.empty());

  practice_->set_visible(content && now.can_set_practice);
  practice_->Set(now.practice);
  const bool asks = content && now.question && !ValuesOf(now.question->parts).empty();
  question_.set_visible(asks);
  if (asks) question_.Set(*now.question, !now.confirming);
  const bool answers = content && !asks && now.need_id == urnet::SidecarLeftOpenNeedAnswer;
  answer_->set_visible(answers);
  if (answers) {
    answer_->Set(now.answer);
    answer_->set_sensitive(!now.confirming);
  }

  changes_.set_visible(content && (now.can_set_close_pull || now.can_set_always));
  closePull_->set_visible(now.can_set_close_pull);
  closePull_->SetSwitch(now.close_pull, [this](bool on) {
    if (!review()) return;
    Act([on, version = review()->version](const Controller& c) { c.setClosePull(version, on); });
  });
  always_->set_visible(now.can_set_always);
  always_->SetSwitch(now.always, [this](bool on) {
    if (!review()) return;
    Act([on, version = review()->version](const Controller& c) { c.setAlways(version, on); });
  });

  searchReview_->set_visible(content && now.can_search);
  kinds_->set_visible(content && now.can_search);
  if (content && now.can_search) {
    std::vector<Option> kinds;
    const auto kind = [&kinds](const char* id, const char* name, int64_t count) {
      if (count > 0) kinds.push_back({id, Counted(name, count)});
    };
    kind(urnet::SidecarLeftOpenEffectCommitFile, T_("bot_thr_commit_files", "Files to commit"),
         now.commit_file_count);
    kind(urnet::SidecarLeftOpenEffectCommit, T_("bot_thr_commits", "Commits"), now.commit_count);
    kind(urnet::SidecarLeftOpenEffectFile, T_("bot_thr_files", "Files"), now.file_count);
    kind(urnet::SidecarLeftOpenEffectStash, T_("bot_thr_stashes", "Stashes"), now.stash_count);
    kind(urnet::SidecarLeftOpenEffectIgnoredFile,
         T_("bot_thr_ignored", "Ignored files, not archived"), now.ignored_count);
    kinds_->Show(kinds,
                 now.filter.empty() ? std::set<std::string>{} : std::set<std::string>{now.filter});
  }
}

// One line of what a review does. What it is about shows whole, however long it is.
void LeftOpenScreen::DrawEffect(Gtk::Widget& card, const Effect& effect) {
  auto& made = static_cast<EffectCard&>(card);
  Row& row = made.row();
  if (effect.step) {
    row.SetTitle(Shown(effect.step->repository));
    row.SetNote(StepWords(*effect.step));
  } else if (effect.loss) {
    const auto& loss = *effect.loss;
    row.SetTitle(Shown(loss.title));
    row.SetNote(JoinFacts({Shown(loss.repository), Shown(loss.branch), Shown(loss.worktree),
                           Shown(loss.device_name), SizeWords(loss.archive_bytes),
                           UntilWords(loss.restore_until_millis)}));
  } else {
    // a command, a check or a path is confirmed as it stands there
    static const std::set<std::string> kExact = {
        urnet::SidecarLeftOpenEffectCommand, urnet::SidecarLeftOpenEffectCheck,
        urnet::SidecarLeftOpenEffectCommitFile, urnet::SidecarLeftOpenEffectFile,
        urnet::SidecarLeftOpenEffectIgnoredFile};
    if (kExact.count(effect.kind)) {
      row.SetExact(Shown(effect.text));
    } else {
      row.SetTitle(Shown(effect.text));
    }
    row.SetNote(
        JoinFacts({EffectWords(effect), Shown(effect.description), SizeWords(effect.byte_count)}));
  }
  const bool quotes = !effect.step && !effect.loss && !effect.preview.empty();
  made.Quote(quotes ? Shown(effect.preview) : std::string());
}

std::optional<Route> LeftOpenScreen::DraftRoute() const {
  if (!shown_ || !shown_->item || !shown_->item->row) return std::nullopt;
  const RowT& row = *shown_->item->row;
  const auto& paths = ValuesOf(shown_->item->paths);
  if (row.page_id != urnet::SidecarLeftOpenPageEditor || row.untrusted || paths.size() != 1 ||
      device_.empty() || device_ != Undashed(row.device_id)) {
    return std::nullopt;
  }
  // a link names its place itself, and any other path is in the agent's folder
  const bool link = paths.front().rfind("ur://", 0) == 0;
  const std::string agent = link || !row.agent_id.empty() ? row.agent_id : link_->agentId();
  if (paths.front().empty() || (!link && agent.empty())) return std::nullopt;
  return FileDraftRoute(link ? "" : agent, row.key, paths.front());
}

// Which device this is, once: the draft of another one is only there.
void LeftOpenScreen::ReadDevice() {
  const Attached attached = context().host.attached();
  if (deviceAsked_ || !attached.sidecar) return;
  deviceAsked_ = true;
  const Loops& loops = context().host.loops();
  loops.worker([this, sidecar = attached.sidecar, main = loops.main, alive = alive()] {
    main([this, id = Undashed(sidecar->getSidecarId()), alive] {
      if (alive.expired()) return;
      device_ = id;
      if (!shown_ || !shown_->item || shown_->review) return;
      DrawItem();
      DrawFoot();
    });
  });
}

// ---- the one thing that can be done now ---------------------------------------------------

void LeftOpenScreen::DrawFoot() {
  std::string said;
  std::vector<FootButton> more;
  std::vector<FootButton> buttons;
  const auto* shown = shown_ ? &*shown_ : nullptr;
  if (const Review* now = review()) {
    said = now->outcome_id.empty() ? BlockedWords(*now) : FailureWords(now->outcome_id);
    Action act;
    if (now->outcome_id == urnet::SidecarLeftOpenOutcomeChanged ||
        now->outcome_id == urnet::SidecarLeftOpenOutcomeRefused) {
      // what was shown is not so any more: it is read again before it can be confirmed
      act = {T_("retry", "Retry"), [this] { Act([](const Controller& c) { c.retryReview(); }); }};
    } else if (!now->query.empty() || !now->filter.empty()) {
      // all of it is listed before it can be confirmed
      act = {T_("bot_agents_show_all", "Show all"), [this] {
               reviewQuery_.clear();
               Act([](const Controller& c) { c.searchReview("", ""); });
               if (shown_ && shown_->review) shown_->review->query.clear();
               searchReview_->set_text("");
             }};
    } else if (now->can_review_answer) {
      act = {T_("bot_thr_review", "Review"), [this] {
               if (!review()) return;
               Act([version = review()->version](const Controller& c) { c.reviewAnswer(version); });
             }};
    } else {
      act = {VerbWords(*now),
             [this] {
               if (!review() || !seen_.isSeen()) return;
               Act([version = review()->version](const Controller& c) { c.confirm(version); });
             },
             false, now->can_confirm && !seen_.isWaiting()};
    }
    buttons.push_back({ButtonKind::Primary, std::move(act), now->confirming});
  } else if (shown && shown->item && shown->item->row) {
    const RowT& row = *shown->item->row;
    const auto ask = [this, key = row.key, revision = row.revision](auto act) {
      return [this, key, revision, act] {
        Act([key, revision, act](const Controller& c) { (c.*act)(key, revision); });
      };
    };
    if (row.can_recommend) {
      more.push_back(
          {ButtonKind::Secondary,
           {T_("bot_thr_recommended", "Use recommendation"), ask(&Controller::finishRecommended)}});
    }
    if (row.can_drop) {
      buttons.push_back(
          {ButtonKind::Secondary, {T_("bot_thr_drop", "Drop"), ask(&Controller::drop)}});
    }
    if (row.page_id == urnet::SidecarLeftOpenPagePrivacy) {
      buttons.push_back({ButtonKind::Primary, {T_("bot_thr_privacy", "Privacy"), [this] {
                                                 context().open(PrivacyRoute());
                                               }}});
    } else if (DraftRoute()) {
      buttons.push_back({ButtonKind::Primary, {T_("bot_thr_editor", "Open editor"), [this] {
                                                 if (const auto draft = DraftRoute())
                                                   context().open(*draft);
                                               }}});
    } else if (row.can_restore) {
      buttons.push_back(
          {ButtonKind::Primary, {T_("bot_thr_restore", "Restore"), ask(&Controller::restore)}});
    } else if (row.can_finish) {
      buttons.push_back({ButtonKind::Primary, {FinishWords(row.kind), ask(&Controller::finish)}});
    }
  } else if (shown && shown->finish_count > 1 && shown->query.empty() && shown->group_key.empty() &&
             !shown->opening && !shown->gone) {
    buttons.push_back({ButtonKind::Secondary,
                       {Counted(T_("bot_thr_all", "Finish all"), shown->finish_count),
                        [this] { Act([](const Controller& c) { c.finishAll(""); }); }}});
  }
  if (!said.empty() && footSaid_.get_text().raw() != said) Announce(*this, said);
  Say(footSaid_, said);
  more_.Show(more);
  more_.set_visible(!more.empty());
  foot_.Show(buttons);
  const bool shows = !buttons.empty() || !more.empty();
  if (shows == footShown_) return;
  footShown_ = shows;
  SetFoot(shows ? &footBox_ : nullptr);
}

#ifdef UR_DEVELOPER_SHELL
void LeftOpenScreen::ShowSample(const Snapshot& sample,
                                const std::optional<urnet::SidecarDeliveriesSnapshot>& deliveries) {
  ShowsWithoutSidecar();
  opened_ = true;
  Draw(&sample);
  waits_.ShowSample({}, deliveries);
}
#endif

}  // namespace urnw::sidecar::bot
