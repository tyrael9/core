#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"

# Ratchet only the Core seams already migrated behind generic observers.
# Intentionally excluded until their own refactors are complete:
# Spell, PlayerAI, Group, World, ScriptMgr and Master.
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
    "src/game/Movement/MotionMaster.h"
    "src/game/Movement/MotionMaster.cpp"
    "src/game/Movement/PointMovementGenerator.h"
    "src/game/Movement/PointMovementGenerator.cpp"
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

# Movement correlation is a generic Core request identity and terminal value;
# Engine Action/Encounter identity must stay in the PlayerBots bridge.
movement_generic_files=(
    "$ROOT/src/game/Movement/MotionMaster.h"
    "$ROOT/src/game/Movement/MotionMaster.cpp"
    "$ROOT/src/game/Movement/PointMovementGenerator.h"
    "$ROOT/src/game/Movement/PointMovementGenerator.cpp"
    "$ROOT/src/game/AI/PlayerAI.h"
)
if grep -nE 'MovePointForEngine|EngineActionId|engineEncounterId|OnPointMovementResult|PlayerPointMovementResult|m_engineActionId|m_engineEncounterId|engineArrivalTolerance' "${movement_generic_files[@]}"; then
    echo "::error::Engine-specific movement correlation found in generic Core movement/AI APIs."
    exit 1
fi

# Item-use observation carries actor GUIDs and strong Core identities; the
# bridge resolves the actor on the owning Map thread and revalidates its binding.
item_use_observer_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE '(OnPlayerItemUse|NotifyPlayerItemUse)[A-Za-z]*[[:space:]]*\([[:space:]]*Player[[:space:]]*\*' "${item_use_observer_files[@]}"; then
    echo "::error::Item-use observer APIs must carry actor GUIDs, not borrowed Player pointers."
    exit 1
fi
echo "[CoreBoundary] PASS: item-use observer contracts carry actor GUIDs and Core identities."
if ! grep -q 'value.mapBindingGeneration=mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp" ||
   ! grep -q 'child.mapBindingGeneration=dispatch.mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp" ||
   ! grep -q 'player->GetMapBindingGeneration()==value.mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"; then
    echo "::error::Item-use correlation must capture, propagate and revalidate the Player Map binding generation."
    exit 1
fi
echo "[CoreBoundary] PASS: item-use correlation revalidates Player Map binding generation."


# Spell terminal reporting is value-only: the callback and notifier may not
# borrow Player/Spell objects or expose Engine action identity.
spell_terminal_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE 'OnPlayerSpellFinished[[:space:]]*\([[:space:]]*(Player|Spell)[[:space:]]*[*&]|NotifyPlayerSpellFinished[[:space:]]*\([[:space:]]*(Player|Spell)[[:space:]]*[*&]' "${spell_terminal_files[@]}"; then
    echo "::error::Spell terminal observer must carry value-only facts, not borrowed Core objects."
    exit 1
fi
if grep -nE 'NotifyPlayerSpellFinished[[:space:]]*\([[:space:]]*\*' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Spell finish must not pass live Core object references to observers."
    exit 1
fi

# Production Spell preparation is a copied value event. The borrowed callback
# is explicitly named as a simulator-only deferred-transaction compatibility
# seam; the PartyBot bridge must never subscribe to it or write into Spell.
prepare_observer_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE 'OnPlayerSpellPreparing[[:space:]]*[(][[:space:]]*(Player|Spell)[[:space:]]*[*&]' "${prepare_observer_files[@]}"; then
    echo "::error::Production Spell prepare observer must carry value-only facts."
    exit 1
fi
if grep -nE 'OnPlayerSpellPreparingLegacySimulator' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"; then
    echo "::error::Production PartyBot bridge subscribed to legacy borrowed prepare callback."
    exit 1
fi
if grep -nE 'SetPartyBotTraceCorrelation|OnPlayerSpellPreparingLegacySimulator' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"; then
    echo "::error::Production PartyBot bridge must not write correlation back into Core Spell."
    exit 1
fi
echo "[CoreBoundary] PASS: production Spell prepare observation is value-only and bridge-owned."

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
echo "[CoreBoundary] PASS: movement correlation uses generic Core identities and passive terminal observations."
# The owning-Map snapshot bridge must read Bot spell action identity only
# from its SpellRuntimeId-keyed correlation registry, never from Core Spell fields.
if grep -nE 'GetPartyBotTrace(ActionId|EncounterId|TargetGuid)|IsPartyBotTraceEngineAction' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"; then
    echo "::error::PartyBotMapObserver must source Spell action metadata from its bridge-owned correlation registry."
    exit 1
