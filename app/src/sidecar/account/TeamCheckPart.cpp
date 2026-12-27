// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/TeamCheckPart.hpp"

#include "I18n.hpp"
#include "sidecar/account/TeamAccessWords.hpp"
#include "sidecar/account/TeamCheckRules.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::account {
namespace {

void SetShown(Gtk::Label& label, const std::string& text) {
  label.set_text(text);
  label.set_visible(!text.empty());
}

std::string KeyOf(const std::optional<urnet::SidecarTeamAccessChoice>& choice) {
  return choice ? choice->key : std::string();
}

int64_t TypedPort(const std::string& typed) {
  return PortOf(typed, urnet::SidecarPortMin, urnet::SidecarPortMax);
}

}  // namespace

// ---- the list to choose from ---------------------------------------------------------

AccessChoiceSheet::AccessChoiceSheet(Gtk::Widget& over)
    : over_(over), inSight_(over, [this](bool shown) {
        if (!shown) sheet_.reset();
      }) {}

void AccessChoiceSheet::Open(Asks asks) {
  asks_ = std::move(asks);
  sheet_ = std::make_unique<LiveSheet>(over_, asks_.title, [this] { Leave(); });
  Gtk::Box& column = sheet_->column();
  search_ = MakeSearch(asks_.search, [this](const std::string& query) {
    if (asks_.onSearch) asks_.onSearch(query);
  });
  search_->set_visible(false);
  column.append(*search_);
  every_ = Gtk::make_managed<KeyedGroup>();
  column.append(*every_);
  none_ = MakeParagraph(T_("bot_agents_no_match", "Nothing here matches."));
  none_->set_visible(false);
  column.append(*none_);
  rows_ = Gtk::make_managed<KeyedGroup>();
  column.append(*rows_);
  more_ = MakeNote(T_("team_rules_more", "There are more. Search to find the rest."));
  more_->set_visible(false);
  column.append(*more_);
  auto* foot = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  Gtk::Button* cancel = MakeButton(
      ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { sheet_->close(); }});
  cancel->set_hexpand(true);
  foot->append(*cancel);
  sheet_->SetFoot(*foot);
  sheet_->present();
}

void AccessChoiceSheet::Show(const std::optional<urnet::SidecarTeamAccessChoiceList>& found,
                             bool more, const std::string& chosen) {
  if (!isOpen()) return;
  std::vector<const urnet::SidecarTeamAccessChoice*> choices;
  std::vector<std::string> keys;
  for (const urnet::SidecarTeamAccessChoice& choice : ValuesOf(found)) {
    if (!asks_.devices && IsDeviceChoice(choice)) continue;
    choices.push_back(&choice);
    keys.push_back(choice.key);
  }
  const bool searches = !search_->get_text().empty();
  // what is found needs no field while all of it is on the screen
  search_->set_visible(more || searches);
  every_->Show(asks_.every.empty() || searches ? std::vector<std::string>{}
                                               : std::vector<std::string>{"every"},
               [this, &chosen](Row& row, size_t) {
                 row.SetTitle(asks_.every);
                 row.SetChoice(chosen.empty());
                 row.OnPress([this] { Choose({}); });
               });
  rows_->Show(keys, [this, &choices, &chosen](Row& row, size_t i) {
    row.SetTitle(ChoiceTitle(*choices[i]));
    row.ShowWhole();
    row.SetNote(ChoiceFacts(*choices[i]));
    row.SetChoice(choices[i]->key == chosen);
    row.OnPress([this, key = choices[i]->key] { Choose(key); });
  });
  none_->set_visible(choices.empty());
  more_->set_visible(more);
}

void AccessChoiceSheet::Choose(const std::string& key) {
  // the row that was pressed is in it, so it is hidden here, and gone with the next one
  sheet_->Finish();
  if (asks_.onChosen) asks_.onChosen(key);
  Leave();
}

// The next choice starts from all of them.
void AccessChoiceSheet::Leave() {
  if (asks_.onSearch) asks_.onSearch({});
}

// ---- the check -----------------------------------------------------------------------

TeamCheckPart::TeamCheckPart(Act act)
    : act_(std::move(act)),
      // names of protocols, the same in every language
      protocol_(T_("team_rules_protocol", "Protocol"),
                {{urnet::SidecarTeamAccessTcp, "TCP"}, {urnet::SidecarTeamAccessUdp, "UDP"}},
                [this](const std::string& id) {
                  act_([id](const Controller& c) { c.setProtocol(id); });
                }),
      port_(T_("approval_field_port", "Port"), LineField::Kind::Number),
      choices_(*this) {
  AddNote(T_("team_rules_check_about",
             "See whether a role, group, tag or device can reach a port on a device. The answer "
             "follows the access rules this device last checked."));
  AddCard(who_);
  same_ = AddNote(T_("team_rules_check_same", "Choose two different devices."));
  AddTitle(T_("team_rules_protocol", "Protocol"));
  AddBlock(protocol_);
  AddBlock(port_);
  port_.onEdit = [this](const std::string& typed) {
    const int64_t port = TypedPort(typed);
    if (port != check_.port) act_([port](const Controller& c) { c.setPort(port); });
    ShowPort();
  };
  port_.onLeave = [this] {
    portLeft_ = true;
    ShowPort();
  };
  port_.onEnter = [this] { Check(); };
  answerTitle_ = AddTitle({});
  reason_ = MakeParagraph({});
  AddBlock(*reason_);
  AddCard(device_);
  ruleTitle_ = AddTitle({});
  AddCard(rule_);
  about_ = AddNote(T_("team_rules_about_role",
                      "This answer is for someone who has only this role, group or tag. Others "
                      "that they have can let them reach more."));
  asOf_ = AddNote({});
}

