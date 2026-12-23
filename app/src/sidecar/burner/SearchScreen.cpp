// Search (B5): the mail and categories that match what the person types, in the place it
// was opened from until they widen it, and what older mail needs before it is searched.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <utility>
#include <vector>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using Search = urnet::SidecarMailSearchViewController;
using SearchSnapshot = urnet::SidecarMailSearchSnapshot;
using Match = urnet::SidecarMailMatch;
using Scope = urnet::SidecarMailSearchScope;

// what of the chips is the place, beside the times
constexpr const char* kWhere = "where";

bool Running(const std::optional<urnet::SidecarMailTask>& task) {
  return task && task->state == urnet::SidecarMailTaskRunning;
}

// Where the search looks: every inbox, or one place.
class ScopeSheet : public Sheet {
 public:
  ScopeSheet(Gtk::Widget& over, std::function<void(const Scope& scope)> choose)
      : Sheet(over, T_("burner_search_inboxes_categories", "Inboxes and categories")),
        choose_(std::move(choose)) {
    rows_ = Gtk::make_managed<KeyedRows>();
    column().append(*rows_);
  }

  void Show(const std::vector<Scope>& scopes, const SearchSnapshot& now) {
    std::vector<KeyedRows::Item> rows;
    const bool everywhere =
        now.address.empty() && now.group_repo_id.empty() && now.category.empty();
    rows.push_back({" all", everywhere ? "on" : "", [this, everywhere](Row& row) {
                      row.SetTitle(T_("burner_search_all", "Search all inboxes"));
                      row.SetChoice(everywhere);
                      row.OnPress([this] { choose_(Scope{}); });
                    }});
    for (const Scope& scope : scopes) {
      const bool chosen = !everywhere && scope.address == now.address &&
                          scope.group_repo_id == now.group_repo_id &&
                          scope.category == now.category;
      rows.push_back({scope.key, std::to_string(scope.version) + (chosen ? "on" : ""),
                      [this, scope, chosen](Row& row) {
                        row.SetTitle(AddressText(scope.name));
                        row.SetChoice(chosen);
                        row.OnPress([this, scope] { choose_(scope); });
                      }});
    }
    rows_->Show(rows);
  }

 private:
  const std::function<void(const Scope&)> choose_;
  KeyedRows* rows_ = nullptr;
};

class SearchScreen : public Screen {
 public:
  explicit SearchScreen(const ScreenContext& context)
      : Screen(context, T_("burner_search_title", "Search")),
        scope_(std::make_shared<SharedText>(route().argument)),
        typed_(std::make_shared<SharedText>()) {
    EnsureBurnerCss();
    page_ = Gtk::make_managed<Column>();
    page_->set_margin(0);
    read_ = Gtk::make_managed<ReadBox>(*page_, 4);
    read_->OnRetry([this] { Act([](const Search& search) { search.refresh(); }); });
    column().AddBlock(*read_);

    field_ = MakeSearch(T_("burner_search_hint", "Search mail and categories"),
                        [this](const std::string& text) {
                          typed_->Set(text);
                          Act([text](const Search& search) { search.setText(text); });
                        });
    page_->AddBlock(*field_);
    filters_ = Gtk::make_managed<Filters>(T_("burner_search_title", "Search"),
                                          [this](const std::string& chip) { Toggle(chip); });
    page_->AddBlock(*filters_);
    status_ = page_->AddNote({});
    error_ = Gtk::make_managed<MessageCard>();
    page_->AddCard(*error_);
    group_ = Gtk::make_managed<MessageCard>();
    group_->Say(T_("burner_group_unavailable", "Group isn’t available."));
    page_->AddCard(*group_);
    asks_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
    page_->AddBlock(*asks_);
    waiting_ = Gtk::make_managed<MessageCard>();
    page_->AddCard(*waiting_);
    categories_ = Gtk::make_managed<KeyedRows>();
    page_->AddCard(*categories_);
    matches_ = Gtk::make_managed<Column>();
    matches_->set_margin(0);
    page_->AddBlock(*matches_);
    more_ = Gtk::make_managed<MoreRows>(
        [this] { Act([](const Search& search) { search.loadMore(); }); });
    page_->AddBlock(*more_);
    searching_ = MakeSkeletonRows(3);
    page_->AddBlock(*searching_);
    notes_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    page_->AddBlock(*notes_);
    none_ = Gtk::make_managed<MessageCard>();
    none_->Say(T_("burner_search_no_matches", "No matches in the mail searched."));
    page_->AddCard(*none_);
    older_ = MakeButton(ButtonKind::Secondary,
                        {T_("burner_search_older", "Search older mail"),
                         [this] { Act([](const Search& search) { search.searchOlder(); }); }});
    page_->AddBlock(*older_);
    // the field has the keyboard as the page opens
    signal_map().connect([this] {
      if (!std::exchange(began_, true)) {
        Glib::signal_idle().connect_once(
            sigc::track_object([this] { field_->grab_focus(); }, *this));
      }
    });
  }
  ~SearchScreen() override {
    // what was typed is gone once the person leaves
    Act([](const Search& search) { search.clear(); });
  }

