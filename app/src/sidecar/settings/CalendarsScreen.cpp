// Calendars (B18): the ones the person's agents may use, adding one, which one new events go
// to, taking one away, and what stands in them in the coming days.
//
// An app password, and the address of a calendar that is only read, go to the controller as
// they are typed and stand in the field alone. The words of an event are other people's: they
// are shown as text and lead nowhere.
// SPDX-License-Identifier: MPL-2.0
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "Ui.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/settings/CalendarTimes.hpp"
#include "sidecar/settings/Settings.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = urnet::SidecarCalendarsViewController;
using Snapshot = urnet::SidecarCalendarsSnapshot;
using Calendar = urnet::SidecarCalendarRow;
using Adding = urnet::SidecarCalendarAdd;
using Event = urnet::SidecarCalendarEvent;
using account::LineField;

constexpr const char* kAdding = "add/";
constexpr const char* kEvent = "event/";

std::string Label(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string FormName(const std::string& id) {
  if (id == urnet::SidecarCalendarFormCaldav)
    return T_("calendar_add_form_caldav", "iCloud, Fastmail or another server");
  if (id == urnet::SidecarCalendarFormIcs)
    return T_("calendar_add_form_ics", "Calendar by its address");
  if (id == urnet::SidecarCalendarFormGoogle)
    return T_("calendar_add_form_google", "Google Calendar");
  if (id == urnet::SidecarCalendarFormMicrosoft)
    return T_("calendar_add_form_microsoft", "Outlook Calendar");
  // a kind this app can't name isn't offered
  return {};
}

bool HasSecretOfItsOwn(const std::string& formId) {
  return formId == urnet::SidecarCalendarFormCaldav || formId == urnet::SidecarCalendarFormIcs;
}

std::string StateWords(const std::string& id) {
  if (id == urnet::SidecarCalendarRejected)
    return T_("calendar_row_rejected", "The server no longer accepts the password");
  if (id == urnet::SidecarCalendarNeedsConnection)
    return T_("calendar_row_connection", "The connection doesn’t work on this device");
  if (id == urnet::SidecarCalendarNotReached)
    return T_("calendar_row_unreached", "Couldn’t be reached");
  return {};
}

// Why something wasn't done, "" for no reason. `formId` is of the calendar that is added.
std::string ErrorWords(const std::string& id, const std::string& formId = {}) {
  if (id.empty()) return {};
  if (id == urnet::SidecarCalendarErrorRejected) {
    return formId == urnet::SidecarCalendarFormIcs
               ? T_("calendar_add_error_rejected_address", "The server didn’t accept this address.")
               : T_("calendar_add_error_rejected",
                    "The server didn’t accept the username or the password.");
  }
  if (id == urnet::SidecarCalendarErrorAddress)
    return T_("calendar_add_error_address", "No calendar was found there. Check the address.");
  if (id == urnet::SidecarCalendarErrorUnanswered)
    return T_("calendar_add_error_unanswered", "The server didn’t answer. Try again later.");
  if (id == urnet::SidecarCalendarErrorTooLarge)
    return T_("calendar_add_error_too_large", "This calendar is too large to read.");
  if (id == urnet::SidecarCalendarErrorMaxCount)
    return T_("calendar_add_full", "No more calendars can be added. Remove one first.");
  if (id == urnet::SidecarCalendarErrorNotAllowed)
    return T_("calendar_add_error_not_allowed",
              "This device can’t change your calendars. Use another of your devices.");
  if (id == urnet::SidecarCalendarErrorConnection)
    return T_("calendar_add_error_connection",
              "The connection doesn’t work on this device. Check it under Connected services.");
  if (id == urnet::SidecarCalendarErrorGone)
    return T_("calendar_add_error_gone", "This calendar isn’t there anymore.");
  return T_("calendar_add_error_failed", "That didn’t work. Try again.");
}

std::string NoticeWords(const Snapshot& snapshot) {
  const std::string name = InSentence(Label(snapshot.notice_name));
  if (snapshot.notice_id == urnet::SidecarCalendarNoticeSaved)
    return Format(T_("calendar_notice_saved", "{} was added."), name);
  if (snapshot.notice_id == urnet::SidecarCalendarNoticeRemoved)
    return Format(T_("calendar_notice_removed", "{} was removed."), name);
  if (snapshot.notice_id == urnet::SidecarCalendarNoticeCheck)
    return Format(T_("calendar_notice_check",
                     "No answer came for {}. The list shows whether it was changed."),
                  name);
  if (snapshot.notice_id == urnet::SidecarCalendarNoticeRefused)
    return ErrorWords(snapshot.notice_error_id.empty() ? urnet::SidecarCalendarErrorFailed
                                                       : snapshot.notice_error_id);
  return {};
}

}  // namespace

