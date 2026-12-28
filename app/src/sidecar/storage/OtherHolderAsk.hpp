// The one question about a device that URnetwork's servers know as the one with the network's
// storage, and that this device never heard of. Three pages ask it: the full copies, the
// restore from an export and the line of the storage's cloud computer. It is open while the
// page's snapshot names the device; the sdk sends the first yes again after the second.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <utility>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {

class OtherHolderAsk {
 public:
  OtherHolderAsk() = default;
  OtherHolderAsk(const OtherHolderAsk&) = delete;
  OtherHolderAsk& operator=(const OtherHolderAsk&) = delete;
  ~OtherHolderAsk() { Close(); }

  // `keep` is the default, which Escape takes too; `signOut` gets the key that was drawn.
  void Show(Gtk::Widget& over, const std::optional<urnet::SidecarStorageOtherHolder>& holder,
            std::function<void()> keep, std::function<void(const std::string&)> signOut) {
    if (!holder) {
      Close();
      key_.clear();
      return;
    }
    // an answered question stays closed until the sdk says so too
    if (holder->key == key_) return;
    Close();
    key_ = holder->key;
    const std::string name = InSentence(
        holder->name.empty() ? Format(T_("storage_other_holder_unnamed",
                                         "a device without a name ({})"),
                                      InSentence(holder->short_id))
                             : account::Outside(holder->name));
    const std::string text =
        0 < holder->since_millis
            ? Format(T_("storage_other_holder_body",
                        "URnetwork’s servers know another device as the one with your network’s "
                        "storage: {0}, in your network since {1}. This device hasn’t heard of it "
                        "yet, so your storage probably moved there later."),
                     name, InSentence(DayText(holder->since_millis)))
            : Format(T_("storage_other_holder_body_undated",
                        "URnetwork’s servers know another device as the one with your network’s "
                        "storage: {}. This device hasn’t heard of it yet, so your storage "
                        "probably moved there later."),
                     name);
    dialog_ = Confirm(
        over,
        {Format(T_("storage_other_holder_title", "Do you still have {}?"), name),
         text + "\n\n" +
             T_("storage_other_holder_loss",
                "If you still have it, use it instead: your storage is there, with everything "
                "newer. If it’s lost, or you don’t know it, you can sign it out for good and go "
                "on here. What was saved only there stays on it."),
         T_("storage_other_holder_confirm", "Sign it out and go on"), true,
         T_("storage_other_holder_keep", "I still have it")},
        [key = key_, signOut = std::move(signOut)] { signOut(key); }, std::move(keep));
    g_object_add_weak_pointer(G_OBJECT(dialog_), reinterpret_cast<gpointer*>(&dialog_));
  }

 private:
  // without an answer: the question is gone, or its page is
  void Close() {
    if (!dialog_) return;
    GtkWidget* dialog = dialog_;
    g_object_remove_weak_pointer(G_OBJECT(dialog), reinterpret_cast<gpointer*>(&dialog_));
    dialog_ = nullptr;
    gtk_window_destroy(GTK_WINDOW(dialog));
  }

  GtkWidget* dialog_ = nullptr;
  std::string key_;
};

}  // namespace urnw::sidecar::storage
