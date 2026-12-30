// DESIGNSTYLE "Controls: one look for each kind". Every switch, check box,
// scale, spinner and field of the app is drawn by the one block in UrTheme.cpp,
// whole, so nothing of the desktop's theme shows; no screen restyles one, and
// no radio button shows its ring.
#include <filesystem>
#include <map>
#include <regex>
#include <string>

#include "TestHarness.hpp"
#include "WiringSource.hpp"

namespace {

namespace wiring = urnw::testing::wiring;

// every source of the app, by its path under src/
std::map<std::string, std::string> Sources() {
  std::map<std::string, std::string> out;
  for (const auto& entry : std::filesystem::recursive_directory_iterator(UR_SRC_DIR)) {
    const std::string extension = entry.path().extension().string();
    if (!entry.is_regular_file() || (extension != ".cpp" && extension != ".hpp")) continue;
    const std::string name = std::filesystem::relative(entry.path(), UR_SRC_DIR).generic_string();
    out[name] = wiring::ReadCode(name);
  }
  return out;
}

}  // namespace

UR_TEST(ControlLook_TheStyleSheetDrawsTheWholeControl) {
  const std::string theme = wiring::ReadCode("UrTheme.cpp");
  for (const char* line : {
           "switch, switch:hover, switch:active, switch:checked, switch:disabled {",
           "switch:checked { background-color: $blue; background-image: none; }",
           "switch:disabled { opacity: 0.38; }",
           "switch.ur-busy > slider, switch.ur-busy:checked > slider {",
           "checkbutton > check {",
           "checkbutton:disabled { opacity: 0.38; }",
           "checkbutton.ur-choice > radio {",
           "scale > trough > highlight {",
           "scale > trough > slider {",
           "spinner:checked { opacity: 1; animation: ur-spin 1s linear infinite; }",
           "entry:focus-within { border: 1px solid $blue; }",
           "entry.search, entry.ur-sc-search { border-radius: 999px; }",
           ".linked > button:checked {"}) {
    UR_EXPECT_TRUE_MSG(line, wiring::Contains(theme, line));
  }
  // nothing of a switch is left to the desktop: no edge, shadow or picture
  UR_EXPECT_TRUE(wiring::Contains(
      theme, "background-color: $controlOff; background-image: none; box-shadow: none;"));
}

UR_TEST(ControlLook_NoScreenRestylesAControl) {
  // a style rule that opens on a control's element
  const std::regex rule(R"((^|\n)[ \t]*(switch|checkbutton|spinner|scale)([.:> ][^;(){}=]*)?\{)");
  for (const auto& [name, code] : Sources()) {
    if (name == "UrTheme.cpp") continue;  // the kit
    UR_EXPECT_TRUE_MSG(name + " restyles a control", !std::regex_search(code, rule));
  }
}

UR_TEST(ControlLook_NoRadioButtonShowsARing) {
  const std::regex joins(R"((->|\.)set_group\(\*|gtk_check_button_set_group\()");
  for (const auto& [name, code] : Sources()) {
    // a toggle button's group is a segmented control or a row of tabs, not a ring
    const bool radios = wiring::Contains(code, "CheckButton") || wiring::Contains(code, "CHECK_BUTTON");
    if (!radios || !std::regex_search(code, joins)) continue;
    UR_EXPECT_TRUE_MSG(name + " groups check buttons without kit::MakeChoice",
                       wiring::Contains(code, "kit::MakeChoice"));
  }
}

// The ring is the spinner's own box, so one that fills a taller row is an oval.
UR_TEST(ControlLook_EverySpinnerKeepsItsSquare) {
  const std::regex made(R"((\w[\w.]*) = Gtk::make_managed<Gtk::Spinner>\(\);)");
  for (const auto& [name, code] : Sources()) {
    for (std::sregex_iterator it(code.begin(), code.end(), made), none; it != none; ++it) {
      const std::string spinner = (*it)[1].str();
      for (const char* align : {"->set_halign(Gtk::Align::CENTER);", "->set_valign(Gtk::Align::"}) {
        UR_EXPECT_TRUE_MSG(name + ": " + spinner + " is not kept square",
                           wiring::Contains(code, spinner + align));
      }
    }
  }
}

// On or off is always a switch. A check button marks lines of a list, is the
// yes to a text, or is one of more drawn as a row (kit::MakeChoice).
UR_TEST(ControlLook_OnOrOffIsASwitch) {
  const std::map<std::string, const char*> boxes = {
      {"AuthViews.cpp", "the yes to the terms"},
      {"MainWindow.cpp", "the yes to the terms"},
      {"SplitRulesSheet.cpp", "lines of a list"},
      {"sidecar/bot/files/PageRow.cpp", "lines of a list"},
      {"sidecar/bot/files/PdfPart.cpp", "a document's own form fields"},
      {"AccountPage.cpp", "one of more"},
      {"ConnectionRegionSheet.cpp", "one of more"},
      {"DnsSheet.cpp", "one of more"},
      {"Onboarding.cpp", "one of more"},
      {"PaymentMethodRow.cpp", "one of more"},
      {"PaneKit.cpp", "kit::MakeChoiceRow"},
      {"TrayDestination.hpp", "a question's answers"},
  };
  const std::regex made(R"(make_managed<Gtk::CheckButton>|gtk_check_button_new)");
  for (const auto& [name, code] : Sources()) {
    if (!std::regex_search(code, made)) continue;
    UR_EXPECT_TRUE_MSG(name + " makes a check box: on or off is a switch", boxes.count(name) == 1);
  }
}
