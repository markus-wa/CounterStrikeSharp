#!/usr/bin/env bash
# End-to-end cases for the layouts read from the schema (Layout Checks).
#
#   eng/e2e/cases/layouts.sh [run.sh options...]     e.g. --no-build
#
# derived:         the smoke suite's LayoutTests pass: every Layout Binding equals the constant it replaced, entity
#                  lookups find the pawn, its services point back at it, and a weapon's VData passes the RTTI probe.
# field missing:   libserver.so's schema names m_pComponentGraphController differently: CPlayerPawnComponent::m_pPawn
#                  fails with layout mismatch, only cssharp.player/services-pawn is disabled, and the server stays up.
# crash:           the same with FailMode crash: the startup report, then a fatal error naming the Engine Feature and
#                  its Layout Binding, and the server exits with code 1 before any plugin loads.
# Exits non-zero if any case fails; each case's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh

layouts_passed='jq -e "[.tests[] | select(.name | startswith(\"NativeTestsPlugin.LayoutTests.\"))] | length == 11 and all(.outcome == \"passed\")" "$E2E_RESULTS"'
rename_field='game/csgo/bin/linuxsteamrt64/libserver.so:m_pComponentGraphController:m_pComponentGraphControllex'
pawn_disabled='^ +cssharp\.player/services-pawn disabled \(CPlayerPawnComponent::m_pPawn: layout mismatch\)'

status=0

echo "== layouts: derived from the schema"
"$run" "$@" \
    --check "$layouts_passed" ||
    status=1

echo "== layouts: a schema field missing disables only its Engine Feature"
"$run" "$@" --no-build --no-smoke \
    --server-patch "$rename_field" \
    --expect-log 'Bindings for build [^:]+: 1 of [0-9]+ failed: CPlayerPawnComponent::m_pPawn \(layout mismatch\)' \
    --expect-log 'Engine Features for build [^:]+: [0-9]+ of [0-9]+ available, 1 disabled:' \
    --expect-log "$pawn_disabled" ||
    status=1

echo "== layouts: FailMode crash with a layout Binding failed"
out=$(mktemp -d)
"$run" "$@" --no-build --out "$out" --no-css-ready \
    --server-patch "$rename_field" \
    --core-jq '.FailMode = "crash"' \
    --expect-log 'FailMode is crash and 1 of [0-9]+ core Engine Features is disabled on build [^,]+, stopping the server:' \
    --expect-log "$pawn_disabled" \
    --expect-no-log 'Finished loading plugin|Host activate: Loading' \
    --check 'awk "/Engine Features for build/ && !r { r = NR } /FailMode is crash and 1 of/ && !f { f = NR } END { exit !(r && f && r < f) }" server-console.log'
rc=$?
if [ "$rc" != 2 ] || ! grep -q '^server_exit_code: 1$' "$out/summary.txt"; then
    echo "layouts: expected a boot failure with server exit code 1 (run.sh exit $rc)"; status=1
fi

exit $status
