// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/files/DocumentView.hpp"

#include <gio/gio.h>

#include <algorithm>
#include <utility>

#include "DisplayText.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/files/FileCard.hpp"
#include "sidecar/bot/files/GridPart.hpp"
#include "sidecar/bot/files/PagePart.hpp"
#include "sidecar/bot/files/PdfPart.hpp"
#include "sidecar/bot/files/PicturePart.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr unsigned kRefusedSeconds = 6;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

// Opens the copy with the person's app for it. The launcher starts that app: what GTK or GLib
// starts is born in this app's scope, outside the tunnel. A sandbox sees no app of the
// system's, so there the portal looks for one. false: there is none, or none can be started.
bool OpenElsewhere(const std::string& path) {
  if (!g_file_test("/.flatpak-info", G_FILE_TEST_EXISTS)) {
    GFile* const file = g_file_new_for_path(path.c_str());
    GAppInfo* const app = g_file_query_default_handler(file, nullptr, nullptr);
    g_object_unref(file);
    if (!app) return false;
    g_object_unref(app);
  }
  gchar* const uri = g_filename_to_uri(path.c_str(), nullptr, nullptr);
  // without systemd-run a file's address opens nothing, and the portal takes the file itself
  const bool opened = uri && (ext_launch::OpenUri(uri) || ext_launch::OpenFile(path));
  g_free(uri);
  return opened;
}

}  // namespace

std::string ElsewhereFolder() {
  const std::string folder = std::string(g_get_user_cache_dir()) + "/urnetwork/elsewhere";
  return g_mkdir_with_parents(folder.c_str(), 0700) == 0 ? folder : std::string();
}

DocumentView::DocumentView(DocumentDoor door)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), door_(std::move(door)) {
  EnsureDocumentCss();
  readOnly_ = MakeWords({}, "ur-sc-detail");
  append(*readOnly_);
  append(elsewhere_);
  noApp_ = MakeWords(T_("file_doc_elsewhere_none",
                        "No app on this device opens this file."), "ur-sc-detail");
  noApp_->set_visible(false);
  append(*noApp_);
  refused_ = MakeWords({});
  refused_->add_css_class("danger");
  refused_->set_visible(false);
  append(*refused_);
  body_.set_vexpand(true);
  body_.set_hhomogeneous(false);
  body_.set_vhomogeneous(false);
  auto* facts = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  facts->append(facts_);
  body_.add(*facts, urnet::FileDocumentShowsFacts);
  append(body_);
  kept_ = MakeWords({}, "ur-sc-detail");
  append(*kept_);
  // back from the other app: what it saved comes in
  signal_map().connect([this] {
    if (front_.connected()) return;
    auto* window = dynamic_cast<Gtk::Window*>(get_root());
    if (!window) return;
    front_ = window->property_is_active().signal_changed().connect([this, window] {
      if (window->property_is_active() && !handed_.empty())
        door_.act([](const DocumentDoor::Controller& c) { c.bringBack(); });
    });
  });
  signal_unmap().connect([this] { front_.disconnect(); });
}

DocumentView::~DocumentView() {
  refusing_.disconnect();
  front_.disconnect();
}

bool DocumentView::Draws(const urnet::FileEditorView& view) {
  return view.document && view.document->shows_id != urnet::FileDocumentShowsText;
}

Gtk::Widget* DocumentView::tools() {
  if (shows_ == urnet::FileDocumentShowsPage) return page_ ? &page_->tools() : nullptr;
  if (shows_ == urnet::FileDocumentShowsPicture) return picture_ ? &picture_->tools() : nullptr;
  if (shows_ == urnet::FileDocumentShowsPdf) return pdf_ ? &pdf_->tools() : nullptr;
  return nullptr;
}

void DocumentView::Show(const urnet::FileEditorView& view, const std::string& name) {
  if (!view.document || !view.file) return;
  const auto& document = *view.document;
  if (path_ != view.file->path) {
    path_ = view.file->path;
    handed_.clear();
    noApp_->set_visible(false);
    refusedAt_ = -1;
    if (page_) page_->Clear();
    if (grid_) grid_->Clear();
    if (picture_) picture_->Clear();
    if (pdf_) pdf_->Clear();
  }
  shows_ = document.shows_id;
  const auto part = [&](auto*& made, const char* id) {
    using Part = std::remove_pointer_t<std::remove_reference_t<decltype(made)>>;
    if (shows_ != id) return;
    if (!made) {
      made = Gtk::make_managed<Part>(door_);
      body_.add(*made, id);
    }
    made->Show(view);
  };
  part(page_, urnet::FileDocumentShowsPage);
  part(grid_, urnet::FileDocumentShowsGrid);
  part(picture_, urnet::FileDocumentShowsPicture);
  part(pdf_, urnet::FileDocumentShowsPdf);
  if (pdf_ && shows_ == urnet::FileDocumentShowsPdf) pdf_->SetName(name);
  if (body_.get_child_by_name(shows_)) body_.set_visible_child(shows_);
  body_.set_visible(shows_ != urnet::FileDocumentShowsText);
  if (shows_ == urnet::FileDocumentShowsFacts) DrawFacts(view, name);
  DrawLines(view);
  Refuse(document);
  if (!document.elsewhere_path.empty() && document.elsewhere_path != handed_)
    HandOver(document.elsewhere_path);
}

