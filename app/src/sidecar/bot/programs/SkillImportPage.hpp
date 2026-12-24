// A skill that was imported (T57): where it stands, what it spent and may reach, and what
// can be done with it, each act reviewed on a sheet first; and its update (T58) in its
// place, whole before it is agreed to. It is drawn into the column of the page that holds
// it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/programs/FormParts.hpp"
#include "sidecar/bot/programs/ReviewPanel.hpp"

namespace urnw::sidecar::bot {

// Stop, retry, a pull request, a higher limit, keep or remove: all it does, then the one
// button. Cancel stands beside it and has the focus.
class SkillActSheet : public LiveSheet {
 public:
  struct Acts {
    std::function<void(const std::string& usd)> limit;
    std::function<void()> review;
    std::function<void(int64_t version, const std::string& key, bool accepted)> accept;
    std::function<void(int64_t version)> confirm;
    std::function<void()> done;
  };
  SkillActSheet(Gtk::Widget& over, const std::string& act, Acts acts, std::function<void()> left);
  void Show(const urnet::SidecarSkillImportSnapshot& snapshot);
  const std::string& act() const { return act_; }

 private:
  void DrawTerms(const urnet::SidecarSkillTerms& terms);

  const std::string act_;
  Gtk::Label* line_ = nullptr;
  FormField* limit_ = nullptr;
  Gtk::Widget* loading_ = nullptr;
  Column terms_;
  std::string shown_;
  ReviewAsks asks_;
  Gtk::Label* result_ = nullptr;
  ReviewFoot foot_;
  Gtk::Button* cancel_ = nullptr;
  Foot done_;
  Gtk::Box feet_{Gtk::Orientation::HORIZONTAL, 8};
};

class SkillImportPage {
 public:
  using Controller = urnet::SidecarSkillImportViewController;
  using Snapshot = urnet::SidecarSkillImportSnapshot;
  struct Acts {
    std::function<void(std::function<void(const Controller&)>)> act;
    std::function<void(const std::string& name)> change;  // a copy whose values can change
    std::function<void(const std::string& agent)> talk;
    std::function<void()> removed;
  };

  // `read` is of the page around it, which is told what request() says.
  SkillImportPage(Gtk::Widget& over, Column& into, const SeenToEnd& read, Acts acts);

  // Another import, by its name.
  void Enter(const std::string& name);
  void Leave();
  void Draw(const Snapshot* snapshot);
  void SetVisible(bool visible);

  std::string title() const;
  // Whether Back closes the update, by Back(), and doesn't leave.
  bool steps() const { return updating_; }
  void Back();
  std::vector<Action> menu();
  std::string menuKey() const;
  // What Update agrees to. "" while no update is shown, and once it was made.
  std::string request() const;
  Gtk::Widget& foot() { return feet_; }
  void DrawFoot();
  bool hasFoot() const { return hasFoot_; }

 private:
  const urnet::SidecarSkillImport* item() const;
  void Ask(const std::string& act, const std::string& key = {});
  void DrawItem();
  void DrawUpdate();
  void DrawFiles(const urnet::SidecarSkillUpdate& update);
  void DrawSheets();

  Gtk::Widget& over_;
  const Acts acts_;
  std::string name_;
  std::optional<Snapshot> shown_;
  bool updating_ = false;
  bool left_ = false;  // it was removed, and that was said

  Column content_;
  ReadBox read_{content_, 6};
  Column item_;
  std::string itemShown_;
  Gtk::Label* talkFailed_ = nullptr;

  Column update_;
  ReviewAsks asks_;
  Column terms_;
  std::string termsShown_;
  Gtk::Widget* loading_ = nullptr;
  MessageCard message_;

  std::unique_ptr<LiveSheet> log_;
  std::unique_ptr<SkillActSheet> sheet_;
  std::unique_ptr<DiffSheet> file_;
  std::string fileShown_;

  ReviewFoot foot_;
  Foot other_;
  Gtk::Box feet_{Gtk::Orientation::VERTICAL, 8};
  bool hasFoot_ = false;
};

}  // namespace urnw::sidecar::bot
