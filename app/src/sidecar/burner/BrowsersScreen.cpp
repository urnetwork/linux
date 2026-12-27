// Web browsers: which of them may ask Burner for a login on this computer, and the question
// before one does. The sdk holds who asks, who is in and what may be done
// (sidecar_browsers_view_controller.go). A browser says its own name.
// SPDX-License-Identifier: MPL-2.0
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/Following.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Notices.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using Controller = urnet::SidecarBrowsersViewController;
using Snapshot = urnet::SidecarBrowsersSnapshot;
using Browser = urnet::SidecarBrowser;

std::string Name(const Browser& browser) { return SanitizeExternalDisplayText(browser.name); }

Controller OpenBrowsers(const urnet::Sidecar& sidecar, const urnet::Api& api) {
  return sidecar.openBrowsersViewController(api);
}

// ---- the page ----

class BrowsersScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit BrowsersScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("browsers_title", "Web browsers")) {
    column().AddNote(T_("browsers_explain",
                        "URnetwork’s browser extension fills in passwords, codes, passkeys and new "
                        "addresses from Burner. Each one asks you to unlock this computer."));
    column().AddCard(sandbox_);
    column().AddBlock(read_);
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddCard(browsers_);
    none_ = column().AddNote(T_("browsers_none",
                                "No browser is connected. Get the extension, then press Connect "
                                "Burner in it."));
    storesTitle_ = column().AddTitle(T_("browsers_extension", "Get the extension"));
    column().AddCard(stores_);
    Open(OpenBrowsers);
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const Snapshot now = snapshot ? *snapshot : Snapshot{};
    const bool sandbox = now.blocked == urnet::SidecarBrowsersBlockedSandbox;
    sandbox_.Show(sandbox ? T_("browsers_sandbox",
                               "Browsers can’t reach the Flatpak version of URnetwork. Use the "
                               "AppImage or your system’s package instead.")
                          : "");
    const ReadView view = ReadViewFor(snapshot, ReadWords{});
    read_.set_visible(!sandbox);
    if (!sandbox) read_.Show(view);
    const bool reads = !sandbox && now.read &&
                       (now.read->state == urnet::SidecarReadContent ||
                        now.read->state == urnet::SidecarReadEmpty);
    const std::vector<Browser> browsers =
        reads ? ValuesOf(now.browsers) : std::vector<Browser>{};
    std::vector<std::string> keys;
    for (const Browser& browser : browsers) keys.push_back(browser.id);
    browsers_.Show(keys, [&](Row& row, size_t at) {
      const Browser& browser = browsers[at];
      row.ShowWhole();
      row.SetTitle(Name(browser));
      row.SetNoteLines(-1);
      const std::string why = browser.task ? UnlockText(browser.task->error_id) : std::string();
      const std::string facts = JoinFacts(
          {Format(T_("browsers_connected", "Connected {}"),
                  InSentence(DateText(browser.paired_millis))),
           browser.used_millis == 0 ? std::string(T_("browsers_not_used", "Not used"))
                                    : Format(T_("browsers_used", "Last used {}"),
                                             InSentence(DateText(browser.used_millis)))});
      row.SetNote(why.empty() ? facts : facts + "\n" + why);
      row.SetAction({T_("disconnect", "Disconnect"),
                     [this, id = browser.id, name = Name(browser)] { AskDisconnect(id, name); },
                     false, browser.can_act});
      row.SetBusy(!browser.act.empty());
    });
    none_->set_visible(reads && browsers.empty());
    const auto stores =
        sandbox ? std::vector<urnet::SidecarBrowserStore>{} : ValuesOf(now.stores);
    std::vector<std::string> urls;
    for (const auto& store : stores) urls.push_back(store.url);
    storesTitle_->set_visible(!stores.empty());
    stores_.Show(urls, [&](Row& row, size_t at) {
      row.SetTitle(SanitizeExternalDisplayText(stores[at].name));
      row.SetGo();
      row.OnPress([url = stores[at].url] { ext_launch::OpenUri(url); });
    });
  }

 private:
  void AskDisconnect(const std::string& id, const std::string& name) {
    Confirm(*this,
            {Format(T_("browsers_disconnect_title", "Disconnect {}?"), InSentence(name)),
             T_("browsers_disconnect_body",
                "It can’t ask Burner for logins after that. What it filled in before stays on "
                "those sites."),
             T_("disconnect", "Disconnect"), true},
            [this, id] { Act([id](const Controller& c) { c.remove(id); }); });
  }

  sidecar::MessageCard sandbox_;
  HeadRead read_;
  KeyedGroup browsers_;
  Gtk::Label* none_ = nullptr;
  Gtk::Label* storesTitle_ = nullptr;
  KeyedGroup stores_;
};

