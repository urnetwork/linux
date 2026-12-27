// The one question after a crash: whether to send its report. The sdk keeps the
// reports and decides whether and when to ask (CrashReportViewController, over
// SdkHost::StartCrashReports); this draws the dialog while it says so, and hands
// it the answer. Only Send sends. Don't send, Escape, a click outside and a
// close all forget the reports.
//
// It is asked over the window once its first screen shows, and never over
// another sheet: `sheet_showing` holds it back, and it is looked at again after
// kLookAgainMillis.
//
// Main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>

#include <gtkmm.h>

#include "SdkHost.hpp"

namespace urnw {

class CrashReportPrompt {
 public:
  CrashReportPrompt(Gtk::Window& window, SdkHost& host);
  ~CrashReportPrompt();
  CrashReportPrompt(const CrashReportPrompt&) = delete;
  CrashReportPrompt& operator=(const CrashReportPrompt&) = delete;

  // The window shows, or hides. The first showing starts the sdk's controller.
  void SetPresenting(bool presenting);
  bool IsOpen() const { return dialog_ != nullptr; }
  // The app begins to end: the dialog goes unanswered, and the next start asks.
  void Ending();

  // Another sheet is up over the window.
  std::function<bool()> sheet_showing;

 private:
  static constexpr unsigned kLookAgainMillis = 1000;

  // Opens or closes the dialog by the sdk's word.
  void Follow();
  void Open();
  // without an answer
  void Close();
  void OnResponse(const std::string& response);

  Gtk::Window& window_;
  SdkHost& host_;
  bool started_ = false;
  bool presenting_ = false;
  bool ending_ = false;
  GtkWidget* dialog_ = nullptr;
  sigc::connection lookAgain_;
};

}  // namespace urnw
