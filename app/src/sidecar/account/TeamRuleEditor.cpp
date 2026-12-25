// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/TeamRuleEditor.hpp"

#include <cstdio>

#include "I18n.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/account/TeamAccessWords.hpp"
#include "sidecar/account/TeamRuleRules.hpp"
#include "sidecar/account/TeamRuleWords.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "sidecar/bot/programs/FormParts.hpp"

namespace urnw::sidecar::account {
namespace {

using Editor = urnet::SidecarTeamRuleEditor;

constexpr const char* kNever = "never";
constexpr const char* kDate = "date";

void SetShown(Gtk::Label& label, const std::string& text) {
  label.set_text(text);
  label.set_visible(!text.empty());
}

Glib::ustring FieldTitle(const std::string& id) {
  if (id == urnet::SidecarTeamRuleFieldFrom) return T_("approval_field_from", "From");
  if (id == urnet::SidecarTeamRuleFieldTo) return T_("approval_field_reaches", "Can reach");
  if (id == urnet::SidecarTeamRuleFieldAllow) return T_("approval_field_allows", "Allows");
  if (id == urnet::SidecarTeamRuleFieldPorts) return T_("approval_field_ports", "Ports");
  if (id == urnet::SidecarTeamRuleFieldVia) return T_("team_rules_via", "Only through");
  if (id == urnet::SidecarTeamRuleFieldApprovers)
    return T_("team_rules_approvers", "Who can approve");
  if (id == urnet::SidecarTeamRuleFieldCount)
    return T_("team_rules_approvals_needed", "Approvals needed");
  if (id == urnet::SidecarTeamRuleFieldMaxDuration) return T_("team_rules_at_most", "For at most");
  return T_("expires", "Expires");
}

// The entries of a field that has a list of them, null for another.
const std::optional<urnet::SidecarTeamRulePartList>* PartsOf(const Editor& editor,
                                                            const std::string& id) {
  if (id == urnet::SidecarTeamRuleFieldFrom) return &editor.from;
  if (id == urnet::SidecarTeamRuleFieldTo) return &editor.to;
  if (id == urnet::SidecarTeamRuleFieldPorts) return &editor.ports;
  if (id == urnet::SidecarTeamRuleFieldVia) return &editor.via;
  if (id == urnet::SidecarTeamRuleFieldApprovers) return &editor.approvers;
  return nullptr;
}

std::string WaysOn(const Editor& editor) {
  urnet::StringList on;
  for (const urnet::SidecarTeamRuleWay& way : ValuesOf(editor.ways)) {
    if (way.on) on.push_back(way.way_id);
  }
  return WaysLine(on);
}

std::string DayOf(int64_t millis) {
  const auto day = millis <= 0 ? Glib::DateTime::create_now_local()
                               : Glib::DateTime::create_now_local(millis / 1000);
  return day.format("%Y-%m-%d").raw();
}

// The end of that day here, 0 for a text that is no day.
int64_t EndOf(const std::string& day) {
  int year = 0;
  int month = 0;
  int at = 0;
  if (std::sscanf(day.c_str(), "%4d-%2d-%2d", &year, &month, &at) != 3) return 0;
  const auto end = Glib::DateTime::create_local(year, month, at, 23, 59, 0);
  return end ? end.to_unix() * 1000 : 0;
}

}  // namespace

// ---- entries, and more to choose ---------------------------------------------------------

PartsSheet::PartsSheet(Gtk::Widget& over)
    : over_(over), inSight_(over, [this](bool shown) {
        if (!shown) sheet_.reset();
      }) {}

void PartsSheet::Open(Asks asks) {
  asks_ = std::move(asks);
  sheet_ = std::make_unique<LiveSheet>(over_, asks_.title, [this] {
    // the next one starts from all of them
    if (asks_.onSearch) asks_.onSearch({});
  });
  Gtk::Box& column = sheet_->column();
  held_ = Gtk::make_managed<KeyedGroup>();
  column.append(*held_);
  search_ = MakeSearch(asks_.search, [this](const std::string& query) {
    if (asks_.onSearch) asks_.onSearch(query);
  });
  search_->signal_activate().connect([this] {
    if (const std::string typed = search_->get_text(); !typed.empty()) asks_.onAdd(typed);
  });
  column.append(*search_);
  refused_ = Gtk::make_managed<Why>();
  column.append(*refused_);
  choices_ = Gtk::make_managed<KeyedGroup>();
  column.append(*choices_);
  none_ = MakeParagraph({});
  column.append(*none_);
  more_ = MakeNote(T_("team_rules_more", "There are more. Search to find the rest."));
  column.append(*more_);
  sheet_->SetFoot({T_("done", "Done"), [this] { sheet_->close(); }});
  sheet_->present();
}

void PartsSheet::Show(const Found& found) {
  if (!isOpen()) return;
  const auto& held = ValuesOf(found.held);
  std::vector<std::string> keys;
  for (const urnet::SidecarTeamRulePart& part : held) keys.push_back(part.text);
  held_->Show(keys, [this, &held](Row& row, size_t i) {
    row.SetTitle(PartTitle(held[i]));
    row.ShowWhole();
    row.SetNote(PartFacts(held[i]));
    if (!bot::FirstDrawn(row)) return;
    row.SetAction({T_("remove", "Remove"), [this, text = held[i].text] { asks_.onRemove(text); }});
  });
  refused_->Show(found.refused);
  const auto& choices = ValuesOf(found.choices);
  keys.clear();
  for (const urnet::SidecarTeamRulePart& part : choices) keys.push_back(part.text);
  choices_->Show(keys, [this, &choices](Row& row, size_t i) {
    row.SetTitle(PartTitle(choices[i]));
    row.ShowWhole();
    row.SetNote(PartFacts(choices[i]));
    if (!bot::FirstDrawn(row)) return;
    row.SetAction({T_("add", "Add"), [this, text = choices[i].text] { Add(text); }});
  });
  SetShown(*none_, choices.empty() ? found.none : std::string());
  more_->set_visible(found.more);
}

void PartsSheet::Add(const std::string& text) {
  asks_.onAdd(text);
  // what was searched is there now
  if (!search_->get_text().empty()) search_->set_text({});
}

// ---- the rule ----------------------------------------------------------------------------

RuleEditorPart::RuleEditorPart(Act act)
    : act_(std::move(act)),
      name_(T_("name_label", "Name")),
      note_(T_("team_rule_note", "Note")),
      parts_(*this),
      inSight_(*this, [this](bool shown) {
        if (shown) return;
        ways_.reset();
        pick_.reset();
        day_.reset();
      }) {
  meanwhile_ = AddNote(T_("team_rule_meanwhile",
                          "Someone else changed this rule meanwhile. Your version is kept beside "
                          "theirs."));
  AddCard(fields_);
  AddBlock(name_);
  AddBlock(note_);
  name_.onEdit = [this](const std::string& text) {
    act_([text](const Controller& c) { c.setRuleName(text); });
  };
  note_.onEdit = [this](const std::string& text) {
    act_([text](const Controller& c) { c.setRuleNote(text); });
  };
  commentTitle_ = AddTitle(T_("team_rule_comment", "Comment in the policy"));
  AddCard(comment_);
  kept_ = AddNote({});
}

void RuleEditorPart::Show(const Editor& editor) {
  editor_ = editor;
  if (filled_ != editor.id) {
    // what is typed after that is the person's
    filled_ = editor.id;
    name_.Fill(editor.name);
    note_.Fill(editor.note);
    ways_.reset();
    pick_.reset();
    day_.reset();
  }
  meanwhile_->set_visible(editor.changed_meanwhile);
  ShowFields();
  commentTitle_->set_visible(!editor.comment.empty());
  comment_.Show(Outside(editor.comment));
  const std::string kept = JoinFacts(PolicyNames(editor.kept_keys));
  SetShown(*kept_,
           kept.empty()
               ? kept
               : Format(T_("team_rule_kept",
                           "The rule also has parts that aren’t shown here. They stay as they "
                           "are: {}"),
                        InSentence(kept)));
  ShowParts();
}

void RuleEditorPart::ShowFields() {
  const bool asks = editor_.kind_id == urnet::SidecarTeamAccessRuleRequest;
  std::vector<std::string> ids = {urnet::SidecarTeamRuleFieldFrom, urnet::SidecarTeamRuleFieldTo,
                                  urnet::SidecarTeamRuleFieldAllow,
                                  urnet::SidecarTeamRuleFieldPorts};
  if (asks) {
    ids.insert(ids.end(), {urnet::SidecarTeamRuleFieldApprovers, urnet::SidecarTeamRuleFieldCount,
                           urnet::SidecarTeamRuleFieldMaxDuration});
  } else {
    ids.push_back(urnet::SidecarTeamRuleFieldVia);
  }
  ids.push_back(urnet::SidecarTeamRuleFieldExpires);
  fields_.Show(ids, [this, &ids](Row& row, size_t i) {
    const std::string& id = ids[i];
    row.SetTitle(FieldTitle(id));
    row.SetNoteLines(-1);
    std::string entries;
    std::string value;
    if (const auto* parts = PartsOf(editor_, id)) {
      entries = PartsLine(*parts);
      if (entries.empty() && id == urnet::SidecarTeamRuleFieldPorts)
        value = T_("team_rule_every_port", "Every port");
    } else if (id == urnet::SidecarTeamRuleFieldAllow) {
      entries = WaysOn(editor_);
    } else if (id == urnet::SidecarTeamRuleFieldCount) {
      value = CountText(editor_.approver_count);
    } else if (id == urnet::SidecarTeamRuleFieldMaxDuration) {
      if (0 < editor_.max_duration_millis) value = LastsText(editor_.max_duration_millis);
    } else {
      value = editor_.expires_millis <= 0 ? std::string(T_("never", "Never"))
                                          : DayAndTime(editor_.expires_millis);
    }
    // a rule may go without the devices that it leads through
    if (entries.empty() && value.empty() && id != urnet::SidecarTeamRuleFieldVia)
      value = T_("cloud_choose", "Choose");
    row.SetNote(entries);
    row.SetGo(value);
    row.OnPress([this, id] { OpenField(id); });
  });
}

void RuleEditorPart::OpenField(const std::string& id) {
  if (PartsOf(editor_, id)) {
    OpenParts(id);
  } else if (id == urnet::SidecarTeamRuleFieldAllow) {
    OpenWays();
  } else if (id == urnet::SidecarTeamRuleFieldCount) {
    OpenPick(FieldTitle(id), {{"1", CountText(1)}, {"2", CountText(2)}},
             std::to_string(editor_.approver_count), [this](const std::string& count) {
               act_([two = count == "2"](const Controller& c) {
                 c.setRuleApproverCount(two ? 2 : 1);
               });
             });
  } else if (id == urnet::SidecarTeamRuleFieldMaxDuration) {
    std::vector<Option> options;
    for (const int64_t lasts :
         LastsOptions(editor_.max_duration_millis, urnet::SidecarTeamRuleNoEnd))
      options.push_back({std::to_string(lasts), LastsText(lasts)});
    OpenPick(FieldTitle(id), options, std::to_string(editor_.max_duration_millis),
             [this](const std::string& lasts) {
               act_([millis = std::stoll(lasts)](const Controller& c) {
                 c.setRuleMaxDuration(millis);
               });
             });
  } else {
    OpenPick(FieldTitle(id),
             {{kNever, T_("never", "Never")}, {kDate, T_("team_rule_date", "Choose a date")}},
             editor_.expires_millis <= 0 ? kNever : kDate, [this](const std::string& chosen) {
               if (chosen == kDate) {
                 OpenDay();
               } else {
                 act_([](const Controller& c) { c.setRuleExpires(0); });
               }
             });
  }
}

void RuleEditorPart::OpenPick(const Glib::ustring& title, const std::vector<Option>& options,
                              const std::string& chosen,
                              std::function<void(const std::string&)> picked) {
  pick_ = std::make_unique<bot::PickSheet>(*this, title, options, chosen, std::move(picked));
  pick_->present();
}

// Over the sheet that it was chosen in, which is still in its press.
void RuleEditorPart::OpenDay() {
  day_ = std::make_unique<bot::DaySheet>(*this, DayOf(editor_.expires_millis),
                                         [this](const std::string& day) {
                                           if (const int64_t end = EndOf(day); 0 < end)
                                             act_([end](const Controller& c) {
                                               c.setRuleExpires(end);
                                             });
                                         });
  day_->present();
}

void RuleEditorPart::OpenParts(const std::string& id) {
  field_ = id;
  PartsSheet::Asks asks;
  asks.title = FieldTitle(id);
  asks.search = id == urnet::SidecarTeamRuleFieldPorts
                    ? T_("team_rule_port_label", "Port or range, such as 8000-8100")
                    : T_("team_rule_search", "Search, or write it as in the policy");
  asks.onSearch = [this, id](const std::string& query) {
    act_([id, query](const Controller& c) { c.setRuleChoices(id, query); });
  };
  asks.onAdd = [this, id](const std::string& text) {
    act_([id, text](const Controller& c) { c.addRulePart(id, text); });
  };
  asks.onRemove = [this, id](const std::string& text) {
    act_([id, text](const Controller& c) { c.removeRulePart(id, text); });
  };
  parts_.Open(std::move(asks));
  act_([id](const Controller& c) { c.setRuleChoices(id, ""); });
  ShowParts();
}

void RuleEditorPart::ShowParts() {
  if (parts_.isOpen()) {
    static const std::optional<urnet::SidecarTeamRulePartList> kNone;
    const auto* held = PartsOf(editor_, field_);
    // the choices of the field before are still there until this one's come
    const bool mine = editor_.choice_field_id == field_;
    const bool searches = mine && !editor_.choice_query.empty();
    const auto& problem = editor_.problem;
    parts_.Show({held ? *held : kNone, mine ? editor_.choices : kNone, mine && editor_.more_choices,
                 searches ? std::string(T_("bot_agents_no_match", "Nothing here matches."))
                          : std::string(),
                 problem && problem->field_id == field_ && !problem->value.empty()
                     ? ProblemWords(*problem)
                     : std::string()});
  }
  if (!ways_ || !ways_->get_visible()) return;
  const auto& ways = ValuesOf(editor_.ways);
  std::vector<std::string> keys;
  for (const urnet::SidecarTeamRuleWay& way : ways) keys.push_back(way.way_id);
  wayRows_->Show(keys, [this, &ways](Row& row, size_t i) {
    row.SetTitle(WayTitle(ways[i].way_id));
    row.ShowWhole();
    row.SetSwitch(ways[i].on, [this, id = ways[i].way_id](bool on) {
      act_([id, on](const Controller& c) { c.setRuleWay(id, on); });
    });
  });
}

void RuleEditorPart::OpenWays() {
  ways_ = std::make_unique<LiveSheet>(*this, FieldTitle(urnet::SidecarTeamRuleFieldAllow), [] {});
  wayRows_ = Gtk::make_managed<KeyedGroup>();
  ways_->column().append(*wayRows_);
  ways_->SetFoot({T_("done", "Done"), [this] { ways_->close(); }});
  ways_->present();
  ShowParts();
}

FootButton RuleEditorPart::Keep() {
  return {ButtonKind::Primary,
          {editor_.row_key.empty() ? T_("add", "Add") : T_("done", "Done"),
           [this] { act_([](const Controller& c) { c.keepRule(); }); }, false, editor_.can_keep}};
}

std::string RuleEditorPart::FootWords() const {
  return editor_.problem ? ProblemWords(*editor_.problem) : std::string();
}

bool RuleEditorPart::isChanged() const {
  if (!editor_.row_key.empty()) return editor_.changed;
  // a new one is thrown away once something was chosen or written
  const auto has = [](const auto& list) { return list && !list->empty(); };
  return !editor_.name.empty() || !editor_.note.empty() || has(editor_.from) || has(editor_.to) ||
         has(editor_.ports) || has(editor_.via) || !WaysOn(editor_).empty();
}

}  // namespace urnw::sidecar::account
