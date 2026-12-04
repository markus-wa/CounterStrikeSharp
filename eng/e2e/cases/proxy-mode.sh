#!/usr/bin/env bash
# End-to-end cases for Proxy Mode (spec D, tickets 05, 06, 08, 09 and 10): gameinfo.gi lists
# `Game csgo/addons/counterstrikesharp/proxy` above `Game csgo` (below `Game csgo/addons/metamod` under Metamod), and
# CounterStrikeSharp's Proxy (proxy/bin/linuxsteamrt64/libserver.so) is the game DLL, or Metamod's.
#
#   eng/e2e/cases/proxy-mode.sh [run.sh options...]     e.g. --no-build
#
# Every case that loads CounterStrikeSharp also loads the MetaFactory probe plugin, which logs Server.HostMode,
# Server.IsMetamodLoaded and what MetaFactory finds; both all-plugins-loaded listeners (OnMetamodAllPluginsLoaded and
# its alias OnAllPluginsLoaded) must fire exactly once.
# Plugin Mode:     the reference: HostMode Plugin, Metamod loaded.
# Without Metamod:
# boot:            the server boots, the core starts on the own host, the native test plugin loads and its smoke test
#                  command runs (timers need GameFrame ticks); at quit the Shutdown thunk stops the core. HostMode
#                  Proxy, Metamod not loaded, MetaFactory finds nothing. With -css_fail_closed the same boot works: the
#                  parameter changes nothing while the core starts.
# core missing:    fails open: the fail-open line says why, the server runs on without CounterStrikeSharp.
# wrong ABI:       a core of another ABI version (a stub) fails open the same way; launched with +css_basepath, the
#                  Proxy writes the status file into that root, as the core would.
# fail closed:     with -css_fail_closed, a missing core or one of another ABI version stops the server instead, before
#                  it loads a map: the fail-closed line says why, exit code 1.
# Under Metamod (also loads the Metamod plugin releases extracted in the dirs CSS_E2E_MM_ADDONS lists, space-separated,
# e.g. CS2Fixes and MultiAddonManager; with MultiAddonManager its interface must be found too):
# boot:            Metamod loads the Bootstrap before the Proxy starts the core (Metamod's Init thunk is outer); the
#                  Bootstrap hands over Metamod's API, so MetaFactory finds Metamod's interfaces already at plugin load,
#                  and all-plugins-loaded fires once. `meta unload` of the Bootstrap withdraws the API: MetaFactory
#                  finds nothing, the core runs on; `meta load` hands it over again (no second all-plugins-loaded);
#                  the core stops at quit.
# Metamod broken:  without metamod.2.cs2.so the core runs, MetaFactory finds nothing, all-plugins-loaded fires once;
#                  the default write path is csgo/, not Metamod's directory (ticket 19).
# Proxy broken:    a Proxy that cannot load the real server serves nothing, so Metamod's loader unloads it and falls
#                  back to `Game csgo`: the Bootstrap finds no Proxy and runs the core in Plugin Mode.
# Wrong order:     the CounterStrikeSharp line above Metamod's: the Proxy runs the core, Metamod never loads, and the
#                  boot checker warns; the default write path is csgo/, not Metamod's directory.
# Every case checks the boot checker's line and status file (status/loader.json, ticket 09): the mode, whether Metamod
# is loaded and where the CounterStrikeSharp line sits relative to Metamod's, and that there is one status file; Plugin
# Mode without the line logs exactly one, informational, status line. A Proxy that fails (open or closed) reports mode
# none.
# Exits non-zero if any case fails; each case's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh

status=0
fail_open='\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp is not loaded, the server runs without it: '
probe=(--plugin-project managed/CounterStrikeSharp.Tests.MetaFactory/MetaFactoryTestPlugin.csproj)
# Bash for --check: each all-plugins-loaded listener fired exactly once.
once='for l in OnMetamodAllPluginsLoaded OnAllPluginsLoaded; do [ "$(grep -c "MetaFactoryTest: $l" server-console.log)" = 1 ] || exit 1; done'
host() { printf 'MetaFactoryTest \\(%s\\): HostMode %s, IsMetamodLoaded %s' "$1" "$2" "$3"; }
order_warning='ALL its plugins do not load'
write_path='\[CounterStrikeSharp\] Proxy Mode: default write path: /.*/csgo/ \('

