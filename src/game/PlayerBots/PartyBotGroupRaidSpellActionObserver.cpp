#include "Common.h"
#include "PartyBotGroupRaidSpellActionObserver.h"
#include "PartyBotGroupRaidSpellActionCorrelationStore.h"

#include "Maps/MapRuntimeObserver.h"
#include "Maps/Map.h"
#include "Objects/Player.h"
#include "ObjectAccessor.h"
#include "Group/Group.h"
#include "World.h"

#include "Engine/GroupRaidObservationStore.h"
#include "Engine/EncounterObservationStore.h"
#include "Engine/GroupRaidObservedSpellAction.h"
#include "Engine/GroupRaidObservedSpellActionStore.h"

namespace
{
using namespace PartyBotEngine::GroupRaid;

bool ResolveCurrentSpellActionBinding(
    Player* player, Map* map, std::uint64_t spellRuntimeId,
    std::uint32_t spellId, std::uint32_t startedAtMs,
    GroupRaidSpellActionPendingObservation& output)
{
    output = GroupRaidSpellActionPendingObservation();
    if (!player || !map || !player->IsInWorld() ||
        player->GetMap() != map || !map->GetLifetimeGeneration() ||
        !player->GetMapBindingGeneration())
        return false;

    Group* const group = player->GetGroup();
    if (!group || group->isBGGroup() || !group->GetId() ||
        !group->GetLifetimeGeneration())
        return false;

    GroupIdentity const groupIdentity = {
        group->GetId(), group->GetLifetimeGeneration() };
    GroupRosterCursor roster;
    if (!CopyCurrentCompleteGroupRoster(groupIdentity, roster) ||
        !roster.membership.IsValid())
        return false;

    std::uint32_t const nowMs = WorldTimer::getMSTime();
    GroupRaidObservation observation;
    if (!CopyCurrentGroupRaidObservation(
            groupIdentity, roster.membership, nowMs,
            GroupRaidObservationDefaultMaxSourceAgeMs(), observation) ||
        observation.group != groupIdentity ||
        observation.membership != roster.membership ||
        observation.rosterType == GroupRosterType::Unknown)
        return false;

    MapPartitionIdentity const partition = {
        map->GetId(), map->GetInstanceId(), map->GetLifetimeGeneration() };
    if (!partition.IsValid())
        return false;

    GroupRaidObservationPartition const* sourcePartition = nullptr;
    std::size_t partitionMatches = 0;
    for (GroupRaidObservationPartition const& candidate : observation.partitions)
        if (candidate.partition == partition)
        {
            sourcePartition = &candidate;
            ++partitionMatches;
        }
    if (partitionMatches != 1 || !sourcePartition ||
        !sourcePartition->fresh || !sourcePartition->usable ||
        sourcePartition->completeness != ObservationCompleteness::Complete ||
        !GroupRaidObservedSpellActionSampleIsFresh(
            nowMs, sourcePartition->sampledAtMs,
            GroupRaidObservedSpellActionDefaultMaxAgeMs))
        return false;

    PartyBotEngine::Guid const actorGuid = player->GetObjectGuid().GetRawValue();
    GroupRaidObservationMember const* actor = nullptr;
    std::size_t actorMatches = 0;
    for (GroupRaidObservationMember const& member : observation.members)
        if (member.rosterMember.guid == actorGuid)
        {
            actor = &member;
            ++actorMatches;
        }
    if (actorMatches != 1 || !actor ||
        !actor->rosterMember.IsValid(observation.rosterType) ||
        (actor->rosterMember.participantKind != GroupParticipantKind::Human &&
         actor->rosterMember.participantKind != GroupParticipantKind::Bot) ||
        actor->completeness != ObservationCompleteness::Complete ||
        !actor->hasMapObservation || actor->partition != partition ||
        actor->mapObservation.memberGuid != actorGuid ||
        actor->mapObservation.bindingGeneration.value !=
            player->GetMapBindingGeneration() ||
        !actor->mapObservation.IsValid())
        return false;

    EncounterObservationFrame encounter;
    if (!CopyCurrentEncounterObservation(
            groupIdentity, roster.membership, nowMs,
            EncounterObservationDefaultMaxSourceAgeMs(), encounter) ||
        encounter.lifecycle != EncounterLifecycleState::Active ||
        encounter.encounter.group != groupIdentity)
        return false;

    output.group = groupIdentity;
    output.membership = roster.membership;
    output.encounter = encounter.encounter;
    output.actorPartition = partition;
    output.actorBindingGeneration = actor->mapObservation.bindingGeneration;
    output.spellRuntimeId = spellRuntimeId;
    output.actorGuid = actorGuid;
    output.spellId = spellId;
    output.startedAtMs = startedAtMs;
    output.actorKind = actor->rosterMember.participantKind;
    return output.IsValid();
}

class PartyBotGroupRaidSpellActionObserver final : public MapRuntimeObserver
{
public:
    void OnPlayerSpellPreparing(
        PlayerSpellPreparingObservation const& observation) override
    {
        if (!observation.spellRuntimeId || !observation.actorGuid ||
            !observation.spellId || !observation.mapLifetimeGeneration)
            return;

        Player* const player = sObjectAccessor.FindPlayer(
            ObjectGuid(observation.actorGuid));
        Map* const map = player ? player->GetMap() : nullptr;
        if (!map || map->GetId() != observation.mapId ||
            map->GetInstanceId() != observation.instanceId ||
            map->GetLifetimeGeneration() != observation.mapLifetimeGeneration)
            return;

        GroupRaidSpellActionPendingObservation pending;
        if (!ResolveCurrentSpellActionBinding(
                player, map, observation.spellRuntimeId.Value(),
                observation.spellId, WorldTimer::getMSTime(), pending))
            return;

        PartyBotHost::RecordGroupRaidSpellActionPending(
            observation.spellRuntimeId, pending);
    }

