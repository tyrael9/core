#include "EncounterObservationStore.h"

#include <algorithm>
#include <limits>
#include <map>
#include <mutex>
#include <utility>

namespace PartyBotEngine {
namespace GroupRaid {
namespace {

struct MapPartitionKey
{
    std::uint32_t mapId;
    std::uint32_t instanceId;

    MapPartitionKey(std::uint32_t map, std::uint32_t instance)
        : mapId(map), instanceId(instance) {}

    bool operator<(MapPartitionKey const& other) const
    {
        return mapId < other.mapId ||
            (mapId == other.mapId && instanceId < other.instanceId);
    }
};

class EncounterMapPartitionRegistry
{
public:
    enum class PublishResult
    {
        Accepted,
        InvalidPartition,
        StalePartition,
        RetiredPartition,
        StaleSampleTime,
        InvalidObservation,
        DuplicateGroup,
        StaleMembership,
        EpochExhausted
    };

    static EncounterMapPartitionRegistry& Instance()
    {
        static EncounterMapPartitionRegistry registry;
        return registry;
    }

    PublishResult PublishFrame(
        MapPartitionIdentity const& partition,
        std::uint32_t sampledAtMs,
        std::vector<EncounterMapPartitionObservation> const& observations)
    {
        if (!partition.IsValid())
            return PublishResult::InvalidPartition;

        std::lock_guard<std::mutex> lock(m_mutex);
        MapPartitionKey const key = { partition.mapId, partition.instanceId };
        PartitionState previous;
        auto const current = m_partitions.find(key);
        if (current != m_partitions.end() &&
            current->second.identity.IsValid())
        {
            if (partition.lifetimeGeneration <
                current->second.identity.lifetimeGeneration)
                return PublishResult::StalePartition;
            if (partition.lifetimeGeneration ==
                current->second.identity.lifetimeGeneration)
            {
                if (current->second.identity != partition)
                    return PublishResult::InvalidPartition;
                if (current->second.retired)
                    return PublishResult::RetiredPartition;
                if (current->second.hasSample &&
                    !ObservationSampleIsNotOlder(
                        sampledAtMs, current->second.sampledAtMs))
                    return PublishResult::StaleSampleTime;
                previous = current->second;
            }
        }

        std::map<std::uint32_t, EncounterMapPartitionCursor> nextGroups;
        for (EncounterMapPartitionObservation const& source : observations)
        {
            if (source.partition != partition || !source.group.IsValid() ||
                !source.membership.IsValid() ||
                !IsValidObservationCompleteness(source.completeness) ||
                !IsValidEncounterMapActivityState(source.activity))
                return PublishResult::InvalidObservation;

            std::uint32_t const groupId = source.group.coreGroupId;
            if (nextGroups.find(groupId) != nextGroups.end())
                return PublishResult::DuplicateGroup;

            EncounterMapPartitionCursor cursor;
            auto previousGroup = previous.groups.find(groupId);
            if (previousGroup != previous.groups.end())
            {
                if (source.group.generation <
                    previousGroup->second.group.generation)
                    return PublishResult::StaleMembership;
                if (source.group == previousGroup->second.group)
                {
                    cursor = previousGroup->second;
                    if (source.membership.value <
                        cursor.membership.value)
                        return PublishResult::StaleMembership;
                    if (cursor.epoch.value ==
                        std::numeric_limits<std::uint64_t>::max())
                        return PublishResult::EpochExhausted;
                }
            }

            EncounterMapPartitionObservation observation = source;
            observation.epoch.value = cursor.epoch.IsValid()
                ? cursor.epoch.value + 1 : 1;
            observation.sampledAtMs = sampledAtMs;
            EncounterMapPartitionApplyResult const applied =
                ApplyEncounterMapPartitionObservation(cursor, observation);
            if (applied != EncounterMapPartitionApplyResult::AcceptedComplete &&
                applied != EncounterMapPartitionApplyResult::AcceptedIncomplete)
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

    bool MarkIncomplete(
        MapPartitionIdentity const& partition, std::uint32_t sampledAtMs)
    {
        if (!partition.IsValid())
            return false;

        std::lock_guard<std::mutex> lock(m_mutex);
        auto stateItr = m_partitions.find(
            MapPartitionKey(partition.mapId, partition.instanceId));
        if (stateItr == m_partitions.end() ||
            stateItr->second.identity != partition ||
            stateItr->second.retired)
            return false;

        PartitionState& state = stateItr->second;
        if (state.hasSample &&
            !ObservationSampleIsNotOlder(sampledAtMs, state.sampledAtMs))
            return false;

        for (auto& group : state.groups)
        {
            EncounterMapPartitionCursor& cursor = group.second;
            if (cursor.epoch.value ==
                std::numeric_limits<std::uint64_t>::max())
            {
                cursor.completeness = ObservationCompleteness::Unknown;
                cursor.activity = EncounterMapActivityState::Unknown;
                cursor.activityAuthoritative = false;
                cursor.subjects.clear();
                cursor.instanceSources = EncounterInstanceSourceSnapshot();
                cursor.hasCompleteObservation = false;
                cursor.sampledAtMs = sampledAtMs;
                continue;
            }
            ++cursor.epoch.value;
            cursor.completeness = ObservationCompleteness::Partial;
            cursor.activity = EncounterMapActivityState::Unknown;
            cursor.activityAuthoritative = false;
            cursor.subjects.clear();
            cursor.instanceSources = EncounterInstanceSourceSnapshot();
            cursor.hasCompleteObservation = false;
            cursor.sampledAtMs = sampledAtMs;
        }

        state.sampledAtMs = sampledAtMs;
        state.hasSample = true;
        return true;
    }

    bool RetirePartition(MapPartitionIdentity const& partition)
    {
        if (!partition.IsValid())
            return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto itr = m_partitions.find(
            MapPartitionKey{partition.mapId, partition.instanceId});
        if (itr == m_partitions.end() ||
            itr->second.identity != partition ||
            itr->second.retired)
            return false;
        itr->second.groups.clear();
        itr->second.retired = true;
        return true;
    }

    std::size_t CopyForGroup(
        GroupIdentity const& group,
        std::vector<EncounterMapPartitionCursor>& cursors) const
    {
        cursors.clear();
        if (!group.IsValid())
            return 0;
        std::lock_guard<std::mutex> lock(m_mutex);
        for (auto const& partition : m_partitions)
        {
            if (partition.second.retired)
                continue;
            auto const found = partition.second.groups.find(group.coreGroupId);
            if (found == partition.second.groups.end() ||
                found->second.group != group ||
                !found->second.initialized)
                continue;
            cursors.push_back(found->second);
        }
        std::sort(cursors.begin(), cursors.end(),
            [](EncounterMapPartitionCursor const& left,
               EncounterMapPartitionCursor const& right)
            {
                if (left.partition.mapId != right.partition.mapId)
                    return left.partition.mapId < right.partition.mapId;
                if (left.partition.instanceId != right.partition.instanceId)
                    return left.partition.instanceId < right.partition.instanceId;
                return left.partition.lifetimeGeneration <
                    right.partition.lifetimeGeneration;
            });
        return cursors.size();
    }

    void ClearForTests()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_partitions.clear();
    }

private:
    struct PartitionState
    {
        MapPartitionIdentity identity;
        std::uint32_t sampledAtMs = 0;
        bool hasSample = false;
        bool retired = false;
        std::map<std::uint32_t, EncounterMapPartitionCursor> groups;
    };

    EncounterMapPartitionRegistry() = default;
    EncounterMapPartitionRegistry(EncounterMapPartitionRegistry const&) = delete;
    EncounterMapPartitionRegistry& operator=(EncounterMapPartitionRegistry const&) = delete;

    mutable std::mutex m_mutex;
    std::map<MapPartitionKey, PartitionState> m_partitions;
};

EncounterMapActivityState EvaluateGroupEncounterActivity(
    GroupRaidObservation const& groupObservation,
    std::vector<EncounterMapPartitionCursor> const& sources,
    std::uint32_t nowMs, std::uint32_t maxAgeMs)
{
    std::uint32_t groupAgeMs = 0;
    if (!groupObservation.group.IsValid() ||
        !groupObservation.membership.IsValid() ||
        !groupObservation.epoch.IsValid() ||
        !EncounterObservationSampleAge(
            nowMs, groupObservation.sampledAtMs, maxAgeMs, groupAgeMs))
        return EncounterMapActivityState::Unknown;

    bool allInactive = groupObservation.completeness ==
        ObservationCompleteness::Complete &&
        !groupObservation.partitions.empty();
    bool anyActive = false;

    for (GroupRaidObservationPartition const& expected :
         groupObservation.partitions)
    {
        if (!expected.usable || !expected.fresh ||
            expected.completeness != ObservationCompleteness::Complete)
        {
            allInactive = false;
            continue;
        }

        EncounterMapPartitionCursor const* match = nullptr;
        std::size_t matchCount = 0;
        for (EncounterMapPartitionCursor const& source : sources)
        {
            if (source.group == groupObservation.group &&
                source.partition == expected.partition)
            {
                match = &source;
                ++matchCount;
            }
        }
        if (matchCount != 1 || !match)
        {
            allInactive = false;
            continue;
        }

        std::uint32_t ageMs = 0;
        if (!match->initialized ||
            match->membership != groupObservation.membership ||
            !EncounterObservationSampleAge(
                nowMs, match->sampledAtMs, maxAgeMs, ageMs))
        {
            allInactive = false;
            continue;
        }

        if (match->activity == EncounterMapActivityState::Active)
        {
            anyActive = true;
            continue;
        }

        // Lifecycle authority is independent from subject-census completeness.
        // An opted-in instance script may authoritatively report Inactive while
        // this Map's Creature/Add/GameObject subject set remains Partial.
        if (match->activity != EncounterMapActivityState::Inactive ||
            !match->activityAuthoritative)
            allInactive = false;
    }

    // A source present in the encounter registry but absent from the
    // authoritative Group/Raid partition set signals a topology mismatch.
    // It must never be mistaken for proof that every Map is inactive.
    for (EncounterMapPartitionCursor const& source : sources)
    {
        bool expected = false;
        for (GroupRaidObservationPartition const& partition :
             groupObservation.partitions)
            if (source.partition == partition.partition)
            {
                expected = true;
                break;
            }
        if (!expected)
            allInactive = false;
    }

    if (anyActive)
        return EncounterMapActivityState::Active;
    if (allInactive)
        return EncounterMapActivityState::Inactive;
    return EncounterMapActivityState::Unknown;
}

struct EncounterSessionState
{
    GroupIdentity group;
    MembershipGeneration membership;
    EncounterIdentity identity;
    std::uint32_t inactiveSinceMs = 0;
    std::uint64_t lastSeenFrame = 0;
    bool active = false;
    bool hasInactiveSince = false;
    bool hasIdentity = false;
};


class EncounterMapObjectRegistry
{
public:
    static EncounterMapObjectRegistry& Instance()
    {
        static EncounterMapObjectRegistry registry;
        return registry;
    }

