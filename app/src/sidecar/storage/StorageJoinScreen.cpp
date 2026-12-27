// "Bring this device's files in": this computer kept a storage of its own beside its network's.
// The page says what comes along, has the person compare a number with the device that holds
// the network's storage, or say yes, once, and shows how far it is. It goes on without its
// page. What comes, what it is called there and what stays is the sdk's to say.
// SPDX-License-Identifier: MPL-2.0
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "AppPrefs.hpp"
#include "I18n.hpp"
#include "sidecar/Following.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/storage/Storage.hpp"
#include "sidecar/storage/StorageBrought.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::storage {
namespace {

using Controller = urnet::SidecarStorageJoinViewController;
using Snapshot = urnet::SidecarStorageJoinSnapshot;
using Readers = urnet::SidecarStorageReaderRow;

// What the page asks or says for its state. "" for one that has no line.
std::string StateText(const Snapshot& now) {
  const std::string& id = now.state_id;
  const std::string holder = DeviceIn(now.holder_name);
  if (id == urnet::SidecarStorageJoinAway)
    return Format(T_("storage_join_away",
                     "Your network’s storage is on {}, which isn’t online."),
                  holder);
  if (id == urnet::SidecarStorageJoinCompare || id == urnet::SidecarStorageJoinAsk)
    return now.holder_kind_id == urnet::SidecarStorageHolderHosted
               ? T_("storage_join_about_hosted",
                    "This device has files of its own. Your network’s storage is with URnetwork. "
                    "Bring them in, and all your devices show them.")
               : Format(T_("storage_join_about",
                           "This device has files of its own. Your network’s storage is on {}. "
                           "Bring them in, and all your devices show them."),
                        holder);
  if (id == urnet::SidecarStorageJoinLetIn)
    return Format(T_("storage_join_let_in",
                     "Now let this device in on {}. It shows the same number."),
                  holder);
  if (id == urnet::SidecarStorageJoinDone)
    return ValuesOf(now.stays).empty()
               ? T_("storage_join_done", "Everything is in your network’s storage.")
               : T_("storage_join_done_some", "The rest is in your network’s storage.");
  if (id == urnet::SidecarStorageJoinDeclined)
    return T_("storage_join_declined",
              "This device keeps its own storage. Your other devices don’t show its files.");
  return {};
}

std::string ReadersText(const Readers& row) {
  std::string people;
  for (const std::string& name : ValuesOf(row.people_names))
    people += (people.empty() ? "" : ", ") + InSentence(account::Outside(name));
  const std::string thing = InSentence(account::Outside(row.name));
  if (0 < row.more_count)
    return Format(TN_("storage_join_readers_more",
                      "{0} and {1} more person could read {2} in your network’s storage. They "
                      "can’t now.",
                      "{0} and {1} more people could read {2} in your network’s storage. They "
                      "can’t now.",
                      row.more_count),
                  people, CountText(row.more_count), thing);
  return Format(T_("storage_join_readers",
                   "{0} could read {1} in your network’s storage. They can’t now."),
                people, thing);
}

class StorageJoinScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit StorageJoinScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("storage_join_title", "Bring this device’s files in")) {
    ShowsNetwork();
    column().AddCard(notice_);
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    line_ = MakeParagraph({});
    column().AddBlock(*line_);
    compare_ = MakeParagraph({});
    column().AddBlock(*compare_);
    number_ = account::MakeSafetyNumber();
    column().AddBlock(*number_);
    work_.AddBlock(progress_);
    column().AddCard(work_);
    column().AddBlock(readers_);

