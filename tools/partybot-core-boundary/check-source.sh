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

# Action correlation must live in the bridge/simulator registry, never on Core Spell.
spell_trace_coupling_refs="$(grep -RIlE 'm_partyBotTrace|GetPartyBotTrace|IsPartyBotTrace|SetPartyBotTraceCorrelation|OnPlayerSpellPreparingLegacySimulator|NotifyPlayerSpellPreparingLegacySimulator' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$spell_trace_coupling_refs" ]]; then
    echo "::error::Bot trace identity or borrowed prepare callback escaped Core Spell."
    printf '%s\n' "$spell_trace_coupling_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: Core Spell has no Bot trace identity and no borrowed prepare callback."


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
# reusable Core extension point. Its opt-in policy surface belongs to a separate
# capability, never the generic PlayerAI base; remaining state/dispatch stays
# confined to the audited Spell implementation and opaque header handle.
legacy_spell_policy_pattern='PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|OnDirectDamageSpellCastPreImpactAuthorize|m_partyBotDeferred|m_deferredCastState'
legacy_spell_policy_refs="$(grep -RIlE "$legacy_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
expected_legacy_spell_policy_refs="$(printf '%s\n' 'src/game/AI/PlayerSpellCastAdmission.h' 'src/game/Spells/Spell.cpp' 'src/game/Spells/Spell.h')"
if [[ "$legacy_spell_policy_refs" != "$expected_legacy_spell_policy_refs" ]]; then
    echo "::error::Deferred spell policy/state escaped its optional capability and audited Spell boundary."
    diff -u <(printf '%s\n' "$expected_legacy_spell_policy_refs") <(printf '%s\n' "$legacy_spell_policy_refs") || true
    exit 1
fi

# The optional capability must stay independent of the generic PlayerAI and
# PartyBot implementation details; Core Spell is its only runtime consumer.
admission_capability="$ROOT/src/game/AI/PlayerSpellCastAdmission.h"
if [[ ! -f "$admission_capability" ]] ||
   ! grep -qE '^class PlayerSpellCastAdmission([[:space:]]|$)' "$admission_capability" ||
   ! grep -q 'enum class PlayerSpellCastAdmissionPolicy' "$admission_capability"; then
    echo "::error::PlayerSpellCastAdmission must remain a standalone optional capability."
    exit 1
