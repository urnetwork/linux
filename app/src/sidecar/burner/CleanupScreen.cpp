// The Block Wizard (B23), its summary (B24), one sender from a message (B26), and one
// decision of Blocked senders changed. Nothing is blocked before the person confirms the
// summary.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "sidecar/burner/SenderWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

using Cleanup = urnet::SidecarMailCleanupViewController;
using CleanupSnapshot = urnet::SidecarMailCleanupSnapshot;
using Card = urnet::SidecarMailCleanupCard;

bool Running(const std::optional<urnet::SidecarMailTask>& task) {
  return task && task->state == urnet::SidecarMailTaskRunning;
}

class CleanupScreen : public Screen {
 public:
  explicit CleanupScreen(const ScreenContext& context)
      : Screen(context, context.route.screen == place::kBlockSender
                            ? T_("burner_cleanup_sender", "Block sender")
                            : T_("burner_cleanup_title", "Block Wizard")),
        single_(route().screen == place::kBlockSender) {
    EnsureBurnerCss();
    said_ = column().AddNote({});
    said_->set_visible(false);
    page_ = Gtk::make_managed<Column>();
    page_->set_margin(0);
    read_ = Gtk::make_managed<ReadBox>(*page_, 4);
    read_->OnRetry([this] { Act([](const Cleanup& cleanup) { cleanup.refresh(); }); });
    column().AddBlock(*read_);
    MakeCard();
    MakeSummary();
    done_ = Gtk::make_managed<MessageCard>();
    page_->AddCard(*done_);
    none_ = Gtk::make_managed<MessageCard>();
    none_->Say(single_ ? T_("burner_cleanup_history", "Blocked senders")
                       : T_("burner_cleanup_empty", "Nothing to clean up"));
    page_->AddCard(*none_);
    MakeFoot();
    if (!single_) {
      SetMenu({{T_("burner_cleanup_history", "Blocked senders"),
                [this] { this->context().open({place::kBlocked}); }}});
    }
  }

  void Connect() {
    cleanup_ = &Hold<Cleanup, CleanupSnapshot>(
        [to = route()](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          Cleanup cleanup = sidecar.openMailCleanupViewController(api);
          if (!cleanup) return cleanup;
          if (to.screen == place::kBlockSender) {
            cleanup.showSender(to.argument);
          } else if (to.screen == place::kChangeSender) {
            cleanup.showChange(PartOf(to.argument, 0), PartOf(to.argument, 1));
          } else {
            cleanup.showCleanup(to.argument == "spam");
          }
          return cleanup;
        },
        [this](const CleanupSnapshot* snapshot) { Draw(snapshot); });
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const CleanupSnapshot* snapshot) {
    if (!snapshot) {
      read_->Show(ViewOf(std::nullopt, {}));
      later_->set_visible(false);
      ShowFoot(false);
      return;
    }
    held_ = *snapshot;
    ReadWords words;
    // for one sender: they are decided already, or a cleanup is not finished
    words.empty = single_ ? T_("burner_cleanup_history", "Blocked senders")
                          : T_("burner_cleanup_empty", "Nothing to clean up");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    const ReadView view = ViewOf(snapshot->read, words);
    read_->Show(view);
    ShowSaid(*said_, TaskText(snapshot->task,
                              {{"burner_group_write_unknown", "Couldn’t confirm the change."},
                               [](const std::string&) {
                                 return Words{"burner_unavailable",
                                              "Mail isn’t available right now."};
                               }}));

    const std::string& at = snapshot->page;
    const Card* card = CardAt(snapshot->index);
    const bool cards =
        (at == urnet::SidecarMailCleanupPageCard || at == urnet::SidecarMailCleanupPageSender);
    const bool summary = at == urnet::SidecarMailCleanupPageSummary;
    const bool done = at == urnet::SidecarMailCleanupPageDone;
    card_->set_visible(cards && card);
    summary_->set_visible(summary);
    done_->set_visible(done);
    none_->set_visible(!cards && !summary && !done);
    if (cards && card) DrawCard(*card);
    if (summary) DrawSummary();
    if (done) {
      done_->Say(Format(T_("burner_cleanup_cleaned", "Cleaned up {} senders"),
                        CountText(snapshot->blocked_count)),
                 Action{T_("burner_cleanup_history", "Blocked senders"),
                        [this] { context().open({place::kBlocked}); }});
    }
    DrawFoot(card);
    ShowFoot(view.body == ReadBody::Content && (summary || done || (cards && card)));
  }

