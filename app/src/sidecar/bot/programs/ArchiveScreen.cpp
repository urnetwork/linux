// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/programs/ArchiveScreen.hpp"

#include <algorithm>
#include <set>
#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/FeedParts.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Snapshot = urnet::SidecarProgramArchiveSnapshot;
using Controller = urnet::SidecarProgramArchiveViewController;

// as much of an id as tells one from the next
constexpr size_t kIdShown = 12;

template <typename Value>
std::string Digest(const Value& value) {
  return nlohmann::json(value).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

// What the core counted; a kind this version has no word for keeps the core's own.
std::string CountWords(const std::string& kind) {
  if (kind == "agents") return T_("bot_agents_title", "Agents");
  if (kind == "edges") return T_("connections", "Connections");
  if (kind == "inputs") return T_("programs_inputs", "Inputs");
  if (kind == "sessions") return T_("bot_sessions_title", "Sessions");
  if (kind == "files") return T_("templates_new_files", "Files");
  if (kind == "binary files") return T_("programs_unread_files", "Files no scan can read");
  if (kind == "messages") return T_("programs_count_messages", "Messages");
  if (kind == "untrusted") return T_("programs_count_untrusted", "Messages with outside text");
  if (kind == "omitted") return T_("programs_count_omitted", "Files left out");
  if (kind == "private runs") return T_("programs_count_private", "Private sessions left out");
  if (kind == "outside mail") return T_("programs_count_mail", "Emails");
  if (kind == "calendar events") return T_("programs_count_calendar", "Calendar events");
  if (kind == "fetched pages") return T_("programs_count_pages", "Web pages");
  if (kind == "file reads") return T_("programs_count_reads", "File reads");
  if (kind == "web searches") return T_("programs_count_searches", "Web searches");
  if (kind == "connected services") return T_("settings_connected_services", "Connected services");
  return Shown(kind);
}

LinkFor AudienceOf(const Snapshot& shown) {
  return shown.contents ? LinkForOf(shown.contents->audience) : LinkFor::Unsaid;
}

// Whether anything will answer the link, and when that changes.
std::string AnswerWords(const Snapshot& shown) {
  if (!shown.contents) return {};
  return JoinLines({ShareWarningWords(shown.contents->warning),
                    shown.contents->until_indexer
                        ? T_("programs_share_until_indexer",
                             "Once a public index has a copy, the link works without your "
                             "devices.")
                        : ""});
}

// What a link shows, and to whom. "" while that is unsaid.
std::string LinkWords(const Snapshot& shown) {
  const LinkFor audience = AudienceOf(shown);
  if (audience == LinkFor::Unsaid) return {};
  if (audience == LinkFor::Team)
    return T_("programs_link_warning",
              "Anyone with the link sees the program’s name, its description and your network’s "
              "name. Only members of your network who sign in can see its agents and import it, "
              "while a verified device serves the link.");
  return JoinLines(
      {T_("programs_link_warning_accounts",
          "Anyone with the link sees the program’s name, its description and your network’s "
          "name. Anyone who signs in with a URnetwork account, in any network, can see its "
          "agents and import it, while a verified device serves the link."),
       T_("programs_share_accounts_notice",
          "They read each agent’s full instructions. The file is shared as written: names, "
          "addresses, folder names and notes in it are not removed.")});
}

std::string HiddenWords(int64_t count) {
  if (count == 0) return {};
  return Format(TN_("programs_hidden_characters", "{} character you can’t see",
                    "{} characters you can’t see", static_cast<unsigned long>(count)),
                CountText(count));
}

ArchiveState StateOf(const Snapshot& shown) {
  const std::string stage = shown.review ? shown.review->stage : std::string();
  ArchiveState state;
  state.forGoal = shown.for_goal;
  state.editorTerms = shown.editor_terms.has_value();
  state.proposal = shown.proposal.has_value();
  state.contents = shown.contents.has_value();
  state.done = stage == urnet::SidecarReviewStageDone;
  state.sent = state.done || stage == urnet::SidecarReviewStagePending;
  return state;
}

std::string NotSavedWords() {
  return T_("file_not_saved_there", "Couldn’t save the file there.");
}

}  // namespace

