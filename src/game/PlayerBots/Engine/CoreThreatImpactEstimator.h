#ifndef MANGOS_PARTYBOT_CORE_THREAT_IMPACT_ESTIMATOR_H
#define MANGOS_PARTYBOT_CORE_THREAT_IMPACT_ESTIMATOR_H

#include "Creature.h"
#include "HostileRefManager.h"
#include "Player.h"
#include "PlayerBots/Engine/PartySnapshot.h"
#include "PlayerBots/Engine/DirectHealThreatComponents.h"
#include "PlayerBots/Engine/ThreatImpact.h"
#include "SpellMgr.h"
#include "ThreatManager.h"
#include "Unit.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace PartyBotEngine {

// Estimate one applied, spell-less direct-damage component using the same
// Core threat multiplier and ThreatCalcHelper used by Unit::DealDamage ->
// Unit::AddThreat -> ThreatManager::addThreat. The caller must pass damage
// already applied by Core (or a clearly identified upper bound), not base or
// tooltip damage. This component is intentionally Unknown as a whole action:
// procs, pet-owner reference side effects and other action threat paths must
// be enumerated before an Action may promote it to Complete.
inline ThreatImpactEstimate EstimateAppliedDirectDamageComponent(
    Unit* threatOwner, Creature* hostile, std::uint32_t appliedDamage,
    SpellSchoolMask schoolMask, std::uint32_t snapshotEpoch,
    ThreatImpactBound bound = ThreatImpactBound::Exact)
{
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = snapshotEpoch;
    estimate.reason = "direct_damage_component_only";

    if (!snapshotEpoch || !threatOwner || !hostile ||
        !threatOwner->IsAlive() || !hostile->IsAlive() ||
        !threatOwner->IsInMap(hostile) || threatOwner == hostile ||
        !hostile->CanHaveThreatList()) {
        estimate.reason = "direct_damage_component_missing_or_ineligible_core_state";
        return estimate;
    }

    float const rawThreat = static_cast<float>(appliedDamage) *
        sSpellMgr.GetSpellThreatMultiplier(nullptr);
    if (!std::isfinite(rawThreat) || rawThreat < 0.0f) {
        estimate.reason = "direct_damage_component_invalid_core_multiplier";
        return estimate;
    }

    // This is the same calculation called by ThreatManager::addThreat with
    // pVictim == threatOwner. It includes the actor's Core threat modifiers.
    float const threatPoints = ThreatCalcHelper::CalcThreat(
        threatOwner, rawThreat, false, schoolMask, nullptr);
    if (!std::isfinite(threatPoints) || threatPoints < 0.0f) {
        estimate.reason = "direct_damage_component_invalid_core_threat";
        return estimate;
    }

    ThreatImpactEntry impact;
    impact.threatOwnerGuid = threatOwner->GetObjectGuid().GetRawValue();
    impact.hostileGuid = hostile->GetObjectGuid().GetRawValue();
    impact.threatPoints = threatPoints;
    impact.source = ThreatImpactSource::DirectDamage;
    impact.bound = bound;
    estimate.impacts.push_back(impact);
    return estimate;
}

// A bounded pre-cast estimate for one single-hostile direct magic-damage
// spell. It deliberately requires no active Aura holders on either actor and
// no spell proc/script/child paths; richer combat states stay Unknown.
// A SpellEntry's reflectable bit is not itself a reflection: Core resolves
// reflection against the target's live Aura state. The separate pre-impact
// admission gate requires the exact TargetInfo row to be an unreflected hit,
// so a reflect result can never authorize this outbound damage estimate.
// The damage bound uses Core's maximum effect-value calculation, then compares
// ordinary and critical Core damage. Threat is projected through the same spell
// multiplier and ThreatCalcHelper used by the eventual DealDamage path.
struct DirectDamageThreatUpperBound
{
    ThreatImpactEstimate threatImpact;
    std::uint32_t maxAppliedDamage = 0;
};

