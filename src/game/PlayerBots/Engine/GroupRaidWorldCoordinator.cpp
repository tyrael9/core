#include "GroupRaidWorldCoordinator.h"

#include "GroupRosterRegistry.h"
#include "MapMemberPartitionRegistry.h"
#include "GroupRaidObservationRegistry.h"
#include "GroupRaidAssignmentAuthority.h"
#include "GroupRaidCandidateProducer.h"

#include <memory>
#include <vector>

namespace PartyBotEngine
{
namespace GroupRaid
{

void ProcessGroupRaidWorldFrame(
    std::uint32_t observationSampledAtMs,
    std::uint32_t arbitrationNowMs)
{
    // The World thread is the single reduction/publication point after every
    // Map partition has finished its current observation tick.
    std::vector<GroupRosterCursor> currentGroupRosters;
    GroupRosterRegistry::Instance().CopyAllCurrentComplete(currentGroupRosters);

    GroupRaidObservationRegistry& groupObservationRegistry =
        GroupRaidObservationRegistry::Instance();
    groupObservationRegistry.BeginFrame();
    for (GroupRosterCursor const& roster : currentGroupRosters)
    {
        std::vector<MapMemberPartitionCursor> partitions;
        MapMemberPartitionRegistry::Instance().CopyPartitionsForGroup(
            roster.group, partitions);
        groupObservationRegistry.ReduceAndPublish(
            roster, partitions, observationSampledAtMs,
            GroupRaidObservationRegistry::DefaultMaxSourceAgeMs,
            GroupRaidObservationRegistry::DefaultMaxSampleSkewMs);
    }
    groupObservationRegistry.EndFrame();

    // One World-thread producer builds one complete candidate batch from all
    // Map partitions and submits it once to the process-wide Group authority.
    // No Map or subgroup owns an independent planner or arbitration namespace.
    std::vector<GroupIdentity> activeGroupIdentities;
    activeGroupIdentities.reserve(currentGroupRosters.size());
    GroupRaidAssignmentAuthorityRegistry& assignmentRegistry =
        GroupRaidAssignmentAuthorityRegistry::Instance();
    for (GroupRosterCursor const& roster : currentGroupRosters)
    {
        activeGroupIdentities.push_back(roster.group);
        std::shared_ptr<GroupRaidAssignmentAuthority> authority =
            assignmentRegistry.Acquire(roster.group);
        if (!authority)
            continue;

        GroupRaidObservation observation;
        if (!groupObservationRegistry.CopyCurrent(
                roster.group, roster.membership, arbitrationNowMs,
                GroupRaidObservationRegistry::DefaultMaxSourceAgeMs,
                observation))
            continue;

        AuthorityResult const published = authority->PublishObservation(observation);
        if (published != AuthorityResult::Accepted)
            continue; // Partial/Unknown closes and cancels the gate.

        GroupRaidCandidateBatch batch;
        CandidateProductionResult const produced =
            BuildGroupRaidCandidateBatch(
                observation, arbitrationNowMs, 5000u, batch);
        if (produced != CandidateProductionResult::Produced &&
            produced != CandidateProductionResult::NoCandidates)
            continue;

        // Include active Group-wide Heal reservations before deriving new
        // coverage. The same batch is arbitrated once across every Map.
        std::vector<AuthorizedAssignment> activeHealAssignments;
        if (!authority->CopyActiveHealAssignments(
                arbitrationNowMs, activeHealAssignments))
            continue;
        CandidateProductionResult const healProduced =
            AppendGroupRaidHealCandidates(
                observation, activeHealAssignments, arbitrationNowMs, 5000u, batch);
        if (healProduced != CandidateProductionResult::Produced &&
            healProduced != CandidateProductionResult::NoCandidates)
            continue;

        std::vector<AuthorizedAssignment> accepted;
        authority->Arbitrate(batch.candidates, arbitrationNowMs, accepted);
    }

    assignmentRegistry.RetireAbsentGroups(activeGroupIdentities);
}

} // namespace GroupRaid
} // namespace PartyBotEngine
