// SPDX-License-Identifier: MPL-2.0
#include "ControlDohSection.hpp"

#include <glib.h>

#include <algorithm>
#include <optional>

#include "DnsPresetsPresentation.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "Ui.hpp"
#include "UrTheme.hpp"

namespace urnw {
namespace {

constexpr int kSheetWidth = 560;

// A presentation text through the catalog. An empty key is no text (a save
// now has no note line): an empty msgid is never looked up.
Glib::ustring Tr(const extender::Text& text) {
  if (text.key.empty()) return {};
  return g_dpgettext2(GETTEXT_PACKAGE, std::string(text.key).c_str(),
                      std::string(text.english).c_str());
}

Gtk::Label* MakeHint(const Glib::ustring& text) {
  auto* hint = Gtk::make_managed<Gtk::Label>(text);
  hint->add_css_class("ur-caption");
  hint->add_css_class("dim-label");
  hint->set_xalign(0);
  hint->set_wrap(true);
  return hint;
}

}  // namespace

ControlDohSection::ControlDohSection(SdkHost& host, bool withTitle)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), host_(host) {
  set_hexpand(true);

  if (withTitle) {
    auto* title = Gtk::make_managed<Gtk::Label>(
        T_("control_doh_urls", "Bootstrap DNS-over-HTTPS servers"));
    title->add_css_class("ur-input-label");
    title->set_xalign(0);
    title->set_wrap(true);
    append(*title);
  }
  // The privacy disclosure is part of the description, so it is always shown.
  append(*MakeHint(T_("control_doh_urls_description", "URnetwork looks up the names of its own servers over DNS-over-HTTPS. If the built-in servers are blocked on your network, add servers that work there. URnetwork tries them first, and they can see these lookups.")));

  // One server per line. No placeholder: an empty box means the built-in
  // servers alone, and the hint under it shows the shape of a line.
  urls_ = Gtk::make_managed<Gtk::TextView>();
  urls_->set_monospace(true);
  urls_->set_wrap_mode(Gtk::WrapMode::CHAR);
  urls_->add_css_class("ur-card-bordered");
  kit::SetAccessibleLabel(*urls_, T_("control_doh_urls", "Bootstrap DNS-over-HTTPS servers"));
  urls_->get_buffer()->signal_changed().connect([this] {
    // a user edit: the last save's verdict no longer describes the box
    if (!applying_) ClearResult();
    UpdatePostQuantum();
  });
  auto* scroll = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroll->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroll->set_min_content_height(72);
  scroll->set_child(*urls_);
  append(*scroll);
  append(*MakeHint(T_("control_doh_urls_hint", "One URL per line, starting with https:// and an IP address, such as https://223.5.5.5/dns-query.")));
  postQuantum_ = MakeHint(Glib::ustring());
  postQuantum_->set_visible(false);
  append(*postQuantum_);

  china_ = Gtk::make_managed<Gtk::Button>(T_("control_doh_use_china", "Use China resolvers"));
  china_->set_halign(Gtk::Align::START);
  china_->signal_clicked().connect([this] { UseChinaResolvers(); });
  append(*china_);
  append(*MakeHint(T_("control_doh_use_china_hint", "Fills in the AliDNS and DNSPod servers, which are reachable in mainland China.")));

  // side by side while they fit, and their words wrap in a narrow pane
  auto* actions = kit::MakeChoiceFlow(T_("control_doh_urls", "Bootstrap DNS-over-HTTPS servers"));
  actions->set_column_spacing(8);
  actions->set_row_spacing(8);
  actions->set_max_children_per_line(2);
  reset_ = Gtk::make_managed<Gtk::Button>(T_("control_doh_urls_reset", "Use built-in servers only"));
  reset_->signal_clicked().connect([this] {
    // the built-in servers alone, saved at once: an empty list clears
    if (!loaded_) return;
    SetBox("");
    Save({});
  });
  kit::AppendChoice(*actions, *reset_);
  save_ = Gtk::make_managed<Gtk::Button>(T_("save", "Save"));
  save_->add_css_class("suggested-action");
  save_->signal_clicked().connect([this] {
    Save(extender::SplitControlDohLines(urls_->get_buffer()->get_text().raw()));
  });
  kit::AppendChoice(*actions, *save_);
  append(*actions);
  for (Gtk::Button* button : {china_, reset_}) {
    if (auto* words = dynamic_cast<Gtk::Label*>(button->get_child())) words->set_wrap(true);
  }

  // A result line is a plain label, as the extender form's status is: its tone
  // comes from kit::ApplySupportingText.
  status_ = Gtk::make_managed<Gtk::Label>();
  status_->set_xalign(0);
  status_->set_wrap(true);
  status_->set_visible(false);
  append(*status_);
  note_ = MakeHint({});
  note_->set_visible(false);
  append(*note_);

  ApplyEnabled();
}

// a save's answer landing after this finds nothing to show it in
ControlDohSection::~ControlDohSection() { *alive_ = false; }

void ControlDohSection::Load() {
  const std::optional<std::vector<std::string>> urls = host_.GetControlDohUrls();
  loaded_ = urls.has_value();
  if (urls) {
    SetBox(extender::JoinHostLines(*urls));
  } else {
    ShowResult(T_("something_went_wrong", "Something went wrong."), {}, true);
  }
  ApplyEnabled();
}

