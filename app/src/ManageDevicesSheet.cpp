// SPDX-License-Identifier: MPL-2.0
#include "ManageDevicesSheet.hpp"

#include <glib.h>

#include <algorithm>
#include <cstdint>
#include <utility>

#include "DisplayText.hpp"
#include "Formatters.hpp"  // RelativeTime, the sessions screen's "Last used" words; LocalDateTime
#include "I18n.hpp"
#include "PaneKit.hpp"
#include "ProFeaturesText.hpp"
#include "Ui.hpp"

namespace urnw {
namespace {

// The sdk's snapshot in the plain values the presentation reads, by the sdk's
// own spellings of its kinds and errors. A device's name and spec are external
// text (a user named the device), filtered as every other name is.
manage_devices::Snapshot PlainOf(const urnet::ManageDevicesSnapshot& snapshot) {
  manage_devices::Snapshot plain;
  if (snapshot.Devices) {
    for (const urnet::ManagedDevice& device : *snapshot.Devices) {
      manage_devices::Device row;
      row.clientId = device.ClientId.value_or(std::string());
      row.proxy = device.Kind == urnet::ManagedDeviceKindProxy;
      row.name = SanitizeExternalDisplayText(device.Name);
      row.spec = SanitizeExternalDisplayText(device.Spec);
      row.thisDevice = device.ThisDevice;
      row.connected = device.Connected;
      row.lastSeenMillis = device.LastSeenTime;
      plain.devices.push_back(std::move(row));
    }
  }
  plain.hasMore = snapshot.HasMore;
  plain.hasBefore = snapshot.HasBefore;
  plain.loadingMore = snapshot.LoadingMore;
  plain.showsSearch = snapshot.ShowsSearch;
  plain.search = SanitizeExternalDisplayText(snapshot.Search);
  plain.connectedOnly = snapshot.FilterId == urnet::ManageDevicesFilterConnected;
  plain.totalCount = snapshot.TotalCount;
  plain.connectedCount = snapshot.ConnectedCount;
  plain.matchCount = snapshot.MatchCount;
  plain.countsMore = snapshot.CountsMore;
  if (snapshot.EmptyId == urnet::ManageDevicesEmptyNoMatch) {
    plain.empty = manage_devices::Empty::NoMatch;
  } else if (snapshot.EmptyId == urnet::ManageDevicesEmptyNoneConnected) {
    plain.empty = manage_devices::Empty::NoneConnected;
  } else if (snapshot.EmptyId == urnet::ManageDevicesEmptyNoDevices) {
    plain.empty = manage_devices::Empty::NoDevices;
  }
  plain.newestDevicesOnly = snapshot.NewestDevicesOnly;
  plain.loaded = snapshot.Loaded;
  plain.loading = snapshot.Loading;
  plain.removingClientId = snapshot.RemovingClientId.value_or(std::string());
  if (snapshot.ErrorId == urnet::ManageDevicesErrorSignInRequired) {
    plain.error = manage_devices::Error::SignInRequired;
  } else if (snapshot.ErrorId == urnet::ManageDevicesErrorLoadFailed) {
    plain.error = manage_devices::Error::LoadFailed;
  } else if (snapshot.ErrorId == urnet::ManageDevicesErrorLoadMoreFailed) {
    plain.error = manage_devices::Error::LoadMoreFailed;
  } else if (snapshot.ErrorId == urnet::ManageDevicesErrorRemoveFailed) {
    plain.error = manage_devices::Error::RemoveFailed;
  } else if (snapshot.ErrorId == urnet::ManageDevicesErrorRemoveUnsigned) {
    plain.error = manage_devices::Error::RemoveUnsigned;
  }
  // the sdk times "Connecting this device…": it says so for a while after a
  // removal added this device again, not for as long as the sheet shows
  plain.connectingThisDevice = snapshot.ConnectingThisDevice;
  // the network's Pro features in use, by the sdk's prompt values; a list
  // from a daemon on an older sdk carries none, and says nothing
  if (snapshot.ProFeatures) {
    plain.proFeatures = pro_features::PromptOf(snapshot.ProFeatures->Prompt);
    if (snapshot.ProFeatures->HostedProxies) {
      plain.hostedProxiesEndMillis = snapshot.ProFeatures->HostedProxies->EndTime;
    }
  }
  // the same: no warning
  if (snapshot.SmtpWarning && snapshot.SmtpWarning->Show) {
    plain.smtpWarningShown = true;
    plain.smtpWarnMillis = snapshot.SmtpWarning->WarnTime;
    plain.smtpRepeatBanStartMillis = snapshot.SmtpWarning->RepeatBanStartTime;
    plain.smtpRepeatBanEndMillis = snapshot.SmtpWarning->RepeatBanEndTime;
  }
  return plain;
}

Gtk::Label* MakeLine(const Glib::ustring& text, const char* cssClass) {
  auto* line = Gtk::make_managed<Gtk::Label>(text);
  line->set_xalign(0);
  line->set_wrap(true);
  if (cssClass) line->add_css_class(cssClass);
  return line;
}

constexpr int kRowSpacing = 4;

}  // namespace

ManageDevicesSheet::ManageDevicesSheet(Gtk::Window& parent, SdkHost& host) : host_(host) {
  EnsureDrawerCss();
  set_title(T_(manage_devices::kTitleText.key, manage_devices::kTitleText.english));
  set_transient_for(parent);
  set_modal(true);
  set_default_size(440, -1);
  set_hide_on_close(true);
  CloseOnDismiss(*this);
  BuildUi();
  // however it hides, the list closes with it
  property_visible().signal_changed().connect([this] {
    if (!get_visible()) OnHidden();
  });
}

ManageDevicesSheet::~ManageDevicesSheet() {
  // the window goes with the app: nothing posted for it runs, and a hide raised
  // on the way out asks nothing more of the host
  *alive_ = false;
}

void ManageDevicesSheet::BuildUi() {
  auto* root = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 12);
  root->set_margin(24);
  set_child(*root);

