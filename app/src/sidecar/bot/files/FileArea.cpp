// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/files/FileArea.hpp"

#include <string>

#include "sidecar/bot/files/FileScreen.hpp"

namespace urnw::sidecar::bot {

void AddFiles(Areas& areas) {
  // a file by its path, a draft of one, and what the person's own words may mean
  for (const char* name : {"T43", "T44", "T46"}) {
    areas.AddScreen(name, [](const ScreenContext& context) -> Screen* {
      return Gtk::make_managed<FileScreen>(context);
    });
  }
#ifdef UR_DEVELOPER_SHELL
  AddFilePreviews(areas);
#endif
}

}  // namespace urnw::sidecar::bot