void DocumentView::DrawLines(const urnet::FileEditorView& view) {
  const auto& document = *view.document;
  const std::string only = FileReadOnlyWords(document.read_only_id);
  SetWords(*readOnly_, only);
  readOnly_->set_visible(!only.empty());
  const std::string kept =
      ValuesOf(document.kept_ids).empty() ? std::string() : FileKeptLine(ValuesOf(document.kept_ids));
  SetWords(*kept_, kept);
  kept_->set_visible(!kept.empty());
  const bool out = document.elsewhere_id == urnet::FileElsewhereOut;
  elsewhere_.Show(document.elsewhere_id.empty() ? std::vector<std::string>{}
                                                : std::vector<std::string>{document.elsewhere_id},
                  [&](Row& row, size_t) {
                    row.ShowWhole();
                    row.SetTitle(out ? T_("file_doc_elsewhere_out",
                                          "Open in another app. What you save there comes back "
                                          "here.") : T_("file_doc_elsewhere_back",
                                                        "Changed in another app. Save to keep "
                                                        "it."));
                    if (out)
                      row.SetAction({T_("file_doc_bring_back", "Bring back"), [this] {
                                       door_.act([](const DocumentDoor::Controller& c) {
                                         c.bringBack();
                                       });
                                     }});
                  });
}

void DocumentView::DrawFacts(const urnet::FileEditorView& view, const std::string& name) {
  const auto& document = *view.document;
  std::vector<std::string> keys{"file"};
  if (document.can_open_elsewhere) keys.push_back("elsewhere");
  facts_.Show(keys, [&](Row& row, size_t at) {
    row.ShowWhole();
    row.SetNoteLines(-1);
    if (at == 0) {
      row.SetTitle(name);
      row.SetNote(JoinFacts({Shown(document.media_type), StoredSize(document.byte_count),
                             FileChangedWords(*view.file)}));
      return;
    }
    row.SetTitle(T_("file_doc_elsewhere", "Open in another app"));
    row.SetGo();
    row.OnPress([this] {
      door_.act([](const DocumentDoor::Controller& c) { c.openElsewhere(); });
    });
  });
}

// Read out, and away again after a moment. Each act that is refused says it anew.
void DocumentView::Refuse(const urnet::FileDocument& document) {
  const int64_t acts = door_.acts();
  if (document.refused_id.empty()) {
    refusedId_.clear();
    refused_->set_visible(false);
    return;
  }
  if (document.refused_id == refusedId_ && acts == refusedAt_) return;
  refusedId_ = document.refused_id;
  refusedAt_ = acts;
  const std::string words = FileRefusedWords(refusedId_);
  SetWords(*refused_, words);
  refused_->set_visible(true);
  Announce(*refused_, words);
  refusing_.disconnect();
  refusing_ = Glib::signal_timeout().connect_seconds(
      [this] {
        refused_->set_visible(false);
        return false;
      },
      kRefusedSeconds);
}

// Each copy once, and never by GTK's own launcher, whose program would run in this app's
// scope and so outside the tunnel (ExternalLaunch.hpp).
void DocumentView::HandOver(const std::string& path) {
  handed_ = path;
  noApp_->set_visible(false);
  // not for a page that stands in no window
  if (!get_root() || OpenElsewhere(path)) return;
  noApp_->set_visible(true);
  Announce(*noApp_, noApp_->get_text());
}

void DocumentView::Flush() {
  if (grid_ && shows_ == urnet::FileDocumentShowsGrid) grid_->Flush();
}

bool DocumentView::StepBack() {
  if (shows_ == urnet::FileDocumentShowsPage) return page_ && page_->StepBack();
  if (shows_ == urnet::FileDocumentShowsGrid) return grid_ && grid_->StepBack();
  if (shows_ == urnet::FileDocumentShowsPicture) return picture_ && picture_->StepBack();
  if (shows_ == urnet::FileDocumentShowsPdf) return pdf_ && pdf_->StepBack();
  return false;
}

}  // namespace urnw::sidecar::bot
