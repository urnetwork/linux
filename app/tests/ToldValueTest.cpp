// A listener's event is drawn from the value the listener told (ToldValue.hpp).
// The handlers asked the device again, whose getter starts a read that tells the
// listener when its answer differs: while this device shared its connection,
// the month's data differed at every read, and the page, the sdk and the daemon
// went round as fast as the daemon answered.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "ToldValue.hpp"
#include "WiringSource.hpp"

namespace {

using urnw::ToldValue;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

// A DeviceRemote's status by the sdk's rules (device_remote_getter_read.go): the
// getter answers the last known value and starts one read, and a report or a
// read that changes the last known value tells the listener. The daemon's value
// moves between any two reads, as the data shared does while the device shares.
// Step() runs what is due, one thing at a time, so a round trip is a step.
class SharingRemote {
 public:
  std::function<void(std::optional<int64_t>)> listener;

  std::optional<int64_t> Get() {
    if (!reading_) {
      reading_ = true;
      due_.push_back([this] {
        reading_ = false;
        ++readCount;
        Learn(daemonByteCount_ += 1);
      });
    }
    return lastKnown_;
  }

  // the daemon's report, at most once a second while it shares
  void Report() { Learn(daemonByteCount_ += 1); }

  bool Step() {
    if (due_.empty()) return false;
    const std::function<void()> next = due_.front();
    due_.erase(due_.begin());
    next();
    return true;
  }

  int readCount = 0;

 private:
  void Learn(int64_t byteCount) {
    if (lastKnown_ == byteCount) return;
    lastKnown_ = byteCount;
    if (listener) listener(lastKnown_);
  }

