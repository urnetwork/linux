// New message (B12): one being written, an answer, one sent on, or one the Outbox
// holds, and what became of it once it went. Nothing is sent but at the person's press.
// SPDX-License-Identifier: MPL-2.0
#include <map>
#include <algorithm>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/AllowedDomains.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "sidecar/burner/ComposeWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

namespace shipped = urnw::kit;

using Compose = urnet::SidecarMailComposeViewController;
using ComposeSnapshot = urnet::SidecarMailComposeSnapshot;

constexpr int kLabelWidth = 56;
constexpr int kTextHeight = 160;
constexpr int kLinesHeight = 120;  // a message to many domains keeps room to write

// What a field shows, ahead of the controller while the person types: each edit has a
// number, and a text the controller gives counts only where it answers the last of them.
class Numbered {
 public:
  std::function<void(const std::string& text, int64_t number)> onEdit;
  std::function<void(const std::string& text)> fill;

  void Typed(const std::string& text) {
    if (filling_) return;
    ++number_;
    if (onEdit) onEdit(text, number_);
  }
  void Take(const std::optional<urnet::SidecarMailField>& field) {
    if (!field || !field->given || field->number < number_) return;
    number_ = field->number;
    Fill(field->text);
  }
  // for a message that another controller fills in
  void Reset() {
    number_ = 0;
    Fill({});
  }

 private:
  void Fill(const std::string& text) {
    filling_ = true;
    fill(text);
    filling_ = false;
  }

  int64_t number_ = 0;
  bool filling_ = false;
};

// A field on the card, beside its name.
class FieldRow : public Gtk::Box {
 public:
  FieldRow(const Glib::ustring& name, Gtk::Widget& field)
      : Gtk::Box(Gtk::Orientation::HORIZONTAL, 12) {
    auto* label = Gtk::make_managed<Gtk::Label>(name);
    label->add_css_class("ur-sc-detail");
    label->set_xalign(0);
    label->set_valign(Gtk::Align::START);
    label->set_size_request(kLabelWidth, 28);
    append(*label);
    field.set_hexpand(true);
    append(field);
  }
};

Gtk::Entry* FlatEntry(const Glib::ustring& name) {
  auto* entry = Gtk::make_managed<Gtk::Entry>();
  entry->add_css_class("ur-bn-field");
  entry->set_has_frame(false);
  entry->set_width_chars(1);
  entry->set_hexpand(true);
  shipped::SetAccessibleLabel(*entry, name);
  return entry;
}

// To, Cc or Bcc: each address a chip that a press removes, and the one being typed
// after them.
class Recipients {
 public:
  Recipients(Group& card, const Glib::ustring& name) : name_(name), entry_(FlatEntry(name)) {
    // an address reads left to right in every language
    entry_->set_direction(Gtk::TextDirection::LTR);
    entry_->set_input_purpose(Gtk::InputPurpose::EMAIL);
    entry_->set_input_hints(Gtk::InputHints::NO_SPELLCHECK | Gtk::InputHints::LOWERCASE);
    chips_ = Gtk::make_managed<WrapBox>(entry_);
    row_ = Gtk::make_managed<FieldRow>(name, *chips_);
    card.AddBlock(*row_);
    typed.fill = [this](const std::string& text) {
      if (entry_->get_text().raw() == text) return;
      entry_->set_text(text);
      entry_->set_position(-1);
    };
    entry_->signal_changed().connect([this] { typed.Typed(entry_->get_text()); });
    entry_->signal_activate().connect([this] {
      onEnter();
      entry_->child_focus(Gtk::DirectionType::TAB_FORWARD);
    });
    // what was typed is an address once the person moves on
    auto focus = Gtk::EventControllerFocus::create();
    focus->signal_leave().connect([this] {
      if (!entry_->get_text().empty()) onEnter();
    });
    entry_->add_controller(focus);
  }

  Numbered typed;
  std::function<void()> onEnter;
  std::function<void(const std::string&)> onRemove;

  void Show(const std::optional<urnet::SidecarMailRecipientField>& field, bool locked) {
    entry_->set_visible(!locked);
    if (!field) return;
    typed.Take(field->typed);
    const auto entered = field->entered.value_or(urnet::SidecarMailRecipientList{});
    if (!drawn_.Changes({StampOf(entered), locked})) return;
    count_ = entered.size();
    std::vector<Gtk::Widget*> chips;
    for (const auto& recipient : entered) {
      auto* chip = Gtk::make_managed<Gtk::Button>();
      auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 4);
      auto* label = Gtk::make_managed<Gtk::Label>(AddressText(recipient.address));
      label->set_ellipsize(Pango::EllipsizeMode::MIDDLE);
      label->set_max_width_chars(36);
      line->append(*label);
      if (!locked) {
        auto* cross = Gtk::make_managed<Gtk::Image>();
        cross->set_from_icon_name("window-close-symbolic");
        cross->set_pixel_size(16);
        line->append(*cross);
      }
      chip->set_child(*line);
      chip->add_css_class("ur-bn-chip");
      if (recipient.bad) chip->add_css_class("bad");
      chip->set_sensitive(!locked);
      const std::string address = AddressText(recipient.address);
      shipped::SetAccessibleLabel(*chip, std::string(T_("remove", "Remove")) + " " + address);
      chip->set_tooltip_text(address);
      chip->signal_clicked().connect([this, address = recipient.address] {
        // not within the chip's own press, which takes it away
        entry_->grab_focus();
        Glib::signal_idle().connect_once([remove = onRemove, address] { remove(address); });
      });
      chips.push_back(chip);
    }
    chips_->Show(chips);
  }

  bool holds() const { return count_ > 0 || !entry_->get_text().empty(); }
  void SetVisible(bool visible) { row_->get_parent()->get_parent()->set_visible(visible); }
  void Focus() { entry_->grab_focus(); }

 private:
  const Glib::ustring name_;
  Gtk::Entry* entry_ = nullptr;
  WrapBox* chips_ = nullptr;
  FieldRow* row_ = nullptr;
  size_t count_ = 0;
  Drawn<std::pair<std::string, bool>> drawn_;
};

