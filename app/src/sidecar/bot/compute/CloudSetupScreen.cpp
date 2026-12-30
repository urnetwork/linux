// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/CloudSetupScreen.hpp"

#include <algorithm>
#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/SignInPage.hpp"
#include "sidecar/storage/Storage.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarCloudSetupViewController;

constexpr int64_t kSearchedFrom = 12;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

Glib::ustring StepTitle(const std::string& step) {
  if (step == urnet::SidecarCloudSetupAccount)
    return T_("cloud_step_account", "Sign in to Google Cloud");
  if (step == urnet::SidecarCloudSetupKind) return T_("cloud_step_kind", "What to make");
  if (step == urnet::SidecarCloudSetupPlace) return T_("cloud_step_place", "Where and how big");
  if (step == urnet::SidecarCloudSetupMaking) return T_("cloud_state_creating", "Creating");
  if (step == urnet::SidecarCloudSetupDone) return T_("done", "Done");
  return T_("cloud_setup_title", "Choose a cloud");
}

std::string MakeWords(const std::string& make) {
  if (make == urnet::SidecarCloudMakeInvite) return T_("cloud_make_invite", "One-time invite");
  if (make == urnet::SidecarCloudMakeCreate)
    return T_("cloud_make_create", "Machine, disk and network");
  if (make == urnet::SidecarCloudMakeBoot) return T_("cloud_make_boot", "Start URnetwork’s image");
  if (make == urnet::SidecarCloudMakeEnroll) return T_("cloud_make_enroll", "Join your network");
  if (make == urnet::SidecarCloudMakeEvidence)
    return T_("cloud_make_evidence", "Check what it runs");
  if (make == urnet::SidecarCloudMakeAdmit) return T_("cloud_make_admit", "Your approval");
  return T_("cloud_make_designate", "Put it to use");
}

std::string NoticeWords(const urnet::SidecarCloudSetupSnapshot& snapshot,
                        const std::string& cloud) {
  if (snapshot.notice_id.empty()) return {};
  if (snapshot.notice_id == urnet::SidecarCloudSetupNoticeDeleted)
    return T_("cloud_notice_deleted", "Deleted.");
  if (snapshot.notice_id == urnet::SidecarCloudSetupNoticeCheck)
    return T_("storage_act_check",
              "No answer came for "
              "that change. Check "
              "what’s shown here.");
  return CloudErrorWords(snapshot.notice_error_id,
                         snapshot.left_cloud_id.empty() ? cloud : snapshot.left_cloud_id);
}

const urnet::SidecarCloudChoice& ChoiceOf(const urnet::SidecarCloudSetupSnapshot& snapshot) {
  static const urnet::SidecarCloudChoice none;
  return snapshot.choice ? *snapshot.choice : none;
}

const urnet::SidecarCloudOffer* OfferOf(const urnet::SidecarCloudSetupSnapshot& snapshot) {
  const std::string& chosen = ChoiceOf(snapshot).cloud_id;
  for (const auto& offer : ValuesOf(snapshot.offers)) {
    if (offer.cloud_id == chosen) return &offer;
  }
  return nullptr;
}

// What stays said at a step: what the cloud is asked for and may see, what is kept, and who
// bills.
std::vector<std::string> NotesOf(const urnet::SidecarCloudSetupSnapshot& snapshot) {
  const auto& choice = ChoiceOf(snapshot);
  const std::string& step = snapshot.step_id;
  if (step == urnet::SidecarCloudSetupAccount)
    return {CloudSignInWords(choice.cloud_id), CloudBillWords(choice.cloud_id)};
  if (step == urnet::SidecarCloudSetupPlace) {
    return {CloudLabelWords(choice.kind_id, choice.cloud_id,
                            snapshot.price ? snapshot.price->confidential_id : std::string()),
            CloudBillWords(choice.cloud_id),
            choice.cloud_id == urnet::SidecarCloudAmazon ? CloudSignInWords(choice.cloud_id)
                                                         : std::string()};
  }
  if (step == urnet::SidecarCloudSetupMaking && !snapshot.act_id.empty())
    return {T_("cloud_making_goes_on", "You can leave this page. Setup goes on.")};
  if (step == urnet::SidecarCloudSetupDone) {
    return {T_("cloud_key_keeps",
               "A key that can start, stop, resize and delete what this app makes, read the "
               "machine’s startup messages, and add or remove your devices’ access to it, and "
               "nothing else, not even make a new machine. It stays in this device’s keychain."),
            CloudBillWords(snapshot.machine ? snapshot.machine->cloud_id : std::string())};
  }
  return {};
}

