/*
 * F58f natural Core spell-direct damage/mitigation observation fixture.
 *
 * A grouped in-world Player receives a real Shadow Bolt while protected by a
 * real Power Word: Shield. The observer must retain actual HP loss and spell
 * CleanDamage absorb/resist separately from physical melee mitigation.
 */

#include "CoreCombatSimulator.h"

#include "Creature.h"
#include "Group/Group.h"
#include "Log.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "PartyCoordinator.h"
#include "Player.h"
#include "SpellCaster.h"
#include "SpellMgr.h"
#include "World.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

namespace PartyBotEngine
{
namespace
{
constexpr uint32 ShadowBoltRank10SpellId = 25307;
constexpr uint32 PowerWordShieldRank1SpellId = 17;
constexpr uint32 WeakenedSoulSpellId = 6788;
constexpr uint32 FixtureHealth = 100000;

uint32 FindSpellDamageFixtureCreatureEntry()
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
} // namespace

bool RunNaturalSpellDirectDamageObservationSimulatorSmokeTest(
    Map& map, Player* target, uint32 hostileFaction)
{
    SpellEntry const* damageSpell =
        sSpellMgr.GetSpellEntry(ShadowBoltRank10SpellId);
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
            // Group::Create moves the Player's non-permanent instance binds to
            // the temporary Group. A normal one-member Disband() resets those
            // dungeon instances, which would invalidate later runtime fixtures.
            // Restore every bind to the Player and remove it from the temporary
            // Group first, so Disband() has no instance to reset.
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

        // Disband marks a non-permanently bound Player invalid for its current
        // dungeon. This Group existed only for the fixture, so restore the
        // exact pre-fixture instance-valid state after the binds were returned.
        if (target)
            target->m_instanceValid = originalInstanceValid;
    };

    if (target && target->IsInWorld() && !target->GetGroup())
    {
        // The natural Player-cast fixture is reached from the standalone LOS
        // Priest. Give that same live Player a real, one-member Core Group so
        // the observer is exercised through the grouped-member path.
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
    uint32 const creatureEntry = FindSpellDamageFixtureCreatureEntry();

    bool const spellRowsValid =
        damageSpell &&
        damageSpell->Effect[EFFECT_INDEX_0] == SPELL_EFFECT_SCHOOL_DAMAGE &&
        !damageSpell->HasAttribute(SPELL_ATTR_EX3_TREAT_AS_PERIODIC) &&
        shieldSpell &&
        shieldSpell->Effect[EFFECT_INDEX_0] == SPELL_EFFECT_APPLY_AURA;
    if (!target || !target->IsInWorld() || !group || !group->GetId() ||
        group->isBGGroup() || !creatureEntry || !spellRowsValid)
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F58f fixture preflight failed: target=%u grouped=%u groupId=%u temporaryGroup=%u creature=%u spellRows=%u.",
            target && target->IsInWorld(), group != nullptr,
            group ? group->GetId() : 0u, temporaryGroup != nullptr,
            creatureEntry != 0, spellRowsValid);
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

    Creature* attacker = nullptr;
    ObjectGuid attackerGuidBeforeCleanup;
    bool encounterStarted = false;
    bool passed = false;
    bool matchedEvent = false;
    SpellCastResult castResult = SPELL_FAILED_ERROR;
    uint32 const originalMaxHealth = target->GetMaxHealth();
    uint32 const originalHealth = target->GetHealth();
    bool const hadWeakenedSoulBefore = target->HasAura(WeakenedSoulSpellId);
    uint32 hpLoss = 0;
    uint32 absorbed = 0;
    int32 resisted = 0;
    bool spellMitigationKnown = false;
    bool physicalMitigationKnown = false;
    bool spellPendingBeforeUpdate = false;
    uint32 spellAttempts = 0u;
    uint32 observedDamageType = 0;
    std::vector<ObservedDamageEvent> events;

