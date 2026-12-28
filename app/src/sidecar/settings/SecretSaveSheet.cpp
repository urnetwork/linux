// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/SecretSaveSheet.hpp"

#include <memory>
#include <utility>
#include <vector>

#include "ApiKeysPresentation.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/settings/PrivateInput.hpp"

namespace urnw::sidecar::settings {
namespace {

using Snapshot = SecretSaveSheet::Snapshot;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

const char* TypedIn(Gtk::PasswordEntry& entry) {
  return gtk_editable_get_text(GTK_EDITABLE(entry.gobj()));
}

// What is wrong with the name, "" for nothing.
std::string NameWords(const Snapshot& now) {
  if (now.name_error_id == urnet::SidecarSecretSaveNameCharacters)
    return Format(T_("private_save_name_characters",
                     "Use up to {} letters, digits, spaces, dots, hyphens and underscores."),
                  CountText(now.name_character_count));
  if (now.name_error_id == urnet::SidecarSecretSaveNameTaken)
    return T_("private_save_name_taken",
              "You already saved a secret with this name. Choose another name, or erase the "
              "saved one first.");
  return {};
}

// Why the last press saved nothing, "" for none.
std::string ErrorWords(const std::string& error) {
  if (error.empty()) return {};
  if (error == urnet::SidecarSecretSaveErrorValue)
    return T_("private_save_value_wrong", "Not saved. This is too long, or isn’t text.");
  if (error == urnet::SidecarSecretSaveErrorPlace)
    return T_("private_save_place_gone",
              "Not saved. This service isn’t connected any more. Choose another one.");
  if (error == urnet::SidecarSecretSaveErrorUnsure)
    return T_("private_save_unsure",
              "No answer came, so it may be saved. Look under Saved secrets before you try "
              "again.");
  return T_("private_save_failed", "Not saved. Try again.");
}

// A name over what is chosen or typed under it.
Gtk::Box* MakePart(Gtk::Widget& what, const Glib::ustring& name) {
  auto* part = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  auto* label = Gtk::make_managed<Gtk::Label>(name);
  label->add_css_class("ur-sc-detail");
  label->set_xalign(0);
  label->set_wrap(true);
  part->append(*label);
  part->append(what);
  return part;
}

}  // namespace

SecretSaveSheet::SecretSaveSheet(Gtk::Widget& over, Host& host, Acts acts)
    : LiveSheet(over, T_("private_save_title", "Save a secret"),
                [this] {
                  if (!std::exchange(done_, true)) acts_.closed();
                }),
      acts_(std::move(acts)),
      following_(
          host,
          [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
            return sidecar.openSecretSaveViewController(api);
          },
          [this](const Snapshot* snapshot) { Show(snapshot); }) {
  form_.append(*MakeParagraph(
      T_("private_save_intro",
         "An agent can use it for the service you choose. You’re asked in each run.")));
  form_.append(*MakePart(places_, T_("private_save_place", "Where it can be sent")));

  auto* name = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
  name_ = Gtk::make_managed<account::LineField>(T_("name_label", "Name"));
  name_->onEdit = [this](const std::string& text) {
    following_.Act([text](const Controller& c) { c.setName(text); });
  };
  name_->onEnter = [this] { secret_->grab_focus(); };
  name->append(*name_);
  nameLine_ = MakeNote(
      T_("private_save_name_line", "Tell your agent this name, never the secret itself."));
  name->append(*nameLine_);
  form_.append(*name);

  secret_ = account::MakeSecretEntry(T_("private_secret", "Secret"));
  secret_->property_text().signal_changed().connect([this] { ShowFoot(); });
  // gtkmm has no signal for it before 4.18
  g_signal_connect(secret_->gobj(), "activate",
                   G_CALLBACK(+[](GtkPasswordEntry*, gpointer sheet) {
                     static_cast<SecretSaveSheet*>(sheet)->Save();
                   }),
                   this);
  auto* secret = MakePart(*secret_, T_("private_secret", "Secret"));
  secret->append(*MakeNote(
      T_("private_save_value_line", "Don’t save one-time codes: they work only once.")));
  form_.append(*secret);
  form_.append(*MakeNote(T_("private_save_redacted",
                            "This device redacts the secret in your history from now on, also "
                            "after you erase it here.")));
  form_.append(failed_);
  read_.OnRetry([this] { following_.Act([](const Controller& c) { c.refresh(); }); });
  column().append(read_);
  SetFoot(foot_);
  if (host.attached().sidecar) {
    ShowFoot();
  } else {
    Show(nullptr);
  }
}

void SecretSaveSheet::Show(const Snapshot* snapshot) {
  // its controller can be heard before there is anything to draw into
  if (done_ || !secret_) return;
  const std::string unread = T_("sidecar_state_unavailable", "Not available right now");
  read_.Show(ReadViewFor(snapshot,
                         ReadWords{T_("private_save_no_place",
                                      "Connect a service first. A secret is saved for a service "
                                      "you connected."),
                                   unread}),
             Action{T_("settings_connected_services", "Connected services"), [this] {
                      done_ = true;
                      Finish();
                      acts_.closed();
                      acts_.connect();
                    }});
  canSave_ = snapshot && snapshot->can_save;
  saving_ = snapshot && snapshot->saving;
  if (!snapshot) {
    // another person's sheet, or none's: what was typed is not for it
    gtk_editable_set_text(GTK_EDITABLE(secret_->gobj()), "");
    name_->Clear();
    ShowFoot();
    return;
  }
  if (snapshot->saved) {
    done_ = true;
    Finish();
    acts_.changed();
    acts_.closed();
    return;
  }
  ShowPlaces(*snapshot);
  const std::string wrong = NameWords(*snapshot);
  name_->SetWrong(!wrong.empty(), wrong);
  nameLine_->set_visible(wrong.empty());
  name_->set_sensitive(!saving_);
  secret_->set_sensitive(!saving_);
  failed_.Show(ErrorWords(snapshot->error_id));
  // it may be in the list under this sheet
  const std::string before = std::exchange(error_, snapshot->error_id);
  if (error_ != before && error_ == urnet::SidecarSecretSaveErrorUnsure) acts_.changed();
  ShowFoot();
}

void SecretSaveSheet::ShowPlaces(const Snapshot& now) {
  const auto& places = ValuesOf(now.places);
  std::vector<std::string> keys;
  for (const auto& place : places) keys.push_back(place.key);
  places_.Show(keys, [&](Row& row, size_t index) {
    const auto& place = places[index];
    const std::string flag = AddressWords(place.address_flag);
    row.ShowWhole();
    row.SetNoteLines(-1);
    row.SetTitle(Shown(place.label));
    row.SetNote(Shown(place.address) + (flag.empty() ? "" : "\n" + flag));
    row.SetChoice(place.chosen);
    row.OnPress([this, key = place.key] {
      if (saving_) return;
      following_.Act([key](const Controller& c) { c.choose(key); });
    });
  });
}

void SecretSaveSheet::ShowFoot() {
  foot_.Show({FootButton{ButtonKind::Primary,
                         {T_("save", "Save"), [this] { Save(); }, false,
                          canSave_ && !saving_ && HasSecret()},
                         saving_}});
}

bool SecretSaveSheet::HasSecret() const { return *TypedIn(*secret_) != '\0'; }

// The bytes leave the field for one buffer, which is wiped after the controller took them.
// Where the controller has gone meanwhile nobody takes them, and they are wiped as well.
void SecretSaveSheet::Save() {
  if (!canSave_ || saving_ || !HasSecret()) return;
  const std::shared_ptr<std::string> typed(new std::string(TypedIn(*secret_)),
                                           [](std::string* text) {
                                             api_keys::Wipe(*text);
                                             delete text;
                                           });
  // GTK's password buffer overwrites what it drops
  gtk_editable_set_text(GTK_EDITABLE(secret_->gobj()), "");
  following_.Act([typed](const Controller& c) {
    c.save(reinterpret_cast<const uint8_t*>(typed->data()), static_cast<int32_t>(typed->size()));
    api_keys::Wipe(*typed);
  });
}

}  // namespace urnw::sidecar::settings
