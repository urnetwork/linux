// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/LeftData.hpp"

#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"

namespace urnw::sidecar::account {
namespace {

using Snapshot = urnet::SidecarLeftDataSnapshot;

// Its name and the start of its id, since two networks may have one name.
std::string NameOf(const urnet::SidecarLeftDataRow& network) {
  const std::string name = SanitizeExternalDisplayText(network.network_name);
  const std::string id = SanitizeExternalDisplayText(network.network_id);
  if (name.empty() && id.empty()) return T_("left_data_unknown", "Data that can’t be read");
  return name.empty() ? id : JoinFacts({name, id.substr(0, 8)});
}

std::string AboutIt(const urnet::SidecarLeftDataRow& left) {
  return JoinFacts({left.last_used_at_millis <= 0
                        ? std::string()
                        : Format(T_("sessions_last_used", "Last used {}"),
                                 InSentence(DayText(left.last_used_at_millis))),
                    left.byte_count <= 0 ? std::string() : StoredSize(left.byte_count)});
}

}  // namespace

bool LeftDataQuestion::Shows(const Snapshot* now) {
  return now && (now->state_id == urnet::SidecarLeftDataAsked ||
                 now->state_id == urnet::SidecarLeftDataFailed ||
                 now->state_id == urnet::SidecarLeftDataErasing ||
                 now->state_id == urnet::SidecarLeftDataErased);
}

void LeftDataQuestion::Show(const Snapshot* now, Presses presses) {
  if (!Shows(now)) {
    sheet_.Show(std::nullopt);
    return;
  }
  const bool done = now->state_id == urnet::SidecarLeftDataErased;
  const bool failed = now->state_id == urnet::SidecarLeftDataFailed;
  const bool erasing = now->state_id == urnet::SidecarLeftDataErasing;
  const std::vector<urnet::SidecarLeftDataRow> rows = ValuesOf(now->rows);
  // a Flatpak is a device of its own (owner decision 1231): the ur in a terminal isn't in its data
  const bool withUr = !g_file_test("/.flatpak-info", G_FILE_TEST_EXISTS);
  bool enrolled = false;
  for (const auto& network : rows)
    enrolled = enrolled || (withUr && network.chosen && network.enrolled);
  choose_ = std::move(presses.choose);
  ActSheet::Face face;
  face.id = 1;
  face.phase = done ? "done" : failed ? "failed" : "question";
  face.title = T_("left_data_title", "Erase this device’s data?");
  if (!done) {
    face.act = Action{T_("deleted_network_erase", "Erase from this device"), std::move(presses.erase),
                      true, now->can_erase};
    face.act->approves = true;
    face.busy = erasing;
  }
  face.left = std::move(presses.cancel);
  const bool made = sheet_.Show(face);
  if (made) {
    networks_ = nullptr;
    urToo_ = nullptr;
    AddWords(done, failed, rows);
  }
  if (networks_) networks_->set_sensitive(!erasing);
  if (urToo_)
    urToo_->Show(enrolled ? Format(T_("left_data_ur_too",
                                      "If you use {} in the terminal, it is signed out of the "
                                      "chosen networks too."),
                                   "ur")
                          : std::string());
}

void LeftDataQuestion::AddWords(bool done, bool failed,
                                const std::vector<urnet::SidecarLeftDataRow>& rows) {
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
  for (const auto& network : rows) {
    auto* row = Gtk::make_managed<Row>();
    row->ShowWhole();
    row->SetTitle(NameOf(network));
    row->SetNoteLines(-1);
    row->SetNote(AboutIt(network));
    if (rows.size() > 1)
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

LeftDataOffer::LeftDataOffer(Host& host)
    : host_(host), holder_(host.loops(), [this](const auto& snapshot) { Draw(snapshot.get()); }) {
  EnsureKitCss();
  button_ = Gtk::make_managed<Gtk::Button>(T_("left_data_erase", "Erase this device’s data"));
  for (const char* part : {"ur-sc-button", "text", "quiet"}) button_->add_css_class(part);
  button_->set_halign(Gtk::Align::START);
  button_->set_visible(false);
  button_->signal_clicked().connect([this] { holder_.Act([](const Controller& c) { c.ask(); }); });
  box_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL);
  box_->append(*button_);
  question_ = std::make_unique<LeftDataQuestion>(*box_);
}

void LeftDataOffer::SetShown(bool shown) {
  if (shown_ == shown) return;
  shown_ = shown;
  if (!opened_ && shown) {
    opened_ = true;
    holder_.Open([host = host_.desktop()] {
      return host ? host->openLeftDataViewController() : Controller();
    });
  }
  holder_.SetShown(shown);
}

void LeftDataOffer::Draw(const Snapshot* now) {
  button_->set_visible(now && (now->state_id == urnet::SidecarLeftDataOffer ||
                               (LeftDataQuestion::Shows(now) &&
                                now->state_id != urnet::SidecarLeftDataErased)));
  question_->Show(now, {[this] { holder_.Act([](const Controller& c) { c.erase(); }); },
                        [this] { holder_.Act([](const Controller& c) { c.dismiss(); }); },
                        [this](const std::string& id, bool chosen) {
                          holder_.Act([id, chosen](const Controller& c) { c.choose(id, chosen); });
                        }});
}

#ifdef UR_DEVELOPER_SHELL
namespace {

class LeftDataSample : public Screen {
 public:
  LeftDataSample(const ScreenContext& context, const Snapshot& now)
      : Screen(context, T_("left_data_erase", "Erase this device’s data")), question_(*this) {
    signal_map().connect([this, now] {
      question_.Show(&now, {[] {}, [] {}, [](const std::string&, bool) {}});
    });
  }

 private:
  LeftDataQuestion question_;
};

Snapshot SampleLeft(const char* state, size_t count) {
  const auto row = [](const char* id, const char* network, const char* name, bool enrolled,
                      int64_t bytes, int64_t used) {
    urnet::SidecarLeftDataRow left;
    left.id = id;
    left.network_id = network;
    left.network_name = name;
    left.enrolled = enrolled;
    left.byte_count = bytes;
    left.last_used_at_millis = used;
    left.chosen = true;
    return left;
  };
  Snapshot now;
  now.state_id = state;
  now.rows = {row("a/1", "0198c0de-1111-7000-8000-000000000001", "acme", true, 1'250'000'000,
                  1'766'000'000'000),
              row("a/2", "0198c0de-2222-7000-8000-000000000002", "", false, 0, 0),
              row("b/", "", "", false, 48'000'000, 0)};
  now.rows->resize(count);
  now.can_choose = now.can_erase = true;
  return now;
}

}  // namespace
#endif

void AddLeftData(Areas& areas) {
#ifdef UR_DEVELOPER_SHELL
  const auto add = [&areas](const char* name, const Snapshot& now) {
    areas.AddPreview(name, {Section::Account, {}, [now](const ScreenContext& context) -> Screen* {
                              return Gtk::make_managed<LeftDataSample>(context, now);
                            }});
  };
  add("left-data", SampleLeft(urnet::SidecarLeftDataAsked, 1));
  add("left-data-networks", SampleLeft(urnet::SidecarLeftDataAsked, 3));
  Snapshot none = SampleLeft(urnet::SidecarLeftDataAsked, 3);
  for (auto& network : *none.rows) network.chosen = false;
  none.can_erase = false;
  add("left-data-none-chosen", none);
  add("left-data-failed", SampleLeft(urnet::SidecarLeftDataFailed, 3));
  add("left-data-done", SampleLeft(urnet::SidecarLeftDataErased, 1));
#else
  (void)areas;
#endif
}

}  // namespace urnw::sidecar::account
