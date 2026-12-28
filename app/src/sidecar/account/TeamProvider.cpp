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
  if (act == urnet::SidecarTeamSignInNewKey)
    return {T_("team_key_new_title", "Make a new key?"), T_("team_key_new", "New key"),
            T_("team_key_new_text",
               "Sign-ins stay on the key in use. You switch once your provider has the new one."),
            T_("team_key_new_done", "The new key is at your key address.")};
  if (act == urnet::SidecarTeamSignInUseKey) {
    std::string text = T_("team_key_use_text",
                          "Your provider must have the new key first. If it doesn't, nobody can "
                          "sign in through it. The old key stays readable for a day.");
    if (change.key_fresh)
      text += "\n\n" + std::string(T_("team_key_use_fresh",
                                      "This key is less than a day old. A provider that reads "
                                      "your key address may still have the old one."));
    return {T_("team_key_use_title", "Use the new key?"),
            T_("team_key_use", "Use the new key"), text,
            T_("team_key_use_done", "Sign-ins use the new key.")};
  }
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

std::string KeyRefusal(const std::string& id) {
  if (id == urnet::SidecarTeamErrorKeyGone)
    return T_("team_key_error_gone", "This key is no longer there. The list was read again.");
  if (id == urnet::SidecarTeamErrorKeyWaits)
    return T_("team_key_error_waits", "There is a new key already. Use that one first.");
  return {};
}

KeyBlock::KeyBlock(Acts acts) : Gtk::Box(Gtk::Orientation::VERTICAL, 8), acts_(std::move(acts)) {
  append(*MakeSectionTitle(T_("team_key_title", "Sign-in key")));
  none_ = MakeNote(T_("team_key_none",
                      "This way needs a key of your Team. We keep its private half, and your "
                      "provider gets the public one."));
  append(*none_);
  append(rows_);
  addressText_ = MakeNote(T_("team_key_address_text",
                             "Give your provider this address. If it takes the key itself, copy "
                             "the public key."));
  append(*addressText_);
  append(why_);
  set_visible(false);
}

void KeyBlock::Show(const std::optional<Keys>& keys, const std::optional<ProviderChange>& change) {
  set_visible(keys.has_value());
  if (!keys) return;
  const auto& all = ValuesOf(keys->keys);
  const bool can = keys->reason_id.empty();
  none_->set_visible(all.empty());
  addressText_->set_visible(!keys->url.empty());

  // the address first, then each key with what can be done with it under it
  struct Line {
    char what;
    const Key* key;
  };
  std::vector<Line> lines;
  std::vector<std::string> ids;
  const auto put = [&](char what, const Key* key) {
    lines.push_back({what, key});
    ids.push_back(std::string(1, what) + (key ? key->id : ""));
  };
  if (can && (keys->can_make || keys->making)) put('m', nullptr);
  if (!keys->url.empty()) put('a', nullptr);
  for (const Key& key : all) {
    put('k', &key);
    if (can && key.can_use) put('u', &key);
  }
  if (can && keys->can_new) put('n', nullptr);
  rows_.Show(ids, [&](Row& row, size_t i) {
    const auto& [what, key] = lines[i];
    if (what == 'a') {
      ShowCopyRow(row, T_("team_key_address", "Key address"), keys->url, keys->url, false);
      return;
    }
    if (what == 'k') {
      const std::string made = Format(T_("team_key_made", "Made {}"),
                                      InSentence(DayText(key->made_millis)));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetTitle(key->state_id == urnet::SidecarTeamKeyUsed ? T_("team_key_in_use", "In use")
                   : key->state_id == urnet::SidecarTeamKeyNext
                       ? T_("team_key_next", "New, not in use")
                       : Format(T_("team_key_past", "Old, readable until {}"),
                                InSentence(DayAndTime(key->end_millis))));
      row.SetNote(made);
      row.SetAction({T_("team_key_copy", "Copy public key"),
                     [&row, pem = key->pem] { CopyText(row, pem); }});
      return;
    }
    if (what == 'm') {
      row.SetTitle(T_("team_key_make", "Make the key"));
      row.SetGo();
      row.SetBusy(keys->making);
      row.OnPress(acts_.make);
      return;
    }
    row.SetTitle(what == 'u' ? T_("team_key_use", "Use the new key") : T_("team_key_new", "New key"));
    row.SetGo();
    row.OnPress(what == 'u' ? std::function<void()>([this, id = key->id] { acts_.use(id); })
                            : acts_.renew);
  });
  // that the first one couldn't be made is said here, where it was asked for
  const bool failed = change && change->act_id == urnet::SidecarTeamSignInMakeKey &&
                      change->state_id == urnet::SidecarTeamStepFailed;
  std::string why = TeamReason(keys->reason_id);
  if (failed) {
    why = KeyRefusal(change->error_id);
    if (why.empty()) why = RefusalText(change->error_id, change->error_message);
  }
  why_.Show(why);
}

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

