#!/usr/bin/env bash
# Deterministic regression: make-flatpak.sh installs the runtime and SDK the
# manifest names.
#
# flatpak-builder builds against the manifest's runtime-version and nothing
# else, and refuses when that SDK is not installed. The release pipeline passes
# a RUNTIME_VERSION of its own (build/all/linux/build-flatpak.sh), which must
# not decide what is installed: the manifest can be ahead of it.
#
# It also gives the build ur-engine and go-apps (lib/common.sh
# stage_app_helpers), which the manifest's cleanup must leave whole, and leaves
# nothing of its own in the tree.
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
cp "$manifest" "$FAKE_LOG.manifest"
rm -rf "$FAKE_LOG.helpers"
if [ -d "$(dirname "$manifest")/.app-helpers" ]; then
    cp -pR "$(dirname "$manifest")/.app-helpers" "$FAKE_LOG.helpers"
fi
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
cp -R "$here/lib" "$repo/packaging/lib"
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

# 5. Without helpers the build is the committed manifest's, and the release
#    refuses that. With them the manifest gets their module, last.
cp "$committed" "$manifest"
expect_build no-helpers "$version" VERSION=
grep -q 'no ur-engine' "$run_dir/out" || fail "a Flatpak without its helpers did not say so"
cmp -s "$log.manifest" "$committed" || fail "a build without helpers changed the manifest"
! make_flatpak UR_REQUIRE_HELPERS=true || fail "a Flatpak without helpers passed where they are required"

helpers="$run_dir/helpers"
mkdir -p "$helpers/go-apps/lib/net"
case "$(uname -m)" in
    x86_64) arch=amd64; printf '\177ELF\2\1\1\0\0\0\0\0\0\0\0\0\2\0\076\0engine' >"$helpers/ur-engine" ;;
    *)      arch=arm64; printf '\177ELF\2\1\1\0\0\0\0\0\0\0\0\0\2\0\267\0engine' >"$helpers/ur-engine" ;;
esac
cp "$helpers/ur-engine" "$helpers/liblitert-lm.so"
for name in manifest.json go-tool.wasm LICENSE lib/fmt.a lib/net/http.a; do
    echo "$name" >"$helpers/go-apps/$name"
done
expect_build helpers "$version" VERSION=1.2.3-4 ARCH="$arch" UR_HELPER_DIR="$helpers" UR_REQUIRE_HELPERS=true
grep -qxF '      - -Dapp_version=1.2.3-4' "$log.manifest" || fail "the version is not stamped beside the helpers"
[ "$(grep -c '^  - name: ' "$log.manifest")" = "$(($(grep -c '^  - name: ' "$committed") + 1))" ] ||
    fail "the helpers did not get one module"
[ "$(grep '^  - name: ' "$log.manifest" | tail -n 1)" = '  - name: urnetwork-helpers' ] || fail "the helpers' module is not the last"
grep -qxF '        path: .app-helpers' "$log.manifest" || fail "the module does not name the helpers' folder"
diff -r "$helpers" "$log.helpers" >/dev/null || fail "the build got other helpers than the ones given"
[ -x "$log.helpers/ur-engine" ] || fail "ur-engine is not runnable"
if command -v python3 >/dev/null 2>&1 && python3 -c 'import yaml' 2>/dev/null; then
    # what flatpak-builder's cleanup would take from the helpers, by its rule: a pattern with a slash in front is a
    # path below /app, whose * stops at a slash, and any other is a file's name anywhere
    cat >"$run_dir/cleanup.py" <<'EOF'
import fnmatch, os, sys, yaml
manifest = yaml.safe_load(open(sys.argv[1]))
patterns = list(manifest.get("cleanup", []))
module = manifest["modules"][-1]
assert module["build-options"] == {"strip": False, "no-debuginfo": True}, module
patterns += module.get("cleanup", [])
for folder, _, names in os.walk(sys.argv[2]):
    for name in names:
        path = "/lib/urnetwork/" + os.path.relpath(os.path.join(folder, name), sys.argv[2])
        parts = path.split("/")
        for pattern in patterns:
            wanted = pattern.split("/")
            if pattern.startswith("/"):
                hit = len(wanted) <= len(parts) and all(fnmatch.fnmatchcase(p, w) for p, w in zip(parts, wanted))
            else:
                hit = fnmatch.fnmatchcase(name, pattern)
            if hit:
                print(path, pattern)
EOF
    taken="$(python3 "$run_dir/cleanup.py" "$log.manifest" "$log.helpers" 2>&1)" || fail "the stamped manifest does not read"
    [ -z "$taken" ] || fail "the manifest's cleanup takes from the helpers: $taken"
else
    echo "flatpak-runtime: no PyYAML here, so the cleanup was not checked" >&2
fi
[ -z "$(find "$repo/packaging/flatpak" -mindepth 1 ! -name com.bringyour.network.yml)" ] ||
    fail "the build left something beside the manifest: $(ls -A "$repo/packaging/flatpak")"

if [ "$failures" -ne 0 ]; then
    echo "flatpak-runtime: $failures failure(s)" >&2
    exit 1
fi
echo "flatpak-runtime: OK"
