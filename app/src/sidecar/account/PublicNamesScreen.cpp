// The public names of one device's ports (BR6): each name with its state, and the form that
// asks for one. That device checks the port, asks a person and opens the name; the page gives
// what was typed and the person's presses, and says that a name is up only where it is. A
// name can stand on a domain of the network's own (decision 1532): then its page also has the
// DNS records to set and the press that adds the address. A service's, a device's and a name's
// own words are others'.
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
using Record = urnet::SidecarPublishNameRecord;

// Beside every name of an enclave's: its agents can change what the address leads to.
const char* CloudText() {
  return T_("publish_name_cloud_note",
            "Whoever may open an address of this enclave reaches the program on it, which its "
            "agents can change.");
}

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
    return T_("publish_name_enclave_stopped",
              "This enclave isn’t running, so its ports have no public names.");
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
  if (id == urnet::SidecarPublishNameEndedNoInternet)
    return T_("publish_name_ended_no_internet",
              "Ended. This enclave’s internet access was turned off.");
  return T_("publish_name_ended_failed", "It couldn’t be opened. Nobody can reach it.");
}

// What a name that was open before ur or the app started again there waits for. It opens by
// itself, which may take days. An id that this app doesn't know is `failed`.
std::string WaitingText(const std::string& id) {
  if (id == urnet::SidecarPublishNameWaitsNetwork)
    return T_("publish_name_waiting_network",
              "Not open yet: the computer is still connecting to your network. It opens by "
              "itself.");
  if (id == urnet::SidecarPublishNameWaitsPortClosed)
    return T_("publish_name_waiting_port_closed",
              "Not open: no program is on the port. It opens by itself once the program runs "
              "again.");
  if (id == urnet::SidecarPublishNameWaitsChanged)
    return T_("publish_name_waiting_changed",
              "Not open: another program is on the port, or one the computer can’t recognize. To "
              "give it the name, stop this one and publish again.");
  if (id == urnet::SidecarPublishNameWaitsPlan)
    return T_("publish_name_waiting_plan",
              "Not open: your plan doesn’t allow this address now. It opens by itself once it "
              "does.");
  if (id == urnet::SidecarPublishNameWaitsRules)
    return T_("publish_name_waiting_rules",
              "Not open: the network’s rules don’t allow it now. It opens by itself once they "
              "do.");
  if (id == urnet::SidecarPublishNameWaitsTaken)
    return T_("publish_name_waiting_taken",
              "Not open: another device has this name. It opens by itself once the name is free.");
  return T_("publish_name_waiting_failed",
            "Not open yet: it couldn’t be opened. The computer tries again by itself.");
}

bool IsOwnOpening(const Name& name) {
  return name.own && name.state_id == urnet::SidecarPublishNameStateOpening;
}

// The CAA record is what is missing: before it the address can't be added.
bool WaitsForCaa(const Name& name) {
  if (name.record_way_id != urnet::SidecarPublishNameWayAddress) return false;
  for (const Record& record : ValuesOf(name.records)) {
    if (record.found && (record.use_id == urnet::SidecarPublishNameRecordCaa ||
                         record.use_id == urnet::SidecarPublishNameRecordCaaDomain))
      return false;
  }
  return true;
}

// What an address on an own domain waits for, while it isn't open.
std::string OwnStateText(const Name& name) {
  if (name.own_state_id == urnet::SidecarPublishNameOwnRecords) {
    if (WaitsForCaa(name))
      return T_("publish_name_own_records_first",
                "Set these DNS records where you manage the domain. Once the CAA record is seen, "
                "you can add the address to your network here.");
    return T_("publish_name_own_records",
              "Set these DNS records where you manage the domain. It can take a while until "
              "they’re seen everywhere.");
  }
  if (name.own_state_id == urnet::SidecarPublishNameOwnUnallowed) {
    if (!name.can_allow)
      return T_("publish_name_error_role",
                "Only an Owner or Admin can change the network’s addresses.");
    return T_("publish_name_own_unallowed",
              "Everything is ready. Add this address to your network.");
  }
  if (name.own_state_id == urnet::SidecarPublishNameOwnChecking)
    return T_("publish_name_own_checking",
              "Checking who can get certificates for it. This takes about ten minutes. You can "
              "close the app.");
  if (name.own_state_id == urnet::SidecarPublishNameOwnRefused)
    return T_("publish_name_own_refused",
              "This address is no longer in your network. The domain or its CAA record may have "
              "changed. Check both, then add it again.");
  return T_("publish_name_opening",
            "Opening. The certificate can take a few minutes. You can close the app.");
}

