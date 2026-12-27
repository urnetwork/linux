// A list of mail: every inbox together (B3), one inbox or a group's (B4, B20), a
// category's (B14). Its folders, what it can be narrowed to, and what became of the
// last change with its undo. A press opens a message (B12).
// SPDX-License-Identifier: MPL-2.0
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/WindowedList.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "sidecar/burner/EditInboxSheet.hpp"
#include "sidecar/burner/MailRow.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using Mail = urnet::SidecarMailListViewController;
using MailSnapshot = urnet::SidecarMailListSnapshot;

constexpr int kEdge = 16;

class MailListScreen : public Screen {
 public:
  MailListScreen(const ScreenContext& context, SharedPtr shared)
      : Screen(context, FirstTitle(context.route)), shared_(std::move(shared)) {
    EnsureBurnerCss();
    head_ = Gtk::make_managed<Column>();
    head_->set_margin(kEdge);
    head_->SetUnder(0);  // a day's name brings its own room
    search_ = Gtk::make_managed<Row>();
    search_->ShowWhole();
    search_->SetIcon("system-search-symbolic");
    search_->OnPress([this] { this->context().open({place::kSearch, SearchPlace()}); });
    auto* searches = head_->AddGroup();
    searches->Add(*search_);
    filters_ = Gtk::make_managed<Filters>(FirstTitle(context.route),
                                          [this](const std::string& id) { PickFolder(id); });
    head_->AddBlock(*filters_);
    addresses_ = Gtk::make_managed<Filters>(T_("burner_all_inboxes", "All inboxes"),
                                            [this](const std::string& id) { PickAddress(id); });
    head_->AddBlock(*addresses_);
    facts_ = head_->AddNote({});
    senders_ = head_->AddGroup();
    auto* review = Gtk::make_managed<Row>(T_("burner_cleanup_spam", "Review senders"));
    review->SetGo();
    review->OnPress([this] { this->context().open({place::kCleanup, "spam"}); });
    senders_->Add(*review);
    unreadable_ =
        head_->AddNote(T_("burner_unreadable", "Some mail here can’t be read on this device."));
    trash_ = head_->AddNote({});
    unerased_ = head_->AddNote({});
    for (Gtk::Label* note : {facts_, unreadable_, trash_, unerased_}) {
      // at the edge of the rows, which are on no card here
      note->set_margin_start(0);
      note->set_margin_end(0);
    }
    for (Gtk::Widget* part :
         std::initializer_list<Gtk::Widget*>{filters_, facts_, senders_, unreadable_, trash_,
                                             unerased_}) {
      part->set_visible(false);
    }

    list_ = Gtk::make_managed<WindowedList<urnet::SidecarMailRow>>(ListWindow::Newest::Top,
                                                                   FirstTitle(context.route));
    list_->failed = T_("burner_more_failed", "Couldn’t load more mail.");
    list_->make = [this] {
      auto* row = Gtk::make_managed<MailRow>();
      row->onOpen = [this](const std::string& key) {
        this->context().open({place::kMessage, key});
      };
      row->onNotSpam = [this](const std::string& key) {
        Act([key](const Mail& mail) { mail.change(urnet::SidecarMailChangeNotSpam, key); });
      };
      return row;
    };
    list_->draw = [](Gtk::Widget& row, const urnet::SidecarMailRow& mail, const std::string& mark) {
      const std::string day = DayMarks::DayOf(mark);
      static_cast<MailRow&>(row).Show(mail, day, DayMarks::IsFirst(mark) ? DayText(day) : "",
                                      false);
    };
    list_->onOlder = [this] { Act([](const Mail& mail) { mail.loadOlder(); }); };
    list_->onNewer = [this] { Act([](const Mail& mail) { mail.loadNewer(); }); };
    list_->onAtNewest = [this](bool at) { Act([at](const Mail& mail) { mail.setAtNewest(at); }); };
    list_->set_vexpand(true);
    // it goes with the rows as they are read, however much of it there is
    waits_ = Gtk::make_managed<WaitingMail>();
    none_ = Gtk::make_managed<Column>();
    none_->SetUnder(0);
    none_->AddNote(T_("burner_no_mail", "No mail here yet"));
    auto* over = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    over->set_margin_start(kEdge);
    over->set_margin_end(kEdge);
    over->append(*waits_);
    over->append(*none_);
    none_->set_visible(false);
    list_->SetHead(*over);

    // what stands over the list, or in its place, keeps the page's column: the rows
    // themselves reach from side to side
    read_ = Gtk::make_managed<ReadBox>(*Gtk::make_managed<Gtk::Box>(), 6);
    read_->set_margin_end(kEdge);
    read_->OnRetry([this] { Act([](const Mail& mail) { mail.refresh(); }); });

    auto* body = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    gtk_box_append(body->gobj(), Clamped(*head_));
    place_ = Clamped(*read_);
    gtk_box_append(body->gobj(), place_);
    body->append(*list_);
    SetBody(*body);
    ShowRead(ReadView{});
    DrawSearch({});

    further_ = Gtk::make_managed<Gtk::Box>();
    auto* look = MakeButton(ButtonKind::Secondary,
                            {T_("burner_look_further", "Look further back"),
                             [this] { Act([](const Mail& mail) { mail.lookFurther(); }); }});
    look->set_hexpand(true);
    further_->append(*look);
    notice_ = Gtk::make_managed<NoticeBar>();
    notice_->onUndo = [this](int64_t number) {
      Act([number](const Mail& mail) { mail.undo(number); });
    };
    notice_->onDismiss = [this](int64_t number) {
      Act([number](const Mail& mail) { mail.dismissNotice(number); });
    };
    notice_->onReport = [this](int64_t number, bool report) {
      Act([number, report](const Mail& mail) { mail.answerSpamReport(number, report); });
    };
    notice_->onApproval = [this](const std::string& id) {
      this->context().open(Route{"pending_approvals", id});
    };
    foot_.append(*notice_);
    foot_.append(*further_);
  }
  ~MailListScreen() override {
    if (shared_ && shared_->list == this) {
      shared_->list = nullptr;
      shared_->neighbor = nullptr;
    }
  }

