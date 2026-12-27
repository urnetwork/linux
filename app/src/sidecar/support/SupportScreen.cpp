// The Support tab (S1): the conversation with URnetwork's support, the newest at the
// composer. The person's messages and their agents' stand at the end, each agent's
// under its name with how it was sent; support's replies at the start, as plain text
// with nothing in it to press.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <atomic>
#include <set>
#include <thread>
#include <utility>

#include <adwaita.h>

#include "I18n.hpp"
#include "sidecar/Areas.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/NetworkWatch.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/support/MessageRow.hpp"
#include "sidecar/support/SupportComposer.hpp"
#include "sidecar/support/SupportForm.hpp"
#include "sidecar/support/SupportFormRules.hpp"
#include "sidecar/support/SupportImages.hpp"
#include "sidecar/support/SupportSheets.hpp"
#include "sidecar/support/SupportText.hpp"
#include "sidecar/support/SupportWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar {
namespace support {
namespace {

using Message = urnet::SidecarSupportRow;
using FormController = urnet::SidecarSupportFormViewController;
using FormSnapshot = urnet::SidecarSupportFormSnapshot;

#ifndef UR_APP_VERSION
#define UR_APP_VERSION "0.0.0"
#endif

constexpr int kReadableWidth = 720;  // as the list's
// how long after a key the message is put by, for the next controller
constexpr unsigned kKeepDelayMillis = 1000;

class SupportScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit SupportScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("support", "Support")),
        list_(ListWindow::Newest::Bottom, T_("support", "Support")),
        images_(std::make_shared<SupportImages>(
            SupportImagesDirectory(),
            ImageSettings{urnet::SidecarSupportPictureMaxByteCount,
                          int{urnet::SidecarSupportPictureMaxEdgePixelCount}})) {
    search_ = MakeSearch(T_("support_search", "Search messages"), [this](const std::string& query) {
      Act([query](const Controller& c) { c.search(query); });
    });
    filters_ = Gtk::make_managed<Filters>(
        T_("support_search", "Search messages"), [this](const std::string& status) {
          const std::string next = status == filter_ ? std::string() : status;
          Act([next](const Controller& c) { c.setFilter(next); });
        });
    search_->set_visible(false);
    filters_->set_visible(false);
    edge_.set_visible(false);
    head_.AddBlock(*search_);
    head_.AddBlock(*filters_);
    head_.AddBlock(read_);
    head_.SetUnder(0);
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });

    // these stay at the top, while a short conversation stands by the field
    auto* clamp = ADW_CLAMP(adw_clamp_new());
    adw_clamp_set_maximum_size(clamp, kReadableWidth);
    adw_clamp_set_tightening_threshold(clamp, kReadableWidth);
    adw_clamp_set_child(clamp, head_.Gtk::Widget::gobj());
    page_.append(*Glib::wrap(GTK_WIDGET(clamp)));
    // the messages go under the search at an edge, as they do under the composer
    edge_.add_css_class("ur-sc-edge");
    page_.append(edge_);
    list_.StandAtFoot();
    list_.set_vexpand(true);
    page_.append(list_);
    list_.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    list_.onOlder = [this] { Act([](const Controller& c) { c.loadOlder(); }); };
    list_.onNewer = [this] { Act([](const Controller& c) { c.loadNewer(); }); };
    list_.onAtNewest = [this](bool at) { Act([at](const Controller& c) { c.setAtNewest(at); }); };
    list_.onInSight = [this](const std::vector<std::string>& keys) { See(keys); };
    list_.make = [] { return Gtk::make_managed<MessageRow>(); };
    list_.draw = [this](Gtk::Widget& widget, const Message& message, const std::string&) {
      DrawMessage(static_cast<MessageRow&>(widget), message);
    };
    list_.MakeGroups([](const Message& message) { return DayWords(message.at_millis); });
    SetBody(page_);
    ConnectComposer();
    ConnectForm();

    // the message being written outlives its controller, for the same person alone:
    // the sdk's own `restore` refuses it for another
    Open([images = images_, kept = kept_, opened = opened_](const urnet::Sidecar& sidecar,
                                                            const urnet::Api& api) {
      Controller controller = sidecar.openSupportViewController(api);
      if (controller) {
        controller.setFileRoot(images->directory());
        // the app itself holds nothing back that isn't in its log files
        controller.setDeviceLogsHost([] { return std::string(); });
        if (!kept->empty()) controller.restore(*kept);
      }
      ++*opened;
      return controller;
    });
    automaticHolder_ = &Hold<AutomaticController, AgentsSheet::Automatic>(
        [](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          return sidecar.openSupportAutomaticViewController(api);
        },
        [this](const AgentsSheet::Automatic* now) {
          automatic_ = now ? std::optional<AgentsSheet::Automatic>(*now) : std::nullopt;
          if (!shown_) return;
          ShowAgentsMenu(HasAgentSettings());
          ShowSheets();
        });
    signal_map().connect([this] {
      formHolder_.SetShown(true);
      TakeLeftText();
      Later();
    });
    signal_unmap().connect([this] {
      Keep();
      support::LeftText().clear();  // it was for this visit
      formHolder_.SetShown(false);
    });
    hostState_ = context.host.signal_state().connect([this] { FollowReason(); });
    hostSidecar_ = context.host.signal_sidecar().connect([this] {
      // its field would send nothing any more
      if (!this->context().host.attached().sidecar) takes_ = false;
      ShowField();
    });
    FollowReason();
  }

  ~SupportScreen() override {
    keeping_.disconnect();
    hostState_.disconnect();
    hostSidecar_.disconnect();
  }

