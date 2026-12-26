// SPDX-License-Identifier: MPL-2.0
#include "sidecar/storage/Repositories.hpp"

#include <optional>
#include <utility>
#include <vector>

#include "ApiKeysPresentation.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/account/AccountParts.hpp"

namespace urnw::sidecar::storage {
namespace {

using Repository = urnet::SidecarStorageRepository;

std::string Said(const std::string& name) { return SanitizeExternalDisplayText(name); }

// Why none was made, or that it isn't finished. "" for one that was made.
std::string WhyNot(const std::string& id) {
  if (id.empty()) return {};
  if (id == urnet::SidecarRepositoryRefusedTaken)
    return T_("storage_repository_error_taken", "You already have a repository with this name.");
  if (id == urnet::SidecarRepositoryRefusedElsewhere)
    return T_("storage_repository_error_elsewhere",
              "Another of your devices is making a repository with this name. Finish it there, or "
              "try again in 10 minutes.");
  if (id == urnet::SidecarRepositoryRefusedUnfinished)
    return T_("storage_repository_error_unfinished",
              "It isn’t finished yet. You can finish it now or later.");
  if (id == urnet::SidecarRepositoryRefusedName)
    return T_("storage_repository_error_name",
              "This can’t be a name. Choose a short one without slashes.");
  if (id == urnet::SidecarRepositoryRefusedNoTeam)
    return T_("storage_repository_error_no_team", "This network has no team to show it to.");
  if (id == urnet::SidecarRepositoryRefusedDirectory)
    return T_("storage_repository_error_directory",
              "Your team isn’t ready for private repositories yet. An admin of your team has to "
              "make the first one.");
  if (id == urnet::SidecarRepositoryRefusedFull)
    return T_("storage_repository_error_full",
              "Your network’s storage has no room for another repository.");
  if (id == urnet::SidecarRepositoryRefusedHolderOffline)
    return T_("storage_repository_error_holder_offline",
              "The device that holds your network’s storage is offline. Try again when it’s back.");
  if (id == urnet::SidecarRepositoryRefusedUnreachable)
    return T_("storage_repository_error_unreachable",
              "The network can’t be reached. Nothing was made.");
  if (id == urnet::SidecarRepositoryRefusedMaxCount)
    return T_("storage_repository_error_max_count",
              "There is no room for another name. Delete a repository first.");
  if (id == urnet::SidecarRepositoryRefusedDevice)
    return T_("storage_repository_error_device",
              "This device can’t make a repository. Use one of your own devices.");
  if (id == urnet::SidecarRepositoryRefusedCantRead)
    return T_("storage_repository_error_cant_read",
              "This version can’t read what is stored here. Update URnetwork.");
  if (id == urnet::SidecarRepositoryRefusedNotEnrolled)
    return T_("storage_repository_error_not_enrolled",
              "This device isn’t set up in your network yet.");
  if (id == urnet::SidecarRepositoryRefusedUnavailable)
    return T_("storage_repository_error_unavailable",
              "Repositories can’t be made on this device.");
  return T_("storage_repository_error_failed", "That didn’t work. Try again with the same name.");
}

std::string AnswerText(const urnet::SidecarStorageRepositoryAnswer& answer) {
  if (!answer.refusal_id.empty())
    return JoinFacts({Said(answer.name), WhyNot(answer.refusal_id)});
  return Format(T_("storage_repository_made", "{} is ready."), InSentence(Said(answer.name)));
}


}  // namespace

std::string RepositoryName(const Repository& repository) {
  return Said(repository.name.empty() ? repository.key : repository.name);
}

// What stands with the name. Another device's may still be at it, so it is never called failed.
std::string RepositoryFacts(const Repository& repository) {
  std::string unfinished;
  if (repository.unfinished) {
    unfinished =
        repository.device_name.empty()
            ? std::string(T_("storage_repository_unfinished", "Not finished yet"))
            : Format(T_("storage_repository_unfinished_device",
                        "Not finished on {}. It may still be at it."),
                     InSentence(Said(repository.device_name)));
  }
  std::string access;
  if (repository.access_id == urnet::SidecarStorageRepositoryReads) {
    access = T_("storage_repository_reads", "This device can only read it");
  } else if (repository.access_id != urnet::SidecarStorageRepositoryWrites) {
    access = T_("storage_repository_closed", "This device can’t open it");
  }
  return JoinFacts({unfinished, access,
                    repository.for_team ? T_("storage_repository_shown", "Shown to your team")
                                        : ""});
}

// The address, whole and exact. Copy takes the address itself: what is on the screen can
// have a direction mark in it, which git refuses.
void DrawRepositoryAddress(Row& row, const Repository& repository) {
  row.SetExact(Said(repository.address));
  row.SetAction({T_("copy", "Copy"),
                 [&row, address = repository.address] { CopyText(row, address); }});
  row.set_tooltip_text(Format(T_("storage_repository_address", "Address of {}"),
                              InSentence(RepositoryName(repository))));
}

// ---- a new one ---------------------------------------------------------------------------

class Repositories::NewSheet {
 public:
  explicit NewSheet(Repositories& page)
      : page_(page),
        sheet_(page.over_, T_("storage_repository_new", "New repository"),
               [this] {
                 // one that is being made goes on, and the page says what came of it
                 if (refused_) page_.acts_.dismiss();
                 sent_ = false;
               }),
        name_(T_("name_label", "Name")) {
    Gtk::Box& words = sheet_.column();
    words.append(name_);
    words.append(*MakeNote(
        T_("storage_repository_name_note", "Choose a short name without slashes.")));
    name_.onEdit = [this](const std::string&) {
      // another name is another repository
      Say({});
      DrawFoot(false);
    };
    name_.onEnter = [this] { Make(); };
    if (page.shown_ && page.shown_->has_team) {
      auto* team =
          Gtk::make_managed<Row>(T_("storage_repository_for_team", "Show it to your team"));
      team->SetNote(T_("storage_repository_for_team_note", "They can ask you for access."));
      team->SetSwitch(false, [this](bool on) { forTeam_ = on; });
      team_ = Gtk::make_managed<Group>();
      team_->Add(*team);
      words.append(*team_);
    }
    words.append(why_);
    words.append(has_);
    DrawFoot(false);
    sheet_.present();
    name_.grab_focus();
  }