 private:
  void Act(std::function<void(const Cleanup&)> act) {
    if (cleanup_) cleanup_->Act(std::move(act));
  }
  void Leave() {
    const auto back = context().back;
    back();
  }
  const Card* CardAt(int64_t index) const {
    if (!held_.cards || index < 0 || index >= static_cast<int64_t>(held_.cards->size()))
      return nullptr;
    return &(*held_.cards)[static_cast<size_t>(index)];
  }

  // ---- one sender ----
  void MakeCard() {
    card_ = Gtk::make_managed<Column>();
    card_->set_margin(0);
    page_->AddBlock(*card_);
    progress_ = card_->AddNote({});
    question_ = MakeParagraph({});
    question_->add_css_class("title-3");
    question_->set_margin(0);
    card_->AddBlock(*question_);
    unsaved_ = Gtk::make_managed<MessageCard>();
    unsaved_->Say(T_("burner_group_write_unknown", "Couldn’t confirm the change."));
    card_->AddCard(*unsaved_);
    auto* facts = card_->AddGroup();
    for (Row** row : {&sender_, &stats_, &why_}) {
      *row = Gtk::make_managed<Row>();
      facts->Add(**row);
    }
    subjects_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
    subjects_->set_margin_start(16);
    subjects_->set_margin_end(16);
    card_->AddBlock(*subjects_);
    refusal_ = card_->AddNote(T_("burner_cleanup_refusal",
                                 "Blocked mail will be refused. The sender will know it wasn’t "
                                 "delivered."));
  }

  void DrawCard(const Card& card) {
    const std::string name = SanitizeExternalDisplayText(card.name);
    const int64_t count = held_.cards ? static_cast<int64_t>(held_.cards->size()) : 0;
    progress_->set_visible(!single_);
    progress_->set_text(
        JoinFacts({Format(T_("burner_cleanup_progress", "{0} of {1}"), CountText(held_.index + 1),
                          CountText(count)),
                   held_.resumed ? T_("burner_cleanup_resume", "Finish your last cleanup") : ""}));
    question_->set_visible(single_);
    question_->set_text(Format(T_("burner_cleanup_question", "Block {}?"), InSentence(card.name)));
    refusal_->set_visible(single_);
    unsaved_->set_visible(!card.key.empty() && held_.failed_key == card.key);
    if (!drawnCard_.Changes(StampOf(card))) return;
    // what the sender is known by, where it is not its name
    const std::string id = card.key.substr(card.key.find(':') + 1);
    sender_->SetTitle(name);
    sender_->SetNote(
        JoinFacts({id == card.name ? std::string() : AddressText(id), Say_(KindWords(card.kind)),
                   card.verified ? T_("burner_cleanup_verified", "Verified") : ""}));
    stats_->SetTitle(Format(T_("burner_cleanup_stats", "{0} emails in 60 days · {1} opened"),
                            CountText(card.message_count), CountText(card.opened_count)));
    std::vector<std::string> reasons;
    if (card.reason_ids) {
      for (const std::string& id : *card.reason_ids) {
        const std::string words = Say_(ReasonWords(id));
        if (std::find(reasons.begin(), reasons.end(), words) == reasons.end())
          reasons.push_back(words);
      }
    }
    stats_->SetNote(JoinFacts(reasons));
    why_->SetTitle(Say_(WhyWords(card.why_id)));
    while (auto* child = subjects_->get_first_child()) subjects_->remove(*child);
    if (card.subjects) {
      for (const std::string& subject : *card.subjects) {
        auto* line = Gtk::make_managed<Gtk::Label>(SanitizeExternalDisplayText(subject));
        line->add_css_class("ur-sc-body");
        line->set_xalign(0);
        line->set_wrap(true);
        line->set_wrap_mode(Pango::WrapMode::WORD_CHAR);
        line->set_lines(2);
        line->set_ellipsize(Pango::EllipsizeMode::END);
        subjects_->append(*line);
      }
    }
    subjects_->set_visible(card.subjects && !card.subjects->empty());
    // a screen reader hears whom the next choice is about
    if (!single_ && get_mapped()) Announce(*this, name);
  }

