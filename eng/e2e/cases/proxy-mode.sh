#!/usr/bin/env bash
# End-to-end cases for Proxy Mode (spec D, tickets 05 and 06): gameinfo.gi lists
# `Game csgo/addons/counterstrikesharp/proxy` above `Game csgo` (below `Game csgo/addons/metamod` under Metamod), and
# CounterStrikeSharp's Proxy (proxy/bin/linuxsteamrt64/libserver.so) is the game DLL, or Metamod's.
#
#   eng/e2e/cases/proxy-mode.sh [run.sh options...]     e.g. --no-build
#
# Without Metamod:
# boot:            the server boots, the core starts on the own host, the native test plugin loads and its smoke test
#                  command runs (timers need GameFrame ticks); at quit the Shutdown thunk stops the core.
# core missing:    fails open: one line says why, the server runs on without CounterStrikeSharp.
# wrong ABI:       a core of another ABI version (a stub) fails open the same way.
# Under Metamod (also loads the Metamod plugin releases extracted in the dirs CSS_E2E_MM_ADDONS lists, space-separated,
# e.g. CS2Fixes and MultiAddonManager; with MultiAddonManager its interface must be found too):
# boot:            Metamod loads the Bootstrap before the Proxy starts the core (Metamod's Init thunk is outer); the
#                  Bootstrap hands over Metamod's API, so MetaFactory finds Metamod's interfaces already at plugin load,
#                  and all-plugins-loaded fires once. `meta unload` of the Bootstrap withdraws the API: MetaFactory
#                  finds nothing, the core runs on; `meta load` hands it over again (no second all-plugins-loaded);
#                  the core stops at quit.
# Metamod broken:  without metamod.2.cs2.so the core runs, MetaFactory finds nothing, all-plugins-loaded fires once.
# Proxy broken:    a Proxy that cannot load the real server serves nothing, so Metamod's loader unloads it and falls
#                  back to `Game csgo`: the Bootstrap finds no Proxy and runs the core in Plugin Mode.
# Wrong order:     the CounterStrikeSharp line above Metamod's: the Proxy runs the core, Metamod never loads, and the
#                  boot checker warns.
# Plugin Mode:     the default install (no CounterStrikeSharp line): one informational boot checker line, no warning.
# Every case checks the boot checker's line and status file (loader-status.json, ticket 09): the mode, whether Metamod
# is loaded and where the CounterStrikeSharp line sits relative to Metamod's.
# Exits non-zero if any case fails; each case's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh

status=0
fail_open='\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp is not loaded, the server runs without it: '
order_warning='ALL its plugins do not load'

# Sets loader_checks: the boot checker reports MODE, METAMOD (yes, no, unknown) and GAMEINFO (core/loader_status.h's
# names, or unknown) in its log line and status file, and warns only on above_metamod.
loader() {
    local metamod=null gameinfo=null
    case $2 in yes) metamod=true ;; no) metamod=false ;; esac
    [ "$3" = unknown ] || gameinfo="\"$3\""
    loader_checks=(--expect-log "Loader status: mode=$1 metamod=$2 gameinfo=$3 proxy_abi=[0-9]+ core_abi=[0-9]+: "
        --check "jq -e '.mode == \"$1\" and .metamod_loaded == $metamod and .gameinfo_line == $gameinfo' loader-status.json >/dev/null")
    if [ "$3" = above_metamod ]; then loader_checks+=(--expect-log "$order_warning")
    else loader_checks+=(--expect-no-log "$order_warning"); fi
}

echo "== proxy-mode: boot without Metamod"
loader proxy no no_metamod_line
"$run" "$@" --gameinfo proxy "${loader_checks[@]}" \
    --expect-log '\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp core started \(ABI version [0-9]+\)' \
    --expect-log '\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp core stopped' \
    --expect-no-log "$fail_open|\[META\]" \
    --check 'jq -e ".total > 0" "$E2E_RESULTS" >/dev/null' ||
    status=1

echo "== proxy-mode: core missing"
loader none unknown unknown
"$run" "$@" --no-build --gameinfo proxy --no-css-ready "${loader_checks[@]}" \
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
loader none unknown unknown
"$run" "$@" --no-build --gameinfo proxy --no-css-ready "${loader_checks[@]}" \
    --check 'jq -e ".core_abi_version == 999" loader-status.json >/dev/null' \
    --install "$stub_dir/counterstrikesharp_core.so:bin/linuxsteamrt64/counterstrikesharp_core.so" \
    --expect-log "${fail_open}the CounterStrikeSharp core has ABI version 999, this binary needs [0-9]+" \
    --expect-no-log 'core started|Loading \.NET runtime' ||
    status=1