InstructionsSheet::InstructionsSheet(Gtk::Widget& over, const std::string& agent,
                                     const std::string& text,
                                     std::function<void(const std::string&)> save)
    : LiveSheet(over, Shown(agent), [] {}), typed_(text) {
  const std::string name = T_("agent_prefs_instructions", "Instructions");
  column().append(*MakeWords(name, "ur-sc-detail"));
  auto* field = Gtk::make_managed<AnswerField>(name, [this, text](const std::string& typed) {
    typed_ = typed;
    if (primary()) primary()->set_sensitive(typed != text);
  });
  field->Set(text);
  column().append(*field);
  SetFoot({T_("save", "Save"),
           [this, save = std::move(save)] {
             Finish();
             save(typed_);
           },
           false, false});
}

// ---- the page ------------------------------------------------------------------------------

ArchiveScreen::ArchiveScreen(const ScreenContext& context, BotLinkPtr link, bool shares)
    : BotScreen(context, shares ? T_("share", "Share") : T_("programs_export", "Export"),
                std::move(link)),
      shares_(shares),
      underAsks_({}),
      editorAsks_({[this](int64_t version, const std::string& key, bool on) {
                     Act([version, key, on](const Controller& c) {
                       c.acceptEditor(version, key, on);
                     });
                   },
                   [this] { Act([](const Controller& c) { c.refresh(); }); }}),
      contentAsks_({}),
      editorFoot_({[this] { Act([](const Controller& c) { c.reviewEditor(); }); },
                   [this](int64_t version) {
                     Act([version](const Controller& c) { c.propose(version); });
                   }}),
      foot_({[this] { Act([](const Controller& c) { c.review(); }); },
             [this](int64_t version) {
               // the press asks again
               if (!shown_ || !MayLeave(shares_, AudienceOf(*shown_))) return;
               if (shares_) {
                 Act([version](const Controller& c) { c.share(version); });
               } else {
                 PickPlace(version);
               }
             }}) {
  MakeChoices();
  column().AddBlock(choices_);
  reading_ = MakeSkeletonRows(4);
  column().AddCard(*reading_);
  column().AddBlock(underAsks_);
  column().AddBlock(under_.body);
  for (Column* part : {&under_.body, &editor_, &proposal_, &content_.body, &contentAudience_.body}) {
    part->set_margin(0);
    part->SetUnder(0);
  }
  inner().AddBlock(editor_);
  inner().AddBlock(editorAsks_);
  inner().AddBlock(proposal_);
  inner().AddBlock(contentAudience_.body);
  inner().AddBlock(contentAsks_);
  inner().AddBlock(content_.body);
  if (shares_) {
    // who sees what of a link, from the choices to the link itself, once that is known
    for (Column* page : {&column(), &inner()}) {
      linkNotes_.push_back(page->AddNote({}));
    }
  }
  saved_ = MakeNote({});
  feet_.append(problem_);
  feet_.append(*saved_);
  feet_.append(editorFoot_);
  feet_.append(foot_);
  feet_.append(other_);
  feet_.set_visible(false);
  SetFoot(&feet_);

  Open([program = route().argument, shares](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return shares ? sidecar.openProgramShareViewController(api, program)
                  : sidecar.openProgramExportViewController(api, program);
  });
}

std::string ArchiveScreen::ActWords() const {
  return shares_ ? T_("share", "Share") : T_("programs_export", "Export");
}

