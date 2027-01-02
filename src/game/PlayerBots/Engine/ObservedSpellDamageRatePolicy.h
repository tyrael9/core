#ifndef MANGOS_PARTYBOT_OBSERVED_SPELL_DAMAGE_RATE_POLICY_H
#define MANGOS_PARTYBOT_OBSERVED_SPELL_DAMAGE_RATE_POLICY_H

#include "ObservedDamageRatePolicy.h"

namespace PartyBotEngine
{
typedef ObservedDamageRateConfig ObservedSpellDamageRateConfig;

struct ObservedSpellDamageSourceRateSummary
{
    Guid attackerGuid = 0;
    std::uint32_t spellId = 0;
    std::uint32_t previousWindowSamples = 0, recentWindowSamples = 0;
    std::uint32_t previousWindowSpanMs = 0, recentWindowSpanMs = 0;
    std::uint32_t previousWindowPressurePerSecond = 0;
    std::uint32_t recentWindowPressurePerSecond = 0;
    std::uint32_t conservativePressurePerSecond = 0;
};

struct ObservedSpellDamageRateAssessment
{
    bool complete = false;
    ObservedDamageRateReason reason = ObservedDamageRateReason::InvalidConfig;
    ObservedDamageSourceClosureReason sourceClosureReason =
        ObservedDamageSourceClosureReason::InvalidConfig;
    std::uint32_t sourceCount = 0, totalSampleCount = 0;
    std::uint64_t totalPressurePerSecond = 0;
    std::uint64_t timeToHealthDepletionLowerBoundMs = 0;
    std::vector<ObservedSpellDamageSourceRateSummary> sources;

    bool IsComplete() const
    {
        return complete && reason == ObservedDamageRateReason::None &&
            sourceClosureReason == ObservedDamageSourceClosureReason::None &&
            sourceCount && sources.size() == sourceCount &&
            totalPressurePerSecond;
    }
};

namespace ObservedSpellDamageRatePolicyDetail
{
struct SourceAccumulator
{
    ObservedSpellDamageSourceRateSummary summary;
    ObservedDamageRatePolicyDetail::WindowAccumulator previous;
    ObservedDamageRatePolicyDetail::WindowAccumulator recent;
};
} // namespace ObservedSpellDamageRatePolicyDetail

// A separate, bounded diagnostic for one stable direct-spell identity per
// current hostile. It deliberately does not combine spell, melee or periodic
// damage. The Core-observed spell absorb/resist evidence must be complete.
inline bool AssessObservedSpellDamageRate(
    PartySnapshot const& snapshot,
    Guid targetGuid,
    std::vector<ObservedDamageEvent> const& events,
    std::uint32_t nowMs,
    ObservedSpellDamageRateConfig const& config,
    ObservedSpellDamageRateAssessment& assessment)
{
    assessment = ObservedSpellDamageRateAssessment();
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

    std::vector<ObservedSpellDamageRatePolicyDetail::SourceAccumulator> accumulators;
    accumulators.reserve(closure.sources.size());
    for (ObservedDamageSourceSampleSummary const& source : closure.sources)
    {
        ObservedSpellDamageRatePolicyDetail::SourceAccumulator accumulator;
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
            [&event](ObservedSpellDamageRatePolicyDetail::SourceAccumulator const& value)
            {
                return value.summary.attackerGuid == event.attackerGuid;
            });
        if (source == accumulators.end())
        {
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

        // Vanilla SPELL_DIRECT_DAMAGE is the only supported spell regime here.
        // Periodic damage and physical-melee mitigation have separate evidence.
        if (event.damageType != 1u || !event.spellId ||
            event.mitigationDetailsKnown ||
            event.periodicMitigationDetailsKnown)
            return reject(ObservedDamageRateReason::UnsupportedDamageMechanic);
        if (!event.spellMitigationDetailsKnown)
            return reject(ObservedDamageRateReason::MissingMitigationDetails);

        if (source->summary.spellId && source->summary.spellId != event.spellId)
            return reject(ObservedDamageRateReason::UnsupportedDamageMechanic);
        source->summary.spellId = event.spellId;

        std::uint64_t const positiveResist =
            event.spellResistedAmount > 0
                ? static_cast<std::uint32_t>(event.spellResistedAmount) : 0u;
        std::uint64_t const pressureDamage =
            static_cast<std::uint64_t>(event.damageAmount) +
            event.spellAbsorbedAmount + positiveResist;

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
    for (ObservedSpellDamageRatePolicyDetail::SourceAccumulator& source : accumulators)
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
