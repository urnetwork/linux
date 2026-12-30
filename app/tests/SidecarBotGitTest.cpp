// Git and the other sign-ins (T78 to T84): what the page decides by itself, and that a
// private key the person brings is in one place, is overwritten and is never drawn.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"
#include "WiringSource.hpp"

#include <cstring>
#include <map>
#include <string>

#include "sidecar/bot/git/GitRules.hpp"
#include "sidecar/bot/git/KeyBytes.hpp"

namespace {

namespace wiring = urnw::testing::wiring;
using namespace urnw::sidecar::bot;

constexpr const char* kSheet = "sidecar/bot/git/GitSheet.cpp";
constexpr const char* kForm = "sidecar/bot/git/KeyForm.cpp";

// The ids of the sdk that begin with name and have no words of their own in a source,
// where each stands as test does.
std::string WithoutWords(const std::string& file, const std::string& name,
                         const std::string& silent, const std::string& source,
                         const std::string& before, size_t least) {
  std::string left;
  std::map<std::string, std::string> said;
  size_t found = 0;
  for (const std::string& id :
       wiring::NamesIn(wiring::ReadSdk(file), "(" + name + "[A-Za-z]+) += \"")) {
    if (silent.find(" " + id.substr(name.size()) + " ") != std::string::npos) continue;
    ++found;
    const size_t at = source.find(before + "urnet::" + id + ")");
    const size_t words = at == std::string::npos ? at : source.find("T_(\"", at);
    const size_t next = at == std::string::npos ? at : source.find(before, at + 1);
    const std::string key =
        words == std::string::npos || next < words
            ? std::string()
            : source.substr(words + 4, source.find('"', words + 4) - words - 4);
    if (key.empty() || !said.emplace(key, id).second) left += " " + id;
  }
  return found < least ? "only " + std::to_string(found) + " ids" : left;
}

}  // namespace

// A question comes before all else, and what was opened is there again only after both.
UR_TEST(SidecarBotGit_AQuestionStandsOverWhatWasOpened) {
  const GitShown opened{GitPage::AddRepository, {}};
  const std::string connection = "own_connection";
  const std::string host = "host_key";
  const std::string first = "no_key";
  const std::string which = "key";
  const std::string newer = "something_newer";
  UR_EXPECT_TRUE(GitShownNow(opened, nullptr, false) == opened);
  UR_EXPECT_TRUE(GitShownNow(opened, nullptr, true).page == GitPage::KeySteps);
  UR_EXPECT_TRUE(GitShownNow(opened, &connection, true).page == GitPage::OwnConnection);
  UR_EXPECT_TRUE(GitShownNow(opened, &host, false).page == GitPage::HostKey);
  UR_EXPECT_TRUE(GitShownNow(opened, &first, false).page == GitPage::FirstKey);
  UR_EXPECT_TRUE(GitShownNow(opened, &which, false).page == GitPage::WhichKey);
  // one that this version doesn't know can only be left
  UR_EXPECT_TRUE(GitShownNow(opened, &newer, false).page == GitPage::UnknownQuestion);
  UR_EXPECT_TRUE(GitShownNow({}, nullptr, false).page == GitPage::None);
  for (const GitPage page : {GitPage::OwnConnection, GitPage::HostKey, GitPage::FirstKey,
                             GitPage::WhichKey, GitPage::UnknownQuestion}) {
    UR_EXPECT_TRUE(IsGitQuestion(page));
  }
  for (const GitPage page : {GitPage::None, GitPage::KeySteps, GitPage::Person,
                             GitPage::RepositoryKey, GitPage::RemoveHost}) {
    UR_EXPECT_FALSE(IsGitQuestion(page));
  }
}

UR_TEST(SidecarBotGit_AFormClosesOnSuccessOnly) {
  for (const char* done : {"person_saved", "person_no_address", "key_saved", "key_replaced",
                           "repository_added", "host_is_there", "something_newer"}) {
    UR_EXPECT_TRUE_MSG(done, GitNoticeIsDone(done));
  }
  for (const char* open : {"", "refused", "check"}) {
    UR_EXPECT_FALSE(GitNoticeIsDone(open));
  }
}

