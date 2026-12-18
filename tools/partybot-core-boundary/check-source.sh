#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"


# Simulator fixtures must not be part of the default production game library.
game_cmake="$ROOT/src/game/CMakeLists.txt"
mangosd_cmake="$ROOT/src/mangosd/CMakeLists.txt"
master_source="$ROOT/src/mangosd/Master.cpp"
script_mgr_header="$ROOT/src/game/ScriptMgr.h"
script_mgr_source="$ROOT/src/game/ScriptMgr.cpp"
simulator_runner="$ROOT/tools/partybot-simulator/run-ci.sh"
simulator_workflow="$ROOT/.github/workflows/partybot-core-build.yml"

# Simulator fixtures must not be part of the default production game library.
game_cmake="$ROOT/src/game/CMakeLists.txt"
mangosd_cmake="$ROOT/src/mangosd/CMakeLists.txt"
master_source="$ROOT/src/mangosd/Master.cpp"
script_mgr_header="$ROOT/src/game/ScriptMgr.h"
script_mgr_source="$ROOT/src/game/ScriptMgr.cpp"
simulator_runner="$ROOT/tools/partybot-simulator/run-ci.sh"
simulator_workflow="$ROOT/.github/workflows/partybot-core-build.yml"

if ! grep -Fq "option(BUILD_PARTYBOT_CORE_SIMULATOR" "$game_cmake" ||
   ! grep -A1 -F "option(BUILD_PARTYBOT_CORE_SIMULATOR" "$game_cmake" | grep -Fq "OFF"; then
    echo "::error::Core simulator build option must default OFF for production builds."
    exit 1
fi
simulator_source_block="$(sed -n '/^if(BUILD_PARTYBOT_CORE_SIMULATOR)/,/^endif()/p' "$game_cmake")"
for simulator_source in \
    CoreCombatSimulator.cpp \
    AuraScriptProcSimulator.cpp \
    NaturalMeleeDamageSimulator.cpp \
    NaturalSpellDamageSimulator.cpp \
    NaturalPeriodicDamageSimulator.cpp; do
    source_path="PlayerBots/Engine/$simulator_source"
    source_count="$(grep -Fc "$source_path" "$game_cmake" || true)"
    if [[ "$source_count" != "1" ]] || ! grep -Fq "$source_path" <<<"$simulator_source_block"; then
        echo "::error::$source_path must be compiled only inside BUILD_PARTYBOT_CORE_SIMULATOR."
        exit 1
    fi
done
if ! grep -Fq "target_compile_definitions(game PRIVATE PARTYBOT_CORE_SIMULATOR=1)" "$game_cmake"; then
    echo "::error::Simulator-only ScriptMgr fixture API must be enabled only on the opt-in game build."
    exit 1
fi
if ! grep -Fq "set(PARTYBOT_SIMULATOR_EXECUTABLE_NAME mangosd-simulator)" "$mangosd_cmake" ||
   ! grep -Fq "PRIVATE PARTYBOT_CORE_SIMULATOR=1" "$mangosd_cmake"; then
    echo "::error::The simulator must run through its separate non-installed mangosd-simulator host."
    exit 1
fi
production_mangosd_block="$(sed -n '/# The installed production daemon/,/# Trusted CI opts/p' "$mangosd_cmake")"
if grep -q "PARTYBOT_CORE_SIMULATOR" <<<"$production_mangosd_block"; then
    echo "::error::The installed production mangosd target must not receive simulator compile definitions."
    exit 1
fi
if ! grep -B1 -F "Script* ExchangeScript(uint32 scriptId, Script* replacement);" "$script_mgr_header" | grep -Fq "#ifdef PARTYBOT_CORE_SIMULATOR" ||
   ! grep -B1 -F "Script* ScriptMgr::ExchangeScript(uint32 scriptId, Script* replacement)" "$script_mgr_source" | grep -Fq "#ifdef PARTYBOT_CORE_SIMULATOR"; then
    echo "::error::ScriptMgr ExchangeScript must remain fenced by PARTYBOT_CORE_SIMULATOR."
    exit 1
fi
if ! grep -B1 -F '#include "PlayerBots/Engine/CoreCombatSimulator.h"' "$master_source" | grep -Fq "#ifdef PARTYBOT_CORE_SIMULATOR" ||
   ! grep -Fq "bool const partyBotSimulator = false;" "$master_source" ||
   ! grep -Fq "mangosd-simulator" "$simulator_runner" ||
   ! grep -Fq "BUILD_PARTYBOT_CORE_SIMULATOR=ON" "$simulator_workflow"; then
    echo "::error::Master simulator startup, Trusted runner and workflow must agree on the isolated simulator host."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator fixtures and ScriptMgr slot mutation are opt-in and the installed mangosd host stays simulator-free."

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
# The old Heal-only admission interface and deferred Core Spell transaction
# have been removed. Keep this boundary closed: policy stays in owning-Map Bot
# preflight, while ordinary Core owns cast/impact/GCD/resource/threat semantics.
retired_spell_policy_pattern='PlayerSpellCastAdmission|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|OnDirectDamageSpellCastPreImpactAuthorize|m_partyBotDeferred|SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission|PartyBotSpellAdmission|CapturePartyBotDeferred|IsPartyBotDeferred|CommitPartyBotDeferred|RejectPartyBotDeferred'
retired_spell_policy_refs="$(grep -RIlE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$retired_spell_policy_refs" ]]; then
    echo "::error::Retired spell-admission/deferred transaction symbols returned to game source."
    printf '%s\n' "$retired_spell_policy_refs"
    grep -RInE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' || true
    exit 1
