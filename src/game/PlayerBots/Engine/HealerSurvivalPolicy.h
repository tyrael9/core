#ifndef MANGOS_PARTYBOT_HEALER_SURVIVAL_POLICY_H
#define MANGOS_PARTYBOT_HEALER_SURVIVAL_POLICY_H

#include "HealerPolicy.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine
{
enum class HealerSurvivalPriorityTier : std::uint8_t
{
    Emergency = 0,
    TankSafety = 1,
    PartyStability = 2
};

// Thresholds are supplied by the caller. The shared policy intentionally
// does not invent a universal "critical" or "safe tank" percentage.
struct HealerSurvivalPolicyConfig
{
    std::uint32_t emergencyHealthFloorBasisPoints = 0;
    std::uint32_t tankSafetyFloorBasisPoints = 0;
    std::uint32_t emergencyLeadTimeMs = 0;

    bool IsValid() const
    {
        return emergencyHealthFloorBasisPoints <= 10000u &&
            tankSafetyFloorBasisPoints <= 10000u;
    }
};

// All health values are conservative, value-only assessments for one
// candidate. A caller must not set timeToDeathKnown or
// arrivalForecastComplete unless the corresponding forecast is complete.
struct HealerSurvivalCandidate
{
    Guid targetGuid = 0;
    std::uint32_t maxHealth = 0;
    // Current health plus only supported incoming heal/absorb credit.
    std::uint32_t effectiveHealth = 0;
    std::uint32_t uncoveredMissingHealth = 0;
    // Lower-bound health immediately before this candidate's heal effects land,
    // after other supported incoming heals/absorbs and projected damage.
    std::uint32_t projectedHealthAtHealArrival = 0;
    std::uint32_t healArrivalMs = 0;
    bool healArrivalKnown = false;
    std::uint32_t timeToDeathMs = 0;
    bool arrivalForecastComplete = false;
    bool timeToDeathKnown = false;
    bool isTank = false;
    bool isMainTank = false;

    bool IsValid() const
    {
        return targetGuid && maxHealth && effectiveHealth < maxHealth &&
            uncoveredMissingHealth &&
            static_cast<std::uint64_t>(effectiveHealth) +
                uncoveredMissingHealth <= maxHealth &&
            (!arrivalForecastComplete ||
             (healArrivalKnown && projectedHealthAtHealArrival <= maxHealth)) &&
            (!isMainTank || isTank);
    }
};

inline std::uint32_t GetHealerSurvivalHealthBasisPoints(
    HealerSurvivalCandidate const& candidate)
{
    std::uint32_t health = candidate.effectiveHealth;
    if (candidate.arrivalForecastComplete)
        health = std::min(health, candidate.projectedHealthAtHealArrival);
    return static_cast<std::uint32_t>(
        static_cast<std::uint64_t>(health) * 10000u /
        candidate.maxHealth);
}

inline HealerSurvivalPriorityTier GetHealerSurvivalPriorityTier(
    HealerSurvivalCandidate const& candidate,
    HealerSurvivalPolicyConfig const& config)
{
    std::uint32_t const riskHealthBasisPoints =
        GetHealerSurvivalHealthBasisPoints(candidate);
    bool const criticalHealth =
        config.emergencyHealthFloorBasisPoints &&
        riskHealthBasisPoints <= config.emergencyHealthFloorBasisPoints;
    std::uint64_t const rescueDeadline =
        static_cast<std::uint64_t>(candidate.healArrivalMs) +
        config.emergencyLeadTimeMs;
    bool const willDieBeforeSafeLanding =
        candidate.healArrivalKnown && candidate.timeToDeathKnown &&
        static_cast<std::uint64_t>(candidate.timeToDeathMs) <= rescueDeadline;

    if (criticalHealth || willDieBeforeSafeLanding)
        return HealerSurvivalPriorityTier::Emergency;

    if (candidate.isTank && config.tankSafetyFloorBasisPoints &&
        riskHealthBasisPoints <= config.tankSafetyFloorBasisPoints)
        return HealerSurvivalPriorityTier::TankSafety;

    return HealerSurvivalPriorityTier::PartyStability;
}

inline bool PreferHealerSurvivalCandidate(
    HealerSurvivalCandidate const& candidate,
    HealerSurvivalPriorityTier candidateTier,
    HealerSurvivalCandidate const& current,
    HealerSurvivalPriorityTier currentTier)
{
    if (candidateTier != currentTier)
        return static_cast<std::uint8_t>(candidateTier) <
            static_cast<std::uint8_t>(currentTier);

    // Within one tier, a known shorter time-to-death is strongest. Unknown
    // is never treated as zero or infinity.
    if (candidate.timeToDeathKnown != current.timeToDeathKnown)
        return candidate.timeToDeathKnown;
    if (candidate.timeToDeathKnown &&
        candidate.timeToDeathMs != current.timeToDeathMs)
        return candidate.timeToDeathMs < current.timeToDeathMs;

    std::uint32_t const candidateRisk =
        GetHealerSurvivalHealthBasisPoints(candidate);
    std::uint32_t const currentRisk =
        GetHealerSurvivalHealthBasisPoints(current);
    if (candidateRisk != currentRisk)
        return candidateRisk < currentRisk;

    if (candidate.isMainTank != current.isMainTank)
        return candidate.isMainTank;
    if (candidate.isTank != current.isTank)
        return candidate.isTank;
    if (candidate.uncoveredMissingHealth != current.uncoveredMissingHealth)
        return candidate.uncoveredMissingHealth >
            current.uncoveredMissingHealth;
    return candidate.targetGuid < current.targetGuid;
}

// Pure, deterministic target ranking. It consumes an explicit assessment
// produced upstream; it does not infer hostile damage, estimate time-to-death,
// select a spell, bypass threat admission or authorize a Core cast.
inline bool SelectHealerTargetSurvivalFirst(
    std::vector<HealerSurvivalCandidate> const& candidates,
    HealerSurvivalPolicyConfig const& config,
    HealerTargetSelection& selection,
    HealerSurvivalPriorityTier* selectedTier = nullptr)
{
    selection = HealerTargetSelection();
    if (selectedTier)
        *selectedTier = HealerSurvivalPriorityTier::PartyStability;
    if (!config.IsValid() || candidates.empty())
        return false;

    for (std::size_t i = 0; i < candidates.size(); ++i)
    {
        if (!candidates[i].IsValid())
            return false;
        for (std::size_t j = i + 1; j < candidates.size(); ++j)
            if (candidates[i].targetGuid == candidates[j].targetGuid)
                return false;
    }

    HealerSurvivalCandidate const* best = nullptr;
    HealerSurvivalPriorityTier bestTier =
        HealerSurvivalPriorityTier::PartyStability;
    for (HealerSurvivalCandidate const& candidate : candidates)
    {
        HealerSurvivalPriorityTier const tier =
            GetHealerSurvivalPriorityTier(candidate, config);
        if (!best || PreferHealerSurvivalCandidate(
                candidate, tier, *best, bestTier))
        {
            best = &candidate;
            bestTier = tier;
        }
    }

    if (!best)
        return false;

    selection.targetGuid = best->targetGuid;
    selection.missingHealth = best->uncoveredMissingHealth;
    selection.deficitBasisPoints = static_cast<std::uint32_t>(
        static_cast<std::uint64_t>(best->uncoveredMissingHealth) *
        10000u / best->maxHealth);
    if (selectedTier)
        *selectedTier = bestTier;
    return selection.IsValid();
}
} // namespace PartyBotEngine

#endif