fi
if grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]([^">]*(PlayerAI|PlayerBots|Engine)[^">]*)[>"]|:[[:space:]]*public[[:space:]]+PlayerAI|PlayerAI[[:space:]]*[*&]' "$admission_capability"; then
    echo "::error::Optional spell-admission capability must not depend on PlayerAI or Engine/PartyBot headers."
    exit 1
fi
if grep -nE 'PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize' "$ROOT/src/game/AI/PlayerAI.h"; then
    echo "::error::Generic PlayerAI must not regain deferred spell-admission policy hooks."
    exit 1
fi
echo "[CoreBoundary] PASS: optional spell-admission capability is separate from generic PlayerAI."

# Spell's temporary Engine contract imports are also an explicit migration
# allow-list. PlayerAI must remain free of Engine headers.
spell_cpp_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.cpp" | sed -E 's#^"PlayerBots/Engine/([^"]+)"$#\1#' | sort || true)"
expected_spell_cpp_engine_includes=$'DirectHealImpactContract.h\nDirectHealThreatComponents.h'
spell_h_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.h" | sed -E 's#^"PlayerBots/Engine/([^"]+)"$#\1#' | sort || true)"
expected_spell_h_engine_includes=''
if [[ "$spell_cpp_engine_includes" != "$expected_spell_cpp_engine_includes" ||
      "$spell_h_engine_includes" != "$expected_spell_h_engine_includes" ]] ||
   grep -nE 'PartyBotEngine::|PlayerBots/Engine' "$ROOT/src/game/Spells/Spell.h" ||
   grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]([^">]*/)?PlayerBots/Engine/' "$ROOT/src/game/AI/PlayerAI.h"; then
    echo "::error::Unexpected Engine header dependency in the transitional Spell/PlayerAI boundary."
    exit 1
fi
echo "[CoreBoundary] PASS: deferred spell transaction remains confined to the audited Spell/PlayerAI boundary."
spell_deferred_state_allocations="$(grep -c 'm_deferredCastState.reset(new SpellDeferredCastState())' "$ROOT/src/game/Spells/Spell.cpp" || true)"
if [[ "$spell_deferred_state_allocations" != "1" ]]; then
    echo "::error::Deferred Spell state must be allocated only for the remaining legacy direct-Heal admission branch."
    exit 1
fi
if ! grep -qF 'return m_deferredCastState && m_deferredCastState->effectsRequested;' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Deferred Spell admission predicate must be null-safe and must read the stored request flag directly."
    exit 1
fi
echo "[CoreBoundary] PASS: deferred Spell state is allocated only on the explicit legacy direct-Heal admission."

# Crowd Control no longer has a generic Spell deferred-admission or pre-impact
# authorization path. Its exact live target and reservation checks run in the
# owning Bot's CanCast/Start preflight before ordinary Core DoCastSpell.
cc_deferred_symbols='DeferCrowdControlEffectsUntilImpact|OnCrowdControlSpellCastPreImpactAuthorize|crowdControlEffectsRequested|CapturePartyBotDeferredCrowdControl|IsPartyBotDeferredCrowdControl|IsSafePartyBotDeferredCrowdControl'
if grep -nE "$cc_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Crowd Control must stay outside the generic Core deferred Spell transaction."
    exit 1
fi
echo "[CoreBoundary] PASS: Crowd Control uses ordinary Core casts with owning-Map preflight."

# The owning-Map CC preflight must retain the exact static Polymorph profile;
# the old generic Spell shape gate was moved here rather than weakened.
cc_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
for cc_profile_fact in \
    'spell->Effect[1] != SPELL_EFFECT_APPLY_AURA' \
    'spell->EffectApplyAuraName[1] != SPELL_AURA_TRANSFORM' \
    'spell->Effect[2] != SPELL_EFFECT_DISPEL_MECHANIC' \
    'spell->EffectImplicitTargetA[2] != TARGET_UNIT_ENEMY' \
    'spell->EffectRadiusIndex[2] != 0' \
    'spell->EffectChainTarget[2] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$cc_profile_fact" "$cc_preflight"; then
        echo "::error::PartyBotAI CC preflight lost a required static Polymorph profile constraint: $cc_profile_fact"
        exit 1
    fi
done
echo "[CoreBoundary] PASS: owning-Map CC preflight enforces the exact reagent-free Polymorph profile."
if grep -nE 'm_partyBotDeferred|m_deferredCastState' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::CoreCombatSimulator must validate deferred Spell behavior through runtime outcomes, not private Spell storage."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator does not inspect private deferred Spell state."

# Direct-damage DBC policy belongs to the owning-Map PartyBot preflight.
# Spell's remaining helper is limited to cast-instance and resolved-target facts.
direct_damage_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
if ! grep -qF 'IsSupportedPartyBotDirectDamageSpellProfile(spell)' "$direct_damage_preflight"; then
    echo "::error::Direct-damage DBC profile must be checked by PartyBotAI before ordinary Core dispatch."
    exit 1
fi
for direct_damage_profile_fact in \
    'spell->ScriptId != 0' \
    'spell->speed != 0.0f' \
    '!spell->IsDirectDamageSpell()' \
    'spell->IsReflectableSpell()' \
    'spell->IsAreaOfEffectSpell()' \
    'spell->CanTriggerWeaponProcs()' \
    'spell->HasDirectThreatIncreaseEffect()' \
    'spell->EquippedItemClass != -1' \
    'spell->Effect[0] != SPELL_EFFECT_SCHOOL_DAMAGE' \
    'spell->EffectImplicitTargetA[0] != TARGET_UNIT_ENEMY' \
    'spell->EffectChainTarget[0] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$direct_damage_profile_fact" "$direct_damage_preflight"; then
        echo "::error::PartyBotAI direct-damage profile lost a static SpellEntry constraint: $direct_damage_profile_fact"
        exit 1
    fi
done
# Direct-damage DBC/profile and tactical races belong exclusively to the owning-Map
# PartyBot dispatch preflight. Generic PlayerAI/Spell must not retain a second
# direct-damage admission, target-shape, context-capture or pre-impact path.
direct_damage_deferred_symbols='DeferDirectDamageEffectsUntilImpact|OnDirectDamageSpellCastPreImpactAuthorize|directDamageEffectsRequested|CapturePartyBotDeferredDirectDamageImpactContext|IsPartyBotDeferredDirectDamageImpactContextCurrent|IsSafePartyBotDeferredDirectDamageShape|PartyBotDeferredDirectDamage'
if grep -nE "$direct_damage_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Direct damage must use ordinary Core casts after owning-Map Engine preflight; legacy deferred hooks are forbidden."
    exit 1
fi
echo "[CoreBoundary] PASS: direct damage has no generic Core deferred-admission or pre-impact policy path."

# Engine evaluation can age between selection and execution. Direct-damage
# dispatch must rebuild a fresh owning-Map snapshot and use it for every
# snapshot/time-dependent decision before ordinary Core DoCastSpell.
start_direct_damage="$(sed -n '/^bool PartyBotAI::StartDirectDamage(/,/^}/p' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp")"
if ! grep -qF 'InvalidateSnapshot()' <<< "$start_direct_damage" ||
   ! grep -qF 'PartySnapshotBuilder::GetOrBuild(' <<< "$start_direct_damage" ||
   ! grep -qF 'DecisionContext dispatchContext(' <<< "$start_direct_damage" ||
   ! grep -qF 'CanCastDirectDamage(' <<< "$start_direct_damage" ||
   ! grep -qF 'AssessThreatImpactBudget(' <<< "$start_direct_damage" ||
   ! grep -qF 'ReserveDirectDamageThreatRows(' <<< "$start_direct_damage" ||
   ! grep -qF 'DoCastSpell(hostile, spell)' <<< "$start_direct_damage"; then
    echo "::error::Direct damage must rebuild and consume a fresh owning-Map snapshot before ordinary Core dispatch."
    exit 1
fi
if grep -nE 'context\.(snapshot|nowMs)' <<< "$start_direct_damage"; then
    echo "::error::StartDirectDamage must not reuse the Engine-evaluation snapshot or time after the final dispatch refresh."
    exit 1
fi
echo "[CoreBoundary] PASS: direct-damage target/MainTank/CC/ThreatBudget and Group/Raid binding consume a fresh owning-Map snapshot before ordinary Core DoCastSpell."

# The remaining implementation-private deferred state is Heal-only.
# Keep its declaration/opaque handle confined to generic Core Spell itself;
# PlayerAI supplies only the legacy Heal admission policy, while direct damage
# uses ordinary Core casts and passive SpellRuntimeId observations.
deferred_state_refs="$(grep -RIlE 'SpellDeferredCastState|m_deferredCastState' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
expected_deferred_state_refs='src/game/Spells/Spell.cpp
src/game/Spells/Spell.h'
if [[ "$deferred_state_refs" != "$expected_deferred_state_refs" ]]; then
    echo "::error::SpellDeferredCastState must remain an implementation-private Spell.cpp detail with only an opaque Spell.h handle."
    diff -u <(printf '%s' "$expected_deferred_state_refs") <(printf '%s' "$deferred_state_refs") || true
    exit 1
fi
echo "[CoreBoundary] PASS: deferred Spell storage is referenced only by Spell.cpp and its opaque Spell.h handle."
echo "[CoreBoundary] PASS: Spell public header is free of Engine contracts; implementation imports match the explicit allow-list."


# Engine actions consume spell correlation through the host contract, not the concrete
# PartyBot Map observer implementation. The host performs actor/current-Map/lifetime
# validation before consulting its private SpellRuntimeId registry.
cancel_action="$ROOT/src/game/PlayerBots/Engine/CancelOwnCastAction.h"
if grep -nE 'PartyBotMapObserver\.h|CopyPartyBotSpellActionCorrelation|^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]Map\.h[">]' "$cancel_action"; then
    echo "::error::CancelOwnCastAction must use CoreActionRuntime and must not depend on the concrete Map observer registry."
    exit 1
fi
if ! grep -q 'CopySpellActionCorrelation' "$ROOT/src/game/PlayerBots/Engine/CoreActionRuntime.h" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   ! grep -q 'GetLifetimeGeneration' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Spell correlation host adapter is missing its typed value contract or current Map/lifetime validation."
    exit 1
fi
echo "[CoreBoundary] PASS: Engine cancel action obtains SpellRuntimeId correlation through its host interface."

# The simulator host is also a CoreActionRuntime implementation. Keep it on
# the same typed, current-Map correlation contract instead of silently falling
# back to CoreActionRuntime's fail-closed default.
simulator_runtime="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if ! grep -q 'bool CopySpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'currentMap->GetLifetimeGeneration()' "$simulator_runtime"; then
    echo "::error::SimulatorCoreActionRuntime must resolve SpellRuntimeId correlation through the bridge and validate the current Map lifetime."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator CoreActionRuntime resolves Spell correlation through the current-Map bridge contract."

echo "[CoreBoundary] Scope is intentionally partial; remaining generic Core touchpoints stay gated by CORE-BOUNDARY-AUDIT.md."
src/game/AI/PlayerSpellCastAdmission.h\nsrc/game/Spells/Spell.cpp\nsrc/game/Spells/Spell.h'
if [[ "$legacy_spell_policy_refs" != "$expected_legacy_spell_policy_refs" ]]; then
    echo "::error::Deferred spell policy/state escaped its optional capability and audited Spell boundary."
    diff -u <(printf '%s\n' "$expected_legacy_spell_policy_refs") <(printf '%s\n' "$legacy_spell_policy_refs") || true
    exit 1
fi

# The capability must remain optional and independent of PlayerAI/PartyBot
# implementation details. Core Spell is the sole consumer of this seam.
admission_capability="$ROOT/src/game/AI/PlayerSpellCastAdmission.h"
if [[ ! -f "$admission_capability" ]] ||
   ! grep -qE '^class PlayerSpellCastAdmission([[:space:]]|$)' "$admission_capability" ||
   ! grep -q 'enum class PlayerSpellCastAdmissionPolicy' "$admission_capability" ||
   grep -nE 'PlayerAI|PartyBot|partybot|PlayerBots/Engine' "$admission_capability"; then
    echo "::error::PlayerSpellCastAdmission must remain a standalone optional capability, not a generic PlayerAI/PartyBot API."
    exit 1
fi
if grep -nE 'PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize' "$ROOT/src/game/AI/PlayerAI.h"; then
    echo "::error::Generic PlayerAI must not regain deferred spell-admission policy hooks."
    exit 1
fi
echo "[CoreBoundary] PASS: optional spell-admission capability is separate from generic PlayerAI."

# Spell's temporary Engine contract imports are also an explicit migration
# allow-list. PlayerAI must remain free of Engine headers.
spell_cpp_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.cpp" | sed -E 's#^"PlayerBots/Engine/([^"]+)"$#\1#' | sort || true)"
expected_spell_cpp_engine_includes=$'DirectHealImpactContract.h\nDirectHealThreatComponents.h'
spell_h_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.h" | sed -E 's#^"PlayerBots/Engine/([^"]+)"$#\1#' | sort || true)"
expected_spell_h_engine_includes=''
if [[ "$spell_cpp_engine_includes" != "$expected_spell_cpp_engine_includes" ||
      "$spell_h_engine_includes" != "$expected_spell_h_engine_includes" ]] ||
   grep -nE 'PartyBotEngine::|PlayerBots/Engine' "$ROOT/src/game/Spells/Spell.h" ||
   grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]([^">]*/)?PlayerBots/Engine/' "$ROOT/src/game/AI/PlayerAI.h"; then
    echo "::error::Unexpected Engine header dependency in the transitional Spell/PlayerAI boundary."
    exit 1
fi
echo "[CoreBoundary] PASS: deferred spell transaction remains confined to the audited Spell/PlayerAI boundary."
spell_deferred_state_allocations="$(grep -c 'm_deferredCastState.reset(new SpellDeferredCastState())' "$ROOT/src/game/Spells/Spell.cpp" || true)"
if [[ "$spell_deferred_state_allocations" != "1" ]]; then
    echo "::error::Deferred Spell state must be allocated only for the remaining legacy direct-Heal admission branch."
    exit 1
fi
if ! grep -qF 'return m_deferredCastState && m_deferredCastState->effectsRequested;' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Deferred Spell admission predicate must be null-safe and must read the stored request flag directly."
    exit 1
fi
echo "[CoreBoundary] PASS: deferred Spell state is allocated only on the explicit legacy direct-Heal admission."

# Crowd Control no longer has a generic Spell deferred-admission or pre-impact
# authorization path. Its exact live target and reservation checks run in the
# owning Bot's CanCast/Start preflight before ordinary Core DoCastSpell.
cc_deferred_symbols='DeferCrowdControlEffectsUntilImpact|OnCrowdControlSpellCastPreImpactAuthorize|crowdControlEffectsRequested|CapturePartyBotDeferredCrowdControl|IsPartyBotDeferredCrowdControl|IsSafePartyBotDeferredCrowdControl'
if grep -nE "$cc_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Crowd Control must stay outside the generic Core deferred Spell transaction."
    exit 1
fi
echo "[CoreBoundary] PASS: Crowd Control uses ordinary Core casts with owning-Map preflight."

# The owning-Map CC preflight must retain the exact static Polymorph profile;
# the old generic Spell shape gate was moved here rather than weakened.
cc_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
for cc_profile_fact in \
    'spell->Effect[1] != SPELL_EFFECT_APPLY_AURA' \
    'spell->EffectApplyAuraName[1] != SPELL_AURA_TRANSFORM' \
    'spell->Effect[2] != SPELL_EFFECT_DISPEL_MECHANIC' \
    'spell->EffectImplicitTargetA[2] != TARGET_UNIT_ENEMY' \
    'spell->EffectRadiusIndex[2] != 0' \
    'spell->EffectChainTarget[2] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$cc_profile_fact" "$cc_preflight"; then
        echo "::error::PartyBotAI CC preflight lost a required static Polymorph profile constraint: $cc_profile_fact"
        exit 1
    fi
done
echo "[CoreBoundary] PASS: owning-Map CC preflight enforces the exact reagent-free Polymorph profile."
if grep -nE 'm_partyBotDeferred|m_deferredCastState' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::CoreCombatSimulator must validate deferred Spell behavior through runtime outcomes, not private Spell storage."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator does not inspect private deferred Spell state."

# Direct-damage DBC policy belongs to the owning-Map PartyBot preflight.
# Spell's remaining helper is limited to cast-instance and resolved-target facts.
direct_damage_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
if ! grep -qF 'IsSupportedPartyBotDirectDamageSpellProfile(spell)' "$direct_damage_preflight"; then
    echo "::error::Direct-damage DBC profile must be checked by PartyBotAI before ordinary Core dispatch."
    exit 1
fi
for direct_damage_profile_fact in \
    'spell->ScriptId != 0' \
    'spell->speed != 0.0f' \
    '!spell->IsDirectDamageSpell()' \
    'spell->IsReflectableSpell()' \
    'spell->IsAreaOfEffectSpell()' \
    'spell->CanTriggerWeaponProcs()' \
    'spell->HasDirectThreatIncreaseEffect()' \
    'spell->EquippedItemClass != -1' \
    'spell->Effect[0] != SPELL_EFFECT_SCHOOL_DAMAGE' \
    'spell->EffectImplicitTargetA[0] != TARGET_UNIT_ENEMY' \
    'spell->EffectChainTarget[0] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$direct_damage_profile_fact" "$direct_damage_preflight"; then
        echo "::error::PartyBotAI direct-damage profile lost a static SpellEntry constraint: $direct_damage_profile_fact"
        exit 1
    fi
done
# Direct-damage DBC/profile and tactical races belong exclusively to the owning-Map
# PartyBot dispatch preflight. Generic PlayerAI/Spell must not retain a second
# direct-damage admission, target-shape, context-capture or pre-impact path.
direct_damage_deferred_symbols='DeferDirectDamageEffectsUntilImpact|OnDirectDamageSpellCastPreImpactAuthorize|directDamageEffectsRequested|CapturePartyBotDeferredDirectDamageImpactContext|IsPartyBotDeferredDirectDamageImpactContextCurrent|IsSafePartyBotDeferredDirectDamageShape|PartyBotDeferredDirectDamage'
if grep -nE "$direct_damage_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Direct damage must use ordinary Core casts after owning-Map Engine preflight; legacy deferred hooks are forbidden."
    exit 1
fi
echo "[CoreBoundary] PASS: direct damage has no generic Core deferred-admission or pre-impact policy path."

# Engine evaluation can age between selection and execution. Direct-damage
# dispatch must rebuild a fresh owning-Map snapshot and use it for every
# snapshot/time-dependent decision before ordinary Core DoCastSpell.
start_direct_damage="$(sed -n '/^bool PartyBotAI::StartDirectDamage(/,/^}/p' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp")"
if ! grep -qF 'InvalidateSnapshot()' <<< "$start_direct_damage" ||
   ! grep -qF 'PartySnapshotBuilder::GetOrBuild(' <<< "$start_direct_damage" ||
   ! grep -qF 'DecisionContext dispatchContext(' <<< "$start_direct_damage" ||
   ! grep -qF 'CanCastDirectDamage(' <<< "$start_direct_damage" ||
   ! grep -qF 'AssessThreatImpactBudget(' <<< "$start_direct_damage" ||
   ! grep -qF 'ReserveDirectDamageThreatRows(' <<< "$start_direct_damage" ||
   ! grep -qF 'DoCastSpell(hostile, spell)' <<< "$start_direct_damage"; then
    echo "::error::Direct damage must rebuild and consume a fresh owning-Map snapshot before ordinary Core dispatch."
    exit 1
fi
if grep -nE 'context\.(snapshot|nowMs)' <<< "$start_direct_damage"; then
    echo "::error::StartDirectDamage must not reuse the Engine-evaluation snapshot or time after the final dispatch refresh."
    exit 1
fi
echo "[CoreBoundary] PASS: direct-damage target/MainTank/CC/ThreatBudget and Group/Raid binding consume a fresh owning-Map snapshot before ordinary Core DoCastSpell."

# The remaining implementation-private deferred state is Heal-only.
# Keep its declaration/opaque handle confined to generic Core Spell itself;
# PlayerAI supplies only the legacy Heal admission policy, while direct damage
# uses ordinary Core casts and passive SpellRuntimeId observations.
deferred_state_refs="$(grep -RIlE 'SpellDeferredCastState|m_deferredCastState' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
expected_deferred_state_refs='src/game/Spells/Spell.cpp
src/game/Spells/Spell.h'
if [[ "$deferred_state_refs" != "$expected_deferred_state_refs" ]]; then
    echo "::error::SpellDeferredCastState must remain an implementation-private Spell.cpp detail with only an opaque Spell.h handle."
    diff -u <(printf '%s' "$expected_deferred_state_refs") <(printf '%s' "$deferred_state_refs") || true
    exit 1
fi
echo "[CoreBoundary] PASS: deferred Spell storage is referenced only by Spell.cpp and its opaque Spell.h handle."
echo "[CoreBoundary] PASS: Spell public header is free of Engine contracts; implementation imports match the explicit allow-list."


# Engine actions consume spell correlation through the host contract, not the concrete
# PartyBot Map observer implementation. The host performs actor/current-Map/lifetime
# validation before consulting its private SpellRuntimeId registry.
cancel_action="$ROOT/src/game/PlayerBots/Engine/CancelOwnCastAction.h"
if grep -nE 'PartyBotMapObserver\.h|CopyPartyBotSpellActionCorrelation|^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]Map\.h[">]' "$cancel_action"; then
    echo "::error::CancelOwnCastAction must use CoreActionRuntime and must not depend on the concrete Map observer registry."
    exit 1
fi
if ! grep -q 'CopySpellActionCorrelation' "$ROOT/src/game/PlayerBots/Engine/CoreActionRuntime.h" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   ! grep -q 'GetLifetimeGeneration' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Spell correlation host adapter is missing its typed value contract or current Map/lifetime validation."
    exit 1
fi
echo "[CoreBoundary] PASS: Engine cancel action obtains SpellRuntimeId correlation through its host interface."

# The simulator host is also a CoreActionRuntime implementation. Keep it on
# the same typed, current-Map correlation contract instead of silently falling
# back to CoreActionRuntime's fail-closed default.
simulator_runtime="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if ! grep -q 'bool CopySpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'currentMap->GetLifetimeGeneration()' "$simulator_runtime"; then
    echo "::error::SimulatorCoreActionRuntime must resolve SpellRuntimeId correlation through the bridge and validate the current Map lifetime."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator CoreActionRuntime resolves Spell correlation through the current-Map bridge contract."

echo "[CoreBoundary] Scope is intentionally partial; remaining generic Core touchpoints stay gated by CORE-BOUNDARY-AUDIT.md."
