#!/usr/bin/env bash
# End-to-end cases for the tier0 shim's fallback and refusal paths, with exports hidden by CSSHARP_TIER0_HIDE
# (core/tier0_shim.h's debug switch) as if Valve had removed them.
#
#   eng/e2e/cases/tier0.sh [run.sh options...]     e.g. --no-build
#
# fallback: CommandLine hidden: the startup report's tier0 block names its own fallback, and the smoke suite passes.
# refusal:  g_pMemAlloc hidden (the only row without fallback): the core refuses to start with one line naming it and
#           the names tried, .NET never loads, and the server stays up without CounterStrikeSharp.
# Exits non-zero if any case fails; each case's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh

status=0

echo "== tier0: an export with a fallback hidden: the report names the fallback, the smoke suite passes"
CSSHARP_TIER0_HIDE=CommandLine "$run" "$@" --require-smoke-pass \
    --expect-log '^ +tier0 CommandLine: not exported by libtier0\.so \(tried CommandLine\), using own fallback$' ||
    status=1

echo "== tier0: g_pMemAlloc hidden: the core refuses to start, the server stays up"
CSSHARP_TIER0_HIDE=g_pMemAlloc "$run" "$@" --no-build --no-css-ready \
    --expect-log '^\[META\] Failed to load plugin .*counterstrikesharp.*: CounterStrikeSharp cannot start: libtier0\.so does not export g_pMemAlloc \(tried g_pMemAlloc\), which have no fallback$' \
    --expect-no-log 'Loading \.NET runtime|Bindings for build' ||
    status=1

exit $status