    bool Observe(MapPartitionIdentity const& partition, Guid guid,
        std::uint32_t entry, EncounterSubjectKind kind, bool added,
        EncounterMapObjectRemovalKind removalKind)
    {
        if (!partition.IsValid() || !guid || !entry ||
            !IsValidEncounterSubjectKind(kind) ||
            !IsValidEncounterMapObjectRemovalKind(removalKind))
            return false;

        std::lock_guard<std::mutex> lock(m_mutex);
        MapPartitionKey const key(partition.mapId, partition.instanceId);
        auto itr = m_partitions.find(key);
        if (itr == m_partitions.end())
        {
            if (!added)
                return false;
            PartitionState state;
            state.identity = partition;
            itr = m_partitions.emplace(key, std::move(state)).first;
        }
        else if (partition.lifetimeGeneration <
                 itr->second.identity.lifetimeGeneration)
            return false;
        else if (partition.lifetimeGeneration >
                 itr->second.identity.lifetimeGeneration)
        {
            PartitionState replacement;
            replacement.identity = partition;
            itr->second = std::move(replacement);
        }
        else if (itr->second.identity != partition || itr->second.retired)
            return false;

        PartitionState& state = itr->second;
        EncounterMapObjectIdentity identity;
        identity.guid = guid;
        identity.entry = entry;
        identity.kind = kind;
        if (!added)
        {
            state.objects.erase(guid);
            if (removalKind == EncounterMapObjectRemovalKind::GridUnload)
                return true;

            auto existingRemoval = state.removals.find(guid);
            if (existingRemoval != state.removals.end())
            {
                existingRemoval->second = identity;
                return true;
            }
            if (state.removals.size() >= MaxTrackedObjectsPerMap)
            {
                state.removalsTruncated = true;
                return false;
            }
            state.removals.emplace(guid, identity);
            return true;
        }

        // A fresh Add/respawn is positive evidence that this stable GUID is
        // present again. It clears only its own earlier terminal tombstone.
        state.removals.erase(guid);
        auto existing = state.objects.find(guid);
        if (existing != state.objects.end())
        {
            existing->second = identity;
            return true;
        }
        if (state.objects.size() >= MaxTrackedObjectsPerMap)
        {
            state.truncated = true;
            return false;
        }
        state.objects.emplace(guid, identity);
        return true;
    }

