// The frame of every sidecar screen: a bar with Back, the title, at most one
// action and one menu; one scrolling column at a readable width; and a foot where
// the page's one primary stays in view. A screen fills the column from the kit
// and gives its words; it writes no spacing.
//
//   class StorageScreen : public Screen {
//    public:
//     explicit StorageScreen(const ScreenContext& context)
//         : Screen(context, T_("account_storage", "Storage")) {
//       Hold<urnet::SidecarStorageViewController, urnet::SidecarStorageSnapshot>(
//           [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
//             return sidecar.openStorageViewController(api);
//           },
//           [this](const auto* snapshot) { Draw(snapshot); });
//     }
//   };
//
// Hold ties a controller to the screen: open while there is a sidecar, stopped
// while the screen is out of sight, opened again for another sidecar, closed with
// the screen. Where there is no sidecar the screen shows one line in the content's
// place, why, and a button for what helps; a screen adds none of that.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtkmm.h>

#include "sidecar/AfterPaint.hpp"
#include "sidecar/Area.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/InSight.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/Navigation.hpp"
#include "sidecar/SeenToEnd.hpp"

namespace urnw::sidecar {

class MessageCard;
class UnlockCard;

// A page's blocks from top to bottom. It puts the space between them, by what they
// are (KitRules.hpp GapBefore), and leaves none for a hidden one.
class Column : public Gtk::Box {
 public:
  Column();

  // The space under its last block. With none in sight there is none.
  void SetUnder(int margin);
  Gtk::Label* AddTitle(const Glib::ustring& title);
  // a section's name with an action beside it
  void AddTitle(Gtk::Widget& line) { Add(Block::Title, line); }
  Group* AddGroup();
  Gtk::Label* AddNote(const Glib::ustring& text);
  void AddCard(Gtk::Widget& card) { Add(Block::Card, card); }
  void AddBlock(Gtk::Widget& block) { Add(Block::Other, block); }
  void Clear();

 private:
  int under_ = 24;
  void Add(Block block, Gtk::Widget& widget);
  void Space();

  std::vector<std::pair<Block, Gtk::Widget*>> blocks_;
};

// The person's time zone, for a controller that groups by day.
struct Zone {
  std::string name;
  int offsetSeconds = 0;
};
Zone LocalZone();

// A page's name in its bar.
void SetAsPageName(Gtk::Label& title);

class Screen : public Gtk::Box {
 public:
  Screen(const ScreenContext& context, const Glib::ustring& title);
  ~Screen() override;

  Screen(const Screen&) = delete;
  Screen& operator=(const Screen&) = delete;

  // ---- the shell's ----
  // Whether Back leads anywhere: not beside the list it was opened from.
  void SetCanGoBack(bool can);
  // Told after each SetCanGoBack: beside its list a page leaves out what the list offers.
  virtual void OnCanGoBack(bool can) { (void)can; }
  // Back, where a page of the screen's own is open over its first: asks to close it
  // and answers true. False where Back is the shell's.
  bool GoBack();
  // On a section's first screen: the screen open beside it or over it, whose row it
  // marks.
  virtual void OnDetail(const std::optional<Route>& detail) { (void)detail; }
  // The same, by the way there: the page the list opened, then each opened over it.
  virtual void OnOpened(const std::vector<Route>& screens) {
    OnDetail(screens.empty() ? std::nullopt : std::optional<Route>(screens.back()));
  }

 protected:
  const ScreenContext& context() const { return context_; }
  const Route& route() const { return context_.route; }