std::string CalendarReachWords(const std::string& id) {
  if (id == urnet::SidecarCalendarReachIcloud)
    return T_("calendar_add_reach_icloud",
              "This app password also opens your iCloud Mail and Contacts. You can end it at "
              "account.apple.com, under Sign-In and Security.");
  if (id == urnet::SidecarCalendarReachFastmail)
    return T_("calendar_add_reach_fastmail",
              "A Fastmail app password also opens your mail and contacts, unless you limited it "
              "to calendars. You can end it in Fastmail’s settings, under Privacy & Security.");
  if (id == urnet::SidecarCalendarReachNextcloud)
    return T_("calendar_add_reach_nextcloud",
              "This password also opens the files and contacts of your Nextcloud account. You can "
              "end it in Nextcloud’s settings, under Security.");
  if (id == urnet::SidecarCalendarReachOther)
    return T_("calendar_add_reach_other",
              "An app password may open more of your account than its calendars. You can end it in "
              "your provider’s account settings.");
  return {};
}

namespace {

std::string EventTitle(const Event& event) {
  const std::string title = Label(event.title);
  return title.empty() ? std::string(T_("calendar_events_untitled", "No title")) : title;
}

class CalendarsScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit CalendarsScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("calendar_links_title", "Calendars")) {
    MakeList();
    MakeAdding();
    inner().AddCard(facts_);
    Open(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openCalendarsViewController(api);
        },
        [](const Controller& c) {
          const Zone zone = LocalZone();
          c.setTimeZone(zone.name, zone.offsetSeconds);
        });
  }
  ~CalendarsScreen() override {
    // GTK's password buffer overwrites what it drops, and nobody hears of it any more
    filling_ = true;
    gtk_editable_set_text(GTK_EDITABLE(secret_->gobj()), "");
  }

#ifdef UR_DEVELOPER_SHELL
  void OpenSample(const std::string& eventKey) {
    event_ = eventKey;
    ShowInner();
  }
