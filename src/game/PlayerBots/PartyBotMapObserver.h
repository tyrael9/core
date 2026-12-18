#ifndef MANGOS_PARTYBOT_MAP_OBSERVER_H
#define MANGOS_PARTYBOT_MAP_OBSERVER_H

#include "Engine/SpellActionCorrelation.h"
#include <cstdint>

class Player;

namespace PartyBotEngine
{
// Map-thread lookup of Bot-owned action metadata. Core Spell carries only its
// opaque runtime identity; this registry owns the Engine correlation.
bool RecordPartyBotSpellActionCorrelation(
    CoreRuntime::SpellRuntimeId spellRuntimeId,
    SpellActionCorrelation const& correlation);
bool CopyPartyBotSpellActionCorrelation(
    CoreRuntime::SpellRuntimeId spellRuntimeId,
    std::uint64_t actorGuid, std::uint32_t mapId,
    std::uint32_t instanceId, std::uint64_t mapLifetimeGeneration,
    SpellActionCorrelation& correlation);
void RetirePartyBotSpellActionCorrelation(
    CoreRuntime::SpellRuntimeId spellRuntimeId,
    std::uint64_t actorGuid, std::uint32_t mapId,
    std::uint32_t instanceId, std::uint64_t mapLifetimeGeneration);

// Copy native Bot follow state into value-only snapshot fields on the owning Map thread.
bool CopyPartyBotFollowMovementObservation(
    Player* player, std::uint64_t& targetGuid, std::uint8_t& formationSlot);
}

bool RegisterPartyBotMapObserver();
void UnregisterPartyBotMapObserver();
#endif
