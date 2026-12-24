// One skill before it is imported: the release's own (T55), one from a link, a file or a
// copy (T56). Its source and commit first, then what it runs on, what it is made of, what
// it can reach and what it costs, and Import last. It is drawn into the column of the page
// that holds it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "sidecar/bot/programs/ProgramRows.hpp"
#include "sidecar/bot/programs/ReviewPanel.hpp"

namespace urnw::sidecar::bot {

class SkillGetPage {
 public:
  using Controller = urnet::SidecarSkillGetViewController;
  using Snapshot = urnet::SidecarSkillGetSnapshot;
  struct Acts {
    std::function<void(std::function<void(const Controller&)>)> act;
    std::function<void(const std::string& name)> openImport;  // the one that was made
  };

  // `read` is of the page around it, which is told what request() says.
  SkillGetPage(Column& into, const SeenToEnd& read, Acts acts);

  // Another skill: what was typed for the last one goes.
  void Enter();
  void Draw(const Snapshot* snapshot);
  void SetVisible(bool visible);

  std::string title() const;
  // Whether Back goes to the values from their review, by Back(), and doesn't leave.
  bool steps() const;
  void Back();
  // What Get or Import agrees to: this source at this commit. "" while there is none.
  std::string request() const;
  Gtk::Widget& foot() { return feet_; }
  void DrawFoot();
  bool hasFoot() const { return hasFoot_; }

 private:
  struct FieldParts {
    std::string key;
    FormField* line = nullptr;    // one of these two
    AnswerField* lines = nullptr;
    FailedLine* why = nullptr;
  };

  bool done() const;
  void DrawSkill();
  void DrawPreview();
  void DrawFields();
  void DrawItems();
  void DrawItem(Row& row, const urnet::SidecarSkillItem& item);

  const Acts acts_;
  std::optional<Snapshot> shown_;
  bool editing_ = false;

  Column content_;
  ReadBox read_{content_, 6};
  Column receipt_;
  FormField* link_ = nullptr;
  Gtk::Label* copy_ = nullptr;
  Column skill_;
  std::string skillShown_;
  ReviewAsks asks_;
  Column source_;
  std::string previewShown_;
  KeyedGroup change_;
  Column fields_;
  std::string fieldsShown_;
  std::vector<FieldParts> parts_;
  Column offer_;
  RowSections items_;
  Column rest_;

  ReviewFoot foot_;
  Foot open_;
  Gtk::Box feet_{Gtk::Orientation::VERTICAL, 8};
  bool hasFoot_ = false;
};

}  // namespace urnw::sidecar::bot
