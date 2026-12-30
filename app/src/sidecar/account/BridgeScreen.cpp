// Bridge (BR1 to BR4): every device with what is on it and New enclave under them, one
// device's enclave, harnesses and endpoints or everyone's endpoints, and one endpoint with
// what would open it where it is blocked. One controller holds them all, so a device's
// page stands beside the devices.
// SPDX-License-Identifier: MPL-2.0
#include "ExternalLaunch.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/BridgeAccess.hpp"
#include "sidecar/account/BridgeNetwork.hpp"
#include "sidecar/account/FileLinks.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/compute/Plans.hpp"
#include "sidecar/bot/compute/TierParts.hpp"
#include "sidecar/bot/compute/TiersPage.hpp"
#include "sidecar/settings/DisclosureView.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarBridgeViewController;
using Snapshot = urnet::SidecarBridgeSnapshot;
using Device = urnet::SidecarBridgeDeviceRow;
using Entry = urnet::SidecarBridgeEntryRow;
using Live = urnet::SidecarBridgeLive;
using Local = urnet::SidecarBridgeLocal;
using Port = urnet::SidecarBridgeLocalPort;
using Rule = urnet::SidecarBridgeRule;
using Use = urnet::SidecarBridgeUse;
using Change = urnet::SidecarBridgeLocalChange;
using Facts = FactsCard::Facts;

constexpr const char* kThisDevice = "this_device";

// ---- words ---------------------------------------------------------------------

std::string Upper(const std::string& text) { return Glib::ustring(text).uppercase(); }

std::string OwnerWords(const std::string& id) {
  if (id == kThisDevice) return T_("manage_devices_this_device", "This device");
  if (id == "own") return T_("bridge_own_device", "Your other device");
  if (id == "member") return T_("bridge_member_device", "Member’s device");
  if (id == "tagged") return T_("bridge_tagged_device", "Tagged device");
  return {};
}

// "" for a device that answers.
std::string StatusWords(const std::string& id) {
  if (id == urnet::SidecarBridgeStatusSuspended)
    return T_("bridge_device_suspended", "Device suspended");
  if (id == urnet::SidecarBridgeStatusOffline) return T_("network_menu_offline", "Offline");
  if (id == urnet::SidecarBridgeStatusWaiting) return T_("network_menu_badge_waiting", "Waiting");
  if (id == urnet::SidecarBridgeStatusUnavailable)
    return T_("bridge_list_unavailable", "Device list unavailable");
  if (id == urnet::SidecarBridgeStatusNoAddress)
    return T_("network_menu_badge_no_address", "No address");
  if (id == urnet::SidecarBridgeStatusNotFromHere)
    return T_("network_menu_badge_not_from_here", "Not from here");
  return {};
}

std::string BadgeWords(const std::string& id) {
  if (id == "listed") return T_("bridge_listed", "Listed");
  if (id == "reachable") return T_("bridge_reachable", "Reachable");
  if (id == "blocked") return T_("blocked", "Blocked");
  if (id == "shared_port") return T_("network_menu_badge_shared_port", "Shared port");
  if (id == "not_from_here") return T_("network_menu_badge_not_from_here", "Not from here");
  if (id == "no_address") return T_("network_menu_badge_no_address", "No address");
  if (id == "offline") return T_("network_menu_offline", "Offline");
  return {};
}

std::string SectionWords(const std::string& id) {
  if (id == urnet::SidecarBridgeSectionPublic) return T_("bridge_section_public", "Public names");
  if (id == urnet::SidecarBridgeSectionServices) return T_("bridge_section_services", "Services");
  if (id == urnet::SidecarBridgeSectionForwards) return T_("bridge_section_forwards", "Forwards");
  if (id == urnet::SidecarBridgeSectionRoutes)
    return T_("bridge_section_routes", "Subnets and local devices");
  return {};
}

std::string DeviceName(const Device& device) {
  if (!device.name.empty()) return Outside(device.name);
  if (device.whose_id == kThisDevice) return OwnerWords(kThisDevice);
  if (!device.private_name.empty()) return Outside(device.private_name);
  return T_("sessions_device_unknown", "Unknown device");
}

// The address, else the name it is published under, else its port.
std::string EntryName(const Entry& entry) {
  for (const std::string& name : {entry.address, entry.name, entry.private_name}) {
    if (!name.empty()) return Outside(name);
  }
  return std::to_string(entry.port);
}

std::string KindWords(const Entry& entry) {
  std::string kind;
  if (entry.kind_id == "forward") kind = T_("bridge_forward", "Forward");
  if (entry.kind_id == "map") kind = T_("bridge_port_map", "Port map");
  if (entry.kind_id == "sock") kind = T_("bridge_named_socket", "Named socket");
  if (entry.kind_id == "tls" || entry.kind_id == "ssh") kind = Upper(entry.kind_id);
  return JoinFacts({kind, Upper(entry.proto_id)});
}

// "TCP 3000", in the digits the port is typed in.
std::string PortName(const Port& port) {
  const std::string number = std::to_string(port.port);
  return Outside(port.proto_id.empty() ? number : Upper(port.proto_id) + " " + number);
}

// ---- the page -------------------------------------------------------------------

using DirectLinks = urnet::SidecarDirectLinksSnapshot;

class BridgeScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  // `link` is what the Bot's screens share: the form of a new enclave, and the sessions
  // that a harness opens.
  explicit BridgeScreen(const ScreenContext& context, bot::BotLinkPtr link = {})
      : ControllerScreen(context, T_("account_bridge", "Bridge")),
        link_(std::move(link)),
        devices_(ListWindow::Newest::Top, T_("account_bridge", "Bridge")),
        endpoints_(ListWindow::Newest::Top, T_("bridge_endpoints", "Endpoints")),
        access_({[this](int64_t hours) {
                   Act([hours](const Controller& c) { c.setAccessHours(hours); });
                 },
                 [this](const std::string& reason) {
                   Act([reason](const Controller& c) { c.askAccess(reason); });
                 },
                 [this] { Act([](const Controller& c) { c.cancelAccess(); }); },
                 [this] { Act([](const Controller& c) { c.retryRule(); }); }}),
        use_(*this),
        change_(*this),
        stop_(*this),
        new_([this](int64_t version) {
          Act([version](const Controller& c) { c.makeEnclave(version); });
        }, [this] { CancelEnclave(); }) {
    MakeDevices();
    MakeEndpoints();
    MakeEntry();
    network_.onStop = [this](const DeviceNetwork::Enclave& enclave) {
      Act([id = enclave.id, version = enclave.version](const Controller& c) {
        c.stopEnclave(id, version);
      });
    };
    network_.onDelete = [this](const DeviceNetwork::Enclave& enclave) {
      Act([id = enclave.id, version = enclave.version](const Controller& c) {
        c.deleteEnclave(id, version);
      });
    };
    network_.onProviderKeys = [this](const DeviceNetwork::Enclave& enclave, bool on) {
      Act([id = enclave.id, version = enclave.version, on](const Controller& c) {
        c.setEnclaveProviderKeys(id, version, on);
      });
    };
    network_.onInternet = [this](const DeviceNetwork::Enclave& enclave) {
      internetOf_ = enclave.id;
      ShowInternetWays();
    };
    network_.onSupport = [this] { this->context().follow(Section::Support, {}); };
    network_.onHarness = [this](const DeviceNetwork::Harness& harness) { OpenHarness(harness); };
    MakeLinks();
    SetBody(devices_);
    KeepTitleEnd();
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openBridgeViewController(api);
    });
  }

#ifdef UR_DEVELOPER_SHELL
  // The page of an enclave with the ways it can reach the internet over it.
  void ShowInternetSample(const Snapshot& page) {
    ShowSample(page);
    internetOf_ = page.enclave->id;
    ShowInternetWays();
  }
  // The page with a sample of its file links, and the sheet over it that makes or opens one.
  enum class LinkSheet { None, Make, Open };
  void ShowLinksSample(const Snapshot& page, const FileLinks::Snapshot& links, LinkSheet sheet) {
    ShowSample(page);
    if (sheet == LinkSheet::None) links_->Show(&links);
    if (sheet == LinkSheet::Make) links_->ShowMakeSample(links);
    if (sheet == LinkSheet::Open) links_->ShowOpenSample(links);
  }
