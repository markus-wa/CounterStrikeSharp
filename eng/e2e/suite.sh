#!/usr/bin/env bash
# Runs e2e cases unattended and writes one summary table, so a whole suite needs nobody watching it.
#
#   eng/e2e/suite.sh [--lanes N] [--no-build] [--out DIR] [CASE...]
#
#   CASE        Case names (tier0) or paths (eng/e2e/cases/tier0.sh). Default: every eng/e2e/cases/*.sh.
#   --lanes N   Run N cases at a time (default 1): up to 8 on an idle machine, 2-4 while other sessions run cs2. Lane 1
#               uses CSS_E2E_HOME (default ~/.cache/cssharp-e2e) and CSS_E2E_LOCK as set; lane K uses CSS_E2E_HOME-laneK
#               and its own lock, seeded from lane 1's build, package and downloads by reflink copy (run.sh creates each
#               lane's server copy itself). Lane K's servers use a free port of 28800+20(K-1)..+19 (run.sh --port), so lanes
#               never race for one; clear of run.sh's own range (27400-27999) and the feed cases' 28765-28766.
#   --no-build  Reuse this worktree's staged package; otherwise build it once (run.sh --build-only) first.
#   --out DIR   Logs and summary (default $CSS_E2E_HOME/suites/<timestamp>): <case>.log per run, summary.md.
#
# Every lane takes the next case from one shared queue, longest first by the seconds in the newest summary.md under
# CSS_E2E_HOME/suites (cases it lacks first, then alphabetical). A cs2 process this suite did not start is named with
# its working dir as a warning in the log and summary (another session may be measuring; timings are slower then).
# A failed case is rerun once on its own after all lanes finish (a loaded machine times boots out); the summary lists
# both results. Exits 1 if any case still fails.
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
HOME1=${CSS_E2E_HOME:-$HOME/.cache/cssharp-e2e}
lanes=1 build=1 out="" cases=()
while [ $# -gt 0 ]; do
    case $1 in
        --lanes) lanes=$2; shift ;;
        --no-build) build=0 ;;
        --out) out=$2; shift ;;
        -h|--help) sed -n '2,19p' "$0"; exit 0 ;;
        -*) echo "suite.sh: unknown option $1" >&2; exit 1 ;;
        *) cases+=("$1") ;;
    esac
    shift
