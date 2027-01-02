#ifndef MANGOS_PARTYBOT_GROUP_RAID_OBSERVED_SPELL_ACTION_H
#define MANGOS_PARTYBOT_GROUP_RAID_OBSERVED_SPELL_ACTION_H

#include "EncounterObservationTypes.h"
#include "GroupRaidEncounterObjectiveContract.h"
#include "GroupRaidObservationTypes.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

static std::size_t const MaxGroupRaidObservedSpellActions = 256u;
static std::uint32_t const GroupRaidObservedSpellActionDefaultMaxAgeMs = 5000u;
static std::uint8_t const GroupRaidObservedSpellMissNone = 0u;
static std::uint8_t const GroupRaidObservedSpellReflectNone = 0u;

// Detached input copied from one real terminal callback and its exact
// prepare-time Group/Map/member binding. One value is produced per target row.
struct GroupRaidSpellActionTerminalObservation
{
    EncounterIdentity encounter;
    MembershipGeneration membership;
    MapPartitionIdentity actorPartition;
    MemberBindingGeneration actorBindingGeneration;
    std::uint64_t spellRuntimeId = 0;
    Guid actorGuid = 0;
    Guid targetGuid = 0;
    std::uint32_t spellId = 0;
    std::uint32_t startedAtMs = 0;
    std::uint32_t finishedAtMs = 0;
    std::uint32_t castTimeMs = 0;
    GroupParticipantKind actorKind = GroupParticipantKind::Unknown;
    bool succeeded = false;
    bool interrupted = false;
    bool targetProcessed = false;
    bool targetDeleted = false;
    std::uint8_t missCondition = GroupRaidObservedSpellMissNone;
    std::uint8_t reflectResult = GroupRaidObservedSpellReflectNone;

    bool HasPositiveHitResult() const
    {
        return succeeded && !interrupted && targetProcessed && !targetDeleted &&
            missCondition == GroupRaidObservedSpellMissNone &&
            reflectResult == GroupRaidObservedSpellReflectNone;
    }

    bool IsStructurallyValid() const
    {
        return encounter.IsValid() && membership.IsValid() && actorPartition.IsValid() &&
            actorBindingGeneration.IsValid() && spellRuntimeId != 0 &&
            actorGuid != 0 && targetGuid != 0 && spellId != 0 &&
            (actorKind == GroupParticipantKind::Human ||
             actorKind == GroupParticipantKind::Bot) &&
            ObservationSampleIsNotOlder(finishedAtMs, startedAtMs);
    }
};

// Human and Bot participants share this accepted positive-hit value.

struct GroupRaidSpellActionPendingObservation
{
    GroupIdentity group;
    MembershipGeneration membership;
    EncounterIdentity encounter;
    MapPartitionIdentity actorPartition;
    MemberBindingGeneration actorBindingGeneration;
    std::uint64_t spellRuntimeId = 0;
    Guid actorGuid = 0;
    std::uint32_t spellId = 0;
    std::uint32_t startedAtMs = 0;
    GroupParticipantKind actorKind = GroupParticipantKind::Unknown;

    bool IsValid() const
    {
        return group.IsValid() && encounter.IsValid() &&
            encounter.group == group && membership.IsValid() &&
            actorPartition.IsValid() && actorBindingGeneration.IsValid() &&
            spellRuntimeId != 0 && actorGuid != 0 && spellId != 0 &&
            (actorKind == GroupParticipantKind::Human ||
             actorKind == GroupParticipantKind::Bot);
    }
};

// Prepare-time identity only. The World reducer revalidates it and adds
// current Group/Encounter epochs after the next World observation barrier.
struct GroupRaidObservedSpellAction
{
    EncounterIdentity encounter;
    MembershipGeneration membership;
    ObservationEpoch groupObservationEpoch;
    ObservationEpoch encounterObservationEpoch;
    MapPartitionIdentity actorPartition;
    ObservationEpoch mapPartitionEpoch;
    MemberBindingGeneration actorBindingGeneration;
    std::uint64_t spellRuntimeId = 0;
    Guid actorGuid = 0;
    Guid targetGuid = 0;
    std::uint32_t spellId = 0;
    std::uint32_t startedAtMs = 0;
    std::uint32_t finishedAtMs = 0;
    std::uint32_t castTimeMs = 0;
    GroupParticipantKind actorKind = GroupParticipantKind::Unknown;

