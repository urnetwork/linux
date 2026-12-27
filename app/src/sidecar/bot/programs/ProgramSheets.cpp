// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ProgramSheets.hpp"

#include <algorithm>
#include <utility>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/bot/BotWords.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// ---- a run ---------------------------------------------------------------------------

ProgramRunSheet::ProgramRunSheet(Gtk::Widget& over, Acts acts, std::function<void()> left)
    : LiveSheet(over, T_("programs_run", "Run"), std::move(left)), acts_(std::move(acts)) {
  untrusted_ = MakeNote(T_("programs_run_untrusted",
                           "You haven’t trusted it yet, so every outward action asks first."));
  column().append(*untrusted_);
  column().append(fields_);
  dueRow_ = Gtk::make_managed<Row>(T_("programs_deadline", "Deadline"));
  dueRow_->OnPress([this] {
    dueSheet_ = std::make_unique<DueSheet>(
        *this, dueAt_, [this](int64_t at) { acts_.due(at); }, [] {});
    dueSheet_->present();
  });
  due_.Add(*dueRow_);
  column().append(due_);
  own_ = MakeButton(ButtonKind::Text,
                    {T_("programs_due_own", "The program’s own"), [this] { acts_.due(0); }});
  own_->set_halign(Gtk::Align::START);
  column().append(*own_);
  placesTitle_ = MakeSectionTitle(T_("programs_run_where", "Where it runs"));
  column().append(*placesTitle_);
  column().append(places_);
  footBox_.append(failed_);
  footBox_.append(way_);
  footBox_.append(foot_);
  SetFoot(footBox_);
}

void ProgramRunSheet::Show(const urnet::SidecarProgramSnapshot& snapshot) {
  if (!snapshot.form) return;
  const auto& form = *snapshot.form;
  const bool starting = snapshot.making == urnet::SidecarProgramActRun;
  untrusted_->set_visible(form.untrusted);
  ShowFields(snapshot);
  dueAt_ = form.due_at_millis;
  dueRow_->SetGo(form.due_at_millis == 0 ? std::string(T_("programs_due_own", "The program’s own"))
                                         : ClockText(form.due_at_millis));
  dueRow_->SetNote(form.due_fits ? "" : T_("programs_due_passed", "That time has passed."));
  dueRow_->set_sensitive(!starting);
  // a run in an enclave has the program's own deadline
  due_.set_visible(form.can_run_by);
  own_->set_visible(form.can_run_by && form.due_at_millis != 0);
  own_->set_sensitive(!starting);
  ShowPlaces(form, starting);
  ShowRefusal(snapshot);
  foot_.Show({{ButtonKind::Primary,
               {T_("programs_run", "Run"), acts_.start, false, form.can_start},
               starting}});
}

// This device or one of the person's enclaves, where there is a choice.
void ProgramRunSheet::ShowPlaces(const urnet::SidecarProgramRunForm& form, bool starting) {
  const auto& places = ValuesOf(form.places);
  std::vector<std::string> keys;
  for (const auto& place : places) keys.push_back(place.key + "\n");
  placesTitle_->set_visible(!keys.empty());
  places_.set_sensitive(!starting);
  places_.Show(keys, [&](Row& row, size_t at) {
    const auto& place = places[at];
    row.SetTitle(place.this_ ? std::string(T_("programs_place_this_device",
                                              "This device")) : Shown(place.name));
    row.SetChoice(place.key == form.place_key);
    row.OnPress([this, key = place.key] { acts_.place(key); });
  });
}