fi
if [[ -e "$ROOT/src/game/AI/PlayerSpellCastAdmission.h" ]]; then
    echo "::error::The retired PlayerSpellCastAdmission capability header must remain deleted."
    exit 1
fi
echo "[CoreBoundary] PASS: no PlayerSpellCastAdmission API or deferred spell transaction remains in PlayerAI, Spell or PlayerBots."

spell_cpp_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.cpp" | sort || true)"
spell_h_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.h" | sort || true)"
if [[ -n "$spell_cpp_engine_includes" || -n "$spell_h_engine_includes" ]] ||
   grep -nE 'PartyBotEngine::|PlayerBots/Engine' "$ROOT/src/game/Spells/Spell.cpp" "$ROOT/src/game/Spells/Spell.h" ||
   grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]([^">]*/)?PlayerBots/Engine/' "$ROOT/src/game/AI/PlayerAI.h" ||
   grep -nF '#include "PlayerAI.h"' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Generic Spell must not depend on PlayerAI or PartyBot Engine contracts."
    exit 1
fi
echo "[CoreBoundary] PASS: generic Spell and PlayerAI are independent of PartyBot Engine headers/contracts."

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

# No alternate Spell transaction state or opaque handles may remain.
deferred_state_refs="$(grep -RIlE 'SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$deferred_state_refs" ]]; then
    echo "::error::Deferred Spell state must be completely absent from generic Core and simulator source."
    printf '%s\n' "$deferred_state_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: no deferred Spell state/handle remains in the Core source tree."
echo "[CoreBoundary] PASS: Spell public header and implementation contain no Engine contract imports."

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

# Shaman timed-Heal fixtures must exercise ordinary Core lifecycle.
# Keep their PlayerAI probes passive; no legacy deferred-admission adapter may
# return to the F57b/F57d rank fixtures.
simulator_spell_fixtures="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
f57b_fixture="$(sed -n '/F57b ordinary Core lifecycle:/,/F57c:/p' "$simulator_spell_fixtures")"
f57d_fixture="$(sed -n '/F57d ordinary Core lifecycle:/,/F56ak:/p' "$simulator_spell_fixtures")"
for fixture_name in F57b F57d; do
    fixture_body="$f57b_fixture"
    if [[ "$fixture_name" == "F57d" ]]; then
        fixture_body="$f57d_fixture"
    fi
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$fixture_body"; then
        echo "::error::$fixture_name must prove ordinary Core cast/interrupt lifecycle without the deferred-admission transaction."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: Shaman LHW rank fixtures use passive Core lifecycle observation, not deferred admission."

# The deleted-target projectile fixture needs a deterministic live-target control.
f54g_deleted_fixture="$(sed -n '/F54g deleted-target boundary:/,/F54n:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54g_deleted_fixture" ]] ||
   ! grep -q 'SPELL_ATTR_EX3_ALWAYS_HIT' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedAlwaysHitApplied' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedSavedRootAttributesEx3' <<< "$f54g_deleted_fixture"; then
    echo "::error::F54g deleted-target fixture must force the live control projectile to hit and restore the shared SpellEntry flags."
    exit 1
fi
echo "[CoreBoundary] PASS: F54g delayed-projectile control hit is deterministic and restores the DBC SpellEntry."

f54q_fixture="$(sed -n '/F54q: exercise ordinary Core timed-cast interruption/,/F54r:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54q_fixture" ]] ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls' <<< "$f54q_fixture" ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54q_fixture" ||
   ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$f54q_fixture" ||
   ! grep -q 'gcdCommittedAtPrepare' <<< "$f54q_fixture" ||
   ! grep -q 'gcdResetOnInterrupt' <<< "$f54q_fixture"; then
    echo "::error::F54q must use a passive lifecycle probe and ordinary Core timed-cast interruption, not deferred admission."
    exit 1
fi
echo "[CoreBoundary] PASS: F54q interruption uses ordinary Core timed-cast lifecycle without admission policy."

# Direct-Heal target relation belongs to the owning-Map Bot preflight.
# For a caster-target spell, a different injured member of the same Group must
# be rejected before an ordinary Core Spell is dispatched.
f54n_fixture="$(sed -n '/F54n: the first whole-action Complete case is Desperate Prayer/,/F54o:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54n_fixture" ]] ||
   ! grep -q 'f54nWrongRecipientRejected' <<< "$f54n_fixture" ||
   ! grep -q 'f54nOtherGroupRecipientGuid' <<< "$f54n_fixture" ||
   ! grep -q 'tank->GetGroup() == group.get()' <<< "$f54n_fixture" ||
   ! grep -q 'f54nSnapshot->FindMember(f54nOtherGroupRecipientGuid)' <<< "$f54n_fixture" ||
   ! grep -q 'f54nHealerAI->CanCastDirectHeal(' <<< "$f54n_fixture"; then
    echo "::error::F54n must prove the owning-Map Bot preflight rejects a non-caster same-Group target before Core dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: caster-target Heal recipient policy is enforced by owning-Map Bot preflight before Core dispatch."

