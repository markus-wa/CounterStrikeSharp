#!/usr/bin/env bash
# End-to-end parity of the level lifecycle (spec D, ticket 07): the same script gives plugins the same sequence of level
# events in Plugin Mode, Proxy Mode without Metamod and Proxy Mode under Metamod. In Proxy Mode the own host drives level
# start/end from the game loop mode, where Metamod's provider takes them in Plugin Mode.
#
#   eng/e2e/cases/level-lifecycle.sh [run.sh options...]     e.g. --no-build
#
# Script: boot de_dust2, changelevel de_inferno, hibernate (sv_hibernate_when_empty 1 on the empty server), wake up
# (sv_hibernate_when_empty 0 and a bot), changelevel de_mirage, quit. LevelLifecycleTestPlugin prints one
# `[LevelLifecycle]` line per event; each mode's sequence must be the expected one below. The engine may report the same
# hibernation state twice in a row (it did in both modes alike), so repeats of a hibernation event are dropped first.
# Exits non-zero if any mode fails; each mode's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh
plugin=managed/CounterStrikeSharp.Tests.LevelLifecycle/LevelLifecycleTestPlugin.csproj

expected='OnMetamodAllPluginsLoaded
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
    actual=$(sed -n 's/^\[LevelLifecycle\] //p' "$out/server-console.log" | awk '!(/^OnServerHibernationUpdate/ && $0 == last) { print } { last = $0 }')
    if [ "$actual" != "$expected" ]; then
        echo "level-lifecycle: --gameinfo $mode: unexpected level event sequence:"
        diff <(echo "$expected") <(echo "$actual")
        status=1
    fi
done

exit $status
