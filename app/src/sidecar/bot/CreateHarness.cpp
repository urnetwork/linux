// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/CreateHarness.hpp"

#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {
namespace {

// the one operator whose own disclosure says who can get in
constexpr const char* kCathedral = "cathedral";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string HourText(int64_t nanoUsd) {
  return Format(T_("compute_tier_per_hour", "{}/h"), MoneyText(nanoUsd, Money::Exact));
}

std::string MoreText(int64_t nanoUsd) {
  return nanoUsd == 0 ? std::string()
                      : Format(T_("compute_tier_more", "{} a month more than the cheapest"), MoneyText(nanoUsd, Money::Exact));
}

std::string ClaimText(const std::string& region) {
  return region.empty() ? std::string()
                        : Format(T_("compute_holder_claim", "The seller says it’s in {}"), InSentence(Shown(region)));
}

// What whoever holds the machine could do: the exact words of its disclosure's kind.
std::string HolderWords(const std::string& provider) {
  return provider == kCathedral ? T_("compute_holder_cathedral",
                                     "Cathedral: URnetwork and Cathedral can run commands inside") : T_("compute_holder_notice",
                                                                                                        "Whoever holds this machine could read everything your devices hold, by an attack no check "
                                                                                                        "can detect.");
}

std::string CloudWords(const std::string& line) {
  if (line == urnet::SidecarComputeCloudChecked) return T_("compute_cloud_checked",
                                                           "Your devices check everything it "
                                                           "boots.");
  if (line == urnet::SidecarComputeCloudPartlyChecked) return T_("compute_cloud_partly_checked",
                                                                 "Your devices check its chip's "
                                                                 "report and its firmware. "
                                                                 "Google vouches for the rest "
                                                                 "of what it boots.");
  return T_("cloud_region_holder",
            "AP · AWS. AWS and whoever controls this AWS account could change what the machine "
            "boots without your devices detecting it.");
}

// Why the start didn't go on, by a SidecarComputeError* id.
std::string ErrorWords(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarComputeErrorOfferChanged) return T_("compute_pay_offer_changed",
                                                              "The price or the plan changed. "
                                                              "Check it, then continue.");
  if (id == urnet::SidecarComputeErrorOffline) return T_("compute_pay_offline",
                                                         "You're offline. Connect, then try "
                                                         "again.");
  if (id == urnet::SidecarComputeErrorBusy) return T_("compute_redeem_rate_limited",
                                                      "Too many tries. Wait a moment and try "
                                                      "again.");
  if (id == urnet::SidecarComputeErrorMayNotBuy) return T_("compute_may_not_buy",
                                                           "Only an Owner or a Billing admin "
                                                           "can add credit.");
  if (id == urnet::SidecarComputeErrorSalesClosed) return T_("compute_sales_closed",
                                                             "Credit isn't on sale right now.");
  if (id == urnet::SidecarComputeErrorGuest) return T_("compute_pay_guest",
                                                       "Add a sign-in so you can get back to "
                                                       "what you buy.");
  if (id == urnet::SidecarComputeErrorGuestUnknown) return T_("compute_pay_guest_unknown",
                                                              "We couldn't check how you sign "
                                                              "in. Try again.");
  if (id == urnet::SidecarComputeErrorTermsChanged) return T_("compute_launch_changed",
                                                              "The seller's terms changed. "
                                                              "Check them, then continue.");
  return T_("compute_launch_failed",
            "That didn't go through. Check your enclaves, then try again.");
}

// Why the button is off; "" for a reason that the sheet says already.
std::string ReasonWords(const std::string& reason) {
  if (reason == urnet::SidecarComputeReasonMayNotBuy) return T_("compute_may_not_buy",
                                                                "Only an Owner or a Billing "
                                                                "admin can add credit.");
  if (reason == urnet::SidecarComputeReasonSalesClosed || reason == urnet::SidecarComputeReasonNoCredits) {
    return T_("compute_sales_closed", "Credit isn't on sale right now.");
  }
  if (reason == urnet::SidecarComputeReasonNameNeeded) return T_("compute_launch_name_needed",
                                                                 "Name the enclave first.");
  if (reason == urnet::SidecarComputeReasonChooseSeller) return T_("compute_launch_seller",
                                                                   "Choose a seller first.");
  if (reason == urnet::SidecarComputeReasonNoSellers) return T_("compute_launch_no_sellers",
                                                                "No seller offers this machine "
                                                                "right now.");
  if (reason == urnet::SidecarComputeReasonDisclosure) return T_("compute_launch_read_first",
                                                                 "Read the text above first.");
  return {};
}

