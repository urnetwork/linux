// Burner settings (B21): whether the network's mail is on, its indexer and mail tools, and
// its domains with what each needs; one domain's records with its set up and its policy;
// and Fix (B22), which says what it changes and changes it a step at a time.
// SPDX-License-Identifier: MPL-2.0
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/AllowedDomains.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "sidecar/burner/FixSheet.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using RecordsMail = urnet::SidecarMailRecordsViewController;
using RecordsSnapshot = urnet::SidecarMailRecordsSnapshot;
using Record = urnet::SidecarMailDnsRecord;
using Domain = urnet::SidecarMailDomainRow;

bool Running(const std::optional<urnet::SidecarMailTask>& task) {
  return task && task->state == urnet::SidecarMailTaskRunning;
}

// ---- words ----------------------------------------------------------------------------

Words Refusal(const std::string& errorId) {
  if (errorId == urnet::SidecarMailErrorRecordsChanged)
    return {"burner_records_changed", "This changed since you opened it. Check it again."};
  if (errorId == urnet::SidecarMailErrorRecordsRole)
    return {"burner_records_admin", "An Owner or Admin can fix this"};
  // turned off while this device was turning it on for itself
  if (errorId == "MAIL_TURNED_OFF") return MailOffWords(true);
  // refused for the age of the sign-in, and nothing was done
  if (errorId == urnet::SidecarTeamErrorSignInAgain)
    return {"api_error_sign_in_again", "Sign in again, then try once more."};
  if (errorId == urnet::SidecarMailErrorReceiveHere)
    return {"connections_refused", "That didn’t go through."};
  if (errorId == urnet::SidecarMailErrorBegunElsewhere) {
    return {"burner_records_unfinished_unnamed",
            "Another device started to turn on mail but didn’t finish."};
  }
  return {"burner_unavailable", "Mail isn’t available right now."};
}

Glib::ustring ActText(const std::optional<urnet::SidecarMailTask>& task) {
  return TaskText(task, {{"burner_group_write_unknown", "Couldn’t confirm the change."}, Refusal});
}

// Which device began to turn the mail on.
std::string UnfinishedText(const urnet::SidecarMailUnfinished& left) {
  if (left.device.empty())
    return T_("burner_records_unfinished_unnamed",
              "Another device started to turn on mail but didn’t finish.");
  return Format(T_("burner_records_unfinished", "{} started to turn on mail but didn’t finish."),
                InSentence(left.device));
}

// What it means that mail is off on this computer alone.
std::string OffHereText(const std::string& others) {
  if (others == urnet::SidecarMailOthersNone)
    return T_("burner_mail_off_here_nobody_receives",
              "Nobody receives your mail now. Senders are told to try again later, and after "
              "some days that it failed.");
  if (others == urnet::SidecarMailOthersReceive)
    return T_("burner_mail_off_here_other_receives",
              "Mail is off on this device. Another device in your network still receives it.");
  return T_("burner_mail_off_here", "Mail is off on this device.");
}

// The same before it is turned off here. "" where that isn't known: never a guess.
std::string TurnOffHereText(const std::string& others) {
  if (others == urnet::SidecarMailOthersNone)
    return T_("burner_mail_turn_off_here_nobody_receives",
              "Nobody receives your mail then. Senders are told to try again later, and after "
              "some days that it failed.");
  if (others == urnet::SidecarMailOthersReceive)
    return T_("burner_mail_turn_off_here_other_receives",
              "Another device in your network still receives it.");
  return {};
}

std::string PromptText(const Domain& row) {
  const std::string& prompt = row.prompt_id;
  if (prompt == urnet::SidecarMailDomainSet)
    return T_("burner_records_ready", "Your mail records are set");
  if (prompt == urnet::SidecarMailDomainFix) {
    return Format(T_("burner_records_fix_count", "Mail records to fix · {}"),
                  CountText(row.fix_count));
  }
  if (prompt == urnet::SidecarMailDomainOnDevice) {
    return Format(T_("burner_records_device",
                     "Open URnetwork on {} to restore its key. Your mail still arrives."),
                  row.device.empty()
                      ? std::string(T_("burner_provider_other_device", "another device"))
                      : InSentence(row.device));
  }
  if (prompt == urnet::SidecarMailDomainAskAdmin)
    return T_("burner_records_admin", "An Owner or Admin can fix this");
  if (prompt == urnet::SidecarMailDomainChecking)
    return T_("burner_records_checking", "Checking your mail records…");
  if (prompt == urnet::SidecarMailDomainOurs)
    return T_("burner_records_ours", "We’re fixing this. Nothing for you to do.");
  if (prompt == urnet::SidecarMailDomainRemove)
    return T_("burner_records_remove", "Remove these records at your DNS host");
  return T_("burner_unavailable", "Mail isn’t available right now.");
}

std::string CheckedText(const Domain& row) {
  return row.checked_millis > 0
             ? Format(T_("burner_records_checked", "Checked {}"), WhenText(row.checked_millis))
             : std::string();
}

Words StateWords(const std::string& state) {
  if (state == urnet::SidecarMailRecordSet) return {"burner_cleanup_verified", "Verified"};
  if (state == urnet::SidecarMailRecordMissing) return {"burner_records_missing", "Missing"};
  if (state == urnet::SidecarMailRecordUnexpected)
    return {"burner_records_wrong", "Unexpected value"};
  if (state == urnet::SidecarMailRecordChecking)
    return {"burner_records_history_pending", "Waiting for DNS changes to spread"};
  if (state == urnet::SidecarMailRecordNote) return {"burner_records_note", "No action needed"};
  if (state == urnet::SidecarMailRecordUnreachable)
    return {"burner_records_history_unreachable", "DNS was unreachable"};
  return {"burner_check_failed", "Couldn’t check that name."};
}

Words PurposeWords(const std::string& purpose) {
  if (purpose == urnet::SidecarMailRecordEncrypted)
    return {"burner_records_encrypted", "Encrypted delivery · confirms the receiver’s key"};
  if (purpose == urnet::SidecarMailRecordSender)
    return {"burner_records_sender", "SPF · checks sending servers"};
  if (purpose == urnet::SidecarMailRecordSigning)
    return {"burner_records_signing", "DKIM · verifies the sender’s signature"};
  if (purpose == urnet::SidecarMailRecordPolicy)
    return {"burner_records_policy", "DMARC · protects against forged addresses"};
  if (purpose == urnet::SidecarMailRecordSecure)
    return {"burner_records_secure", "MTA-STS · secure delivery for verified networks"};
  if (purpose == urnet::SidecarMailRecordReports)
    return {"burner_records_tls", "TLS reports · reveals encryption problems"};
  return {"burner_records_delivery", "Delivery · directs mail to the receiver"};
}

