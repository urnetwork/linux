// SPDX-License-Identifier: MPL-2.0
#include "sidecar/ShellFrame.hpp"

#include <langinfo.h>

#include <algorithm>
#include <set>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "UrMotion.hpp"
#include "sidecar/Areas.hpp"
#include "sidecar/Following.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/Screen.hpp"
#include "sidecar/storage/EnclaveCard.hpp"

namespace urnw::sidecar {
namespace {

namespace shipped = urnw::kit;

constexpr int kRestIcon = 48;
constexpr const char* kRest = "rest";     // nothing chosen beside a list
constexpr const char* kAppPages = "app";  // today's pages, in Account

std::string RouteName(const Route& route) {
  return IsAppPage(route.screen) ? route.screen : route.screen + "/" + route.argument;
}

// "Not available right now": a screen this app does not have.
class NoScreen : public Screen {
 public:
  NoScreen(const ScreenContext& context, const Glib::ustring& title) : Screen(context, title) {
    ShowsWithoutSidecar();
    auto* message = MakeNote(T_("sidecar_state_unavailable", "Not available right now"));
    column().AddBlock(*message);
  }
};

// What the bar over a page of today's calls it: the words of its row, for one that does
// not begin with its own name.
const char* NameOver(const std::string& tag) {
  if (tag == "network") return T_("network", "Network");
  if (tag == "settings") return T_("settings", "Settings");
  if (tag == "developer") return T_("developer", "Developer");
  return "";
}

// The pages with a way back of their own at the start of their header: the bar
// would put a second one over it.
bool HasOwnWayBack(const std::string& tag) {
  return tag == "referrals" || tag == "sessions" || tag == "api_keys";
}

}  // namespace

// One line over every section, with the one thing to do about it. It takes no room
// without words, and nobody can dismiss it.
class ShellFrame::ShellLine : public Gtk::Box {
 public:
  explicit ShellLine(std::function<void()> act) : Gtk::Box(Gtk::Orientation::HORIZONTAL, 12) {
    add_css_class("ur-sc-migration");
    words_.add_css_class("ur-sc-detail");
    words_.set_xalign(0);
    words_.set_wrap(true);
    words_.set_hexpand(true);
    append(words_);
    act_ = MakeButton(ButtonKind::Text, {{}, std::move(act)});
    act_->set_valign(Gtk::Align::CENTER);
    append(*act_);
    set_visible(false);
  }

  // Said aloud where `isNews`.
  void Show(const std::string& words, const char* act, bool isNews) {
    words_.set_text(words);
    act_->set_label(act ? act : "");
    act_->set_visible(act != nullptr);
    set_visible(!words.empty());
    if (isNews && !words.empty()) Announce(*this, words);
  }

 private:
  Gtk::Label words_;
  Gtk::Button* act_ = nullptr;
};

// The network needs a newer version than this one (owner decision 1264): it stands until
// the app is updated, and closes nothing, so what still works stays in reach.
class ShellFrame::UpdateLine : public ShellLine {
 public:
  using ShellLine::ShellLine;

  void Show(bool required) {
    if (required == required_) return;
    required_ = required;
    ShellLine::Show(required ? T_("sidecar_update_required",
                                  "This network needs a newer version of URnetwork")
                             : "",
                    T_("update", "Update"), true);
  }

 private:
  bool required_ = false;
};

// The network has as many devices connected as its plan allows, so this computer isn't:
// how many of how many, and what helps. It goes by itself once there is room.
class ShellFrame::LimitLine : public ShellLine {
 public:
  LimitLine() : ShellLine([] {}) {}

  void Show(const std::string& words) {
    if (words == shown_) return;
    // the numbers move without a word
    ShellLine::Show(words, nullptr, shown_.empty());
    shown_ = words;
  }

 private:
  std::string shown_;
};

// ST1: one line over every section while something waits outside the network's
// store.
class ShellFrame::MigrationLine : public ShellLine {
 public:
  // `open` gets the sdk's name of the screen to open.
  explicit MigrationLine(std::function<void(const std::string&)> open)
      : ShellLine([this, open = std::move(open)] { open(screen_); }) {}