# F56an recipient policy must run in the owning-Map Bot preflight, before Core dispatch.
# Anchor both markers to their standalone comments; the diagnostic log line
# repeats the start text and must not open a second sed range through the file tail.
f56an_fixture="$(sed -n '/^[[:space:]]*\/\/ F56an owning-Map Priest Bot direct-Heal preflight:$/,/^[[:space:]]*\/\/ F56ao:/p' "$simulator_spell_fixtures")"
if [[ -z "$f56an_fixture" ]] ||
   ! grep -q 'PartyBotAI' <<< "$f56an_fixture" ||
   ! grep -q 'CanCastDirectHeal' <<< "$f56an_fixture" ||
   ! grep -q 'EstimateSupportedInstantDirectHealThreat' <<< "$f56an_fixture" ||
   ! grep -q 'f56anCastTimeEstimateUnknown' <<< "$f56an_fixture" ||
   ! grep -q 'f56anNoCoreDispatch' <<< "$f56an_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|->CastSpell[[:space:]]*\(|DoCastSpell[[:space:]]*\(|StartDirectHeal[[:space:]]*\(' <<< "$f56an_fixture"; then
    echo "::error::F56an must use owning-Map PartyBotAI preflight, keep cast-time Heal estimation Unknown and dispatch no Core spell."
    exit 1
fi
echo "[CoreBoundary] PASS: F56an Group-recipient policy is checked by PartyBotAI before any Core spell dispatch."

# F54u cross-Map recipient lifecycle must use ordinary Core cast semantics.
# Preserve the real Map transfer and same-Group membership while forbidding
# the old admission adapter and its pre-impact policy callbacks.
f54u_fixture="$(sed -n '/F54u: an ordinary Core cast must lose an explicit recipient/,/^[[:space:]]*f54uPassed =/p' "$simulator_spell_fixtures")"
if [[ -z "$f54u_fixture" ]] ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNoAdmissionCapability' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNativeFailed' <<< "$f54u_fixture" ||
   ! grep -q 'f54uGcdRetainedAfterFailure' <<< "$f54u_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|destinationAdapter|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|f54uAdapter' <<< "$f54u_fixture"; then
    echo "::error::F54u must exercise ordinary Core cross-Map target-loss lifecycle with no deferred-admission adapter."
    exit 1
fi
echo "[CoreBoundary] PASS: F54u cross-Map target-loss fixture uses passive ordinary-Core lifecycle observation, not admission policy."

# F55b–F55d now use ordinary Core Spell semantics with passive value observers.
# The old Group/hostile-snapshot denial adapter must not return to these fixtures.
f55b_fixture="$(sed -n '/^[[:space:]]*\/\/ F55b: remove the caster from its real five-member Group/,/^[[:space:]]*\/\/ F55c: add a third live hostile reference/p' "$simulator_spell_fixtures")"
f55c_fixture="$(sed -n '/^[[:space:]]*\/\/ F55c: add a third live hostile reference/,/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/p' "$simulator_spell_fixtures")"
f55d_fixture="$(sed -n '/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/,/^[[:space:]]*\/\/ F54q: exercise ordinary Core timed-cast interruption/p' "$simulator_spell_fixtures")"
for fixture_name in F55b F55c F55d; do
    fixture_body="$f55b_fixture"
    case "$fixture_name" in
        F55c) fixture_body="$f55c_fixture" ;;
        F55d) fixture_body="$f55d_fixture" ;;
    esac
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmission|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|authorizeSkipped|terminalFailed|noEffects' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'CastSpell(healer, f54nDesperatePrayer, false)' <<< "$fixture_body" ||
       ! grep -q 'countPendingSpellEvent' <<< "$fixture_body" ||
       ! grep -qE 'terminalSucceeded|terminalSuccess' <<< "$fixture_body"; then
        echo "::error::$fixture_name must use ordinary Core Player::CastSpell and passive lifecycle observation; deferred admission/rejection assertions are forbidden."
        exit 1
    fi
done
if ! grep -q 'RemoveMember(f55bCasterGuid, GROUP_LEAVE)' <<< "$f55b_fixture" ||
   ! grep -q 'f55cLateReferenceAdded' <<< "$f55c_fixture" ||
   ! grep -q 'f55cThreatFanoutMatches' <<< "$f55c_fixture" ||
   ! grep -q 'f55dMutationApplied' <<< "$f55d_fixture" ||
   ! grep -q 'f55dThreatFanoutMatches' <<< "$f55d_fixture" ||
   ! grep -q 'f55eStableSnapshotAccepted' <<< "$f55d_fixture"; then
    echo "::error::F55b–F55d ordinary-Core Group/hostile-reference mutation and impact assertions are incomplete."
    exit 1
fi
echo "[CoreBoundary] PASS: F55b–F55d use passive ordinary-Core Heal lifecycle and no deferred admission adapter."