  void Connect() {
    mail_ = &Hold<Mail, MailSnapshot>(
        [route = route()](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          Mail mail = sidecar.openMailListViewController(api);
          if (!mail) return mail;
          const std::string first = PartOf(route.argument, 0);
          const std::string repo = PartOf(route.argument, 1);
          if (route.screen == place::kAllInboxes) {
            mail.showAllInboxes();
          } else if (route.screen == place::kCategoryInbox) {
            mail.showCategory(first);
          } else if (repo.empty()) {
            mail.showInbox(first);
          } else {
            mail.showGroup(first, repo);
          }
          return mail;
        },
        [this](const MailSnapshot* snapshot) { Draw(snapshot); },
        [](const Mail& mail) {
          const Zone zone = LocalZone();
          mail.setTimeZone(zone.name, zone.offsetSeconds);
        });
    // the message opened from here asks for the ones beside it
    shared_->list = this;
    shared_->neighbor = [this](const std::string& key, bool older,
                               std::function<void(std::string)> answer) {
      const auto main = context().host.loops().main;
      Act([key, older, answer = std::move(answer), main](const Mail& mail) {
        const std::string beside = mail.neighborKey(key, older);
        main([answer, beside] { answer(beside); });
      });
    };
  }
  void Alone() { ShowsWithoutSidecar(); }

  // Beside Burner's home when there is no way back to it.
  void OnCanGoBack(bool can) override {
    besideHome_ = !can;
    DrawBar(available_);
  }

#ifdef UR_DEVELOPER_SHELL
  void Edit(const std::string& snapshot) {
    edit_.Open({}, *this, PartOf(route().argument, 0), nullptr);
    const auto drawn = SnapshotOf<EditInboxSheet::EditSnapshot>(snapshot);
    edit_.get()->Show(drawn ? &*drawn : nullptr);
  }
#endif

  // `over`: mail that waits stands over the list, and over an empty folder's own words.
  void ShowRead(ReadView view, bool over = false) {
    none_->set_visible(over && view.body == ReadBody::Message);
    if (over) view.body = ReadBody::Content;
    const bool rows = view.body == ReadBody::Content;
    read_->Show(view);
    // over the rows it is one line at most, whose own edge is theirs
    read_->set_margin_start(rows ? 0 : kEdge);
    read_->set_margin_top(rows && view.stale == Staleness::None ? 0 : kGapBlock);
    list_->set_visible(rows);
    gtk_widget_set_vexpand(place_, rows ? FALSE : TRUE);
  }