  void Show(const MigrationBar& bar) {
    screen_ = bar.screen;
    // its numbers move many times in a move; only another kind of news is said
    const bool opens = bar.kind == "plan_end";
    ShellLine::Show(Line(bar),
                    opens                ? ActionTitle("open")
                    : bar.action.empty() ? nullptr
                                         : ActionTitle(bar.action),
                    std::exchange(kind_, bar.kind) != bar.kind);
  }

 private:
  static std::string Line(const MigrationBar& bar) {
    const std::string size = InSentence(StoredSize(bar.byteCount));
    const std::string holder = InSentence(bar.holderName);
    const std::string destination = InSentence(bar.destinationName);
    if (bar.kind == "waiting")
      return Format(TN_("migration_bar_waiting", "{0} repo, {1} on {2} isn’t on {3} yet",
                        "{0} repos, {1} on {2} aren’t on {3} yet", bar.repoCount),
                    bar.repoCount, size, holder, destination);
    if (bar.kind == "outside")
      return Format(T_("migration_bar_outside", "{} isn’t in your network’s current store yet"),
                    size);
    if (bar.kind == "moving") {
      return Format(T_("migration_bar_moving", "Moving to {0}: {1} of {2}"), destination,
                    InSentence(StoredSize(bar.movedByteCount)), size);
    }
    if (bar.kind == "skipped") {
      std::string names;
      for (const std::string& name : bar.skippedRepoNames) {
        names += (names.empty() ? "" : ", ") + InSentence(name);
      }
      return Format(T_("migration_bar_skipped", "{0} is still only on {1}"), names, holder);
    }
    if (bar.kind == "countdown")
      return Format(T_("migration_bar_countdown", "Storage on {0} ends {1}"), holder,
                    InSentence(InDaysText(bar.daysLeft)));
    if (bar.kind == "plan_end") return bar.text;
    if (bar.kind == "ends")
      return Format(T_("migration_bar_ends", "Your network’s storage ends {}"),
                    InSentence(InDaysText(bar.daysLeft)));
    return {};
  }

  static const char* ActionTitle(const std::string& action) {
    if (action == "open") return T_("migration_bar_open", "Open");
    if (action == "review") return T_("migration_bar_review", "Review");
    return T_("migration_bar_move", "Move");
  }

  std::string screen_;
  std::string kind_ = "none";
};

// What is lost with this device alone, over Storage, and over Burner where a recovery code
// helps. It goes once something else could bring the person back.
class ShellFrame::WarningLine : public ShellLine {
 public:
  explicit WarningLine(std::function<void(const Route&)> open)
      : ShellLine([this, open = std::move(open)] { open(to_); }) {}

  void Show(const std::string& warning) {
    if (warning == shown_) return;
    shown_ = warning;
    if (warning == "only_device") {
      to_ = Route{"recovery_code"};
      ShellLine::Show(T_("only_device_hosted",
                         "If you lose this device, you can’t use Burner and Bot on this account "
                         "again. Create a recovery code."),
                      T_("migration_bar_open", "Open"), true);
    } else if (warning == "only_enclave") {
      // a code doesn't help there, and another device does
      to_ = Route{"other_devices"};
      ShellLine::Show(T_("only_device_enclave",
                         "Your storage is in an enclave that only this device can unlock. If you "
                         "lose this device, everything in it can be lost, and a recovery code "
                         "doesn’t help. Add a second device."),
                      T_("migration_bar_open", "Open"), true);
    } else {
      ShellLine::Show(warning == "only_store"
                          ? T_("only_device_store_computer",
                               "If you lose this computer, its mail and sessions are lost.")
                          : "",
                      nullptr, true);
    }
  }

 private:
  std::string shown_;
  Route to_;
};

// A line for each app or extension on this computer that keeps the account's sign-in where
// other programs read it. It goes by itself once that is repaired.
class ShellFrame::SignInLines : public Gtk::Box {
 public:
  explicit SignInLines(std::function<void()> check)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 0), check_(std::move(check)) {
    set_visible(false);
  }

  void Show(const std::vector<ReadableSignIn>& found) {
    set_visible(!found.empty());
    if (found == shown_) return;
    const bool isNews = found.size() > shown_.size();
    shown_ = found;
    while (auto* child = get_first_child()) remove(*child);
    for (const ReadableSignIn& each : found) {
      const std::string words = Words(each);
      if (words.empty()) continue;
      auto* line = Gtk::make_managed<ShellLine>(check_);
      append(*line);
      line->Show(words, T_("readable_sign_in_check", "Check again"), isNews);
    }
  }

