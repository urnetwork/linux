// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/files/FileScreen.hpp"

#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/DiffLines.hpp"
#include "sidecar/bot/files/FileCard.hpp"
#include "sidecar/bot/goapps/GoSource.hpp"
#include "sidecar/burner/BurnerRules.hpp"

namespace urnw::sidecar::bot {
namespace {

enum Part { kFiles, kEditor, kConflict };

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string NameOf(const std::string& path) { return path.substr(path.rfind('/') + 1); }
std::string FolderOf(const std::string& path) {
  const size_t slash = path.rfind('/');
  return slash == std::string::npos ? "" : path.substr(0, slash);
}

// What was not done. Leaving and saving keep the draft, and say so.
std::string ProblemWords(const urnet::FileEditorView& view) {
  if (view.failed.empty()) return {};
  if (view.failed == urnet::FileEditorActSave || view.failed == urnet::FileEditorActDraft)
    return view.offline ? T_("bot_file_save_offline",
                             "Not saved: that device can’t be reached. Your changes are kept "
                             "here.")
                        : T_("bot_file_save_failed", "Not saved. Your changes are kept here.");
  if (view.failed == urnet::FileEditorActExport)
    return T_("bot_file_export_failed", "The copy wasn’t made.");
  return T_("load_failed", "Couldn't load. Check your connection and try again.");
}

// What stands between the person and this file, or where it is: the first that is true.
std::string StandsWords(const urnet::FileEditorView& view) {
  const auto& file = *view.file;
  const std::string changed = FileChangedWords(file);
  if (!view.waiter.empty())
    return JoinFacts(
        {T_("bot_file_wants", "An agent wants to change this file"), Shown(view.waiter)});
  if (!file.read_only.empty())
    return JoinFacts({T_("calendar_links_read_only", "Read only"), Shown(file.read_only)});
  if (file.state == "waiting") return T_("bot_file_waiting", "Waiting to save");
  if (view.dirty) return T_("bot_file_draft", "You have unsaved changes");
  if (file.state == "merged") return JoinFacts({T_("bot_file_merged", "Changes merged"), changed});
  return JoinFacts({Shown(FolderOf(file.path)), changed});
}

// What a route asks the editor for.
std::function<void(const urnet::FileEditorViewController&)> Asked(const Route& route) {
  const std::string& all = route.argument;
  const size_t slash = all.find('/');
  const std::string agent = all.substr(0, slash);
  const std::string rest = slash == std::string::npos ? "" : all.substr(slash + 1);
  if (route.screen == "T44") {
    const size_t end = rest.find('/');
    const std::string draft = rest.substr(0, end);
    const std::string path = end == std::string::npos ? "" : rest.substr(end + 1);
    return [=](const urnet::FileEditorViewController& c) { c.showDraft(path, agent, draft); };
  }
  if (route.screen == "file_line") {
    return [path = rest, line = std::strtoll(agent.c_str(), nullptr, 10)](
               const urnet::FileEditorViewController& c) { c.showLine(path, "", line); };
  }
  return [agent, rest, exact = route.screen == "T43"](const urnet::FileEditorViewController& c) {
    c.show(rest, agent, exact);
  };
}

}  // namespace

FileScreen::FileScreen(const ScreenContext& context)
    : Screen(context, T_("bot_file_which", "Which file?")),
      field_([this](int64_t start, int64_t end, const std::string& text, int64_t cursor) {
        Act([=, revision = revision_](const Controller& c) {
          c.editRange(revision, start, end, text, cursor);
        });
      }),
      document_(MakeDoor()),
      shows_(T_("file_doc_tools", "Formatting"),
             {{urnet::FileDocumentShowsPage, T_("file_doc_page", "Page")},
              {urnet::FileDocumentShowsText, T_("file_doc_text", "Text")}},
             [this](const std::string& id) {
               field_.Flush();
               document_.Flush();
               Act([on = id == urnet::FileDocumentShowsText](const Controller& c) {
                 c.showSource(on);
               });
             }) {
  EnsureBotCss();
  column().AddCard(failed_);

  // T46: the few that it may be, each with why, or all their names by the place they are in
  search_ = MakeSearch(T_("bot_sessions_search_action", "Search"),
                       [this](const std::string& text) {
                         typedWords_ = text;
                         if (settingWords_) return;
                         typed_ = true;
                         if (text.find_first_not_of(' ') == std::string::npos) return;
                         // names stand at each letter; the rest once the typing rests
                         Act([text](const Controller& c) { c.type(text); });
                       });
  search_->signal_activate().connect([this] {
    if (!view_.can_search || typedWords_.find_first_not_of(' ') == std::string::npos) return;
    Act([words = typedWords_, names = view_.names_only](const Controller& c) {
      c.search(words, names);
    });
  });
  column().AddBlock(*search_);
  column().AddCard(coverage_);
  column().AddBlock(looking_);
  none_ = column().AddNote({});
  column().AddBlock(files_);
  column().AddCard(more_);
  deletedFold_.SetOpen(false, true);
  column().AddBlock(deletedFold_);

  // T45: who changed it and when, both texts line by line, then what to do with the two
  column().AddCard(changedFile_);
  sides_ = column().AddNote("\u2212 " + Glib::ustring(T_("bot_file_yours", "Yours")) + "   + " +
                            T_("bot_file_theirs", "Theirs"));
  column().AddBlock(changes_);
  column().AddCard(choices_);

  // T44: the text, under one line for where it stands and the editor's tools
  auto* tools = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 4);
  stands_ = MakeWords({}, "ur-sc-detail", false);
  stands_->set_hexpand(true);
  stands_->set_valign(Gtk::Align::CENTER);
  tools->append(*stands_);
  shows_.set_valign(Gtk::Align::CENTER);
  shows_.set_visible(false);
  tools->append(shows_);
  const auto move = [this](bool forward) {
    field_.Flush();
    document_.Flush();
    // what was typed right now can be undone too, before a snapshot says so
    Act([forward](const Controller& c) { c.history(forward); });
  };
  undo_ = MakeIconButton("edit-undo-symbolic", T_("burner_undo", "Undo"), [move] { move(false); });
  redo_ = MakeIconButton("edit-redo-symbolic", T_("bot_file_redo", "Redo"), [move] { move(true); });
  find_ = MakeIconButton("edit-find-symbolic", T_("bot_sessions_search_action", "Search"),
                         [this] { Find(!finding_.get_visible()); });
  for (Gtk::Button* tool : {undo_, redo_, find_}) tools->append(*tool);
  findWords_ =
      MakeSearch(T_("bot_sessions_search_action", "Search"), [this](const std::string& words) {
        if (words != view_.find) Act([words](const Controller& c) { c.find(words, false); });
      });
  findWords_->set_hexpand(true);
  const auto advance = [this] {
    if (view_.can_advance) Act([words = view_.find](const Controller& c) { c.find(words, true); });
  };
  findWords_->signal_activate().connect(advance);
  findWords_->signal_stop_search().connect([this] { Find(false); });
  next_ = MakeButton(ButtonKind::Text, {T_("next", "Next"), advance});
  finding_.append(*findWords_);
  finding_.append(*next_);
  finding_.set_visible(false);
  field_.set_vexpand(true);
  editor_.set_margin(16);
  editor_.set_margin_top(8);
  editor_.append(*tools);
  editor_.append(finding_);
  documentTools_.set_visible(false);
  editor_.append(documentTools_);
  document_.set_visible(false);
  editor_.append(document_);
  editor_.append(field_);

