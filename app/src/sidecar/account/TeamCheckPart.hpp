// The check of a Team's access rules (TM7): one question, whether somebody or a device
// reaches a port of a device, and what the policy that this device last checked says to it.
// And the list that it is asked from, which the page of the rules narrows them with.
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

// One of the policy's roles, groups, tags and devices, in a sheet over the page.
class AccessChoiceSheet {
 public:
  struct Asks {
    Glib::ustring title;
    Glib::ustring search;
    Glib::ustring every;   // a first row that chooses none of them, "" for no such row
    bool devices = true;   // whether a device can be chosen
    std::function<void(const std::string& query)> onSearch;
    std::function<void(const std::string& key)> onChosen;  // "" for the first row
  };

  explicit AccessChoiceSheet(Gtk::Widget& over);
  void Open(Asks asks);
  bool isOpen() const { return sheet_ && sheet_->get_visible(); }
  // What was found for the search, and which of them is chosen now.
  void Show(const std::optional<urnet::SidecarTeamAccessChoiceList>& found, bool more,
            const std::string& chosen);

 private:
  void Choose(const std::string& key);
  void Leave();

  Gtk::Widget& over_;
  Asks asks_;
  std::unique_ptr<LiveSheet> sheet_;
  Gtk::SearchEntry* search_ = nullptr;
  KeyedGroup* every_ = nullptr;
  KeyedGroup* rows_ = nullptr;
  Gtk::Label* none_ = nullptr;
  Gtk::Label* more_ = nullptr;
  InSight inSight_;
};

class TeamCheckPart : public Column {
 public:
  using Controller = urnet::SidecarTeamRulesViewController;
  using Act = std::function<void(std::function<void(const Controller&)>)>;

  explicit TeamCheckPart(Act act);
  void Show(const urnet::SidecarTeamAccessCheck& check);
  // The page's one primary.
  FootButton Run();
  std::string FootWords() const;

 private:
  enum class Choosing { Asker, Host };
  void Choose(Choosing what);
  void ShowChoices();
  void ShowAnswer();
  void ShowPort();
  void Check();

  const Act act_;
  urnet::SidecarTeamAccessCheck check_;
  KeyedGroup who_;
  Gtk::Label* same_ = nullptr;
  Choice protocol_;
  LineField port_;
  bool filled_ = false;    // the port that was asked for before stands in its field
  bool portLeft_ = false;  // what is wrong with it shows once the person left it
  Gtk::Label* answerTitle_ = nullptr;
  Gtk::Label* reason_ = nullptr;
  FactsCard device_;
  Gtk::Label* ruleTitle_ = nullptr;
  FactsCard rule_;
  Gtk::Label* about_ = nullptr;
  Gtk::Label* asOf_ = nullptr;
  std::string said_;  // the answer that was read out
  Choosing choosing_ = Choosing::Asker;
  AccessChoiceSheet choices_;
};

}  // namespace urnw::sidecar::account
