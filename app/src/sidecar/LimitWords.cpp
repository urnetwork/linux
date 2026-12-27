// SPDX-License-Identifier: MPL-2.0
#include "sidecar/LimitWords.hpp"

#include "I18n.hpp"
#include "sidecar/StateWords.hpp"
#include "sidecar/burner/BurnerParts.hpp"

namespace urnw::sidecar {
namespace {

constexpr Words kTexts[] = {
    {"limit_fact_devices", "Devices connected: {0} of {1}."},
    {"limit_fact_access", "Entries in your network’s access list: {0} of {1}."},
    {"limit_fact_storage", "Storage used: {0} of {1}."},
    {"limit_fact_credit", "Your compute credit doesn’t cover this."},
    {"limit_fact_data", "Your data is used up."},
    {"limit_fact_plan", "Your plan doesn’t include this."},
    {"limit_fact_addresses", "Public addresses in use: {0} of {1}."},
    {"limit_fact_dns", "DNS entries: {0} of {1}."},
    {"limit_fact_verify", "This needs a verified email address or phone number."},
    {"limit_fact_review", "Someone at URnetwork checks this name first."},
    {"limit_fact_rules", "Rules: {0} of {1}."},
    {"limit_fact_changes", "Changes so far: {0} of {1}."},
    {"limit_fact_uploads", "Uploads today: {0} of {1}."},
    {"limit_fact_mail_day", "Emails sent today: {0} of {1}."},
    {"limit_fact_mail_people_day", "People emailed today: {0} of {1}."},
    {"limit_fact_mail_size_day", "Mail sent today: {0} of {1}."},
    {"limit_fact_mail_people", "People in this email: {0}, at most {1}."},
    {"limit_fact_mail_size", "Size of this email: {0}, at most {1}."},
    {"limit_fact_mail_burst", "Emails sent in a short time: {0} of {1}."},
    {"limit_fact_mail_addresses", "Mail addresses: {0} of {1}."},
    {"limit_fact_mail_addresses_day", "Mail addresses created today: {0} of {1}."},
    {"limit_fact_requests", "Access requests: {0} of {1}."},
    {"limit_fact_store_cap", "Space on the device that keeps your files: {0} of {1}."},
    {"limit_fact_store_disk", "The device that keeps your files is almost full."},
    {"limit_fact_mail_outside", "Your network can’t send mail to addresses outside URnetwork yet."},
    {"limit_fact_other", "Your network has reached one of its limits."},
    {"limit_help_disconnect", "Disconnect URnetwork on another device, then try again."},
    {"limit_help_disconnect_plan", "Disconnect URnetwork on another device, or change to a bigger plan."},
    {"limit_help_remove", "Remove one you don’t need, then try again."},
    {"limit_help_remove_plan", "Remove one you don’t need, or change to a bigger plan."},
    {"limit_help_stop", "Stop one, then try again."},
    {"limit_help_stop_plan", "Stop one, or change to a bigger plan."},
    {"limit_help_space", "Delete files or mail you don’t need, then try again."},
    {"limit_help_space_plan", "Delete files or mail you don’t need, or change to a bigger plan."},
    {"limit_help_wait", "You can go on from {}."},
    {"limit_help_wait_plan", "You can go on from {}, or now with a bigger plan."},
    {"limit_help_later", "Try again later."},
    {"limit_help_smaller", "Make it smaller, or send it to fewer people."},
    {"limit_help_smaller_plan", "Make it smaller, send it to fewer people, or change to a bigger plan."},
    {"limit_help_plan", "A bigger plan includes it."},
    {"limit_help_credit", "Add credit, then try again."},
    {"limit_help_verify", "Verify one in your account, then try again."},
    {"limit_help_review", "Try again once that’s done."},
    {"limit_help_new", "Your network is new. To prevent abuse, this limit is lower until {}. To add another before that, remove one."},
    {"limit_help_new_mail", "To prevent abuse, a new network waits until {}."},
};

const char* TextOf(const std::string& key) {
  for (const Words& text : kTexts) {
    if (key == text.key) return T_(text.key, text.english);
  }
  // a newer sdk's: one of the network's limits, never the key
  return T_("limit_fact_other", "Your network has reached one of its limits.");
}

std::string AmountText(int64_t count, const std::optional<urnet::SidecarMailSize>& size) {
  return size ? burner::SizeText(size) : burner::CountText(count);
}

}  // namespace

std::string LimitText(const std::optional<urnet::SidecarLimitText>& limit) {
  if (!limit) return {};
  // a text without the two leaves them out
  std::string text = Format(TextOf(limit->fact_key), AmountText(limit->used, limit->used_size),
                            AmountText(limit->limit, limit->limit_size));
  const std::string& help = limit->offer_key.empty() ? limit->help_key : limit->offer_key;
  if (help.empty()) return text;
  return text + " " +
         Format(TextOf(help), limit->until_is_day ? burner::DateText(limit->until_millis)
                                                  : burner::DateTimeText(limit->until_millis));
}

}  // namespace urnw::sidecar
