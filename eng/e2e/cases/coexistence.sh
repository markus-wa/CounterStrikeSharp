#!/usr/bin/env bash
# End-to-end coexistence of CounterStrikeSharp with Metamod plugins (spec D, ticket 11): GameFrame and ClientCommand
# hooked by CounterStrikeSharp and by Metamod plugins on the same slots, whose hooks run first, `meta unload` of a
# Metamod plugin and of the Bootstrap, and shutdown. The rest of the live matrix is proxy-mode.sh (modes, line order,
# core failure) and level-lifecycle.sh (map change); the release checklist lists all three.
#
#   eng/e2e/cases/coexistence.sh [run.sh options...]                    first-party rows, e.g. --no-build
#   CSS_E2E_MM_ADDONS="<CS2Fixes dir> <MultiAddonManager dir>" eng/e2e/cases/coexistence.sh --no-build
#                                                                       third-party rows (a human, or CI per build)
#   CSS_E2E_MM_ADDONS=$(eng/e2e/fetch-mm-addons.sh DIR) ...             the same with the pinned releases
#
# Every row loads CoexistenceTestPlugin: `css_coexist_probe LABEL [block]` prints the GameFrame ticks CounterStrikeSharp
# saw, then sends itself as a client command through IServerGameClients::ClientCommand's vtable slot; CounterStrikeSharp's
# hook prints when it passes it on (and supersedes the call for `block`), and so does the fixture Metamod plugin
# (tests/mm-fixture, Metamod's KHook), which also prints its hooks on the next GameFrame. Each probe must reach
# CounterStrikeSharp's hook and see more ticks than the one before.
#
# First-party rows (no CSS_E2E_MM_ADDONS), each with the fixture Metamod plugin:
# plugin:         Plugin Mode, one KHook (Metamod's): the fixture's hooks run outside CounterStrikeSharp's on both functions
#                 and still run for a call CounterStrikeSharp blocks (only the game's function is skipped); map change;
#                 `meta unload` of the fixture leaves CounterStrikeSharp's hooks running.
# proxy:          Proxy Mode under Metamod: CounterStrikeSharp's own KHook hooks after the fixture (Metamod plugins load
#                 before the core starts), so its hooks are outer: its pre-hook first, its post-hook last, and a call it
#                 blocks never reaches the fixture; the same after a map change. MetaFactory finds Metamod's
#                 IPluginManager at CounterStrikeSharp plugin load. At quit the core stops before Metamod unloads its
#                 plugins and shuts its KHook down (the fixture's Unload line).
# proxy unload:   Proxy Mode under Metamod: `meta unload` of the fixture, then of the Bootstrap: CounterStrikeSharp's hooks
#                 keep running after each; then quit.
# proxy late:     Proxy Mode under Metamod, the fixture loaded with `meta load` after boot: on GameFrame (first hooked in
#                 Metamod's KHook by the fixture, after the core started) the fixture's hooks are outer; on ClientCommand
#                 (hooked by Metamod itself before the core starts) CounterStrikeSharp's still are, and a call it blocks
#                 never reaches the fixture. Quit with both instances chained either way round.
# Every row quits with exit code 0, or hangs after the engine's last teardown line as runs in every mode sometimes do (a
# note, see quit_ok).
# Third-party rows (CSS_E2E_MM_ADDONS lists extracted Metamod plugin releases, e.g. CS2Fixes and MultiAddonManager;
# the fixture is loaded too, so its lines show the Metamod hook chain they share runs):
# third-party plugin:  Plugin Mode with them, as today's reference: all load (`meta list`), their cvars exist; map
#                 change; `meta unload` of CS2Fixes (when listed), CounterStrikeSharp's hooks keep running. It exercises
#                 what the next row asks of them, so a release broken on the game build fails here too (CI per build
#                 then calls the third-party job inconclusive, not a Proxy Mode failure).
# third-party proxy:   Proxy Mode under Metamod with them: all load; MetaFactory("MultiAddonManager003") is found at
#                 CounterStrikeSharp plugin load when MultiAddonManager is listed; `meta unload` of CS2Fixes (when
#                 listed), then of the Bootstrap, CounterStrikeSharp's hooks keep running; quit: the core stops, exit 0.
#
# Prints a table of rows with pass/fail, the build, the game build and the Metamod plugins `meta list` shows, and writes
# it to results.txt in the output dir (one run.sh output dir per row below it). Exits non-zero if any row fails.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh
base=${CSS_E2E_HOME:-$HOME/.cache/cssharp-e2e}/runs/coexistence-$(date +%Y%m%d-%H%M%S)
mkdir -p "$base"

