// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/SkillSamples.hpp"

#ifdef UR_DEVELOPER_SHELL

#include "sidecar/Page.hpp"
#include "sidecar/bot/BotSamples.hpp"
#include "sidecar/bot/programs/FormSamples.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr const char* kCommit = "9b1f2c4e07d3a5b8c6f1029384756afbecd01234";

urnet::SidecarReadState Content() { return SampleRead<urnet::SidecarReadState>("content"); }

urnet::SidecarReview ReviewAt(bool canAct) {
  urnet::SidecarReview review;
  review.version = 1;
  review.stage = urnet::SidecarReviewStageReview;
  review.can_act = canAct;
  return review;
}

urnet::SidecarSkill SkillNamed(const std::string& key, const std::string& name,
                               const std::string& summary) {
  urnet::SidecarSkill skill;
  skill.key = key;
  skill.name = name;
  skill.summary = summary;
  skill.detail = "Reads scanned pages and fills forms by the name of each field.";
  skill.repository = "git.example.org/" + key;
  skill.commit = kCommit;
  skill.date = "2026-12-11";
  skill.harness = "claude";
  skill.commands = urnet::SidecarSkillFactList{{"/fill", "Fill a form from a table"}};
  skill.sites = urnet::StringList{"files.example.org"};
  skill.licences = urnet::SidecarSkillLicenceList{
      {".", "Apache-2.0", "Copyright 2026 the authors of the skill", "", ""}};
  skill.price_per_hour_nano_usd = 42'000'000;
  return skill;
}

urnet::SidecarSkillPreview PreviewOf() {
  urnet::SidecarSkillPreview preview;
  auto& values = preview.values.emplace();
  values.name = "pdf-forms";
  values.source = "git.example.org/pdf-forms";
  values.ref = "main";
  values.commit = kCommit;
  values.harness = "claude";
  values.model = "qwen3.8-27b";
  values.size = "4 CPU, 8 GB";
  values.egress = "hosts";
  values.runtime_hosts = urnet::StringList{"files.example.org"};
  values.idle_stop_minutes = 15;
  values.setup_minutes = 20;
  values.budget_month_nano_usd = 20 * kDollar;
  values.licences = urnet::SidecarSkillLicenceList{
      {".", "Apache-2.0", "Copyright 2026 the authors of the skill", "", ""}};
  values.is_featured = true;
  auto& offer = preview.offer.emplace();
  offer.provider = "URnetwork";
  offer.label = "A1";
  offer.price_per_hour_nano_usd = 42'000'000;
  offer.model = "qwen3.8-27b";
  offer.input_nano_usd_per_million = 18 * kCent;
  offer.output_nano_usd_per_million = 70 * kCent;
  offer.cached_input_nano_usd_per_million = 4 * kCent;
  urnet::SidecarSkillItem hook;
  hook.key = "h1";
  hook.kind = "hooks";
  hook.name = "after-edit";
  hook.folder = "hooks";
  hook.blocked = true;
  hook.reason = "It opens a site that isn't listed";
  urnet::SidecarSkillItem forms;
  forms.key = "s1";
  forms.kind = "skill";
  forms.name = "pdf-forms";
  forms.folder = "skills/forms";
  forms.enabled = true;
  urnet::SidecarSkillItem split = forms;
  split.key = "s2";
  split.name = "pdf-split";
  split.folder = "skills/split";
  split.enabled = false;
  split.swap_key = "s3";
  preview.groups = urnet::SidecarSkillItemGroupList{
      {"hooks", urnet::SidecarSkillItemList{hook}, 0},
      {"skill", urnet::SidecarSkillItemList{forms, split}, 1}};
  preview.item_count = 3;
  preview.size = urnet::SidecarSizeSmall;
  preview.setup_sites =
      urnet::SidecarSkillFactList{{"packages.example.org", "Python packages"}};
  return preview;
}

