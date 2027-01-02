#ifndef MANGOS_PARTYBOT_MAP_MEMBER_PARTITION_REGISTRY_H
#define MANGOS_PARTYBOT_MAP_MEMBER_PARTITION_REGISTRY_H

#include "GroupRaidContract.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

namespace PartyBotEngine
{

// Shared value-only store for live Map-owned observations. Each Map replaces
// only its own frame; the Map lifetime generation fences recreated objects.
class MapMemberPartitionRegistry
{
public:
    enum class PublishResult
    {
        Accepted, InvalidPartition, StalePartition, RetiredPartition,
        StaleSampleTime, InvalidObservation, DuplicateGroup, StaleBinding,
        EpochExhausted
    };

    static MapMemberPartitionRegistry& Instance()
    {
        static MapMemberPartitionRegistry registry;
        return registry;
    }

    // Atomically replaces one Map's observations for one tick. An empty
    // frame is meaningful: this Map currently owns no live Group members.
    // Invalid frames never partially mutate the registry.
    PublishResult PublishFrame(
        GroupRaid::MapPartitionIdentity const& partition,
        std::uint32_t sampledAtMs,
        std::vector<GroupRaid::MapMemberPartitionObservation> const& observations)
    {
        if (!partition.IsValid())
            return PublishResult::InvalidPartition;

        std::lock_guard<std::mutex> lock(m_mutex);
        MapKey const key(partition.mapId, partition.instanceId);
        PartitionState previous;
        auto const current = m_partitions.find(key);
        if (current != m_partitions.end() && current->second.identity.IsValid())
        {
            if (partition.lifetimeGeneration < current->second.identity.lifetimeGeneration)
                return PublishResult::StalePartition;
            if (partition.lifetimeGeneration == current->second.identity.lifetimeGeneration)
            {
                if (current->second.identity != partition)
                    return PublishResult::InvalidPartition;
                if (current->second.retired)
                    return PublishResult::RetiredPartition;
                if (current->second.hasSample && !GroupRaid::ObservationSampleIsNotOlder(
                        sampledAtMs, current->second.sampledAtMs))
                    return PublishResult::StaleSampleTime;
                previous = current->second;
            }
        }

        // Validate and build the complete replacement off to the side. A bad
        // frame must never partly mutate/retire an existing Map partition.
        std::map<std::uint32_t, GroupRaid::MapMemberPartitionCursor> nextGroups;
        for (GroupRaid::MapMemberPartitionObservation const& source : observations)
        {
            if (source.partition != partition || !source.group.IsValid() ||
                !source.membership.IsValid())
                return PublishResult::InvalidObservation;

            std::uint32_t const groupId = source.group.coreGroupId;
            if (nextGroups.find(groupId) != nextGroups.end())
                return PublishResult::DuplicateGroup;

            GroupRaid::MapMemberPartitionCursor cursor;
            auto previousGroup = previous.groups.find(groupId);
            if (previousGroup != previous.groups.end() && previousGroup->second.group == source.group)
            {
                cursor = previousGroup->second;
                if (cursor.epoch.value == std::numeric_limits<std::uint64_t>::max())
                    return PublishResult::EpochExhausted;
            }

            GroupRaid::MapMemberPartitionObservation observation = source;
            observation.epoch.value = cursor.epoch.IsValid()
                ? cursor.epoch.value + 1 : 1;
            observation.sampledAtMs = sampledAtMs;
            GroupRaid::MapMemberPartitionApplyResult const apply =
                GroupRaid::ApplyMapMemberPartitionObservation(cursor, observation);
            if (apply == GroupRaid::MapMemberPartitionApplyResult::StaleBinding)
                return PublishResult::StaleBinding;
            if (apply != GroupRaid::MapMemberPartitionApplyResult::AcceptedComplete &&
                apply != GroupRaid::MapMemberPartitionApplyResult::AcceptedIncomplete)
                return PublishResult::InvalidObservation;
            nextGroups.emplace(groupId, std::move(cursor));
        }

        PartitionState replacement;
        replacement.identity = partition;
        replacement.sampledAtMs = sampledAtMs;
        replacement.hasSample = true;
        replacement.groups.swap(nextGroups);
        m_partitions[key] = std::move(replacement);
        return PublishResult::Accepted;
    }