  // ---- every choice, before anything is blocked ----
  void MakeSummary() {
    summary_ = Gtk::make_managed<Column>();
    summary_->set_margin(0);
    page_->AddBlock(*summary_);
    counts_ = MakeParagraph({});
    counts_->set_margin(0);
    summary_->AddBlock(*counts_);
    background_ = summary_->AddNote({});
    summary_->AddNote(T_("burner_cleanup_refusal",
                         "Blocked mail will be refused. The sender will know it wasn’t "
                         "delivered."));
    choices_ = Gtk::make_managed<KeyedRows>();
    summary_->AddCard(*choices_);
  }

  void DrawSummary() {
    counts_->set_text(Format(T_("burner_cleanup_summary", "{0} blocked · {1} kept · {2} later"),
                             CountText(held_.blocked_count), CountText(held_.kept_count),
                             CountText(held_.later_count)));
    background_->set_visible(held_.unsubscribing_count > 0);
    background_->set_text(
        Format(T_("burner_cleanup_background", "Unsubscribing from {} in the background"),
               CountText(held_.unsubscribing_count)));
    std::vector<KeyedRows::Item> rows;
    if (held_.cards) {
      for (const Card& card : *held_.cards) {
        rows.push_back({card.key, card.name + "\n" + card.choice, [this, card](Row& row) {
                          row.SetTitle(SanitizeExternalDisplayText(card.name));
                          row.SetGo(Say_(ChoiceWords(card.choice)));
                          row.OnPress([this, key = card.key] {
                            Act([key](const Cleanup& cleanup) { cleanup.editCard(key); });
                          });
                        }});
      }
    }
    choices_->Show(rows);
  }

  // ---- the one step on from what shows ----
  void MakeFoot() {
    // Keep and the main choice under the card, and Later in the bar
    const auto choose = [this](const char* choice) {
      return Action{Say_(ChoiceWords(choice)), [this, choice] {
                      if (const Card* card = CardAt(held_.index)) Choose(card->key, choice);
                    }};
    };
    keep_ = MakeButton(ButtonKind::Secondary, choose(urnet::SidecarMailCleanupKeep));
    primary_ = MakeButton(ButtonKind::Primary, {" ", [this] { Primary(); }});
    auto* pair = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
    for (Gtk::Button* button : {keep_, primary_}) {
      button->set_hexpand(true);
      pair->append(*button);
    }
    foot_.append(*pair);
    others_.set_halign(Gtk::Align::CENTER);
    foot_.append(others_);
    later_ = MakeButton(ButtonKind::Text, choose(urnet::SidecarMailCleanupLater));
    later_->set_visible(false);
    SetBarAction(later_);
    before_ = MakeButton(ButtonKind::Text, {T_("back", "Back"), [this] {
                                              Act([](const Cleanup& cleanup) { cleanup.back(); });
                                            }});
    others_.append(*before_);
    cancel_ = MakeButton(ButtonKind::Text, {T_("cancel", "Cancel"), [this] { Leave(); }});
    others_.append(*cancel_);
  }

