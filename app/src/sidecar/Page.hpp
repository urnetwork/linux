// A screen that draws one of the sdk's controllers, and what the pages of Account
// and Settings have in common: a list under a head, rows kept by key, what came of
// an act, and a foot. As Kit.hpp's: plain values in, no rule about the product.
//
//   class PairScreen : public ListScreen<urnet::SidecarStoragePairingViewController,
//                                        urnet::SidecarStoragePairingSnapshot,
//                                        urnet::SidecarStoragePairingRow> {
//    public:
//     explicit PairScreen(const ScreenContext& context);  // fills head(), then Open(...)
//    protected:
//     void Draw(const urnet::SidecarStoragePairingSnapshot* snapshot) override;
//   };
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Screen.hpp"
#include "sidecar/WindowedList.hpp"

namespace urnw::sidecar {

// ---- words ---------------------------------------------------------------------

// When a thing was: "9 min. ago", and its date once that is long past. "" for 0.
std::string AgoText(int64_t atMillis);
// "in 3 days".
std::string InDaysText(int64_t days);
// The day a thing ends or began. "" for 0.
std::string DayText(int64_t atMillis);
// A month of a year, 1 to 12, inside a sentence: "December 2025". "" for none.
std::string MonthText(int64_t year, int64_t month);

// The view of a controller's `read`, where the screen needs no words of its own for
// what it may not do or show. Null is no controller to be had.
ReadView UnavailableView(const ReadWords& words);
std::string UnavailableLine(const ReadWords& words);
std::string LockedLine();
// Why the person's storage can't be used now, by the id of a read's error or a review's
// problem; `device` is what its move waits for. "" for any other id.
std::string StorageLine(const std::string& id, const std::string& device = {});
// That `ur` on this computer is from before what a page or an act asks of it.
std::string OlderProgramLine();
// Why a read has nothing, by the id of its error, where every page says it alike.
std::string ReadErrorLine(const std::string& id, const std::string& device);
template <typename Read>
ReadView ReadViewOf(const Read& read, const ReadWords& words) {
  return ReadViewOf(read, words, UnavailableLine({}), LockedLine(),
                    ReadErrorLine(read.error_id, read.error_device_name));
}
template <typename Snapshot>
ReadView ReadViewFor(const Snapshot* snapshot, const ReadWords& words) {
  if (!snapshot || !snapshot->read) return UnavailableView(words);
  return ReadViewOf(*snapshot->read, words);
}

// The values of one of the sdk's lists, which are absent where they are empty.
template <typename T>
const std::vector<T>& ValuesOf(const std::optional<std::vector<T>>& list) {
  static const std::vector<T> none;
  return list ? *list : none;
}

// Only a large list has a search over it, which stays while something is searched.
template <typename List>
bool WantsSearch(const std::optional<List>& list, const std::string& query) {
  return !query.empty() || (list && KitSettings().mediumCount < list->total_count);
}

// ---- parts ---------------------------------------------------------------------

// A card whose rows are set again with each snapshot: the row of a key stays the
// same widget, so the focus and a switch's motion stay with it.
class KeyedGroup : public Group {
 public:
  // Rows for `keys`, in that order. `draw` sets all of the row at an index.
  // Without any the card is hidden.
  void Show(const std::vector<std::string>& keys,
            const std::function<void(Row& row, size_t index)>& draw);

 protected:
  // For a card whose rows are more than the kit's: `draw` gets what is made here.
  virtual Row* MakeRow() { return Gtk::make_managed<Row>(); }

 private:
  std::vector<std::pair<std::string, Row*>> rows_;
};

// One sentence on a card, with what may be done about it: what came of an act, or
// what can't be done now. Hidden without one.
class MessageCard : public Group {
 public:
  MessageCard();
  void Show(const Glib::ustring& text, const std::optional<Action>& action = {});

 private:
  Gtk::Box line_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Label text_;
  Gtk::Button* action_ = nullptr;
  std::function<void()> run_;
};

// Labels and values on a card, made again only when one changed. Hidden without any.
class FactsCard : public Group {
 public:
  using Facts = std::vector<std::pair<Glib::ustring, Glib::ustring>>;
  void Show(const Facts& facts);

 private:
  Facts shown_;
};

// The text of a page or a card that a snapshot sets, on a card of its own. Hidden
// without any. `code` is exact text: a command, or numbers to compare.
class TextCard : public Group {
 public:
  explicit TextCard(bool code = false) : code_(code) { set_visible(false); }
  void Show(const Glib::ustring& text);

