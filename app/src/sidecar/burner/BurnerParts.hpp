// What several of Burner's screens draw alike: a card's rows kept in step with a
// controller's list, a sentence on a card, the field that makes an address, whose
// device the mail is on, a sender's circle, a code to copy and a notice with its
// undo. From the kit (sidecar/Kit.hpp), as every sidecar screen.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "sidecar/KitControls.hpp"
#include "sidecar/ReadState.hpp"
#include "sidecar/Screen.hpp"
#include "sidecar/burner/BurnerRules.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {

// Installs the few looks that Burner alone has, once.
void EnsureBurnerCss();

// What a widget was last drawn from: it is drawn anew only for something else.
template <typename T>
class Drawn {
 public:
  bool Changes(const T& next) {
    if (last_ && *last_ == next) return false;
    last_ = next;
    return true;
  }
  void Forget() { last_.reset(); }

 private:
  std::optional<T> last_;
};

// All that a part of a snapshot holds, to see whether it changed.
template <typename T>
std::string StampOf(const T& value) {
  return nlohmann::json(value).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}
template <typename T>
std::string StampOf(const std::optional<T>& value) {
  return value ? StampOf(*value) : std::string();
}

// A text that the main loop sets and the host's worker reads: what a controller opened
// anew goes on with.
class SharedText {
 public:
  explicit SharedText(std::string text = {}) : text_(std::move(text)) {}
  void Set(const std::string& text) {
    const std::lock_guard<std::mutex> lock(mutex_);
    text_ = text;
  }
  std::string Get() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return text_;
  }

 private:
  mutable std::mutex mutex_;
  std::string text_;
};

Glib::ustring Say_(const Words& words);
Tone ToneOf(Say say);
// The words in the colour that goes with how they are said.
void SetLine(Gtk::Label& label, const Line& line);
void SetTone(Gtk::Label& label, Tone tone);

// "8", in this machine's locale and the page's digits, and "999+" where there are more than
// were counted.
std::string CountText(int64_t count);
std::string UnreadText(const urnet::SidecarMailCount& unread);

// "9 min. ago", for a time in milliseconds.
std::string AgoText(int64_t millis);
// A date, a time or both, as this machine's locale writes them; `format` as strftime's.
std::string TimeText(int64_t millis, const char* format);
std::string DateText(int64_t millis);
std::string DateTimeText(int64_t millis);
// "2026-11" as a month and its year, and the sdk's names of the days before it.
std::string DayText(const std::string& day);
// "1.0 MB", as the sdk rounded it; "" for none.
std::string SizeText(const std::optional<urnet::SidecarMailSize>& size);
// When the mail of a row came, under the day it stands under ("" for none): its time, its
// weekday or its date (MailTimeFormOf).
std::string MailTime(int64_t millis, const std::string& heading);
// When anything else was: its time today, else its date.
std::string WhenText(int64_t millis);
// From when mail comes in on a device that was just allowed to receive it; "" for 0.
std::string StartsAtText(int64_t millis);
// That mail is off (MailOffWords), and who turns it on again where `asks`: somebody who may not.
std::string MailOffText(bool turnedOff, bool asks);
// Why nothing can be answered from a category's address, for a message and its answer alike;
// "" for any other id.
std::string ReplyBlockedText(const std::string& why);

// Blocks that stand together inside a page's column or a ReadBox: spaced as the page's
// own, with no room of their own around them.
Column* MakeInner();

// Shows or hides a block of a card (Group::AddBlock) with the row it stands in.
void ShowBlock(Gtk::Widget& block, bool shows);

// A read in a screen's own words, for its ReadBox.
ReadView ViewOf(const std::optional<urnet::SidecarReadState>& read, const ReadWords& words);

// One sentence on a card of its own, and at most one thing to do about it.
class MessageCard : public Group {
 public:
  MessageCard();
  void Say(const Glib::ustring& sentence, const std::optional<Action>& action = {});

 private:
  Gtk::Label sentence_;
  Gtk::Button* action_ = nullptr;
  std::function<void()> run_;
};

// A section's name, with at most one text action on all it names: at its end, or under it
// where the two don't fit one line.
class TitleLine : public SplitBox {
 public:
  explicit TitleLine(const Glib::ustring& title);
  void SetTitle(const Glib::ustring& title) { title_->set_text(title); }
  void SetAction(const std::optional<Action>& action);

 private:
  Gtk::Label* title_ = nullptr;
  std::string label_;
};

// Rows on one card that follow a list by key: a row that stays is kept, with its
// focus, and drawn again only when what it shows is another. `stamp` is all that a
// row draws, or what stands for it.
class KeyedRows : public Group {
 public:
  struct Item {
    std::string key;
    std::string stamp;
    std::function<void(Row&)> draw;
  };
  void Show(const std::vector<Item>& items);

 private:
  struct Held {
    std::string stamp;
    Row* row = nullptr;
  };
  std::vector<std::string> keys_;
  std::map<std::string, Held> held_;
};

