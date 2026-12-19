#ifndef MANGOS_PARTYBOT_PERIODIC_DAMAGE_OBSERVATION_POLICY_H
#define MANGOS_PARTYBOT_PERIODIC_DAMAGE_OBSERVATION_POLICY_H

#include "PartyCoordinator.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace PartyBotEngine
{
// Scalar copy of vMaNGOS SharedDefines.h DamageEffectType::DOT. The pure
// policy test deliberately does not include Core headers.
constexpr std::uint8_t PeriodicDamageEffectType = 2u;

enum class PeriodicDamageObservationReason : std::uint8_t
{
    None,
    IncompleteHistory,
    MissingAura,
    MissingCaster,
    InvalidTarget,
    UnsupportedAura,
    InvalidDuration,
    InvalidCadence,
    InvalidShard,
    OverlappingApplication,
    AuraIdentityChanged,
    RefreshedDuringWindow,
    TickCountMismatch,
    EventCountMismatch,
    EventIdentityMismatch,
    MissingMitigationDetails,
    DuplicateTimestamp,
    CadenceMismatch
};

// Detached values copied on the Core map thread. No Aura/Unit/Spell pointer
// is retained by this contract or returned to a decision snapshot.
struct PeriodicDamageAuraSnapshot
{
    std::uint32_t spellId = 0;
    std::uint64_t casterGuid = 0;
    std::uint64_t targetGuid = 0;
    std::uint32_t groupId = 0, mapId = 0, instanceId = 0;
    std::uint64_t applyTimeSeconds = 0;
    std::uint32_t capturedAtMs = 0;
    std::uint32_t remainingDurationMs = 0, maxDurationMs = 0;
    std::uint32_t periodMs = 0, nextTickMs = 0;
    std::uint32_t completedTicks = 0, maxTicks = 0;
    bool present = false;
    bool casterResolved = false;
    bool targetAlive = false;
    bool periodicDamage = false;
    bool scripted = false;
    bool areaAura = false;
};

struct PeriodicDamageObservationAssessment
{
    bool complete = false;
    PeriodicDamageObservationReason reason =
        PeriodicDamageObservationReason::MissingAura;
    std::uint32_t tickCount = 0;
    std::uint64_t totalHealthLoss = 0;
    std::uint64_t totalAbsorbed = 0;
    std::uint64_t totalResisted = 0;
    std::uint32_t firstTickAtMs = 0, lastTickAtMs = 0;
};

inline bool IsUsablePeriodicDamageAura(
    PeriodicDamageAuraSnapshot const& aura,
    PeriodicDamageObservationReason& reason)
{
    if (!aura.present)
    {
        reason = PeriodicDamageObservationReason::MissingAura;
        return false;
    }
    if (!aura.casterGuid || !aura.casterResolved)
    {
        reason = PeriodicDamageObservationReason::MissingCaster;
        return false;
    }
    if (!aura.targetGuid || !aura.targetAlive || !aura.groupId)
    {
        reason = PeriodicDamageObservationReason::InvalidTarget;
        return false;
    }
    if (!aura.spellId || !aura.periodicDamage || aura.scripted || aura.areaAura)
    {
        reason = PeriodicDamageObservationReason::UnsupportedAura;
        return false;
    }
    if (!aura.maxDurationMs || !aura.remainingDurationMs ||
        aura.remainingDurationMs > aura.maxDurationMs || !aura.maxTicks)
    {
        reason = PeriodicDamageObservationReason::InvalidDuration;
        return false;
    }
    if (!aura.periodMs || !aura.nextTickMs ||
        aura.nextTickMs > aura.periodMs || aura.completedTicks > aura.maxTicks)
    {
        reason = PeriodicDamageObservationReason::InvalidCadence;
        return false;
    }
    reason = PeriodicDamageObservationReason::None;
    return true;
}

// Accept one simple, finite, non-scripted periodic-damage Aura only when its
// exact caster/target/shard identity and tick progression reconcile with every
// real post-health-change DOT event in a complete observation window.
inline bool AssessPeriodicDamageObservation(
    PeriodicDamageAuraSnapshot const& before,
    PeriodicDamageAuraSnapshot const& after,
    std::vector<PeriodicDamageAuraSnapshot> const& currentSameSpellAuras,
    std::vector<ObservedDamageEvent> const& events,
    bool historyComplete,
    PeriodicDamageObservationAssessment& assessment)
{
    assessment = PeriodicDamageObservationAssessment();
    if (!historyComplete)
    {
        assessment.reason = PeriodicDamageObservationReason::IncompleteHistory;
        return false;
    }

    if (currentSameSpellAuras.size() > 1)
    {
        assessment.reason = PeriodicDamageObservationReason::OverlappingApplication;
        return false;
    }
    if (currentSameSpellAuras.empty())
    {
        assessment.reason = PeriodicDamageObservationReason::MissingAura;
        return false;
    }

    PeriodicDamageObservationReason reason = PeriodicDamageObservationReason::None;
    if (!IsUsablePeriodicDamageAura(before, reason) ||
        !IsUsablePeriodicDamageAura(after, reason) ||
        !IsUsablePeriodicDamageAura(currentSameSpellAuras.front(), reason))
    {
        assessment.reason = reason;
        return false;
    }

    if (before.targetGuid != after.targetGuid ||
        before.casterGuid != after.casterGuid ||
        before.spellId != after.spellId ||
        before.groupId != after.groupId ||
        before.mapId != after.mapId ||
        before.instanceId != after.instanceId ||
        before.maxDurationMs != after.maxDurationMs ||
        before.periodMs != after.periodMs ||
        before.maxTicks != after.maxTicks)
    {
        assessment.reason = PeriodicDamageObservationReason::AuraIdentityChanged;
        return false;
    }

    if (before.applyTimeSeconds != after.applyTimeSeconds ||
        after.completedTicks < before.completedTicks ||
        after.remainingDurationMs > before.remainingDurationMs)
    {
        assessment.reason = PeriodicDamageObservationReason::RefreshedDuringWindow;
        return false;
    }

    PeriodicDamageAuraSnapshot const& current = currentSameSpellAuras.front();
    if (current.targetGuid != after.targetGuid ||
        current.casterGuid != after.casterGuid ||
        current.spellId != after.spellId ||
        current.groupId != after.groupId ||
        current.mapId != after.mapId ||
        current.instanceId != after.instanceId ||
        current.applyTimeSeconds != after.applyTimeSeconds ||
        current.completedTicks != after.completedTicks)
    {
        assessment.reason = PeriodicDamageObservationReason::AuraIdentityChanged;
        return false;
    }

    std::uint32_t const elapsedMs = after.capturedAtMs - before.capturedAtMs;
    std::uint32_t const durationConsumedMs =
        before.remainingDurationMs - after.remainingDurationMs;
    std::uint32_t const durationDelta =
        elapsedMs > durationConsumedMs
            ? elapsedMs - durationConsumedMs
            : durationConsumedMs - elapsedMs;
    if (elapsedMs >= 0x80000000u || durationDelta > 1000u)
    {
        // A duration reset/refresh or an unmeasured time jump is not a stable
        // application window and must not be treated as continuous DoT data.
        assessment.reason = PeriodicDamageObservationReason::RefreshedDuringWindow;
        return false;
    }

    std::uint32_t const addedTicks = after.completedTicks - before.completedTicks;
    if (addedTicks < 2u || addedTicks > before.maxTicks ||
        events.size() != addedTicks)
    {
        assessment.reason = addedTicks < 2u
            ? PeriodicDamageObservationReason::TickCountMismatch
            : PeriodicDamageObservationReason::EventCountMismatch;
        return false;
    }

    std::uint32_t const cadenceTolerance =
        std::max<std::uint32_t>(750u, before.periodMs / 3u);
    std::uint32_t previousAtMs = 0;
    for (std::size_t i = 0; i < events.size(); ++i)
    {
        ObservedDamageEvent const& event = events[i];
        if (event.targetGuid != before.targetGuid ||
            event.attackerGuid != before.casterGuid ||
            event.spellId != before.spellId ||
            event.damageType != PeriodicDamageEffectType ||
            event.groupId != before.groupId ||
            event.mapId != before.mapId ||
            event.instanceId != before.instanceId ||
            !event.damageAmount || !event.healthBefore ||
            event.healthAfter >= event.healthBefore ||
            event.damageAmount != event.healthBefore - event.healthAfter)
        {
            assessment.reason = PeriodicDamageObservationReason::EventIdentityMismatch;
            return false;
        }
        if (!event.periodicMitigationDetailsKnown ||
            event.periodicResistedAmount < 0 ||
            event.mitigationDetailsKnown || event.spellMitigationDetailsKnown)
        {
            assessment.reason = PeriodicDamageObservationReason::MissingMitigationDetails;
            return false;
        }

        std::uint32_t const delayFromSnapshot =
            event.occurredAtMs - before.capturedAtMs;
        std::uint32_t const ageAtSnapshot =
            after.capturedAtMs - event.occurredAtMs;
        if (delayFromSnapshot >= 0x80000000u ||
            ageAtSnapshot >= 0x80000000u ||
            delayFromSnapshot > elapsedMs || ageAtSnapshot > elapsedMs)
        {
            assessment.reason = PeriodicDamageObservationReason::EventIdentityMismatch;
            return false;
        }

        if (!i)
        {
            std::uint32_t const firstDelayDelta =
                delayFromSnapshot > before.nextTickMs
                    ? delayFromSnapshot - before.nextTickMs
                    : before.nextTickMs - delayFromSnapshot;
            if (firstDelayDelta > cadenceTolerance)
            {
                assessment.reason = PeriodicDamageObservationReason::CadenceMismatch;
                return false;
            }
            assessment.firstTickAtMs = event.occurredAtMs;
        }
        else
        {
            std::uint32_t const interval = event.occurredAtMs - previousAtMs;
            if (!interval || interval >= 0x80000000u)
            {
                assessment.reason = PeriodicDamageObservationReason::DuplicateTimestamp;
                return false;
            }
            std::uint32_t const intervalDelta =
                interval > before.periodMs
                    ? interval - before.periodMs
                    : before.periodMs - interval;
            if (intervalDelta > cadenceTolerance)
            {
                assessment.reason = PeriodicDamageObservationReason::CadenceMismatch;
                return false;
            }
        }

        previousAtMs = event.occurredAtMs;
        assessment.totalHealthLoss += event.damageAmount;
        assessment.totalAbsorbed += event.periodicAbsorbedAmount;
        assessment.totalResisted +=
            static_cast<std::uint32_t>(event.periodicResistedAmount);
    }

    assessment.tickCount = addedTicks;
    assessment.lastTickAtMs = previousAtMs;
    assessment.complete = true;
    assessment.reason = PeriodicDamageObservationReason::None;
    return true;
}
} // namespace PartyBotEngine

#endif
