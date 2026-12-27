// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/ApprovalFiles.hpp"

#include <exception>
#include <string>
#include <utility>
#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/Host.hpp"

namespace urnw::sidecar::settings {
namespace {

constexpr int kPictureHeight = 480;

// The sdk escaped the text. It is shown as it is, and can be selected.
Gtk::Widget* DrawFile(const urnet::SidecarApprovalFile& file, const std::string& name) {
  if (file.image.value_or("").empty()) return MakeCode(file.text.value_or(""));
  try {
    const std::string image = Glib::Base64::decode(*file.image);
    auto* picture = Gtk::make_managed<Gtk::Picture>();
    picture->set_paintable(Gdk::Texture::create_from_bytes(
        Glib::Bytes::create(image.data(), image.size())));
    picture->set_content_fit(Gtk::ContentFit::SCALE_DOWN);
    picture->set_size_request(-1, kPictureHeight);
    kit::SetAccessibleLabel(*picture, name);
    return picture;
  } catch (const Glib::Error&) {
    return nullptr;
  }
}

}  // namespace

ApprovalFiles::ApprovalFiles(Gtk::Widget& over, Host& host)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), over_(over), host_(host) {
  append(*MakeSectionTitle(T_("approval_field_files", "Files")));
  withheld_ = MakeNote({});
  append(*withheld_);
  append(rows_);
  set_visible(false);
}

ApprovalFiles::~ApprovalFiles() = default;

void ApprovalFiles::Show(const std::string& approval,
                         const std::optional<urnet::SidecarApprovalFiles>& files) {
  if (approval != approval_) {
    approval_ = approval;
    opened_.clear();
    failed_.clear();
    reading_ = -1;
    if (sheet_) sheet_->Finish();
  }
  files_ = files.value_or(urnet::SidecarApprovalFiles());
  Draw();
}

void ApprovalFiles::Draw() {
  const auto& files = ValuesOf(files_.files);
  set_visible(!files.empty());
  // the core's own words for why this device takes no approval of them
  const std::string withheld = files_.withheld.value_or("");
  withheld_->set_text(SanitizeExternalDisplayText(withheld));
  withheld_->set_visible(!withheld.empty());
  std::vector<std::string> keys;
  for (const auto& file : files) keys.push_back(file.sha256 + "/" + std::to_string(file.index));
  rows_.Show(keys, [&](Row& row, size_t at) {
    const auto& file = files[at];
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetTitle(SanitizeExternalDisplayText(file.name));
    const std::string facts = JoinFacts({file.type, StoredSize(file.byte_count)});
    row.SetNote(failed_.count(file.index)
                    ? facts + "\n" +
                          std::string(T_("approval_file_failed",
                                         "This file can’t be shown, so you can’t approve the "
                                         "message here."))
                    : facts);
    // the text of the request holds it whole already
    if (file.in_text.value_or(false)) return;
    row.SetAction(Action{opened_.count(file.index) ? T_("approval_file_again", "Open again")
                                                   : T_("approval_file_open", "Open"),
                         [this, file] { Open(file); }, false, reading_ < 0});
    row.SetBusy(reading_ == file.index);
  });
}

void ApprovalFiles::Open(const urnet::SidecarApprovalFileCard& file) {
  const Attached attached = host_.attached();
  if (!attached.sidecar || reading_ >= 0) return;
  reading_ = file.index;
  Draw();
  host_.loops().worker([this, sidecar = attached.sidecar, approval = approval_,
                        index = file.index, main = host_.loops().main,
                        alive = std::weak_ptr<bool>(alive_)] {
    std::optional<urnet::SidecarApprovalFile> read;
    try {
      read = sidecar->getApprovals().readFile(approval, index);
    } catch (const std::exception&) {
      // said on its row
    }
    main([this, approval, index, read = std::move(read), alive] {
      if (!alive.expired() && approval == approval_) OpenRead(index, read);
    });
  });
}

void ApprovalFiles::OpenRead(int64_t index,
                             const std::optional<urnet::SidecarApprovalFile>& file) {
  reading_ = -1;
  const std::string name = file ? SanitizeExternalDisplayText(file->name) : std::string();
  Gtk::Widget* drawn = file ? DrawFile(*file, name) : nullptr;
  if (!drawn) {
    failed_.insert(index);
    Draw();
    return;
  }
  failed_.erase(index);
  opened_.insert(index);
  sheet_ = std::make_unique<LiveSheet>(over_, name, [this] {
    // a sheet can't let itself go
    Glib::signal_idle().connect_once([this, alive = std::weak_ptr<bool>(alive_)] {
      if (!alive.expired()) sheet_.reset();
    });
  });
  sheet_->column().append(*drawn);
  // the frame after it was laid out: only then has the person seen it
  drawn->add_tick_callback([this, drawn, approval = approval_, index, frames = 0](
                               const Glib::RefPtr<Gdk::FrameClock>&) mutable {
    if (!drawn->get_mapped() || drawn->get_height() <= 0 || ++frames < 2) return true;
    SayShown(approval, index);
    return false;
  });
  sheet_->present();
  Draw();
}

void ApprovalFiles::SayShown(const std::string& approval, int64_t index) {
  const Attached attached = host_.attached();
  if (!attached.sidecar) return;
  host_.loops().worker([sidecar = attached.sidecar, approval, index] {
    try {
      sidecar->getApprovals().sayFileShown(approval, index);
    } catch (const std::exception&) {
      // it stays unapproved, and the file can be opened again
    }
  });
}

}  // namespace urnw::sidecar::settings
