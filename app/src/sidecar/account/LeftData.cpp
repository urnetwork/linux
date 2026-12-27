// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/LeftData.hpp"

#include <algorithm>
#include <exception>
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/DeletedNetwork.hpp"

namespace urnw::sidecar::account {
namespace {

using Phase = LeftDataFlow::Phase;

// The daemon of one call, which is closed on the worker once that has answered.
struct OneCall {
  urnet::SidecarDaemon daemon;
};
void CloseAfter(const Loops& loops, std::shared_ptr<OneCall> one) {
  loops.worker([one = std::move(one)] { one->daemon.close(); });
}

// Its name and the start of its id, since two networks may have one name.
std::string NameOf(const LeftNetwork& network) {
  const std::string name = SanitizeExternalDisplayText(network.name);
  const std::string id = SanitizeExternalDisplayText(network.networkId);
  if (name.empty() && id.empty()) return T_("left_data_unknown", "Data that can’t be read");
  return name.empty() ? id : JoinFacts({name, id.substr(0, 8)});
}

std::string AboutIt(const LeftNetwork& left) {
  return JoinFacts({left.lastUsedAtMillis <= 0
                        ? std::string()
                        : Format(T_("sessions_last_used", "Last used {}"),
                                 InSentence(DayText(left.lastUsedAtMillis))),
                    left.byteCount <= 0 ? std::string() : StoredSize(left.byteCount)});
}

}  // namespace

void LeftDataQuestion::Show(Phase phase, const LeftHere& left, Presses presses) {
  if (phase == Phase::None || phase == Phase::Offer) {
    sheet_.Show(std::nullopt);
    return;
  }
  const bool done = phase == Phase::Done;
  const bool failed = phase == Phase::Failed;
  const bool erasing = phase == Phase::Erasing;
  bool chosen = false;
  bool enrolled = false;
  for (const LeftNetwork& network : left.networks) {
    chosen = chosen || network.chosen;
    enrolled = enrolled || (network.chosen && network.enrolled);
  }
  choose_ = std::move(presses.choose);
  ActSheet::Face face;
  face.id = 1;
  face.phase = done ? "done" : failed ? "failed" : "question";
  face.title = T_("left_data_title", "Erase this device’s data?");
  if (!done) {
    face.act = Action{T_("deleted_network_erase", "Erase from this device"), std::move(presses.erase),
                      true, chosen};
    face.act->approves = true;
    face.busy = erasing;
  }
  face.left = std::move(presses.cancel);
  const bool made = sheet_.Show(face);
  if (made) {
    networks_ = nullptr;
    urToo_ = nullptr;
    AddWords(done, failed, left);
  }
  if (networks_) networks_->set_sensitive(!erasing);
  if (urToo_)
    urToo_->Show(enrolled ? Format(T_("left_data_ur_too",
                                      "If you use {} in the terminal, it is signed out of the "
                                      "chosen networks too."),
                                   "ur")
                          : std::string());
}

void LeftDataQuestion::AddWords(bool done, bool failed, const LeftHere& left) {
  Gtk::Box& words = sheet_.column();
  if (done) {
    words.append(*MakeParagraph(T_("deleted_network_erased", "Erased from this device")));
    return;
  }
  words.append(*MakeParagraph(
      T_("left_data_body",
         "This erases the mail, saved logins, sessions and files that earlier sign-ins left here, "
         "and their keys. What is only on this device is lost for good, also for other devices "
         "that use it. The account still lists this device until you remove it on another one.")));
  // each network that goes is named, and with more than one each can stay
  networks_ = Gtk::make_managed<Group>();
  for (const LeftNetwork& network : left.networks) {
    auto* row = Gtk::make_managed<Row>();
    row->ShowWhole();
    row->SetTitle(NameOf(network));
    row->SetNoteLines(-1);
    row->SetNote(AboutIt(network));
    if (left.networks.size() > 1)
      row->SetSwitch(network.chosen, [this, id = network.id](bool on) {
        if (choose_) choose_(id, on);
      });
    networks_->Add(*row);
  }
  words.append(*networks_);
  urToo_ = Gtk::make_managed<Why>();
  words.append(*urToo_);
  if (failed)
    words.append(
        *MakeParagraph(T_("storage_restore_retry", "That didn’t work. Try again.")));
}

LeftDataOffer::LeftDataOffer(Loops loops, std::function<urnet::SidecarDaemon()> daemon)
    : loops_(std::move(loops)),
      daemon_(std::move(daemon)),
      flow_({[this](uint64_t call) { AskLeft(call); },
             [this](uint64_t call, const std::vector<std::string>& ids) { AskErase(call, ids); },
             [this] { Draw(); },
             // the page of a deleted network has nothing left to offer either, once that one went
             [](const std::vector<std::string>& stayed) {
               if (std::find(stayed.begin(), stayed.end(), KeptDeletedNetwork().id) == stayed.end())
                 KeepDeletedNetwork({});
             }}) {
  EnsureKitCss();
  button_ = Gtk::make_managed<Gtk::Button>(T_("left_data_erase", "Erase this device’s data"));
  button_->add_css_class("ur-quiet-link");
  button_->set_halign(Gtk::Align::START);
  button_->set_visible(false);
  button_->signal_clicked().connect([this] { flow_.Ask(); });
  box_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL);
  box_->append(*button_);
  question_ = std::make_unique<LeftDataQuestion>(*box_);
}

