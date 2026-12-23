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

#include "sidecar/Area.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/Navigation.hpp"

namespace urnw::sidecar {

// A page's blocks from top to bottom. It puts the space between them, by what they
// are (KitRules.hpp GapBefore), and leaves none for a hidden one.
class Column : public Gtk::Box {
 public:
  Column();

  Gtk::Label* AddTitle(const Glib::ustring& title);
  // a section's name with an action beside it
  void AddTitle(Gtk::Widget& line) { Add(Block::Title, line); }
  Group* AddGroup();
  Gtk::Label* AddNote(const Glib::ustring& text);
  void AddCard(Gtk::Widget& card) { Add(Block::Card, card); }
  void AddBlock(Gtk::Widget& block) { Add(Block::Other, block); }
  void Clear();

 private:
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

class Screen : public Gtk::Box {
 public:
  Screen(const ScreenContext& context, const Glib::ustring& title);
  ~Screen() override;

  Screen(const Screen&) = delete;
  Screen& operator=(const Screen&) = delete;

  // ---- the shell's ----
  // Whether Back leads anywhere: not beside the list it was opened from.
  void SetCanGoBack(bool can) { back_->set_visible(can); }
  // On a section's first screen: the screen open beside it or over it, whose row it
  // marks.
  virtual void OnDetail(const std::optional<Route>& detail) { (void)detail; }

 protected:
  const ScreenContext& context() const { return context_; }
  const Route& route() const { return context_.route; }

  // ---- its parts ----
  Column& column() { return column_; }
  void SetTitle(const Glib::ustring& title);
  // null for none
  void SetBarAction(Gtk::Widget* action);
  void SetMenu(const std::vector<Action>& actions);
  // the page's one primary, or a pair with it
  void SetFoot(Gtk::Widget* foot);
  // A body that scrolls itself, a WindowedList, in the column's place.
  void SetBody(Gtk::Widget& body);
  // It reads nothing of the sidecar, so it shows without one.
  void ShowsWithoutSidecar();

  // ---- its data ----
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

 private:
  struct HeldBase {
    virtual ~HeldBase() = default;
    virtual void Attach(const Attached& attached) = 0;
    virtual void SetShown(bool shown) = 0;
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
      if (attached.sidecar) {
        holder.Open([attached, open = open] { return open(*attached.sidecar, *attached.api); });
      } else {
        holder.Close();
      }
    }
    void SetShown(bool shown) override { holder.SetShown(shown); }

    const Opener open;
    ControllerHolder<Controller, Snapshot> holder;
  };

  void ShowHostState();
  // what helps where there is no sidecar, by its id
  void ActOnHost(const std::string& action);

  const ScreenContext context_;
  Gtk::Box bar_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* back_ = nullptr;
  Gtk::Label title_;
  Gtk::Box actionSlot_;
  Gtk::Box menuSlot_;
  Gtk::Label hostLine_;
  Gtk::Stack body_;
  Column column_;
  ReadBox page_;
  Gtk::Box foot_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box footSlot_{Gtk::Orientation::VERTICAL, 0};
  bool needsSidecar_ = true;
  std::vector<std::unique_ptr<HeldBase>> held_;
  std::vector<sigc::connection> connections_;
};

}  // namespace urnw::sidecar
