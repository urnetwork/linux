// The location override's daemon calls never run on the main loop. The window
// builds the override at launch, and its writer's calls (Available, Clear,
// Write) go to urnetworkd over the control socket, so a daemon that accepts
// the socket and does not answer held the window for the control client's
// receive timeout, 30 s, or 150 s for a clear under polkit.
//
// Here the writer's calls hold until the test answers them: a daemon that
// does not answer. The test thread is the main loop, and a queue it drains
// stands in for PostToMain. Barriers order every step; the hold's bound only
// ends a broken run, in which the launch itself sits in a held call.
//
// The real state machine needs glib, so this is its own binary
// (location-override-tests), apart from the dependency-free unit binary.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <stdlib.h>
#include <unistd.h>

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "LocationOverride.hpp"

namespace {

using urnw::GeoClueLocationOverride;
using urnw::GeoClueWriter;
using urnw::LocationOverrideStatus;

// ends a broken run only: a held call nobody answers gives up after this
constexpr auto kHoldBound = std::chrono::seconds(5);

// One writer call as the writer saw it.
struct HeldCall {
  std::string name;
  std::thread::id thread;
  bool answered = false;
  bool gaveUp = false;  // nobody answered within kHoldBound
};

// The calls of one writer, shared with the test, which outlives the writer.
class Gate {
 public:
  // Blocks the calling thread until Answer gives this call its result.
  bool Hold(const char* name) {
    std::unique_lock<std::mutex> lock(mutex_);
    const size_t index = calls_.size();
    calls_.push_back(HeldCall{name, std::this_thread::get_id()});
    changed_.notify_all();
    if (!changed_.wait_for(lock, kHoldBound, [&] { return answers_.size() > index; })) {
      calls_[index].gaveUp = true;
      return false;
    }
    calls_[index].answered = true;
    return answers_[index];
  }

  // The next call in order gets `result`.
  void Answer(bool result) {
    std::scoped_lock lock(mutex_);
    answers_.push_back(result);
    changed_.notify_all();
  }

  // False when fewer than `count` calls began within kHoldBound.
  bool WaitForCalls(size_t count) {
    std::unique_lock<std::mutex> lock(mutex_);
    return changed_.wait_for(lock, kHoldBound, [&] { return calls_.size() >= count; });
  }

  std::vector<HeldCall> Calls() {
    std::scoped_lock lock(mutex_);
    return calls_;
  }

 private:
  std::mutex mutex_;
  std::condition_variable changed_;
  std::vector<HeldCall> calls_;
  std::vector<bool> answers_;  // by call index
};

class HeldWriter : public GeoClueWriter {
 public:
  explicit HeldWriter(std::shared_ptr<Gate> gate) : gate_(std::move(gate)) {}
  bool Available() override { return gate_->Hold("available"); }
  bool Write(double, double, double) override { return gate_->Hold("write"); }
  bool Clear() override { return gate_->Hold("clear"); }

 private:
  std::shared_ptr<Gate> gate_;
};

// PostToMain's stand-in: what the worker posts waits here for the test thread.
class MainQueue {
 public:
  std::function<void(std::function<void()>)> Post() {
    return [this](std::function<void()> fn) {
      std::scoped_lock lock(mutex_);
      posted_.push_back(std::move(fn));
      changed_.notify_all();
    };
  }

  // False when nothing was posted within kHoldBound.
  bool WaitForPost() {
    std::unique_lock<std::mutex> lock(mutex_);
    return changed_.wait_for(lock, kHoldBound, [&] { return !posted_.empty(); });
  }

  // Runs the oldest post, once there is one.
  bool RunNext() {
    std::function<void()> fn;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      if (!changed_.wait_for(lock, kHoldBound, [&] { return !posted_.empty(); })) return false;
      fn = std::move(posted_.front());
      posted_.pop_front();
    }
    fn();
    return true;
  }

  void RunAll() {
    for (;;) {
      std::function<void()> fn;
      {
        std::scoped_lock lock(mutex_);
        if (posted_.empty()) return;
        fn = std::move(posted_.front());
        posted_.pop_front();
      }
      fn();
    }
  }

 private:
  std::mutex mutex_;
  std::condition_variable changed_;
  std::deque<std::function<void()>> posted_;
};

// A config dir of the test's own, removed at exit. glib reads XDG_CONFIG_HOME
// once, so it is set before the first override is built.
struct ConfigDir {
  std::string dir;
  ConfigDir() {
    std::string dirTemplate =
        (std::filesystem::temp_directory_path() / "urnetwork-location-override-XXXXXX").string();
    if (mkdtemp(dirTemplate.data()) != nullptr) dir = dirTemplate;
    setenv("XDG_CONFIG_HOME", dir.c_str(), 1);
  }
  ~ConfigDir() {
    std::error_code ignored;
    if (!dir.empty()) std::filesystem::remove_all(dir, ignored);
  }
};

// The override's settings file.
std::string SettingsFile() {
  static const ConfigDir config;
  return config.dir + "/urnetwork/location-override.conf";
}

// What a previous run left: the toggle, and whether its override is in place.
void WriteSettings(bool enabled, bool written) {
  const std::filesystem::path path(SettingsFile());
  std::filesystem::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::trunc);
  out << "[override]\nenabled=" << (enabled ? "true" : "false")
      << "\nwritten=" << (written ? "true" : "false") << "\norphaned=false\n";
}

std::string ReadSettings() {
  std::ifstream in(SettingsFile());
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

// The window's launch: the override built with the writer the gate holds.
std::unique_ptr<GeoClueLocationOverride> Launch(const std::shared_ptr<Gate>& gate,
                                                MainQueue& main) {
  return std::make_unique<GeoClueLocationOverride>(std::make_unique<HeldWriter>(gate),
                                                   main.Post());
}

bool Failed() { return !urnw::testing::CurrentFailures().empty(); }

}  // namespace