#ifdef UR_DEVELOPER_SHELL
  void ShowFormSample(const FormSnapshot& sample) {
    formHolder_.Close();
    DrawForm(&sample);
  }
#endif

 protected:
  void Draw(const Snapshot* snapshot) override {
    if (!snapshot) {
      shown_.reset();
      read_.Show(UnavailableView(
          {"", T_("load_failed", "Couldn't load. Check your connection and try again.")}));
      takes_ = false;
      ShowField();
      ShowAgentsMenu(false);
      CloseSheets();
      return;
    }
    const std::vector<std::string> busy =
        shown_ ? ValuesOf(shown_->busy_ids) : std::vector<std::string>{};
    const bool wrote = Writes();
    shown_ = *snapshot;
    // the list holds the rows; what is kept here is all but them
    shown_->rows.reset();
    ShowRead(*snapshot);
    list_.ShowGroups(snapshot->shows_days);
    list_.Show(*snapshot);
    GoWhereAsked(*snapshot);
    if (busy != ValuesOf(shown_->busy_ids) || wrote != Writes()) list_.RedrawRows();
    ShowComposer(*snapshot);
    ShowAgentsMenu(HasAgentSettings());
    ShowSheets();
    Sweep();
  }

 private:
  // ---- the conversation ----

  void ShowRead(const Snapshot& snapshot) {
    const bool filtered = snapshot.shows_filters || !snapshot.filter_status_id.empty();
    const ReadView view = ReadViewFor(
        &snapshot,
        {filtered ? T_("support_no_matches", "No messages match.")
                  : T_("support_empty_line",
                       "Ask anything, report a problem or attach logs. Replies show up here."),
         T_("load_failed", "Couldn't load. Check your connection and try again.")});
    // the conversation goes up to the bar where nothing stands over it
    head_.set_margin_top(snapshot.shows_filters || view.body != ReadBody::Content ? 16 : 0);
    head_.SetUnder(snapshot.shows_filters ? 16 : 0);
    search_->set_visible(snapshot.shows_filters);
    filters_->set_visible(snapshot.shows_filters);
    edge_.set_visible(snapshot.shows_filters);
    filter_ = snapshot.filter_status_id;
    if (snapshot.shows_filters && snapshot.counts) ShowFilters(*snapshot.counts);
    // support isn't there to write to: why, and the survey while it isn't open yet
    if (snapshot.read && snapshot.read->state == urnet::SidecarReadUnavailable) {
      const std::string why = ClosedWords(snapshot.read->error_id);
      if (!why.empty()) {
        read_.Show({ReadBody::Message, why});
        return;
      }
      read_.Show({ReadBody::Message, T_("support_not_open", "Support isn’t open yet")},
                 Action{T_("settings_rate_urnetwork", "Rate URnetwork"), [this] {
                          context().follow(Section::Account, {Route{"settings"}, Route{"support"}});
                        }});
      return;
    }
    read_.Show(view);
  }

  // The states items stand at, each with how many.
  void ShowFilters(const urnet::SidecarSupportCounts& counts) {
    std::vector<Option> options;
    for (const auto& [status, count] :
         {std::pair{urnet::SidecarSupportStatusReceived, counts.received_count},
          {urnet::SidecarSupportStatusInProgress, counts.in_progress_count},
          {urnet::SidecarSupportStatusFixed, counts.fixed_count},
          {urnet::SidecarSupportStatusNotPlanned, counts.not_planned_count},
          {urnet::SidecarSupportStatusClosed, counts.closed_count}}) {
      if (count > 0) options.push_back({status, StatusWords(status) + " " + CountText(count)});
    }
    filters_->Show(options,
                   filter_.empty() ? std::set<std::string>{} : std::set<std::string>{filter_});
  }

  bool Writes() const {
    return shown_ && (shown_->composer_id == urnet::SidecarSupportComposerOpen ||
                      shown_->composer_id == urnet::SidecarSupportComposerAsksFirst);
  }

  bool Busy(const Message& message) const {
    if (!shown_) return false;
    const auto& ids = ValuesOf(shown_->busy_ids);
    const auto has = [&ids](const std::string& id) {
      return !id.empty() && std::find(ids.begin(), ids.end(), id) != ids.end();
    };
    return has(message.client_ref) || has(message.entry);
  }

  void DrawMessage(MessageRow& row, const Message& message) {
    std::vector<std::string> sent;
    for (const auto& file : ValuesOf(message.files)) {
      sent.push_back(
          JoinFacts({SanitizeExternalDisplayText(file.name), StoredSize(file.byte_count)}));
    }
    if (message.has_bundle) {
      const int64_t events = message.bundle_event_count;
      sent.push_back(JoinFacts(
          {T_("support_attach_bundle", "Support bundle"),
           Format(TN_("support_bundle_events", "{} event", "{} events", events), events)}));
    }
    const bool ends = message.ends_item || !message.outbox_id.empty();
    row.Show(message, sent, ends ? FootOf(message) : MessageRow::Foot{});
  }

  MessageRow::Foot FootOf(const Message& message) {
    MessageRow::Foot foot;
    if (!message.entry.empty()) foot.number = Number(message.entry);
    if (message.outbox_id.empty()) {
      foot.status = StatusWords(message.status_id, message.fixed_version);
      foot.tone = StatusTone(message.status_id);
    } else if (message.outbox_id == urnet::SidecarSupportOutboxNotSent) {
      foot.status = T_("support_status_not_sent", "Not sent");
      foot.tone = Tone::Danger;
    } else if (message.outbox_id == urnet::SidecarSupportOutboxApproval) {
      foot.status = T_("waiting_for_approval", "Waiting for approval");
      foot.tone = Tone::Caution;
    } else {
      foot.status = T_("support_status_sending", "Sending");
    }
    foot.busy = Busy(message);
    foot.menuName = message.entry.empty()
                        ? std::string(T_("more_options", "More options"))
                        : Format(T_("support_item_actions", "Actions for #{}"), message.entry);
    foot.menu = MenuOf(message);
    return foot;
  }

  std::vector<Action> MenuOf(const Message& message) {
    std::vector<Action> menu;
    const std::string entry = message.entry;
    const std::string sent = message.client_ref;
    if (message.can_resend) {
      menu.push_back({T_("burner_send_again", "Send again"),
                      [this, sent] { Act([sent](const Controller& c) { c.resend(sent); }); }});
    }
    if (message.can_reply && Writes()) {
      menu.push_back({Format(T_("support_reply_on", "Reply on #{}"), entry),
                      [this, entry] { Act([entry](const Controller& c) { c.replyTo(entry); }); }});
    }
    if (message.can_discard) {
      const Question question{
          T_("burner_discard_title", "Discard this message?"),
          T_("support_discard_text",
             "It wasn’t sent. Its text and files are removed from this device."),
          T_("burner_discard", "Discard"), true};
      menu.push_back({T_("burner_discard", "Discard"),
                      [this, sent, question] {
                        Confirm(*this, question, [this, sent] {
                          Act([sent](const Controller& c) { c.discard(sent); });
                        });
                      },
                      true});
    }
    if (message.can_delete) {
      const Question question{Format(T_("support_delete_title", "Delete #{}?"), entry),
                              T_("support_delete_text",
                                 "Support deletes its copy of the messages, files and logs. The "
                                 "record in your vault stays."),
                              T_("delete", "Delete"), true};
      menu.push_back({T_("delete", "Delete"),
                      [this, entry, question] {
                        Confirm(*this, question, [this, entry] {
                          Act([entry](const Controller& c) { c.delete_(entry); });
                        });
                      },
                      true});
    }
    return menu;
  }

  // Each controller counts from none, how often it asked for a row, and hears anew which
  // ones are in view.
  void GoWhereAsked(const Snapshot& snapshot) {
    const int opened = *opened_;
    if (opened != seenBy_) {
      seenBy_ = opened;
      scrollVersion_ = 0;
      TellInView();
    }
    if (snapshot.scroll_version <= scrollVersion_) return;
    scrollVersion_ = snapshot.scroll_version;
    list_.GoToTop(snapshot.scroll_key);
  }

  void TellInView() {
    if (inView_.first.empty()) return;
    Act([ends = inView_](const Controller& c) { c.setVisible(ends.first, ends.second); });
  }

  // What the person has in front of them, and which unread replies are among it.
  void See(const std::vector<std::string>& keys) {
    const std::pair<std::string, std::string> ends =
        keys.empty() ? std::pair<std::string, std::string>{} : std::pair{keys.front(), keys.back()};
    if (ends != inView_) {
      inView_ = ends;
      TellInView();
    }
    for (const std::string& key : keys) {
      const Message* message = list_.Find(key);
      if (!message || !message->unread) continue;
      Act([key](const Controller& c) { c.markSeen(key); });
    }
  }

  // ---- writing ----

  void ConnectComposer() {
    composer_.onDraft = [this](const std::string& draft) {
      Act([draft](const Controller& c) { c.setDraft(draft); });
      keeping_.disconnect();
      keeping_ = Glib::signal_timeout().connect(
          [this] {
            Keep();
            return false;
          },
          kKeepDelayMillis);
    };
    composer_.onSend = [this] { Act([](const Controller& c) { c.send(); }); };
    composer_.onNotice = [this] {
      wantsNotice_ = true;
      ShowSheets();
    };
    composer_.onAttach = [this] {
      Act([device = context().host.device()](const Controller& c) {
        // the background service has logs of its own, which the sdk asks it for
        device([&c](const urnet::Device& service) { c.setDeviceLogsDevice(service); });
        c.openAttach();
      });
    };
    composer_.onUnread = [this] { Act([](const Controller& c) { c.showUnread(); }); };
    composer_.onRefresh = [this] { Act([](const Controller& c) { c.refresh(); }); };
    composer_.onClearReply = [this] { Act([](const Controller& c) { c.clearReply(); }); };
    composer_.onRemoveFile = [this](const std::string& key) {
      Act([key](const Controller& c) { c.removeFile(key); });
    };
    composer_.onRemoveBundle = [this] { Act([](const Controller& c) { c.removeBundle(); }); };
  }

  void ShowComposer(const Snapshot& snapshot) {
    takes_ = !snapshot.composer_id.empty() &&
             snapshot.composer_id != urnet::SidecarSupportComposerHidden;
    ShowField();
    if (!takes_) return;
    // a draft of another controller, or of a newer version, is the sdk's to say
    const int opened = *opened_;
    if (opened != draftOf_ || snapshot.draft_version > draftVersion_) {
      draftOf_ = opened;
      draftVersion_ = snapshot.draft_version;
      composer_.SetDraft(snapshot.draft);
    }
    composer_.Show(snapshot);
    TakeLeftText();
  }

  // The text that another page left goes into the field, once there is one to write in.
  void TakeLeftText() {
    if (!Writes() || !get_mapped() || support::LeftText().empty()) return;
    const std::string left = std::exchange(support::LeftText(), {});
    const std::string draft = composer_.Draft();
    const std::string with = WithLeftText(draft, left);
    if (with == draft) return;
    composer_.SetDraft(with);
    composer_.onDraft(with);
  }

  // Puts the message by, on the worker, where alone it is read.
  void ShowField() {
    const Field field = FieldFor(takes_, reason_, hasForm_);
    if (field == field_) return;
    field_ = field;
    SetFoot(field == Field::Conversation ? &composer_
            : field == Field::Form       ? static_cast<Gtk::Widget*>(&form_)
                                         : nullptr);
  }

  // ---- without a sidecar ----

  void ConnectForm() {
    form_.onDraft = [this](const std::string& draft) {
      formHolder_.Act([draft, kept = kept_](const FormController& c) {
        c.setDraft(draft);
        *kept = c.save();
      });
    };
    form_.onSend = [this] { formHolder_.Act([](const FormController& c) { c.send(); }); };
  }

  // The form is there while the host names a reason why there is no sidecar. What was being
  // written moves with the person, to the form and back: the worker closes the one before it
  // opens the other.
  void FollowReason() {
    const std::string reason = context().host.state().helpReason;
    if (reason == reason_) return;
    const bool had = !reason_.empty();
    reason_ = reason;
    if (reason.empty()) {
      formHolder_.Close();
      hasForm_ = false;
    } else if (had) {
      formHolder_.Act([reason](const FormController& c) { c.setReason(reason); });
    } else {
      form_.Clear();
      formHolder_.Open([api = context().host.api(), kept = kept_, reason] {
        const urnet::Api now = api();
        FormController c = now ? now.openSidecarSupportFormViewController(UR_APP_VERSION)
                               : FormController();
        if (c) {
          c.setReason(reason);
          if (!kept->empty()) c.restore(*kept);
        }
        return c;
      });
    }
    ShowField();
  }

  void DrawForm(const FormSnapshot* form) {
    hasForm_ = form != nullptr;
    if (form) {
      form_.Show(*form);
      // sent, or its answer lost, as the next one has to know it
      formHolder_.Act([kept = kept_](const FormController& c) { *kept = c.save(); });
    }
    ShowField();
  }

  void Keep() {
    Act([kept = kept_](const Controller& c) { *kept = c.save(); });
  }

  // ---- the sheets ----

  // What the person's agents may do here, and the failure reports that go by themselves.
  bool HasAgentSettings() const {
    return (shown_ && shown_->agents && shown_->agents->known) ||
           (automatic_ && automatic_->shown);
  }

  void ShowAgentsMenu(bool shows) {
    if (shows == hasMenu_) return;
    hasMenu_ = shows;
    if (!shows) {
      SetMenu({});
      return;
    }
    SetMenu({{T_("support_agents", "Your agents"), [this] {
                wantsAgents_ = true;
                ShowSheets();
              }}});
  }

  Asks Asking() {
    return [this](std::function<void(const Controller&)> act) { Act(std::move(act)); };
  }

  // Opens the sheet where the snapshot asks for it, and lets it go where it no
  // longer does.
  template <typename S, typename Make>
  void ShowWhile(std::unique_ptr<S>& sheet, bool shows, Make make) {
    if (!shows) {
      sheet.reset();
    } else if (!sheet) {
      sheet = make();
      sheet->present();
    }
  }

  void ShowSheets() {
    // a page that is out of sight opens nothing over another one
    if (!shown_ || !get_mapped()) return;
    const Snapshot& now = *shown_;

    // one that asked closes by itself once the person has said they understand
    const bool agreed = now.notice && now.notice->acknowledged;
    if (noticeAsked_ && agreed) wantsNotice_ = noticeAsked_ = false;
    ShowWhile(notice_, now.notice && (wantsNotice_ || now.notice_waits), [&] {
      noticeAsked_ = !agreed;
      return std::make_unique<NoticeSheet>(*this, Asking(), !agreed, [this] {
        wantsNotice_ = noticeAsked_ = false;
        Act([](const Controller& c) { c.closeNotice(); });
        Later();
      });
    });
    if (notice_) notice_->Show(now);

    ShowWhile(attach_, now.attach_open, [&] {
      pickFailed_ = false;
      return std::make_unique<AttachSheet>(
          *this, Asking(), [this] { Pick(); },
          [this] { Act([](const Controller& c) { c.closeAttach(); }); });
    });
    if (attach_) attach_->Show(now, picking_, pickFailed_);

    ShowWhile(logs_,
              now.attach_open && now.device_logs &&
                  now.device_logs->state_id == urnet::SidecarSupportDeviceLogsShown,
              [&] {
                Gtk::Widget& over = attach_ ? static_cast<Gtk::Widget&>(*attach_) : *this;
                return std::make_unique<DeviceLogsSheet>(
                    over, Asking(), context().host.loops().main,
                    [this] { Act([](const Controller& c) { c.closeDeviceLogs(); }); });
              });
    if (logs_) logs_->Show(*now.device_logs);

    ShowWhile(bundle_, now.bundle.has_value(), [&] {
      Gtk::Widget& over = attach_ ? static_cast<Gtk::Widget&>(*attach_) : *this;
      return std::make_unique<BundleSheet>(
          over, Asking(), [this] { Act([](const Controller& c) { c.closeBundle(); }); });
    });
    if (bundle_) bundle_->Show(*now.bundle);

    ShowWhile(agents_, wantsAgents_ && HasAgentSettings(), [&] {
      return std::make_unique<AgentsSheet>(
          *this, Asking(),
          [this](bool on) {
            automaticHolder_->Act([on](const AutomaticController& c) { c.set(on); });
          },
          [this] {
            wantsAgents_ = false;
            Later();
          });
    });
    if (agents_) agents_->Show(now, automatic_);

    ShowWhile(erasure_, now.erasure && !now.erasure->state_id.empty(), [&] {
      return std::make_unique<ErasureSheet>(
          *this, Asking(), [this] { Act([](const Controller& c) { c.closeErasure(); }); });
    });
    if (erasure_) erasure_->Show(*now.erasure);

    ShowWhile(secret_, now.asks_secret, [&] { return MakeSecretSheet(now.secret_file_name); });
  }

  // The scan found what looks like a secret: it names the file and never the words,
  // and sends only on the person's yes.
  std::unique_ptr<LiveSheet> MakeSecretSheet(const std::string& fileName) {
    auto sheet =
        std::make_unique<LiveSheet>(*this, T_("support_secret_title", "This may hold a secret"),
                                    [this] { Act([](const Controller& c) { c.keepEditing(); }); });
    sheet->column().append(*MakeParagraph(T_("support_secret_text",
                                             "Your message looks like it holds a password, key or "
                                             "code. Support can read everything you send.")));
    if (!fileName.empty()) {
      sheet->column().append(
          *MakeNote(Format(T_("support_secret_file", "In {}"), InSentence(fileName))));
    }
    sheet->SetFoot({T_("support_send_anyway", "Send anyway"),
                    [this] {
                      secret_->Finish();
                      Act([](const Controller& c) { c.sendAnyway(); });
                    },
                    true,
                    true,
                    {},
                    true});
    return sheet;
  }

  void CloseSheets() {
    secret_.reset();
    erasure_.reset();
    agents_.reset();
    bundle_.reset();
    attach_.reset();
    notice_.reset();
    wantsNotice_ = wantsAgents_ = noticeAsked_ = false;
  }

  // A sheet can't let itself go: after its own close is done.
  void Later() {
    Glib::signal_idle().connect_once([this, alive = alive()] {
      if (!alive.expired()) ShowSheets();
    });
  }

  // ---- the pictures ----

  void Pick() {
    if (!attach_ || picking_) return;
    auto pictures = Gtk::FileFilter::create();
    pictures->set_name(T_("support_attach_screenshot", "Screenshot"));
    pictures->add_pixbuf_formats();
    auto filters = Gio::ListStore<Gtk::FileFilter>::create();
    filters->append(pictures);
    auto dialog = Gtk::FileDialog::create();
    dialog->set_filters(filters);
    dialog->set_title(T_("choose_photo", "Choose photo"));
    dialog->open_multiple(
        *attach_, [this, dialog, alive = alive()](const Glib::RefPtr<Gio::AsyncResult>& result) {
          std::vector<std::string> paths;
          try {
            for (const auto& file : dialog->open_multiple_finish(result)) {
              paths.push_back(file->get_path());
            }
          } catch (const Glib::Error&) {
            return;  // closed without a choice
          }
          if (!alive.expired() && !paths.empty()) CopyIn(std::move(paths));
        });
  }

  // Off the main loop and off the sdk's worker: a large picture takes a second.
  void CopyIn(std::vector<std::string> paths) {
    picking_ = true;
    pickFailed_ = false;
    ShowSheets();
    std::thread([this, paths = std::move(paths), images = images_, alive = alive(),
                 main = context().host.loops().main] {
      std::vector<PickedImage> picked;
      for (const std::string& path : paths) {
        if (auto image = images->Copy(path)) picked.push_back(*std::move(image));
      }
      main([this, picked, failed = picked.size() != paths.size(), alive] {
        if (alive.expired()) return;
        picking_ = false;
        pickFailed_ = failed;
        for (const PickedImage& image : picked) {
          Act([image](const Controller& c) { c.addFile(image.name, image.path); });
        }
        ShowSheets();
      });
    }).detach();
  }

  // Deletes the copies that no message names.
  void Sweep() {
    if (shown_->sending || shown_->selection_busy || picking_) return;
    std::set<std::string> named;
    for (const auto* attachments : {&shown_->attached, &shown_->selection}) {
      if (!*attachments) continue;
      for (const auto& file : ValuesOf((*attachments)->files)) named.insert(file.path);
    }
    if (swept_ && *swept_ == named) return;
    swept_ = named;
    std::thread([images = images_, named = std::move(named)] { images->Sweep(named); }).detach();
  }

  std::optional<Snapshot> shown_;  // without its rows
  std::string filter_;
  Gtk::Box page_{Gtk::Orientation::VERTICAL, 0};
  Column head_;
  Gtk::Box edge_;
  Gtk::SearchEntry* search_ = nullptr;
  Filters* filters_ = nullptr;
  HeadRead read_;
  WindowedList<Message> list_;

  SupportComposer composer_;
  bool takes_ = false;  // the conversation takes what is written
  Field field_ = Field::None;
  bool hasMenu_ = false;
  // read and written on the worker alone
  const std::shared_ptr<std::string> kept_ = std::make_shared<std::string>();
  // how many controllers were opened, so a draft is known to be another one's
  const std::shared_ptr<std::atomic<int>> opened_ = std::make_shared<std::atomic<int>>(0);
  int seenBy_ = 0;
  int64_t scrollVersion_ = 0;
  std::pair<std::string, std::string> inView_;  // the first and the last row's keys
  int draftOf_ = 0;
  int64_t draftVersion_ = 0;
  sigc::connection keeping_;
  sigc::connection hostState_;
  sigc::connection hostSidecar_;

  const std::shared_ptr<SupportImages> images_;
  bool picking_ = false;
  bool pickFailed_ = false;
  std::optional<std::set<std::string>> swept_;

  bool wantsNotice_ = false;
  bool noticeAsked_ = false;  // the notice that is open asks to be agreed to
  bool wantsAgents_ = false;
  using AutomaticController = urnet::SidecarSupportAutomaticViewController;
  ControllerHolder<AutomaticController, AgentsSheet::Automatic>* automaticHolder_ = nullptr;
  std::optional<AgentsSheet::Automatic> automatic_;
  std::unique_ptr<NoticeSheet> notice_;
  std::unique_ptr<AttachSheet> attach_;
  std::unique_ptr<DeviceLogsSheet> logs_;  // over attach_, so it goes first
  std::unique_ptr<BundleSheet> bundle_;
  std::unique_ptr<AgentsSheet> agents_;
  std::unique_ptr<ErasureSheet> erasure_;
  std::unique_ptr<LiveSheet> secret_;

  std::string reason_;  // why there is no sidecar, "" with one
  bool hasForm_ = false;
  SupportForm form_;
  const NetworkWatch network_{[this](bool none) {
    formHolder_.Act([none](const FormController& c) { c.setOffline(none); });
  }};
  // last, so it closes while what it draws still stands
  ControllerHolder<FormController, FormSnapshot> formHolder_{
      context().host.loops(), [this](const auto& snapshot) { DrawForm(snapshot.get()); },
      [none = network_.reader()](const FormController& c) { c.setOffline(none()); }};
};