    partsTitle_ = column().AddTitle(T_("storage_join_comes", "Comes along"));
    column().AddCard(parts_);
    bothStay_ = column().AddNote(
        T_("storage_join_both_stay",
           "Nothing is overwritten. If two things have the same name, both stay."));
    names_ = column().AddNote({});
    staysTitle_ = column().AddTitle(T_("storage_join_stays", "Stays on this device"));
    column().AddCard(stays_);
    Open([](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openStorageJoinViewController(api);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    const ReadView view = ReadViewFor(
        snapshot, {T_("storage_unread", "Your storage couldn’t be read."),
                   T_("storage_unread", "Your storage couldn’t be read.")});
    read_.Show(view);
    const bool shown = view.body == ReadBody::Content;
    notice_.Show(snapshot ? NoticeText(snapshot->notice_id, snapshot->notice_text) : "",
                 Action{T_("dismiss", "Dismiss"),
                        [this] { Act([](const Controller& c) { c.dismissNotice(); }); }});
    // saying yes asks for this computer's password
    PasswordRefused(snapshot && snapshot->notice_id == urnet::SidecarStorageNoticeNoUnlock);
    // there is nothing to bring anywhere any more
    if (shown && snapshot->state_id.empty()) {
      LeaveOnce();
      return;
    }
    const Snapshot now = shown ? *snapshot : Snapshot{};
    Set(*line_, StateText(now));
    Set(*compare_, now.state_id == urnet::SidecarStorageJoinCompare
                       ? Format(T_("storage_join_compare",
                                   "Compare this number with the one on {}. If they match, your "
                                   "files come in."),
                                DeviceIn(now.holder_name))
                       : std::string());
    account::ShowSafetyNumber(*number_, now.state_id == urnet::SidecarStorageJoinCompare ||
                                                now.state_id == urnet::SidecarStorageJoinLetIn
                                            ? now.number_text
                                            : std::string());
    DrawWork(now);
    DrawReaders(now);
    DrawLists(now);
    DrawFoot(now);
  }

 private:
  static void Set(Gtk::Label& label, const std::string& text) {
    label.set_text(text);
    label.set_visible(!text.empty());
  }

  // Not from within the drawing of the page that goes.
  void LeaveOnce() {
    if (std::exchange(left_, true)) return;
    Glib::signal_idle().connect_once(sigc::track_object(
        [this] {
          if (get_mapped()) context().back();
        },
        *this));
  }

  void DrawWork(const Snapshot& now) {
    const bool looks = now.state_id == urnet::SidecarStorageJoinLooking;
    const bool brings = now.state_id == urnet::SidecarStorageJoinBringing;
    work_.set_visible(looks || brings);
    if (looks)
      progress_.Show({}, "", T_("storage_join_looking", "Reading your network’s storage"));
    if (brings)
      ShowBringing(progress_, now, now.holder_name,
                   T_("storage_join_bringing", "Bringing your files in"));
  }

  // Who could read a thing there and can't here: each waits for the person's own answer.
  void DrawReaders(const Snapshot& now) {
    const bool acts = !now.act_id.empty();
    std::string drawn = acts ? now.act_id + " " + now.act_key : std::string();
    for (const Readers& row : ValuesOf(now.readers)) drawn += "\n" + row.key + ReadersText(row);
    if (drawn == readersDrawn_) return;
    readersDrawn_ = drawn;
    while (auto* child = readers_.get_first_child()) readers_.remove(*child);
    readers_.set_visible(!ValuesOf(now.readers).empty());
    for (const Readers& row : ValuesOf(now.readers)) {
      AttentionParts parts;
      parts.title = account::Outside(row.name);
      parts.text = ReadersText(row);
      if (!acts) {
        parts.actions = {{T_("storage_join_readers_leave", "Leave it here"),
                          [this, key = row.key] {
                            Act([key](const Controller& c) { c.leaveOut(key); });
                          }},
                         {T_("storage_join_readers_allow", "Let them read it"),
                          [this, key = row.key] {
                            Act([key](const Controller& c) { c.allowReaders(key); });
                          }}};
      }
      readers_.append(*MakeAttention(parts));
      if (now.act_id == urnet::SidecarStorageJoinActReaders && now.act_key == row.key) {
        auto* busy = Gtk::make_managed<Progress>();
        busy->Show({}, "", T_("provider_key_saving", "Saving"));
        readers_.append(*busy);
      }
    }
  }

  void DrawLists(const Snapshot& now) {
    const auto& parts = ValuesOf(now.parts);
    std::vector<std::string> keys;
    for (const auto& part : parts) keys.push_back(part.kind_id);
    partsTitle_->set_visible(!keys.empty());
    parts_.Show(keys, [&parts](Row& row, size_t at) {
      row.SetTitle(BroughtText(parts[at].kind_id, parts[at].count));
      row.SetValue(0 < parts[at].byte_count ? Size(parts[at].byte_count) : std::string());
    });
    bothStay_->set_visible(now.can_answer);

    const bool there = now.state_id == urnet::SidecarStorageJoinBringing ||
                       now.state_id == urnet::SidecarStorageJoinDone;
    std::string names;
    for (const auto& name : ValuesOf(now.names)) {
      const char* const text =
          there ? T_("storage_join_name_is", "{0} is now called {1}.")
                : T_("storage_join_name_will", "{0} will be called {1}.");
      names += (names.empty() ? "" : "\n") + Format(text, InSentence(account::Outside(name.name)),
                                                    InSentence(account::Outside(name.as_name)));
    }
    Set(*names_, names);

    const auto& stays = ValuesOf(now.stays);
    keys.clear();
    for (const auto& stay : stays)
      keys.push_back(stay.kind_id + "\n" + stay.name + "\n" + std::to_string(keys.size()));
    staysTitle_->set_visible(!keys.empty());
    stays_.Show(keys, [&stays](Row& row, size_t at) {
      row.ShowWhole();
      row.SetTitle(account::Outside(stays[at].name));
      row.SetNoteLines(-1);
      row.SetNote(StaysText(stays[at].reason_id));
    });
  }

  void DrawFoot(const Snapshot& now) {
    const std::string& state = now.state_id;
    const bool acts = !now.act_id.empty();
    const auto answer = [this, version = now.number_version](bool yes) {
      return [this, version, yes] {
        Act([version, yes](const Controller& c) { c.answer(version, yes); });
      };
    };
    std::vector<FootButton> foot;
    if (now.can_answer && state == urnet::SidecarStorageJoinCompare) {
      foot.push_back({ButtonKind::Secondary,
                      {T_("storage_pair_mismatch", "Doesn’t match"), answer(false), false, !acts}});
      foot.push_back(
          {ButtonKind::Primary,
           {T_("storage_pair_match", "Numbers match"), answer(true), false, !acts},
           now.act_id == urnet::SidecarStorageJoinActAnswer});
    } else if (now.can_answer && state == urnet::SidecarStorageJoinAsk) {
      foot.push_back({ButtonKind::Secondary,
                      {T_("not_now", "Not now"), answer(false), false, !acts}});
      foot.push_back({ButtonKind::Primary,
                      {T_("storage_join_bring", "Bring them in"), answer(true), false, !acts},
                      now.act_id == urnet::SidecarStorageJoinActAnswer});
    } else if (state == urnet::SidecarStorageJoinDone) {
      foot.push_back({ButtonKind::Primary,
                      {T_("done", "Done"),
                       [this] { Act([](const Controller& c) { c.done(); }); }, false, !acts},
                      now.act_id == urnet::SidecarStorageJoinActDone});
    } else if (state == urnet::SidecarStorageJoinDeclined) {
      foot.push_back({ButtonKind::Primary,
                      {T_("storage_join_ask_again", "Compare again"),
                       [this] { Act([](const Controller& c) { c.askAgain(); }); }, false, !acts},
                      now.act_id == urnet::SidecarStorageJoinActAskAgain});
    }
    // opened by itself, the page can be put off without an answer
    if (state == urnet::SidecarStorageJoinCompare && context().route.argument == kStorageJoinFirst)
      foot.insert(foot.begin(), {ButtonKind::Secondary,
                                 {T_("not_now", "Not now"), [this] { context().back(); }}});
    ShowFoot(foot);
  }

  bool left_ = false;
  MessageCard notice_;
  HeadRead read_;
  Gtk::Label* line_ = nullptr;
  Gtk::Label* compare_ = nullptr;
  Gtk::Label* number_ = nullptr;
  Group work_;
  Progress progress_;
  Gtk::Box readers_{Gtk::Orientation::VERTICAL, 8};
  std::string readersDrawn_;
  Gtk::Label* partsTitle_ = nullptr;
  KeyedGroup parts_;
  Gtk::Label* bothStay_ = nullptr;
  Gtk::Label* names_ = nullptr;
  Gtk::Label* staysTitle_ = nullptr;
  KeyedGroup stays_;
};

// Opens that page by itself, over whatever is on show, the first time the storage says that
// this computer's own files can come in. Which network it was shown for is kept on this
// computer, so it never comes a second time.
class JoinFirst : public Gtk::Box {
 public:
  explicit JoinFirst(const ScreenContext& context)
      : context_(context),
        storage_(std::make_unique<Storage>(
            context.host,
            [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
              return sidecar.openStorageViewController(api);
            },
            [this](const urnet::SidecarStorageSnapshot* now) {
              asks_ = now && now->join_first;
              Ask();
            })) {
    // while the window is hidden nobody would see it
    signal_map().connect([this] { Ask(); });
  }