#endif

 protected:
  void Draw(const Snapshot* snapshot) override {
    ReadWords words{T_("bridge_no_devices", "No devices listed"),
                    T_("bridge_list_unavailable", "Device list unavailable")};
    devices_.failed = endpoints_.failed = words.failed;
    const ReadView view = ReadViewFor(snapshot, words);
    for (HeadRead* read : {&devicesRead_, &endpointsRead_, &entryRead_}) read->Show(view);
    DrawDevices(snapshot, view.body == ReadBody::Content);
    DrawEndpoints(snapshot, view.body == ReadBody::Content);
    const bool open = snapshot && snapshot->entry;
    DrawEntry(open ? snapshot : nullptr);
    ShowPage(snapshot);
    ShowNewEnclave(snapshot, view.body == ReadBody::Content);
    ShowUse(snapshot ? snapshot->use : std::nullopt);
    ShowChange(snapshot);
    ShowStop(snapshot);
  }

  void OnInner() override {
    devices_.RedrawRows();
    endpoints_.RedrawRows();
  }

 private:
  // ---- the devices (BR1) ----

  void MakeDevices() {
    head_.SetUnder(kGapBlock);
    head_.AddBlock(waits_);
    head_.AddCard(live_);
    search_ =
        MakeSearch(T_("bridge_search_devices", "Search devices"), [this](const std::string& query) {
          Act([query](const Controller& c) { c.setDevicesQuery(query); });
        });
    head_.AddBlock(*search_);
    head_.AddBlock(devicesRead_);
    head_.AddCard(everyone_);
    ownOnly_ = head_.AddNote(T_("bridge_own_only", "Only your own devices are listed here."));
    incomplete_ = head_.AddNote(T_("bridge_list_truncated", "Some endpoints aren’t shown"));
    head_.AddBlock(newSlot_);
    newSlot_.set_visible(false);
    devices_.SetHead(head_);
    devicesRead_.OnRetry([this] { Refresh(); });
    devices_.onOlder = [this] { Act([](const Controller& c) { c.loadMoreDevices(); }); };
    devices_.onNewer = [this] { Act([](const Controller& c) { c.loadEarlierDevices(); }); };
    devices_.onAtNewest = [this](bool at) {
      devicesAtStart_ = at;
      TellStart();
    };
    devices_.MakeCards([this](Row& row, const Device& device) {
      row.SetTitle(DeviceName(device));
      // whose it is, unless its name says so
      const bool said = device.whose_id == kThisDevice && device.name.empty();
      const std::string goApps = BridgeGoApps(device);
      const std::string facts =
          JoinFacts({said ? "" : OwnerWords(device.whose_id), Outside(device.address),
                     BridgeHolds(device)});
      bot::SetTier(row, device.tier_id);
      row.SetNoteLines(-1);
      row.SetNote(facts + (facts.empty() || goApps.empty() ? "" : "\n") + goApps);
      const std::string status = StatusWords(device.status_id);
      if (!ShowEnclaveState(row, device)) {
        row.SetGo(status.empty() ? CountText(device.public_count + device.port_count +
                                             device.subnet_count + device.lan_device_count)
                                 : status);
      }
      row.SetSelected(device.key == shownDevice_ && !openKey().empty());
      row.OnPress(
          [this, key = device.key] { Act([key](const Controller& c) { c.openDevice(key); }); });
    });
  }

  void DrawDevices(const Snapshot* snapshot, bool shown) {
    if (snapshot && snapshot->devices) devices_.ShowRows(*snapshot->devices, snapshot->device_rows);
    search_->set_visible(snapshot && snapshot->devices_size_id != urnet::SidecarSizeSmall);
    everyone_.Show(
        shown ? std::vector<std::string>{"all"} : std::vector<std::string>{},
        [&](Row& row, size_t) {
          row.SetTitle(T_("bridge_endpoints", "Endpoints"));
          row.SetNote(JoinFacts({Outside(snapshot->network_name), Outside(snapshot->block)}));
          row.SetGo(CountText(snapshot->endpoint_count));
          row.SetSelected(snapshot->endpoints_open && !snapshot->device);
          row.OnPress([this] { Act([](const Controller& c) { c.openEndpoints(std::string()); }); });
        });
    ownOnly_->set_visible(shown && snapshot->own_lists_only);
    incomplete_->set_visible(shown && snapshot->subnets_incomplete);
    ShowLive(snapshot ? snapshot->live : std::nullopt);
  }

  // What goes on under the devices (BR1): what other networks share, and files by link.
  void MakeLinks() {
    under_.SetUnder(kGapBlock);
    devices_.SetTail(under_);
    auto* shares = under_.AddGroup();
    auto* row = Gtk::make_managed<Row>(T_("netshare_title", "Shared with other networks"));
    row->SetGo();
    row->OnPress([this] { this->context().open(Route{kNetworkShares}); });
    shares->Add(*row);
    links_ = std::make_unique<FileLinks>(*this, context().host, under_);
    links_->Take(Hold<FileLinks::Controller, FileLinks::Snapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openFileLinksViewController(api);
        },
        [this](const FileLinks::Snapshot* snapshot) { links_->Show(snapshot); }));
    under_.AddCard(direct_);
    directHold_ = &Hold<urnet::SidecarDirectLinksViewController, DirectLinks>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openDirectLinksViewController(api);
        },
        [this](const DirectLinks* snapshot) { DrawDirect(snapshot); });
  }

  // One switch for the whole network, there once it is known how it stands.
  void DrawDirect(const DirectLinks* links) {
    const bool shows = links && links->read && links->read->state == urnet::SidecarReadContent;
    direct_.Show(
        shows ? std::vector<std::string>{"direct"} : std::vector<std::string>{},
        [&](Row& row, size_t) {
          std::string said;
          if (links->error_id == urnet::SidecarDirectLinksErrorOffline) {
            said = T_("direct_links_error_offline", "No connection. Nothing changed.");
          } else if (links->is_fixed || links->error_id == urnet::SidecarDirectLinksErrorRole) {
            said = T_("direct_links_admin", "Only an Owner or Admin can change this.");
          } else if (!links->error_id.empty()) {
            said = T_("direct_links_error_failed", "That didn’t work. Try again.");
          }
          row.ShowWhole();
          row.SetTitle(T_("direct_links_title", "Direct connections"));
          row.SetNoteLines(-1);
          row.SetNote(std::string(links->on ? T_("direct_links_on",
                                                 "Devices of this network connect straight to "
                                                 "each other where they can. That’s faster, and "
                                                 "each one sees the other’s internet address. "
                                                 "Guests always come through relays.")
                                            : T_("direct_links_off",
                                                 "Everything between the devices of this "
                                                 "network goes through relays.")) +
                      (said.empty() ? "" : "\n" + said));
          row.SetSwitch(links->on, [this](bool on) {
            directHold_->Act(
                [on](const urnet::SidecarDirectLinksViewController& c) { c.setOn(on); });
          });
          row.set_sensitive(links->can_change || links->saving);
          row.SetSaving(links->saving);
        });
  }

  // Nothing while the page follows the network, which is how it should be.
  void ShowLive(const std::optional<Live>& live) {
    const std::string state = live ? live->state_id : std::string();
    if (state != urnet::SidecarBridgeLiveReview) disclosing_ = false;
    if (state != shownLive_) {
      shownLive_ = state;
      while (Gtk::Widget* child = waits_.get_first_child()) waits_.remove(*child);
      const bool review = state == urnet::SidecarBridgeLiveReview;
      if (review) {
        AttentionParts parts;
        parts.title = T_("bridge_not_live", "This list isn’t live");
        parts.text = T_("bridge_not_live_you",
                        "Changes don’t show here until you agree to share this device’s list.");
        parts.actions = {{T_("other_device_review", "Review"), [this] { ReviewDisclosure(); }}};
        waits_.append(*MakeAttention(parts));
      }
      waits_.set_visible(review);
    }
    const bool network = state == urnet::SidecarBridgeLiveNetwork;
    const bool said = network || state == urnet::SidecarBridgeLiveUnknown;
    live_.Show(
        said ? std::vector<std::string>{state} : std::vector<std::string>{}, [&](Row& row, size_t) {
          row.SetTitle(T_("bridge_not_live", "This list isn’t live"));
          row.ShowWhole();
          row.SetNoteLines(-1);
          row.SetNote(network ? T_("bridge_not_live_admin",
                                   "Changes don’t show here until an Owner or Admin agrees to "
                                   "share the devices’ lists.")
                              : T_("bridge_publish_unavailable",
                                   "Publishing consent could not be verified"));
          if (network) {
            row.SetIcon(*MakeStatus(Dot::Waiting, {}));
          } else {
            row.SetAction({T_("retry", "Retry"), [this] { Refresh(); }});
          }
        });
  }

  // The whole text that is asked before this device tells the others what it offers.
  void ReviewDisclosure() {
    disclosing_ = true;
    if (shownText_) Act([version = shownText_](const Controller& c) { c.openDisclosure(version); });
    Act([](const Controller& c) {
      c.closeEntry();
      c.closeEndpoints();
    });
    ShowDisclosure();
  }

  // ---- New enclave, under the devices ----

  void CancelEnclave() {
    Act([](const Controller& c) { c.cancelEnclave(); });
  }

  // Pinned under the list. The page beside it has the foot while one is open, and then it
  // stands at the list's top.
  void ShowNewEnclave(const Snapshot* snapshot, bool shown) {
    const auto* value = snapshot && snapshot->new_enclave ? &*snapshot->new_enclave : nullptr;
    const bool shows = shown && value && !disclosing_;
    if (value) new_.Show(*value);
    const bool foot = shows && openKey().empty();
    Gtk::Box* place = !shows ? nullptr : foot ? &newFoot_ : &newSlot_;
    if (place != newPlace_) {
      if (newPlace_) newPlace_->remove(new_);
      if (place) place->append(new_);
      newPlace_ = place;
      newSlot_.set_visible(place == &newSlot_);
    }
    if (foot) {
      SetFoot(&newFoot_);
    } else if (newFooted_ && !disclosing_ &&
               !(snapshot && snapshot->entry && !EntryFoot(*snapshot).empty())) {
      // the page that opened has no buttons of its own to take its place
      SetFoot(nullptr);
    }
    newFooted_ = foot;
    bot::KeepTiers(tiers_, value && value->needs_tiers, *this, context().host,
                   [this] { CancelEnclave(); });
    if (!value) return;
    // its form, where one tap isn't enough: once for each time that it is asked for
    if (value->open_form > formOpened_) {
      formOpened_ = value->open_form;
      if (link_) {
        bot::Plans& plans = bot::PlansFor(link_, context());
        plans.OpenEnclave(false, EnclaveFormWhy(value->why_form_id));
      }
    }
    // the row that the tap made, once it is there
    if (value->made_key != madeShown_ &&
        (value->made_key.empty() || devices_.GoTo(value->made_key))) {
      madeShown_ = value->made_key;
    }
  }

  // What isn't pushed goes with it, so it is asked first. The approval that a deletion needs
  // comes by itself then, as for every request.
  void ShowStop(const Snapshot* snapshot) {
    const auto* enclave = snapshot && snapshot->enclave ? &*snapshot->enclave : nullptr;
    const bool stops = enclave && enclave->stop_step_id == urnet::SidecarBridgeStepConfirm;
    const bool deletes = enclave && enclave->delete_step_id == urnet::SidecarBridgeStepConfirm;
    const bool changes = enclave && enclave->internet &&
                         enclave->internet->step_id == urnet::SidecarBridgeStepConfirm;
    const bool lends = enclave && enclave->provider_keys &&
                       enclave->provider_keys->step_id == urnet::SidecarBridgeStepConfirm;
    if (!stops && !deletes) {
      if (lends) {
        AskProviderKeys(enclave->id, enclave->provider_keys->warning_id);
      } else if (changes) {
        AskInternet(enclave->id, *enclave->internet);
      } else {
        stop_.Show(std::nullopt);
      }
      return;
    }
    ActSheet::Face face;
    face.id = 1;
    if (deletes) {
      face.phase = (enclave->delete_loses_work ? "delete work " : "delete ") + enclave->id;
      face.title = T_("bridge_enclave_delete_title", "Delete this enclave?");
      face.act = Action{T_("bridge_enclave_delete", "Delete"),
                        [this, id = enclave->id] {
                          Act([id](const Controller& c) { c.confirmDeleteEnclave(id); });
                        },
                        true};
      face.left = [this, id = enclave->id] {
        Act([id](const Controller& c) { c.cancelDeleteEnclave(id); });
      };
      if (stop_.Show(face))
        stop_.column().append(*MakeParagraph(
            enclave->delete_loses_work
                ? T_("bridge_enclave_delete_body_work",
                     "Its machine, name and settings are deleted, and work that your agents "
                     "haven’t pushed to a repository is lost. This can’t be undone.")
                : T_("bridge_enclave_delete_body",
                     "Its name and settings are deleted. This can’t be undone.")));
      return;
    }
    face.phase = "confirm " + enclave->id;
    face.title = T_("bridge_enclave_stop_title", "Stop this enclave?");
    face.act = Action{T_("bridge_enclave_stop", "Stop"),
                      [this, id = enclave->id] {
                        Act([id](const Controller& c) { c.confirmStopEnclave(id); });
                      },
                      true};
    face.left = [this, id = enclave->id] {
      Act([id](const Controller& c) { c.cancelStopEnclave(id); });
    };
    if (stop_.Show(face))
      stop_.column().append(*MakeParagraph(T_("bridge_enclave_stop_body",
                                              "Work that your agents haven’t pushed to a "
                                              "repository is lost.")));
  }

  // Its agents spend from the person's keys then, so what follows is read first.
  void AskProviderKeys(const std::string& id, const std::string& warning) {
    ActSheet::Face face;
    face.id = 1;
    face.phase = "provider keys " + id + "\n" + warning;
    face.title = T_("bridge_enclave_keys_title",
                    "Let this enclave’s agents use your provider keys?");
    face.act = Action{T_("turn_on", "Turn on"), [this, id] {
                        Act([id](const Controller& c) { c.confirmEnclaveProviderKeys(id); });
                      }};
    face.left = [this, id] {
      Act([id](const Controller& c) { c.cancelEnclaveProviderKeys(id); });
    };
    if (!stop_.Show(face)) return;
    stop_.column().append(*MakeParagraph(
        T_("bridge_enclave_keys_body",
           "They can spend from each key up to its limit, with the models you chose. The enclave "
           "keeps a copy of the keys, out of its agents’ reach.")));
    if (warning == urnet::SidecarBridgeProviderKeysCathedral)
      stop_.column().append(*MakeParagraph(
          T_("bridge_enclave_keys_cathedral",
             "On Cathedral, URnetwork’s account key and Cathedral’s staff could read your "
             "provider keys.")));
  }

  // Another way to the internet, with what follows from it. The yes files the request that
  // the person approves.
  void AskInternet(const std::string& id, const urnet::SidecarBridgeInternet& internet) {
    const std::vector<std::string> says = InternetQuestion(internet);
    ActSheet::Face face;
    face.id = 1;
    face.phase = "internet " + id;
    for (const std::string& text : says) face.phase += "\n" + text;
    face.title = T_("approval_act_egress_change", "Change internet access");
    face.act = Action{T_("change", "Change"), [this, id] {
                        Act([id](const Controller& c) { c.confirmEnclaveInternet(id); });
                      }};
    face.left = [this, id] { Act([id](const Controller& c) { c.cancelEnclaveInternet(id); }); };
    if (!stop_.Show(face)) return;
    for (const std::string& text : says) stop_.column().append(*MakeParagraph(text));
  }

  // The ways to choose from. They follow the page, and close with it and with the choice.
  void ShowInternetWays() {
    const bool open = enclave_ && enclave_->internet && enclave_->internet->can_change &&
                      enclave_->id == internetOf_;
    if (!open) internetOf_.clear();
    bot::Keep(
        waysSheet_, open,
        [&] {
          auto sheet = std::make_unique<LiveSheet>(
              *this, T_("approval_field_internet", "Internet access"), [this] { LeaveWays(); });
          ways_ = Gtk::make_managed<KeyedGroup>();
          sheet->column().append(*ways_);
          sheet->column().append(*MakeNote(
              T_("bridge_internet_note", "Your own devices stay reachable with every choice.")));
          return sheet;
        },
        [&](LiveSheet&) {
          account::ShowInternetWays(
              *ways_, *enclave_->internet,
              [this, id = enclave_->id, version = enclave_->version](const std::string& key) {
                LeaveWays();
                Act([id, version, key](const Controller& c) {
                  c.chooseEnclaveInternet(id, version, key);
                });
              });
        });
  }
  // a sheet can't go while its own button or row is still being pressed
  void LeaveWays() {
    internetOf_.clear();
    Glib::signal_idle().connect_once([this, alive = alive()] {
      if (!alive.expired()) ShowInternetWays();
    });
  }

  // A harness of the open device, in Bot: its session, its agents or its attached runs.
  void OpenHarness(const DeviceNetwork::Harness& harness) {
    if (harness.open_id == urnet::SidecarBridgeOpenRun) {
      if (openHere_) {
        if (link_)
          link_->Ask([agent = harness.agent_id](bot::BotLink::Run& run) { run.ShowAgent(agent); });
        context().follow(Section::Bot, {});
        return;
      }
      context().follow(Section::Bot,
                       {Route{"T2"}, bot::RemoteRoute({harness.harness_key, harness.agent_id,
                                                       harness.run_id, openName_,
                                                       harness.name})});
    } else if (harness.open_id == urnet::SidecarBridgeOpenSessions) {
      openSessions_ = harness.key;
      ShowSessions();
    } else if (harness.open_id == urnet::SidecarBridgeOpenAgents) {
      context().follow(Section::Bot, {Route{"T2", harness.harness_key}});
    } else if (harness.open_id == urnet::SidecarBridgeOpenAttached) {
      context().follow(Section::Bot, {bot::AttachedRunsRoute(harness.attached_run_id)});
    } else if (harness.open_id == urnet::SidecarBridgeOpenAttachedRuns) {
      context().follow(Section::Bot, {bot::AttachedRunsRoute()});
    }
  }

  // The sessions of a connected harness that has more than one, in the order of the snapshot.
  // It follows the row it was opened from, and closes once that has nothing to choose from.
  void ShowSessions() {
    const DeviceNetwork::Harness* of = nullptr;
    for (const auto& harness : harnesses_) {
      if (harness.key == openSessions_ && ValuesOf(harness.sessions).size() > 1) of = &harness;
    }
    if (!of) openSessions_.clear();
    bot::Keep(
        sessionsSheet_, of != nullptr,
        [&] {
          auto sheet = std::make_unique<LiveSheet>(*this, Outside(of->name), [this] {
            openSessions_.clear();
            ShowSessionsLater();
          });
          sessions_ = Gtk::make_managed<KeyedGroup>();
          sheet->column().append(*sessions_);
          return sheet;
        },
        [&](LiveSheet&) {
          const auto& sessions = ValuesOf(of->sessions);
          std::vector<std::string> keys;
          for (const auto& session : sessions) keys.push_back(session.key);
          sessions_->Show(keys, [&](Row& row, size_t index) {
            ShowBridgeHarness(row, sessions[index], true,
                              [this](const DeviceNetwork::Harness& session) {
                                openSessions_.clear();
                                ShowSessionsLater();
                                OpenHarness(session);
                              });
          });
        });
  }
  // a sheet can't go while its own button or row is still being pressed
  void ShowSessionsLater() {
    Glib::signal_idle().connect_once([this, alive = alive()] {
      if (!alive.expired()) ShowSessions();
    });
  }

  // ---- the endpoints of a device (BR2), or of everyone (BR3) ----

  void MakeEndpoints() {
    endpointsHead_.SetUnder(kGapBlock);
    endpointsHead_.AddBlock(entrySearchSlot_);
    endpointsHead_.AddBlock(filterSlot_);
    endpointsHead_.AddBlock(endpointsRead_);
    endpointsHead_.AddCard(device_);
    endpointsHead_.AddCard(shareDevice_);
    endpointsHead_.AddCard(publishDevice_);
    updated_ = endpointsHead_.AddNote({});
    network_.Place(endpointsHead_);
    endpointsHead_.AddBlock(confirm_);
    endpointsHead_.AddCard(local_);
    truncated_ = endpointsHead_.AddNote(T_("bridge_list_truncated", "Some endpoints aren’t shown"));
    none_ = endpointsHead_.AddNote({});
    endpoints_.SetHead(endpointsHead_);
    endpointsRead_.OnRetry([this] { Refresh(); });
    endpoints_.onOlder = [this] { Act([](const Controller& c) { c.loadMoreEndpoints(); }); };
    endpoints_.onNewer = [this] { Act([](const Controller& c) { c.loadEarlierEndpoints(); }); };
    endpoints_.onAtNewest = [this](bool at) {
      endpointsAtStart_ = at;
      TellStart();
    };
    endpoints_.MakeCards(
        [this](Row& row, const Entry& entry) {
          row.SetTitle(EntryName(entry));
          row.SetNote(JoinFacts({shownDevice_.empty() ? Outside(entry.device_name) : "",
                                 BadgeWords(entry.badge_id), KindWords(entry),
                                 Outside(entry.description)}));
          // what a person comes for; the page has the rest
          if (entry.can_copy) {
            row.SetAction({T_("copy", "Copy"),
                           [this, entry] { UseEntry(entry, urnet::SidecarBridgeUseCopy); }});
          } else {
            row.SetGo();
          }
          row.OnPress(
              [this, key = entry.key] { Act([key](const Controller& c) { c.openEntry(key); }); });
        },
        [](const Entry& entry) { return SectionWords(entry.section_id); });
  }

  void DrawEndpoints(const Snapshot* snapshot, bool shown) {
    const bool open = snapshot && snapshot->endpoints_open;
    const Device* device = open && snapshot->device ? &*snapshot->device : nullptr;
    const std::string shownDevice = device ? device->key : std::string();
    const bool another = shownDevice != shownDevice_;
    openHere_ = device && device->whose_id == kThisDevice;
    openName_ = device ? device->name : std::string();
    shownDevice_ = shownDevice;
    ShowShare(shareDevice_, shownDevice);
    ShowPublicNames(device);
    using_ =
        snapshot && snapshot->use && snapshot->use->state_id == urnet::SidecarBridgeStepWorking;
    if (snapshot && snapshot->endpoints)
      endpoints_.ShowRows(*snapshot->endpoints, snapshot->endpoint_rows);
    if (another) devices_.RedrawRows();
    // another device's endpoints start with an empty search
    if (another || !entrySearch_) {
      if (entrySearch_) entrySearchSlot_.remove(*entrySearch_);
      entrySearch_ = MakeSearch(T_("bridge_search_endpoints", "Search names, ports and addresses"),
                                [this](const std::string& query) {
                                  Act([query](const Controller& c) { c.setQuery(query); });
                                });
      entrySearchSlot_.append(*entrySearch_);
    }
    entrySearchSlot_.set_visible(open && snapshot->endpoints_size_id != urnet::SidecarSizeSmall);
    ShowFilters(open && !device ? snapshot : nullptr);
    Facts facts;
    if (device) {
      const auto add = [&facts](const char* name, const std::string& value) {
        if (!value.empty()) facts.emplace_back(name, value);
      };
      add(T_("device", "Device"), OwnerWords(device->whose_id));
      add(T_("burner_address_label", "Address"), Outside(device->address));
      add(T_("name_label", "Name"), Outside(device->private_name));
      add(T_("bot_agent_status", "Status"), StatusWords(device->status_id));
    }
    device_.Show(facts);
    const std::string updated =
        device && 0 < device->updated_millis
            ? Format(T_("widget_updated_ago", "Updated {}"), AgoText(device->updated_millis))
            : std::string();
    updated_->set_text(updated);
    updated_->set_visible(!updated.empty());
    network_.Show(device ? snapshot : nullptr);
    enclave_ = device ? snapshot->enclave : std::nullopt;
    ShowInternetWays();
    harnesses_ = device ? ValuesOf(snapshot->harnesses) : std::vector<DeviceNetwork::Harness>{};
    // the sessions of another device's harness are another list
    if (another) openSessions_.clear();
    ShowSessions();
    ShowLocal(open ? snapshot->local : std::nullopt);
    truncated_->set_visible(device && device->truncated);
    none_->set_text(snapshot && (!snapshot->query.empty() || !snapshot->filter_id.empty())
                        ? T_("bridge_no_matching", "No matching published endpoints.")
                        : T_("bridge_no_endpoints", "No endpoints listed"));
    none_->set_visible(shown && open && snapshot->endpoints_empty);
  }

  // Made again where what can be chosen changed.
  void ShowFilters(const Snapshot* snapshot) {
    std::vector<Option> options;
    std::string made;
    if (snapshot && 1 < ValuesOf(snapshot->filters).size()) {
      options.push_back({{}, T_("burner_all", "All")});
      for (const auto& filter : ValuesOf(snapshot->filters)) {
        const std::string name = filter.id == urnet::SidecarBridgeFilterBlocked
                                     ? T_("blocked", "Blocked")
                                     : SectionWords(filter.id);
        options.push_back({filter.id, JoinFacts({name, CountText(filter.count)})});
        made += options.back().label + "\n";
      }
    }
    if (made != filtersMade_) {
      filtersMade_ = made;
      if (filters_) filterSlot_.remove(*filters_);
      filters_ = nullptr;
      if (!options.empty()) {
        filters_ = Gtk::make_managed<Choice>(
            T_("bridge_endpoints", "Endpoints"), options, [this](const std::string& id) {
              Act([id](const Controller& c) { c.openEndpoints(id); });
            });
        filterSlot_.append(*filters_);
      }
      filterSlot_.set_visible(filters_ != nullptr);
    }
    if (filters_ && snapshot) filters_->Set(snapshot->filter_id);
  }

  // What this device tells the others of itself, and the ports it keeps to itself.
  void ShowLocal(const std::optional<Local>& local) {
    std::string unconfirmed;
    std::vector<Port> hidden;
    if (local) {
      std::vector<std::string> shown;
      for (const Port& port : ValuesOf(local->ports)) {
        if (port.hidden) {
          hidden.push_back(port);
        } else {
          shown.push_back(PortName(port));
        }
      }
      if (local->unconfirmed) unconfirmed = JoinFacts(shown) + " ";
      if (local->hidden) hidden.clear();
    }
    if (unconfirmed != shownUnconfirmed_) {
      shownUnconfirmed_ = unconfirmed;
      while (Gtk::Widget* child = confirm_.get_first_child()) confirm_.remove(*child);
      if (!unconfirmed.empty()) {
        AttentionParts parts;
        parts.title = T_("bridge_confirm_ports",
                         "Other devices don’t see these ports until you confirm "
                         "them.");
        parts.text = unconfirmed;
        parts.actions = {{T_("bridge_confirm", "Confirm ports"),
                          [this] { Act([](const Controller& c) { c.confirmDevice(); }); }}};
        confirm_.append(*MakeAttention(parts));
      }
      confirm_.set_visible(!unconfirmed.empty());
    }
    std::vector<std::string> keys;
    if (local) keys.push_back("visible");
    for (const Port& port : hidden) keys.push_back("port " + port.key);
    local_.Show(keys, [&](Row& row, size_t i) {
      if (i == 0) {
        row.SetTitle(T_("bridge_visible", "Visible to other devices"));
        row.SetNote(T_("bridge_all_endpoints", "All endpoints on this device"));
        row.SetSwitch(!local->hidden, [this](bool on) {
          Act([on](const Controller& c) { c.setDeviceHidden(!on); });
        });
        return;
      }
      const Port& port = hidden[i - 1];
      row.SetTitle(PortName(port));
      row.SetNote(Outside(port.label.empty() ? port.description : port.label));
      row.SetAction({T_("burner_category_show", "Show"), [this, key = port.key] {
                       Act([key](const Controller& c) { c.setPortHidden(key, false); });
                     }});
    });
  }

  // ---- one endpoint, and what would open a blocked one (BR4) ----

  void MakeEntry() {
    inner().AddBlock(entryRead_);
    inner().AddCard(facts_);
    uncertain_ = inner().AddNote(
        T_("bridge_address_uncertain", "This address may belong to another device."));
    inner().AddCard(signIn_);
    inner().AddCard(port_);
    inner().AddCard(publish_);
    inner().AddCard(share_);
    ruleTitle_ = inner().AddTitle(T_("bridge_rule_title", "What would open it"));
    inner().AddBlock(ruleRead_);
    inner().AddCard(ruleNone_);
    inner().AddCard(ruleCode_);
    inner().AddCard(ruleFacts_);
    ruleSaid_ = inner().AddNote({});
    inner().AddBlock(access_);
    inner().AddBlock(disclosure_);
    disclosureFailed_ = inner().AddNote(
        T_("bridge_publish_unavailable", "Publishing consent could not be verified"));
    entryRead_.OnRetry([this] { Refresh(); });
    ruleRead_.OnRetry([this] { Act([](const Controller& c) { c.retryRule(); }); });
  }

  // Null for none, and then nothing of one shows.
  void DrawEntry(const Snapshot* snapshot) {
    const Entry* entry = snapshot ? &*snapshot->entry : nullptr;
    Facts facts;
    if (entry) {
      const auto add = [&facts](const char* name, const std::string& value) {
        if (!value.empty()) facts.emplace_back(name, value);
      };
      add(T_("device", "Device"), Outside(entry->device_name));
      add(T_("bot_agent_status", "Status"), BadgeWords(entry->badge_id));
      add(T_("bridge_service", "Service"),
          JoinFacts({KindWords(*entry), Outside(entry->description)}));
      add(T_("name_label", "Name"), Outside(entry->private_name));
      add(T_("bridge_destination", "Destination"), Outside(entry->destination));
      add(T_("expires", "Expires"), DayAndTime(entry->until_millis));
      add(T_("rules", "Rules"), Outside(entry->rule));
    }
    if (!entry) entryRead_.set_visible(false);
    // asking for it, for one who may not add the rule
    access_.Show(snapshot ? snapshot->access : std::nullopt, entry ? entry->key : std::string());
    facts_.Show(facts);
    uncertain_->set_visible(entry && entry->address_uncertain);
    signIn_.Show(entry && entry->can_sign_in ? std::vector<std::string>{"sign-in"}
                                             : std::vector<std::string>{},
                 [&](Row& row, size_t) {
                   row.SetTitle(T_("bridge_visitor_sign_in", "Sign in with URnetwork"));
                   row.SetGo(BridgeAudience(entry->audience_id));
                   row.OnPress([this, route = Route{kBridgeSignIn, std::to_string(entry->port) +
                                                                       " " + entry->name}] {
                     context().open(route);
                   });
                 });
    ShowPort(snapshot);
    // the form for this one's port, on its device
    publish_.Show(entry && entry->can_publish_name ? std::vector<std::string>{entry->key}
                                                   : std::vector<std::string>{},
                  [&](Row& row, size_t) {
                    row.SetTitle(T_("publish_name_give", "Give it a public name"));
                    row.SetGo();
                    row.OnPress([this, route = Route{kPublicNames, std::to_string(entry->port) +
                                                                       " " + entry->device_id}] {
                      context().open(route);
                    });
                  });
    ShowShare(share_, entry ? entry->key : std::string());
    ShowRule(snapshot);
  }

  // The public names of a device's ports. An enclave that isn't running has none, and the row
  // says so.
  void ShowPublicNames(const Device* device) {
    const std::string can = device ? device->publish_name_id : std::string();
    const bool stopped = can == urnet::SidecarBridgePublishNameEnclave;
    const bool shows = stopped || can == urnet::SidecarBridgePublishNameCan;
    publishDevice_.Show(shows ? std::vector<std::string>{device->key} : std::vector<std::string>{},
                        [&](Row& row, size_t) {
                          row.SetTitle(T_("publish_name_title", "Public names"));
                          row.SetNoteLines(-1);
                          row.SetNote(stopped ? T_("publish_name_enclave_stopped",
                                                   "This enclave isn’t running, so its ports "
                                                   "have no public names.")
                                              : "");
                          row.SetGo();
                          row.OnPress([this, key = device->key] {
                            context().open(Route{kPublicNames, "0 " + key});
                          });
                          row.set_sensitive(!stopped);
                        });
  }

  // The way to share this one with another network, whose page says who may.
  void ShowShare(KeyedGroup& card, const std::string& key) {
    card.Show(key.empty() ? std::vector<std::string>{} : std::vector<std::string>{key},
              [&](Row& row, size_t) {
                row.SetTitle(T_("netshare_share_this", "Share with another network"));
                row.SetGo();
                row.OnPress([this, key] { context().open(Route{kNetworkShares, key}); });
              });
  }

  void ShowPort(const Snapshot* snapshot) {
    const Port* mine = nullptr;
    if (snapshot && snapshot->local && snapshot->local->device_id == snapshot->entry->device_id) {
      for (const Port& port : ValuesOf(snapshot->local->ports)) {
        if (!port.hidden && port.port == snapshot->entry->port &&
            port.proto_id == snapshot->entry->proto_id)
          mine = &port;
      }
    }
    if (!mine) labels_.reset();
    port_.Show(mine ? std::vector<std::string>{"label", "visible"} : std::vector<std::string>{},
               [&](Row& row, size_t i) {
                 if (i == 0) {
                   row.SetTitle(T_("bridge_port_label", "Port label"));
                   row.SetGo(Outside(mine->label));
                   row.OnPress([this, port = *mine] { AskLabel(port); });
                   return;
                 }
                 row.SetTitle(T_("bridge_visible", "Visible to other devices"));
                 row.SetSwitch(true, [this, key = mine->key](bool on) {
                   if (!on) Act([key](const Controller& c) { c.setPortHidden(key, true); });
                 });
               });
  }

  // A type names what the label describes, so it goes with one, and is one word.
  void AskLabel(const Port& port) {
    labels_ = std::make_unique<LiveSheet>(*this, T_("bridge_port_label", "Port label"), [] {});
    auto* label = Gtk::make_managed<LineField>(T_("bridge_port_label", "Port label"));
    auto* type = Gtk::make_managed<LineField>(T_("bridge_service_type", "DNS-SD service type"),
                                              LineField::Kind::Address);
    label->Fill(port.label);
    Gtk::Box& words = labels_->column();
    words.append(*label);
    words.append(*type);
    words.append(*MakeNote(T_("bridge_label_scope",
                              "This replaces the port label and DNS-SD type. Leave both empty to "
                              "clear the label and restore the default type.")));
    labels_->SetFoot(Action{T_("save", "Save"), [this, label, type, key = port.key] {
                              Act([key, text = label->text(), service = type->text()](
                                      const Controller& c) { c.setPortLabel(key, text, service); });
                              labels_->Finish();
                            }});
    const auto check = [this, label, type](const std::string&) {
      const std::string text = TrimWhitespace(label->text()),
                        service = TrimWhitespace(type->text());
      labels_->primary()->set_sensitive(
          service.empty() || (!text.empty() && service.find_first_of(" \t") == std::string::npos));
    };
    label->onEdit = type->onEdit = check;
    labels_->present();
  }

  // The one rule that would open a blocked endpoint, and whom else it lets in. Adding it
  // is at the foot.
  void ShowRule(const Snapshot* snapshot) {
    const Rule* rule = snapshot && snapshot->rule ? &*snapshot->rule : nullptr;
    ReadView view{ReadBody::Content, {}, false, Staleness::None, 0};
    if (rule && rule->read)
      view = ReadViewOf(*rule->read,
                        ReadWords{"", T_("bridge_rule_unread",
                                         "The access rules couldn’t be "
                                         "read.")});
    ruleRead_.Show(view);
    const bool shown = rule && view.body == ReadBody::Content;
    const bool none = shown && (!rule->unplanned_id.empty() || rule->id.empty());
    ruleTitle_->set_visible(rule);
    ruleNone_.Show(none ? std::vector<std::string>{"none"} : std::vector<std::string>{},
                   [&](Row& row, size_t) {
                     row.SetTitle(T_("bridge_rule_none", "No single rule would open this."));
                     row.ShowWhole();
                     row.SetNoteLines(-1);
                     row.SetNote(Outside(rule->fix.empty() ? snapshot->entry->rule : rule->fix));
                   });
    ruleCode_.Show(shown && !none ? Outside(rule->rule) : std::string());
    ruleFacts_.Show(
        shown && !none
            ? Facts{{T_("bridge_own_device", "Your other device"), CountText(rule->own_count)},
                    {T_("bridge_member_device", "Member’s device"), CountText(rule->member_count)},
                    {T_("bridge_tagged_device", "Tagged device"), CountText(rule->tagged_count)}}
            : Facts{});
    const std::string said =
        rule ? RuleSaid(*rule, *snapshot->entry, shown, snapshot->access.has_value())
             : std::string();
    ruleSaid_->set_text(said);
    ruleSaid_->set_visible(!said.empty());
  }

  static std::string RuleSaid(const Rule& rule, const Entry& entry, bool shown, bool asks) {
    if (rule.step_id == urnet::SidecarBridgeRuleAdded)
      return T_("bridge_rule_added", "Rule added.");
    if (rule.step_id == urnet::SidecarBridgeRuleChanged)
      return RefusalText(urnet::SidecarTeamErrorChanged, {});
    if (rule.step_id == urnet::SidecarBridgeStepFailed)
      return RefusalText(urnet::SidecarTeamErrorUnknown, {});
    const bool stands = shown && !rule.id.empty() && !rule.can_add && rule.step_id.empty();
    if (stands && entry.can_ask_access && !asks)
      return T_("bridge_request_unavailable", "Access requests for this endpoint are unavailable.");
    if (stands || rule.step_id == urnet::SidecarBridgeRuleMayNotEdit)
      return TeamReason(urnet::SidecarTeamNotRole);
    return {};
  }

  // Copy and Open, or for a blocked one that this person may open up, Copy and the rule
  // that does it.
  std::vector<FootButton> EntryFoot(const Snapshot& snapshot) {
    const Entry& entry = *snapshot.entry;
    std::vector<FootButton> foot;
    const bool adding = snapshot.rule && snapshot.rule->step_id == urnet::SidecarBridgeStepWorking;
    const bool adds = snapshot.rule && (snapshot.rule->can_add || adding);
    const bool opens = entry.can_open && !adds;
    if (entry.can_copy)
      foot.push_back(
          {adds || opens ? ButtonKind::Secondary : ButtonKind::Primary,
           {T_("copy", "Copy"), [this, entry] { UseEntry(entry, urnet::SidecarBridgeUseCopy); },
            false, !using_}});
    if (adds)
      foot.push_back(
          {ButtonKind::Primary,
           {T_("bridge_rule_add", "Add this rule"),
            [this, id = snapshot.rule->id] { Act([id](const Controller& c) { c.addRule(id); }); }},
           adding});
    if (opens)
      foot.push_back(
          {ButtonKind::Primary,
           {T_("widget_open", "Open"),
            [this, entry] { UseEntry(entry, urnet::SidecarBridgeUseOpen); }, false, !using_}});
    return foot;
  }

  void UseEntry(const Entry& entry, const char* act) {
    Act([key = entry.key, version = entry.version, act = std::string(act)](const Controller& c) {
      c.useEntry(key, version, act);
    });
  }

  // ---- which page is open ----

  void ShowPage(const Snapshot* snapshot) {
    const Live* live = snapshot && snapshot->live ? &*snapshot->live : nullptr;
    shownText_ = live && live->disclosure ? live->disclosure->version : 0;
    if (shownText_) disclosure_.Show(*live->disclosure);
    const bool asks = disclosing_ && shownText_ != 0;
    disclosure_.set_visible(asks);
    disclosureFailed_->set_visible(asks && live->failed);
    canAcknowledge_ = asks && live->can_acknowledge;
    acknowledging_ = asks && live->working;
    if (asks) {
      ShowDisclosure();
    } else if (snapshot && snapshot->entry) {
      ShowFoot(EntryFoot(*snapshot));
      SetFootRequest({});
      OpenInner("entry " + snapshot->entry->key, EntryName(*snapshot->entry),
                [this] { Act([](const Controller& c) { c.closeEntry(); }); });
    } else if (snapshot && snapshot->endpoints_open) {
      ShowFoot({});
      SetFootRequest({});
      OpenInner(
          "endpoints " + shownDevice_,
          snapshot->device ? DeviceName(*snapshot->device)
                           : std::string(T_("bridge_endpoints", "Endpoints")),
          [this] { Act([](const Controller& c) { c.closeEndpoints(); }); }, &endpoints_);
    } else {
      ShowFoot({});
      SetFootRequest({});
      CloseInner();
    }
  }

  void ShowDisclosure() {
    if (shownText_ == 0) return;
    disclosure_.set_visible(true);
    // the version goes with it, so it is of the words the person read
    ShowFoot({{ButtonKind::Primary,
               {T_("bot_run_understand", "I understand"),
                [this, version = shownText_] {
                  Act([version](const Controller& c) { c.acknowledgeDisclosure(version); });
                },
                false,
                canAcknowledge_,
                {},
                true},
               acknowledging_}});
    SetFootRequest(disclosure_.Words());
    OpenInner("disclosure", T_("bridge_share_list", "Share this device’s list"), [this] {
      disclosing_ = false;
      disclosure_.set_visible(false);
      disclosureFailed_->set_visible(false);
      ShowFoot({});
      SetFootRequest({});
      CloseInner();
    });
  }

  // ---- what came of an act ----

  // Copied or opened once the controller has checked that it is still the one shown.
  void ShowUse(const std::optional<Use>& use) {
    if (!use || use->state_id == urnet::SidecarBridgeStepWorking) {
      use_.Show(std::nullopt);
      return;
    }
    const int64_t id = use->id;
    const auto close = [this, id] { Act([id](const Controller& c) { c.closeUse(id); }); };
    if (use->state_id == urnet::SidecarBridgeStepDone) {
      use_.Show(std::nullopt);
      if (used_ == id) return;
      used_ = id;
      if (use->act_id == urnet::SidecarBridgeUseCopy) {
        CopyText(*this, use->text, true);
      } else {
        ext_launch::OpenUri(use->text);
      }
      close();
      return;
    }
    ActSheet::Face face;
    face.id = id;
    face.phase = use->state_id;
    face.title = T_("bridge_endpoints", "Endpoints");
    face.left = close;
    if (use_.Show(face))
      use_.column().append(
          *MakeParagraph(use->state_id == urnet::SidecarBridgeStepChanged
                             ? RefusalText(urnet::SidecarTeamErrorChanged, {})
                             : T_("something_went_wrong", "Something went wrong.")));
  }

  // Asks before a change that tells other devices more, and says one that did not take.
  // Hiding and labelling are made at once, and show in the list.
  void ShowChange(const Snapshot* snapshot) {
    const std::optional<Change> change = snapshot ? snapshot->change : std::nullopt;
    const bool works = change && change->state_id == urnet::SidecarBridgeStepWorking;
    if (!change || (works && (change->hide || change->act_id == urnet::SidecarBridgeActLabel))) {
      change_.Show(std::nullopt);
      return;
    }
    const int64_t id = change->id;
    const auto close = [this, id] { Act([id](const Controller& c) { c.closeChange(id); }); };
    if (change->state_id == urnet::SidecarBridgeStepDone) {
      change_.Show(std::nullopt);
      close();
      return;
    }
    const bool changed = change->state_id == urnet::SidecarBridgeStepChanged;
    const bool told = changed || change->state_id == urnet::SidecarBridgeStepFailed;
    const std::string verb = change->act_id == urnet::SidecarBridgeActConfirmDevice
                                 ? T_("bridge_confirm", "Confirm ports")
                                 : T_("burner_category_show", "Show");
    std::string what = T_("bridge_all_endpoints", "All endpoints on this device");
    if (snapshot->local) {
      for (const Port& port : ValuesOf(snapshot->local->ports)) {
        if (port.key == change->port_key) what = PortName(port);
      }
    }
    ActSheet::Face face;
    face.id = id;
    face.phase = told ? change->state_id : "confirm";
    face.title = JoinFacts({verb, what});
    if (!told) {
      face.act =
          Action{verb, [this, id] { Act([id](const Controller& c) { c.confirmChange(id); }); }};
      face.busy = works;
    }
    face.left = close;
    if (change_.Show(face))
      change_.column().append(
          *MakeParagraph(changed ? RefusalText(urnet::SidecarTeamErrorChanged, {})
                         : told  ? RefusalText(urnet::SidecarTeamErrorUnknown, {})
                                 : T_("bridge_visibility_scope",
                                      "This changes which endpoints other devices can see.")));
  }

  void Refresh() {
    Act([](const Controller& c) { c.refresh(); });
  }
  void TellStart() {
    Act([devices = devicesAtStart_, endpoints = endpointsAtStart_](const Controller& c) {
      c.setAtStart(devices, endpoints);
    });
  }

  const bot::BotLinkPtr link_;
  WindowedList<Device> devices_;
  Column head_;
  Column under_;
  std::unique_ptr<FileLinks> links_;
  KeyedGroup direct_;
  ControllerHolder<urnet::SidecarDirectLinksViewController, DirectLinks>* directHold_ = nullptr;
  Gtk::Box waits_{Gtk::Orientation::VERTICAL, 12};
  KeyedGroup live_;
  std::string shownLive_ = "?";
  Gtk::SearchEntry* search_ = nullptr;
  HeadRead devicesRead_;
  KeyedGroup everyone_;
  Gtk::Label* ownOnly_ = nullptr;
  Gtk::Label* incomplete_ = nullptr;

  WindowedList<Entry> endpoints_;
  Column endpointsHead_;
  Gtk::Box entrySearchSlot_{Gtk::Orientation::VERTICAL, 0};
  Gtk::SearchEntry* entrySearch_ = nullptr;
  Gtk::Box filterSlot_{Gtk::Orientation::VERTICAL, 0};
  Choice* filters_ = nullptr;
  std::string filtersMade_ = "?";
  HeadRead endpointsRead_;
  FactsCard device_;
  KeyedGroup shareDevice_;
  KeyedGroup publishDevice_;
  Gtk::Label* updated_ = nullptr;
  Gtk::Box confirm_{Gtk::Orientation::VERTICAL, 0};
  std::string shownUnconfirmed_ = "?";
  KeyedGroup local_;
  Gtk::Label* truncated_ = nullptr;
  Gtk::Label* none_ = nullptr;
  std::string shownDevice_;  // whose endpoints are open, "" for everyone's
  bool openHere_ = false;    // it is this computer
  std::string openName_;

  HeadRead entryRead_;
  FactsCard facts_;
  Gtk::Label* uncertain_ = nullptr;
  KeyedGroup signIn_;
  KeyedGroup port_;
  KeyedGroup publish_;
  KeyedGroup share_;
  Gtk::Label* ruleTitle_ = nullptr;
  HeadRead ruleRead_;
  KeyedGroup ruleNone_;
  TextCard ruleCode_{true};
  FactsCard ruleFacts_;
  Gtk::Label* ruleSaid_ = nullptr;
  std::unique_ptr<LiveSheet> labels_;

  BridgeAccessPart access_;
  DisclosureView disclosure_;
  Gtk::Label* disclosureFailed_ = nullptr;
  bool disclosing_ = false;
  int64_t shownText_ = 0;  // the disclosure's version, 0 for none
  bool canAcknowledge_ = false;
  bool acknowledging_ = false;

  ActSheet use_;
  ActSheet change_;
  ActSheet stop_;
  DeviceNetwork network_;
  std::vector<DeviceNetwork::Harness> harnesses_;  // the open device's
  std::optional<urnet::SidecarBridgeEnclave> enclave_;  // of the open device
  std::string internetOf_;                               // whose ways the sheet shows
  std::unique_ptr<LiveSheet> waysSheet_;
  KeyedGroup* ways_ = nullptr;
  std::string openSessions_;                       // whose sessions the sheet shows
  std::unique_ptr<LiveSheet> sessionsSheet_;
  KeyedGroup* sessions_ = nullptr;
  NewEnclave new_;
  Gtk::Box newFoot_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box newSlot_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box* newPlace_ = nullptr;
  bool newFooted_ = false;
  int64_t formOpened_ = 0;
  std::string madeShown_;
  std::unique_ptr<bot::TiersTask> tiers_;
  int64_t used_ = 0;
  bool using_ = false;
  bool devicesAtStart_ = true;
  bool endpointsAtStart_ = true;
};

