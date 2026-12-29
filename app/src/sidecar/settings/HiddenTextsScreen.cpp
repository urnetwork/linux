// "Erased conversations to check": one card for each removed device, with two buttons of the
// same weight and none chosen ahead. The same card stands in the sheet of one message.
// SPDX-License-Identifier: MPL-2.0
#include "sidecar/settings/HiddenTexts.hpp"

#include <vector>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/settings/Settings.hpp"

namespace urnw::sidecar::settings {
namespace {

using Controller = HiddenTextsController;
using Snapshot = HiddenTextsSnapshot;
using Entry = urnet::SidecarHiddenTextsRow;
using ActFn = std::function<void(std::function<void(const Controller&)>)>;

std::string DeviceOf(const Entry& entry) {
  if (!entry.device_name.empty()) return SanitizeExternalDisplayText(entry.device_name);
  return JoinFacts({T_("remote_harnesses_unnamed", "Unnamed device"),
                    SanitizeExternalDisplayText(entry.short_id)});
}

// How much is hidden. What was erased outside a conversation is of the agents' notes.
std::string AmountOf(const Entry& entry) {
  const int64_t count = entry.conversation_count;
  if (count <= 0) return T_("hidden_texts_notes", "Hidden notes of your agents");
  return Format(TN_("hidden_texts_conversations", "Hidden parts of {} conversation",
                    "Hidden parts of {} conversations", count),
                CountText(count));
}

std::string RefusedText(const std::string& errorId) {
  if (errorId == urnet::SidecarHiddenTextsErrorDevice)
    return T_("hidden_texts_other_device",
              "This device can’t bring them back. Use one that you approve requests on.");
  if (errorId == urnet::SidecarHiddenTextsErrorNotAdmin)
    return T_("record_erase_error_not_admin", "Only an admin of this record can erase from it.");
  if (errorId == urnet::SidecarHiddenTextsErrorNotConfirmed)
    return T_("record_erase_error_not_confirmed", "Your confirmation is missing.");
  // a vault or a storage that can't be used now, in the words every page has for it
  if (const std::string line = StorageLine(errorId); !line.empty()) return line;
  return T_("connections_refused", "That didn’t go through.");
}

std::string NoticeText(const Snapshot& snapshot) {
  const std::string& id = snapshot.notice_id;
  if (id == urnet::SidecarHiddenTextsNoticeErased)
    return T_("hidden_texts_erased", "Erased for good.");
  if (id == urnet::SidecarHiddenTextsNoticeShown)
    return T_("hidden_texts_shown", "Shown again, on all your devices.");
  if (id == urnet::SidecarHiddenTextsNoticeShownLater)
    return T_("hidden_texts_shown_later",
              "Saved. What was hidden comes back once this device is online.");
  if (id == urnet::SidecarHiddenTextsNoticeChanged)
    return T_("hidden_texts_changed", "This changed, and nothing was done. Check it again.");
  if (id == urnet::SidecarHiddenTextsNoticeRefused) return RefusedText(snapshot.notice_error_id);
  if (id == urnet::SidecarHiddenTextsNoticeCheck)
    return T_("connections_check",
              "It may have been done. Check the list before you try again.");
  return {};
}

// What came of the last answer, the read, and the card of each removed device: the whole of
// the page, and of the sheet.
class HiddenTextsCards : public Gtk::Box {
 public:
  HiddenTextsCards(ActFn act, bool page)
      : Gtk::Box(Gtk::Orientation::VERTICAL, 12), act_(std::move(act)) {
    append(notice_);
    content_ = Gtk::make_managed<Column>();
    content_->set_margin(0);
    content_->SetUnder(0);
    read_ = Gtk::make_managed<ReadBox>(*content_, 3);
    read_->OnRetry([this] { act_([](const Controller& c) { c.refresh(); }); });
    append(*read_);
    if (page)
      content_->AddNote(T_("hidden_texts_intro",
                           "Devices you removed erased parts of your conversations with agents. "
                           "URnetwork can’t tell whether you wanted that, so they’re hidden, not "
                           "deleted."));
    content_->AddBlock(cards_);
  }

  void Show(const Snapshot* snapshot) {
    const std::string notice = snapshot ? NoticeText(*snapshot) : std::string();
    notice_.Show(notice, Action{T_("dismiss", "Dismiss"), [this] {
                                  act_([](const Controller& c) { c.dismissNotice(); });
                                }});
    const bool empty =
        snapshot && snapshot->read && snapshot->read->state == urnet::SidecarReadEmpty;
    read_->Show(ReadViewFor(
        snapshot,
        {{}, T_("hidden_texts_failed", "Couldn’t check what removed devices had erased.")}));
    read_->set_visible(!empty);
    const std::vector<Entry> entries = snapshot ? ValuesOf(snapshot->rows) : std::vector<Entry>{};
    std::vector<std::string> keys;
    for (const Entry& entry : entries) keys.push_back(entry.key);
    if (keys != keys_) Rebuild(keys, snapshot && snapshot->one_message);
    for (size_t i = 0; i < entries.size(); ++i) ShowEntry(*shown_[i], entries[i], *snapshot);
  }

