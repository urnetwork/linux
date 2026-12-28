// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/FeedScreen.hpp"

#include <algorithm>
#include <map>
#include <set>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/bot/RunHead.hpp"
#include "sidecar/bot/SentDraft.hpp"

namespace urnw::sidecar::bot {
namespace {

using Snapshot = urnet::SidecarAgentsFeedSnapshot;
using Controller = urnet::SidecarAgentsFeedViewController;

// the design's small size: a feed of this many has no search and no filters
constexpr int64_t kSmallCount = 12;
// what is longer is whole in its thread or on its agent's page
constexpr int kFeedLines = 6;
// an agent's name and state in the strip
constexpr int kCardWidth = 200;
// the mentions in view before they scroll
constexpr int kMentionsHeight = 4 * 48;
constexpr const char* kAll = "all";
// T6's word for every agent
constexpr const char* kMentionAll = "@all";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

unsigned long Many(int64_t count) { return static_cast<unsigned long>(count); }

// An item's facts, then its words, then the newest reply to it.
std::string FeedText(const urnet::SidecarFeedRow& row) {
  const std::string host = Shown(row.host_name);
  std::string facts;
  if (row.kind == urnet::SidecarFeedKindStatus) {
    facts = JoinFacts({AgentStateWords(row.state), host, UnverifiedWords(row.verified)});
  } else if (row.kind == urnet::SidecarFeedKindSummary) {
    facts =
        JoinFacts({T_("bot_agents_summary_tag", "Summary"), host, UnverifiedWords(row.verified)});
  } else if (row.kind == urnet::SidecarFeedKindLaunch) {
    facts = JoinFacts(
        {row.parent_name.empty()
             ? ""
             : Format(T_("bot_agents_started_by", "Started by {}"),
                      InSentence(Shown(row.parent_name))),
         host, UnverifiedWords(row.verified)});
  } else {
    facts = ThreadFacts(row);
  }
  std::string text = facts;
  const auto add = [&text](const std::string& line) {
    if (line.empty()) return;
    if (!text.empty()) text += "\n";
    text += line;
  };
  add(MessageText(row.text, row.withheld));
  const auto& replies = ValuesOf(row.replies);
  if (!replies.empty()) {
    const auto& last = replies.back();
    add(InSentence(SenderName(last)) + ": " + MessageText(last.text, last.withheld));
  }
  if (row.reply_count > 1) {
    const int64_t more = row.reply_count - 1;
    add(Format(TN_("bot_agents_more_replies", "+{} more reply", "+{} more replies", Many(more)),
               CountText(more)));
  }
  return text;
}

// Whom the message goes to, or why it can't.
std::string RecipientsWords(const Snapshot& snapshot) {
  if (snapshot.draft_over_byte_count > 0) return T_("bot_agents_too_long", "Too long to send");
  if (!snapshot.recipients) return {};
  const std::string& kind = snapshot.recipients->kind;
  const auto& names = ValuesOf(snapshot.recipients->names);
  if (kind == "all") {
    return Format(T_("bot_agents_goes_to", "To: {}"), T_("bot_agents_all_agents", "All agents"));
  }
  if (kind == "named") return Format(T_("bot_agents_goes_to", "To: {}"), NamesText(names));
  if (kind == "offline")
    return JoinFacts({NamesText(names), T_("bot_agent_status_offline", "Offline")});
  std::vector<std::string> mentions;
  for (const std::string& name : names) mentions.push_back("@" + name);
  return Format(T_("bot_agents_to_unknown", "No such agent: {}"), NamesText(mentions));
}

// What came of the last message where it did not simply go.
std::string OutcomeWords(const Snapshot& snapshot) {
  if (snapshot.send_outcome.empty()) return {};
  if (snapshot.send_outcome == urnet::SidecarFeedSendUnsure)
    return T_("bot_agents_send_unsure",
              "Your message may have "
              "arrived. Look for it "
              "here before you send it "
              "again.");
  const std::string names = NamesText(ValuesOf(snapshot.send_names));
  return names.empty() ? std::string(T_("bot_agents_not_sent", "Your message wasn’t sent"))
                       : Format(T_("bot_agents_not_sent_to", "Not sent to {}"), names);
}

void MakeLine(Gtk::Label& label, const char* style) {
  label.add_css_class(style);
  label.set_xalign(0);
  label.set_wrap(true);
  label.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  label.set_visible(false);
}

}  // namespace

// ---- the agents ---------------------------------------------------------------------------

AgentStrip::AgentStrip() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
  scroller_.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::NEVER);
  scroller_.set_propagate_natural_height(true);
  // the bar has room under the cards, so it never lies over their words. One that takes
  // its own room is not counted in the height, and the cards would be cut by it.
  scroller_.set_child(line_);
  line_.set_margin_bottom(12);
  append(scroller_);
  scroller_.get_hadjustment()->signal_value_changed().connect([this] { Scrolled(); });
  scroller_.get_hadjustment()->signal_changed().connect([this] { Scrolled(); });
  set_visible(false);
}

