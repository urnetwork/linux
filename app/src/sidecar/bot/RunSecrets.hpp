// The secrets that were found in the run on T1: the card with a question for each new one
// (T38), and what redacting a selected text would reach, before it is done (T39). Nothing
// waits on it, so it interrupts nothing. No value is ever shown whole or kept here: the
// selected bytes go to the controller and are cleared. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtkmm.h>

#include "sidecar/Area.hpp"
#include "sidecar/InSight.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/settings/PrivacyParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// Adds Redact to the menu of a text that can be selected, while `redact` gives something
// to call and part of the text is selected.
void OfferRedact(Gtk::Label& label,
                 std::function<std::function<void(const Glib::ustring&)>()> redact);

class RunSecrets : public Gtk::Box {
 public:
  RunSecrets(Gtk::Widget& over, const ScreenContext& context);
  ~RunSecrets() override;

  // The run that shows, "" for none, and its session's name.
  void SetRun(const std::string& run, const std::string& name);
  // Whether a text of the run can be redacted now.
  bool canRedact() const { return reading_ && !run_.empty(); }
  void Preview(const Glib::ustring& selected);

  CardStack& questions() { return questions_; }

  void ShowSample(const urnet::SidecarPrivacySnapshot& sample, const std::string& name);

 private:
  class Holder;

  void Follow();
  void Draw();
  void DrawPreview();
  void DrawReach();
  bool DrawFiles();
  void OpenFiles();
  void DrawQuestion(AttentionCard& card, const urnet::SidecarPrivacyRow& row, int64_t index);
  void Decide(int64_t index, bool keep, bool all);
  void Answer(bool confirm);

  Gtk::Widget& over_;
  const ScreenContext context_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::string run_;
  std::string name_;
  std::optional<urnet::SidecarPrivacySnapshot> reading_;
  bool open_ = false;

  Group head_;
  Row* title_ = nullptr;
  CardStack questions_;
  std::vector<std::pair<std::string, AttentionCard*>> cards_;
  Gtk::Label* leaves_ = nullptr;
  Gtk::Label* local_ = nullptr;
  Gtk::Button* page_ = nullptr;

  std::unique_ptr<LiveSheet> preview_;
  std::unique_ptr<LiveSheet> reach_;
  bool reachTold_ = false;
  Gtk::Box* previewWords_ = nullptr;
  std::string previewDigest_;
  KeyedGroup filesRow_;
  std::unique_ptr<LiveSheet> files_;
  settings::PrivacyFiles* filesPart_ = nullptr;
  std::unique_ptr<Holder> holder_;
  std::vector<sigc::connection> connections_;
  std::unique_ptr<InSight> sight_;
};

}  // namespace urnw::sidecar::bot
