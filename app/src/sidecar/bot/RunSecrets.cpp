// SPDX-License-Identifier: MPL-2.0
#include "sidecar/bot/RunSecrets.hpp"

#include <string.h>

#include <algorithm>

#include "DisplayText.hpp"
#include "I18n.hpp"
#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/bot/BotLink.hpp"
#include "sidecar/bot/BotWords.hpp"

namespace urnw::sidecar::bot {
namespace {

using Reading = urnet::SidecarPrivacySnapshot;
using Found = urnet::SidecarPrivacyRow;
using settings::AddCopies;
using settings::FoundName;

std::string Shown(const std::string& text) { return SanitizeExternalDisplayText(text); }

// What was selected, cleared when nobody holds it any more.
class Secret {
 public:
  explicit Secret(const Glib::ustring& text) : bytes_(text.raw().begin(), text.raw().end()) {}
  ~Secret() { explicit_bzero(bytes_.data(), bytes_.size()); }
  Secret(const Secret&) = delete;
  Secret& operator=(const Secret&) = delete;

  const uint8_t* data() const { return bytes_.data(); }
  int32_t size() const { return static_cast<int32_t>(bytes_.size()); }

 private:
  std::vector<uint8_t> bytes_;
};

// The controller names its fields as the core does, and gives its whole reading at once:
// this gives it the shape that ControllerHolder reads.
class Controller {
 public:
  explicit Controller(urnet::SidecarPrivacyViewController controller)
      : controller_(std::move(controller)) {}
  explicit operator bool() const { return static_cast<bool>(controller_); }
  auto addListener(std::function<void()> heard) const {
    return controller_.addListener(std::move(heard));
  }
  struct Snapshot {
    int64_t version = 0;
    Reading now;
  };
  std::optional<Snapshot> getSnapshotSince(int64_t version) const {
    std::optional<Reading> now = controller_.getSnapshot();
    if (!now || now->Version <= version) return std::nullopt;
    const int64_t read = now->Version;
    return Snapshot{read, *std::move(now)};
  }
  void start() const { controller_.start(); }
  void stop() const { controller_.stop(); }
  void close() const { controller_.close(); }
  const urnet::SidecarPrivacyViewController& sdk() const { return controller_; }

 private:
  urnet::SidecarPrivacyViewController controller_;
};

std::string Lines(const std::vector<std::string>& lines) {
  std::string text;
  for (const std::string& line : lines) {
    if (line.empty()) continue;
    if (!text.empty()) text += "\n";
    text += line;
  }
  return text;
}

Glib::RefPtr<Gio::MenuModel> RedactMenu() {
  static const Glib::RefPtr<Gio::Menu> menu = [] {
    auto made = Gio::Menu::create();
    auto item = Gio::MenuItem::create(T_("private_redact", "Redact"), "redact.selected");
    // with nothing selected, or no run to redact it from, it isn't there
    item->set_attribute_value("hidden-when",
                              Glib::Variant<Glib::ustring>::create("action-disabled"));
    made->append_item(item);
    return made;
  }();
  return menu;
}

}  // namespace

void OfferRedact(Gtk::Label& label,
                 std::function<std::function<void(const Glib::ustring&)>()> redact) {
  label.set_extra_menu(RedactMenu());
  auto actions = Gio::SimpleActionGroup::create();
  const auto action = actions->add_action("selected", [&label, redact] {
    int from = 0;
    int to = 0;
    const auto act = redact();
    if (!act || !label.get_selection_bounds(from, to)) return;
    act(label.get_text().substr(static_cast<size_t>(from), static_cast<size_t>(to - from)));
  });
  action->set_enabled(false);
  label.insert_action_group("redact", actions);
  // a label doesn't tell of its selection, so it is looked at as the menu is asked for,
  // before the label's own press opens it
  auto press = Gtk::GestureClick::create();
  press->set_button(0);
  press->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
  press->signal_pressed().connect(
      [&label, redact = std::move(redact), action](int, double, double) {
        int from = 0;
        int to = 0;
        action->set_enabled(label.get_selection_bounds(from, to) && redact());
      });
  label.add_controller(press);
}

class RunSecrets::Holder : public ControllerHolder<Controller, Controller::Snapshot> {
 public:
  using ControllerHolder::ControllerHolder;
};

RunSecrets::RunSecrets(Gtk::Widget& over, const ScreenContext& context)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), over_(over), context_(context) {
  title_ = Gtk::make_managed<Row>();
  title_->ShowWhole();
  title_->OnPress([this] {
    open_ = !open_;
    Draw();
  });
  head_.Add(*title_);
  append(head_);
  append(questions_);
  leaves_ = MakeNote(T_("private_commits",
                        "Commits aren’t changed. If this text is in one, change the password or "
                        "key."));
  append(*leaves_);
  local_ = MakeNote(T_("private_local", "Only on this device"));
  append(*local_);
  page_ = MakeButton(ButtonKind::Text,
                     {T_("private_title", "Privacy"), [this] { context_.open(PrivacyRoute()); }});
  page_->set_halign(Gtk::Align::START);
  append(*page_);
  append(filesRow_);
  set_visible(false);

  holder_ = std::make_unique<Holder>(context_.host.loops(), [this](const auto& snapshot) {
    reading_ = snapshot ? std::optional<Reading>(snapshot->now) : std::nullopt;
    // of the run before it nothing shows
    if (reading_ && reading_->Run != run_) reading_.reset();
    Draw();
    DrawPreview();
    DrawReach();
  });
  // with nothing found this is hidden, so the page says when it is in sight
  holder_->SetShown(over_.get_mapped());
  sight_ = std::make_unique<InSight>(over_, [this](bool shown) {
    holder_->SetShown(shown);
    if (shown) return;
    preview_.reset();
    reach_.reset();
    files_.reset();
  });
  connections_.push_back(context_.host.signal_sidecar().connect([this] { Follow(); }));
}

