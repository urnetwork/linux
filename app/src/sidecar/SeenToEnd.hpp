// Whether the end of what an agent asks for was on screen: Approve waits for it
// (CONSISTENCY.md, decision 1155), so that nothing is approved whose last lines, where a
// harmful part would stand, were never in sight. What fits is seen at once. For one
// request, and a changed one starts again. GTK-free: tests/SidecarSeenToEndTest.cpp.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <string>

namespace urnw::sidecar {

class SeenToEnd {
 public:
  // The request that shows now, by all that it says.
  void Show(const std::string& request) {
    if (request == request_) return;
    request_ = request;
    isLaidOut_ = isSeen_ = isMore_ = false;
  }
  // It was laid out: where the view of it ends, and how high it is.
  void LaidOut(double viewEnd, double height) { LaidOut(viewEnd, height, viewEnd + 1 >= height); }
  // `hasEnd`: whether the last of what is decided on is in view, where more follows it.
  void LaidOut(double viewEnd, double height, bool hasEnd) {
    isLaidOut_ = true;
    Scrolled(viewEnd, height, hasEnd);
  }
  // The view moved. What was measured of another request before says nothing of this one.
  void Scrolled(double viewEnd, double height) { Scrolled(viewEnd, height, viewEnd + 1 >= height); }
  void Scrolled(double viewEnd, double height, bool hasEnd) {
    if (!isLaidOut_) return;
    isMore_ = viewEnd + 1 < height;
    if (hasEnd) isSeen_ = true;
  }

  // Whether it may be approved: an Approve that is pressed asks this.
  bool isSeen() const { return isSeen_; }
  // Whether Approve is dimmed. Until the first layout nobody can tell, and one that
  // fits never flickers.
  bool isWaiting() const { return isLaidOut_ && !isSeen_; }
  // Whether something follows under what is in view.
  bool isMore() const { return isMore_; }

 private:
  std::string request_;
  bool isLaidOut_ = false;
  bool isSeen_ = false;
  bool isMore_ = false;
};

}  // namespace urnw::sidecar
