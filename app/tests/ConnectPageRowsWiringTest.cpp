// The Connect page's contracts and session figures keep their rows between
// pushes. Both lists were cleared and built again at every push, once a second
// and more while traffic moves: a client id a user was selecting in Advanced
// (the rows are selectable text so it can be copied) lost its selection before
// they could copy it. The rows need GTK, so this reads their source; the plan
// itself is KeyedReconcileTest's.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "WiringSource.hpp"

namespace {

using urnw::testing::wiring::Before;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::CountOf;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

UR_TEST(ConnectPageRows_AContractKeepsItsRowBetweenPushes) {
  const std::string page = ReadCode("ConnectPage.cpp");
  const std::string apply = FunctionBody(page, "void ConnectPage::ApplyContractsList()");
  UR_EXPECT_TRUE(Contains(apply, "reconcile::Plan(onScreen, keys)"));
  // cleared only for the empty sentence or the mode, never for a push
  UR_EXPECT_EQ(1, int(CountOf(apply, "RemoveAllChildren(*contractsHost_);")));
  UR_EXPECT_TRUE(Before(
      apply,
      "if (empty || contractRowViews_.empty() || contractRowViewsAdvanced_ != advanced_) {",
      "RemoveAllChildren(*contractsHost_);"));
  // what a push writes leaves the selectable id alone
  const std::string update = FunctionBody(page, "void ConnectPage::UpdateContractRow(");
  UR_EXPECT_TRUE(Contains(update, "view.row.meta->set_text("));
  UR_EXPECT_FALSE(Contains(update, "title"));
  UR_EXPECT_TRUE(Contains(FunctionBody(page, "ConnectPage::ContractRowView ConnectPage::BuildContractRow("),
                          "row.title->set_selectable(advanced_);"));
}

UR_TEST(ConnectPageRows_TheSessionFiguresAreWrittenInPlace) {
  const std::string page = ReadCode("ConnectPage.cpp");
  const std::string apply = FunctionBody(page, "void ConnectPage::ApplySessionRows()");
  UR_EXPECT_EQ(1, int(CountOf(apply, "RemoveAllChildren(*sessionHost_);")));
  UR_EXPECT_TRUE(Before(apply, "if (!sameRows) {", "RemoveAllChildren(*sessionHost_);"));
  UR_EXPECT_TRUE(Before(apply, "if (sessionRows_[i].value->get_text() == value) continue;",
                        "sessionRows_[i].value->set_text(value);"));
}

// A row's dot is a span in a color of the scheme it was drawn in, and rows that
// stay between pushes are not drawn again by the next one.
UR_TEST(ConnectPageRows_ALightOrDarkSwitchColorsTheRowsThatStay) {
  const std::string page = ReadCode("ConnectPage.cpp");
  const std::string changed = FunctionBody(page, "schemeChanged_ = theme::OnSchemeChanged([this]");
  UR_EXPECT_TRUE(Contains(changed, "ApplyPeerCount();"));
  UR_EXPECT_TRUE(Contains(changed, "ApplyContractsList();"));
  UR_EXPECT_TRUE(Contains(changed, "ApplyPeersList();"));
}

}  // namespace
