// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/ProviderKeyScreen.hpp"

#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/compute/ProviderKeyRules.hpp"
#include "sidecar/bot/compute/ProviderKeyWords.hpp"
#include "sidecar/bot/compute/ProviderKeysPart.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarProviderKeysViewController;

constexpr const char* kMonth = "month";
constexpr const char* kAll = "all";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string About(int64_t nanoUsd) {
  return Format(T_("provider_key_about", "About {}"), MoneyText(nanoUsd, Money::Balance));
}

ReadWords KeysWords() {
  const std::string failed = T_("provider_keys_failed", "Your provider keys couldn’t be read.");
  return {failed, failed, failed};
}

}  // namespace

ProviderKeyScreen::ProviderKeyScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("provider_keys_title", "Your provider keys"), std::move(link)) {
  act_ = [this](std::function<void(const Controller&)> act) { Act(std::move(act)); };
  column().AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  column().AddCard(removed_);
  column().AddBlock(error_);
  column().AddCard(absent_);
  page_.SetUnder(0);
  column().AddBlock(page_);

  page_.AddBlock(noticesBox_);
  auto* month = Gtk::make_managed<Group>();
  spent_.SetTitle(T_("skills_spent", "Spent this month"));
  limit_.SetTitle(T_("skills_limit", "Monthly limit"));
  month->Add(spent_);
  month->Add(limit_);
  page_.AddCard(*month);
  unsettled_ = page_.AddNote({});
  limitNote_ = page_.AddNote({});
  modelsTitle_ = page_.AddTitle(T_("models_title", "Models"));
  page_.AddCard(models_);
  programsTitle_ = page_.AddTitle(T_("programs_section_other", "Other programs"));
  page_.AddCard(programs_);
  programsNote_ = page_.AddNote({});
  page_.AddTitle(T_("provider_key_usage", "Usage by model"));
  page_.AddBlock(usageRead_);
  usageRead_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  window_ = Gtk::make_managed<Choice>(
      T_("provider_key_usage", "Usage by model"),
      std::vector<Option>{{kMonth, T_("provider_key_this_month", "This month")},
                          {kAll, T_("compute_window_all", "All time")}},
      [this](const std::string& id) {
        allTime_ = id == kAll;
        if (shown_ && shown_->page) DrawUsage(*shown_->page);
      });
  window_->Set(kMonth);
  page_.AddBlock(*window_);
  page_.AddCard(usage_);
  auto* more = Gtk::make_managed<Group>();
  auto* leaves = Gtk::make_managed<Row>(T_("models_exits_title", "Where calls leave from"));
  leaves->SetGo();
  leaves->OnPress([this] { this->context().open(ExitsRoute(route().argument)); });
  more->Add(*leaves);
  sees_ = Gtk::make_managed<Row>();
  sees_->SetGo();
  sees_->OnPress([this] {
    Act([key = route().argument](const Controller& c) { c.readTerms(key); });
  });
  more->Add(*sees_);
  page_.AddCard(*more);

  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openProviderKeysViewController(api);
  });
}

void ProviderKeyScreen::Draw(const Snapshot* snapshot) {
  shown_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  const ReadView view = ReadViewFor(snapshot, KeysWords());
  read_.Show(view);
  const bool content = snapshot && view.body == ReadBody::Content;
  const bool page = content && snapshot->page && snapshot->page->row;
  ShowRemovedKey(removed_, content ? snapshot : nullptr, act_, [this] { context().back(); });
  const bool removed = content && !snapshot->removed_name.empty();
  page_.set_visible(page);
  absent_.set_visible(false);
  if (page) {
    DrawPage(*snapshot);
  } else {
    SetMenu({});
    error_.Show({}, {}, {});
    if (content && !removed) DrawAbsent(*snapshot);
  }
  ShowKeyStep(sheet_, *this, snapshot, act_);
}

