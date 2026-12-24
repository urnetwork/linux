#!/usr/bin/env bash
# Deterministic regression for the app's own `ur` in the daemon packages
# (packaging/lib/common.sh stage_ur; sidecar DESIGN.md 18.4).
#
# The packages must carry ur and ur-engine beside urnetworkd, runnable, for the
# arch being packaged, and install.sh must put them there in both of its
# layouts and take them away again. A build without them says so, and is
# refused where the release asks for them.
#
# The staging tree and the binaries are made here: ELF headers of the wanted
# machine and nothing more. Nothing on the host is touched: install.sh and
# uninstall.sh run with --prefix.
set -euo pipefail
umask 077

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
run_dir="$(mktemp -d "${TMPDIR:-/tmp}/urnetwork-app-ur.test.XXXXXX")"
trap 'rm -rf "$run_dir"' EXIT

failures=0
fail() {
    echo "FAIL: $*" >&2
    failures=$((failures + 1))
}

# elf <file> <amd64|arm64>
elf() {
    mkdir -p "$(dirname "$1")"
    case "$2" in
        amd64) printf '\177ELF\2\1\1\0\0\0\0\0\0\0\0\0\2\0\076\0fixture' >"$1" ;;
        arm64) printf '\177ELF\2\1\1\0\0\0\0\0\0\0\0\0\2\0\267\0fixture' >"$1" ;;
    esac
}

staging="$run_dir/staging"
elf "$staging/usr/lib/urnetwork/urnetworkd" amd64
elf "$staging/usr/lib/urnetwork/libURnetworkSdk.so" amd64
mkdir -p "$staging/usr/share/urnetwork/icons" "$staging/usr/share/locale/de/LC_MESSAGES"
echo '{}' >"$staging/usr/share/urnetwork/world-110m.json"
echo png >"$staging/usr/share/urnetwork/icons/urnetwork-tray-idle.png"
echo mo >"$staging/usr/share/locale/de/LC_MESSAGES/urnetwork.mo"

ur_bin="$run_dir/ur-bin"
elf "$ur_bin/ur" amd64
elf "$ur_bin/ur-engine" amd64

# build <name> <env...>: the install tarball of the staging tree into $run_dir/<name>
build() {
    local name="$1"; shift
    env -u UR_BIN_DIR -u UR_REQUIRE_UR -u UR_SIGN_KEY "$@" \
        STAGING_DIR="$staging" ARCH=amd64 VERSION=0.0.0-1 OUT_DIR="$run_dir/$name" \
        bash "$here/make-install-tarball.sh" >"$run_dir/$name.log" 2>&1
}

mode() { stat -c '%a' "$1" 2>/dev/null || stat -f '%Lp' "$1"; }

# --- with ur ----------------------------------------------------------------

if build with UR_BIN_DIR="$ur_bin" UR_REQUIRE_UR=true; then
    mkdir "$run_dir/with/x"
    # -p: the modes as packaged, whatever the umask
    tar xpzf "$run_dir/with/urnetwork-daemon-0.0.0-1-amd64.install.tar.gz" -C "$run_dir/with/x"
    top="$run_dir/with/x/urnetwork-daemon"
    for name in ur ur-engine; do
        file="$top/payload/usr/lib/urnetwork/$name"
        cmp -s "$file" "$ur_bin/$name" || fail "the payload's $name is not the one given"
        [ "$(mode "$file")" = 755 ] || fail "the payload's $name is mode $(mode "$file"), not 755"
    done
    [ ! -e "$top/payload/usr/bin/ur" ] || fail "the package puts ur on PATH, which is the ur package's"

    for layout in standard immutable; do
        case "$layout" in standard) lib=usr/lib/urnetwork ;; immutable) lib=usr/local/lib/urnetwork ;; esac
        root="$run_dir/root-$layout"
        mkdir "$root"
        if ! bash "$top/install.sh" --prefix "$root" --layout "$layout" --force --yes >"$run_dir/install-$layout.log" 2>&1; then
            fail "install.sh, $layout layout: $(tail -3 "$run_dir/install-$layout.log")"
            continue
        fi
        for name in ur ur-engine; do
            [ -x "$root/$lib/$name" ] || fail "install.sh, $layout layout, put no runnable $name in $lib"
        done
        if ! bash "$root/$lib/uninstall.sh" --prefix "$root" --purge --yes >"$run_dir/uninstall-$layout.log" 2>&1; then
            fail "uninstall.sh, $layout layout: $(tail -3 "$run_dir/uninstall-$layout.log")"
        fi
        for name in ur ur-engine; do
            [ ! -e "$root/$lib/$name" ] || fail "uninstall.sh, $layout layout, left $name"
        done
    done