#endif

 protected:
  void Draw(const Snapshot* snapshot) override {
    shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
    const Snapshot now = shown_.value_or(Snapshot{});
    notice_.Show(NoticeWords(now), Action{T_("dismiss", "Dismiss"), [this] {
                                            Act([](const Controller& c) { c.dismissNotice(); });
                                          }});
    const ReadWords words{T_("calendar_links_empty", "No linked calendars"),
                          T_("calendar_links_failed", "Couldn’t load calendars"),
                          {},
                          T_("calendar_links_refused", "This device can’t read calendar links")};
    const ReadView view = ReadViewFor(snapshot, words);
    read_.Show(view);
    const auto& calendars = ValuesOf(now.calendars);
    std::vector<std::string> keys;
    for (const Calendar& calendar : calendars) keys.push_back(calendar.key);
    calendars_.Show(keys, [&](Row& row, size_t at) { DrawCalendar(row, calendars[at]); });
    const bool answered = view.body == ReadBody::Content || (now.read && now.read->state == "empty");
    full_->set_visible(answered && !now.can_add && !calendars.empty());
    // the calendar that the page was opened for, to be set up again: once, and only its form
    if (answered && !route().argument.empty() && !std::exchange(startedAgain_, true))
      Act([key = route().argument](const Controller& c) { c.setAgain(key); });
    DrawEvents(snapshot, !calendars.empty());
    ShowInner();
  }

  void OnInner() override {
    if (!shown_) return;
    DrawEvents(&*shown_, !ValuesOf(shown_->calendars).empty());
    if (!event_.empty() && !shown_->add) ShowAddFoot(true);
  }

 private:
  // ---- the calendars ----
  void MakeList() {
    column().AddCard(notice_);
    column().AddNote(
        T_("calendar_add_intro", "Your agents can use the calendars you add here."));
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    full_ = column().AddNote(
        T_("calendar_add_full", "No more calendars can be added. Remove one first."));
    eventsTitle_ = column().AddTitle(T_("calendar_events_title", "Upcoming events"));
    eventsRead_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    // it stands at the page's own edges
    events_.set_margin_start(0);
    events_.set_margin_end(0);
    events_.SetUnder(0);
    column().AddBlock(eventsRead_);
    more_ = MakeButton(ButtonKind::Text, {T_("calendar_events_later", "Show more days"), [this] {
                                            Act([](const Controller& c) { c.showLater(); });
                                          }});
    more_->set_halign(Gtk::Align::START);
    column().AddBlock(*more_);
    truncated_ = column().AddNote(
        T_("calendar_events_truncated", "There are more events than are shown here."));
    // events can only be read here
    changeNote_ = column().AddNote(
        T_("calendar_events_change_note",
           "To add, change or delete an event, ask an agent or use your calendar app."));
    for (Gtk::Widget* hidden : std::vector<Gtk::Widget*>{full_, eventsTitle_, &eventsRead_, more_,
                                                         truncated_, changeNote_}) {
      hidden->set_visible(false);
    }
  }

  void DrawCalendar(Row& row, const Calendar& calendar) {
    const std::string label = Label(calendar.label);
    const std::string own = Label(calendar.calendar);
    const std::string state = StateWords(calendar.state_id);
    row.SetTitle(label.empty() ? own : label);
    std::string note =
        JoinFacts({label.empty() ? std::string() : own, Label(calendar.host),
                   calendar.writable ? T_("calendar_links_writable", "Reads and adds events")
                                     : T_("calendar_links_read_only", "Read only"),
                   calendar.is_default ? T_("calendar_links_default", "Default calendar") : "",
                   calendar.own_connection ? T_("calendar_row_own_connection",
                                                "Over each device’s own connection")
                                           : ""});
    if (!state.empty()) note += "\n" + state;
    row.SetNoteLines(-1);
    row.SetNote(note);
    row.SetMenu(ActsOf(calendar));
    row.SetBusy(!shown_->act_id.empty() && shown_->act_key == calendar.key);
  }

  std::vector<Action> ActsOf(const Calendar& calendar) {
    const std::string key = calendar.key;
    const bool idle = shown_->act_id.empty();
    std::vector<Action> acts;
    if (calendar.writable && !calendar.is_default) {
      acts.push_back({T_("calendar_add_default", "Use for new events"),
                      [this, key] { Act([key](const Controller& c) { c.setDefault(key); }); },
                      false, idle});
    }
    if (HasSecretOfItsOwn(calendar.form_id)) {
      acts.push_back({T_("calendar_row_set_again", "Set up again"),
                      [this, key] { Act([key](const Controller& c) { c.setAgain(key); }); }, false,
                      idle});
    } else if (calendar.state_id == urnet::SidecarCalendarNeedsConnection) {
      acts.push_back({T_("settings_connected_services", "Connected services"),
                      [this] { context().open({"connected_services"}); }});
    }
    acts.push_back(
        {T_("remove", "Remove"), [this, calendar] { AskToRemove(calendar); }, true, idle});
    return acts;
  }

  void AskToRemove(const Calendar& calendar) {
    std::string body = T_("calendar_remove_note",
                          "Your agents can’t use it anymore. The calendar itself and its events "
                          "stay as they are.");
    if (calendar.form_id == urnet::SidecarCalendarFormCaldav && !calendar.host.empty()) {
      body += "\n\n" + Format(T_("calendar_remove_note_password",
                                 "Its app password still works until you end it at {}."),
                              InSentence(Label(calendar.host)));
    }
    Confirm(*this,
            {Format(T_("calendar_remove_title", "Remove {}?"), InSentence(Label(calendar.label))),
             body, T_("remove", "Remove"), true},
            [this, key = calendar.key, alive = alive()] {
              if (!alive.expired()) Act([key](const Controller& c) { c.remove(key); });
            });
  }

  // ---- their events ----
  void DrawEvents(const Snapshot* snapshot, bool any) {
    const Snapshot now = snapshot ? *snapshot : Snapshot{};
    const ReadWords words{
        Format(T_("calendar_events_empty", "No events in the next {} days"),
               InOwnDigits(std::to_string(now.day_count))),
        T_("calendar_events_failed", "Couldn’t load events"),
        T_("calendar_events_unavailable", "Events can’t be shown here."),
        T_("calendar_links_refused", "This device can’t read calendar links")};
    eventsTitle_->set_visible(any);
    eventsRead_.set_visible(any);
    more_->set_visible(any && (now.can_show_later || now.showing_later));
    truncated_->set_visible(any && now.truncated);
    changeNote_->set_visible(any);
    if (!any) return;
    eventsRead_.Show(now.events_read ? ReadViewOf(*now.events_read, words)
                                     : UnavailableView(words));
    SetButtonBusy(*more_, now.showing_later);

    // a card for each day, made again where the days change
    std::vector<std::pair<std::string, std::vector<const Event*>>> days;
    for (const Event& event : ValuesOf(now.events)) {
      if (days.empty() || days.back().first != event.day) days.push_back({event.day, {}});
      days.back().second.push_back(&event);
    }
    while (days_.size() < days.size()) {
      Day day{events_.AddTitle({}), Gtk::make_managed<KeyedGroup>()};
      events_.AddCard(*day.rows);
      days_.push_back(day);
    }
    for (size_t at = 0; at < days_.size(); ++at) {
      const bool shows = at < days.size();
      days_[at].title->set_visible(shows);
      if (!shows) {
        days_[at].rows->Show({}, [](Row&, size_t) {});
        continue;
      }
      days_[at].title->set_text(DayHeadingText(days[at].first));
      std::vector<std::string> keys;
      for (const Event* event : days[at].second) keys.push_back(event->key);
      days_[at].rows->Show(keys, [&](Row& row, size_t index) {
        const Event& event = *days[at].second[index];
        row.SetTitle(EventTitle(event));
        row.SetNote(JoinFacts({EventTimeText(event, false), Label(event.place),
                               event.repeats ? T_("calendar_events_repeats", "Repeats") : "",
                               event.declined ? T_("calendar_events_declined", "Declined") : ""}));
        row.SetGo();
        row.SetSelected(openKey() == kEvent + event.key);
        row.OnPress([this, key = event.key] {
          event_ = key;
          ShowInner();
        });
      });
    }
  }

  void ShowEvent(const Event& event) {
    FactsCard::Facts facts = {
        {T_("calendar_events_when", "When"), EventTimeText(event, true)},
        {T_("calendar_events_calendar", "Calendar"), Label(event.calendar_label)}};
    const auto add = [&facts](const char* name, const std::string& value) {
      if (!value.empty()) facts.emplace_back(name, value);
    };
    add(T_("settings_calendar_location", "Location"), Label(event.place));
    add(T_("calendar_events_organizer", "Organizer"), Label(event.organizer));
    if (event.people_count > 0) {
      add(T_("settings_calendar_attendees", "Attendees"),
          InOwnDigits(std::to_string(event.people_count)));
    }
    add(T_("settings_calendar_description", "Description"), Label(event.notes));
    facts_.Show(facts);
    ShowSteps(nullptr);
    OpenInner(kEvent + event.key, EventTitle(event), [this] {
      event_.clear();
      ShowInner();
    });
    ShowAddFoot(true);
  }

  // The calendar that is being added, or the event that is open, or neither.
  void ShowInner() {
    const Event* open = nullptr;
    for (const Event& event : shown_ ? ValuesOf(shown_->events) : NoEvents()) {
      if (event.key == event_) open = &event;
    }
    if (shown_ && shown_->add) {
      event_.clear();
      ShowAdding(*shown_->add);
      return;
    }
    step_.clear();
    form_.clear();
    if (open) {
      ShowEvent(*open);
    } else {
      event_.clear();
      ShowSteps(nullptr);
      ShowAddFoot();
      CloseInner();
    }
  }
  static const std::vector<Event>& NoEvents() {
    static const std::vector<Event> none;
    return none;
  }

  // On the list, also with an event open beside it. On an event's own page there is nothing
  // to do.
  void ShowAddFoot(bool onEvent = false) {
    if (!shown_ || !shown_->can_add || (onEvent && !isInnerBeside())) return ShowFoot({});
    ShowFoot({{ButtonKind::Primary,
               {T_("calendar_add", "Add calendar"),
                [this] { Act([](const Controller& c) { c.openAdd(); }); }, false,
                shown_->act_id.empty()}}});
  }

  // ---- adding one ----
  void MakeAdding() {
    inner().AddCard(error_);
    stepTitle_ = inner().AddTitle({});
    inner().AddCard(forms_);
    // where it is, and who asks
    inner().AddBlock(details_);
    address_ = Gtk::make_managed<LineField>(T_("calendar_add_server", "Server"),
                                            LineField::Kind::Address);
    address_->onEdit = [this](const std::string& text) {
      Act([text](const Controller& c) { c.setAddress(text); });
    };
    details_.append(*address_);
    addressNote_ = MakeNote(
        T_("calendar_add_server_note", "For example caldav.icloud.com or caldav.fastmail.com"));
    details_.append(*addressNote_);
    username_ = Gtk::make_managed<LineField>(T_("hotspot_proxy_username", "Username"),
                                             LineField::Kind::Exact);
    username_->onEdit = [this](const std::string& text) {
      Act([text](const Controller& c) { c.setUsername(text); });
    };
    details_.append(*username_);
    secretName_ = Gtk::make_managed<Gtk::Label>();
    secretName_->add_css_class("ur-sc-detail");
    secretName_->set_xalign(0);
    secretName_->set_wrap(true);
    details_.append(*secretName_);
    secret_ = account::MakeSecretEntry(T_("calendar_add_password", "App password"));
    secret_->property_text().signal_changed().connect([this] { SendSecret(); });
    // gtkmm has no signal for it before 4.18
    g_signal_connect(secret_->gobj(), "activate",
                     G_CALLBACK(+[](GtkPasswordEntry*, gpointer screen) {
                       static_cast<CalendarsScreen*>(screen)->Check();
                     }),
                     this);
    details_.append(*secret_);
    secretNote_ = MakeNote({});
    details_.append(*secretNote_);
    // or the connection that reaches it
    accountsRead_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    inner().AddBlock(accountsRead_);
    noAccount_ = inner().AddNote(
        T_("calendar_add_account_none",
           "First connect the account under Connected services, with its calendar turned on."));
    inner().AddCard(services_);
    // which way the server is reached
    overTitle_ = inner().AddTitle(T_("calendar_add_over_title", "How to reach it"));
    inner().AddCard(over_);
    inner().AddCard(key_);
    keyNote_ = inner().AddNote({});
    inner().AddCard(found_);
    name_ = Gtk::make_managed<LineField>(T_("name_label", "Name"), LineField::Kind::Exact);
    name_->onEdit = [this](const std::string& text) {
      Act([text](const Controller& c) { c.setName(text); });
    };
    inner().AddBlock(*name_);
    nameNote_ = inner().AddNote({});
    inner().AddCard(default_);
    reached_ = inner().AddNote({});
    hosts_ = inner().AddNote({});
    reach_ = inner().AddNote({});
    checking_ = inner().AddNote(T_("calendar_add_checking", "Looking for calendars"));
    ShowSteps(nullptr);
  }

  // The parts of the step it is at; without one there is none of them.
  void ShowSteps(const Adding* add) {
    const std::string step = add ? add->step_id : std::string();
    const bool details = step == urnet::SidecarCalendarStepDetails;
    const bool review = step == urnet::SidecarCalendarStepReview;
    const bool own = details && HasSecretOfItsOwn(add->form_id);
    const bool caldav = add && add->form_id == urnet::SidecarCalendarFormCaldav;
    facts_.set_visible(!add && !event_.empty());
    stepTitle_->set_visible(false);
    forms_.set_visible(step == urnet::SidecarCalendarStepForm);
    details_.set_visible(own);
    for (Gtk::Widget* widget : std::vector<Gtk::Widget*>{address_, addressNote_, username_})
      widget->set_visible(own && caldav);
    accountsRead_.set_visible(details && !own);
    noAccount_->set_visible(false);
    services_.set_visible(false);
    for (Gtk::Widget* widget : std::vector<Gtk::Widget*>{overTitle_, &over_})
      widget->set_visible(details && add->can_choose_connection);
    reached_->set_visible(false);
    for (Gtk::Widget* widget : std::vector<Gtk::Widget*>{&key_, keyNote_})
      widget->set_visible(step == urnet::SidecarCalendarStepKey);
    for (Gtk::Widget* widget : std::vector<Gtk::Widget*>{&found_, hosts_, reach_})
      widget->set_visible(review);
    for (Gtk::Widget* widget : std::vector<Gtk::Widget*>{name_, nameNote_})
      widget->set_visible(review && !add->is_set_again);
    default_.set_visible(review && add->can_be_default);
    checking_->set_visible(add && add->checking);
    if (!add) error_.Show({});
  }

  void ShowAdding(const Adding& add) {
    if (step_.empty() || form_ != add.form_id) {
      // another calendar, or another kind: nothing typed for the one before stays
      filling_ = true;
      address_->Fill(add.address);
      username_->Fill(add.username);
      if (step_.empty()) name_->Clear();
      if (!add.has_secret) gtk_editable_set_text(GTK_EDITABLE(secret_->gobj()), "");
      filling_ = false;
      hadSecret_ = add.has_secret;
      form_ = add.form_id;
    }
    // the controller let go of it, as while the page was out of sight
    if (add.has_secret) hadSecret_ = true;
    if (!add.has_secret && hadSecret_ && sending_ == 0) {
      hadSecret_ = false;
      filling_ = true;
      gtk_editable_set_text(GTK_EDITABLE(secret_->gobj()), "");
      filling_ = false;
    }
    step_ = add.step_id;
    ShowSteps(&add);
    error_.Show(ErrorWords(add.error_id, add.form_id));

    const bool saving = shown_->act_id == urnet::SidecarCalendarActSave;
    std::vector<FootButton> foot;
    std::string title;
    if (step_ == urnet::SidecarCalendarStepForm) {
      title = T_("calendar_add_form_title", "What kind of calendar?");
      DrawForms(add);
    } else if (step_ == urnet::SidecarCalendarStepDetails) {
      if (HasSecretOfItsOwn(add.form_id)) {
        DrawDetails(add);
      } else {
        title = DrawAccounts(add);
      }
      if (add.can_choose_connection) DrawWays(add);
      foot.push_back({ButtonKind::Primary,
                      {T_("continue_txt", "Continue"), [this] { Check(); }, false, add.can_check},
                      add.checking});
    } else if (step_ == urnet::SidecarCalendarStepKey) {
      title = T_("calendar_add_key_title", "Is this your server’s key?");
      key_.Show({add.key_hex}, [&add](Row& row, size_t) { row.SetExact(add.key_hex); });
      keyNote_->set_text(Format(T_("calendar_add_key_note",
                                   "Compare it with the key of {}. Go on only if they are the "
                                   "same."),
                                InSentence(Label(add.host))));
      foot.push_back({ButtonKind::Primary,
                      {T_("calendar_add_key_confirm", "They are the same"),
                       [this, key = add.key_hex] {
                         Act([key](const Controller& c) { c.confirmKey(key); });
                       },
                       false, !add.checking},
                      add.checking});
    } else if (step_ == urnet::SidecarCalendarStepReview) {
      title = DrawReview(add);
      foot.push_back({ButtonKind::Primary,
                      {add.is_set_again ? T_("calendar_row_set_again", "Set up again")
                                        : T_("add", "Add"),
                       [this] { Act([](const Controller& c) { c.save(); }); }, false, add.can_save},
                      saving});
    }
    stepTitle_->set_text(title);
    stepTitle_->set_visible(!title.empty());
    ShowFoot(foot);
    // a step back, and from the first one out
    OpenInner(kAdding + step_,
              add.is_set_again ? T_("calendar_row_set_again", "Set up again")
                               : T_("calendar_add", "Add calendar"),
              [this] { Act([](const Controller& c) { c.back(); }); });
  }

  void DrawForms(const Adding& add) {
    std::vector<std::string> ids;
    for (const std::string& id : ValuesOf(add.form_ids)) {
      if (!FormName(id).empty()) ids.push_back(id);
    }
    forms_.Show(ids, [this, &ids](Row& row, size_t at) {
      row.SetTitle(FormName(ids[at]));
      row.SetNote(ids[at] == urnet::SidecarCalendarFormCaldav
                      ? T_("calendar_add_form_caldav_note", "With an app password")
                      : "");
      row.SetGo();
      row.OnPress([this, id = ids[at]] {
        Act([id](const Controller& c) { c.chooseForm(id); });
      });
    });
  }

  void DrawDetails(const Adding& add) {
    const bool caldav = add.form_id == urnet::SidecarCalendarFormCaldav;
    const Glib::ustring name = caldav ? T_("calendar_add_password", "App password")
                                      : T_("calendar_add_address", "Secret address");
    secretName_->set_text(name);
    urnw::kit::SetAccessibleLabel(*secret_, name);
    secretNote_->set_text(caldav
                              ? T_("calendar_add_password_note",
                                   "Make one in your account at the calendar’s provider. Don’t use "
                                   "the password you sign in with.")
                              : T_("calendar_add_address_note",
                                   "Your calendar’s settings show it. Whoever has it can read the "
                                   "calendar, so it’s kept like a password."));
  }

  // Through the network, which is chosen ahead, or over this device's own connection: the
  // person's choice alone.
  void DrawWays(const Adding& add) {
    over_.Show({"network", "device"}, [this, &add](Row& row, size_t at) {
      const bool own = at == 1;
      row.SetTitle(own ? T_("calendar_add_over_device", "Use this device’s own connection")
                       : T_("calendar_add_over_network", "Through URnetwork"));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(own ? T_("calendar_add_over_device_note",
                           "The calendar’s server then sees this device’s IP address.")
                      : T_("calendar_add_over_network_note",
                           "The calendar’s server sees an exit’s IP address, not yours."));
      row.SetChoice(add.own_connection == own);
      row.OnPress([this, own] { Act([own](const Controller& c) { c.setOwnConnection(own); }); });
    });
  }

  // How the check really reached the server, "" where nothing is to be said of it.
  static std::string ReachedWords(const Adding& add) {
    if (add.over_id == urnet::SidecarCalendarOverDevice) {
      return add.own_connection
                 ? T_("calendar_add_over_is_device",
                      "Reached over this device’s own connection. The calendar’s server sees its "
                      "IP address.")
                 : T_("calendar_add_over_rule_device",
                      "Your network’s rules send it over this device’s own connection. The "
                      "calendar’s server sees its IP address.");
    }
    if (!add.own_connection) return {};
    if (add.over_id == urnet::SidecarCalendarOverNetwork) {
      return T_("calendar_add_over_rule_network",
                "Your network’s rules send it through URnetwork, so this device’s own "
                "connection isn’t used.");
    }
    if (add.over_id == urnet::SidecarCalendarOverPrivate) {
      return T_("calendar_add_over_private",
                "This server is in your own network, and is reached there.");
    }
    return {};
  }

  // The accounts to choose from. The step's title.
  std::string DrawAccounts(const Adding& add) {
    const auto& accounts = ValuesOf(add.accounts);
    const ReadWords words{{}, T_("connections_failed", "Couldn’t load connected services.")};
    const ReadView view =
        add.accounts_read ? ReadViewOf(*add.accounts_read, words) : UnavailableView(words);
    const bool none =
        accounts.empty() && (view.body == ReadBody::Content ||
                             (add.accounts_read && add.accounts_read->state == "empty"));
    accountsRead_.set_visible(!none);
    accountsRead_.Show(view);
    noAccount_->set_visible(none);
    services_.Show(none ? std::vector<std::string>{"services"} : std::vector<std::string>{},
                   [this](Row& row, size_t) {
                     row.SetTitle(T_("settings_connected_services", "Connected services"));
                     row.SetGo();
                     row.OnPress([this] { context().open({"connected_services"}); });
                   });
    std::vector<std::string> keys;
    for (const auto& account : accounts) keys.push_back(account.key);
    accounts_.Show(keys, [&](Row& row, size_t at) {
      row.SetTitle(Label(accounts[at].label));
      row.SetNote(Label(accounts[at].account_name));
      row.SetChoice(accounts[at].key == add.account_key);
      row.OnPress([this, key = accounts[at].key] {
        Act([key](const Controller& c) { c.chooseAccount(key); });
      });
    });
    return none ? FormName(add.form_id) : T_("calendar_add_account_title", "Which account?");
  }

  // What the check found, before anything is written. The step's title.
  std::string DrawReview(const Adding& add) {
    const auto& found = ValuesOf(add.found);
    std::vector<std::string> keys;
    for (const auto& calendar : found) keys.push_back(calendar.key);
    found_.Show(keys, [&](Row& row, size_t at) {
      const auto& calendar = found[at];
      row.SetTitle(Label(calendar.name));
      row.SetNoteLines(-1);
      row.SetNote(JoinFacts(
          {calendar.writable ? T_("calendar_links_writable", "Reads and adds events")
                             : T_("calendar_links_read_only", "Read only"),
           calendar.is_shared
               ? T_("approval_note_check_calendar_shared", "Other people may see this calendar.")
               : ""}));
      row.SetChoice(calendar.key == add.found_key);
      row.OnPress([this, key = calendar.key] {
        Act([key](const Controller& c) { c.chooseFound(key); });
      });
    });

    const std::string typed = name_->text();
    const std::string wrong =
        add.label_error_id == urnet::SidecarCalendarLabelTaken
            ? T_("calendar_add_name_taken", "Another calendar has this name.")
        : add.label_error_id == urnet::SidecarCalendarLabelInvalid
            ? T_("calendar_add_name_invalid", "Use only the letters a to z, digits and dashes.")
            : "";
    name_->SetPlaceholder(Label(add.label));
    name_->SetWrong(!wrong.empty(), wrong);
    nameNote_->set_text(
        !typed.empty() && !add.label.empty() && typed != add.label
            ? Format(T_("calendar_add_name_becomes", "It will be called {}."),
                     InSentence(Label(add.label)))
            : T_("calendar_add_name_note",
                 "Your agents see this name. It can have the letters a to z, digits and dashes."));
    default_.Show({"default"}, [this, &add](Row& row, size_t) {
      row.SetTitle(T_("calendar_add_default", "Use for new events"));
      row.SetSwitch(add.is_default, [this](bool on) {
        Act([on](const Controller& c) { c.setAddDefault(on); });
      });
    });
    default_.set_visible(add.can_be_default);

    const std::string reached = ReachedWords(add);
    reached_->set_text(reached);
    reached_->set_visible(!reached.empty());
    std::string hosts;
    for (const std::string& host : ValuesOf(add.hosts))
      hosts += (hosts.empty() ? "" : ", ") + InSentence(Label(host));
    hosts_->set_text(
        Format(T_("calendar_add_hosts", "Your devices will connect to {}."), hosts));
    hosts_->set_visible(!hosts.empty());
    const std::string reach = CalendarReachWords(add.reach_id);
    reach_->set_text(reach);
    reach_->set_visible(!reach.empty());
    return found.size() > 1 ? T_("calendar_add_found_title", "Which calendar?") : "";
  }

  void Check() {
    if (shown_ && shown_->add && shown_->add->can_check)
      Act([](const Controller& c) { c.check(); });
  }

  // Each change of the field, so that the controller knows whether there is one. It copies
  // the bytes.
  void SendSecret() {
    if (filling_) return;
    ++sending_;
    const auto typed = std::shared_ptr<std::string>(
        new std::string(gtk_editable_get_text(GTK_EDITABLE(secret_->gobj()))),
        [](std::string* text) {
          explicit_bzero(text->data(), text->size());
          delete text;
        });
    Ask<bool>(
        [typed](const Controller& c) {
          c.setSecret(reinterpret_cast<const uint8_t*>(typed->data()),
                      static_cast<int32_t>(typed->size()));
          return true;
        },
        [this](const bool&) { --sending_; });
  }

  struct Day {
    Gtk::Label* title = nullptr;
    KeyedGroup* rows = nullptr;
  };

  std::optional<Snapshot> shown_;
  std::string event_;  // the open one's key
  std::string step_;   // of the calendar that is added, "" for none
  std::string form_;
  bool filling_ = false;
  bool hadSecret_ = false;
  int sending_ = 0;  // changes of the secret that the controller hasn't taken yet

  MessageCard notice_;
  KeyedGroup calendars_;
  ReadBox read_{calendars_, 2};
  Gtk::Label* full_ = nullptr;
  Gtk::Label* eventsTitle_ = nullptr;
  Column events_;
  ReadBox eventsRead_{events_, 4};
  std::vector<Day> days_;
  Gtk::Button* more_ = nullptr;
  Gtk::Label* truncated_ = nullptr;
  Gtk::Label* changeNote_ = nullptr;

  FactsCard facts_;
  MessageCard error_;
  Gtk::Label* overTitle_ = nullptr;
  KeyedGroup over_;
  Gtk::Label* reached_ = nullptr;
  Gtk::Label* stepTitle_ = nullptr;
  KeyedGroup forms_;
  Gtk::Box details_{Gtk::Orientation::VERTICAL, 8};
  LineField* address_ = nullptr;
  Gtk::Label* addressNote_ = nullptr;
  LineField* username_ = nullptr;
  Gtk::Label* secretName_ = nullptr;
  Gtk::PasswordEntry* secret_ = nullptr;
  Gtk::Label* secretNote_ = nullptr;
  KeyedGroup accounts_;
  ReadBox accountsRead_{accounts_, 2};
  Gtk::Label* noAccount_ = nullptr;
  KeyedGroup services_;
  KeyedGroup key_;
  Gtk::Label* keyNote_ = nullptr;
  KeyedGroup found_;
  LineField* name_ = nullptr;
  Gtk::Label* nameNote_ = nullptr;
  KeyedGroup default_;
  Gtk::Label* hosts_ = nullptr;
  Gtk::Label* reach_ = nullptr;
  bool startedAgain_ = false;  // the calendar that the page was opened for
  Gtk::Label* checking_ = nullptr;
};

