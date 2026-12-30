// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/FileLinks.hpp"

#include <cstdint>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/Kit.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::account {
namespace {

std::string ErrorText(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarFileLinkErrorOffline)
    return T_("filelink_error_offline", "This device isn’t connected yet. Try again in a moment.");
  if (id == urnet::SidecarFileLinkErrorFileChanged)
    return T_("filelink_error_file_changed",
              "The file changed while its link was being made. Try again.");
  if (id == urnet::SidecarFileLinkErrorNoFile)
    return T_("filelink_error_no_file", "This file can’t be read");
  if (id == urnet::SidecarFileLinkErrorNoSpace)
    return T_("filelink_error_no_space", "There isn’t enough space on this device");
  if (id == urnet::SidecarFileLinkErrorNoLink)
    return T_("filelink_error_no_link",
              "That isn’t a file link. Copy the whole link and paste it again.");
  if (id == urnet::SidecarFileLinkErrorOtherNetwork)
    return T_("filelink_error_other_network",
              "This link is from another network. It only works for devices in that network.");
  if (id == urnet::SidecarFileLinkErrorNotAllowed)
    return T_("filelink_error_not_allowed",
              "Your network’s rules don’t let this device open the link");
  if (id == urnet::SidecarFileLinkErrorNotServed)
    return T_("filelink_error_not_served",
              "The device that shares this file isn’t online, or the link has ended");
  if (id == urnet::SidecarFileLinkErrorEnded)
    return T_("filelink_error_ended", "This link has ended, or part of it is missing");
  if (id == urnet::SidecarFileLinkErrorSpent)
    return T_("filelink_error_spent",
              "This link has been used as often as it can be. Ask for a new one.");
  if (id == urnet::SidecarFileLinkErrorChanged)
    return T_("filelink_error_changed",
              "The file was changed after it was shared. Ask for a new link.");
  if (id == urnet::SidecarFileLinkErrorCutOff)
    return T_("filelink_error_cut_off",
              "The connection ended. Try again to continue where it stopped.");
  if (id == urnet::SidecarFileLinkErrorExists)
    return T_("filelink_error_exists",
              "There’s already a file with this name. Choose another name.");
  return T_("filelink_error_failed", "That didn’t work. Try again.");
}

// Whether the same call may go better the next time.
bool GoesAgain(const std::string& id) {
  for (const char* again : {urnet::SidecarFileLinkErrorOffline, urnet::SidecarFileLinkErrorCutOff,
                            urnet::SidecarFileLinkErrorNotServed, urnet::SidecarFileLinkErrorFailed,
                            urnet::SidecarFileLinkErrorFileChanged}) {
    if (id == again) return true;
  }
  return false;
}

std::string LeftText(int64_t left) {
  return left < 0 ? std::string(T_("filelink_uses_any", "Any number of times"))
                  : Format(T_("filelink_left", "{} left"), CountText(left));
}

std::string UntilText(int64_t atMillis) {
  return atMillis <= 0 ? std::string()
                       : Format(T_("bot_thr_until", "Until {}"), DayAndTime(atMillis));
}

std::string NameOf(const std::string& path) { return path.substr(path.rfind('/') + 1); }

// A string that is given up is written over first.
void Wipe(std::string& text) {
  for (volatile char& letter : text) letter = 0;
  text.clear();
}

void Empty(Gtk::Box& box) {
  while (Gtk::Widget* child = box.get_first_child()) box.remove(*child);
}

Gtk::Box& MakeFoot(const std::vector<Gtk::Button*>& buttons) {
  auto* foot = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  foot->set_homogeneous(true);
  for (Gtk::Button* button : buttons) {
    button->set_hexpand(true);
    WrapButton(*button);
    foot->append(*button);
  }
  return *foot;
}

Option OptionOf(int64_t value, const Glib::ustring& label) {
  return {std::to_string(value), label};
}

}  // namespace

// ---- a new link --------------------------------------------------------------------------

class FileLinks::MakeSheet {
 public:
  MakeSheet(FileLinks& links, std::string path)
      : links_(links),
        path_(std::move(path)),
        sheet_(links.over_, T_("filelink_make", "Share by link"), [this] {
          // the text of the link is forgotten, and the link works on
          links_.Act([](const Controller& c) { c.closeMade(); });
        }) {}

  LiveSheet& sheet() { return sheet_; }

