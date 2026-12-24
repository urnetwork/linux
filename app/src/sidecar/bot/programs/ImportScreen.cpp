// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ImportScreen.hpp"

#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/programs/ProgramFile.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Snapshot = urnet::SidecarProgramImportSnapshot;
using Controller = urnet::SidecarProgramImportViewController;

// "Run $0.50 · Month $4.00"; a kind with no limit is left out.
std::string BudgetWords(const urnet::SidecarProgramBudget& budget) {
  const auto limit = [](const char* title, int64_t nanoUsd) {
    return nanoUsd == 0 ? std::string()
                        : std::string(title) + " " + MoneyText(nanoUsd, Money::Exact);
  };
  const std::string words = JoinFacts({limit(T_("bot_wait_holds_run", "Run"), budget.run_nano_usd),
                                       limit(T_("programs_day", "Day"), budget.day_nano_usd),
                                       limit(T_("programs_month", "Month"), budget.month_nano_usd)});
  return words.empty() ? std::string(T_("none", "None")) : words;
}

}  // namespace

ImportScreen::ImportScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("programs_import", "Import"), std::move(link)),
      skill_(column(), request(),
             {[this](std::function<void(const SkillGetPage::Controller&)> act) {
                if (pack_) pack_->Act(std::move(act));
              },
              [this](const std::string& name) {
                this->context().open(SkillImportRoute(name));
              }}),
      foot_({[this] { reader_->Act([](const Controller& c) { c.review(); }); },
             [this](int64_t version) {
               reader_->Act([version](const Controller& c) { c.add(version); });
             }},
            &request()) {
  notice_ = column().AddNote(
      T_("programs_import_notice",
         "Import instructions only. History stays in the file. Trust and schedules stay off. "
         "Nothing starts."));
  file_.set_margin(0);
  file_.SetUnder(0);
  column().AddBlock(file_);
  reading_ = MakeSkeletonRows(4);
  column().AddCard(*reading_);
  column().AddCard(problem_);
  feet_.append(foot_);
  feet_.append(done_);
  feet_.append(skill_.foot());
  done_.Show({{ButtonKind::Primary, {T_("done", "Done"), [this] {
                                       if (const auto back = this->context().back) back();
                                     }}}});
  feet_.set_visible(false);
  SetFoot(&feet_);

  reader_ = &Hold<Controller, Snapshot>(
      [told = told_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        std::string path;
        {
          std::scoped_lock lock(told->lock);
          path = told->path;
        }
        return path.empty() ? Controller() : sidecar.openProgramImportViewController(api, path);
      },
      [this](const Snapshot* snapshot) { Draw(snapshot); });
  pack_ = &Hold<urnet::SidecarSkillGetViewController, urnet::SidecarSkillGetSnapshot>(
      [told = told_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        std::scoped_lock lock(told->lock);
        return told->pack.empty()
                   ? urnet::SidecarSkillGetViewController()
                   : sidecar.openSkillFileViewController(api, told->path, told->pack);
      },
      [this](const urnet::SidecarSkillGetSnapshot* snapshot) {
        if (packOf_.empty()) return;
        skill_.Draw(snapshot);
        DrawPack();
      });
  signal_map().connect([this] {
    if (std::exchange(asked_, true)) return;
#ifdef UR_DEVELOPER_SHELL
    if (shown_) return;  // a preview has its file
#endif
    // once the page stands: a dialog needs its window
    Glib::signal_idle().connect_once([this, alive = alive()] {
      if (!alive.expired()) Pick();
    });
  });
  Draw(nullptr);
}

void ImportScreen::Pick() {
  PickProgramFile(
      *this,
      [this, alive = alive()](Glib::RefPtr<Gio::File> file) {
        if (!alive.expired()) Read(file->get_path());
      },
      [this, alive = alive()] {
        // closed with nothing picked before: there is nothing to show here
        if (alive.expired() || shown_ || noPath_) return;
        if (const auto back = context().back) back();
      });
}

