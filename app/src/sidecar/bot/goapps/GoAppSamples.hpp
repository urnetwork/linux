// Go apps as the sdk's controllers would give them, for the previews and the tests of T13
// and T73 to T77. Nothing in them is anyone's. Compiled into a developer's build alone.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#ifdef UR_DEVELOPER_SHELL

#include <cstdint>
#include <string>
#include <vector>

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

// Four of them, or `count` by what they do.
urnet::SidecarGoAppsSnapshot GoAppsOf(int count = 4);

// One that runs on this device, with an address, two permissions and what it did.
urnet::SidecarGoAppSnapshot GoAppRunningOf();
// One that asks for a folder, by three answers, and to publish an address.
urnet::SidecarGoAppSnapshot GoAppAskingOf();
// One that runs on a second device too, and is it still needed there?
urnet::SidecarGoAppSnapshot GoAppOnTwoOf();
// Three errors, or a hundred and forty in three files.
urnet::SidecarGoAppSnapshot GoAppFaultyOf(int errors = 3);
urnet::SidecarGoAppSnapshot GoAppBuildingOf();
// Its compiler gets ready after an update of the app, and nobody builds.
urnet::SidecarGoAppSnapshot GoAppPreparingOf();
// This app came without the compiler. With a file, another device built it.
urnet::SidecarGoAppSnapshot GoAppNoToolsOf(bool built);
// After a rebuild, before it runs (T74).
urnet::SidecarGoAppSnapshot GoAppReviewOf();
// Where else to keep it running (T77).
urnet::SidecarGoAppSnapshot GoAppPlacesOf();

// What it printed, `count` lines of it. `device` is whose log it is, "" for this one's.
urnet::SidecarGoAppLogSnapshot GoAppLogOfLines(int count = 4, const std::string& device = {});

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
