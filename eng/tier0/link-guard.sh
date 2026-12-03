#!/usr/bin/env bash
# Fails when the core has a NEEDED entry on libtier0.so or imports any symbol that libc, libstdc++, libm, libgcc_s,
# libpthread and libdl do not define. A tier0 export that Valve removes or re-mangles would stop the dynamic linker from
# loading the core, and SDK header code adds imports silently (g_bUpdateStringTokenDatabase, Jul 2026): every tier0
# symbol is defined in-tree instead (src/core/tier0_shim.h, src/core/tier0_linux.cpp).
#   eng/tier0/link-guard.sh [BUILD_DIR]    (default: the repo's build/; Linux, after the core is built; CI runs it in build_linux)
# Checked: the NEEDED entries, and the core's undefined dynamic symbols that carry no version (tier0 re-exports many
# system ones), weak ones included: without the NEEDED entry a reference still binds to the already-loaded libtier0.so,
# and a weak one turns into a null call when Valve drops the export. Only crt's own weak references are left out.
# shortcut: Linux only; the Windows core's imports (dumpbin /imports) get the same check with the delay-load ticket (E10).
set -euo pipefail
export LC_ALL=C

root=$(cd "$(dirname "$0")/../.." && pwd)
build=${1:-$root/build}
core="$build/addons/counterstrikesharp/bin/linuxsteamrt64/counterstrikesharp.so"
[ -f "$core" ] || { echo "No core at $core: build it first." >&2; exit 2; }

system=$(for lib in libc.so.6 libstdc++.so.6 libm.so.6 libgcc_s.so.1 libpthread.so.0 libdl.so.2; do
    # A library that doesn't resolve must stop the script: its symbols would all read as new tier0 imports.
    nm -D --defined-only "$(${CXX:-c++} -print-file-name=$lib)" | awk '{ sub(/@.*/, "", $NF); print $NF }' || exit 2
done | sort -u)
imported=$(nm -D --undefined-only "$core" |
    awk '$2 !~ /@/ && $2 !~ /^(__gmon_start__|_ITM_(de)?registerTMCloneTable)$/ { print $2 }' | sort -u |
    comm -23 - <(echo "$system"))

named() { local d; d=$(c++filt "$1"); [ "$d" = "$1" ] && echo "$1" || echo "$1 ($d)"; }

status=0
if readelf -d "$core" | grep -q 'NEEDED.*\[libtier0\.so\]'; then
    echo "::error::The core has a NEEDED entry on libtier0.so. Drop libtier0.so from the link (makefiles/linux.base.cmake)."
    status=1
fi
for sym in $imported; do
    case "$sym" in
        # Not tier0: the SDK's compiled entity lookup, deliberately left undefined (src/core/entity_system_linux.cpp).
        *13CEntitySystem17GetEntityIdentity*)
            echo "::error::Compiled entity read $(named "$sym"), through CHandle::Get, GetEntityInstance or the like. Use src/core/entity_lookup.h (ByIndex, ByHandle, HandleOf, DesignerNameOf)." ;;
        *)
            echo "::error::New tier0 import $(named "$sym"). Define it in-tree: a row of src/core/tier0_shim.h or own code in src/core/tier0_linux.cpp." ;;
    esac
    # What `ld -y` would say: the objects that reference it, the core's own and the SDK's static libraries'.
    find "$build/CMakeFiles/counterstrikesharp.dir" -name '*.o' -print0 |
        xargs -0 nm -A --undefined-only "$root"/libraries/hl2sdk-cs2/lib/linux64/*.a |
        awk -v s="$sym" '$NF == s { sub(/:[^:]*$/, "", $1); print "  referenced by " $1 }' | sed "s| $root/| |" || true
    status=1
done
[ $status -eq 0 ] && echo "tier0 link guard: no NEEDED libtier0.so, no tier0 imports."
exit $status