#ifdef UR_DEVELOPER_SHELL
Device SampleDevice(const char* key, const char* name, const char* address, const char* whose,
                    int64_t ports, const char* status = urnet::SidecarBridgeStatusOk) {
  Device device;
  device.key = key;
  device.name = name;
  device.whose_id = whose;
  device.address = address;
  device.port_count = ports;
  device.status_id = status;
  device.updated_millis = g_get_real_time() / 1000 - 4 * 60 * 1000;
  return device;
}

Snapshot Sample(const char* live = urnet::SidecarBridgeLiveOn) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.network_name = "northwind";
  snapshot.block = "100.64.12.0/24";
  snapshot.endpoint_count = 14;
  snapshot.devices_size_id = snapshot.endpoints_size_id = urnet::SidecarSizeSmall;
  snapshot.live = Live{};
  snapshot.live->state_id = live;
  snapshot.live->disclosure = SampleDisclosure<urnet::SidecarDisclosureText>();
  snapshot.live->can_acknowledge = true;
  std::vector<Device> devices = {
      SampleDevice("1", "", "100.64.12.4", kThisDevice, 3),
      SampleDevice("2", "build-01", "100.64.12.9", "own", 9),
      SampleDevice("3", "a-colleague-with-a-long-machine-name", "100.64.12.31", "member", 2),
      SampleDevice("4", "nas", "100.64.12.12", "own", 0, urnet::SidecarBridgeStatusOffline),
      SampleDevice("enclave:e1", "build-box", "100.64.12.40", "own", 0)};
  devices[0].holds = urnet::SidecarBridgeHoldList{
      urnet::SidecarBridgeHold{urnet::SidecarBridgeHoldHarness, "Codex"},
      urnet::SidecarBridgeHold{urnet::SidecarBridgeHoldName, "demo.northwind.example"}};
  devices[0].holds_more_count = 2;
  devices[0].go_apps = urnet::StringList{"notes", "camera"};
  devices[4].holds =
      urnet::SidecarBridgeHoldList{urnet::SidecarBridgeHold{urnet::SidecarBridgeHoldEnclave, ""}};
  devices[4].enclave_state_id = urnet::SidecarBridgeEnclaveRunning;
  devices[4].tier_id = urnet::SidecarModelTierLight;
  SampleRows(snapshot.devices, snapshot.device_rows, std::move(devices));
  snapshot.new_enclave.emplace();
  auto& made = *snapshot.new_enclave;
  made.one_tap = true;
  made.machine = "4 vCPU, 8 GB";
  made.seller_name = "Example Cloud";
  made.tier_id = urnet::SidecarModelTierLight;
  made.hour_nano_usd = 120'000'000;
  return snapshot;
}