 private:
  static std::string Words(const ReadableSignIn& found) {
    if (found.kind == urnet::SidecarDaemonReadableSignInApp) {
      return T_("readable_sign_in_app",
                "A URnetwork app on this computer keeps your account’s sign-in where other "
                "programs can read it. Update it and open it once while online, or remove it.");
    }
    if (found.kind != urnet::SidecarDaemonReadableSignInExtension) return {};
    const std::string browser =
        found.browser.empty() ? std::string(T_("readable_sign_in_browser", "a browser"))
                              : InSentence(found.browser);
    if (found.off) {
      return Format(T_("readable_sign_in_extension_off",
                       "The URnetwork extension in {} is turned off, so it hasn’t erased your "
                       "account’s sign-in, which other programs can read. Turn it on, or remove "
                       "it."),
                    browser);
    }
    if (found.cleanVersion.empty()) {
      return Format(T_("readable_sign_in_extension",
                       "The URnetwork extension in {} keeps your account’s sign-in where other "
                       "programs can read it. Update it and restart the browser, or remove it."),
                    browser);
    }
    return Format(T_("readable_sign_in_extension_version",
                     "The URnetwork extension in {0} keeps your account’s sign-in where other "
                     "programs can read it. Update it to version {1} or later and restart the "
                     "browser, or remove it."),
                  browser, InSentence(found.cleanVersion));
  }

  const std::function<void()> check_;
  std::vector<ReadableSignIn> shown_;
};

// The network's storage is in a cloud computer that restarted, or has to leave it by a day.
// Everything that reads the storage waits for it, so it is said wherever the person is, and
// Storage has the button.
class ShellFrame::EnclaveLine : public ShellLine {
 public:
  EnclaveLine(Host& host, std::function<void()> open)
      : ShellLine(std::move(open)),
        following_(
            host,
            [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
              return sidecar.openStorageEnclaveViewController(api);
            },
            [this](const urnet::SidecarStorageEnclaveSnapshot* enclave) {
              words_ = enclave ? storage::EnclaveText(*enclave) : std::string();
              Draw();
            }) {}

  void SetSaid(bool said) {
    if (std::exchange(said_, said) != said) Draw();
  }

 private:
  void Draw() {
    const std::string words = said_ ? words_ : std::string();
    if (words == shown_) return;
    shown_ = words;
    // a page that says it itself was left: that is no news
    const bool isNews = !words.empty() && std::exchange(told_, words) != words;
    ShellLine::Show(words, T_("migration_bar_open", "Open"), isNews);
  }

  bool said_ = true;
  std::string words_;
  std::string shown_;
  std::string told_;
  Following<urnet::SidecarStorageEnclaveViewController, urnet::SidecarStorageEnclaveSnapshot>
      following_;
};