  bool isOpen() const { return sheet_.get_visible(); }

  void Show(const State& now) {
    // before the press, whatever the page was told of another one
    if (!sent_) return;
    name_.set_sensitive(!now.making);
    if (team_) team_->set_sensitive(!now.making);
    SetButtonBusy(*make_, now.making);
    if (now.making) {
      refused_ = false;
      Say(T_("storage_repository_making", "Making the repository"));
      return;
    }
    if (!now.answer) return;
    if (now.answer->refusal_id.empty()) {
      // the page says that it is ready, with its address in the list
      sent_ = false;
      sheet_.Finish();
      return;
    }
    refused_ = true;
    DrawFoot(now.answer->refusal_id == urnet::SidecarRepositoryRefusedUnfinished);
    Say(WhyNot(now.answer->refusal_id), now.answer->repository);
  }

#ifdef UR_DEVELOPER_SHELL
  void ShowSample(const State& now, const std::string& name) {
    name_.Fill(name);
    DrawFoot(false);
    sent_ = !name.empty();
    Show(now);
  }
#endif

 private:
  void Make() {
    const std::string name = api_keys::Trimmed(name_.text());
    if (name.empty() || (sent_ && page_.shown_ && page_.shown_->making)) return;
    sent_ = true;
    refused_ = false;
    page_.acts_.make(name, forTeam_);
  }

  // What is in the way or going on, and the repository that has the name, where there is one.
  void Say(const std::string& text, const std::optional<Repository>& has = {}) {
    if (!text.empty() && text != why_.get_text().raw()) Announce(sheet_, text);
    why_.Show(text);
    std::vector<std::string> keys;
    if (has) {
      keys.push_back("name");
      if (!has->address.empty()) keys.push_back("address");
    }
    has_.Show(keys, [&](Row& row, size_t at) {
      if (at == 1) {
        DrawRepositoryAddress(row, *has);
        return;
      }
      row.SetTitle(RepositoryName(*has));
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetNote(RepositoryFacts(*has));
    });
  }

  // `finishes`: the same name goes on with the one that was begun.
  void DrawFoot(bool finishes) {
    if (!make_ || finishes != finishes_) {
      finishes_ = finishes;
      auto* foot = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
      foot->set_homogeneous(true);
      auto* cancel = MakeButton(ButtonKind::Secondary,
                                {T_("cancel", "Cancel"), [this] { sheet_.close(); }});
      make_ = MakeButton(ButtonKind::Primary,
                         {finishes ? T_("bot_thr_finish", "Finish") : T_("create", "Create"),
                          [this] { Make(); }});
      for (Gtk::Button* button : {cancel, make_}) {
        button->set_hexpand(true);
        WrapButton(*button);
        foot->append(*button);
      }
      sheet_.SetFoot(*foot);
    }
    make_->set_sensitive(!api_keys::Trimmed(name_.text()).empty());
  }

