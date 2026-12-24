// Account's list (A1): a row for each of its pages, the sidecar's own and today's.
// Which rows there are, in what order and what each says at its end is the sdk's
// (sdk/sidecar_account_rows_view_controller.go), which reads the Api before there is
// a sidecar and the sidecar once one is attached. Here is what each row opens, and
// its name and icon.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "sidecar/Page.hpp"

namespace urnet {
struct SidecarAccountRow;
struct SidecarAccountRowsSnapshot;
}  // namespace urnet

namespace urnw::sidecar {

class AccountList : public Screen {
 public:
  explicit AccountList(const ScreenContext& context);
  ~AccountList() override;

  void OnOpened(const std::vector<Route>& screens) override;

#ifdef UR_DEVELOPER_SHELL
  void ShowSample(const urnet::SidecarAccountRowsSnapshot& sample);
#endif

 private:
  struct Rows;

  void Open();
  void Follow();
  void Give(bool mayBeAnothers);
  void Draw(const urnet::SidecarAccountRowsSnapshot* snapshot);
  void DrawRow(Row& row, const urnet::SidecarAccountRow& page);

  const std::unique_ptr<Rows> rows_;
  const InSight inSight_;
  std::map<std::string, KeyedGroup*> groups_;  // by the sdk's id for them
  std::vector<std::pair<Route, Row*>> drawn_;
  std::optional<Route> opened_;  // the page open from this list
  std::vector<sigc::connection> connections_;
};

}  // namespace urnw::sidecar