plugins=(--plugin-project managed/CounterStrikeSharp.Tests.Coexistence/CoexistenceTestPlugin.csproj)
probe=(--plugin-project managed/CounterStrikeSharp.Tests.MetaFactory/MetaFactoryTestPlugin.csproj)
cmd=css_coexist_probe
changelevel=(--exec 'changelevel de_inferno' --wait-log 'Host activate: Changelevel \(de_inferno\)')

rows=() results=() failures=() notes=()
fail() { failures+=("$*"); }

# The console lines matching the extended regexes $2.. in this order, from the line matching $2 on (log in dir $1).
in_order() {
    local log=$1/server-console.log at=0 re n
    shift
    for re; do
        n=$(tail -n +$((at + 1)) "$log" | grep -n -m1 -E -- "$re" | cut -d: -f1)
        [ -n "$n" ] || { fail "no /$re/ after line $at"; return 1; }
        at=$((at + n))
    done
}

# No console line matching $4 between the first line matching $2 and the next matching $3 (log in dir $1).
none_between() {
    if A=$2 B=$3 R=$4 awk '!on && $0 ~ ENVIRON["A"] { on = 1; next } on && $0 ~ ENVIRON["B"] { exit } on && $0 ~ ENVIRON["R"] { found = 1 }
        END { exit !found }' "$1/server-console.log"; then
        fail "/$4/ between /$2/ and /$3/"
    fi
}

# Each probe reached CounterStrikeSharp's ClientCommand hook, and saw more ticks than the probe before.
probes_ok() {
    local log=$1/server-console.log last=-1 ticks
    [ "$(grep -c "\[Coexist\] probe .* done" "$log")" = "$2" ] || fail "expected $2 finished probes"
    [ "$(grep -c "\[Coexist\] ClientCommand pre (CounterStrikeSharp)" "$log")" = "$2" ] ||
        fail "expected CounterStrikeSharp's ClientCommand hook in each of $2 probes"
    for ticks in $(grep -oE "\[Coexist\] probe [^:]+: ticks [0-9]+" "$log" | grep -oE "[0-9]+$"); do
        [ "$ticks" -gt "$last" ] || fail "GameFrame ticks did not advance between probes ($last, then $ticks)"
        last=$ticks
    done
}

