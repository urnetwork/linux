// What Privacy and a run's own card about its secrets show alike: what a found value is
// called, what a redaction doesn't reach, and the files of harnesses on this computer that
// still hold a value (T39). A yes there rewrites another program's file for good, so it is
// asked for with every note, and only for the reading that the person saw. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/AccountParts.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::settings {

// A provider's format has a name; any other rule is this app's own.
std::string FoundName(const urnet::SidecarPrivacyRow& found);
// The names of a list, for a sentence.
std::string FieldNames(const std::optional<urnet::StringList>& names);
// Each place that a value went to as it was, with the advice to replace it.
void AddCopies(std::vector<std::string>& lines,
               const std::optional<urnet::SidecarPrivacyCaveatList>& copies);
// What the redaction that was just made doesn't reach.
std::vector<std::string> ReachLines(const urnet::SidecarPrivacySnapshot& now);

class PrivacyFiles : public Gtk::Box {
 public:
  using Reading = urnet::SidecarPrivacySnapshot;
  struct Acts {
    std::function<void(int64_t version, int64_t index)> search;
    std::function<void(int64_t version, int64_t index, bool all)> redact;
  };
  // `over` is what its question stands over.
  PrivacyFiles(Gtk::Widget& over, Acts acts);
  ~PrivacyFiles() override;

  // Whether there is anything to say of such files, and the row that leads to them.
  static bool Has(const Reading& now);
  static void ShowRow(Row& row, const Reading& now);

  // Null where nothing can be read: an open question goes too.
  void Show(const Reading* now);

 private:
  class Tool;
  // One file, or all that a harness offers, in the reading that it was asked in.
  struct Asked {
    int64_t version = 0;
    int64_t index = 0;
    bool all = false;
    std::string title;
    std::vector<std::string> lines;
    std::string path;
    int64_t id = 0;
    bool sent = false;
  };
  void Ask(Asked asked);
  void ShowQuestion();

  const Acts acts_;
  int64_t version_ = 0;
  Gtk::Label* values_ = nullptr;
  Gtk::Label* note_ = nullptr;
  Gtk::Button* search_ = nullptr;
  bool goesOn_ = false;
  Gtk::Widget* reading_ = nullptr;
  Gtk::Box toolsBox_{Gtk::Orientation::VERTICAL, 8};
  std::vector<Tool*> tools_;
  Gtk::Label* unsearched_ = nullptr;
  Gtk::Label* backups_ = nullptr;
  std::optional<Asked> asked_;
  int64_t asks_ = 0;
  account::ActSheet question_;
};

}  // namespace urnw::sidecar::settings
