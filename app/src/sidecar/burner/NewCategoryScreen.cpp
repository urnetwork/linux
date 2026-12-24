// New category (B8): the site it is for, or one of the categories there are, and the
// address and password that were made.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using NewCategory = urnet::SidecarNewCategoryViewController;
using NewCategorySnapshot = urnet::SidecarNewCategorySnapshot;

Words Unconfirmed() {
  return {"burner_category_write_unknown",
          "Couldn’t confirm the change. Check the category before trying again."};
}

Words Refusal(const std::string& errorId) {
  if (errorId == urnet::SidecarMailErrorNotConsented) {
    return {"burner_logins_not_consented", "This device can’t read your logins."};
  }
  return {"burner_unavailable", "Mail isn’t available right now."};
}

bool Running(const std::optional<urnet::SidecarMailTask>& task) {
  return task && task->state == urnet::SidecarMailTaskRunning;
}

class NewCategoryScreen : public Screen {
 public:
  explicit NewCategoryScreen(const ScreenContext& context)
      : Screen(context, T_("burner_new_category", "New category")) {
    EnsureBurnerCss();
    elsewhere_ = Gtk::make_managed<Gtk::Box>();
    elsewhere_->set_visible(false);
    column().AddBlock(*elsewhere_);
    page_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*page_, 4);
    read_->OnRetry([this] { Act([](const NewCategory& category) { category.refresh(); }); });
    column().AddBlock(*read_);
    vault_ = Gtk::make_managed<MessageCard>();
    page_->AddCard(*vault_);

    made_ = MakeInner();
    page_->AddBlock(*made_);
    rows_ = Gtk::make_managed<KeyedRows>();
    made_->AddCard(*rows_);
    missing_ =
        made_->AddNote(T_("burner_category_partial", "Address created. Retry to save its login."));
    madeSaid_ = made_->AddNote({});