std::string OwnProblemText(const std::string& id) {
  if (id == urnet::SidecarPublishNameOwnProblemTerms)
    return T_("publish_name_own_problem_terms",
              "Let’s Encrypt changed its terms. Stop publishing, then publish again to agree to "
              "them.");
  if (id == urnet::SidecarPublishNameOwnProblemAccount)
    return T_("publish_name_own_problem_account",
              "The key for this domain’s certificates is on someone else’s computer. They can "
              "share it, or publish the page from there.");
  if (id == urnet::SidecarPublishNameOwnProblemAdmin)
    return T_("publish_name_own_problem_admin",
              "The first page on a domain has to be published from a computer of an Owner or "
              "Admin.");
  if (id == urnet::SidecarPublishNameOwnProblemCaa)
    return T_("publish_name_own_problem_caa",
              "The domain’s CAA records don’t let Let’s Encrypt give this address a certificate. "
              "Add the record below to them.");
  return {};
}

// How an own address is led here, and what that lets others do. `host` is another's words.
std::string WayText(const std::string& id) {
  return id == urnet::SidecarPublishNameWayAlias
             ? T_("publish_name_way_alias", "One CNAME record")
             : T_("publish_name_way_address", "A and AAAA records");
}
std::string WayNote(const std::string& id, const std::string& host) {
  const std::string where = InSentence(Outside(host));
  if (id == urnet::SidecarPublishNameWayAlias)
    return Format(T_("publish_name_way_alias_note",
                     "This is simpler. It also lets URnetwork get certificates for {}."),
                  where);
  return Format(T_("publish_name_way_address_note",
                   "With the CAA record beside them, and no other one there, only you can get "
                   "certificates for {}. If our addresses change, you set the A and AAAA records "
                   "again."),
                where);
}

std::string StateText(const Name& name) {
  if (name.state_id == urnet::SidecarPublishNameStateAsking)
    return T_("publish_name_asking", "Waiting for your approval");
  if (IsOwnOpening(name)) return OwnStateText(name);
  if (name.state_id == urnet::SidecarPublishNameStateOpening)
    return T_("publish_name_opening",
              "Opening. The certificate can take a few minutes. You can close the app.");
  if (name.state_id == urnet::SidecarPublishNameStateOpen) {
    if (name.until_ended) return T_("publish_name_open_until_ended", "Open until you end it");
    // 0: when it ends isn't known
    return name.until_millis <= 0
               ? std::string()
               : Format(T_("bot_thr_until", "Until {}"), InSentence(DayAndTime(name.until_millis)));
  }
  // which limit of the plan it is comes before that it is the plan
  if (name.limit) return LimitText(name.limit);
  return name.state_id == urnet::SidecarPublishNameStateWaiting ? WaitingText(name.waits_id)
                                                                : EndedText(name.ended_id);
}

std::string ServiceText(const std::string& service) {
  return service.empty() ? std::string(T_("publish_name_unknown_service", "Unknown program"))
                         : Outside(service);
}