# The simulator must use the same passive ordinary-Core lifecycle as production.
if grep -nE 'dynamic_cast<.*Admission|std::is_base_of<.*Admission' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Simulator fixtures must not probe the retired admission capability."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator spell lifecycle probes are passive and use ordinary Core commands."

echo "[CoreBoundary] Scope is intentionally partial; remaining generic Core touchpoints stay gated by CORE-BOUNDARY-AUDIT.md."
 "$game_cmake" ||
   ! grep -qE '^[[:space:]]*"Build the opt-in Core-backed PartyBot simulator executable and fixtures" OFF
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
# The old Heal-only admission interface and deferred Core Spell transaction
# have been removed. Keep this boundary closed: policy stays in owning-Map Bot
# preflight, while ordinary Core owns cast/impact/GCD/resource/threat semantics.
retired_spell_policy_pattern='PlayerSpellCastAdmission|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|OnDirectDamageSpellCastPreImpactAuthorize|m_partyBotDeferred|SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission|PartyBotSpellAdmission|CapturePartyBotDeferred|IsPartyBotDeferred|CommitPartyBotDeferred|RejectPartyBotDeferred'
retired_spell_policy_refs="$(grep -RIlE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$retired_spell_policy_refs" ]]; then
    echo "::error::Retired spell-admission/deferred transaction symbols returned to game source."
    printf '%s\n' "$retired_spell_policy_refs"
    grep -RInE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' || true
    exit 1
fi
if [[ -e "$ROOT/src/game/AI/PlayerSpellCastAdmission.h" ]]; then
    echo "::error::The retired PlayerSpellCastAdmission capability header must remain deleted."
    exit 1
fi
echo "[CoreBoundary] PASS: no PlayerSpellCastAdmission API or deferred spell transaction remains in PlayerAI, Spell or PlayerBots."

spell_cpp_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.cpp" | sort || true)"
spell_h_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.h" | sort || true)"
if [[ -n "$spell_cpp_engine_includes" || -n "$spell_h_engine_includes" ]] ||
   grep -nE 'PartyBotEngine::|PlayerBots/Engine' "$ROOT/src/game/Spells/Spell.cpp" "$ROOT/src/game/Spells/Spell.h" ||
   grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]([^">]*/)?PlayerBots/Engine/' "$ROOT/src/game/AI/PlayerAI.h" ||
   grep -nF '#include "PlayerAI.h"' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Generic Spell must not depend on PlayerAI or PartyBot Engine contracts."
    exit 1
fi
echo "[CoreBoundary] PASS: generic Spell and PlayerAI are independent of PartyBot Engine headers/contracts."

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

# No alternate Spell transaction state or opaque handles may remain.
deferred_state_refs="$(grep -RIlE 'SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$deferred_state_refs" ]]; then
    echo "::error::Deferred Spell state must be completely absent from generic Core and simulator source."
    printf '%s\n' "$deferred_state_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: no deferred Spell state/handle remains in the Core source tree."
echo "[CoreBoundary] PASS: Spell public header and implementation contain no Engine contract imports."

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

# Shaman timed-Heal fixtures must exercise ordinary Core lifecycle.
# Keep their PlayerAI probes passive; no legacy deferred-admission adapter may
# return to the F57b/F57d rank fixtures.
simulator_spell_fixtures="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
f57b_fixture="$(sed -n '/F57b ordinary Core lifecycle:/,/F57c:/p' "$simulator_spell_fixtures")"
f57d_fixture="$(sed -n '/F57d ordinary Core lifecycle:/,/F56ak:/p' "$simulator_spell_fixtures")"
for fixture_name in F57b F57d; do
    fixture_body="$f57b_fixture"
    if [[ "$fixture_name" == "F57d" ]]; then
        fixture_body="$f57d_fixture"
    fi
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$fixture_body"; then
        echo "::error::$fixture_name must prove ordinary Core cast/interrupt lifecycle without the deferred-admission transaction."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: Shaman LHW rank fixtures use passive Core lifecycle observation, not deferred admission."

# The deleted-target projectile fixture needs a deterministic live-target control.
f54g_deleted_fixture="$(sed -n '/F54g deleted-target boundary:/,/F54n:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54g_deleted_fixture" ]] ||
   ! grep -q 'SPELL_ATTR_EX3_ALWAYS_HIT' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedAlwaysHitApplied' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedSavedRootAttributesEx3' <<< "$f54g_deleted_fixture"; then
    echo "::error::F54g deleted-target fixture must force the live control projectile to hit and restore the shared SpellEntry flags."
    exit 1
fi
echo "[CoreBoundary] PASS: F54g delayed-projectile control hit is deterministic and restores the DBC SpellEntry."

f54q_fixture="$(sed -n '/F54q: exercise ordinary Core timed-cast interruption/,/F54r:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54q_fixture" ]] ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls' <<< "$f54q_fixture" ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54q_fixture" ||
   ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$f54q_fixture" ||
   ! grep -q 'gcdCommittedAtPrepare' <<< "$f54q_fixture" ||
   ! grep -q 'gcdResetOnInterrupt' <<< "$f54q_fixture"; then
    echo "::error::F54q must use a passive lifecycle probe and ordinary Core timed-cast interruption, not deferred admission."
    exit 1
