#ifndef MANGOS_PARTYBOT_GROUP_RAID_SPATIAL_GEOMETRY_PROVIDER_CATALOG_H
#define MANGOS_PARTYBOT_GROUP_RAID_SPATIAL_GEOMETRY_PROVIDER_CATALOG_H
#include "EncounterSpatialGeometryFrameContract.h"
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

namespace PartyBotEngine { namespace GroupRaid {

enum class EncounterSpatialGeometryProviderResult : std::uint8_t
{ Produced, NoGeometry, IncompleteObservation, InvalidObservation };
enum class EncounterSpatialGeometryCatalogResult : std::uint8_t
{ Produced, NoGeometry, NotConfigured, IncompleteObservation, InvalidObservation };

typedef EncounterSpatialGeometryProviderResult
(*EncounterSpatialGeometryProviderFunction)(
    GroupRaidObservation const&, EncounterObservationFrame const&, std::uint32_t,
    std::vector<EncounterSpatialGeometry>&);

class GroupRaidSpatialGeometryProviderCatalog
{
public:
    static GroupRaidSpatialGeometryProviderCatalog& Instance()
    { static GroupRaidSpatialGeometryProviderCatalog catalog; return catalog; }

    bool RegisterProvider(std::uint32_t id, EncounterSpatialGeometryProviderFunction fn)
    {
        if (!id || !fn) return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_providers.size() >= MaxProviders || m_providers.count(id)) return false;
        m_providers.emplace(id, fn);
        return true;
    }
    bool UnregisterProvider(std::uint32_t id)
    { std::lock_guard<std::mutex> lock(m_mutex); return m_providers.erase(id) != 0u; }

    EncounterSpatialGeometryCatalogResult BuildFrame(
        GroupRaidObservation const& group,
        EncounterObservationFrame const& encounter,
        std::uint32_t nowMs,
        EncounterSpatialGeometryFrame& output) const
    {
        output = EncounterSpatialGeometryFrame();
        if (!group.group.IsValid() || !group.membership.IsValid() ||
            !group.epoch.IsValid() || !encounter.group.IsValid() ||
            !encounter.membership.IsValid() || !encounter.encounter.IsValid() ||
            group.group != encounter.group || group.membership != encounter.membership ||
            encounter.encounter.group != group.group ||
            encounter.lifecycle != EncounterLifecycleState::Active)
            return EncounterSpatialGeometryCatalogResult::InvalidObservation;

        output.group = group.group;
        output.membership = group.membership;
        output.encounter = encounter.encounter;
        output.groupRaidEpoch = group.epoch;
        output.encounterEpoch = encounter.epoch;
        output.sampledAtMs = nowMs;

        const std::uint32_t maxAge = MaxEncounterSpatialFrameAgeMs;
        if (!ObservationSampleIsNotOlder(nowMs, group.sampledAtMs) ||
            !ObservationSampleIsNotOlder(nowMs, encounter.sampledAtMs) ||
            static_cast<std::uint32_t>(nowMs - group.sampledAtMs) > maxAge ||
            static_cast<std::uint32_t>(nowMs - encounter.sampledAtMs) > maxAge)
        {
            output.coverage = EncounterSpatialGeometryFrameCoverage::Partial;
            return EncounterSpatialGeometryCatalogResult::IncompleteObservation;
        }

        EncounterObservationValidationResult const encounterStatus =
            ValidateEncounterObservationFrame(
                encounter, group.group, group.membership, nowMs, maxAge);
        if (group.completeness != ObservationCompleteness::Complete ||
            encounterStatus == EncounterObservationValidationResult::AcceptedPartial)
        {
            output.coverage = EncounterSpatialGeometryFrameCoverage::Partial;
            return EncounterSpatialGeometryCatalogResult::IncompleteObservation;
        }
        if (encounterStatus != EncounterObservationValidationResult::AcceptedComplete ||
            group.members.empty() || group.members.size() > MaxGroupRaidMembers ||
            !IsValidGroupRosterType(group.rosterType) ||
            group.rosterType == GroupRosterType::Unknown ||
            group.partitions.empty() || group.partitions.size() > MaxGroupRaidPartitions)
            return EncounterSpatialGeometryCatalogResult::InvalidObservation;

        std::vector<std::pair<std::uint32_t, EncounterSpatialGeometryProviderFunction>> providers;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            providers.assign(m_providers.begin(), m_providers.end());
        }
        if (providers.empty())
        {
            output.coverage = EncounterSpatialGeometryFrameCoverage::NotConfigured;
            return EncounterSpatialGeometryCatalogResult::NotConfigured;
        }

        std::vector<EncounterSpatialGeometry> combined;
        for (auto const& provider : providers)
        {
            std::vector<EncounterSpatialGeometry> rows;
            EncounterSpatialGeometryProviderResult const status =
                provider.second(group, encounter, nowMs, rows);
            if (status == EncounterSpatialGeometryProviderResult::IncompleteObservation)
            {
                output.coverage = EncounterSpatialGeometryFrameCoverage::Partial;
                return EncounterSpatialGeometryCatalogResult::IncompleteObservation;
            }
            if (status == EncounterSpatialGeometryProviderResult::InvalidObservation)
                return EncounterSpatialGeometryCatalogResult::InvalidObservation;
            if (status == EncounterSpatialGeometryProviderResult::NoGeometry)
            {
                if (!rows.empty()) return EncounterSpatialGeometryCatalogResult::InvalidObservation;
                continue;
            }
            if (status != EncounterSpatialGeometryProviderResult::Produced ||
                rows.empty() || rows.size() > MaxEncounterSpatialGeometries ||
                combined.size() + rows.size() > MaxEncounterSpatialGeometries)
                return EncounterSpatialGeometryCatalogResult::InvalidObservation;
            combined.insert(combined.end(), rows.begin(), rows.end());
        }

        output.coverage = EncounterSpatialGeometryFrameCoverage::Complete;
        output.geometries.swap(combined);
        if (!IsAcceptedEncounterSpatialGeometryFrame(
                ValidateEncounterSpatialGeometryFrame(output, group, encounter, nowMs)))
        {
            output = EncounterSpatialGeometryFrame();
            return EncounterSpatialGeometryCatalogResult::InvalidObservation;
        }
        return output.geometries.empty()
            ? EncounterSpatialGeometryCatalogResult::NoGeometry
            : EncounterSpatialGeometryCatalogResult::Produced;
    }

    void ResetForTests()
    { std::lock_guard<std::mutex> lock(m_mutex); m_providers.clear(); }
    static std::size_t const MaxProviders = 16u;

private:
    mutable std::mutex m_mutex;
    std::map<std::uint32_t, EncounterSpatialGeometryProviderFunction> m_providers;
};

} } // namespace PartyBotEngine::GroupRaid
#endif
