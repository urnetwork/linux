// What Settings' product-updates row does after a change's call failed
// (ProductUpdatesFailure.hpp), with the sdk's AccountPreferencesViewController
// semantics: an unknown outcome reads the row again, and says it couldn't
// confirm only when the row does not show the change; busy and sign in again
// change nothing; a plain failure goes back as before (linux audit LIN-10).
// Every failure used to snap the row back as failed, so a change the server
// held showed the old value, and the retry mailed a second link or was
// refused as rate limited.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <string>

#include "ProductUpdatesFailure.hpp"

namespace pu = urnw::product_updates;

UR_TEST(ProductUpdatesFailure_AnUnknownChangeReadsTheRowAgain) {
  for (const char* kind : {"outcome_unknown", "in_progress"}) {
    const pu::AfterSetFailure after = pu::AfterSetFailureFor(kind);
    UR_EXPECT_TRUE_MSG(kind, after.rereadRow);
    UR_EXPECT_TRUE_MSG(kind, after.errorCode == "outcome_unknown");
  }
  // a read that shows the change is no error; one that does not says so
  UR_EXPECT_TRUE(pu::AfterReread(true, true).empty());
  UR_EXPECT_TRUE(pu::AfterReread(false, false).empty());
  UR_EXPECT_TRUE(pu::AfterReread(true, false) == "outcome_unknown");
}

UR_TEST(ProductUpdatesFailure_AFailureThatChangedNothingIsWordedByItsKind) {
  const struct {
    const char* kind;
    const char* code;
  } cases[] = {
      {"retry_shortly", "retry_shortly"},
      {"not_sent", "not_sent"},
      {"failed", "failed"},
      {"", "failed"},
  };
  for (const auto& c : cases) {
    const pu::AfterSetFailure after = pu::AfterSetFailureFor(c.kind);
    UR_EXPECT_TRUE_MSG(c.kind, !after.rereadRow && after.errorCode == c.code);
  }
}
