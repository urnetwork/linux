// The public names of one device's ports (BR6): each name with its state, and the form that
// asks for one. That device checks the port, asks a person and opens the name; the page gives
// what was typed and the person's presses, and says that a name is up only where it is. A
// service's, a device's and a name's own words are others'.
// SPDX-License-Identifier: MPL-2.0
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/LimitWords.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/StepSheet.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/goapps/GoAppWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarPublishNameViewController;
using Snapshot = urnet::SidecarPublishNameSnapshot;
using Form = urnet::SidecarPublishNameForm;
using Name = urnet::SidecarPublishedName;

// ---- words -------------------------------------------------------------------------------

// Why the device's names can't be read, "" where only the common line is true.
std::string UnreadText(const std::optional<urnet::SidecarReadState>& read,
                       const std::string& device) {
  if (!read || device.empty()) return {};
  const std::string words = bot::LinkUnreadWords(read->error_id, device);
  return words.empty() ? bot::DeniedWords(read->error_id, device) : words;
}

std::string UnavailableText(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarPublishNameUnavailableOldDevice)
    return T_("publish_name_old_device",
              "Update URnetwork on this computer to give its ports public names.");
  if (id == urnet::SidecarPublishNameUnavailableEnclave)
    return T_("publish_name_no_enclave", "An enclave’s ports can’t have public names.");
  return T_("publish_name_none",
            "This device can’t give its ports public names. A computer with this app or with ur "
            "can.");
}

std::string EndedText(const std::string& id) {
  if (id == urnet::SidecarPublishNameEndedRestarted)
    return T_("publish_name_ended_restarted",
              "Ended because ur or the app restarted on the computer. Nobody can reach it now.");
  if (id == urnet::SidecarPublishNameEndedTime)
    return T_("publish_name_ended_time", "Ended at the time that was set.");
  if (id == urnet::SidecarPublishNameEndedStopped)
    return T_("publish_name_ended_stopped", "Stopped. Nobody can reach it now.");
  if (id == urnet::SidecarPublishNameEndedRefused)
    return T_("publish_name_ended_refused", "The approval was declined, so nothing was opened.");
  if (id == urnet::SidecarPublishNameEndedUnanswered)
    return T_("publish_name_ended_unanswered",
              "The approval wasn’t answered in time, so nothing was opened.");
  if (id == urnet::SidecarPublishNameEndedChanged)
    return T_("publish_name_ended_changed",
              "Another program is on the port, or the network’s rules changed. Nobody can reach "
              "it now.");
  if (id == urnet::SidecarPublishNameEndedPortClosed)
    return T_("publish_name_ended_port_closed",
              "No program was on the port, so nothing was opened.");
  if (id == urnet::SidecarPublishNameEndedRules)
    return T_("publish_name_ended_rules",
              "The network’s rules don’t allow this name, so nothing was opened.");
  if (id == urnet::SidecarPublishNameEndedTaken)
    return T_("publish_name_ended_taken",
              "The name was taken meanwhile, so nothing was opened.");
  if (id == urnet::SidecarPublishNameEndedCertificate)
    return T_("publish_name_ended_certificate", "No certificate came, so nothing was opened.");
  return T_("publish_name_ended_failed", "It couldn’t be opened. Nobody can reach it.");
}

std::string StateText(const Name& name) {
  if (name.state_id == urnet::SidecarPublishNameStateAsking)
    return T_("publish_name_asking", "Waiting for your approval");
  if (name.state_id == urnet::SidecarPublishNameStateOpening)
    return T_("publish_name_opening",
              "Opening. The certificate can take a few minutes. You can close the app.");
  if (name.state_id == urnet::SidecarPublishNameStateOpen)
    return Format(T_("bot_thr_until", "Until {}"), InSentence(DayAndTime(name.until_millis)));
  return name.limit ? LimitText(name.limit) : EndedText(name.ended_id);
}

std::string ServiceText(const std::string& service) {
  return service.empty() ? std::string(T_("publish_name_unknown_service", "Unknown program"))
                         : Outside(service);
}