RunSecrets::~RunSecrets() {
  for (sigc::connection& connection : connections_) connection.disconnect();
}

void RunSecrets::SetRun(const std::string& run, const std::string& name) {
  const bool renamed = name != name_;
  name_ = name;
  if (run == run_) {
    if (renamed) Draw();
    return;
  }
  run_ = run;
  open_ = false;
  Follow();
}

void RunSecrets::Follow() {
  reading_.reset();
  preview_.reset();
  previewDigest_.clear();
  reach_.reset();
  reachTold_ = false;
  files_.reset();
  Draw();
  const Attached& attached = context_.host.attached();
  if (run_.empty() || !attached.sidecar) {
    holder_->Close();
    return;
  }
  holder_->Open([attached, run = run_] {
    return Controller(attached.sidecar->openRunPrivacyViewController(run));
  });
}

void RunSecrets::Decide(int64_t index, bool keep, bool all) {
  if (!reading_) return;
  holder_->Act([=, version = reading_->Version](const Controller& c) {
    c.sdk().decide(version, index, keep, all);
  });
}

void RunSecrets::Draw() {
  // by its place in this very reading, which a decision names
  std::vector<std::pair<const Found*, int64_t>> asked;
  if (reading_) {
    const auto& entries = ValuesOf(reading_->Entries);
    for (size_t i = 0; i < entries.size(); ++i) {
      if (entries[i].CanKeep) asked.emplace_back(&entries[i], static_cast<int64_t>(i));
    }
  }
  const bool files = DrawFiles();
  set_visible(!asked.empty() || files);
  for (Gtk::Widget* part : std::initializer_list<Gtk::Widget*>{&head_, &questions_, leaves_,
                                                               local_, page_})
    part->set_visible(!asked.empty());
  if (asked.empty()) {
    for (const auto& [key, card] : cards_) card->unparent();
    cards_.clear();
    return;
  }
  const auto count = static_cast<int64_t>(asked.size());
  title_->SetTitle(
      name_.empty() ? Format(T_("private_questions", "Review new secrets ({})"), CountText(count))
                    : Format(TN_("private_run_questions",
                                 "{0} new secret in run {1}: redact it from history?",
                                 "{0} new secrets in run {1}: redact them from history?",
                                 static_cast<unsigned long>(count)),
                             CountText(count), InSentence(Shown(name_))));
  if (open_) {
    title_->SetValue("");
  } else {
    title_->SetGo();
  }
  gtk_accessible_update_state(GTK_ACCESSIBLE(title_->gobj()), GTK_ACCESSIBLE_STATE_EXPANDED,
                              open_ ? TRUE : FALSE, -1);
  // a value's card stays the same widget while it asks, and the focus with it
  std::vector<std::pair<std::string, AttentionCard*>> kept;
  for (const auto& [found, index] : asked) {
    const auto held = std::find_if(cards_.begin(), cards_.end(),
                                   [&](const auto& card) { return card.first == found->Key; });
    AttentionCard* card = nullptr;
    if (held == cards_.end()) {
      card = Gtk::make_managed<AttentionCard>();
    } else {
      card = held->second;
      cards_.erase(held);
    }
    questions_.Put(*card, kept.empty() ? nullptr : kept.back().second);
    DrawQuestion(*card, *found, index);
    kept.emplace_back(found->Key, card);
  }
  for (const auto& [key, card] : cards_) card->unparent();
  cards_ = std::move(kept);
  questions_.set_visible(open_);
  leaves_->set_visible(open_ && std::any_of(asked.begin(), asked.end(), [](const auto& one) {
                         return one.first->NoteId == urnet::SidecarPrivacyNoteCommits;
                       }));
  local_->set_visible(open_ && reading_->DeviceOnly);
  page_->set_visible(open_);
}