  void DrawFoot(const Card* card) {
    const std::string& at = held_.page;
    const bool running = Running(held_.task);
    const bool busy = held_.saving || running;
    const bool one = at == urnet::SidecarMailCleanupPageCard;
    const bool sender = at == urnet::SidecarMailCleanupPageSender;
    const bool summary = at == urnet::SidecarMailCleanupPageSummary;
    Glib::ustring label = T_("done", "Done");
    if ((one || sender) && card) label = Say_(ChoiceWords(card->primary));
    if (at == urnet::SidecarMailCleanupPageDone && held_.left_count > 0) {
      label = T_("burner_cleanup_more", "More to review");
    }
    if (primary_->get_label() != label) primary_->set_label(label);
    SetButtonBusy(*primary_, running);
    primary_->set_sensitive(!busy && (!summary || held_.can_finish));
    for (Gtk::Button* button : {keep_, later_}) {
      button->set_visible(one && card);
      button->set_sensitive(!busy);
    }
    before_->set_visible(held_.can_back);
    before_->set_sensitive(!busy);
    cancel_->set_visible(sender);
    others_.set_visible(sender || held_.can_back);
  }

  void Primary() {
    const std::string& at = held_.page;
    const Card* card = CardAt(held_.index);
    if (at == urnet::SidecarMailCleanupPageCard && card) {
      Choose(card->key, card->primary);
    } else if (at == urnet::SidecarMailCleanupPageSender && card) {
      Act([key = card->key](const Cleanup& cleanup) { cleanup.blockSender(key); });
    } else if (at == urnet::SidecarMailCleanupPageSummary) {
      Act([review = held_.review](const Cleanup& cleanup) { cleanup.finish(review); });
    } else if (at == urnet::SidecarMailCleanupPageDone && held_.left_count > 0) {
      Act([](const Cleanup& cleanup) { cleanup.more(); });
    } else {
      Leave();
    }
  }
  void Choose(const std::string& key, const std::string& choice) {
    Act([key, choice](const Cleanup& cleanup) { cleanup.choose(key, choice); });
  }
  void ShowFoot(bool shows) {
    if (drawnFoot_.Changes(shows)) SetFoot(shows ? &foot_ : nullptr);
  }

  const bool single_;
  ControllerHolder<Cleanup, CleanupSnapshot>* cleanup_ = nullptr;
  CleanupSnapshot held_;
  Gtk::Label* said_ = nullptr;
  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  Column* card_ = nullptr;
  Gtk::Label* progress_ = nullptr;
  Gtk::Label* question_ = nullptr;
  MessageCard* unsaved_ = nullptr;
  Row* sender_ = nullptr;
  Row* stats_ = nullptr;
  Row* why_ = nullptr;
  Gtk::Box* subjects_ = nullptr;
  Gtk::Label* refusal_ = nullptr;
  Column* summary_ = nullptr;
  Gtk::Label* counts_ = nullptr;
  Gtk::Label* background_ = nullptr;
  KeyedRows* choices_ = nullptr;
  MessageCard* done_ = nullptr;
  MessageCard* none_ = nullptr;
  Gtk::Box foot_{Gtk::Orientation::VERTICAL, 8};
  Gtk::Box others_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Button* primary_ = nullptr;
  Gtk::Button* keep_ = nullptr;
  Gtk::Button* later_ = nullptr;
  Gtk::Button* before_ = nullptr;
  Gtk::Button* cancel_ = nullptr;
  Drawn<bool> drawnFoot_;
  Drawn<std::string> drawnCard_;
};

}  // namespace

Screen* MakeCleanup(const ScreenContext& context) {
  auto* screen = Gtk::make_managed<CleanupScreen>(context);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
Screen* PreviewCleanup(const ScreenContext& context, const std::string& cleanup) {
  auto* screen = Gtk::make_managed<CleanupScreen>(context);
  screen->Alone();
  const auto drawn = SnapshotOf<CleanupSnapshot>(cleanup);
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
