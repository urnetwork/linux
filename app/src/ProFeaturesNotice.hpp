// The Pro features notice, as the GUI shows it (owner decision 2026-11-11:
// SOCKS and WireGuard hosted proxies are Pro features, pro.yml). A network
// without Pro whose hosted proxies hold SOCKS or WireGuard is told so on the
// Connect page, and above the device list (ManageDevicesSheet), which lists the
// network's proxies: while the server's enforce_features switch is off, that
// they are part of Pro and an upgrade keeps them working; once it is on, that
// they stopped working and an upgrade turns them back on.
//
// The decisions are the sdk's, the same on every platform
// (pro_features_status.go, pro_features_view_controller.go): the prompt
// (ProFeaturesStatus.Prompt, which the device list's snapshot carries as
// ProFeatures), and when the Connect page's notice shows
// (ProFeaturesSnapshot.MainPrompt: it alerts once per sign-in, the user's close
// holds while the prompt stays the same, and a new prompt shows again).
// MainWindow holds the sdk's ProFeaturesViewController, one per sign-in. This
// holds only what the GUI adds: the words for each prompt, and where Get Pro
// goes beside them. Nothing here disconnects or holds a connect back, and no
// desktop notification says it.
//
// Once the server reports hosted proxies as a whole as part of Pro, the notice
// says that instead: until when the network's work, or that they need Pro (sdk
// hosted_proxies_status.go). The same status says what the Settings row that
// leads to them reads and opens (EntryNote), and which benefits sentence the Get
// Pro sheet shows (balance_notice::ProBenefits).
//
// Pure and dependency-free (the sdk's values arrive as the enums below, read by
// ProFeaturesText.hpp, which has the sdk), so tests/ProFeaturesNoticeTest.cpp
// runs it without GTK or the SDK.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