// A record's short name, and what it does: the words hold both, "DKIM · verifies the
// sender’s signature".
std::pair<std::string, std::string> PurposeText(const std::string& purpose) {
  const std::string words = Say_(PurposeWords(purpose));
  const std::string between = " · ";
  const size_t at = words.find(between);
  if (at == std::string::npos) return {words, {}};
  return {words.substr(0, at), words.substr(at + between.size())};
}

std::string EventText(const urnet::SidecarMailDnsEvent& event) {
  const std::string& did = event.action_id;
  const std::string stage = AddressText(event.stage);
  if (did == urnet::SidecarMailRecordEventFixed)
    return T_("burner_records_fixed", "Fixed by URnetwork");
  if (did == urnet::SidecarMailRecordEventManaged) {
    return Format(T_("burner_records_managed", "Managed by URnetwork · {}"), stage);
  }
  if (did == urnet::SidecarMailRecordEventStopped)
    return T_("burner_records_stopped", "Management stopped");
  if (did == urnet::SidecarMailRecordEventReplaced)
    return T_("burner_records_replaced", "The DMARC alias changed or was removed");
  if (did == urnet::SidecarMailRecordEventHeld)
    return Format(T_("burner_records_hold", "Policy held at {}"), stage);
  if (did == urnet::SidecarMailRecordEventWeakened)
    return T_("burner_records_history_weakened", "Weaker DMARC policy detected");
  if (did == urnet::SidecarMailRecordEventUnsigned)
    return T_("burner_records_history_bogus", "DNSSEC validation failed");
  return Say_(StateWords(did));
}

std::string HoldText(const urnet::SidecarMailPolicy& policy) {
  const std::string& hold = policy.hold_id;
  if (hold == urnet::SidecarMailPolicyHoldNone) return {};
  if (hold == urnet::SidecarMailPolicyHoldUnsigned) {
    return Format(T_("burner_records_unsigned", "{0} unsigned emails from {1} in the last 30 days"),
                  CountText(policy.hold_count), AddressText(policy.hold_network));
  }
  if (hold == urnet::SidecarMailPolicyHoldReplaced)
    return T_("burner_records_replaced", "The DMARC alias changed or was removed");
  if (hold == urnet::SidecarMailPolicyHoldChecking)
    return T_("burner_records_checking", "Checking your mail records…");
  return T_("burner_records_reports", "Waiting for enough reports");
}

std::vector<std::string> LinesOf(const std::string& text) {
  std::vector<std::string> lines;
  for (size_t start = 0; start <= text.size();) {
    const size_t end = std::min(text.find('\n', start), text.size());
    const std::string line = text.substr(start, end - start);
    if (line.find_first_not_of(" \t\r") != std::string::npos) lines.push_back(line);
    start = end + 1;
  }
  return lines;
}

// ---- one record -----------------------------------------------------------------------

// A record whole: its name, its type and each of its values, exactly as they are set.
void AddRecord(Gtk::Box& column, const Record& record) {
  column.append(*MakeFacts({{record.type, Say_(StateWords(record.state_id))}}));
  std::vector<std::string> values{record.owner};
  for (const std::string& line : LinesOf(record.want)) values.push_back(line);
  for (const std::string& value : values) {
    if (value.empty()) continue;
    column.append(*MakeCode(value));
    if (!record.can_copy) continue;
    auto* copy = MakeButton(ButtonKind::Text,
                            {T_("copy", "Copy"), [&column, value] { CopyText(column, value); }});
    Flush(*copy);
    column.append(*copy);
  }
  if (record.have.empty()) return;
  auto* have = MakeNote(Format(T_("burner_records_current", "Current value · {}"),
                               SanitizeExternalDisplayText(record.have)));
  have->set_margin(0);
  column.append(*have);
}

class RecordSheet : public Sheet {
 public:
  RecordSheet(Gtk::Widget& over, const Record& record)
      : Sheet(over, PurposeText(record.purpose_id).first) {
    AddRecord(column(), record);
  }
};

void AddNoteTo(Gtk::Box& column, const Glib::ustring& words) {
  auto* note = MakeNote(words);
  note->set_margin(0);
  column.append(*note);
}

// ---- Fix (B22) ------------------------------------------------------------------------

}  // namespace

FixSheet::FixSheet(Gtk::Widget& over, Does does)
    : Sheet(over, T_("burner_records_fix", "Fix")), does_(std::move(does)) {
  said_ = MakeNote({});
  said_->set_margin(0);
  said_->set_visible(false);
  column().append(*said_);
  body_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  read_ = Gtk::make_managed<ReadBox>(*body_, 2);
  read_->OnRetry([this] { does_.again(); });
  column().append(*read_);
  later_ =
      MakeButton(ButtonKind::Text, {T_("not_now", "Not now"), [this] { does_.skip(id_, key_); }});
  Flush(*later_);
  column().append(*later_);
  Action act{T_("burner_records_fix", "Fix"), [this] {
               if (key_.empty()) {
                 does_.apply(id_);
               } else {
                 does_.replace(id_, key_);
               }
             }};
  act.approves = true;
  SetFoot(act);
}

void FixSheet::Show(const urnet::SidecarMailFix& fix, const RecordsSnapshot& records) {
  id_ = fix.id;
  const bool running = Running(records.task);
  ShowSaid(*said_, ActText(records.task));
  ReadWords words;
  words.empty = T_("burner_records_ready", "Your mail records are set");
  words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
  read_->Show(ViewOf(fix.read, words));
  // one key at a time, and then the other changes together
  const Record* key = fix.step == urnet::SidecarMailFixStepKey && fix.key ? &*fix.key : nullptr;
  const bool changes = fix.step == urnet::SidecarMailFixStepChanges;
  key_ = key ? key->key : std::string();
  const std::string count = key && fix.key_count > 1
                                ? Format(T_("burner_records_key_step", "Key {0} of {1}"),
                                         CountText(fix.key_number), CountText(fix.key_count))
                                : std::string();
  const std::string stamp = count + (key ? StampOf(*key) : StampOf(fix.changes));
  if (drawn_.Changes(stamp)) {
    while (auto* child = body_->get_first_child()) body_->remove(*child);
    if (key) {
      if (!count.empty()) AddNoteTo(*body_, count);
      AttentionParts parts;
      parts.title = PurposeText(key->purpose_id).first;
      parts.text = T_("burner_records_replace",
                      "DNS has a different key. Replacing it restores this device’s key.");
      parts.command = key->owner + "\n" + key->want;
      body_->append(*MakeAttention(parts));
    } else if (changes && fix.changes) {
      AddNoteTo(*body_, T_("burner_records_only", "Only these records will change."));
      for (const Record& record : *fix.changes) AddRecord(*body_, record);
    }
  }
  later_->set_visible(key != nullptr);
  later_->set_sensitive(!running);
  primary()->set_visible(key || changes);
  primary()->set_label(key ? T_("burner_records_replace_button", "Replace key")
                           : T_("burner_records_fix", "Fix"));
  SetButtonBusy(*primary(),
                running && records.act == (key ? urnet::SidecarMailRecordsActReplace
                                               : std::string(urnet::SidecarMailRecordsActFix)));
  // each step waits for the end of its own records
  SetAccept(*primary(), key || (changes && fix.changes) ? id_ + "\n" + stamp : std::string(),
            !running && (key ? fix.can_replace : fix.can_apply));
}

