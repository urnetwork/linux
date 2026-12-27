// A message (B12) with what came with it (B19): who it says it is from, what the
// receiver checked, the text, and what can be done with it. Its text is drawn as text:
// nothing in it is fetched, and a link opens only once the person says so.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <utility>
#include <vector>

#include "I18n.hpp"
#include "PaneKit.hpp"
#include "Ui.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/account/NameParts.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "sidecar/burner/BurnerScreens.hpp"
#include "sidecar/burner/LinkSheet.hpp"
#include "sidecar/burner/MailFileSheet.hpp"
#include "sidecar/burner/RuleWords.hpp"
#include "sidecar/burner/SentBody.hpp"
#include "sidecar/burner/Written.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::burner {
namespace {

namespace shipped = urnw::kit;

using Mail = urnet::SidecarMailMessageViewController;
using MailSnapshot = urnet::SidecarMailMessageSnapshot;
using Part = urnet::SidecarMailTextPart;

// Its links in the platform's own form for one, so the keyboard and a screen reader
// find them; whose each is stands in its tooltip.
std::string Markup(const std::vector<const Part*>& parts, const TextRun& run) {
  std::string markup;
  for (const auto& [at, words] : run.pieces) {
    const Part* part = parts[at];
    const std::string text = Glib::Markup::escape_text(words);
    if (part->url.empty()) {
      markup += text;
    } else {
      markup += "<a href=\"" + std::string(Glib::Markup::escape_text(part->url)) + "\" title=\"" +
                std::string(Glib::Markup::escape_text(part->host)) + "\">" + text + "</a>";
    }
  }
  return markup;
}

const char* ActIcon(const std::string& act) {
  if (act == urnet::SidecarMailActReply) return "mail-reply-sender-symbolic";
  if (act == urnet::SidecarMailActForward) return "mail-forward-symbolic";
  if (act == urnet::SidecarMailChangeArchive) return "folder-download-symbolic";
  if (act == urnet::SidecarMailChangeTrash) return "user-trash-symbolic";
  if (act == urnet::SidecarMailChangeSpam) return "mail-mark-junk-symbolic";
  if (act == urnet::SidecarMailChangeNotSpam) return "mail-mark-notjunk-symbolic";
  if (act == urnet::SidecarMailChangeUnread) return "mail-unread-symbolic";
  if (act == urnet::SidecarMailChangeFlag || act == urnet::SidecarMailChangeUnflag) {
    return "emoji-flags-symbolic";
  }
  return "folder-symbolic";
}

class MessageScreen : public Screen {
 public:
  MessageScreen(const ScreenContext& context, SharedPtr shared)
      : Screen(context, ""), shared_(std::move(shared)), id_(context.route.argument) {
    EnsureBurnerCss();
    page_ = MakeInner();
    read_ = Gtk::make_managed<ReadBox>(*page_, 4);
    column().AddBlock(*read_);

    subject_ = MakeWritten("ur-sc-heading");
    g_object_set(subject_->gobj(), "accessible-role", GTK_ACCESSIBLE_ROLE_HEADING, nullptr);
    page_->AddBlock(*subject_);
    MakeFrom();
    auto* standing = page_->AddGroup();
    standing_ = standing;
    spam_ = Gtk::make_managed<Row>(T_("burner_in_spam", "In Spam"));
    standing->Add(*spam_);
    trash_ = Gtk::make_managed<Row>(T_("burner_in_trash", "In Trash"));
    standing->Add(*trash_);
    label_ = MakeWritten("ur-sc-detail");
    page_->AddBlock(*label_);
    statement_ = MakeWritten("ur-sc-detail");
    page_->AddBlock(*statement_);
    unsubscribeLine_ = page_->AddNote({});
    unsubscribe_ = MakeButton(ButtonKind::Secondary,
                              {T_("approval_act_mail_unsubscribe", "Unsubscribe from mail"),
                               [this] { Act([](const Mail& mail) { mail.unsubscribe(); }); }});
    Flush(*unsubscribe_);
    page_->AddBlock(*unsubscribe_);
    page_->AddBlock(code_);
    MakePictures();
    text_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
    page_->AddBlock(*text_);
    sent_ = Gtk::make_managed<SentBody>();
    sent_->onLink = [this](const urnet::SidecarMailLink& link) { Follow(link); };
    sent_->onRead = [this](int64_t number, SentBody::Answer then) {
      ReadPicture(number, std::move(then));
    };
    page_->AddBlock(*sent_);
    leftOut_ = page_->AddNote({});
    leftOut_->set_margin(0);

    filesTitle_ = page_->AddTitle({});
    search_ = MakeSearch(T_("burner_search_title", "Search"), [this](const std::string& query) {
      Act([query](const Mail& mail) { mail.searchFiles(query); });
    });
    page_->AddBlock(*search_);
    fileRows_ = Gtk::make_managed<KeyedRows>();
    page_->AddCard(*fileRows_);
    moreFiles_ = Gtk::make_managed<MoreRows>(
        [this] { Act([](const Mail& mail) { mail.loadMoreFiles(); }); });
    page_->AddBlock(*moreFiles_);
    filesNote_ = page_->AddNote({});
    replies_ = page_->AddNote({});
    MakeDetails();

    notice_ = Gtk::make_managed<NoticeBar>();
    notice_->onUndo = [this](int64_t number) {
      Act([number](const Mail& mail) { mail.undo(number); });
    };
    notice_->onDismiss = [this](int64_t number) {
      Act([number](const Mail& mail) { mail.dismissNotice(number); });
    };
    notice_->onReport = [this](int64_t number, bool report) {
      Act([number, report](const Mail& mail) { mail.answerSpamReport(number, report); });
    };
    notice_->onApproval = [this](const std::string& id) {
      this->context().open(Route{"pending_approvals", id});
    };
    foot_.append(*notice_);
    bar_.set_homogeneous(true);
    foot_.append(bar_);
  }
  ~MessageScreen() override { listed_.disconnect(); }

