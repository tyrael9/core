#ifndef MANGOS_PARTYBOT_GROUP_RAID_OBSERVED_SPELL_ACTION_STORE_H
#define MANGOS_PARTYBOT_GROUP_RAID_OBSERVED_SPELL_ACTION_STORE_H

#include "GroupRaidObservedSpellAction.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

// The Engine owns the bounded detached terminal queue and current Group frames.

static std::size_t const MaxPublishedGroupRaidSpellActionFrames = 256u;
static std::size_t const MaxQueuedGroupRaidSpellActionTerminals = 8192u;

class GroupRaidObservedSpellActionStore
{
public:
    static GroupRaidObservedSpellActionStore& Instance()
    {
        static GroupRaidObservedSpellActionStore store;
        return store;
    }

    bool AppendTerminalObservation(
        GroupRaidSpellActionTerminalObservation const& value)
    {
        if (!value.IsStructurallyValid())
            return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        for (GroupRaidSpellActionTerminalObservation const& queued :
             m_terminalQueue)
            if (queued.spellRuntimeId == value.spellRuntimeId &&
                queued.targetGuid == value.targetGuid)
                return false;
        if (m_terminalQueue.size() >= MaxQueuedGroupRaidSpellActionTerminals)
            m_terminalQueue.pop_front();
        m_terminalQueue.push_back(value);
        return true;
    }

    std::size_t DrainTerminalObservations(
        std::vector<GroupRaidSpellActionTerminalObservation>& values)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        values.clear();
        values.reserve(m_terminalQueue.size());
        while (!m_terminalQueue.empty())
        {
            values.push_back(m_terminalQueue.front());
            m_terminalQueue.pop_front();
        }
        return values.size();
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
        m_terminalQueue.clear();
    }

private:
    struct Entry
    {
        GroupRaidObservedSpellActionFrame frame;
    };

    mutable std::mutex m_mutex;
    std::vector<Entry> m_entries;
    std::deque<GroupRaidSpellActionTerminalObservation> m_terminalQueue;
};

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
