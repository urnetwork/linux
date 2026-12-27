// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/kept/KeptScreen.hpp"

#include <utility>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/bot/git/GitWords.hpp"
#include "sidecar/bot/kept/KeptRules.hpp"

namespace urnw::sidecar::bot {
namespace {

using Controller = urnet::SidecarKeptViewController;
using Snapshot = urnet::SidecarKeptSnapshot;
using Folder = urnet::SidecarKeptFolder;
using Repository = urnet::SidecarKeptRepository;

static_assert(std::string_view(urnet::SidecarKeptPushes) == "pushes" &&
              std::string_view(urnet::SidecarKeptNoticeDeleted) == "deleted");

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

std::string FolderName(const Folder& folder) {
  return folder.name.empty() ? std::string(T_("kept_unnamed", "Session without a name"))
                             : Shown(folder.name);
}

std::string RepositoryName(const Repository& repository) {
  return repository.name.empty() ? std::string(T_("kept_made_here", "Made in this session"))
                                 : Shown(repository.name);
}

// How much of it is here alone, as numbers.
std::string WorkWords(const Repository& repository) {
  return JoinFacts(
      {repository.commit_count == 0
           ? std::string()
           : Format(TN_("kept_commits", "{} commit", "{} commits",
                        static_cast<unsigned long>(repository.commit_count)),
                    CountText(repository.commit_count)),
       repository.file_count == 0
           ? std::string()
           : Format(TN_("kept_files", "{} changed file", "{} changed files",
                        static_cast<unsigned long>(repository.file_count)),
                    CountText(repository.file_count))});
}

std::string WayWords(const std::string& way) {
  if (way == urnet::SidecarKeptSaves) return T_("kept_saves", "Saves by itself soon");
  if (KeptOffersPush(way)) return T_("kept_pushes", "Ready to push");
  return T_("kept_stays", "Only in this folder");
}

// Why an act was refused: the page's own reasons, else a git host's.
std::string RefusalWords(const std::string& refusal) {
  if (refusal == urnet::SidecarViewUpdateRequired) return OlderProgramLine();
  const auto is = [&](const char* id) { return refusal == id; };
  if (is(urnet::SidecarKeptRefusedBusy))
    return T_("kept_refused_busy", "This is in use right now. Try again in a moment.");
  if (is(urnet::SidecarKeptRefusedNotListed))
    return T_("kept_refused_not_listed",
              "This repository isn’t on your list. Add it in Git and sign-ins first.");
  if (is(urnet::SidecarKeptRefusedNothing))
    return T_("kept_refused_nothing", "There is no commit here to push.");
  if (is(urnet::SidecarKeptRefusedChanged))
    return T_("kept_refused_changed",
              "The host has changed since you looked. Look at the push again.");
  if (is(urnet::SidecarKeptRefusedHost))
    return T_("kept_refused_refused", "The host refused the push.");
  if (is(urnet::SidecarKeptRefusedUncertain))
    return T_("kept_refused_uncertain",
              "The connection ended before the host answered. Look at the push again to see "
              "whether it arrived.");
  // there is no host to name here, and the page of hosts shows the two keys
  if (is(urnet::SidecarGitRefusedHostChanged))
    return GitRefusalWords(urnet::SidecarGitRefusedHostUnknown);
  return GitRefusalWords(refusal);
}

std::string NoticeWords(const Snapshot& snapshot) {
  const auto is = [&](const char* id) { return snapshot.notice_id == id; };
  const std::string name = InSentence(Shown(snapshot.notice_name));
  std::string said;
  if (is(urnet::SidecarKeptNoticeDeleted)) {
    said = Format(T_("kept_deleted", "Deleted {}"),
                  snapshot.notice_name.empty()
                      ? InSentence(T_("kept_unnamed", "Session without a name"))
                      : name);
  } else if (is(urnet::SidecarKeptNoticePushed)) {
    said = Format(T_("kept_pushed", "Pushed {}"), name);
  } else if (is(urnet::SidecarKeptNoticeIsThere)) {
    said = Format(T_("kept_is_there", "The host already has every commit of {}."), name);
  } else if (is(urnet::SidecarKeptNoticeRefused)) {
    said = RefusalWords(snapshot.refusal_id.empty() ? urnet::SidecarGitRefusedFailed
                                                    : snapshot.refusal_id);
  } else if (is(urnet::SidecarKeptNoticeCheck)) {
    said = T_("git_check", "The answer was lost. Look at the list before you try again.");
  }
  if (!said.empty() && KeptAddsGone(snapshot.notice_id, snapshot.notice_folder_gone))
    said += std::string("\n") +
            T_("kept_gone", "The folder is gone too, as everything in it is saved.");
  return said;
}

ReadWords PageWords(const Snapshot* snapshot) {
  const std::string reason = snapshot && snapshot->read ? snapshot->read->error_id : std::string();
  ReadWords words{T_("kept_empty", "Everything is saved."),
                  T_("load_failed", "Couldn't load. Check your connection and try again."),
                  reason.empty() ? std::string() : RefusalWords(reason)};
  // somebody may wipe the computer on that word
  words.emptyMustBeNew = true;
  return words;
}

const Folder* FolderOf(const std::optional<Snapshot>& now, const std::string& key) {
  if (!now || key.empty()) return nullptr;
  for (const Folder& folder : ValuesOf(now->folders)) {
    if (folder.key == key) return &folder;
  }
  return nullptr;
}

}  // namespace

// ---- what is asked ----------------------------------------------------------------------

// A push, drawn as an agent's is, without its answers: it is sent by its digest alone.
class KeptScreen::PushSheet : public LiveSheet {
 public:
  PushSheet(KeptScreen& screen)
      : LiveSheet(screen, T_("kept_push_review", "Review the push"),
                  [&screen] { screen.Act([](const Controller& c) { c.closePush(); }); }),
        screen_(screen) {
    name_ = MakeParagraph({});
    column().append(*name_);
    column().append(parts_);
    column().append(text_);
    SetFoot(foot_);
  }
  void Show(const urnet::SidecarKeptPush& push, bool busy) {
    const urnet::SidecarApprovalDetail none;
    const auto& detail = push.detail ? *push.detail : none;
    const auto parts = PartsOf(detail);
    parts_.Show(parts);
    SetWords(*name_, parts ? parts->name : std::string());
    name_->set_visible(parts && !parts->name.empty());
    // the core's own English, where the parts don't say all of it
    text_.Show(parts ? std::string() : Shown(detail.text));
    const std::string request = push.digest + "\n" + (parts ? DigestOf(parts) : detail.text);
    const bool whole = parts || !detail.text.empty();
    SetHeld(busy);
    foot_.Show({{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }, false, !busy}},
                {ButtonKind::Primary,
                 {T_("kept_push_send", "Push"),
                  [this, digest = push.digest] {
                    if (!isRead()) return;
                    screen_.Act([digest](const Controller& c) { c.sendPush(digest); });
                  },
                  false, whole && !busy},
                 busy}});
    if (foot_.primary()) SetAccept(*foot_.primary(), request, whole && !busy);
  }

 private:
  KeptScreen& screen_;
  Gtk::Label* name_ = nullptr;
  ApprovalPartsBox parts_;
  TextCard text_;
  Foot foot_;
};

