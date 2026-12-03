#!/usr/bin/env bash
# Fails when the core imports a tier0 symbol that is not in eng/tier0/imports.txt, or when a listed symbol is no longer
# imported. A tier0 export that Valve removes or re-mangles stops the dynamic linker from loading the core, and SDK
# header code adds imports silently (g_bUpdateStringTokenDatabase, Jul 2026). The list only ever shrinks.
#   eng/tier0/link-guard.sh [BUILD_DIR]    (default: the repo's build/; Linux, after the core is built; CI runs it in build_linux)
# Checked: the core's undefined dynamic symbols that carry no version, minus those that libc, libstdc++, libm, libgcc_s,
# libpthread and libdl define (tier0 re-exports many of them). Weak references (crt's __gmon_start__, _ITM_*) can't fail
# a load.
# shortcut: Linux only; the Windows core's imports (dumpbin /imports) get the same check with the delay-load ticket (E10).
set -euo pipefail
export LC_ALL=C

root=$(cd "$(dirname "$0")/../.." && pwd)
list="$root/eng/tier0/imports.txt"
build=${1:-$root/build}
core="$build/addons/counterstrikesharp/bin/linuxsteamrt64/counterstrikesharp.so"
[ -f "$core" ] || { echo "No core at $core: build it first." >&2; exit 2; }

system=$(for lib in libc.so.6 libstdc++.so.6 libm.so.6 libgcc_s.so.1 libpthread.so.0 libdl.so.2; do
    # A library that doesn't resolve must stop the script: its symbols would all read as new tier0 imports.
    nm -D --defined-only "$(${CXX:-c++} -print-file-name=$lib)" | awk '{ sub(/@.*/, "", $NF); print $NF }' || exit 2
done | sort -u)
imported=$(nm -D --undefined-only "$core" | awk '$1 == "U" && $2 !~ /@/ { print $2 }' | sort -u |
    comm -23 - <(echo "$system"))
allowed=$(sed '/^#/d; /^$/d' "$list" | sort -u)

named() { local d; d=$(c++filt "$1"); [ "$d" = "$1" ] && echo "$1" || echo "$1 ($d)"; }

status=0
for sym in $(comm -23 <(echo "$imported") <(echo "$allowed")); do
    echo "::error::New tier0 import $(named "$sym"). Define it in-tree instead of importing it from libtier0.so."
    # What `ld -y` would say: the objects that reference it, the core's own and the SDK's static libraries'.
    find "$build/CMakeFiles/counterstrikesharp.dir" -name '*.o' -print0 |
        xargs -0 nm -A --undefined-only "$root"/libraries/hl2sdk-cs2/lib/linux64/*.a |
        awk -v s="$sym" '$NF == s { sub(/:[^:]*$/, "", $1); print "  referenced by " $1 }' | sed "s| $root/| |" || true
    status=1
done
for sym in $(comm -13 <(echo "$imported") <(echo "$allowed")); do
    echo "::error::$(named "$sym") is no longer imported: remove it from the list (eng/tier0/imports.txt)."
    status=1
done
[ $status -eq 0 ] && echo "tier0 link guard: $(echo "$imported" | grep -c .) imports, all listed in eng/tier0/imports.txt."
exit $status