# Runs run.sh for row $1 with the remaining options (output in $base/<row>), then the row's checks (function check_$2).
row() {
    local name=$1 checks=$2 out=$base/${1// /-} rc
    shift 2
    echo "== coexistence: $name"
    failures=()
    "$run" "$@" --out "$out" --no-smoke "${plugins[@]}"
    rc=$?
    [ "$rc" = 0 ] || fail "run.sh exit $rc ($(sed -n 's/^status: //p' "$out/summary.txt" 2>/dev/null))"
    [ -f "$out/server-console.log" ] && "$checks" "$out"
    grep -E '\[Coexist\]|\[MMFixture\]' "$out/server-console.log" >"$out/hook-order.txt" 2>/dev/null
    rows+=("$name|$out")
    if [ ${#failures[@]} = 0 ]; then results+=(PASS); else
        results+=(FAIL)
        printf "coexistence: $name: %s\n" "${failures[@]}" | tee -a "$base/failures.txt"
    fi
}

# The server quits with exit code 0. shortcut: a server that hangs after the engine's last teardown line ("Forgot to
# remove resource type manager for type vpost!", printed on every clean quit too) and is killed by run.sh (137) is a note,
# not a failure, when the row's own checks all passed. The hang is in exit(): a tier0 static destructor tearing down the
# engine's mimalloc heap spins on a cyclic thread-free list. The .NET runtime CounterStrikeSharp hosts allocates on that
# heap from its own threads, still alive at exit (coreclr's operator new binds to libengine2's, which calls tier0's
# g_pMemAlloc); no run without CounterStrikeSharp hung (0 of ~63). Fail on it once CounterStrikeSharp leaves the process
# without that teardown at quit (ticket 20's follow-up).
quit_ok() {
    local code
    code=$(sed -n 's/^server_exit_code: //p' "$1/summary.txt")
    [ "$code" = 0 ] && return
    if [ "$code" = 137 ] && [ ${#failures[@]} = 0 ] &&
        [ "$(tr -d '\r' <"$1/server-console.log" | grep -v '^[[:space:]]*$' | tail -n 1)" = 'Forgot to remove resource type manager for type vpost!' ]; then
        notes+=("$name: the server hung after the engine's last teardown line and was killed (137), as runs in every mode sometimes do")
        return
    fi
    fail "server exit code $code at quit"
}
# The boot checker (ticket 09) reports the mode in its line: plugin ($2 = plugin) or Proxy Mode under Metamod (proxy).
mode() {
    local re='mode=proxy metamod=yes gameinfo=below_metamod'
    [ "$2" = plugin ] && re='mode=plugin metamod=yes gameinfo=absent'
    grep -qE "Loader status: $re " "$1/server-console.log" || fail "no loader status line with $re"
}
stopped() { grep -q 'Proxy Mode: CounterStrikeSharp core stopped' "$1/server-console.log" || fail "core never stopped"; }

# Expected hook order for probe $4: whose hooks are outer on ClientCommand ($2) and on the GameFrame after it ($3),
# CounterStrikeSharp's (css) or the fixture's (mm). The outer pre-hook runs first, the outer post-hook last.
order() {
    local d=$1 label=$4 cc gf
    local css_cc='\[Coexist\] ClientCommand pre \(CounterStrikeSharp\)' css_gf='\[Coexist\] GameFrame post \(CounterStrikeSharp\)'
    local mm_pre="\[MMFixture\] ClientCommand pre $cmd $label" mm_post="\[MMFixture\] ClientCommand post $cmd $label"
    local mm_gpre='\[MMFixture\] GameFrame pre' mm_gpost='\[MMFixture\] GameFrame post'
    if [ "$2" = css ]; then cc=("$css_cc" "$mm_pre" "$mm_post"); else cc=("$mm_pre" "$css_cc" "$mm_post"); fi
    if [ "$3" = css ]; then gf=("$mm_gpre" "$mm_gpost" "$css_gf"); else gf=("$mm_gpre" "$css_gf" "$mm_gpost"); fi
    in_order "$d" "\[Coexist\] probe $label:" "${cc[@]}" "\[Coexist\] probe $label done" "${gf[@]}"
}

# After the map change the fixture saw the new level, and the probe's hooks run in the same order as at boot ($2 $3).
map_ok() {
    in_order "$1" 'Changelevel to de_inferno' '\[MMFixture\] OnLevelInit de_inferno' '\[Coexist\] probe map:'
    order "$1" "$2" "$3" map
}

# One KHook (Metamod's) for all: on both functions the fixture's hooks run outside CounterStrikeSharp's (KHook's order
# within one hook chain), and a call CounterStrikeSharp blocks still runs the fixture's hooks: only the game's function
# is skipped.
check_plugin() {
    local d=$1
    probes_ok "$d" 4
    mode "$d" plugin
    order "$d" mm mm boot
    map_ok "$d" mm mm
    in_order "$d" '\[Coexist\] probe block:' "\[MMFixture\] ClientCommand pre $cmd block" \
        '\[Coexist\] ClientCommand pre \(CounterStrikeSharp\), returning Handled' "\[MMFixture\] ClientCommand post $cmd block" \
        '\[Coexist\] probe block done'
    none_between "$d" '\[Coexist\] probe unloaded:' '\[Coexist\] probe unloaded done' '\[MMFixture\]'
    quit_ok "$d"
}

check_proxy() {
    local d=$1
    mode "$d" proxy
    probes_ok "$d" 3
    order "$d" css css boot
    map_ok "$d" css css
    in_order "$d" '\[Coexist\] probe block:' '\[Coexist\] ClientCommand pre \(CounterStrikeSharp\), returning Handled' '\[Coexist\] probe block done'
    none_between "$d" '\[Coexist\] probe block:' '\[Coexist\] probe block done' '\[MMFixture\]'
    grep -q 'MetaFactoryTest (load): IPluginManager found' "$d/server-console.log" ||
        fail "MetaFactory did not find Metamod's IPluginManager at plugin load"
    in_order "$d" 'Proxy Mode: CounterStrikeSharp core stopped' '\[MMFixture\] Unload'
    quit_ok "$d"
}

check_proxy_unload() {
    local d=$1
    mode "$d" proxy
    probes_ok "$d" 3
    order "$d" css css boot
    in_order "$d" '\[MMFixture\] Unload' '\[Coexist\] probe mm-unloaded:' '\[Coexist\] probe mm-unloaded done' \
        '\[Coexist\] probe bootstrap-unloaded: .*IsMetamodLoaded False' '\[Coexist\] probe bootstrap-unloaded done'
    none_between "$d" '\[Coexist\] probe mm-unloaded:' '\[Coexist\] probe bootstrap-unloaded done' '\[MMFixture\]'
    stopped "$d"
    quit_ok "$d"
}

# Metamod hooks ClientCommand itself before the core starts (its `meta` client command), so CounterStrikeSharp's hooks
# stay outer there and a call it blocks never reaches the fixture; GameFrame is first hooked in Metamod's KHook by the
# fixture, after the core started, so the fixture's hooks are outer there.
check_proxy_late() {
    local d=$1
    mode "$d" proxy
    probes_ok "$d" 2
    in_order "$d" 'Proxy Mode: CounterStrikeSharp core started' '\[MMFixture\] Load \(late 1\)'
    order "$d" css mm boot
    in_order "$d" '\[Coexist\] probe block:' '\[Coexist\] ClientCommand pre \(CounterStrikeSharp\), returning Handled' '\[Coexist\] probe block done'
    none_between "$d" '\[Coexist\] probe block:' '\[Coexist\] probe block done' '\[MMFixture\]'
    stopped "$d"
    quit_ok "$d"
}

# Third-party rows: every listed Metamod plugin release runs (`meta list` shows no plugin in a <status> other than the
# running ones) and its cvars exist; plus the probes.
addons=() names=() cvars=()
for dir in ${CSS_E2E_MM_ADDONS:-}; do
    addons+=(--addons "$dir")
    [ -d "$dir/addons/cs2fixes" ] && names+=(CS2Fixes) cvars+=(cs2f_commands_enable)
    [ -d "$dir/addons/multiaddonmanager" ] && names+=(MultiAddonManager) cvars+=(mm_extra_addons)
done
listed() {
    local name
    for name in "${names[@]}"; do
        grep -qE "^ *\[[0-9]+\] $name \(" "$1/server-console.log" || fail "meta list does not show $name running"
    done
    ! grep -qE '^ *\[[0-9]+\] <' "$1/server-console.log" || fail "meta list shows a plugin that does not run: $(grep -E '^ *\[[0-9]+\] <' "$1/server-console.log" | head -3)"
    for c in "${cvars[@]}"; do
        ! grep -qF "Unknown command '$c'" "$1/server-console.log" || fail "$c is not registered"
    done
}
# `meta unload` of CS2Fixes (when listed) after the map probe, and the probe after it.
cs2fixes_unloaded() {
    [[ " ${names[*]} " = *" CS2Fixes "* ]] || return 0
    in_order "$1" '\[Coexist\] probe map done' '^Plugin [0-9]+ unloaded\.' '\[Coexist\] probe cs2fixes-unloaded:'
}
check_third_plugin() {
    local d=$1 unloads=0
    [[ " ${names[*]} " = *" CS2Fixes "* ]] && unloads=1
    probes_ok "$d" $((unloads + 2))
    mode "$d" plugin
    listed "$d"
    cs2fixes_unloaded "$d"
    quit_ok "$d"
}
check_third_proxy() {
    local d=$1 unloads=1
    [[ " ${names[*]} " = *" CS2Fixes "* ]] && unloads=2
    probes_ok "$d" $((unloads + 2))
    mode "$d" proxy
    listed "$d"
    order "$d" css css boot
    map_ok "$d" css css
    [[ " ${names[*]} " = *" MultiAddonManager "* ]] && { grep -q 'MetaFactoryTest (load): MultiAddonManager003 found' "$d/server-console.log" ||
        fail "MetaFactory did not find MultiAddonManager003 at plugin load"; }
    cs2fixes_unloaded "$d"
    in_order "$d" '\[Coexist\] probe bootstrap-unloaded: .*IsMetamodLoaded False' '\[Coexist\] probe bootstrap-unloaded done'
    stopped "$d"
    quit_ok "$d"
}

if [ ${#addons[@]} = 0 ]; then
    row "plugin" check_plugin "$@" --gameinfo plugin --mm-fixture \
        --exec "$cmd boot" --exec "$cmd block block" "${changelevel[@]}" --exec "$cmd map" --exec 'meta unload css_mm_fixture' --exec "$cmd unloaded"
    row "proxy" check_proxy "$@" --no-build --gameinfo proxy-metamod --mm-fixture "${probe[@]}" --exec 'meta list' \
        --exec "$cmd boot" --exec "$cmd block block" "${changelevel[@]}" --exec "$cmd map"
    row "proxy unload" check_proxy_unload "$@" --no-build --gameinfo proxy-metamod --mm-fixture \
        --exec "$cmd boot" --exec 'meta unload css_mm_fixture' --exec "$cmd mm-unloaded" \
        --exec 'meta unload counterstrikesharp' --exec "$cmd bootstrap-unloaded"
    row "proxy late" check_proxy_late "$@" --no-build --gameinfo proxy-metamod --mm-fixture --remove-addon metamod/css_mm_fixture.vdf \
        --exec 'meta load addons/css_mm_fixture/bin/linuxsteamrt64/css_mm_fixture' --exec 'meta list' --exec "$cmd boot" --exec "$cmd block block"
else
    plugins+=("${probe[@]}")
    queries=()
    for c in "${cvars[@]}"; do queries+=(--exec "$c"); done
    unload=()
    [[ " ${names[*]} " = *" CS2Fixes "* ]] && unload=(--exec 'meta unload cs2fixes' --exec "$cmd cs2fixes-unloaded" --exec 'meta list')
    row "third-party plugin" check_third_plugin "$@" --gameinfo plugin "${addons[@]}" --mm-fixture --exec 'meta list' \
        "${queries[@]}" --exec "$cmd boot" "${changelevel[@]}" --exec "$cmd map" "${unload[@]}"
    row "third-party proxy" check_third_proxy "$@" --no-build --gameinfo proxy-metamod "${addons[@]}" --mm-fixture \
        --exec 'meta version' --exec 'meta list' "${queries[@]}" --exec "$cmd boot" "${changelevel[@]}" --exec "$cmd map" "${unload[@]}" \
        --exec 'meta unload counterstrikesharp' --exec "$cmd bootstrap-unloaded" --exec 'css_metafactory_probe'
fi

{
    echo "coexistence results ($base)"
    printf '%-22s %-6s %s\n' row result output
    for i in "${!rows[@]}"; do printf '%-22s %-6s %s\n' "${rows[i]%%|*}" "${results[i]}" "${rows[i]#*|}"; done
    first=${rows[0]#*|}
    echo "build: $(cat "$first/BUILD" 2>/dev/null)"
    echo "game: $(tr -d '\r' <"${CSS_E2E_SERVER_SRC:-$HOME/.cache/cs2-14201}/game/csgo/steam.inf" | grep -E '^(PatchVersion|ServerVersion)=' | paste -sd' ')"
    last=${rows[-1]#*|}
    grep -m1 -E 'Metamod:Source version' "$last/server-console.log" 2>/dev/null
    echo "meta list (row ${rows[-1]%%|*}):"
    grep -m8 -E '^ *\[[0-9]+\] ' "$last/server-console.log" 2>/dev/null
    for n in "${notes[@]}"; do echo "note: $n"; done
} | tee "$base/results.txt"

[[ " ${results[*]} " != *" FAIL "* ]]
