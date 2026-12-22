// Account's list (A1): a row for each of its pages, the sidecar's own and today's.
// Which rows there are, and in what order, is the shell controller's to say
// (plan/VIEW-CONTROLLERS.md); until it is bound this is DESIGN-UI.md's order.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <map>
#include <optional>
#include <string>

#include "sidecar/Screen.hpp"

namespace urnw::sidecar {

class AccountList : public Screen {
 public:
  explicit AccountList(const ScreenContext& context);
  ~AccountList() override;

  void OnDetail(const std::optional<Route>& detail) override;

 private:
  Row& AddRow(Group& group, const Route& route, const Glib::ustring& title, Gtk::Widget& icon);

  std::map<std::string, Row*> rows_;  // by RowName
  Row* developer_ = nullptr;
  sigc::connection stateConnection_;
};

}  // namespace urnw::sidecar
