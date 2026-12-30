// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/TiersPage.hpp"

#include <algorithm>
#include <utility>

#include "ClientEvents.hpp"
#include "DisplayText.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/compute/ModelWords.hpp"
#include "sidecar/bot/compute/TierParts.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = TiersSheet::Controller;

constexpr int kTiersWidth = 560;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

Gtk::Label* MakeSmall() {
  auto* label = MakeWords({}, "ur-sc-detail");
  label->set_visible(false);
  return label;
}

}  // namespace

// ---- a tier ----------------------------------------------------------------------------------

// Its pill and its switch, what it means, and who is in it. One that is off keeps its words.
class TierBlock : public Gtk::Box {
 public:
  TierBlock(const urnet::SidecarModelTierRow& tier, TiersSheet::Act act)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 8), act_(std::move(act)), tierId_(tier.tier_id) {
    const auto pill = TierPill(tierId_);
    line_.SetStart(*MakePill(pill ? *pill : Pill{}));
    switch_.set_valign(Gtk::Align::CENTER);
    kit::SetAccessibleLabel(switch_, Format(T_("model_tiers_switch", "Allow {}"),
                                            InSentence(pill ? pill->text.raw() : std::string())));
    switch_.property_active().signal_changed().connect([this] {
      if (setting_) return;
      act_([id = tierId_, on = switch_.get_active()](const Controller& c) { c.setTier(id, on); });
    });
    line_.SetEnd(&switch_);
    append(line_);
    text_ = MakeWords({}, "ur-sc-body", true);
    append(*text_);
    append(names_);
    regions_ = MakeSmall();
    append(*regions_);
    lock_ = MakeSmall();
    append(*lock_);
  }

  void Show(const urnet::SidecarModelTierRow& tier) {
    setting_ = true;
    // on its way it stands where it was put
    if (!tier.changing) switch_.set_active(tier.on);
    setting_ = false;
    switch_.set_sensitive(tier.can_change || tier.changing);
    urnw::kit::SetSwitchWaiting(switch_, tier.changing);
    SetWords(*text_, Shown(tier.text));
    ShowCompanies(ValuesOf(tier.companies));
    std::vector<std::string> regions;
    for (const auto& company : ValuesOf(tier.companies)) {
      if (company.off_id != urnet::SidecarModelTierCompanyOffRegion) continue;
      regions.push_back(Format(
          T_("model_tiers_company_region",
             "{} isn’t available for your network yet, because we don’t know who owns its "
             "machines. Your network’s owner can allow it."),
          InSentence(company.name)));
    }
    Say(*regions_, LinesOf(regions));
    Say(*lock_, TierLockWords(tier));
  }

 private:
  static void Say(Gtk::Label& label, const std::string& words) {
    SetWords(label, words);
    label.set_visible(!words.empty());
  }

  // Each opens what it says of itself, whole.
  void ShowCompanies(const std::vector<urnet::SidecarModelTierCompanyRow>& companies) {
    std::string digest;
    for (const auto& company : companies) {
      digest += company.key + "\n" + company.name + "\n" + company.kind_id +
                (company.is_new ? "\nnew" : "\n") + (company.can_open ? "\nopens\n" : "\n");
    }
    // the same names stay the same widgets, and the focus with them
    if (digest == digest_) return;
    digest_ = digest;
    names_.Clear();
    names_.set_visible(!companies.empty());
    for (size_t i = 0; i < companies.size(); ++i) {
      const auto& company = companies[i];
      const std::string words = TierCompanyWords(company.name, company.kind_id);
      const std::string mark =
          company.is_new ? std::string(T_("model_tiers_new", "New")) : std::string();
      auto* name = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 4);
      name->append(*MakeWords(words, "ur-sc-detail"));
      if (!mark.empty()) name->append(*MakePill({mark, PillTone::Quiet}));
      auto* item = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 0);
      if (company.can_open) {
        auto* button = Gtk::make_managed<Gtk::Button>();
        button->add_css_class("ur-bot-name-button");
        button->set_child(*name);
        kit::SetAccessibleLabel(*button, JoinFacts({words, mark}));
        button->signal_clicked().connect([this, key = company.key] {
          act_([key](const Controller& c) { c.openCompany(key); });
        });
        item->append(*button);
      } else {
        item->append(*name);
      }
      if (i + 1 < companies.size()) {
        auto* dot = MakeWords("·", "ur-sc-detail");
        dot->set_margin_start(8);
        kit::MarkDecorative(*dot);
        item->append(*dot);
      }
      names_.Append(*item);
    }
  }

  const TiersSheet::Act act_;
  const std::string tierId_;
  SplitBox line_;
  Gtk::Switch switch_;
  bool setting_ = false;
  Gtk::Label* text_ = nullptr;
  WrapBox names_;
  std::string digest_ = "none yet";
  Gtk::Label* regions_ = nullptr;
  Gtk::Label* lock_ = nullptr;
};

