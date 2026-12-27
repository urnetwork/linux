// Spam, beside Rules in Mail tools: whether a model looks at new mail besides the filter,
// which one, and what a report of spam sends. Which models there are, who can read the
// mail and what may be chosen is the sdk's (sidecar_mail_spam_view_controller.go).
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/compute/TierParts.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using Spam = urnet::SidecarMailSpamViewController;
using SpamSnapshot = urnet::SidecarMailSpamSnapshot;
using Choice = urnet::SidecarMailSpamChoice;

std::string ModelName(const Choice& choice) {
  if (choice.kind_id == urnet::SidecarMailSpamKindFilter)
    return T_("burner_spam_model_filter", "Your filter alone");
  if (choice.kind_id == urnet::SidecarMailSpamKindDevice)
    return T_("burner_spam_model_device", "This device’s model");
  return TheirText(choice.model_name);
}

// Who can read the mail that the model gets.
std::string ReadsWords(const Choice& choice) {
  const std::string& kind = choice.kind_id;
  if (kind == urnet::SidecarMailSpamKindDevice)
    return T_("burner_spam_model_device_line", "Nothing leaves the device.");
  if (kind == urnet::SidecarMailSpamKindSealed)
    return T_("burner_spam_model_sealed_line",
              "Runs in a sealed machine. Nobody else can read your mail.");
  const std::string provider = InSentence(TheirText(choice.provider_name));
  if (kind == urnet::SidecarMailSpamKindProvider)
    return Format(T_("burner_spam_model_provider_line", "{} can read the mail it gets."), provider);
  if (kind == urnet::SidecarMailSpamKindKey)
    return Format(T_("burner_spam_model_key_line",
                     "{} can read the mail it gets. Paid with your own key."), provider);
  return {};
}

// Why the model reads nothing here, or wasn't chosen.
std::string WhyWords(const std::string& why) {
  if (why.empty()) return {};
  if (why == urnet::SidecarMailSpamModelUnread)
    return T_("burner_rule_model_unread",
              "Couldn’t check whether AI models can run on this device.");
  if (why == urnet::SidecarMailSpamModelNotReady)
    return T_("burner_spam_why_model_not_ready", "This device’s model isn’t downloaded.");
  if (why == urnet::SidecarMailSpamNoModel)
    return T_("burner_spam_why_no_model",
              "This device can’t run a model. Your other devices use theirs.");
  if (why == urnet::SidecarMailSpamDayLimit)
    return T_("burner_spam_why_day_limit",
              "It has read as many emails as it may today. It goes on tomorrow.");
  if (why == urnet::SidecarMailSpamDisclosure)
    return T_("burner_spam_why_disclosure", "First accept who can read your mail.");
  if (why == urnet::SidecarMailSpamNoBalance)
    return T_("burner_spam_why_no_balance", "The balance or limit it’s paid from is used up.");
  if (why == urnet::SidecarMailSpamNotReached)
    return T_("burner_spam_why_not_reached",
              "This model can’t be reached now. It’s asked again by itself.");
  return T_("burner_spam_why_not_allowed", "Your settings or your team’s don’t allow this model.");
}

