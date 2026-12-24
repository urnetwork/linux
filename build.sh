#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
#
# Smoketest build for the linux app — regenerates the gettext catalogs from
# the localization store (../localizations/keys) like the pipeline does, checks
# the SDK's license list (../sdk/license.yml) for drift and the compiled copy
# of the SDK's local destinations (TunnelPolicy.hpp) against the SDK's list,
# then runs the same build the pipeline runs: build/all/build-linux.sh (cgo SDK .so
# cross-built natively via zig for both arches, then per arch two Docker
# images: the daemon .deb + install tarball on ubuntu 22.04, and the GUI
# AppImage on 24.04). See build/BUILD-PLATFORMS.md and linux/APPIMAGE.md.
#
# (Was snapcraft until the 2026-08-05 AppImage migration; nothing here builds
# a .snap any more.)
#
# Usage:
#   ./build.sh
#   ARCHES="arm64"              target arches (default "amd64 arm64" like the
#                               pipeline; arm64-only is much faster locally —
#                               amd64 runs under qemu emulation)
#   EXTERNAL_WARP_VERSION=<v>   version stamp (default 0.0.0-0 for local builds)
#   OUT_DIR=<dir>               artifact output (default <this repo>/out/smoketest;
#                               build-linux.sh clears stale artifacts there)
#   URNETWORK_ROOT=<dir>        sibling-repo root (default: parent of this repo)
#
# Artifacts per arch: urnetwork-daemon_<v>_<arch>.deb,
# urnetwork-daemon-<v>-<arch>.install.tar.gz, URnetwork-<v>-<arch>.AppImage
# (+ .zsync, + .sha256 sidecars).
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
root="${URNETWORK_ROOT:-$(dirname "$here")}"

echo "== sync localizations (store -> app/po/*.po)"
(cd "$root/localizations" &&
    { [ -d node_modules ] || npm ci --no-audit --no-fund; } &&
    npm run gen:linux)

# The Licenses screen (Settings > About > Licenses) shows the SDK's embedded
# license.yml. Fail before the expensive build when that list no longer matches
# the Go modules and vendored components the linux build ships — the fix is
# `go run ./licenses` in the sdk repo. Runs here, on the host, because this is
# where the sdk sibling exists; the build containers only ever receive the
# prebuilt SDK zip. Offline: -check compares names/versions, never fetches text.
echo "== license list drift check (sdk/license.yml, linux)"
go -C "$root/sdk" run ./licenses -check linux

# The daemon compiles in a copy of the SDK's local destinations and their
# complements (TunnelPolicy.hpp's route and ruleset tables). Fail before the
# build when a copy is not the SDK's list in the SDK's order; like the license
# check it runs on the host, where the sdk sibling is.
echo "== local routes copy check (TunnelPolicy.hpp vs the sdk's list)"
go -C "$root/sdk" run ./tools/localroutescopy linux "$here"

echo "== pipeline linux build (zig cgo cross + daemon/gui containers)"
SRC_HOME="$root" \
EXTERNAL_WARP_VERSION="${EXTERNAL_WARP_VERSION:-0.0.0-0}" \
ARCHES="${ARCHES:-amd64 arm64}" \
OUT_DIR="${OUT_DIR:-$here/out/smoketest}" \
    "$root/build/all/build-linux.sh"

echo "== linux build OK"
