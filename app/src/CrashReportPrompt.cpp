// SPDX-License-Identifier: MPL-2.0
#include "CrashReportPrompt.hpp"

#include <adwaita.h>
#include <glibmm/main.h>

#include "I18n.hpp"
#include "Ui.hpp"

namespace urnw {

CrashReportPrompt::CrashReportPrompt(Gtk::Window& window, SdkHost& host)
    : window_(window), host_(host) {}

CrashReportPrompt::~CrashReportPrompt() {
  lookAgain_.disconnect();
  Close();
}

void CrashReportPrompt::SetPresenting(bool presenting) {
  presenting_ = presenting;
  if (!presenting || ending_) return;
  if (!started_) {
    started_ = true;
    host_.StartCrashReports([this] { Follow(); });
  }
  Follow();
}

void CrashReportPrompt::Ending() {
  ending_ = true;
  lookAgain_.disconnect();
  Close();
}

void CrashReportPrompt::Follow() {
  lookAgain_.disconnect();
  if (!host_.CrashReportPromptShows()) {
    Close();
    return;
  }
  if (dialog_ || !presenting_ || ending_) return;
  if (sheet_showing && sheet_showing()) {
    lookAgain_ = Glib::signal_timeout().connect(
        [this]() -> bool {
          Follow();
          return false;
        },
        kLookAgainMillis);
    return;
  }
  Open();
}

void CrashReportPrompt::Open() {
  // the app's AdwMessageDialog idiom, its deprecation warnings silenced here
  // only. The question is its only text.
  G_GNUC_BEGIN_IGNORE_DEPRECATIONS
  GtkWidget* dialog = adw_message_dialog_new(
      GTK_WINDOW(window_.gobj()), nullptr,
      T_("crash_report_prompt",
         "The app closed unexpectedly. Send the crash report to help us fix it?"));
  CloseOnDismiss(dialog);
  adw_message_dialog_add_responses(ADW_MESSAGE_DIALOG(dialog), "dont_send",
                                   T_("dont_send", "Don't send"), "send", T_("send", "Send"),
                                   nullptr);
  adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "send",
                                             ADW_RESPONSE_SUGGESTED);
  // Enter and every way of closing it send nothing
  adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "dont_send");
  adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "dont_send");
  G_GNUC_END_IGNORE_DEPRECATIONS
  g_signal_connect(dialog, "response",
                   G_CALLBACK(+[](GtkWidget*, const char* response, gpointer data) {
                     static_cast<CrashReportPrompt*>(data)->OnResponse(response ? response : "");
                   }),
                   this);
  // the dialog goes after its answer: nothing points at it from then on
  g_signal_connect(dialog, "destroy", G_CALLBACK(+[](GtkWidget* gone, gpointer data) {
                     auto* self = static_cast<CrashReportPrompt*>(data);
                     if (self->dialog_ == gone) self->dialog_ = nullptr;
                   }),
                   this);
  dialog_ = dialog;
  gtk_window_present(GTK_WINDOW(dialog));
}

void CrashReportPrompt::OnResponse(const std::string& response) {
  dialog_ = nullptr;
  host_.AnswerCrashReportPrompt(response == "send");
}

void CrashReportPrompt::Close() {
  if (!dialog_) return;
  GtkWidget* dialog = dialog_;
  dialog_ = nullptr;
  // quietly: this is no answer
  g_signal_handlers_disconnect_by_data(dialog, this);
  gtk_window_destroy(GTK_WINDOW(dialog));
}

}  // namespace urnw