std::string ErrorText(const std::string& id) {
  if (id == urnet::SidecarPublishNameErrorInvalid)
    return T_("publish_name_error_invalid",
              "Use a to z, 0 to 9 and hyphens, with a letter or digit at both ends.");
  if (id == urnet::SidecarPublishNameErrorPortClosed)
    return T_("publish_name_error_port_closed", "No program answers on this port.");
  if (id == urnet::SidecarPublishNameErrorPortOwn)
    return T_("publish_name_error_port_own",
              "URnetwork or an agent’s page uses this port. It can’t be published.");
  if (id == urnet::SidecarPublishNameErrorTaken)
    return T_("publish_name_error_taken", "This name is taken.");
  if (id == urnet::SidecarPublishNameErrorRules)
    return T_("publish_name_error_rules", "The network’s rules don’t let you publish this name.");
  if (id == urnet::SidecarPublishNameErrorLimit)
    return T_("publish_name_error_limit",
              "Too many names are open or waiting on this computer. Stop one first.");
  if (id == urnet::SidecarPublishNameErrorNotReached)
    return T_("publish_name_error_not_reached",
              "The computer didn’t answer. Check the list before you try again.");
  return T_("publish_name_error_failed", "That didn’t work. Nothing was opened.");
}

std::string PortErrorText(const std::string& id) {
  if (id == urnet::SidecarPublishNameErrorInvalid)
    return T_("publish_name_error_port_number", "A port is a number from 1 to 65535.");
  return id.empty() ? std::string() : ErrorText(id);
}

// "3000 id": the port that is to be published, 0 for none, and the device.
struct Place {
  int64_t port = 0;
  std::string device;
};
Place PlaceOf(const std::string& argument) {
  const size_t space = argument.find(' ');
  Place place;
  if (space == std::string::npos) return place;
  std::from_chars(argument.data(), argument.data() + space, place.port);
  place.device = argument.substr(space + 1);
  return place;
}

// ---- the page ----------------------------------------------------------------------------

class PublicNamesScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit PublicNamesScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("publish_name_title", "Public names")),
        place_(PlaceOf(route().argument)),
        form_(*this) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    device_ = column().AddNote({});
    column().AddCard(unavailable_);
    column().AddBlock(read_);
    column().AddCard(names_);

    inner().AddCard(state_);
    inner().AddCard(copy_);
    inner().AddCard(link_);
    inner().AddCard(facts_);
    strangers_ = bot::MakeWords(StrangersText(), "ur-sc-warned");
    inner().AddBlock(*strangers_);
    Open([device = place_.device](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openPublishNameViewController(api, device);
    });
  }

#ifdef UR_DEVELOPER_SHELL
  void ShowNameSample(const Snapshot& sample, const std::string& key) {
    open_ = key;
    ShowSample(sample);
  }
