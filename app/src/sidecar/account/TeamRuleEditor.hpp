// One access rule as a person makes or changes it (TM7): who, what they reach and in which
// way, by choosing. Each part is a row, which opens the list to choose from.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "sidecar/InSight.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

// Entries that are there, each with a button that takes it out, and a search for more. What
// is written is offered too where the policy takes it.
class PartsSheet {
 public:
  struct Asks {
    Glib::ustring title;
    Glib::ustring search;
    std::function<void(const std::string& query)> onSearch;
    // what a row says, or what was typed and confirmed with Enter
    std::function<void(const std::string& text)> onAdd;
    std::function<void(const std::string& text)> onRemove;
  };
  struct Found {
    const std::optional<urnet::SidecarTeamRulePartList>& held;
    const std::optional<urnet::SidecarTeamRulePartList>& choices;
    bool more = false;
    std::string none;     // in place of the choices where there are none
    std::string refused;  // why the last one wasn't taken
  };

  explicit PartsSheet(Gtk::Widget& over);
  void Open(Asks asks);
  bool isOpen() const { return sheet_ && sheet_->get_visible(); }
  void Show(const Found& found);

 private:
  void Add(const std::string& text);

  Gtk::Widget& over_;
  Asks asks_;
  std::unique_ptr<LiveSheet> sheet_;
  KeyedGroup* held_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  Why* refused_ = nullptr;
  KeyedGroup* choices_ = nullptr;
  Gtk::Label* none_ = nullptr;
  Gtk::Label* more_ = nullptr;
  InSight inSight_;
};

class RuleEditorPart : public Column {
 public:
  using Controller = urnet::SidecarTeamRulesViewController;
  using Editor = urnet::SidecarTeamRuleEditor;
  using Act = std::function<void(std::function<void(const Controller&)>)>;

  explicit RuleEditorPart(Act act);
  void Show(const Editor& editor);
  // The page's one primary, and why it can't be pressed.
  FootButton Keep();
  std::string FootWords() const;
  // Whether leaving throws something away.
  bool isChanged() const;

 private:
  void ShowFields();
  void ShowParts();
  void OpenField(const std::string& fieldId);
  void OpenParts(const std::string& fieldId);
  void OpenWays();
  void OpenPick(const Glib::ustring& title, const std::vector<Option>& options,
                const std::string& chosen, std::function<void(const std::string& id)> picked);
  void OpenDay();

  const Act act_;
  Editor editor_;
  int64_t filled_ = 0;  // the editor whose name and note stand in their fields
  Gtk::Label* meanwhile_ = nullptr;
  KeyedGroup fields_;
  LineField name_;
  LineField note_;
  Gtk::Label* commentTitle_ = nullptr;
  TextCard comment_{true};
  Gtk::Label* kept_ = nullptr;
  std::string field_;  // whose entries the sheet shows
  PartsSheet parts_;
  std::unique_ptr<LiveSheet> ways_;
  KeyedGroup* wayRows_ = nullptr;
  std::unique_ptr<LiveSheet> pick_;
  std::unique_ptr<LiveSheet> day_;
  InSight inSight_;
};

}  // namespace urnw::sidecar::account
