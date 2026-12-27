// A claim on a name by right (a mark, or the person's own name), and N6, a report of a name
// that somebody saw. Both go to people at URnetwork, which is said before anything is sent.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "ClientEvents.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/account/NameParts.hpp"
#include "sidecar/account/NameWords.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

// Which fields the person has been in and left: what is missing is said there alone, and
// not before they came to it.
class LeftFields {
 public:
  explicit LeftFields(std::function<void()> left) : left_(std::move(left)) {}
  void Watch(Gtk::Widget& field, const std::string& id) {
    auto focus = Gtk::EventControllerFocus::create();
    focus->signal_leave().connect([this, id] {
      if (ids_.insert(id).second && left_) left_();
    });
    field.add_controller(focus);
  }
  bool Has(const std::string& id) const { return ids_.count(id) != 0; }

 private:
  const std::function<void()> left_;
  std::set<std::string> ids_;
};

// ---- by right ------------------------------------------------------------------

using Rights = urnet::SidecarNameRightsViewController;
using RightsSnapshot = urnet::SidecarNameRightsSnapshot;
using Fields = urnet::SidecarNameRightsFields;

struct Ground {
  const char* id;
  std::string title;
  std::string line;
};

std::vector<Ground> Grounds() {
  return {
      {urnet::SidecarNameGroundRegistered, T_("name_rights_ground_registered", "A registered mark"),
       T_("name_rights_registered_line",
          "We look it up in the public register and write to the address given there.")},
      {urnet::SidecarNameGroundUnregistered, T_("name_rights_ground_unregistered", "A mark I use"),
       T_("name_rights_unregistered_line",
          "Say how you use the mark and since when, and link to pages that show it.")},
      {urnet::SidecarNameGroundLikeness, T_("name_rights_ground_likeness",
                                            "My own name, or one I’m known by"),
       T_("name_rights_likeness_line",
          "Link your official profile. We give you a text to put on it.")},
  };
}