  void Draw(const MailSnapshot* snapshot) {
    if (!snapshot) {
      ShowRead(ViewOf(std::nullopt, {}));
      return;
    }
    const urnet::SidecarReadState read = snapshot->read.value_or(urnet::SidecarReadState{});
    ReadWords words;
    words.empty = T_("burner_no_mail", "No mail here yet");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    if (read.error_id == urnet::SidecarMailErrorGroup) {
      words.unavailable = T_("burner_group_unavailable", "Group isn’t available.");
    } else if (read.error_id == urnet::SidecarMailErrorNoMail) {
      words.unavailable = T_("burner_not_ready", "Mail isn’t ready on this device yet.");
    } else if (snapshot->receiver && !snapshot->receiver->online &&
               snapshot->receiver->mode == urnet::SidecarMailPlaceElsewhere) {
      words.unavailable = ElsewhereText(snapshot->receiver);
    }
    const auto& waiting = ValuesOf(snapshot->waiting);
    const bool waits = (!waiting.empty() || snapshot->waiting_more) &&
                       (read.state == urnet::SidecarReadContent ||
                        read.state == urnet::SidecarReadEmpty);
    if (waits) {
      waits_->Show(waiting, snapshot->waiting_more);
    } else {
      waits_->Show({}, false);
    }
    ShowRead(ViewOf(snapshot->read, words), waits);

    manages_ = snapshot->can_manage && IsInbox();
    edits_ = snapshot->can_edit_inbox && IsInbox();
    folder_ = snapshot->folder;
    chip_ = snapshot->chip;
    if (!snapshot->name.empty() && route().screen != place::kAllInboxes) {
      SetTitle(InSentence(snapshot->name));
    }
    DrawBar(read.state != "unavailable");
    DrawSearch(snapshot->name);
    DrawPicker(*snapshot);
    DrawFacts(*snapshot);
    senders_->set_visible(folder_ == urnet::SidecarMailFolderSpam && manages_);
    unreadable_->set_visible(snapshot->unreadable);
    DrawTrash(snapshot->trash.value_or(urnet::SidecarMailTrash{}));
    DrawRows(*snapshot);

    const bool told = notice_->Show(snapshot->notice);
    // several pages held none of this list's mail: the person says whether to look on
    further_->set_visible(!told && snapshot->paused);
    if (drawnFoot_.Changes(told || snapshot->paused)) {
      SetFoot(told || snapshot->paused ? &foot_ : nullptr);
    }
    if (shared_ && snapshot->list) shared_->listed.emit();
  }

 private:
  struct Marked {
    std::optional<urnet::SidecarListWindow> list;
    std::optional<std::vector<urnet::SidecarMailRow>> rows;
    std::optional<std::vector<DayMarks::Edit>> texts;
  };

  static Glib::ustring FirstTitle(const Route& route) {
    if (route.screen == place::kAllInboxes) return T_("burner_all_inboxes", "All inboxes");
    if (route.screen == place::kCategoryInbox) return T_("burner_folder_inbox", "Inbox");
    return AddressText(PartOf(route.argument, 0));
  }

  bool IsInbox() const { return route().screen == place::kInbox; }
  void Act(std::function<void(const Mail&)> act) {
    if (mail_) mail_->Act(std::move(act));
  }

  // what a search from here looks in: an address, a category, a group's repo
  std::string SearchPlace() const {
    const std::string first = PartOf(route().argument, 0);
    if (route().screen == place::kAllInboxes) return {};
    if (route().screen == place::kCategoryInbox) return JoinParts({"", first});
    return JoinParts({first, "", PartOf(route().argument, 1)});
  }

  void DrawSearch(const std::string& name) {
    const std::string shown = !name.empty() ? name : IsInbox() ? PartOf(route().argument, 0) : name;
    search_->SetTitle(
        route().screen == place::kAllInboxes || shown.empty()
            ? Glib::ustring(T_("burner_search_all", "Search all inboxes"))
            : Glib::ustring(Format(T_("burner_search_one", "Search {}"), CalledText(shown))));
  }

