// The person's own provider keys (A7 to A9): what of them the pages decide by themselves,
// and that a typed key is in its field alone.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <string>

#include "sidecar/bot/compute/ProviderKeyRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using namespace urnw::sidecar::bot;

}  // namespace

UR_TEST(SidecarProviderKeys_ADotOnlyWhereThePersonIsAsked) {
  UR_EXPECT_EQ(int64_t{0}, AsksOfPerson({}));
  UR_EXPECT_EQ(int64_t{0}, AsksOfPerson({"waiting", "unchecked", "open", "unpriced"}));
  UR_EXPECT_EQ(int64_t{4}, AsksOfPerson({"type_again", "refused", "choices", "former", "open"}));
}

// What is typed stays while the step does, and a text that is agreed to starts anew when it
// changes.
UR_TEST(SidecarProviderKeys_AStepKeepsItsFields) {
  const std::string address = KeyStepPage("address", "connect", "custom", "");
  UR_EXPECT_TRUE(address == KeyStepPage("address", "connect", "custom", "a refusal's text"));
  UR_EXPECT_TRUE(address != KeyStepPage("key", "connect", "custom", ""));
  UR_EXPECT_TRUE(address != KeyStepPage("address", "replace", "custom", ""));
  UR_EXPECT_TRUE(KeyStepPage("terms", "connect", "p", "one") !=
                 KeyStepPage("terms", "connect", "p", "two"));
  UR_EXPECT_TRUE(KeyStepPage("warning", "allow", "p", "one") !=
                 KeyStepPage("warning", "allow", "p", "two"));
}

UR_TEST(SidecarProviderKeys_OnlyTheSaveHoldsTheSheet) {
  UR_EXPECT_TRUE(KeyStepHeld("saving"));
  for (const char* kind : {"address", "opening", "terms", "key", "checking", "unreachable",
                           "choices", "warning", "confirm"}) {
    UR_EXPECT_FALSE(KeyStepHeld(kind));
  }
}

UR_TEST(SidecarProviderKeys_ThePersonNamesWhatTheProviderDoesNot) {
  UR_EXPECT_TRUE(AddsModelsByName("none") && AddsModelsByName("unread"));
  UR_EXPECT_FALSE(AddsModelsByName("ready") || AddsModelsByName("loading"));
  UR_EXPECT_TRUE(TakesPrice(true, false, false));
  UR_EXPECT_TRUE(TakesPrice(true, true, true));
  UR_EXPECT_FALSE(TakesPrice(true, true, false));
  UR_EXPECT_FALSE(TakesPrice(false, false, false));
}

UR_TEST(SidecarProviderKeys_SpaceIsNoText) {
  UR_EXPECT_FALSE(HasText(nullptr));
  UR_EXPECT_FALSE(HasText(""));
  UR_EXPECT_FALSE(HasText(" \t\n"));
  UR_EXPECT_TRUE(HasText(" x"));
  UR_EXPECT_TRUE(HasText("é"));
}

// The key leaves its field in the press that hands it over: the field is empty before the
// controller is asked, the one buffer is wiped, and nothing of it is a member or a log line.
UR_TEST(SidecarProviderKeys_TheKeyIsInItsFieldAlone) {
  const std::string sheet = wiring::ReadCode("sidecar/bot/compute/ProviderKeySheet.cpp");
  const std::string submit = wiring::FunctionBody(sheet, "void ProviderKeySheet::SubmitKey() {");
  UR_EXPECT_TRUE(wiring::Before(submit, "gtk_editable_set_text(GTK_EDITABLE(key_->gobj()), \"\");",
                                "c.submitKey("));
  UR_EXPECT_TRUE(wiring::Before(submit, "c.submitKey(", "api_keys::Wipe(*typed);\n  });"));
  UR_EXPECT_TRUE(wiring::Contains(submit, "[](std::string* key) {\n    api_keys::Wipe(*key);"));
  // the field is read there and where its button asks whether there is something in it
  size_t reads = 0;
  for (size_t at = sheet.find("TypedIn(*key_)"); at != std::string::npos;
       at = sheet.find("TypedIn(*key_)", at + 1)) {
    ++reads;
  }
  UR_EXPECT_EQ(size_t{2}, reads);
  UR_EXPECT_FALSE(wiring::Contains(sheet, "g_message(") || wiring::Contains(sheet, "g_warning(") ||
                  wiring::Contains(sheet, "g_debug("));
  // an input method neither learns it nor corrects it, and another step empties the field
  UR_EXPECT_TRUE(wiring::Contains(sheet, "key_ = account::MakeSecretEntry(TitleOf(step));"));
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(wiring::ReadCode("sidecar/account/AccountParts.cpp"),
                           "Gtk::PasswordEntry* MakeSecretEntry(const Glib::ustring& name) {"),
      "GTK_INPUT_HINT_PRIVATE | GTK_INPUT_HINT_NO_SPELLCHECK"));
  const std::string make =
      wiring::FunctionBody(sheet, "void ProviderKeySheet::Make(const Step& step) {");
  UR_EXPECT_TRUE(wiring::Contains(
      make, "if (key_) gtk_editable_set_text(GTK_EDITABLE(key_->gobj()), \"\");"));
}