 private:
  const bool code_;
  Glib::ustring shown_;
};

// The page's one primary, or a pair with it: the act that is less first. What stands in its
// way, or went wrong with it, stands over it.
struct FootButton {
  ButtonKind kind = ButtonKind::Primary;
  Action action;
  bool busy = false;
};
class Foot : public Gtk::Box {
 public:
  Foot();
  void Show(const std::vector<FootButton>& buttons, const Glib::ustring& why = {});
  // The filled one, or null.
  Gtk::Button* primary() const;

 private:
  struct Shown {
    Gtk::Button* button = nullptr;
    ButtonKind kind = ButtonKind::Primary;
    bool danger = false;
    std::function<void()> run;
  };
  Gtk::Label why_;
  Gtk::Box line_{Gtk::Orientation::HORIZONTAL, 8};
  std::vector<std::unique_ptr<Shown>> shown_;
};

// What a list's read shows in its head: nothing over rows that are current.
class HeadRead : public Gtk::Box {
 public:
  HeadRead();
  void Show(const ReadView& view, const std::optional<Action>& empty = {});
  void OnRetry(std::function<void()> retry) { box_.OnRetry(std::move(retry)); }

 private:
  Gtk::Box nothing_;
  ReadBox box_{nothing_, 3};
};

// ---- screens -------------------------------------------------------------------

// The pages of a controller's list, by either of the sdk's names for them.
template <typename Controller>
auto LoadOlder(const Controller& c, int) -> decltype(c.loadOlder()) {
  c.loadOlder();
}
template <typename Controller>
auto LoadOlder(const Controller& c, long) -> decltype(c.loadMore()) {
  c.loadMore();
}
template <typename Controller>
auto LoadNewer(const Controller& c, int) -> decltype(c.loadNewer()) {
  c.loadNewer();
}
template <typename Controller>
auto LoadNewer(const Controller& c, long) -> decltype(c.loadEarlier()) {
  c.loadEarlier();
}
// A list that is always read from its first row has none before it.
template <typename Controller>
void LoadNewer(const Controller&, ...) {}

template <typename Controller, typename Snapshot>
class ControllerScreen : public Screen {
 public:
  using Screen::Screen;

#ifdef UR_DEVELOPER_SHELL
  // Draws a snapshot written in a preview, with no controller behind it.
  void ShowSample(const Snapshot& sample) {
    HoldNothing();
    ShowsWithoutSidecar();
    Draw(&sample);
  }
#endif

 protected:
  using Opener = std::function<Controller(const urnet::Sidecar&, const urnet::Api&)>;

  // Each snapshot, or null where there is no controller to be had.
  virtual void Draw(const Snapshot* snapshot) = 0;

  // Once, when the screen's parts are made.
  void Open(Opener open, std::function<void(const Controller&)> beforeStart = {}) {
    holder_ = &Hold<Controller, Snapshot>(
        std::move(open), [this](const Snapshot* snapshot) { Draw(snapshot); },
        std::move(beforeStart));
  }
  // The same with the person's sign-in alone: the page shows without a sidecar.
  void OpenByApi(std::function<Controller(const urnet::Api&)> open,
                 std::function<void(const Controller&)> beforeStart = {}) {
    ShowsWithoutSidecar();
    holder_ = &HoldByApi<Controller, Snapshot>(
        std::move(open), [this](const Snapshot* snapshot) { Draw(snapshot); },
        std::move(beforeStart));
  }
  // On the sidecar where there is one, and else with the sign-in alone.
  void OpenWithOrWithout(Opener open, std::function<Controller(const urnet::Api&)> without) {
    ShowsWithoutSidecar();
    holder_ = &HoldWithOrWithout<Controller, Snapshot>(
        std::move(open), std::move(without), [this](const Snapshot* snapshot) { Draw(snapshot); });
  }
  // The same on `ur daemon` itself (Screen::HoldByDaemon).
  void OpenByDaemon(std::function<Controller(const urnet::SidecarDaemon&)> open,
                    std::function<void(const Controller&)> beforeStart = {}) {
    ShowsWithoutSidecar();
    holder_ = &HoldByDaemon<Controller, Snapshot>(
        std::move(open), [this](const Snapshot* snapshot) { Draw(snapshot); },
        std::move(beforeStart));
  }
  void Act(std::function<void(const Controller&)> action) {
    if (holder_) holder_->Act(std::move(action));
  }
  // The one that was drawn last, for what another controller's change draws again. Null
  // before the first, and in a preview.
  const Snapshot* lastSnapshot() const { return holder_ ? holder_->snapshot().get() : nullptr; }
  // For what answers later: expired once this screen is gone.
  std::weak_ptr<bool> alive() const { return alive_; }
  // Asks the controller for a value, which `then` gets on the main loop while this
  // screen is there.
  template <typename Value>
  void Ask(std::function<Value(const Controller&)> ask, std::function<void(const Value&)> then) {
    Act([ask = std::move(ask), then = std::move(then), main = context().host.loops().main,
         alive = alive()](const Controller& controller) {
      main([value = ask(controller), then, alive] {
        if (!alive.expired()) then(value);
      });
    });
  }
  // Rebuilt from each snapshot, and none without a button. `why` stands over them.
  void ShowFoot(const std::vector<FootButton>& buttons, const Glib::ustring& why = {}) {
    buttons_ = buttons;
    footWhy_ = why;
    DrawFoot();
    if (hasFoot_ == !buttons.empty()) return;
    hasFoot_ = !buttons.empty();
    SetFoot(hasFoot_ ? &foot_ : nullptr);
  }

