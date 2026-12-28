// SPDX-License-Identifier: MPL-2.0
#include "sidecar/Screen.hpp"

#include <adwaita.h>

#include <utility>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Measure.hpp"
#include "sidecar/MoreBelow.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/StateWords.hpp"
#include "sidecar/Unlock.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/storage/Storage.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {
namespace {

namespace shipped = urnw::kit;

// a line of text stays readable, and a row's end stays near its start
constexpr int kReadableWidth = 720;
constexpr int kFootMargin = 16;  // .ur-sc-foot
constexpr int kPageEnd = 36;     // under a page's last line: its card's edge and the margin

}  // namespace

// ---- the column --------------------------------------------------------------------

Zone LocalZone() {
  GDateTime* now = g_date_time_new_now_local();
  const Zone zone{g_time_zone_get_identifier(g_date_time_get_timezone(now)),
                  static_cast<int>(g_date_time_get_utc_offset(now) / G_TIME_SPAN_SECOND)};
  g_date_time_unref(now);
  return zone;
}

Column::Column() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
  set_margin_start(16);
  set_margin_end(16);
  set_margin_top(16);
}

void Column::SetUnder(int margin) {
  under_ = margin;
  Space();
}

Gtk::Label* Column::AddTitle(const Glib::ustring& title) {
  auto* label = MakeSectionTitle(title);
  Add(Block::Title, *label);
  return label;
}

Group* Column::AddGroup() {
  auto* group = Gtk::make_managed<Group>();
  Add(Block::Card, *group);
  return group;
}

Gtk::Label* Column::AddNote(const Glib::ustring& text) {
  auto* label = MakeNote(text);
  Add(Block::Note, *label);
  return label;
}

void Column::Add(Block block, Gtk::Widget& widget) {
  // a column in this one stands at its edges
  if (dynamic_cast<Column*>(&widget)) {
    widget.set_margin_start(0);
    widget.set_margin_end(0);
  }
  blocks_.emplace_back(block, &widget);
  append(widget);
  widget.property_visible().signal_changed().connect(sigc::mem_fun(*this, &Column::Space));
  Space();
}

void Column::Clear() {
  blocks_.clear();
  while (auto* child = get_first_child()) remove(*child);
}

void Column::Space() {
  std::optional<Block> previous;
  for (const auto& [block, widget] : blocks_) {
    if (!widget->get_visible()) continue;
    widget->set_margin_top(GapBefore(previous, block));
    previous = block;
  }
  set_margin_bottom(previous ? under_ : 0);
}

// ---- the screen --------------------------------------------------------------------

Screen::Screen(const ScreenContext& context, const Glib::ustring& title)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0), context_(context), page_(body_) {
  MakeBar(bar_, back_, title_);
  back_->set_visible(false);
  bar_.append(actionSlot_);
  bar_.append(menuSlot_);
  list_.append(bar_);
  SetTitle(title);

  // as wide as the page under it
  auto* hostClamp = ADW_CLAMP(adw_clamp_new());
  adw_clamp_set_maximum_size(hostClamp, kReadableWidth - 2 * kFootMargin);
  adw_clamp_set_tightening_threshold(hostClamp, kReadableWidth - 2 * kFootMargin);
  hostCard_ = Gtk::make_managed<MessageCard>();
  hostCard_->set_margin_top(16);
  auto* over = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  over->append(*hostCard_);
  over->append(unlockSlot_);
  over->append(passwordSlot_);
  adw_clamp_set_child(hostClamp, over->Gtk::Widget::gobj());
  auto* hostSlot = Glib::wrap(GTK_WIDGET(hostClamp));
  hostSlot->set_margin_start(kFootMargin);
  hostSlot->set_margin_end(kFootMargin);
  list_.append(*hostSlot);

  for (Gtk::Stack* body : {&body_, &innerBody_}) {
    body->set_hhomogeneous(false);
    body->set_vhomogeneous(false);
    body->set_vexpand(true);
  }
  MakePage(first_);
  body_.add(*first_.cover);
  page_.set_vexpand(true);
  list_.append(page_);

  foot_.add_css_class("ur-sc-foot");
  foot_.set_visible(false);
  // as wide as the page over it
  auto* footClamp = ADW_CLAMP(adw_clamp_new());
  adw_clamp_set_maximum_size(footClamp, kReadableWidth - 2 * kFootMargin);
  adw_clamp_set_tightening_threshold(footClamp, kReadableWidth - 2 * kFootMargin);
  adw_clamp_set_child(footClamp, footSlot_.Gtk::Widget::gobj());
  foot_.append(*Glib::wrap(GTK_WIDGET(footClamp)));
  footWarning_.add_css_class("ur-sc-warned");
  footWarning_.set_xalign(0);
  footWarning_.set_wrap(true);
  footWarning_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  footWarning_.set_lines(3);
  footWarning_.set_ellipsize(Pango::EllipsizeMode::END);
  footWarning_.set_margin_bottom(kFootMargin / 2);
  footWarning_.set_visible(false);
  list_.append(foot_);

  MakeBar(innerBar_, innerBack_, innerTitle_);
  detail_.append(innerBar_);
  detail_.append(innerBody_);
  panes_.onForm = [this](ListAndDetail::Form form) { OnForm(form); };
  append(panes_);

  connections_.push_back(
      context_.host.signal_state().connect(sigc::mem_fun(*this, &Screen::ShowHostState)));
  connections_.push_back(context_.host.signal_sidecar().connect([this] {
    for (const auto& held : held_) held->Attach(context_.host.attached());
    ShowHostState();
  }));
  ShowHostState();
}