// Not open yet, or not connected: a model's row and a run lead here by the provider.
void ProviderKeyScreen::DrawAbsent(const Snapshot& snapshot) {
  const KeyRow* key = nullptr;
  for (const KeyRow& row : ValuesOf(snapshot.keys)) {
    if (row.key == route().argument) key = &row;
  }
  if (key) SetTitle(KeyTitle(key->name));
  if (key && !key->can_connect) {
    if (std::exchange(asked_, true)) return;
    Act([id = key->key](const Controller& c) { c.openKey(id); });
    return;
  }
  if (!snapshot.error_id.empty()) {
    const std::string name = key ? key->name : std::string();
    error_.Show(KeyErrorWords(snapshot.error_id, name, {}, snapshot.address_max_count), name,
                snapshot.provider_text,
                Action{T_("got_it", "Got it"),
                       [this] { Act([](const Controller& c) { c.clearError(); }); }});
  }
  absent_.Show(key ? std::vector<std::string>{key->key} : std::vector<std::string>{},
               [&](Row& row, size_t) {
                 row.SetTitle(Shown(key->name));
                 row.SetAction({T_("plans_connect", "Connect"),
                                [this, provider = key->provider] {
                                  Act([provider](const Controller& c) { c.connect(provider); });
                                },
                                false, !snapshot.step});
               });
}

void ProviderKeyScreen::DrawPage(const Snapshot& snapshot) {
  const urnet::SidecarProviderKeyPage& page = *snapshot.page;
  const KeyRow& key = *page.row;
  const bool free = !snapshot.step;
  asked_ = false;  // a page that closes by itself is asked for again
  const std::string name = InSentence(Shown(key.name));
  SetTitle(KeyTitle(key.name));

  std::vector<Action> menu;
  const auto act = [this, id = key.key](void (Controller::*run)(const std::string&) const) {
    return [this, id, run] { Act([id, run](const Controller& c) { (c.*run)(id); }); };
  };
  if (key.can_replace)
    menu.push_back({T_("plans_replace", "Replace"), act(&Controller::replace), false, free});
  if (key.can_check)
    menu.push_back({T_("compute_pay_check", "Check again"), act(&Controller::checkAgain), false,
                    free});
  if (key.can_remove)
    menu.push_back({T_("remove", "Remove"), act(&Controller::remove), true, free});
  SetMenu(menu);

  const bool wrong = !snapshot.error_id.empty();
  error_.Show(wrong ? KeyErrorWords(snapshot.error_id, key.name, {}, snapshot.address_max_count)
                    : std::string(),
              key.name, wrong ? snapshot.provider_text : std::string(),
              Action{T_("got_it", "Got it"),
                     [this] { Act([](const Controller& c) { c.clearError(); }); }});
  DrawNotices(key, free);

  spent_.SetValue(key.spent_known ? About(key.spent_nano_usd)
                                  : std::string(T_("provider_key_unknown", "Not known yet")));
  const std::string limit = key.no_limit ? std::string(T_("provide_share_no_limit", "No limit"))
                                         : MoneyText(key.limit_nano_usd, Money::Balance);
  if (key.can_choose) {
    limit_.SetGo(limit);
    limit_.OnPress(act(&Controller::choose));
  } else {
    limit_.SetValue(limit);
    limit_.OnPress({});
  }
  limit_.set_sensitive(free);
  SetWords(*unsettled_,
           Format(T_("provider_key_unsettled",
                     "Includes up to {} for calls whose cost isn’t known yet."),
                  MoneyText(key.unsettled_nano_usd, Money::Balance)));
  unsettled_->set_visible(key.unsettled_nano_usd != 0);
  SetWords(*limitNote_,
           Format(T_("provider_key_limit_exact", "Set a limit at {} too. That one is exact."),
                  name));
  limitNote_->set_visible(!key.no_limit);

  const auto& models = ValuesOf(page.models);
  std::vector<std::string> keys;
  for (const auto& model : models) keys.push_back(model.key);
  // the limit's page is that of the models too
  if (!models.empty() && key.can_choose) keys.push_back(" choose");
  modelsTitle_->set_visible(!models.empty());
  models_.Show(keys, [&](Row& row, size_t index) {
    row.ShowWhole();
    if (index == models.size()) {
      row.SetTitle(T_("provider_key_choose", "Choose models"));
      row.SetGo();
      row.OnPress(act(&Controller::choose));
      row.set_sensitive(free);
      return;
    }
    row.SetTitle(Shown(models[index].title));
    row.SetNote(KeyPriceWords(models[index]));
  });

  const auto& programs = ValuesOf(page.apps);
  keys.clear();
  bool needsLimit = false;
  for (const auto& program : programs) {
    keys.push_back(program.key);
    needsLimit = needsLimit || (program.here && !program.allowed && !program.can_allow);
  }
  programsTitle_->set_visible(!programs.empty());
  programs_.Show(keys, [&](Row& row, size_t index) {
    const auto& program = programs[index];
    row.ShowWhole();
    if (program.here) {
      row.SetTitle(Shown(program.name));
      row.SetSwitch(program.allowed, [this, id = key.key, harness = program.harness](bool on) {
        Act([id, harness, on](const Controller& c) { c.setAllowed(id, harness, on); });
      });
    } else {
      // another computer's switch is turned there
      row.SetTitle(Format(
          T_("plans_gateway_row", "{0} on {1}"), InSentence(Shown(program.name)),
          InSentence(program.device_name.empty()
                         ? std::string(T_("bot_sessions_another_device", "Another device"))
                         : Shown(program.device_name))));
      row.SetValue(program.allowed ? T_("on", "On") : T_("off", "Off"));
    }
    row.set_sensitive(program.allowed || program.can_allow || !program.here);
    row.SetSaving(!free);
  });
  programsNote_->set_visible(!programs.empty());
  SetWords(*programsNote_,
           needsLimit
               ? T_("provider_key_error_needs_limit",
                    "Other programs can use this key only while it has a monthly limit.")
               : T_("provider_key_apps_note",
                    "Turning one off stops it at once, but not a call that is already under way."));

  DrawUsage(page);
  sees_->SetTitle(Format(T_("provider_key_sees", "What {} sees"), name));
  sees_->set_sensitive(free);
}

