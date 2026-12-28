// Saving a private value on the Privacy page (sidecar/settings/SecretSaveSheet.cpp): where
// the value goes, and what the person reads.
// SPDX-License-Identifier: MPL-2.0
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace wiring = urnw::testing::wiring;

UR_TEST(SidecarSecretSave_TheValueLeavesItsFieldForOneCall) {
  const std::string sheet = wiring::ReadCode("sidecar/settings/SecretSaveSheet.cpp");
  const std::string save = wiring::FunctionBody(sheet, "void SecretSaveSheet::Save(");
  UR_EXPECT_TRUE(wiring::Before(save, "gtk_editable_set_text(", "c.save("));
  UR_EXPECT_TRUE(wiring::Before(save, "c.save(", "api_keys::Wipe(*typed);"));
  UR_EXPECT_TRUE(wiring::CountOf(sheet, "c.save(") == 1);
  // GTK's password buffer, which no input method learns from
  UR_EXPECT_TRUE(wiring::Contains(sheet, "secret_ = account::MakeSecretEntry("));
  // for another person nothing that was typed stays
  const std::string show = wiring::FunctionBody(sheet, "void SecretSaveSheet::Show(");
  UR_EXPECT_TRUE(wiring::Before(show, "if (!snapshot) {", "gtk_editable_set_text("));
}

UR_TEST(SidecarSecretSave_EachFaultHasItsWords) {
  const std::string sheet = wiring::ReadCode("sidecar/settings/SecretSaveSheet.cpp");
  for (const char* key :
       {"private_save_name_characters", "private_save_name_taken", "private_save_value_wrong",
        "private_save_place_gone", "private_save_failed", "private_save_unsure",
        "private_save_no_place", "private_save_value_line", "private_save_redacted"})
    UR_EXPECT_TRUE(wiring::CountOf(sheet, std::string("\"") + key + "\"") == 1);
  // an address that has to be read twice says why, as where an agent asks for a secret
  UR_EXPECT_TRUE(wiring::Contains(sheet, "AddressWords(place.address_flag)"));
}

UR_TEST(SidecarSecretSave_ItOpensUnderTheSavedSecrets) {
  const std::string page = wiring::ReadCode("sidecar/settings/PrivacyScreen.cpp");
  UR_EXPECT_TRUE(
      wiring::Before(page, "column().AddCard(saved_);", "column().AddCard(saveRow_);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "row.OnPress([this] { SaveSecret(); });"));
}
