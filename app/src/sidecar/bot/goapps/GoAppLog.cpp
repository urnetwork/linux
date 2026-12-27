// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/goapps/GoAppLog.hpp"

#include <algorithm>
#include <utility>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/bot/goapps/GoAppWords.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarGoAppLogViewController;

// Why the log of `device` can't be read, "" for this device.
std::string AwayWords(const std::string& device) {
  return device.empty()
             ? std::string(T_("go_app_log_failed", "The log couldn’t be read."))
             : Format(T_("go_app_log_elsewhere",
                         "{} is off, and none of this log was kept."),
                      Within(device));
}

ReadWords LogWords(const std::optional<urnet::SidecarReadState>& read, const std::string& empty,
                   const std::string& device) {
  const std::string away = AwayWords(device);
  ReadWords words =
      GoAppReadWords(read, empty, T_("go_app_log_failed", "The log couldn’t be read."), away);
  words.notAllowed = words.locked = away;
  return words;
}

// Over the lines of a device that is off: they are what it left behind.
void ShowAsOf(Gtk::Label& note, const urnet::SidecarGoAppLogSnapshot* snapshot,
              const std::string& device) {
  kit::SetTextOrCollapse(note, !snapshot || snapshot->as_of_millis <= 0
                    ? std::string()
                    : Format(T_("go_app_log_as_of", "{0} is off. This is its log as of {1}."),
                             Within(device), AgoText(snapshot->as_of_millis)));
}

}  // namespace

// ---- a line --------------------------------------------------------------------------

GoAppLogLine::GoAppLogLine() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
  said_ = MakeWords({}, "ur-sc-detail", true);
  append(printed_);
  append(*said_);
}

void GoAppLogLine::Show(const urnet::SidecarGoAppLogRow& line) {
  const bool said = line.stream_id == urnet::SidecarGoAppLogApp;
  printed_.set_visible(!said);
  said_->set_visible(said);
  if (said) {
    SetWords(*said_, Shown(line.text));
  } else {
    printed_.SetText(Shown(line.text));
  }
}

// ---- the last lines ------------------------------------------------------------------

GoAppLogTail::GoAppLogTail(std::function<void()> all) {
  set_margin(0);
  SetUnder(0);
  auto* title = MakeSectionTitle(T_("go_app_log", "Log"));
  title->set_hexpand(true);
  line_.append(*title);
  all_ = MakeButton(ButtonKind::Text, {T_("bot_agents_show_all", "Show all"), std::move(all)});
  line_.append(*all_);
  AddTitle(line_);
  loading_ = MakeSkeletonRows(3, 1);
  AddBlock(*loading_);
  none_ = AddNote({});
  asOf_ = AddNote({});
  lines_.set_margin_start(CodeText::kMargin);
  lines_.set_margin_end(CodeText::kMargin);
  card_.AddBlock(lines_);
  AddCard(card_);
  Clear();
}

void GoAppLogTail::Clear() {
  held_.Clear();
  Draw({});
  all_->set_visible(false);
  none_->set_visible(false);
  asOf_->set_visible(false);
  loading_->set_visible(true);
}

void GoAppLogTail::Show(const urnet::SidecarGoAppLogSnapshot* snapshot,
                        const std::string& device) {
  std::vector<urnet::SidecarGoAppLogRow> lines;
  if (snapshot) {
    held_.Show(snapshot->list, snapshot->rows);
    const auto& rows = held_.rows();
    const auto count = static_cast<std::ptrdiff_t>(
        std::min(rows.size(), static_cast<size_t>(std::max<int64_t>(0, snapshot->tail_count))));
    lines.assign(rows.end() - count, rows.end());
  } else {
    held_.Clear();
  }
  Draw(lines);
  all_->set_visible(snapshot && snapshot->has_more);
  const std::string empty = T_("go_app_log_empty", "It has printed nothing yet.");
  const ReadView view = ReadViewFor(
      snapshot, LogWords(snapshot ? snapshot->read : std::nullopt, empty, device));
  loading_->set_visible(lines.empty() && view.body == ReadBody::Loading);
  const bool none = lines.empty() && view.body != ReadBody::Loading;
  if (none) SetWords(*none_, view.body == ReadBody::Content ? empty : view.message);
  none_->set_visible(none);
  ShowAsOf(*asOf_, lines.empty() ? nullptr : snapshot, device);
}

