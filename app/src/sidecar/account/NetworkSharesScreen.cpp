// Sharing a device or a service with another network (owner decisions 1434 and 1438): what this
// network gives and what it takes, the invite, the code, and each question before something
// starts or ends. The controller has every rule and picks what is offered; a share starts
// through people's own presses alone. A target's and a network's name are others' words.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/NameParts.hpp"
#include "sidecar/account/StepSheet.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarNetworkSharesViewController;
using Snapshot = urnet::SidecarNetworkSharesSnapshot;
using Share = urnet::SidecarNetworkShare;
using Target = urnet::SidecarNetworkShareTarget;

constexpr const char* kGiven = urnet::SidecarNetworkShareSideGiven;
constexpr const char* kEnd = urnet::SidecarNetworkShareActEnd;
constexpr const char* kWithdraw = urnet::SidecarNetworkShareActWithdraw;
constexpr const char* kRemove = urnet::SidecarNetworkShareActRemove;
constexpr const char* kTurnOn = urnet::SidecarNetworkShareActTurnOn;
constexpr const char* kUse = urnet::SidecarNetworkShareActUse;

// ---- words -------------------------------------------------------------------------------

std::string NetworkOf(const std::string& name) {
  return name.empty() ? std::string(T_("netshare_other_network", "The other network"))
                      : Outside(name);
}

// The name is only what the other network calls itself, so its id stands beside it. "" where
// nobody took the invite.
std::string IdText(const std::string& id) {
  if (id.empty()) return {};
  return Format(T_("netshare_network_id", "Network ID {}"), Outside(id));
}

std::string BlockedText(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarNetworkSharesBlockedNotAdmin)
    return T_("netshare_blocked_not_admin", "Only an admin can share with other networks.");
  if (id == urnet::SidecarNetworkSharesBlockedDevice)
    return T_("netshare_blocked_device", "This device only shows shares. Use another device.");
  if (id == urnet::SidecarNetworkSharesBlockedPlan)
    return T_("netshare_blocked_plan", "Your plan doesn’t include sharing with other networks.");
  return T_("sidecar_state_unavailable", "Not available right now");
}

// Why a share waits, ended or was refused. "" for an id that is not known.
std::string ReasonText(const Share& share) {
  const std::string& id = share.reason_id;
  if (id == urnet::SidecarNetworkShareReasonNoRoom)
    return T_("netshare_reason_no_room", "The other network has no room for it");
  if (id == urnet::SidecarNetworkShareReasonTooLarge)
    return T_("netshare_reason_too_large", "A shared subnet is too large");
  if (id == urnet::SidecarNetworkShareReasonOwnPlan)
    return T_("netshare_reason_own_plan", "Your plan doesn’t include it now");
  if (id == urnet::SidecarNetworkShareReasonOwnStanding)
    return T_("netshare_reason_own_standing", "Your network can’t share right now");
  if (id == urnet::SidecarNetworkShareReasonOtherNetwork)
    return T_("netshare_reason_other_network", "The other network can’t share right now");
  if (id == urnet::SidecarNetworkShareReasonRenewal)
    return Format(T_("netshare_reason_renewal", "Open Sidecar on {}"),
                  InSentence(Outside(share.key_device_name)));
  if (id == urnet::SidecarNetworkShareReasonTime)
    return T_("netshare_reason_time", "Its time is over");
  if (id == urnet::SidecarNetworkShareReasonEndedThere)
    return T_("netshare_reason_ended_there", "The other network ended it");
  if (id == urnet::SidecarNetworkShareReasonEndedHere)
    return share.storage_device_name.empty()
               ? T_("netshare_reason_ended_here_unnamed",
                    "It leaves this list when the device that holds your storage is online")
               : Format(T_("netshare_reason_ended_here", "It leaves this list when {} is online"),
                        InSentence(Outside(share.storage_device_name)));
  if (id == urnet::SidecarNetworkShareReasonMakerLeft)
    return T_("netshare_reason_maker_left", "The person who set it up left your network");
  // paused until they are an admin again
  if (id == "maker_no_admin")
    return T_("netshare_reason_maker_no_admin", "The person who made it isn’t an admin now");
  if (id == "accepter_no_admin")
    return T_("netshare_reason_accepter_no_admin", "The person who accepted it isn’t an admin now");
  if (id == urnet::SidecarNetworkShareReasonAddressesChanged)
    return T_("netshare_reason_addresses_changed",
              "Your network’s addresses changed. Share it again.");
  if (id == urnet::SidecarNetworkShareReasonTargetsGone)
    return T_("netshare_reason_targets_gone", "What was shared isn’t there any more");
  return {};
}