void Screen::AsksPassword(bool asks) {
  passwordSlot_.set_visible(asks);
  if (!asks || passwordSlot_.get_first_child() || !context_.host.window().passwordBanner) return;
  Gtk::Widget* banner = context_.host.window().passwordBanner();
  banner->set_margin_top(16);
  passwordSlot_.append(*banner);
}

bool Screen::CanAskPassword() const {
  const auto& can = context_.host.window().passwordWindow;
  return !can || can();
}

void Screen::PasswordRefused(bool refused) {
  AsksPassword(refused);
  if (refused && !passwordRefused_) CanAskPassword();
  passwordRefused_ = refused;
}

Screen::~Screen() {
  g_clear_weak_pointer(&openedFrom_);
  for (sigc::connection& connection : connections_) connection.disconnect();
  footShown_.disconnect();
  held_.clear();
}

Gtk::ScrolledWindow* Screen::MakeScroller(Column& column) {
  auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller->set_vexpand(true);
  auto* clamp = ADW_CLAMP(adw_clamp_new());
  adw_clamp_set_maximum_size(clamp, kReadableWidth);
  adw_clamp_set_tightening_threshold(clamp, kReadableWidth);
  adw_clamp_set_child(clamp, column.Gtk::Widget::gobj());
  scroller->set_child(*Glib::wrap(GTK_WIDGET(clamp)));
  return scroller;
}

void SetAsPageName(Gtk::Label& title) {
  g_object_set(title.gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_HEADING, nullptr);
  title.add_css_class("ur-sc-title");
  title.set_xalign(0);
  title.set_hexpand(true);
  title.set_ellipsize(Pango::EllipsizeMode::END);
}

void Screen::ShowTitleWhole(bool whole) {
  innerTitle_.set_wrap(whole);
  innerTitle_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  innerTitle_.set_ellipsize(whole ? Pango::EllipsizeMode::NONE : Pango::EllipsizeMode::END);
}

// The page's name, after what leads back.
void Screen::MakeBar(Gtk::Box& bar, Gtk::Button*& back, Gtk::Label& title) {
  bar.add_css_class("ur-sc-bar");
  back = MakeIconButton("go-previous-symbolic", T_("back", "Back"), [this] {
    if (GoBack()) return;
    // its own copy: going back may end this screen
    const auto leave = context_.back;
    if (leave) leave();
  });
  bar.append(*back);
  SetAsPageName(title);
  bar.append(title);
}

void Screen::SetTitle(const Glib::ustring& title) { title_.set_text(title); }