// ---- the question, over whatever page is open ----

// Nothing is chosen from the start, and Enter allows nothing: the person compares the number
// with the one in the browser first.
class BrowserSheet : public LiveSheet {
 public:
  BrowserSheet(Gtk::Widget& over, const Browser& browser, std::function<void()> allow,
               std::function<void()> refuse)
      : LiveSheet(over,
                  Format(T_("browsers_ask_title", "Let {} use Burner?"), InSentence(Name(browser))),
                  refuse) {
    // left to right in every language, and never in other digits
    code_.set_text(browser.code);
    code_.set_direction(Gtk::TextDirection::LTR);
    code_.add_css_class("ur-sc-figure");
    code_.set_focusable(true);
    column().append(code_);
    column().append(*MakeNote(
        Format(T_("browsers_ask_body",
                  "Only allow it if you pressed Connect Burner, and the browser shows the number "
                  "{}. It can then ask for your logins, and each one asks you to unlock this "
                  "computer."),
               InSentence(browser.code))));
    column().append(why_);
    auto* foot = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    foot->set_homogeneous(true);
    refuse_ = MakeButton(ButtonKind::Secondary,
                         {T_("go_app_dont_allow", "Don’t allow"), [this] { close(); }});
    allow_ = MakeButton(ButtonKind::Secondary,
                        {T_("browsers_allow", "Allow"), std::move(allow)});
    for (Gtk::Button* button : {refuse_, allow_}) {
      button->set_hexpand(true);
      WrapButton(*button);
      foot->append(*button);
    }
    SetFoot(*foot);
  }

  void Show(const Browser& browser) {
    const bool runs = browser.task && browser.task->state == urnet::SidecarMailTaskRunning;
    refuse_->set_sensitive(browser.can_act && !runs);
    allow_->set_sensitive(browser.can_act && !runs);
    SetButtonBusy(*allow_, runs);
    SetHeld(runs);
    const std::string why = browser.task ? UnlockText(browser.task->error_id) : std::string();
    if (!why.empty() && why != why_.get_text().raw()) Announce(*this, why);
    why_.Show(why);
  }
  void Begin() {
    present();
    code_.grab_focus();
  }

 private:
  Gtk::Label code_;
  account::Why why_;
  Gtk::Button* refuse_ = nullptr;
  Gtk::Button* allow_ = nullptr;
};

class BrowserAsks {
 public:
  BrowserAsks(Host& host, Notices& notices)
      : notices_(notices),
        browsers_(host, OpenBrowsers, [this](const Snapshot* snapshot) { Show(snapshot); }) {}
  ~BrowserAsks() { Drop(); }

  BrowserAsks(const BrowserAsks&) = delete;
  BrowserAsks& operator=(const BrowserAsks&) = delete;

 private:
  static constexpr const char* kNotice = "browser-asks";