// ---- to look at with no account ----------------------------------------------------------

#ifdef UR_DEVELOPER_SHELL
Calendar SampleCalendar(const char* key, const char* label, const char* host, const char* form,
                        bool writable, bool isDefault, const char* state = "") {
  Calendar calendar;
  calendar.key = key;
  calendar.label = label;
  calendar.calendar = std::string(label) + " calendar";
  calendar.host = host;
  calendar.form_id = form;
  calendar.writable = writable;
  calendar.is_default = isDefault;
  calendar.state_id = state;
  return calendar;
}

std::string SampleDay(int days) {
  const int64_t at = g_get_real_time() / 1'000'000 + days * 86'400;
  const std::time_t seconds = static_cast<std::time_t>(at);
  char text[16] = {};
  std::strftime(text, sizeof(text), "%Y-%m-%d", std::localtime(&seconds));
  return text;
}

Event SampleEvent(const char* key, int day, int hour, int minutes, const char* title) {
  Event event;
  event.key = key;
  event.calendar_label = "home";
  event.title = title;
  event.day = event.last_day = SampleDay(day);
  event.all_day = hour < 0;
  if (hour >= 0) {
    // noon of the day, and from there
    event.start_millis = DayMillis(event.day) + (hour - 12) * 3'600'000LL;
    event.end_millis = event.start_millis + minutes * 60'000LL;
  }
  return event;
}

