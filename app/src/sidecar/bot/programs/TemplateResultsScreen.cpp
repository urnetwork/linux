// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/TemplateResultsScreen.hpp"

#include <cmath>
#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"
#include "sidecar/bot/programs/ReviewPanel.hpp"

namespace urnw::sidecar::bot {
namespace {

using Snapshot = urnet::SidecarTemplateResultsSnapshot;
using Controller = urnet::SidecarTemplateResultsViewController;

template <typename Value>
std::string Digest(const Value& value) {
  return nlohmann::json(value).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

std::string CheckName(const urnet::SidecarTemplateCheckRow& check) {
  return JoinFacts({Shown(check.tool), Shown(check.language)});
}

// A share from 0 to 1, or its change from -1.
std::string ShareText(double share) { return PercentText(std::llround(share * 100)); }

// "+14", "−3".
std::string SignedText(int64_t points) {
  return points < 0 ? "\u2212" + CountText(-points) : "+" + CountText(points);
}

// "Helps: +14 points", or how far it may help or hurt where nothing was found.
std::string VerdictWords(const urnet::SidecarTemplateEffect& effect) {
  if (effect.verdict == urnet::SidecarTemplateHelps) {
    return Format(T_("templates_verdict_points", "{0}: {1} points"), T_("templates_helps", "Helps"),
                  SignedText(effect.gain_points));
  }
  if (effect.verdict == urnet::SidecarTemplateHurts) {
    return Format(T_("templates_verdict_points", "{0}: {1} points"), T_("templates_hurts", "Hurts"),
                  SignedText(effect.gain_points));
  }
  if (effect.verdict == urnet::SidecarTemplateCostsMore)
    return T_("templates_costs", "Costs more without a benefit");
  // too few runs opened it to judge its text
  if (effect.verdict == urnet::SidecarTemplateRarelyOpened)
    return T_("templates_rarely_opened", "Rarely opened: its text wasn't judged");
  return Format(T_("templates_verdict_none",
                   "No detectable difference: it may help or hurt by up to {} points"),
                CountText(effect.up_to_points));
}

std::string DroppedWords() {
  return T_("templates_draft_dropped", "Not measured: a command in the draft fails here.");
}

// The verdict, or why nothing was judged: a library may need no skill, or its draft was
// dropped.
std::string ReportWords(const urnet::SidecarTemplateReport& report) {
  if (report.effect) return VerdictWords(*report.effect);
  if (report.teach_state_id == urnet::SidecarTemplateTeachNotNeeded)
    return T_("templates_teach_not_needed",
              "Your agents managed without a skill, so none was written.");
  if (report.teach_state_id == urnet::SidecarTemplateTeachDropped) return DroppedWords();
  return {};
}

// "Opened in 31 of 36 runs", with the runs it isn't known of beside the rate.
std::string OpenedWords(const std::optional<urnet::SidecarTemplateOpenings>& openings) {
  if (!openings) return {};
  std::vector<std::string> facts;
  if (openings->known_count > 0) {
    facts.push_back(Format(T_("templates_opened", "Opened in {0} of {1} runs"),
                           CountText(openings->opened_count), CountText(openings->known_count)));
  }
  if (openings->not_known_count > 0) {
    facts.push_back(Format(TN_("templates_opened_not_known", "{} run left no record",
                               "{} runs left no record",
                               static_cast<unsigned long>(openings->not_known_count)),
                           CountText(openings->not_known_count)));
  }
  return JoinFacts(facts);
}

// What the runs that opened it gained: beside the rate, and never the verdict.
std::string OpenedGainWords(const std::optional<urnet::SidecarTemplateOpenings>& openings) {
  if (!openings || !openings->has_gain) return {};
  return JoinLines(
      {Format(T_("templates_opened_gain", "In the runs that opened it: {} points"),
              SignedText(openings->gain_points)),
       T_("templates_opened_gain_note",
          "The model chose those runs, so this decides nothing.")});
}

std::string DraftTitle(const std::string& kind) {
  if (kind == urnet::SidecarTemplateDraftAgents)
    return T_("templates_agents", "Draft: how the agents work");
  if (kind == urnet::SidecarTemplateDraftDescription)
    return T_("templates_draft_description", "Draft: its description");
  return T_("templates_repo_draft", "Draft: what this repository needs");
}

}  // namespace

TemplateResultsScreen::TemplateResultsScreen(const ScreenContext& context, BotLinkPtr link,
                                             bool reports)
    : BotScreen(context,
                reports ? T_("templates_evaluation", "Evaluation report")
                        : T_("templates_checks", "Checks"),
                std::move(link)),
      reports_(reports),
      findings_([] { return Gtk::make_managed<KeyedGroup>(); }) {
  for (Column* part : {&body_, &pulls_, &fast_, &report_}) {
    part->set_margin(0);
    part->SetUnder(0);
  }
  body_.AddBlock(problem_);
  body_.AddBlock(pulls_);
  body_.AddCard(checks_);
  body_.AddBlock(findings_);
  body_.AddBlock(fast_);
  body_.AddBlock(report_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  column().AddBlock(read_);
  Open([program = route().argument, reports](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return reports ? sidecar.openTemplateReportViewController(api, program)
                   : sidecar.openTemplateChecksViewController(api, program);
  });
}

void TemplateResultsScreen::Draw(const Snapshot* snapshot) {
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  read_.Show(ReadViewFor(
      snapshot, ReadWords{reports_ ? T_("templates_no_report", "No evaluation of this rule yet")
                                   : T_("templates_no_checks_yet", "Its checks haven’t run yet"),
                          T_("load_failed", "Couldn't load. Check your connection and try again.")}));
  problem_.Show(snapshot ? ReviewProblemWords(snapshot->problem) : std::string());
  const bool checks = snapshot && snapshot->checks;
  pulls_.set_visible(checks);
  fast_.set_visible(checks);
  if (checks) {
    DrawChecks();
  } else {
    checks_.Show({}, [](Row&, size_t) {});
  }
  DrawFindings();
  report_.set_visible(snapshot && snapshot->report);
  if (snapshot && snapshot->report) DrawReport();
}

// A pull request as the host names it: the sdk has no address for it, so nothing opens.
void TemplateResultsScreen::AddPull(Group& card, const urnet::SidecarTemplatePull& pull,
                                    const std::string& note) {
  AddRow(card, Shown(pull.name), JoinFacts({note, PullWords(pull.ci)}));
}

// ---- the checks ----------------------------------------------------------------------------

void TemplateResultsScreen::DrawChecks() {
  const auto& checks = *shown_->checks;
  const std::string pulls = (checks.open ? Digest(*checks.open) : "") + "|" +
                            (checks.changes ? Digest(*checks.changes) : "");
  if (std::exchange(pullsShown_, pulls) != pulls) {
    pulls_.Clear();
    if (checks.open || checks.changes) {
      auto* card = pulls_.AddGroup();
      if (checks.open) AddPull(*card, *checks.open, {});
      if (checks.changes)
        AddPull(*card, *checks.changes, T_("templates_check_changes", "Changes checks"));
    }
  }
  pulls_.set_visible(checks.open || checks.changes);
  const auto& rows = ValuesOf(checks.rows);
  std::vector<std::string> keys;
  for (const auto& check : rows) keys.push_back(check.key);
  checks_.Show(keys, [&](Row& row, size_t index) { DrawCheck(row, rows[index]); });
  DrawFast();
}

void TemplateResultsScreen::DrawCheck(Row& row, const urnet::SidecarTemplateCheckRow& check) {
  // each figure only where the controller has one
  std::vector<std::string> facts;
  if (check.has_counts) {
    facts.push_back(Format(T_("templates_fixed_left", "{0} fixed, {1} left"),
                           CountText(check.fixed_count), CountText(check.left_count)));
    if (check.nano_usd_per_fix != 0) {
      facts.push_back(std::string(T_("templates_per_fix", "Per fix")) + " " +
                      MoneyText(check.nano_usd_per_fix, Money::Price));
    }
    if (check.millis_per_fix != 0) facts.push_back(MeasuredText(check.millis_per_fix));
  }
  if (check.reported_count != 0) {
    facts.push_back(Format(
        T_("templates_record", "{0} of the last {1} fixed and merged, {2} not useful"),
        CountText(check.acted_on_count), CountText(check.reported_count),
        CountText(check.not_useful_count)));
  }
  if (check.holds) facts.push_back(T_("templates_holds", "Holds a branch back"));
  row.ShowWhole();
  row.SetNoteLines(-1);
  row.SetTitle(CheckName(check));
  row.SetNote(JoinFacts(facts));
  const std::string words = TemplateCheckWords(check.state);
  const bool sending = shown_->sending_key == check.key;
  // its button is made when it comes, or it would lose the focus with each snapshot
  constexpr const char* kResumes = "ur-bot-resumes";
  const bool resumes = check.can_resume && !sending;
  if (resumes && row.has_css_class(kResumes)) return;
  row.remove_css_class(kResumes);
  row.SetBusy(sending);
  if (resumes) {
    row.add_css_class(kResumes);
    row.SetAction({T_("templates_resume", "Resume"), [this, key = check.key] {
                     Act([version = shown_ ? shown_->checks_version : 0, key](const Controller& c) {
                       c.resume(version, key);
                     });
                   }});
  } else if (sending) {
    return;
  } else if (check.state == urnet::SidecarTemplateCheckPassing) {
    row.SetStatus(Dot::Good, words);
  } else if (check.state == urnet::SidecarTemplateCheckFindings) {
    row.SetStatus(Dot::Caution, words);
  } else {
    row.SetValue(words);
  }
}

// Under the name of the check that found them; one that passes has none.
void TemplateResultsScreen::DrawFindings() {
  std::vector<RowSections::Section> sections;
  std::map<std::string, const urnet::SidecarTemplateFinding*> found;
  static const urnet::SidecarTemplateChecks kNone;
  const auto& checks = shown_ && shown_->checks ? *shown_->checks : kNone;
  for (const auto& check : ValuesOf(checks.rows)) {
    RowSections::Section section{
        check.key, CheckName(check), check.state != urnet::SidecarTemplateCheckPassing, {}};
    for (const auto& finding : ValuesOf(check.findings)) {
      const std::string key = check.key + "/" + finding.key;
      section.keys.push_back(key);
      found[key] = &finding;
    }
    sections.push_back(std::move(section));
  }
  // drawn again only from here, while the snapshot is held
  findings_.Show(std::move(sections), {}, [this, found](Row& row, const std::string& key) {
    if (const auto each = found.find(key); each != found.end()) DrawFinding(row, *each->second);
  });
}

// The rule, then what the check said of it whole, then where it is and what would fix it.
void TemplateResultsScreen::DrawFinding(Row& row, const urnet::SidecarTemplateFinding& finding) {
  const std::string mark = T_("templates_not_useful", "Not useful");
  const std::string place = JoinFacts({Shown(finding.place), Shown(finding.fix)});
  const bool ruled = !finding.rule.empty();
  row.ShowWhole();
  row.SetNoteLines(-1);
  row.SetTitle(Shown(ruled ? finding.rule : finding.message));
  row.SetNote(!ruled ? place : JoinLines({Shown(finding.message), place}));
  constexpr const char* kMarks = "ur-bot-marks";
  const bool sending = shown_->sending_key == finding.key;
  const bool marks = finding.can_mark && !finding.not_useful && !sending;
  if (marks && row.has_css_class(kMarks)) return;
  row.remove_css_class(kMarks);
  row.SetBusy(sending);
  if (marks) {
    row.add_css_class(kMarks);
    row.SetAction({mark, [this, key = finding.key] {
                     Act([version = shown_ ? shown_->checks_version : 0, key](const Controller& c) {
                       c.mark(version, key);
                     });
                   }});
  } else if (!sending) {
    row.SetValue(finding.not_useful ? mark : std::string());
  }
}

void TemplateResultsScreen::DrawFast() {
  const auto& fast = shown_->checks->fast;
  fast_.set_visible(fast.has_value());
  const std::string digest = fast ? Digest(*fast) : std::string();
  if (std::exchange(fastShown_, digest) == digest || !fast) return;
  fast_.Clear();
  fast_.AddTitle(T_("templates_fast_tests", "Fast tests"));
  auto* card = fast_.AddGroup();
  AddRow(*card,
         Format(T_("templates_nine_in_ten", "9 in 10 runs take up to {}"),
                MeasuredText(fast->p90_millis)),
         Format(T_("templates_fast_budget", "Allowed {}"), MeasuredText(fast->budget_millis)))
      ->SetStatus(fast->within_budget ? Dot::Good : Dot::Caution,
                  fast->within_budget ? T_("templates_within", "Within the limit")
                                      : T_("templates_over", "Over the limit"));
  for (const auto& slow : ValuesOf(fast->slowest)) {
    AddRow(*card, Shown(slow.test), {}, MeasuredText(slow.millis));
  }
}

// ---- the evaluation --------------------------------------------------------------------------

// The verdict in words first, then with and without the rule or skill, then how it was
// measured.
void TemplateResultsScreen::DrawReport() {
  const auto& report = *shown_->report;
  const std::string digest = Digest(report);
  if (std::exchange(reportShown_, digest) == digest) return;
  report_.Clear();
  // a rule file is in every prompt; a skill is opened by some of the runs
  const bool skill = !report.skill.empty();
  auto* verdict = report_.AddGroup();
  // where nothing was measured no file was written, though the path it would have had is there
  AddRow(*verdict, ReportWords(report), Shown(report.effect ? report.path : report.library));
  if (report.effect && report.effect->clearer_description)
    AddRow(*verdict, T_("templates_opened_clearer", "A clearer description may help more"));
  if (report.removal) {
    AddPull(*verdict, *report.removal,
            skill ? T_("templates_removes_skill", "Removes the skill")
                  : T_("templates_removes_rule", "Removes the rule"));
  }
  if (report.effect && report.teach_state_id == urnet::SidecarTemplateTeachMeasured)
    AddTaught(*verdict, report);

  report_.AddTitle(skill ? T_("templates_skill_wordings", "With and without the skill")
                         : T_("templates_wordings", "With and without the rule"));
  auto* scores = report_.AddGroup();
  size_t at = 0;
  for (const auto& score : ValuesOf(report.scores)) {
    // the rule's own words are a sentence or more: the figure is the title, and they
    // stand whole under it
    const size_t index = at++;
    std::string wording = Shown(score.text);
    if (index == 0) {
      wording = skill ? T_("templates_without_skill", "Without the skill")
                      : T_("templates_without_rule", "Without the rule");
    } else if (skill && index == 1) {
      // its text is a whole file
      wording = T_("templates_with_skill", "With the skill");
    }
    const std::string opened = index == 1 && report.always_read
                                   ? std::string(T_("templates_always_read", "Always read"))
                                   : OpenedWords(score.openings);
    std::string solved;
    if (score.has_per_pass) {
      solved = std::string(T_("templates_per_pass", "Per solved task")) + " " +
               MoneyText(score.nano_usd_per_pass, Money::Price) + ", " +
               MeasuredText(std::llround(score.minutes_per_pass * 60'000));
    }
    AddRow(*scores, ShareText(score.pass),
           JoinLines({wording, JoinFacts({Format(T_("templates_pass_all",
                                                    "every run passes in {} of tasks"),
                                                 ShareText(score.pass_all)),
                                          solved}),
                      opened, OpenedGainWords(score.openings)}));
  }
  for (const auto& draft : ValuesOf(report.drafts)) AddDraft(draft);
  // without a verdict that is said in its place already
  if (report.dropped_draft_count > 0 && report.effect) report_.AddNote(DroppedWords());

  report_.AddTitle(T_("templates_how_measured", "How it was measured"));
  auto* measured = report_.AddGroup();
  if (report.effect) {
    const auto& effect = *report.effect;
    AddRow(*measured, T_("templates_interval", "95% interval"), {},
           ShareText(effect.low) + " \u2013 " + ShareText(effect.high));
    AddRow(*measured, T_("templates_margin", "Planned margin"), {}, ShareText(effect.margin));
    AddRow(*measured, T_("templates_minimum", "Smallest detectable effect"), {},
           PercentText(effect.minimum_points));
    AddRow(*measured, T_("templates_spread", "Wording spread"), {},
           ShareText(effect.wording_spread));
  }
  AddRow(*measured, T_("templates_runs", "Runs measured"), {}, CountText(report.total_run_count));
  AddRow(*measured, T_("bot_run_models_title", "Model"), Shown(report.cli), Shown(report.model));
  AddRow(*measured, T_("templates_tasks", "Tasks"), NamesText(ValuesOf(report.tasks)));
  if (report.sha256.empty()) return;
  measured->AddBlock(*MakeWords(T_("programs_file_digest", "SHA-256"), "ur-sc-detail"));
  measured->AddBlock(*MakeExact(report.sha256));
}

// The skill that was written for a library: its text whole, and the pull request that adds it.
void TemplateResultsScreen::AddTaught(Group& card, const urnet::SidecarTemplateReport& report) {
  const auto& from = ValuesOf(report.drafted_from);
  const auto& on = ValuesOf(report.tasks);
  auto* text = AddRow(
      card, Shown(report.skill),
      JoinLines({Shown(report.library),
                 Format(T_("templates_teach_split", "Written from {0} tasks, measured on {1}"),
                        CountText(static_cast<int64_t>(from.size())),
                        CountText(static_cast<int64_t>(on.size())))}));
  text->SetGo();
  text->OnPress([this, name = Shown(report.skill), lines = ValuesOf(report.skill_lines), from,
                 on] { OpenLines(name, lines, from, on); });
  if (report.addition) {
    AddPull(card, *report.addition,
            JoinLines({T_("templates_adds_skill", "Adds the skill"),
                       T_("templates_draft_pull", "A draft pull request is open for it")}));
  }
}

// A change of the rule or skill that a model drafted, and what it measured.
void TemplateResultsScreen::AddDraft(const urnet::SidecarTemplateDraft& draft) {
  static const urnet::SidecarTemplateEffect kNoEffect;
  static const urnet::SidecarTemplateScore kNoScore;
  report_.AddTitle(DraftTitle(draft.kind_id));
  auto* card = report_.AddGroup();
  AddRow(*card, VerdictWords(draft.effect ? *draft.effect : kNoEffect), Shown(draft.model));
  const auto& before = draft.before ? *draft.before : kNoScore;
  const auto& after = draft.after ? *draft.after : kNoScore;
  std::string opened = OpenedWords(before.openings);
  const std::string opens = OpenedWords(after.openings);
  if (!opens.empty()) opened += (opened.empty() ? "" : " \u2192 ") + opens;
  AddRow(*card, T_("templates_pass_rate", "Pass rate"), opened,
         ShareText(before.pass) + " \u2192 " + ShareText(after.pass));
  auto* change = AddRow(*card, T_("templates_changed_rule", "What the draft changes"));
  change->SetGo();
  change->OnPress([this, draft] {
    OpenLines(T_("templates_changed_rule", "What the draft changes"), ValuesOf(draft.lines),
              ValuesOf(draft.drafted_from), ValuesOf(draft.measured_on));
  });
  if (draft.pull) AddPull(*card, *draft.pull, {});
}

void TemplateResultsScreen::OpenLines(const std::string& title,
                                      const std::vector<urnet::SidecarDiffLine>& lines,
                                      const std::vector<std::string>& draftedFrom,
                                      const std::vector<std::string>& measuredOn) {
  sheet_ = std::make_unique<LiveSheet>(*this, title, [] {});
  sheet_->column().append(*MakeDiff(lines));
  sheet_->column().append(*MakeNote(std::string(T_("templates_drafted", "Drafted from")) + ": " +
                                    NamesText(draftedFrom)));
  sheet_->column().append(*MakeNote(std::string(T_("templates_measured", "Measured on")) + ": " +
                                    NamesText(measuredOn)));
  sheet_->present();
}

}  // namespace urnw::sidecar::bot