// The month's price, or why there is none yet.
std::string PriceWords(const urnet::SidecarCloudSetupSnapshot& snapshot) {
  const auto& choice = ChoiceOf(snapshot);
  const std::string cloud = InSentence(CloudName(choice.cloud_id));
  if (snapshot.price) {
    const std::string month = CloudMoney(snapshot.price->monthly_micros);
    const std::string day = CloudDay(snapshot.price->prices_date);
    const std::string of =
        day.empty() ? std::string()
                    : "\n" + Format(T_("cloud_price_date", "{0}’s prices of {1}"), cloud,
                                    InSentence(day));
    return (snapshot.account_name.empty()
               ? Format(T_("cloud_price_about",
                           "About {0} a month at {1}’s list prices, billed by {1}. Traffic "
                           "comes on top."),
                        month, cloud)
               : Format(T_("cloud_price_billed_to",
                           "About {0} a month at {1}’s list prices, billed by {1} to {2}. "
                           "Traffic comes on top."),
                        month, cloud, InSentence(Shown(snapshot.account_name)))) +
           of;
  }
  if (snapshot.price_read) {
    if (!snapshot.price_read->error_id.empty())
      return CloudErrorWords(snapshot.price_read->error_id, choice.cloud_id);
    if (snapshot.price_read->can_retry)
      return T_("cloud_price_unread", "The price couldn’t be read.");
  }
  if (choice.region_id.empty())
    return T_("cloud_price_needs_region", "Choose a region to see the price.");
  return T_("cloud_price_reading", "Reading the price…");
}

}  // namespace

CloudSetupScreen::CloudSetupScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("cloud_setup_title", "Choose a cloud"), std::move(link)) {
  const auto refresh = [this] { Act([](const Controller& c) { c.refresh(); }); };
  column().AddCard(notice_);
  column().AddBlock(left_);
  column().AddCard(testVersion_);
  column().AddBlock(read_);
  read_.OnRetry(refresh);
  cloudList_.SetUnder(0);
  column().AddBlock(cloudList_);

  column().AddCard(account_);
  asks_ = column().AddNote(T_("cloud_google_asks",
                              "Google will ask to let this app manage your Google Cloud. It "
                              "uses that only on this device, only until setup ends, and keeps "
                              "none of it. Afterwards the app holds only a narrow key to start, "
                              "stop, resize or delete what it set up."));
  keeps_ = column().AddNote(T_("cloud_key_keeps",
                               "A key that can start, stop, resize and delete what this app "
                               "makes, read the machine’s startup messages, and add or remove "
                               "your devices’ access to it, and nothing else, not even make a "
                               "new machine. It stays in this device’s keychain."));
  column().AddCard(browser_);
  search_ =
      MakeSearch(T_("cloud_project_search", "Search projects"), [this](const std::string& text) {
        if (text == searched_) return;
        searched_ = text;
        Act([text](const Controller& c) { c.searchProjects(text); });
      });
  column().AddBlock(*search_);
  noProjects_ = column().AddNote({});
  column().AddCard(projects_);
  moreProjects_ =
      column().AddNote(T_("cloud_projects_more", "There are more projects. Search to find yours."));

  column().AddCard(kinds_);
  column().AddCard(store_);
  column().AddCard(place_);
  column().AddCard(prices_);

  column().AddCard(waits_);
  column().AddCard(console_);
  column().AddBlock(linkPart_);
  column().AddCard(approval_);
  column().AddCard(failed_);
  column().AddCard(makes_);
  column().AddCard(machine_);
  column().AddCard(manage_);
  for (Gtk::Label*& note : notes_) note = column().AddNote({});

  price_ = MakeWords({}, "ur-sc-body", false);
  priced_.append(*price_);
  priced_.append(buttons_);

  // for what, and a machine that is being made
  const std::string& asked = route().argument;
  const size_t slash = asked.find('/');
  purpose_ = asked.substr(0, slash);
  std::string key = slash == std::string::npos ? std::string() : asked.substr(slash + 1);
  if (key.empty()) key = link_->CloudMade(context.host.signIn(), purpose_);
  Open([purpose = purpose_, key](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openCloudSetupViewController(api, purpose, key);
  });
}

