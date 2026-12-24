// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/goapps/GoAppAsks.hpp"

#include <algorithm>
#include <set>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/bot/goapps/GoAppWords.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {

using Controller = urnet::SidecarGoAppViewController;

GoAppAsks::GoAppAsks(Acts acts)
    : Gtk::Box(Gtk::Orientation::VERTICAL, kGapBlock), acts_(std::move(acts)) {
  set_visible(false);
}

void GoAppAsks::Clear() {
  for (const auto& [key, ask] : asks_) remove(*ask.box);
  asks_.clear();
  set_visible(false);
}

GoAppAsks::Ask& GoAppAsks::Held(const std::string& key, Gtk::Widget*& before) {
  Ask& ask = asks_[key];
  if (!ask.box) {
    ask.box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, kGapTight);
    ask.card = Gtk::make_managed<AttentionCard>();
    ask.answers = Gtk::make_managed<KeyedGroup>();
    ask.answers->set_visible(false);
    ask.box->append(*ask.card);
    ask.box->append(*ask.answers);
    append(*ask.box);
  }
  // in the controller's order, moving only what stands elsewhere
  if (ask.box->get_prev_sibling() != before) {
    if (before) {
      reorder_child_after(*ask.box, *before);
    } else {
      reorder_child_at_start(*ask.box);
    }
  }
  before = ask.box;
  return ask;
}

void GoAppAsks::Show(const urnet::SidecarGoAppSnapshot& snapshot) {
  std::set<std::string> held;
  Gtk::Widget* before = nullptr;
  for (const auto& question : ValuesOf(snapshot.questions)) {
    const std::string key = "question:" + question.key;
    held.insert(key);
    ShowQuestion(Held(key, before), snapshot, question);
  }
  for (const auto& run : ValuesOf(snapshot.runs)) {
    if (!run.idle) continue;
    const std::string key = "idle:" + run.device_id;
    held.insert(key);
    ShowIdle(Held(key, before), snapshot, run);
  }
  for (auto ask = asks_.begin(); ask != asks_.end();) {
    if (held.count(ask->first) > 0) {
      ++ask;
      continue;
    }
    remove(*ask->second.box);
    ask = asks_.erase(ask);
  }
  set_visible(!asks_.empty());
}

void GoAppAsks::ShowQuestion(const Ask& ask, const urnet::SidecarGoAppSnapshot& snapshot,
                             const urnet::SidecarGoAppQuestion& question) {
  const bool publishes = question.kind_id == urnet::SidecarGoAppAskPublish;
  const bool sent = !question.approval_id.empty();
  const bool enabled = question.can_answer && snapshot.making_id.empty();
  const std::string area = question.area ? question.area->id : std::string();
  // what the thing is, where the question doesn't say it
  const bool said = publishes || area == urnet::SidecarGoAppAreaEvs ||
                    area == urnet::SidecarGoAppAreaMail;
  const std::string text = JoinLines(
      {question.device_name.empty()
           ? std::string()
           : Format(T_("go_app_asks_on", "It asks on {}."), Within(question.device_name)),
       said ? std::string() : GoAppAreaWords(question.area),
       sent ? T_("go_app_publish_left", "One step is left: check the request and approve it.")
            : "",
       !question.can_answer && !sent
           ? Format(T_("go_app_asks_offline", "You can answer once {} is on."),
                    question.device_name.empty() ? InSentence(GoAppDeviceWords({}, true))
                                                 : Within(question.device_name))
           : std::string()});
  // an answer is for what was shown
  const auto answers = [act = acts_.act, key = question.key,
                        digest = question.digest](const std::string& access) {
    return [act, key, digest, access] {
      act([key, digest, access](const Controller& c) { c.answer(key, digest, access); });
    };
  };
  const Action deny{publishes ? T_("go_app_dont_publish", "Don’t publish")
                              : T_("go_app_dont_allow", "Don’t allow"),
                    answers(urnet::SidecarGoAppAccessDeny), false, enabled};
  const auto& accesses = ValuesOf(question.access_ids);
  std::vector<std::string> rows;
  std::vector<Action> actions;
  bool even = false;
  if (sent) {
    actions = {{T_("bot_thr_review", "Review"), acts_.approvals}};
  } else if (publishes) {
    // who may open it, and for how long, is chosen first
    actions = {{T_("bot_thr_review", "Review"),
                [publish = acts_.publish, key = question.key] { publish(key); }, false, enabled},
               deny};
  } else if (accesses.size() <= 2) {
    even = true;
    actions.push_back(deny);
    for (const std::string& access : accesses) {
      if (access == urnet::SidecarGoAppAccessDeny) continue;
      Action allow{GoAppAccessWords(access), answers(access), false, enabled};
      allow.approves = true;
      actions.push_back(std::move(allow));
    }
  } else {
    rows = accesses;
  }
  ask.card->Show(GoAppAsksWords(snapshot.name, question), text, {}, std::move(actions), even);
  const bool answering = snapshot.making_id == urnet::SidecarGoAppDoAnswer &&
                         snapshot.making_key == question.key;
  ask.answers->Show(rows, [&](Row& row, size_t index) {
    row.ShowWhole();
    row.SetTitle(GoAppAccessWords(rows[index]));
    row.SetGo();
    row.OnPress(answers(rows[index]));
    row.set_sensitive(enabled || answering);
    row.SetBusy(answering);
  });
}

void GoAppAsks::ShowIdle(const Ask& ask, const urnet::SidecarGoAppSnapshot& snapshot,
                         const urnet::SidecarGoAppRun& run) {
  const auto on = [act = acts_.act, device = run.device_id](auto asked) {
    return [act, device, asked] {
      act([device, asked](const Controller& c) { asked(c, device); });
    };
  };
  ask.answers->set_visible(false);
  ask.card->Show(
      T_("go_app_still_needed", "Still needed?"),
      run.this_device
          ? std::string(T_("go_app_still_needed_body",
                           "For an hour it has printed nothing and nobody has opened it."))
          : Format(T_("go_app_still_needed_on",
                      "For an hour it has printed nothing on {}, and nobody has opened it."),
                   Within(run.device_name)),
      {},
      {{T_("go_app_keep_running", "Keep running"),
        on([](const Controller& c, const std::string& device) { c.keepRunning(device); }), false,
        snapshot.making_id.empty()},
       {T_("bot_run_stop", "Stop"),
        on([](const Controller& c, const std::string& device) { c.stopGoApp(device); }), true,
        snapshot.can_stop}});
}

}  // namespace urnw::sidecar::bot
