#!/usr/bin/env bash
# Deterministic regression: make-flatpak.sh installs the runtime and SDK the
# manifest names.
#
# flatpak-builder builds against the manifest's runtime-version and nothing
# else, and refuses when that SDK is not installed. The release pipeline passes
# a RUNTIME_VERSION of its own (build/all/linux/build-flatpak.sh), which must
# not decide what is installed: the manifest can be ahead of it.
#
# No network and nothing installed: flatpak and flatpak-builder are fakes on
# PATH, and the script runs from a copy of packaging/ in a scratch directory.
# The fake flatpak-builder refuses as the real one does, when the SDK its
# manifest names was never installed.
set -euo pipefail
umask 077

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

run_dir="$(mktemp -d "${TMPDIR:-/tmp}/urnetwork-flatpak-runtime.test.XXXXXX")"
trap 'rm -rf "$run_dir"' EXIT

failures=0
fail() {
    echo "FAIL: $*" >&2
    failures=$((failures + 1))
}

# ---- fakes -----------------------------------------------------------------

bin="$run_dir/bin"
mkdir -p "$bin"
log="$run_dir/log"

cat >"$bin/flatpak" <<'EOF'
#!/bin/sh
printf 'flatpak %s\n' "$*" >>"$FAKE_LOG"
EOF
# The manifest is the last argument.
cat >"$bin/flatpak-builder" <<'EOF'
#!/bin/sh
for manifest in "$@"; do :; done
version="$(sed -n 's/^runtime-version: *//p' "$manifest" | tr -d "'\" ")"
printf 'flatpak-builder %s\n' "$version" >>"$FAKE_LOG"
if ! grep -q "^flatpak install .* org.gnome.Sdk//$version\$" "$FAKE_LOG"; then
    echo "error: Failed to init: Unable to find sdk org.gnome.Sdk version $version" >&2
    exit 1
fi
EOF
chmod 0755 "$bin/flatpak" "$bin/flatpak-builder"

# ---- harness ---------------------------------------------------------------

committed="$here/flatpak/com.bringyour.network.yml"
version="$(sed -n "s/^runtime-version: '\([0-9][0-9.]*\)'\$/\1/p" "$committed")"
[ -n "$version" ] || { echo "FAIL: no runtime-version in $committed" >&2; exit 1; }

repo="$run_dir/repo"
mkdir -p "$repo/packaging/flatpak"
cp "$here/make-flatpak.sh" "$repo/packaging/make-flatpak.sh"
manifest="$repo/packaging/flatpak/com.bringyour.network.yml"

# make_flatpak [env...]: the script over $manifest, with only that environment
make_flatpak() {
    : >"$log"
    env -i PATH="$bin:/usr/bin:/bin" HOME="$run_dir" FAKE_LOG="$log" "$@" \
        bash "$repo/packaging/make-flatpak.sh" >"$run_dir/out" 2>&1
}

# expect_build <name> <runtime version> [env...]
expect_build() {
    local name="$1" expected="$2" rc=0
    shift 2
    make_flatpak "$@" || rc=$?
    [ "$rc" = 0 ] || fail "$name: make-flatpak.sh exited $rc: $(cat "$run_dir/out")"
    grep -q "^flatpak install .* org.gnome.Platform//$expected org.gnome.Sdk//$expected\$" "$log" ||
        fail "$name: did not install runtime and SDK $expected: $(cat "$log")"
    [ "$(grep -c '^flatpak install ' "$log")" = 1 ] ||
        fail "$name: more than one install: $(cat "$log")"
    grep -q "^flatpak-builder $expected\$" "$log" ||
        fail "$name: did not build against $expected: $(cat "$log")"
}

# ---- cases -----------------------------------------------------------------

# 1. The committed manifest, with no RUNTIME_VERSION.
cp "$committed" "$manifest"
expect_build default "$version" VERSION=

# 2. The pipeline's RUNTIME_VERSION behind the manifest, ahead of it, and the
#    same: the manifest's version is installed and built against.
expect_build behind "$version" RUNTIME_VERSION=1
expect_build ahead "$version" RUNTIME_VERSION=999
expect_build same "$version" RUNTIME_VERSION="$version"

# 3. However YAML quotes the version.
sed 's|^runtime-version:.*|runtime-version: "998"|' "$committed" >"$manifest"
expect_build double-quoted 998 RUNTIME_VERSION="$version"
sed 's|^runtime-version:.*|runtime-version: 998|' "$committed" >"$manifest"
expect_build unquoted 998 RUNTIME_VERSION="$version"

# 4. A manifest without one is refused before anything is installed.
sed '/^runtime-version:/d' "$committed" >"$manifest"
if make_flatpak RUNTIME_VERSION="$version"; then
    fail "a manifest without a runtime-version was built"
fi
[ ! -s "$log" ] || fail "a manifest without a runtime-version reached flatpak: $(cat "$log")"

if [ "$failures" -ne 0 ]; then
    echo "flatpak-runtime: $failures failure(s)" >&2
    exit 1
fi
echo "flatpak-runtime: OK"