    // Invalidate one actor before Map::Remove detaches the Player. Keep the
    // last binding as a stale-writer fence, but mark the partition Partial.
    bool InvalidateMember(
        GroupRaid::MapPartitionIdentity const& partition,
        Guid memberGuid,
        std::uint64_t expectedBindingGeneration,
        std::uint64_t tombstoneBindingGeneration,
        std::uint32_t sampledAtMs)
    {
        if (!partition.IsValid() || !memberGuid || !expectedBindingGeneration)
            return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto stateItr = m_partitions.find(MapKey(partition.mapId, partition.instanceId));
        if (stateItr == m_partitions.end() || stateItr->second.identity != partition ||
            stateItr->second.retired)
            return false;
        PartitionState& state = stateItr->second;
        if (state.hasSample && !GroupRaid::ObservationSampleIsNotOlder(
                sampledAtMs, state.sampledAtMs))
            return false;

        bool invalidated = false;
        for (auto& group : state.groups)
        {
            GroupRaid::MapMemberPartitionCursor& cursor = group.second;
            auto member = std::lower_bound(
                cursor.members.begin(), cursor.members.end(), memberGuid,
                [](GroupRaid::MapMemberObservation const& value, Guid guid)
                { return value.memberGuid < guid; });
            if (member == cursor.members.end() || member->memberGuid != memberGuid ||
                member->bindingGeneration.value != expectedBindingGeneration)
                continue;
            if (cursor.epoch.value == std::numeric_limits<std::uint64_t>::max() ||
                tombstoneBindingGeneration <= expectedBindingGeneration)
            {
                // Exhausted epochs/bindings cannot be safely rebound. Freeze
                // this cursor permanently rather than allowing uint64 wrap.
                cursor.epoch.value = std::numeric_limits<std::uint64_t>::max();
                cursor.members.clear();
                cursor.hasCompleteObservation = false;
                cursor.completeness = GroupRaid::ObservationCompleteness::Unknown;
            }
            else
            {
                ++cursor.epoch.value;
                // The tombstone is reserved from the same process-wide token
                // source as Map/Player identities, so the next Add is greater.
                member->bindingGeneration.value = tombstoneBindingGeneration;
                cursor.completeness = GroupRaid::ObservationCompleteness::Partial;
            }
            cursor.sampledAtMs = sampledAtMs;
            invalidated = true;
        }
        if (invalidated)
        {
            state.sampledAtMs = sampledAtMs;
            state.hasSample = true;
        }
        return invalidated;
    }