    bool Copy(MapPartitionIdentity const& partition,
        std::vector<EncounterMapObjectIdentity>& objects,
        bool& truncated) const
    {
        objects.clear();
        truncated = false;
        if (!partition.IsValid())
            return false;

        std::lock_guard<std::mutex> lock(m_mutex);
        auto itr = m_partitions.find(
            MapPartitionKey(partition.mapId, partition.instanceId));
        if (itr == m_partitions.end() ||
            itr->second.identity != partition || itr->second.retired)
            return false;

        PartitionState const& state = itr->second;
        truncated = state.truncated ||
            state.objects.size() > MaxEncounterObservationSubjects;
        objects.reserve(std::min(
            state.objects.size(), MaxEncounterObservationSubjects));
        for (auto const& object : state.objects)
        {
            if (objects.size() >= MaxEncounterObservationSubjects)
                break;
            objects.push_back(object.second);
        }
        return true;
    }

    bool CopyRemovals(MapPartitionIdentity const& partition,
        std::vector<EncounterMapObjectIdentity>& removals,
        bool& truncated) const
    {
        removals.clear();
        truncated = false;
        if (!partition.IsValid())
            return false;

        std::lock_guard<std::mutex> lock(m_mutex);
        auto itr = m_partitions.find(
            MapPartitionKey(partition.mapId, partition.instanceId));
        if (itr == m_partitions.end() ||
            itr->second.identity != partition || itr->second.retired)
            return false;

        PartitionState const& state = itr->second;
        truncated = state.removalsTruncated ||
            state.removals.size() > MaxEncounterObservationSubjects;
        removals.reserve(std::min(
            state.removals.size(), MaxEncounterObservationSubjects));
        for (auto const& removal : state.removals)
        {
            if (removals.size() >= MaxEncounterObservationSubjects)
                break;
            removals.push_back(removal.second);
        }
        return true;
    }

