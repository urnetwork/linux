// SPDX-License-Identifier: MPL-2.0
#include "sidecar/account/NameParts.hpp"

#include <utility>

#include "ExternalLaunch.hpp"
#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/KitRules.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/NameWords.hpp"
#include "sidecar/account/TeamWords.hpp"

namespace urnw::sidecar::account {
namespace {

// from here on the person sees how much room is left
constexpr int64_t kLeftOverShown = 200;

void Fill(std::string& secret, char with) {
  for (char& c : secret) static_cast<volatile char&>(c) = with;
}

}  // namespace

// ---- who reads it ----

ReadersBox::ReadersBox(std::function<void()> changed)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0), changed_(std::move(changed)) {
  append(rows_);
  Draw();
}

void ReadersBox::Set(bool accepted) {
  if (accepted_ == accepted) return;
  accepted_ = accepted;
  Draw();
}

void ReadersBox::Draw() {
  rows_.Show({"readers", "accept"}, [this](Row& row, size_t at) {
    row.ShowWhole();
    row.SetNoteLines(-1);
    if (at == 0) {
      row.SetTitle(T_("name_disclosure_title", "Who reads this"));
      row.SetNote(T_("name_disclosure_summary",
                     "What you send here isn’t end-to-end encrypted. URnetwork’s people read "
                     "it, and an AI agent on our own machines helps them. Nobody reads anything "
                     "else of yours."));
      row.SetGo();
      row.OnPress([this] { ShowReaders(); });
      return;
    }
    row.SetTitle(T_("name_disclosure_accept", "I’ve read who can see this"));
    row.SetSwitch(accepted_, [this](bool on) {
      accepted_ = on;
      if (changed_) changed_();
    });
  });
}

void ReadersBox::ShowReaders() {
  readers_ = std::make_unique<Sheet>(*this, T_("name_disclosure_title", "Who reads this"));
  for (const std::string& words : {
           std::string(T_("name_disclosure_summary",
                          "What you send here isn’t end-to-end encrypted. URnetwork’s people "
                          "read it, and an AI agent on our own machines helps them. Nobody reads "
                          "anything else of yours.")),
           std::string(T_("name_disclosure_kept",
                          "It stays in the case’s record until 13 months after the case closes.")),
           std::string(T_("name_disclosure_agent",
                          "The agent sorts cases, checks what can be checked and writes the "
                          "notices. Its models run on our own machines, so what you send goes to "
                          "no other company.")),
           std::string(T_("name_disclosure_person",
                          "A person reviews every case every day and makes every decision. A "
                          "claim made with X moves a name by itself after 7 days unless someone "
                          "objects.")),
           std::string(T_("name_disclosure_other_side",
                          "The other side sees the grounds and the public links, never your "
                          "words or your contact address.")),
           std::string(T_("name_disclosure_private",
                          "Your mail, files and everything else stay end-to-end encrypted. We "
                          "never ask for identity documents.")),
           std::string(T_("name_disclosure_law",
                          "A legal demand for the record reaches what is in it.")),
       })
    readers_->column().append(*MakeParagraph(words));
  auto* done =
      MakeButton(ButtonKind::Secondary, {T_("done", "Done"), [this] { readers_->close(); }});
  done->set_hexpand(true);
  readers_->SetFoot(*done);
  readers_->present();
}

// ---- the fields ----

ReasonFields::ReasonFields(const Glib::ustring& label, bool links, std::function<void()> changed)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 8), text_(label) {
  text_.onEdit = [changed](const std::string&) { changed(); };
  append(text_);
  append(left_);
  append(wrong_);
  if (!links) return;
  links_ = std::make_unique<burner::LinesField>(T_("name_links", "Public links, one per line"));
  links_->onEdit = [changed](const std::string&) { changed(); };
  links_->view().set_direction(Gtk::TextDirection::LTR);
  append(*links_);
  append(linksWrong_);
  append(*MakeNote(T_("name_links_line", "Pages anyone can open. The other side sees them.")));
}

void ReasonFields::Clear() {
  text_.Fill({});
  if (links_) links_->Fill({});
}

void ReasonFields::WatchLeft(
    const std::function<void(Gtk::Widget& field, const char* id)>& watch) {
  watch(text_, "text");
  if (links_) watch(*links_, "links");
}

void ReasonFields::ShowState(int64_t leftOver, const std::string& wrong) {
  left_.Show(leftOver < kLeftOverShown ? CountText(leftOver) : std::string());
  wrong_.Show(wrong);
}

void ReasonFields::ShowLinksWrong(const std::string& wrong) { linksWrong_.Show(wrong); }

void ShowWebLinks(KeyedGroup& group, const std::vector<std::string>& links) {
  group.Show(links, [&links](Row& row, size_t at) {
    row.ShowWhole();
    row.SetTitle(Outside(links[at]));
    row.SetGo();
    row.OnPress([url = links[at]] { OpenWebLink(url); });
  });
}

void OpenWebLink(const std::string& url) {
  if (url.rfind("https://", 0) == 0 || url.rfind("http://", 0) == 0) ext_launch::OpenUri(url);
}

Route ReportNameRoute(const std::string& place, const std::string& name) {
  return Route{kNameReport, place + " " + name};
}

void ShowReportName(KeyedGroup& group, const std::string& place, const std::string& name,
                    const std::function<void(Route)>& open) {
  group.Show(name.empty() ? std::vector<std::string>{} : std::vector<std::string>{name},
             [&](Row& row, size_t) {
               row.SetTitle(T_("name_report", "Report this name"));
               row.SetGo();
               row.OnPress([open, route = ReportNameRoute(place, name)] { open(route); });
             });
}

// ---- the way back from X ----

NameReturn& NameReturn::Held() {
  static NameReturn held;
  return held;
}

void NameReturn::Give(const std::string& url) {
  Fill(url_, 0);
  url_ = url;
  given_.emit();
}

std::string NameReturn::Take() {
  std::string url = url_;
  Fill(url_, 0);
  url_.clear();
  return url;
}

// ---- the banner ----

NameBanner::NameBanner(Host& host, std::function<void()> open)
    : Gtk::Box(Gtk::Orientation::VERTICAL, 0),
      host_(host),
      open_(std::move(open)),
      holder_(host.loops(), [this](const auto& snapshot) { Draw(snapshot.get()); }),
      // read anew each time it comes on screen: it may be another person's by then
      inSight_(*this, [this](bool shown) {
        holder_.SetShown(shown);
        if (shown) Attach();
      }) {
  append(card_);
}

NameBanner::~NameBanner() { holder_.Close(); }

void NameBanner::Attach() {
  holder_.Open([api = host_.api()] {
    const urnet::Api now = api();
    return now ? now.openSidecarNamePageViewController(urnet::OAuthPlatformLinux)
               : urnet::SidecarNamePageViewController();
  });
}

void NameBanner::Draw(const urnet::SidecarNamePageSnapshot* snapshot) {
  if (!snapshot || !snapshot->notice) {
    card_.Show({});
    return;
  }
  const urnet::SidecarNameNotice& notice = *snapshot->notice;
  card_.Show(Format(T_("name_notice_title",
                       "Someone claimed {}"), InSentence(Outside(notice.name))) + "\n" +
                 NameNoticeText(notice),
             Action{T_("migration_bar_open", "Open"), open_});
}

}  // namespace urnw::sidecar::account
