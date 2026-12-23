// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/Transcript.hpp"

#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnw::sidecar::bot {
namespace {

// what the way to the newest row takes, with the space around it
constexpr int kNewestRoom = 48;

}  // namespace

Glib::ustring Transcript::Name() { return T_("bot_agent_thread", "Thread"); }

Transcript::Transcript() {
  EnsureBotCss();
  read_.OnRetry([this] {
    if (retry_) retry_();
  });
  head_.AddBlock(read_);
  note_ = head_.AddNote("");
  // in the column of the rows under it
  note_->set_margin_start(0);
  note_->set_margin_end(0);
  note_->set_visible(false);
  head_.SetUnder(12);
}

void Transcript::SetRows(WindowedListBase& rows) {
  rows_ = &rows;
  rows.failed = T_("something_went_wrong", "Something went wrong.");
  rows.add_css_class("ur-bot-thread");
  rows.ReadByRow();
  rows.StandAtFoot();
  rows.SetHead(head_);
  auto* watched = Gtk::make_managed<SizeWatch>(rows);
  watched->onSize = [this] { ShowNewest(away_); };
  set_child(*watched);

  newest_ = MakeIconButton("go-bottom-symbolic", T_("bot_run_newest", "Go to the newest"),
                           [this] { rows_->JumpToNewest(); });
  newest_->add_css_class("ur-bot-newest");
  newest_->set_halign(Gtk::Align::CENTER);
  newest_->set_valign(Gtk::Align::END);
  newest_->set_margin_bottom(12);
  newest_->set_visible(false);
  add_overlay(*newest_);
}

void Transcript::ShowRead(const ReadView& view, std::function<void()> retry) {
  retry_ = std::move(retry);
  read_.Show(view);
}

void Transcript::ShowNote(const Glib::ustring& note) {
  SetWords(*note_, note);
  note_->set_visible(!note.empty());
}

void Transcript::ShowNewest(bool away) {
  away_ = away;
  // where the page leaves less than its height it would stand over the head
  newest_->set_visible(away && get_height() >= kNewestRoom);
}

ThreadList::ThreadList(std::shared_ptr<ThreadLinks> links) {
  rows_.make = [links] { return Gtk::make_managed<ThreadRow>(links); };
  rows_.draw = [](Gtk::Widget& row, const urnet::SidecarThreadRow& value, const std::string& text) {
    static_cast<ThreadRow&>(row).Show(value, text);
  };
  rows_.grow = [](Gtk::Widget& row, const urnet::SidecarThreadRow&, const std::string& piece) {
    static_cast<ThreadRow&>(row).Grow(piece);
  };
  SetRows(rows_);
}

void ThreadList::Empty() {
  urnet::SidecarListWindow none;
  none.reset = true;
  rows_.ShowRows(none, std::optional<urnet::SidecarThreadRowList>{});
}

JoinedList::JoinedList() {
  const auto links = std::make_shared<ThreadLinks>();
  rows_.make = [links] { return Gtk::make_managed<ThreadRow>(links); };
  rows_.draw = [](Gtk::Widget& row, const urnet::SidecarSessionJoinRow& message,
                  const std::string& text) {
    urnet::SidecarThreadRow value;
    value.key = message.key;
    value.version = message.version;
    value.person = message.person;
    if (message.person) value.kind = urnet::SidecarThreadUser;
    static_cast<ThreadRow&>(row).Show(value, text);
  };
  rows_.grow = [](Gtk::Widget& row, const urnet::SidecarSessionJoinRow&, const std::string& piece) {
    static_cast<ThreadRow&>(row).Grow(piece);
  };
  SetRows(rows_);
}

void JoinedList::Empty() {
  urnet::SidecarListWindow none;
  none.reset = true;
  rows_.ShowRows(none, std::optional<urnet::SidecarSessionJoinRowList>{});
}

}  // namespace urnw::sidecar::bot
