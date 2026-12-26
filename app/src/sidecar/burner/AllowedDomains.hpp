// A domain that mail goes to although its mail server can't be authenticated: the person lets
// this device send there for some days, never for good. It is offered under a message that
// didn't go, where the sdk says that it may be, and Burner's settings list what is allowed.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>

#include "sidecar/ControllerHolder.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {

using MailAllowed = urnet::SidecarMailAllowedViewController;
using MailAllowedSnapshot = urnet::SidecarMailAllowedSnapshot;
using MailAllowedDomain = urnet::SidecarMailAllowedDomain;

// "Allowed until Dec 31, 2026, 1:00 AM"
std::string AllowedUntilText(int64_t endMillis);
// What came of the last act on it, "" where there is nothing to say.
std::string AllowedTaskText(const std::optional<urnet::SidecarMailTask>& task);

// For how long, with the end of each choice under them.
class AllowDomainSheet : public Sheet {
 public:
  // The end of so many days, for each that is offered.
  using Ends = std::map<int, int64_t>;

  AllowDomainSheet(Gtk::Widget& over, const std::string& domain, int days,
                   std::function<void(int days)> allow);
  void Show(const MailAllowedDomain& shown);
  void ShowEnds(const Ends& ends);

 private:
  void Draw();

  const std::function<void(int days)> allow_;
  int days_;
  Ends ends_;
  bool can_ = false;
  Gtk::Label* until_ = nullptr;
  Gtk::Label* said_ = nullptr;
};

// Under the line of a domain that a message wasn't sent to: "Allow sending to it", and once
// it is allowed "Write to it again".
class AllowDomain : public Gtk::Box {
 public:
  AllowDomain(const ScreenContext& context, const std::string& domain,
              std::function<void()> writeAgain);
  ~AllowDomain() override;

 private:
  void Attach();
  void Show(const std::shared_ptr<const MailAllowedSnapshot>& snapshot);
  void Press();

  const ScreenContext context_;
  const std::string domain_;
  const std::function<void()> writeAgain_;
  Gtk::Button* button_ = nullptr;
  bool allowed_ = false;
  // Those that were asked for last: the yes to them is for the same days, so a sheet that is
  // opened again after it starts with them.
  int days_ = urnet::SidecarMailAllowWeek;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::unique_ptr<AllowDomainSheet> sheet_;
  std::unique_ptr<ControllerHolder<MailAllowed, MailAllowedSnapshot>> holder_;
  sigc::connection attached_;
};

// The section of Burner's settings: nothing at all while none is allowed, and never as if
// none were where that can't be read.
class AllowedDomains : public Gtk::Box {
 public:
  AllowedDomains(std::function<void()> retry, std::function<void(const std::string&)> end);
  void Show(const MailAllowedSnapshot* snapshot);

 private:
  const std::function<void(const std::string&)> end_;
  Column* rowsColumn_ = nullptr;
  ReadBox* read_ = nullptr;
  KeyedRows* rows_ = nullptr;
};

}  // namespace urnw::sidecar::burner
