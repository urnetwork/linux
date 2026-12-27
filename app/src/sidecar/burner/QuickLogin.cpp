// SPDX-License-Identifier: MPL-2.0
#include "sidecar/burner/QuickLogin.hpp"

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

#include <gtkmm.h>

#include "I18n.hpp"
#include "UrTheme.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Screen.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "sidecar/burner/QuickLoginRules.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using Quick = urnet::SidecarQuickLoginViewController;
using QuickSnapshot = urnet::SidecarQuickLoginSnapshot;
using Login = urnet::SidecarQuickLogin;

constexpr int kWidth = 480;
constexpr int kListHeight = 360;
// for as long as the line that says it was copied is read
constexpr unsigned kCopiedMillis = 1600;

QuickLogin* current = nullptr;

void Wipe(std::string& text) {
  std::fill(text.begin(), text.end(), '\0');
  text.clear();
}

}  // namespace

// What Find a login put on the clipboard, until its time is over.
class QuickLogin::Clipboard {
 public:
  Clipboard() {
    // before GTK hands the clipboard to the desktop's own for after the app
    if (const auto app = Gio::Application::get_default()) {
      ending_ = app->signal_shutdown().connect([this] { Clear(); }, false);
    }
  }
  ~Clipboard() {
    ending_.disconnect();
    Clear();
  }

  // False where the clipboard refused it. `seconds`: 0 for as long as nothing else comes.
  bool Put(const std::string& text, bool secret, int64_t seconds) {
    Clear();
    GdkContentProvider* content = gdk_content_provider_new_typed(G_TYPE_STRING, text.c_str());
    if (secret) {
      // as CopyText's (KitControls.cpp)
      GBytes* hint = g_bytes_new_static("secret", 6);
      GdkContentProvider* parts[2] = {
          content, gdk_content_provider_new_for_bytes("x-kde-passwordManagerHint", hint)};
      g_bytes_unref(hint);
      content = gdk_content_provider_new_union(parts, 2);
    }
    const bool took = gdk_clipboard_set_content(Board(), content);
    if (took && seconds > 0) {
      content_ = content;
      over_ = Glib::signal_timeout().connect_seconds(
          [this] {
            Clear();
            return false;
          },
          static_cast<unsigned>(seconds));
    } else {
      g_object_unref(content);
    }
    return took;
  }

 private:
  static GdkClipboard* Board() { return gdk_display_get_clipboard(gdk_display_get_default()); }

  void Clear() {
    over_.disconnect();
    if (!content_) return;
    // what another copy put there since is the person's
    if (gdk_clipboard_get_content(Board()) == content_) gdk_clipboard_set_content(Board(), nullptr);
    g_object_unref(std::exchange(content_, nullptr));
  }

  GdkContentProvider* content_ = nullptr;
  sigc::connection over_;
  sigc::connection ending_;
};

class QuickLogin::Window : public Gtk::Window {
 public:
  Window(Host& host, Clipboard& clipboard)
      : host_(host),
        clipboard_(clipboard),
        holder_(host.loops(),
                [this](const std::shared_ptr<const QuickSnapshot>& snapshot) { Draw(snapshot); }) {
    EnsureBrandCss();
    EnsureKitCss();
    EnsureBurnerCss();
    add_css_class("ur-sc-sheet");
    set_title(T_("quick_login_title", "Find a login"));
    set_decorated(false);
    set_resizable(false);
    set_default_size(kWidth, -1);
    set_hide_on_close(true);

    root_.set_margin(16);
    search_ = MakeSearch(T_("burner_autofill_search", "Search logins"),
                         [this](const std::string& query) {
                           query_ = query;
                           chosen_ = 0;
                           holder_.Act([query](const Quick& quick) { quick.setQuery(query); });
                         });
    search_->signal_activate().connect([this] { Enter(); });
    search_->signal_stop_search().connect([this] { set_visible(false); });
    root_.append(*search_);

    line_.set_xalign(0);
    line_.set_wrap(true);
    line_.set_visible(false);
    g_object_set(line_.gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_STATUS, nullptr);
    root_.append(line_);

    rows_ = Gtk::make_managed<KeyedRows>();
    more_ = MakeNote(T_("quick_login_more", "There are more. Type another letter."));
    auto* list = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    list->append(*rows_);
    list->append(*more_);
    scroller_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    scroller_.set_propagate_natural_height(true);
    scroller_.set_max_content_height(kListHeight);
    scroller_.set_child(*list);
    read_ = Gtk::make_managed<ReadBox>(scroller_, 3);
    read_->OnRetry([this] { holder_.Act([](const Quick& quick) { quick.refresh(); }); });
    root_.append(*read_);
    set_child(root_);

    auto keys = Gtk::EventControllerKey::create();
    keys->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    keys->signal_key_pressed().connect(
        [this](guint key, guint, Gdk::ModifierType) {
          if (key == GDK_KEY_Escape) {
            set_visible(false);
            return true;
          }
          const int step = key == GDK_KEY_Down ? 1 : key == GDK_KEY_Up ? -1 : 0;
          // in a row's menu they are the menu's
          if (step == 0 || !IsTyping()) return false;
          chosen_ = quick::Step(chosen_, step, logins_.size());
          DrawRows();
          return true;
        },
        false);
    add_controller(keys);

    // the logins and what was typed are here only while the window is
    signal_hide().connect([this] {
      closing_.disconnect();
      holder_.Close();
      search_->set_text("");
      logins_.clear();
      rows_->Show({});
      Say({});
    });
    attached_ = host_.signal_sidecar().connect([this] {
      if (get_visible()) Attach();
    });
  }
  ~Window() override { attached_.disconnect(); }

