#include "ObservedSpellDamageRatePolicy.h"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

using namespace PartyBotEngine;

namespace
{
constexpr Guid TargetGuid = 32001;
constexpr Guid SourceOneGuid = 33001;
constexpr Guid SourceTwoGuid = 33002;

ObservedSpellDamageRateConfig MakeConfig(std::uint32_t windowMs = 6000)
{
    ObservedSpellDamageRateConfig config;
    config.sourceClosure.groupId = 320;
    config.sourceClosure.mapId = 33;
    config.sourceClosure.instanceId = 102;
    config.sourceClosure.maxSnapshotAgeMs = 250;
    config.sourceClosure.observationWindowMs = windowMs;
    config.sourceClosure.minimumSamplesPerSource = 2;
    config.minimumSamplesPerSourcePerWindow = 2;
    config.minimumSampleSpanMs = 1000;
    config.maximumNewestSampleAgeMs = 2000;
    config.maximumAdjacentWindowRateRatioBasisPoints = 30000;
    return config;
}

PartySnapshot MakeSnapshot(std::uint32_t nowMs,
                           std::vector<Guid> const& currentSources)
{
    ObservedSpellDamageRateConfig config = MakeConfig();
    PartySnapshot snapshot;
    snapshot.groupId = config.sourceClosure.groupId;
    snapshot.mapId = config.sourceClosure.mapId;
    snapshot.instanceId = config.sourceClosure.instanceId;
    snapshot.epoch = 88;
    snapshot.capturedAtMs = nowMs - 50;
    snapshot.hostilesComplete = true;

    PartyMemberSnapshot target;
    target.guid = TargetGuid;
    target.mapId = snapshot.mapId;
    target.instanceId = snapshot.instanceId;
    target.health = 750;
    target.maxHealth = 1000;
    target.online = true;
    target.alive = true;
    snapshot.members.push_back(target);

    for (Guid guid : currentSources)
    {
        HostileSnapshot hostile;
        hostile.guid = guid;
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

ObservedDamageEvent MakeSpellEvent(Guid attackerGuid, std::uint32_t occurredAtMs,
                                   std::uint32_t spellId = 686)
{
    ObservedDamageEvent event;
    event.targetGuid = TargetGuid;
    event.attackerGuid = attackerGuid;
    event.damageAmount = 25;
    event.healthBefore = 500;
    event.healthAfter = 475;
    event.spellId = spellId;
    event.occurredAtMs = occurredAtMs;
    event.damageType = 1;
    event.groupId = 320;
    event.mapId = 33;
    event.instanceId = 102;
    event.spellAbsorbedAmount = 10;
    event.spellResistedAmount = 5;
    event.spellMitigationDetailsKnown = true;
    return event;
}

std::vector<ObservedDamageEvent> MakeBaselineEvents(std::uint32_t nowMs)
{
    return {
        MakeSpellEvent(SourceOneGuid, nowMs - 5500),
        MakeSpellEvent(SourceOneGuid, nowMs - 4000),
        MakeSpellEvent(SourceOneGuid, nowMs - 2500),
        MakeSpellEvent(SourceOneGuid, nowMs - 500),
        MakeSpellEvent(SourceTwoGuid, nowMs - 5500),
        MakeSpellEvent(SourceTwoGuid, nowMs - 4000),
        MakeSpellEvent(SourceTwoGuid, nowMs - 2500),
        MakeSpellEvent(SourceTwoGuid, nowMs - 500)
    };
}

void AssertRejectedWithoutPartialEstimate(ObservedSpellDamageRateAssessment const& assessment)
{
    assert(!assessment.complete);
    assert(assessment.sources.empty());
    assert(assessment.sourceCount == 0);
    assert(assessment.totalSampleCount == 0);
    assert(assessment.totalPressurePerSecond == 0);
    assert(assessment.timeToHealthDepletionLowerBoundMs == 0);
}

void TestStableSingleSpellPerSourceProducesBoundedDiagnostic()
{
    std::uint32_t const nowMs = 20000;
    ObservedSpellDamageRateConfig const config = MakeConfig();
    PartySnapshot const snapshot = MakeSnapshot(nowMs, {SourceOneGuid, SourceTwoGuid});
    std::vector<ObservedDamageEvent> const events = MakeBaselineEvents(nowMs);

    ObservedSpellDamageRateAssessment assessment;
    assert(AssessObservedSpellDamageRate(
        snapshot, TargetGuid, events, nowMs, config, assessment));
    assert(assessment.IsComplete());
    assert(assessment.reason == ObservedDamageRateReason::None);
    assert(assessment.sourceClosureReason == ObservedDamageSourceClosureReason::None);
    assert(assessment.sourceCount == 2);
    assert(assessment.totalSampleCount == 8);
    // Each 40-point pre-mitigation sample is two-per-source over 1,500ms
    // in the older window: ceil(80 * 1000 / 1500) = 54 per second.
    assert(assessment.sources[0].spellId == 686);
    assert(assessment.sources[0].previousWindowPressurePerSecond == 54);
    assert(assessment.sources[0].recentWindowPressurePerSecond == 40);
    assert(assessment.sources[0].conservativePressurePerSecond == 54);
    assert(assessment.sources[0].previousWindowSamples == 2);
    assert(assessment.sources[0].recentWindowSamples == 2);
    assert(assessment.sources[1].spellId == 686);
    assert(assessment.totalPressurePerSecond == 108);
    assert(assessment.timeToHealthDepletionLowerBoundMs == 6944);

    // The melee-only policy must continue to reject the exact same spell events.
    ObservedDamageRateAssessment meleeAssessment;
    assert(!AssessObservedDamageRate(
        snapshot, TargetGuid, events, nowMs, config, meleeAssessment));
    assert(meleeAssessment.reason == ObservedDamageRateReason::UnsupportedDamageMechanic);
    assert(meleeAssessment.totalPressurePerSecond == 0);
    assert(meleeAssessment.timeToHealthDepletionLowerBoundMs == 0);
}

void TestMissingSpellMitigationEvidenceFailsClosed()
{
    std::uint32_t const nowMs = 20000;
    ObservedSpellDamageRateConfig const config = MakeConfig();
    PartySnapshot const snapshot = MakeSnapshot(nowMs, {SourceOneGuid, SourceTwoGuid});
    std::vector<ObservedDamageEvent> events = MakeBaselineEvents(nowMs);
    events[2].spellMitigationDetailsKnown = false;

    ObservedSpellDamageRateAssessment assessment;
    assert(!AssessObservedSpellDamageRate(
        snapshot, TargetGuid, events, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::MissingMitigationDetails);
    AssertRejectedWithoutPartialEstimate(assessment);
}

void TestSpellIdChangeWithinOneSourceFailsClosed()
{
    std::uint32_t const nowMs = 20000;
    ObservedSpellDamageRateConfig const config = MakeConfig();
    PartySnapshot const snapshot = MakeSnapshot(nowMs, {SourceOneGuid, SourceTwoGuid});
    std::vector<ObservedDamageEvent> events = MakeBaselineEvents(nowMs);
    events[3].spellId = 687;

    ObservedSpellDamageRateAssessment assessment;
    assert(!AssessObservedSpellDamageRate(
        snapshot, TargetGuid, events, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::UnsupportedDamageMechanic);
    AssertRejectedWithoutPartialEstimate(assessment);
}

void TestMeleeAndOtherDamageTypesRemainUnsupported()
{
    std::uint32_t const nowMs = 20000;
    ObservedSpellDamageRateConfig const config = MakeConfig();
    PartySnapshot const snapshot = MakeSnapshot(nowMs, {SourceOneGuid, SourceTwoGuid});

    std::vector<ObservedDamageEvent> melee = MakeBaselineEvents(nowMs);
    melee[0].damageType = 0;
    melee[0].spellId = 0;
    melee[0].mitigationDetailsKnown = true;
    melee[0].spellMitigationDetailsKnown = false;

    ObservedSpellDamageRateAssessment meleeAssessment;
    assert(!AssessObservedSpellDamageRate(
        snapshot, TargetGuid, melee, nowMs, config, meleeAssessment));
    assert(meleeAssessment.reason == ObservedDamageRateReason::UnsupportedDamageMechanic);
    AssertRejectedWithoutPartialEstimate(meleeAssessment);

    std::vector<ObservedDamageEvent> other = MakeBaselineEvents(nowMs);
    other[0].damageType = 2;
    other[0].spellId = 10894;
    other[0].spellMitigationDetailsKnown = false;
    other[0].periodicMitigationDetailsKnown = true;

    ObservedSpellDamageRateAssessment otherAssessment;
    assert(!AssessObservedSpellDamageRate(
        snapshot, TargetGuid, other, nowMs, config, otherAssessment));
    assert(otherAssessment.reason == ObservedDamageRateReason::UnsupportedDamageMechanic);
    AssertRejectedWithoutPartialEstimate(otherAssessment);
}

void TestMixedSpellAndMeleeRegimeCannotBeAveraged()
{
    std::uint32_t const nowMs = 20000;
    ObservedSpellDamageRateConfig const config = MakeConfig();
    PartySnapshot const snapshot = MakeSnapshot(nowMs, {SourceOneGuid, SourceTwoGuid});
    std::vector<ObservedDamageEvent> events = MakeBaselineEvents(nowMs);
    events[3].damageType = 0;
    events[3].spellId = 0;
    events[3].mitigationDetailsKnown = true;
    events[3].spellMitigationDetailsKnown = false;

    ObservedSpellDamageRateAssessment assessment;
    assert(!AssessObservedSpellDamageRate(
        snapshot, TargetGuid, events, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::UnsupportedDamageMechanic);
    AssertRejectedWithoutPartialEstimate(assessment);
}

void TestOneSourceBurstRejectsWholeSpellEstimate()
{
    std::uint32_t const nowMs = 20000;
    ObservedSpellDamageRateConfig const config = MakeConfig();
    PartySnapshot const snapshot = MakeSnapshot(nowMs, {SourceOneGuid, SourceTwoGuid});
    std::vector<ObservedDamageEvent> events = MakeBaselineEvents(nowMs);
    for (std::size_t i : {std::size_t(2), std::size_t(3)})
    {
        events[i].damageAmount = 250;
        events[i].healthBefore = 500;
        events[i].healthAfter = 250;
    }

    ObservedSpellDamageRateAssessment assessment;
    assert(!AssessObservedSpellDamageRate(
        snapshot, TargetGuid, events, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::UnstableSourceRate);
    AssertRejectedWithoutPartialEstimate(assessment);
}

void TestStaleRecentSpellWindowRejectsWholeEstimate()
{
    std::uint32_t const nowMs = 20000;
    ObservedSpellDamageRateConfig const config = MakeConfig(8000);
    PartySnapshot const snapshot = MakeSnapshot(nowMs, {SourceOneGuid, SourceTwoGuid});
    std::vector<ObservedDamageEvent> events;
    std::uint32_t const ages[] = {7000, 5500, 4000, 2500};
    for (Guid source : {SourceOneGuid, SourceTwoGuid})
        for (std::uint32_t age : ages)
            events.push_back(MakeSpellEvent(source, nowMs - age));

    ObservedSpellDamageRateAssessment assessment;
    assert(!AssessObservedSpellDamageRate(
        snapshot, TargetGuid, events, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::StaleRecentWindow);
    AssertRejectedWithoutPartialEstimate(assessment);
}
} // namespace

int main()
{
    TestStableSingleSpellPerSourceProducesBoundedDiagnostic();
    TestMissingSpellMitigationEvidenceFailsClosed();
    TestSpellIdChangeWithinOneSourceFailsClosed();
    TestMeleeAndOtherDamageTypesRemainUnsupported();
    TestMixedSpellAndMeleeRegimeCannotBeAveraged();
    TestOneSourceBurstRejectsWholeSpellEstimate();
    TestStaleRecentSpellWindowRejectsWholeEstimate();
    std::cout << "Observed direct-spell rate policy tests passed\n";
    return 0;
}
