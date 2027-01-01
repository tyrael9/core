#ifndef MANGOS_PARTYBOT_ENCOUNTER_OBSERVATION_TYPES_H
#define MANGOS_PARTYBOT_ENCOUNTER_OBSERVATION_TYPES_H

#include "GroupRaidSourceObservationTypes.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

static std::size_t const MaxEncounterObservationPartitions = 40;
static std::size_t const MaxEncounterObservationSubjects = 512;
static std::size_t const MaxEncounterObservationAurasPerSubject = 128;

enum class EncounterFactState : std::uint8_t
{
    Unknown,
    False,
    True
};

inline bool IsValidEncounterFactState(EncounterFactState state)
{
    return state == EncounterFactState::Unknown ||
        state == EncounterFactState::False ||
        state == EncounterFactState::True;
}

enum class EncounterGuidFactState : std::uint8_t
{
    Unknown,
    None,
    Present
};

struct EncounterGuidFact
{
    EncounterGuidFactState state = EncounterGuidFactState::Unknown;
    Guid value = 0;

    bool IsValid() const
    {
        if (state == EncounterGuidFactState::Present)
            return value != 0;
        return (state == EncounterGuidFactState::Unknown ||
                state == EncounterGuidFactState::None) && value == 0;
    }
};

enum class EncounterLifecycleState : std::uint8_t
{
    Unknown,
    Inactive,
    Active,
    Ended
};

inline bool IsValidEncounterLifecycleState(EncounterLifecycleState state)
{
    return state == EncounterLifecycleState::Unknown ||
        state == EncounterLifecycleState::Inactive ||
        state == EncounterLifecycleState::Active ||
        state == EncounterLifecycleState::Ended;
}

enum class EncounterSubjectKind : std::uint8_t
{
    Unknown,
    Creature,
    GameObject
};

inline bool IsValidEncounterSubjectKind(EncounterSubjectKind kind)
{
    return kind == EncounterSubjectKind::Creature ||
        kind == EncounterSubjectKind::GameObject;
}

enum EncounterSubjectField : std::uint32_t
{
    EncounterSubjectHasPosition = 1u << 0,
    EncounterSubjectHasHealth = 1u << 1,
    EncounterSubjectHasVictim = 1u << 2,
    EncounterSubjectHasCast = 1u << 3,
    EncounterSubjectHasAuras = 1u << 4,
    EncounterSubjectHasInteraction = 1u << 5
};

static std::uint32_t const EncounterSubjectKnownFields =
    EncounterSubjectHasPosition | EncounterSubjectHasHealth |
    EncounterSubjectHasVictim | EncounterSubjectHasCast |
    EncounterSubjectHasAuras | EncounterSubjectHasInteraction;

struct EncounterPositionObservation
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float orientation = 0.0f;
};

struct EncounterAuraObservation
{
    std::uint32_t spellId = 0;
    Guid casterGuid = 0; // Zero means the source did not expose caster identity.
    Guid targetGuid = 0;
    std::uint8_t stackCount = 0;
    bool stackCountKnown = false;
    std::uint32_t remainingMs = 0;
    bool remainingTimeKnown = false;

    bool IsValidFor(Guid expectedTarget) const
    {
        return spellId != 0 && targetGuid != 0 &&
            targetGuid == expectedTarget &&
            (!stackCountKnown || stackCount != 0);
    }
};

struct EncounterCastObservation
{
    std::uint32_t spellId = 0;
    Guid targetGuid = 0;
    std::uint32_t startedAtMs = 0;
    std::uint32_t durationMs = 0;
    bool channeling = false;

    bool IsValid() const { return spellId != 0; }
    bool IsEmpty() const
    {
        return spellId == 0 && targetGuid == 0 && startedAtMs == 0 &&
            durationMs == 0 && !channeling;
    }
};

struct EncounterObservationPartition
{
    MapPartitionIdentity identity;
    std::uint32_t sampledAtMs = 0;
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;

    bool IsValid() const
    {
        return identity.IsValid() &&
            IsValidObservationCompleteness(completeness);
    }
};

struct EncounterSubjectObservation
{
    Guid guid = 0;
    std::uint32_t entry = 0;
    EncounterSubjectKind kind = EncounterSubjectKind::Unknown;
    MapPartitionIdentity sourcePartition;
    std::uint32_t validFields = 0;

    EncounterFactState alive = EncounterFactState::Unknown;
    std::uint32_t health = 0;
    std::uint32_t maxHealth = 0;
    EncounterGuidFact victim;

    EncounterPositionObservation position;
    EncounterFactState hasCast = EncounterFactState::Unknown;
    EncounterCastObservation cast;
    std::vector<EncounterAuraObservation> auras;
    EncounterFactState interactionAvailable = EncounterFactState::Unknown;
};

struct EncounterObservationFrame
{
    GroupIdentity group;
    MembershipGeneration membership;
    EncounterIdentity encounter;
    ObservationEpoch epoch;
    std::uint32_t sampledAtMs = 0;
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;
    EncounterLifecycleState lifecycle = EncounterLifecycleState::Unknown;
    bool phaseKnown = false;
    std::uint32_t phaseId = 0;

    // A Group-wide frame may combine values captured on multiple Map threads.
    // Every subject points back to the exact Map lifetime that sampled it.
    std::vector<EncounterObservationPartition> partitions;
    std::vector<EncounterSubjectObservation> subjects;
};

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
