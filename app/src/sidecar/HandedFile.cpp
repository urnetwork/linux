// SPDX-License-Identifier: MPL-2.0
#include "sidecar/HandedFile.hpp"

#include <glib.h>
#include <glib/gstdio.h>

namespace urnw::sidecar {
namespace {

// The files in `folder` go; it holds no folders.
void Empty(const std::string& folder) {
  GDir* const files = g_dir_open(folder.c_str(), 0, nullptr);
  if (!files) return;
  while (const gchar* name = g_dir_read_name(files)) g_unlink((folder + "/" + name).c_str());
  g_dir_close(files);
}

std::string LastPart(const std::string& name) {
  gchar* const last = g_path_get_basename(name.c_str());
  const std::string part = last;
  g_free(last);
  return part.empty() || part == "." || part == ".." || part == "/" ? "file" : part;
}

}  // namespace

std::string HandedFile(const std::string& kind, const std::string& name,
                       const std::string& content) {
  const std::string folder =
      std::string(g_get_user_cache_dir()) + "/urnetwork/handed/" + LastPart(kind);
  if (g_mkdir_with_parents(folder.c_str(), 0700) != 0) return {};
  Empty(folder);
  const std::string path = folder + "/" + LastPart(name);
  // 0600 from the start: written anew under another name, and then put in its place
  if (!g_file_set_contents_full(path.c_str(), content.data(), static_cast<gssize>(content.size()),
                                G_FILE_SET_CONTENTS_CONSISTENT, 0600, nullptr))
    return {};
  return path;
}

}  // namespace urnw::sidecar
