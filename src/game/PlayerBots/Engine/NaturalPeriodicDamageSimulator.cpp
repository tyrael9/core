/*
 * F58g natural Core periodic-damage observation fixture.
 *
 * A hostile Creature applies a real, finite Shadow Word: Pain Aura to a
 * grouped Player. Two natural Aura::PeriodicTick executions must reconcile
 * with the aura's live tick counter and post-mitigation DOT observations.
 */

#include "CoreCombatSimulator.h"

#include "Creature.h"
#include "Group/Group.h"
#include "Log.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "PartyCoordinator.h"
#include "PeriodicDamageObservationPolicy.h"
#include "Player.h"
#include "SpellAuras.h"
#include "SpellCaster.h"
#include "SpellMgr.h"
#include "World.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <thread>
#include <string>
#include <vector>

namespace PartyBotEngine
{
namespace
{
constexpr uint32 ShadowWordPainRank8SpellId = 10894;
constexpr uint32 PowerWordShieldRank1SpellId = 17;
constexpr uint32 WeakenedSoulSpellId = 6788;
constexpr uint32 FixtureHealth = 100000;

uint32 FindPeriodicDamageFixtureCreatureEntry()
{
    for (auto const& entry : sObjectMgr.GetCreatureInfoMap())
    {
        CreatureInfo const* info = entry.second.get();
        if (info && info->display_id[0] && info->level_min > 0 &&
            !(info->static_flags1 & CREATURE_STATIC_FLAG_NO_DEFENSE) &&
            !(info->static_flags2 & CREATURE_STATIC_FLAG_2_NO_CRUSHING_BLOWS) &&
            !(info->flags_extra & CREATURE_FLAG_EXTRA_ALWAYS_CRUSH))
            return entry.first;
    }
    return 0;
}

bool CapturePeriodicDamageAura(
    Player* target, uint32 spellId, PeriodicDamageAuraSnapshot& snapshot,
    std::vector<PeriodicDamageAuraSnapshot>& sameSpellAuras)
{
    snapshot = PeriodicDamageAuraSnapshot();
    sameSpellAuras.clear();
    if (!target || !target->IsInWorld())
        return false;

    Group* group = target->GetGroup();
    for (Aura* aura : target->GetAurasByType(SPELL_AURA_PERIODIC_DAMAGE))
    {
        if (!aura || aura->GetId() != spellId)
            continue;

        SpellEntry const* spellInfo = aura->GetSpellProto();
        Modifier const* modifier = aura->GetModifier();
        Unit* caster = aura->GetCaster();
        int32 const duration = aura->GetAuraDuration();
        int32 const maxDuration = aura->GetAuraMaxDuration();
        int32 const period = modifier ? modifier->periodictime : 0;
        int32 const nextTick = aura->GetAuraPeriodicTimer();

        PeriodicDamageAuraSnapshot row;
        row.spellId = spellInfo ? spellInfo->Id : 0;
        row.casterGuid = aura->GetCasterGuid().GetRawValue();
        row.targetGuid = target->GetObjectGuid().GetRawValue();
        row.groupId = group ? group->GetId() : 0;
        row.mapId = target->GetMapId();
        row.instanceId = target->GetInstanceId();
        row.applyTimeSeconds = static_cast<std::uint64_t>(aura->GetAuraApplyTime());
        row.capturedAtMs = WorldTimer::getMSTime();
        row.remainingDurationMs = duration > 0 ? static_cast<uint32>(duration) : 0u;
        row.maxDurationMs = maxDuration > 0 ? static_cast<uint32>(maxDuration) : 0u;
        row.periodMs = period > 0 ? static_cast<uint32>(period) : 0u;
        row.nextTickMs = nextTick > 0 ? static_cast<uint32>(nextTick) : 0u;
        row.completedTicks = aura->GetAuraTicks();
        row.maxTicks = aura->GetAuraMaxTicks();
        row.present = true;
        row.casterResolved = caster && caster->IsInWorld() &&
            caster->GetMap() == target->GetMap() &&
            caster->GetMapId() == target->GetMapId() &&
            caster->GetInstanceId() == target->GetInstanceId();
        row.targetAlive = target->IsAlive();
        row.periodicDamage = spellInfo && modifier &&
            modifier->m_auraname == SPELL_AURA_PERIODIC_DAMAGE &&
            spellInfo->EffectApplyAuraName[aura->GetEffIndex()] ==
                SPELL_AURA_PERIODIC_DAMAGE;
        row.scripted = !spellInfo || spellInfo->ScriptId != 0 ||
            aura->GetAuraScript() != nullptr;
        row.areaAura = aura->IsAreaAura();
        sameSpellAuras.push_back(row);
    }

    if (sameSpellAuras.size() == 1)
        snapshot = sameSpellAuras.front();
    return sameSpellAuras.size() == 1;
}
} // namespace

bool RunNaturalPeriodicDamageObservationSimulatorSmokeTest(
    Map& map, Player* target, uint32 hostileFaction)
{
    SpellEntry const* dotSpell =
        sSpellMgr.GetSpellEntry(ShadowWordPainRank8SpellId);
    SpellEntry const* shieldSpell =
        sSpellMgr.GetSpellEntry(PowerWordShieldRank1SpellId);

    struct InstanceBindingSnapshot
    {
        uint32 mapId;
        DungeonPersistentState* state;
        bool permanent;
    };
    std::vector<InstanceBindingSnapshot> originalInstanceBindings;
    bool const originalInstanceValid = target && target->m_instanceValid;
    if (target)
    {
        for (auto const& entry : target->GetBoundInstances())
            originalInstanceBindings.push_back(
                {entry.first, entry.second.state, entry.second.perm});
    }

    std::unique_ptr<Group> temporaryGroup;
    bool groupRegistered = false;
    bool groupBindingsRestored = true;
    auto cleanupTemporaryGroup = [&]()
    {
        if (!temporaryGroup)
            return;

        if (temporaryGroup->GetId())
        {
            std::vector<InstanceBindingSnapshot> groupBindings;
            for (auto const& entry : temporaryGroup->GetBoundInstances())
                groupBindings.push_back(
                    {entry.first, entry.second.state, entry.second.perm});
            for (auto const& binding : groupBindings)
            {
                if (target && binding.state)
                    target->BindToInstance(binding.state, binding.permanent);
                temporaryGroup->UnbindInstance(binding.mapId, false);
            }
            groupBindingsRestored =
                groupBindingsRestored && temporaryGroup->GetBoundInstances().empty();
            temporaryGroup->Disband(
                true, target ? target->GetObjectGuid() : ObjectGuid());
        }

        if (groupRegistered)
        {
            sObjectMgr.RemoveGroup(temporaryGroup.get());
            groupRegistered = false;
        }
        temporaryGroup.reset();
        if (target)
            target->m_instanceValid = originalInstanceValid;
    };

    if (target && target->IsInWorld() && !target->GetGroup())
    {
        temporaryGroup.reset(new Group());
        if (!temporaryGroup->Create(target->GetObjectGuid(), target->GetName()))
        {
            cleanupTemporaryGroup();
            return false;
        }
        sObjectMgr.AddGroup(temporaryGroup.get());
        groupRegistered = true;
    }

    bool const ownsTemporaryGroup = temporaryGroup != nullptr;
    Group* group = target ? target->GetGroup() : nullptr;
    uint32 const creatureEntry = FindPeriodicDamageFixtureCreatureEntry();
    bool const spellRowsValid =
        dotSpell &&
        dotSpell->Effect[EFFECT_INDEX_0] == SPELL_EFFECT_APPLY_AURA &&
        dotSpell->EffectApplyAuraName[EFFECT_INDEX_0] ==
            SPELL_AURA_PERIODIC_DAMAGE &&
        dotSpell->ScriptId == 0 &&
        shieldSpell &&
        shieldSpell->Effect[EFFECT_INDEX_0] == SPELL_EFFECT_APPLY_AURA;
    if (!target || !target->IsInWorld() || !group || !group->GetId() ||
        group->isBGGroup() || !creatureEntry || !spellRowsValid ||
        target->HasAura(ShadowWordPainRank8SpellId) ||
        target->HasAura(PowerWordShieldRank1SpellId))
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F58g fixture preflight failed: target=%u grouped=%u groupId=%u creature=%u spellRows=%u cleanTarget=%u.",
            target && target->IsInWorld(), group != nullptr,
            group ? group->GetId() : 0u, creatureEntry != 0, spellRowsValid,
            target && !target->HasAura(ShadowWordPainRank8SpellId) &&
                !target->HasAura(PowerWordShieldRank1SpellId));
        if (ownsTemporaryGroup)
            cleanupTemporaryGroup();
        return false;
    }

    std::shared_ptr<PartyCoordinator> coordinator =
        PartyCoordinatorRegistry::GetOrCreate(
            group->GetId(), map.GetId(), map.GetInstanceId());
    if (!coordinator)
    {
        cleanupTemporaryGroup();
        return false;
    }

    Creature* caster = nullptr;
    ObjectGuid casterGuidBeforeCleanup;
    bool encounterStarted = false;
    bool shieldApplied = false;
    bool dotApplied = false;
    bool historyComplete = false;
    bool cleanup = false;
    uint32 stage = 0;
    SpellCastResult shieldResult = SPELL_FAILED_ERROR;
    SpellCastResult castResult = SPELL_FAILED_ERROR;
    bool shieldImmuneBeforeCast = false;
    bool shieldAlreadyActiveBeforeCast = false;
    uint32 targetAuraHolderCountBeforeShield = 0;
    uint32 targetImmunityEntryCountBeforeShield = 0;
    std::string targetAuraSpellIdsBeforeShield;
    uint32 spellAttempts = 0;
    bool casterPendingAfterCast = false;
    uint32 firstTickAdvanceMs = 0, secondTickAdvanceMs = 0;
    uint32 const originalMaxHealth = target->GetMaxHealth();
    uint32 const originalHealth = target->GetHealth();
    bool const hadWeakenedSoulBefore = target->HasAura(WeakenedSoulSpellId);
    std::vector<ObservedDamageEvent> events;
    std::vector<PeriodicDamageAuraSnapshot> currentAuras;
    PeriodicDamageAuraSnapshot before;
    PeriodicDamageAuraSnapshot after;
    PeriodicDamageObservationAssessment assessment;

    do
    {
        caster = map.SummonCreature(
            creatureEntry, target->GetPositionX() + 2.0f,
            target->GetPositionY(), target->GetPositionZ(),
            target->GetOrientation());
        if (!caster)
            break;

        stage = 1;
        casterGuidBeforeCleanup = caster->GetObjectGuid();
        caster->SetFactionTemplateId(hostileFaction);
        caster->SetLevel(std::max<uint32>(target->GetLevel(), 63u));
        caster->SetMaxHealth(FixtureHealth);
        caster->SetHealth(FixtureHealth);
        caster->SetInCombatWith(target);
        target->SetInCombatWith(caster);

        if (coordinator->HasActiveEncounter())
            coordinator->CloseEncounter(WorldTimer::getMSTime(), "simulator_f58g_reset");
        coordinator->InvalidateSnapshot();

        PartySnapshot encounterSnapshot;
        encounterSnapshot.groupId = group->GetId();
        encounterSnapshot.mapId = map.GetId();
        encounterSnapshot.instanceId = map.GetInstanceId();
        encounterSnapshot.epoch = coordinator->NextSnapshotEpoch();
        encounterSnapshot.capturedAtMs = WorldTimer::getMSTime();
        PartyMemberSnapshot member;
        member.guid = target->GetObjectGuid().GetRawValue();
        member.mapId = map.GetId();
        member.instanceId = map.GetInstanceId();
        member.health = target->GetHealth();
        member.maxHealth = target->GetMaxHealth();
        member.online = true;
        member.alive = target->IsAlive();
        member.inCombat = true;
        encounterSnapshot.members.push_back(member);

        EncounterTransition const transition = coordinator->ObserveEncounter(
            encounterSnapshot, encounterSnapshot.capturedAtMs, 30000u);
        encounterStarted =
            transition.kind == EncounterTransitionKind::Started &&
            coordinator->HasActiveEncounter() &&
            coordinator->GetEncounterGroupId() == group->GetId() &&
            coordinator->GetEncounterMapId() == map.GetId() &&
            coordinator->GetEncounterInstanceId() == map.GetInstanceId();
        if (!encounterStarted)
            break;
        stage = 2;
        // This fixture needs to apply a real PWS absorb. If Weakened Soul
        // already exists, Core must reject the cast; preserve that state and
        // fail closed rather than removing a pre-existing debuff.
        if (hadWeakenedSoulBefore)
            break;

        target->SetMaxHealth(FixtureHealth);
        target->SetHealth(FixtureHealth);
        shieldImmuneBeforeCast = target->IsImmuneToSpell(shieldSpell, true);
        shieldAlreadyActiveBeforeCast = target->HasAura(PowerWordShieldRank1SpellId);
        targetAuraHolderCountBeforeShield = static_cast<uint32>(
            target->GetSpellAuraHolderMap().size());
        for (auto const& immunityList : target->m_spellImmune)
            targetImmunityEntryCountBeforeShield +=
                static_cast<uint32>(immunityList.size());
        for (auto const& auraEntry : target->GetSpellAuraHolderMap())
        {
            if (!targetAuraSpellIdsBeforeShield.empty())
                targetAuraSpellIdsBeforeShield += ",";
            targetAuraSpellIdsBeforeShield += std::to_string(auraEntry.first);
        }
        shieldResult = target->CastSpell(
            target, shieldSpell, true, nullptr, nullptr,
            target->GetObjectGuid());
        shieldApplied = shieldResult == SPELL_CAST_OK &&
            target->HasAura(PowerWordShieldRank1SpellId);
        if (!shieldApplied)
            break;
        stage = 3;

        // Triggered casts can still enter Core's SpellEvent queue. Advance
        // only the real Unit event processors for a short bounded interval
        // before taking the baseline Aura snapshot; this is deliberately
        // shorter than SW:P's periodic cadence, so ticksBefore must remain 0.
        uint32 const maxSpellAttempts = 16u;
        while (spellAttempts < maxSpellAttempts && !dotApplied)
        {
            castResult = caster->CastSpell(
                target, dotSpell, true, nullptr, nullptr,
                caster->GetObjectGuid());
            ++spellAttempts;
            if (castResult != SPELL_CAST_OK)
                break;

            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            caster->Unit::Update(100u, 100u);
            target->Unit::Update(100u, 100u);
            casterPendingAfterCast = caster->IsNonMeleeSpellCasted(false);

            std::vector<PeriodicDamageAuraSnapshot> appliedAuras;
            PeriodicDamageAuraSnapshot applied;
            bool const capturedUniqueAura = CapturePeriodicDamageAura(
                target, ShadowWordPainRank8SpellId, applied, appliedAuras);
            if (capturedUniqueAura)
            {
                before = applied;
                dotApplied = true;
                stage = 4;
            }
            else if (!appliedAuras.empty())
            {
                // An existing/overlapping application is not a retryable miss.
                break;
            }
        }
        if (!dotApplied)
            break;

        if (before.periodMs < 1000u || before.periodMs > 4000u ||
            !before.nextTickMs || before.nextTickMs > before.periodMs)
            break;

        stage = 5;
        firstTickAdvanceMs = before.nextTickMs + 50u;
        std::this_thread::sleep_for(
            std::chrono::milliseconds(firstTickAdvanceMs));
        target->Unit::Update(firstTickAdvanceMs, firstTickAdvanceMs);

        PeriodicDamageAuraSnapshot afterFirstTick;
        std::vector<PeriodicDamageAuraSnapshot> firstTickAuras;
        if (!CapturePeriodicDamageAura(
                target, ShadowWordPainRank8SpellId,
                afterFirstTick, firstTickAuras) ||
            afterFirstTick.completedTicks != before.completedTicks + 1u ||
            !afterFirstTick.nextTickMs ||
            afterFirstTick.nextTickMs > afterFirstTick.periodMs)
            break;
        stage = 6;

        secondTickAdvanceMs = afterFirstTick.nextTickMs + 50u;
        std::this_thread::sleep_for(
            std::chrono::milliseconds(secondTickAdvanceMs));
        target->Unit::Update(secondTickAdvanceMs, secondTickAdvanceMs);

        if (!CapturePeriodicDamageAura(
                target, ShadowWordPainRank8SpellId, after, currentAuras))
            break;

        uint32 const nowMs = WorldTimer::getMSTime();
        uint32 const windowMs = before.periodMs + 500u;
        historyComplete = windowMs <= PartyCoordinator::MaxObservedDamageWindowMs &&
            coordinator->CopyRecentObservedDamageEvents(
                target->GetObjectGuid().GetRawValue(), nowMs, windowMs, events);

        if (historyComplete)
        {
            stage = 7;
            dotApplied = AssessPeriodicDamageObservation(
                before, after, currentAuras, events, historyComplete, assessment);
        }
    }
    while (false);

    if (target->HasAura(ShadowWordPainRank8SpellId))
        target->RemoveAurasDueToSpell(ShadowWordPainRank8SpellId);
    if (target->HasAura(PowerWordShieldRank1SpellId))
        target->RemoveAurasDueToSpell(PowerWordShieldRank1SpellId);
    // PWS applies Weakened Soul (6788) as a real secondary Aura. Remove only
    // the debuff introduced by this fixture; keep a pre-existing aura intact.
    if (!hadWeakenedSoulBefore && target->HasAura(WeakenedSoulSpellId))
        target->RemoveAurasDueToSpell(WeakenedSoulSpellId);
    target->SetMaxHealth(originalMaxHealth);
    target->SetHealth(std::min(originalHealth, originalMaxHealth));

    if (caster)
    {
        map.AddObjectToRemoveList(caster);
        map.Update(1);
    }
    if (encounterStarted && coordinator->HasActiveEncounter())
        coordinator->CloseEncounter(WorldTimer::getMSTime(), "simulator_f58g_complete");
    coordinator->InvalidateSnapshot();

    cleanupTemporaryGroup();
    bool instanceBindingsRestored =
        target->GetBoundInstances().size() == originalInstanceBindings.size();
    for (auto const& binding : originalInstanceBindings)
    {
        InstancePlayerBind* restored = target->GetBoundInstance(binding.mapId);
        if (!restored || restored->state != binding.state ||
            restored->perm != binding.permanent)
            instanceBindingsRestored = false;
    }
    bool const instanceValidityRestored =
        target->m_instanceValid == originalInstanceValid;
    bool const weakenedSoulRestored =
        target->HasAura(WeakenedSoulSpellId) == hadWeakenedSoulBefore;
    cleanup =
        !target->HasAura(ShadowWordPainRank8SpellId) &&
        !target->HasAura(PowerWordShieldRank1SpellId) && weakenedSoulRestored &&
        (!casterGuidBeforeCleanup ||
            map.GetCreature(casterGuidBeforeCleanup) == nullptr) &&
        (!ownsTemporaryGroup || target->GetGroup() == nullptr) &&
        groupBindingsRestored && instanceBindingsRestored &&
        instanceValidityRestored;

    bool const passed =
        dotApplied && historyComplete && assessment.complete &&
        assessment.tickCount >= 2u && assessment.totalHealthLoss > 0u &&
        assessment.totalAbsorbed > 0u && cleanup;

    sLog.Out(LOG_BASIC, passed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F58g periodic damage observation: spellId=%u caster=%llu target=%llu periodMs=%u ticksBefore=%u ticksAfter=%u events=%u hpLoss=%llu absorbed=%llu resisted=%llu firstTickAdvanceMs=%u secondTickAdvanceMs=%u historyComplete=%u cleanup=%u reason=%u stage=%u encounter=%u shieldResult=%u castResult=%u attempts=%u casterPending=%u auraCount=%u shieldImmune=%u shieldAlreadyActive=%u targetAuraHolders=%u immunityEntries=%u targetAuraIds=%s weakenedSoulBefore=%u weakenedSoulRestored=%u.",
        ShadowWordPainRank8SpellId,
        static_cast<unsigned long long>(before.casterGuid),
        static_cast<unsigned long long>(before.targetGuid),
        before.periodMs, before.completedTicks, after.completedTicks,
        static_cast<uint32>(events.size()),
        static_cast<unsigned long long>(assessment.totalHealthLoss),
        static_cast<unsigned long long>(assessment.totalAbsorbed),
        static_cast<unsigned long long>(assessment.totalResisted),
        firstTickAdvanceMs, secondTickAdvanceMs, historyComplete, cleanup,
        static_cast<uint32>(assessment.reason), stage, encounterStarted,
        static_cast<uint32>(shieldResult), static_cast<uint32>(castResult),
        spellAttempts, casterPendingAfterCast,
        static_cast<uint32>(currentAuras.size()), shieldImmuneBeforeCast,
        shieldAlreadyActiveBeforeCast, targetAuraHolderCountBeforeShield,
        targetImmunityEntryCountBeforeShield,
        targetAuraSpellIdsBeforeShield.c_str(),
        hadWeakenedSoulBefore, weakenedSoulRestored);

    if (passed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F58g observed two natural Core Shadow Word: Pain DOT ticks with exact caster/target/spell/shard attribution, real Aura tick-counter and timer progression, distinct period-spaced timestamps, actual HP loss and captured periodic absorb/resist; scripted, refreshed and overlapping applications remain fail-closed.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F58g natural periodic-damage observation fixture failed.");

    return passed;
}