// What to take: all of it, or a smaller one that a model makes for a goal.
void ArchiveScreen::MakeChoices() {
  choices_.set_margin(0);
  choices_.SetUnder(0);
  auto* which = choices_.AddGroup();
  whole_ = Gtk::make_managed<Row>(T_("programs_whole", "The whole program"));
  whole_->OnPress([this] { Act([](const Controller& c) { c.setForGoal(false); }); });
  which->Add(*whole_);
  smaller_ = Gtk::make_managed<Row>(T_("programs_smaller", "A smaller program for a goal"));
  smaller_->SetNote(
      T_("programs_smaller_line",
         "A model picks the agents and the instructions the goal needs. You review it first."));
  smaller_->OnPress([this] { Act([](const Controller& c) { c.setForGoal(true); }); });
  which->Add(*smaller_);
  for (Row* row : {whole_, smaller_}) {
    row->ShowWhole();
    row->SetNoteLines(-1);
  }
  goal_ = Gtk::make_managed<FormField>(T_("programs_goal", "Goal"), [this](const std::string& goal) {
    Act([goal](const Controller& c) { c.setGoal(goal); });
  });
  choices_.AddBlock(*goal_);
  // of an import, which has none of its own: whoever has the link reads it
  description_ = Gtk::make_managed<AnswerField>(
      T_("programs_share_description", "Description (optional)"),
      [this](const std::string& text) {
        Act([text](const Controller& c) { c.setDescription(text); });
      });
  choices_.AddBlock(*description_);
  choices_.AddBlock(descriptionLong_);
  audience_.body.set_margin(0);
  audience_.body.SetUnder(0);
  choices_.AddBlock(audience_.body);
  auto* history = choices_.AddGroup();
  history_ = Gtk::make_managed<Row>();
  history_->ShowWhole();
  history->Add(*history_);
}

// Whom the link is for, while the person can say it. It stays while a pick is reviewed
// again. What the page says of the link is what was reviewed, never the pick.
void ArchiveScreen::DrawAudience(Audience& into, const Snapshot& shown, bool here) {
  const auto& audiences = ValuesOf(shown.audiences);
  into.body.set_visible(here);
  if (!here) return;
  if (!into.choice || into.audiences != audiences) {
    into.audiences = audiences;
    into.body.Clear();
    const std::string name = T_("programs_audience", "Who can open it");
    std::vector<Option> options;
    for (const auto& audience : audiences) {
      options.push_back({audience, LinkForWords(LinkForOf(audience))});
    }
    into.body.AddTitle(name);
    into.choice = Gtk::make_managed<Choice>(name, options, [this, &into](const std::string& picked) {
      if (shown_ && shown_->contents && shown_->review && !shown_->review->acting) {
        Act([picked](const Controller& c) { c.setAudience(picked); });
      } else if (shown_) {
        // nothing takes it now, and no snapshot will come to set it back
        into.choice->Set(shown_->audience);
      }
    });
    into.body.AddBlock(*into.choice);
    into.note = into.body.AddNote({});
  }
  into.choice->Set(shown.audience);
  const std::string answers = AnswerWords(shown);
  into.note->set_text(answers);
  into.note->set_visible(!answers.empty());
}

void ArchiveScreen::Draw(const Snapshot* snapshot) {
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  column().set_visible(snapshot);
  feet_.set_visible(snapshot);
  if (!snapshot) {
    SetFootRequest({});
    CloseInner();
    return;
  }
  const ArchiveState state = StateOf(*snapshot);
  const std::string link = LinkWords(*snapshot);
  for (auto* note : linkNotes_) {
    note->set_text(link);
    note->set_visible(!link.empty());
  }
  DrawChoices(*snapshot, state.step());
  // the whole program's, under the choices and then in their place
  const bool under = !state.forGoal && state.contents;
  under_.body.set_visible(under);
  if (under) DrawContents(under_, *snapshot, state);
  underAsks_.Show(under && snapshot->review ? &*snapshot->review : nullptr);
  reading_->set_visible(!state.forGoal && !state.contents && snapshot->review &&
                        snapshot->review->reviewing);
  DrawStep(*snapshot, state);
  DrawFoot(*snapshot, state);
  // written, it goes where the person said
  if (!shares_ && state.done && file_ && place_ && placing_ == Placing::None) PlaceFile();
}