// What goes with a folder, by name, before it does: nobody can bring it back.
class KeptScreen::DeleteSheet : public LiveSheet {
 public:
  DeleteSheet(KeptScreen& screen, const std::string& folder)
      : LiveSheet(screen, T_("kept_delete_ask", "Delete this folder?"),
                  [&screen] { screen.deleting_.clear(); }),
        screen_(screen),
        folder_(folder) {
    column().append(body_);
    SetFoot(foot_);
  }
  const std::string& folder() const { return folder_; }
  void Show(const Folder& folder, bool busy) {
    std::vector<std::string> lines = {
        T_("kept_delete_note",
           "Everything in it is deleted and can’t be brought back. This is saved nowhere else:"),
        FolderName(folder)};
    for (const Repository& repository : ValuesOf(folder.repositories))
      lines.push_back(JoinFacts({RepositoryName(repository), WorkWords(repository)}));
    if (folder.unread)
      lines.push_back(T_("kept_unread", "Part of this can’t be read, so there may be more."));
    std::string request;
    for (const std::string& line : lines) request += line + "\n";
    if (request != request_) {
      request_ = request;
      while (auto* child = body_.get_first_child()) body_.remove(*child);
      for (const std::string& line : lines) body_.append(*MakeParagraph(line));
    }
    const bool free = KeptIsFree(folder.busy || busy, {});
    SetHeld(busy);
    foot_.Show({{ButtonKind::Secondary, {T_("cancel", "Cancel"), [this] { close(); }, false, !busy}},
                {ButtonKind::Primary,
                 {T_("delete", "Delete"),
                  [this] {
                    if (!isRead()) return;
                    screen_.Act([key = folder_](const Controller& c) { c.deleteFolder(key); });
                  },
                  true, free},
                 busy}});
    if (foot_.primary()) SetAccept(*foot_.primary(), request_, free);
  }