  void Connect() {
    mail_ = &Hold<Mail, MailSnapshot>(
        // the message shown by now, which Newer or Older may have changed
        [id = shownId_](const urnet::Sidecar& sidecar, const urnet::Api& api) {
          Mail mail = sidecar.openMailMessageViewController(api);
          if (mail) mail.showMessage(id->Get());
          return mail;
        },
        [this](const MailSnapshot* snapshot) { Draw(snapshot); });
    read_->OnRetry([this] { Act([](const Mail& mail) { mail.refresh(); }); });
    listed_ = shared_->listed.connect([this] { AskNeighbors(); });
    AskNeighbors();
  }
  void Alone() { ShowsWithoutSidecar(); }

  void Draw(const MailSnapshot* snapshot) {
    if (!snapshot) {
      read_->Show(ViewOf(std::nullopt, {}));
      return;
    }
    // every snapshot is taken, and what another message left is not this one's
    files_.Take(snapshot->file_list, snapshot->files);
    if (!snapshot->keep_content) {
      content_ = snapshot->content;
      contentChanged_ = true;
    }
    if (snapshot->id != id_) return;

    ReadWords words;
    words.empty = T_("burner_gone", "This message isn’t here any more.");
    words.failed = T_("load_failed", "Couldn't load. Check your connection and try again.");
    if (snapshot->read && snapshot->read->error_id == urnet::SidecarMailErrorNoMail) {
      words.unavailable = T_("burner_not_ready", "Mail isn’t ready on this device yet.");
    }
    const ReadView view = ViewOf(snapshot->read, words);
    read_->Show(view);
    const bool shown = view.body == ReadBody::Content && snapshot->message;
    message_ = shown ? snapshot->message : std::nullopt;
    if (!shown) {
      file_.Drop();  // it went with its message
      SetTitle("");
      SetMenu({});
      drawnMenu_.Forget();
      ShowFoot(notice_->Show(snapshot->notice), {});
      return;
    }
    const urnet::SidecarMailMessage& message = *message_;
    // "sam@", or the category it landed in
    SetTitle(!message.category_name.empty()
                 ? InSentence(message.category_name)
                 : AddressText(message.address.substr(0, message.address.find('@')) + "@"));
    DrawFrom(message);
    DrawStanding(message);
    DrawUnsubscribe(snapshot->unsubscribe.value_or(urnet::SidecarMailUnsubscribe{}),
                    snapshot->unsubscribed_rule_id);
    code_.set_visible(!message.code.empty());
    if (!message.code.empty()) code_.Show(message.code, message.code_text);
    DrawPictures(snapshot->web_pictures);
    if (contentChanged_) DrawContent();
    sent_->SetWebLoad(snapshot->web_picture_load);
    canShowAsText_ = snapshot->can_show_as_text;
    asText_ = snapshot->as_text;
    DrawFiles(*snapshot);
    replies_->set_text(!message.reply_from.empty()
                           ? Format(T_("burner_replies_from", "Replies go out from {}"),
                                    AddressText(message.reply_from))
                       : message.reply_blocked == urnet::SidecarMailReplyNoAddress
                           ? std::string(T_("burner_no_reply", "There’s no address to reply from."))
                           : ReplyBlockedText(message.reply_blocked));
    replies_->set_visible(!replies_->get_text().empty());
    menu_ = ActsOf(snapshot->menu);
    DrawMenu();
    ShowFoot(notice_->Show(snapshot->notice), ActsOf(snapshot->bar));
  }

