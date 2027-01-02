#ifndef MANGOS_INSTANCE_ENCOUNTER_OBSERVATION_H
#define MANGOS_INSTANCE_ENCOUNTER_OBSERVATION_H

#include <cstddef>
#include <cstdint>
#include <vector>

// Detached, script-owned encounter source values. This header is deliberately
// independent of PartyBotEngine and of live Core object types.
// Providers must keep each curated roster small and stable.
static std::size_t const MaxInstanceEncounterSourceRows = 64;
enum class InstanceEncounterSourceState : std::uint8_t
{
    Unknown,
    NotStarted,
    InProgress,
    Failed,
    Completed,
    Special
};

inline bool IsValidInstanceEncounterSourceState(
    InstanceEncounterSourceState state)
{
    return state == InstanceEncounterSourceState::Unknown ||
        state == InstanceEncounterSourceState::NotStarted ||
        state == InstanceEncounterSourceState::InProgress ||
        state == InstanceEncounterSourceState::Failed ||
        state == InstanceEncounterSourceState::Completed ||
        state == InstanceEncounterSourceState::Special;
}

enum class InstanceEncounterSourceCompleteness : std::uint8_t
{
    Unknown,
    Partial,
    Complete
};

inline bool IsValidInstanceEncounterSourceCompleteness(
    InstanceEncounterSourceCompleteness completeness)
{
    return completeness == InstanceEncounterSourceCompleteness::Unknown ||
        completeness == InstanceEncounterSourceCompleteness::Partial ||
        completeness == InstanceEncounterSourceCompleteness::Complete;
}

struct InstanceEncounterSourceObservation
{
    std::uint32_t sourceId = 0;
    InstanceEncounterSourceState state = InstanceEncounterSourceState::Unknown;
    // Optional positive identity join to a Creature entry in the same Map.
    // Zero means that this source has no audited Creature-entry mapping.
    std::uint32_t subjectEntry = 0;
    // Optional positive phase marker; both values require an audited subject entry.
    std::uint32_t phaseEvidenceAuraSpellId = 0;
    std::uint32_t positivePhaseId = 0;
    // Optional provider-defined set whose completed members form a progress fact.
    // Zero means this source is not a member of a progress group.
    std::uint32_t progressGroupId = 0;
    std::uint32_t progressObserverGroupId = 0;
    std::uint32_t progressObserverAuraSpellId = 0;

    bool IsValid() const
    {
        bool const hasPhaseEvidence = phaseEvidenceAuraSpellId != 0 ||
            positivePhaseId != 0;
        bool const hasProgressObserver = progressObserverGroupId != 0 ||
            progressObserverAuraSpellId != 0;
        return sourceId != 0 && IsValidInstanceEncounterSourceState(state) &&
            (!hasPhaseEvidence || (subjectEntry != 0 &&
                phaseEvidenceAuraSpellId != 0 && positivePhaseId != 0)) &&
            (!hasProgressObserver || (subjectEntry != 0 &&
                progressObserverGroupId != 0 &&
                progressObserverAuraSpellId != 0));
    }
};

struct InstanceEncounterSourceSnapshot
{
    // Stable provider namespace and schema version. sourceId is interpreted
    // only within this pair; IDs must not be repurposed after publication.
    std::uint32_t sourceSetId = 0;
    std::uint32_t schemaVersion = 0;
    InstanceEncounterSourceCompleteness completeness =
        InstanceEncounterSourceCompleteness::Unknown;
    std::vector<InstanceEncounterSourceObservation> sources;

    bool IsValid() const
    {
        if (!IsValidInstanceEncounterSourceCompleteness(completeness))
            return false;

        if (completeness == InstanceEncounterSourceCompleteness::Unknown)
            return sourceSetId == 0 && schemaVersion == 0 && sources.empty();

        if (sourceSetId == 0 || schemaVersion == 0 || sources.empty() ||
            sources.size() > MaxInstanceEncounterSourceRows)
            return false;

        for (std::size_t i = 0; i < sources.size(); ++i)
        {
            if (!sources[i].IsValid())
                return false;
            for (std::size_t j = 0; j < i; ++j)
                if (sources[j].sourceId == sources[i].sourceId)
                    return false;
        }
        for (InstanceEncounterSourceObservation const& observer : sources)
        {
            if (observer.progressObserverGroupId == 0)
                continue;
            bool hasGroup = false;
            std::size_t observerCount = 0;
            for (InstanceEncounterSourceObservation const& candidate : sources)
            {
                if (candidate.progressGroupId == observer.progressObserverGroupId)
                    hasGroup = true;
                if (candidate.progressObserverGroupId == observer.progressObserverGroupId)
                    ++observerCount;
            }
            if (!hasGroup || observerCount != 1)
                return false;
        }
        return true;
    }
};

#endif