// `until`: when a new network may have one more address.
std::string ErrorText(const std::string& id, int64_t until = 0) {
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
  if (id == urnet::SidecarPublishNameErrorNoInternet)
    return T_("publish_name_error_no_internet",
              "This enclave has no internet access. Choose another way under “Internet access” "
              "first.");
  // an address on an own domain
  if (id == urnet::SidecarPublishNameErrorOwnTaken)
    return T_("publish_name_error_own_taken",
              "Another page of this computer has this address already.");
  if (id == urnet::SidecarPublishNameErrorOwnNone)
    return T_("publish_name_error_own_none",
              "This computer can’t get certificates for your own domains.");
  if (id == urnet::SidecarPublishNameErrorRole)
    return T_("publish_name_error_role",
              "Only an Owner or Admin can change the network’s addresses.");
  if (id == urnet::SidecarPublishNameErrorSignIn)
    return T_("publish_name_error_sign_in", "Sign in again, then try once more.");
  if (id == urnet::SidecarPublishNameErrorEntries)
    return T_("publish_name_error_entries",
              "Your plan has no DNS entries left for this address.");
  if (id == urnet::SidecarPublishNameErrorFirstDays)
    return Format(T_("publish_name_error_first_days",
                     "A new network can’t have one more public address before {}."),
                  InSentence(DayAndTime(until)));
  if (id == urnet::SidecarPublishNameErrorRestricted)
    return T_("publish_name_error_restricted",
              "Your network can’t have one more public address while it’s restricted.");
  if (id == urnet::SidecarPublishNameErrorMapped)
    return T_("publish_name_error_mapped",
              "This address leads to another page of your network already.");
  if (id == urnet::SidecarPublishNameErrorRefused)
    return T_("publish_name_error_address_refused",
              "This address couldn’t be added. Check that the domain is still yours under Custom "
              "domain.");
  return T_("publish_name_error_failed", "That didn’t work. Nothing was opened.");
}

std::string PortErrorText(const std::string& id) {
  if (id == urnet::SidecarPublishNameErrorInvalid)
    return T_("publish_name_error_port_number", "A port is a number from 1 to 65535.");
  return id.empty() ? std::string() : ErrorText(id);
}

// The records to set where the domain's DNS is, each whole: its type, then its name and its
// value exactly as they are set. `text` beside a CAA record says what it is for.
std::string RecordNote(const Record& record) {
  if (record.use_id == urnet::SidecarPublishNameRecordCaa)
    return T_("publish_name_own_record_caa",
              "Required. It lets only your own certificate account get certificates for this "
              "address.");
  if (record.use_id == urnet::SidecarPublishNameRecordCaaDomain)
    return T_("publish_name_own_record_caa_domain",
              "Required. It counts for the domain and every address under it. If another service "
              "gets certificates there, add a CAA record for that service too.");
  return {};
}

void AddRecord(Gtk::Box& column, const Record& record) {
  column.append(*MakeFacts({{Outside(record.type), record.found ? "✓" : ""}}));
  for (const std::string& value : {record.name, record.value}) {
    if (value.empty()) continue;
    column.append(*bot::MakeExact(value));
    auto* copy = MakeButton(ButtonKind::Text,
                            {T_("copy", "Copy"), [&column, value] { CopyText(column, value); }});
    copy->set_halign(Gtk::Align::START);
    column.append(*copy);
  }
  if (const std::string note = RecordNote(record); !note.empty()) {
    auto* words = MakeNote(note);
    words->set_margin(0);
    column.append(*words);
  }
}