class NameRightsScreen : public ControllerScreen<Rights, RightsSnapshot> {
 public:
  explicit NameRightsScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("name_rights_title", "Claim a name")) {
    column().AddCard(sent_);
    column().AddBlock(form_);
    form_.append(*MakeParagraph(T_("name_rights_line",
                                   "It’s free. A person reviews every claim, and the network "
                                   "that has the name can answer for 20 days.")));
    name_ = AddField(T_("name_rights_name", "Network name"), LineField::Kind::Exact, &Fields::name);
    form_.append(*MakeSectionTitle(T_("name_rights_ground", "Why it’s yours")));
    form_.append(grounds_);
    mark_ = AddField(T_("name_rights_mark", "The mark"), LineField::Kind::Text, &Fields::mark);
    office_ = AddField(T_("name_rights_office",
                          "Office, such as USPTO or EUIPO"),
                       LineField::Kind::Text, &Fields::mark_office);
    number_ = AddField(T_("name_rights_number",
                          "Registration number"), LineField::Kind::Exact, &Fields::mark_number);
    text_ = Gtk::make_managed<ReasonFields>(T_("name_rights_text",
                                               "What we should know"), /*links=*/true, [this] {
      fields_.text = text_->text();
      fields_.links = text_->links();
      Tell();
    });
    form_.append(*text_);
    form_.append(*MakeNote(T_("name_rights_no_domain",
                              "A web domain or an X handle alone doesn’t show that a name is "
                              "yours.")));
    claimant_ =
        AddField(T_("name_rights_claimant", "Your name"), LineField::Kind::Text,
                 &Fields::claimant_name);
    represents_ =
        AddField(T_("name_rights_represents",
                    "Whom you act for, if someone else"),
                 LineField::Kind::Text, &Fields::represents);
    email_ = AddField(T_("name_rights_email",
                         "Your email address"), LineField::Kind::Email, &Fields::contact_email);
    form_.append(*MakeNote(T_("name_rights_email_line",
                              "For our answers. The other side never sees it.")));
    form_.append(*MakeNote(T_("name_rights_leave_out",
                              "Leave out identity documents, photos, phone numbers, birth "
                              "dates and postal addresses.")));
    readers_ = Gtk::make_managed<ReadersBox>([this] {
      fields_.accepted = readers_->accepted();
      Tell();
    });
    form_.append(*readers_);
    left_.Watch(*name_, "name");
    left_.Watch(*mark_, "mark");
    left_.Watch(*office_, "mark_office");
    left_.Watch(*number_, "mark_number");
    text_->WatchLeft([this](Gtk::Widget& field, const char* id) { left_.Watch(field, id); });
    left_.Watch(*claimant_, "claimant_name");
    left_.Watch(*email_, "contact_email");
    DrawGrounds();
    OpenByApi([locale = ClientEventLocale()](const urnet::Api& api) {
      return api.openSidecarNameRightsViewController(locale);
    });
  }

 protected:
  void Draw(const RightsSnapshot* snapshot) override {
    static const RightsSnapshot none;
    const RightsSnapshot& now = snapshot ? *snapshot : none;
    const bool isSent = now.state_id == urnet::SidecarNameFormSent;
    const bool isSending = now.state_id == urnet::SidecarNameFormSending;
    form_.set_visible(!isSent);
    std::optional<Action> open;
    if (!now.case_id.empty())
      open = Action{T_("name_open_case", "Open the case"),
                    [this, id = now.case_id] { this->context().open(Route{kNameCase, id}); }};
    sent_.Show(isSent ? std::string(T_("name_rights_sent", "Your claim is in")) + "\n" +
                            std::string(T_("name_rights_sent_line",
                                           "We sent you an email with a link to the case. Keep "
                                           "it: the link opens the case."))
                      : std::string(),
               open);
    mark_->set_visible(now.shows_mark);
    office_->set_visible(now.shows_number);
    number_->set_visible(now.shows_number);
    const std::string wrong = NameErrorText(now.field_error_id);
    const auto isWrong = [&](const char* id) {
      return now.field_id == id && left_.Has(id) && !wrong.empty();
    };
    const auto say = [&](LineField& field, const char* id) {
      field.SetWrong(isWrong(id), isWrong(id) ? wrong : std::string());
    };
    say(*name_, "name");
    say(*mark_, "mark");
    say(*office_, "mark_office");
    say(*number_, "mark_number");
    say(*claimant_, "claimant_name");
    say(*email_, "contact_email");
    text_->ShowState(INT64_MAX, isWrong("text") ? wrong : std::string());
    text_->ShowLinksWrong(isWrong("links") ? wrong : std::string());
    if (isSent || !snapshot) {
      ShowFoot({});
      return;
    }
    ShowFoot({{ButtonKind::Primary,
               {T_("name_rights_send", "Send claim"),
                [this] { Act([](const Rights& c) { c.send(); }); }, false,
                now.can_send && !isSending},
               isSending}},
             NameErrorText(now.error_id, now.retry_at_millis));
  }

 private:
  LineField* AddField(const Glib::ustring& label, LineField::Kind kind,
                      std::string Fields::*value) {
    auto* field = Gtk::make_managed<LineField>(label, kind);
    field->onEdit = [this, value](const std::string& text) {
      fields_.*value = text;
      Tell();
    };
    form_.append(*field);
    return field;
  }

  void Tell() {
    Act([fields = fields_](const Rights& c) { c.setFields(fields); });
  }

  void DrawGrounds() {
    const std::vector<Ground> grounds = Grounds();
    std::vector<std::string> keys;
    for (const Ground& ground : grounds) keys.push_back(ground.id);
    grounds_.Show(keys, [&](Row& row, size_t at) {
      const Ground& ground = grounds[at];
      row.ShowWhole();
      row.SetNoteLines(-1);
      row.SetTitle(ground.title);
      row.SetNote(fields_.ground_id == ground.id ? ground.line : std::string());
      row.SetChoice(fields_.ground_id == ground.id);
      row.OnPress([this, id = std::string(ground.id)] {
        fields_.ground_id = id;
        Tell();
        // not within the press, whose row is drawn again
        Glib::signal_idle().connect_once(sigc::track_object([this] { DrawGrounds(); }, *this));
      });
    });
  }

  Fields fields_;
  LeftFields left_{[this] {
    if (lastSnapshot()) Draw(lastSnapshot());
  }};
  MessageCard sent_;
  Gtk::Box form_{Gtk::Orientation::VERTICAL, 12};
  LineField* name_ = nullptr;
  KeyedGroup grounds_;
  LineField* mark_ = nullptr;
  LineField* office_ = nullptr;
  LineField* number_ = nullptr;
  ReasonFields* text_ = nullptr;
  LineField* claimant_ = nullptr;
  LineField* represents_ = nullptr;
  LineField* email_ = nullptr;
  ReadersBox* readers_ = nullptr;
};

// ---- a report ------------------------------------------------------------------

using Report = urnet::SidecarNameReportViewController;
using ReportSnapshot = urnet::SidecarNameReportSnapshot;