fi
echo "[CoreBoundary] PASS: F54q interruption uses ordinary Core timed-cast lifecycle without admission policy."

# Direct-Heal target relation belongs to the owning-Map Bot preflight.
# For a caster-target spell, a different injured member of the same Group must
# be rejected before an ordinary Core Spell is dispatched.
f54n_fixture="$(sed -n '/F54n: the first whole-action Complete case is Desperate Prayer/,/F54o:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54n_fixture" ]] ||
   ! grep -q 'f54nWrongRecipientRejected' <<< "$f54n_fixture" ||
   ! grep -q 'f54nOtherGroupRecipientGuid' <<< "$f54n_fixture" ||
   ! grep -q 'tank->GetGroup() == group.get()' <<< "$f54n_fixture" ||
   ! grep -q 'f54nSnapshot->FindMember(f54nOtherGroupRecipientGuid)' <<< "$f54n_fixture" ||
   ! grep -q 'f54nHealerAI->CanCastDirectHeal(' <<< "$f54n_fixture"; then
    echo "::error::F54n must prove the owning-Map Bot preflight rejects a non-caster same-Group target before Core dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: caster-target Heal recipient policy is enforced by owning-Map Bot preflight before Core dispatch."

# F56an recipient policy must run in the owning-Map Bot preflight, before Core dispatch.
# Anchor both markers to their standalone comments; the diagnostic log line
# repeats the start text and must not open a second sed range through the file tail.
f56an_fixture="$(sed -n '/^[[:space:]]*\/\/ F56an owning-Map Priest Bot direct-Heal preflight:$/,/^[[:space:]]*\/\/ F56ao:/p' "$simulator_spell_fixtures")"
if [[ -z "$f56an_fixture" ]] ||
   ! grep -q 'PartyBotAI' <<< "$f56an_fixture" ||
   ! grep -q 'CanCastDirectHeal' <<< "$f56an_fixture" ||
   ! grep -q 'EstimateSupportedInstantDirectHealThreat' <<< "$f56an_fixture" ||
   ! grep -q 'f56anCastTimeEstimateUnknown' <<< "$f56an_fixture" ||
   ! grep -q 'f56anNoCoreDispatch' <<< "$f56an_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|->CastSpell[[:space:]]*\(|DoCastSpell[[:space:]]*\(|StartDirectHeal[[:space:]]*\(' <<< "$f56an_fixture"; then
    echo "::error::F56an must use owning-Map PartyBotAI preflight, keep cast-time Heal estimation Unknown and dispatch no Core spell."
    exit 1
fi
echo "[CoreBoundary] PASS: F56an Group-recipient policy is checked by PartyBotAI before any Core spell dispatch."

# F54u cross-Map recipient lifecycle must use ordinary Core cast semantics.
# Preserve the real Map transfer and same-Group membership while forbidding
# the old admission adapter and its pre-impact policy callbacks.
f54u_fixture="$(sed -n '/F54u: an ordinary Core cast must lose an explicit recipient/,/^[[:space:]]*f54uPassed =/p' "$simulator_spell_fixtures")"
if [[ -z "$f54u_fixture" ]] ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNoAdmissionCapability' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNativeFailed' <<< "$f54u_fixture" ||
   ! grep -q 'f54uGcdRetainedAfterFailure' <<< "$f54u_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|destinationAdapter|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|f54uAdapter' <<< "$f54u_fixture"; then
    echo "::error::F54u must exercise ordinary Core cross-Map target-loss lifecycle with no deferred-admission adapter."
    exit 1
fi
echo "[CoreBoundary] PASS: F54u cross-Map target-loss fixture uses passive ordinary-Core lifecycle observation, not admission policy."

# F55b–F55d now use ordinary Core Spell semantics with passive value observers.
# The old Group/hostile-snapshot denial adapter must not return to these fixtures.
f55b_fixture="$(sed -n '/^[[:space:]]*\/\/ F55b: remove the caster from its real five-member Group/,/^[[:space:]]*\/\/ F55c: add a third live hostile reference/p' "$simulator_spell_fixtures")"
f55c_fixture="$(sed -n '/^[[:space:]]*\/\/ F55c: add a third live hostile reference/,/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/p' "$simulator_spell_fixtures")"
f55d_fixture="$(sed -n '/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/,/^[[:space:]]*\/\/ F54q: exercise ordinary Core timed-cast interruption/p' "$simulator_spell_fixtures")"
for fixture_name in F55b F55c F55d; do
    fixture_body="$f55b_fixture"
    case "$fixture_name" in
        F55c) fixture_body="$f55c_fixture" ;;
        F55d) fixture_body="$f55d_fixture" ;;
    esac
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmission|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|authorizeSkipped|terminalFailed|noEffects' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'CastSpell(healer, f54nDesperatePrayer, false)' <<< "$fixture_body" ||
       ! grep -q 'countPendingSpellEvent' <<< "$fixture_body" ||
       ! grep -qE 'terminalSucceeded|terminalSuccess' <<< "$fixture_body"; then
        echo "::error::$fixture_name must use ordinary Core Player::CastSpell and passive lifecycle observation; deferred admission/rejection assertions are forbidden."
        exit 1
    fi
