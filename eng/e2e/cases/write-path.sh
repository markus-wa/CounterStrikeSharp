#!/usr/bin/env bash
# End-to-end: the engine's default write path is csgo/ in Plugin Mode, Proxy Mode without Metamod and Proxy Mode under
# Metamod (spec D, ticket 19). The first `Game` line of gameinfo.gi becomes the default write path; Metamod moves it
# back to csgo/ for its own line, the core does the same for the Proxy's (ResetOwnWritePath).
#
#   eng/e2e/cases/write-path.sh [run.sh options...]     e.g. --no-build
#
# Script: tv_record a SourceTV demo, changelevel (ends the demo), writeid (writes cfg/banned_user.cfg), path (lists the
# search paths), quit. The demo must land in csgo/, banned_user.cfg in csgo/cfg/, neither under csgo/addons/; once the
# core started the default write path is csgo/ and no search path is the Proxy's; the engine still changes level and
# shuts down (CNetworkSystem::Shutdown, not the exit code: in every mode quit sometimes hangs in tier0's heap teardown
# in exit() and is killed, 137, ticket 20). In Proxy Mode the core logs the reset write path, and at quit the Shutdown
# thunk stops the core.
# Exits non-zero if any mode fails; each mode's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh
csgo=${CSS_E2E_HOME:-$HOME/.cache/cssharp-e2e}/server/game/csgo
demo=write_path_probe
# Bash for --check, with proxy=1 in Proxy Mode: the `path` listing after the core started (its loader status line) and
# before write_path_listed has DEFAULT_WRITE_PATH csgo/ and no search path of the Proxy. The engine lists them once at
# boot too, before any reset: there a Proxy path must show up exactly in Proxy Mode, so the pattern fits the listing.
paths_check='awk -v proxy=%s '\''/Loader status: /{started=1} started && /^write_path_listed/{done=1}
/^[A-Z_]+ +"[^"]*\/addons\/counterstrikesharp\/proxy\//{if (!started) boot=1; else if (!done) found=1}
started && !done && /^DEFAULT_WRITE_PATH +"[^"]*\/csgo\/" *$/{csgo=1}
END{exit !(done && csgo && !found && boot == proxy)}'\'' server-console.log'

status=0
build=()
for mode in plugin proxy proxy-metamod; do
    echo "== write-path: --gameinfo $mode"
    proxy=() is_proxy=0
    [ "$mode" = plugin ] || is_proxy=1 proxy=(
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
        --check "$(printf "$paths_check" $is_proxy)" ||
        status=1
    build=(--no-build)
done

exit $status
