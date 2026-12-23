// The exact text that a person decides on, copies or types: a command, a path, a key, or
// what an agent wants to send. It wraps by CodeBreaks. A line that goes on has a small
// arrow at its end, and where a word goes on the next line begins with one. The arrows
// stand in the margin, kMargin wide at each side, which is the padding or the margin that
// whoever places it gives it. They are no part of the text: what is selected, copied and
// read aloud is the text as it was given.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/CodeBreaks.hpp"

namespace urnw::sidecar {

class CodeText : public Gtk::Widget {
 public:
  static constexpr int kMargin = 12;

  // From another person or a machine it goes through SanitizeExternalDisplayText first.
  explicit CodeText(const Glib::ustring& text = {});
  ~CodeText() override;
  void SetText(const Glib::ustring& text);
  Gtk::Label& label() { return label_; }

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void size_allocate_vfunc(int width, int height, int baseline) override;
  void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override;

 private:
  // Its lines at one width.
  struct Lines {
    int width = -1;
    int height = 0;
    bool byRule = false;  // or by Pango's, where the rule's would be cut: see Guarded
    std::vector<CodeBreak> breaks;
  };
  // How wide each character is, in the font it is read in now.
  void Shape() const;
  const Lines& At(int width) const;
  PangoAttrList* Kept(const std::vector<CodeBreak>& breaks) const;
  PangoAttrList* Guarded() const;
  void DrawArrows(cairo_t* cr) const;

  Gtk::Label label_;
  Lines lines_;           // as its label stands now
  bool guarded_ = false;  // never by the rule again: see size_allocate_vfunc

  mutable Lines at_;                       // as they were measured last
  mutable PangoLayout* layout_ = nullptr;  // to measure with, never drawn
  mutable guint serial_ = 0;               // of the font it was made in
  mutable std::u32string chars_;
  mutable std::vector<size_t> bytes_;  // where each character begins, and the end
  mutable std::vector<int> widths_;
  mutable std::vector<bool> between_;
  mutable int natural_ = 0;
  mutable int widest_ = 0;
};

}  // namespace urnw::sidecar
