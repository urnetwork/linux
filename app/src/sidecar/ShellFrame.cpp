// SPDX-License-Identifier: MPL-2.0
#include "sidecar/ShellFrame.hpp"

#include <algorithm>
#include <set>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "UrMotion.hpp"
#include "sidecar/Areas.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Screen.hpp"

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

}  // namespace

// ST1: one line over every section while something waits outside the network's
// store, and the one thing to do about it. It takes no room without, and nobody
// can dismiss it.
class ShellFrame::MigrationLine : public Gtk::Box {
 public:
  // `open` gets the sdk's name of the screen to open.
  explicit MigrationLine(std::function<void(const std::string&)> open)
      : Gtk::Box(Gtk::Orientation::HORIZONTAL, 12) {
    add_css_class("ur-sc-migration");
    words_.add_css_class("ur-sc-detail");
    words_.set_xalign(0);
    words_.set_wrap(true);
    words_.set_hexpand(true);
    append(words_);
    act_ = MakeButton(ButtonKind::Text, {{}, [this, open = std::move(open)] { open(screen_); }});
    act_->set_valign(Gtk::Align::CENTER);
    append(*act_);
    set_visible(false);
  }

  void Show(const MigrationBar& bar) {
    words_.set_text(Line(bar));
    act_->set_label(ActionTitle(bar.action));
    act_->set_visible(!bar.action.empty());
    screen_ = bar.screen;
    set_visible(!words_.get_text().empty());
    // its numbers move many times in a move; only another kind of news is said
    if (kind_ != bar.kind) Announce(*this, words_.get_text());
    kind_ = bar.kind;
  }

 private:
  static std::string Line(const MigrationBar& bar) {
    const std::string size = InSentence(StoredSize(bar.byteCount));
    const std::string holder = InSentence(bar.holderName);
    const std::string destination = InSentence(bar.destinationName);
    if (bar.kind == "waiting") {
      // a store that names no repo or holder still knows how much
      if (bar.repoCount == 0 || holder.empty() || destination.empty()) {
        return Format(
            T_("migration_bar_outside", "{} isn't in your network's current store yet"), size);
      }
      return Format(TN_("migration_bar_waiting", "{0} repo, {1} on {2} isn't on {3} yet",
                        "{0} repos, {1} on {2} aren't on {3} yet", bar.repoCount),
                    bar.repoCount, size, holder, destination);
    }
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
    if (bar.kind == "countdown") {
      return Format(T_("migration_bar_countdown", "Storage on {0} ends {1}"), holder,
                    InSentence(LocalDate(bar.endsAtMillis / 1000)));
    }
    return {};
  }

  static const char* ActionTitle(const std::string& action) {
    if (action == "open") return T_("migration_bar_open", "Open");
    if (action == "review") return T_("migration_bar_review", "Review");
    return T_("migration_bar_move", "Move");
  }

  Gtk::Label words_;
  Gtk::Button* act_ = nullptr;
  std::string screen_;
  std::string kind_ = "none";
};

ShellFrame::ShellFrame(Host& host, Areas areas, std::function<void(const Route&)> onAppPage)
    : host_(host),
      areas_(std::move(areas)),
      onAppPage_(std::move(onAppPage)),
      sideTabs_([this](Section section) {
        navigator_.Select(section);
        Show();
      }),
      footTabs_([this](Section section) {
        navigator_.Select(section);
        Show();
      }) {
  ReadsFromRight() = gtk_widget_get_default_direction() == GTK_TEXT_DIR_RTL;
  sideTabs_.set_vexpand(true);
  footTabs_.SetForm(SectionBar::Bottom);

  migration_ = std::make_unique<MigrationLine>([this](const std::string& screen) {
    if (const auto route = RouteOfScreen(screen)) Follow(Section::Account, {*route});
  });
  content_.append(*migration_);
  sections_.set_hhomogeneous(false);
  sections_.set_transition_type(Gtk::StackTransitionType::CROSSFADE);
  sections_.set_transition_duration(motion::kBaseMs);  // as today's pages swap
  sections_.set_vexpand(true);
  sections_.set_hexpand(true);
  content_.append(sections_);
  for (const SectionInfo& info : kSections) MakePlace(info);

  // today's pages have no way back of their own: the rail was it
  appBar_.add_css_class("ur-sc-bar");
  appBar_.append(*MakeIconButton("go-previous-symbolic", T_("back", "Back"), [this] { Back(); }));
  appPages_.append(appBar_);
  appStack_.set_hhomogeneous(false);
  appStack_.set_transition_type(Gtk::StackTransitionType::CROSSFADE);
  appStack_.set_transition_duration(motion::kBaseMs);
  appStack_.set_vexpand(true);
  // one of them wider than its room scrolls sideways, rather than hold the window
  // too wide to close the list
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
        [this] { onAppPage_(appPage_); });
  }
  stateConnection_ = host_.signal_state().connect(sigc::mem_fun(*this, &ShellFrame::ShowState));
  ShowState();
}

