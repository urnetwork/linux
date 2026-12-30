// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/SkillsScreen.hpp"

#include <map>
#include <mutex>
#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/programs/LibraryRead.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"
#include "sidecar/bot/programs/SkillParts.hpp"
#include "sidecar/settings/Settings.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarSkillsViewController;

}  // namespace

struct SkillsScreen::Told {
  std::mutex lock;
  Opened opened;
};

SkillsScreen::Opened SkillsScreen::OpenedBy(const Route& route) {
  if (route.screen == "T57") return {Opened::Kind::Import, route.argument};
  if (const auto name = After(route.argument, "skill/")) return {Opened::Kind::Skill, *name};
  if (const auto link = After(route.argument, "link/")) return {Opened::Kind::Link, *link};
  if (const auto name = After(route.argument, "copy/")) return {Opened::Kind::Copy, *name};
  if (const auto name = After(route.argument, "copy-featured/"))
    return {Opened::Kind::FeaturedCopy, *name};
  return {};
}

urnet::SidecarSkillGetViewController SkillsScreen::OpenGet(const urnet::Sidecar& sidecar,
                                                           const urnet::Api& api,
                                                           const Opened& opened) {
  switch (opened.kind) {
    case Opened::Kind::Skill:
      return sidecar.openSkillGetViewController(api, opened.name);
    case Opened::Kind::Link:
      return sidecar.openSkillLinkViewController(api, opened.name);
    case Opened::Kind::Copy:
    case Opened::Kind::FeaturedCopy:
      return sidecar.openSkillCopyViewController(api, opened.name,
                                                 opened.kind == Opened::Kind::FeaturedCopy);
    case Opened::Kind::Import:
    case Opened::Kind::None:
      break;
  }
  return {};
}

SkillsScreen::SkillsScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("skills_featured", "Featured skills"), std::move(link)),
      told_(std::make_shared<Told>()),
      categories_([] { return Gtk::make_managed<KeyedGroup>(); }),
      skill_(inner(), request(),
             {[this](std::function<void(const SkillGetPage::Controller&)> act) {
                if (get_) get_->Act(std::move(act));
              },
              [this](const std::string& name) { OpenPage({Opened::Kind::Import, name}); }}),
      item_(*this, inner(), request(),
            {[this](std::function<void(const SkillImportPage::Controller&)> act) {
               if (import_) import_->Act(std::move(act));
             },
             [this](const std::string& name) { OpenPage({Opened::Kind::Copy, name}); },
             [this](const std::string& agent) {
               link_->Ask([agent](BotLink::Run& run) { run.ShowAgent(agent); });
               // the last thing done: it may take this page away
               this->context().follow(Section::Bot, {});
             },
             [this] { ClosePage(); }}) {
  for (Column* part : {&mine_, &release_, &library_}) {
    part->set_margin(0);
    part->SetUnder(0);
  }
  // the person's own stand first, whatever the release's own read says
  mineTitle_ = column().AddTitle(T_("skills_mine", "Your imports"));
  mine_.AddCard(imports_);
  importsRead_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  column().AddBlock(importsRead_);
  intro_ = release_.AddNote(
      T_("skills_intro",
         "Ready-made skills for your agents, each set up in its own enclave in one tap"));
  search_ = MakeSearch(T_("skills_search", "Search skills"), [this](const std::string& query) {
    Act([query](const Controller& c) { c.setSearch(query); });
  });
  release_.AddBlock(*search_);
  none_ = release_.AddNote({});
  release_.AddBlock(categories_);
  release_.AddNote(T_("skills_folder",
                      "Chosen for this release, each pinned to a version we reviewed"));
  library_.AddTitle(T_("skill_library_from", "From SkillHub, not read by URnetwork"));
  library_.AddCard(libraryRead_);
  library_.set_visible(false);
  release_.AddTitle(library_);
  libraryRead_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  column().AddBlock(read_);
  feet_.append(skill_.foot());
  feet_.append(item_.foot());
  feet_.set_visible(false);
  SetFoot(&feet_);
  skill_.SetVisible(false);
  item_.SetVisible(false);

  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openSkillsViewController(api);
  });
  const auto opened = [told = told_] {
    std::scoped_lock lock(told->lock);
    return told->opened;
  };
  get_ = &Hold<urnet::SidecarSkillGetViewController, urnet::SidecarSkillGetSnapshot>(
      [opened](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return OpenGet(sidecar, api, opened());
      },
      [this](const urnet::SidecarSkillGetSnapshot* snapshot) {
        if (opened_.kind == Opened::Kind::None || imports()) return;
        skill_.Draw(snapshot);
        DrawParts();
      });
  import_ = &Hold<urnet::SidecarSkillImportViewController, urnet::SidecarSkillImportSnapshot>(
      [opened](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        const Opened now = opened();
        return now.kind == Opened::Kind::Import ? sidecar.openSkillImportViewController(api, now.name)
                                                : urnet::SidecarSkillImportViewController();
      },
      [this](const urnet::SidecarSkillImportSnapshot* snapshot) {
        if (!imports()) return;
        item_.Draw(snapshot);
        if (imports()) DrawParts();  // it may have closed itself
      });
  DrawParts();
  OpenPage(OpenedBy(route()));
}