// Why nothing started and the way out of it, under what the person typed, which stays.
void ProgramRunSheet::ShowRefusal(const urnet::SidecarProgramSnapshot& snapshot) {
  const bool failed = snapshot.failed == urnet::SidecarProgramActRun;
  const auto* refusal = failed && snapshot.refusal ? &*snapshot.refusal : nullptr;
  failed_.Show(refusal  ? RunRefusedWords(*refusal)
               : failed ? T_("connected_apps_unconfirmed", "Couldn’t confirm the change")
                        : "");
  const std::string words = refusal ? RunWayWords(refusal->way_id) : std::string();
  if (words != wayShown_) {
    wayShown_ = words;
    while (auto* child = way_.get_first_child()) way_.remove(*child);
    if (!words.empty())
      way_.append(*MakeButton(ButtonKind::Secondary, {words, [this, refused = *refusal] {
                                                        acts_.way(refused);
                                                      }}));
  }
  way_.set_visible(!words.empty());
  // the field that it is about comes into view, once for each refusal
  const std::string about = refusal ? refusal->way_id + "\n" + refusal->input : std::string();
  if (about == refused_) return;
  refused_ = about;
  if (!refusal) return;
  if (refusal->way_id == urnet::SidecarProgramRunWayInputs) {
    for (const Field& field : held_) {
      if (field.name == refusal->input && field.box)
        field.box->child_focus(Gtk::DirectionType::TAB_FORWARD);
    }
  } else if (refusal->way_id == urnet::SidecarProgramRunWayDue) {
    dueRow_->grab_focus();
  } else if (refusal->way_id == urnet::SidecarProgramRunWayPlace) {
    places_.child_focus(Gtk::DirectionType::TAB_FORWARD);
  }
}

void ProgramRunSheet::ShowFields(const urnet::SidecarProgramSnapshot& snapshot) {
  const auto& inputs = ValuesOf(snapshot.form->inputs);
  const bool same = std::equal(
      inputs.begin(), inputs.end(), held_.begin(), held_.end(),
      [](const auto& input, const Field& field) { return input.name == field.name; });
  if (!same) {
    held_.clear();
    while (auto* child = fields_.get_first_child()) fields_.remove(*child);
    for (const auto& input : inputs) {
      // the program's own question, whole
      const std::string question = Shown(input.prompt.empty() ? input.name : input.prompt);
      const auto changed = [this, name = input.name](const std::string& value) {
        acts_.input(name, value);
      };
      Field field{input.name};
      if (input.kind == urnet::SidecarProgramInputText) {
        auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
        box->append(*MakeWords(question, "ur-sc-detail"));
        auto* text = Gtk::make_managed<AnswerField>(question, changed);
        text->Set(input.value);
        box->append(*text);
        fields_.append(*box);
        field.box = box;
      } else {
        field.line = Gtk::make_managed<FormField>(question, changed);
        field.line->Set(input.value);
        fields_.append(*field.line);
        field.box = field.line;
      }
      held_.push_back(field);
    }
    fields_.set_visible(!held_.empty());
  }
  for (size_t i = 0; i < inputs.size(); ++i) {
    const auto& input = inputs[i];
    if (!held_[i].line) continue;
    held_[i].line->SetWhy(input.value.empty() || input.fits ? ""
                          : input.kind == urnet::SidecarProgramInputDate
                              ? T_("programs_input_date", "Enter a date as 2026-12-31.")
                              : T_("programs_input_unfit", "This can’t be used."));
  }
}

// ---- trust ---------------------------------------------------------------------------

ProgramTrustSheet::ProgramTrustSheet(Gtk::Widget& over, ReviewFoot::Acts acts,
                                     std::function<void()> left)
    : LiveSheet(over, T_("programs_trust", "Trust"), std::move(left)),
      foot_({acts.review, [this, act = acts.act](int64_t version) {
               if (isRead()) act(version);
             }}) {
  column().append(*MakeNote(T_("programs_trust_warning",
                               "Read all instructions. Trusted runs can act with your "
                               "permissions.")));
  loading_ = MakeSkeletonRows(4, 1);
  column().append(*loading_);
  agents_.set_margin(0);
  agents_.SetUnder(0);
  column().append(agents_);
  SetFoot(foot_);
}

