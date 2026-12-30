// A public name's sign-in (BR5): who gets in, which paths ask, who is invited, and who
// pays for the data. What the person changes collects until Save, which asks once and
// tells what became of each part.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <cstdlib>

#include "ExternalLaunch.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarBridgeSignInViewController;
using Snapshot = urnet::SidecarBridgeSignInSnapshot;
using RouteRow = urnet::SidecarBridgeSignInRoute;
using Save = urnet::SidecarBridgeSignInSave;
using Part = urnet::SidecarBridgeSignInPart;

// what the visitor's app receives, told in full in the docs
constexpr const char* kVisitorClaims = "https://ur.io/docs/sign-in-with-urnetwork#visitor-tokens";

std::string PaysWords(const std::string& id) {
  if (id == urnet::SidecarBridgePayAsk) return T_("bridge_visitor_ask", "Ask");
  if (id == urnet::SidecarBridgePayRequired) return T_("bridge_visitor_required", "Required");
  return T_("off", "Off");
}

std::string ModeWords(const std::string& id) {
  if (id == urnet::SidecarBridgeRouteRequired) return T_("bridge_visitor_required", "Required");
  if (id == urnet::SidecarBridgeRouteOptional) return T_("bridge_visitor_optional", "Optional");
  if (id == urnet::SidecarBridgeRoutePublic) return T_("bridge_visitor_public", "Public");
  return {};
}

// Why who gets in can't be changed here, "" where it can.
std::string FixedWords(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarBridgeFixedNotPublisher)
    return T_("bridge_visitor_publisher", "Change sign-in on the device publishing this name.");
  if (id == urnet::SidecarBridgeFixedNotGranted)
    return T_("bridge_visitor_grant",
              "Review and save sign-in to request approval for the new routes.");
  if (id == urnet::SidecarBridgeFixedExpired) return T_("claim_expired", "Expired");
  return T_("bridge_publish_unavailable", "Publishing consent could not be verified");
}

// Why the paths and the invites aren't this person's to change here.
std::string RulesWords(const std::string& id) {
  if (id == urnet::SidecarBridgeRulesRole)
    return T_("team_reason_role", "Your role doesn’t include this.");
  return T_("bridge_visitor_writer",
            "Only a configuration writer can change routes and invitations.");
}

std::string FieldWords(const std::string& id) {
  if (id == urnet::SidecarBridgeFieldHeld) return T_("bridge_field_held", "Already in the list.");
  if (id == urnet::SidecarBridgeFieldFull) return T_("bridge_field_full", "This list is full.");
  return T_("bridge_field_invalid", "Check what you typed.");
}

std::string PartWords(const std::string& id) {
  if (id == urnet::SidecarBridgePartInvites)
    return T_("bridge_visitor_invited", "Invited accounts");
  if (id == urnet::SidecarBridgePartRoutes) return T_("bridge_visitor_routes", "Route prefixes");
  return T_("bridge_visitor_sign_in", "Sign in with URnetwork");
}

// A choice whose options are the same while `made` is, and which nothing answers while it
// can't be changed.
class ChoiceSlot : public Gtk::Box {
 public:
  ChoiceSlot() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {}

  void Show(const Glib::ustring& name, const std::vector<Option>& options,
            const std::string& chosen, bool free, std::function<void(const std::string&)> choose) {
    choose_ = std::move(choose);
    std::string made;
    for (const Option& option : options) made += option.id + "\n";
    if (made != made_) {
      made_ = made;
      if (choice_) remove(*choice_);
      choice_ = Gtk::make_managed<Choice>(name, options, [this](const std::string& id) {
        if (choose_) choose_(id);
      });
      append(*choice_);
    }
    choice_->Set(chosen);
    choice_->set_sensitive(free);
    set_visible(true);
  }

 private:
  Choice* choice_ = nullptr;
  std::string made_;
  std::function<void(const std::string&)> choose_;
};

