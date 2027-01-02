#ifndef MANGOS_PARTYBOT_GROUP_RAID_SPATIAL_INTENT_PROVIDER_CATALOG_H
#define MANGOS_PARTYBOT_GROUP_RAID_SPATIAL_INTENT_PROVIDER_CATALOG_H

#include "EncounterSpatialIntentConstraintCompiler.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

namespace PartyBotEngine { namespace GroupRaid {

enum class EncounterSpatialIntentProviderResult : std::uint8_t
{
    Produced,
    NoIntent,
    IncompleteObservation,
    InvalidObservation
};

enum class EncounterSpatialIntentCatalogResult : std::uint8_t
{
    Produced,
    NoIntent,
    NotConfigured,
    IncompleteObservation,
    InvalidObservation
};

typedef EncounterSpatialIntentProviderResult
(*EncounterSpatialIntentProviderFunction)(
    GroupRaidObservation const&, EncounterObservationFrame const&,
    EncounterSpatialGeometryFrame const&,
    EncounterSpatialPositionRelationFrame const&, std::uint32_t,
    std::vector<EncounterSpatialIntent>&,
    std::vector<std::uint64_t>&);

class GroupRaidSpatialIntentProviderCatalog
{
public:
    static GroupRaidSpatialIntentProviderCatalog& Instance()
    { static GroupRaidSpatialIntentProviderCatalog catalog; return catalog; }

    bool RegisterProvider(std::uint32_t id, EncounterSpatialIntentProviderFunction fn)
    {
        if (!id || !fn) return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_providers.size() >= MaxProviders || m_providers.count(id))
            return false;
        m_providers.emplace(id, fn);
        return true;
    }

    bool UnregisterProvider(std::uint32_t id)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_providers.erase(id) != 0u;
    }

    EncounterSpatialIntentCatalogResult BuildFrame(
        GroupRaidObservation const& group,
        EncounterObservationFrame const& encounter,
        EncounterSpatialGeometryFrame const& geometry,
        EncounterSpatialPositionRelationFrame const& relations,
        std::uint32_t nowMs, EncounterSpatialIntentFrame& output) const
    {
        output = EncounterSpatialIntentFrame();
        if (!group.group.IsValid() || !group.membership.IsValid() ||
            !group.epoch.IsValid() || !encounter.group.IsValid() ||
            !encounter.membership.IsValid() || !encounter.encounter.IsValid() ||
            group.group != encounter.group || group.membership != encounter.membership ||
            encounter.encounter.group != group.group ||
            encounter.lifecycle != EncounterLifecycleState::Active)
            return EncounterSpatialIntentCatalogResult::InvalidObservation;

        output.group = group.group;
        output.membership = group.membership;
        output.encounter = encounter.encounter;
        output.groupRaidEpoch = group.epoch;
        output.encounterEpoch = encounter.epoch;
        output.geometryFrameSampledAtMs = geometry.sampledAtMs;
        output.positionRelationFrameSampledAtMs = relations.sampledAtMs;
        output.sampledAtMs = nowMs;

        std::vector<std::pair<std::uint32_t, EncounterSpatialIntentProviderFunction>> providers;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            providers.assign(m_providers.begin(), m_providers.end());
        }
        if (providers.empty())
        {
            output.coverage = EncounterSpatialIntentCoverage::NotConfigured;
            return EncounterSpatialIntentCatalogResult::NotConfigured;
        }

        std::uint32_t const maxAge = MaxEncounterSpatialFrameAgeMs;
        if (!ObservationSampleIsNotOlder(nowMs, group.sampledAtMs) ||
            !ObservationSampleIsNotOlder(nowMs, encounter.sampledAtMs) ||
            static_cast<std::uint32_t>(nowMs - group.sampledAtMs) > maxAge ||
            static_cast<std::uint32_t>(nowMs - encounter.sampledAtMs) > maxAge)
        {
            output.coverage = EncounterSpatialIntentCoverage::Partial;
            return EncounterSpatialIntentCatalogResult::IncompleteObservation;
        }

        EncounterObservationValidationResult const encounterStatus =
            ValidateEncounterObservationFrame(
                encounter, group.group, group.membership, nowMs, maxAge);
        EncounterSpatialGeometryFrameValidationResult const geometryStatus =
            ValidateEncounterSpatialGeometryFrame(
                geometry, group, encounter, nowMs, maxAge);
        bool const relationValid =
            ValidateEncounterSpatialPositionRelationFrame(
                relations, group, encounter, geometry, nowMs, maxAge);
        if (group.completeness != ObservationCompleteness::Complete ||
            encounterStatus == EncounterObservationValidationResult::AcceptedPartial ||
            geometryStatus == EncounterSpatialGeometryFrameValidationResult::AcceptedPartial ||
            geometryStatus == EncounterSpatialGeometryFrameValidationResult::AcceptedNotConfigured ||
            !relationValid ||
            relations.coverage != EncounterSpatialPositionRelationCoverage::Complete)
        {
            output.coverage = EncounterSpatialIntentCoverage::Partial;
            if (relations.coverage == EncounterSpatialPositionRelationCoverage::Partial)
                output.incompleteActorGuids = relations.incompleteActorGuids;
        }
        if (encounterStatus != EncounterObservationValidationResult::AcceptedComplete ||
            !IsAcceptedEncounterSpatialGeometryFrame(geometryStatus) ||
            !relationValid || group.members.empty() ||
            group.members.size() > MaxGroupRaidMembers ||
            !IsValidGroupRosterType(group.rosterType) ||
            group.rosterType == GroupRosterType::Unknown ||
            group.partitions.empty() ||
            group.partitions.size() > MaxGroupRaidPartitions)
            return EncounterSpatialIntentCatalogResult::InvalidObservation;