inline DirectDamageThreatUpperBound EstimateSupportedDirectDamageThreatUpperBound(
    Unit* threatOwner, Creature* hostile, SpellEntry const* spellInfo,
    std::uint32_t snapshotEpoch, std::uint32_t reservationDurationMs = 15000u)
{
    DirectDamageThreatUpperBound result;
    ThreatImpactEstimate& estimate = result.threatImpact;
    estimate.snapshotEpoch = snapshotEpoch;
    estimate.reason = "direct_damage_spell_upper_bound_unresolved";

    if (!snapshotEpoch || !reservationDurationMs || !threatOwner || !hostile ||
        !threatOwner->IsPlayer() || !threatOwner->IsAlive() || !hostile->IsAlive() ||
        !threatOwner->IsInMap(hostile) || threatOwner->GetMapId() != hostile->GetMapId() ||
        threatOwner->GetInstanceId() != hostile->GetInstanceId() ||
        !threatOwner->IsHostileTo(hostile) || !threatOwner->CanAttack(hostile) ||
        !hostile->CanHaveThreatList() || !spellInfo)
    {
        estimate.reason = "direct_damage_spell_missing_or_ineligible_core_state";
        return result;
    }

    // This estimator is deliberately narrower than the generic static profile:
    // no projectile, reflection, scripts, child effects, weapon side paths,
    // extra targets or second effects. Cast time/batching affects when the
    // effect lands, not its damage/threat upper bound; the separate Core
    // pre-impact identity gate must revalidate the target at the effect boundary.
    if (!spellInfo->IsDirectDamageSpell() ||
        spellInfo->DmgClass != SPELL_DAMAGE_CLASS_MAGIC ||
        spellInfo->Effect[0] != SPELL_EFFECT_SCHOOL_DAMAGE ||
        spellInfo->EffectImplicitTargetA[0] != TARGET_UNIT_ENEMY ||
        spellInfo->EffectImplicitTargetB[0] != 0u ||
        spellInfo->EffectRadiusIndex[0] != 0u ||
        spellInfo->EffectChainTarget[0] > 1u ||
        spellInfo->Effect[1] != 0u || spellInfo->Effect[2] != 0u ||
        spellInfo->EffectTriggerSpell[0] != 0u ||
        spellInfo->EffectTriggerSpell[1] != 0u ||
        spellInfo->EffectTriggerSpell[2] != 0u ||
        spellInfo->speed != 0.0f ||
        spellInfo->ScriptId != 0u ||
        spellInfo->procFlags != 0u ||
        sSpellMgr.GetSpellProcEvent(spellInfo->Id) != nullptr ||
        spellInfo->IsAreaOfEffectSpell() ||
        spellInfo->CanTriggerWeaponProcs() ||
        spellInfo->HasDirectThreatIncreaseEffect())
    {
        estimate.reason = "direct_damage_spell_static_profile_not_closed";
        return result;
    }

    // Auras can create scripted/generic procs, damage modifiers, crit modifiers,
    // absorbs or target-side secondary recipients. Do not guess their closure.
    // Keep the conservative vetoes separate so a simulator failure identifies the
    // exact live-state dimension without weakening any supported-state boundary.
    if (!threatOwner->GetSpellAuraHolderMap().empty())
    {
        estimate.reason = "direct_damage_spell_caster_aura_risk";
        return result;
    }
    if (!hostile->GetSpellAuraHolderMap().empty())
    {
        estimate.reason = "direct_damage_spell_target_aura_risk";
        return result;
    }
    if (threatOwner->SpellBaseDamageBonusDone(spellInfo->GetSpellSchoolMask()) != 0)
    {
        estimate.reason = "direct_damage_spell_caster_spellpower_bonus_risk";
        return result;
    }
    if (hostile->SpellBaseDamageBonusTaken(spellInfo->GetSpellSchoolMask()) != 0)
    {
        estimate.reason = "direct_damage_spell_target_damage_bonus_risk";
        return result;
    }

    SpellSchoolMask const schoolMask = spellInfo->GetSpellSchoolMask();
    if (!schoolMask)
    {
        estimate.reason = "direct_damage_spell_school_unknown";
        return result;
    }

    int32 const basePoints = spellInfo->CalculateSimpleValue(EFFECT_INDEX_0);
    float const maxEffectValue = threatOwner->CalculateSpellEffectValueUpperBound(
        hostile, spellInfo, EFFECT_INDEX_0, &basePoints, nullptr);
    if (!std::isfinite(maxEffectValue) || maxEffectValue <= 0.0f ||
        maxEffectValue > static_cast<float>(std::numeric_limits<std::uint32_t>::max()))
    {
        estimate.reason = "direct_damage_spell_effect_upper_bound_invalid";
        return result;
    }

    std::uint32_t const maxBaseDamage =
        static_cast<std::uint32_t>(std::ceil(maxEffectValue));
    std::uint32_t const maxCriticalDamage =
        threatOwner->SpellCriticalDamageBonus(
            spellInfo, maxBaseDamage, hostile, nullptr);
    result.maxAppliedDamage = std::max(maxBaseDamage, maxCriticalDamage);
    if (!result.maxAppliedDamage)
    {
        estimate.reason = "direct_damage_spell_effect_upper_bound_zero";
        return result;
    }

    float const spellThreatMultiplier =
        sSpellMgr.GetSpellThreatMultiplier(spellInfo);
    float const rawDamageThreat =
        static_cast<float>(result.maxAppliedDamage) * spellThreatMultiplier;
    float const ordinaryThreat = ThreatCalcHelper::CalcThreat(
        threatOwner, rawDamageThreat, false, schoolMask, spellInfo);
    float const criticalThreat = ThreatCalcHelper::CalcThreat(
        threatOwner, rawDamageThreat, true, schoolMask, spellInfo);
    float const directThreat = std::max(ordinaryThreat, criticalThreat);
    if (!std::isfinite(spellThreatMultiplier) ||
        !std::isfinite(directThreat) || directThreat <= 0.0f)
    {
        estimate.reason = "direct_damage_spell_threat_upper_bound_invalid";
        return result;
    }

    ThreatImpactEntry direct;
    direct.threatOwnerGuid = threatOwner->GetObjectGuid().GetRawValue();
    direct.hostileGuid = hostile->GetObjectGuid().GetRawValue();
    direct.threatPoints = directThreat;
    direct.source = ThreatImpactSource::DirectDamage;
    direct.bound = ThreatImpactBound::UpperBound;
    estimate.impacts.push_back(direct);

    // Flat SpellThreatEntry threat is a separate Core component. Include it
    // exactly rather than folding it into the damage multiplier.
    SpellThreatEntry const* const spellThreatEntry =
        sSpellMgr.GetSpellThreatEntry(spellInfo->Id);
    if (spellThreatEntry &&
        spellThreatEntry->CanCauseThreatOnMask(1u << EFFECT_INDEX_0) &&
        spellThreatEntry->threat > 0u)
    {
        float const flatThreat = ThreatCalcHelper::CalcThreat(
            threatOwner, static_cast<float>(spellThreatEntry->threat),
            false, schoolMask, spellInfo);
        if (!std::isfinite(flatThreat) || flatThreat < 0.0f)
        {
            estimate.impacts.clear();
            estimate.reason = "direct_damage_spell_flat_threat_invalid";
            return result;
        }

        if (flatThreat > 0.0f)
        {
            ThreatImpactEntry flat;
            flat.threatOwnerGuid = threatOwner->GetObjectGuid().GetRawValue();
            flat.hostileGuid = hostile->GetObjectGuid().GetRawValue();
            flat.threatPoints = flatThreat;
            flat.source = ThreatImpactSource::FlatSpellThreat;
            flat.bound = ThreatImpactBound::UpperBound;
            estimate.impacts.push_back(flat);
        }
    }

    estimate.completeness = ThreatImpactCompleteness::Complete;
    estimate.reservationDurationMs = reservationDurationMs;
    estimate.reason = "single_hostile_direct_damage_core_upper_bound";
    return result;
}


// Unit::ProcDamageAndSpellFor examines every active holder on both the
// caster and target. IsTriggeredAtSpellProcEvent calls AuraScript::OnCheckProc
// before consulting generic proc flags, so any scripted holder is not statically
// closed. Vanilla also has hard-coded helpful exceptions (Priest Inspiration,
// Paladin Improved Lay on Hands and family-mask target triggers) which can
// bypass the ordinary SpellProcEvent flag gate.
inline bool HasUnboundedDirectHealProcRisk(
    Unit const* unit, SpellEntry const* healingSpell, bool casterSide)
{
    if (!unit || !healingSpell)
        return true;

    for (auto const& auraPair : unit->GetSpellAuraHolderMap())
    {
        SpellAuraHolder const* holder = auraPair.second;
        if (!holder)
            return true;
        if (holder->IsDeleted())
            continue;

        SpellEntry const* auraSpell = holder->GetSpellProto();
        if (!auraSpell)
            return true;

        bool hardcodedHelpfulProc = false;
        if (casterSide)
        {
            // UnitAuraProcHandler.cpp: Inspiration's hard-coded branch fires
            // on a critical Priest heal even if SpellProcEvent::procFlags is 0.
            hardcodedHelpfulProc =
                auraSpell->SpellFamilyName == SPELLFAMILY_PRIEST &&
                auraSpell->SpellIconID == 79;

            // Improved Lay on Hands is another explicit successful return
            // before the generic proc flag check.
            hardcodedHelpfulProc = hardcodedHelpfulProc ||
                (auraSpell->SpellFamilyName == SPELLFAMILY_PALADIN &&
                 auraSpell->SpellIconID == 79 &&
                 healingSpell->SpellFamilyName == SPELLFAMILY_PALADIN &&
                 healingSpell->SpellIconID == 79 &&
                 healingSpell->Category == 56);

            // Spell::HandleAddTargetTriggerAuras is a separate caster-side
            // path from Unit::SpellCanTrigger. It scans every active aura
            // effect index, then may cast a secondary spell for each
            // successful target. Do not assume effect zero is the only slot.
            for (std::uint8_t effectIndex = 0;
                 effectIndex < MAX_EFFECT_INDEX; ++effectIndex)
            {
                Aura const* activeAura =
                    holder->GetAuraByEffectIndex(SpellEffectIndex(effectIndex));
                if (HasMatchingAddTargetTriggerAuraEffect(
                        activeAura != nullptr,
                        auraSpell->EffectApplyAuraName[effectIndex] ==
                            SPELL_AURA_ADD_TARGET_TRIGGER,
                        activeAura && activeAura->IsAffectedOnSpell(healingSpell)))
                {
                    hardcodedHelpfulProc = true;
                    break;
                }
            }
        }

        SpellProcEventEntry const* procEvent =
            sSpellMgr.GetSpellProcEvent(auraSpell->Id);
        std::uint32_t configuredProcFlags =
            procEvent && procEvent->procFlags
                ? procEvent->procFlags : auraSpell->procFlags;
        std::uint32_t sideHelpfulProcFlag = casterSide
            ? PROC_FLAG_DEAL_HELPFUL_SPELL
            : PROC_FLAG_TAKE_HELPFUL_SPELL;

        if (HasPotentialHelpfulSpellProc(
                holder->GetAuraScript() != nullptr,
                hardcodedHelpfulProc, configuredProcFlags,
                sideHelpfulProcFlag))
            return true;
    }

    return false;
}