// ---- the page --------------------------------------------------------------------------------

TiersSheet::TiersSheet(Gtk::Widget& over, bool overAct, Act act, std::function<void()> left)
    : LiveSheet(over, T_("model_tiers_title", "Who can read your work"), std::move(left)),
      overAct_(overAct),
      act_(std::move(act)) {
  EnsureBotCss();
  set_default_size(kTiersWidth, -1);
  column().append(failed_);
  changed_ = MakeWords(T_("model_tiers_changed", "This page changed. Read it again."),
                       "ur-sc-detail");
  changed_->set_visible(false);
  column().append(*changed_);
  note_ = MakeWords({}, "ur-sc-body", true);
  page_.append(*note_);
  column().append(read_);
  company_.append(companyPill_);
  company_.append(companyRead_);
  company_.set_visible(false);
  column().append(company_);
  for (ReadBox* read : {&read_, &companyRead_}) {
    read->OnRetry([this] { act_([](const Controller& c) { c.refresh(); }); });
  }

  back_ = FootButtonOf(foot_, ButtonKind::Secondary, T_("back", "Back"),
                       [this] { act_([](const Controller& c) { c.closeCompany(); }); });
  later_ = FootButtonOf(foot_, ButtonKind::Text, T_("not_now", "Not now"), [this] { close(); });
  go_ = FootButtonOf(foot_, ButtonKind::Primary, T_("continue_txt", "Continue"), [this] {
    // the press asks again: words that have just changed weren't laid out yet
    if (!isRead()) return;
    act_([version = textVersion_](const Controller& c) { c.accept(version); });
  });
  SetFoot(foot_);
  onRead = [this] {
    if (!asked_.empty()) seen_ = asked_;
  };
}

void TiersSheet::Show(const Snapshot* snapshot) {
  const bool company = snapshot && snapshot->company;
  read_.set_visible(!company);
  company_.set_visible(company);
  const std::string title = snapshot ? Shown(snapshot->title) : std::string();
  SetHeading(company ? TierCompanyWords(snapshot->company->name, snapshot->company->kind_id)
             : title.empty() ? std::string(T_("model_tiers_title", "Who can read your work"))
                             : title);
  failed_.Show(snapshot && !company ? ModelErrorWords(snapshot->error_act, snapshot->error_id) : "",
               Action{T_("got_it", "Got it"),
                      [this] { act_([](const Controller& c) { c.clearError(); }); }});
  const bool changed = snapshot && snapshot->changed && !company;
  changed_->set_visible(changed);
  if (changed && !told_) Announce(*this, changed_->get_text());
  told_ = snapshot && snapshot->changed;

  ShowTiers(snapshot);
  if (company) ShowCompany(*snapshot->company);

  const bool asks = snapshot && (snapshot->can_accept || snapshot->accepting);
  back_->set_visible(company);
  later_->set_visible(!company && overAct_);
  later_->set_sensitive(!snapshot || !snapshot->accepting);
  go_->set_visible(!company && asks);
  foot_.set_visible(company || overAct_ || asks);
  SetButtonBusy(*go_, snapshot && snapshot->accepting);
  textVersion_ = snapshot ? snapshot->text_version : 0;
  asked_.clear();
  if (!company && asks) {
    asked_ = std::to_string(textVersion_);
    for (const auto& tier : ValuesOf(snapshot->tiers)) asked_ += "\n" + tier.text;
    asked_ += "\n" + snapshot->note;
  }
  // back from a company, what was read to its end is read
  SetAccept(*go_, asked_ == seen_ ? std::string() : asked_,
            !company && snapshot && snapshot->can_accept && !snapshot->accepting);
}

