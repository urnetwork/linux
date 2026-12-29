// SPDX-License-Identifier: MPL-2.0
#include "QuitQuestion.hpp"

#include <string>
#include <utility>

#include <adwaita.h>

#include "I18n.hpp"
#include "Ui.hpp"

namespace urnw {

QuitQuestion::~QuitQuestion() { Close(); }

void QuitQuestion::Close() {
  GtkWidget* dialog = std::exchange(dialog_, nullptr);
  if (!dialog) return;
  g_object_remove_weak_pointer(G_OBJECT(dialog), reinterpret_cast<gpointer*>(&dialog_));
  gtk_window_destroy(GTK_WINDOW(dialog));
}

void QuitQuestion::Ask(Gtk::Window& window, const Stops& stops, std::function<void()> quit) {
  window.present();
  if (dialog_) {
    gtk_window_present(GTK_WINDOW(dialog_));
    return;
  }
  // what costs money names the question, and a mail beside it has its own paragraph
  const char* title = stops.enclave
                          ? T_("quit_enclave_title", "Quit now? An enclave is being made")
                          : T_("quit_mail_title", "Quit now? A mail is still being sent");
  std::string body;
  if (stops.enclave) {
    body = T_("quit_enclave_line",
              "If you quit, it can’t be finished later. You’d have to delete it, and until then it "
              "may cost money in your cloud account.");
  }
  if (stops.mail) {
    if (!body.empty()) body += "\n\n";
    body += T_("quit_mail_line",
               "If you quit, mail that this computer is still sending waits until URnetwork is "
               "open again.");
  }
  GtkWidget* dialog = adw_message_dialog_new(window.gobj(), title, nullptr);
  AdwMessageDialog* message = ADW_MESSAGE_DIALOG(dialog);
  adw_message_dialog_set_body(message, body.c_str());
  adw_message_dialog_add_responses(message, "stay", T_("quit_keep_open", "Keep open"), "quit",
                                   T_("quit_anyway", "Quit anyway"), nullptr);
  adw_message_dialog_set_response_appearance(message, "quit", ADW_RESPONSE_DESTRUCTIVE);
  adw_message_dialog_set_default_response(message, "stay");
  adw_message_dialog_set_close_response(message, "stay");
  dialog_ = dialog;
  g_object_add_weak_pointer(G_OBJECT(dialog), reinterpret_cast<gpointer*>(&dialog_));
  g_signal_connect_data(
      dialog, "response",
      G_CALLBACK(+[](AdwMessageDialog*, const char* response, gpointer data) {
        const auto& run = *static_cast<std::function<void()>*>(data);
        if (g_strcmp0(response, "quit") == 0 && run) run();
      }),
      new std::function<void()>(std::move(quit)),
      +[](gpointer data, GClosure*) { delete static_cast<std::function<void()>*>(data); },
      GConnectFlags{});
  CloseOnDismiss(dialog);
  gtk_window_present(GTK_WINDOW(dialog));
}

}  // namespace urnw