namespace urnw {
namespace pro_features {

// A line the GUI shows: a store key and its English (the gettext msgid).
struct Text {
  const char* key;
  const char* english;
};

// Before enforcement (the sdk's ProFeaturesPromptUpgrade).
inline constexpr Text kInUseTitle{"pro_features_in_use", "Pro features in use"};
inline constexpr Text kUpgradeBody{
    "pro_features_upgrade_message",
    "SOCKS, WireGuard and OpenVPN proxies are part of Pro. Upgrade to keep using them."};
// After enforcement (ProFeaturesPromptStopped): HTTP and HTTPS still work.
inline constexpr Text kStoppedTitle{"pro_features_stopped", "SOCKS, WireGuard and OpenVPN stopped working"};
inline constexpr Text kStoppedBody{
    "pro_features_stopped_message",
    "SOCKS, WireGuard and OpenVPN are part of Pro, so they no longer work on your proxies. HTTP and HTTPS "
    "still work. Upgrade to turn them back on. WireGuard can take up to 30 minutes to reconnect, "
    "and OpenVPN devices need to connect again."};
// Stopped while hosted proxies as a whole are moving to Pro
// (ProFeaturesPromptStoppedGrace): HTTP and HTTPS work until the date.
inline constexpr Text kStoppedGraceBody{
    "pro_features_stopped_grace_message",
    "SOCKS, WireGuard and OpenVPN are part of Pro, so they no longer work on your proxies. HTTP and HTTPS "
    "are moving to Pro too: they work until {}. Upgrade to keep using all of them. WireGuard can take up to "
    "30 minutes to reconnect, and OpenVPN devices need to connect again."};
// Hosted proxies as a whole: moving to Pro, the network's until the date
// (ProFeaturesPromptHostedProxiesGrace), and part of it
// (ProFeaturesPromptHostedProxiesProRequired).
inline constexpr Text kHostedTitle{"hosted_proxies", "Hosted proxies"};
inline constexpr Text kHostedGraceBody{"hosted_proxies_grace",
                                       "Your hosted proxies work until {}. Keep them with UR Pro."};
inline constexpr Text kHostedProRequiredBody{
    "hosted_proxies_pro_required_message",
    "Use hosted proxies again with UR Pro: HTTPS, SOCKS, WireGuard and OpenVPN."};
// The Settings row's note, which also stands where the account never had a
// proxy: the plain offer.
inline constexpr Text kHostedProRequiredNote{"hosted_proxies_pro_required", "Get hosted proxies with UR Pro."};
// One line under a notice about hosted proxies as a whole: someone whose needs
// go beyond the plans can write to us, a mail link (ProFeaturesText.hpp
// MakeProxyNeedsLink). This app ships outside the stores that limit such a line.
inline constexpr Text kProxyNeeds{"special_proxy_needs",
                                  "Special proxy needs? Tell us about your use case: {}"};

// The sdk's prompt, by the values above, or none (a Pro network, no proxy the
// prompt is about, a server that does not report the plan, a list not loaded
// yet, a daemon or sdk too old to say, or a Connect page notice the user
// closed).
enum class Prompt { None, Upgrade, Stopped, StoppedGrace, HostedGrace, HostedProRequired };

// What a surface shows for a prompt.
struct Notice {
  // a prompt to say: the title and the body below, with Get Pro beside them
  bool shows = false;
  Text title = kInUseTitle;
  Text body = kUpgradeBody;
  // the body has one placeholder, the day hosted proxies stop
  bool dated = false;
  // the line for special proxy needs stands under it
  bool asksProxyNeeds = false;
};

inline constexpr Notice NoticeFor(Prompt prompt) {
  Notice notice;
  switch (prompt) {
    case Prompt::Upgrade:
      notice.shows = true;
      notice.title = kInUseTitle;
      notice.body = kUpgradeBody;
      break;
    case Prompt::Stopped:
      notice.shows = true;
      notice.title = kStoppedTitle;
      notice.body = kStoppedBody;
      break;
    case Prompt::StoppedGrace:
      notice.shows = true;
      notice.title = kStoppedTitle;
      notice.body = kStoppedGraceBody;
      notice.dated = true;
      notice.asksProxyNeeds = true;
      break;
    case Prompt::HostedGrace:
      notice.shows = true;
      notice.title = kHostedTitle;
      notice.body = kHostedGraceBody;
      notice.dated = true;
      notice.asksProxyNeeds = true;
      break;
    case Prompt::HostedProRequired:
      notice.shows = true;
      notice.title = kHostedTitle;
      notice.body = kHostedProRequiredBody;
      notice.asksProxyNeeds = true;
      break;
    case Prompt::None:
      break;
  }
  return notice;
}

// The device list says its prompt above the rows with Get Pro beside it, and
// no close: closing is the Connect page notice's alone. The list of a sign-in
// the client limit refused has no account signed in to buy for, so it offers
// no Get Pro, as that sign-in's refusal offers none
// (MainWindow::OfferSignInManageDevices).
inline constexpr bool ListOffersUpgrade(bool forSignIn) { return !forSignIn; }

// What the Settings row that leads to hosted proxies does
// (HostedProxiesStatus.Entry): as before the server reports them, the page
// with a note that names no plan, or the app's Get Pro in place of the page.
enum class Entry { Unchanged, Site, Upgrade };

// What the server reports of hosted proxies (the sdk's HostedProxiesStatus), as
// before it reports them until the first read, and signed out.
struct HostedProxies {
  Entry entry = Entry::Unchanged;
  // hosted proxies are part of Pro: no text may say the free plan has one
  bool partOfPro = false;
};

// The row's note. Once hosted proxies are part of Pro the page the row opens
// sells it, so the note names no plan beside the link, the same words as the
// store apps'.
inline constexpr Text EntryNote(Entry entry) {
  if (entry == Entry::Site) return Text{"opens_ur_io_in_browser", "Opens ur.io in your browser."};
  if (entry == Entry::Upgrade) return kHostedProRequiredNote;
  return Text{"use_on_tv_console_router_note",
              "Opens ur.io in your browser. WireGuard, OpenVPN and SOCKS need Pro; HTTPS doesn't."};
}

}  // namespace pro_features
}  // namespace urnw
