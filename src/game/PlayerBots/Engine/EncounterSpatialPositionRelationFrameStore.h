#ifndef MANGOS_PARTYBOT_ENCOUNTER_SPATIAL_POSITION_RELATION_FRAME_STORE_H
#define MANGOS_PARTYBOT_ENCOUNTER_SPATIAL_POSITION_RELATION_FRAME_STORE_H
#include "EncounterSpatialPositionRelationFrame.h"
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <utility>
#include <vector>
namespace PartyBotEngine { namespace GroupRaid {
class EncounterSpatialPositionRelationFrameStore
{
public:
    static EncounterSpatialPositionRelationFrameStore& Instance()
    { static EncounterSpatialPositionRelationFrameStore s; return s; }
    bool Publish(EncounterSpatialPositionRelationFrame const& frame,
        GroupRaidObservation const& group, EncounterObservationFrame const& encounter,
        EncounterSpatialGeometryFrame const& geometry, std::uint32_t nowMs)
    {
        if (!ValidateEncounterSpatialPositionRelationFrame(
                frame,group,encounter,geometry,nowMs)) return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_frames.count(frame.group.coreGroupId) && m_frames.size()>=MaxFrames)
            return false;
        Entry e; e.group=frame.group; e.frame=frame;
        m_frames[frame.group.coreGroupId]=std::move(e);
        return true;
    }
    bool CopyCurrent(GroupIdentity const& group, MembershipGeneration membership,
        EncounterIdentity const& encounter, ObservationEpoch groupEpoch,
        ObservationEpoch encounterEpoch, std::uint32_t geometryFrameSampledAtMs,
        std::uint32_t nowMs, std::uint32_t maxAgeMs,
        EncounterSpatialPositionRelationFrame& output) const
    {
        output=EncounterSpatialPositionRelationFrame();
        if (!group.IsValid() || !membership.IsValid() || !encounter.IsValid() ||
            !groupEpoch.IsValid() || !encounterEpoch.IsValid() ||
            encounter.group!=group || maxAgeMs>=0x80000000u) return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it=m_frames.find(group.coreGroupId);
        if (it==m_frames.end() || it->second.group!=group ||
            it->second.frame.membership!=membership ||
            it->second.frame.encounter!=encounter ||
            it->second.frame.groupRaidEpoch!=groupEpoch ||
            it->second.frame.encounterEpoch!=encounterEpoch ||
            it->second.frame.geometryFrameSampledAtMs!=geometryFrameSampledAtMs) return false;
        auto age=static_cast<std::uint32_t>(nowMs-it->second.frame.sampledAtMs);
        if (!ObservationSampleIsNotOlder(nowMs,it->second.frame.sampledAtMs) ||
            age>maxAgeMs) return false;
        output=it->second.frame; return true;
    }
    void RetireGroup(GroupIdentity const& group)
    {
        if (!group.IsValid()) return;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it=m_frames.find(group.coreGroupId);
        if (it!=m_frames.end() && it->second.group==group) m_frames.erase(it);
    }
    void RetireAbsentGroups(std::vector<GroupIdentity> const& active)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for(auto it=m_frames.begin();it!=m_frames.end();)
        {
            bool found=false;
            for(auto const& g:active) if(g==it->second.group){found=true;break;}
            if(found)++it;else it=m_frames.erase(it);
        }
    }
    void ClearForTests(){std::lock_guard<std::mutex> lock(m_mutex);m_frames.clear();}
    static std::size_t const MaxFrames=256u;
private:
    struct Entry{GroupIdentity group;EncounterSpatialPositionRelationFrame frame;};
    mutable std::mutex m_mutex;
    std::map<std::uint32_t,Entry> m_frames;
};
} }
#endif
