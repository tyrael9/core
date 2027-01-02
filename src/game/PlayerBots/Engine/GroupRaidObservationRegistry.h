#ifndef MANGOS_PARTYBOT_GROUP_RAID_OBSERVATION_REGISTRY_H
#define MANGOS_PARTYBOT_GROUP_RAID_OBSERVATION_REGISTRY_H

#include "GroupRaidObservationReducer.h"
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

namespace PartyBotEngine
{

// The one World-thread publication point for a complete Group/Raid tactical
// observation. Map threads are readers only: they receive copied value data,
// never Core object pointers or a Map-local planner/assignment authority.
class GroupRaidObservationRegistry
{
public:
    static std::uint32_t const DefaultMaxSourceAgeMs = 5000u;
    static std::uint32_t const DefaultMaxSampleSkewMs = 1000u;

    static GroupRaidObservationRegistry& Instance()
    {
        static GroupRaidObservationRegistry registry;
        return registry;
    }

    // Begin/Reduce/End are called serially by MapManager after all Map workers
    // have joined. Readers during the next Map fan-out see one stable frame.
    void BeginFrame()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_frameGeneration;
        if (!m_frameGeneration)
            ++m_frameGeneration;
    }

    GroupRaid::GroupRaidReductionResult ReduceAndPublish(
        GroupRaid::GroupRosterCursor const& roster,
        std::vector<GroupRaid::MapMemberPartitionCursor> const& partitions,
        std::uint32_t nowMs,
        std::uint32_t maxAgeMs = DefaultMaxSourceAgeMs,
        std::uint32_t maxSkewMs = DefaultMaxSampleSkewMs)
    {
        if (!roster.group.IsValid())
            return GroupRaid::GroupRaidReductionResult::InvalidRoster;

        std::lock_guard<std::mutex> lock(m_mutex);
        std::uint32_t const groupId = roster.group.coreGroupId;
        Entry& entry = m_entries[groupId];
        if (entry.cursor.initialized && entry.cursor.group != roster.group)
            entry = Entry();

        GroupRaid::GroupRaidObservation reduced;
        GroupRaid::GroupRaidReductionResult const result =
            GroupRaid::ReduceGroupRaidObservation(
                roster, partitions, nowMs, maxAgeMs, maxSkewMs,
                entry.cursor, reduced);

        if (result == GroupRaid::GroupRaidReductionResult::AcceptedComplete ||
            result == GroupRaid::GroupRaidReductionResult::AcceptedPartial)
        {
            entry.observation = std::move(reduced);
            entry.lastSeenFrame = m_frameGeneration;
        }
        else
        {
            // Never retain a formerly complete view after current inputs fail
            // identity, membership, freshness or publication validation.
            m_entries.erase(groupId);
        }
        return result;
    }

    void EndFrame()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (std::map<std::uint32_t, Entry>::iterator itr = m_entries.begin();
             itr != m_entries.end();)
        {
            if (itr->second.lastSeenFrame != m_frameGeneration)
                itr = m_entries.erase(itr);
            else
                ++itr;
        }
    }

    bool CopyCurrent(
        GroupRaid::GroupIdentity const& group,
        GroupRaid::MembershipGeneration membership,
        std::uint32_t nowMs,
        std::uint32_t maxAgeMs,
        GroupRaid::GroupRaidObservation& observation) const
    {
        if (!group.IsValid() || !membership.IsValid() ||
            maxAgeMs >= 0x80000000u)
            return false;

        std::lock_guard<std::mutex> lock(m_mutex);
        std::map<std::uint32_t, Entry>::const_iterator itr =
            m_entries.find(group.coreGroupId);
        if (itr == m_entries.end() ||
            itr->second.observation.group != group ||
            itr->second.observation.membership != membership ||
            !itr->second.observation.epoch.IsValid() ||
            !GroupRaid::IsValidObservationCompleteness(
                itr->second.observation.completeness))
            return false;

        std::uint32_t ageMs = 0;
        if (!GroupRaid::GroupRaidObservationSampleAge(
                nowMs, itr->second.observation.sampledAtMs, maxAgeMs, ageMs))
            return false;

        observation = itr->second.observation;
        return true;
    }

    void ClearForTests()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_entries.clear();
        m_frameGeneration = 0;
    }

private:
    struct Entry
    {
        GroupRaid::GroupObservationCursor cursor;
        GroupRaid::GroupRaidObservation observation;
        std::uint64_t lastSeenFrame = 0;
    };

    GroupRaidObservationRegistry() = default;
    GroupRaidObservationRegistry(GroupRaidObservationRegistry const&) = delete;
    GroupRaidObservationRegistry& operator=(GroupRaidObservationRegistry const&) = delete;

    mutable std::mutex m_mutex;
    std::map<std::uint32_t, Entry> m_entries;
    std::uint64_t m_frameGeneration = 0;
};

} // namespace PartyBotEngine

#endif
