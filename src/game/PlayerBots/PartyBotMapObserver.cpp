#include "Common.h"
#include "PartyBotMapObserver.h"
#include "PartyBotItemUseObserver.h"
#include "PartyBotSpellActionObserver.h"
#include "PartyBotMapObservationCapture.h"
#include "PartyBotSpellActionCorrelationStore.h"
#include "PartyBotItemUseCorrelationStore.h"
#include "Maps/MapRuntimeObserver.h"
#include "Maps/Map.h"
#include "Objects/Player.h"
#include "ObjectAccessor.h"
#include "World.h"
#include "PartyBotAI.h"
#include "Engine/GroupRaidObservationStore.h"
namespace
{
class PartyBotMapObserver final : public MapRuntimeObserver
{
public:
    void OnMapUpdateFinished(Map& map) override
    {
        PartyBotHost::MapMemberPartitionFrame const frame =
            PartyBotHost::CapturePartyBotMapMemberPartitionFrame(map);
        PartyBotEngine::GroupRaid::PublishMapMemberPartitionObservationFrame(
            frame.partition, frame.sampledAtMs, frame.observations);
    }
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

        std::uint64_t const oldBindingGeneration =
            observation.mapBindingGeneration;
        if (oldBindingGeneration)
        {
            std::uint64_t const tombstoneBindingGeneration =
                NextCoreRuntimeIdentityGeneration();
            PartyBotEngine::GroupRaid::MapPartitionIdentity const partition = {
                observation.mapId, observation.instanceId,
                observation.mapLifetimeGeneration };
            PartyBotEngine::GroupRaid::InvalidateMapMemberPartitionMember(
                partition, actorGuid, oldBindingGeneration,
                tombstoneBindingGeneration, WorldTimer::getMSTime());
        }
        if (observation.groupId)
            PartyBotEngine::NotifyTargetRemovedFromMap(
                observation.groupId, observation.mapId,
                observation.instanceId, actorGuid);
    }
    void OnPointMovementFinished(
        PointMovementFinishedObservation const& observation) override
    {
        if (!observation.moverGuid || !observation.requestIdentity ||
            !observation.mapLifetimeGeneration)
            return;

        Player* const player = sObjectAccessor.FindPlayer(
            ObjectGuid(observation.moverGuid));
        if (!player || !player->IsInWorld())
            return;
        Map* const map = player->GetMap();
        if (!map || map->GetId() != observation.mapId ||
            map->GetInstanceId() != observation.instanceId ||
            map->GetLifetimeGeneration() != observation.mapLifetimeGeneration)
            return;

        PartyBotAI* const partyBotAI = dynamic_cast<PartyBotAI*>(player->AI());
        if (partyBotAI)
            partyBotAI->OnPointMovementFinished(
                observation.requestIdentity, observation.pointId,
                observation.naturalCompletion, observation.finalDistance);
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
    return true;
}
void UnregisterPartyBotMapObserver()
{
    UnregisterPartyBotSpellActionObserver();
    UnregisterPartyBotItemUseObserver();
    UnregisterMapRuntimeObserver(&s_partyBotMapObserver);
}