  // The place the person pressed, which opens only once they say so. One to write to opens
  // the message, which they send themselves.
  void Follow(const urnet::SidecarMailLink& link) {
    if (link.url.empty()) {
      context().open({place::kFromLink, JoinParts({id_, std::to_string(link.number)})});
    } else {
      link_.Open({}, *this, link.url, link.host, link.other_host);
    }
  }

  // What it is and what is wrong with it, before anything is done with it.
  void OpenFile(const urnet::SidecarMailFile& file) {
    const auto main = context().host.loops().main;
    file_.Open({}, *this, file,
               MailFileSheet::Ways{
                   [this, id = id_, number = file.number, main](auto then) {
                     Act([id, number, main, then](const Mail& mail) {
                       mail.readFile(id, number, MailFileDirectory(),
                                     [main, then](std::optional<urnet::SidecarMailFileCopy> copy,
                                                  std::optional<std::string>) {
                                       main([then, copy] { then(copy); });
                                     });
                     });
                   },
                   [this, alive = std::weak_ptr<bool>(alive_)] {
                     if (!alive.expired()) Act([](const Mail& mail) { mail.dropFile(); });
                   },
                   [worker = context().host.loops().worker](const std::string& path) {
                     worker([path] { urnet::markSavedSidecarMailFile(path); });
                   }});
  }

#ifdef UR_DEVELOPER_SHELL
  void PreviewPictures(std::function<void(int64_t, SentBody::Answer)> read) {
    sent_->onRead = std::move(read);
  }
  void PreviewRead(const urnet::SidecarMailFileCopy& copy) { file_.get()->PreviewFailed(copy); }
#endif

 private:
  using Acts = std::vector<std::pair<std::string, bool>>;  // what, and whether it leaves

  static Acts ActsOf(const std::optional<urnet::SidecarMailActList>& list) {
    Acts acts;
    if (list) {
      for (const auto& act : *list) acts.emplace_back(act.act, act.leaves);
    }
    return acts;
  }

  void Act(std::function<void(const Mail&)> act) {
    if (mail_) mail_->Act(std::move(act));
  }