  void Show(const Snapshot& now) {
    const std::string& step = now.make_step_id;
    if (step.empty() && told_) {
      // the controller forgot it, so there is nothing to copy any more
      sheet_.Finish();
      return;
    }
    told_ = !step.empty();
    if (step == urnet::SidecarFileLinkStepDone) {
      if (std::exchange(made_, true)) return;
      Empty(sheet_.column());
      DrawMade(now);
      return;
    }
    if (!button_) DrawAsk();
    const bool runs = step == urnet::SidecarFileLinkStepRuns;
    const bool failed = step == urnet::SidecarFileLinkStepFailed;
    choices_->set_sensitive(!runs);
    const std::string says = runs     ? T_("filelink_making", "Preparing the file…")
                             : failed ? ErrorText(now.make_error_id)
                                      : std::string();
    if (!says.empty() && says != why_->get_text().raw()) Announce(sheet_, says);
    why_->Show(says);
    SetButtonBusy(*button_, runs);
    // a file that can't be read stays so at the next press
    button_->set_sensitive(!runs &&
                           !(failed && now.make_error_id == urnet::SidecarFileLinkErrorNoFile));
  }

 private:
  void DrawAsk() {
    Gtk::Box& words = sheet_.column();
    auto* file = Gtk::make_managed<Group>();
    auto* row = Gtk::make_managed<Row>(Outside(NameOf(path_)));
    row->ShowWhole();
    file->Add(*row);
    words.append(*file);
    words.append(*MakeParagraph(T_("filelink_who", "For people and devices in your network")));
    words.append(*MakeParagraph(links_.WhileText()));
    words.append(*MakeNote(
        T_("filelink_keep_file", "If you change or move the file, the link stops working")));

    choices_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    const Glib::ustring uses = T_("filelink_uses", "How often it can be opened");
    AddChoice(uses,
              {OptionOf(urnet::SidecarFileLinkUsesOnce, T_("filelink_uses_once", "Once")),
               OptionOf(urnet::SidecarFileLinkUsesTen, T_("filelink_uses_ten", "10 times")),
               OptionOf(urnet::SidecarFileLinkUsesAny,
                        T_("filelink_uses_any", "Any number of times"))},
              useCount_);
    const Glib::ustring ends = T_("filelink_ends", "How long it works");
    AddChoice(ends,
              {OptionOf(urnet::SidecarFileLinkHour, T_("filelink_hour", "1 hour")),
               OptionOf(urnet::SidecarFileLinkDay, T_("filelink_day", "24 hours")),
               OptionOf(urnet::SidecarFileLinkWeek, T_("filelink_week", "7 days")),
               OptionOf(urnet::SidecarFileLinkThirtyDay, T_("filelink_month", "30 days"))},
              expiresMillis_);
    words.append(*choices_);
    why_ = Gtk::make_managed<Why>();
    words.append(*why_);

    button_ = MakeButton(
        ButtonKind::Primary, {T_("filelink_make_button", "Make link"), [this] {
                                links_.Act([path = path_, uses = useCount_,
                                            millis = expiresMillis_](const Controller& c) {
                                  c.makeLink(path, NameOf(path), uses, millis);
                                });
                              }});
    sheet_.SetFoot(MakeFoot(
        {MakeButton(ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { sheet_.close(); }}),
         button_}));
  }

  void AddChoice(const Glib::ustring& name, std::vector<Option> options, int64_t& value) {
    choices_->append(*MakeSectionTitle(name));
    auto* choice = Gtk::make_managed<Choice>(
        name, std::move(options), [&value](const std::string& id) { value = std::stoll(id); });
    choice->Set(std::to_string(value));
    choices_->append(*choice);
  }

  void DrawMade(const Snapshot& now) {
    const Glib::ustring made = T_("filelink_made", "Your link is ready");
    sheet_.SetHeading(made);
    // the link is shown only now: until it was copied only Done closes the sheet
    sheet_.SetGivesOnce();
    Gtk::Box& words = sheet_.column();
    words.append(*MakeParagraph(
        T_("filelink_made_line",
           "Anyone in your network who has this link can get the file. It’s shown only now.")));
    words.append(*MakeParagraph(
        T_("filelink_made_how",
           "To get the file, they go to Bridge in their app and choose Open a link")));
    const int64_t uses = now.made_use_count;
    words.append(*MakeNote(JoinFacts(
        {uses == urnet::SidecarFileLinkUsesAny    ? T_("filelink_uses_any", "Any number of times")
         : uses == urnet::SidecarFileLinkUsesOnce ? T_("filelink_uses_once", "Once")
                                                  : LeftText(uses),
         UntilText(now.made_ends_at_millis)})));
    words.append(*MakeNote(links_.WhileText()));
    sheet_.SetFoot(MakeFoot(
        {MakeButton(ButtonKind::Secondary, {T_("done", "Done"), [this] { sheet_.close(); }}),
         MakeButton(ButtonKind::Primary,
                    {T_("vless_copy_link", "Copy link"), [this] { links_.CopyMade(); }})}));
    Announce(sheet_, made);
  }

  FileLinks& links_;
  const std::string path_;
  int64_t useCount_ = urnet::SidecarFileLinkUsesOnce;
  int64_t expiresMillis_ = urnet::SidecarFileLinkDay;
  bool told_ = false;  // the controller has a step of it
  bool made_ = false;
  LiveSheet sheet_;
  // the sheet's, while it asks
  Gtk::Box* choices_ = nullptr;
  Why* why_ = nullptr;
  Gtk::Button* button_ = nullptr;
};

