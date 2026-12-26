#include "ObservedDamageRatePolicy.h"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

using namespace PartyBotEngine;

namespace
{
constexpr Guid TargetGuid = 22001;
constexpr Guid StableSourceGuid = 23002;
constexpr Guid OldSourceGuid = 23001;
constexpr Guid ReplacementSourceGuid = 23003;

ObservedDamageSourceClosureConfig MakeClosureConfig()
{
    ObservedDamageSourceClosureConfig config;
    config.groupId = 220;
    config.mapId = 33;
    config.instanceId = 101;
    config.maxSnapshotAgeMs = 250;
    config.observationWindowMs = 3000;
    config.minimumSamplesPerSource = 2;
    return config;
}

PartySnapshot MakeSnapshot(std::uint32_t nowMs,
                           std::vector<Guid> const& currentSources)
{
    ObservedDamageSourceClosureConfig config = MakeClosureConfig();
    PartySnapshot snapshot;
    snapshot.groupId = config.groupId;
    snapshot.mapId = config.mapId;
    snapshot.instanceId = config.instanceId;
    snapshot.epoch = 77;
    snapshot.capturedAtMs = nowMs - 50;
    snapshot.hostilesComplete = true;

    PartyMemberSnapshot target;
    target.guid = TargetGuid;
    target.mapId = config.mapId;
    target.instanceId = config.instanceId;
    target.health = 750;
    target.maxHealth = 1000;
    target.online = true;
    target.alive = true;
    snapshot.members.push_back(target);

    for (Guid guid : currentSources)
    {
        HostileSnapshot hostile;
        hostile.guid = guid;
        // Old and replacement Creatures share a template entry but not a GUID.
        hostile.entry = 777;
        hostile.victimGuid = TargetGuid;
        hostile.health = 500;
        hostile.maxHealth = 1000;
        hostile.positionValid = true;
        hostile.alive = true;
        snapshot.hostiles.push_back(hostile);
    }
    return snapshot;
}

ObservedDamageEvent MakeEvent(Guid attackerGuid, std::uint32_t occurredAtMs)
{
    ObservedDamageEvent event;
    event.targetGuid = TargetGuid;
    event.attackerGuid = attackerGuid;
    event.damageAmount = 25;
    event.healthBefore = 500;
    event.healthAfter = 475;
    event.occurredAtMs = occurredAtMs;
    event.damageType = 0;
    event.groupId = 220;
    event.mapId = 33;
    event.instanceId = 101;
    event.mitigationDetailsKnown = true;
    return event;
}

std::vector<ObservedDamageEvent> MakeBaselineEvents(std::uint32_t nowMs)
{
    return {
        MakeEvent(OldSourceGuid, nowMs - 1200),
        MakeEvent(OldSourceGuid, nowMs - 300),
        MakeEvent(StableSourceGuid, nowMs - 1000),
        MakeEvent(StableSourceGuid, nowMs - 200)
    };
}

void TestRetainedDamageFromDespawnedSourceInvalidatesClosure()
{
    std::uint32_t const nowMs = 10000;
    PartySnapshot snapshot = MakeSnapshot(nowMs, {StableSourceGuid});
    std::vector<ObservedDamageEvent> const events = MakeBaselineEvents(nowMs);

    ObservedDamageSourceClosureAssessment assessment;
    assert(!AssessObservedDamageSourceClosure(
        snapshot, TargetGuid, events, nowMs, MakeClosureConfig(), assessment));
    assert(!assessment.IsComplete());
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::SourceSetChangedDuringWindow);
    assert(assessment.sources.empty());
    assert(assessment.totalSampleCount == 0);
}

void TestReplacementGuidCannotInheritOldSourceSamples()
{
    std::uint32_t const nowMs = 10000;
    PartySnapshot snapshot = MakeSnapshot(
        nowMs, {StableSourceGuid, ReplacementSourceGuid});
    std::vector<ObservedDamageEvent> const events = MakeBaselineEvents(nowMs);

    ObservedDamageSourceClosureAssessment assessment;
    assert(!AssessObservedDamageSourceClosure(
        snapshot, TargetGuid, events, nowMs, MakeClosureConfig(), assessment));
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::SourceSetChangedDuringWindow);
    assert(assessment.sources.empty());
}

void TestNewCurrentSourceRequiresItsOwnSamples()
{
    std::uint32_t const nowMs = 10000;
    PartySnapshot snapshot = MakeSnapshot(
        nowMs, {OldSourceGuid, StableSourceGuid, ReplacementSourceGuid});
    std::vector<ObservedDamageEvent> const events = MakeBaselineEvents(nowMs);

    ObservedDamageSourceClosureAssessment assessment;
    assert(!AssessObservedDamageSourceClosure(
        snapshot, TargetGuid, events, nowMs, MakeClosureConfig(), assessment));
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::UnprovenCurrentHostileSource);
    assert(assessment.sources.empty());
}

void TestSourceSetChurnCannotLeakRateOrTtd()
{
    std::uint32_t const nowMs = 10000;
    ObservedDamageRateConfig config;
    config.sourceClosure = MakeClosureConfig();
    config.sourceClosure.observationWindowMs = 6000;
    config.minimumSamplesPerSourcePerWindow = 2;
    config.minimumSampleSpanMs = 1000;
    config.maximumNewestSampleAgeMs = 2000;
    config.maximumAdjacentWindowRateRatioBasisPoints = 30000;

    PartySnapshot snapshot = MakeSnapshot(nowMs, {StableSourceGuid});
    std::vector<ObservedDamageEvent> events = {
        MakeEvent(OldSourceGuid, nowMs - 5500),
        MakeEvent(OldSourceGuid, nowMs - 4000),
        MakeEvent(OldSourceGuid, nowMs - 2500),
        MakeEvent(OldSourceGuid, nowMs - 500),
        MakeEvent(StableSourceGuid, nowMs - 5500),
        MakeEvent(StableSourceGuid, nowMs - 4000),
        MakeEvent(StableSourceGuid, nowMs - 2500),
        MakeEvent(StableSourceGuid, nowMs - 500)
    };

    ObservedDamageRateAssessment assessment;
    assert(!AssessObservedDamageRate(
        snapshot, TargetGuid, events, nowMs, config, assessment));
    assert(!assessment.complete);
    assert(assessment.reason == ObservedDamageRateReason::SourceClosureRejected);
    assert(assessment.sourceClosureReason ==
        ObservedDamageSourceClosureReason::SourceSetChangedDuringWindow);
    assert(assessment.sources.empty());
    assert(assessment.sourceCount == 0);
    assert(assessment.totalPressurePerSecond == 0);
    assert(assessment.timeToHealthDepletionLowerBoundMs == 0);
}
} // namespace

int main()
{
    TestRetainedDamageFromDespawnedSourceInvalidatesClosure();
    TestReplacementGuidCannotInheritOldSourceSamples();
    TestNewCurrentSourceRequiresItsOwnSamples();
    TestSourceSetChurnCannotLeakRateOrTtd();
    std::cout << "Observed damage source-set tests passed\n";
    return 0;
}
