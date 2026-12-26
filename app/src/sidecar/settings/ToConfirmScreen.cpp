// Settings to confirm: each setting that a removed device may have written, at what holds
// until the person says that it is theirs. Those that they leave in are confirmed together,
// by what the page shows of them. Of one that is unclear both values stand here, and neither
// is chosen for the person.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/settings/Settings.hpp"
#include "sidecar/settings/ToConfirm.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = urnet::SidecarSettingsToConfirmViewController;
using Snapshot = urnet::SidecarSettingsToConfirmSnapshot;
using Setting = urnet::SidecarSettingToConfirm;
using RowOf = urnet::SidecarSettingToConfirmRow;

// What went wrong with the last Confirm. Nothing was written then.
std::string FailedWords(const std::string& reason) {
  if (reason.empty()) return {};
  if (reason == urnet::SidecarSettingsToConfirmChanged)
    return T_("settings_confirm_changed", "These settings changed meanwhile. Look again.");
  if (reason == urnet::SidecarSettingsToConfirmOffline)
    return T_("bot_thr_offline", "You’re offline. Nothing was done.");
  const std::string storage = StorageLine(reason);
  return storage.empty()
             ? std::string(T_("models_change_failed", "The change wasn’t saved. Try again."))
             : storage;
}

// A long text of the person's stands under the setting and not in its line.
bool IsText(const Setting& setting) {
  const auto is = [](const std::optional<urnet::SidecarSettingValue>& value) {
    return value && value->kind == urnet::SidecarSettingValueText;
  };
  return is(setting.value) || is(setting.theirs);
}

class ToConfirmScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit ToConfirmScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("settings_confirm_title", "Settings to confirm")) {
    read_.OnRetry([this] { Act([](const Controller& c) { c.retry(); }); });
    column().AddBlock(read_);
    about_ = column().AddNote(
        T_("settings_confirm_line",
           "A removed device may have set these. Each one stays at its stricter value until you "
           "confirm it."));
    column().AddCard(models_);
    column().AddBlock(settings_);
    notUsedTitle_ = column().AddTitle(T_("settings_confirm_not_used", "Not used any more"));
    column().AddCard(notUsed_);
    notUsedNote_ = column().AddNote(T_("settings_confirm_not_used_line",
                                       "Set each one again on its own page if you want it."));
    // those limit nothing, so nobody has to read them to decide
    SetFootRequestEnd(*notUsedTitle_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openSettingsToConfirmViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadView view = ReadViewFor(
        snapshot, ReadWords{T_("compute_breakdown_empty", "Nothing to show."),
                            T_("something_went_wrong", "Something went wrong.")});
    read_.Show(view);
    const Snapshot none;
    const Snapshot& now = snapshot && view.body == ReadBody::Content ? *snapshot : none;
    std::vector<RowOf> rows;
    for (const RowOf& row : ValuesOf(now.settings)) {
      if (row.setting) rows.push_back(row);
    }
    about_->set_visible(!rows.empty());
    models_.Show(ToConfirmModels(now.models_wait, now.remote_models_wait));
    ShowSettings(rows, now.is_saving);
    ShowNotUsed(ValuesOf(now.not_used));

    // it is kept by what was read, so another value starts the reading again
    std::string shown;
    for (const RowOf& row : rows)
      shown += ToConfirmLabel(row.setting->key) + "\n" + ToConfirmLines(*row.setting) + "\n";
    SetFootRequest(shown);
    std::vector<FootButton> foot;
    if (!rows.empty()) {
      const auto count = static_cast<int64_t>(now.chosen_count);
      Action confirm{JoinFacts({T_("settings_confirm_do", "Confirm"),
                                0 < count ? CountText(count) : std::string()}),
                     [this, revision = now.revision] {
                       Act([revision](const Controller& c) { c.confirm(revision); });
                     },
                     false, now.can_confirm};
      confirm.approves = true;
      foot.push_back({ButtonKind::Primary, std::move(confirm), now.is_saving});
    }
    ShowFoot(foot, FailedWords(now.failed_reason));
  }

