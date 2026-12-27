// The shortcut that opens Find a login from any program, by the desktop's portal
// (org.freedesktop.portal.GlobalShortcuts): the desktop asks the person which keys, keeps
// them, and tells this app alone when they are pressed. This app sees no other key.
//
// Nothing is asked before the person turns the shortcut on. A desktop without the portal
// has none, and Find a login opens from the tray and from Burner settings.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include <gio/gio.h>
#include <sigc++/sigc++.h>

namespace urnw::sidecar::burner {

class QuickShortcut {
 public:
  enum class State {
    Looking,  // it isn't known whether the desktop has shortcuts
    Missing,  // it has none
    Off,
    Asking,  // the desktop asks the person
    On,
  };

  // `pressed` gets the token that lets the window come to the front, "" for none.
  explicit QuickShortcut(std::function<void(const std::string& token)> pressed);
  ~QuickShortcut();
  QuickShortcut(const QuickShortcut&) = delete;
  QuickShortcut& operator=(const QuickShortcut&) = delete;

  State state() const { return state_; }
  // The keys as the desktop writes them, "" where it says none.
  const std::string& keys() const { return keys_; }
  // Whether the desktop has a window to choose others in.
  bool canChange() const { return state_ == State::On && version_ >= 2; }

  // The person's switch, kept for the next starts.
  void SetOn(bool on);
  void Change();
  sigc::signal<void()>& signal_changed() { return changed_; }

 private:
  using Answer = std::function<void(GVariant* result)>;
  using Response = std::function<void(bool ok, GVariant* results)>;

  void Connected(GDBusConnection* connection);
  // The portal came to the bus, or left it.
  void Came();
  void Left();
  // Calls take their floating parameters. `then` gets null where the call failed.
  void Call(const char* interface, const char* method, GVariant* parameters, Answer then,
            const std::string& path = {});
  // One that the portal answers by a Response signal. `parameters` gets the options' token.
  void Request(const char* method, const std::function<GVariant*(const std::string& token)>& parameters,
               Response then);
  void Bind();
  void TakeKeys(GVariant* shortcuts);
  void Set(State state, const std::string& keys = {});
  void EndSession();

  std::function<void(const std::string&)> pressed_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  GCancellable* ending_ = nullptr;
  GDBusConnection* connection_ = nullptr;
  guint watch_ = 0;
  guint signals_ = 0;
  // another binding, or its end, makes the answers of the one before it nobody's
  uint64_t binding_ = 0;
  uint64_t requests_ = 0;
  uint32_t version_ = 0;
  std::string session_;
  State state_ = State::Looking;
  std::string keys_;
  sigc::signal<void()> changed_;
};

}  // namespace urnw::sidecar::burner