  void Come(const std::string& token) {
    if (!get_visible()) {
      query_.clear();
      chosen_ = 0;
      Attach();
      Draw(nullptr);
    }
    if (!token.empty()) gtk_window_set_startup_id(GTK_WINDOW(gobj()), token.c_str());
    present();
    search_->grab_focus();
  }

 private:
  bool IsTyping() {
    auto* focus = get_focus();
    return focus && (focus == search_ || focus->is_ancestor(*search_));
  }

  void Attach() {
    const Attached attached = host_.attached();
    if (!attached.sidecar) {
      holder_.Close();
      Draw(nullptr);
      return;
    }
    holder_.Open([attached, query = query_] {
      Quick quick = attached.sidecar->openQuickLoginViewController(*attached.api);
      if (quick && !query.empty()) quick.setQuery(query);
      return quick;
    });
    holder_.SetShown(true);
  }

  void Say(const std::string& words) {
    line_.set_text(words);
    line_.set_visible(!words.empty());
  }

  void Draw(const std::shared_ptr<const QuickSnapshot>& snapshot) {
    if (!snapshot) {
      logins_.clear();
      // on its way, or no sidecar to ask
      if (host_.attached().sidecar) {
        urnet::SidecarReadState loading;
        loading.state = "loading";
        read_->Show(ViewOf(loading, {}));
      } else {
        read_->Show(ViewOf(std::nullopt, {}));
      }
      return;
    }
    snapshot_ = snapshot;
    logins_.clear();
    if (snapshot->logins) logins_.assign(snapshot->logins->begin(), snapshot->logins->end());
    chosen_ = std::min(chosen_, logins_.empty() ? size_t{0} : logins_.size() - 1);
    ReadWords words;
    words.empty = T_("quick_login_empty", "Burner has no logins.");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    read_->Show(ViewOf(snapshot->read, words));
    more_->set_visible(snapshot->more);
    lost_.Look(host_, {snapshot->task ? snapshot->task->error_id : std::string()},
               [this] { DrawTask(); });
    DrawRows();
    DrawTask();
  }

  void DrawTask() {
    if (!snapshot_ || closing_) return;
    const auto& task = snapshot_->task;
    const bool content = snapshot_->read && snapshot_->read->state == "content";
    if (task && task->state == urnet::SidecarMailTaskDone) {
      holder_.Act([this, main = host_.loops().main,
                   alive = std::weak_ptr<bool>(alive_)](const Quick& quick) {
        auto use = quick.takeUse();
        if (!use) return;
        main([this, alive, use = std::move(*use)]() mutable {
          if (!alive.expired()) Copied(use);
          Wipe(use.text);
        });
      });
      return;
    }
    if (task && task->state == urnet::SidecarMailTaskRefused) {
      const std::string why = UnlockText(task->error_id);
      Say(why.empty() ? std::string(T_("load_failed",
                                       "Couldn't load. Check your connection and try again."))
                      : why);
    } else if (content && logins_.empty()) {
      Say(T_("burner_autofill_search_none", "No login matches."));
    } else {
      Say({});
    }
  }