fi

echo "[CoreBoundary] PASS: Spell terminal observations contain values only and are not Bot-trace gated."
echo "[CoreBoundary] PASS: in-flight Heal action metadata is sourced from bridge-owned SpellRuntimeId correlation."
# The legacy deferred-cast transaction is a known Critical exception, not a
# reusable Core extension point. Lock its policy/state references to the three
# audited generic files so new Core call sites or policy modes fail review/CI.
legacy_spell_policy_pattern='PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|OnDirectDamageSpellCastPreImpactAuthorize|OnCrowdControlSpellCastPreImpactAuthorize|m_partyBotDeferred'
legacy_spell_policy_refs="$(grep -RIlE "$legacy_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
expected_legacy_spell_policy_refs=$'src/game/AI/PlayerAI.h\nsrc/game/Spells/Spell.cpp\nsrc/game/Spells/Spell.h'
if [[ "$legacy_spell_policy_refs" != "$expected_legacy_spell_policy_refs" ]]; then
    echo "::error::Deferred spell policy/state escaped its audited PlayerAI/Spell boundary."
    diff -u <(printf '%s\n' "$expected_legacy_spell_policy_refs") <(printf '%s\n' "$legacy_spell_policy_refs") || true
    exit 1
fi

# Spell's temporary Engine contract imports are also an explicit migration
# allow-list. PlayerAI must remain free of Engine headers.
spell_cpp_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.cpp" | sed -E 's#^"PlayerBots/Engine/([^"]+)"$#\1#' | sort || true)"
expected_spell_cpp_engine_includes=$'CrowdControlPolicy.h\nDirectHealImpactContract.h\nDirectHealThreatComponents.h'
spell_h_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.h" | sed -E 's#^"PlayerBots/Engine/([^"]+)"$#\1#' | sort || true)"
expected_spell_h_engine_includes=$'DirectDamageImpactContract.h\nDirectHealImpactContract.h'
if [[ "$spell_cpp_engine_includes" != "$expected_spell_cpp_engine_includes" ||
      "$spell_h_engine_includes" != "$expected_spell_h_engine_includes" ]] ||
   grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]([^">]*/)?PlayerBots/Engine/' "$ROOT/src/game/AI/PlayerAI.h"; then
    echo "::error::Unexpected Engine header dependency in the transitional Spell/PlayerAI boundary."
    exit 1
fi
echo "[CoreBoundary] PASS: deferred spell transaction remains confined to the audited Spell/PlayerAI boundary."
echo "[CoreBoundary] PASS: transitional Spell Engine imports match the explicit allow-list."

# Keep the borrowed prepare callback and Spell trace projection strictly
# confined to the documented simulator-compatibility files. The production
# observer remains value-only; no new Core or bridge call site may use this seam.
legacy_prepare_refs="$(grep -RIlE 'OnPlayerSpellPreparingLegacySimulator' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
expected_legacy_prepare_refs="$(printf '%s\n' \
    'src/game/Maps/MapRuntimeObserver.cpp' \
    'src/game/Maps/MapRuntimeObserver.h' \
    'src/game/PlayerBots/Engine/CoreCombatSimulator.cpp' \
    'src/game/Spells/Spell.cpp')"
if [[ "$legacy_prepare_refs" != "$expected_legacy_prepare_refs" ]]; then
    echo "::error::Borrowed simulator prepare callback escaped its explicit compatibility allow-list."
    diff -u <(printf '%s\n' "$expected_legacy_prepare_refs") <(printf '%s\n' "$legacy_prepare_refs") || true
    exit 1
fi
echo "[CoreBoundary] PASS: borrowed Spell prepare callback remains confined to the simulator compatibility seam."

spell_trace_writer_refs="$(grep -RIlE 'SetPartyBotTraceCorrelation[[:space:]]*[(]' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
expected_spell_trace_writer_refs="$(printf '%s\n' \
    'src/game/PlayerBots/Engine/CoreCombatSimulator.cpp' \
    'src/game/Spells/Spell.h')"
if [[ "$spell_trace_writer_refs" != "$expected_spell_trace_writer_refs" ]]; then
    echo "::error::Core Spell trace setter gained a writer outside the simulator compatibility fixture."
    diff -u <(printf '%s\n' "$expected_spell_trace_writer_refs") <(printf '%s\n' "$spell_trace_writer_refs") || true
    exit 1
fi
echo "[CoreBoundary] PASS: temporary Core Spell trace projection is written only by the simulator compatibility fixture."


echo "[CoreBoundary] Scope is intentionally partial; remaining generic Core touchpoints stay gated by CORE-BOUNDARY-AUDIT.md."
