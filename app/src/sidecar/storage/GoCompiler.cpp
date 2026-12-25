// SPDX-License-Identifier: MPL-2.0
#include "sidecar/storage/GoCompiler.hpp"

#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/storage/StorageWords.hpp"

namespace urnw::sidecar::storage {
namespace {

std::string WhyNot(const urnet::SidecarGoCompilerSnapshot& compiler) {
  if (compiler.error_id.empty()) return {};
  if (compiler.error_id == urnet::SidecarGoAppErrorNotAllowed)
    return T_("go_app_compiler_busy", "A Go app is being built. Try again after that.");
  if (compiler.error_id == urnet::SidecarStaleOffline)
    return T_("connected_apps_unconfirmed", "Couldn’t confirm the change");
  return JoinFacts({T_("go_app_error_failed", "That didn’t work."),
                    SanitizeExternalDisplayText(compiler.error_text)});
}

}  // namespace

GoCompiler::GoCompiler(Column& into, std::function<void()> remove) : remove_(std::move(remove)) {
  into.AddCard(card_);
  note_ = into.AddNote(T_("go_app_compiler_note",
                          "It builds your Go apps. If you remove it, the next build gets it ready "
                          "again, which takes a minute or more."));
  Show(nullptr);
}

void GoCompiler::Show(const urnet::SidecarGoCompilerSnapshot* snapshot) {
  isShown_ = snapshot && snapshot->kept_byte_count > 0;
  card_.Show(isShown_ ? std::vector<std::string>{"compiler"} : std::vector<std::string>{},
             [&](Row& row, size_t) {
               row.SetTitle(T_("go_app_compiler", "Go compiler"));
               row.SetNoteLines(-1);
               row.SetNote(JoinFacts({Size(snapshot->kept_byte_count), WhyNot(*snapshot)}));
               row.SetAction({T_("remove", "Remove"), [this] { remove_(); }, true,
                              snapshot->can_remove});
               row.SetBusy(snapshot->removing);
             });
  note_->set_visible(isShown_);
}

}  // namespace urnw::sidecar::storage
