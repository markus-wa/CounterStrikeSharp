#!/usr/bin/env bash
# End-to-end: the engine's default write path is csgo/ in Plugin Mode, Proxy Mode without Metamod and Proxy Mode under
# Metamod (spec D, ticket 19). The first `Game` line of gameinfo.gi becomes the default write path; Metamod moves it
# back to csgo/ for its own line, the core does the same for the Proxy's (ResetOwnWritePath).
#
#   eng/e2e/cases/write-path.sh [run.sh options...]     e.g. --no-build
#
# Script: tv_record a SourceTV demo, changelevel (ends the demo), writeid (writes cfg/banned_user.cfg), quit. The demo
# must land in csgo/, banned_user.cfg in csgo/cfg/, neither under csgo/addons/; in Proxy Mode the core logs the reset
# write path, and at quit the Shutdown thunk stops the core.
# Exits non-zero if any mode fails; each mode's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh
csgo=${CSS_E2E_HOME:-$HOME/.cache/cssharp-e2e}/server/game/csgo
demo=write_path_probe

status=0
build=()
for mode in plugin proxy proxy-metamod; do
    echo "== write-path: --gameinfo $mode"
    proxy=()
    [ "$mode" = plugin ] || proxy=(--expect-log '\[CounterStrikeSharp\] Proxy Mode: default write path: /.*/csgo/?$'
        --expect-log '\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp core stopped')
    "$run" "$@" "${build[@]}" --gameinfo "$mode" --no-smoke --server-arg +tv_enable --server-arg 1 \
        --exec "tv_record $demo" --wait-log 'Recording SourceTV' \
        --exec 'changelevel de_inferno' --wait-log 'Host activate: Changelevel \(de_inferno\)' \
        --exec 'writeid' --wait-log 'Writing cfg/banned_user\.cfg' \
        "${proxy[@]}" \
        --expect-log "Completed SourceTV demo \"$demo\.dem\"" \
        --expect-no-log "Couldn't open cfg/banned_user\.cfg" \
        --check "[ '$csgo/$demo.dem' -nt .start ] && [ '$csgo/cfg/banned_user.cfg' -nt .start ]" \
        --check "! find '$csgo/addons' -newer .start \\( -name '$demo.dem' -o -name banned_user.cfg \\) | grep ." ||
        status=1
    build=(--no-build)
done

exit $status
