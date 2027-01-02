#ifndef MANGOS_PARTYBOT_MANDOKIR_WATCH_PROVIDER_H
#define MANGOS_PARTYBOT_MANDOKIR_WATCH_PROVIDER_H

#include "../../PartySnapshot.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine {
namespace EncounterContent {
namespace ZulGurub {

struct MandokirWatchKnowledge
{
    static std::uint32_t const WatchAuraSpellId = 24314u;
    static std::uint32_t const FearAuraSpellId = 19134u;
    static std::uint32_t const MandokirCreatureEntry = 11382u;
    static std::uint32_t const NormalMoveRadiusYards = 2u;
    static std::uint32_t const FearMoveRadiusYards = 8u;
    static std::uint32_t const MaxObservationAgeMs = 5000u;
    static std::uint32_t const MissingAuraObservationLeaseMs = 1000u;
    static std::size_t const MaxTrackedActors = 40u;
};

class MandokirWatchProvider
{
public:
    void Reset()
    {
        m_encounterId = 0;
        m_watchStates.clear();
    }

    bool Build(PartySnapshot const& snapshot, std::uint64_t encounterId,
               std::uint32_t nowMs, HardActionConstraintSet& constraints)
    {
        constraints = HardActionConstraintSet();
        if (!encounterId)
        {
            Reset();
            return snapshot.epoch != 0;
        }
        if (!snapshot.epoch || !snapshot.groupId ||
            !snapshot.groupIdentity.IsValid())
            return false;
        if (m_encounterId != encounterId)
        {
            Reset();
            m_encounterId = encounterId;
        }
        if (!IsMandokirRelevant(snapshot))
        {
            Reset();
            return true;
        }

        constraints.snapshotEpoch = snapshot.epoch;
        bool globalPartial = false;
        GroupRaid::GroupRaidObservation const* observation =
            snapshot.hasGroupRaidObservation
                ? &snapshot.groupRaidObservation : nullptr;
        GroupRaid::GroupRaidObservationPartition const* localPartition = nullptr;
        std::size_t localPartitionMatches = 0;

        if (!observation ||
            observation->group.coreGroupId != snapshot.groupIdentity.coreGroupId ||
            observation->group.generation != snapshot.groupIdentity.generation ||
            !observation->membership.IsValid() ||
            !observation->epoch.IsValid())
            globalPartial = true;
        if (!globalPartial)
            for (GroupRaid::GroupRaidObservationPartition const& partition :
                 observation->partitions)
                if (partition.partition.mapId == snapshot.mapId &&
                    partition.partition.instanceId == snapshot.instanceId)
                {
                    localPartition = &partition;
                    ++localPartitionMatches;
                }

        std::uint32_t sourceAgeMs = 0;
        bool const localPartitionFresh =
            !globalPartial && localPartitionMatches == 1 && localPartition &&
            localPartition->partition.IsValid() && localPartition->epoch.IsValid() &&
            localPartition->fresh && localPartition->usable &&
            localPartition->completeness == GroupRaid::ObservationCompleteness::Complete &&
            GroupRaid::ObservationSampleIsNotOlder(nowMs, localPartition->sampledAtMs) &&
            (sourceAgeMs = static_cast<std::uint32_t>(
                nowMs - localPartition->sampledAtMs)) <=
                    MandokirWatchKnowledge::MaxObservationAgeMs;
        if (!localPartitionFresh)
            globalPartial = true;

        std::vector<Guid> localActors;
        std::vector<Guid> incompleteActors;
        std::size_t localObservationCount = 0;
        if (localPartitionFresh && observation)
        {
            for (GroupRaid::GroupRaidObservationMember const& member :
                 observation->members)
            {
                if (member.partition.mapId != snapshot.mapId ||
                    member.partition.instanceId != snapshot.instanceId)
                    continue;
                ++localObservationCount;
                Guid const actorGuid = member.rosterMember.guid;
                if (actorGuid)
                    localActors.push_back(actorGuid);
                if (!actorGuid)
                {
                    globalPartial = true;
                    continue;
                }
                if (!member.hasMapObservation ||
                    member.mapObservation.memberGuid != actorGuid ||
                    !member.mapObservation.IsValid())
                {
                    AddUnique(incompleteActors, actorGuid);
                    continue;
                }

                GroupRaid::MapMemberObservation const& values = member.mapObservation;
                bool const auraFieldPresent =
                    (values.validFields & GroupRaid::MemberFieldAuras) != 0;
                bool const auraComplete = values.HasCompleteAuraList();
                if (!auraFieldPresent || !auraComplete)
                    AddUnique(incompleteActors, actorGuid);
                if (!auraFieldPresent)
                    continue;

                GroupRaid::MapMemberAuraObservation const* watchAura = nullptr;
                std::size_t watchAuraCount = 0;
                for (GroupRaid::MapMemberAuraObservation const& aura : values.auras)
                    if (aura.spellId == MandokirWatchKnowledge::WatchAuraSpellId)
                    {
                        watchAura = &aura;
                        ++watchAuraCount;
                    }
                if (!watchAuraCount)
                {
                    if (auraComplete)
                        EraseActor(actorGuid);
                    continue;
                }
                if (watchAuraCount != 1 || !watchAura->casterGuid)
                    AddUnique(incompleteActors, actorGuid);

                WatchState* state = FindOrCreateActor(actorGuid);
                if (!state)
                {
                    globalPartial = true;
                    continue;
                }
                Guid const bossGuid =
                    watchAuraCount == 1 ? watchAura->casterGuid : 0;
                if (state->bossGuid && bossGuid && state->bossGuid != bossGuid)
                {
                    state->hasAnchor = false;
                    state->fearAnchorEstablished = false;
                }
                state->bossGuid = bossGuid;
                state->observedAtMs = nowMs;
                state->lifetimeMs =
                    watchAura->remainingTimeKnown && watchAura->remainingMs
                    ? std::min<std::uint32_t>(
                        watchAura->remainingMs,
                        MaxHardActionConstraintLifetimeMs)
                    : MandokirWatchKnowledge::MissingAuraObservationLeaseMs;

                bool fearForWatchedBoss = false;
                bool anyFearAura = false;
                for (GroupRaid::MapMemberAuraObservation const& aura : values.auras)
                    if (aura.spellId == MandokirWatchKnowledge::FearAuraSpellId)
                    {
                        anyFearAura = true;
                        if (bossGuid && aura.casterGuid == bossGuid)
                            fearForWatchedBoss = true;
                    }

                bool const positionKnown =
                    (values.validFields & GroupRaid::MemberFieldPosition) != 0 &&
                    std::isfinite(values.x) && std::isfinite(values.y);
                if (fearForWatchedBoss)
                {
                    if (positionKnown)
                    {
                        state->anchorX = values.x;
                        state->anchorY = values.y;
                        state->radiusYards = static_cast<float>(
                            MandokirWatchKnowledge::FearMoveRadiusYards);
                        state->hasAnchor = true;
                        state->fearAnchorEstablished = true;
                    }
                    else
                        AddUnique(incompleteActors, actorGuid);
                }
                else if (state->fearAnchorEstablished && state->hasAnchor)
                    state->radiusYards = static_cast<float>(
                        MandokirWatchKnowledge::NormalMoveRadiusYards);
                else
                {
                    // The exact Aura-application anchor is not player-observable.
                    // Suppress controlled movement until observed Fear supplies one.
                    state->hasAnchor = false;
                    state->radiusYards = 0.0f;
                    if (anyFearAura)
                        AddUnique(incompleteActors, actorGuid);
                }
            }

            if (localObservationCount != localPartition->memberCount)
                globalPartial = true;
            if (!globalPartial)
                m_watchStates.erase(
                    std::remove_if(m_watchStates.begin(), m_watchStates.end(),
                        [&localActors](WatchState const& state)
                        {
                            return std::find(localActors.begin(), localActors.end(),
                                             state.actorGuid) == localActors.end();
                        }),
                    m_watchStates.end());
        }

        m_watchStates.erase(
            std::remove_if(m_watchStates.begin(), m_watchStates.end(),
                [nowMs](WatchState const& state)
                {
                    return !state.lifetimeMs ||
                        static_cast<std::uint32_t>(
                            nowMs - state.observedAtMs) >= state.lifetimeMs;
                }),
            m_watchStates.end());

        for (WatchState const& state : m_watchStates)
        {
            if (!state.actorGuid || state.encounterId != encounterId ||
                !state.lifetimeMs ||
                state.lifetimeMs > MaxHardActionConstraintLifetimeMs)
            {
                globalPartial = true;
                continue;
            }

            if (state.bossGuid)
            {
                HardActionConstraint noAutoAttackAgainstBoss;
                noAutoAttackAgainstBoss.actorGuid = state.actorGuid;
                noAutoAttackAgainstBoss.referenceGuid = state.bossGuid;
                noAutoAttackAgainstBoss.encounterId = encounterId;
                noAutoAttackAgainstBoss.observedAtMs = state.observedAtMs;
                noAutoAttackAgainstBoss.lifetimeMs = state.lifetimeMs;
                noAutoAttackAgainstBoss.kind =
                    HardActionConstraintKind::NoAutoAttackAgainst;
                constraints.constraints.push_back(noAutoAttackAgainstBoss);

                // Predicted impact for the Bot's next action, never hidden
                // current ThreatManager state or a script-captured baseline.
                HardActionConstraint noThreatIncrease;
                noThreatIncrease.actorGuid = state.actorGuid;
                noThreatIncrease.referenceGuid = state.bossGuid;
                noThreatIncrease.encounterId = encounterId;
                noThreatIncrease.observedAtMs = state.observedAtMs;
                noThreatIncrease.lifetimeMs = state.lifetimeMs;
                noThreatIncrease.kind =
                    HardActionConstraintKind::NoThreatIncreaseAgainst;
                constraints.constraints.push_back(noThreatIncrease);
            }
            else
                AddUnique(incompleteActors, state.actorGuid);

            HardActionConstraint movement;
            movement.actorGuid = state.actorGuid;
            movement.encounterId = encounterId;
            movement.observedAtMs = state.observedAtMs;
            movement.lifetimeMs = state.lifetimeMs;
            if (state.hasAnchor)
            {
                movement.kind = HardActionConstraintKind::StayWithinRadius2D;
                movement.anchorX = state.anchorX;
                movement.anchorY = state.anchorY;
                movement.radiusYards = state.radiusYards;
            }
            else
                movement.kind = HardActionConstraintKind::NoMovement;
            constraints.constraints.push_back(movement);
        }

        if (constraints.constraints.size() > MaxHardActionConstraints)
        {
            constraints.constraints.clear();
            globalPartial = true;
        }
        if (globalPartial)
        {
            constraints.coverage = HardActionConstraintCoverage::Partial;
            constraints.incompleteActorGuids.clear();
        }
        else if (!incompleteActors.empty())
        {
            constraints.coverage = HardActionConstraintCoverage::Partial;
            constraints.incompleteActorGuids.swap(incompleteActors);
        }
        else
            constraints.coverage = HardActionConstraintCoverage::Complete;

        return constraints.IsValidForSnapshot(snapshot.epoch);
    }

private:
    struct WatchState
    {
        Guid actorGuid = 0;
        Guid bossGuid = 0;
        std::uint64_t encounterId = 0;
        std::uint32_t observedAtMs = 0;
        std::uint32_t lifetimeMs = 0;
        float anchorX = 0.0f;
        float anchorY = 0.0f;
        float radiusYards = 0.0f;
        bool hasAnchor = false;
        bool fearAnchorEstablished = false;
    };