std::string StateText(const Share& share) {
  const std::string& id = share.state_id;
  const std::string network = InSentence(NetworkOf(share.network_name));
  const std::string reason = ReasonText(share);
  const std::string ends = InSentence(DayAndTime(share.ends_at_millis));
  if (id == urnet::SidecarNetworkShareStateInvited)
    return Format(T_("netshare_state_invited",
                     "Waiting for the other network. The code works until {}"),
                  InSentence(DayAndTime(share.invite_ends_at_millis)));
  if (id == urnet::SidecarNetworkShareStateInvitedElsewhere)
    return T_("netshare_state_invited_elsewhere", "Invited on another device. Turn it on there.");
  if (id == urnet::SidecarNetworkShareStateAccepted)
    return Format(T_("netshare_state_accepted", "{} accepted. Check and turn on"), network);
  if (id == urnet::SidecarNetworkShareStateRefused)
    return reason.empty() ? std::string(T_("netshare_state_refused", "Refused")) : reason;
  if (id == urnet::SidecarNetworkShareStateOn)
    return share.side_id == kGiven
               ? Format(T_("netshare_state_on", "On until {}"), ends)
               : Format(T_("netshare_state_on_here", "On for this device until {}"), ends);
  if (id == urnet::SidecarNetworkShareStateUnfinished)
    return T_("netshare_state_unfinished", "Not finished. Enter the code again.");
  if (id == urnet::SidecarNetworkShareStateWaiting)
    return Format(T_("netshare_state_waiting", "Waiting for {} to turn it on"), network);
  if (id == urnet::SidecarNetworkShareStateReady)
    return T_("netshare_state_ready", "Turned on. Not used on this device yet");
  if (id == urnet::SidecarNetworkShareStatePaused)
    return JoinFacts({T_("netshare_state_paused", "Paused"), reason});
  if (id == urnet::SidecarNetworkShareStateEnded)
    return JoinFacts({T_("netshare_state_ended", "Ended"), reason});
  return Outside(id);
}

// "" where it doesn't end by itself soon.
std::string DueText(const Share& share) {
  if (share.due_at_millis <= 0) return {};
  return Format(T_("netshare_due", "Ends {0} unless {1} comes online"),
                InSentence(DayAndTime(share.due_at_millis)),
                InSentence(Outside(share.key_device_name)));
}

// "" for an act that this app doesn't know, which is not offered.
std::string ActText(const std::string& id) {
  if (id == kTurnOn) return T_("netshare_turn_on", "Turn on");
  if (id == kUse) return T_("netshare_use", "Use on this device");
  if (id == kEnd) return T_("netshare_end", "End sharing");
  if (id == kWithdraw) return T_("netshare_withdraw", "Withdraw invite");
  if (id == kRemove) return T_("remove", "Remove");
  return {};
}
bool IsDanger(const std::string& id) { return id == kEnd || id == kWithdraw; }

std::string KindText(const std::string& id) {
  if (id == urnet::SidecarNetworkShareKindDevice) return T_("netshare_kind_device", "Device");
  if (id == urnet::SidecarNetworkShareKindService) return T_("netshare_kind_service", "Service");
  if (id == urnet::SidecarNetworkShareKindSubnet) return T_("netshare_kind_subnet", "Subnet");
  return {};
}

// Its own word, else the device's, else its address.
std::string TargetName(const Target& target) {
  return Outside(!target.name.empty()          ? target.name
                 : !target.device_name.empty() ? target.device_name
                                               : target.address);
}

std::string TargetFacts(const Target& target) {
  const std::string protocol = Glib::ustring(target.protocol).uppercase();
  const std::string name = TargetName(target), device = Outside(target.device_name),
                    address = Outside(target.address);
  return JoinFacts({KindText(target.kind_id), device == name ? "" : device,
                    address == name ? "" : address,
                    Outside(protocol + (protocol.empty() ? "" : " ") + target.ports),
                    target.is_gone ? T_("netshare_target_gone", "Not there any more") : ""});
}

std::string LookText(const std::string& id) {
  if (id == urnet::SidecarNetworkShareLookReading) return T_("netshare_look_reading", "Looking…");
  if (id == urnet::SidecarNetworkShareLookNoCode)
    return T_("netshare_no_code", "This code doesn’t work. Ask for a new one.");
  if (id == urnet::SidecarNetworkShareLookOwn)
    return T_("netshare_look_own", "This code is from your own network.");
  if (id == urnet::SidecarNetworkShareLookNoRoom)
    return T_("netshare_look_no_room",
              "Your network has no room for it. End a share you don’t need.");
  if (id == urnet::SidecarNetworkShareLookTooLarge)
    return T_("netshare_look_too_large",
              "A shared subnet is too large for your network. Ask for a smaller one.");
  if (id == urnet::SidecarNetworkShareLookOffline)
    return T_("netshare_offline", "You are offline. Nothing changed.");
  return {};
}