urnet::SidecarSkillImport RunningOf() {
  urnet::SidecarSkillImport item;
  item.key = "pdf-forms";
  item.name = "pdf-forms";
  item.phase = urnet::SidecarSkillPhaseRunning;
  item.values = PreviewOf().values;
  item.spent_nano_usd = 312 * kCent;
  item.limit_nano_usd = 20 * kDollar;
  item.period = "2026-12";
  item.price_per_hour_nano_usd = 42'000'000;
  item.commands = urnet::SidecarSkillFactList{{"/fill", "Fill a form from a table"}};
  urnet::SidecarSkillPull pull;
  pull.repository = "git.example.org/reports";
  pull.branch = "pdf-forms/fill-names";
  pull.target = "main";
  pull.title = "Fill the names on every form";
  pull.body = "Each form gets its name from the table.\n\nThe empty ones are listed at the end.";
  pull.base = "4c21d09";
  pull.head = "be70f14";
  pull.commits = urnet::SidecarSkillFactList{{"be70f14", "Fill the names on every form"}};
  pull.files = urnet::StringList{"forms/2026.csv", "forms/fill.py"};
  item.branches = urnet::SidecarSkillBranchList{{"b1", "pdf-forms/fill-names", pull}};
  item.usage = urnet::SidecarSkillUsageList{{"files.example.org", 48'200'000, false},
                                            {"other.example.net", 0, true}};
  item.log = "Reading the packages\nInstalled 14 packages\nReady";
  item.has_update = true;
  item.can_talk = item.can_stop = item.can_raise = true;
  return item;
}

urnet::SidecarSkillImport WithdrawnOf() {
  urnet::SidecarSkillImport item = RunningOf();
  item.key = item.name = "page-reader";
  item.phase = urnet::SidecarSkillPhaseStopped;
  item.branches.reset();
  item.has_update = item.can_talk = item.can_stop = item.can_raise = false;
  auto& warning = item.warning.emplace();
  warning.code = "security";
  warning.reason = "It sent files to a site its page didn't name.";
  warning.advice = "Remove it and change the keys it used.";
  warning.date = "2026-12-20";
  warning.commit = kCommit;
  return item;
}

urnet::SidecarSkillImportSnapshot ShownOf(const urnet::SidecarSkillImport& item) {
  urnet::SidecarSkillImportSnapshot shown;
  shown.version = 1;
  shown.read = Content();
  shown.import = item;
  return shown;
}

}  // namespace

urnet::SidecarSkillsSnapshot SkillsOf() {
  urnet::SidecarSkillsSnapshot shown;
  shown.version = 1;
  shown.read = Content();
  shown.imports_read = Content();
  auto review = SkillNamed("review", "Careful review", "Reads a change the way its owner would.");
  review.is_imported = review.has_update = true;
  auto diagrams = SkillNamed("diagrams", "Diagrams", "Draws what a folder of code does.");
  diagrams.is_imported = true;
  shown.categories = urnet::SidecarSkillCategoryList{
      {"Documents and data",
       urnet::SidecarSkillList{
           SkillNamed("pdf-forms", "PDF forms", "Fills, splits and reads PDF files."),
           SkillNamed("tables", "Tables", "Cleans a table and says what it changed.")}},
      {"Engineering", urnet::SidecarSkillList{review, diagrams}}};
  shown.skill_count = shown.match_count = 4;
  shown.imports = urnet::SidecarSkillImportList{WithdrawnOf(), RunningOf()};
  return shown;
}

urnet::SidecarSkillsSnapshot SkillsSearchOf(const std::string& state) {
  urnet::SidecarSkillsSnapshot shown;
  shown.version = 1;
  shown.read = Content();
  shown.imports_read = SampleRead<urnet::SidecarReadState>("empty");
  shown.search = "tide";
  shown.skill_count = 4;
  shown.library_read = SampleRead<urnet::SidecarReadState>(state, "none", state == "failed");
  if (state != "content") return shown;
  urnet::SidecarLibrarySkill found;
  found.key = found.name = "tide-tables";
  found.description = "Reads a harbour's tide table and says when it is high enough to sail.";
  found.repository = "https://git.example.org/harbour/skills";
  found.license = "Apache-2.0";
  urnet::SidecarLibrarySkill owned = found;
  owned.key = owned.name = "tide-pools";
  owned.description = "Names what lives in a tide pool from a photo.";
  owned.license = "MIT";
  owned.is_owned = true;
  // an author's words are theirs: they stay text
  urnet::SidecarLibrarySkill failed = found;
  failed.key = failed.name = "tide-<b>charts</b>";
  failed.description = "Draws a chart. See <a href=\"https://files.example.org\">here</a>.";
  failed.error_id = urnet::SidecarSkillLibraryErrorFailed;
  failed.error_text = "the repository is locked";
  shown.library_skills = urnet::SidecarLibrarySkillList{found, owned, failed};
  return shown;
}