done
if ! grep -q 'RemoveMember(f55bCasterGuid, GROUP_LEAVE)' <<< "$f55b_fixture" ||
   ! grep -q 'f55cLateReferenceAdded' <<< "$f55c_fixture" ||
   ! grep -q 'f55cThreatFanoutMatches' <<< "$f55c_fixture" ||
   ! grep -q 'f55dMutationApplied' <<< "$f55d_fixture" ||
   ! grep -q 'f55dThreatFanoutMatches' <<< "$f55d_fixture" ||
   ! grep -q 'f55eStableSnapshotAccepted' <<< "$f55d_fixture"; then
    echo "::error::F55b–F55d ordinary-Core Group/hostile-reference mutation and impact assertions are incomplete."
    exit 1
fi
echo "[CoreBoundary] PASS: F55b–F55d use passive ordinary-Core Heal lifecycle and no deferred admission adapter."

# The simulator must use the same passive ordinary-Core lifecycle as production.
if grep -nE 'dynamic_cast<.*Admission|std::is_base_of<.*Admission' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Simulator fixtures must not probe the retired admission capability."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator spell lifecycle probes are passive and use ordinary Core commands."

echo "[CoreBoundary] Scope is intentionally partial; remaining generic Core touchpoints stay gated by CORE-BOUNDARY-AUDIT.md."
 "$game_cmake"; then
    echo "::error::Core simulator build option must default OFF for production builds."
    exit 1
fi
simulator_source_block="$(sed -n '/^if(BUILD_PARTYBOT_CORE_SIMULATOR)/,/^endif()/p' "$game_cmake")"
for simulator_source in \
    CoreCombatSimulator.cpp \
    AuraScriptProcSimulator.cpp \
    NaturalMeleeDamageSimulator.cpp \
    NaturalSpellDamageSimulator.cpp \
    NaturalPeriodicDamageSimulator.cpp; do
    source_path="PlayerBots/Engine/$simulator_source"
    source_count="$(grep -Fc "$source_path" "$game_cmake" || true)"
    if [[ "$source_count" != "1" ]] ||
       ! grep -Fq "$source_path" <<<"$simulator_source_block"; then
        echo "::error::$source_path must be compiled only inside BUILD_PARTYBOT_CORE_SIMULATOR."
        exit 1
    fi
done
if ! grep -Fq 'target_compile_definitions(game PRIVATE PARTYBOT_CORE_SIMULATOR=1)' "$game_cmake"; then
    echo "::error::Simulator-only ScriptMgr fixture API must be enabled only on the opt-in game build."
    exit 1
fi
if ! grep -Fq 'set(PARTYBOT_SIMULATOR_EXECUTABLE_NAME mangosd-simulator)' "$mangosd_cmake" ||
   ! grep -Fq 'PRIVATE PARTYBOT_CORE_SIMULATOR=1' "$mangosd_cmake"; then
    echo "::error::The simulator must run through its separate non-installed mangosd-simulator host."
    exit 1
fi
production_mangosd_block="$(sed -n '/# The installed production daemon/,/# Trusted CI opts/p' "$mangosd_cmake")"
if grep -q 'PARTYBOT_CORE_SIMULATOR' <<<"$production_mangosd_block"; then
    echo "::error::The installed production mangosd target must not receive simulator compile definitions."
    exit 1
fi
if ! grep -B1 -Fq 'Script* ExchangeScript(uint32 scriptId, Script* replacement);' "$script_mgr_header" ||
   ! grep -B1 -Fq 'Script* ScriptMgr::ExchangeScript(uint32 scriptId, Script* replacement)' "$script_mgr_source"; then
    echo "::error::ScriptMgr ExchangeScript must remain fenced by PARTYBOT_CORE_SIMULATOR."
    exit 1
fi
if ! grep -Fq '#ifdef PARTYBOT_CORE_SIMULATOR' "$master_source" ||
   ! grep -Fq 'mangosd-simulator' "$simulator_runner" ||
   ! grep -Fq 'BUILD_PARTYBOT_CORE_SIMULATOR=ON' "$simulator_workflow"; then
    echo "::error::Master simulator startup, Trusted runner and workflow must agree on the isolated simulator host."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator fixtures and ScriptMgr slot mutation are opt-in and the installed mangosd host stays simulator-free."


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
# The old Heal-only admission interface and deferred Core Spell transaction
# have been removed. Keep this boundary closed: policy stays in owning-Map Bot
# preflight, while ordinary Core owns cast/impact/GCD/resource/threat semantics.
retired_spell_policy_pattern='PlayerSpellCastAdmission|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|OnDirectDamageSpellCastPreImpactAuthorize|m_partyBotDeferred|SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission|PartyBotSpellAdmission|CapturePartyBotDeferred|IsPartyBotDeferred|CommitPartyBotDeferred|RejectPartyBotDeferred'
retired_spell_policy_refs="$(grep -RIlE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$retired_spell_policy_refs" ]]; then
    echo "::error::Retired spell-admission/deferred transaction symbols returned to game source."
    printf '%s\n' "$retired_spell_policy_refs"
    grep -RInE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' || true
    exit 1
