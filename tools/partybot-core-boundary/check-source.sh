#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"

# Ratchet only the Core seams already migrated behind generic observers.
# Intentionally excluded until their own refactors are complete:
# Spell, PlayerAI, Movement, Group, World, ScriptMgr and Master.
generic_core_files=(
    "src/game/Maps/Map.cpp"
    "src/game/Maps/Map.h"
    "src/game/Maps/MapManager.cpp"
    "src/game/Maps/MapRuntimeObserver.h"
    "src/game/Maps/MapRuntimeObserver.cpp"
    "src/game/Objects/Unit.cpp"
    "src/game/Objects/Player.cpp"
    "src/game/AI/PlayerDamageObserver.h"
    "src/game/AI/PlayerDamageObserver.cpp"
    "src/game/Objects/SpellCaster.cpp"
)

for relative_path in "${generic_core_files[@]}"; do
    source_file="$ROOT/$relative_path"
    if [[ ! -f "$source_file" ]]; then
        echo "::error::Missing audited Core boundary file: $relative_path"
        exit 1
    fi

    if grep -nE '(^|[^[:alnum:]_])PartyBot([[:alnum:]_]|$)|partybot|PartyCoordinator|m_partyBot|^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"][^">]*(PlayerBots|Engine)/' "$source_file"; then
        echo "::error::PartyBot/Engine coupling found in migrated generic Core file: $relative_path"
        exit 1
    fi
done

# Item-use ownership was moved behind passive MapRuntimeObserver events. Keep
# Bot correlation helpers out of generic Spell and PlayerAI APIs even while
# their separate deferred-spell/admission work remains under audit.
item_use_generic_files=(
    "src/game/Spells/Spell.h"
    "src/game/Spells/Spell.cpp"
    "src/game/AI/PlayerAI.h"
    "src/game/AI/PlayerAI.cpp"
)
for relative_path in "${item_use_generic_files[@]}"; do
    source_file="$ROOT/$relative_path"
    if grep -nE 'PartyBotItemUse|HasPartyBotItemUseCorrelation|GetPartyBotItemUse|OnItemUse(Preparing|ChildPreparing|SlotSkipped|DispatchComplete|ChildFinished|Mutation)' "$source_file"; then
        echo "::error::Bot-specific item-use correlation found in generic Core API: $relative_path"
        exit 1
    fi
done

# The observer contracts must stay passive: no action admission, authorization,
# pre-impact policy or Engine action identity is allowed in these generic APIs.
observer_headers=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/AI/PlayerDamageObserver.h"
)
if grep -nE 'PartyBot|partybot|PartyCoordinator|ActionId|EncounterId|EngineAction|Admission|Authorize|PreImpact' "${observer_headers[@]}"; then
    echo "::error::A generic Core observer contract contains Bot/Engine policy or identity."
    exit 1
fi

echo "[CoreBoundary] PASS: migrated generic Map/Player/Unit/observer/SpellCaster seams contain no PartyBot policy dependency."
echo "[CoreBoundary] PASS: item-use correlation remains outside generic Spell/PlayerAI APIs."
echo "[CoreBoundary] Scope is intentionally partial; remaining generic Core touchpoints stay gated by CORE-BOUNDARY-AUDIT.md."