    bool Retire(MapPartitionIdentity const& partition)
    {
        if (!partition.IsValid())
            return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        MapPartitionKey const key(partition.mapId, partition.instanceId);
        auto itr = m_partitions.find(key);
        if (itr == m_partitions.end())
        {
            PartitionState state;
            state.identity = partition;
            state.retired = true;
            m_partitions.emplace(key, std::move(state));
            return true;
        }
        if (partition.lifetimeGeneration <
            itr->second.identity.lifetimeGeneration)
            return false;
        if (partition.lifetimeGeneration >
            itr->second.identity.lifetimeGeneration)
        {
            PartitionState replacement;
            replacement.identity = partition;
            replacement.retired = true;
            itr->second = std::move(replacement);
            return true;
        }
        if (itr->second.identity != partition || itr->second.retired)
            return false;
        itr->second.objects.clear();
        itr->second.removals.clear();
        itr->second.truncated = false;
        itr->second.removalsTruncated = false;
        itr->second.retired = true;
        return true;
    }

    void ClearForTests()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_partitions.clear();
    }

private:
    static std::size_t const MaxTrackedObjectsPerMap = 4096;
    struct PartitionState
    {
        MapPartitionIdentity identity;
        std::map<Guid, EncounterMapObjectIdentity> objects;
        std::map<Guid, EncounterMapObjectIdentity> removals;
        bool truncated = false;
        bool removalsTruncated = false;
        bool retired = false;
    };

