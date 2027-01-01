// New group (B15): its address, what it is called, whether only its people see it, and
// the first of them.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "sidecar/burner/PeoplePicker.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using NewGroup = urnet::SidecarNewGroupViewController;
using NewGroupSnapshot = urnet::SidecarNewGroupSnapshot;

class NewGroupScreen : public Screen {
 public:
  explicit NewGroupScreen(const ScreenContext& context)
      : Screen(context, T_("burner_new_group", "New group")) {
    EnsureBurnerCss();
    page_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*page_, 4);
    read_->OnRetry([this] { Act([](const NewGroup& group) { group.refresh(); }); });
    column().AddBlock(*read_);

    elsewhere_ = Gtk::make_managed<Gtk::Box>();
    page_->AddBlock(*elsewhere_);
    unavailable_ = Gtk::make_managed<MessageCard>();
    unavailable_->Say(T_("burner_unavailable", "Mail isn’t available right now."));
    page_->AddCard(*unavailable_);
    made_ = page_->AddGroup();
    madeRow_ = Gtk::make_managed<Row>();
    made_->Add(*madeRow_);
    partial_ = page_->AddNote(T_("burner_group_partial", "Some people couldn’t be added."));

    form_ = MakeInner();
    page_->AddBlock(*form_);
    address_ = Gtk::make_managed<AddressField>();
    address_->onEdit = [this](const std::string& text) {
      Act([text](const NewGroup& group) { group.editAddress(text); });
    };
    address_->onCheckAgain = [this] { Act([](const NewGroup& group) { group.refresh(); }); };
    address_->onCreate = [this] { Create(); };
    address_->onApprovals = [this] { this->context().open(Route{"pending_approvals"}); };
    form_->AddBlock(*address_);
    name_ = Gtk::make_managed<TextField>(T_("burner_inbox_name", "Name in Burner"));
    name_->onEdit = [this](const std::string& text) {
      Act([text](const NewGroup& group) { group.editName(text); });
    };
    form_->AddBlock(*name_);
    auto* card = form_->AddGroup();
    private_ = Gtk::make_managed<Row>(T_("burner_group_private", "Private group"));
    card->Add(*private_);
    form_->AddNote(T_("burner_group_new_line",
                      "One address for several people. Everyone in the group can read its mail "
                      "on their own devices."));
    form_->AddTitle(T_("burner_group_people_heading", "People"));
    picker_ = Gtk::make_managed<PeoplePicker>();
    picker_->onChoose = [this](const std::string& member, bool chosen) {
      Act([member, chosen](const NewGroup& group) { group.choosePerson(member, chosen); });
    };
    picker_->onSearch = [this](const std::string& query) {
      Act([query](const NewGroup& group) { group.searchPeople(query); });
    };
    picker_->onMore = [this] { Act([](const NewGroup& group) { group.loadMorePeople(); }); };
    picker_->onRefresh = [this] { Act([](const NewGroup& group) { group.refresh(); }); };
    picker_->onTeam = [this] { OpenTeam(this->context()); };
    form_->AddBlock(*picker_);

    create_ = MakeButton(ButtonKind::Primary,
                         {T_("burner_group_create", "Create group"), [this] { Create(); }});
    open_ = MakeButton(ButtonKind::Primary, {T_("burner_group_open", "Open group"), [this] {
                                               this->context().open({place::kGroup, created_});
                                             }});
    for (Gtk::Button* button : {create_, open_}) {
      button->set_hexpand(true);
      foot_.append(*button);
    }
  }

  void Connect() {
    group_ = &Hold<NewGroup, NewGroupSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openNewGroupViewController(api);
        },
        [this](const NewGroupSnapshot* snapshot) { Draw(snapshot); });
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const NewGroupSnapshot* snapshot) {
    if (!snapshot) {
      read_->Show(ViewOf(std::nullopt, {}));
      ShowFoot(false);
      return;
    }
    picker_->Show(snapshot->people, snapshot->people_list, snapshot->people_rows);
    ReadWords words;
    words.empty = T_("burner_mail_off", "Mail isn’t on for this network yet");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    const ReadView view = ViewOf(snapshot->read, words);
    read_->Show(view);

    created_ = snapshot->created ? snapshot->created->address : std::string();
    const bool made = !created_.empty();
    const bool elsewhere =
        !made && snapshot->receiver && snapshot->receiver->mode == urnet::SidecarMailPlaceElsewhere;
    const bool offered = !made && !elsewhere && snapshot->offered;
    SetTitle(made ? T_("burner_group_created", "Group created")
                  : T_("burner_new_group", "New group"));
    made_->set_visible(made);
    madeRow_->SetTitle(AddressText(created_));
    madeRow_->ShowWhole();
    partial_->set_visible(made && snapshot->created->failed_count > 0);
    elsewhere_->set_visible(elsewhere);
    unavailable_->set_visible(!made && !elsewhere && !offered);
    form_->set_visible(offered);
    if (elsewhere && drawnElsewhere_.Changes(StampOf(*snapshot->receiver))) {
      while (auto* child = elsewhere_->get_first_child()) elsewhere_->remove(*child);
      auto* attention = MakeMailElsewhere(
          snapshot->receiver, [this] { OpenPairing(context()); },
          [this] { OpenStoreIndexer(context()); });
      attention->set_hexpand(true);
      elsewhere_->append(*attention);
    }

    urnet::SidecarAddressForm form = snapshot->form.value_or(urnet::SidecarAddressForm{});
    // Create works for what the form and the people say together
    form.can_create = snapshot->can_create;
    address_->Show(form);
    name_->entry().set_sensitive(!form.creating);
    private_->SetSwitch(snapshot->private_, [this](bool on) {
      Act([on](const NewGroup& group) { group.setPrivate(on); });
    });
    private_->set_sensitive(!form.creating);
    ShowCreate(*create_, form, T_("burner_group_create", "Create group"));
    create_->set_visible(!made);
    open_->set_visible(made);
    ShowFoot(view.body == ReadBody::Content && (made || offered));
  }

 private:
  void Act(std::function<void(const NewGroup&)> act) {
    if (group_) group_->Act(std::move(act));
  }
  void Create() {
    Act([](const NewGroup& group) { group.create(); });
  }
  void ShowFoot(bool shows) {
    if (drawnFoot_.Changes(shows)) SetFoot(shows ? &foot_ : nullptr);
  }

  ControllerHolder<NewGroup, NewGroupSnapshot>* group_ = nullptr;
  std::string created_;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  Gtk::Box* elsewhere_ = nullptr;
  MessageCard* unavailable_ = nullptr;
  Group* made_ = nullptr;
  Row* madeRow_ = nullptr;
  Gtk::Label* partial_ = nullptr;
  Column* form_ = nullptr;
  AddressField* address_ = nullptr;
  TextField* name_ = nullptr;
  Row* private_ = nullptr;
  PeoplePicker* picker_ = nullptr;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 0};
  Gtk::Button* create_ = nullptr;
  Gtk::Button* open_ = nullptr;
  Drawn<bool> drawnFoot_;
  Drawn<std::string> drawnElsewhere_;
};

}  // namespace

Screen* MakeNewGroup(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<NewGroupScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewNewGroup(const ScreenContext& context, const std::string& group) {
  auto* screen = Gtk::make_managed<NewGroupScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<NewGroupSnapshot>(group);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
