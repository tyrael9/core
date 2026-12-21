#ifndef MANGOS_PARTYBOT_PRIEST_SMITE_DIRECT_DAMAGE_ACTION_H
#define MANGOS_PARTYBOT_PRIEST_SMITE_DIRECT_DAMAGE_ACTION_H

#include "CoreCommandAction.h"
#include "GroupRaidAssignmentAuthority.h"
#include "GroupRosterRegistry.h"
#include "GroupRaidObservationRegistry.h"
#include <memory>
#include <vector>

namespace PartyBotEngine
{
// F66j's first real direct-damage adapter is intentionally diagnostic-only:
// Priest Smite rank 1, one live hostile, and the exact Main Tank assist target.
// It is not registered by ProductionStrategies.
class PriestSmiteDirectDamageAction final : public CoreCommandAction
{
public:
    static constexpr std::uint8_t PriestClassId = 5;
    static constexpr std::uint32_t SmiteRank1SpellId = 585;

    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context,
        ActionCandidate const& candidate) const override
    {
        ThreatImpactEstimate estimate;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "priest_smite_direct_damage_runtime_unavailable";
        if (!context.coreActionRuntime ||
            !candidate.mainTankAssistGuid || !candidate.targetGuid)
            return estimate;

        estimate = context.coreActionRuntime->EstimateDirectDamageThreatImpact(
            context.GetCoreCommandDirectDamageEstimateIdentity(
                candidate.mainTankAssistGuid, candidate.targetGuid,
                candidate.spellId));
        if (!estimate.snapshotEpoch)
            estimate.snapshotEpoch = context.snapshot.epoch;
        if (estimate.reason.empty())
            estimate.reason = "priest_smite_direct_damage_estimate_unresolved";
        return estimate;
    }

    bool IsPossible(
        DecisionContext const& context,
        ActionCandidate const& candidate,
        std::string& reason) const override
    {
        if (!context.bot.isPlayerBot || !context.bot.online ||
            !context.bot.alive || context.bot.classId != PriestClassId ||
            context.bot.roleId != static_cast<std::uint8_t>(PartyRole::RangedDamage) ||
            context.bot.currentSpellId ||
            !candidate.mainTankAssistGuid || !candidate.targetGuid ||
            candidate.spellId != SmiteRank1SpellId ||
            candidate.channel != ActionChannel::GlobalCooldown ||
            !context.snapshot.groupId || !context.snapshot.hostilesComplete ||
            !context.snapshot.groupIdentity.IsValid() ||
            context.snapshot.groupIdentity.coreGroupId != context.snapshot.groupId ||
            context.snapshot.mapId != context.bot.mapId ||
            context.snapshot.instanceId != context.bot.instanceId)
        {
            reason = "priest_smite_direct_damage_invalid_actor_or_candidate";
            return false;
        }

        if (static_cast<std::uint32_t>(
                context.nowMs - context.snapshot.capturedAtMs) > 250u)
        {
            reason = "priest_smite_direct_damage_snapshot_stale";
            return false;
        }

        PartyMemberSnapshot const* mainTank = nullptr;
        std::size_t mainTankMatches = 0;
        for (PartyMemberSnapshot const& member : context.snapshot.members)
        {
            if (member.guid != candidate.mainTankAssistGuid)
                continue;
            mainTank = &member;
            ++mainTankMatches;
        }
        if (mainTankMatches != 1 || !mainTank ||
            !mainTank->online || !mainTank->alive || !mainTank->isMainTank ||
            mainTank->mapId != context.snapshot.mapId ||
            mainTank->instanceId != context.snapshot.instanceId ||
            mainTank->victimGuid != candidate.targetGuid)
        {
            reason = "priest_smite_direct_damage_main_tank_assist_unresolved";
            return false;
        }

        HostileSnapshot const* hostile = nullptr;
        std::size_t hostileMatches = 0;
        for (HostileSnapshot const& item : context.snapshot.hostiles)
        {
            if (item.guid != candidate.targetGuid)
                continue;
            hostile = &item;
            ++hostileMatches;
        }
        if (hostileMatches != 1 || !hostile || !hostile->alive ||
            hostile->crowdControlProtected ||
            hostile->victimGuid != candidate.mainTankAssistGuid)
        {
            reason = "priest_smite_direct_damage_hostile_unavailable_or_cc";
            return false;
        }

        return true;
    }

