#ifndef MANGOS_PARTYBOT_GROUP_ROSTER_REGISTRY_H
#define MANGOS_PARTYBOT_GROUP_ROSTER_REGISTRY_H

#include "GroupRaidSourceObservationAlgorithms.h"
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <set>
#include <vector>

namespace PartyBotEngine
{
class GroupRosterRegistry
{
public:
    static GroupRosterRegistry& Instance()
    {
        static GroupRosterRegistry registry;
        return registry;
    }

    // Called once on the World thread before Map::DoUpdate fan-out. The frame
    // replaces the visible Group set atomically; missing Groups are removed.
    // Every published row is value-only and contains no Core object pointers.
    std::size_t PublishFrame(
        std::vector<GroupRaid::GroupRosterObservation> const& observations)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_frameGeneration;
        if (!m_frameGeneration)
            ++m_frameGeneration;

        std::set<std::uint32_t> seen;
        std::set<std::uint32_t> duplicates;
        std::size_t published = 0;

        for (GroupRaid::GroupRosterObservation const& source : observations)
        {
            std::uint32_t const groupId = source.group.coreGroupId;
            if (!source.group.IsValid() || !groupId || duplicates.count(groupId))
                continue;
            if (!seen.insert(groupId).second)
            {
                duplicates.insert(groupId);
                m_entries.erase(groupId);
                continue;
            }

            Entry& entry = m_entries[groupId];
            if (entry.cursor.initialized && entry.cursor.group != source.group)
                entry = Entry();

            GroupRaid::GroupRosterObservation observation = source;
            if (entry.cursor.initialized)
            {
                if (entry.cursor.epoch.value ==
                    std::numeric_limits<std::uint64_t>::max())
                {
                    m_entries.erase(groupId);
                    continue;
                }
                observation.epoch.value = entry.cursor.epoch.value + 1;
            }
            else
                observation.epoch.value = 1;

            GroupRaid::GroupRosterApplyResult const result =
                GroupRaid::ApplyGroupRosterObservation(entry.cursor, observation);
            if (result != GroupRaid::GroupRosterApplyResult::AcceptedComplete &&
                result != GroupRaid::GroupRosterApplyResult::AcceptedIncomplete)
            {
                m_entries.erase(groupId);
                continue;
            }

            entry.lastSeenFrame = m_frameGeneration;
            ++published;
        }

        for (std::map<std::uint32_t, Entry>::iterator itr = m_entries.begin();
             itr != m_entries.end();)
        {
            if (itr->second.lastSeenFrame != m_frameGeneration)
                itr = m_entries.erase(itr);
            else
                ++itr;
        }

        return published;
    }

    bool CopyCurrentComplete(
        GroupRaid::GroupIdentity const& identity,
        GroupRaid::GroupRosterCursor& cursor) const
    {
        if (!identity.IsValid())
            return false;

        std::lock_guard<std::mutex> lock(m_mutex);
        std::map<std::uint32_t, Entry>::const_iterator itr =
            m_entries.find(identity.coreGroupId);
        if (itr == m_entries.end() ||
            itr->second.cursor.group != identity ||
            !itr->second.cursor.initialized ||
            !itr->second.cursor.hasCompleteRoster ||
            itr->second.cursor.completeness !=
                GroupRaid::ObservationCompleteness::Complete)
            return false;

        cursor = itr->second.cursor;
        return true;
    }

    // World-thread read after the previous roster publication. Return only
    // complete authoritative rosters; absent/incomplete Groups are not treated
    // as an empty Group by the downstream observation reducer.
    std::size_t CopyAllCurrentComplete(
        std::vector<GroupRaid::GroupRosterCursor>& cursors) const
    {
        cursors.clear();
        std::lock_guard<std::mutex> lock(m_mutex);
        for (auto const& entry : m_entries)
        {
            GroupRaid::GroupRosterCursor const& cursor = entry.second.cursor;
            if (!cursor.initialized || !cursor.hasCompleteRoster ||
                cursor.completeness != GroupRaid::ObservationCompleteness::Complete)
                continue;
            cursors.push_back(cursor);
        }
        return cursors.size();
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
        GroupRaid::GroupRosterCursor cursor;
        std::uint64_t lastSeenFrame = 0;
    };

    GroupRosterRegistry() = default;
    GroupRosterRegistry(GroupRosterRegistry const&) = delete;
    GroupRosterRegistry& operator=(GroupRosterRegistry const&) = delete;

    mutable std::mutex m_mutex;
    std::map<std::uint32_t, Entry> m_entries;
    std::uint64_t m_frameGeneration = 0;
};
}
#endif