 private:
  struct Card {
    KeyedGroup about;
    Gtk::Box buttons{Gtk::Orientation::HORIZONTAL, 8};
    Gtk::Button* keep = nullptr;
    Gtk::Button* show = nullptr;
    Gtk::Label* elsewhere = nullptr;
    // the entry as it was drawn last: what a press answers
    std::string key;
    std::string review;
  };

  void Rebuild(const std::vector<std::string>& keys, bool one) {
    keys_ = keys;
    while (auto* child = cards_.get_first_child()) cards_.remove(*child);
    shown_.clear();
    for (size_t i = 0; i < keys.size(); ++i) {
      auto card = std::make_unique<Card>();
      Card* held = card.get();
      auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
      box->append(held->about);
      held->keep = MakeButton(
          ButtonKind::Secondary,
          {one ? T_("hidden_texts_keep_erased_one", "Keep it erased")
               : T_("hidden_texts_keep_erased", "Keep them erased"),
           [this, held] { AskErase(held->key, held->review); }});
      held->show = MakeButton(
          ButtonKind::Secondary,
          {one ? T_("hidden_texts_show_one", "Show it again")
               : T_("hidden_texts_show", "Show them again"),
           [this, held] {
             act_([key = held->key, review = held->review](const Controller& c) {
               c.showAgain(key, review);
             });
           }});
      held->buttons.set_homogeneous(true);
      for (Gtk::Button* button : {held->keep, held->show}) {
        WrapButton(*button);
        button->set_hexpand(true);
        held->buttons.append(*button);
      }
      box->append(held->buttons);
      held->elsewhere = MakeNote(
          T_("hidden_texts_other_device",
             "This device can’t bring them back. Use one that you approve requests on."));
      box->append(*held->elsewhere);
      cards_.append(*box);
      shown_.push_back(std::move(card));
    }
  }

  void ShowEntry(Card& card, const Entry& entry, const Snapshot& snapshot) {
    card.key = entry.key;
    card.review = entry.review;
    const bool busy = !snapshot.act_id.empty();
    const bool mine = busy && snapshot.act_key == entry.key;
    card.about.Show({"device"}, [&](Row& row, size_t) {
      row.SetTitle(DeviceOf(entry));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(snapshot.one_message ? std::string() : AmountOf(entry));
      row.SetBusy(mine);
    });
    SetButtonBusy(*card.keep, mine && snapshot.act_id == urnet::SidecarHiddenTextsActErase);
    SetButtonBusy(*card.show, mine && snapshot.act_id == urnet::SidecarHiddenTextsActShow);
    card.keep->set_sensitive(!busy);
    card.show->set_sensitive(!busy);
    card.show->set_visible(snapshot.can_show);
    card.elsewhere->set_visible(!snapshot.can_show);
  }

