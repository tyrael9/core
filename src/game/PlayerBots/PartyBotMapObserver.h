#ifndef MANGOS_PARTYBOT_MAP_OBSERVER_H
#define MANGOS_PARTYBOT_MAP_OBSERVER_H

#include "Runtime/CoreRuntimeIdentity.h"
#include <cstdint>

namespace PartyBotEngine
{
struct SpellActionCorrelation
{
    std::uint64_t actorGuid = 0;
    std::uint64_t actionId = 0;
    std::uint64_t encounterId = 0;
    std::uint64_t targetGuid = 0;
    std::uint32_t spellId = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint64_t mapLifetimeGeneration = 0;
    bool engineAction = false;
};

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
}

bool RegisterPartyBotMapObserver();
void UnregisterPartyBotMapObserver();
#endif