void LeftDataOffer::AskLeft(uint64_t call) {
  const auto answer = [this, call, main = loops_.main, alive = std::weak_ptr<bool>(alive_)](
                          bool some, LeftHere left) {
    main([this, call, alive, some, left] {
      if (!alive.expired()) flow_.OnLeft(call, some, left);
    });
  };
  loops_.worker([open = daemon_, answer, loops = loops_, one = std::make_shared<OneCall>()] {
    try {
      one->daemon = open();
      if (!one->daemon) {
        answer(false, {});
        return;
      }
      one->daemon.leftData([answer, loops, one](std::optional<urnet::SidecarLeftData> left,
                                         std::optional<std::string>) {
        // what can't be read is nothing to offer
        LeftHere here;
        if (left)
          for (const auto& network : ValuesOf(left->networks))
            here.networks.push_back({network.id, network.network_id, network.network_name,
                                     network.enrolled, network.byte_count,
                                     network.last_used_at_millis});
        answer(left && left->some, std::move(here));
        CloseAfter(loops, one);
      });
    } catch (const std::exception&) {
      answer(false, {});
    }
  });
}

void LeftDataOffer::AskErase(uint64_t call, const std::vector<std::string>& ids) {
  const auto answer = [this, call, main = loops_.main, alive = std::weak_ptr<bool>(alive_)](
                          bool ok, bool inUse) {
    main([this, call, alive, ok, inUse] {
      if (!alive.expired()) flow_.OnErased(call, ok, inUse);
    });
  };
  loops_.worker([open = daemon_, answer, ids, loops = loops_, one = std::make_shared<OneCall>()] {
    try {
      one->daemon = open();
      if (!one->daemon) {
        // somebody signed in meanwhile
        answer(false, true);
        return;
      }
      one->daemon.eraseLeftData(ids, [answer, loops, one](
                                         std::optional<urnet::SidecarResult> result,
                                         std::optional<std::string>) {
        answer(result && result->ok,
               result && result->code.value_or("") == urnet::SidecarLeftDataInUse);
        CloseAfter(loops, one);
      });
    } catch (const std::exception&) {
      answer(false, false);
    }
  });
}

void LeftDataOffer::Draw() {
  const Phase phase = flow_.phase();
  button_->set_visible(phase != Phase::None && phase != Phase::Done);
  question_->Show(phase, flow_.left(),
                  {[this] { flow_.Erase(); }, [this] { flow_.Cancel(); },
                   [this](const std::string& id, bool chosen) { flow_.Choose(id, chosen); }});
}

#ifdef UR_DEVELOPER_SHELL
namespace {

class LeftDataSample : public Screen {
 public:
  LeftDataSample(const ScreenContext& context, Phase phase, const LeftHere& left)
      : Screen(context, T_("left_data_erase", "Erase this device’s data")), question_(*this) {
    signal_map().connect([this, phase, left] {
      question_.Show(phase, left, {[] {}, [] {}, [](const std::string&, bool) {}});
    });
  }

 private:
  LeftDataQuestion question_;
};

LeftHere SampleLeft(size_t count) {
  LeftHere left;
  left.networks = {{"a/1", "0198c0de-1111-7000-8000-000000000001", "acme", true, 1'250'000'000,
                    1'766'000'000'000},
                   {"a/2", "0198c0de-2222-7000-8000-000000000002", "", false, 0, 0},
                   {"b/", "", "", false, 48'000'000, 0}};
  left.networks.resize(count);
  return left;
}

}  // namespace
#endif

void AddLeftData(Areas& areas) {
#ifdef UR_DEVELOPER_SHELL
  const auto add = [&areas](const char* name, Phase phase, const LeftHere& left) {
    areas.AddPreview(name,
                     {Section::Account, {}, [phase, left](const ScreenContext& context) -> Screen* {
                        return Gtk::make_managed<LeftDataSample>(context, phase, left);
                      }});
  };
  add("left-data", Phase::Question, SampleLeft(1));
  add("left-data-networks", Phase::Question, SampleLeft(3));
  LeftHere none = SampleLeft(3);
  for (LeftNetwork& network : none.networks) network.chosen = false;
  add("left-data-none-chosen", Phase::Question, none);
  add("left-data-failed", Phase::Failed, SampleLeft(3));
  add("left-data-done", Phase::Done, SampleLeft(1));
#else
  (void)areas;
#endif
}

}  // namespace urnw::sidecar::account