// ---- a link from somebody ----------------------------------------------------------------

class FileLinks::OpenSheet {
 public:
  explicit OpenSheet(FileLinks& links)
      : links_(links), sheet_(links.over_, T_("filelink_open", "Open a link"), [this] {
          Forget();
          // what came of a file that isn't whole goes, and a saved one stays
          links_.Act([](const Controller& c) { c.closeOpened(); });
        }) {}
  ~OpenSheet() { Forget(); }

  LiveSheet& sheet() { return sheet_; }

  void Show(const Snapshot& now) {
    const std::string& step = now.open_step_id;
    if (step.empty() && told_) {
      Forget();
      sheet_.Finish();
      return;
    }
    told_ = !step.empty();
    const bool runs = step == urnet::SidecarFileLinkStepRuns;
    const bool done = step == urnet::SidecarFileLinkStepDone;
    const Part part = done ? Part::Done : runs ? Part::Runs : Part::Ask;
    if (part != part_) {
      part_ = part;
      if (field_) typed_ = Typed();
      field_ = nullptr;
      progress_ = nullptr;
      Empty(sheet_.column());
      if (done) {
        DrawDone();
      } else if (runs) {
        DrawRuns();
      } else {
        DrawAsk();
      }
    }
    if (runs) {
      const int64_t total = now.open_total_byte_count;
      progress_->Show(
          total > 0 ? ProgressOfCount(now.open_byte_count, 0, total) : ProgressBar{},
          total > 0 ? Format(T_("program_status_progress_count", "{0} of {1}"),
                             StoredSize(now.open_byte_count), StoredSize(total))
                    : std::string(),
          T_("filelink_getting", "Getting the file…"));
    } else if (!done) {
      const bool failed = step == urnet::SidecarFileLinkStepFailed;
      again_ = failed && !path_.empty() && GoesAgain(now.open_error_id);
      Say(failed ? ErrorText(now.open_error_id) : std::string());
      DrawButton();
    }
  }

 private:
  enum class Part { None, Ask, Runs, Done };

  std::string Typed() const { return gtk_editable_get_text(GTK_EDITABLE(field_->gobj())); }
  void Say(const std::string& text) {
    if (!text.empty() && text != why_->get_text().raw()) Announce(sheet_, text);
    why_->Show(text);
  }