#ifdef UR_DEVELOPER_SHELL
Snapshot Sample(int count) {
  Snapshot snapshot;
  snapshot.read = SampleRead<urnet::SidecarReadState>(count ? "content" : "empty");
  snapshot.composer_id = urnet::SidecarSupportComposerOpen;
  snapshot.file_max_count = 3;
  snapshot.notice = SampleDisclosure<urnet::SidecarDisclosureText>();
  snapshot.notice->summary =
      "URnetwork's support team reads what you send. An AI agent helps sort and answer.";
  snapshot.notice->acknowledged = true;
  snapshot.agents = urnet::SidecarSupportAgents{};
  snapshot.agents->known = true;
  snapshot.shows_days = count > 12;
  urnet::SidecarSupportCounts counts;
  if (count > 100) {
    snapshot.shows_filters = true;
    counts.received_count = 3;
    counts.in_progress_count = counts.fixed_count = count / 6;
  }
  snapshot.counts = counts;
  urnet::SidecarSupportRowList rows;
  for (int i = 0; i < count; ++i) {
    const int part = i % 3;
    Message message;
    message.key = std::to_string(i);
    message.kind_id = urnet::SidecarSupportRowMessage;
    message.entry = std::to_string(100170 + i / 3);
    message.at_millis = 1'766'000'000'000 + static_cast<int64_t>(i) * 9'000'000;
    message.shows_sender = part != 0;
    if (part == 0) {
      message.sender_id = urnet::SidecarSupportSenderYou;
      message.text = "The app asks me to sign in again each morning, on the laptop alone.";
    } else if (part == 1) {
      message.sender_id = urnet::SidecarSupportSenderAgentApproved;
      message.agent_name = "fix-login";
      message.text = "The session token's refresh failed at 08:02 with a clock 4 minutes behind.";
      message.has_bundle = true;
      message.bundle_event_count = 214;
    } else {
      message.sender_id = urnet::SidecarSupportSenderSupport;
      message.text =
          "Thank you. The clock is the cause: your laptop falls behind while it sleeps. We made "
          "the check allow for that, and it is in the next version.";
      message.ends_item = message.can_reply = message.can_delete = true;
      message.status_id =
          i % 2 ? urnet::SidecarSupportStatusInProgress : urnet::SidecarSupportStatusFixedNext;
    }
    rows.push_back(message);
  }
  SampleRows(snapshot.list, snapshot.rows, std::move(rows));
  return snapshot;
}

