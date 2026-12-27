// A category (B6): its address and the ones before it, the login of each site with its
// password, code and notes, and the latest of its mail. Rotate password (B7), Rotate
// address (B13), a login's form (B8), who sent to a login's address, pause and burn, and
// "Done with this login" with the logins in Trash (LoginEnd.hpp).
// SPDX-License-Identifier: MPL-2.0
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "sidecar/burner/LinkSheet.hpp"
#include "sidecar/burner/LoginEnd.hpp"
#include "sidecar/burner/MailRow.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using Category = urnet::SidecarMailCategoryViewController;
using CategorySnapshot = urnet::SidecarMailCategorySnapshot;
using Login = urnet::SidecarMailLogin;
using Send = std::function<void(std::function<void(const Category&)>)>;

Words Unconfirmed() {
  return {"burner_category_write_unknown",
          "Couldn’t confirm the change. Check the category before trying again."};
}

Words LoginRefusal(const std::string& errorId) {
  if (errorId == urnet::SidecarMailErrorLogin) {
    return {"burner_category_login_unavailable", "Login isn’t available."};
  }
  if (errorId == urnet::SidecarMailErrorNotConsented) {
    return {"burner_logins_not_consented", "This device can’t read your logins."};
  }
  return ChangeRefusalWords(errorId);
}

// What stands in the place of a secret that could not be read or made.
ReadWords SecretWords(const std::optional<urnet::SidecarReadState>& read) {
  ReadWords words;
  words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
  words.unavailable = T_("sidecar_state_unavailable", "Not available right now");
  if (const std::string why = UnlockText(read ? read->error_id : ""); !why.empty()) {
    words.failed = words.unavailable = why;
  }
  return words;
}

bool Running(const std::optional<urnet::SidecarMailTask>& task) {
  return task && task->state == urnet::SidecarMailTaskRunning;
}

Gtk::Label* SaidLine() {
  auto* label = MakeNote({});
  label->set_margin(0);
  label->set_visible(false);
  return label;
}

// A login's fields (B8). What is typed goes to the controller, and what changed is all
// that is saved.
class LoginSheet : public Sheet {
 public:
  LoginSheet(Gtk::Widget& over, const urnet::SidecarMailLoginForm& form, Send act, Loops loops)
      : Sheet(over, form.entry_id.empty() ? T_("burner_category_add_site", "Add site")
                                          : T_("burner_category_edit_login", "Edit login")),
        act_(std::move(act)),
        loops_(std::move(loops)) {
    if (!form.address.empty()) {
      auto* address = MakeNote(AddressText(form.address));
      address->set_margin(0);
      column().append(*address);
    }
    site_.Fill(form.name);
    site_.onEdit = [this](const std::string& text) {
      act_([text](const Category& category) { category.editLoginName(text); });
    };
    username_.Fill(form.username);
    username_.onEdit = [this](const std::string& text) {
      act_([text](const Category& category) { category.editLoginUsername(text); });
    };
    password_.onEdit = [this](const std::string& text) {
      act_([text](const Category& category) { category.editLoginPassword(text); });
    };
    notes_.onEdit = [this](const std::string& text) {
      act_([text](const Category& category) { category.editLoginNotes(text); });
    };
    for (Gtk::Widget* field : std::initializer_list<Gtk::Widget*>{&site_, &username_, &password_}) {
      column().append(*field);
    }
    keep_ =
        MakeNote(T_("burner_category_password_keep", "Leave blank to keep the current password."));
    keep_->set_margin(0);
    column().append(*keep_);
    editNotes_ = MakeButton(ButtonKind::Text,
                            {T_("burner_category_edit_notes", "Edit notes"), [this] {
                               act_([](const Category& category) { category.showLoginNotes(); });
                             }});
    Flush(*editNotes_);
    column().append(*editNotes_);
    notesOff_ = MakeNote(JoinFacts(
        {T_("burner_notes", "Notes"), T_("sidecar_state_unavailable", "Not available right now")}));
    notesOff_->set_margin(0);
    column().append(*notesOff_);
    notesRead_ = Gtk::make_managed<ReadBox>(notes_, 1);
    notesRead_->OnRetry(
        [this] { act_([](const Category& category) { category.showLoginNotes(); }); });
    column().append(*notesRead_);
    said_ = SaidLine();
    column().append(*said_);
    SetFoot({T_("save", "Save"),
             [this] { act_([](const Category& category) { category.saveLogin(); }); }});
  }

  // `locked`: its notes can't be read here
  void Show(const urnet::SidecarMailLoginForm& form, bool locked) {
    const bool running = Running(form.task);
    for (Gtk::Widget* field :
         std::initializer_list<Gtk::Widget*>{&site_, &username_, &password_, &notes_}) {
      field->set_sensitive(!running);
    }
    keep_->set_visible(form.has_password);
    // they are changed only once the person saw them
    const bool seen = form.entry_id.empty() || form.notes;
    editNotes_->set_visible(!seen && !locked);
    notesOff_->set_visible(!seen && locked);
    notesRead_->set_visible(seen);
    if (form.entry_id.empty() || (form.notes && form.notes->state == "empty")) {
      notesRead_->Show(ReadView{ReadBody::Content, {}, false, Staleness::None, 0});
    } else if (form.notes) {
      const ReadView view = ViewOf(form.notes, SecretWords(form.notes));
      notesRead_->Show(view);
      if (view.body == ReadBody::Content && !filled_) FillNotes();
    }
    ShowSaid(*said_, TaskText(form.task, {Unconfirmed(), LoginRefusal}));
    SetButtonBusy(*primary(), running);
    primary()->set_sensitive(form.can_save && !running);
  }

