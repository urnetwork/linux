// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/CalendarOffers.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/HandedFile.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Screen.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"
#include "sidecar/settings/CalendarTimes.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

using Event = urnet::SidecarCalendarOfferEvent;

constexpr int kFoldedNoteLines = 3;

std::string StateWords(const Event& event) {
  if (event.state_id == urnet::SidecarCalendarOfferOpened)
    return T_("calendar_offer_opened", "Save the event in your calendar app to add it.");
  if (event.state_id == urnet::SidecarCalendarOfferAdded)
    return T_("calendar_offer_added", "Added to your calendar");
  if (event.state_id == urnet::SidecarCalendarOfferDeclined)
    return T_("calendar_offer_declined", "Not added");
  return {};
}

std::string ErrorWords(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarCalendarOfferErrorNotOpened)
    return T_("calendar_offer_not_opened", "No app on this device opens calendar files.");
  if (id == urnet::SidecarStaleOffline)
    return T_("connected_apps_unconfirmed", "Couldn’t confirm the change");
  return T_("calendar_offer_failed", "Your answer couldn’t be saved.");
}

}  // namespace

// ---- a card --------------------------------------------------------------------------

class CalendarOffers::Card : public Gtk::Box {
 public:
  using Act = std::function<void(std::function<void(const Controller&)>)>;

  explicit Card(Act act) : Gtk::Box(Gtk::Orientation::VERTICAL, 4), act_(std::move(act)) {
    add_css_class("ur-sc-field");
    add_css_class("ur-bot-offer");
    for (Gtk::Label* line : {title_, when_, place_, notes_, people_, state_, error_})
      append(*line);
    notes_->set_ellipsize(Pango::EllipsizeMode::END);
    unfold_ = MakeButton(ButtonKind::Text, {T_("bot_run_show_more", "Show more"), [this] {
                                              unfolded_ = true;
                                              FoldNotes();
                                            }});
    unfold_->set_halign(Gtk::Align::START);
    insert_child_after(*unfold_, *notes_);
    buttons_.set_margin_top(4);
    append(buttons_);
  }

  void Show(const Event& event) {
    const std::string title = Shown(event.title);
    SetWords(*title_, title.empty() ? std::string(T_("calendar_events_untitled", "No title"))
                                    : title);
    kit::SetTextOrCollapse(
        *when_, JoinFacts({settings::EventTimeText(event, true),
                           event.repeats ? T_("calendar_events_repeats", "Repeats") : ""}));
    kit::SetTextOrCollapse(*place_, Shown(event.place));
    kit::SetTextOrCollapse(*notes_, Shown(event.notes));
    FoldNotes();
    std::vector<std::string> people;
    for (const std::string& person : ValuesOf(event.people)) people.push_back(Within(person));
    kit::SetTextOrCollapse(
        *people_, people.empty()
                      ? std::string()
                      : Format(T_("calendar_offer_people",
                                  "The agent named {}. Adding the event invites nobody."),
                               NamesText(people)));
    kit::SetTextOrCollapse(*state_, StateWords(event));
    kit::SetTextOrCollapse(*error_, ErrorWords(event.error_id));

    while (auto* child = buttons_.get_first_child()) buttons_.remove(*child);
    const auto button = [this, id = event.id](const char* words, ButtonKind kind,
                                              void (*act)(const Controller&, const std::string&)) {
      buttons_.append(*MakeButton(kind, {words, [this, id, act] {
                                           act_([id, act](const Controller& c) { act(c, id); });
                                         }}));
    };
    const bool opened = event.state_id == urnet::SidecarCalendarOfferOpened;
    if (event.can_add)
      button(opened ? T_("calendar_offer_open_again", "Open again") : T_("add", "Add"),
             ButtonKind::Secondary, [](const Controller& c, const std::string& of) { c.add(of); });
    if (event.can_decline)
      button(T_("no", "No"), ButtonKind::Secondary,
             [](const Controller& c, const std::string& of) { c.decline(of); });
    if (event.can_undo)
      button(T_("calendar_offer_undo", "Undo"), ButtonKind::Text,
             [](const Controller& c, const std::string& of) { c.undo(of); });
    buttons_.set_visible(buttons_.get_first_child() != nullptr);
  }

 private:
  // Three lines of the notes, and the rest once it is asked for.
  void FoldNotes() {
    const Glib::ustring text = notes_->get_text();
    notes_->set_lines(unfolded_ ? -1 : kFoldedNoteLines);
    notes_->set_ellipsize(unfolded_ ? Pango::EllipsizeMode::NONE : Pango::EllipsizeMode::END);
    size_t lines = 1;
    for (const gunichar letter : text) lines += letter == '\n';
    // how many lines it wraps to depends on the width: more than this always is too much
    unfold_->set_visible(!unfolded_ && (lines > kFoldedNoteLines || text.size() > 160));
  }

  const Act act_;
  Gtk::Label* const title_ = MakeWords({}, "ur-sc-body", true);
  Gtk::Label* const when_ = MakeWords({}, "ur-sc-detail", true);
  Gtk::Label* const place_ = MakeWords({}, "ur-sc-detail", true);
  Gtk::Label* const notes_ = MakeWords({}, "ur-sc-body", true);
  Gtk::Label* const people_ = MakeWords({}, "ur-sc-detail", true);
  Gtk::Label* const state_ = MakeWords({}, "ur-sc-body", true);
  Gtk::Label* const error_ = MakeWords({}, "ur-sc-error", true);
  Gtk::Button* unfold_ = nullptr;
  Gtk::Box buttons_{Gtk::Orientation::HORIZONTAL, 8};
  bool unfolded_ = false;
};

// The days of the events are those of this computer's own zone.
void TellZone(const urnet::SidecarCalendarOfferViewController& controller) {
  const Zone zone = LocalZone();
  controller.setTimeZone(zone.name, zone.offsetSeconds);
}

// ---- all of a step -------------------------------------------------------------------

CalendarOffers::CalendarOffers(Host& host, const std::string& offer)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8),
      offers_(
          host,
          [offer](const urnet::Sidecar& sidecar, const urnet::Api& api) {
            auto controller = sidecar.openCalendarOfferViewController(api, offer);
            if (controller) TellZone(controller);
            return controller;
          },
          [this](const Snapshot* snapshot) { Draw(snapshot); }) {
  // the computer may have come to another zone meanwhile
  signal_map().connect([this] { offers_.Act(TellZone); });
}

CalendarOffers::~CalendarOffers() = default;

void CalendarOffers::Draw(const Snapshot* snapshot) {
  if (!snapshot) return;
  const auto& events = ValuesOf(snapshot->events);
  while (cards_.size() > events.size()) {
    remove(*cards_.back());
    cards_.pop_back();
  }
  while (cards_.size() < events.size()) {
    cards_.push_back(Gtk::make_managed<Card>(
        [this](std::function<void(const Controller&)> act) { offers_.Act(std::move(act)); }));
    append(*cards_.back());
  }
  for (size_t i = 0; i < events.size(); ++i) cards_[i]->Show(events[i]);
  // each number once: a second snapshot with the same one opens nothing
  if (snapshot->file && snapshot->file->number != opened_) Open(*snapshot->file);
}

void CalendarOffers::Open(const urnet::SidecarCalendarOfferFile& file) {
  opened_ = file.number;
  const std::string path = HandedFile("calendar", file.name, file.content);
  const bool opened = !path.empty() && ext_launch::OpenFile(path);
  offers_.Act([opened, event = file.event_id](const Controller& c) {
    opened ? c.fileOpened(event) : c.fileNotOpened(event);
  });
}

}  // namespace urnw::sidecar::bot