void TiersSheet::ShowTiers(const Snapshot* snapshot) {
  const std::string failed = T_("disclosures_failed", "Couldn’t load disclosures.");
  read_.Show(ReadViewFor(snapshot, ReadWords{failed, failed}));
  if (!snapshot) return;
  const auto& tiers = ValuesOf(snapshot->tiers);
  // always the three, in their order
  const bool same = std::equal(tiers.begin(), tiers.end(), blocks_.begin(), blocks_.end(),
                               [](const auto& tier, const auto& block) {
                                 return tier.tier_id == block.first;
                               });
  if (!same) {
    while (Gtk::Widget* child = page_.get_first_child()) page_.remove(*child);
    blocks_.clear();
    for (const auto& tier : tiers) {
      if (!blocks_.empty()) {
        auto* line = Gtk::make_managed<Gtk::Box>();
        line->add_css_class("ur-sc-edge");
        page_.append(*line);
      }
      auto* block = Gtk::make_managed<TierBlock>(tier, act_);
      page_.append(*block);
      blocks_.emplace_back(tier.tier_id, block);
    }
    note_ = MakeWords({}, "ur-sc-body", true);
    page_.append(*note_);
  }
  for (size_t i = 0; i < tiers.size(); ++i) blocks_[i].second->Show(tiers[i]);
  SetWords(*note_, Shown(snapshot->note));
  note_->set_visible(!snapshot->note.empty());
}

// A company's whole disclosure, in the page's place.
void TiersSheet::ShowCompany(const urnet::SidecarModelTierCompanyPage& company) {
  if (companyTier_ != company.tier_id) {
    companyTier_ = company.tier_id;
    while (Gtk::Widget* child = companyPill_.get_first_child()) companyPill_.remove(*child);
    const auto pill = TierPill(company.tier_id);
    companyPill_.set_visible(pill.has_value());
    if (pill) companyPill_.append(*MakePill(*pill));
  }
  const std::string failed = T_("disclosures_failed", "Couldn’t load disclosures.");
  if (company.text) disclosure_.Show(*company.text);
  companyRead_.Show(ReadViewFor(&company, ReadWords{failed, failed}));
}

// ---- with its controller ---------------------------------------------------------------------

TiersTask::TiersTask(Gtk::Widget& over, Host& host, bool overAct, std::function<void()> left,
                     std::function<void()> accepted)
    : overAct_(overAct), accepted_(std::move(accepted)) {
  sheet_ = std::make_unique<TiersSheet>(
      over, overAct,
      [this](std::function<void(const Controller&)> act) {
        if (holder_) holder_->Act(std::move(act));
      },
      std::move(left));
  const Attached attached = host.attached();
  if (attached.sidecar) {
    holder_ = std::make_unique<Holder>(
        host.loops(), [this](const Holder::SnapshotPtr& snapshot) { Draw(snapshot.get()); });
    holder_->Open([attached, locale = ClientEventLocale()] {
      return attached.sidecar->openModelTiersViewController(*attached.api, locale);
    });
    holder_->SetShown(true);
    // what it says while it is read
    Snapshot reading;
    reading.read = urnet::SidecarReadState{};
    reading.read->state = urnet::SidecarReadLoading;
    sheet_->Show(&reading);
  } else {
    sheet_->Show(nullptr);
  }
  sheet_->present();
}

TiersTask::~TiersTask() = default;

void TiersTask::Draw(const Snapshot* snapshot) {
  if (done_) return;
  sheet_->Show(snapshot);
  asked_ = asked_ || (snapshot && snapshot->can_accept);
  // from Settings it was accepted long ago, and stays
  if (!snapshot || !snapshot->accepted || !(overAct_ || asked_)) return;
  done_ = true;
  sheet_->Finish();
  if (accepted_) accepted_();
}

void TiersTask::ShowSample(const Snapshot& sample) { sheet_->Show(&sample); }

void KeepTiers(std::unique_ptr<TiersTask>& task, bool needs, Gtk::Widget& over, Host& host,
               std::function<void()> notNow) {
  if (!needs) {
    task.reset();
  } else if (!task) {
    task = std::make_unique<TiersTask>(over, host, true, std::move(notNow));
  }
}

}  // namespace urnw::sidecar::bot
