// The Bot's transcript on a real display: the rows that are made, the row that a piece
// of a streamed answer touches, and where the person's place is as rows arrive over
// and under it. With the app's own widgets, the sdk's own snapshots, and no sidecar.
// And that what a person decides by stands whole, in a narrow window with large text.
// Without a display it is skipped (exit 77).
// SPDX-License-Identifier: MPL-2.0
#include <adwaita.h>
#include <gtkmm.h>
#include <gtkmm/init.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "sidecar/CodeText.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/Screen.hpp"
#include "sidecar/bot/AttachedParts.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/DiffLines.hpp"
#include "sidecar/bot/EffectCard.hpp"
#include "sidecar/bot/GrowingText.hpp"
#include "sidecar/bot/RunCards.hpp"
#include "sidecar/bot/RunHead.hpp"
#include "sidecar/bot/RunSheets.hpp"
#include "sidecar/bot/ThreadRow.hpp"
#include "sidecar/bot/Transcript.hpp"
#include "sidecar/bot/compute/NoModel.hpp"
#include "sidecar/bot/files/FileCard.hpp"
#include "sidecar/bot/files/FileField.hpp"
#include "urnetwork_sdk.hpp"

namespace {

using namespace urnw::sidecar;
using bot::ThreadList;

int failures = 0;
void Expect(bool holds, const std::string& what) {
  std::printf("%s  %s\n", holds ? "ok  " : "FAIL", what.c_str());
  if (!holds) ++failures;
}

template <typename Widget>
void Find(Gtk::Widget& from, std::vector<Widget*>& found) {
  if (auto* is = dynamic_cast<Widget*>(&from)) found.push_back(is);
  for (auto* child = from.get_first_child(); child; child = child->get_next_sibling()) {
    Find(*child, found);
  }
}

// Where every list and page of the open windows stands, and how often a row was drawn.
int drawnEver = 0;
std::vector<double> Standing(const std::vector<Gtk::Window*>& windows) {
  std::vector<double> standing{static_cast<double>(drawnEver)};
  for (Gtk::Window* window : windows) {
    std::vector<Gtk::ScrolledWindow*> scrollers;
    Find(static_cast<Gtk::Widget&>(*window), scrollers);
    for (auto* scroller : scrollers) {
      const auto place = scroller->get_vadjustment();
      standing.insert(standing.end(),
                      {place->get_value(), place->get_upper(), place->get_page_size()});
    }
  }
  return standing;
}

std::vector<Gtk::Window*> OpenWindows() {
  std::vector<Gtk::Window*> open;
  for (Gtk::Window* window : Gtk::Window::list_toplevels()) {
    if (window->get_mapped()) open.push_back(window);
  }
  return open;
}

// Lets the app draw `frames` frames, however long one takes on a busy machine.
void Frames(int frames) {
  const auto context = Glib::MainContext::get_default();
  const auto open = OpenWindows();
  if (!open.empty()) {
    int drawn = 0;
    const guint ticks = open.front()->add_tick_callback(
        [&drawn](const Glib::RefPtr<Gdk::FrameClock>&) { return ++drawn > 0; });
    const gint64 end = g_get_monotonic_time() + 10 * G_USEC_PER_SEC;
    while (drawn < frames && g_get_monotonic_time() < end) {
      if (!context->iteration(false)) g_usleep(500);
    }
    open.front()->remove_tick_callback(ticks);
  }
  while (context->iteration(false)) {
  }
}

// Until everything stands still: nothing scrolled, measured or drawn for some frames.
// Counted in frames: a page of 5000 rows needs about seven, and a busy machine may take
// seconds for each.
void Settle() {
  constexpr int kMostFrames = 120;
  int still = 0;
  auto stood = Standing(OpenWindows());
  for (int frame = 0; frame < kMostFrames; ++frame) {
    Frames(1);
    auto stands = Standing(OpenWindows());
    still = stands == stood ? still + 1 : 0;
    stood = std::move(stands);
    if (still == 6) return;
  }
  Expect(false, "the page comes to rest");
}

// What the controller hands over: rows by the edits that bring them, texts beside them.
class Thread {
 public:
  explicit Thread(ThreadList& list) : list_(list) {}

  static urnet::SidecarThreadRow Row(int number) {
    urnet::SidecarThreadRow row;
    row.key = "row" + std::to_string(number);
    row.version = 1;
    row.kind = number % 4 == 0 ? urnet::SidecarThreadUser : urnet::SidecarThreadAnswer;
    row.person = number % 4 == 0;
    return row;
  }
  static std::string Text(int number) {
    std::string text = "Row " + std::to_string(number) + ".";
    // of different heights, as answers are
    for (int i = 0; i < (number * 7) % 5; ++i)
      text += "\nAnother line of what it says, long enough to be read.";
    return text;
  }

  void Reset(int first, int count) {
    urnet::SidecarThreadSnapshot snapshot = Next();
    snapshot.list->reset = true;
    Put(snapshot, 0, first, count);
    total_ = count;
    snapshot.list->count = snapshot.list->total_count = total_;
    list_.rows().Show(snapshot);
  }
  void Insert(int at, int first, int count) {
    urnet::SidecarThreadSnapshot snapshot = Next();
    Put(snapshot, at, first, count);
    total_ += count;
    snapshot.list->count = snapshot.list->total_count = total_;
    list_.rows().Show(snapshot);
  }
  void Grow(const std::string& key, const std::string& piece) {
    urnet::SidecarThreadSnapshot snapshot = Next();
    snapshot.list->count = snapshot.list->total_count = total_;
    snapshot.texts = urnet::SidecarTextEditList{{key, true, false, piece}};
    list_.rows().Show(snapshot);
  }
  int total() const { return total_; }

 private:
  urnet::SidecarThreadSnapshot Next() {
    urnet::SidecarThreadSnapshot snapshot;
    snapshot.version = ++version_;
    snapshot.list.emplace();
    return snapshot;
  }
  void Put(urnet::SidecarThreadSnapshot& snapshot, int at, int first, int count) {
    urnet::SidecarListEdit edit;
    edit.start = at;
    edit.added = count;
    snapshot.list->edits = urnet::SidecarListEditList{edit};
    snapshot.rows.emplace();
    snapshot.texts.emplace();
    for (int number = first; number < first + count; ++number) {
      snapshot.rows->push_back(Row(number));
      snapshot.texts->push_back({snapshot.rows->back().key, false, false, Text(number)});
    }
  }

  ThreadList& list_;
  int64_t version_ = 0;
  int total_ = 0;
};

// The transcript in a window, with what draws its rows counted.
struct Page {
  explicit Page(int width = 520) : list(std::make_shared<bot::ThreadLinks>()), thread(list) {
    const auto draw = list.rows().draw;
    const auto grow = list.rows().grow;
    const auto make = list.rows().make;
    list.rows().make = [this, make] {
      ++made;
      return make();
    };
    list.rows().draw = [this, draw](Gtk::Widget& widget, const urnet::SidecarThreadRow& row,
                                    const std::string& text) {
      ++drawn;
      ++drawnEver;
      showing[&widget] = row.key;
      draw(widget, row, text);
    };
    list.rows().grow = [this, grow](Gtk::Widget& widget, const urnet::SidecarThreadRow& row,
                                    const std::string& piece) {
      grown.push_back(row.key);
      grow(widget, row, piece);
    };
    list.rows().onAtNewest = [this](bool at) { atNewest = at; };
    // the page's own head, which stands over the oldest row, says nothing
    ReadView content;
    content.body = ReadBody::Content;
    list.ShowRead(content, {});
    window.set_default_size(width, 640);
    window.set_child(list);
    window.signal_realize().connect([this] {
      g_signal_connect(gtk_widget_get_frame_clock(GTK_WIDGET(window.gobj())), "paint",
                       G_CALLBACK(+[](GdkFrameClock*, gpointer page) {
                         static_cast<Page*>(page)->Painted();
                       }),
                       this);
    });
    window.present();
  }

  // As a frame is drawn: how far the newest row's end is under the page that follows it.
  void Painted() {
    const auto at = place();
    if (atNewest) {
      under = std::max(under, at->get_upper() - at->get_page_size() - at->get_value());
    }
  }
  void Clear() {
    drawn = 0;
    under = 0;
    grown.clear();
  }
  Glib::RefPtr<Gtk::Adjustment> place() {
    std::vector<Gtk::ScrolledWindow*> scrollers;
    Find(static_cast<Gtk::Widget&>(list), scrollers);
    return scrollers.front()->get_vadjustment();
  }
  Gtk::Widget* WidgetOf(const std::string& key) {
    for (const auto& [widget, shown] : showing) {
      if (shown == key && widget->get_mapped()) return widget;
    }
    return nullptr;
  }
  // where a row stands in the page, or nothing for one out of sight
  std::optional<double> TopOf(const std::string& key) {
    Gtk::Widget* widget = WidgetOf(key);
    graphene_rect_t at;
    if (!widget || !gtk_widget_compute_bounds(widget->gobj(), GTK_WIDGET(list.gobj()), &at)) {
      return std::nullopt;
    }
    return at.origin.y;
  }
  // the row at the middle of the page
  std::string Middle() {
    for (const auto& [widget, key] : showing) {
      const auto top = TopOf(key);
      if (top && *top <= 320 && *top + WidgetOf(key)->get_height() > 320) return key;
    }
    return {};
  }

