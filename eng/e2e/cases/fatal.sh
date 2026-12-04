#!/usr/bin/env bash
# End-to-end cases for the loader-level failures that stay fatal (ADR-0002): CounterStrikeSharp refuses to load,
# Metamod reports why, and the game server itself keeps running without it.
#
#   eng/e2e/cases/fatal.sh [run.sh options...]     e.g. --no-build
#
# dotnet:   the CounterStrikeSharp API assembly is removed, so .NET fails to start. Used to log an error and keep a
#           half-loaded CounterStrikeSharp (native hooks, no plugins); now Load fails and undoes what it registered.
# gamedata: gamedata.json is not valid JSON.
# Each case also quits with exit code 0: the core stays loaded after the failed start, so its static destructors run at
# exit (ticket 27: a double release there segfaulted, 139).
# Exits non-zero if any case fails; each case's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh
runs=${CSS_E2E_HOME:-$HOME/.cache/cssharp-e2e}/runs

status=0

# The run with output dir $1 quit with exit code 0.
quit_ok() {
    local code
    code=$(sed -n 's/^server_exit_code: //p' "$1/summary.txt" 2>/dev/null)
    [ "$code" = 0 ] || { echo "fatal: server exit code ${code:-unknown} at quit ($1)"; status=1; }
}

echo "== fatal: .NET fails to start"
out=$runs/fatal-dotnet-$(date +%Y%m%d-%H%M%S)
"$run" "$@" --no-css-ready --out "$out" \
    --remove-installed api/CounterStrikeSharp.API.dll \
    --expect-log 'Failed to initialize \.NET runtime, CounterStrikeSharp will not load' \
    --expect-log '\[META\] Failed to load plugin .*counterstrikesharp.*Failed to initialize \.NET runtime' \
    --expect-no-log 'CounterStrikeSharp\.API Loaded Successfully|Initialized GameSystem' ||
    status=1
quit_ok "$out"

broken=$(mktemp --suffix=.json)
trap 'rm -f "$broken"' EXIT
printf '{ "Host_Say": { "signatures": ' >"$broken"

echo "== fatal: gamedata unparseable"
out=$runs/fatal-gamedata-$(date +%Y%m%d-%H%M%S)
"$run" "$@" --no-build --no-css-ready --out "$out" \
    --gamedata "$broken" \
    --expect-log "Could not read '.*gamedata\.json'\. Error: Failed to parse gamedata file" \
    --expect-log '\[META\] Failed to load plugin .*counterstrikesharp' \
    --expect-no-log 'Bindings for build|Loading \.NET runtime' ||
    status=1
quit_ok "$out"

exit $status