void ControlDohSection::UseChinaResolvers() {
  if (!loaded_) return;
  // the SDK's preset is the one source of the servers (connect
  // RegionalControlDohUrls), so every app fills in the same four
  const std::vector<std::string> preset =
      SdkHost::RegionalControlDohUrls(extender::kControlDohChinaCountryCode);
  if (preset.empty()) {
    ShowResult(T_("something_went_wrong", "Something went wrong."), {}, true);
    return;
  }
  // The box's contents are replaced and nothing is saved: the user reviews the
  // servers and saves.
  SetBox(extender::JoinHostLines(preset));
  ClearResult();
}

void ControlDohSection::Save(const std::vector<std::string>& urls) {
  if (!loaded_) return;
  // The save runs on SdkHost's command queue; its answer comes back here, on
  // the main loop, and the box keeps what was typed meanwhile.
  auto alive = alive_;
  host_.SetControlDohUrls(urls, [this, alive](std::optional<std::string> answer,
                                              std::optional<std::vector<std::string>> stored) {
    if (!*alive) return;
    if (!answer) {
      ShowResult(T_("something_went_wrong", "Something went wrong."), {}, true);
      return;
    }
    const extender::ControlDohSaveOutcome outcome = extender::ControlDohSaveOutcomeFor(*answer);
    if (!outcome.saved) {
      // nothing was saved, and the box keeps what was typed
      ShowResult(Tr(outcome.message), {}, true);
      return;
    }
    // What the SDK stored -- normalized, repeats dropped, v4 before v6 -- so
    // the box shows what is in force and the next open agrees with it.
    if (stored) SetBox(extender::JoinHostLines(*stored));
    ShowResult(Tr(outcome.message), Tr(outcome.note), false);
  });
}

void ControlDohSection::SetBox(const std::string& text) {
  applying_ = true;
  urls_->get_buffer()->set_text(text);
  applying_ = false;
}

void ControlDohSection::UpdatePostQuantum() {
  // the box's handler is connected before the line is made
  if (!postQuantum_) return;
  // each server typed, once, in the order typed, with the label of one whose
  // resolver is not post-quantum (the sdk answers from a table, with no I/O)
  Glib::ustring lines;
  std::vector<std::string> shown;
  for (const auto& dohUrl : extender::SplitControlDohLines(urls_->get_buffer()->get_text().raw())) {
    if (std::find(shown.begin(), shown.end(), dohUrl) != shown.end()) continue;
    shown.push_back(dohUrl);
    const dns_presets::Text text = dns_presets::KeyText(urnet::getDnsResolverPostQuantumKey(dohUrl));
    if (text.key.empty()) continue;
    if (!lines.empty()) lines += "\n";
    lines += dohUrl + " \xC2\xB7 " +
             g_dpgettext2(GETTEXT_PACKAGE, std::string(text.key).c_str(),
                          std::string(text.english).c_str());
  }
  postQuantum_->set_text(lines);
  postQuantum_->set_visible(!lines.empty());
}

void ControlDohSection::ApplyEnabled() {
  urls_->set_sensitive(loaded_);
  china_->set_sensitive(loaded_);
  reset_->set_sensitive(loaded_);
  save_->set_sensitive(loaded_);
}

void ControlDohSection::ShowResult(const Glib::ustring& message, const Glib::ustring& note,
                                   bool error) {
  kit::ApplySupportingText(*status_, message,
                           error ? kit::ValidationState::Invalid : kit::ValidationState::Valid);
  status_->set_visible(!message.empty());
  kit::SetTextOrCollapse(*note_, note);
}

void ControlDohSection::ClearResult() {
  status_->set_text("");
  status_->set_visible(false);
  kit::SetTextOrCollapse(*note_, {});
}

ControlDohSheet::ControlDohSheet(Gtk::Window& parent, SdkHost& host) {
  // The login screen opens this before any page has run: the sheet carries its
  // own vocabulary rather than borrowing a page's.
  EnsureBrandCss();   // .ur-sheet / .ur-step-heading / .ur-caption / the inputs
  EnsureDrawerCss();  // the green of the saved line
  set_transient_for(parent);
  set_modal(true);
  set_title(T_("control_doh_urls", "Bootstrap DNS-over-HTTPS servers"));
  set_default_size(kSheetWidth, -1);
  set_hide_on_close(true);
  add_css_class("ur-sheet");
  CloseOnDismiss(*this);

  auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  box->set_margin(24);
  auto* heading = Gtk::make_managed<Gtk::Label>(
      T_("control_doh_urls", "Bootstrap DNS-over-HTTPS servers"));
  heading->add_css_class("ur-step-heading");
  heading->set_xalign(0);
  heading->set_wrap(true);
  box->append(*heading);
  section_ = Gtk::make_managed<ControlDohSection>(host, /*withTitle=*/false);
  KeepDraft(*this, "control-doh", section_->Box());
  box->append(*section_);
  set_child(*box);
}

ControlDohSheet::~ControlDohSheet() = default;

void ControlDohSheet::Open() {
  section_->Load();
  present();
}

}  // namespace urnw