class ComposeScreen : public Screen {
 public:
  explicit ComposeScreen(const ScreenContext& context)
      : Screen(context, TitleOf(context.route.screen)) {
    EnsureBurnerCss();
    MakeForm();
    other_ = Gtk::make_managed<Column>();
    other_->set_margin(16);
    sent_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*sent_, 4);
    read_->OnRetry([this] { Act([](const Compose& compose) { compose.refresh(); }); });
    other_->AddBlock(*read_);
    body_.set_vhomogeneous(false);
    body_.add(*ScrollingPage(*other_), "other");
    // a low window scrolls it all; a high one gives the words what is left
    auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
    scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    scroller->set_child(*form_);
    body_.add(*scroller, "form");
    SetBody(body_);
    read_->Show(ReadView{});
    MakeFoot();
  }

  void Connect() {
    const auto main = context().host.loops().main;
    compose_ = &Hold<Compose, ComposeSnapshot>(
        [this, alive = std::weak_ptr<bool>(alive_), main, route = route(), kept = kept_](
            const urnet::Sidecar& sidecar, const urnet::Api& api) {
          Compose compose = sidecar.openMailComposeViewController(api);
          if (!compose) return compose;
          // its edits count from one again, before its first snapshot is drawn
          main([this, alive] {
            if (!alive.expired()) StartAnew();
          });
          const std::string key = route.screen == place::kKept ? route.argument : kept->Get();
          if (!key.empty()) {
            // the Outbox has what was written, also under another Sidecar
            compose.continue_(key);
          } else if (route.screen == place::kReply) {
            compose.reply(route.argument);
          } else if (route.screen == place::kForward) {
            compose.forward(route.argument);
          } else if (route.screen == place::kFromLink) {
            compose.writeFromLink(PartOf(route.argument, 0),
                                  g_ascii_strtoll(PartOf(route.argument, 1).c_str(), nullptr, 10));
          } else {
            compose.write(route.argument);
          }
          return compose;
        },
        [this](const ComposeSnapshot* snapshot) { Draw(snapshot); });
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const ComposeSnapshot* snapshot) {
    if (!snapshot) {
      ShowForm(false);
      read_->Show(ViewOf(std::nullopt, {}));
      return;
    }
    const bool writes = snapshot->state == urnet::SidecarMailComposeStateForm;
    if (snapshot->quote) Quote(*snapshot->quote);
    // the Outbox holds what the person wrote, and nothing of a form they left as it came
    kept_->Set(snapshot->can_discard || snapshot->locked || snapshot->sent ? snapshot->key : "");
    SetTitle(snapshot->sent ? Say_(OutboxState(snapshot->sent->state).words)
             : snapshot->kind == urnet::SidecarMailComposeReply
                 ? Glib::ustring(T_("burner_reply", "Reply"))
             : snapshot->kind == urnet::SidecarMailComposeForward
                 ? Glib::ustring(T_("burner_forward", "Forward"))
                 : Glib::ustring(T_("burner_new_message", "New message")));
    DrawFields(*snapshot);
    if (writes) {
      DrawFoot(*snapshot);
      TakeFocus(*snapshot);
    } else {
      DrawOther(*snapshot);
    }
    ShowForm(writes);
    DrawBar(*snapshot, writes && snapshot->can_discard, snapshot->sent.has_value());
  }

 private:
  static Glib::ustring TitleOf(const std::string& screen) {
    if (screen == place::kReply) return T_("burner_reply", "Reply");
    if (screen == place::kForward) return T_("burner_forward", "Forward");
    return T_("burner_new_message", "New message");
  }

  void Act(std::function<void(const Compose&)> act) {
    if (compose_) compose_->Act(std::move(act));
  }

  // ---- the form ----
  void MakeForm() {
    form_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
    auto* fields = Gtk::make_managed<Column>();
    fields->set_margin(16);
    fields->SetUnder(0);
    fromLink_ = Line({T_("burner_from_link", "A link filled this in. Check it before you send it."),
                      Tone::Caution});
    fromLink_->set_margin_bottom(12);
    fields->AddBlock(*fromLink_);
    // before it is written, not after
    needsComputer_ = Line({T_("burner_compose_needs_computer",
                              "Sending to other people’s addresses needs a computer running ur, "
                              "with mail turned on."),
                           Tone::Neutral});
    needsComputer_->set_margin_bottom(12);
    fields->AddBlock(*needsComputer_);
    auto* card = fields->AddGroup();
    from_ = Gtk::make_managed<Row>(T_("burner_from", "From"));
    card->Add(*from_);
    from_->SetNoteLines(-1);
    to_ = std::make_unique<Recipients>(*card, T_("burner_to_label", "To"));
    cc_ = std::make_unique<Recipients>(*card, T_("burner_cc", "Cc"));
    bcc_ = std::make_unique<Recipients>(*card, T_("burner_bcc", "Bcc"));
    for (auto& [field, id] : Fields()) {
      field->typed.onEdit = [this, id = id](const std::string& text, int64_t number) {
        Act([id, text, number](const Compose& compose) {
          compose.setRecipientText(id, text, number);
        });
      };
      field->onEnter = [this, id = id] {
        Act([id](const Compose& compose) { compose.enterRecipients(id); });
      };
      field->onRemove = [this, id = id,
                         alive = std::weak_ptr<bool>(alive_)](const std::string& address) {
        // the press is over by then, and the page may be too
        if (alive.expired()) return;
        Act([id, address](const Compose& compose) { compose.removeRecipient(id, address); });
      };
    }
    subject_ = FlatEntry(T_("burner_subject", "Subject"));
    subject_->signal_changed().connect([this] { subjectText_.Typed(subject_->get_text()); });
    subject_->signal_activate().connect([this] { text_->grab_focus(); });
    subjectText_.fill = [this](const std::string& text) {
      if (subject_->get_text().raw() != text) subject_->set_text(text);
    };
    subjectText_.onEdit = [this](const std::string& text, int64_t number) {
      Act([text, number](const Compose& compose) { compose.setSubject(text, number); });
    };
    card->AddBlock(*Gtk::make_managed<FieldRow>(T_("burner_subject", "Subject"), *subject_));
    copies_ = MakeButton(ButtonKind::Text, {T_("burner_add_copies", "Cc and Bcc"), [this] {
                                              copiesAsked_ = true;
                                              ShowCopies(false);
                                              cc_->Focus();
                                            }});
    Flush(*copies_);
    copies_->set_margin_start(16);
    fields->AddBlock(*copies_);
    attach_ = MakeButton(ButtonKind::Text, {{}, [this] { Attach(); }});
    Flush(*attach_);
    attach_->set_margin_start(16);
    fields->AddBlock(*attach_);
    notPicked_ =
        Line({T_("burner_attach_failed", "A file couldn’t be attached. Try again."), Tone::Danger});
    notPicked_->set_margin_start(16);
    notPicked_->set_visible(false);
    fields->AddBlock(*notPicked_);
    attached_ = Gtk::make_managed<KeyedRows>();
    fields->AddCard(*attached_);
    notCopied_ = Gtk::make_managed<MessageCard>();
    notCopied_->Say(T_("burner_files_not_copied", "Some files that came with it couldn’t be copied."),
                    Action{T_("try_again", "Try again"), [this] {
                             Act([](const Compose& compose) { compose.copyFilesAgain(); });
                           }});
    notCopied_->set_visible(false);
    fields->AddCard(*notCopied_);
    gtk_box_append(form_->gobj(), Clamped(*fields));

    text_ = Gtk::make_managed<Gtk::TextView>();
    text_->add_css_class("ur-bn-text");
    text_->set_wrap_mode(Gtk::WrapMode::WORD_CHAR);
    text_->set_accepts_tab(false);
    text_->set_top_margin(16);
    text_->set_bottom_margin(8);
    text_->set_left_margin(32);
    text_->set_right_margin(32);
    shipped::SetAccessibleLabel(*text_, T_("burner_write", "Write your message"));
    text_->get_buffer()->signal_changed().connect([this] {
      const std::string text = text_->get_buffer()->get_text();
      hint_->set_visible(text.empty());
      bodyText_.Typed(text);
    });
    bodyText_.fill = [this](const std::string& text) {
      const auto buffer = text_->get_buffer();
      if (buffer->get_text().raw() == text) return;
      buffer->set_text(text);
      // an answer is written above what it answers
      buffer->place_cursor(buffer->begin());
    };
    bodyText_.onEdit = [this](const std::string& text, int64_t number) {
      Act([text, number](const Compose& compose) { compose.setText(text, number); });
    };
    auto* scroller = Gtk::make_managed<Gtk::ScrolledWindow>();
    scroller->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    scroller->set_min_content_height(kTextHeight);
    scroller->set_child(*text_);
    hint_ = Gtk::make_managed<Gtk::Label>(T_("burner_write", "Write your message"));
    hint_->add_css_class("ur-sc-body");
    hint_->add_css_class("ur-bn-hint");
    hint_->set_halign(Gtk::Align::START);
    hint_->set_valign(Gtk::Align::START);
    hint_->set_margin_top(16);
    hint_->set_margin_start(32);
    hint_->set_can_target(false);
    shipped::MarkDecorative(*hint_);
    auto* paper = Gtk::make_managed<Gtk::Overlay>();
    paper->set_child(*scroller);
    paper->add_overlay(*hint_);
    GtkWidget* clamped = Clamped(*paper);
    gtk_widget_set_vexpand(clamped, TRUE);
    gtk_box_append(form_->gobj(), clamped);

    auto* notes = Gtk::make_managed<Column>();
    notes->set_margin(16);
    keepsLine_ = notes->AddNote({});
    gtk_box_append(form_->gobj(), Clamped(*notes));
  }

  std::vector<std::pair<Recipients*, std::string>> Fields() const {
    return {{to_.get(), urnet::SidecarMailRecipientsTo},
            {cc_.get(), urnet::SidecarMailRecipientsCc},
            {bcc_.get(), urnet::SidecarMailRecipientsBcc}};
  }

  void StartAnew() {
    for (auto& [field, id] : Fields()) field->typed.Reset();
    subjectText_.Reset();
    bodyText_.Reset();
    focused_ = 0;
    quoted_.Forget();
  }

  void DrawFields(const ComposeSnapshot& snapshot) {
    const bool locked = snapshot.locked;
    to_->Show(snapshot.to, locked);
    cc_->Show(snapshot.cc, locked);
    bcc_->Show(snapshot.bcc, locked);
    subjectText_.Take(snapshot.subject);
    subject_->set_sensitive(!locked);
    bodyText_.Take(snapshot.text);
    text_->set_sensitive(!locked);
    ShowCopies(locked);
    DrawFrom(snapshot);
    fromLink_->set_visible(snapshot.from_link);
    needsComputer_->set_visible(snapshot.needs_computer);
    keptHere_ = snapshot.kept;
    keepsLine_->set_text(Say_(KeepsWords(snapshot.kept)));
    DrawAttached(snapshot);
  }

  // What goes along, and before one is chosen how much one message takes.
  void DrawAttached(const ComposeSnapshot& snapshot) {
    attach_->set_visible(snapshot.can_attach);
    const Glib::ustring attach = Format(T_("burner_attach_files", "Attach files (up to {})"),
                                        StoredSize(snapshot.files_max_byte_count));
    if (attach_->get_label() != attach) attach_->set_label(attach);
    if (!snapshot.can_attach) notPicked_->set_visible(false);
    notCopied_->set_visible(snapshot.can_copy_files_again);
    std::vector<KeyedRows::Item> rows;
    if (snapshot.files) {
      for (const auto& file : *snapshot.files) {
        rows.push_back(
            {file.id, StampOf(file) + (snapshot.locked ? "locked" : ""),
             [this, file, locked = snapshot.locked](Row& row) {
               row.SetTitle(TheirText(file.name));
               row.SetIcon("mail-attachment-symbolic");
               // one that is on its way, or missing, has no size and no format
               row.SetNote(file.reading   ? T_("burner_attach_adding", "Attaching…")
                           : file.missing ? T_("burner_attach_missing", "Not attached")
                                          : JoinFacts({file.format, StoredSize(file.byte_count)}));
               row.SetBusy(file.reading);
               if (file.reading || locked) {
                 row.SetValue({});
               } else {
                 row.SetAction({T_("remove", "Remove"), [this, id = file.id] {
                                  Act([id](const Compose& compose) { compose.removeFile(id); });
                                }});
               }
             }});
      }
    }
    attached_->Show(rows);
  }

  // The system's own dialog, and the sdk copies what was chosen beside the draft.
  void Attach() {
    auto* window = dynamic_cast<Gtk::Window*>(get_root());
    if (!window) return;
    notPicked_->set_visible(false);
    auto dialog = Gtk::FileDialog::create();
    dialog->set_title(attach_->get_label());
    dialog->open_multiple(*window, [this, dialog, alive = std::weak_ptr<bool>(alive_)](
                                       const Glib::RefPtr<Gio::AsyncResult>& result) {
      std::vector<Glib::RefPtr<Gio::File>> files;
      try {
        files = dialog->open_multiple_finish(result);
      } catch (const Glib::Error&) {
        return;  // closed without one
      }
      if (alive.expired()) return;
      for (const auto& file : files) {
        const std::string path = file ? file->get_path() : std::string();
        if (path.empty()) {  // no folder of this computer has it
          notPicked_->set_visible(true);
          Announce(*notPicked_, notPicked_->get_text());
          continue;
        }
        const std::string name = Glib::filename_display_basename(path);
        Act([name, path](const Compose& compose) { compose.attachFile(name, path); });
      }
    });
  }

  // Why the last file isn't attached, and what Send waits for; "" for nothing.
  static std::string AttachText(const ComposeSnapshot& snapshot) {
    const std::string name = InSentence(snapshot.attach_error_name);
    if (snapshot.attach_error_id == urnet::SidecarMailAttachTooLarge) {
      return Format(
          T_("burner_attach_too_large", "{0} isn’t attached. All files together can be up to {1}."),
          name, StoredSize(snapshot.files_max_byte_count));
    }
    if (snapshot.attach_error_id == urnet::SidecarMailAttachTooMany) {
      return Format(
          T_("burner_attach_too_many", "{0} isn’t attached. The maximum number of files is {1}."),
          name, CountText(snapshot.file_max_count));
    }
    if (!snapshot.attach_error_id.empty()) {
      return T_("burner_attach_failed", "A file couldn’t be attached. Try again.");
    }
    if (snapshot.files && std::any_of(snapshot.files->begin(), snapshot.files->end(),
                                      [](const auto& file) { return file.missing; })) {
      return T_("burner_attach_missing_help",
                "To send, remove each file that isn’t attached, or attach it again.");
    }
    return {};
  }

  void ShowCopies(bool locked) {
    const bool copies = copiesAsked_ || cc_->holds() || bcc_->holds();
    cc_->SetVisible(copies);
    bcc_->SetVisible(copies);
    copies_->set_visible(!copies && !locked);
  }

  // The address it goes out from. With more than one, a press chooses.
  void DrawFrom(const ComposeSnapshot& snapshot) {
    froms_ = snapshot.froms.value_or(std::vector<std::string>{});
    fromNow_ = snapshot.from;
    const bool chooses =
        !snapshot.locked && !snapshot.from_category &&
        (froms_.size() > 1 || (fromNow_.empty() && !froms_.empty()));
    // from any other address an answer would say who the person is
    from_->SetNote(snapshot.from_category
                       ? Format(T_("burner_reply_as_category",
                                   "Sent from {}. Your own address isn’t shown."),
                                AddressText(fromNow_))
                       : std::string());
    if (!drawnFrom_.Changes({fromNow_, chooses})) return;
    const Glib::ustring address = fromNow_.empty()
                                      ? Glib::ustring(T_("burner_choose_from", "Choose an address"))
                                      : Glib::ustring(AddressText(fromNow_));
    if (chooses) {
      from_->SetGo(address);
      from_->OnPress([this] { ChooseFrom(); });
    } else {
      from_->SetValue(address);
      from_->OnPress({});
    }
  }

  void ChooseFrom() {
    Sheet& sheet = choosing_.Open({}, *this, T_("burner_from", "From"));
    auto* card = Gtk::make_managed<Group>();
    for (const std::string& from : froms_) {
      auto* row = Gtk::make_managed<Row>(AddressText(from));
      row->ShowWhole();
      row->SetChoice(from == fromNow_);
      row->OnPress([this, from, &sheet] {
        Act([from](const Compose& compose) { compose.setFrom(from); });
        sheet.close();
      });
      card->Add(*row);
    }
    sheet.column().append(*card);
  }

  // Where the person writes first, once for each time the form is filled in.
  void TakeFocus(const ComposeSnapshot& snapshot) {
    if (focused_ == snapshot.start_number) return;
    focused_ = snapshot.start_number;
    if (snapshot.locked) return;
    const bool answers = snapshot.kind == urnet::SidecarMailComposeReply;
    // after the form is the page that shows
    Glib::signal_idle().connect_once(sigc::track_object(
        [this, answers] {
          if (answers) {
            text_->grab_focus();
          } else {
            to_->Focus();
          }
        },
        *this));
  }

  // The words above what is answered, in the person's language and for good. They go out with
  // the message, so they hold none of the marks for drawing.
  void Quote(const urnet::SidecarMailQuote& quote) {
    if (!quoted_.Changes(StampOf(quote))) return;
    const std::string sender = SanitizeExternalDisplayText(
        quote.sender_name.empty() ? quote.sender_address : quote.sender_name);
    const std::string line = quote.kind == urnet::SidecarMailComposeForward
                                 ? std::string(T_("burner_forwarded_line", "Forwarded message"))
                                 : urnw::Format(T_("burner_quote_line", "On {0}, {1} wrote:"),
                                                LocalDateTime(quote.time_millis / 1000), sender);
    Act([line](const Compose& compose) { compose.setQuoteLine(line); });
  }

  // ---- the bar and the foot ----
  void DrawBar(const ComposeSnapshot& snapshot, bool discards, bool went) {
    // where it is offered, whether Send asks to be sent once it is approved
    std::optional<bool> approved;
    if (snapshot.offers_send_when_approved && !went) approved = snapshot.send_when_approved;
    if (!drawnBar_.Changes({discards, went, approved})) return;
    SetBarAction(discards ? MakeIconButton("user-trash-symbolic", T_("burner_discard", "Discard"),
                                           [this] { AskDiscard(); })
                          : nullptr);
    std::vector<Action> menu;
    if (approved) {
      menu.push_back(
          {T_("burner_send_when_approved", "Send when approved"), [this, on = !*approved] {
             Act([on](const Compose& compose) { compose.setSendWhenApproved(on); });
           }});
      menu.back().checked = approved;
    }
    // only its line in the Outbox goes, and it stays sent
    if (went)
      menu.push_back({T_("burner_remove_outbox", "Remove from the Outbox"), [this] { Leave(); }});
    SetMenu(menu);
  }

  void AskDiscard() {
    Confirm(*this,
            {T_("burner_discard_title", "Discard this message?"), Say_(KeepsWords(keptHere_)),
             T_("burner_discard", "Discard"), true},
            [this, alive = std::weak_ptr<bool>(alive_)] {
              if (!alive.expired()) Leave();
            });
  }

  void Leave() {
    Act([](const Compose& compose) { compose.discard(); });
    // its own copy: going back takes this screen away
    const auto back = context().back;
    back();
  }

  void MakeFoot() {
    lines_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    linesScroller_ = Gtk::make_managed<Gtk::ScrolledWindow>();
    linesScroller_->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
    linesScroller_->set_propagate_natural_height(true);
    linesScroller_->set_max_content_height(kLinesHeight);
    linesScroller_->set_child(*lines_);
    sendFoot_.append(*linesScroller_);
    auto* acts = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    edit_ = MakeButton(ButtonKind::Secondary,
                       {T_("burner_edit_message", "Edit message"),
                        [this] { Act([](const Compose& compose) { compose.edit(); }); }});
    send_ = MakeButton(ButtonKind::Primary, {T_("burner_send", "Send"), [this] {
                                               Act([](const Compose& compose) { compose.send(); });
                                             }});
    acts->set_homogeneous(true);
    for (Gtk::Button* button : {edit_, send_}) {
      button->set_hexpand(true);
      acts->append(*button);
    }
    sendFoot_.append(*acts);
    cancelError_ = Line({{}, Tone::Danger});
    doneFoot_.append(*cancelError_);
    auto* after = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    after->set_homogeneous(true);
    cancel_ = MakeButton(ButtonKind::Secondary,
                         {T_("burner_cancel_send", "Cancel sending"),
                          [this] { Act([](const Compose& compose) { compose.cancelSend(); }); }});
    const Action sendAgain{T_("burner_send_again", "Send again"), [this] {
                             Act([](const Compose& compose) { compose.sendAgain(); });
                           }};
    again_ = MakeButton(ButtonKind::Secondary, sendAgain);
    againToo_ = MakeButton(ButtonKind::Text, sendAgain);
    auto* done = MakeButton(ButtonKind::Primary, {T_("done", "Done"), [back = context().back] {
                                                    const auto leave = back;
                                                    leave();
                                                  }});
    for (Gtk::Button* button : {cancel_, again_, done}) {
      button->set_hexpand(true);
      after->append(*button);
    }
    doneFoot_.append(*after);
    // under the two, for which alone a narrow window has room
    doneFoot_.append(*againToo_);
  }

  // Done, and beside it what the person can still do: take back what waits for a computer,
  // or write again to whoever never confirmed it.
  void DrawDone(const urnet::SidecarMailSent& sent) {
    std::string error;
    if (sent.cancel_error_id == "MAIL_NOT_WAITING")
      // a computer had it first
      error = T_("burner_cancel_send_late", "It isn’t waiting any more, so it can’t be canceled.");
    else if (!sent.cancel_error_id.empty())
      error = T_("burner_group_write_unknown", "Couldn’t confirm the change.");
    if (!error.empty() && cancelError_->get_text().raw() != error) Announce(*cancelError_, error);
    cancelError_->set_text(error);
    cancelError_->set_visible(!error.empty());
    const bool waits = sent.can_cancel || sent.cancelling;
    cancel_->set_visible(waits);
    SetButtonBusy(*cancel_, sent.cancelling);
    again_->set_visible(sent.can_send_again && !waits);
    againToo_->set_visible(sent.can_send_again && waits);
  }

  // What stands in the message's way, what the last try came to, and Send.
  void DrawFoot(const ComposeSnapshot& snapshot) {
    const Glib::ustring send = snapshot.waiting || snapshot.maybe_sent
                                   ? T_("burner_send_again", "Send again")
                                   : T_("burner_send", "Send");
    if (send_->get_label() != send) send_->set_label(send);
    SetButtonBusy(*send_, snapshot.sending);
    send_->set_sensitive(snapshot.can_send && !snapshot.sending);
    edit_->set_visible(snapshot.can_edit);

    struct Told {
      Said said;
      std::string more;
      bool again = false;
      bool anyway = false;  // sent before: the message can go a second time
      bool approvals = false;
    };
    std::vector<Told> told;
    if (snapshot.on_approval) {
      told.push_back({{T_("waiting_for_approval", "Waiting for approval"), Tone::Caution},
                      T_("burner_approval_sends", "Approving sends this message.")});
    } else if (snapshot.waiting) {
      told.push_back(
          {.said = {T_("waiting_for_approval", "Waiting for approval"), Tone::Caution},
           .more = T_("burner_waiting_line",
                      "Nothing was sent yet. After you approve it there, send it again."),
           .approvals = true});
    } else if (snapshot.refused && snapshot.sent_before_ms != 0) {
      told.push_back({{Format(T_("mail_sent_before",
                                 "Not sent now. This same message was sent on {}."),
                              InOwnDigits(LocalDateTime(snapshot.sent_before_ms / 1000))),
                       Tone::Danger},
                      {},
                      false,
                      true});
    } else if (snapshot.again) {
      // that this try sent nothing is sure here
      if (snapshot.refused && snapshot.error_id == kMailBusy)
        told.push_back({{SendRefusalText(snapshot.error_id), Tone::Caution}, {}});
      else if (snapshot.refused)
        told.push_back({{T_("burner_not_sent", "Not sent"), Tone::Danger},
                        SendRefusalText(snapshot.error_id)});
      told.push_back({{T_("burner_send_again_twice", "It could arrive twice."), Tone::Caution}, {}});
    } else if (snapshot.maybe_sent) {
      told.push_back({{T_("burner_maybe_sent",
                          "This may have been sent already. Look in Sent before you send it "
                          "again."),
                       Tone::Caution},
                      {}});
    } else if (snapshot.refused && snapshot.error_id == kMailBusy) {
      told.push_back({{SendRefusalText(snapshot.error_id), Tone::Caution}, {}});
    } else if (snapshot.refused) {
      told.push_back(
          {{T_("burner_not_sent", "Not sent"), Tone::Danger}, SendRefusalText(snapshot.error_id)});
    }
    for (const auto* field : {&snapshot.to, &snapshot.cc, &snapshot.bcc}) {
      if (!*field || !(*field)->entered) continue;
      for (const auto& recipient : *(*field)->entered) {
        if (!recipient.bad) continue;
        told.push_back({{Format(T_("burner_bad_address", "Check this address: {}"),
                                AddressText(recipient.address)),
                         Tone::Danger},
                        {}});
      }
    }
    if (snapshot.too_many) {
      told.push_back({{Format(T_("burner_too_many", "Too many addresses. The most is {}."),
                              CountText(snapshot.recipient_max_count)),
                       Tone::Danger},
                      {}});
    }
    if (const std::string attach = AttachText(snapshot); !attach.empty()) {
      told.push_back({{attach, Tone::Danger}, {}});
    }
    if (snapshot.text_full)
      told.push_back({{T_("burner_text_full",
                          "That’s too long for one message. What you just added wasn’t kept."),
                       Tone::Danger},
                      {}});
    if (snapshot.lines) {
      for (const auto& line : *snapshot.lines) told.push_back({SendLineText(line), {}});
    }
    if (snapshot.check_failed) {
      told.push_back(
          {snapshot.check_refused
               ? Said{T_("burner_check_message_refused", "This can’t be sent as it is."),
                      Tone::Danger}
               : Said{T_("burner_check_message_failed", "This message couldn’t be checked."),
                      Tone::Caution},
           {},
           true});
    }
    std::string stamp;
    for (const Told& line : told) stamp += line.said.first + "\n" + line.more + "\n";
    if (!drawnLines_.Changes(stamp)) return;
    while (auto* child = lines_->get_first_child()) lines_->remove(*child);
    for (const Told& line : told) {
      auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
      auto* words = Line(line.said);
      box->append(*words);
      if (!line.more.empty()) box->append(*Line({line.more, Tone::Neutral}));
      if (line.approvals) {
        auto* approvals =
            ToApprovals([this] { this->context().open(Route{"pending_approvals"}); });
        Flush(*approvals);
        box->append(*approvals);
      }
      if (line.again) {
        auto* again = MakeButton(ButtonKind::Text,
                                 {T_("try_again", "Try again"), [this] {
                                    Act([](const Compose& compose) { compose.checkAgain(); });
                                  }});
        Flush(*again);
        box->append(*again);
      }
      if (line.anyway) {
        auto* anyway = MakeButton(ButtonKind::Text,
                                  {T_("mail_send_again_anyway", "Send again"), [this] {
                                     Act([](const Compose& compose) { compose.sendAnyway(); });
                                   }});
        Flush(*anyway);
        anyway->set_halign(Gtk::Align::START);
        box->append(*anyway);
      }
      lines_->append(*box);
    }
    linesScroller_->set_visible(!told.empty());
    if (!told.empty()) Announce(*lines_, told.front().said.first);
  }

  static Gtk::Label* Line(const Said& said) {
    auto* label = Gtk::make_managed<Gtk::Label>(said.first);
    label->add_css_class("ur-sc-detail");
    label->set_xalign(0);
    WrapWhole(*label);
    SetTone(*label, said.second);
    return label;
  }

  void ShowForm(bool writes) {
    body_.set_visible_child(writes ? "form" : "other");
    const int foot = writes ? 1 : wentOut_ ? 2 : 0;
    if (drawnFoot_.Changes(foot))
      SetFoot(foot == 1 ? &sendFoot_ : foot == 2 ? &doneFoot_ : nullptr);
  }

  // ---- what stands in place of the form ----
  void DrawOther(const ComposeSnapshot& snapshot) {
    wentOut_ = snapshot.sent.has_value();
    if (snapshot.sent) {
      read_->Show(ReadView{ReadBody::Content, {}, false, Staleness::None, 0});
      DrawSent(*snapshot.sent);
      DrawDone(*snapshot.sent);
      return;
    }
    if (snapshot.state == urnet::SidecarMailComposeStateGone) {
      read_->ShowMessage(T_("burner_gone", "This message isn’t here any more."));
    } else if (snapshot.state == urnet::SidecarMailComposeStateNoAddress) {
      read_->ShowMessage(T_("burner_no_from", "You have no address to write from yet."));
    } else if (const std::string blocked = ReplyBlockedText(snapshot.state); !blocked.empty()) {
      read_->ShowMessage(blocked);
    } else {
      ReadWords words;
      words.empty = T_("burner_gone", "This message isn’t here any more.");
      words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
      if (snapshot.read && snapshot.read->error_id == urnet::SidecarMailErrorNoMail) {
        words.unavailable = T_("burner_not_ready", "Mail isn’t ready on this device yet.");
      }
      ReadView view = ViewOf(snapshot.read, words);
      // what was read is about to be a form
      if (view.body == ReadBody::Content) view = ReadView{};
      read_->Show(view);
    }
  }

  // What became of a message that went out, a row for each domain and one for the
  // people of the network.
  void DrawSent(const urnet::SidecarMailSent& sent) {
    if (!drawnSent_.Changes(StampOf(sent))) return;
    // these stay, with what the person was choosing in them
    for (const auto& [domain, allow] : allows_)
      if (auto* parent = dynamic_cast<Gtk::Box*>(allow->get_parent())) parent->remove(*allow);
    sent_->Clear();
    auto* about = sent_->AddGroup();
    const std::string subject = TheirText(sent.subject);
    auto* row =
        Gtk::make_managed<Row>(subject.empty() ? T_("burner_no_subject", "No subject") : subject);
    row->SetNote(Format(T_("burner_sent_from", "from {}"), AddressText(sent.from)));
    about->Add(*row);

    auto* outcomes = MakeInner();
    auto* read = Gtk::make_managed<ReadBox>(*outcomes, 2);
    ReadWords words;
    words.empty = words.failed = words.unavailable = T_("burner_outcomes_failed",
                                                        "What became of it can’t be read right "
                                                        "now.");
    read->Show(ViewOf(sent.read, words));
    read->OnRetry([this] { Act([](const Compose& compose) { compose.retryOutcomes(); }); });
    sent_->AddBlock(*read);
    auto* card = outcomes->AddGroup();
    if (sent.domains) {
      for (const auto& domain : *sent.domains) {
        const bool named = domain.recipients && !domain.recipients->empty();
        // the label stays with the message (DESIGN.md I-11)
        auto* outcome =
            Outcome(named ? *domain.recipients : std::vector<std::string>{domain.domain}, {},
                    OutcomeText(domain), domain.readable);
        if (domain.can_allow) outcome->append(AllowFor(domain.domain));
        card->AddBlock(*outcome);
      }
    }
    if (sent.inside && !sent.inside->empty()) {
      card->AddBlock(*Outcome(
          *sent.inside, T_("burner_inside", "Inside your network"),
          sent.inside_delivered
              ? Said{T_("burner_inside_delivered", "Delivered"), Tone::Good}
              : Said{T_("burner_inside_unsure", "Burner can’t tell yet which of them got it."),
                     Tone::Neutral},
          false));
    }
    card->set_visible(card->get_first_child() != nullptr);
  }

  // One for each domain that the person may allow, for as long as the page shows the message.
  Gtk::Widget& AllowFor(const std::string& domain) {
    auto& allow = allows_[domain];
    if (!allow)
      allow = std::make_unique<AllowDomain>(context(), domain, [this, domain] {
        Act([domain](const Compose& compose) { compose.sendToAllowed(domain); });
      });
    return *allow;
  }

  static Gtk::Box* Outcome(const std::vector<std::string>& recipients, const std::string& lead,
                              const Said& said, bool readable) {
    auto* box = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
    for (const std::string& address : recipients) {
      auto* label = Line({AddressText(address), Tone::Neutral});
      label->remove_css_class("ur-sc-detail");
      label->add_css_class("ur-sc-body");
      box->append(*label);
    }
    if (!lead.empty()) box->append(*Line({lead, Tone::Neutral}));
    box->append(*Line(said));
    if (readable)
      box->append(*Line(
          {T_("burner_outcome_readable", "Readable by an active URnetwork edge"), Tone::Caution}));
    return box;
  }

  ControllerHolder<Compose, ComposeSnapshot>* compose_ = nullptr;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  // where the message is, for the next controller to go on with it
  const std::shared_ptr<SharedText> kept_ = std::make_shared<SharedText>();

  Gtk::Stack body_;
  Gtk::Box* form_ = nullptr;
  Row* from_ = nullptr;
  std::unique_ptr<Recipients> to_, cc_, bcc_;
  Gtk::Entry* subject_ = nullptr;
  Numbered subjectText_;
  Gtk::Button* copies_ = nullptr;
  Gtk::TextView* text_ = nullptr;
  Numbered bodyText_;
  Gtk::Label* hint_ = nullptr;
  Gtk::Widget* needsComputer_ = nullptr;
  Gtk::Label* fromLink_ = nullptr;
  Gtk::Button* attach_ = nullptr;
  MessageCard* notCopied_ = nullptr;
  Gtk::Label* notPicked_ = nullptr;
  KeyedRows* attached_ = nullptr;
  Gtk::Label* keepsLine_ = nullptr;
  bool keptHere_ = false;
  Column* other_ = nullptr;
  Column* sent_ = nullptr;
  std::map<std::string, std::unique_ptr<AllowDomain>> allows_;
  ReadBox* read_ = nullptr;
  Gtk::Box sendFoot_{Gtk::Orientation::VERTICAL, 12};
  Gtk::Box doneFoot_{Gtk::Orientation::VERTICAL, 12};
  Gtk::Label* cancelError_ = nullptr;
  Gtk::Button* cancel_ = nullptr;
  Gtk::Button* again_ = nullptr;
  Gtk::Button* againToo_ = nullptr;
  Gtk::Box* lines_ = nullptr;
  Gtk::ScrolledWindow* linesScroller_ = nullptr;
  Gtk::Button* send_ = nullptr;
  Gtk::Button* edit_ = nullptr;
  SheetSlot<Sheet> choosing_;

  std::vector<std::string> froms_;
  std::string fromNow_;
  bool copiesAsked_ = false;
  bool wentOut_ = false;
  int64_t focused_ = 0;
  Drawn<std::pair<std::string, bool>> drawnFrom_;
  Drawn<std::tuple<bool, bool, std::optional<bool>>> drawnBar_;
  Drawn<std::string> drawnLines_;
  Drawn<std::string> drawnSent_;
  Drawn<std::string> quoted_;
  Drawn<int> drawnFoot_;
};

}  // namespace

Screen* MakeCompose(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<ComposeScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewCompose(const ScreenContext& context, const std::string& compose) {
  auto* screen = Gtk::make_managed<ComposeScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<ComposeSnapshot>(compose);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