AgentStrip::Card AgentStrip::MakeCard(const std::string& key) {
  Card card;
  card.key = key;
  card.button = Gtk::make_managed<Gtk::Button>();
  card.button->add_css_class("ur-bot-agent");
  auto* content = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  card.mark = Gtk::make_managed<Gtk::Box>();
  card.mark->set_valign(Gtk::Align::CENTER);
  auto* words = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  card.name = Gtk::make_managed<Gtk::Label>();
  card.name->add_css_class("ur-sc-body");
  card.state = Gtk::make_managed<Gtk::Label>();
  card.state->add_css_class("ur-sc-detail");
  for (Gtk::Label* label : {card.name, card.state}) {
    label->set_xalign(0);
    label->set_ellipsize(Pango::EllipsizeMode::END);
    words->append(*label);
  }
  content->append(*card.mark);
  // a card is as wide as its words, up to there, and the line scrolls
  auto* limit = Gtk::make_managed<AtMost>(*words);
  limit->SetLimit(ScaledDip(kCardWidth, TextScale()));
  content->append(*limit);
  card.button->set_child(*content);
  card.button->signal_clicked().connect([this, key] {
    if (onAgent) onAgent(key);
  });
  return card;
}

void AgentStrip::Show(const Snapshot& snapshot) {
  if (!snapshot.agent_list) return;
  const auto& window = *snapshot.agent_list;
  using Edits = std::decay_t<decltype(*window.edits)>;
  const auto& added = ValuesOf(snapshot.agents);
  const auto splices = RowSplices(agents_.size(), window.reset,
                                  window.edits ? *window.edits : Edits{}, added.size());
  if (!splices) {
    g_critical("the agents were given edits that do not fit them");
    return;
  }
  for (const RowSplice& splice : *splices) {
    const auto at = agents_.begin() + static_cast<ptrdiff_t>(splice.start);
    const auto kept = agents_.erase(at, at + static_cast<ptrdiff_t>(splice.removed));
    const auto from = added.begin() + static_cast<ptrdiff_t>(splice.from);
    agents_.insert(kept, from, from + static_cast<ptrdiff_t>(splice.added));
  }
  more_ = window.has_older && window.older.empty();
  previous_ = window.has_newer && window.newer.empty();
  Place();
  Scrolled();
}