void Screen::SetTitleWidget(Gtk::Widget* widget) {
  if (titleWidget_ == widget) return;
  if (titleWidget_) bar_.remove(*titleWidget_);
  titleWidget_ = widget;
  title_.set_visible(!widget);
  if (!widget) return;
  widget->set_hexpand(true);
  bar_.insert_child_after(*widget, title_);
}

void Screen::SetCanGoBack(bool can) {
  canGoBack_ = can;
  ShowPanes();
  OnCanGoBack(can);
}

// Without a sidecar the first page says why, and what was open says nothing.
void Screen::ShowPanes() {
  const bool open = static_cast<bool>(closeInner_);
  panes_.SetOpen(open && (!needsSidecar_ || context_.host.attached().sidecar));
  back_->set_visible(!isListBeside_ && (canGoBack_ || open || stepBack_));
}

void Screen::OnForm(ListAndDetail::Form form) {
  form_ = form;
  // beside the list, the list's own Back is the one
  innerBack_->set_visible(form != ListAndDetail::Form::Beside);
  if (beside_) beside_->SetListBeside(form == ListAndDetail::Form::Beside);
  if (form != ListAndDetail::Form::Detail) return;
  // the keyboard was in the list, which is out of sight now
  GtkRoot* root = gtk_widget_get_root(GTK_WIDGET(gobj()));
  GtkWidget* focus = root ? gtk_root_get_focus(root) : nullptr;
  if (focus ? gtk_widget_is_ancestor(focus, GTK_WIDGET(list_.gobj())) : openedFrom_ != nullptr) {
    detail_.child_focus(Gtk::DirectionType::TAB_FORWARD);
  }
}

void Screen::SetStepBack(std::function<void()> back) {
  const bool same = static_cast<bool>(stepBack_) == static_cast<bool>(back);
  stepBack_ = std::move(back);
  if (!same) ShowPanes();
}

void Screen::ShowTop() {
  auto* scroller =
      dynamic_cast<Gtk::ScrolledWindow*>(column_.get_ancestor(Gtk::ScrolledWindow::get_type()));
  if (scroller) scroller->get_vadjustment()->set_value(0);
}

bool Screen::GoBack() {
  if (!closeInner_ && !stepBack_) return false;
  // its own copy: what it asks may close the page at once
  const auto back = closeInner_ ? closeInner_ : stepBack_;
  back();
  return true;
}

void Screen::MoveParts(Gtk::Box& bar, Gtk::Box& side) {
  const auto move = [](Gtk::Widget& part, Gtk::Box& to) {
    if (auto* from = dynamic_cast<Gtk::Box*>(part.get_parent())) from->remove(part);
    to.append(part);
  };
  move(actionSlot_, bar);
  move(menuSlot_, bar);
  move(foot_, side);
}

// Where what the page asks for is cut, "More below" lies over the last lines in view, on
// the page's own ground, and takes no height.
void Screen::MakePage(ReadPage& page) {
  page.scroller = MakeScroller(page.words);
  page.cover = Gtk::make_managed<Gtk::Overlay>();
  page.cover->set_child(*page.scroller);
  page.cover->set_vexpand(true);
  const auto place = page.scroller->get_vadjustment();
  page.more = MakeMoreBelow([this, &page, place] {
    place->set_value(RequestEnd(page) + kPageEnd - place->get_page_size());
  });
  page.more->add_css_class("on-page");
  page.more->set_visible(false);
  page.cover->add_overlay(*page.more);
  connections_.push_back(page.cover->signal_get_child_position().connect(
      [&page](Gtk::Widget* child, Gdk::Rectangle& at) {
        double left = 0, top = 0;
        if (child != page.more || !page.words.translate_coordinates(*page.cover, 0, 0, left, top))
          return false;
        const int wide = page.words.get_width();
        const int high = page.cover->get_height();
        const int line = MeasureOf(*page.more, Gtk::Orientation::VERTICAL, wide, true);
        // no line over it is cut in part
        const int from = std::max(
            static_cast<int>(WholeLinesTo(page.words, *page.cover, std::max(high - line, 0))), 0);
        at = Gdk::Rectangle(static_cast<int>(left), from, wide, high - from);
        return true;
      },
      false));
  connections_.push_back(
      place->signal_changed().connect(sigc::mem_fun(*this, &Screen::MeasureAfterLayout)));
  connections_.push_back(place->signal_value_changed().connect([this, &page] {
    if (page.more->get_visible()) page.cover->queue_allocate();
    MeasureAfterLayout();
  }));
  connections_.push_back(
      page.scroller->signal_map().connect(sigc::mem_fun(*this, &Screen::MeasureAfterLayout)));
}

