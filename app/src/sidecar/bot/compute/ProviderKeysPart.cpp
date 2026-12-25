// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/ProviderKeysPart.hpp"

#include <utility>

#include "DisplayText.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/bot/compute/ProviderKeyRules.hpp"
#include "sidecar/bot/compute/ProviderKeyWords.hpp"
#include "sidecar/bot/compute/TierParts.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarProviderKeysViewController;
using Snapshot = urnet::SidecarProviderKeysSnapshot;
using KeyRow = urnet::SidecarProviderKeyRow;

static_assert(std::string_view(urnet::SidecarProviderKeyNoticeTypeAgain) == "type_again" &&
              std::string_view(urnet::SidecarProviderKeyNoticeRefused) == "refused" &&
              std::string_view(urnet::SidecarProviderKeyNoticeChoices) == "choices" &&
              std::string_view(urnet::SidecarProviderKeyNoticeFormer) == "former");

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

}  // namespace

ProviderKeysPart::ProviderKeysPart(ProviderKeysAct act,
                                   std::function<void(const std::string& key)> open)
    : act_(std::move(act)), open_(std::move(open)) {
  SetUnder(0);
  AddTitle(T_("provider_keys_title", "Your provider keys"));
  AddCard(removed_);
  AddBlock(error_);
  AddBlock(read_);
  read_.OnRetry([this] { act_([](const Controller& c) { c.refresh(); }); });
  AddCard(keys_);
  AddCard(another_);
  AddNote(T_("provider_keys_about",
             "Your agents can use models with your own key from a provider. The provider bills "
             "you, and your compute balance isn’t used."));
}

void ProviderKeysPart::Show(const Snapshot* snapshot) {
  const std::string failed = T_("provider_keys_failed", "Your provider keys couldn’t be read.");
  const ReadView view = ReadViewFor(snapshot, ReadWords{failed, failed, failed});
  read_.Show(view);
  static const std::vector<KeyRow> none;
  const auto& keys = snapshot && view.body == ReadBody::Content ? ValuesOf(snapshot->keys) : none;
  const bool free = snapshot && !snapshot->step;  // one act at a time
  ShowRemovedKey(removed_, snapshot, act_);
  std::string of;
  std::vector<std::string> names;
  for (const KeyRow& key : keys) {
    names.push_back(key.key);
    if (snapshot->error_key == key.key) of = key.name;
  }
  const bool wrong = snapshot && !snapshot->error_id.empty();
  error_.Show(
      wrong ? KeyErrorWords(snapshot->error_id, of, {}, snapshot->address_max_count)
            : std::string(),
      of, wrong ? snapshot->provider_text : std::string(),
      Action{T_("got_it", "Got it"), [this] { act_([](const Controller& c) { c.clearError(); }); }});
  keys_.Show(names, [&](Row& row, size_t index) { DrawRow(row, keys[index], free); });
  another_.Show(!keys.empty() && snapshot->can_add_address ? std::vector<std::string>{"another"}
                                                           : std::vector<std::string>{},
                [&](Row& row, size_t) {
                  row.SetTitle(T_("provider_keys_add_address", "Add another address"));
                  row.ShowWhole();
                  row.SetGo();
                  row.OnPress([this] { act_([](const Controller& c) { c.addAddress(); }); });
                  row.set_sensitive(free);
                });
  // a key that was just saved: the controller opened its page, which is a page of its own here
  if (snapshot && snapshot->page && snapshot->page->row && !snapshot->step) {
    act_([](const Controller& c) { c.openKey(""); });
    open_(snapshot->page->row->key);
  }
  ShowKeyStep(sheet_, *this, snapshot, act_);
}

void ProviderKeysPart::DrawRow(Row& row, const KeyRow& key, bool free) {
  row.ShowWhole();
  row.SetNoteLines(-1);
  row.SetTitle(Shown(key.name));
  SetTier(row, key.tier_id);
  if (key.can_connect) {
    row.SetNote(KeyStateWords(key));
    row.OnPress({});
    row.SetAction({T_("plans_connect", "Connect"),
                   [this, provider = key.provider] {
                     act_([provider](const Controller& c) { c.connect(provider); });
                   },
                   false, free});
    return;
  }
  const std::string state = KeyStateWords(key);
  const int64_t asks = AsksOfPerson(ValuesOf(key.notices));
  if (asks > 0) {
    // the dot and what it is: a new key, or a question on its page
    row.SetNote(KeyMonthWords(key));
    row.SetStatus(Dot::Caution,
                  !state.empty() ? state
                                 : Format(T_("program_status_needs_you", "Needs you ({})"),
                                          CountText(asks)),
                  true);
  } else {
    row.SetNote(JoinFacts({state, KeyMonthWords(key)}));
    row.SetGo();
  }
  row.OnPress([this, id = key.key] { open_(id); });
  row.set_sensitive(free);
}

void ShowRemovedKey(MessageCard& card, const Snapshot* snapshot, const ProviderKeysAct& act,
                    std::function<void()> then) {
  if (!snapshot || snapshot->removed_name.empty()) {
    card.Show("");
    return;
  }
  const std::string name = InSentence(Shown(snapshot->removed_name));
  const std::string& url = snapshot->removed_key_page_url;
  card.Show(Format(T_("provider_keys_removed",
                      "Removed from your devices. It still works until you delete it at {}."),
                   name),
            Action{url.empty() ? std::string(T_("got_it", "Got it"))
                               : Format(T_("provider_key_open", "Open {}"), name),
                   [url, act, then] {
                     if (!url.empty()) ext_launch::OpenUri(url);
                     act([](const Controller& c) { c.clearError(); });
                     if (then) then();
                   }});
}

}  // namespace urnw::sidecar::bot