fi
if [[ -e "$ROOT/src/game/AI/PlayerSpellCastAdmission.h" ]]; then
    echo "::error::The retired PlayerSpellCastAdmission capability header must remain deleted."
    exit 1
fi
echo "[CoreBoundary] PASS: no PlayerSpellCastAdmission API or deferred spell transaction remains in PlayerAI, Spell or PlayerBots."

spell_cpp_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.cpp" | sort || true)"
spell_h_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.h" | sort || true)"
if [[ -n "$spell_cpp_engine_includes" || -n "$spell_h_engine_includes" ]] ||
   grep -nE 'PartyBotEngine::|PlayerBots/Engine' "$ROOT/src/game/Spells/Spell.cpp" "$ROOT/src/game/Spells/Spell.h" ||
   grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]([^">]*/)?PlayerBots/Engine/' "$ROOT/src/game/AI/PlayerAI.h" ||
   grep -nF '#include "PlayerAI.h"' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Generic Spell must not depend on PlayerAI or PartyBot Engine contracts."
    exit 1
fi
echo "[CoreBoundary] PASS: generic Spell and PlayerAI are independent of PartyBot Engine headers/contracts."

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

# No alternate Spell transaction state or opaque handles may remain.
deferred_state_refs="$(grep -RIlE 'SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$deferred_state_refs" ]]; then
    echo "::error::Deferred Spell state must be completely absent from generic Core and simulator source."
    printf '%s\n' "$deferred_state_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: no deferred Spell state/handle remains in the Core source tree."
echo "[CoreBoundary] PASS: Spell public header and implementation contain no Engine contract imports."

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

# Shaman timed-Heal fixtures must exercise ordinary Core lifecycle.
# Keep their PlayerAI probes passive; no legacy deferred-admission adapter may
# return to the F57b/F57d rank fixtures.
simulator_spell_fixtures="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
f57b_fixture="$(sed -n '/F57b ordinary Core lifecycle:/,/F57c:/p' "$simulator_spell_fixtures")"
f57d_fixture="$(sed -n '/F57d ordinary Core lifecycle:/,/F56ak:/p' "$simulator_spell_fixtures")"
for fixture_name in F57b F57d; do
    fixture_body="$f57b_fixture"
    if [[ "$fixture_name" == "F57d" ]]; then
        fixture_body="$f57d_fixture"
    fi
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$fixture_body"; then
        echo "::error::$fixture_name must prove ordinary Core cast/interrupt lifecycle without the deferred-admission transaction."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: Shaman LHW rank fixtures use passive Core lifecycle observation, not deferred admission."

# The deleted-target projectile fixture needs a deterministic live-target control.
f54g_deleted_fixture="$(sed -n '/F54g deleted-target boundary:/,/F54n:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54g_deleted_fixture" ]] ||
   ! grep -q 'SPELL_ATTR_EX3_ALWAYS_HIT' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedAlwaysHitApplied' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedSavedRootAttributesEx3' <<< "$f54g_deleted_fixture"; then
    echo "::error::F54g deleted-target fixture must force the live control projectile to hit and restore the shared SpellEntry flags."
    exit 1
fi
echo "[CoreBoundary] PASS: F54g delayed-projectile control hit is deterministic and restores the DBC SpellEntry."

f54q_fixture="$(sed -n '/F54q: exercise ordinary Core timed-cast interruption/,/F54r:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54q_fixture" ]] ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls' <<< "$f54q_fixture" ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54q_fixture" ||
   ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$f54q_fixture" ||
   ! grep -q 'gcdCommittedAtPrepare' <<< "$f54q_fixture" ||
   ! grep -q 'gcdResetOnInterrupt' <<< "$f54q_fixture"; then
    echo "::error::F54q must use a passive lifecycle probe and ordinary Core timed-cast interruption, not deferred admission."
    exit 1
fi
echo "[CoreBoundary] PASS: F54q interruption uses ordinary Core timed-cast lifecycle without admission policy."

# Direct-Heal target relation belongs to the owning-Map Bot preflight.
# For a caster-target spell, a different injured member of the same Group must
# be rejected before an ordinary Core Spell is dispatched.
f54n_fixture="$(sed -n '/F54n: the first whole-action Complete case is Desperate Prayer/,/F54o:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54n_fixture" ]] ||
   ! grep -q 'f54nWrongRecipientRejected' <<< "$f54n_fixture" ||
   ! grep -q 'f54nOtherGroupRecipientGuid' <<< "$f54n_fixture" ||
   ! grep -q 'tank->GetGroup() == group.get()' <<< "$f54n_fixture" ||
   ! grep -q 'f54nSnapshot->FindMember(f54nOtherGroupRecipientGuid)' <<< "$f54n_fixture" ||
   ! grep -q 'f54nHealerAI->CanCastDirectHeal(' <<< "$f54n_fixture"; then
    echo "::error::F54n must prove the owning-Map Bot preflight rejects a non-caster same-Group target before Core dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: caster-target Heal recipient policy is enforced by owning-Map Bot preflight before Core dispatch."