  void MakeFrom() {
    auto* line = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 12);
    line->append(circle_);
    auto* words = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 2);
    words->set_hexpand(true);
    sender_ = MakeWritten("ur-sc-body");
    sender_->add_css_class("ur-bn-strong");
    address_ = MakeWritten("ur-sc-detail");
    landed_ = MakeWritten("ur-sc-detail");
    for (Gtk::Label* label : {address_, landed_}) label->set_selectable(false);
    for (Gtk::Label* label : {sender_, address_, landed_}) words->append(*label);
    category_ =
        MakeButton(ButtonKind::Text, {{}, [this] {
                                        if (message_)
                                          context().open({place::kCategory, message_->category});
                                      }});
    Flush(*category_);
    words->append(*category_);
    line->append(*words);
    page_->AddBlock(*line);
  }

  // The message's own header fields, folded away until they are asked for.
  void MakeDetails() {
    details_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
    headers_ = Gtk::make_managed<Gtk::Box>();
    headers_->set_visible(false);
    auto* open = MakeButton(ButtonKind::Text, {T_("burner_details", "Details"), {}});
    open->signal_clicked().connect([this, open] {
      headers_->set_visible(!headers_->get_visible());
      ShowOpen(*open, headers_->get_visible());
    });
    ShowOpen(*open, false);
    Flush(*open);
    details_->append(*open);
    details_->append(*headers_);
    page_->AddBlock(*details_);
  }
  static void ShowOpen(Gtk::Widget& button, bool open) {
    gtk_accessible_update_state(GTK_ACCESSIBLE(button.gobj()), GTK_ACCESSIBLE_STATE_EXPANDED,
                                open ? TRUE : FALSE, -1);
  }

  void DrawFrom(const urnet::SidecarMailMessage& message) {
    const std::string subject = SanitizeExternalDisplayText(message.subject);
    const bool digits = OnlyDigits(subject);
    ShowDigits(*subject_, digits);
    subject_->set_text(subject.empty() ? T_("burner_no_subject", "No subject") : subject);
    if (digits) {
      StandAt(*subject_, AppFromRight());
    } else {
      AlignAsWritten(*subject_);
    }
    circle_.Show(message.sender_initial, message.sender_color);
    const std::string name = SanitizeExternalDisplayText(message.sender_name);
    const std::string address = AddressText(message.sender_address);
    ShowDigits(*sender_, OnlyDigits(name));
    StandAt(*sender_, AppFromRight());
    // an address is drawn with the marks where it may go on in the next line, which must not
    // get into a copy: it can be selected in the details
    sender_->set_selectable(!name.empty());
    sender_->set_focusable(false);
    sender_->set_text(!name.empty()      ? name
                      : !address.empty() ? address
                                         : T_("burner_no_sender", "Unknown sender"));
    // the name is the sender's own claim
    shipped::SetTextOrCollapse(*address_, name.empty() ? "" : address);
    landed_->set_text(JoinFacts({Format(T_("burner_to", "To {}"), AddressText(message.address)),
                                 DateTimeText(message.time_millis)}));
    category_->set_visible(!message.category.empty());
    category_->set_label(message.category_name.empty() ? AddressText(message.category)
                                                       : TheirText(message.category_name));
  }

  // Where it is when that is not its inbox, and what the receiver checked, in the
  // receiver's own words.
  void DrawStanding(const urnet::SidecarMailMessage& message) {
    spam_->set_visible(message.in_spam);
    spam_->SetNote(JoinFacts(
        {SpamText(message.spam_reason, message.spam_percent, message.spam_model_name),
         message.spam_reported ? T_("burner_spam_reported", "Reported to URnetwork") : ""}));
    trash_->set_visible(message.in_trash);
    standing_->set_visible(message.in_spam || message.in_trash);
    const Line label = LabelWords(message.label);
    SetTone(*label_, ToneOf(label.say));
    shipped::SetTextOrCollapse(*label_, Say_(label.words));
    shipped::SetTextOrCollapse(*statement_, SanitizeExternalDisplayText(message.label_statement));
  }

  // `ruleId`: the rule that used this message's link, "" for none.
  void DrawUnsubscribe(const urnet::SidecarMailUnsubscribe& list, const std::string& ruleId) {
    const std::string byRule = ByRuleWords(ruleId);
    const Glib::ustring words =
        byRule.empty() ? Say_(UnsubscribeWords(list.state, list.error_id))
                       : Glib::ustring(JoinFacts(
                             {T_("burner_cleanup_unsubscribed", "Unsubscribed"), byRule}));
    if (unsubscribeLine_->get_text() != words) {
      unsubscribeLine_->set_text(words);
      Announce(*unsubscribeLine_, words);
    }
    unsubscribeLine_->set_visible(!words.empty());
    const bool sending = list.state == urnet::SidecarMailUnsubscribeSending;
    unsubscribe_->set_visible(byRule.empty() && (list.can_send || sending));
    SetButtonBusy(*unsubscribe_, sending);
  }

  // The images on the web, which nothing asks for until the person does, knowing what their
  // sender learns.
  void MakePictures() {
    pictures_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
    picturesLine_ = MakeNote({});
    picturesLine_->set_margin(0);
    pictures_->append(*picturesLine_);
    loadPictures_ = MakeButton(
        ButtonKind::Text, {{}, [this] { Act([](const Mail& mail) { mail.loadPictures(); }); }});
    Flush(*loadPictures_);
    pictures_->append(*loadPictures_);
    page_->AddBlock(*pictures_);
  }

  void DrawPictures(const std::string& state) {
    if (!drawnPictures_.Changes(state)) return;
    const WebPictures said = WebPictureWords(state);
    const Glib::ustring line = Say_(said.words);
    const bool told = picturesLine_->get_text() != line && !line.empty() &&
                      state != urnet::SidecarMailWebPicturesOffered;
    picturesLine_->set_text(line);
    if (told) Announce(*picturesLine_, line);
    const Glib::ustring act = Say_(said.act);
    if (!act.empty()) loadPictures_->set_label(act);
    loadPictures_->set_visible(!act.empty());
    SetButtonBusy(*loadPictures_, state == urnet::SidecarMailWebPicturesLoading);
    pictures_->set_visible(!line.empty());
  }

  void ReadPicture(int64_t number, SentBody::Answer then) {
    Act([id = id_, number, then = std::move(then),
         main = context().host.loops().main](const Mail& mail) {
      mail.readPicture(id, number,
                       [then, main](std::optional<urnet::SidecarMailPictureCopy> copy,
                                    std::optional<std::string>) {
                         Texture picture = copy ? TextureOf(*copy) : nullptr;
                         const bool refused =
                             copy && copy->error_id == urnet::SidecarMailPictureRefused;
                         main([then, picture, refused] { then(picture, refused); });
                       });
    });
  }

  // The message as it was sent, or its text, a block of it at a time.
  void DrawContent() {
    contentChanged_ = false;
    const bool sent = content_ && content_->blocks && !content_->blocks->empty();
    sent_->Show(sent ? *content_->blocks : std::vector<urnet::SidecarMailBlock>{});
    sent_->set_visible(sent);
    shipped::SetTextOrCollapse(*leftOut_, content_ ? Say_(LeftOutWords(content_->left_out)) : "");
    while (auto* child = text_->get_first_child()) text_->remove(*child);
    while (auto* child = headers_->get_first_child()) headers_->remove(*child);
    details_->set_visible(false);
    text_->set_visible(content_.has_value() && !sent);
    if (!content_) return;
    if (!sent) DrawText();
    DrawHeaders();
  }

  void DrawText() {
    std::vector<std::vector<const Part*>> blocks;
    if (content_->parts) {
      int64_t last = -1;
      for (const Part& part : *content_->parts) {
        // the blocks come in their order
        if (blocks.empty() || part.block != last) blocks.emplace_back();
        last = part.block;
        blocks.back().push_back(&part);
      }
    }
    if (blocks.empty()) {
      auto* none = MakeWritten("ur-sc-detail");
      none->set_text(T_("burner_no_text", "This message has no text to show."));
      text_->append(*none);
    }
    std::optional<bool> right;         // the side of the words last drawn
    std::vector<Gtk::Label*> waiting;  // digits that no words came before
    for (const auto& parts : blocks) {
      std::vector<std::string> words;
      for (const Part* part : parts) words.push_back(SanitizeExternalDisplayText(part->text));
      auto* lines = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL);
      for (const TextRun& run : RunsOf(words)) {
        auto* label = MakeWritten("ur-sc-body");
        ShowDigits(*label, run.digits);
        label->set_markup(Markup(parts, run));
        if (!run.digits) {
          right = AlignAsWritten(*label);
          for (Gtk::Label* digits : waiting) StandAt(*digits, *right);
          waiting.clear();
        } else if (right) {
          StandAt(*label, *right);
        } else {
          waiting.push_back(label);
        }
        bool links = false;
        for (const auto& piece : run.pieces) links = links || !parts[piece.first]->url.empty();
        label->set_focusable(links);
        label->signal_activate_link().connect(
            [this](const Glib::ustring& url) {
              AskLink(url);
              return true;
            },
            false);
        lines->append(*label);
      }
      text_->append(*lines);
    }
    for (Gtk::Label* digits : waiting) StandAt(*digits, AppFromRight());
  }

  void DrawHeaders() {
    if (content_->headers && !content_->headers->empty()) {
      // a field's own name, which no language changes
      std::string lines;
      for (const auto& header : *content_->headers) {
        lines += (lines.empty() ? "" : "\n") + SanitizeExternalDisplayText(header.name) + ": " +
                 SanitizeExternalDisplayText(header.value);
      }
      auto* code = MakeCode(lines);
      code->set_hexpand(true);
      code->set_direction(Gtk::TextDirection::LTR);
      headers_->append(*code);
      details_->set_visible(true);
    }
  }

  void AskLink(const std::string& url) {
    std::string host;
    if (content_ && content_->parts) {
      for (const Part& part : *content_->parts) {
        if (part.url == url) host = part.host;
      }
    }
    // not within the label's own press
    Glib::signal_idle().connect_once(
        sigc::track_object([this, url, host] { link_.Open({}, *this, url, host); }, *this));
  }

  // What came with it (B19). A press says what it is, and offers to save or open it.
  void DrawFiles(const MailSnapshot& snapshot) {
    const bool any = snapshot.file_count > 0;
    filesTitle_->set_visible(any);
    filesNote_->set_visible(any);
    search_->set_visible(any && snapshot.can_search_files);
    if (any) {
      filesTitle_->set_text(
          Format(TN_("burner_attachments", "{} attachment", "{} attachments", snapshot.file_count),
                 CountText(snapshot.file_count)));
      filesNote_->set_text(StoredSize(snapshot.file_byte_count));
    }
    std::vector<KeyedRows::Item> rows;
    for (const urnet::SidecarMailFile& file : files_.rows()) {
      rows.push_back({file.key, std::to_string(file.version), [this, file](Row& row) {
                        const std::string name = TheirText(file.name);
                        row.SetTitle(name.empty() ? T_("burner_attachment", "Attachment") : name);
                        // the sheet says why
                        if (file.runs || file.disagrees) {
                          auto* icon = Gtk::make_managed<Gtk::Image>();
                          icon->set_from_icon_name("dialog-warning-symbolic");
                          icon->add_css_class("ur-bn-danger");
                          row.SetIcon(*icon);
                        } else {
                          row.SetIcon("mail-attachment-symbolic");
                        }
                        row.SetValue(JoinFacts({file.format, StoredSize(file.byte_count)}));
                        row.OnPress(file.can_save ? [this, file] { OpenFile(file); }
                                                  : std::function<void()>());
                      }});
    }
    fileRows_->Show(rows);
    moreFiles_->Show(files_.end());
  }

  // ---- what can be done ----
  void Do(const std::string& act, bool leaves) {
    if (act == urnet::SidecarMailActReply) {
      context().open({place::kReply, id_});
    } else if (act == urnet::SidecarMailActForward) {
      context().open({place::kForward, id_});
    } else {
      Act([act](const Mail& mail) { mail.change(act); });
      // its own copy: going back takes this screen away
      const auto back = context().back;
      if (leaves) back();
    }
  }

  void DrawMenu() {
    if (!message_) return;
    // "" for a sender that is no network's
    const std::string network = urnet::sidecarNameOfMailAddress(message_->sender_address);
    if (!drawnMenu_.Changes({menu_,
                             {newer_, older_, message_->can_block_sender ? "block" : "", network,
                              canShowAsText_ ? (asText_ ? "text" : "sent") : ""}})) {
      return;
    }
    std::vector<Action> menu;
    if (!newer_.empty())
      menu.push_back({T_("burner_newer", "Newer message"), [this] { ShowOther(newer_); }});
    if (!older_.empty())
      menu.push_back({T_("burner_older", "Older message"), [this] { ShowOther(older_); }});
    if (message_->can_block_sender) {
      menu.push_back({T_("burner_cleanup_sender", "Block sender"),
                      [this] { context().open({place::kBlockSender, id_}); }});
    }
    for (const auto& [act, leaves] : menu_) {
      menu.push_back(
          {Say_(ActWords(act)), [this, act = act, leaves = leaves] { Do(act, leaves); }});
    }
    if (!network.empty()) {
      menu.push_back({T_("name_report", "Report this name"), [this, network] {
                        context().open(account::ReportNameRoute(
                            urnet::SidecarNameReportPlaceMail, network));
                      }});
    }
    if (canShowAsText_) {
      Action text{T_("burner_show_as_text", "Show as text"),
                  [this, on = !asText_] { Act([on](const Mail& mail) { mail.showAsText(on); }); }};
      text.checked = asText_;
      menu.push_back(std::move(text));
    }
    SetMenu(menu);
  }

  void ShowFoot(bool told, const Acts& bar) {
    if (drawnBar_.Changes(bar)) {
      while (auto* child = bar_.get_first_child()) bar_.remove(*child);
      for (const auto& [act, leaves] : bar) {
        auto* face = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 4);
        auto* icon = Gtk::make_managed<Gtk::Image>();
        icon->set_from_icon_name(ActIcon(act));
        shipped::MarkDecorative(*icon);
        face->append(*icon);
        auto* name = Gtk::make_managed<Gtk::Label>(Say_(ActWords(act)));
        name->set_wrap(true);
        name->set_justify(Gtk::Justification::CENTER);
        face->append(*name);
        auto* button = Gtk::make_managed<Gtk::Button>();
        button->set_child(*face);
        button->add_css_class("ur-bn-act");
        if (act == urnet::SidecarMailChangeTrash) button->add_css_class("danger");
        shipped::SetAccessibleLabel(*button, Say_(ActWords(act)));
        button->signal_clicked().connect([this, act = act, leaves = leaves] { Do(act, leaves); });
        bar_.append(*button);
      }
    }
    bar_.set_visible(!bar.empty() && !told);
    const bool any = told || !bar.empty();
    if (drawnFoot_.Changes(any)) SetFoot(any ? &foot_ : nullptr);
  }

  // The message beside this one, in the list it was opened from.
  void AskNeighbors() {
    if (!shared_ || !shared_->neighbor) return;
    for (const bool older : {false, true}) {
      shared_->neighbor(
          id_, older,
          [this, alive = std::weak_ptr<bool>(alive_), older, id = id_](const std::string& key) {
            if (alive.expired() || id != id_) return;
            (older ? older_ : newer_) = key;
            DrawMenu();
          });
    }
  }

  void ShowOther(const std::string& key) {
    id_ = key;
    shownId_->Set(key);
    newer_.clear();
    older_.clear();
    message_.reset();
    drawnMenu_.Forget();
    link_.Drop();
    file_.Drop();
    headers_->set_visible(false);
    search_->set_text("");
    Act([key](const Mail& mail) { mail.showMessage(key); });
    AskNeighbors();
  }

  const SharedPtr shared_;
  std::string id_;
  const std::shared_ptr<SharedText> shownId_ = std::make_shared<SharedText>(id_);
  const std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  ControllerHolder<Mail, MailSnapshot>* mail_ = nullptr;
  std::optional<urnet::SidecarMailMessage> message_;
  std::optional<urnet::SidecarMailContent> content_;
  bool contentChanged_ = true;
  bool canShowAsText_ = false;
  bool asText_ = false;
  HeldRows<urnet::SidecarMailFile> files_;
  Acts menu_;
  std::string newer_;
  std::string older_;
  sigc::connection listed_;

  Column* page_ = nullptr;
  ReadBox* read_ = nullptr;
  Gtk::Label* subject_ = nullptr;
  SenderCircle circle_;
  Gtk::Label* sender_ = nullptr;
  Gtk::Label* address_ = nullptr;
  Gtk::Label* landed_ = nullptr;
  Gtk::Button* category_ = nullptr;
  Group* standing_ = nullptr;
  Row* spam_ = nullptr;
  Row* trash_ = nullptr;
  Gtk::Label* label_ = nullptr;
  Gtk::Label* statement_ = nullptr;
  Gtk::Label* unsubscribeLine_ = nullptr;
  Gtk::Button* unsubscribe_ = nullptr;
  CodeChip code_;
  Gtk::Box* pictures_ = nullptr;
  Gtk::Label* picturesLine_ = nullptr;
  Gtk::Button* loadPictures_ = nullptr;
  Gtk::Box* text_ = nullptr;
  SentBody* sent_ = nullptr;
  Gtk::Label* leftOut_ = nullptr;
  Gtk::Label* filesTitle_ = nullptr;
  Gtk::Label* filesNote_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  KeyedRows* fileRows_ = nullptr;
  MoreRows* moreFiles_ = nullptr;
  Gtk::Label* replies_ = nullptr;
  Gtk::Box* details_ = nullptr;
  Gtk::Box* headers_ = nullptr;
  Gtk::Box foot_{Gtk::Orientation::VERTICAL, 0};
  Gtk::Box bar_{Gtk::Orientation::HORIZONTAL, 4};
  NoticeBar* notice_ = nullptr;
  SheetSlot<LinkSheet> link_;
  SheetSlot<MailFileSheet> file_;

  Drawn<std::pair<Acts, std::vector<std::string>>> drawnMenu_;
  Drawn<Acts> drawnBar_;
  Drawn<std::string> drawnPictures_;
  Drawn<bool> drawnFoot_;
};

}  // namespace

