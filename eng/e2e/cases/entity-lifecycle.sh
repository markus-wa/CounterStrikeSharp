#!/usr/bin/env bash
# End-to-end case for cssharp.entity/lifecycle-events (Bindings: CGameEntitySystem_AddListenerEntity,
# CGameEntitySystem_RemoveListenerEntity). The valid case is the smoke suite's entity listener tests (ListenerTests).
#
#   eng/e2e/cases/entity-lifecycle.sh [run.sh options...]     e.g. --no-build
#
# killed: AddListenerEntity's Linux signature is blank (Kill Switch): only lifecycle-events is disabled, the entity
#         Layout self-tests are reported not run instead of staying pending, only the smoke tests that need entity
#         listeners fail, and the server stays up.
# Exits non-zero if any case fails; each case's output dir is printed by run.sh.
set -uo pipefail

run=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/run.sh

not_run=()
for key in 'sizeof\(CEntityIdentity\), CEntityIdentity::m_EHandle' 'CPlayerPawnComponent::m_pPawn' 'CBaseEntity::m_nSubclassID\.m_pVData'; do
    not_run+=(--expect-log "Layout self-test not run: $key \(cssharp\.entity/lifecycle-events is disabled\)")
done
# The smoke tests that need entity listeners fail, and no other.
only_listener_tests_failed='[ -s smoke-failed.txt ] && ! grep -vE "ListenerTests\.(EntityListeners|NamedEntity|NameLookup)|EntityListenerMapChangeTests" smoke-failed.txt'

echo "== entity-lifecycle: blank CGameEntitySystem_AddListenerEntity"
"$run" "$@" --exec css_engine_features \
    --gamedata-jq '.CGameEntitySystem_AddListenerEntity.signatures.linux = ""' \
    --expect-log 'Bindings for build [^:]+: 1 of [0-9]+ failed: CGameEntitySystem_AddListenerEntity \(disabled by gamedata\)' \
    --expect-log 'Engine Features for build [^:]+: [0-9]+ of [0-9]+ available, 1 disabled:' \
    --expect-log '^ +cssharp\.entity/lifecycle-events disabled \(CGameEntitySystem_AddListenerEntity: disabled by gamedata\)' \
    "${not_run[@]}" \
    --expect-no-log 'Layout self-test passed: sizeof\(CEntityIdentity\)' \
    --check "$only_listener_tests_failed" ||
    status=1

exit "${status:-0}"
