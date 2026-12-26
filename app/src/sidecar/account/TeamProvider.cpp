// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/TeamProvider.hpp"

#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::account {
namespace {

struct ActWords {
  std::string title;
  std::string act;
  std::string effect;
  std::string done;
};

ActWords WordsFor(const ProviderChange& change) {
  const std::string& act = change.act_id;
  if (act == urnet::SidecarTeamSignInRenew)
    return {T_("team_provider_renew", "Enter a new client secret"), T_("save", "Save"),
            T_("team_provider_renew_text",
               "Make the new secret at your provider first. The old one is replaced here."),
            T_("team_provider_renewed", "The new client secret is saved.")};
  if (act == urnet::SidecarTeamSignInRemove)
    return {Format(T_("team_provider_remove_title", "Remove {}?"),
                   InSentence(Outside(change.issuer))),
            T_("team_provider_remove", "Remove provider"),
            T_("team_provider_remove_effect",
               "People then sign in their own way. Those whose access has already ended stay out "
               "until you let them back in."),
            T_("team_provider_removed", "The provider is removed.")};
  if (act == urnet::SidecarTeamSignInRequire)
    return {T_("team_provider_require_title", "Require your provider’s sign-in?"),
            T_("team_provider_require", "Require this sign-in"),
            T_("team_provider_require_effect",
               "Nobody can sign in to the Team another way. Sign in through the provider yourself "
               "first."),
            T_("done", "Done")};
  if (act == urnet::SidecarTeamSignInNotRequire)
    return {T_("team_provider_not_require_title", "Allow other ways to sign in?"),
            T_("continue_txt", "Continue"),
            T_("team_provider_not_require_effect",
               "People can sign in to the Team their own way again."),
            T_("done", "Done")};
  if (act == urnet::SidecarTeamSignInReadmit)
    return {T_("team_late_confirm", "Let these people back in?"),
            T_("team_late_let_in", "Let back in"),
            T_("team_late_effect",
               "They can sign in their own way and use the Team again. The Team’s log keeps it."),
            Format(TN_("team_late_done", "{} person can use the Team again.",
                       "{} people can use the Team again.", change.let_in_count),
                   CountText(change.let_in_count))};
  return {};
}

}  // namespace

void ShowProviders(KeyedGroup& group, const std::vector<urnet::SidecarTeamProviderRow>& providers,
                   bool required, ProviderRights rights, const ProviderActs& acts) {
  struct Line {
    const urnet::SidecarTeamProviderRow* provider;
    char act;  // 0 for the provider itself
  };
  std::vector<Line> lines;
  std::vector<std::string> keys;
  const auto put = [&](const urnet::SidecarTeamProviderRow& provider, char act) {
    lines.push_back({&provider, act});
    keys.push_back(std::string(1, act ? act : 'p') + provider.id);
  };
  for (const auto& provider : providers) {
    put(provider, 0);
    if (rights.renew && provider.can_renew) put(provider, 'r');
    if (rights.remove) put(provider, 'x');
  }
  group.Show(keys, [&](Row& row, size_t i) {
    const auto& [provider, act] = lines[i];
    if (!act) {
      row.SetTitle(Outside(provider->issuer));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(JoinFacts(
          {Outside(provider->client_id),
           provider->used && providers.size() > 1 ? T_("team_provider_used", "Used to sign in")
                                                  : "",
           required ? T_("team_provider_required", "Required to sign in") : ""}));
      return;
    }
    const bool removes = act == 'x';
    row.SetTitle(removes ? T_("team_provider_remove", "Remove provider")
                         : T_("team_provider_renew", "Enter a new client secret"));
    row.SetDanger(removes);
    row.SetGo();
    row.OnPress([run = removes ? acts.remove : acts.renew, id = provider->id] { run(id); });
  });
}