 private:
  using Storage = Following<urnet::SidecarStorageViewController, urnet::SidecarStorageSnapshot>;

  void Ask() {
    if (!asks_ || asked_ || !get_mapped()) return;
    asked_ = true;
    const Loops loops = context_.host.loops();
    loops.worker([this, loops, member = context_.host.member(),
                  alive = std::weak_ptr<bool>(alive_)] {
      const auto who = member();
      loops.main([this, alive, network = who ? who->networkId : std::string()] {
        if (alive.expired()) return;
        // not known yet: the next snapshot asks again
        if (network.empty()) {
          asked_ = false;
          return;
        }
        storage_.reset();
        if (prefs::Get<std::string>(prefs::kStorageJoinShownKey, "") == network) return;
        prefs::Set(prefs::kStorageJoinShownKey, network);
        context_.over(Route{kStorageJoin, kStorageJoinFirst},
                      T_("storage_join_title", "Bring this device’s files in"));
      });
    });
  }

  const ScreenContext context_;
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  bool asks_ = false;
  bool asked_ = false;
  std::unique_ptr<Storage> storage_;
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(const char* state) {
  Snapshot now;
  now.read = SampleRead<urnet::SidecarReadState>("content");
  now.state_id = state;
  now.holder_kind_id = urnet::SidecarStorageHolderDevice;
  now.holder_name = "nas";
  now.number_version = 1;
  now.byte_count = 1'240'000'000;
  std::vector<urnet::SidecarStorageBroughtPart> parts;
  const auto part = [&parts](const char* kind, int64_t count, int64_t bytes) {
    urnet::SidecarStorageBroughtPart made;
    made.kind_id = kind;
    made.count = count;
    made.byte_count = bytes;
    parts.push_back(made);
  };
  part(urnet::SidecarStorageBroughtRepositories, 3, 1'100'000'000);
  part(urnet::SidecarStorageBroughtMail, 214, 140'000'000);
  part(urnet::SidecarStorageBroughtAddresses, 1, 0);
  part(urnet::SidecarStorageBroughtVault, 0, 0);
  part(urnet::SidecarStorageBroughtAgents, 2, 0);
  part(urnet::SidecarStorageBroughtSettings, 0, 0);
  now.parts = parts;
  urnet::SidecarStorageBroughtName name;
  name.name = "notes";
  name.as_name = "notes (sam-laptop)";
  now.names = std::vector<urnet::SidecarStorageBroughtName>{name};
  return now;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Account, {}, MakesSample<StorageJoinScreen>(sample)});
  };
  Snapshot compare = Sample(urnet::SidecarStorageJoinCompare);
  compare.can_answer = true;
  compare.number_text =
      "04271 55830 19962 70418\n88105 32764 90031 45527\n61390 07745 22816 53904";
  add("storage-join-compare", compare);
  Snapshot ask = Sample(urnet::SidecarStorageJoinAsk);
  ask.can_answer = true;
  ask.holder_kind_id = urnet::SidecarStorageHolderHosted;
  ask.holder_name.clear();
  add("storage-join-ask", ask);
  Snapshot letIn = compare;
  letIn.state_id = urnet::SidecarStorageJoinLetIn;
  letIn.can_answer = false;
  add("storage-join-let-in", letIn);
  add("storage-join-away", Sample(urnet::SidecarStorageJoinAway));
  add("storage-join-looking", Sample(urnet::SidecarStorageJoinLooking));
  Snapshot bringing = Sample(urnet::SidecarStorageJoinBringing);
  bringing.done_byte_count = 410'000'000;
  bringing.total_byte_count = 1'240'000'000;
  add("storage-join-bringing", bringing);
  bringing.waits_id = urnet::SidecarStorageBringWaitsReaders;
  Readers readers;
  readers.key = "1";
  readers.name = "family-photos";
  readers.people_names = urnet::StringList{"alex@example.com", "robin@example.com"};
  readers.more_count = 3;
  bringing.readers = std::vector<Readers>{readers};
  add("storage-join-readers", bringing);
  bringing.waits_id = urnet::SidecarStorageBringWaitsHolder;
  bringing.readers.reset();
  add("storage-join-waits", bringing);
  Snapshot done = Sample(urnet::SidecarStorageJoinDone);
  add("storage-join-done", done);
  urnet::SidecarStorageStayedRow stay;
  stay.kind_id = urnet::SidecarStorageBroughtRepositories;
  stay.name = "client-site";
  stay.reason_id = urnet::SidecarStorageStaysNotAdmin;
  done.stays = std::vector<urnet::SidecarStorageStayedRow>{stay};
  add("storage-join-done-some", done);
  add("storage-join-declined", Sample(urnet::SidecarStorageJoinDeclined));
}
#endif

}  // namespace

void AddStorageJoin(Areas& areas) {
  areas.AddScreen(kStorageJoin, MakesScreen<StorageJoinScreen>());
  areas.AddPart("storage_join_first",
                [](Gtk::Widget&, const ScreenContext& context) -> Gtk::Widget* {
                  return Gtk::make_managed<JoinFirst>(context);
                });
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::storage