else
    fail "a build with ur: $(tail -3 "$run_dir/with.log")"
fi

# --- the unlock helper, in the packages ----------------------------------------

unlock="$ur_bin/ur-unlock"
elf "$unlock/ur-unlock" amd64
for name in network.ur.unlock.policy network.ur.Unlock1.conf network.ur.Unlock1.service ur-unlock.service; do
    echo "$name" >"$unlock/$name"
done
stage_unlock() { # <root>
    UR_BIN_DIR="$ur_bin" bash -c 'source "$1/lib/common.sh"; stage_ur_unlock "$2" lib/systemd/system' _ "$here" "$1" >"$run_dir/unlock.log" 2>&1
}
root="$run_dir/unlock-root"
mkdir "$root"
stage_unlock "$root" || fail "stage_ur_unlock: $(tail -3 "$run_dir/unlock.log")"
listing="$(cd "$root" && find . -type f | LC_ALL=C sort | while read -r file; do echo "$(mode "$file") $file"; done)"
[ "$listing" = "644 ./lib/systemd/system/ur-unlock.service
755 ./usr/lib/urnetwork/ur-unlock
644 ./usr/share/dbus-1/system-services/network.ur.Unlock1.service
644 ./usr/share/dbus-1/system.d/network.ur.Unlock1.conf
644 ./usr/share/polkit-1/actions/network.ur.unlock.policy" ] || fail "the unlock helper's files: $listing"
rm "$unlock/network.ur.unlock.policy"
! stage_unlock "$run_dir/unlock-half" || fail "a package without the unlock prompt's policy passed"
# not in the tarball, whose files an install by hand cannot promise are the bus's
[ -z "$(find "$run_dir/with/x" -name '*nlock*')" ] || fail "the tarball carries the unlock helper"

# --- what is refused ----------------------------------------------------------

if build without; then
    grep -q 'no ur' "$run_dir/without.log" || fail "a package without ur did not say so"
else
    fail "a build without ur, where none is required: $(tail -3 "$run_dir/without.log")"
fi
! build required UR_REQUIRE_UR=true || fail "a package without ur passed where one is required"

mkdir "$run_dir/filled"
cp "$ur_bin/ur" "$ur_bin/ur-engine" "$run_dir/filled/"
printf '.ur-app-world' >>"$run_dir/filled/ur"
! build world UR_BIN_DIR="$run_dir/filled" || fail "a package with the filled ur of the apps' tests passed"
grep -q 'never shipped' "$run_dir/world.log" || fail "the filled ur was refused for something else: $(tail -3 "$run_dir/world.log")"

mkdir "$run_dir/no-engine"
cp "$ur_bin/ur" "$run_dir/no-engine/ur"
! build half UR_BIN_DIR="$run_dir/no-engine" || fail "a package without ur-engine passed"

elf "$run_dir/other-arch/ur" arm64
elf "$run_dir/other-arch/ur-engine" amd64
! build arch UR_BIN_DIR="$run_dir/other-arch" || fail "an arm64 ur passed in an amd64 package"

if [ "$failures" -ne 0 ]; then
    echo "$failures failure(s)" >&2
    exit 1
fi
echo "ok"
