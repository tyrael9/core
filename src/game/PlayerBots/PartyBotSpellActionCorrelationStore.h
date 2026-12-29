#ifndef MANGOS_PARTYBOT_SPELL_ACTION_CORRELATION_STORE_H
#define MANGOS_PARTYBOT_SPELL_ACTION_CORRELATION_STORE_H
#include "Engine/SpellActionCorrelation.h"
#include "Runtime/CoreRuntimeIdentity.h"
#include <cstdint>
#include <vector>
namespace PartyBotHost
{
// Host-only value store; no Player, Spell or Map object pointer is retained.
bool RecordPartyBotSpellActionCorrelationValue(CoreRuntime::SpellRuntimeId, PartyBotEngine::SpellActionCorrelation const&);
bool TakePartyBotSpellActionCorrelationValue(CoreRuntime::SpellRuntimeId, PartyBotEngine::SpellActionCorrelation&);
bool CopyPartyBotSpellActionCorrelationValue(
    CoreRuntime::SpellRuntimeId, std::uint64_t actorGuid, std::uint32_t mapId,
    std::uint32_t instanceId, std::uint64_t mapLifetimeGeneration,
    PartyBotEngine::SpellActionCorrelation&);
void RetirePartyBotSpellActionCorrelationValue(
    CoreRuntime::SpellRuntimeId, std::uint64_t actorGuid, std::uint32_t mapId,
    std::uint32_t instanceId, std::uint64_t mapLifetimeGeneration);
void RetirePartyBotSpellActionCorrelationsOnPlayerRemoval(
    std::uint64_t actorGuid, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t mapLifetimeGeneration,
    std::vector<CoreRuntime::SpellRuntimeId> const& currentSpellRuntimeIds);
void RetirePartyBotSpellActionCorrelationsOnMapDestroying(
    std::uint32_t mapId, std::uint32_t instanceId, std::uint64_t mapLifetimeGeneration);
}
#endif
