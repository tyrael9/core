#ifndef MANGOS_PARTYBOT_OBSERVED_DAMAGE_EVENT_H
#define MANGOS_PARTYBOT_OBSERVED_DAMAGE_EVENT_H

#include <cstdint>

namespace PartyBotEngine
{

// Actual post-mitigation health loss from Unit::DealDamage; historical facts only.
// This detached event is shared by the generic Core adapter and Engine policy.
struct ObservedDamageEvent
{
    std::uint64_t targetGuid = 0;
    std::uint64_t attackerGuid = 0;
    std::uint32_t damageAmount = 0;
    std::uint32_t healthBefore = 0;
    std::uint32_t healthAfter = 0;
    std::uint32_t spellId = 0;
    std::uint32_t occurredAtMs = 0;
    std::uint8_t damageType = 0;
    // Present only for ordinary melee DIRECT_DAMAGE events carrying Core CleanDamage.
    std::uint32_t physicalMitigationAmount = 0, absorbedAmount = 0;
    std::int32_t resistedAmount = 0;
    bool mitigationDetailsKnown = false;
    // Spell-direct CleanDamage carries absorb/resist, but no physical mitigation.
    std::uint32_t spellAbsorbedAmount = 0;
    std::int32_t spellResistedAmount = 0;
    bool spellMitigationDetailsKnown = false;
    // Real Aura::PeriodicTick CleanDamage absorb/resist, separate from direct spells.
    std::uint32_t periodicAbsorbedAmount = 0;
    std::int32_t periodicResistedAmount = 0;
    bool periodicMitigationDetailsKnown = false;
    std::uint32_t groupId = 0, mapId = 0, instanceId = 0;
};

} // namespace PartyBotEngine

#endif
