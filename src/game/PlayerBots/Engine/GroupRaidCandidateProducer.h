#ifndef MANGOS_PARTYBOT_GROUP_RAID_CANDIDATE_PRODUCER_H
#define MANGOS_PARTYBOT_GROUP_RAID_CANDIDATE_PRODUCER_H
#include "GroupRaidAssignmentTypes.h"
#include "GroupRaidObservationTypes.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <tuple>
#include <vector>
namespace PartyBotEngine {
namespace GroupRaid {
enum class CandidateProductionResult : std::uint8_t
{
    Produced, NoCandidates, IncompleteObservation, InvalidObservation
};
struct GroupRaidCandidateBatch
{
    GroupIdentity group;
    MembershipGeneration membership;
    ObservationEpoch epoch;
    std::uint32_t observedBotMembers = 0;
    std::uint32_t eligibleBotMembers = 0;
    std::uint32_t sourcePartitionCount = 0;
    std::uint32_t uniqueSlotCount = 0;
    std::uint32_t crossPartitionContentionSlots = 0;
    std::uint32_t observedHealerBots = 0;
    std::uint32_t eligibleHealerBots = 0;
    std::uint32_t healCandidateCount = 0;
    std::uint32_t uniqueHealTargetCount = 0;
    std::uint32_t objectiveCandidateCount = 0;
    std::vector<AssignmentCandidate> candidates;
    bool IsFor(GroupRaidObservation const& observation) const
    {
        return group == observation.group &&
            membership == observation.membership && epoch == observation.epoch;
    }
};
using CandidatePartitionKey =
    std::tuple<std::uint32_t, std::uint32_t, std::uint64_t>;
// First narrow producer slice: each active Bot's observed victim contributes an
// AddOwnership proposal. All Map partitions are read before global arbitration.
// The producer does not resolve Core pointers and does not execute any action.
inline CandidateProductionResult BuildGroupRaidCandidateBatch(
    GroupRaidObservation const& observation,
    std::uint32_t nowMs,
    std::uint32_t leaseDurationMs,
    GroupRaidCandidateBatch& output)
{
    output = GroupRaidCandidateBatch();
    if (!observation.group.IsValid() || !observation.membership.IsValid() ||
        !observation.epoch.IsValid() || observation.members.empty() ||
        observation.members.size() > MaxGroupRaidMembers ||
        !IsValidGroupRosterType(observation.rosterType) ||
        observation.rosterType == GroupRosterType::Unknown ||
        !IsValidObservationCompleteness(observation.completeness))
        return CandidateProductionResult::InvalidObservation;
    output.group = observation.group;
    output.membership = observation.membership;
    output.epoch = observation.epoch;
    if (observation.completeness != ObservationCompleteness::Complete)
        return CandidateProductionResult::IncompleteObservation;
    if (!leaseDurationMs || leaseDurationMs >= 0x80000000u)
        return CandidateProductionResult::InvalidObservation;
    std::set<CandidatePartitionKey> sourcePartitions;
    std::map<AssignmentSlot, std::set<CandidatePartitionKey>> slotPartitions;
    for (GroupRaidObservationMember const& member : observation.members)
    {
        if (member.rosterMember.participantKind != GroupParticipantKind::Bot)
            continue;
        ++output.observedBotMembers;
        if (member.completeness != ObservationCompleteness::Complete ||
            !member.hasMapObservation || !member.partition.IsValid() ||
            !member.mapObservation.IsValid() ||
            member.mapObservation.memberGuid != member.rosterMember.guid)
            return CandidateProductionResult::InvalidObservation;
        std::uint32_t const requiredFields = MemberFieldCombat | MemberFieldTarget;
        if ((member.mapObservation.validFields & requiredFields) != requiredFields)
            continue;
        if (!member.mapObservation.alive || !member.mapObservation.inCombat ||
            !member.mapObservation.victimGuid)
            continue;
        AssignmentCandidate candidate;
        candidate.slot.responsibility = AssignmentResponsibility::AddOwnership;
        candidate.slot.subjectGuid = member.mapObservation.victimGuid;
        candidate.slot.discriminator = 0;
        candidate.ownerGuid = member.rosterMember.guid;
        candidate.ownerBinding = member.mapObservation.bindingGeneration;
        candidate.priority = 100u;
        candidate.hasExpiry = true;
        candidate.expiresAtMs = nowMs + leaseDurationMs;
        if (!candidate.ownerBinding.IsValid() || !candidate.ownerGuid)
            return CandidateProductionResult::InvalidObservation;
        CandidatePartitionKey const key(
            member.partition.mapId, member.partition.instanceId,
            member.partition.lifetimeGeneration);
        sourcePartitions.insert(key);
        slotPartitions[candidate.slot].insert(key);
        output.candidates.push_back(candidate);
        ++output.eligibleBotMembers;
    }
    output.sourcePartitionCount =
        static_cast<std::uint32_t>(sourcePartitions.size());
    output.uniqueSlotCount =
        static_cast<std::uint32_t>(slotPartitions.size());
    for (auto const& slot : slotPartitions)
        if (slot.second.size() > 1u)
            ++output.crossPartitionContentionSlots;
    return output.candidates.empty()
        ? CandidateProductionResult::NoCandidates
        : CandidateProductionResult::Produced;
}

struct HealCoverageNeed
{
    Guid targetGuid = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint64_t mapLifetimeGeneration = 0;
    std::uint32_t maxHealth = 0;
    std::uint32_t remaining = 0;
};

inline std::uint64_t AddHealCredit(
    std::uint64_t total, std::uint32_t amount)
{
    return total + static_cast<std::uint64_t>(amount);
}

inline MapMemberDirectHealSpellProfile const* SelectGroupHealProfile(
    MapMemberObservation const& healer, std::uint32_t uncovered)
{
    MapMemberDirectHealSpellProfile const* best = nullptr;
    for (MapMemberDirectHealSpellProfile const& profile :
             healer.directHealSpellProfiles)
    {
        if (!profile.IsValid() || !profile.supportedSingleTargetDirect ||
            profile.manaCost > healer.power)
            continue;
        if (!best)
        {
            best = &profile;
            continue;
        }

        bool const candidateCovers = profile.baseHealing >= uncovered;
        bool const bestCovers = best->baseHealing >= uncovered;
        bool better = candidateCovers != bestCovers
            ? candidateCovers
            : candidateCovers
                ? profile.baseHealing < best->baseHealing
                : profile.baseHealing > best->baseHealing;
        if (!better && profile.baseHealing == best->baseHealing)
            better = profile.manaCost < best->manaCost ||
                (profile.manaCost == best->manaCost &&
                 profile.spellId < best->spellId);
        if (better)
            best = &profile;
    }
    return best;
}

// Append additive Heal coverage proposals to the same complete Group-wide
// candidate batch used by AddOwnership. Each live healer Bot may receive at
// most one pending Heal responsibility in this observation epoch. Different
// healers use distinct stable roster-index slots, so a recipient may have
// multiple owners without becoming globally exclusive to one healer.
// The only addressed single-target direct-Heal adapter currently audited in
// PartyBotAI is the Priest adapter. Other classes may publish value-only
// profiles for diagnostics/future adapters but must not receive assignments.
static const std::uint8_t GroupHealAdapterClassPriest = 5u; // Vanilla CLASS_PRIEST

inline CandidateProductionResult AppendGroupRaidHealCandidates(
    GroupRaidObservation const& observation,
    std::vector<AuthorizedAssignment> const& activeHealAssignments,
    std::uint32_t nowMs,
    std::uint32_t leaseDurationMs,
    GroupRaidCandidateBatch& output)
{
    if (!output.IsFor(observation) ||
        observation.completeness != ObservationCompleteness::Complete ||
        !observation.group.IsValid() || !observation.membership.IsValid() ||
        !observation.epoch.IsValid() || observation.members.empty() ||
        observation.members.size() > MaxGroupRaidMembers ||
        !leaseDurationMs || leaseDurationMs >= 0x80000000u)
        return CandidateProductionResult::InvalidObservation;

    std::vector<HealCoverageNeed> needs;
    needs.reserve(observation.members.size());
    for (std::size_t i = 0; i < observation.members.size(); ++i)
    {
        GroupRaidObservationMember const& member = observation.members[i];
        if (member.completeness != ObservationCompleteness::Complete ||
            !member.hasMapObservation || !member.partition.IsValid() ||
            !member.mapObservation.IsValid() ||
            member.mapObservation.memberGuid != member.rosterMember.guid ||
            (i && observation.members[i - 1].rosterMember.guid >=
                member.rosterMember.guid))
            return CandidateProductionResult::InvalidObservation;

        MapMemberObservation const& mapMember = member.mapObservation;
        if (!(mapMember.validFields & MemberFieldHealthResources) ||
            !mapMember.alive || mapMember.health >= mapMember.maxHealth)
            continue;

        std::uint64_t incoming = 0;
        if (mapMember.validFields & MemberFieldIncomingHealCredit)
        {
            incoming = AddHealCredit(incoming,
                mapMember.periodicHealRemainingAmount);
            incoming = AddHealCredit(incoming,
                mapMember.allSchoolAbsorbRemainingAmount);
        }
        std::uint32_t const missing = mapMember.maxHealth - mapMember.health;
        std::uint32_t const credited = static_cast<std::uint32_t>(
            std::min<std::uint64_t>(missing, incoming));
        HealCoverageNeed need;
        need.targetGuid = member.rosterMember.guid;
        need.mapId = member.partition.mapId;
        need.instanceId = member.partition.instanceId;
        need.mapLifetimeGeneration = member.partition.lifetimeGeneration;
        need.maxHealth = mapMember.maxHealth;
        need.remaining = missing - credited;
        needs.push_back(need);
    }

    // Only non-Engine in-flight casts are independent incoming credit.
    // Engine-owned casts are represented by their active global assignment
    // below; counting both would double-reserve the same heal.
    for (GroupRaidObservationMember const& caster : observation.members)
    {
        if (!caster.hasMapObservation ||
            caster.completeness != ObservationCompleteness::Complete)
            continue;
        MapMemberObservation const& mapCaster = caster.mapObservation;
        if (!(mapCaster.validFields & MemberFieldInFlightHeal) ||
            !mapCaster.alive || mapCaster.inFlightHealEngineAction ||
            !mapCaster.inFlightHealTargetGuid || !mapCaster.inFlightHealAmount)
            continue;
        for (HealCoverageNeed& need : needs)
            if (need.targetGuid == mapCaster.inFlightHealTargetGuid &&
                need.mapId == caster.partition.mapId &&
                need.instanceId == caster.partition.instanceId &&
                need.mapLifetimeGeneration == caster.partition.lifetimeGeneration)
            {
                std::uint32_t const credited = static_cast<std::uint32_t>(
                    std::min<std::uint64_t>(need.remaining,
                        mapCaster.inFlightHealAmount));
                need.remaining -= credited;
                break;
            }
    }

    std::set<Guid> busyHealers;
    for (AuthorizedAssignment const& assignment : activeHealAssignments)
    {
        if (assignment.slot.responsibility != AssignmentResponsibility::Healer ||
            assignment.lifecycle.group != observation.group ||
            assignment.lifecycle.membership != observation.membership ||
            !IsActiveAssignmentState(assignment.lifecycle.state) ||
            !assignment.lifecycle.ownerGuid || !assignment.ownerBinding.IsValid() ||
            !assignment.slot.subjectGuid || !assignment.healSpellId ||
            !assignment.healCoverageAmount ||
            (assignment.lifecycle.hasExpiry &&
             AssignmentDeadlineReached(nowMs, assignment.lifecycle.expiresAtMs)))
            return CandidateProductionResult::InvalidObservation;

        GroupRaidObservationMember const* owner = nullptr;
        GroupRaidObservationMember const* target = nullptr;
        for (GroupRaidObservationMember const& member : observation.members)
        {
            if (member.rosterMember.guid == assignment.lifecycle.ownerGuid)
                owner = &member;
            if (member.rosterMember.guid == assignment.slot.subjectGuid)
                target = &member;
        }
        if (!owner || !target || !owner->hasMapObservation ||
            !target->hasMapObservation ||
            owner->partition.mapId != target->partition.mapId ||
            owner->partition.instanceId != target->partition.instanceId ||
            owner->partition.lifetimeGeneration !=
                target->partition.lifetimeGeneration ||
            owner->completeness != ObservationCompleteness::Complete ||
            owner->rosterMember.participantKind != GroupParticipantKind::Bot ||
            owner->mapObservation.bindingGeneration != assignment.ownerBinding ||
            !owner->mapObservation.alive || !owner->mapObservation.isHealerBot ||
            !(owner->mapObservation.validFields & MemberFieldHealSpellProfiles))
            continue;

        bool hasSpell = false;
        for (MapMemberDirectHealSpellProfile const& profile :
                 owner->mapObservation.directHealSpellProfiles)
            if (profile.spellId == assignment.healSpellId &&
                profile.supportedSingleTargetDirect && profile.IsValid())
            {
                hasSpell = true;
                break;
            }
        if (!hasSpell)
            continue;

        busyHealers.insert(assignment.lifecycle.ownerGuid);
        for (HealCoverageNeed& need : needs)
            if (need.targetGuid == assignment.slot.subjectGuid)
            {
                std::uint32_t const credited = static_cast<std::uint32_t>(
                    std::min<std::uint64_t>(need.remaining,
                        assignment.healCoverageAmount));
                need.remaining -= credited;
                break;
            }
    }

    std::vector<AssignmentCandidate> healCandidates;
    std::set<Guid> healTargets;
    for (std::size_t i = 0; i < observation.members.size(); ++i)
    {
        GroupRaidObservationMember const& healer = observation.members[i];
        if (healer.rosterMember.participantKind != GroupParticipantKind::Bot)
            continue;
        if (healer.mapObservation.isHealerBot)
            ++output.observedHealerBots;
        MapMemberObservation const& mapHealer = healer.mapObservation;
        std::uint32_t const requiredFields =
            MemberFieldHealerIdentity | MemberFieldHealSpellProfiles |
            MemberFieldHealthResources;
        if (healer.completeness != ObservationCompleteness::Complete ||
            !healer.hasMapObservation || !mapHealer.alive ||
            !mapHealer.isHealerBot ||
            mapHealer.classId != GroupHealAdapterClassPriest ||
            (mapHealer.validFields & requiredFields) != requiredFields ||
            !mapHealer.bindingGeneration.IsValid() ||
            busyHealers.find(healer.rosterMember.guid) != busyHealers.end())
            continue;

        MapMemberDirectHealSpellProfile const* profile = nullptr;
        std::uint32_t const rosterSlot = static_cast<std::uint32_t>(i);
        HealCoverageNeed* bestNeed = nullptr;
        std::uint64_t bestPriority = 0;
        for (HealCoverageNeed& need : needs)
        {
            if (!need.remaining ||
                need.mapId != healer.partition.mapId ||
                need.instanceId != healer.partition.instanceId ||
                need.mapLifetimeGeneration != healer.partition.lifetimeGeneration)
                continue;
            std::uint64_t const priority =
                static_cast<std::uint64_t>(need.remaining) * 1000000u /
                need.maxHealth;
            if (!bestNeed || priority > bestPriority ||
                (priority == bestPriority && need.targetGuid < bestNeed->targetGuid))
            {
                bestNeed = &need;
                bestPriority = priority;
            }
        }
        if (!bestNeed)
            continue;

        profile = SelectGroupHealProfile(mapHealer, bestNeed->remaining);
        if (!profile)
            continue;
        ++output.eligibleHealerBots;

        AssignmentCandidate candidate;
        candidate.slot.responsibility = AssignmentResponsibility::Healer;
        candidate.slot.subjectGuid = bestNeed->targetGuid;
        candidate.slot.discriminator = rosterSlot;
        candidate.ownerGuid = healer.rosterMember.guid;
        candidate.ownerBinding = mapHealer.bindingGeneration;
        candidate.priority = static_cast<std::uint32_t>(
            std::min<std::uint64_t>(bestPriority,
                std::numeric_limits<std::uint32_t>::max()));
        candidate.hasExpiry = true;
        candidate.expiresAtMs = nowMs + leaseDurationMs;
        candidate.healSpellId = profile->spellId;
        candidate.healCoverageAmount = std::min(
            profile->baseHealing, bestNeed->remaining);
        candidate.healManaCost = profile->manaCost;
        candidate.healCastTimeMs = profile->castTimeMs;
        if (!candidate.ownerGuid || !candidate.ownerBinding.IsValid() ||
            !candidate.slot.subjectGuid || !candidate.healCoverageAmount)
            return CandidateProductionResult::InvalidObservation;

        bestNeed->remaining -= candidate.healCoverageAmount;
        healTargets.insert(bestNeed->targetGuid);
        healCandidates.push_back(candidate);
        busyHealers.insert(candidate.ownerGuid);
    }

    output.healCandidateCount +=
        static_cast<std::uint32_t>(healCandidates.size());
    output.uniqueHealTargetCount +=
        static_cast<std::uint32_t>(healTargets.size());
    output.candidates.insert(output.candidates.end(),
        healCandidates.begin(), healCandidates.end());
    return healCandidates.empty()
        ? CandidateProductionResult::NoCandidates
        : CandidateProductionResult::Produced;
}
// Objective matching uses the same complete Group observation for every Bot.
// Partial spell inventories prove presence only; omitted spells are not negative.
inline bool GroupRaidObjectiveMemberHasCapabilities(GroupRaidObservationMember const& member,
                                                     EncounterObjectiveCandidate const& objective)
{
    if (member.rosterMember.participantKind != GroupParticipantKind::Bot ||
        (objective.successEvidence.kind == EncounterObjectiveEvidenceKind::ObservedSpellAction &&
         objective.successEvidence.actorGuid &&
         member.rosterMember.guid != objective.successEvidence.actorGuid) ||
        member.completeness != ObservationCompleteness::Complete ||
        !member.hasMapObservation || !member.partition.IsValid() ||
        !member.mapObservation.IsValid() ||
        member.mapObservation.memberGuid != member.rosterMember.guid ||
        !member.mapObservation.alive || !member.mapObservation.bindingGeneration.IsValid()) return false;
    MapMemberObservation const& mapMember = member.mapObservation;
    if (objective.eligibleRoleMask &&
        (!(mapMember.validFields & MemberFieldEncounterCapabilities) ||
         mapMember.encounterCapabilities.roleCompleteness == ObservationCompleteness::Unknown ||
         !(mapMember.encounterCapabilities.roleMask & objective.eligibleRoleMask))) return false;
    if (objective.eligibleClassMask)
    {
        if (!(mapMember.validFields & MemberFieldClassIdentity) || !mapMember.classId || mapMember.classId > 32u) return false;
        std::uint32_t const bit = std::uint32_t(1u) << (mapMember.classId - 1u);
        if (!(objective.eligibleClassMask & bit)) return false;
    }
    if (!objective.requiredSpellIds.empty())
    {
        if (!(mapMember.validFields & MemberFieldEncounterCapabilities) ||
            mapMember.encounterCapabilities.spellCompleteness == ObservationCompleteness::Unknown) return false;
        for (std::uint32_t id : objective.requiredSpellIds)
            if (!std::binary_search(mapMember.encounterCapabilities.knownSpellIds.begin(),
                                    mapMember.encounterCapabilities.knownSpellIds.end(), id)) return false;
    }
    return true;
}

// Produce typed objective seats in the same Group-wide candidate batch.
// Active seats plus eligible unassigned Bots must meet requiredActorCount
// before any new seat is proposed; no action or settlement occurs here.
inline CandidateProductionResult AppendGroupRaidObjectiveCandidates(
    GroupRaidObservation const& observation,
    std::vector<EncounterObjectiveCandidate> const& objectives,
    std::vector<AuthorizedAssignment> const& activeObjectiveAssignments,
    std::uint32_t nowMs, std::uint32_t leaseDurationMs, GroupRaidCandidateBatch& output)
{
    if (!output.IsFor(observation) || observation.completeness != ObservationCompleteness::Complete ||
        !observation.group.IsValid() || !observation.membership.IsValid() || !observation.epoch.IsValid() ||
        observation.members.empty() || observation.members.size() > MaxGroupRaidMembers ||
        objectives.size() > MaxEncounterObjectivesPerGroup || !leaseDurationMs || leaseDurationMs >= 0x80000000u)
        return CandidateProductionResult::InvalidObservation;
    std::set<EncounterObjectiveIdentity> seen;
    std::vector<AssignmentCandidate> generated;
    for (EncounterObjectiveCandidate const& objective : objectives)
    {
        if (!objective.IsValid() || objective.identity.encounter.group != observation.group ||
            objective.sourceObservationEpoch != observation.epoch || objective.IsExpired(nowMs) ||
            !seen.insert(objective.identity).second) return CandidateProductionResult::InvalidObservation;
        std::uint32_t leaseMs = leaseDurationMs;
        if (objective.hasDeadline)
        {
            std::uint32_t const remaining = objective.deadlineAtMs - nowMs;
            if (remaining >= 0x80000000u) return CandidateProductionResult::InvalidObservation;
            leaseMs = std::min(leaseMs, remaining);
            if (!leaseMs) return CandidateProductionResult::InvalidObservation;
        }
        AssignmentResponsibility const responsibility =
            objective.assignmentKind == EncounterObjectiveAssignmentKind::EncounterMechanic
                ? AssignmentResponsibility::EncounterMechanic : AssignmentResponsibility::WorldInteraction;
        std::set<Guid> owners;
        std::set<std::uint32_t> seats;
        for (AuthorizedAssignment const& a : activeObjectiveAssignments)
        {
            if (!a.hasObjective && !a.slot.hasObjective) continue;
            if (a.hasObjective != a.slot.hasObjective || !a.lifecycle.hasObjective ||
                a.lifecycle.objective != a.slot.objective || a.objective.identity != a.slot.objective)
                return CandidateProductionResult::InvalidObservation;
            if (a.lifecycle.group != observation.group || a.lifecycle.membership != observation.membership ||
                !IsActiveAssignmentState(a.lifecycle.state) || a.lifecycle.objective != objective.identity) continue;
            if (!SameEncounterObjectiveDefinition(a.objective, objective) ||
                a.slot.subjectGuid != objective.subjectGuid || a.slot.responsibility != responsibility ||
                a.slot.discriminator >= objective.maximumActorCount || !a.lifecycle.ownerGuid ||
                !a.ownerBinding.IsValid() || !a.lifecycle.IsValid() ||
                !a.slot.IsValid() || !a.objective.IsValid())
                return CandidateProductionResult::InvalidObservation;
            auto const activeOwner = std::find_if(observation.members.begin(), observation.members.end(),
                [&a](GroupRaidObservationMember const& member)
                { return member.rosterMember.guid == a.lifecycle.ownerGuid; });
            if (activeOwner == observation.members.end() ||
                activeOwner->mapObservation.bindingGeneration != a.ownerBinding ||
                !GroupRaidObjectiveMemberHasCapabilities(*activeOwner, objective) ||
                !owners.insert(a.lifecycle.ownerGuid).second ||
                !seats.insert(a.slot.discriminator).second)
                return CandidateProductionResult::InvalidObservation;
        }
        struct Owner { Guid guid = 0; MemberBindingGeneration binding; };
        std::vector<Owner> eligible;
        for (GroupRaidObservationMember const& m : observation.members)
        {
            if (!GroupRaidObjectiveMemberHasCapabilities(m, objective) || owners.count(m.rosterMember.guid)) continue;
            Owner owner; owner.guid = m.rosterMember.guid; owner.binding = m.mapObservation.bindingGeneration;
            eligible.push_back(owner);
        }
        std::sort(eligible.begin(), eligible.end(), [](Owner const& a, Owner const& b) { return a.guid < b.guid; });
        if (owners.size() + eligible.size() < objective.requiredActorCount) continue;
        std::uint32_t seat = 0;
        for (Owner const& owner : eligible)
        {
            while (seat < objective.maximumActorCount && seats.count(seat)) ++seat;
            if (seat >= objective.maximumActorCount) break;
            AssignmentCandidate c;
            c.slot.responsibility = responsibility; c.slot.subjectGuid = objective.subjectGuid;
            c.slot.discriminator = seat; c.slot.hasObjective = true; c.slot.objective = objective.identity;
            c.ownerGuid = owner.guid; c.ownerBinding = owner.binding; c.priority = objective.priority;
            c.hasExpiry = true; c.expiresAtMs = nowMs + leaseMs;
            c.hasObjective = true; c.objective = objective;
            if (!c.ownerGuid || !c.ownerBinding.IsValid() || !c.slot.IsValid() || !c.objective.IsValid())
                return CandidateProductionResult::InvalidObservation;
            generated.push_back(c); owners.insert(owner.guid); seats.insert(seat++);
            if (owners.size() >= objective.maximumActorCount) break;
        }
    }
    output.objectiveCandidateCount += static_cast<std::uint32_t>(generated.size());
    output.candidates.insert(output.candidates.end(), generated.begin(), generated.end());
    return generated.empty() ? CandidateProductionResult::NoCandidates : CandidateProductionResult::Produced;
}

} // namespace GroupRaid
} // namespace PartyBotEngine
#endif
