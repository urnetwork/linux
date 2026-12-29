// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/RunOpener.hpp"

#include <utility>

#include "sidecar/Host.hpp"
#include "sidecar/bot/BotScreen.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

using Controller = urnet::SidecarSessionsViewController;

RunOpener::RunOpener(Gtk::Widget& over, const ScreenContext& context, BotLinkPtr link)
    : over_(over), context_(context), link_(std::move(link)) {
  // back from the picker, where the switch still waits for its model
  shown_ = over_.signal_map().connect([this] {
    if (sheet_) sheet_->present();
  });
  // the sessions are of the sidecar they were opened on
  left_ = context_.host.signal_sidecar().connect([this] {
    sheet_.reset();
    sessions_.reset();
  });
}

RunOpener::~RunOpener() {
  shown_.disconnect();
  left_.disconnect();
}

void RunOpener::Open(const std::string& run, const std::string& label) {
  if (!sessions_) {
    const Attached& attached = context_.host.attached();
    if (!attached.sidecar) return;
    sessions_ = std::make_unique<Holder>(context_.host.loops(),
                                         [this](const auto& snapshot) { Draw(snapshot.get()); });
    sessions_->Open(
        [attached] { return attached.sidecar->openSessionsViewController(*attached.api); });
  }
  sessions_->Act([run, label](const Controller& c) { c.openRun(run, label); });
}

void RunOpener::Draw(const urnet::SidecarSessionsSnapshot* snapshot) {
  Keep(
      sheet_, snapshot && snapshot->switching,
      [&] {
        SwitchSheet::Actions actions;
        actions.chooseModel = [this] {
          // the picker shows in the page's place, and the switch waits for it
          link_->takesModel = [this,
                               alive = std::weak_ptr<bool>(alive_)](const std::string& model) {
            if (alive.expired() || !sessions_) return;
            sessions_->Act([model](const Controller& c) { c.chooseModel(model); });
          };
          sheet_->Finish();
          context_.open(ModelChoiceRoute());
        };
        actions.confirm = [this](int64_t plan) {
          sessions_->Act([plan](const Controller& c) { c.confirmSwitch(plan); });
        };
        actions.fromLastChecked = [this] {
          sessions_->Act([](const Controller& c) { c.planFromLastChecked(); });
        };
        return std::make_unique<SwitchSheet>(
            over_, *snapshot->switching, std::move(actions),
            [this] { sessions_->Act([](const Controller& c) { c.dismissSwitch(); }); });
      },
      [&](SwitchSheet& sheet) { sheet.Show(*snapshot->switching); });
  if (!snapshot || snapshot->open_agent_id.empty()) return;
  sessions_->Act([](const Controller& c) { c.openTaken(); });
  link_->Ask([agent = snapshot->open_agent_id](BotLink::Run& run) { run.ShowAgent(agent); });
  // the last thing done: it may take this page away
  context_.follow(Section::Bot, {});
}

}  // namespace urnw::sidecar::bot