    bool IsValid() const
    {
        return encounter.IsValid() && membership.IsValid() &&
            groupObservationEpoch.IsValid() && encounterObservationEpoch.IsValid() &&
            actorPartition.IsValid() && mapPartitionEpoch.IsValid() &&
            actorBindingGeneration.IsValid() && spellRuntimeId != 0 &&
            actorGuid != 0 && targetGuid != 0 && spellId != 0 &&
            (actorKind == GroupParticipantKind::Human ||
             actorKind == GroupParticipantKind::Bot) &&
            ObservationSampleIsNotOlder(finishedAtMs, startedAtMs);
    }

    static GroupRaidObservedSpellAction FromTerminal(
        GroupRaidSpellActionTerminalObservation const& source,
        ObservationEpoch acceptedGroupEpoch,
        ObservationEpoch acceptedEncounterEpoch,
        ObservationEpoch acceptedMapEpoch)
    {
        GroupRaidObservedSpellAction action;
        action.encounter = source.encounter;
        action.membership = source.membership;
        action.groupObservationEpoch = acceptedGroupEpoch;
        action.encounterObservationEpoch = acceptedEncounterEpoch;
        action.actorPartition = source.actorPartition;
        action.mapPartitionEpoch = acceptedMapEpoch;
        action.actorBindingGeneration = source.actorBindingGeneration;
        action.spellRuntimeId = source.spellRuntimeId;
        action.actorGuid = source.actorGuid;
        action.targetGuid = source.targetGuid;
        action.spellId = source.spellId;
        action.startedAtMs = source.startedAtMs;
        action.finishedAtMs = source.finishedAtMs;
        action.castTimeMs = source.castTimeMs;
        action.actorKind = source.actorKind;
        return action;
    }
};

struct GroupRaidObservedSpellActionFrame
{
    GroupIdentity group;
    MembershipGeneration membership;
    ObservationEpoch groupObservationEpoch;
    EncounterIdentity encounter;
    ObservationEpoch encounterObservationEpoch;
    std::uint32_t sampledAtMs = 0;
    // Positive-only: completeness/absence is never inferred from this list.
    std::vector<GroupRaidObservedSpellAction> actions;
    std::uint32_t ignoredEventCount = 0;

    bool IsValid() const
    {
        if (!group.IsValid() || !membership.IsValid() ||
            !groupObservationEpoch.IsValid() || !encounter.IsValid() ||
            encounter.group != group || !encounterObservationEpoch.IsValid() ||
            actions.size() > MaxGroupRaidObservedSpellActions)
            return false;
        for (std::size_t i = 0; i < actions.size(); ++i)
        {
            GroupRaidObservedSpellAction const& action = actions[i];
            if (!action.IsValid() || action.encounter != encounter ||
                action.membership != membership ||
                action.groupObservationEpoch != groupObservationEpoch ||
                action.encounterObservationEpoch != encounterObservationEpoch)
                return false;
            for (std::size_t j = 0; j < i; ++j)
                if (actions[j].spellRuntimeId == action.spellRuntimeId &&
                    actions[j].targetGuid == action.targetGuid)
                    return false;
        }
        return true;
    }
};

enum class GroupRaidObservedSpellActionBuildResult : std::uint8_t
{
    Accepted,
    NoPositiveActions,
    InvalidGroupObservation,
    InvalidEncounterObservation,
    InvalidTimeWindow,
    TooManyEvents
};

inline bool GroupRaidObservedSpellActionSampleIsFresh(
    std::uint32_t nowMs, std::uint32_t sampledAtMs, std::uint32_t maxAgeMs)
{
    if (maxAgeMs >= 0x80000000u ||
        !ObservationSampleIsNotOlder(nowMs, sampledAtMs))
        return false;
    return static_cast<std::uint32_t>(nowMs - sampledAtMs) <= maxAgeMs;
}