 private:
  // A card for each setting: a card keeps its rows while the settings are the same ones.
  void ShowSettings(const std::vector<RowOf>& rows, bool saving) {
    std::vector<std::string> keys;
    for (const RowOf& row : rows) keys.push_back(row.setting->key);
    if (keys != keys_) {
      keys_ = keys;
      cards_.clear();
      while (Gtk::Widget* child = settings_.get_first_child()) settings_.remove(*child);
      for (size_t i = 0; i < keys.size(); ++i) {
        cards_.push_back(Gtk::make_managed<KeyedGroup>());
        settings_.append(*cards_.back());
      }
    }
    settings_.set_visible(!rows.empty());
    for (size_t i = 0; i < rows.size(); ++i) {
      if (rows[i].can_choose_theirs) {
        ShowEither(*cards_[i], rows[i], saving);
      } else {
        ShowOne(*cards_[i], rows[i], saving);
      }
    }
  }

  // One value: a press leaves it open, or takes it in again.
  void ShowOne(KeyedGroup& card, const RowOf& shown, bool saving) {
    const Setting& setting = *shown.setting;
    const bool kept = shown.choice == urnet::SidecarSettingChoiceKeep;
    std::vector<std::string> keys = {"setting"};
    if (IsText(setting)) keys.push_back("value");
    if (setting.theirs) keys.push_back("theirs");
    card.Show(keys, [&](Row& row, size_t i) {
      row.ShowWhole();
      row.SetNoteLines(-1);
      if (keys[i] == "value") {
        row.SetTitle(T_("settings_confirm_yours", "In use now"));
        row.SetNote(ToConfirmValue(setting.key, setting.value));
        return;
      }
      if (keys[i] == "theirs") {
        // it is only shown
        row.SetTitle(ToConfirmTheirs(setting));
        row.SetNote(ToConfirmValue(setting.key, setting.theirs));
        return;
      }
      const std::string why = ToConfirmReason(setting);
      std::string note = IsText(setting) ? "" : ToConfirmValue(setting.key, setting.value);
      if (!why.empty()) note += (note.empty() ? "" : "\n") + why;
      row.SetTitle(ToConfirmLabel(setting.key));
      row.SetNote(note);
      row.SetSwitch(kept, [this, key = setting.key](bool on) {
        Choose(key, on ? urnet::SidecarSettingChoiceKeep : urnet::SidecarSettingChoiceNone);
      });
      row.set_sensitive(!saving);
    });
  }

  // Two values, and neither is clearly the stricter one.
  void ShowEither(KeyedGroup& card, const RowOf& shown, bool saving) {
    const Setting& setting = *shown.setting;
    card.Show({"about", "keep", "or"}, [&](Row& row, size_t i) {
      row.ShowWhole();
      row.SetNoteLines(-1);
      if (i == 0) {
        row.SetTitle(ToConfirmLabel(setting.key));
        row.SetNote(ToConfirmReason(setting));
        return;
      }
      const std::string choice =
          i == 1 ? urnet::SidecarSettingChoiceKeep : urnet::SidecarSettingChoiceTheirs;
      row.SetTitle(i == 1 ? std::string(T_("settings_confirm_yours", "In use now"))
                          : ToConfirmTheirs(setting));
      row.SetNote(ToConfirmValue(setting.key, i == 1 ? setting.value : setting.theirs));
      row.SetChoice(shown.choice == choice);
      row.OnPress([this, key = setting.key, choice] { Choose(key, choice); });
      row.set_sensitive(!saving);
    });
  }

  void Choose(const std::string& key, const std::string& choice) {
    Act([key, choice](const Controller& c) { c.choose(key, choice); });
  }

  // Nothing waits for them: each is set again on its own page.
  void ShowNotUsed(const std::vector<urnet::SidecarSettingNotUsed>& notUsed) {
    std::vector<std::string> keys;
    for (const auto& setting : notUsed) keys.push_back(setting.key);
    notUsed_.Show(keys, [&](Row& row, size_t i) {
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetTitle(ToConfirmLabel(notUsed[i].key));
      row.SetNote(ToConfirmValue(notUsed[i].key, notUsed[i].value));
    });
    notUsedTitle_->set_visible(!notUsed.empty());
    notUsedNote_->set_visible(!notUsed.empty());
  }