# F56an recipient policy must run in the owning-Map Bot preflight, before Core dispatch.
# Anchor both markers to their standalone comments; the diagnostic log line
# repeats the start text and must not open a second sed range through the file tail.
f56an_fixture="$(sed -n '/^[[:space:]]*\/\/ F56an owning-Map Priest Bot direct-Heal preflight:$/,/^[[:space:]]*\/\/ F56ao:/p' "$simulator_spell_fixtures")"
if [[ -z "$f56an_fixture" ]] ||
   ! grep -q 'PartyBotAI' <<< "$f56an_fixture" ||
   ! grep -q 'CanCastDirectHeal' <<< "$f56an_fixture" ||
   ! grep -q 'EstimateSupportedInstantDirectHealThreat' <<< "$f56an_fixture" ||
   ! grep -q 'f56anCastTimeEstimateUnknown' <<< "$f56an_fixture" ||
   ! grep -q 'f56anNoCoreDispatch' <<< "$f56an_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|->CastSpell[[:space:]]*\(|DoCastSpell[[:space:]]*\(|StartDirectHeal[[:space:]]*\(' <<< "$f56an_fixture"; then
    echo "::error::F56an must use owning-Map PartyBotAI preflight, keep cast-time Heal estimation Unknown and dispatch no Core spell."
    exit 1
fi
echo "[CoreBoundary] PASS: F56an Group-recipient policy is checked by PartyBotAI before any Core spell dispatch."

# F54u cross-Map recipient lifecycle must use ordinary Core cast semantics.
# Preserve the real Map transfer and same-Group membership while forbidding
# the old admission adapter and its pre-impact policy callbacks.
f54u_fixture="$(sed -n '/F54u: an ordinary Core cast must lose an explicit recipient/,/^[[:space:]]*f54uPassed =/p' "$simulator_spell_fixtures")"
if [[ -z "$f54u_fixture" ]] ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNoAdmissionCapability' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNativeFailed' <<< "$f54u_fixture" ||
   ! grep -q 'f54uGcdRetainedAfterFailure' <<< "$f54u_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|destinationAdapter|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|f54uAdapter' <<< "$f54u_fixture"; then
    echo "::error::F54u must exercise ordinary Core cross-Map target-loss lifecycle with no deferred-admission adapter."
    exit 1
fi
echo "[CoreBoundary] PASS: F54u cross-Map target-loss fixture uses passive ordinary-Core lifecycle observation, not admission policy."

# F55b–F55d now use ordinary Core Spell semantics with passive value observers.
# The old Group/hostile-snapshot denial adapter must not return to these fixtures.
f55b_fixture="$(sed -n '/^[[:space:]]*\/\/ F55b: remove the caster from its real five-member Group/,/^[[:space:]]*\/\/ F55c: add a third live hostile reference/p' "$simulator_spell_fixtures")"
f55c_fixture="$(sed -n '/^[[:space:]]*\/\/ F55c: add a third live hostile reference/,/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/p' "$simulator_spell_fixtures")"
f55d_fixture="$(sed -n '/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/,/^[[:space:]]*\/\/ F54q: exercise ordinary Core timed-cast interruption/p' "$simulator_spell_fixtures")"
for fixture_name in F55b F55c F55d; do
    fixture_body="$f55b_fixture"
    case "$fixture_name" in
        F55c) fixture_body="$f55c_fixture" ;;
        F55d) fixture_body="$f55d_fixture" ;;
    esac
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmission|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|authorizeSkipped|terminalFailed|noEffects' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'CastSpell(healer, f54nDesperatePrayer, false)' <<< "$fixture_body" ||
       ! grep -q 'countPendingSpellEvent' <<< "$fixture_body" ||
       ! grep -qE 'terminalSucceeded|terminalSuccess' <<< "$fixture_body"; then
        echo "::error::$fixture_name must use ordinary Core Player::CastSpell and passive lifecycle observation; deferred admission/rejection assertions are forbidden."
        exit 1
    fi
done
if ! grep -q 'RemoveMember(f55bCasterGuid, GROUP_LEAVE)' <<< "$f55b_fixture" ||
   ! grep -q 'f55cLateReferenceAdded' <<< "$f55c_fixture" ||
   ! grep -q 'f55cThreatFanoutMatches' <<< "$f55c_fixture" ||
   ! grep -q 'f55dMutationApplied' <<< "$f55d_fixture" ||
   ! grep -q 'f55dThreatFanoutMatches' <<< "$f55d_fixture" ||
   ! grep -q 'f55eStableSnapshotAccepted' <<< "$f55d_fixture"; then
    echo "::error::F55b–F55d ordinary-Core Group/hostile-reference mutation and impact assertions are incomplete."
    exit 1
fi
echo "[CoreBoundary] PASS: F55b–F55d use passive ordinary-Core Heal lifecycle and no deferred admission adapter."

# The simulator must use the same passive ordinary-Core lifecycle as production.
if grep -nE 'dynamic_cast<.*Admission|std::is_base_of<.*Admission' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Simulator fixtures must not probe the retired admission capability."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator spell lifecycle probes are passive and use ordinary Core commands."

echo "[CoreBoundary] Scope is intentionally partial; remaining generic Core touchpoints stay gated by CORE-BOUNDARY-AUDIT.md."
