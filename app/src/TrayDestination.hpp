// App pages reached from the desktop tray. No menu event can consent to
// pairing. Only the controls in the signed-in GTK window below can do that.
//
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <gtkmm.h>
#include <nlohmann/json.hpp>

#include <atomic>
#include <functional>
#include <set>
#include <memory>
#include <string>
#include <utility>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "NetworkBridgeReview.hpp"
#include "NetworkPairing.hpp"
#include "NetworkProgramPage.hpp"
#include "NetworkThreadPage.hpp"
#include "OrderedWorker.hpp"
#include "PaneKit.hpp"
#include "SdkHost.hpp"
#include "Ui.hpp"

namespace urnw::networkpage {

using Json = nlohmann::json;
using networkmenu::Screen;
using tray_network_menu::RowLabel;

// A returned handle may outlive the page if the account changed while the
// worker was opening it. Close on every path, including that one.
struct Session {
  urnet::Sidecar owner;
  ~Session() {
    if (owner) owner.close();
  }
};

class Page : public std::enable_shared_from_this<Page> {
 public:
  Page(OrderedWorker& worker, SdkHost& host, uint64_t epoch, networkmenu::Link link,
       networkmenu::Words words)
      : worker_(worker), host_(host), epoch_(epoch), link_(std::move(link)), words_(std::move(words)) {}