  const auto save = [this] { Save(); };
  save_ = MakeButton(ButtonKind::Primary, {T_("save", "Save"), save});
  save_->reference();  // in the bar only while a file is open

  // the platform's own keys, wherever the focus is on the page
  auto keys = Gtk::ShortcutController::create();
  keys->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
  const auto on = [&](const char* trigger, std::function<void()> run) {
    keys->add_shortcut(Gtk::Shortcut::create(
        Gtk::ShortcutTrigger::parse_string(trigger),
        Gtk::CallbackAction::create([this, run](Gtk::Widget&, const Glib::VariantBase&) {
          if (part_ != kEditor) return false;
          run();
          return true;
        })));
  };
  on("<Control>z", [move] { move(false); });
  on("<Control><Shift>z|<Control>y", [move] { move(true); });
  on("<Control>f", [this] { Find(true); });
  on("<Control>s", [this, save] {
    if (view_.file && view_.file->read_only.empty()) save();
  });
  add_controller(keys);

  // the page is left: what was typed is kept as a draft, before the controller stops
  signal_unmap().connect(
      [this] {
        field_.Flush();
        document_.Flush();
        Act([](const Controller& c) { c.checkpoint(); });
      },
      false);
  holder_ = &Hold<FileEditor, FileShown>(
      [first = Asked(route())](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return FileEditor(sidecar.openFileEditorViewController(api), first);
      },
      [this](const FileShown* shown) { Draw(shown); });
}

