#ifndef MANGOS_PARTYBOT_SPELL_ACTION_CORRELATION_H
#define MANGOS_PARTYBOT_SPELL_ACTION_CORRELATION_H

#include "Runtime/CoreRuntimeIdentity.h"
#include <cstdint>

namespace PartyBotEngine
{
// Pure value association between a Core-owned spell runtime identity and the
// Engine action that requested it. Core Spell stores only SpellRuntimeId;
// the owning-Map host/bridge owns this metadata and its lifetime.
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
} // namespace PartyBotEngine

#endif
