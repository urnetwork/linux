// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/CloudParts.hpp"

#include <cstdio>
#include <memory>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/bot/compute/CloudWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Part = urnet::SidecarCloudPart;

std::string NameOf(const Part& part) {
  const std::string words = CloudPartWords(part.kind_id);
  return words.empty() ? SanitizeExternalDisplayText(part.name) : words;
}

std::vector<std::string> KeysOf(const std::vector<Part>& parts) {
  std::vector<std::string> keys;
  for (const Part& part : parts) keys.push_back(part.kind_id + " " + part.name);
  return keys;
}

bool IsPage(const std::string& url) { return url.rfind("https://", 0) == 0; }

}  // namespace

std::string CloudPartWords(const std::string& kind) {
  if (kind == urnet::SidecarCloudPartVm) return T_("cloud_part_vm", "The machine");
  if (kind == urnet::SidecarCloudPartDisk)
    return T_("cloud_part_disk", "Its disk with your data");
  if (kind == urnet::SidecarCloudPartBootDisk)
    return T_("cloud_part_boot_disk", "Its small start disk");
  if (kind == urnet::SidecarCloudPartAddress)
    return T_("cloud_part_address", "Its public address");
  if (kind == urnet::SidecarCloudPartNetwork) return T_("cloud_part_network", "Its network");
  if (kind == urnet::SidecarCloudPartAccess)
    return T_("cloud_part_access", "Your devices’ access");
  if (kind == urnet::SidecarCloudPartStack) return T_("cloud_part_stack", "The stack at AWS");
  return {};
}

std::string CloudDay(const std::string& date) {
  int year = 0;
  int month = 0;
  int day = 0;
  if (std::sscanf(date.c_str(), "%4d-%2d-%2d", &year, &month, &day) != 3) return {};
  // noon, so that no time zone makes it the day before
  GDateTime* at = g_date_time_new_local(year, month, day, 12, 0, 0);
  if (!at) return {};
  const int64_t millis = g_date_time_to_unix(at) * 1000;
  g_date_time_unref(at);
  return DayText(millis);
}

CloudPartsCard::CloudPartsCard() {
  SetUnder(0);
  title_ = AddTitle({});
  AddCard(rows_);
  set_visible(false);
}

void CloudPartsCard::ShowParts(const std::string& cloud,
                               const std::optional<urnet::SidecarCloudPartList>& parts) {
  const auto& shown = ValuesOf(parts);
  set_visible(!shown.empty());
  title_->set_text(
      Format(T_("cloud_parts_title", "What it has at {}"), InSentence(CloudName(cloud))));
  rows_.Show(KeysOf(shown), [&shown](Row& row, size_t at) {
    const Part& part = shown[at];
    row.ShowWhole();
    row.SetTitle(NameOf(part));
    row.SetNoteLines(-1);
    row.SetNote(SanitizeExternalDisplayText(part.name));
    const std::string costs = part.costs && part.state_id != urnet::SidecarCloudPartGone
                                  ? T_("cloud_part_costs", "Costs money")
                                  : "";
    if (IsPage(part.console_url)) {
      row.SetGo(costs);
      row.OnPress([url = part.console_url] { ext_launch::OpenUri(url); });
    } else {
      row.SetValue(costs);
      row.OnPress({});
    }
  });
}

void CloudPartsCard::ShowLeft(const std::string& cloud,
                              const std::optional<urnet::SidecarCloudPartList>& left) {
  const auto& shown = ValuesOf(left);
  set_visible(!shown.empty());
  const std::string name = InSentence(CloudName(cloud));
  title_->set_text(Format(T_("cloud_left_title", "Still at {}"), name));
  rows_.Show(KeysOf(shown), [&](Row& row, size_t at) {
    const Part& part = shown[at];
    row.ShowWhole();
    row.SetTitle(NameOf(part));
    row.SetNoteLines(-1);
    row.SetNote(SanitizeExternalDisplayText(part.name) + "\n" +
                (part.costs ? T_("cloud_left_costs",
                                 "It may still be there and cost money. Look, and delete it there.")
                 : part.state_id == urnet::SidecarCloudPartMaybe
                     ? T_("cloud_left_maybe", "It may still be there. It costs nothing.")
                     : T_("cloud_left_free", "Left there. It costs nothing.")));
    if (part.costs) {
      row.SetIcon("dialog-warning-symbolic");
    } else {
      row.ClearIcon();
    }
    if (IsPage(part.console_url)) {
      row.SetAction({Format(T_("cloud_left_open", "Open at {}"), name),
                     [url = part.console_url] { ext_launch::OpenUri(url); }});
    } else {
      row.SetValue({});
    }
  });
}

CloudLink::CloudLink(std::function<void(const std::string&)> hand)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8),
      link_(T_("cloud_link_field", "The link behind Return to the app"),
            account::LineField::Kind::Exact) {
  opens_ = MakeButton(ButtonKind::Text, {T_("cloud_link_hand_in", "The link didn’t open the app?"),
                                         [this] { form_.set_visible(!form_.get_visible()); }});
  opens_->set_halign(Gtk::Align::START);
  WrapButton(*opens_);
  append(*opens_);
  const auto send = [this, hand = std::move(hand)] {
    if (const std::string link = link_.text(); !link.empty()) hand(link);
  };
  link_.onEnter = send;
  form_.append(link_);
  auto* go = MakeButton(ButtonKind::Secondary, {T_("continue_txt", "Continue"), send});
  go->set_halign(Gtk::Align::START);
  form_.append(*go);
  form_.set_visible(false);
  append(form_);
  set_visible(false);
}

void CloudLink::Show(bool can, const std::string& errorId) {
  if (!can) {
    // what was typed goes with the wait
    link_.Clear();
    form_.set_visible(false);
  }
  set_visible(can);
  const bool wrong = can && errorId == urnet::SidecarCloudErrorConsoleLink;
  if (wrong) form_.set_visible(true);
  link_.SetWrong(wrong, wrong ? T_("cloud_error_console_link",
                                   "That isn’t this machine’s link. Copy the whole link behind "
                                   "Return to the app.")
                              : "");
}

}  // namespace urnw::sidecar::bot
