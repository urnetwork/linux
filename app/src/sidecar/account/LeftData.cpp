// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/LeftData.hpp"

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

std::string AboutIt(const LeftHere& left) {
  return JoinFacts({left.lastUsedAtMillis <= 0
                        ? std::string()
                        : Format(T_("sessions_last_used", "Last used {}"),
                                 InSentence(DayText(left.lastUsedAtMillis))),
                    left.byteCount <= 0 ? std::string() : StoredSize(left.byteCount)});
}

}  // namespace

void LeftDataQuestion::Show(Phase phase, const LeftHere& left, std::function<void()> erase,
                            std::function<void()> cancel) {
  if (phase == Phase::None || phase == Phase::Offer) {
    sheet_.Show(std::nullopt);
    return;
  }
  const bool done = phase == Phase::Done;
  const bool failed = phase == Phase::Failed;
  ActSheet::Face face;
  face.id = 1;
  face.phase = done ? "done" : failed ? "failed" : "question";
  face.title = T_("left_data_title", "Erase this device’s data?");
  if (!done) {
    face.act = Action{T_("deleted_network_erase", "Erase from this device"), std::move(erase), true};
    face.act->approves = true;
    face.busy = phase == Phase::Erasing;
  }
  face.left = std::move(cancel);
  if (!sheet_.Show(face)) return;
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
  if (const std::string about = AboutIt(left); !about.empty()) {
    auto* line = Gtk::make_managed<Why>();
    line->Show(about);
    words.append(*line);
  }
  if (failed)
    words.append(
        *MakeParagraph(T_("storage_restore_retry", "That didn’t work. Try again.")));
}

LeftDataOffer::LeftDataOffer(Loops loops, std::function<urnet::SidecarDaemon()> daemon)
    : loops_(std::move(loops)),
      daemon_(std::move(daemon)),
      flow_({[this](uint64_t call) { AskLeft(call); }, [this](uint64_t call) { AskErase(call); },
             [this] { Draw(); },
             // the page of a deleted network has nothing left to offer either
             [] { KeepDeletedNetwork({}); }}) {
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
        answer(left && left->some,
               left ? LeftHere{left->byte_count, left->last_used_at_millis} : LeftHere{});
        CloseAfter(loops, one);
      });
    } catch (const std::exception&) {
      answer(false, {});
    }
  });
}

void LeftDataOffer::AskErase(uint64_t call) {
  const auto answer = [this, call, main = loops_.main, alive = std::weak_ptr<bool>(alive_)](
                          bool ok, bool inUse) {
    main([this, call, alive, ok, inUse] {
      if (!alive.expired()) flow_.OnErased(call, ok, inUse);
    });
  };
  loops_.worker([open = daemon_, answer, loops = loops_, one = std::make_shared<OneCall>()] {
    try {
      one->daemon = open();
      if (!one->daemon) {
        // somebody signed in meanwhile
        answer(false, true);
        return;
      }
      one->daemon.eraseLeftData([answer, loops, one](std::optional<urnet::SidecarResult> result,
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
  question_->Show(phase, flow_.left(), [this] { flow_.Erase(); }, [this] { flow_.Cancel(); });
}

#ifdef UR_DEVELOPER_SHELL
namespace {

class LeftDataSample : public Screen {
 public:
  LeftDataSample(const ScreenContext& context, Phase phase)
      : Screen(context, T_("left_data_erase", "Erase this device’s data")), question_(*this) {
    signal_map().connect([this, phase] {
      question_.Show(phase, {1'250'000'000, 1'766'000'000'000}, [] {}, [] {});
    });
  }

 private:
  LeftDataQuestion question_;
};

}  // namespace
#endif

void AddLeftData(Areas& areas) {
#ifdef UR_DEVELOPER_SHELL
  const auto add = [&areas](const char* name, Phase phase) {
    areas.AddPreview(name, {Section::Account, {}, [phase](const ScreenContext& context) -> Screen* {
                              return Gtk::make_managed<LeftDataSample>(context, phase);
                            }});
  };
  add("left-data", Phase::Question);
  add("left-data-failed", Phase::Failed);
  add("left-data-done", Phase::Done);
#else
  (void)areas;
#endif
}

}  // namespace urnw::sidecar::account