void ArchiveScreen::DrawChoices(const Snapshot& shown, ArchiveStep step) {
  // beside the steps of a smaller program they stay, and once it was sent they go
  choices_.set_visible(shown.for_goal || step == ArchiveStep::Choices);
  whole_->SetChoice(!shown.for_goal);
  whole_->SetNote(shown.history ? "" : T_("programs_manifest", "Program and instructions only"));
  smaller_->SetChoice(shown.for_goal);
  goal_->set_visible(shown.for_goal);
  goal_->Set(shown.goal);
  description_->set_visible(shown.takes_description);
  if (shown.takes_description) description_->Set(shown.description);
  descriptionLong_.Show(shown.takes_description && 0 < shown.description_over_count
                            ? T_("bot_agents_too_long", "Too long to send")
                            : "");
  DrawAudience(audience_, shown,
               !shown.for_goal && PicksAudience(shares_, false, ValuesOf(shown.audiences).size()));
  history_->SetTitle(shown.for_goal
                         ? T_("programs_allow_history", "Let the editor read history")
                         : T_("programs_include_history", "Include history in the file"));
  history_->SetNoteLines(-1);
  history_->SetNote(!shown.for_goal && AudienceOf(shown) == LinkFor::AnyAccount
                        ? T_("programs_share_accounts_history",
                             "Anyone with a URnetwork account could then read its past sessions "
                             "and their files.")
                        : "");
  history_->SetSwitch(shown.for_goal ? shown.allow_history : shown.history, [this](bool on) {
    const bool forGoal = shown_ && shown_->for_goal;
    Act([on, forGoal](const Controller& c) {
      if (forGoal) {
        c.setAllowHistory(on);
      } else {
        c.setHistory(on);
      }
    });
  });
}

// ---- a smaller program, step by step ----------------------------------------------------------

void ArchiveScreen::DrawStep(const Snapshot& shown, const ArchiveState& state) {
  const ArchiveStep step = state.step();
  if (!state.forGoal || step == ArchiveStep::Choices) {
    SetFootRequest({});
    CloseInner();
    return;
  }
  editor_.set_visible(step == ArchiveStep::Editor);
  proposal_.set_visible(step == ArchiveStep::Proposal);
  content_.body.set_visible(step == ArchiveStep::Contents);
  const char* key = "contents";
  if (step == ArchiveStep::Editor) {
    key = "editor";
    DrawEditor(shown);
  } else if (step == ArchiveStep::Proposal) {
    key = "proposal";
    DrawProposal(shown);
  } else {
    DrawContents(content_, shown, state);
  }
  DrawAudience(contentAudience_, shown,
               step == ArchiveStep::Contents &&
                   PicksAudience(shares_, state.sent, ValuesOf(shown.audiences).size()));
  editorAsks_.Show(step == ArchiveStep::Editor && shown.editor ? &*shown.editor : nullptr);
  contentAsks_.Show(step == ArchiveStep::Contents && shown.review ? &*shown.review : nullptr);
  OpenInner(key, ActWords(), [this, leaves = state.leaves()] {
    if (!leaves) {
      Act([](const Controller& c) { c.back(); });
    } else if (const auto back = context().back) {
      back();
    }
  });
  // a model wrote it, so it is read to its end before it is accepted: again after the
  // person's own change to it, and not for a switch
  SetFootRequest(step == ArchiveStep::Proposal && !shown.proposal->accepted ? proposalShown_
                                                                            : std::string());
}

void ArchiveScreen::OnRequestSeen() {
  if (shown_) DrawFoot(*shown_, StateOf(*shown_));
}

// What the model that makes it is sent, and what its provider sees, before it is asked.
void ArchiveScreen::DrawEditor(const Snapshot& shown) {
  const auto& terms = *shown.editor_terms;
  const std::string digest = Digest(terms);
  if (std::exchange(editorShown_, digest) == digest) return;
  editor_.Clear();
  auto* card = editor_.AddGroup();
  AddRow(*card, T_("programs_goal", "Goal"), Shown(terms.goal));
  AddRow(*card, T_("bot_run_models_title", "Model"), {}, Shown(terms.model));
  AddRow(*card, T_("programs_allow_history", "Let the editor read history"), {},
         terms.allow_history ? T_("on", "On") : T_("off", "Off"));
}

