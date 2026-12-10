#ifndef MANGOS_PARTYBOT_GROUP_RAID_CANDIDATE_PRODUCER_H
#define MANGOS_PARTYBOT_GROUP_RAID_CANDIDATE_PRODUCER_H
#include "GroupRaidAssignmentAuthority.h"
#include <cstdint>
#include <map>
#include <set>
#include <tuple>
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
} // namespace GroupRaid
} // namespace PartyBotEngine
#endif
