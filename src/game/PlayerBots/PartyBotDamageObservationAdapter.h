#ifndef MANGOS_PARTYBOT_DAMAGE_OBSERVATION_ADAPTER_H
#define MANGOS_PARTYBOT_DAMAGE_OBSERVATION_ADAPTER_H

#include "AI/PlayerDamageObserver.h"
#include "Engine/ObservedDamageEvent.h"

// Convert a generic Core damage fact into the Engine's historical value model.
// The Core event uses -1 for unknown resist values; Engine events use zeroed
// domain fields plus an explicit per-domain known flag. Keep that normalization
// at this adapter boundary so generic Core facts remain lossless and reusable.
inline PartyBotEngine::ObservedDamageEvent MakePartyBotObservedDamageEvent(
    PlayerDamageObservation const& event)
{
    PartyBotEngine::ObservedDamageEvent observed;
    observed.targetGuid = event.victimGuid;
    observed.attackerGuid = event.attackerGuid;
    observed.damageAmount = event.damageAmount;
    observed.healthBefore = event.healthBefore;
    observed.healthAfter = event.healthAfter;
    observed.spellId = event.spellId;
    observed.damageType = event.damageType;
    observed.occurredAtMs = event.occurredAtMs;
    observed.groupId = event.groupId;
    observed.mapId = event.mapId;
    observed.instanceId = event.instanceId;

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
    return observed;
}

#endif