 private:
  void FillNotes() {
    filled_ = true;
    act_([this, main = loops_.main, alive = std::weak_ptr<bool>(alive_)](const Category& category) {
      const std::string text = category.loginNotes();
      main([this, alive, text] {
        if (!alive.expired()) notes_.Fill(text);
      });
    });
  }

  const Send act_;
  const Loops loops_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  TextField site_{T_("burner_category_site", "Site")};
  TextField username_{T_("hotspot_proxy_username", "Username")};
  TextField password_{T_("password_label", "Password"), true};
  LinesField notes_{T_("burner_notes", "Notes")};
  Gtk::Label* keep_ = nullptr;
  Gtk::Button* editNotes_ = nullptr;
  Gtk::Label* notesOff_ = nullptr;
  ReadBox* notesRead_ = nullptr;
  Gtk::Label* said_ = nullptr;
  bool filled_ = false;
};

// Rotate address (B13): what becomes of the old one, and after it which sites are to be
// told.
class AddressSheet : public Sheet {
 public:
  AddressSheet(Gtk::Widget& over, Send act, std::string label)
      : Sheet(over, T_("burner_category_rotate_address", "Rotate address")),
        act_(std::move(act)),
        label_(std::move(label)) {
    line_ = MakeNote(T_("burner_rotate_address_line",
                        "The old address keeps receiving for 30 days. Mail already here stays."));
    line_->set_margin(0);
    column().append(*line_);
    card_ = Gtk::make_managed<Group>();
    stop_ = Gtk::make_managed<Row>(T_("burner_rotate_stop_now", "Stop the old address now"));
    card_->Add(*stop_);
    now_ = Gtk::make_managed<Row>();
    card_->Add(*now_);
    before_ = Gtk::make_managed<Row>();
    card_->Add(*before_);
    column().append(*card_);
    bounces_ = SaidLine();
    bounces_->set_text(BouncesWords());
    column().append(*bounces_);
    said_ = SaidLine();
    column().append(*said_);
    SetFoot({T_("burner_category_rotate_address", "Rotate address"), [this] {
               act_([label = label_](const Category& category) { category.rotateAddress(label); });
             }});
  }

  void Show(const urnet::SidecarMailAddressRotation& rotation) {
    const bool done = !rotation.address.empty();
    const bool running = Running(rotation.task);
    line_->set_text(done ? T_("burner_rotate_update_sites", "Change your address at these sites")
                         : T_("burner_rotate_address_line",
                              "The old address keeps receiving for 30 days. Mail already here "
                              "stays."));
    stop_->set_visible(!done);
    now_->set_visible(done);
    before_->set_visible(done);
    bounces_->set_visible(!done && rotation.stop_now);
    if (done) {
      now_->SetTitle(AddressText(rotation.address));
      before_->SetTitle(AddressText(rotation.previous_address));
      for (Row* row : {now_, before_}) row->ShowWhole();
      before_->SetNote(rotation.ends_millis == 0
                           ? std::string(T_("burner_category_burned", "Burned"))
                           : Format(T_("burner_address_receives_until", "Receives until {}"),
                                    DateText(rotation.ends_millis)));
      ShowSaid(*said_, {});
      if (!done_) SetSheetDone(*this, {T_("done", "Done"), [this] { close(); }});
      done_ = true;
      return;
    }
    stop_->SetSwitch(rotation.stop_now, [this](bool now) {
      act_([now](const Category& category) { category.setStopNow(now); });
    });
    stop_->set_sensitive(!rotation.mode_locked && !running);
    ShowSaid(*said_, TaskText(rotation.task, {Unconfirmed(), ChangeRefusalWords}));
    SetButtonBusy(*primary(), running);
    primary()->set_sensitive(rotation.can_rotate && !running);
  }

 private:
  const Send act_;
  const std::string label_;
  Gtk::Label* line_ = nullptr;
  Group* card_ = nullptr;
  Row* stop_ = nullptr;
  Row* now_ = nullptr;
  Row* before_ = nullptr;
  Gtk::Label* bounces_ = nullptr;
  Gtk::Label* said_ = nullptr;
  bool done_ = false;
};

// What sites ask for, from the shortest limit in use to the longest a person would type.
constexpr int64_t kPasswordLengths[] = {12, 16, 24, 32};

