// What the pages of a network's name share: who reads what is sent, the fields for reasons
// and links, the notice over Account, and the way back from X.
//
// GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <gtkmm.h>
#include <sigc++/sigc++.h>

#include "sidecar/ControllerHolder.hpp"
#include "sidecar/Host.hpp"
#include "sidecar/InSight.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "sidecar/burner/BurnerParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {

// Who reads what a claim, an answer or a report says, and that the person read it: off at
// first, and nothing is sent before.
class ReadersBox : public Gtk::Box {
 public:
  explicit ReadersBox(std::function<void()> changed);
  bool accepted() const { return accepted_; }
  void Set(bool accepted);

 private:
  void ShowReaders();
  void Draw();

  const std::function<void()> changed_;
  bool accepted_ = false;
  KeyedGroup rows_;
  std::unique_ptr<Sheet> readers_;
};

// Reasons in the person's own words, how much room is left near its end, and links beside
// them where `links` says so.
class ReasonFields : public Gtk::Box {
 public:
  ReasonFields(const Glib::ustring& label, bool links, std::function<void()> changed);
  std::string text() const { return text_.text(); }
  std::string links() const { return links_ ? links_->text() : std::string(); }
  void Clear();
  // Each field with the id that the sdk has for it.
  void WatchLeft(const std::function<void(Gtk::Widget& field, const char* id)>& watch);
  // `leftOver`: how many characters more the text takes. `wrong` is about the text.
  void ShowState(int64_t leftOver, const std::string& wrong);
  void ShowLinksWrong(const std::string& wrong);

 private:
  burner::LinesField text_;
  Why left_;
  Why wrong_;
  std::unique_ptr<burner::LinesField> links_;
  Why linksWrong_;
};

// Links that somebody wrote, as rows: only a web address opens.
void ShowWebLinks(KeyedGroup& group, const std::vector<std::string>& links);
void OpenWebLink(const std::string& url);

// "Report this name" at the foot of what shows another network's name: hidden for "". `place`
// is a SidecarNameReportPlace*.
void ShowReportName(KeyedGroup& group, const std::string& place, const std::string& name,
                    const std::function<void(Route)>& open);
// The way to that page, with where the name was seen.
Route ReportNameRoute(const std::string& place, const std::string& name);

// The address that X came back with, until the page that asked for it takes it. It has a code
// in it: it stays in this process alone, in no route, saved state or log.
class NameReturn {
 public:
  static NameReturn& Held();
  void Give(const std::string& url);
  std::string Take();
  sigc::signal<void()>& signal_given() { return given_; }

 private:
  std::string url_;
  sigc::signal<void()> given_;
};

// Somebody claims our name, over the first row of Account. Hidden without such a claim.
class NameBanner : public Gtk::Box {
 public:
  NameBanner(Host& host, std::function<void()> open);
  ~NameBanner() override;

 private:
  void Attach();
  void Draw(const urnet::SidecarNamePageSnapshot* snapshot);

  Host& host_;
  const std::function<void()> open_;
  MessageCard card_;
  ControllerHolder<urnet::SidecarNamePageViewController, urnet::SidecarNamePageSnapshot> holder_;
  InSight inSight_;
};

}  // namespace urnw::sidecar::account
