// Compiled with the actual ConnectPage methods ConnectRowsRegression.py
// extracts: the contracts list and the session figures, over fake widgets that
// know whether they are still in their list and what is selected in them.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "KeyedReconcile.hpp"

namespace Glib {
using ustring = std::string;
}  // namespace Glib

namespace Gtk {
struct Widget {
  virtual ~Widget() = default;
};
struct Label : Widget {
  void set_text(const std::string& value) {
    if (value != text) selected = false;  // as GTK drops the selection of new text
    text = value;
  }
  void set_markup(const std::string& value) { text = value; }
  const std::string& get_text() const { return text; }
  void set_selectable(bool value) { selectable = value; }
  void set_can_focus(bool) {}
  void set_focus_on_click(bool) {}
  std::string text;
  bool selectable = false;
  bool selected = false;
};
struct Box : Widget {
  void append(Widget& child) { children.push_back(&child); }
  void remove(Widget& child) {
    children.erase(std::find(children.begin(), children.end(), &child));
  }
  void insert_child_at_start(Widget& child) { children.insert(children.begin(), &child); }
  void insert_child_after(Widget& child, Widget& sibling) {
    children.insert(std::find(children.begin(), children.end(), &sibling) + 1, &child);
  }
  void reorder_child_at_start(Widget& child) {
    remove(child);
    insert_child_at_start(child);
  }
  void reorder_child_after(Widget& child, Widget& sibling) {
    remove(child);
    insert_child_after(child, sibling);
  }
  std::vector<Widget*> children;
};
}  // namespace Gtk

namespace urnet {
struct ContractPeerRow {
  std::string ClientId;
  int64_t SendByteCount = 0;
  int64_t ReceiveByteCount = 0;
  int64_t LastActivityMillis = 0;
  bool Closing = false;
};
using ContractPeerRowList = std::vector<ContractPeerRow>;
struct BlockStats {
  int64_t AllowedCount = 0;
  int64_t BlockedCount = 0;
};
}  // namespace urnet

namespace kit {
struct PaneListRow {
  Gtk::Widget* root = nullptr;
  Gtk::Label* dot = nullptr;
  Gtk::Label* title = nullptr;
  Gtk::Label* meta = nullptr;
};
struct PaneKeyValueRow {
  Gtk::Widget* root = nullptr;
  Gtk::Label* key = nullptr;
  Gtk::Label* value = nullptr;
};
std::vector<std::unique_ptr<Gtk::Widget>> widgets;
int rowsBuilt = 0;
template <class T>
T* Make() {
  widgets.push_back(std::make_unique<T>());
  return static_cast<T*>(widgets.back().get());
}
PaneListRow MakePaneListRow(int) {
  ++rowsBuilt;
  return {Make<Gtk::Box>(), Make<Gtk::Label>(), Make<Gtk::Label>(), Make<Gtk::Label>()};
}
PaneKeyValueRow MakePaneKeyValueRow(const Glib::ustring& key, const Glib::ustring& value, int) {
  ++rowsBuilt;
  PaneKeyValueRow row{Make<Gtk::Box>(), Make<Gtk::Label>(), Make<Gtk::Label>()};
  row.key->set_text(key);
  row.value->set_text(value);
  return row;
}
void MarkDecorative(Gtk::Widget&) {}
void SetAccessibleLabel(Gtk::Widget&, const Glib::ustring&) {}
}  // namespace kit

namespace reconcile = urnw::reconcile;

constexpr int kListRowHeight = 36;
constexpr int kKeyValueRowHeight = 34;
constexpr int kDotGreen = 1;
constexpr int kDotFaint = 2;
const char* T_(const char*, const char* english) { return english; }
std::string DotMarkup(int, int color) { return std::to_string(color); }
std::string ShortId(const std::string& id) { return id.substr(0, 4); }
std::string FormatByteCountCompact(int64_t count) { return std::to_string(count); }
std::string FormatBitRate(int64_t rate) { return std::to_string(rate); }
std::string FormatCountCompact(int64_t count) { return std::to_string(count); }
void CapNatural(Gtk::Label*, int) {}
void RemoveAllChildren(Gtk::Box& box) { box.children.clear(); }
struct SentenceRow {
  Gtk::Widget* root;
};
SentenceRow MakeEmptySentenceRow(const char*, int) { return {kit::Make<Gtk::Box>()}; }

struct Stats {
  int64_t downBitsPerSecond = 0;
  int64_t upBitsPerSecond = 0;
  std::string connectionStatus = "CONNECTED";
};

class ConnectPage {
 public:
  struct ContractRowView {
    std::string clientId;
    kit::PaneListRow row;
  };
  ContractRowView BuildContractRow(const std::string& clientId);
  void UpdateContractRow(const ContractRowView& view, const urnet::ContractPeerRow& peer);
  void ApplyContractsList();
  void ApplySessionRows();
  bool ConnectedNow() const { return true; }

