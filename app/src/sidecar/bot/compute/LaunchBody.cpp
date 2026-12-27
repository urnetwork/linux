// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/LaunchBody.hpp"

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/bot/compute/TierParts.hpp"
#include "sidecar/burner/IndexerNotice.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

// the one operator whose own disclosure says who can get in
constexpr const char* kCathedral = "cathedral";
constexpr const char* kIndexer = "indexer";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string HourText(int64_t nanoUsd) {
  return Format(T_("compute_tier_per_hour", "{}/h"), MoneyText(nanoUsd, Money::Exact));
}

std::string MoreText(int64_t nanoUsd) {
  return nanoUsd == 0 ? std::string()
                      : Format(T_("compute_tier_more", "{} a month more than the cheapest"),
                               MoneyText(nanoUsd, Money::Exact));
}

std::string ClaimText(const std::string& region) {
  return region.empty() ? std::string()
                        : Format(T_("compute_holder_claim", "The seller says it’s in {}"),
                                 InSentence(Shown(region)));
}

// What whoever holds the machine could do: the exact words of its disclosure's kind.
std::string HolderWords(const std::string& provider) {
  return provider == kCathedral ? T_("compute_holder_cathedral",
                                     "Cathedral: URnetwork and Cathedral can run commands inside")
                                : T_("compute_holder_notice",
                                     "Whoever holds this machine could read everything your "
                                     "devices hold, by an attack no check "
                                     "can detect.");
}

std::string CloudWords(const std::string& line) {
  if (line == urnet::SidecarComputeCloudChecked)
    return T_("compute_cloud_checked",
              "Your devices check everything it "
              "boots.");
  if (line == urnet::SidecarComputeCloudPartlyChecked)
    return T_("compute_cloud_partly_checked",
              "Your devices check its chip’s "
              "report and its firmware. "
              "Google vouches for the rest "
              "of what it boots.");
  return T_("cloud_region_holder",
            "AP · AWS. AWS and whoever controls this AWS account could change what the machine "
            "boots without your devices detecting it.");
}

template <typename Rows, typename KeyOf>
std::vector<std::string> KeysOf(const Rows& rows, KeyOf keyOf) {
  std::vector<std::string> keys;
  for (const auto& row : rows) keys.push_back(keyOf(row));
  return keys;
}

// A row that all of the person's choice stands in, however long.
void ShowAll(Row& row) {
  row.ShowWhole();
  row.SetNoteLines(-1);
}

}  // namespace

LaunchBody::LaunchBody(Actions actions) : actions_(std::move(actions)) {
  SetUnder(0);
  terms_.SetUnder(0);
  why_ = MakeWords({});
  why_->set_visible(false);
  AddBlock(*why_);
  MakeChoice();
  AddBlock(terms_);
}

void LaunchBody::SetWhy(const std::string& why) {
  if (why_->get_text().raw() != why) why_->set_text(why);
  why_->set_visible(!why.empty());
}

void LaunchBody::MakeChoice() {
  loading_ = MakeSkeletonRows(3);
  AddCard(*loading_);
  AddCard(failed_);
  // what runs is not what is being started, so each has its heading
  runningTitle_ = AddTitle(T_("compute_launch_already_running", "Already running"));
  AddCard(running_);
  stoppedTitle_ = AddTitle(T_("compute_launch_start_again", "Start a stopped one"));
  AddCard(stopped_);

  auto* label = MakeWords(T_("compute_launch_name", "Enclave name"), "ur-sc-detail");
  label->set_margin_bottom(4);
  naming_.append(*label);
  name_.add_css_class("ur-input");
  name_.add_css_class("ur-sc-input");
  kit::SetAccessibleLabel(name_, T_("compute_launch_name", "Enclave name"));
  // what is typed stays the field's own until the controller has it
  name_.signal_changed().connect([this] {
    if (!named_) return;
    actions_.act(
        [name = std::string(name_.get_text())](const Controller& c) { c.setEnclaveName(name); });
  });
  naming_.append(name_);
  AddBlock(naming_);

  machines_ = AddTitle(T_("compute_launch_machine", "Machine"));
  AddCard(shapes_);
  shapeMore_ = AddNote({});

  sellersTitle_ = AddTitle(T_("compute_launch_sellers", "Seller"));
  search_ =
      MakeSearch(T_("compute_sellers_search", "Search sellers"), [this](const std::string& query) {
        actions_.act([query](const Controller& c) { c.searchSellers(query); });
      });
  AddBlock(*search_);
  AddCard(sellers_);
  AddCard(noSellers_);
  more_ = MakeButton(ButtonKind::Text,
                     {T_("compute_sellers_more", "Show more sellers"),
                      [this] { actions_.act([](const Controller& c) { c.moreSellers(); }); }});
  more_->set_halign(Gtk::Align::START);
  WrapButton(*more_);
  AddBlock(*more_);

  auto* cloud = Gtk::make_managed<Row>(T_("cloud_setup_entry", "In your own cloud"));
  cloud->SetGo();
  cloud->OnPress([this] { actions_.openCloud(); });
  cloud_.Add(*cloud);
  AddCard(cloud_);

  reserve_ = Gtk::make_managed<Row>(T_("compute_launch_reserve", "Reserve this month"));
  ShowAll(*reserve_);
  reserves_.Add(*reserve_);
  AddCard(reserves_);
  reserveNote_ = AddNote(T_("compute_tier_return",
                            "Only this enclave can use the reserve. If it stops early, "
                            "you get the rest back."));
}

