#include "ObservedDamageNotification.h"

#include "PartyCoordinator.h"

#include <memory>

namespace PartyBotEngine
{

bool NotifyObservedDamage(ObservedDamageEvent const& event)
{
    if (!event.groupId || !event.targetGuid || !event.attackerGuid ||
        !event.damageAmount || event.healthAfter >= event.healthBefore)
        return false;

    std::shared_ptr<PartyCoordinator> coordinator =
        PartyCoordinatorRegistry::GetExisting(
            event.groupId, event.mapId, event.instanceId);
    if (!coordinator || !coordinator->HasActiveEncounter() ||
        coordinator->GetEncounterGroupId() != event.groupId ||
        coordinator->GetEncounterMapId() != event.mapId ||
        coordinator->GetEncounterInstanceId() != event.instanceId)
        return false;

    return coordinator->RecordObservedDamage(event, event.occurredAtMs);
}

} // namespace PartyBotEngine