#endif

 protected:
  void Draw(const Snapshot* snapshot) override {
    if (snapshot != &held_) held_ = snapshot ? *snapshot : Snapshot{};
    const Snapshot none;
    const Snapshot& now = snapshot ? *snapshot : none;
    const std::string unavailable = UnavailableText(now.unavailable_id);
    const bool shows = unavailable.empty() && now.read && WasRead(*now.read);
    device_->set_text(Outside(now.device_name));
    device_->set_visible(!now.device_name.empty());
    unavailable_.Show(unavailable);
    const std::string unread = UnreadText(now.read, Outside(now.device_name));
    const std::string failed =
        unread.empty() ? std::string(T_("something_went_wrong", "Something went wrong.")) : unread;
    read_.Show(ReadViewFor(
        snapshot, ReadWords{T_("publish_name_empty", "No port of this computer has a public name."),
                            failed, failed}));
    read_.set_visible(unavailable.empty() && read_.get_visible());
    // opened from a port's page: its form, once
    if (shows && !std::exchange(started_, true) && 0 < place_.port)
      Act([port = place_.port](const Controller& c) { c.openForm(port); });

    static const std::vector<Name> nothing;
    const std::vector<Name>& names = unavailable.empty() ? ValuesOf(now.names) : nothing;
    const Name* open = nullptr;
    std::vector<std::string> keys;
    for (const Name& name : names) {
      keys.push_back(name.key);
      if (name.key == open_) open = &name;
    }
    if (!open) open_.clear();
    names_.Show(keys, [&](Row& row, size_t at) {
      const Name& name = names[at];
      row.ShowWhole();
      row.SetTitle(Outside(name.host));
      row.SetNoteLines(-1);
      row.SetNote(JoinFacts({ServiceText(name.service), std::to_string(name.port)}) + "\n" +
                  StateText(name) +
                  (name.error_id.empty() ? "" : "\n" + ErrorText(name.error_id)));
      row.SetGo();
      row.SetBusy(name.working);
      row.SetSelected(name.key == open_);
      row.OnPress([this, key = name.key] {
        open_ = key;
        Redraw();
      });
    });
    ShowName(open);
    if (open) {
      ShowFoot(NameFoot(*open));
    } else if (shows) {
      ShowFoot({{ButtonKind::Primary, {T_("publish_name_new", "Publish a port"), [this] {
                                         form_.Close();
                                         Act([](const Controller& c) { c.openForm(0); });
                                       }}}});
    } else {
      ShowFoot({});
    }
    ShowForm(unavailable.empty() && now.form ? &*now.form : nullptr);
  }

 private:
  // Which name is open is this page's own. Not within the press, whose row is drawn again.
  void Redraw() {
    Glib::signal_idle().connect_once(sigc::track_object([this] { Draw(&held_); }, *this));
  }

  static std::string StrangersText() {
    return T_("publish_name_strangers", "Strangers can reach it, not only your network.");
  }

  // ---- one name ----

  void ShowName(const Name* name) {
    if (!name) {
      CloseInner();
      return;
    }
    const bool isOpen = name->state_id == urnet::SidecarPublishNameStateOpen;
    state_.Show(StateText(*name) + (name->error_id.empty() ? "" : "\n" + ErrorText(name->error_id)));
    // while it is open, and then by its name: for whoever has the link, the address itself is a
    // secret, which stands in no text and in no log
    copy_.Show(isOpen && !name->url.empty() ? std::vector<std::string>{name->key}
                                            : std::vector<std::string>{},
               [&](Row& row, size_t) {
                 ShowCopyRow(row, T_("burner_address_label", "Address"), name->url, name->host,
                             true);
                 if (name->url_secret)
                   row.SetAction({T_("vless_copy_link", "Copy link"),
                                  [&row, url = name->url] { CopyText(row, url, true); }});
               });
    ShowLink(isOpen && name->audience_id == urnet::SidecarBridgeAudienceLink ? name : nullptr);
    facts_.Show({{T_("publish_name_field", "Name"), Outside(name->host)},
                 {T_("approval_field_port_program", "Program on the port"),
                  ServiceText(name->service)},
                 {T_("publish_name_port", "Port"), std::to_string(name->port)},
                 {T_("approval_field_audience", "Who can open it"),
                  bot::GoAppAudienceWords(name->audience_id)}});
    strangers_->set_visible(name->strangers &&
                            name->state_id != urnet::SidecarPublishNameStateEnded);
    OpenInner("name " + name->key, Outside(name->host), [this] {
      open_.clear();
      Redraw();
    });
  }

  // For whoever has the link: what having it means, or that there is none yet, and another.
  void ShowLink(const Name* name) {
    if (!name) {
      link_.Show({});
      return;
    }
    link_.Show(name->url.empty()
                   ? T_("publish_name_no_link", "There is no link yet, so nobody can open it.")
                   : T_("publish_name_link_secret",
                        "Whoever has the link gets in. Share it only with people you trust."),
               Action{T_("publish_name_new_link", "Make a new link"),
                      [this, key = name->key, host = name->host] { AskNewLink(key, host); }, false,
                      name->can_new_link});
  }

  void AskNewLink(const std::string& key, const std::string& host) {
    Question question;
    question.title = Format(T_("publish_name_new_link_title", "Make a new link for {}?"),
                            InSentence(Outside(host)));
    question.body =
        T_("publish_name_new_link_line",
           "The link you have now stops working at once, also for everyone who is using it.");
    question.act = T_("publish_name_new_link", "Make a new link");
    question.danger = true;
    Confirm(*this, question, [this, alive = alive(), key] {
      if (!alive.expired()) Act([key](const Controller& c) { c.newLink(key); });
    });
  }

  std::vector<FootButton> NameFoot(const Name& name) {
    std::vector<FootButton> foot;
    if (name.can_stop)
      foot.push_back({ButtonKind::Secondary,
                      {T_("publish_name_stop", "Stop publishing"),
                       [this, key = name.key, host = name.host] { AskStop(key, host); }, true,
                       !name.working}});
    if (name.can_forget)
      foot.push_back({ButtonKind::Secondary,
                      {T_("publish_name_forget", "Remove from the list"),
                       [this, key = name.key] {
                         Act([key](const Controller& c) { c.forgetName(key); });
                       },
                       false, !name.working}});
    if (name.state_id == urnet::SidecarPublishNameStateAsking && !name.approval_id.empty())
      foot.push_back({ButtonKind::Primary,
                      {T_("bot_thr_review", "Review"), [this, id = name.approval_id] {
                         context().open(Route{"pending_approvals", id});
                       }}});
    if (name.state_id == urnet::SidecarPublishNameStateOpen && !name.url.empty())
      foot.push_back({ButtonKind::Primary, {T_("widget_open", "Open"), [url = name.url] {
                                              ext_launch::OpenSignInPage(url);
                                            }}});
    if (name.can_again)
      foot.push_back({ButtonKind::Primary,
                      {T_("publish_name_again", "Publish again"),
                       [this, key = name.key] {
                         form_.Close();
                         Act([key](const Controller& c) { c.openAgain(key); });
                       },
                       false, !name.working}});
    return foot;
  }

  void AskStop(const std::string& key, const std::string& host) {
    Question question;
    question.title = Format(T_("publish_name_stop_title", "Stop publishing {}?"),
                            InSentence(Outside(host)));
    question.body = T_("publish_name_stop_line",
                       "The address stops working at once. The program keeps running.");
    question.act = T_("publish_name_stop", "Stop publishing");
    question.danger = true;
    Confirm(*this, question, [this, alive = alive(), key] {
      if (!alive.expired()) Act([key](const Controller& c) { c.stopName(key); });
    });
  }

  // ---- the form ----

  void ShowForm(const Form* form) {
    if (!form) {
      form_.Close();
      return;
    }
    if (form_.Open(T_("publish_name_give", "Give it a public name"),
                   [this] { Act([](const Controller& c) { c.closeForm(); }); }))
      MakeForm(*form);
    if (port_) {
      if (form->port_text != port_->text() && !IsTypedIn(*port_))
        port_->Fill(form->port_text);
      // nothing typed yet is no fault
      port_->SetWrong(!form->port_error_id.empty() && !form->port_text.empty(),
                      PortErrorText(form->port_error_id));
    }
    if (form->name != name_->text() && !IsTypedIn(*name_)) name_->Fill(form->name);
    name_->SetWrong(!form->name_error_id.empty() && !form->name.empty(),
                    form->name_error_id.empty() ? std::string() : ErrorText(form->name_error_id));
    const bool portStands = !form->port_text.empty() && form->port_error_id.empty();
    SetLine(*service_, portStands && !form->reading ? ServiceText(form->service) : std::string());
    SetLine(*host_, Outside(form->host));
    const auto& audiences = ValuesOf(form->audience_ids);
    who_->Show(audiences, [&](Row& row, size_t at) {
      row.ShowWhole();
      row.SetTitle(bot::GoAppAudienceWords(audiences[at]));
      row.SetChoice(audiences[at] == form->audience_id);
      row.OnPress([this, audience = audiences[at], millis = form->duration_millis] {
        Act([audience, millis](const Controller& c) { c.setChoice(audience, millis); });
      });
    });
    const auto& lengths = ValuesOf(form->durations_millis);
    std::vector<std::string> keys;
    for (const int64_t length : lengths) keys.push_back(std::to_string(length));
    howLong_->Show(keys, [&](Row& row, size_t at) {
      row.ShowWhole();
      row.SetTitle(bot::GoAppLengthWords(lengths[at]));
      row.SetChoice(lengths[at] == form->duration_millis);
      row.OnPress([this, audience = form->audience_id, millis = lengths[at]] {
        Act([audience, millis](const Controller& c) { c.setChoice(audience, millis); });
      });
    });
    warned_->set_visible(form->strangers);
    SetLine(*network_,
            form->shows_network
                ? Format(T_("publish_name_network_shown",
                            "{} will stay in the public lists of certificates for good. The name "
                            "before it isn’t listed."),
                         InSentence(Outside(form->network_host)))
                : std::string());
    const std::string why = form->step_id == urnet::SidecarPublishNameStepChanged
                                ? RefusalText(urnet::SidecarTeamErrorChanged, {})
                            : form->step_id == urnet::SidecarPublishNameStepFailed
                                ? ErrorText(form->error_id)
                                : std::string();
    if (!why.empty() && why != why_->get_text().raw()) Announce(form_.sheet(), why);
    why_->Show(why);
    form_.ShowAct(form->can_publish, form->step_id == urnet::SidecarPublishNameStepWorking,
                  [this, digest = form->digest] {
                    Act([digest](const Controller& c) { c.publish(digest); });
                  },
                  // what follows from it stands at the end: Publish waits until that was seen
                  form->digest);
  }

  void MakeForm(const Form& form) {
    Gtk::Box& words = form_.column();
    port_ = nullptr;
    const Glib::ustring port = T_("publish_name_port", "Port");
    if (form.port_fixed) {
      auto* card = Gtk::make_managed<FactsCard>();
      card->Show({{port, form.port_text}});
      words.append(*card);
    } else {
      port_ = Gtk::make_managed<LineField>(port, LineField::Kind::Number);
      port_->Fill(form.port_text);
      port_->onEdit = [this](const std::string& text) {
        Act([text](const Controller& c) { c.setPort(text); });
      };
      words.append(*port_);
    }
    service_ = MakeNote({});
    words.append(*service_);
    name_ = Gtk::make_managed<LineField>(T_("publish_name_field", "Name"), LineField::Kind::Exact);
    name_->Fill(form.name);
    name_->onEdit = [this](const std::string& text) {
      Act([text](const Controller& c) { c.setName(text); });
    };
    words.append(*name_);
    host_ = MakeNote({});
    words.append(*host_);
    words.append(*MakeSectionTitle(T_("go_app_publish_who", "Who may open it?")));
    who_ = Gtk::make_managed<KeyedGroup>();
    words.append(*who_);
    words.append(*MakeSectionTitle(T_("go_app_publish_long", "For how long?")));
    howLong_ = Gtk::make_managed<KeyedGroup>();
    words.append(*howLong_);
    warned_ = bot::MakeWords(StrangersText(), "ur-sc-warned");
    words.append(*warned_);
    network_ = MakeParagraph({});
    words.append(*network_);
    words.append(*MakeParagraph(
        T_("publish_name_next",
           "Next, you approve it under Pending approvals. Nothing is open before that. The name "
           "works while the computer is awake, and ends when ur or the app restarts there.")));
    why_ = Gtk::make_managed<Why>();
    words.append(*why_);
    form_.SetAct(T_("go_app_publish", "Publish"), false);
    (port_ ? port_ : name_)->child_focus(Gtk::DirectionType::TAB_FORWARD);
  }

  // What is typed is the person's: an answer to an earlier letter never takes it back.
  static bool IsTypedIn(const Gtk::Widget& field) {
    return (field.get_state_flags() & Gtk::StateFlags::FOCUS_WITHIN) ==
           Gtk::StateFlags::FOCUS_WITHIN;
  }

  static void SetLine(Gtk::Label& label, const std::string& text) {
    label.set_text(text);
    label.set_visible(!text.empty());
  }

  const Place place_;
  Snapshot held_;
  bool started_ = false;  // the form that the page was opened for
  std::string open_;      // the name whose page is open
  Gtk::Label* device_ = nullptr;
  MessageCard unavailable_;
  HeadRead read_;
  KeyedGroup names_;
  // the open name
  MessageCard state_;
  KeyedGroup copy_;
  MessageCard link_;
  FactsCard facts_;
  Gtk::Label* strangers_ = nullptr;
  // the form
  StepSheet form_;
  LineField* port_ = nullptr;
  Gtk::Label* service_ = nullptr;
  LineField* name_ = nullptr;
  Gtk::Label* host_ = nullptr;
  KeyedGroup* who_ = nullptr;
  KeyedGroup* howLong_ = nullptr;
  Gtk::Label* warned_ = nullptr;
  Gtk::Label* network_ = nullptr;
  Why* why_ = nullptr;
};