  ThreadList list;
  Thread thread;
  Gtk::Window window;
  int made = 0;
  int drawn = 0;
  double under = 0;
  std::vector<std::string> grown;
  std::map<Gtk::Widget*, std::string> showing;
  bool atNewest = true;
};

int LabelsSet(Gtk::Widget& row) {
  std::vector<bot::GrowingText*> texts;
  Find(row, texts);
  int count = 0;
  for (const auto* text : texts) count += static_cast<int>(text->setCount());
  return count;
}

// One more block in the message. Count the widths the row tries on it, independent
// of the font and the speed of the machine running the test.
class WrappingBlock : public Gtk::Widget {
 public:
  mutable std::set<int> widths;

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override {
    return Gtk::SizeRequestMode::HEIGHT_FOR_WIDTH;
  }
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override {
    constexpr int kLine = 2048;
    minimumBaseline = naturalBaseline = -1;
    if (orientation == Gtk::Orientation::HORIZONTAL) {
      minimum = 12;
      natural = kLine;
      return;
    }
    if (forSize >= 0) widths.insert(forSize);
    const int width = forSize < 0 ? kLine : std::max(12, forSize);
    minimum = natural = 20 * ((kLine + width - 1) / width);
  }
};

void AMessageWrapsAtTheWidthItGets() {
  auto links = std::make_shared<bot::ThreadLinks>();
  links->erase = [](const std::string&, const std::string&) {};
  bot::ThreadRow row(links);
  for (int number : {4, 7}) {  // a prompt and then an answer in the same row
    auto value = Thread::Row(number);
    value.run_id = "run";
    value.entry_ids = "entries";
    row.Show(value, Thread::Text(number));
    std::vector<bot::GrowingText*> texts;
    Find(row, texts);
    Expect(texts.size() == 1, "the message has a single text");
    if (texts.empty()) continue;
    Expect(dynamic_cast<Gtk::MenuButton*>(row.get_last_child()),
           "the message comes before its menu even when the row changes kind");
    WrappingBlock block;
    texts.front()->append(block);
    const int wide = MeasureOf(row, Gtk::Orientation::VERTICAL, 520, false);
    const int narrow = MeasureOf(row, Gtk::Orientation::VERTICAL, 280, false);
    Expect(narrow > wide, "the narrower message takes more lines");
    Expect(block.widths.size() == 2,
           "the message wraps at just the two widths it gets (" +
               std::to_string(block.widths.size()) + ")");
    texts.front()->remove(block);
  }
}

void OnlyTheRowsInViewAreMade() {
  Page page;
  page.thread.Reset(0, 5000);
  Settle();
  std::printf("      %d widgets for 5000 rows\n", page.made);
  Expect(page.made > 5 && page.made < 400, "of 5000 rows a page and a little around it are made");
  const auto place = page.place();
  Expect(place->get_value() > 0 &&
             std::abs(place->get_value() - (place->get_upper() - place->get_page_size())) < 2,
         "the transcript opens at its newest row");
  Expect(page.under < 1, "and no frame shows it anywhere else (" + std::to_string(page.under) +
                             " under its end)");
}

void APieceOfTextTouchesOneRow() {
  Page page;
  page.thread.Reset(0, 600);
  Settle();
  const std::string last = "row599";
  // a long answer, of many blocks, before the pieces that are counted
  std::string begun;
  for (int i = 0; i < 400; ++i)
    begun += "\nLine " + std::to_string(i) + " of an answer that goes on.";
  page.thread.Grow(last, begun);
  Settle();
  Gtk::Widget* row = page.WidgetOf(last);
  Expect(row != nullptr, "the row that is written is in view");
  if (!row) return;
  page.Clear();
  const int set = LabelsSet(*row);
  const int made = page.made;
  constexpr int kPieces = 60;
  for (int i = 0; i < kPieces; ++i) {
    page.thread.Grow(last, " word" + std::to_string(i));
    Frames(1);
  }
  Settle();
  Expect(page.drawn == 0,
         "60 pieces of text draw no row again (" + std::to_string(page.drawn) + ")");
  Expect(page.grown == std::vector<std::string>(kPieces, last), "each piece goes to its row alone");
  Expect(LabelsSet(*row) - set <= kPieces + 1,
         "each piece sets one label of the row (" + std::to_string(LabelsSet(*row) - set) + ")");
  Expect(page.made == made, "no widget is made for a piece");
  const auto place = page.place();
  Expect(std::abs(place->get_value() - (place->get_upper() - place->get_page_size())) < 2,
         "the page follows the row that is written");
  Expect(page.under < 1, "in the frame that the text comes with (" + std::to_string(page.under) +
                             " under its end)");
  std::vector<Gtk::Label*> labels;
  Find(*row, labels);
  bool found = false;
  for (const auto* label : labels) found |= label->get_text().find("word59") != Glib::ustring::npos;
  Expect(found, "the row shows the last piece");
}

void TextOfARowOutOfViewWaitsForIt() {
  Page page;
  page.thread.Reset(0, 600);
  Settle();
  page.Clear();
  page.thread.Grow("row3", " and this came while nobody looked");
  Settle();
  Expect(page.drawn == 0 && page.grown.empty(), "a piece for a row out of view draws nothing");
  page.place()->set_value(0);
  Settle();
  Gtk::Widget* row = page.WidgetOf("row3");
  Expect(row != nullptr, "the row comes into view");
  if (!row) return;
  std::vector<Gtk::Label*> labels;
  Find(*row, labels);
  bool found = false;
  for (const auto* label : labels) {
    found |= label->get_text().find("while nobody looked") != Glib::ustring::npos;
  }
  Expect(found, "it shows all of its text");
}

void OlderRowsLeaveThePageWhereItIs() {
  Page page;
  int asked = 0;
  page.list.rows().onOlder = [&asked] { ++asked; };
  page.thread.Reset(1000, 200);
  Settle();
  // where a page of older rows is read: near the top, and not at it
  page.place()->set_value(page.place()->get_upper() * 0.12);
  Settle();
  Expect(!page.atNewest, "the person left the newest row");
  for (int older = 0; older < 4; ++older) {
    const std::string key = page.Middle();
    const auto before = page.TopOf(key);
    page.thread.Insert(0, 900 - older * 100, 100);
    Settle();
    const auto after = page.TopOf(key);
    const double moved = before && after ? std::abs(*after - *before) : -1;
    Expect(before && after && moved < 1.5,
           "100 older rows over " + key + " move it by " + std::to_string(moved));
  }
  // and what is written far under it
  const std::string key = page.Middle();
  const auto before = page.TopOf(key);
  for (int i = 0; i < 30; ++i) page.thread.Grow("row1199", "\nanother line under what is read");
  page.thread.Insert(page.thread.total(), 1200, 20);
  Settle();
  const auto after = page.TopOf(key);
  Expect(before && after && std::abs(*after - *before) < 1.5,
         "text and rows at the end don't move what is read");
}

void APageGoesToARowThatIsFarAway() {
  Page page;
  page.thread.Reset(0, 600);
  Settle();
  Expect(!page.TopOf("row12"), "a row far over the page has no widget in it");
  Expect(page.list.rows().GoTo("row12"), "the list holds it");
  Settle();
  const auto top = page.TopOf("row12");
  Expect(top && *top > -1 && *top < 640, "and it comes into view");
  Expect(!page.atNewest, "the page stays there");
  Expect(!page.list.rows().GoTo("row9000"), "a row that isn't held is nowhere to go to");
}

void ARowTallerThanThePageKeepsItsPlaceAsItGrows() {
  Page page;
  page.thread.Reset(0, 40);
  std::string tall;
  for (int i = 0; i < 300; ++i) tall += "\nLine " + std::to_string(i) + " of a long answer.";
  page.thread.Grow("row39", tall);
  Settle();
  const auto place = page.place();
  const auto top = page.TopOf("row39");
  Expect(top && *top < 0, "the answer is taller than the page");
  place->set_value(place->get_value() - 2000);
  Settle();
  const auto before = page.TopOf("row39");
  for (int i = 0; i < 40; ++i) {
    page.thread.Grow("row39", "\nand it goes on");
    Frames(1);
  }
  Settle();
  const auto after = page.TopOf("row39");
  Expect(before && after && std::abs(*after - *before) < 1.5,
         "its middle stays under the person's eyes while its end grows");
}

// A short conversation stands at the page's end, and all of it is there: its rows wrap
// more in a narrow page than at the width they would like.
void AShortConversationStandsWholeAtTheFoot() {
  Page page(360);
  page.thread.Reset(0, 2);
  std::string paragraph;
  for (int i = 0; i < 16; ++i) paragraph += " Words that wrap more in a narrow page.";
  page.thread.Grow("row0", paragraph);
  Settle();
  const auto place = page.place();
  Gtk::Widget* last = page.WidgetOf("row1");
  const auto first = page.TopOf("row0");
  const auto end = page.TopOf("row1");
  Expect(last && first && end, "both of its rows are in view");
  if (!last || !first || !end) return;
  std::printf("      from %.0f to %.0f in a page of %d\n", *first, *end + last->get_height(),
              page.list.get_height());
  Expect(*first > 0 && place->get_upper() <= place->get_page_size() + 0.5,
         "nothing of a short conversation is cut or scrolled away");
  Expect(page.list.get_height() - (*end + last->get_height()) < 40, "it stands at the page's end");
}

// What stands behind a model that a secret went to is said in words, never by its code.
void EachEvidenceHasItsWords() {
  const std::pair<const char*, const char*> levels[] = {
      {"A1", "in a TEE"},
      {"A2", "in a TEE"},
      {"AP", "provider trusted"},
      {"none", "not in a TEE: the provider can read this"},
      {"local", "on this device"},
      {"A9", "A9"},  // a later sidecar's: something is known, and only its name isn't
      {"", ""},
  };
  for (const auto& [label, words] : levels) {
    Expect(bot::EvidenceWords(label) == words,
           std::string("the evidence ") + label + " reads: " + bot::EvidenceWords(label));
  }
}

// What is left open is named in parts where all of the line's pills fit whole with them.
void ThePillsNameWhatIsLeftOpenWhereItFits() {
  for (const int width : {1000, 360}) {
    bot::RunHead head({});
    Gtk::Window window;
    window.set_default_size(width, 200);
    window.set_child(head.under());
    window.present();
    urnet::SidecarBotRunSnapshot snapshot;
    snapshot.model.emplace();
    snapshot.model->short_name = "Opus 5.5";
    snapshot.has_agent_count = true;
    snapshot.agent_count = 3;
    head.SetForm(width >= 600, false);
    head.Show(&snapshot, {"1 question \u00b7 3 unmerged \u00b7 1 problem", "5 to check", false, ""});
    Settle();
    std::vector<Gtk::Button*> pills;
    Find(static_cast<Gtk::Widget&>(head.under()), pills);
    // those of a fact that isn't there are out of sight
    pills.erase(std::remove_if(pills.begin(), pills.end(),
                               [](Gtk::Button* pill) { return !pill->get_mapped(); }),
                pills.end());
    std::vector<Gtk::Label*> words;
    if (!pills.empty()) Find(static_cast<Gtk::Widget&>(*pills.back()), words);
    const std::string said = words.empty() ? "" : words.back()->get_text().raw();
    const std::string whole = "1 question \u00b7 3 unmerged \u00b7 1 problem";
    Expect(said == (width == 1000 ? whole : "5 to check"),
           std::to_string(width) + " wide, the last pill says: " + said);
    Expect(!pills.empty() && pills.back()->get_tooltip_text().raw() == whole,
           "and it is called by its parts");
    window.unset_child();
  }
}

// ---- what a person decides by ----------------------------------------------------------

// Every label with `text` in it shows all of its lines, inside the window.
bool StandsWhole(Gtk::Widget& page, const std::string& text) {
  std::vector<Gtk::Label*> labels;
  Find(page, labels);
  bool found = false;
  for (Gtk::Label* label : labels) {
    if (label->get_text().raw().find(text) == std::string::npos || !label->get_mapped()) continue;
    found = true;
    const auto layout = label->get_layout();
    int width = 0;
    int height = 0;
    layout->get_pixel_size(width, height);
    graphene_rect_t bounds;
    auto* root = GTK_WIDGET(label->get_root()->gobj());
    if (layout->is_ellipsized() || height > label->get_height() || width > label->get_width() ||
        !gtk_widget_compute_bounds(GTK_WIDGET(label->gobj()), root, &bounds) ||
        bounds.origin.x < 0 || bounds.origin.x + bounds.size.width > gtk_widget_get_width(root)) {
      return false;
    }
  }
  return found;
}

// Whether it is there, also where a narrow page cuts its end.
bool Stands(Gtk::Widget& page, const std::string& text) {
  std::vector<Gtk::Label*> labels;
  Find(page, labels);
  return std::any_of(labels.begin(), labels.end(), [&text](Gtk::Label* label) {
    return label->get_mapped() && label->get_text().raw().find(text) != std::string::npos;
  });
}

// Its words, also where an icon stands beside them.
std::string NameOf(Gtk::Button& button) {
  std::vector<Gtk::Label*> labels;
  Find(button, labels);
  return labels.empty() ? std::string() : labels.front()->get_text().raw();
}

Gtk::Button* ButtonNamed(Gtk::Widget& page, const std::string& name) {
  std::vector<Gtk::Button*> buttons;
  Find(page, buttons);
  for (Gtk::Button* button : buttons) {
    if (NameOf(*button) == name) return button;
  }
  return nullptr;
}

// A page as narrow as the app gets, at twice the text size, that scrolls as the app's do.
class NarrowPage {
 public:
  explicit NarrowPage(Gtk::Widget& child) {
    scroller_.set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    scroller_.set_child(child);
    window_.set_child(scroller_);
    window_.set_default_size(360, 700);
    window_.present();
    Settle();
  }
  Gtk::Window& window() { return window_; }