  auto* heading = MakeLine(T_(manage_devices::kTitleText.key, manage_devices::kTitleText.english),
                           "ur-step-heading");
  root->append(*heading);

  // why a refused sign-in opened it: what the refusal said
  message_ = MakeLine("", "ur-body");
  message_->set_visible(false);
  root->append(*message_);

  // the network's Pro features in use, above the list of its proxies: the
  // prompt's title and body with Get Pro, and no close (Render)
  proFeaturesBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  proFeaturesTitle_ = MakeLine("", "ur-row-title");
  proFeaturesBox_->append(*proFeaturesTitle_);
  proFeaturesBody_ = MakeLine("", "ur-body");
  proFeaturesBox_->append(*proFeaturesBody_);
  proFeaturesProxyNeeds_ = pro_features::MakeProxyNeedsLink();
  proFeaturesBox_->append(*proFeaturesProxyNeeds_);
  proFeaturesGetPro_ = Gtk::make_managed<Gtk::Button>(T_("get_pro", "Get Pro"));
  proFeaturesGetPro_->set_halign(Gtk::Align::START);
  proFeaturesGetPro_->signal_clicked().connect([this] {
    // this modal sheet steps aside, so the upgrade comes up over the window
    set_visible(false);
    if (on_get_pro) on_get_pro();
  });
  proFeaturesBox_->append(*proFeaturesGetPro_);
  proFeaturesBox_->set_visible(false);
  root->append(*proFeaturesBox_);

  // A hosted proxy of the network tried to send email over SMTP port 25: the
  // sdk's warning, with no action (the user stops the app or tool that sent
  // it). Render's words; hidden while none.
  smtpWarningBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  smtpWarningTitle_ = MakeLine("", "ur-row-title");
  smtpWarningBox_->append(*smtpWarningTitle_);
  smtpWarningBody_ = MakeLine("", "ur-body");
  smtpWarningBox_->append(*smtpWarningBody_);
  smtpWarningRepeat_ = MakeLine("", "ur-body");
  smtpWarningBox_->append(*smtpWarningRepeat_);
  smtpWarningBox_->set_visible(false);
  root->append(*smtpWarningBox_);

  listBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  listBox_->append(
      *MakeLine(T_(manage_devices::kHelpText.key, manage_devices::kHelpText.english), "ur-caption"));
  auto* status = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  statusText_ = MakeLine("", "ur-caption");
  statusText_->set_hexpand(true);
  statusText_->set_visible(false);
  status->append(*statusText_);
  retryButton_ = Gtk::make_managed<Gtk::Button>(T_("retry", "Retry"));
  retryButton_->add_css_class("flat");
  retryButton_->set_valign(Gtk::Align::CENTER);
  retryButton_->set_visible(false);
  retryButton_->signal_clicked().connect([this] { host_.RefreshManageDevices(); });
  status->append(*retryButton_);
  listBox_->append(*status);
  loading_ = Gtk::make_managed<Gtk::Spinner>();
  loading_->set_halign(Gtk::Align::CENTER);
  loading_->set_valign(Gtk::Align::CENTER);
  loading_->set_halign(Gtk::Align::START);
  loading_->set_visible(false);
  listBox_->append(*loading_);
  searchBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  search_ = Gtk::make_managed<Gtk::SearchEntry>();
  const Glib::ustring search =
      T_(manage_devices::kSearchText.key, manage_devices::kSearchText.english);
  search_->set_placeholder_text(search);
  kit::SetAccessibleLabel(*search_, search);
  // every edit at once: the wait before a search is the sdk's
  search_->signal_changed().connect(
      [this] { host_.SearchManagedDevices(search_->get_text().raw()); });
  searchBox_->append(*search_);
  auto* filters = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL);
  filters->add_css_class("linked");
  all_ = Gtk::make_managed<Gtk::ToggleButton>();
  connected_ = Gtk::make_managed<Gtk::ToggleButton>();
  connected_->set_group(*all_);
  const auto filter = [this](Gtk::ToggleButton& button, const char* id) {
    button.signal_toggled().connect([this, &button, id] {
      if (!fillsFilters_ && button.get_active()) host_.FilterManagedDevices(id);
    });
  };
  filter(*all_, urnet::ManageDevicesFilterAll);
  filter(*connected_, urnet::ManageDevicesFilterConnected);
  filters->append(*all_);
  filters->append(*connected_);
  searchBox_->append(*filters);
  match_ = MakeLine("", "ur-caption");
  searchBox_->append(*match_);
  searchBox_->set_visible(false);
  listBox_->append(*searchBox_);

  // above the rows of a network with too many clients to list them all
  newestOnlyText_ = MakeLine(
      T_(manage_devices::kNewestOnlyText.key, manage_devices::kNewestOnlyText.english), "ur-caption");
  newestOnlyText_->set_visible(false);
  listBox_->append(*newestOnlyText_);
  rowsBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, kRowSpacing);
  auto* rows = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  rows->append(*rowsBox_);
  empty_ = MakeLine("", "ur-body");
  empty_->set_visible(false);
  rows->append(*empty_);
  loadingMore_ = Gtk::make_managed<Gtk::Spinner>();
  loadingMore_->set_halign(Gtk::Align::CENTER);
  loadingMore_->set_valign(Gtk::Align::CENTER);
  loadingMore_->set_visible(false);
  rows->append(*loadingMore_);
  moreFailed_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  auto* failed = MakeLine(
      T_(manage_devices::kLoadMoreFailedText.key, manage_devices::kLoadMoreFailedText.english),
      "ur-error-text");
  failed->set_hexpand(true);
  moreFailed_->append(*failed);
  auto* again = Gtk::make_managed<Gtk::Button>(T_("retry", "Retry"));
  again->add_css_class("flat");
  again->signal_clicked().connect([this] { host_.LoadMoreManagedDevices(); });
  moreFailed_->append(*again);
  moreFailed_->set_visible(false);
  rows->append(*moreFailed_);
  scroller_ = Gtk::make_managed<Gtk::ScrolledWindow>();
  scroller_->set_policy(Gtk::PolicyType::NEVER, Gtk::PolicyType::AUTOMATIC);
  scroller_->set_propagate_natural_height(true);
  scroller_->set_max_content_height(360);
  scroller_->set_child(*rows);
  scroller_->get_vadjustment()->signal_value_changed().connect([this] { LoadNear(); });
  scroller_->get_vadjustment()->signal_changed().connect([this] {
    if (standAt_) scroller_->get_vadjustment()->set_value(*std::exchange(standAt_, std::nullopt));
    LoadNear();
  });
  listBox_->append(*scroller_);
  root->append(*listBox_);

  // the confirmation, in the list's place while it asks
  confirmBox_ = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 8);
  confirmBox_->set_visible(false);
  confirmBox_->append(*MakeLine(
      T_(manage_devices::kRemoveTitleText.key, manage_devices::kRemoveTitleText.english),
      "ur-row-title"));
  confirmBody_ = MakeLine("", "ur-body");
  confirmBox_->append(*confirmBody_);
  auto* answers = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  answers->set_halign(Gtk::Align::END);
  auto* cancel = Gtk::make_managed<Gtk::Button>(T_("cancel", "Cancel"));
  cancel->signal_clicked().connect([this] { CancelRemove(); });
  answers->append(*cancel);
  auto* remove = Gtk::make_managed<Gtk::Button>(T_("remove", "Remove"));
  remove->add_css_class("destructive-action");  // red IS the confirmation context
  remove->signal_clicked().connect([this] { ConfirmRemove(); });
  answers->append(*remove);
  confirmBox_->append(*answers);
  root->append(*confirmBox_);

  auto* actions = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  actions->set_halign(Gtk::Align::END);
  auto* done = Gtk::make_managed<Gtk::Button>(T_("done", "Done"));
  done->add_css_class("suggested-action");
  done->signal_clicked().connect([this] { set_visible(false); });
  actions->append(*done);
  root->append(*actions);
}