namespace {

// ---- the records to set where the domain's DNS is ----------------------------------------

class CopySheet : public Sheet {
 public:
  CopySheet(Gtk::Widget& over, std::function<void(const std::string& url)> open,
            std::function<void()> check)
      : Sheet(over, T_("burner_consent_copy", "Copy records")),
        open_(std::move(open)),
        check_(std::move(check)) {
    body_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
    column().append(*body_);
    SetFoot({T_("burner_records_check", "Check now"), [this] {
               // the host's own page opens on the person's press alone
               if (provides_) {
                 open_(copy_.apply_url);
               } else {
                 check_();
               }
             }});
  }

  void Show(const urnet::SidecarMailCopy& copy, bool checking) {
    copy_ = copy;
    provides_ = !copy.apply_url.empty() && !copy.loading;
    const std::string whose =
        copy.provider.empty() ? AddressText(copy.apply_host) : InSentence(copy.provider);
    primary()->set_label(provides_ ? Format(T_("burner_records_provider", "Set up with {}"), whose)
                                   : std::string(T_("burner_records_check", "Check now")));
    SetButtonBusy(*primary(), checking && !provides_);
    if (!drawn_.Changes(StampOf(copy))) return;
    while (auto* child = body_->get_first_child()) body_->remove(*child);
    if (copy.loading) {
      body_->append(*MakeSkeletonRows(2));
      return;
    }
    if (!copy.provider.empty()) {
      AddNoteTo(*body_,
                Format(T_("burner_consent_dns", "Your DNS is at {}"), InSentence(copy.provider)));
    }
    if (copy.act == urnet::SidecarMailRecordsActStop) {
      AddNoteTo(*body_,
                T_("burner_records_replace_cname", "Replace the CNAME at _dmarc with this record"));
    }
    if (copy.rows) {
      for (const Record& record : *copy.rows) AddRecord(*body_, record);
    }
    AddNoteTo(*body_, T_("burner_records_wait", "A record can take an hour to appear everywhere."));
  }

 private:
  const std::function<void(const std::string&)> open_;
  const std::function<void()> check_;
  urnet::SidecarMailCopy copy_;
  bool provides_ = false;
  Gtk::Box* body_ = nullptr;
  Drawn<std::string> drawn_;
};

// ---- the list, and one domain -------------------------------------------------------------

class RecordsScreen : public Screen {
 public:
  explicit RecordsScreen(const ScreenContext& context)
      : Screen(context, context.route.argument.empty() ? T_("burner_settings", "Burner settings")
                                                       : AddressText(context.route.argument)),
        domain_(route().argument) {
    EnsureBurnerCss();
    said_ = column().AddNote({});
    said_->set_visible(false);
    page_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*page_, 4);
    read_->OnRetry([this] { Refresh(); });
    if (domain_.empty()) {
      MakeList();
    } else {
      column().AddBlock(*read_);
      MakeDomain();
    }
    primary_ =
        MakeButton(ButtonKind::Primary, {" ", [this] {
                                           if (domain_.empty()) {
                                             if (held_.can_turn_on) {
                                               if (held_.turned_off) {
                                                 AskToTurnOnAgain();
                                               } else {
                                                 AskToTurnOn();
                                               }
                                             } else {
                                               AskToStartAgain();
                                             }
                                           } else if (NeedsSetUp()) {
                                             SetUp();
                                           } else {
                                             Act([](const RecordsMail& mail) { mail.openFix(); });
                                           }
                                         }});
    check_ = MakeButton(ButtonKind::Secondary,
                        {T_("burner_records_check", "Check now"), [this] { Check(); }});
    for (Gtk::Button* button : {check_, primary_}) {
      button->set_hexpand(true);
      foot_.append(*button);
    }
    // back from the DNS host's own page
    if (!domain_.empty()) signal_unmap().connect([this] { record_.Drop(); });
  }

  void Connect() {
    mail_ = &Hold<RecordsMail, RecordsSnapshot>(
        [domain = domain_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          RecordsMail mail = sidecar.openMailRecordsViewController(api);
          if (mail && !domain.empty()) mail.showDomain(domain);
          return mail;
        },
        [this](const RecordsSnapshot* snapshot) { Draw(snapshot); });
    if (!allowed_) return;
    Hold<urnet::SidecarBrowsersViewController, urnet::SidecarBrowsersSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openBrowsersViewController(api);
        },
        [this](const urnet::SidecarBrowsersSnapshot* browsers) {
          browsers_->set_visible(browsers &&
                                 browsers->blocked != urnet::SidecarBrowsersBlockedApp);
        });
    allowedMail_ = &Hold<MailAllowed, MailAllowedSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openMailAllowedViewController(api);
        },
        [this](const MailAllowedSnapshot* snapshot) { DrawAllowed(snapshot); });
  }
  void DrawAllowed(const MailAllowedSnapshot* snapshot) {
    if (allowed_) allowed_->Show(snapshot);
  }
  void Alone() { ShowsWithoutSidecar(); }
#ifdef UR_DEVELOPER_SHELL
  void ShowCopied() {
    if (!held_.page || !held_.page->step) return;
    copied_ = held_.page->step->record;
    DrawStep(held_.page->step, false);
  }