// ---- what is open ------------------------------------------------------------------------------

void SkillsScreen::OpenPage(const Opened& opened) {
  if (opened.kind == Opened::Kind::None || opened == opened_) return;
  opened_ = opened;
  {
    std::scoped_lock lock(told_->lock);
    told_->opened = opened;
  }
  const Attached& attached = context().host.attached();
  skill_.SetVisible(!imports());
  item_.SetVisible(imports());
  if (imports()) {
    get_->Close();
    skill_.Enter();
    item_.Enter(opened.name);
    if (attached.sidecar) {
      import_->Open([attached, name = opened.name] {
        return attached.sidecar->openSkillImportViewController(*attached.api, name);
      });
    }
  } else {
    import_->Close();
    item_.Leave();
    skill_.Enter();
    if (attached.sidecar) {
      get_->Open([attached, opened] { return OpenGet(*attached.sidecar, *attached.api, opened); });
    }
  }
  DrawParts();
}

void SkillsScreen::ClosePage() {
  opened_ = {};
  {
    std::scoped_lock lock(told_->lock);
    told_->opened = {};
  }
  get_->Close();
  import_->Close();
  skill_.Enter();
  item_.Leave();
  CloseInner();
  DrawParts();
}

void SkillsScreen::DrawParts() {
  const bool open = opened_.kind != Opened::Kind::None;
  if (open) {
    const bool steps = imports() ? item_.steps() : skill_.steps();
    OpenInner(opened_.name + (steps ? " step" : ""), imports() ? item_.title() : skill_.title(),
              [this, steps] {
                if (!steps) {
                  ClosePage();
                } else if (imports()) {
                  item_.Back();
                } else {
                  skill_.Back();
                }
              });
  }
  SetFootRequest(!open ? std::string() : imports() ? item_.request() : skill_.request());
  const std::string parts = !open ? "list" : imports() ? "import " + item_.menuKey() : "skill";
  if (std::exchange(parts_, parts) != parts) {
    SetMenu(open && imports() ? item_.menu() : std::vector<Action>{});
    SetBarAction(open ? nullptr
                      : MakeButton(ButtonKind::Text,
                                   {T_("skills_link", "Import from a link"),
                                    [this] { OpenPage({Opened::Kind::Link, ""}); }}));
  }
  skill_.foot().set_visible(open && !imports() && skill_.hasFoot());
  item_.foot().set_visible(open && imports() && item_.hasFoot());
  feet_.set_visible(skill_.foot().get_visible() || item_.foot().get_visible());
}

// The row whose page is open says so.
void SkillsScreen::OnInner() { DrawList(); }

void SkillsScreen::OnRequestSeen() {
  if (opened_.kind == Opened::Kind::None) return;
  if (imports()) {
    item_.DrawFoot();
  } else {
    skill_.DrawFoot();
  }
}

// ---- the list ----------------------------------------------------------------------------------

void SkillsScreen::Draw(const urnet::SidecarSkillsSnapshot* snapshot) {
  shown_ = snapshot ? std::optional<urnet::SidecarSkillsSnapshot>(*snapshot) : std::nullopt;
  read_.Show(ReadViewFor(
      snapshot, ReadWords{T_("skills_none", "No featured skills in this release"),
                          T_("load_failed", "Couldn't load. Check your connection and try again.")}));
  DrawList();
}

void SkillsScreen::DrawList() {
  static const urnet::SidecarSkillsSnapshot kNone;
  const auto& shown = shown_ ? *shown_ : kNone;
  const auto& imports = ValuesOf(shown.imports);
  const bool unread = shown.imports_read && shown.imports_read->can_retry;
  mineTitle_->set_visible(!imports.empty() || unread);
  importsRead_.set_visible(!imports.empty() || unread);
  if (shown.imports_read) {
    importsRead_.Show(ReadViewOf(*shown.imports_read,
                                 ReadWords{"", T_("skills_imports_failed",
                                                  "Couldn’t load your imports.")}));
  }
  std::vector<std::string> keys;
  for (const auto& item : imports) keys.push_back(item.key);
  imports_.Show(keys, [&](Row& row, size_t index) {
    const auto& item = imports[index];
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetTitle(Shown(item.name));
    row.SetNote(JoinFacts(
        {item.warning ? T_("skills_withdrawn", "Removed from Featured skills") : "",
         item.has_update ? T_("skills_update_available", "Update available") : "",
         std::string(T_("skills_spent", "Spent this month")) + " " +
             MoneyText(item.spent_nano_usd, Money::Balance)}));
    ShowPhase(row, item);
    row.SetSelected(opened_ == Opened{Opened::Kind::Import, item.key});
    row.OnPress([this, key = item.key] { OpenPage({Opened::Kind::Import, key}); });
  });

  // who has some already knows what they are
  intro_->set_visible(imports.empty());
  none_->set_visible(shown_ && shown.match_count == 0);
  // where SkillHub's stand under it, it speaks of its own alone
  none_->set_text(shown.match_count != 0 ? std::string()
                  : ShowsLibrary(shown.library_read)
                      ? Format(T_("skills_none_found", "No featured skill matches “{}”."),
                               Within(shown.search))
                      : Format(T_("search_none_found", "Nothing matches “{}”."),
                               Within(shown.search)));
  std::vector<RowSections::Section> sections;
  std::map<std::string, urnet::SidecarSkill> held;
  for (const auto& category : ValuesOf(shown.categories)) {
    RowSections::Section section{category.name, CategoryWords(category.name), false, {}};
    for (const auto& skill : ValuesOf(category.skills)) {
      section.keys.push_back(skill.key);
      held[skill.key] = skill;
    }
    sections.push_back(std::move(section));
  }
  categories_.Show(std::move(sections),
                   opened_.kind == Opened::Kind::Skill ? opened_.name : std::string(),
                   [this, held](Row& row, const std::string& key) {
                     if (const auto each = held.find(key); each != held.end())
                       DrawSkill(row, each->second);
                   });
  DrawLibrary();
}