  void Connect() {
    search_ = &Hold<Search, SearchSnapshot>(
        [scope = scope_, typed = typed_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          Search search = sidecar.openMailSearchViewController(api);
          if (!search) return search;
          const std::string to = scope->Get();
          search.setScope(PartOf(to, 0), PartOf(to, 2), PartOf(to, 1));
          const std::string text = typed->Get();
          if (!text.empty()) search.setText(text);
          return search;
        },
        [this](const SearchSnapshot* snapshot) { Draw(snapshot); });
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const SearchSnapshot* snapshot) {
    if (!snapshot) {
      scopeSheet_.Drop();
      scopes_.Clear();
      rows_.Clear();
      read_->Show(ViewOf(std::nullopt, {}));
      return;
    }
    held_ = *snapshot;
    scopes_.Take(snapshot->scope_list, snapshot->scopes);
    rows_.Take(snapshot->list, snapshot->matches);
    ReadWords words;
    words.empty = T_("burner_search_unavailable", "Search is unavailable right now.");
    words.failed = T_("burner_search_unavailable", "Search is unavailable right now.");
    words.unavailable = T_("burner_search_unavailable", "Search is unavailable right now.");
    read_->Show(ViewOf(snapshot->read, words));
    DrawField();
    DrawAsks();
    DrawFound();
    DrawEnd();
    if (scopeSheet_.get()) scopeSheet_.get()->Show(scopes_.rows(), held_);
  }

 private:
  void Act(std::function<void(const Search&)> act) {
    if (search_) search_->Act(std::move(act));
  }

  // ---- what is searched, and where ----
  void Toggle(const std::string& chip) {
    if (chip == kWhere) {
      ChooseScope();
      return;
    }
    // the time that is on goes off: any time
    const std::string time = chip == held_.time ? urnet::SidecarMailSearchAnyTime : chip;
    Act([time](const Search& search) { search.setTime(time); });
  }

  void ChooseScope() {
    ScopeSheet& sheet = scopeSheet_.Open({}, *this, [this](const Scope& scope) {
      scopeSheet_.get()->close();
      scope_->Set(JoinParts({scope.address, scope.category, scope.group_repo_id}));
      Act([scope](const Search& search) {
        search.setScope(scope.address, scope.group_repo_id, scope.category);
      });
    });
    sheet.Show(scopes_.rows(), held_);
    // the chip is on for the place that is searched, and not for its press
    ShowChips();
  }

  void ShowChips() {
    std::set<std::string> on;
    if (!held_.scope_name.empty()) on.insert(kWhere);
    if (!held_.time.empty()) on.insert(held_.time);
    filters_->Show(
        {{kWhere, held_.scope_name.empty() ? Glib::ustring(T_("burner_search_inboxes_categories",
                                                              "Inboxes and categories"))
                                           : Glib::ustring(AddressText(held_.scope_name))},
         {urnet::SidecarMailSearchWeek, T_("burner_search_past_week", "Past week")},
         {urnet::SidecarMailSearchMonth, T_("burner_search_past_month", "Past month")},
         {urnet::SidecarMailSearchYear, T_("burner_search_past_year", "Past year")}},
        on);
  }