#endif

  void Draw(const RecordsSnapshot* snapshot) {
    if (!snapshot) {
      fix_.Drop();
      copy_.Drop();
      domains_.Clear();
      records_.Clear();
      read_->Show(ViewOf(std::nullopt, {}));
      if (domain_.empty())
        mailOn_->SetTitle(T_("burner_records_checking", "Checking your mail records…"));
      if (turnOff_) turnOff_->set_visible(false);
      ShowFoot(false);
      return;
    }
    held_ = *snapshot;
    domains_.Take(snapshot->domain_list, snapshot->domains);
    if (snapshot->page) records_.Take(snapshot->page->record_list, snapshot->page->records);
    ReadWords words;
    words.empty = T_("burner_records_empty", "No mail domains to show yet");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    const ReadView view = ViewOf(snapshot->read, words);
    read_->Show(view);
    // what Fix came to is said where it was pressed
    const bool below = snapshot->act == urnet::SidecarMailRecordsActTurnOff;
    // another device receives the mail after all, so this one was refused
    const bool receives = snapshot->act == urnet::SidecarMailRecordsActReceiveHere &&
                          snapshot->task &&
                          snapshot->task->error_id == urnet::SidecarMailErrorReceiveHere &&
                          snapshot->others == urnet::SidecarMailOthersReceive;
    ShowSaid(*said_, snapshot->fix || below ? Glib::ustring()
                     : receives             ? Glib::ustring(OffHereText(snapshot->others))
                                            : ActText(snapshot->task));
    if (domain_.empty()) {
      DrawList();
    } else {
      DrawDomain(view.body == ReadBody::Content);
    }
    DrawFoot();
    DrawSheets();
  }

 private:
  void Act(std::function<void(const RecordsMail&)> act) {
    if (mail_) mail_->Act(std::move(act));
  }
  void Refresh() {
    Act([](const RecordsMail& mail) { mail.refresh(); });
  }
  void ActAllowed(std::function<void(const MailAllowed&)> act) {
    if (allowedMail_) allowedMail_->Act(std::move(act));
  }
  void Check() {
    Act([](const RecordsMail& mail) { mail.checkNow(); });
  }
  bool Busy() const { return Running(held_.task); }

  // ---- B21: whether the mail is on, and each domain with what it needs ----
  void MakeList() {
    auto* card = column().AddGroup();
    mailOn_ = Gtk::make_managed<Row>(T_("burner_records_checking", "Checking your mail records…"));
    card->Add(*mailOn_);
    here_ = Gtk::make_managed<Row>(T_("storage_on_this_device", "On this device"));
    here_->ShowWhole();
    card->Add(*here_);
    receiveHere_ = Gtk::make_managed<Row>(T_("burner_mail_receive_here", "Receive mail here"));
    receiveHere_->ShowWhole();
    receiveHere_->SetGo();
    receiveHere_->OnPress([this] { AskToReceiveHere(); });
    receiveHere_->set_visible(false);
    card->Add(*receiveHere_);
    indexer_ = Gtk::make_managed<Row>(T_("burner_indexer", "Indexer"));
    indexer_->SetGo();
    indexer_->OnPress([this] { this->context().open({place::kIndexer}); });
    card->Add(*indexer_);
    tools_ = Gtk::make_managed<Row>(T_("burner_mail_tools", "Mail tools"));
    tools_->SetGo();
    tools_->OnPress([this] { this->context().open({place::kMailTools}); });
    card->Add(*tools_);
    // what fills in logins outside this app
    auto* logins = column().AddGroup();
    browsers_ = Gtk::make_managed<Row>(T_("browsers_title", "Web browsers"));
    browsers_->SetNote(T_("browsers_line", "Fill in logins on web pages"));
    browsers_->SetGo();
    browsers_->OnPress([this] { this->context().open({place::kBrowsers}); });
    browsers_->set_visible(false);
    logins->Add(*browsers_);
    auto* quick = Gtk::make_managed<Row>(T_("quick_login_title", "Find a login"));
    quick->SetNote(T_("quick_login_line", "Use a login in any program"));
    quick->SetGo();
    quick->OnPress([this] { this->context().open({place::kQuickLogin}); });
    logins->Add(*quick);
    recordsTitle_ = column().AddTitle(T_("burner_records_title", "Mail records"));
    column().AddBlock(*read_);
    search_ = MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& query) {
      Act([query](const RecordsMail& mail) { mail.searchDomains(query); });
    });
    page_->AddBlock(*search_);
    rows_ = Gtk::make_managed<KeyedRows>();
    page_->AddCard(*rows_);
    more_ = Gtk::make_managed<MoreRows>(
        [this] { Act([](const RecordsMail& mail) { mail.loadMoreDomains(); }); });
    page_->AddBlock(*more_);
    allowed_ = Gtk::make_managed<AllowedDomains>(
        [this] { ActAllowed([](const MailAllowed& allowed) { allowed.refresh(); }); },
        [this](const std::string& domain) {
          ActAllowed([domain](const MailAllowed& allowed) { allowed.end(domain); });
        });
    column().AddBlock(*allowed_);
    // last, under all that it would stop
    turnOff_ = MakeButton(
        ButtonKind::Text,
        {T_("burner_mail_turn_off_network", "Turn off mail for the whole network"),
         [this] { AskToTurnOff(); }, true});
    WrapButton(*turnOff_);
    Flush(*turnOff_);
    turnOff_->set_visible(false);
    column().AddBlock(*turnOff_);
    offSaid_ = column().AddNote({});
    offSaid_->set_visible(false);
  }

  void DrawList() {
    const std::string& state = held_.mail_state;
    tools_->set_visible(state == urnet::SidecarNetworkMailOn);
    mailOn_->SetTitle(state == urnet::SidecarNetworkMailOn ? T_("burner_records_on", "Mail is on")
                      : state == urnet::SidecarNetworkMailOff
                          ? Say_(MailOffWords(held_.turned_off))
                      : state == urnet::SidecarNetworkMailUnknown ? T_("burner_unavailable",
                                                                       "Mail isn’t available "
                                                                       "right now.")
                                                                  : T_("burner_records_checking",
                                                                       "Checking your mail "
                                                                       "records…"));
    std::string left;
    if (held_.turned_off && !held_.can_turn_on && !TurningOn() && !held_.unfinished) {
      left = T_("burner_mail_turned_off_ask", "An Owner or Admin can turn it on again.");
    }
    if (held_.unfinished) {
      left = UnfinishedText(*held_.unfinished);
      if (!held_.unfinished->can_start_again && !TurningOn())
        left += std::string("\n") +
                T_("burner_records_unfinished_elsewhere",
                   "Turn on mail again on that device, or on an Owner’s or Admin’s device.");
    }
    mailOn_->ShowWhole();
    mailOn_->SetNote(left);
    DrawHere();
    DrawTurnOff();
    indexer_->SetGo(held_.receiver ? SanitizeExternalDisplayText(held_.receiver->name)
                                   : std::string());
    search_->set_visible(held_.can_search);
    std::vector<KeyedRows::Item> rows;
    for (const Domain& domain : domains_.rows()) {
      rows.push_back({domain.key, std::to_string(domain.version), [this, domain](Row& row) {
                        row.SetTitle(AddressText(domain.key));
                        row.ShowWhole();
                        row.SetNote(JoinFacts({PromptText(domain), CheckedText(domain)}));
                        row.SetGo();
                        row.OnPress(
                            [this, key = domain.key] { context().open({place::kRecords, key}); });
                      }});
    }
    rows_->Show(rows);
    more_->Show(domains_.end());
    // over what is read, what could not be, or the rows, and not over nothing
    const bool content = held_.read && held_.read->state == urnet::SidecarReadContent;
    recordsTitle_->set_visible(!content || held_.can_search || !rows.empty());
  }

  // Mail on this computer alone, where it is on or the person turned it off.
  void DrawHere() {
    const bool on = held_.here_state == urnet::SidecarMailHereOn;
    const bool off = held_.here_state == urnet::SidecarMailHereOff;
    // in the place of the switch, which could only fail while another device has the mail
    const bool receiving = Busy() && held_.act == urnet::SidecarMailRecordsActReceiveHere;
    receiveHere_->set_visible(held_.can_receive_here || receiving);
    receiveHere_->SetBusy(receiving);
    receiveHere_->set_sensitive(held_.can_receive_here);
    const bool switches = (on || off) && !receiveHere_->get_visible();
    here_->set_visible(switches);
    if (!switches) return;
    here_->SetNote(on ? StartsAtText(held_.starts_at_millis) : OffHereText(held_.others));
    here_->SetSwitch(on, [this](bool turned) {
      if (turned) {
        Act([](const RecordsMail& mail) { mail.turnOnHere(); });
        return;
      }
      // it turns only once the person said so
      DrawHere();
      AskToTurnOffHere();
    });
    here_->SetBusy(Busy() && (held_.act == urnet::SidecarMailRecordsActHereOn ||
                              held_.act == urnet::SidecarMailRecordsActHereOff));
    here_->set_sensitive(held_.can_turn_on_here || held_.can_turn_off_here);
  }
  void AskToReceiveHere() {
    const Glib::ustring receive = T_("burner_mail_receive_here", "Receive mail here");
    Confirm(*this,
            {receive,
             T_("burner_mail_receive_here_ask",
                "Another device in your network receives your mail, and it can’t be reached. If "
                "it’s gone for good, this device can receive from now on. The mail and addresses "
                "on the old device don’t come along."),
             receive, false},
            [this, alive = std::weak_ptr<bool>(alive_)] {
              if (!alive.expired()) Act([](const RecordsMail& mail) { mail.receiveHere(); });
            });
  }
  void AskToTurnOffHere() {
    Confirm(*this,
            {T_("burner_mail_turn_off_here", "Turn off mail on this device?"),
             TurnOffHereText(held_.others), T_("turn_off", "Turn off"), true},
            [this, alive = std::weak_ptr<bool>(alive_)] {
              if (!alive.expired()) Act([](const RecordsMail& mail) { mail.turnOffHere(); });
            });
  }
  // Mail for the whole network. What runs meanwhile keeps the button in its place.
  void DrawTurnOff() {
    const bool turning = Busy() && held_.act == urnet::SidecarMailRecordsActTurnOff;
    turnOff_->set_visible(held_.can_turn_off || turning || (Busy() && turnOff_->get_visible()));
    SetButtonBusy(*turnOff_, turning);
    turnOff_->set_sensitive(held_.can_turn_off);
    ShowSaid(*offSaid_, held_.act == urnet::SidecarMailRecordsActTurnOff ? ActText(held_.task)
                                                                         : Glib::ustring());
  }
  // What it does, and what is left to do at the DNS host of the network's own domains.
  std::string WithDomains(const std::string& does, const char* format) const {
    if (!held_.own_domains || held_.own_domains->empty()) return does;
    return does + "\n\n" + Format(format, DomainsText(*held_.own_domains));
  }
  // For the whole network, so with everybody's messages that wait to go out.
  static std::string TurnOffNetworkText() {
    std::string text;
    for (const Words& words : kTurnOffNetworkWords) {
      text += (text.empty() ? "" : "\n\n") + std::string(Say_(words));
    }
    return text;
  }
  void AskToTurnOff() {
    Confirm(*this,
            {T_("burner_mail_turn_off_network_ask", "Turn off mail for the whole network?"),
             WithDomains(TurnOffNetworkText(),
                         T_("burner_mail_turn_off_network_domains",
                            "Take out the MX records of {} at your DNS host too. Until then, "
                            "senders keep trying for days before they give up.")),
             T_("turn_off", "Turn off"), true},
            [this, alive = std::weak_ptr<bool>(alive_)] {
              if (!alive.expired()) Act([](const RecordsMail& mail) { mail.turnOffMail(); });
            });
  }
  void AskToTurnOnAgain() {
    const Glib::ustring again = Say_(TurnOnMailWords(true));
    Confirm(*this,
            {again,
             WithDomains(T_("burner_mail_turn_on_again_note",
                            "The network’s addresses take mail again. Each device that received it "
                            "asks once more whether it may. Mail to addresses outside URnetwork "
                            "waits a day."),
                         T_("burner_mail_turn_on_again_domains",
                            "If you took out the MX records of {}, put them back at your DNS "
                            "host.")),
             again, false},
            [this, alive = std::weak_ptr<bool>(alive_)] {
              if (!alive.expired()) Act([](const RecordsMail& mail) { mail.turnOnMail(); });
            });
  }
  bool TurningOn() const {
    return Busy() && (held_.act == urnet::SidecarMailRecordsActTurnOn ||
                      held_.act == urnet::SidecarMailRecordsActStartAgain);
  }
  // Another device began to turn mail on and is gone: this one does it in its place.
  void AskToStartAgain() {
    if (!held_.unfinished || !held_.unfinished->can_start_again) return;
    Confirm(*this,
            {T_("burner_records_start_again", "Start again here"),
             UnfinishedText(*held_.unfinished) + "\n\n" +
                 T_("burner_records_start_again_note",
                    "No mail was kept there, so nothing is lost if you start again on this "
                    "device."),
             T_("burner_records_start_again", "Start again here"), false},
            [this, id = held_.unfinished->id, alive = std::weak_ptr<bool>(alive_)] {
              if (!alive.expired()) Act([id](const RecordsMail& mail) { mail.startAgain(id); });
            });
  }

  void AskToTurnOn() {
    Confirm(*this,
            {T_("burner_records_enable", "Turn on mail"),
             T_("burner_records_enable_note",
                "This creates the mailbox and publishes the network’s mail records."),
             T_("burner_records_enable", "Turn on mail"), false},
            [this, alive = std::weak_ptr<bool>(alive_)] {
              if (!alive.expired()) Act([](const RecordsMail& mail) { mail.turnOnMail(); });
            });
  }

  // ---- one domain ----
  void MakeDomain() {
    gone_ = Gtk::make_managed<MessageCard>();
    gone_->Say(T_("burner_records_empty", "No mail domains to show yet"));
    page_->AddCard(*gone_);
    whole_ = MakeInner();
    page_->AddBlock(*whole_);
    prompt_ = whole_->AddNote({});
    host_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    whole_->AddBlock(*host_);

    setUp_ = MakeInner();
    whole_->AddBlock(*setUp_);
    setUp_->AddNote(T_("burner_records_delegate",
                       "Your DNS host needs one change. We’ll maintain DKIM, MTA-STS and TLS "
                       "reports. MX and DMARC stay yours."));
    deliveryCard_ = setUp_->AddGroup();
    delivery_ =
        Gtk::make_managed<Row>(T_("burner_consent_mx", "Include the MX record for incoming mail"));
    delivery_->SetSwitch(false, [this](bool on) { withDelivery_ = on; });
    deliveryCard_->Add(*delivery_);
    addCard_ = whole_->AddGroup();
    add_ = Gtk::make_managed<Row>();
    const auto delivery = PurposeText(urnet::SidecarMailRecordDelivery);
    add_->SetTitle(delivery.first);
    add_->SetNote(delivery.second);
    addCard_->Add(*add_);

    MakePolicy();

    whole_->AddTitle(T_("burner_records_title", "Mail records"));
    search_ = MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& query) {
      Act([query](const RecordsMail& mail) { mail.searchRecords(query); });
    });
    whole_->AddBlock(*search_);
    rows_ = Gtk::make_managed<KeyedRows>();
    whole_->AddCard(*rows_);
    more_ = Gtk::make_managed<MoreRows>(
        [this] { Act([](const RecordsMail& mail) { mail.loadMoreRecords(); }); });
    whole_->AddBlock(*more_);
    history_ = whole_->AddTitle(T_("burner_records_history", "Changes in the last 30 days"));
    events_ = Gtk::make_managed<KeyedRows>();
    whole_->AddCard(*events_);
  }

  void DrawDomain(bool read) {
    const auto& page = held_.page;
    gone_->set_visible(read && !page);
    whole_->set_visible(page.has_value());
    if (!page) return;
    if (page->domain) {
      prompt_->set_text(JoinFacts({PromptText(*page->domain), CheckedText(*page->domain)}));
    }
    DrawHost(page->host);

    const bool busy = Busy();
    setUp_->set_visible(NeedsSetUp());
    deliveryCard_->set_visible(page->can_add_delivery);
    const bool adds = page->can_change && !page->needs_set_up && page->can_add_delivery;
    addCard_->set_visible(adds);
    if (adds && drawnAdd_.Changes(busy)) {
      add_->SetAction(
          {T_("copy", "Copy"),
           [this] {
             Act([domain = domain_](const RecordsMail& mail) { mail.addDelivery(domain); });
           },
           false, !busy});
    }
    DrawPolicy(*page);

    search_->set_visible(page->can_search);
    std::vector<KeyedRows::Item> rows;
    for (const Record& record : records_.rows()) {
      rows.push_back({record.key, std::to_string(record.version), [this, record](Row& row) {
                        const auto purpose = PurposeText(record.purpose_id);
                        row.SetTitle(purpose.first);
                        row.SetNote(purpose.second);
                        const bool quiet = record.state_id == urnet::SidecarMailRecordSet ||
                                           record.state_id == urnet::SidecarMailRecordNote;
                        const bool wrong = record.state_id == urnet::SidecarMailRecordMissing ||
                                           record.state_id == urnet::SidecarMailRecordUnexpected;
                        const Glib::ustring state = Say_(StateWords(record.state_id));
                        if (quiet) {
                          row.SetGo(state);
                        } else {
                          row.SetChip(state, wrong ? Tone::Caution : Tone::Neutral);
                        }
                        row.OnPress([this, record] { record_.Open({}, *this, record); });
                      }});
    }
    rows_->Show(rows);
    more_->Show(records_.end());

    std::vector<KeyedRows::Item> events;
    if (page->events) {
      for (const auto& event : *page->events) {
        events.push_back({std::to_string(events.size()), StampOf(event), [event](Row& row) {
                            row.SetTitle(PurposeText(event.purpose_id).first);
                            row.SetNote(EventText(event));
                            row.SetValue(WhenText(event.time_millis));
                          }});
      }
    }
    history_->set_visible(!events.empty());
    events_->Show(events);
  }

  // The mail host of the person's domain, to allow only after what that gives is read.
  void DrawHost(const std::optional<urnet::SidecarMailHost>& host) {
    const bool busy = Busy();
    if (!drawnHost_.Changes((host ? StampOf(*host) : std::string()) + (busy ? "b" : ""))) return;
    while (auto* child = host_->get_first_child()) host_->remove(*child);
    host_->set_visible(false);
    if (!host) return;
    const auto show = [this](Gtk::Widget& widget) {
      host_->append(widget);
      host_->set_visible(true);
    };
    if (host->state == urnet::SidecarMailHostLoading) {
      show(*MakeSkeletonRows(1));
    } else if (host->state == urnet::SidecarMailHostFailed) {
      auto* card = Gtk::make_managed<MessageCard>();
      card->Say(T_("load_failed", "Couldn't load. Check your connection and try again."),
                Action{T_("retry", "Retry"), [this] { Refresh(); }});
      show(*card);
    } else if (host->state == urnet::SidecarMailHostReview) {
      const bool known = host->disclosure_id == urnet::SidecarMailHostDisclosureWeak;
      AttentionParts parts;
      parts.title = T_("burner_records_policy_allow", "Allow weak mode for this host");
      // words this app doesn't have are never agreed to
      parts.text = known ? T_("burner_records_policy_disclosure",
                              "Weak mode points this host into URnetwork’s zone by CNAME. CAA "
                              "discovery follows the CNAME, so URnetwork could publish a CAA "
                              "record there admitting its own certificate authority account and "
                              "obtain certificates for this host.")
                         : T_("burner_unavailable", "Mail isn’t available right now.");
      parts.command = host->host + "\n" + host->owner;
      if (known) {
        parts.actions.push_back({T_("hotspot_proxy_allow", "Allow"),
                                 [this, id = host->review_id] {
                                   Act([id](const RecordsMail& mail) { mail.allowHost(id); });
                                 },
                                 false, !busy});
      }
      show(*MakeAttention(parts));
    } else if (host->state == urnet::SidecarMailHostApproved) {
      auto* note =
          MakeNote(T_("burner_records_policy_allowed", "Weak mode approved for this host"));
      show(*note);
    }
  }

  // ---- how the domain is protected from mail that fakes it ----
  void MakePolicy() {
    policy_ = MakeInner();
    whole_->AddBlock(*policy_);
    policy_->AddNote(T_("burner_records_policy", "DMARC · protects against forged addresses"));
    managedCard_ = policy_->AddGroup();
    managed_ = Gtk::make_managed<Row>();
    managedCard_->Add(*managed_);
    stop_ = MakeButton(ButtonKind::Text,
                       {T_("burner_records_stop", "Stop managing"), [this] { AskToStop(); }, true});
    Flush(*stop_);
    managedCard_->AddBlock(*stop_);

    ways_ = MakeInner();
    policy_->AddBlock(*ways_);
    auto* card = ways_->AddGroup();
    approve_ = Gtk::make_managed<Row>(T_("burner_records_approve", "Step up with my approval"));
    approve_->SetNote(T_("burner_records_policy_note",
                         "Approve each change. We keep your policy and add adkim=s where "
                         "needed."));
    approve_->OnPress([this] { ChooseWay(false); });
    card->Add(*approve_);
    manage_ = Gtk::make_managed<Row>(T_("burner_records_manage", "Manage for me"));
    manage_->SetNote(T_("burner_records_manage_note",
                        "Point DMARC at URnetwork. We’ll tighten the policy as reports confirm "
                        "signed mail. We never lower it. Stop any time."));
    manage_->OnPress([this] { ChooseWay(true); });
    card->Add(*manage_);
    goOn_ = MakeButton(ButtonKind::Secondary,
                       {T_("continue_txt", "Continue"), [this] {
                          Act([domain = domain_, us = byUs_](const RecordsMail& mail) {
                            if (us) {
                              mail.manageDomain(domain);
                            } else {
                              mail.protectDomain(domain);
                            }
                          });
                        }});
    ways_->AddBlock(*goOn_);
    step_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    ways_->AddBlock(*step_);
    ChooseWay(false);
  }

  void ChooseWay(bool byUs) {
    byUs_ = byUs;
    approve_->SetChoice(!byUs);
    manage_->SetChoice(byUs);
    step_->set_visible(suggests_ && !byUs);
  }

  void DrawPolicy(const urnet::SidecarMailDomainPage& page) {
    policy_->set_visible(page.policy.has_value());
    if (!page.policy) return;
    const urnet::SidecarMailPolicy& policy = *page.policy;
    const bool busy = Busy();
    const bool ours = policy.managed || policy.leaving;
    managedCard_->set_visible(ours);
    ways_->set_visible(!ours && page.can_change);
    if (ours) {
      managed_->SetTitle(Format(T_("burner_records_managed", "Managed by URnetwork · {}"),
                                AddressText(policy.stage)));
      managed_->SetNote(
          JoinFacts({policy.since_millis > 0 ? WhenText(policy.since_millis) : std::string(),
                     HoldText(policy)}));
      ShowBlock(*stop_, page.can_stop_managing);
      stop_->set_sensitive(!busy);
      return;
    }
    goOn_->set_sensitive(!busy);
    DrawStep(page.step, busy);
  }

  void AskToStop() {
    Confirm(*this,
            {T_("burner_records_stop", "Stop managing"),
             T_("burner_records_replace_cname", "Replace the CNAME at _dmarc with this record"),
             T_("burner_records_stop", "Stop managing"), true},
            [this, alive = std::weak_ptr<bool>(alive_)] {
              if (alive.expired()) return;
              Act([domain = domain_](const RecordsMail& mail) { mail.stopManaging(domain); });
            });
  }

  static std::string StepText(const urnet::SidecarMailPolicyStep& step) {
    return AddressText(step.current) + " → " + AddressText(step.next);
  }
  // After the press that asks for it, which is a button of what is drawn anew.
  void DrawStepSoon() {
    Glib::signal_idle().connect_once([this, alive = std::weak_ptr<bool>(alive_)] {
      if (!alive.expired() && held_.page) DrawStep(held_.page->step, Busy());
    });
  }
  // One step up of the policy, which the controller finds by itself: exactly what changes,
  // approved once, and its record. Where there is none, nothing is said.
  void DrawStep(const std::optional<urnet::SidecarMailPolicyStep>& step, bool busy) {
    const bool copying = held_.act == urnet::SidecarMailRecordsActStep;
    if (!step || (!step->id.empty() && step->record.empty() && step->id != approved_)) {
      approved_.clear();
      copied_.clear();
    } else if (!step->record.empty() && !approved_.empty()) {
      // the button approves and copies, and the card says so once it did
      approved_.clear();
      if (CopyText(*this, step->record, true)) copied_ = step->record;
    }
    if (!drawnStep_.Changes((step ? StampOf(*step) : std::string("none")) + (busy ? "b" : "") +
                            copied_ + (copying ? "c" : ""))) {
      return;
    }
    while (auto* child = step_->get_first_child()) step_->remove(*child);
    suggests_ = step && (step->loading || !step->record.empty() || !step->id.empty());
    step_->set_visible(suggests_ && !byUs_);
    if (!suggests_) return;
    if (step->loading) {
      step_->append(*MakeSkeletonRows(1));
    } else if (!step->record.empty()) {
      AttentionParts parts;
      parts.title = copied_ == step->record
                        ? Glib::ustring(T_("burner_records_guided_done",
                                           "TXT value copied. Update the record at your DNS "
                                           "host to apply the change."))
                        : Glib::ustring(StepText(*step));
      parts.command = step->owner + "\n" + step->record;
      parts.actions.push_back({T_("copy", "Copy"), [this, record = step->record] {
                                 if (!CopyText(*this, record, true)) return;
                                 copied_ = record;
                                 DrawStepSoon();
                               }});
      step_->append(*MakeAttention(parts));
    } else {
      AttentionParts parts;
      parts.title = StepText(*step);
      parts.text = step->next == "quarantine" ? T_("burner_records_guided_quarantine",
                                                   "Move from monitoring to quarantine? "
                                                   "Messages that fail DMARC may go to spam.")
                                              : T_("burner_records_guided_reject",
                                                   "Move from quarantine to rejection? "
                                                   "Receiving servers may refuse messages that "
                                                   "fail DMARC.");
      parts.command = step->owner;
      parts.actions.push_back({T_("burner_records_guided_approve", "Approve and copy TXT value"),
                               [this, id = step->id] {
                                 approved_ = id;
                                 Act([id](const RecordsMail& mail) { mail.copyStep(id); });
                               },
                               false, !busy && !copying});
      parts.actions.push_back({T_("not_now", "Not now"),
                               [this] { Act([](const RecordsMail& mail) { mail.closeStep(); }); }});
      step_->append(*MakeAttention(parts));
    }
  }

  // ---- the one thing to do, and the sheets ----
  bool NeedsSetUp() const {
    return held_.page && held_.page->can_change && held_.page->needs_set_up;
  }
  void SetUp() {
    const bool with = withDelivery_ && held_.page->can_add_delivery;
    Act([domain = domain_, with](const RecordsMail& mail) { mail.setUpDomain(domain, with); });
  }
  void DrawFoot() {
    const bool list = domain_.empty();
    const bool sets = !list && NeedsSetUp();
    const bool again = list && !held_.can_turn_on && !TurningOn() && held_.unfinished &&
                       held_.unfinished->can_start_again;
    const bool primary = list ? held_.can_turn_on || TurningOn() || again
                              : sets || (held_.page && held_.page->can_fix);
    primary_->set_visible(primary);
    primary_->set_label(again  ? T_("burner_records_start_again", "Start again here")
                        : list ? Say_(TurnOnMailWords(held_.turned_off))
                        : sets ? T_("burner_records_setup", "Set up mail")
                               : T_("burner_records_fix", "Fix"));
    SetButtonBusy(*primary_,
                  (list && TurningOn()) ||
                      (sets && Busy() && held_.act == urnet::SidecarMailRecordsActSetUp));
    primary_->set_sensitive(!Busy());
    // beside the set-up, whose change is made at the DNS host
    check_->set_visible((!primary || sets) && held_.can_check);
    SetButtonBusy(*check_, held_.checking);
    check_->set_sensitive(!held_.checking && !Busy());
    ShowFoot(primary || held_.can_check);
  }
  void ShowFoot(bool shows) {
    if (drawnFoot_.Changes(shows)) SetFoot(shows ? &foot_ : nullptr);
  }

  void DrawSheets() {
    if (!held_.fix) {
      fix_.Drop();
    } else {
      if (!fix_.get()) {
        FixSheet::Does does;
        does.again = [this] { Act([](const RecordsMail& mail) { mail.openFix(); }); };
        does.apply = [this](const std::string& id) {
          Act([id](const RecordsMail& mail) { mail.applyFix(id); });
        };
        does.replace = [this](const std::string& id, const std::string& key) {
          Act([id, key](const RecordsMail& mail) { mail.replaceKey(id, key); });
        };
        does.skip = [this](const std::string& id, const std::string& key) {
          Act([id, key](const RecordsMail& mail) { mail.skipKey(id, key); });
        };
        fix_.Open([this] { Act([](const RecordsMail& mail) { mail.closeFix(); }); }, *this, does);
      }
      fix_.get()->Show(*held_.fix, held_);
    }
    if (!held_.copy) {
      copy_.Drop();
    } else {
      if (!copy_.get()) {
        copy_.Open([this] { Act([](const RecordsMail& mail) { mail.closeCopy(); }); }, *this,
                   [this](const std::string& url) {
                     ext_launch::OpenUri(url);
                     Act([](const RecordsMail& mail) { mail.openedProvider(); });
                   },
                   [this] { Check(); });
      }
      copy_.get()->Show(*held_.copy, held_.checking);
    }
  }

  // "" for the list
  const std::string domain_;
  ControllerHolder<RecordsMail, RecordsSnapshot>* mail_ = nullptr;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  RecordsSnapshot held_;
  HeldRows<Domain> domains_;
  HeldRows<Record> records_;
  bool withDelivery_ = false;
  bool byUs_ = false;

  Gtk::Label* said_ = nullptr;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  KeyedRows* rows_ = nullptr;
  MoreRows* more_ = nullptr;
  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* primary_ = nullptr;
  Gtk::Button* check_ = nullptr;
  Drawn<bool> drawnFoot_;
  // of the list
  Row* mailOn_ = nullptr;
  Row* here_ = nullptr;
  Row* receiveHere_ = nullptr;
  AllowedDomains* allowed_ = nullptr;
  ControllerHolder<MailAllowed, MailAllowedSnapshot>* allowedMail_ = nullptr;
  Row* indexer_ = nullptr;
  Row* browsers_ = nullptr;
  Row* tools_ = nullptr;
  Gtk::Label* recordsTitle_ = nullptr;
  Gtk::Button* turnOff_ = nullptr;
  Gtk::Label* offSaid_ = nullptr;
  // of one domain
  MessageCard* gone_ = nullptr;
  Column* whole_ = nullptr;
  Gtk::Label* prompt_ = nullptr;
  Gtk::Box* host_ = nullptr;
  Column* setUp_ = nullptr;
  Group* deliveryCard_ = nullptr;
  Row* delivery_ = nullptr;
  Group* addCard_ = nullptr;
  Row* add_ = nullptr;
  Column* policy_ = nullptr;
  Group* managedCard_ = nullptr;
  Row* managed_ = nullptr;
  Gtk::Button* stop_ = nullptr;
  Column* ways_ = nullptr;
  Row* approve_ = nullptr;
  Row* manage_ = nullptr;
  Gtk::Button* goOn_ = nullptr;
  Gtk::Box* step_ = nullptr;
  Gtk::Label* history_ = nullptr;
  KeyedRows* events_ = nullptr;
  Drawn<std::string> drawnHost_;
  Drawn<bool> drawnAdd_;
  Drawn<std::string> drawnStep_;
  bool suggests_ = false;
  // the step whose record is copied once it comes, and the record that the clipboard took
  std::string approved_;
  std::string copied_;
  SheetSlot<RecordSheet> record_;
  SheetSlot<FixSheet> fix_;
  SheetSlot<CopySheet> copy_;
};

}  // namespace