void Screen::OpenInner(const std::string& key, const Glib::ustring& title,
                       std::function<void()> back, Gtk::Widget* page) {
  const bool opens = !closeInner_;
  const bool another = opens || innerKey_ != key;
  innerKey_ = key;
  innerTitle_.set_text(title);
  closeInner_ = std::move(back);
  if (!page) {
    if (!open_.cover) {
      MakePage(open_);
      innerBody_.add(*open_.cover);
    }
    if (another) open_.scroller->get_vadjustment()->set_value(0);
    page = open_.cover;
  } else if (page->get_parent() != &innerBody_) {
    page->set_vexpand(true);
    innerBody_.add(*page);
  }
  innerBody_.set_visible_child(*page);
  if (another) {
    // the row that it was opened from: beside the list each one after it too
    GtkRoot* root = gtk_widget_get_root(GTK_WIDGET(gobj()));
    GtkWidget* focus = root ? gtk_root_get_focus(root) : nullptr;
    if (opens || (focus && gtk_widget_is_ancestor(focus, GTK_WIDGET(list_.gobj()))))
      g_set_weak_pointer(&openedFrom_, focus);
  }
  if (opens) {
    innerBar_.set_visible(!beside_);
    if (!beside_) MoveParts(innerBar_, detail_);
    ShowPanes();
  }
  if (!another) return;
  OnInner();
  Announce(*this, title);
}

void Screen::OpenBeside(const std::string& key, const Glib::ustring& name, Screen& page,
                        std::function<void()> back) {
  // one at a time: the one before it was asked for its end
  if (beside_ && beside_ != &page) innerBody_.remove(*beside_);
  beside_ = &page;
  page.SetListBeside(isInnerBeside());
  OpenInner(key, name, std::move(back), &page);
}

void Screen::SetListBeside(bool beside) {
  isListBeside_ = beside;
  ShowHostState();
}

void Screen::CloseInner() {
  if (!closeInner_) return;
  GtkRoot* root = gtk_widget_get_root(GTK_WIDGET(gobj()));
  GtkWidget* focus = root ? gtk_root_get_focus(root) : nullptr;
  const bool inside = focus && gtk_widget_is_ancestor(focus, GTK_WIDGET(detail_.gobj()));
  closeInner_ = nullptr;
  innerKey_.clear();
  MoveParts(bar_, list_);
  ShowPanes();
  if (Screen* page = std::exchange(beside_, nullptr)) innerBody_.remove(*page);
  OnInner();
  // the row it was opened from, where it is still there
  if (inside && openedFrom_ && gtk_widget_is_ancestor(openedFrom_, GTK_WIDGET(list_.gobj()))) {
    gtk_widget_grab_focus(openedFrom_);
  }
}

void Screen::SetBarAction(Gtk::Widget* action) {
  while (auto* child = actionSlot_.get_first_child()) actionSlot_.remove(*child);
  if (action) actionSlot_.append(*action);
}

void Screen::SetMenu(const std::vector<Action>& actions) {
  while (auto* child = menuSlot_.get_first_child()) menuSlot_.remove(*child);
  if (!actions.empty()) menuSlot_.append(*MakeMenuButton(actions));
}

// The bar goes with what stands in it: an empty one is a line and a strip.
void Screen::SetFoot(Gtk::Widget* foot) {
  footShown_.disconnect();
  while (auto* child = footSlot_.get_first_child()) footSlot_.remove(*child);
  if (foot) {
    footSlot_.append(footWarning_);
    footSlot_.append(*foot);
    footShown_ = foot->property_visible().signal_changed().connect(
        [this, foot] { foot_.set_visible(foot->get_visible()); });
  }
  foot_.set_visible(foot && foot->get_visible());
}