  Gtk::Box sessionHost;
  Gtk::Box contractsHost;
  Gtk::Box* sessionHost_ = &sessionHost;
  std::vector<kit::PaneKeyValueRow> sessionRows_;
  Gtk::Box* contractsHost_ = &contractsHost;
  std::vector<ContractRowView> contractRowViews_;
  bool contractRowViewsAdvanced_ = false;
  bool advanced_ = true;
  Stats stats_;
  std::optional<urnet::ContractPeerRowList> contractRows_;
  std::optional<urnet::BlockStats> blockStats_;
  std::optional<std::vector<int>> blockActions_;
  std::optional<std::vector<int>> exits_;
};

// @ACTUAL_METHODS@

int failures = 0;
void Expect(bool ok, const char* what) {
  if (ok) return;
  ++failures;
  std::printf("FAIL: %s\n", what);
}

// The label showing `text` among the widgets still in the list. A row's labels
// are made right after its root, so a root's place in `widgets` finds them.
Gtk::Label* Shown(const Gtk::Box& host, const std::string& text) {
  for (const Gtk::Widget* root : host.children) {
    for (size_t i = 0; i < kit::widgets.size(); ++i) {
      if (kit::widgets[i].get() != root) continue;
      for (size_t k = i + 1; k < kit::widgets.size() && k <= i + 3; ++k) {
        auto* label = dynamic_cast<Gtk::Label*>(kit::widgets[k].get());
        if (label != nullptr && label->get_text() == text) return label;
      }
    }
  }
  return nullptr;
}

int main() {
  ConnectPage page;
  page.contractRows_ = urnet::ContractPeerRowList{{"client-a", 1, 1, 1, false},
                                                  {"client-b", 1, 1, 1, false}};
  page.ApplyContractsList();
  Expect(page.contractsHost.children.size() == 2, "two contracts draw two rows");
  Gtk::Label* id = Shown(page.contractsHost, "client-a");
  Expect(id != nullptr && id->selectable, "Advanced shows the whole id, selectable");
  if (id != nullptr) id->selected = true;

  // a minute of traffic: the counts move, and the sdk's activity order swaps
  kit::rowsBuilt = 0;
  for (int second = 1; second <= 60; ++second) {
    for (auto& peer : *page.contractRows_) peer.SendByteCount += 1000;
    if (second % 10 == 0) std::swap((*page.contractRows_)[0], (*page.contractRows_)[1]);
    page.ApplyContractsList();
  }
  std::printf("contracts: %d rows built in 60 pushes\n", kit::rowsBuilt);
  Expect(kit::rowsBuilt == 0, "a push builds no row for a peer already listed");
  Gtk::Label* after = Shown(page.contractsHost, "client-a");
  Expect(after != nullptr && after == id && after->selected,
         "the id the user selected is still selected");
  Expect(Shown(page.contractsHost, "↑ 60001   ↓ 1") != nullptr, "the figures are the last push's");

  // a peer that joins is inserted where the feed lists it, and one that leaves goes
  page.contractRows_->insert(page.contractRows_->begin(), {"client-c", 5, 5, 1, false});
  page.ApplyContractsList();
  Expect(kit::rowsBuilt == 1 && page.contractsHost.children.size() == 3, "a new peer is one new row");
  page.contractRows_->pop_back();
  page.ApplyContractsList();
  Expect(kit::rowsBuilt == 1 && page.contractsHost.children.size() == 2, "a peer that left goes");
  page.advanced_ = false;
  page.ApplyContractsList();
  Expect(Shown(page.contractsHost, "clie") != nullptr && page.contractsHost.children.size() == 2,
         "the mode redraws the ids");
  page.contractRows_.reset();
  page.ApplyContractsList();
  Expect(page.contractsHost.children.size() == 1, "no contracts draw the one sentence");
  page.contractRows_ = urnet::ContractPeerRowList{{"client-a", 1, 1, 1, false}};
  page.ApplyContractsList();
  Expect(page.contractsHost.children.size() == 1 && Shown(page.contractsHost, "clie") != nullptr,
         "a contract takes the sentence's place");

  page.advanced_ = true;
  page.blockStats_ = urnet::BlockStats{1, 1};
  page.ApplySessionRows();
  const size_t figures = page.sessionHost.children.size();
  kit::rowsBuilt = 0;
  for (int second = 1; second <= 60; ++second) {
    page.stats_.downBitsPerSecond = second;
    page.ApplySessionRows();
    page.blockStats_->AllowedCount = 100 + second;
    page.ApplySessionRows();
  }
  std::printf("session figures: %d rows built in 120 pushes\n", kit::rowsBuilt);
  Expect(kit::rowsBuilt == 0, "a push builds no session row");
  Expect(page.sessionHost.children.size() == figures, "the rows are the same ones");
  Expect(Shown(page.sessionHost, "↓ 60") != nullptr && Shown(page.sessionHost, "160") != nullptr,
         "the figures are the last push's");
  // Normal mode has two rows fewer
  page.advanced_ = false;
  page.ApplySessionRows();
  Expect(page.sessionHost.children.size() == figures - 2, "the mode changes the rows");
  std::printf("%s\n", failures == 0 ? "ok" : "failed");
  return failures == 0 ? 0 : 1;
}