Screen* MakeRecords(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<RecordsScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewRecords(const ScreenContext& context, const std::string& records) {
  auto* screen = Gtk::make_managed<RecordsScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<RecordsSnapshot>(records);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
// With two domains that mail goes to although their servers can't be authenticated, one of
// them allowed from the command line, which sets no end.
Screen* PreviewAllowedDomains(const ScreenContext& context, const std::string& records) {
  auto* screen = Gtk::make_managed<RecordsScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<RecordsSnapshot>(records);
  screen->Draw(drawn ? &*drawn : nullptr);
  MailAllowedSnapshot allowed;
  allowed.read.emplace();
  allowed.read->state = urnet::SidecarReadContent;
  MailAllowedDomain some;
  some.domain = "mail.example";
  some.allowed = some.can_end = some.can_allow = true;
  some.end_millis = 1798761600000;
  MailAllowedDomain open = some;
  open.domain = "post.example";
  open.end_millis = 0;
  allowed.domains = {some, open};
  screen->DrawAllowed(&allowed);
  return screen;
}
// The question under a message that didn't go.
Screen* PreviewAllowDomain(const ScreenContext& context, const std::string& records) {
  auto* screen = PreviewRecords(context, records);
  auto sheet = std::make_shared<std::unique_ptr<AllowDomainSheet>>();
  screen->signal_map().connect([screen, sheet] {
    if (*sheet) return;
    *sheet = std::make_unique<AllowDomainSheet>(*screen, "mail.example",
                                                urnet::SidecarMailAllowWeek, [](int) {});
    MailAllowedDomain domain;
    domain.domain = "mail.example";
    domain.can_allow = true;
    (*sheet)->Show(domain);
    (*sheet)->ShowEnds({{urnet::SidecarMailAllowDay, 1798243200000},
                        {urnet::SidecarMailAllowWeek, 1798761600000},
                        {urnet::SidecarMailAllowMonth, 1800748800000}});
    (*sheet)->present();
  });
  return screen;
}
// As after "Approve and copy TXT value", with a clipboard that took the value.
Screen* PreviewCopiedStep(const ScreenContext& context, const std::string& records) {
  auto* screen = Gtk::make_managed<RecordsScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<RecordsSnapshot>(records);
  screen->Draw(drawn ? &*drawn : nullptr);
  screen->ShowCopied();
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
