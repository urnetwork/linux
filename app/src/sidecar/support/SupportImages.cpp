// SPDX-License-Identifier: MPL-2.0
#include "sidecar/support/SupportImages.hpp"

#include <algorithm>
#include <filesystem>

#include <glib.h>
#include <glib/gstdio.h>

namespace urnw::sidecar::support {

std::pair<int, int> ScaledTo(int width, int height, int maxEdge) {
  const int edge = std::max(width, height);
  if (edge <= maxEdge || edge <= 0) return {width, height};
  const auto scaled = [&](int side) {
    return std::max(1, static_cast<int>(static_cast<int64_t>(side) * maxEdge / edge));
  };
  return {scaled(width), scaled(height)};
}

std::string SupportImagesDirectory() {
  return std::string(g_get_user_state_dir()) + "/urnetwork/support-files";
}

std::optional<PickedImage> SupportImages::Copy(const std::string& path) {
  gchar* bytes = nullptr;
  gsize size = 0;
  std::string extension = "png";
  try {
    auto image = Gdk::Pixbuf::create_from_file(path);
    // turned as the file says it stands
    if (auto turned = image->apply_embedded_orientation()) image = turned;
    const auto [width, height] =
        ScaledTo(image->get_width(), image->get_height(), settings_.maxEdgePixelCount);
    if (width != image->get_width() || height != image->get_height()) {
      image = image->scale_simple(width, height, Gdk::InterpType::BILINEAR);
    }
    image->save_to_buffer(bytes, size, "png");
    for (const int quality : settings_.jpegQualities) {
      if (size <= settings_.maxByteCount) break;
      g_free(std::exchange(bytes, nullptr));
      extension = "jpg";
      image->save_to_buffer(bytes, size, "jpeg", {"quality"}, {std::to_string(quality)});
    }
  } catch (const Glib::Error&) {
    // no picture this machine can read
    g_free(bytes);
    return std::nullopt;
  }
  const std::unique_ptr<gchar, decltype(&g_free)> held(bytes, g_free);
  if (size == 0 || size > settings_.maxByteCount) return std::nullopt;
  if (g_mkdir_with_parents(directory_.c_str(), 0700) != 0) return std::nullopt;
  g_autofree gchar* id = g_uuid_string_random();
  PickedImage picked;
  picked.name = "screenshot-" + std::string(id, 8) + "." + extension;
  picked.path = directory_ + "/" + picked.name;
  {
    std::scoped_lock lock(lock_);
    copied_.insert(picked.path);
  }
  if (!g_file_set_contents_full(picked.path.c_str(), bytes, static_cast<gssize>(size),
                                G_FILE_SET_CONTENTS_CONSISTENT, 0600, nullptr)) {
    return std::nullopt;
  }
  return picked;
}

void SupportImages::Sweep(const std::set<std::string>& named) {
  std::error_code error;
  for (const auto& file : std::filesystem::directory_iterator(directory_, error)) {
    const std::string path = file.path().string();
    {
      std::scoped_lock lock(lock_);
      if (named.count(path) || copied_.count(path)) continue;
    }
    std::error_code gone;
    std::filesystem::remove(file.path(), gone);
  }
  std::scoped_lock lock(lock_);
  for (const std::string& path : named) copied_.erase(path);
}

}  // namespace urnw::sidecar::support
