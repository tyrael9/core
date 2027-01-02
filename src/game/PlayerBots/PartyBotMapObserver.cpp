#include "Common.h"
#include "PartyBotMapObserver.h"
#include "PartyBotItemUseObserver.h"
#include "PartyBotSpellActionObserver.h"
#include "PartyBotGroupRaidSpellActionObserver.h"
#include "PartyBotPointMovementObserver.h"
#include "PartyBotMapSnapshotObserver.h"
#include "PartyBotMapObjectLifecycleObserver.h"
#include "PartyBotSpellActionCorrelationStore.h"
#include "PartyBotItemUseCorrelationStore.h"
#include "Maps/MapRuntimeObserver.h"
#include "World.h"
#include "Engine/GroupRaidObservationStore.h"
#include "Engine/EncounterObservationStore.h"
#include "Engine/PartyBotEngine.h"
namespace
{
class PartyBotMapObserver final : public MapRuntimeObserver
{
public:
    void OnPlayerRemovingFromMap(
        PlayerRemovingFromMapObservation const& observation) override
    {
        std::uint64_t const actorGuid = observation.actorGuid;
        if (!actorGuid || !observation.mapLifetimeGeneration)
            return;

        PartyBotHost::RetirePartyBotSpellActionCorrelationsOnPlayerRemoval(
            actorGuid, observation.mapId, observation.instanceId,
            observation.mapLifetimeGeneration,
            observation.currentSpellRuntimeIds);
        PartyBotHost::RetirePartyBotItemUseCorrelationsOnPlayerRemoval(
            actorGuid, observation.mapId, observation.instanceId,
            observation.mapLifetimeGeneration);

        PartyBotEngine::GroupRaid::MapPartitionIdentity const partition = {
            observation.mapId, observation.instanceId,
            observation.mapLifetimeGeneration };
        std::uint64_t const oldBindingGeneration =
            observation.mapBindingGeneration;
        if (oldBindingGeneration)
        {
            std::uint64_t const tombstoneBindingGeneration =
                NextCoreRuntimeIdentityGeneration();
            PartyBotEngine::GroupRaid::InvalidateMapMemberPartitionMember(
                partition, actorGuid, oldBindingGeneration,
                tombstoneBindingGeneration, WorldTimer::getMSTime());
        }
        PartyBotEngine::GroupRaid::MarkEncounterMapPartitionIncomplete(
            partition, WorldTimer::getMSTime());
        if (observation.groupId)
            PartyBotEngine::NotifyTargetRemovedFromMap(
                observation.groupId, observation.mapId,
                observation.instanceId, actorGuid);
    }
    void OnMapDestroying(
        MapDestroyingObservation const& observation) override
    {
        PartyBotHost::RetirePartyBotSpellActionCorrelationsOnMapDestroying(
            observation.mapId, observation.instanceId,
            observation.mapLifetimeGeneration);
        PartyBotHost::RetirePartyBotItemUseCorrelationsOnMapDestroying(
            observation.mapId, observation.instanceId,
            observation.mapLifetimeGeneration);
        PartyBotEngine::GroupRaid::MapPartitionIdentity const partition = {
            observation.mapId, observation.instanceId,
            observation.mapLifetimeGeneration };
        PartyBotEngine::GroupRaid::RetireMapMemberPartition(
            partition);
        PartyBotEngine::GroupRaid::RetireEncounterMapPartition(partition);
    }

};
PartyBotMapObserver s_partyBotMapObserver;
}
bool RegisterPartyBotMapObserver()
{
    if (!RegisterMapRuntimeObserver(&s_partyBotMapObserver))
        return false;

    if (!RegisterPartyBotItemUseObserver())
    {
        UnregisterMapRuntimeObserver(&s_partyBotMapObserver);
        return false;
    }

    if (!RegisterPartyBotSpellActionObserver())
    {
        UnregisterPartyBotItemUseObserver();
        UnregisterMapRuntimeObserver(&s_partyBotMapObserver);
        return false;
    }

    if (!RegisterPartyBotPointMovementObserver())
    {
        UnregisterPartyBotSpellActionObserver();
        UnregisterPartyBotItemUseObserver();
        UnregisterMapRuntimeObserver(&s_partyBotMapObserver);
        return false;
    }

    if (!RegisterPartyBotMapSnapshotObserver())
    {
        UnregisterPartyBotPointMovementObserver();
        UnregisterPartyBotSpellActionObserver();
        UnregisterPartyBotItemUseObserver();
        UnregisterMapRuntimeObserver(&s_partyBotMapObserver);
        return false;
    }

    if (!RegisterPartyBotMapObjectLifecycleObserver())
    {
        UnregisterPartyBotMapSnapshotObserver();
        UnregisterPartyBotPointMovementObserver();
        UnregisterPartyBotSpellActionObserver();
        UnregisterPartyBotItemUseObserver();
        UnregisterMapRuntimeObserver(&s_partyBotMapObserver);
        return false;
    }

    if (!RegisterPartyBotGroupRaidSpellActionObserver())
    {
        UnregisterPartyBotMapObjectLifecycleObserver();
        UnregisterPartyBotMapSnapshotObserver();
        UnregisterPartyBotPointMovementObserver();
        UnregisterPartyBotSpellActionObserver();
        UnregisterPartyBotItemUseObserver();
        UnregisterMapRuntimeObserver(&s_partyBotMapObserver);
        return false;
    }
    return true;
}
void UnregisterPartyBotMapObserver()
{
    UnregisterPartyBotGroupRaidSpellActionObserver();
    UnregisterPartyBotMapObjectLifecycleObserver();
    UnregisterPartyBotMapSnapshotObserver();
    UnregisterPartyBotPointMovementObserver();
    UnregisterPartyBotSpellActionObserver();
    UnregisterPartyBotItemUseObserver();
    UnregisterMapRuntimeObserver(&s_partyBotMapObserver);
}
