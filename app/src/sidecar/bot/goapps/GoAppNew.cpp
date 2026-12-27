// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/goapps/GoAppNew.hpp"

#include <utility>

#include "I18n.hpp"
#include "sidecar/bot/programs/ProgramWords.hpp"

namespace urnw::sidecar::bot {
namespace {

// Without the space around it, as the sdk names what it makes.
std::string Trimmed(const std::string& text) {
  constexpr const char* kSpace = " \t\r\n";
  const size_t from = text.find_first_not_of(kSpace);
  if (from == std::string::npos) return {};
  return text.substr(from, text.find_last_not_of(kSpace) - from + 1);
}

// Why it was not made, for another reason than its name.
std::string ProblemWords(const urnet::SidecarGoAppMake& make) {
  if (make.error_id == urnet::SidecarGoAppErrorFull)
    return T_("go_app_new_full", "Your network’s storage is full.");
  if (make.error_id == urnet::SidecarGoAppErrorTeamNotReady)
    return T_("go_app_new_team",
              "An Owner or Admin has to make your team’s first private repository.");
  if (make.error_id == urnet::SidecarStaleOffline)
    return T_("go_app_new_offline", "Your network’s storage can’t be reached now.");
  if (make.error_id == urnet::SidecarViewNotBuilt)
    return T_("go_app_not_here",
              "This device can’t build or run Go apps. Use a computer of yours.");
  return JoinFacts({T_("go_app_error_failed", "That didn’t work."), Shown(make.error_text)});
}

}  // namespace

GoAppNewSheet::GoAppNewSheet(Gtk::Widget& over, const std::string& name,
                             std::function<void(const std::string&)> make,
                             std::function<void()> left)
    : LiveSheet(over, T_("go_app_new", "New Go app"), std::move(left)), ask_(std::move(make)) {
  column().append(*MakeParagraph(
      T_("go_app_new_body", "You get a folder with a main.go and a go.mod, ready to build.")));
  name_ = Gtk::make_managed<FormField>(T_("name_label", "Name"),
                                       [this](const std::string&) { Draw(); });
  name_->Set(name);
  column().append(*name_);
  footBox_.append(problem_);
  footBox_.append(foot_);
  SetFoot(footBox_);
  Draw();
}

void GoAppNewSheet::Show(const Make& make) {
  make_ = make;
  Draw();
}

void GoAppNewSheet::Draw() {
  const std::string typed = name_->text();
  const bool making = make_ && make_->making;
  // what went wrong with one name isn't said of the next
  const bool failed =
      make_ && !making && !make_->error_id.empty() && make_->name == Trimmed(typed);
  std::string aboutName;
  if (failed && make_->error_id == urnet::SidecarGoAppErrorName) {
    aboutName = T_("go_app_new_name",
                   "Use a shorter name, without / \\ : @ and without a dot at the start.");
  } else if (failed && make_->error_id == urnet::SidecarGoAppErrorExists) {
    aboutName = T_("go_app_new_exists", "There is already a folder with this name.");
  }
  name_->SetWhy(aboutName);
  name_->set_sensitive(!making);
  problem_.Show(failed && aboutName.empty() ? ProblemWords(*make_) : std::string());
  foot_.Show({{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }}},
              {ButtonKind::Primary,
               {T_("create", "Create"),
                [this] {
                  if (!Trimmed(name_->text()).empty()) ask_(name_->text());
                },
                false, !making && !Trimmed(typed).empty()},
               making}});
}

void GoAppNew::Open() {
  if (isOpen_) {
    sheet_->present();
    return;
  }
  sheet_ = std::make_unique<GoAppNewSheet>(over_, make_ ? make_->name : std::string(), acts_.make,
                                           [this] {
                                             isOpen_ = false;
                                             // its refusal was seen
                                             if (make_ && !make_->making) acts_.dismiss();
                                           });
  isOpen_ = true;
  sheet_->Show(make_);
  sheet_->present();
}

void GoAppNew::Show(const std::optional<urnet::SidecarGoAppMake>& make) {
  make_ = make;
  if (isOpen_) sheet_->Show(make);
  if (!make || make->making) return;
  // an answer that nobody waits for is not kept for the next time
  if (!isOpen_ || !make->key.empty()) acts_.dismiss();
  if (!isOpen_ || make->key.empty()) return;
  isOpen_ = false;
  sheet_->Finish();
  // its own copy: opening the page draws the list again
  const std::string key = make->key;
  acts_.open(key);
}

}  // namespace urnw::sidecar::bot
