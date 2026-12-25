// Who can read your work (T86): each tier of models with its switch, what it means and
// the companies in it, in a sheet. A person sees it once before the first use of anything
// off this computer, over what waits for it, and again from Settings > Models. Its
// paragraphs are signed, and what is accepted is what was shown. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <gtkmm.h>

#include "sidecar/ControllerHolder.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/settings/DisclosureView.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {
class Host;
}

namespace urnw::sidecar::bot {

class TierBlock;

class TiersSheet : public LiveSheet {
 public:
  using Controller = urnet::SidecarModelTiersViewController;
  using Snapshot = urnet::SidecarModelTiersSnapshot;
  using Act = std::function<void(std::function<void(const Controller&)>)>;
  // `overAct`: something waits for it, and Not now gives that up.
  TiersSheet(Gtk::Widget& over, bool overAct, Act act, std::function<void()> left);
  // Null where there is no controller to be had.
  void Show(const Snapshot* snapshot);

 private:
  void ShowTiers(const Snapshot* snapshot);
  void ShowCompany(const urnet::SidecarModelTierCompanyPage& company);

  const bool overAct_;
  const Act act_;
  MessageCard failed_;
  Gtk::Label* changed_ = nullptr;
  bool told_ = false;  // that it changed
  Gtk::Box page_{Gtk::Orientation::VERTICAL, 24};
  std::vector<std::pair<std::string, TierBlock*>> blocks_;
  Gtk::Label* note_ = nullptr;
  ReadBox read_{page_, 6};

  Gtk::Box company_{Gtk::Orientation::VERTICAL, 16};
  Gtk::Box companyPill_;
  std::string companyTier_;
  DisclosureView disclosure_;
  ReadBox companyRead_{disclosure_, 4};

  Gtk::Box foot_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* back_ = nullptr;
  Gtk::Button* later_ = nullptr;
  Gtk::Button* go_ = nullptr;
  int64_t textVersion_ = 0;
  std::string asked_;  // all that Continue agrees to, while it shows
  std::string seen_;   // the last of it whose end was on the screen
};

// The page with its controller, for as long as its owner holds this.
class TiersTask {
 public:
  using Snapshot = TiersSheet::Snapshot;
  // `left`: the person closed it, or said Not now. `accepted`: it was accepted, here or on
  // another device, and shows no more; what waited goes on by itself. Neither may let this
  // go itself.
  TiersTask(Gtk::Widget& over, Host& host, bool overAct, std::function<void()> left,
            std::function<void()> accepted = {});
  ~TiersTask();
  void ShowSample(const Snapshot& sample);

 private:
  using Holder = ControllerHolder<TiersSheet::Controller, Snapshot>;
  void Draw(const Snapshot* snapshot);

  const bool overAct_;
  const std::function<void()> accepted_;
  bool asked_ = false;  // Continue was there
  bool done_ = false;
  std::unique_ptr<TiersSheet> sheet_;
  std::unique_ptr<Holder> holder_;
};

// The page over what a snapshot says waits for it: there while `needs`, and gone after.
void KeepTiers(std::unique_ptr<TiersTask>& task, bool needs, Gtk::Widget& over, Host& host,
               std::function<void()> notNow);

}  // namespace urnw::sidecar::bot
