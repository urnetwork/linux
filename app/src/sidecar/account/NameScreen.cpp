// N1 to N4: the network's name. What it is and how it is ours, a claim with X, a claim on
// ours, the public address under it, and the cases about it. All of it, also what can be
// done now, is the sdk's.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "ExternalLaunch.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/NameParts.hpp"
#include "sidecar/account/NameWords.hpp"
#include "sidecar/account/StepSheet.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarNamePageViewController;
using Snapshot = urnet::SidecarNamePageSnapshot;
using Notice = urnet::SidecarNameNotice;

std::string Said(const std::string& name) { return InSentence(Outside(name)); }

class NameScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit NameScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("name_title", "Network name")),
        claim_(*this),
        handOver_(*this),
        objection_(*this) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    column().AddCard(error_);
    column().AddBlock(noticeCard_);
    column().AddCard(noticeActs_);
    column().AddCard(moved_);
    column().AddCard(name_);
    column().AddCard(label_);
    column().AddCard(claimed_);
    column().AddCard(ways_);
    column().AddCard(handle_);
    addressTitle_ = column().AddTitle(T_("name_address_title", "Public address"));
    column().AddCard(address_);
    casesTitle_ = column().AddTitle(T_("name_cases", "Cases"));
    column().AddCard(cases_);
    returned_ = NameReturn::Held().signal_given().connect([this] { TakeReturn(); });
    OpenByApi(
        [](const urnet::Api& api) {
          return api.openSidecarNamePageViewController(urnet::OAuthPlatformLinux);
        },
        [this, alive = alive(), main = this->context().host.loops().main](const Controller& c) {
          c.setNameChangedListener([this, alive, main](std::string name) {
            main([this, alive, name] {
              if (alive.expired()) return;
              if (const auto& changed = this->context().host.window().nameChanged) changed(name);
            });
          });
        });
    TakeReturn();
  }
  ~NameScreen() override { returned_.disconnect(); }

 protected:
  void Draw(const Snapshot* snapshot) override {
    static const Snapshot none;
    const Snapshot& now = snapshot ? *snapshot : none;
    const std::string failed = T_("something_went_wrong", "Something went wrong.");
    read_.Show(ReadViewFor(snapshot, ReadWords{failed, failed, failed}));
    // while a sheet is open what went wrong stands there
    const bool isAsked = !now.step_id.empty() || now.hand_over || now.objection;
    const std::string error = NameErrorText(now.error_id, now.retry_at_millis);
    error_.Show(isAsked ? std::string() : error,
                Action{T_("dismiss", "Dismiss"),
                       [this] { Act([](const Controller& c) { c.dismissError(); }); }});
    ShowNotice(now);
    ShowName(now);
    ShowClaimed(now);
    ShowWays(now);
    ShowAddress(now);
    ShowCases(now);
    if (opened_ < now.browser_url_version) {
      opened_ = now.browser_url_version;
      ext_launch::OpenUri(now.browser_url);
    }
    ShowClaim(now, error);
    ShowHandOver(now, error);
    ShowObjection(now, error);
  }

 private:
  void TakeReturn() {
    const std::string url = NameReturn::Held().Take();
    if (!url.empty()) Act([url](const Controller& c) { c.handleReturn(url); });
  }

  void OpenCase(const std::string& id) { context().open(Route{kNameCase, id}); }

  bool HasStorage() const { return context().host.attached().sidecar != nullptr; }

  // ---- somebody claims it, or it went ----

  void ShowNotice(const Snapshot& now) {
    std::string title;
    std::string text;
    std::vector<std::string> acts;
    if (now.notice) {
      const Notice& notice = *now.notice;
      title = Format(T_("name_notice_title", "Someone claimed {}"), Said(notice.name));
      text = std::string(T_("name_notice_x",
                            "They showed that they have this handle on X.")) +
             "\n" + NameNoticeText(notice);
      if (!notice.next_name.empty())
        text += "\n" + Format(T_("name_notice_next",
                                 "If you do nothing, your new name is {}. You can change it at "
                                 "any time."), Said(notice.next_name));
      text += "\n\n" + std::string(T_("name_notice_stays_title",
                                      "What stays yours")) + "\n" + NameNoticeStays(notice);
      if (!notice.address_host.empty())
        text += "\n" + Format(T_("name_notice_address",
                                 "{} works for 90 days after the change. Then it stops for "
                                 "you. Mail to it never goes to anyone else."),
                              Said(notice.address_host));
      if (notice.can_hand_over) acts.push_back("pick");
      if (notice.can_object) acts.push_back("object");
      if (!notice.address_host.empty() && HasStorage()) acts.push_back("addresses");
      if (!notice.case_id.empty()) acts.push_back("case");
    }
    if (title + "\n" + text != noticed_) {
      noticed_ = title + "\n" + text;
      while (Gtk::Widget* child = noticeCard_.get_first_child()) noticeCard_.remove(*child);
      if (!title.empty()) noticeCard_.append(*MakeAttention({title, text, {}, {}}));
    }
    noticeCard_.set_visible(!title.empty());
    noticeActs_.Show(acts, [&](Row& row, size_t at) {
      const Notice& notice = *now.notice;
      row.ShowWhole();
      row.SetNoteLines(-1);
      if (acts[at] == "pick") {
        row.SetTitle(T_("name_notice_pick", "Pick a new name"));
        row.SetNote(Format(T_("name_notice_pick_line",
                              "This lets {} go today."), Said(notice.name)));
        row.OnPress([this] { Act([](const Controller& c) { c.openHandOver(); }); });
      } else if (acts[at] == "object") {
        row.SetTitle(T_("name_notice_object", "Object"));
        row.SetNote(T_("name_notice_object_line", "The change stops, and a person decides."));
        row.OnPress([this] { Act([](const Controller& c) { c.openObjection(); }); });
      } else if (acts[at] == "addresses") {
        DrawAddresses(row, notice.address_host);
      } else {
        row.SetTitle(T_("name_open_case", "Open the case"));
        row.OnPress([this, id = notice.case_id] { OpenCase(id); });
      }
      row.SetGo();
    });
    ShowMoved(now);
  }

  void DrawAddresses(Row& row, const std::string& host) {
    row.SetTitle(T_("name_addresses", "Addresses to change"));
    row.OnPress([this, host] { context().open(Route{kNameAddresses, host}); });
  }

  void ShowMoved(const Snapshot& now) {
    if (now.notice || !now.moved) {
      moved_.Show({});
      return;
    }
    const urnet::SidecarNameMoved& moved = *now.moved;
    std::string text = Format(T_("name_moved_title",
                                 "{0} moved to another network on {1}"), Said(moved.name),
                              InSentence(DayText(moved.moved_at_millis)));
    if (moved.free_rename) text += "\n" + std::string(T_("name_moved_free",
                                                         "Your next name change doesn’t count "
                                                         "toward the daily limit."));
    std::optional<Action> open;
    for (const urnet::SidecarNameCaseRow& row : ValuesOf(now.cases)) {
      if (row.name != moved.name) continue;
      text += "\n" + std::string(T_("name_moved_appeal", "You can appeal for 6 months."));
      open = Action{T_("name_open_case", "Open the case"), [this, id = row.id] { OpenCase(id); }};
      break;
    }
    moved_.Show(text, open);
  }

  // ---- the name and what is ours with it ----

  void ShowName(const Snapshot& now) {
    std::vector<std::string> keys;
    if (!now.name.empty()) keys.push_back("name");
    name_.Show(keys, [&](Row& row, size_t) {
      row.ShowWhole();
      row.SetTitle(Outside(now.name));
      row.SetNoteLines(-1);
      if (now.binding_id == urnet::SidecarNameBindingX) {
        row.SetNote(now.handle.empty()
                        ? std::string(T_("name_claimed_with_x", "Claimed with X"))
                        : Format(T_("name_claimed_with_x_handle", "Claimed with X: {}"),
                                 InSentence(Outside(now.handle))));
      } else if (now.binding_id == urnet::SidecarNameBindingDecision) {
        row.SetNote(T_("name_decided", "Given to you by a decision"));
      } else {
        row.SetNote({});
      }
      const auto& edit = context().host.window().editName;
      if (now.can_act && edit) {
        row.SetAction({T_("programs_edit", "Edit"), edit});
      } else {
        row.SetValue({});
      }
    });
    label_.Show(now.label_host.empty() ? std::vector<std::string>{}
                                       : std::vector<std::string>{now.label_host},
                [&](Row& row, size_t) {
                  ShowCopyRow(row, T_("name_label_title", "Permanent address"), now.label_host,
                              now.label_host + "\n" + std::string(T_("name_label_line",
                                                                     "This address stays with "
                                                                     "your network, even if you "
                                                                     "change its name.")), false);
                });
  }

  void ShowClaimed(const Snapshot& now) {
    std::vector<std::string> keys;
    if (now.claim) {
      keys.push_back("claim");
      if (now.claim->can_cancel) keys.push_back("cancel");
      if (!now.claim->case_id.empty()) keys.push_back("case");
    }
    claimed_.Show(keys, [&](Row& row, size_t at) {
      const urnet::SidecarNameClaim& claim = *now.claim;
      row.ShowWhole();
      row.SetNoteLines(-1);
      if (keys[at] == "claim") {
        row.SetTitle(NameClaimText(claim));
        row.SetNote(NameReasonText(claim.reason_id));
      } else if (keys[at] == "cancel") {
        row.SetTitle(T_("name_claim_cancel", "Cancel claim"));
        row.SetBusy(now.working);
        row.OnPress([this, id = claim.id, name = claim.name] { AskCancel(id, name); });
      } else {
        row.SetTitle(T_("name_open_case", "Open the case"));
        row.SetGo();
        row.OnPress([this, id = claim.case_id] { OpenCase(id); });
      }
    });
  }

  void AskCancel(const std::string& id, const std::string& name) {
    Question question;
    question.title = Format(T_("name_claim_cancel_title", "Cancel your claim on {}?"), Said(name));
    question.body = T_("name_claim_cancel_line",
                       "You can claim a name that someone has again in 30 days.");
    question.act = T_("name_claim_cancel", "Cancel claim");
    question.danger = true;
    Confirm(*this, question, [this, alive = alive(), id] {
      if (!alive.expired()) Act([id](const Controller& c) { c.cancelClaim(id); });
    });
  }

  void ShowWays(const Snapshot& now) {
    const bool wasRead = now.read && WasRead(*now.read);
    std::vector<std::string> keys;
    if (wasRead && !now.can_act) {
      keys = {"owner"};
    } else if (wasRead) {
      if (now.can_claim) keys.push_back("x");
      keys.push_back("rights");
    }
    ways_.Show(keys, [&](Row& row, size_t at) {
      row.ShowWhole();
      row.SetNoteLines(-1);
      if (keys[at] == "owner") {
        row.SetTitle(T_("name_owner_only", "Only an Owner or Admin can change the name."));
      } else if (keys[at] == "x") {
        row.SetTitle(T_("name_claim_x", "Claim with X"));
        row.SetNote(T_("name_claim_x_line", "Use your X handle as your network name."));
        row.SetGo();
        row.SetBusy(now.working);
        row.OnPress([this] { Act([](const Controller& c) { c.openClaim(); }); });
      } else {
        row.SetTitle(T_("name_claim_rights", "Claim a name another way"));
        row.SetNote(T_("name_claim_rights_line",
                       "With a trademark, or because it is your own name. A person reviews it."));
        row.SetGo();
        row.OnPress([this] { context().open(Route{kNameRights}); });
      }
    });
    handle_.Show(now.can_show_handle ? std::vector<std::string>{"handle"}
                                     : std::vector<std::string>{},
                 [&](Row& row, size_t) {
                   row.ShowWhole();
                   row.SetNoteLines(-1);
                   row.SetTitle(Format(T_("name_show_handle",
                                          "Show {} to others"), Said(now.handle)));
                   row.SetNote(T_("name_show_handle_line",
                                  "On invitations and when you sign in to a site. It ties your "
                                  "network to your X account in public."));
                   row.SetSwitch(now.shows_handle, [this](bool on) {
                     Act([on](const Controller& c) { c.setShowsHandle(on); });
                   });
                 });
  }

  // ---- its public address ----

  void ShowAddress(const Snapshot& now) {
    const auto& retiring = ValuesOf(now.retiring);
    std::vector<std::string> keys;
    if (now.address) {
      keys.push_back("address");
      if (now.address->can_publish) keys.push_back("publish");
      if (now.address->can_end) keys.push_back("end");
    }
    const size_t before = keys.size();
    // each host, and the logins that still use it
    for (const urnet::SidecarNameAddress& old : retiring) {
      keys.push_back("old " + old.host);
      if (HasStorage()) keys.push_back("logins " + old.host);
    }
    addressTitle_->set_visible(!keys.empty());
    address_.Show(keys, [&](Row& row, size_t at) {
      row.ShowWhole();
      row.SetNoteLines(-1);
      if (before <= at) {
        const urnet::SidecarNameAddress& old = retiring[(at - before) / (HasStorage() ? 2 : 1)];
        if (keys[at].rfind("logins ", 0) == 0) {
          DrawAddresses(row, old.host);
          row.SetGo();
          return;
        }
        row.SetTitle(Outside(old.host));
        row.SetNote(AddressLines(old));
        return;
      }
      const urnet::SidecarNameAddress& address = *now.address;
      if (keys[at] == "address") {
        row.SetTitle(Outside(address.host));
        row.SetNote(AddressLines(address));
      } else if (keys[at] == "publish") {
        row.SetTitle(T_("name_address_publish", "Publish address"));
        row.SetBusy(now.working);
        row.OnPress([this, host = address.host] { AskPublish(host); });
      } else {
        row.SetTitle(T_("name_address_end", "Stop using this address"));
        row.SetDanger(true);
        row.SetBusy(now.working);
        row.OnPress([this, host = address.host] { AskEnd(host); });
      }
    });
  }

  static std::string AddressLines(const urnet::SidecarNameAddress& address) {
    std::string text = NameAddressText(address);
    if (address.no_mail)
      text += (text.empty() ? "" : "\n") + std::string(T_("name_address_no_mail",
                                                          "For pages only. Mail to it never "
                                                          "arrives, because another network "
                                                          "received mail there before."));
    return text;
  }

  void AskPublish(const std::string& host) {
    Question question;
    question.title = Format(T_("name_address_publish_title", "Publish {}?"), Said(host));
    question.body = T_("name_address_publish_line",
                       "A certificate makes this name public for good, even if you stop using "
                       "it.");
    question.act = T_("name_address_publish", "Publish address");
    Confirm(*this, question, [this, alive = alive(), host] {
      if (!alive.expired()) Act([host](const Controller& c) { c.publishAddress(host); });
    });
  }

  void AskEnd(const std::string& host) {
    Question question;
    question.title = Format(T_("name_address_end_title", "Stop using {}?"), Said(host));
    question.body = T_("name_address_end_line",
                       "It works for 90 more days. After that you can’t have it back.");
    question.act = T_("name_address_end", "Stop using this address");
    question.danger = true;
    Confirm(*this, question, [this, alive = alive(), host] {
      if (!alive.expired()) Act([host](const Controller& c) { c.endAddress(host); });
    });
  }

  void ShowCases(const Snapshot& now) {
    const auto& cases = ValuesOf(now.cases);
    std::vector<std::string> keys;
    for (const urnet::SidecarNameCaseRow& row : cases) keys.push_back(row.id);
    casesTitle_->set_visible(!keys.empty());
    cases_.Show(keys, [&](Row& row, size_t at) {
      const urnet::SidecarNameCaseRow& one = cases[at];
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetTitle(Outside(one.name));
      // a row has the one day that it waits for, and says nothing of another
      const std::string state =
          one.state_id == urnet::SidecarNameCaseDeciding
              ? std::string()
              : NameCaseStateText(one.state_id, one.role_id, one.answer_by_millis);
      row.SetNote(NameCaseKind(one.kind_id) + (state.empty() ? "" : "\n" + state));
      row.SetPill(one.waits_for_answer
                      ? std::optional<Pill>(Pill{
                            Format(T_("name_case_waits",
                                      "Your answer by {}"),
                                   InSentence(DayText(one.answer_by_millis))),
                            PillTone::Good})
                      : std::nullopt);
      row.SetGo();
      row.OnPress([this, id = one.id] { OpenCase(id); });
    });
  }

  // ---- a claim with X ----

  void ShowClaim(const Snapshot& now, const std::string& error) {
    const std::string& step = now.step_id;
    if (step.empty()) {
      claim_.Close();
      return;
    }
    if (claim_.Open(T_("name_x_title", "Before you go to X"), [this] { CloseClaim(); }))
      claimShown_.clear();
    const bool offers = now.offer && (step == urnet::SidecarNameStepOffer ||
                                      step == urnet::SidecarNameStepClaiming);
    const bool consents =
        step == urnet::SidecarNameStepConsent || step == urnet::SidecarNameStepOpening;
    const std::string shown = offers ? "offer " + now.offer->digest : consents ? "consent" : step;
    if (shown != claimShown_) {
      claimShown_ = shown;
      claim_.Clear();
      claimWhy_ = nullptr;
      if (offers) {
        MakeOffer(*now.offer);
      } else if (consents) {
        MakeConsent();
      } else {
        MakeWait(step);
      }
      claimWhy_ = Gtk::make_managed<Why>();
      claim_.column().append(*claimWhy_);
    }
    claimWhy_->Show(error);
    if (offers) {
      claim_.ShowAct(now.offer->can_claim && !now.working,
                     step == urnet::SidecarNameStepClaiming,
                     [this, digest = now.offer->digest] {
                       Act([digest](const Controller& c) { c.claim(digest); });
                     },
                     // what follows stands over the button: it waits until that was seen
                     now.offer->digest);
    } else if (consents) {
      claim_.ShowAct(!now.working, step == urnet::SidecarNameStepOpening,
                     [this] { Act([](const Controller& c) { c.continueToX(); }); }, "consent");
    } else if (step == urnet::SidecarNameStepBrowser) {
      claim_.ShowAct(true, false,
                     [url = now.browser_url] { ext_launch::OpenUri(url); });
    }
  }

  void CloseClaim() {
    Act([](const Controller& c) { c.closeClaim(); });
  }

  void MakeConsent() {
    Gtk::Box& words = claim_.column();
    words.append(*MakeSectionTitle(T_("name_x_learns_title", "What X learns")));
    words.append(*MakeParagraph(T_("name_x_learns",
                                   "That you use URnetwork, when you sign in there and when we "
                                   "check your handle.")));
    words.append(*MakeSectionTitle(T_("name_x_kept_title", "What we keep")));
    words.append(*MakeParagraph(T_("name_x_kept",
                                   "Your X user ID, your handle at each check, and the day "
                                   "your X account was made.")));
    words.append(*MakeParagraph(T_("name_x_posts",
                                   "X asks to let us read posts because it requires that for "
                                   "this. We never read them, and we keep no access.")));
    words.append(*MakeSectionTitle(T_("name_x_moves_title", "What happens to the name")));
    words.append(*MakeParagraph(T_("name_x_moves",
                                   "If the name is free, it’s yours at once. If someone has "
                                   "it, we tell them and they have 7 days to object. A person "
                                   "decides some claims.")));
    words.append(*MakeParagraph(T_("name_x_not_yet",
                                   "Signing in at X changes nothing by itself. You see the "
                                   "name first and then decide.")));
    claim_.SetAct(T_("name_x_continue", "Continue with X"), /*danger=*/false);
  }

  void MakeWait(const std::string& step) {
    Gtk::Box& words = claim_.column();
    if (step == urnet::SidecarNameStepBrowser) {
      words.append(*MakeSectionTitle(T_("name_x_browser", "Finish in your browser")));
      words.append(*MakeParagraph(T_("name_x_browser_line",
                                     "Sign in at X there. This page goes on by itself.")));
      claim_.SetAct(T_("name_x_open_again", "Open X again"), /*danger=*/false);
      return;
    }
    auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    auto* spinner = Gtk::make_managed<Gtk::Spinner>();
    spinner->set_halign(Gtk::Align::CENTER);
    spinner->set_valign(Gtk::Align::CENTER);
    spinner->start();
    line->append(*spinner);
    line->append(*MakeParagraph(T_("name_x_checking", "Reading your handle")));
    words.append(*line);
    claim_.SetClose(T_("cancel", "Cancel"));
  }

  void MakeOffer(const urnet::SidecarNameOffer& offer) {
    Gtk::Box& words = claim_.column();
    words.append(*MakeSectionTitle(Outside(offer.handle)));
    words.append(*MakeParagraph(NameOfferText(offer)));
    if (const std::string why = NameReasonText(offer.reason_id, offer.retry_at_millis);
        !why.empty())
      words.append(*MakeParagraph(why));
    if (!offer.current_name.empty())
      words.append(*MakeParagraph(Format(T_("name_offer_gives_up",
                                            "You give up {}."), Said(offer.current_name))));
    if (offer.can_claim_by_rights)
      words.append(*MakeButton(ButtonKind::Secondary, {T_("name_claim_rights",
                                                          "Claim a name another way"),
                                [this] { ToRights(); }}));
    if (!offer.can_claim) {
      claim_.SetClose(T_("close", "Close"));
      return;
    }
    claim_.SetAct(offer.outcome_id == urnet::SidecarNameOfferPerson
                      ? Format(T_("name_offer_claim_person", "Ask for {}"), Said(offer.name))
                      : Format(T_("name_offer_claim", "Claim {}"), Said(offer.name)),
                  /*danger=*/false);
  }

  // In place of the sheet: not within the press, whose button goes with it.
  void ToRights() {
    Glib::signal_idle().connect_once(sigc::track_object(
        [this] {
          claim_.Close();
          CloseClaim();
          context().open(Route{kNameRights});
        },
        *this));
  }

  // ---- letting it go today ----

  void ShowHandOver(const Snapshot& now, const std::string& error) {
    if (!now.hand_over) {
      handOver_.Close();
      return;
    }
    const urnet::SidecarNameHandOver& asked = *now.hand_over;
    if (handOver_.Open(T_("name_hand_over_title", "Pick a new name"),
                       [this] { Act([](const Controller& c) { c.closeHandOver(); }); })) {
      Gtk::Box& words = handOver_.column();
      newName_ = Gtk::make_managed<LineField>(T_("name_hand_over_field",
                                                 "New network name"), LineField::Kind::Exact);
      newName_->Fill(asked.new_name);
      newName_->onEdit = [this](const std::string& text) {
        Act([text](const Controller& c) { c.setNewName(text); });
      };
      words.append(*newName_);
      normal_ = Gtk::make_managed<Why>();
      words.append(*normal_);
      words.append(*MakeParagraph(Format(T_("name_hand_over_now",
                                            "{} goes to the claimant now. You can’t take this "
                                            "back."), Said(asked.name))));
      if (0 < asked.mail_until_millis)
        words.append(*MakeParagraph(
            Format(T_("name_hand_over_mail",
                      "Mail to your old address arrives until {}."),
                   InSentence(DayText(asked.mail_until_millis)))));
      handOverWhy_ = Gtk::make_managed<Why>();
      words.append(*handOverWhy_);
      handOver_.SetAct(Format(T_("name_hand_over_send",
                                 "Change and let {} go"), Said(asked.name)), /*danger=*/true);
    }
    newName_->SetWrong(!asked.name_error_id.empty(), NameErrorText(asked.name_error_id));
    // as it will be written, where that isn't what was typed
    normal_->Show(asked.normal == newName_->text() ? std::string() : Outside(asked.normal));
    handOverWhy_->Show(error);
    handOver_.ShowAct(asked.can_send, now.working,
                      [this, digest = asked.digest] {
                        Act([digest](const Controller& c) { c.handOverName(digest); });
                      },
                      "hand over " + asked.name);
  }

  // ---- objecting ----

  void ShowObjection(const Snapshot& now, const std::string& error) {
    if (!now.objection) {
      objection_.Close();
      return;
    }
    const urnet::SidecarNameObjection& asked = *now.objection;
    if (objection_.Open(Format(T_("name_object_title",
                                  "Object to the claim on {}"), Said(asked.name)),
                        [this] { Act([](const Controller& c) { c.closeObjection(); }); })) {
      Gtk::Box& words = objection_.column();
      words.append(*MakeParagraph(T_("name_object_line",
                                     "Say how you use the name. Leave out documents and "
                                     "personal details.")));
      const auto changed = [this] {
        Act([text = reasons_->text(), links = reasons_->links(),
             accepted = readers_->accepted()](const Controller& c) {
          c.setObjection(text, links, accepted);
        });
      };
      reasons_ = Gtk::make_managed<ReasonFields>(T_("name_object_text",
                                                    "Your reasons (optional)"),
                                                  /*links=*/true, changed);
      readers_ = Gtk::make_managed<ReadersBox>(changed);
      objectionWhy_ = Gtk::make_managed<Why>();
      words.append(*reasons_);
      words.append(*readers_);
      words.append(*objectionWhy_);
      objection_.SetAct(T_("name_object_send", "Object"), /*danger=*/false);
    }
    reasons_->ShowState(asked.left_over, {});
    objectionWhy_->Show(asked.error_id.empty() ? error : NameErrorText(asked.error_id));
    objection_.ShowAct(asked.can_send, now.working,
                       [this] { Act([](const Controller& c) { c.sendObjection(); }); });
  }

  HeadRead read_;
  MessageCard error_;
  Gtk::Box noticeCard_{Gtk::Orientation::VERTICAL, 0};
  std::string noticed_ = "\n";
  KeyedGroup noticeActs_;
  MessageCard moved_;
  KeyedGroup name_;
  KeyedGroup label_;
  KeyedGroup claimed_;
  KeyedGroup ways_;
  KeyedGroup handle_;
  Gtk::Label* addressTitle_ = nullptr;
  KeyedGroup address_;
  Gtk::Label* casesTitle_ = nullptr;
  KeyedGroup cases_;
  int64_t opened_ = 0;
  sigc::connection returned_;

  StepSheet claim_;
  std::string claimShown_;
  Why* claimWhy_ = nullptr;
  StepSheet handOver_;
  LineField* newName_ = nullptr;
  Why* normal_ = nullptr;
  Why* handOverWhy_ = nullptr;
  StepSheet objection_;
  ReasonFields* reasons_ = nullptr;
  ReadersBox* readers_ = nullptr;
  Why* objectionWhy_ = nullptr;
};

