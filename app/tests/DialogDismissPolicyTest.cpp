// Which click outside a dialog closes it (DialogDismissPolicy.hpp): one that
// begins and ends outside with the main button, not a drag, not the click that
// opened the dialog and not the one that only brought the app to the front. And
// what closed a dialog does nothing under it.
// SPDX-License-Identifier: MPL-2.0
#include "DialogDismissPolicy.hpp"
#include "TestHarness.hpp"

namespace {

using urnw::dismiss::ClosingClick;
using urnw::dismiss::EscapeKey;
using urnw::dismiss::OutsideClick;

constexpr int64_t kOpening = 400;  // the double-click time
constexpr double kDrag = 8;

// A dialog that opened at 1000 in the app the user is in.
OutsideClick Open() {
  OutsideClick click;
  click.Shown(/*active=*/true, kOpening, 1000);
  return click;
}

UR_TEST(DialogDismiss_AClickOutsideCloses) {
  OutsideClick click = Open();
  click.Press(true, true, 10, 10, 5000);
  UR_EXPECT_TRUE(click.Release(true, 13, 9, kDrag));
  // once: a release without a press closes nothing
  UR_EXPECT_FALSE(click.Release(true, 13, 9, kDrag));
}

UR_TEST(DialogDismiss_BothEndsMustBeOutside) {
  OutsideClick click = Open();
  // text selected from inside the dialog to the outside
  click.Press(false, true, 10, 10, 5000);
  UR_EXPECT_FALSE(click.Release(true, 10, 10, kDrag));
  click.Press(true, true, 10, 10, 6000);
  UR_EXPECT_FALSE(click.Release(false, 10, 10, kDrag));
}

UR_TEST(DialogDismiss_ADragDoesNotClose) {
  OutsideClick click = Open();
  click.Press(true, true, 10, 10, 5000);
  UR_EXPECT_FALSE(click.Release(true, 10, 19, kDrag));
}

UR_TEST(DialogDismiss_OnlyTheMainButton) {
  OutsideClick click = Open();
  click.Press(true, false, 10, 10, 5000);
  UR_EXPECT_FALSE(click.Release(true, 10, 10, kDrag));
  // a second button while the first is down ends the click
  click.Press(true, true, 10, 10, 6000);
  click.Press(true, false, 10, 10, 6050);
  UR_EXPECT_FALSE(click.Release(true, 10, 10, kDrag));
  UR_EXPECT_FALSE(click.Release(true, 10, 10, kDrag));
  // a gesture that was taken away
  click.Press(true, true, 10, 10, 7000);
  click.Cancel();
  UR_EXPECT_FALSE(click.Release(true, 10, 10, kDrag));
}

// The desktop takes the pointer to move a window: its release never comes.
UR_TEST(DialogDismiss_APressWithoutAReleaseHoldsNothingUp) {
  OutsideClick click = Open();
  click.Press(false, true, 10, 10, 5000);
  click.Press(true, true, 10, 10, 6000);
  UR_EXPECT_TRUE(click.Release(true, 10, 10, kDrag));
}

// A double click closes one dialog: the one under it was shown long ago, so
// nothing of its own holds the second half off.
UR_TEST(DialogDismiss_TheSecondHalfOfADoubleClickClosesNothing) {
  ClosingClick closing;
  UR_EXPECT_FALSE(closing.Takes(5000));
  closing.Closed(kOpening, 5000);
  UR_EXPECT_TRUE(closing.Takes(5200));
  UR_EXPECT_FALSE(closing.Takes(5400));
}

UR_TEST(DialogDismiss_AHeldEscapeIsOnePress) {
  EscapeKey escape;
  UR_EXPECT_TRUE(escape.Press(5000));
  UR_EXPECT_FALSE(escape.Press(5500));  // the first repeat waits longest
  UR_EXPECT_FALSE(escape.Press(5530));
  escape.Release();
  UR_EXPECT_TRUE(escape.Press(5600));
  // its release went to another app
  UR_EXPECT_TRUE(escape.Press(9000));
}

UR_TEST(DialogDismiss_TheOpeningClickDoesNotClose) {
  OutsideClick click = Open();
  // the second half of a double click on the button that opened it
  click.Press(true, true, 10, 10, 1399);
  UR_EXPECT_FALSE(click.Release(true, 10, 10, kDrag));
  click.Press(true, true, 10, 10, 1400);
  UR_EXPECT_TRUE(click.Release(true, 10, 10, kDrag));
}

UR_TEST(DialogDismiss_ComingBackFromAnotherAppDoesNotClose) {
  OutsideClick click = Open();
  click.Active(false, 5000);  // off to the mail for a code
  // the focus first, then the press that brought it
  click.Active(true, 60000);
  click.Press(true, true, 10, 10, 60010);
  UR_EXPECT_FALSE(click.Release(true, 10, 10, kDrag));
  // the next click is meant for the dialog
  click.Press(true, true, 10, 10, 61000);
  UR_EXPECT_TRUE(click.Release(true, 10, 10, kDrag));
  // the press first, then the focus
  click.Active(false, 70000);
  click.Press(true, true, 10, 10, 90000);
  click.Active(true, 90005);
  UR_EXPECT_FALSE(click.Release(true, 10, 10, kDrag));
}

UR_TEST(DialogDismiss_ADialogThatOpenedBehindAnotherAppStays) {
  OutsideClick click;
  click.Shown(/*active=*/false, kOpening, 1000);
  click.Active(true, 60000);
  click.Press(true, true, 10, 10, 60010);
  UR_EXPECT_FALSE(click.Release(true, 10, 10, kDrag));
}

UR_TEST(DialogDismiss_TheFocusMovingInsideTheAppIsNoReturn) {
  OutsideClick click = Open();
  // the press takes the focus from the dialog to the window under it
  click.Active(false, 5000);
  click.Press(true, true, 10, 10, 5005);
  click.Active(true, 5010);
  UR_EXPECT_TRUE(click.Release(true, 10, 10, kDrag));
  click.Active(false, 6000);
  click.Active(true, 6005);
  click.Press(true, true, 10, 10, 6010);
  UR_EXPECT_TRUE(click.Release(true, 10, 10, kDrag));
}

}  // namespace