  void Show(GtkWindow* parent) {
    dialog_ = std::make_unique<Gtk::Window>();
    // hidden, not destroyed, however it closes: dialog_ owns it
    dialog_->set_hide_on_close(true);
    CloseOnDismiss(*dialog_);
    hidden_ = dialog_->signal_hide().connect([this] { Retire(); });
    window_ = dialog_->gobj();
    gtk_window_set_transient_for(window_, parent);
    gtk_window_set_modal(window_, true);
    gtk_window_set_title(window_, link_.title.c_str());
    gtk_window_set_default_size(window_, 440, 520);
    auto* scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    content_ = GTK_BOX(gtk_box_new(GTK_ORIENTATION_VERTICAL, 14));
    auto* box = GTK_WIDGET(content_);
    gtk_widget_set_margin_top(box, 24);
    gtk_widget_set_margin_bottom(box, 24);
    gtk_widget_set_margin_start(box, 24);
    gtk_widget_set_margin_end(box, 24);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), box);
    gtk_window_set_child(window_, scroll);
    Line(T_("loading", "Loading..."));
    gtk_window_present(window_);
    const auto weak = weak_from_this();
    worker_.Post([weak, host = &host_, epoch = epoch_] {
      auto session = std::make_shared<Session>();
      try {
        if (!weak.expired()) session->owner = host->OpenDesktopSidecar(epoch);
      } catch (const std::exception&) {
      }
      PostToMain([weak, session] {
        if (auto page = weak.lock(); page && page->Current()) page->Ready(session);
      });
    });
  }

  void Close() { Retire(); }

 private:
  OrderedWorker& worker_;
  SdkHost& host_;
  const uint64_t epoch_;
  networkmenu::Link link_;
  networkmenu::Words words_;
  std::unique_ptr<Gtk::Window> dialog_;
  sigc::connection hidden_;
  GtkWindow* window_ = nullptr;  // dialog_'s, while the page is open
  GtkBox* content_ = nullptr;
  std::shared_ptr<Session> session_;
  urnet::SidecarStorage storage_;
  urnet::Sub changes_;
  uint64_t programRead_ = 0;
  Json programPage_;
  uint64_t threadRead_ = 0;
  Json threadReview_;
  std::shared_ptr<std::atomic_bool> threadAction_;
  std::set<size_t> threadExpanded_;
  std::string threadFilter_;
  bool pending_ = false;
  bool failed_ = false;

  bool Current() const { return window_ && host_.TrayNetworkMenuAuthCurrent(epoch_); }

  void Retire() {
    window_ = nullptr;
    hidden_.disconnect();
    if (dialog_) {
      dialog_->set_visible(false);
      // what it showed goes with it, once its own signal is over
      PostToMain([closed = std::shared_ptr<Gtk::Window>(std::move(dialog_))] {});
    }
    InvalidateThreads();
    threadReview_ = nullptr;
    threadFilter_.clear();
    if (changes_) changes_.close();
    changes_.reset();
    storage_.reset();
    programPage_ = nullptr;
    if (session_ && session_->owner) session_->owner.close();
    session_.reset();
  }

  void Clear() {
    while (auto* child = gtk_widget_get_first_child(GTK_WIDGET(content_))) gtk_box_remove(content_, child);
  }

  void Line(const std::string& text, const char* style = nullptr) {
    auto* label = gtk_label_new(text.c_str());
    gtk_label_set_wrap(GTK_LABEL(label), true);
    gtk_label_set_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    if (style) gtk_widget_add_css_class(label, style);
    gtk_box_append(content_, label);
  }

  void Button(const std::string& label, std::function<void()> click) {
    auto* button = gtk_button_new_with_label(label.c_str());
    auto* action = new std::function<void()>(std::move(click));
    g_signal_connect_data(button, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
      // A redraw can destroy this very button.
      auto fn = *static_cast<std::function<void()>*>(data);
      fn();
    }), action, +[](gpointer data, GClosure*) {
      delete static_cast<std::function<void()>*>(data);
    }, G_CONNECT_DEFAULT);
    gtk_box_append(content_, button);
  }

  void Ready(const std::shared_ptr<Session>& session) {
    Clear();
    session_ = session;
    if (!session_->owner) {
      Line(T_("storage_unread", "Your storage couldn’t be read."));
      return;
    }
    if (link_.screen == Screen::Threads) {
      Threads();
      return;
    }
    if (link_.screen == Screen::Program || link_.screen == Screen::Programs) {
      Programs(link_.screen == Screen::Program ? link_.programId : std::string());
      return;
    }
    if (link_.screen == Screen::Bridge) {
      Bridge();
      return;
    }
    const auto weak = weak_from_this();
    storage_ = session_->owner.storage();
    changes_ = storage_.addListener([weak] {
      PostToMain([weak] {
        if (auto page = weak.lock(); page && page->Current() && !page->pending_) page->Storage();
      });
    });
    // Storage starts its first read when acquired. It may already have
    // finished before we subscribed, and an unchanged refresh sends no event.
    const auto initial = Json::parse(storage_.state(), nullptr, false);
    if (initial.is_object() && ((initial.contains("status") && initial.at("status").is_object()) ||
                                initial.contains("unavailable"))) {
      Storage();
    } else {
      Line(T_("loading", "Loading..."));
    }
    storage_.refresh();
  }

  // T35 always starts on a freshly opened session. A new enumeration,
  // loss of access or close invalidates pending reads and confirmations.
  void InvalidateThreads() {
    if (threadAction_) threadAction_->store(false);
    threadAction_.reset();
  }

  void ThreadFailure() {
    InvalidateThreads();
    Clear();
    Line(words_.lookup(networkmenu::kThreadUnavailable));
    Button(T_("refresh", "Refresh"), [this] { Threads(); });
  }

  void Threads() {
    if (!Current()) return;
    InvalidateThreads();
    const auto generation = ++threadRead_;
    if (changes_) changes_.close();
    changes_.reset();
    threadReview_ = nullptr;
    threadExpanded_.clear();
    threadFilter_.clear();
    Clear();
    Line(T_("loading", "Loading..."));
    const auto weak = weak_from_this();
    try {
      auto threads = session_->owner.threads();
      if (!threads) return ThreadFailure();
      changes_ = threads.addListener([weak, generation](std::string raw) {
        auto review = Json::parse(raw, nullptr, false);
        PostToMain([weak, generation, review = std::move(review)] {
          if (auto page = weak.lock(); page && page->Current() && generation == page->threadRead_) {
            page->InvalidateThreads();
            page->threadReview_ = review;
            page->threadExpanded_.clear();
            page->ThreadList();
          }
        });
      });
      if (!changes_) ThreadFailure();
    } catch (const std::exception&) {
      ThreadFailure();
    }
  }

  void ThreadList() {
    if (!Current()) return;
    InvalidateThreads();
    Clear();
    try {
      auto snapshot = ThreadSnapshot(threadReview_);
      const auto& groups = threadReview_.at("groups");
      size_t count = 0;
      for (const auto& group : groups) count += group.at("rows").size();
      if (snapshot.threadQuestions || snapshot.threadWork || snapshot.threadProblems) {
        Line(networkmenu::ThreadIndicator(snapshot, words_),
             snapshot.threadAmber ? "warning" : "title-3");
      }
      const auto settings = DefaultThreadViewSettings();
      const bool large = count > settings.searchAfter;
      if (!large) threadFilter_.clear();
      if (large) {
        auto* search = gtk_search_entry_new();
        gtk_editable_set_text(GTK_EDITABLE(search), threadFilter_.c_str());
        gtk_box_append(content_, search);
        DismissOnStopSearch(*Glib::wrap(GTK_SEARCH_ENTRY(search)));
        Button(T_("burner_search_title", "Search"), [this, search] {
          threadFilter_ = gtk_editable_get_text(GTK_EDITABLE(search));
          threadExpanded_.clear();
          ThreadList();
        });
      }
      const bool full = threadFilter_.empty();
      if (snapshot.threadWork && full) {
        Button(T_("bot_thr_all", "Finish all"), [this] {
          ThreadRequest({{"verb", "finish"}, {"all", true}});
        });
      }
      size_t position = 0;
      for (const auto& group : groups) {
        const auto section = position++;
        const auto heading = RowLabel(group.at("name").get<std::string>());
        const auto kind = group.at("kind").get<std::string>();
        const auto& rows = group.at("rows");
        std::vector<const Json*> visible;
        for (const auto& row : rows) {
          if (full || ThreadMatch(heading, row, threadFilter_)) visible.push_back(&row);
        }
        if (visible.empty()) continue;
        const bool compact = gtk_widget_get_width(GTK_WIDGET(window_)) < settings.compactWidth;
        const bool folding = full && kind != "waiting" &&
                             (large || (compact && count > settings.foldAfter));
        if (folding) {
          const bool folded = !threadExpanded_.count(section);
          Button(heading + " · " + std::to_string(rows.size()) + (folded ? " ▸" : " ▾"),
                 [this, section, folded] {
            if (folded) threadExpanded_.insert(section);
            else threadExpanded_.erase(section);
            ThreadList();
          });
          if (folded) continue;
        } else {
          Line(heading, "heading");
        }
        if (full && kind == "repository") {
          for (const auto* item : visible) {
            const auto repository = item->value("repository", "");
            if (ThreadCanReview(*item) && item->at("kind") == "work" && !repository.empty()) {
              Button(T_("bot_thr_all", "Finish all"), [this, repository] {
                ThreadRequest({{"verb", "finish"}, {"repository", repository}, {"all", true}});
              });
              break;
            }
          }
        }
        if (full && kind == "backlog" && !group.value("backlog", "").empty()) {
          Button(T_("bot_thr_drop", "Drop"), [this, backlog = group.at("backlog")] {
            ThreadRequest({{"verb", "drop"}, {"backlog", backlog}});
          });
        }
        for (const auto* item : visible) ThreadItem(*item);
      }
    } catch (const std::exception&) {
      ThreadFailure();
    }
  }

  void ThreadItem(const Json& row) {
    const auto kind = row.at("kind").get<std::string>();
    const auto state = row.at("state").get<std::string>();
    const auto id = row.at("id").get<std::string>();
    const auto revision = row.at("revision").get<std::string>();
    if (row.value("untrusted", false)) Line(T_("bot_thr_untrusted", "Untrusted content"), "warning");
    Line(RowLabel(row.at("title").get<std::string>()), row.value("amber", false) ? "warning" : "heading");
    for (const auto* field : {"why", "next", "repository", "branch", "worktree", "device", "source", "closed"}) {
      const auto text = RowLabel(row.value(field, ""));
      if (!text.empty()) Line(text);
    }
    if (row.contains("paths")) {
      for (const auto& path : row.at("paths")) Line(RowLabel(path.get<std::string>()));
    }
    if (kind == "problem" && row.contains("problemRunIds")) {
      Line(Format(T_("bot_thr_reports", "Runs reporting this problem · {}"), row.at("problemRunIds").size()));
    }
    if (row.contains("ageMillis") && state != "dropped" && state != "finished") {
      Line(RelativeTime(row.at("ageMillis").get<int64_t>() / 1000), "dim-label");
    }
    if (!ThreadCanReview(row)) {
      if (row.value("unverified", false)) Line(words_.lookup(networkmenu::kThreadUnavailable));
      return;
    }
    if (state == "dropped") {
      Button(T_("bot_thr_restore", "Restore"), [this, id, revision] {
        ThreadRequest({{"verb", "restore"}, {"id", id}}, revision);
      });
      return;
    }
    if (row.value("what", "") != "pull request") {
      Button(kind == "problem" ? T_("bot_thr_fixed", "Fixed") : T_("bot_thr_finish", "Finish"),
             [this, id, revision] { ThreadRequest({{"verb", "finish"}, {"id", id}}, revision); });
    }
    if (kind == "question" && !row.value("default", "").empty()) {
      Line(RowLabel(row.at("default").get<std::string>()));
      Button(T_("bot_thr_recommended", "Use recommendation"), [this, id, revision] {
        ThreadRequest({{"verb", "finish"}, {"id", id}, {"recommended", true}}, revision);
      });
    }
    if (!row.contains("question")) {
      Button(T_("bot_thr_drop", "Drop"), [this, id, revision] {
        ThreadRequest({{"verb", "drop"}, {"id", id}}, revision);
      });
    }
  }

  // Match only the visible review fields, never digests or opaque action ids.
  static bool ThreadMatch(const std::string& heading, const Json& row, const std::string& query) {
    const auto folded = [](const std::string& text) {
      gchar* value = g_utf8_casefold(text.c_str(), -1);
      const std::string result(value);
      g_free(value);
      return result;
    };
    auto text = heading;
    for (const auto* field : {"title", "why", "next", "repository", "branch", "device", "source", "closed"}) {
      text += "\n" + RowLabel(row.value(field, ""));
    }
    return folded(text).find(folded(query)) != std::string::npos;
  }

  // Skip a queued request once navigation, a new record or account
  // teardown has superseded this review. The SDK checks it again at use.
  void ThreadRequest(const Json& choice, const std::string& revision = {}, const std::string& digest = {}) {
    if (!Current() || !session_ || !threadReview_.is_object()) return;
    InvalidateThreads();
    const auto gate = threadAction_ = std::make_shared<std::atomic_bool>(true);
    const auto cursor = threadReview_.at("cursor").get<std::string>();
    Clear();
    Line(T_("loading", "Loading..."));
    const auto weak = weak_from_this();
    if (!worker_.Post([weak, gate, session = session_, host = &host_, epoch = epoch_,
                       cursor, choice, revision, digest] {
      const auto live = [&] {
        return gate->load() && !weak.expired() && host->AuthEpochCurrent(epoch) && host->IsLoggedIn();
      };
      if (!live()) return;
      Json preview;
      bool completed = false;
      try {
        auto threads = session->owner.threads();
        RequireThread(static_cast<bool>(threads));
        auto current = Json::parse(threads.list());
        RequireThread(live() && current.at("cursor") == cursor);
        const auto request = choice.dump();
        if (digest.empty()) {
          preview = Json::parse(threads.preview(request));
        } else {
          const auto verb = choice.at("verb").get<std::string>();
          RequireThread(live());
          if (verb == "finish") threads.finish(request, digest);
          else if (verb == "restore") threads.restore(request, digest);
          else if (verb == "drop") threads.drop(request, digest);
          else RequireThread(false);
          completed = true;
        }
      } catch (const std::exception&) {
        preview = nullptr;
      }
      PostToMain([weak, gate, choice, revision, preview = std::move(preview), completed] {
        if (auto page = weak.lock(); page && gate->load() && page->Current()) {
          if (completed) page->Threads();
          else if (preview.is_object()) page->ThreadSheet(choice, revision, preview);
          else page->ThreadFailure();
        }
      });
    })) ThreadFailure();
  }

  // Refuse confirmation if displaying the authenticated terms would
  // remove characters. Multiline text remains multiline plain text.
  void ThreadTerms(const Json& preview) {
    const auto term = [this](const std::string& text, const char* style = nullptr) {
      RequireThread(text.find('\0') == std::string::npos && SanitizeExternalDisplayText(text) == text);
      Line(text, style);
    };
    if (preview.value("untrusted", false)) Line(T_("bot_thr_untrusted", "Untrusted content"), "warning");
    term(preview.at("title").get<std::string>(), "heading");
    if (preview.contains("lines") && !preview.at("lines").is_null()) {
      RequireThread(preview.at("lines").is_array());
      for (const auto& line : preview.at("lines")) term(line.get<std::string>());
    }
    if (preview.contains("blocked")) term(preview.at("blocked").get<std::string>(), "warning");
    if (preview.contains("members")) {
      RequireThread(preview.at("members").is_array());
      for (const auto& item : preview.at("members")) {
        RequireThread(!item.contains("members"));
        ThreadTerms(item);
      }
    }
  }

  void ThreadSheet(Json choice, const std::string& revision, const Json& preview) {
    Clear();
    try {
      Button(T_("back", "Back"), [this] { ThreadList(); });
      if (!revision.empty()) RequireThread(preview.value("revision", "") == revision);
      ThreadTerms(preview);
      const auto need = preview.value("need", "");
      if (need == "answer") {
        auto* input = gtk_entry_new();
        gtk_box_append(content_, input);
        Button(T_("bot_thr_review", "Review"), [this, choice, revision, input]() mutable {
          choice["answer"] = gtk_editable_get_text(GTK_EDITABLE(input));
          if (choice.at("answer") != "") ThreadRequest(choice, revision);
        });
      } else if (need == "answers") {
        ThreadQuestions(choice, revision, preview.at("question"));
      } else if (need == "practice") {
        if (choice.value("all", false) && !choice.contains("repository")) {
          Line(T_("bot_thr_one_repository", "Choose a practice in each repository first"));
          return;
        }
        Button(T_("bot_thr_merge", "Merge and push"), [this, choice, revision]() mutable {
          choice["practice"] = "merge";
          ThreadRequest(choice, revision);
        });
        Button(T_("bot_thr_pull", "Open a pull request"), [this, choice, revision]() mutable {
          choice["practice"] = "pull_request";
          ThreadRequest(choice, revision);
        });
      }
      if (!ThreadCanConfirm(preview, revision)) return;
      const auto verb = choice.at("verb").get<std::string>();
      if (verb == "drop" && choice.contains("id") && !choice.value("closePull", false) &&
          preview.value("closePullAvailable", false)) {
        Button(T_("bot_thr_close_pull", "Close the pull request too"), [this, choice, revision]() mutable {
          choice["closePull"] = true;
          ThreadRequest(choice, revision);
        });
      }
      if (verb == "finish" && !choice.value("always", false) && !preview.value("untrusted", false) &&
          preview.contains("plan") && preview.at("plan").at("items").size() == 1) {
        Button(T_("bot_thr_always", "Always for this repository"), [this, choice, revision]() mutable {
          choice["always"] = true;
          ThreadRequest(choice, revision);
        });
      }
      const auto action = verb == "drop" ? T_("bot_thr_drop", "Drop")
                          : verb == "restore" ? T_("bot_thr_restore", "Restore")
                                              : T_("bot_thr_finish", "Finish");
      const auto digest = preview.at("digest").get<std::string>();
      Button(action, [this, choice, revision, digest] { ThreadRequest(choice, revision, digest); });
    } catch (const std::exception&) {
      ThreadFailure();
    }
  }

  // Never preselect a recommendation. A reply and choices are mutually
  // exclusive and every answer is reviewed before the signed application.
  void ThreadQuestions(Json choice, const std::string& revision, const Json& card) {
    struct Input {
      std::vector<GtkCheckButton*> options;
      GtkWidget* other = nullptr;
    };
    std::vector<Input> inputs;
    const auto& questions = card.at("questions");
    RequireThread(questions.is_array() && !questions.empty());
    bool recommended = true;
    for (const auto& question : questions) {
      Input input;
      Line(RowLabel(question.at("header").get<std::string>()), "heading");
      Line(RowLabel(question.at("question").get<std::string>()));
      const auto& options = question.at("options");
      RequireThread(options.is_array() && !options.empty());
      const bool multi = question.value("multi_select", false);
      const int proposed = question.value("recommended", -1);
      recommended = recommended && proposed >= 0 && static_cast<size_t>(proposed) < options.size();
      for (const auto& item : options) {
        const auto label = RowLabel(item.at("label").get<std::string>());
        auto* button = GTK_CHECK_BUTTON(gtk_check_button_new_with_label(label.c_str()));
        if (!multi) {
          if (!input.options.empty()) gtk_check_button_set_group(button, input.options.front());
          // one of more: a row with a check, not the platform's ring
          auto* words = Gtk::make_managed<Gtk::Label>(label);
          words->set_xalign(0);
          words->set_wrap(true);
          kit::MakeChoice(*Glib::wrap(button), *words);
          kit::SetAccessibleLabel(*Glib::wrap(button), label);
        }
        if (proposed == static_cast<int>(input.options.size())) {
          gtk_widget_set_tooltip_text(GTK_WIDGET(button), T_("bot_thr_recommended", "Use recommendation"));
        }
        gtk_box_append(content_, GTK_WIDGET(button));
        input.options.push_back(button);
        Line(RowLabel(item.at("description").get<std::string>()), "dim-label");
        if (item.contains("preview")) Line(RowLabel(item.at("preview").get<std::string>()));
      }
      input.other = gtk_entry_new();
      gtk_entry_set_placeholder_text(GTK_ENTRY(input.other), T_("bot_thr_reply", "Reply"));
      gtk_box_append(content_, input.other);
      inputs.push_back(std::move(input));
    }
    if (recommended) {
      Button(T_("bot_thr_recommended", "Use recommendation"), [this, choice, revision]() mutable {
        choice["recommended"] = true;
        ThreadRequest(choice, revision);
      });
    }
    Button(T_("bot_thr_review", "Review"), [this, choice, revision, inputs]() mutable {
      Json answers = Json::array();
      for (const auto& input : inputs) {
        Json answer = {{"question", answers.size()}};
        const std::string other = gtk_editable_get_text(GTK_EDITABLE(input.other));
        std::vector<size_t> selected;
        for (size_t i = 0; i < input.options.size(); ++i) {
          if (gtk_check_button_get_active(input.options[i])) selected.push_back(i);
        }
        if (other.empty() == selected.empty()) {
          gtk_widget_grab_focus(input.other);
          return;
        }
        if (other.empty()) answer["choices"] = selected;
        else answer["other"] = other;
        answers.push_back(std::move(answer));
      }
      choice["answers"] = std::move(answers);
      ThreadRequest(choice, revision);
    });
  }

  // T13 and T14 use a fresh list or show. The selected program's live
  // subscription ends before leaving the page or changing account.
  void Programs(const std::string& id) {
    if (!Current()) return;
    if (changes_) changes_.close();
    changes_.reset();
    programPage_ = nullptr;
    const auto read = ++programRead_;
    Clear();
    Line(T_("loading", "Loading..."));
    const auto weak = weak_from_this();
    worker_.Post([weak, session = session_, read, id] {
      if (weak.expired()) return;
      Json result;
      try {
        auto programs = session->owner.programs();
        result = Json::parse(id.empty() ? programs.list(R"({"status":true})") : programs.show(id));
      } catch (const std::exception&) {
      }
      PostToMain([weak, read, id, result = std::move(result)] {
        if (auto page = weak.lock(); page && page->Current() && page->programRead_ == read) {
          page->PresentPrograms(id, result);
        }
      });
    });
  }

  void PresentPrograms(const std::string& id, const Json& result, bool subscribe = true) {
    Clear();
    const auto title = words_.lookup(networkmenu::kProgramsText);
    gtk_window_set_title(window_, title.c_str());
    try {
      if (id.empty()) {
        const auto items = ProgramsOf(result);
        if (items.empty()) Line(T_("programs_empty", "No programs yet"));
        std::string section;
        for (const auto& item : items) {
          if (item.section != section) {
            section = item.section;
            Line(SectionTitle(section), "title-2");
          }
          const auto& row = item.program;
          const auto selected = row.at("id").get<std::string>();
          Button(RowLabel(row.at("name").get<std::string>()), [this, selected] { Programs(selected); });
          if (row.contains("status")) ProgramState(selected, row.at("status"));
          ProgramInfo(row);
        }
      } else {
        const auto& row = result.at("program");
        if (row.at("id") != id) throw std::invalid_argument("program changed");
        const auto name = RowLabel(row.at("name").get<std::string>());
        gtk_window_set_title(window_, name.c_str());
        Button(title, [this] { Programs({}); });
        if (result.contains("status")) ProgramState(id, result.at("status"));
        Line(RowLabel(result.value("description", "")));
        ProgramInfo(row);
        for (const auto& node : result.at("nodes")) {
          std::string text = node.at("name");
          for (const auto key : {"role", "model", "state"}) {
            if (!MaybeText(node, key).empty()) text += networkmenu::kSeparator + MaybeText(node, key);
          }
          Line(RowLabel(text));
        }
        if (result.at("runs").empty()) Line(T_("program_status_no_runs", "No runs yet"));
        for (const auto& run : result.at("runs")) {
          Line(RowLabel(run.value("entry", "") + networkmenu::kSeparator + run.value("started", "")));
          Spend(run);
        }
        if (subscribe) {
          programPage_ = result;
          auto programs = session_->owner.programs();
          const auto read = programRead_;
          changes_ = programs.subscribe(id, [weak = weak_from_this(), id, read](std::string status) {
            PostToMain([weak, id, read, status = std::move(status)] {
              auto page = weak.lock();
              if (!page || !page->Current() || page->programRead_ != read) return;
              auto updated = Json::parse(status, nullptr, false);
              if (!updated.is_object() || !updated.contains("program") || updated.at("program") != id) return;
              auto& result = page->programPage_;
              if (result.contains("status") && updated == result.at("status")) return;
              result["status"] = std::move(updated);
              page->PresentPrograms(id, result, false);
            });
          });
        }
      }
      if (result.contains("unavailable") && !result.at("unavailable").empty()) {
        Line(T_("programs_partial", "Some details of your programs couldn't be read."));
      }
    } catch (const std::exception&) {
      Clear();
      Line(words_.lookup(networkmenu::kProgramsFailedText));
    }
    Button(T_("refresh", "Refresh"), [this, id] { Programs(id); });
  }

  void Spend(const Json& row) {
    const auto amount = row.find("spend_today_nano_usd");
    if (amount == row.end() || !amount->is_number_integer()) return;
    auto value = amount->get<int64_t>();
    if (value < 0) return;
    std::string cents = std::to_string(value % 1000000000 + 1000000000).substr(1);
    while (cents.size() > 2 && cents.back() == '0') cents.pop_back();
    Line(Format(T_("programs_row_spend_today", "{} today"),
                "$" + std::to_string(value / 1000000000) + "." + cents));
  }

  void ProgramInfo(const Json& row) {
    if (row.value("favorite", false)) Line(T_("programs_favorite", "Favorite"));
    if (!MaybeText(row, "source").empty()) Line(RowLabel(MaybeText(row, "source")));
    const auto total = row.value("agents_total", 0);
    Line(Format(TN_("programs_row_agents", "{0} of {1} agent running", "{0} of {1} agents running", total),
                row.value("agents_running", 0), total));
    if (row.contains("places")) {
      for (const auto& place : row.at("places")) Line(RowLabel(Place(place)));
    }
    Spend(row);
    if (row.contains("schedule")) {
      const auto& schedule = row.at("schedule");
      if (schedule.value("paused", false)) Line(T_("programs_row_schedule_paused", "Schedule paused"));
      else Line(Format(T_("programs_row_next_run", "Next run {}"), RowLabel(schedule.value("next_run", ""))));
    }
  }

  void ProgramState(const std::string& id, const Json& status) {
    const auto row = ProgramOf(id, status);
    if (status.contains("progress")) {
      const auto& progress = status.at("progress");
      const auto goal = MaybeText(progress, "goal");
      if (!goal.empty()) Line(RowLabel(goal), "heading");
      if (progress.contains("fraction") && progress.at("fraction").is_number()) {
        auto* bar = gtk_progress_bar_new();
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(bar), progress.at("fraction").get<double>());
        gtk_box_append(content_, bar);
      }
    }
    Line(networkmenu::BusyDot(row) + " " + RowLabel(words_.progress(row)));
    if (!MaybeText(status, "activity").empty()) Line(RowLabel(MaybeText(status, "activity")));
  }

  // A publication disclosure is always read from the verified policy, and
  // shown in full before a person can acknowledge it in the app.
  void Bridge() {
    Clear();
    Line(T_("loading", "Loading..."));
    worker_.Post([weak = weak_from_this(), session = session_] {
      Json result;
      std::optional<Publication> shown;
      try {
        if (weak.expired()) return;
        result = Json::parse(session->owner.listeners().list(R"({"include_own_view":true})"));
        if (result.value("disclosure", "") != "acknowledged") {
          shown = PublicationOf(result, Json::parse(session->owner.disclosures()));
        }
      } catch (const std::exception&) {
        result = nullptr;
      }
      PostToMain([weak, result = std::move(result), shown = std::move(shown)] {
        if (auto page = weak.lock(); page && page->Current()) page->ShowBridge(result, shown);
      });
    });
  }

  // Entered from the app's own buttons only. Re-read the exact list
  // before a first publication, or bind consent to the text just shown.
  void AcceptInBridge(std::optional<Publication> shown, Json list) {
    if (!Current()) return;
    Clear();
    Line(T_("loading", "Loading..."));
    worker_.Post([weak = weak_from_this(), session = session_, shown, list = std::move(list)] {
      bool accepted = false;
      try {
        if (weak.expired()) return;
        if (shown) {
          session->owner.ackDisclosureShown("listeners:publish", shown->version, shown->revision, shown->locale);
          accepted = true;
        } else {
          auto listeners = session->owner.listeners();
          if (Json::parse(listeners.list(R"({"include_own_view":true})")) == list) {
            listeners.confirm();
            accepted = true;
          }
        }
      } catch (const std::exception&) {
      }
      PostToMain([weak, accepted] {
        if (auto page = weak.lock(); page && page->Current()) {
          page->failed_ = !accepted;
          page->Bridge();
        }
      });
    });
  }

  void ShowBridge(const Json& result, const std::optional<Publication>& shown) {
    Clear();
    Line(words_.lookup(networkmenu::kListenersText), "title-2");
    const auto unavailable = T_("bridge_publish_unavailable", "Publishing consent could not be verified");
    if (failed_) Line(unavailable, "error");
    try {
      if (shown) {
        Line("listeners:publish · v" + std::to_string(shown->version), "heading");
        if (!shown->label.empty()) Line(shown->label, "heading");
        Line(shown->summary);
        Line(shown->asks);
        Line(T_("support_exposed", "Could be exposed"), "heading");
        for (const auto& text : shown->exposed) Line(text);
        Line(T_("support_private", "Private"), "heading");
        for (const auto& text : shown->privateItems) Line(text);
        Button(T_("support_understand", "I understand"), [this, shown] { AcceptInBridge(shown, nullptr); });
      } else if (!result.is_object() || result.value("v", 0) != 1 ||
                 result.value("disclosure", "") != "acknowledged" || !result.at("devices").is_array()) {
        Line(unavailable);
      } else {
        for (const auto& group : result.at("devices")) {
          Line(RowLabel(group.value("name", "")), "heading");
          if (!group.contains("entries")) continue;
          for (const auto& row : group.at("entries")) {
            networkmenu::ListenerEntry entry;
            entry.kind = row.value("kind", "");
            entry.address = ReviewEndpoint(row);
            entry.description = row.value("desc", "");
            entry.badge = row.value("badge", "");
            entry.rule = row.value("rule", "");
            Line(RowLabel(networkmenu::ListenerLabel(entry, words_)));
          }
          if (MayPublish(result, group)) {
            Button(T_("network_publish_listeners", "Publish this device’s listeners"),
                   [this, result] { AcceptInBridge({}, result); });
          }
        }
      }
    } catch (const Json::exception&) {
      Clear();
      Line(unavailable);
    }
    Button(T_("refresh", "Refresh"), [this] { if (Current()) Bridge(); });
  }

  void Storage() {
    Clear();
    try {
      const auto state = Json::parse(storage_.state());
      const auto& status = state.at("status");
      if (!status.is_object() || !Available(state, "status")) {
        Line(T_("storage_unread", "Your storage couldn’t be read."));
      } else if (link_.screen == Screen::PairedDevices) {
        ShowPairings(state);
      } else {
        ShowStorage(status);
      }
    } catch (const std::exception&) {
      Clear();
      Line(T_("storage_unread", "Your storage couldn’t be read."));
    }
    Button(T_("refresh", "Refresh"), [this] {
      if (Current()) {
        failed_ = false;
        storage_.refresh();
        Storage();
      }
    });
  }

  void ShowStorage(const Json& status) {
    const auto bytes = [&](const char* field) {
      return FormatByteCountCompact(status.value(field, int64_t{0}));
    };
    if (status.value("holder_this", false)) {
      Line(T_("storage_on_this_device", "On this device"), "title-2");
      if (status.contains("cap_byte_count")) {
        Line(Format(T_("storage_store_cap", "This device holds {0}, capped at {1}"),
                    bytes("store_byte_count"), bytes("cap_byte_count")));
      }
      if (status.value("mode", "") == "island") {
        Button(words_.pairedTitle(status.value("paired_count", 0)), [this] {
          if (!Current()) return;
          link_.screen = Screen::PairedDevices;
          Storage();
        });
      }
    } else if (status.value("mode", "") == "network") {
      networkmenu::Snapshot snapshot;
      snapshot.syncHolder = RowLabel(status.value("holder", ""));
      snapshot.syncWaitingCount = status.value("queued_count", 0);
      snapshot.syncOffline = !status.value("holder_reachable", false);
      Line(words_.store(snapshot.syncHolder), "title-2");
      if (snapshot.syncOffline || snapshot.syncWaitingCount > 0) Line(words_.sync(snapshot));
      if (status.contains("cache_cap_byte_count")) {
        Line(Format(T_("storage_cache_cap", "This device’s cache: {0} of {1}"),
                    bytes("cache_byte_count"), bytes("cache_cap_byte_count")));
      }
    } else {
      Line(StorageKept(status.value("mode", "")));
    }
    if (status.contains("disk_free_byte_count")) {
      Line(Format(T_("storage_size_and_room", "{0} stored · {1} free on its disk"),
                  bytes("store_byte_count"), bytes("disk_free_byte_count")));
    }
  }

  // A mode is "" until the network's plan is known, and nothing is said of it before.
  static std::string StorageKept(const std::string& mode) {
    if (mode == "hosted") return T_("storage_hosted_line", "Compute plans and Team keep a hosted copy of your storage, encrypted so only your devices can read it.");
    return T_("storage_where_not_known", "It isn’t known yet where your data lives.");
  }

  void ShowPairings(const Json& state) {
    const auto& status = state.at("status");
    const auto title = words_.pairedTitle(status.value("paired_count", 0));
    gtk_window_set_title(window_, title.c_str());
    if (!CanPair(state)) {
      const auto mode = status.value("mode", "");
      if (mode == "island") Line(T_("storage_unread", "Your storage couldn’t be read."));
      else if (mode == "network") Line(T_("network_pair_indexer", "A store indexer keeps one storage for all your devices and replaces these pairings."));
      else Line(StorageKept(mode));
      return;
    }
    Line(T_("network_pair_explained",
            "Paired devices reach each other’s services and bot sessions, and a device paired "
            "with the one that receives your mail reads it from there. Each still keeps its own "
            "storage."));
    if (failed_) Line(T_("storage_act_refused", "That change didn’t go through."), "error");
    const bool open = PairingOpen(state);
    if (!open) PairButton(state, words_.lookup(networkmenu::kPairText), {PairAct::Open, {}, {}, {}});
    else Line(words_.lookup(networkmenu::kPairHelp));
    for (const auto& row : state.at("pairings")) {
      const auto peer = row.value("peer_id", "");
      const auto id = row.value("pairing_id", "");
      const auto phase = row.value("state", "");
      auto name = RowLabel(row.value("peer", peer));
      if (phase == "paired") name += networkmenu::kSeparator + words_.paired;
      if (phase == "ended" || phase == "retired") name += std::string(networkmenu::kSeparator) + T_("disconnected", "Disconnected");
      Line(name, "heading");
      const auto since = row.value("since_millis", int64_t{0});
      if (since > 0) Line(LocalDateTime(since / 1000));
      if (phase == "paired" || phase == "ended") {
        if (row.value("hand_off_pending", false)) Line(words_.lookup(networkmenu::kWaitingText));
        PairButton(state, T_("network_pair_unpair", "Unpair"), {PairAct::Unpair, peer, id, {}});
      } else if (phase == "incoming") {
        Line(T_("network_pair_offer", "Wants to pair with this device"));
        PairButton(state, words_.lookup(networkmenu::kPairText), {PairAct::Start, peer, id, {}});
      } else if (phase == "confirming" && !row.value("confirmed", false) && open) {
        const auto number = row.value("number", "");
        if (!SafetyNumber(number)) {
          Line(T_("storage_unread", "Your storage couldn’t be read."));
          continue;
        }
        Line(number, "monospace");
        PairButton(state, T_("network_pair_mismatch", "Doesn’t match"), {PairAct::Mismatch, peer, id, number});
        PairButton(state, T_("network_pair_match", "Numbers match"), {PairAct::Match, peer, id, number});
      } else if (phase == "offered" || phase == "confirming") {
        Line(words_.lookup(networkmenu::kWaitingText));
      }
    }
    if (open) {
      for (const auto& device : state.at("candidates")) {
        const auto peer = device.value("sidecar_id", "");
        PairButton(state, RowLabel(device.value("name", peer)), {PairAct::Start, peer, {}, {}});
      }
    }
    Line(T_("network_pair_indexer", "A store indexer keeps one storage for all your devices and replaces these pairings."));
  }

  void PairButton(const Json& state, const std::string& label, PairAction action) {
    if (!Permitted(state, action)) return;
    Button(label, [this, action] {
      if (!Current() || pending_) return;
      try {
        if (!Permitted(Json::parse(storage_.state()), action)) {
          Storage();
          return;
        }
        pending_ = true;
        gtk_widget_set_sensitive(GTK_WIDGET(content_), false);
        const auto finish = [weak = weak_from_this()](bool ok) {
          PostToMain([weak, ok] {
            if (auto page = weak.lock(); page && page->Current()) page->AfterAction(ok);
          });
        };
        const auto done = [finish](auto result, auto error) { finish(!error && result && result->ok); };
        auto pairs = storage_.pairings();
        switch (action.kind) {
          case PairAct::Open: pairs.open(done); break;
          case PairAct::Start:
            pairs.start(action.peer, [finish](auto result, auto error) { finish(!error && result.has_value()); });
            break;
          case PairAct::Match:
          case PairAct::Mismatch:
            pairs.confirm(action.pairing, action.kind == PairAct::Match, done);
            break;
          case PairAct::Unpair: pairs.unpair(action.peer, done); break;
        }
      } catch (const std::exception&) {
        AfterAction(false);
      }
    });
  }

  void AfterAction(bool ok) {
    pending_ = false;
    failed_ = !ok;
    gtk_widget_set_sensitive(GTK_WIDGET(content_), true);
    storage_.refresh();
    Storage();
  }
};

// The main window owns one page at a time. All daemon reads except cached
// state and asynchronous sdk methods are serialized off the GTK thread.
class Pages {
 public:
  ~Pages() { Close(); }

  void Show(GtkWindow* parent, SdkHost& host, uint64_t epoch, const networkmenu::Link& link,
            const networkmenu::Words& words) {
    Close();
    active_ = std::make_shared<Page>(worker_, host, epoch, link, words);
    active_->Show(parent);
  }

  void Close() {
    if (active_) active_->Close();
    active_.reset();
  }

 private:
  OrderedWorker worker_;
  std::shared_ptr<Page> active_;
};

}  // namespace urnw::networkpage
