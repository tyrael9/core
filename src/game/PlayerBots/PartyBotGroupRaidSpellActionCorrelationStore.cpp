#include "Common.h"
#include "PartyBotGroupRaidSpellActionCorrelationStore.h"

#include <algorithm>
#include <deque>
#include <map>
#include <mutex>

namespace
{
std::mutex s_mutex;
std::map<std::uint64_t,
    PartyBotEngine::GroupRaid::GroupRaidSpellActionPendingObservation> s_pending;
std::deque<
    PartyBotEngine::GroupRaid::GroupRaidSpellActionTerminalObservation> s_terminals;
std::size_t const MaxPendingSpellActions = 4096u;
std::size_t const MaxQueuedSpellActionTerminals = 8192u;
std::uint32_t const PendingSpellActionMaxAgeMs = 60000u;

void PruneExpiredPending(std::uint32_t nowMs)
{
    for (auto itr = s_pending.begin(); itr != s_pending.end(); )
    {
        std::uint32_t const elapsed = nowMs - itr->second.startedAtMs;
        if (elapsed < 0x80000000u && elapsed > PendingSpellActionMaxAgeMs)
            itr = s_pending.erase(itr);
        else
            ++itr;
    }
}
}

namespace PartyBotHost
{
bool RecordGroupRaidSpellActionPending(
    CoreRuntime::SpellRuntimeId spellRuntimeId,
    PartyBotEngine::GroupRaid::GroupRaidSpellActionPendingObservation const& value)
{
    if (!spellRuntimeId || !value.IsValid())
        return false;
    std::lock_guard<std::mutex> lock(s_mutex);
    PruneExpiredPending(WorldTimer::getMSTime());
    if (s_pending.size() >= MaxPendingSpellActions)
        return false;
    return s_pending.emplace(spellRuntimeId.Value(), value).second;
}

bool TakeGroupRaidSpellActionPending(
    CoreRuntime::SpellRuntimeId spellRuntimeId,
    PartyBotEngine::GroupRaid::GroupRaidSpellActionPendingObservation& value)
{
    value = PartyBotEngine::GroupRaid::GroupRaidSpellActionPendingObservation();
    if (!spellRuntimeId)
        return false;
    std::lock_guard<std::mutex> lock(s_mutex);
    PruneExpiredPending(WorldTimer::getMSTime());
    auto itr = s_pending.find(spellRuntimeId.Value());
    if (itr == s_pending.end())
        return false;
    value = itr->second;
    s_pending.erase(itr);
    return true;
}

bool AppendGroupRaidSpellActionTerminalObservation(
    PartyBotEngine::GroupRaid::GroupRaidSpellActionTerminalObservation const& value)
{
    if (!value.IsStructurallyValid())
        return false;
    std::lock_guard<std::mutex> lock(s_mutex);
    if (s_terminals.size() >= MaxQueuedSpellActionTerminals)
        s_terminals.pop_front();
    s_terminals.push_back(value);
    return true;
}

std::size_t DrainGroupRaidSpellActionTerminalObservations(
    std::vector<PartyBotEngine::GroupRaid::GroupRaidSpellActionTerminalObservation>& values)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    values.clear();
    values.reserve(s_terminals.size());
    while (!s_terminals.empty())
    {
        values.push_back(s_terminals.front());
        s_terminals.pop_front();
    }
    return values.size();
}

void RetireGroupRaidSpellActionCorrelationsOnPlayerRemoval(
    std::uint64_t actorGuid, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t mapLifetimeGeneration)
{
    if (!actorGuid || !mapLifetimeGeneration)
        return;
    std::lock_guard<std::mutex> lock(s_mutex);
    for (auto itr = s_pending.begin(); itr != s_pending.end(); )
    {
        auto const& value = itr->second;
        bool const match = value.actorGuid == actorGuid &&
            value.actorPartition.mapId == mapId &&
            value.actorPartition.instanceId == instanceId &&
            value.actorPartition.lifetimeGeneration == mapLifetimeGeneration;
        if (match)
            itr = s_pending.erase(itr);
        else
            ++itr;
    }
    s_terminals.erase(
        std::remove_if(s_terminals.begin(), s_terminals.end(),
            [&](PartyBotEngine::GroupRaid::GroupRaidSpellActionTerminalObservation const& value)
            {
                return value.actorGuid == actorGuid &&
                    value.actorPartition.mapId == mapId &&
                    value.actorPartition.instanceId == instanceId &&
                    value.actorPartition.lifetimeGeneration == mapLifetimeGeneration;
            }),
        s_terminals.end());
}

void RetireGroupRaidSpellActionCorrelationsOnMapDestroying(
    std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t mapLifetimeGeneration)
{
    if (!mapLifetimeGeneration)
        return;
    std::lock_guard<std::mutex> lock(s_mutex);
    for (auto itr = s_pending.begin(); itr != s_pending.end(); )
    {
        auto const& value = itr->second;
        bool const match = value.actorPartition.mapId == mapId &&
            value.actorPartition.instanceId == instanceId &&
            value.actorPartition.lifetimeGeneration == mapLifetimeGeneration;
        if (match)
            itr = s_pending.erase(itr);
        else
            ++itr;
    }
    s_terminals.erase(
        std::remove_if(s_terminals.begin(), s_terminals.end(),
            [&](PartyBotEngine::GroupRaid::GroupRaidSpellActionTerminalObservation const& value)
            {
                return value.actorPartition.mapId == mapId &&
                    value.actorPartition.instanceId == instanceId &&
                    value.actorPartition.lifetimeGeneration == mapLifetimeGeneration;
            }),
        s_terminals.end());
}
}

namespace PartyBotEngine
{
namespace GroupRaid
{
std::size_t DrainQueuedGroupRaidSpellActionTerminalObservations(
    std::vector<GroupRaidSpellActionTerminalObservation>& values)
{
    return PartyBotHost::DrainGroupRaidSpellActionTerminalObservations(values);
}
}
}