void ArchiveScreen::DrawProposal(const Snapshot& shown) {
  const auto& proposal = *shown.proposal;
  // what a switch says is set below, and its row stays
  auto same = proposal;
  same.version = 0;
  same.expires_at_millis = 0;
  same.can_accept = false;
  if (same.agents) {
    for (auto& agent : *same.agents) agent.plan_accepted = false;
  }
  if (same.citations) {
    for (auto& citation : *same.citations) citation.included = false;
  }
  const std::string digest = Digest(same);
  if (std::exchange(proposalShown_, digest) != digest) {
    proposal_.Clear();
    plans_.clear();
    citations_.clear();
    if (proposal.untrusted) proposal_.AddNote(T_("bot_run_untrusted_text", "Untrusted text"));
    AddRow(*proposal_.AddGroup(), Shown(proposal.name),
           JoinFacts({Shown(proposal.description), Shown(proposal.goal), Shown(proposal.model)}));
    proposal_.AddTitle(T_("bot_agents_title", "Agents"));
    for (const auto& agent : ValuesOf(proposal.agents)) {
      auto* card = proposal_.AddGroup();
      auto* row = AddRow(*card, Shown(agent.name),
                         JoinFacts({Shown(agent.role), Shown(agent.model), Shown(agent.profile),
                                    EdgeWords(ValuesOf(proposal.edges), agent.name),
                                    HiddenWords(agent.hidden_count)}));
      if (agent.left_out) {
        row->SetValue(T_("programs_left_out", "Left out"));
      } else if (!proposal.accepted) {
        row->SetAction({T_("programs_edit", "Edit"),
                        [this, name = agent.name] { EditInstructions(name); }});
      }
      // what changed, or all of it for an agent whose words are new
      if (agent.diff) {
        card->AddBlock(*MakeDiff(*agent.diff));
      } else if (!agent.left_out) {
        card->AddBlock(*MakeExact(agent.instructions));
      }
      if (agent.needs_plan) {
        AddRow(*card, Format(T_("programs_choose_plan_model", "Use {0} for {1} in {2} with my plan"),
                             Within(agent.model), Within(agent.name), Within(proposal.name)));
        auto* accept = Gtk::make_managed<Row>(T_("programs_accept", "Accept"));
        card->Add(*accept);
        plans_.emplace_back(agent.name, accept);
      }
    }
    // the history the model named goes only when it is chosen, once the program is accepted
    const auto& citations = ValuesOf(proposal.citations);
    if (proposal.accepted && !citations.empty()) {
      proposal_.AddTitle(T_("epoch_history", "History"));
      auto* card = proposal_.AddGroup();
      for (const auto& citation : citations) {
        citations_.emplace_back(
            citation.key,
            AddRow(*card, Shown(citation.agent), Shown(citation.key.substr(0, kIdShown))));
      }
    }
  }
  for (const auto& [name, row] : plans_) {
    for (const auto& agent : ValuesOf(proposal.agents)) {
      if (agent.name != name) continue;
      row->SetSwitch(agent.plan_accepted, [this, name = name](bool on) {
        const int64_t version = shown_ && shown_->proposal ? shown_->proposal->version : 0;
        Act([version, name, on](const Controller& c) { c.acceptPlan(version, name, on); });
      });
      row->set_sensitive(!proposal.accepted && !shown.deciding);
    }
  }
  for (const auto& [key, row] : citations_) {
    for (const auto& citation : ValuesOf(proposal.citations)) {
      if (citation.key != key) continue;
      row->SetSwitch(citation.included, [this, key = key](bool on) {
        const int64_t version = shown_ && shown_->proposal ? shown_->proposal->version : 0;
        Act([version, key, on](const Controller& c) { c.setCitation(version, key, on); });
      });
    }
  }
}

void ArchiveScreen::EditInstructions(const std::string& agent) {
  if (!shown_ || !shown_->proposal || shown_->deciding) return;
  for (const auto& each : ValuesOf(shown_->proposal->agents)) {
    if (each.name != agent) continue;
    instructions_ = std::make_unique<InstructionsSheet>(
        *this, agent, each.instructions,
        [this, agent, version = shown_->proposal->version](const std::string& text) {
          Act([version, agent, text](const Controller& c) { c.editProposal(version, agent, text); });
        });
    instructions_->present();
    return;
  }
}

void ArchiveScreen::AskDiscard() {
  if (!shown_ || !shown_->proposal) return;
  Confirm(*this,
          {T_("programs_discard_title", "Discard this proposal?"),
           T_("programs_discard_body",
              "What the model wrote is lost. Your program stays as it is."),
           T_("programs_discard", "Discard"), true},
          [this, version = shown_->proposal->version, alive = alive()] {
            if (alive.expired()) return;
            Act([version](const Controller& c) { c.discardProposal(version); });
          });
}