    do
    {
        // Power Word: Shield cannot be reapplied while Weakened Soul is active.
        // Treat a pre-existing debuff as an unsupported fixture precondition;
        // the aura added by this fixture is removed during cleanup below.
        if (target->HasAura(PowerWordShieldRank1SpellId) || hadWeakenedSoulBefore)
            break;

        attacker = map.SummonCreature(
            creatureEntry, target->GetPositionX() + 2.0f,
            target->GetPositionY(), target->GetPositionZ(),
            target->GetOrientation());
        if (!attacker)
            break;

        attackerGuidBeforeCleanup = attacker->GetObjectGuid();
        attacker->SetFactionTemplateId(hostileFaction);
        // Keep the fixture caster above the level-60 Player so a bounded
        // natural spell-hit retry is not dominated by level-based misses.
        attacker->SetLevel(std::max<uint32>(target->GetLevel(), 63u));
        attacker->SetMaxHealth(FixtureHealth);
        attacker->SetHealth(FixtureHealth);
        attacker->SetInCombatWith(target);
        target->SetInCombatWith(attacker);

        if (coordinator->HasActiveEncounter())
            coordinator->CloseEncounter(WorldTimer::getMSTime(), "simulator_f58f_reset");
        coordinator->InvalidateSnapshot();

        PartySnapshot snapshot;
        snapshot.groupId = group->GetId();
        snapshot.mapId = map.GetId();
        snapshot.instanceId = map.GetInstanceId();
        snapshot.epoch = coordinator->NextSnapshotEpoch();
        snapshot.capturedAtMs = WorldTimer::getMSTime();
        PartyMemberSnapshot member;
        member.guid = target->GetObjectGuid().GetRawValue();
        member.mapId = map.GetId();
        member.instanceId = map.GetInstanceId();
        member.health = target->GetHealth();
        member.maxHealth = target->GetMaxHealth();
        member.online = true;
        member.alive = target->IsAlive();
        member.inCombat = true;
        snapshot.members.push_back(member);

        EncounterTransition const transition =
            coordinator->ObserveEncounter(snapshot, snapshot.capturedAtMs, 30000u);
        encounterStarted =
            transition.kind == EncounterTransitionKind::Started &&
            coordinator->HasActiveEncounter() &&
            coordinator->GetEncounterGroupId() == group->GetId() &&
            coordinator->GetEncounterMapId() == map.GetId() &&
            coordinator->GetEncounterInstanceId() == map.GetInstanceId();
        if (!encounterStarted)
            break;

        // Age the encounter before the damage sample so the event is fresh
        // inside the complete one-second history query.
        std::this_thread::sleep_for(std::chrono::milliseconds(1050));

        target->SetMaxHealth(FixtureHealth);
        target->SetHealth(FixtureHealth);
        SpellCastResult const shieldResult = target->CastSpell(
            target, shieldSpell, true, nullptr, nullptr, target->GetObjectGuid());
        if (shieldResult != SPELL_CAST_OK ||
            !target->HasAura(PowerWordShieldRank1SpellId))
            break;

        // A triggered CastSpell resolves through the real Core spell pipeline,
        // but SPELL_CAST_OK can still end in a miss/resist with no health event.
        // Retry only that natural outcome, bounded and fail-closed; never inject
        // CleanDamage or synthesize an observation.
        uint32 const maxSpellAttempts = 16u;
        spellAttempts = 0u;
        bool spellSettled = true;
        while (spellAttempts < maxSpellAttempts && hpLoss == 0u)
        {
            if (!target->HasAura(PowerWordShieldRank1SpellId))
                break;

            uint32 const attemptHealthBefore = target->GetHealth();
            castResult = attacker->CastSpell(
                target, damageSpell, true, nullptr, nullptr,
                attacker->GetObjectGuid());
            if (castResult != SPELL_CAST_OK)
                break;

            bool const pendingThisAttempt =
                attacker->IsNonMeleeSpellCasted(false);
            spellPendingBeforeUpdate =
                spellPendingBeforeUpdate || pendingThisAttempt;

            // Spell::prepare queues a Core SpellEvent even for triggered
            // spells. Shadow Bolt has projectile speed, so it can leave the
            // non-melee cast slot before its delayed impact is delivered.
            // Always advance only Unit's event processor; the virtual
            // Creature::Update would also run Creature AI and can inject an
            // unrelated melee hit into this spell-only fixture.
            attacker->Unit::Update(4000u, 4000u);
            spellSettled = !attacker->IsNonMeleeSpellCasted(false);
            ++spellAttempts;

            uint32 const attemptHealthAfter = target->GetHealth();
            hpLoss = attemptHealthBefore > attemptHealthAfter
                ? attemptHealthBefore - attemptHealthAfter : 0u;
            if (hpLoss > 0u || !spellSettled)
                break;
        }
        if (castResult != SPELL_CAST_OK || !spellSettled || !hpLoss)
            break;

        uint32 const nowMs = WorldTimer::getMSTime();
        if (!coordinator->CopyRecentObservedDamageEvents(
                target->GetObjectGuid().GetRawValue(), nowMs, 1000u, events))
            break;

        Guid const attackerRaw = attacker->GetObjectGuid().GetRawValue();
        Guid const targetRaw = target->GetObjectGuid().GetRawValue();
        auto event = std::find_if(
            events.begin(), events.end(),
            [attackerRaw, targetRaw](ObservedDamageEvent const& row)
            {
                return row.attackerGuid == attackerRaw &&
                       row.targetGuid == targetRaw &&
                       row.spellId == ShadowBoltRank10SpellId;
            });
        if (event == events.end())
            break;

        matchedEvent = true;
        absorbed = event->spellAbsorbedAmount;
        resisted = event->spellResistedAmount;
        spellMitigationKnown = event->spellMitigationDetailsKnown;
        physicalMitigationKnown = event->mitigationDetailsKnown;
        observedDamageType = event->damageType;

        bool const spellEvidenceValid =
            spellMitigationKnown && absorbed > 0 && resisted >= 0;
        bool const physicalEvidenceUnknown =
            !physicalMitigationKnown &&
            event->physicalMitigationAmount == 0 &&
            event->absorbedAmount == 0 &&
            event->resistedAmount == 0;
        passed =
            observedDamageType == static_cast<uint8>(SPELL_DIRECT_DAMAGE) &&
            event->damageAmount == hpLoss &&
            event->healthBefore - event->healthAfter == hpLoss &&
            spellEvidenceValid && physicalEvidenceUnknown;
    }
    while (false);