bool RunNaturalPeriodicDamageRefreshSimulatorSmokeTest(
    Map& map, Player* target, uint32 hostileFaction)
{
    SpellEntry const* dotSpell =
        sSpellMgr.GetSpellEntry(ShadowWordPainRank8SpellId);
    uint32 const creatureEntry = FindPeriodicDamageFixtureCreatureEntry();
    if (!target || !target->IsInWorld() || target->HasAura(ShadowWordPainRank8SpellId) ||
        !dotSpell || dotSpell->ScriptId != 0 ||
        dotSpell->Effect[EFFECT_INDEX_0] != SPELL_EFFECT_APPLY_AURA ||
        dotSpell->EffectApplyAuraName[EFFECT_INDEX_0] != SPELL_AURA_PERIODIC_DAMAGE ||
        !creatureEntry)
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F58q fixture preflight failed: target=%u cleanAura=%u spell=%u creature=%u.",
            target && target->IsInWorld(),
            target && !target->HasAura(ShadowWordPainRank8SpellId),
            dotSpell != nullptr, creatureEntry != 0u);
        return false;
    }

    // Keep the real Core Spell/Aura reapplication deterministic: this fixture
    // tests refresh semantics, not random spell-hit outcomes.
    SpellEntry* const mutableDotSpell = const_cast<SpellEntry*>(dotSpell);
    uint32 const originalDotSpellAttributesEx3 = dotSpell->AttributesEx3;
    bool const dotSpellAlwaysHitEligible = true;

    struct InstanceBindingSnapshot
    {
        uint32 mapId;
        DungeonPersistentState* state;
        bool permanent;
    };
    std::vector<InstanceBindingSnapshot> originalInstanceBindings;
    bool const originalInstanceValid = target->m_instanceValid;
    for (auto const& entry : target->GetBoundInstances())
        originalInstanceBindings.push_back(
            {entry.first, entry.second.state, entry.second.perm});

    std::unique_ptr<Group> temporaryGroup;
    bool groupRegistered = false;
    bool groupBindingsRestored = true;
    auto cleanupTemporaryGroup = [&]()
    {
        if (!temporaryGroup)
            return;

        if (temporaryGroup->GetId())
        {
            std::vector<InstanceBindingSnapshot> groupBindings;
            for (auto const& entry : temporaryGroup->GetBoundInstances())
                groupBindings.push_back(
                    {entry.first, entry.second.state, entry.second.perm});
            for (auto const& binding : groupBindings)
            {
                if (binding.state)
                    target->BindToInstance(binding.state, binding.permanent);
                temporaryGroup->UnbindInstance(binding.mapId, false);
            }
            groupBindingsRestored =
                groupBindingsRestored && temporaryGroup->GetBoundInstances().empty();
            temporaryGroup->Disband(true, target->GetObjectGuid());
        }

        if (groupRegistered)
        {
            sObjectMgr.RemoveGroup(temporaryGroup.get());
            groupRegistered = false;
        }
        temporaryGroup.reset();
        target->m_instanceValid = originalInstanceValid;
    };

    if (!target->GetGroup())
    {
        temporaryGroup.reset(new Group());
        if (!temporaryGroup->Create(target->GetObjectGuid(), target->GetName()))
        {
            cleanupTemporaryGroup();
            return false;
        }
        sObjectMgr.AddGroup(temporaryGroup.get());
        groupRegistered = true;
    }

    bool const ownsTemporaryGroup = temporaryGroup != nullptr;
    Group* group = target->GetGroup();
    if (!group || !group->GetId() || group->isBGGroup())
    {
        cleanupTemporaryGroup();
        return false;
    }

    std::shared_ptr<PartyCoordinator> coordinator =
        PartyCoordinatorRegistry::GetOrCreate(
            group->GetId(), map.GetId(), map.GetInstanceId());
    if (!coordinator)
    {
        cleanupTemporaryGroup();
        return false;
    }

    uint32 const originalMaxHealth = target->GetMaxHealth();
    uint32 const originalHealth = target->GetHealth();
    int32 const originalShadowResistance =
        target->GetInt32Value(UNIT_FIELD_RESISTANCES + SPELL_SCHOOL_SHADOW);
    Creature* caster = nullptr;
    ObjectGuid casterGuid;
    bool encounterStarted = false;
    bool initialCastAccepted = false;
    bool initialAuraApplied = false;
    bool naturalTickObserved = false;
    bool refreshCastAccepted = false;
    bool sameAuraIdentity = false;
    bool applyTimeAdvanced = false;
    bool tickCounterReset = false;
    bool periodicTimerReset = false;
    bool durationExtended = false;
    bool eventHistoryComplete = false;
    bool oneNaturalTickEvent = false;
    bool refreshRejected = false;
    bool noPartialOutput = false;
    bool cleanup = false;
    bool dotSpellRowRestored = false;
    uint32 initialCastAttempts = 0u;
    SpellCastResult initialCastResult = SPELL_FAILED_ERROR;
    SpellCastResult refreshCastResult = SPELL_FAILED_ERROR;
    uint32 firstTickAdvanceMs = 0u;
    uint32 eventCount = 0u;
    uint32 tickHpLoss = 0u;
    uint32 tickEventDamage = 0u;
    PeriodicDamageAuraSnapshot initialAuraSnapshot;
    PeriodicDamageAuraSnapshot afterTickSnapshot;
    PeriodicDamageAuraSnapshot beforeRefresh;
    PeriodicDamageAuraSnapshot afterRefresh;
    std::vector<PeriodicDamageAuraSnapshot> currentAuras;
    std::vector<ObservedDamageEvent> events;
    PeriodicDamageObservationAssessment assessment;

    mutableDotSpell->AttributesEx3 |= SPELL_ATTR_EX3_ALWAYS_HIT;
    target->SetMaxHealth(FixtureHealth);
    target->SetHealth(FixtureHealth);
    target->SetInt32Value(
        UNIT_FIELD_RESISTANCES + SPELL_SCHOOL_SHADOW, 0);

    do
    {
        caster = map.SummonCreature(
            creatureEntry, target->GetPositionX() + 2.0f,
            target->GetPositionY(), target->GetPositionZ(),
            target->GetOrientation());
        if (!caster)
            break;

        casterGuid = caster->GetObjectGuid();
        caster->SetFactionTemplateId(hostileFaction);
        caster->SetLevel(std::max<uint32>(target->GetLevel(), 63u));
        caster->SetMaxHealth(FixtureHealth);
        caster->SetHealth(FixtureHealth);
        caster->SetInCombatWith(target);
        target->SetInCombatWith(caster);

        if (coordinator->HasActiveEncounter())
            coordinator->CloseEncounter(
                WorldTimer::getMSTime(), "simulator_f58q_reset");
        coordinator->InvalidateSnapshot();

        PartySnapshot encounterSnapshot;
        encounterSnapshot.groupId = group->GetId();
        encounterSnapshot.mapId = map.GetId();
        encounterSnapshot.instanceId = map.GetInstanceId();
        encounterSnapshot.epoch = coordinator->NextSnapshotEpoch();
        encounterSnapshot.capturedAtMs = WorldTimer::getMSTime();
        PartyMemberSnapshot member;
        member.guid = target->GetObjectGuid().GetRawValue();
        member.mapId = map.GetId();
        member.instanceId = map.GetInstanceId();
        member.health = target->GetHealth();
        member.maxHealth = target->GetMaxHealth();
        member.online = true;
        member.alive = target->IsAlive();
        member.inCombat = true;
        encounterSnapshot.members.push_back(member);

        EncounterTransition const transition = coordinator->ObserveEncounter(
            encounterSnapshot, encounterSnapshot.capturedAtMs, 30000u);
        encounterStarted =
            transition.kind == EncounterTransitionKind::Started &&
            coordinator->HasActiveEncounter() &&
            coordinator->GetEncounterGroupId() == group->GetId() &&
            coordinator->GetEncounterMapId() == map.GetId() &&
            coordinator->GetEncounterInstanceId() == map.GetInstanceId();
        if (!encounterStarted)
            break;

        // Apply a real SW:P Aura. Triggered casts still flow through Core
        // Spell/Aura application; process the caster event queue before
        // capturing the existing live Aura object.
        for (; initialCastAttempts < 16u && !initialAuraApplied;
             ++initialCastAttempts)
        {
            initialCastResult = caster->CastSpell(
                target, dotSpell, true, nullptr, nullptr, caster->GetObjectGuid());
            if (initialCastResult != SPELL_CAST_OK)
                break;

            initialCastAccepted = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(100u));
            caster->Unit::Update(100u, 100u);
            target->Unit::Update(100u, 100u);

            std::vector<PeriodicDamageAuraSnapshot> appliedAuras;
            initialAuraApplied = CapturePeriodicDamageAura(
                target, ShadowWordPainRank8SpellId,
                initialAuraSnapshot, appliedAuras);
            if (!initialAuraApplied && !appliedAuras.empty())
                break;
        }
        if (!initialAuraApplied || !initialAuraSnapshot.nextTickMs ||
            initialAuraSnapshot.periodMs < 1000u ||
            initialAuraSnapshot.periodMs > 4000u)
            break;

        Aura* originalAura = target->GetAura(
            ShadowWordPainRank8SpellId, EFFECT_INDEX_0);
        if (!originalAura)
            break;

        // Advance the actual target Unit so Core's Aura::Update executes one
        // natural PeriodicTick and records its real DOT damage event.
        uint32 const healthBeforeTick = target->GetHealth();
        firstTickAdvanceMs = initialAuraSnapshot.nextTickMs + 50u;
        std::this_thread::sleep_for(
            std::chrono::milliseconds(firstTickAdvanceMs));
        target->Unit::Update(firstTickAdvanceMs, firstTickAdvanceMs);
        tickHpLoss = healthBeforeTick > target->GetHealth()
            ? healthBeforeTick - target->GetHealth() : 0u;

        std::vector<PeriodicDamageAuraSnapshot> afterTickAuras;
        naturalTickObserved = CapturePeriodicDamageAura(
            target, ShadowWordPainRank8SpellId,
            afterTickSnapshot, afterTickAuras) &&
            afterTickSnapshot.completedTicks ==
                initialAuraSnapshot.completedTicks + 1u &&
            afterTickSnapshot.casterGuid == initialAuraSnapshot.casterGuid &&
            afterTickSnapshot.targetGuid == initialAuraSnapshot.targetGuid &&
            afterTickSnapshot.applyTimeSeconds ==
                initialAuraSnapshot.applyTimeSeconds &&
            target->GetAura(ShadowWordPainRank8SpellId, EFFECT_INDEX_0) ==
                originalAura &&
            tickHpLoss > 0u;
        if (!naturalTickObserved)
            break;

        // Advance real Core Aura time while waiting: duration must elapse and
        // the old periodic timer must shrink before the refresh resets both.
        // 1,100ms stays safely inside the next 3,000ms SW:P tick interval while
        // also allowing the second-resolution apply-time to advance.
        std::this_thread::sleep_for(std::chrono::milliseconds(1100u));
        target->Unit::Update(1100u, 1100u);
        std::vector<PeriodicDamageAuraSnapshot> beforeRefreshAuras;
        if (!CapturePeriodicDamageAura(
                target, ShadowWordPainRank8SpellId,
                beforeRefresh, beforeRefreshAuras) ||
            beforeRefresh.completedTicks < 1u ||
            beforeRefresh.applyTimeSeconds !=
                initialAuraSnapshot.applyTimeSeconds ||
            beforeRefresh.nextTickMs == 0u)
            break;
        Aura* auraBeforeRefresh = target->GetAura(
            ShadowWordPainRank8SpellId, EFFECT_INDEX_0);
        if (auraBeforeRefresh != originalAura)
            break;

        // Same caster + same spell: Unit::AddSpellAuraHolder should refresh
        // the existing holder instead of replacing the Aura object.
        refreshCastResult = caster->CastSpell(
            target, dotSpell, true, nullptr, nullptr, caster->GetObjectGuid());
        refreshCastAccepted = refreshCastResult == SPELL_CAST_OK;
        if (!refreshCastAccepted)
            break;

        std::this_thread::sleep_for(std::chrono::milliseconds(100u));
        caster->Unit::Update(100u, 100u);
        target->Unit::Update(100u, 100u);

        Aura* auraAfterRefresh = target->GetAura(
            ShadowWordPainRank8SpellId, EFFECT_INDEX_0);
        sameAuraIdentity = auraBeforeRefresh &&
            auraAfterRefresh == auraBeforeRefresh;
        if (!CapturePeriodicDamageAura(
                target, ShadowWordPainRank8SpellId,
                afterRefresh, currentAuras))
            break;

        applyTimeAdvanced =
            afterRefresh.applyTimeSeconds > beforeRefresh.applyTimeSeconds;
        tickCounterReset = beforeRefresh.completedTicks >= 1u &&
            afterRefresh.completedTicks == 0u;
        periodicTimerReset = afterRefresh.nextTickMs >
                beforeRefresh.nextTickMs &&
            afterRefresh.nextTickMs <= afterRefresh.periodMs;
        durationExtended =
            afterRefresh.remainingDurationMs >
                beforeRefresh.remainingDurationMs &&
            afterRefresh.remainingDurationMs <= afterRefresh.maxDurationMs;

        uint32 const nowMs = WorldTimer::getMSTime();
        // The encounter began only a few seconds ago. The one natural tick is
        // roughly 1.2s old at this point, so use a 2s window that both contains
        // it and stays below the coordinator's encounter-age completeness fence.
        uint32 const windowMs = 2000u;
        eventHistoryComplete = coordinator->CopyRecentObservedDamageEvents(
            target->GetObjectGuid().GetRawValue(), nowMs, windowMs, events);
        for (ObservedDamageEvent const& event : events)
        {
            if (event.attackerGuid != casterGuid.GetRawValue() ||
                event.targetGuid != target->GetObjectGuid().GetRawValue() ||
                event.spellId != ShadowWordPainRank8SpellId)
                continue;

            ++eventCount;
            if (event.damageType == PeriodicDamageEffectType &&
                event.damageAmount > 0u &&
                event.healthBefore > event.healthAfter &&
                event.damageAmount == event.healthBefore - event.healthAfter &&
                event.periodicMitigationDetailsKnown &&
                !event.mitigationDetailsKnown &&
                !event.spellMitigationDetailsKnown)
                tickEventDamage = event.damageAmount;
        }
        oneNaturalTickEvent = eventCount == 1u &&
            tickEventDamage == tickHpLoss;

        bool const accepted = eventHistoryComplete &&
            AssessPeriodicDamageObservation(
                beforeRefresh, afterRefresh, currentAuras,
                events, eventHistoryComplete, assessment);
        refreshRejected = !accepted &&
            assessment.reason ==
                PeriodicDamageObservationReason::RefreshedDuringWindow;
        noPartialOutput = !assessment.complete &&
            assessment.tickCount == 0u &&
            assessment.totalHealthLoss == 0u &&
            assessment.totalAbsorbed == 0u &&
            assessment.totalResisted == 0u &&
            assessment.firstTickAtMs == 0u &&
            assessment.lastTickAtMs == 0u;
    }
    while (false);

    if (target->HasAura(ShadowWordPainRank8SpellId))
        target->RemoveAurasDueToSpell(ShadowWordPainRank8SpellId);
    target->SetInt32Value(
        UNIT_FIELD_RESISTANCES + SPELL_SCHOOL_SHADOW,
        originalShadowResistance);
    target->SetMaxHealth(originalMaxHealth);
    target->SetHealth(std::min(originalHealth, originalMaxHealth));

    if (caster)
    {
        map.AddObjectToRemoveList(caster);
        map.Update(1u);
    }
    mutableDotSpell->AttributesEx3 = originalDotSpellAttributesEx3;
    dotSpellRowRestored = mutableDotSpell->AttributesEx3 ==
        originalDotSpellAttributesEx3;
    if (encounterStarted && coordinator->HasActiveEncounter())
        coordinator->CloseEncounter(
            WorldTimer::getMSTime(), "simulator_f58q_complete");
    coordinator->InvalidateSnapshot();

    cleanupTemporaryGroup();
    bool instanceBindingsRestored =
        target->GetBoundInstances().size() == originalInstanceBindings.size();
    for (auto const& binding : originalInstanceBindings)
    {
        InstancePlayerBind* restored = target->GetBoundInstance(binding.mapId);
        if (!restored || restored->state != binding.state ||
            restored->perm != binding.permanent)
            instanceBindingsRestored = false;
    }
    bool const instanceValidityRestored =
        target->m_instanceValid == originalInstanceValid;
    cleanup = !target->HasAura(ShadowWordPainRank8SpellId) &&
        (!casterGuid || map.GetCreature(casterGuid) == nullptr) &&
        (!ownsTemporaryGroup || target->GetGroup() == nullptr) &&
        groupBindingsRestored && instanceBindingsRestored &&
        instanceValidityRestored &&
        target->GetMaxHealth() == originalMaxHealth &&
        target->GetHealth() == std::min(originalHealth, originalMaxHealth) &&
        target->GetInt32Value(
            UNIT_FIELD_RESISTANCES + SPELL_SCHOOL_SHADOW) ==
            originalShadowResistance;

    bool const passed = encounterStarted && initialCastAccepted &&
        initialAuraApplied && naturalTickObserved && refreshCastAccepted &&
        sameAuraIdentity && applyTimeAdvanced && tickCounterReset &&
        periodicTimerReset && durationExtended && eventHistoryComplete &&
        oneNaturalTickEvent && refreshRejected && noPartialOutput &&
        dotSpellAlwaysHitEligible && dotSpellRowRestored && cleanup;

    sLog.Out(LOG_BASIC, passed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F58q natural SW:P refresh: encounter=%u initialCast=%u attempts=%u initialAura=%u naturalTick=%u tickHpLoss=%u refreshCast=%u sameAura=%u applyTimeAdvanced=%u tickReset=%u timerReset=%u durationExtended=%u eventHistoryComplete=%u events=%u tickEventDamage=%u refreshRejected=%u rejectionReason=%u noPartial=%u alwaysHit=%u spellRowRestored=%u cleanup=%u.",
        encounterStarted ? 1u : 0u, initialCastAccepted ? 1u : 0u,
        initialCastAttempts, initialAuraApplied ? 1u : 0u,
        naturalTickObserved ? 1u : 0u, tickHpLoss,
        refreshCastAccepted ? 1u : 0u, sameAuraIdentity ? 1u : 0u,
        applyTimeAdvanced ? 1u : 0u, tickCounterReset ? 1u : 0u,
        periodicTimerReset ? 1u : 0u, durationExtended ? 1u : 0u,
        eventHistoryComplete ? 1u : 0u, eventCount, tickEventDamage,
        refreshRejected ? 1u : 0u, static_cast<uint32>(assessment.reason),
        noPartialOutput ? 1u : 0u,
        dotSpellAlwaysHitEligible ? 1u : 0u,
        dotSpellRowRestored ? 1u : 0u,
        cleanup ? 1u : 0u);

    if (passed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F58q observed a same-caster SW:P reapplication refreshing the existing Core Aura, resetting its periodic tick/timer and duration, and rejecting the mixed window as RefreshedDuringWindow with no partial observation output.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F58q Core SW:P refresh/reapplication fixture failed.");

    return passed;
}
} // namespace PartyBotEngine
