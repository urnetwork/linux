#!/usr/bin/env bash
# Deterministic regression for what the packages carry for Burner, Bot and
# Storage (packaging/lib/common.sh stage_ur_unlock and stage_app_helpers).
#
# The app runs them in its own process, so no package carries `ur` (owner
# decisions 1226 and 1227). The daemon's packages carry ur-unlock, the helper
# behind the system's unlock prompt; install.sh must put it and its four files
# where the system bus, systemd and polkit read them, in both of its layouts,
# and take them away again. The AppImage and the Flatpak get ur-engine and
# go-apps as they were given. A build without them says so, and is refused
# where the release asks for them.
#
# The staging tree and the binaries are made here: ELF headers of the wanted
# machine and nothing more. Nothing on the host is touched: install.sh and
# uninstall.sh run with --prefix.
set -euo pipefail
umask 077

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
run_dir="$(mktemp -d "${TMPDIR:-/tmp}/urnetwork-app-helpers.test.XXXXXX")"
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

mode() { stat -c '%a' "$1" 2>/dev/null || stat -f '%Lp' "$1"; }

# modes <folder>: "<mode> <path>" of every file in it
modes() { (cd "$1" && find . -type f | LC_ALL=C sort | while read -r file; do echo "$(mode "$file") $file"; done); }

staging="$run_dir/staging"
elf "$staging/usr/lib/urnetwork/urnetworkd" amd64
elf "$staging/usr/lib/urnetwork/libURnetworkSdk.so" amd64
mkdir -p "$staging/usr/share/urnetwork/icons" "$staging/usr/share/locale/de/LC_MESSAGES"
echo '{}' >"$staging/usr/share/urnetwork/world-110m.json"
echo png >"$staging/usr/share/urnetwork/icons/urnetwork-tray-idle.png"
echo mo >"$staging/usr/share/locale/de/LC_MESSAGES/urnetwork.mo"

unlock="$run_dir/unlock"
elf "$unlock/ur-unlock" amd64
echo '<policyconfig/>' >"$unlock/network.ur.unlock.policy"
echo '<busconfig/>' >"$unlock/network.ur.Unlock1.conf"
echo 'Exec=/usr/lib/urnetwork/ur-unlock' >"$unlock/network.ur.Unlock1.service"
echo 'ExecStart=/usr/lib/urnetwork/ur-unlock' >"$unlock/ur-unlock.service"

# build <name> <env...>: the install tarball of the staging tree into $run_dir/<name>
build() {
    local name="$1"; shift
    env -u UR_UNLOCK_DIR -u UR_REQUIRE_UNLOCK -u UR_HELPER_DIR -u UR_REQUIRE_HELPERS -u UR_SIGN_KEY "$@" \
        STAGING_DIR="$staging" ARCH=amd64 VERSION=0.0.0-1 OUT_DIR="$run_dir/$name" \
        bash "$here/make-install-tarball.sh" >"$run_dir/$name.log" 2>&1
}

# --- the unlock helper, in the install tarball ---------------------------------