void ProgramTrustSheet::Show(const urnet::SidecarProgramSnapshot& snapshot) {
  const auto& agents = ValuesOf(snapshot.trust);
  loading_->set_visible(agents.empty() && snapshot.review && snapshot.review->reviewing);
  const std::string digest =
      nlohmann::json(agents).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  if (digest != digest_) {
    digest_ = digest;
    agents_.Clear();
    for (const auto& agent : agents) {
      auto* card = agents_.AddGroup();
      auto* name = Gtk::make_managed<Row>(Shown(agent.name));
      name->ShowWhole();
      name->SetNoteLines(-1);
      name->SetNote(JoinFacts(
          {Shown(agent.role), Shown(agent.model),
           agent.hidden_count == 0
               ? std::string()
               : Format(TN_("programs_hidden_characters", "{} character you can’t see",
                            "{} characters you can’t see",
                            static_cast<unsigned long>(agent.hidden_count)),
                        CountText(agent.hidden_count))}));
      card->Add(*name);
      card->AddBlock(*MakeExact(agent.instructions));
    }
  }
  const auto* review = snapshot.review ? &*snapshot.review : nullptr;
  foot_.Show(review, T_("programs_trust", "Trust"));
  // a stranger may have written them, and the harmful line may be the last
  foot_.HoldIn(*this, review, digest);
}

// ---- refining each run -----------------------------------------------------------------

ProgramRefineSheet::ProgramRefineSheet(Gtk::Widget& over, bool on, Acts acts,
                                       std::function<void()> left)
    : LiveSheet(over,
                on ? T_("programs_refine_runs", "Refine runs")
                   : T_("programs_refine_off", "Turn off refined runs?"),
                std::move(left)),
      on_(on),
      foot_({[this, review = acts.review] { review(on_, model_); },
             [this, act = acts.act](int64_t version) {
               if (isRead()) act(version);
             }}) {
  loading_ = MakeSkeletonRows(3, 1);
  column().append(*loading_);
  terms_.set_margin(0);
  terms_.SetUnder(0);
  column().append(terms_);
  SetFoot(foot_);
}

void ProgramRefineSheet::Show(const urnet::SidecarProgramSnapshot& snapshot) {
  loading_->set_visible(!snapshot.refine && snapshot.review && snapshot.review->reviewing);
  const std::string digest =
      snapshot.refine ? nlohmann::json(*snapshot.refine)
                            .dump(-1, ' ', false, nlohmann::json::error_handler_t::replace)
                      : std::string();
  if (snapshot.refine) model_ = snapshot.refine->model;
  if (digest != digest_) {
    digest_ = digest;
    terms_.Clear();
    if (snapshot.refine && !on_) {
      terms_.AddNote(T_("programs_refine_plain", "Its next runs are plain ones."));
    } else if (snapshot.refine) {
      const auto& terms = *snapshot.refine;
      auto* model = Gtk::make_managed<Row>(Shown(terms.model));
      model->ShowWhole();
      model->SetNoteLines(-1);
      model->SetNote(EvidenceWords(terms.label));
      terms_.AddGroup()->Add(*model);
      // the core's own words, unless they are ones the app has in the person's language
      const bool known = terms.terms == urnet::SidecarRefineTermsEstimate;
      auto* said = terms_.AddGroup();
      const auto say = [said](const std::string& text) {
        if (!text.empty()) said->AddBlock(*MakeParagraph(text));
      };
      say(known ? std::string(T_("programs_refine_estimate",
                                 "About 6 to 8 times as many tokens and three times the wait. Not "
                                 "measured for this model."))
                : Shown(terms.cost));
      say(T_("programs_refine_copies",
             "Each run is tried in copies that act on nothing, then once for real."));
      say(known ? std::string(T_("programs_refine_approval",
                                 "A refined run asks before every outward action."))
                : Shown(terms.approval));
      say(T_("programs_refine_scheduled", "A scheduled run waits for your approval."));
      say(Shown(terms.disclosure));
    }
  }
  const auto* review = snapshot.review ? &*snapshot.review : nullptr;
  foot_.Show(review, on_ ? T_("turn_on", "Turn on") : T_("turn_off", "Turn off"));
  // what it costs, who sees what, and when it asks; plain runs agree to nothing
  foot_.HoldIn(*this, review, on_ ? digest : std::string());
}

}  // namespace urnw::sidecar::bot