UR_TEST(SidecarBotGit_WhatIsKnownIsOfTheOfferedAddress) {
  UR_EXPECT_TRUE(IsOfferedAddress("git@dana.example", "git@dana.example"));
  UR_EXPECT_TRUE(IsOfferedAddress("  Git@Dana.example ", "git@dana.example"));
  UR_EXPECT_FALSE(IsOfferedAddress("dana@dana.example", "git@dana.example"));
  UR_EXPECT_FALSE(IsOfferedAddress("git@dana.example.org", "git@dana.example"));
  UR_EXPECT_FALSE(IsOfferedAddress("", ""));
}

constexpr size_t kMost = 1000;

// Zeros stand for a key.
UR_TEST(SidecarBotGit_AFileIsTakenWholeOrNotAtAll) {
  const std::shared_ptr<KeyBytes> room = KeyBytes::Room(kMost);
  UR_EXPECT_EQ(kMost + 1, room->room());
  UR_EXPECT_FALSE(room->Took(0));
  UR_EXPECT_TRUE(room->Took(1));
  UR_EXPECT_TRUE(room->Took(kMost));
  UR_EXPECT_EQ(static_cast<int32_t>(kMost), room->size());
  // one byte more says that the file goes on
  UR_EXPECT_FALSE(room->Took(kMost + 1));
  UR_EXPECT_EQ(int32_t{0}, room->size());

  UR_EXPECT_EQ(int32_t{0}, KeyBytes::Of(nullptr, kMost)->size());
  UR_EXPECT_EQ(int32_t{4}, KeyBytes::Of("0000", kMost)->size());
  UR_EXPECT_TRUE(KeyBytes::Of(std::string(kMost, '0').c_str(), kMost) != nullptr);
  UR_EXPECT_TRUE(KeyBytes::Of(std::string(kMost + 1, '0').c_str(), kMost) == nullptr);
}

// The controller clears what it is given, and another try needs the key.
UR_TEST(SidecarBotGit_TheControllerGetsACopy) {
  const std::shared_ptr<KeyBytes> key = KeyBytes::Of("0000", kMost);
  const std::shared_ptr<KeyBytes> copy = key->Copy();
  UR_EXPECT_EQ(int32_t{4}, copy->size());
  memset(copy->data(), 'x', 4);
  UR_EXPECT_EQ(0, memcmp(key->data(), "0000", 4));

  const std::string form = wiring::ReadCode(kForm);
  const std::string send = wiring::FunctionBody(
      form, "void KeyForm::Send(const std::string& replaces, const GitAct& act) {");
  UR_EXPECT_TRUE(wiring::Contains(send, "key = brought_->Copy()"));
  UR_EXPECT_FALSE(wiring::Contains(send, "brought_->data()"));
}

// Its bytes have no way into a label, a log or a text, and go with the form.
UR_TEST(SidecarBotGit_AKeyIsNeverDrawn) {
  const std::string holder = wiring::ReadCode("sidecar/bot/git/KeyBytes.hpp");
  UR_EXPECT_TRUE(wiring::Contains(
      wiring::FunctionBody(holder, "~KeyBytes() {"),
      "explicit_bzero(bytes_.data(), bytes_.size());"));
  UR_EXPECT_FALSE(wiring::Contains(holder, "std::string"));
  const std::string form = wiring::ReadCode(kForm);
  const std::string take = wiring::FunctionBody(
      form,
      "void KeyForm::Take(const std::shared_ptr<KeyBytes>& key, const std::string& name) {");
  UR_EXPECT_FALSE(wiring::Contains(take, "data()"));
  const std::string paste = wiring::FunctionBody(form, "void KeyForm::Paste() {");
  UR_EXPECT_TRUE(wiring::Before(paste, "KeyBytes::Of(text, kMost)", "explicit_bzero(text, strlen(text));"));
  UR_EXPECT_TRUE(wiring::Before(paste, "explicit_bzero(text, strlen(text));", "g_free(text);"));
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(form, "void KeyForm::SetBrings(bool brings) {"),
                                  "if (!brings) Forget();"));
  for (const char* source : {kForm, kSheet, "sidecar/bot/git/GitScreen.cpp"}) {
    const std::string code = wiring::ReadCode(source);
    for (const char* log : {"g_message(", "g_warning(", "g_debug(", "g_print", "std::cerr"}) {
      UR_EXPECT_FALSE(wiring::Contains(code, log));
    }
    // and nobody looks for a key by themselves
    UR_EXPECT_FALSE(wiring::Contains(code, ".ssh"));
  }
}

