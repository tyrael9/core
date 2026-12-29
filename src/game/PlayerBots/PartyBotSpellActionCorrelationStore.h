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

// Narrow Engine-facing correlation API. The implementation delegates to the
// Host-owned value store and retains no Core object pointers.
namespace PartyBotEngine
{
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
#endif
