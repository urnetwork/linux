// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/PlanParts.hpp"

#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/compute/PlanWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = Plans::Controller;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string SuggestionWords(const std::string& suggestion) {
  if (suggestion == urnet::SidecarComputeSuggestionBurner)
    return T_("compute_tier_burner",
              "Set up Burner to use your "
              "address on your devices");
  if (suggestion == urnet::SidecarComputeSuggestionBot)
    return T_("compute_tier_bot",
              "Try Bot on this device for "
              "free with a local model");
  if (suggestion == urnet::SidecarComputeSuggestionCompute)
    return T_("compute_tier_suggest",
              "Run your mail around the "
              "clock and use bigger "
              "models");
  return {};
}

}  // namespace

PlanRequests::PlanRequests(Gtk::Widget& over, const ScreenContext& context, const BotLinkPtr& link)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), plans_(PlansFor(link, context)) {
  append(*MakeSectionTitle(T_("compute_plans_title", "Compute plans")));
  append(rows_);
  const auto refresh = [this] { plans_.Act([](const Controller& c) { c.refresh(); }); };
  connections_.push_back(over.signal_map().connect(refresh));
  connections_.push_back(plans_.signal_changed().connect([this] { Show(plans_.snapshot()); }));
  if (over.get_mapped()) refresh();
  Show(plans_.snapshot());
}

PlanRequests::~PlanRequests() {
  for (sigc::connection& connection : connections_) connection.disconnect();
}

void PlanRequests::Show(const Plans::Snapshot* snapshot) {
  static const std::vector<urnet::SidecarComputeRequestRow> none;
  const auto& requests = snapshot ? ValuesOf(snapshot->requests) : none;
  std::vector<std::string> keys;
  for (const auto& request : requests) keys.push_back(request.key);
  rows_.Show(keys, [&](Row& row, size_t index) {
    const auto& request = requests[index];
    const auto* asked = PlanOf(*snapshot, request.plan);
    const std::string plan = asked ? InSentence(Shown(asked->name))
                                   : std::string(T_("compute_add_credit", "Add credit"));
    row.ShowWhole();
    row.SetTitle(request.member_name.empty()
                     ? Format(T_("compute_request_from_member", "A member asks for {}"), plan)
                     : Format(T_("compute_request_from", "{0} asks for {1}"),
                              InSentence(Shown(request.member_name)), plan));
    row.SetNote(PlanForWords(request.action));
    row.SetNoteLines(-1);
    row.SetGo();
    row.OnPress([this, key = request.key] { plans_.OpenRequest(key); });
  });
  set_visible(!keys.empty());
}

FirstSuggestion::FirstSuggestion(const ScreenContext& context, const BotLinkPtr& link,
                                 const char* own, std::function<void()> start)
    : context_(context), plans_(PlansFor(link, context)), own_(own), start_(std::move(start)) {
  row_.ShowWhole();
  row_.OnPress([this] { Go(); });
  row_.SetAction({T_("dismiss", "Dismiss"), [this] {
                    plans_.Act(
                        [now = shown_](const Controller& c) { c.advanceSuggestion(now, false); });
                  }});
  Add(row_);
  set_visible(false);
  changed_ = plans_.signal_changed().connect([this] { Draw(); });
}

FirstSuggestion::~FirstSuggestion() { changed_.disconnect(); }

void FirstSuggestion::Set(bool ready, bool used) {
  if (ready == ready_ && used == used_) return;
  ready_ = ready;
  used_ = used;
  Draw();
}

void FirstSuggestion::Draw() {
  const auto* snapshot = plans_.snapshot();
  std::string now = snapshot && ready_ ? snapshot->suggestion : std::string();
  if (now == own_ && used_) {
    plans_.Act([now](const Controller& c) { c.advanceSuggestion(now, true); });
    now.clear();
  }
  Show(now);
}

void FirstSuggestion::Show(const std::string& suggestion) {
  shown_ = suggestion;
  const std::string words = SuggestionWords(suggestion);
  row_.SetTitle(words);
  set_visible(!words.empty());
}

// It is used by what comes of it, not by the press: a page that didn't open loses no offer.
void FirstSuggestion::Go() {
  if (shown_ == urnet::SidecarComputeSuggestionCompute) {
    // a first screen stays while another section's is used
    plans_.Use(context_);
    plans_.Open(urnet::SidecarComputeSheetPlans);
  } else if (shown_ == own_) {
    start_();
  } else if (context_.follow) {
    context_.follow(
        shown_ == urnet::SidecarComputeSuggestionBurner ? Section::Burner : Section::Bot, {});
  }
}

MakesSuggestion BurnerSuggestion(const Areas& areas) {
  return [link = areas.bot](const ScreenContext& context, std::function<void()> start) {
    return Gtk::make_managed<FirstSuggestion>(context, link, urnet::SidecarComputeSuggestionBurner,
                                              std::move(start));
  };
}

}  // namespace urnw::sidecar::bot