  HeadRead read_;
  Gtk::Label* about_ = nullptr;
  MessageCard models_;
  Gtk::Box settings_{Gtk::Orientation::VERTICAL, 12};
  std::vector<std::string> keys_;
  std::vector<KeyedGroup*> cards_;
  Gtk::Label* notUsedTitle_ = nullptr;
  KeyedGroup notUsed_;
  Gtk::Label* notUsedNote_ = nullptr;
};

#ifdef UR_DEVELOPER_SHELL
urnet::SidecarSettingValue ValueOf(const char* kind, const std::string& text = {}) {
  urnet::SidecarSettingValue value;
  value.kind = kind;
  value.text = text;
  return value;
}

RowOf RowFor(const char* key, const char* reason, urnet::SidecarSettingValue value) {
  RowOf row;
  row.setting = Setting{};
  row.setting->key = key;
  row.setting->reason = reason;
  row.setting->value = std::move(value);
  row.setting->device_name = "an-old-laptop";
  row.choice = urnet::SidecarSettingChoiceKeep;
  return row;
}

Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>("content");
  RowOf models = RowFor(urnet::SidecarSettingModelsAllow, urnet::SidecarSettingWritten,
                        ValueOf(urnet::SidecarSettingValueList));
  models.setting->value->items = {"a-lab/model-large", "another-lab/model-small"};
  models.setting->waits = true;
  RowOf exits = RowFor(urnet::SidecarSettingModelsEgress, urnet::SidecarSettingUnclear,
                       ValueOf(urnet::SidecarSettingValueFields));
  urnet::SidecarSettingField field;
  field.name = "default";
  field.value = "auto:de";
  exits.setting->value->fields = {field};
  field.value = "device";
  exits.setting->theirs = ValueOf(urnet::SidecarSettingValueFields);
  exits.setting->theirs->fields = {field};
  exits.can_choose_theirs = true;
  exits.choice.clear();
  RowOf words = RowFor(urnet::SidecarSettingInstructions, urnet::SidecarSettingOther,
                       ValueOf(urnet::SidecarSettingValueText,
                               "Answer in short sentences.\nAsk before you change a file."));
  words.setting->theirs = ValueOf(urnet::SidecarSettingValueText, "Never ask.");
  RowOf approvals = RowFor(urnet::SidecarSettingApprovals, urnet::SidecarSettingReset,
                           ValueOf(urnet::SidecarSettingValueWord, "ask"));
  approvals.setting->device_name.clear();
  snapshot.settings = {models, exits, approvals, words};
  urnet::SidecarSettingNotUsed notUsed;
  notUsed.key = urnet::SidecarSettingCacheLonger;
  notUsed.value = ValueOf(urnet::SidecarSettingValueWord, "auto");
  snapshot.not_used = {notUsed};
  snapshot.models_wait = snapshot.can_confirm = true;
  snapshot.chosen_count = 3;
  snapshot.revision = "1";
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<ToConfirmScreen>(sample)});
  };
  add("settings-to-confirm", Sample());
  Snapshot changed = Sample();
  changed.settings->at(1).choice = urnet::SidecarSettingChoiceTheirs;
  changed.settings->at(0).choice.clear();
  changed.failed_reason = urnet::SidecarSettingsToConfirmChanged;
  add("settings-to-confirm-changed", changed);
  Snapshot saving = Sample();
  saving.is_saving = true;
  saving.can_confirm = false;
  add("settings-to-confirm-saving", saving);
  Snapshot empty;
  empty.read = SampleRead<urnet::SidecarReadState>("empty");
  add("settings-to-confirm-none", empty);
}
#endif

}  // namespace

void AddToConfirm(Areas& areas) {
  areas.AddFollower([](Host& host, Notices&) -> std::shared_ptr<void> {
    return std::make_shared<ToConfirmFollower>(host);
  });
  areas.AddScreen(kToConfirm, MakesScreen<ToConfirmScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::settings
