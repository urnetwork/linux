// A program's agents drawn (T14): who launches whom by a line, and who sends whom
// messages by a dashed one. The sdk lays them out in cells for the columns that fit
// here; a box says what the agent's row says and opens it, and one that stands for
// several draws more of them. A screen reader hears a box's lines with the box. GTK main
// loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class ProgramGraph : public Gtk::Widget {
 public:
  struct Acts {
    std::function<void(const std::string& name)> agent;
    std::function<void(const std::string& name)> fold;
    // how many agents fit beside each other, each time that changes
    std::function<void(int count)> columns;
  };
  explicit ProgramGraph(Acts acts);
  ~ProgramGraph() override;

  void Show(const urnet::SidecarProgramGraph& graph,
            const std::vector<urnet::SidecarProgramNode>& nodes,
            const std::vector<urnet::SidecarProgramEdge>& edges);
  // Asks for the columns again, for another program.
  void Forget();

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void size_allocate_vfunc(int width, int height, int baseline) override;
  void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override;

 private:
  struct Box {
    std::string key;  // its name, and whether it stands for others
    std::string shown;
    Gtk::Button* button = nullptr;
    double x = 0;
    double y = 0;
  };

  // the height of every box: of the one that says the most in this width
  int BoxHigh(int boxWidth) const;
  int BoxWide(int width) const;
  void DrawLines(const Cairo::RefPtr<Cairo::Context>& cr, int width, int height) const;

  const Acts acts_;
  urnet::SidecarProgramGraph graph_;
  std::vector<Box> boxes_;
  int columns_ = 0;
  sigc::connection telling_;
};

}  // namespace urnw::sidecar::bot