void SkillsScreen::DrawSkill(Row& row, const urnet::SidecarSkill& skill) {
  row.ShowWhole();
  row.SetNoteLines(-1);
  row.SetTitle(Shown(skill.name));
  row.SetNote(Shown(skill.summary));
  if (skill.has_update) {
    row.SetChip(T_("skills_update_available", "Update available"), Tone::Info);
  } else {
    // 0 is no price to tell, not one of nothing
    row.SetGo(skill.is_imported ? std::string(T_("programs_imported", "Imported"))
              : skill.price_per_hour_nano_usd == 0 ? std::string()
                                                   : PerHourText(skill.price_per_hour_nano_usd));
  }
  row.OnPress([this, key = skill.key] { OpenPage({Opened::Kind::Skill, key}); });
}

// Its rows open no page, and nothing in them is a link: all of a skill's words are its
// author's.
void SkillsScreen::DrawLibrary() {
  const bool shows = shown_ && ShowsLibrary(shown_->library_read);
  library_.set_visible(shows);
  if (!shows) return;
  const auto& skills = ValuesOf(shown_->library_skills);
  std::vector<std::string> keys;
  std::string unsaved;
  for (const auto& skill : skills) {
    keys.push_back(skill.key);
    if (unsaved.empty())
      unsaved = settings::SkillLibraryErrorWords(skill.error_id, skill.error_text);
  }
  libraryRows_.Show(keys, [&](Row& row, size_t index) { DrawLibrarySkill(row, skills[index]); });
  const ReadWords words{
      Format(T_("search_none_found", "Nothing matches “{}”."), Within(shown_->search)),
      T_("skill_library_alone_unread", "The skill library couldn’t be read.")};
  const auto& read = *shown_->library_read;
  libraryRead_.Show(OfThisSearch(ReadViewOf(read, words), read));
  if (std::exchange(libraryHeard_, unsaved) != unsaved) Announce(library_, unsaved);
}

void SkillsScreen::DrawLibrarySkill(Row& row, const urnet::SidecarLibrarySkill& skill) {
  row.ShowWhole();
  row.SetNoteLines(-1);
  row.SetTitle(Shown(skill.name));
  row.SetNote(JoinLines({Shown(skill.description),
                         JoinFacts({Shown(skill.repository), Shown(skill.license)})}));
  row.SetCaution(settings::SkillLibraryErrorWords(skill.error_id, skill.error_text));
  if (skill.is_owned) {
    row.SetValue(T_("skill_library_owned", "Yours"));
  } else {
    row.SetAction({T_("skills_get", "Get"),
                   [this, key = skill.key] {
                     Act([key](const Controller& c) { c.copyLibrarySkill(key); });
                   },
                   false, !skill.getting});
  }
  row.SetBusy(skill.getting);
}

#ifdef UR_DEVELOPER_SHELL
void SkillsScreen::ShowSample(const urnet::SidecarSkillsSnapshot& list,
                              const std::optional<urnet::SidecarSkillGetSnapshot>& skill,
                              const std::optional<urnet::SidecarSkillImportSnapshot>& import) {
  if (skill) {
    OpenPage(skill->skill ? Opened{Opened::Kind::Skill, skill->skill->key}
                          : Opened{Opened::Kind::Link, skill->link});
  }
  if (import && import->import) OpenPage({Opened::Kind::Import, import->import->key});
  BotScreen::ShowSample(list);
  if (skill) skill_.Draw(&*skill);
  if (import) {
    urnet::SidecarSkillImportSnapshot under = *import;
    if (under.act != urnet::SidecarSkillActUpdate) under.act.clear();
    item_.Draw(&under);
    // a sheet opens over a window that is there
    signal_map().connect([this, sample = *import] {
      Glib::signal_idle().connect_once([this, sample, alive = alive()] {
        if (!alive.expired()) item_.Draw(&sample);
      });
    });
  }
  DrawParts();
}
#endif

}  // namespace urnw::sidecar::bot