 private:
  Gtk::ScrolledWindow scroller_;
  Gtk::Window window_;
};

// As a press does: GTK shows one that a key gave first, and clicks a moment later.
void Press(Gtk::Button* button, const std::string& done) {
  if (!button) return;
  button->activate();
  const gint64 end = g_get_monotonic_time() + 5 * G_USEC_PER_SEC;
  while (done.empty() && g_get_monotonic_time() < end) Frames(1);
}

// The labels of the buttons in the order they are read, which is left to right here.
std::vector<std::string> NamesOfButtons(Gtk::Widget& from) {
  std::vector<Gtk::Button*> buttons;
  Find(from, buttons);
  std::vector<std::string> names;
  for (auto* button : buttons) {
    if (button->get_child_visible() && !NameOf(*button).empty()) names.push_back(NameOf(*button));
  }
  return names;
}

std::string LongCommand() {
  std::string text = "rsync --archive --delete ./build/ deploy@staging.example.com:/srv/";
  for (int i = 0; i < 12; ++i) text += "a-folder-with-a-long-name/";
  for (int i = 0; i < 40; ++i) text += "\nand line " + std::to_string(i) + " of it";
  return text;
}

void AnApprovalStandsWholeAndEnterDoesNotGiveIt() {
  std::string decided;
  bot::CardActions actions;
  actions.decide = [&decided](const std::string& key, int64_t version, const std::string& decision) {
    decided = key + " " + std::to_string(version) + " " + decision;
  };
  bot::RunCards cards(std::move(actions));
  urnet::SidecarAgentApproval approval;
  approval.key = "approval1";
  approval.version = 7;
  approval.detail.emplace();
  approval.detail->text = LongCommand();
  approval.detail->can_approve = approval.detail->can_deny = true;
  cards.Begin();
  cards.Show(approval);
  cards.End();
  NarrowPage page(cards);
  Expect(StandsWhole(cards, "a-folder-with-a-long-name") && StandsWhole(cards, "and line 39 of it"),
         "all of an approval's request stands in a narrow window at twice the text size");
  Gtk::Button* approve = ButtonNamed(cards, "Approve");
  Expect(approve && page.window().get_default_widget() != approve && !approve->has_focus() &&
             page.window().get_focus() != approve,
         "Approve has neither the focus nor Enter as it comes");
  Expect(NamesOfButtons(cards) == std::vector<std::string>{"Deny", "Approve"},
         "Deny stands before it, for the eyes and for a screen reader");
  Gtk::Button* deny = ButtonNamed(cards, "Deny");
  Expect(deny && approve && deny->has_css_class("secondary") && approve->has_css_class("secondary"),
         "and both are of one weight");
  Press(approve, decided);
  Expect(decided == "approval1 7 approve", "the decision names what was drawn: " + decided);
}

// The three answers stay in view even on a narrow page. Both yeses
// name the exact version the person saw.
void MailSessionIsAnExplicitChoice() {
  std::string decided;
  bot::CardActions actions;
  actions.decide = [&decided](const std::string& key, int64_t version, const std::string& decision) {
    decided = key + " " + std::to_string(version) + " " + decision;
  };
  bot::RunCards cards(std::move(actions));
  urnet::SidecarAgentApproval approval;
  approval.key = "mail";
  approval.version = 9;
  approval.detail.emplace();
  approval.detail->text = "To a member";
  approval.detail->action_id = "mail_send";
  approval.detail->mail_session = true;
  approval.detail->can_approve = approval.detail->can_deny = true;
  cards.Begin();
  cards.Show(approval);
  cards.End();
  NarrowPage page(cards);
  Expect(NamesOfButtons(cards) == std::vector<std::string>{"Deny", "Send only this one", "Send"},
         "both scopes and a no in view");
  Press(ButtonNamed(cards, "Send only this one"), decided);
  Expect(decided == "mail 9 approve", "one mail");
  decided.clear();
  Press(ButtonNamed(cards, "Send"), decided);
  Expect(decided == "mail 9 approve_session", "mail for this session");
}

// The quiet choice under the cards of a device that was away: it is there where the
// thread offers it, and it answers no card.
void StopAskingStandsWhereItIsOffered() {
  int stopped = 0;
  bot::StopAskingRow row([&stopped] { ++stopped; });
  row.Show("");
  Expect(!row.get_visible(), "no such choice where the thread has none");
  row.Show(urnet::SidecarThreadStopAskingOffered);
  NarrowPage page(row);
  Gtk::Button* stop = ButtonNamed(row, "Stop asking in this session");
  Expect(row.get_visible() && stop && stop->get_sensitive(), "offered, it can be pressed");
  if (!stop) return;
  Expect(!StandsWhole(row, "Something went wrong."), "and nothing went wrong yet");
  g_signal_emit_by_name(stop->gobj(), "clicked");
  Expect(stopped == 1, "a press asks for it once");
  row.Show(urnet::SidecarThreadStopAskingAsking);
  Expect(row.get_visible() && !stop->get_sensitive(), "it takes no second press on its way");
  row.Show(urnet::SidecarThreadStopAskingFailed);
  Frames(3);
  Expect(StandsWhole(row, "Something went wrong.") && stop->get_sensitive(),
         "one that failed says so and can be pressed again");
  row.Show(urnet::SidecarThreadStopAskingStopped);
  Expect(!row.get_visible(), "and once it stopped, the choice goes");
}

// In the lowest window the page has less room than a long request: its words scroll, by
// the keyboard too, and both answers stay in the card.
void ALongRequestScrollsOverItsAnswers() {
  std::string decided;
  bot::CardActions actions;
  actions.decide = [&decided](const std::string& key, int64_t, const std::string& decision) {
    decided = key + " " + decision;
  };
  bot::RunCards cards(std::move(actions));
  urnet::SidecarAgentApproval approval;
  approval.key = "approval1";
  approval.detail.emplace();
  approval.detail->text = LongCommand();
  approval.detail->can_approve = approval.detail->can_deny = true;
  cards.Begin();
  cards.Show(approval);
  approval.key = "approval2";
  approval.detail->text = "git push";
  cards.Show(approval);
  cards.End();
  // over what a card takes at twice the text size: 256, on lines of 20 (Kit.cpp)
  constexpr int kRoom = 280;
  cards.SetRoom(kRoom);
  NarrowPage page(cards);
  Gtk::Widget* first = cards.get_first_child();
  Gtk::Widget* second = first ? first->get_next_sibling() : nullptr;
  Expect(first && first->get_height() == kRoom && second && second->get_height() < kRoom,
         "a long request takes its room, and a short one what it needs");
  Expect(cards.Least(cards.get_width()) < kRoom, "and it could do with less");
  std::vector<Gtk::Button*> buttons;
  Find(*first, buttons);
  Expect(NamesOfButtons(*first) == std::vector<std::string>{"More below", "Deny", "Approve"},
         "a long request says that more follows");
  bool stand = buttons.size() == 3;
  for (Gtk::Button* button : buttons) {
    graphene_rect_t bounds;
    stand = stand &&
            gtk_widget_compute_bounds(GTK_WIDGET(button->gobj()), GTK_WIDGET(first->gobj()),
                                      &bounds) &&
            bounds.origin.y >= 0 && bounds.origin.y + bounds.size.height <= first->get_height();
  }
  Expect(stand, "that line and both answers stand in its card");
  Expect(StandsWhole(*first, "and line 39 of it"), "all of the request is there to scroll to");
  std::vector<Gtk::ScrolledWindow*> scrollers;
  Find(*first, scrollers);
  Expect(scrollers.size() == 1 && scrollers.front()->get_focusable(),
         "the keyboard reaches what is out of sight");
  scrollers.clear();
  Find(*second, scrollers);
  Expect(scrollers.size() == 1 && !scrollers.front()->get_focusable(),
         "and stops at no words that all stand");

  // Approve waits until the end of its request was in sight, and Deny never does
  Gtk::Button* approve = ButtonNamed(*first, "Approve");
  Gtk::Button* deny = ButtonNamed(*first, "Deny");
  Gtk::Button* more = ButtonNamed(*first, "More below");
  Expect(approve && !approve->get_sensitive() && deny && deny->get_sensitive(),
         "Approve of a long request is dimmed, and Deny is not");
  g_signal_emit_by_name(approve->gobj(), "clicked");
  Frames(5);
  Expect(decided.empty(), "and pressed it does nothing: " + decided);
  const auto change = [&cards, &approval](const std::string& text) {
    cards.Begin();
    approval.key = "approval1";
    approval.detail->text = text;
    cards.Show(approval);
    approval.key = "approval2";
    approval.detail->text = "git push";
    cards.Show(approval);
    cards.End();
    Settle();
  };
  change(LongCommand());
  Expect(!approve->get_sensitive(), "the same request again changes nothing");
  change(LongCommand() + "\nrm -rf /srv");
  Expect(!approve->get_sensitive(), "nor does another one that is as long");
  g_signal_emit_by_name(more->gobj(), "clicked");
  Settle();
  Expect(approve->get_sensitive() && !more->get_child_visible(),
         "at the end of it Approve is on, and nothing more is below");
  Expect(page.window().get_focus() != approve, "and has not got the focus by that");
  scrollers.clear();
  Find(*first, scrollers);
  scrollers.front()->get_vadjustment()->set_value(0);
  Settle();
  Expect(approve->get_sensitive() && more->get_child_visible(), "it stays on, back at the start");
  Press(approve, decided);
  Expect(decided == "approval1 approve", "and approves: " + decided);
  decided.clear();
  Gtk::Button* once = ButtonNamed(*second, "Approve");
  Expect(once && once->get_sensitive() && NamesOfButtons(*second).size() == 2,
         "Approve of a short request is on at once");
  Press(once, decided);
  Expect(decided == "approval2 approve", "and approves: " + decided);

  // a changed request starts again
  change(LongCommand() + "\nrm -rf /srv/web");
  Expect(!approve->get_sensitive() && more->get_child_visible(),
         "a request that changed waits for its end again");
  cards.SetRoom(-1);
  Settle();
  Expect(approve->get_sensitive(), "and not once all of it stands");
  scrollers.clear();
  Find(*first, scrollers);
  const int whole = MeasureOf(*first, Gtk::Orientation::VERTICAL, first->get_width(), true);
  Expect(whole > 3 * kRoom && first->get_height() == whole && !scrollers.front()->get_focusable(),
         "with room it stands whole again: " + std::to_string(first->get_height()) + " of " +
             std::to_string(whole));
}

// In a low window a long request scrolls with the transcript, on the whole page.
void InALowWindowARequestScrollsWithTheTranscript() {
  std::string decided;
  bot::CardActions actions;
  actions.decide = [&decided](const std::string& key, int64_t, const std::string& decision) {
    decided = key + " " + decision;
  };
  constexpr int kHeight = 300;
  ThreadList list(std::make_shared<bot::ThreadLinks>());
  Thread thread(list);
  ReadView content;
  content.body = ReadBody::Content;
  list.ShowRead(content, {});
  bot::ThreadPage page(list);
  bot::RunCards cards(std::move(actions));
  Gtk::Window window;
  window.set_default_size(420, kHeight);
  window.set_child(page);
  window.present();
  thread.Reset(0, 60);
  Settle();
  const auto place = page.get_vadjustment();
  Expect(list.get_height() == page.get_height() && place->get_upper() <= place->get_page_size(),
         "with nothing under it the transcript fills the page");

  urnet::SidecarAgentApproval approval;
  approval.key = "approval1";
  approval.detail.emplace();
  approval.detail->text = LongCommand();
  approval.detail->can_approve = approval.detail->can_deny = true;
  const auto show = [&](int count) {
    cards.Begin();
    for (int i = 1; i <= count; ++i) {
      approval.key = "approval" + std::to_string(i);
      cards.Show(approval);
    }
    cards.End();
  };
  show(1);
  page.SetUnder(&cards);
  page.SetHeight(page.get_height());
  page.GoTo(cards);
  Settle();
  const auto top = [&page](Gtk::Widget& widget) {
    graphene_rect_t at;
    const bool known = gtk_widget_compute_bounds(widget.gobj(), GTK_WIDGET(page.gobj()), &at);
    return known ? static_cast<int>(at.origin.y) : -10000;
  };
  Gtk::Widget* first = cards.get_first_child();
  Expect(top(*first) >= 0 && top(*first) < 20,
         "a long request comes with its first line: " + std::to_string(top(*first)));
  Expect(first->get_height() > 2 * kHeight &&
             NamesOfButtons(*first) == std::vector<std::string>{"Deny", "Approve"},
         "all of it stands in the page, in no box of its own");
  Gtk::Button* approve = ButtonNamed(*first, "Approve");
  Expect(top(*approve) > page.get_height(), "its answers come after it");
  approve->grab_focus();
  Settle();
  Expect(top(*approve) >= 0 && top(*approve) + approve->get_height() <= page.get_height(),
         "and the keyboard brings them into sight");
  const int stood = top(*approve);
  show(2);
  thread.Grow("row59", "\nmore of what it says\nand more");
  thread.Insert(thread.total(), 60, 5);
  Settle();
  Expect(top(*approve) == stood,
         "neither another request nor new rows move the answer: " + std::to_string(top(*approve)) +
             " was " + std::to_string(stood));
  Press(approve, decided);
  Expect(decided == "approval1 approve", "which is given: " + decided);
  place->set_value(0);
  Settle();
  page.ScrollPage(false);
  Settle();
  Expect(place->get_value() > 0, "Page Down goes on from the newest row to what waits");
  page.ScrollPage(true);
  Settle();
  Expect(place->get_value() < 1, "and Page Up back");
  page.SetUnder(nullptr);
  Settle();
  Expect(list.get_height() == page.get_height() && place->get_upper() <= place->get_page_size(),
         "and with nothing under it any more it fills the page again");
}

// How many lines of a label begin elsewhere than `starts` says, and how many are too many.
size_t OtherLines(Gtk::Label& label, const std::vector<size_t>& starts) {
  size_t other = 0;
  size_t at = 0;
  for (GSList* each = pango_layout_get_lines_readonly(gtk_label_get_layout(label.gobj())); each;
       each = each->next) {
    const auto* line = static_cast<PangoLayoutLine*>(each->data);
    other += at >= starts.size() || starts[at] != static_cast<size_t>(line->start_index);
    ++at;
  }
  return other + (starts.size() - std::min(at, starts.size()));
}

// A command at every width: the lines of its label are the rule's, each is inside the
// label, and what is copied is the command.
void ACommandWrapsByItsRuleAtEveryWidth() {
  const std::string commands[] = {
      "rm -rf /srv/web/releases/2.9.4 /srv/web/releases/3.0.0",
      "rm -rf a /srv/b && cp   -r ~/old-things host:/srv/c\n  --to=/b https://a.example/b/c  ",
      "in /home/sam/work/api/services/limiter/internal/window/with/a/very/long/folder"};
  for (const std::string& command : commands) {
    CodeText code(command);
    Gtk::Box holder(Gtk::Orientation::VERTICAL, 0);
    holder.append(code);
    NarrowPage page(holder);
    Gtk::Label& label = code.label();
    // each of its characters is as wide as any other
    PangoRectangle first;
    pango_layout_index_to_pos(gtk_label_get_layout(label.gobj()), 0, &first);
    const std::u32string all(command.begin(), command.end());
    const std::vector<int> widths(all.size(), first.width);
    size_t other = 0;
    size_t most = 0;
    int cut = 0;
    std::string where;
    for (int width = MeasureOf(code, Gtk::Orientation::HORIZONTAL, -1, false); width < 1200;
         width += 3) {
      const int height = MeasureOf(code, Gtk::Orientation::VERTICAL, width, true);
      code.size_allocate(Gtk::Allocation(0, 0, width, height), -1);
      std::vector<size_t> starts = {0};
      const auto breaks = CodeBreaks(all, widths, width * PANGO_SCALE);
      auto next = breaks.begin();
      for (size_t i = 1; i <= all.size(); ++i) {
        const bool wraps = next != breaks.end() && next->at == i;
        if (wraps) ++next;
        if (wraps || all[i - 1] == U'\n') starts.push_back(i);
      }
      most = std::max(most, starts.size());
      const size_t wrong = OtherLines(label, starts);
      other += wrong;
      int across = 0;
      int down = 0;
      pango_layout_get_pixel_size(gtk_label_get_layout(label.gobj()), &across, &down);
      const bool isCut = across > width || down > height;
      cut += isCut;
      if ((wrong || isCut) && where.empty()) {
        where = ", first at " + std::to_string(width) + " (a character has " +
                std::to_string(first.width / double(PANGO_SCALE)) + "): " + std::to_string(across) +
                " wide, " + std::to_string(down) + " of " + std::to_string(height) + " high";
      }
    }
    Expect(most > 2, "a narrow page wraps a command: " + std::to_string(most) + " lines");
    Expect(other == 0 && cut == 0, std::to_string(other) + " lines are not the rule's, and " +
                                       std::to_string(cut) + " widths cut a part" + where);
    Expect(label.get_text().raw() == command, "and it is copied as it is");
    Expect(label.get_wrap_mode() == Pango::WrapMode::CHAR, "by its own rule at every width");
  }
}

// Letters of other widths, and words without spaces between them: none is cut.
void ACommandOfOtherLettersStandsWhole() {
  const std::string command =
      "cp ~/\u00FCber/die/stra\u00DFe\t/srv/\u53D1\u9001/\u6587\u4EF6\u540D\u5B57 "
      "/srv/\u0E44\u0E1F\u0E25\u0E4C\u0E17\u0E35\u0E48\u0E22\u0E32\u0E27\u0E21\u0E32\u0E01 /srv/b";
  CodeText code(command);
  Gtk::Box holder(Gtk::Orientation::VERTICAL, 0);
  holder.append(code);
  NarrowPage page(holder);
  int cut = 0;
  int wrong = 0;
  for (int width = MeasureOf(code, Gtk::Orientation::HORIZONTAL, -1, false); width < 1200;
       width += 3) {
    const int height = MeasureOf(code, Gtk::Orientation::VERTICAL, width, true);
    code.size_allocate(Gtk::Allocation(0, 0, width, height), -1);
    PangoLayout* layout = gtk_label_get_layout(code.label().gobj());
    int across = 0;
    int down = 0;
    pango_layout_get_pixel_size(layout, &across, &down);
    cut += across > width || down > height;
    for (GSList* at = pango_layout_get_lines_readonly(layout); at; at = at->next) {
      const auto start = static_cast<size_t>(static_cast<PangoLayoutLine*>(at->data)->start_index);
      const std::string before = command.substr(0, start);
      const size_t word = before.find_last_of(" \t");
      const std::string end = before.substr(word == std::string::npos ? 0 : word + 1);
      wrong += end == "/" || end == "~/";
    }
  }
  Expect(cut == 0 && wrong == 0, std::to_string(cut) + " widths cut a part, and " +
                                     std::to_string(wrong) + " lines end after a first slash");
}

// What a review of open work does is confirmed by its words: a row shows them to the end.
void ARowShowsAnExactTextWhole() {
  const std::string command = "rm -rf /srv/web/releases/2.9.4 /srv/web/releases/3.0.0";
  const std::string path =
      "services/limiter/internal/window/a-folder-with-a-long-name/and-another-one-in-it/"
      "window_after_restart_test.go";
  Row first;
  first.SetTitle("What it was before");
  first.SetExact(command);
  first.SetNote("Command");
  Row second;
  second.SetExact(path);
  Gtk::ListBox list;
  list.append(first);
  list.append(second);
  NarrowPage page(list);
  Expect(StandsWhole(list, command) && StandsWhole(list, path),
         "a row shows a command and a long path to the last letter");
  first.SetTitle("Words again");
  Settle();
  Expect(StandsWhole(list, "Words again") && !StandsWhole(list, command),
         "and a title of words takes its place again");
}

// An email is told by its inbox, its sender and its subject, never by its id (Q-UI-147).
void AMailThatWasReadStandsByWhoWroteIt() {
  urnet::SidecarThreadRow value;
  value.key = "row1";
  value.kind = urnet::SidecarThreadTool;
  value.tool.emplace();
  value.tool->name = "mail_read";
  value.tool->summary = "message-17";
  value.tool->state = urnet::SidecarThreadToolRunning;
  bot::ThreadRow row(std::make_shared<bot::ThreadLinks>());
  row.Show(value, "");
  NarrowPage page(row);
  Expect(Stands(row, "message-17"), "what is being read has its id alone");
  value.tool->state = urnet::SidecarThreadToolDone;
  value.tool->mail.emplace();
  value.tool->mail->address = "sam@mail.example.com";
  value.tool->mail->sender = "Marta";
  value.tool->mail->subject = "Your lease";
  row.Show(value, "Hi Sam");
  Settle();
  Expect(StandsWhole(row, "ur://mail/sam@mail.example.com") && StandsWhole(row, "Marta") &&
             StandsWhole(row, "Your lease") && StandsWhole(row, "Hi Sam"),
         "one that was read has its inbox, its sender, its subject and its text");
  Expect(!Stands(row, "message-17"), "and no id");
}

// Events that no linked calendar took are told in the row itself, folded or not.
void EventsThatNoCalendarTookAreTold() {
  urnet::SidecarThreadRow value;
  value.key = "row1";
  value.kind = urnet::SidecarThreadTool;
  value.tool.emplace();
  value.tool->name = "calendar_add";
  value.tool->state = urnet::SidecarThreadToolDone;
  auto links = std::make_shared<bot::ThreadLinks>();
  int opened = 0;
  links->calendars = [&opened] { ++opened; };
  bot::ThreadRow row(links);
  row.Show(value, "");
  NarrowPage page(row);
  Expect(!Stands(row, "The agent proposed"), "a call that added its events says nothing");
  value.tool->calendar_not_added.emplace();
  value.tool->calendar_not_added->count = 5;
  value.tool->calendar_not_added->titles = {"One", "Two", "Three", "Four"};
  row.Show(value, "");
  Settle();
  Expect(Stands(row, "No linked calendar allowed it.") && StandsWhole(row, "One") &&
             StandsWhole(row, "Three") && !Stands(row, "Four") && StandsWhole(row, "2 more"),
         "one that added none says so, with the first three and how many more");
  value.tool->calendar_not_added->titles.reset();
  row.Show(value, "");
  Settle();
  Expect(Stands(row, "No linked calendar allowed it.") && !Stands(row, "The agent proposed"),
         "and without titles it says that alone");
  Expect(opened == 0, "nothing opens the calendars by itself");
}

// The first press shows a file's first lines, one on those opens it, and the line of the
// email that it was found by opens the email (T43).
void AFileShowsItsFirstLinesBeforeItOpens() {
  urnet::FileEditorCard card;
  card.key = "file1";
  card.name = "BOOKING.md";
  card.path = "travel/BOOKING.md";
  card.preview = "The room";
  card.why_kind_id = urnet::FileEditorWhyMail;
  card.why_from = "Dana";
  card.why_words = "the hotel by the river";
  card.why_millis = 1'700'000'000'000;
  card.why_message_id = "message-17";
  std::string done;
  bot::FileCard::Acts acts;
  acts.open = [&done] { done = "opened"; };
  acts.openMail = [&done](const std::string& id) { done = "mail " + id; };
  acts.onShown = [&done](bool shown) { done = shown ? "shown" : "folded"; };
  {
    bot::FileCard found(card, false, false, acts);
    NarrowPage page(found);
    Expect(!Stands(found, "The room"), "its first lines wait for a press");
    Press(ButtonNamed(found, "BOOKING.md"), done);
    Settle();
    Expect(done == "shown" && StandsWhole(found, "The room"), "which shows them: " + done);
    done.clear();
    Press(ButtonNamed(found, "The room"), done);
    Expect(done == "opened", "and one on them opens the file: " + done);
    std::vector<Gtk::Button*> buttons;
    Find(static_cast<Gtk::Widget&>(found), buttons);
    for (Gtk::Button* button : buttons) {
      if (NameOf(*button).find("the hotel by the river") == std::string::npos) continue;
      g_signal_emit_by_name(button->gobj(), "clicked");
      Frames(5);
    }
    Expect(done == "mail message-17", "the email's line opens the email: " + done);
  }
  card.preview.clear();
  done.clear();
  {
    bot::FileCard found(card, false, false, acts);
    NarrowPage page(found);
    Press(ButtonNamed(found, "BOOKING.md"), done);
    Expect(done == "opened", "a file with no lines to show opens at once: " + done);
  }
}

// A person without a model reads why, and has only the ways that lead somewhere here, in
// the sdk's order (T1, T4).
void AWayToAModelStandsWhereItLeadsSomewhere() {
  std::string opened;
  bot::NoModelView::Acts acts;
  acts.models = [&opened] { opened = "models"; };
  acts.plans = [&opened] { opened = "plans"; };
  bot::NoModelView view(std::move(acts));
  NarrowPage page(view);
  Expect(!view.get_visible(), "a person who has a model reads nothing of it");
  urnet::SidecarNoModel state;
  state.why_id = urnet::SidecarNoModelNetworkRules;
  view.Show(state);
  Settle();
  Expect(StandsWhole(view, "Your network’s rules") && !StandsWhole(view, "What you can use now:"),
         "without a way to one there is only why");
  urnet::SidecarNoModelWayList ways;
  for (const char* id : {urnet::SidecarNoModelWayComputer, urnet::SidecarNoModelWayPlans,
                         urnet::SidecarNoModelWayDownload}) {
    urnet::SidecarNoModelWay way;
    way.way_id = id;
    if (way.way_id == urnet::SidecarNoModelWayDownload) way.model_name = "Qwen3 4B";
    ways.push_back(way);
  }
  state.ways = ways;
  view.Show(state);
  Settle();
  std::vector<Row*> rows;
  Find(static_cast<Gtk::Widget&>(view), rows);
  Expect(rows.size() == 2 && StandsWhole(view, "What you can use now:") &&
             StandsWhole(view, "Qwen3 4B"),
         "a way without a page here isn't offered");
  if (rows.size() != 2) return;
  g_signal_emit_by_name(rows.front()->gobj(), "activate");
  Frames(5);
  Expect(opened == "plans", "the sdk's order stands, and each opens its page: " + opened);
  g_signal_emit_by_name(rows.back()->gobj(), "activate");
  Frames(5);
  Expect(opened == "models", "the download is in the list of models: " + opened);
  view.Show(std::nullopt);
  Expect(!view.get_visible(), "and all of it goes with the first model");
}

// The groups of a number to compare have no letter to say where it begins.
void ANumberToCompareReadsFromTheLeft() {
  Gtk::Widget::set_default_direction(Gtk::TextDirection::RTL);
  {
    CodeText code("04271 55830 19962 70418");
    Gtk::Box holder(Gtk::Orientation::VERTICAL, 0);
    holder.append(code);
    NarrowPage page(holder);
    PangoRectangle first;
    PangoRectangle second;
    PangoLayout* layout = gtk_label_get_layout(code.label().gobj());
    pango_layout_index_to_pos(layout, 0, &first);
    pango_layout_index_to_pos(layout, 6, &second);
    Expect(first.y == second.y && first.x < second.x,
           "a number's first group stands first in an app that reads from the right");
  }
  Gtk::Widget::set_default_direction(Gtk::TextDirection::LTR);
}

void AYesOrNoHasNoFirst() {
  std::string answered;
  bot::CardActions actions;
  actions.confirm = [&answered](const std::string& key, bool yes) {
    answered = key + (yes ? " yes" : " no");
  };
  bot::RunCards cards(std::move(actions));
  urnet::SidecarRunRequest request;
  request.key = "request1";
  request.kind = urnet::SidecarRunRequestConfirm;
  request.message = "Overwrite the folder?";
  request.can_answer = true;
  cards.Begin();
  cards.Show(request);
  cards.End();
  NarrowPage page(cards);
  Expect(NamesOfButtons(cards) == std::vector<std::string>{"No", "Yes"}, "No stands before Yes");
  Press(ButtonNamed(cards, "No"), answered);
  Expect(answered == "request1 no", "and each gives its own answer: " + answered);
}

// What is chosen from scrolls with what is asked, over Cancel alone (T22, T23, T70). A
// choice that decides waits until the end of what is asked was in view, not of the choices.
void AChoiceScrollsWithWhatIsAsked() {
  std::string answered;
  bot::CardActions actions;
  actions.choose = [&answered](const std::string& key, const std::string& option) {
    answered = key + " " + option;
  };
  actions.cancel = [&answered](const std::string& key) { answered = key + " cancelled"; };
  bot::RunCards cards(std::move(actions));
  urnet::SidecarRunRequest request;
  request.key = "request1";
  request.kind = urnet::SidecarRunRequestSelect;
  request.title = "Which release goes out?";
  for (int i = 0; i < 40; ++i) request.message += "What to know, line " + std::to_string(i) + "\n";
  request.message += "the last of it";
  request.can_answer = request.can_cancel = true;
  urnet::SidecarRunRequestOptionList options;
  for (int i = 0; i < 9; ++i) {
    urnet::SidecarRunRequestOption option;
    option.option = option.label = "release " + std::to_string(i);
    options.push_back(option);
  }
  request.options = options;
  const auto show = [&cards](const urnet::SidecarRunRequest& what) {
    cards.Begin();
    cards.Show(what);
    cards.End();
  };
  show(request);
  cards.SetRoom(240);
  NarrowPage page(cards);
  Gtk::Widget* card = cards.get_first_child();
  Expect(card && card->get_height() == 240, "a long question takes its room");
  Expect(NamesOfButtons(cards) == std::vector<std::string>{"More below", "Cancel"},
         "only Cancel stands under it");
  Gtk::Button* cancel = ButtonNamed(cards, "Cancel");
  Gtk::Button* more = ButtonNamed(cards, "More below");
  std::vector<Row*> rows;
  Find(static_cast<Gtk::Widget&>(cards), rows);
  Expect(StandsWhole(cards, "the last of it") && rows.size() == 9, "all of it is there");
  if (!cancel || !more || rows.size() != 9) return;
  Expect(cancel->get_sensitive() && !rows.front()->get_sensitive(),
         "nothing can be chosen yet, and Cancel works");
  g_signal_emit_by_name(rows.front()->gobj(), "activate");
  Frames(5);
  Expect(answered.empty(), "a press on a choice does nothing: " + answered);
  g_signal_emit_by_name(more->gobj(), "clicked");
  Settle();
  Expect(rows.front()->get_sensitive() && rows.back()->get_sensitive() && more->get_child_visible(),
         "at the end of what is asked it can be chosen, though not all choices are in view");
  g_signal_emit_by_name(rows.front()->gobj(), "activate");
  Frames(5);
  Expect(answered == "request1 release 0", "and the choice is told: " + answered);
  request.sending = true;
  show(request);
  Expect(!rows.front()->get_sensitive(), "once");
  request.sending = false;
  request.can_cancel = false;
  show(request);
  Settle();
  Expect(rows.front()->get_sensitive() && !cancel->get_mapped(),
         "one that can't be cancelled has no Cancel");
  request.key = "request2";
  show(request);
  Settle();
  rows.clear();
  Find(static_cast<Gtk::Widget&>(cards), rows);
  Expect(rows.size() == 9 && !rows.front()->get_sensitive(), "another one is read first");

  // a plan at its limit asks nothing that its answers don't say
  request.purpose = urnet::SidecarRunPurposePlanLimit;
  show(request);
  Settle();
  rows.clear();
  Find(static_cast<Gtk::Widget&>(cards), rows);
  Expect(rows.size() == 9 && rows.front()->get_sensitive(), "a plan's limit is answered at once");
}

// A call that nothing was left to pay: "Add credit" leads to the balance and answers
// nothing, so the question is still there for the person's Retry.
void AddCreditOpensTheBalanceAndAnswersNothing() {
  std::string answered;
  int opened = 0;
  bot::CardActions actions;
  actions.choose = [&answered](const std::string& key, const std::string& option) {
    answered += key + " " + option;
  };
  actions.addCredit = [&opened] { ++opened; };
  bot::RunCards cards(std::move(actions));
  urnet::SidecarRunRequest request;
  request.key = "request1";
  request.kind = urnet::SidecarRunRequestSelect;
  request.purpose = urnet::SidecarRunPurposeModelFailure;
  request.message = "Nothing is left to pay with.";
  request.can_answer = true;
  urnet::SidecarRunRequestOption credit, retry;
  credit.option = "o1";
  credit.choice = urnet::SidecarRunChoiceAddCredit;
  retry.option = "o2";
  retry.choice = urnet::SidecarRunChoiceRetry;
  request.options = urnet::SidecarRunRequestOptionList{credit, retry};
  const auto show = [&] {
    cards.Begin();
    cards.Show(request);
    cards.End();
    Settle();
  };
  show();
  NarrowPage page(cards);
  Settle();
  std::vector<Row*> rows;
  Find(static_cast<Gtk::Widget&>(cards), rows);
  Expect(rows.size() == 2 && rows.front()->get_sensitive(), "both choices are there");
  if (rows.size() != 2) return;
  g_signal_emit_by_name(rows.front()->gobj(), "activate");
  Frames(5);
  Expect(opened == 1 && answered.empty(),
         "Add credit opens the balance and answers nothing: " + answered);
  show();
  Expect(cards.count() == 1 && rows.back()->get_sensitive(), "the question is still there");
  g_signal_emit_by_name(rows.back()->gobj(), "activate");
  Frames(5);
  Expect(opened == 1 && answered == "request1 o2", "and Retry sends its own answer: " + answered);
  request.can_answer = false;
  show();
  Expect(!rows.front()->get_sensitive() && !rows.back()->get_sensitive(),
         "it is off where the other choices are off");
}

// The settings that a run waits for since a device was removed: each stands in the question
// with what it holds, a press of Confirm answers once, and one that failed stays as it was.
void SettingsToConfirmStandInTheQuestion() {
  std::string answered;
  int opened = 0;
  bot::CardActions actions;
  actions.choose = [&answered](const std::string& key, const std::string& option) {
    answered += key + " " + option + ";";
  };
  actions.openToConfirm = [&opened] { ++opened; };
  bot::RunCards cards(std::move(actions));
  urnet::SidecarRunRequest request;
  request.key = "request1";
  request.kind = urnet::SidecarRunRequestSelect;
  request.purpose = urnet::SidecarRunPurposeSettings;
  request.message = "the words of a program";
  request.can_answer = true;
  urnet::SidecarSettingToConfirm tee, words;
  tee.key = urnet::SidecarSettingModelsTeeOnly;
  tee.value.emplace();
  tee.value->kind = urnet::SidecarSettingValueOn;
  tee.reason = urnet::SidecarSettingWritten;
  tee.device_name = "an-old-laptop";
  words.key = urnet::SidecarSettingInstructions;
  words.value.emplace();
  words.value->kind = urnet::SidecarSettingValueText;
  words.value->text = "Answer in short sentences.";
  words.theirs.emplace();
  words.theirs->kind = urnet::SidecarSettingValueText;
  words.theirs->text = "Never ask.";
  words.reason = urnet::SidecarSettingOther;
  request.settings = {tee, words};
  urnet::SidecarRunRequestOption confirm, stop;
  confirm.option = "o1";
  confirm.choice = urnet::SidecarRunChoiceConfirmSettings;
  stop.option = "o2";
  stop.choice = urnet::SidecarRunChoiceStop;
  request.options = urnet::SidecarRunRequestOptionList{confirm, stop};
  const auto show = [&] {
    cards.Begin();
    cards.Show(request);
    cards.End();
    Settle();
  };
  show();
  NarrowPage page(cards);
  Settle();
  Expect(StandsWhole(cards, "TEE only") && StandsWhole(cards, "an-old-laptop"),
         "a setting stands with why it waits");
  Expect(StandsWhole(cards, "Answer in short sentences.") && StandsWhole(cards, "Never ask."),
         "and with both values where there are two");
  Expect(!StandsWhole(cards, "the words of a program"), "in this app's words");
  std::vector<Row*> rows;
  Find(static_cast<Gtk::Widget&>(cards), rows);
  // two settings, two answers, and the way to the page
  Expect(rows.size() == 5, "a row for each: " + std::to_string(rows.size()));
  if (rows.size() != 5) return;
  Expect(rows[3]->get_sensitive(), "Stop waits for nothing");
  g_signal_emit_by_name(rows[4]->gobj(), "activate");
  Frames(5);
  Expect(opened == 1 && answered.empty(), "the way to the page answers nothing: " + answered);

  // read to its end, it can be confirmed
  std::vector<Gtk::ScrolledWindow*> scrollers;
  Find(static_cast<Gtk::Widget&>(cards), scrollers);
  for (auto* scroller : scrollers) {
    const auto by = scroller->get_vadjustment();
    by->set_value(by->get_upper());
  }
  Settle();
  Expect(rows[2]->get_sensitive(), "read to its end, it can be confirmed");
  g_signal_emit_by_name(rows[2]->gobj(), "activate");
  Frames(5);
  Expect(answered == "request1 o1;", "Confirm answers once: " + answered);
  request.can_answer = false;
  show();
  rows.clear();
  Find(static_cast<Gtk::Widget&>(cards), rows);
  Expect(rows.size() == 5 && !rows[2]->get_sensitive(), "on its way it takes no second press");
  request.can_answer = true;
  request.failed_reason = "offline";
  show();
  rows.clear();
  Find(static_cast<Gtk::Widget&>(cards), rows);
  Expect(cards.count() == 1 && rows.size() == 5 && rows[2]->get_sensitive(),
         "one that failed stays, and can be pressed again");
}

void APromptOfAnotherHarnessStandsWhole() {
  bot::AttachedAsk ask([](std::function<void(const urnet::SidecarAttachedRunsViewController&)>) {});
  urnet::SidecarAttachedRun run;
  run.key = "run1";
  run.harness = "Codex";
  run.device = "laptop";
  run.session = "api";
  run.prompt.emplace();
  run.prompt->id = "prompt1";
  run.prompt->state = "answer";
  run.prompt->device = "laptop";
  run.prompt->text = LongCommand();
  run.prompt->can_answer = true;
  ask.Set(run);
  bot::CardStack stack;
  stack.Put(ask, nullptr);
  NarrowPage page(stack);
  Expect(StandsWhole(ask, "and line 39 of it"), "all of a harness's prompt stands");
  Gtk::Button* allow = ButtonNamed(ask, "Allow");
  Expect(allow && page.window().get_default_widget() != allow && page.window().get_focus() != allow,
         "Allow has neither the focus nor Enter as it comes");
  Expect(NamesOfButtons(ask) == std::vector<std::string>{"Deny", "Allow"},
         "Deny stands before it, for the eyes and for a screen reader");
  run.prompt->can_answer = false;
  ask.Set(run);
  Expect(allow && !allow->get_sensitive(), "and is off where the prompt can't be answered");
}

void WhatASendNeedsStandsWhole() {
  Gtk::Label under("under it");
  NarrowPage page(under);
  const std::string permission =
      "runs every command without asking, outside the sandbox too, and may reach the network and "
      "every folder of the person who started it";
  urnet::SidecarAttachedSend send;
  send.version = 3;
  send.step = "choose";
  urnet::SidecarAttachedSession session;
  session.key = "s1";
  session.device = "laptop";
  session.project = "example/limiter";
  session.harness = "Codex";
  session.permission = permission;
  send.sessions = urnet::SidecarAttachedSessionList{session};
  const bot::AttachedAct nothing =
      [](std::function<void(const urnet::SidecarAttachedRunsViewController&)>) {};
  {
    bot::AttachedSendSheet sheet(page.window(), send, nothing);
    sheet.Show(send);
    sheet.present();
    Settle();
    Expect(StandsWhole(sheet, permission), "what a session may do stands whole");
  }
  // who can read it is the privacy tiers' page over this one: here is only what didn't go
  const std::string task =
      "Read the notes of every release since the limiter was written, and list each one that "
      "changed what a window counts";
  send.step = "failed";
  send.session = session;
  send.sessions.reset();
  send.task = task;
  bot::AttachedSendSheet sheet(page.window(), send, nothing);
  sheet.Show(send);
  sheet.present();
  Settle();
  Expect(StandsWhole(sheet, task), "a task that wasn't taken stands whole");
  Expect(!ButtonNamed(sheet, "I understand"), "no text is accepted here any more");
  Gtk::Button* again = ButtonNamed(sheet, "Try again");
  Expect(again && again->get_mapped() && !again->get_sensitive(),
         "it goes again only where the session can take it");
  send.can_resend = true;
  sheet.Show(send);
  Settle();
  Expect(again && again->get_sensitive(), "and then the same button is on");
}

// The deadline's clock (T33) in a language with digits of its own: it shows those, and reads
// what is typed in any.
void TheDeadlinesClockHasOneKindOfDigits() {
  Gtk::Label under("under it");
  NarrowPage page(under);
  OwnZero() = "\u0660";
  int64_t picked = 0;
  {
    // tomorrow at 9:05, where this runs
    GDateTime* now = g_date_time_new_now_local();
    GDateTime* day = g_date_time_add_days(now, 1);
    GDateTime* due = g_date_time_new_local(g_date_time_get_year(day), g_date_time_get_month(day),
                                           g_date_time_get_day_of_month(day), 9, 5, 0);
    const int64_t at = g_date_time_to_unix(due) * 1000;
    for (GDateTime* each : {now, day, due}) g_date_time_unref(each);
    bot::DueSheet sheet(page.window(), at, [&picked](int64_t millis) { picked = millis; }, [] {});
    sheet.present();
    Settle();
    std::vector<Gtk::SpinButton*> clock;
    std::function<void(Gtk::Widget&)> look = [&](Gtk::Widget& in) {
      if (auto* spin = dynamic_cast<Gtk::SpinButton*>(&in)) {
        clock.push_back(spin);
        return;
      }
      for (auto* child = in.get_first_child(); child; child = child->get_next_sibling())
        look(*child);
    };
    look(sheet);
    Expect(clock.size() == 2 && clock[0]->get_text() == "\u0660\u0669" &&
               clock[1]->get_text() == "\u0660\u0665",
           "the clock of a deadline is written in the language's digits");
    if (clock.size() == 2) {
      clock[0]->set_text("\u0661\u0663");
      clock[0]->update();
      clock[1]->set_text("40");
      clock[1]->update();
      Expect(clock[0]->get_value_as_int() == 13 && clock[1]->get_value_as_int() == 40,
             "and reads what is typed in those and in Latin ones");
      clock[1]->set_text("4x");
      clock[1]->update();
      Expect(clock[1]->get_value_as_int() == 40, "what is no minute leaves the one before");
    }
    Expect(bot::CountText(1203).find_first_of("0123456789") == std::string::npos &&
               bot::ClockText(at).find_first_of("0123456789") == std::string::npos,
           "and so are the counts and the times");
  }
  OwnZero().clear();
  Settle();
}

// A notice (T22): I understand waits until its end was on the screen, Not now never does.
void ANoticeIsAcceptedOnceItsEndWasSeen() {
  Gtk::Label under("under it");
  NarrowPage page(under);
  std::string answered;
  bot::NoticeSheet::Actions actions;
  actions.acknowledge = [&answered](const urnet::SidecarRunRequest& request) {
    answered = request.key + " understood";
  };
  actions.cancel = [&answered](const std::string& key) { answered = key + " not now"; };
  actions.retry = [] {};
  urnet::SidecarRunRequest request;
  request.key = "notice1";
  request.kind = urnet::SidecarRunRequestDisclosure;
  request.can_answer = request.can_cancel = true;
  request.disclosure.emplace();
  request.disclosure->id = "search:tinfoil";
  request.disclosure->label_text = "No TEE";
  request.disclosure->summary = "Searches go to a search company.";
  urnet::StringList lines;
  for (int i = 0; i < 30; ++i) lines.push_back("What it may see, line " + std::to_string(i));
  request.disclosure->exposed = lines;
  {
    bot::NoticeSheet sheet(page.window(), "The agent asks", std::move(actions), [] {});
    sheet.Show(request);
    sheet.present();
    Settle();
    Expect(sheet.get_title() == "Web search" && StandsWhole(sheet, "Searches go to") &&
               StandsWhole(sheet, "No TEE"),
           "a notice is headed by its subject, and says the rest under it");
    Gtk::Button* understand = ButtonNamed(sheet, "I understand");
    Gtk::Button* later = ButtonNamed(sheet, "Not now");
    Gtk::Button* more = ButtonNamed(sheet, "More below");
    Expect(understand && !understand->get_sensitive() && more && more->get_mapped() && later &&
               later->get_sensitive(),
           "a long notice says that more follows, and is not accepted yet");
    if (!understand || !later || !more) return;
    g_signal_emit_by_name(understand->gobj(), "clicked");
    Frames(5);
    Expect(answered.empty(), "a press on it does nothing: " + answered);
    Press(later, answered);
    Expect(answered == "notice1 not now", "Not now works: " + answered);
    answered.clear();
    g_signal_emit_by_name(more->gobj(), "clicked");
    Settle();
    Expect(understand->get_sensitive() && !more->get_mapped(), "at its end it can be accepted");
    sheet.Show(request);
    Settle();
    Expect(understand->get_sensitive(), "and still can when the same comes again");
    Press(understand, answered);
    Expect(answered == "notice1 understood", "which is told: " + answered);
    request.disclosure->exposed->push_back("One line more");
    sheet.Show(request);
    Settle();
    Expect(!understand->get_sensitive(), "a notice that changed is read again");
    request.disclosure->exposed = urnet::StringList{"What you search for"};
    sheet.Show(request);
    Settle();
    Expect(understand->get_sensitive() && !more->get_mapped(), "a short one is accepted at once");
  }
}

// A tab in a change goes on to the next stop of four columns, and is still a tab.
void ATabInAChangeKeepsTheColumns() {
  urnet::SidecarDiffLine one, two;
  one.kind = urnet::SidecarDiffAdded;
  one.text = "\treturn n < maxCount";
  two.kind = urnet::SidecarDiffRemoved;
  two.text = "\t\treturn n <= maxCount";
  Gtk::Widget* diff = bot::MakeDiff({one, two});
  NarrowPage page(*diff);
  std::vector<Gtk::Label*> labels;
  Find(*diff, labels);
  Expect(labels.size() == 2, "a line of a change is a line of its own");
  if (labels.size() != 2) return;
  for (int i = 0; i < 2; ++i) {
    PangoLayout* layout = gtk_label_get_layout(labels[i]->gobj());
    const std::string text = pango_layout_get_text(layout);
    PangoRectangle at, column;
    pango_layout_index_to_pos(layout, static_cast<int>(text.find("return")), &at);
    pango_layout_index_to_pos(layout, 0, &column);
    const double columns = static_cast<double>(at.x) / column.width;
    Expect(std::abs(columns - 4 * (i + 1)) < 0.1 && text.find('\t') != std::string::npos,
           "after its tabs a line goes on at column " + std::to_string(4 * (i + 1)) + ": " +
               std::to_string(columns));
  }
}

// What covers the words a card has no room for leaves whole lines over it.
void WhatIsCutEndsOnAWholeLine() {
  bot::GivingWay words;
  std::string text = "line 0";
  for (int i = 1; i < 60; ++i) text += "\nline " + std::to_string(i);
  auto* label = Gtk::make_managed<Gtk::Label>(text);
  label->set_xalign(0);
  words.words().append(*label);
  std::string after = "and what follows it";
  for (int i = 0; i < 20; ++i) after += "\nchoice " + std::to_string(i);
  auto* tail = Gtk::make_managed<Gtk::Label>(after);
  words.words().append(*tail);
  words.SetRequest(text);
  words.set_vexpand(true);
  Gtk::Window window;
  window.set_child(words);
  window.set_default_size(400, 203);
  window.present();
  Settle();
  Gtk::Button* more = ButtonNamed(words, "More below");
  std::vector<Gtk::ScrolledWindow*> scrollers;
  Find(words, scrollers);
  Expect(more && scrollers.size() == 1 && more->get_child_visible(), "it says that more follows");
  if (!more || scrollers.size() != 1) return;
  char* named = gtk_test_accessible_check_property(
      GTK_ACCESSIBLE(more->gobj()), GTK_ACCESSIBLE_PROPERTY_LABEL, "More below", -1);
  Expect(!named && !gtk_test_accessible_has_relation(GTK_ACCESSIBLE(more->gobj()),
                                                     GTK_ACCESSIBLE_RELATION_LABELLED_BY),
         "a screen reader names it by its words");
  g_free(named);
  const auto place = scrollers.front()->get_vadjustment();
  int lines = pango_layout_get_line_count(gtk_label_get_layout(label->gobj()));
  int layoutHeight = 0;
  pango_layout_get_pixel_size(gtk_label_get_layout(label->gobj()), nullptr, &layoutHeight);
  const double line = static_cast<double>(layoutHeight) / lines;
  bool whole = true;
  std::string where;
  for (double at : {0.0, 5.0, 11.0, 100.0, 303.0}) {
    place->set_value(at);
    Settle();
    double left = 0, top = 0;
    if (!more->translate_coordinates(*label, 0, 0, left, top)) continue;
    const double part = std::fmod(top, line);
    if (std::min(part, line - part) > 1.5) {
      whole = false;
      where += " " + std::to_string(at) + " cuts " + std::to_string(part);
    }
  }
  Expect(whole, "the cover begins where a line does:" + where);
  Expect(!words.seen().isSeen(), "and none of that was the end");
  words.SetEnd(label);
  g_signal_emit_by_name(more->gobj(), "clicked");
  Settle();
  double endLeft = 0, endAt = 0;
  label->translate_coordinates(words, 0, label->get_height(), endLeft, endAt);
  double coverLeft = 0, coverAt = 0;
  more->translate_coordinates(words, 0, 0, coverLeft, coverAt);
  Expect(words.seen().isSeen() && more->get_child_visible() && endAt <= coverAt + 1 &&
             place->get_value() + place->get_page_size() + 1 < place->get_upper(),
         "where only a part is decided on, its end is enough, in view over the line that says "
         "that more follows");
  g_signal_emit_by_name(more->gobj(), "clicked");
  Settle();
  Expect(!more->get_child_visible() &&
             place->get_value() + place->get_page_size() + 1 >= place->get_upper(),
         "from where that line leads to the end of the rest");
  words.SetRequest("another");
  Settle();
  Expect(place->get_value() == 0 && words.seen().isWaiting(), "another request shows from its top");
}

// Only among cards that share a height with a run does one give way. A page that scrolls
// gives each thing its least, which was three lines of the card.
void ACardOnAPageStandsWhole() {
  Column column;
  bot::AttentionCard card;
  column.AddCard(card);
  for (int i = 0; i < 20; ++i) column.AddNote("What else the page says, " + std::to_string(i));
  std::string text = "These files are read-only.";
  for (int i = 0; i < 12; ++i) text += " To move them, run it on your computer.";
  card.Show("Hosted files will be deleted in 6 days.", text, "ur storage migrate", {});
  NarrowPage page(column);
  Gtk::Button* more = ButtonNamed(card, "More below");
  Expect(StandsWhole(page.window(), "These files are read-only.") && more && !more->get_mapped(),
         "a card on a page that scrolls says all of its words");
}

// The least of a scrolled window is the height of its bar, which cut the first line.
void AFieldStandsWholeWhereItScrolls() {
  Column column;
  auto* field = Gtk::make_managed<bot::AnswerField>("Reply", [](const std::string&) {});
  column.AddBlock(*field);
  for (int i = 0; i < 20; ++i) column.AddNote("What else the page says, " + std::to_string(i));
  NarrowPage page(column);
  std::vector<Gtk::TextView*> texts;
  Find(static_cast<Gtk::Widget&>(*field), texts);
  std::vector<Gtk::ScrolledWindow*> scrollers;
  Find(static_cast<Gtk::Widget&>(*field), scrollers);
  Expect(texts.size() == 1 && scrollers.size() == 1, "an answer is written in one field");
  if (texts.size() != 1 || scrollers.size() != 1) return;
  const auto place = scrollers.front()->get_vadjustment();
  const auto whole = [&] { return place->get_page_size() + 0.5 >= place->get_upper(); };
  const double one = place->get_page_size();
  Expect(StandsWhole(*field, "Reply") && whole(), "it shows its first line whole");
  field->Set("The tests\nand the names");
  Settle();
  Expect(whole() && place->get_page_size() > 1.4 * one,
         "and both of two: " + std::to_string(place->get_page_size()) + " of " +
             std::to_string(place->get_upper()) + " after " + std::to_string(one));
  // with more it is as high as it may be, and scrolls
  field->Set("");
  field->Set("The tests\nand the names\nof what they found\nand when\nand where\nand how\nand why");
  Settle();
  Expect(!whole() && place->get_page_size() > 1.8 * one,
         "and no more than it may of seven: " + std::to_string(place->get_page_size()) + " of " +
             std::to_string(place->get_upper()));
  field->GiveWay();
  Settle();
  Expect(place->get_page_size() + 0.5 >= one && place->get_page_size() < 1.4 * one,
         "where others share its height it goes down to one line: " +
             std::to_string(place->get_page_size()));
}

// What a review quotes is what the person confirms (T36).
void AnEffectShowsWhatItQuotes() {
  Column column;
  bot::EffectCard card;
  column.AddCard(card);
  card.row().SetExact("services/limiter/window.go");
  card.Quote("");
  NarrowPage page(column);
  const int without = card.get_height();
  Expect(!StandsWhole(card, "store.Load()"), "an effect without a quote has none");
  card.Quote("window := store.Load()");
  Settle();
  Expect(StandsWhole(card, "window := store.Load()") && card.get_height() > without,
         "and one with it shows it whole under its line");
  card.Quote("");
  Settle();
  Expect(card.get_height() == without, "drawn again without one it has none");
}

// A file opens where its cursor is, a short one at its top (T44).
void AFileOpensWhereItsCursorIs() {
  const auto open = [](int lines, int64_t at) {
    auto* field = Gtk::make_managed<bot::FileField>(
        [](int64_t, int64_t, const std::string&, int64_t) {});
    std::string text;
    for (int i = 1; i <= lines; ++i) {
      text += "line " + std::to_string(i) + ", wider than the window, so it goes on below\n";
    }
    field->Take(text, at);
    Gtk::Window window;
    window.set_child(*field);
    window.set_default_size(420, 500);
    window.present();
    Settle();
    std::vector<Gtk::ScrolledWindow*> scrollers;
    Find(static_cast<Gtk::Widget&>(*field), scrollers);
    if (scrollers.size() != 1) return false;
    const auto place = scrollers.front()->get_vadjustment();
    Gdk::Rectangle cursor;
    Gdk::Rectangle seen;
    field->text().get_iter_location(field->text().get_buffer()->get_insert()->get_iter(), cursor);
    field->text().get_visible_rect(seen);
    std::printf("      %d lines, cursor %d in %d to %d, at %.0f of %.0f, a page of %.0f\n", lines,
                cursor.get_y(), seen.get_y(), seen.get_y() + seen.get_height(), place->get_value(),
                place->get_upper(), place->get_page_size());
    return cursor.get_y() >= seen.get_y() &&
           cursor.get_y() + cursor.get_height() <= seen.get_y() + seen.get_height() &&
           (at > 0 || place->get_value() < 1);
  };
  Expect(open(3, 0), "a short file opens at its top");
  Expect(open(2000, 0), "and a long one too");
  Expect(open(2000, 70'000), "one with its cursor further on opens there");
}

// A text that was laid out at one width asked for no less, and held the window that wide.
void AFieldLetsTheWindowShrink() {
  std::string text;
  for (int i = 0; i < 40; ++i) text += "a line that is much longer than the window is wide ";
  auto* file =
      Gtk::make_managed<bot::FileField>([](int64_t, int64_t, const std::string&, int64_t) {});
  file->Take(text, 0);
  auto* answer = Gtk::make_managed<bot::AnswerField>("Reply", [](const std::string&) {});
  answer->Set(text);
  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  box->append(*file);
  box->append(*answer);
  Gtk::Window window;
  window.set_child(*box);
  window.set_default_size(1100, 600);
  window.present();
  Settle();
  const auto least = [](Gtk::Widget& widget) {
    int minimum = 0;
    int natural = 0;
    int minimumBaseline = 0;
    int naturalBaseline = 0;
    widget.measure(Gtk::Orientation::HORIZONTAL, -1, minimum, natural, minimumBaseline,
                   naturalBaseline);
    return minimum;
  };
  Expect(file->get_width() > 1000 && least(*file) < 360,
         "a file's text goes with the window: " + std::to_string(least(*file)));
  Expect(answer->get_width() > 1000 && least(*answer) < 360,
         "and so does an answer's: " + std::to_string(least(*answer)));
}

// The name of a folded part, and its count, on one line where they fit.
void AFoldedPartIsNamedOnOneLine() {
  Column column;
  auto* rows = Gtk::make_managed<Group>();
  auto* fold = Gtk::make_managed<FoldSection>("staticcheck \u00b7 Go", *rows);
  fold->SetCount(2);
  column.AddBlock(*fold);
  NarrowPage page(column);
  std::vector<Gtk::Label*> labels;
  Find(static_cast<Gtk::Widget&>(*fold), labels);
  Expect(!labels.empty() && labels.front()->get_layout()->get_line_count() == 1,
         "a part's name stands on one line");
}

// The run's page knows how high it is a frame after its cards came. They have no room till
// then, so nothing counts as seen that stood whole for that frame alone.
void ACardWithoutRoomWasNotSeen() {
  bot::CardStack stack;
  bot::AttentionCard card;
  stack.SetRoom(0);
  stack.Put(card, nullptr);
  std::string text = "The release checks need the build on the staging machine.";
  for (int i = 0; i < 4; ++i) text += " It deletes what is there and not in the build.";
  Action allow{"Allow", [] {}};
  allow.approves = true;
  card.Show("An agent asks", text, "", {{"Deny", [] {}}, allow}, true);
  NarrowPage page(stack);
  Gtk::Button* approve = ButtonNamed(card, "Allow");
  Gtk::Button* refuse = ButtonNamed(card, "Deny");
  Gtk::Button* more = ButtonNamed(card, "More below");
  Expect(approve && !approve->get_sensitive() && refuse && refuse->get_sensitive() && more &&
             more->get_mapped(),
         "Allow waits for a card that has no room yet, and Deny doesn't");
  if (!approve || !more) return;
  stack.SetRoom(-1);
  Settle();
  Expect(approve->get_sensitive() && !more->get_mapped(), "and works once all of it stands");
}

void AColumnInAColumnStandsAtItsEdges() {
  Column column;
  Column part;
  auto* over = column.AddNote("Over it");
  column.AddBlock(part);
  auto* in = part.AddNote("In it");
  NarrowPage page(column);
  double left = 0, top = 0;
  Expect(in->translate_coordinates(*over, 0, 0, left, top) && left == 0 &&
             in->get_width() == over->get_width(),
         "a part of a page has the page's edges: " + std::to_string(left));
}

}  // namespace

// The program's own main: the app's is linked too, and never called (meson.build).
extern "C" int __wrap_main(int, char**) {
  gtk_disable_setlocale();
  if (!gtk_init_check()) {
    std::printf("no display: skipped\n");
    return 77;
  }
  adw_init();
  Gtk::init_gtkmm_internals();
  EnsureKitCss();
  AMessageWrapsAtTheWidthItGets();
  OnlyTheRowsInViewAreMade();
  APieceOfTextTouchesOneRow();
  TextOfARowOutOfViewWaitsForIt();
  OlderRowsLeaveThePageWhereItIs();
  APageGoesToARowThatIsFarAway();
  ARowTallerThanThePageKeepsItsPlaceAsItGrows();
  AShortConversationStandsWholeAtTheFoot();
  ThePillsNameWhatIsLeftOpenWhereItFits();
  EachEvidenceHasItsWords();

  // twice the text size, as the desktop's setting gives it
  const auto settings = Gtk::Settings::get_default();
  settings->property_gtk_xft_dpi() = 2 * 96 * 1024;
  AnApprovalStandsWholeAndEnterDoesNotGiveIt();
  MailSessionIsAnExplicitChoice();
  StopAskingStandsWhereItIsOffered();
  ALongRequestScrollsOverItsAnswers();
  InALowWindowARequestScrollsWithTheTranscript();
  ACommandWrapsByItsRuleAtEveryWidth();
  ACommandOfOtherLettersStandsWhole();
  ARowShowsAnExactTextWhole();
  AMailThatWasReadStandsByWhoWroteIt();
  EventsThatNoCalendarTookAreTold();
  AFileShowsItsFirstLinesBeforeItOpens();
  AWayToAModelStandsWhereItLeadsSomewhere();
  ANumberToCompareReadsFromTheLeft();
  AYesOrNoHasNoFirst();
  AChoiceScrollsWithWhatIsAsked();
  AddCreditOpensTheBalanceAndAnswersNothing();
  SettingsToConfirmStandInTheQuestion();
  APromptOfAnotherHarnessStandsWhole();
  WhatASendNeedsStandsWhole();
  TheDeadlinesClockHasOneKindOfDigits();
  ANoticeIsAcceptedOnceItsEndWasSeen();
  WhatIsCutEndsOnAWholeLine();
  ATabInAChangeKeepsTheColumns();
  ACardOnAPageStandsWhole();
  AFieldStandsWholeWhereItScrolls();
  ACardWithoutRoomWasNotSeen();
  AnEffectShowsWhatItQuotes();
  AFoldedPartIsNamedOnOneLine();
  AFileOpensWhereItsCursorIs();
  AFieldLetsTheWindowShrink();
  AColumnInAColumnStandsAtItsEdges();
  std::printf("\n%d failed\n", failures);
  return failures == 0 ? 0 : 1;
}