std::string LateLine(const LatePerson& person) {
  return JoinFacts(
      {PersonId(person.email, person.member_id), TeamRole(person.role_id),
       person.end_millis > 0
           ? std::string(Format(T_("team_late_ended", "Ended {}"),
                                InSentence(InOwnDigits(LocalDate(person.end_millis / 1000)))))
           : std::string()});
}

ProviderChangeSheet::ProviderChangeSheet(
    Gtk::Widget& over, Acts acts, std::function<std::string(const std::string& errorId)> refusal)
    : acts_(std::move(acts)), refusal_(std::move(refusal)), sheet_(over) {}

std::string ProviderChangeSheet::Refusal(const ProviderChange& change) const {
  if (refusal_) {
    if (const std::string own = refusal_(change.error_id); !own.empty()) return own;
  }
  if (change.error_id == urnet::SidecarTeamErrorOwnSignInFirst)
    return T_("team_provider_error_own_sign_in",
              "Sign in through your provider yourself first. Then you can require it.");
  if (change.error_id == urnet::SidecarTeamErrorProviderGone ||
      change.error_id == urnet::SidecarTeamErrorNoProvider)
    return T_("team_provider_error_gone", "The provider is already removed.");
  return RefusalText(change.error_id, change.error_message);
}

void ProviderChangeSheet::Show(const std::optional<ProviderChange>& change) {
  const ActWords words = change ? WordsFor(*change) : ActWords{};
  if (words.title.empty()) {
    secret_ = nullptr;
    why_ = nullptr;
    sheet_.Show(std::nullopt);
    return;
  }
  const bool done = change->state_id == urnet::SidecarTeamStepDone;
  const bool failed = change->state_id == urnet::SidecarTeamStepFailed;
  // whether it was made isn't known: it is not sent a second time
  const bool unknown = failed && change->error_id == urnet::SidecarTeamErrorUnknown;
  const bool over = done || unknown;
  ActSheet::Face face;
  const int64_t id = face.id = change->id;
  face.phase = over ? "over" : "ask";
  face.title = words.title;
  if (!over) {
    face.act = Action{words.act, [this, id] { acts_.confirm(id); },
                      change->act_id == urnet::SidecarTeamSignInRemove, change->can_send};
    face.busy = change->state_id == urnet::SidecarTeamStepSending;
  }
  face.left = [this, id] { acts_.close(id); };
  if (sheet_.Show(face)) {
    secret_ = nullptr;
    why_ = nullptr;
    failed_ = false;
    Gtk::Box& column = sheet_.column();
    if (over) {
      column.append(*MakeParagraph(unknown ? Refusal(*change) : words.done));
      return;
    }
    column.append(*MakeParagraph(
        change->ends_required
            ? words.effect + " " +
                  T_("team_provider_remove_ends_required",
                     "Signing in through a provider is no longer required.")
            : words.effect));
    if (change->act_id == urnet::SidecarTeamSignInRenew) {
      secret_ = Gtk::make_managed<LineField>(T_("team_auth_client_secret", "Client secret"),
                                             LineField::Kind::Secret);
      secret_->onEdit = [this, id](const std::string& text) { acts_.secret(id, text); };
      column.append(*secret_);
    }
    if (change->people && !change->people->empty()) {
      auto* card = Gtk::make_managed<Group>();
      for (const LatePerson& person : *change->people) {
        auto* row = Gtk::make_managed<Row>();
        row->SetTitle(PersonName(person.email));
        row->ShowWhole();
        row->SetNoteLines(-1);
        row->SetNote(LateLine(person));
        card->Add(*row);
      }
      column.append(*card);
    }
    why_ = Gtk::make_managed<Why>();
    column.append(*why_);
  }
  if (over || !why_) return;
  // the controller let go of a refused one, so it is typed again
  if (secret_ && failed && !change->has_secret && !failed_) secret_->Clear();
  failed_ = failed;
  why_->Show(failed ? Refusal(*change) : std::string());
}

}  // namespace urnw::sidecar::account