std::string NoticeText(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarViewUpdateRequired) return OlderProgramLine();
  if (id == urnet::SidecarNetworkShareOutcomeInvited)
    return T_("netshare_notice_invited", "The invite is made");
  if (id == urnet::SidecarNetworkShareOutcomeAccepted)
    return T_("netshare_notice_accepted", "Accepted. The other network turns it on.");
  if (id == urnet::SidecarNetworkShareOutcomeOn) return T_("netshare_notice_on", "Sharing is on");
  if (id == urnet::SidecarNetworkShareOutcomeUsing)
    return T_("netshare_notice_using", "This device can use it now");
  if (id == urnet::SidecarNetworkShareOutcomeEnded)
    return T_("netshare_notice_ended", "Sharing ended");
  if (id == urnet::SidecarNetworkShareOutcomeWithdrawn)
    return T_("netshare_notice_withdrawn", "The invite is withdrawn");
  if (id == urnet::SidecarNetworkShareOutcomeRemoved)
    return T_("netshare_notice_removed", "Removed");
  if (id == urnet::SidecarNetworkShareOutcomeChanged)
    return T_("netshare_notice_changed", "It changed since you saw it. Look again.");
  if (id == urnet::SidecarNetworkShareOutcomeNotConfirmed)
    return T_("netshare_notice_not_confirmed", "Not confirmed. Nothing changed.");
  if (id == urnet::SidecarNetworkShareOutcomeNotAllowed)
    return T_("team_reason_role", "Your role doesn’t include this.");
  if (id == urnet::SidecarNetworkShareOutcomePlan)
    return BlockedText(urnet::SidecarNetworkSharesBlockedPlan);
  if (id == urnet::SidecarNetworkShareOutcomeStorageOffline)
    return T_("unsent_error_holder_offline",
              "The device that holds your storage is offline. Nothing changed.");
  if (id == urnet::SidecarNetworkShareOutcomeStanding)
    return T_("netshare_reason_own_standing", "Your network can’t share right now");
  if (id == urnet::SidecarNetworkShareOutcomeNoRoom ||
      id == urnet::SidecarNetworkShareOutcomeTooLarge ||
      id == urnet::SidecarNetworkShareOutcomeNoCode ||
      id == urnet::SidecarNetworkShareOutcomeOffline)
    return LookText(id);
  if (id == urnet::SidecarNetworkShareOutcomeUnsure)
    return T_("netshare_notice_unsure", "No answer came. The list will show how it went.");
  return T_("storage_act_refused", "That change didn’t go through.");
}

// What URnetwork's servers learn by a step. "" for nothing new.
std::string ServersLearnText(const std::string& id) {
  if (id == urnet::SidecarNetworkShareServersLearnTurnOn)
    return T_("netshare_servers_turn_on",
              "URnetwork’s servers learn that your two networks share, which of your devices "
              "take part and until when. They never learn what is shared.");
  if (id == urnet::SidecarNetworkShareServersLearnUse)
    return T_("netshare_servers_use",
              "URnetwork’s servers learn that this device uses it and until when. They never "
              "learn what is shared.");
  return {};
}

std::string LifetimeText(const std::string& id) {
  if (id == urnet::SidecarNetworkShareLifetimeHour) return T_("filelink_hour", "1 hour");
  if (id == urnet::SidecarNetworkShareLifetimeDay) return T_("filelink_day", "24 hours");
  if (id == urnet::SidecarNetworkShareLifetimeWeek) return T_("filelink_week", "7 days");
  if (id == urnet::SidecarNetworkShareLifetimeMonth) return T_("filelink_month", "30 days");
  return {};
}

// All targets of a question or a page: what is decided on is never cut.
Gtk::Widget* MakeTargets(const std::vector<Target>& targets) {
  auto* card = Gtk::make_managed<Group>();
  for (const Target& target : targets) {
    auto* row = Gtk::make_managed<Row>(TargetName(target));
    row->ShowWhole();
    row->SetNoteLines(-1);
    row->SetNote(TargetFacts(target));
    card->Add(*row);
  }
  return card;
}

// ---- the page ----------------------------------------------------------------------------

class NetworkSharesScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit NetworkSharesScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("netshare_title", "Shared with other networks")),
        draft_(*this),
        invite_(*this),
        look_(*this),
        review_(*this) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddCard(notice_);
    column().AddCard(waiting_);
    column().AddBlock(read_);
    blocked_ = column().AddNote({});
    givenTitle_ = column().AddTitle(T_("netshare_given", "You share"));
    column().AddCard(given_);
    takenTitle_ = column().AddTitle(T_("netshare_taken", "Shared with you"));
    column().AddCard(taken_);
    cut_ = column().AddNote(T_("netshare_cut", "Some shares aren’t shown"));

    // the share's own page covers the list: what came of an act stands there too
    inner().AddCard(innerNotice_);
    inner().AddCard(innerWaiting_);
    network_ = inner().AddNote({});
    inner().AddCard(state_);
    inner().AddCard(due_);
    targetsTitle_ = inner().AddTitle(T_("netshare_targets", "What is shared"));
    inner().AddCard(targets_);
    hereTitle_ = inner().AddTitle(T_("netshare_here", "On this device"));
    inner().AddCard(here_);
    inner().AddCard(report_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openNetworkSharesViewController(api);
    });
  }

#ifdef UR_DEVELOPER_SHELL
  // The page with the sheet for another network's code, which the person opens.
  void ShowLookSample(const Snapshot& sample) {
    OpenLook();
    ShowSample(sample);
  }