void LaunchBody::Show(const urnet::SidecarComputePlansSnapshot& snapshot) {
  if (!snapshot.launch) return;
  const auto& launch = *snapshot.launch;
  const bool started = launch.state == urnet::SidecarComputeLaunchStarted;
  const bool terms = !started && launch.terms.has_value();
  const std::string unread = T_("compute_launch_unread", "The sellers’ prices couldn’t be read.");
  const ReadView read = ReadViewFor(&launch, ReadWords{unread, unread, unread});
  const bool choice = !started && !terms;
  const bool loading = choice && read.body == ReadBody::Loading;
  // sellers that were read before stay to be chosen from
  const bool failed =
      choice && read.body == ReadBody::Message && ValuesOf(snapshot.sellers).empty();
  loading_->set_visible(loading);
  failed_.Show(failed ? unread : "",
               read.retry ? std::optional<Action>(Action{
                                T_("retry", "Retry"),
                                [this] { actions_.act([](const Controller& c) { c.refresh(); }); }})
                          : std::nullopt);
  DrawChoice(snapshot, choice && !loading && !failed);
  if (failed) cloud_.set_visible(true);
  terms_.set_visible(terms);
  if (terms) DrawTerms(*launch.terms);
}

// The enclaves that there are: those that run, and one that can be started again.
void LaunchBody::DrawEnclaves(const urnet::SidecarComputePlansSnapshot& snapshot, bool shows) {
  using Enclave = urnet::SidecarComputeEnclaveRow;
  const auto show = [&](Gtk::Label& title, KeyedGroup& group, bool running) {
    std::vector<const Enclave*> held;
    std::vector<std::string> keys;
    for (const Enclave& enclave : ValuesOf(snapshot.enclaves)) {
      if (!shows || enclave.running != running) continue;
      held.push_back(&enclave);
      keys.push_back(enclave.enclave_id);
    }
    title.set_visible(!held.empty());
    group.Show(keys, [&](Row& row, size_t index) {
      const Enclave& enclave = *held[index];
      ShowAll(row);
      row.SetTitle(Shown(enclave.name));
      SetTier(row, enclave.tier_id);
      const std::string reserved = enclave.reserved_until_millis == 0
                                       ? std::string()
                                       : Format(T_("compute_tier_reserved",
                                                   "Reserved until {0} · {1}"),
                                                DayText(enclave.reserved_until_millis),
                                                MoneyText(enclave.reserve_left_nano_usd,
                                                          Money::Exact));
      const std::string off = TierOffWords(enclave.tier_off);
      row.SetNote(reserved + (reserved.empty() || off.empty() ? "" : "\n") + off);
      if (running) return;
      row.SetChoice(enclave.chosen);
      row.OnPress([this, id = enclave.chosen ? std::string() : enclave.enclave_id] {
        actions_.act([id](const Controller& c) { c.chooseEnclave(id); });
      });
    });
  };
  show(*runningTitle_, running_, true);
  show(*stoppedTitle_, stopped_, false);
}