ShellFrame::ShellFrame(Host& host, Areas areas, std::function<void(const Route&)> onAppPage,
                       std::function<void(int)> foldAppPages, std::function<void()> update)
    : host_(host),
      areas_(std::move(areas)),
      onAppPage_(std::move(onAppPage)),
      foldAppPages_(std::move(foldAppPages)),
      sideTabs_([this](Section section) {
        navigator_.Select(section);
        Show();
      }),
      footTabs_([this](Section section) {
        navigator_.Select(section);
        Show();
      }) {
  ReadsFromRight() = gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL;
  // the digits of the person's locale, where they are Arabic or Persian ones
  const std::string zero = nl_langinfo(_NL_CTYPE_OUTDIGIT0_MB);
  OwnZero() = ReadsFromRight() && (zero == "\u0660" || zero == "\u06F0") ? zero : "";
  sideTabs_.set_vexpand(true);
  footTabs_.SetForm(SectionBar::Bottom);

  update_ = std::make_unique<UpdateLine>(std::move(update));
  content_.append(*update_);
  limit_ = std::make_unique<LimitLine>();
  content_.append(*limit_);
  migration_ = std::make_unique<MigrationLine>([this](const std::string& screen) {
    if (const auto route = RouteOfScreen(screen)) Follow(Section::Account, {*route});
  });
  content_.append(*migration_);
  enclave_ = std::make_unique<EnclaveLine>(
      host_, [this] { Follow(Section::Account, {Route{"ST3"}}); });
  content_.append(*enclave_);
  signIns_ = std::make_unique<SignInLines>([this] { host_.CheckReadableSignIns(); });
  content_.append(*signIns_);
  warning_ = std::make_unique<WarningLine>(
      [this](const Route& route) { Follow(Section::Account, {route}); });
  content_.append(*warning_);
  sections_.set_hhomogeneous(false);
  sections_.set_transition_type(Gtk::StackTransitionType::CROSSFADE);
  sections_.set_transition_duration(motion::kBaseMs);  // as today's pages swap
  sections_.set_vexpand(true);
  sections_.set_hexpand(true);
  content_.append(sections_);
  for (const SectionInfo& info : kSections) MakePlace(info);
  // a dialog over whatever is open
  if (const auto asks = areas_.FindPart("private_input"))
    content_.append(*asks(content_, ContextFor({})));

  // most of today's pages have no way back of their own: the rail was it
  appBar_.add_css_class("ur-sc-bar");
  appBar_.append(*MakeIconButton("go-previous-symbolic", T_("back", "Back"), [this] { Back(); }));
  SetAsPageName(appName_);
  appBar_.append(appName_);
  appPages_.append(appBar_);
  appStack_.set_hhomogeneous(false);
  appStack_.set_transition_type(Gtk::StackTransitionType::CROSSFADE);
  appStack_.set_transition_duration(motion::kBaseMs);
  appStack_.set_vexpand(true);
  // one of them wider than the window scrolls sideways, rather than hold it that wide
  auto* room = Gtk::make_managed<Gtk::ScrolledWindow>();
  room->set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::NEVER);
  room->set_child(appStack_);
  appPages_.append(*room);
  PlaceOf(Section::Account).screens->add(appPages_, kAppPages);

  // back from a screen opened over another; the split view itself goes back from
  // the first of them to its list
  auto keys = Gtk::EventControllerKey::create();
  keys->signal_key_pressed().connect(
      [this](guint key, guint, Gdk::ModifierType state) {
        const bool alt = (state & Gdk::ModifierType::ALT_MASK) == Gdk::ModifierType::ALT_MASK;
        if (key != GDK_KEY_Escape && !(alt && key == GDK_KEY_Left)) return false;
        Screen* screen = ScreenInSight();
        if (screen && screen->GoBack()) return true;
        if (!navigator_.Current().canGoBack) return false;
        Back();
        return true;
      },
      false);
  content_.add_controller(keys);
  auto mouse = Gtk::GestureClick::create();
  mouse->set_button(8);  // the mouse's back button
  mouse->signal_pressed().connect([this](int, double, double) {
    Screen* screen = ScreenInSight();
    if (!screen || !screen->GoBack()) Back();
  });
  content_.add_controller(mouse);

  if (const auto settings = Gtk::Settings::get_default()) {
    // the window lays itself out again, as for another width
    textConnection_ = settings->property_gtk_xft_dpi().signal_changed().connect(
        [this] { ApplyBreakpoint(windowDip_); });
  }
  stateConnection_ = host_.signal_state().connect(sigc::mem_fun(*this, &ShellFrame::ShowState));
  // a page that comes by itself waits for the window to be in sight
  content_.signal_map().connect(sigc::mem_fun(*this, &ShellFrame::ShowState));
  ShowState();
  for (const Areas::Follower& make : areas_.followers()) {
    followers_.push_back(make(host_, notices_));
  }
}

ShellFrame::~ShellFrame() {
  over_.reset();
  followers_.clear();
  stateConnection_.disconnect();
  textConnection_.disconnect();
  dropping_.disconnect();
  // the widgets go one by one, and none of it is the person's
  for (Place& place : places_) {
    if (place.split) place.split->onBack = place.split->onRefit = {};
  }
}

