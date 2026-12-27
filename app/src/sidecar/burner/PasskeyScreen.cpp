// Sign in with this passkey (D-UI-172): the site and the account of one saved passkey, how
// a browser uses it, and the site's page in the browser. Nothing here is signed or secret:
// the site asks in the browser, and the person unlocks the computer there.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using Passkey = urnet::SidecarPasskeyUseViewController;
using PasskeySnapshot = urnet::SidecarPasskeyUseSnapshot;

class PasskeyScreen : public Screen {
 public:
  explicit PasskeyScreen(const ScreenContext& context)
      : Screen(context, T_("passkey_use_title", "Sign in with this passkey")) {
    EnsureBurnerCss();
    page_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*page_, 2);
    read_->OnRetry([this] {
      if (passkey_) passkey_->Act([](const Passkey& passkey) { passkey.refresh(); });
    });
    column().AddBlock(*read_);
    auto* card = page_->AddGroup();
    account_ = Gtk::make_managed<Row>();
    account_->ShowWhole();
    card->Add(*account_);
    body_ = page_->AddNote({});
    connect_ = page_->AddNote(
        T_("passkey_use_connect", "Connect a web browser first, so that Burner can answer there."));
    browsers_ = Gtk::make_managed<Row>(T_("browsers_title", "Web browsers"));
    browsers_->SetGo();
    browsers_->OnPress([this] { this->context().open({place::kBrowsers}); });
    browsersCard_ = page_->AddGroup();
    browsersCard_->Add(*browsers_);
    open_ = MakeButton(ButtonKind::Primary, {{}, [this] {
                                               if (!url_.empty()) ext_launch::OpenUri(url_);
                                             }});
    SetFoot(open_);
  }

  void Connect() {
    passkey_ = &Hold<Passkey, PasskeySnapshot>(
        [entry = route().argument](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openPasskeyUseViewController(api, entry);
        },
        [this](const PasskeySnapshot* snapshot) { Draw(snapshot); });
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const PasskeySnapshot* snapshot) {
    const bool content = snapshot && snapshot->read && snapshot->read->state == "content";
    ReadWords words;
    words.empty = T_("burner_category_secret_unavailable", "Nothing to show.");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    read_->Show(ViewOf(snapshot ? snapshot->read : std::nullopt, words));
    url_ = content ? snapshot->url : std::string();
    open_->set_visible(content);
    if (!content) return;
    const std::string site = AddressText(snapshot->site);
    account_->SetTitle(site);
    account_->SetNote(AddressText(snapshot->username));
    body_->set_text(Format(T_("passkey_use_body",
                              "Open {} and start signing in. When the page asks for a passkey, "
                              "choose the one from Burner and unlock this computer."),
                           site));
    const bool connects = !snapshot->ready && snapshot->can_connect;
    connect_->set_visible(connects);
    browsersCard_->set_visible(connects);
    open_->set_label(Format(T_("passkey_use_open", "Open {}"), site));
  }

 private:
  ControllerHolder<Passkey, PasskeySnapshot>* passkey_ = nullptr;
  std::string url_;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  Row* account_ = nullptr;
  Gtk::Label* body_ = nullptr;
  Gtk::Label* connect_ = nullptr;
  Row* browsers_ = nullptr;
  Group* browsersCard_ = nullptr;
  Gtk::Button* open_ = nullptr;
};

}  // namespace

Screen* MakePasskey(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<PasskeyScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewPasskey(const ScreenContext& context, const std::string& passkey) {
  auto* screen = Gtk::make_managed<PasskeyScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<PasskeySnapshot>(passkey);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
