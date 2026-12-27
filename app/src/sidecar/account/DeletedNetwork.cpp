// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/DeletedNetwork.hpp"

#include "AppPrefs.hpp"
#include "I18n.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/DeletedNetworkRules.hpp"

namespace urnw::sidecar::account {
namespace {

using Snapshot = urnet::SidecarDeletedNetworkSnapshot;

static_assert(std::string_view(urnet::SidecarDeletedNetworkOffer) == "offer" &&
              std::string_view(urnet::SidecarDeletedNetworkErasing) == "erasing" &&
              std::string_view(urnet::SidecarDeletedNetworkFailed) == "failed" &&
              std::string_view(urnet::SidecarDeletedNetworkErased) == "erased" &&
              std::string_view(urnet::SidecarDeletedNetworkUnsavedReading) == "reading" &&
              std::string_view(urnet::SidecarDeletedNetworkUnsavedKnown) == "known");

Glib::ustring TitleOf(const std::string& kind) {
  if (kind == urnet::SidecarDeletedNetworkAccount)
    return T_("deleted_network_account", "Your account was deleted");
  if (kind == urnet::SidecarDeletedNetworkTeam)
    return T_("deleted_network_team", "Your team was deleted");
  return T_("deleted_network_either", "Your account or team was deleted");
}

// The changes made here that no storage has. Both may be said: there may be more than were counted.
void AddUnsavedChanges(const Snapshot& now, std::vector<std::string>& lines) {
  if (const int64_t count = now.unsaved_change_count; count > 0) {
    lines.push_back(Format(TN_("deleted_network_unsaved_changes",
                               "{} change made here isn’t saved anywhere else. It goes too.",
                               "{} changes made here aren’t saved anywhere else. They go too.",
                               count),
                           CountText(count)));
  }
  if (now.changes_unread) {
    lines.push_back(T_("deleted_network_unsaved_changes_unknown",
                       "Changes that were never saved couldn’t be counted. If there are any, they "
                       "go too."));
  }
}

void AddUnsaved(const Snapshot& now, std::vector<std::string>& lines) {
  switch (DeletedUnsavedOf(now.state_id, now.unsaved_id)) {
    case DeletedUnsaved::Nothing:
      return;
    case DeletedUnsaved::Checking:
      lines.push_back(T_("deleted_network_checking", "Checking for unsaved work…"));
      return;
    case DeletedUnsaved::Unchecked:
      lines.push_back(T_("deleted_network_unchecked",
                         "The sessions here couldn’t be checked for unsaved work. If they have "
                         "any, it goes too."));
      AddUnsavedChanges(now, lines);
      return;
    case DeletedUnsaved::Counted:
      break;
  }
  if (const int64_t count = now.unsaved_session_count; count > 0) {
    lines.push_back(Format(TN_("deleted_network_unsaved",
                               "{} session here has work that isn’t saved anywhere else. It goes "
                               "too.",
                               "{} sessions here have work that isn’t saved anywhere else. It "
                               "goes too.",
                               count),
                           CountText(count)));
  }
  if (const int64_t count = now.unread_session_count; count > 0) {
    lines.push_back(Format(TN_("deleted_network_unread",
                               "{} session here couldn’t be checked for unsaved work. If it has "
                               "any, it goes too.",
                               "{} sessions here couldn’t be checked for unsaved work. If they "
                               "have any, it goes too.",
                               count),
                           CountText(count)));
  }
  AddUnsavedChanges(now, lines);
}

std::string TextOf(const Snapshot& now) {
  const std::string& state = now.state_id;
  if (state == urnet::SidecarDeletedNetworkErasing)
    return T_("deleted_network_erasing", "Erasing…");
  if (state == urnet::SidecarDeletedNetworkFailed)
    return T_("deleted_network_failed", "Something couldn’t be erased. You can’t open it any more.");
  if (state == urnet::SidecarDeletedNetworkWaits)
    return T_("deleted_network_waits",
              "Something couldn’t be erased yet. It goes the next time URnetwork starts.");
  if (state == urnet::SidecarDeletedNetworkErased)
    return T_("deleted_network_erased", "Erased from this device");
  std::vector<std::string> lines{
      T_("deleted_network_body",
         "This device still has its data and keys. You can’t open them any more.")};
  AddUnsaved(now, lines);
  std::string text;
  for (const std::string& line : lines) text += (text.empty() ? "" : "\n\n") + line;
  return text;
}

// The page's one way to a daemon that no sign-in leads to any more.
SignedOutNetwork OpenSignedOut(const std::function<urnet::SidecarDaemon()>& open,
                               const KeptNetwork& network) {
  urnet::SidecarDaemon daemon = open();
  if (!daemon) return {};
  // whether it was the person's own account or a Team they were in isn't known here
  urnet::SidecarDeletedNetworkViewController controller = daemon.openDeletedNetworkViewController(
      network.id, urnet::SidecarDeletedNetworkEither, network.name);
  if (!controller) {
    daemon.close();
    return {};
  }
  return {std::move(daemon), std::move(controller)};
}

constexpr const char* kIdPref = "deleted_network_id";
constexpr const char* kNamePref = "deleted_network_name";

}  // namespace

KeptNetwork KeptDeletedNetwork() {
  return {prefs::Get<std::string>(kIdPref, {}), prefs::Get<std::string>(kNamePref, {})};
}

void KeepDeletedNetwork(const KeptNetwork& network) {
  prefs::SetAll({{kIdPref, network.id}, {kNamePref, network.name}});
}

DeletedNetworkScreen::DeletedNetworkScreen(const ScreenContext& context) : Screen(context, {}) {
  ShowsWithoutSidecar();
  name_ = Gtk::make_managed<Gtk::Label>();
  name_->add_css_class("ur-sc-heading");
  name_->set_xalign(0);
  name_->set_wrap(true);
  name_->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  column().AddBlock(*name_);
  text_ = MakeParagraph({});
  column().AddBlock(*text_);
}

void DeletedNetworkScreen::Draw(const Snapshot& now) {
  const Glib::ustring title = TitleOf(now.kind_id);
  SetTitle(title);
  // named by other people where it was a Team, so it is text and nothing else
  name_->set_text(now.network_name);
  name_->set_visible(!now.network_name.empty());
  const std::string text = TextOf(now);
  if (text_->get_text().raw() != text) {
    Announce(*this, text_->get_text().empty() ? title + "\n" + text : Glib::ustring(text));
    text_->set_text(text);
  }

  const DeletedFoot has = DeletedFootOf(now.state_id);
  std::vector<FootButton> buttons;
  const auto dismiss = [this, key = now.key] {
    if (onDismiss) onDismiss(key);
  };
  if (has.notNow) buttons.push_back({ButtonKind::Secondary, {T_("not_now", "Not now"), dismiss}});
  if (has.erase != DeletedErase::None) {
    buttons.push_back({ButtonKind::Primary,
                       {has.erase == DeletedErase::TryAgain
                            ? T_("try_again", "Try again")
                            : T_("deleted_network_erase", "Erase from this device"),
                        [this, key = now.key] {
                          if (onErase) onErase(key);
                        },
                        /*danger=*/true, now.can_erase}});
  }
  if (has.done) buttons.push_back({ButtonKind::Primary, {T_("done", "Done"), dismiss}});
  foot_.Show(buttons);
  if (hasFoot_ == !buttons.empty()) return;
  hasFoot_ = !buttons.empty();
  SetFoot(hasFoot_ ? &foot_ : nullptr);
}

DeletedNetworkPane::DeletedNetworkPane(Host& host, std::function<urnet::SidecarDaemon()> daemon,
                                       std::function<void()> changed)
    : notices_(host),
      daemon_(std::move(daemon)),
      changed_(std::move(changed)),
      // it leads nowhere
      screen_(std::make_unique<DeletedNetworkScreen>(
          ScreenContext{host, notices_, {}, [](Route) {},
                        [](Section, std::vector<Route>) {}, [] {}})),
      holder_(host.loops(), [this](const auto& snapshot) { Draw(snapshot.get()); }) {
  EnsureKitCss();
  screen_->onErase = [this](const std::string& key) {
    holder_.Act([key](const SignedOutNetwork& network) { network.erase(key); });
  };
  screen_->onDismiss = [this](const std::string& key) {
    holder_.Act([key](const SignedOutNetwork& network) { network.dismiss(key); });
  };
}

DeletedNetworkPane::~DeletedNetworkPane() {
  if (auto* stack = dynamic_cast<Gtk::Stack*>(screen_->get_parent())) stack->remove(*screen_);
}

void DeletedNetworkPane::SetSignedOut(bool signedOut) {
  if (signedOut_ == signedOut) return;
  signedOut_ = signedOut;
  const KeptNetwork network = signedOut ? KeptDeletedNetwork() : KeptNetwork{};
  networkId_ = network.id;
  if (!network.id.empty()) {
    holder_.Open([open = daemon_, network] { return OpenSignedOut(open, network); });
  } else {
    holder_.Close();
    shows_ = false;
  }
}

void DeletedNetworkPane::Draw(const Snapshot* now) {
  // "Not now" is not for good: the next start offers it again
  if (now && now->state_id == urnet::SidecarDeletedNetworkErased &&
      KeptDeletedNetwork().id == networkId_)
    KeepDeletedNetwork({});
  const bool shows = now && ShowsDeletedNetwork(now->state_id);
  if (shows) screen_->Draw(*now);
  if (shows_ == shows) return;
  shows_ = shows;
  if (changed_) changed_();
}

void AddDeletedNetwork(Areas& areas) {
#ifdef UR_DEVELOPER_SHELL
  const auto add = [&areas](const char* name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<DeletedNetworkScreen>(sample)});
  };
  Snapshot offer;
  offer.state_id = urnet::SidecarDeletedNetworkOffer;
  offer.kind_id = urnet::SidecarDeletedNetworkEither;
  offer.key = "sample";
  offer.network_name = "Harbor Studio";
  offer.unsaved_id = urnet::SidecarDeletedNetworkUnsavedKnown;
  offer.unsaved_session_count = 3;
  offer.unread_session_count = 1;
  offer.unsaved_change_count = 5;
  offer.can_erase = true;
  add("deleted-network", offer);
  Snapshot reading = offer;
  reading.kind_id = urnet::SidecarDeletedNetworkAccount;
  reading.unsaved_id = urnet::SidecarDeletedNetworkUnsavedReading;
  reading.can_erase = false;
  add("deleted-network-reading", reading);
  Snapshot unknown = offer;
  unknown.network_name = {};
  unknown.unsaved_id = urnet::SidecarDeletedNetworkUnsavedUnknown;
  unknown.unsaved_change_count = 0;
  unknown.changes_unread = true;
  add("deleted-network-unknown", unknown);
  for (const char* state : {urnet::SidecarDeletedNetworkErasing, urnet::SidecarDeletedNetworkFailed,
                            urnet::SidecarDeletedNetworkWaits, urnet::SidecarDeletedNetworkErased}) {
    Snapshot sample = offer;
    sample.kind_id = urnet::SidecarDeletedNetworkTeam;
    sample.state_id = state;
    sample.can_erase = sample.state_id == urnet::SidecarDeletedNetworkFailed;
    add(("deleted-network-" + sample.state_id).c_str(), sample);
  }
#else
  (void)areas;
#endif
}

}  // namespace urnw::sidecar::account