# Sets loader_checks: the boot checker reports MODE, METAMOD (yes, no, unknown) and GAMEINFO (core/loader_status.h's
# names, or unknown) in its log line and status file, and warns only on above_metamod.
loader() {
    local metamod=null gameinfo=null
    case $2 in yes) metamod=true ;; no) metamod=false ;; esac
    [ "$3" = unknown ] || gameinfo="\"$3\""
    loader_checks=(--expect-log "Loader status: mode=$1 metamod=$2 gameinfo=$3 proxy_abi=[0-9]+ core_abi=[0-9]+: "
        --check "jq -e '.mode == \"$1\" and .metamod_loaded == $metamod and .gameinfo_line == $gameinfo' loader.json >/dev/null"
        --check '[ "$(wc -l <loader-status-paths.txt)" = 1 ]')
    if [ "$3" = above_metamod ]; then loader_checks+=(--expect-log "$order_warning")
    else loader_checks+=(--expect-no-log "$order_warning"); fi
}

fail_closed='\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp is not loaded and -css_fail_closed is set, stopping the server: '

# run.sh with -css_fail_closed (run.sh options after $1), expecting the Proxy to stop the server before it loads a map
# with exit code 1 and the console line $fail_closed$1. Checked here: on a boot failure run.sh exits 2 whatever its own
# checks find.
stops() {
    local reason=$1 out rc
    shift
    out=$(mktemp -d)
    "$run" "$@" --out "$out" --no-css-ready --server-arg -css_fail_closed
    rc=$?
    if [ "$rc" = 2 ] && grep -q '^server_exit_code: 1$' "$out/summary.txt" &&
        grep -qE "${fail_closed}${reason}" "$out/server-console.log" &&
        ! grep -qE "$fail_open|core started|Host activate: Loading" "$out/server-console.log" &&
        grep -qE "Loader status: mode=none .*: ${reason}" "$out/server-console.log" &&
        jq -e '.mode == "none"' "$out/loader.json" >/dev/null; then
        return 0
    fi
    echo "proxy-mode: expected the server to stop with exit code 1 and /${fail_closed}${reason}/ (run.sh exit $rc, output $out)"
    return 1
}

echo "== proxy-mode: Plugin Mode"
loader plugin yes absent
"$run" "$@" --gameinfo plugin "${probe[@]}" "${loader_checks[@]}" \
    --check '[ "$(grep -c "Loader status:" server-console.log)" = 1 ]' \
    --expect-log "$(host load Plugin True)" \
    --expect-log 'MetaFactoryTest \(load\): IPluginManager found' \
    --check "$once" \
    --check 'jq -e ".total > 0" "$E2E_RESULTS" >/dev/null' ||
    status=1

echo "== proxy-mode: boot without Metamod"
loader proxy no no_metamod_line
"$run" "$@" --no-build --gameinfo proxy "${probe[@]}" "${loader_checks[@]}" \
    --expect-log '\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp core started \(ABI version [0-9]+\)' \
    --expect-log '\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp core stopped' \
    --expect-log "$(host load Proxy False)" \
    --expect-log 'MetaFactoryTest \(load\): IPluginManager null' \
    --expect-no-log "$fail_open|\[META\]" \
    --check "$once" \
    --check 'jq -e ".total > 0" "$E2E_RESULTS" >/dev/null' ||
    status=1

echo "== proxy-mode: boot without Metamod, -css_fail_closed"
loader proxy no no_metamod_line
"$run" "$@" --no-build --gameinfo proxy --server-arg -css_fail_closed --no-smoke "${loader_checks[@]}" \
    --expect-log '\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp core started \(ABI version [0-9]+\)' \
    --expect-no-log "$fail_open|$fail_closed" ||
    status=1

echo "== proxy-mode: core missing"
loader none unknown unknown
"$run" "$@" --no-build --gameinfo proxy --no-css-ready "${loader_checks[@]}" \
    --remove-installed bin/linuxsteamrt64/counterstrikesharp_core.so \
    --expect-log "${fail_open}could not load the core: .*counterstrikesharp_core\.so" \
    --expect-no-log 'core started|Loading \.NET runtime' ||
    status=1

echo "== proxy-mode: core missing, -css_fail_closed"
stops 'could not load the core: .*counterstrikesharp_core\.so' "$@" --no-build --gameinfo proxy \
    --remove-installed bin/linuxsteamrt64/counterstrikesharp_core.so ||
    status=1

stub_dir=$(mktemp -d)
trap 'rm -rf "$stub_dir"' EXIT
# A core whose entry reports another ABI version and refuses this Proxy's (core/host.h CoreEntryFn).
printf '%s\n' '__attribute__((visibility("default"))) void* CounterStrikeSharpCore(int host, int* core) { *core = 999; return 0; }' \
    >"$stub_dir/core.c"
cc -shared -fPIC -o "$stub_dir/counterstrikesharp_core.so" "$stub_dir/core.c" || exit 1

