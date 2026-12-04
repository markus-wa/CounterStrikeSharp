#!/usr/bin/env bash
# End-to-end: the engine's default write path is csgo/ in Plugin Mode, Proxy Mode without Metamod and Proxy Mode under
# Metamod (spec D, ticket 19). The first `Game` line of gameinfo.gi becomes the default write path; Metamod moves it
# back to csgo/ for its own line, the core does the same for the Proxy's (ResetOwnWritePath).
#
#   eng/e2e/cases/write-path.sh [run.sh options...]     e.g. --no-build
#
# Script: tv_record a SourceTV demo, changelevel (ends the demo), writeid (writes cfg/banned_user.cfg), path (lists the
# search paths), quit. The demo must land in csgo/, banned_user.cfg in csgo/cfg/, neither under csgo/addons/; once the
# core started no search path is the Proxy's; the engine still changes level and shuts down (CNetworkSystem::Shutdown,
# not the exit code: quit sometimes ends in 137/139 in every mode). In Proxy Mode the core logs the reset write path, and
# at quit the Shutdown thunk stops the core.
# Exits non-zero if any mode fails; each mode's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh
csgo=${CSS_E2E_HOME:-$HOME/.cache/cssharp-e2e}/server/game/csgo
demo=write_path_probe
# Bash for --check: no search path listed after the core started (its loader status line) is the Proxy's. The engine
# lists them once at boot too, before the reset.
no_proxy_path='awk '\''/Loader status: /{started=1} started && /^[A-Z_]+ +".*\/addons\/counterstrikesharp\/proxy\//{found=1} END{exit found}'\'' server-console.log'

status=0
build=()
for mode in plugin proxy proxy-metamod; do
    echo "== write-path: --gameinfo $mode"
    proxy=()
    [ "$mode" = plugin ] || proxy=(
        --expect-log '\[CounterStrikeSharp\] Proxy Mode: default write path: /.*/csgo/ \([0-9]+ search paths of the Proxy removed\)$'
        --expect-log '\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp core stopped')
    "$run" "$@" "${build[@]}" --gameinfo "$mode" --no-smoke --server-arg +tv_enable --server-arg 1 \
        --exec "tv_record $demo" --wait-log 'Recording SourceTV' \
        --exec 'changelevel de_inferno' --wait-log 'Host activate: Changelevel \(de_inferno\)' \
        --exec 'writeid' --wait-log 'Writing cfg/banned_user\.cfg' \
        --exec 'path' --exec 'echo write_path_listed' --wait-log '^write_path_listed' \
        "${proxy[@]}" \
        --expect-log "Completed SourceTV demo \"$demo\.dem\"" \
        --expect-no-log "Couldn't open cfg/banned_user\.cfg" \
        --expect-log '^CNetworkSystem::Shutdown\(\)$' \
        --check "[ '$csgo/$demo.dem' -nt .start ] && [ '$csgo/cfg/banned_user.cfg' -nt .start ]" \
        --check "! find '$csgo/addons' -newer .start \\( -name '$demo.dem' -o -name banned_user.cfg \\) | grep ." \
        --check "$no_proxy_path" ||
        status=1
    build=(--no-build)
done

exit $status
