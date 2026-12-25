// The one question before Quit, asked for two things (owner decisions 1260 and 1319): an enclave
// that is being made in the person's own cloud, since quitting loses it and what was made may go
// on costing them money, and a mail that is still being sent, which waits until the app is open
// again. Anything else that runs goes on, or says that it stopped, at the next start. A logout or
// a shutdown of the computer asks nothing.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>

#include <gtkmm/window.h>

namespace urnw {

class QuitQuestion {
 public:
  // What quitting now would stop.
  struct Stops {
    bool enclave = false;
    bool mail = false;
  };

  QuitQuestion() = default;
  ~QuitQuestion();
  QuitQuestion(const QuitQuestion&) = delete;
  QuitQuestion& operator=(const QuitQuestion&) = delete;

  // Asks about `stops`, one of them at least, over `window`, which comes to the front first: a Quit from the tray finds it hidden.
  // `quit` runs on "Quit anyway" alone. A second press of Quit brings the open question
  // forward. Main loop.
  void Ask(Gtk::Window& window, const Stops& stops, std::function<void()> quit);
  // Takes it back unanswered, as when the computer ends the session.
  void Close();

 private:
  GtkWidget* dialog_ = nullptr;
};

}  // namespace urnw