// ---- what leaves -----------------------------------------------------------------------------

// All of it, before it does; after, the link to it.
void ArchiveScreen::DrawContents(Contents& into, const Snapshot& shown, const ArchiveState& state) {
  const auto& contents = *shown.contents;
  const auto& files = ValuesOf(contents.binary);
  auto same = contents;
  if (same.binary) {
    for (auto& file : *same.binary) file.included = false;
  }
  const bool whole = state.step() == ArchiveStep::Choices;
  const bool picks = PicksAudience(shares_, state.sent, ValuesOf(shown.audiences).size());
  const std::string digest = Digest(same) + (whole ? " whole" : "") + (state.done ? " done" : "") +
                             (picks ? " picks" : "");
  if (std::exchange(into.shown, digest) != digest) {
    Column& body = into.body;
    body.Clear();
    if (shares_ && state.done) {
      auto* row = AddRow(*body.AddGroup(), T_("vless_copy_link", "Copy link"), Shown(contents.link));
      row->OnPress([this, link = contents.link] { CopyText(*this, link); });
    }
    // the choice above says it while it can still change
    if (const LinkFor audience = AudienceOf(shown); !picks && audience != LinkFor::Unsaid) {
      AddRow(*body.AddGroup(), T_("programs_audience", "Who can open it"),
             JoinLines({LinkForWords(audience), AnswerWords(shown)}));
    }
    auto* what = body.AddGroup();
    AddRow(*what, Shown(contents.name),
           JoinFacts({Shown(contents.description), Shown(contents.goal)}));
    for (const auto& count : ValuesOf(contents.counts)) {
      AddRow(*what, CountWords(count.id), {}, CountText(count.count));
    }
    // the switch above says it while it can still change
    if (!whole) {
      AddRow(*what, T_("epoch_history", "History"), {},
             contents.history ? T_("on", "On") : T_("off", "Off"));
    }
    if (contents.byte_count != 0) {
      AddRow(*what, T_("programs_size", "Size"), {}, StoredSize(contents.byte_count));
    }
    const auto& agents = ValuesOf(contents.agents);
    if (!agents.empty()) {
      body.AddTitle(T_("bot_agents_title", "Agents"));
      auto* card = body.AddGroup();
      for (const auto& agent : agents) AddRow(*card, Shown(agent.name), {}, Shown(agent.model));
    }
    if (contents.removed_count != 0) {
      body.AddTitle(T_("programs_removed", "Secrets removed"));
      auto* card = body.AddGroup();
      for (const auto& removed : ValuesOf(contents.removed)) {
        AddRow(*card, Shown(removed.id), {}, CountText(removed.count));
      }
    }
    if (!files.empty()) {
      body.AddTitle(T_("programs_unread_files", "Files no scan can read"));
      body.AddCard(into.files);
    }
    const auto& servers = ValuesOf(contents.servers);
    if (!servers.empty()) {
      body.AddTitle(T_("programs_served_by", "Served by"));
      auto* card = body.AddGroup();
      for (const auto& server : servers) {
        const std::string name = Shown(server.name);
        AddRow(*card, name.empty() ? Shown(server.key.substr(0, kIdShown)) : name,
               server.enclave ? T_("programs_place_enclave", "Enclave") : "");
      }
    }
    const auto& lines = ValuesOf(contents.lines);
    if (!lines.empty()) {
      body.AddTitle(T_("programs_approval_says", "What you approve"));
      auto* card = body.AddGroup();
      std::set<std::string> said;
      for (const auto& line : lines) {
        if (said.insert(line).second) AddRow(*card, Shown(line));
      }
    }
  }

  std::vector<std::string> keys;
  for (const auto& file : files) keys.push_back(file.key);
  const bool open = shown.review && !shown.review->acting && !shown.review->reviewing && !state.sent;
  into.files.Show(keys, [&](Row& row, size_t index) {
    const auto& file = files[index];
    row.ShowWhole();
    row.SetTitle(JoinFacts({Shown(file.type), StoredSize(file.byte_count)}));
    row.SetNote(Shown(file.key.substr(0, kIdShown)));
    row.SetSwitch(file.included, [this, key = file.key](bool on) {
      const int64_t version = shown_ && shown_->review ? shown_->review->version : 0;
      Act([version, key, on](const Controller& c) { c.setBinary(version, key, on); });
    });
    row.set_sensitive(open);
  });
}

