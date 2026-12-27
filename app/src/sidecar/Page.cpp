// SPDX-License-Identifier: MPL-2.0
#include "sidecar/Page.hpp"

#include <algorithm>
#include <chrono>
#include <clocale>

#include "DurationWords.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitRules.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {

namespace shipped = urnw::kit;

// ---- words ---------------------------------------------------------------------

std::string InDaysText(int64_t days) {
  const std::string words = duration_words::InDays(
      days, device_clock::LanguageOfCatalogHeader(g_dgettext(GETTEXT_PACKAGE, "")));
  // without ICU, the day itself
  constexpr int64_t kDaySeconds = 24 * 60 * 60;
  return !words.empty()
             ? words
             : InOwnDigits(LocalDate(g_get_real_time() / G_USEC_PER_SEC + days * kDaySeconds));
}

std::string AgoText(int64_t atMillis) {
  if (atMillis <= 0) return {};
  const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::system_clock::now().time_since_epoch())
                          .count();
  return InOwnDigits(RelativeTime(std::max<int64_t>(0, now - atMillis) / 1000));
}

std::string DayText(int64_t atMillis) {
  return atMillis <= 0 ? std::string() : InOwnDigits(LocalDate(atMillis / 1000));
}

std::string MonthText(int64_t year, int64_t month) {
  if (year < 1 || 9999 < year || month < 1 || 12 < month) return {};
  const auto day =
      Glib::DateTime::create_utc(static_cast<int>(year), static_cast<int>(month), 1, 0, 0, 0);
  const char* name = std::setlocale(LC_TIME, nullptr);
  const std::string locale = name ? name : "";
  const Glib::ustring text = day.format(MonthPattern(locale));
  // the C library's name of a month has a capital there, as at a line's start
  const bool small = locale.compare(0, 2, "ru") == 0 || locale.compare(0, 2, "vi") == 0;
  return InOwnDigits(small ? text.lowercase() : text);
}

std::string UnavailableLine(const ReadWords& words) {
  return words.unavailable.empty() ? T_("sidecar_state_unavailable", "Not available right now")
                                   : words.unavailable;
}

std::string LockedLine() { return T_("sidecar_state_locked", "Unlock this device to use this"); }

std::string StorageLine(const std::string& id, const std::string& device) {
  if (id == urnet::SidecarStorageSwitchingWaits && !device.empty()) {
    return Format(
        T_("storage_moving_waits", "Your storage is still moving. It continues when {} is online."),
        InSentence(device));
  }
  const auto words = WordsForStorage(id);
  return words ? T_(words->key, words->english) : "";
}

std::string OlderProgramLine() {
  return T_("ur_older_than_app",
            "ur on this computer is older than this app. Update ur to use this.");
}

std::string ReadErrorLine(const std::string& id, const std::string& device) {
  return id == urnet::SidecarViewUpdateRequired ? OlderProgramLine() : StorageLine(id, device);
}

ReadView UnavailableView(const ReadWords& words) {
  return {ReadBody::Message, UnavailableLine(words), false, Staleness::None, 0};
}

// ---- parts ---------------------------------------------------------------------

void KeyedGroup::Show(const std::vector<std::string>& keys,
                      const std::function<void(Row& row, size_t index)>& draw) {
  for (size_t i = rows_.size(); i-- > 0;) {
    if (std::find(keys.begin(), keys.end(), rows_[i].first) != keys.end()) continue;
    remove(*rows_[i].second);
    rows_.erase(rows_.begin() + static_cast<std::ptrdiff_t>(i));
  }
  for (size_t i = 0; i < keys.size(); ++i) {
    const auto held =
        std::find_if(rows_.begin() + static_cast<std::ptrdiff_t>(std::min(i, rows_.size())),
                     rows_.end(), [&](const auto& row) { return row.first == keys[i]; });
    if (held == rows_.end()) {
      auto* row = MakeRow();
      insert(*row, static_cast<int>(i));
      rows_.insert(rows_.begin() + static_cast<std::ptrdiff_t>(i), {keys[i], row});
    } else if (held != rows_.begin() + static_cast<std::ptrdiff_t>(i)) {
      const auto moved = *held;
      rows_.erase(held);
      moved.second->reference();
      remove(*moved.second);
      insert(*moved.second, static_cast<int>(i));
      moved.second->unreference();
      rows_.insert(rows_.begin() + static_cast<std::ptrdiff_t>(i), moved);
    }
    draw(*rows_[i].second, i);
  }
  set_visible(!keys.empty());
}