std::string ActWords(const std::string& act) {
  if (act == urnet::SidecarComputeActRetry) return T_("retry", "Retry");
  if (act == urnet::SidecarComputeActAcknowledge) return T_("bot_run_understand", "I understand");
  if (act == urnet::SidecarComputeActStart) return T_("settings_calendar_start", "Start");
  return T_("continue_txt", "Continue");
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

urnet::SidecarComputePlansViewController OpenPlans(
    const urnet::Sidecar& sidecar, const urnet::Api& api,
    const std::function<std::optional<Host::Member>()>& member) {
  auto plans = sidecar.openComputePlansViewController(api);
  if (!plans) return plans;
  plans.setBuild(urnet::ClientDistributionLinux, false);
  // the generation of this device's own enrollment, which an answer goes with
  const auto enrollment =
      nlohmann::json::parse(sidecar.getEnrollment(), nullptr, /*allow_exceptions=*/false);
  const auto who = member();
  if (who && enrollment.is_object() && enrollment.value("enrolled", false)) {
    const char* const* languages = g_get_language_names_with_category("LC_MESSAGES");
    std::string locale = languages && *languages ? *languages : "en";
    // "de_AT.UTF-8" is "de-AT" to the sdk
    locale = locale.substr(0, locale.find_first_of(".@"));
    for (char& c : locale) c = c == '_' ? '-' : c;
    if (locale == "C" || locale == "POSIX") locale = "en";
    plans.setMember(api, who->networkId, who->memberId, enrollment.value("generation", int64_t{0}), locale);
  }
  return plans;
}

CreateHarnessSheet::CreateHarnessSheet(Gtk::Widget& over, Actions actions, std::function<void()> left)
    : LiveSheet(over, T_("cloud_kind_agents_enclave", "An agents' enclave for you"), std::move(left)),
      actions_(std::move(actions)) {
  body_.SetUnder(0);
  terms_.SetUnder(0);
  MakeChoice();
  body_.AddBlock(terms_);
  column().append(body_);

  state_ = MakeWords({});
  state_->set_visible(false);
  foot_.append(*state_);
  foot_.append(why_);
  reason_ = MakeNote({});
  reason_->set_visible(false);
  foot_.append(*reason_);
  next_ = MakeButton(ButtonKind::Primary, {T_("continue_txt", "Continue"), [this] {
                                             actions_.act([offer = offer_](const Controller& c) {
                                               c.proceed(offer);
                                             });
                                           }});
  foot_.append(*next_);
  leave_ = MakeButton(ButtonKind::Text, {T_("not_now", "Not now"), [this] { close(); }});
  leave_->set_halign(Gtk::Align::CENTER);
  foot_.append(*leave_);
  SetFoot(foot_);
}

void CreateHarnessSheet::MakeChoice() {
  loading_ = MakeSkeletonRows(3);
  body_.AddCard(*loading_);
  body_.AddCard(failed_);
  body_.AddCard(enclaves_);

  auto* label = MakeWords(T_("compute_launch_name", "Enclave name"), "ur-sc-detail");
  label->set_margin_bottom(4);
  naming_.append(*label);
  name_.add_css_class("ur-input");
  kit::SetAccessibleLabel(name_, T_("compute_launch_name", "Enclave name"));
  // what is typed stays the field's own until the controller has it
  name_.signal_changed().connect([this] {
    if (!named_) return;
    actions_.act([name = std::string(name_.get_text())](const Controller& c) { c.setEnclaveName(name); });
  });
  naming_.append(name_);
  body_.AddBlock(naming_);

  machines_ = body_.AddTitle(T_("compute_launch_machine", "Machine"));
  body_.AddCard(shapes_);
  shapeMore_ = body_.AddNote({});

  sellersTitle_ = body_.AddTitle(T_("compute_launch_sellers", "Seller"));
  search_ = MakeSearch(T_("compute_sellers_search", "Search sellers"), [this](const std::string& query) {
    actions_.act([query](const Controller& c) { c.searchSellers(query); });
  });
  body_.AddBlock(*search_);
  body_.AddCard(sellers_);
  body_.AddCard(noSellers_);
  more_ = MakeButton(ButtonKind::Text, {T_("compute_sellers_more", "Show more sellers"), [this] {
                                          actions_.act([](const Controller& c) { c.moreSellers(); });
                                        }});
  more_->set_halign(Gtk::Align::START);
  body_.AddBlock(*more_);

  auto* cloud = Gtk::make_managed<Row>(T_("cloud_setup_entry", "In your own cloud"));
  cloud->SetGo();
  cloud->OnPress([this] { actions_.openCloud(); });
  cloud_.Add(*cloud);
  body_.AddCard(cloud_);

  reserve_ = Gtk::make_managed<Row>(T_("compute_launch_reserve", "Reserve this month"));
  ShowAll(*reserve_);
  reserves_.Add(*reserve_);
  body_.AddCard(reserves_);
  reserveNote_ = body_.AddNote(T_("compute_tier_return",
                                  "Only this enclave can use the reserve. If it stops early, "
                                  "you get the rest back."));
}

void CreateHarnessSheet::Show(const urnet::SidecarComputePlansSnapshot& snapshot) {
  if (!snapshot.launch) return;
  const auto& launch = *snapshot.launch;
  const bool started = launch.state == urnet::SidecarComputeLaunchStarted;
  const bool terms = !started && launch.terms.has_value();
  const std::string unread = T_("compute_launch_unread", "The sellers' prices couldn't be read.");
  const ReadView read = ReadViewFor(&launch, ReadWords{unread, unread, unread});
  const bool choice = !started && !terms;
  const bool loading = choice && read.body == ReadBody::Loading;
  // sellers that were read before stay to be chosen from
  const bool failed = choice && read.body == ReadBody::Message && ValuesOf(snapshot.sellers).empty();
  loading_->set_visible(loading);
  failed_.Show(failed ? unread : "", read.retry ? std::optional<Action>(Action{T_("retry",
                                                                                  "Retry"), [this] {
    actions_.act([](const Controller& c) { c.refresh(); });
  }}) : std::nullopt);
  DrawChoice(snapshot, choice && !loading && !failed);
  if (failed) cloud_.set_visible(true);
  terms_.set_visible(terms);
  if (terms) DrawTerms(launch);
  DrawFoot(snapshot);
}

// The first step: a saved enclave or a new one, its machine, who runs it, and whether
// its month is set aside.
void CreateHarnessSheet::DrawChoice(const urnet::SidecarComputePlansSnapshot& snapshot, bool shows) {
  const auto& launch = *snapshot.launch;
  const auto& enclaves = ValuesOf(snapshot.enclaves);
  enclaves_.Show(shows ? KeysOf(enclaves, [](const auto& row) { return row.enclave_id; })
                       : std::vector<std::string>{},
                 [&](Row& row, size_t index) {
                   const auto& enclave = enclaves[index];
                   ShowAll(row);
                   row.SetTitle(Shown(enclave.name));
                   row.SetNote(enclave.reserved_until_millis == 0
                                   ? std::string()
                                   : Format(T_("compute_tier_reserved",
                                               "Reserved until {0} · {1}"), DayText(enclave.reserved_until_millis),
                                            MoneyText(enclave.reserve_left_nano_usd, Money::Exact)));
                   if (enclave.running) {
                     row.SetValue(T_("programs_section_running", "Running"));
                     row.OnPress({});
                     return;
                   }
                   row.SetChoice(enclave.chosen);
                   row.OnPress([this, id = enclave.chosen ? std::string() : enclave.enclave_id] {
                     actions_.act([id](const Controller& c) { c.chooseEnclave(id); });
                   });
                 });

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
  SetWords(*sellersTitle_, JoinFacts({T_("compute_launch_sellers", "Seller"), Shown(launch.shape)}));
  sellersTitle_->set_visible(shows);
  search_->set_visible(shows && (launch.layout == urnet::SidecarComputeLayoutLarge || !launch.search.empty()));
  bool clouds = false;
  sellers_.Show(shows ? KeysOf(sellers, [](const auto& row) { return row.key; }) : std::vector<std::string>{},
                [&](Row& row, size_t index) {
                  const auto& seller = sellers[index];
                  // the person decides by its price and by who could look inside
                  ShowAll(row);
                  const std::string hour = HourText(seller.hour_nano_usd);
                  const std::string more = MoreText(seller.more_nano_usd);
                  const std::string claim = ClaimText(seller.region_claim);
                  if (!seller.cloud.empty()) {
                    clouds = true;
                    row.SetTitle(JoinFacts({Shown(seller.label), Shown(seller.cloud_holder)}));
                    row.SetNote(JoinFacts({hour, more, claim, CloudWords(seller.cloud_line)}));
                    row.SetGo();
                    row.OnPress([this] { actions_.openCloud(); });
                    return;
                  }
                  row.SetTitle(Shown(seller.provider));
                  row.SetNote(JoinFacts({hour, more, claim, HolderWords(seller.provider)}));
                  row.SetChoice(seller.chosen);
                  row.OnPress([this, provider = seller.provider] {
                    actions_.act([provider](const Controller& c) { c.chooseSeller(provider); });
                  });
                });
  noSellers_.Show(shows && sellers.empty() ? T_("compute_launch_no_sellers",
                                                "No seller offers this machine right now.") : "");
  more_->set_visible(shows && static_cast<int64_t>(sellers.size()) < launch.seller_count);
  cloud_.set_visible(shows && !clouds);

  const bool reserves = shows && (launch.reserve_nano_usd > 0 || !launch.provider.empty());
  reserves_.set_visible(reserves);
  reserveNote_->set_visible(reserves);
  reserve_->SetNote(launch.reserve_nano_usd == 0
                        ? std::string()
                        : Format(T_("compute_tier_reserve",
                                    "Reserve this month · {} for 30 days"), MoneyText(launch.reserve_nano_usd, Money::Exact)));
  reserve_->SetSwitch(launch.reserve, [this](bool on) {
    actions_.act([on](const Controller& c) { c.setReserve(on); });
  });
}

// The second: the terms this device was answered, and what has to be read first.
void CreateHarnessSheet::DrawTerms(const urnet::SidecarComputeLaunch& launch) {
  const auto& terms = *launch.terms;
  nlohmann::json shown = nlohmann::json::array({nlohmann::json(terms)});
  if (launch.disclosure) shown.push_back(nlohmann::json(*launch.disclosure));
  const std::string digest = shown.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  if (digest != termsDigest_) {
    termsDigest_ = digest;
    terms_.Clear();
    const bool cathedral = terms.provider == kCathedral;
    std::vector<std::pair<Glib::ustring, Glib::ustring>> facts = {
        {T_("compute_launch_name", "Enclave name"), Shown(terms.name)},
        {T_("compute_launch_machine", "Machine"), Shown(terms.shape)},
        {T_("compute_launch_sellers", "Seller"), JoinFacts({Shown(terms.provider), Shown(terms.label),
                                                      cathedral ? "" : T_("models_holder",
                                                                          "anonymous holder")})},
        {T_("compute_launch_price", "Price"), HourText(terms.hour_nano_usd)}};
    if (terms.reserve) {
      facts.emplace_back(T_("compute_launch_reserve", "Reserve this month"), MoneyText(terms.reserve_nano_usd, Money::Exact));
    }
    terms_.AddGroup()->AddBlock(*MakeFacts(facts));
    if (!terms.region_claim.empty()) terms_.AddNote(ClaimText(terms.region_claim));
    terms_.AddNote(HolderWords(terms.provider));
    if (launch.disclosure) {
      const auto& notice = *launch.disclosure;
      terms_.AddTitle(Format(T_("support_notice_version", "{0}, version {1}"), Shown(notice.id), std::to_string(notice.version)));
      const auto paragraph = [this](const std::string& text) {
        if (!text.empty()) terms_.AddBlock(*MakeWords(Shown(text), "ur-sc-body", true));
      };
      paragraph(notice.label);
      paragraph(notice.asks);
      paragraph(notice.summary);
      const auto lines = [&](const char* title, const std::vector<std::string>& all) {
        if (all.empty()) return;
        terms_.AddTitle(title);
        for (const std::string& line : all) paragraph(line);
      };
      lines(T_("bot_run_exposed", "Could be exposed"), ValuesOf(notice.exposed_lines));
      lines(T_("bot_run_private", "Private"), ValuesOf(notice.private_lines));
    }
  }
  // on the screen by now, and only then can it be accepted
  if (!launch.disclosure || launch.disclosure->shown) return;
  const std::string notice = launch.disclosure->id + " " + std::to_string(launch.disclosure->version);
  if (notice == told_) return;
  told_ = notice;
  actions_.act([id = launch.disclosure->id, version = launch.disclosure->version](const Controller& c) {
    c.disclosureShown(id, version);
  });
}

// What came of the start, why the button is off, and the one button.
void CreateHarnessSheet::DrawFoot(const urnet::SidecarComputePlansSnapshot& snapshot) {
  const auto& launch = *snapshot.launch;
  const bool started = launch.state == urnet::SidecarComputeLaunchStarted;
  SetWords(*state_, started ? Format(T_("compute_launch_started", "{} is starting."), InSentence(Shown(launch.name)))
                            : std::string());
  state_->set_visible(started);
  why_.Show(ErrorWords(launch.error_id));
  // a disclosure that comes again is told again
  if (launch.state != urnet::SidecarComputeLaunchReview) told_.clear();

  const urnet::SidecarComputeButton button = snapshot.button ? *snapshot.button : urnet::SidecarComputeButton{};
  const bool ready = button.state == urnet::SidecarComputeButtonReady;
  const bool busy = button.state == urnet::SidecarComputeButtonBusy;
  const std::string reason = button.act.empty() || ready || busy ? std::string() : ReasonWords(button.reason);
  SetWords(*reason_, reason);
  reason_->set_visible(!reason.empty());
  offer_ = button.offer_id;
  next_->set_visible(!button.act.empty());
  next_->set_label(ActWords(button.act));
  SetButtonBusy(*next_, busy || button.reason == urnet::SidecarComputeReasonLoading);
  next_->set_sensitive(ready);
  leave_->set_label(started ? T_("done", "Done") : T_("not_now", "Not now"));
}

}  // namespace urnw::sidecar::bot
