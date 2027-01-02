#ifndef MANGOS_PARTYBOT_GROUP_RAID_OBSERVED_SPELL_ACTION_STORE_H
#define MANGOS_PARTYBOT_GROUP_RAID_OBSERVED_SPELL_ACTION_STORE_H

#include "GroupRaidObservedSpellAction.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

// Engine-facing value bridge. The Host owns the bounded pending/terminal queue;
// this API transfers only detached terminal observations to the World barrier.
std::size_t DrainQueuedGroupRaidSpellActionTerminalObservations(
    std::vector<GroupRaidSpellActionTerminalObservation>& values);


static std::size_t const MaxPublishedGroupRaidSpellActionFrames = 256u;

class GroupRaidObservedSpellActionStore
{
public:
    static GroupRaidObservedSpellActionStore& Instance()
    {
        static GroupRaidObservedSpellActionStore store;
        return store;
    }

    bool Publish(GroupRaidObservedSpellActionFrame const& frame)
    {
        if (!frame.IsValid())
            return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        for (Entry& entry : m_entries)
        {
            if (entry.frame.group == frame.group)
            {
                entry.frame = frame;
                return true;
            }
        }
        if (m_entries.size() >= MaxPublishedGroupRaidSpellActionFrames)
            return false;
        Entry entry;
        entry.frame = frame;
        m_entries.push_back(entry);
        return true;
    }

    bool CopyCurrent(
        GroupIdentity const& group, MembershipGeneration membership,
        std::uint32_t nowMs, std::uint32_t maxAgeMs,
        GroupRaidObservedSpellActionFrame& output) const
    {
        output = GroupRaidObservedSpellActionFrame();
        if (!group.IsValid() || !membership.IsValid())
            return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        for (Entry const& entry : m_entries)
        {
            if (entry.frame.group != group ||
                entry.frame.membership != membership ||
                !entry.frame.IsValid() ||
                !GroupRaidObservedSpellActionSampleIsFresh(
                    nowMs, entry.frame.sampledAtMs, maxAgeMs))
                continue;
            output = entry.frame;
            return true;
        }
        return false;
    }

    void RetireGroup(GroupIdentity const& group)
    {
        if (!group.IsValid())
            return;
        std::lock_guard<std::mutex> lock(m_mutex);
        m_entries.erase(
            std::remove_if(m_entries.begin(), m_entries.end(),
                [&group](Entry const& entry)
                { return entry.frame.group == group; }),
            m_entries.end());
    }

    void RetireAbsentGroups(std::vector<GroupIdentity> const& activeGroups)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_entries.erase(
            std::remove_if(m_entries.begin(), m_entries.end(),
                [&activeGroups](Entry const& entry)
                {
                    return std::find(activeGroups.begin(), activeGroups.end(),
                        entry.frame.group) == activeGroups.end();
                }),
            m_entries.end());
    }

    void ClearForTests()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_entries.clear();
    }

private:
    struct Entry
    {
        GroupRaidObservedSpellActionFrame frame;
    };

    mutable std::mutex m_mutex;
    std::vector<Entry> m_entries;
};

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