  void Copied(const urnet::SidecarQuickUse& use) {
    if (!get_visible()) return;
    if (!clipboard_.Put(use.text, use.secret, use.clear_seconds)) {
      Say(T_("something_went_wrong", "Something went wrong."));
      return;
    }
    Say(use.clear_seconds > 0
            ? Format(T_("quick_login_copied",
                        "Copied. It’s taken off the clipboard in {} seconds."),
                     CountText(use.clear_seconds))
            : std::string(T_("copied", "Copied!")));
    closing_ = Glib::signal_timeout().connect(
        [this] {
          set_visible(false);
          return false;
        },
        kCopiedMillis);
  }

  void DrawRows() {
    std::vector<KeyedRows::Item> items;
    const std::string busy = snapshot_ && snapshot_->task &&
                                     snapshot_->task->state == urnet::SidecarMailTaskRunning
                                 ? snapshot_->entry_id
                                 : std::string();
    for (size_t i = 0; i < logins_.size(); ++i) {
      const Login& login = logins_[i];
      const bool chosen = i == chosen_;
      const bool works = busy == login.entry_id;
      items.push_back(
          {login.entry_id,
           JoinParts({login.title, login.username, login.site,
                      std::string(login.has_password ? "p" : "") + (login.has_code ? "c" : "") +
                          (chosen ? "s" : "") + (works ? "b" : "")}),
           [this, login, chosen, works, i](Row& row) {
             row.SetTitle(TheirText(login.title));
             row.SetNote(JoinFacts(
                 {login.username == login.title ? std::string() : AddressText(login.username),
                  login.site == login.title ? std::string() : AddressText(login.site)}));
             row.SetSelected(chosen);
             row.SetBusy(works);
             if (!works) row.SetMenu(Uses(login));
             row.OnPress([this, i] {
               chosen_ = i;
               Enter();
             });
             if (chosen) Reveal(row);
           }});
    }
    rows_->Show(items);
  }

  // The chosen row stays in sight as Up and Down go through the list.
  void Reveal(Row& row) {
    // held until then: the next letter can take the row away first
    GtkWidget* const widget = GTK_WIDGET(g_object_ref(row.gobj()));
    Glib::signal_idle().connect_once([this, alive = std::weak_ptr<bool>(alive_), widget] {
      graphene_rect_t place;
      if (!alive.expired() && gtk_widget_is_ancestor(widget, GTK_WIDGET(rows_->gobj())) &&
          gtk_widget_compute_bounds(widget, GTK_WIDGET(rows_->gobj()), &place)) {
        scroller_.get_vadjustment()->clamp_page(place.origin.y,
                                                place.origin.y + place.size.height);
      }
      g_object_unref(widget);
    });
  }

  std::vector<Action> Uses(const Login& login) {
    std::vector<Action> uses;
    const auto add = [&](const char* what, const Glib::ustring& words) {
      uses.push_back({words, [this, key = login.entry_id, what = std::string(what)] {
                        Use(key, what);
                      }});
    };
    if (login.has_password) {
      add(urnet::SidecarMailSecretPassword, T_("quick_login_copy_password", "Copy password"));
    }
    if (!login.username.empty()) {
      add(urnet::SidecarQuickUserName, T_("quick_login_copy_name", "Copy user name"));
    }
    if (login.has_code) add(urnet::SidecarMailSecretCode, T_("burner_copy_code", "Copy code"));
    return uses;
  }

  void Enter() {
    if (chosen_ >= logins_.size()) return;
    const Login& login = logins_[chosen_];
    const quick::Copies what = quick::EnterCopies(login.has_password, login.has_code);
    Use(login.entry_id, what == quick::Copies::Password ? urnet::SidecarMailSecretPassword
                        : what == quick::Copies::Code   ? urnet::SidecarMailSecretCode
                                                        : urnet::SidecarQuickUserName);
  }