# a ur in the staging tree is not the package's to carry
elf "$staging/usr/lib/urnetwork/ur" amd64
elf "$staging/usr/lib/urnetwork/ur-engine" amd64
if build with UR_UNLOCK_DIR="$unlock" UR_REQUIRE_UNLOCK=true; then
    mkdir "$run_dir/with/x"
    # -p: the modes as packaged, whatever the umask
    tar xpzf "$run_dir/with/urnetwork-daemon-0.0.0-1-amd64.install.tar.gz" -C "$run_dir/with/x"
    top="$run_dir/with/x/urnetwork-daemon"
    [ "$(modes "$top/payload" | grep -i unlock)" = "644 ./lib/systemd/system/ur-unlock.service
755 ./usr/lib/urnetwork/ur-unlock
644 ./usr/share/dbus-1/system-services/network.ur.Unlock1.service
644 ./usr/share/dbus-1/system.d/network.ur.Unlock1.conf
644 ./usr/share/polkit-1/actions/network.ur.unlock.policy" ] || fail "the unlock helper's files: $(modes "$top/payload")"
    [ -z "$(find "$run_dir/with/x" \( -name ur -o -name ur-engine -o -name go-apps -o -name ur-go-tool \))" ] ||
        fail "the install tarball carries what only the app's own package may, or ur itself"

    for layout in standard immutable; do
        case "$layout" in
            standard) lib=usr/lib/urnetwork share=usr/share policy=usr/share/dbus-1/system.d ;;
            immutable) lib=usr/local/lib/urnetwork share=usr/local/share policy=etc/dbus-1/system.d ;;
        esac
        root="$run_dir/root-$layout"
        mkdir "$root"
        if ! bash "$top/install.sh" --prefix "$root" --layout "$layout" --force --yes >"$run_dir/install-$layout.log" 2>&1; then
            fail "install.sh, $layout layout: $(tail -3 "$run_dir/install-$layout.log")"
            continue
        fi
        [ "$(mode "$root/$lib/ur-unlock")" = 755 ] || fail "install.sh, $layout layout, put no runnable ur-unlock in $lib"
        # the bus reads no policy in /usr/local/share, and without one it lets nobody own the name
        [ "$(mode "$root/$policy/network.ur.Unlock1.conf")" = 644 ] || fail "install.sh, $layout layout, put no policy in $policy"
        [ "$(mode "$root/$share/polkit-1/actions/network.ur.unlock.policy")" = 644 ] || fail "install.sh, $layout layout, put no action file in $share"
        unit="$(find "$root" -name ur-unlock.service)"
        case "$layout:${unit#"$root"}" in
            standard:/lib/systemd/system/ur-unlock.service|standard:/usr/lib/systemd/system/ur-unlock.service|immutable:/etc/systemd/system/ur-unlock.service) ;;
            *) fail "install.sh, $layout layout, put the unit at ${unit:-no place}"; continue ;;
        esac
        for file in "$unit" "$root/$share/dbus-1/system-services/network.ur.Unlock1.service"; do
            grep -q "=/$lib/ur-unlock\$" "$file" || fail "$layout layout: $file starts something else: $(cat "$file")"
        done
        # the same again, over itself
        bash "$top/install.sh" --prefix "$root" --layout "$layout" --force --yes >"$run_dir/install-$layout.log" 2>&1 ||
            fail "install.sh over itself, $layout layout: $(tail -3 "$run_dir/install-$layout.log")"
        [ -f "$root/$policy/network.ur.Unlock1.conf" ] || fail "install.sh over itself, $layout layout, took the policy away"

        if ! bash "$root/$lib/uninstall.sh" --prefix "$root" --purge --yes >"$run_dir/uninstall-$layout.log" 2>&1; then
            fail "uninstall.sh, $layout layout: $(tail -3 "$run_dir/uninstall-$layout.log")"
        fi
        left="$(find "$root" -iname '*unlock*')"
        [ -z "$left" ] || fail "uninstall.sh, $layout layout, left $left"
    done

    # the immutable layout by the uninstaller's own list, where the manifest is gone
    root="$run_dir/root-own-list"
    mkdir "$root"
    bash "$top/install.sh" --prefix "$root" --layout immutable --force --yes >"$run_dir/install-own-list.log" 2>&1 ||
        fail "install.sh for the uninstaller's own list: $(tail -3 "$run_dir/install-own-list.log")"
    rm -f "$root/usr/local/lib/urnetwork/.install-manifest"
    bash "$root/usr/local/lib/urnetwork/uninstall.sh" --prefix "$root" --purge --yes >"$run_dir/uninstall-own-list.log" 2>&1 ||
        fail "uninstall.sh by its own list: $(tail -3 "$run_dir/uninstall-own-list.log")"
    left="$(find "$root" -iname '*unlock*')"
    [ -z "$left" ] || fail "uninstall.sh by its own list left $left"
else
    fail "a build with ur-unlock: $(tail -3 "$run_dir/with.log")"
fi

if build without; then
    grep -q 'no ur-unlock' "$run_dir/without.log" || fail "a package without ur-unlock did not say so"
else
    fail "a build without ur-unlock, where none is required: $(tail -3 "$run_dir/without.log")"