void ProviderKeyScreen::DrawUsage(const urnet::SidecarProviderKeyPage& page) {
  const ReadWords words{
      T_("provider_key_usage_none", "Not used yet"),
      T_("provider_key_usage_failed", "The usage couldn’t be read."),
      T_("provider_key_usage_failed", "The usage couldn’t be read."),
  };
  const ReadView view = page.usage_read
                            ? ReadViewOf(*page.usage_read, words, UnavailableLine({}), LockedLine())
                            : UnavailableView(words);
  usageRead_.Show(view);
  static const std::vector<urnet::SidecarProviderKeyUsageRow> none;
  const auto& usage = view.body == ReadBody::Content ? ValuesOf(page.usage) : none;
  window_->set_visible(!usage.empty());
  std::vector<std::string> keys;
  for (const auto& row : usage) keys.push_back(row.key);
  usage_.Show(keys, [&](Row& row, size_t index) {
    const auto& use = usage[index];
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetTitle(Shown(use.name));
    row.SetNote(JoinFacts(
        {Format(T_("provider_key_tokens", "{0} tokens in · {1} out"),
                CountText(allTime_ ? use.all_time_input_tokens : use.month_input_tokens),
                CountText(allTime_ ? use.all_time_output_tokens : use.month_output_tokens)),
         use.not_reported_call_count == 0 ? std::string()
                                          : Format(T_("provider_key_not_reported",
                                                      "Not reported: {}"),
                                                   CountText(use.not_reported_call_count))}));
    row.SetValue(About(allTime_ ? use.all_time_nano_usd : use.month_nano_usd));
  });
}

// ---- what a key asks --------------------------------------------------------------------

// Made again only where one changed: the focus stays on what the person is about to press.
void ProviderKeyScreen::DrawNotices(const KeyRow& key, bool free) {
  const auto& notices = ValuesOf(key.notices);
  std::string made = key.revision + (free ? " free" : "") + (key.can_replace ? " replace" : "") +
                     (key.can_check ? " check" : "") + (key.can_choose ? " choose" : "");
  for (const std::string& notice : notices) made += "\n" + notice;
  noticesBox_.set_visible(!notices.empty());
  if (made == notices_) return;
  notices_ = std::move(made);
  while (auto* child = noticesBox_.get_first_child()) noticesBox_.remove(*child);
  for (const std::string& notice : notices) {
    if (auto* card = MakeNotice(notice, key, free)) noticesBox_.append(*card);
  }
}