void ManageDevicesSheet::Open(bool forSignIn, const Glib::ustring& message) {
  forSignIn_ = forSignIn;
  // a new open: what an earlier one sent is not this list's
  const uint64_t issued = ++*epoch_;
  confirming_.reset();
  confirmBox_->set_visible(false);
  listBox_->set_visible(true);
  snapshot_ = manage_devices::Snapshot{};
  canManage_ = true;
  standAt_.reset();
  search_->set_text({});
  SetMessage(message);
  Render();
  std::weak_ptr<bool> alive = alive_;
  std::weak_ptr<uint64_t> epoch = epoch_;
  host_.OpenManageDevices(forSignIn, [this, alive, epoch, issued](SdkHost::ManageDevicesUpdate update) {
    PostToMain([this, alive, epoch, issued, update = std::move(update)] {
      const auto live = alive.lock();
      const auto current = epoch.lock();
      if (!live || !*live || !current || *current != issued) return;
      Apply(update);
    });
  });
  present();
}

void ManageDevicesSheet::SetMessage(const Glib::ustring& message) {
  message_->set_text(message);
  message_->set_visible(!message.empty());
}

void ManageDevicesSheet::Dismiss() {
  if (get_visible()) set_visible(false);
}

void ManageDevicesSheet::OnHidden() {
  if (!*alive_) return;
  ++*epoch_;
  confirming_.reset();
  host_.CloseManageDevices();
  g_message("app: the device list closed");
  if (on_closed) on_closed();
}

void ManageDevicesSheet::Apply(const SdkHost::ManageDevicesUpdate& update) {
  snapshot_ = PlainOf(update.snapshot);
  canManage_ = update.canManage;
  // the device being confirmed went (removed elsewhere, or by this sheet):
  // nothing left to ask about
  if (confirming_) {
    bool listed = false;
    for (const auto& device : snapshot_.devices) {
      if (device.clientId == confirming_->clientId) listed = true;
    }
    if (!listed) CancelRemove();
  }
  Render();
}

manage_devices::Words ManageDevicesSheet::MakeWords() const {
  manage_devices::Words words;
  words.lookup = [](const manage_devices::Text& text) {
    return std::string(T_(text.key, text.english));
  };
  words.lookupCounted = [](const manage_devices::CountedText& text, int64_t count) {
    return std::string(CountedText(text.key, text.one, text.other,
                                   static_cast<unsigned long>(std::max<int64_t>(0, count))));
  };
  words.format = [](const std::string& pattern, const std::string& arg) {
    return FormatArgs(pattern.c_str(), {arg});
  };
  const int64_t nowMillis = g_get_real_time() / 1000;
  words.relative = [nowMillis](int64_t unixMillis) {
    return RelativeTime((nowMillis - unixMillis) / 1000);
  };
  return words;
}

