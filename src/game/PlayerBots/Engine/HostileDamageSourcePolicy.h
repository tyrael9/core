#ifndef MANGOS_PARTYBOT_HOSTILE_DAMAGE_SOURCE_POLICY_H
#define MANGOS_PARTYBOT_HOSTILE_DAMAGE_SOURCE_POLICY_H

#include "PartyCoordinator.h"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace PartyBotEngine
{
enum class ObservedDamageSourceClosureReason : std::uint8_t
{
    None,
    InvalidConfig,
    ForeignShardSnapshot,
    StaleSnapshot,
    IncompleteHostileSet,
    MissingTarget,
    InvalidTarget,
    DuplicateHostileGuid,
    InvalidCurrentHostile,
    NoCurrentHostileSources,
    MalformedObservedEvent,
    SourceSetChangedDuringWindow,
    TargetChangedDuringWindow,
    UnprovenCurrentHostileSource,
    // Compatibility aliases for callers using the original F58c/F58i names.
    ForeignObservedSource = SourceSetChangedDuringWindow,
    InsufficientSamples = UnprovenCurrentHostileSource
};

struct ObservedDamageSourceClosureConfig
{
    std::uint32_t groupId = 0, mapId = 0, instanceId = 0;
    std::uint32_t maxSnapshotAgeMs = 0;
    std::uint32_t observationWindowMs = 0;
    std::uint32_t minimumSamplesPerSource = 2;

    bool IsValid() const
    {
        return groupId && maxSnapshotAgeMs &&
            maxSnapshotAgeMs < 0x80000000u &&
            observationWindowMs && observationWindowMs <= 8000u &&
            minimumSamplesPerSource >= 2 &&
            minimumSamplesPerSource <= 128u;
    }
};

struct ObservedDamageSourceSampleSummary
{
    Guid attackerGuid = 0;
    std::uint32_t sampleCount = 0;
    std::uint32_t oldestSampleAgeMs = 0;
    std::uint32_t newestSampleAgeMs = 0;
};

struct ObservedDamageSourceClosureAssessment
{
    bool complete = false;
    ObservedDamageSourceClosureReason reason =
        ObservedDamageSourceClosureReason::InvalidConfig;
    std::uint32_t sourceCount = 0;
    std::uint32_t totalSampleCount = 0;
    std::vector<ObservedDamageSourceSampleSummary> sources;

    bool IsComplete() const
    {
        return complete && reason == ObservedDamageSourceClosureReason::None &&
            sourceCount && sources.size() == sourceCount;
    }
};

// Validates that live hostile sources and recent historical damage sources
// close one-to-one. This is a completeness gate, not a future-damage/TTD model.
inline bool AssessObservedDamageSourceClosure(
    PartySnapshot const& snapshot,
    Guid targetGuid,
    std::vector<ObservedDamageEvent> const& events,
    std::uint32_t nowMs,
    ObservedDamageSourceClosureConfig const& config,
    ObservedDamageSourceClosureAssessment& assessment)
{
    assessment = ObservedDamageSourceClosureAssessment();
    auto reject = [&assessment](ObservedDamageSourceClosureReason reason)
    {
        assessment.reason = reason;
        assessment.complete = false;
        assessment.sources.clear();
        assessment.sourceCount = 0;
        assessment.totalSampleCount = 0;
        return false;
    };

    if (!config.IsValid() || !targetGuid)
        return reject(ObservedDamageSourceClosureReason::InvalidConfig);

    if (snapshot.groupId != config.groupId ||
        snapshot.mapId != config.mapId ||
        snapshot.instanceId != config.instanceId ||
        !snapshot.epoch)
        return reject(ObservedDamageSourceClosureReason::ForeignShardSnapshot);

    std::uint32_t const snapshotAge = nowMs - snapshot.capturedAtMs;
    if (snapshotAge >= 0x80000000u ||
        snapshotAge > config.maxSnapshotAgeMs)
        return reject(ObservedDamageSourceClosureReason::StaleSnapshot);

    if (!snapshot.hostilesComplete)
        return reject(ObservedDamageSourceClosureReason::IncompleteHostileSet);

    PartyMemberSnapshot const* target = snapshot.FindMember(targetGuid);
    if (!target)
        return reject(ObservedDamageSourceClosureReason::MissingTarget);
    if (!target->online || !target->alive || !target->health ||
        !target->maxHealth || target->health > target->maxHealth ||
        target->mapId != config.mapId ||
        target->instanceId != config.instanceId)
        return reject(ObservedDamageSourceClosureReason::InvalidTarget);

    std::vector<Guid> seenHostiles;
    seenHostiles.reserve(snapshot.hostiles.size());
    for (HostileSnapshot const& hostile : snapshot.hostiles)
    {
        if (!hostile.guid || hostile.guid == targetGuid ||
            std::find(seenHostiles.begin(), seenHostiles.end(), hostile.guid) !=
                seenHostiles.end())
            return reject(ObservedDamageSourceClosureReason::DuplicateHostileGuid);
        seenHostiles.push_back(hostile.guid);

        if (hostile.victimGuid != targetGuid)
            continue;
        if (!hostile.positionValid || !hostile.alive ||
            !hostile.health || !hostile.maxHealth ||
            hostile.health > hostile.maxHealth)
            return reject(ObservedDamageSourceClosureReason::InvalidCurrentHostile);

        ObservedDamageSourceSampleSummary summary;
        summary.attackerGuid = hostile.guid;
        assessment.sources.push_back(summary);
    }

    if (assessment.sources.empty())
        return reject(ObservedDamageSourceClosureReason::NoCurrentHostileSources);

    assessment.sourceCount =
        static_cast<std::uint32_t>(assessment.sources.size());

    for (ObservedDamageEvent const& event : events)
    {
        if (!event.targetGuid ||
            event.groupId != config.groupId ||
            event.mapId != config.mapId ||
            event.instanceId != config.instanceId ||
            !event.attackerGuid || !event.damageAmount ||
            !event.healthBefore || event.healthAfter >= event.healthBefore ||
            event.damageAmount != event.healthBefore - event.healthAfter)
            return reject(ObservedDamageSourceClosureReason::MalformedObservedEvent);

        std::uint32_t const age = nowMs - event.occurredAtMs;
        if (age >= 0x80000000u)
            return reject(ObservedDamageSourceClosureReason::MalformedObservedEvent);
        if (age > config.observationWindowMs)
            continue;

        auto source = std::find_if(
            assessment.sources.begin(), assessment.sources.end(),
            [&event](ObservedDamageSourceSampleSummary const& value)
            {
                return value.attackerGuid == event.attackerGuid;
            });
        if (source == assessment.sources.end())
        {
            // Retained target-facing damage from a GUID absent in the current
            // hostile set proves source-set churn (for example, despawn or
            // replacement). A new GUID must never inherit the old source's samples.
            // Other party damage is unrelated here.
            if (event.targetGuid == targetGuid)
                return reject(ObservedDamageSourceClosureReason::SourceSetChangedDuringWindow);
            continue;
        }
        if (event.targetGuid != targetGuid)
            return reject(ObservedDamageSourceClosureReason::TargetChangedDuringWindow);

        if (!source->sampleCount)
        {
            source->oldestSampleAgeMs = age;
            source->newestSampleAgeMs = age;
        }
        else
        {
            source->oldestSampleAgeMs =
                std::max(source->oldestSampleAgeMs, age);
            source->newestSampleAgeMs =
                std::min(source->newestSampleAgeMs, age);
        }
        ++source->sampleCount;
        ++assessment.totalSampleCount;
    }

    for (ObservedDamageSourceSampleSummary const& source : assessment.sources)
        if (source.sampleCount < config.minimumSamplesPerSource ||
            source.oldestSampleAgeMs == source.newestSampleAgeMs)
            return reject(ObservedDamageSourceClosureReason::UnprovenCurrentHostileSource);

    assessment.complete = true;
    assessment.reason = ObservedDamageSourceClosureReason::None;
    return assessment.IsComplete();
}
} // namespace PartyBotEngine

#endif