void TeamCheckPart::Show(const urnet::SidecarTeamAccessCheck& check) {
  check_ = check;
  if (!filled_) {
    filled_ = true;
    if (0 < check_.port) port_.Fill(std::to_string(check_.port));
  }
  who_.Show({"asker", "host"}, [this](Row& row, size_t i) {
    const auto& chosen = i == 0 ? check_.asker : check_.host;
    row.SetTitle(i == 0 ? T_("team_rules_check_who", "Who")
                        : T_("team_rules_check_host", "Device to reach"));
    row.SetGo(chosen ? ChoiceTitle(*chosen) : std::string(T_("cloud_choose", "Choose")));
    row.OnPress([this, i] { Choose(i == 0 ? Choosing::Asker : Choosing::Host); });
  });
  same_->set_visible(check_.asker && check_.host && check_.asker->key == check_.host->key);
  protocol_.Set(check_.protocol_id);
  ShowPort();
  ShowAnswer();
  ShowChoices();
}

void TeamCheckPart::ShowPort() {
  const std::string typed = port_.text();
  port_.SetWrong(portLeft_ && !typed.empty() && TypedPort(typed) == 0,
                 T_("vless_error_port_invalid", "Enter a port from 1 to 65535."));
}

void TeamCheckPart::ShowAnswer() {
  const bool done = check_.state_id == urnet::SidecarTeamAccessCheckDone;
  const std::string answer = done ? AnswerWords(check_.answer_id) : std::string();
  SetShown(*answerTitle_, answer);
  if (!answer.empty() && said_ != answer) Announce(*this, answer);
  said_ = answer;
  SetShown(*reason_, done ? AnswerReason(check_) : std::string());
  FactsCard::Facts device;
  if (const auto& out = check_.of_host ? check_.host : check_.asker; done && out) {
    if (const std::string words = DeviceOutWords(check_.reason_id); !words.empty())
      device.emplace_back(ChoiceTitle(*out), words);
  }
  device_.Show(device);
  const bool rule = done && check_.rule;
  SetShown(*ruleTitle_, rule ? RuleTitle(*check_.rule) : std::string());
  rule_.Show(rule ? RuleFacts(*check_.rule) : AccessFacts{});
  about_->set_visible(done && check_.asker && !IsDeviceChoice(*check_.asker));
  SetShown(*asOf_, done && 0 < check_.as_of_millis
                       ? Format(T_("go_app_last_seen", "As of {}"), DayAndTime(check_.as_of_millis))
                       : std::string());
}

void TeamCheckPart::Choose(Choosing what) {
  choosing_ = what;
  const bool asker = what == Choosing::Asker;
  AccessChoiceSheet::Asks asks;
  asks.title = asker ? T_("team_rules_check_who", "Who")
                     : T_("team_rules_check_host", "Device to reach");
  asks.search = asker ? T_("team_rules_check_search", "Search roles, groups, tags and devices")
                      : T_("bridge_search_devices", "Search devices");
  asks.onSearch = [this, asker](const std::string& query) {
    act_([asker, query](const Controller& c) {
      asker ? c.setAskerQuery(query) : c.setHostQuery(query);
    });
  };
  asks.onChosen = [this, asker](const std::string& key) {
    act_([asker, key](const Controller& c) { asker ? c.setAsker(key) : c.setHost(key); });
  };
  choices_.Open(std::move(asks));
  ShowChoices();
}

void TeamCheckPart::ShowChoices() {
  const bool asker = choosing_ == Choosing::Asker;
  choices_.Show(asker ? check_.askers : check_.hosts,
                asker ? check_.more_askers : check_.more_hosts,
                KeyOf(asker ? check_.asker : check_.host));
}

void TeamCheckPart::Check() {
  portLeft_ = true;
  ShowPort();
  if (check_.can_check) act_([](const Controller& c) { c.check(); });
}

FootButton TeamCheckPart::Run() {
  return {ButtonKind::Primary,
          {T_("team_rules_check_run", "Check"), [this] { Check(); }, false, check_.can_check},
          check_.state_id == urnet::SidecarTeamAccessCheckChecking};
}

std::string TeamCheckPart::FootWords() const {
  return check_.state_id == urnet::SidecarTeamAccessCheckFailed
             ? T_("team_rules_check_failed", "This couldn’t be checked. Try again.")
             : "";
}

}  // namespace urnw::sidecar::account
