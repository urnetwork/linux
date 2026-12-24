// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/Transcript.hpp"

#include <cmath>
#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnw::sidecar::bot {
namespace {

// what the way to the newest row takes, with the space around it
constexpr int kNewestRoom = 48;
// over the part of what waits that a page begins with
constexpr int kOverPart = 8;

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

ThreadPage::ThreadPage(ThreadList& list) : list_(list) {
  set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  set_vexpand(true);
  set_focusable(false);
  add_css_class("ur-bot-gives");
  list.set_vexpand(true);
  both_.append(list);
  set_child(both_);
  // the wheel goes on from one part to the other, which two scrollers don't by themselves
  const auto wheel = Gtk::EventControllerScroll::create();
  wheel->set_flags(Gtk::EventControllerScroll::Flags::VERTICAL);
  wheel->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
  wheel->signal_scroll().connect(
      [this, wheel = wheel.get()](double, double by) {
        const bool steps =
            gtk_event_controller_scroll_get_unit(wheel->gobj()) == GDK_SCROLL_UNIT_WHEEL;
        // a step of the wheel is as long as GTK's own
        return Scroll(steps ? by * std::pow(get_vadjustment()->get_page_size(), 2.0 / 3) : by);
      },
      false);
  add_controller(wheel);
}

void ThreadPage::SetUnder(Gtk::Widget* under) {
  if (under_ == under) return;
  if (under_) both_.remove(*under_);
  under_ = under;
  if (under_) {
    both_.append(*under_);
  } else {
    list_.set_size_request(-1, -1);
  }
}

void ThreadPage::SetHeight(int height) {
  if (under_) list_.set_size_request(-1, height);
}

void ThreadPage::GoTo(Gtk::Widget& part) {
  part_ = &part;
  if (std::exchange(going_, true)) return;
  // the frame after this one has laid it out
  add_tick_callback([this, frames = 0](const Glib::RefPtr<Gdk::FrameClock>&) mutable {
    if (++frames < 3) return true;
    going_ = false;
    graphene_rect_t at;
    if (under_ && part_->get_mapped() &&
        gtk_widget_compute_bounds(part_->gobj(), GTK_WIDGET(both_.gobj()), &at)) {
      get_vadjustment()->set_value(at.origin.y - kOverPart);
    }
    return false;
  });
}

// Up, what is under goes first. Down, it follows the newest row.
bool ThreadPage::Scroll(double by) {
  const auto place = get_vadjustment();
  const double now = place->get_value();
  const double most = place->get_upper() - place->get_page_size();
  const bool goes = by < 0 ? now > 0 : now < most && (now > 0 || list_.rows().atNewest());
  if (!under_ || !goes) return false;
  place->set_value(now + by);
  return true;
}

void ThreadPage::ScrollPage(bool up) {
  const double step = get_vadjustment()->get_page_increment();
  if (!Scroll(up ? -step : step)) list_.rows().ScrollPage(up);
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