    static void AddUnique(std::vector<Guid>& values, Guid guid)
    {
        if (guid && std::find(values.begin(), values.end(), guid) == values.end())
            values.push_back(guid);
    }

    bool IsMandokirRelevant(PartySnapshot const& snapshot) const
    {
        for (HostileSnapshot const& hostile : snapshot.hostiles)
            if (hostile.guid &&
                hostile.entry == MandokirWatchKnowledge::MandokirCreatureEntry &&
                hostile.alive)
                return true;
        if (!snapshot.hasGroupRaidObservation)
            return false;
        for (GroupRaid::GroupRaidObservationMember const& member :
             snapshot.groupRaidObservation.members)
            if (member.hasMapObservation)
                for (GroupRaid::MapMemberAuraObservation const& aura :
                     member.mapObservation.auras)
                    if (aura.spellId == MandokirWatchKnowledge::WatchAuraSpellId)
                        return true;
        return false;
    }

    WatchState* FindOrCreateActor(Guid actorGuid)
    {
        for (WatchState& state : m_watchStates)
            if (state.actorGuid == actorGuid && state.encounterId == m_encounterId)
                return &state;
        if (!actorGuid ||
            m_watchStates.size() >= MandokirWatchKnowledge::MaxTrackedActors)
            return nullptr;
        WatchState state;
        state.actorGuid = actorGuid;
        state.encounterId = m_encounterId;
        m_watchStates.push_back(state);
        return &m_watchStates.back();
    }

    void EraseActor(Guid actorGuid)
    {
        m_watchStates.erase(
            std::remove_if(m_watchStates.begin(), m_watchStates.end(),
                [actorGuid](WatchState const& state)
                {
                    return state.actorGuid == actorGuid;
                }),
            m_watchStates.end());
    }

    std::uint64_t m_encounterId = 0;
    std::vector<WatchState> m_watchStates;
};

} // namespace ZulGurub
} // namespace EncounterContent
} // namespace PartyBotEngine

#endif