  // ---- its parts ----
  Column& column() { return column_; }
  void SetTitle(const Glib::ustring& title);
  // What stands in the title's place, where the page's name is a control. Null for the
  // title, which names the page for a screen reader either way.
  void SetTitleWidget(Gtk::Widget* widget);
  // null for none
  void SetBarAction(Gtk::Widget* action);
  void SetMenu(const std::vector<Action>& actions);
  // the page's one primary, or a pair with it
  void SetFoot(Gtk::Widget* foot);
  // What the open page warns of, the first or the one that OpenInner opened. While some
  // of that page is out of sight it also stands over the foot, in three lines at most, so
  // nobody presses the primary without a sign of it. "" for none.
  void SetFootWarning(const Glib::ustring& text);
  // What the person decides on, by all that the page says of it: the page that OpenInner
  // opened, or the first one without it. What `approves` it waits until its end was on
  // screen, and where more follows a press over the last lines leads there. Another one
  // starts again, at its top. "" where nothing asks.
  void SetFootRequest(const std::string& request);
  // Where the request ends before the page does: what stands from `after` on is the
  // page's own, such as the ids for support, and nobody has to read it to decide.
  void SetFootRequestEnd(Gtk::Widget& after) { afterRequest_ = &after; }
  const SeenToEnd& request() const { return request_; }
  // Whether it was seen changed.
  virtual void OnRequestSeen() {}
  // A body that scrolls itself, a WindowedList, in the column's place.
  void SetBody(Gtk::Widget& body);
  // The column or such a body, on a screen that has both. Null for the column.
  void ShowBody(Gtk::Widget* body);
  // A page of the screen's own over its first: a row's detail, which the same
  // controller holds. `back` asks for its end, and the snapshot that follows calls
  // CloseInner. The foot is the screen's, for either page. `page` is one that scrolls
  // itself, a WindowedList; without one it is the column `inner()`.
  // It stands beside the first where there is room for both, and over it where there
  // isn't. `key` is of what it shows: another one's page starts at its top. The rows
  // that open one mark theirs, by openKey(), and OnInner draws them again.
  Column& inner() { return inner_; }
  void OpenInner(const std::string& key, const Glib::ustring& title, std::function<void()> back,
                 Gtk::Widget* page = nullptr);
  // The same for a screen of its own, such as the editor beside a list of errors: it keeps
  // its bar and its foot, and this one's stay with the list. `back` is asked for its end as
  // for a page. CloseInner lets it go.
  void OpenBeside(const std::string& key, const Glib::ustring& name, Screen& page,
                  std::function<void()> back);
  // Whether the open page stands beside the first, and not over it.
  bool isInnerBeside() const { return form_ == ListAndDetail::Form::Beside; }
  void CloseInner();
  // For pages named after an address: where that is too long for the bar, its end stays,
  // which says whose it is.
  void KeepTitleEnd() { innerTitle_.set_ellipsize(Pango::EllipsizeMode::START); }
  // Whether the opened page's name wraps, where it is a sentence that a person decides by.
  void ShowTitleWhole(bool whole);
  const std::string& openKey() const { return innerKey_; }
  virtual void OnInner() {}
  // For a page that goes in steps: Back asks for the one before. Null on the first, where
  // Back is the shell's.
  void SetStepBack(std::function<void()> back);
  // Another step starts at the top of the page.
  void ShowTop();
  // Whether what it shows has acts that ask for this computer's password: while no window
  // can, the banner that sets it up stands at the top. Each such act starts with
  // CanAskPassword().
  void AsksPassword(bool asks);
  // False where the dialog came in the act's place.
  bool CanAskPassword() const;
  // Whether an act came back because no window could ask, where that isn't known before
  // it: the dialog comes once for each such answer, and the banner stays with it.
  void PasswordRefused(bool refused);
  // It reads nothing of the sidecar, so it shows without one.
  void ShowsWithoutSidecar();
  // All it shows is the network's: on a computer that isn't in the network yet, why and
  // the way in take the content's place. Over any other page they stand as a card.
  void ShowsNetwork() { SetOutside(OutsideForm::InPlace); }
  // The page is such a way in itself, so nothing of it stands over the page.
  void LeadsIntoNetwork() { SetOutside(OutsideForm::Unsaid); }