    void OnPlayerSpellFinished(
        PlayerSpellTerminalObservation const& observation) override
    {
        if (!observation.spellRuntimeId || !observation.actorGuid ||
            !observation.spellId)
            return;

        GroupRaidSpellActionPendingObservation pending;
        if (!PartyBotHost::TakeGroupRaidSpellActionPending(
                observation.spellRuntimeId, pending) ||
            pending.actorGuid != observation.actorGuid ||
            pending.spellId != observation.spellId)
            return;

        Player* const player = sObjectAccessor.FindPlayer(
            ObjectGuid(observation.actorGuid));
        Map* const map = player ? player->GetMap() : nullptr;
        GroupRaidSpellActionPendingObservation current;
        if (!ResolveCurrentSpellActionBinding(
                player, map, observation.spellRuntimeId.Value(),
                observation.spellId, pending.startedAtMs, current) ||
            current.group != pending.group ||
            current.membership != pending.membership ||
            current.encounter != pending.encounter ||
            current.actorPartition != pending.actorPartition ||
            current.actorBindingGeneration != pending.actorBindingGeneration ||
            current.actorKind != pending.actorKind)
            return;

        std::uint32_t const finishedAtMs = WorldTimer::getMSTime();
        for (PlayerSpellTargetResultObservation const& target :
             observation.targetResults)
        {
            if (!target.targetGuid)
                continue;
            GroupRaidSpellActionTerminalObservation terminal;
            terminal.encounter = pending.encounter;
            terminal.membership = pending.membership;
            terminal.actorPartition = pending.actorPartition;
            terminal.actorBindingGeneration = pending.actorBindingGeneration;
            terminal.spellRuntimeId = observation.spellRuntimeId.Value();
            terminal.actorGuid = pending.actorGuid;
            terminal.targetGuid = target.targetGuid;
            terminal.spellId = observation.spellId;
            terminal.startedAtMs = pending.startedAtMs;
            terminal.finishedAtMs = finishedAtMs;
            terminal.castTimeMs = observation.castTimeMs;
            terminal.actorKind = pending.actorKind;
            terminal.succeeded = observation.success;
            terminal.interrupted = observation.interrupted;
            terminal.targetProcessed = target.processed;
            terminal.targetDeleted = target.deleted;
            terminal.missCondition = target.missCondition;
            terminal.reflectResult = target.reflectResult;
            GroupRaidObservedSpellActionStore::Instance().AppendTerminalObservation(
                terminal);
        }
    }

    void OnPlayerRemovingFromMap(
        PlayerRemovingFromMapObservation const& observation) override
    {
        PartyBotHost::RetireGroupRaidSpellActionCorrelationsOnPlayerRemoval(
            observation.actorGuid, observation.mapId, observation.instanceId,
            observation.mapLifetimeGeneration);
    }

    void OnMapDestroying(
        MapDestroyingObservation const& observation) override
    {
        PartyBotHost::RetireGroupRaidSpellActionCorrelationsOnMapDestroying(
            observation.mapId, observation.instanceId,
            observation.mapLifetimeGeneration);
    }
};

PartyBotGroupRaidSpellActionObserver s_groupRaidSpellActionObserver;
}

bool RegisterPartyBotGroupRaidSpellActionObserver()
{
    return RegisterMapRuntimeObserver(&s_groupRaidSpellActionObserver);
}

void UnregisterPartyBotGroupRaidSpellActionObserver()
{
    UnregisterMapRuntimeObserver(&s_groupRaidSpellActionObserver);
}