  void Use(const std::string& entry, const std::string& what) {
    closing_.disconnect();
    // a computer that can't ask for its password sets that up first, in the app's window
    if (what != urnet::SidecarQuickUserName && host_.window().passwordWindow &&
        !host_.window().passwordWindow()) {
      set_visible(false);
      return;
    }
    holder_.Act([entry, what](const Quick& quick) {
      quick.use(entry, what, urnet::SidecarQuickCopy);
    });
  }

  Host& host_;
  Clipboard& clipboard_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  ControllerHolder<Quick, QuickSnapshot> holder_;
  std::shared_ptr<const QuickSnapshot> snapshot_;
  std::vector<Login> logins_;
  std::string query_;
  size_t chosen_ = 0;
  LostNetwork lost_;
  Gtk::Box root_{Gtk::Orientation::VERTICAL, 12};
  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Label line_;
  Gtk::ScrolledWindow scroller_;
  ReadBox* read_ = nullptr;
  KeyedRows* rows_ = nullptr;
  Gtk::Label* more_ = nullptr;
  sigc::connection closing_;
  sigc::connection attached_;
};

QuickLogin::QuickLogin(Host& host)
    : host_(host),
      clipboard_(std::make_unique<Clipboard>()),
      shortcut_([this](const std::string& token) { Open(token); }) {
  current = this;
  signal_current().emit();
}

QuickLogin::~QuickLogin() {
  if (current == this) {
    current = nullptr;
    signal_current().emit();
  }
}

QuickLogin* QuickLogin::Current() { return current; }

sigc::signal<void()>& QuickLogin::signal_current() {
  static sigc::signal<void()> changed;
  return changed;
}

void QuickLogin::Open(const std::string& token) {
  if (!window_) window_ = std::make_unique<Window>(host_, *clipboard_);
  window_->Come(token);
}

namespace {

// Its page in Burner settings: the shortcut, and the window itself.
class QuickLoginScreen : public Screen {
 public:
  explicit QuickLoginScreen(const ScreenContext& context)
      : Screen(context, T_("quick_login_title", "Find a login")) {
    ShowsWithoutSidecar();
    column().AddNote(T_("quick_login_line", "Use a login in any program"));
    auto* card = column().AddGroup();
    keys_ = Gtk::make_managed<Row>(T_("quick_login_shortcut", "Shortcut"));
    keys_->ShowWhole();
    card->Add(*keys_);
    change_ = Gtk::make_managed<Row>(T_("change", "Change"));
    change_->SetGo();
    change_->OnPress([] {
      if (auto* quick = QuickLogin::Current()) quick->shortcut().Change();
    });
    card->Add(*change_);
    SetFoot(MakeButton(ButtonKind::Primary, {T_("quick_login_title", "Find a login"), [] {
                                               if (auto* quick = QuickLogin::Current()) {
                                                 quick->Open();
                                               }
                                             }}));
    // the one of the shell that is open, for as long as this page is
    if (auto* quick = QuickLogin::Current()) {
      changed_ = quick->shortcut().signal_changed().connect([this] { Draw(); });
    }
    gone_ = QuickLogin::signal_current().connect([this] { Draw(); });
    Draw();
  }
  ~QuickLoginScreen() override {
    changed_.disconnect();
    gone_.disconnect();
  }

 private:
  void Draw() {
    using State = QuickShortcut::State;
    auto* quick = QuickLogin::Current();
    const State state = quick ? quick->shortcut().state() : State::Looking;
    change_->set_visible(quick && quick->shortcut().canChange());
    keys_->SetBusy(state == State::Looking || state == State::Asking);
    if (state == State::Looking || state == State::Asking) return;
    if (state == State::Missing) {
      keys_->SetOff(T_("quick_login_shortcut_none",
                       "Your desktop doesn’t offer shortcuts to programs. Open Find a login from "
                       "the tray or from Burner."));
      return;
    }
    keys_->SetNote(quick->shortcut().keys());
    keys_->SetSwitch(state == State::On, [](bool on) {
      if (auto* now = QuickLogin::Current()) now->shortcut().SetOn(on);
    });
  }

  Row* keys_ = nullptr;
  Row* change_ = nullptr;
  sigc::connection changed_;
  sigc::connection gone_;
};

}  // namespace

Screen* MakeQuickLogin(const ScreenContext& context) {
  return Gtk::make_managed<QuickLoginScreen>(context);
}

}  // namespace urnw::sidecar::burner
