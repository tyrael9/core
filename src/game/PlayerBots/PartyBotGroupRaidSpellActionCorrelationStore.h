#ifndef MANGOS_PARTYBOT_GROUP_RAID_SPELL_ACTION_CORRELATION_STORE_H
#define MANGOS_PARTYBOT_GROUP_RAID_SPELL_ACTION_CORRELATION_STORE_H

#include "Engine/GroupRaidObservedSpellAction.h"
#include "Runtime/CoreRuntimeIdentity.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotHost
{
bool RecordGroupRaidSpellActionPending(
    CoreRuntime::SpellRuntimeId spellRuntimeId,
    PartyBotEngine::GroupRaid::GroupRaidSpellActionPendingObservation const& value);
bool TakeGroupRaidSpellActionPending(
    CoreRuntime::SpellRuntimeId spellRuntimeId,
    PartyBotEngine::GroupRaid::GroupRaidSpellActionPendingObservation& value);
void RetireGroupRaidSpellActionCorrelationsOnPlayerRemoval(
    std::uint64_t actorGuid, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t mapLifetimeGeneration);
void RetireGroupRaidSpellActionCorrelationsOnMapDestroying(
    std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t mapLifetimeGeneration);
}

#endif