Screen* MakeMessage(const ScreenContext& context, const SharedPtr& shared) {
  auto* screen = Gtk::make_managed<MessageScreen>(context, shared);
  screen->Connect();
  return screen;
}

#ifdef UR_DEVELOPER_SHELL
namespace {

// A sample's picture: 1 is there, 2 is one that this device never shows, and 3 did not come.
Texture SamplePicture() {
  constexpr int kWidth = 480;
  constexpr int kHeight = 270;
  auto* pixels = static_cast<guchar*>(g_malloc(kWidth * kHeight * 4));
  for (int y = 0; y < kHeight; ++y) {
    for (int x = 0; x < kWidth; ++x) {
      guchar* pixel = pixels + 4 * (y * kWidth + x);
      const bool hill = y > kHeight * 2 / 3 - (x * (kWidth - x)) / 700;
      pixel[0] = hill ? 60 : 120 + y / 4;
      pixel[1] = hill ? 110 : 160 + y / 4;
      pixel[2] = hill ? 80 : 220;
      pixel[3] = 255;
    }
  }
  GBytes* bytes = g_bytes_new_take(pixels, kWidth * kHeight * 4);
  GdkTexture* texture =
      gdk_memory_texture_new(kWidth, kHeight, GDK_MEMORY_R8G8B8A8, bytes, kWidth * 4);
  g_bytes_unref(bytes);
  return Texture(texture, [](GdkTexture* held) { g_object_unref(held); });
}

MessageScreen* SampleMessage(const ScreenContext& context, const std::string& message) {
  const auto drawn = SnapshotOf<MailSnapshot>(message);
  // the route's own message, whose id the snapshot has
  ScreenContext shown = context;
  shown.route.argument = drawn ? drawn->id : std::string();
  auto* screen = Gtk::make_managed<MessageScreen>(shown, nullptr);
  screen->Alone();
  screen->PreviewPictures([](int64_t number, const SentBody::Answer& then) {
    PostToMain([number, then] { then(number == 1 ? SamplePicture() : nullptr, number == 2); });
  });
  screen->Draw(drawn ? &*drawn : nullptr);
  return screen;
}

}  // namespace

Screen* PreviewMessage(const ScreenContext& context, const std::string& message) {
  return SampleMessage(context, message);
}

Screen* PreviewMessageFile(const ScreenContext& context, const std::string& message,
                           const std::string& file, const std::string& copy) {
  auto* screen = SampleMessage(context, message);
  screen->OpenFile(*SnapshotOf<urnet::SidecarMailFile>(file));
  if (const auto read = SnapshotOf<urnet::SidecarMailFileCopy>(copy)) {
    screen->PreviewRead(*read);
  }
  return screen;
}

Screen* PreviewMessageLink(const ScreenContext& context, const std::string& message,
                           const std::string& link) {
  auto* screen = SampleMessage(context, message);
  screen->Follow(*SnapshotOf<urnet::SidecarMailLink>(link));
  return screen;
}
#endif

}  // namespace urnw::sidecar::burner
