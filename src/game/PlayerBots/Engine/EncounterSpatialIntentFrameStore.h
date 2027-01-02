#ifndef MANGOS_PARTYBOT_ENCOUNTER_SPATIAL_INTENT_FRAME_STORE_H
#define MANGOS_PARTYBOT_ENCOUNTER_SPATIAL_INTENT_FRAME_STORE_H

#include "EncounterSpatialIntentConstraintCompiler.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

namespace PartyBotEngine { namespace GroupRaid {

class EncounterSpatialIntentFrameStore
{
public:
    static EncounterSpatialIntentFrameStore& Instance()
    { static EncounterSpatialIntentFrameStore store; return store; }

    bool Publish(
        EncounterSpatialIntentFrame const& frame,
        GroupRaidObservation const& group,
        EncounterObservationFrame const& encounter,
        EncounterSpatialGeometryFrame const& geometry,
        EncounterSpatialPositionRelationFrame const& relations,
        std::uint32_t nowMs)
    {
        EncounterSpatialIntentValidationResult const status =
            ValidateEncounterSpatialIntentFrame(
                frame, group, encounter, geometry, relations, nowMs);
        if (!IsAcceptedEncounterSpatialIntentValidation(status))
            return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_frames.count(frame.group.coreGroupId) && m_frames.size() >= MaxFrames)
            return false;
        Entry entry;
        entry.group = frame.group;
        entry.frame = frame;
        m_frames[frame.group.coreGroupId] = std::move(entry);
        return true;
    }

    bool CopyCurrent(
        GroupIdentity const& group, MembershipGeneration membership,
        EncounterIdentity const& encounter, ObservationEpoch groupRaidEpoch,
        ObservationEpoch encounterEpoch, std::uint32_t geometryFrameSampledAtMs,
        std::uint32_t positionRelationFrameSampledAtMs, std::uint32_t nowMs,
        std::uint32_t maxAgeMs, EncounterSpatialIntentFrame& output) const
    {
        output = EncounterSpatialIntentFrame();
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
            found->second.frame.encounterEpoch != encounterEpoch ||
            found->second.frame.geometryFrameSampledAtMs != geometryFrameSampledAtMs ||
            found->second.frame.positionRelationFrameSampledAtMs !=
                positionRelationFrameSampledAtMs)
            return false;
        std::uint32_t const age =
            static_cast<std::uint32_t>(nowMs - found->second.frame.sampledAtMs);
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
            if (present) ++it;
            else it = m_frames.erase(it);
        }
    }

    void ClearForTests()
    { std::lock_guard<std::mutex> lock(m_mutex); m_frames.clear(); }

    static std::size_t const MaxFrames = 256u;

private:
    struct Entry
    {
        GroupIdentity group;
        EncounterSpatialIntentFrame frame;
    };
    mutable std::mutex m_mutex;
    std::map<std::uint32_t, Entry> m_frames;
};

} } // namespace PartyBotEngine::GroupRaid
#endif
