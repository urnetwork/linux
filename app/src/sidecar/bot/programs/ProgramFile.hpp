// A program's file on its way to where the person keeps it. The sdk writes only where no
// file stands, and links it into its place, which not every disk can: so it writes into a
// folder of the app's own, and the file goes from there to the place that was picked,
// over a file the person said may be replaced. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>

#include <gtkmm.h>

namespace urnw::sidecar::bot {

class StagedFile {
 public:
  // Null where the folder can't be made.
  static std::unique_ptr<StagedFile> Make();
  // The folder goes, and the file with it if it is still there.
  ~StagedFile();
  StagedFile(const StagedFile&) = delete;
  StagedFile& operator=(const StagedFile&) = delete;

  // Nothing stands there yet.
  const std::string& path() const { return path_; }
  // Copies what was written to `place`. `done` hears on the main loop whether all of it
  // arrived; not at all once this is gone.
  void Place(const Glib::RefPtr<Gio::File>& place, std::function<void(bool arrived)> done);

 private:
  StagedFile(std::string folder, std::string path);

  const std::string folder_;
  const std::string path_;
  const Glib::RefPtr<Gio::Cancellable> leaving_ = Gio::Cancellable::create();
};

// The system's own dialogs. `picked` hears nothing where the person closed one, and
// `closed` then does.
void PickProgramPlace(Gtk::Widget& over, std::function<void(Glib::RefPtr<Gio::File>)> picked);
void PickProgramFile(Gtk::Widget& over, std::function<void(Glib::RefPtr<Gio::File>)> picked,
                     std::function<void()> closed);

}  // namespace urnw::sidecar::bot