#endif

 protected:
  void Draw(const Snapshot* snapshot) override {
    read_.Show(ReadViewFor(
        snapshot,
        ReadWords{T_("netshare_empty", "Nothing is shared with another network"), {}}));
    const Snapshot none;
    const Snapshot& now = snapshot ? *snapshot : none;
    const bool shows = now.read && WasRead(*now.read);
    if (now.selected_gone) {
      goneShown_ = true;
      Act([](const Controller& c) { c.select(std::string()); });
    } else if (now.selected) {
      goneShown_ = false;
    }
    const std::string outcome =
        now.notice ? NoticeText(now.notice->outcome_id) : std::string();
    const Action gotIt{T_("got_it", "Got it"), [this] {
                         goneShown_ = false;
                         notice_.Show({});
                         innerNotice_.Show({});
                         Act([](const Controller& c) { c.dismissNotice(); });
                       }};
    notice_.Show(outcome.empty() && goneShown_
                     ? std::string(T_("netshare_selected_gone", "This share isn’t there any more"))
                     : outcome,
                 gotIt);
    const std::string waits =
        now.waiting ? std::string(T_("netshare_waiting_approval", "This has to be approved first"))
                    : std::string();
    const Action review{T_("other_device_review", "Review"),
                        [this] { this->context().open(Route{"pending_approvals"}); }};
    waiting_.Show(waits, review);
    // the list says all of it; a share's page only what is about that share, and a sheet only
    // what came of its own step, which names no share
    const std::string open = now.selected ? now.selected->key : std::string();
    const bool ofOpen = now.notice && now.notice->share && !open.empty() &&
                        now.notice->share->key == open;
    innerNotice_.Show(ofOpen ? outcome : std::string(), gotIt);
    innerWaiting_.Show(now.waiting && !open.empty() && now.waiting->key == open ? waits
                                                                                : std::string(),
                       review);
    told_ = now.notice && !now.notice->share ? outcome : std::string();
    // opened from the page of one device or service: once, and only where they may share
    if (shows && !std::exchange(started_, true) && now.may_share && !route().argument.empty())
      Act([key = route().argument](const Controller& c) { c.startShareOf(key); });
    const std::string blocked = shows && !now.may_share ? BlockedText(now.blocked_id) : "";
    blocked_->set_text(blocked);
    blocked_->set_visible(!blocked.empty());
    const auto& given = ValuesOf(now.given);
    const auto& taken = ValuesOf(now.taken);
    ShowShares(given_, *givenTitle_, given);
    ShowShares(taken_, *takenTitle_, taken);
    cut_->set_visible(shows && now.is_cut);
    ShowSelected(now);
    ShowFootOf(now, shows);
    ShowDraft(now);
    ShowInvite(now);
    ShowLook(now);
    ShowReview(now);
  }

 private:
  void ShowShares(KeyedGroup& card, Gtk::Label& title, const std::vector<Share>& shares) {
    std::vector<std::string> keys;
    for (const Share& share : shares) keys.push_back(share.key);
    title.set_visible(!keys.empty());
    card.Show(keys, [&](Row& row, size_t at) {
      const Share& share = shares[at];
      const auto& targets = ValuesOf(share.targets);
      row.ShowWhole();
      // an invite has no network yet
      row.SetTitle(!share.network_name.empty() ? Outside(share.network_name)
                   : targets.empty()           ? NetworkOf({})
                                               : TargetName(targets.front()));
      row.SetNoteLines(-1);
      const std::string network = IdText(share.network_id), due = DueText(share);
      row.SetNote(network + (network.empty() ? "" : "\n") + StateText(share) +
                  (due.empty() ? "" : "\n") + due);
      row.SetGo();
      row.SetBusy(share.is_acting);
      row.SetSelected(share.key == selected_ && !openKey().empty());
      row.OnPress([this, key = share.key] { Act([key](const Controller& c) { c.select(key); }); });
    });
  }

  // ---- one share ----

  void ShowSelected(const Snapshot& now) {
    const bool open = now.selected && !now.selected_gone;
    selected_ = open ? now.selected->key : std::string();
    if (!open) {
      CloseInner();
      return;
    }
    const Share& share = *now.selected;
    network_->set_text(IdText(share.network_id));
    network_->set_visible(!share.network_id.empty());
    state_.Show(StateText(share));
    due_.Show(DueText(share));
    const auto& targets = ValuesOf(share.targets);
    std::vector<std::string> keys;
    std::vector<Target> here;
    for (const Target& target : targets) {
      keys.push_back(target.key);
      if (!target.here_address.empty() && !target.is_gone) here.push_back(target);
    }
    targetsTitle_->set_visible(!keys.empty());
    targets_.Show(keys, [&](Row& row, size_t at) {
      row.ShowWhole();
      row.SetTitle(TargetName(targets[at]));
      row.SetNoteLines(-1);
      row.SetNote(TargetFacts(targets[at]));
    });
    keys.clear();
    for (const Target& target : here) keys.push_back(target.key + " " + target.here_address);
    hereTitle_->set_visible(!keys.empty());
    here_.Show(keys, [&](Row& row, size_t at) {
      ShowCopyRow(row, TargetName(here[at]), here[at].here_address, here[at].here_address,
                  false);
    });
    ShowReportName(report_, urnet::SidecarNameReportPlaceShare, share.network_name,
                   context().open);
    OpenInner("share " + share.key, NetworkOf(share.network_name),
              [this] { Act([](const Controller& c) { c.select(std::string()); }); });
  }

  // In place of the sheet: not within the press, whose button goes with it.
  void ReportFromLook(const std::string& name) {
    Glib::signal_idle().connect_once(sigc::track_object(
        [this, name] {
          look_.sheet().close();
          context().open(ReportNameRoute(urnet::SidecarNameReportPlaceShare, name));
        },
        *this));
  }

  // What the open share offers, in the controller's order, else the two ways in.
  void ShowFootOf(const Snapshot& now, bool shows) {
    std::vector<FootButton> buttons;
    if (!selected_.empty()) {
      for (const std::string& act : ValuesOf(now.selected->act_ids)) {
        const std::string text = ActText(act);
        if (text.empty()) continue;
        const bool starts = act == kTurnOn || act == kUse;
        buttons.push_back({starts ? ButtonKind::Primary : ButtonKind::Secondary,
                           {text,
                            [this, act, key = now.selected->key] {
                              review_.Close();
                              Act([key, act](const Controller& c) { c.ask(key, act); });
                            },
                            IsDanger(act), !now.selected->is_acting}});
      }
      // the one that is less comes first
      std::reverse(buttons.begin(), buttons.end());
    } else if (shows) {
      buttons.push_back({ButtonKind::Secondary,
                         {T_("netshare_enter_code", "Enter a code"), [this] { OpenLook(); }, false,
                          now.may_share}});
      buttons.push_back({ButtonKind::Primary,
                         {T_("netshare_share", "Share something"),
                          [this] {
                            draft_.Close();
                            Act([](const Controller& c) { c.startShare(); });
                          },
                          false,
                          now.may_share}});
    }
    ShowFoot(buttons);
  }

  // ---- what to share ----

  void ShowDraft(const Snapshot& now) {
    if (!now.draft) {
      draft_.Close();
      return;
    }
    const auto& draft = *now.draft;
    const bool made = draft_.Open(T_("netshare_pick", "What do you share?"), [this] {
      Act([](const Controller& c) { c.cancelShare(); });
    });
    if (made) {
      Gtk::Box& words = draft_.column();
      search_ = MakeSearch(T_("netshare_search", "Search devices and services"),
                           [this](const std::string& text) {
                             Act([text](const Controller& c) { c.setTargetQuery(text); });
                           });
      words.append(*search_);
      reading_ = Gtk::make_managed<HeadRead>();
      words.append(*reading_);
      candidates_ = Gtk::make_managed<KeyedGroup>();
      words.append(*candidates_);
      draftWhy_ = Gtk::make_managed<Why>();
      words.append(*draftWhy_);
      draft_.SetAct(T_("netshare_make_code", "Make the code"), false);
    }
    search_->set_visible(draft.size_id == urnet::SidecarSizeLarge);
    const auto& candidates = ValuesOf(draft.candidates);
    ReadView read;
    if (!draft.is_reading) {
      read.body = candidates.empty() ? ReadBody::Message : ReadBody::Content;
      read.message = draft.query.empty()
                         ? T_("netshare_none",
                              "There is nothing to share yet. Open Bridge on a computer of yours and "
                              "let your other devices see it.")
                         : T_("bridge_no_matching", "No matching published endpoints.");
    }
    reading_->Show(read);
    std::vector<std::string> keys;
    for (const Target& target : candidates) keys.push_back(target.key);
    candidates_->Show(keys, [&](Row& row, size_t at) {
      const Target& target = candidates[at];
      row.ShowWhole();
      row.SetTitle(TargetName(target));
      row.SetNoteLines(-1);
      row.SetNote(TargetFacts(target));
      row.SetSwitch(target.is_on, [this, key = target.key](bool on) {
        Act([key, on](const Controller& c) { c.setTarget(key, on); });
      });
    });
    SayInSheet(*draftWhy_, draft_, told_);
    draft_.ShowAct(draft.can_make, draft.is_making, [this, revision = draft.revision] {
      Act([revision](const Controller& c) { c.makeInvite(revision); });
    });
  }

  // Why it didn't go through, in the sheet that stays open over the page and its notice.
  static void SayInSheet(Why& why, StepSheet& sheet, const std::string& text) {
    if (!text.empty() && text != why.get_text().raw()) Announce(sheet.sheet(), text);
    why.Show(text);
  }

  // The code is shown once, and is nowhere after this sheet.
  void ShowInvite(const Snapshot& now) {
    if (!now.invite) {
      invite_.Close();
      return;
    }
    if (!invite_.Open(T_("netshare_code", "Your code"),
                      [this] { Act([](const Controller& c) { c.closeInvite(); }); }))
      return;
    const auto& invite = *now.invite;
    Gtk::Box& words = invite_.column();
    words.append(*MakeCode(invite.code));
    words.append(*MakeParagraph(
        T_("netshare_code_line",
           "Give it to an admin of the other network. It’s shown only now, and works once.")));
    words.append(*MakeNote(Format(T_("bot_thr_until", "Until {}"),
                                  InSentence(DayAndTime(invite.ends_at_millis)))));
    words.append(*MakeTargets(ValuesOf(invite.targets)));
    invite_.SetAct(T_("copy", "Copy"), false);
    invite_.ShowAct(true, false,
                    [this, code = invite.code] {
                      if (CopyText(invite_.sheet(), code, true)) invite_.sheet().Taken();
                    });
    // the share code is nowhere after this sheet: only its buttons close it until it was
    // copied
    invite_.sheet().SetGivesOnce();
  }

  // ---- a code from another network ----

  void OpenLook() {
    looking_ = true;
    looked_ = false;
    look_.Close();
    look_.Open(T_("netshare_enter_code", "Enter a code"), [this] { EndLook(); });
    DrawCodeField();
  }
  void EndLook() {
    looking_ = false;
    code_ = nullptr;
    Act([](const Controller& c) { c.cancelLook(); });
  }

  void DrawCodeField() {
    Gtk::Box& words = look_.column();
    const Glib::ustring name = T_("netshare_code_field", "Code from the other network");
    words.append(*MakeSectionTitle(name));
    code_ = MakeSecretEntry(name);
    words.append(*code_);
    lookWhy_ = Gtk::make_managed<Why>();
    words.append(*lookWhy_);
    look_.SetAct(T_("continue_txt", "Continue"), false);
    const auto go = [this] {
      Act([code = std::string(gtk_editable_get_text(GTK_EDITABLE(code_->gobj())))](
              const Controller& c) { c.look(code); });
    };
    const auto typed = [this, go] {
      if (code_) look_.ShowAct(*gtk_editable_get_text(GTK_EDITABLE(code_->gobj())) != 0, false, go);
    };
    code_->property_text().signal_changed().connect(typed);
    typed();
    code_->grab_focus();
  }

  void ShowLook(const Snapshot& now) {
    if (!looking_) return;
    if (!now.look) {
      // accepted, or given up by the controller
      if (std::exchange(looked_, false)) {
        looking_ = false;
        code_ = nullptr;
        look_.Close();
      }
      return;
    }
    looked_ = true;
    const auto& look = *now.look;
    if (look.state_id != urnet::SidecarNetworkShareLookReady) {
      if (!code_) {
        look_.Clear();
        DrawCodeField();
      }
      const std::string text = LookText(look.state_id);
      SayInSheet(*lookWhy_, look_, text.empty() ? told_ : text);
      return;
    }
    if (acceptRevision_ != look.revision || code_) {
      acceptRevision_ = look.revision;
      code_ = nullptr;
      look_.Clear();
      Gtk::Box& words = look_.column();
      const std::string network = NetworkOf(look.network_name);
      words.append(*MakeParagraph(
          Format(T_("netshare_look_from", "{} shares this with your network:"), network)));
      if (!look.network_id.empty()) words.append(*MakeNote(IdText(look.network_id)));
      words.append(*MakeTargets(ValuesOf(look.targets)));
      if (!look.network_name.empty())
        words.append(*MakeButton(ButtonKind::Text,
                                 {T_("name_report",
                                     "Report this name"), [this, name = look.network_name] {
                                    ReportFromLook(name);
                                  }}));
      words.append(*MakeParagraph(
          Format(T_("netshare_accept_line",
                    "Every admin and device of yours sees the share. {} sees your network’s "
                    "name. Nothing of yours is shared."),
                 network)));
      lookWhy_ = Gtk::make_managed<Why>();
      words.append(*lookWhy_);
      look_.SetAct(T_("netshare_accept", "Accept"), false);
    }
    SayInSheet(*lookWhy_, look_, told_);
    look_.ShowAct(true, look.is_accepting,
                  [this, revision = look.revision] {
                    Act([revision](const Controller& c) { c.accept(revision); });
                  },
                  "look " + std::to_string(look.revision));
  }

  // ---- the question before each act ----

  void ShowReview(const Snapshot& now) {
    if (!now.review || !now.review->share) {
      review_.Close();
      reviewShown_.clear();
      return;
    }
    const auto& asks = *now.review;
    const Share& share = *asks.share;
    const std::string shown = asks.act_id + " " + share.key + " " + std::to_string(share.version) +
                              (asks.is_reading ? " reading" : "");
    const std::string network = NetworkOf(share.network_name);
    const bool opens = review_.Open(ActText(asks.act_id), [this] {
      Act([](const Controller& c) { c.cancelReview(); });
    });
    if (opens || shown != reviewShown_) {
      reviewShown_ = shown;
      review_.Clear();
      DrawReview(asks, share, network);
    }
    if (lifetime_ && !asks.lifetime_id.empty()) lifetime_->Set(asks.lifetime_id);
    review_.ShowAct(!asks.is_reading, share.is_acting || asks.is_reading,
                    [this, revision = asks.revision] {
                      Act([revision](const Controller& c) { c.confirm(revision); });
                    },
                    asks.act_id == kTurnOn || asks.act_id == kUse ? shown : std::string());
  }

  template <typename Review>
  void DrawReview(const Review& asks, const Share& share, const std::string& network) {
    Gtk::Box& words = review_.column();
    lifetime_ = nullptr;
    const std::string& act = asks.act_id;
    const auto servers = [&words, text = ServersLearnText(asks.servers_learn_id)] {
      if (!text.empty()) words.append(*MakeNote(text));
    };
    if (act == kTurnOn) {
      words.append(*MakeParagraph(
          Format(T_("netshare_turn_on_line", "{} can then reach:"), network)));
      if (!share.network_id.empty()) words.append(*MakeNote(IdText(share.network_id)));
      words.append(*MakeTargets(ValuesOf(share.targets)));
      servers();
      const Glib::ustring how = T_("filelink_ends", "How long it works");
      words.append(*MakeSectionTitle(how));
      std::vector<Option> options;
      for (const std::string& id : ValuesOf(asks.lifetimes)) {
        if (const std::string text = LifetimeText(id); !text.empty()) options.push_back({id, text});
      }
      if (1 < options.size()) {
        lifetime_ = Gtk::make_managed<Choice>(how, options, [this](const std::string& id) {
          Act([id](const Controller& c) { c.setLifetime(id); });
        });
        words.append(*lifetime_);
      }
      Gtk::Label* number = MakeSafetyNumber();
      ShowSafetyNumber(*number, share.check_number);
      words.append(*MakeSectionTitle(T_("netshare_check_number", "Check number")));
      words.append(*number);
      words.append(*MakeParagraph(
          T_("netshare_check_line",
             "Compare it with the other person first. If it differs, don’t turn it on.")));
    } else if (act == kUse) {
      words.append(*MakeParagraph(
          T_("netshare_use_line",
             "This device alone can then reach what is shared, for 30 days at most. The other "
             "network can’t reach this device.")));
      words.append(*MakeTargets(ValuesOf(share.targets)));
      servers();
    } else if (act == kEnd) {
      words.append(*MakeParagraph(
          T_("netshare_end_line",
             "It ends on both sides, at once and for everybody. What was sent stays sent.")));
    } else if (act == kWithdraw) {
      words.append(*MakeParagraph(T_("netshare_withdraw_line", "The code stops working.")));
    } else if (act == kRemove) {
      words.append(*MakeParagraph(
          T_("netshare_remove_line", "It only leaves this list.")));
    }
    review_.SetAct(ActText(act), IsDanger(act));
  }

  MessageCard notice_;
  bool goneShown_ = false;  // the open share went, and its page with it
  MessageCard waiting_;
  // the same two on the open share's page
  MessageCard innerNotice_;
  MessageCard innerWaiting_;
  std::string told_;  // what came of the last step in a sheet
  HeadRead read_;
  Gtk::Label* blocked_ = nullptr;
  Gtk::Label* givenTitle_ = nullptr;
  KeyedGroup given_;
  Gtk::Label* takenTitle_ = nullptr;
  KeyedGroup taken_;
  Gtk::Label* cut_ = nullptr;
  bool started_ = false;  // the share that the page was opened for
  // the open share
  std::string selected_;
  Gtk::Label* network_ = nullptr;
  MessageCard state_;
  MessageCard due_;
  Gtk::Label* targetsTitle_ = nullptr;
  KeyedGroup targets_;
  Gtk::Label* hereTitle_ = nullptr;
  KeyedGroup here_;
  KeyedGroup report_;
  // the sheets
  StepSheet draft_;
  Gtk::SearchEntry* search_ = nullptr;
  HeadRead* reading_ = nullptr;
  KeyedGroup* candidates_ = nullptr;
  Why* draftWhy_ = nullptr;
  StepSheet invite_;
  StepSheet look_;
  bool looking_ = false;  // the person opened it
  bool looked_ = false;   // the controller has an answer for it, or is reading one
  int64_t acceptRevision_ = 0;
  Gtk::PasswordEntry* code_ = nullptr;
  Why* lookWhy_ = nullptr;
  StepSheet review_;
  std::string reviewShown_;  // the question that is drawn
  Choice* lifetime_ = nullptr;
};

