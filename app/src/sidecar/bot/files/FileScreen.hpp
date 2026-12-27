// A file that a run or a session names: the few it may be (T46), its text to read and
// change (T44), and what somebody else changed meanwhile (T45). A person's own press opens
// it, never a message, a tool call or an answer. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <set>
#include <string>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/files/DocumentView.hpp"
#include "sidecar/bot/files/FileEditorView.hpp"
#include "sidecar/bot/files/FileField.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class FileScreen final : public Screen {
 public:
  // For FileRoute, FileDraftRoute, FilesRoute and FileLineRoute.
  explicit FileScreen(const ScreenContext& context);
  ~FileScreen() override;

  // The same file at another line, from 1.
  void GoToLine(int64_t line);
  // Build in the menu of a Go app's source. Without this it opens the build of the Go app
  // that the file is in (T73).
  std::function<void()> onBuild;

#ifdef UR_DEVELOPER_SHELL
  void ShowSample(const FileShown& sample);
  // What the document's own reads would bring.
  void ShowDocument(const FileShown& sample, const urnet::FilePageRowList& rows,
                    const urnet::FileGridRowList& cells, const FileBytes& file = {});
#endif

 private:
  using Controller = urnet::FileEditorViewController;

  void Act(std::function<void(const Controller&)> act);
  // Reads on the worker after every act before it, and hears of it here.
  template <typename Got>
  void Ask(std::function<Got(const Controller&)> read, std::function<void(const Got&)> then);
  DocumentDoor MakeDoor();
  void DrawDocument(const urnet::FileEditorView& view);
  void Save();
  void Draw(const FileShown* shown);
  void DrawFiles(const urnet::FileEditorView& view);
  void ShowCards(const urnet::FileEditorView& view);
  void AddCards(Gtk::Box& into, const urnet::FileEditorCardList& cards, bool reads);
  void ShowDeleted(const urnet::FileEditorView& view);
  void DrawEditor(const urnet::FileEditorView& view);
  void DrawConflict(const urnet::FileEditorView& view);
  void SetPart(int part);
  void Find(bool open);
  void Leave();
  void Confirming(bool discard);
  void Export();

  ControllerHolder<FileEditor, FileShown>* holder_ = nullptr;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  urnet::FileEditorView view_;
  int part_ = -1;        // of the three pages
  bool opened_ = false;  // it was asked for: closed after that is left

  MessageCard failed_;

  // T46
  Gtk::SearchEntry* search_ = nullptr;
  std::string typedWords_;
  KeyedGroup coverage_;
  HeadRead looking_;
  Gtk::Label* none_ = nullptr;
  Gtk::Box files_{Gtk::Orientation::VERTICAL, 16};
  std::string filesShown_;
  std::set<std::string> linesShown_;  // the files whose first lines the person asked for
  Gtk::Box deleted_{Gtk::Orientation::VERTICAL, 16};  // what only deleted mail names
  FoldSection deletedFold_{{}, deleted_};
  std::string deletedShown_;
  std::string searched_;  // the words that these are the answer to
  bool settingWords_ = false;
  bool typed_ = false;
  KeyedGroup more_;

  // T45
  KeyedGroup changedFile_;
  Gtk::Label* sides_ = nullptr;
  Gtk::Box changes_{Gtk::Orientation::VERTICAL, 0};
  std::string changesShown_;
  KeyedGroup choices_;
  Foot foot_;

  // T44
  Gtk::Box editor_{Gtk::Orientation::VERTICAL, 8};
  Gtk::Label* stands_ = nullptr;
  Gtk::Button* undo_ = nullptr;
  Gtk::Button* redo_ = nullptr;
  Gtk::Button* find_ = nullptr;
  Gtk::Box finding_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::SearchEntry* findWords_ = nullptr;
  Gtk::Button* next_ = nullptr;
  FileField field_;
  int64_t acts_ = 0;
  DocumentView document_;
  Choice shows_;  // a page, or its text
  Gtk::Box documentTools_{Gtk::Orientation::HORIZONTAL, 0};
  Foot saveAs_;
#ifdef UR_DEVELOPER_SHELL
  bool isSample_ = false;
  urnet::FilePageRowList sampleRows_;
  urnet::FileGridRowList sampleCells_;
  FileBytes sampleFile_;
#endif
  int64_t revision_ = -1;
  std::string matchShown_;
  Gtk::Button* save_ = nullptr;
  std::string menuShown_;
};

}  // namespace urnw::sidecar::bot
