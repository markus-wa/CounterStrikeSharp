#!/usr/bin/env bash
# Fails when core code reads entities through the SDK's compiled CEntityIdentity (its size, handle offset and class name
# baked in at build time) instead of the entity layouts in the Resolution Report (src/core/entity_lookup.h, ADR-0007).
#   eng/layouts/entity-reads-guard.sh    (CI runs it in build_linux; comment lines are skipped)
# On Linux the link guard (eng/tier0/link-guard.sh) also catches CHandle::Get and the other SDK inlines that call
# CEntitySystem::GetEntityIdentity, which the core no longer defines.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
calls='GetEntityInstance|GetEntityIdentity|GetRefEHandle|GetEntityIndex|GetEntityHandle|GetClassname|GetBaseEntity|FromPackedInt'
found=$(grep -rnE "\b($calls)\(|\bm_h\w*\(\)\s*(\.|->)\s*Get\(" "$root/src" --include='*.cpp' --include='*.h' |
    grep -vE '^[^:]+:[0-9]+:\s*//' | sed "s|^$root/||" || true)
if [ -n "$found" ]; then
    while IFS= read -r line; do
        echo "::error::Compiled entity read: $line. Use src/core/entity_lookup.h (ByIndex, ByHandle, HandleOf, DesignerNameOf)."
    done <<< "$found"
    exit 1
fi
echo "entity reads guard: no compiled CEntityIdentity reads in src/."
