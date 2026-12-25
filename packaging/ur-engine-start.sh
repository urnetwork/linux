#!/usr/bin/env bash
# ur-engine-start.sh <AppImage | folder | flatpak:<app id>>
#
# Whether the ur-engine that a package carries starts where the app starts it:
# it has to confine itself (no network, no file but the model's) and answer,
# or it runs nothing and the app offers no model on this computer. A Flatpak's
# own sandbox stands around that, so it is asked in there.
#
# It needs no model and no network, writes in a temporary folder only, and
# installs nothing: an AppImage is unpacked, and the Flatpak is one that is
# installed already. Not a *.test.sh, since it needs a real build.
set -euo pipefail

[ $# = 1 ] || { sed -n '2,12s/^# \{0,1\}//p' "$0"; exit 2; }

# ask <ur-engine>: the app's own first request, with the app's environment for it
ask='
set -eu
work="$(mktemp -d)"; trap "rm -rf \"$work\"" EXIT
mkdir "$work/engine" "$work/models" "$work/state"
{ printf "%s\n" "{\"id\":1,\"method\":\"capabilities\",\"params\":{}}"; sleep 5; } |
    env -i UR_ENGINE_DIRECTORY="$work/engine" UR_ENGINE_MODEL_DIRECTORY="$work/models" \
        UR_ENGINE_DENIED_DIRECTORY="$work/state" timeout 30 "$1"
'

work="$(mktemp -d "${TMPDIR:-/tmp}/ur-engine-start.XXXXXX")"
trap 'rm -rf "$work"' EXIT

case "$1" in
    flatpak:*)
        run=(flatpak run --command=sh "${1#flatpak:}" -c "$ask" sh /app/lib/urnetwork/ur-engine) ;;
    *)
        dir="$1"
        if [ -f "$1" ]; then
            image="$(readlink -f "$1")"
            (cd "$work" && "$image" --appimage-extract 'usr/lib/urnetwork/*' >/dev/null)
            dir="$work/squashfs-root/usr/lib/urnetwork"
        fi
        [ -x "$dir/ur-engine" ] || { echo "FAIL: no ur-engine in $1" >&2; exit 1; }
        run=(sh -c "$ask" sh "$(readlink -f "$dir")/ur-engine") ;;
esac

if "${run[@]}" >"$work/answer" 2>"$work/error" && grep -q '^{"id":1,"result":' "$work/answer"; then
    echo "ok: ur-engine starts confined and answers: $1"
else
    echo "FAIL: ur-engine does not answer: $1" >&2
    head -n 5 "$work/error" "$work/answer" >&2
    exit 1
fi