// What was printed one after the other is one text, so more than one line of it can be
// selected.
void GoAppLogTail::Draw(const std::vector<urnet::SidecarGoAppLogRow>& lines) {
  card_.set_visible(!lines.empty());
  std::string all;
  for (const auto& line : lines) all += line.stream_id + "\t" + line.text + "\n";
  if (all == shown_) return;
  shown_ = all;
  while (auto* child = lines_.get_first_child()) lines_.remove(*child);
  urnet::SidecarGoAppLogRow text;
  const auto put = [&] {
    if (text.text.empty()) return;
    auto* part = Gtk::make_managed<GoAppLogLine>();
    part->Show(text);
    lines_.append(*part);
    text.text.clear();
  };
  for (const auto& line : lines) {
    const bool said = line.stream_id == urnet::SidecarGoAppLogApp;
    if (said || text.stream_id == urnet::SidecarGoAppLogApp) put();
    text.text += (text.text.empty() ? "" : "\n") + line.text;
    text.stream_id = line.stream_id;
  }
  put();
}

// ---- all of it -----------------------------------------------------------------------

GoAppLogScreen::GoAppLogScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("go_app_log", "Log"), std::move(link)),
      log_(GoAppLogOfRoute(route())),
      list_(ListWindow::Newest::Bottom, T_("go_app_log", "Log")) {
  search_ = MakeSearch(T_("go_app_log_search", "Search the log"), [this](const std::string& query) {
    Act([query](const Controller& c) { c.setSearch(query); });
  });
  search_->set_visible(false);
  head_.AddBlock(*search_);
  head_.AddBlock(read_);
  asOf_ = head_.AddNote({});
  asOf_->set_visible(false);
  head_.SetUnder(kGapBlock);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });

  list_.failed = T_("go_app_log_failed", "The log couldn’t be read.");
  list_.make = [] {
    auto* line = Gtk::make_managed<GoAppLogLine>();
    line->set_margin_start(kColumnEdge);
    line->set_margin_end(kColumnEdge);
    return line;
  };
  list_.draw = [](Gtk::Widget& line, const urnet::SidecarGoAppLogRow& value, const std::string&) {
    static_cast<GoAppLogLine&>(line).Show(value);
  };
  list_.ReadByRow();
  list_.SetHead(head_);
  list_.onOlder = [this] { Act([](const Controller& c) { c.loadOlder(); }); };
  list_.onNewer = [this] { Act([](const Controller& c) { c.loadNewer(); }); };
  list_.onAtNewest = [this](bool at) {
    newest_->set_visible(!at);
    Act([at](const Controller& c) { c.setAtNewest(at); });
  };
  newest_ = MakeIconButton("go-bottom-symbolic", T_("bot_run_newest", "Go to the newest"),
                           [this] { list_.JumpToNewest(); });
  newest_->add_css_class("ur-bot-newest");
  newest_->set_halign(Gtk::Align::CENTER);
  newest_->set_valign(Gtk::Align::END);
  newest_->set_margin_bottom(12);
  newest_->set_visible(false);
  over_.set_child(list_);
  over_.add_overlay(*newest_);
  SetBody(over_);

  Open([log = log_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    auto controller = sidecar.openGoAppLogViewController(api, log.key);
    if (controller && !log.device.empty()) controller.setDevice(log.device);
    return controller;
  });
}

void GoAppLogScreen::Draw(const urnet::SidecarGoAppLogSnapshot* snapshot) {
  if (snapshot) list_.Show(*snapshot);
  search_->set_visible(snapshot && snapshot->can_search);
  const std::string search = snapshot ? snapshot->search : std::string();
  const std::string empty =
      search.empty() ? std::string(T_("go_app_log_empty", "It has printed nothing yet."))
                     : Format(T_("go_app_log_none_found", "No lines match “{}”."), Within(search));
  read_.Show(ReadViewFor(
      snapshot, LogWords(snapshot ? snapshot->read : std::nullopt, empty, log_.device_name)));
  ShowAsOf(*asOf_, snapshot, log_.device_name);
}

}  // namespace urnw::sidecar::bot
