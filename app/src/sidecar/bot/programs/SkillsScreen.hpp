// The release's skills, what a search finds beside them in SkillHub's library, and the
// person's own imports (T54), and over or beside them the one that is open: a skill to get
// (T55), one from a link or a copy (T56), or an import with its update (T57, T58). GTK main
// loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/programs/SkillGetPage.hpp"
#include "sidecar/bot/programs/SkillImportPage.hpp"

namespace urnw::sidecar::bot {

class SkillsScreen final
    : public BotScreen<urnet::SidecarSkillsViewController, urnet::SidecarSkillsSnapshot> {
 public:
  // The routes of T55 to T57 name what opens over the list.
  SkillsScreen(const ScreenContext& context, BotLinkPtr link);

#ifdef UR_DEVELOPER_SHELL
  void ShowSample(const urnet::SidecarSkillsSnapshot& list,
                  const std::optional<urnet::SidecarSkillGetSnapshot>& skill = {},
                  const std::optional<urnet::SidecarSkillImportSnapshot>& import = {});
#endif

 protected:
  void Draw(const urnet::SidecarSkillsSnapshot* snapshot) override;
  void OnInner() override;
  void OnRequestSeen() override;

 private:
  // What is open, for the worker that opens its controller.
  struct Told;
  struct Opened {
    enum class Kind { None, Skill, Link, Copy, FeaturedCopy, Import };
    Kind kind = Kind::None;
    std::string name;  // the skill, the link, or the import
    bool operator==(const Opened& other) const {
      return kind == other.kind && name == other.name;
    }
  };
  using GetHolder =
      ControllerHolder<urnet::SidecarSkillGetViewController, urnet::SidecarSkillGetSnapshot>;
  using ImportHolder =
      ControllerHolder<urnet::SidecarSkillImportViewController, urnet::SidecarSkillImportSnapshot>;

  static Opened OpenedBy(const Route& route);
  static urnet::SidecarSkillGetViewController OpenGet(const urnet::Sidecar& sidecar,
                                                      const urnet::Api& api, const Opened& opened);
  void OpenPage(const Opened& opened);
  void ClosePage();
  bool imports() const { return opened_.kind == Opened::Kind::Import; }
  // The open page's title, bar and foot, and else the list's.
  void DrawParts();
  void DrawList();
  void DrawSkill(Row& row, const urnet::SidecarSkill& skill);
  // What the search finds in SkillHub's library on this device, under the release's.
  void DrawLibrary();
  void DrawLibrarySkill(Row& row, const urnet::SidecarLibrarySkill& skill);

  const std::shared_ptr<Told> told_;
  std::optional<urnet::SidecarSkillsSnapshot> shown_;
  Opened opened_;

  Gtk::Label* mineTitle_ = nullptr;
  Column mine_;
  KeyedGroup imports_;
  ReadBox importsRead_{mine_, 2};
  Column release_;
  ReadBox read_{release_, 6};
  Gtk::Label* intro_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  Gtk::Label* none_ = nullptr;
  RowSections categories_;
  Column library_;  // without a search it is out of sight
  KeyedGroup libraryRows_;
  ReadBox libraryRead_{libraryRows_, 3};
  std::string libraryHeard_;  // why the last Get copied nothing

  GetHolder* get_ = nullptr;
  ImportHolder* import_ = nullptr;
  SkillGetPage skill_;
  SkillImportPage item_;
  Gtk::Box feet_{Gtk::Orientation::VERTICAL, 0};
  std::string parts_ = "none yet";
};

}  // namespace urnw::sidecar::bot