// Estimate the two direct helpful-threat components produced for one healed
// target. Spell::DoAllEffectOnTarget passes effective healing gain through the
// class coefficient and heal-spell threat multiplier; Spell::HandleThreatSpells
// may add positive flat spell-table threat. HostileRefManager::threatAssist
// divides each component over every reference held by the healed Unit. The
// caller supplies a Core-derived upper bound for effective healing. This stays
// Unknown because proc/trigger side effects and other target recipients are
// not closed by a single-target component estimate.
inline ThreatImpactEstimate EstimateDirectHealingThreatComponents(
    Unit* realCaster, Unit* healedTarget, float maxEffectiveHealing,
    SpellEntry const* spellInfo, PartySnapshot const& snapshot)
{
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = snapshot.epoch;
    estimate.reason = "direct_heal_threat_components_only";

    if (!snapshot.epoch || !realCaster || !healedTarget || !spellInfo ||
        !std::isfinite(maxEffectiveHealing) || maxEffectiveHealing < 0.0f ||
        realCaster->GetTypeId() != TYPEID_PLAYER ||
        healedTarget->GetTypeId() != TYPEID_PLAYER ||
        !realCaster->IsAlive() || !healedTarget->IsAlive() ||
        !realCaster->IsInWorld() || !healedTarget->IsInWorld() ||
        realCaster->GetMap() != healedTarget->GetMap() ||
        realCaster->GetMapId() != snapshot.mapId ||
        healedTarget->GetMapId() != snapshot.mapId ||
        realCaster->GetInstanceId() != snapshot.instanceId ||
        healedTarget->GetInstanceId() != snapshot.instanceId) {
        estimate.reason = "direct_heal_assist_component_missing_or_ineligible_core_state";
        return estimate;
    }

    Guid const casterGuid = realCaster->GetObjectGuid().GetRawValue();
    Guid const targetGuid = healedTarget->GetObjectGuid().GetRawValue();
    PartyMemberSnapshot const* casterMember = snapshot.FindMember(casterGuid);
    PartyMemberSnapshot const* targetMember = snapshot.FindMember(targetGuid);
    if (!casterGuid || !targetGuid || !snapshot.groupId ||
        !casterMember || !targetMember ||
        !casterMember->online || !casterMember->alive ||
        !targetMember->online || !targetMember->alive) {
        estimate.reason = "direct_heal_assist_component_party_members_unresolved";
        return estimate;
    }

    if (spellInfo->HasAttribute(SPELL_ATTR_EX4_NO_HELPFUL_THREAT)) {
        estimate.reason = "direct_heal_assist_suppressed_by_core_spell_attribute";
        return estimate;
    }

    // SpellScript is independent of AuraScript and can issue arbitrary nested
    // casts from successful cast/hit/finish callbacks. Until the exact script
    // attached to this spell is audited, its threat recipients are unknown.
    if (HasUnboundedDirectHealSpellScript(spellInfo->ScriptId != 0)) {
        estimate.reason = "direct_heal_spell_script_closure_unbounded";
        return estimate;
    }

    // Spell effects can create nested casts independently of SpellScript
    // and aura proc handling. Inspect every effect slot: TriggerSpell and
    // TriggerMissile dispatch child spells directly; Dummy and ScriptEffect
    // include hard-coded and ScriptMgr paths with arbitrary recipients.
    for (std::uint8_t effectIndex = 0;
         effectIndex < MAX_EFFECT_INDEX; ++effectIndex) {
        if (HasUnboundedDirectHealSecondarySpellEffect(
                spellInfo->Effect[effectIndex] == SPELL_EFFECT_TRIGGER_SPELL,
                spellInfo->Effect[effectIndex] == SPELL_EFFECT_TRIGGER_MISSILE,
                spellInfo->Effect[effectIndex] == SPELL_EFFECT_DUMMY,
                spellInfo->Effect[effectIndex] == SPELL_EFFECT_SCRIPT_EFFECT)) {
            estimate.reason = "direct_heal_secondary_spell_effect_closure_unbounded";
            return estimate;
        }
    }

    // Helpful proc processing runs on both the caster and the healed target.
    // Do not emit even the known direct components when either side has a
    // scripted, DB-driven or hard-coded helpful proc whose secondary effects
    // and threat recipients are not yet enclosed by this estimate.
    if (HasUnboundedDirectHealProcRisk(realCaster, spellInfo, true) ||
        HasUnboundedDirectHealProcRisk(healedTarget, spellInfo, false)) {
        estimate.reason = "direct_heal_proc_closure_unbounded";
        return estimate;
    }

    float const classThreatModifier =
        realCaster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
    float const spellThreatMultiplier = sSpellMgr.GetSpellThreatMultiplier(spellInfo);
    double const totalAssistThreat =
        static_cast<double>(maxEffectiveHealing) *
        static_cast<double>(classThreatModifier) *
        static_cast<double>(spellThreatMultiplier);
    if (!std::isfinite(totalAssistThreat) || totalAssistThreat < 0.0 ||
        totalAssistThreat > std::numeric_limits<float>::max()) {
        estimate.reason = "direct_heal_assist_component_invalid_core_multiplier";
        return estimate;
    }

    std::vector<Guid> hostileGuids;
    HostileRefManager& hostileRefs = healedTarget->GetHostileRefManager();
    for (HostileReference* reference = hostileRefs.getFirst();
         reference; reference = reference->next()) {
        Unit* hostileUnit = reference->getSourceUnit();
        if (!hostileUnit || reference->getTarget() != healedTarget ||
            reference->getUnitGuid().GetRawValue() != targetGuid ||
            !hostileUnit->CanHaveThreatList() || !hostileUnit->IsAlive() ||
            !hostileUnit->IsInWorld() || hostileUnit->GetMap() != healedTarget->GetMap()) {
            estimate.reason = "direct_heal_assist_component_hostile_reference_unresolved";
            estimate.impacts.clear();
            return estimate;
        }

        Guid const hostileGuid = hostileUnit->GetObjectGuid().GetRawValue();
        HostileSnapshot const* hostileSnapshot = snapshot.FindHostile(hostileGuid);
        if (!hostileGuid || !hostileSnapshot || !hostileSnapshot->alive) {
            estimate.reason = "direct_heal_assist_component_hostile_missing_from_snapshot";
            estimate.impacts.clear();
            return estimate;
        }

        std::size_t targetReferenceCount = 0;
        for (ThreatEntrySnapshot const& threat : hostileSnapshot->threat)
            if (threat.unitGuid == targetGuid)
                ++targetReferenceCount;
        if (targetReferenceCount != 1) {
            estimate.reason = "direct_heal_assist_component_snapshot_reference_mismatch";
            estimate.impacts.clear();
            return estimate;
        }

        for (Guid existing : hostileGuids) {
            if (existing == hostileGuid) {
                estimate.reason = "direct_heal_assist_component_duplicate_hostile_reference";
                estimate.impacts.clear();
                return estimate;
            }
        }
        hostileGuids.push_back(hostileGuid);
    }

    if (hostileGuids.empty()) {
        // Both direct healing assist and positive spell_threat are routed
        // through the healed Unit's HostileRefManager. With no references,
        // Core has no recipient for either path. Proc risk was checked above.
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "direct_heal_has_no_hostile_references";
        return estimate;
    }

    // Spell::HandleThreatSpells adds a separate positive flat-threat path.
    // It uses the same HostileRefManager fan-out, but does not apply the heal's
    // GetSpellThreatMultiplier; ThreatCalcHelper still applies caster modifiers.
    SpellThreatEntry const* flatThreatEntry =
        sSpellMgr.GetSpellThreatEntry(spellInfo->Id);
    std::uint8_t effectMask = 0;
    bool positiveForFlatThreat = true;
    for (std::uint8_t i = 0; i < MAX_EFFECT_INDEX; ++i) {
        if (!spellInfo->Effect[i])
            continue;

        effectMask |= static_cast<std::uint8_t>(1u << i);
        if (!spellInfo->IsPositiveEffect(SpellEffectIndex(i)) ||
            // Spell's constructor adds self-damage to m_negativeEffectMask
            // even when SpellEntry::IsPositiveEffect regards it as positive.
            (spellInfo->Effect[i] == SPELL_EFFECT_SCHOOL_DAMAGE &&
             spellInfo->EffectImplicitTargetA[i] == TARGET_UNIT_CASTER))
            positiveForFlatThreat = false;
    }

    float positiveFlatSpellThreat = 0.0f;
    if (flatThreatEntry && flatThreatEntry->threat &&
        positiveForFlatThreat && effectMask &&
        flatThreatEntry->CanCauseThreatOnMask(effectMask))
        positiveFlatSpellThreat = flatThreatEntry->threat;

    DirectHealThreatComponents components;
    if (!CalculateDirectHealThreatComponents(
            maxEffectiveHealing, classThreatModifier, spellThreatMultiplier,
            positiveFlatSpellThreat, hostileGuids.size(), components)) {
        estimate.reason = "direct_heal_assist_component_invalid_fanout_values";
        return estimate;
    }

    // ThreatManager::addThreat calls this with pVictim == realCaster and the
    // same spell/school values. CC suppression is deliberately not subtracted:
    // omitting that reduction keeps this a safe upper bound.
    for (Guid hostileGuid : hostileGuids) {
        float const threatPoints = ThreatCalcHelper::CalcThreat(
            realCaster, components.assistThreatPerReference, false,
            spellInfo->GetSpellSchoolMask(), spellInfo);
        if (!std::isfinite(threatPoints) || threatPoints < 0.0f) {
            estimate.reason = "direct_heal_assist_component_invalid_core_threat";
            estimate.impacts.clear();
            return estimate;
        }

        ThreatImpactEntry impact;
        impact.threatOwnerGuid = casterGuid;
        impact.hostileGuid = hostileGuid;
        impact.threatPoints = threatPoints;
        impact.source = ThreatImpactSource::DirectHealAssist;
        impact.bound = ThreatImpactBound::UpperBound;
        estimate.impacts.push_back(impact);
    }

    if (components.flatThreatPerReference > 0.0f) {
        for (Guid hostileGuid : hostileGuids) {
            float const threatPoints = ThreatCalcHelper::CalcThreat(
                realCaster, components.flatThreatPerReference, false,
                spellInfo->GetSpellSchoolMask(), spellInfo);
            if (!std::isfinite(threatPoints) || threatPoints < 0.0f) {
                estimate.reason = "direct_heal_assist_component_invalid_flat_threat_modifier";
                estimate.impacts.clear();
                return estimate;
            }

            ThreatImpactEntry impact;
            impact.threatOwnerGuid = casterGuid;
            impact.hostileGuid = hostileGuid;
            impact.threatPoints = threatPoints;
            impact.source = ThreatImpactSource::FlatSpellThreat;
            impact.bound = ThreatImpactBound::UpperBound;
            estimate.impacts.push_back(impact);
        }
    }

    return estimate;
}