MessageCard::MessageCard() {
  text_.add_css_class("ur-sc-body");
  text_.set_xalign(0);
  text_.set_wrap(true);
  text_.set_wrap_mode(Pango::WrapMode::WORD_CHAR);
  text_.set_hexpand(true);
  line_.append(text_);
  action_ = MakeButton(ButtonKind::Text, {{}, [this] {
                                            // its own copy: it may take the card away
                                            if (const auto run = run_) run();
                                          }});
  line_.append(*action_);
  AddBlock(line_);
  set_visible(false);
}

void MessageCard::Show(const Glib::ustring& text, const std::optional<Action>& action) {
  const bool isNew = !text.empty() && text_.get_text() != text;
  text_.set_text(text);
  run_ = action ? action->run : nullptr;
  action_->set_label(action ? action->label : Glib::ustring());
  action_->set_visible(action.has_value());
  action_->set_sensitive(!action || action->enabled);
  set_visible(!text.empty());
  if (isNew) Announce(*this, text);
}

void FactsCard::Show(const Facts& facts) {
  if (facts != shown_) {
    shown_ = facts;
    Clear();
    if (!facts.empty()) AddBlock(*MakeFacts(facts));
  }
  set_visible(!facts.empty());
}

void TextCard::Show(const Glib::ustring& text) {
  if (text != shown_) {
    shown_ = text;
    Clear();
    if (!text.empty()) AddBlock(code_ ? *MakeCode(text) : *MakeParagraph(text));
  }
  set_visible(!text.empty());
}

Foot::Foot() : Gtk::Box(Gtk::Orientation::VERTICAL, 8) {
  why_.add_css_class("ur-sc-detail");
  why_.set_xalign(0);
  why_.set_wrap(true);
  append(why_);
  line_.set_homogeneous(true);
  append(line_);
}

Gtk::Button* Foot::primary() const {
  for (const auto& shown : shown_) {
    if (shown->kind == ButtonKind::Primary) return shown->button;
  }
  return nullptr;
}

void Foot::Show(const std::vector<FootButton>& buttons, const Glib::ustring& why) {
  why_.set_text(why);
  why_.set_visible(!why.empty());
  const auto same = [&] {
    if (buttons.size() != shown_.size()) return false;
    for (size_t i = 0; i < buttons.size(); ++i) {
      if (shown_[i]->kind != buttons[i].kind || shown_[i]->danger != buttons[i].action.danger) {
        return false;
      }
    }
    return true;
  };
  if (!same()) {
    while (auto* child = line_.get_first_child()) line_.remove(*child);
    shown_.clear();
    for (const FootButton& each : buttons) {
      auto shown = std::make_unique<Shown>();
      shown->kind = each.kind;
      shown->danger = each.action.danger;
      Action action = each.action;
      action.run = [shown = shown.get()] {
        if (const auto run = shown->run) run();
      };
      shown->button = MakeButton(each.kind, action);
      line_.append(*shown->button);
      shown_.push_back(std::move(shown));
    }
  }
  for (size_t i = 0; i < buttons.size(); ++i) {
    Shown& shown = *shown_[i];
    shown.run = buttons[i].action.run;
    if (shown.button->get_label() != buttons[i].action.label) {
      shown.button->set_label(buttons[i].action.label);
    }
    WrapButton(*shown.button);
    SetButtonBusy(*shown.button, buttons[i].busy);
    if (!buttons[i].busy) shown.button->set_sensitive(buttons[i].action.enabled);
  }
}

HeadRead::HeadRead() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
  box_.set_hexpand(true);
  append(box_);
}

void HeadRead::Show(const ReadView& view, const std::optional<Action>& empty) {
  box_.Show(view, empty);
  set_visible(view.body != ReadBody::Content || view.stale != Staleness::None);
}

}  // namespace urnw::sidecar
