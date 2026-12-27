// The Pro features notice between the sdk and a widget: the sdk's values as
// ProFeaturesNotice.hpp's, the body with its date filled in, and the mail link
// for special proxy needs under it. The Connect page's notice and the device
// list's (ManageDevicesSheet) both come through here.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <string>

#include <gtkmm.h>

#include <urnetwork_sdk.hpp>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "ProFeaturesNotice.hpp"
#include "SupportContact.hpp"

namespace urnw {
namespace pro_features {

// The sdk's prompt (ProFeaturesStatus.Prompt or ProFeaturesSnapshot.MainPrompt)
// by its exported values; anything else, or none, is no notice.
inline Prompt PromptOf(const std::string& prompt) {
  if (prompt == urnet::ProFeaturesPromptUpgrade) return Prompt::Upgrade;
  if (prompt == urnet::ProFeaturesPromptStopped) return Prompt::Stopped;
  if (prompt == urnet::ProFeaturesPromptStoppedGrace) return Prompt::StoppedGrace;
  if (prompt == urnet::ProFeaturesPromptHostedProxiesGrace) return Prompt::HostedGrace;
  if (prompt == urnet::ProFeaturesPromptHostedProxiesProRequired) return Prompt::HostedProRequired;
  return Prompt::None;
}

// What the sdk reads from the server of hosted proxies; an entry this app does
// not know leaves the row as it was before the server reported them.
inline HostedProxies HostedProxiesOf(const urnet::HostedProxiesStatus& status) {
  HostedProxies hosted;
  if (status.Entry == urnet::HostedProxiesEntrySite) hosted.entry = Entry::Site;
  if (status.Entry == urnet::HostedProxiesEntryUpgrade) hosted.entry = Entry::Upgrade;
  hosted.partOfPro = status.PartOfPro;
  return hosted;
}

// The body: its words, with the day `endTimeMillis` falls on in this machine's
// zone where they name one.
inline std::string BodyText(const Notice& notice, int64_t endTimeMillis) {
  if (!notice.dated) return T_(notice.body.key, notice.body.english);
  return Format(T_(notice.body.key, notice.body.english), LocalMediumDate(endTimeMillis / 1000));
}

// The line for special proxy needs, a mail link to the support address
// (ExternalLaunch.hpp opens a label's links). Hidden until a notice asks.
inline Gtk::Label* MakeProxyNeedsLink() {
  auto* link = Gtk::make_managed<Gtk::Label>();
  link->set_markup(Glib::ustring("<a href=\"") + support::kSupportEmailUrl + "\">" +
                   Glib::Markup::escape_text(Format(T_(kProxyNeeds.key, kProxyNeeds.english),
                                                    std::string(support::kSupportEmail))) +
                   "</a>");
  link->set_xalign(0);
  link->set_wrap(true);
  link->set_visible(false);
  return link;
}

}  // namespace pro_features
}  // namespace urnw