// The card of an agent stays the same widget, and the focus with it.
void AgentStrip::Place() {
  std::map<std::string, Card> held;
  for (Card& card : cards_) held.emplace(card.key, std::move(card));
  cards_.clear();
  Gtk::Widget* before = nullptr;
  for (const auto& agent : agents_) {
    const auto there = held.find(agent.key);
    Card card;
    if (there == held.end()) {
      card = MakeCard(agent.key);
      line_.append(*card.button);
    } else {
      card = std::move(there->second);
      held.erase(there);
    }
    if (before) {
      line_.reorder_child_after(*card.button, *before);
    } else {
      line_.reorder_child_at_start(*card.button);
    }
    before = card.button;
    const std::string state =
        JoinFacts({AgentStateWords(agent.state, agent.retired, agent.stopped),
                   Shown(agent.host_name)});
    const std::string shown = agent.state + (agent.retired ? "/retired " : " ") + state;
    if (shown != card.shown) {
      card.shown = shown;
      card.name->set_text(Shown(agent.key));
      card.state->set_text(state);
      while (auto* child = card.mark->get_first_child()) card.mark->remove(*child);
      auto* mark = MakeStatus(AgentDot(agent.state, agent.retired), "");
      mark->get_last_child()->set_visible(false);
      kit::MarkDecorative(*mark);  // its word stands beside it
      card.mark->append(*mark);
      const std::string whole = JoinFacts({Shown(agent.key), state});
      card.button->set_tooltip_text(whole);
      kit::SetAccessibleLabel(*card.button, whole);
    }
    cards_.push_back(std::move(card));
  }
  for (auto& [key, card] : held) line_.remove(*card.button);
}

void AgentStrip::Scrolled() {
  const auto place = scroller_.get_hadjustment();
  const double page = place->get_page_size();
  if (page <= 0) return;
  const bool atStart = place->get_value() <= 1;
  if (atStart != atStart_) {
    atStart_ = atStart;
    if (onAtStart) onAtStart(atStart);
  }
  // a page ahead of either end, once until the next snapshot says how it stands
  if (more_ && place->get_upper() - page - place->get_value() < page) {
    more_ = false;
    if (onMore) onMore();
  }
  if (previous_ && place->get_value() < page) {
    previous_ = false;
    if (onPrevious) onPrevious();
  }
}

// ---- the page -----------------------------------------------------------------------------

FeedScreen::FeedScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("bot_feed_title", "Active sessions"), std::move(link)),
      writeTo_(context.route.argument),
      rows_(ListWindow::Newest::Top, T_("bot_feed_title", "Active sessions")),
      toConfirm_(context),
      waits_(*this, context, link_, true) {
  ShowsNetwork();
  MakeHead();
  rows_.failed = T_("something_went_wrong", "Something went wrong.");
  rows_.MakeCards([this](Row& row, const RowT& value) { DrawRow(row, value); });
  rows_.SetHead(head_);
  rows_.onOlder = [this] { Act([](const Controller& c) { c.loadOlder(); }); };
  rows_.onNewer = [this] { Act([](const Controller& c) { c.loadNewer(); }); };
  rows_.onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };
  SetBody(rows_);
  MakeFoot();

  HoldHarness();
  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openAgentsFeedViewController(api);
  });
  // the rows' times
  minute_ = Glib::signal_timeout().connect_seconds(
      [this] {
        if (get_mapped() && shown_) rows_.RedrawRows();
        return true;
      },
      60);
}

FeedScreen::~FeedScreen() { minute_.disconnect(); }

