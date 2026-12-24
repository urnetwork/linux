// SPDX-License-Identifier: MPL-2.0
#include "sidecar/Notices.hpp"

#include <giomm.h>

#include "sidecar/Host.hpp"
#include "sidecar/NoticeTarget.hpp"

namespace urnw::sidecar {
namespace {

// The desktop knows one set of ids for the whole app.
std::string OwnId(const std::string& id) { return "sidecar-" + id; }

}  // namespace

Notices::Notices(const Host& host) : host_(host), signIn_(host.signIn()) {}

Notices::~Notices() {
  if (host_.signIn() == signIn_) return;
  const auto app = Gio::Application::get_default();
  if (!app) return;
  for (const std::string& id : posted_) app->withdraw_notification(OwnId(id));
}

bool Notices::Post(const std::string& id, const Glib::ustring& title, const Glib::ustring& body,
                   Section section, const Route& route) {
  const auto app = Gio::Application::get_default();
  if (!app || !app->is_registered()) return false;
  const auto notification = Gio::Notification::create(title);
  if (!body.empty()) notification->set_body(body);
  g_notification_set_default_action_and_target_value(
      notification->gobj(), (std::string("app.") + kOpenAction).c_str(),
      TargetOf(section, route));
  app->send_notification(OwnId(id), notification);
  posted_.insert(id);
  return true;
}

void Notices::Withdraw(const std::string& id) {
  if (posted_.erase(id) == 0) return;
  if (const auto app = Gio::Application::get_default()) app->withdraw_notification(OwnId(id));
}

}  // namespace urnw::sidecar