// What lies past the last row of a page's card: a way to more of them, rows on
// their way, or why there are none and Retry.
class MoreRows : public Gtk::Box {
 public:
  explicit MoreRows(std::function<void()> more);
  void Show(ListEnd end);

 private:
  Gtk::Button* more_ = nullptr;
  Gtk::Widget* outline_ = nullptr;
};

// `content` at the width of a page's column, for a body that a screen lays out itself.
GtkWidget* Clamped(Gtk::Widget& content);
// A column that scrolls, at that width.
Gtk::Widget* ScrollingPage(Column& column);

// Chips and a field after them, on as many lines as they take. The field has the rest
// of the last line, or a line of its own.
class WrapBox : public Gtk::Widget {
 public:
  explicit WrapBox(Gtk::Widget* last = nullptr);
  ~WrapBox() override;
  // The chips, in place of those before.
  void Show(const std::vector<Gtk::Widget*>& chips);

 protected:
  Gtk::SizeRequestMode get_request_mode_vfunc() const override;
  void measure_vfunc(Gtk::Orientation orientation, int forSize, int& minimum, int& natural,
                     int& minimumBaseline, int& naturalBaseline) const override;
  void size_allocate_vfunc(int width, int height, int baseline) override;

 private:
  int Wrap(int width, bool place) const;
  // Its children, once GTK lets go of it.
  void Release();

  std::vector<Gtk::Widget*> chips_;
  Gtk::Widget* last_ = nullptr;
};

// ---- fields -----------------------------------------------------------------------

// A line to type in, under its label. The person's typing alone is heard.
class TextField : public Gtk::Box {
 public:
  explicit TextField(const Glib::ustring& label, bool secret = false);
  std::function<void(const std::string&)> onEdit;
  std::function<void()> onEnter;

  std::string text() const;
  // Sets the text for the person; onEdit hears nothing of it.
  void Fill(const std::string& text);
  Gtk::Entry& entry() { return entry_; }

 private:
  Gtk::Label label_;
  Gtk::Entry entry_;
  bool filling_ = false;
};

// Lines to write in, under their label.
class LinesField : public Gtk::Box {
 public:
  explicit LinesField(const Glib::ustring& label);
  std::function<void(const std::string&)> onEdit;

  std::string text() const;
  void Fill(const std::string& text);
  Gtk::TextView& view() { return view_; }

 private:
  Gtk::Label label_;
  Gtk::TextView view_;
  bool filling_ = false;
};

// The name before the @ with the network's domain after it, what is known of the
// name, and what the last try to make it came to (B2, B9, B15). It reads left to
// right in every language.
class AddressField : public Gtk::Box {
 public:
  AddressField();
  std::function<void(const std::string&)> onEdit;
  std::function<void()> onCheckAgain;
  std::function<void()> onCreate;
  std::function<void()> onApprovals;

  void Show(const urnet::SidecarAddressForm& form);
  // The person asked to make an address: the field is where they do.
  void Focus() { entry_.grab_focus(); }

 private:
  Gtk::Entry entry_;
  Gtk::Label suffix_;
  Gtk::Label check_;
  Gtk::Button* again_ = nullptr;
  Gtk::Label result_;
  Gtk::Label resultLine_;
  Gtk::Button* approvals_ = nullptr;
  int64_t fillNumber_ = -1;
  bool canCreate_ = false;
  bool filling_ = false;
};

// Under words that something waits for approval: the page where this computer decides it,
// or says which device does.
Gtk::Button* ToApprovals(std::function<void()> open);

// The form's button: after the approval the same address is asked for again.
void ShowCreate(Gtk::Button& button, const urnet::SidecarAddressForm& form,
                const Glib::ustring& create);

// "Send when approved", the person's choice for this device, where it is offered.
void ShowSendWhenApproved(Row& row, bool offered, bool on, std::function<void(bool)> onToggled);

// ---- mail --------------------------------------------------------------------------

// A group's people: "you, dana, 2 others".
std::string GroupPeople(const urnet::SidecarBurnerInboxRow& row);

// Whose device the mail shown is on: "Live from sam-laptop", or that it is away and
// since when.
std::string ReceiverText(const urnet::SidecarMailReceiver& receiver);

// The mail is on another device that this one can't read yet, and the two ways on. Never
// Create your address, since the person may have one.
std::string ElsewhereText(const std::optional<urnet::SidecarMailReceiver>& receiver);
Gtk::Widget* MakeMailElsewhere(const std::optional<urnet::SidecarMailReceiver>& receiver,
                               std::function<void()> pair, std::function<void()> store);

// A sender's initial on its colour, or a plain figure. The name beside it says it.
class SenderCircle : public Gtk::Label {
 public:
  SenderCircle();
  void Show(const std::string& initial, int64_t color);

 private:
  int color_ = -1;
};