// Only what the sdk offers for a value can be answered, and nothing while an answer is on
// its way.
void RunSecrets::DrawQuestion(AttentionCard& card, const Found& found, int64_t index) {
  std::vector<std::string> lines = {
      found.Recommended ? T_("private_recommended", "Recommended") : "",
      JoinFacts({Shown(found.Place), AgoText(found.FirstSeenMs)})};
  AddCopies(lines, found.Caveats);
  std::vector<Action> actions;
  const bool enabled = !reading_->Busy;
  if (found.CanRedact) {
    actions.push_back({T_("private_redact", "Redact"),
                       [this, index = index] { Decide(index, false, false); }, false, enabled});
  }
  if (found.CanKeep) {
    actions.push_back({T_("private_keep", "Keep"),
                       [this, index = index] { Decide(index, true, false); }, false, enabled});
  }
  if (found.CanRedactAll) {
    actions.push_back({T_("private_redact_all", "Redact all"),
                       [this, index = index] { Decide(index, false, true); }, false, enabled});
  }
  card.Show(
      JoinFacts({FoundName(found), found.Tail.empty() ? std::string()
                                                      : Format(T_("private_ends", "ends {}"),
                                                               InSentence(Shown(found.Tail)))}),
      Lines(lines), found.MaskedContext, std::move(actions));
}

// ---- what redacting a selected text reaches (T39) --------------------------------------------

void RunSecrets::Preview(const Glib::ustring& selected) {
  if (!canRedact() || selected.empty()) return;
  const auto secret = std::make_shared<const Secret>(selected);
  holder_->Act([secret, version = reading_->Version](const Controller& c) {
    c.sdk().preview(version, secret->data(), secret->size());
  });
}

void RunSecrets::Answer(bool confirm) {
  if (!reading_ || !reading_->Preview) return;
  holder_->Act([confirm, version = reading_->Version](const Controller& c) {
    c.sdk().confirmPreview(version, confirm);
  });
}