  void DrawBar(bool available) {
    available_ = available;
    // a message from a category's address is the category's own page's to offer, and beside
    // Burner's home a message from any address is home's, whose button is in view
    const bool offered = route().screen == place::kAllInboxes && besideHome_;
    const bool writes = available && !offered && route().screen != place::kCategoryInbox;
    if (drawnWrites_.Changes(writes)) {
      SetBarAction(writes ? MakeIconButton("document-edit-symbolic",
                                           T_("burner_new_message", "New message"),
                                           [this] {
                                             context().open({place::kCompose,
                                                             IsInbox() ? PartOf(route().argument, 0)
                                                                       : std::string()});
                                           })
                          : nullptr);
    }
    if (route().screen == place::kAllInboxes || !drawnMenu_.Changes({manages_, edits_})) return;
    std::vector<Action> menu;
    if (edits_) menu.push_back({T_("burner_edit_inbox", "Edit inbox"), [this] { EditInbox(); }});
    if (manages_) {
      menu.push_back({T_("burner_mail_tools", "Mail tools"),
                      [this] { context().open({place::kMailTools, route().argument}); }});
    }
    menu.push_back({T_("burner_folder_trash", "Trash"),
                    [this] { ShowFolder(urnet::SidecarMailFolderTrash); }});
    SetMenu(menu);
  }

  // The folders of one list, and the addresses that All inboxes or a category can be
  // narrowed to.
  void DrawPicker(const MailSnapshot& snapshot) {
    std::vector<Option> folders;
    if (route().screen != place::kAllInboxes) {
      for (const char* folder : kFolders) {
        // the trash stands with them while it shows
        if (std::string(folder) == urnet::SidecarMailFolderTrash && folder_ != folder) continue;
        folders.push_back({folder, Say_(FolderWords(folder))});
      }
    }
    filters_->set_visible(!folders.empty());
    filters_->Show(folders, {folder_});
    std::vector<Option> addresses;
    if (snapshot.chips && !snapshot.chips->empty()) {
      addresses.push_back({"", T_("burner_all", "All")});
      for (const auto& chip : *snapshot.chips)
        addresses.push_back({chip.address, CalledText(chip.name)});
    }
    addresses_->set_visible(!addresses.empty());
    addresses_->Show(addresses, {chip_});
  }

  void PickFolder(const std::string& folder) {
    list_->JumpToNewest();
    if (folder == folder_) {
      // the one that shows goes back to its newest mail
      Act([](const Mail& mail) { mail.goToNewest(); });
    } else {
      ShowFolder(folder);
    }
  }

  void PickAddress(const std::string& address) {
    list_->JumpToNewest();
    Act([to = address == chip_ ? std::string() : address](const Mail& mail) { mail.narrow(to); });
  }

  void EditInbox() {
    // the list was the address's: the page goes with it, once the sheet is done
    const auto deleted = [back = context().back, alive = std::weak_ptr<bool>(alive_)] {
      Glib::signal_idle().connect_once([back, alive] {
        if (back && !alive.expired()) back();
      });
    };
    edit_.Open({}, *this, PartOf(route().argument, 0), deleted);
    edit_.get()->Connect(context().host);
  }

  void ShowFolder(const std::string& folder) {
    list_->JumpToNewest();
    Act([folder](const Mail& mail) { mail.showFolder(folder); });
  }

  void DrawFacts(const MailSnapshot& snapshot) {
    std::string kind;
    if (snapshot.inbox_kind == urnet::SidecarMailInboxMain) kind = T_("burner_inbox_main", "Main");
    if (snapshot.inbox_kind == urnet::SidecarMailInboxAgent)
      kind = T_("burner_inbox_agent", "One of your agents");
    const auto& unread = snapshot.unread;
    // an old list says so itself, with since when
    const bool fresh = !snapshot.read || snapshot.read->stale == urnet::SidecarStaleNone;
    const bool answered = snapshot.read && (snapshot.read->state == urnet::SidecarReadContent ||
                                            snapshot.read->state == urnet::SidecarReadEmpty);
    const std::string facts = JoinFacts(
        {snapshot.receiver && fresh ? ReceiverText(*snapshot.receiver) : std::string(), kind,
         snapshot.receives || !answered ? "" : T_("burner_not_receiving", "Not receiving mail"),
         unread && (unread->count > 0 || unread->more)
             ? std::string(T_("burner_unread_mark", "Unread")) + " " + UnreadText(*unread)
             : std::string()});
    facts_->set_text(facts);
    facts_->set_visible(!facts.empty());
  }