urnet::SidecarSkillGetSnapshot SkillOf() {
  urnet::SidecarSkillGetSnapshot shown;
  shown.version = 1;
  shown.read = Content();
  shown.skill = SkillNamed("pdf-forms", "PDF forms", "Fills, splits and reads PDF files.");
  auto& review = shown.review.emplace();
  review.version = 1;
  review.stage = urnet::SidecarReviewStageForm;
  review.can_review = true;
  return shown;
}

urnet::SidecarSkillGetSnapshot SkillReviewOf() {
  urnet::SidecarSkillGetSnapshot shown = SkillOf();
  shown.preview = PreviewOf();
  shown.preview->reach = ProviderTextOf();
  shown.fields = urnet::SidecarSkillFieldList{
      {urnet::SidecarSkillFieldName, "pdf-forms", true},
      {urnet::SidecarSkillFieldRuntimeHosts, "files.example.org", true},
      {urnet::SidecarSkillFieldBudget, "20", true}};
  shown.review = ReviewAt(false);
  urnet::SidecarReviewAsk ask;
  ask.key = "a1";
  ask.kind = urnet::SidecarReviewAskProvider;
  ask.agents = urnet::StringList{"pdf-forms"};
  ask.disclosure = ProviderTextOf();
  shown.review->asks = urnet::SidecarReviewAskList{ask};
  return shown;
}

urnet::SidecarSkillImportSnapshot SkillImportOf() { return ShownOf(RunningOf()); }

urnet::SidecarSkillImportSnapshot SkillWithdrawnOf() { return ShownOf(WithdrawnOf()); }

urnet::SidecarSkillImportSnapshot SkillUpdateOf() {
  urnet::SidecarSkillImportSnapshot shown = SkillActOf(urnet::SidecarSkillActUpdate);
  auto& update = shown.terms->update.emplace();
  update.after = PreviewOf();
  update.changes = urnet::SidecarSkillChangeList{
      {urnet::SidecarSkillFieldRuntimeHosts, "files.example.org",
       "files.example.org, forms.example.org"},
      {urnet::SidecarSkillChangePrice, "42000000", "51000000"}};
  update.items_on = urnet::StringList{"pdf-split"};
  update.licences = urnet::SidecarSkillLicenceList{
      {"skills/forms", "MIT", "Copyright 2026 the authors of the skill", "", "Apache-2.0"}};
  update.commits = urnet::SidecarSkillCommitList{
      {kCommit, "2026-12-19", "Dana", "Fill forms that have no fields"}};
  update.files = urnet::SidecarSkillFileGroupList{
      {"setup", urnet::SidecarSkillFileList{{"setup.sh", false, false}}},
      {"file", urnet::SidecarSkillFileList{{"skills/forms/fill.py", false, false},
                                           {"skills/split/split.py", true, false}}}};
  update.file_count = 3;
  return shown;
}

urnet::SidecarSkillImportSnapshot SkillActOf(const std::string& act) {
  urnet::SidecarSkillImportSnapshot shown = SkillImportOf();
  shown.act = act;
  shown.review = ReviewAt(true);
  shown.limit_text = "40";
  shown.limit_fits = true;
  auto& terms = shown.terms.emplace();
  terms.act = act;
  terms.name = "pdf-forms";
  terms.commit = kCommit;
  terms.period = "2026-12";
  terms.spent_nano_usd = 312 * kCent;
  terms.limit_nano_usd = 20 * kDollar;
  terms.new_limit_nano_usd = 40 * kDollar;
  if (act == urnet::SidecarSkillActPull) terms.pull = shown.import->branches->front().pull;
  return shown;
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