    if (target->HasAura(PowerWordShieldRank1SpellId))
        target->RemoveAurasDueToSpell(PowerWordShieldRank1SpellId);
    // PWS applies Weakened Soul (6788) as a real secondary effect. Remove only
    // the debuff introduced by this fixture, preserving any pre-existing one.
    if (!hadWeakenedSoulBefore && target->HasAura(WeakenedSoulSpellId))
        target->RemoveAurasDueToSpell(WeakenedSoulSpellId);
    target->SetMaxHealth(originalMaxHealth);
    target->SetHealth(std::min(originalHealth, originalMaxHealth));
    if (attacker)
    {
        map.AddObjectToRemoveList(attacker);
        map.Update(1);
    }
    if (encounterStarted && coordinator->HasActiveEncounter())
        coordinator->CloseEncounter(WorldTimer::getMSTime(), "simulator_f58f_complete");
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
    bool const cleanup =
        !target->HasAura(PowerWordShieldRank1SpellId) && weakenedSoulRestored &&
        (!attackerGuidBeforeCleanup ||
         map.GetCreature(attackerGuidBeforeCleanup) == nullptr) &&
        (!ownsTemporaryGroup || target->GetGroup() == nullptr) &&
        groupBindingsRestored && instanceBindingsRestored &&
        instanceValidityRestored;
    passed = passed && cleanup;

    sLog.Out(LOG_BASIC, passed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F58f spell-direct observation: castResult=%u spellId=%u damageType=%u hpLoss=%u absorbed=%u resisted=%d matched=%u spellMitigationKnown=%u physicalMitigationKnown=%u coordinator=%u eventCount=%u cleanup=%u spellAttempts=%u pendingBeforeUpdate=%u groupBindingsRestored=%u instanceBindingsRestored=%u instanceValidityRestored=%u weakenedSoulBefore=%u weakenedSoulRestored=%u.",
        static_cast<uint32>(castResult), ShadowBoltRank10SpellId,
        observedDamageType, hpLoss, absorbed, resisted, matchedEvent,
        spellMitigationKnown, physicalMitigationKnown,
        encounterStarted, static_cast<uint32>(events.size()), cleanup,
        spellAttempts, spellPendingBeforeUpdate, groupBindingsRestored,
        instanceBindingsRestored, instanceValidityRestored,
        hadWeakenedSoulBefore, weakenedSoulRestored);

    if (passed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F58f used a real Core Shadow Bolt direct-damage cast against a grouped Player, recorded the actual HP delta and spell-specific absorb/resist evidence, kept physical mitigation unknown, and left F58d melee-only.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F58f natural spell-direct damage observation fixture failed.");

    return passed;
}
} // namespace PartyBotEngine