FileScreen::~FileScreen() { save_->unreference(); }

void FileScreen::Act(std::function<void(const Controller&)> act) {
  ++acts_;
  if (!holder_) return;
  holder_->Act([act = std::move(act)](const FileEditor& editor) { act(editor.sdk()); });
}

template <typename Got>
void FileScreen::Ask(std::function<Got(const Controller&)> read,
                     std::function<void(const Got&)> then) {
  if (!holder_) return;
  holder_->Act([read = std::move(read), then = std::move(then), main = context().host.loops().main,
                alive = std::weak_ptr<bool>(alive_)](const FileEditor& editor) {
    main([then, alive, got = std::make_shared<const Got>(read(editor.sdk()))] {
      if (!alive.expired()) then(*got);
    });
  });
}

// The way of a document's parts to the sdk. What they read comes with the view of the same
// moment, since both are read in one go on the worker.
DocumentDoor FileScreen::MakeDoor() {
  using View = urnet::FileEditorView;
  struct Rows {
    urnet::FilePageRowList rows;
    View view;
  };
  struct Cells {
    urnet::FileGridRowList cells;
    View view;
  };
  DocumentDoor door;
  door.act = [this](std::function<void(const Controller&)> act) { Act(std::move(act)); };
  door.acts = [this] { return acts_; };
  door.rows = [this](int64_t from, int64_t count, auto then) {
#ifdef UR_DEVELOPER_SHELL
    if (isSample_) return then(sampleRows_, view_, acts_);
#endif
    Ask<Rows>(
        [from, count](const Controller& c) {
          return Rows{c.getPageRows(from, count).value_or(urnet::FilePageRowList()),
                      c.getView().value_or(View())};
        },
        [then, acts = acts_](const Rows& got) { then(got.rows, got.view, acts); });
  };
  door.cells = [this](int64_t from, int64_t count, int64_t fromColumn, int64_t columnCount,
                      auto then) {
#ifdef UR_DEVELOPER_SHELL
    if (isSample_) return then(sampleCells_, view_, acts_);
#endif
    Ask<Cells>(
        [=](const Controller& c) {
          return Cells{c.getGridRows(from, count, fromColumn, columnCount)
                           .value_or(urnet::FileGridRowList()),
                       c.getView().value_or(View())};
        },
        [then, acts = acts_](const Cells& got) { then(got.cells, got.view, acts); });
  };
  door.file = [this](std::function<void(const FileBytes&)> then) {
#ifdef UR_DEVELOPER_SHELL
    if (isSample_) return then(sampleFile_);
#endif
    Ask<FileBytes>([](const Controller& c) { return c.getFile(); }, std::move(then));
  };
  door.picture = [this](const std::string& key, std::function<void(const FileBytes&)> then) {
    Ask<FileBytes>([key](const Controller& c) { return c.getPicture(key); }, std::move(then));
  };
  door.copied = [this](std::function<std::string(const Controller&)> read,
                       std::function<void(const std::string&)> then) {
    Ask<std::string>(std::move(read), std::move(then));
  };
  return door;
}