Snapshot SampleOutbox() {
  Snapshot snapshot = Sample(3);
  Message waiting;
  waiting.key = "o1";
  waiting.kind_id = urnet::SidecarSupportRowOutbox;
  waiting.sender_id = urnet::SidecarSupportSenderYou;
  waiting.text = "It happened again today.";
  waiting.outbox_id = urnet::SidecarSupportOutboxNotSent;
  waiting.client_ref = "c1";
  waiting.can_resend = waiting.can_discard = true;
  urnet::SidecarSupportRowList rows = *snapshot.rows;
  rows.push_back(waiting);
  SampleRows(snapshot.list, snapshot.rows, std::move(rows));
  snapshot.banner_id = urnet::SidecarSupportBannerUnreached;
  snapshot.reply_entry = "100170";
  snapshot.draft = "Here is what the log says.\nIt began on Monday.";
  snapshot.draft_version = 1;
  snapshot.can_send = true;
  snapshot.refusal_id = urnet::SidecarSupportRefusedRate;
  snapshot.retry_at_millis = 1'766'000'000'000;
  snapshot.attached = urnet::SidecarSupportAttachments{};
  snapshot.attached->bundle_checked = true;
  return snapshot;
}

void AddPreviews(Areas& areas) {
  const auto add = [&areas](const std::string& name, const Snapshot& sample) {
    areas.AddPreview(name, {Section::Support, {}, MakesSample<SupportScreen>(sample)});
  };
  add("support-talk", Sample(6));
  add("support-many", Sample(150));
  Snapshot unread = Sample(150);
  unread.counts->unread_count = 2;
  unread.unread = urnet::SidecarSupportUnread{"100174", urnet::SidecarSupportUnreadUp};
  add("support-unread", unread);
  add("support-empty", Sample(0));
  add("support-outbox", SampleOutbox());

  Snapshot first = Sample(0);
  first.composer_id = urnet::SidecarSupportComposerAsksFirst;
  first.notice->acknowledged = false;
  add("support-first", first);
  first.notice_waits = true;
  add("support-notice", first);

  Snapshot off;
  off.read = SampleRead<urnet::SidecarReadState>("unavailable");
  add("support-not-open", off);
  Snapshot closed = Sample(3);
  closed.composer_id = urnet::SidecarSupportComposerClosed;
  closed.closed_reason_id = urnet::SidecarSupportClosedByNetwork;
  add("support-closed", closed);

  Snapshot attach = Sample(3);
  attach.attach_open = true;
  attach.selection = urnet::SidecarSupportAttachments{};
  attach.selection->bundle_checked = true;
  attach.selection->checked_count = 1;
  add("support-attach", attach);
  Snapshot bundle = Sample(3);
  bundle.bundle = urnet::SidecarSupportBundle{};
  bundle.bundle->read = SampleRead<urnet::SidecarReadState>("content");
  bundle.bundle->event_count = 214;
  bundle.bundle->omitted_count = 12;
  for (int i = 0; i < 60; ++i) {
    bundle.bundle->text += "2026-12-22T08:02:11Z session refresh failed: clock skew 241s\n";
  }
  add("support-bundle", bundle);
  Snapshot erase = Sample(3);
  erase.erasure = urnet::SidecarSupportErasure{};
  erase.erasure->state_id = urnet::SidecarSupportErasureOffered;
  erase.erasure->entry = "100170";
  erase.erasure->team_keeps_row = true;
  add("support-erase", erase);
  erase.erasure->state_id = urnet::SidecarSupportErasureRuns;
  erase.erasure->waits = true;
  erase.erasure->unread_count = 2;
  add("support-erase-waits", erase);
  Snapshot secret = Sample(3);
  secret.asks_secret = true;
  secret.secret_file_name = "settings.txt";
  add("support-secret", secret);

  // why there is no sidecar, and the form under it
  ShellState without;
  without.state = "unavailable";
  without.reason = "failed";
  without.action = "retry";
  without.helpReason = "failed";
  const auto addForm = [&areas, &without](const std::string& name, const FormSnapshot& sample) {
    areas.AddPreview(name, {Section::Support, {}, [sample](const ScreenContext& context) -> Screen* {
                              auto* screen = Gtk::make_managed<SupportScreen>(context);
                              screen->ShowFormSample(sample);
                              return screen;
                            }, without});
  };
  FormSnapshot form;
  form.state_id = urnet::SidecarSupportFormWriting;
  form.attached = "start: failed, app: Linux 0.0.0";
  addForm("support-form", form);
  FormSnapshot lost = form;
  lost.error_id = urnet::SidecarSupportFormErrorUnknown;
  lost.can_send = true;
  lost.draft = "Bot says that it can’t start since this morning.";
  lost.draft_version = 1;
  addForm("support-form-unknown", lost);
  FormSnapshot offline = lost;
  offline.error_id = {};
  offline.offline = true;
  offline.can_send = false;
  addForm("support-form-offline", offline);
  FormSnapshot sent = form;
  sent.state_id = urnet::SidecarSupportFormSent;
  addForm("support-form-sent", sent);
}
#endif

}  // namespace
}  // namespace support

void AddSupport(Areas& areas) {
  areas.AddScreen("S1", MakesScreen<support::SupportScreen>());
#ifdef UR_DEVELOPER_SHELL
  support::AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar
