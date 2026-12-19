#include "Common.h"
#include "PartyBotDamageObserver.h"
#include "AI/PlayerDamageObserver.h"
#include "Engine/PartyCoordinator.h"
#include "PartyBotDamageObservationAdapter.h"

namespace
{
class PartyBotDamageObserver final : public PlayerDamageObserver
{
public:
    void OnPlayerDamageObserved(PlayerDamageObservation const& event) override
    {
        if (!event.groupId || !event.victimGuid || !event.attackerGuid ||
            !event.damageAmount || event.healthAfter >= event.healthBefore)
            return;
        std::shared_ptr<PartyBotEngine::PartyCoordinator> coordinator =
            PartyBotEngine::PartyCoordinatorRegistry::GetExisting(
                event.groupId, event.mapId, event.instanceId);
        if (!coordinator || !coordinator->HasActiveEncounter() ||
            coordinator->GetEncounterGroupId() != event.groupId ||
            coordinator->GetEncounterMapId() != event.mapId ||
            coordinator->GetEncounterInstanceId() != event.instanceId)
            return;

        PartyBotEngine::ObservedDamageEvent observed =
            MakePartyBotObservedDamageEvent(event);
        coordinator->RecordObservedDamage(observed, event.occurredAtMs);
    }
};
PartyBotDamageObserver s_partyBotDamageObserver;
}

bool RegisterPartyBotDamageObserver()
{
    return RegisterPlayerDamageObserver(&s_partyBotDamageObserver);
}
void UnregisterPartyBotDamageObserver()
{
    UnregisterPlayerDamageObserver(&s_partyBotDamageObserver);
}