void ImportScreen::Read(const std::string& path) {
  noPath_ = path.empty();
  {
    std::scoped_lock lock(told_->lock);
    told_->path = path;
    told_->pack.clear();
  }
  packOf_.clear();
  pack_->Close();
  skill_.Enter();
  shown_.reset();
  const Attached& attached = context().host.attached();
  if (noPath_ || !attached.sidecar) {
    reader_->Close();
    Draw(nullptr);
    return;
  }
  Draw(nullptr);
  reader_->Open(
      [attached, path] { return attached.sidecar->openProgramImportViewController(*attached.api, path); });
}

void ImportScreen::Draw(const Snapshot* snapshot) {
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  const auto* file = snapshot && snapshot->import ? &*snapshot->import : nullptr;
  notice_->set_visible(file);
  file_.set_visible(file);
  if (file) {
    DrawFile(*file);
  } else {
    fileShown_.clear();
  }
  DrawProblem();

  // the same bytes hold skills: their own page reads them, by the digest found here
  const std::string pack = snapshot ? snapshot->pack_sha256 : std::string();
  if (!pack.empty() && std::exchange(packOf_, pack) != pack) {
    std::string path;
    {
      std::scoped_lock lock(told_->lock);
      told_->pack = pack;
      path = told_->path;
    }
    skill_.Enter();
    const Attached& attached = context().host.attached();
    if (attached.sidecar) {
      pack_->Open([attached, path, pack] {
        return attached.sidecar->openSkillFileViewController(*attached.api, path, pack);
      });
    }
  }
  DrawPack();
}

// In place of a program. Nothing of a file can be changed, so its review has no page
// before it to go back to.
void ImportScreen::DrawPack() {
  const bool open = !packOf_.empty();
  skill_.SetVisible(open);
  if (open) reading_->set_visible(false);
  DrawFoot();
}

void ImportScreen::DrawFoot() {
  const bool pack = !packOf_.empty();
  const auto* file = shown_ && shown_->import ? &*shown_->import : nullptr;
  const auto* review = shown_ && shown_->review ? &*shown_->review : nullptr;
  const bool done = review && review->stage == urnet::SidecarReviewStageDone;
  // a stranger may have written the file: these bytes are read to their end once, whatever
  // model is chosen for an agent in it
  SetFootRequest(pack ? skill_.request() : file && !done ? file->sha256 : std::string());
  foot_.set_visible(foot_.Show(file ? review : nullptr, T_("programs_add", "Add to programs")));
  done_.set_visible(done);
  skill_.foot().set_visible(pack && skill_.hasFoot());
  feet_.set_visible(foot_.get_visible() || done_.get_visible() || skill_.foot().get_visible());
}

void ImportScreen::OnRequestSeen() {
  if (!packOf_.empty()) skill_.DrawFoot();
  DrawFoot();
}

// Without a file: it is being read, or why it isn't, and what to do then.
void ImportScreen::DrawProblem() {
  const bool file = shown_ && shown_->import;
  const std::string problem =
      noPath_ ? std::string(urnet::SidecarReviewProblemRefused)
              : shown_ && shown_->review ? shown_->review->problem : std::string();
  // before one is picked there is nothing to read
  bool picked = false;
  {
    std::scoped_lock lock(told_->lock);
    picked = !told_->path.empty();
  }
  reading_->set_visible(!file && problem.empty() && picked && packOf_.empty());
  if (file || problem.empty()) {
    problem_.Show("");
    return;
  }
  if (problem == urnet::SidecarReviewProblemRefused) {
    problem_.Show(T_("programs_import_unreadable", "This file isn’t a program this version can read."),
                  Action{T_("programs_import_file", "Import from a file"), [this] { Pick(); }});
  } else {
    const std::string device = shown_ && shown_->review ? shown_->review->problem_device_name : "";
    problem_.Show(ReviewProblemWords(problem, device), Action{T_("retry", "Retry"), [this] {
                    reader_->Act([](const Controller& c) { c.review(); });
                  }});
  }
}