// Rotate password (B7). The new one shows, for the person gives it to the site; the old
// one never does here.
class PasswordSheet : public Sheet {
 public:
  PasswordSheet(Gtk::Widget& over, Send act, Loops loops)
      : Sheet(over, T_("burner_category_rotate_password", "Rotate password")),
        act_(std::move(act)),
        loops_(std::move(loops)) {
    card_ = Gtk::make_managed<Group>();
    kind_ = Gtk::make_managed<Row>(T_("password_label", "Password"));
    card_->Add(*kind_);
    password_ = Gtk::make_managed<Row>();
    password_->add_css_class("ur-bn-secret");
    password_->SetAction({T_("copy", "Copy"), [this] { CopyText(*this, text_, true); }});
    password_->set_visible(false);
    card_->Add(*password_);
    read_ = Gtk::make_managed<ReadBox>(*card_, 2);
    read_->OnRetry([this] { act_([](const Category& category) { category.redrawPassword(); }); });
    column().append(*read_);
    MakeRules();
    line_ = MakeNote({});
    line_->set_margin(0);
    column().append(*line_);
    said_ = SaidLine();
    column().append(*said_);
    SetFoot({T_("burner_category_rotate_password", "Rotate password"), [this] {
               // what the old one stands after in the login's notes: kept, so with none of the
               // marks that a sentence has on the screen
               const std::string note =
                   urnw::Format(T_("burner_rotate_password_note", "Old password, replaced {}:"),
                                LocalDate(g_get_real_time() / G_USEC_PER_SEC));
               act_([note](const Category& category) { category.rotatePassword(note); });
             }});
  }
  // For a preview: no controller answers the password.
  void Say(const std::string& password) {
    alone_ = true;
    text_ = password;
  }

  void Show(const urnet::SidecarMailPasswordRotation& rotation) {
    const bool running = Running(rotation.task);
    const bool done = rotation.task && rotation.task->state == urnet::SidecarMailTaskDone;
    const ReadView view = ViewOf(rotation.drawn, SecretWords(rotation.drawn));
    read_->Show(view);
    const bool drawn = view.body == ReadBody::Content;
    // one that was sent keeps its outcome over a sheet that was hidden, and not its
    // password
    read_->set_visible(rotation.has_password || !drawn);
    if (drawnCanDraw_.Changes(rotation.can_draw)) {
      if (rotation.can_draw) {
        kind_->SetAction({T_("burner_rotate_another", "Another password"), [this] {
                            act_([](const Category& category) { category.redrawPassword(); });
                          }});
      } else {
        kind_->SetValue({});
      }
    }
    if (alone_ || !drawn || !rotation.has_password) {
      if (!alone_) Forget();
      ShowText();
    } else {
      ReadText(rotation.draw_number);
    }

    rules_->set_visible(rotation.can_draw && !open_);
    choices_->set_visible(rotation.can_draw && open_);
    length_ = rotation.length;
    std::vector<Option> lengths;
    for (const int64_t length : kPasswordLengths) {
      lengths.push_back({std::to_string(length), CountText(length)});
    }
    lengths_->Show(lengths, {std::to_string(length_)});
    on_.clear();
    if (rotation.capital) on_.insert("capital");
    if (rotation.digits) on_.insert("digits");
    if (rotation.symbols) on_.insert("symbols");
    kinds_->Show({{"capital", T_("burner_password_capitals", "Capitals")},
                  {"digits", T_("burner_password_numbers", "Numbers")},
                  {"symbols", T_("burner_password_symbols", "Symbols")}},
                 on_);

    const std::string site = InSentence(rotation.name);
    line_->set_text(
        done ? Format(T_("burner_rotate_password_update", "Saved. Now change it at {}."), site)
             : Format(T_("burner_rotate_password_line",
                         "The old password goes into {}’s notes, with today’s date."),
                      site));
    ShowSaid(*said_, done ? Glib::ustring()
                          : Glib::ustring(TaskText(rotation.task, {Unconfirmed(), LoginRefusal})));
    if (done) {
      if (!done_) SetSheetDone(*this, {T_("done", "Done"), [this] { close(); }});
      done_ = true;
      return;
    }
    SetButtonBusy(*primary(), running);
    primary()->set_sensitive(rotation.can_rotate && !running);
  }

 private:
  // What it is made of, behind a button: most sites take the one drawn first.
  void MakeRules() {
    rules_ = MakeButton(ButtonKind::Text, {T_("burner_password_rules", "Change the rules"), [this] {
                                             open_ = true;
                                             rules_->set_visible(false);
                                             choices_->set_visible(true);
                                           }});
    Flush(*rules_);
    column().append(*rules_);
    choices_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    auto* title = MakeNote(T_("burner_password_length", "Length"));
    title->set_margin(0);
    choices_->append(*title);
    lengths_ = Gtk::make_managed<Filters>(
        T_("burner_password_length", "Length"),
        [this](const std::string& id) { SetRules(std::stoll(id), on_); });
    choices_->append(*lengths_);
    kinds_ = Gtk::make_managed<Filters>(T_("burner_password_rules", "Change the rules"),
                                        [this](const std::string& id) {
                                          std::set<std::string> on = on_;
                                          if (on.erase(id) == 0) on.insert(id);
                                          SetRules(length_, on);
                                        });
    choices_->append(*kinds_);
    column().append(*choices_);
  }
  void SetRules(int64_t length, const std::set<std::string>& on) {
    act_([length, capital = on.count("capital") != 0, digits = on.count("digits") != 0,
          symbols = on.count("symbols") != 0](const Category& category) {
      category.setPasswordRules(length, capital, digits, symbols);
    });
  }