        std::vector<EncounterSpatialIntent> combined;
        bool providerPartial = false;
        for (auto const& provider : providers)
        {
            std::vector<EncounterSpatialIntent> rows;
            std::vector<std::uint64_t> incompleteActors;
            EncounterSpatialIntentProviderResult const status =
                provider.second(group, encounter, geometry, relations,
                                nowMs, rows, incompleteActors);
            if (status == EncounterSpatialIntentProviderResult::InvalidObservation)
                return EncounterSpatialIntentCatalogResult::InvalidObservation;
            if (status == EncounterSpatialIntentProviderResult::NoIntent)
            {
                if (!rows.empty() || !incompleteActors.empty())
                    return EncounterSpatialIntentCatalogResult::InvalidObservation;
                continue;
            }
            if (status == EncounterSpatialIntentProviderResult::Produced)
            {
                if (rows.empty() || !incompleteActors.empty())
                    return EncounterSpatialIntentCatalogResult::InvalidObservation;
            }
            else if (status == EncounterSpatialIntentProviderResult::IncompleteObservation)
            {
                providerPartial = true;
            }
            else
                return EncounterSpatialIntentCatalogResult::InvalidObservation;

            if (rows.size() > MaxEncounterSpatialIntentsPerGroup ||
                combined.size() + rows.size() > MaxEncounterSpatialIntentsPerGroup ||
                incompleteActors.size() > MaxGroupRaidMembers)
                return EncounterSpatialIntentCatalogResult::InvalidObservation;
            combined.insert(combined.end(), rows.begin(), rows.end());
            for (std::uint64_t actor : incompleteActors)
                if (!AddSpatialIntentIncompleteActor(output.incompleteActorGuids, actor))
                    return EncounterSpatialIntentCatalogResult::InvalidObservation;
        }

        if (providerPartial && output.incompleteActorGuids.empty())
            output.coverage = EncounterSpatialIntentCoverage::Partial;
        else if (providerPartial)
            output.coverage = EncounterSpatialIntentCoverage::Partial;
        if (output.coverage != EncounterSpatialIntentCoverage::Partial)
            output.coverage = EncounterSpatialIntentCoverage::Complete;

        std::sort(output.incompleteActorGuids.begin(),
                  output.incompleteActorGuids.end());
        std::sort(combined.begin(), combined.end(),
            [](EncounterSpatialIntent const& a, EncounterSpatialIntent const& b)
            {
                if (a.actorGuid != b.actorGuid) return a.actorGuid < b.actorGuid;
                if (a.sourcePartition.mapId != b.sourcePartition.mapId)
                    return a.sourcePartition.mapId < b.sourcePartition.mapId;
                if (a.sourcePartition.instanceId != b.sourcePartition.instanceId)
                    return a.sourcePartition.instanceId < b.sourcePartition.instanceId;
                if (a.sourcePartition.lifetimeGeneration !=
                    b.sourcePartition.lifetimeGeneration)
                    return a.sourcePartition.lifetimeGeneration <
                        b.sourcePartition.lifetimeGeneration;
                if (a.geometryId != b.geometryId)
                    return a.geometryId < b.geometryId;
                if (a.geometryGeneration != b.geometryGeneration)
                    return a.geometryGeneration < b.geometryGeneration;
                if (a.intentId != b.intentId) return a.intentId < b.intentId;
                return a.generation < b.generation;
            });
        output.intents.swap(combined);

        EncounterSpatialIntentValidationResult const validation =
            ValidateEncounterSpatialIntentFrame(
                output, group, encounter, geometry, relations, nowMs);
        if (!IsAcceptedEncounterSpatialIntentValidation(validation))
        {
            output = EncounterSpatialIntentFrame();
            return EncounterSpatialIntentCatalogResult::InvalidObservation;
        }
        if (validation == EncounterSpatialIntentValidationResult::AcceptedPartial)
            return EncounterSpatialIntentCatalogResult::IncompleteObservation;
        return output.intents.empty()
            ? EncounterSpatialIntentCatalogResult::NoIntent
            : EncounterSpatialIntentCatalogResult::Produced;
    }

    void ResetForTests()
    { std::lock_guard<std::mutex> lock(m_mutex); m_providers.clear(); }

    static std::size_t const MaxProviders = 16u;

private:
    mutable std::mutex m_mutex;
    std::map<std::uint32_t, EncounterSpatialIntentProviderFunction> m_providers;
};

} } // namespace PartyBotEngine::GroupRaid
#endif