void CloudSetupScreen::Draw(const Snapshot* snapshot) {
  shown_ = snapshot ? *snapshot : Snapshot{};
  const Snapshot& state = shown_;
  const std::string step =
      state.step_id.empty() ? std::string(urnet::SidecarCloudSetupCloud) : state.step_id;
  if (step != step_) {
    const bool first = step_.empty();
    step_ = step;
    SetTitle(StepTitle(step));
    // the list of what is there already
    SetMenu(step == urnet::SidecarCloudSetupCloud
                ? std::vector<Action>{{T_("cloud_machines_title", "Cloud machines"),
                                       [this] { this->context().open(CloudMachinesRoute()); }}}
                : std::vector<Action>{});
    if (!first) {
      ShowTop();
      Announce(*this, StepTitle(step));
    }
  }
  if (snapshot && snapshot->can_go_back) {
    SetStepBack([this] { Act([](const Controller& c) { c.back(); }); });
  } else {
    SetStepBack({});
  }
  KeepTiers(tiers_, snapshot && snapshot->needs_tiers, *this, context().host,
            [this] { Act([](const Controller& c) { c.cancelCreate(); }); });
  // the machine goes on without the page, and another page finds it by its key
  const bool making = step == urnet::SidecarCloudSetupMaking;
  if (snapshot) {
    link_->cloudMade = {context().host.signIn(), purpose_,
                        making && state.machine ? state.machine->key : std::string()};
  }

  notice_.Show(NoticeWords(state, ChoiceOf(state).cloud_id),
               Action{T_("dismiss", "Dismiss"),
                      [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
  // a machine that is made is shown whatever became of the list of clouds
  const bool made = making || step == urnet::SidecarCloudSetupDone;
  const ReadView view = ReadViewFor(
      snapshot, ReadWords{T_("cloud_setup_not_here",
                             "Setting up your own cloud isn’t available on this device right "
                             "now."),
                          T_("cloud_setup_unavailable",
                             "The clouds couldn’t "
                             "be read."),
                          T_("cloud_setup_not_here",
                             "Setting up your own cloud isn’t available on this device right "
                             "now."),
                          T_("cloud_setup_not_here",
                             "Setting up your own cloud isn’t available on this "
                             "device right now.")});
  left_.ShowLeft(state.left_cloud_id, state.left);
  const bool test = !made && state.missing_id == urnet::SidecarCloudMissingTestVersion;
  testVersion_.Show(test ? CloudTestVersion() : std::string());
  read_.set_visible(!made && !test);
  if (!made && !test) read_.Show(view);
  const bool content = !made && !test && view.body == ReadBody::Content;
  DrawClouds(state, content && step == urnet::SidecarCloudSetupCloud);
  DrawProjects(state, content && step == urnet::SidecarCloudSetupAccount);
  DrawKinds(state, content && step == urnet::SidecarCloudSetupKind);
  DrawPlace(state, content && step == urnet::SidecarCloudSetupPlace);
  DrawMaking(state, made);

  std::vector<std::string> notes = snapshot ? NotesOf(state) : std::vector<std::string>{};
  notes.resize(std::size(notes_));
  for (size_t i = 0; i < std::size(notes_); ++i) {
    SetWords(*notes_[i], notes[i]);
    notes_[i]->set_visible(!notes[i].empty());
  }
  DrawFoot(snapshot);
}

// Under each cloud, what it is to use it: who bills, where the sign-in stays, and where AWS
// runs enclaves.
void CloudSetupScreen::DrawClouds(const Snapshot& snapshot, bool shows) {
  const auto& offers = ValuesOf(snapshot.offers);
  cloudList_.set_visible(shows);
  const size_t count = shows ? offers.size() : 0;
  while (clouds_.size() < count) {
    Cloud cloud{Gtk::make_managed<KeyedGroup>(), nullptr};
    cloudList_.AddCard(*cloud.row);
    cloud.about = cloudList_.AddNote({});
    clouds_.push_back(cloud);
  }
  for (size_t i = 0; i < clouds_.size(); ++i) {
    if (i >= count) {
      clouds_[i].row->Show({}, [](Row&, size_t) {});
      clouds_[i].about->set_visible(false);
      continue;
    }
    const auto& offer = offers[i];
    std::string kinds;
    bool enclaves = false;
    for (const auto& kind : ValuesOf(offer.kinds)) {
      kinds = kinds.empty() ? CloudKindWords(kind.id) : JoinFacts({kinds, CloudKindWords(kind.id)});
      enclaves = enclaves || kind.id != urnet::SidecarCloudKindIndexer;
    }
    clouds_[i].row->Show({offer.cloud_id}, [&](Row& row, size_t) {
      row.SetTitle(CloudName(offer.cloud_id));
      row.SetNote(kinds);
      row.SetNoteLines(-1);
      row.SetGo();
      row.OnPress([this, cloud = offer.cloud_id] {
        Act([cloud](const Controller& c) { c.chooseCloud(cloud); });
      });
    });
    std::string about = enclaves && offer.cloud_id == urnet::SidecarCloudAmazon
                            ? std::string(T_("cloud_aws_enclave_regions",
                                             "Its enclaves run in US East (Ohio) and Europe "
                                             "(Ireland) only.")) +
                                  " "
                            : std::string();
    about += CloudBillWords(offer.cloud_id) + " " + CloudSignInWords(offer.cloud_id);
    SetWords(*clouds_[i].about, about);
    clouds_[i].about->set_visible(true);
  }
}

// CL2: what Google will ask for, then the projects of the account.
void CloudSetupScreen::DrawProjects(const Snapshot& snapshot, bool shows) {
  const bool projects = shows && snapshot.projects_in;
  const bool signedIn = !snapshot.account_name.empty();
  const auto signIn = [this] { Act([](const Controller& c) { c.signIn(); }); };
  account_.Show(shows && !projects && signedIn ? std::vector<std::string>{"account"}
                                               : std::vector<std::string>{},
                [&](Row& row, size_t) {
                  row.ShowWhole();
                  row.SetTitle(Shown(snapshot.account_name));
                  row.SetNote(T_("cloud_project", "Project"));
                  row.SetAction({T_("change", "Change"), signIn});
                });
  asks_->set_visible(shows && !projects && !signedIn);
  keeps_->set_visible(shows && !projects && !signedIn);
  if (shows && snapshot.sign_in_page_id != urnet::SidecarSignInPageNone) {
    browser_.Show(SignInPageText(), OpenSignInPageAgain([this] {
                    Act([](const Controller& c) { c.openSignInPageAgain(); });
                  }));
  } else {
    browser_.Show(shows && !projects && !snapshot.can_sign_in
                      ? T_("cloud_error_no_browser",
                           "Signing in needs a browser, and this device has none.")
                      : Glib::ustring());
  }

  const auto& list = ValuesOf(snapshot.projects);
  const bool idle = snapshot.act_id.empty();
  const bool searches =
      projects && (snapshot.project_count > kSearchedFrom || !snapshot.project_search.empty());
  if (!searches && !searched_.empty()) {
    searched_.clear();
    search_->set_text({});
  }
  search_->set_visible(searches);
  const std::string nothing =
      !projects || !list.empty() ? std::string()
      : snapshot.project_search.empty()
          ? std::string(T_("cloud_projects_none",
                           "This account has no Google Cloud projects. "
                           "Create one in Google Cloud, then sign in "
                           "again."))
          : std::string(T_("cloud_projects_no_match", "No projects match."));
  SetWords(*noProjects_, nothing);
  noProjects_->set_visible(!nothing.empty());
  std::vector<std::string> keys;
  if (projects) {
    for (const auto& project : list) keys.push_back(project.id);
  }
  projects_.Show(keys, [&](Row& row, size_t index) {
    const auto& project = list[index];
    row.ShowWhole();
    row.SetTitle(Shown(project.name.empty() ? project.id : project.name));
    row.SetNote(project.billing_off
                    ? std::string(T_("cloud_project_no_billing", "No billing account"))
                : project.name.empty() || project.name == project.id ? std::string()
                                                                     : Shown(project.id));
    if (idle) {
      row.SetGo();
    } else {
      row.SetValue({});
    }
    const bool can = idle && !project.billing_off;
    row.OnPress(
        [this, id = project.id] { Act([id](const Controller& c) { c.chooseProject(id); }); });
    row.set_sensitive(can);
  });
  moreProjects_->set_visible(projects && !list.empty() &&
                             static_cast<int64_t>(list.size()) < snapshot.project_count);
}

// CL4: the kinds, each with what its cloud can see of it, and whether it holds the
// network's storage.
void CloudSetupScreen::DrawKinds(const Snapshot& snapshot, bool shows) {
  const auto& choice = ChoiceOf(snapshot);
  const auto* offer = OfferOf(snapshot);
  std::vector<std::string> kinds;
  if (shows && offer) {
    for (const auto& kind : ValuesOf(offer->kinds)) kinds.push_back(kind.id);
  }
  kinds_.Show(kinds, [&](Row& row, size_t index) {
    const std::string& kind = kinds[index];
    row.ShowWhole();
    row.SetTitle(CloudKindWords(kind));
    row.SetNote(CloudSeesWords(kind, choice.cloud_id));
    row.SetNoteLines(-1);
    row.SetChoice(kind == choice.kind_id);
    row.OnPress([this, kind] { Act([kind](const Controller& c) { c.chooseKind(kind); }); });
  });
  const bool holds = shows && offer && snapshot.can_hold_store && !choice.kind_id.empty() &&
                     choice.kind_id != urnet::SidecarCloudKindAgentsEnclave;
  store_.Show(holds ? std::vector<std::string>{"store"} : std::vector<std::string>{},
              [&](Row& row, size_t) {
                row.ShowWhole();
                row.SetTitle(T_("cloud_store_switch", "Hold your network’s storage"));
                row.SetNote(T_("cloud_store_line", "The storage moves there from this device."));
                row.SetNoteLines(-1);
                row.SetSwitch(choice.store_on, [this](bool on) {
                  Act([on](const Controller& c) { c.setStoreOn(on); });
                });
              });
}

// CL5: where and how big, a row each.
void CloudSetupScreen::DrawPlace(const Snapshot& snapshot, bool shows) {
  const auto& choice = ChoiceOf(snapshot);
  const bool idle = snapshot.act_id.empty();
  if (!shows || !idle) picking_.clear();
  std::string region;
  for (const auto& each : ValuesOf(snapshot.regions)) {
    if (each.id == choice.region_id) region = CloudRegionWords(each);
  }
  static const std::vector<std::string> kRows = {"region", "size", "disk"};
  place_.Show(shows ? kRows : std::vector<std::string>{}, [&](Row& row, size_t index) {
    if (index == 0) {
      row.SetTitle(T_("cloud_region", "Region"));
      row.SetNote(region);
      row.SetGo(choice.region_id.empty() ? T_("cloud_choose", "Choose")
                                         : Glib::ustring(Shown(choice.region_id)));
    } else if (index == 1) {
      row.SetTitle(T_("storage_move_size", "Size"));
      row.SetGo(CloudSizeWords(choice.size_id));
    } else {
      row.SetTitle(T_("cloud_disk", "Disk"));
      row.SetGo(CloudDiskWords(choice.disk_gib));
    }
    row.OnPress([this, pick = kRows[index]] {
      picking_ = pick;
      DrawPick();
    });
    row.set_sensitive(idle);
  });
  FactsCard::Facts prices;
  if (shows && snapshot.price) {
    const auto add = [&prices](const char* name, int64_t micros) {
      if (0 < micros)
        prices.emplace_back(name, Format(T_("cloud_cost_month", "About {} a month"),
                                         CloudMoney(micros)));
    };
    add(T_("cloud_part_vm", "The machine"), snapshot.price->machine_micros);
    add(T_("cloud_disk", "Disk"), snapshot.price->disk_micros);
    add(T_("cloud_price_boot_disk", "The machine's own disks"), snapshot.price->boot_disk_micros);
    add(T_("cloud_price_address", "Public address"), snapshot.price->address_micros);
  }
  prices_.Show(prices);
  DrawPick();
}

void CloudSetupScreen::DrawPick() {
  const Snapshot& snapshot = shown_;
  const auto& choice = ChoiceOf(snapshot);
  const auto left = [this] { picking_.clear(); };
  if (picking_.empty()) compare_ = nullptr;
  Keep(
      pick_, !picking_.empty(),
      [&] {
        const std::string what = picking_;
        auto sheet = std::make_unique<CloudPick>(
            *this,
            what == "region" ? T_("cloud_region", "Region")
            : what == "size" ? T_("storage_move_size", "Size")
                             : T_("cloud_disk", "Disk"),
            [this, what](const std::string& id) {
              Act([what, id](const Controller& c) {
                if (what == "region") {
                  c.chooseRegion(id);
                } else if (what == "size") {
                  c.chooseSize(id);
                } else {
                  c.setDiskGib(std::stoll(id));
                }
              });
            },
            left);
        if (what == "region") {
          // it asks each region for its time, which the cloud sees: it says so and waits
          auto* foot = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
          compareNote_ = MakeNote({});
          compare_ = MakeButton(ButtonKind::Secondary,
                                {T_("cloud_region_compare", "Compare regions"),
                                 [this] { Act([](const Controller& c) { c.compareRegions(); }); }});
          foot->append(*compareNote_);
          foot->append(*compare_);
          sheet->column().append(*foot);
        }
        return sheet;
      },
      [&](CloudPick& sheet) {
        const auto* offer = OfferOf(snapshot);
        if (picking_ == "size") {
          sheet.Show(CloudSizes(offer ? ValuesOf(offer->size_ids) : std::vector<std::string>{}),
                     choice.size_id);
        } else if (picking_ == "disk") {
          sheet.Show(CloudDisks(choice.disk_gib, urnet::SidecarCloudDiskMinGib),
                     std::to_string(choice.disk_gib));
        } else {
          std::vector<CloudPick::Item> regions;
          bool compared = false;
          for (const auto& region : ValuesOf(snapshot.regions)) {
            regions.push_back({region.id, Shown(region.id), CloudRegionWords(region)});
            compared = compared || region.hour_nano_usd != 0;
          }
          sheet.Show(regions, choice.region_id);
          const auto& read = snapshot.regions_read;
          const bool failed = read && (!read->error_id.empty() || read->can_retry);
          SetWords(*compareNote_, failed ? T_("cloud_region_unavailable",
                                              "Regional prices and times are unavailable on "
                                              "this device.")
                                         : T_("cloud_region_connection",
                                              "AWS will see this device connect to each region "
                                              "to measure the round trip."));
          compare_->get_parent()->set_visible(snapshot.can_compare && !compared);
          SetButtonBusy(*compare_, snapshot.comparing);
        }
      });
}

// CL3, CL6, CL7 and CL9: the making, what it waits for, and what was made.
void CloudSetupScreen::DrawMaking(const Snapshot& snapshot, bool shows) {
  const urnet::SidecarCloudMachine* machine =
      shows && snapshot.machine ? &*snapshot.machine : nullptr;
  // Google's page is open first, and then the making or its Delete goes on by itself
  if (shows && snapshot.sign_in_page_id != urnet::SidecarSignInPageNone) {
    browser_.Show(SignInPageText(), OpenSignInPageAgain([this] {
                    Act([](const Controller& c) { c.openSignInPageAgain(); });
                  }));
  }
  waits_.Show(shows && !machine ? T_("cloud_state_creating", "Creating") : Glib::ustring());
  console_.set_visible(machine && snapshot.waits_for_console);
  if (console_.get_visible())
    console_.Show(T_("cloud_waits_console", "Waiting for your stack"),
                  T_("cloud_waits_console_line",
                     "Approve it in the "
                     "AWS console. When it "
                     "finishes, open "
                     "Return to the app in "
                     "its outputs."),
                  {},
                  {{T_("cloud_console_open_again", "Open the AWS console again"),
                    [this] { Act([](const Controller& c) { c.openConsoleAgain(); }); }}});
  linkPart_.Show(shows && snapshot.can_paste_link, snapshot.link_error_id);
  approval_.set_visible(machine && snapshot.waits_for_approval);
  if (approval_.get_visible()) {
    approval_.Show(T_("cloud_waits_approval", "The machine is waiting for your approval."), {}, {},
                   {{T_("other_device_review", "Review"),
                     [this] { context().open(Route{"pending_approvals"}); }}});
  }
  failed_.Show(machine && machine->state_id == urnet::SidecarCloudMachineFailed
                   ? CloudErrorWords(machine->error_id, machine->cloud_id)
                   : std::string());

  const auto& makes = ValuesOf(snapshot.makes);
  std::vector<std::string> keys;
  if (machine && snapshot.step_id == urnet::SidecarCloudSetupMaking) {
    for (const auto& make : makes) keys.push_back(make.id);
  }
  makes_.Show(keys, [&](Row& row, size_t index) {
    const auto& make = makes[index];
    row.SetTitle(MakeWords(make.id));
    if (make.state_id == urnet::SidecarCloudMakeDone) {
      row.SetStatus(Dot::Good, T_("done", "Done"));
    } else if (make.state_id == urnet::SidecarCloudMakeCurrent) {
      row.SetStatus(Dot::Working, T_("cloud_state_creating", "Creating"));
    } else if (make.state_id == urnet::SidecarCloudMakeFailed) {
      row.SetStatus(Dot::Failed, T_("bot_work_step_failed", "Failed"));
    } else {
      row.SetValue({});
    }
  });
  machine_.Show(machine ? CloudFacts(*machine) : FactsCard::Facts{});
  manage_.Show(
      machine && snapshot.step_id == urnet::SidecarCloudSetupDone
          ? std::vector<std::string>{machine->key}
          : std::vector<std::string>{},
      [&](Row& row, size_t) {
        row.SetTitle(T_("site_manage", "Manage"));
        row.SetGo();
        row.OnPress([this, key = machine->key] { context().open(CloudMachinesRoute(key)); });
      });
}

// The one act of the step, with the price over the button that agrees to it.
void CloudSetupScreen::DrawFoot(const Snapshot* snapshot) {
  std::vector<FootButton> buttons;
  std::string price;
  const auto add = [&](ButtonKind kind, const Glib::ustring& label,
                       std::function<void(const Controller&)> act, bool busy = false,
                       bool enabled = true, bool danger = false) {
    buttons.push_back(
        {kind, {label, [this, act = std::move(act)] { Act(act); }, danger, enabled}, busy});
  };
  const std::string step = snapshot ? snapshot->step_id : std::string();
  if ((step == urnet::SidecarCloudSetupAccount || step == urnet::SidecarCloudSetupMaking) &&
      snapshot->act_id == urnet::SidecarCloudSetupActSignIn) {
    add(ButtonKind::Secondary, T_("cancel", "Cancel"),
        [](const Controller& c) { c.cancelSignIn(); });
  } else if (step == urnet::SidecarCloudSetupAccount) {
    if (!snapshot->projects_in && !snapshot->account_name.empty()) {
      add(ButtonKind::Primary, T_("continue_txt", "Continue"),
          [](const Controller& c) { c.next(); });
    } else if (!snapshot->projects_in) {
      add(
          ButtonKind::Primary, T_("cloud_step_account", "Sign in to Google Cloud"),
          [](const Controller& c) { c.signIn(); }, false, snapshot->can_sign_in);
    }
  } else if (step == urnet::SidecarCloudSetupKind) {
    add(
        ButtonKind::Primary, T_("continue_txt", "Continue"), [](const Controller& c) { c.next(); },
        false, !ChoiceOf(*snapshot).kind_id.empty());
  } else if (step == urnet::SidecarCloudSetupPlace) {
    price = PriceWords(*snapshot);
    if (!snapshot->price && snapshot->price_read && snapshot->price_read->can_retry) {
      add(ButtonKind::Secondary, T_("retry", "Retry"),
          [](const Controller& c) { c.refreshPrice(); });
    } else {
      // the price that was shown is the one that is agreed to
      const int64_t version = snapshot->price ? snapshot->price->version : 0;
      add(
          ButtonKind::Primary, T_("create", "Create"),
          [version](const Controller& c) { c.create(version); }, !snapshot->act_id.empty(),
          snapshot->price.has_value());
    }
  } else if (step == urnet::SidecarCloudSetupMaking && snapshot->machine &&
             snapshot->machine->state_id == urnet::SidecarCloudMachineFailed) {
    add(
        ButtonKind::Secondary, T_("cloud_delete_made", "Delete what was made"),
        [](const Controller& c) { c.deleteMade(); },
        snapshot->act_id == urnet::SidecarCloudSetupActDelete, true, true);
    if (snapshot->can_try_again)
      // Google's page opens first where the sign-in has ended
      add(ButtonKind::Primary,
          snapshot->signs_in_first ? T_("cloud_step_account", "Sign in to Google Cloud")
                                   : T_("try_again", "Try again"),
          [](const Controller& c) { c.tryAgain(); });
  } else if (step == urnet::SidecarCloudSetupDone) {
    const bool holds =
        ChoiceOf(*snapshot).store_on || (snapshot->machine && snapshot->machine->holds_store);
    buttons.push_back({holds ? ButtonKind::Secondary : ButtonKind::Primary,
                       {T_("done", "Done"), [this] { context().back(); }}});
    if (holds) {
      // the machine is only named by now: the move to it is chosen there
      buttons.push_back({ButtonKind::Primary, {T_("storage_move_title", "Move storage"), [this] {
                                                 context().open(
                                                     Route{"ST7", storage::kMoveToDevice});
                                               }}});
    }
  }
  SetWords(*price_, price);
  price_->set_visible(!price.empty());
  buttons_.Show(buttons);
  if (footShown_ == !buttons.empty()) return;
  footShown_ = !buttons.empty();
  SetFoot(footShown_ ? &priced_ : nullptr);
}

}  // namespace urnw::sidecar::bot
