// SPDX-License-Identifier: MPL-2.0
#include "sidecar/burner/IndexerNotice.hpp"

#include <utility>

#include "I18n.hpp"

namespace urnw::sidecar::burner {
namespace {

// Somebody's or some device's own name, on one line of a sentence.
std::string NameText(const std::string& name) {
  constexpr size_t kMostLetters = 60;
  Glib::ustring line = TheirText(name);
  for (const char* space : {"\r", "\n", "\t"}) {
    for (size_t at; (at = line.find(space)) != Glib::ustring::npos;) line.replace(at, 1, " ");
  }
  if (line.size() > kMostLetters) line = line.substr(0, kMostLetters - 1) + "…";
  return InSentence(line);
}

std::string SetUpText(const urnet::SidecarMailIndexerNotice& notice) {
  const std::string date = InSentence(DateText(notice.set_up_at_millis));
  if (notice.set_up_by_me)
    return Format(T_("burner_indexer_set_up_by_me", "You set it up on {}."), date);
  if (!notice.set_up_by.empty())
    return Format(T_("burner_indexer_set_up_by", "{0} set it up on {1}."),
                  NameText(notice.set_up_by), date);
  return Format(T_("burner_indexer_set_up_on", "It was set up on {}."), date);
}

}  // namespace

std::string ReadersText(const std::string& readers) {
  if (readers.empty()) return {};
  if (readers == urnet::SidecarMailReadersCathedral)
    return T_("burner_indexer_readers_cathedral",
              "Cathedral and anyone with URnetwork’s account key there can read this mail, "
              "including password reset messages.");
  // somebody this version has no name for can read it all the same
  return T_("compute_holder_indexer", "Its holder could read every member’s mail it receives.");
}

Gtk::Widget* MakeReadersWarning(const std::string& readers) {
  const std::string text = ReadersText(readers);
  if (text.empty()) return nullptr;
  EnsureBurnerCss();
  auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  auto* icon = Gtk::make_managed<Gtk::Image>();
  icon->set_from_icon_name("dialog-warning-symbolic");
  icon->add_css_class("ur-bn-caution");
  icon->set_valign(Gtk::Align::START);
  line->append(*icon);
  auto* words = MakeParagraph(text);
  words->set_hexpand(true);
  SetTone(*words, Tone::Caution);
  line->append(*words);
  return line;
}

IndexerNotice::IndexerNotice(Acts acts) : acts_(std::move(acts)) {
  EnsureBurnerCss();
  title_.SetTitle(T_("burner_indexer_notice", "A cloud computer receives this network’s mail"));
  title_.ShowWhole();
  if (acts_.open) {
    title_.SetGo();
    title_.OnPress(acts_.open);
  }
  Add(title_);
  AddBlock(body_);
  set_visible(false);
}

void IndexerNotice::Show(const std::optional<Notice>& notice, bool shared) {
  set_visible(notice.has_value());
  if (!notice) {
    drawn_.Forget();
    return;
  }
  const Receives receives = ReceivesOf(notice->receiving, notice->receives_from_millis,
                                       g_get_real_time() / G_TIME_SPAN_MILLISECOND);
  const std::string answered = acts_.gotIt ? "" : AgoText(notice->answered_at_millis);
  if (!drawn_.Changes(StampOf(*notice) + std::to_string(static_cast<int>(receives)) +
                      (shared ? "s" : "") + answered))
    return;
  while (auto* child = body_.get_first_child()) body_.remove(*child);
  const auto say = [this](const Glib::ustring& words) { body_.append(*MakeParagraph(words)); };
  if (auto* warning = MakeReadersWarning(notice->readers)) body_.append(*warning);
  say(SetUpText(*notice));
  if (receives == Receives::Now)
    say(T_("burner_indexer_receives_now", "It receives everybody’s new mail as it arrives."));
  if (receives == Receives::Later)
    say(Format(T_("burner_indexer_receives_from", "It receives everybody’s new mail from {}."),
               InSentence(DateTimeText(notice->receives_from_millis))));
  if (!shared)
    say(T_("burner_indexer_saved_mail", "It can search your saved mail only if you let it."));
  // told to Owners and Admins alone
  if (notice->restarted) {
    say(notice->started_by_device.empty()
            ? std::string(T_("burner_indexer_restarted_unnamed",
                             "A device without a name started it on a new computer."))
            : Format(T_("burner_indexer_restarted", "{} started it on a new computer."),
                     NameText(notice->started_by_device)));
    say(T_("burner_indexer_restarted_unknown",
           "If you don’t know this device, remove it and stop the indexer."));
  }
  if (acts_.gotIt) {
    auto* gotIt =
        MakeButton(ButtonKind::Secondary, {T_("got_it", "Got it"), [this, key = notice->key] {
                                             acts_.gotIt(key);
                                           }});
    gotIt->set_halign(Gtk::Align::START);
    body_.append(*gotIt);
    return;
  }
  body_.append(*MakeNote(
      notice->answered_at_millis > 0
          ? Format(T_("burner_indexer_answered", "It last answered this device {}."),
                   InSentence(answered))
          : std::string(T_("burner_indexer_not_answered", "It hasn’t answered this device yet."))));
}

}  // namespace urnw::sidecar::burner