// A previous run's override is in place and the daemon does not answer. The
// launch returns while the probe is held, the probe and the cleanup's clear
// run on the worker one after the other, and each result lands on the main
// loop.
UR_TEST(LocationOverrideLaunch_TheLaunchDoesNotWaitOnTheDaemon) {
  WriteSettings(/*enabled=*/false, /*written=*/true);
  auto gate = std::make_shared<Gate>();
  MainQueue main;
  const std::thread::id mainThread = std::this_thread::get_id();

  std::unique_ptr<GeoClueLocationOverride> locationOverride = Launch(gate, main);
  // by the time the launch returned, no call had ended: none was answered yet,
  // so one that ended had waited out its hold
  for (const HeldCall& call : gate->Calls()) {
    UR_EXPECT_TRUE_MSG(call.name + " ended inside the launch", !call.gaveUp && !call.answered);
    UR_EXPECT_TRUE_MSG(call.name + " ran on the main loop", call.thread != mainThread);
  }
  // a launch that waited has nothing more to show
  if (Failed()) return;

  UR_EXPECT_TRUE(gate->WaitForCalls(1));
  // one call out at a time: the cleanup waits for the probe
  std::vector<HeldCall> calls = gate->Calls();
  UR_EXPECT_EQ(1u, calls.size());
  UR_EXPECT_TRUE(calls.at(0).name == "available");
  UR_EXPECT_TRUE(calls.at(0).thread != mainThread);
  UR_EXPECT_FALSE(locationOverride->State().writerAvailable);

  gate->Answer(true);
  UR_EXPECT_TRUE(main.RunNext());
  UR_EXPECT_TRUE(locationOverride->State().writerAvailable);

  UR_EXPECT_TRUE(gate->WaitForCalls(2));
  calls = gate->Calls();
  UR_EXPECT_EQ(2u, calls.size());
  UR_EXPECT_TRUE(calls.at(1).name == "clear");
  UR_EXPECT_TRUE(calls.at(1).thread != mainThread);
  // the marker stands until the clear lands
  UR_EXPECT_TRUE(ReadSettings().find("written=true") != std::string::npos);

  gate->Answer(true);
  UR_EXPECT_TRUE(main.RunNext());
  UR_EXPECT_TRUE(ReadSettings().find("written=false") != std::string::npos);
  UR_EXPECT_TRUE(locationOverride->State().status == LocationOverrideStatus::Disabled);
  UR_EXPECT_EQ(2u, gate->Calls().size());
}

// The window goes while a result is on its way to the main loop: the result
// lands on nothing.
UR_TEST(LocationOverrideLaunch_AResultAfterTheOverrideIsGoneIsDropped) {
  WriteSettings(/*enabled=*/false, /*written=*/false);
  auto gate = std::make_shared<Gate>();
  MainQueue main;

  std::unique_ptr<GeoClueLocationOverride> locationOverride = Launch(gate, main);
  int changes = 0;
  locationOverride->on_state_changed = [&changes] { ++changes; };
  UR_EXPECT_TRUE(gate->WaitForCalls(1));
  if (Failed()) return;
  gate->Answer(true);
  UR_EXPECT_TRUE(main.WaitForPost());
  if (Failed()) return;

  locationOverride.reset();
  main.RunAll();
  UR_EXPECT_EQ(0, changes);
  UR_EXPECT_EQ(1u, gate->Calls().size());
}

// Turning the toggle off clears a written override on the worker too: the
// switch's handler returns while the clear is held.
UR_TEST(LocationOverrideToggle_TurningItOffClearsOffTheMainLoop) {
  // the toggle survived a run whose override could not be cleared at launch
  WriteSettings(/*enabled=*/true, /*written=*/true);
  auto gate = std::make_shared<Gate>();
  MainQueue main;
  const std::thread::id mainThread = std::this_thread::get_id();

  std::unique_ptr<GeoClueLocationOverride> locationOverride = Launch(gate, main);
  UR_EXPECT_TRUE(gate->WaitForCalls(1));
  if (Failed()) return;
  gate->Answer(true);  // the probe
  UR_EXPECT_TRUE(main.RunNext());
  UR_EXPECT_TRUE(gate->WaitForCalls(2));
  if (Failed()) return;
  gate->Answer(false);  // the cleanup's clear fails; with the toggle on, the marker stays
  UR_EXPECT_TRUE(main.RunNext());
  UR_EXPECT_TRUE(ReadSettings().find("written=true") != std::string::npos);
  UR_EXPECT_FALSE(locationOverride->State().status == LocationOverrideStatus::Orphaned);

  locationOverride->SetEnabled(false);
  // the toggle's clear was asked for, and the switch's handler returned first
  UR_EXPECT_TRUE(gate->WaitForCalls(3));
  std::vector<HeldCall> calls = gate->Calls();
  UR_EXPECT_EQ(3u, calls.size());
  if (Failed()) return;
  UR_EXPECT_TRUE(calls.at(2).name == "clear");
  UR_EXPECT_TRUE(calls.at(2).thread != mainThread);
  UR_EXPECT_FALSE(calls.at(2).answered || calls.at(2).gaveUp);

  gate->Answer(true);
  UR_EXPECT_TRUE(main.RunNext());
  UR_EXPECT_TRUE(ReadSettings().find("written=false") != std::string::npos);
  UR_EXPECT_TRUE(locationOverride->State().status == LocationOverrideStatus::Disabled);
}