#ifdef UR_DEVELOPER_SHELL
constexpr int64_t kDayMillis = int64_t{24} * 3600 * 1000;

Snapshot Sample() {
  Snapshot sample;
  sample.read = SampleRead<urnet::SidecarReadState>("content");
  sample.name = "northwind";
  sample.label_host = "k7f3q9x2.ur.network";
  sample.can_act = sample.can_claim = true;
  sample.address = urnet::SidecarNameAddress{};
  sample.address->host = "northwind.ur.network";
  sample.address->state_id = urnet::SidecarNameAddressOff;
  sample.address->can_publish = true;
  return sample;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<NameScreen>(sample)});
  };
  const int64_t now = g_get_real_time() / 1000;
  add("name", Sample());
  Snapshot claimed = Sample();
  claimed.binding_id = urnet::SidecarNameBindingX;
  claimed.handle = "@northwind";
  claimed.can_show_handle = true;
  add("name-with-x", claimed);
  Snapshot noticed = Sample();
  noticed.notice = urnet::SidecarNameNotice{};
  noticed.notice->id = "1";
  noticed.notice->name = "northwind";
  noticed.notice->state_id = urnet::SidecarNameClaimWaiting;
  noticed.notice->move_at_millis = now + 5 * kDayMillis;
  noticed.notice->days_left = 5;
  noticed.notice->next_name = "northwind-7";
  noticed.notice->label_host = noticed.label_host;
  noticed.notice->address_host = "northwind.ur.network";
  noticed.notice->can_hand_over = noticed.notice->can_object = true;
  add("name-notice", noticed);
  Snapshot asked = Sample();
  asked.step_id = urnet::SidecarNameStepConsent;
  add("name-x", asked);
  Snapshot offer = Sample();
  offer.step_id = urnet::SidecarNameStepOffer;
  offer.offer = urnet::SidecarNameOffer{};
  offer.offer->handle = "@contoso";
  offer.offer->name = "contoso";
  offer.offer->outcome_id = urnet::SidecarNameOfferHeld;
  offer.offer->move_at_millis = now + 7 * kDayMillis;
  offer.offer->current_name = "northwind";
  offer.offer->can_claim = true;
  offer.offer->digest = "1";
  add("name-offer", offer);
}
#endif

}  // namespace

void AddName(Areas& areas) {
  areas.AddScreen(kName, MakesScreen<NameScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