// A sign-in code as a person reads it. A press copies it, marked as a secret.
class CodeChip : public Gtk::Button {
 public:
  CodeChip();
  void Show(const std::string& code, const std::string& text);

 private:
  std::string code_;
};

// What became of the person's last change to a message, with its undo. It goes by
// itself, and stays while the pointer or the focus is on it.
class NoticeBar : public Gtk::Box {
 public:
  NoticeBar();
  ~NoticeBar() override;
  std::function<void(int64_t)> onUndo;
  std::function<void(int64_t)> onDismiss;
  // The person's answer to whether this spam is reported to URnetwork. A sheet that is
  // closed answers nothing.
  std::function<void(int64_t, bool)> onReport;
  // The approval that a report waits for.
  std::function<void(const std::string&)> onApproval;
  // Whether there is one to see.
  bool Show(const std::optional<urnet::SidecarMailNotice>& notice);

 private:
  void Wait();
  bool Stays() const;
  void AskReport();
  void Report(bool yes);

  std::unique_ptr<Sheet> report_;
  std::optional<urnet::SidecarMailNotice> now_;
  int64_t asked_ = 0;  // the notice whose question was opened
  Gtk::Label words_;
  Gtk::Label more_;
  Gtk::Label state_;  // what became of a report
  Gtk::Button* undo_ = nullptr;
  Gtk::Button* tell_ = nullptr;
  Gtk::Button* review_ = nullptr;
  int64_t number_ = 0;
  bool held_ = false;
  sigc::connection waiting_;
};

// Why a message is in Spam, "" for one that is not (SidecarMailSpam*).
std::string SpamText(const std::string& reason, int64_t percent, const std::string& model);

// What became of a thing the person asked of their mail (SidecarMailTask*): what is told
// of it, "" where nothing needs saying. `refused` gives the words by the refusal's id;
// `unknown` is for an answer that never came, which is never said to have failed.
struct TaskWords {
  Words unknown;
  std::function<Words(const std::string& errorId)> refused;
};
Glib::ustring TaskText(const std::optional<urnet::SidecarMailTask>& task, const TaskWords& words);

// Why `ur` did not unlock, "" for any other refusal. Where the network that is signed in here
// lost its keys on this computer, the sentence has its name.
std::string UnlockText(const std::string& errorId);

// Reads that name for a page, once for each time its snapshot has the refusal.
class LostNetwork {
 public:
  // `ids`: the refusals the page shows. `then` draws them again, with the name.
  void Look(Host& host, const std::vector<std::string>& ids, std::function<void()> then);
#ifdef UR_DEVELOPER_SHELL
  static void Preview(const std::string& name);
#endif

 private:
  bool asked_ = false;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

#ifdef UR_DEVELOPER_SHELL
// A snapshot that a preview wrote as JSON; none for "".
template <typename Snapshot>
std::optional<Snapshot> SnapshotOf(const std::string& json) {
  if (json.empty()) return std::nullopt;
  return nlohmann::json::parse(json).get<Snapshot>();
}
#endif

// What became of the last try, over the button that tries again.
void ShowSaid(Gtk::Label& label, const Glib::ustring& words);

// What burning an address does to the mail that comes after it, wherever one is burned.
std::string BouncesWords();

// A login that this device can't read, in words.
std::string VaultText(const std::string& errorId);
// What a login, or a category's logins, hold, never a value: "Password, Code, Notes".
std::string HoldsText(bool password, bool passkey, bool code, bool notes);

// ---- sheets -------------------------------------------------------------------------

// One sheet over a screen, gone with it.
template <typename SheetT>
class SheetSlot {
 public:
  ~SheetSlot() { Drop(); }

  // `closed` hears that the person closed it, and not that the screen did.
  template <typename... Args>
  SheetT& Open(std::function<void()> closed, Args&&... args) {
    Drop();
    sheet_ = new SheetT(std::forward<Args>(args)...);
    hiding_ = sheet_->signal_hide().connect([this, closed = std::move(closed)] {
      SheetT* gone = std::exchange(sheet_, nullptr);
      // once its own signals are done with it
      Glib::signal_idle().connect_once([gone] { delete gone; });
      if (closed) closed();
    });
    sheet_->present();
    return *sheet_;
  }
  SheetT* get() const { return sheet_; }
  void Drop() {
    hiding_.disconnect();
    delete std::exchange(sheet_, nullptr);
  }

 private:
  SheetT* sheet_ = nullptr;
  sigc::connection hiding_;
};

// A button of words alone, at the edge of the text over it.
void Flush(Gtk::Button& button);

// Text goes on in the next line, and a word longer than its line breaks where it must with
// no hyphen there: in an address or a host that would read as a part of it.
void WrapWhole(Gtk::Label& label);

// The foot of a sheet whose work is done: one button, and nothing left to cancel.
void SetSheetDone(Sheet& sheet, const Action& done);

}  // namespace urnw::sidecar::burner
