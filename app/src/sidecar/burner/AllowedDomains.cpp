// SPDX-License-Identifier: MPL-2.0
#include "sidecar/burner/AllowedDomains.hpp"

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"

namespace urnw::sidecar::burner {
namespace {

constexpr int kDays[] = {urnet::SidecarMailAllowDay, urnet::SidecarMailAllowWeek,
                         urnet::SidecarMailAllowMonth};

Words Refusal(const std::string& errorId) {
  if (errorId == urnet::SidecarMailErrorAllowedFull)
    return {"burner_allowed_full",
            "This device can’t hold more allowed domains. Stop allowing one first."};
  return {"burner_unavailable", "Mail isn’t available right now."};
}

bool Running(const std::optional<urnet::SidecarMailTask>& task) {
  return task && task->state == urnet::SidecarMailTaskRunning;
}

}  // namespace

std::string AllowedUntilText(int64_t endMillis) {
  return endMillis == 0
             ? std::string(T_("burner_allowed_no_end", "Allowed until you end it"))
             : Format(T_("burner_allowed_until", "Allowed until {}"),
                      InSentence(DateTimeText(endMillis)));
}

std::string AllowedTaskText(const std::optional<urnet::SidecarMailTask>& task) {
  return TaskText(task, {{"burner_group_write_unknown", "Couldn’t confirm the change."}, Refusal});
}

// ---- for how long ---------------------------------------------------------------------

AllowDomainSheet::AllowDomainSheet(Gtk::Widget& over, const std::string& domain, int days,
                                   std::function<void(int days)> allow)
    : Sheet(over, Format(T_("burner_allow_domain", "Allow sending to {}"),
                         AddressText(domain))),
      allow_(std::move(allow)),
      days_(days) {
  auto* body = MakeNote(
      Format(T_("burner_allow_domain_body",
                "Its mail server can’t be authenticated, so an active URnetwork edge could read "
                "what you send there. This covers everything this device sends to {} until the "
                "time is up. For how long?"),
             AddressText(domain)));
  body->set_margin(0);
  column().append(*body);
  std::vector<Option> options;
  for (const int each : kDays) options.push_back({std::to_string(each), account::DaysText(each)});
  auto* choice = Gtk::make_managed<Choice>(T_("expires", "Expires"), options,
                                           [this](const std::string& id) {
                                             days_ = std::stoi(id);
                                             Draw();
                                           });
  choice->Set(std::to_string(days_));
  column().append(*choice);
  for (Gtk::Label** label : {&until_, &said_}) {
    *label = MakeNote({});
    (*label)->set_margin(0);
    column().append(**label);
  }
  SetFoot({Format(T_("burner_allow_domain", "Allow sending to {}"),
                  AddressText(domain)),
           [this] { allow_(days_); }});
  Draw();
}

void AllowDomainSheet::Show(const MailAllowedDomain& shown) {
  can_ = shown.can_allow;
  const std::string said =
      shown.act == urnet::SidecarMailAllowedActAllow ? AllowedTaskText(shown.task) : std::string();
  urnw::kit::SetTextOrCollapse(*said_, said);
  if (primary())
    SetButtonBusy(*primary(),
                  shown.act == urnet::SidecarMailAllowedActAllow && Running(shown.task));
  Draw();
}

void AllowDomainSheet::ShowEnds(const Ends& ends) {
  ends_ = ends;
  Draw();
}

void AllowDomainSheet::Draw() {
  const auto end = ends_.find(days_);
  urnw::kit::SetTextOrCollapse(*until_, end == ends_.end() || end->second == 0
                                            ? std::string()
                                            : AllowedUntilText(end->second));
  // the person sees until when before they agree to it
  if (primary()) primary()->set_sensitive(can_ && end != ends_.end() && end->second != 0);
}

// ---- under a message ------------------------------------------------------------------

AllowDomain::AllowDomain(const ScreenContext& context, const std::string& domain,
                         std::function<void()> writeAgain)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0),
      context_(context),
      domain_(domain),
      writeAgain_(std::move(writeAgain)) {
  button_ = MakeButton(ButtonKind::Text, {" ", [this] { Press(); }});
  WrapButton(*button_);
  Flush(*button_);
  append(*button_);
  set_visible(false);
  holder_ = std::make_unique<ControllerHolder<MailAllowed, MailAllowedSnapshot>>(
      context_.host.loops(), [this](const auto& snapshot) { Show(snapshot); },
      [domain](const MailAllowed& allowed) { allowed.showDomain(domain); });
  attached_ = context_.host.signal_sidecar().connect([this] { Attach(); });
  Attach();
}