    bool IsUseful(
        DecisionContext const& context,
        ActionCandidate const& candidate,
        std::string& reason) const override
    {
        HostileSnapshot const* hostile =
            context.snapshot.FindHostile(candidate.targetGuid);
        if (!hostile || !hostile->alive || hostile->crowdControlProtected)
        {
            reason = "priest_smite_direct_damage_target_not_actionable";
            return false;
        }
        return true;
    }

protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context,
        ActionCandidate const& candidate) const override
    {
        if (!context.coreActionRuntime ||
            !context.coreActionRuntime->CanCastDirectDamage(
                context.GetCoreCommandDirectDamageIdentity(
                    candidate.mainTankAssistGuid, candidate.targetGuid,
                    candidate.spellId)))
            return Reject("priest_smite_direct_damage_live_preflight_rejected");
        return Success("priest_smite_direct_damage_live_preflight_passed");
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context,
        ActionCandidate const& candidate) override
    {
        if (!context.coreActionRuntime || !candidate.actionId ||
            candidate.threatActionId != candidate.actionId ||
            !candidate.mainTankAssistGuid || !candidate.targetGuid ||
            candidate.spellId != SmiteRank1SpellId)
            return Reject("priest_smite_direct_damage_action_identity_invalid");

        CoreCommandDirectDamageStartIdentity startIdentity;
        std::shared_ptr<GroupRaid::GroupRaidAssignmentAuthority> authority;
        GroupRaid::AuthorizedAssignment boundAssignment;
        if (!PrepareGroupRaidStartIdentity(
                context, candidate, startIdentity, authority, boundAssignment))
            return Reject("priest_smite_direct_damage_group_raid_assignment_unavailable");

        if (!context.coreActionRuntime->StartDirectDamage(startIdentity))
        {
            RejectBoundAssignment(context, startIdentity, authority, boundAssignment);
            return Reject("priest_smite_direct_damage_core_cast_rejected");
        }

        context.coordinator.InvalidateSnapshot();
        return Success("priest_smite_direct_damage_core_cast_started");
    }

