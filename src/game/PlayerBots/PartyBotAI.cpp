/*
* This program is free software; you can redistribute it and/or modify
* it under the terms of the GNU General Public License as published by
* the Free Software Foundation; either version 2 of the License, or
* (at your option) any later version.
*
* This program is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
* GNU General Public License for more details.
*
* You should have received a copy of the GNU General Public License
* along with this program; if not, write to the Free Software
* Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
*/

#include "PartyBotAI.h"
#include "PartyBotMapObserver.h"
#include "Config/Config.h"
#include "Player.h"
#include "Creature.h"
#include "Map.h"
#include "Maps/GridDefines.h"
#include "CreatureAI.h"
#include "MotionMaster.h"
#include "TargetedMovementGenerator.h"
#include "PointMovementGenerator.h"
#include "ObjectMgr.h"
#include "PlayerBotMgr.h"
#include "Opcodes.h"
#include "World.h"
#include "WorldPacket.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "Chat.h"
#include "Utilities/Random.h"
#include "PartySnapshotBuilder.h"
#include "Engine/DecisionContext.h"
#include "Engine/ResurrectionPolicy.h"
#include "Engine/SpellSnapshotTypes.h"
#include "Engine/GroupRaidAssignmentAuthority.h"
#include "Engine/GroupRaidObservationRegistry.h"
#include "Engine/GroupRosterRegistry.h"
#include "Engine/DirectHealThreatComponents.h"
#include "Engine/CoreThreatImpactEstimator.h"
#include "Engine/ShadowStrategies.h"
#include "Engine/ProductionStrategies.h"
#include "Engine/TankTauntPolicy.h"
#include "Engine/TankLastStandPolicy.h"
#include "Engine/TankShieldBlockPolicy.h"
#include "Engine/TankShieldWallPolicy.h"
#include "Engine/WarriorDefensiveSpellProfile.h"
#include "Engine/CrowdControlPolicy.h"
#include "Engine/ExecutionAuthority.h"
#include "Engine/ThreatBudgetPolicy.h"
#include "Timer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>
#include <limits>

enum PartyBotSpells
{
    PB_SPELL_FOOD = 1131,
    PB_SPELL_DRINK = 1137,
    PB_SPELL_AUTO_SHOT = 75,
    PB_SPELL_SHOOT_WAND = 5019,
    PB_SPELL_HONORLESS_TARGET = 2479,
};

#define PB_UPDATE_INTERVAL 1000
#define PB_MIN_FOLLOW_DIST 3.0f
#define PB_MAX_FOLLOW_DIST 6.0f
#define PB_MIN_FOLLOW_ANGLE 0.0f
#define PB_MAX_FOLLOW_ANGLE 6.0f

namespace
{
    FollowMovementGenerator<Player> const* GetCurrentPartyBotFollow(Player* actor)
    {
        if (!actor || !actor->GetMotionMaster())
            return nullptr;
        MovementGenerator const* current = actor->GetMotionMaster()->GetCurrent();
        if (!current || current->GetMovementGeneratorType() != FOLLOW_MOTION_TYPE)
            return nullptr;
        return static_cast<FollowMovementGenerator<Player> const*>(current);
    }

    // Keep the DBC-only contract beside the owning-Map Bot preflight.
    // Spell retains only cast-instance and resolved-target checks; this profile
    // is evaluated before Engine dispatch can create a Core Spell.
    bool IsSupportedPartyBotDirectDamageSpellProfile(SpellEntry const* spell)
    {
        if (!spell || spell->ScriptId != 0 || spell->speed != 0.0f ||
            !spell->IsDirectDamageSpell() || spell->IsReflectableSpell() ||
            spell->IsAreaOfEffectSpell() || spell->CanTriggerWeaponProcs() ||
            spell->HasDirectThreatIncreaseEffect() || spell->EquippedItemClass != -1 ||
            spell->Effect[0] != SPELL_EFFECT_SCHOOL_DAMAGE ||
            spell->EffectImplicitTargetA[0] != TARGET_UNIT_ENEMY ||
            spell->EffectImplicitTargetB[0] != 0 ||
            spell->EffectRadiusIndex[0] != 0 ||
            spell->EffectChainTarget[0] > 1 ||
            spell->EffectTriggerSpell[0] != 0 ||
            spell->EffectTriggerSpell[1] != 0 ||
            spell->EffectTriggerSpell[2] != 0 ||
            spell->Effect[1] != 0 || spell->Effect[2] != 0 ||
            spell->EffectImplicitTargetA[1] != 0 ||
            spell->EffectImplicitTargetA[2] != 0 ||
            spell->EffectImplicitTargetB[1] != 0 ||
            spell->EffectImplicitTargetB[2] != 0)
            return false;

        for (uint8 index = 0; index < MAX_SPELL_REAGENTS; ++index)
            if (spell->Reagent[index] || spell->ReagentCount[index])
                return false;

        return true;
    }

    PartyBotEngine::ExecutionAuthorityMode GetPartyBotExecutionAuthority(int32 simulatorOverride)
    {
        int32 const configuredValue = simulatorOverride >= 0
            ? simulatorOverride
            : sConfig.GetIntDefault("PlayerBot.EngineAuthority", 0);
        return PartyBotEngine::ResolveExecutionAuthorityMode(configuredValue);
    }

    bool ReserveDirectDamageThreatRows(
        PartyBotEngine::PartyCoordinator& coordinator,
        PartyBotEngine::Guid ownerGuid,
        PartyBotEngine::ActionId actionId,
        PartyBotEngine::ThreatImpactEstimate const& estimate,
        uint32 nowMs)
    {
        using namespace PartyBotEngine;
        if (!ownerGuid || !actionId ||
            estimate.completeness != ThreatImpactCompleteness::Complete ||
            !IsWellFormedThreatImpactEstimate(estimate))
            return false;

        ThreatImpactTotals totals;
        for (ThreatImpactEntry const& impact : estimate.impacts)
        {
            if (impact.threatPoints <= 0.0f)
                continue;
            ThreatImpactKey const key(impact.hostileGuid, impact.threatOwnerGuid);
            totals[key] += static_cast<double>(impact.threatPoints);
            if (!std::isfinite(totals[key]))
                return false;
        }
        if (totals.empty())
            return false;

        for (auto const& entry : totals)
        {
            if (!entry.first.first || !entry.first.second ||
                !std::isfinite(entry.second) || entry.second <= 0.0 ||
                entry.second > static_cast<double>(
                    std::numeric_limits<float>::max()))
            {
                coordinator.ReleaseThreatAction(actionId, ownerGuid);
                return false;
            }

            ThreatReservation reservation;
            reservation.ownerGuid = ownerGuid;
            reservation.threatOwnerGuid = entry.first.second;
            reservation.hostileGuid = entry.first.first;
            reservation.actionId = actionId;
            reservation.threatPoints = static_cast<float>(entry.second);
            reservation.expiresAtMs = nowMs + estimate.reservationDurationMs;
            if (!coordinator.TryReserveThreatImpact(reservation, nowMs))
            {
                coordinator.ReleaseThreatAction(actionId, ownerGuid);
                return false;
            }
        }
        return true;
    }

    bool AdmitPartyEncounterTrace(
        PartyBotEngine::DecisionTrace const& trace, Player const* bot,
        PartyBotEngine::PartyCoordinator& coordinator, uint64 encounterId,
        uint32 groupId, uint32 mapId, uint32 instanceId, uint32 elapsedMs,
        PartyBotEngine::EncounterTraceEventClass eventClass)
    {
        PartyBotEngine::EncounterTraceAdmission const admission =
            coordinator.TryAdmitEncounterTraceEvent(encounterId, eventClass);
        if (admission == PartyBotEngine::EncounterTraceAdmission::EmitLimitMarker)
        {
            uint32 const sequence = coordinator.NextEncounterSequence();
            if (sequence)
            {
                char const* reason = eventClass == PartyBotEngine::EncounterTraceEventClass::Important
                    ? "important_budget_exhausted" : "detail_budget_exhausted";
                trace.RecordEncounterBoundary(bot, "trace_limit", groupId, mapId,
                    instanceId, encounterId, sequence, elapsedMs, reason);
            }
        }
        return admission == PartyBotEngine::EncounterTraceAdmission::Accepted;
    }

    // First addressed-execution slice: confirm an AddOwnership assignment only
    // when the addressed Bot is still attacking that exact hostile on its owning
    // Map. This is an ownership continuation, not permission to retarget or to
    // execute a different responsibility.
    struct AddressedAssignmentProgress
    {
        std::uint32_t started = 0;
        std::uint32_t renewed = 0;
        std::uint32_t succeeded = 0;
        std::uint32_t rejected = 0;
        std::uint32_t failed = 0;
        std::uint32_t interrupted = 0;
        // Test-only diagnostic breadcrumbs; do not affect the receipt decision.
        std::uint32_t receiptStage = 0;
        std::uint32_t pendingCount = 0;
        std::uint32_t pendingHealerCount = 0;
        std::uint32_t healGateMask = 0;
        std::uint32_t healCastPreflightStage = 0;
        std::uint32_t healRuntimeIsPartyBot = 0;
        std::uint32_t healRuntimeMatchesActor = 0;
        std::int32_t healRuntimeAuthorityBefore = -1;
        std::uint32_t healPreflightCalled = 0;
        std::uint32_t healDecisionStage = 0;
        std::uint32_t healRejectEvidenceMask = 0;
        std::uint32_t healCurrentSpellId = 0;
        std::uint32_t healStartResult = 0;
        std::uint64_t healAssignmentId = 0;
    };

    AddressedAssignmentProgress ProcessAddressedGroupRaidAssignments(
        Player* actor,
        PartyBotEngine::PartySnapshot const& snapshot,
        PartyBotEngine::PartyMemberSnapshot const& botSnapshot,
        PartyBotEngine::PartyCoordinator& coordinator,
        PartyBotEngine::CoreCommandRuntime& coreActionRuntime,
        PartyBotAI* expectedRuntime,
        std::uint32_t nowMs)
    {
        using namespace PartyBotEngine::GroupRaid;
        AddressedAssignmentProgress progress;
        if (!actor || !actor->IsInWorld() || actor->IsBeingTeleported() ||
            !actor->GetMap() || !botSnapshot.isPlayerBot ||
            !snapshot.hasCompleteGroupRoster ||
            !snapshot.hasGroupRaidObservation ||
            snapshot.groupRaidObservation.completeness !=
                ObservationCompleteness::Complete ||
            !snapshot.groupRaidObservation.epoch.IsValid())
            { progress.receiptStage = 0; return progress; }

        progress.receiptStage = 1;
        Group* const coreGroup = actor->GetGroup();
        if (!coreGroup || coreGroup->isBGGroup() || !coreGroup->GetId())
        { progress.receiptStage = 2; return progress; }
        progress.receiptStage = 3;

        GroupIdentity identity;
        identity.coreGroupId = coreGroup->GetId();
        identity.generation = coreGroup->GetLifetimeGeneration();
        if (!identity.IsValid() || snapshot.groupIdentity != identity ||
            snapshot.groupRoster.group != identity ||
            snapshot.groupRaidObservation.group != identity ||
            snapshot.groupRaidObservation.membership !=
                snapshot.groupRoster.membership)
        { progress.receiptStage = 3; return progress; }
        progress.receiptStage = 4;

        GroupRosterCursor currentRoster;
        if (!PartyBotEngine::GroupRosterRegistry::Instance().CopyCurrentComplete(
                identity, currentRoster) ||
            currentRoster.membership != snapshot.groupRoster.membership)
        { progress.receiptStage = 4; return progress; }
        progress.receiptStage = 5;

        GroupRaidObservation currentObservation;
        if (!PartyBotEngine::GroupRaidObservationRegistry::Instance().CopyCurrent(
                identity, currentRoster.membership, nowMs,
                PartyBotEngine::GroupRaidObservationRegistry::DefaultMaxSourceAgeMs,
                currentObservation) ||
            currentObservation.completeness != ObservationCompleteness::Complete ||
            currentObservation.epoch != snapshot.groupRaidObservation.epoch)
        { progress.receiptStage = 5; return progress; }
        progress.receiptStage = 6;

        MemberBindingGeneration currentBinding;
        currentBinding.value = actor->GetMapBindingGeneration();
        if (!currentBinding.IsValid())
        { progress.receiptStage = 6; return progress; }
        progress.receiptStage = 7;

        PartyBotEngine::Guid const ownerGuid = actor->GetObjectGuid().GetRawValue();
        GroupRaidAssignmentAuthorityRegistry& registry =
            GroupRaidAssignmentAuthorityRegistry::Instance();
        std::shared_ptr<GroupRaidAssignmentAuthority> authority =
            registry.Acquire(identity);
        if (!authority)
        { progress.receiptStage = 7; return progress; }
        progress.receiptStage = 8;

        GroupRaidObservationMember const* observedOwner = nullptr;
        for (GroupRaidObservationMember const& member : currentObservation.members)
            if (member.rosterMember.guid == ownerGuid)
            {
                observedOwner = &member;
                break;
            }
        if (!observedOwner ||
            observedOwner->rosterMember.participantKind != GroupParticipantKind::Bot ||
            !observedOwner->hasMapObservation ||
            observedOwner->mapObservation.bindingGeneration != currentBinding ||
            observedOwner->partition.mapId != actor->GetMapId() ||
            observedOwner->partition.instanceId != actor->GetInstanceId())
        { progress.receiptStage = 8; return progress; }
        progress.receiptStage = 9;

        std::vector<AuthorizedAssignment> pending;
        if (!authority->CopyPendingAssignmentsForOwner(
                ownerGuid, currentBinding, nowMs, pending))
        { progress.receiptStage = 9; return progress; }
        progress.receiptStage = 10;
        progress.pendingCount = static_cast<std::uint32_t>(pending.size());
        progress.pendingHealerCount = static_cast<std::uint32_t>(
            std::count_if(pending.begin(), pending.end(),
                [](AuthorizedAssignment const& row)
                {
                    return row.slot.responsibility == AssignmentResponsibility::Healer;
                }));

        // Heal receipt/preflight runs on the assigned Bot's owning Map. This
        // acknowledges an existing global responsibility only; 7C.6d must
        // not select another recipient or start a Core Spell.
        PartyBotEngine::DecisionContext const healContext(
            snapshot, botSnapshot, coordinator, nowMs,
            nullptr, nullptr, nullptr, nullptr, &coreActionRuntime);

        // Receipt/Start is deliberately not a target-selection action. It is
        // accepted only while the Bot already owns the exact live same-Map
        // victim represented by the Group/Raid observation. Heal assignments
        // follow their own exact-recipient contract.
        for (AuthorizedAssignment const& assignment : pending)
        {
            if (assignment.slot.responsibility ==
                    AssignmentResponsibility::Healer)
            {
                progress.healDecisionStage = 1u; // entered the pending Heal row
                progress.receiptStage = 11;
                progress.healAssignmentId = assignment.lifecycle.id.value;
                if (!assignment.slot.subjectGuid ||
                    assignment.lifecycle.group != identity ||
                    assignment.lifecycle.membership != currentRoster.membership ||
                    assignment.ownerBinding != currentBinding ||
                    !assignment.lifecycle.id.IsValid() ||
                    !assignment.lifecycle.generation.IsValid() ||
                    !assignment.lifecycle.sourceObservationEpoch.IsValid() ||
                    assignment.lifecycle.sourceObservationEpoch.value >
                        currentObservation.epoch.value ||
                    !assignment.healSpellId || !assignment.healCoverageAmount)
                {
                    progress.healGateMask |= 1u << 31;
                    continue;
                }
                progress.receiptStage = 12;
                progress.healDecisionStage = 2u; // assignment identity accepted

                GroupRaidObservationMember const* observedRecipient = nullptr;
                for (GroupRaidObservationMember const& member : currentObservation.members)
                    if (member.rosterMember.guid == assignment.slot.subjectGuid)
                    {
                        observedRecipient = &member;
                        break;
                    }

                PartyBotEngine::PartyMemberSnapshot const* recipientSnapshot =
                    snapshot.FindMember(assignment.slot.subjectGuid);
                Unit* const recipientUnit = actor->GetMap()->GetUnit(
                    ObjectGuid(assignment.slot.subjectGuid));
                Player* const recipient = recipientUnit
                    ? recipientUnit->ToPlayer() : nullptr;

                bool const sameOwningPartition = observedRecipient &&
                    observedRecipient->completeness == ObservationCompleteness::Complete &&
                    observedRecipient->hasMapObservation &&
                    observedRecipient->partition.mapId == observedOwner->partition.mapId &&
                    observedRecipient->partition.instanceId == observedOwner->partition.instanceId &&
                    observedRecipient->partition.lifetimeGeneration ==
                        observedOwner->partition.lifetimeGeneration &&
                    observedRecipient->partition.mapId == actor->GetMapId() &&
                    observedRecipient->partition.instanceId == actor->GetInstanceId() &&
                    (observedRecipient->mapObservation.validFields &
                        PartyBotEngine::GroupRaid::MemberFieldHealthResources);

                bool const supportedHealer =
                    actor->GetClass() == CLASS_PRIEST &&
                    botSnapshot.classId == CLASS_PRIEST &&
                    botSnapshot.roleId == static_cast<std::uint8_t>(
                        PartyBotEngine::PartyRole::Healer) &&
                    observedOwner->mapObservation.isHealerBot &&
                    (observedOwner->mapObservation.validFields &
                        PartyBotEngine::GroupRaid::MemberFieldHealerIdentity) &&
                    (observedOwner->mapObservation.validFields &
                        PartyBotEngine::GroupRaid::MemberFieldHealSpellProfiles);

                PartyBotEngine::DirectHealSpellSnapshot const* assignedSpell = nullptr;
                std::size_t matchingSpells = 0;
                for (PartyBotEngine::DirectHealSpellSnapshot const& profile :
                         botSnapshot.directHealSpells)
                    if (profile.spellId == assignment.healSpellId &&
                        profile.baseHealing && profile.supportedSingleTargetDirect)
                    {
                        assignedSpell = &profile;
                        ++matchingSpells;
                    }

                bool const validSpellProfile = matchingSpells == 1u &&
                    assignedSpell &&
                    assignedSpell->manaCost == assignment.healManaCost &&
                    assignedSpell->castTimeMs == assignment.healCastTimeMs &&
                    assignment.healCoverageAmount <= assignedSpell->baseHealing;

                bool const validRecipientSnapshot = sameOwningPartition &&
                    recipientSnapshot && recipientSnapshot->online &&
                    recipientSnapshot->alive && recipientSnapshot->maxHealth &&
                    recipientSnapshot->health < recipientSnapshot->maxHealth &&
                    recipientSnapshot->mapId == actor->GetMapId() &&
                    recipientSnapshot->instanceId == actor->GetInstanceId();

                bool const validLiveRecipient = recipient && recipientUnit == recipient &&
                    recipient->IsInWorld() && recipient->IsAlive() &&
                    recipient->GetGroup() == coreGroup &&
                    coreGroup->IsMember(recipient->GetObjectGuid()) &&
                    recipient->GetMap() == actor->GetMap() &&
                    recipient->GetHealth() < recipient->GetMaxHealth();
                progress.healGateMask =
                    (sameOwningPartition ? (1u << 0) : 0u) |
                    (supportedHealer ? (1u << 1) : 0u) |
                    (validSpellProfile ? (1u << 2) : 0u) |
                    (validRecipientSnapshot ? (1u << 3) : 0u) |
                    (validLiveRecipient ? (1u << 4) : 0u) |
                    (botSnapshot.currentSpellId ? 0u : (1u << 5));
                progress.healDecisionStage = 3u; // all local evidence evaluated
                progress.healRejectEvidenceMask =
                    (!supportedHealer ? (1u << 0) : 0u) |
                    (!validSpellProfile ? (1u << 1) : 0u) |
                    (!validRecipientSnapshot ? (1u << 2) : 0u) |
                    (!validLiveRecipient ? (1u << 3) : 0u);
                progress.healCurrentSpellId = botSnapshot.currentSpellId;

                // Complete, contradictory local evidence can reject the exact
                // proposal. A busy Bot or a transient live readiness/range/LOS
                // veto is not a terminal: leave it pending until a later Map
                // tick or let its bounded assignment lease expire.
                if (!supportedHealer || !validSpellProfile ||
                    !validRecipientSnapshot || !validLiveRecipient)
                {
                    progress.healDecisionStage = 4u; // contradictory live proposal rejected
                    AssignmentEvent rejectEvent;
                    rejectEvent.kind = AssignmentEventKind::Reject;
                    rejectEvent.group = identity;
                    rejectEvent.membership = assignment.lifecycle.membership;
                    rejectEvent.hasEncounter = assignment.lifecycle.hasEncounter;
                    rejectEvent.encounter = assignment.lifecycle.encounter;
                    rejectEvent.id = assignment.lifecycle.id;
                    rejectEvent.generation = assignment.lifecycle.generation;
                    rejectEvent.actorGuid = ownerGuid;
                    rejectEvent.actorBinding = currentBinding;
                    rejectEvent.nowMs = nowMs;
                    if (authority->ApplyEvent(rejectEvent) == AuthorityResult::Accepted)
                        ++progress.rejected;
                    continue;
                }

                progress.healDecisionStage = 5u; // nonterminal evidence gates passed
                if (botSnapshot.currentSpellId)
                {
                    progress.healDecisionStage = 6u; // Bot is already casting
                    progress.healGateMask &= ~(1u << 5);
                    continue;
                }
                progress.healDecisionStage = 7u; // ready to invoke live Core preflight
                // Simulator-only dispatch identity diagnostics. The sentinel
                // proves whether the virtual call reaches this exact owning Bot
                // override, rather than silently falling back to the fail-closed
                // base capability or another Bot instance.
                // Identify the exact owning host without RTTI. The expected
                // runtime is the PartyBotAI whose UpdateAI owns this Map tick;
                // compare its CoreCommandRuntime base subobject with the actual
                // interface reference passed into this receipt function.
                PartyBotAI* const partyBotRuntime = expectedRuntime;
                PartyBotEngine::CoreCommandRuntime* const expectedRuntimeBase =
                    partyBotRuntime
                        ? static_cast<PartyBotEngine::CoreCommandRuntime*>(partyBotRuntime)
                        : nullptr;
                progress.healRuntimeIsPartyBot =
                    expectedRuntimeBase && &coreActionRuntime == expectedRuntimeBase ? 1u : 0u;
                progress.healRuntimeMatchesActor =
                    partyBotRuntime &&
                    static_cast<PlayerAI*>(partyBotRuntime) == actor->AI() ? 1u : 0u;
                progress.healRuntimeAuthorityBefore = partyBotRuntime
                    ? partyBotRuntime->m_simulatorExecutionAuthorityOverride : -1;
                if (partyBotRuntime &&
                    partyBotRuntime->m_simulatorExecutionAuthorityOverride >= 0)
                    partyBotRuntime->m_simulatorGroupRaidHealCastPreflightStage = 0xfffffffdu;
                progress.healPreflightCalled = 1u;
                bool const canCastAssignedHeal = coreActionRuntime.CanCastDirectHeal(
                    healContext, assignment.slot.subjectGuid, assignment.healSpellId);
                progress.healCastPreflightStage = partyBotRuntime
                    ? partyBotRuntime->m_simulatorGroupRaidHealCastPreflightStage : 0u;
                progress.healDecisionStage = 8u; // live virtual preflight returned
                if (!canCastAssignedHeal)
                    continue;
                progress.healGateMask |= (1u << 6);

                AssignmentEvent startHeal;
                startHeal.kind = AssignmentEventKind::Start;
                startHeal.group = identity;
                startHeal.membership = assignment.lifecycle.membership;
                startHeal.hasEncounter = assignment.lifecycle.hasEncounter;
                startHeal.encounter = assignment.lifecycle.encounter;
                startHeal.id = assignment.lifecycle.id;
                startHeal.generation = assignment.lifecycle.generation;
                startHeal.actorGuid = ownerGuid;
                startHeal.actorBinding = currentBinding;
                startHeal.nowMs = nowMs;
                AuthorityResult const startResult = authority->ApplyEvent(startHeal);
                progress.healStartResult = static_cast<std::uint32_t>(startResult);
                if (startResult == AuthorityResult::Accepted)
                {
                    progress.healGateMask |= (1u << 7);
                    ++progress.started;
                    progress.receiptStage = 13;
                }
                else
                    progress.receiptStage = 14;
                continue;
            }

            if (assignment.slot.responsibility !=
                    AssignmentResponsibility::AddOwnership ||
                !assignment.slot.subjectGuid ||
                assignment.lifecycle.group != identity ||
                assignment.lifecycle.membership != currentRoster.membership ||
                assignment.ownerBinding != currentBinding ||
                !assignment.lifecycle.sourceObservationEpoch.IsValid() ||
                assignment.lifecycle.sourceObservationEpoch.value >
                    currentObservation.epoch.value)
                continue;

            PartyBotEngine::Guid const subjectGuid = assignment.slot.subjectGuid;
            PartyBotEngine::HostileSnapshot const* hostile = snapshot.FindHostile(subjectGuid);
            Unit* const liveVictim = actor->GetVictim();
            Unit* const localSubject = actor->GetMap()->GetUnit(
                ObjectGuid(subjectGuid));
            bool const ownsObservedVictim =
                snapshot.hostilesComplete && botSnapshot.online &&
                botSnapshot.alive && botSnapshot.inCombat &&
                botSnapshot.victimGuid == subjectGuid &&
                observedOwner->mapObservation.alive &&
                observedOwner->mapObservation.inCombat &&
                observedOwner->mapObservation.victimGuid == subjectGuid &&
                hostile && hostile->alive && !hostile->crowdControlProtected &&
                liveVictim && liveVictim == localSubject &&
                liveVictim->IsAlive() && liveVictim->IsInWorld() &&
                liveVictim->GetMap() == actor->GetMap() &&
                liveVictim->GetObjectGuid().GetRawValue() == subjectGuid;
            if (!ownsObservedVictim)
            {
                // The assignment was produced from a complete Group/Raid
                // observation. If the owning Map now has complete hostile
                // evidence and the Bot's live victim/subject no longer matches,
                // the exact owner can decline this work before Start. Missing
                // or incomplete observations remain fail-closed and are not
                // converted into a speculative terminal.
                bool const completeOwnerPreflight =
                    snapshot.hostilesComplete && botSnapshot.online &&
                    botSnapshot.alive && observedOwner->mapObservation.alive;
                bool const ownerOrTargetRefutesAssignment =
                    !botSnapshot.inCombat || botSnapshot.victimGuid != subjectGuid ||
                    !liveVictim || liveVictim != localSubject ||
                    !localSubject || !localSubject->IsAlive() ||
                    !localSubject->IsInWorld() ||
                    localSubject->GetMap() != actor->GetMap() ||
                    !hostile || !hostile->alive ||
                    hostile->crowdControlProtected;
                if (completeOwnerPreflight && ownerOrTargetRefutesAssignment)
                {
                    AssignmentEvent rejectEvent;
                    rejectEvent.kind = AssignmentEventKind::Reject;
                    rejectEvent.group = identity;
                    rejectEvent.membership = assignment.lifecycle.membership;
                    rejectEvent.hasEncounter = assignment.lifecycle.hasEncounter;
                    rejectEvent.encounter = assignment.lifecycle.encounter;
                    rejectEvent.id = assignment.lifecycle.id;
                    rejectEvent.generation = assignment.lifecycle.generation;
                    rejectEvent.actorGuid = ownerGuid;
                    rejectEvent.actorBinding = currentBinding;
                    rejectEvent.nowMs = nowMs;
                    if (authority->ApplyEvent(rejectEvent) == AuthorityResult::Accepted)
                        ++progress.rejected;
                }
                continue;
            }

            AssignmentEvent startEvent;
            startEvent.kind = AssignmentEventKind::Start;
            startEvent.group = identity;
            startEvent.membership = assignment.lifecycle.membership;
            startEvent.hasEncounter = assignment.lifecycle.hasEncounter;
            startEvent.encounter = assignment.lifecycle.encounter;
            startEvent.id = assignment.lifecycle.id;
            startEvent.generation = assignment.lifecycle.generation;
            startEvent.actorGuid = ownerGuid;
            startEvent.actorBinding = currentBinding;
            startEvent.nowMs = nowMs;
            if (authority->ApplyEvent(startEvent) == AuthorityResult::Accepted)
                ++progress.started;
        }

        // Every later Map-local tick rechecks the exact InFlight work. A live
        // target drift interrupts only this Bot's exact assignment generation;
        // a dead target satisfies the ownership task; an unchanged live victim
        // receives one bounded lease heartbeat. Missing/incomplete evidence
        // makes no terminal claim and lets the lease expire fail-closed.
        std::vector<AuthorizedAssignment> inFlight;
        if (!authority->CopyInFlightAssignmentsForOwner(
                ownerGuid, currentBinding, nowMs, inFlight))
            return progress;

        for (AuthorizedAssignment const& assignment : inFlight)
        {
            if (assignment.slot.responsibility ==
                    AssignmentResponsibility::Healer)
            {
                PartyBotEngine::Guid const recipientGuid =
                    assignment.slot.subjectGuid;
                if (!recipientGuid ||
                    assignment.lifecycle.group != identity ||
                    assignment.lifecycle.membership != currentRoster.membership ||
                    assignment.ownerBinding != currentBinding ||
                    !assignment.lifecycle.sourceObservationEpoch.IsValid() ||
                    assignment.lifecycle.sourceObservationEpoch.value >
                        currentObservation.epoch.value ||
                    !assignment.healSpellId || !assignment.healCoverageAmount)
                    continue;

                GroupRaidObservationMember const* observedRecipient = nullptr;
                for (GroupRaidObservationMember const& member : currentObservation.members)
                    if (member.rosterMember.guid == recipientGuid)
                    {
                        observedRecipient = &member;
                        break;
                    }
                if (!observedRecipient ||
                    observedRecipient->completeness != ObservationCompleteness::Complete ||
                    !observedRecipient->hasMapObservation ||
                    observedRecipient->partition.mapId != observedOwner->partition.mapId ||
                    observedRecipient->partition.instanceId != observedOwner->partition.instanceId ||
                    observedRecipient->partition.lifetimeGeneration !=
                        observedOwner->partition.lifetimeGeneration ||
                    !(observedRecipient->mapObservation.validFields &
                        PartyBotEngine::GroupRaid::MemberFieldHealthResources))
                    continue; // the Group authority reconciles Map/instance/lifetime changes

                PartyBotEngine::PartyMemberSnapshot const* recipientSnapshot =
                    snapshot.FindMember(recipientGuid);
                Unit* const recipientUnit = actor->GetMap()->GetUnit(
                    ObjectGuid(recipientGuid));
                Player* const recipient = recipientUnit
                    ? recipientUnit->ToPlayer() : nullptr;
                if (!recipientSnapshot || !recipient || recipientUnit != recipient ||
                    !recipient->IsInWorld() || recipient->GetMap() != actor->GetMap() ||
                    recipient->GetGroup() != coreGroup ||
                    !coreGroup->IsMember(recipient->GetObjectGuid()))
                    continue; // absent local evidence is not a terminal fact

                AssignmentEvent healOwnerEvent;
                healOwnerEvent.group = identity;
                healOwnerEvent.membership = assignment.lifecycle.membership;
                healOwnerEvent.hasEncounter = assignment.lifecycle.hasEncounter;
                healOwnerEvent.encounter = assignment.lifecycle.encounter;
                healOwnerEvent.id = assignment.lifecycle.id;
                healOwnerEvent.generation = assignment.lifecycle.generation;
                healOwnerEvent.actorGuid = ownerGuid;
                healOwnerEvent.actorBinding = currentBinding;
                healOwnerEvent.nowMs = nowMs;

                if (!recipient->IsAlive())
                {
                    healOwnerEvent.kind = AssignmentEventKind::Interrupt;
                    if (authority->ApplyEvent(healOwnerEvent) == AuthorityResult::Accepted)
                        ++progress.interrupted;
                    continue;
                }

                if (recipient->GetHealth() >= recipient->GetMaxHealth() &&
                    !assignment.lifecycle.executionActionId)
                {
                    healOwnerEvent.kind = AssignmentEventKind::Succeed;
                    if (authority->ApplyEvent(healOwnerEvent) == AuthorityResult::Accepted)
                        ++progress.succeeded;
                    continue;
                }

                bool const supportedHealer =
                    actor->GetClass() == CLASS_PRIEST &&
                    botSnapshot.classId == CLASS_PRIEST &&
                    botSnapshot.roleId == static_cast<std::uint8_t>(
                        PartyBotEngine::PartyRole::Healer) &&
                    observedOwner->mapObservation.isHealerBot &&
                    (observedOwner->mapObservation.validFields &
                        PartyBotEngine::GroupRaid::MemberFieldHealerIdentity) &&
                    (observedOwner->mapObservation.validFields &
                        PartyBotEngine::GroupRaid::MemberFieldHealSpellProfiles);
                bool matchingProfile = false;
                for (PartyBotEngine::DirectHealSpellSnapshot const& profile :
                         botSnapshot.directHealSpells)
                    if (profile.spellId == assignment.healSpellId &&
                        profile.baseHealing && profile.supportedSingleTargetDirect &&
                        profile.manaCost == assignment.healManaCost &&
                        profile.castTimeMs == assignment.healCastTimeMs &&
                        assignment.healCoverageAmount <= profile.baseHealing)
                    {
                        matchingProfile = true;
                        break;
                    }
                if (!supportedHealer || !matchingProfile)
                {
                    healOwnerEvent.kind = AssignmentEventKind::Interrupt;
                    if (authority->ApplyEvent(healOwnerEvent) == AuthorityResult::Accepted)
                        ++progress.interrupted;
                    continue;
                }

                bool const sameHealAlreadyCasting =
                    botSnapshot.currentSpellId == assignment.healSpellId &&
                    botSnapshot.currentSpellTargetGuid == recipientGuid;
                if (!sameHealAlreadyCasting &&
                    (botSnapshot.currentSpellId ||
                     !coreActionRuntime.CanCastDirectHeal(
                        healContext, recipientGuid, assignment.healSpellId)))
                    continue;

                healOwnerEvent.kind = AssignmentEventKind::RenewLease;
                healOwnerEvent.leaseUntilMs = nowMs + MaxAssignmentLeaseDurationMs;
                if (authority->ApplyEvent(healOwnerEvent) == AuthorityResult::Accepted)
                    ++progress.renewed;
                continue;
            }

            if (assignment.slot.responsibility !=
                    AssignmentResponsibility::AddOwnership ||
                !assignment.slot.subjectGuid ||
                assignment.lifecycle.group != identity ||
                assignment.lifecycle.membership != currentRoster.membership ||
                assignment.ownerBinding != currentBinding ||
                !assignment.lifecycle.sourceObservationEpoch.IsValid() ||
                assignment.lifecycle.sourceObservationEpoch.value >
                    currentObservation.epoch.value)
                continue;

            PartyBotEngine::Guid const subjectGuid = assignment.slot.subjectGuid;
            Unit* const localSubject = actor->GetMap()->GetUnit(
                ObjectGuid(subjectGuid));
            if (!localSubject || !localSubject->IsInWorld() ||
                localSubject->GetMap() != actor->GetMap() ||
                localSubject->GetObjectGuid().GetRawValue() != subjectGuid)
                continue;

            AssignmentEvent ownerEvent;
            ownerEvent.group = identity;
            ownerEvent.membership = assignment.lifecycle.membership;
            ownerEvent.hasEncounter = assignment.lifecycle.hasEncounter;
            ownerEvent.encounter = assignment.lifecycle.encounter;
            ownerEvent.id = assignment.lifecycle.id;
            ownerEvent.generation = assignment.lifecycle.generation;
            ownerEvent.actorGuid = ownerGuid;
            ownerEvent.actorBinding = currentBinding;
            ownerEvent.nowMs = nowMs;

            if (!localSubject->IsAlive())
            {
                ownerEvent.kind = AssignmentEventKind::Succeed;
                if (authority->ApplyEvent(ownerEvent) == AuthorityResult::Accepted)
                    ++progress.succeeded;
                continue;
            }

            Unit* const liveVictim = actor->GetVictim();
            bool const victimDrifted =
                !actor->IsAlive() || !botSnapshot.online || !botSnapshot.alive ||
                !liveVictim || liveVictim != localSubject ||
                !liveVictim->IsAlive() || !liveVictim->IsInWorld() ||
                liveVictim->GetMap() != actor->GetMap();
            if (victimDrifted)
            {
                ownerEvent.kind = AssignmentEventKind::Interrupt;
                if (authority->ApplyEvent(ownerEvent) == AuthorityResult::Accepted)
                    ++progress.interrupted;
                continue;
            }

            PartyBotEngine::HostileSnapshot const* hostile =
                snapshot.FindHostile(subjectGuid);
            if (!snapshot.hostilesComplete || !hostile || !hostile->alive ||
                hostile->crowdControlProtected ||
                !botSnapshot.inCombat || botSnapshot.victimGuid != subjectGuid ||
                !observedOwner->mapObservation.inCombat ||
                observedOwner->mapObservation.victimGuid != subjectGuid)
                continue;

            ownerEvent.kind = AssignmentEventKind::RenewLease;
            ownerEvent.leaseUntilMs = nowMs + MaxAssignmentLeaseDurationMs;
            AuthorityResult const renewed = authority->ApplyEvent(ownerEvent);
            if (renewed == AuthorityResult::Accepted)
                ++progress.renewed;
        }
        return progress;
    }
}

bool PartyBotAI::OnSessionLoaded(PlayerBotEntry* entry, WorldSession* sess)
{
    if (!m_race && !m_class)
    {
        sess->LoginPlayer(entry->playerGUID);
        return true;
    }

    return SpawnNewPlayer(sess, m_class, m_race, m_mapId, m_instanceId, m_x, m_y, m_z, m_o, sObjectAccessor.FindPlayer(m_cloneGuid));
}

void PartyBotAI::CloneFromPlayer(Player const* pPlayer)
{
    if (!pPlayer)
        return;

    if (pPlayer->GetLevel() != me->GetLevel())
    {
        me->GiveLevel(pPlayer->GetLevel());
        me->InitTalentForLevel();
        me->SetUInt32Value(PLAYER_XP, 0);
    }

    // Learn all of the target's spells.
    for (const auto& spell : pPlayer->GetSpellMap())
    {
        if (spell.second.disabled)
            continue;

        if (spell.second.state == PLAYERSPELL_REMOVED)
            continue;

        SpellEntry const* pSpellEntry = sSpellMgr.GetSpellEntry(spell.first);
        if (!pSpellEntry)
            continue;

        uint32 const firstRankId = sSpellMgr.GetFirstSpellInChain(spell.first);
        if (!me->HasSpell(spell.first))
            me->LearnSpell(spell.first, false, (firstRankId == spell.first && GetTalentSpellPos(firstRankId)));
    }

    me->GetHonorMgr().SetHighestRank(pPlayer->GetHonorMgr().GetHighestRank());
    me->GetHonorMgr().SetRank(pPlayer->GetHonorMgr().GetRank());

    // Unequip current gear
    for (int i = EQUIPMENT_SLOT_START; i < EQUIPMENT_SLOT_END; ++i)
        me->AutoUnequipItemFromSlot(i);

    // Copy gear from target.
    for (int i = EQUIPMENT_SLOT_START; i < EQUIPMENT_SLOT_END; ++i)
    {
        if (Item* pItem = pPlayer->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            me->SatisfyItemRequirements(pItem->GetProto());
            me->StoreNewItemInBestSlots(pItem->GetEntry(), 1, pItem->GetEnchantmentId(EnchantmentSlot(0)));
        }
    }
}

Player* PartyBotAI::GetPartyLeader() const
{
    Group* pGroup = me->GetGroup();
    if (!pGroup)
        return nullptr;

    if (Player* originalLeader = ObjectAccessor::FindPlayerNotInWorld(m_leaderGuid))
    {
        if (me->InBattleGround() == originalLeader->InBattleGround())
        {
            // In case the original spawner is not in the same group as the bots anymore.
            if (pGroup != originalLeader->GetGroup())
                return nullptr;

            // If the original owner has returned, restore their leadership when a
            // PartyBot was promoted during the disconnect.
            ObjectGuid currentLeaderGuid = pGroup->GetLeaderGuid();
            if (currentLeaderGuid == me->GetObjectGuid() && !me->InBattleGround())
            {
                if (originalLeader->IsInWorld())
                {
                    pGroup->ChangeLeader(originalLeader->GetObjectGuid());
                    return originalLeader;
                }

                // The owner is still loading/reconnecting; let the offline grace
                // handling below retain the bots until the owner is in the world.
                return nullptr;
            }
        }

        return originalLeader;
    }
    return nullptr;
}

bool PartyBotAI::IsPartyInCombat() const
{
    if (!me)
        return false;

    if (Group* pGroup = me->GetGroup())
    {
        for (GroupReference* itr = pGroup->GetFirstMember(); itr != nullptr; itr = itr->next())
        {
            if (Player* pMember = itr->getSource())
            {
                // Only coordinate with members in this map/instance.
                if (pMember->GetMap() == me->GetMap() && pMember->IsInCombat())
                    return true;
            }
        }
    }

    return me->IsInCombat();
}

bool PartyBotAI::IsValidDistancingTarget(Unit* pTarget, Unit* pEnemy)
{
    if (pTarget->IsInWorld() && pTarget->IsAlive() &&
        pTarget->GetMap() == me->GetMap())
    {
        float const distance = me->GetDistance(pTarget);
        if (distance >= 15.0f && distance <= 30.0f &&
            pTarget->GetDistance(pEnemy) >= 15.0f)
            return true;
    }

    return false;
}

Unit* PartyBotAI::GetDistancingTarget(Unit* pEnemy)
{
    if (Player* pLeader = GetPartyLeader())
        if (IsValidDistancingTarget(pLeader, pEnemy))
            return pLeader;

    Unit* pNonTank = nullptr;
    Group* pGroup = me->GetGroup();
    for (GroupReference* itr = pGroup->GetFirstMember(); itr != nullptr; itr = itr->next())
    {
        if (Player* pMember = itr->getSource())
        {
            if (pMember == me)
                continue;

            if (IsValidDistancingTarget(pMember, pEnemy))
            {
                if (IsTankingForm(pMember->GetShapeshiftForm()) || IsWearingShield(pMember))
                    return pMember;
                else
                    pNonTank = pMember;
            }
        }
    }

    return pNonTank;
}

bool PartyBotAI::RunAwayFromTarget(Unit* pEnemy)
{
    if (Unit* pTarget = GetDistancingTarget(pEnemy))
    {
        me->MonsterMove(pTarget->GetPositionX(), pTarget->GetPositionY(), pTarget->GetPositionZ());
        return true;
    }

    return me->GetMotionMaster()->MoveDistance(pEnemy, 15.0f);
}

bool PartyBotAI::DrinkAndEat()
{
    if (m_isBuffing)
        return false;

    if (me->GetVictim())
        return false;

    bool const needToEat = me->GetHealthPercent() < 100.0f;
    bool const needToDrink = (me->GetPowerType() == POWER_MANA) && (me->GetPowerPercent(POWER_MANA) < 100.0f);

    if (!needToEat && !needToDrink)
        return false;

    bool const isEating = me->HasAura(PB_SPELL_FOOD);
    bool const isDrinking = me->HasAura(PB_SPELL_DRINK);

    if (!isEating && needToEat)
    {
        if (me->GetMotionMaster()->GetCurrentMovementGeneratorType())
        {
            me->StopMoving();
            me->GetMotionMaster()->Clear(false, true);
            me->GetMotionMaster()->MoveIdle();
        }
        if (SpellEntry const* pSpellEntry = sSpellMgr.GetSpellEntry(PB_SPELL_FOOD))
        {
            me->CastSpell(me, pSpellEntry, true);
            me->RemoveSpellCooldown(pSpellEntry);
        }
        return true;
    }

    if (!isDrinking && needToDrink)
    {
        if (me->GetMotionMaster()->GetCurrentMovementGeneratorType())
        {
            me->StopMoving();
            me->GetMotionMaster()->Clear(false, true);
            me->GetMotionMaster()->MoveIdle();
        }
        if (SpellEntry const* pSpellEntry = sSpellMgr.GetSpellEntry(PB_SPELL_DRINK))
        {
            me->CastSpell(me, pSpellEntry, true);
            me->RemoveSpellCooldown(pSpellEntry);
        }
        return true;
    }

    return needToEat || needToDrink;
}

bool PartyBotAI::ShouldAutoRevive() const
{
    if (me->GetDeathState() == DEAD)
        return true;

    bool alivePlayerNearby = false;
    Group* pGroup = me->GetGroup();
    for (GroupReference* itr = pGroup->GetFirstMember(); itr != nullptr; itr = itr->next())
    {
        if (Player* pMember = itr->getSource())
        {
            if (pMember == me)
                continue;

            if (pMember->IsInCombat())
                return false;

            if (pMember->IsAlive())
            {
                if (IsHealerClass(pMember->GetClass()))
                    return false;

                if (me->IsWithinDistInMap(pMember, 15.0f))
                    alivePlayerNearby = true;
            }
        }
    }

    return alivePlayerNearby;
}

bool PartyBotAI::CanTryToCastSpell(Unit const* pTarget, SpellEntry const* pSpellEntry) const
{
    if (!CombatBotBaseAI::CanTryToCastSpell(pTarget, pSpellEntry))
        return false;

    if (pSpellEntry->IsAreaOfEffectSpell() && !pSpellEntry->IsPositiveSpell() && !IsInDuel())
    {
        if (!m_marksToCC.empty())
        {
            TraceDecision("spell_rejected", pTarget, pSpellEntry, "crowd_control_marks_active",
                          static_cast<uint32>(m_marksToCC.size()));
            return false;
        }

        // do not cast aoe if it will pull aggro
        if (m_role != ROLE_TANK)
        {
            float radius;
            if (pSpellEntry->EffectRadiusIndex[0])
                radius = Spells::GetSpellRadius(sSpellRadiusStore.LookupEntry(pSpellEntry->EffectRadiusIndex[0]));
            else if (pSpellEntry->EffectRadiusIndex[1])
                radius = Spells::GetSpellRadius(sSpellRadiusStore.LookupEntry(pSpellEntry->EffectRadiusIndex[1]));
            else if (pSpellEntry->EffectRadiusIndex[2])
                radius = Spells::GetSpellRadius(sSpellRadiusStore.LookupEntry(pSpellEntry->EffectRadiusIndex[2]));
            else
                radius = 10.0f;

            std::list<Unit*> targets;
            me->GetEnemyListInRadiusAround(pTarget, radius, targets);

            for (auto const& pEnemy : targets)
            {
                if (((pEnemy->GetLevel() + 5) > me->GetLevel()) &&
                    ((pEnemy->GetHealth() * 4) > me->GetHealth()) &&
                    pEnemy->GetVictim() && pEnemy->GetVictim() != me &&
                    pEnemy->IsValidAttackTarget(me) &&
                    pEnemy->CanHaveThreatList())
                {
                    float const myThreat = pEnemy->GetThreatManager().getThreat(me);
                    float const victimThreat = pEnemy->GetThreatManager().getThreat(pEnemy->GetVictim());

                    if (victimThreat < (myThreat + me->GetMaxHealth()))
                    {
                        TraceDecision("spell_rejected", pTarget, pSpellEntry, "aoe_threat_safety_gate", 0);
                        return false;
                    }
                }
            }
        }
    }

    return true;
}

void PartyBotAI::TraceDecision(char const* event, Unit const* pTarget, SpellEntry const* pSpellEntry,
                               char const* reason, uint32 detail) const
{
    if (!me)
        return;

    m_decisionTrace.Record(me, event, pTarget, pSpellEntry, reason, detail);

    bool const castAttempt = event && std::strcmp(event, "spell_cast_attempt") == 0;
    bool const castResult = event && std::strcmp(event, "spell_cast_result") == 0;
    if (!castAttempt && !castResult)
        return;

    if (castAttempt)
    {
        // DoCastSpell calls this immediately before the real Core Player::CastSpell.
        // Use the attempt sequence as the action ID so its synchronous result can
        // be paired with it even though the result gets its own later sequence.
        m_pendingCastTraceActionId = 0;
        m_pendingCastTraceEncounterId = 0;
        m_pendingCastTraceTargetGuid = 0;
        m_pendingCastTraceSpellId = 0;
        m_pendingCastTraceSpellBound = false;
    }

    if (!m_decisionTrace.IsEnabled() || !m_partyCoordinator ||
        !m_partyCoordinator->HasActiveEncounter())
    {
        if (castResult)
        {
            m_pendingCastTraceActionId = 0;
            m_pendingCastTraceEncounterId = 0;
            m_pendingCastTraceTargetGuid = 0;
            m_pendingCastTraceSpellId = 0;
            m_pendingCastTraceSpellBound = false;
        }
        return;
    }

    uint32 const mapId = me->GetMapId();
    uint32 const instanceId = me->GetInstanceId();
    if (m_partyCoordinatorMapId != mapId ||
        m_partyCoordinatorInstanceId != instanceId ||
        m_partyCoordinator->GetEncounterMapId() != mapId ||
        m_partyCoordinator->GetEncounterInstanceId() != instanceId)
    {
        if (castResult)
        {
            m_pendingCastTraceActionId = 0;
            m_pendingCastTraceEncounterId = 0;
            m_pendingCastTraceTargetGuid = 0;
            m_pendingCastTraceSpellId = 0;
            m_pendingCastTraceSpellBound = false;
        }
        return;
    }

    uint64 const encounterId = m_partyCoordinator->GetEncounterId();
    uint32 const elapsedMs =
        m_partyCoordinator->GetEncounterElapsedMs(WorldTimer::getMSTime());
    uint64 const targetGuid =
        pTarget ? pTarget->GetObjectGuid().GetRawValue() : 0;
    uint32 const spellId = pSpellEntry ? pSpellEntry->Id : 0;

    if (castAttempt)
    {
        if (!AdmitPartyEncounterTrace(m_decisionTrace, me, *m_partyCoordinator,
                encounterId, m_partyCoordinator->GetEncounterGroupId(), mapId,
                instanceId, elapsedMs,
                PartyBotEngine::EncounterTraceEventClass::Important))
        {
            m_pendingCastTraceActionId = 0;
            m_pendingCastTraceEncounterId = 0;
            m_pendingCastTraceTargetGuid = 0;
            m_pendingCastTraceSpellId = 0;
            m_pendingCastTraceSpellBound = false;
            return;
        }
        uint32 const sequence = m_partyCoordinator->NextEncounterSequence();
        bool const matchesEngineAction = m_activeEngineActionId &&
            m_activeEngineActionEncounterId == encounterId &&
            (!m_activeEngineActionSpellId || m_activeEngineActionSpellId == spellId) &&
            (!m_activeEngineActionTargetGuid || m_activeEngineActionTargetGuid == targetGuid);
        uint64 const actionId = matchesEngineAction ? m_activeEngineActionId : sequence;
        if (m_decisionTrace.RecordEncounterCastAttempt(
                me, m_partyCoordinator->GetEncounterGroupId(), mapId, instanceId,
                encounterId, sequence, elapsedMs, actionId, targetGuid, spellId))
        {
            m_pendingCastTraceActionId = actionId;
            m_pendingCastTraceEncounterId = encounterId;
            m_pendingCastTraceTargetGuid = targetGuid;
            m_pendingCastTraceSpellId = spellId;
            m_pendingCastTraceSpellBound = false;
        }
        return;
    }

    // The result callback is synchronous with DoCastSpell. Pair it only with
    // the attempt just emitted for this same active encounter.
    if (!m_pendingCastTraceActionId ||
        m_pendingCastTraceEncounterId != encounterId)
    {
        m_pendingCastTraceActionId = 0;
        m_pendingCastTraceEncounterId = 0;
        m_pendingCastTraceTargetGuid = 0;
        m_pendingCastTraceSpellId = 0;
        m_pendingCastTraceSpellBound = false;
        return;
    }

    if (!AdmitPartyEncounterTrace(m_decisionTrace, me, *m_partyCoordinator,
            encounterId, m_partyCoordinator->GetEncounterGroupId(), mapId,
            instanceId, elapsedMs,
            PartyBotEngine::EncounterTraceEventClass::Important))
    {
        m_pendingCastTraceActionId = 0;
        m_pendingCastTraceEncounterId = 0;
        m_pendingCastTraceTargetGuid = 0;
        m_pendingCastTraceSpellId = 0;
        m_pendingCastTraceSpellBound = false;
        return;
    }
    uint32 const sequence = m_partyCoordinator->NextEncounterSequence();
    m_decisionTrace.RecordEncounterCastResult(
        me, m_partyCoordinator->GetEncounterGroupId(), mapId, instanceId,
        encounterId, sequence, elapsedMs, m_pendingCastTraceActionId,
        targetGuid, spellId, detail, detail == SPELL_CAST_OK,
        reason ? reason : "unspecified");
    m_pendingCastTraceActionId = 0;
    m_pendingCastTraceEncounterId = 0;
    m_pendingCastTraceTargetGuid = 0;
    m_pendingCastTraceSpellId = 0;
    m_pendingCastTraceSpellBound = false;
}

uint64 PartyBotAI::OnSpellCastPreparing(uint32 spellId, uint64 coreTargetGuid,
                                        uint64& encounterId, uint64& traceTargetGuid,
                                        bool& engineAction)
{
    encounterId = 0;
    traceTargetGuid = 0;
    engineAction = false;
    if (me)
        m_partyBotEngine.InvalidateDecisionState();

    // EngineActionObserver brackets Action::Execute even with DecisionTrace off.
    // Bind the action ID to this root Spell independently of diagnostics; Spell
    // carries the source bit until its later Core finish/cancel callback.
    bool const matchesActiveEngineAction = m_activeEngineActionId &&
        !m_activeEngineActionSpellBound &&
        (!m_activeEngineActionSpellId || m_activeEngineActionSpellId == spellId) &&
        (!m_activeEngineActionTargetGuid ||
         !coreTargetGuid || m_activeEngineActionTargetGuid == coreTargetGuid);
    if (matchesActiveEngineAction)
    {
        engineAction = true;
        encounterId = m_activeEngineActionEncounterId;
        traceTargetGuid = m_activeEngineActionTargetGuid
            ? m_activeEngineActionTargetGuid : coreTargetGuid;
        m_activeEngineActionSpellBound = true;
        if (m_pendingGroupRaidCoreActionId == m_activeEngineActionId &&
            m_pendingGroupRaidActionSpellId == spellId &&
            m_pendingGroupRaidActionTargetGuid == traceTargetGuid)
            m_pendingGroupRaidActionSpellBound = true;
        if (m_pendingCrowdControlActionId == m_activeEngineActionId &&
            m_pendingCrowdControlSpellId == spellId &&
            m_pendingCrowdControlTargetGuid == traceTargetGuid &&
            m_pendingCrowdControlEncounterId == m_activeEngineActionEncounterId)
            m_pendingCrowdControlSpellBound = true;

        // Preserve diagnostic cast_terminal correlation if an active encounter
        // and trace window exist. Listener delivery does not depend on this.
        if (!m_pendingCastTraceActionId && me && m_decisionTrace.IsEnabled() &&
            m_partyCoordinator && m_partyCoordinator->HasActiveEncounter() &&
            m_partyCoordinatorMapId == me->GetMapId() &&
            m_partyCoordinatorInstanceId == me->GetInstanceId() &&
            m_partyCoordinator->GetEncounterId() == m_activeEngineActionEncounterId)
        {
            m_pendingCastTraceActionId = m_activeEngineActionId;
            m_pendingCastTraceEncounterId = m_activeEngineActionEncounterId;
            m_pendingCastTraceTargetGuid = traceTargetGuid;
            m_pendingCastTraceSpellId = spellId;
            m_pendingCastTraceSpellBound = false;
        }
        if (!m_decisionTrace.IsEnabled() || !m_pendingCastTraceActionId ||
            m_pendingCastTraceActionId != m_activeEngineActionId)
            return m_activeEngineActionId;
    }

    // Legacy DoCastSpell correlation remains trace-only and never masquerades
    // as an Engine action ID.
    if (!me || !m_decisionTrace.IsEnabled() || !m_partyCoordinator ||
        !m_partyCoordinator->HasActiveEncounter() ||
        !m_pendingCastTraceActionId || m_pendingCastTraceSpellBound ||
        m_pendingCastTraceSpellId != spellId ||
        (coreTargetGuid && coreTargetGuid != m_pendingCastTraceTargetGuid))
        return 0;

    uint32 const mapId = me->GetMapId();
    uint32 const instanceId = me->GetInstanceId();
    if (m_partyCoordinatorMapId != mapId ||
        m_partyCoordinatorInstanceId != instanceId ||
        m_partyCoordinator->GetEncounterMapId() != mapId ||
        m_partyCoordinator->GetEncounterInstanceId() != instanceId ||
        m_partyCoordinator->GetEncounterId() != m_pendingCastTraceEncounterId)
        return 0;

    m_pendingCastTraceSpellBound = true;
    encounterId = m_pendingCastTraceEncounterId;
    traceTargetGuid = m_pendingCastTraceTargetGuid;
    return m_pendingCastTraceActionId;
}

void PartyBotAI::OnSpellCastFinished(uint64 actionId, uint64 encounterId,
                                     uint32 spellId, uint64 targetGuid,
                                     bool success, bool interrupted, bool engineAction,
                                     bool hasTargetMissCondition, uint8 targetMissCondition)
{
    if (me)
        m_partyBotEngine.InvalidateDecisionState();

    // A resurrection action owns one exact corpse reservation while the Core
    // Spell is in flight. Release only that (type,target,caster) row at terminal;
    // other Bots' and this Bot's unrelated reservations remain untouched.
    if (engineAction && me && m_resurrectionSpell &&
        spellId == m_resurrectionSpell->Id && targetGuid && m_partyCoordinator &&
        m_partyCoordinatorMapId == me->GetMapId() &&
        m_partyCoordinatorInstanceId == me->GetInstanceId())
        m_partyCoordinator->ReleaseReservation(
            PartyBotEngine::ReservationType::Resurrection, targetGuid,
            me->GetObjectGuid().GetRawValue());

    // Translate the genuine Core Spell terminal into the exact global owner row.
    // The value identity was captured on the owning Map before cast dispatch;
    // the authority rechecks Group lifetime, membership and actor binding.
    if (engineAction && actionId && m_pendingGroupRaidActionBound &&
        actionId == m_pendingGroupRaidCoreActionId &&
        m_pendingGroupRaidActionSpellBound &&
        targetGuid == m_pendingGroupRaidActionTargetGuid &&
        spellId == m_pendingGroupRaidActionSpellId && me &&
        me->GetMapBindingGeneration() == m_pendingGroupRaidOwnerBindingGeneration)
    {
        using namespace PartyBotEngine::GroupRaid;
        GroupIdentity identity;
        identity.coreGroupId = m_pendingGroupRaidCoreGroupId;
        identity.generation = m_pendingGroupRaidGroupGeneration;
        std::shared_ptr<GroupRaidAssignmentAuthority> authority =
            GroupRaidAssignmentAuthorityRegistry::Instance().Acquire(identity);
        if (authority)
        {
            AssignmentEvent terminal;
            terminal.kind = interrupted ? AssignmentEventKind::CoreActionInterrupted
                : (success ? AssignmentEventKind::CoreActionSucceeded
                           : AssignmentEventKind::CoreActionFailed);
            terminal.group = identity;
            terminal.membership.value = m_pendingGroupRaidMembershipGeneration;
            terminal.id.value = m_pendingGroupRaidAssignmentId;
            terminal.generation.value = m_pendingGroupRaidAssignmentGeneration;
            terminal.actorGuid = me->GetObjectGuid().GetRawValue();
            terminal.actorBinding.value = m_pendingGroupRaidOwnerBindingGeneration;
            terminal.actionId = actionId;
            terminal.actionTargetGuid = targetGuid;
            terminal.actionSpellId = spellId;
            terminal.nowMs = WorldTimer::getMSTime();
            authority->ApplyEvent(terminal);
        }
    }

    // Core terminal is separate from the synchronous Action::Execute result.
    // Notify before trace gates so listeners work with DecisionTrace disabled.
    if (engineAction && actionId)
    {
        PartyBotEngine::CoreSpellTerminalEvent event;
        event.actionId = actionId;
        event.encounterId = encounterId;
        event.targetGuid = targetGuid;
        event.spellId = spellId;
        event.occurredAtMs = WorldTimer::getMSTime();
        event.status = interrupted
            ? PartyBotEngine::CoreSpellTerminalStatus::Interrupted
            : (success ? PartyBotEngine::CoreSpellTerminalStatus::Succeeded
                       : PartyBotEngine::CoreSpellTerminalStatus::Failed);
        event.hasTargetMissCondition = hasTargetMissCondition;
        event.targetMissCondition = targetMissCondition;
        m_partyBotEngine.NotifyCoreSpellTerminal(event);
    }

    if (actionId && actionId == m_pendingGroupRaidCoreActionId)
        ClearPendingGroupRaidAction();
    if (actionId && actionId == m_pendingDirectDamageActionId)
        ClearPendingDirectDamageAction();
    if (actionId && actionId == m_pendingCrowdControlActionId)
        ClearPendingCrowdControlAction();

    bool const matchingPendingCast = actionId &&
        actionId == m_pendingCastTraceActionId &&
        encounterId == m_pendingCastTraceEncounterId;
    if (matchingPendingCast)
    {
        m_pendingCastTraceActionId = 0;
        m_pendingCastTraceEncounterId = 0;
        m_pendingCastTraceTargetGuid = 0;
        m_pendingCastTraceSpellId = 0;
        m_pendingCastTraceSpellBound = false;
    }

    if (!me || !m_decisionTrace.IsEnabled() || !actionId || !encounterId ||
        !m_partyCoordinator || !m_partyCoordinator->HasActiveEncounter() ||
        m_partyCoordinator->GetEncounterId() != encounterId)
        return;

    uint32 const mapId = me->GetMapId();
    uint32 const instanceId = me->GetInstanceId();
    if (m_partyCoordinatorMapId != mapId ||
        m_partyCoordinatorInstanceId != instanceId ||
        m_partyCoordinator->GetEncounterMapId() != mapId ||
        m_partyCoordinator->GetEncounterInstanceId() != instanceId)
        return;

    uint32 const elapsedMs = m_partyCoordinator->GetEncounterElapsedMs(WorldTimer::getMSTime());
    if (!AdmitPartyEncounterTrace(m_decisionTrace, me, *m_partyCoordinator,
            encounterId, m_partyCoordinator->GetEncounterGroupId(), mapId,
            instanceId, elapsedMs,
            PartyBotEngine::EncounterTraceEventClass::Important))
        return;
    uint32 const sequence = m_partyCoordinator->NextEncounterSequence();
    m_decisionTrace.RecordEncounterCastTerminal(
        me, m_partyCoordinator->GetEncounterGroupId(), mapId, instanceId,
        encounterId, sequence,
        m_partyCoordinator->GetEncounterElapsedMs(WorldTimer::getMSTime()),
        actionId, spellId, targetGuid, success, interrupted);
}

std::uint32_t PartyBotAI::GetResurrectionSpellId() const
{
    return m_resurrectionSpell ? m_resurrectionSpell->Id : 0;
}

bool PartyBotAI::CanResurrectGroupMember(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const
{
    if (!me || !me->IsInWorld() || !me->IsAlive() || !targetGuid ||
        targetGuid == me->GetObjectGuid().GetRawValue() ||
        !m_resurrectionSpell || m_resurrectionSpell->Id != spellId ||
        context.bot.guid != me->GetObjectGuid().GetRawValue() ||
        context.bot.resurrectionSpellId != spellId ||
        context.snapshot.mapId != me->GetMapId() ||
        context.snapshot.instanceId != me->GetInstanceId() ||
        !me->GetMap() || context.snapshot.mapId != me->GetMap()->GetId() ||
        context.snapshot.instanceId != me->GetMap()->GetInstanceId() ||
        IsInDuel() || me->InBattleGround() || me->IsInCombat() ||
        me->GetVictim() || me->IsNonMeleeSpellCasted())
        return false;

    Group* const group = me->GetGroup();
    Unit* const targetUnit = me->GetMap()->GetUnit(ObjectGuid(targetGuid));
    Player* const target = targetUnit ? targetUnit->ToPlayer() : nullptr;
    if (!group || group->isBGGroup() || group->GetId() != context.snapshot.groupId ||
        !group->IsMember(me->GetObjectGuid()) ||
        !target || targetUnit != target || !target->IsInWorld() ||
        target->IsAlive() || target->GetDeathState() != CORPSE ||
        target->IsRessurectRequested() || target->GetGroup() != group ||
        !group->IsMember(target->GetObjectGuid()) ||
        target->GetMap() != me->GetMap() ||
        target->GetMapId() != context.snapshot.mapId ||
        target->GetInstanceId() != context.snapshot.instanceId ||
        !me->IsWithinLOSInMap(target) ||
        !m_resurrectionSpell->IsTargetInRange(me, target) ||
        !CanTryToCastSpell(target, m_resurrectionSpell) ||
        context.coordinator.HasReservation(
            PartyBotEngine::ReservationType::Resurrection, targetGuid, 0,
            context.nowMs))
        return false;

    return true;
}

bool PartyBotAI::StartGroupResurrection(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId)
{
    if (!CanResurrectGroupMember(context, targetGuid, spellId))
        return false;

    Player* const target = me->GetMap()->GetUnit(ObjectGuid(targetGuid))->ToPlayer();
    PartyBotEngine::Reservation reservation;
    reservation.type = PartyBotEngine::ReservationType::Resurrection;
    reservation.targetGuid = targetGuid;
    reservation.ownerGuid = me->GetObjectGuid().GetRawValue();
    reservation.spellId = spellId;
    reservation.expiresAtMs = context.nowMs + 60000u;
    if (!context.coordinator.TryReserve(reservation, context.nowMs))
        return false;

    // Match the established Bot spell helper's dismount/facing/target behavior,
    // while retaining Engine action correlation through Core Spell prepare/finish.
    me->RemoveSpellsCausingAura(SPELL_AURA_MOUNTED);
    me->SetFacingToObject(target);
    me->SetTargetGuid(target->GetObjectGuid());
    SpellCastResult const castResult = me->CastSpell(target, m_resurrectionSpell, false);
    if (castResult != SPELL_CAST_OK)
    {
        context.coordinator.ReleaseReservation(
            PartyBotEngine::ReservationType::Resurrection, targetGuid,
            me->GetObjectGuid().GetRawValue());
        return false;
    }

    context.coordinator.InvalidateSnapshot();
    return true;
}

PartyBotEngine::ThreatImpactEstimate PartyBotAI::EstimateDirectHealThreatImpact(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const
{
    using namespace PartyBotEngine;
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = context.snapshot.epoch;
    estimate.reason = "priest_direct_heal_core_context_unresolved";

    if (!CanCastDirectHeal(context, targetGuid, spellId))
    {
        estimate.reason = "priest_direct_heal_live_preflight_rejected";
        return estimate;
    }

    Unit* const target = me->GetMap()->GetUnit(ObjectGuid(targetGuid));
    SpellEntry const* const spell = sSpellMgr.GetSpellEntry(spellId);
    if (!target || !target->IsPlayer() || !spell)
    {
        estimate.reason = "priest_direct_heal_target_or_spell_unresolved";
        return estimate;
    }

    return EstimateSupportedInstantDirectHealThreat(
        me, target, spell, context.snapshot);
}

bool PartyBotAI::CanCastDirectHeal(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const
{
    using namespace PartyBotEngine;
    auto setSimulatorPreflightStage = [this](std::uint32_t stage)
    {
        if (m_simulatorExecutionAuthorityOverride >= 0)
            m_simulatorGroupRaidHealCastPreflightStage = stage;
    };
    setSimulatorPreflightStage(1u); // entered live Core preflight

    if (!me || !me->IsInWorld() || !me->IsAlive() ||
        me->GetClass() != CLASS_PRIEST || GetRole() != ROLE_HEALER ||
        !targetGuid || !spellId || !me->GetMap() ||
        context.bot.guid != me->GetObjectGuid().GetRawValue() ||
        context.bot.classId != CLASS_PRIEST ||
        context.bot.roleId != static_cast<std::uint8_t>(PartyRole::Healer) ||
        !context.bot.isPlayerBot || !context.bot.online || !context.bot.alive ||
        context.bot.currentSpellId ||
        context.snapshot.mapId != me->GetMapId() ||
        context.snapshot.instanceId != me->GetInstanceId() ||
        context.snapshot.mapId != me->GetMap()->GetId() ||
        context.snapshot.instanceId != me->GetMap()->GetInstanceId())
    {
        setSimulatorPreflightStage(2u); // actor, role, cast-state or shard gate
        return false;
    }

    PartyMemberSnapshot const* targetSnapshot =
        context.snapshot.FindMember(targetGuid);
    if (!targetSnapshot || !targetSnapshot->online || !targetSnapshot->alive ||
        !targetSnapshot->maxHealth ||
        targetSnapshot->mapId != context.snapshot.mapId ||
        targetSnapshot->instanceId != context.snapshot.instanceId ||
        targetSnapshot->health >= targetSnapshot->maxHealth)
    {
        setSimulatorPreflightStage(3u); // recipient snapshot gate
        return false;
    }

    Group* const group = me->GetGroup();
    if (!group || group->isBGGroup() ||
        group->GetId() != context.snapshot.groupId ||
        !group->IsMember(me->GetObjectGuid()))
    {
        setSimulatorPreflightStage(4u); // live Group identity/membership gate
        return false;
    }

    Unit* const targetUnit = me->GetMap()->GetUnit(ObjectGuid(targetGuid));
    Player* const target = targetUnit ? targetUnit->ToPlayer() : nullptr;
    if (!target || targetUnit != target)
    {
        setSimulatorPreflightStage(5u); // live recipient resolution/type gate
        return false;
    }

    if (!target->IsInWorld() || !target->IsAlive() ||
        target->GetHealth() >= target->GetMaxHealth())
    {
        setSimulatorPreflightStage(6u); // live recipient state gate
        return false;
    }

    if (target->GetGroup() != group ||
        !group->IsMember(target->GetObjectGuid()))
    {
        setSimulatorPreflightStage(7u); // recipient Group membership gate
        return false;
    }

    if (target->GetMap() != me->GetMap() ||
        target->GetMapId() != context.snapshot.mapId ||
        target->GetInstanceId() != context.snapshot.instanceId)
    {
        setSimulatorPreflightStage(8u); // recipient Map/instance gate
        return false;
    }

    SpellEntry const* const spell = sSpellMgr.GetSpellEntry(spellId);
    if (!spell || spell->IsAreaOfEffectSpell() ||
        !spell->IsPositiveSpell() || spell->ScriptId != 0 ||
        spell->CanTriggerWeaponProcs() || spell->IsReflectableSpell() ||
        m_spellListDirectHeal.find(spell) == m_spellListDirectHeal.end())
    {
        setSimulatorPreflightStage(9u); // live supported spell/profile gate
        return false;
    }

    if (!me->IsWithinLOSInMap(target))
    {
        setSimulatorPreflightStage(10u); // line-of-sight gate
        return false;
    }

    if (!IsSupportedSingleTargetDirectHealSpellShape(spell))
    {
        setSimulatorPreflightStage(11u); // supported spell shape gate
        return false;
    }

    bool hasCasterTargetSelector = false;
    for (std::uint32_t effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
    {
        if (spell->Effect[effect] != SPELL_EFFECT_HEAL)
            continue;
        hasCasterTargetSelector =
            spell->EffectImplicitTargetA[effect] == TARGET_UNIT_CASTER ||
            spell->EffectImplicitTargetB[effect] == TARGET_UNIT_CASTER;
        break;
    }
    if (!IsSupportedDirectHealTargetRelation(
            hasCasterTargetSelector, target == me))
    {
        setSimulatorPreflightStage(12u); // caster/recipient target relation
        return false;
    }

    if (!spell->IsTargetInRange(me, target))
    {
        setSimulatorPreflightStage(13u); // spell's actual Core range
        return false;
    }
    setSimulatorPreflightStage(14u); // reached Core CanTryToCastSpell policy
    if (!CanTryToCastSpell(target, spell))
    {
        setSimulatorPreflightStage(15u); // cooldown/GCD/power/Core cast policy
        return false;
    }

    setSimulatorPreflightStage(16u); // all live gates accepted
    return true;
}

bool PartyBotAI::StartDirectHeal(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId,
    PartyBotEngine::ActionId actionId)
{
    using namespace PartyBotEngine;
    using namespace PartyBotEngine::GroupRaid;
    if (!actionId || !me || !me->IsInWorld() ||
        m_activeEngineActionId != actionId ||
        m_activeEngineActionTargetGuid != targetGuid ||
        m_activeEngineActionSpellId != spellId ||
        m_activeEngineActionSpellBound || m_pendingGroupRaidActionBound ||
        !m_partyCoordinator || &context.coordinator != static_cast<CoreCommandCoordinator*>(m_partyCoordinator.get()) ||
        !CanCastDirectHeal(context, targetGuid, spellId))
        return false;

    Group* const coreGroup = me->GetGroup();
    if (!coreGroup || coreGroup->isBGGroup() || !coreGroup->GetId() ||
        !context.snapshot.hasCompleteGroupRoster ||
        !context.snapshot.hasGroupRaidObservation ||
        context.snapshot.groupRaidObservation.completeness !=
            ObservationCompleteness::Complete)
        return false;

    GroupIdentity identity;
    identity.coreGroupId = coreGroup->GetId();
    identity.generation = coreGroup->GetLifetimeGeneration();
    if (!identity.IsValid() || context.snapshot.groupIdentity != identity ||
        context.snapshot.groupRoster.group != identity ||
        context.snapshot.groupRaidObservation.group != identity ||
        context.snapshot.groupRaidObservation.membership !=
            context.snapshot.groupRoster.membership)
        return false;

    GroupRosterCursor currentRoster;
    GroupRaidObservation currentObservation;
    if (!GroupRosterRegistry::Instance().CopyCurrentComplete(identity, currentRoster) ||
        currentRoster.membership != context.snapshot.groupRoster.membership ||
        !GroupRaidObservationRegistry::Instance().CopyCurrent(
            identity, currentRoster.membership, context.nowMs,
            GroupRaidObservationRegistry::DefaultMaxSourceAgeMs,
            currentObservation) ||
        currentObservation.completeness != ObservationCompleteness::Complete ||
        currentObservation.epoch != context.snapshot.groupRaidObservation.epoch)
        return false;

    MemberBindingGeneration ownerBinding;
    ownerBinding.value = me->GetMapBindingGeneration();
    Guid const ownerGuid = me->GetObjectGuid().GetRawValue();
    if (!ownerBinding.IsValid() || context.bot.guid != ownerGuid ||
        context.bot.classId != CLASS_PRIEST ||
        context.bot.roleId != static_cast<std::uint8_t>(PartyRole::Healer) ||
        !context.bot.isPlayerBot)
        return false;

    GroupRaidObservationMember const* observedOwner = nullptr;
    GroupRaidObservationMember const* observedRecipient = nullptr;
    for (GroupRaidObservationMember const& member : currentObservation.members)
    {
        if (member.rosterMember.guid == ownerGuid)
            observedOwner = &member;
        if (member.rosterMember.guid == targetGuid)
            observedRecipient = &member;
    }
    if (!observedOwner || !observedRecipient ||
        observedOwner->rosterMember.participantKind != GroupParticipantKind::Bot ||
        observedOwner->completeness != ObservationCompleteness::Complete ||
        !observedOwner->hasMapObservation ||
        observedOwner->mapObservation.bindingGeneration != ownerBinding ||
        !observedOwner->mapObservation.alive ||
        !observedOwner->mapObservation.isHealerBot ||
        !(observedOwner->mapObservation.validFields & MemberFieldHealerIdentity) ||
        !(observedOwner->mapObservation.validFields & MemberFieldHealSpellProfiles) ||
        !observedRecipient->hasMapObservation ||
        observedRecipient->completeness != ObservationCompleteness::Complete ||
        !(observedRecipient->mapObservation.validFields & MemberFieldHealthResources) ||
        observedRecipient->partition.mapId != me->GetMapId() ||
        observedRecipient->partition.instanceId != me->GetInstanceId() ||
        observedRecipient->partition.lifetimeGeneration !=
            observedOwner->partition.lifetimeGeneration ||
        observedOwner->partition.mapId != me->GetMapId() ||
        observedOwner->partition.instanceId != me->GetInstanceId())
        return false;

    std::shared_ptr<GroupRaidAssignmentAuthority> authority =
        GroupRaidAssignmentAuthorityRegistry::Instance().Acquire(identity);
    if (!authority)
        return false;

    std::vector<AuthorizedAssignment> inFlight;
    if (!authority->CopyInFlightAssignmentsForOwner(
            ownerGuid, ownerBinding, context.nowMs, inFlight))
        return false;

    AuthorizedAssignment const* matchingAssignment = nullptr;
    std::size_t matchingCount = 0;
    for (AuthorizedAssignment const& assignment : inFlight)
        if (assignment.slot.responsibility == AssignmentResponsibility::Healer &&
            assignment.slot.subjectGuid == targetGuid &&
            assignment.healSpellId == spellId &&
            assignment.lifecycle.group == identity &&
            assignment.lifecycle.membership == currentRoster.membership &&
            assignment.lifecycle.ownerGuid == ownerGuid &&
            assignment.ownerBinding == ownerBinding &&
            assignment.lifecycle.state == AssignmentState::InFlight &&
            !assignment.lifecycle.executionActionId &&
            assignment.lifecycle.sourceObservationEpoch.IsValid() &&
            assignment.lifecycle.sourceObservationEpoch.value <=
                currentObservation.epoch.value &&
            assignment.healCoverageAmount)
        {
            matchingAssignment = &assignment;
            ++matchingCount;
        }
    if (matchingCount != 1u || !matchingAssignment)
        return false;

    AssignmentEvent bind;
    bind.kind = AssignmentEventKind::BindAction;
    bind.group = identity;
    bind.membership = currentRoster.membership;
    bind.hasEncounter = matchingAssignment->lifecycle.hasEncounter;
    bind.encounter = matchingAssignment->lifecycle.encounter;
    bind.id = matchingAssignment->lifecycle.id;
    bind.generation = matchingAssignment->lifecycle.generation;
    bind.actorGuid = ownerGuid;
    bind.actorBinding = ownerBinding;
    bind.actionId = actionId;
    bind.actionTargetGuid = targetGuid;
    bind.actionSpellId = spellId;
    bind.nowMs = context.nowMs;
    if (authority->ApplyEvent(bind) != AuthorityResult::Accepted)
        return false;

    m_pendingGroupRaidActionBound = true;
    m_pendingGroupRaidCoreActionId = actionId;
    m_pendingGroupRaidActionTargetGuid = targetGuid;
    m_pendingGroupRaidActionSpellId = spellId;
    m_pendingGroupRaidActionSpellBound = false;
    m_pendingGroupRaidCoreGroupId = identity.coreGroupId;
    m_pendingGroupRaidGroupGeneration = identity.generation;
    m_pendingGroupRaidMembershipGeneration = currentRoster.membership.value;
    m_pendingGroupRaidAssignmentId = matchingAssignment->lifecycle.id.value;
    m_pendingGroupRaidAssignmentGeneration =
        matchingAssignment->lifecycle.generation.value;
    m_pendingGroupRaidOwnerBindingGeneration = ownerBinding.value;

    Unit* const target = me->GetMap()->GetUnit(ObjectGuid(targetGuid));
    SpellEntry const* const spell = sSpellMgr.GetSpellEntry(spellId);
    if (!target || !spell || DoCastSpell(target, spell) != SPELL_CAST_OK)
    {
        AssignmentEvent rejected = bind;
        rejected.kind = AssignmentEventKind::CoreActionRejected;
        rejected.nowMs = WorldTimer::getMSTime();
        authority->ApplyEvent(rejected);
        ClearPendingGroupRaidAction();
        return false;
    }

    context.coordinator.InvalidateSnapshot();
    m_partyBotEngine.InvalidateDecisionState();
    return true;
}

char const* PartyBotAI::GetDirectDamagePreflightRejectionReason(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid mainTankGuid,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const
{
    using namespace PartyBotEngine;
    if (!me || !me->IsInWorld() || !me->IsAlive() ||
        me->GetClass() != CLASS_PRIEST || GetRole() != ROLE_RANGE_DPS ||
        spellId != 585u || !mainTankGuid || !targetGuid || !me->GetMap())
        return "priest_smite_actor_or_request_invalid";

    if (context.bot.guid != me->GetObjectGuid().GetRawValue() ||
        context.bot.classId != CLASS_PRIEST ||
        context.bot.roleId != static_cast<std::uint8_t>(PartyRole::RangedDamage) ||
        !context.bot.isPlayerBot || !context.bot.online || !context.bot.alive)
        return "priest_smite_bot_snapshot_invalid";

    if (context.bot.currentSpellId)
        return "priest_smite_bot_already_casting";

    Map* const map = me->GetMap();
    if (context.snapshot.mapId != me->GetMapId() ||
        context.snapshot.instanceId != me->GetInstanceId() ||
        context.snapshot.mapId != map->GetId() ||
        context.snapshot.instanceId != map->GetInstanceId() ||
        !context.snapshot.groupId || !context.snapshot.hostilesComplete)
        return "priest_smite_snapshot_context_invalid";

    if (static_cast<std::uint32_t>(context.nowMs -
            context.snapshot.capturedAtMs) > 250u)
        return "priest_smite_snapshot_stale";

    PartyMemberSnapshot const* mainTankSnapshot = nullptr;
    std::size_t mainTankMatches = 0;
    for (PartyMemberSnapshot const& member : context.snapshot.members)
    {
        if (member.guid != mainTankGuid)
            continue;
        mainTankSnapshot = &member;
        ++mainTankMatches;
    }
    if (mainTankMatches != 1 || !mainTankSnapshot ||
        !mainTankSnapshot->online || !mainTankSnapshot->alive ||
        !mainTankSnapshot->isMainTank ||
        mainTankSnapshot->mapId != context.snapshot.mapId ||
        mainTankSnapshot->instanceId != context.snapshot.instanceId ||
        mainTankSnapshot->victimGuid != targetGuid)
        return "priest_smite_main_tank_snapshot_invalid";

    HostileSnapshot const* hostileSnapshot = nullptr;
    std::size_t hostileMatches = 0;
    for (HostileSnapshot const& hostile : context.snapshot.hostiles)
    {
        if (hostile.guid != targetGuid)
            continue;
        hostileSnapshot = &hostile;
        ++hostileMatches;
    }
    if (hostileMatches != 1 || !hostileSnapshot ||
        !hostileSnapshot->alive || hostileSnapshot->crowdControlProtected ||
        hostileSnapshot->victimGuid != mainTankGuid)
        return "priest_smite_hostile_snapshot_invalid";

    Group* const group = me->GetGroup();
    Unit* const targetUnit = map->GetUnit(ObjectGuid(targetGuid));
    Creature* const hostile = targetUnit ? targetUnit->ToCreature() : nullptr;
    SpellEntry const* const spell = sSpellMgr.GetSpellEntry(spellId);
    if (!group || group->isBGGroup() ||
        group->GetId() != context.snapshot.groupId ||
        !group->IsMember(me->GetObjectGuid()))
        return "priest_smite_live_group_context_invalid";

    if (!hostile || targetUnit != hostile || !hostile->IsInWorld() ||
        !hostile->IsAlive() || hostile->GetMap() != map ||
        hostile->GetInstanceId() != context.snapshot.instanceId ||
        !me->CanAttack(hostile))
        return "priest_smite_live_hostile_invalid";

    if (IsLiveCrowdControlProtected(hostile))
        return "priest_smite_live_hostile_crowd_control_protected";

    PartyBotEngine::CoreCommandActorIdentity const actorIdentity{
        context.bot.guid, context.snapshot.mapId, context.snapshot.instanceId,
        context.bot.mapId, context.bot.instanceId, context.bot.online, context.bot.alive};
    char const* const assistRejection =
        GetDpsMainTankAssistPreflightRejectionReason(
            actorIdentity, context.snapshot.groupId, mainTankGuid, targetGuid);
    if (assistRejection)
        return assistRejection;

    if (!spell || spell->Id != 585u)
        return "priest_smite_spell_entry_invalid";
    if (!IsSupportedPartyBotDirectDamageSpellProfile(spell))
        return "priest_smite_spell_profile_unsupported";
    if (!me->HasSpell(spellId))
        return "priest_smite_spell_not_known";
    if (!SpellMgr::IsSpellValid(spell, me, false))
        return "priest_smite_spell_invalid_for_actor";
    if (!spell->IsTargetInRange(me, hostile))
        return "priest_smite_target_out_of_range";
    if (!me->IsWithinLOSInMap(hostile))
        return "priest_smite_target_not_in_los";
    if (!me->IsSpellReady(spell))
        return "priest_smite_spell_not_ready";
    if (me->HasGCD(spell))
        return "priest_smite_global_cooldown";
    if (!CanTryToCastSpell(hostile, spell))
        return "priest_smite_core_cast_policy_rejected";

    return nullptr;
}

bool PartyBotAI::CanCastDirectDamage(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid mainTankGuid,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const
{
    return GetDirectDamagePreflightRejectionReason(
        context, mainTankGuid, targetGuid, spellId) == nullptr;
}

PartyBotEngine::ThreatImpactEstimate PartyBotAI::EstimateDirectDamageThreatImpact(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid mainTankGuid,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const
{
    using namespace PartyBotEngine;
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = context.snapshot.epoch;
    char const* const preflightRejection =
        GetDirectDamagePreflightRejectionReason(
            context, mainTankGuid, targetGuid, spellId);
    if (preflightRejection)
    {
        estimate.reason = preflightRejection;
        return estimate;
    }

    Unit* const targetUnit =
        me->GetMap()->GetUnit(ObjectGuid(targetGuid));
    Creature* const hostile = targetUnit ? targetUnit->ToCreature() : nullptr;
    SpellEntry const* const spell = sSpellMgr.GetSpellEntry(spellId);
    if (!hostile || !spell)
    {
        estimate.reason = "priest_smite_core_target_or_spell_unresolved";
        return estimate;
    }

    return EstimateSupportedDirectDamageThreatUpperBound(
        me, hostile, spell, context.snapshot.epoch).threatImpact;
}

bool PartyBotAI::StartDirectDamage(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid mainTankGuid,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId,
    PartyBotEngine::ActionId actionId,
    PartyBotEngine::ThreatActionId threatActionId)
{
    using namespace PartyBotEngine;
    if (!me || !me->IsInWorld() || !me->IsAlive() || !me->GetMap() ||
        !actionId || threatActionId != actionId ||
        m_activeEngineActionId != actionId ||
        m_activeEngineActionTargetGuid != targetGuid ||
        m_activeEngineActionSpellId != spellId ||
        m_pendingDirectDamageActionId || !m_partyCoordinator ||
        &context.coordinator != static_cast<CoreCommandCoordinator*>(m_partyCoordinator.get()))
        return false;

    // Engine evaluation is advisory. Rebuild the complete owning-Map snapshot
    // at the final dispatch boundary so MainTank victim, live CC, target,
    // spell readiness and ThreatBudget are checked against current Core state.
    Guid const ownerGuid = me->GetObjectGuid().GetRawValue();
    context.coordinator.InvalidateSnapshot();
    uint32 const dispatchNowMs = WorldTimer::getMSTime();
    PartySnapshot const* dispatchSnapshot = PartyBotHost::PartySnapshotBuilder::GetOrBuild(
        me, *m_partyCoordinator, dispatchNowMs, 0u);
    PartyMemberSnapshot const* dispatchBotSnapshot = dispatchSnapshot
        ? dispatchSnapshot->FindMember(ownerGuid) : nullptr;
    if (!dispatchSnapshot || !dispatchBotSnapshot ||
        static_cast<uint32_t>(dispatchNowMs - dispatchSnapshot->capturedAtMs) > 250u)
        return false;

    DecisionContext dispatchContext(
        *dispatchSnapshot, *dispatchBotSnapshot, *m_partyCoordinator, dispatchNowMs);
    if (!context.coordinator.HasActiveEncounter() ||
        context.coordinator.GetEncounterGroupId() !=
            dispatchContext.snapshot.groupId ||
        !CanCastDirectDamage(
            dispatchContext, mainTankGuid, targetGuid, spellId))
        return false;

    Unit* const targetUnit =
        me->GetMap()->GetUnit(ObjectGuid(targetGuid));
    Creature* const hostile = targetUnit ? targetUnit->ToCreature() : nullptr;
    SpellEntry const* const spell = sSpellMgr.GetSpellEntry(spellId);
    if (!hostile || !spell)
        return false;

    DirectDamageThreatUpperBound const upperBound =
        EstimateSupportedDirectDamageThreatUpperBound(
            me, hostile, spell, dispatchContext.snapshot.epoch);
    if (upperBound.threatImpact.completeness != ThreatImpactCompleteness::Complete ||
        !IsThreatImpactEstimateForSnapshot(
            upperBound.threatImpact, dispatchContext.snapshot.epoch))
        return false;

    ThreatImpactBudgetResult const budget = AssessThreatImpactBudget(
        dispatchContext.snapshot, upperBound.threatImpact, *m_partyCoordinator,
        dispatchContext.nowMs, 250u, nullptr, actionId);
    if (budget.status != ThreatImpactBudgetStatus::Safe)
        return false;

    if (!ReserveDirectDamageThreatRows(
            *m_partyCoordinator, ownerGuid, actionId,
            upperBound.threatImpact, dispatchContext.nowMs))
        return false;

    // Keep only the in-flight action identity; policy has already been fully
    // checked at this owning-Map dispatch boundary.
    m_pendingDirectDamageActionId = actionId;

    // If this Bot has a current Group/Raid observation, a real Core action must
    // be bound to the exact AddOwnership row already in InFlight. This keeps
    // the first execution slice deliberately narrow and fail-closed: no local
    // target selection, no independent planner, and no cross-Map Core pointer.
    using namespace GroupRaid;
    bool groupRaidActionBound = false;
    GroupIdentity boundGroup;
    MembershipGeneration boundMembership;
    AssignmentId boundAssignment;
    AssignmentGeneration boundGeneration;
    MemberBindingGeneration boundOwnerBinding;
    if (dispatchContext.snapshot.hasGroupRaidObservation)
    {
        using namespace GroupRaid;
        Group* const coreGroup = me->GetGroup();
        if (!coreGroup || coreGroup->isBGGroup() ||
            !dispatchContext.snapshot.hasCompleteGroupRoster ||
            dispatchContext.snapshot.groupRaidObservation.completeness !=
                ObservationCompleteness::Complete)
        {
            ClearPendingDirectDamageAction();
            context.coordinator.ReleaseThreatAction(actionId, ownerGuid);
            return false;
        }

        boundGroup.coreGroupId = coreGroup->GetId();
        boundGroup.generation = coreGroup->GetLifetimeGeneration();
        GroupRosterCursor currentRoster;
        GroupRaidObservation currentObservation;
        boundOwnerBinding.value = me->GetMapBindingGeneration();
        if (!boundGroup.IsValid() || dispatchContext.snapshot.groupIdentity != boundGroup ||
            !boundOwnerBinding.IsValid() ||
            !GroupRosterRegistry::Instance().CopyCurrentComplete(boundGroup, currentRoster) ||
            currentRoster.membership != dispatchContext.snapshot.groupRoster.membership ||
            !GroupRaidObservationRegistry::Instance().CopyCurrent(
                boundGroup, currentRoster.membership, dispatchContext.nowMs,
                GroupRaidObservationRegistry::DefaultMaxSourceAgeMs, currentObservation) ||
            currentObservation.completeness != ObservationCompleteness::Complete ||
            currentObservation.epoch != dispatchContext.snapshot.groupRaidObservation.epoch)
        {
            ClearPendingDirectDamageAction();
            context.coordinator.ReleaseThreatAction(actionId, ownerGuid);
            return false;
        }
        boundMembership = currentRoster.membership;

        GroupRaidObservationMember const* observedOwner = nullptr;
        for (GroupRaidObservationMember const& member : currentObservation.members)
            if (member.rosterMember.guid == ownerGuid)
            {
                observedOwner = &member;
                break;
            }
        if (!observedOwner ||
            observedOwner->rosterMember.participantKind != GroupParticipantKind::Bot ||
            !observedOwner->hasMapObservation ||
            observedOwner->mapObservation.bindingGeneration != boundOwnerBinding ||
            observedOwner->partition.mapId != me->GetMapId() ||
            observedOwner->partition.instanceId != me->GetInstanceId() ||
            !observedOwner->mapObservation.inCombat ||
            observedOwner->mapObservation.victimGuid != targetGuid)
        {
            ClearPendingDirectDamageAction();
            context.coordinator.ReleaseThreatAction(actionId, ownerGuid);
            return false;
        }

        std::shared_ptr<GroupRaidAssignmentAuthority> authority =
            GroupRaidAssignmentAuthorityRegistry::Instance().Acquire(boundGroup);
        std::vector<AuthorizedAssignment> inFlight;
        if (!authority || !authority->CopyInFlightAssignmentsForOwner(
                ownerGuid, boundOwnerBinding, dispatchContext.nowMs, inFlight))
        {
            ClearPendingDirectDamageAction();
            context.coordinator.ReleaseThreatAction(actionId, ownerGuid);
            return false;
        }

        AuthorizedAssignment const* matchingAssignment = nullptr;
        std::size_t matchingCount = 0;
        for (AuthorizedAssignment const& assignment : inFlight)
            if (assignment.slot.responsibility == AssignmentResponsibility::AddOwnership &&
                assignment.slot.subjectGuid == targetGuid &&
                assignment.lifecycle.group == boundGroup &&
                assignment.lifecycle.membership == boundMembership &&
                assignment.lifecycle.ownerGuid == ownerGuid &&
                assignment.ownerBinding == boundOwnerBinding &&
                assignment.lifecycle.state == AssignmentState::InFlight &&
                assignment.lifecycle.executionActionId == 0 &&
                assignment.lifecycle.sourceObservationEpoch.IsValid() &&
                assignment.lifecycle.sourceObservationEpoch.value <= currentObservation.epoch.value)
            {
                matchingAssignment = &assignment;
                ++matchingCount;
            }
        if (matchingCount != 1 || !matchingAssignment)
        {
            ClearPendingDirectDamageAction();
            context.coordinator.ReleaseThreatAction(actionId, ownerGuid);
            return false;
        }

        AssignmentEvent bind;
        bind.kind = AssignmentEventKind::BindAction;
        bind.group = boundGroup;
        bind.membership = boundMembership;
        bind.id = matchingAssignment->lifecycle.id;
        bind.generation = matchingAssignment->lifecycle.generation;
        bind.actorGuid = ownerGuid;
        bind.actorBinding = boundOwnerBinding;
        bind.actionId = actionId;
        bind.actionTargetGuid = targetGuid;
        bind.actionSpellId = spellId;
        bind.nowMs = dispatchContext.nowMs;
        if (authority->ApplyEvent(bind) != AuthorityResult::Accepted)
        {
            ClearPendingDirectDamageAction();
            context.coordinator.ReleaseThreatAction(actionId, ownerGuid);
            return false;
        }
        boundAssignment = matchingAssignment->lifecycle.id;
        boundGeneration = matchingAssignment->lifecycle.generation;
        groupRaidActionBound = true;
    }
    else if (!m_simulatorAllowUnassignedDirectDamageForFixture)
    {
        // An absent/Unknown Group/Raid observation is not permission to fall
        // back to Bot-local combat execution. Only an explicitly opted-in
        // isolated simulator fixture may exercise the action adapter without
        // a globally addressed assignment.
        ClearPendingDirectDamageAction();
        context.coordinator.ReleaseThreatAction(actionId, ownerGuid);
        return false;
    }

    if (groupRaidActionBound)
    {
        m_pendingGroupRaidActionBound = true;
        m_pendingGroupRaidCoreActionId = actionId;
        m_pendingGroupRaidActionTargetGuid = targetGuid;
        m_pendingGroupRaidActionSpellId = spellId;
        m_pendingGroupRaidActionSpellBound = false;
        m_pendingGroupRaidCoreGroupId = boundGroup.coreGroupId;
        m_pendingGroupRaidGroupGeneration = boundGroup.generation;
        m_pendingGroupRaidMembershipGeneration = boundMembership.value;
        m_pendingGroupRaidAssignmentId = boundAssignment.value;
        m_pendingGroupRaidAssignmentGeneration = boundGeneration.value;
        m_pendingGroupRaidOwnerBindingGeneration = boundOwnerBinding.value;
    }

    me->SetFacingToObject(hostile);
    me->SetTargetGuid(hostile->GetObjectGuid());
    if (DoCastSpell(hostile, spell) != SPELL_CAST_OK)
    {
        if (m_pendingGroupRaidActionBound)
        {
            using namespace PartyBotEngine::GroupRaid;
            GroupIdentity identity;
            identity.coreGroupId = m_pendingGroupRaidCoreGroupId;
            identity.generation = m_pendingGroupRaidGroupGeneration;
            std::shared_ptr<GroupRaidAssignmentAuthority> authority =
                GroupRaidAssignmentAuthorityRegistry::Instance().Acquire(identity);
            if (authority)
            {
                AssignmentEvent rejected;
                rejected.kind = AssignmentEventKind::CoreActionRejected;
                rejected.group = identity;
                rejected.membership.value = m_pendingGroupRaidMembershipGeneration;
                rejected.id.value = m_pendingGroupRaidAssignmentId;
                rejected.generation.value = m_pendingGroupRaidAssignmentGeneration;
                rejected.actorGuid = ownerGuid;
                rejected.actorBinding.value = m_pendingGroupRaidOwnerBindingGeneration;
                rejected.actionId = actionId;
                rejected.actionTargetGuid = targetGuid;
                rejected.actionSpellId = spellId;
                rejected.nowMs = WorldTimer::getMSTime();
                authority->ApplyEvent(rejected);
            }
        }
        ClearPendingGroupRaidAction();
        ClearPendingDirectDamageAction();
        context.coordinator.ReleaseThreatAction(actionId, ownerGuid);
        return false;
    }

    context.coordinator.InvalidateSnapshot();
    m_partyBotEngine.InvalidateDecisionState();
    return true;
}

void PartyBotAI::ClearPendingGroupRaidAction()
{
    m_pendingGroupRaidActionBound = false;
    m_pendingGroupRaidCoreActionId = 0;
    m_pendingGroupRaidActionTargetGuid = 0;
    m_pendingGroupRaidActionSpellId = 0;
    m_pendingGroupRaidActionSpellBound = false;
    m_pendingGroupRaidCoreGroupId = 0;
    m_pendingGroupRaidGroupGeneration = 0;
    m_pendingGroupRaidMembershipGeneration = 0;
    m_pendingGroupRaidAssignmentId = 0;
    m_pendingGroupRaidAssignmentGeneration = 0;
    m_pendingGroupRaidOwnerBindingGeneration = 0;
}

void PartyBotAI::ClearPendingDirectDamageAction()
{
    m_pendingDirectDamageActionId = 0;
}

void PartyBotAI::ClearPendingCrowdControlAction()
{
    m_pendingCrowdControlActionId = 0;
    m_pendingCrowdControlTargetGuid = 0;
    m_pendingCrowdControlEncounterId = 0;
    m_pendingCrowdControlSpellId = 0;
    m_pendingCrowdControlGroupId = 0;
    m_pendingCrowdControlMapId = 0;
    m_pendingCrowdControlInstanceId = 0;
    m_pendingCrowdControlSpellBound = false;
}

bool PartyBotAI::CanCastCrowdControl(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const
{
    using namespace PartyBotEngine;
    if (!me || !me->IsInWorld() || !me->IsAlive() ||
        me->GetClass() != CLASS_MAGE || GetRole() != ROLE_RANGE_DPS ||
        spellId != 118u || !targetGuid || !me->GetMap() ||
        !m_partyCoordinator || &context.coordinator != static_cast<CoreCommandCoordinator*>(m_partyCoordinator.get()) ||
        !m_partyCoordinator->HasActiveEncounter() ||
        m_partyCoordinatorMapId != me->GetMapId() ||
        m_partyCoordinatorInstanceId != me->GetInstanceId() ||
        m_partyCoordinator->GetEncounterId() != context.coordinator.GetEncounterId() ||
        m_pendingCrowdControlActionId ||
        context.bot.guid != me->GetObjectGuid().GetRawValue() ||
        context.bot.classId != CLASS_MAGE ||
        context.bot.roleId != static_cast<std::uint8_t>(PartyRole::RangedDamage) ||
        !context.bot.isPlayerBot || !context.bot.online || !context.bot.alive ||
        context.snapshot.mapId != me->GetMapId() ||
        context.snapshot.instanceId != me->GetInstanceId() ||
        !context.snapshot.groupId || !context.snapshot.hostilesComplete ||
        static_cast<std::uint32_t>(context.nowMs - context.snapshot.capturedAtMs) > 250u)
        return false;

    PartyMemberSnapshot const* botSnapshot =
        context.snapshot.FindMember(me->GetObjectGuid().GetRawValue());
    HostileSnapshot const* hostileSnapshot =
        context.snapshot.FindHostile(targetGuid);
    if (!botSnapshot || !hostileSnapshot || !hostileSnapshot->alive ||
        hostileSnapshot->crowdControlProtected ||
        context.coordinator.HasReservation(
            ReservationType::CrowdControl, targetGuid, 0u, context.nowMs))
        return false;

    Map* const map = me->GetMap();
    Group* const group = me->GetGroup();
    Unit* const targetUnit = map->GetUnit(ObjectGuid(targetGuid));
    Creature* const hostile = targetUnit ? targetUnit->ToCreature() : nullptr;
    SpellEntry const* const spell = sSpellMgr.GetSpellEntry(spellId);
    if (!group || group->isBGGroup() ||
        group->GetId() != context.snapshot.groupId ||
        group->GetId() != context.coordinator.GetEncounterGroupId() ||
        !group->IsMember(me->GetObjectGuid()) ||
        !hostile || targetUnit != hostile ||
        !hostile->IsInWorld() || !hostile->IsAlive() ||
        hostile->GetMap() != map ||
        hostile->GetInstanceId() != context.snapshot.instanceId ||
        hostile->GetCreatureType() != CREATURE_TYPE_HUMANOID ||
        !me->CanAttack(hostile) || !me->IsWithinLOSInMap(hostile) ||
        IsLiveCrowdControlProtected(hostile) ||
        !spell || spell->Id != 118u || !me->HasSpell(spellId) ||
        !SpellMgr::IsSpellValid(spell, me, false) ||
        spell->ScriptId != 0 || spell->speed != 0.0f ||
        spell->IsAreaOfEffectSpell() || spell->CanTriggerWeaponProcs() ||
        spell->HasDirectThreatIncreaseEffect() ||
        spell->EquippedItemClass != -1 ||
        spell->Effect[0] != SPELL_EFFECT_APPLY_AURA ||
        spell->EffectApplyAuraName[0] != SPELL_AURA_MOD_CONFUSE ||
        spell->Effect[1] != SPELL_EFFECT_APPLY_AURA ||
        spell->EffectApplyAuraName[1] != SPELL_AURA_TRANSFORM ||
        spell->Effect[2] != SPELL_EFFECT_DISPEL_MECHANIC ||
        spell->EffectImplicitTargetA[0] != TARGET_UNIT_ENEMY ||
        spell->EffectImplicitTargetA[1] != TARGET_UNIT_ENEMY ||
        spell->EffectImplicitTargetA[2] != TARGET_UNIT_ENEMY ||
        spell->EffectImplicitTargetB[0] != 0 ||
        spell->EffectImplicitTargetB[1] != 0 ||
        spell->EffectImplicitTargetB[2] != 0 ||
        spell->EffectRadiusIndex[0] != 0 ||
        spell->EffectRadiusIndex[1] != 0 ||
        spell->EffectRadiusIndex[2] != 0 ||
        spell->EffectChainTarget[0] > 1 ||
        spell->EffectChainTarget[1] > 1 ||
        spell->EffectChainTarget[2] > 1 ||
        spell->EffectTriggerSpell[0] != 0 ||
        spell->EffectTriggerSpell[1] != 0 ||
        spell->EffectTriggerSpell[2] != 0 ||
        (spell->Mechanic && hostile->IsImmuneToMechanic(
            static_cast<Mechanics>(spell->Mechanic))) ||
        !spell->IsTargetInRange(me, hostile) ||
        !me->IsSpellReady(spell) || me->HasGCD(spell) ||
        !CanTryToCastSpell(hostile, spell))
        return false;

    // Keep the exact vanilla Polymorph profile fail-closed before the normal
    // Core cast starts; all three effects must remain single-target and reagent-free.
    for (uint8 index = 0; index < MAX_SPELL_REAGENTS; ++index)
        if (spell->Reagent[index] || spell->ReagentCount[index])
            return false;

    return true;
}

bool PartyBotAI::StartCrowdControl(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId,
    PartyBotEngine::ActionId actionId)
{
    using namespace PartyBotEngine;
    if (!actionId || m_activeEngineActionId != actionId ||
        m_activeEngineActionTargetGuid != targetGuid ||
        m_activeEngineActionSpellId != spellId ||
        m_pendingCrowdControlActionId ||
        !CanCastCrowdControl(context, targetGuid, spellId))
        return false;

    Unit* const targetUnit = me->GetMap()->GetUnit(ObjectGuid(targetGuid));
    Creature* const hostile = targetUnit ? targetUnit->ToCreature() : nullptr;
    SpellEntry const* const spell = sSpellMgr.GetSpellEntry(spellId);
    if (!hostile || !spell)
        return false;

    Guid const ownerGuid = me->GetObjectGuid().GetRawValue();
    std::uint32_t const nowMs = WorldTimer::getMSTime();
    Reservation reservation;
    reservation.type = ReservationType::CrowdControl;
    reservation.targetGuid = targetGuid;
    reservation.ownerGuid = ownerGuid;
    reservation.expiresAtMs = nowMs + 15000u;
    reservation.spellId = spellId;
    reservation.actionId = actionId;
    if (!context.coordinator.TryReserve(reservation, nowMs))
        return false;

    m_pendingCrowdControlActionId = actionId;
    m_pendingCrowdControlTargetGuid = targetGuid;
    m_pendingCrowdControlEncounterId = context.coordinator.GetEncounterId();
    m_pendingCrowdControlSpellId = spellId;
    m_pendingCrowdControlGroupId = context.snapshot.groupId;
    m_pendingCrowdControlMapId = context.snapshot.mapId;
    m_pendingCrowdControlInstanceId = context.snapshot.instanceId;
    m_pendingCrowdControlSpellBound = false;

    me->SetFacingToObject(hostile);
    me->SetTargetGuid(hostile->GetObjectGuid());
    SpellCastResult const castResult = DoCastSpell(hostile, spell);
    if (castResult != SPELL_CAST_OK)
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotCrowdControl] Core DoCastSpell rejected: spell=%u result=%u actionId=%llu target=%llu spellReady=%u gcd=%u currentGeneric=%u pendingAction=%llu spellBound=%u.",
            spellId, static_cast<uint32>(castResult),
            static_cast<unsigned long long>(actionId),
            static_cast<unsigned long long>(targetGuid),
            me->IsSpellReady(spell) ? 1u : 0u,
            me->HasGCD(spell) ? 1u : 0u,
            me->GetCurrentSpell(CURRENT_GENERIC_SPELL) ? 1u : 0u,
            static_cast<unsigned long long>(m_pendingCrowdControlActionId),
            m_pendingCrowdControlSpellBound ? 1u : 0u);
        context.coordinator.ReleaseReservation(
            ReservationType::CrowdControl, targetGuid, ownerGuid,
            actionId, spellId);
        ClearPendingCrowdControlAction();
        return false;
    }

    context.coordinator.InvalidateSnapshot();
    m_partyBotEngine.InvalidateDecisionState();
    return true;
}

bool PartyBotAI::CanCastWarriorTaunt(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const
{
    return GetWarriorTauntPreflightRejectionReason(context, targetGuid, spellId) == nullptr;
}

char const* PartyBotAI::GetWarriorTauntPreflightRejectionReason(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const
{
    using namespace PartyBotEngine;
    if (!me || !me->IsInWorld() || !me->IsAlive() ||
        me->GetClass() != CLASS_WARRIOR || GetRole() != ROLE_TANK ||
        spellId != WarriorTauntSpellId || !targetGuid || !me->GetMap())
        return "warrior_taunt_actor_state_invalid";

    Map* const map = me->GetMap();
    if (context.bot.guid != me->GetObjectGuid().GetRawValue() ||
        context.bot.classId != CLASS_WARRIOR ||
        (context.bot.roleId != static_cast<std::uint8_t>(PartyRole::Tank) &&
         context.bot.roleId != static_cast<std::uint8_t>(PartyRole::MainTank)) ||
        !context.bot.isPlayerBot || !context.bot.online || !context.bot.alive ||
        context.snapshot.mapId != me->GetMapId() ||
        context.snapshot.instanceId != me->GetInstanceId() ||
        context.snapshot.mapId != map->GetId() ||
        context.snapshot.instanceId != map->GetInstanceId() ||
        !context.snapshot.groupId || !context.snapshot.hostilesComplete)
        return "warrior_taunt_snapshot_context_invalid";

    if (context.bot.currentSpellId)
        return "warrior_taunt_actor_busy";

    TankTauntSpellSnapshot const* selectedSnapshot = nullptr;
    for (TankTauntSpellSnapshot const& spellSnapshot : context.bot.tankTauntSpells)
    {
        if (spellSnapshot.spellId != spellId)
            continue;
        if (selectedSnapshot)
            return "warrior_taunt_spell_snapshot_ambiguous";
        selectedSnapshot = &spellSnapshot;
    }
    if (!selectedSnapshot)
        return "warrior_taunt_spell_snapshot_missing";
    if (!selectedSnapshot->supportedSingleTargetTaunt)
        return "warrior_taunt_spell_shape_unsupported";
    if (!selectedSnapshot->ready)
        return "warrior_taunt_spell_not_ready";
    if (selectedSnapshot->hasGlobalCooldown)
        return "warrior_taunt_gcd_active";
    if (selectedSnapshot->powerType != context.bot.powerType)
        return "warrior_taunt_power_type_mismatch";
    if (selectedSnapshot->powerCost > context.bot.power)
        return "warrior_taunt_insufficient_resource";

    Group* const group = me->GetGroup();
    Unit* const hostile = map->GetUnit(ObjectGuid(targetGuid));
    Creature* const creature = hostile ? hostile->ToCreature() : nullptr;
    HostileSnapshot const* hostileSnapshot = nullptr;
    for (HostileSnapshot const& candidate : context.snapshot.hostiles)
    {
        if (candidate.guid != targetGuid)
            continue;
        if (hostileSnapshot)
            return "warrior_taunt_hostile_snapshot_ambiguous";
        hostileSnapshot = &candidate;
    }
    if (!group || group->isBGGroup() ||
        group->GetId() != context.snapshot.groupId ||
        !group->IsMember(me->GetObjectGuid()))
        return "warrior_taunt_group_unavailable";
    if (!creature || hostile != creature || !hostile->IsInWorld() ||
        hostile->GetMap() != map || hostile->GetMapId() != context.snapshot.mapId ||
        hostile->GetInstanceId() != context.snapshot.instanceId ||
        !hostile->IsAlive())
        return "warrior_taunt_target_not_live_on_actor_map";
    if (!me->CanAttack(hostile))
        return "warrior_taunt_target_not_attackable";
    if (!hostileSnapshot || !hostileSnapshot->alive || !hostileSnapshot->victimGuid)
        return "warrior_taunt_hostile_snapshot_unavailable";
    if (hostileSnapshot->crowdControlProtected)
        return "warrior_taunt_target_cc_protected";

    if (IsLiveCrowdControlProtected(hostile))
        return "warrior_taunt_target_live_cc_protected";

    Unit* const currentVictim = hostile->GetVictim();
    Player* const victim = currentVictim ? currentVictim->ToPlayer() : nullptr;
    if (!victim || currentVictim->GetObjectGuid().GetRawValue() !=
            hostileSnapshot->victimGuid ||
        victim == me || !victim->IsInWorld() || !victim->IsAlive() ||
        victim->GetMap() != map || victim->GetMapId() != context.snapshot.mapId ||
        victim->GetInstanceId() != context.snapshot.instanceId ||
        victim->GetGroup() != group || !group->IsMember(victim->GetObjectGuid()))
        return "warrior_taunt_victim_not_current_group_member";
    if (group->GetMainTankGuid() == victim->GetObjectGuid())
        return "warrior_taunt_victim_is_main_tank";

    PartyMemberSnapshot const* victimSnapshot = nullptr;
    for (PartyMemberSnapshot const& member : context.snapshot.members)
    {
        if (member.guid != hostileSnapshot->victimGuid)
            continue;
        if (victimSnapshot)
            return "warrior_taunt_victim_snapshot_ambiguous";
        victimSnapshot = &member;
    }
    if (!victimSnapshot || !victimSnapshot->online || !victimSnapshot->alive ||
        victimSnapshot->mapId != context.snapshot.mapId ||
        victimSnapshot->instanceId != context.snapshot.instanceId)
        return "warrior_taunt_victim_snapshot_unavailable";
    if (victimSnapshot->isMainTank ||
        victimSnapshot->roleId == static_cast<std::uint8_t>(PartyRole::Tank) ||
        victimSnapshot->roleId == static_cast<std::uint8_t>(PartyRole::MainTank))
        return "warrior_taunt_victim_is_tank";

    CombatBotBaseAI* const victimAI =
        dynamic_cast<CombatBotBaseAI*>(victim->AI());
    if (victimAI && victimAI->GetRole() == ROLE_TANK)
        return "warrior_taunt_victim_ai_is_tank";

    SpellEntry const* const spell = sSpellMgr.GetSpellEntry(spellId);
    if (!spell || std::find(m_spellListTaunt.begin(), m_spellListTaunt.end(), spell) ==
            m_spellListTaunt.end())
        return "warrior_taunt_not_in_spellbook";
    if (!spell->IsTargetInRange(me, hostile))
        return "warrior_taunt_out_of_range";
    if (!me->IsWithinLOSInMap(hostile))
        return "warrior_taunt_line_of_sight_blocked";
    if (!CanTryToCastSpell(hostile, spell))
        return "warrior_taunt_core_cast_not_ready";

    return nullptr;
}

bool PartyBotAI::StartWarriorTaunt(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId)
{
    if (!CanCastWarriorTaunt(context, targetGuid, spellId))
        return false;

    Unit* const hostile = me->GetMap()->GetUnit(ObjectGuid(targetGuid));
    SpellEntry const* const spell = sSpellMgr.GetSpellEntry(spellId);
    if (!hostile || !spell || DoCastSpell(hostile, spell) != SPELL_CAST_OK)
        return false;

    context.coordinator.InvalidateSnapshot();
    return true;
}

char const* PartyBotAI::GetWarriorLastStandPreflightRejectionReason(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const
{
    using namespace PartyBotEngine;
    if (!me || !me->IsInWorld() || !me->IsAlive() ||
        me->GetClass() != CLASS_WARRIOR || GetRole() != ROLE_TANK ||
        spellId != WarriorLastStandSpellId || !targetGuid ||
        targetGuid != me->GetObjectGuid().GetRawValue() || !me->GetMap())
        return "warrior_last_stand_actor_state_invalid";

    Map* const map = me->GetMap();
    if (context.bot.guid != me->GetObjectGuid().GetRawValue() ||
        context.bot.classId != CLASS_WARRIOR ||
        (context.bot.roleId != static_cast<std::uint8_t>(PartyRole::Tank) &&
         context.bot.roleId != static_cast<std::uint8_t>(PartyRole::MainTank)) ||
        !context.bot.isPlayerBot || !context.bot.online || !context.bot.alive ||
        context.snapshot.mapId != me->GetMapId() ||
        context.snapshot.instanceId != me->GetInstanceId() ||
        context.snapshot.mapId != map->GetId() ||
        context.snapshot.instanceId != map->GetInstanceId() ||
        !context.snapshot.groupId ||
        !IsWarriorLastStandSnapshotEligible(
            context.snapshot, context.bot, spellId))
        return "warrior_last_stand_snapshot_context_invalid";

    if (!me->IsInCombat() || !context.bot.inCombat)
        return "warrior_last_stand_not_in_combat";
    if (context.bot.currentSpellId)
        return "warrior_last_stand_actor_busy";

    Group* const group = me->GetGroup();
    if (!group || group->isBGGroup() ||
        group->GetId() != context.snapshot.groupId ||
        !group->IsMember(me->GetObjectGuid()))
        return "warrior_last_stand_group_unavailable";

    if (!me->GetMaxHealth() ||
        static_cast<std::uint64_t>(me->GetHealth()) * 5u >= me->GetMaxHealth())
        return "warrior_last_stand_live_health_above_threshold";

    SpellEntry const* const spell = m_spells.warrior.pLastStand;
    if (!spell || spell->Id != spellId)
        return "warrior_last_stand_not_in_spellbook";
    SpellEntry const* const healthAuraSpell =
        sSpellMgr.GetSpellEntry(WarriorLastStandHealthAuraSpellId);
    if (!IsSupportedWarriorLastStandProfile(spell, healthAuraSpell))
        return "warrior_last_stand_spell_shape_unsupported";
    if (me->HasAura(WarriorLastStandHealthAuraSpellId))
        return "warrior_last_stand_aura_already_active";
    if (!me->IsSpellReady(spell))
        return "warrior_last_stand_spell_not_ready";
    if (me->HasGCD(spell))
        return "warrior_last_stand_gcd_active";
    if (!CanTryToCastSpell(me, spell))
        return "warrior_last_stand_core_cast_not_ready";

    return nullptr;
}

bool PartyBotAI::StartWarriorLastStand(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid targetGuid, std::uint32_t spellId)
{
    if (GetWarriorLastStandPreflightRejectionReason(
            context, targetGuid, spellId))
        return false;

    SpellEntry const* const spell = m_spells.warrior.pLastStand;
    if (!spell || DoCastSpell(me, spell) != SPELL_CAST_OK)
        return false;

    context.coordinator.InvalidateSnapshot();
    return true;
}

char const* PartyBotAI::GetWarriorShieldBlockPreflightRejectionReason(
    PartyBotEngine::CoreCommandContext const& context, PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const
{
    using namespace PartyBotEngine;
    if (!me || !me->IsInWorld() || !me->IsAlive() || me->GetClass() != CLASS_WARRIOR ||
        GetRole() != ROLE_TANK || spellId != WarriorShieldBlockSpellId || !targetGuid ||
        targetGuid != me->GetObjectGuid().GetRawValue() || !me->GetMap())
        return "warrior_shield_block_actor_state_invalid";
    Map* const map = me->GetMap();
    if (context.bot.guid != me->GetObjectGuid().GetRawValue() || context.bot.classId != CLASS_WARRIOR ||
        (context.bot.roleId != static_cast<std::uint8_t>(PartyRole::Tank) &&
         context.bot.roleId != static_cast<std::uint8_t>(PartyRole::MainTank)) ||
        !context.bot.isPlayerBot || !context.bot.online || !context.bot.alive ||
        context.snapshot.mapId != me->GetMapId() || context.snapshot.instanceId != me->GetInstanceId() ||
        context.snapshot.mapId != map->GetId() || context.snapshot.instanceId != map->GetInstanceId() ||
        !context.snapshot.groupId || !IsWarriorShieldBlockSnapshotEligible(context.snapshot, context.bot, spellId))
        return "warrior_shield_block_snapshot_context_invalid";
    if (!me->IsInCombat() || !context.bot.inCombat) return "warrior_shield_block_not_in_combat";
    if (context.bot.currentSpellId) return "warrior_shield_block_actor_busy";
    Group* const group = me->GetGroup();
    if (!group || group->isBGGroup() || group->GetId() != context.snapshot.groupId ||
        !group->IsMember(me->GetObjectGuid())) return "warrior_shield_block_group_unavailable";
    if (me->GetShapeshiftForm() != FORM_DEFENSIVESTANCE) return "warrior_shield_block_not_in_defensive_stance";
    if (!IsWearingShield(me)) return "warrior_shield_block_shield_not_equipped";
    SpellEntry const* const spell = m_spells.warrior.pShieldBlock;
    if (!spell || spell->Id != spellId) return "warrior_shield_block_not_in_spellbook";
    if (!IsSupportedWarriorShieldBlockProfile(spell)) return "warrior_shield_block_spell_shape_unsupported";
    if (me->HasAura(WarriorShieldBlockSpellId)) return "warrior_shield_block_aura_already_active";
    if (!me->IsSpellReady(spell)) return "warrior_shield_block_spell_not_ready";
    if (me->HasGCD(spell)) return "warrior_shield_block_gcd_active";
    if (!CanTryToCastSpell(me, spell)) return "warrior_shield_block_core_cast_not_ready";
    return nullptr;
}
bool PartyBotAI::StartWarriorShieldBlock(
    PartyBotEngine::CoreCommandContext const& context, PartyBotEngine::Guid targetGuid, std::uint32_t spellId)
{
    if (GetWarriorShieldBlockPreflightRejectionReason(context, targetGuid, spellId)) return false;
    SpellEntry const* const spell = m_spells.warrior.pShieldBlock;
    if (!spell || DoCastSpell(me, spell) != SPELL_CAST_OK) return false;
    context.coordinator.InvalidateSnapshot();
    return true;
}

char const* PartyBotAI::GetWarriorShieldWallPreflightRejectionReason(
    PartyBotEngine::CoreCommandContext const& context, PartyBotEngine::Guid targetGuid,
    std::uint32_t spellId) const
{
    using namespace PartyBotEngine;
    if (!me || !me->IsInWorld() || !me->IsAlive() || me->GetClass() != CLASS_WARRIOR ||
        GetRole() != ROLE_TANK || spellId != WarriorShieldWallSpellId || !targetGuid ||
        targetGuid != me->GetObjectGuid().GetRawValue() || !me->GetMap())
        return "warrior_shield_wall_actor_state_invalid";
    Map* const map = me->GetMap();
    if (context.bot.guid != me->GetObjectGuid().GetRawValue() ||
        context.bot.classId != CLASS_WARRIOR ||
        (context.bot.roleId != static_cast<std::uint8_t>(PartyRole::Tank) &&
         context.bot.roleId != static_cast<std::uint8_t>(PartyRole::MainTank)) ||
        !context.bot.isPlayerBot || !context.bot.online || !context.bot.alive ||
        context.snapshot.mapId != me->GetMapId() ||
        context.snapshot.instanceId != me->GetInstanceId() ||
        context.snapshot.mapId != map->GetId() ||
        context.snapshot.instanceId != map->GetInstanceId() ||
        !IsWarriorShieldWallSnapshotEligible(context.snapshot, context.bot, spellId))
        return "warrior_shield_wall_snapshot_context_invalid";
    if (!me->IsInCombat() || !context.bot.inCombat)
        return "warrior_shield_wall_not_in_combat";
    if (me->GetHealthPercent() >= 40.0f ||
        context.bot.currentSpellId || me->GetAttackers().empty())
        return "warrior_shield_wall_no_critical_incoming_pressure";
    Group* const group = me->GetGroup();
    if (!group || group->isBGGroup() || group->GetId() != context.snapshot.groupId ||
        !group->IsMember(me->GetObjectGuid()))
        return "warrior_shield_wall_group_unavailable";
    if (me->GetShapeshiftForm() != FORM_DEFENSIVESTANCE)
        return "warrior_shield_wall_not_in_defensive_stance";
    if (!IsWearingShield(me))
        return "warrior_shield_wall_shield_not_equipped";
    SpellEntry const* const spell = m_spells.warrior.pShieldWall;
    if (!spell || spell->Id != spellId)
        return "warrior_shield_wall_not_in_spellbook";
    if (!IsSupportedWarriorShieldWallProfile(spell))
        return "warrior_shield_wall_spell_shape_unsupported";
    if (me->HasAura(WarriorShieldWallSpellId))
        return "warrior_shield_wall_aura_already_active";
    if (!me->IsSpellReady(spell))
        return "warrior_shield_wall_spell_not_ready";
    if (me->HasGCD(spell))
        return "warrior_shield_wall_gcd_active";
    if (!CanTryToCastSpell(me, spell))
        return "warrior_shield_wall_core_cast_not_ready";
    return nullptr;
}

bool PartyBotAI::StartWarriorShieldWall(
    PartyBotEngine::CoreCommandContext const& context, PartyBotEngine::Guid targetGuid,
    std::uint32_t spellId)
{
    if (GetWarriorShieldWallPreflightRejectionReason(context, targetGuid, spellId))
        return false;
    SpellEntry const* const spell = m_spells.warrior.pShieldWall;
    if (!spell || DoCastSpell(me, spell) != SPELL_CAST_OK)
        return false;
    context.coordinator.InvalidateSnapshot();
    return true;
}

bool PartyBotAI::CopySpellActionCorrelation(
    CoreRuntime::SpellRuntimeId spellRuntimeId,
    PartyBotEngine::Guid actorGuid,
    PartyBotEngine::SpellActionCorrelation& correlation) const
{
    if (!me || !actorGuid ||
        actorGuid != me->GetObjectGuid().GetRawValue() ||
        !me->IsInWorld())
        return false;

    // Resolve lifetime/map identity only from the current actor binding. The
    // Engine action never reaches into the concrete observer registry.
    Map* const currentMap = me->GetMap();
    if (!currentMap)
        return false;

    return PartyBotEngine::CopyPartyBotSpellActionCorrelation(
        spellRuntimeId, actorGuid, currentMap->GetId(),
        currentMap->GetInstanceId(), currentMap->GetLifetimeGeneration(),
        correlation);
}

PartyBotEngine::CoreCommandResult PartyBotAI::InspectCancelOwnCast(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    std::uint32_t spellId,
    PartyBotEngine::CoreCommandCastIdentity const& castIdentity) const
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    using PartyBotEngine::SpellActionCorrelation;
    using PartyBotEngine::IsCancellableSpellSnapshotState;
    using PartyBotEngine::IsSupportedSpellSnapshotSlot;
    auto reject = [](ActionResult result, char const* reason)
    {
        CoreCommandResult value;
        value.result = result;
        value.reason = reason;
        return value;
    };

    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    if (!actor || !map || !actorIdentity.online || !actorIdentity.alive ||
        !actorIdentity.guid ||
        actorIdentity.guid != actor->GetObjectGuid().GetRawValue() ||
        !actor->IsInWorld() || !actor->IsAlive() ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actorIdentity.mapId != map->GetId() ||
        actorIdentity.instanceId != map->GetInstanceId() ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId)
        return reject(ActionResult::Impossible,
                      "cancel_own_cast_live_actor_or_snapshot_invalid");

    if (!spellId || spellId != castIdentity.spellId ||
        !castIdentity.engineAction ||
        !castIdentity.actionId ||
        !IsSupportedSpellSnapshotSlot(castIdentity.spellType))
        return reject(ActionResult::Impossible,
                      "cancel_own_cast_missing_engine_owned_spell_snapshot");

    CurrentSpellTypes const spellType =
        static_cast<CurrentSpellTypes>(castIdentity.spellType);
    Spell* const spell = actor->GetCurrentSpell(spellType);
    if (!spell || !spell->m_spellInfo ||
        spell->GetCaster() != actor || spell->m_spellInfo->Id != spellId)
        return reject(ActionResult::Impossible,
                      "cancel_own_cast_live_spell_identity_mismatch");

    if (spell->getState() != castIdentity.spellState)
        return reject(ActionResult::Impossible,
                      "cancel_own_cast_live_spell_state_changed");

    SpellActionCorrelation correlation;
    CoreRuntime::SpellRuntimeId const runtimeId =
        spell->GetRuntimeIdentityGeneration();
    if (!IsCancellableSpellSnapshotState(castIdentity.spellState) ||
        !runtimeId ||
        !CopySpellActionCorrelation(
            runtimeId, actorIdentity.guid, correlation) ||
        !correlation.engineAction ||
        correlation.actorGuid != actorIdentity.guid ||
        correlation.actionId != castIdentity.actionId ||
        correlation.encounterId != castIdentity.encounterId ||
        correlation.targetGuid != castIdentity.traceTargetGuid ||
        correlation.spellId != spell->m_spellInfo->Id ||
        correlation.mapId != map->GetId() ||
        correlation.instanceId != map->GetInstanceId() ||
        correlation.mapLifetimeGeneration != map->GetLifetimeGeneration() ||
        spell->m_targets.getUnitTargetGuid().GetRawValue() !=
            castIdentity.spellTargetGuid)
        return reject(ActionResult::Impossible,
                      "cancel_own_cast_live_spell_identity_mismatch");

    return reject(ActionResult::Success,
                  "cancel_own_cast_live_spell_identity_verified");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartCancelOwnCast(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    std::uint32_t spellId,
    PartyBotEngine::CoreCommandCastIdentity const& castIdentity)
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    using PartyBotEngine::SpellActionCorrelation;

    CoreCommandResult const preflight = InspectCancelOwnCast(actorIdentity, spellId, castIdentity);
    if (preflight.result != ActionResult::Success)
        return preflight;

    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    if (!actor || !map || !actorIdentity.online || !actorIdentity.alive ||
        !actorIdentity.guid || actor->GetMap() != map ||
        actor->GetObjectGuid().GetRawValue() != actorIdentity.guid ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        map->GetId() != actorIdentity.mapId ||
        map->GetInstanceId() != actorIdentity.instanceId ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId)
    {
        CoreCommandResult failed;
        failed.result = ActionResult::Impossible;
        failed.reason = "cancel_own_cast_live_context_lost_before_command";
        return failed;
    }

    CurrentSpellTypes const spellType =
        static_cast<CurrentSpellTypes>(castIdentity.spellType);
    Spell* const current = actor->GetCurrentSpell(spellType);
    if (!current || !current->m_spellInfo ||
        current->m_spellInfo->Id != spellId ||
        current->getState() != castIdentity.spellState)
    {
        CoreCommandResult failed;
        failed.result = ActionResult::Impossible;
        failed.reason = "cancel_own_cast_live_spell_identity_mismatch";
        return failed;
    }

    SpellActionCorrelation beforeCorrelation;
    if (!CopySpellActionCorrelation(
            current->GetRuntimeIdentityGeneration(),
            actorIdentity.guid, beforeCorrelation) ||
        !beforeCorrelation.engineAction ||
        beforeCorrelation.actionId != castIdentity.actionId ||
        beforeCorrelation.encounterId != castIdentity.encounterId ||
        beforeCorrelation.targetGuid != castIdentity.traceTargetGuid ||
        beforeCorrelation.spellId != spellId)
    {
        CoreCommandResult failed;
        failed.result = ActionResult::Impossible;
        failed.reason = "cancel_own_cast_live_spell_identity_mismatch";
        return failed;
    }

    PartyBotEngine::ActionId const expectedActionId = castIdentity.actionId;
    // Use Core's canonical interruption path. It owns Spell slot references,
    // delayed-event cleanup and re-entrant cancellation behavior.
    actor->InterruptSpell(spellType, true);

    // A re-entrant replacement is safe: only the captured Engine action ID
    // counts as the original. Never retain the Spell pointer across InterruptSpell.
    Spell* const remaining = actor->GetCurrentSpell(spellType);
    SpellActionCorrelation remainingCorrelation;
    bool const originalStillCurrent = remaining && remaining->m_spellInfo &&
        CopySpellActionCorrelation(
            remaining->GetRuntimeIdentityGeneration(),
            actor->GetObjectGuid().GetRawValue(), remainingCorrelation) &&
        remainingCorrelation.engineAction &&
        remainingCorrelation.actionId == expectedActionId;

    CoreCommandResult result;
    result.result = originalStillCurrent
        ? ActionResult::Failed : ActionResult::Success;
    result.reason = originalStillCurrent
        ? "cancel_own_cast_core_left_original_spell_current"
        : "cancel_own_cast_core_interrupted_exact_spell";
    return result;
}

PartyBotEngine::CoreCommandResult PartyBotAI::InspectAutoResurrectSelf(
    PartyBotEngine::CoreCommandContext const& context) const
{
    using namespace PartyBotEngine;
    using namespace PartyBotEngine::GroupRaid;
    auto reject = [](ActionResult result, char const* reason) {
        CoreCommandResult value;
        value.result = result;
        value.reason = reason;
        return value;
    };
    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    if (!actor || !map || !context.bot.online || context.bot.alive ||
        !context.bot.guid || context.bot.guid != actor->GetObjectGuid().GetRawValue() ||
        !actor->IsInWorld() || actor->IsAlive() || actor->InBattleGround() ||
        context.bot.mapId != context.snapshot.mapId ||
        context.bot.instanceId != context.snapshot.instanceId ||
        context.snapshot.mapId != map->GetId() ||
        context.snapshot.instanceId != map->GetInstanceId() ||
        actor->GetMapId() != context.snapshot.mapId ||
        actor->GetInstanceId() != context.snapshot.instanceId ||
        !context.snapshot.groupIdentity.IsValid() ||
        context.snapshot.groupIdentity.coreGroupId != context.snapshot.groupId)
        return reject(ActionResult::Impossible,
                      "auto_resurrect_self_live_actor_or_snapshot_invalid");

    DeathState const deathState = actor->GetDeathState();
    bool const snapshotMatches =
        (deathState == CORPSE &&
            context.bot.deathState == PartyMemberDeathState::Corpse) ||
        (deathState == DEAD &&
            context.bot.deathState == PartyMemberDeathState::ReleasedGhost);
    if (!snapshotMatches)
        return reject(ActionResult::Impossible,
                      "auto_resurrect_self_death_state_snapshot_stale");

    Group* const group = actor->GetGroup();
    if (!group || group->isBGGroup() ||
        group->GetId() != context.snapshot.groupId ||
        group->GetLifetimeGeneration() != context.snapshot.groupIdentity.generation ||
        !group->IsMember(actor->GetObjectGuid()))
        return reject(ActionResult::Impossible,
                      "auto_resurrect_self_live_group_identity_invalid");

    // Released ghosts retain the established DEAD fast path. Corpses require
    // the same complete Group/Raid observation used by Engine policy; this Map
    // thread never traverses other Maps' live Group members.
    if (deathState == CORPSE) {
        if (!context.snapshot.hasCompleteGroupRoster ||
            !context.snapshot.hasGroupRaidObservation ||
            context.snapshot.groupRoster.group != context.snapshot.groupIdentity ||
            !context.snapshot.groupRoster.membership.IsValid())
            return reject(ActionResult::Impossible,
                          "auto_resurrect_self_group_observation_missing");

        GroupRosterCursor currentRoster;
        if (!GroupRosterRegistry::Instance().CopyCurrentComplete(
                context.snapshot.groupIdentity, currentRoster) ||
            currentRoster.membership != context.snapshot.groupRoster.membership ||
            !SameGroupRosterIdentitySet(
                currentRoster.members, context.snapshot.groupRoster.members))
            return reject(ActionResult::Impossible,
                          "auto_resurrect_self_group_roster_changed");

        GroupRaidObservation currentObservation;
        if (!GroupRaidObservationRegistry::Instance().CopyCurrent(
                context.snapshot.groupIdentity, currentRoster.membership,
                context.nowMs, 5000u, currentObservation) ||
            currentObservation.epoch != context.snapshot.groupRaidObservation.epoch)
            return reject(ActionResult::Impossible,
                          "auto_resurrect_self_group_observation_stale");

        PartySnapshot currentSnapshot = context.snapshot;
        currentSnapshot.groupRoster = currentRoster;
        currentSnapshot.groupRaidObservation = currentObservation;
        currentSnapshot.hasCompleteGroupRoster = true;
        currentSnapshot.hasGroupRaidObservation = true;
        if (!ShouldAutoResurrectSelf(currentSnapshot, context.bot))
            return reject(ActionResult::Impossible,
                          "auto_resurrect_self_group_policy_no_longer_satisfied");
    }
    return reject(ActionResult::Success, "auto_resurrect_self_live_preflight_passed");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartAutoResurrectSelf(
    PartyBotEngine::CoreCommandContext const& context)
{
    using namespace PartyBotEngine;
    CoreCommandResult const preflight = InspectAutoResurrectSelf(context);
    if (preflight.result != ActionResult::Success)
        return preflight;
    Player* const actor = me;
    if (!actor || !actor->IsInWorld() || actor->IsAlive() ||
        actor->GetObjectGuid().GetRawValue() != context.bot.guid) {
        CoreCommandResult failed;
        failed.result = ActionResult::Impossible;
        failed.reason = "auto_resurrect_self_local_actor_lost_before_command";
        return failed;
    }
    actor->ResurrectPlayer(0.5f);
    actor->SpawnCorpseBones();
    actor->CastSpell(actor, 2479, true);
    CoreCommandResult result;
    bool const resurrected = actor->IsAlive() && actor->GetDeathState() == ALIVE;
    result.result = resurrected ? ActionResult::Success : ActionResult::Failed;
    result.reason = resurrected
        ? "auto_resurrect_self_core_resurrection_completed"
        : "auto_resurrect_self_core_resurrection_failed";
    return result;
}

PartyBotEngine::CoreCommandResult PartyBotAI::InspectFaceTarget(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid targetGuid) const
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    auto reject = [](ActionResult result, char const* reason)
    {
        CoreCommandResult value;
        value.result = result;
        value.reason = reason;
        return value;
    };

    Player* const actor = me;
    if (!actor || !actor->IsInWorld() || !actor->IsAlive() ||
        !actorIdentity.online || !actorIdentity.alive || !actorIdentity.guid ||
        actorIdentity.guid != actor->GetObjectGuid().GetRawValue() ||
        !targetGuid || targetGuid == actorIdentity.guid)
        return reject(ActionResult::Impossible, "face_target_actor_context_invalid");

    Map* const map = actor->GetMap();
    if (!map || actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actorIdentity.mapId != map->GetId() ||
        actorIdentity.instanceId != map->GetInstanceId() ||
        actor->GetMap() != map ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId)
        return reject(ActionResult::Impossible, "face_target_snapshot_map_context_invalid");

    Unit* const target = map->GetUnit(ObjectGuid(targetGuid));
    if (!target || !target->IsInWorld() || !target->IsAlive() ||
        target->GetObjectGuid().GetRawValue() != targetGuid ||
        target->GetMap() != map || target->GetMapId() != actorIdentity.mapId ||
        target->GetInstanceId() != actorIdentity.instanceId)
        return reject(ActionResult::Impossible, "face_target_live_context_invalid");

    if (actor->GetSelectionGuid().GetRawValue() != targetGuid ||
        actor->GetTargetGuid().GetRawValue() != targetGuid)
        return reject(ActionResult::Impossible, "face_target_live_selection_mismatch");

    if ((target->IsPlayer() && target->ToPlayer()->IsGameMaster()) ||
        (target->ToCreature() && target->ToCreature()->IsInEvadeMode()) ||
        !actor->CanAttack(target))
        return reject(ActionResult::Impossible, "face_target_not_attackable");

    if (!actor->IsStopped())
        return reject(ActionResult::Useless, "face_target_actor_moving");

    if (actor->HasUnitState(
            UNIT_STATE_LOST_CONTROL | UNIT_STATE_CAN_NOT_REACT_OR_LOST_CONTROL))
        return reject(ActionResult::Useless, "face_target_actor_cannot_reorient");

    for (uint32 spellIndex = CURRENT_FIRST_NON_MELEE_SPELL;
         spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
    {
        if (actor->GetCurrentSpell(CurrentSpellTypes(spellIndex)))
            return reject(ActionResult::Useless, "face_target_non_melee_spell_in_progress");
    }

    if (actor->IsFacingTarget(target))
        return reject(ActionResult::Useless, "face_target_live_already_satisfied");

    return reject(ActionResult::Success, "face_target_live_preflight_passed");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartFaceTarget(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid targetGuid)
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    CoreCommandResult const preflight = InspectFaceTarget(actorIdentity, targetGuid);
    if (preflight.result != ActionResult::Success)
        return preflight;

    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    Unit* const target = map ? map->GetUnit(ObjectGuid(targetGuid)) : nullptr;
    if (!actor || !map || !target || !actor->IsInWorld() || !actor->IsAlive() ||
        !actorIdentity.online || !actorIdentity.alive || !actorIdentity.guid ||
        actor->GetObjectGuid().GetRawValue() != actorIdentity.guid ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        map->GetId() != actorIdentity.mapId ||
        map->GetInstanceId() != actorIdentity.instanceId ||
        actor->GetMap() != map || actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        target->GetMap() != map || !target->IsInWorld() || !target->IsAlive() ||
        target->GetMapId() != actorIdentity.mapId ||
        target->GetInstanceId() != actorIdentity.instanceId ||
        target->GetObjectGuid().GetRawValue() != targetGuid ||
        actor->GetSelectionGuid().GetRawValue() != targetGuid ||
        actor->GetTargetGuid().GetRawValue() != targetGuid)
    {
        CoreCommandResult failed;
        failed.result = ActionResult::Failed;
        failed.reason = "face_target_live_context_lost_before_command";
        return failed;
    }

    float const xBefore = actor->GetPositionX();
    float const yBefore = actor->GetPositionY();
    float const zBefore = actor->GetPositionZ();
    ObjectGuid const selectionBefore = actor->GetSelectionGuid();
    ObjectGuid const targetGuidBefore = actor->GetTargetGuid();
    Unit* const victimBefore = actor->GetVictim();
    bool const combatBefore = actor->IsInCombat();
    uint32 const targetHealthBefore = target->GetHealth();

    actor->SetFacingToObject(target);

    bool const positionPreserved =
        std::fabs(actor->GetPositionX() - xBefore) <= 0.001f &&
        std::fabs(actor->GetPositionY() - yBefore) <= 0.001f &&
        std::fabs(actor->GetPositionZ() - zBefore) <= 0.001f;
    bool const targetStatePreserved =
        actor->GetSelectionGuid() == selectionBefore &&
        actor->GetTargetGuid() == targetGuidBefore &&
        actor->GetVictim() == victimBefore &&
        actor->IsInCombat() == combatBefore &&
        target->GetHealth() == targetHealthBefore;

    bool noSpellStarted = true;
    for (uint32 spellIndex = CURRENT_FIRST_NON_MELEE_SPELL;
         spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
    {
        if (actor->GetCurrentSpell(CurrentSpellTypes(spellIndex)))
        {
            noSpellStarted = false;
            break;
        }
    }

    bool const passed = positionPreserved && targetStatePreserved && noSpellStarted;
    CoreCommandResult result;
    result.result = passed ? ActionResult::Success : ActionResult::Failed;
    result.reason = passed
        ? "face_target_facing_request_accepted"
        : "face_target_facing_request_postcondition_failed";
    return result;
}

char const* PartyBotAI::GetSelectHostileTargetPreflightRejectionReason(
    PartyBotEngine::CoreCommandActorIdentity const& actor,
    PartyBotEngine::Guid targetGuid) const
{
    if (!me || !me->IsInWorld() || !me->IsAlive() || !targetGuid ||
        targetGuid == actor.guid || !actor.guid || !actor.online || !actor.alive ||
        actor.guid != me->GetObjectGuid().GetRawValue())
        return "select_hostile_target_actor_context_invalid";

    Map* const map = me->GetMap();
    if (!map || actor.botMapId != actor.mapId ||
        actor.botInstanceId != actor.instanceId ||
        actor.mapId != me->GetMapId() ||
        actor.instanceId != me->GetInstanceId() ||
        actor.mapId != map->GetId() ||
        actor.instanceId != map->GetInstanceId())
        return "select_hostile_target_snapshot_context_invalid";

    Unit* const target = map->GetUnit(ObjectGuid(targetGuid));
    if (!target || !target->IsInWorld() || !target->IsAlive() ||
        target->GetObjectGuid().GetRawValue() != targetGuid ||
        target->GetMap() != map || target->GetMapId() != actor.mapId ||
        target->GetInstanceId() != actor.instanceId)
        return "select_hostile_target_live_target_invalid";

    if ((target->IsPlayer() && target->ToPlayer()->IsGameMaster()) ||
        (target->ToCreature() && target->ToCreature()->IsInEvadeMode()))
        return "select_hostile_target_not_attackable";

    if (target->HasBreakableByDamageCrowdControlAura() ||
        target->HasAuraType(SPELL_AURA_MOD_CONFUSE) ||
        target->HasAuraType(SPELL_AURA_MOD_FEAR) ||
        target->HasAuraType(SPELL_AURA_MOD_STUN) ||
        target->HasAuraType(SPELL_AURA_MOD_ROOT) ||
        target->IsPolymorphed())
        return "select_hostile_target_crowd_control_protected";

    if (!me->CanAttack(target))
        return "select_hostile_target_not_attackable";

    return nullptr;
}

bool PartyBotAI::StartSelectHostileTarget(
    PartyBotEngine::CoreCommandActorIdentity const& actor,
    PartyBotEngine::Guid targetGuid)
{
    if (GetSelectHostileTargetPreflightRejectionReason(actor, targetGuid))
        return false;

    Map* const map = me->GetMap();
    Unit* const target = map
        ? map->GetUnit(ObjectGuid(targetGuid)) : nullptr;
    if (!target || target->GetMap() != map ||
        target->GetObjectGuid().GetRawValue() != targetGuid)
        return false;

    me->SetSelectionGuid(target->GetObjectGuid());
    return me->GetSelectionGuid().GetRawValue() == targetGuid &&
        me->GetTargetGuid().GetRawValue() == targetGuid;
}

PartyBotEngine::CoreCommandResult PartyBotAI::InspectAttackTarget(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    std::uint32_t expectedGroupId,
    PartyBotEngine::Guid targetGuid,
    PartyBotEngine::Guid mainTankAssistGuid) const
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    auto reject = [](ActionResult result, char const* reason)
    { CoreCommandResult value; value.result = result; value.reason = reason; return value; };
    Player* const actor = me;
    if (!actor || !actor->IsInWorld() || !actor->IsAlive() ||
        !actorIdentity.online || !actorIdentity.alive || !actorIdentity.guid ||
        actorIdentity.guid != actor->GetObjectGuid().GetRawValue() ||
        !targetGuid || targetGuid == actorIdentity.guid)
        return reject(ActionResult::Impossible, "attack_target_actor_context_invalid");
    Map* const map = actor->GetMap();
    if (!map || actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        map->GetId() != actorIdentity.mapId ||
        map->GetInstanceId() != actorIdentity.instanceId)
        return reject(ActionResult::Impossible, "attack_target_snapshot_context_invalid");
    ObjectGuid const expectedTarget(targetGuid);
    Unit* const target = map->GetUnit(expectedTarget);
    if (!target || !target->IsInWorld() || !target->IsAlive() ||
        target->GetObjectGuid() != expectedTarget || target->GetMap() != map ||
        target->GetMapId() != actorIdentity.mapId ||
        target->GetInstanceId() != actorIdentity.instanceId)
        return reject(ActionResult::Impossible, "attack_target_live_target_invalid");
    // Engine checked snapshot selection, hostile liveness, CC protection and lease.
    // The owning-Map host independently checks current live selection/target.
    if (actor->GetSelectionGuid() != expectedTarget ||
        actor->GetTargetGuid() != expectedTarget)
        return reject(ActionResult::Impossible, "attack_target_live_selection_mismatch");
    if (mainTankAssistGuid)
    {
        char const* const assistRejection =
            GetDpsMainTankAssistPreflightRejectionReason(
                actorIdentity, expectedGroupId, mainTankAssistGuid, targetGuid);
        if (assistRejection)
            return reject(ActionResult::Impossible, assistRejection);
    }
    if (PartyBotEngine::IsLiveCrowdControlProtected(target))
        return reject(ActionResult::Impossible, "attack_target_crowd_control_protected");
    if ((target->IsPlayer() && target->ToPlayer()->IsGameMaster()) ||
        (target->ToCreature() && target->ToCreature()->IsInEvadeMode()) ||
        !actor->CanAttack(target))
        return reject(ActionResult::Impossible, "attack_target_not_attackable");
    if (actor->HasUnitState(
            UNIT_STATE_LOST_CONTROL | UNIT_STATE_CAN_NOT_REACT_OR_LOST_CONTROL))
        return reject(ActionResult::Useless, "attack_target_actor_cannot_attack");
    if (actor->HasAuraType(SPELL_AURA_MOD_UNATTACKABLE))
        return reject(ActionResult::Useless, "attack_target_actor_unattackable_aura");
    if (actor->IsMounted())
        return reject(ActionResult::Useless, "attack_target_actor_mounted");
    if (actor->GetVictim() == target)
        return reject(ActionResult::Useless, "attack_target_already_current_victim");
    return reject(ActionResult::Success, "attack_target_live_preflight_passed");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartAttackTarget(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    std::uint32_t expectedGroupId,
    PartyBotEngine::Guid targetGuid,
    PartyBotEngine::Guid mainTankAssistGuid)
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    CoreCommandResult const preflight = InspectAttackTarget(
        actorIdentity, expectedGroupId, targetGuid, mainTankAssistGuid);
    if (preflight.result != ActionResult::Success)
        return preflight;
    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    ObjectGuid const expectedTarget(targetGuid);
    Unit* const target = map ? map->GetUnit(expectedTarget) : nullptr;
    if (!actor || !map || !target || !actorIdentity.guid ||
        !actorIdentity.online || !actorIdentity.alive ||
        actor->GetObjectGuid().GetRawValue() != actorIdentity.guid ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        map->GetId() != actorIdentity.mapId ||
        map->GetInstanceId() != actorIdentity.instanceId ||
        actor->GetMap() != map || actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        target->GetMap() != map || target->GetObjectGuid() != expectedTarget ||
        target->GetMapId() != actorIdentity.mapId ||
        target->GetInstanceId() != actorIdentity.instanceId ||
        actor->GetSelectionGuid() != expectedTarget ||
        actor->GetTargetGuid() != expectedTarget)
    {
        CoreCommandResult failed;
        failed.result = ActionResult::Failed;
        failed.reason = "attack_target_live_state_lost_before_command";
        return failed;
    }
    uint32 const targetHealthBefore = target->GetHealth();
    Creature* const targetCreature = target->ToCreature();
    bool const tracksThreat = targetCreature && targetCreature->CanHaveThreatList();
    float const threatBefore = tracksThreat
        ? targetCreature->GetThreatManager().getThreat(actor) : 0.0f;
    bool const accepted = actor->Attack(target, true);
    float const threatAfter = tracksThreat
        ? targetCreature->GetThreatManager().getThreat(actor) : 0.0f;
    bool const noImmediateEffect =
        target->GetHealth() == targetHealthBefore &&
        (!tracksThreat || std::fabs(threatAfter - threatBefore) <= 0.001f);
    bool const selectedTargetPreserved =
        actor->GetSelectionGuid() == expectedTarget &&
        actor->GetTargetGuid() == expectedTarget;
    bool const started = accepted && actor->GetVictim() == target &&
        selectedTargetPreserved && noImmediateEffect;
    CoreCommandResult result;
    result.result = started ? ActionResult::Success : ActionResult::Failed;
    result.reason = started ? "attack_target_auto_attack_request_accepted" :
                              "attack_target_core_attack_postcondition_failed";
    return result;
}

char const* PartyBotAI::GetClearIdleTargetPreflightRejectionReason(
    PartyBotEngine::CoreCommandActorIdentity const& actor,
    PartyBotEngine::Guid expectedSelectionGuid) const
{
    if (!me || !me->IsInWorld() || !me->IsAlive() || !expectedSelectionGuid ||
        !actor.guid || !actor.online || !actor.alive ||
        actor.guid != me->GetObjectGuid().GetRawValue())
        return "clear_idle_target_actor_context_invalid";

    Map* const map = me->GetMap();
    if (!map || actor.botMapId != actor.mapId ||
        actor.botInstanceId != actor.instanceId ||
        actor.mapId != me->GetMapId() ||
        actor.instanceId != me->GetInstanceId() ||
        actor.mapId != map->GetId() ||
        actor.instanceId != map->GetInstanceId())
        return "clear_idle_target_snapshot_context_invalid";

    if (me->GetSelectionGuid().GetRawValue() != expectedSelectionGuid ||
        me->GetTargetGuid().GetRawValue() != expectedSelectionGuid)
        return "clear_idle_target_live_selection_mismatch";

    if (me->IsInCombat() || me->GetVictim() ||
        me->HasUnitState(UNIT_STATE_MELEE_ATTACKING))
        return "clear_idle_target_player_not_idle";

    for (uint32 spellIndex = CURRENT_FIRST_NON_MELEE_SPELL;
         spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
    {
        if (me->GetCurrentSpell(CurrentSpellTypes(spellIndex)))
            return "clear_idle_target_spell_in_progress";
    }

    return nullptr;
}

bool PartyBotAI::StartClearIdleTarget(
    PartyBotEngine::CoreCommandActorIdentity const& actor,
    PartyBotEngine::Guid expectedSelectionGuid)
{
    if (GetClearIdleTargetPreflightRejectionReason(actor, expectedSelectionGuid))
        return false;

    me->SetSelectionGuid(ObjectGuid());
    return me->GetSelectionGuid().IsEmpty() &&
        me->GetTargetGuid().IsEmpty() && me->GetVictim() == nullptr;
}

PartyBotEngine::CoreCommandResult PartyBotAI::InspectClearStaleTarget(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid expectedSelectionGuid,
    PartyBotEngine::Guid expectedVictimGuid,
    bool expectedInCombat) const
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    auto reject = [](ActionResult result, char const* reason)
    {
        CoreCommandResult value;
        value.result = result;
        value.reason = reason;
        return value;
    };

    Player* const actor = me;
    if (!actor || !actor->IsInWorld() || !actor->IsAlive() ||
        !actorIdentity.online || !actorIdentity.alive || !actorIdentity.guid ||
        actorIdentity.guid != actor->GetObjectGuid().GetRawValue() ||
        !expectedSelectionGuid || expectedSelectionGuid == actorIdentity.guid ||
        expectedSelectionGuid == expectedVictimGuid)
        return reject(ActionResult::Impossible,
                      "clear_stale_target_actor_or_selection_mismatch");

    ObjectGuid const expectedSelection(expectedSelectionGuid);
    if (!expectedSelection.IsUnit())
        return reject(ActionResult::Impossible,
                      "clear_stale_target_selection_not_unit");

    Map* const map = actor->GetMap();
    if (!map || actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actorIdentity.mapId != map->GetId() ||
        actorIdentity.instanceId != map->GetInstanceId() ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId)
        return reject(ActionResult::Impossible,
                      "clear_stale_target_snapshot_map_context_invalid");

    if (actor->GetSelectionGuid().GetRawValue() != expectedSelectionGuid ||
        actor->GetTargetGuid().GetRawValue() != expectedSelectionGuid)
        return reject(ActionResult::Impossible,
                      "clear_stale_target_actor_or_selection_mismatch");

    Unit* const liveVictim = actor->GetVictim();
    PartyBotEngine::Guid const liveVictimGuid = liveVictim
        ? liveVictim->GetObjectGuid().GetRawValue() : 0;
    if (liveVictimGuid != expectedVictimGuid ||
        actor->IsInCombat() != expectedInCombat)
        return reject(ActionResult::Impossible,
                      "clear_stale_target_combat_snapshot_mismatch");

    if (liveVictimGuid == expectedSelectionGuid)
        return reject(ActionResult::Useless,
                      "clear_stale_target_is_current_victim");

    if (!actor->IsInCombat() && !liveVictim)
        return reject(ActionResult::Useless,
                      "clear_stale_target_idle_owned_by_clear_idle_action");

    Unit* const selected = map->GetUnit(expectedSelection);
    if (selected && selected->IsInWorld() &&
        selected->GetMap() == map &&
        selected->GetMapId() == actorIdentity.mapId &&
        selected->GetInstanceId() == actorIdentity.instanceId &&
        selected->IsAlive())
        return reject(ActionResult::Useless,
                      "clear_stale_target_selection_still_resolves_live");

    for (uint32 spellIndex = CURRENT_FIRST_NON_MELEE_SPELL;
         spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
    {
        if (actor->GetCurrentSpell(CurrentSpellTypes(spellIndex)))
            return reject(ActionResult::Useless,
                          "clear_stale_target_spell_in_progress");
    }

    return reject(ActionResult::Success,
                  "clear_stale_target_live_preflight_passed");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartClearStaleTarget(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid expectedSelectionGuid,
    PartyBotEngine::Guid expectedVictimGuid,
    bool expectedInCombat)
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    CoreCommandResult const preflight =
        InspectClearStaleTarget(actorIdentity, expectedSelectionGuid,
                             expectedVictimGuid, expectedInCombat);
    if (preflight.result != ActionResult::Success)
        return preflight;

    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    ObjectGuid const expectedSelection(expectedSelectionGuid);
    Unit* const liveVictim = actor ? actor->GetVictim() : nullptr;
    PartyBotEngine::Guid const liveVictimGuid = liveVictim
        ? liveVictim->GetObjectGuid().GetRawValue() : 0;
    if (!actor || !map || !actorIdentity.guid ||
        !actorIdentity.online || !actorIdentity.alive ||
        actor->GetObjectGuid().GetRawValue() != actorIdentity.guid ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        map->GetId() != actorIdentity.mapId ||
        map->GetInstanceId() != actorIdentity.instanceId ||
        actor->GetMap() != map ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        actor->GetSelectionGuid() != expectedSelection ||
        actor->GetTargetGuid() != expectedSelection ||
        liveVictimGuid != expectedVictimGuid ||
        actor->IsInCombat() != expectedInCombat)
    {
        CoreCommandResult failed;
        failed.result = ActionResult::Failed;
        failed.reason = "clear_stale_target_live_context_lost_before_command";
        return failed;
    }

    Unit* const selectedBefore = map->GetUnit(expectedSelection);
    uint32 const selectedHealthBefore = selectedBefore
        ? selectedBefore->GetHealth() : 0;
    Unit* const victimBefore = actor->GetVictim();
    bool const combatBefore = actor->IsInCombat();
    bool const meleeBefore = actor->HasUnitState(UNIT_STATE_MELEE_ATTACKING);
    bool const victimAttackerReferenceBefore = victimBefore &&
        std::find(victimBefore->GetAttackers().begin(),
                  victimBefore->GetAttackers().end(), actor) !=
            victimBefore->GetAttackers().end();
    Creature* const victimCreature = victimBefore
        ? victimBefore->ToCreature() : nullptr;
    bool const tracksThreat =
        victimCreature && victimCreature->CanHaveThreatList();
    float const victimThreatBefore = tracksThreat
        ? victimCreature->GetThreatManager().getThreat(actor) : 0.0f;

    // This is the only mutation: clear the stale selection/target GUIDs.
    // Do not detach melee, stop attacking, clear combat, or touch threat.
    actor->SetSelectionGuid(ObjectGuid());

    Unit* const selectedAfter = map->GetUnit(expectedSelection);
    uint32 const selectedHealthAfter = selectedAfter
        ? selectedAfter->GetHealth() : 0;
    bool const cleared = actor->GetSelectionGuid().IsEmpty() &&
        actor->GetTargetGuid().IsEmpty();
    bool const combatPreserved = actor->GetVictim() == victimBefore &&
        actor->IsInCombat() == combatBefore &&
        actor->HasUnitState(UNIT_STATE_MELEE_ATTACKING) == meleeBefore;
    bool const selectedTargetPreserved =
        selectedAfter == selectedBefore &&
        selectedHealthAfter == selectedHealthBefore;
    bool const victimAttackerReferenceAfter = victimBefore &&
        std::find(victimBefore->GetAttackers().begin(),
                  victimBefore->GetAttackers().end(), actor) !=
            victimBefore->GetAttackers().end();
    float const victimThreatAfter = tracksThreat
        ? victimCreature->GetThreatManager().getThreat(actor) : 0.0f;
    bool const victimThreatPreserved =
        !tracksThreat || std::fabs(victimThreatAfter - victimThreatBefore) <= 0.001f;

    bool const passed = cleared && combatPreserved && selectedTargetPreserved &&
        victimAttackerReferenceAfter == victimAttackerReferenceBefore &&
        victimThreatPreserved;
    CoreCommandResult result;
    result.result = passed ? ActionResult::Success : ActionResult::Failed;
    result.reason = passed
        ? "clear_stale_target_cleared_selection_preserving_combat"
        : "clear_stale_target_postcondition_failed";
    return result;
}

PartyBotEngine::CoreCommandResult PartyBotAI::InspectStopAutoAttack(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid expectedVictimGuid) const
{
    using PartyBotEngine::ActionResult; using PartyBotEngine::CoreCommandResult;
    auto reject=[](ActionResult result,char const* reason){CoreCommandResult value;value.result=result;value.reason=reason;return value;};
    Player* const actor=me;
    if(!actor||!actor->IsInWorld()||!actor->IsAlive()||
        !actorIdentity.online||!actorIdentity.alive||!actorIdentity.guid||
        actorIdentity.guid!=actor->GetObjectGuid().GetRawValue()||
        !expectedVictimGuid||expectedVictimGuid==actorIdentity.guid)
        return reject(ActionResult::Impossible,"stop_auto_attack_actor_or_snapshot_invalid");
    ObjectGuid const expectedVictim(expectedVictimGuid);
    if(!expectedVictim.IsUnit())return reject(ActionResult::Impossible,"stop_auto_attack_snapshot_victim_not_unit");
    Map* const map=actor->GetMap();
    if(!map||actorIdentity.botMapId!=actorIdentity.mapId||
        actorIdentity.botInstanceId!=actorIdentity.instanceId||
        actor->GetMap()!=map||actor->GetMapId()!=actorIdentity.mapId||
        actor->GetInstanceId()!=actorIdentity.instanceId||map->GetId()!=actorIdentity.mapId||
        map->GetInstanceId()!=actorIdentity.instanceId)
        return reject(ActionResult::Impossible,"stop_auto_attack_snapshot_map_context_invalid");
    Unit* const victim=map->GetUnit(expectedVictim);
    if(!victim||!victim->IsInWorld()||victim->GetMap()!=map||victim->GetMapId()!=actorIdentity.mapId||
        victim->GetInstanceId()!=actorIdentity.instanceId||victim->GetObjectGuid()!=expectedVictim||
        actor->GetVictim()!=victim||actor->GetTargetGuid()!=expectedVictim)
        return reject(ActionResult::Impossible,"stop_auto_attack_live_victim_mismatch");
    if(!actor->HasUnitState(UNIT_STATE_MELEE_ATTACKING))
        return reject(ActionResult::Useless,"stop_auto_attack_melee_already_stopped");
    for(uint32 i=CURRENT_FIRST_NON_MELEE_SPELL;i<CURRENT_MAX_SPELL;++i)
        if(actor->GetCurrentSpell(CurrentSpellTypes(i)))
            return reject(ActionResult::Useless,"stop_auto_attack_non_melee_spell_in_progress");
    bool const attackerReferencePresent=
        std::find(victim->GetAttackers().begin(),victim->GetAttackers().end(),actor)!=victim->GetAttackers().end();
    if(!attackerReferencePresent)return reject(ActionResult::Impossible,"stop_auto_attack_attacker_reference_missing");
    return reject(ActionResult::Success,"stop_auto_attack_live_preflight_passed");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartStopAutoAttack(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid expectedVictimGuid)
{
    using PartyBotEngine::ActionResult; using PartyBotEngine::CoreCommandResult;
    CoreCommandResult const preflight=InspectStopAutoAttack(actorIdentity,expectedVictimGuid);
    if(preflight.result!=ActionResult::Success)return preflight;
    ObjectGuid const expectedVictim(expectedVictimGuid);
    Map* const map=me?me->GetMap():nullptr; Unit* const victim=map?map->GetUnit(expectedVictim):nullptr;
    Player* const actor=me;
    if(!actor||!actor->IsInWorld()||!actor->IsAlive()||
        !actorIdentity.online||!actorIdentity.alive||!actorIdentity.guid||
        actor->GetObjectGuid().GetRawValue()!=actorIdentity.guid||
        actorIdentity.botMapId!=actorIdentity.mapId||
        actorIdentity.botInstanceId!=actorIdentity.instanceId||
        !map||map->GetId()!=actorIdentity.mapId||
        map->GetInstanceId()!=actorIdentity.instanceId||
        actor->GetMap()!=map||actor->GetMapId()!=actorIdentity.mapId||
        actor->GetInstanceId()!=actorIdentity.instanceId||
        !victim||!victim->IsInWorld()||victim->GetMap()!=map||
        victim->GetMapId()!=actorIdentity.mapId||
        victim->GetInstanceId()!=actorIdentity.instanceId||
        victim->GetObjectGuid()!=expectedVictim||
        actor->GetVictim()!=victim||actor->GetTargetGuid()!=expectedVictim){
        CoreCommandResult failed;failed.result=ActionResult::Failed;
        failed.reason="stop_auto_attack_live_victim_lost_before_command";return failed;
    }
    ObjectGuid const selectionBefore=actor->GetSelectionGuid();
    bool const combatBefore=actor->IsInCombat(); uint32 const healthBefore=victim->GetHealth();
    Creature* const victimCreature=victim->ToCreature();
    bool const tracksThreat=victimCreature&&victimCreature->CanHaveThreatList();
    float const threatBefore=tracksThreat?victimCreature->GetThreatManager().getThreat(actor):0.0f;
    bool const accepted=actor->AttackStop();
    float const threatAfter=tracksThreat?victimCreature->GetThreatManager().getThreat(actor):0.0f;
    bool const detached=std::find(victim->GetAttackers().begin(),victim->GetAttackers().end(),actor)==victim->GetAttackers().end();
    bool noNonMeleeSpellStarted=true;
    for(uint32 i=CURRENT_FIRST_NON_MELEE_SPELL;i<CURRENT_MAX_SPELL;++i)
        if(actor->GetCurrentSpell(CurrentSpellTypes(i))){noNonMeleeSpellStarted=false;break;}
    bool const noHealthOrThreatMutation=victim->GetHealth()==healthBefore&&
        (!tracksThreat||std::fabs(threatAfter-threatBefore)<=0.001f);
    bool const stopped=accepted&&actor->GetVictim()==nullptr&&actor->GetTargetGuid().IsEmpty()&&
        !actor->HasUnitState(UNIT_STATE_MELEE_ATTACKING)&&actor->GetSelectionGuid()==selectionBefore&&
        actor->IsInCombat()==combatBefore&&detached&&noNonMeleeSpellStarted&&noHealthOrThreatMutation;
    CoreCommandResult result;result.result=stopped?ActionResult::Success:ActionResult::Failed;
    result.reason=stopped?"stop_auto_attack_stopped_expected_victim":"stop_auto_attack_postcondition_failed";
    return result;
}

PartyBotEngine::CoreCommandResult PartyBotAI::InspectStopUnattackableTarget(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid expectedVictimGuid) const
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    auto reject = [](ActionResult result, char const* reason)
    {
        CoreCommandResult value;
        value.result = result;
        value.reason = reason;
        return value;
    };
    Player* const actor = me;
    if (!actor || !actor->IsInWorld() || !actor->IsAlive() ||
        !actorIdentity.online || !actorIdentity.alive || !actorIdentity.guid ||
        actorIdentity.guid != actor->GetObjectGuid().GetRawValue() ||
        !expectedVictimGuid || expectedVictimGuid == actorIdentity.guid)
        return reject(ActionResult::Impossible,
                      "stop_unattackable_target_actor_or_snapshot_invalid");
    ObjectGuid const expectedVictim(expectedVictimGuid);
    if (!expectedVictim.IsUnit())
        return reject(ActionResult::Impossible,
                      "stop_unattackable_target_snapshot_victim_not_unit");
    Map* const map = actor->GetMap();
    if (!map || actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actor->GetMap() != map ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        map->GetId() != actorIdentity.mapId ||
        map->GetInstanceId() != actorIdentity.instanceId)
        return reject(ActionResult::Impossible,
                      "stop_unattackable_target_snapshot_map_context_invalid");
    Unit* const victim = map->GetUnit(expectedVictim);
    if (!victim || !victim->IsInWorld() ||
        victim->GetObjectGuid() != expectedVictim || victim->GetMap() != map ||
        victim->GetMapId() != actorIdentity.mapId ||
        victim->GetInstanceId() != actorIdentity.instanceId ||
        actor->GetVictim() != victim)
        return reject(ActionResult::Impossible,
                      "stop_unattackable_target_live_victim_mismatch");
    bool const liveAttackable = victim->IsAlive() &&
        !(victim->IsPlayer() && victim->ToPlayer()->IsGameMaster()) &&
        !(victim->ToCreature() && victim->ToCreature()->IsInEvadeMode()) &&
        actor->CanAttack(victim);
    if (liveAttackable)
        return reject(ActionResult::Useless,
                      "stop_unattackable_target_live_victim_still_attackable");
    return reject(ActionResult::Success,
                  "stop_unattackable_target_live_preflight_passed");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartStopUnattackableTarget(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid expectedVictimGuid)
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    CoreCommandResult const preflight =
        InspectStopUnattackableTarget(actorIdentity, expectedVictimGuid);
    if (preflight.result != ActionResult::Success)
        return preflight;
    ObjectGuid const expectedVictim(expectedVictimGuid);
    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    Unit* const victim = map ? map->GetUnit(expectedVictim) : nullptr;
    if (!actor || !map || !victim || !actor->IsInWorld() || !actor->IsAlive() ||
        !actorIdentity.online || !actorIdentity.alive || !actorIdentity.guid ||
        actor->GetObjectGuid().GetRawValue() != actorIdentity.guid ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actor->GetMap() != map || map->GetId() != actorIdentity.mapId ||
        map->GetInstanceId() != actorIdentity.instanceId ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        victim->GetMap() != map || !victim->IsInWorld() ||
        victim->GetMapId() != actorIdentity.mapId ||
        victim->GetInstanceId() != actorIdentity.instanceId ||
        victim->GetObjectGuid() != expectedVictim || actor->GetVictim() != victim)
    {
        CoreCommandResult failed;
        failed.result = ActionResult::Failed;
        failed.reason = "stop_unattackable_target_live_victim_lost_before_command";
        return failed;
    }
    bool const combatBefore = actor->IsInCombat();
    bool const accepted = actor->AttackStop();
    bool const attackerDetached =
        std::find(victim->GetAttackers().begin(), victim->GetAttackers().end(), actor) ==
        victim->GetAttackers().end();
    bool const stopped = accepted && actor->GetVictim() == nullptr &&
        actor->GetTargetGuid().IsEmpty() &&
        !actor->HasUnitState(UNIT_STATE_MELEE_ATTACKING) &&
        attackerDetached && actor->IsInCombat() == combatBefore;
    CoreCommandResult result;
    result.result = stopped ? ActionResult::Success : ActionResult::Failed;
    result.reason = stopped
        ? "stop_unattackable_target_stopped"
        : "stop_unattackable_target_postcondition_failed";
    return result;
}

PartyBotEngine::CoreFollowActionResult PartyBotAI::InspectFollowPartyMember(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::CoreCommandGroupMemberIdentity const& memberIdentity,
    std::uint8_t formationSlot) const
{
    using PartyBotEngine::CoreFollowActionResult;
    using PartyBotEngine::CoreFollowActionStatus;
    auto reject = [](CoreFollowActionStatus status, char const* reason)
    {
        CoreFollowActionResult result;
        result.status = status;
        result.reason = reason;
        return result;
    };

    Player* const actor = me;
    MotionMaster* const motionMaster = actor ? actor->GetMotionMaster() : nullptr;
    Map* const map = actor ? actor->GetMap() : nullptr;
    PartyBotEngine::Guid const targetGuid = memberIdentity.guid;
    Unit* const targetUnit = map && targetGuid
        ? map->GetUnit(ObjectGuid(targetGuid)) : nullptr;
    Player* const target = targetUnit ? targetUnit->ToPlayer() : nullptr;
    Group* const actorGroup = actor ? actor->GetGroup() : nullptr;

    if (!actor || !motionMaster || !map || !target ||
        !actorIdentity.guid || actorIdentity.guid != actor->GetObjectGuid().GetRawValue() ||
        !actorIdentity.online || !actor->IsInWorld() || !target->IsInWorld() ||
        !actor->IsAlive() || !target->IsAlive() ||
        !targetGuid || targetGuid == actorIdentity.guid ||
        !memberIdentity.guid || memberIdentity.guid != targetGuid ||
        !memberIdentity.online || !memberIdentity.alive ||
        memberIdentity.mapId != actorIdentity.mapId ||
        memberIdentity.instanceId != actorIdentity.instanceId ||
        target->GetObjectGuid().GetRawValue() != targetGuid ||
        actor->GetMap() != map || target->GetMap() != map ||
        actor->GetMapId() != actorIdentity.mapId ||
        target->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        target->GetInstanceId() != actorIdentity.instanceId ||
        !actorGroup || actorGroup->isBGGroup() ||
        !memberIdentity.groupId || actorGroup->GetId() != memberIdentity.groupId ||
        !actorGroup->IsMember(actor->GetObjectGuid()) ||
        target->GetGroup() != actorGroup ||
        !actorGroup->IsMember(target->GetObjectGuid()) ||
        !actor->IsFriendlyTo(target))
        return reject(CoreFollowActionStatus::Impossible,
            "follow_party_member_live_group_or_target_invalid");

    if (actor->HasUnitState(UNIT_STATE_LOST_CONTROL |
                            UNIT_STATE_CAN_NOT_MOVE |
                            UNIT_STATE_POSSESSED))
        return reject(CoreFollowActionStatus::Impossible,
            "follow_party_member_actor_cannot_move");

    if (actor->IsInCombat() || actor->GetVictim())
        return reject(CoreFollowActionStatus::Useless,
            actor->IsInCombat()
                ? "follow_party_member_actor_in_combat"
                : "follow_party_member_actor_has_combat_victim");

    for (uint32 spellIndex = CURRENT_FIRST_NON_MELEE_SPELL;
         spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
        if (actor->GetCurrentSpell(CurrentSpellTypes(spellIndex)))
            return reject(CoreFollowActionStatus::Useless,
                "follow_party_member_actor_casting");

    FollowMovementGenerator<Player> const* currentFollow =
        GetCurrentPartyBotFollow(actor);
    if (currentFollow && currentFollow->GetTarget() == target &&
        m_currentFollowTargetGuid == targetGuid &&
        m_currentFollowFormationSlot == formationSlot)
        return reject(CoreFollowActionStatus::Useless,
            "follow_party_member_same_target_already_active");

    if (!currentFollow && !motionMaster->IsUsingIdleOrDefaultMovement())
        return reject(CoreFollowActionStatus::Useless,
            "follow_party_member_unrelated_movement_active");

    return reject(CoreFollowActionStatus::Ready,
        "follow_party_member_live_preflight_passed");
}

PartyBotEngine::CoreFollowActionResult PartyBotAI::StartFollowPartyMember(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::CoreCommandGroupMemberIdentity const& memberIdentity,
    std::uint8_t formationSlot, float followDistance, float followAngle)
{
    using PartyBotEngine::CoreFollowActionResult;
    using PartyBotEngine::CoreFollowActionStatus;
    CoreFollowActionResult const preflight =
        InspectFollowPartyMember(actorIdentity, memberIdentity, formationSlot);
    if (preflight.status != CoreFollowActionStatus::Ready)
        return preflight;

    Player* const actor = me;
    MotionMaster* const motionMaster = actor ? actor->GetMotionMaster() : nullptr;
    Map* const map = actor ? actor->GetMap() : nullptr;
    PartyBotEngine::Guid const targetGuid = memberIdentity.guid;
    Unit* const targetUnit = map && targetGuid
        ? map->GetUnit(ObjectGuid(targetGuid)) : nullptr;
    Player* const target = targetUnit ? targetUnit->ToPlayer() : nullptr;
    if (!actor || !motionMaster || !map || !target)
    {
        CoreFollowActionResult failed;
        failed.status = CoreFollowActionStatus::Impossible;
        failed.reason = "follow_party_member_live_target_lost_before_command";
        return failed;
    }

    motionMaster->MoveFollow(target, followDistance, followAngle);

    FollowMovementGenerator<Player> const* follow =
        GetCurrentPartyBotFollow(actor);
    if (follow && follow->GetTarget() == target &&
        actor->HasUnitState(UNIT_STATE_FOLLOW))
    {
        m_currentFollowTargetGuid = targetGuid;
        m_currentFollowFormationSlot = formationSlot;
        CoreFollowActionResult started;
        started.status = CoreFollowActionStatus::Started;
        started.reason = "follow_party_member_started";
        return started;
    }

    m_currentFollowTargetGuid = 0;
    m_currentFollowFormationSlot = 0xff;
    CoreFollowActionResult failed;
    failed.status = CoreFollowActionStatus::Failed;
    failed.reason = "follow_party_member_core_generator_not_started";
    return failed;
}





PartyBotEngine::CoreCommandResult PartyBotAI::InspectDismountForCombat(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid targetGuid) const
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    auto reject = [](ActionResult result, char const* reason)
    {
        CoreCommandResult value;
        value.result = result;
        value.reason = reason;
        return value;
    };

    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    ObjectGuid const expectedTargetGuid(targetGuid);
    Unit* const target = map && targetGuid
        ? map->GetUnit(expectedTargetGuid) : nullptr;
    if (!actor || !map || !expectedTargetGuid.IsUnit() ||
        !targetGuid || targetGuid == actorIdentity.guid ||
        !target || !actorIdentity.guid ||
        !actorIdentity.online || !actorIdentity.alive ||
        actorIdentity.guid != actor->GetObjectGuid().GetRawValue() ||
        !actor->IsInWorld() || !actor->IsAlive() ||
        actor->GetMap() != map ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        map->GetId() != actorIdentity.mapId ||
        map->GetInstanceId() != actorIdentity.instanceId ||
        !target->IsInWorld() || !target->IsAlive() ||
        target->GetObjectGuid() != expectedTargetGuid ||
        target->GetMap() != map ||
        target->GetMapId() != actorIdentity.mapId ||
        target->GetInstanceId() != actorIdentity.instanceId)
        return reject(ActionResult::Impossible,
                      "dismount_for_combat_live_context_invalid");

    if (!actor->IsMounted() || actor->IsTaxiFlying())
        return reject(ActionResult::Useless,
                      "dismount_for_combat_actor_not_mounted_or_on_taxi");

    if (actor->GetSelectionGuid() != expectedTargetGuid ||
        actor->GetTargetGuid() != expectedTargetGuid)
        return reject(ActionResult::Impossible,
                      "dismount_for_combat_live_selection_mismatch");

    if ((target->IsPlayer() && target->ToPlayer()->IsGameMaster()) ||
        (target->ToCreature() && target->ToCreature()->IsInEvadeMode()) ||
        !actor->CanAttack(target))
        return reject(ActionResult::Impossible,
                      "dismount_for_combat_target_not_attackable");

    if (actor->HasUnitState(
            UNIT_STATE_LOST_CONTROL | UNIT_STATE_CAN_NOT_REACT_OR_LOST_CONTROL))
        return reject(ActionResult::Useless,
                      "dismount_for_combat_actor_cannot_act");

    for (std::uint32_t spellIndex = CURRENT_FIRST_NON_MELEE_SPELL;
         spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
        if (actor->GetCurrentSpell(CurrentSpellTypes(spellIndex)))
            return reject(ActionResult::Useless,
                          "dismount_for_combat_non_melee_spell_in_progress");

    return reject(ActionResult::Success,
                  "dismount_for_combat_live_preflight_passed");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartDismountForCombat(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid targetGuid)
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    CoreCommandResult const preflight =
        InspectDismountForCombat(actorIdentity, targetGuid);
    if (preflight.result != ActionResult::Success)
        return preflight;

    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    ObjectGuid const expectedTargetGuid(targetGuid);
    Unit* const target = map && targetGuid
        ? map->GetUnit(expectedTargetGuid) : nullptr;
    if (!actor || !map || !target || !actorIdentity.guid ||
        !actorIdentity.online || !actorIdentity.alive ||
        actor->GetObjectGuid().GetRawValue() != actorIdentity.guid ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        map->GetId() != actorIdentity.mapId ||
        map->GetInstanceId() != actorIdentity.instanceId ||
        actor->GetMap() != map ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        target->GetMap() != map || target->GetObjectGuid() != expectedTargetGuid ||
        target->GetMapId() != actorIdentity.mapId ||
        target->GetInstanceId() != actorIdentity.instanceId ||
        !actor->IsInWorld() || !actor->IsAlive() || !target->IsInWorld() ||
        !target->IsAlive() || !actor->IsMounted() || actor->IsTaxiFlying() ||
        actor->GetSelectionGuid() != expectedTargetGuid ||
        actor->GetTargetGuid() != expectedTargetGuid ||
        (target->IsPlayer() && target->ToPlayer()->IsGameMaster()) ||
        (target->ToCreature() && target->ToCreature()->IsInEvadeMode()) ||
        !actor->CanAttack(target) ||
        actor->HasUnitState(
            UNIT_STATE_LOST_CONTROL | UNIT_STATE_CAN_NOT_REACT_OR_LOST_CONTROL))
    {
        CoreCommandResult failed;
        failed.result = ActionResult::Impossible;
        failed.reason = "dismount_for_combat_live_context_lost_before_command";
        return failed;
    }

    for (std::uint32_t spellIndex = CURRENT_FIRST_NON_MELEE_SPELL;
         spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
        if (actor->GetCurrentSpell(CurrentSpellTypes(spellIndex)))
        {
            CoreCommandResult failed;
            failed.result = ActionResult::Useless;
            failed.reason = "dismount_for_combat_non_melee_spell_in_progress";
            return failed;
        }

    ObjectGuid const selectionBefore = actor->GetSelectionGuid();
    ObjectGuid const targetGuidBefore = actor->GetTargetGuid();
    Unit* const victimBefore = actor->GetVictim();
    bool const combatBefore = actor->IsInCombat();
    std::uint32_t const healthBefore = actor->GetHealth();
    Powers const powerType = actor->GetPowerType();
    std::uint32_t const powerBefore = actor->GetPower(powerType);
    std::uint32_t const mountDisplayBefore = actor->GetMountID();
    std::uint32_t const targetHealthBefore = target->GetHealth();

    Creature* const targetCreature = target->ToCreature();
    bool const tracksThreat = targetCreature &&
        targetCreature->CanHaveThreatList();
    float const threatBefore = tracksThreat
        ? targetCreature->GetThreatManager().getThreat(actor) : 0.0f;

    UnitDismountResult const dismountResult = actor->Unmount();

    float const threatAfter = tracksThreat
        ? targetCreature->GetThreatManager().getThreat(actor) : 0.0f;
    bool const noThreatOrTargetMutation =
        target->GetHealth() == targetHealthBefore &&
        (!tracksThreat || std::fabs(threatAfter - threatBefore) <= 0.001f);

    bool noNonMeleeSpell = true;
    for (std::uint32_t spellIndex = CURRENT_FIRST_NON_MELEE_SPELL;
         spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
        if (actor->GetCurrentSpell(CurrentSpellTypes(spellIndex)))
        {
            noNonMeleeSpell = false;
            break;
        }

    bool const actorStatePreserved =
        actor->GetSelectionGuid() == selectionBefore &&
        actor->GetTargetGuid() == targetGuidBefore &&
        actor->GetVictim() == victimBefore &&
        actor->IsInCombat() == combatBefore &&
        actor->GetHealth() == healthBefore &&
        actor->GetPower(powerType) == powerBefore &&
        noNonMeleeSpell;

    bool const dismounted =
        dismountResult == DISMOUNTRESULT_OK &&
        mountDisplayBefore != 0 &&
        !actor->IsMounted() && actor->GetMountID() == 0;
    bool const passed = dismounted && actorStatePreserved &&
        noThreatOrTargetMutation;

    CoreCommandResult result;
    result.result = passed ? ActionResult::Success : ActionResult::Failed;
    result.reason = passed
        ? "dismount_for_combat_unmounted_without_combat_side_effects"
        : "dismount_for_combat_postcondition_failed";
    return result;
}

PartyBotEngine::CoreCommandResult PartyBotAI::InspectMovePoint(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::ActionId actionId, std::uint32_t pointId,
    float destinationX, float destinationY, float destinationZ,
    float arrivalTolerance, float speed, float finalOrientation) const
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    auto reject = [](ActionResult result, char const* reason)
    {
        CoreCommandResult value;
        value.result = result;
        value.reason = reason;
        return value;
    };

    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    MotionMaster* const motion = actor ? actor->GetMotionMaster() : nullptr;
    std::uint32_t expectedPointId = static_cast<std::uint32_t>(
        actionId & static_cast<PartyBotEngine::ActionId>(0xffffffffu));
    if (!expectedPointId)
        expectedPointId = 1u;

    if (!actor || !map || !motion || !actionId || !pointId ||
        pointId != expectedPointId ||
        !std::isfinite(arrivalTolerance) || arrivalTolerance <= 0.0f ||
        !std::isfinite(speed) || speed < 0.0f ||
        !std::isfinite(finalOrientation) ||
        !std::isfinite(destinationX) || !std::isfinite(destinationY) ||
        !std::isfinite(destinationZ))
        return reject(ActionResult::Impossible,
                      "move_point_actor_or_command_invalid");

    if (!context.bot.online || !context.bot.alive ||
        context.bot.guid != actor->GetObjectGuid().GetRawValue() ||
        !actor->IsInWorld() || !actor->IsAlive() ||
        actor->GetMap() != map ||
        actor->GetMapId() != context.snapshot.mapId ||
        actor->GetInstanceId() != context.snapshot.instanceId ||
        map->GetId() != context.snapshot.mapId ||
        map->GetInstanceId() != context.snapshot.instanceId ||
        context.bot.mapId != map->GetId() ||
        context.bot.instanceId != map->GetInstanceId() ||
        !MaNGOS::IsValidMapCoord(
            actor->GetPositionX(), actor->GetPositionY(), actor->GetPositionZ()) ||
        !MaNGOS::IsValidMapCoord(destinationX, destinationY, destinationZ))
        return reject(ActionResult::Impossible,
                      "move_point_live_actor_or_destination_invalid");

    std::uint64_t const encounterId = context.coordinator.GetEncounterId();
    if (!context.coordinator.HasActiveEncounter() || !encounterId ||
        context.coordinator.GetEncounterMapId() != context.snapshot.mapId ||
        context.coordinator.GetEncounterInstanceId() != context.snapshot.instanceId ||
        m_activeEngineActionId != actionId ||
        m_activeEngineActionEncounterId != encounterId ||
        m_activeEngineActionTargetGuid != 0 ||
        m_activeEngineActionSpellId || m_activeEngineActionSpellBound)
        return reject(ActionResult::Impossible, "move_point_encounter_scope_invalid");

    if (context.bot.inCombat || context.bot.victimGuid ||
        context.bot.currentSpellId || actor->GetVictim() || actor->IsInCombat())
        return reject(ActionResult::Useless, "move_point_actor_in_combat");

    for (std::uint32_t spellIndex = CURRENT_FIRST_NON_MELEE_SPELL;
         spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
        if (actor->GetCurrentSpell(CurrentSpellTypes(spellIndex)))
            return reject(ActionResult::Useless, "move_point_actor_casting");

    if (actor->HasUnitState(
            UNIT_STATE_LOST_CONTROL | UNIT_STATE_CAN_NOT_MOVE |
            UNIT_STATE_POSSESSED))
        return reject(ActionResult::Useless, "move_point_actor_cannot_move");

    if (!actor->IsStopped() || !motion->IsUsingIdleOrDefaultMovement())
        return reject(ActionResult::Useless,
                      "move_point_would_replace_unrelated_movement");

    float const dx = actor->GetPositionX() - destinationX;
    float const dy = actor->GetPositionY() - destinationY;
    float const dz = actor->GetPositionZ() - destinationZ;
    if (dx * dx + dy * dy + dz * dz <= arrivalTolerance * arrivalTolerance)
        return reject(ActionResult::Useless,
                      "move_point_destination_already_reached");

    return reject(ActionResult::Success, "move_point_live_preflight_passed");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartMovePoint(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::ActionId actionId, std::uint32_t pointId,
    float destinationX, float destinationY, float destinationZ,
    float arrivalTolerance, float speed, float finalOrientation)
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    CoreCommandResult const preflight = InspectMovePoint(
        context, actionId, pointId, destinationX, destinationY, destinationZ,
        arrivalTolerance, speed, finalOrientation);
    if (preflight.result != ActionResult::Success)
        return preflight;

    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    MotionMaster* const motion = actor ? actor->GetMotionMaster() : nullptr;
    if (!actor || !map || !motion)
    {
        CoreCommandResult failed;
        failed.result = ActionResult::Impossible;
        failed.reason = "move_point_actor_or_motion_master_missing";
        return failed;
    }

    std::uint64_t const encounterId = context.coordinator.GetEncounterId();
    std::uint64_t const requestIdentity =
        MotionMaster::GenerateMovementRequestIdentity();
    if (!requestIdentity ||
        !BindPointMovementRequest(context, context.bot.guid, actionId, encounterId,
                                  requestIdentity, pointId, arrivalTolerance))
    {
        if (requestIdentity)
            CancelPointMovementRequest(requestIdentity);
        CoreCommandResult failed;
        failed.result = ActionResult::Failed;
        failed.reason = "move_point_bridge_correlation_unavailable";
        return failed;
    }

    ObjectGuid const selectionBefore = actor->GetSelectionGuid();
    ObjectGuid const targetGuidBefore = actor->GetTargetGuid();
    Unit* const victimBefore = actor->GetVictim();
    bool const combatBefore = actor->IsInCombat();
    std::uint32_t const healthBefore = actor->GetHealth();
    Powers const powerType = actor->GetPowerType();
    std::uint32_t const powerBefore = actor->GetPower(powerType);

    bool const accepted = motion->MovePointWithObservation(
        pointId, destinationX, destinationY, destinationZ, MOVE_NONE,
        requestIdentity, speed, finalOrientation);

    PointMovementGenerator<Player> const* point =
        motion->GetCurrentMovementGeneratorType() == POINT_MOTION_TYPE
            ? static_cast<PointMovementGenerator<Player> const*>(motion->GetCurrent())
            : nullptr;
    bool const requestActive = point &&
        point->GetPointId() == pointId &&
        point->GetRuntimeRequestIdentity() == requestIdentity;
    bool const statePreserved =
        actor->GetSelectionGuid() == selectionBefore &&
        actor->GetTargetGuid() == targetGuidBefore &&
        actor->GetVictim() == victimBefore &&
        actor->IsInCombat() == combatBefore &&
        actor->GetHealth() == healthBefore &&
        actor->GetPower(powerType) == powerBefore;

    bool const started = accepted && requestActive && statePreserved;
    if (!started)
        CancelPointMovementRequest(requestIdentity);

    CoreCommandResult result;
    result.result = started ? ActionResult::Success : ActionResult::Failed;
    result.reason = started
        ? "move_point_core_request_accepted"
        : "move_point_core_request_or_postcondition_failed";
    return result;
}

PartyBotEngine::CoreCommandResult PartyBotAI::InspectMoveDistance(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::CoreCommandMovementIdentity const& movementIdentity,
    PartyBotEngine::Guid targetGuid, float distance) const
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    auto reject = [](ActionResult result, char const* reason)
    {
        CoreCommandResult value;
        value.result = result;
        value.reason = reason;
        return value;
    };
    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    MotionMaster* const motion = actor ? actor->GetMotionMaster() : nullptr;
    ObjectGuid const expected(targetGuid);
    if (!actor || !map || !motion || !expected.IsUnit() ||
        !std::isfinite(distance) || distance <= 0.0f || distance > 40.0f)
        return reject(ActionResult::Impossible, "move_distance_actor_or_command_invalid");
    if (!actor->IsInWorld() || !actor->IsAlive() ||
        !actorIdentity.online || !actorIdentity.alive ||
        actorIdentity.guid != actor->GetObjectGuid().GetRawValue() ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        map->GetId() != actorIdentity.mapId ||
        map->GetInstanceId() != actorIdentity.instanceId ||
        !targetGuid || targetGuid == actorIdentity.guid)
        return reject(ActionResult::Impossible,
                      "move_distance_actor_target_or_snapshot_invalid");

    if (!MaNGOS::IsValidMapCoord(
            actor->GetPositionX(), actor->GetPositionY(), actor->GetPositionZ()))
        return reject(ActionResult::Impossible,
                      "move_distance_actor_position_invalid");

    Unit* const target = map->GetUnit(expected);
    if (!target || !target->IsInWorld() || !target->IsAlive() ||
        target->GetObjectGuid() != expected || target->GetMap() != map ||
        target->GetMapId() != actorIdentity.mapId ||
        target->GetInstanceId() != actorIdentity.instanceId)
        return reject(ActionResult::Impossible,
                      "move_distance_actor_target_or_snapshot_invalid");
    if (actor->GetVictim() != target || actor->GetTargetGuid() != expected)
        return reject(ActionResult::Impossible, "move_distance_live_victim_mismatch");
    if ((target->IsPlayer() && target->ToPlayer()->IsGameMaster()) ||
        (target->ToCreature() && target->ToCreature()->IsInEvadeMode()) ||
        !actor->CanAttack(target))
        return reject(ActionResult::Impossible,
                      "move_distance_current_victim_not_attackable");
    if (actor->GetTransport() || actor->IsMounted() || actor->IsTaxiFlying())
        return reject(ActionResult::Useless,
                      "move_distance_actor_transported_or_mounted");
    if (actor->HasUnitState(
            UNIT_STATE_LOST_CONTROL | UNIT_STATE_CAN_NOT_MOVE |
            UNIT_STATE_POSSESSED | UNIT_STATE_CAN_NOT_REACT))
        return reject(ActionResult::Useless,
                      "move_distance_actor_cannot_move_or_react");
    for (std::uint32_t spellIndex = CURRENT_FIRST_NON_MELEE_SPELL;
         spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
        if (actor->GetCurrentSpell(CurrentSpellTypes(spellIndex)))
            return reject(ActionResult::Useless,
                          "move_distance_non_melee_spell_in_progress");

    if (motion->empty())
        return reject(ActionResult::Impossible, "move_distance_motion_master_missing");
    MovementGeneratorType const currentType = motion->GetCurrentMovementGeneratorType();
    if (currentType == CHASE_MOTION_TYPE)
    {
        MovementGenerator const* current = motion->GetCurrent();
        ChaseMovementGenerator<Player> const* chase =
            current && current->GetMovementGeneratorType() == CHASE_MOTION_TYPE
                ? static_cast<ChaseMovementGenerator<Player> const*>(current) : nullptr;
        if (!chase || chase->GetTarget() != target ||
            movementIdentity.chaseTargetGuid != targetGuid)
            return reject(ActionResult::Useless,
                          "move_distance_chase_does_not_match_current_victim");
    }
    else if (currentType == FOLLOW_MOTION_TYPE)
    {
        MovementGenerator const* current = motion->GetCurrent();
        FollowMovementGenerator<Player> const* follow =
            current && current->GetMovementGeneratorType() == FOLLOW_MOTION_TYPE
                ? static_cast<FollowMovementGenerator<Player> const*>(current) : nullptr;
        Unit* followUnit = follow ? follow->GetTarget() : nullptr;
        Player* followPlayer = followUnit ? followUnit->ToPlayer() : nullptr;
        PartyBotEngine::Guid const followGuid = followPlayer
            ? followPlayer->GetObjectGuid().GetRawValue() : 0;
        PartyBotEngine::CoreCommandGroupMemberIdentity const& followMember =
            movementIdentity.followTarget;
        if (!followPlayer || !followPlayer->IsInWorld() || !followPlayer->IsAlive() ||
            followPlayer->GetMap() != map ||
            followPlayer->GetMapId() != actorIdentity.mapId ||
            followPlayer->GetInstanceId() != actorIdentity.instanceId ||
            movementIdentity.followTargetGuid != followGuid ||
            !followMember.guid || followMember.guid != followGuid ||
            !followMember.online || !followMember.alive ||
            followMember.mapId != actorIdentity.mapId ||
            followMember.instanceId != actorIdentity.instanceId)
            return reject(ActionResult::Useless, "move_distance_follow_target_stale");
    }
    else if (currentType != IDLE_MOTION_TYPE || !motion->IsUsingIdleOrDefaultMovement())
        return reject(ActionResult::Useless,
                      "move_distance_unrelated_movement_active");

    float x = 0.0f, y = 0.0f, z = 0.0f;
    target->GetNearPoint(actor, x, y, z, 0.0f, distance, target->GetAngle(actor));
    if (!MaNGOS::IsValidMapCoord(x, y, z))
        return reject(ActionResult::Impossible, "move_distance_destination_invalid");
    float const cx = actor->GetPositionX() - target->GetPositionX();
    float const cy = actor->GetPositionY() - target->GetPositionY();
    float const cz = actor->GetPositionZ() - target->GetPositionZ();
    float const dx = x - target->GetPositionX();
    float const dy = y - target->GetPositionY();
    float const dz = z - target->GetPositionZ();
    float const currentDistanceSquared = cx * cx + cy * cy + cz * cz;
    float const destinationDistanceSquared = dx * dx + dy * dy + dz * dz;
    if (actor->GetDistanceSqr(x, y, z) <= 0.01f ||
        currentDistanceSquared >= destinationDistanceSquared - 0.01f)
        return reject(ActionResult::Useless,
                      "move_distance_already_at_or_beyond_requested_separation");
    return reject(ActionResult::Success, "move_distance_live_preflight_passed");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartMoveDistance(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::CoreCommandMovementIdentity const& movementIdentity,
    PartyBotEngine::Guid targetGuid, float distance)
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    CoreCommandResult const preflight =
        InspectMoveDistance(actorIdentity, movementIdentity, targetGuid, distance);
    if (preflight.result != ActionResult::Success)
        return preflight;
    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    ObjectGuid const expected(targetGuid);
    Unit* const target = map ? map->GetUnit(expected) : nullptr;
    MotionMaster* const motion = actor ? actor->GetMotionMaster() : nullptr;
    MovementGenerator const* const preservedMovement =
        motion && !motion->empty() ? motion->GetCurrent() : nullptr;
    if (!actor || !map || !target || !motion || !preservedMovement ||
        actor->GetMap() != map || target->GetMap() != map ||
        actor->GetObjectGuid().GetRawValue() != actorIdentity.guid ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        target->GetObjectGuid() != expected || actor->GetVictim() != target ||
        actor->GetTargetGuid() != expected)
    {
        CoreCommandResult failed;
        failed.result = ActionResult::Impossible;
        failed.reason = "move_distance_live_victim_mismatch";
        return failed;
    }

    ObjectGuid const selectionBefore = actor->GetSelectionGuid();
    ObjectGuid const targetGuidBefore = actor->GetTargetGuid();
    Unit* const victimBefore = actor->GetVictim();
    bool const combatBefore = actor->IsInCombat();
    bool const meleeBefore = actor->HasUnitState(UNIT_STATE_MELEE_ATTACKING);
    std::uint32_t const healthBefore = actor->GetHealth();
    Powers const powerType = actor->GetPowerType();
    std::uint32_t const powerBefore = actor->GetPower(powerType);
    std::uint32_t const targetHealthBefore = target->GetHealth();
    Creature* const targetCreature = target->ToCreature();
    bool const tracksThreat = targetCreature && targetCreature->CanHaveThreatList();
    float const threatBefore = tracksThreat
        ? targetCreature->GetThreatManager().getThreat(actor) : 0.0f;

    bool const accepted = motion->MoveDistance(target, distance);
    bool preservedMovementRemains = false;
    for (MotionMaster::const_iterator it = motion->begin(); it != motion->end(); ++it)
        preservedMovementRemains |= *it == preservedMovement;
    float const threatAfter = tracksThreat
        ? targetCreature->GetThreatManager().getThreat(actor) : 0.0f;
    bool const statePreserved =
        actor->GetVictim() == victimBefore && victimBefore == target &&
        actor->GetSelectionGuid() == selectionBefore &&
        actor->GetTargetGuid() == targetGuidBefore &&
        actor->IsInCombat() == combatBefore &&
        actor->HasUnitState(UNIT_STATE_MELEE_ATTACKING) == meleeBefore &&
        actor->GetHealth() == healthBefore &&
        actor->GetPower(powerType) == powerBefore &&
        target->GetHealth() == targetHealthBefore &&
        (!tracksThreat || std::fabs(threatAfter - threatBefore) <= 0.001f);
    bool const distancingStarted = accepted &&
        motion->GetCurrent() != preservedMovement &&
        motion->GetCurrentMovementGeneratorType() == DISTANCING_MOTION_TYPE &&
        preservedMovementRemains;
    CoreCommandResult result;
    result.result = distancingStarted && statePreserved
        ? ActionResult::Success : ActionResult::Failed;
    result.reason = result.result == ActionResult::Success
        ? "move_distance_core_request_accepted_over_preserved_targeted_movement"
        : "move_distance_core_request_or_postcondition_failed";
    return result;
}

PartyBotEngine::CoreCommandResult PartyBotAI::InspectChaseTarget(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::CoreCommandMovementIdentity const& movementIdentity,
    PartyBotEngine::Guid targetGuid, float chaseDistance,
    float chaseAngle) const
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    auto reject = [](ActionResult result, char const* reason)
    {
        CoreCommandResult value;
        value.result = result;
        value.reason = reason;
        return value;
    };
    ObjectGuid const expected(targetGuid);
    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    MotionMaster* const motion = actor ? actor->GetMotionMaster() : nullptr;
    if (!actor || !map || !motion || !expected.IsUnit() ||
        !std::isfinite(chaseDistance) || chaseDistance < 0.0f ||
        !std::isfinite(chaseAngle))
        return reject(ActionResult::Impossible, "chase_target_actor_or_command_invalid");

    if (!actor->IsInWorld() || !actor->IsAlive() ||
        !actorIdentity.online || !actorIdentity.alive ||
        !actorIdentity.guid ||
        actorIdentity.guid != actor->GetObjectGuid().GetRawValue() ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        map->GetId() != actorIdentity.mapId ||
        map->GetInstanceId() != actorIdentity.instanceId ||
        !targetGuid || targetGuid == actorIdentity.guid)
        return reject(ActionResult::Impossible, "chase_target_actor_or_snapshot_invalid");

    Unit* const target = map->GetUnit(expected);
    if (!target || !target->IsInWorld() || !target->IsAlive() ||
        target->GetObjectGuid() != expected || target->GetMap() != map ||
        target->GetMapId() != actorIdentity.mapId ||
        target->GetInstanceId() != actorIdentity.instanceId)
        return reject(ActionResult::Impossible,
                      "chase_target_live_target_or_snapshot_invalid");
    if (actor->GetVictim() != target ||
        actor->GetVictim()->GetObjectGuid() != expected)
        return reject(ActionResult::Impossible, "chase_target_live_victim_mismatch");
    if ((target->IsPlayer() && target->ToPlayer()->IsGameMaster()) ||
        (target->ToCreature() && target->ToCreature()->IsInEvadeMode()) ||
        !actor->CanAttack(target))
        return reject(ActionResult::Impossible, "chase_target_not_attackable");
    if (actor->IsMounted() || actor->IsTaxiFlying())
        return reject(ActionResult::Useless, "chase_target_actor_mounted_or_on_taxi");
    if (actor->HasUnitState(
            UNIT_STATE_LOST_CONTROL | UNIT_STATE_CAN_NOT_MOVE |
            UNIT_STATE_POSSESSED | UNIT_STATE_CAN_NOT_REACT))
        return reject(ActionResult::Useless,
                      "chase_target_actor_cannot_move_or_react");
    for (std::uint32_t spellIndex = CURRENT_FIRST_NON_MELEE_SPELL;
         spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
    {
        if (actor->GetCurrentSpell(CurrentSpellTypes(spellIndex)))
            return reject(ActionResult::Useless,
                          "chase_target_non_melee_spell_in_progress");
    }

    MovementGenerator const* current = motion->empty() ? nullptr : motion->GetCurrent();
    ChaseMovementGenerator<Player> const* currentChase =
        current && current->GetMovementGeneratorType() == CHASE_MOTION_TYPE
            ? static_cast<ChaseMovementGenerator<Player> const*>(current) : nullptr;
    if (currentChase && currentChase->GetTarget() == target)
        return reject(ActionResult::Useless,
                      "chase_target_same_core_chase_already_active");
    if (!currentChase)
    {
        FollowMovementGenerator<Player> const* currentFollow =
            current && current->GetMovementGeneratorType() == FOLLOW_MOTION_TYPE
                ? static_cast<FollowMovementGenerator<Player> const*>(current) : nullptr;
        if (currentFollow)
        {
            Unit* const followTargetUnit = currentFollow->GetTarget();
            Player* const followTarget = followTargetUnit
                ? followTargetUnit->ToPlayer() : nullptr;
            PartyBotEngine::Guid const followGuid = followTarget
                ? followTarget->GetObjectGuid().GetRawValue() : 0;
            PartyBotEngine::CoreCommandGroupMemberIdentity const& followMember =
                movementIdentity.followTarget;
            if (!followTarget || !followTarget->IsInWorld() ||
                !followTarget->IsAlive() || followTarget->GetMap() != map ||
                followTarget->GetMapId() != actorIdentity.mapId ||
                followTarget->GetInstanceId() != actorIdentity.instanceId ||
                movementIdentity.followTargetGuid != followGuid ||
                !movementIdentity.groupId ||
                followMember.groupId != movementIdentity.groupId ||
                !followMember.guid || followMember.guid != followGuid ||
                !followMember.online || !followMember.alive ||
                followMember.mapId != actorIdentity.mapId ||
                followMember.instanceId != actorIdentity.instanceId)
                return reject(ActionResult::Useless, "chase_target_follow_target_stale");
        }
        else if (!motion->IsUsingIdleOrDefaultMovement())
            return reject(ActionResult::Useless,
                          "chase_target_unrelated_movement_active");
    }
    if (actor->CanReachWithMeleeAutoAttack(target))
        return reject(ActionResult::Useless, "chase_target_already_melee_reachable");
    return reject(ActionResult::Success, "chase_target_live_preflight_passed");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartChaseTarget(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::CoreCommandMovementIdentity const& movementIdentity,
    PartyBotEngine::Guid targetGuid, float chaseDistance,
    float chaseAngle)
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    CoreCommandResult const preflight =
        InspectChaseTarget(actorIdentity, movementIdentity,
                           targetGuid, chaseDistance, chaseAngle);
    if (preflight.result != ActionResult::Success)
        return preflight;
    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    ObjectGuid const expected(targetGuid);
    Unit* const target = map ? map->GetUnit(expected) : nullptr;
    MotionMaster* const motion = actor ? actor->GetMotionMaster() : nullptr;
    MovementGenerator const* current = motion && !motion->empty()
        ? motion->GetCurrent() : nullptr;
    ChaseMovementGenerator<Player> const* currentChase =
        current && current->GetMovementGeneratorType() == CHASE_MOTION_TYPE
            ? static_cast<ChaseMovementGenerator<Player> const*>(current) : nullptr;
    if (!actor || !map || !target || !motion ||
        !actor->IsInWorld() || !actor->IsAlive() ||
        !actorIdentity.online || !actorIdentity.alive ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actor->GetObjectGuid().GetRawValue() != actorIdentity.guid ||
        actor->GetMap() != map || target->GetMap() != map ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        target->GetObjectGuid() != expected || actor->GetVictim() != target ||
        !target->IsInWorld() || !target->IsAlive() ||
        (currentChase && currentChase->GetTarget() == target))
    {
        CoreCommandResult failed;
        failed.result = ActionResult::Impossible;
        failed.reason = "chase_target_live_victim_or_movement_mismatch";
        return failed;
    }

    ObjectGuid const selectionBefore = actor->GetSelectionGuid();
    ObjectGuid const targetGuidBefore = actor->GetTargetGuid();
    Unit* const victimBefore = actor->GetVictim();
    bool const combatBefore = actor->IsInCombat();
    std::uint32_t const healthBefore = actor->GetHealth();
    Powers const powerType = actor->GetPowerType();
    std::uint32_t const powerBefore = actor->GetPower(powerType);
    std::uint32_t const targetHealthBefore = target->GetHealth();
    Creature* const targetCreature = target->ToCreature();
    bool const tracksThreat = targetCreature && targetCreature->CanHaveThreatList();
    float const threatBefore = tracksThreat
        ? targetCreature->GetThreatManager().getThreat(actor) : 0.0f;

    motion->MoveChase(target, chaseDistance, chaseAngle);
    MovementGenerator const* after = motion->empty() ? nullptr : motion->GetCurrent();
    ChaseMovementGenerator<Player> const* chase =
        after && after->GetMovementGeneratorType() == CHASE_MOTION_TYPE
            ? static_cast<ChaseMovementGenerator<Player> const*>(after) : nullptr;
    float const threatAfter = tracksThreat
        ? targetCreature->GetThreatManager().getThreat(actor) : 0.0f;
    bool const movementAccepted = chase && chase->GetTarget() == target;
    bool const actorStatePreserved =
        actor->GetSelectionGuid() == selectionBefore &&
        actor->GetTargetGuid() == targetGuidBefore &&
        actor->GetVictim() == victimBefore && actor->IsInCombat() == combatBefore &&
        actor->GetHealth() == healthBefore &&
        actor->GetPower(powerType) == powerBefore;
    bool const targetStatePreserved = target->GetHealth() == targetHealthBefore &&
        (!tracksThreat || std::fabs(threatAfter - threatBefore) <= 0.001f);
    bool const accepted = movementAccepted && actorStatePreserved && targetStatePreserved;
    CoreCommandResult result;
    result.result = accepted ? ActionResult::Success : ActionResult::Failed;
    result.reason = accepted
        ? "chase_target_core_movement_request_accepted"
        : "chase_target_core_movement_or_state_postcondition_failed";
    return result;
}

PartyBotEngine::CoreCommandResult PartyBotAI::InspectStopChase(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid expectedVictimGuid) const
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    auto reject = [](ActionResult result, char const* reason)
    {
        CoreCommandResult value;
        value.result = result;
        value.reason = reason;
        return value;
    };

    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    MotionMaster* const motion = actor ? actor->GetMotionMaster() : nullptr;
    ObjectGuid const expected(expectedVictimGuid);
    if (!actor || !map || !motion || !expectedVictimGuid || !expected.IsUnit() ||
        !actorIdentity.guid || !actorIdentity.online || !actorIdentity.alive ||
        actorIdentity.guid == expectedVictimGuid)
        return reject(ActionResult::Impossible, "stop_chase_actor_target_or_snapshot_invalid");
    if (!actor->IsInWorld() || !actor->IsAlive() ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actorIdentity.guid != actor->GetObjectGuid().GetRawValue() ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        map->GetId() != actorIdentity.mapId ||
        map->GetInstanceId() != actorIdentity.instanceId)
        return reject(ActionResult::Impossible, "stop_chase_actor_target_or_snapshot_invalid");

    Unit* const target = map->GetUnit(expected);
    if (!target || !target->IsInWorld() || !target->IsAlive() ||
        target->GetObjectGuid() != expected || target->GetMap() != map ||
        target->GetMapId() != actorIdentity.mapId ||
        target->GetInstanceId() != actorIdentity.instanceId)
        return reject(ActionResult::Impossible, "stop_chase_actor_target_or_snapshot_invalid");

    if (actor->GetVictim() != target || actor->GetTargetGuid() != expected)
        return reject(ActionResult::Impossible, "stop_chase_live_victim_mismatch");

    if ((target->IsPlayer() && target->ToPlayer()->IsGameMaster()) ||
        (target->ToCreature() && target->ToCreature()->IsInEvadeMode()) ||
        !actor->CanAttack(target))
        return reject(ActionResult::Impossible, "stop_chase_current_victim_not_attackable");

    MovementGenerator const* current = motion->empty() ? nullptr : motion->GetCurrent();
    ChaseMovementGenerator<Player> const* chase =
        current && current->GetMovementGeneratorType() == CHASE_MOTION_TYPE
            ? static_cast<ChaseMovementGenerator<Player> const*>(current) : nullptr;
    if (!chase)
        return reject(ActionResult::Useless, "stop_chase_no_current_chase");
    if (chase->GetTarget() != target)
        return reject(ActionResult::Impossible,
                      "stop_chase_live_generator_target_mismatch");

    std::size_t stackCount = 0;
    for (MotionMaster::const_iterator it = motion->begin(); it != motion->end(); ++it)
    {
        ++stackCount;
        if (*it == motion->GetCurrent())
            continue;
        MovementGeneratorType const type = (*it)->GetMovementGeneratorType();
        if (type != CHASE_MOTION_TYPE && type != FOLLOW_MOTION_TYPE &&
            type != IDLE_MOTION_TYPE)
            return reject(ActionResult::Useless,
                          "stop_chase_unrelated_movement_stacked");
    }
    if (stackCount <= 1)
        return reject(ActionResult::Useless,
                      "stop_chase_no_expirable_movement_stack");

    return reject(ActionResult::Success, "stop_chase_live_preflight_passed");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartStopChase(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid expectedVictimGuid)
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    CoreCommandResult const preflight = InspectStopChase(actorIdentity, expectedVictimGuid);
    if (preflight.result != ActionResult::Success)
        return preflight;

    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    ObjectGuid const expected(expectedVictimGuid);
    Unit* const target = map ? map->GetUnit(expected) : nullptr;
    MotionMaster* const motion = actor ? actor->GetMotionMaster() : nullptr;
    MovementGenerator const* current = motion && !motion->empty()
        ? motion->GetCurrent() : nullptr;
    ChaseMovementGenerator<Player> const* chase =
        current && current->GetMovementGeneratorType() == CHASE_MOTION_TYPE
            ? static_cast<ChaseMovementGenerator<Player> const*>(current) : nullptr;
    if (!actor || !map || !target || !motion || !chase ||
        !actor->IsInWorld() || !actor->IsAlive() ||
        !actorIdentity.online || !actorIdentity.alive ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actor->GetObjectGuid().GetRawValue() != actorIdentity.guid ||
        actor->GetMap() != map || target->GetMap() != map ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        target->GetMapId() != actorIdentity.mapId ||
        target->GetInstanceId() != actorIdentity.instanceId ||
        target->GetObjectGuid() != expected || chase->GetTarget() != target ||
        actor->GetVictim() != target || actor->GetTargetGuid() != expected)
    {
        CoreCommandResult failed;
        failed.result = ActionResult::Impossible;
        failed.reason = "stop_chase_live_victim_mismatch";
        return failed;
    }

    ObjectGuid const selectionBefore = actor->GetSelectionGuid();
    ObjectGuid const targetGuidBefore = actor->GetTargetGuid();
    Unit* const victimBefore = actor->GetVictim();
    bool const combatBefore = actor->IsInCombat();
    bool const meleeBefore = actor->HasUnitState(UNIT_STATE_MELEE_ATTACKING);
    uint32 const healthBefore = actor->GetHealth();
    Powers const powerType = actor->GetPowerType();
    uint32 const powerBefore = actor->GetPower(powerType);
    uint32 const targetHealthBefore = target->GetHealth();
    float const threatBefore = target->GetThreatManager().getThreat(actor);
    bool const attackerReferenceBefore =
        std::find(target->GetAttackers().begin(), target->GetAttackers().end(), actor) !=
        target->GetAttackers().end();
    Spell* spellsBefore[CURRENT_MAX_SPELL] = {};
    for (uint32 spellIndex = 0; spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
        spellsBefore[spellIndex] = actor->GetCurrentSpell(CurrentSpellTypes(spellIndex));

    // This is movement-only. Never call AttackStop or CombatStop.
    motion->MovementExpired(false);

    bool targetedMovementRemains = false;
    for (MotionMaster::const_iterator it = motion->begin(); it != motion->end(); ++it)
    {
        MovementGeneratorType const type = (*it)->GetMovementGeneratorType();
        targetedMovementRemains |= type == CHASE_MOTION_TYPE || type == FOLLOW_MOTION_TYPE;
    }
    bool spellsPreserved = true;
    for (uint32 spellIndex = 0; spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
        spellsPreserved = spellsPreserved &&
            actor->GetCurrentSpell(CurrentSpellTypes(spellIndex)) == spellsBefore[spellIndex];
    bool const attackerReferenceAfter =
        std::find(target->GetAttackers().begin(), target->GetAttackers().end(), actor) !=
        target->GetAttackers().end();
    bool const statePreserved =
        actor->GetVictim() == victimBefore && victimBefore == target &&
        actor->GetSelectionGuid() == selectionBefore &&
        actor->GetTargetGuid() == targetGuidBefore &&
        actor->IsInCombat() == combatBefore &&
        actor->HasUnitState(UNIT_STATE_MELEE_ATTACKING) == meleeBefore &&
        actor->GetHealth() == healthBefore &&
        actor->GetPower(powerType) == powerBefore &&
        target->GetHealth() == targetHealthBefore &&
        std::fabs(target->GetThreatManager().getThreat(actor) - threatBefore) <= 0.001f &&
        attackerReferenceAfter == attackerReferenceBefore && spellsPreserved;
    bool const movementStopped = !targetedMovementRemains &&
        !actor->HasUnitState(UNIT_STATE_CHASE | UNIT_STATE_CHASE_MOVE |
                             UNIT_STATE_FOLLOW | UNIT_STATE_FOLLOW_MOVE);
    bool const stopped = movementStopped && statePreserved;
    CoreCommandResult result;
    result.result = stopped ? ActionResult::Success : ActionResult::Failed;
    result.reason = stopped
        ? "stop_chase_expired_targeted_movement_preserving_combat"
        : "stop_chase_expiry_postcondition_failed";
    return result;
}

PartyBotEngine::CoreCommandResult PartyBotAI::InspectStopStaleChase(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid expectedVictimGuid,
    PartyBotEngine::Guid expectedStaleChaseGuid) const
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    auto reject = [](ActionResult result, char const* reason)
    {
        CoreCommandResult value;
        value.result = result;
        value.reason = reason;
        return value;
    };

    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    MotionMaster* const motion = actor ? actor->GetMotionMaster() : nullptr;
    ObjectGuid const expected(expectedStaleChaseGuid);
    if (!actor || !map || !motion || !expected.IsUnit())
        return reject(ActionResult::Impossible,
                      "stop_stale_chase_actor_or_snapshot_invalid");
    if (!actor->IsInWorld() || !actor->IsAlive() ||
        !actorIdentity.online || !actorIdentity.alive ||
        !actorIdentity.guid ||
        actorIdentity.guid != actor->GetObjectGuid().GetRawValue() ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        map->GetId() != actorIdentity.mapId ||
        map->GetInstanceId() != actorIdentity.instanceId ||
        !expectedStaleChaseGuid || expectedStaleChaseGuid == actorIdentity.guid ||
        expectedStaleChaseGuid == expectedVictimGuid)
        return reject(ActionResult::Impossible,
                      "stop_stale_chase_actor_or_snapshot_invalid");

    Unit* const liveVictim = actor->GetVictim();
    PartyBotEngine::Guid const liveVictimGuid = liveVictim
        ? liveVictim->GetObjectGuid().GetRawValue() : 0;
    if (liveVictimGuid != expectedVictimGuid)
        return reject(ActionResult::Impossible,
                      "stop_stale_chase_live_victim_snapshot_mismatch");
    if (liveVictimGuid == expectedStaleChaseGuid)
        return reject(ActionResult::Useless,
                      "stop_stale_chase_target_is_current_victim");

    MovementGenerator const* current =
        motion->empty() ? nullptr : motion->GetCurrent();
    ChaseMovementGenerator<Player> const* chase =
        current && current->GetMovementGeneratorType() == CHASE_MOTION_TYPE
            ? static_cast<ChaseMovementGenerator<Player> const*>(current) : nullptr;
    if (!chase)
        return reject(ActionResult::Useless, "stop_stale_chase_no_current_chase");

    Unit* const chaseTarget = chase->GetTarget();
    if (!chaseTarget || !chaseTarget->IsInWorld() ||
        chaseTarget->GetMap() != map ||
        chaseTarget->GetMapId() != actorIdentity.mapId ||
        chaseTarget->GetInstanceId() != actorIdentity.instanceId)
        return reject(ActionResult::Impossible,
                      "stop_stale_chase_live_target_unavailable");
    if (chaseTarget->GetObjectGuid() != expected)
        return reject(ActionResult::Impossible,
                      "stop_stale_chase_live_generator_mismatch");

    for (MotionMaster::const_iterator it = motion->begin(); it != motion->end(); ++it)
    {
        if (*it == motion->GetCurrent())
            continue;
        MovementGeneratorType const type = (*it)->GetMovementGeneratorType();
        if (type != CHASE_MOTION_TYPE && type != FOLLOW_MOTION_TYPE &&
            type != IDLE_MOTION_TYPE)
            return reject(ActionResult::Useless,
                          "stop_stale_chase_unrelated_movement_stacked");
    }

    return reject(ActionResult::Success, "stop_stale_chase_live_preflight_passed");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartStopStaleChase(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid expectedVictimGuid,
    PartyBotEngine::Guid expectedStaleChaseGuid)
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    CoreCommandResult const preflight =
        InspectStopStaleChase(actorIdentity, expectedVictimGuid,
                              expectedStaleChaseGuid);
    if (preflight.result != ActionResult::Success)
        return preflight;

    Player* const actor = me;
    Map* const map = actor ? actor->GetMap() : nullptr;
    ObjectGuid const expected(expectedStaleChaseGuid);
    MotionMaster* const motion = actor ? actor->GetMotionMaster() : nullptr;
    MovementGenerator const* current = motion && !motion->empty()
        ? motion->GetCurrent() : nullptr;
    ChaseMovementGenerator<Player> const* chase =
        current && current->GetMovementGeneratorType() == CHASE_MOTION_TYPE
            ? static_cast<ChaseMovementGenerator<Player> const*>(current) : nullptr;
    Unit* const staleTarget = chase ? chase->GetTarget() : nullptr;
    Unit* const liveVictim = actor ? actor->GetVictim() : nullptr;
    PartyBotEngine::Guid const liveVictimGuid = liveVictim
        ? liveVictim->GetObjectGuid().GetRawValue() : 0;
    if (!actor || !map || !motion || !chase || !staleTarget ||
        !actor->IsInWorld() || !actor->IsAlive() ||
        !actorIdentity.online || !actorIdentity.alive || !actorIdentity.guid ||
        actor->GetObjectGuid().GetRawValue() != actorIdentity.guid ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actor->GetMap() != map || staleTarget->GetMap() != map ||
        actor->GetMapId() != actorIdentity.mapId ||
        actor->GetInstanceId() != actorIdentity.instanceId ||
        map->GetId() != actorIdentity.mapId ||
        map->GetInstanceId() != actorIdentity.instanceId ||
        liveVictimGuid != expectedVictimGuid ||
        staleTarget->GetObjectGuid() != expected ||
        staleTarget->GetMapId() != actorIdentity.mapId ||
        staleTarget->GetInstanceId() != actorIdentity.instanceId ||
        chase->GetTarget() != staleTarget)
    {
        CoreCommandResult failed;
        failed.result = ActionResult::Impossible;
        failed.reason = "stop_stale_chase_live_generator_mismatch";
        return failed;
    }

    Unit* const victimBefore = actor->GetVictim();
    ObjectGuid const selectionBefore = actor->GetSelectionGuid();
    ObjectGuid const targetGuidBefore = actor->GetTargetGuid();
    bool const combatBefore = actor->IsInCombat();
    bool const meleeBefore = actor->HasUnitState(UNIT_STATE_MELEE_ATTACKING);
    uint32 const healthBefore = actor->GetHealth();
    Powers const powerType = actor->GetPowerType();
    uint32 const powerBefore = actor->GetPower(powerType);
    uint32 const staleHealthBefore = staleTarget->GetHealth();
    float const staleThreatBefore = staleTarget->GetThreatManager().getThreat(actor);
    bool const staleAttackerBefore =
        std::find(staleTarget->GetAttackers().begin(), staleTarget->GetAttackers().end(), actor) !=
        staleTarget->GetAttackers().end();
    uint32 const victimHealthBefore = victimBefore ? victimBefore->GetHealth() : 0;
    float const victimThreatBefore = victimBefore
        ? victimBefore->GetThreatManager().getThreat(actor) : 0.0f;
    bool const victimAttackerBefore = victimBefore &&
        std::find(victimBefore->GetAttackers().begin(), victimBefore->GetAttackers().end(), actor) !=
        victimBefore->GetAttackers().end();
    Spell* spellsBefore[CURRENT_MAX_SPELL] = {};
    for (uint32 spellIndex = 0; spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
        spellsBefore[spellIndex] = actor->GetCurrentSpell(CurrentSpellTypes(spellIndex));

    // Movement-only cleanup: preserve the live victim and all combat state.
    motion->MovementExpired(false);

    bool staleChaseRemains = false;
    bool targetedMovementRemains = false;
    for (MotionMaster::const_iterator it = motion->begin(); it != motion->end(); ++it)
    {
        if (*it == current)
            staleChaseRemains = true;
        MovementGeneratorType const type = (*it)->GetMovementGeneratorType();
        targetedMovementRemains |= type == CHASE_MOTION_TYPE || type == FOLLOW_MOTION_TYPE;
    }
    bool spellsPreserved = true;
    for (uint32 spellIndex = 0; spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
        spellsPreserved = spellsPreserved &&
            actor->GetCurrentSpell(CurrentSpellTypes(spellIndex)) == spellsBefore[spellIndex];
    bool const staleAttackerAfter =
        std::find(staleTarget->GetAttackers().begin(), staleTarget->GetAttackers().end(), actor) !=
        staleTarget->GetAttackers().end();
    bool const victimStatePreserved = !victimBefore ||
        (victimBefore->GetHealth() == victimHealthBefore &&
         std::fabs(victimBefore->GetThreatManager().getThreat(actor) - victimThreatBefore) <= 0.001f &&
         (std::find(victimBefore->GetAttackers().begin(), victimBefore->GetAttackers().end(), actor) !=
          victimBefore->GetAttackers().end()) == victimAttackerBefore);
    bool const statePreserved =
        actor->GetVictim() == victimBefore &&
        actor->GetSelectionGuid() == selectionBefore &&
        actor->GetTargetGuid() == targetGuidBefore &&
        actor->IsInCombat() == combatBefore &&
        actor->HasUnitState(UNIT_STATE_MELEE_ATTACKING) == meleeBefore &&
        actor->GetHealth() == healthBefore &&
        actor->GetPower(powerType) == powerBefore &&
        staleTarget->GetHealth() == staleHealthBefore &&
        std::fabs(staleTarget->GetThreatManager().getThreat(actor) - staleThreatBefore) <= 0.001f &&
        staleAttackerAfter == staleAttackerBefore && victimStatePreserved && spellsPreserved;
    bool const movementStopped = !staleChaseRemains && !targetedMovementRemains &&
        motion->GetCurrentMovementGeneratorType() != CHASE_MOTION_TYPE &&
        !actor->HasUnitState(UNIT_STATE_CHASE | UNIT_STATE_CHASE_MOVE |
                             UNIT_STATE_FOLLOW | UNIT_STATE_FOLLOW_MOVE);
    bool const stopped = movementStopped && statePreserved;
    CoreCommandResult result;
    result.result = stopped ? ActionResult::Success : ActionResult::Failed;
    result.reason = stopped
        ? "stop_stale_chase_expired_targeted_generators_preserving_combat"
        : "stop_stale_chase_expiry_postcondition_failed";
    return result;
}

PartyBotEngine::CoreCommandResult PartyBotAI::InspectStopFollowing(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid expectedFollowTargetGuid) const
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    auto reject = [](ActionResult result, char const* reason) { CoreCommandResult value; value.result=result; value.reason=reason; return value; };
    Player* const actor=me;
    MotionMaster* const motion=actor?actor->GetMotionMaster():nullptr;
    Map* const map=actor?actor->GetMap():nullptr;
    if(!actor||!motion||!map||!actor->IsInWorld()||!actor->IsAlive()||
       !actorIdentity.online||!actorIdentity.alive||!actorIdentity.guid||
       actorIdentity.guid!=actor->GetObjectGuid().GetRawValue()||
       !expectedFollowTargetGuid||expectedFollowTargetGuid==actorIdentity.guid)
        return reject(ActionResult::Impossible,"stop_following_actor_or_snapshot_invalid");
    if(actorIdentity.botMapId!=actorIdentity.mapId||
       actorIdentity.botInstanceId!=actorIdentity.instanceId||
       actor->GetMapId()!=actorIdentity.mapId||
       actor->GetInstanceId()!=actorIdentity.instanceId||
       map->GetId()!=actorIdentity.mapId||
       map->GetInstanceId()!=actorIdentity.instanceId)
        return reject(ActionResult::Impossible,"stop_following_snapshot_map_context_invalid");
    FollowMovementGenerator<Player> const* follow=GetCurrentPartyBotFollow(actor);
    if(!follow)
        return reject(ActionResult::Useless,"stop_following_not_currently_following");
    Unit* const target=follow->GetTarget();
    if(!target||!target->IsInWorld()||target->GetMap()!=map||
       target->GetMapId()!=actorIdentity.mapId||
       target->GetInstanceId()!=actorIdentity.instanceId)
        return reject(ActionResult::Impossible,"stop_following_live_target_unavailable");
    if(target->GetObjectGuid().GetRawValue()!=expectedFollowTargetGuid)
        return reject(ActionResult::Impossible,"stop_following_live_target_mismatch");
    return reject(ActionResult::Success,"stop_following_live_preflight_passed");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartStopFollowing(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    PartyBotEngine::Guid expectedFollowTargetGuid)
{
    using PartyBotEngine::ActionResult;
    using PartyBotEngine::CoreCommandResult;
    CoreCommandResult const preflight=InspectStopFollowing(actorIdentity,expectedFollowTargetGuid);
    if(preflight.result!=ActionResult::Success)return preflight;
    Player* const actor=me;
    MotionMaster* const motion=actor?actor->GetMotionMaster():nullptr;
    FollowMovementGenerator<Player> const* follow=GetCurrentPartyBotFollow(actor);
    Unit* const target=follow?follow->GetTarget():nullptr;
    if(!actor||!motion||!follow||!target||!target->IsInWorld()||
       target->GetMap()!=actor->GetMap()||
       target->GetMapId()!=actorIdentity.mapId||
       target->GetInstanceId()!=actorIdentity.instanceId||
       target->GetObjectGuid().GetRawValue()!=expectedFollowTargetGuid){
        CoreCommandResult failed;failed.result=ActionResult::Failed;
        failed.reason="stop_following_live_target_lost_before_command";return failed;
    }
    motion->MovementExpired(false);
    bool followGeneratorRemains=false;
    for(MotionMaster::const_iterator it=motion->begin();it!=motion->end();++it)
        if((*it)->GetMovementGeneratorType()==FOLLOW_MOTION_TYPE){followGeneratorRemains=true;break;}
    bool const followStateCleared=!actor->HasUnitState(UNIT_STATE_FOLLOW|UNIT_STATE_FOLLOW_MOVE);
    bool const stopped=!followGeneratorRemains&&followStateCleared;
    if(stopped){m_currentFollowTargetGuid=0;m_currentFollowFormationSlot=0xff;}
    CoreCommandResult result;result.result=stopped?ActionResult::Success:ActionResult::Failed;
    result.reason=stopped?"stop_following_stopped":"stop_following_postcondition_failed";
    return result;
}

bool PartyBotAI::CopyFollowMovementObservation(
    PartyBotEngine::Guid& targetGuid, std::uint8_t& formationSlot)
{
    targetGuid = 0;
    formationSlot = 0xff;
    FollowMovementGenerator<Player> const* follow =
        GetCurrentPartyBotFollow(me);
    if (!me || !me->IsInWorld() || !follow)
    {
        m_currentFollowTargetGuid = 0;
        m_currentFollowFormationSlot = 0xff;
        return false;
    }

    Unit* const target = follow->GetTarget();
    Map* const map = me->GetMap();
    if (!target || !map || !target->IsInWorld() ||
        target->GetMap() != map || target->GetMapId() != map->GetId() ||
        target->GetInstanceId() != map->GetInstanceId())
    {
        m_currentFollowTargetGuid = 0;
        m_currentFollowFormationSlot = 0xff;
        return false;
    }

    targetGuid = target->GetObjectGuid().GetRawValue();
    if (m_currentFollowTargetGuid == targetGuid)
        formationSlot = m_currentFollowFormationSlot;
    else
    {
        m_currentFollowTargetGuid = 0;
        m_currentFollowFormationSlot = 0xff;
    }
    return true;
}

char const* PartyBotAI::GetDpsMainTankAssistPreflightRejectionReason(
    PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
    std::uint32_t expectedGroupId,
    PartyBotEngine::Guid mainTankGuid,
    PartyBotEngine::Guid targetGuid) const
{
    if (!me || !me->IsInWorld() || !me->IsAlive() ||
        !actorIdentity.guid || !actorIdentity.online || !actorIdentity.alive ||
        actorIdentity.guid != me->GetObjectGuid().GetRawValue() ||
        !mainTankGuid || !targetGuid)
        return "dps_assist_main_tank_live_context_invalid";
    Map* const map = me->GetMap();
    Group* const group = me->GetGroup();
    if (!map || !group || group->isBGGroup() || !expectedGroupId ||
        group->GetId() != expectedGroupId ||
        actorIdentity.botMapId != actorIdentity.mapId ||
        actorIdentity.botInstanceId != actorIdentity.instanceId ||
        actorIdentity.mapId != map->GetId() ||
        actorIdentity.instanceId != map->GetInstanceId() ||
        me->GetMapId() != actorIdentity.mapId ||
        me->GetInstanceId() != actorIdentity.instanceId ||
        !group->IsMember(me->GetObjectGuid()))
        return "dps_assist_main_tank_group_context_invalid";
    ObjectGuid const expectedMainTank(mainTankGuid);
    if (group->GetMainTankGuid() != expectedMainTank)
        return "dps_assist_main_tank_changed";
    Unit* const mainTankUnit = map->GetUnit(expectedMainTank);
    Player* const mainTank = mainTankUnit ? mainTankUnit->ToPlayer() : nullptr;
    if (!mainTank || !mainTank->IsInWorld() || !mainTank->IsAlive() ||
        mainTank->GetMap() != map ||
        mainTank->GetMapId() != actorIdentity.mapId ||
        mainTank->GetInstanceId() != actorIdentity.instanceId ||
        mainTank->GetGroup() != group || !group->IsMember(expectedMainTank))
        return "dps_assist_main_tank_unavailable";
    ObjectGuid const expectedTarget(targetGuid);
    Unit* const target = map->GetUnit(expectedTarget);
    if (!target || !target->IsInWorld() || !target->IsAlive() ||
        target->GetMap() != map ||
        target->GetMapId() != actorIdentity.mapId ||
        target->GetInstanceId() != actorIdentity.instanceId)
        return "dps_assist_main_tank_target_unavailable";
    if (mainTank->GetVictim() != target)
        return "dps_assist_main_tank_target_changed";
    return nullptr;
}

PartyBotEngine::ItemUseId PartyBotAI::OnItemUsePreparing(
    uint64 itemGuid, uint32 itemEntry, uint32 itemCount,
    uint8 bagIndex, uint8 itemSlot, uint8 requestedSpellSlot)
{
    if (!me || !itemGuid || !itemEntry)
        return {};

    PartyBotEngine::ItemUseRequestDescriptor request;
    request.actionId = m_activeEngineActionId;
    request.encounterId = m_activeEngineActionEncounterId;
    request.actorGuid = me->GetObjectGuid().GetRawValue();
    request.itemGuid = itemGuid;
    request.itemEntry = itemEntry;
    request.bagIndex = bagIndex;
    request.itemSlot = itemSlot;
    request.requestedSpellSlot = requestedSpellSlot;
    request.itemCountBefore = itemCount;
    request.startedAtMs = WorldTimer::getMSTime();
    request.lifetimeMs = 15000;

    PartyBotEngine::ItemUseId itemUseId{};
    if (m_partyBotEngine.BeginItemUse(request, itemUseId) !=
        PartyBotEngine::ItemUseTrackerResult::Accepted)
        return {};
    m_partyBotEngine.InvalidateDecisionState();
    return itemUseId;
}

PartyBotEngine::ItemUseChildId PartyBotAI::OnItemUseChildPreparing(
    PartyBotEngine::ItemUseId itemUseId, uint8 slotIndex, uint32 spellId, bool triggered)
{
    PartyBotEngine::ItemUseChildId childId{};
    if (m_partyBotEngine.RegisterItemUseChild(
            itemUseId, slotIndex, spellId, triggered, childId) !=
        PartyBotEngine::ItemUseTrackerResult::Accepted)
        return {};
    return childId;
}

void PartyBotAI::OnItemUseSlotSkipped(PartyBotEngine::ItemUseId itemUseId, uint8 slotIndex)
{
    m_partyBotEngine.MarkItemUseSlotSkipped(itemUseId, slotIndex);
}

void PartyBotAI::OnItemUseDispatchComplete(PartyBotEngine::ItemUseId itemUseId)
{
    m_partyBotEngine.CloseItemUseDispatch(itemUseId, WorldTimer::getMSTime());
}

void PartyBotAI::OnItemUseChildFinished(
    PartyBotEngine::ItemUseId itemUseId, PartyBotEngine::ItemUseChildId childId, uint32 /*spellId*/,
    bool success, bool interrupted)
{
    PartyBotEngine::ItemUseChildStatus status =
        interrupted ? PartyBotEngine::ItemUseChildStatus::Interrupted :
        success ? PartyBotEngine::ItemUseChildStatus::Succeeded :
                  PartyBotEngine::ItemUseChildStatus::Failed;
    m_partyBotEngine.RecordItemUseChildTerminal(
        itemUseId, childId, status, WorldTimer::getMSTime());
    m_partyBotEngine.InvalidateDecisionState();
}

void PartyBotAI::OnItemUseMutation(
    PartyBotEngine::ItemUseId itemUseId, PartyBotEngine::ItemUseChildId childId, uint64 itemGuid, uint32 itemEntry,
    uint8 kind, uint8 phase, uint8 slotIndex, uint32 beforeCount,
    uint32 afterCount, int32 beforeCharges, int32 afterCharges,
    bool itemExistsAfter)
{
    PartyBotEngine::ItemUseMutationEvent event;
    event.itemUseId = itemUseId;
    event.childId = childId;
    event.itemGuid = itemGuid;
    event.itemEntry = itemEntry;
    event.kind = static_cast<PartyBotEngine::ItemUseMutationKind>(kind);
    event.phase = static_cast<PartyBotEngine::ItemUseMutationPhase>(phase);
    event.slotIndex = slotIndex;
    event.beforeCount = beforeCount;
    event.afterCount = afterCount;
    event.beforeCharges = beforeCharges;
    event.afterCharges = afterCharges;
    event.itemExistsAfter = itemExistsAfter;
    event.occurredAtMs = WorldTimer::getMSTime();
    m_partyBotEngine.RecordItemUseMutation(event);
    m_partyBotEngine.InvalidateDecisionState();
}

bool PartyBotAI::BindPointMovementRequest(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid actorGuid, PartyBotEngine::ActionId actionId,
    std::uint64_t encounterId, std::uint64_t requestIdentity,
    std::uint32_t pointId, float arrivalTolerance)
{
    Map* const map = me ? me->GetMap() : nullptr;
    if (!me || !map || !actorGuid || actorGuid != me->GetObjectGuid().GetRawValue() ||
        context.bot.guid != actorGuid || !actionId || !encounterId ||
        !requestIdentity || !pointId || !std::isfinite(arrivalTolerance) ||
        arrivalTolerance <= 0.0f ||
        m_activeEngineActionId != actionId ||
        m_activeEngineActionEncounterId != encounterId ||
        (m_activeEngineActionTargetGuid &&
         m_activeEngineActionTargetGuid != actorGuid) ||
        m_activeEngineActionSpellId || m_activeEngineActionSpellBound ||
        m_pendingPointMovementRequests.size() >= 16 ||
        m_pendingPointMovementRequests.find(requestIdentity) !=
            m_pendingPointMovementRequests.end() ||
        !context.coordinator.HasActiveEncounter() ||
        context.coordinator.GetEncounterId() != encounterId ||
        context.snapshot.mapId != map->GetId() ||
        context.snapshot.instanceId != map->GetInstanceId() ||
        context.bot.mapId != map->GetId() ||
        context.bot.instanceId != map->GetInstanceId() ||
        !me->IsInWorld() || !me->IsAlive())
        return false;

    PendingPointMovementRequest request;
    request.actionId = actionId;
    request.encounterId = encounterId;
    request.pointId = pointId;
    request.arrivalTolerance = arrivalTolerance;
    request.mapId = map->GetId();
    request.instanceId = map->GetInstanceId();
    request.mapLifetimeGeneration = map->GetLifetimeGeneration();
    request.ownerBindingGeneration = me->GetMapBindingGeneration();
    m_pendingPointMovementRequests.emplace(requestIdentity, request);
    return true;
}

void PartyBotAI::ClearPendingPointMovementRequest()
{
    m_pendingPointMovementRequests.clear();
}

void PartyBotAI::CancelPointMovementRequest(std::uint64_t requestIdentity)
{
    if (requestIdentity)
        m_pendingPointMovementRequests.erase(requestIdentity);
}

bool PartyBotAI::OwnsPointMovementRequest(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid actorGuid, std::uint64_t requestIdentity,
    std::uint32_t pointId) const
{
    if (!me || !requestIdentity || !pointId || !actorGuid ||
        actorGuid != me->GetObjectGuid().GetRawValue() ||
        context.bot.guid != actorGuid || !me->IsInWorld() || !me->IsAlive())
        return false;
    auto const it = m_pendingPointMovementRequests.find(requestIdentity);
    if (it == m_pendingPointMovementRequests.end() || it->second.pointId != pointId)
        return false;
    Map* const map = me->GetMap();
    PendingPointMovementRequest const& request = it->second;
    return map && me->GetMapBindingGeneration() == request.ownerBindingGeneration &&
        map->GetId() == request.mapId &&
        map->GetInstanceId() == request.instanceId &&
        map->GetLifetimeGeneration() == request.mapLifetimeGeneration &&
        context.snapshot.mapId == request.mapId &&
        context.snapshot.instanceId == request.instanceId &&
        context.bot.mapId == request.mapId &&
        context.bot.instanceId == request.instanceId &&
        context.coordinator.HasActiveEncounter() &&
        context.coordinator.GetEncounterId() == request.encounterId;
}


PartyBotEngine::CoreCommandResult PartyBotAI::InspectStopPointMovement(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid actorGuid, std::uint64_t requestIdentity,
    std::uint32_t pointId) const
{
    auto reject = [](PartyBotEngine::ActionResult result, char const* reason)
    {
        PartyBotEngine::CoreCommandResult value;
        value.result = result;
        value.reason = reason;
        return value;
    };

    Map* const map = me ? me->GetMap() : nullptr;
    if (!me || !map || !actorGuid || actorGuid != me->GetObjectGuid().GetRawValue() ||
        context.bot.guid != actorGuid || !me->IsInWorld() || !me->IsAlive() ||
        context.snapshot.mapId != map->GetId() ||
        context.snapshot.instanceId != map->GetInstanceId() ||
        context.bot.mapId != map->GetId() ||
        context.bot.instanceId != map->GetInstanceId())
        return reject(PartyBotEngine::ActionResult::Impossible,
                      "stop_point_movement_actor_or_snapshot_invalid");

    if (!requestIdentity || !pointId ||
        !OwnsPointMovementRequest(context, actorGuid, requestIdentity, pointId))
        return reject(PartyBotEngine::ActionResult::Impossible,
                      "stop_point_movement_request_not_owned");

    if (context.coordinator.GetEncounterMapId() != context.snapshot.mapId ||
        context.coordinator.GetEncounterInstanceId() != context.snapshot.instanceId)
        return reject(PartyBotEngine::ActionResult::Impossible,
                      "stop_point_movement_encounter_scope_mismatch");

    MotionMaster* const motion = me->GetMotionMaster();
    MovementGenerator const* const current = motion ? motion->GetCurrent() : nullptr;
    if (!current || current->GetMovementGeneratorType() != POINT_MOTION_TYPE)
        return reject(PartyBotEngine::ActionResult::Useless,
                      "stop_point_movement_no_current_point_generator");

    PointMovementGenerator<Player> const* const point =
        static_cast<PointMovementGenerator<Player> const*>(current);
    if (!point->GetRuntimeRequestIdentity() ||
        point->GetRuntimeRequestIdentity() != requestIdentity ||
        point->GetPointId() != pointId)
        return reject(PartyBotEngine::ActionResult::Impossible,
                      "stop_point_movement_live_generator_identity_mismatch");

    return reject(PartyBotEngine::ActionResult::Success,
                  "stop_point_movement_live_generator_matches_snapshot");
}

PartyBotEngine::CoreCommandResult PartyBotAI::StartStopPointMovement(
    PartyBotEngine::CoreCommandContext const& context,
    PartyBotEngine::Guid actorGuid, std::uint64_t requestIdentity,
    std::uint32_t pointId)
{
    PartyBotEngine::CoreCommandResult const preflight =
        InspectStopPointMovement(context, actorGuid, requestIdentity, pointId);
    if (preflight.result != PartyBotEngine::ActionResult::Success)
        return preflight;

    Map* const map = me ? me->GetMap() : nullptr;
    if (!me || !map || me->GetObjectGuid().GetRawValue() != actorGuid)
    {
        PartyBotEngine::CoreCommandResult failed;
        failed.result = PartyBotEngine::ActionResult::Failed;
        failed.reason = "stop_point_movement_actor_lost_before_command";
        return failed;
    }

    MotionMaster* const motion = me->GetMotionMaster();
    MovementGenerator const* const current = motion ? motion->GetCurrent() : nullptr;
    if (!current || current->GetMovementGeneratorType() != POINT_MOTION_TYPE)
    {
        PartyBotEngine::CoreCommandResult failed;
        failed.result = PartyBotEngine::ActionResult::Useless;
        failed.reason = "stop_point_movement_no_current_point_generator";
        return failed;
    }

    PointMovementGenerator<Player> const* const point =
        static_cast<PointMovementGenerator<Player> const*>(current);
    if (point->GetRuntimeRequestIdentity() != requestIdentity ||
        point->GetPointId() != pointId)
    {
        PartyBotEngine::CoreCommandResult failed;
        failed.result = PartyBotEngine::ActionResult::Impossible;
        failed.reason = "stop_point_movement_live_generator_identity_mismatch";
        return failed;
    }

    ObjectGuid const selectionBefore = me->GetSelectionGuid();
    ObjectGuid const targetBefore = me->GetTargetGuid();
    Unit* const victimBefore = me->GetVictim();
    bool const combatBefore = me->IsInCombat();
    uint32 const healthBefore = me->GetHealth();
    Powers const powerType = me->GetPowerType();
    uint32 const powerBefore = me->GetPower(powerType);
    Spell* currentSpellsBefore[CURRENT_MAX_SPELL] = {};
    for (uint32 spellIndex = 0; spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
        currentSpellsBefore[spellIndex] =
            me->GetCurrentSpell(CurrentSpellTypes(spellIndex));

    // Core owns expiry, deferred deletion during MotionMaster updates, and
    // the correlated Interrupted terminal emitted by PointMovementGenerator.
    motion->MovementExpired(false);

    bool expectedGeneratorStillActive = false;
    for (MotionMaster::const_iterator it = motion->begin(); it != motion->end(); ++it)
    {
        if ((*it)->GetMovementGeneratorType() != POINT_MOTION_TYPE)
            continue;
        PointMovementGenerator<Player> const* const activePoint =
            static_cast<PointMovementGenerator<Player> const*>(*it);
        if (activePoint->GetRuntimeRequestIdentity() == requestIdentity &&
            activePoint->GetPointId() == pointId)
        {
            expectedGeneratorStillActive = true;
            break;
        }
    }

    bool spellsPreserved = true;
    for (uint32 spellIndex = 0; spellIndex < CURRENT_MAX_SPELL; ++spellIndex)
        spellsPreserved = spellsPreserved &&
            me->GetCurrentSpell(CurrentSpellTypes(spellIndex)) ==
                currentSpellsBefore[spellIndex];

    bool const actorStatePreserved =
        me->GetSelectionGuid() == selectionBefore &&
        me->GetTargetGuid() == targetBefore &&
        me->GetVictim() == victimBefore &&
        me->IsInCombat() == combatBefore &&
        me->GetHealth() == healthBefore &&
        me->GetPower(powerType) == powerBefore &&
        spellsPreserved;

    bool const stopped = !expectedGeneratorStillActive && actorStatePreserved;
    PartyBotEngine::CoreCommandResult result;
    result.result = stopped ? PartyBotEngine::ActionResult::Success
                            : PartyBotEngine::ActionResult::Failed;
    result.reason = stopped
        ? "stop_point_movement_expired_matching_engine_generator"
        : "stop_point_movement_expiry_postcondition_failed";
    return result;
}

void PartyBotAI::OnPointMovementFinished(
    std::uint64_t requestIdentity, std::uint32_t pointId,
    bool naturalCompletion, float finalDistance)
{
    if (!requestIdentity)
        return;
    auto const it = m_pendingPointMovementRequests.find(requestIdentity);
    if (it == m_pendingPointMovementRequests.end() ||
        it->second.pointId != pointId)
        return;

    PendingPointMovementRequest const request = it->second;
    m_pendingPointMovementRequests.erase(it);

    // The Core request may finish during detach/rebind or after the Map lifetime
    // was retired. Never turn that stale callback into an Engine terminal.
    Map* const map = me ? me->GetMap() : nullptr;
    if (!me || !map ||
        me->GetMapBindingGeneration() != request.ownerBindingGeneration ||
        map->GetId() != request.mapId ||
        map->GetInstanceId() != request.instanceId ||
        map->GetLifetimeGeneration() != request.mapLifetimeGeneration)
        return;

    PartyBotEngine::PointMovementTerminalEvent event;
    event.actionId = request.actionId;
    event.encounterId = request.encounterId;
    event.moverGuid = me->GetObjectGuid().GetRawValue();
    event.pointId = pointId;
    event.status = !naturalCompletion
        ? PartyBotEngine::PointMovementTerminalStatus::Interrupted
        : (std::isfinite(finalDistance) && finalDistance <= request.arrivalTolerance
            ? PartyBotEngine::PointMovementTerminalStatus::Reached
            : PartyBotEngine::PointMovementTerminalStatus::Failed);
    event.occurredAtMs = WorldTimer::getMSTime();
    event.finalDistance = finalDistance;
    m_partyBotEngine.InvalidateDecisionState();
    m_partyBotEngine.NotifyPointMovementTerminal(event);
}

void PartyBotAI::OnEngineActionEvent(
    PartyBotEngine::DecisionContext const& context,
    PartyBotEngine::EngineActionTraceEvent const& event)
{
    if (event.stage == PartyBotEngine::EngineActionTraceStage::Attempt)
    {
        m_activeEngineActionId = event.actionId;
        m_activeEngineActionEncounterId = context.coordinator.GetEncounterId();
        m_activeEngineActionTargetGuid = event.targetGuid;
        m_activeEngineActionSpellId = event.spellId;
        m_activeEngineActionSpellBound = false;
        return;
    }

    if (m_activeEngineActionId != event.actionId)
        return;

    if (m_pendingGroupRaidCoreActionId == event.actionId &&
        !m_pendingGroupRaidActionSpellBound)
        ClearPendingGroupRaidAction();
    if (m_pendingDirectDamageActionId == event.actionId &&
        !m_activeEngineActionSpellBound)
        ClearPendingDirectDamageAction();
    if (m_pendingCrowdControlActionId == event.actionId &&
        !m_pendingCrowdControlSpellBound)
    {
        context.coordinator.ReleaseReservation(
            PartyBotEngine::ReservationType::CrowdControl,
            m_pendingCrowdControlTargetGuid,
            me ? me->GetObjectGuid().GetRawValue() : 0u,
            m_pendingCrowdControlActionId, m_pendingCrowdControlSpellId);
        ClearPendingCrowdControlAction();
    }

    // A Core cast can be rejected before Spell::prepare creates/binds a root
    // Spell object. Do not leave that unbound action in the one-slot pending
    // cast correlation state, or it could mask a later successful cast.
    if (m_pendingCastTraceActionId == event.actionId &&
        !m_pendingCastTraceSpellBound)
    {
        m_pendingCastTraceActionId = 0;
        m_pendingCastTraceEncounterId = 0;
        m_pendingCastTraceTargetGuid = 0;
        m_pendingCastTraceSpellId = 0;
        m_pendingCastTraceSpellBound = false;
    }

    // A prepared Spell owns a copy of this ID and may finish asynchronously.
    // Clearing only the active dispatch slot allows a later movement action
    // without losing the in-flight spell's terminal correlation.
    m_activeEngineActionId = 0;
    m_activeEngineActionEncounterId = 0;
    m_activeEngineActionTargetGuid = 0;
    m_activeEngineActionSpellId = 0;
    m_activeEngineActionSpellBound = false;
}

void PartyBotAI::OnAliveStateChanged(bool wasAlive, bool isAlive)
{
    if (!me || wasAlive == isAlive)
        return;
    // Death invalidates every deferred intent owned by this Bot, not just
    // cached values. Another party member may be the first AI to observe the
    // shared wipe transition, so each Bot must clear its own pending queue and
    // asynchronous continuations from the Core alive-state callback.
    if (isAlive)
        m_partyBotEngine.InvalidateDecisionState();
    else
    {
        ClearPendingDirectDamageAction();
        ClearPendingCrowdControlAction();
        m_partyBotEngine.ResetDecisionState();
        // Release this Bot's own reservations immediately on its map thread.
        // Do not mutate a retained coordinator from a different Map after a
        // teleport; the destination shard will be reacquired on its next tick.
        if (m_partyCoordinator &&
            m_partyCoordinatorMapId == me->GetMapId() &&
            m_partyCoordinatorInstanceId == me->GetInstanceId())
        {
            PartyBotEngine::Guid const deceasedGuid = me->GetObjectGuid().GetRawValue();
            // A dead member cannot receive a pending heal. Clear reservations
            // targeting it across all healer owners before releasing this Bot's
            // own rows; another healer may have reserved the same target.
            m_partyCoordinator->ReleaseReservationsForTarget(deceasedGuid);
            m_partyCoordinator->ReleaseOwner(deceasedGuid);
        }
    }

    if (!m_decisionTrace.IsEnabled() || !m_partyCoordinator ||
        !m_partyCoordinator->HasActiveEncounter())
        return;

    uint32 const mapId = me->GetMapId();
    uint32 const instanceId = me->GetInstanceId();
    if (m_partyCoordinatorMapId != mapId ||
        m_partyCoordinatorInstanceId != instanceId ||
        m_partyCoordinator->GetEncounterMapId() != mapId ||
        m_partyCoordinator->GetEncounterInstanceId() != instanceId)
        return;

    uint32 const elapsedMs = m_partyCoordinator->GetEncounterElapsedMs(WorldTimer::getMSTime());
    uint64 const encounterId = m_partyCoordinator->GetEncounterId();
    if (!AdmitPartyEncounterTrace(m_decisionTrace, me, *m_partyCoordinator,
            encounterId, m_partyCoordinator->GetEncounterGroupId(), mapId,
            instanceId, elapsedMs,
            PartyBotEngine::EncounterTraceEventClass::Important))
        return;
    uint32 const sequence = m_partyCoordinator->NextEncounterSequence();
    m_decisionTrace.RecordEncounterAliveState(
        me, m_partyCoordinator->GetEncounterGroupId(), mapId, instanceId,
        m_partyCoordinator->GetEncounterId(), sequence,
        m_partyCoordinator->GetEncounterElapsedMs(WorldTimer::getMSTime()),
        wasAlive, isAlive);
}

void PartyBotAI::OnDamageTaken(uint64 attackerGuid, uint32 damage,
                                  uint32 healthBefore, uint32 healthAfter,
                                  uint32 spellId, uint8 damageType)
{
    if (!me || !damage || healthBefore <= healthAfter)
        return;
    m_partyBotEngine.InvalidateDecisionState();
    if (!m_decisionTrace.IsEnabled() || !m_partyCoordinator ||
        !m_partyCoordinator->HasActiveEncounter())
        return;

    uint32 const mapId = me->GetMapId();
    uint32 const instanceId = me->GetInstanceId();
    if (m_partyCoordinatorMapId != mapId ||
        m_partyCoordinatorInstanceId != instanceId ||
        m_partyCoordinator->GetEncounterMapId() != mapId ||
        m_partyCoordinator->GetEncounterInstanceId() != instanceId)
        return;

    uint64 const encounterId = m_partyCoordinator->GetEncounterId();
    uint32 const elapsedMs =
        m_partyCoordinator->GetEncounterElapsedMs(WorldTimer::getMSTime());
    if (!AdmitPartyEncounterTrace(m_decisionTrace, me, *m_partyCoordinator,
            encounterId, m_partyCoordinator->GetEncounterGroupId(), mapId,
            instanceId, elapsedMs,
            PartyBotEngine::EncounterTraceEventClass::Detail))
        return;
    uint32 const sequence = m_partyCoordinator->NextEncounterSequence();
    m_decisionTrace.RecordEncounterDamageTaken(
        me, m_partyCoordinator->GetEncounterGroupId(), mapId, instanceId,
        encounterId, sequence,
        m_partyCoordinator->GetEncounterElapsedMs(WorldTimer::getMSTime()),
        attackerGuid, damage, healthBefore, healthAfter, spellId, damageType);
}

bool PartyBotAI::CanUseCrowdControl(SpellEntry const* pSpellEntry, Unit* pTarget) const
{
    if (IsInDuel())
        return true;

    if (pSpellEntry->HasAuraInterruptFlag(AURA_INTERRUPT_DAMAGE_CANCELS) &&
        AreOthersOnSameTarget(pTarget->GetObjectGuid()))
        return false;

    if (pSpellEntry->HasSingleTargetAura())
    {
        auto const& singleAuras = me->GetSingleCastSpellTargets();
        if (singleAuras.find(pSpellEntry) != singleAuras.end())
            return false;
    }

    return true;
}

bool PartyBotAI::AttackStart(Unit* pVictim)
{
    m_isBuffing = false;

    if (me->IsMounted())
        me->RemoveSpellsCausingAura(SPELL_AURA_MOUNTED);

    uint64 const oldVictimGuid = me->GetVictim()
        ? me->GetVictim()->GetObjectGuid().GetRawValue() : 0;
    if (me->Attack(pVictim, true))
    {
        uint64 const newVictimGuid = me->GetVictim()
            ? me->GetVictim()->GetObjectGuid().GetRawValue() : 0;
        if (oldVictimGuid != newVictimGuid)
            m_partyBotEngine.InvalidateDecisionState();
        if (oldVictimGuid != newVictimGuid && m_decisionTrace.IsEnabled() &&
            m_partyCoordinator && m_partyCoordinator->HasActiveEncounter())
        {
            uint32 const mapId = me->GetMapId();
            uint32 const instanceId = me->GetInstanceId();
            if (m_partyCoordinatorMapId == mapId &&
                m_partyCoordinatorInstanceId == instanceId &&
                m_partyCoordinator->GetEncounterMapId() == mapId &&
                m_partyCoordinator->GetEncounterInstanceId() == instanceId)
            {
                uint64 const encounterId = m_partyCoordinator->GetEncounterId();
                uint32 const elapsedMs = m_partyCoordinator->GetEncounterElapsedMs(WorldTimer::getMSTime());
                if (AdmitPartyEncounterTrace(m_decisionTrace, me, *m_partyCoordinator,
                        encounterId, m_partyCoordinator->GetEncounterGroupId(), mapId,
                        instanceId, elapsedMs,
                        PartyBotEngine::EncounterTraceEventClass::Detail))
                {
                    uint32 const sequence = m_partyCoordinator->NextEncounterSequence();
                    m_decisionTrace.RecordEncounterTargetChange(
                        me, m_partyCoordinator->GetEncounterGroupId(), mapId, instanceId,
                        encounterId, sequence, elapsedMs,
                        oldVictimGuid, newVictimGuid, "legacy_attack_start");
                }
            }
        }

        BeginChasing(pVictim);
        return true;
    }

    return false;
}

Unit* PartyBotAI::GetMarkedTarget(RaidTargetIcon mark) const
{
    ObjectGuid targetGuid = me->GetGroup()->GetTargetWithIcon(mark);
    if (targetGuid.IsUnit())
        return me->GetMap()->GetUnit(targetGuid);

    return nullptr;
}

Unit* PartyBotAI::SelectAttackTarget(Player* pLeader) const
{
    if (IsInDuel())
    {
        if (me->m_duel->opponent && IsValidHostileTarget(me->m_duel->opponent))
            return me->m_duel->opponent;
    }
    else
    {
        // Stick to marked target in combat.
        if (me->IsInCombat() || pLeader->GetVictim())
        {
            for (auto markId : m_marksToFocus)
            {
                ObjectGuid targetGuid = me->GetGroup()->GetTargetWithIcon(markId);
                if (targetGuid.IsUnit())
                    if (Unit* pVictim = me->GetMap()->GetUnit(targetGuid))
                        if (IsValidHostileTarget(pVictim))
                            return pVictim;
            }
        }

        // Who is the leader attacking.
        if (Unit* pVictim = pLeader->GetVictim())
        {
            if (IsValidHostileTarget(pVictim))
                return pVictim;
        }
    }

    // Who is attacking me.
    for (const auto pAttacker : me->GetAttackers())
    {
        if (IsValidHostileTarget(pAttacker))
            return pAttacker;
    }

    if (!IsInDuel())
    {
        // Check if other group members are under attack.
        if (Unit* pPartyAttacker = SelectPartyAttackTarget())
            return pPartyAttacker;
    }

    // Assist pet if its in combat.
    if (Pet* pPet = me->GetPet())
    {
        if (Unit* pPetAttacker = pPet->GetAttackerForHelper())
            if (IsValidHostileTarget(pPetAttacker))
                return pPetAttacker;
    }

    return nullptr;
}

Unit* PartyBotAI::SelectPartyAttackTarget() const
{
    Group* pGroup = me->GetGroup();
    for (GroupReference* itr = pGroup->GetFirstMember(); itr != nullptr; itr = itr->next())
    {
        if (Player* pMember = itr->getSource())
        {
            // We already checked self.
            if (pMember == me)
                continue;

            for (const auto pAttacker : pMember->GetAttackers())
            {
                if (IsValidHostileTarget(pAttacker) &&
                    me->IsWithinDist(pAttacker, 50.0f))
                    return pAttacker;
            }
        }
    }

    return nullptr;
}

Player* PartyBotAI::SelectResurrectionTarget() const
{
    if (IsInDuel())
        return nullptr;

    Group* pGroup = me->GetGroup();
    for (GroupReference* itr = pGroup->GetFirstMember(); itr != nullptr; itr = itr->next())
    {
        if (Player* pMember = itr->getSource())
        {
            // Can't resurrect self.
            if (pMember == me)
                continue;

            if (pMember->GetDeathState() != CORPSE)
                continue;

            if (!me->IsWithinLOSInMap(pMember))
                continue;

            if (m_resurrectionSpell->IsTargetInRange(me, pMember))
                return pMember;
        }
    }

    return nullptr;
}

Player* PartyBotAI::SelectShieldTarget() const
{
    if (IsInDuel())
        return nullptr;

    Group* pGroup = me->GetGroup();
    for (GroupReference* itr = pGroup->GetFirstMember(); itr != nullptr; itr = itr->next())
    {
        if (Player* pMember = itr->getSource())
        {
            // We already checked self.
            if (pMember == me)
                continue;

            if ((pMember->GetHealthPercent() < 90.0f) &&
                !pMember->GetAttackers().empty() &&
                !pMember->IsImmuneToMechanic(MECHANIC_SHIELD))
                return pMember;
        }
    }

    return nullptr;
}

bool PartyBotAI::CrowdControlMarkedTargets()
{
    SpellEntry const* pSpellEntry = GetCrowdControlSpell();
    if (!pSpellEntry)
        return false;

    for (auto mark : m_marksToCC)
    {
        if (Unit* pTarget = GetMarkedTarget(mark))
        {
            if (!pTarget->HasUnitState(UNIT_STATE_CAN_NOT_REACT_OR_LOST_CONTROL) &&
                IsValidHostileTarget(pTarget) && !AreOthersOnSameTarget(pTarget->GetObjectGuid()))
            {
                if (CanTryToCastSpell(pTarget, pSpellEntry))
                {
                    if (DoCastSpell(pTarget, pSpellEntry) == SPELL_CAST_OK)
                    {
                        me->ClearUnitState(UNIT_STATE_MELEE_ATTACKING);
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

void PartyBotAI::AddToPlayerGroup()
{
    Player* pPlayer = ObjectAccessor::FindPlayer(m_leaderGuid);
    if (!pPlayer)
        return;

    Group* group = pPlayer->GetGroup();
    if (!group)
    {
        group = new Group;
        // new group: if can't add then delete
        if (!group->Create(pPlayer->GetObjectGuid(), pPlayer->GetName()))
        {
            delete group;
            return;
        }
        sObjectMgr.AddGroup(group);
    }

    if (me->GetGroup() != group)
    {
        if (me->GetGroup())
            me->RemoveFromGroup();

        group->AddMember(me->GetObjectGuid(), me->GetName());
    }
}

void PartyBotAI::OnPacketReceived(WorldPacket const* packet)
{
    //printf("Bot received %s\n", LookupOpcodeName(packet->GetOpcode()));
    switch (packet->GetOpcode())
    {
        case SMSG_LEARNED_SPELL:
        case SMSG_SUPERCEDED_SPELL:
        case SMSG_REMOVED_SPELL:
        {
            if (m_initialized)
                m_resetSpellData = true;
            return;
        }
        case SMSG_DUEL_REQUESTED:
        {
            auto data = std::make_unique<WorldPackets::Duel::DuelAccepted>();
            data->playerGuid = me->GetObjectGuid();
            me->GetSession()->QueuePacket(std::move(data));
            return;
        }
        case SMSG_PARTYKILLLOG:
        {
            if (!me)
                return;

            if (Group const* pGroup = me->GetGroup())
            {
                if (pGroup->GetLootMethod() == ROUND_ROBIN ||
                    pGroup->GetLootMethod() == GROUP_LOOT ||
                    pGroup->GetLootMethod() == NEED_BEFORE_GREED)
                {
                    ObjectGuid victimGuid = *(((uint64*)(*packet).contents()) + 1);
                    if (Creature* pCreature = me->GetMap()->GetCreature(victimGuid))
                    {
                        pCreature->m_Events.AddLambdaEventAtOffset([pCreature, guid = me->GetGUID()]()
                        {
                            if (pCreature->loot.roundRobinPlayer == guid)
                            {
                                // unassign loot from bot so real players can loot
                                pCreature->loot.roundRobinPlayer = 0;
                                pCreature->ForceValuesUpdateAtIndex(UNIT_DYNAMIC_FLAGS);
                            }
                        }, 1);
                    }
                }
            }
            
            return;
        }
    }

    CombatBotBaseAI::OnPacketReceived(packet);
}

void PartyBotAI::OnMapLeave(uint32 mapId, uint32 instanceId)
{
    ClearPendingPointMovementRequest();
    m_currentFollowTargetGuid = 0;
    m_currentFollowFormationSlot = 0xff;
    m_partyBotEngine.ExpireAllItemUses(WorldTimer::getMSTime());
    if (!me || !m_partyCoordinator ||
        m_partyCoordinatorMapId != mapId ||
        m_partyCoordinatorInstanceId != instanceId)
        return;

    // This callback runs from Map::Remove on the source Map thread. Keep the
    // encounter alive while another PartyBotAI from this Group still belongs
    // to the old (map, instance) shard; the last bot leaving owns the close.
    bool anotherPartyBotRemains = false;
    Group* group = me->GetGroup();
    Map* map = me->GetMap();
    if (group && map)
    {
        for (Group::MemberSlotList::const_iterator itr = group->GetMemberSlots().begin();
             itr != group->GetMemberSlots().end(); ++itr)
        {
            if (itr->guid == me->GetObjectGuid())
                continue;

            Unit* unit = map->GetUnit(itr->guid);
            if (!unit || unit->GetTypeId() != TYPEID_PLAYER)
                continue;

            Player* member = static_cast<Player*>(unit);
            if (member->GetMapId() == mapId && member->GetInstanceId() == instanceId &&
                dynamic_cast<CombatBotBaseAI*>(member->AI()))
            {
                anotherPartyBotRemains = true;
                break;
            }
        }
    }

    // Keep the pending Group/Raid Core-action correlation across Map::Remove(false).
    // A live Root SpellEvent can survive a same-Player detach/re-add; its eventual
    // callback must still carry the predecessor MemberBindingGeneration so the
    // terminal path can fence it against any successor assignment for this GUID.
    m_partyBotEngine.ResetDecisionState();
    ClearPendingCrowdControlAction();
    PartyBotEngine::Guid const leavingGuid = me->GetObjectGuid().GetRawValue();
    // Reservations targeting this member are stale for every owner once the
    // target leaves the source shard. Heal rows are additive across Bots, so
    // ReleaseOwner alone cannot remove another healer's pending reservation.
    m_partyCoordinator->ReleaseReservationsForTarget(leavingGuid);
    m_partyCoordinator->ReleaseOwner(leavingGuid);
    if (!anotherPartyBotRemains && m_partyCoordinator->HasActiveEncounter())
    {
        uint32 const nowMs = WorldTimer::getMSTime();
        PartyBotEngine::EncounterTransition const transition =
            m_partyCoordinator->CloseEncounter(nowMs, "last_partybot_left_map");
        if (transition.kind == PartyBotEngine::EncounterTransitionKind::Ended &&
            m_decisionTrace.IsEnabled() &&
            m_partyCoordinator->TryAdmitEncounterTraceEvent(
                transition.encounterId, PartyBotEngine::EncounterTraceEventClass::Terminal) ==
                PartyBotEngine::EncounterTraceAdmission::Accepted)
            m_decisionTrace.RecordEncounterBoundary(
                me, "encounter_end", transition.groupId, transition.mapId,
                transition.instanceId, transition.encounterId, transition.sequence,
                transition.elapsedMs, transition.reason);
    }

    // Drop only this AI's reference. Any remaining bots keep the old shard alive
    // and will close it when the final bot leaves; a later return can reacquire it.
    m_partyCoordinator.reset();
    m_partyCoordinatorMapId = 0;
    m_partyCoordinatorInstanceId = 0;
}

void PartyBotAI::OnServerShutdown()
{
    ClearPendingPointMovementRequest();
    m_currentFollowTargetGuid = 0;
    m_currentFollowFormationSlot = 0xff;
    m_partyBotEngine.ExpireAllItemUses(WorldTimer::getMSTime());
    m_partyBotEngine.ResetDecisionState();
    if (!me || !m_partyCoordinator || !m_partyCoordinator->HasActiveEncounter())
        return;

    // Shutdown runs after the world update loop has stopped, so all coordinator
    // shards are quiescent. Still require this AI's retained shard identity to
    // match before closing it; a stale cross-map AI must never close another shard.
    if (m_partyCoordinatorMapId != m_partyCoordinator->GetEncounterMapId() ||
        m_partyCoordinatorInstanceId != m_partyCoordinator->GetEncounterInstanceId())
        return;

    uint32 const nowMs = WorldTimer::getMSTime();
    PartyBotEngine::EncounterTransition const transition =
        m_partyCoordinator->CloseEncounter(nowMs, "server_shutdown");
    if (transition.kind != PartyBotEngine::EncounterTransitionKind::Ended ||
        !m_decisionTrace.IsEnabled())
        return;

    if (m_partyCoordinator->TryAdmitEncounterTraceEvent(
            transition.encounterId, PartyBotEngine::EncounterTraceEventClass::Terminal) !=
        PartyBotEngine::EncounterTraceAdmission::Accepted)
        return;

    m_decisionTrace.RecordEncounterBoundary(
        me, "encounter_end", transition.groupId, transition.mapId,
        transition.instanceId, transition.encounterId, transition.sequence,
        transition.elapsedMs, transition.reason);
}

void PartyBotAI::OnPlayerLogin()
{
    if (!m_initialized)
        me->SetFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_SPAWNING);
}

void PartyBotAI::UpdateAI(uint32 const diff)
{
    if (m_simulatorExecutionAuthorityOverride >= 0)
        m_simulatorGroupRaidUpdateStage = 1u; // entered; timer gate not yet passed
    m_updateTimer.Update(diff);
    if (m_updateTimer.Passed())
    {
        m_updateTimer.Reset(PB_UPDATE_INTERVAL);
        m_decisionTrace.BeginTick();
        if (m_simulatorExecutionAuthorityOverride >= 0)
            m_simulatorGroupRaidUpdateStage = 2u; // timer admitted this AI tick
    }
    else
        return;

    m_partyBotEngine.PruneExpiredItemUses(WorldTimer::getMSTime());

    if (!me->IsInWorld() || me->IsBeingTeleported())
    {
        if (m_simulatorExecutionAuthorityOverride >= 0)
            m_simulatorGroupRaidUpdateStage = 3u;
        return;
    }

    if (!m_initialized)
    {
        AddToPlayerGroup();

        if (m_race && m_class) // temporary character
        {
            if (m_level && m_level != me->GetLevel())
            {
                me->GiveLevel(m_level);
                me->InitTalentForLevel();
                me->SetUInt32Value(PLAYER_XP, 0);
            }

            if (!m_cloneGuid.IsEmpty())
            {
                CloneFromPlayer(sObjectAccessor.FindPlayer(m_cloneGuid));
                AutoAssignRole();
            }
            else
            {
                LearnPremadeSpecForClass();

                if (m_role == ROLE_INVALID)
                    AutoAssignRole();

                AutoEquipGear(sPlayerBotMgr.GetPartyBotAutoEquipMode());

                // fix client bug causing some item slots to not be visible
                if (Player* pLeader = GetPartyLeader())
                {
                    me->SetVisibility(VISIBILITY_OFF);
                    pLeader->UpdateVisibilityOf(pLeader, me);
                    me->SetVisibility(VISIBILITY_ON);
                }
            }
            me->UpdateSkillsToMaxSkillsForLevel();
        }
        else // loaded from db
        {
            if (m_role == ROLE_INVALID)
                AutoAssignRole();

            if (me->IsGameMaster())
                me->SetGameMaster(false);

            me->TeleportTo(m_mapId, m_x, m_y, m_z, m_o);
        }

        ResetSpellData();
        PopulateSpellData();
        AddAllSpellReagents();
        me->RemoveFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_SPAWNING);
        SummonPetIfNeeded();
        me->SetHealthPercent(100.0f);
        me->SetPowerPercent(me->GetPowerType(), 100.0f);

        uint32 newzone, newarea;
        me->GetZoneAndAreaId(newzone, newarea);
        me->UpdateZone(newzone, newarea);

        m_initialized = true;
        if (m_simulatorExecutionAuthorityOverride >= 0)
            m_simulatorGroupRaidUpdateStage = 4u; // first-time initialization returned
        return;
    }
    if (m_simulatorExecutionAuthorityOverride >= 0)
        m_simulatorGroupRaidUpdateStage = 5u; // initialized; resolving original owner

    if (m_resetSpellData)
    {
        ResetSpellData();
        PopulateSpellData();
        m_resetSpellData = false;
    }

    Player* pLeader = GetPartyLeader();
    if (!pLeader || !pLeader->IsInWorld())
    {
        if (m_simulatorExecutionAuthorityOverride >= 0)
            m_simulatorGroupRaidUpdateStage = 6u; // owner unavailable; NewEngine not entered
        // A disconnected or still-loading owner remains a member slot in the persisted group.
        // Keep the PartyBots in the instance during a bounded reconnect window.
        Group* pGroup = me->GetGroup();
        bool const ownerStillInGroup = pGroup && pGroup->IsMember(m_leaderGuid);
        Player* pOwner = ObjectAccessor::FindPlayerNotInWorld(m_leaderGuid);
        bool const ownerOffline = !pOwner || !pOwner->IsInWorld();

        if (ownerStillInGroup && ownerOffline)
        {
            int32 const configuredGraceMs = sConfig.GetIntDefault("PlayerBot.OwnerOfflineGraceMs", 600000);
            uint32 const graceMs = configuredGraceMs > 0 ? static_cast<uint32>(configuredGraceMs) : 0;

            if (m_ownerOfflineTimer < graceMs)
            {
                // UpdateAI reaches this branch once per PB_UPDATE_INTERVAL;
                // the current call's diff is only the final sub-tick, not the
                // elapsed time since the previous PartyBot decision tick.
                uint32 const elapsedMs = PB_UPDATE_INTERVAL;
                uint32 const remainingMs = graceMs - m_ownerOfflineTimer;
                if (elapsedMs >= remainingMs)
                    m_ownerOfflineTimer = graceMs;
                else
                    m_ownerOfflineTimer += elapsedMs;
            }

            if (m_ownerOfflineTimer < graceMs)
            {
                // Log at disconnect detection and then at most once per minute.
                if (m_ownerOfflineTimer == PB_UPDATE_INTERVAL || m_ownerOfflineTimer % 60000 == 0)
                    TraceDecision("owner_offline", me, nullptr, "waiting_for_owner_reconnect",
                                  graceMs - m_ownerOfflineTimer);
                return;
            }

            TraceDecision("owner_offline_expired", me, nullptr, "reconnect_grace_elapsed", graceMs);
        }

        m_partyBotEngine.ResetDecisionState();
        if (m_partyCoordinator && m_partyCoordinatorMapId == me->GetMapId() &&
            m_partyCoordinatorInstanceId == me->GetInstanceId())
            m_partyCoordinator->ReleaseOwner(me->GetObjectGuid().GetRawValue());
        m_partyCoordinator.reset();
        m_partyCoordinatorMapId = 0;
        m_partyCoordinatorInstanceId = 0;
        botEntry->requestRemoval = true;
        return;
    }

    if (m_simulatorExecutionAuthorityOverride >= 0)
        m_simulatorGroupRaidUpdateStage = 7u; // original owner is available

    // A returning owner resumes control of the existing PartyBot group.
    if (m_ownerOfflineTimer)
        m_partyBotEngine.InvalidateDecisionState();
    m_ownerOfflineTimer = 0;

    // Legacy remains the default. Shadow evaluates read-only; NewEngine is an
    // explicit exclusive authority mode and never falls through to Legacy policy.
    PartyBotEngine::ExecutionAuthorityMode const authority =
        GetPartyBotExecutionAuthority(m_simulatorExecutionAuthorityOverride);
    UpdatePartyBotEngineShadow();
    if (m_simulatorExecutionAuthorityOverride >= 0)
        m_simulatorGroupRaidUpdateStage = 8u; // NewEngine/shadow evaluation returned
    if (!PartyBotEngine::ShouldRunLegacyPolicy(authority))
    {
        if (m_simulatorExecutionAuthorityOverride >= 0)
            ++m_simulatorNewEngineTickCount;
        return;
    }
    if (m_simulatorExecutionAuthorityOverride >= 0)
        ++m_simulatorLegacyPolicyEntryCount;

    // Healers must support the group even when they have not personally entered combat.
    bool const partyInCombat = IsHealerClass(me->GetClass()) && IsPartyInCombat();
    bool const healerSupportingPartyCombat = GetRole() == ROLE_HEALER && partyInCombat;
    if (partyInCombat && !me->IsInCombat() && IsHealerClass(me->GetClass()) &&
        GetRole() != ROLE_HEALER)
        TraceDecision("healing_skipped", me, nullptr, "healer_class_assigned_non_healer_role",
                      static_cast<uint32>(GetRole()));
    if (healerSupportingPartyCombat && !me->IsInCombat())
    {
        if (Spell* pCurrentSpell = me->GetCurrentSpell(CURRENT_GENERIC_SPELL))
        {
            if (pCurrentSpell->m_spellInfo->Id == PB_SPELL_FOOD ||
                pCurrentSpell->m_spellInfo->Id == PB_SPELL_DRINK)
                me->InterruptSpell(CURRENT_GENERIC_SPELL, true);
        }

        TraceDecision("healer_party_combat", me, nullptr, "supporting_same_map_party_combat", 0);
    }

    if (pLeader->InBattleGround() &&
        !me->InBattleGround())
    {
        if (m_receivedBgInvite)
        {
            SendBattlefieldPortPacket();
            m_receivedBgInvite = false;
            return;
        }

        // Remain idle until we can join battleground.
        return;
    }

    if (pLeader->IsTaxiFlying())
    {
        if (me->GetMotionMaster()->GetCurrentMovementGeneratorType())
        {
            me->GetMotionMaster()->Clear(false, true);
            me->GetMotionMaster()->MoveIdle();
        }
        return;
    }

    if (me->HasUnitState(UNIT_STATE_FEIGN_DEATH) && me->HasAuraType(SPELL_AURA_FEIGN_DEATH) &&
       !me->IsInCombat() && (!me->GetPet() || !me->GetPet()->IsInCombat()) &&
       !me->SelectRandomUnfriendlyTarget(nullptr, 20.0f, false, true))
        me->RemoveSpellsCausingAura(SPELL_AURA_FEIGN_DEATH);

    if (me->HasUnitState(UNIT_STATE_CAN_NOT_REACT_OR_LOST_CONTROL))
    {
        BreakCrowdControlEffects();
        return;
    }

    if (me->IsDead())
    {
        if (me->InBattleGround())
        {
            if (me->GetDeathState() == CORPSE)
            {
                me->BuildPlayerRepop();
                me->RepopAtGraveyard();
            }
        }
        else
        {
            if (ShouldAutoRevive())
            {
                me->ResurrectPlayer(0.5f);
                me->SpawnCorpseBones();
                me->CastSpell(me, PB_SPELL_HONORLESS_TARGET, true);
            }
        }

        return;
    }

    if (me->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
    {
        // Stop auto shot if no target.
        if (!me->GetVictim())
            me->InterruptSpell(CURRENT_AUTOREPEAT_SPELL, true);
        else if (me->GetClass() == CLASS_HUNTER)
        {
            if (me->GetCombatDistance(me->GetVictim()) < 8.0f)
                me->InterruptSpell(CURRENT_AUTOREPEAT_SPELL, true);
            else
                UpdateInCombatAI_Hunter();
        }

        return;
    }

    if (Spell* pCurrentSpell = me->GetCurrentSpell(CURRENT_GENERIC_SPELL))
    {
        // Interrupt pre casted heals if target is not injured.
        if (pCurrentSpell->getState() == SPELL_STATE_PREPARING &&
            pCurrentSpell->m_spellInfo->IsHealSpell())
        {
            if (Unit* pTarget = pCurrentSpell->m_targets.getUnitTarget())
            {
                if (pTarget->GetHealth() == pTarget->GetMaxHealth())
                {
                    me->InterruptSpell(CURRENT_GENERIC_SPELL, true);
                }
            }
        }
    }

    if (me->IsNonMeleeSpellCasted(false, false, true))
        return;

    if (me->GetTargetGuid() == me->GetObjectGuid())
        me->ClearTarget();

    if (!me->IsInCombat())
    {
        if (!healerSupportingPartyCombat && DrinkAndEat())
        {
            if (!me->IsWithinDistInMap(pLeader, 100.0f))
            {
                me->SetHealth(me->GetMaxHealth());
                if (me->GetPowerType() == POWER_MANA)
                    me->SetPower(POWER_MANA, me->GetMaxPower(POWER_MANA));
            }
            else if (me->IsMounted())
                me->RemoveSpellsCausingAura(SPELL_AURA_MOUNTED);
            return;
        }

        // Teleport to leader if too far away.
        if (!me->IsWithinDistInMap(pLeader, 100.0f) && !IsInDuel())
        {
            if (!me->IsStopped())
                me->StopMoving();
            me->GetMotionMaster()->Clear(false, true);
            me->GetMotionMaster()->MoveIdle();
            char name[128] = {};
            snprintf(name, sizeof(name), "%s", pLeader->GetName());
            ChatHandler(me).HandleGonameCommand(name);
            return;
        }
    }

    if (me->GetStandState() != UNIT_STAND_STATE_STAND)
        me->SetStandState(UNIT_STAND_STATE_STAND);

    if (me->GetSheath() == SHEATH_STATE_UNARMED && !me->IsMounted())
        me->SetSheath(SHEATH_STATE_MELEE);

    if (!me->IsInCombat() && !healerSupportingPartyCombat && !me->IsMounted())
    {
        if (m_simulatorExecutionAuthorityOverride >= 0)
            ++m_simulatorLegacyPolicyDispatchCount;
        UpdateOutOfCombatAI();

        if (m_isBuffing)
            return;

        if (me->IsNonMeleeSpellCasted())
            return;
    }

    Unit* pVictim = me->GetVictim();

    if (GetRole() != ROLE_HEALER)
    {
        if (!pVictim || !IsValidHostileTarget(pVictim))
        {
            if (pVictim)
                me->AttackStop();

            if (Unit* pVictim = SelectAttackTarget(pLeader))
            {
                AttackStart(pVictim);
                return;
            }
        }
    }

    if (!me->IsInCombat())
    {
        // Mount if leader is mounted and we don't have a target.
        if (pLeader->IsMounted() && !me->GetVictim())
        {
            if (!me->IsMounted())
            {
                // Leave shapeshift before mounting.
                if (me->IsInDisallowedMountForm() &&
                    me->GetDisplayId() != me->GetNativeDisplayId() &&
                    me->HasAuraType(SPELL_AURA_MOD_SHAPESHIFT))
                    me->RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT);

                auto auraList = pLeader->GetAurasByType(SPELL_AURA_MOUNTED);
                if (!auraList.empty())
                {
                    bool oldStateCastTime = me->HasCheatOption(PLAYER_CHEAT_NO_CAST_TIME);
                    bool oldStatePower = me->HasCheatOption(PLAYER_CHEAT_NO_POWER);
                    me->SetCheatOption(PLAYER_CHEAT_NO_CAST_TIME, true);
                    me->SetCheatOption(PLAYER_CHEAT_NO_POWER, true);
                    me->CastSpell(me, (*auraList.begin())->GetId(), true);
                    me->SetCheatOption(PLAYER_CHEAT_NO_CAST_TIME, oldStateCastTime);
                    me->SetCheatOption(PLAYER_CHEAT_NO_POWER, oldStatePower);
                }
            }
        }
        else if (me->IsMounted())
            me->RemoveSpellsCausingAura(SPELL_AURA_MOUNTED);
    }

    if (!me->IsMoving())
    {
        if (!pVictim)
        {
            if (me->GetMotionMaster()->GetCurrentMovementGeneratorType() != FOLLOW_MOTION_TYPE)
                me->GetMotionMaster()->MoveFollow(pLeader, urand(PB_MIN_FOLLOW_DIST, PB_MAX_FOLLOW_DIST), frand(PB_MIN_FOLLOW_ANGLE, PB_MAX_FOLLOW_ANGLE));
        }
        else
        {
            if (!me->HasUnitState(UNIT_STATE_MELEE_ATTACKING) &&
               (GetRole() == ROLE_MELEE_DPS || m_role == ROLE_TANK) &&
                IsValidHostileTarget(pVictim) &&
                AttackStart(pVictim))
                return;

            switch (me->GetMotionMaster()->GetCurrentMovementGeneratorType())
            {
                case IDLE_MOTION_TYPE:
                case FOLLOW_MOTION_TYPE:
                    BeginChasing(pVictim);
                    break;
            }
        }
    }

    if (me->IsInCombat() || healerSupportingPartyCombat)
    {
        if (m_simulatorExecutionAuthorityOverride >= 0)
            ++m_simulatorLegacyPolicyDispatchCount;
        UpdateInCombatAI();
    }
}



namespace
{
char const* ShadowRoleName(uint8 roleId)
{
    using PartyBotEngine::PartyRole;
    switch (static_cast<PartyRole>(roleId))
    {
        case PartyRole::Tank: return "tank";
        case PartyRole::MainTank: return "main_tank";
        case PartyRole::Healer: return "healer";
        case PartyRole::RangedDamage: return "ranged_dps";
        case PartyRole::MeleeDamage: return "melee_dps";
        case PartyRole::Support: return "support";
        default: return "unknown";
    }
}

char const* ShadowTriggerStatusName(PartyBotEngine::TriggerEvaluationStatus status)
{
    using PartyBotEngine::TriggerEvaluationStatus;
    switch (status)
    {
        case TriggerEvaluationStatus::CadenceSkipped: return "cadence_skipped";
        case TriggerEvaluationStatus::Inactive: return "inactive";
        case TriggerEvaluationStatus::Active: return "active";
        default: return "unknown";
    }
}

char const* ShadowCandidateStatusName(PartyBotEngine::CandidateStatus status)
{
    using PartyBotEngine::CandidateStatus;
    switch (status)
    {
        case CandidateStatus::RejectedMissingAction: return "rejected_missing_action";
        case CandidateStatus::RejectedImpossible: return "rejected_impossible";
        case CandidateStatus::RejectedUseless: return "rejected_useless";
        case CandidateStatus::RejectedMultiplier: return "rejected_multiplier";
        case CandidateStatus::RejectedInvalidPriority: return "rejected_invalid_priority";
        case CandidateStatus::RejectedThreatUnknown: return "rejected_threat_unknown";
        case CandidateStatus::RejectedThreatBudget: return "rejected_threat_budget";
        case CandidateStatus::NotSelected: return "not_selected";
        case CandidateStatus::Selected: return "selected";
        case CandidateStatus::Queued: return "queued";
        case CandidateStatus::Executed: return "executed";
        case CandidateStatus::ExecutionFailed: return "execution_failed";
        default: return "unknown";
    }
}
} // namespace

void PartyBotAI::UpdatePartyBotEngineShadow()
{
    auto setSimulatorStage = [this](uint32 stage)
    {
        if (m_simulatorExecutionAuthorityOverride >= 0)
            m_simulatorGroupRaidShadowStage = stage;
    };
    setSimulatorStage(1u); // entered shadow/NewEngine evaluation
    if (!me || !me->IsInWorld())
    {
        setSimulatorStage(2u);
        return;
    }

    uint32 const mapId = me->GetMapId();
    uint32 const instanceId = me->GetInstanceId();
    uint32 const nowMs = WorldTimer::getMSTime();
    PartyBotEngine::ExecutionAuthorityMode const authority =
        GetPartyBotExecutionAuthority(m_simulatorExecutionAuthorityOverride);
    bool const enabled = PartyBotEngine::ShouldEvaluateEngine(
        authority, sConfig.GetBoolDefault("PlayerBot.EngineShadow", false));
    int32 const configuredSettleMs =
        sConfig.GetIntDefault("PlayerBot.EngineEncounterSettleMs", 30000);
    uint32 const settleMs = configuredSettleMs > 0
        ? std::min<uint32>(static_cast<uint32>(configuredSettleMs), 300000u)
        : 30000u;
    int32 const configuredHeartbeatMs =
        sConfig.GetIntDefault("PlayerBot.EngineEncounterHeartbeatMs", 2000);
    uint32 const heartbeatMs = configuredHeartbeatMs > 0
        ? std::max<uint32>(1000u, std::min<uint32>(
            static_cast<uint32>(configuredHeartbeatMs), 60000u))
        : 0u;
    int32 const configuredDetailBudget =
        sConfig.GetIntDefault("PlayerBot.EngineEncounterMaxDetailEvents", 1024);
    uint32 const detailBudget = configuredDetailBudget > 0
        ? std::min<uint32>(static_cast<uint32>(configuredDetailBudget),
                           PartyBotEngine::PartyCoordinator::HardMaxDetailTraceEvents)
        : 1u;
    int32 const configuredImportantBudget =
        sConfig.GetIntDefault("PlayerBot.EngineEncounterMaxImportantEvents", 256);
    uint32 const importantBudget = configuredImportantBudget > 0
        ? std::min<uint32>(static_cast<uint32>(configuredImportantBudget),
                           PartyBotEngine::PartyCoordinator::HardMaxImportantTraceEvents)
        : 1u;

    auto traceEncounter = [this](PartyBotEngine::EncounterTransition const& transition)
    {
        if (transition.kind == PartyBotEngine::EncounterTransitionKind::None)
            return;

        // A queued action belongs to exactly one encounter. A start/end
        // boundary invalidates deferred intents even when trace output is off.
        m_partyBotEngine.ClearPendingActions();
        m_partyBotEngine.InvalidateDecisionState();
        if (!m_decisionTrace.IsEnabled() || !m_partyCoordinator)
            return;

        bool const started =
            transition.kind == PartyBotEngine::EncounterTransitionKind::Started;
        if (started)
        {
            if (!AdmitPartyEncounterTrace(m_decisionTrace, me, *m_partyCoordinator,
                    transition.encounterId, transition.groupId, transition.mapId,
                    transition.instanceId, transition.elapsedMs,
                    PartyBotEngine::EncounterTraceEventClass::Important))
                return;
        }
        else if (m_partyCoordinator->TryAdmitEncounterTraceEvent(
                     transition.encounterId,
                     PartyBotEngine::EncounterTraceEventClass::Terminal) !=
                 PartyBotEngine::EncounterTraceAdmission::Accepted)
            return;

        m_decisionTrace.RecordEncounterBoundary(
            me, started ? "encounter_start" : "encounter_end",
            transition.groupId, transition.mapId, transition.instanceId,
            transition.encounterId, transition.sequence, transition.elapsedMs,
            transition.reason);
    };

    if (!enabled)
    {
        setSimulatorStage(3u); // engine evaluation disabled
        m_botBehaviorStateMachine.Reset();
        if (m_engineShadowStrategiesRegistered || m_newEngineStrategiesRegistered)
        {
            m_partyBotEngine.ClearPolicies();
            m_engineShadowStrategiesRegistered = false;
            m_newEngineStrategiesRegistered = false;
        }
        else
            m_partyBotEngine.ResetDecisionState();
        // A bot can change maps before its next AI tick. Never mutate a shard owned by another map thread.
        if (m_partyCoordinator && m_partyCoordinatorMapId == mapId &&
            m_partyCoordinatorInstanceId == instanceId)
        {
            traceEncounter(m_partyCoordinator->CloseEncounter(nowMs, "engine_shadow_disabled"));
            m_partyCoordinator->ReleaseOwner(me->GetObjectGuid().GetRawValue());
        }
        m_partyCoordinator.reset();
        m_partyCoordinatorMapId = 0;
        m_partyCoordinatorInstanceId = 0;
        m_engineShadowTraceMs = 0;
        return;
    }
    setSimulatorStage(4u); // engine evaluation is enabled

    // Share the same per-bot ten-second rate limit between successful summaries
    // and failure statuses so missing snapshots are visible without log spam.
    auto traceStatus = [this, mapId, instanceId](char const* status, uint32 groupId)
    {
        if (m_engineShadowTraceMs <= PB_UPDATE_INTERVAL)
        {
            m_decisionTrace.RecordShadowStatus(me, status, groupId, mapId, instanceId);
            m_engineShadowTraceMs = 10000;
        }
        else
            m_engineShadowTraceMs -= PB_UPDATE_INTERVAL;
    };

    if (authority == PartyBotEngine::ExecutionAuthorityMode::NewEngine)
    {
        if (!m_newEngineStrategiesRegistered)
        {
            // Shadow policies are candidate-only. Clear them before installing
            // the exclusive CoreAction-backed NewEngine policy.
            m_partyBotEngine.ClearPolicies();
            m_engineShadowStrategiesRegistered = false;
            m_newEngineStrategiesRegistered =
                PartyBotEngine::RegisterInitialNewEngineStrategies(m_partyBotEngine);
        }
        if (!m_newEngineStrategiesRegistered)
        {
            setSimulatorStage(5u); // NewEngine policy registration failed
            traceStatus("new_engine_policy_registration_failed", 0);
            return;
        }
        traceStatus("new_engine_authoritative_no_legacy_fallback", 0);
    }
    else
    {
        if (m_newEngineStrategiesRegistered)
        {
            m_partyBotEngine.ClearPolicies();
            m_newEngineStrategiesRegistered = false;
            m_engineShadowStrategiesRegistered = false;
        }
        if (!m_engineShadowStrategiesRegistered)
        {
            PartyBotEngine::RegisterDefaultShadowStrategies(m_partyBotEngine);
            m_engineShadowStrategiesRegistered = true;
        }
    }
    setSimulatorStage(6u); // policy registration succeeded

    Group* group = me->GetGroup();
    if (!group || group->isBGGroup() || group->GetId() == 0)
    {
        setSimulatorStage(7u); // no supported live Group
        m_partyBotEngine.ResetDecisionState();
        if (m_partyCoordinator && m_partyCoordinatorMapId == mapId &&
            m_partyCoordinatorInstanceId == instanceId)
        {
            traceEncounter(m_partyCoordinator->CloseEncounter(nowMs, "party_unavailable"));
            m_partyCoordinator->ReleaseOwner(me->GetObjectGuid().GetRawValue());
        }
        m_partyCoordinator.reset();
        m_partyCoordinatorMapId = 0;
        m_partyCoordinatorInstanceId = 0;
        m_botBehaviorStateMachine.Reset();
        traceStatus("no_supported_group", 0);
        return;
    }

    setSimulatorStage(8u); // supported Group found
    std::shared_ptr<PartyBotEngine::PartyCoordinator> coordinator =
        PartyBotEngine::PartyCoordinatorRegistry::GetOrCreate(group->GetId(), mapId, instanceId);
    if (!coordinator)
    {
        setSimulatorStage(9u); // Map-local coordinator unavailable
        traceStatus("coordinator_unavailable", group->GetId());
        return;
    }

    setSimulatorStage(10u); // Map-local coordinator acquired
    if (m_partyCoordinator != coordinator)
    {
        m_partyBotEngine.ResetDecisionState();
        // Release only when the old shard belongs to this same map update thread.
        if (m_partyCoordinator && m_partyCoordinatorMapId == mapId &&
            m_partyCoordinatorInstanceId == instanceId)
        {
            traceEncounter(m_partyCoordinator->CloseEncounter(nowMs, "party_changed"));
            m_partyCoordinator->ReleaseOwner(me->GetObjectGuid().GetRawValue());
        }

        m_partyCoordinator = coordinator;
        m_partyCoordinatorMapId = mapId;
        m_partyCoordinatorInstanceId = instanceId;
    }

    // Keep one terminal listener per bot and rebind its weak shard reference
    // when Group/map/instance ownership changes. A terminal from an old
    // encounter cannot release a reservation in the new shard.
    if (!m_threatReservationTerminalListener)
    {
        std::shared_ptr<PartyBotEngine::ThreatReservationTerminalListener> listener =
            std::make_shared<PartyBotEngine::ThreatReservationTerminalListener>(
                me->GetObjectGuid().GetRawValue(), m_partyCoordinator);
        if (m_partyBotEngine.AddCoreSpellTerminalListener(listener))
            m_threatReservationTerminalListener = listener;
    }
    else
        m_threatReservationTerminalListener->SetCoordinator(m_partyCoordinator);

    if (!m_healReservationTerminalListener) {
        std::shared_ptr<PartyBotEngine::HealReservationTerminalListener> listener =
            std::make_shared<PartyBotEngine::HealReservationTerminalListener>(
                me->GetObjectGuid().GetRawValue(), m_partyCoordinator);
        if (m_partyBotEngine.AddCoreSpellTerminalListener(listener))
            m_healReservationTerminalListener = listener;
    } else
        m_healReservationTerminalListener->SetCoordinator(m_partyCoordinator);

    if (!m_controlReservationTerminalListener)
    {
        std::shared_ptr<PartyBotEngine::ControlReservationTerminalListener> listener =
            std::make_shared<PartyBotEngine::ControlReservationTerminalListener>(
                me->GetObjectGuid().GetRawValue(), m_partyCoordinator);
        if (m_partyBotEngine.AddCoreSpellTerminalListener(listener))
            m_controlReservationTerminalListener = listener;
    }
    else
        m_controlReservationTerminalListener->SetCoordinator(m_partyCoordinator);

    m_partyCoordinator->ConfigureEncounterTraceBudget(detailBudget, importantBudget);
    m_partyCoordinator->PruneExpired(nowMs);
    PartyBotEngine::PartySnapshot const* snapshot =
        PartyBotHost::PartySnapshotBuilder::GetOrBuild(me, *m_partyCoordinator, nowMs, 250);
    if (!snapshot)
    {
        setSimulatorStage(11u); // complete PartySnapshot unavailable
        traceStatus("snapshot_unavailable", group->GetId());
        return;
    }

    setSimulatorStage(12u); // complete PartySnapshot available
    traceEncounter(m_partyCoordinator->ObserveEncounter(*snapshot, nowMs, settleMs));

    if (m_decisionTrace.IsEnabled() && m_partyCoordinator->HasActiveEncounter())
    {
        std::vector<PartyBotEngine::PartyMemberStateChange> const changes =
            m_partyCoordinator->ObserveNonBotPartyMemberStateChanges(*snapshot);
        for (PartyBotEngine::PartyMemberStateChange const& change : changes)
            m_decisionTrace.RecordEncounterPartyMemberState(
                me, *m_partyCoordinator, snapshot->groupId, snapshot->mapId,
                snapshot->instanceId, m_partyCoordinator->GetEncounterId(),
                m_partyCoordinator->GetEncounterElapsedMs(nowMs), change);
    }

    if (heartbeatMs && m_decisionTrace.IsEnabled())
    {
        PartyBotEngine::EncounterHeartbeat heartbeat;
        if (m_partyCoordinator->TryBeginEncounterHeartbeat(nowMs, heartbeatMs, heartbeat) &&
            AdmitPartyEncounterTrace(m_decisionTrace, me, *m_partyCoordinator,
                heartbeat.encounterId, heartbeat.groupId, heartbeat.mapId,
                heartbeat.instanceId, heartbeat.elapsedMs,
                PartyBotEngine::EncounterTraceEventClass::Detail))
            m_decisionTrace.RecordPartyHeartbeat(me, *snapshot, heartbeat);
    }

    PartyBotEngine::Guid const botGuid = me->GetObjectGuid().GetRawValue();
    PartyBotEngine::PartyMemberSnapshot const* botSnapshot = snapshot->FindMember(botGuid);
    if (!botSnapshot)
    {
        setSimulatorStage(13u); // addressed Bot absent from snapshot
        traceStatus("bot_missing_from_snapshot", group->GetId());
        return;
    }

    setSimulatorStage(14u); // addressed Bot snapshot found
    if (authority == PartyBotEngine::ExecutionAuthorityMode::NewEngine)
    {
        setSimulatorStage(15u); // entering owning-Map assignment receipt
        AddressedAssignmentProgress const assignmentProgress =
            ProcessAddressedGroupRaidAssignments(
                me, *snapshot, *botSnapshot, *m_partyCoordinator, *this, this, nowMs);
        if (m_simulatorExecutionAuthorityOverride >= 0)
        {
            m_simulatorGroupRaidLeaseRenewalCount += assignmentProgress.renewed;
            m_simulatorGroupRaidReceiptStage = assignmentProgress.receiptStage;
            m_simulatorGroupRaidPendingCount = assignmentProgress.pendingCount;
            m_simulatorGroupRaidPendingHealerCount = assignmentProgress.pendingHealerCount;
            m_simulatorGroupRaidHealGateMask = assignmentProgress.healGateMask;
            m_simulatorGroupRaidHealCastPreflightStage = assignmentProgress.healCastPreflightStage;
            m_simulatorGroupRaidHealRuntimeIsPartyBot = assignmentProgress.healRuntimeIsPartyBot;
            m_simulatorGroupRaidHealRuntimeMatchesActor = assignmentProgress.healRuntimeMatchesActor;
            m_simulatorGroupRaidHealRuntimeAuthorityBefore = assignmentProgress.healRuntimeAuthorityBefore;
            m_simulatorGroupRaidHealPreflightCalled = assignmentProgress.healPreflightCalled;
            m_simulatorGroupRaidHealDecisionStage = assignmentProgress.healDecisionStage;
            m_simulatorGroupRaidHealRejectEvidenceMask = assignmentProgress.healRejectEvidenceMask;
            m_simulatorGroupRaidHealCurrentSpellId = assignmentProgress.healCurrentSpellId;
            m_simulatorGroupRaidHealStartResult = assignmentProgress.healStartResult;
            m_simulatorGroupRaidHealAssignmentId = assignmentProgress.healAssignmentId;
        }
        setSimulatorStage(16u); // owning-Map assignment receipt returned
        std::uint32_t const addressedEvents =
            assignmentProgress.started + assignmentProgress.renewed +
            assignmentProgress.succeeded + assignmentProgress.rejected +
            assignmentProgress.failed + assignmentProgress.interrupted;
        if (addressedEvents)
            TraceDecision("group_raid_assignment_lifecycle", me->GetVictim(), nullptr,
                          "owning_map_addressed_assignment_lifecycle",
                          addressedEvents);
    }

    PartyBotEngine::BotBehaviorStateObservation const behaviorState =
        m_botBehaviorStateMachine.Observe(*snapshot, *botSnapshot, nowMs);
    if (behaviorState.changed)
        m_decisionTrace.Record(me, "engine_state_transition", nullptr, nullptr,
            behaviorState.reason,
            (static_cast<uint32>(behaviorState.previousState) << 8) |
                static_cast<uint32>(behaviorState.state));

    PartyBotEngine::DecisionContext context(*snapshot, *botSnapshot, *m_partyCoordinator,
                                               nowMs, &m_decisionTrace, nullptr, this,
                                               &m_partyBotEngine, this,
                                               behaviorState.state, behaviorState.elapsedMs);
    PartyBotEngine::DecisionReport report = m_partyBotEngine.Evaluate(context);
    if (authority == PartyBotEngine::ExecutionAuthorityMode::NewEngine)
        m_partyBotEngine.ExecuteDecisionCycle(context, report);
    if (m_simulatorExecutionAuthorityOverride >= 0)
    {
        ++m_simulatorEngineDecisionCycleCount;
        m_simulatorEngineCandidateCount = static_cast<uint32>(report.candidates.size());
    }

    if (m_engineShadowTraceMs <= PB_UPDATE_INTERVAL)
    {
        PartyBotEngine::DecisionSummary const decisionSummary =
            PartyBotEngine::SummarizeDecisionReport(report);
        m_decisionTrace.RecordShadowSummary(
            me, snapshot->groupId, snapshot->mapId, snapshot->instanceId, snapshot->epoch,
            static_cast<uint32>(snapshot->members.size()),
            static_cast<uint32>(snapshot->hostiles.size()),
            static_cast<uint32>(report.candidates.size()),
            static_cast<uint32>(report.selectedIndices.size()));

        if (m_decisionTrace.IsEnabled() && m_partyCoordinator->HasActiveEncounter() &&
            AdmitPartyEncounterTrace(m_decisionTrace, me, *m_partyCoordinator,
                m_partyCoordinator->GetEncounterId(), snapshot->groupId,
                snapshot->mapId, snapshot->instanceId,
                m_partyCoordinator->GetEncounterElapsedMs(nowMs),
                PartyBotEngine::EncounterTraceEventClass::Detail))
        {
            uint32 const sequence = m_partyCoordinator->NextEncounterSequence();
            m_decisionTrace.RecordEncounterDecisionSummary(
                me, snapshot->groupId, snapshot->mapId, snapshot->instanceId,
                snapshot->epoch, m_partyCoordinator->GetEncounterId(), sequence,
                m_partyCoordinator->GetEncounterElapsedMs(nowMs),
                ShadowRoleName(botSnapshot->roleId), decisionSummary);
        }

        if (m_decisionTrace.IsEnabled() && m_partyCoordinator->HasActiveEncounter())
        {
            uint32 triggerEvaluated = 0;
            uint32 triggerActive = 0;
            uint32 triggerInactive = 0;
            uint32 triggerCadenceSkipped = 0;
            for (PartyBotEngine::TriggerEvaluation const& trigger : report.triggerEvaluations)
            {
                switch (trigger.status)
                {
                    case PartyBotEngine::TriggerEvaluationStatus::CadenceSkipped:
                        ++triggerCadenceSkipped;
                        break;
                    case PartyBotEngine::TriggerEvaluationStatus::Inactive:
                        ++triggerEvaluated;
                        ++triggerInactive;
                        break;
                    case PartyBotEngine::TriggerEvaluationStatus::Active:
                        ++triggerEvaluated;
                        ++triggerActive;
                        break;
                }
            }

            std::vector<std::size_t> const triggerTraceIndices =
                PartyBotEngine::SelectPriorityTriggerEvaluationIndices(report, 4);
            uint32 const triggerDetailOmitted = static_cast<uint32>(
                report.triggerEvaluations.size() - triggerTraceIndices.size());

            if (AdmitPartyEncounterTrace(m_decisionTrace, me, *m_partyCoordinator,
                    m_partyCoordinator->GetEncounterId(), snapshot->groupId,
                    snapshot->mapId, snapshot->instanceId,
                    m_partyCoordinator->GetEncounterElapsedMs(nowMs),
                    PartyBotEngine::EncounterTraceEventClass::Detail))
            {
                uint32 const sequence = m_partyCoordinator->NextEncounterSequence();
                m_decisionTrace.RecordEncounterTriggerSummary(
                    me, snapshot->groupId, snapshot->mapId, snapshot->instanceId,
                    m_partyCoordinator->GetEncounterId(), sequence,
                    m_partyCoordinator->GetEncounterElapsedMs(nowMs),
                    static_cast<uint32>(report.triggerEvaluations.size() +
                        report.omittedTriggerEvaluations),
                    triggerEvaluated, triggerActive, triggerInactive,
                    triggerCadenceSkipped, report.omittedTriggerEvaluations,
                    4, triggerDetailOmitted);
            }

            // Prefer actionable triggers while preserving registration order
            // within equal-priority rows. The summary reports rows omitted by this cap.
            for (std::size_t triggerIndex : triggerTraceIndices)
            {
                PartyBotEngine::TriggerEvaluation const& trigger =
                    report.triggerEvaluations[triggerIndex];
                if (AdmitPartyEncounterTrace(m_decisionTrace, me, *m_partyCoordinator,
                        m_partyCoordinator->GetEncounterId(), snapshot->groupId,
                        snapshot->mapId, snapshot->instanceId,
                        m_partyCoordinator->GetEncounterElapsedMs(nowMs),
                        PartyBotEngine::EncounterTraceEventClass::Detail))
                {
                    uint32 const sequence = m_partyCoordinator->NextEncounterSequence();
                    m_decisionTrace.RecordEncounterTrigger(
                        me, snapshot->groupId, snapshot->mapId, snapshot->instanceId,
                        m_partyCoordinator->GetEncounterId(), sequence,
                        m_partyCoordinator->GetEncounterElapsedMs(nowMs),
                        ShadowRoleName(botSnapshot->roleId),
                        trigger.strategyName.c_str(), trigger.triggerName.c_str(),
                        trigger.intervalMs, ShadowTriggerStatusName(trigger.status),
                        trigger.candidateCount);
                }
            }
        }

        std::vector<std::size_t> const decisionOrder =
            PartyBotEngine::SelectPriorityCandidateEvaluationIndices(
                report, PartyBotEngine::DecisionReport::MaxCandidateTraceRows);

        // Log arbitration-selected candidates first, even if an earlier
        // executor has already changed their status to Executed/ExecutionFailed.
        // Evaluation remains read-only; this path never executes actions.
        for (std::size_t index : decisionOrder)
        {
            PartyBotEngine::CandidateEvaluation const& evaluation = report.candidates[index];
            PartyBotEngine::ActionCandidate const& candidate = evaluation.candidate;
            m_decisionTrace.RecordShadowDecision(
                me, snapshot->groupId, snapshot->mapId, snapshot->instanceId, snapshot->epoch,
                ShadowRoleName(botSnapshot->roleId),
                candidate.strategyName.c_str(), candidate.actionName.c_str(),
                candidate.targetGuid, candidate.finalPriority,
                ShadowCandidateStatusName(evaluation.status),
                evaluation.reason.empty() ? "none" : evaluation.reason.c_str());
            if (m_decisionTrace.IsEnabled() && m_partyCoordinator->HasActiveEncounter() &&
                AdmitPartyEncounterTrace(m_decisionTrace, me, *m_partyCoordinator,
                    m_partyCoordinator->GetEncounterId(), snapshot->groupId,
                    snapshot->mapId, snapshot->instanceId,
                    m_partyCoordinator->GetEncounterElapsedMs(nowMs),
                    PartyBotEngine::EncounterTraceEventClass::Detail))
            {
                uint32 const sequence = m_partyCoordinator->NextEncounterSequence();
                m_decisionTrace.RecordEncounterCandidate(
                    me, snapshot->groupId, snapshot->mapId, snapshot->instanceId,
                    snapshot->epoch, m_partyCoordinator->GetEncounterId(), sequence,
                    m_partyCoordinator->GetEncounterElapsedMs(nowMs),
                    ShadowRoleName(botSnapshot->roleId),
                    candidate.strategyName.c_str(), candidate.triggerName.c_str(),
                    candidate.actionName.c_str(), candidate.targetGuid, candidate.spellId,
                    static_cast<uint32>(candidate.channel), candidate.finalPriority,
                    ShadowCandidateStatusName(evaluation.status),
                    evaluation.reason.empty() ? "none" : evaluation.reason.c_str());
            }
        }
        m_engineShadowTraceMs = 10000;
    }
    else
        m_engineShadowTraceMs -= PB_UPDATE_INTERVAL;

}

void PartyBotAI::UpdateOutOfCombatAI()
{
    if (!IsInDuel())
    {
        if (m_resurrectionSpell)
            if (Player* pTarget = SelectResurrectionTarget())
                if (CanTryToCastSpell(pTarget, m_resurrectionSpell))
                    if (DoCastSpell(pTarget, m_resurrectionSpell) == SPELL_CAST_OK)
                        return;

        if (m_role != ROLE_TANK && me->GetVictim() && CrowdControlMarkedTargets())
            return;
    }

    if (CheckForDispelTargets())
        return;

    switch (me->GetClass())
    {
        case CLASS_PALADIN:
            UpdateOutOfCombatAI_Paladin();
            break;
        case CLASS_SHAMAN:
            UpdateOutOfCombatAI_Shaman();
            break;
        case CLASS_HUNTER:
            UpdateOutOfCombatAI_Hunter();
            break;
        case CLASS_MAGE:
            UpdateOutOfCombatAI_Mage();
            break;
        case CLASS_PRIEST:
            UpdateOutOfCombatAI_Priest();
            break;
        case CLASS_WARLOCK:
            UpdateOutOfCombatAI_Warlock();
            break;
        case CLASS_WARRIOR:
            UpdateOutOfCombatAI_Warrior();
            break;
        case CLASS_ROGUE:
            UpdateOutOfCombatAI_Rogue();
            break;
        case CLASS_DRUID:
            UpdateOutOfCombatAI_Druid();
            break;
    }
}

void PartyBotAI::UpdateInCombatAI()
{
    if (!IsInDuel())
    {
        if (m_role == ROLE_TANK)
        {
            Unit* pVictim = me->GetVictim();

            // Defend party members.
            if (!pVictim || pVictim->GetVictim() == me)
            {
                if (pVictim = SelectPartyAttackTarget())
                {
                    TraceDecision("tank_assist_target", pVictim, nullptr,
                                  "party_member_attacker_selected", 0);
                    me->AttackStop(true);
                    AttackStart(pVictim);
                }
                else
                    TraceDecision("tank_assist_skipped", me, nullptr,
                                  "no_party_member_attacker_found", 0);
            }

            // Taunt target if its attacking someone else.
            if (pVictim && pVictim->GetVictim() != me)
            {
                for (const auto& pSpellEntry : m_spellListTaunt)
                {
                    if (CanTryToCastSpell(pVictim, pSpellEntry))
                    {
                        if (DoCastSpell(pVictim, pSpellEntry) == SPELL_CAST_OK)
                            return;
                    }
                }

                TraceDecision("tank_taunt_no_action", pVictim, nullptr,
                              m_spellListTaunt.empty() ? "no_taunt_spell_known" : "no_usable_taunt_spell",
                              static_cast<uint32>(m_spellListTaunt.size()));
            }
        }
        else if (CrowdControlMarkedTargets())
            return;
    }

    if (CheckForDispelTargets())
        return;

    switch (me->GetClass())
    {
        case CLASS_PALADIN:
            UpdateInCombatAI_Paladin();
            break;
        case CLASS_SHAMAN:
            UpdateInCombatAI_Shaman();
            break;
        case CLASS_HUNTER:
            UpdateInCombatAI_Hunter();
            break;
        case CLASS_MAGE:
            UpdateInCombatAI_Mage();
            break;
        case CLASS_PRIEST:
            UpdateInCombatAI_Priest();
            break;
        case CLASS_WARLOCK:
            UpdateInCombatAI_Warlock();
            break;
        case CLASS_WARRIOR:
            UpdateInCombatAI_Warrior();
            break;
        case CLASS_ROGUE:
            UpdateInCombatAI_Rogue();
            break;
        case CLASS_DRUID:
            UpdateInCombatAI_Druid();
            break;
    }

    if (me->GetVictim())
        UseTrinketEffects();
}

bool PartyBotAI::CheckForDispelTargets()
{
    if (me->GetShapeshiftForm() != FORM_NONE)
        return false;

    switch (me->GetClass())
    {
        case CLASS_PALADIN:
        {
            if (m_spells.paladin.pCleanse)
            {
                if (Unit* pFriend = SelectDispelTarget(m_spells.paladin.pCleanse))
                {
                    if (CanTryToCastSpell(pFriend, m_spells.paladin.pCleanse))
                    {
                        if (DoCastSpell(pFriend, m_spells.paladin.pCleanse) == SPELL_CAST_OK)
                            return true;
                    }
                }
            }
            break;
        }
        case CLASS_SHAMAN:
        {
            if (m_spells.shaman.pCureDisease)
            {
                if (Unit* pFriend = SelectDispelTarget(m_spells.shaman.pCureDisease))
                {
                    if (CanTryToCastSpell(pFriend, m_spells.shaman.pCureDisease))
                    {
                        if (DoCastSpell(pFriend, m_spells.shaman.pCureDisease) == SPELL_CAST_OK)
                            return true;
                    }
                }
            }

            if (m_spells.shaman.pCurePoison)
            {
                if (Unit* pFriend = SelectDispelTarget(m_spells.shaman.pCurePoison))
                {
                    if (CanTryToCastSpell(pFriend, m_spells.shaman.pCurePoison))
                    {
                        if (DoCastSpell(pFriend, m_spells.shaman.pCurePoison) == SPELL_CAST_OK)
                            return true;
                    }
                }
            }
            break;
        }
        case CLASS_MAGE:
        {
            if (m_spells.mage.pRemoveLesserCurse)
            {
                if (Unit* pFriend = SelectDispelTarget(m_spells.mage.pRemoveLesserCurse))
                {
                    if (CanTryToCastSpell(pFriend, m_spells.mage.pRemoveLesserCurse))
                    {
                        if (DoCastSpell(pFriend, m_spells.mage.pRemoveLesserCurse) == SPELL_CAST_OK)
                            return true;
                    }
                }
            }
            break;
        }
        case CLASS_PRIEST:
        {
            if (m_spells.priest.pDispelMagic)
            {
                if (Unit* pFriend = SelectDispelTarget(m_spells.priest.pDispelMagic))
                {
                    if (CanTryToCastSpell(pFriend, m_spells.priest.pDispelMagic))
                    {
                        if (DoCastSpell(pFriend, m_spells.priest.pDispelMagic) == SPELL_CAST_OK)
                            return true;
                    }
                }
            }
            if (m_spells.priest.pAbolishDisease)
            {
                if (Unit* pFriend = SelectDispelTarget(m_spells.priest.pAbolishDisease))
                {
                    if (CanTryToCastSpell(pFriend, m_spells.priest.pAbolishDisease))
                    {
                        if (DoCastSpell(pFriend, m_spells.priest.pAbolishDisease) == SPELL_CAST_OK)
                            return true;
                    }
                }
            }
            break;
        }
        case CLASS_DRUID:
        {
            SpellEntry const* pDispelSpell = m_spells.druid.pAbolishPoison ?
                m_spells.druid.pAbolishPoison :
                m_spells.druid.pCurePoison;

            if (pDispelSpell)
            {
                if (Unit* pFriend = SelectDispelTarget(pDispelSpell))
                {
                    if (CanTryToCastSpell(pFriend, pDispelSpell))
                    {
                        if (DoCastSpell(pFriend, pDispelSpell) == SPELL_CAST_OK)
                            return true;
                    }
                }
            }

            if (m_spells.druid.pRemoveCurse)
            {
                if (Unit* pFriend = SelectDispelTarget(m_spells.druid.pRemoveCurse))
                {
                    if (CanTryToCastSpell(pFriend, m_spells.druid.pRemoveCurse))
                    {
                        if (DoCastSpell(pFriend, m_spells.druid.pRemoveCurse) == SPELL_CAST_OK)
                            return true;
                    }
                }
            }
            break;
        }
    }

    return false;
}

void PartyBotAI::UpdateOutOfCombatAI_Paladin()
{
    if (m_spells.paladin.pAura &&
        CanTryToCastSpell(me, m_spells.paladin.pAura))
    {
        if (DoCastSpell(me, m_spells.paladin.pAura) == SPELL_CAST_OK)
            return;
    }

    if (m_role == ROLE_TANK &&
        m_spells.paladin.pRighteousFury &&
        CanTryToCastSpell(me, m_spells.paladin.pRighteousFury))
    {
        if (DoCastSpell(me, m_spells.paladin.pRighteousFury) == SPELL_CAST_OK)
            return;
    }

    if (m_spells.paladin.pBlessingBuff)
    {
        if (Player* pTarget = SelectBuffTarget(m_spells.paladin.pBlessingBuff))
        {
            if (CanTryToCastSpell(pTarget, m_spells.paladin.pBlessingBuff))
            {
                if (DoCastSpell(pTarget, m_spells.paladin.pBlessingBuff) == SPELL_CAST_OK)
                {
                    m_isBuffing = true;
                    me->ClearTarget();
                    return;
                }
            }
        }
    }

    if (m_isBuffing &&
       (!m_spells.paladin.pBlessingBuff ||
        !me->HasGCD(m_spells.paladin.pBlessingBuff)))
    {
        m_isBuffing = false;
    }

    if (m_role == ROLE_HEALER &&
        FindAndHealInjuredAlly())
        return;
}

void PartyBotAI::UpdateInCombatAI_Paladin()
{
    if (m_spells.paladin.pDivineShield &&
       (me->GetHealthPercent() < 20.0f) &&
       (m_role != ROLE_TANK) &&
        CanTryToCastSpell(me, m_spells.paladin.pDivineShield))
    {
        if (DoCastSpell(me, m_spells.paladin.pDivineShield) == SPELL_CAST_OK)
            return;
    }

    if (Unit* pFriend = me->FindLowestHpFriendlyUnit(30.0f, 70, true, me))
    {
        if (m_spells.paladin.pBlessingOfProtection &&
           !IsPhysicalDamageClass(pFriend->GetClass()) &&
            CanTryToCastSpell(pFriend, m_spells.paladin.pBlessingOfProtection))
        {
            if (DoCastSpell(pFriend, m_spells.paladin.pBlessingOfProtection) == SPELL_CAST_OK)
                return;
        }
        if (m_spells.paladin.pBlessingOfSacrifice &&
           (me->GetHealthPercent() > 80.0f) &&
            CanTryToCastSpell(pFriend, m_spells.paladin.pBlessingOfSacrifice))
        {
            if (DoCastSpell(pFriend, m_spells.paladin.pBlessingOfSacrifice) == SPELL_CAST_OK)
                return;
        }
        if (m_spells.paladin.pLayOnHands &&
           (pFriend->GetHealthPercent() < 15.0f) &&
            CanTryToCastSpell(pFriend, m_spells.paladin.pLayOnHands))
        {
            if (DoCastSpell(pFriend, m_spells.paladin.pLayOnHands) == SPELL_CAST_OK)
                return;
        }
    }

    if (!me->GetAttackers().empty())
    {
        if (m_spells.paladin.pHolyShield &&
            CanTryToCastSpell(me, m_spells.paladin.pHolyShield))
        {
            if (DoCastSpell(me, m_spells.paladin.pHolyShield) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.paladin.pTurnEvil &&
            m_role != ROLE_TANK)
        {
            Unit* pAttacker = SelectAttackerDifferentFrom(me->GetVictim());
            if (pAttacker && pAttacker->GetCreatureType() == CREATURE_TYPE_UNDEAD &&
                CanTryToCastSpell(pAttacker, m_spells.paladin.pTurnEvil))
            {
                if (DoCastSpell(pAttacker, m_spells.paladin.pTurnEvil) == SPELL_CAST_OK)
                    return;
            }
        }
    }

    if (GetRole() == ROLE_HEALER)
    {
        if (m_spells.paladin.pHolyShock &&
            me->GetHealthPercent() < 50.0f &&
            CanTryToCastSpell(me, m_spells.paladin.pHolyShock))
        {
            if (m_spells.paladin.pDivineFavor &&
                CanTryToCastSpell(me, m_spells.paladin.pDivineFavor))
            {
                DoCastSpell(me, m_spells.paladin.pDivineFavor);
            }

            if (DoCastSpell(me, m_spells.paladin.pHolyShock) == SPELL_CAST_OK)
                return;
        }

        if (FindAndHealInjuredAlly(80.0f, 90.0f))
            return;

        if (FindAndPreHealTarget())
            return;
    }
    else
    {
        if (m_spells.paladin.pLayOnHands &&
           (me->GetHealthPercent() < 15.0f) &&
            CanTryToCastSpell(me, m_spells.paladin.pLayOnHands))
        {
            if (DoCastSpell(me, m_spells.paladin.pLayOnHands) == SPELL_CAST_OK)
                return;
        }

        bool const hasSeal = m_spells.paladin.pSeal && me->HasAura(m_spells.paladin.pSeal->Id);

        if (!hasSeal &&
            m_spells.paladin.pSeal &&
            CanTryToCastSpell(me, m_spells.paladin.pSeal))
        {
            me->CastSpell(me, m_spells.paladin.pSeal, false);
        }

        if (Unit* pVictim = me->GetVictim())
        {
            if (hasSeal && m_spells.paladin.pJudgement &&
               (me->GetPowerPercent(POWER_MANA) > 30.0f) &&
                CanTryToCastSpell(pVictim, m_spells.paladin.pJudgement))
            {
                if (DoCastSpell(pVictim, m_spells.paladin.pJudgement) == SPELL_CAST_OK)
                    return;
            }
            if (m_spells.paladin.pHammerOfJustice &&
               (pVictim->IsNonMeleeSpellCasted() ||
               (me->GetHealthPercent() < 20.0f && !me->GetAttackers().empty())) &&
                CanTryToCastSpell(pVictim, m_spells.paladin.pHammerOfJustice))
            {
                if (DoCastSpell(pVictim, m_spells.paladin.pHammerOfJustice) == SPELL_CAST_OK)
                    return;
            }
            if (m_spells.paladin.pHammerOfWrath &&
                pVictim->GetHealthPercent() < 20.0f &&
                CanTryToCastSpell(pVictim, m_spells.paladin.pHammerOfWrath))
            {
                if (DoCastSpell(pVictim, m_spells.paladin.pHammerOfWrath) == SPELL_CAST_OK)
                    return;
            }
            if (m_spells.paladin.pConsecration &&
               (GetAttackersInRangeCount(10.0f) > 2) &&
                CanTryToCastSpell(me, m_spells.paladin.pConsecration))
            {
                if (DoCastSpell(me, m_spells.paladin.pConsecration) == SPELL_CAST_OK)
                    return;
            }
            if (m_spells.paladin.pHolyShock &&
                CanTryToCastSpell(pVictim, m_spells.paladin.pHolyShock))
            {
                if (m_spells.paladin.pDivineFavor &&
                    CanTryToCastSpell(me, m_spells.paladin.pDivineFavor))
                {
                    DoCastSpell(me, m_spells.paladin.pDivineFavor);
                }

                if (DoCastSpell(pVictim, m_spells.paladin.pHolyShock) == SPELL_CAST_OK)
                    return;
            }
            if (m_spells.paladin.pExorcism &&
                pVictim->IsCreature() &&
                (pVictim->GetCreatureType() == CREATURE_TYPE_UNDEAD) &&
                CanTryToCastSpell(pVictim, m_spells.paladin.pExorcism))
            {
                if (DoCastSpell(pVictim, m_spells.paladin.pExorcism) == SPELL_CAST_OK)
                    return;
            }
            if (m_spells.paladin.pHolyWrath &&
                pVictim->IsCreature() &&
               (pVictim->GetCreatureType() == CREATURE_TYPE_UNDEAD ||
                pVictim->GetCreatureType() == CREATURE_TYPE_DEMON) &&
               (me->GetAttackers().size() < 3) && // too much pushback
                CanTryToCastSpell(pVictim, m_spells.paladin.pHolyWrath))
            {
                if (DoCastSpell(pVictim, m_spells.paladin.pHolyWrath) == SPELL_CAST_OK)
                    return;
            }
            if (me->GetMotionMaster()->GetCurrentMovementGeneratorType() == IDLE_MOTION_TYPE
                && !me->CanReachWithMeleeAutoAttack(pVictim))
            {
                BeginChasing(pVictim);
            }
        }
    }

    if (m_spells.paladin.pBlessingOfFreedom &&
       (me->HasUnitState(UNIT_STATE_ROOT) || me->HasAuraType(SPELL_AURA_MOD_DECREASE_SPEED)) &&
        CanTryToCastSpell(me, m_spells.paladin.pBlessingOfFreedom))
    {
        if (DoCastSpell(me, m_spells.paladin.pBlessingOfFreedom) == SPELL_CAST_OK)
            return;
    }

    if (GetRole() != ROLE_HEALER &&
        me->GetHealthPercent() < 30.0f)
        HealInjuredTarget(me);
}

void PartyBotAI::UpdateOutOfCombatAI_Shaman()
{
    if (m_spells.shaman.pWeaponBuff &&
        CanTryToCastSpell(me, m_spells.shaman.pWeaponBuff))
    {
        if (CastWeaponBuff(m_spells.shaman.pWeaponBuff, EQUIPMENT_SLOT_MAINHAND) == SPELL_CAST_OK)
            return;
    }

    if (m_spells.shaman.pLightningShield &&
        CanTryToCastSpell(me, m_spells.shaman.pLightningShield))
    {
        if (DoCastSpell(me, m_spells.shaman.pLightningShield) == SPELL_CAST_OK)
            return;
    }

    if (m_role == ROLE_HEALER &&
        FindAndHealInjuredAlly())
        return;

    if (me->GetVictim())
    {
        if (SummonShamanTotems())
            return;

        UpdateInCombatAI_Shaman();
    }
}

void PartyBotAI::UpdateInCombatAI_Shaman()
{
    if (m_spells.shaman.pManaTideTotem &&
       (me->GetPowerPercent(POWER_MANA) < 50.0f) &&
        CanTryToCastSpell(me, m_spells.shaman.pManaTideTotem))
    {
        if (DoCastSpell(me, m_spells.shaman.pManaTideTotem) == SPELL_CAST_OK)
            return;
    }

    if (GetRole() != ROLE_HEALER)
    {
        if (Unit* pVictim = me->GetVictim())
        {
            if (m_spells.shaman.pElementalMastery &&
                me->GetAttackers().empty() &&
                CanTryToCastSpell(me, m_spells.shaman.pElementalMastery))
            {
                if (DoCastSpell(me, m_spells.shaman.pElementalMastery) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.shaman.pEarthShock &&
                pVictim->IsNonMeleeSpellCasted(false, false, true) &&
                CanTryToCastSpell(pVictim, m_spells.shaman.pEarthShock))
            {
                if (DoCastSpell(pVictim, m_spells.shaman.pEarthShock) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.shaman.pFrostShock &&
                pVictim->IsMoving() &&
                CanTryToCastSpell(pVictim, m_spells.shaman.pFrostShock))
            {
                if (DoCastSpell(pVictim, m_spells.shaman.pFrostShock) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.shaman.pStormstrike &&
                CanTryToCastSpell(pVictim, m_spells.shaman.pStormstrike))
            {
                if (DoCastSpell(pVictim, m_spells.shaman.pStormstrike) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.shaman.pChainLightning &&
                CanTryToCastSpell(pVictim, m_spells.shaman.pChainLightning))
            {
                if (DoCastSpell(pVictim, m_spells.shaman.pChainLightning) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.shaman.pPurge &&
                IsValidDispelTarget(pVictim, m_spells.shaman.pPurge) &&
                CanTryToCastSpell(pVictim, m_spells.shaman.pPurge))
            {
                if (DoCastSpell(pVictim, m_spells.shaman.pPurge) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.shaman.pFlameShock &&
                CanTryToCastSpell(pVictim, m_spells.shaman.pFlameShock))
            {
                if (DoCastSpell(pVictim, m_spells.shaman.pFlameShock) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.shaman.pLightningBolt &&
               (GetRole() == ROLE_RANGE_DPS || !me->CanReachWithMeleeAutoAttack(pVictim)) &&
                CanTryToCastSpell(pVictim, m_spells.shaman.pLightningBolt))
            {
                if (DoCastSpell(pVictim, m_spells.shaman.pLightningBolt) == SPELL_CAST_OK)
                    return;
            }
        }
    }

    if (SummonShamanTotems())
        return;

    if (GetRole() == ROLE_HEALER)
    {
        if (FindAndHealInjuredAlly(50.0f, 90.0f))
            return;

        if (FindAndPreHealTarget())
            return;

        TraceDecision("healer_cycle_no_action", me, nullptr, "no_eligible_heal_spell_or_target",
                      static_cast<uint32>(me->GetPowerPercent(POWER_MANA) * 100.0f));
    }
    else
    {
        if (me->GetHealthPercent() < 20.0f)
        {
            if (!HealInjuredTarget(me))
                TraceDecision("healing_skipped", me, nullptr, "self_heal_spell_unavailable", 0);
        }
        else
            TraceDecision("healing_skipped", me, nullptr, "role_not_healer", static_cast<uint32>(GetRole()));
    }
}

void PartyBotAI::UpdateOutOfCombatAI_Hunter()
{
    if (m_spells.hunter.pAspectOfTheHawk &&
        CanTryToCastSpell(me, m_spells.hunter.pAspectOfTheHawk))
    {
        if (DoCastSpell(me, m_spells.hunter.pAspectOfTheHawk) == SPELL_CAST_OK)
            return;
    }

    if (Unit* pVictim = me->GetVictim())
    {
        if (m_spells.hunter.pHuntersMark &&
            CanTryToCastSpell(pVictim, m_spells.hunter.pHuntersMark))
        {
            if (DoCastSpell(pVictim, m_spells.hunter.pHuntersMark) == SPELL_CAST_OK)
                return;
        }

        if (Pet* pPet = me->GetPet())
        {
            if (!pPet->GetVictim())
            {
                pPet->GetCharmInfo()->SetIsCommandAttack(true);
                pPet->AI()->AttackStart(pVictim);
            }
        }

        UpdateInCombatAI_Hunter();
    }
    else
        SummonPetIfNeeded();
}

void PartyBotAI::UpdateInCombatAI_Hunter()
{
    if (Unit* pVictim = me->GetVictim())
    {
        if (me->GetMotionMaster()->GetCurrentMovementGeneratorType() == IDLE_MOTION_TYPE
            && me->GetDistance(pVictim) > 30.0f)
        {
            BeginChasing(pVictim);
        }

        if (m_spells.hunter.pVolley &&
           (me->GetEnemyCountInRadiusAround(pVictim, 10.0f) > 2) &&
            CanTryToCastSpell(pVictim, m_spells.hunter.pVolley))
        {
            if (DoCastSpell(pVictim, m_spells.hunter.pVolley) == SPELL_CAST_OK)
                return;
        }

        if (me->HasSpell(PB_SPELL_AUTO_SHOT) &&
            !me->IsMoving() &&
            (me->GetCombatDistance(pVictim) > 8.0f) &&
            !me->IsNonMeleeSpellCasted())
        {
            switch (me->CastSpell(pVictim, PB_SPELL_AUTO_SHOT, false))
            {
                case SPELL_FAILED_NEED_AMMO:
                case SPELL_FAILED_NO_AMMO:
                {
                    AddHunterAmmo();
                    break;
                }
            }
        }

        if (m_spells.hunter.pConcussiveShot &&
            pVictim->IsMoving() && (pVictim->GetVictim() == me) &&
            CanTryToCastSpell(pVictim, m_spells.hunter.pConcussiveShot))
        {
            if (DoCastSpell(pVictim, m_spells.hunter.pConcussiveShot) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.hunter.pAimedShot &&
            CanTryToCastSpell(pVictim, m_spells.hunter.pAimedShot))
        {
            if (DoCastSpell(pVictim, m_spells.hunter.pAimedShot) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.hunter.pArcaneShot &&
            CanTryToCastSpell(pVictim, m_spells.hunter.pArcaneShot))
        {
            if (DoCastSpell(pVictim, m_spells.hunter.pArcaneShot) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.hunter.pSerpentSting &&
            CanTryToCastSpell(pVictim, m_spells.hunter.pSerpentSting))
        {
            if (DoCastSpell(pVictim, m_spells.hunter.pSerpentSting) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.hunter.pMultiShot &&
            CanTryToCastSpell(pVictim, m_spells.hunter.pMultiShot))
        {
            if (DoCastSpell(pVictim, m_spells.hunter.pMultiShot) == SPELL_CAST_OK)
                return;
        }

        if (GetAttackersInRangeCount(8.0f))
        {
            Unit* pAttacker = *me->GetAttackers().begin();

            if (m_spells.hunter.pScareBeast &&
                CanTryToCastSpell(pAttacker, m_spells.hunter.pScareBeast))
            {
                if (DoCastSpell(pAttacker, m_spells.hunter.pScareBeast) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.hunter.pDisengage &&
                CanTryToCastSpell(pAttacker, m_spells.hunter.pDisengage))
            {
                if (DoCastSpell(pAttacker, m_spells.hunter.pDisengage) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.hunter.pAspectOfTheMonkey &&
                CanTryToCastSpell(me, m_spells.hunter.pAspectOfTheMonkey))
            {
                if (DoCastSpell(me, m_spells.hunter.pAspectOfTheMonkey) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.hunter.pFeignDeath &&
               (me->GetHealthPercent() < 20.0f) &&
                CanTryToCastSpell(me, m_spells.hunter.pFeignDeath))
            {
                if (DoCastSpell(me, m_spells.hunter.pFeignDeath) == SPELL_CAST_OK)
                    return;
            }
        }

        if (pVictim->CanReachWithMeleeAutoAttack(me))
        {
            if (m_spells.hunter.pWingClip &&
                CanTryToCastSpell(pVictim, m_spells.hunter.pWingClip))
            {
                DoCastSpell(pVictim, m_spells.hunter.pWingClip);
            }

            if (m_spells.hunter.pMongooseBite &&
                CanTryToCastSpell(pVictim, m_spells.hunter.pMongooseBite))
            {
                DoCastSpell(pVictim, m_spells.hunter.pMongooseBite);
            }

            if (m_spells.hunter.pRaptorStrike &&
                CanTryToCastSpell(pVictim, m_spells.hunter.pRaptorStrike))
            {
                DoCastSpell(pVictim, m_spells.hunter.pRaptorStrike);
            }
        }
        else
        {
            if (m_spells.hunter.pAspectOfTheHawk &&
                CanTryToCastSpell(me, m_spells.hunter.pAspectOfTheHawk))
            {
                if (DoCastSpell(me, m_spells.hunter.pAspectOfTheHawk) == SPELL_CAST_OK)
                    return;
            }
        }

        if (!me->HasUnitState(UNIT_STATE_ROOT) &&
            (me->GetCombatDistance(pVictim) < 8.0f) &&
            (GetRole() != ROLE_MELEE_DPS) &&
             me->GetMotionMaster()->GetCurrentMovementGeneratorType() != DISTANCING_MOTION_TYPE)
        {
            if (!me->IsStopped())
                me->StopMoving();
            me->GetMotionMaster()->Clear();
            if (RunAwayFromTarget(pVictim))
                return;
        }
    }
}

void PartyBotAI::UpdateOutOfCombatAI_Mage()
{
    SpellEntry const* pBuffSpell = nullptr;
    if (Player* pTarget = SelectBuffTarget(m_spells.mage.pArcaneIntellect, m_spells.mage.pArcaneBrilliance, pBuffSpell))
    {
        if (CanTryToCastSpell(pTarget, pBuffSpell))
        {
            if (DoCastSpell(pTarget, pBuffSpell) == SPELL_CAST_OK)
            {
                m_isBuffing = true;
                me->ClearTarget();
                return;
            }
        }
    }

    if (m_spells.mage.pIceArmor &&
        CanTryToCastSpell(me, m_spells.mage.pIceArmor))
    {
        if (DoCastSpell(me, m_spells.mage.pIceArmor) == SPELL_CAST_OK)
        {
            m_isBuffing = true;
            me->ClearTarget();
            return;
        }
    }

    if (m_spells.mage.pIceBarrier &&
        CanTryToCastSpell(me, m_spells.mage.pIceBarrier))
    {
        if (DoCastSpell(me, m_spells.mage.pIceBarrier) == SPELL_CAST_OK)
        {
            m_isBuffing = true;
            me->ClearTarget();
            return;
        }
    }

    if (m_isBuffing &&
       (!m_spells.mage.pArcaneIntellect ||
        !me->HasGCD(m_spells.mage.pArcaneIntellect)))
    {
        m_isBuffing = false;
    }

    if (me->GetVictim())
        UpdateInCombatAI_Mage();
}

void PartyBotAI::UpdateInCombatAI_Mage()
{
    if (Unit* pVictim = me->GetVictim())
    {
        if (m_spells.mage.pCombustion &&
            CanTryToCastSpell(me, m_spells.mage.pCombustion))
        {
            if (DoCastSpell(me, m_spells.mage.pCombustion) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.mage.pPyroblast &&
           ((m_spells.mage.pPresenceOfMind && me->HasAura(m_spells.mage.pPresenceOfMind->Id)) ||
            (!pVictim->IsInCombat() && (pVictim->GetMaxHealth() > me->GetMaxHealth()) && (me->GetDistance(pVictim) > 30.0f))) &&
            CanTryToCastSpell(pVictim, m_spells.mage.pPyroblast))
        {
            if (DoCastSpell(pVictim, m_spells.mage.pPyroblast) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.mage.pIceBlock &&
           (me->GetHealthPercent() < 10.0f) &&
            CanTryToCastSpell(me, m_spells.mage.pIceBlock))
        {
            if (DoCastSpell(me, m_spells.mage.pIceBlock) == SPELL_CAST_OK)
                return;
        }

        if (me->GetMotionMaster()->GetCurrentMovementGeneratorType() == IDLE_MOTION_TYPE
            && me->GetDistance(pVictim) > 30.0f)
        {
            BeginChasing(pVictim);
        }
        else if (GetAttackersInRangeCount(10.0f))
        {
            if (m_spells.mage.pManaShield &&
               (me->GetPowerPercent(POWER_MANA) > 20.0f) &&
                CanTryToCastSpell(me, m_spells.mage.pManaShield))
            {
                if (DoCastSpell(me, m_spells.mage.pManaShield) == SPELL_CAST_OK)
                    return;
            }

            if ((GetRole() != ROLE_MELEE_DPS) &&
                (me->GetMotionMaster()->GetCurrentMovementGeneratorType() != DISTANCING_MOTION_TYPE))
            {
                if (m_spells.mage.pBlink &&
                    (me->HasUnitState(UNIT_STATE_CAN_NOT_MOVE) ||
                        me->HasAuraType(SPELL_AURA_MOD_DECREASE_SPEED)) &&
                    CanTryToCastSpell(me, m_spells.mage.pBlink))
                {
                    if (me->GetMotionMaster()->GetCurrentMovementGeneratorType())
                        me->GetMotionMaster()->Clear();

                    if (DoCastSpell(me, m_spells.mage.pBlink) == SPELL_CAST_OK)
                        return;
                }

                if (!me->HasUnitState(UNIT_STATE_CAN_NOT_MOVE))
                {
                    if (m_spells.mage.pFrostNova &&
                       !pVictim->HasUnitState(UNIT_STATE_ROOT) &&
                       !pVictim->HasUnitState(UNIT_STATE_CAN_NOT_REACT_OR_LOST_CONTROL) &&
                        CanTryToCastSpell(me, m_spells.mage.pFrostNova))
                    {
                        DoCastSpell(me, m_spells.mage.pFrostNova);
                    }

                    if (RunAwayFromTarget(pVictim))
                    {
                        me->SetCasterChaseDistance(25.0f);
                        return;
                    }
                }
            }
        }

        uint32 const enemiesNearCaster = me->GetEnemyCountInRadiusAround(me, 10.0f);
        if (enemiesNearCaster > 1)
        {
            if (m_spells.mage.pConeofCold && !me->IsMoving() &&
                CanTryToCastSpell(me, m_spells.mage.pConeofCold))
            {
                if (DoCastSpell(pVictim, m_spells.mage.pConeofCold) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.mage.pBlastWave &&
                CanTryToCastSpell(me, m_spells.mage.pBlastWave))
            {
                if (DoCastSpell(me, m_spells.mage.pBlastWave) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.mage.pArcaneExplosion &&
                CanTryToCastSpell(me, m_spells.mage.pArcaneExplosion))
            {
                if (DoCastSpell(me, m_spells.mage.pArcaneExplosion) == SPELL_CAST_OK)
                    return;
            }
        }
        else if (m_spells.mage.pArcaneExplosion)
        {
            TraceDecision("aoe_skipped", me, m_spells.mage.pArcaneExplosion,
                          "insufficient_enemies_near_caster", enemiesNearCaster);
        }

        if (me->GetMotionMaster()->GetCurrentMovementGeneratorType() == DISTANCING_MOTION_TYPE)
            return;

        if (m_spells.mage.pCounterspell &&
            pVictim->IsNonMeleeSpellCasted(false, false, true) &&
            CanTryToCastSpell(pVictim, m_spells.mage.pCounterspell))
        {
            if (DoCastSpell(pVictim, m_spells.mage.pCounterspell) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.mage.pBlizzard &&
           (me->GetEnemyCountInRadiusAround(pVictim, 10.0f) > 2) &&
            CanTryToCastSpell(pVictim, m_spells.mage.pBlizzard))
        {
            if (DoCastSpell(pVictim, m_spells.mage.pBlizzard) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.mage.pPolymorph)
        {
            if (Unit* pTarget = SelectAttackerDifferentFrom(pVictim))
            {
                if (pTarget->GetHealthPercent() > 20.0f &&
                    CanTryToCastSpell(pTarget, m_spells.mage.pPolymorph) &&
                    CanUseCrowdControl(m_spells.mage.pPolymorph, pTarget))
                {
                    if (DoCastSpell(pTarget, m_spells.mage.pPolymorph) == SPELL_CAST_OK)
                        return;
                }
            }
        }

        if (m_spells.mage.pArcanePower &&
            (me->GetPowerPercent(POWER_MANA) > 50.0f) &&
            CanTryToCastSpell(me, m_spells.mage.pArcanePower))
        {
            if (DoCastSpell(me, m_spells.mage.pArcanePower) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.mage.pPresenceOfMind &&
           (me->GetPowerPercent(POWER_MANA) > 50.0f) &&
            CanTryToCastSpell(me, m_spells.mage.pPresenceOfMind))
        {
            if (DoCastSpell(me, m_spells.mage.pPresenceOfMind) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.mage.pScorch &&
           (pVictim->GetHealthPercent() < 20.0f) &&
            CanTryToCastSpell(pVictim, m_spells.mage.pScorch))
        {
            if (DoCastSpell(pVictim, m_spells.mage.pScorch) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.mage.pFrostbolt &&
            CanTryToCastSpell(pVictim, m_spells.mage.pFrostbolt))
        {
            if (DoCastSpell(pVictim, m_spells.mage.pFrostbolt) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.mage.pFireBlast &&
            CanTryToCastSpell(pVictim, m_spells.mage.pFireBlast))
        {
            if (DoCastSpell(pVictim, m_spells.mage.pFireBlast) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.mage.pFireball &&
            CanTryToCastSpell(pVictim, m_spells.mage.pFireball))
        {
            if (DoCastSpell(pVictim, m_spells.mage.pFireball) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.mage.pEvocation &&
           (me->GetPowerPercent(POWER_MANA) < 30.0f) &&
           (GetAttackersInRangeCount(10.0f) == 0) &&
            CanTryToCastSpell(me, m_spells.mage.pEvocation))
        {
            if (DoCastSpell(me, m_spells.mage.pEvocation) == SPELL_CAST_OK)
                return;
        }

        if (me->HasSpell(PB_SPELL_SHOOT_WAND) &&
           !me->IsMoving() &&
           (me->GetPowerPercent(POWER_MANA) < 5.0f) &&
           !me->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
            me->CastSpell(pVictim, PB_SPELL_SHOOT_WAND, false);
    }
}

void PartyBotAI::UpdateOutOfCombatAI_Priest()
{
    SpellEntry const* pBuffSpell = nullptr;
    if (Player* pTarget = SelectBuffTarget(m_spells.priest.pPowerWordFortitude, m_spells.priest.pPrayerofFortitude, pBuffSpell))
    {
        if (CanTryToCastSpell(pTarget, pBuffSpell))
        {
            if (DoCastSpell(pTarget, pBuffSpell) == SPELL_CAST_OK)
            {
                m_isBuffing = true;
                me->ClearTarget();
                return;
            }
        }
    }

    if (Player* pTarget = SelectBuffTarget(m_spells.priest.pDivineSpirit, m_spells.priest.pPrayerofSpirit, pBuffSpell))
    {
        if (CanTryToCastSpell(pTarget, pBuffSpell))
        {
            if (DoCastSpell(pTarget, pBuffSpell) == SPELL_CAST_OK)
            {
                m_isBuffing = true;
                me->ClearTarget();
                return;
            }
        }
    }

    if (Player* pTarget = SelectBuffTarget(m_spells.priest.pShadowProtection, m_spells.priest.pPrayerofShadowProtection, pBuffSpell))
    {
        if (CanTryToCastSpell(pTarget, pBuffSpell))
        {
            if (DoCastSpell(pTarget, pBuffSpell) == SPELL_CAST_OK)
            {
                m_isBuffing = true;
                me->ClearTarget();
                return;
            }
        }
    }

    if (m_spells.priest.pInnerFire &&
        CanTryToCastSpell(me, m_spells.priest.pInnerFire))
    {
        if (DoCastSpell(me, m_spells.priest.pInnerFire) == SPELL_CAST_OK)
        {
            m_isBuffing = true;
            me->ClearTarget();
            return;
        }
    }

    if (m_isBuffing &&
       (!m_spells.priest.pPowerWordFortitude ||
        !me->HasGCD(m_spells.priest.pPowerWordFortitude)))
    {
        m_isBuffing = false;
    }

    if (m_role == ROLE_HEALER &&
        FindAndHealInjuredAlly())
        return;

    if (me->GetVictim())
        UpdateInCombatAI_Priest();
}

void PartyBotAI::UpdateInCombatAI_Priest()
{
    if (m_spells.priest.pPowerWordShield &&
        CanTryToCastSpell(me, m_spells.priest.pPowerWordShield))
    {
        if (DoCastSpell(me, m_spells.priest.pPowerWordShield) == SPELL_CAST_OK)
            return;
    }

    if (!me->GetAttackers().empty() &&
        m_role != ROLE_TANK)
    {
        if (m_spells.priest.pFade &&
            CanTryToCastSpell(me, m_spells.priest.pFade))
        {
            if (DoCastSpell(me, m_spells.priest.pFade) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.priest.pShackleUndead)
        {
            Unit* pAttacker = *me->GetAttackers().begin();
            if ((pAttacker->GetHealth() > me->GetHealth()) &&
                CanTryToCastSpell(pAttacker, m_spells.priest.pShackleUndead) &&
                CanUseCrowdControl(m_spells.priest.pShackleUndead, pAttacker))
            {
                if (DoCastSpell(pAttacker, m_spells.priest.pShackleUndead) == SPELL_CAST_OK)
                    return;
            }
        }
    }

    if (m_spells.priest.pInnerFocus &&
       (me->GetPowerPercent(POWER_MANA) < 50.0f) &&
        CanTryToCastSpell(me, m_spells.priest.pInnerFocus))
    {
        DoCastSpell(me, m_spells.priest.pInnerFocus);
    }

    if (GetRole() == ROLE_HEALER || (!me->GetVictim() && me->GetShapeshiftForm() == FORM_NONE))
    {
        // Shield allies being attacked.
        if (m_spells.priest.pPowerWordShield)
        {
            if (Player* pTarget = SelectShieldTarget())
            {
                if (CanTryToCastSpell(pTarget, m_spells.priest.pPowerWordShield))
                {
                    if (DoCastSpell(pTarget, m_spells.priest.pPowerWordShield) == SPELL_CAST_OK)
                        return;
                }
            }
        }

        // Direct heal more seriously injured.
        if (Unit* pTarget = SelectHealTarget(60.0f, 80.0f))
            if (HealInjuredTargetDirect(pTarget))
                return;

        // Apply HoT aura for small injuries.
        if (Unit* pTarget = SelectPeriodicHealTarget(80.0f, 90.0f))
            if (HealInjuredTargetPeriodic(pTarget))
                return;

        if (GetRole() == ROLE_HEALER && FindAndPreHealTarget())
            return;

        if (GetRole() == ROLE_HEALER)
            TraceDecision("healer_cycle_no_action", me, nullptr, "no_eligible_heal_spell_or_target",
                          static_cast<uint32>(me->GetPowerPercent(POWER_MANA) * 100.0f));
    }
    else if (Unit* pVictim = me->GetVictim())
    {
        if (GetRole() != ROLE_HEALER)
            TraceDecision("healing_skipped", me, nullptr, "role_not_healer", static_cast<uint32>(GetRole()));

        if (m_spells.priest.pShadowform &&
            CanTryToCastSpell(me, m_spells.priest.pShadowform))
        {
            if (DoCastSpell(me, m_spells.priest.pShadowform) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.priest.pSilence &&
            pVictim->IsNonMeleeSpellCasted() &&
            CanTryToCastSpell(pVictim, m_spells.priest.pSilence))
        {
            if (DoCastSpell(pVictim, m_spells.priest.pSilence) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.priest.pVampiricEmbrace &&
            CanTryToCastSpell(pVictim, m_spells.priest.pVampiricEmbrace))
        {
            if (DoCastSpell(pVictim, m_spells.priest.pVampiricEmbrace) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.priest.pMindBlast &&
            CanTryToCastSpell(pVictim, m_spells.priest.pMindBlast))
        {
            if (DoCastSpell(pVictim, m_spells.priest.pMindBlast) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.priest.pShadowWordPain &&
            CanTryToCastSpell(pVictim, m_spells.priest.pShadowWordPain))
        {
            if (DoCastSpell(pVictim, m_spells.priest.pShadowWordPain) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.priest.pDevouringPlague &&
            CanTryToCastSpell(pVictim, m_spells.priest.pDevouringPlague))
        {
            if (DoCastSpell(pVictim, m_spells.priest.pDevouringPlague) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.priest.pPsychicScream &&
            GetAttackersInRangeCount(10.0f) &&
            CanTryToCastSpell(me, m_spells.priest.pPsychicScream))
        {
            if (DoCastSpell(me, m_spells.priest.pPsychicScream) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.priest.pManaBurn &&
           (pVictim->GetPowerType() == POWER_MANA) &&
            CanTryToCastSpell(pVictim, m_spells.priest.pManaBurn))
        {
            if (DoCastSpell(pVictim, m_spells.priest.pManaBurn) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.priest.pMindFlay &&
           (!GetAttackersInRangeCount(10.0f) || me->HasAuraType(SPELL_AURA_SCHOOL_ABSORB)) &&
            CanTryToCastSpell(pVictim, m_spells.priest.pMindFlay))
        {
            if (DoCastSpell(pVictim, m_spells.priest.pMindFlay) == SPELL_CAST_OK)
                return;
        }

        if (me->GetMotionMaster()->GetCurrentMovementGeneratorType() == IDLE_MOTION_TYPE
            && me->GetDistance(pVictim) > 30.0f)
        {
            BeginChasing(pVictim);
        }

        if (me->GetShapeshiftForm() == FORM_NONE)
        {
            if (m_spells.priest.pHolyNova &&
                GetAttackersInRangeCount(10.0f) > 2 &&
                CanTryToCastSpell(me, m_spells.priest.pHolyNova))
            {
                if (DoCastSpell(me, m_spells.priest.pHolyNova) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.priest.pSmite &&
                CanTryToCastSpell(pVictim, m_spells.priest.pSmite))
            {
                if (DoCastSpell(pVictim, m_spells.priest.pSmite) == SPELL_CAST_OK)
                    return;
            }
        }

        if (me->HasSpell(PB_SPELL_SHOOT_WAND) &&
           !me->IsMoving() &&
           (me->GetPowerPercent(POWER_MANA) < 10.0f) &&
           !me->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
            me->CastSpell(pVictim, PB_SPELL_SHOOT_WAND, false);
    }
}

void PartyBotAI::UpdateOutOfCombatAI_Warlock()
{
    if (m_spells.warlock.pDetectInvisibility)
    {
        if (Player* pTarget = SelectBuffTarget(m_spells.warlock.pDetectInvisibility))
        {
            if (CanTryToCastSpell(pTarget, m_spells.warlock.pDetectInvisibility))
            {
                if (DoCastSpell(pTarget, m_spells.warlock.pDetectInvisibility) == SPELL_CAST_OK)
                {
                    m_isBuffing = true;
                    me->ClearTarget();
                    return;
                }
            }
        }
    }

    if (m_spells.warlock.pDemonArmor &&
        CanTryToCastSpell(me, m_spells.warlock.pDemonArmor))
    {
        if (DoCastSpell(me, m_spells.warlock.pDemonArmor) == SPELL_CAST_OK)
        {
            m_isBuffing = true;
            me->ClearTarget();
            return;
        }
    }

    if (m_isBuffing &&
       (!m_spells.warlock.pDetectInvisibility ||
        !me->HasGCD(m_spells.warlock.pDetectInvisibility)))
    {
        m_isBuffing = false;
    }

    if (Unit* pVictim = me->GetVictim())
    {
        if (Pet* pPet = me->GetPet())
        {
            if (!pPet->GetVictim())
            {
                pPet->GetCharmInfo()->SetIsCommandAttack(true);
                pPet->AI()->AttackStart(pVictim);
            }
        }

        UpdateInCombatAI_Warlock();
    }
    else
        SummonPetIfNeeded();
}

void PartyBotAI::UpdateInCombatAI_Warlock()
{
    if (Unit* pVictim = me->GetVictim())
    {
        if (m_spells.warlock.pDeathCoil &&
           (pVictim->CanReachWithMeleeAutoAttack(me) || pVictim->IsNonMeleeSpellCasted()) &&
            CanTryToCastSpell(pVictim, m_spells.warlock.pDeathCoil))
        {
            if (DoCastSpell(pVictim, m_spells.warlock.pDeathCoil) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warlock.pShadowburn &&
           (pVictim->GetHealthPercent() < 10.0f) &&
            CanTryToCastSpell(pVictim, m_spells.warlock.pShadowburn))
        {
            if (DoCastSpell(pVictim, m_spells.warlock.pShadowburn) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warlock.pSearingPain &&
           (pVictim->GetHealthPercent() < 20.0f) &&
            CanTryToCastSpell(pVictim, m_spells.warlock.pSearingPain))
        {
            if (DoCastSpell(pVictim, m_spells.warlock.pSearingPain) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warlock.pBanish &&
            me->GetAttackers().size() > 1)
        {
            Unit* pAttacker = *me->GetAttackers().begin();
            if ((pAttacker->GetHealth() > me->GetHealth()) &&
                CanTryToCastSpell(pAttacker, m_spells.warlock.pBanish))
            {
                if (DoCastSpell(pAttacker, m_spells.warlock.pBanish) == SPELL_CAST_OK)
                    return;
            }
        }

        if (m_spells.warlock.pRainOfFire &&
           (me->GetEnemyCountInRadiusAround(pVictim, 10.0f) > 2) &&
            CanTryToCastSpell(pVictim, m_spells.warlock.pRainOfFire))
        {
            if (DoCastSpell(pVictim, m_spells.warlock.pRainOfFire) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warlock.pDemonicSacrifice)
        {
            if (Pet* pPet = me->GetPet())
            {
                if (pPet->IsAlive() &&
                    CanTryToCastSpell(pPet, m_spells.warlock.pDemonicSacrifice))
                {
                    if (DoCastSpell(pPet, m_spells.warlock.pDemonicSacrifice) == SPELL_CAST_OK)
                        return;
                }
            }
        }

        if (m_spells.warlock.pImmolate &&
            CanTryToCastSpell(pVictim, m_spells.warlock.pImmolate))
        {
            if (DoCastSpell(pVictim, m_spells.warlock.pImmolate) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warlock.pConflagrate &&
            CanTryToCastSpell(pVictim, m_spells.warlock.pConflagrate))
        {
            if (DoCastSpell(pVictim, m_spells.warlock.pConflagrate) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warlock.pCorruption &&
            CanTryToCastSpell(pVictim, m_spells.warlock.pCorruption))
        {
            if (DoCastSpell(pVictim, m_spells.warlock.pCorruption) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warlock.pSiphonLife &&
           (me->GetHealthPercent() < 80.0f) &&
            CanTryToCastSpell(pVictim, m_spells.warlock.pSiphonLife))
        {
            if (DoCastSpell(pVictim, m_spells.warlock.pSiphonLife) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warlock.pDrainLife &&
           (me->GetHealthPercent() < 30.0f) &&
            CanTryToCastSpell(pVictim, m_spells.warlock.pDrainLife))
        {
            if (DoCastSpell(pVictim, m_spells.warlock.pDrainLife) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warlock.pFear &&
            pVictim->GetVictim() == me &&
            CanTryToCastSpell(pVictim, m_spells.warlock.pFear))
        {
            if (DoCastSpell(pVictim, m_spells.warlock.pFear) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warlock.pCurseofAgony &&
            CanTryToCastSpell(pVictim, m_spells.warlock.pCurseofAgony))
        {
            if (DoCastSpell(pVictim, m_spells.warlock.pCurseofAgony) == SPELL_CAST_OK)
                return;
        }

        if (me->GetMotionMaster()->GetCurrentMovementGeneratorType() == IDLE_MOTION_TYPE
            && me->GetDistance(pVictim) > 30.0f)
        {
            BeginChasing(pVictim);
        }

        if (m_spells.warlock.pHowlofTerror &&
            GetAttackersInRangeCount(10.0f) > 1 &&
            CanTryToCastSpell(me, m_spells.warlock.pHowlofTerror))
        {
            if (DoCastSpell(me, m_spells.warlock.pHowlofTerror) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warlock.pShadowBolt &&
            CanTryToCastSpell(pVictim, m_spells.warlock.pShadowBolt))
        {
            if (DoCastSpell(pVictim, m_spells.warlock.pShadowBolt) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warlock.pLifeTap &&
           (me->GetPowerPercent(POWER_MANA) < 10.0f) &&
           (me->GetHealthPercent() > 70.0f) &&
            CanTryToCastSpell(me, m_spells.warlock.pLifeTap))
        {
            if (DoCastSpell(me, m_spells.warlock.pLifeTap) == SPELL_CAST_OK)
                return;
        }

        if (me->HasSpell(PB_SPELL_SHOOT_WAND) &&
           !me->IsMoving() &&
           (me->GetPowerPercent(POWER_MANA) < 5.0f) &&
           !me->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
            me->CastSpell(pVictim, PB_SPELL_SHOOT_WAND, false);
    }
}

void PartyBotAI::UpdateOutOfCombatAI_Warrior()
{
    if (m_spells.warrior.pBattleStance &&
        CanTryToCastSpell(me, m_spells.warrior.pBattleStance))
    {
        if (DoCastSpell(me, m_spells.warrior.pBattleStance) == SPELL_CAST_OK)
            return;
    }

    if (m_spells.warrior.pBattleShout &&
       !me->HasAura(m_spells.warrior.pBattleShout->Id))
    {
        if (CanTryToCastSpell(me, m_spells.warrior.pBattleShout))
            DoCastSpell(me, m_spells.warrior.pBattleShout);
        else if (m_spells.warrior.pBloodrage &&
            (me->GetPower(POWER_RAGE) < 100) &&
            CanTryToCastSpell(me, m_spells.warrior.pBloodrage))
        {
            DoCastSpell(me, m_spells.warrior.pBloodrage);
        }
    }

    if (Unit* pVictim = me->GetVictim())
    {
        if (m_spells.warrior.pCharge &&
            CanTryToCastSpell(pVictim, m_spells.warrior.pCharge))
        {
            if (DoCastSpell(pVictim, m_spells.warrior.pCharge) == SPELL_CAST_OK)
                return;
        }
    }
}

void PartyBotAI::UpdateInCombatAI_Warrior()
{
    if (Unit* pVictim = me->GetVictim())
    {
        if (pVictim->IsNonMeleeSpellCasted(false, false, true))
        {
            if (m_spells.warrior.pPummel &&
                CanTryToCastSpell(pVictim, m_spells.warrior.pPummel))
            {
                if (DoCastSpell(pVictim, m_spells.warrior.pPummel) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.warrior.pShieldBash &&
                IsWearingShield(me) &&
                CanTryToCastSpell(pVictim, m_spells.warrior.pShieldBash))
            {
                if (DoCastSpell(pVictim, m_spells.warrior.pShieldBash) == SPELL_CAST_OK)
                    return;
            }
        }

        if (m_spells.warrior.pExecute &&
           (pVictim->GetHealthPercent() < 20.0f) &&
            CanTryToCastSpell(pVictim, m_spells.warrior.pExecute))
        {
            if (DoCastSpell(pVictim, m_spells.warrior.pExecute) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warrior.pOverpower &&
            CanTryToCastSpell(pVictim, m_spells.warrior.pOverpower))
        {
            if (DoCastSpell(pVictim, m_spells.warrior.pOverpower) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warrior.pLastStand &&
            me->GetHealthPercent() < 20.0f &&
            CanTryToCastSpell(me, m_spells.warrior.pLastStand))
        {
            if (DoCastSpell(me, m_spells.warrior.pLastStand) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warrior.pConcussionBlow &&
           (pVictim->IsNonMeleeSpellCasted() || pVictim->IsMoving() || (me->GetHealthPercent() < 50.0f)) &&
            CanTryToCastSpell(pVictim, m_spells.warrior.pConcussionBlow))
        {
            if (DoCastSpell(pVictim, m_spells.warrior.pConcussionBlow) == SPELL_CAST_OK)
                return;
        }

        if (me->GetShapeshiftForm() == FORM_DEFENSIVESTANCE &&
            IsWearingShield(me))
        {
            if (!me->GetAttackers().empty())
            {
                if (m_spells.warrior.pShieldBlock &&
                    CanTryToCastSpell(me, m_spells.warrior.pShieldBlock))
                {
                    if (DoCastSpell(me, m_spells.warrior.pShieldBlock) == SPELL_CAST_OK)
                        return;
                }

                if (m_spells.warrior.pShieldWall &&
                   (me->GetHealthPercent() < 40.0f) &&
                    CanTryToCastSpell(me, m_spells.warrior.pShieldWall))
                {
                    if (DoCastSpell(me, m_spells.warrior.pShieldWall) == SPELL_CAST_OK)
                        return;
                }
            }

            if (m_spells.warrior.pShieldSlam &&
                CanTryToCastSpell(pVictim, m_spells.warrior.pShieldSlam))
            {
                if (DoCastSpell(pVictim, m_spells.warrior.pShieldSlam) == SPELL_CAST_OK)
                    return;
            }
        }

        if (m_spells.warrior.pThunderClap &&
            m_role == ROLE_TANK &&
            CanTryToCastSpell(pVictim, m_spells.warrior.pThunderClap))
        {
            if (DoCastSpell(pVictim, m_spells.warrior.pThunderClap) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warrior.pSunderArmor &&
            m_role == ROLE_TANK &&
            CanTryToCastSpell(pVictim, m_spells.warrior.pSunderArmor))
        {
            if (DoCastSpell(pVictim, m_spells.warrior.pSunderArmor) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warrior.pHamstring &&
            pVictim->IsMoving() &&
           !pVictim->HasUnitState(UNIT_STATE_ROOT) &&
           !pVictim->HasAuraType(SPELL_AURA_MOD_DECREASE_SPEED) &&
            CanTryToCastSpell(pVictim, m_spells.warrior.pHamstring))
        {
            if (DoCastSpell(pVictim, m_spells.warrior.pHamstring) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warrior.pRend &&
            CanTryToCastSpell(pVictim, m_spells.warrior.pRend))
        {
            if (DoCastSpell(pVictim, m_spells.warrior.pRend) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warrior.pIntimidatingShout &&
           (me->GetHealthPercent() < 30.0f) &&
           (GetAttackersInRangeCount(10.0f) > 2) &&
            CanTryToCastSpell(pVictim, m_spells.warrior.pIntimidatingShout))
        {
            if (DoCastSpell(pVictim, m_spells.warrior.pIntimidatingShout) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warrior.pRetaliation &&
           (GetAttackersInRangeCount(10.0f) > 2) &&
            CanTryToCastSpell(me, m_spells.warrior.pRetaliation))
        {
            if (DoCastSpell(me, m_spells.warrior.pRetaliation) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warrior.pSweepingStrikes &&
            CanTryToCastSpell(me, m_spells.warrior.pSweepingStrikes) &&
           (me->GetEnemyCountInRadiusAround(pVictim, 10.0f) > 2))
        {
            if (DoCastSpell(me, m_spells.warrior.pSweepingStrikes) == SPELL_CAST_OK)
                return;
        }

        if (m_role != ROLE_TANK &&
           (me->GetHealthPercent() > 60.0f) && (pVictim->GetHealthPercent() > 40.0f) &&
           !me->HasUnitState(UNIT_STATE_ROOT) &&
           !me->IsImmuneToMechanic(MECHANIC_FEAR))
        {
            if (m_spells.warrior.pRecklessness &&
                CanTryToCastSpell(me, m_spells.warrior.pRecklessness))
            {
                if (DoCastSpell(me, m_spells.warrior.pRecklessness) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.warrior.pDeathWish &&
                CanTryToCastSpell(me, m_spells.warrior.pDeathWish))
            {
                if (DoCastSpell(me, m_spells.warrior.pDeathWish) == SPELL_CAST_OK)
                    return;
            }
        }

        if (m_spells.warrior.pMortalStrike &&
            CanTryToCastSpell(pVictim, m_spells.warrior.pMortalStrike))
        {
            if (DoCastSpell(pVictim, m_spells.warrior.pMortalStrike) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warrior.pBloodthirst &&
            CanTryToCastSpell(pVictim, m_spells.warrior.pBloodthirst))
        {
            if (DoCastSpell(pVictim, m_spells.warrior.pBloodthirst) == SPELL_CAST_OK)
                return;
        }

        if ((me->GetHealthPercent() < 20.0f) ||
            (m_role == ROLE_TANK && pVictim->GetLevel() >= me->GetLevel()))
        {
            if (m_spells.warrior.pDefensiveStance &&
                CanTryToCastSpell(me, m_spells.warrior.pDefensiveStance))
            {
                DoCastSpell(me, m_spells.warrior.pDefensiveStance);
            }
        }
        else
        {
            if (m_spells.warrior.pBerserkerStance &&
                CanTryToCastSpell(me, m_spells.warrior.pBerserkerStance))
            {
                DoCastSpell(me, m_spells.warrior.pBerserkerStance);
            }
        }

        if (m_spells.warrior.pIntercept &&
            CanTryToCastSpell(pVictim, m_spells.warrior.pIntercept))
        {
            if (DoCastSpell(pVictim, m_spells.warrior.pIntercept) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warrior.pWhirlwind &&
            CanTryToCastSpell(me, m_spells.warrior.pWhirlwind))
        {
            if (DoCastSpell(me, m_spells.warrior.pWhirlwind) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warrior.pDisarm &&
            IsMeleeWeaponClass(pVictim->GetClass()) &&
            CanTryToCastSpell(pVictim, m_spells.warrior.pDisarm))
        {
            if (DoCastSpell(pVictim, m_spells.warrior.pDisarm) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.warrior.pDemoralizingShout &&
            m_role == ROLE_TANK &&
            CanTryToCastSpell(me, m_spells.warrior.pDemoralizingShout))
        {
            if (DoCastSpell(me, m_spells.warrior.pDemoralizingShout) == SPELL_CAST_OK)
                return;
        }

        if (me->GetMotionMaster()->GetCurrentMovementGeneratorType() == IDLE_MOTION_TYPE
            && !me->CanReachWithMeleeAutoAttack(pVictim))
        {
            BeginChasing(pVictim);
        }

        if (me->GetPower(POWER_RAGE) > 300)
        {
            if (m_spells.warrior.pCleave && me->GetEnemyCountInRadiusAround(pVictim, 8.0f) > 1)
            {
                if (CanTryToCastSpell(pVictim, m_spells.warrior.pCleave))
                {
                    if (DoCastSpell(pVictim, m_spells.warrior.pCleave) == SPELL_CAST_OK)
                        return;
                }
            }
            else
            {
                if (m_spells.warrior.pHeroicStrike &&
                    CanTryToCastSpell(pVictim, m_spells.warrior.pHeroicStrike))
                {
                    if (DoCastSpell(pVictim, m_spells.warrior.pHeroicStrike) == SPELL_CAST_OK)
                        return;
                }
            }
        }
    }
    else // no victim
    {
        if (m_spells.warrior.pBattleShout &&
            CanTryToCastSpell(me, m_spells.warrior.pBattleShout))
        {
            if (DoCastSpell(me, m_spells.warrior.pBattleShout) == SPELL_CAST_OK)
                return;
        }
    }
}

bool PartyBotAI::ShouldEnterStealth() const
{
    if (me->IsMounted())
        return false;

    if (me->GetVictim() || me->InBattleGround() || me->IsFFAPvP())
        return true;

    if (me->GetHealthPercent() < 10.0f)
        return true;

    if (Player* pLeader = GetPartyLeader())
    {
        if (pLeader->IsDead() || pLeader->IsFeigningDeathSuccessfully() ||
            pLeader->HasAuraType(SPELL_AURA_MOD_STEALTH) ||
            pLeader->HasAuraType(SPELL_AURA_MOD_INVISIBILITY))
            return true;
    }

    return false;
}

bool PartyBotAI::EnterStealthIfNeeded(SpellEntry const* pStealthSpell)
{
    if (pStealthSpell)
    {
        bool const shouldStealth = ShouldEnterStealth();

        if (me->HasAura(pStealthSpell->Id))
        {
            if (!shouldStealth)
                me->RemoveAurasDueToSpellByCancel(pStealthSpell->Id);
        }
        else
        {
            if (shouldStealth &&
                CanTryToCastSpell(me, pStealthSpell) &&
                DoCastSpell(me, pStealthSpell) == SPELL_CAST_OK)
                return true;
        }
    }

    return false;
}

void PartyBotAI::UpdateOutOfCombatAI_Rogue()
{
    if (m_spells.rogue.pMainHandPoison &&
        CanTryToCastSpell(me, m_spells.rogue.pMainHandPoison))
    {
        if (CastWeaponBuff(m_spells.rogue.pMainHandPoison, EQUIPMENT_SLOT_MAINHAND) == SPELL_CAST_OK)
            return;
    }

    if (m_spells.rogue.pOffHandPoison &&
        CanTryToCastSpell(me, m_spells.rogue.pOffHandPoison))
    {
        if (CastWeaponBuff(m_spells.rogue.pOffHandPoison, EQUIPMENT_SLOT_OFFHAND) == SPELL_CAST_OK)
            return;
    }

    if (EnterStealthIfNeeded(m_spells.rogue.pStealth))
        return;

    if (me->GetVictim())
        UpdateInCombatAI_Rogue();
}

void PartyBotAI::UpdateInCombatAI_Rogue()
{
    if (Unit* pVictim = me->GetVictim())
    {
        if (me->HasAuraType(SPELL_AURA_MOD_STEALTH))
        {
            if (m_spells.rogue.pPremeditation &&
                CanTryToCastSpell(pVictim, m_spells.rogue.pPremeditation))
            {
                DoCastSpell(pVictim, m_spells.rogue.pPremeditation);
            }

            if (pVictim->IsCaster())
            {
                if (m_spells.rogue.pGarrote &&
                    CanTryToCastSpell(pVictim, m_spells.rogue.pGarrote))
                {
                    if (DoCastSpell(pVictim, m_spells.rogue.pGarrote) == SPELL_CAST_OK)
                        return;
                }
            }
            else
            {
                if (m_spells.rogue.pAmbush &&
                    CanTryToCastSpell(pVictim, m_spells.rogue.pAmbush))
                {
                    if (DoCastSpell(pVictim, m_spells.rogue.pAmbush) == SPELL_CAST_OK)
                        return;
                }

                if (m_spells.rogue.pCheapShot &&
                    CanTryToCastSpell(pVictim, m_spells.rogue.pCheapShot))
                {
                    if (DoCastSpell(pVictim, m_spells.rogue.pCheapShot) == SPELL_CAST_OK)
                        return;
                }
            }
        }
        else
        {
            if (m_spells.rogue.pVanish &&
                (me->GetHealthPercent() < 10.0f))
            {
                if (m_spells.rogue.pPreparation &&
                    !me->IsSpellReady(m_spells.rogue.pVanish) &&
                    CanTryToCastSpell(me, m_spells.rogue.pPreparation))
                {
                    if (DoCastSpell(me, m_spells.rogue.pPreparation) == SPELL_CAST_OK)
                        return;
                }

                if (CanTryToCastSpell(me, m_spells.rogue.pVanish))
                {
                    if (DoCastSpell(me, m_spells.rogue.pVanish) == SPELL_CAST_OK)
                    {
                        if (RunAwayFromTarget(pVictim))
                            return;
                    }
                }
            }
        }

        if (me->GetComboPoints() > 4)
        {
            std::vector<SpellEntry const*> vSpells;

            // Give priority to Slice and Dice over other finishing moves.
            if (m_spells.rogue.pSliceAndDice &&
               !me->HasAura(m_spells.rogue.pSliceAndDice->Id) &&
                pVictim->GetHealthPercent() > 10.0f)
                vSpells.push_back(m_spells.rogue.pSliceAndDice);
            else
            {
                if (m_spells.rogue.pEviscerate)
                    vSpells.push_back(m_spells.rogue.pEviscerate);
                if (m_spells.rogue.pKidneyShot && !pVictim->IsImmuneToMechanic(MECHANIC_STUN))
                    vSpells.push_back(m_spells.rogue.pKidneyShot);
                if (m_spells.rogue.pExposeArmor)
                    vSpells.push_back(m_spells.rogue.pExposeArmor);
                if (m_spells.rogue.pRupture)
                    vSpells.push_back(m_spells.rogue.pRupture);
            }

            if (!vSpells.empty())
            {
                SpellEntry const* pComboSpell = SelectRandomContainerElement(vSpells);
                if (CanTryToCastSpell(pVictim, pComboSpell))
                {
                    if (DoCastSpell(pVictim, pComboSpell) == SPELL_CAST_OK)
                        return;
                }
            }
        }

        if (m_spells.rogue.pBlind)
        {
            if (Unit* pTarget = SelectAttackerDifferentFrom(pVictim))
            {
                if (CanTryToCastSpell(pTarget, m_spells.rogue.pBlind) &&
                    CanUseCrowdControl(m_spells.rogue.pBlind, pTarget))
                {
                    if (DoCastSpell(pTarget, m_spells.rogue.pBlind) == SPELL_CAST_OK)
                    {
                        me->AttackStop();
                        AttackStart(pVictim);
                        return;
                    }
                }
            }
        }

        if (m_spells.rogue.pAdrenalineRush &&
           !me->GetPower(POWER_ENERGY) &&
            CanTryToCastSpell(me, m_spells.rogue.pAdrenalineRush))
        {
            if (DoCastSpell(me, m_spells.rogue.pAdrenalineRush) == SPELL_CAST_OK)
                return;
        }

        if (pVictim->IsNonMeleeSpellCasted())
        {
            if (m_spells.rogue.pGouge &&
                CanTryToCastSpell(pVictim, m_spells.rogue.pGouge))
            {
                if (DoCastSpell(pVictim, m_spells.rogue.pGouge) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.rogue.pKick &&
                CanTryToCastSpell(pVictim, m_spells.rogue.pKick))
            {
                if (DoCastSpell(pVictim, m_spells.rogue.pKick) == SPELL_CAST_OK)
                    return;
            }
        }

        if (!me->HasAuraType(SPELL_AURA_MOD_STEALTH))
        {
            if (m_spells.rogue.pEvasion &&
               (me->GetHealthPercent() < 80.0f) &&
               ((GetAttackersInRangeCount(10.0f) > 2) || !IsRangedDamageClass(pVictim->GetClass())) &&
                CanTryToCastSpell(me, m_spells.rogue.pEvasion))
            {
                if (DoCastSpell(me, m_spells.rogue.pEvasion) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.rogue.pColdBlood &&
                CanTryToCastSpell(me, m_spells.rogue.pColdBlood))
            {
                DoCastSpell(me, m_spells.rogue.pColdBlood);
            }

            if (m_spells.rogue.pBladeFlurry &&
                CanTryToCastSpell(me, m_spells.rogue.pBladeFlurry))
            {
                if (DoCastSpell(me, m_spells.rogue.pBladeFlurry) == SPELL_CAST_OK)
                    return;
            }
        }

        if (m_spells.rogue.pBackstab &&
            CanTryToCastSpell(pVictim, m_spells.rogue.pBackstab))
        {
            if (DoCastSpell(pVictim, m_spells.rogue.pBackstab) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.rogue.pGhostlyStrike &&
            CanTryToCastSpell(pVictim, m_spells.rogue.pGhostlyStrike))
        {
            if (DoCastSpell(pVictim, m_spells.rogue.pGhostlyStrike) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.rogue.pHemorrhage &&
            CanTryToCastSpell(pVictim, m_spells.rogue.pHemorrhage))
        {
            if (DoCastSpell(pVictim, m_spells.rogue.pHemorrhage) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.rogue.pSinisterStrike &&
            CanTryToCastSpell(pVictim, m_spells.rogue.pSinisterStrike))
        {
            if (DoCastSpell(pVictim, m_spells.rogue.pSinisterStrike) == SPELL_CAST_OK)
                return;
        }

        if (m_spells.rogue.pSprint &&
           !me->HasUnitState(UNIT_STATE_ROOT) &&
           !me->CanReachWithMeleeAutoAttack(pVictim) &&
            CanTryToCastSpell(me, m_spells.rogue.pSprint))
        {
            if (DoCastSpell(me, m_spells.rogue.pSprint) == SPELL_CAST_OK)
                return;
        }
    }
}

bool PartyBotAI::EnterCombatDruidForm()
{
    if (m_spells.druid.pCatForm &&
        GetRole() == ROLE_MELEE_DPS &&
        CanTryToCastSpell(me, m_spells.druid.pCatForm))
    {
        if (DoCastSpell(me, m_spells.druid.pCatForm) == SPELL_CAST_OK)
            return true;
    }

    if (m_spells.druid.pBearForm &&
       (m_role == ROLE_TANK || GetRole() == ROLE_MELEE_DPS) &&
        CanTryToCastSpell(me, m_spells.druid.pBearForm))
    {
        if (DoCastSpell(me, m_spells.druid.pBearForm) == SPELL_CAST_OK)
            return true;
    }

    if (m_spells.druid.pMoonkinForm &&
        GetRole() == ROLE_RANGE_DPS &&
        CanTryToCastSpell(me, m_spells.druid.pMoonkinForm))
    {
        if (DoCastSpell(me, m_spells.druid.pMoonkinForm) == SPELL_CAST_OK)
            return true;
    }

    return false;
}

void PartyBotAI::UpdateOutOfCombatAI_Druid()
{
    // Make sure bot leaves combat form if his role is changed to healer.
    if (GetRole() == ROLE_HEALER && me->GetShapeshiftForm() != FORM_NONE &&
        me->HasAuraType(SPELL_AURA_MOD_SHAPESHIFT))
    {
        me->RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT);
        return;
    }

    SpellEntry const* pBuffSpell = nullptr;
    if (Player* pTarget = SelectBuffTarget(m_spells.druid.pMarkoftheWild, m_spells.druid.pGiftoftheWild, pBuffSpell))
    {
        if (CanTryToCastSpell(pTarget, pBuffSpell))
        {
            if (DoCastSpell(pTarget, pBuffSpell) == SPELL_CAST_OK)
            {
                m_isBuffing = true;
                me->ClearTarget();
                return;
            }
        }
    }

    if (m_spells.druid.pThorns)
    {
        if (Player* pTarget = SelectBuffTarget(m_spells.druid.pThorns))
        {
            if (CanTryToCastSpell(pTarget, m_spells.druid.pThorns))
            {
                if (DoCastSpell(pTarget, m_spells.druid.pThorns) == SPELL_CAST_OK)
                {
                    m_isBuffing = true;
                    me->ClearTarget();
                    return;
                }
            }
        }
    }

    if (m_spells.druid.pNaturesGrasp &&
        CanTryToCastSpell(me, m_spells.druid.pNaturesGrasp))
    {
        if (DoCastSpell(me, m_spells.druid.pNaturesGrasp) == SPELL_CAST_OK)
            return;
    }

    if (m_isBuffing &&
       (!m_spells.druid.pMarkoftheWild ||
        !me->HasGCD(m_spells.druid.pMarkoftheWild)))
    {
        m_isBuffing = false;
    }

    if (me->GetShapeshiftForm() == FORM_NONE)
    {
        if (EnterCombatDruidForm())
            return;

        if ((me->GetPowerPercent(POWER_MANA) > 80.0f) &&
            FindAndHealInjuredAlly())
            return;
    }
    else if (me->GetShapeshiftForm() == FORM_CAT)
    {
        if (EnterStealthIfNeeded(m_spells.druid.pProwl))
            return;
    }

    if (me->GetVictim())
        UpdateInCombatAI_Druid();
}

void PartyBotAI::UpdateInCombatAI_Druid()
{
    ShapeshiftForm const form = me->GetShapeshiftForm();

    // Healers must leave combat forms before trying to heal the party.
    if (GetRole() == ROLE_HEALER && form != FORM_NONE &&
        me->HasAuraType(SPELL_AURA_MOD_SHAPESHIFT))
    {
        TraceDecision("healing_skipped", me, nullptr, "druid_healer_leaving_shapeshift_form",
                      static_cast<uint32>(form));
        me->RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT);
        return;
    }

    if (m_spells.druid.pBarkskin &&
        (form == FORM_NONE || form == FORM_MOONKIN) &&
        (me->GetHealthPercent() < 50.0f) &&
        CanTryToCastSpell(me, m_spells.druid.pBarkskin))
    {
        if (DoCastSpell(me, m_spells.druid.pBarkskin) == SPELL_CAST_OK)
            return;
    }

    if (form == FORM_NONE)
    {
        if (m_spells.druid.pHibernate &&
            m_role != ROLE_TANK &&
            !me->GetAttackers().empty())
        {
            Unit* pAttacker = *me->GetAttackers().begin();
            if (CanTryToCastSpell(pAttacker, m_spells.druid.pHibernate) &&
                CanUseCrowdControl(m_spells.druid.pHibernate, pAttacker))
            {
                if (DoCastSpell(pAttacker, m_spells.druid.pHibernate) == SPELL_CAST_OK)
                    return;
            }
        }

        // Prioritize applying HoTs.
        if (Unit* pTarget = SelectPeriodicHealTarget(80.0f, 90.0f))
            if (HealInjuredTargetPeriodic(pTarget))
                return;

        // Direct heal.
        if (Unit* pTarget = SelectHealTarget(60.0f, 70.0f))
            if (HealInjuredTargetDirect(pTarget))
                return;

        if (m_spells.druid.pInnervate &&
           (me->GetHealthPercent() > 40.0f) &&
           (me->GetPowerPercent(POWER_MANA) < 10.0f) &&
            CanTryToCastSpell(me, m_spells.druid.pInnervate))
        {
            if (DoCastSpell(me, m_spells.druid.pInnervate) == SPELL_CAST_OK)
                return;
        }

        if (GetRole() == ROLE_HEALER && FindAndPreHealTarget())
            return;

        if (GetRole() == ROLE_HEALER)
            TraceDecision("healer_cycle_no_action", me, nullptr, "no_eligible_heal_spell_or_target",
                          static_cast<uint32>(me->GetPowerPercent(POWER_MANA) * 100.0f));

        if (EnterCombatDruidForm())
            return;
    }

    if (form != FORM_NONE && GetRole() == ROLE_HEALER)
        TraceDecision("healing_skipped", me, nullptr, "druid_form_prevents_healing",
                      static_cast<uint32>(form));

    Unit* pVictim = me->GetVictim();
    if (!pVictim)
        return;

    if (form != FORM_NONE &&
        me->HasUnitState(UNIT_STATE_ROOT) &&
        me->HasAuraType(SPELL_AURA_MOD_SHAPESHIFT) &&
        (m_role != ROLE_TANK || !me->CanReachWithMeleeAutoAttack(pVictim)))
        me->RemoveSpellsCausingAura(SPELL_AURA_MOD_SHAPESHIFT);

    if (GetRole() == ROLE_HEALER)
        return;

    switch (form)
    {
        case FORM_CAT:
        {
            if (me->HasDistanceCasterMovement())
                me->SetCasterChaseDistance(0.0f);

            if (me->GetMotionMaster()->GetCurrentMovementGeneratorType() == IDLE_MOTION_TYPE
                && !me->CanReachWithMeleeAutoAttack(pVictim))
            {
                BeginChasing(pVictim);
            }

            if (me->HasAuraType(SPELL_AURA_MOD_STEALTH))
            {
                if (m_spells.druid.pPounce &&
                    CanTryToCastSpell(pVictim, m_spells.druid.pPounce))
                {
                    if (DoCastSpell(pVictim, m_spells.druid.pPounce) == SPELL_CAST_OK)
                        return;
                }
                if (m_spells.druid.pRavage &&
                    CanTryToCastSpell(pVictim, m_spells.druid.pRavage))
                {
                    if (DoCastSpell(pVictim, m_spells.druid.pRavage) == SPELL_CAST_OK)
                        return;
                }
                if (m_spells.druid.pTigersFury &&
                    CanTryToCastSpell(me, m_spells.druid.pTigersFury))
                {
                    if (DoCastSpell(me, m_spells.druid.pTigersFury) == SPELL_CAST_OK)
                        return;
                }
                return;
            }

            if (m_spells.druid.pCower &&
                GetAttackersInRangeCount(8.0f))
            {
                Unit* pAttacker = *me->GetAttackers().begin();
                if (CanTryToCastSpell(me, m_spells.druid.pCower))
                {
                    if (DoCastSpell(me, m_spells.druid.pCower) == SPELL_CAST_OK)
                        return;
                }
            }

            if (me->GetComboPoints() > 4)
            {
                if (m_spells.druid.pFerociousBite &&
                    CanTryToCastSpell(pVictim, m_spells.druid.pFerociousBite))
                {
                    if (DoCastSpell(pVictim, m_spells.druid.pFerociousBite) == SPELL_CAST_OK)
                        return;
                }

                if (m_spells.druid.pRip &&
                    CanTryToCastSpell(pVictim, m_spells.druid.pRip))
                {
                    if (DoCastSpell(pVictim, m_spells.druid.pRip) == SPELL_CAST_OK)
                        return;
                }
            }

            if (!me->CanReachWithMeleeAutoAttack(pVictim))
            {
                if (m_spells.druid.pFaerieFireFeral &&
                    CanTryToCastSpell(pVictim, m_spells.druid.pFaerieFireFeral))
                {
                    if (DoCastSpell(pVictim, m_spells.druid.pFaerieFireFeral) == SPELL_CAST_OK)
                        return;
                }

                if (m_spells.druid.pDash &&
                    pVictim->IsMoving() &&
                    CanTryToCastSpell(me, m_spells.druid.pDash))
                {
                    if (DoCastSpell(me, m_spells.druid.pDash) == SPELL_CAST_OK)
                        return;
                }
            }

            if (m_spells.druid.pShred &&
                CanTryToCastSpell(pVictim, m_spells.druid.pShred))
            {
                if (DoCastSpell(pVictim, m_spells.druid.pShred) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.druid.pRake &&
                CanTryToCastSpell(pVictim, m_spells.druid.pRake))
            {
                if (DoCastSpell(pVictim, m_spells.druid.pRake) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.druid.pClaw &&
                CanTryToCastSpell(pVictim, m_spells.druid.pClaw))
            {
                if (DoCastSpell(pVictim, m_spells.druid.pClaw) == SPELL_CAST_OK)
                    return;
            }

            break;
        }
        case FORM_BEAR:
        case FORM_DIREBEAR:
        {
            if (me->HasDistanceCasterMovement())
                me->SetCasterChaseDistance(0.0f);

            if (me->GetMotionMaster()->GetCurrentMovementGeneratorType() == IDLE_MOTION_TYPE
                && !me->CanReachWithMeleeAutoAttack(pVictim))
            {
                BeginChasing(pVictim);
            }

            if (m_spells.druid.pFeralCharge &&
                CanTryToCastSpell(pVictim, m_spells.druid.pFeralCharge))
            {
                if (DoCastSpell(pVictim, m_spells.druid.pFeralCharge) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.druid.pBash &&
                CanTryToCastSpell(pVictim, m_spells.druid.pBash))
            {
                if (DoCastSpell(pVictim, m_spells.druid.pBash) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.druid.pFrenziedRegeneration &&
                (me->GetHealthPercent() < 30.0f) &&
                CanTryToCastSpell(me, m_spells.druid.pFrenziedRegeneration))
            {
                if (DoCastSpell(me, m_spells.druid.pFrenziedRegeneration) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.druid.pFaerieFireFeral &&
                CanTryToCastSpell(pVictim, m_spells.druid.pFaerieFireFeral))
            {
                if (DoCastSpell(pVictim, m_spells.druid.pFaerieFireFeral) == SPELL_CAST_OK)
                    return;
            }

            if ((me->GetPower(POWER_RAGE) > 800) ||
                (GetAttackersInRangeCount(10.0f) > 1))
            {
                if (m_spells.druid.pDemoralizingRoar &&
                    CanTryToCastSpell(pVictim, m_spells.druid.pDemoralizingRoar))
                {
                    if (DoCastSpell(pVictim, m_spells.druid.pDemoralizingRoar) == SPELL_CAST_OK)
                        return;
                }

                if (m_spells.druid.pSwipe &&
                    CanTryToCastSpell(pVictim, m_spells.druid.pSwipe))
                {
                    if (DoCastSpell(pVictim, m_spells.druid.pSwipe) == SPELL_CAST_OK)
                        return;
                }
            }

            if (m_spells.druid.pMaul &&
                CanTryToCastSpell(pVictim, m_spells.druid.pMaul))
            {
                if (DoCastSpell(pVictim, m_spells.druid.pMaul) == SPELL_CAST_OK)
                    return;
            }
            break;
        }
        case FORM_NONE:
        case FORM_MOONKIN:
        {
            if (me->GetMotionMaster()->GetCurrentMovementGeneratorType() == IDLE_MOTION_TYPE &&
                me->GetDistance(pVictim) > 30.0f)
            {
                BeginChasing(pVictim);
            }
            else if (pVictim->CanReachWithMeleeAutoAttack(me) &&
                    (pVictim->GetVictim() == me) &&
                    !me->HasUnitState(UNIT_STATE_ROOT) &&
                    (me->GetMotionMaster()->GetCurrentMovementGeneratorType() != DISTANCING_MOTION_TYPE))
            {
                if (m_spells.druid.pEntanglingRoots &&
                    CanTryToCastSpell(pVictim, m_spells.druid.pEntanglingRoots))
                {
                    if (DoCastSpell(pVictim, m_spells.druid.pEntanglingRoots) == SPELL_CAST_OK)
                        return;
                }
                me->SetCasterChaseDistance(25.0f);
                if (RunAwayFromTarget(pVictim))
                    return;
            }

            if (m_spells.druid.pFaerieFire &&
               (pVictim->GetClass() == CLASS_ROGUE) &&
                CanTryToCastSpell(pVictim, m_spells.druid.pFaerieFire))
            {
                if (DoCastSpell(pVictim, m_spells.druid.pFaerieFire) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.druid.pInsectSwarm &&
                CanTryToCastSpell(pVictim, m_spells.druid.pInsectSwarm))
            {
                if (DoCastSpell(pVictim, m_spells.druid.pInsectSwarm) == SPELL_CAST_OK)
                    return;
            }

            if (me->GetMotionMaster()->GetCurrentMovementGeneratorType() == DISTANCING_MOTION_TYPE)
                return;

            if (m_spells.druid.pHurricane &&
               (me->GetEnemyCountInRadiusAround(pVictim, 10.0f) > 2) &&
                CanTryToCastSpell(pVictim, m_spells.druid.pHurricane))
            {
                if (DoCastSpell(pVictim, m_spells.druid.pHurricane) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.druid.pMoonfire &&
                CanTryToCastSpell(pVictim, m_spells.druid.pMoonfire))
            {
                if (DoCastSpell(pVictim, m_spells.druid.pMoonfire) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.druid.pStarfire &&
               (pVictim->GetHealthPercent() > 50.0f) &&
                CanTryToCastSpell(pVictim, m_spells.druid.pStarfire))
            {
                if (DoCastSpell(pVictim, m_spells.druid.pStarfire) == SPELL_CAST_OK)
                    return;
            }

            if (m_spells.druid.pWrath &&
                CanTryToCastSpell(pVictim, m_spells.druid.pWrath))
            {
                if (DoCastSpell(pVictim, m_spells.druid.pWrath) == SPELL_CAST_OK)
                    return;
            }

            break;
        }
    }
}