Gtk::Widget* ProviderKeyScreen::MakeNotice(const std::string& notice, const KeyRow& key,
                                           bool free) {
  const std::string name = InSentence(Shown(key.name));
  const Action replace{T_("plans_replace", "Replace"),
                       [this, id = key.key] {
                         Act([id](const Controller& c) { c.replace(id); });
                       },
                       false, free && key.can_replace};
  const auto tell = [](const Glib::ustring& words, const std::optional<Action>& action = {}) {
    auto* card = Gtk::make_managed<MessageCard>();
    card->Show(words, action);
    return card;
  };
  if (notice == urnet::SidecarProviderKeyNoticeTypeAgain) {
    return MakeAttention({T_("provider_key_type_again",
                             "This key was typed on a device you removed. Enter a key again."),
                          {}, {}, {replace}});
  }
  if (notice == urnet::SidecarProviderKeyNoticeRefused) {
    return MakeAttention(
        {Format(T_("provider_key_refused", "{} refused this key."), name), {}, {}, {replace}});
  }
  if (notice == urnet::SidecarProviderKeyNoticeChoices) {
    const auto answer = [this, id = key.key, revision = key.revision](bool keep) {
      return [this, id, revision, keep] {
        Act([id, revision, keep](const Controller& c) { c.answerChoices(id, revision, keep); });
      };
    };
    return MakeAttention(
        {T_("provider_key_choices",
            "The limit and models of this key were last changed on a device you removed. Until "
            "you answer, the stricter ones count."),
         JoinFacts({KeyLimitWords(key.unconfirmed_no_limit, key.unconfirmed_limit_nano_usd),
                    Format(TN_("models_allow_some", "{} model", "{} models",
                               static_cast<unsigned long>(key.unconfirmed_model_count)),
                           CountText(key.unconfirmed_model_count))}),
         {},
         {{T_("provider_key_choices_strict", "Use the stricter"), answer(false), false, free},
          {T_("provider_key_choices_keep", "Keep these"), answer(true), false, free}}});
  }
  if (notice == urnet::SidecarProviderKeyNoticeFormer) {
    return MakeAttention(
        {Format(T_("provider_key_former",
                   "A device you removed had this key. Make a new one at {}, and replace it here."),
                name),
         {},
         {},
         {replace,
          {T_("provider_key_former_keep", "Keep this key"),
           [this, id = key.key, revision = key.revision] {
             Act([id, revision](const Controller& c) { c.keepKey(id, revision); });
           },
           false, free}}});
  }
  if (notice == urnet::SidecarProviderKeyNoticeWaiting) {
    return tell(T_("plans_waiting_for_copy", "Waiting for another of your devices"));
  }
  if (notice == urnet::SidecarProviderKeyNoticeUnchecked) {
    std::optional<Action> check;
    if (key.can_check) {
      check = Action{T_("compute_pay_check", "Check again"),
                     [this, id = key.key] {
                       Act([id](const Controller& c) { c.checkAgain(id); });
                     },
                     false, free};
    }
    return tell(T_("provider_key_unchecked", "This key hasn’t been checked yet."), check);
  }
  if (notice == urnet::SidecarProviderKeyNoticeOpen) {
    return tell(T_("provider_key_open_address",
                   "This address answers without a key, so we couldn’t check yours."));
  }
  if (notice == urnet::SidecarProviderKeyNoticeUnpriced) {
    std::optional<Action> choose;
    if (key.can_choose) {
      choose = Action{T_("provider_key_choose", "Choose models"),
                      [this, id = key.key] {
                        Act([id](const Controller& c) { c.choose(id); });
                      },
                      false, free};
    }
    return tell(T_("provider_key_unpriced", "With a limit, a model without a price isn’t used."),
                choose);
  }
  return nullptr;
}

}  // namespace urnw::sidecar::bot