  std::vector<std::function<void()>> due_;
  bool reading_ = false;
  int64_t daemonByteCount_ = 0;
  std::optional<int64_t> lastKnown_;
};

// The body of one case of a switch, through its break.
std::string CaseBody(const std::string& body, const std::string& label) {
  const size_t at = body.find(label);
  if (at == std::string::npos) return std::string();
  return body.substr(at, body.find("break;", at) - at);
}

UR_TEST(ToldValue_AnEventDrawnFromWhatWasToldAsksNothing) {
  SharingRemote remote;
  ToldValue<std::optional<int64_t>> told;
  std::optional<int64_t> drawn;
  const uint64_t bind = told.Bind();
  remote.listener = [&](std::optional<int64_t> byteCount) {
    told.Tell(bind, byteCount);
    drawn = told.LastOr([&] { return remote.Get(); });
  };
  // ten reports, with time for a thousand round trips after each
  for (int report = 1; report <= 10; ++report) {
    remote.Report();
    for (int step = 0; step < 1000 && remote.Step(); ++step) {
    }
    UR_EXPECT_TRUE(drawn == std::optional<int64_t>(report));
  }
  UR_EXPECT_EQ(0, remote.readCount);

  // what the handlers did: one report keeps the two going for as long as the
  // device shares
  SharingRemote asked;
  asked.listener = [&](std::optional<int64_t>) { drawn = asked.Get(); };
  asked.Report();
  for (int step = 0; step < 1000 && asked.Step(); ++step) {
  }
  UR_EXPECT_EQ(1000, asked.readCount);
}

UR_TEST(ToldValue_TheFirstReadingIsTheGetters) {
  ToldValue<std::optional<int64_t>> told;
  int reads = 0;
  const auto read = [&]() -> std::optional<int64_t> {
    ++reads;
    return 7;
  };
  // the listeners tell nothing on registration
  const uint64_t bind = told.Bind();
  UR_EXPECT_TRUE(!told.Last().has_value());
  UR_EXPECT_TRUE(told.LastOr(read) == std::optional<int64_t>(7));
  UR_EXPECT_EQ(1, reads);
  // a listener can tell "none", which is an answer
  told.Tell(bind, std::nullopt);
  UR_EXPECT_TRUE(told.Last().has_value());
  UR_EXPECT_TRUE(told.LastOr(read) == std::nullopt);
  UR_EXPECT_EQ(1, reads);
}

UR_TEST(ToldValue_ADroppedListenerLeavesNothing) {
  ToldValue<std::optional<int64_t>> told;
  const uint64_t first = told.Bind();
  told.Tell(first, 1);
  told.Drop();
  UR_EXPECT_TRUE(!told.Last().has_value());
  // a call still running as its listener was dropped
  told.Tell(first, 2);
  UR_EXPECT_TRUE(!told.Last().has_value());
  // the next device's listener, and a straggler of the first one
  const uint64_t second = told.Bind();
  told.Tell(second, 3);
  told.Tell(first, 4);
  UR_EXPECT_TRUE(*told.Last() == std::optional<int64_t>(3));
}

// The handlers of the four status events draw what was told, on both pages.
UR_TEST(ToldValueWiring_TheStatusEventsAskTheDeviceNothing) {
  const std::string connect =
      FunctionBody(ReadCode("ConnectPage.cpp"), "void ConnectPage::OnHostEvent(DrawerEvent event)");
  const std::string earnings = FunctionBody(ReadCode("EarningsPage.cpp"),
                                            "void EarningsPage::OnHostEvent(DrawerEvent event)");
  const struct {
    const std::string& events;
    const char* label;
    const char* told;
    const char* asks;
  } cases[] = {
      {connect, "case DrawerEvent::DnsStatus:", "host_.ToldDnsResolverStatus()",
       "host_.GetDnsResolverStatus()"},
      {connect, "case DrawerEvent::ExtenderStatus:", "host_.ToldExtenderStatus()",
       "host_.GetExtenderStatus()"},
      {connect, "case DrawerEvent::ExtenderProvideStatus:", "host_.ToldExtenderProvideStatus()",
       "host_.GetExtenderProvideStatus()"},
      {connect, "case DrawerEvent::ProvideShareStatus:", "host_.ToldProvideShareStatus()",
       "host_.GetProvideShareStatus()"},
      {earnings, "case DrawerEvent::ExtenderProvideStatus:",
       "host_.ToldProviderExtenderProvideStatus()", "host_.ProviderExtenderProvideStatus()"},
  };
  for (const auto& c : cases) {
    const std::string body = CaseBody(c.events, c.label);
    UR_EXPECT_TRUE_MSG(c.label, Contains(body, c.told));
    UR_EXPECT_FALSE(Contains(body, c.asks));
  }
  // nor does the open DNS sheet, which the page hands the status
  const std::string sheet = FunctionBody(ReadCode("DnsSheet.cpp"), "void DnsSheet::RefreshStatus(");
  UR_EXPECT_FALSE(sheet.empty());
  UR_EXPECT_FALSE(Contains(sheet, "host_."));
}

// Each listener keeps what it was told before it raises its event, under its
// own number, and the presentation's close drops all four.
UR_TEST(ToldValueWiring_TheListenersKeepWhatTheyWereTold) {
  const std::string host = ReadCode("SdkHost.cpp");
  const std::string drawer = FunctionBody(host, "void SdkHost::SubscribeDrawer()");
  const std::string close = FunctionBody(host, "void SdkHost::ClosePresentationLocked()");
  const struct {
    const char* listener;
    const char* told;
    const char* event;
  } cases[] = {
      {"addDnsResolverStatusChangeListener(", "toldDnsStatus_", "DrawerEvent::DnsStatus"},
      {"addExtenderStatusChangeListener(", "toldExtenderStatus_", "DrawerEvent::ExtenderStatus"},
      {"addExtenderProvideStatusChangeListener(", "toldExtenderProvideStatus_",
       "DrawerEvent::ExtenderProvideStatus"},
      {"addProvideShareStatusChangeListener(", "toldProvideShareStatus_",
       "DrawerEvent::ProvideShareStatus"},
  };
  for (const auto& c : cases) {
    const size_t bind = drawer.find(std::string(c.told) + ".Bind();");
    const size_t listener = drawer.find(c.listener);
    const size_t tell = drawer.find(std::string(c.told) + ".Tell(", listener);
    const size_t emit = drawer.find(std::string("EmitDrawerEvent(") + c.event + ");", listener);
    UR_EXPECT_TRUE_MSG(c.listener, bind < listener && listener < tell && tell < emit &&
                                       emit != std::string::npos);
    UR_EXPECT_TRUE_MSG(c.told, Contains(close, std::string(c.told) + ".Drop();"));
  }
}

}  // namespace