ShellFrame::~ShellFrame() {
  stateConnection_.disconnect();
  textConnection_.disconnect();
  dropping_.disconnect();
  showing_ = true;  // the widgets go one by one, and none of it is the person's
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

  const char* title = T_(info.title.key, info.title.english);
  place.list = adw_navigation_page_new(gtk_box_new(GTK_ORIENTATION_VERTICAL, 0), title);
  place.detail = adw_navigation_page_new(place.screens->Gtk::Widget::gobj(), title);
  place.split = ADW_NAVIGATION_SPLIT_VIEW(adw_navigation_split_view_new());
  adw_navigation_split_view_set_sidebar(place.split, place.list);
  adw_navigation_split_view_set_content(place.split, place.detail);
  adw_navigation_split_view_set_min_sidebar_width(place.split, kListDip);
  adw_navigation_split_view_set_max_sidebar_width(place.split, kListDip);
  gtk_widget_add_css_class(GTK_WIDGET(place.split), "ur-sc-split");
  g_signal_connect(place.split, "notify::show-content",
                   G_CALLBACK(+[](AdwNavigationSplitView* split, GParamSpec*, gpointer data) {
                     auto& frame = *static_cast<ShellFrame*>(data);
                     // the view's own back: its gesture, its keys
                     if (!frame.showing_ && !adw_navigation_split_view_get_show_content(split)) {
                       frame.Back();
                     }
                   }),
                   this);
  sections_.add(*Glib::wrap(GTK_WIDGET(place.split)), info.id);
}

Gtk::Stack& ShellFrame::PlaceForAppPage(const std::string& tag) {
  return tag == "connect" ? *PlaceOf(Section::Connect).screens : appStack_;
}

// ---- screens -----------------------------------------------------------------------

ScreenContext ShellFrame::ContextFor(const Route& route) {
  return {host_, route, [this, route](Route next) { OpenFrom(route, std::move(next)); },
          [this](Section section, std::vector<Route> routes) { Follow(section, std::move(routes)); },
          [this] { Back(); }};
}

Screen* ShellFrame::MakeScreen(const Route& route) {
  const Areas::Factory* make = areas_.Find(route.screen);
  const ScreenContext context = ContextFor(route);
  if (make) return (*make)(context);
  const SectionInfo& info = InfoOf(navigator_.section());
  return Gtk::make_managed<NoScreen>(
      context, route.screen == info.first ? T_(info.title.key, info.title.english) : "");
}

void ShellFrame::ShowIn(Place& place, const Route& route, bool canGoBack) {
  if (IsAppPage(route.screen) && place.section == Section::Account) {
    appBar_.set_visible(canGoBack);
    if (appStack_.get_child_by_name(route.screen)) appStack_.set_visible_child(route.screen);
    place.screens->set_visible_child(kAppPages);
    return;
  }
  const std::string name = RouteName(route);
  if (!place.screens->get_child_by_name(name)) {
    if (IsAppPage(route.screen)) return;  // connect, before its page was taken
    place.screens->add(*MakeScreen(route), name);
  }
  if (auto* screen = dynamic_cast<Screen*>(place.screens->get_child_by_name(name))) {
    screen->SetCanGoBack(canGoBack);
  }
  place.screens->set_visible_child(name);
}

Screen* ShellFrame::ScreenInSight() {
  return dynamic_cast<Screen*>(PlaceOf(navigator_.section()).screens->get_visible_child());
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
  navigator_.SetTwoPanes(layout.twoPanes);
  Show();
}

int ShellFrame::AppPageDip() const {
  const Panes panes = navigator_.Current();
  return PageFoldDip(windowDip_, panes.section == Section::Account && panes.showsFirst,
                     TextScale());
}

void ShellFrame::Show() {
  const Panes panes = navigator_.Current();
  const SectionInfo& info = InfoOf(panes.section);
  Place& place = PlaceOf(panes.section);
  sideTabs_.Select(panes.section);
  footTabs_.Select(panes.section);

  showing_ = true;
  if (!place.split) {
    ShowIn(place, panes.detail.value_or(Route{info.first}), panes.canGoBack);
  } else {
    if (!place.first) {
      place.first = MakeScreen({info.first});
      adw_navigation_page_set_child(place.list, place.first->Gtk::Widget::gobj());
    }
    place.first->OnOpened(navigator_.screens(panes.section));
    if (panes.detail) {
      ShowIn(place, *panes.detail, panes.canGoBack);
    } else if (layout_.twoPanes) {
      place.screens->set_visible_child(kRest);
    }
    adw_navigation_split_view_set_collapsed(place.split, layout_.twoPanes ? FALSE : TRUE);
    adw_navigation_split_view_set_show_content(place.split, panes.showsFirst ? FALSE : TRUE);
    // deeper, back is to the screen before, which only Navigator knows
    adw_navigation_page_set_can_pop(place.detail,
                                    navigator_.screens(panes.section).size() <= 1 ? TRUE : FALSE);
  }
  sections_.set_visible_child(info.id);
  showing_ = false;

  // once the crossfade or the slide is over
  dropping_.disconnect();
  dropping_ = Glib::signal_timeout().connect(
      [this] {
        for (Place& each : places_) DropClosed(each);
        return false;
      },
      2 * motion::kBaseMs);

  const Route inSight = panes.detail.value_or(place.split ? Route{} : Route{info.first});
  const Route appPage = IsAppPage(inSight.screen) ? inSight : Route{};
  if (appPage == appPage_) return;
  appPage_ = appPage;
  onAppPage_(appPage);
}

void ShellFrame::ShowState() {
  const ShellState& state = host_.state();
  sideTabs_.SetBadges(state.badges);
  footTabs_.SetBadges(state.badges);
  migration_->Show(state.bar);
}

#ifdef UR_DEVELOPER_SHELL
bool ShellFrame::ShowPreview(const std::string& name) {
  const Areas::Preview* preview = areas_.FindPreview(name);
  if (!preview) return false;
  host_.ShowPreview(preview->state);
  Place& place = PlaceOf(preview->section);
  const SectionInfo& info = InfoOf(preview->section);
  if (preview->first && place.split) {
    place.first = preview->first(ContextFor({info.first}));
    adw_navigation_page_set_child(place.list, place.first->Gtk::Widget::gobj());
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
