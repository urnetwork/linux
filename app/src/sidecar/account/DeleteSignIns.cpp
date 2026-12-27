// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/DeleteSignIns.hpp"

#include <string>
#include <utility>

#include "DisplayText.hpp"
#include "ExternalLaunch.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::account {

DeleteSignIns::DeleteSignIns(std::function<void()> changed)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 6), changed_(std::move(changed)) {
  set_visible(false);
}

DeleteSignIns::~DeleteSignIns() { Close(); }

void DeleteSignIns::Open(const Host* host) {
  Close();
  Draw(nullptr);
  if (!host || !host->attached().sidecar || !host->attached().api) return;
  open_ = true;
  alive_ = std::make_shared<bool>(true);
  main_ = host->loops().main;
  holder_ = std::make_unique<Holder>(host->loops(), [this](const auto& snapshot) {
    now_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
    Draw(now_ ? &*now_ : nullptr);
    changed_();
  });
  holder_->SetShown(true);
  holder_->Open([attached = host->attached()] {
    return attached.sidecar->openAccountSignInsViewController(*attached.api);
  });
}

void DeleteSignIns::Close() {
  if (alive_) *alive_ = false;
  alive_.reset();
  holder_.reset();
  now_.reset();
  open_ = false;
}

bool DeleteSignIns::can_delete() const { return !open_ || (now_ && now_->can_delete); }

bool DeleteSignIns::can_delete_anyway() const { return open_ && now_ && now_->can_delete_anyway; }

void DeleteSignIns::End(bool anyway, std::function<void(bool)> result) {
  if (!open_) {
    result(true);
    return;
  }
  // the answer comes on a thread of the sdk's
  holder_->Act([anyway, main = main_, alive = alive_,
                result = std::move(result)](const Controller& c) {
    c.end(anyway, [main, alive, result](bool mayDelete) {
      main([alive, result, mayDelete] {
        if (*alive) result(mayDelete);
      });
    });
  });
}

void DeleteSignIns::Draw(const Snapshot* now) {
  while (Gtk::Widget* child = get_first_child()) remove(*child);
  const std::string state = now ? now->state_id : std::string();
  if (state == urnet::SidecarAccountSignInsReading) {
    append(*MakeNote(
        T_("delete_account_connections_checking", "Checking your connected services…")));
  } else if (state == urnet::SidecarAccountSignInsUnread) {
    append(*MakeParagraph(
        T_("delete_account_connections_check_failed",
           "Couldn’t read your connected services. Try again, since nothing can end their "
           "sign-ins once your account is gone.")));
    auto* again = MakeButton(ButtonKind::Secondary, {T_("try_again", "Try again"), [this] {
                               if (holder_)
                                 holder_->Act([](const Controller& c) { c.refresh(); });
                             }});
    again->set_halign(Gtk::Align::START);
    append(*again);
  } else if (now && !ValuesOf(now->sign_ins).empty()) {
    append(*MakeParagraph(
        state == urnet::SidecarAccountSignInsNotEnded
            ? T_("delete_account_connections_not_ended",
                 "Your account isn’t deleted yet, because these sign-ins couldn’t be ended. Try "
                 "again, or delete it anyway and they end after a time unused:")
            : T_("delete_account_connections",
                 "Deleting your account also ends these sign-ins:")));
    for (const auto& signIn : ValuesOf(now->sign_ins)) {
      const std::string name = Outside(signIn.name);
      append(*MakeParagraph(signIn.account.empty()
                                ? name
                                : Format(T_("delete_account_connections_row", "{0} ({1})"),
                                         InSentence(name), InSentence(Outside(signIn.account)))));
      if (signIn.page_url.empty()) continue;
      auto* page = MakeButton(
          ButtonKind::Secondary,
          {Format(T_("delete_account_connections_page", "Remove URnetwork’s access on {}’s page"),
                  InSentence(name)),
           [url = signIn.page_url] { ext_launch::OpenUri(url); }});
      page->set_halign(Gtk::Align::START);
      WrapButton(*page);
      append(*page);
    }
  }
  set_visible(get_first_child() != nullptr);
}

}  // namespace urnw::sidecar::account
