// Skills: the page of Settings (T87), a session's switch on its agent's page (T8), and
// SkillHub's library in the search of the featured skills (T54). What each decides by itself is
// run here. The pages need GTK and the SDK, so they are read as text.
// SPDX-License-Identifier: MPL-2.0
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "TestHarness.hpp"
#include "WiringSource.hpp"
#include "sidecar/bot/programs/LibraryRead.hpp"
#include "sidecar/settings/SkillLibraryRules.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using namespace urnw::sidecar;
using settings::LibraryAct;

constexpr const char* kPage = "sidecar/settings/SkillLibraryScreen.cpp";
constexpr const char* kSearch = "sidecar/bot/programs/SkillsScreen.cpp";

struct Library {
  std::string library_state_id;
  bool can_delete = false;
  bool can_update = false;
  std::string problem_text = {};
  bool updating = false;
};
struct Read {
  std::string state;
  bool refreshing = false;
};

ReadView Says(const std::string& message) {
  ReadView view;
  view.body = ReadBody::Message;
  view.message = message;
  return view;
}
ReadView Content() {
  ReadView view;
  view.body = ReadBody::Content;
  return view;
}
Library At(const std::string& stateId, bool canDelete = false, bool canUpdate = false) {
  Library library;
  library.library_state_id = stateId;
  library.can_delete = canDelete;
  library.can_update = canUpdate;
  return library;
}
std::optional<Read> Of(const std::string& state, bool refreshing = false) {
  return Read{state, refreshing};
}

}  // namespace

UR_TEST(SidecarSkillLibrary_EachStateOffersItsOneAct) {
  UR_EXPECT_TRUE(settings::LibraryActOf(At("here", true)) == LibraryAct::Delete);
  // the usual first one: nobody wanted it on this device yet
  UR_EXPECT_TRUE(settings::LibraryActOf(At("deleted")) == LibraryAct::Download);
  UR_EXPECT_TRUE(settings::LibraryActOf(At("coming", true)) == LibraryAct::None);
  UR_EXPECT_TRUE(settings::LibraryActOf(At("coming", true, true)) == LibraryAct::DownloadNow);
  UR_EXPECT_TRUE(settings::LibraryActOf(At("waiting", true, true)) == LibraryAct::DownloadNow);
  UR_EXPECT_TRUE(settings::LibraryActOf(At("waiting", true)) == LibraryAct::None);
  UR_EXPECT_TRUE(settings::LibraryActOf(At("something_newer")) == LibraryAct::None);
}

UR_TEST(SidecarSkillLibrary_ADownloadCanBeEndedBesideDownloadNow) {
  UR_EXPECT_TRUE(settings::LibraryDeletesFromMenu(At("coming", true)));
  UR_EXPECT_TRUE(settings::LibraryDeletesFromMenu(At("waiting", true, true)));
  // here its own button does it, and there is nothing to end where it isn't
  UR_EXPECT_FALSE(settings::LibraryDeletesFromMenu(At("here", true)));
  UR_EXPECT_FALSE(settings::LibraryDeletesFromMenu(At("deleted")));
}

// One that failed isn't said to be downloading, and one that is tried again is.
UR_TEST(SidecarSkillLibrary_ADownloadThatFailedSaysSo) {
  Library library = At("coming", true, true);
  UR_EXPECT_FALSE(settings::LibraryDownloadFailed(library));
  library.problem_text = "the answer ended early";
  UR_EXPECT_TRUE(settings::LibraryDownloadFailed(library));
  library.updating = true;
  UR_EXPECT_FALSE(settings::LibraryDownloadFailed(library));
  library.updating = false;
  library.library_state_id = "here";
  UR_EXPECT_FALSE(settings::LibraryDownloadFailed(library));
}

UR_TEST(SidecarSkillLibrary_OneThatWaitedIsOnItsWayOnceItIsAskedFor) {
  UR_EXPECT_TRUE(settings::LibraryIsDownloading(At("coming")));
  Library library = At("waiting", true, true);
  UR_EXPECT_FALSE(settings::LibraryIsDownloading(library));
  library.updating = true;
  UR_EXPECT_TRUE(settings::LibraryIsDownloading(library));
  // it is here before the act is known to be over
  library.library_state_id = "here";
  UR_EXPECT_FALSE(settings::LibraryIsDownloading(library));
}

UR_TEST(SidecarSkillLibrary_ADeviceThatKeepsNoneHasNoCard) {
  UR_EXPECT_FALSE(settings::HasLibraryCard(At("none")));
  for (const char* state : {"here", "coming", "waiting", "deleted", ""})
    UR_EXPECT_TRUE_MSG(state, settings::HasLibraryCard(At(state)));
}

UR_TEST(SidecarSkillLibrary_OneSentenceOnlyWhereEveryCardSaysIt) {
  const ReadView older = Says("ur is older");
  const ReadView page = settings::ViewOfCards({older, older, older});
  UR_EXPECT_TRUE(page.body == ReadBody::Message && page.message == older.message);
  // one that fails, or is still on its way, leaves the others
  for (const ReadView& third : {Says("It couldn't be read."), Content(), ReadView()})
    UR_EXPECT_TRUE(settings::ViewOfCards({older, older, third}).body == ReadBody::Content);
  UR_EXPECT_TRUE(settings::ViewOfCards({Content(), Content(), older}).body == ReadBody::Content);
}