void ManageDevicesSheet::Render() {
  // the network's Pro features in use, whatever the list's own state says
  const pro_features::Notice proFeatures = pro_features::NoticeFor(snapshot_.proFeatures);
  proFeaturesBox_->set_visible(proFeatures.shows);
  proFeaturesTitle_->set_text(T_(proFeatures.title.key, proFeatures.title.english));
  proFeaturesBody_->set_text(pro_features::BodyText(proFeatures, snapshot_.hostedProxiesEndMillis));
  proFeaturesProxyNeeds_->set_visible(proFeatures.asksProxyNeeds);
  proFeaturesGetPro_->set_visible(pro_features::ListOffersUpgrade(forSignIn_));

  // the SMTP warning, whatever the list's own state says; dates and times in
  // the user's locale
  smtpWarningBox_->set_visible(snapshot_.smtpWarningShown);
  if (snapshot_.smtpWarningShown) {
    const std::string warn = LocalDateTime(snapshot_.smtpWarnMillis / 1000);
    const std::string start = LocalDateTime(snapshot_.smtpRepeatBanStartMillis / 1000);
    const std::string end = LocalDateTime(snapshot_.smtpRepeatBanEndMillis / 1000);
    smtpWarningTitle_->set_text(
        T_(manage_devices::kSmtpWarningTitleText.key, manage_devices::kSmtpWarningTitleText.english));
    smtpWarningBody_->set_text(Format(T_(manage_devices::kSmtpWarningMessageText.key,
                                         manage_devices::kSmtpWarningMessageText.english),
                                      warn, start));
    smtpWarningRepeat_->set_text(Format(T_(manage_devices::kSmtpWarningRepeatText.key,
                                           manage_devices::kSmtpWarningRepeatText.english),
                                        start, end));
  }

  const manage_devices::Status status = manage_devices::StatusOf(snapshot_, canManage_);
  if (status.line) {
    statusText_->set_text(T_(status.line->key, status.line->english));
    if (status.error) {
      statusText_->add_css_class("ur-error-text");
    } else {
      statusText_->remove_css_class("ur-error-text");
    }
    statusText_->set_visible(true);
  } else {
    statusText_->set_visible(false);
  }
  retryButton_->set_visible(status.offersRetry);
  newestOnlyText_->set_visible(status.saysNewestOnly);
  loading_->set_visible(status.loading);
  if (status.loading) {
    loading_->start();
  } else {
    loading_->stop();
  }

  const manage_devices::Words words = MakeWords();
  searchBox_->set_visible(status.showsRows && snapshot_.showsSearch);
  fillsFilters_ = true;
  all_->set_label(manage_devices::AllOf(snapshot_, words));
  connected_->set_label(manage_devices::ConnectedOf(snapshot_, words));
  (snapshot_.connectedOnly ? connected_ : all_)->set_active(true);
  fillsFilters_ = false;
  const std::string match = manage_devices::MatchOf(snapshot_, words);
  match_->set_text(match);
  match_->set_visible(!match.empty());
  RenderRows(status, words);
  const std::string none =
      status.showsRows ? manage_devices::EmptyOf(snapshot_, words) : std::string();
  empty_->set_text(none);
  empty_->set_visible(!none.empty());
  const bool more = status.showsRows && snapshot_.loadingMore;
  loadingMore_->set_visible(more);
  more ? loadingMore_->start() : loadingMore_->stop();
  moreFailed_->set_visible(status.showsRows &&
                           snapshot_.error == manage_devices::Error::LoadMoreFailed);
}

ManageDevicesSheet::RowParts ManageDevicesSheet::MakeRow(const std::string& clientId) {
  RowParts parts;
  parts.row = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::HORIZONTAL, 8);
  parts.row->set_margin_top(8);
  parts.row->set_margin_bottom(8);
  auto* lines = Gtk::make_managed<Gtk::Box>(Gtk::Orientation::VERTICAL, 0);
  lines->set_hexpand(true);
  parts.title = MakeLine("", "ur-row-title");
  lines->append(*parts.title);
  parts.detail = MakeLine("", "ur-caption");
  lines->append(*parts.detail);
  parts.row->append(*lines);
  parts.removing = Gtk::make_managed<Gtk::Spinner>();
  parts.removing->set_halign(Gtk::Align::CENTER);
  parts.removing->set_valign(Gtk::Align::CENTER);
  parts.removing->set_valign(Gtk::Align::CENTER);
  parts.row->append(*parts.removing);
  parts.remove = Gtk::make_managed<Gtk::Button>(T_("remove", "Remove"));
  parts.remove->add_css_class("flat");
  parts.remove->add_css_class("destructive-action");
  parts.remove->set_valign(Gtk::Align::CENTER);
  parts.remove->signal_clicked().connect([this, clientId] {
    if (const auto at = rows_.find(clientId); at != rows_.end()) AskRemove(at->second.device);
  });
  parts.row->append(*parts.remove);
  return parts;
}

