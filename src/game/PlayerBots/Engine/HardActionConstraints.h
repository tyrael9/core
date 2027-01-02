#ifndef MANGOS_PARTYBOT_HARD_ACTION_CONSTRAINTS_H
#define MANGOS_PARTYBOT_HARD_ACTION_CONSTRAINTS_H

#include "DecisionTypes.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine
{
// NotConfigured is distinct from Complete-empty: the former means no
// constraint provider is wired; the latter is an authoritative no-constraint
// sample. Partial coverage fails closed for each candidate in its incomplete
// ActionChannel scope; a zero mask preserves the conservative all-channel rule.
enum class HardActionConstraintCoverage : std::uint8_t
{
    NotConfigured = 0,
    Complete,
    Partial
};

enum class HardActionConstraintKind : std::uint8_t
{
    StayWithinRadius2D = 0,
    NoThreatIncreaseAgainst,
    NoMovement,
    NoAutoAttackAgainst,
    // Explicitly avoid a bounded circular region; appended to preserve ordinals.
    StayOutsideRadius2D
};
static_assert(static_cast<std::uint8_t>(HardActionConstraintKind::NoThreatIncreaseAgainst) == 1u,
              "existing hard-action constraint kinds must retain their ordinals");

static std::size_t const MaxHardActionConstraints = 128u;
static std::size_t const MaxIncompleteConstraintActors = 40u;
static std::uint32_t const MaxHardActionConstraintLifetimeMs = 60000u;
static float const MaxHardActionConstraintRadiusYards = 100.0f;

struct HardActionConstraint
{
    Guid actorGuid = 0;
    // Used by NoThreatIncreaseAgainst to identify the exact hostile whose
    // threat owner must not gain threat. Zero for spatial constraints.
    Guid referenceGuid = 0;
    std::uint64_t encounterId = 0;
    std::uint32_t observedAtMs = 0;
    std::uint32_t lifetimeMs = 0;
    HardActionConstraintKind kind = HardActionConstraintKind::StayWithinRadius2D;
    float anchorX = 0.0f;
    float anchorY = 0.0f;
    float radiusYards = 0.0f;

    bool IsValid() const
    {
        if (!actorGuid || !encounterId || !lifetimeMs ||
            lifetimeMs > MaxHardActionConstraintLifetimeMs)
            return false;

        switch (kind)
        {
            case HardActionConstraintKind::StayWithinRadius2D:
                return !referenceGuid &&
                    std::isfinite(anchorX) && std::isfinite(anchorY) &&
                    std::isfinite(radiusYards) && radiusYards >= 0.0f &&
                    radiusYards <= MaxHardActionConstraintRadiusYards;
            case HardActionConstraintKind::StayOutsideRadius2D:
                return !referenceGuid &&
                    std::isfinite(anchorX) && std::isfinite(anchorY) &&
                    std::isfinite(radiusYards) && radiusYards >= 0.0f &&
                    radiusYards <= MaxHardActionConstraintRadiusYards;
            case HardActionConstraintKind::NoThreatIncreaseAgainst:
                return referenceGuid && anchorX == 0.0f &&
                    anchorY == 0.0f && radiusYards == 0.0f;
            case HardActionConstraintKind::NoMovement:
                return !referenceGuid && anchorX == 0.0f &&
                    anchorY == 0.0f && radiusYards == 0.0f;
            case HardActionConstraintKind::NoAutoAttackAgainst:
                return referenceGuid && anchorX == 0.0f &&
                    anchorY == 0.0f && radiusYards == 0.0f;
        }
        return false;
    }

    bool IsExpired(std::uint32_t nowMs) const
    {
        // Unsigned subtraction is wrap-safe for the bounded 60-second lease.
        return static_cast<std::uint32_t>(nowMs - observedAtMs) >= lifetimeMs;
    }
};

struct HardActionConstraintSet
{
    std::uint32_t snapshotEpoch = 0;
    HardActionConstraintCoverage coverage =
        HardActionConstraintCoverage::NotConfigured;
    std::vector<HardActionConstraint> constraints;
    // Partial coverage may be isolated to known affected actors. An empty list
    // with Partial means the provider could not identify the incomplete scope.
    std::vector<Guid> incompleteActorGuids;
    // Zero means every ActionChannel is incomplete. A nonzero mask scopes
    // uncertainty to only those channels; spatial evidence uses Movement only.
    std::uint32_t incompleteActionChannels = 0;

    bool IsValidForSnapshot(std::uint32_t expectedSnapshotEpoch) const
    {
        if (constraints.size() > MaxHardActionConstraints)
            return false;

        std::uint32_t const knownChannelMask =
            (1u << (static_cast<std::uint8_t>(ActionChannel::Utility) + 1u)) - 1u;
        if (incompleteActionChannels & ~knownChannelMask)
            return false;

        if (coverage == HardActionConstraintCoverage::NotConfigured)
            return snapshotEpoch == 0 && constraints.empty() &&
                incompleteActorGuids.empty() && incompleteActionChannels == 0;

        if ((coverage != HardActionConstraintCoverage::Complete &&
             coverage != HardActionConstraintCoverage::Partial) ||
            !snapshotEpoch || snapshotEpoch != expectedSnapshotEpoch ||
            incompleteActorGuids.size() > MaxIncompleteConstraintActors ||
            (coverage == HardActionConstraintCoverage::Complete &&
             (!incompleteActorGuids.empty() || incompleteActionChannels != 0)))
            return false;

        for (std::size_t i = 0; i < incompleteActorGuids.size(); ++i)
        {
            if (!incompleteActorGuids[i])
                return false;
            for (std::size_t j = 0; j < i; ++j)
                if (incompleteActorGuids[j] == incompleteActorGuids[i])
                    return false;
        }

        for (std::size_t i = 0; i < constraints.size(); ++i)
        {
            if (!constraints[i].IsValid())
                return false;
            for (std::size_t j = 0; j < i; ++j)
            {
                HardActionConstraint const& left = constraints[j];
                HardActionConstraint const& right = constraints[i];
                bool const sameIdentity =
                    left.actorGuid == right.actorGuid &&
                    left.encounterId == right.encounterId &&
                    left.kind == right.kind &&
                    left.referenceGuid == right.referenceGuid;
                bool const spatial =
                    left.kind == HardActionConstraintKind::StayWithinRadius2D ||
                    left.kind == HardActionConstraintKind::StayOutsideRadius2D;
                if (sameIdentity &&
                    (!spatial ||
                     (left.anchorX == right.anchorX &&
                      left.anchorY == right.anchorY &&
                      left.radiusYards == right.radiusYards)))
                    return false;
            }
        }
        return true;
    }
};

enum class HardActionConstraintResult : std::uint8_t
{
    Allowed = 0,
    InvalidSet,
    IncompleteCoverage,
    EncounterUnknown,
    MovementDestinationUnknown,
    MovementOutsideAllowedRadius,
    ThreatEstimateUnknown,
    ThreatIncreaseAgainstProtectedHostile,
    MovementForbidden,
    AutoAttackForbidden,
    MovementInsideForbiddenRadius
};

inline char const* HardActionConstraintResultReason(
    HardActionConstraintResult result)
{
    switch (result)
    {
        case HardActionConstraintResult::Allowed:
            return "none";
        case HardActionConstraintResult::InvalidSet:
            return "hard_constraint_set_invalid_or_stale";
        case HardActionConstraintResult::IncompleteCoverage:
            return "hard_constraint_source_partial";
        case HardActionConstraintResult::EncounterUnknown:
            return "hard_constraint_encounter_unknown";
        case HardActionConstraintResult::MovementDestinationUnknown:
            return "hard_constraint_movement_destination_unknown";
        case HardActionConstraintResult::MovementOutsideAllowedRadius:
            return "hard_constraint_movement_outside_allowed_radius";
        case HardActionConstraintResult::ThreatEstimateUnknown:
            return "hard_constraint_threat_estimate_unknown";
        case HardActionConstraintResult::ThreatIncreaseAgainstProtectedHostile:
            return "hard_constraint_threat_increase_against_protected_hostile";
        case HardActionConstraintResult::MovementForbidden:
            return "hard_constraint_movement_forbidden";
        case HardActionConstraintResult::AutoAttackForbidden:
            return "hard_constraint_auto_attack_forbidden";
        case HardActionConstraintResult::MovementInsideForbiddenRadius:
            return "hard_constraint_movement_inside_forbidden_radius";
    }
    return "hard_constraint_result_invalid";
}

// Evaluated both during candidate scoring and immediately before dispatch.
// Unknown movement destinations and unknown threat estimates fail closed only
// when the matching constraint is active for this actor/encounter.
inline HardActionConstraintResult EvaluateHardActionConstraints(
    HardActionConstraintSet const& set,
    std::uint32_t snapshotEpoch,
    std::uint64_t encounterId,
    Guid actorGuid,
    ActionCandidate const& candidate,
    ThreatImpactEstimate const& threatImpact,
    std::uint32_t nowMs)
{
    if (!set.IsValidForSnapshot(snapshotEpoch))
        return HardActionConstraintResult::InvalidSet;

    if (set.coverage == HardActionConstraintCoverage::NotConfigured)
        return HardActionConstraintResult::Allowed;

    // A typed movement cancellation is a non-progressing safety action:
    // it can only retire an existing Engine-owned generator. It is safe to
    // execute even when observation coverage is Partial; every other action
    // retains the ordinary fail-closed rule.
    bool movementCancellation = false;
    if (candidate.channel == ActionChannel::Movement &&
        HasActionCapability(candidate.capabilities,
                            ActionCapabilityMovementCancellation))
    {
        for (HardActionConstraint const& constraint : set.constraints)
        {
            if (constraint.actorGuid != actorGuid ||
                constraint.encounterId != encounterId ||
                constraint.IsExpired(nowMs))
                continue;
            if (constraint.kind == HardActionConstraintKind::NoMovement ||
                constraint.kind == HardActionConstraintKind::StayWithinRadius2D ||
                constraint.kind == HardActionConstraintKind::StayOutsideRadius2D)
            {
                movementCancellation = true;
                break;
            }
        }
    }

    if (set.coverage == HardActionConstraintCoverage::Partial)
    {
        std::uint8_t const channelValue =
            static_cast<std::uint8_t>(candidate.channel);
        std::uint32_t const candidateChannelBit =
            channelValue <= static_cast<std::uint8_t>(ActionChannel::Utility)
            ? (1u << channelValue) : 0u;
        bool const channelIsIncomplete =
            set.incompleteActionChannels == 0 || !candidateChannelBit ||
            (set.incompleteActionChannels & candidateChannelBit) != 0;
        if (!movementCancellation && channelIsIncomplete &&
            (set.incompleteActorGuids.empty() ||
             std::find(set.incompleteActorGuids.begin(),
                       set.incompleteActorGuids.end(), actorGuid) !=
                 set.incompleteActorGuids.end()))
            return HardActionConstraintResult::IncompleteCoverage;
    }

    for (HardActionConstraint const& constraint : set.constraints)
    {
        if (constraint.actorGuid != actorGuid || constraint.IsExpired(nowMs))
            continue;

        if (!encounterId)
            return HardActionConstraintResult::EncounterUnknown;
        if (constraint.encounterId != encounterId)
            continue;

        if (constraint.kind == HardActionConstraintKind::NoMovement)
        {
            if (candidate.channel == ActionChannel::Movement &&
                !movementCancellation)
                return HardActionConstraintResult::MovementForbidden;
            continue;
        }

        if (constraint.kind == HardActionConstraintKind::NoAutoAttackAgainst)
        {
            // The watched Player may still attack unrelated adds. Unknown
            // auto-attack targets fail closed because they may be Mandokir.
            if (HasActionCapability(candidate.capabilities,
                                    ActionCapabilityAutoAttack) &&
                (!candidate.targetGuid ||
                 candidate.targetGuid == constraint.referenceGuid))
                return HardActionConstraintResult::AutoAttackForbidden;
            continue;
        }

        if (constraint.kind == HardActionConstraintKind::StayWithinRadius2D)
        {
            if (candidate.channel != ActionChannel::Movement ||
                movementCancellation)
                continue;
            if (!candidate.hasDestination ||
                !std::isfinite(candidate.destinationX) ||
                !std::isfinite(candidate.destinationY))
                return HardActionConstraintResult::MovementDestinationUnknown;

            double const dx = static_cast<double>(candidate.destinationX) -
                static_cast<double>(constraint.anchorX);
            double const dy = static_cast<double>(candidate.destinationY) -
                static_cast<double>(constraint.anchorY);
            double const radius = static_cast<double>(constraint.radiusYards);
            if (dx * dx + dy * dy > radius * radius)
                return HardActionConstraintResult::MovementOutsideAllowedRadius;
            continue;
        }

        if (constraint.kind == HardActionConstraintKind::StayOutsideRadius2D)
        {
            if (candidate.channel != ActionChannel::Movement ||
                movementCancellation)
                continue;
            if (!candidate.hasDestination ||
                !std::isfinite(candidate.destinationX) ||
                !std::isfinite(candidate.destinationY))
                return HardActionConstraintResult::MovementDestinationUnknown;

            double const dx = static_cast<double>(candidate.destinationX) -
                static_cast<double>(constraint.anchorX);
            double const dy = static_cast<double>(candidate.destinationY) -
                static_cast<double>(constraint.anchorY);
            double const radius = static_cast<double>(constraint.radiusYards);
            // Boundary is part of the forbidden region for Avoid semantics.
            if (dx * dx + dy * dy <= radius * radius)
                return HardActionConstraintResult::MovementInsideForbiddenRadius;
            continue;
        }

        if (constraint.kind == HardActionConstraintKind::NoThreatIncreaseAgainst)
        {
            if (threatImpact.snapshotEpoch != snapshotEpoch)
                return HardActionConstraintResult::ThreatEstimateUnknown;

            if (threatImpact.completeness == ThreatImpactCompleteness::NoThreat)
            {
                if (!threatImpact.impacts.empty())
                    return HardActionConstraintResult::ThreatEstimateUnknown;
                continue;
            }
            if (threatImpact.completeness != ThreatImpactCompleteness::Complete)
                return HardActionConstraintResult::ThreatEstimateUnknown;

            for (ThreatImpactEntry const& impact : threatImpact.impacts)
            {
                if (!impact.threatOwnerGuid || !impact.hostileGuid ||
                    !std::isfinite(impact.threatPoints) || impact.threatPoints <= 0.0f)
                    return HardActionConstraintResult::ThreatEstimateUnknown;
                if (impact.threatOwnerGuid == actorGuid &&
                    impact.hostileGuid == constraint.referenceGuid)
                    return HardActionConstraintResult::ThreatIncreaseAgainstProtectedHostile;
            }
        }
    }

    return HardActionConstraintResult::Allowed;
}
} // namespace PartyBotEngine

#endif
