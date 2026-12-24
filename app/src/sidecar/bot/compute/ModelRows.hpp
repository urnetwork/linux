// A model in a list (T4): its name, why it is worth picking, what it costs and who sees
// the work, whole; its tag, which opens what the tag says; and for a model of this
// device its file, with the one thing to do about it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "sidecar/Kit.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// What a person does in a list of models, by the row's key.
struct ModelActs {
  std::function<void(const std::string& key, const std::string& revision)> pick;
  std::function<void(const std::string& key)> toggleDetail;
  std::function<void(const std::string& key)> openCombination;
  std::function<void(const std::string& key)> download;
  // the page that helps where a row can't be picked, by its SidecarModelFix*; a key's by its
  // provider
  std::function<void(const std::string& fix, const std::string& provider)> fix;
  std::function<void(const std::string& offer)> openSession;
};

// The file of a model of this device: what it takes, how far its download is, and the
// one thing to do about it.
void DrawModelFile(Row& row, const urnet::SidecarModelRow& model, const ModelActs& acts);

class ModelCard : public Group {
 public:
  ModelCard();
  // `why`: with the reason it is recommended, which is said once and not again on its
  // row in the list. `open`: what it is stands beside the list.
  void Show(const urnet::SidecarModelRow& model, const ModelActs& acts, bool why, bool open);

 private:
  void ShowSession(const urnet::SidecarModelRow& model, const ModelActs& acts);

  Row row_;
  Row tag_;
  Row file_;
  bool marked_ = false;
};

// The few that are recommended, on one card.
class ModelCards : public Gtk::Box {
 public:
  ModelCards() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) { set_visible(false); }
  void Show(const std::vector<urnet::SidecarModelRow>& models, const ModelActs& acts,
            const std::string& openKey);

 private:
  std::vector<std::pair<std::string, ModelCard*>> cards_;
};

}  // namespace urnw::sidecar::bot