void ManageDevicesSheet::RenderRows(const manage_devices::Status& status,
                                    const manage_devices::Words& words) {
  // the first row in sight stays where it is, whatever comes or goes over it
  const double at = scroller_->get_vadjustment()->get_value();
  std::vector<std::pair<Gtk::Widget*, double>> tops;
  for (Gtk::Widget* row = rowsBox_->get_first_child(); row && 0 < at;
       row = row->get_next_sibling())
    tops.emplace_back(row, TopOf(*row));

  std::map<std::string, RowParts> kept;
  std::vector<Gtk::Widget*> shown;
  if (status.showsRows) {
    for (const manage_devices::Device& device : snapshot_.devices) {
      if (kept.count(device.clientId)) continue;
      const auto old = rows_.find(device.clientId);
      RowParts parts = old == rows_.end() ? MakeRow(device.clientId) : old->second;
      parts.device = device;
      parts.title->set_text(manage_devices::TitleOf(device, words));
      const std::string detail = manage_devices::DetailOf(device, words);
      parts.detail->set_text(detail);
      parts.detail->set_visible(!detail.empty());
      const bool removable = manage_devices::Removable(device);
      const bool removing = removable && snapshot_.removingClientId == device.clientId;
      parts.removing->set_visible(removing);
      removing ? parts.removing->start() : parts.removing->stop();
      parts.remove->set_visible(removable && !removing);
      parts.remove->set_sensitive(status.removeEnabled);
      shown.push_back(parts.row);
      kept.emplace(device.clientId, parts);
    }
  }
  for (const auto& [id, parts] : rows_) {
    if (kept.count(id)) continue;
    for (auto& top : tops) {
      if (top.first == parts.row) top.first = nullptr;
    }
    rowsBox_->remove(*parts.row);
  }
  rows_ = std::move(kept);
  Gtk::Widget* before = nullptr;
  for (Gtk::Widget* row : shown) {
    if (!row->get_parent()) {
      before ? rowsBox_->insert_child_after(*row, *before) : rowsBox_->prepend(*row);
    } else if (row->get_prev_sibling() != before) {
      before ? rowsBox_->reorder_child_after(*row, *before)
             : rowsBox_->reorder_child_at_start(*row);
    }
    before = row;
  }

  Gtk::Widget* anchor = nullptr;
  double was = 0;
  for (const auto& [row, top] : tops) {
    if (!row || (anchor && at < top)) continue;
    anchor = row;
    was = top;
  }
  if (!anchor) return;
  const double moved = TopOf(*anchor) - was;
  if (-1 < moved && moved < 1) return;
  // rows that went leave room now, and rows that came have it after the layout
  scroller_->get_vadjustment()->set_value(at + moved);
  if (0 < moved) standAt_ = at + moved;
}

double ManageDevicesSheet::TopOf(const Gtk::Widget& row) const {
  double top = 0;
  const int width = rowsBox_->get_width();
  for (const Gtk::Widget* over = rowsBox_->get_first_child(); over && over != &row;
       over = over->get_next_sibling()) {
    if (!over->get_visible()) continue;
    int least = 0, natural = 0, baseline = 0, naturalBaseline = 0;
    over->measure(Gtk::Orientation::VERTICAL, width, least, natural, baseline, naturalBaseline);
    top += natural + kRowSpacing;
  }
  return top;
}

void ManageDevicesSheet::LoadNear() {
  if (standAt_ || rows_.empty()) return;
  const auto adjustment = scroller_->get_vadjustment();
  const double page = adjustment->get_page_size();
  const double at = adjustment->get_value();
  // asking too often does no harm: the sdk makes one read at a time
  if (snapshot_.hasMore && !snapshot_.loadingMore &&
      snapshot_.error != manage_devices::Error::LoadMoreFailed &&
      adjustment->get_upper() - page <= at + page)
    host_.LoadMoreManagedDevices();
  if (snapshot_.hasBefore && !snapshot_.loadingMore && at < page) host_.LoadEarlierManagedDevices();
}

void ManageDevicesSheet::AskRemove(const manage_devices::Device& device) {
  if (!manage_devices::Removable(device)) return;
  confirming_ = device;
  const std::string title = manage_devices::TitleOf(device, MakeWords());
  confirmBody_->set_text(Format(
      T_(manage_devices::kRemoveBodyText.key, manage_devices::kRemoveBodyText.english), title));
  listBox_->set_visible(false);
  confirmBox_->set_visible(true);
}

void ManageDevicesSheet::ConfirmRemove() {
  if (!confirming_) return;
  const std::string clientId = confirming_->clientId;
  CancelRemove();
  // the sdk removes it, then adds this device again once the slot is free
  host_.RemoveManagedDevice(clientId);
}

void ManageDevicesSheet::CancelRemove() {
  confirming_.reset();
  confirmBox_->set_visible(false);
  listBox_->set_visible(true);
}

}  // namespace urnw
