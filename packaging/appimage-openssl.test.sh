#!/usr/bin/env bash
# Deterministic regression: the AppImage must carry libcrypto.so.3.
#
# The GUI's updater verifies the signed SHA256SUMS with OpenSSL 3's EVP
# (app/src/UpdateSignature.hpp, libcrypto in app/meson.build), and distros
# without OpenSSL 3 cannot start an AppImage that leaves it to the host.
# make-appimage.sh refuses to package unless check_appdir_openssl passes; this
# test drives that check against fake AppDirs and keeps the excludelist from
# ever matching the OpenSSL sonames.
set -euo pipefail
umask 077

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source-path=SCRIPTDIR
# shellcheck source=lib/common.sh
source "$here/lib/common.sh"

failures=0
fail() {
    echo "FAIL: $*" >&2
    failures=$((failures + 1))
}

run_dir="$(mktemp -d "${TMPDIR:-/tmp}/urnetwork-openssl.test.XXXXXX")"
trap 'rm -rf "$run_dir"' EXIT

# 1. AppDir without libcrypto.so.3: refused.
appdir="$run_dir/missing"
mkdir -p "$appdir/usr/lib"
if (check_appdir_openssl "$appdir" '') 2>/dev/null; then
    fail "an AppDir without usr/lib/libcrypto.so.3 passed"
fi

# 2. AppDir with libcrypto.so.3 and no libssl need: accepted.
appdir="$run_dir/ok"
mkdir -p "$appdir/usr/lib"
printf 'elf' >"$appdir/usr/lib/libcrypto.so.3"
if ! (check_appdir_openssl "$appdir" '') 2>/dev/null; then
    fail "an AppDir with usr/lib/libcrypto.so.3 was refused"
fi

# 3. An empty libcrypto.so.3 (a dangling copy) is not a library: refused.
appdir="$run_dir/empty"
mkdir -p "$appdir/usr/lib"
: >"$appdir/usr/lib/libcrypto.so.3"
if (check_appdir_openssl "$appdir" '') 2>/dev/null; then
    fail "an empty usr/lib/libcrypto.so.3 passed"
fi

# 4. A bundled object NEEDs libssl.so.3 but it is not bundled: refused.
appdir="$run_dir/needs-ssl"
mkdir -p "$appdir/usr/lib"
printf 'elf' >"$appdir/usr/lib/libcrypto.so.3"
if (check_appdir_openssl "$appdir" 'libssl.so.3') 2>/dev/null; then
    fail "a needed but unbundled libssl.so.3 passed"
fi
printf 'elf' >"$appdir/usr/lib/libssl.so.3"
if ! (check_appdir_openssl "$appdir" 'libssl.so.3') 2>/dev/null; then
    fail "a needed and bundled libssl.so.3 was refused"
fi

# 5. The excludelist never matches the OpenSSL sonames.
for soname in libcrypto.so.3 libssl.so.3; do
    while IFS= read -r pat; do
        case "$pat" in ''|\#*) continue ;; esac
        # shellcheck disable=SC2254  # glob match against the pattern is the point
        case "$soname" in $pat) fail "appimage/excludelist pattern '$pat' excludes $soname" ;; esac
    done <"$here/appimage/excludelist"
done

if [ "$failures" -ne 0 ]; then
    echo "$failures failure(s)" >&2
    exit 1
fi
echo "ok: appimage openssl bundling"