  void ReadText(int64_t number) {
    if (number_ == number) return;
    Forget();
    number_ = number;
    ShowText();
    act_([this, number, main = loops_.main,
          alive = std::weak_ptr<bool>(alive_)](const Category& category) {
      const std::string text = category.newPassword();
      main([this, alive, number, text] {
        if (alive.expired() || number_ != number) return;
        text_ = text;
        ShowText();
      });
    });
  }
  void Forget() {
    number_ = 0;
    text_.clear();
  }
  void ShowText() {
    // a password's own order, whatever is in it
    password_->SetTitle(AddressText(text_));
    password_->ShowWhole();
    password_->set_visible(!text_.empty());
  }

  const Send act_;
  const Loops loops_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  Group* card_ = nullptr;
  Row* password_ = nullptr;
  Row* kind_ = nullptr;
  Drawn<bool> drawnCanDraw_;
  ReadBox* read_ = nullptr;
  Gtk::Button* rules_ = nullptr;
  Gtk::Box* choices_ = nullptr;
  Filters* lengths_ = nullptr;
  Filters* kinds_ = nullptr;
  Gtk::Label* line_ = nullptr;
  Gtk::Label* said_ = nullptr;
  std::string text_;
  int64_t number_ = 0;
  int64_t length_ = 0;
  std::set<std::string> on_;
  bool open_ = false;
  bool done_ = false;
  bool alone_ = false;
};

// Where a login's address got mail from.
class UsesSheet : public Sheet {
 public:
  UsesSheet(Gtk::Widget& over, std::function<void()> retry)
      : Sheet(over, T_("burner_login_mail_from", "Who has sent mail")) {
    card_ = Gtk::make_managed<Group>();
    read_ = Gtk::make_managed<ReadBox>(*card_, 2);
    read_->OnRetry(std::move(retry));
    column().append(*read_);
  }

  void Show(const std::optional<urnet::SidecarReadState>& read,
            const std::optional<urnet::SidecarMailUseList>& used) {
    ReadWords words;
    words.empty = T_("burner_no_mail", "No mail here yet");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    read_->Show(ViewOf(read, words));
    if (!drawn_.Changes(used ? StampOf(*used) : std::string())) return;
    card_->Clear();
    if (!used) return;
    for (const auto& use : *used) {
      auto* row = Gtk::make_managed<Row>(AddressText(use.domain));
      row->ShowWhole();
      card_->Add(*row);
    }
  }

 private:
  Group* card_ = nullptr;
  ReadBox* read_ = nullptr;
  Drawn<std::string> drawn_;
};

class CategoryScreen : public Screen {
 public:
  explicit CategoryScreen(const ScreenContext& context)
      : Screen(context, T_("burner_category", "Category")),
        adds_(PartOf(context.route.argument, 1) == "add") {
    EnsureBurnerCss();
    said_ = column().AddNote({});
    said_->set_visible(false);
    page_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*page_, 4);
    read_->OnRetry([this] { Refresh(); });
    column().AddBlock(*read_);

