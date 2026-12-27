// The head of T1: the session, which leads to the others (T9), and the pills, which
// lead to its harness (T2), its model (T4), the agents (T5), the balance (T7) and what
// is left open (T35). In a window too low for two lines both stand on the bar.
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <gtkmm.h>

namespace urnet {
struct SidecarBotRunSnapshot;
}

namespace urnw::sidecar::bot {

struct HeadRoutes {
  std::function<void()> sessions;
  std::function<void()> harnesses;
  std::function<void()> models;
  std::function<void()> plans;
  std::function<void()> agents;
  std::function<void()> balance;
  std::function<void()> leftOpen;
  std::function<void()> kept;
};

// What's left open, in words: amber once something waited on the person for a week.
struct LeftOpenFact {
  std::string parts;  // by name, "" for none known
  std::string count;  // of all of them, where the parts don't fit
  bool amber = false;
  std::string kept;  // of folders with unsaved work, beside the counts
};

// Holds its child at no more than a width, whatever it would like.
class AtMost : public Gtk::Widget {
 public:
  explicit AtMost(Gtk::Widget& child);
  ~AtMost() override;
  void SetLimit(int width);  // 0 for none

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void size_allocate_vfunc(int width, int height, int baseline) override;

 private:
  Gtk::Widget& child_;
  int limit_ = 0;
};

// What stands in the title's place: the session, and in a low window the pills after
// it, where it takes a third of the line at most.
class HeadLine : public Gtk::Widget {
 public:
  explicit HeadLine(Gtk::Widget& start);
  ~HeadLine() override;
  void SetRest(Gtk::Widget* rest);

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void size_allocate_vfunc(int width, int height, int baseline) override;

 private:
  int StartWidth(int width) const;

  Gtk::Widget& start_;
  Gtk::Widget* rest_ = nullptr;
};

class RunHead {
 public:
  explicit RunHead(HeadRoutes routes);
  ~RunHead();

  RunHead(const RunHead&) = delete;
  RunHead& operator=(const RunHead&) = delete;

  Gtk::Widget& line() { return line_; }
  // The pills' own line, under the bar.
  Gtk::Box& under() { return under_; }

  void Show(const urnet::SidecarBotRunSnapshot* snapshot, const LeftOpenFact& leftOpen);
  // `wide`: the number of agents has its word, and the pills more room.
  void SetForm(bool wide, bool low);

 private:
  struct Pill {
    Gtk::Button* button = nullptr;
    Gtk::Label* words = nullptr;
    Gtk::Widget* mark = nullptr;
    AtMost* limit = nullptr;  // for a name, which may be as long as it likes
  };
  Pill MakePill(std::function<void()> open, bool name);
  void SetPill(Pill& pill, const Glib::ustring& words, const Glib::ustring& spoken = {},
               bool warns = false);
  void ShowAgents();
  void ShowFade();
  void Narrow();
  // What is left open names its parts where every pill then stands whole on the line.
  void ShowOpen();
  bool PartsFit() const;

  Gtk::Button session_;
  Gtk::Box sessionBox_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Label name_;
  Gtk::Label share_;
  HeadLine line_{session_};
  Gtk::Box under_{Gtk::Orientation::HORIZONTAL, 0};
  Gtk::ScrolledWindow scroller_;
  Gtk::Box pills_{Gtk::Orientation::HORIZONTAL, 8};
  Pill harness_, model_, plan_, agents_, balance_, leftOpen_, kept_;
  bool wide_ = true;
  bool low_ = false;
  bool counted_ = false;
  int64_t agentCount_ = 0;
  bool agentsWait_ = false;
  LeftOpenFact open_;
  bool partsShown_ = false;
  sigc::connection narrowing_;
};

}  // namespace urnw::sidecar::bot
