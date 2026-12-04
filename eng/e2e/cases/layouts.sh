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
# self-tests:      every Layout self-test passes: schema system, ConVarData and KeyValues3 at load, the entity ones and
#                  CGlobalVars once the game runs (the startup report lists those as pending).
# self-test fails: CSSHARP_FAIL_SELF_TEST fails the VData self-test after it ran: only cssharp.entity/vdata is disabled,
#                  late, and the server stays up.
# late crash:      the same with FailMode crash: the startup report (all available), then the failed self-test (map
#                  load spawns the first entity with VData), then the fatal error, and the server exits with code 1.
# lookup fails:    CSSHARP_FAIL_SELF_TEST fails the entity identity self-test: only cssharp.entity/lookup is disabled,
#                  late; the smoke suite runs against it (entity natives throw the typed message, a hook that reads
#                  entities warns once and skips, so do managed listeners and game event handlers with entity
#                  arguments, without an error per call) and the server stays up.
# lookup crash:    the same with FailMode crash: the fatal error after the failed self-test, server exit code 1.
# dump schema:     css_dump_schema writes every class and enum the server and global scopes bind, names the types they
#                  only declare (no binding to dump), and the server stays up.
# Exits non-zero if any case fails; each case's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh

layouts_passed='jq -e "[.tests[] | select(.name | startswith(\"NativeTestsPlugin.LayoutTests.\"))] | length == 13 and all(.outcome == \"passed\")" "$E2E_RESULTS"'
rename_field='game/csgo/bin/linuxsteamrt64/libserver.so:m_pComponentGraphController:m_pComponentGraphControllex'
pawn_disabled='^ +cssharp\.player/services-pawn disabled \(CPlayerPawnComponent::m_pPawn: layout mismatch\)'

vdata='CBaseEntity::m_nSubclassID.m_pVData'
vdata_disabled='cssharp\.entity/vdata disabled \(CBaseEntity::m_nSubclassID\.m_pVData: layout mismatch\)'
vdata_failed='Layout self-test failed: CBaseEntity::m_nSubclassID\.m_pVData \(forced by CSSHARP_FAIL_SELF_TEST'

identity='sizeof(CEntityIdentity)'
identity_failed='Layout self-test failed: sizeof\(CEntityIdentity\), CEntityIdentity::m_EHandle \(forced by CSSHARP_FAIL_SELF_TEST'
lookup_disabled='cssharp\.entity/lookup disabled \(sizeof\(CEntityIdentity\): layout mismatch\)'
natives_throw='jq -e "[.tests[] | select(.name == \"NativeTestsPlugin.LayoutTests.EntityNatives_ThrowOnlyWhileEntityLookupIsDisabled\")] | length == 1 and all(.outcome == \"passed\")" "$E2E_RESULTS"'
handlers_skip='jq -e "[.tests[] | select(.name == \"NativeTestsPlugin.LayoutTests.HandlersWithEntityArguments_SkipOnlyWhileEntityLookupIsDisabled\")] | length == 1 and all(.outcome == \"passed\")" "$E2E_RESULTS"'
skipped_once() { echo "[ \"\$(grep -cE \"$1 registered on $lookup_disabled; it will never fire\" server-console.log)\" = 1 ]"; }

status=0

echo "== layouts: derived from the schema"
"$run" "$@" \
    --check "$layouts_passed" ||
    status=1

echo "== layouts: every Layout self-test passes"
passed=()
for key in 'SchemaClassInfoData_t' 'ConVarData' 'KeyValues3' 'CGlobalVars' 'sizeof\(CEntityIdentity\), CEntityIdentity::m_EHandle' \
    'CPlayerPawnComponent::m_pPawn' 'CBaseEntity::m_nSubclassID\.m_pVData'; do
    passed+=(--expect-log "Layout self-test passed: $key \(")