echo "== proxy-mode: core of another ABI version, +css_basepath"
loader none unknown unknown
"$run" "$@" --no-build --gameinfo proxy --no-css-ready "${loader_checks[@]}" \
    --check 'jq -e ".core_abi_version == 999" loader.json >/dev/null' \
    --server-arg +css_basepath --server-arg addons/counterstrikesharp/instance2 \
    --install "$stub_dir/core.c:instance2/core.c" \
    --check '[ "$(cat loader-status-paths.txt)" = counterstrikesharp/instance2/status/loader.json ]' \
    --install "$stub_dir/counterstrikesharp_core.so:bin/linuxsteamrt64/counterstrikesharp_core.so" \
    --expect-log "${fail_open}the CounterStrikeSharp core has ABI version 999, this binary needs [0-9]+" \
    --expect-no-log 'core started|Loading \.NET runtime' ||
    status=1

echo "== proxy-mode: core of another ABI version, -css_fail_closed"
stops 'the CounterStrikeSharp core has ABI version 999, this binary needs [0-9]+' "$@" --no-build --gameinfo proxy \
    --install "$stub_dir/counterstrikesharp_core.so:bin/linuxsteamrt64/counterstrikesharp_core.so" ||
    status=1

mm_addons=() mam_found=()
for dir in ${CSS_E2E_MM_ADDONS:-}; do
    mm_addons+=(--addons "$dir")
    [ -d "$dir/addons/multiaddonmanager" ] && mam_found=(--expect-log 'MetaFactoryTest \(load\): MultiAddonManager003 found')
done
handover='\[CounterStrikeSharp\] Proxy Mode: the Proxy runs the core, the Bootstrap only hands it Metamod'"'"'s API'
started='\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp core started'
# Bash for --check: the first line matching $1 comes before the first matching $2 in the console log.
before() {
    printf 'a=$(grep -nE %q server-console.log | head -1 | cut -d: -f1); b=$(grep -nE %q server-console.log | head -1 | cut -d: -f1); [ -n "$a" ] && [ -n "$b" ] && [ "$a" -lt "$b" ]' "$1" "$2"
}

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
    --expect-log "$(host load Proxy True)" \
    --expect-log "$(host command Proxy False)" \
    --expect-log '\[CounterStrikeSharp\] Proxy Mode: CounterStrikeSharp core stopped' \
    "${mam_found[@]}" \
    --expect-no-log "$fail_open" \
    --check "$(before "$handover" "$started")" \
    --check "$(before 'MetaFactoryTest \(command\): IPluginManager found' 'MetaFactoryTest \(command\): IPluginManager null')" \
    --check "$once" \
    --check "[ \"\$(grep -E 'MetaFactoryTest \(command\): IPluginManager' server-console.log | tail -1 | grep -c found)\" = 1 ]" \
    --check "[ \"\$(grep -E 'MetaFactoryTest \(command\): HostMode' server-console.log | tail -1 | grep -c 'Proxy, IsMetamodLoaded True')\" = 1 ]" \
    --check 'jq -e ".total > 0" "$E2E_RESULTS" >/dev/null' ||
    status=1

echo "== proxy-mode: under Metamod, Metamod core missing"
loader proxy no below_metamod
"$run" "$@" --no-build --gameinfo proxy-metamod "${mm_addons[@]}" "${probe[@]}" --no-smoke "${loader_checks[@]}" \
    --remove-addon metamod/bin/linuxsteamrt64/metamod.2.cs2.so \
    --expect-log "$started" \
    --expect-log "$write_path" \
    --expect-log 'MetaFactoryTest \(load\): IPluginManager null' \
    --expect-log "$(host load Proxy False)" \
    --expect-no-log "$handover|$fail_open" \
    --check "$once" ||
    status=1

echo "== proxy-mode: under Metamod, the Proxy cannot load the real server: Plugin Mode"
loader plugin yes below_metamod
"$run" "$@" --no-build --gameinfo proxy-unreachable "${probe[@]}" "${loader_checks[@]}" \
    --expect-log '\[CounterStrikeSharp\] Proxy Mode: could not load the game server .*/csgo/addons/bin/linuxsteamrt64/libserver\.so' \
    --expect-log "$(host load Plugin True)" \
    --expect-no-log "$handover|$started" \
    --check "$once" \
    --check 'jq -e ".total > 0" "$E2E_RESULTS" >/dev/null' ||
    status=1

echo "== proxy-mode: the CounterStrikeSharp line above Metamod's"
loader proxy no above_metamod
"$run" "$@" --no-build --gameinfo proxy-above-metamod --no-smoke "${loader_checks[@]}" \
    --expect-log "$started" \
    --expect-log "$write_path" \
    --expect-no-log "$fail_open|\[META\]" ||
    status=1

exit $status