void ShellFrame::MakePlace(const SectionInfo& info) {
  Place& place = PlaceOf(info.section);
  place.section = info.section;
  place.screens = Gtk::make_managed<Gtk::Stack>();
  place.screens->set_hhomogeneous(false);
  place.screens->set_vhomogeneous(false);
  place.screens->set_transition_type(Gtk::StackTransitionType::CROSSFADE);
  place.screens->set_transition_duration(motion::kBaseMs);
  place.screens->set_vexpand(true);
  if (!info.listDetail) {
    sections_.add(*place.screens, info.id);
    return;
  }
  // nothing is open: the tab's own icon, and no words
  auto* rest = Gtk::make_managed<Gtk::Box>();
  Gtk::Widget* icon = MakeSectionIcon(info.section, kRestIcon);
  icon->add_css_class("ur-label-faint");
  urnw::kit::MarkDecorative(*icon);
  icon->set_halign(Gtk::Align::CENTER);
  icon->set_valign(Gtk::Align::CENTER);
  icon->set_hexpand(true);
  rest->append(*icon);
  place.screens->add(*rest, kRest);

  place.split = std::make_unique<ListBesidePage>(T_(info.title.key, info.title.english),
                                                 *place.screens);
  place.split->onBack = [this] { Back(); };
  // one in another section is fitted when that shows
  place.split->onRefit = [this, section = info.section] {
    if (navigator_.section() == section) Show();
  };
  sections_.add(place.split->widget(), info.id);
}

Gtk::Stack& ShellFrame::PlaceForAppPage(const std::string& tag) {
  return tag == "connect" ? *PlaceOf(Section::Connect).screens : appStack_;
}

// ---- screens -----------------------------------------------------------------------

ScreenContext ShellFrame::ContextFor(const Route& route) {
  return {host_, notices_, route,
          [this, route](Route next) { OpenFrom(route, std::move(next)); },
          [this](Section section, std::vector<Route> routes) { Follow(section, std::move(routes)); },
          [this] { Back(); }};
}

// Bring this device's files in: the page comes by itself where the sdk says so, over whatever
// is on show, and the person is there again once they close it. That it came is the sdk's to
// remember, by its page's own controller.
void ShellFrame::OpenStorageJoin() {
  auto* window = dynamic_cast<Gtk::Window*>(content_.get_root());
  if (!window || over_) return;
  const std::weak_ptr<bool> alive = alive_;
  over_ = std::make_unique<ScreenWindow>(
      *window, host_, areas_, T_("storage_join_title", "Bring this device’s files in"),
      Route{"storage_join"},
      [this, alive](Section section, std::vector<Route> routes) {
        host_.loops().main([this, alive, section, routes = std::move(routes)] {
          if (alive.expired()) return;
          over_.reset();
          Follow(section, routes);
        });
      });
  // after the press that closed it
  over_->signal_hide().connect([this, alive] {
    host_.loops().main([this, alive] {
      if (!alive.expired() && over_ && !over_->get_visible()) over_.reset();
    });
  });
  over_->present();
}

Screen* ShellFrame::MakeScreen(const Route& route) {
  const Areas::Factory* make = areas_.Find(route.screen);
  const ScreenContext context = ContextFor(route);
  if (make) return (*make)(context);
  const SectionInfo& info = InfoOf(navigator_.section());
  return Gtk::make_managed<NoScreen>(
      context, route.screen == info.first ? T_(info.title.key, info.title.english) : "");
}

void ShellFrame::ShowIn(Place& place, const Route& route) {
  if (IsAppPage(route.screen) && place.section == Section::Account) {
    if (appStack_.get_child_by_name(route.screen)) appStack_.set_visible_child(route.screen);
    place.screens->set_visible_child(kAppPages);
    return;
  }
  const std::string name = RouteName(route);
  if (!place.screens->get_child_by_name(name)) {
    if (IsAppPage(route.screen)) return;  // connect, before its page was taken
    place.screens->add(*MakeScreen(route), name);
  }
  place.screens->set_visible_child(name);
}

void ShellFrame::SetCanGoBack(Place& place, const Route& route, bool can) {
  if (IsAppPage(route.screen) && place.section == Section::Account) {
    appBar_.set_visible(can && !HasOwnWayBack(route.screen));
    const Glib::ustring name = NameOver(route.screen);
    appName_.set_text(name);
    appName_.set_visible(!name.empty());
  } else if (auto* screen = dynamic_cast<Screen*>(PageOf(place, route))) {
    screen->SetCanGoBack(can);
  }
}