namespace {

// What the removal does to people's access, and once it is done what it did. Whose access
// stays open is read before the yes.
void AddEffect(Gtk::Box& column, const urnet::SidecarTeamProviderEffect& effect) {
  std::vector<std::string> says;
  if (0 < effect.open_count)
    says.push_back(Format(T_("team_idp_open",
                             "People whose access stays open without it: {}. Remove anyone it had "
                             "already shut out."),
                          CountText(effect.open_count)));
  if (0 < effect.bounded_count)
    says.push_back(Format(T_("team_idp_bounded",
                             "People who have to sign in through the next identity provider before "
                             "their deadline: {}"),
                          CountText(effect.bounded_count)));
  if (0 < effect.over_count)
    says.push_back(Format(T_("team_idp_over",
                             "People whose deadline has passed and who stay out: {}"),
                          CountText(effect.over_count)));
  if (effect.ends_sync)
    says.push_back(T_("team_idp_sync_ends", "Directory sync ends with it."));
  for (const std::string& text : says) column.append(*MakeParagraph(text));
  const auto& people = ValuesOf(effect.open);
  if (!people.empty()) {
    auto* card = Gtk::make_managed<Group>();
    for (const urnet::SidecarTeamOpenPerson& person : people) {
      auto* row = Gtk::make_managed<Row>();
      row->SetTitle(PersonName(person.email));
      row->ShowWhole();
      row->SetNoteLines(-1);
      row->SetNote(
          JoinFacts({PersonId(person.email, person.member_id), TeamRole(person.role_id)}));
      card->Add(*row);
    }
    column.append(*card);
  }
  if (effect.has_more_open)
    column.append(*MakeNote(T_("team_idp_open_more",
                               "More people keep their access than are named here. The team’s log "
                               "names all of them.")));
}

}  // namespace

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
  if (const std::string key = KeyRefusal(change.error_id); !key.empty()) return key;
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
  // what a removal does to people's access is read first
  const bool checks = change->state_id == urnet::SidecarTeamStepChecking;
  const bool unread =
      failed && change->act_id == urnet::SidecarTeamSignInRemove && !change->effect;
  const bool over = done || unknown || unread;
  ActSheet::Face face;
  const int64_t id = face.id = change->id;
  face.phase = over ? "over" : checks ? "checks" : "ask";
  face.title = words.title;
  if (!over && !checks) {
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
      column.append(*MakeParagraph(unknown || unread ? Refusal(*change) : words.done));
      if (done && change->effect) AddEffect(column, *change->effect);
      return;
    }
    if (checks) {
      column.append(*MakeSkeletonRows(2));
      return;
    }
    column.append(*MakeParagraph(
        change->ends_required
            ? words.effect + " " +
                  T_("team_provider_remove_ends_required",
                     "Signing in through a provider is no longer required.")
            : words.effect));
    if (change->effect_unknown)
      column.append(*MakeParagraph(
          T_("team_provider_remove_effect_unknown",
             "Some people keep their access without the provider, maybe also someone it had "
             "already shut out. This page can't say who. Once you're signed in, the Team's log "
             "names them.")));
    if (change->effect) AddEffect(column, *change->effect);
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