#ifdef UR_DEVELOPER_SHELL
Name SampleName(const char* key, const char* host, const char* state, const char* ended = "") {
  Name name;
  name.key = key;
  name.host = host;
  name.url = "https://" + name.host;
  name.port = 3000;
  name.service = "Vite";
  name.audience_id = urnet::SidecarBridgeAudienceMembers;
  name.until_millis = 1'798'300'000'000;
  name.state_id = state;
  name.ended_id = ended;
  return name;
}

Snapshot SampleNames() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.device_name = "office-desktop";
  Name asking = SampleName("1", "shop.acme.ur.network", urnet::SidecarPublishNameStateAsking);
  asking.approval_id = "019b5a10-0000-0000-0000-00000000000a";
  asking.can_stop = true;
  Name opening = SampleName("2", "docs.acme.ur.network", urnet::SidecarPublishNameStateOpening);
  opening.service = {};
  opening.port = 8080;
  opening.can_stop = true;
  Name open = SampleName("3", "a-name-as-long-as-names-may-be-for-one-port.acme.ur.network",
                         urnet::SidecarPublishNameStateOpen);
  open.audience_id = urnet::SidecarBridgeAudiencePublic;
  open.strangers = open.can_stop = true;
  Name ended = SampleName("4", "old.acme.ur.network", urnet::SidecarPublishNameStateEnded,
                          urnet::SidecarPublishNameEndedChanged);
  ended.can_again = ended.can_forget = true;
  Name link = SampleName("5", "demo.acme.ur.network", urnet::SidecarPublishNameStateOpen);
  link.audience_id = urnet::SidecarBridgeAudienceLink;
  link.strangers = link.can_stop = link.url_secret = link.can_new_link = true;
  Name noLink = SampleName("6", "new.acme.ur.network", urnet::SidecarPublishNameStateOpen);
  noLink.audience_id = urnet::SidecarBridgeAudienceLink;
  noLink.strangers = noLink.can_stop = noLink.can_new_link = true;
  noLink.url.clear();
  snapshot.names = std::vector<Name>{asking, opening, open, link, noLink, ended};
  return snapshot;
}