// A field for one more: what was typed stays until it was taken.
class AddField : public Gtk::Box {
 public:
  AddField(const Glib::ustring& label, LineField::Kind kind,
           std::function<void(const std::string&)> add)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 8), field_(label, kind), add_(std::move(add)) {
    append(field_);
    button_ = MakeButton(ButtonKind::Secondary, {T_("add", "Add"), [this] { Add(); }});
    button_->set_halign(Gtk::Align::START);
    button_->set_sensitive(false);
    field_.onEdit = [this](const std::string& text) {
      button_->set_sensitive(!TrimWhitespace(text).empty());
    };
    field_.onEnter = [this] { Add(); };
    append(*button_);
  }

  void Show(bool shown, size_t held, const std::string& errorId) {
    set_visible(shown);
    if (held != held_) {
      held_ = held;
      field_.Clear();
      button_->set_sensitive(false);
    }
    field_.SetWrong(!errorId.empty(), FieldWords(errorId));
  }

 private:
  void Add() {
    if (const std::string text = field_.text(); !TrimWhitespace(text).empty()) add_(text);
  }

  LineField field_;
  const std::function<void(const std::string&)> add_;
  Gtk::Button* button_ = nullptr;
  size_t held_ = 0;
};

class BridgeSignInScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit BridgeSignInScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("bridge_visitor_sign_in", "Sign in with URnetwork")),
        save_(*this) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    column().AddCard(dropped_);
    column().AddCard(pending_);
    column().AddCard(signIn_);
    column().AddCard(audience_);
    paysTitle_ = column().AddTitle(T_("bridge_visitor_pays", "Visitors pay for data"));
    column().AddBlock(pays_);
    routesTitle_ = column().AddTitle(T_("bridge_visitor_routes", "Route prefixes"));
    column().AddCard(routes_);
    column().AddBlock(addRoute_);
    invitedTitle_ = column().AddTitle(T_("bridge_visitor_invited", "Invited accounts"));
    column().AddCard(invites_);
    column().AddBlock(addInvite_);
    writer_ = column().AddNote({});
    column().AddCard(token_);
    // "443 app.example"
    const std::string& argument = route().argument;
    const size_t space = argument.find(' ');
    const int64_t port = std::strtoll(argument.c_str(), nullptr, 10);
    const std::string host = space == std::string::npos ? "" : argument.substr(space + 1);
    Open([host, port](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openBridgeSignInViewController(api, host, port);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadView view = ReadViewFor(
        snapshot, ReadWords{T_("bridge_no_matching", "No matching published endpoints."),
                            T_("bridge_list_unavailable", "Device list unavailable")});
    read_.Show(view);
    const Snapshot none;
    const bool shown = snapshot && view.body == ReadBody::Content;
    const Snapshot& now = shown ? *snapshot : none;
    if (snapshot && !snapshot->host.empty()) SetTitle(Outside(snapshot->host));
    dropped_.Show(now.edit_dropped ? RefusalText(urnet::SidecarTeamErrorChanged, {})
                                   : std::string());
    // turned off, and who was connected goes on paying until our server has ended it
    pending_.Show(now.charges_pending ? PendingWords() : std::string());
    ShowSignIn(now, shown);
    ShowRoutes(now);
    ShowInvites(now);
    writer_->set_text(RulesWords(now.rules_reason_id));
    writer_->set_visible(shown && !now.can_edit_rules);
    token_.Show(now.sign_in_on ? std::vector<std::string>{"token"} : std::vector<std::string>{},
                [](Row& row, size_t) {
                  row.SetTitle(T_("learn_more", "Learn more"));
                  row.SetNote(T_("bridge_visitor_token",
                                 "The app receives a bearer JWT with the visitor’s user ID, "
                                 "network ID and name, and the client ID when present."));
                  row.SetNoteLines(-1);
                  row.SetGo();
                  row.OnPress([] { ext_launch::OpenUri(kVisitorClaims); });
                });
    std::vector<FootButton> foot;
    if (snapshot && snapshot->edited) {
      foot.push_back({ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] {
                                                Act([](const Controller& c) { c.revertEdits(); });
                                              }}});
    }
    if (snapshot && (snapshot->edited || snapshot->charges_pending)) {
      foot.push_back(
          {ButtonKind::Primary,
           {T_("save", "Save"), [this] { Act([](const Controller& c) { c.openSave(); }); }, false,
            snapshot->can_save}});
    }
    ShowFoot(foot);
    ShowSave(snapshot ? snapshot->save : std::nullopt);
  }

 private:
  void ShowSignIn(const Snapshot& now, bool shown) {
    const std::string fixed = FixedWords(now.fixed_id);
    const bool free = now.fixed_id.empty();
    signIn_.Show(shown ? std::vector<std::string>{"sign-in"} : std::vector<std::string>{},
                 [&](Row& row, size_t) {
                   row.SetTitle(T_("bridge_visitor_sign_in", "Sign in with URnetwork"));
                   row.SetNoteLines(-1);
                   row.SetNote(fixed);
                   row.SetSwitch(now.sign_in_on, [this](bool on) {
                     Act([on](const Controller& c) { c.setSignInOn(on); });
                   });
                   row.set_sensitive(free);
                 });
    std::vector<std::string> audiences;
    if (shown && now.sign_in_on) {
      audiences = {urnet::SidecarBridgeAudienceMembers, urnet::SidecarBridgeAudienceDevices,
                   urnet::SidecarBridgeAudienceAccounts, urnet::SidecarBridgeAudienceInvited};
    } else if (shown) {
      audiences = {urnet::SidecarBridgeAudienceLink, urnet::SidecarBridgeAudiencePublic};
    }
    audience_.Show(audiences, [&](Row& row, size_t i) {
      row.SetTitle(BridgeAudience(audiences[i]));
      row.SetChoice(audiences[i] == now.audience_id);
      row.set_sensitive(free);
      row.OnPress(
          [this, id = audiences[i]] { Act([id](const Controller& c) { c.setAudience(id); }); });
    });
    paysTitle_->set_visible(now.sign_in_on);
    pays_.set_visible(now.sign_in_on);
    if (now.sign_in_on) {
      std::vector<Option> pays;
      for (const char* id : {urnet::SidecarBridgePayOff, urnet::SidecarBridgePayAsk,
                             urnet::SidecarBridgePayRequired})
        pays.push_back({id, PaysWords(id)});
      pays_.Show(T_("bridge_visitor_pays", "Visitors pay for data"), pays, now.visitors_pay_id,
                 free, [this](const std::string& id) {
                   Act([id](const Controller& c) { c.setVisitorsPay(id); });
                 });
    }
  }

  void ShowRoutes(const Snapshot& now) {
    static const std::vector<RouteRow> none;
    const auto& routes = now.sign_in_on ? ValuesOf(now.routes) : none;
    std::vector<std::string> keys;
    for (const RouteRow& each : routes) keys.push_back(each.prefix);
    routesTitle_->set_visible(now.sign_in_on);
    routes_.Show(keys, [&](Row& row, size_t i) {
      row.SetTitle(Outside(routes[i].prefix));
      row.ShowWhole();
      row.SetNote(ModeWords(routes[i].mode_id));
      if (!now.can_edit_rules) {
        row.SetValue({});
        return;
      }
      std::vector<Action> menu;
      for (const char* mode : {urnet::SidecarBridgeRouteRequired, urnet::SidecarBridgeRouteOptional,
                               urnet::SidecarBridgeRoutePublic}) {
        if (routes[i].mode_id == mode) continue;
        menu.push_back(
            {ModeWords(mode), [this, prefix = keys[i], mode = std::string(mode)] {
               Act([prefix, mode](const Controller& c) { c.setRouteMode(prefix, mode); });
             }});
      }
      if (!routes[i].fixed)
        menu.push_back({T_("remove", "Remove"),
                        [this, prefix = keys[i]] {
                          Act([prefix](const Controller& c) { c.removeRoute(prefix); });
                        },
                        true});
      row.SetMenu(menu);
    });
    addRoute_.Show(now.sign_in_on && now.can_edit_rules, routes.size(), now.route_error_id);
  }

  void ShowInvites(const Snapshot& now) {
    const bool invites = now.sign_in_on && now.audience_id == urnet::SidecarBridgeAudienceInvited;
    std::vector<std::string> keys;
    if (invites) {
      for (const auto& invite : ValuesOf(now.invites)) keys.push_back(invite.email);
    }
    invitedTitle_->set_visible(invites);
    invites_.Show(keys, [&](Row& row, size_t i) {
      row.SetTitle(Outside(keys[i]));
      row.ShowWhole();
      if (now.can_edit_rules) {
        row.SetAction({T_("remove", "Remove"),
                       [this, email = keys[i]] {
                         Act([email](const Controller& c) { c.removeInvite(email); });
                       },
                       true});
      } else {
        row.SetValue({});
      }
    });
    addInvite_.Show(invites && now.can_edit_rules, keys.size(), now.invite_error_id);
  }

  // The save, asked first with each part of it, and then what became of each where it
  // isn't done at once.
  void ShowSave(const std::optional<Save>& save) {
    if (!save || save->state_id == urnet::SidecarBridgeStepDone) {
      save_.Show(std::nullopt);
      if (save) Act([id = save->id](const Controller& c) { c.closeSave(id); });
      return;
    }
    const std::string& state = save->state_id;
    const bool asked = state != urnet::SidecarBridgeStepConfirm;
    const bool works = state == urnet::SidecarBridgeStepWorking;
    const bool again = !asked || works || state == urnet::SidecarBridgeSaveApproval ||
                       state == urnet::SidecarBridgeSaveCharges;
    ActSheet::Face face;
    const int64_t id = face.id = save->id;
    // its parts are told of anew with each step
    face.phase = state;
    for (const Part& part : ValuesOf(save->parts)) face.phase += " " + part.id + part.state_id;
    face.title = T_("bridge_visitor_sign_in", "Sign in with URnetwork");
    if (again) {
      face.act = Action{T_("save", "Save"),
                        [this, id] { Act([id](const Controller& c) { c.confirmSave(id); }); },
                        save->ends_charges};
      face.busy = works;
    }
    face.left = [this, id] { Act([id](const Controller& c) { c.closeSave(id); }); };
    if (!save_.Show(face)) return;
    Gtk::Box& words = save_.column();
    words.append(*MakeParagraph(SaveWords(*save)));
    auto* parts = Gtk::make_managed<Group>();
    for (const Part& part : ValuesOf(save->parts)) {
      auto* row = Gtk::make_managed<Row>();
      row->SetTitle(PartWords(part.id));
      // nothing while it is asked: the parts are what the save would change
      if (asked) ShowPart(*row, part.state_id);
      parts->Add(*row);
    }
    words.append(*parts);
    if (!save->approval_id.empty())
      words.append(*MakeNote(
          Format(T_("bridge_visitor_approval_command", "ur approve · {}"), save->approval_id)));
  }

  static std::string PendingWords() {
    return T_("bridge_visitor_pending",
              "Visitor payments are still ending. Review and save again to finish.");
  }

  static std::string SaveWords(const Save& save) {
    if (save.state_id == urnet::SidecarBridgeSaveApproval)
      return T_("waiting_for_approval", "Waiting for approval");
    if (save.state_id == urnet::SidecarBridgeSaveCharges) return PendingWords();
    if (save.state_id == urnet::SidecarBridgeStepChanged)
      return RefusalText(urnet::SidecarTeamErrorChanged, {});
    if (save.state_id == urnet::SidecarBridgeStepFailed)
      return T_("connected_apps_unconfirmed", "Couldn’t confirm the change");
    if (save.ends_charges)
      return T_("bridge_visitor_cutover", "This ends data payments for all visitors to this name.");
    return T_("bridge_save_effect", "Visitors get the new rules at once.");
  }

  static void ShowPart(Row& row, const std::string& state) {
    if (state == urnet::SidecarBridgeStepWorking) {
      row.SetBusy(true);
    } else if (state == urnet::SidecarBridgeStepDone) {
      row.SetStatus(Dot::Good, T_("bridge_visitor_saved", "Saved"));
    } else if (state == urnet::SidecarBridgeSaveApproval ||
               state == urnet::SidecarBridgeSaveCharges) {
      row.SetStatus(Dot::Waiting, T_("network_menu_badge_waiting", "Waiting"));
    } else {
      row.SetStatus(Dot::Idle, T_("bridge_part_unsaved", "Not saved"));
    }
  }

  HeadRead read_;
  MessageCard dropped_;
  MessageCard pending_;
  KeyedGroup signIn_;
  KeyedGroup audience_;
  Gtk::Label* paysTitle_ = nullptr;
  ChoiceSlot pays_;
  Gtk::Label* routesTitle_ = nullptr;
  KeyedGroup routes_;
  AddField addRoute_{
      T_("bridge_visitor_path", "Path, such as /admin"), LineField::Kind::Address,
      [this](const std::string& text) { Act([text](const Controller& c) { c.addRoute(text); }); }};
  Gtk::Label* invitedTitle_ = nullptr;
  KeyedGroup invites_;
  AddField addInvite_{T_("site_app_email", "Email"), LineField::Kind::Email,
                      [this](const std::string& text) {
                        Act([text](const Controller& c) { c.addInvites(text); });
                      }};
  Gtk::Label* writer_ = nullptr;
  KeyedGroup token_;
  ActSheet save_;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.host = "demo.northwind.example";
  snapshot.can_edit_rules = snapshot.sign_in_on = snapshot.edited = snapshot.can_save = true;
  snapshot.audience_id = urnet::SidecarBridgeAudienceInvited;
  snapshot.visitors_pay_id = urnet::SidecarBridgePayAsk;
  snapshot.routes.emplace();
  for (const auto& [prefix, mode] : std::vector<std::pair<const char*, const char*>>{
           {"/", urnet::SidecarBridgeRouteRequired},
           {"/healthz", urnet::SidecarBridgeRoutePublic}}) {
    RouteRow each;
    each.prefix = prefix;
    each.mode_id = mode;
    each.fixed = std::string(prefix) == "/";
    snapshot.routes->push_back(each);
  }
  urnet::SidecarBridgeSignInInvite invite;
  invite.email = "dana@northwind.example";
  snapshot.invites = {invite};
  return snapshot;
}

