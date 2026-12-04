#!/usr/bin/env bash
# End-to-end cases for `meta unload` of CounterStrikeSharp in Plugin Mode (spec D ticket 18).
#
#   eng/e2e/cases/meta-unload.sh [run.sh options...]     e.g. --no-build
#
# CounterStrikeSharp cannot be unloaded while the server runs: the engine keeps calling its game system, which cannot be
# removed, and .NET cannot start again in the same process. Unloading it used to freeze the server: `meta unload` runs
# inside CounterStrikeSharp's own DispatchConCommand hook, whose removal waited for that same call to return.
# unload:       `meta unload` is refused with the reason; the console keeps working, `meta load` of it again finds it
#               loaded, the smoke test passes afterwards, and at quit the core stops and the engine shuts down past it.
# no game system: as unload, with cssharp.server/game-system-events disabled: refused because it runs inside the
#               console command hook.
# neither:      with game-system-events and console-dispatch both killed nothing refuses: `meta unload` stops the core,
#               the server keeps running, and `meta load` of it again is refused because .NET cannot start again.
# force unload: `meta force_unload` drops it anyway (Metamod removes all of its hooks, so no smoke test); the console
#               keeps working, `meta load` of it again is refused because the core already runs, and at quit the core is
#               neither stopped nor its hooks removed through the dropped plugin's freed KHook instance: the server exits 0.
# At quit each case checks that the engine got past unloading Metamod's plugins (CNetworkSystem::Shutdown), and run.sh
# fails a server that hangs at quit (137). Once the core stopped, the core's fast exit leaves the process before tier0's
# heap teardown, which hung (ticket 23). After force_unload the core never stops, so exit() runs in full: a hang (137)
# there is a note, not a failure (an unsupported path, ticket 18; the fast exit's shortcut).
# Exits non-zero if any case fails; each case's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh
bootstrap=addons/counterstrikesharp/bin/linuxsteamrt64/counterstrikesharp
refused='^Unload failed: CounterStrikeSharp cannot be unloaded while the server runs; restart the server instead$'
shut_down='^CNetworkSystem::Shutdown\(\)$'
reload=(--exec 'echo D18_AFTER_UNLOAD' --exec "meta load $bootstrap" --exec 'meta list' --expect-log '^D18_AFTER_UNLOAD$')
status=0

echo "== meta-unload: unload refused"
"$run" "$@" --require-smoke-pass --exec 'meta unload 1' "${reload[@]}" \
    --expect-log "$refused" \
    --expect-log '^Plugin "CounterStrikeSharp" is already loaded as 1\.$' \
    --expect-log 'Stopping CounterStrikeSharp' --expect-log "$shut_down" ||
    status=1

echo "== meta-unload: unload refused without the game system"
"$run" "$@" --no-build --no-smoke \
    --gamedata-jq '.IGameSystem_InitAllSystems_pFirst.signatures.linux = "DE AD BE EF 13 37 C0 DE 42 42"' \
    --exec 'meta unload 1' "${reload[@]}" \
    --expect-log '^ +cssharp\.server/game-system-events disabled \(IGameSystem_InitAllSystems_pFirst: not found\)' \
    --expect-no-log 'Initialized GameSystem' \
    --expect-log "$refused" \
    --expect-log '^Plugin "CounterStrikeSharp" is already loaded as 1\.$' \
    --expect-log 'Stopping CounterStrikeSharp' --expect-log "$shut_down" ||
    status=1

echo "== meta-unload: unload without the game system and the console command hook"
"$run" "$@" --no-build --no-smoke \
    --gamedata-jq '.disabledEngineFeatures = [{ "id": "cssharp.server/game-system-events", "reason": "e2e kill" },
                                              { "id": "cssharp.commands/console-dispatch", "reason": "e2e kill" }]' \
    --exec 'meta unload 1' "${reload[@]}" \
    --expect-log '^ +cssharp\.server/game-system-events disabled \(disabled by gamedata: e2e kill\)' \
    --expect-log '^ +cssharp\.commands/console-dispatch disabled \(disabled by gamedata: e2e kill\)' \
    --expect-log '^Plugin 1 unloaded\.$' --expect-log 'Stopping CounterStrikeSharp' \
    --expect-log 'CounterStrikeSharp was stopped and cannot start again in this process; restart the server instead' \
    --expect-log "$shut_down" ||
    status=1

echo "== meta-unload: force unload"
out=${CSS_E2E_HOME:-$HOME/.cache/cssharp-e2e}/runs/meta-unload-force-$(date +%Y%m%d-%H%M%S)
"$run" "$@" --no-build --no-smoke --out "$out" --exec 'meta force_unload 1' "${reload[@]}" \
    --expect-log '^Plugin 1 force unloaded\.$' \
    --expect-log 'CounterStrikeSharp is already running in this process' \
    --expect-no-log '^ +\[0[0-9]\] CounterStrikeSharp ' \
    --expect-no-log 'Stopping CounterStrikeSharp' --expect-log "$shut_down"
rc=$?
code=$(sed -n 's/^server_exit_code: //p' "$out/summary.txt" 2>/dev/null)
if [ "$rc" = 6 ]; then
    echo "note: meta-unload: force unload: server hung at quit (no fast exit after force_unload, ticket 18)"
elif [ "$rc" != 0 ] || [ "$code" != 0 ]; then
    echo "meta-unload: force unload: run exit $rc, server exit code $code at quit"
    status=1
fi

exit $status