    // World-thread freshness sweep. Expired observations become Unknown,
    // but Group/Map identity and epoch fences survive so the next fresh Map
    // frame advances rather than restarting its partition epoch.
    std::size_t ExpireStalePartitions(std::uint32_t nowMs, std::uint32_t maxAgeMs)
    {
        if (maxAgeMs >= 0x80000000u)
            return 0;
        std::lock_guard<std::mutex> lock(m_mutex);
        std::size_t expiredPartitions = 0;
        for (auto& partition : m_partitions)
        {
            PartitionState& state = partition.second;
            if (!state.identity.IsValid() || state.retired || !state.hasSample ||
                state.groups.empty())
                continue;
            bool partitionExpired = false;
            for (auto& group : state.groups)
            {
                GroupRaid::MapMemberPartitionCursor& cursor = group.second;
                bool const clockIsNotOlder = GroupRaid::ObservationSampleIsNotOlder(
                    nowMs, cursor.sampledAtMs);
                std::uint32_t const ageMs =
                    static_cast<std::uint32_t>(nowMs - cursor.sampledAtMs);
                if (clockIsNotOlder && ageMs <= maxAgeMs)
                    continue;
                // Freshness is per (Group, Map) cursor. A removal in one
                // Group must not refresh another Group on the same Map.
                cursor.members.clear();
                cursor.hasCompleteObservation = false;
                cursor.completeness = GroupRaid::ObservationCompleteness::Unknown;
                cursor.sampledAtMs = nowMs;
                partitionExpired = true;
            }
            if (partitionExpired)
            {
                // Fence frames captured before the sweep; preserve each
                // cursor epoch so the next frame remains monotonic.
                state.sampledAtMs = nowMs;
                state.hasSample = true;
                ++expiredPartitions;
            }
        }
        return expiredPartitions;
    }
    // Only the exact Map lifetime may retire a partition. Old cleanup cannot
    // erase a newer Map that reused the same map/instance pair.
    bool RetirePartition(GroupRaid::MapPartitionIdentity const& partition)
    {
        if (!partition.IsValid())
            return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto itr = m_partitions.find(MapKey(partition.mapId, partition.instanceId));
        if (itr == m_partitions.end() || itr->second.identity != partition ||
            itr->second.retired)
            return false;
        itr->second.groups.clear();
        itr->second.retired = true;
        return true;
    }

    bool CopyCurrentComplete(
        GroupRaid::GroupIdentity const& group,
        GroupRaid::MapPartitionIdentity const& partition,
        GroupRaid::MapMemberPartitionCursor& cursor) const
    {
        if (!group.IsValid() || !partition.IsValid())
            return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto itr = m_partitions.find(MapKey(partition.mapId, partition.instanceId));
        if (itr == m_partitions.end() || itr->second.identity != partition ||
            itr->second.retired)
            return false;
        auto groupItr = itr->second.groups.find(group.coreGroupId);
        if (groupItr == itr->second.groups.end() || groupItr->second.group != group ||
            !groupItr->second.initialized || !groupItr->second.hasCompleteObservation ||
            groupItr->second.completeness != GroupRaid::ObservationCompleteness::Complete)
            return false;
        cursor = groupItr->second;
        return true;
    }

    // The future Group-wide reducer consumes these copied cursors. Partial
    // partitions are included; absent/Unknown is never represented as empty.
    std::size_t CopyPartitionsForGroup(
        GroupRaid::GroupIdentity const& group,
        std::vector<GroupRaid::MapMemberPartitionCursor>& cursors) const
    {
        cursors.clear();
        if (!group.IsValid())
            return 0;
        std::lock_guard<std::mutex> lock(m_mutex);
        for (auto const& partition : m_partitions)
        {
            if (partition.second.retired)
                continue;
            auto found = partition.second.groups.find(group.coreGroupId);
            if (found == partition.second.groups.end() || found->second.group != group ||
                !found->second.initialized)
                continue;
            cursors.push_back(found->second);
        }
        return cursors.size();
    }

    void ClearForTests()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_partitions.clear();
    }

private:
    struct MapKey
    {
        std::uint32_t mapId;
        std::uint32_t instanceId;
        MapKey(std::uint32_t map, std::uint32_t instance)
            : mapId(map), instanceId(instance) {}
        bool operator<(MapKey const& other) const
        {
            return mapId < other.mapId ||
                (mapId == other.mapId && instanceId < other.instanceId);
        }
    };
    struct PartitionState
    {
        GroupRaid::MapPartitionIdentity identity;
        std::uint32_t sampledAtMs = 0;
        bool hasSample = false;
        bool retired = false;
        std::map<std::uint32_t, GroupRaid::MapMemberPartitionCursor> groups;
    };
    MapMemberPartitionRegistry() = default;
    MapMemberPartitionRegistry(MapMemberPartitionRegistry const&) = delete;
    MapMemberPartitionRegistry& operator=(MapMemberPartitionRegistry const&) = delete;
    mutable std::mutex m_mutex;
    std::map<MapKey, PartitionState> m_partitions;
};

}
#endif