Entry SampleEntry(const char* key, const char* section, const char* kind, const char* address,
                  const char* description, const char* badge) {
  Entry entry;
  entry.key = key;
  entry.device_id = "1";
  entry.device_name = "sam-laptop";
  entry.section_id = section;
  entry.kind_id = kind;
  entry.proto_id = "tcp";
  entry.port = 3000;
  entry.address = address;
  entry.description = description;
  entry.badge_id = badge;
  entry.can_copy = true;
  return entry;
}

Snapshot SampleEndpoints(bool everyone) {
  Snapshot snapshot = Sample();
  snapshot.endpoints_open = true;
  std::vector<Entry> entries = {
      SampleEntry("1", urnet::SidecarBridgeSectionPublic, "tls", "https://demo.northwind.example",
                  "Preview", "reachable"),
      SampleEntry("2", urnet::SidecarBridgeSectionServices, "", "sam-laptop:3000", "Vite",
                  "reachable"),
      SampleEntry("3", urnet::SidecarBridgeSectionServices, "", "sam-laptop:5432", "PostgreSQL",
                  "blocked"),
      SampleEntry("4", urnet::SidecarBridgeSectionForwards, "forward", "sam-laptop:8080",
                  "Forward to the staging proxy", "listed")};
  entries[0].audience_id = urnet::SidecarBridgeAudienceMembers;
  entries[0].can_open = entries[0].can_sign_in = true;
  entries[0].name = "demo.northwind.example";
  entries[2].rule = "deny member -> tag:db:5432";
  if (everyone) {
    snapshot.filters.emplace();
    for (const char* id :
         {urnet::SidecarBridgeFilterBlocked, urnet::SidecarBridgeSectionPublic,
          urnet::SidecarBridgeSectionServices, urnet::SidecarBridgeSectionForwards}) {
      urnet::SidecarBridgeFilter filter;
      filter.id = id;
      filter.count = 3;
      snapshot.filters->push_back(filter);
    }
  } else {
    snapshot.device = snapshot.device_rows->at(0);
    snapshot.local = Local{};
    snapshot.local->device_id = "1";
    snapshot.local->unconfirmed = true;
    Port open;
    open.key = "tcp 3000";
    open.proto_id = "tcp";
    open.port = 3000;
    open.label = "Vite";
    Port hidden = open;
    hidden.key = "tcp 9229";
    hidden.port = 9229;
    hidden.hidden = true;
    hidden.label = {};
    hidden.description = "Node inspector";
    snapshot.local->ports = {open, hidden};
  }
  SampleRows(snapshot.endpoints, snapshot.endpoint_rows, std::move(entries));
  return snapshot;
}