inline bool GroupRaidObservedSpellActionSourceIsCurrent(
    GroupRaidObservation const& groupObservation,
    GroupRaidSpellActionTerminalObservation const& event,
    std::uint32_t nowMs, std::uint32_t maxAgeMs)
{
    if (event.encounter.group != groupObservation.group ||
        event.membership != groupObservation.membership ||
        !GroupRaidObservedSpellActionSampleIsFresh(
            nowMs, event.finishedAtMs, maxAgeMs))
        return false;

    GroupRaidObservationPartition const* partition = nullptr;
    std::size_t partitionMatches = 0;
    for (GroupRaidObservationPartition const& source : groupObservation.partitions)
        if (source.partition == event.actorPartition)
        {
            partition = &source;
            ++partitionMatches;
        }
    if (partitionMatches != 1 || !partition || !partition->epoch.IsValid() ||
        !partition->fresh ||
        !partition->usable ||
        partition->completeness != ObservationCompleteness::Complete ||
        !GroupRaidObservedSpellActionSampleIsFresh(
            nowMs, partition->sampledAtMs, maxAgeMs))
        return false;

    GroupRaidObservationMember const* actor = nullptr;
    std::size_t actorMatches = 0;
    for (GroupRaidObservationMember const& member : groupObservation.members)
        if (member.rosterMember.guid == event.actorGuid)
        {
            actor = &member;
            ++actorMatches;
        }
    if (actorMatches != 1 || !actor ||
        !actor->rosterMember.IsValid(groupObservation.rosterType) ||
        actor->rosterMember.participantKind != event.actorKind ||
        actor->completeness != ObservationCompleteness::Complete ||
        !actor->hasMapObservation ||
        actor->partition != event.actorPartition ||
        actor->mapObservation.memberGuid != event.actorGuid ||
        actor->mapObservation.bindingGeneration != event.actorBindingGeneration ||
        !actor->mapObservation.IsValid())
        return false;

    return true;
}

inline bool GroupRaidObservedSpellActionSourceIsCurrent(
    GroupRaidObservation const& groupObservation,
    GroupRaidObservedSpellActionFrame const& frame,
    GroupRaidObservedSpellAction const& action,
    std::uint32_t nowMs, std::uint32_t maxAgeMs)
{
    if (!frame.IsValid() || frame.group != groupObservation.group ||
        frame.membership != groupObservation.membership ||
        frame.groupObservationEpoch != groupObservation.epoch ||
        action.encounter != frame.encounter ||
        action.encounterObservationEpoch != frame.encounterObservationEpoch ||
        action.membership != frame.membership ||
        action.groupObservationEpoch != frame.groupObservationEpoch ||
        !action.mapPartitionEpoch.IsValid() ||
        !GroupRaidObservedSpellActionSampleIsFresh(
            nowMs, frame.sampledAtMs, maxAgeMs) ||
        !GroupRaidObservedSpellActionSampleIsFresh(
            nowMs, action.finishedAtMs, maxAgeMs))
        return false;

    GroupRaidObservationPartition const* partition = nullptr;
    std::size_t partitionMatches = 0u;
    for (GroupRaidObservationPartition const& source : groupObservation.partitions)
        if (source.partition == action.actorPartition)
        {
            partition = &source;
            ++partitionMatches;
        }
    if (partitionMatches != 1u || !partition ||
        partition->epoch != action.mapPartitionEpoch ||
        !partition->fresh || !partition->usable ||
        partition->completeness != ObservationCompleteness::Complete ||
        !GroupRaidObservedSpellActionSampleIsFresh(
            nowMs, partition->sampledAtMs, maxAgeMs))
        return false;

    GroupRaidObservationMember const* actor = nullptr;
    std::size_t actorMatches = 0u;
    for (GroupRaidObservationMember const& member : groupObservation.members)
        if (member.rosterMember.guid == action.actorGuid)
        {
            actor = &member;
            ++actorMatches;
        }
    return actorMatches == 1u && actor &&
        actor->rosterMember.IsValid(groupObservation.rosterType) &&
        actor->rosterMember.participantKind == action.actorKind &&
        actor->completeness == ObservationCompleteness::Complete &&
        actor->hasMapObservation &&
        actor->partition == action.actorPartition &&
        actor->mapObservation.memberGuid == action.actorGuid &&
        actor->mapObservation.bindingGeneration == action.actorBindingGeneration &&
        actor->mapObservation.IsValid();
}

