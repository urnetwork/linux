// Where the person writes to support (S1): support's notice above it, whole and
// always, then what goes with the message, and the field. Until the notice is
// acknowledged a press on the field opens it (S3); without it there is no field,
// only why.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <set>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::support {

class SupportComposer : public Gtk::Box {
 public:
  // Without `attaches` it takes words alone.
  explicit SupportComposer(bool attaches = true);

  void Show(const urnet::SidecarSupportSnapshot& snapshot);
  // The draft in the field is the sdk's again: of another controller, or sent.
  void SetDraft(const std::string& draft);
  std::string Draft() const;
  void Focus();

  std::function<void(const std::string& draft)> onDraft;
  std::function<void()> onSend;
  std::function<void()> onNotice;
  std::function<void()> onAttach;
  std::function<void()> onUnread;
  std::function<void()> onRefresh;
  std::function<void()> onClearReply;
  std::function<void(const std::string& key)> onRemoveFile;
  std::function<void()> onRemoveBundle;

 private:
  // A line with what may be done about it.
  struct Line {
    Gtk::Box box{Gtk::Orientation::HORIZONTAL, 8};
    Gtk::Label text;
    Gtk::Button* act = nullptr;
  };
  void MakeLine(Line& line, const char* cssClass, const Action& action);
  void ShowFailure(const urnet::SidecarSupportSnapshot& snapshot);
  void ShowTags(const urnet::SidecarSupportSnapshot& snapshot);
  void ShowUnread(const urnet::SidecarSupportSnapshot& snapshot);
  bool Pressed(guint key, Gdk::ModifierType state);
  void Changed();

  const bool attaches_;
  bool setting_ = false;
  std::string replyTo_;
  std::string tagsShown_;

  // to the oldest reply that nobody has read, with the way there
  Gtk::Button* unread_ = nullptr;
  Gtk::Label unreadWords_;
  Gtk::Image unreadWay_;
  Line banner_;
  Gtk::Label failure_;
  Gtk::Label failureMore_;
  Line noNotice_;
  Gtk::Label closed_;
  Gtk::Label noticeChanged_;
  Line notice_;
  WrapBox tags_;
  Gtk::Box line_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* attach_ = nullptr;
  Gtk::Stack stack_;
  Gtk::Overlay field_;
  GrowingField scroller_;
  Gtk::TextView text_;
  Glib::RefPtr<Gtk::EventControllerKey> keys_;
  Gtk::Label hint_;
  Gtk::Button first_;
  Gtk::Label firstWords_;
  Gtk::Button* send_ = nullptr;
  Gtk::Spinner sending_;
};

}  // namespace urnw::sidecar::support
