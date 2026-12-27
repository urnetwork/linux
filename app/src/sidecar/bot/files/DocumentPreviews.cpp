// Documents on the file screen, for a developer's look at them.
// SPDX-License-Identifier: MPL-2.0
#ifdef UR_DEVELOPER_SHELL

#include <gdkmm.h>

#include "sidecar/Areas.hpp"
#include "sidecar/bot/files/FileArea.hpp"
#include "sidecar/bot/files/FileScreen.hpp"

namespace urnw::sidecar::bot {
namespace {

struct Sample {
  FileShown shown;
  urnet::FilePageRowList rows;
  urnet::FileGridRowList cells;
  FileBytes file;
};

Sample OpenOf(const std::string& path, const char* kind, const char* shows) {
  Sample sample;
  sample.shown.version = 1;
  auto& view = sample.shown.view;
  view.version = 1;
  view.path = path;
  auto& file = view.file.emplace();
  file.path = path;
  file.state = "opened";
  file.writer = "build-helper";
  file.changed_at_millis = 1'766'780'000'000;
  view.editable = view.can_save = view.can_undo = view.can_export = view.dirty = true;
  auto& document = view.document.emplace();
  document.kind_id = kind;
  document.shows_id = shows;
  document.revision = 1;
  document.byte_count = 48'120;
  document.can_open_elsewhere = true;
  return sample;
}

urnet::FilePageRow RowOf(int64_t id, const char* kind, const std::string& text) {
  urnet::FilePageRow row;
  row.id = id;
  row.revision = 1;
  row.kind_id = kind;
  row.text = text;
  row.can_edit = true;
  return row;
}

Sample PageOf() {
  auto sample = OpenOf("docs/release/RELEASE-NOTES.md", urnet::FileDocumentMarkdown,
                       urnet::FileDocumentShowsPage);
  auto& rows = sample.rows;
  rows.push_back(RowOf(1, urnet::FileRowHeading, "Release notes"));
  rows.back().level = 1;
  rows.push_back(RowOf(2, urnet::FileRowText,
                       "Uploads that were cut go on where they stopped. See the upload guide for "
                       "the new key."));
  rows.back().marks = urnet::FileMarkList{{urnet::FileMarkBold, 0, 7, ""},
                                          {urnet::FileMarkLink, 56, 72, "https://example.com/upload"}};
  rows.push_back(RowOf(3, urnet::FileRowHeading, "To do"));
  rows.back().level = 2;
  rows.push_back(RowOf(4, urnet::FileRowCheck, "Raise the timeout to 120 seconds"));
  rows.back().is_checked = true;
  rows.push_back(RowOf(5, urnet::FileRowCheck, "Tell the people who run their own server"));
  rows.push_back(RowOf(6, urnet::FileRowCode, "[upload]\nresume = true\ntimeout = \"120s\""));
  rows.back().language = "toml";
  rows.push_back(RowOf(7, urnet::FileRowText, "A cut upload is the most common complaint."));
  rows.back().quote = 1;
  rows.push_back(RowOf(8, urnet::FileRowTable, ""));
  rows.back().row_count = rows.back().column_count = 2;
  auto& cells = rows.back().cells.emplace();
  int64_t at = 0;
  for (const char* text : {"Version", "Date", "3.4.1", "27 December"}) {
    urnet::FilePageCell cell;
    cell.row = at / 2;
    cell.column = at % 2;
    cell.column_count = 1;
    cell.text = text;
    cell.can_edit = true;
    cells.push_back(cell);
    ++at;
  }
  rows.push_back(RowOf(9, urnet::FileRowLine, ""));
  rows.push_back(RowOf(10, urnet::FileRowPicture, ""));
  rows.back().target = "https://example.com/chart.png";
  rows.back().words = "Uploads by day";
  auto& document = *sample.shown.view.document;
  document.can_show_source = true;
  auto& page = document.page.emplace();
  page.row_count = static_cast<int64_t>(rows.size());
  page.selected_row_id = 2;
  page.selected_row = 1;
  page.selected_kind_id = urnet::FileRowText;
  page.style_ids = urnet::StringList{urnet::FileMarkBold};
  return sample;
}

Sample GridOf() {
  auto sample =
      OpenOf("budget/2027.xlsx", urnet::FileDocumentWorkbook, urnet::FileDocumentShowsGrid);
  auto& document = *sample.shown.view.document;
  document.kept_ids = urnet::StringList{"charts", "comments"};
  auto& grid = document.grid.emplace();
  grid.sheets = urnet::FileSheetList{{1, "Plan"}, {2, "Costs"}};
  grid.sheet_id = 1;
  grid.row_count = 60;
  grid.column_count = 8;
  grid.frozen_row_count = 1;
  grid.columns.emplace();
  for (int64_t at = 0; at < grid.column_count; ++at)
    grid.columns->push_back({std::string(1, static_cast<char>('A' + at)), at == 0 ? 22.0 : 11.0,
                             false});
  grid.row = 4;
  grid.column = 1;
  grid.cell = "B5";
  grid.input = "=SUM(B2:B4)";
  grid.result = "1,240";
  grid.old_count = 1;
  grid.can_change_rows = grid.can_change_columns = grid.can_change_sheets = true;
  const auto row = [&](int64_t at, std::vector<std::string> texts, bool bold = false) {
    urnet::FileGridRow made;
    made.row = at;
    auto& cells = made.cells.emplace();
    for (size_t column = 0; column < texts.size(); ++column) {
      urnet::FileGridCell cell;
      cell.column = static_cast<int64_t>(column);
      cell.text = texts[column];
      cell.is_bold = bold;
      cell.align_id = column == 0 ? "" : "right";
      cell.row_count = cell.column_count = 1;
      cells.push_back(cell);
    }
    sample.cells.push_back(made);
  };
  row(0, {"", "January", "February", "March"}, true);
  row(1, {"Servers", "800", "820", "840"});
  row(2, {"Domains", "40", "0", "0"});
  row(3, {"Support", "400", "400", "#DIV/0!"});
  sample.cells.back().cells->back().is_error = true;
  row(4, {"All", "1,240", "1,220", "840"}, true);
  sample.cells.back().cells->back().is_old = true;
  return sample;
}

Sample PictureOf() {
  auto sample =
      OpenOf("pictures/desk.webp", urnet::FileDocumentPicture, urnet::FileDocumentShowsPicture);
  auto& picture = sample.shown.view.document->picture.emplace();
  picture.format_id = "webp";
  picture.width = picture.full_width = 640;
  picture.height = picture.full_height = 400;
  picture.has_location = true;
  picture.saves_as = "desk.png";
  picture.file_revision = 1;
  picture.colors = urnet::StringList{"#D92D20", "#FFD60A", "#12B76A", "#2A60FF", "#000000", "#FFFFFF"};
  picture.widths = urnet::IntList{3, 6, 12};
  auto& marks = picture.marks.emplace();
  marks.push_back({urnet::FilePictureArrow, "#D92D20", 6, urnet::IntList{80, 320, 260, 180}});
  marks.push_back({urnet::FilePictureBlur, "", 0, urnet::IntList{400, 80, 600, 160}});
  auto pixels = Gdk::Pixbuf::create(Gdk::Colorspace::RGB, false, 8, 640, 400);
  pixels->fill(0x7A9CC6FF);
  gchar* made = nullptr;
  gsize size = 0;
  pixels->save_to_buffer(made, size, "png");
  sample.file.assign(reinterpret_cast<const uint8_t*>(made),
                     reinterpret_cast<const uint8_t*>(made) + size);
  g_free(made);
  return sample;
}

Sample PdfOf() {
  auto sample = OpenOf("forms/rent.pdf", urnet::FileDocumentPdf, urnet::FileDocumentShowsPdf);
  auto& pdf = sample.shown.view.document->pdf.emplace();
  pdf.pages = urnet::FilePdfPageList{{595, 842}, {595, 842}};
  pdf.colors = urnet::StringList{"#D92D20", "#FFD60A", "#12B76A", "#2A60FF", "#000000", "#FFFFFF"};
  pdf.widths = urnet::IntList{1, 2, 4};
  auto& fields = pdf.fields.emplace();
  const auto field = [&](const char* name, const char* label, const char* kind, const char* value) {
    urnet::FilePdfField made;
    made.name = name;
    made.label = label;
    made.kind_id = kind;
    made.value = value;
    made.can_edit = true;
    made.left = 60;
    made.top = 100 + 40 * static_cast<double>(fields.size());
    made.right = 320;
    made.bottom = made.top + 22;
    fields.push_back(made);
  };
  field("tenant", "Tenant", urnet::FilePdfFieldText, "Robin Vale");
  field("notes", "Notes", urnet::FilePdfFieldText, "");
  fields.back().is_long = true;
  field("pets", "Pets are allowed", urnet::FilePdfFieldCheck, "Yes");
  fields.back().on_value = "Yes";
  field("term", "Term", urnet::FilePdfFieldChoice, "1 year");
  fields.back().options = urnet::StringList{"6 months", "1 year", "2 years"};
  auto& added = pdf.added.emplace();
  added.push_back({1, true, "Ask about the deposit", 0, 340, 100, 360, 120});
  return sample;
}

Sample FactsOf() {
  auto sample =
      OpenOf("models/case.step", urnet::FileDocumentOther, urnet::FileDocumentShowsFacts);
  sample.shown.view.document->media_type = "model/step";
  sample.shown.view.editable = false;
  return sample;
}

Sample SignedOf() {
  auto sample = PdfOf();
  sample.shown.view.document->read_only_id = "signed";
  sample.shown.view.editable = false;
  return sample;
}

Sample ElsewhereOf() {
  auto sample = GridOf();
  sample.shown.view.document->elsewhere_id = urnet::FileElsewhereOut;
  sample.shown.view.document->refused_id = "shape";
  return sample;
}

}  // namespace

void AddDocumentPreviews(Areas& areas) {
  const auto add = [&areas](const char* name, Sample (*sample)()) {
    areas.AddPreview(name, {Section::Bot, {}, [sample](const ScreenContext& context) -> Screen* {
                              auto* screen = Gtk::make_managed<FileScreen>(context);
                              const Sample shown = sample();
                              screen->ShowDocument(shown.shown, shown.rows, shown.cells, shown.file);
                              return screen;
                            }});
  };
  add("file-page", PageOf);
  add("file-grid", GridOf);
  add("file-picture", PictureOf);
  add("file-pdf", PdfOf);
  add("file-facts", FactsOf);
  add("file-signed", SignedOf);
  add("file-elsewhere", ElsewhereOf);
}

}  // namespace urnw::sidecar::bot

#endif