// A Partial global Group frame may still carry positive events from a
// Complete actor partition. This builder never treats a missing terminal as
// a failed action and never infers completion from roster presence.
inline GroupRaidObservedSpellActionBuildResult BuildGroupRaidObservedSpellActionFrame(
    GroupRaidObservation const& groupObservation,
    EncounterObservationFrame const& encounterObservation,
    std::vector<GroupRaidSpellActionTerminalObservation> const& terminalEvents,
    std::uint32_t nowMs, std::uint32_t maxAgeMs,
    GroupRaidObservedSpellActionFrame& output)
{
    output = GroupRaidObservedSpellActionFrame();
    if (!groupObservation.group.IsValid() ||
        !groupObservation.membership.IsValid() ||
        !groupObservation.epoch.IsValid() ||
        !IsValidObservationCompleteness(groupObservation.completeness) ||
        !IsValidGroupRosterType(groupObservation.rosterType) ||
        groupObservation.rosterType == GroupRosterType::Unknown ||
        groupObservation.members.size() > MaxGroupRaidMembers ||
        groupObservation.partitions.size() > MaxGroupRaidPartitions ||
        !GroupRaidObservedSpellActionSampleIsFresh(
            nowMs, groupObservation.sampledAtMs, maxAgeMs))
        return GroupRaidObservedSpellActionBuildResult::InvalidGroupObservation;

    if (!encounterObservation.group.IsValid() ||
        encounterObservation.group != groupObservation.group ||
        encounterObservation.membership != groupObservation.membership ||
        !encounterObservation.encounter.IsValid() ||
        encounterObservation.encounter.group != groupObservation.group ||
        !encounterObservation.epoch.IsValid() ||
        encounterObservation.lifecycle != EncounterLifecycleState::Active)
        return GroupRaidObservedSpellActionBuildResult::InvalidEncounterObservation;

    if (maxAgeMs >= 0x80000000u ||
        !GroupRaidObservedSpellActionSampleIsFresh(
            nowMs, encounterObservation.sampledAtMs, maxAgeMs))
        return GroupRaidObservedSpellActionBuildResult::InvalidTimeWindow;
    if (terminalEvents.size() > MaxGroupRaidObservedSpellActions)
        return GroupRaidObservedSpellActionBuildResult::TooManyEvents;

    output.group = groupObservation.group;
    output.membership = groupObservation.membership;
    output.groupObservationEpoch = groupObservation.epoch;
    output.encounter = encounterObservation.encounter;
    output.encounterObservationEpoch = encounterObservation.epoch;
    output.sampledAtMs = nowMs;

    for (GroupRaidSpellActionTerminalObservation const& event : terminalEvents)
    {
        if (!event.HasPositiveHitResult() || !event.IsStructurallyValid() ||
            event.encounter != encounterObservation.encounter ||
            !GroupRaidObservedSpellActionSourceIsCurrent(
                groupObservation, event, nowMs, maxAgeMs))
        {
            ++output.ignoredEventCount;
            continue;
        }

        bool duplicate = false;
        for (GroupRaidObservedSpellAction const& existing : output.actions)
            if (existing.spellRuntimeId == event.spellRuntimeId &&
                existing.targetGuid == event.targetGuid)
            {
                duplicate = true;
                break;
            }
        if (duplicate)
        {
            ++output.ignoredEventCount;
            continue;
        }
        ObservationEpoch mapEpoch;
        for (GroupRaidObservationPartition const& source : groupObservation.partitions)
            if (source.partition == event.actorPartition)
                mapEpoch = source.epoch;
        GroupRaidObservedSpellAction action =
            GroupRaidObservedSpellAction::FromTerminal(
                event, groupObservation.epoch, encounterObservation.epoch, mapEpoch);
        output.actions.push_back(action);
    }

    if (!output.IsValid())
    {
        output = GroupRaidObservedSpellActionFrame();
        return GroupRaidObservedSpellActionBuildResult::InvalidGroupObservation;
    }
    return output.actions.empty()
        ? GroupRaidObservedSpellActionBuildResult::NoPositiveActions
        : GroupRaidObservedSpellActionBuildResult::Accepted;
}

inline bool GroupRaidObservedSpellActionMatchesObjective(
    GroupRaidObservedSpellActionFrame const& frame,
    GroupRaidObservedSpellAction const& action,
    EncounterObjectiveCandidate const& objective)
{
    if (!frame.IsValid() || !objective.IsValid() || !action.IsValid() ||
        action.encounter != objective.identity.encounter ||
        action.encounter != frame.encounter ||
        action.membership != frame.membership ||
        action.groupObservationEpoch != objective.sourceObservationEpoch ||
        action.groupObservationEpoch != frame.groupObservationEpoch ||
        action.encounterObservationEpoch != frame.encounterObservationEpoch ||
        action.targetGuid != objective.subjectGuid ||
        action.spellId != objective.successEvidence.spellId ||
        objective.successEvidence.kind !=
            EncounterObjectiveEvidenceKind::ObservedSpellAction)
        return false;
    return !objective.successEvidence.actorGuid ||
        objective.successEvidence.actorGuid == action.actorGuid;
}

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
