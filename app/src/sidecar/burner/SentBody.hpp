// A message as it was sent, drawn from the sdk's blocks (sidecar_mail_sent.go) with the app's
// own text styles. The app holds no HTML, and drawing a block loads nothing: a picture is
// asked for as its place comes near the part of the page that shows, one at a time.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <functional>
#include <map>
#include <memory>
#include <vector>

#include "sidecar/AfterPaint.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {

class SentPicture;

// A picture ready to draw, which any thread may let go; none where there is nothing to draw.
using Texture = std::shared_ptr<GdkTexture>;

// The sdk's own copy of a picture (SidecarMailPictureCopy::data). For any thread.
Texture TextureOf(const urnet::SidecarMailPictureCopy& copy);

class SentBody : public Gtk::Box {
 public:
  SentBody();
  ~SentBody() override;

  // `then` is told on the main loop: the picture, or that this device never shows it.
  using Answer = std::function<void(Texture picture, bool refused)>;
  std::function<void(int64_t number, Answer then)> onRead;
  std::function<void(const urnet::SidecarMailLink& link)> onLink;

  void Show(const std::vector<urnet::SidecarMailBlock>& blocks);
  // How often the person asked for the pictures that are on the web, 0 for not yet.
  void SetWebLoad(int64_t load);

 private:
  void AddText(Gtk::Box& into, const urnet::SidecarMailBlock& block);
  void Follow(const urnet::SidecarMailLink& link);
  void LookSoon();
  // Asks for the next picture that is near what shows.
  void Look();
  bool Near(const Gtk::Widget& widget) const;

  std::map<int64_t, urnet::SidecarMailLink> links_;  // by number
  std::vector<SentPicture*> pictures_;
  int64_t webLoad_ = 0;
  // the picture on its way; an answer to an earlier question is another's
  SentPicture* reading_ = nullptr;
  int64_t question_ = 0;
  GtkWidget* scroller_ = nullptr;  // while it is on the screen
  std::vector<sigc::connection> scrolled_;
  AfterPaint looking_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace urnw::sidecar::burner