  Repositories& page_;
  bool forTeam_ = false;
  bool sent_ = false;     // the person asked for one here
  bool refused_ = false;  // its answer is on the sheet
  bool finishes_ = false;
  LiveSheet sheet_;
  account::LineField name_;
  account::Why why_;
  KeyedGroup has_;
  Group* team_ = nullptr;
  Gtk::Button* make_ = nullptr;
};

// ---- the part of the page ----------------------------------------------------------------

Repositories::Repositories(Gtk::Widget& over, Column& into, Acts acts)
    : over_(over), acts_(std::move(acts)) {
  title_ = into.AddTitle(T_("storage_repositories", "Git repositories"));
  into.AddCard(answer_);
  into.AddBlock(read_);
  into.AddCard(rows_);
  new_ = MakeButton(ButtonKind::Secondary, {T_("storage_repository_new", "New repository"),
                                            [this] { OpenNew(); }});
  new_->set_halign(Gtk::Align::START);
  into.AddBlock(*new_);
  read_.OnRetry([this] { acts_.retry(); });
  Show(nullptr);
}

Repositories::~Repositories() = default;

void Repositories::Show(const State* state) {
  const bool shows = state && state->read && state->read->state != "unavailable";
  shown_ = shows ? std::make_unique<State>(*state) : nullptr;
  title_->set_visible(shows);
  read_.set_visible(shows);
  new_->set_visible(shows && state->can_make);
  if (!shows) {
    answer_.Show({});
    rows_.Show({}, {});
    return;
  }
  read_.Show(ReadViewOf(*state->read,
                        ReadWords{T_("storage_repositories_none", "No repository yet"),
                                  T_("storage_repositories_failed",
                                     "Your repositories couldn’t be read.")}));
  std::vector<std::string> keys;
  std::vector<std::pair<const Repository*, bool>> lines;
  for (const Repository& repository : ValuesOf(state->rows)) {
    keys.push_back("name " + repository.key);
    lines.push_back({&repository, false});
    if (repository.address.empty()) continue;
    keys.push_back("address " + repository.key);
    lines.push_back({&repository, true});
  }
  rows_.Show(keys, [&](Row& row, size_t at) {
    if (lines[at].second) {
      DrawRepositoryAddress(row, *lines[at].first);
    } else {
      DrawRow(row, *lines[at].first);
    }
  });
  new_->set_sensitive(!state->making);

  if (sheet_ && sheet_->isOpen()) sheet_->Show(*state);
  // the page tells it where the sheet is closed, or closed with it
  const bool tells = state->answer && !(sheet_ && sheet_->isOpen());
  const std::string text = tells ? AnswerText(*state->answer) : std::string();
  answer_.Show(text, Action{T_("dismiss", "Dismiss"), [this] { acts_.dismiss(); }});
}

void Repositories::DrawRow(Row& row, const Repository& repository) {
  row.SetTitle(RepositoryName(repository));
  row.ShowWhole();
  row.SetNoteLines(-1);
  row.SetNote(RepositoryFacts(repository));
  // one that another device began is finished there
  if (repository.unfinished && repository.device_name.empty() && shown_->can_make) {
    row.SetAction({T_("bot_thr_finish", "Finish"),
                   [this, name = repository.name, forTeam = repository.for_team] {
                     acts_.make(name, forTeam);
                   },
                   false, !shown_->making});
  } else if (!repository.unfinished) {
    row.SetGo();
    row.OnPress([this, key = repository.key] { acts_.open(key); });
  } else {
    row.SetValue({});
  }
}

void Repositories::OpenNew() {
  // what came of an earlier one was seen
  if (shown_ && shown_->answer) acts_.dismiss();
  sheet_ = std::make_unique<NewSheet>(*this);
}

#ifdef UR_DEVELOPER_SHELL
void Repositories::ShowNewSample(const State& state, const std::string& name) {
  Show(&state);
  OpenNew();
  sheet_->ShowSample(state, name);
}
#endif

}  // namespace urnw::sidecar::storage