  // ---- its data ----
  // A preview's page has none: what a controller would say, or that there is none to be had,
  // would replace the sample.
  void HoldNothing() {
    for (const auto& held : held_) held->Close();
  }
  // `open` gets the sidecar and the signed-in member's Api. `draw` gets each
  // snapshot, or null where there is no controller to be had. The sdk's types are
  // complete in the screen's own source (urnetwork_sdk.hpp). `beforeStart` runs on
  // the worker each time the screen comes into sight, as for LocalZone().
  template <typename Controller, typename Snapshot>
  ControllerHolder<Controller, Snapshot>& Hold(
      std::function<Controller(const urnet::Sidecar&, const urnet::Api&)> open,
      std::function<void(const Snapshot*)> draw,
      std::function<void(const Controller&)> beforeStart = {}) {
    auto held = std::make_unique<Held<Controller, Snapshot>>(
        context_.host.loops(), std::move(open), std::move(draw), std::move(beforeStart));
    ControllerHolder<Controller, Snapshot>& holder = held->holder;
    held->SetShown(get_mapped());
    held->Attach(context_.host.attached());
    held_.push_back(std::move(held));
    return holder;
  }
  // One that needs the person's sign-in alone, so it opens whether or not a sidecar is
  // attached and stays open as one comes or goes. With ShowsWithoutSidecar(). A sign-in
  // that changes closes every screen (Host::SetSignIn).
  template <typename Controller, typename Snapshot>
  ControllerHolder<Controller, Snapshot>& HoldByApi(
      std::function<Controller(const urnet::Api&)> open, std::function<void(const Snapshot*)> draw,
      std::function<void(const Controller&)> beforeStart = {}) {
    ControllerHolder<Controller, Snapshot>& holder = Hold<Controller, Snapshot>(
        {}, std::move(draw), std::move(beforeStart));
    holder.Open(WithApi(context_.host.api(), std::move(open)));
    return holder;
  }
  // On the sidecar while one is attached, and else on the person's sign-in alone, by
  // `without`: the controller is another one as a sidecar comes or goes, of the same kind.
  // With ShowsWithoutSidecar().
  template <typename Controller, typename Snapshot>
  ControllerHolder<Controller, Snapshot>& HoldWithOrWithout(
      std::function<Controller(const urnet::Sidecar&, const urnet::Api&)> open,
      std::function<Controller(const urnet::Api&)> without,
      std::function<void(const Snapshot*)> draw,
      std::function<void(const Controller&)> beforeStart = {}) {
    auto held = std::make_unique<Held<Controller, Snapshot>>(
        context_.host.loops(), std::move(open), std::move(draw), std::move(beforeStart));
    held->without = WithApi(context_.host.api(), std::move(without));
    ControllerHolder<Controller, Snapshot>& holder = held->holder;
    held->SetShown(get_mapped());
    held->Attach(context_.host.attached());
    held_.push_back(std::move(held));
    return holder;
  }
  // The same on `ur daemon` itself, for what is there only while no sidecar is attached.
  template <typename Controller, typename Snapshot>
  ControllerHolder<Controller, Snapshot>& HoldByDaemon(
      std::function<Controller(const urnet::SidecarDaemon&)> open,
      std::function<void(const Snapshot*)> draw,
      std::function<void(const Controller&)> beforeStart = {}) {
    ControllerHolder<Controller, Snapshot>& holder = Hold<Controller, Snapshot>(
        {}, std::move(draw), std::move(beforeStart));
    holder.Open([with = context_.host.daemon(), open = std::move(open)] {
      Controller made;
      with([&](const urnet::SidecarDaemon& daemon) { made = open(daemon); });
      return made;
    });
    return holder;
  }

 private:
  // Read the current sign-in on each worker call. Keeping the return type
  // dependent lets this header use the forward declaration of urnet::Api.
  template <typename Api, typename Controller>
  static std::function<Controller()> WithApi(std::function<Api()> api,
                                            std::function<Controller(const Api&)> open) {
    return [api = std::move(api), open = std::move(open)] {
      const Api now = api();
      return now ? open(now) : Controller();
    };
  }

  struct HeldBase {
    virtual ~HeldBase() = default;
    virtual void Attach(const Attached& attached) = 0;
    virtual void SetShown(bool shown) = 0;
    virtual void Close() = 0;
  };
  template <typename Controller, typename Snapshot>
  struct Held : HeldBase {
    using Opener = std::function<Controller(const urnet::Sidecar&, const urnet::Api&)>;