done
"$run" "$@" --no-build --no-smoke "${passed[@]}" \
    --expect-log 'Bindings for build [^:]+: all [0-9]+ resolved(, [0-9]+ unverified)?, 7 pending self-test$' \
    --expect-log '^ +5 Layout Binding\(s\) pending their self-test, which runs once the game does: ' \
    --expect-no-log 'Layout self-test (failed|not run)' ||
    status=1

echo "== layouts: css_dump_schema writes the schema and the server stays up"
"$run" "$@" --no-build --no-smoke --exec css_dump_schema \
    --expect-log 'Schema dumped to .*/schema\.json: [0-9]{4,} classes, [0-9]{3,} enums; [0-9]+ declared without a binding, skipped: ' ||
    status=1

echo "== layouts: a failed Layout self-test disables only its Engine Feature, late"
CSSHARP_FAIL_SELF_TEST=$vdata "$run" "$@" --no-build --no-smoke \
    --expect-log 'Engine Features for build [^:]+: all [0-9]+ available' \
    --expect-log "$vdata_failed" \
    --expect-log "$vdata_disabled" \
    --check '[ "$(grep -cE "cssharp\.[a-z0-9./-]+ disabled \(" server-console.log)" = 1 ]' ||
    status=1

echo "== layouts: FailMode crash with a Layout self-test failed late"
out=$(mktemp -d)
CSSHARP_FAIL_SELF_TEST=$vdata "$run" "$@" --no-build --no-css-ready --out "$out" \
    --core-jq '.FailMode = "crash"' \
    --expect-log "$vdata_disabled" \
    --expect-log 'FailMode is crash and 1 of [0-9]+ core Engine Features is disabled on build [^,]+, stopping the server:' \
    --check 'awk "/Engine Features for build .*: all [0-9]+ available/ && !r { r = NR } /Layout self-test failed/ && !t { t = NR } /FailMode is crash and 1 of/ && !f { f = NR } END { exit !(r && t && f && r < t && t < f) }" server-console.log'
rc=$?
if [ "$rc" != 2 ] || ! grep -q '^server_exit_code: 1$' "$out/summary.txt"; then
    echo "layouts: expected the server to exit with code 1 (run.sh exit $rc)"; status=1
fi

echo "== layouts: a failed entity identity self-test disables only entity lookups: natives throw, hooks skip once"
CSSHARP_FAIL_SELF_TEST=$identity "$run" "$@" --no-build \
    --expect-log 'Engine Features for build [^:]+: all [0-9]+ available' \
    --expect-log "$identity_failed" \
    --expect-log "$lookup_disabled" \
    --check '[ "$(grep -E "cssharp\.[a-z0-9./-]+ disabled \(" server-console.log | grep -vc " registered on ")" = 1 ]' \
    --check '[ "$(grep -cE "Engine Feature cssharp\.entity/lookup is disabled \(sizeof\(CEntityIdentity\): layout mismatch\), skipping player button events" server-console.log)" = 1 ]' \
    --check "$natives_throw" \
    --check "$handlers_skip" \
    --check "$(skipped_once 'OnEntityCreated listener')" \
    --check "$(skipped_once 'player_footstep event handler')" \
    --expect-no-log 'Error invoking callback' ||
    status=1

echo "== layouts: FailMode crash with the entity identity self-test failed"
out=$(mktemp -d)
CSSHARP_FAIL_SELF_TEST=$identity "$run" "$@" --no-build --no-css-ready --out "$out" \
    --core-jq '.FailMode = "crash"' \
    --expect-log "$identity_failed" \
    --expect-log "$lookup_disabled" \
    --expect-log 'FailMode is crash and 1 of [0-9]+ core Engine Features is disabled on build [^,]+, stopping the server:'
rc=$?
if [ "$rc" != 2 ] || ! grep -q '^server_exit_code: 1$' "$out/summary.txt"; then
    echo "layouts: expected the server to exit with code 1 (run.sh exit $rc)"; status=1
fi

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
