#ifndef MANGOS_PARTYBOT_ENCOUNTER_SPATIAL_GEOMETRY_FRAME_STORE_H
#define MANGOS_PARTYBOT_ENCOUNTER_SPATIAL_GEOMETRY_FRAME_STORE_H
#include "EncounterSpatialGeometryFrameContract.h"
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

namespace PartyBotEngine { namespace GroupRaid {

class EncounterSpatialGeometryFrameStore
{
public:
    static EncounterSpatialGeometryFrameStore& Instance()
    { static EncounterSpatialGeometryFrameStore store; return store; }

    EncounterSpatialGeometryFrameValidationResult Publish(
        EncounterSpatialGeometryFrame const& frame,
        GroupRaidObservation const& group,
        EncounterObservationFrame const& encounter,
        std::uint32_t nowMs)
    {
        auto const status = ValidateEncounterSpatialGeometryFrame(
            frame, group, encounter, nowMs);
        if (!IsAcceptedEncounterSpatialGeometryFrame(status)) return status;
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_frames.count(frame.group.coreGroupId) && m_frames.size() >= MaxFrames)
            return EncounterSpatialGeometryFrameValidationResult::StoreCapacityExceeded;
        Entry entry;
        entry.group = frame.group;
        entry.frame = frame;
        m_frames[frame.group.coreGroupId] = std::move(entry);
        return status;
    }

    bool CopyCurrent(GroupIdentity const& group, MembershipGeneration membership,
        EncounterIdentity const& encounter, ObservationEpoch groupRaidEpoch,
        ObservationEpoch encounterEpoch, std::uint32_t nowMs,
        std::uint32_t maxAgeMs, EncounterSpatialGeometryFrame& output) const
    {
        output = EncounterSpatialGeometryFrame();
        if (!group.IsValid() || !membership.IsValid() || !encounter.IsValid() ||
            !groupRaidEpoch.IsValid() || !encounterEpoch.IsValid() ||
            encounter.group != group || maxAgeMs >= 0x80000000u)
            return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto found = m_frames.find(group.coreGroupId);
        if (found == m_frames.end() || found->second.group != group ||
            found->second.frame.membership != membership ||
            found->second.frame.encounter != encounter ||
            found->second.frame.groupRaidEpoch != groupRaidEpoch ||
            found->second.frame.encounterEpoch != encounterEpoch)
            return false;
        std::uint32_t const age = nowMs - found->second.frame.sampledAtMs;
        if (!ObservationSampleIsNotOlder(nowMs, found->second.frame.sampledAtMs) ||
            age > maxAgeMs)
            return false;
        output = found->second.frame;
        return true;
    }

    void RetireGroup(GroupIdentity const& group)
    {
        if (!group.IsValid()) return;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto found = m_frames.find(group.coreGroupId);
        if (found != m_frames.end() && found->second.group == group)
            m_frames.erase(found);
    }

    void RetireAbsentGroups(std::vector<GroupIdentity> const& active)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (auto it = m_frames.begin(); it != m_frames.end();)
        {
            bool present = false;
            for (GroupIdentity const& group : active)
                if (group == it->second.group) { present = true; break; }
            if (present) ++it; else it = m_frames.erase(it);
        }
    }

    void ClearForTests()
    { std::lock_guard<std::mutex> lock(m_mutex); m_frames.clear(); }

    static std::size_t const MaxFrames = 256u;

private:
    struct Entry { GroupIdentity group; EncounterSpatialGeometryFrame frame; };
    mutable std::mutex m_mutex;
    std::map<std::uint32_t, Entry> m_frames;
};

} } // namespace PartyBotEngine::GroupRaid
#endif
