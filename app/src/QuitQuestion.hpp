// The one question before Quit (owner decision 1260): while an enclave is being made in the
// person's own cloud, since quitting loses it and what was made may go on costing them money.
// Anything else that runs goes on, or says that it stopped, at the next start. A logout or a
// shutdown of the computer asks nothing.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>

#include <gtkmm/window.h>

namespace urnw {

class QuitQuestion {
 public:
  QuitQuestion() = default;
  ~QuitQuestion();
  QuitQuestion(const QuitQuestion&) = delete;
  QuitQuestion& operator=(const QuitQuestion&) = delete;

  // Asks over `window`, which comes to the front first: a Quit from the tray finds it hidden.
  // `quit` runs on "Quit anyway" alone. A second press of Quit brings the open question
  // forward. Main loop.
  void Ask(Gtk::Window& window, std::function<void()> quit);
  // Takes it back unanswered, as when the computer ends the session.
  void Close();

 private:
  GtkWidget* dialog_ = nullptr;
};

}  // namespace urnw