  void DrawField() {
    const std::string hint =
        held_.scope_name.empty()
            ? std::string(T_("burner_search_hint", "Search mail and categories"))
            : Format(T_("burner_search_one", "Search {}"), AddressText(held_.scope_name));
    if (drawnHint_.Changes(hint)) field_->set_placeholder_text(hint);
    ShowChips();
  }

  // Typed text, as against none: only then is there anything to say of a search.
  bool Asked() const { return held_.text.find_first_not_of(" \t\n") != std::string::npos; }

  // ---- what the search waits for ----
  void DrawAsks() {
    const Action retry{T_("retry", "Retry"),
                       [this] { Act([](const Search& search) { search.refresh(); }); }};
    error_->set_visible(!held_.error_id.empty());
    if (error_->get_visible())
      error_->Say(T_("burner_search_unavailable", "Search is unavailable right now."), retry);
    group_->set_visible(held_.group_unavailable);
    waiting_->set_visible(!held_.waiting.empty());
    if (held_.waiting == "update") {
      waiting_->Say(T_("burner_search_update", "Update the app to search this mail."));
    } else if (!held_.waiting.empty()) {
      waiting_->Say(T_("sidecar_state_offline", "Offline. Reconnecting…"), retry);
    }
    const std::string stamp = (held_.notice ? StampOf(*held_.notice) : std::string()) + "\n" +
                              (held_.download ? StampOf(*held_.download) : std::string());
    if (!drawnAsks_.Changes(stamp)) return;
    while (auto* child = asks_->get_first_child()) asks_->remove(*child);
    if (held_.notice) AskMember(*held_.notice);
    if (held_.download) AskDownload(*held_.download);
    asks_->set_visible(held_.notice || held_.download);
  }

  // Another person's device: who has it, whose inbox it would search, and that it sees
  // the words typed.
  void AskMember(const urnet::SidecarMailSearchNotice& notice) {
    const bool running = Running(notice.task);
    const auto answer = [this, number = notice.number](bool allow) {
      return [this, number, allow] {
        Act([number, allow](const Search& search) { search.answerNotice(number, allow); });
      };
    };
    AttentionParts parts;
    parts.title = T_("burner_search_older", "Search older mail");
    if (notice.can_allow) {
      parts.text = Format(T_("burner_search_notice",
                             "Search more asks {0} ({1}) to search {2} for you. The device "
                             "sees only the words you search for in that shared inbox."),
                          SanitizeExternalDisplayText(notice.device),
                          SanitizeExternalDisplayText(notice.member), AddressText(notice.inbox));
      parts.actions.push_back({T_("burner_search_title", "Search"), answer(true), false, !running});
    } else {
      parts.text = T_("burner_search_notice_unavailable",
                      "Burner couldn’t identify the shared inboxes for this indexer.");
    }
    parts.actions.push_back(
        {T_("burner_search_own_devices", "Only my devices"), answer(false), false, !running});
    asks_->append(*MakeAttention(parts));
    if (notice.task && (notice.task->state == urnet::SidecarMailTaskRefused ||
                        notice.task->state == urnet::SidecarMailTaskUnknown)) {
      auto* again = MakeNote(T_("please_try_again", "Please try again."));
      again->set_margin(0);
      asks_->append(*again);
    }
  }

  void AskDownload(const urnet::SidecarMailSearchDownload& download) {
    AttentionParts parts;
    parts.title = T_("burner_search_older", "Search older mail");
    parts.text = JoinFacts({T_("burner_search_metered",
                               "Searching older mail needs a download over this metered "
                               "connection."),
                            FormatByteCountCompact(download.byte_count)});
    parts.actions.push_back(
        {T_("burner_search_download", "Download and search"),
         [this, number = download.number, bytes = download.byte_count] {
           Act([number, bytes](const Search& search) { search.allowDownload(number, bytes); });
         }});
    asks_->append(*MakeAttention(parts));
  }