    addresses_ = Gtk::make_managed<KeyedRows>();
    page_->AddCard(*addresses_);
    paused_ =
        page_->AddNote(T_("burner_category_pause_line", "Mail to it is refused until you resume."));
    sites_ = Gtk::make_managed<TitleLine>("");
    page_->AddTitle(*sites_);
    vault_ = Gtk::make_managed<MessageCard>();
    page_->AddCard(*vault_);
    search_ = MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& query) {
      Act([query](const Category& category) { category.searchLogins(query); });
    });
    page_->AddBlock(*search_);
    logins_ = Gtk::make_managed<KeyedRows>();
    page_->AddCard(*logins_);
    more_ = Gtk::make_managed<MoreRows>(
        [this] { Act([](const Category& category) { category.loadMoreLogins(); }); });
    page_->AddBlock(*more_);
    trash_ = Gtk::make_managed<TrashedLogins>([this](const std::string& entry) {
      returned_ = entry;
      Act([entry](const Category& category) { category.putBack(entry); });
    });
    page_->AddBlock(*trash_);
    inbox_ = page_->AddTitle(T_("burner_folder_inbox", "Inbox"));
    mail_ = Gtk::make_managed<MailCard>();
    mail_->onOpen = [this](const std::string& key) {
      this->context().open({place::kMessage, key});
    };
    page_->AddCard(*mail_);
    allCard_ = page_->AddGroup();
    all_ = Gtk::make_managed<Row>(T_("burner_category_open_inbox", "All its mail"));
    all_->OnPress([this] { this->context().open({place::kCategoryInbox, held_.label}); });
    allCard_->Add(*all_);
    // what is secret goes with the page's sight, as it does in the controller
    signal_unmap().connect([this] {
      secret_.clear();
      secretNumber_ = 0;
      if (held_.reveal) {
        held_.reveal.reset();
        DrawLogins();
      }
    });
  }

  void Connect() {
    category_ = &Hold<Category, CategorySnapshot>(
        [label = PartOf(route().argument, 0)](const urnet::Sidecar& sidecar,
                                              const urnet::Api& api) {
          Category category = sidecar.openMailCategoryViewController(api);
          if (category) category.showCategory(label);
          return category;
        },
        [this](const CategorySnapshot* snapshot) { Draw(snapshot); },
        [](const Category& category) {
          const Zone zone = LocalZone();
          category.setTimeZone(zone.name, zone.offsetSeconds);
        });
  }
  void Alone(const std::string& secret) {
    ShowsWithoutSidecar();
    secret_ = secret;
  }

  void Draw(const CategorySnapshot* snapshot) {
    if (!snapshot) {
      read_->Show(ViewOf(std::nullopt, {}));
      SetMenu({});
      return;
    }
    // `ur` holds the vault here and asks for the unlock itself, at each secret. Asked of
    // the app, there is no prompt to show: it is not unlocked, and its row says that it
    // isn't available.
    if (snapshot->unlock) {
      locked_.insert({snapshot->unlock->entry_id, snapshot->unlock->secret});
      Act([number = snapshot->unlock->number](const Category& category) {
        category.unlocked(number, false);
      });
    }
    // every snapshot is taken, for its lists are only what changed
    held_ = *snapshot;
    loginRows_.Take(snapshot->login_list, snapshot->logins);
    mailRows_.Take(snapshot->mail_list, snapshot->mail);
    if (alone_ && held_.reveal) secretNumber_ = held_.reveal->number;

    // logins that no category holds: one of them, or all, with no address and no mail
    const bool logins = snapshot->state == urnet::SidecarMailCategoryLogins;
    ReadWords words;
    words.empty = logins ? T_("burner_category_login_unavailable", "Login isn’t available.")
                         : T_("burner_category_unavailable", "Category isn’t available.");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    const ReadView view = ViewOf(snapshot->read, words);
    read_->Show(view);
    shown_ = view.body == ReadBody::Content;
    if (!snapshot->name.empty()) {
      SetTitle(InSentence(snapshot->name));
    } else if (logins) {
      SetTitle(T_("burner_logins", "Logins"));
    }
    inbox_->set_visible(!logins);
    allCard_->set_visible(!logins);
    ShowSaid(*said_, TaskText(snapshot->task, {Unconfirmed(), ChangeRefusalWords}));
    DrawMenu();
    DrawAddresses();
    ReadSecret();
    DrawLogins();
    DrawMail();
    DrawSheets();
    LookForLost();
    // the form of a new login over it, where the person came for one
    if (adds_ && snapshot->can_add_login) {
      adds_ = false;
      Act([](const Category& category) { category.openLoginForm(""); });
    }
  }

  bool alone_ = false;

 private:
  void Act(std::function<void(const Category&)> act) {
    if (category_) category_->Act(std::move(act));
  }
  void Refresh() {
    Act([](const Category& category) { category.refresh(); });
  }

  // The one refusal of an unlock that has a name in it, wherever the page shows it.
  void LookForLost() {
    std::vector<std::string> ids;
    if (held_.reveal && held_.reveal->read) ids.push_back(held_.reveal->read->error_id);
    if (const auto& form = held_.form) {
      if (form->notes) ids.push_back(form->notes->error_id);
      if (form->task) ids.push_back(form->task->error_id);
    }
    if (const auto& rotation = held_.password_rotation) {
      if (rotation->drawn) ids.push_back(rotation->drawn->error_id);
      if (rotation->task) ids.push_back(rotation->task->error_id);
    }
    if (held_.end && held_.end->task) ids.push_back(held_.end->task->error_id);
    lost_.Look(context().host, ids, [this] {
      DrawLogins();
      DrawSheets();
    });
  }

  void DrawMenu() {
    const bool manages =
        shown_ && held_.can_manage && held_.state != urnet::SidecarMailCategoryBurned;
    const bool paused = held_.state == urnet::SidecarMailCategoryPaused;
    if (!drawnMenu_.Changes({manages, paused})) return;
    if (!manages) {
      SetMenu({});
      return;
    }
    SetMenu({{T_("burner_category_rotate_address", "Rotate address"),
              [this] { Act([](const Category& category) { category.openAddressRotation(); }); }},
             {paused ? T_("burner_category_resume", "Resume address")
                     : T_("burner_category_pause", "Pause address"),
              [this, paused] {
                Act([paused](const Category& category) { category.setPaused(!paused); });
              }},
             {T_("burner_category_burn", "Burn address"), [this] { AskBurn(); }, true}});
  }

  void AskBurn() {
    // the one the person confirms, whatever its label is by then
    const std::string label = held_.label;
    Confirm(
        *this,
        {T_("burner_category_burn", "Burn address"),
         std::string(T_("burner_category_burn_line",
                        "Stops it for good. The site cards stay, marked burned.")) +
             "\n" + BouncesWords(),
         T_("burner_category_burn", "Burn address"), true},
        [this, label, alive = std::weak_ptr<bool>(alive_)] {
          if (!alive.expired()) Act([label](const Category& category) { category.burn(label); });
        });
  }

  // The address now, with its Copy, and the ones before it with how long each still
  // receives.
  void DrawAddresses() {
    const bool paused = held_.state == urnet::SidecarMailCategoryPaused;
    const bool burned = held_.state == urnet::SidecarMailCategoryBurned;
    paused_->set_visible(paused);
    std::vector<KeyedRows::Item> rows;
    if (held_.addresses) {
      for (const auto& address : *held_.addresses) {
        std::string state;
        if (address.current && paused) {
          state = T_("burner_paused", "Paused");
        } else if (address.current && !burned) {
          state.clear();
        } else if (!address.receives) {
          state = T_("burner_category_burned", "Burned");
        } else if (address.ends_millis != 0) {
          state = Format(T_("burner_address_receives_until", "Receives until {}"),
                         DateText(address.ends_millis));
        }
        rows.push_back({address.address, state, [this, address = address.address, state](Row& row) {
                          row.SetTitle(AddressText(address));
                          row.ShowWhole();
                          row.SetNote(state);
                          row.SetAction(
                              {T_("copy", "Copy"), [this, address] { CopyText(*this, address); }});
                        }});
      }
    }
    addresses_->Show(rows);
  }

  // ---- logins ----
  void DrawLogins() {
    const bool vault = held_.vault_error_id.empty();
    // how many there are is not known where they could not be read, and a page of one login
    // has nothing to count
    const bool one = held_.state == urnet::SidecarMailCategoryLogins && !held_.name.empty();
    sites_->set_visible(!one && (vault || held_.can_add_login));
    sites_->SetTitle(Format(TN_("burner_sites", "{} site", "{} sites", held_.login_count),
                            CountText(held_.login_count)));
    sites_->SetAction(
        held_.can_add_login
            ? std::optional<Action>(Action{
                  T_("burner_category_add_site", "Add site"),
                  [this] { Act([](const Category& category) { category.openLoginForm(""); }); }})
            : std::nullopt);
    vault_->set_visible(!vault);
    if (!vault) {
      vault_->Say(VaultText(held_.vault_error_id),
                  Action{T_("retry", "Retry"), [this] { Refresh(); }});
    }
    search_->set_visible(vault && held_.can_search_logins);
    AsksPassword(vault && !loginRows_.rows().empty());
    std::vector<KeyedRows::Item> rows;
    if (vault) {
      // from many logins on they stand under when each last changed, the burned ones last
      std::vector<std::pair<std::string, int64_t>> days;
      int64_t counted = 0;
      if (held_.login_days) {
        for (const auto& day : *held_.login_days) {
          days.emplace_back(day.day, day.count);
          counted += day.count;
        }
      }
      const auto& all = loginRows_.rows();
      if (counted != static_cast<int64_t>(all.size()))
        days = {{"", static_cast<int64_t>(all.size())}};
      auto login = all.begin();
      for (const auto& [day, count] : days) {
        if (!day.empty()) {
          rows.push_back({"day\n" + day, "", [day = day](Row& row) {
                            row.add_css_class("ur-bn-days");
                            row.SetTitle(day == urnet::SidecarMailLoginArchived
                                             ? T_("burner_category_burned", "Burned")
                                             : DayText(day));
                          }});
        }
        for (int64_t i = 0; i < count; ++i) AddLogin(rows, *login++);
      }
    }
    logins_->Show(rows);
    more_->Show(vault ? loginRows_.end() : ListEnd::None);
    // one that was put back at an address that was burned gets no mail there
    bool burned = false;
    for (const auto& login : loginRows_.rows()) {
      burned = burned ||
               (login.key == returned_ && login.group == urnet::SidecarMailLoginArchived);
    }
    trash_->Show(vault ? held_.trash : std::nullopt, held_.trash_task, burned);
  }

  // One login: its secrets, one shown at a time, and what can be changed of it.
  void AddLogin(std::vector<KeyedRows::Item>& rows, const Login& login) {
    const std::string version = std::to_string(login.version);
    const bool archived = login.group == urnet::SidecarMailLoginArchived;
    rows.push_back(
        {login.key, version + (held_.can_edit_logins ? "e" : ""),
         [this, login, archived](Row& row) {
           row.SetTitle(LoginTitle(login.name, login.username, login.address));
           row.ShowWhole();
           row.SetNote(JoinFacts({login.name.empty() ? "" : AddressText(login.username),
                                  login.has_passkey && archived
                                      ? T_("burner_category_passkey", "Passkey")
                                      : "",
                                  archived ? T_("burner_category_burned", "Burned") : ""}));
           row.SetMenu(LoginMenu(login));
         }});
    if (login.group == urnet::SidecarMailLoginEarlier) {
      rows.push_back(
          {login.key + "\nearlier", version, [this, login](Row& row) {
             row.SetTitle(T_("burner_rotate_update_site", "Change your address at this site"));
             row.SetNote(AddressText(login.address));
             row.SetAction({T_("done", "Done"), [this, key = login.key] {
                              Act([key](const Category& category) { category.moveLogin(key); });
                            }});
           }});
    }
    if (login.has_password) {
      AddSecret(rows, login.key, urnet::SidecarMailSecretPassword,
                T_("password_label", "Password"));
    }
    if (login.has_code && !archived) {
      AddSecret(rows, login.key, urnet::SidecarMailSecretCode, T_("burner_code", "Code"));
    }
    if (login.has_passkey && !archived) {
      rows.push_back({login.key + "\npasskey", "", [this, key = login.key](Row& row) {
                        row.SetTitle(T_("burner_category_passkey", "Passkey"));
                        row.SetGo();
                        row.OnPress([this, key] { context().open({place::kPasskey, key}); });
                      }});
    }
    if (Locked(login.key, urnet::SidecarMailSecretNotes) ||
        (held_.reveal && held_.reveal->entry_id == login.key &&
         held_.reveal->secret == urnet::SidecarMailSecretNotes)) {
      AddSecret(rows, login.key, urnet::SidecarMailSecretNotes, T_("burner_notes", "Notes"));
    }
    if (login.can_end) {
      rows.push_back({login.key + "\nend", "", [this, key = login.key](Row& row) {
                        row.SetTitle(T_("burner_login_done", "Done with this login"));
                        row.OnPress([this, key] {
                          Act([key](const Category& category) { category.reviewEnd(key); });
                        });
                      }});
    }
  }

  std::vector<Action> LoginMenu(const Login& login) {
    std::vector<Action> menu;
    if (login.has_notes && !Locked(login.key, urnet::SidecarMailSecretNotes)) {
      menu.push_back({T_("burner_notes", "Notes"),
                      [this, key = login.key] { Toggle(key, urnet::SidecarMailSecretNotes); }});
    }
    if (held_.can_edit_logins) {
      menu.push_back({T_("burner_category_edit_login", "Edit login"), [this, key = login.key] {
                        Act([key](const Category& category) { category.openLoginForm(key); });
                      }});
      if (login.can_rotate) {
        menu.push_back(
            {T_("burner_category_rotate_password", "Rotate password"), [this, key = login.key] {
               Act([key](const Category& category) { category.openPasswordRotation(key); });
             }});
      }
    }
    // with no address of its own nobody has written to it
    if (!login.address.empty()) {
      menu.push_back({T_("burner_login_mail_from", "Who has sent mail"), [this, key = login.key] {
                        Act([key](const Category& category) { category.showUses(key); });
                      }});
    }
    return menu;
  }

  // A secret's row, with Show or Hide, and the text itself under it while it shows. A
  // device that can't show one says so on the row.
  void AddSecret(std::vector<KeyedRows::Item>& rows, const std::string& login,
                 const std::string& secret, const Glib::ustring& name) {
    const auto& reveal = held_.reveal;
    const bool shows = reveal && reveal->entry_id == login && reveal->secret == secret;
    const std::string state = shows && reveal->read            ? reveal->read->state
                              : shows || Locked(login, secret) ? "unavailable"
                                                               : "";
    const std::string why = UnlockText(shows && reveal->read ? reveal->read->error_id : "");
    const std::string key = login + "\n" + secret;
    rows.push_back(
        {key, state + why, [this, login, secret, name, state, why](Row& row) {
           row.SetTitle(name);
           row.SetBusy(state == "loading");
           if (state == "loading") return;
           const auto toggle = [this, login, secret] { Toggle(login, secret); };
           if (state.empty()) {
             row.SetNote("");
             row.SetAction({T_("burner_category_show", "Show"), toggle});
           } else if (!why.empty()) {
             // `ur` asked for the computer's unlock and showed nothing
             row.SetNote(why);
             row.SetAction({T_("retry", "Retry"), toggle});
           } else if (state == "content") {
             row.SetNote("");
             row.SetAction({T_("bittensor_key_hide", "Hide"), toggle});
           } else if (state == "failed") {
             row.SetNote(T_("load_failed", "Couldn't load. Check your connection and try again."));
             row.SetAction({T_("retry", "Retry"), toggle});
           } else {
             row.SetOff(state == "empty"
                            ? T_("burner_category_secret_unavailable", "Nothing to show.")
                            : T_("sidecar_state_unavailable", "Not available right now"));
             row.SetValue("");
           }
         }});
    if (state != "content" || secretNumber_ != reveal->number || secret_.empty()) return;
    const bool lines = secret == urnet::SidecarMailSecretNotes;
    rows.push_back({key + "\ntext", std::to_string(reveal->number), [this, lines](Row& row) {
                      row.add_css_class(lines ? "ur-bn-written" : "ur-bn-secret");
                      // a password's own order, whatever is in it; notes as they were written
                      row.SetTitle(lines ? secret_ : AddressText(secret_));
                      row.ShowWhole();
                      row.SetAction(
                          {T_("copy", "Copy"), [this] { CopyText(*this, secret_, true); }});
                    }});
  }

  bool Locked(const std::string& login, const std::string& secret) const {
    return locked_.count({login, secret}) != 0;
  }
  void Toggle(const std::string& login, const std::string& secret) {
    // the controller hides the one that shows, which asks for nothing
    const auto& reveal = held_.reveal;
    const bool hides = reveal && reveal->entry_id == login && reveal->secret == secret;
    if (!hides && !CanAskPassword()) return;
    Act([login, secret](const Category& category) { category.reveal(login, secret); });
  }

  // The text that shows is asked for once for each reveal, and gone with it.
  void ReadSecret() {
    const auto& reveal = held_.reveal;
    const bool shows = reveal && reveal->read && reveal->read->state == "content";
    if (!shows) {
      secretNumber_ = 0;
      secret_.clear();
      return;
    }
    if (secretNumber_ == reveal->number || !category_) return;
    const int64_t number = reveal->number;
    secretNumber_ = number;
    secret_.clear();
    const auto main = context().host.loops().main;
    Act([this, number, main, alive = std::weak_ptr<bool>(alive_)](const Category& category) {
      const std::string text = category.revealedText(number);
      main([this, alive, number, text] {
        if (alive.expired() || secretNumber_ != number) return;
        secret_ = text;
        DrawLogins();
      });
    });
  }

  // ---- mail ----
  void DrawMail() {
    mail_->Show(mailRows_.rows());
    const std::string state = held_.mail_read ? held_.mail_read->state : "unavailable";
    all_->SetNote(state == "empty" ? T_("burner_no_mail", "No mail here yet")
                  : state == "failed" || state == "unavailable" ? T_("load_failed",
                                                                     "Couldn't load. Check "
                                                                     "your connection and try "
                                                                     "again.")
                                                                : "");
    const auto& unread = held_.mail_unread;
    all_->SetGo(unread && (unread->count > 0 || unread->more) ? UnreadText(*unread)
                                                              : std::string());
  }

  // ---- the step open over it: at most one of each ----
  void DrawSheets() {
    const Send act = [this](std::function<void(const Category&)> done) { Act(std::move(done)); };
    if (!held_.form) {
      form_.Drop();
    } else {
      if (!form_.get() || formEntry_ != held_.form->entry_id) {
        formEntry_ = held_.form->entry_id;
        form_.Open([this] { Act([](const Category& category) { category.closeLoginForm(); }); },
                   *this, *held_.form, act, context().host.loops());
      }
      form_.get()->Show(*held_.form, Locked(held_.form->entry_id, urnet::SidecarMailSecretNotes));
    }
    if (!held_.address_rotation) {
      rotation_.Drop();
    } else {
      if (!rotation_.get()) {
        rotation_.Open(
            [this] { Act([](const Category& category) { category.closeAddressRotation(); }); },
            *this, act, held_.label);
      }
      rotation_.get()->Show(*held_.address_rotation);
    }
    if (!held_.password_rotation) {
      password_.Drop();
    } else {
      if (!password_.get()) {
        password_.Open(
            [this] { Act([](const Category& category) { category.closePasswordRotation(); }); },
            *this, act, context().host.loops());
        if (alone_) password_.get()->Say(secret_);
      }
      password_.get()->Show(*held_.password_rotation);
    }
    if (!held_.end) {
      end_.Drop();
    } else {
      if (!end_.get() || end_.get()->entry() != held_.end->entry_id) {
        end_.Open([this] { Act([](const Category& category) { category.closeEnd(); }); }, *this,
                  act, [this] { return CanAskPassword(); },
                  [this](const std::string& url) {
                    link_.Open({}, *end_.get(), url, std::string());
                  });
      }
      end_.get()->Show(*held_.end);
    }
    if (!held_.used_read) {
      uses_.Drop();
    } else {
      if (!uses_.get()) {
        uses_.Open([this] { Act([](const Category& category) { category.hideUses(); }); }, *this,
                   [this] {
                     Act([key = held_.used_entry_id](const Category& category) {
                       category.showUses(key);
                     });
                   });
      }
      uses_.get()->Show(held_.used_read, held_.used);
    }
  }

  ControllerHolder<Category, CategorySnapshot>* category_ = nullptr;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  CategorySnapshot held_;
  HeldRows<Login> loginRows_;
  HeldRows<urnet::SidecarMailRow> mailRows_;
  bool shown_ = false;
  bool adds_ = false;
  std::string secret_;
  int64_t secretNumber_ = 0;
  LostNetwork lost_;
  // the logins' secrets that nothing here can unlock
  std::set<std::pair<std::string, std::string>> locked_;
  std::string formEntry_;
  std::string returned_;  // the login that the person last put back

  Gtk::Label* said_ = nullptr;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  KeyedRows* addresses_ = nullptr;
  Gtk::Label* paused_ = nullptr;
  TitleLine* sites_ = nullptr;
  MessageCard* vault_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  KeyedRows* logins_ = nullptr;
  MoreRows* more_ = nullptr;
  TrashedLogins* trash_ = nullptr;
  MailCard* mail_ = nullptr;
  Gtk::Label* inbox_ = nullptr;
  Group* allCard_ = nullptr;
  Row* all_ = nullptr;
  SheetSlot<LoginSheet> form_;
  SheetSlot<AddressSheet> rotation_;
  SheetSlot<PasswordSheet> password_;
  SheetSlot<UsesSheet> uses_;
  SheetSlot<LoginEndSheet> end_;
  SheetSlot<LinkSheet> link_;  // over it
  Drawn<std::pair<bool, bool>> drawnMenu_;
};

}  // namespace

Screen* MakeCategory(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<CategoryScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewCategory(const ScreenContext& context, const std::string& category,
                        const std::string& secret) {
  auto* screen = Gtk::make_managed<CategoryScreen>(context);
  screen->alone_ = true;
  screen->Alone(secret);
  const auto drawn = SnapshotOf<CategorySnapshot>(category);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