  // Erasing is for good, so it asks first.
  void AskErase(const std::string& key, const std::string& review) {
    Confirm(*this,
            {T_("hidden_texts_erase_title", "Erase this for good?"),
             T_("hidden_texts_erase_body",
                "What’s hidden here is erased on all your devices. This can’t be undone."),
             T_("hidden_texts_erase", "Erase"), true},
            [this, key, review, alive = std::weak_ptr<bool>(alive_)] {
              if (alive.expired()) return;
              act_([key, review](const Controller& c) { c.keepErased(key, review); });
            });
  }

  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  const ActFn act_;
  MessageCard notice_;
  Column* content_ = nullptr;
  ReadBox* read_ = nullptr;
  Gtk::Box cards_{Gtk::Orientation::VERTICAL, 16};
  std::vector<std::string> keys_;
  std::vector<std::unique_ptr<Card>> shown_;
};

class HiddenTextsScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit HiddenTextsScreen(const ScreenContext& context)
      : ControllerScreen(context,
                         T_("hidden_texts_title", "Erased conversations to check")) {
    cards_ = Gtk::make_managed<HiddenTextsCards>(
        [this](std::function<void(const Controller&)> act) { Act(std::move(act)); }, true);
    column().AddBlock(*cards_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openHiddenTextsViewController(api, "");
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    cards_->Show(snapshot);
    if (!snapshot) return;
    const bool empty = snapshot->read && snapshot->read->state == urnet::SidecarReadEmpty;
    // everything is answered, and nothing is left to say of it
    if (empty && had_ && NoticeText(*snapshot).empty()) context().back();
    had_ = had_ || !ValuesOf(snapshot->rows).empty();
  }

 private:
  HiddenTextsCards* cards_ = nullptr;
  bool had_ = false;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample() {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>(urnet::SidecarReadContent);
  Entry phone;
  phone.key = "d1";
  phone.device_name = "Old phone";
  phone.short_id = "4f2a";
  phone.conversation_count = 3;
  phone.review = "r1";
  Entry other;
  other.key = "d2";
  other.short_id = "91bc";
  other.review = "r2";
  snapshot.rows = {phone, other};
  snapshot.can_show = true;
  return snapshot;
}
#endif

}  // namespace

// ---- the row that leads there ------------------------------------------------------------

HiddenTextsDoor::HiddenTextsDoor() : Gtk::Box(Gtk::Orientation::VERTICAL, 0) {
  append(row_);
  append(unread_);
  set_visible(false);
}

void HiddenTextsDoor::Show(const HiddenTextsSnapshot* snapshot, bool tellsUnread,
                           std::function<void()> open, std::function<void()> retry) {
  const std::string state = snapshot && snapshot->read ? snapshot->read->state : std::string();
  const bool shown = state == urnet::SidecarReadContent;
  const bool unread = tellsUnread && state == urnet::SidecarReadFailed;
  row_.Show(shown ? std::vector<std::string>{"hidden"} : std::vector<std::string>{},
            [&](Row& row, size_t) {
              row.SetTitle(T_("hidden_texts_title", "Erased conversations to check"));
              row.ShowWhole();
              row.SetGo();
              row.OnPress(open);
            });
  unread_.Show(unread ? T_("hidden_texts_failed",
                           "Couldn’t check what removed devices had erased.")
                      : "",
               Action{T_("try_again", "Try again"), retry});
  set_visible(shown || unread);
}

// ---- the sheet of one message ------------------------------------------------------------

class HiddenTextsReview::Body : public HiddenTextsCards {
 public:
  using HiddenTextsCards::HiddenTextsCards;
};

HiddenTextsReview::HiddenTextsReview() = default;
HiddenTextsReview::~HiddenTextsReview() = default;

void HiddenTextsReview::Open(Gtk::Widget& over, Host& host, const std::string& entryIds) {
  following_.reset();
  ++number_;
  sheet_ = std::make_unique<LiveSheet>(
      over, T_("hidden_texts_title", "Erased conversations to check"), [this] { Close(); });
  body_ = Gtk::make_managed<Body>(
      [this](std::function<void(const HiddenTextsController&)> act) {
        if (following_) following_->Act(std::move(act));
      },
      false);
  sheet_->column().append(*body_);
  following_.emplace(
      host,
      [entryIds](const urnet::Sidecar& sidecar, const urnet::Api& api) {
        return sidecar.openHiddenTextsViewController(api, entryIds);
      },
      [this](const HiddenTextsSnapshot* snapshot) { Draw(snapshot); });
  sheet_->present();
  // neither answer is chosen ahead
  sheet_->unset_focus();
}

void HiddenTextsReview::Draw(const HiddenTextsSnapshot* snapshot) {
  body_->Show(snapshot);
  if (!snapshot) return;
  const bool answered = snapshot->notice_id == urnet::SidecarHiddenTextsNoticeErased ||
                        snapshot->notice_id == urnet::SidecarHiddenTextsNoticeShown;
  // or there is nothing hidden of it any more, and nothing to say
  const bool gone = snapshot->read && snapshot->read->state == urnet::SidecarReadEmpty &&
                    snapshot->notice_id.empty();
  if (!answered && !gone) return;
  sheet_->Finish();
  Close();
}

// The controller goes once the call that says so has returned.
void HiddenTextsReview::Close() {
  Glib::signal_idle().connect_once(
      [this, number = number_, alive = std::weak_ptr<bool>(alive_)] {
        if (!alive.expired() && number == number_) following_.reset();
      });
}

void AddHiddenTexts(Areas& areas) {
  areas.AddScreen(kHiddenTexts, MakesScreen<HiddenTextsScreen>());
#ifdef UR_DEVELOPER_SHELL
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<HiddenTextsScreen>(sample)});
  };
  add("hidden-texts", Sample());
  Snapshot busy = Sample();
  busy.act_id = urnet::SidecarHiddenTextsActShow;
  busy.act_key = "d1";
  add("hidden-texts-showing", busy);
  Snapshot cannot = Sample();
  cannot.can_show = false;
  cannot.notice_id = urnet::SidecarHiddenTextsNoticeChanged;
  add("hidden-texts-cannot-show", cannot);
  Snapshot unread;
  unread.read = SampleRead<urnet::SidecarReadState>(urnet::SidecarReadFailed);
  add("hidden-texts-failed", unread);
#endif
}

}  // namespace urnw::sidecar::settings