fi
! build required UR_REQUIRE_UNLOCK=true || fail "a package without ur-unlock passed where one is required"

cp -R "$unlock" "$run_dir/half"
rm "$run_dir/half/network.ur.unlock.policy"
! build half-unlock UR_UNLOCK_DIR="$run_dir/half" || fail "a package without the unlock prompt's policy passed"
cp -R "$unlock" "$run_dir/other-arch"
elf "$run_dir/other-arch/ur-unlock" arm64
! build arch UR_UNLOCK_DIR="$run_dir/other-arch" || fail "an arm64 ur-unlock passed in an amd64 package"

# --- ur-engine and go-apps, in the AppImage and the Flatpak ---------------------

helpers="$run_dir/helpers"
elf "$helpers/ur-engine" amd64
elf "$helpers/liblitert-lm.so" amd64
mkdir -p "$helpers/go-apps/lib/net"
for name in manifest.json go-tool.wasm LICENSE lib/fmt.a lib/net/http.a; do
    echo "$name" >"$helpers/go-apps/$name"
done
chmod 0700 "$helpers/go-apps/go-tool.wasm"

# stage <folder> <env...>
stage() {
    local folder="$1"; shift
    env -u UR_HELPER_DIR -u UR_REQUIRE_HELPERS "$@" \
        bash -c 'set -euo pipefail; source "$1/lib/common.sh"; stage_app_helpers "$2" amd64' _ "$here" "$folder" >"$run_dir/stage.log" 2>&1
}
stage "$run_dir/app" UR_HELPER_DIR="$helpers" UR_REQUIRE_HELPERS=true || fail "stage_app_helpers: $(tail -3 "$run_dir/stage.log")"
diff -r "$helpers" "$run_dir/app" >/dev/null || fail "the app's helpers are not the ones given"
[ "$(modes "$run_dir/app")" = "644 ./go-apps/LICENSE
644 ./go-apps/go-tool.wasm
644 ./go-apps/lib/fmt.a
644 ./go-apps/lib/net/http.a
644 ./go-apps/manifest.json
644 ./liblitert-lm.so
755 ./ur-engine" ] || fail "the app's helpers' modes: $(modes "$run_dir/app")"
[ "$(mode "$run_dir/app/go-apps/lib")" = 755 ] || fail "go-apps' folders are closed to others"

stage "$run_dir/none" || fail "an app without helpers, where none are required: $(tail -3 "$run_dir/stage.log")"
grep -q 'no ur-engine' "$run_dir/stage.log" || fail "an app without helpers did not say so"
[ ! -e "$run_dir/none" ] || fail "an app without helpers has a folder for them"
! stage "$run_dir/refused" UR_REQUIRE_HELPERS=true || fail "an app without helpers passed where they are required"
for missing in ur-engine liblitert-lm.so go-apps/manifest.json go-apps/go-tool.wasm go-apps/LICENSE go-apps/lib; do
    rm -rf "$run_dir/less"
    cp -R "$helpers" "$run_dir/less"
    rm -r "${run_dir:?}/less/$missing"
    ! stage "$run_dir/refused" UR_HELPER_DIR="$run_dir/less" || fail "helpers without $missing passed"
done
rm -rf "$run_dir/less"
cp -R "$helpers" "$run_dir/less"
ln -s /etc/hostname "$run_dir/less/go-apps/lib/os.a"
! stage "$run_dir/refused" UR_HELPER_DIR="$run_dir/less" || fail "go-apps with a link passed"
rm "$run_dir/less/go-apps/lib/os.a"
elf "$run_dir/less/ur-engine" arm64
! stage "$run_dir/refused" UR_HELPER_DIR="$run_dir/less" || fail "an arm64 ur-engine passed in an amd64 package"
elf "$run_dir/less/ur-engine" amd64
elf "$run_dir/less/liblitert-lm.so" arm64
! stage "$run_dir/refused" UR_HELPER_DIR="$run_dir/less" || fail "an arm64 library passed in an amd64 package"

if [ "$failures" -ne 0 ]; then
    echo "$failures failure(s)" >&2
    exit 1
fi
echo "ok"