Screen* ShellFrame::ScreenInSight() {
  return dynamic_cast<Screen*>(PlaceOf(navigator_.section()).screens->get_visible_child());
}

Gtk::Widget* ShellFrame::PageOf(Place& place, const Route& route) {
  return IsAppPage(route.screen) && place.section == Section::Account
             ? appStack_.get_child_by_name(route.screen)
             : place.screens->get_child_by_name(RouteName(route));
}

PageRooms ShellFrame::RoomsOf(const Place& place) const {
  const int bar = layout_.bar == SectionBar::Bottom
                      ? 0
                      : MeasureOf(sideTabs_, Gtk::Orientation::HORIZONTAL, -1, true);
  PageRooms rooms;
  rooms.alone = windowDip_ - bar;
  if (place.split && layout_.twoPanes) rooms.beside = rooms.alone - place.split->ListWidth();
  return rooms;
}

PageForm ShellFrame::FitIn(Place& place, const Route& route) {
  Gtk::Widget* page = PageOf(place, route);
  if (!page) return {layout_.twoPanes, false};
  return place.split->Fit(route, *page, RoomsOf(place),
                          IsAppPage(route.screen) ? foldAppPages_ : std::function<void(int)>());
}

// Ends the screens the person left. The one on show stays: it may still be sliding
// out.
void ShellFrame::DropClosed(Place& place) {
  std::set<std::string> open = {kRest, kAppPages, RouteName({InfoOf(place.section).first})};
  for (const Route& route : navigator_.screens(place.section)) open.insert(RouteName(route));
  std::vector<Gtk::Widget*> closed;
  for (auto* child = place.screens->get_first_child(); child; child = child->get_next_sibling()) {
    if (child == place.screens->get_visible_child() || child->get_child_visible()) continue;
    if (open.count(place.screens->get_page(*child)->get_name()) == 0) closed.push_back(child);
  }
  for (Gtk::Widget* child : closed) place.screens->remove(*child);
}

// ---- moving about -------------------------------------------------------------------

void ShellFrame::OpenFrom(const Route& from, Route route) {
  if (IsAppPage(route.screen) && navigator_.section() != Section::Account) {
    OpenAppPage(route.screen);
    return;
  }
  if (from.screen == InfoOf(navigator_.section()).first) {
    navigator_.OpenFromFirst(std::move(route));
  } else {
    navigator_.Open(std::move(route));
  }
  Show();
}

void ShellFrame::OpenAppPage(const std::string& tag) {
  if (!IsAppPage(tag)) return;
  navigator_.FollowAppPage(tag);
  Show();
}

void ShellFrame::Follow(Section section, std::vector<Route> routes) {
  navigator_.Follow(section, std::move(routes));
  Show();
}

bool ShellFrame::HasScreen(const Route& route) const {
  return IsAppPage(route.screen) || areas_.Find(route.screen);
}

void ShellFrame::Land(const std::string& link) {
  host_.Land(link, [this, alive = std::weak_ptr<bool>(alive_)](const Landing& landing) {
    if (alive.expired()) return;
    std::vector<Route> routes;
    for (const std::string& screen : landing.screens) {
      if (auto route = RouteOfScreen(screen)) routes.push_back(std::move(*route));
    }
    Follow(SectionById(landing.tab).value_or(navigator_.section()), std::move(routes));
  });
}

void ShellFrame::Back() {
  navigator_.Back();
  Show();
}

void ShellFrame::ApplyBreakpoint(int windowDip) {
  windowDip_ = windowDip;
  const ShellLayout layout = ShellLayoutFor(windowDip, TextScale());
  const bool foot = layout.bar == SectionBar::Bottom;
  sideTabs_.set_visible(!foot);
  footTabs_.set_visible(foot);
  (foot ? footTabs_ : sideTabs_).SetForm(layout.bar);
  layout_ = layout;
  Show();
}