#ifdef UR_DEVELOPER_SHELL
Target SampleTarget(const char* key, const char* kind, const char* name, const char* address,
                    const char* ports) {
  Target target;
  target.key = key;
  target.kind_id = kind;
  target.name = name;
  target.device_name = "sam-laptop";
  target.address = address;
  target.ports = ports;
  if (*ports) target.protocol = "tcp";
  return target;
}

Share SampleShare(const char* key, const char* side, const char* state, const char* reason,
                  std::vector<std::string> acts) {
  Share share;
  share.key = key;
  share.side_id = side;
  share.state_id = state;
  share.reason_id = reason;
  share.network_name = "northwind";
  share.network_id = "019b5a10-0000-0000-0000-00000000000a";
  share.targets = std::vector<Target>{
      SampleTarget("1", urnet::SidecarNetworkShareKindService, "Vite", "100.88.0.4", "3000"),
      SampleTarget("2", urnet::SidecarNetworkShareKindDevice, "sam-laptop", "100.88.0.4", "")};
  share.ends_at_millis = share.invite_ends_at_millis = 1'798'300'000'000;
  share.check_number = "48210 77316 02954 61830 95527 40168";
  share.key_device_name = "office-desktop";
  share.act_ids = std::move(acts);
  return share;
}

Snapshot SampleShares() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  snapshot.may_share = true;
  Share invited = SampleShare("1", kGiven, urnet::SidecarNetworkShareStateInvited, "", {kWithdraw});
  invited.network_name = invited.network_id = {};
  snapshot.given = std::vector<Share>{
      invited,
      SampleShare("2", kGiven, urnet::SidecarNetworkShareStateAccepted, "", {kTurnOn, kWithdraw}),
      SampleShare("3", kGiven, urnet::SidecarNetworkShareStateEnded,
                  urnet::SidecarNetworkShareReasonTime, {kTurnOn, kRemove}),
      SampleShare("7", kGiven, urnet::SidecarNetworkShareStateEnded,
                  urnet::SidecarNetworkShareReasonEndedHere, {})};
  snapshot.given->back().storage_device_name = "office-desktop";
  Share on =
      SampleShare("4", urnet::SidecarNetworkShareSideTaken, urnet::SidecarNetworkShareStateOn,
                  "", {kEnd});
  on.network_name = "a-network-with-a-long-name-of-its-own";
  on.due_at_millis = 1'798'300'000'000;
  Share ready = SampleShare("5", urnet::SidecarNetworkShareSideTaken,
                            urnet::SidecarNetworkShareStateReady, "", {kUse, kEnd});
  for (Target& target : *ready.targets) {
    target.address = target.device_name = {};
    target.here_address = "100.88.12.7";
  }
  snapshot.taken = std::vector<Share>{
      on, ready,
      SampleShare("6", urnet::SidecarNetworkShareSideTaken, urnet::SidecarNetworkShareStatePaused,
                  urnet::SidecarNetworkShareReasonRenewal, {kEnd})};
  return snapshot;
}

