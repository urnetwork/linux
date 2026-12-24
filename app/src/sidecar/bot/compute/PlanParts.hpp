// What another page has of the plans: what a member asked an admin for (T66, on what waits
// for the person), and the first use of each of the app's parts (T68). GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "sidecar/Area.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/compute/Plans.hpp"

namespace urnw::sidecar::bot {

// Each request leads to the sheet that it asks for, which approves nothing. Hidden without
// any. They are read again whenever `over`, the page they stand on, comes into sight.
class PlanRequests : public Gtk::Box {
 public:
  PlanRequests(Gtk::Widget& over, const ScreenContext& context, const BotLinkPtr& link);
  ~PlanRequests() override;

#ifdef UR_DEVELOPER_SHELL
  void ShowSample(const Plans::Snapshot& sample) { Show(&sample); }
#endif

 private:
  void Show(const Plans::Snapshot* snapshot);

  Plans& plans_;
  KeyedGroup rows_;
  std::vector<sigc::connection> connections_;
};

// One line until every part was used or put away: this page's own is used by itself, and
// another's leads there.
class FirstSuggestion : public Group {
 public:
  // `own` is this page's (SidecarComputeSuggestion*), and `start` begins it.
  FirstSuggestion(const ScreenContext& context, const BotLinkPtr& link, const char* own,
                  std::function<void()> start);
  ~FirstSuggestion() override;

  // Nothing is suggested before the page was read; `used` once its own part is.
  void Set(bool ready, bool used);

#ifdef UR_DEVELOPER_SHELL
  void ShowSample(const std::string& suggestion) { Show(suggestion); }
#endif

 private:
  void Draw();
  void Show(const std::string& suggestion);
  void Go();

  const ScreenContext context_;
  Plans& plans_;
  const std::string own_;
  const std::function<void()> start_;
  Row row_;
  std::string shown_;
  bool ready_ = false;
  bool used_ = false;
  sigc::connection changed_;
};

// Burner's, for its first screen: AddBurner makes this once, and the screen calls it.
using MakesSuggestion =
    std::function<FirstSuggestion*(const ScreenContext& context, std::function<void()> start)>;
MakesSuggestion BurnerSuggestion(const Areas& areas);

}  // namespace urnw::sidecar::bot