    EncounterMapObjectRegistry() = default;
    EncounterMapObjectRegistry(EncounterMapObjectRegistry const&) = delete;
    EncounterMapObjectRegistry& operator=(EncounterMapObjectRegistry const&) = delete;
    mutable std::mutex m_mutex;
    std::map<MapPartitionKey, PartitionState> m_partitions;
};

class EncounterObservationRegistry
{
public:
    static EncounterObservationRegistry& Instance()
    {
        static EncounterObservationRegistry registry;
        return registry;
    }

    void BeginFrame()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_frameGeneration;
        if (!m_frameGeneration)
        {
            m_frameGeneration = 1;
            for (auto& entry : m_entries)
                entry.second.session.lastSeenFrame = 0;
        }
    }

    void ProcessGroup(
        GroupRaidObservation const& groupObservation,
        std::vector<EncounterMapPartitionCursor> const& sourcePartitions,
        std::uint32_t nowMs, std::uint32_t maxAgeMs,
        std::uint32_t maxSkewMs, std::uint32_t settleMs)
    {
        if (!groupObservation.group.IsValid())
            return;

        std::lock_guard<std::mutex> lock(m_mutex);
        std::uint32_t const groupId = groupObservation.group.coreGroupId;
        Entry& entry = m_entries[groupId];
        if (entry.session.group.IsValid() &&
            entry.session.group != groupObservation.group)
            entry = Entry();

        EncounterSessionState& session = entry.session;
        session.group = groupObservation.group;
        session.membership = groupObservation.membership;
        session.lastSeenFrame = m_frameGeneration;

        EncounterMapActivityState const activity =
            EvaluateGroupEncounterActivity(
                groupObservation, sourcePartitions, nowMs, maxAgeMs);
        EncounterSessionView view;
        if (activity == EncounterMapActivityState::Active)
        {
            if (!session.active)
            {
                if (m_nextEncounterId ==
                    std::numeric_limits<std::uint64_t>::max())
                {
                    entry.hasObservation = false;
                    return;
                }
                ++m_nextEncounterId;
                session.identity.group = groupObservation.group;
                session.identity.encounterId = m_nextEncounterId;
                session.identity.generation = m_nextEncounterId;
                session.hasIdentity = true;
                session.active = true;
            }
            session.hasInactiveSince = false;
            view.identity = session.identity;
            view.lifecycle = EncounterLifecycleState::Active;
            view.hasIdentity = session.hasIdentity;
        }
        else if (activity == EncounterMapActivityState::Unknown)
        {
            // Unknown cannot end an active encounter. It also cancels any
            // pending settle window because absence is no longer established.
            session.hasInactiveSince = false;
            if (session.active && session.hasIdentity)
            {
                view.identity = session.identity;
                view.lifecycle = EncounterLifecycleState::Active;
                view.hasIdentity = true;
            }
        }
        else if (activity == EncounterMapActivityState::Inactive)
        {
            if (session.active && session.hasIdentity)
            {
                if (!session.hasInactiveSince)
                {
                    session.hasInactiveSince = true;
                    session.inactiveSinceMs = nowMs;
                }
                std::uint32_t const elapsed = static_cast<std::uint32_t>(
                    nowMs - session.inactiveSinceMs);
                if (settleMs == 0 ||
                    (ObservationSampleIsNotOlder(
                        nowMs, session.inactiveSinceMs) &&
                     elapsed >= settleMs))
                {
                    session.active = false;
                    session.hasInactiveSince = false;
                    view.identity = session.identity;
                    view.lifecycle = EncounterLifecycleState::Ended;
                    view.hasIdentity = true;
                }
                else
                {
                    view.identity = session.identity;
                    view.lifecycle = EncounterLifecycleState::Active;
                    view.hasIdentity = true;
                }
            }
        }

        if (!view.hasIdentity)
        {
            entry.hasObservation = false;
            entry.observation = EncounterObservationFrame();
            entry.cursor = EncounterObservationCursor();
            return;
        }

        EncounterObservationFrame reduced;
        EncounterObservationReductionResult const result =
            ReduceEncounterObservation(
                groupObservation, view, sourcePartitions, nowMs,
                maxAgeMs, maxSkewMs, entry.cursor, reduced);
        if (result == EncounterObservationReductionResult::AcceptedComplete ||
            result == EncounterObservationReductionResult::AcceptedPartial)
        {
            entry.observation = std::move(reduced);
            entry.hasObservation = true;
        }
        else
        {
            entry.hasObservation = false;
            entry.observation = EncounterObservationFrame();
        }
    }