void FileScreen::Save() {
  field_.Flush();
  document_.Flush();
  Act([](const Controller& c) { c.save(""); });
}

#ifdef UR_DEVELOPER_SHELL
void FileScreen::ShowSample(const FileShown& sample) {
  ShowsWithoutSidecar();
  Draw(&sample);
}

void FileScreen::ShowDocument(const FileShown& sample, const urnet::FilePageRowList& rows,
                              const urnet::FileGridRowList& cells, const FileBytes& file) {
  isSample_ = true;
  sampleRows_ = rows;
  sampleCells_ = cells;
  sampleFile_ = file;
  ShowSample(sample);
}
#endif

void FileScreen::Draw(const FileShown* shown) {
  view_ = shown ? shown->view : urnet::FileEditorView{};
  if (shown && view_.closed) {
    // before it was asked for, there is nothing to leave
    if (!std::exchange(opened_, false)) return;
    SetStepBack({});
    Glib::signal_idle().connect_once([this, alive = std::weak_ptr<bool>(alive_)] {
      if (!alive.expired()) context().back();
    });
    return;
  }
  opened_ = shown != nullptr;
  if (shown && shown->text) {
    revision_ = shown->text->revision;
    field_.Take(shown->text->text, shown->text->cursor);
    matchShown_.clear();
  }
  SetPart(!view_.file ? kFiles : view_.conflict ? kConflict : kEditor);
  // Back is the editor's: it keeps what was typed, and closes
  SetStepBack(shown ? std::function<void()>([this] { Leave(); }) : std::function<void()>());
  if (part_ == kFiles) DrawFiles(view_);
  if (part_ == kEditor) DrawEditor(view_);
  if (part_ == kConflict) DrawConflict(view_);
}

void FileScreen::SetPart(int part) {
  if (part == part_) return;
  part_ = part;
  // each page shows its own as it draws them
  for (Gtk::Widget* each :
       std::initializer_list<Gtk::Widget*>{&failed_, search_, &coverage_, &looking_, none_, &files_,
                                           &more_, &deletedFold_, &changedFile_, sides_, &changes_, &choices_}) {
    each->set_visible(false);
  }
  ShowBody(part == kEditor ? &editor_ : nullptr);
  SetBarAction(part == kEditor ? save_ : nullptr);
  SetFoot(nullptr);  // each page sets its own as it draws it
  if (part != kEditor) {
    menuShown_.clear();
    SetMenu({});
    SetTitle(part == kFiles ? T_("bot_file_which", "Which file?")
                            : T_("bot_file_conflict", "Changed while you edited"));
    ShowTop();
  } else if (!DocumentView::Draws(view_)) {
    field_.text().grab_focus();
  }
}

