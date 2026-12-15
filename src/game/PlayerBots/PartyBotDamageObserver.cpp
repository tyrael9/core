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
        // The Core event uses -1 for an unknown resist value. The Engine value
        // contract uses zeroed mitigation fields plus an explicit known flag.
        // Normalize only at this adapter boundary; never rewrite Core facts.
        observed.mitigationDetailsKnown = event.mitigationDetailsKnown;
        observed.physicalMitigationAmount = event.mitigationDetailsKnown
            ? event.physicalMitigationAmount : 0u;
        observed.absorbedAmount = event.mitigationDetailsKnown
            ? event.absorbedAmount : 0u;
        observed.resistedAmount = event.mitigationDetailsKnown
            ? event.resistedAmount : 0;

        observed.spellMitigationDetailsKnown = event.spellMitigationDetailsKnown;
        observed.spellAbsorbedAmount = event.spellMitigationDetailsKnown
            ? event.spellAbsorbedAmount : 0u;
        observed.spellResistedAmount = event.spellMitigationDetailsKnown
            ? event.spellResistedAmount : 0;

        observed.periodicMitigationDetailsKnown = event.periodicMitigationDetailsKnown;
        observed.periodicAbsorbedAmount = event.periodicMitigationDetailsKnown
            ? event.periodicAbsorbedAmount : 0u;
        observed.periodicResistedAmount = event.periodicMitigationDetailsKnown
            ? event.periodicResistedAmount : 0;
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