void FeedScreen::MakeHead() {
  head_.SetUnder(12);
  head_.AddCard(toConfirm_);
  head_.AddBlock(waits_);

  active_.add_css_class("ur-sc-detail");
  active_.set_xalign(0);
  active_.set_hexpand(true);
  active_.set_wrap(true);
  agentsHead_.append(active_);
  // with those that are offline or retired
  showAll_ =
      Gtk::make_managed<Filters>(T_("bot_agents_title", "Agents"), [this](const std::string&) {
        Act([all = !(shown_ && shown_->show_all)](const Controller& c) { c.setShowAll(all); });
      });
  showAll_->set_valign(Gtk::Align::CENTER);
  showAll_->set_hexpand(false);
  agentsHead_.append(*showAll_);
  agentsHead_.set_visible(false);
  head_.AddBlock(agentsHead_);
  strip_.onAgent = [this](const std::string& name) { context().open(AgentRoute(name)); };
  strip_.onMore = [this] { Act([](const Controller& c) { c.loadMoreAgents(); }); };
  strip_.onPrevious = [this] { Act([](const Controller& c) { c.loadPreviousAgents(); }); };
  strip_.onAtStart = [this](bool at) {
    Act([at](const Controller& c) { c.setAgentsAtStart(at); });
  };
  head_.AddBlock(strip_);
  head_.AddCard(agentsUnread_);

  MakeLine(live_, "ur-sc-warned");
  live_.set_text(T_("bot_agents_live_unavailable", "Live updates stopped"));
  g_object_set(live_.gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_STATUS, nullptr);
  head_.AddBlock(live_);

  search_ = MakeSearch(T_("bot_agents_search", "Search agents and messages"),
                       [this](const std::string& query) {
                         query_ = query;
                         Act([query](const Controller& c) { c.setQuery(query); });
                       });
  search_->set_visible(false);
  head_.AddBlock(*search_);
  hosts_ =
      Gtk::make_managed<Filters>(T_("bot_agent_runs_on", "Runs on"), [this](const std::string& id) {
        const std::string host = shown_ && shown_->host_name == id ? std::string() : id;
        Act([host](const Controller& c) { c.setHost(host); });
      });
  hosts_->set_visible(false);
  head_.AddBlock(*hosts_);
  head_.AddCard(none_);
  head_.AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.retry(); }); });
}

void FeedScreen::MakeFoot() {
  mentionsRoom_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  mentionsRoom_.set_propagate_natural_height(true);
  mentionsRoom_.set_max_content_height(static_cast<int>(kMentionsHeight * TextScale()));
  mentionsRoom_.set_child(mentions_);
  mentionsRoom_.set_visible(false);
  foot_.append(mentionsRoom_);
  MakeLine(outcome_, "ur-sc-warned");
  foot_.append(outcome_);
  // who receives it, always over the field (Q-UI-14)
  MakeLine(recipients_, "ur-sc-detail");
  g_object_set(recipients_.gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_STATUS, nullptr);
  foot_.append(recipients_);
  composer_.onDraft = [this](const std::string&) { Typed(); };
  composer_.onCursor = [this] { Typed(); };
  composer_.onSend = [this] { Act([](const Controller& c) { c.send(); }); };
  composer_.onPage = [this](bool up) { rows_.ScrollPage(up); };
  foot_.append(composer_);
}

// What is typed, and where the cursor is, which is what a mention is told by.
void FeedScreen::Typed() {
  const std::pair<std::string, int64_t> now{composer_.text(), composer_.cursor()};
  if (now == told_) return;
  told_ = now;
  link_->feedDraft = now.first;
  Act([now](const Controller& c) { c.setDraft(now.first, now.second); });
}

void FeedScreen::WriteTo(const std::string& agent) {
  if (!shown_) {
    // once there is a controller to tell
    writeTo_ = agent;
    return;
  }
  Act([agent](const Controller& c) { c.messageAgent(agent); });
  composer_.FocusField();
}

void FeedScreen::Draw(const Snapshot* snapshot) {
  const bool opens = snapshot && !shown_;
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  if (shown_) {
    shown_->rows.reset();
    shown_->agents.reset();
    rows_.Show(*snapshot);
    strip_.Show(*snapshot);
    if (opens) {
      // a controller that opened anew is told what the page holds, and counts the drafts
      // of its own from the start
      draftVersion_ = snapshot->draft_version;
      if (!query_.empty()) Act([query = query_](const Controller& c) { c.setQuery(query); });
      if (snapshot->draft.empty() && !link_->feedDraft.empty()) {
        composer_.SetText(link_->feedDraft);
        composer_.SetCursor(static_cast<int64_t>(link_->feedDraft.size()));
        told_ = {};
        Typed();
      }
    }
    // a mention was chosen, a message went, or there is an agent to write to
    if (snapshot->draft_version != draftVersion_) {
      draftVersion_ = snapshot->draft_version;
      told_ = {snapshot->draft, snapshot->draft_cursor};
      link_->feedDraft = snapshot->draft;
      composer_.SetText(snapshot->draft);
      composer_.SetCursor(snapshot->draft_cursor);
    }
    if (!writeTo_.empty()) {
      WriteTo(std::exchange(writeTo_, {}));
    }
  }
  DrawAgents();
  DrawHead();
  DrawFoot();
  DrawThread();
}