void RunSecrets::DrawPreview() {
  if (!reading_ || !reading_->Preview) {
    preview_.reset();
    previewDigest_.clear();
    return;
  }
  const bool opens = !preview_;
  if (opens) {
    preview_ = std::make_unique<LiveSheet>(over_, T_("private_redact", "Redact"),
                                           [this] { Answer(false); });
    previewWords_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
    preview_->column().append(*previewWords_);
    preview_->SetFoot(Action{T_("private_redact", "Redact"), [this] { Answer(true); }});
  }
  const auto& now = *reading_->Preview;
  std::vector<std::string> lines = {
      Format(T_("private_counts", "Matches {0} · Runs {1} · Exports {2}"),
             CountText(now.PlaceCount), CountText(now.RunCount), CountText(now.ExportCount)),
      now.MemoryCount + now.ThreadCount + now.OtherCount > 0
          ? Format(T_("private_counts_more",
                      "{0} memory notes · {1} threads · {2} other records"),
                   CountText(now.MemoryCount), CountText(now.ThreadCount),
                   CountText(now.OtherCount))
          : "",
      // a count that is not whole is never said as one that is
      now.Complete ? "" : T_("private_incomplete", "Only some history could be checked.")};
  for (const std::string& repository : ValuesOf(now.FileRepositories)) {
    lines.push_back(Format(
        T_("private_repository", "Also in a file’s name in {}. The name will stay the same."),
        InSentence(Shown(repository))));
  }
  if (now.NeverLeft)
    lines.push_back(T_("private_never_left", "It never left your devices in the clear."));
  AddCopies(lines, now.Caveats);
  if (reading_->DeviceOnly) lines.push_back(T_("private_local", "Only on this device"));
  lines.push_back(T_("private_copies", "Earlier copies and exports may still contain this value."));
  // a redaction never rewrites history (UI-115)
  lines.push_back(T_("private_commits",
                     "Commits aren’t changed. If this text is in one, change the password or "
                     "key."));
  const std::string digest = Lines(lines);
  if (digest != previewDigest_) {
    previewDigest_ = digest;
    while (auto* child = previewWords_->get_first_child()) previewWords_->remove(*child);
    for (const std::string& line : lines) {
      if (!line.empty()) previewWords_->append(*MakeWords(line));
    }
  }
  preview_->primary()->set_sensitive(!reading_->Busy);
  if (opens) preview_->present();
}

// What was redacted, and what no program reaches: once for each answer.
void RunSecrets::DrawReach() {
  if (!reading_ || reading_->Unreached.empty()) {
    reach_.reset();
    reachTold_ = false;
    return;
  }
  if (reachTold_) return;
  reachTold_ = true;
  reach_ = std::make_unique<LiveSheet>(over_, T_("private_redacted", "Redacted"), [] {});
  for (const std::string& line : settings::ReachLines(*reading_))
    reach_->column().append(*MakeWords(line));
  reach_->SetFoot(Action{T_("close", "Close"), [this] { reach_->close(); }});
  reach_->present();
}

// The files of harnesses that still hold what was redacted here, by the same row as on
// Privacy's page: over this card's own controller, whose search it is. Whether there is one.
bool RunSecrets::DrawFiles() {
  const bool has = reading_ && settings::PrivacyFiles::Has(*reading_);
  filesRow_.Show(has ? std::vector<std::string>{"files"} : std::vector<std::string>{},
                 [this](Row& row, size_t) {
                   settings::PrivacyFiles::ShowRow(row, *reading_);
                   row.OnPress([this] { OpenFiles(); });
                 });
  if (!reading_) files_.reset();
  if (files_) filesPart_->Show(&*reading_);
  return has;
}

void RunSecrets::OpenFiles() {
  files_ = std::make_unique<LiveSheet>(over_, T_("private_files_title", "Files of your harnesses"),
                                       [] {});
  filesPart_ = Gtk::make_managed<settings::PrivacyFiles>(
      *files_, settings::PrivacyFiles::Acts{
                   [this](int64_t version, int64_t index) {
                     holder_->Act([version, index](const Controller& c) {
                       c.sdk().searchStores(version, index);
                     });
                   },
                   [this](int64_t version, int64_t index, bool all) {
                     holder_->Act([version, index, all](const Controller& c) {
                       c.sdk().redactStore(version, index, all);
                     });
                   }});
  files_->column().append(*filesPart_);
  files_->SetFoot(Action{T_("close", "Close"), [this] { files_->close(); }});
  filesPart_->Show(&*reading_);
  files_->present();
}

void RunSecrets::ShowSample(const Reading& sample, const std::string& name) {
  run_ = sample.Run;
  name_ = name;
  reading_ = sample;
  open_ = true;
  Draw();
}

}  // namespace urnw::sidecar::bot