    void EndFrame(std::vector<GroupIdentity> const& activeGroups)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (auto itr = m_entries.begin(); itr != m_entries.end();)
        {
            bool active = false;
            for (GroupIdentity const& group : activeGroups)
                if (itr->second.session.group == group)
                {
                    active = true;
                    break;
                }
            if (!active)
                itr = m_entries.erase(itr);
            else
            {
                // A Group can remain live while its current Group/Raid
                // observation is temporarily unavailable. Preserve an active
                // session identity, but never keep publishing its prior frame.
                if (itr->second.session.lastSeenFrame != m_frameGeneration)
                {
                    itr->second.hasObservation = false;
                    itr->second.observation = EncounterObservationFrame();
                }
                ++itr;
            }
        }
    }

    EncounterObservationLookupResult LookupCurrent(
        GroupIdentity const& group,
        std::uint32_t nowMs, std::uint32_t maxAgeMs,
        EncounterObservationFrame& observation) const
    {
        if (!group.IsValid() || maxAgeMs >= 0x80000000u)
            return EncounterObservationLookupResult::ActiveButUnavailable;

        std::lock_guard<std::mutex> lock(m_mutex);
        auto itr = m_entries.find(group.coreGroupId);
        if (itr == m_entries.end() ||
            itr->second.session.group != group ||
            !itr->second.session.active)
            return EncounterObservationLookupResult::NoActiveEncounter;

        Entry const& entry = itr->second;
        EncounterSessionState const& session = entry.session;
        if (!session.hasIdentity || session.identity.group != group ||
            !entry.hasObservation || entry.observation.group != group ||
            entry.observation.membership != session.membership)
            return EncounterObservationLookupResult::ActiveButUnavailable;

        std::uint32_t ageMs = 0;
        if (!EncounterObservationSampleAge(
                nowMs, entry.observation.sampledAtMs, maxAgeMs, ageMs))
            return EncounterObservationLookupResult::ActiveButUnavailable;

        observation = entry.observation;
        return EncounterObservationLookupResult::Current;
    }

    EncounterObservationLookupResult LookupCurrent(
        GroupIdentity const& group, MembershipGeneration membership,
        std::uint32_t nowMs, std::uint32_t maxAgeMs,
        EncounterObservationFrame& observation) const
    {
        if (!group.IsValid() || !membership.IsValid() ||
            maxAgeMs >= 0x80000000u)
            return EncounterObservationLookupResult::ActiveButUnavailable;

        std::lock_guard<std::mutex> lock(m_mutex);
        auto itr = m_entries.find(group.coreGroupId);
        if (itr == m_entries.end() ||
            itr->second.session.group != group ||
            !itr->second.session.active)
            return EncounterObservationLookupResult::NoActiveEncounter;

        Entry const& entry = itr->second;
        EncounterSessionState const& session = entry.session;
        if (!session.hasIdentity || session.identity.group != group ||
            session.membership != membership || !entry.hasObservation ||
            entry.observation.group != group ||
            entry.observation.membership != membership)
            return EncounterObservationLookupResult::ActiveButUnavailable;

        std::uint32_t ageMs = 0;
        if (!EncounterObservationSampleAge(
                nowMs, entry.observation.sampledAtMs, maxAgeMs, ageMs))
            return EncounterObservationLookupResult::ActiveButUnavailable;

        observation = entry.observation;
        return EncounterObservationLookupResult::Current;
    }

