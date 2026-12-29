#include "Common.h"
#include "PartyBotMapObserver.h"
#include "PartyBotItemUseObserver.h"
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

        PartyBotAI* const partyBotAI = dynamic_cast<PartyBotAI*>(player->AI());
        if (!partyBotAI)
            return;

        std::uint64_t encounterId = 0;
        std::uint64_t traceTargetGuid = 0;
        bool engineAction = false;
        std::uint64_t const actionId = partyBotAI->OnSpellCastPreparing(
            observation.spellId, observation.targetGuid,
            encounterId, traceTargetGuid, engineAction);
        if (actionId || encounterId || traceTargetGuid || engineAction)
        {
            PartyBotEngine::SpellActionCorrelation correlation;
            correlation.actorGuid = observation.actorGuid;
            correlation.actionId = actionId;
            correlation.encounterId = encounterId;
            correlation.targetGuid = traceTargetGuid;
            correlation.spellId = observation.spellId;
            correlation.mapId = observation.mapId;
            correlation.instanceId = observation.instanceId;
            correlation.mapLifetimeGeneration = observation.mapLifetimeGeneration;
            correlation.engineAction = engineAction;
            PartyBotEngine::RecordPartyBotSpellActionCorrelation(
                observation.spellRuntimeId, correlation);
        }
    }

    void OnPlayerSpellFinished(
        PlayerSpellTerminalObservation const& observation) override
    {
        if (!observation.spellRuntimeId || !observation.actorGuid ||
            !observation.spellId)
            return;

        PartyBotEngine::SpellActionCorrelation correlation;
        if (!PartyBotHost::TakePartyBotSpellActionCorrelationValue(
                observation.spellRuntimeId, correlation))
            return;

        // The correlation's Map identity describes where the action started.
        // A live Root SpellEvent may outlast a non-destructive detach/rebind
        // (and even the origin Map). Resolve the same actor by GUID on the
        // current world state; its AI/Group authority rejects stale bindings.
        if (correlation.actorGuid != observation.actorGuid ||
            correlation.spellId != observation.spellId)
            return;

        bool hasTargetMissCondition = false;
        std::uint8_t targetMissCondition = 0;
        for (PlayerSpellTargetResultObservation const& targetResult :
             observation.targetResults)
        {
            if (targetResult.targetGuid != correlation.targetGuid)
                continue;
            hasTargetMissCondition = true;
            targetMissCondition = targetResult.missCondition;
            break;
        }

        Player* const player = sObjectAccessor.FindPlayer(
            ObjectGuid(observation.actorGuid));
        PartyBotAI* const partyBotAI = player
            ? dynamic_cast<PartyBotAI*>(player->AI()) : nullptr;
        if (partyBotAI)
            partyBotAI->OnSpellCastFinished(
                correlation.actionId, correlation.encounterId,
                correlation.spellId, correlation.targetGuid,
                observation.success, observation.interrupted,
                correlation.engineAction, hasTargetMissCondition,
                targetMissCondition);
    }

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
    return true;
}
void UnregisterPartyBotMapObserver()
{
    UnregisterPartyBotItemUseObserver();
    UnregisterMapRuntimeObserver(&s_partyBotMapObserver);
}