  void DrawAsk() {
    Gtk::Box& words = sheet_.column();
    const Glib::ustring name = T_("filelink_paste", "Paste the link here");
    words.append(*MakeSectionTitle(name));
    // dots, and nothing for an input method, a spell check or a password manager to keep
    field_ = MakeSecretEntry(name);
    gtk_editable_set_text(GTK_EDITABLE(field_->gobj()), typed_.c_str());
    Wipe(typed_);
    field_->property_text().signal_changed().connect([this] {
      if (!field_) return;
      // another link goes to a place of its own
      path_.clear();
      again_ = false;
      DrawButton();
    });
    words.append(*field_);
    words.append(*MakeNote(
        T_("filelink_name_line",
           "The link doesn’t say what the file is called. Ask who sent it if you’re not sure.")));
    why_ = Gtk::make_managed<Why>();
    words.append(*why_);
    button_ = MakeButton(ButtonKind::Primary, {T_("filelink_get", "Get the file"), [this] {
                                                 if (again_) {
                                                   Get();
                                                 } else {
                                                   PickPlace();
                                                 }
                                               }});
    sheet_.SetFoot(MakeFoot(
        {MakeButton(ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { sheet_.close(); }}),
         button_}));
    field_->grab_focus();
  }

  void DrawRuns() {
    sheet_.column().append(*MakeParagraph(Outside(NameOf(path_))));
    progress_ = Gtk::make_managed<Progress>();
    sheet_.column().append(*progress_);
    sheet_.SetFoot(MakeFoot({MakeButton(ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] {
                                                                  sheet_.close();
                                                                }})}));
  }

  void DrawDone() {
    Forget();
    const Glib::ustring got = T_("filelink_got", "File saved");
    sheet_.SetHeading(got);
    sheet_.column().append(*MakeParagraph(Outside(NameOf(path_))));
    sheet_.SetFoot(MakeFoot(
        {MakeButton(ButtonKind::Primary, {T_("done", "Done"), [this] { sheet_.close(); }})}));
    Announce(sheet_, got);
  }

  void DrawButton() {
    button_->set_label(again_ ? T_("try_again", "Try again")
                              : T_("filelink_get", "Get the file"));
    std::string text = Typed();
    button_->set_sensitive(urnet::sidecarIsFileLink(text));
    Wipe(text);
  }

  // The name and the place are the person's. A file that stands there is never replaced,
  // whatever the dialog asked, and then they choose another name.
  void PickPlace() {
    const auto dialog = Gtk::FileDialog::create();
    dialog->set_title(T_("filelink_name", "Save as"));
    dialog->save(sheet_, [this, dialog, alive = std::weak_ptr<bool>(alive_)](
                             const Glib::RefPtr<Gio::AsyncResult>& result) {
      Glib::RefPtr<Gio::File> place;
      try {
        place = dialog->save_finish(result);
      } catch (const Glib::Error&) {
        return;  // closed without a choice
      }
      if (alive.expired() || !field_ || !place) return;
      path_ = place->get_path();
      if (path_.empty()) {
        // a place that is no folder of this computer
        Say(ErrorText(urnet::SidecarFileLinkErrorFailed));
        return;
      }
      Get();
    });
  }

  void Get() {
    links_.Act([text = Typed(), path = path_](const Controller& c) { c.openLink(text, path); });
  }

  void Forget() {
    if (field_) gtk_editable_set_text(GTK_EDITABLE(field_->gobj()), "");
    Wipe(typed_);
  }

  FileLinks& links_;
  std::string path_;   // where it goes, "" until the person chose
  std::string typed_;  // while the field is away for the progress
  Part part_ = Part::None;
  bool told_ = false;
  bool again_ = false;  // the button sends the same call again
  LiveSheet sheet_;
  // the sheet's own, by what it shows
  Gtk::PasswordEntry* field_ = nullptr;
  Why* why_ = nullptr;
  Gtk::Button* button_ = nullptr;
  Progress* progress_ = nullptr;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

// ---- under Bridge's devices --------------------------------------------------------------