    bool CopyCurrent(
        GroupIdentity const& group, MembershipGeneration membership,
        std::uint32_t nowMs, std::uint32_t maxAgeMs,
        EncounterObservationFrame& observation) const
    {
        // Preserve the historical copy contract: a fresh Ended frame remains
        // readable for diagnostics and lifecycle consumers even though the
        // new tri-state lookup reports that no spatial session is active.
        if (!group.IsValid() || !membership.IsValid() ||
            maxAgeMs >= 0x80000000u)
            return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto itr = m_entries.find(group.coreGroupId);
        if (itr == m_entries.end() || !itr->second.hasObservation ||
            itr->second.observation.group != group ||
            itr->second.observation.membership != membership)
            return false;

        std::uint32_t ageMs = 0;
        if (!EncounterObservationSampleAge(
                nowMs, itr->second.observation.sampledAtMs,
                maxAgeMs, ageMs))
            return false;
        observation = itr->second.observation;
        return true;
    }

    void ClearForTests()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_entries.clear();
        m_frameGeneration = 0;
        m_nextEncounterId = 0;
    }

private:
    struct Entry
    {
        EncounterSessionState session;
        EncounterObservationCursor cursor;
        EncounterObservationFrame observation;
        bool hasObservation = false;
    };

    EncounterObservationRegistry() = default;
    EncounterObservationRegistry(EncounterObservationRegistry const&) = delete;
    EncounterObservationRegistry& operator=(EncounterObservationRegistry const&) = delete;

    mutable std::mutex m_mutex;
    std::map<std::uint32_t, Entry> m_entries;
    std::uint64_t m_frameGeneration = 0;
    std::uint64_t m_nextEncounterId = 0;
};

} // anonymous namespace

EncounterMapPartitionPublishResult PublishEncounterMapPartitionObservationFrame(
    MapPartitionIdentity const& partition,
    std::uint32_t sampledAtMs,
    std::vector<EncounterMapPartitionObservation> const& observations)
{
    EncounterMapPartitionRegistry::PublishResult const result =
        EncounterMapPartitionRegistry::Instance().PublishFrame(
            partition, sampledAtMs, observations);
    switch (result)
    {
        case EncounterMapPartitionRegistry::PublishResult::Accepted:
            return EncounterMapPartitionPublishResult::Accepted;
        case EncounterMapPartitionRegistry::PublishResult::InvalidPartition:
            return EncounterMapPartitionPublishResult::InvalidPartition;
        case EncounterMapPartitionRegistry::PublishResult::StalePartition:
            return EncounterMapPartitionPublishResult::StalePartition;
        case EncounterMapPartitionRegistry::PublishResult::RetiredPartition:
            return EncounterMapPartitionPublishResult::RetiredPartition;
        case EncounterMapPartitionRegistry::PublishResult::StaleSampleTime:
            return EncounterMapPartitionPublishResult::StaleSampleTime;
        case EncounterMapPartitionRegistry::PublishResult::InvalidObservation:
            return EncounterMapPartitionPublishResult::InvalidObservation;
        case EncounterMapPartitionRegistry::PublishResult::DuplicateGroup:
            return EncounterMapPartitionPublishResult::DuplicateGroup;
        case EncounterMapPartitionRegistry::PublishResult::StaleMembership:
            return EncounterMapPartitionPublishResult::StaleMembership;
        case EncounterMapPartitionRegistry::PublishResult::EpochExhausted:
            return EncounterMapPartitionPublishResult::EpochExhausted;
    }
    return EncounterMapPartitionPublishResult::InvalidObservation;
}

bool ObserveEncounterMapObjectLifecycle(
    MapPartitionIdentity const& partition, Guid guid, std::uint32_t entry,
    EncounterSubjectKind kind, bool added,
    EncounterMapObjectRemovalKind removalKind)
{
    return EncounterMapObjectRegistry::Instance().Observe(
        partition, guid, entry, kind, added, removalKind);
}

