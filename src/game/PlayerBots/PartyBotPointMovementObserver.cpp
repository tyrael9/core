#include "Common.h"
#include "PartyBotPointMovementObserver.h"
#include "Maps/MapRuntimeObserver.h"
#include "Maps/Map.h"
#include "Objects/Player.h"
#include "ObjectAccessor.h"
#include "PartyBotAI.h"

namespace
{
class PartyBotPointMovementObserver final : public MapRuntimeObserver
{
public:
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

        // Temporary Player control replaces Player::AI() with
        // PlayerControlledAI while the Session retains ownership of the
        // original PlayerAI. Route the terminal to that retained owner when
        // the active controller is not a PartyBotAI; its exact opaque request,
        // Map lifetime and binding checks still decide whether it can consume
        // this observation.
        PartyBotAI* partyBotAI = dynamic_cast<PartyBotAI*>(player->AI());
        if (!partyBotAI && player->GetSession())
            partyBotAI = dynamic_cast<PartyBotAI*>(
                player->GetSession()->GetSessionOwnedAI());
        if (partyBotAI)
            partyBotAI->OnPointMovementFinished(
                observation.requestIdentity, observation.pointId,
                observation.naturalCompletion, observation.finalDistance);
    }
};
PartyBotPointMovementObserver s_partyBotPointMovementObserver;
}

bool RegisterPartyBotPointMovementObserver()
{
    return RegisterMapRuntimeObserver(&s_partyBotPointMovementObserver);
}

void UnregisterPartyBotPointMovementObserver()
{
    UnregisterMapRuntimeObserver(&s_partyBotPointMovementObserver);
}