  // ---- what it found ----
  void DrawFound() {
    std::string status;
    if (Asked() && (held_.done || held_.searching || !rows_.empty())) {
      std::string by;
      if (held_.remote == urnet::SidecarSearchRemoteStateAnswered ||
          held_.remote == urnet::SidecarSearchRemoteStatePartial) {
        by = T_("burner_search_indexer_answered", "Indexer answered");
      } else if (held_.remote == urnet::SidecarSearchRemoteStateFallback ||
                 held_.remote == urnet::SidecarSearchRemoteStateOff) {
        by = T_("burner_search_fallback_local", "Searching older mail on this device");
      }
      status =
          JoinFacts({held_.older ? T_("burner_search_older_status", "Older mail")
                                 : T_("burner_search_recent", "Recent mail on this device"),
                     by,
                     rows_.empty() ? std::string()
                                   : Format(T_("burner_search_matches", "Matches shown: {}"),
                                            CountText(static_cast<int64_t>(rows_.rows().size())))});
    }
    ::urnw::kit::SetTextOrCollapse(*status_, status);
    // a screen reader hears how many there are once, when the search is done
    if (Asked() && held_.done && !held_.searching &&
        told_.Changes(held_.text + "\n" + held_.time + "\n" + held_.scope_name +
                      (held_.older ? "\n" : ""))) {
      Announce(
          *this,
          rows_.empty()
              ? Glib::ustring(T_("burner_search_no_matches", "No matches in the mail searched."))
              : Glib::ustring(Format(T_("burner_search_matches", "Matches shown: {}"),
                                     CountText(static_cast<int64_t>(rows_.rows().size())))));
    }

    std::vector<KeyedRows::Item> found;
    if (held_.categories) {
      for (const Scope& category : *held_.categories) {
        found.push_back(
            {category.key, category.name + "\n" + category.category, [this, category](Row& row) {
               row.SetTitle(SanitizeExternalDisplayText(category.name));
               row.SetGo();
               row.OnPress([this, label = category.category] {
                 context().open({place::kCategory, label});
               });
             }});
      }
    }
    categories_->Show(found);

    // one card, or one to each inbox under its name; a card that stays keeps its rows
    size_t used = 0;
    const auto& rows = rows_.rows();
    for (size_t start = 0; start < rows.size();) {
      size_t end = held_.grouped ? start : rows.size();
      while (end < rows.size() && rows[end].inbox_name == rows[start].inbox_name) end += 1;
      if (used == cards_.size()) {
        Section section;
        section.title = matches_->AddTitle("");
        section.rows = Gtk::make_managed<KeyedRows>();
        matches_->AddCard(*section.rows);
        cards_.push_back(section);
      }
      const Section& section = cards_[used++];
      const std::string name = held_.grouped ? AddressText(rows[start].inbox_name) : std::string();
      section.title->set_visible(!name.empty());
      section.title->set_text(name);
      std::vector<KeyedRows::Item> items;
      for (size_t at = start; at < end; ++at) items.push_back(ItemOf(rows[at]));
      section.rows->Show(items);
      start = end;
    }
    for (size_t at = used; at < cards_.size(); ++at) {
      cards_[at].title->set_visible(false);
      cards_[at].rows->Show({});
    }
    more_->Show(rows_.end());
  }

  KeyedRows::Item ItemOf(const Match& match) {
    return {match.key, std::to_string(match.version) + (held_.grouped ? "g" : ""),
            [this, match, grouped = held_.grouped](Row& row) {
              const std::string name = SanitizeExternalDisplayText(match.sender_name);
              const std::string sender = name.empty() ? AddressText(match.sender_address) : name;
              row.SetTitle(sender.empty() ? std::string(T_("burner_no_sender", "Unknown sender"))
                                          : sender);
              std::string lines = match.subject.empty()
                                      ? std::string(T_("burner_no_subject", "No subject"))
                                      : SanitizeExternalDisplayText(match.subject);
              if (!match.snippet.empty())
                lines += "\n" + SanitizeExternalDisplayText(match.snippet);
              const std::string facts = JoinFacts(
                  {StateText(match), grouped ? std::string() : AddressText(match.inbox_name)});
              if (!facts.empty()) lines += "\n" + facts;
              row.SetNote(lines);
              auto* circle = Gtk::make_managed<SenderCircle>();
              circle->Show(match.sender_initial, match.sender_color);
              row.SetIcon(*circle);
              row.SetValue(match.time_millis > 0 ? MailTime(match.time_millis, {}) : std::string());
              row.OnPress([this, id = match.message_id] { context().open({place::kMessage, id}); });
            }};
  }

