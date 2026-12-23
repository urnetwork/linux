// The runs that were sent to sessions open in other harnesses (T19): the list of all,
// and one whole beside it, with what can still be done with it. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <memory>
#include <optional>
#include <string>

#include "sidecar/WindowedList.hpp"
#include "sidecar/bot/AttachedParts.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "sidecar/bot/RunComposer.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

class AttachedScreen final : public BotScreen<urnet::SidecarAttachedRunsViewController,
                                              urnet::SidecarAttachedRunsSnapshot> {
 public:
  // The route names a run, which opens over the list, once.
  AttachedScreen(const ScreenContext& context, BotLinkPtr link);

 protected:
  void Draw(const urnet::SidecarAttachedRunsSnapshot* snapshot) override;
  void OnInner() override { rows_.RedrawRows(); }

 private:
  using RunT = urnet::SidecarAttachedRun;

  void DrawHead(const urnet::SidecarAttachedRunsSnapshot* snapshot);
  void DrawRun();
  void DrawFoot();

  bool opened_ = false;
  std::optional<RunT> run_;
  std::string query_;
  std::string filter_;

  WindowedList<RunT> rows_;
  Column head_;
  Gtk::SearchEntry* search_ = nullptr;
  Filters* filters_ = nullptr;
  MessageCard none_;
  HeadRead read_;

  // a run
  AttachedAsk ask_;
  Gtk::Label* task_ = nullptr;
  FactsCard facts_;
  Gtk::Box notes_{Gtk::Orientation::VERTICAL, 8};
  std::string notesDigest_;
  Gtk::Label* untrusted_ = nullptr;
  Gtk::Label* said_ = nullptr;

  Gtk::Box foot_{Gtk::Orientation::VERTICAL, 8};
  Composer words_;
  std::string wordsFor_;  // the run and the text that came back that the field was set to
  Foot acts_;
  bool footShown_ = false;
};

}  // namespace urnw::sidecar::bot