    Held(const Loops& loops, Opener opener, std::function<void(const Snapshot*)> draw,
         std::function<void(const Controller&)> beforeStart)
        : open(std::move(opener)),
          holder(loops, [draw = std::move(draw)](const std::shared_ptr<const Snapshot>& snapshot) {
            draw(snapshot.get());
          }, std::move(beforeStart)) {}
    void Attach(const Attached& attached) override {
      if (!open) return;  // HoldByApi's and HoldByDaemon's
      if (attached.sidecar) {
        holder.Open([attached, open = open] { return open(*attached.sidecar, *attached.api); });
      } else if (without) {
        holder.Open(without);
      } else {
        holder.Close();
      }
    }
    void SetShown(bool shown) override { holder.SetShown(shown); }
    void Close() override { holder.Close(); }

    const Opener open;
    std::function<Controller()> without;  // HoldWithOrWithout's
    ControllerHolder<Controller, Snapshot> holder;
  };

  static Gtk::ScrolledWindow* MakeScroller(Column& column);
  void MakeBar(Gtk::Box& bar, Gtk::Button*& back, Gtk::Label& title);
  void MoveParts(Gtk::Box& bar, Gtk::Box& side);
  void ShowPanes();
  // A page of the screen's own: its words, what scrolls them, and "More below".
  struct ReadPage {
    Column& words;
    Gtk::ScrolledWindow* scroller = nullptr;
    Gtk::Overlay* cover = nullptr;
    Gtk::Button* more = nullptr;
  };
  void MakePage(ReadPage& page);
  // the one that is asked about: the open page, and without one the first
  const ReadPage& ReadNow() const { return closeInner_ && !beside_ ? open_ : first_; }
  void MeasureAfterLayout();
  void Measure();
  double RequestEnd(const ReadPage& page) const;
  void OnForm(ListAndDetail::Form form);
  void SetListBeside(bool beside);
  void ShowHostState();
  // the card that opens this computer's keys, made where they are first locked
  void ShowUnlock(bool shown);
  // what helps where there is no sidecar, by its id
  void ActOnHost(const std::string& action);

  const ScreenContext context_;
  // the open page has these, and with none open the first
  Gtk::Box actionSlot_;
  Gtk::Box menuSlot_;
  Gtk::Box foot_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box footSlot_{Gtk::Orientation::VERTICAL, 0};
  sigc::connection footShown_;
  Gtk::Label footWarning_;
  Gtk::Box passwordSlot_{Gtk::Orientation::VERTICAL, 0};
  bool passwordRefused_ = false;
  SeenToEnd request_;
  std::string asked_;
  Gtk::Box list_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box bar_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* back_ = nullptr;
  Gtk::Label title_;
  MessageCard* hostCard_ = nullptr;  // over content, what stands in the way of all of it
  Gtk::Box unlockSlot_{Gtk::Orientation::VERTICAL, 0};
  UnlockCard* unlock_ = nullptr;  // in there once the keys were locked
  Gtk::Widget* titleWidget_ = nullptr;
  Gtk::Stack body_;
  Column column_;
  ReadBox page_;
  Gtk::Box detail_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box innerBar_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* innerBack_ = nullptr;
  Gtk::Label innerTitle_;
  Gtk::Stack innerBody_;
  Column inner_;
  ReadPage first_{column_};
  ReadPage open_{inner_};  // made once a page was opened
  AfterPaint measuring_;
  Gtk::Widget* afterRequest_ = nullptr;  // on it, or null: the request is all of it
  ListAndDetail panes_{list_, detail_};
  ListAndDetail::Form form_ = ListAndDetail::Form::List;
  std::function<void()> closeInner_;  // while the inner page is open
  Screen* beside_ = nullptr;          // that page, where it is a screen of its own
  bool isListBeside_ = false;         // this one is such a page, and its list is in sight
  std::function<void()> stepBack_;
  std::string innerKey_;
  GtkWidget* openedFrom_ = nullptr;  // what had the focus then, held weakly
  bool canGoBack_ = false;
  bool needsSidecar_ = true;
  // where it says that this computer isn't in the network yet
  enum class OutsideForm { Card, InPlace, Unsaid };
  void SetOutside(OutsideForm outside);
  OutsideForm outside_ = OutsideForm::Card;
  std::vector<std::unique_ptr<HeldBase>> held_;
  InSight inSight_{*this, [this](bool shown) {
                     for (const auto& held : held_) held->SetShown(shown);
                   }};
  std::vector<sigc::connection> connections_;
};

}  // namespace urnw::sidecar
