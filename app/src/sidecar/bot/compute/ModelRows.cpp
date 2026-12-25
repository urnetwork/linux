// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/compute/ModelRows.hpp"

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/compute/ModelWords.hpp"
#include "sidecar/bot/compute/TierParts.hpp"

namespace urnw::sidecar::bot {
namespace {

constexpr const char* kPicked = "object-select-symbolic";

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

// Which button helps where a row can't be picked; "" for none.
std::string FixWords(const std::string& fix) {
  if (fix == urnet::SidecarModelFixProviders) return T_("overrun_title", "Model providers");
  if (fix == urnet::SidecarModelFixPlans || fix == urnet::SidecarModelFixGoogle) {
    return T_("plans_connect", "Connect");
  }
  if (fix == urnet::SidecarModelFixKey) return T_("migration_bar_open", "Open");
  return {};
}

// All of what a person chooses by stands there, however long.
void ShowAll(Row& row) {
  row.ShowWhole();
  row.SetNoteLines(-1);
}

}  // namespace

void DrawModelFile(Row& row, const urnet::SidecarModelRow& model, const ModelActs& acts) {
  const urnet::SidecarModelLocal& file = *model.on_device;
  const std::string facts = ModelFileWords(file);
  const std::string title = facts.empty() ? Shown(model.name) : facts;
  ShowAll(row);
  const bool works = file.state == urnet::SidecarModelFileDownloading ||
                     file.state == urnet::SidecarModelFileRemoving;
  if (file.state == urnet::SidecarModelFileDownloading) {
    row.SetTitle(file.percent < 0 ? std::string(T_("models_downloading", "Downloading…"))
                                  : Format(T_("models_downloading_percent", "Downloading… {}%"),
                                           CountText(file.percent)));
    row.SetNote(facts);
    row.SetValue("");
  } else if (file.state == urnet::SidecarModelFileRemoving) {
    row.SetTitle(title);
    row.SetNote("");
    row.SetValue("");
  } else {
    const bool part = file.state == urnet::SidecarModelFilePart;
    row.SetTitle(title);
    row.SetNote(file.state == urnet::SidecarModelFileFailed ? ModelFileErrorWords(file.error_id)
                : part                                      ? T_("models_part", "Partly downloaded")
                                                            : "");
    row.SetAction(
        {part ? T_("models_pull_resume", "Resume download") : T_("models_pull", "Download"),
         [download = acts.download, key = model.key] { download(key); }});
  }
  row.SetBusy(works);
}

ModelCard::ModelCard() {
  Add(row_);
  Add(tag_);
  Add(file_);
  tag_.SetGo();
  ShowAll(row_);
  ShowAll(tag_);
}

void ModelCard::Show(const urnet::SidecarModelRow& model, const ModelActs& acts, bool why,
                     bool open) {
  // the mark of the one that runs now, which a reader hears too
  if (model.picked != marked_) {
    marked_ = model.picked;
    if (marked_) {
      row_.SetIcon(kPicked);
    } else {
      row_.ClearIcon();
    }
  }
  row_.SetTitle(Shown(model.name));
  SetTier(row_, model.tier_id);
  row_.SetSelected(model.picked || open);
  if (model.session) {
    ShowSession(model, acts);
    return;
  }
  row_.SetNote(ModelLines(
      model.full_names,
      {why ? ModelWhyWords(model.why_id) : std::string(),
       JoinFacts(
           {ModelPriceWords(model),
            model.local ? std::string() : WithoutTier(model.tier_id, Shown(model.privacy)),
            Shown(model.holder),
            model.any_seller ? T_("models_any_seller", "Any verified seller") : "",
            model.label_signed ? "" : T_("models_unsigned", "Not vouched for by a signed source")}),
       Shown(model.reason)}));
  const std::string fix = model.can_pick ? std::string() : FixWords(model.fix);
  if (!fix.empty()) {
    row_.SetAction({fix, [open = acts.fix, id = model.fix, provider = model.provider] {
                      open(id, provider);
                    }});
  } else if (model.can_pick) {
    const bool tells = model.tag && !model.tag->detail.empty();
    row_.SetAction(
        {ModelTagWords(model.tag),
         [act = tells ? acts.toggleDetail : acts.openCombination, key = model.key] { act(key); }});
  } else {
    row_.SetValue("");
  }
  row_.OnPress(model.can_pick
                   ? std::function<void()>([pick = acts.pick, key = model.key,
                                            revision = model.revision] { pick(key, revision); })
                   : std::function<void()>());
  row_.set_sensitive(model.can_pick || !fix.empty());

  const bool told = model.tag_open && model.tag && !model.tag->detail.empty();
  tag_.set_visible(told);
  if (told) {
    tag_.SetTitle(Shown(model.tag->detail));
    tag_.OnPress(
        [openCombination = acts.openCombination, key = model.key] { openCombination(key); });
  }
  const bool file = model.on_device && model.on_device->state != urnet::SidecarModelFileWhole;
  file_.set_visible(file);
  if (file) DrawModelFile(file_, model, acts);
}

// A harness left open, whose task has a review of its own; one that can't take a task
// says why.
void ModelCard::ShowSession(const urnet::SidecarModelRow& model, const ModelActs& acts) {
  const urnet::SidecarModelSession& session = *model.session;
  const bool takes = !session.offer_id.empty();
  row_.SetNote(JoinFacts({ModelSessionWords(session), Shown(session.harness), Shown(session.device),
                          Shown(session.effort), Shown(session.permission), Shown(session.path),
                          T_("models_unsigned", "Not vouched for by a signed source")}));
  if (takes) {
    row_.SetGo();
  } else {
    row_.SetValue("");
  }
  row_.OnPress(takes ? std::function<void()>(
                           [open = acts.openSession, offer = session.offer_id] { open(offer); })
                     : std::function<void()>());
  row_.set_sensitive(takes);
  tag_.set_visible(false);
  file_.set_visible(false);
}

void ModelCards::Show(const std::vector<urnet::SidecarModelRow>& models, const ModelActs& acts,
                      const std::string& openKey) {
  std::vector<std::pair<std::string, ModelCard*>> cards;
  Gtk::Widget* before = nullptr;
  for (const auto& model : models) {
    ModelCard* card = nullptr;
    for (auto& [key, held] : cards_) {
      if (held && key == model.key) std::swap(card, held);
    }
    if (!card) {
      card = Gtk::make_managed<ModelCard>();
      card->add_css_class("segment");
    }
    if (!card->get_parent()) append(*card);
    if (before) {
      reorder_child_after(*card, *before);
    } else {
      reorder_child_at_start(*card);
    }
    before = card;
    card->Show(model, acts, true, !openKey.empty() && openKey == model.key);
    cards.emplace_back(model.key, card);
  }
  for (const auto& [key, card] : cards_) {
    if (card) remove(*card);
  }
  cards_ = std::move(cards);
  for (size_t i = 0; i < cards_.size(); ++i) {
    for (const auto& [on, name] :
         {std::pair{i == 0, "first"}, std::pair{i + 1 == cards_.size(), "last"}}) {
      if (on) {
        cards_[i].second->add_css_class(name);
      } else {
        cards_[i].second->remove_css_class(name);
      }
    }
  }
  set_visible(!cards_.empty());
}

}  // namespace urnw::sidecar::bot