Snapshot SampleAsk(const Share& share, const char* act) {
  Snapshot snapshot = SampleShares();
  snapshot.selected = share;
  snapshot.review.emplace();
  snapshot.review->revision = 1;
  snapshot.review->act_id = act;
  snapshot.review->share = share;
  if (act == std::string(kTurnOn))
    snapshot.review->servers_learn_id = urnet::SidecarNetworkShareServersLearnTurnOn;
  if (act == std::string(kUse))
    snapshot.review->servers_learn_id = urnet::SidecarNetworkShareServersLearnUse;
  if (act == std::string(kTurnOn)) {
    snapshot.review->lifetimes = std::vector<std::string>{
        urnet::SidecarNetworkShareLifetimeHour, urnet::SidecarNetworkShareLifetimeDay,
        urnet::SidecarNetworkShareLifetimeWeek, urnet::SidecarNetworkShareLifetimeMonth};
    snapshot.review->lifetime_id = urnet::SidecarNetworkShareLifetimeWeek;
  }
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<NetworkSharesScreen>(sample)});
  };
  const auto look = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, [=](const ScreenContext& context) -> Screen* {
                              auto* screen = Gtk::make_managed<NetworkSharesScreen>(context);
                              screen->ShowLookSample(sample);
                              return screen;
                            }});
  };
  const Snapshot all = SampleShares();
  const Share accepted = all.given->at(1);
  const Share ready = all.taken->at(1);
  add("network-shares", all);
  Snapshot none;
  none.read = SampleRead<urnet::SidecarReadState>("empty");
  none.may_share = true;
  add("network-shares-none", none);
  none.may_share = false;
  none.blocked_id = urnet::SidecarNetworkSharesBlockedNotAdmin;
  add("network-shares-member", none);
  Snapshot told = all;
  told.notice.emplace();
  told.notice->outcome_id = urnet::SidecarNetworkShareOutcomeChanged;
  told.waiting.emplace();
  add("network-shares-waits", told);
  Snapshot open = all;
  open.selected = accepted;
  add("network-share", open);
  open.selected = ready;
  add("network-share-taken", open);
  open.notice = told.notice;
  open.notice->share = ready;
  open.waiting = told.waiting;
  open.waiting->key = ready.key;
  add("network-share-waits", open);
  Snapshot draft = all;
  draft.draft.emplace();
  draft.draft->revision = 1;
  draft.draft->candidates = *accepted.targets;
  draft.draft->candidates->at(0).is_on = true;
  draft.draft->candidates->push_back(
      SampleTarget("3", urnet::SidecarNetworkShareKindSubnet, "", "192.168.4.0/24", ""));
  draft.draft->size_id = urnet::SidecarSizeLarge;
  draft.draft->picked_count = 1;
  draft.draft->can_make = true;
  add("network-share-pick", draft);
  draft.notice.emplace();
  draft.notice->outcome_id = urnet::SidecarNetworkShareOutcomeOffline;
  add("network-share-pick-failed", draft);
  draft.notice.reset();
  draft.draft->candidates.reset();
  draft.draft->is_reading = true;
  draft.draft->can_make = false;
  add("network-share-pick-reads", draft);
  Snapshot invite = all;
  invite.invite.emplace();
  invite.invite->code = "SAMPLE-CODE-ONLY-0000-0000-0000";
  invite.invite->ends_at_millis = 1'798'300'000'000;
  invite.invite->targets = accepted.targets;
  add("network-share-code", invite);
  Snapshot code = all;
  look("network-share-enter", code);
  code.look.emplace();
  code.look->revision = 1;
  code.look->state_id = urnet::SidecarNetworkShareLookNoCode;
  look("network-share-enter-wrong", code);
  code.look->state_id = urnet::SidecarNetworkShareLookReady;
  code.look->network_name = "northwind";
  code.look->network_id = accepted.network_id;
  code.look->targets = accepted.targets;
  look("network-share-accept", code);
  add("network-share-turn-on", SampleAsk(accepted, kTurnOn));
  add("network-share-use", SampleAsk(ready, kUse));
  add("network-share-end", SampleAsk(all.taken->at(0), kEnd));
}
#endif

}  // namespace

void AddNetworkShares(Areas& areas) {
  areas.AddScreen(kNetworkShares, MakesScreen<NetworkSharesScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
