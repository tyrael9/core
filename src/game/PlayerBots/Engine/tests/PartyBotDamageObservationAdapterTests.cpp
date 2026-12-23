#include "AI/PlayerDamageObserver.h"
#include "PlayerBots/PartyBotDamageObservationAdapter.h"

#include <cassert>

int main()
{
    PlayerDamageObservation event;
    event.victimGuid = 11;
    event.attackerGuid = 22;
    event.damageAmount = 17;
    event.healthBefore = 100;
    event.healthAfter = 83;
    event.spellId = 25307;
    event.damageType = 1;
    event.occurredAtMs = 123456;
    event.groupId = 42;
    event.mapId = 33;
    event.instanceId = 9;
    event.spellAbsorbedAmount = 48;
    event.spellResistedAmount = 0;
    event.spellMitigationDetailsKnown = true;

    // F58f regression: Core's unknown physical resist sentinel (-1) must not
    // leak into Engine's contract (zeroed fields plus an explicit known flag).
    PartyBotEngine::ObservedDamageEvent adapted =
        MakePartyBotObservedDamageEvent(event);
    assert(adapted.targetGuid == event.victimGuid &&
           adapted.attackerGuid == event.attackerGuid);
    assert(adapted.damageAmount == event.damageAmount &&
           adapted.healthBefore == event.healthBefore &&
           adapted.healthAfter == event.healthAfter);
    assert(adapted.spellId == event.spellId &&
           adapted.damageType == event.damageType &&
           adapted.occurredAtMs == event.occurredAtMs);
    assert(adapted.groupId == event.groupId &&
           adapted.mapId == event.mapId &&
           adapted.instanceId == event.instanceId);
    assert(!adapted.mitigationDetailsKnown &&
           adapted.physicalMitigationAmount == 0 &&
           adapted.absorbedAmount == 0 &&
           adapted.resistedAmount == 0);
    assert(adapted.spellMitigationDetailsKnown &&
           adapted.spellAbsorbedAmount == 48 &&
           adapted.spellResistedAmount == 0);

    // Known physical values are copied exactly, while unknown spell/periodic
    // domains are independently normalized.
    event.mitigationDetailsKnown = true;
    event.physicalMitigationAmount = 19;
    event.absorbedAmount = 7;
    event.resistedAmount = 4;
    adapted = MakePartyBotObservedDamageEvent(event);
    assert(adapted.mitigationDetailsKnown &&
           adapted.physicalMitigationAmount == 19 &&
           adapted.absorbedAmount == 7 &&
           adapted.resistedAmount == 4);
    assert(!adapted.periodicMitigationDetailsKnown &&
           adapted.periodicAbsorbedAmount == 0 &&
           adapted.periodicResistedAmount == 0);

    // Periodic mitigation has its own independent known-value contract.
    event.periodicMitigationDetailsKnown = true;
    event.periodicAbsorbedAmount = 5;
    event.periodicResistedAmount = 1;
    adapted = MakePartyBotObservedDamageEvent(event);
    assert(adapted.periodicMitigationDetailsKnown &&
           adapted.periodicAbsorbedAmount == 5 &&
           adapted.periodicResistedAmount == 1);
    return 0;
}
