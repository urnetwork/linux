// The plans and their payment on one sheet (T63 to T67). Its foot has what is said of the
// payment, why the button is off, and the button, so that a price and a refusal always
// stand beside the press that they are about. Which sheet, which button and what may be
// paid again are the controller's: nothing is decided here. GTK main loop only.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "PaymentQr.hpp"
#include "sidecar/KitControls.hpp"
#include "sidecar/Page.hpp"
#include "sidecar/bot/BotParts.hpp"
#include "sidecar/bot/compute/LaunchBody.hpp"
#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// What another store has beside the compute plan, and where each is ended (T7, T63 to T65).
class OtherRenewals : public Column {
 public:
  using Act =
      std::function<void(std::function<void(const urnet::SidecarComputePlansViewController&)>)>;
  explicit OtherRenewals(Act act);
  // `renewals`: without them only a page that didn't open is said.
  void Show(const urnet::SidecarComputePlansSnapshot* snapshot, bool renewals);

 private:
  const Act act_;
  Gtk::Label* ends_ = nullptr;
  KeyedGroup rows_;
  Gtk::Label* failed_ = nullptr;
};

// A coin's invoice, exactly as it was given: each part copies, and none is rounded.
class InvoicePart : public Column {
 public:
  InvoicePart();
  ~InvoicePart() override;
  void Show(const urnet::SidecarComputeInvoice& invoice);

 private:
  void Tick();

  Gtk::Label* warning_ = nullptr;
  Gtk::DrawingArea code_;
  std::string codeText_;
  crypto_pay::QrModules modules_;
  KeyedGroup parts_;
  Gtk::Label* left_ = nullptr;
  int64_t expiresMillis_ = 0;
  bool expired_ = false;
  sigc::connection clock_;
};

class PlanSheet : public LiveSheet {
 public:
  using Controller = urnet::SidecarComputePlansViewController;
  struct Actions {
    std::function<void(std::function<void(const Controller&)>)> act;
    std::function<void(const std::string& url)> openPage;
    std::function<void()> openCloud;
    std::function<void()> openSupport;
  };
  PlanSheet(Gtk::Widget& over, Actions actions);
  // A snapshot with a sheet.
  void Show(const urnet::SidecarComputePlansSnapshot& snapshot);
  // Why the form of an enclave opened, over it; "" for none.
  void SetLaunchWhy(const std::string& why) { launch_.SetWhy(why); }
  // Which of them it shows.
  const std::string& kind() const { return kind_; }

 private:
  using Snapshot = urnet::SidecarComputePlansSnapshot;
  using PlanRow = urnet::SidecarComputePlanRow;
  void MakeBody();
  void MakeFoot();
  void DrawStorage(const Snapshot& snapshot);
  void DrawUnsettled(const Snapshot& snapshot, bool shows);
  void DrawChoice(const Snapshot& snapshot, bool shows);
  void DrawComparison(const Snapshot& snapshot, bool shows);
  void DrawUpgrade(const Snapshot& snapshot, bool shows);
  void DrawCredits(const Snapshot& snapshot, bool shows);
  void DrawInForce(const Snapshot& snapshot, bool shows);
  void DrawAsk(const Snapshot& snapshot, bool shows);
  void DrawFoot(const Snapshot& snapshot);
  void DrawStatus(const Snapshot& snapshot);

  const Actions actions_;
  std::string kind_;

  Column body_;
  FactsCard storage_;
  Gtk::Label* storageNote_ = nullptr;
  LaunchBody launch_;
  KeyedGroup unsettled_;
  KeyedGroup balance_;
  HeadRead read_;
  Gtk::Label* why_ = nullptr;
  Gtk::Label* includes_ = nullptr;
  KeyedGroup plans_;
  KeyedGroup elsewhere_;
  Gtk::Label* beyond_ = nullptr;
  Gtk::Label* prorated_ = nullptr;
  FactsCard comparison_;
  Gtk::Label* shared_ = nullptr;
  Column compared_;
  FoldSection compare_;
  Gtk::Label* own_ = nullptr;
  KeyedGroup more_;
  Gtk::Box amountLine_{Gtk::Orientation::HORIZONTAL, 8};
  Gtk::Label amount_;
  Gtk::Label amountNote_;
  Gtk::Button* less_ = nullptr;
  Gtk::Button* add_ = nullptr;
  int64_t credits_ = 0;
  int64_t step_ = 0;
  Gtk::Label* lowered_ = nullptr;
  Gtk::Label* methodsTitle_ = nullptr;
  KeyedGroup methods_;
  InvoicePart invoice_;
  Gtk::Label* expiry_ = nullptr;
  OtherRenewals renewals_;
  KeyedGroup raise_;

  Gtk::Box foot_{Gtk::Orientation::VERTICAL, 8};
  Gtk::Label* money_ = nullptr;
  Gtk::Label* reason_ = nullptr;
  std::vector<Gtk::Label*> notes_;
  std::string said_;
  Gtk::Button* lead_ = nullptr;  // to what an enclave's start is missing
  Gtk::Button* next_ = nullptr;
  Gtk::Button* finish_ = nullptr;
  Gtk::Button* check_ = nullptr;
  Gtk::Button* copy_ = nullptr;
  Gtk::Button* leave_ = nullptr;
  bool leadsToPlan_ = false;
  std::string offer_;
  std::string url_;
};

}  // namespace urnw::sidecar::bot