void FileScreen::DrawFiles(const urnet::FileEditorView& view) {
  search_->set_visible(opened_);
  files_.set_visible(opened_);
  if (!opened_) {
    // no files can be read here
    looking_.Show(UnavailableView({}));
    return;
  }
  const std::string looked = view.path.empty() ? view.words : view.path;
  // what the page was opened for stands in the field, until the person types there
  if (!typed_ && typedWords_.empty() && !looked.empty()) {
    settingWords_ = true;
    search_->set_text(looked);
    settingWords_ = false;
  }
  // what the person opened of one answer is closed in the next
  if (searched_ != looked) {
    searched_ = looked;
    linesShown_.clear();
    deletedFold_.SetOpen(false, true);
  }
  failed_.Show(
      view.failed.empty() ? Glib::ustring()
      : view.offline      ? T_("bot_file_find_offline", "That device can’t be reached.")
                     : T_("load_failed", "Couldn't load. Check your connection and try again."),
      Action{
          T_("retry", "Retry"),
          [this] { Act([names = view_.names_only](const Controller& c) { c.search("", names); }); },
          false, !view.busy});
  // where was not looked, before what was found elsewhere
  const auto& coverage = ValuesOf(view.coverage);
  coverage_.Show(coverage, [&](Row& row, size_t index) {
    row.ShowWhole();
    row.SetTitle(Shown(coverage[index]));
  });
  ReadView read;
  const bool any = !ValuesOf(view.cards).empty();
  read.body = any || (!view.busy && !view.reading) ? ReadBody::Content : ReadBody::Loading;
  looking_.Show(read);
  const std::string none =
      // while it still looks nothing is told as missing, nor over what a deleted mail names
      view.cards && !any && !view.busy && !view.reading && view.deleted_count == 0
          ? Format(T_("search_none_found", "Nothing matches “{}”."), InSentence(Shown(looked)))
          : std::string();
  SetWords(*none_, none);
  none_->set_visible(!none.empty());
  files_.set_sensitive(!view.busy);
  ShowCards(view);
  more_.Show(
      view.more_count > 0 ? std::vector<std::string>{"more"} : std::vector<std::string>{},
      [&](Row& row, size_t) {
        row.SetTitle(Format(T_("bot_sessions_group_count", "{0} ({1})"),
                            T_("bot_run_show_more", "Show more"), CountText(view.more_count)));
        row.SetGo();
        row.OnPress([this] { Act([](const Controller& c) { c.search("", true); }); });
        row.set_sensitive(view.can_search && !view.busy);
      });
  ShowDeleted(view);
}