Snapshot SampleSave(const char* state) {
  Snapshot snapshot = Sample();
  snapshot.save = Save{};
  snapshot.save->id = 1;
  snapshot.save->state_id = state;
  const auto part = [](const char* id, const char* to) {
    Part made;
    made.id = id;
    made.state_id = to;
    return made;
  };
  snapshot.save->parts = {part(urnet::SidecarBridgePartInvites, urnet::SidecarBridgeStepDone),
                          part(urnet::SidecarBridgePartRoutes, state),
                          part(urnet::SidecarBridgePartSignIn, "left")};
  if (std::string(state) == urnet::SidecarBridgeSaveApproval)
    snapshot.save->approval_id = "ap_2f6c1b7e";
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<BridgeSignInScreen>(sample)});
  };
  add("bridge-sign-in", Sample());
  Snapshot fixed = Sample();
  fixed.edited = fixed.can_edit_rules = false;
  fixed.fixed_id = urnet::SidecarBridgeFixedNotPublisher;
  add("bridge-sign-in-fixed", fixed);
  Snapshot open = Sample();
  open.sign_in_on = false;
  open.audience_id = urnet::SidecarBridgeAudienceLink;
  add("bridge-sign-in-off", open);
  Snapshot pending = Sample();
  pending.edited = false;
  pending.charges_pending = true;
  pending.visitors_pay_id = urnet::SidecarBridgePayOff;
  add("bridge-sign-in-pending", pending);
  add("bridge-save", SampleSave(urnet::SidecarBridgeStepConfirm));
  add("bridge-save-approval", SampleSave(urnet::SidecarBridgeSaveApproval));
}
#endif

}  // namespace

void AddBridgeSignIn(Areas& areas) {
  areas.AddScreen(kBridgeSignIn, MakesScreen<BridgeSignInScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