void ImportScreen::DrawFile(const urnet::SidecarProgramImport& file) {
  auto same = file;
  if (same.agents) {
    for (auto& agent : *same.agents) agent.chosen_model.clear();
  }
  const std::string digest =
      nlohmann::json(same).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  if (std::exchange(fileShown_, digest) != digest) {
    file_.Clear();
    models_.clear();
    auto* card = file_.AddGroup();
    // all that is said here is the file's own word
    AddRow(*card, Shown(file.name),
           JoinFacts({T_("bot_run_untrusted_text", "Untrusted text"), Shown(file.description)}));
    if (!file.template_origin.empty()) {
      AddRow(*card, T_("programs_template_name", "Template"), {}, Shown(file.template_origin));
    }
    // neither comes along: said here, not found out later
    if (file.has_schedule) {
      AddRow(*card, T_("programs_schedule", "Schedule"), Shown(file.trigger), T_("off", "Off"));
    }
    if (file.has_history) {
      AddRow(*card, T_("epoch_history", "History"),
             file.history_byte_count == 0 ? "" : StoredSize(file.history_byte_count),
             T_("programs_stays_in_file", "Stays in the file"));
    }
    card->AddBlock(*MakeWords(T_("programs_file_digest", "SHA-256"), "ur-sc-detail"));
    card->AddBlock(*MakeExact(file.sha256));
    file_.AddTitle(T_("bot_agents_title", "Agents"));
    for (const auto& agent : ValuesOf(file.agents)) AddAgent(agent);
  }
  // the model each needs, which may still change
  const bool acting = shown_->review && shown_->review->acting;
  for (const auto& [name, row] : models_) {
    for (const auto& agent : ValuesOf(file.agents)) {
      if (agent.name != name) continue;
      row->SetGo(Shown(agent.chosen_model));
      row->set_sensitive(!acting);
    }
  }
}

// What the core says of it, the model it needs, what it may use, and what it may spend.
void ImportScreen::AddAgent(const urnet::SidecarProgramImportAgent& agent) {
  auto* card = file_.AddGroup();
  AddRow(*card, Shown(agent.name),
         JoinFacts({Shown(agent.role), Shown(agent.profile), Shown(agent.check_text)}),
         agent.needs_model ? "" : Shown(agent.model));
  if (agent.needs_model) {
    AddRow(*card,
           Format(agent.needs_plan
                      ? T_("programs_model_on_plan", "{} would run on a personal plan")
                      : T_("programs_model_refused", "{} isn’t allowed here"),
                  Within(agent.model)));
    auto* choose = Gtk::make_managed<Row>(T_("programs_choose_model", "Choose"));
    choose->ShowWhole();
    choose->OnPress([this, name = agent.name] { ChooseModel(name); });
    card->Add(*choose);
    models_.emplace_back(agent.name, choose);
  }
  const std::string tools = NamesText(ValuesOf(agent.tools));
  AddRow(*card, T_("programs_tools", "Tools"),
         JoinFacts({agent.profile_tools ? T_("programs_profile_tools", "From its profile") : "",
                    tools.empty() ? std::string(T_("none", "None")) : tools}));
  const auto& dropped = ValuesOf(agent.dropped_tools);
  if (!dropped.empty()) {
    AddRow(*card, T_("programs_dropped_tools", "Tools it doesn’t get"), NamesText(dropped));
  }
  if (agent.budget) {
    AddRow(*card, T_("programs_budget", "Budget"),
           JoinFacts({BudgetWords(*agent.budget),
                      agent.budget_lowered && agent.file_budget
                          ? Format(T_("programs_budget_lowered", "lowered from {}"),
                                   InSentence(BudgetWords(*agent.file_budget)))
                          : ""}));
  }
}

void ImportScreen::ChooseModel(const std::string& agent) {
  if (!shown_ || !shown_->import || !shown_->review) return;
  std::vector<Option> options;
  for (const auto& model : ValuesOf(shown_->import->models)) options.push_back({model, Shown(model)});
  std::string chosen;
  for (const auto& each : ValuesOf(shown_->import->agents)) {
    if (each.name == agent) chosen = each.chosen_model;
  }
  choosing_ = std::make_unique<PickSheet>(
      *this, Shown(agent), options, chosen,
      [this, agent, version = shown_->review->version](const std::string& model) {
        reader_->Act(
            [version, agent, model](const Controller& c) { c.setModel(version, agent, model); });
      });
  choosing_->present();
}

}  // namespace urnw::sidecar::bot