// Each yes that can't be taken back waits for the end of what is said, and names what was
// on screen.
UR_TEST(SidecarBotGit_AYesIsToWhatWasRead) {
  const std::string foot =
      wiring::FunctionBody(wiring::ReadCode(kSheet), "void GitSheet::ShowFoot() {");
  UR_EXPECT_TRUE(wiring::Contains(foot, "if (isRead()) run();"));
  UR_EXPECT_TRUE(wiring::Before(foot, "agrees([this, shown = fingerprint_] {", "c.confirmHost(shown);"));
  UR_EXPECT_TRUE(wiring::Before(foot, "agrees([this, host = host_] {", "c.allowOwnConnection(host);"));
  UR_EXPECT_TRUE(wiring::Before(foot, "agrees([this, page = shown_.page, about = shown_.about] {",
                                "c.removeKey(about);"));
  UR_EXPECT_TRUE(wiring::Contains(foot, "SetAccept(*foot_.primary(), said_, !busy_);"));
}

// Whether the person's cloud computers may use a repository: the switch shows the list's word.
// Letting them in asks first, and only the yes calls the core; ending it asks nothing.
UR_TEST(SidecarBotGit_CloudComputersGoByTheList) {
  const std::string sheet = wiring::ReadCode(kSheet);
  const std::string draw = wiring::FunctionBody(sheet, "void GitSheet::DrawCloud(");
  // drawn again from the list after a press
  UR_EXPECT_TRUE(wiring::Before(draw, "cloud_->SetSwitch(repository->cloud_computers,",
                                "DrawCloud();"));
  UR_EXPECT_TRUE(wiring::Before(draw, "if (allowed) return AskCloud();",
                                "c.setRepositoryCloudComputers(name, false)"));
  UR_EXPECT_FALSE(wiring::Contains(draw, "c.setRepositoryCloudComputers(name, true)"));
  UR_EXPECT_FALSE(wiring::Contains(draw, "c.setRepositoryCloudComputers(name, allowed)"));
  UR_EXPECT_TRUE(wiring::Contains(draw, "set_sensitive(now_.can_change)"));
  const std::string ask = wiring::FunctionBody(sheet, "void GitSheet::AskCloud(");
  UR_EXPECT_TRUE(wiring::Before(ask, "Confirm(*this,", "\"approval_act_git_repository_use\""));
  UR_EXPECT_TRUE(wiring::Before(ask, "Shown(repository->name)", "\"approval_note_does_git_cloud\""));
  UR_EXPECT_TRUE(wiring::Before(ask, "\"approval_note_does_git_cloud\"", "\"turn_on\""));
  // the yes holds for what was asked about, where it can still be given
  UR_EXPECT_TRUE(wiring::Before(ask, "\"turn_on\"", "if (alive.expired()) return;"));
  UR_EXPECT_TRUE(wiring::Before(ask, "if (alive.expired()) return;", "asked->address != address"));
  UR_EXPECT_TRUE(wiring::Before(ask, "asked->address != address",
                                "c.setRepositoryCloudComputers(name, true)"));
  // no other way to let them in
  size_t calls = 0;
  for (size_t at = 0; (at = sheet.find("setRepositoryCloudComputers(", at)) != std::string::npos; ++at)
    ++calls;
  UR_EXPECT_EQ(calls, size_t{2});
  UR_EXPECT_TRUE(wiring::Contains(wiring::FunctionBody(sheet, "void GitSheet::MakeRepository("),
                                  "\"git_repository_cloud_note\""));
}

// One without them read "Something went wrong", or the due time stood there alone.
UR_TEST(SidecarBotGit_EveryRefusalAndEachDeadlinesSourceHasWords) {
  const std::string file = "sidecar_git_snapshot.go";
  if (wiring::ReadSdk(file).empty())
    UR_SKIP("no sdk beside this repository (set URNETWORK_SDK_SOURCE)");
  // Failed is the failure itself, and only ur.io is told OwnNever
  UR_EXPECT_EQ("", WithoutWords(file, "SidecarGitRefused", " None Failed OwnNever ",
                                wiring::FunctionBody(
                                    wiring::ReadCode("sidecar/bot/git/GitWords.cpp"),
                                    "std::string GitRefusalWords("),
                                "if (is(", 27));
  UR_EXPECT_EQ("", WithoutWords("sidecar_run_deadline_view_controller.go", "SidecarRunDue",
                                " None ",
                                wiring::FunctionBody(
                                    wiring::ReadCode("sidecar/bot/RunDeadline.cpp"),
                                    "std::string DueWords("),
                                "if (card.due_from == ", 6));
}