// ---- the foot ----------------------------------------------------------------------------------

// The one action of each step, with why the last one stopped over it.
void ArchiveScreen::DrawFoot(const Snapshot& shown, const ArchiveState& state) {
  std::string problem;
  std::string saved;
  std::vector<FootButton> buttons;
  bool edits = false;
  bool reviews = false;
  const Action done{T_("done", "Done"), [this] {
                      if (const auto back = context().back) back();
                    }};
  if (state.done) {
    if (shares_ || placing_ == Placing::Arrived) {
      buttons.push_back({ButtonKind::Primary, done});
      if (!shares_) {
        saved = Format(T_("programs_saved_file", "Saved, {}"),
                       InSentence(StoredSize(shown.written_byte_count)));
      }
    } else {
      // it is written, and not yet where the person keeps it
      if (placing_ == Placing::Failed)
        problem = NotSavedWords();
      buttons.push_back(
          {ButtonKind::Primary, {ActWords(), [this] { PickPlace(0); }}, placing_ != Placing::Failed});
    }
  } else if (state.step() == ArchiveStep::Proposal && !shown.proposal->accepted) {
    problem = ReviewProblemWords(shown.proposal_problem);
    buttons.push_back({ButtonKind::Secondary,
                       {T_("programs_discard", "Discard"), [this] { AskDiscard(); }, false,
                        !shown.deciding}});
    buttons.push_back({ButtonKind::Primary,
                       {T_("programs_accept", "Accept"),
                        [this, version = shown.proposal->version] {
                          if (!request().isSeen()) return;
                          Act([version](const Controller& c) { c.acceptProposal(version); });
                        },
                        false, shown.proposal->can_accept && !request().isWaiting()},
                       shown.deciding});
  } else if (state.forGoal && !state.proposal && !state.contents) {
    edits = true;
  } else {
    reviews = true;
  }
  problem_.Show(problem);
  saved_->set_text(saved);
  saved_->set_visible(!saved.empty());
  other_.Show(buttons);
  other_.set_visible(!buttons.empty());
  editorFoot_.set_visible(editorFoot_.Show(edits && shown.editor ? &*shown.editor : nullptr,
                                           T_("programs_propose", "Propose changes")));
  auto review = reviews ? shown.review : std::nullopt;
  // no link before the page has said whom it is for
  if (review && !MayLeave(shares_, AudienceOf(shown))) review->can_act = false;
  foot_.set_visible(foot_.Show(review ? &*review : nullptr, ActWords()));
  feet_.set_visible(problem_.get_visible() || saved_->get_visible() || other_.get_visible() ||
                    editorFoot_.get_visible() || foot_.get_visible());
}

// ---- the file ----------------------------------------------------------------------------------

// Where it goes; then the review of `version` is written, or with 0 what is written already
// goes there.
void ArchiveScreen::PickPlace(int64_t version) {
  PickProgramPlace(*this, [this, version, alive = alive()](Glib::RefPtr<Gio::File> place) {
    if (alive.expired()) return;
    place_ = std::move(place);
    placing_ = Placing::None;
    if (version == 0) {
      PlaceFile();
      return;
    }
    file_ = StagedFile::Make();
    if (!file_) {
      problem_.Show(NotSavedWords());
      return;
    }
    Act([version, path = file_->path()](const Controller& c) { c.export_(version, path); });
  });
}

void ArchiveScreen::PlaceFile() {
  if (!file_ || !place_) return;
  placing_ = Placing::Going;
  if (shown_) DrawFoot(*shown_, StateOf(*shown_));
  file_->Place(place_, [this](bool arrived) {
    placing_ = arrived ? Placing::Arrived : Placing::Failed;
    if (shown_) DrawFoot(*shown_, StateOf(*shown_));
    // nothing of it stays here
    if (arrived) file_.reset();
  });
}

}  // namespace urnw::sidecar::bot