Snapshot Sample() {
  Snapshot now;
  now.read = SampleRead<urnet::SidecarReadState>("content");
  now.events_read = now.read;
  now.can_add = true;
  now.day_count = 30;
  now.can_show_later = true;
  now.calendars = urnet::SidecarCalendarRowList{
      SampleCalendar("1", "home", "caldav.icloud.com", urnet::SidecarCalendarFormCaldav, true,
                     true),
      SampleCalendar("2", "work", "www.googleapis.com", urnet::SidecarCalendarFormGoogle, true,
                     false, urnet::SidecarCalendarNeedsConnection),
      SampleCalendar("3", "school", "calendar.example.com", urnet::SidecarCalendarFormIcs, false,
                     false, urnet::SidecarCalendarNotReached)};
  Event dentist = SampleEvent("e1", 0, 15, 45, "Dentist");
  dentist.place = "12 Long Street";
  Event review = SampleEvent("e2", 1, 10, 90, "Review of the drawings");
  review.repeats = true;
  review.organizer = "dana@example.com";
  review.people_count = 6;
  review.notes = "Bring the second set.\nThe room is on the third floor.";
  Event trip = SampleEvent("e3", 1, -1, 0, "Trip to the coast");
  trip.last_day = SampleDay(4);
  Event dinner = SampleEvent("e4", 6, 19, 120, "");
  dinner.declined = true;
  now.events = urnet::SidecarCalendarEventList{dentist, trip, review, dinner};
  return now;
}

