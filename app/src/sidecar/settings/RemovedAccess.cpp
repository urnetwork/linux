// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/RemovedAccess.hpp"

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/settings/Settings.hpp"

namespace urnw::sidecar::settings {
namespace {

std::string ServiceOf(const RemovedAccess& access) {
  return SanitizeExternalDisplayText(access.service_name.empty() ? access.service_id
                                                                 : access.service_name);
}

std::string DevicesOf(const RemovedAccess& access) {
  std::string names;
  for (const std::string& name : ValuesOf(access.device_names))
    names += (names.empty() ? "" : ", ") + InSentence(SanitizeExternalDisplayText(name));
  return names.empty() ? T_("remote_harnesses_unnamed", "Unnamed device") : names;
}

// What replacing one does, or what comes before it where the service ends no single sign-in,
// whether or not a page of its own is known.
std::string ReplaceWords(const RemovedAccess& access) {
  const std::string service = InSentence(ServiceOf(access));
  return access.keeps_old
             ? Format(T_("removed_access_page_first",
                         "{} can’t end just one sign-in. First remove URnetwork in your account "
                         "there. Then sign in again here."),
                      service)
             : Format(T_("plans_replace_body",
                         "This ends the login at {} on all your devices. Then you sign in again."),
                      service);
}

}  // namespace

RemovedAccessBody RemovedAccessBodyOf(const std::optional<urnet::SidecarReadState>& read) {
  if (!read) return RemovedAccessBody::None;
  if (read->state == urnet::SidecarReadContent) return RemovedAccessBody::Listed;
  if (read->state == urnet::SidecarReadFailed || read->state == urnet::SidecarReadUnavailable)
    return RemovedAccessBody::Unread;
  return RemovedAccessBody::None;
}

std::string RemovedAccessTitle() {
  return T_("removed_access_title", "Removed devices may still have access");
}

std::string RemovedAccessIntro() {
  return T_("removed_access_intro",
            "Removing a device doesn’t end its sign-ins at other services. Check each of these.");
}

std::string RemovedAccessUnread() {
  return T_("removed_access_failed", "Couldn’t check what removed devices can still open.");
}

bool IsRemovedConnection(const RemovedAccess& access) {
  return access.kind_id == urnet::SidecarReplaceConnection;
}

bool IsRemovedCalendar(const RemovedAccess& access) {
  return access.kind_id == urnet::SidecarReplaceCalendar &&
         (access.form_id == urnet::SidecarCalendarFormCaldav ||
          access.form_id == urnet::SidecarCalendarFormIcs);
}

void DrawRemovedAccess(Row& row, const RemovedAccess& access) {
  row.SetTitle(SanitizeExternalDisplayText(access.label));
  row.ShowWhole();
  row.SetNoteLines(-1);
  const std::string where = JoinFacts(
      {IsRemovedConnection(access) ? ServiceOf(access) : SanitizeExternalDisplayText(access.host),
       SanitizeExternalDisplayText(access.account_name)});
  row.SetNote((where.empty() ? "" : where + "\n") + DevicesOf(access));
  row.SetGo();
}

std::string RemovedAccessHeld(const RemovedAccess& access) {
  return access.held ? T_("removed_access_held", "A removed device had access to this.")
                     : T_("removed_access_maybe", "A removed device may have had access to this.");
}

FactsCard::Facts RemovedAccessFacts(const RemovedAccess& access) {
  FactsCard::Facts facts = {{T_("removed_access_devices", "Removed devices"), DevicesOf(access)}};
  if (access.lost_or_stolen)
    facts.emplace_back(T_("approval_field_reason", "Reason"),
                       T_("other_device_gone", "Lost or stolen"));
  const std::string where =
      IsRemovedConnection(access) ? ServiceOf(access) : SanitizeExternalDisplayText(access.host);
  if (!where.empty()) facts.emplace_back(T_("connections_service", "Service"), where);
  if (!access.account_name.empty())
    facts.emplace_back(T_("account", "Account"), SanitizeExternalDisplayText(access.account_name));
  return facts;
}

std::vector<std::string> RemovedAccessWays(const RemovedAccess& access) {
  std::vector<std::string> ways;
  if (IsRemovedConnection(access)) {
    if (access.renewed)
      ways.push_back(T_("removed_access_renewed",
                        "You signed in again since, but the old sign-in may still work."));
    ways.push_back(ReplaceWords(access));
    if (!access.can_replace)
      ways.push_back(T_("removed_access_elsewhere",
                        "Replace it in the app on a device where this service is connected."));
  } else if (IsRemovedCalendar(access)) {
    if (access.gone)
      ways.push_back(T_("removed_access_gone",
                        "You removed this calendar here, but a removed device may still be able "
                        "to open it."));
    if (access.form_id == urnet::SidecarCalendarFormIcs) {
      ways.push_back(T_("removed_access_calendar_address",
                        "Anyone who has its address can still read it until you change the "
                        "address at the calendar’s provider."));
    } else if (std::string reach = CalendarReachWords(access.reach_id); !reach.empty()) {
      ways.push_back(std::move(reach));
    }
    if (!access.gone)
      ways.push_back(T_("removed_access_calendar_again", "After that, set this calendar up again."));
  }
  return ways;
}

Question ReplaceQuestion(const RemovedAccess& access) {
  return {Format(T_("plans_replace_title", "Replace your {} login?"),
                 InSentence(ServiceOf(access))),
          ReplaceWords(access), T_("plans_replace", "Replace"), true};
}

Question DismissQuestion(const RemovedAccess& access) {
  return {Format(T_("removed_access_dismiss_title", "Take {} off this list?"),
                 InSentence(SanitizeExternalDisplayText(access.label))),
          T_("removed_access_dismiss_body",
             "URnetwork can’t check that the old access ended. If it didn’t, whoever has the "
             "device can still use it."),
          T_("removed_access_dismiss", "Take off this list"), true};
}

}  // namespace urnw::sidecar::settings
