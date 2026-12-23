// The pictures the person adds to a message to support: each decoded and encoded
// again into a directory of the app's own, so what goes is the picture they see and
// nothing else of the file, neither its name nor where it was taken. A PNG, which
// keeps a screen's text sharp, or a JPEG where the PNG is past the bound.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <gtkmm.h>

namespace urnw::sidecar::support {

// The sdk checks every file against its own bounds (DESIGN-COMPUTE.md 28.7, 28.14);
// these keep it small. As Android's SupportImageSettings.
struct ImageSettings {
  size_t maxByteCount = 2 * 1024 * 1024;       // one picture as sent; the sdk takes 10 MiB
  int maxEdgePixelCount = 3200;                // its longest side, so a screen stays readable
  std::vector<int> jpegQualities{92, 80, 65};  // tried in order where the PNG is too large
};

struct PickedImage {
  std::string name;
  std::string path;
};

// `copy` and `Sweep` run off the main loop. A copy that no message has named yet is
// kept from the sweep, so the two may overlap.
class SupportImages {
 public:
  explicit SupportImages(std::string directory, ImageSettings settings = {})
      : directory_(std::move(directory)), settings_(std::move(settings)) {}

  const std::string& directory() const { return directory_; }
  // Nothing for a file that is no picture, or can't be made small enough.
  std::optional<PickedImage> Copy(const std::string& path);
  // Deletes the copies but `named`, and those just made.
  void Sweep(const std::set<std::string>& named);

 private:
  const std::string directory_;
  const ImageSettings settings_;
  std::mutex lock_;
  std::set<std::string> copied_;  // since the start, which a message may name a moment later
};

// The size of a `width` by `height` picture whose longest side is `maxEdge` at most;
// never larger than it is.
std::pair<int, int> ScaledTo(int width, int height, int maxEdge);

// Where the copies are: the app's own state directory, for this user alone.
std::string SupportImagesDirectory();

}  // namespace urnw::sidecar::support
