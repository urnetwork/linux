// No session, host or repository in them is anybody's.
// SPDX-License-Identifier: MPL-2.0
#ifdef UR_DEVELOPER_SHELL

#include "sidecar/bot/kept/KeptPreviews.hpp"

#include <string>
#include <utility>

#include "sidecar/bot/compute/ComputePreviews.hpp"
#include "sidecar/bot/kept/KeptScreen.hpp"

namespace urnw::sidecar::bot {
namespace {

using Snapshot = urnet::SidecarKeptSnapshot;

constexpr const char* kNotes = "git.example/dana/notes";

urnet::SidecarKeptRepository RepositoryOf(const char* directory, const char* name, int64_t commits,
                                          int64_t files, const char* way) {
  urnet::SidecarKeptRepository repository;
  repository.directory = directory;
  repository.name = name;
  repository.commit_count = commits;
  repository.file_count = files;
  repository.way_id = way;
  return repository;
}

Snapshot KeptOf() {
  const int64_t twoHoursAgo = g_get_real_time() / 1000 - 7'200'000;
  Snapshot sample;
  sample.version = 1;
  sample.read = SampleRead<urnet::SidecarReadState>("content");
  sample.count = 2;
  sample.disk_low = true;
  urnet::SidecarKeptFolder tidy;
  tidy.key = "f1";
  tidy.name = "Tidy the notes";
  tidy.path = "/home/dana/.local/share/urnetwork/kept/f1";
  tidy.kept_at_millis = twoHoursAgo;
  tidy.unread = true;
  tidy.repositories = urnet::SidecarKeptRepositoryList{
      RepositoryOf("notes", kNotes, 2, 1, urnet::SidecarKeptPushes),
      RepositoryOf("site", "ur://dana/site", 1, 0, urnet::SidecarKeptSaves),
      RepositoryOf(".", "", 0, 3, urnet::SidecarKeptStays)};
  urnet::SidecarKeptFolder former;
  former.key = "f2";
  former.path = "/home/dana/.local/share/urnetwork/kept/f2";
  former.kept_at_millis = twoHoursAgo;
  former.former = true;
  former.repositories = urnet::SidecarKeptRepositoryList{
      RepositoryOf(".", "", 4, 0, urnet::SidecarKeptStays)};
  sample.folders = urnet::SidecarKeptFolderList{tidy, former};
  return sample;
}

urnet::SidecarApprovalField FieldOf(const char* label, const std::string& text,
                                    const char* kind = urnet::SidecarApprovalValueContent) {
  urnet::SidecarApprovalNoteValue value;
  value.kind_id = kind;
  value.text = text;
  urnet::SidecarApprovalField field;
  field.label_id = label;
  field.text = text;
  field.values = urnet::SidecarApprovalNoteValueList{value};
  return field;
}

urnet::SidecarKeptPush PushOf() {
  urnet::SidecarApprovalDetail detail;
  detail.worded = true;
  detail.subject = kNotes;
  detail.fields = urnet::SidecarApprovalFieldList{
      FieldOf(urnet::SidecarApprovalFieldRepository, kNotes),
      FieldOf(urnet::SidecarApprovalFieldBranch, "main"),
      FieldOf(urnet::SidecarApprovalFieldCommitNow, std::string(40, '1'),
              urnet::SidecarApprovalValueCode),
      FieldOf(urnet::SidecarApprovalFieldCommitAfter, std::string(40, '2'),
              urnet::SidecarApprovalValueCode)};
  urnet::SidecarKeptPush push;
  push.folder_key = "f1";
  push.directory = "notes";
  push.digest = "d1";
  push.detail = detail;
  return push;
}

}  // namespace

void AddKeptPreviews(Areas& areas) {
  const auto page = [&](const char* name, std::function<void(Snapshot&)> change = {},
                        const std::string& deletes = {}) {
    AddPage<KeptScreen, Snapshot>(
        areas, name, Section::Bot,
        [change = std::move(change)] {
          Snapshot sample = KeptOf();
          if (change) change(sample);
          return sample;
        },
        [deletes](KeptScreen& screen, const Snapshot&) {
          if (!deletes.empty()) screen.ShowDelete(deletes);
        });
  };
  page("bot-kept");
  page("bot-kept-empty", [](Snapshot& sample) {
    sample = Snapshot{};
    sample.version = 1;
    sample.read = SampleRead<urnet::SidecarReadState>("empty");
  });
  page("bot-kept-unavailable", [](Snapshot& sample) {
    sample = Snapshot{};
    sample.version = 1;
    sample.read = SampleRead<urnet::SidecarReadState>("unavailable");
    sample.read->error_id = urnet::SidecarGitRefusedNotEnrolled;
  });
  // the repository went off the person's list since
  page("bot-kept-refused", [](Snapshot& sample) {
    sample.notice_id = urnet::SidecarKeptNoticeRefused;
    sample.notice_name = kNotes;
    sample.refusal_id = urnet::SidecarKeptRefusedNotListed;
  });
  page("bot-kept-pushed", [](Snapshot& sample) {
    sample.notice_id = urnet::SidecarKeptNoticePushed;
    sample.notice_name = kNotes;
    sample.notice_folder_gone = true;
  });
  page("bot-kept-push", [](Snapshot& sample) { sample.push = PushOf(); });
  page("bot-kept-delete", {}, "f1");
}

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
