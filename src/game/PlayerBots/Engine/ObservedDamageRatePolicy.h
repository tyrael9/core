#ifndef MANGOS_PARTYBOT_OBSERVED_DAMAGE_RATE_POLICY_H
#define MANGOS_PARTYBOT_OBSERVED_DAMAGE_RATE_POLICY_H

#include "HostileDamageSourcePolicy.h"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <vector>

namespace PartyBotEngine
{
enum class ObservedDamageRateReason : std::uint8_t
{
    None,
    InvalidConfig,
    SourceClosureRejected,
    UnsupportedDamageMechanic,
    MissingMitigationDetails,
    MalformedObservedEvent,
    InsufficientWindowSamples,
    InsufficientWindowSpan,
    StaleRecentWindow,
    UnstableSourceRate,
    RateOverflow,
    NoPositiveRate
};

struct ObservedDamageRateConfig
{
    ObservedDamageSourceClosureConfig sourceClosure;
    std::uint32_t minimumSamplesPerSourcePerWindow = 2;
    std::uint32_t minimumSampleSpanMs = 1000;
    // Newest sample for every current hostile must be recent enough to avoid
    // carrying a stale rate into a changed encounter/damage regime.
    std::uint32_t maximumNewestSampleAgeMs = 2000;
    // Reject a source whose adjacent-window rate changes beyond this ratio.
    // This is a fail-closed stability fence, not a statistical confidence interval.
    std::uint32_t maximumAdjacentWindowRateRatioBasisPoints = 30000;

    std::uint32_t GetWindowMs() const
    {
        return sourceClosure.observationWindowMs;
    }

    bool IsValid() const
    {
        std::uint32_t const windowMs = GetWindowMs();
        return sourceClosure.IsValid() &&
            windowMs >= 4000u &&
            windowMs <= PartyCoordinator::MaxObservedDamageWindowMs &&
            minimumSamplesPerSourcePerWindow >= 2u &&
            minimumSamplesPerSourcePerWindow <= 64u &&
            minimumSampleSpanMs >= 250u &&
            minimumSampleSpanMs <= windowMs / 2u &&
            maximumNewestSampleAgeMs > 0u &&
            maximumNewestSampleAgeMs <= windowMs / 2u &&
            maximumAdjacentWindowRateRatioBasisPoints >= 10000u &&
            maximumAdjacentWindowRateRatioBasisPoints <= 100000u;
    }
};

struct ObservedDamageSourceRateSummary
{
    Guid attackerGuid = 0;
    std::uint32_t previousWindowSamples = 0, recentWindowSamples = 0;
    std::uint32_t previousWindowSpanMs = 0, recentWindowSpanMs = 0;
    std::uint32_t previousWindowPressurePerSecond = 0;
    std::uint32_t recentWindowPressurePerSecond = 0;
    std::uint32_t conservativePressurePerSecond = 0;
};

struct ObservedDamageRateAssessment
{
    bool complete = false;
    ObservedDamageRateReason reason = ObservedDamageRateReason::InvalidConfig;
    ObservedDamageSourceClosureReason sourceClosureReason =
        ObservedDamageSourceClosureReason::InvalidConfig;
    std::uint32_t sourceCount = 0, totalSampleCount = 0;
    std::uint64_t totalPressurePerSecond = 0;
    std::uint64_t timeToHealthDepletionLowerBoundMs = 0;
    std::vector<ObservedDamageSourceRateSummary> sources;

