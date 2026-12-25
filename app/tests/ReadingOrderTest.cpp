// The window and the tray say the newest connect status, also when an older
// reading arrives after it (ReadingOrder.hpp). Every report of the device
// reads the whole connection again, on its own thread, and nothing kept a
// reading that began before a change from arriving last: the window went back
// to connecting, or to connected, until the next report.
//
// The host here is SdkHost::PublishConnectReading in small: the status changes
// while a reading asks for it, the change's own reading arrives, and then the
// first one arrives with the old answer. SdkHost and the two pages need the
// SDK and gtkmm, so their use of it is read from the sources, with the comments
// blanked.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "ReadingOrder.hpp"
#include "WiringSource.hpp"

namespace {

namespace reading_order = urnw::reading_order;
using urnw::testing::wiring::Contains;
using urnw::testing::wiring::FunctionBody;
using urnw::testing::wiring::ReadCode;

struct Reading {
  uint64_t readSequence = 0;
  std::string status;
};

// A device whose status can change while it is asked, and the readings its
// reports make, in the order they reach the main loop.
class Host {
 public:
  explicit Host(std::string status) : status_(std::move(status)) {}

  // Runs once, inside the next question, before the old answer is given.
  std::function<void()> onAsk;
  std::vector<Reading> arrived;

  // The device changes, and its listener publishes a reading.
  void Change(std::string status) {
    status_ = std::move(status);
    Publish();
  }

  void Publish() { arrived.push_back(Read()); }

 private:
  Reading Read() {
    Reading reading;
    reading.readSequence = numbers_.Next();
    reading.status = Status();
    return reading;
  }

  std::string Status() {
    const std::string answer = status_;
    if (const auto ask = std::exchange(onAsk, nullptr)) ask();
    return answer;
  }

  std::string status_;
  reading_order::Numbers numbers_;
};

// The window: what it draws, and how often.
class Surface {
 public:
  void Apply(const Reading& reading) {
    if (!reading_order::Admit(held, reading)) return;
    if (reading.status == held.status) return;
    held = reading;
    ++drawn;
  }

  Reading held;
  int drawn = 0;
};

bool InOrder(const std::string& text, const std::vector<std::string>& needles) {
  size_t from = 0;
  for (const std::string& needle : needles) {
    const size_t at = text.find(needle, from);
    if (at == std::string::npos) return false;
    from = at + needle.size();
  }
  return true;
}

}  // namespace

UR_TEST(ReadingOrder_AnOlderReadingThatArrivesLastIsNotDrawn) {
  const std::pair<const char*, const char*> changes[] = {{"CONNECTING", "CONNECTED"},
                                                         {"CONNECTED", "DISCONNECTED"}};
  for (const auto& [before, after] : changes) {
    Host host(before);
    Surface window;
    host.onAsk = [&host, next = std::string(after)] { host.Change(next); };
    host.Publish();
    // the change's reading arrived first, and the one that began before it last
    UR_EXPECT_EQ(size_t{2}, host.arrived.size());
    UR_EXPECT_TRUE(host.arrived.front().status == after && host.arrived.back().status == before);
    for (const Reading& reading : host.arrived) window.Apply(reading);
    UR_EXPECT_TRUE_MSG(after, window.held.status == after);
    // the next change is drawn as before
    host.arrived.clear();
    host.Change("CONNECTING");
    window.Apply(host.arrived.front());
    UR_EXPECT_TRUE(window.held.status == "CONNECTING");
  }
}

// A newer reading that says the same draws nothing, and an older one that says
// something else is still older than it.
UR_TEST(ReadingOrder_AnUnchangedReadingCountsAsTheNewest) {
  Surface window;
  window.Apply(Reading{1, "CONNECTED"});
  window.Apply(Reading{3, "CONNECTED"});
  UR_EXPECT_EQ(1, window.drawn);
  window.Apply(Reading{2, "CONNECTING"});
  UR_EXPECT_TRUE(window.held.status == "CONNECTED");
}

// The reading a surface holds can be drawn again (a tap, a new balance), and
// the first reading is drawn whatever it says.
UR_TEST(ReadingOrder_TheHeldReadingCanBeDrawnAgain) {
  Reading held;
  UR_EXPECT_TRUE(reading_order::Admit(held, Reading{}));
  held = Reading{5, "CONNECTED"};
  UR_EXPECT_TRUE(reading_order::Admit(held, held));
  UR_EXPECT_FALSE(reading_order::Admit(held, Reading{4, "CONNECTED"}));
  UR_EXPECT_FALSE(reading_order::Admit(held, Reading{}));
  UR_EXPECT_EQ(uint64_t{5}, held.readSequence);
}

// The number is taken before the first read, and both surfaces draw by it. A
// render that was asked for with an older reading (the queue settled) draws the
// one the window holds.
UR_TEST(ReadingOrderWiring_TheWindowAndThePageDrawByTheNumber) {
  const std::string host = ReadCode("SdkHost.cpp");
  UR_EXPECT_TRUE(InOrder(FunctionBody(host, "ConnectReading SdkHost::ReadConnectFacts() {"),
                         {"ConnectReading r;", "r.readSequence = readNumbers_.Next();",
                          "device_.has_value()", "connectVc_->getConnectionStatus()"}));
  const std::string window = ReadCode("MainWindow.cpp");
  UR_EXPECT_TRUE(InOrder(
      FunctionBody(window, "void MainWindow::ApplyConnectReading(const ConnectReading& reading) {"),
      {"if (!reading_order::Admit(reading_, reading)) {",
       "if (!readingApplied_) ApplyConnectReading(reading_);", "return;",
       "if (reading == reading_ && readingApplied_) return;", "reading_ = reading;"}));
  UR_EXPECT_TRUE(InOrder(
      FunctionBody(ReadCode("ConnectPage.cpp"),
                   "void ConnectPage::ApplyConnectReading(const ConnectReading& reading) {"),
      {"if (!reading_order::Admit(reading_, reading)) return;",
       "if (reading == reading_ && renderedApplied_) return;", "reading_ = reading;"}));
}

// A signed-out window's reading is numbered too: with no number it would be
// older than every reading of the account that left, and never drawn.
UR_TEST(ReadingOrderWiring_TheSignedOutReadingIsNumbered) {
  UR_EXPECT_TRUE(InOrder(ReadCode("SdkHost.hpp"),
                         {"ConnectReading SignedOutReading() {",
                          "reading.readSequence = readNumbers_.Next();", "return reading;"}));
  UR_EXPECT_TRUE(
      Contains(ReadCode("MainWindow.cpp"), "ApplyConnectReading(host_.SignedOutReading());"));
  for (const char* source : {"MainWindow.cpp", "SdkHost.cpp", "ConnectPage.cpp"}) {
    UR_EXPECT_FALSE(Contains(ReadCode(source), "ConnectReading{}"));
  }
}
