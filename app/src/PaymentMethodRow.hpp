// The payment-method row: Card · USDC on Solana · Zcash · Monero · More coins
// as plain tabs (mmm/ZCASH-CONTRACT.md §6.1, §6.3 Linux: toggle buttons, no
// AdwToggleGroup, which the AppImage's libadwaita 1.5 lacks), labelled "Pay
// with" for a screen reader. The tabs that do not fit one line go on on the
// next, so no way to pay is cut. It sits directly above the buy button, after the
// plan cards, on the upgrade sheet's options and on the onboarding's welcome
// and offer pages.
//
// The tabs are Card, then the SDK's coin selector
// (SubscriptionBalanceStore::PaymentTabs over urnet::cryptoPaymentTabs, in its
// order and with its labels): a tab of one coin is that coin, and More coins
// (mmm/BTCPAY.md §17.6) opens a list of TAO, Bitcoin, ETH and SOL under the
// row, each with its mark and its network. With no tab the row hides itself and the surface looks
// exactly as before. A coin or tab that cannot be paid with now stays in its
// place and cannot be chosen: its label greys with "Temporarily unavailable"
// under it, and its mark stays at full contrast (no insensitive state, whose
// libadwaita filter would dim the mark with the label). "Temporarily
// unavailable" also shows under the row while the selected coin's last start
// failed with asset_unavailable; the coin stays selectable for a retry.
//
// The row only shows and reports the choice: the host follows it (the button
// and its fine print, monthly greyed for a coin) and remembers it on the
// device (CryptoInvoiceHost::SetPaymentMethod).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <gtkmm.h>

#include "CryptoPay.hpp"

namespace urnw {

// The catalog's text for a label or a line the SDK hands out (a tab's or a
// coin's label, a coin's network line, its warning, TAO's note): its store
// key as the context and its English as the msgid (I18n.hpp T_), so a pair
// the catalog lacks reads the English. A line with no key is "": the coin
// does not have it.
Glib::ustring LabelText(const std::string& key, const std::string& english);

// A method's name for "Pay with {}" and "Paying with {} is temporarily
// unavailable": Card's, or the SDK's label of a coin (urnet::cryptoAssetLabelKey
// and urnet::cryptoAssetLabel: "USDC on Solana", "TAO", "Bitcoin"), looked up
// by its key with the SDK's English as the msgid. The id itself for a method
// nothing labels.
Glib::ustring PaymentMethodName(const std::string& method);

// The store a method's offer and purchase events name (§6.1): a coin's market
// (urnet::cryptoAssetMarket: solana for USDC and SOL, zcash, monero,
// bittensor, bitcoin, ethereum), stripe for Card.
std::string PaymentMethodEventStore(const std::string& method);

// The product a coin's purchase events name (urnet::cryptoPaymentEventProduct:
// the year of Pro by the coin's ticker, pro_yearly_usdc to pro_yearly_sol, the
// welcome offer's year included): USDC and SOL share the solana store, and the
// product tells them apart. "" for Card, whose product is its plan's
// (PlanProduct), and on an SDK error.
std::string PaymentMethodEventProduct(const std::string& method);

class PaymentMethodRow : public Gtk::Box {
 public:
  PaymentMethodRow();

  // The SDK's coin selector to offer beside Card. True when it changed, so the
  // host chooses the selection again (Select); until then a selection the
  // tabs no longer offer falls back to Card. on_select does not fire for
  // either.
  bool SetTabs(const std::vector<crypto_pay::PaymentTabView>& tabs);
  // Selects `method` while it is offered, Card otherwise. Does not fire
  // on_select. `method` is the method remembered on this device from here on
  // (the host hands over the device's last choice, which every pick updates),
  // what a tap on a tab hands the SDK beside the coin chosen last there.
  void Select(const std::string& method);
  const std::string& Selected() const { return selected_; }
  // The coin a tap on the first tab that has one to pay with now would choose
  // (the SDK's cryptoPaymentTabCoin, asked as the tap asks it), or "" when no
  // tab has one.
  std::string FirstTabCoin() const;
  // "Temporarily unavailable" under the row.
  void SetUnavailable(bool unavailable);
  // Takes picks (true), or holds them while a start is in flight (false):
  // the labels grey, the marks never do.
  void SetEnabled(bool enabled);

  // Fired when the user picks a method.
  std::function<void(const std::string& method)> on_select;

 private:
  // Card's toggle ("" id) or a tab's (its id), with its label.
  struct TabChoice {
    std::string id;
    Gtk::ToggleButton* button = nullptr;
    Gtk::Label* label = nullptr;
    bool available = true;
  };
  // A coin of the More coins list, with its name.
  struct CoinChoice {
    std::string asset;
    Gtk::CheckButton* button = nullptr;
    Gtk::Label* label = nullptr;
    bool available = true;
  };

  void Rebuild();
  // the toggles and the More coins list show selected_
  void Sync();
  // each choice takes picks while the row is enabled and the choice available
  void ApplyChoosable();
  // a pick of the user's: the selection, the coin chosen last in its tab, and
  // on_select
  void Pick(const std::string& method);

  Gtk::FlowBox* toggles_ = nullptr;
  Gtk::Box* coins_ = nullptr;  // the More coins list, titled with its name
  Gtk::Label* unavailable_ = nullptr;
  std::vector<TabChoice> tabChoices_;
  std::vector<CoinChoice> coinChoices_;
  std::vector<crypto_pay::PaymentTabView> tabs_;
  std::string selected_;
  // what a tap on a tab hands the SDK (TabCoinFor): the coin chosen last in
  // that tab, kept per tab, and the remembered method (Select's last)
  crypto_pay::LastChosenCoins lastChosen_;
  std::string remembered_;
  bool enabled_ = true;
  bool syncing_ = false;  // set_active from Sync, not a pick
};

}  // namespace urnw
