#include "Common.h"
#include "PartyBotDamageObserver.h"
#include "AI/PlayerDamageObserver.h"
#include "Engine/PartyCoordinator.h"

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

        PartyBotEngine::ObservedDamageEvent observed;
        observed.targetGuid = event.victimGuid;
        observed.attackerGuid = event.attackerGuid;
        observed.damageAmount = event.damageAmount;
        observed.healthBefore = event.healthBefore;
        observed.healthAfter = event.healthAfter;
        observed.spellId = event.spellId;
        observed.damageType = event.damageType;
        observed.occurredAtMs = event.occurredAtMs;
        observed.physicalMitigationAmount = event.physicalMitigationAmount;
        observed.absorbedAmount = event.absorbedAmount;
        observed.resistedAmount = event.resistedAmount;
        observed.mitigationDetailsKnown = event.mitigationDetailsKnown;
        observed.spellAbsorbedAmount = event.spellAbsorbedAmount;
        observed.spellResistedAmount = event.spellResistedAmount;
        observed.spellMitigationDetailsKnown = event.spellMitigationDetailsKnown;
        observed.periodicAbsorbedAmount = event.periodicAbsorbedAmount;
        observed.periodicResistedAmount = event.periodicResistedAmount;
        observed.periodicMitigationDetailsKnown = event.periodicMitigationDetailsKnown;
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
