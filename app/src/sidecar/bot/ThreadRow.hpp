// One row of a run's transcript (T1), and of a session joined from another device
// (T9): the prompt, the answer, a tool's call, and what the run says of itself. All
// of it is someone else's words, so none of it is markup; what the app says is from
// the row's kind and states.
//
// A list draws one widget for many rows: Show sets all of it, and Grow takes the next
// piece of a text that is still being written, which lays out the end of that text
// and nothing else. Whether a row is unfolded is kept by its key, so it stays as it
// was while the row is out of sight.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <gtkmm.h>

namespace urnet {
struct FileEditorNamed;
struct SidecarThreadRow;
}

namespace urnw::sidecar::bot {

// What a row leads to, and what it needs to know. One without a way there leaves it
// empty, and the row shows none.
struct ThreadLinks : std::enable_shared_from_this<ThreadLinks> {
  std::string device;  // whose session it is, "" for this device's own
  std::function<void(const std::string& url)> link;          // a search result's page
  std::function<void(const std::string& rowKey)> output;     // the whole output of a tool
  std::function<void(const std::string& itemKey)> leftOpen;  // T35
  std::function<void()> plan;                                // T25
  // Goes to the row of a call, false where it isn't there any more; null for a call that
  // has none.
  std::function<std::function<bool()>(const std::string& callId)> call;
  std::function<void()> model;                               // another try with a stronger one
  // The words of the disclosure a web search names, from the signed policy. None
  // where they aren't read, and then no result shows.
  std::function<std::optional<std::string>(const std::string& id)> disclosure;
  std::function<void(const std::string& id)> readDisclosure;  // a row shows that names it
  // Redacts what is selected in a text of the run (T39), while that can be done: null
  // then, and without this none of its texts offers it.
  std::function<std::function<void(const Glib::ustring& selected)>()> redact;
  // The files that a finished answer names (T43): null until they are read, which `came`
  // tells. Without this it shows none.
  using Files = std::vector<urnet::FileEditorNamed>;
  std::function<const Files*(const std::string& text, std::function<void()> came)> files;
  std::function<void(const std::string& path)> openFile;
  // Opens the page that asks whether a message goes from the record: its run and the entries
  // that hold it. Nothing is erased by this.
  std::function<void(const std::string& run, const std::string& entries)> erase;
  // Opens the sheet of a message that a removed device erased, by the entries that hold it.
  std::function<void(const std::string& entries)> review;
  std::function<void()> calendars;  // the person's linked calendars
  // The cards of the events that a step proposed (CalendarOffers), managed. Without this the
  // step names them.
  std::function<Gtk::Widget*(const std::string& offer)> offers;
  // A job that can be stopped: null for one that can't be. `stopping`: it was asked to.
  struct Job {
    bool stopping = false;
    std::function<void()> stop;
  };
  std::function<Job(const std::string& jobId)> job;
  std::set<std::string> unfolded;  // the rows shown whole, by key
};

class RowPart;

class ThreadRow : public Gtk::Grid {
 public:
  explicit ThreadRow(std::shared_ptr<ThreadLinks> links);
  ~ThreadRow() override;

  void Show(const urnet::SidecarThreadRow& row, const std::string& text);
  void Grow(const std::string& piece);

 private:
  void ShowMore(const urnet::SidecarThreadRow& row);

  const std::shared_ptr<ThreadLinks> links_;
  RowPart* part_ = nullptr;
  Gtk::MenuButton* more_ = nullptr;
  std::string moreOf_;  // the run and the entries that its menu is of
  std::string kind_;  // of the part
  std::string text_;
};

}  // namespace urnw::sidecar::bot
