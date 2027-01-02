#ifndef MANGOS_PARTYBOT_GROUP_RAID_ENCOUNTER_OBJECTIVE_PROVIDER_CATALOG_H
#define MANGOS_PARTYBOT_GROUP_RAID_ENCOUNTER_OBJECTIVE_PROVIDER_CATALOG_H

#include "EncounterObservationTypes.h"
#include "GroupRaidEncounterObjectiveContract.h"
#include "GroupRaidObservationTypes.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

enum class EncounterObjectiveProviderResult : std::uint8_t
{
    Produced,
    NoCandidates,
    IncompleteObservation,
    InvalidObservation
};

typedef EncounterObjectiveProviderResult (*EncounterObjectiveProviderFunction)(
    GroupRaidObservation const&,
    EncounterObservationFrame const&,
    std::uint32_t,
    std::vector<EncounterObjectiveCandidate>&);

class GroupRaidEncounterObjectiveProviderCatalog
{
public:
    static GroupRaidEncounterObjectiveProviderCatalog& Instance()
    {
        static GroupRaidEncounterObjectiveProviderCatalog catalog;
        return catalog;
    }

    bool RegisterProvider(std::uint32_t providerId,
                          EncounterObjectiveProviderFunction provider)
    {
        if (!providerId || !provider)
            return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_providers.size() >= MaxProviders ||
            m_providers.find(providerId) != m_providers.end())
            return false;
        m_providers.emplace(providerId, provider);
        return true;
    }

    bool UnregisterProvider(std::uint32_t providerId)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_providers.erase(providerId) != 0u;
    }

    EncounterObjectiveProviderResult BuildCandidates(
        GroupRaidObservation const& groupObservation,
        EncounterObservationFrame const& encounterObservation,
        std::uint32_t nowMs,
        std::vector<EncounterObjectiveCandidate>& output) const
    {
        output.clear();
        if (!groupObservation.group.IsValid() ||
            !groupObservation.membership.IsValid() ||
            !groupObservation.epoch.IsValid() ||
            !IsValidGroupRosterType(groupObservation.rosterType) ||
            groupObservation.rosterType == GroupRosterType::Unknown ||
            groupObservation.members.empty() ||
            groupObservation.members.size() > MaxGroupRaidMembers)
            return EncounterObjectiveProviderResult::InvalidObservation;
        if (groupObservation.completeness != ObservationCompleteness::Complete)
            return EncounterObjectiveProviderResult::IncompleteObservation;
        if (!SampleIsFresh(nowMs, groupObservation.sampledAtMs))
            return EncounterObjectiveProviderResult::IncompleteObservation;

        if (!encounterObservation.group.IsValid() ||
            !encounterObservation.membership.IsValid() ||
            !encounterObservation.encounter.IsValid() ||
            !encounterObservation.epoch.IsValid() ||
            encounterObservation.group != groupObservation.group ||
            encounterObservation.membership != groupObservation.membership ||
            encounterObservation.encounter.group != groupObservation.group)
            return EncounterObjectiveProviderResult::InvalidObservation;
        if (encounterObservation.lifecycle != EncounterLifecycleState::Active)
            return EncounterObjectiveProviderResult::NoCandidates;
        if (encounterObservation.completeness != ObservationCompleteness::Complete ||
            encounterObservation.partitions.empty() ||
            encounterObservation.partitions.size() > MaxEncounterObservationPartitions ||
            encounterObservation.subjects.size() > MaxEncounterObservationSubjects ||
            encounterObservation.instanceSourcePartitions.size() >
                MaxEncounterObservationPartitions ||
            !SampleIsFresh(nowMs, encounterObservation.sampledAtMs) ||
            encounterObservation.oldestSourceAgeMs > MaxSourceAgeMs)
            return EncounterObjectiveProviderResult::IncompleteObservation;

        std::vector<MapPartitionIdentity> currentPartitions;
        for (std::size_t i = 0; i < encounterObservation.partitions.size(); ++i)
        {
            EncounterObservationPartition const& partition =
                encounterObservation.partitions[i];
            if (!partition.IsValid())
                return EncounterObjectiveProviderResult::InvalidObservation;
            if (!partition.fresh || !partition.usable ||
                partition.completeness != ObservationCompleteness::Complete ||
                !SampleIsFresh(nowMs, partition.sampledAtMs))
                return EncounterObjectiveProviderResult::IncompleteObservation;
            if (std::find(currentPartitions.begin(), currentPartitions.end(),
                          partition.identity) != currentPartitions.end())
                return EncounterObjectiveProviderResult::InvalidObservation;
            currentPartitions.push_back(partition.identity);

            bool groupPartitionFound = false;
            for (GroupRaidObservationPartition const& groupPartition :
                 groupObservation.partitions)
                if (groupPartition.partition == partition.identity &&
                    groupPartition.fresh && groupPartition.usable &&
                    groupPartition.completeness == ObservationCompleteness::Complete)
                {
                    groupPartitionFound = true;
                    break;
                }
            if (!groupPartitionFound)
                return EncounterObjectiveProviderResult::InvalidObservation;
        }

        typedef std::tuple<std::uint32_t, std::uint32_t,
            std::uint64_t, Guid> EncounterSubjectKey;
        std::set<EncounterSubjectKey> observedSubjects;
        for (EncounterSubjectObservation const& subject : encounterObservation.subjects)
        {
            if (!subject.guid || !subject.entry ||
                !IsValidEncounterSubjectKind(subject.kind) ||
                std::find(currentPartitions.begin(), currentPartitions.end(),
                          subject.sourcePartition) == currentPartitions.end())
                return EncounterObjectiveProviderResult::InvalidObservation;
            EncounterSubjectKey const key(
                subject.sourcePartition.mapId,
                subject.sourcePartition.instanceId,
                subject.sourcePartition.lifetimeGeneration, subject.guid);
            if (!observedSubjects.insert(key).second)
                return EncounterObjectiveProviderResult::InvalidObservation;
        }
        for (EncounterObservationInstanceSourcePartition const& source :
             encounterObservation.instanceSourcePartitions)
            if (!source.IsValid() ||
                std::find(currentPartitions.begin(), currentPartitions.end(),
                          source.partition) == currentPartitions.end())
                return EncounterObjectiveProviderResult::InvalidObservation;

        std::vector<std::pair<std::uint32_t, EncounterObjectiveProviderFunction>> providers;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            providers.assign(m_providers.begin(), m_providers.end());
        }

        std::vector<EncounterObjectiveCandidate> combined;
        for (auto const& registration : providers)
        {
            std::vector<EncounterObjectiveCandidate> produced;
            EncounterObjectiveProviderResult const result = registration.second(
                groupObservation, encounterObservation, nowMs, produced);
            if (result == EncounterObjectiveProviderResult::IncompleteObservation ||
                result == EncounterObjectiveProviderResult::InvalidObservation)
                return result;
            if (result == EncounterObjectiveProviderResult::NoCandidates)
            {
                if (!produced.empty())
                    return EncounterObjectiveProviderResult::InvalidObservation;
                continue;
            }
            if (result != EncounterObjectiveProviderResult::Produced ||
                produced.empty() ||
                produced.size() > MaxEncounterObjectivesPerGroup ||
                combined.size() + produced.size() > MaxEncounterObjectivesPerGroup)
                return EncounterObjectiveProviderResult::InvalidObservation;

            for (EncounterObjectiveCandidate const& objective : produced)
            {
                if (!objective.IsValid() ||
                    objective.identity.encounter != encounterObservation.encounter ||
                    objective.sourceObservationEpoch != groupObservation.epoch ||
                    objective.IsExpired(nowMs))
                    return EncounterObjectiveProviderResult::InvalidObservation;

                if (std::find(currentPartitions.begin(), currentPartitions.end(),
                              objective.subjectPartition) == currentPartitions.end())
                    return EncounterObjectiveProviderResult::InvalidObservation;
                EncounterSubjectKey const subjectKey(
                    objective.subjectPartition.mapId,
                    objective.subjectPartition.instanceId,
                    objective.subjectPartition.lifetimeGeneration,
                    objective.subjectGuid);
                bool subjectObserved = observedSubjects.count(subjectKey) != 0;
                if (!subjectObserved)
                    for (GroupRaidObservationMember const& member : groupObservation.members)
                        if (member.rosterMember.guid == objective.subjectGuid &&
                            member.partition == objective.subjectPartition &&
                            member.completeness == ObservationCompleteness::Complete &&
                            member.hasMapObservation &&
                            member.mapObservation.IsValid() &&
                            member.mapObservation.memberGuid == objective.subjectGuid)
                        {
                            subjectObserved = true;
                            break;
                        }
                if (!subjectObserved)
                    return EncounterObjectiveProviderResult::InvalidObservation;

                for (EncounterObjectiveCandidate const& existing : combined)
                    if (existing.identity == objective.identity ||
                        (existing.identity.encounter == objective.identity.encounter &&
                         existing.identity.objectiveId == objective.identity.objectiveId))
                        return EncounterObjectiveProviderResult::InvalidObservation;
                combined.push_back(objective);
            }
        }

        output.swap(combined);
        return output.empty()
            ? EncounterObjectiveProviderResult::NoCandidates
            : EncounterObjectiveProviderResult::Produced;
    }

    void ResetForTests()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_providers.clear();
    }

    static std::size_t const MaxProviders = 16u;
    static std::uint32_t const MaxSourceAgeMs = 5000u;

private:
    static bool SampleIsFresh(std::uint32_t nowMs, std::uint32_t sampledAtMs)
    {
        std::uint32_t const age = nowMs - sampledAtMs;
        return age < 0x80000000u && age <= MaxSourceAgeMs;
    }

    mutable std::mutex m_mutex;
    std::map<std::uint32_t, EncounterObjectiveProviderFunction> m_providers;
};

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