Snapshot SampleOpen(size_t index) {
  Snapshot snapshot = SampleEndpoints(false);
  snapshot.entry = snapshot.endpoint_rows->at(index);
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<BridgeScreen>(sample)});
  };
  add("bridge", Sample(urnet::SidecarBridgeLiveReview));
  add("bridge-admin", Sample(urnet::SidecarBridgeLiveNetwork));
  add("bridge-list", Sample());
  const auto links = [&areas](const std::string& name, const FileLinks::Snapshot& sample,
                              BridgeScreen::LinkSheet sheet) {
    areas.AddPreview(name, {Section::Account, {}, [=](const ScreenContext& context) -> Screen* {
                              auto* screen = Gtk::make_managed<BridgeScreen>(context);
                              screen->ShowLinksSample(Sample(), sample, sheet);
                              return screen;
                            }});
  };
  FileLinks::Snapshot files;
  files.read = SampleRead<urnet::SidecarReadState>("content");
  files.while_id = urnet::SidecarFileLinkWhileComputerOn;
  files.links.emplace();
  const auto file = [&files](const char* id, const char* name, int64_t left, bool serving) {
    urnet::SidecarFileLink link;
    link.id = id;
    link.name = name;
    link.use_left_count = left;
    link.ends_at_millis = 1'798'300'000'000;
    link.serving = serving;
    link.unread = link.name.empty();
    files.links->push_back(link);
  };
  file("1", "Quarterly report.pdf", 1, true);
  file("2", "a-recording-of-the-whole-meeting-with-a-very-long-name.webm", -1, false);
  file("3", "", 0, false);
  files.count = 3;
  links("bridge-files", files, BridgeScreen::LinkSheet::None);
  links("bridge-file-link", files, BridgeScreen::LinkSheet::Make);
  files.make_step_id = urnet::SidecarFileLinkStepDone;
  files.made_use_count = urnet::SidecarFileLinkUsesTen;
  files.made_ends_at_millis = 1'798'300'000'000;
  links("bridge-file-link-made", files, BridgeScreen::LinkSheet::Make);
  files.make_step_id = urnet::SidecarFileLinkStepFailed;
  files.make_error_id = urnet::SidecarFileLinkErrorNoFile;
  links("bridge-file-link-failed", files, BridgeScreen::LinkSheet::Make);
  links("bridge-file-open", files, BridgeScreen::LinkSheet::Open);
  files.open_step_id = urnet::SidecarFileLinkStepRuns;
  files.open_byte_count = 12'000'000;
  files.open_total_byte_count = 48'000'000;
  links("bridge-file-open-getting", files, BridgeScreen::LinkSheet::Open);
  files.open_step_id = urnet::SidecarFileLinkStepFailed;
  files.open_error_id = urnet::SidecarFileLinkErrorNotServed;
  links("bridge-file-open-failed", files, BridgeScreen::LinkSheet::Open);
  files.open_step_id = urnet::SidecarFileLinkStepDone;
  links("bridge-file-open-saved", files, BridgeScreen::LinkSheet::Open);
  Snapshot waits = Sample();
  waits.new_enclave->state_id = urnet::SidecarBridgeMakeWaiting;
  add("bridge-enclave-waits", waits);
  add("bridge-device", SampleEndpoints(false));
  Snapshot enclave = SampleEndpoints(false);
  enclave.device = enclave.device_rows->at(4);
  enclave.local.reset();
  enclave.enclave.emplace();
  enclave.enclave->id = "e1";
  enclave.enclave->state_id = urnet::SidecarBridgeEnclaveRunning;
  enclave.enclave->machine = "4 vCPU, 8 GB";
  enclave.enclave->seller_name = "Example Cloud";
  enclave.enclave->tier_id = urnet::SidecarModelTierLight;
  enclave.enclave->hour_nano_usd = 120'000'000;
  enclave.enclave->can_stop = true;
  enclave.enclave->can_delete = enclave.enclave->delete_loses_work = true;
  enclave.harnesses.emplace();
  DeviceNetwork::Harness harness;
  harness.key = "h1";
  harness.name = "Codex";
  harness.text = "limiter";
  harness.status_id = urnet::SidecarHarnessWorking;
  harness.tier_id = urnet::SidecarModelTierNotPrivate;
  harness.open_id = urnet::SidecarBridgeOpenAttached;
  enclave.harnesses->push_back(harness);
  // the same harness with two sessions: the row opens them
  harness.key = "h3";
  harness.name = "Claude Code";
  harness.text.clear();
  harness.agent_count = 2;
  harness.open_id = urnet::SidecarBridgeOpenSessions;
  for (const char* text : {"site-pages", "api-tests"}) {
    auto session = enclave.harnesses->front();
    session.key = text;
    session.name = harness.name;
    session.text = text;
    if (!harness.sessions) harness.sessions.emplace();
    harness.sessions->push_back(session);
  }
  enclave.harnesses->push_back(harness);
  enclave.enclave->provider_keys.emplace().can_change = true;
  auto& internet = enclave.enclave->internet.emplace();
  internet.state_id = urnet::SidecarBridgeInternetReady;
  internet.mode_id = internet.chosen_id = urnet::SidecarBridgeInternetAuto;
  internet.can_change = true;
  internet.choices.emplace();
  const auto way = [&internet](const char* mode, const char* name, const char* whyNot) {
    urnet::SidecarBridgeInternetChoice choice;
    choice.key = std::string(mode) + ":" + name;
    choice.mode_id = mode;
    choice.name = name;
    choice.is_chosen = internet.mode_id == mode;
    choice.why_not_id = whyNot;
    choice.is_available = choice.why_not_id.empty();
    internet.choices->push_back(choice);
  };
  way(urnet::SidecarBridgeInternetNone, "", "");
  way(urnet::SidecarBridgeInternetAuto, "", "");
  way(urnet::SidecarBridgeInternetExit, "studio-desktop", urnet::SidecarBridgeInternetPolicy);
  way(urnet::SidecarBridgeInternetDirect, "", urnet::SidecarBridgeInternetAfterInput);
  harness = {};
  harness.key = "h2";
  harness.status_id = urnet::SidecarHarnessReady;
  harness.agent_count = 2;
  harness.open_id = urnet::SidecarBridgeOpenAgents;
  enclave.harnesses->push_back(harness);
  add("bridge-enclave", enclave);
  areas.AddPreview("bridge-enclave-internet",
                   {Section::Account, {}, [enclave](const ScreenContext& context) -> Screen* {
                      auto* screen = Gtk::make_managed<BridgeScreen>(context);
                      screen->ShowInternetSample(enclave);
                      return screen;
                    }});
  Snapshot lent = enclave;
  lent.enclave->provider_keys->step_id = urnet::SidecarBridgeStepConfirm;
  lent.enclave->provider_keys->warning_id = urnet::SidecarBridgeProviderKeysCathedral;
  add("bridge-enclave-keys-ask", lent);
  Snapshot online = enclave;
  online.enclave->internet->step_id = urnet::SidecarBridgeStepConfirm;
  online.enclave->internet->asked_id = urnet::SidecarBridgeInternetDirect;
  online.enclave->internet->warning_id = urnet::SidecarBridgeInternetProviderSees;
  add("bridge-enclave-internet-ask", online);
  online.enclave->internet->step_id.clear();
  online.enclave->internet->chosen_id = urnet::SidecarBridgeInternetDirect;
  online.enclave->internet->reason_id = urnet::SidecarBridgeInternetChanging;
  add("bridge-enclave-internet-changing", online);
  online.enclave->internet->state_id = urnet::SidecarBridgeInternetUnasked;
  online.enclave->internet->mode_id.clear();
  online.enclave->internet->reason_id.clear();
  add("bridge-enclave-internet-unasked", online);
  enclave.enclave->stop_step_id = urnet::SidecarBridgeStepConfirm;
  add("bridge-enclave-stop", enclave);
  enclave.enclave->stop_step_id.clear();
  enclave.enclave->delete_step_id = urnet::SidecarBridgeStepConfirm;
  add("bridge-enclave-delete", enclave);
  enclave.enclave->can_stop = enclave.enclave->can_delete = false;
  enclave.enclave->delete_step_id = urnet::SidecarBridgeStepWorking;
  add("bridge-enclave-deleting", enclave);
  // one that never ran: a name and settings are all there is of it
  enclave.harnesses.reset();
  enclave.enclave->state_id = urnet::SidecarBridgeEnclaveFailed;
  enclave.enclave->can_delete = true;
  enclave.enclave->delete_loses_work = false;
  enclave.enclave->delete_step_id.clear();
  add("bridge-enclave-failed", enclave);
  enclave.enclave->delete_step_id = urnet::SidecarBridgeStepConfirm;
  add("bridge-enclave-failed-delete", enclave);
  enclave.enclave->delete_step_id = urnet::SidecarBridgeStepFailed;
  add("bridge-enclave-delete-failed", enclave);
  enclave.enclave->state_id = urnet::SidecarBridgeEnclaveStopped;
  enclave.enclave->delete_step_id.clear();
  enclave.enclave->stop_cause = urnet::SidecarBridgeStopHold;
  add("bridge-enclave-held", enclave);
  add("bridge-everyone", SampleEndpoints(true));
  add("bridge-entry", SampleOpen(1));
  add("bridge-entry-public", SampleOpen(0));
  Snapshot blocked = SampleOpen(2);
  blocked.rule = Rule{};
  blocked.rule->read = SampleRead<urnet::SidecarReadState>("content");
  blocked.rule->id = "1";
  blocked.rule->rule = "allow group:dev -> tag:db:5432";
  blocked.rule->own_count = 2;
  blocked.rule->member_count = 11;
  blocked.rule->can_add = true;
  add("bridge-blocked", blocked);
  Snapshot shows = SampleEndpoints(false);
  shows.change = Change{};
  shows.change->id = 1;
  shows.change->act_id = urnet::SidecarBridgeActHidePort;
  shows.change->port_key = "tcp 9229";
  shows.change->state_id = urnet::SidecarBridgeStepConfirm;
  add("bridge-show", shows);
}
#endif

}  // namespace

std::string BridgeAudience(const std::string& id) {
  if (id == urnet::SidecarBridgeAudienceMembers)
    return T_("bridge_visitor_members", "Network members");
  if (id == urnet::SidecarBridgeAudienceDevices)
    return T_("bridge_visitor_device", "Members with a verified device");
  if (id == urnet::SidecarBridgeAudienceAccounts)
    return T_("bridge_visitor_accounts", "Anyone with a URnetwork account");
  if (id == urnet::SidecarBridgeAudienceInvited)
    return T_("bridge_visitor_invited", "Invited accounts");
  if (id == urnet::SidecarBridgeAudienceLink)
    return T_("bridge_visitor_link", "Anyone with the signed link");
  if (id == urnet::SidecarBridgeAudiencePublic) return T_("bridge_visitor_public", "Public");
  return {};
}

void AddBridge(Areas& areas) {
  areas.AddScreen(kBridge, [link = areas.bot](const ScreenContext& context) -> Screen* {
    return Gtk::make_managed<BridgeScreen>(context, link);
  });
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