done
[[ $lanes =~ ^[1-9][0-9]*$ ]] || { echo "suite.sh: --lanes needs a positive number" >&2; exit 1; }
[ ${#cases[@]} -gt 0 ] || cases=("$HERE"/cases/*.sh)
for i in "${!cases[@]}"; do
    c=${cases[$i]}
    [ -f "$c" ] || c=$HERE/cases/${c%.sh}.sh
    [ -f "$c" ] || { echo "suite.sh: no case ${cases[$i]}" >&2; exit 1; }
    cases[$i]=$c
done
out=${out:-$HOME1/suites/$(date +%Y%m%d-%H%M%S)}
previous=$(ls -t "$HOME1"/suites/*/summary.md 2>/dev/null | head -1) || true
mkdir -p "$out"
log() { echo "[suite $(date +%T)] $*" >&2; }

# The queue: longest first by the previous summary's seconds, cases it lacks first, ties alphabetical.
declare -A secs_before=()
if [ -n "$previous" ]; then
    while read -r name secs; do secs_before[$name]=$secs; done < <(
        awk -F'|' '/^\|/ && NR > 2 { gsub(/ /, ""); print $2, $5 }' "$previous"
    )
    log "queue ordered by $previous"
fi
queue=()
while read -r _ _ c; do queue+=("$c"); done < <(
    for c in "${cases[@]}"; do
        name=$(basename "$c" .sh)
        echo "${secs_before[$name]:-999999} $name $c"
    done | sort -k1,1nr -k2,2
)
echo 0 >"$out/queue.next"
touch "$out/warnings.txt"

# Names each running cs2 this suite did not start (not its descendant) once in warnings.txt. Caller holds the queue lock
# while lanes run.
warn_foreign_cs2() {
    local pid p cwd
    for pid in $(pgrep -x cs2); do
        p=$pid
        while [ -n "$p" ] && [ "$p" -gt 1 ] && [ "$p" != $$ ]; do
            p=$(sed -E 's/.*\) . //; s/ .*//' "/proc/$p/stat" 2>/dev/null) || p=""
        done
        [ -n "$p" ] && [ "$p" != $$ ] || continue # ours, or gone
        ! grep -q "^cs2 pid $pid " "$out/warnings.txt" || continue
        cwd=$(readlink "/proc/$pid/cwd" 2>/dev/null) || cwd=unknown
        echo "cs2 pid $pid not started by this suite, cwd $cwd: another session may be measuring" |
            tee -a "$out/warnings.txt" | sed 's/^/[suite] warning: /' >&2
    done
}

# take: prints the next queue index (past the end once the queue is empty) and checks for foreign cs2.
take() {
    local fd i
    exec {fd}>>"$out/queue.lock"
    flock "$fd"
    i=$(<"$out/queue.next")
    echo $((i + 1)) >"$out/queue.next"
    warn_foreign_cs2
    exec {fd}>&-
    echo "$i"
}

if [ "$build" = 1 ]; then
    log "building once"
    CSS_E2E_HOME=$HOME1 "$HERE/run.sh" --build-only >"$out/build.log" 2>&1 || { log "build failed: $out/build.log"; exit 1; }
fi

lane_home() { if [ "$1" = 1 ]; then echo "$HOME1"; else echo "$HOME1-lane$1"; fi; }
for ((k = 2; k <= lanes; k++)); do
    h=$(lane_home "$k")
    mkdir -p "$h"
    for d in build pkg dl src; do
        [ -e "$HOME1/$d" ] || continue
        rm -rf "${h:?}/$d"
        cp -a --reflink=auto "$HOME1/$d" "$h/$d"
    done
done

# A free port in lane $1's range (empty if none).
lane_port() {
    local p
    for ((p = 28800 + 20 * ($1 - 1); p < 28800 + 20 * $1; p++)); do
        if ! ss -Hlnu "sport = :$p" | grep -q . && ! ss -Hlnt "sport = :$p" | grep -q .; then echo "$p"; return; fi
    done
}

# run_case LANE CASE LOG: one case in one lane; prints "rc seconds".
run_case() {
    local h start rc=0 port
    h=$(lane_home "$1")
    start=$SECONDS
    port=$(lane_port "$1")
    if [ -z "$port" ]; then
        echo "suite.sh: no free port in lane $1's range" >"$3"
        rc=1
    elif [ "$1" = 1 ]; then
        CSS_E2E_HOME=$h bash "$2" --no-build --port "$port" >"$3" 2>&1 || rc=$?
    else
        CSS_E2E_HOME=$h CSS_E2E_LOCK=$h.lock bash "$2" --no-build --port "$port" >"$3" 2>&1 || rc=$?
    fi
    echo "$rc $((SECONDS - start))"
}

# Each lane takes cases from the queue until it is empty; results go to $out/<case>.result as "lane rc seconds".
for ((k = 1; k <= lanes; k++)); do
    (
        while i=$(take) && [ "$i" -lt ${#queue[@]} ]; do
            name=$(basename "${queue[$i]}" .sh)
            log "lane $k: $name"
            echo "$k $(run_case "$k" "${queue[$i]}" "$out/$name.log")" >"$out/$name.result"
        done
    ) &
done
wait

failed=()
for c in "${cases[@]}"; do
    name=$(basename "$c" .sh)
    read -r _ rc _ <"$out/$name.result"
    [ "$rc" = 0 ] || failed+=("$c")
done
for c in "${failed[@]}"; do
    name=$(basename "$c" .sh)
    log "rerun alone: $name"
    warn_foreign_cs2
    run_case 1 "$c" "$out/$name.rerun.log" >"$out/$name.rerun"
done

status=0
{
    echo "| case | lane | exit | seconds | rerun exit | rerun seconds |"
    echo "|---|---|---|---|---|---|"
    for c in "${cases[@]}"; do
        name=$(basename "$c" .sh)
        read -r lane rc secs <"$out/$name.result"
        rerc="" resecs=""
        [ -f "$out/$name.rerun" ] && read -r rerc resecs <"$out/$name.rerun"
        [ "${rerc:-$rc}" = 0 ] || status=1
        echo "| $name | $lane | $rc | $secs | $rerc | $resecs |"
    done
    [ ! -s "$out/warnings.txt" ] || { echo; sed 's/^/Warning: /' "$out/warnings.txt"; }
} >"$out/summary.md"
cat "$out/summary.md"
log "summary: $out/summary.md"
exit $status
