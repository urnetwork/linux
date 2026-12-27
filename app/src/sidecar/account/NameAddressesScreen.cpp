// N4: the saved logins with an address under the network's old name, which stops for mail
// one day. They are read on this device alone.
// SPDX-License-Identifier: MPL-2.0
#include <string>
#include <utility>
#include <vector>

#include "Formatters.hpp"
#include "I18n.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/account/Account.hpp"
#include "sidecar/account/NameParts.hpp"
#include "sidecar/account/TeamWords.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::account {
namespace {

using Controller = urnet::SidecarNameAddressesViewController;
using Snapshot = urnet::SidecarNameAddressesSnapshot;
using Use = urnet::SidecarNameAddressUse;

class NameAddressesScreen : public ControllerScreen<Controller, Snapshot> {
 public:
  explicit NameAddressesScreen(const ScreenContext& context)
      : ControllerScreen(context, T_("name_addresses", "Addresses to change")) {
    column().AddNote(T_("name_addresses_line",
                        "These logins use an address under your old name. Change each one at "
                        "its site before mail there stops."));
    count_ = column().AddNote({});
    count_->set_visible(false);
    search_ = MakeSearch(T_("name_addresses_search",
                            "Search by address or site"), [this](const std::string& query) {
      Act([query](const Controller& c) { c.setQuery(query); });
    });
    search_->set_visible(false);
    column().AddBlock(*search_);
    read_.OnRetry([this] { Act([](const Controller& c) { c.refresh(); }); });
    column().AddBlock(read_);
    column().AddBlock(groups_);
    more_.set_visible(false);
    column().AddCard(more_);
    Open([host = context.route.argument](const urnet::Sidecar& sidecar, const urnet::Api& api) {
      return sidecar.openNameAddressesViewController(api, host);
    });
  }

 protected:
  void Draw(const Snapshot* snapshot) override {
    static const Snapshot none;
    const Snapshot& now = snapshot ? *snapshot : none;
    const std::string failed = T_("something_went_wrong", "Something went wrong.");
    read_.Show(ReadViewFor(snapshot, ReadWords{T_("name_addresses_none",
                                                  "No saved login uses an address under this "
                                                  "name."), failed, failed}));
    const bool isLarge = now.size_id == urnet::SidecarNameSizeLarge;
    count_->set_visible(isLarge);
    count_->set_text(isLarge ? Format(T_("name_addresses_count", "{} logins"), CountText(now.total))
                             : std::string());
    search_->set_visible(isLarge);
    ShowRows(ValuesOf(now.rows), now.size_id != urnet::SidecarNameSizeSmall);
    more_.Show(now.has_more ? std::vector<std::string>{"more"} : std::vector<std::string>{},
               [this](Row& row, size_t) {
                 row.SetTitle(T_("sessions_show_more", "Show more"));
                 row.OnPress([this] { Act([](const Controller& c) { c.loadMore(); }); });
               });
  }

 private:
  // Each site's logins on a card of their own, under its name where there are many.
  void ShowRows(const std::vector<Use>& rows, bool headed) {
    std::vector<std::vector<const Use*>> cards;
    for (const Use& use : rows) {
      if (cards.empty() || (headed && use.starts_group)) cards.emplace_back();
      cards.back().push_back(&use);
    }
    while (drawn_.size() < cards.size()) {
      Card card;
      card.title = MakeSectionTitle({});
      card.group = Gtk::make_managed<KeyedGroup>();
      groups_.append(*card.title);
      groups_.append(*card.group);
      drawn_.push_back(card);
    }
    for (size_t i = 0; i < drawn_.size(); ++i) {
      const bool isShown = i < cards.size();
      drawn_[i].title->set_visible(isShown && headed);
      std::vector<std::string> keys;
      if (isShown) {
        drawn_[i].title->set_text(Outside(cards[i].front()->site));
        for (const Use* use : cards[i]) keys.push_back(use->key + "\n" + use->open_url);
      }
      drawn_[i].group->Show(keys, [&](Row& row, size_t at) {
        const Use& use = *cards[i][at];
        row.ShowWhole();
        row.SetTitle(Outside(use.address));
        row.SetNote(headed ? std::string() : Outside(use.site));
        // another url is another row, so one without any is never pressed
        if (use.open_url.empty()) return;
        row.SetGo();
        row.OnPress([url = use.open_url] { OpenWebLink(url); });
      });
    }
  }

  struct Card {
    Gtk::Label* title = nullptr;
    KeyedGroup* group = nullptr;
  };

  Gtk::Label* count_ = nullptr;
  Gtk::SearchEntry* search_ = nullptr;
  HeadRead read_;
  Gtk::Box groups_{Gtk::Orientation::VERTICAL, 8};
  std::vector<Card> drawn_;
  KeyedGroup more_;
};

#ifdef UR_DEVELOPER_SHELL
void AddPreviews(Areas& areas) {
  Snapshot sample;
  sample.read = SampleRead<urnet::SidecarReadState>("content");
  sample.host = "northwind.ur.network";
  sample.size_id = urnet::SidecarNameSizeMedium;
  sample.rows = std::vector<Use>{};
  for (const char* site : {"shop.example", "travel.example"}) {
    Use use;
    use.key = site;
    use.address = "dana@northwind.ur.network";
    use.site = site;
    use.open_url = std::string("https://") + site + "/account";
    use.starts_group = true;
    sample.rows->push_back(use);
  }
  sample.total = sample.match_count = 2;
  areas.AddPreview("name-addresses",
                   {Section::Account, {}, MakesSample<NameAddressesScreen>(sample)});
}
#endif

}  // namespace

void AddNameAddresses(Areas& areas) {
  areas.AddScreen(kNameAddresses, MakesScreen<NameAddressesScreen>());
#ifdef UR_DEVELOPER_SHELL
  AddPreviews(areas);
#endif
}

}  // namespace urnw::sidecar::account