void FeedScreen::DrawAgents() {
  const std::string state = shown_ && shown_->agents_read ? shown_->agents_read->state : "";
  const bool failed = state == urnet::SidecarReadFailed;
  const bool read = state == urnet::SidecarReadContent || state == urnet::SidecarReadEmpty;
  // where nothing could be read, the feed's one message and its Retry stand for both
  const bool feedFailed = shown_ && shown_->read && shown_->read->state == urnet::SidecarReadFailed;
  const bool shows = shown_ && !(failed && feedFailed);
  agentsHead_.set_visible(shows);
  strip_.set_visible(shows && read && shown_->agent_list && shown_->agent_list->count > 0);
  if (!shows) {
    agentsUnread_.Show("");
    return;
  }
  std::string active;
  if (read) {
    active =
        shown_->active_count == 0
            ? std::string(T_("bot_agents_none_active", "No sessions are active"))
            : Format(TN_("bot_agents_active", "{} active", "{} active", Many(shown_->active_count)),
                     CountText(shown_->active_count));
  }
  // one that the read did not name is counted
  SetWords(active_,
           JoinFacts({active, shown_->unlisted_count > 0 ? "+" + CountText(shown_->unlisted_count)
                                                         : std::string()}));
  showAll_->Show({{kAll, T_("bot_agents_show_all", "Show all")}},
                 shown_->show_all ? std::set<std::string>{kAll} : std::set<std::string>{});
  const std::optional<Action> retry =
      Action{T_("retry", "Retry"), [this] { Act([](const Controller& c) { c.retry(); }); }};
  if (failed || shown_->retired_failed) {
    agentsUnread_.Show(T_("something_went_wrong", "Something went wrong."), retry);
  } else if (read) {
    agentsUnread_.Show("");
  } else if (state == urnet::SidecarReadLoading) {
    agentsUnread_.Show(T_("loading", "Loading..."));
  } else {
    agentsUnread_.Show(UnavailableLine({}));
  }
}

void FeedScreen::DrawHead() {
  const auto* shown = shown_ ? &*shown_ : nullptr;
  live_.set_visible(shown && shown->live_ended);
  const bool large = shown && shown->item_count > kSmallCount;
  const std::vector<urnet::SidecarFeedHost> noHosts;
  const auto& hosts = shown ? ValuesOf(shown->hosts) : noHosts;
  search_->set_visible(large || !query_.empty());
  hosts_->set_visible(large && hosts.size() > 1);
  if (large && hosts.size() > 1) {
    std::vector<Option> options;
    for (const auto& host : hosts) {
      options.push_back({host.name, JoinFacts({Shown(host.name), CountText(host.count)})});
    }
    hosts_->Show(options, shown->host_name.empty() ? std::set<std::string>{}
                                                   : std::set<std::string>{shown->host_name});
  }
  const bool content = shown && shown->read && shown->read->state == urnet::SidecarReadContent;
  const bool narrowed = shown && (!shown->query.empty() || !shown->host_name.empty());
  const bool none = content && narrowed && shown->list && shown->list->count == 0;
  none_.Show(none ? T_("bot_agents_no_match", "Nothing here matches.") : "");
  read_.Show(
      ReadViewFor(shown, ReadWords{T_("bot_agents_feed_empty", "Nothing from your agents yet"),
                                   T_("something_went_wrong", "Something went wrong.")}));
}