    form_ = MakeInner();
    page_->AddBlock(*form_);
    site_ = Gtk::make_managed<TextField>(T_("burner_category_site", "Site"));
    site_->onEdit = [this](const std::string& text) {
      Act([text](const NewCategory& category) { category.editSite(text); });
    };
    site_->onEnter = [this] {
      if (create_->get_sensitive()) Create();
    };
    form_->AddBlock(*site_);
    form_->AddNote(T_("burner_coming_new_category_line",
                      "A fresh address for a site, with a login of its own."));
    existing_ = form_->AddTitle(T_("burner_category_use_existing", "Use an existing category"));
    search_ = MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& query) {
      Act([query](const NewCategory& category) { category.search(query); });
    });
    form_->AddBlock(*search_);
    choices_ = Gtk::make_managed<KeyedRows>();
    form_->AddCard(*choices_);
    more_ = Gtk::make_managed<MoreRows>(
        [this] { Act([](const NewCategory& category) { category.loadMore(); }); });
    form_->AddBlock(*more_);

    said_ = MakeNote({});
    said_->set_margin(0);
    said_->set_visible(false);
    foot_.append(*said_);
    create_ = MakeButton(ButtonKind::Primary, {T_("create", "Create"), [this] { Create(); }});
    open_ = MakeButton(ButtonKind::Primary, {T_("burner_category_open", "Open category"), [this] {
                                               this->context().open({place::kCategory, label_});
                                             }});
    foot_.append(*create_);
    foot_.append(*open_);
    signal_map().connect([this] {
      if (created_) ReadPassword();
    });
    signal_unmap().connect([this] {
      password_.clear();
      asked_ = false;
      if (created_) DrawCreated();
    });
  }

  void Connect() {
    category_ = &Hold<NewCategory, NewCategorySnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openNewCategoryViewController(api);
        },
        [this](const NewCategorySnapshot* snapshot) { Draw(snapshot); });
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const NewCategorySnapshot* snapshot) {
    if (!snapshot) {
      read_->Show(ViewOf(std::nullopt, {}));
      ShowFoot(false);
      return;
    }
    rowsHeld_.Take(snapshot->choice_list, snapshot->choices);
    // no address that the mail's own device wouldn't take
    const bool elsewhere =
        snapshot->receiver && snapshot->receiver->mode == urnet::SidecarMailPlaceElsewhere;
    elsewhere_->set_visible(elsewhere);
    read_->set_visible(!elsewhere);
    if (elsewhere) {
      if (drawnElsewhere_.Changes(StampOf(*snapshot->receiver))) {
        while (auto* child = elsewhere_->get_first_child()) elsewhere_->remove(*child);
        auto* attention = MakeMailElsewhere(
            snapshot->receiver, [this] { OpenPairing(context()); },
            [this] { OpenStoreIndexer(context()); });
        attention->set_hexpand(true);
        elsewhere_->append(*attention);
      }
      ShowFoot(false);
      return;
    }
    ReadWords words;
    words.empty = T_("burner_mail_off", "Mail isn’t on for this network yet");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    const ReadView view = ViewOf(snapshot->read, words);
    read_->Show(view);
    vault_->set_visible(!snapshot->vault_error_id.empty());
    if (vault_->get_visible()) vault_->Say(VaultText(snapshot->vault_error_id));

    created_ = snapshot->created;
    SetTitle(created_ ? T_("burner_category_created", "Category created")
                      : T_("burner_new_category", "New category"));
    made_->set_visible(created_.has_value());
    form_->set_visible(!created_);
    if (created_) {
      label_ = created_->label;
      ReadPassword();
      DrawCreated();
      const auto& task = created_->password_task;
      lost_.Look(context().host, {task ? task->error_id : std::string()},
                 [this] { DrawCreated(); });
    }
    const bool running = Running(snapshot->task);
    site_->entry().set_sensitive(!running);
    DrawChoices(snapshot->can_search);

    ShowSaid(*said_, TaskText(snapshot->task, {Unconfirmed(), Refusal}));
    const bool missing = created_ && created_->login_missing;
    const bool again =
        missing || (snapshot->task && snapshot->task->state == urnet::SidecarMailTaskWaiting);
    create_->set_visible(!created_ || missing);
    open_->set_visible(created_ && !missing);
    const Glib::ustring label = again ? T_("retry", "Retry") : T_("create", "Create");
    if (create_->get_label() != label) create_->set_label(label);
    SetButtonBusy(*create_, running);
    create_->set_sensitive(snapshot->can_create && !running);
    ShowFoot(view.body == ReadBody::Content);
  }

 private:
  void Act(std::function<void(const NewCategory&)> act) {
    if (category_) category_->Act(std::move(act));
  }
  void Create() {
    Act([](const NewCategory& category) { category.create(); });
  }
  void ShowFoot(bool shows) {
    if (drawnFoot_.Changes(shows)) SetFoot(shows ? &foot_ : nullptr);
  }

  void DrawChoices(bool searches) {
    const bool any = !rowsHeld_.empty() || searches;
    existing_->set_visible(any);
    search_->set_visible(searches);
    std::vector<KeyedRows::Item> rows;
    for (const auto& choice : rowsHeld_.rows()) {
      rows.push_back({choice.key, std::to_string(choice.version), [this, choice](Row& row) {
                        row.SetTitle(TheirText(choice.name));
                        row.SetNote(AddressText(choice.address));
                        row.SetGo();
                        // its form for a new login opens over it
                        row.OnPress([this, key = choice.key] {
                          context().open({place::kCategory, JoinParts({key, "add"})});
                        });
                      }});
    }
    choices_->Show(rows);
    more_->Show(rowsHeld_.end());
  }

  // The address that was made and, once drawn, its login's password. A device that can't
  // make or show one says so on the row.
  void DrawCreated() {
    const urnet::SidecarMailNewCategory made = *created_;
    std::vector<KeyedRows::Item> rows;
    rows.push_back({"address", made.address, [this, made](Row& row) {
                      row.SetTitle(AddressText(made.address));
                      row.ShowWhole();
                      row.SetAction(
                          {T_("copy", "Copy"), [this, made] { CopyText(*this, made.address); }});
                    }});
    if (made.has_password && !password_.empty()) {
      rows.push_back({"text", "shown", [this](Row& row) {
                        row.add_css_class("ur-bn-secret");
                        row.SetTitle(AddressText(password_));
                        row.ShowWhole();
                        row.SetAction(
                            {T_("copy", "Copy"), [this] { CopyText(*this, password_, true); }});
                      }});
    } else if (!made.login_missing) {
      const bool running = Running(made.password_task);
      const std::string state = running ? "running" : made.can_add_password ? "offers" : "off";
      rows.push_back({"password", state, [this, running, made](Row& row) {
                        row.SetTitle(T_("password_label", "Password"));
                        row.SetBusy(running);
                        if (running) return;
                        if (made.can_add_password) {
                          row.SetNote("");
                          row.SetAction(
                              {T_("create", "Create"), [this] {
                                 Act([](const NewCategory& category) { category.addPassword(); });
                               }});
                        } else {
                          row.SetValue("");
                          row.SetOff(T_("sidecar_state_unavailable", "Not available right now"));
                        }
                      }});
    }
    rows_->Show(rows);
    missing_->set_visible(made.login_missing);
    ShowSaid(*madeSaid_, TaskText(made.password_task, {Unconfirmed(), Refusal}));
  }

  // The password that was made is asked for once, and gone with the page's sight.
  void ReadPassword() {
    if (!created_->has_password) {
      asked_ = false;
      password_.clear();
      return;
    }
    if (asked_ || !category_) return;
    asked_ = true;
    const auto main = context().host.loops().main;
    Act([this, main, alive = std::weak_ptr<bool>(alive_)](const NewCategory& category) {
      const std::string text = category.newPassword();
      main([this, alive, text] {
        if (alive.expired() || !asked_ || !created_) return;
        password_ = text;
        DrawCreated();
      });
    });
  }

  ControllerHolder<NewCategory, NewCategorySnapshot>* category_ = nullptr;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  HeldRows<urnet::SidecarMailCategoryChoice> rowsHeld_;
  std::optional<urnet::SidecarMailNewCategory> created_;
  std::string label_;
  std::string password_;
  LostNetwork lost_;
  bool asked_ = false;

  Gtk::Box* elsewhere_ = nullptr;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  MessageCard* vault_ = nullptr;
  Column* made_ = nullptr;
  KeyedRows* rows_ = nullptr;
  Gtk::Label* missing_ = nullptr;
  Gtk::Label* madeSaid_ = nullptr;
  Column* form_ = nullptr;
  TextField* site_ = nullptr;
  Gtk::Label* existing_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  KeyedRows* choices_ = nullptr;
  MoreRows* more_ = nullptr;
  Gtk::Box foot_{Gtk::Orientation::VERTICAL, 8};
  Gtk::Label* said_ = nullptr;
  Gtk::Button* create_ = nullptr;
  Gtk::Button* open_ = nullptr;
  Drawn<bool> drawnFoot_;
  Drawn<std::string> drawnElsewhere_;
};

}  // namespace

Screen* MakeNewCategory(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<NewCategoryScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewNewCategory(const ScreenContext& context, const std::string& category) {
  auto* screen = Gtk::make_managed<NewCategoryScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<NewCategorySnapshot>(category);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