void ShellFrame::Show() {
  navigator_.SetTwoPanes(layout_.twoPanes);
  Panes panes = navigator_.Current();
  const SectionInfo& info = InfoOf(panes.section);
  Place& place = PlaceOf(panes.section);
  sideTabs_.Select(panes.section);
  footTabs_.Select(panes.section);

  if (!place.split) {
    foldAppPages_(FoldDip(RoomsOf(place).alone));
    const Route shown = panes.detail.value_or(Route{info.first});
    ShowIn(place, shown);
    SetCanGoBack(place, shown, panes.canGoBack);
  } else {
    if (!place.first) {
      place.first = MakeScreen({info.first});
      place.split->SetList(*place.first);
    }
    place.first->OnOpened(navigator_.screens(panes.section));
    ListBesidePage::Form form =
        layout_.twoPanes ? ListBesidePage::Form::Beside : ListBesidePage::Form::OneAtATime;
    if (panes.detail) {
      ShowIn(place, *panes.detail);
      const PageForm fits = FitIn(place, *panes.detail);
      if (!fits.beside && layout_.twoPanes) {
        navigator_.SetTwoPanes(false);
        panes = navigator_.Current();
        form = ListBesidePage::Form::PageAlone;
      }
      SetCanGoBack(place, *panes.detail, panes.canGoBack);
    } else if (layout_.twoPanes) {
      place.screens->set_visible_child(kRest);
    }
    place.split->Show(form, panes.detail.has_value(),
                      navigator_.screens(panes.section).size() <= 1);
  }
  sections_.set_visible_child(info.id);

  // once the crossfade or the slide is over
  dropping_.disconnect();
  dropping_ = Glib::signal_timeout().connect(
      [this] {
        for (Place& each : places_) DropClosed(each);
        return false;
      },
      2 * motion::kBaseMs);

  const Route inSight = panes.detail.value_or(place.split ? Route{} : Route{info.first});
  inSight_ = inSight.screen;
  firstOfBurner_ = panes.section == Section::Burner && panes.showsFirst;
  ShowOfPage();
  const Route appPage = IsAppPage(inSight.screen) ? inSight : Route{};
  if (appPage == appPage_) return;
  appPage_ = appPage;
  onAppPage_(appPage);
}

// The lines that not every page has.
void ShellFrame::ShowOfPage() {
  const std::string& warning = host_.state().warning;
  warning_->Show(WarnsOver(warning, inSight_, firstOfBurner_) ? warning : std::string());
  enclave_->SetSaid(SaysEnclaveOver(inSight_));
}

void ShellFrame::ShowState() {
  const ShellState& state = host_.state();
  sideTabs_.Show(state.badges, state.working, state.needing);
  footTabs_.Show(state.badges, state.working, state.needing);
  update_->Show(state.updateRequired);
  signIns_->Show(state.readableSignIns);
  limit_->Show(state.deviceLimit);
  migration_->Show(state.bar);
  ShowOfPage();
  unlock_.Follow();
  if (state.opensStorageJoin && content_.get_mapped()) OpenStorageJoin();
}

#ifdef UR_DEVELOPER_SHELL
bool ShellFrame::ShowPreview(const std::string& name) {
  const Areas::Preview* preview = areas_.FindPreview(name);
  if (!preview) {
    g_warning("no preview is called sidecar.%s", name.c_str());
    return false;
  }
  host_.ShowPreview(preview->state);
  Place& place = PlaceOf(preview->section);
  const SectionInfo& info = InfoOf(preview->section);
  if (preview->first) {
    Screen* first = preview->first(ContextFor({info.first}));
    if (place.split) {
      place.first = first;
      place.split->SetList(*first);
    } else {
      place.screens->add(*first, RouteName({info.first}));
    }
  }
  if (!preview->detail && !preview->path.empty()) {
    // the app's own page, opened from the list
    Follow(preview->section, preview->path);
    return true;
  }
  std::vector<Route> routes;
  if (preview->detail) {
    routes = preview->path;
    if (routes.empty()) routes.push_back({"preview", name});
    place.screens->add(*preview->detail(ContextFor(routes.back())), RouteName(routes.back()));
  }
  Follow(preview->section, std::move(routes));
  // once the preview has opened its sheets
  Glib::signal_timeout().connect_once(
      [this, alive = std::weak_ptr<bool>(alive_)] {
        if (!alive.expired()) ReportFonts({&sections_, &sideTabs_, &footTabs_});
      },
      500);
  return true;
}
#endif

}  // namespace urnw::sidecar