 private:
  KeptScreen& screen_;
  const std::string folder_;
  std::string request_;
  Gtk::Box body_{Gtk::Orientation::VERTICAL, 12};
  Foot foot_;
};

// ---- the page ---------------------------------------------------------------------------

KeptScreen::KeptScreen(const ScreenContext& context, BotLinkPtr link)
    : BotScreen(context, T_("kept_title", "Unsaved work"), std::move(link)) {
  column().AddCard(notice_);
  column().AddBlock(read_);
  read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
  page_.SetUnder(0);
  page_.AddCard(low_);
  page_.AddNote(T_("kept_note",
                   "This work is on this device only. It stays here until it’s saved, or until "
                   "you delete it."));
  folders_.SetUnder(0);
  page_.AddBlock(folders_);
  column().AddBlock(page_);
  Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
    return sidecar.openKeptViewController(api);
  });
}

// here, where its sheets are whole
KeptScreen::~KeptScreen() = default;

void KeptScreen::Draw(const Snapshot* snapshot) {
  now_ = snapshot ? std::optional<Snapshot>(*snapshot) : std::nullopt;
  const ReadView view = ReadViewFor(snapshot, PageWords(snapshot));
  read_.Show(view);
  const bool content = snapshot && view.body == ReadBody::Content;
  page_.set_visible(content);
  if (content) {
    // it deletes nothing by itself
    low_.Show(snapshot->disk_low
                  ? std::string(T_("kept_disk_low",
                                   "This device has little room left. Delete a folder you no "
                                   "longer need."))
                  : std::string());
    DrawFolders(*snapshot);
  }
  notice_.Show(snapshot ? NoticeWords(*snapshot) : std::string(),
               Action{T_("got_it", "Got it"),
                      [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
  // what became of an act stands on the page, so its question goes
  const std::string notice = snapshot ? snapshot->notice_id : std::string();
  if (snapshot && !snapshot->act_id.empty()) heard_.clear();
  if (std::exchange(heard_, notice) != notice && !notice.empty()) deleting_.clear();
  if (!content) deleting_.clear();
  DrawSheets();
}

void KeptScreen::DrawFolders(const Snapshot& snapshot) {
  const auto& folders = ValuesOf(snapshot.folders);
  bool same = folders.size() == cards_.size();
  for (size_t i = 0; same && i < folders.size(); ++i) same = folders[i].key == cards_[i].key;
  if (!same) {
    folders_.Clear();
    cards_.clear();
    for (const Folder& folder : folders) {
      FolderCard card;
      card.key = folder.key;
      card.title = folders_.AddTitle(Glib::ustring());
      card.rows = Gtk::make_managed<KeyedGroup>();
      folders_.AddCard(*card.rows);
      cards_.push_back(card);
    }
  }
  for (size_t i = 0; i < folders.size(); ++i) {
    const Folder& folder = folders[i];
    const auto& repositories = ValuesOf(folder.repositories);
    SetWords(*cards_[i].title, FolderName(folder));
    std::vector<std::string> keys = {" folder"};
    for (const Repository& repository : repositories) keys.push_back(repository.directory);
    cards_[i].rows->Show(keys, [&](Row& row, size_t index) {
      row.ShowWhole();
      row.SetNoteLines(-1);
      if (index == 0) {
        DrawFolder(row, folder, snapshot);
      } else {
        DrawRepository(row, folder, repositories[index - 1], snapshot);
      }
    });
  }
}

void KeptScreen::DrawFolder(Row& row, const Folder& folder, const Snapshot& snapshot) {
  row.SetTitle(folder.kept_at_millis > 0 ? AgoText(folder.kept_at_millis) : FolderName(folder));
  const std::string state = JoinFacts(
      {folder.former ? std::string(T_("kept_former", "From a network this device has left"))
                     : std::string(),
       folder.unread
           ? std::string(T_("kept_unread", "Part of this can’t be read, so there may be more."))
           : std::string(),
       folder.busy ? std::string(T_("kept_busy", "In use now")) : std::string()});
  // where it stands helps on a computer
  const std::string path = Shown(folder.path);
  row.SetNote(state.empty() || path.empty() ? state + path : state + "\n" + path);
  const bool deletes = snapshot.act_id == urnet::SidecarKeptActDelete &&
                       snapshot.act_key == folder.key;
  row.SetAction({T_("delete", "Delete"), [this, key = folder.key] { AskDelete(key); }, true,
                 KeptIsFree(folder.busy, snapshot.act_id)});
  row.SetBusy(deletes);
}

void KeptScreen::DrawRepository(Row& row, const Folder& folder, const Repository& repository,
                                const Snapshot& snapshot) {
  // two repositories differ at the end of the name, so it is there whole
  row.SetTitle(RepositoryName(repository));
  row.SetNote(JoinFacts({WorkWords(repository), WayWords(repository.way_id)}));
  if (!KeptOffersPush(repository.way_id)) {
    row.SetValue({});
    row.SetBusy(false);
    return;
  }
  row.SetAction({T_("kept_push_review", "Review the push"),
                 [this, key = folder.key, directory = repository.directory] {
                   Act([key, directory](const Controller& c) { c.reviewPush(key, directory); });
                 },
                 false, KeptIsFree(folder.busy, snapshot.act_id)});
  row.SetBusy(snapshot.act_id == urnet::SidecarKeptActReviewPush &&
              snapshot.act_key == folder.key);
}

void KeptScreen::AskDelete(const std::string& folder) {
  // what is said of the last act isn't said of this one
  Act([](const Controller& c) { c.dismissNotice(); });
  delete_.reset();
  deleting_ = folder;
  DrawSheets();
}

void KeptScreen::DrawSheets() {
  const Folder* folder = FolderOf(now_, deleting_);
  if (delete_ && folder && delete_->folder() != folder->key) delete_.reset();
  Keep(
      delete_, folder != nullptr,
      [&] { return std::make_unique<DeleteSheet>(*this, folder->key); },
      [&](DeleteSheet& sheet) { sheet.Show(*folder, now_->act_id == urnet::SidecarKeptActDelete); });
  const auto* push = now_ && !folder && now_->push ? &*now_->push : nullptr;
  Keep(
      push_, push != nullptr, [&] { return std::make_unique<PushSheet>(*this); },
      [&](PushSheet& sheet) { sheet.Show(*push, now_->act_id == urnet::SidecarKeptActPush); });
}

#ifdef UR_DEVELOPER_SHELL
void KeptScreen::ShowDelete(const std::string& folder) {
  deleting_ = folder;
  DrawSheets();
}
#endif

}  // namespace urnw::sidecar::bot