    bool IsComplete() const
    {
        return complete && reason == ObservedDamageRateReason::None &&
            sourceClosureReason == ObservedDamageSourceClosureReason::None &&
            sourceCount && sources.size() == sourceCount &&
            totalPressurePerSecond;
    }
};

namespace ObservedDamageRatePolicyDetail
{
struct WindowAccumulator
{
    std::uint32_t sampleCount = 0;
    std::uint32_t oldestAgeMs = 0;
    std::uint32_t newestAgeMs = std::numeric_limits<std::uint32_t>::max();
    std::uint64_t pressureDamage = 0;
};

struct SourceAccumulator
{
    ObservedDamageSourceRateSummary summary;
    WindowAccumulator previous;
    WindowAccumulator recent;
};

inline bool CalculatePressureRate(WindowAccumulator const& window,
                                  std::uint32_t minimumSamples,
                                  std::uint32_t minimumSpanMs,
                                  std::uint32_t& spanMs,
                                  std::uint32_t& pressurePerSecond,
                                  ObservedDamageRateReason& reason)
{
    if (window.sampleCount < minimumSamples)
    {
        reason = ObservedDamageRateReason::InsufficientWindowSamples;
        return false;
    }

    if (window.oldestAgeMs < window.newestAgeMs)
    {
        reason = ObservedDamageRateReason::MalformedObservedEvent;
        return false;
    }

    spanMs = window.oldestAgeMs - window.newestAgeMs;
    if (spanMs < minimumSpanMs)
    {
        reason = ObservedDamageRateReason::InsufficientWindowSpan;
        return false;
    }

    if (!window.pressureDamage ||
        window.pressureDamage >
            (std::numeric_limits<std::uint64_t>::max() - (spanMs - 1u)) / 1000u)
    {
        reason = ObservedDamageRateReason::RateOverflow;
        return false;
    }

    std::uint64_t const scaled = window.pressureDamage * 1000u;
    std::uint64_t const roundedUp = (scaled + spanMs - 1u) / spanMs;
    if (!roundedUp || roundedUp > std::numeric_limits<std::uint32_t>::max())
    {
        reason = ObservedDamageRateReason::RateOverflow;
        return false;
    }

    pressurePerSecond = static_cast<std::uint32_t>(roundedUp);
    return true;
}
} // namespace ObservedDamageRatePolicyDetail

// Estimates a conservative current melee-damage pressure rate and a lower-bound
// time to health depletion. Only DIRECT_DAMAGE events with Core CleanDamage
// detail are accepted. Spell-direct and periodic damage remain Unknown.
//
// For each current hostile source, two adjacent windows are assessed separately.
// Each window needs multiple distinct-time samples; the per-source rates must
// also remain within a configurable adjacent-window ratio. The larger per-source
// rate is summed across all current sources. The pressure amount reconstructs the
// pre-mitigation melee amount from actual HP loss plus Core's physical mitigation,
// absorb and positive-resist fields. Incoming healing is not credited.
//
// This is deliberately a bounded diagnostic policy, not a production healer input.
inline bool AssessObservedDamageRate(
    PartySnapshot const& snapshot,
    Guid targetGuid,
    std::vector<ObservedDamageEvent> const& events,
    std::uint32_t nowMs,
    ObservedDamageRateConfig const& config,
    ObservedDamageRateAssessment& assessment)
{
    assessment = ObservedDamageRateAssessment();
    auto reject = [&assessment](ObservedDamageRateReason reason)
    {
        assessment.reason = reason;
        assessment.complete = false;
        assessment.sources.clear();
        assessment.sourceCount = 0;
        assessment.totalSampleCount = 0;
        assessment.totalPressurePerSecond = 0;
        assessment.timeToHealthDepletionLowerBoundMs = 0;
        return false;
    };

    if (!config.IsValid() || !targetGuid)
        return reject(ObservedDamageRateReason::InvalidConfig);

    ObservedDamageSourceClosureAssessment closure;
    if (!AssessObservedDamageSourceClosure(
            snapshot, targetGuid, events, nowMs, config.sourceClosure, closure))
    {
        assessment.sourceClosureReason = closure.reason;
        return reject(ObservedDamageRateReason::SourceClosureRejected);
    }

    assessment.sourceClosureReason = ObservedDamageSourceClosureReason::None;

    PartyMemberSnapshot const* target = snapshot.FindMember(targetGuid);
    if (!target || !target->health)
    {
        assessment.sourceClosureReason =
            ObservedDamageSourceClosureReason::InvalidTarget;
        return reject(ObservedDamageRateReason::SourceClosureRejected);
    }

    std::vector<ObservedDamageRatePolicyDetail::SourceAccumulator> accumulators;
    accumulators.reserve(closure.sources.size());
    for (ObservedDamageSourceSampleSummary const& source : closure.sources)
    {
        ObservedDamageRatePolicyDetail::SourceAccumulator accumulator;
        accumulator.summary.attackerGuid = source.attackerGuid;
        accumulators.push_back(accumulator);
    }

    std::uint32_t const windowMs = config.GetWindowMs();
    std::uint32_t const halfWindowMs = windowMs / 2u;
    for (ObservedDamageEvent const& event : events)
    {
        if (!event.targetGuid || !event.attackerGuid ||
            event.groupId != config.sourceClosure.groupId ||
            event.mapId != config.sourceClosure.mapId ||
            event.instanceId != config.sourceClosure.instanceId ||
            !event.damageAmount || !event.healthBefore ||
            event.healthAfter >= event.healthBefore ||
            event.damageAmount != event.healthBefore - event.healthAfter)
            return reject(ObservedDamageRateReason::MalformedObservedEvent);

        std::uint32_t const age = nowMs - event.occurredAtMs;
        if (age >= 0x80000000u)
            return reject(ObservedDamageRateReason::MalformedObservedEvent);
        if (age > windowMs)
            continue;

        auto source = std::find_if(
            accumulators.begin(), accumulators.end(),
            [&event](ObservedDamageRatePolicyDetail::SourceAccumulator const& value)
            {
                return value.summary.attackerGuid == event.attackerGuid;
            });
        if (source == accumulators.end())
        {
            // Ignore damage to another party member from a source that is not
            // currently attacking this target. Its events cannot contribute to
            // this target's pressure estimate.
            if (event.targetGuid != targetGuid)
                continue;
            assessment.sourceClosureReason =
                ObservedDamageSourceClosureReason::ForeignObservedSource;
            return reject(ObservedDamageRateReason::SourceClosureRejected);
        }
        if (event.targetGuid != targetGuid)
        {
            assessment.sourceClosureReason =
                ObservedDamageSourceClosureReason::TargetChangedDuringWindow;
            return reject(ObservedDamageRateReason::SourceClosureRejected);
        }

        // DamageEffectType: DIRECT_DAMAGE == 0. Spell-direct, DoT,
        // environmental and other damage kinds need their own audited model.
        if (event.damageType != 0u || event.spellId != 0u)
            return reject(ObservedDamageRateReason::UnsupportedDamageMechanic);
        if (!event.mitigationDetailsKnown)
            return reject(ObservedDamageRateReason::MissingMitigationDetails);

        std::uint64_t const positiveResist =
            event.resistedAmount > 0
                ? static_cast<std::uint32_t>(event.resistedAmount) : 0u;
        std::uint64_t const pressureDamage =
            static_cast<std::uint64_t>(event.damageAmount) +
            event.physicalMitigationAmount +
            event.absorbedAmount + positiveResist;

        ObservedDamageRatePolicyDetail::WindowAccumulator& window =
            age > halfWindowMs ? source->previous : source->recent;
        if (window.pressureDamage >
            std::numeric_limits<std::uint64_t>::max() - pressureDamage)
            return reject(ObservedDamageRateReason::RateOverflow);

        window.pressureDamage += pressureDamage;
        ++window.sampleCount;
        window.oldestAgeMs = std::max(window.oldestAgeMs, age);
        window.newestAgeMs = std::min(window.newestAgeMs, age);
        ++assessment.totalSampleCount;
    }

    std::uint64_t totalPressurePerSecond = 0;
    for (ObservedDamageRatePolicyDetail::SourceAccumulator& source : accumulators)
    {
        std::uint32_t previousSpanMs = 0, recentSpanMs = 0;
        std::uint32_t previousRate = 0, recentRate = 0;
        if (!ObservedDamageRatePolicyDetail::CalculatePressureRate(
                source.previous, config.minimumSamplesPerSourcePerWindow,
                config.minimumSampleSpanMs, previousSpanMs, previousRate,
                assessment.reason))
            return reject(assessment.reason);
        if (!ObservedDamageRatePolicyDetail::CalculatePressureRate(
                source.recent, config.minimumSamplesPerSourcePerWindow,
                config.minimumSampleSpanMs, recentSpanMs, recentRate,
                assessment.reason))
            return reject(assessment.reason);

        // Two valid age bands are not enough if a source has gone quiet or
        // disappeared recently. Every current hostile must have a fresh sample.
        if (source.recent.newestAgeMs > config.maximumNewestSampleAgeMs)
            return reject(ObservedDamageRateReason::StaleRecentWindow);

        std::uint32_t const lowerWindowRate = std::min(previousRate, recentRate);
        std::uint32_t const higherWindowRate = std::max(previousRate, recentRate);
        if (static_cast<std::uint64_t>(higherWindowRate) * 10000u >
            static_cast<std::uint64_t>(lowerWindowRate) *
                config.maximumAdjacentWindowRateRatioBasisPoints)
            return reject(ObservedDamageRateReason::UnstableSourceRate);

        source.summary.previousWindowSamples = source.previous.sampleCount;
        source.summary.recentWindowSamples = source.recent.sampleCount;
        source.summary.previousWindowSpanMs = previousSpanMs;
        source.summary.recentWindowSpanMs = recentSpanMs;
        source.summary.previousWindowPressurePerSecond = previousRate;
        source.summary.recentWindowPressurePerSecond = recentRate;
        source.summary.conservativePressurePerSecond =
            std::max(previousRate, recentRate);

        if (totalPressurePerSecond >
            std::numeric_limits<std::uint64_t>::max() -
                source.summary.conservativePressurePerSecond)
            return reject(ObservedDamageRateReason::RateOverflow);
        totalPressurePerSecond += source.summary.conservativePressurePerSecond;
        assessment.sources.push_back(source.summary);
    }

    if (!totalPressurePerSecond)
        return reject(ObservedDamageRateReason::NoPositiveRate);

    assessment.sourceCount = static_cast<std::uint32_t>(assessment.sources.size());
    assessment.totalPressurePerSecond = totalPressurePerSecond;
    // Ignore all incoming heals and use the conservative pre-mitigation pressure
    // rate. Flooring the quotient gives a lower-bound health-depletion time.
    assessment.timeToHealthDepletionLowerBoundMs =
        (static_cast<std::uint64_t>(target->health) * 1000u) /
        totalPressurePerSecond;
    assessment.complete = true;
    assessment.reason = ObservedDamageRateReason::None;
    assessment.sourceClosureReason = ObservedDamageSourceClosureReason::None;
    return assessment.IsComplete();
}
} // namespace PartyBotEngine

#endif
