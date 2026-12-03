#!/usr/bin/env bash
# End-to-end cases for Proxy Mode without Metamod (spec D, ticket 05): gameinfo.gi lists only
# `Game csgo/addons/counterstrikesharp` above `Game csgo`, no Metamod is installed, and CounterStrikeSharp's Proxy
# (bin/linuxsteamrt64/libserver.so) is the game DLL.
#
#   eng/e2e/cases/proxy-mode.sh [run.sh options...]     e.g. --no-build
#
# boot:          the server boots, the core starts on the own host, the native test plugin loads and its smoke test
#                command runs (timers need GameFrame ticks); at quit the Shutdown thunk stops the core.
# core missing:  fails open: one line says why, the server runs on without CounterStrikeSharp.
# wrong ABI:     a core of another ABI version (a stub) fails open the same way.
# Exits non-zero if any case fails; each case's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh

status=0
fail_open='\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp is not loaded, the server runs without it: '

echo "== proxy-mode: boot without Metamod"
"$run" "$@" --gameinfo proxy \
    --expect-log '\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp core started \(ABI version [0-9]+\)' \
    --expect-log '\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp core stopped' \
    --expect-no-log "$fail_open|\[META\]" \
    --check 'jq -e ".total > 0" "$E2E_RESULTS" >/dev/null' ||
    status=1

echo "== proxy-mode: core missing"
"$run" "$@" --no-build --gameinfo proxy --no-css-ready \
    --remove-installed bin/linuxsteamrt64/counterstrikesharp_core.so \
    --expect-log "${fail_open}could not load the core: .*counterstrikesharp_core\.so" \
    --expect-no-log 'core started|Loading \.NET runtime' ||
    status=1

stub_dir=$(mktemp -d)
trap 'rm -rf "$stub_dir"' EXIT
# A core whose entry reports another ABI version and refuses this Proxy's (core/host.h CoreEntryFn).
printf '%s\n' '__attribute__((visibility("default"))) void* CounterStrikeSharpCore(int host, int* core) { *core = 999; return 0; }' \
    >"$stub_dir/core.c"
cc -shared -fPIC -o "$stub_dir/counterstrikesharp_core.so" "$stub_dir/core.c" || exit 1

echo "== proxy-mode: core of another ABI version"
"$run" "$@" --no-build --gameinfo proxy --no-css-ready \
    --install "$stub_dir/counterstrikesharp_core.so:bin/linuxsteamrt64/counterstrikesharp_core.so" \
    --expect-log "${fail_open}the CounterStrikeSharp core has ABI version 999, this binary needs [0-9]+" \
    --expect-no-log 'core started|Loading \.NET runtime' ||
    status=1

exit $status