Snapshot SampleAdding(const char* step, const char* form) {
  Snapshot now = Sample();
  Adding add;
  add.step_id = step;
  add.form_id = form;
  add.form_ids = urnet::StringList{
      urnet::SidecarCalendarFormCaldav, urnet::SidecarCalendarFormGoogle,
      urnet::SidecarCalendarFormMicrosoft, urnet::SidecarCalendarFormIcs};
  add.accounts_read = now.read;
  now.add = add;
  return now;
}

void AddSamples(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample,
                            const std::string& event = {}) {
    areas.AddPreview(name, {Section::Account, {}, [sample, event](const ScreenContext& context) {
                              auto* screen = Gtk::make_managed<CalendarsScreen>(context);
                              screen->ShowSample(sample);
                              if (!event.empty()) screen->OpenSample(event);
                              return static_cast<Screen*>(screen);
                            }});
  };
  add("calendars", Sample());
  add("calendars-event", Sample(), "e2");
  Snapshot none;
  none.read = SampleRead<urnet::SidecarReadState>("empty");
  none.can_add = true;
  add("calendars-none", none);
  Snapshot refused;
  refused.read = SampleRead<urnet::SidecarReadState>("not_allowed");
  add("calendars-refused", refused);
  Snapshot saved = Sample();
  saved.notice_id = urnet::SidecarCalendarNoticeSaved;
  saved.notice_name = "home";
  saved.can_add = false;
  saved.truncated = true;
  saved.can_show_later = false;
  add("calendars-saved", saved);

  using namespace urnet;
  add("calendar-add", SampleAdding(SidecarCalendarStepForm, ""));
  Snapshot server = SampleAdding(SidecarCalendarStepDetails, SidecarCalendarFormCaldav);
  server.add->address = "caldav.icloud.com";
  server.add->username = "sam@example.com";
  server.add->error_id = SidecarCalendarErrorRejected;
  add("calendar-add-server", server);
  add("calendar-add-address", SampleAdding(SidecarCalendarStepDetails, SidecarCalendarFormIcs));
  add("calendar-add-no-account",
      SampleAdding(SidecarCalendarStepDetails, SidecarCalendarFormGoogle));
  Snapshot key = SampleAdding(SidecarCalendarStepKey, SidecarCalendarFormCaldav);
  key.add->host = "nas.lee.ur";
  key.add->key_hex = "9f2c 41d8 07be 5a63 e1f0 8c94 2d7a b356 10ce 7f48 a92b 63d5 04e7 c81f 5b6a 92d3";
  add("calendar-add-key", key);
  Snapshot found = SampleAdding(SidecarCalendarStepReview, SidecarCalendarFormCaldav);
  found.add->host = "caldav.icloud.com";
  found.add->hosts = StringList{"caldav.icloud.com", "p42-caldav.icloud.com"};
  SidecarCalendarFound own;
  own.key = "1";
  own.name = "Home";
  own.writable = true;
  SidecarCalendarFound shared = own;
  shared.key = "2";
  shared.name = "Family";
  shared.is_shared = true;
  found.add->found = SidecarCalendarFoundList{own, shared};
  found.add->found_key = "1";
  found.add->reach_id = SidecarCalendarReachIcloud;
  found.add->label = "home";
  found.add->can_be_default = true;
  found.add->is_default = true;
  found.add->can_save = true;
  add("calendar-add-review", found);
}
#endif

}  // namespace

void AddCalendars(Areas& areas) {
  areas.AddScreen("calendars", MakesScreen<CalendarsScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddSamples(areas);
#endif
}

}  // namespace urnw::sidecar::settings
