#!/usr/bin/env bash
# End-to-end parity of the level lifecycle (spec D, ticket 07): the same script gives plugins the same sequence of level
# events in Plugin Mode, Proxy Mode without Metamod and Proxy Mode under Metamod. In Proxy Mode the own host drives level
# start/end from the game loop mode, where Metamod's provider takes them in Plugin Mode.
#
#   eng/e2e/cases/level-lifecycle.sh [run.sh options...]     e.g. --no-build
#
# Script: boot de_dust2, changelevel de_inferno, hibernate (sv_hibernate_when_empty 1 on the empty server), wake up
# (sv_hibernate_when_empty 0 and a bot), changelevel de_mirage, quit. LevelLifecycleTestPlugin prints one
# `[LevelLifecycle]` line per event; each mode's sequence must be exactly the expected one below. Hibernating while the
# map still loads makes the engine hibernate twice (in every mode alike), so the script waits for the map to be active.
# Exits non-zero if any mode fails; each mode's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh
plugin=managed/CounterStrikeSharp.Tests.LevelLifecycle/LevelLifecycleTestPlugin.csproj

expected='OnMetamodAllPluginsLoaded
OnAllPluginsLoaded
OnMapStart de_dust2
OnMapEnd
OnMapStart de_inferno
OnServerHibernationUpdate True
OnServerHibernationUpdate False
OnMapEnd
OnMapStart de_mirage
OnMapEnd'

status=0
build=()
for mode in plugin proxy proxy-metamod; do
    echo "== level-lifecycle: --gameinfo $mode"
    out=$(mktemp -d)
    "$run" "$@" "${build[@]}" --gameinfo "$mode" --out "$out" --no-smoke --plugin-project "$plugin" \
        --exec 'changelevel de_inferno' --wait-log 'Host activate: Changelevel \(de_inferno\)' \
        --exec 'sv_hibernate_when_empty 1' --wait-log '\[LevelLifecycle\] OnServerHibernationUpdate True' \
        --exec 'sv_hibernate_when_empty 0' --exec 'bot_add' --wait-log '\[LevelLifecycle\] OnServerHibernationUpdate False' \
        --exec 'changelevel de_mirage' --wait-log 'Host activate: Changelevel \(de_mirage\)' \
        --expect-log 'Finished loading plugin Level Lifecycle Test' ||
        status=1
    build=(--no-build)
    actual=$(sed -n 's/^\[LevelLifecycle\] //p' "$out/server-console.log")
    if [ "$actual" != "$expected" ]; then
        echo "level-lifecycle: --gameinfo $mode: unexpected level event sequence:"
        diff <(echo "$expected") <(echo "$actual")
        status=1
    fi
done

exit $status