  static Gtk::Window* InFront() {
    for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
      if (window->is_active()) return window;
    }
    return nullptr;
  }

  void Show(const Snapshot* snapshot) {
    waiting_ = snapshot ? ValuesOf(snapshot->waiting) : std::vector<Browser>{};
    // one at a time: another one is another question
    if (waiting_.empty() || waiting_.front().id != id_) Drop();
    if (!waiting_.empty()) Ask();
  }

  void Ask() {
    const Browser& browser = waiting_.front();
    id_ = browser.id;
    if (!sheet_) {
      Gtk::Window* used = InFront();
      if (!used) {
        // the app isn't in front: the desktop says it, and a click leads to the page
        if (!std::exchange(told_, true))
          notices_.Post(kNotice,
                        Format(T_("browsers_ask_title", "Let {} use Burner?"),
                               InSentence(Name(browser))),
                        {}, Section::Burner, Route{place::kBrowsers});
        Wait();
        return;
      }
      StopWaiting();
      if (std::exchange(told_, false)) notices_.Withdraw(kNotice);
      sheet_ = std::make_unique<BrowserSheet>(
          *used, browser,
          [this, id = id_] { browsers_.Act([id](const Controller& c) { c.allow(id); }); },
          [this, id = id_] { browsers_.Act([id](const Controller& c) { c.refuse(id); }); });
      sheet_->Begin();
    }
    sheet_->Show(browser);
  }

  // It is asked as soon as one of the app's windows is in front.
  void Wait() {
    if (!waits_.empty()) return;
    const auto look = [this] {
      // not from inside the window's own change
      Glib::signal_idle().connect_once([this, alive = std::weak_ptr<bool>(alive_)] {
        if (!alive.expired() && !waiting_.empty() && !sheet_ && InFront()) Ask();
      });
    };
    for (Gtk::Window* window : Gtk::Window::list_toplevels())
      waits_.push_back(window->property_is_active().signal_changed().connect(look));
    if (const auto app = std::dynamic_pointer_cast<Gtk::Application>(
            Gio::Application::get_default()))
      waits_.push_back(app->signal_window_added().connect([this, look](Gtk::Window* window) {
        waits_.push_back(window->property_is_active().signal_changed().connect(look));
      }));
  }
  void StopWaiting() {
    for (sigc::connection& connection : waits_) connection.disconnect();
    waits_.clear();
  }

  void Drop() {
    StopWaiting();
    if (sheet_) sheet_->Finish();
    sheet_ = nullptr;
    if (std::exchange(told_, false)) notices_.Withdraw(kNotice);
    id_.clear();
  }

  Notices& notices_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::vector<Browser> waiting_;
  std::string id_;  // of the one that is asked about
  bool told_ = false;
  std::vector<sigc::connection> waits_;
  std::unique_ptr<BrowserSheet> sheet_;
  Following<Controller, Snapshot> browsers_;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot SampleBrowsers() {
  Snapshot sample;
  sample.version = 1;
  sample.read = SampleRead<urnet::SidecarReadState>("content");
  Browser used;
  used.id = "b1";
  used.name = "Firefox";
  used.paired_millis = used.used_millis = 1'766'000'000'000;
  used.can_act = true;
  Browser fresh = used;
  fresh.id = "b2";
  fresh.name = "Chromium";
  fresh.used_millis = 0;
  sample.browsers = std::vector<Browser>{used, fresh};
  urnet::SidecarBrowserStore store;
  store.name = "Firefox Add-ons";
  store.url = "https://extensions.example/one";
  sample.stores = std::vector<urnet::SidecarBrowserStore>{store};
  return sample;
}
#endif

}  // namespace

std::shared_ptr<void> FollowBrowsers(Host& host, Notices& notices) {
  return std::make_shared<BrowserAsks>(host, notices);
}

Screen* MakeBrowsers(const ScreenContext& context) {
  return Gtk::make_managed<BrowsersScreen>(context);
}

#ifdef UR_DEVELOPER_SHELL
void AddBrowserPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Burner, {}, MakesSample<BrowsersScreen>(sample)});
  };
  add("burner-browsers", SampleBrowsers());
  Snapshot none = SampleBrowsers();
  none.browsers.reset();
  add("burner-browsers-none", none);
  none.blocked = urnet::SidecarBrowsersBlockedSandbox;
  add("burner-browsers-sandbox", none);
}
#endif

}  // namespace urnw::sidecar::burner