mm_addons=() mam_found=()
for dir in ${CSS_E2E_MM_ADDONS:-}; do
    mm_addons+=(--addons "$dir")
    [ -d "$dir/addons/multiaddonmanager" ] && mam_found=(--expect-log 'MetaFactoryTest \(load\): MultiAddonManager003 found')
done
probe=(--plugin-project managed/CounterStrikeSharp.Tests.MetaFactory/MetaFactoryTestPlugin.csproj)
handover='\[CounterStrikeSharp\] Proxy Mode: the Proxy runs the core, the Bootstrap only hands it Metamod'"'"'s API'
started='\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp core started'
# Bash for --check: the first line matching $1 comes before the first matching $2 in the console log.
before() {
    printf 'a=$(grep -nE %q server-console.log | head -1 | cut -d: -f1); b=$(grep -nE %q server-console.log | head -1 | cut -d: -f1); [ -n "$a" ] && [ -n "$b" ] && [ "$a" -lt "$b" ]' "$1" "$2"
}
once='[ "$(grep -c "MetaFactoryTest: all plugins loaded" server-console.log)" = 1 ]'

echo "== proxy-mode: boot under Metamod${CSS_E2E_MM_ADDONS:+ with $CSS_E2E_MM_ADDONS}"
loader proxy yes below_metamod
"$run" "$@" --no-build --gameinfo proxy-metamod "${mm_addons[@]}" "${probe[@]}" "${loader_checks[@]}" \
    --exec 'meta list' --exec 'css_metafactory_probe' --exec 'meta unload counterstrikesharp' --exec 'css_metafactory_probe' \
    --exec 'meta load addons/counterstrikesharp/bin/linuxsteamrt64/counterstrikesharp' --exec 'css_metafactory_probe' \
    --expect-log "$handover" \
    --expect-log '\] CounterStrikeSharp \(' \
    --expect-log 'MetaFactoryTest \(load\): IPluginManager found' \
    --expect-log 'MetaFactoryTest \(command\): IPluginManager found' \
    --expect-log 'MetaFactoryTest \(command\): IPluginManager null' \
    --expect-log '\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp core stopped' \
    "${mam_found[@]}" \
    --expect-no-log "$fail_open" \
    --check "$(before "$handover" "$started")" \
    --check "$(before 'MetaFactoryTest \(command\): IPluginManager found' 'MetaFactoryTest \(command\): IPluginManager null')" \
    --check "$once" \
    --check "[ \"\$(grep -E 'MetaFactoryTest \(command\): IPluginManager' server-console.log | tail -1 | grep -c found)\" = 1 ]" \
    --check 'jq -e ".total > 0" "$E2E_RESULTS" >/dev/null' ||
    status=1

echo "== proxy-mode: under Metamod, Metamod core missing"
loader proxy no below_metamod
"$run" "$@" --no-build --gameinfo proxy-metamod "${mm_addons[@]}" "${probe[@]}" --no-smoke "${loader_checks[@]}" \
    --remove-addon metamod/bin/linuxsteamrt64/metamod.2.cs2.so \
    --expect-log "$started" \
    --expect-log 'MetaFactoryTest \(load\): IPluginManager null' \
    --expect-no-log "$handover|$fail_open" \
    --check "$once" ||
    status=1

echo "== proxy-mode: under Metamod, the Proxy cannot load the real server: Plugin Mode"
loader plugin yes below_metamod
"$run" "$@" --no-build --gameinfo proxy-unreachable "${loader_checks[@]}" \
    --expect-log '\[CounterStrikeSharp\] Proxy Mode: could not load the game server .*/csgo/addons/bin/linuxsteamrt64/libserver\.so' \
    --expect-no-log "$handover|$started" \
    --check 'jq -e ".total > 0" "$E2E_RESULTS" >/dev/null' ||
    status=1

echo "== proxy-mode: the CounterStrikeSharp line above Metamod's"
loader proxy no above_metamod
"$run" "$@" --no-build --gameinfo proxy-above-metamod --no-smoke "${loader_checks[@]}" \
    --expect-log "$started" \
    --expect-no-log "$fail_open|\[META\]" ||
    status=1

echo "== proxy-mode: Plugin Mode, no CounterStrikeSharp line"
loader plugin yes absent
"$run" "$@" --no-build --gameinfo plugin --no-smoke "${loader_checks[@]}" \
    --check '[ "$(grep -c "Loader status:" server-console.log)" = 1 ]' ||
    status=1

exit $status