AllowDomain::~AllowDomain() {
  attached_.disconnect();
  holder_->Close();
}

void AllowDomain::Attach() {
  const Attached attached = context_.host.attached();
  if (!attached.sidecar || !attached.api) {
    holder_->Close();
    set_visible(false);
    return;
  }
  holder_->Open(
      [attached] { return attached.sidecar->openMailAllowedViewController(*attached.api); });
}

void AllowDomain::Show(const std::shared_ptr<const MailAllowedSnapshot>& snapshot) {
  // without an answer it isn't known, and nothing is offered
  const bool known = snapshot && snapshot->shown && !snapshot->shown->domain.empty();
  set_visible(known);
  if (!known) return;
  allowed_ = snapshot->shown->allowed;
  const std::string domain = AddressText(domain_);
  button_->set_label(
      allowed_ ? Format(T_("burner_allow_domain_write", "Write to {} again"), domain)
               : Format(T_("burner_allow_domain", "Allow sending to {}"), domain));
  if (!sheet_) return;
  sheet_->Show(*snapshot->shown);
  if (allowed_) sheet_->close();
}

void AllowDomain::Press() {
  if (allowed_) return writeAgain_();
  sheet_ = std::make_unique<AllowDomainSheet>(*this, domain_, days_, [this](int days) {
    days_ = days;
    holder_->Act([domain = domain_, days](const MailAllowed& allowed) {
      allowed.allow(domain, days);
    });
  });
  if (holder_->snapshot() && holder_->snapshot()->shown) sheet_->Show(*holder_->snapshot()->shown);
  holder_->Act([this, main = context_.host.loops().main,
                alive = std::weak_ptr<bool>(alive_)](const MailAllowed& allowed) {
    AllowDomainSheet::Ends ends;
    for (const int days : kDays) ends[days] = allowed.endMillis(days);
    main([this, ends, alive] {
      if (!alive.expired() && sheet_) sheet_->ShowEnds(ends);
    });
  });
  sheet_->present();
}

// ---- the settings' section ------------------------------------------------------------

AllowedDomains::AllowedDomains(std::function<void()> retry,
                               std::function<void(const std::string&)> end)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0), end_(std::move(end)) {
  auto* page = MakeInner();
  page->AddTitle(T_("burner_allowed_domains", "Allowed domains"));
  rowsColumn_ = MakeInner();
  read_ = Gtk::make_managed<ReadBox>(*rowsColumn_, 1);
  read_->OnRetry(std::move(retry));
  page->AddBlock(*read_);
  rowsColumn_->AddNote(T_("burner_allowed_domains_note",
                          "This device sends mail to these domains although their mail servers "
                          "can’t be authenticated."));
  rows_ = Gtk::make_managed<KeyedRows>();
  rowsColumn_->AddCard(*rows_);
  append(*page);
  set_visible(false);
}

void AllowedDomains::Show(const MailAllowedSnapshot* snapshot) {
  const std::string state = snapshot && snapshot->read ? snapshot->read->state : std::string();
  // nothing yet, or none
  const bool shows = !state.empty() && state != urnet::SidecarReadLoading &&
                     state != urnet::SidecarReadEmpty;
  set_visible(shows);
  if (!shows) return;
  ReadWords words;
  words.failed = words.unavailable =
      T_("load_failed", "Couldn't load. Check your connection and try again.");
  read_->Show(ViewOf(snapshot->read, words));
  std::vector<KeyedRows::Item> rows;
  for (const MailAllowedDomain& domain : ValuesOf(snapshot->domains)) {
    rows.push_back({domain.domain, StampOf(domain), [this, domain](Row& row) {
                      row.SetTitle(AddressText(domain.domain));
                      row.ShowWhole();
                      row.SetNoteLines(-1);
                      const std::string task = AllowedTaskText(domain.task);
                      row.SetNote(AllowedUntilText(domain.end_millis) +
                                  (task.empty() ? "" : "\n" + task));
                      row.SetAction({T_("burner_allowed_end", "Stop allowing"),
                                     [this, name = domain.domain] { end_(name); }, false,
                                     domain.can_end});
                      row.SetBusy(Running(domain.task));
                    }});
  }
  rows_->Show(rows);
}

}  // namespace urnw::sidecar::burner
