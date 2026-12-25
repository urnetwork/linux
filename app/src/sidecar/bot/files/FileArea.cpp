// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/files/FileArea.hpp"

#include <string>

#include "sidecar/bot/files/FileScreen.hpp"

namespace urnw::sidecar::bot {

void AddFiles(Areas& areas) {
  // a file by its path, a draft of one, what the person's own words may mean, and a line of
  // a Go app's source
  for (const char* name : {"T43", "T44", "T46", "file_line"}) {
    areas.AddScreen(name, [](const ScreenContext& context) -> Screen* {
      return Gtk::make_managed<FileScreen>(context);
    });
  }
#ifdef UR_DEVELOPER_SHELL
  AddFilePreviews(areas);
#endif
}

}  // namespace urnw::sidecar::bot
