// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ProgramFile.hpp"

#include <utility>

#include <glib/gstdio.h>

#include "I18n.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr const char* kName = "program.agentx";

}  // namespace

std::unique_ptr<StagedFile> StagedFile::Make() {
  const std::string root = std::string(g_get_user_cache_dir()) + "/urnetwork";
  if (g_mkdir_with_parents(root.c_str(), 0700) != 0) return nullptr;
  // the last part is filled in, and nobody else can read the folder
  std::string folder = root + "/program-XXXXXX";
  if (!g_mkdtemp_full(folder.data(), 0700)) return nullptr;
  const std::string path = folder + "/" + kName;
  return std::unique_ptr<StagedFile>(new StagedFile(folder, path));
}

StagedFile::StagedFile(std::string folder, std::string path)
    : folder_(std::move(folder)), path_(std::move(path)) {}

StagedFile::~StagedFile() {
  leaving_->cancel();
  g_unlink(path_.c_str());
  g_rmdir(folder_.c_str());
}

void StagedFile::Place(const Glib::RefPtr<Gio::File>& place, std::function<void(bool)> done) {
  const auto written = Gio::File::create_for_path(path_);
  written->copy_async(
      place,
      [written, done = std::move(done), leaving = leaving_](Glib::RefPtr<Gio::AsyncResult>& result) {
        bool arrived = false;
        try {
          arrived = written->copy_finish(result);
        } catch (const Glib::Error&) {
          // no room there, or nothing may be written: said on the page
        }
        if (!leaving->is_cancelled()) done(arrived);
      },
      leaving_, Gio::File::CopyFlags::OVERWRITE);
}

void PickProgramPlace(Gtk::Widget& over, std::function<void(Glib::RefPtr<Gio::File>)> picked) {
  auto* window = dynamic_cast<Gtk::Window*>(over.get_root());
  if (!window) return;
  const auto dialog = Gtk::FileDialog::create();
  dialog->set_title(T_("programs_export", "Export"));
  dialog->set_initial_name(kName);
  dialog->save(*window, [dialog, picked = std::move(picked)](
                            const Glib::RefPtr<Gio::AsyncResult>& result) {
    Glib::RefPtr<Gio::File> place;
    try {
      place = dialog->save_finish(result);
    } catch (const Glib::Error&) {
      return;  // closed without a choice
    }
    if (place) picked(place);
  });
}

void PickProgramFile(Gtk::Widget& over, std::function<void(Glib::RefPtr<Gio::File>)> picked,
                     std::function<void()> closed) {
  auto* window = dynamic_cast<Gtk::Window*>(over.get_root());
  if (!window) return;
  const auto dialog = Gtk::FileDialog::create();
  dialog->set_title(T_("programs_import_file", "Import from a file"));
  dialog->open(*window, [dialog, picked = std::move(picked), closed = std::move(closed)](
                            const Glib::RefPtr<Gio::AsyncResult>& result) {
    Glib::RefPtr<Gio::File> file;
    try {
      file = dialog->open_finish(result);
    } catch (const Glib::Error&) {
      // closed without a choice
    }
    if (file) {
      picked(file);
    } else {
      closed();
    }
  });
}

}  // namespace urnw::sidecar::bot