bool CopyEncounterMapObjectRoster(
    MapPartitionIdentity const& partition,
    std::vector<EncounterMapObjectIdentity>& objects, bool& truncated)
{
    return EncounterMapObjectRegistry::Instance().Copy(
        partition, objects, truncated);
}

bool CopyEncounterMapObjectRemovalRoster(
    MapPartitionIdentity const& partition,
    std::vector<EncounterMapObjectIdentity>& removals,
    bool& truncated)
{
    return EncounterMapObjectRegistry::Instance().CopyRemovals(
        partition, removals, truncated);
}

bool RetireEncounterMapObjectRoster(MapPartitionIdentity const& partition)
{
    return EncounterMapObjectRegistry::Instance().Retire(partition);
}

bool MarkEncounterMapPartitionIncomplete(
    MapPartitionIdentity const& partition, std::uint32_t sampledAtMs)
{
    return EncounterMapPartitionRegistry::Instance().MarkIncomplete(
        partition, sampledAtMs);
}

bool RetireEncounterMapPartition(MapPartitionIdentity const& partition)
{
    bool const retiredPartition =
        EncounterMapPartitionRegistry::Instance().RetirePartition(partition);
    bool const retiredObjects =
        EncounterMapObjectRegistry::Instance().Retire(partition);
    return retiredPartition || retiredObjects;
}

std::size_t CopyEncounterMapPartitionsForGroup(
    GroupIdentity const& group,
    std::vector<EncounterMapPartitionCursor>& cursors)
{
    return EncounterMapPartitionRegistry::Instance().CopyForGroup(group, cursors);
}

void BeginEncounterObservationWorldFrame()
{
    EncounterObservationRegistry::Instance().BeginFrame();
}

void ProcessEncounterObservationGroupFrame(
    GroupRaidObservation const& groupObservation,
    std::uint32_t nowMs, std::uint32_t maxAgeMs,
    std::uint32_t maxSkewMs, std::uint32_t settleMs)
{
    std::vector<EncounterMapPartitionCursor> sourcePartitions;
    EncounterMapPartitionRegistry::Instance().CopyForGroup(
        groupObservation.group, sourcePartitions);
    EncounterObservationRegistry::Instance().ProcessGroup(
        groupObservation, sourcePartitions, nowMs,
        maxAgeMs, maxSkewMs, settleMs);
}

void EndEncounterObservationWorldFrame(
    std::vector<GroupIdentity> const& activeGroups)
{
    EncounterObservationRegistry::Instance().EndFrame(activeGroups);
}

EncounterObservationLookupResult LookupCurrentEncounterSession(
    GroupIdentity const& group,
    std::uint32_t nowMs, std::uint32_t maxAgeMs,
    EncounterObservationFrame& observation)
{
    return EncounterObservationRegistry::Instance().LookupCurrent(
        group, nowMs, maxAgeMs, observation);
}

EncounterObservationLookupResult LookupCurrentEncounterObservation(
    GroupIdentity const& group, MembershipGeneration membership,
    std::uint32_t nowMs, std::uint32_t maxAgeMs,
    EncounterObservationFrame& observation)
{
    return EncounterObservationRegistry::Instance().LookupCurrent(
        group, membership, nowMs, maxAgeMs, observation);
}

bool CopyCurrentEncounterObservation(
    GroupIdentity const& group, MembershipGeneration membership,
    std::uint32_t nowMs, std::uint32_t maxAgeMs,
    EncounterObservationFrame& observation)
{
    return EncounterObservationRegistry::Instance().CopyCurrent(
        group, membership, nowMs, maxAgeMs, observation);
}

std::uint32_t EncounterObservationDefaultMaxSourceAgeMs()
{
    return 5000u;
}

std::uint32_t EncounterObservationDefaultMaxSampleSkewMs()
{
    return 1000u;
}

std::uint32_t EncounterObservationDefaultSettleMs()
{
    return 2000u;
}

void ClearEncounterObservationStoresForTests()
{
    EncounterMapPartitionRegistry::Instance().ClearForTests();
    EncounterMapObjectRegistry::Instance().ClearForTests();
    EncounterObservationRegistry::Instance().ClearForTests();
}

} // namespace GroupRaid
} // namespace PartyBotEngine