  static std::string StateText(const Match& match) {
    if (match.state == urnet::SidecarSearchHitNear) {
      return JoinFacts({T_("burner_search_close_match", "Close match"),
                        SanitizeExternalDisplayText(match.correction)});
    }
    if (match.state == urnet::SidecarSearchHitVerified) {
      return match.by.empty() ? std::string()
                              : Format(T_("burner_search_verified_by", "Verified by {}"),
                                       SanitizeExternalDisplayText(match.by));
    }
    if (match.state == urnet::SidecarSearchHitConfirmed) return {};
    return T_("burner_search_possible_match", "Possible match");
  }

  // ---- what was not looked at, that there was nothing, and the way to older mail ----
  void DrawEnd() {
    searching_->set_visible(held_.searching && rows_.empty());
    std::vector<std::string> notes;
    if (held_.indexer_offline && Asked()) {
      notes.push_back(held_.indexer_offline_name.empty()
                          ? std::string(T_("burner_search_indexer_offline", "Indexer is offline"))
                          : Format(T_("burner_search_device_offline", "{} is offline"),
                                   SanitizeExternalDisplayText(held_.indexer_offline_name)));
    }
    if (held_.unmatched_by) {
      for (const std::string& name : *held_.unmatched_by) {
        notes.push_back(Format(T_("burner_search_unmatched_by", "No match found by {}"),
                               SanitizeExternalDisplayText(name)));
      }
    }
    if (held_.limited && !held_.group_unavailable) {
      notes.push_back(T_("burner_search_scope_limited", "Some mail isn’t covered by this search."));
    }
    if (drawnNotes_.Changes(notes)) {
      while (auto* child = notes_->get_first_child()) notes_->remove(*child);
      for (const std::string& words : notes) {
        notes_->append(*MakeNote(words));
      }
      notes_->set_visible(!notes.empty());
    }
    const bool categories = held_.categories && !held_.categories->empty();
    none_->set_visible(held_.done && rows_.empty() && !categories && held_.error_id.empty() &&
                       held_.waiting.empty() && !held_.download && !held_.limited);
    older_->set_visible(held_.can_search_older);
  }

  struct Section {
    Gtk::Label* title = nullptr;
    KeyedRows* rows = nullptr;
  };

  // what a controller opened anew goes on with: the place, and the words
  const std::shared_ptr<SharedText> scope_;
  const std::shared_ptr<SharedText> typed_;
  ControllerHolder<Search, SearchSnapshot>* search_ = nullptr;
  SearchSnapshot held_;
  HeldRows<Match> rows_;
  HeldRows<Scope> scopes_;
  bool began_ = false;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  Gtk::SearchEntry* field_ = nullptr;
  Filters* filters_ = nullptr;
  Gtk::Label* status_ = nullptr;
  MessageCard* error_ = nullptr;
  MessageCard* group_ = nullptr;
  Gtk::Box* asks_ = nullptr;
  MessageCard* waiting_ = nullptr;
  KeyedRows* categories_ = nullptr;
  Column* matches_ = nullptr;
  std::vector<Section> cards_;
  MoreRows* more_ = nullptr;
  Gtk::Widget* searching_ = nullptr;
  Gtk::Box* notes_ = nullptr;
  MessageCard* none_ = nullptr;
  Gtk::Button* older_ = nullptr;
  SheetSlot<ScopeSheet> scopeSheet_;
  Drawn<std::string> drawnHint_;
  Drawn<std::string> told_;
  Drawn<std::string> drawnAsks_;
  Drawn<std::vector<std::string>> drawnNotes_;
};

}  // namespace

Screen* MakeSearchScreen(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<SearchScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewSearch(const ScreenContext& context, const std::string& search) {
  auto* screen = Gtk::make_managed<SearchScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<SearchSnapshot>(search);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
