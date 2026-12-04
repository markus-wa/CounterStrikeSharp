#!/usr/bin/env bash
# Runs e2e cases unattended and writes one summary table, so a whole suite needs nobody watching it.
#
#   eng/e2e/suite.sh [--lanes N] [--no-build] [--out DIR] [CASE...]
#
#   CASE        Case names (tier0) or paths (eng/e2e/cases/tier0.sh). Default: every eng/e2e/cases/*.sh.
#   --lanes N   Run N cases at a time (default 1). Lane 1 uses CSS_E2E_HOME (default ~/.cache/cssharp-e2e) and
#               CSS_E2E_LOCK as set; lane K uses CSS_E2E_HOME-laneK and its own lock, seeded from lane 1's build,
#               package and downloads by reflink copy (run.sh creates each lane's server copy itself).
#   --no-build  Reuse this worktree's staged package; otherwise build it once (run.sh --build-only) first.
#   --out DIR   Logs and summary (default $CSS_E2E_HOME/suites/<timestamp>): <case>.log per run, summary.md.
#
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
        -h|--help) sed -n '2,15p' "$0"; exit 0 ;;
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
mkdir -p "$out"
log() { echo "[suite $(date +%T)] $*" >&2; }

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

# run_case LANE CASE LOG: one case in one lane; prints "rc seconds".
run_case() {
    local h start rc=0
    h=$(lane_home "$1")
    start=$SECONDS
    if [ "$1" = 1 ]; then
        CSS_E2E_HOME=$h bash "$2" --no-build >"$3" 2>&1 || rc=$?
    else
        CSS_E2E_HOME=$h CSS_E2E_LOCK=$h.lock bash "$2" --no-build >"$3" 2>&1 || rc=$?
    fi
    echo "$rc $((SECONDS - start))"
}

# Each lane takes every lanes-th case, one after another; results go to $out/<case>.result as "lane rc seconds".
for ((k = 1; k <= lanes; k++)); do
    (
        for ((i = k - 1; i < ${#cases[@]}; i += lanes)); do
            name=$(basename "${cases[$i]}" .sh)
            log "lane $k: $name"
            echo "$k $(run_case "$k" "${cases[$i]}" "$out/$name.log")" >"$out/$name.result"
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
} >"$out/summary.md"
cat "$out/summary.md"
log "summary: $out/summary.md"
exit $status