Form SampleForm() {
  Form form;
  form.port_text = "3000";
  form.service = "Vite";
  form.name = "shop";
  form.host = "shop.acme.ur.network";
  form.audience_ids = std::vector<std::string>{
      urnet::SidecarBridgeAudienceMembers,  urnet::SidecarBridgeAudienceDevices,
      urnet::SidecarBridgeAudienceAccounts, urnet::SidecarBridgeAudienceInvited,
      urnet::SidecarBridgeAudienceLink,     urnet::SidecarBridgeAudiencePublic};
  form.audience_id = urnet::SidecarBridgeAudiencePublic;
  form.durations_millis =
      std::vector<int64_t>{3'600'000, 24 * int64_t{3'600'000}, 7 * 24 * int64_t{3'600'000}};
  form.duration_millis = 24 * int64_t{3'600'000};
  form.strangers = form.shows_network = form.can_publish = true;
  form.network_host = "acme.ur.network";
  form.digest = "1";
  return form;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample,
                            const std::string& open = {}) {
    areas.AddPreview(name, {Section::Account, {}, [=](const ScreenContext& context) -> Screen* {
                              auto* screen = Gtk::make_managed<PublicNamesScreen>(context);
                              screen->ShowNameSample(sample, open);
                              return screen;
                            }});
  };
  const Snapshot all = SampleNames();
  add("public-names", all);
  add("public-name-asks", all, "1");
  add("public-name", all, "3");
  add("public-name-ended", all, "4");
  add("public-name-link", all, "5");
  add("public-name-no-link", all, "6");
  Snapshot none;
  none.read = SampleRead<urnet::SidecarReadState>("empty");
  none.device_name = all.device_name;
  add("public-names-none", none);
  Snapshot form = none;
  form.form = SampleForm();
  form.form->port_fixed = true;
  add("public-name-new", form);
  form.form->port_fixed = false;
  form.form->port_text = "22";
  form.form->port_error_id = urnet::SidecarPublishNameErrorPortOwn;
  form.form->name = "shop-";
  form.form->name_error_id = urnet::SidecarPublishNameErrorInvalid;
  form.form->host = {};
  form.form->audience_id = urnet::SidecarBridgeAudienceMembers;
  form.form->strangers = form.form->can_publish = false;
  add("public-name-new-wrong", form);
  form.form = SampleForm();
  form.form->step_id = urnet::SidecarPublishNameStepFailed;
  form.form->error_id = urnet::SidecarPublishNameErrorNotReached;
  add("public-name-new-failed", form);
  Snapshot away = none;
  away.read = SampleRead<urnet::SidecarReadState>("unavailable");
  away.read->error_id = urnet::SidecarThreadLinkNotAnswering;
  add("public-names-away", away);
  Snapshot old = none;
  old.unavailable_id = urnet::SidecarPublishNameUnavailableOldDevice;
  add("public-names-old", old);
}
#endif

}  // namespace

void AddPublicNames(Areas& areas) {
  areas.AddScreen(kPublicNames, MakesScreen<PublicNamesScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