// F54n supported spell subset: one explicit friendly target, one direct-heal
// effect, no Core area/chain/near selectors, no scripts, no reflect and no
// weapon-proc side channel. The action-level wrapper below further restricts
// this to synchronous instant casts so live hostile references and threat
// modifiers cannot change between estimation and impact.
inline bool IsSupportedSingleTargetDirectHealSpellShape(
    SpellEntry const* spellInfo)
{
    if (!spellInfo || !spellInfo->IsPositiveSpell() ||
        spellInfo->IsAreaOfEffectSpell() ||
        spellInfo->ScriptId != 0 ||
        spellInfo->CanTriggerWeaponProcs() ||
        spellInfo->IsReflectableSpell() ||
        spellInfo->IsChanneledSpell())
        return false;

    std::uint32_t activeEffectCount = 0;
    bool allActiveEffectsAreDirectHeals = true;
    std::uint32_t targetA = TARGET_NONE;
    std::uint32_t targetB = TARGET_NONE;
    for (std::uint32_t effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
    {
        if (!spellInfo->Effect[effect])
            continue;
        ++activeEffectCount;
        if (spellInfo->Effect[effect] != SPELL_EFFECT_HEAL)
        {
            allActiveEffectsAreDirectHeals = false;
            continue;
        }
        targetA = spellInfo->EffectImplicitTargetA[effect];
        targetB = spellInfo->EffectImplicitTargetB[effect];
    }

    bool const targetAIsSupportedFriendlyUnit = IsSupportedDirectHealTargetMode(
        targetA, TARGET_UNIT_FRIEND, TARGET_UNIT_PARTY,
        TARGET_UNIT_RAID, TARGET_UNIT, TARGET_UNIT_CASTER);
    bool const targetBIsSupportedFriendlyUnit = IsSupportedDirectHealTargetMode(
        targetB, TARGET_UNIT_FRIEND, TARGET_UNIT_PARTY,
        TARGET_UNIT_RAID, TARGET_UNIT, TARGET_UNIT_CASTER);
    return IsSupportedSingleTargetDirectHealEffectShape(
        activeEffectCount, allActiveEffectsAreDirectHeals,
        targetA == TARGET_NONE, targetB == TARGET_NONE,
        targetAIsSupportedFriendlyUnit, targetBIsSupportedFriendlyUnit);
}

// Inspect the narrow instant direct-heal shape, but do not promote its detached
// pre-cast components to Complete. Core Spell::prepare queues a SpellEvent even
// for an instant non-triggered cast. The effect and HostileRefManager fan-out
// happen on a later Unit::Update, so a new hostile reference can appear after
// this estimate and before impact. Until an exact pre-impact authorization
// hook closes that recipient-set race, the whole action must remain Unknown.
inline ThreatImpactEstimate EstimateSupportedInstantDirectHealThreat(
    Player* realCaster, Unit* healedTarget, SpellEntry const* spellInfo,
    PartySnapshot const& snapshot)
{
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = snapshot.epoch;
    estimate.reason = "direct_heal_action_shape_or_core_context_unresolved";

    if (!snapshot.epoch || !realCaster || !healedTarget || !spellInfo ||
        !IsSupportedSingleTargetDirectHealSpellShape(spellInfo))
        return estimate;

    bool hasCasterTargetSelector = false;
    for (std::uint8_t effectIndex = 0; effectIndex < MAX_EFFECT_INDEX; ++effectIndex)
    {
        if (spellInfo->Effect[effectIndex] != SPELL_EFFECT_HEAL)
            continue;
        hasCasterTargetSelector =
            spellInfo->EffectImplicitTargetA[effectIndex] == TARGET_UNIT_CASTER ||
            spellInfo->EffectImplicitTargetB[effectIndex] == TARGET_UNIT_CASTER;
        break;
    }
    if (!IsSupportedDirectHealTargetRelation(
            hasCasterTargetSelector, realCaster == healedTarget))
    {
        estimate.reason = "direct_heal_self_target_relation_mismatch";
        return estimate;
    }

    if (spellInfo->speed != 0.0f || spellInfo->GetCastTime(realCaster) != 0)
    {
        estimate.reason = "direct_heal_cast_time_or_projectile_allows_future_threat_changes";
        return estimate;
    }

    std::uint32_t const targetMaxHealth = healedTarget->GetMaxHealth();
    if (!targetMaxHealth)
    {
        estimate.reason = "direct_heal_target_max_health_unavailable";
        return estimate;
    }

    float maxEffectiveHealing = static_cast<float>(targetMaxHealth);
    // Preserve a true upper bound if an unusually large uint32 health value
    // is not exactly representable as float.
    if (static_cast<double>(maxEffectiveHealing) <
        static_cast<double>(targetMaxHealth))
        maxEffectiveHealing = std::nextafter(
            maxEffectiveHealing, std::numeric_limits<float>::infinity());

    estimate = EstimateDirectHealingThreatComponents(
        realCaster, healedTarget, maxEffectiveHealing, spellInfo, snapshot);

    // No hostile references at estimate time do not prove NoThreat at
    // impact time: SpellEvent is deferred and the target may acquire a new
    // HostileReference before DoAllEffectOnTarget calls threatAssist.
    // Preserve component-level diagnostics separately, but never expose them
    // as a Complete/NoThreat action estimate.
    if (estimate.completeness == ThreatImpactCompleteness::NoThreat ||
        (estimate.completeness == ThreatImpactCompleteness::Unknown &&
         estimate.reason == "direct_heal_threat_components_only"))
    {
        estimate.completeness = ThreatImpactCompleteness::Unknown;
        estimate.impacts.clear();
        estimate.reservationDurationMs = 0;
        estimate.reason =
            "direct_heal_spell_event_deferred_recipient_set_unbounded";
    }
    return estimate;
}


// One successful Unit target recorded by Spell::m_UniqueTargetInfo. The
// caller must supply the exact per-target effectMask and assert that the
// complete successful target set for this cast has been enumerated.
struct NegativeFlatSpellThreatTarget
{
    Unit* target = nullptr;
    std::uint8_t successfulEffectMask = 0;
};

inline ThreatImpactEstimate EstimateNegativeFlatSpellThreatComponent(
    Unit* realCaster, SpellEntry const* spellInfo,
    SpellThreatEntry const* threatEntry,
    std::vector<NegativeFlatSpellThreatTarget> const& successfulTargets,
    bool successfulTargetSetComplete, std::uint32_t snapshotEpoch)
{
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = snapshotEpoch;
    estimate.reason = "negative_flat_spell_threat_component_only";

    if (!snapshotEpoch || !realCaster || !spellInfo || !threatEntry ||
        !threatEntry->threat || !successfulTargetSetComplete ||
        !realCaster->IsInWorld() || !realCaster->IsAlive() ||
        spellInfo->HasAttribute(SPELL_ATTR_EX4_NO_HARMFUL_THREAT) ||
        // Core's no-new-threat flag still permits changing an existing
        // reference; without proving that reference exists, fail closed.
        spellInfo->HasAttribute(SPELL_ATTR_EX_NO_THREAT)) {
        estimate.reason = "negative_flat_spell_threat_component_inputs_incomplete";
        return estimate;
    }

    std::uint8_t activeEffectMask = 0;
    std::uint8_t negativeEffectMask = 0;
    for (std::uint8_t i = 0; i < MAX_EFFECT_INDEX; ++i) {
        if (!spellInfo->Effect[i])
            continue;

        std::uint8_t const bit = static_cast<std::uint8_t>(1u << i);
        activeEffectMask |= bit;
        if (!spellInfo->IsPositiveEffect(SpellEffectIndex(i)) ||
            (spellInfo->Effect[i] == SPELL_EFFECT_SCHOOL_DAMAGE &&
             spellInfo->EffectImplicitTargetA[i] == TARGET_UNIT_CASTER))
            negativeEffectMask |= bit;
    }

    // Spell::HandleThreatSpells aborts the whole flat-threat path for mixed
    // positive/negative active effects. A wholly positive spell belongs to
    // the separate positive-assist component, not this estimator.
    if (!activeEffectMask || !negativeEffectMask ||
        negativeEffectMask != activeEffectMask) {
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "core_negative_flat_spell_threat_not_applicable";
        return estimate;
    }

    if (successfulTargets.empty()) {
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "core_negative_flat_spell_threat_no_successful_targets";
        return estimate;
    }

    Guid const casterGuid = realCaster->GetObjectGuid().GetRawValue();
    if (!casterGuid) {
        estimate.reason = "negative_flat_spell_threat_caster_guid_missing";
        return estimate;
    }

    std::vector<Guid> seenTargets;
    for (NegativeFlatSpellThreatTarget const& hit : successfulTargets) {
        Unit* target = hit.target;
        if (!target || !hit.successfulEffectMask ||
            (hit.successfulEffectMask & static_cast<std::uint8_t>(~activeEffectMask)) ||
            !target->IsInWorld() || !target->IsAlive() ||
            target->GetMap() != realCaster->GetMap()) {
            estimate.reason = "negative_flat_spell_threat_target_unresolved";
            estimate.impacts.clear();
            return estimate;
        }

        Guid const targetGuid = target->GetObjectGuid().GetRawValue();
        if (!targetGuid) {
            estimate.reason = "negative_flat_spell_threat_target_guid_missing";
            estimate.impacts.clear();
            return estimate;
        }
        for (Guid seen : seenTargets) {
            if (seen == targetGuid) {
                estimate.reason = "negative_flat_spell_threat_duplicate_target";
                estimate.impacts.clear();
                return estimate;
            }
        }
        seenTargets.push_back(targetGuid);

        if (!threatEntry->CanCauseThreatOnMask(hit.successfulEffectMask) ||
            !target->CanHaveThreatList())
            continue;

        // Spell::HandleThreatSpells calls target->AddThreat(caster, threat,
        // false, schoolMask, spellInfo). AddThreat applies this exact Core
        // threat calculation before storing the row on the affected hostile.
        float const threatPoints = ThreatCalcHelper::CalcThreat(
            realCaster, static_cast<float>(threatEntry->threat), false,
            spellInfo->GetSpellSchoolMask(), spellInfo);
        if (!std::isfinite(threatPoints) || threatPoints < 0.0f) {
            estimate.reason = "negative_flat_spell_threat_invalid_core_modifier";
            estimate.impacts.clear();
            return estimate;
        }

        ThreatImpactEntry impact;
        impact.threatOwnerGuid = casterGuid;
        impact.hostileGuid = targetGuid;
        impact.threatPoints = threatPoints;
        impact.source = ThreatImpactSource::FlatSpellThreat;
        impact.bound = ThreatImpactBound::Exact;
        estimate.impacts.push_back(impact);
    }

    if (estimate.impacts.empty()) {
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "core_negative_flat_spell_threat_no_eligible_hostile_targets";
        return estimate;
    }

    estimate.reason = "negative_flat_spell_threat_component_only";
    return estimate;
}



// Estimate only one already-applied ordinary periodic-damage tick. Aura::PeriodicTick
// has already resolved scripts, family/tick scaling, target damage-taken bonuses,
// dithering, immunity/absorb/resist, procs and the target-health clamp. Unit::DealDamage
// then multiplies the final applied DOT damage by GetSpellThreatMultiplier(spellInfo)
// and routes it through hostile->AddThreat(threatOwner, ...). This component must
// never be used to predict future ticks from the Aura's nominal stored amount.
inline ThreatImpactEstimate EstimateAppliedPeriodicDamageComponent(
    Unit* threatOwner, Creature* hostile, std::uint32_t appliedDamage,
    SpellEntry const* spellInfo, std::uint32_t snapshotEpoch)
{
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = snapshotEpoch;
    estimate.reason = "periodic_damage_component_only";

    bool periodicDamageEffect = false;
    if (spellInfo) {
        for (std::uint8_t i = 0; i < MAX_EFFECT_INDEX; ++i) {
            if (spellInfo->Effect[i] == SPELL_EFFECT_APPLY_AURA &&
                (spellInfo->EffectApplyAuraName[i] == SPELL_AURA_PERIODIC_DAMAGE ||
                 spellInfo->EffectApplyAuraName[i] == SPELL_AURA_PERIODIC_DAMAGE_PERCENT ||
                 spellInfo->EffectApplyAuraName[i] == SPELL_AURA_PERIODIC_LEECH ||
                 spellInfo->EffectApplyAuraName[i] == SPELL_AURA_PERIODIC_HEALTH_FUNNEL)) {
                periodicDamageEffect = true;
                break;
            }
        }
    }

    if (!snapshotEpoch || !threatOwner || !hostile || !spellInfo ||
        !periodicDamageEffect || !threatOwner->IsAlive() || !hostile->IsAlive() ||
        !threatOwner->IsInWorld() || !hostile->IsInWorld() ||
        !threatOwner->IsInMap(hostile) || threatOwner == hostile ||
        !hostile->CanHaveThreatList() ||
        spellInfo->HasAttribute(SPELL_ATTR_EX4_NO_HARMFUL_THREAT) ||
        // Core may update an existing reference but will not create a new one.
        // Until the estimator proves that reference exists, this stays Unknown.
        spellInfo->HasAttribute(SPELL_ATTR_EX_NO_THREAT)) {
        estimate.reason = "periodic_damage_component_missing_or_ineligible_core_state";
        return estimate;
    }

    if (!appliedDamage) {
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "periodic_damage_tick_applied_no_damage";
        return estimate;
    }

    float const spellThreatMultiplier = sSpellMgr.GetSpellThreatMultiplier(spellInfo);
    float const rawThreat = static_cast<float>(appliedDamage) * spellThreatMultiplier;
    if (!std::isfinite(spellThreatMultiplier) || spellThreatMultiplier < 0.0f ||
        !std::isfinite(rawThreat) || rawThreat < 0.0f) {
        estimate.reason = "periodic_damage_component_invalid_core_multiplier";
        return estimate;
    }

    // ThreatManager::addThreat calls this exact Core calculation for the
    // threat owner supplied by Unit::DealDamage.
    float const threatPoints = ThreatCalcHelper::CalcThreat(
        threatOwner, rawThreat, false, spellInfo->GetSpellSchoolMask(), spellInfo);
    if (!std::isfinite(threatPoints) || threatPoints < 0.0f) {
        estimate.reason = "periodic_damage_component_invalid_core_threat";
        return estimate;
    }

    ThreatImpactEntry impact;
    impact.threatOwnerGuid = threatOwner->GetObjectGuid().GetRawValue();
    impact.hostileGuid = hostile->GetObjectGuid().GetRawValue();
    impact.threatPoints = threatPoints;
    impact.source = ThreatImpactSource::PeriodicDamage;
    impact.bound = ThreatImpactBound::Exact;
    estimate.impacts.push_back(impact);
    return estimate;
}



// Estimate only the helpful-threat component of one already-applied periodic
// healing tick. The caller supplies the actual effective health gain, not the
// nominal Aura amount. Future ticks and other proc/script side effects remain
// outside this component.
inline ThreatImpactEstimate EstimateAppliedPeriodicHealingAssistComponent(
    Unit* realCaster, Unit* healedTarget, std::uint32_t effectiveHealing,
    SpellEntry const* spellInfo, std::uint32_t snapshotEpoch)
{
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = snapshotEpoch;
    estimate.reason = "periodic_healing_assist_component_only";

    bool periodicHealAssistEffect = false;
    if (spellInfo) {
        for (std::uint8_t i = 0; i < MAX_EFFECT_INDEX; ++i) {
            if (spellInfo->Effect[i] == SPELL_EFFECT_APPLY_AURA &&
                (spellInfo->EffectApplyAuraName[i] == SPELL_AURA_PERIODIC_HEAL ||
                 spellInfo->EffectApplyAuraName[i] == SPELL_AURA_OBS_MOD_HEALTH ||
                 spellInfo->EffectApplyAuraName[i] == SPELL_AURA_PERIODIC_LEECH ||
                 spellInfo->EffectApplyAuraName[i] == SPELL_AURA_PERIODIC_HEALTH_FUNNEL)) {
                periodicHealAssistEffect = true;
                break;
            }
        }
    }

    if (!snapshotEpoch || !realCaster || !healedTarget || !spellInfo ||
        !periodicHealAssistEffect || !realCaster->IsAlive() || !healedTarget->IsAlive() ||
        !realCaster->IsInWorld() || !healedTarget->IsInWorld() ||
        !realCaster->IsInMap(healedTarget)) {
        estimate.reason = "periodic_healing_assist_component_missing_or_ineligible_core_state";
        return estimate;
    }

    // Aura::PeriodicTick's visual-163 branch can add a separate caster-side
    // health-loss event after this assist. Keep this helper to the isolated
    // healed-target assist component.
    if (spellInfo->SpellVisual == 163) {
        estimate.reason = "periodic_healing_assist_component_has_caster_health_side_effect";
        return estimate;
    }

    if (spellInfo->HasAttribute(SPELL_ATTR_EX4_NO_HELPFUL_THREAT)) {
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "periodic_healing_assist_suppressed_by_core_spell_attribute";
        return estimate;
    }

    // Core may update an existing reference but suppress creation of a new one.
    // This component does not prove the healer reference already exists.
    if (spellInfo->HasAttribute(SPELL_ATTR_EX_NO_THREAT)) {
        estimate.reason = "periodic_healing_assist_no_new_threat_reference_unproven";
        return estimate;
    }

    if (!effectiveHealing) {
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "periodic_healing_tick_has_no_effective_health_gain";
        return estimate;
    }

    std::vector<std::pair<Guid, Unit*>> hostileReferences;
    Guid const targetGuid = healedTarget->GetObjectGuid().GetRawValue();
    HostileRefManager& hostileRefs = healedTarget->GetHostileRefManager();
    for (HostileReference* reference = hostileRefs.getFirst();
         reference; reference = reference->next()) {
        Unit* hostileUnit = reference->getSourceUnit();
        if (!hostileUnit || reference->getTarget() != healedTarget ||
            reference->getUnitGuid().GetRawValue() != targetGuid ||
            !hostileUnit->CanHaveThreatList() || !hostileUnit->IsAlive() ||
            !hostileUnit->IsInWorld() || !hostileUnit->IsInMap(realCaster)) {
            estimate.reason = "periodic_healing_assist_component_hostile_reference_unresolved";
            return estimate;
        }

        Guid const hostileGuid = hostileUnit->GetObjectGuid().GetRawValue();
        if (!hostileGuid || hostileGuid == realCaster->GetObjectGuid().GetRawValue() ||
            std::any_of(hostileReferences.begin(), hostileReferences.end(),
                [hostileGuid](std::pair<Guid, Unit*> const& existing) {
                    return existing.first == hostileGuid;
                })) {
            estimate.reason = "periodic_healing_assist_component_duplicate_or_invalid_hostile";
            return estimate;
        }
        hostileReferences.emplace_back(hostileGuid, hostileUnit);
    }

    if (hostileReferences.empty()) {
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "periodic_healing_assist_component_has_no_hostile_references";
        return estimate;
    }

    // Core Aura::PeriodicTick always uses a 50% healer-assist coefficient,
    // then HostileRefManager::threatAssist divides it by the full reference
    // count before each ThreatManager applies this exact Core calculation.
    float const spellThreatMultiplier = sSpellMgr.GetSpellThreatMultiplier(spellInfo);
    float const totalAssistThreat =
        static_cast<float>(effectiveHealing) * 0.5f * spellThreatMultiplier;
    float const threatPerReference =
        totalAssistThreat / static_cast<float>(hostileReferences.size());
    if (!std::isfinite(spellThreatMultiplier) || spellThreatMultiplier < 0.0f ||
        !std::isfinite(totalAssistThreat) || totalAssistThreat < 0.0f ||
        !std::isfinite(threatPerReference) || threatPerReference < 0.0f) {
        estimate.reason = "periodic_healing_assist_component_invalid_core_multiplier_or_fanout";
        return estimate;
    }

    Guid const casterGuid = realCaster->GetObjectGuid().GetRawValue();
    for (std::pair<Guid, Unit*> const& hostileReference : hostileReferences) {
        Unit* hostileUnit = hostileReference.second;
        bool const assistSuppressedByHardCC =
            hostileUnit->HasUnitState(UNIT_STATE_CONFUSED | UNIT_STATE_FLEEING | UNIT_STATE_ISOLATED) ||
            (hostileUnit->HasUnitState(UNIT_STATE_STUNNED) &&
             hostileUnit->HasBreakableByDamageAuraType(SPELL_AURA_MOD_STUN, 0));
        float const coreInputThreat = assistSuppressedByHardCC ? 0.0f : threatPerReference;
        float const threatPoints = ThreatCalcHelper::CalcThreat(
            realCaster, coreInputThreat, false, spellInfo->GetSpellSchoolMask(), spellInfo);
        if (!std::isfinite(threatPoints) || threatPoints < 0.0f) {
            estimate.reason = "periodic_healing_assist_component_invalid_core_threat";
            estimate.impacts.clear();
            return estimate;
        }

        ThreatImpactEntry impact;
        impact.threatOwnerGuid = casterGuid;
        impact.hostileGuid = hostileReference.first;
        impact.threatPoints = threatPoints;
        impact.source = ThreatImpactSource::PeriodicHealAssist;
        impact.bound = ThreatImpactBound::Exact;
        estimate.impacts.push_back(impact);
    }

    return estimate;
}



// Estimate only the assist-threat component of one already-applied periodic
// power tick. The caller supplies the actual effective ModifyPower gain after
// Core's tick amount calculation and resource-cap clamp. Future ticks remain
// outside this component.
inline ThreatImpactEstimate EstimateAppliedPeriodicPowerAssistComponent(
    Unit* realCaster, Unit* energizedTarget, std::uint32_t effectivePowerGain,
    Powers powerType, SpellEntry const* spellInfo, SpellEffectIndex effectIndex,
    std::uint32_t snapshotEpoch)
{
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = snapshotEpoch;
    estimate.reason = "periodic_power_assist_component_only";

    bool const validEffectIndex = effectIndex >= EFFECT_INDEX_0 &&
        effectIndex < MAX_EFFECT_INDEX;
    bool periodicEnergize = false;
    bool observedMana = false;
    if (spellInfo && validEffectIndex &&
        spellInfo->Effect[effectIndex] == SPELL_EFFECT_APPLY_AURA) {
        periodicEnergize =
            spellInfo->EffectApplyAuraName[effectIndex] == SPELL_AURA_PERIODIC_ENERGIZE;
        observedMana =
            spellInfo->EffectApplyAuraName[effectIndex] == SPELL_AURA_OBS_MOD_MANA;
    }

    if (!snapshotEpoch || !realCaster || !energizedTarget || !spellInfo ||
        !validEffectIndex || (!periodicEnergize && !observedMana) ||
        !realCaster->IsAlive() || !energizedTarget->IsAlive() ||
        !realCaster->IsInWorld() || !energizedTarget->IsInWorld() ||
        !realCaster->IsInMap(energizedTarget) ||
        powerType < POWER_MANA || powerType >= MAX_POWERS) {
        estimate.reason = "periodic_power_assist_component_missing_or_ineligible_core_state";
        return estimate;
    }

    if (observedMana) {
        if (powerType != POWER_MANA) {
            estimate.reason = "periodic_power_assist_observed_mana_power_type_mismatch";
            return estimate;
        }
    } else {
        if (spellInfo->EffectMiscValue[effectIndex] != static_cast<int32>(powerType)) {
            estimate.reason = "periodic_power_assist_effect_power_type_mismatch";
            return estimate;
        }

        // Core's 1.12 branch explicitly excludes mana and happiness from
        // SPELL_AURA_PERIODIC_ENERGIZE threat. OBS_MOD_MANA is a separate
        // legacy aura arm and does generate assist threat for mana restoration.
        if (powerType == POWER_MANA || powerType == POWER_HAPPINESS) {
            estimate.completeness = ThreatImpactCompleteness::NoThreat;
            estimate.reason = "core_periodic_energize_power_type_has_no_threat";
            return estimate;
        }
    }

    if (spellInfo->HasAttribute(SPELL_ATTR_EX4_NO_HELPFUL_THREAT)) {
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "periodic_power_assist_suppressed_by_core_spell_attribute";
        return estimate;
    }

    // Core can update an existing reference while suppressing creation of new
    // references. Without proving that the caster reference already exists,
    // this component must not guess the resulting impact set.
    if (spellInfo->HasAttribute(SPELL_ATTR_EX_NO_THREAT)) {
        estimate.reason = "periodic_power_assist_no_new_threat_reference_unproven";
        return estimate;
    }

    if (!effectivePowerGain) {
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "periodic_power_tick_has_no_effective_resource_gain";
        return estimate;
    }

    std::vector<std::pair<Guid, Unit*>> hostileReferences;
    Guid const targetGuid = energizedTarget->GetObjectGuid().GetRawValue();
    HostileRefManager& hostileRefs = energizedTarget->GetHostileRefManager();
    for (HostileReference* reference = hostileRefs.getFirst();
         reference; reference = reference->next()) {
        Unit* hostileUnit = reference->getSourceUnit();
        if (!hostileUnit || reference->getTarget() != energizedTarget ||
            reference->getUnitGuid().GetRawValue() != targetGuid ||
            !hostileUnit->CanHaveThreatList() || !hostileUnit->IsAlive() ||
            !hostileUnit->IsInWorld() || !hostileUnit->IsInMap(realCaster)) {
            estimate.reason = "periodic_power_assist_component_hostile_reference_unresolved";
            return estimate;
        }

        Guid const hostileGuid = hostileUnit->GetObjectGuid().GetRawValue();
        if (!hostileGuid ||
            std::any_of(hostileReferences.begin(), hostileReferences.end(),
                [hostileGuid](std::pair<Guid, Unit*> const& existing) {
                    return existing.first == hostileGuid;
                })) {
            estimate.reason = "periodic_power_assist_component_duplicate_or_invalid_hostile";
            return estimate;
        }
        hostileReferences.emplace_back(hostileGuid, hostileUnit);
    }

    if (hostileReferences.empty()) {
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "periodic_power_assist_component_has_no_hostile_references";
        return estimate;
    }

    float const spellThreatMultiplier = sSpellMgr.GetSpellThreatMultiplier(spellInfo);
    float const totalAssistThreat =
        static_cast<float>(effectivePowerGain) * 0.5f * spellThreatMultiplier;
    float const threatPerReference =
        totalAssistThreat / static_cast<float>(hostileReferences.size());
    if (!std::isfinite(spellThreatMultiplier) || spellThreatMultiplier < 0.0f ||
        !std::isfinite(totalAssistThreat) || totalAssistThreat < 0.0f ||
        !std::isfinite(threatPerReference) || threatPerReference < 0.0f) {
        estimate.reason = "periodic_power_assist_component_invalid_core_multiplier_or_fanout";
        return estimate;
    }

    Guid const casterGuid = realCaster->GetObjectGuid().GetRawValue();
    if (!casterGuid) {
        estimate.reason = "periodic_power_assist_component_caster_guid_missing";
        return estimate;
    }

    for (std::pair<Guid, Unit*> const& hostileReference : hostileReferences) {
        Unit* hostileUnit = hostileReference.second;
        bool const assistSuppressedByHardCC =
            hostileUnit->HasUnitState(UNIT_STATE_CONFUSED | UNIT_STATE_FLEEING | UNIT_STATE_ISOLATED) ||
            (hostileUnit->HasUnitState(UNIT_STATE_STUNNED) &&
             hostileUnit->HasBreakableByDamageAuraType(SPELL_AURA_MOD_STUN, 0));
        float const coreInputThreat = assistSuppressedByHardCC ? 0.0f : threatPerReference;
        float const threatPoints = ThreatCalcHelper::CalcThreat(
            realCaster, coreInputThreat, false, spellInfo->GetSpellSchoolMask(), spellInfo);
        if (!std::isfinite(threatPoints) || threatPoints < 0.0f) {
            estimate.reason = "periodic_power_assist_component_invalid_core_threat";
            estimate.impacts.clear();
            return estimate;
        }

        ThreatImpactEntry impact;
        impact.threatOwnerGuid = casterGuid;
        impact.hostileGuid = hostileReference.first;
        impact.threatPoints = threatPoints;
        impact.source = ThreatImpactSource::PeriodicPowerAssist;
        impact.bound = ThreatImpactBound::Exact;
        estimate.impacts.push_back(impact);
    }

    return estimate;
}



// Estimate only the direct threat component of one already-applied
// SPELL_AURA_PERIODIC_MANA_LEECH tick. Core threat is based on the caster's
// *effective* ModifyPower gain, not the raw amount drained from the target.
// The effect adds that amount directly to the leeched hostile's ThreatManager;
// it is not HostileRefManager assist fan-out.
inline ThreatImpactEstimate EstimateAppliedPeriodicManaLeechComponent(
    Unit* realCaster, Unit* leechedTarget, std::uint32_t effectiveCasterPowerGain,
    Powers powerType, SpellEntry const* spellInfo, SpellEffectIndex effectIndex,
    std::uint32_t snapshotEpoch)
{
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = snapshotEpoch;
    estimate.reason = "periodic_mana_leech_component_only";

    bool const validEffectIndex = effectIndex >= EFFECT_INDEX_0 &&
        effectIndex < MAX_EFFECT_INDEX;
    bool const periodicManaLeech = spellInfo && validEffectIndex &&
        spellInfo->Effect[effectIndex] == SPELL_EFFECT_APPLY_AURA &&
        spellInfo->EffectApplyAuraName[effectIndex] == SPELL_AURA_PERIODIC_MANA_LEECH;

    if (!snapshotEpoch || !realCaster || !leechedTarget || !spellInfo ||
        !validEffectIndex || !periodicManaLeech ||
        !realCaster->IsAlive() || !leechedTarget->IsAlive() ||
        !realCaster->IsInWorld() || !leechedTarget->IsInWorld() ||
        !realCaster->IsInMap(leechedTarget) ||
        powerType < POWER_MANA || powerType >= MAX_POWERS ||
        spellInfo->EffectMiscValue[effectIndex] != static_cast<int32>(powerType) ||
        leechedTarget->GetPowerType() != powerType) {
        estimate.reason = "periodic_mana_leech_component_missing_or_ineligible_core_state";
        return estimate;
    }

    // Unit::AddThreat returns before ThreatManager::addThreat for targets that
    // cannot own a hostile threat list, and for EX4_NO_HARMFUL_THREAT spells.
    if (!leechedTarget->CanHaveThreatList() ||
        spellInfo->HasAttribute(SPELL_ATTR_EX4_NO_HARMFUL_THREAT)) {
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "periodic_mana_leech_core_add_threat_suppressed";
        return estimate;
    }

    // EX_NO_THREAT means addThreatDirectly may only update an existing online
    // or offline reference. This component cannot prove that full lookup set
    // from a scalar snapshot, so it must not invent a new reference.
    if (spellInfo->HasAttribute(SPELL_ATTR_EX_NO_THREAT)) {
        estimate.reason = "periodic_mana_leech_no_new_threat_reference_unproven";
        return estimate;
    }

    if (realCaster->GetTypeId() == TYPEID_PLAYER &&
        static_cast<Player*>(realCaster)->IsGameMaster()) {
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "periodic_mana_leech_core_rejects_gm_threat_owner";
        return estimate;
    }

    if (!effectiveCasterPowerGain) {
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "periodic_mana_leech_has_no_effective_caster_power_gain";
        return estimate;
    }

    float const spellThreatMultiplier = sSpellMgr.GetSpellThreatMultiplier(spellInfo);
    float const threatBeforeCoreModifiers =
        static_cast<float>(effectiveCasterPowerGain) * 0.5f * spellThreatMultiplier;
    if (!std::isfinite(spellThreatMultiplier) || spellThreatMultiplier < 0.0f ||
        !std::isfinite(threatBeforeCoreModifiers) || threatBeforeCoreModifiers < 0.0f) {
        estimate.reason = "periodic_mana_leech_invalid_core_spell_multiplier";
        return estimate;
    }

    Guid const casterGuid = realCaster->GetObjectGuid().GetRawValue();
    Guid const hostileGuid = leechedTarget->GetObjectGuid().GetRawValue();
    if (!casterGuid || !hostileGuid || casterGuid == hostileGuid) {
        estimate.reason = "periodic_mana_leech_invalid_actor_guids";
        return estimate;
    }

    float const threatPoints = ThreatCalcHelper::CalcThreat(
        realCaster, threatBeforeCoreModifiers, false,
        spellInfo->GetSpellSchoolMask(), spellInfo);
    if (!std::isfinite(threatPoints) || threatPoints < 0.0f) {
        estimate.reason = "periodic_mana_leech_invalid_core_threat";
        return estimate;
    }

    ThreatImpactEntry impact;
    impact.threatOwnerGuid = casterGuid;
    impact.hostileGuid = hostileGuid;
    impact.threatPoints = threatPoints;
    impact.source = ThreatImpactSource::PeriodicManaLeech;
    impact.bound = ThreatImpactBound::Exact;
    estimate.impacts.push_back(impact);

    // Mark of Kazzak's final-mana explosion and Improved Drain Mana's
    // additional periodic damage are separate Core side effects. Keep the
    // enclosing estimate Unknown even though this applied mana-gain component
    // is exact; callers must model or conservatively block those extra rows.
    if (spellInfo->Id == 21056 ||
        realCaster->HasAura(17864, EFFECT_INDEX_0) ||
        realCaster->HasAura(18393, EFFECT_INDEX_0)) {
        estimate.reason = "periodic_mana_leech_has_additional_core_explosion_or_damage_side_effect";
    }

    return estimate;
}

} // namespace PartyBotEngine

#endif
