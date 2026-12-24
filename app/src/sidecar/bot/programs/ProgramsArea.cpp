// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ProgramsArea.hpp"

#include "sidecar/bot/programs/ArchiveScreen.hpp"
#include "sidecar/bot/programs/ImportScreen.hpp"
#include "sidecar/bot/programs/PlanScreen.hpp"
#include "sidecar/bot/programs/ProgramNotices.hpp"
#include "sidecar/bot/programs/ProgramsScreen.hpp"
#include "sidecar/bot/programs/ReviewerScreen.hpp"
#include "sidecar/bot/programs/ScheduleScreen.hpp"
#include "sidecar/bot/programs/SkillsScreen.hpp"
#include "sidecar/bot/programs/TemplateResultsScreen.hpp"
#include "sidecar/bot/programs/TemplatesScreen.hpp"

namespace urnw::sidecar::bot {
namespace {

template <typename Made>
Areas::Factory Linked(const BotLinkPtr& link) {
  return [link](const ScreenContext& context) -> Screen* {
    return Gtk::make_managed<Made>(context, link);
  };
}

}  // namespace

void AddPrograms(Areas& areas, const BotLinkPtr& link) {
  // the list, and one program of it over the list
  areas.AddScreen("T13", Linked<ProgramsScreen>(link));
  areas.AddScreen("T14", Linked<ProgramsScreen>(link));
  areas.AddScreen("T25", Linked<PlanScreen>(link));
  for (const bool shares : {false, true}) {
    areas.AddScreen(shares ? "T16" : "T15", [link, shares](const ScreenContext& context) -> Screen* {
      return Gtk::make_managed<ArchiveScreen>(context, link, shares);
    });
  }
  areas.AddScreen("T17", Linked<ImportScreen>(link));
  areas.AddScreen("T18", Linked<ScheduleScreen>(link));
  // the release's templates, and the update or the drafts of what one installed
  areas.AddScreen("T50", Linked<TemplatesScreen>(link));
  areas.AddScreen("T51", Linked<TemplatesScreen>(link));
  for (const bool reports : {false, true}) {
    areas.AddScreen(reports ? "T53" : "T52",
                    [link, reports](const ScreenContext& context) -> Screen* {
                      return Gtk::make_managed<TemplateResultsScreen>(context, link, reports);
                    });
  }
  // the release's skills, and one to get or one that was imported over them
  for (const char* screen : {"T54", "T55", "T56", "T57"}) {
    areas.AddScreen(screen, Linked<SkillsScreen>(link));
  }
  areas.AddScreen("T69", Linked<ReviewerScreen>(link));
  areas.AddFollower([](Host& host, Notices& notices) -> std::shared_ptr<void> {
    return std::make_shared<ProgramNotices>(host, notices);
  });
#ifdef UR_DEVELOPER_SHELL
  AddProgramPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::bot
