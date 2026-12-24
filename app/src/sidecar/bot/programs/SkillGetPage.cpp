// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/SkillGetPage.hpp"

#include <map>
#include <set>

#include "I18n.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"
#include "sidecar/bot/programs/SkillParts.hpp"

namespace urnw::sidecar::bot {
namespace {

template <typename Value>
std::string Digest(const Value& value) {
  return nlohmann::json(value).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

// A value with a line for each of its parts.
bool HasLines(const std::string& key) {
  return key == urnet::SidecarSkillFieldSetupHosts ||
         key == urnet::SidecarSkillFieldRuntimeHosts || key == urnet::SidecarSkillFieldEnv;
}

}  // namespace

SkillGetPage::SkillGetPage(Column& into, const SeenToEnd& read, Acts acts)
    : acts_(std::move(acts)),
      asks_({[this](int64_t version, const std::string& key, bool on) {
               acts_.act([version, key, on](const Controller& c) { c.accept(version, key, on); });
             },
             [this] { acts_.act([](const Controller& c) { c.refresh(); }); }}),
      items_([] { return Gtk::make_managed<KeyedGroup>(); }),
      foot_({[this] { acts_.act([](const Controller& c) { c.review(); }); },
             [this](int64_t version) {
               acts_.act([version](const Controller& c) { c.get(version); });
             }},
            &read) {
  for (Column* part :
       {&content_, &receipt_, &skill_, &source_, &fields_, &offer_, &rest_}) {
    part->set_margin(0);
    part->SetUnder(0);
  }
  content_.AddBlock(receipt_);
  link_ = Gtk::make_managed<FormField>(
      T_("skills_paste", "Paste a repo, a link or an archive"), [this](const std::string& link) {
        acts_.act([link](const Controller& c) { c.setLink(link); });
      });
  link_->onEnter = [this] { acts_.act([](const Controller& c) { c.review(); }); };
  content_.AddBlock(*link_);
  copy_ = content_.AddNote(
      T_("skills_copy",
         "This creates a separate copy without Featured status or curated setup. Choose a new "
         "name and review every permission. The original stays unchanged."));
  content_.AddBlock(skill_);
  content_.AddBlock(asks_);
  content_.AddBlock(source_);
  content_.AddCard(change_);
  content_.AddBlock(fields_);
  content_.AddBlock(offer_);
  content_.AddBlock(items_);
  content_.AddBlock(rest_);
  read_.OnRetry([this] { acts_.act([](const Controller& c) { c.refresh(); }); });
  into.AddBlock(read_);
  feet_.append(foot_);
  feet_.append(open_);
  open_.Show({{ButtonKind::Primary, {T_("skills_open", "Open the import"), [this] {
                                       if (shown_ && shown_->receipt)
                                         acts_.openImport(shown_->receipt->name);
                                     }}}});
  feet_.set_visible(false);
}

void SkillGetPage::Enter() {
  shown_.reset();
  editing_ = false;
  link_->Clear();
  fieldsShown_.clear();
  Draw(nullptr);
  read_.Show(ReadView{});
}

void SkillGetPage::SetVisible(bool visible) { read_.set_visible(visible); }

bool SkillGetPage::done() const { return shown_ && shown_->receipt; }

std::string SkillGetPage::title() const {
  if (shown_ && shown_->skill) return Shown(shown_->skill->name);
  return shown_ && !shown_->copy_of.empty() ? T_("copy", "Copy")
                                            : T_("skills_link", "Import from a link");
}

bool SkillGetPage::steps() const {
  return !done() && shown_ && shown_->review &&
         shown_->review->stage == urnet::SidecarReviewStageReview;
}

void SkillGetPage::Back() {
  acts_.act([](const Controller& c) { c.back(); });
}

void SkillGetPage::Draw(const Snapshot* snapshot) {
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  const std::string failed =
      T_("load_failed", "Couldn't load. Check your connection and try again.");
  read_.Show(ReadViewFor(snapshot, ReadWords{failed, failed}));
  const bool made = done();
  const bool open = snapshot && !made;
  receipt_.set_visible(made);
  receipt_.Clear();
  if (made) {
    const std::string& phase = snapshot->receipt->phase;
    AddRow(*receipt_.AddGroup(), PhaseWords(phase),
           phase == urnet::SidecarSkillPhaseApproval
               ? T_("bot_run_approval_elsewhere",
                    "Decide on another of your devices, with a presence key, or with ur approve. "
                    "The run waits until then.")
               : "");
  }
  link_->set_visible(open && snapshot->can_link);
  if (open) link_->Set(snapshot->link);
  copy_->set_visible(open && !snapshot->copy_of.empty());
  skill_.set_visible(open && snapshot->skill);
  if (open && snapshot->skill) DrawSkill();
  asks_.Show(open && snapshot->review ? &*snapshot->review : nullptr);

  const bool previewed = open && snapshot->preview;
  for (Gtk::Widget* part : {static_cast<Gtk::Widget*>(&source_), static_cast<Gtk::Widget*>(&offer_),
                            static_cast<Gtk::Widget*>(&rest_)}) {
    part->set_visible(previewed);
  }
  if (previewed) DrawPreview();
  DrawFields();
  DrawItems();

  DrawFoot();
}

std::string SkillGetPage::request() const {
  if (!shown_ || done() || !shown_->preview || !shown_->preview->values) return {};
  const auto& values = *shown_->preview->values;
  return values.source + "\n" + values.ref + "\n" + values.commit;
}

void SkillGetPage::DrawFoot() {
  const bool made = done();
  foot_.set_visible(foot_.Show(shown_ && !made && shown_->review ? &*shown_->review : nullptr,
                               shown_ && shown_->skill ? T_("skills_get", "Get")
                                                       : T_("skills_import", "Import")));
  open_.set_visible(made);
  hasFoot_ = foot_.get_visible() || made;
  feet_.set_visible(hasFoot_);
}

// The release's own card: what it does, at which commit and what it costs, before
// anything is read of the source.
void SkillGetPage::DrawSkill() {
  const auto& skill = *shown_->skill;
  const std::string digest = Digest(skill);
  if (std::exchange(skillShown_, digest) == digest) return;
  skill_.Clear();
  auto* card = skill_.AddGroup();
  AddRow(*card, Shown(skill.summary), Shown(skill.detail));
  AddRow(*card, Shown(skill.repository),
         JoinFacts({Shown(skill.commit), SourceDayText(skill.date)}));
  if (skill.price_per_hour_nano_usd != 0) {
    AddRow(*card, PerHourText(skill.price_per_hour_nano_usd),
           T_("skills_hour", "Per hour while running. Nothing while stopped."));
  }
  if (!ValuesOf(skill.sites).empty()) {
    AddRow(*card, T_("skills_runtime", "Sites used while running"),
           NamesText(ValuesOf(skill.sites)));
  }
  AddFacts(skill_, T_("skills_commands", "Commands"), ValuesOf(skill.commands));
  AddLicences(skill_, ValuesOf(skill.licences));
}

// Where it comes from, what it runs on, and what each part costs.
void SkillGetPage::DrawPreview() {
  auto same = *shown_->preview;
  same.groups.reset();  // drawn by themselves
  const std::string digest = Digest(same);
  if (std::exchange(previewShown_, digest) == digest) return;
  const auto& preview = *shown_->preview;
  source_.Clear();
  offer_.Clear();
  rest_.Clear();
  if (preview.values) {
    const auto& values = *preview.values;
    auto* source = source_.AddGroup();
    AddRow(*source, Shown(values.source),
           JoinFacts({Shown(values.ref), Shown(values.commit),
                      values.is_featured ? T_("skills_featured", "Featured skills") : ""}));
    source_.AddTitle(shown_->skill && !ValuesOf(shown_->skill->commands).empty()
                         ? T_("programs_how", "How it runs")
                         : T_("skills_what", "What it does"));
    AddValueRows(*source_.AddGroup(), preview);
  }
  offer_.AddTitle(T_("programs_budget", "Budget"));
  AddOfferRows(*offer_.AddGroup(), preview);

  AddFacts(rest_, T_("skills_setup", "Setup download sites"), ValuesOf(preview.setup_sites));
  std::set<std::string> said;
  for (const auto& notice : ValuesOf(preview.notices)) {
    if (said.insert(notice).second) rest_.AddNote(Shown(notice));
  }
  if (preview.reach) AddReach(rest_, *preview.reach);
}

// The values as they can be typed, behind Change until one was: a source's own are read
// first.
void SkillGetPage::DrawFields() {
  const bool open = shown_ && !done();
  const auto& fields = open ? ValuesOf(shown_->fields) : std::vector<urnet::SidecarSkillField>{};
  const bool offered = !fields.empty() && shown_->preview;
  const bool shows = offered && (editing_ || shown_->changed);
  change_.Show(offered && !shown_->changed ? std::vector<std::string>{"change"}
                                           : std::vector<std::string>{},
               [&](Row& row, size_t) {
                 row.SetTitle(T_("change", "Change"));
                 row.SetGo();
                 row.OnPress([this] {
                   editing_ = !editing_;
                   DrawFields();
                 });
               });
  std::string digest;
  for (const auto& field : fields) digest += field.key + "\n";
  if (std::exchange(fieldsShown_, digest) != digest) {
    fields_.Clear();
    parts_.clear();
    for (const auto& field : fields) {
      FieldParts parts;
      parts.key = field.key;
      const auto typed = [this, key = field.key](const std::string& text) {
        acts_.act([key, text](const Controller& c) { c.setField(key, text); });
      };
      const std::string name = FieldWords(field.key);
      if (HasLines(field.key)) {
        fields_.AddBlock(*MakeWords(name, "ur-sc-detail"));
        parts.lines = Gtk::make_managed<AnswerField>(name, typed);
        fields_.AddBlock(*parts.lines);
        parts.why = Gtk::make_managed<FailedLine>();
        fields_.AddBlock(*parts.why);
      } else {
        parts.line = Gtk::make_managed<FormField>(name, typed);
        fields_.AddBlock(*parts.line);
      }
      parts_.push_back(parts);
    }
  }
  for (const FieldParts& parts : parts_) {
    for (const auto& field : fields) {
      if (field.key != parts.key) continue;
      const std::string why =
          field.fits ? "" : T_("skills_field_unfit", "This value can’t be used.");
      if (parts.line) {
        parts.line->Set(field.text);
        parts.line->SetWhy(why);
      } else {
        parts.lines->Set(field.text);
        parts.why->Show(why);
      }
    }
  }
  fields_.set_visible(shows);
}

// What the source is made of, a group to each kind; one that is blocked says why.
void SkillGetPage::DrawItems() {
  std::vector<RowSections::Section> sections;
  std::map<std::string, urnet::SidecarSkillItem> held;
  if (shown_ && !done() && shown_->preview) {
    for (const auto& group : ValuesOf(shown_->preview->groups)) {
      RowSections::Section section{group.kind, ItemKindWords(group.kind), false, {}};
      for (const auto& item : ValuesOf(group.items)) {
        section.urgent = section.urgent || item.blocked;
        section.keys.push_back(item.key);
        held[item.key] = item;
      }
      sections.push_back(std::move(section));
    }
  }
  items_.Show(std::move(sections), {}, [this, held](Row& row, const std::string& key) {
    if (const auto each = held.find(key); each != held.end()) DrawItem(row, each->second);
  });
}

void SkillGetPage::DrawItem(Row& row, const urnet::SidecarSkillItem& item) {
  row.ShowWhole();
  row.SetNoteLines(-1);
  row.SetTitle(Shown(item.name));
  row.SetNote(JoinFacts(
      {Shown(item.folder), Shown(item.reason),
       item.swap_key.empty()
           ? ""
           : T_("skills_swaps", "Takes the place of another with this name")}));
  if (item.blocked) {
    row.SetValue(T_("templates_unavailable", "Unavailable"));
    return;
  }
  row.SetSwitch(item.enabled, [this, key = item.key](bool on) {
    acts_.act([key, on](const Controller& c) { c.setItem(key, on); });
  });
}

}  // namespace urnw::sidecar::bot