  void OnRequestSeen() override { DrawFoot(); }

 private:
  // What approves waits until the request's end was on screen, and asks again when it
  // is pressed.
  void DrawFoot() {
    std::vector<FootButton> drawn = buttons_;
    for (FootButton& button : drawn) {
      if (!button.action.approves) continue;
      button.action.enabled = button.action.enabled && !this->request().isWaiting();
      button.action.run = [this, run = button.action.run] {
        if (this->request().isSeen()) run();
      };
    }
    foot_.Show(drawn, footWhy_);
  }

  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  Foot foot_;
  std::vector<FootButton> buttons_;
  Glib::ustring footWhy_;
  bool hasFoot_ = false;
  ControllerHolder<Controller, Snapshot>* holder_ = nullptr;
};

// A controller's windowed list under a head that scrolls with it, its rows on
// cards. The newest, or the first, row is at the top.
template <typename Controller, typename Snapshot, typename RowT>
class ListScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  ListScreen(const ScreenContext& context, const Glib::ustring& title)
      : ControllerScreen<Controller, Snapshot>(context, title),
        list_(ListWindow::Newest::Top, title) {
    head_.SetUnder(kGapBlock);
    list_.SetHead(head_);
    list_.onOlder = [this] { this->Act([](const Controller& c) { LoadOlder(c, 0); }); };
    list_.onNewer = [this] { this->Act([](const Controller& c) { LoadNewer(c, 0); }); };
    read_.OnRetry([this] { this->Act([](const Controller& c) { c.refresh(); }); });
    this->SetBody(list_);
  }

 protected:
  // The row whose page is open says so.
  void OnInner() override { list_.RedrawRows(); }
  // Over the rows: the screen adds its parts, and `read()` where its read shows.
  Column& head() { return head_; }
  HeadRead& read() { return read_; }
  WindowedList<RowT>& list() { return list_; }

  // The rows, and in their place what the read says.
  void ShowRows(const Snapshot* snapshot, const ReadWords& words,
                const std::optional<Action>& empty = {}) {
    list_.failed = words.failed;
    if (snapshot) list_.Show(*snapshot);
    read_.Show(ReadViewFor(snapshot, words), empty);
  }

 private:
  Column head_;
  HeadRead read_;
  WindowedList<RowT> list_;
};

// A factory for Areas::AddScreen.
template <typename Made>
std::function<Screen*(const ScreenContext&)> MakesScreen() {
  return [](const ScreenContext& context) -> Screen* { return Gtk::make_managed<Made>(context); };
}

#ifdef UR_DEVELOPER_SHELL
// A factory for Areas::AddPreview: `Made` with a snapshot written there.
template <typename Made, typename Snapshot>
std::function<Screen*(const ScreenContext&)> MakesSample(Snapshot sample) {
  return [sample = std::move(sample)](const ScreenContext& context) -> Screen* {
    auto* screen = Gtk::make_managed<Made>(context);
    screen->ShowSample(sample);
    return screen;
  };
}

// The read of a sample: its state, and whether it is old or can be asked again.
template <typename Read>
Read SampleRead(const std::string& state, const std::string& stale = "none",
                bool canRetry = false) {
  Read read;
  read.state = state;
  read.stale = stale;
  read.can_retry = canRetry;
  if (stale != "none") read.updated_at_millis = 1'766'000'000'000;
  return read;
}

// The list of a sample: every row at once.
template <typename List, typename Rows>
void SampleRows(std::optional<List>& list, std::optional<Rows>& held, Rows rows) {
  list = List{};
  list->reset = true;
  list->count = list->total_count = static_cast<int64_t>(rows.size());
  using Edits = std::decay_t<decltype(*list->edits)>;
  Edits edits(1);
  edits[0].added = static_cast<int64_t>(rows.size());
  list->edits = std::move(edits);
  held = std::move(rows);
}
#endif

}  // namespace urnw::sidecar