class SpamScreen : public Screen {
 public:
  explicit SpamScreen(const ScreenContext& context)
      : Screen(context, T_("burner_spam_title", "Spam")) {
    EnsureBurnerCss();
    column().AddCard(error_);
    page_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*page_, 4);
    read_->OnRetry([this] { Act([](const Spam& c) { c.refresh(); }); });
    column().AddBlock(*read_);
    page_->AddTitle(T_("burner_spam_model", "Look for spam with"));
    page_->AddCard(models_);
    page_->AddNote(T_("burner_spam_model_line",
                      "Your filter always runs. A model also reads new mail that your filter lets "
                      "through. It never reads mail with a sign-in code or link. It reads mail "
                      "from people you wrote to lately only if the sender check failed."));
    auto* reports = page_->AddGroup();
    reports_ = reports;
    report_ = Gtk::make_managed<Row>(T_("burner_spam_report", "Report spam to URnetwork"));
    report_->SetNoteLines(-1);
    reports->Add(*report_);
    provider_ = Gtk::make_managed<Row>(T_("burner_spam_report_provider",
                                          "Report other spam to the sender’s provider"));
    provider_->SetNoteLines(-1);
    provider_->SetNote(T_("burner_spam_report_provider_line",
                          "The provider gets the whole message and your address. You approve "
                          "each report before it goes."));
    reports->Add(*provider_);
    tap_ = page_->AddNote(T_("burner_spam_report_tap",
                             "Marking a message as spam reports nothing. It’s reported when you "
                             "choose Report spam."));
    // back from the text that had to be accepted first
    signal_map().connect([this] {
      if (const std::string id = std::exchange(asksAgain_, {}); !id.empty())
        Act([id](const Spam& c) { c.choose(id); });
    });
  }

  void Connect() {
    spam_ = &Hold<Spam, SpamSnapshot>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openMailSpamViewController(api);
        },
        [this](const SpamSnapshot* snapshot) { Draw(snapshot); });
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const SpamSnapshot* snapshot) {
    ReadWords words;
    words.empty = words.failed =
        T_("load_failed", "Couldn't load. Check your connection and try again.");
    read_->Show(ViewOf(snapshot ? snapshot->read : std::nullopt, words));
    const std::string error = snapshot ? snapshot->error_id : std::string();
    error_.set_visible(!error.empty());
    if (!error.empty())
      error_.Say(error == urnet::SidecarMailSpamErrorOffline
                     ? T_("burner_spam_offline", "You’re offline. Nothing changed.")
                     : T_("burner_spam_failed", "That didn’t work. Try again."),
                 Action{T_("dismiss", "Dismiss"),
                        [this] { Act([](const Spam& c) { c.clearError(); }); }});
    if (!snapshot) return;
    DrawModels(*snapshot);
    DrawReports(*snapshot);
  }

 private:
  void Act(std::function<void(const Spam&)> act) {
    if (spam_) spam_->Act(std::move(act));
  }

  void DrawModels(const SpamSnapshot& snapshot) {
    std::vector<KeyedRows::Item> rows;
    for (const Choice& choice : ValuesOf(snapshot.choices)) {
      const std::string refused =
          !snapshot.refused_id.empty() && snapshot.refused_model_id == choice.id
              ? snapshot.refused_id
              : std::string();
      rows.push_back({choice.key, std::to_string(choice.version) + refused,
                      [this, choice, refused](Row& row) { DrawModel(row, choice, refused); }});
      if (choice.can_get_model)
        rows.push_back({choice.key + " get", "", [this](Row& row) {
                          row.SetTitle(T_("burner_rule_get_model",
                                          "Download a model for this device"));
                          row.SetGo();
                          row.OnPress([this] {
                            context().follow(Section::Account,
                                             {Route{"settings"}, Route{"models"}});
                          });
                        }});
      if (refused == urnet::SidecarMailSpamDisclosure && !snapshot.disclosure_id.empty())
        rows.push_back({choice.key + " accept", snapshot.disclosure_id,
                        [this, id = choice.id, text = snapshot.disclosure_id](Row& row) {
                          row.SetTitle(T_("disclosures_title", "Disclosures"));
                          row.SetGo();
                          row.OnPress([this, id, text] {
                            asksAgain_ = id;
                            context().open(Route{"disclosures", text});
                          });
                        }});
    }
    models_.Show(rows);
  }

  void DrawModel(Row& row, const Choice& choice, const std::string& refused) {
    row.ShowWhole();
    row.SetTitle(ModelName(choice));
    bot::SetTier(row, choice.tier_id);
    std::string note = choice.kind_id == urnet::SidecarMailSpamKindDevice
                           ? TheirText(choice.model_name)
                           : std::string();
    for (const std::string& line :
         {ReadsWords(choice), WhyWords(choice.not_here_id), WhyWords(refused)}) {
      if (!line.empty()) note += (note.empty() ? "" : "\n") + line;
    }
    row.SetNoteLines(-1);
    row.SetNote(note);
    row.SetChoice(choice.selected);
    if (choice.working) row.SetBusy(true);
    row.set_sensitive(choice.can_choose || choice.selected);
    if (!choice.can_choose) {
      row.OnPress({});
      return;
    }
    row.OnPress([this, choice] {
      const auto choose = [this, id = choice.id] {
        Act([id](const Spam& c) { c.choose(id); });
      };
      if (choice.kind_id == urnet::SidecarMailSpamKindFilter ||
          choice.kind_id == urnet::SidecarMailSpamKindDevice) {
        choose();
        return;
      }
      Confirm(*this,
              {Format(T_("burner_spam_model_ask_title",
                         "Use {} to look for spam?"), InSentence(TheirText(choice.model_name))),
               ReadsWords(choice) + "\n\n" +
                   T_("burner_spam_model_ask_line",
                      "It gets the sender, the subject and the start of each new email, on all "
                      "of your devices. It’s paid from your compute balance or your key, for at "
                      "most 500 emails a day."),
               T_("burner_spam_model_use", "Use it")},
              choose);
    });
  }

  void DrawReports(const SpamSnapshot& snapshot) {
    // none on a device that reads its mail through another one
    reports_->set_visible(snapshot.has_reports);
    tap_->set_visible(snapshot.has_reports);
    const std::string notice = T_("burner_spam_report_notice",
                                  "When you report spam that was sent through URnetwork, this "
                                  "device sends URnetwork the message’s headers, never its text "
                                  "or attachments. Headers name the sender, the subject, your "
                                  "address and the servers the message passed through. URnetwork "
                                  "uses them only to find the network that sent the message, then "
                                  "deletes them, your address included. The report is not linked "
                                  "to your account. Reporting is on at first; you can turn it off "
                                  "here. If you also turn on reporting to the sender’s provider, "
                                  "that provider gets the whole message and your address.");
    report_->SetNote(snapshot.reports_wait
                         ? notice + "\n\n" + T_("burner_spam_report_wait",
                                                "Nothing is sent before you agree.")
                         : notice);
    if (snapshot.reports_wait) {
      report_->SetAction({T_("burner_spam_report_agree", "Agree"),
                          [this] { Act([](const Spam& c) { c.setReports(true); }); }});
    } else {
      report_->SetSwitch(snapshot.reports,
                         [this](bool on) { Act([on](const Spam& c) { c.setReports(on); }); });
    }
    provider_->SetSwitch(snapshot.provider_reports, [this](bool on) {
      Act([on](const Spam& c) { c.setProviderReports(on); });
    });
    report_->set_sensitive(snapshot.can_set_reports);
    provider_->set_sensitive(snapshot.can_set_reports);
  }

  ControllerHolder<Spam, SpamSnapshot>* spam_ = nullptr;
  std::string asksAgain_;  // the model whose disclosure is being read
  MessageCard error_;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  KeyedRows models_;
  Group* reports_ = nullptr;
  Gtk::Label* tap_ = nullptr;
  Row* report_ = nullptr;
  Row* provider_ = nullptr;
};

}  // namespace

std::string SpamChosenWords(const SpamSnapshot& snapshot) {
  return snapshot.chosen_name.empty()
             ? std::string(T_("burner_spam_model_filter", "Your filter alone"))
             : TheirText(snapshot.chosen_name);
}

Screen* MakeSpam(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<SpamScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewSpam(const ScreenContext& context, const std::string& spam) {
  auto* screen = Gtk::make_managed<SpamScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<SpamSnapshot>(spam);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
