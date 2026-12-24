// The sheets of a run (T1): what compacting its context keeps (T11), what another
// model costs it, the whole of a notice it asks to be read (T22), a tool's whole
// output, another time for its deadline, its details (T33), and what the next session
// starts with. Its screen makes each where the controllers' snapshots ask for it and
// lets it go where they no longer do. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotParts.hpp"

namespace urnet {
struct SidecarBotRunCompact;
struct SidecarBotRunModelChange;
struct SidecarBotRunNext;
struct SidecarDisclosureText;
struct SidecarReadState;
struct SidecarRunRequest;
struct SidecarThreadOutput;
}  // namespace urnet

namespace urnw::sidecar::bot {

class CompactSheet : public LiveSheet {
 public:
  CompactSheet(Gtk::Widget& over, std::function<void(const std::string& focus)> compact,
               std::function<void()> left);
  void Show(const urnet::SidecarBotRunCompact& compact);

 private:
  Gtk::Label* context_ = nullptr;
  AnswerField* field_ = nullptr;
  std::string focus_;
  bool filled_ = false;
  Gtk::Label* offline_ = nullptr;
  FailedLine failed_;
  Gtk::Button* act_ = nullptr;
};

class ModelChangeSheet : public LiveSheet {
 public:
  ModelChangeSheet(Gtk::Widget& over, std::function<void(int64_t version)> confirm,
                   std::function<void()> left);
  void Show(const urnet::SidecarBotRunModelChange& change);

 private:
  Row* model_ = nullptr;
  Gtk::Widget* reading_ = nullptr;
  Gtk::Label* cost_ = nullptr;
  FailedLine failed_;
  Gtk::Button* act_ = nullptr;
  int64_t version_ = 0;
};

// A disclosure whole: its summary, what could be exposed, what is private, and what it
// asks. While it isn't there it says so, with Retry.
class NoticeText : public Gtk::Box {
 public:
  explicit NoticeText(std::function<void()> retry);
  // `heading` is what stands over it already, and `digest` all that it says.
  void Show(const std::optional<urnet::SidecarDisclosureText>& notice,
            const std::optional<urnet::SidecarReadState>& read, const Glib::ustring& heading);
  const std::string& digest() const { return digest_; }

 private:
  void AddLines(const Glib::ustring& title, const std::vector<std::string>& lines);

  const std::function<void()> retry_;
  std::string digest_ = "nothing yet";
};

// All of what the person accepts, at the version that the answer names. It can't be
// accepted before it is read.
class NoticeSheet : public LiveSheet {
 public:
  struct Actions {
    std::function<void(const urnet::SidecarRunRequest& request)> acknowledge;
    std::function<void(const std::string& key)> cancel;
    std::function<void()> retry;
  };
  NoticeSheet(Gtk::Widget& over, const Glib::ustring& title, Actions actions,
              std::function<void()> left);
  void Show(const urnet::SidecarRunRequest& request);

 private:
  const Actions actions_;
  NoticeText text_;
  FailedLine failed_;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* later_ = nullptr;
  Gtk::Button* accept_ = nullptr;
  std::function<void()> onLater_;
  std::function<void()> onAccept_;
};

// A tool's whole output, a part at a time.
class OutputSheet : public LiveSheet {
 public:
  OutputSheet(Gtk::Widget& over, std::function<void(int64_t offset)> read,
              std::function<void()> left);
  void Show(const urnet::SidecarThreadOutput& output);

 private:
  Gtk::Widget* loading_ = nullptr;
  Gtk::Label* text_ = nullptr;
  Gtk::Label* gone_ = nullptr;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* first_ = nullptr;
  Gtk::Button* next_ = nullptr;
  int64_t nextOffset_ = 0;
};

// A time of day, hours before minutes in every language.
class TimeOfDay : public Gtk::Box {
 public:
  explicit TimeOfDay(const Glib::ustring& name);
  void Set(int hour, int minute);
  int hour() const { return hour_.get_value_as_int(); }
  int minute() const { return minute_.get_value_as_int(); }

 private:
  Gtk::SpinButton hour_;
  Gtk::SpinButton minute_;
};

// Another time for the deadline: a day and a time of day, in this machine's zone. The
// controller refuses one that is past.
class DueSheet : public LiveSheet {
 public:
  DueSheet(Gtk::Widget& over, int64_t dueMillis, std::function<void(int64_t millis)> picked,
           std::function<void()> left);

 private:
  Gtk::Calendar calendar_;
  TimeOfDay time_;
};

// Whether the next session tries several ways at once, and the model that goes on
// where its own fails.
class NextSessionSheet : public LiveSheet {
 public:
  struct Actions {
    std::function<void(bool single)> setSingleAttempt;
    std::function<void()> chooseFallback;
    std::function<void()> dropFallback;
    std::function<void()> amplifiers;
  };
  NextSessionSheet(Gtk::Widget& over, Actions actions, std::function<void()> left);
  void Show(const urnet::SidecarBotRunNext* next);

 private:
  const Actions actions_;
  Row* ways_ = nullptr;
  Row* fallback_ = nullptr;
  std::string shown_ = "none yet";
};

}  // namespace urnw::sidecar::bot