// One thing that happened: who, what, and when. A thread opens whole; anything else opens
// its agent.
void FeedScreen::DrawRow(Row& row, const RowT& value) {
  row.SetTitle(SenderName(value));
  row.SetNoteLines(kFeedLines);
  row.SetNote(FeedText(value));
  row.SetValue(AgoText(value.at_millis));
  if (value.kind == urnet::SidecarFeedKindThread) {
    row.OnPress([this, key = value.key] { Act([key](const Controller& c) { c.openItem(key); }); });
  } else {
    row.OnPress([this, name = value.agent_name] { context().open(AgentRoute(name)); });
  }
}

// ---- the message (T6) -----------------------------------------------------------------------

void FeedScreen::DrawFoot() {
  const Field field = shown_ && shown_->read
                          ? FieldOf(shown_->read->state, !composer_.text().empty())
                          : Field::None;
  const bool shows = field != Field::None;
  composer_.SetTakes(field == Field::Open);
  if (shows != footShown_) {
    footShown_ = shows;
    SetFoot(shows ? &foot_ : nullptr);
  }
  if (!shows) return;
  DrawMentions();
  const std::string outcome = OutcomeWords(*shown_);
  if (!outcome.empty() && outcome_.get_text().raw() != outcome) Announce(*this, outcome);
  SetWords(outcome_, outcome);
  outcome_.set_visible(!outcome.empty());
  const std::string recipients = RecipientsWords(*shown_);
  const std::string kind = shown_->recipients ? shown_->recipients->kind : "";
  const bool refused = shown_->draft_over_byte_count > 0 || kind == "unknown" || kind == "offline";
  recipients_.remove_css_class(refused ? "ur-sc-detail" : "ur-sc-error");
  recipients_.add_css_class(refused ? "ur-sc-error" : "ur-sc-detail");
  SetWords(recipients_, recipients);
  recipients_.set_visible(!recipients.empty());
  composer_.Show({T_("bot_agents_compose_hint", "Message all agents, or @mention one"), "",
                  shown_->can_send, shown_->sending});
}

void FeedScreen::DrawMentions() {
  const auto& agents = ValuesOf(shown_->mentions);
  std::vector<std::string> keys;
  if (shown_->mentioning) {
    for (const auto& agent : agents) keys.push_back(agent.key);
    if (shown_->mention_all) keys.push_back("");
  }
  mentions_.Show(keys, [&](Row& row, size_t index) {
    row.SetNoteLines(1);
    if (index < agents.size()) {
      const auto& agent = agents[index];
      row.SetTitle("@" + Shown(agent.key));
      row.SetNote(JoinFacts({AgentStateWords(agent.state, agent.retired, agent.stopped),
                             Shown(agent.host_name), Shown(agent.task)}));
    } else {
      row.SetTitle(kMentionAll);
      row.SetNote(T_("bot_agents_all_agents", "All agents"));
    }
    row.OnPress([this, key = keys[index]] {
      Act([key](const Controller& c) { c.chooseMention(key); });
      composer_.FocusField();
    });
  });
  const bool shows = !keys.empty();
  if (shows && !mentionsRoom_.get_visible()) {
    Announce(*this,
             JoinFacts({T_("bot_agents_title", "Agents"), CountText(shown_->mention_count)}));
  }
  mentionsRoom_.set_visible(shows);
}

void FeedScreen::DrawThread() {
  Keep(
      threadSheet_, shown_ && shown_->open,
      [this] {
        return std::make_unique<ThreadSheet>(
            *this, [this] { Act([](const Controller& c) { c.retry(); }); },
            [this] { Act([](const Controller& c) { c.closeItem(); }); });
      },
      [this](ThreadSheet& sheet) { sheet.Show(&*shown_->open, {}); });
}

#ifdef UR_DEVELOPER_SHELL
void FeedScreen::ShowSample(const Sample& sample) {
  ShowsWithoutSidecar();
  writeTo_.clear();
  Draw(&sample.feed);
  composer_.SetText(sample.feed.draft);
  waits_.ShowSample(sample.approvals, sample.deliveries);
}
#endif

}  // namespace urnw::sidecar::bot
