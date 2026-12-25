// "Done with this login" (B6): the site's lists are left, the address burned and the login
// deleted, in one act that the person confirms once; and the deleted logins, for the days
// that each can still be put back. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <functional>
#include <optional>
#include <string>

#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {

// What will happen, a line for each step, and the same lines as each is done. Closing it
// stops nothing.
class LoginEndSheet : public Sheet {
 public:
  using Controller = urnet::SidecarMailCategoryViewController;
  using Send = std::function<void(std::function<void(const Controller&)>)>;

  // `asks`: whether this computer's password can be asked for, before the act starts.
  LoginEndSheet(Gtk::Widget& over, Send act, std::function<bool()> asks,
                std::function<void(const std::string& url)> openSite);

  void Show(const urnet::SidecarMailLoginEnd& end);
  const std::string& entry() const { return entryId_; }

 private:
  void DrawSteps(const urnet::SidecarMailLoginEnd& end);

  const Send act_;
  std::string entryId_;
  int64_t version_ = 0;
  std::string siteUrl_;
  std::function<void(const std::string& url)> openSite_;
  Gtk::Box content_{Gtk::Orientation::VERTICAL, 16};
  ReadBox* read_ = nullptr;
  Group* steps_ = nullptr;
  Gtk::Label* kept_ = nullptr;
  Gtk::Label* bounces_ = nullptr;
  Row* account_ = nullptr;
  Gtk::Label* said_ = nullptr;
  Drawn<std::string> drawnSteps_;
  bool done_ = false;
};

// "In Trash", closed until the person opens it, and gone while nothing is in it.
class TrashedLogins : public Gtk::Box {
 public:
  explicit TrashedLogins(std::function<void(const std::string& entryId)> putBack);
  // `returnedBurned`: the one that was last put back came back at an address that is burned.
  void Show(const std::optional<urnet::SidecarMailTrashedLoginList>& trash,
            const std::optional<urnet::SidecarMailTask>& task, bool returnedBurned);

 private:
  const std::function<void(const std::string& entryId)> putBack_;
  Gtk::Label* said_ = nullptr;
  KeyedRows rows_;
  FoldSection fold_;
  bool open_ = false;
};

}  // namespace urnw::sidecar::burner