  // What wasn't erased for good in time, over the messages of Trash.
  void DrawTrash(const urnet::SidecarMailTrash& trash) {
    const Words words = TrashWords(trash.state, trash.elsewhere, !trash.device_name.empty());
    trash_->set_visible(words.key != nullptr);
    if (words.key)
      trash_->set_text(
          Format(Say_(words).c_str(), InSentence(SanitizeExternalDisplayText(trash.device_name))));
    unerased_->set_visible(trash.unerased_count > 0);
    unerased_->set_text(
        Format(TN_("burner_trash_unerased",
                   "{} deleted message couldn’t be erased completely. The app tries again every "
                   "day.",
                   "{} deleted messages couldn’t be erased completely. The app tries again every "
                   "day.",
                   trash.unerased_count),
               CountText(trash.unerased_count)));
  }

  void DrawRows(const MailSnapshot& snapshot) {
    if (!snapshot.list) return;
    std::optional<std::vector<std::string>> keys;
    if (snapshot.rows) {
      keys.emplace();
      for (const auto& row : *snapshot.rows) keys->push_back(row.key);
    }
    keys_.Take(snapshot.list, keys);
    std::vector<std::pair<std::string, int64_t>> days;
    if (snapshot.days) {
      for (const auto& day : *snapshot.days) days.emplace_back(day.day, day.count);
    }
    Marked marked{snapshot.list, snapshot.rows,
                  marks_.Take(keys_.rows(), days, snapshot.list->reset)};
    // it goes on when the person says so, and not as the end comes into view
    if (snapshot.paused) marked.list->has_older = false;
    list_->Show(marked);
  }

  const SharedPtr shared_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  ControllerHolder<Mail, MailSnapshot>* mail_ = nullptr;
  HeldRows<std::string> keys_;
  DayMarks marks_;
  bool manages_ = false;
  bool edits_ = false;
  std::string folder_ = "inbox";
  std::string chip_;

  Column* head_ = nullptr;
  Row* search_ = nullptr;
  Filters* filters_ = nullptr;
  Filters* addresses_ = nullptr;
  Gtk::Label* facts_ = nullptr;
  Group* senders_ = nullptr;
  Gtk::Label* unreadable_ = nullptr;
  Gtk::Label* trash_ = nullptr;
  Gtk::Label* unerased_ = nullptr;
  WindowedList<urnet::SidecarMailRow>* list_ = nullptr;
  WaitingMail* waits_ = nullptr;
  Column* none_ = nullptr;  // an empty folder's own words, under the mail that waits
  ReadBox* read_ = nullptr;
  GtkWidget* place_ = nullptr;
  Gtk::Box foot_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box* further_ = nullptr;
  NoticeBar* notice_ = nullptr;

  Drawn<bool> drawnFoot_;
  bool available_ = false;
  bool besideHome_ = false;
  Drawn<bool> drawnWrites_;
  Drawn<std::pair<bool, bool>> drawnMenu_;
  SheetSlot<EditInboxSheet> edit_;
};

}  // namespace

Screen* MakeMailList(const ScreenContext& context, const SharedPtr& shared) {
  auto* screen = Gtk::make_managed<MailListScreen>(context, shared);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewMailList(const ScreenContext& context, const std::string& mail) {
  return PreviewEditInbox(context, mail, {});
}

Screen* PreviewEditInbox(const ScreenContext& context, const std::string& mail,
                         const std::string& edit) {
  auto* screen = Gtk::make_managed<MailListScreen>(context, nullptr);
  screen->Alone();
  const auto drawn = SnapshotOf<MailSnapshot>(mail);
  screen->Draw(drawn ? &*drawn : nullptr);
  if (!edit.empty()) screen->Edit(edit);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