// The host of an address that a browser may open, "" for any other.
std::string WebHostOf(const std::string& url) {
  constexpr std::string_view kScheme = "https://";
  if (url.rfind(kScheme, 0) != 0) return {};
  const size_t end = url.find_first_of("/?#", kScheme.size());
  return url.substr(kScheme.size(), end == std::string::npos ? end : end - kScheme.size());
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
    cloud_ = column().AddNote(CloudText());
    column().AddCard(names_);

    inner().AddCard(state_);
    problem_ = bot::MakeWords({}, "ur-sc-warned");
    inner().AddBlock(*problem_);
    // one block: what the press lets URnetwork do is never scrolled apart from it
    caution_ = bot::MakeWords({}, "ur-sc-warned");
    allowBlock_.append(*caution_);
    allow_ = MakeButton(ButtonKind::Primary,
                        {T_("publish_name_own_allow", "Add address"), [this] {
                           Act([key = open_](const Controller& c) { c.allowHost(key); });
                         }});
    allowBlock_.append(*allow_);
    inner().AddBlock(allowBlock_);
    recordsFold_.onChosen = [this](bool shown) { recordsShown_ = shown; };
    inner().AddBlock(recordsFold_);
    inner().AddCard(check_);
    inner().AddCard(copy_);
    inner().AddCard(link_);
    also_ = inner().AddNote({});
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
    cloud_->set_visible(shows && now.cloud_computer);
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
                  (name.error_id.empty()
                       ? ""
                       : "\n" + ErrorText(name.error_id, name.until_error_millis)));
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
    ShowState(*name);
    ShowAllow(*name);
    ShowRecords(*name);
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
    SetLine(*also_, isOpen && name->own && !name->also_host.empty()
                        ? Format(T_("publish_name_also", "It also opens at {}."),
                                 InSentence(Outside(name->also_host)))
                        : std::string());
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

  void ShowState(const Name& name) {
    std::string words = StateText(name);
    std::optional<Action> act;
    if (!name.error_id.empty()) {
      words += "\n" + ErrorText(name.error_id, name.until_error_millis);
      // the same press works once that is done
      if (name.error_id == urnet::SidecarPublishNameErrorSignIn)
        act = Action{T_("sign_in", "Sign in"), [this] { context().host.SignInToAccount(); }};
    }
    state_.Show(words, act);
    SetLine(*problem_, name.own ? OwnProblemText(name.own_problem_id) : std::string());
  }

  // Adds the address to the network's zone, by the person's press alone. By a CNAME record that
  // also lets URnetwork get certificates for it: whoever presses may not have chosen that.
  void ShowAllow(const Name& name) {
    const bool offers = name.own && name.can_allow;
    SetLine(*caution_, offers && name.record_way_id == urnet::SidecarPublishNameWayAlias
                           ? WayNote(name.record_way_id, name.host)
                           : std::string());
    allow_->set_sensitive(!name.working);
    allowBlock_.set_visible(offers);
  }

  // The records: in sight while they are to be set, folded away once the address is open.
  void ShowRecords(const Name& name) {
    const std::string& state = name.own_state_id;
    const bool isOpen = name.state_id == urnet::SidecarPublishNameStateOpen;
    const bool toSet = name.own_problem_id == urnet::SidecarPublishNameOwnProblemCaa ||
                       (IsOwnOpening(name) && (state == urnet::SidecarPublishNameOwnRecords ||
                                               state == urnet::SidecarPublishNameOwnChecking ||
                                               state == urnet::SidecarPublishNameOwnRefused));
    static const std::vector<Record> nothing;
    const std::vector<Record>& records =
        name.own && (toSet || isOpen) ? ValuesOf(name.records) : nothing;
    std::string stamp = name.key;
    for (const Record& record : records)
      stamp += "\n" + record.use_id + " " + record.type + " " + record.name + " " + record.value +
               (record.found ? " found" : "");
    // drawn again only as they change: a press on Copy keeps its button
    if (std::exchange(recordsStamp_, stamp) != stamp) {
      while (Gtk::Widget* child = records_.get_first_child()) records_.remove(*child);
      for (const Record& record : records) AddRecord(records_, record);
    }
    if (std::exchange(recordsOf_, name.key) != name.key) recordsShown_ = false;
    recordsFold_.SetOpen(toSet || recordsShown_, !toSet);
    recordsFold_.set_visible(!records.empty());
    const bool checks = !records.empty() && toSet && (name.can_check || 0 < name.checked_millis);
    check_.Show(checks ? std::vector<std::string>{name.key} : std::vector<std::string>{},
                [&](Row& row, size_t) {
                  row.ShowWhole();
                  row.SetTitle(0 < name.checked_millis
                                   ? Format(T_("burner_records_checked", "Checked {}"),
                                            AgoText(name.checked_millis))
                                   : std::string(T_("publish_name_way", "DNS records")));
                  if (name.can_check) {
                    row.SetAction({T_("burner_records_check", "Check now"),
                                   [this, key = name.key] {
                                     Act([key](const Controller& c) { c.checkRecords(key); });
                                   },
                                   false, !name.working});
                  } else {
                    row.SetValue("");
                  }
                  row.SetBusy(name.working);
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
    const bool own = !form->domain.empty();
    const std::string host = form->host.empty() ? form->domain : form->host;
    ShowDomains(*form);
    if (form->name != name_->text() && !IsTypedIn(*name_)) name_->Fill(form->name);
    // nothing before an own domain is the domain itself
    name_->SetWrong(!form->name_error_id.empty() && (own || !form->name.empty()),
                    form->name_error_id.empty() ? std::string() : ErrorText(form->name_error_id));
    const bool portStands = !form->port_text.empty() && form->port_error_id.empty();
    SetLine(*service_, portStands && !form->reading ? ServiceText(form->service) : std::string());
    SetLine(*host_, Outside(form->host));
    SetLine(*formAlso_, own && !form->also_host.empty()
                             ? Format(T_("publish_name_also", "It also opens at {}."),
                                      InSentence(Outside(form->also_host)))
                             : std::string());
    ShowWays(*form, host);
    formCloud_->set_visible(held_.cloud_computer);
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
      // the last of them may be no length: it stays until the person ends it (decision 1553)
      row.SetTitle(lengths[at] == urnet::SidecarPublishNameUntilEndedMillis
                       ? T_("publish_name_until_ended", "Until I end it")
                       : bot::GoAppLengthWords(lengths[at]));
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
    SetLine(*shown_, own ? Format(T_("publish_name_own_shown",
                                     "{} will stay in the public lists of certificates for good."),
                                  InSentence(Outside(host)))
                         : std::string());
    const bool agrees = own && !form->terms_url.empty();
    SetLine(*terms_, agrees ? T_("publish_name_own_terms",
                                 "Its certificate comes from Let’s Encrypt. By publishing, you "
                                 "agree to Let’s Encrypt’s terms.")
                            : "");
    const std::string web = agrees ? WebHostOf(form->terms_url) : std::string();
    termsLink_->Show(web.empty() ? std::vector<std::string>{} : std::vector<std::string>{web},
                     [&](Row& row, size_t) {
                       row.SetTitle(Outside(web));
                       row.SetNote(Outside(form->terms_version));
                       row.SetGo();
                       row.OnPress([url = form->terms_url] { ext_launch::OpenUri(url); });
                     });
    next_->set_text(
        own ? T_("publish_name_own_next",
                 "Next, you approve it under Pending approvals and set its DNS records. Nothing is "
                 "open before that. The page works while the computer is awake, and comes back by "
                 "itself whenever ur or the app runs there again.")
            : T_("publish_name_next",
                 "Next, you approve it under Pending approvals. Nothing is open before that. The "
                 "name works while the computer is awake, and comes back by itself whenever ur "
                 "or the app runs there again."));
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

  // A name of ours, or one on a domain that the network has proved. The sdk says who is offered
  // one, and why none is.
  void ShowDomains(const Form& form) {
    const auto& domains = ValuesOf(form.domains);
    std::vector<std::string> keys;
    if (!domains.empty()) {
      keys.push_back("");
      keys.insert(keys.end(), domains.begin(), domains.end());
    } else if (form.domains_reason_id == urnet::SidecarPublishNameDomainsNone) {
      keys.push_back("add");
    } else if (form.domains_reason_id == urnet::SidecarPublishNameDomainsSignIn) {
      keys.push_back("sign in");
    } else if (form.domains_reason_id == urnet::SidecarPublishNameDomainsUnread) {
      keys.push_back("retry");
    }
    domains_->Show(keys, [&](Row& row, size_t at) {
      row.ShowWhole();
      if (!domains.empty()) {
        const std::string& domain = keys[at];
        row.SetTitle(Outside(domain.empty() ? form.network_host : domain));
        row.SetChoice(domain == form.domain);
        row.OnPress([this, domain] {
          Act([domain](const Controller& c) { c.setDomain(domain); });
        });
      } else if (keys[at] == "add") {
        row.SetTitle(T_("publish_name_domain_add", "Use your own domain"));
        row.SetGo();
        row.OnPress([this] { OpenDomains(); });
      } else if (keys[at] == "sign in") {
        row.SetTitle(T_("publish_name_domain_sign_in",
                        "To use your own domain, sign in to your account again."));
        row.SetAction({T_("sign_in", "Sign in"), [this] { SignInForDomains(); }});
      } else {
        row.SetTitle(T_("publish_name_domain_unread", "Your own domains couldn’t be read."));
        row.SetAction(
            {T_("retry", "Retry"), [this] { Act([](const Controller& c) { c.refresh(); }); }});
      }
    });
    SetLine(*domainNote_, domains.empty() && form.domains_reason_id ==
                                                 urnet::SidecarPublishNameDomainsRole
                              ? T_("publish_name_domain_role",
                                   "Only an Owner or Admin can use the network’s own domains.")
                              : "");
    domainTitle_->set_visible(!keys.empty() || domainNote_->get_visible());
  }

  // The domains are read again once the person is signed in, which can take minutes.
  void SignInForDomains() {
    context().host.SignInToAccount(Host::AccountSignInFor::Pages, [this, alive = alive()](bool kept) {
      if (kept && alive.lock()) Act([](const Controller& c) { c.refresh(); });
    });
  }

  // Custom domain, in place of the sheet: not within the press, whose row goes with it.
  void OpenDomains() {
    Glib::signal_idle().connect_once(sigc::track_object(
        [this] {
          form_.Close();
          Act([](const Controller& c) { c.closeForm(); });
          context().open(Route{kTeamDomains});
        },
        *this));
  }

  // The DNS records that lead an own address here. What the simpler way lets URnetwork do is a
  // caution while it is chosen, under the choice and behind no press.
  void ShowWays(const Form& form, const std::string& host) {
    static const std::vector<std::string> nothing;
    const std::vector<std::string>& ways =
        form.domain.empty() ? nothing : ValuesOf(form.record_way_ids);
    const auto cautions = [&form](const std::string& way) {
      return way == urnet::SidecarPublishNameWayAlias && way == form.record_way_id;
    };
    ways_->Show(ways, [&](Row& row, size_t at) {
      const std::string& way = ways[at];
      row.ShowWhole();
      row.SetTitle(WayText(way));
      row.SetNoteLines(-1);
      row.SetNote(cautions(way) ? std::string() : WayNote(way, host));
      row.SetChoice(way == form.record_way_id);
      row.OnPress([this, way] { Act([way](const Controller& c) { c.setRecordWay(way); }); });
    });
    SetLine(*wayCaution_, !form.domain.empty() && cautions(form.record_way_id)
                              ? WayNote(form.record_way_id, host)
                              : std::string());
    wayTitle_->set_visible(!ways.empty());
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
    domainTitle_ = MakeSectionTitle(T_("publish_name_domain", "Domain"));
    words.append(*domainTitle_);
    domains_ = Gtk::make_managed<KeyedGroup>();
    words.append(*domains_);
    domainNote_ = MakeNote({});
    words.append(*domainNote_);
    name_ = Gtk::make_managed<LineField>(T_("publish_name_field", "Name"), LineField::Kind::Exact);
    name_->Fill(form.name);
    name_->onEdit = [this](const std::string& text) {
      Act([text](const Controller& c) { c.setName(text); });
    };
    words.append(*name_);
    host_ = MakeNote({});
    words.append(*host_);
    formAlso_ = MakeNote({});
    words.append(*formAlso_);
    wayTitle_ = MakeSectionTitle(T_("publish_name_way", "DNS records"));
    words.append(*wayTitle_);
    ways_ = Gtk::make_managed<KeyedGroup>();
    words.append(*ways_);
    wayCaution_ = bot::MakeWords({}, "ur-sc-warned");
    words.append(*wayCaution_);
    formCloud_ = MakeNote(CloudText());
    words.append(*formCloud_);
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
    shown_ = MakeParagraph({});
    words.append(*shown_);
    terms_ = MakeParagraph({});
    words.append(*terms_);
    termsLink_ = Gtk::make_managed<KeyedGroup>();
    words.append(*termsLink_);
    next_ = MakeParagraph({});
    words.append(*next_);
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
  Gtk::Label* cloud_ = nullptr;
  MessageCard unavailable_;
  HeadRead read_;
  KeyedGroup names_;
  // the open name
  MessageCard state_;
  Gtk::Label* problem_ = nullptr;
  Gtk::Box allowBlock_{Gtk::Orientation::VERTICAL, 8};
  Gtk::Label* caution_ = nullptr;
  Gtk::Button* allow_ = nullptr;
  Gtk::Box records_{Gtk::Orientation::VERTICAL, 8};
  FoldSection recordsFold_{T_("publish_name_way", "DNS records"), records_};
  std::string recordsStamp_;
  std::string recordsOf_;      // the name whose records these are
  bool recordsShown_ = false;  // unfolded by the person, on an open name
  KeyedGroup check_;
  Gtk::Label* also_ = nullptr;
  KeyedGroup copy_;
  MessageCard link_;
  FactsCard facts_;
  Gtk::Label* strangers_ = nullptr;
  // the form
  StepSheet form_;
  LineField* port_ = nullptr;
  Gtk::Label* service_ = nullptr;
  Gtk::Widget* domainTitle_ = nullptr;
  KeyedGroup* domains_ = nullptr;
  Gtk::Label* domainNote_ = nullptr;
  LineField* name_ = nullptr;
  Gtk::Label* host_ = nullptr;
  Gtk::Label* formAlso_ = nullptr;
  Gtk::Widget* wayTitle_ = nullptr;
  KeyedGroup* ways_ = nullptr;
  Gtk::Label* wayCaution_ = nullptr;
  Gtk::Label* formCloud_ = nullptr;
  KeyedGroup* who_ = nullptr;
  KeyedGroup* howLong_ = nullptr;
  Gtk::Label* warned_ = nullptr;
  Gtk::Label* network_ = nullptr;
  Gtk::Label* shown_ = nullptr;
  Gtk::Label* terms_ = nullptr;
  KeyedGroup* termsLink_ = nullptr;
  Gtk::Label* next_ = nullptr;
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

Record SampleRecord(const char* use, const char* type, const char* name, const char* value,
                    bool found = false) {
  Record record;
  record.use_id = use;
  record.type = type;
  record.name = name;
  record.value = value;
  record.found = found;
  return record;
}

// Names on a domain of the network's own, each at another step.
Snapshot SampleOwnNames() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.device_name = "office-desktop";
  const Record caa = SampleRecord(urnet::SidecarPublishNameRecordCaa, "CAA", "www.example.com",
                                  "0 issue \"letsencrypt.org; accounturi=https://example.com/1\"");
  const Record four = SampleRecord(urnet::SidecarPublishNameRecordAddress, "A", "www.example.com",
                                   "192.0.2.10");
  const Record six = SampleRecord(urnet::SidecarPublishNameRecordAddress, "AAAA",
                                  "www.example.com", "2001:db8::10");
  const auto own = [](const char* key, const char* host, const char* state, const char* step,
                      const char* way) {
    Name name = SampleName(key, host, state);
    name.own = name.can_stop = true;
    name.also_host = "shop.acme.ur.network";
    name.own_state_id = step;
    name.record_way_id = way;
    return name;
  };
  Name records = own("1", "www.example.com", urnet::SidecarPublishNameStateOpening,
                     urnet::SidecarPublishNameOwnRecords, urnet::SidecarPublishNameWayAddress);
  records.records = std::vector<Record>{caa, four, six};
  records.can_check = true;
  records.checked_millis = 1'766'000'000'000;
  Name add = own("2", "docs.example.com", urnet::SidecarPublishNameStateOpening,
                 urnet::SidecarPublishNameOwnUnallowed, urnet::SidecarPublishNameWayAlias);
  add.can_allow = true;
  Name refused = own("3", "example.com", urnet::SidecarPublishNameStateOpening,
                     urnet::SidecarPublishNameOwnRefused, urnet::SidecarPublishNameWayAddress);
  refused.records = std::vector<Record>{caa, four};
  refused.can_check = true;
  refused.own_problem_id = urnet::SidecarPublishNameOwnProblemCaa;
  refused.error_id = urnet::SidecarPublishNameErrorSignIn;
  Name open = own("4", "shop.example.com", urnet::SidecarPublishNameStateOpen,
                  urnet::SidecarPublishNameOwnOpen, urnet::SidecarPublishNameWayAlias);
  open.records = std::vector<Record>{SampleRecord(urnet::SidecarPublishNameRecordAddress, "CNAME",
                                                  "shop.example.com", "shop.acme.ur.network",
                                                  true)};
  snapshot.names = std::vector<Name>{records, add, refused, open};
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
  Snapshot stays = all;
  for (Name& name : *stays.names) {
    if (name.state_id != urnet::SidecarPublishNameStateOpen) continue;
    name.until_ended = true;
    name.until_millis = 0;
  }
  add("public-names-until-ended", stays);
  stays.form = SampleForm();
  stays.form->durations_millis->push_back(urnet::SidecarPublishNameUntilEndedMillis);
  stays.form->duration_millis = urnet::SidecarPublishNameUntilEndedMillis;
  add("public-name-new-until-ended", stays);
  Snapshot waits = all;
  waits.names->clear();
  for (const char* id :
       {urnet::SidecarPublishNameWaitsNetwork, urnet::SidecarPublishNameWaitsPortClosed,
        urnet::SidecarPublishNameWaitsChanged, urnet::SidecarPublishNameWaitsPlan,
        urnet::SidecarPublishNameWaitsRules, urnet::SidecarPublishNameWaitsTaken,
        urnet::SidecarPublishNameWaitsFailed}) {
    Name name = SampleName(id, "shop.acme.ur.network", urnet::SidecarPublishNameStateWaiting);
    name.url.clear();
    name.until_millis = 0;
    name.waits_id = id;
    name.until_ended = name.can_stop = true;
    waits.names->push_back(name);
  }
  add("public-names-waiting", waits);
  add("public-name-waiting", waits, urnet::SidecarPublishNameWaitsChanged);
  const Snapshot own = SampleOwnNames();
  add("public-names-own", own);
  add("public-name-own-records", own, "1");
  add("public-name-own-add", own, "2");
  add("public-name-own-refused", own, "3");
  add("public-name-own", own, "4");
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
  form.form->domains_reason_id = urnet::SidecarPublishNameDomainsNone;
  add("public-name-new-no-domain", form);
  form.form->domains_reason_id = urnet::SidecarPublishNameDomainsSignIn;
  add("public-name-new-domain-sign-in", form);
  form.form->domains_reason_id = {};
  form.form->domains = std::vector<std::string>{"example.com", "example.org"};
  form.form->domain = "example.com";
  form.form->name = "www";
  form.form->host = "www.example.com";
  form.form->also_host = "shop.acme.ur.network";
  form.form->record_way_ids = std::vector<std::string>{urnet::SidecarPublishNameWayAddress,
                                                       urnet::SidecarPublishNameWayAlias};
  form.form->record_way_id = urnet::SidecarPublishNameWayAddress;
  form.form->terms_url = "https://letsencrypt.org/documents/terms.pdf";
  form.form->terms_version = "1.5";
  add("public-name-new-own", form);
  form.form->record_way_id = urnet::SidecarPublishNameWayAlias;
  add("public-name-new-own-alias", form);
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
