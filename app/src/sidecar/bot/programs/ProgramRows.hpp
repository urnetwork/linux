// The parts that the programs' pages draw their rows with: a program with its bar and
// what waits on the person under its line (T13), and rows in named groups that fold in
// a narrow pane. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/WorkLine.hpp"

namespace urnet {
struct SidecarProgramRow;
}

namespace urnw::sidecar::bot {

// "Needs you (2)", which opens the run that asked. Hidden for none.
class NeedsYou : public Gtk::Button {
 public:
  explicit NeedsYou(std::function<void()> open);
  void Show(int64_t count);

 private:
  Gtk::Label* chip_ = nullptr;
};

// What a program's row leads to and may do, each by the program's id.
struct ProgramRowActs {
  using Of = std::function<void(const std::string& program)>;
  Of open;
  std::function<void(const std::string& program, const std::string& run)> plan;
  std::function<void(const std::string& run, const std::string& name)> run;
  std::function<void(const std::string& program, bool on)> favorite;
  Of exportFile;
  Of share;
  Of schedule;
  std::function<void(const std::string& program, const std::string& name)> stop;  // asks first
};

// All of it is one row of the list. The bar under its line opens the plan, and what
// waits on the person the run.
class ProgramRow : public Row {
 public:
  explicit ProgramRow(std::shared_ptr<const ProgramRowActs> acts);
  void Show(const urnet::SidecarProgramRow& row);

 private:
  void ShowMenu(const urnet::SidecarProgramRow& row);

  const std::shared_ptr<const ProgramRowActs> acts_;
  std::string id_;
  std::string name_;
  std::string run_;
  std::string menu_;  // what the menu offers now
  Gtk::Box whole_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box under_{Gtk::Orientation::VERTICAL, 0};
  WorkLine work_;
  NeedsYou needs_;
};

// Rows of a list in named groups, a card to each. Past a dozen rows a narrow pane shows
// the group to look at first, and the others by their name and count until one is opened.
class RowSections : public SizeWatch {
 public:
  struct Section {
    std::string id;
    std::string title;
    bool urgent = false;
    std::vector<std::string> keys;
  };
  explicit RowSections(std::function<KeyedGroup*()> makeCard);

  // `open` is the key of the row whose page is open, "" for none. A section without rows
  // is not there.
  void Show(std::vector<Section> sections, const std::string& open,
            std::function<void(Row& row, const std::string& key)> draw);
  void Redraw();

 private:
  struct Held {
    FoldSection* fold = nullptr;
    KeyedGroup* card = nullptr;
  };
  void Fold();

  const std::function<KeyedGroup*()> makeCard_;
  Gtk::Box& column_;  // GTK's own, so it goes with this
  std::vector<Section> sections_;
  std::string open_;
  std::function<void(Row&, const std::string&)> draw_;
  std::map<std::string, Held> held_;
  std::map<std::string, bool> chosen_;
};

}  // namespace urnw::sidecar::bot