void Screen::SetFootWarning(const Glib::ustring& text) {
  if (footWarning_.get_text() == text) return;
  footWarning_.set_text(text);
  footWarning_.set_visible(false);
  MeasureAfterLayout();
}

void Screen::SetFootRequest(const std::string& request) {
  if (request == asked_) return;
  // another in the place of the last is read from its top
  const ReadPage& page = ReadNow();
  if (page.scroller && !asked_.empty() && !request.empty())
    page.scroller->get_vadjustment()->set_value(0);
  asked_ = request;
  request_.Show(request);
  for (const ReadPage* each : {&first_, &open_}) {
    if (each->more) each->more->set_visible(false);
  }
  MeasureAfterLayout();
}

// The page is measured once this frame has laid it out and drawn it. Before that its
// size is of what it said before, and while it is laid out nothing may change a size.
void Screen::MeasureAfterLayout() {
  const ReadPage& page = ReadNow();
  if (page.scroller) measuring_.Once(*page.scroller, [this] { Measure(); });
}

// How far down the last line of the request ends, not the space under it.
double Screen::RequestEnd(const ReadPage& page) const {
  const auto place = page.scroller->get_vadjustment();
  graphene_rect_t bounds;
  if (afterRequest_ && afterRequest_->get_mapped() &&
      gtk_widget_compute_bounds(afterRequest_->gobj(), GTK_WIDGET(page.scroller->gobj()),
                                &bounds)) {
    return place->get_value() + bounds.origin.y - kGapSection;
  }
  return place->get_upper() - kPageEnd;
}

void Screen::Measure() {
  // another page may have opened since
  const ReadPage& page = ReadNow();
  if (!page.scroller || !page.scroller->get_mapped()) return;
  // a page mostly asks nothing and warns of nothing
  if (asked_.empty() && footWarning_.get_text().empty()) return;
  const auto place = page.scroller->get_vadjustment();
  const bool scrolls = place->get_page_size() < place->get_upper() - place->get_lower();
  const bool wasSeen = request_.isSeen(), waited = request_.isWaiting();
  request_.LaidOut(place->get_value() + place->get_page_size(), RequestEnd(page));
  footWarning_.set_visible(scrolls && !footWarning_.get_text().empty());
  const bool isMore = !asked_.empty() && request_.isMore();
  // the arrow keys go on from where it was
  if (!isMore && page.more->has_focus()) page.scroller->grab_focus();
  page.more->set_visible(isMore);
  if (request_.isSeen() != wasSeen || request_.isWaiting() != waited) OnRequestSeen();
}

void Screen::SetBody(Gtk::Widget& body) {
  body.set_vexpand(true);
  body_.add(body);
  body_.set_visible_child(body);
}

void Screen::ShowBody(Gtk::Widget* body) {
  if (!body) {
    body_.set_visible_child(*body_.get_first_child());
  } else if (body->get_parent()) {
    body_.set_visible_child(*body);
  } else {
    SetBody(*body);
  }
}

void Screen::ShowsWithoutSidecar() {
  needsSidecar_ = false;
  ShowHostState();
}

void Screen::SetOutside(OutsideForm outside) {
  outside_ = outside;
  ShowHostState();
}