private:
    static bool PrepareGroupRaidStartIdentity(
        DecisionContext const& context, ActionCandidate const& candidate,
        CoreCommandDirectDamageStartIdentity& identity,
        std::shared_ptr<GroupRaid::GroupRaidAssignmentAuthority>& authority,
        GroupRaid::AuthorizedAssignment& boundAssignment)
    {
        using namespace GroupRaid;
        identity = CoreCommandDirectDamageStartIdentity();
        authority.reset();
        boundAssignment = AuthorizedAssignment();

        identity.command = context.GetCoreCommandDirectDamageIdentity(
            candidate.mainTankAssistGuid, candidate.targetGuid, candidate.spellId);
        identity.ownerGuid = context.bot.guid;
        identity.actionId = candidate.actionId;
        identity.threatActionId = candidate.threatActionId;
        identity.encounterId = context.coordinator.GetEncounterId();
        identity.encounterGroupId = context.coordinator.GetEncounterGroupId();
        identity.encounterMapId = context.coordinator.GetEncounterMapId();
        identity.encounterInstanceId = context.coordinator.GetEncounterInstanceId();
        if (!identity.IsValid())
            return false;

        // Missing/unknown Group/Raid observation must never become Bot-local
        // production authorization. The owning-Map bridge has a simulator-only
        // fixture escape hatch and rejects this DTO in normal operation.
        if (!context.snapshot.hasGroupRaidObservation)
            return true;

        GroupIdentity const group = context.snapshot.groupIdentity;
        if (!group.IsValid() || group.coreGroupId != context.snapshot.groupId ||
            !context.snapshot.hasCompleteGroupRoster ||
            context.snapshot.groupRaidObservation.group != group ||
            context.snapshot.groupRaidObservation.completeness !=
                ObservationCompleteness::Complete ||
            context.snapshot.groupRoster.group != group ||
            context.snapshot.groupRoster.membership !=
                context.snapshot.groupRaidObservation.membership ||
            !context.coordinator.HasActiveEncounter() ||
            context.coordinator.GetEncounterGroupId() != group.coreGroupId ||
            context.coordinator.GetEncounterMapId() != context.snapshot.mapId ||
            context.coordinator.GetEncounterInstanceId() != context.snapshot.instanceId)
            return false;

        GroupRosterCursor currentRoster;
        if (!GroupRosterRegistry::Instance().CopyCurrentComplete(group, currentRoster) ||
            currentRoster.membership != context.snapshot.groupRoster.membership)
            return false;

        GroupRaidObservation currentObservation;
        if (!GroupRaidObservationRegistry::Instance().CopyCurrent(
                group, currentRoster.membership, context.nowMs,
                GroupRaidObservationRegistry::DefaultMaxSourceAgeMs,
                currentObservation) ||
            currentObservation.completeness != ObservationCompleteness::Complete ||
            currentObservation.epoch != context.snapshot.groupRaidObservation.epoch ||
            currentObservation.membership != currentRoster.membership)
            return false;

        GroupRaidObservationMember const* observedOwner = nullptr;
        std::size_t ownerMatches = 0;
        for (GroupRaidObservationMember const& member : currentObservation.members)
            if (member.rosterMember.guid == context.bot.guid)
            {
                observedOwner = &member;
                ++ownerMatches;
            }

        if (ownerMatches != 1u || !observedOwner ||
            observedOwner->rosterMember.participantKind != GroupParticipantKind::Bot ||
            !observedOwner->hasMapObservation ||
            !observedOwner->mapObservation.bindingGeneration.IsValid() ||
            observedOwner->partition.mapId != context.snapshot.mapId ||
            observedOwner->partition.instanceId != context.snapshot.instanceId ||
            !observedOwner->mapObservation.inCombat ||
            observedOwner->mapObservation.victimGuid != candidate.targetGuid)
            return false;

        MemberBindingGeneration const ownerBinding =
            observedOwner->mapObservation.bindingGeneration;
        std::vector<AuthorizedAssignment> inFlight;
        authority = GroupRaidAssignmentAuthorityRegistry::Instance().Acquire(group);
        if (!authority || !authority->CopyInFlightAssignmentsForOwner(
                context.bot.guid, ownerBinding, context.nowMs, inFlight))
            return false;

        AuthorizedAssignment const* matchingAssignment = nullptr;
        std::size_t matchingCount = 0;
        for (AuthorizedAssignment const& assignment : inFlight)
            if (assignment.slot.responsibility == AssignmentResponsibility::AddOwnership &&
                assignment.slot.subjectGuid == candidate.targetGuid &&
                assignment.lifecycle.group == group &&
                assignment.lifecycle.membership == currentRoster.membership &&
                assignment.lifecycle.ownerGuid == context.bot.guid &&
                assignment.ownerBinding == ownerBinding &&
                assignment.lifecycle.state == AssignmentState::InFlight &&
                !assignment.lifecycle.executionActionId &&
                assignment.lifecycle.sourceObservationEpoch.IsValid() &&
                assignment.lifecycle.sourceObservationEpoch.value <=
                    currentObservation.epoch.value)
            {
                matchingAssignment = &assignment;
                ++matchingCount;
            }

        if (matchingCount != 1u || !matchingAssignment)
            return false;

        // Preserve the exact authorized row used for BindAction so a synchronous
        // Core-host rejection can apply CoreActionRejected to that same generation.
        boundAssignment = *matchingAssignment;

        identity.group = group;
        identity.membership = matchingAssignment->lifecycle.membership;
        identity.assignmentId = matchingAssignment->lifecycle.id;
        identity.assignmentGeneration = matchingAssignment->lifecycle.generation;
        identity.ownerBinding = matchingAssignment->ownerBinding;
        identity.ownerGuid = matchingAssignment->lifecycle.ownerGuid;
        identity.hasGroupRaidAssignment = true;
        if (!identity.IsValid())
            return false;

        AssignmentEvent bind;
        bind.kind = AssignmentEventKind::BindAction;
        bind.group = group;
        bind.membership = currentRoster.membership;
        bind.hasEncounter = matchingAssignment->lifecycle.hasEncounter;
        bind.encounter = matchingAssignment->lifecycle.encounter;
        bind.id = matchingAssignment->lifecycle.id;
        bind.generation = matchingAssignment->lifecycle.generation;
        bind.actorGuid = context.bot.guid;
        bind.actorBinding = ownerBinding;
        bind.actionId = candidate.actionId;
        bind.actionTargetGuid = candidate.targetGuid;
        bind.actionSpellId = candidate.spellId;
        bind.nowMs = context.nowMs;
        return authority->ApplyEvent(bind) == AuthorityResult::Accepted;
    }

    static void RejectBoundAssignment(
        DecisionContext const& context,
        CoreCommandDirectDamageStartIdentity const& identity,
        std::shared_ptr<GroupRaid::GroupRaidAssignmentAuthority> const& authority,
        GroupRaid::AuthorizedAssignment const& boundAssignment)
    {
        using namespace GroupRaid;
        if (!identity.hasGroupRaidAssignment || !authority)
            return;

        AssignmentEvent rejected;
        rejected.kind = AssignmentEventKind::CoreActionRejected;
        rejected.group = boundAssignment.lifecycle.group;
        rejected.membership = boundAssignment.lifecycle.membership;
        rejected.hasEncounter = boundAssignment.lifecycle.hasEncounter;
        rejected.encounter = boundAssignment.lifecycle.encounter;
        rejected.id = boundAssignment.lifecycle.id;
        rejected.generation = boundAssignment.lifecycle.generation;
        rejected.actorGuid = identity.ownerGuid;
        rejected.actorBinding = identity.ownerBinding;
        rejected.actionId = identity.actionId;
        rejected.actionTargetGuid = identity.command.targetGuid;
        rejected.actionSpellId = identity.command.spellId;
        rejected.nowMs = context.nowMs;
        authority->ApplyEvent(rejected);
    }

    static ActionExecutionResult Reject(char const* reason)
    {
        ActionExecutionResult result;
        result.result = ActionResult::Impossible;
        result.reason = reason;
        return result;
    }

    static ActionExecutionResult Success(char const* reason)
    {
        ActionExecutionResult result;
        result.result = ActionResult::Success;
        result.reason = reason;
        return result;
    }

    std::string m_name = "core_priest_smite_direct_damage";
};
} // namespace PartyBotEngine

#endif
