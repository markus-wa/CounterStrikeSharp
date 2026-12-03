#!/usr/bin/env bash
# End-to-end cases for `meta unload` of CounterStrikeSharp in Plugin Mode (spec D ticket 18).
#
#   eng/e2e/cases/meta-unload.sh [run.sh options...]     e.g. --no-build
#
# CounterStrikeSharp cannot be unloaded while the server runs: the engine keeps calling its game system, which cannot be
# removed, and .NET cannot start again in the same process. Unloading it used to freeze the server: `meta unload` runs
# inside CounterStrikeSharp's own DispatchConCommand hook, whose removal waited for that same call to return.
# unload:       `meta unload` is refused with the reason; the console keeps working, `meta load` of it again finds it
#               loaded, the smoke test passes afterwards, and at quit the core stops and the server exits by itself.
# force unload: `meta force_unload` drops it anyway (Metamod removes all of its hooks, so no smoke test); the console
#               keeps working, `meta load` of it again is refused because the core already runs, and the server exits
#               by itself at quit.
# Exits non-zero if any case fails; each case's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh
bootstrap=addons/counterstrikesharp/bin/linuxsteamrt64/counterstrikesharp

status=0
# run.sh, failing the case also when the server needed SIGKILL at quit (exit code 137).
case_run() {
    local name=$1 log
    shift
    echo "== meta-unload: $name"
    log=$(mktemp)
    "$run" "$@" 2>&1 | tee "$log"
    if [ "${PIPESTATUS[0]}" != 0 ]; then
        echo "meta-unload: $name failed"; status=1
    elif grep -q '^server_exit_code: 137$' "$log"; then
        echo "meta-unload: $name failed: the server did not exit at quit (killed)"; status=1
    fi
    rm -f "$log"
}

case_run "unload refused" "$@" --require-smoke-pass \
    --exec 'meta unload 1' --exec 'echo D18_AFTER_UNLOAD' --exec "meta load $bootstrap" --exec 'meta list' \
    --expect-log '^Unload failed: CounterStrikeSharp cannot be unloaded while the server runs; restart the server instead$' \
    --expect-log '^D18_AFTER_UNLOAD$' \
    --expect-log '^Plugin "CounterStrikeSharp" is already loaded as 1\.$' \
    --expect-log 'Stopping CounterStrikeSharp'

case_run "force unload" "$@" --no-build --no-smoke \
    --exec 'meta force_unload 1' --exec 'echo D18_AFTER_UNLOAD' --exec "meta load $bootstrap" --exec 'meta list' \
    --expect-log '^Plugin 1 force unloaded\.$' \
    --expect-log '^D18_AFTER_UNLOAD$' \
    --expect-log 'CounterStrikeSharp is already running in this process' \
    --expect-no-log '^ +\[0[0-9]\] CounterStrikeSharp '

exit $status