class NameReportScreen : public ControllerScreen<Report, ReportSnapshot> {
 public:
  explicit NameReportScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("name_report", "Report this name")) {
    column().AddCard(sent_);
    column().AddBlock(form_);
    form_.append(fixed_);
    name_ = Gtk::make_managed<LineField>(T_("name_report_name",
                                            "The name you saw"), LineField::Kind::Exact);
    name_->onEdit = [this](const std::string& text) {
      Act([text](const Report& c) { c.setName(text); });
    };
    form_.append(*name_);
    form_.append(*MakeSectionTitle(T_("name_report_what", "What’s wrong?")));
    form_.append(categories_);
    const auto changed = [this] { Tell(); };
    text_ = Gtk::make_managed<ReasonFields>(T_("name_report_text",
                                               "Details (optional)"), /*links=*/true, changed);
    form_.append(*text_);
    email_ = Gtk::make_managed<LineField>(T_("name_report_email",
                                             "Your email address, to hear the decision "
                                             "(optional)"), LineField::Kind::Email);
    email_->onEdit = [this](const std::string&) { Tell(); };
    form_.append(*email_);
    readers_ = Gtk::make_managed<ReadersBox>(changed);
    form_.append(*readers_);
    form_.append(*MakeNote(T_("name_report_line",
                              "We remove your text after the first review. A report never "
                              "gives you the name.")));
    left_.Watch(*name_, "name");
    text_->WatchLeft([this](Gtk::Widget& field, const char* id) { left_.Watch(field, id); });
    left_.Watch(*email_, "contact_email");
    // where it was seen, and the name after it
    const std::string& seen = context.route.argument;
    const size_t space = seen.find(' ');
    const std::string place = seen.substr(0, space);
    const std::string name = space == std::string::npos ? std::string() : seen.substr(space + 1);
    OpenByApi([name, place, locale = ClientEventLocale()](const urnet::Api& api) {
      return api.openSidecarNameReportViewController(name, place, locale);
    });
  }

 protected:
  void Draw(const ReportSnapshot* snapshot) override {
    static const ReportSnapshot none;
    const ReportSnapshot& now = snapshot ? *snapshot : none;
    const bool isSent = now.state_id == urnet::SidecarNameFormSent;
    const bool isSending = now.state_id == urnet::SidecarNameFormSending;
    form_.set_visible(!isSent);
    sent_.Show(isSent ? std::string(T_("name_report_sent",
                                       "Thanks. A person reviews every report.")) : std::string());
    fixed_.Show(now.name_fixed ? std::vector<std::string>{now.name} : std::vector<std::string>{},
                [&](Row& row, size_t) {
                  row.ShowWhole();
                  row.SetTitle(Outside(now.name));
                });
    name_->set_visible(!now.name_fixed);
    const auto& categories = ValuesOf(now.category_ids);
    categories_.Show(categories, [&](Row& row, size_t at) {
      row.ShowWhole();
      row.SetTitle(NameReportWords(categories[at]));
      row.SetChoice(categories[at] == now.category_id);
      row.OnPress([this, id = categories[at]] {
        Act([id](const Report& c) { c.setCategory(id); });
      });
    });
    const std::string wrong = NameErrorText(now.field_error_id);
    const auto isWrong = [&](const char* id) {
      return now.field_id == id && left_.Has(id) && !wrong.empty();
    };
    name_->SetWrong(isWrong("name"), wrong);
    text_->ShowState(now.left_over, isWrong("text") ? wrong : std::string());
    text_->ShowLinksWrong(isWrong("links") ? wrong : std::string());
    email_->SetWrong(isWrong("contact_email"), wrong);
    if (isSent || !snapshot) {
      ShowFoot({});
      return;
    }
    ShowFoot({{ButtonKind::Primary,
               {T_("name_report_send", "Send report"),
                [this] { Act([](const Report& c) { c.send(); }); }, false,
                now.can_send && !isSending},
               isSending}},
             NameErrorText(now.error_id));
  }

 private:
  void Tell() {
    Act([text = text_->text(), links = text_->links(), email = email_->text(),
         accepted = readers_->accepted()](const Report& c) {
      c.setText(text, links, email, accepted);
    });
  }

  LeftFields left_{[this] {
    if (lastSnapshot()) Draw(lastSnapshot());
  }};
  MessageCard sent_;
  Gtk::Box form_{Gtk::Orientation::VERTICAL, 12};
  KeyedGroup fixed_;
  LineField* name_ = nullptr;
  KeyedGroup categories_;
  ReasonFields* text_ = nullptr;
  LineField* email_ = nullptr;
  ReadersBox* readers_ = nullptr;
};

#ifdef UR_DEVELOPER_SHELL
void AddPreviews(Areas& areas) {
  RightsSnapshot rights;
  rights.state_id = urnet::SidecarNameFormWriting;
  rights.shows_mark = rights.shows_number = true;
  areas.AddPreview("name-rights", {Section::Account, {}, MakesSample<NameRightsScreen>(rights)});
  rights.state_id = urnet::SidecarNameFormSent;
  rights.case_id = "1";
  areas.AddPreview("name-rights-sent",
                   {Section::Account, {}, MakesSample<NameRightsScreen>(rights)});
  ReportSnapshot report;
  report.state_id = urnet::SidecarNameFormWriting;
  report.name = "northwind";
  report.name_fixed = true;
  report.left_over = 1000;
  report.category_ids = std::vector<std::string>{
      urnet::SidecarNameReportImpersonation, urnet::SidecarNameReportPhishing,
      urnet::SidecarNameReportHate, urnet::SidecarNameReportOther};
  areas.AddPreview("name-report", {Section::Account, {}, MakesSample<NameReportScreen>(report)});
}
#endif

}  // namespace

void AddNameForms(Areas& areas) {
  areas.AddScreen(kNameRights, MakesScreen<NameRightsScreen>());
  areas.AddScreen(kNameReport, MakesScreen<NameReportScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
