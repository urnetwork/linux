// One sheet over a page, for as long as the controller's snapshot asks for it: its words, and
// Cancel beside the one act. Free of the SDK. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <gtkmm.h>

#include "I18n.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/KitControls.hpp"

namespace urnw::sidecar::account {

class StepSheet {
 public:
  explicit StepSheet(Gtk::Widget& over) : over_(over) {}

  // True where it was opened now, and is empty. One that the person left stays closed
  // while the snapshot still has it.
  bool Open(const Glib::ustring& title, std::function<void()> left) {
    if (open_) return false;
    open_ = true;
    presented_ = false;
    act_ = nullptr;
    sheet_ = std::make_unique<LiveSheet>(over_, title, std::move(left));
    return true;
  }
  void Close() {
    if (std::exchange(open_, false)) sheet_->Finish();
  }
  void Clear() {
    // the heading of what waited for its end stands among the words, and stays
    if (act_) sheet_->SetAccept(*act_, {}, false);
    while (Gtk::Widget* child = column().get_first_child()) column().remove(*child);
  }
  LiveSheet& sheet() { return *sheet_; }
  Gtk::Box& column() { return sheet_->column(); }
  // Cancel, which has the focus, and the act.
  void SetAct(const Glib::ustring& label, bool danger) {
    auto* foot = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    foot->set_homogeneous(true);
    auto* cancel = MakeButton(ButtonKind::Secondary,
                              {T_("cancel", "Cancel"), [this] { sheet_->close(); }});
    act_ = MakeButton(ButtonKind::Primary, {label, [this] {
                                              if (const auto run = run_; run && sheet_->isRead())
                                                run();
                                            }, danger});
    for (Gtk::Button* button : {cancel, act_}) {
      button->set_hexpand(true);
      WrapButton(*button);
      foot->append(*button);
    }
    sheet_->SetFoot(*foot);
    if (!std::exchange(presented_, true)) sheet_->present();
    cancel->grab_focus();
  }
  // Nothing to say yes to: one button, which closes it.
  void SetClose(const Glib::ustring& label) {
    act_ = nullptr;
    auto* close = MakeButton(ButtonKind::Secondary, {label, [this] { sheet_->close(); }});
    close->set_hexpand(true);
    sheet_->SetFoot(*close);
    if (!std::exchange(presented_, true)) sheet_->present();
    close->grab_focus();
  }
  // `request`: what the act says yes to, whose end has to be seen first. "" for none.
  void ShowAct(bool can, bool busy, std::function<void()> run, const std::string& request = {}) {
    if (!act_) return;
    run_ = std::move(run);
    SetButtonBusy(*act_, busy);
    sheet_->SetAccept(*act_, request, can && !busy);
  }

 private:
  Gtk::Widget& over_;
  std::unique_ptr<LiveSheet> sheet_;
  bool open_ = false;  // for the snapshot, also after the person left it
  bool presented_ = false;
  Gtk::Button* act_ = nullptr;
  std::function<void()> run_;
};

}  // namespace urnw::sidecar::account