// The first step: a saved enclave or a new one, its machine, who runs it, and whether
// its month is set aside.
void LaunchBody::DrawChoice(const urnet::SidecarComputePlansSnapshot& snapshot, bool shows) {
  const auto& launch = *snapshot.launch;
  DrawEnclaves(snapshot, shows);
  // one that is started again has its name and its machine
  const bool fresh = shows && launch.restart_id.empty();
  naming_.set_visible(fresh);
  if (!named_ && shows) {
    name_.set_text(launch.name);
    named_ = true;
  }
  const auto& shapes = ValuesOf(snapshot.shapes);
  const bool choosesShape = fresh && shapes.size() > 1;
  machines_->set_visible(choosesShape);
  shapes_.Show(choosesShape ? shapes : std::vector<std::string>{}, [&](Row& row, size_t index) {
    row.SetTitle(Shown(shapes[index]));
    row.SetChoice(shapes[index] == launch.shape);
    row.OnPress([this, shape = shapes[index]] {
      actions_.act([shape](const Controller& c) { c.setEnclaveShape(shape); });
    });
  });
  SetWords(*shapeMore_, MoreText(launch.shape_more_nano_usd));
  shapeMore_->set_visible(fresh && launch.shape_more_nano_usd > 0);

  const auto& sellers = ValuesOf(snapshot.sellers);
  SetWords(*sellersTitle_,
           JoinFacts({T_("compute_launch_sellers", "Seller"), Shown(launch.shape)}));
  sellersTitle_->set_visible(shows);
  search_->set_visible(
      shows && (launch.layout == urnet::SidecarComputeLayoutLarge || !launch.search.empty()));
  bool clouds = false;
  sellers_.Show(
      shows ? KeysOf(sellers, [](const auto& row) { return row.key; }) : std::vector<std::string>{},
      [&](Row& row, size_t index) {
        const auto& seller = sellers[index];
        // the person decides by its price and by who could look inside
        ShowAll(row);
        const std::string hour = HourText(seller.hour_nano_usd);
        const std::string more = MoreText(seller.more_nano_usd);
        const std::string claim = ClaimText(seller.region_claim);
        SetTier(row, seller.tier_id);
        if (!seller.cloud.empty()) {
          clouds = true;
          row.SetTitle(JoinFacts({Shown(seller.label), Shown(seller.cloud_holder)}));
          row.SetNote(JoinFacts({hour, more, claim, CloudWords(seller.cloud_line)}));
          row.SetGo();
          row.OnPress([this] { actions_.openCloud(); });
          return;
        }
        row.SetTitle(Shown(seller.provider_name.empty() ? seller.provider : seller.provider_name));
        row.SetNote(JoinFacts({hour, more, claim, HolderWords(seller.provider),
                               seller.tier_off ? std::string(T_("model_tiers_model_off",
                                                                "Its privacy tier is off"))
                                               : std::string()}));
        row.set_sensitive(!seller.tier_off);
        row.SetChoice(seller.chosen);
        row.OnPress([this, provider = seller.provider] {
          actions_.act([provider](const Controller& c) { c.chooseSeller(provider); });
        });
      });
  // a network whose storage is on its own devices is rented none, whatever the shape
  const bool noRoom = launch.sellers_reason == urnet::SidecarComputeReasonNoRoom;
  noSellers_.Show(!shows || !sellers.empty() ? std::string()
                  : noRoom && launch.role == kIndexer
                      ? T_("burner_indexer_own_computer",
                           "This network keeps its own storage. To receive mail while your devices "
                           "are off, it needs an always-on computer of its own running ur, with "
                           "mail turned on.")
                  : noRoom
                      ? T_("compute_launch_no_room",
                           "This network’s settings and files are on your own devices. So you "
                           "can’t rent an enclave here.")
                      : T_("compute_launch_no_sellers",
                           "No seller offers this machine right now."));
  more_->set_visible(shows && static_cast<int64_t>(sellers.size()) < launch.seller_count);
  cloud_.set_visible(shows && !clouds);

  const bool reserves = shows && (launch.reserve_nano_usd > 0 || !launch.provider.empty());
  reserves_.set_visible(reserves);
  reserveNote_->set_visible(reserves);
  reserve_->SetNote(launch.reserve_nano_usd == 0
                        ? std::string()
                        : Format(T_("compute_tier_reserve", "Reserve this month · {} for 30 days"),
                                 MoneyText(launch.reserve_nano_usd, Money::Exact)));
  reserve_->SetSwitch(launch.reserve, [this](bool on) {
    actions_.act([on](const Controller& c) { c.setReserve(on); });
  });
}

// The second: the terms this device was answered. The button starts these and nothing else.
void LaunchBody::DrawTerms(const urnet::SidecarComputeLaunchTerms& terms) {
  const std::string digest =
      nlohmann::json(terms).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  if (digest != termsDigest_) {
    termsDigest_ = digest;
    terms_.Clear();
    const bool cathedral = terms.provider == kCathedral;
    std::vector<std::pair<Glib::ustring, Glib::ustring>> facts = {
        {T_("compute_launch_name", "Enclave name"), Shown(terms.name)},
        {T_("compute_launch_machine", "Machine"), Shown(terms.shape)},
        {T_("compute_launch_price", "Price"), HourText(terms.hour_nano_usd)}};
    if (terms.reserve) {
      facts.emplace_back(T_("compute_launch_reserve", "Reserve this month"),
                         MoneyText(terms.reserve_nano_usd, Money::Exact));
    }
    auto* said = terms_.AddGroup();
    said->AddBlock(*MakeFacts(facts));
    auto* seller = Gtk::make_managed<Row>(T_("compute_launch_sellers", "Seller"));
    SetTier(*seller, terms.tier_id);
    seller->SetValue(JoinFacts({Shown(terms.provider_name),
                                WithoutTier(terms.tier_id, Shown(terms.label)),
                                cathedral ? "" : T_("models_holder", "anonymous holder")}));
    said->Add(*seller);
    if (!terms.region_claim.empty()) terms_.AddNote(ClaimText(terms.region_claim));
    // who could read what runs there is what the person decides by, so it is no quiet note
    terms_.AddBlock(*MakeWords(HolderWords(terms.provider)));
    if (terms.role == kIndexer && !cathedral) {
      terms_.AddBlock(*MakeWords(
          T_("compute_holder_indexer", "Its holder could read every member’s mail it receives.")));
    }
    // last, and the button that starts it waits until it was on screen
    auto* warning = burner::MakeReadersWarning(terms.mail_readers);
    warns_ = warning != nullptr;
    if (warning) {
      terms_.AddBlock(*warning);
      terms_.AddBlock(*MakeWords(T_("burner_indexer_receives_now",
                                    "It receives everybody’s new mail as it arrives.")));
    }
  }
}

}  // namespace urnw::sidecar::bot
