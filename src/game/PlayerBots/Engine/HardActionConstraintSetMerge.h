#ifndef MANGOS_PARTYBOT_HARD_ACTION_CONSTRAINT_SET_MERGE_H
#define MANGOS_PARTYBOT_HARD_ACTION_CONSTRAINT_SET_MERGE_H

#include "HardActionConstraints.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine
{

// Invalid composition always degrades to a current-epoch global Partial set.
// Callers can publish that set to replace stale constraints before suppressing
// the current decision cycle.
inline void SetGlobalPartialHardActionConstraintSet(
    std::uint32_t snapshotEpoch, HardActionConstraintSet& output)
{
    output = HardActionConstraintSet();
    if (!snapshotEpoch)
        return;
    output.snapshotEpoch = snapshotEpoch;
    output.coverage = HardActionConstraintCoverage::Partial;
}

inline bool IsStayWithinConstraint(HardActionConstraint const& value)
{
    return value.kind == HardActionConstraintKind::StayWithinRadius2D;
}

inline bool IsStayOutsideConstraint(HardActionConstraint const& value)
{
    return value.kind == HardActionConstraintKind::StayOutsideRadius2D;
}

inline bool HardActionSpatialConstraintsAreCompatible(
    std::vector<HardActionConstraint> const& constraints)
{
    for (std::size_t i = 0; i < constraints.size(); ++i)
    {
        HardActionConstraint const& left = constraints[i];
        bool const leftWithin = IsStayWithinConstraint(left);
        bool const leftOutside = IsStayOutsideConstraint(left);
        if (!leftWithin && !leftOutside)
            continue;

        for (std::size_t j = i + 1; j < constraints.size(); ++j)
        {
            HardActionConstraint const& right = constraints[j];
            if (left.actorGuid != right.actorGuid ||
                left.encounterId != right.encounterId)
                continue;

            bool const rightWithin = IsStayWithinConstraint(right);
            bool const rightOutside = IsStayOutsideConstraint(right);
            if (!rightWithin && !rightOutside)
                continue;

            double const dx = static_cast<double>(left.anchorX) - right.anchorX;
            double const dy = static_cast<double>(left.anchorY) - right.anchorY;
            double const distance = std::sqrt(dx * dx + dy * dy);

            // Two allowed disks with no intersection cannot both be obeyed.
            if (leftWithin && rightWithin &&
                distance > static_cast<double>(left.radiusYards) +
                    right.radiusYards)
                return false;

            // An allowed disk wholly contained by a forbidden disk leaves no
            // legal point for this actor in the current encounter.
            if (leftWithin && rightOutside &&
                distance + left.radiusYards <= right.radiusYards)
                return false;
            if (leftOutside && rightWithin &&
                distance + right.radiusYards <= left.radiusYards)
                return false;
        }
    }
    return true;
}

inline bool HardActionConstraintLess(
    HardActionConstraint const& left, HardActionConstraint const& right)
{
    if (left.actorGuid != right.actorGuid)
        return left.actorGuid < right.actorGuid;
    if (left.encounterId != right.encounterId)
        return left.encounterId < right.encounterId;
    if (left.kind != right.kind)
        return static_cast<std::uint8_t>(left.kind) <
            static_cast<std::uint8_t>(right.kind);
    if (left.referenceGuid != right.referenceGuid)
        return left.referenceGuid < right.referenceGuid;
    if (left.anchorX != right.anchorX)
        return left.anchorX < right.anchorX;
    if (left.anchorY != right.anchorY)
        return left.anchorY < right.anchorY;
    if (left.radiusYards != right.radiusYards)
        return left.radiusYards < right.radiusYards;
    if (left.observedAtMs != right.observedAtMs)
        return left.observedAtMs < right.observedAtMs;
    return left.lifetimeMs < right.lifetimeMs;
}

// NotConfigured is neutral, while Partial is preserved. Actor-scoped Partial
// rows are unioned; any unscoped Partial source makes the merged set global.
// Positive constraints from Partial sources remain useful evidence, but the
// normal evaluator still applies the fail-closed coverage rule.
inline bool MergeHardActionConstraintSets(
    HardActionConstraintSet const& left,
    HardActionConstraintSet const& right,
    std::uint32_t expectedSnapshotEpoch,
    HardActionConstraintSet& output)
{
    output = HardActionConstraintSet();
    if (!expectedSnapshotEpoch)
        return false;

    if (!left.IsValidForSnapshot(expectedSnapshotEpoch) ||
        !right.IsValidForSnapshot(expectedSnapshotEpoch))
    {
        SetGlobalPartialHardActionConstraintSet(expectedSnapshotEpoch, output);
        return false;
    }

    bool const leftConfigured =
        left.coverage != HardActionConstraintCoverage::NotConfigured;
    bool const rightConfigured =
        right.coverage != HardActionConstraintCoverage::NotConfigured;
    if (!leftConfigured && !rightConfigured)
        return true;

    output.snapshotEpoch = expectedSnapshotEpoch;
    bool globalPartial =
        (left.coverage == HardActionConstraintCoverage::Partial &&
         left.incompleteActorGuids.empty()) ||
        (right.coverage == HardActionConstraintCoverage::Partial &&
         right.incompleteActorGuids.empty());

    output.coverage = left.coverage == HardActionConstraintCoverage::Partial ||
        right.coverage == HardActionConstraintCoverage::Partial
        ? HardActionConstraintCoverage::Partial
        : HardActionConstraintCoverage::Complete;

    if (!globalPartial)
    {
        for (Guid actor : left.incompleteActorGuids)
            if (std::find(output.incompleteActorGuids.begin(),
                          output.incompleteActorGuids.end(), actor) ==
                output.incompleteActorGuids.end())
                output.incompleteActorGuids.push_back(actor);
        for (Guid actor : right.incompleteActorGuids)
            if (std::find(output.incompleteActorGuids.begin(),
                          output.incompleteActorGuids.end(), actor) ==
                output.incompleteActorGuids.end())
                output.incompleteActorGuids.push_back(actor);
        if (output.incompleteActorGuids.size() >
            MaxIncompleteConstraintActors)
        {
            SetGlobalPartialHardActionConstraintSet(expectedSnapshotEpoch, output);
            return false;
        }
    }

    output.constraints.reserve(
        left.constraints.size() + right.constraints.size());
    output.constraints.insert(output.constraints.end(),
        left.constraints.begin(), left.constraints.end());
    output.constraints.insert(output.constraints.end(),
        right.constraints.begin(), right.constraints.end());

    if (output.constraints.size() > MaxHardActionConstraints)
    {
        SetGlobalPartialHardActionConstraintSet(expectedSnapshotEpoch, output);
        return false;
    }

    if (globalPartial)
        output.incompleteActorGuids.clear();
    std::sort(output.incompleteActorGuids.begin(),
              output.incompleteActorGuids.end());
    std::sort(output.constraints.begin(), output.constraints.end(),
              HardActionConstraintLess);

    if (!output.IsValidForSnapshot(expectedSnapshotEpoch) ||
        !HardActionSpatialConstraintsAreCompatible(output.constraints))
    {
        SetGlobalPartialHardActionConstraintSet(expectedSnapshotEpoch, output);
        return false;
    }
    return true;
}

} // namespace PartyBotEngine

#endif