UR_TEST(SidecarSkillLibrary_NothingGoesBeforeTheQuestionsYes) {
  const std::string page = wiring::ReadCode(kPage);
  for (const auto& [ask, act] : std::vector<std::pair<std::string, std::string>>{
           {"void AskDelete()", "c.deleteLibrary()"},
           {"void AskRemove(", "c.removeOwnSkill(key)"}}) {
    UR_EXPECT_TRUE_MSG(act, wiring::CountOf(page, act) == 1);
    const std::string body = wiring::FunctionBody(page, ask);
    UR_EXPECT_TRUE_MSG(act, wiring::Before(body, "Confirm(*this,", act));
    UR_EXPECT_TRUE_MSG(act, wiring::Before(body, ", true},", act));
  }
  UR_EXPECT_FALSE(wiring::Contains(page, "ButtonKind::Primary"));
  UR_EXPECT_FALSE(wiring::Contains(page, "ShowFoot("));
}

UR_TEST(SidecarSkillLibrary_WordsFromOutsideAreOnlyText) {
  const std::string page = wiring::ReadCode(kPage);
  UR_EXPECT_TRUE(wiring::Contains(page, "InSentence(command.name)"));
  UR_EXPECT_TRUE(wiring::Contains(page, "row.SetTitle(Shown(skill.name));"));
  UR_EXPECT_TRUE(wiring::Contains(page, "return JoinFacts({words, Shown(reason)});"));
  const std::string row =
      wiring::FunctionBody(wiring::ReadCode(kSearch), "void SkillsScreen::DrawLibrarySkill(");
  for (const char* word : {"name", "description", "repository", "license"})
    UR_EXPECT_TRUE_MSG(word, wiring::Contains(row, "Shown(skill." + std::string(word) + ")"));
  for (const std::string& code : {page, row}) {
    for (const char* never : {"markup", "MakeLink", "LinkButton", "<a "})
      UR_EXPECT_FALSE(wiring::Contains(code, never));
  }
}

// An error id has the app's own words for it, and one this version doesn't know the core's.
UR_TEST(SidecarSkillLibrary_EachReasonHasItsWords) {
  const std::string words =
      wiring::FunctionBody(wiring::ReadCode(kPage), "std::string SkillLibraryErrorWords(");
  UR_EXPECT_TRUE(wiring::Contains(words, "ReadErrorLine(id, {})"));
  for (const char* id : {"SidecarStaleOffline", "SidecarViewNotBuilt",
                         "SidecarSkillLibraryErrorNotAllowed", "SidecarSkillLibraryErrorGone"})
    UR_EXPECT_TRUE_MSG(id, wiring::Contains(words, std::string("urnet::") + id));
  UR_EXPECT_TRUE(wiring::Before(words, "SidecarSkillLibraryErrorGone", "\"go_app_error_failed\""));
}

UR_TEST(SidecarSkillLibrary_ASessionsSwitchIsThereOnlyWhereItCanBeSet) {
  const std::string page = wiring::ReadCode("sidecar/bot/AgentScreen.cpp");
  UR_EXPECT_TRUE(wiring::Contains(page, "library_->set_visible(shown_->can_set_skill_library);"));
  UR_EXPECT_TRUE(wiring::Contains(page, "library_->SetSwitch(shown_->skill_library_on"));
  UR_EXPECT_EQ(size_t{1}, wiring::CountOf(page, "c.setSkillLibraryOn(on)"));
  // it stands right under the facts
  UR_EXPECT_TRUE(wiring::Before(page, "content_.AddCard(facts_);", "parts->Add(*library_);"));
  UR_EXPECT_TRUE(wiring::Before(page, "parts->Add(*library_);", "parts->Add(*started_);"));
}

UR_TEST(SidecarSkillLibrary_TheSearchShowsItOnlyWhereItCanBeSearched) {
  UR_EXPECT_FALSE(bot::ShowsLibrary(std::optional<Read>()));
  UR_EXPECT_FALSE(bot::ShowsLibrary(Of("unavailable")));
  for (const char* state : {"loading", "content", "empty", "failed", "locked", "not_allowed"})
    UR_EXPECT_TRUE_MSG(state, bot::ShowsLibrary(Of(state)));
}

// The words of a search aren't said to match nothing before they were looked for.
UR_TEST(SidecarSkillLibrary_AnEmptyAnswerIsOfItsOwnSearch) {
  UR_EXPECT_TRUE(bot::OfThisSearch(Says("Nothing"), *Of("empty", true)).body == ReadBody::Loading);
  UR_EXPECT_TRUE(bot::OfThisSearch(Says("Nothing"), *Of("empty")).body == ReadBody::Message);
  // rows stay until the next ones are here
  UR_EXPECT_TRUE(bot::OfThisSearch(Content(), *Of("content", true)).body == ReadBody::Content);
}

// The shell's row of that id opens it.
UR_TEST(SidecarSkillLibrary_ThePageHasItsRow) {
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode(kPage), "areas.AddScreen(\"skills\","));
  UR_EXPECT_TRUE(wiring::Contains(wiring::ReadCode("sidecar/settings/SettingsRows.cpp"),
                                  "if (id == \"skills\")"));
}