void Screen::ShowHostState() {
  ShowPanes();
  const ShellState& state = context_.host.state();
  const Words words = WordsForState(state.state, state.reason, state.action, state.inApp);
  const Glib::ustring line = T_(words.key, words.english);
  const bool attached = context_.host.attached().sidecar != nullptr;
  // Over content only what stands in the way of all of it. A controller says for
  // its own read when it is old or offline, and nothing is said twice.
  const bool outside = attached && IsOutsideNetwork(state.state);
  const bool inPlace = outside && needsSidecar_ && outside_ == OutsideForm::InPlace;
  const bool said =
      state.state == "online" || state.state == "offline" || state.state == "starting" ||
      inPlace || (outside && outside_ == OutsideForm::Unsaid);
  std::optional<Action> action;
  if (const auto act = WordsForAction(state.action)) {
    action = Action{T_(act->key, act->english), [this, id = state.action] { ActOnHost(id); }};
  } else if (state.reason == "keystore_lost") {
    // what opens them, or starting new
    action = Action{T_("continue_txt", "Continue"), [this] { context_.open({account::kLostKeys}); }};
  } else if (state.state == "set_up" && state.reason.empty()) {
    action = Action{T_("set_up_action", "Set up"), [this] { context_.open({account::kSetUp}); }};
  } else if (state.state == "waiting" && state.reason != "removed") {
    // the restore, or the number to compare and the recovery code
    const char* way = IsRestore(state.reason) ? account::kRestore : account::kWaiting;
    action = Action{T_("continue_txt", "Continue"), [this, way] { context_.open({way}); }};
  }
  // locked keys have a card of their own, over content and where there is none
  const bool locked = IsKeysLocked(state.reason, state.action);
  ShowUnlock(needsSidecar_ && locked && !isListBeside_);
  // and beside its list the list says it for both
  const bool over = needsSidecar_ && attached && !said && !locked && !isListBeside_;
  hostCard_->Show(over ? line : Glib::ustring(), over ? action : std::nullopt);
  if (!needsSidecar_ || (attached && !inPlace)) {
    if (context_.host.needsAccountSignIn() && urnet::sidecarPageAsksAccountSignIn(route().screen)) {
      page_.ShowMessage(
          Glib::ustring(T_("account_sign_in_title", "Sign in to your account")) + "\n" +
              T_("account_sign_in_body",
                 "Sign in again to see or change your account. This device stays connected, and "
                 "you stay signed in to your account until you close the app."),
          Action{T_("sign_in", "Sign in"), [this] { context_.host.SignInToAccount(); }});
      return;
    }
    page_.Show(ReadView{ReadBody::Content, {}, false, Staleness::None, 0});
  } else if (locked) {
    page_.ShowMessage(isListBeside_ ? line : Glib::ustring());
  } else if (const auto busy = WordsForBusy(state.busy, state.inApp)) {
    page_.ShowMessage(T_(busy->key, busy->english), std::nullopt);
  } else if (state.state == "starting") {
    page_.Show(ReadView{});
  } else {
    Glib::ustring sentence = line;
    if (!state.actionLimit.empty()) {
      sentence += Glib::ustring("\n") + state.actionLimit;
    } else if (const auto error = WordsForActionError(state.actionError, state.inApp)) {
      sentence += Glib::ustring("\n") + T_(error->key, error->english);
    }
    if (state.actionError == "team_unpaid") {
      // the plan's own page: unlike the Team's, it opens while this computer isn't set up
      page_.ShowMessage(sentence,
                        Action{T_("team_plan_buy", "Buy the Team plan"),
                               [this] { context_.open({account::kTeamPlan}); }},
                        action);
      return;
    }
    // out of the network and still keeping its storage, which may be the only copy: the way
    // to it, beside whatever else helps
    std::optional<Action> kept;
    if (state.signedOutStorage) {
      kept = Action{T_("account_storage", "Storage"),
                       [this] { context_.open({storage::kSignedOutStorage}); }};
    }
    page_.ShowMessage(sentence, action ? action : kept, action ? kept : std::nullopt);
  }
}

void Screen::ShowUnlock(bool shown) {
  if (!shown && !unlock_) return;
  if (!unlock_) {
    unlock_ = Gtk::make_managed<UnlockCard>(context_.host);
    unlock_->set_margin_top(16);
    unlockSlot_.append(*unlock_);
  }
  unlock_->Show(context_.host.state(), shown);
}

void Screen::ActOnHost(const std::string& action) {
  Host& host = context_.host;
  if (action == "retry") {
    host.Retry();
  } else if (action == "pair") {
    host.Pair();
  } else if (action == "restart") {
    Confirm(*this,
            {T_("ur_restart_title", "Restart ur?"),
             T_("ur_restart_text", "Whatever ur has open on this computer will end."),
             T_("ur_restart", "Restart ur")},
            [&host] { host.Restart(); });
  }
}

}  // namespace urnw::sidecar