// All that a list of cards is drawn from.
static std::string DigestOf(const urnet::FileEditorCardList& cards) {
  return nlohmann::json(cards).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

// Made again only when another list came: the keyboard's focus is in it.
void FileScreen::ShowCards(const urnet::FileEditorView& view) {
  const auto& cards = ValuesOf(view.cards);
  const std::string list =
      (view.names_only ? "names" : view.reading ? "reading" : "cards") + DigestOf(cards);
  if (list == filesShown_) return;
  filesShown_ = list;
  while (auto* child = files_.get_first_child()) files_.remove(*child);
  const auto open = [this](const std::string& key, const std::string& draft) {
    Act([key, draft](const Controller& c) { c.choose(key, draft); });
  };
  if (!view.names_only) {
    AddCards(files_, cards, view.reading);
    return;
  }
  // by place, in the order that they came
  std::vector<std::pair<std::string, Group*>> places;
  for (const auto& card : cards) {
    auto at = std::find_if(places.begin(), places.end(),
                           [&](const auto& place) { return place.first == card.location; });
    if (at == places.end()) {
      if (!card.location.empty()) files_.append(*MakeSectionTitle(Shown(card.location)));
      at = places.insert(places.end(), {card.location, Gtk::make_managed<Group>()});
      files_.append(*at->second);
    }
    auto* row = Gtk::make_managed<Row>();
    row->ShowWhole();
    row->SetTitle(Shown(card.name));
    row->SetNote(Shown(card.path));
    row->SetNoteLines(-1);
    row->SetGo();
    row->OnPress([open, key = card.key] { open(key, ""); });
    at->second->Add(*row);
  }
}

// `reads`: the contents are still looked in, so a card without its first lines gets them.
void FileScreen::AddCards(Gtk::Box& into, const urnet::FileEditorCardList& cards, bool reads) {
  const auto open = [this](const std::string& key, const std::string& draft) {
    Act([key, draft](const Controller& c) { c.choose(key, draft); });
  };
  for (const auto& card : cards) {
    const auto& drafts = ValuesOf(card.draft_ids);
    auto* group = Gtk::make_managed<Group>();
    // each draft of one file is a place of its own to go on from
    const std::string only = drafts.size() == 1 ? drafts.front() : std::string();
    FileCard::Acts acts;
    acts.open = [open, key = card.key, only] { open(key, only); };
    acts.openMail = [this](const std::string& id) {
      context().follow(Section::Burner, {Route{burner::place::kMessage, id}});
    };
    acts.onShown = [this, key = card.key](bool shown) {
      if (shown) {
        linesShown_.insert(key);
      } else {
        linesShown_.erase(key);
      }
    };
    group->AddBlock(
        *Gtk::make_managed<FileCard>(card, reads, linesShown_.count(card.key) != 0, acts));
    for (size_t i = 0; drafts.size() > 1 && i < drafts.size(); ++i) {
      auto* row = Gtk::make_managed<Row>(Format(T_("bot_file_draft_number", "Your draft {}"),
                                                CountText(static_cast<int64_t>(i) + 1)));
      row->SetGo();
      row->OnPress([open, key = card.key, draft = drafts[i]] { open(key, draft); });
      group->Add(*row);
    }
    into.append(*group);
  }
}

// What only deleted mail names stands last and folded, and says how much it is.
void FileScreen::ShowDeleted(const urnet::FileEditorView& view) {
  deletedFold_.set_visible(view.deleted_count > 0);
  deleted_.set_sensitive(!view.busy);
  const auto& cards = ValuesOf(view.deleted_cards);
  const std::string list = std::to_string(view.deleted_count) + DigestOf(cards);
  if (list == deletedShown_) return;
  deletedShown_ = list;
  deletedFold_.SetTitle(Format(TN_("bot_file_deleted_mail", "{} more from deleted mail",
                                   "{} more from deleted mail", view.deleted_count),
                               CountText(view.deleted_count)));
  while (auto* child = deleted_.get_first_child()) deleted_.remove(*child);
  AddCards(deleted_, cards, false);
}

void FileScreen::DrawEditor(const urnet::FileEditorView& view) {
  const std::string name = Shown(NameOf(view.file->path));
  SetTitle(name);
  kit::SetAccessibleLabel(field_.text(), name);
  const std::string problem = ProblemWords(view);
  const std::string stands = problem.empty() ? StandsWords(view) : problem;
  if (!problem.empty() && stands != stands_->get_text().raw()) Announce(*this, stands);
  SetWords(*stands_, stands);
  field_.SetEditable(view.editable);
  undo_->set_sensitive(view.can_undo);
  redo_->set_sensitive(view.can_redo);
  DrawDocument(view);
  const std::string beside =
      view.document && view.document->picture ? view.document->picture->saves_as : std::string();
  save_->set_visible(view.file->read_only.empty() && beside.empty());
  save_->set_sensitive(view.can_save);
  SetFoot(beside.empty() ? nullptr : &saveAs_);
  if (!beside.empty())
    saveAs_.Show({{ButtonKind::Primary,
                   {Format(T_("file_doc_save_as",
                              "Save as {}"), InSentence(Shown(beside))), [this] { Save(); }, false,
                    view.can_save},
                   view.busy}});
  const Glib::ustring label =
      view.waiter.empty() ? T_("save", "Save") : T_("bot_file_save_now", "Save now");
  if (save_->get_label() != label) save_->set_label(label);

  if (finding_.get_visible()) {
    findWords_->set_placeholder_text(
        Format(T_("bot_file_find", "Find in this file ({})"), CountText(view.match_count)));
    next_->set_sensitive(view.can_advance);
  }
  // a match that the sdk went to
  const std::string match = view.find.empty() || view.match_count == 0
                                ? std::string()
                                : view.find + "\n" + std::to_string(view.cursor) + "\n" +
                                      std::to_string(view.match_count);
  if (match != matchShown_) {
    matchShown_ = match;
    if (!match.empty() && !DocumentView::Draws(view)) {
      FileOffsets units;
      units.Reset(view.find);
      const auto length = static_cast<int>(g_utf8_strlen(view.find.c_str(), -1));
      field_.Select(view.cursor, units.ToUnits(length));
    }
  }

  // on a page of facts it stands there already
  const bool elsewhere = view.document && view.document->can_open_elsewhere &&
                         view.document->shows_id != urnet::FileDocumentShowsFacts;
  // what is saved is what is built
  const bool builds = IsGoSource(view.file->path);
  const std::string menu = std::string(!builds       ? ""
                                       : view.dirty ? "build after saving "
                                                    : "build ") +
                           (view.can_export ? "export " : "") + (elsewhere ? "elsewhere " : "") +
                           (view.can_discard ? "discard" : "");
  if (menu == menuShown_) return;
  menuShown_ = menu;
  std::vector<Action> actions;
  if (builds) {
    actions.push_back({T_("go_app_build", "Build"),
                       [this, path = view.file->path] {
                         if (onBuild) {
                           onBuild();
                         } else {
                           context().open(GoAppBuildRoute(path));
                         }
                       },
                       false, !view.dirty});
  }
  if (view.can_export) actions.push_back({T_("bot_file_export", "Export"), [this] { Confirming(false); }});
  if (elsewhere) {
    actions.push_back({T_("file_doc_elsewhere", "Open in another app"), [this] {
                         document_.Flush();
                         Act([](const Controller& c) { c.openElsewhere(); });
                       }});
  }
  if (view.can_discard)
    actions.push_back({T_("burner_discard", "Discard"), [this] { Confirming(true); }, true});
  SetMenu(actions);
}

// What stands over the text field, or in its place.
void FileScreen::DrawDocument(const urnet::FileEditorView& view) {
  const bool draws = DocumentView::Draws(view);
  field_.set_visible(!draws);
  document_.set_visible(view.document.has_value());
  document_.set_vexpand(draws);
  shows_.set_visible(view.document && view.document->can_show_source);
  const std::string shown = view.document ? view.document->shows_id : std::string();
  // where nothing is looked for, there is nothing to press
  find_->set_visible(shown != urnet::FileDocumentShowsPicture &&
                     shown != urnet::FileDocumentShowsFacts);
  if (view.document) {
    shows_.Set(shown);
    document_.Show(view, Shown(NameOf(view.file->path)));
  }
  auto* tools = draws ? document_.tools() : nullptr;
  if (documentTools_.get_first_child() != tools) {
    if (auto* child = documentTools_.get_first_child()) documentTools_.remove(*child);
    if (tools) documentTools_.append(*tools);
  }
  documentTools_.set_visible(tools != nullptr);
}

void FileScreen::DrawConflict(const urnet::FileEditorView& view) {
  const auto& conflict = *view.conflict;
  // where both can't be joined by hand, the three ways above are all there are
  SetFoot(conflict.can_resolve ? &foot_ : nullptr);
  sides_->set_visible(true);
  changes_.set_visible(true);
  failed_.Show(ProblemWords(view));
  changedFile_.Show({"file"}, [&](Row& row, size_t) {
    row.ShowWhole();
    row.SetTitle(Shown(NameOf(view.file->path)));
    row.SetNote(FileChangedWords(conflict));
    row.SetNoteLines(-1);
  });
  std::string all = "changes\n";
  for (const auto& line : ValuesOf(conflict.changes))
    all += line.kind + "\t" + std::to_string(line.count) + "\t" + line.text + "\n";
  if (all != changesShown_) {
    changesShown_ = all;
    while (auto* child = changes_.get_first_child()) changes_.remove(*child);
    if (ValuesOf(conflict.changes).empty()) {
      changes_.append(
          *MakeNote(T_("bot_file_unseen", "They differ only in characters you can’t see.")));
    } else {
      changes_.append(*MakeDiff(ValuesOf(conflict.changes), T_("bot_file_theirs", "Theirs"),
                                T_("bot_file_yours", "Yours")));
    }
  }
  struct Way {
    std::string id;
    Glib::ustring title;
    Glib::ustring line;
  };
  const std::vector<Way> ways = {{"copy", T_("bot_file_copy", "Save mine as a copy"),
                                  T_("bot_file_copy_line",
                                     "Yours goes in a new file beside "
                                     "it. Theirs stays.")},
                                 {"mine", T_("bot_file_keep", "Keep mine"),
                                  T_("bot_file_keep_line", "Replaces theirs with yours.")},
                                 {"theirs", T_("bot_file_take", "Take theirs"),
                                  T_("bot_file_take_line", "Your changes are deleted.")}};
  choices_.Show({"copy", "mine", "theirs"}, [&](Row& row, size_t index) {
    row.ShowWhole();
    row.SetTitle(ways[index].title);
    row.SetNote(ways[index].line);
    row.SetNoteLines(-1);
    row.SetGo();
    row.OnPress([this, id = ways[index].id] { Act([id](const Controller& c) { c.save(id); }); });
    row.set_sensitive(!view.busy);
  });
  foot_.Show({{ButtonKind::Primary,
               {T_("bot_file_resolve", "Resolve here"),
                [this] { Act([](const Controller& c) { c.save("resolve"); }); }, false, !view.busy},
               view.busy}});
}

void FileScreen::GoToLine(int64_t line) {
  if (part_ != kEditor || line <= 0) return;
  field_.GoToLine(line);
  field_.text().grab_focus();
}

void FileScreen::Find(bool open) {
  finding_.set_visible(open);
  kit::SetAccessibleLabel(*find_,
                          open ? T_("done", "Done") : T_("bot_sessions_search_action", "Search"));
  if (open) {
    findWords_->set_placeholder_text(
        Format(T_("bot_file_find", "Find in this file ({})"), CountText(view_.match_count)));
    next_->set_sensitive(view_.can_advance);
    findWords_->grab_focus();
  } else {
    findWords_->set_text({});
    field_.text().grab_focus();
  }
}

// Back: out of Find first, as a page over it.
void FileScreen::Leave() {
  if (part_ == kEditor && finding_.get_visible()) {
    Find(false);
    return;
  }
  if (part_ == kEditor && document_.get_visible() && document_.StepBack()) return;
  field_.Flush();
  document_.Flush();
  Act([](const Controller& c) { c.back(false); });
}

void FileScreen::Confirming(bool discard) {
  field_.Flush();
  document_.Flush();
  const Glib::ustring act =
      discard ? T_("burner_discard", "Discard") : T_("bot_file_export", "Export");
  Confirm(*this,
          {act,
           discard ? T_("bot_file_discard_body", "Your unsaved changes to this file are deleted.")
                   : T_("bot_file_warning",
                        "Exported "
                        "files are "
                        "no longer "
                        "protected "
                        "by URnetwork."),
           act, discard},
          [this, discard, alive = std::weak_ptr<bool>(alive_)] {
            if (alive.expired()) return;
            if (discard) {
              Act([](const Controller& c) { c.back(true); });
            } else {
              Export();
            }
          });
}

// The dialog asks before it replaces a file; the sdk writes the copy whole or not at all.
void FileScreen::Export() {
  auto* window = dynamic_cast<Gtk::Window*>(get_root());
  if (!window || !view_.file) return;
  auto dialog = Gtk::FileDialog::create();
  dialog->set_title(T_("bot_file_export", "Export"));
  dialog->set_initial_name(Shown(NameOf(view_.file->path)));
  dialog->save(*window, [this, dialog, alive = std::weak_ptr<bool>(alive_)](
                            const Glib::RefPtr<Gio::AsyncResult>& result) {
    std::string path;
    try {
      if (const auto file = dialog->save_finish(result)) path = file->get_path();
    } catch (const Glib::Error&) {
      return;  // closed without a choice
    }
    if (alive.expired() || path.empty()) return;
    Act([path](const Controller& c) { c.exportTo(path); });
  });
}

}  // namespace urnw::sidecar::bot
