// Calls back once the next frame was laid out and drawn: before that a page has the size
// of what it said last, and while it is laid out nothing may change a size. The caller
// holds it, and nothing is called once it is gone. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <utility>

#include <gtkmm.h>

namespace urnw::sidecar {

class AfterPaint {
 public:
  AfterPaint() = default;
  AfterPaint(const AfterPaint&) = delete;
  AfterPaint& operator=(const AfterPaint&) = delete;
  ~AfterPaint() { Stop(); }

  // Nothing for a widget that isn't on the screen: its map asks again.
  void Once(Gtk::Widget& widget, std::function<void()> then) {
    Stop();
    GdkFrameClock* clock = gtk_widget_get_frame_clock(widget.gobj());
    if (!clock || !widget.get_mapped()) return;
    clock_ = GDK_FRAME_CLOCK(g_object_ref(clock));
    then_ = std::move(then);
    handler_ =
        g_signal_connect(clock_, "after-paint", G_CALLBACK(+[](GdkFrameClock*, gpointer self) {
                           auto* waits = static_cast<AfterPaint*>(self);
                           const auto call = std::move(waits->then_);
                           waits->Stop();
                           if (call) call();
                         }),
                         this);
    widget.queue_draw();
  }
  void Stop() {
    if (!clock_) return;
    g_signal_handler_disconnect(clock_, handler_);
    g_clear_object(&clock_);
    then_ = nullptr;
  }

 private:
  GdkFrameClock* clock_ = nullptr;
  gulong handler_ = 0;
  std::function<void()> then_;
};

}  // namespace urnw::sidecar