FileLinks::FileLinks(Gtk::Widget& over, Host& host, Column& into) : over_(over), host_(host) {
  title_ = into.AddTitle(T_("filelink_title", "File links"));
  into.AddBlock(read_);
  into.AddCard(failed_);
  into.AddCard(rows_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  Show(nullptr);
}

FileLinks::~FileLinks() = default;

void FileLinks::Act(std::function<void(const Controller&)> act) {
  if (holder_) holder_->Act(std::move(act));
}

// How long a link of this computer works beside the time it was given.
std::string FileLinks::WhileText() const {
  return host_.state().inApp ? T_("filelink_while_app_runs", "It works while this app is running")
                             : T_("filelink_while_computer",
                                  "It works while this computer is on and connected");
}

void FileLinks::Show(const Snapshot* snapshot) {
  shown_ = snapshot ? *snapshot : Snapshot{};
  title_->set_visible(snapshot != nullptr);
  if (!snapshot) {
    read_.set_visible(false);
    failed_.Show("");
    rows_.Show({}, {});
    make_.reset();
    open_.reset();
    return;
  }
  const ReadView view = ReadViewFor(snapshot, ReadWords{});
  read_.Show(view);
  // without any links the two ways in are there all the same
  const bool reads = view.body == ReadBody::Content;
  // with nothing to say it isn't there, and leaves no room under the title
  read_.set_visible(view.body == ReadBody::Message ||
                    (reads && view.stale != Staleness::None));
  const auto& links = ValuesOf(snapshot->links);
  std::vector<std::string> keys{"make", "open"};
  if (reads) {
    for (const auto& link : links) keys.push_back("link " + link.id);
  }
  rows_.Show(keys, [&](Row& row, size_t at) {
    if (1 < at) {
      DrawLink(row, links[at - 2]);
      return;
    }
    const bool makes = at == 0;
    row.SetTitle(makes ? T_("filelink_make", "Share by link")
                       : T_("filelink_open", "Open a link"));
    row.SetNote(makes ? T_("filelink_row", "Share a file with people and devices in your network")
                      : "");
    row.SetGo();
    row.OnPress([this, makes] {
      if (makes) {
        PickFile();
      } else {
        open_ = std::make_unique<OpenSheet>(*this);
        open_->Show(shown_);
        open_->sheet().present();
      }
    });
  });
  failed_.Show(ErrorText(problem_.empty() ? snapshot->end_error_id : problem_));
  if (make_) make_->Show(*snapshot);
  if (open_) open_->Show(*snapshot);
}

void FileLinks::DrawLink(Row& row, const urnet::SidecarFileLink& link) {
  row.ShowWhole();
  row.SetNoteLines(-1);
  if (link.unread) {
    row.SetTitle(T_("filelink_unread", "This link can’t be read and no longer works"));
    row.SetNote("");
  } else {
    row.SetTitle(Outside(link.name));
    row.SetNote(JoinFacts(
        {LeftText(link.use_left_count), UntilText(link.ends_at_millis),
         link.serving ? "" : T_("filelink_waiting", "Waiting for a connection")}));
  }
  row.SetAction({T_("filelink_end", "End link"), [this, id = link.id] {
                   Confirm(over_,
                           {T_("filelink_end_title", "End this link?"),
                            T_("filelink_end_line",
                               "Nobody can open it any more. If someone is getting the file now, "
                               "that stops. What they already have, they keep."),
                            T_("filelink_end", "End link"), true},
                           [this, alive = std::weak_ptr<bool>(alive_), id] {
                             if (!alive.expired())
                               Act([id](const Controller& c) { c.endLink(id); });
                           });
                 }});
  row.SetBusy(link.ending);
}

void FileLinks::PickFile() {
  auto* window = dynamic_cast<Gtk::Window*>(over_.get_root());
  if (!window) return;
  const auto dialog = Gtk::FileDialog::create();
  dialog->set_title(T_("filelink_choose", "Choose a file"));
  dialog->open(*window, [this, dialog, alive = std::weak_ptr<bool>(alive_)](
                            const Glib::RefPtr<Gio::AsyncResult>& result) {
    Glib::RefPtr<Gio::File> file;
    try {
      file = dialog->open_finish(result);
    } catch (const Glib::Error&) {
      return;  // closed without a choice
    }
    if (alive.expired() || !file) return;
    const std::string path = file->get_path();
    // a place on another machine has no path here
    problem_ = path.empty() ? urnet::SidecarFileLinkErrorNoFile : "";
    failed_.Show(ErrorText(problem_));
    if (path.empty()) return;
    make_ = std::make_unique<MakeSheet>(*this, path);
    make_->Show(shown_);
    make_->sheet().present();
  });
}

// To the clipboard alone, marked as a secret.
void FileLinks::CopyMade() {
  Act([this, main = host_.loops().main, alive = std::weak_ptr<bool>(alive_)](const Controller& c) {
    main([this, alive, text = c.getMadeLink()]() mutable {
      if (!alive.expired() && make_ && !text.empty() && CopyText(make_->sheet(), text, true))
        make_->sheet().Taken();
      Wipe(text);
    });
  });
}

#ifdef UR_DEVELOPER_SHELL
void FileLinks::ShowMakeSample(const Snapshot& sample) {
  Show(&sample);
  make_ = std::make_unique<MakeSheet>(*this, "/home/sam/Quarterly report.pdf");
  make_->Show(sample);
  make_->sheet().present();
}

void FileLinks::ShowOpenSample(const Snapshot& sample) {
  Show(&sample);
  open_ = std::make_unique<OpenSheet>(*this);
  open_->Show(sample);
  open_->sheet().present();
}
#endif

}  // namespace urnw::sidecar::account
