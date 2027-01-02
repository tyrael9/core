#include "GroupRaidAssignmentAuthority.h"
#include "GroupRaidCandidateProducer.h"
#include <algorithm>
#include <map>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <thread>

using namespace PartyBotEngine::GroupRaid;
using PartyBotEngine::Guid;

namespace {
int failures = 0;
void Check(bool ok, char const* name) {
    if (!ok) { std::cerr << "FAIL: " << name << std::endl; ++failures; }
}
GroupIdentity MakeGroup() { GroupIdentity g; g.coreGroupId=77; g.generation=9; return g; }
GroupRaidObservation MakeObservation(std::uint64_t epoch, std::uint64_t membership = 1,
                                     ObservationCompleteness completeness = ObservationCompleteness::Complete,
                                     std::uint64_t bindingGeneration = 1) {
    GroupRaidObservation o;
    o.group.coreGroupId = 77; o.group.generation = 9;
    o.membership.value = membership; o.epoch.value = epoch;
    o.completeness = completeness;
    o.rosterType = GroupRosterType::Raid;
    for (Guid guid : {Guid(100), Guid(200)}) {
        GroupRaidObservationMember m;
        m.rosterMember.guid = guid;
        m.rosterMember.participantKind = GroupParticipantKind::Bot;
        m.rosterMember.participantProvenance = GroupParticipantProvenance::PlayerBotRegistry;
        m.completeness = ObservationCompleteness::Complete;
        m.hasMapObservation = true;
        m.partition.mapId = 1; m.partition.instanceId = 1;
        m.partition.lifetimeGeneration = 1;
        m.mapObservation.memberGuid = guid;
        m.mapObservation.bindingGeneration.value = bindingGeneration;
        m.mapObservation.validFields = MemberFieldHealthResources;
        m.mapObservation.maxHealth = 100;
        m.mapObservation.health = 100;
        o.members.push_back(m);
    }
    if (completeness == ObservationCompleteness::Complete) {
        GroupRaidObservationPartition partition;
        partition.partition.mapId = 1; partition.partition.instanceId = 1;
        partition.partition.lifetimeGeneration = 1;
        partition.epoch.value = epoch;
        partition.completeness = ObservationCompleteness::Complete;
        partition.memberCount = 2;
        partition.fresh = true;
        partition.usable = true;
        o.partitions.push_back(partition);
    }
    return o;
}
AssignmentCandidate MakeCandidate(Guid owner, Guid subject, std::uint32_t priority) {
    AssignmentCandidate c;
    c.ownerGuid = owner; c.ownerBinding.value = 1;
    c.slot.responsibility = AssignmentResponsibility::AddOwnership;
    c.slot.subjectGuid = subject; c.priority = priority;
    c.hasExpiry = false;
    return c;
}

AssignmentCandidate MakeHealCandidate(Guid owner, Guid target,
                                      std::uint32_t coverageSlot,
                                      std::uint32_t priority) {
    AssignmentCandidate candidate = MakeCandidate(owner, target, priority);
    candidate.slot.responsibility = AssignmentResponsibility::Healer;
    candidate.slot.discriminator = coverageSlot;
    candidate.healSpellId = 2500u + coverageSlot;
    candidate.healCoverageAmount = 100u;
    candidate.healManaCost = 20u;
    candidate.healCastTimeMs = 1500u;
    return candidate;
}
void TestHealAssignmentsAllowMultipleOwnersPerTarget() {
    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1)) ==
              AuthorityResult::Accepted,
          "additive Heal assignment starts from a complete Group observation");

    // Slot 0 is contested by two healers; slot 1 is an additional independent
    // coverage responsibility for the same recipient. Only the contested slot
    // is exclusive. A target is not globally locked to one healer.
    std::vector<AssignmentCandidate> candidates = {
        MakeHealCandidate(200, 100, 0, 50),
        MakeHealCandidate(100, 100, 0, 50),
        MakeHealCandidate(200, 100, 1, 50)
    };
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate(candidates, 100, accepted) ==
              AuthorityResult::Accepted,
          "one complete Heal candidate batch is globally arbitrated");
    Check(accepted.size() == 2 && authority.ActiveCount() == 2,
          "two distinct Heal coverage slots may target the same Group member");

    bool slotZeroOwnedByLowestGuid = false;
    bool slotOneOwnedBySecondHealer = false;
    for (AuthorizedAssignment const& assignment : accepted) {
        if (assignment.slot.responsibility != AssignmentResponsibility::Healer ||
            assignment.slot.subjectGuid != 100)
            continue;
        if (assignment.slot.discriminator == 0 &&
            assignment.lifecycle.ownerGuid == 100)
            slotZeroOwnedByLowestGuid = true;
        if (assignment.slot.discriminator == 1 &&
            assignment.lifecycle.ownerGuid == 200)
            slotOneOwnedBySecondHealer = true;
    }
    Check(slotZeroOwnedByLowestGuid,
          "one owner wins each individual Heal coverage slot deterministically");
    Check(slotOneOwnedBySecondHealer,
          "a second healer can own a distinct slot for the same target");
}

void TestHealAssignmentCancelledWhenTargetMovesToAnotherMap() {
    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1)) ==
              AuthorityResult::Accepted,
          "initial same-Map Heal observation accepted");
    AssignmentCandidate candidate = MakeHealCandidate(100, 200, 0, 50);
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate({candidate}, 100, accepted) ==
              AuthorityResult::Accepted && accepted.size() == 1,
          "same-Map Heal assignment is initially authorized");
    Check(authority.ActiveCount() == 1,
          "same-Map Heal assignment occupies one active coverage slot");

    GroupRaidObservation moved = MakeObservation(2);
    for (GroupRaidObservationMember& member : moved.members)
        if (member.rosterMember.guid == 200)
            member.partition.mapId = 2;
    moved.partitions[0].memberCount = 1;
    GroupRaidObservationPartition remote;
    remote.partition.mapId = 2;
    remote.partition.instanceId = 1;
    remote.partition.lifetimeGeneration = 1;
    remote.epoch.value = 2;
    remote.completeness = ObservationCompleteness::Complete;
    remote.memberCount = 1;
    remote.fresh = true;
    remote.usable = true;
    moved.partitions.push_back(remote);
    Check(authority.PublishObservation(moved) == AuthorityResult::Accepted,
          "new complete observation records the target Map transfer");
    Check(authority.ActiveCount() == 0,
          "a Heal assignment is cancelled when its recipient moves off the owner's Map");
}

void TestBindInFlightHealActionInGroupAuthority()
{
    GroupRaidObservation observation = MakeObservation(1);
    for (GroupRaidObservationMember& member : observation.members)
        if (member.rosterMember.guid == 100u)
        {
            member.mapObservation.validFields |=
                MemberFieldHealerIdentity | MemberFieldHealSpellProfiles;
            member.mapObservation.classId = 5u;
            member.mapObservation.isHealerBot = true;
            member.mapObservation.alive = true;
            MapMemberDirectHealSpellProfile profile;
            profile.spellId = 2500u;
            profile.baseHealing = 100u;
            profile.manaCost = 20u;
            profile.castTimeMs = 0u;
            profile.supportedSingleTargetDirect = true;
            member.mapObservation.directHealSpellProfiles.push_back(profile);
        }

    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(observation) == AuthorityResult::Accepted,
          "Heal action binding requires a complete typed Group observation");

    AssignmentCandidate candidate = MakeHealCandidate(100u, 200u, 0u, 50u);
    candidate.healSpellId = 2500u;
    candidate.ownerBinding.value = 1u;
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate({candidate}, 100u, accepted) ==
              AuthorityResult::Accepted && accepted.size() == 1u,
          "global authority owns a unique Heal responsibility before dispatch");
    if (accepted.empty())
        return;

    AuthorizedAssignment const assignment = accepted.front();
    AssignmentEvent start;
    start.kind = AssignmentEventKind::Start;
    start.group = assignment.lifecycle.group;
    start.membership = assignment.lifecycle.membership;
    start.id = assignment.lifecycle.id;
    start.generation = assignment.lifecycle.generation;
    start.actorGuid = 100u;
    start.actorBinding.value = 1u;
    start.nowMs = 101u;
    Check(authority.ApplyEvent(start) == AuthorityResult::Accepted,
          "the exact addressed owner moves its Heal responsibility to InFlight");

    AuthorizedAssignment bound;
    Check(authority.BindInFlightHealAction(
              MakeGroup(), assignment.lifecycle.membership, observation.epoch,
              100u, start.actorBinding, 200u, 2500u, 0xabc2500u,
              102u, bound) == AuthorityResult::Accepted,
          "authority atomically selects the unique owner/recipient/spell row and binds the Core action");
    Check(bound.lifecycle.id == assignment.lifecycle.id &&
          bound.lifecycle.generation == assignment.lifecycle.generation &&
          bound.lifecycle.executionActionId == 0xabc2500u &&
          bound.lifecycle.executionTargetGuid == 200u &&
          bound.lifecycle.executionSpellId == 2500u &&
          bound.ownerBinding == start.actorBinding,
          "the detached receipt carries exact AssignmentId/Generation and Core action identity");

    AuthorizedAssignment current;
    Check(authority.CopyAssignment(assignment.lifecycle.id, current) &&
          current.lifecycle.executionActionId == 0xabc2500u,
          "assignment binding becomes visible as one authority transition");

    MemberBindingGeneration staleBinding;
    staleBinding.value = 2u;
    AuthorizedAssignment ignored;
    Check(authority.BindInFlightHealAction(
              MakeGroup(), assignment.lifecycle.membership, observation.epoch,
              100u, staleBinding, 200u, 2500u, 0xabc2501u,
              103u, ignored) == AuthorityResult::StaleOwnerBinding,
          "a stale Map/session binding cannot bind a Heal action");
    Check(authority.BindInFlightHealAction(
              MakeGroup(), assignment.lifecycle.membership, observation.epoch,
              100u, start.actorBinding, 200u, 2501u, 0xabc2502u,
              103u, ignored) == AuthorityResult::MissingAssignment,
          "a spell different from the arbitrated Heal profile cannot bind");
    ObservationEpoch staleEpoch;
    staleEpoch.value = observation.epoch.value + 1u;
    Check(authority.BindInFlightHealAction(
              MakeGroup(), assignment.lifecycle.membership, staleEpoch,
              100u, start.actorBinding, 200u, 2500u, 0xabc2503u,
              103u, ignored) == AuthorityResult::StaleObservation,
          "a stale observation cannot authorize a Heal action binding");

    AssignmentEvent rejected;
    rejected.kind = AssignmentEventKind::CoreActionRejected;
    rejected.group = bound.lifecycle.group;
    rejected.membership = bound.lifecycle.membership;
    rejected.id = bound.lifecycle.id;
    rejected.generation = bound.lifecycle.generation;
    rejected.actorGuid = 100u;
    rejected.actorBinding = start.actorBinding;
    rejected.actionId = 0xabc2500u;
    rejected.actionTargetGuid = 200u;
    rejected.actionSpellId = 2500u;
    rejected.nowMs = 104u;
    Check(authority.ApplyEvent(rejected) == AuthorityResult::Accepted &&
          authority.ApplyEvent(rejected) == AuthorityResult::Duplicate,
          "synchronous Core rejection is recorded once against the exact bound action");
    Check(authority.CopyAssignment(assignment.lifecycle.id, current) &&
          current.lifecycle.state == AssignmentState::InFlight &&
          !current.lifecycle.executionActionId &&
          current.lifecycle.lastCoreActionId == 0xabc2500u &&
          current.lifecycle.lastCoreActionOutcome == CoreActionOutcome::Rejected &&
          authority.ActiveCount() == 1u,
          "Core rejection clears only the nested action and preserves the long-lived Heal assignment");

    GroupRaidAssignmentAuthority ambiguousAuthority(MakeGroup());
    Check(ambiguousAuthority.PublishObservation(observation) == AuthorityResult::Accepted,
          "ambiguous fixture has a fresh complete Group observation");
    AssignmentCandidate first = MakeHealCandidate(100u, 200u, 0u, 50u);
    first.healSpellId = 2500u;
    AssignmentCandidate second = first;
    second.slot.discriminator = 1u;
    second.id.value = 88u;
    std::vector<AuthorizedAssignment> multiple;
    Check(ambiguousAuthority.Arbitrate({first, second}, 100u, multiple) ==
              AuthorityResult::Accepted && multiple.size() == 2u,
          "two independent additive coverage slots may address one recipient");
    for (AuthorizedAssignment const& row : multiple)
    {
        AssignmentEvent rowStart;
        rowStart.kind = AssignmentEventKind::Start;
        rowStart.group = row.lifecycle.group;
        rowStart.membership = row.lifecycle.membership;
        rowStart.id = row.lifecycle.id;
        rowStart.generation = row.lifecycle.generation;
        rowStart.actorGuid = 100u;
        rowStart.actorBinding.value = 1u;
        rowStart.nowMs = 101u;
        Check(ambiguousAuthority.ApplyEvent(rowStart) == AuthorityResult::Accepted,
              "each additive Heal assignment has its own InFlight lifecycle");
    }
    Check(ambiguousAuthority.BindInFlightHealAction(
              MakeGroup(), multiple.front().lifecycle.membership,
              observation.epoch, 100u, start.actorBinding, 200u, 2500u,
              0xabc2510u, 102u, ignored) == AuthorityResult::LifecycleRejected,
          "ambiguous matching Heal rows fail closed instead of arbitrary selection");
}

void TestGroupIdentityAndGlobalConflict() {
    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1)) == AuthorityResult::Accepted,
          "complete Group observation accepted");
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate({MakeCandidate(200, 900, 50), MakeCandidate(100, 900, 50)},
                              100, accepted) == AuthorityResult::Accepted,
          "global arbitration runs");
    Check(accepted.size() == 1 && accepted[0].lifecycle.ownerGuid == 100,
          "tie breaks deterministically by owner GUID across Maps/subgroups");
    Check(authority.ActiveCount() == 1, "one global owner for one responsibility slot");
    std::vector<AuthorizedAssignment> late;
    Check(authority.Arbitrate({MakeCandidate(200, 900, 500)}, 101, late) ==
          AuthorityResult::AlreadyArbitrated && late.empty(),
          "one complete candidate batch is sealed per Group observation epoch");
}
void TestPriorityAndAtomicTransferFencing() {
    GroupRaidAssignmentAuthority authority(MakeGroup());
    authority.PublishObservation(MakeObservation(1));
    std::vector<AuthorizedAssignment> accepted;
    authority.Arbitrate({MakeCandidate(100, 901, 20), MakeCandidate(200, 902, 90)}, 100, accepted);
    Check(accepted.size() == 2 && accepted[0].priority == 90,
          "higher priority wins deterministic arbitration");
    AuthorizedAssignment a = accepted[0];
    AssignmentEvent transfer;
    transfer.kind = AssignmentEventKind::Transfer;
    transfer.group = a.lifecycle.group; transfer.membership = a.lifecycle.membership;
    transfer.id = a.lifecycle.id; transfer.generation = a.lifecycle.generation;
    transfer.newOwnerGuid = 100;
    MemberBindingGeneration binding; binding.value = 1;
    Check(authority.ApplyEvent(transfer, binding) == AuthorityResult::Accepted,
          "transfer atomically installs successor owner");
    AuthorizedAssignment moved;
    authority.CopyAssignment(a.lifecycle.id, moved);
    Check(moved.lifecycle.ownerGuid == 100 &&
          moved.lifecycle.generation.value == a.lifecycle.generation.value + 1,
          "transfer increments generation and changes owner together");
    Check(authority.ApplyEvent(transfer, binding) == AuthorityResult::LifecycleRejected,
          "old generation cannot replay transfer");
}
void TestMembershipAndPartialFencing() {
    GroupRaidAssignmentAuthority authority(MakeGroup());
    authority.PublishObservation(MakeObservation(1));
    std::vector<AuthorizedAssignment> accepted;
    authority.Arbitrate({MakeCandidate(100, 903, 10)}, 100, accepted);
    Check(accepted.size() == 1, "assignment created before membership change");
    Check(authority.PublishObservation(MakeObservation(2, 2)) == AuthorityResult::Accepted,
          "new membership observation accepted");
    Check(authority.ActiveCount() == 0, "membership generation fences old assignments");
    Check(authority.PublishObservation(MakeObservation(3, 2, ObservationCompleteness::Partial)) ==
          AuthorityResult::IncompleteObservation, "Partial observation invalidates authority");
    Check(authority.Arbitrate({MakeCandidate(200, 904, 100)}, 100, accepted) ==
          AuthorityResult::IncompleteObservation, "Partial evidence cannot authorize assignments");
}
void TestWrongGroupAndBindingDrift() {
    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1)) == AuthorityResult::Accepted,
          "initial observation accepted");
    Check(authority.PublishObservation([] { auto o=MakeObservation(2); o.group.generation=10; return o; }()) ==
          AuthorityResult::WrongGroup, "different Group lifetime cannot enter authority");
    auto stale = MakeCandidate(100, 905, 10); stale.ownerBinding.value = 2;
    std::vector<AuthorizedAssignment> accepted;
    authority.Arbitrate({stale}, 100, accepted);
    Check(accepted.empty(), "stale actor binding is not eligible");

    Check(authority.PublishObservation(MakeObservation(2)) == AuthorityResult::Accepted,
          "fresh complete epoch accepted");
    authority.Arbitrate({MakeCandidate(100, 906, 20)}, 100, accepted);
    Check(accepted.size() == 1, "current owner binding can receive an assignment");
    Check(authority.PublishObservation(MakeObservation(3, 1,
          ObservationCompleteness::Complete, 2)) == AuthorityResult::Accepted,
          "same roster with a rebound actor publishes a new observation");
    Check(authority.ActiveCount() == 0,
          "old actor binding is cancelled and cannot retain assignment ownership");

    // A stable GUID is not proof that the event came from the current actor.
    // Simulate a new assignment to the rebound GUID, then submit a delayed
    // event carrying the previous session's binding generation.
    GroupRaidAssignmentAuthority reboundAuthority(MakeGroup());
    reboundAuthority.PublishObservation(MakeObservation(
        1, 1, ObservationCompleteness::Complete, 2));
    AssignmentCandidate reboundCandidate = MakeCandidate(100, 908, 20);
    reboundCandidate.ownerBinding.value = 2;
    std::vector<AuthorizedAssignment> reboundAccepted;
    Check(reboundAuthority.Arbitrate({reboundCandidate}, 100, reboundAccepted) ==
          AuthorityResult::Accepted && reboundAccepted.size() == 1,
          "rebound actor receives work under its new binding");
    if (!reboundAccepted.empty()) {
        AssignmentEvent staleActorStart;
        staleActorStart.kind = AssignmentEventKind::Start;
        staleActorStart.group = reboundAccepted[0].lifecycle.group;
        staleActorStart.membership = reboundAccepted[0].lifecycle.membership;
        staleActorStart.id = reboundAccepted[0].lifecycle.id;
        staleActorStart.generation = reboundAccepted[0].lifecycle.generation;
        staleActorStart.actorGuid = 100;
        staleActorStart.nowMs = 101;
        Check(reboundAuthority.ApplyEvent(staleActorStart) ==
              AuthorityResult::StaleOwnerBinding,
              "owner events without an originating actor binding are rejected");
        staleActorStart.actorBinding.value = 1;
        Check(reboundAuthority.ApplyEvent(staleActorStart) ==
              AuthorityResult::StaleOwnerBinding,
              "same GUID with a superseded actor binding cannot start successor work");
        staleActorStart.actorBinding.value = 2;
        Check(reboundAuthority.ApplyEvent(staleActorStart) == AuthorityResult::Accepted,
              "the exact current actor binding can start successor work");

        AssignmentEvent forgedAuthorityEvent = staleActorStart;
        forgedAuthorityEvent.kind = AssignmentEventKind::Cancel;
        forgedAuthorityEvent.actorGuid = 0;
        forgedAuthorityEvent.nowMs = 102;
        Check(reboundAuthority.ApplyEvent(forgedAuthorityEvent) ==
              AuthorityResult::LifecycleRejected,
              "authority-originated events cannot carry a Bot actor binding");
    }
}

void TestExpiryAndDeterministicBatchBoundary() {
    GroupRaidAssignmentAuthority authority(MakeGroup());
    authority.PublishObservation(MakeObservation(1));
    AssignmentCandidate expiring = MakeCandidate(200, 907, 5);
    expiring.hasExpiry = true;
    expiring.expiresAtMs = 150;
    std::vector<AuthorizedAssignment> accepted;
    authority.Arbitrate({expiring}, 100, accepted);
    Check(accepted.size() == 1, "unexpired proposal receives the global slot");
    AssignmentId expiredId;
    if (!accepted.empty())
        expiredId = accepted[0].lifecycle.id;

    Check(authority.PublishObservation(MakeObservation(2)) == AuthorityResult::Accepted,
          "next Group observation opens the next arbitration epoch");
    authority.Arbitrate({MakeCandidate(100, 907, 50)}, 150, accepted);
    Check(accepted.size() == 1 && accepted[0].lifecycle.ownerGuid == 100,
          "expired owner releases its slot before the next global arbitration");
    AuthorizedAssignment old;
    Check(authority.CopyAssignment(expiredId, old) &&
          old.lifecycle.state == AssignmentState::Expired,
          "expired assignment is finalized through the shared lifecycle contract");
    Check(authority.ActiveCount() == 1, "replacement assignment is the only active slot");
}

void TestAddressedAssignmentDeliveryAndOwnerLifecycle() {
    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1)) == AuthorityResult::Accepted,
          "addressed delivery starts from a complete Group observation");

    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate({MakeCandidate(100, 909, 50)}, 100, accepted) ==
          AuthorityResult::Accepted && accepted.size() == 1,
          "global arbitration creates one owner-addressed assignment");
    if (accepted.empty())
        return;

    MemberBindingGeneration binding; binding.value = 1;
    std::vector<AuthorizedAssignment> pending;
    Check(authority.CopyPendingAssignmentsForOwner(200, binding, 101, pending) &&
          pending.empty(),
          "another Bot cannot read an assignment addressed to this owner");
    Check(authority.CopyPendingAssignmentsForOwner(100, binding, 101, pending) &&
          pending.size() == 1 &&
          pending[0].lifecycle.id == accepted[0].lifecycle.id,
          "current owner binding receives the pending assignment value");

    AuthorizedAssignment const assignment = pending[0];
    AssignmentEvent start;
    start.kind = AssignmentEventKind::Start;
    start.group = assignment.lifecycle.group;
    start.membership = assignment.lifecycle.membership;
    start.hasEncounter = assignment.lifecycle.hasEncounter;
    start.encounter = assignment.lifecycle.encounter;
    start.id = assignment.lifecycle.id;
    start.generation = assignment.lifecycle.generation;
    start.actorGuid = 100;
    start.actorBinding = binding;
    start.nowMs = 102;
    Check(authority.ApplyEvent(start) == AuthorityResult::Accepted,
          "only the addressed current Bot can start the assignment");
    Check(authority.CopyPendingAssignmentsForOwner(100, binding, 103, pending) &&
          pending.empty(),
          "InFlight assignment is not delivered a second time");

    AssignmentEvent succeed = start;
    succeed.kind = AssignmentEventKind::Succeed;
    succeed.nowMs = 104;
    Check(authority.ApplyEvent(succeed) == AuthorityResult::Accepted,
          "addressed Bot can complete the exact assignment generation");
    AuthorizedAssignment completed;
    Check(authority.CopyAssignment(assignment.lifecycle.id, completed) &&
          completed.lifecycle.state == AssignmentState::Satisfied,
          "owner completion is retained as a typed terminal");
    Check(authority.ApplyEvent(succeed) == AuthorityResult::Duplicate,
          "duplicate owner completion is idempotent");

    Check(authority.PublishObservation(MakeObservation(2, 1,
          ObservationCompleteness::Complete, 2)) == AuthorityResult::Accepted,
          "a fresh observation can publish a replacement Bot binding");
    Check(!authority.CopyPendingAssignmentsForOwner(100, binding, 105, pending),
          "old actor binding cannot poll assignments after rebind");
}

void TestInFlightLeaseRenewalAndOwnerOutcomes() {
    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1)) == AuthorityResult::Accepted,
          "lease renewal starts from a complete Group observation");

    AssignmentCandidate candidate = MakeCandidate(100, 950, 50);
    candidate.hasExpiry = true;
    candidate.expiresAtMs = 200;
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate({candidate}, 100, accepted) == AuthorityResult::Accepted &&
          accepted.size() == 1,
          "expiring AddOwnership proposal receives its Group-wide slot");
    if (accepted.empty())
        return;

    AuthorizedAssignment const original = accepted[0];
    AssignmentEvent start;
    start.kind = AssignmentEventKind::Start;
    start.group = original.lifecycle.group;
    start.membership = original.lifecycle.membership;
    start.id = original.lifecycle.id;
    start.generation = original.lifecycle.generation;
    start.actorGuid = 100;
    MemberBindingGeneration ownerBinding; ownerBinding.value = 1;
    start.actorBinding = ownerBinding;
    start.nowMs = 110;
    Check(authority.ApplyEvent(start) == AuthorityResult::Accepted,
          "owner starts the expiring assignment");

    std::vector<AuthorizedAssignment> inflight;
    Check(authority.CopyInFlightAssignmentsForOwner(100, ownerBinding, 120, inflight) &&
          inflight.size() == 1 &&
          inflight[0].lifecycle.id == original.lifecycle.id,
          "exact owner binding can poll its InFlight work");
    Check(authority.CopyInFlightAssignmentsForOwner(200, ownerBinding, 120, inflight) &&
          inflight.empty(),
          "another current Bot cannot poll the InFlight assignment");

    AssignmentEvent renew = start;
    renew.kind = AssignmentEventKind::RenewLease;
    renew.nowMs = 120;
    renew.leaseUntilMs = 220;
    Check(authority.ApplyEvent(renew) == AuthorityResult::Accepted,
          "current owner extends an InFlight lease within the five-second bound");
    AuthorizedAssignment renewed;
    Check(authority.CopyAssignment(original.lifecycle.id, renewed) &&
          renewed.lifecycle.expiresAtMs == 220 &&
          renewed.lifecycle.generation == original.lifecycle.generation &&
          renewed.lifecycle.state == AssignmentState::InFlight,
          "renewal extends only the deadline and preserves assignment generation/state");
    Check(authority.ApplyEvent(renew) == AuthorityResult::Duplicate,
          "exact lease-renewal replay is idempotent");

    AssignmentEvent shorter = renew;
    shorter.nowMs = 130;
    shorter.leaseUntilMs = 210;
    Check(authority.ApplyEvent(shorter) == AuthorityResult::StaleLease,
          "an older/shorter deadline cannot roll an active lease backwards");
    AssignmentEvent overlong = renew;
    overlong.nowMs = 130;
    overlong.leaseUntilMs = 130 + MaxAssignmentLeaseDurationMs + 1u;
    Check(authority.ApplyEvent(overlong) == AuthorityResult::InvalidLease,
          "owner cannot extend the lease beyond the bounded maximum");
    AssignmentEvent wrongOwner = renew;
    wrongOwner.actorGuid = 200;
    wrongOwner.actorBinding.value = 1;
    wrongOwner.nowMs = 131;
    wrongOwner.leaseUntilMs = 230;
    Check(authority.ApplyEvent(wrongOwner) == AuthorityResult::LifecycleRejected,
          "a different Bot cannot renew the lease");
    AssignmentEvent staleGeneration = renew;
    ++staleGeneration.generation.value;
    staleGeneration.nowMs = 132;
    staleGeneration.leaseUntilMs = 232;
    Check(authority.ApplyEvent(staleGeneration) == AuthorityResult::LifecycleRejected,
          "a stale assignment generation cannot renew the lease");

    AssignmentEvent expiredRenewal = renew;
    expiredRenewal.nowMs = 220;
    expiredRenewal.leaseUntilMs = 320;
    Check(authority.ApplyEvent(expiredRenewal) == AuthorityResult::Expired,
          "an expired InFlight lease cannot be revived by a late owner renewal");
    AuthorizedAssignment expired;
    Check(authority.CopyAssignment(original.lifecycle.id, expired) &&
          expired.lifecycle.state == AssignmentState::Expired &&
          authority.ActiveCount() == 0,
          "lease expiry is terminal and releases the shared slot");
}

void TestOwnerTypedTerminalOutcomes() {
    struct OutcomeCase {
        AssignmentEventKind event;
        AssignmentState state;
        const char* name;
    };
    OutcomeCase const cases[] = {
        {AssignmentEventKind::Succeed, AssignmentState::Satisfied, "Succeeded"},
        {AssignmentEventKind::Reject, AssignmentState::Rejected, "Rejected"},
        {AssignmentEventKind::Fail, AssignmentState::Failed, "Failed"},
        {AssignmentEventKind::Interrupt, AssignmentState::Interrupted, "Interrupted"}
    };

    for (std::size_t index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        GroupRaidAssignmentAuthority authority(MakeGroup());
        Check(authority.PublishObservation(MakeObservation(1)) == AuthorityResult::Accepted,
              "typed terminal scenario publishes a complete observation");

        AssignmentCandidate candidate = MakeCandidate(
            100, static_cast<Guid>(960 + index), 50);
        candidate.hasExpiry = true;
        candidate.expiresAtMs = 500;
        std::vector<AuthorizedAssignment> accepted;
        Check(authority.Arbitrate({candidate}, 100, accepted) == AuthorityResult::Accepted &&
              accepted.size() == 1,
              "typed terminal scenario arbitrates one owner-addressed row");
        if (accepted.empty())
            continue;

        AssignmentRecord const original = accepted[0].lifecycle;
        AssignmentEvent start;
        start.kind = AssignmentEventKind::Start;
        start.group = original.group;
        start.membership = original.membership;
        start.id = original.id;
        start.generation = original.generation;
        start.actorGuid = 100;
        start.actorBinding.value = 1;
        start.nowMs = 110;
        Check(authority.ApplyEvent(start) == AuthorityResult::Accepted,
              "typed terminal owner first enters InFlight");

        AssignmentEvent wrongOwner = start;
        wrongOwner.kind = cases[index].event;
        wrongOwner.actorGuid = 200;
        wrongOwner.actorBinding.value = 1;
        wrongOwner.nowMs = 120;
        Check(authority.ApplyEvent(wrongOwner) == AuthorityResult::LifecycleRejected,
              "non-owner cannot report a typed terminal");

        AssignmentEvent terminal = start;
        terminal.kind = cases[index].event;
        terminal.nowMs = 121;
        Check(authority.ApplyEvent(terminal) == AuthorityResult::Accepted,
              "owner reports the selected typed terminal outcome");
        Check(authority.ApplyEvent(terminal) == AuthorityResult::Duplicate,
              "duplicate typed terminal replay is idempotent");

        AuthorizedAssignment completed;
        Check(authority.CopyAssignment(original.id, completed) &&
              completed.lifecycle.state == cases[index].state &&
              authority.ActiveCount() == 0,
              "typed terminal is retained and releases the Group-wide slot");

        AssignmentEvent stale = terminal;
        ++stale.generation.value;
        stale.nowMs = 122;
        Check(authority.ApplyEvent(stale) == AuthorityResult::LifecycleRejected,
              "terminal replay with a stale generation is fenced");
    }
}

void TestExactCoreActionAssignmentCorrelation()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1)) == AuthorityResult::Accepted,
          "action correlation starts from one complete Group observation");
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate({MakeCandidate(100, 970, 50)}, 100, accepted) ==
              AuthorityResult::Accepted && accepted.size() == 1,
          "Group authority creates an addressed action responsibility");
    if (accepted.empty())
        return;

    AuthorizedAssignment const assignment = accepted[0];
    MemberBindingGeneration binding;
    binding.value = 1;
    AssignmentEvent startEvent;
    startEvent.kind = AssignmentEventKind::Start;
    startEvent.group = assignment.lifecycle.group;
    startEvent.membership = assignment.lifecycle.membership;
    startEvent.id = assignment.lifecycle.id;
    startEvent.generation = assignment.lifecycle.generation;
    startEvent.actorGuid = 100;
    startEvent.actorBinding = binding;
    startEvent.nowMs = 101;
    Check(authority.ApplyEvent(startEvent) == AuthorityResult::Accepted,
          "exact owner enters InFlight before action dispatch");

    AssignmentEvent bind = startEvent;
    bind.kind = AssignmentEventKind::BindAction;
    bind.actionId = 0xabc123u;
    bind.actionTargetGuid = 970;
    bind.actionSpellId = 585u;
    bind.nowMs = 102;
    Check(authority.ApplyEvent(bind) == AuthorityResult::Accepted,
          "owner binds the real Core action to its exact assignment generation");
    Check(authority.ApplyEvent(bind) == AuthorityResult::Duplicate,
          "exact action binding replay is idempotent");

    AuthorizedAssignment bound;
    Check(authority.CopyAssignment(assignment.lifecycle.id, bound) &&
              bound.lifecycle.executionActionId == bind.actionId &&
              bound.lifecycle.executionTargetGuid == bind.actionTargetGuid &&
              bound.lifecycle.executionSpellId == bind.actionSpellId &&
              bound.lifecycle.state == AssignmentState::InFlight,
          "assignment retains the exact Core action identity without changing generation");

    AssignmentEvent actionCannotCompleteResponsibility = bind;
    actionCannotCompleteResponsibility.kind = AssignmentEventKind::Succeed;
    actionCannotCompleteResponsibility.nowMs = 102;
    Check(authority.ApplyEvent(actionCannotCompleteResponsibility) ==
              AuthorityResult::LifecycleRejected,
          "a Core action identity cannot be used as an assignment-level completion");

    AssignmentEvent foreignActionTerminal = bind;
    foreignActionTerminal.kind = AssignmentEventKind::CoreActionSucceeded;
    foreignActionTerminal.actionId += 1;
    foreignActionTerminal.nowMs = 103;
    Check(authority.ApplyEvent(foreignActionTerminal) == AuthorityResult::LifecycleRejected,
          "another Engine/Core action cannot report against this assignment");

    AssignmentEvent wrongTargetTerminal = bind;
    wrongTargetTerminal.kind = AssignmentEventKind::CoreActionFailed;
    wrongTargetTerminal.actionTargetGuid += 1;
    wrongTargetTerminal.nowMs = 104;
    Check(authority.ApplyEvent(wrongTargetTerminal) == AuthorityResult::LifecycleRejected,
          "a terminal for a different Core target cannot be recorded");

    AssignmentEvent wrongSpellTerminal = bind;
    wrongSpellTerminal.kind = AssignmentEventKind::CoreActionInterrupted;
    wrongSpellTerminal.actionSpellId = 118u;
    wrongSpellTerminal.nowMs = 105;
    Check(authority.ApplyEvent(wrongSpellTerminal) == AuthorityResult::LifecycleRejected,
          "a terminal for a different Core spell cannot be recorded");

    AssignmentEvent wrongOwnerTerminal = bind;
    wrongOwnerTerminal.kind = AssignmentEventKind::CoreActionSucceeded;
    wrongOwnerTerminal.actorGuid = 200;
    wrongOwnerTerminal.actorBinding = binding;
    wrongOwnerTerminal.nowMs = 106;
    Check(authority.ApplyEvent(wrongOwnerTerminal) == AuthorityResult::LifecycleRejected,
          "a peer Bot cannot report another owner's Core action terminal");

    AssignmentEvent actionSucceeded = bind;
    actionSucceeded.kind = AssignmentEventKind::CoreActionSucceeded;
    actionSucceeded.nowMs = 107;
    Check(authority.ApplyEvent(actionSucceeded) == AuthorityResult::Accepted,
          "matching Core action terminal is recorded under the global assignment");
    Check(authority.ApplyEvent(actionSucceeded) == AuthorityResult::Duplicate,
          "matching Core action terminal replay is idempotent");
    Check(authority.CopyAssignment(assignment.lifecycle.id, bound) &&
              bound.lifecycle.state == AssignmentState::InFlight &&
              !bound.lifecycle.executionActionId &&
              bound.lifecycle.lastCoreActionId == bind.actionId &&
              bound.lifecycle.lastCoreActionTargetGuid == bind.actionTargetGuid &&
              bound.lifecycle.lastCoreActionSpellId == bind.actionSpellId &&
              bound.lifecycle.lastCoreActionOutcome == CoreActionOutcome::Succeeded &&
              authority.ActiveCount() == 1u,
          "Core action completion is recorded without satisfying the long-lived AddOwnership slot");

    AssignmentEvent failedBind = startEvent;
    failedBind.kind = AssignmentEventKind::BindAction;
    failedBind.actionId = 0xabc124u;
    failedBind.actionTargetGuid = 970;
    failedBind.actionSpellId = 585u;
    failedBind.nowMs = 108;
    Check(authority.ApplyEvent(failedBind) == AuthorityResult::Accepted,
          "the same InFlight responsibility may bind a successor Core action");
    AssignmentEvent actionFailed = failedBind;
    actionFailed.kind = AssignmentEventKind::CoreActionFailed;
    actionFailed.nowMs = 109;
    Check(authority.ApplyEvent(actionFailed) == AuthorityResult::Accepted &&
              authority.ApplyEvent(actionFailed) == AuthorityResult::Duplicate,
          "a failed Core action is recorded and replayed without ending the responsibility");

    AssignmentEvent interruptedBind = startEvent;
    interruptedBind.kind = AssignmentEventKind::BindAction;
    interruptedBind.actionId = 0xabc125u;
    interruptedBind.actionTargetGuid = 970;
    interruptedBind.actionSpellId = 585u;
    interruptedBind.nowMs = 110;
    Check(authority.ApplyEvent(interruptedBind) == AuthorityResult::Accepted,
          "a later action can be bound after the prior failure terminal");
    AssignmentEvent actionInterrupted = interruptedBind;
    actionInterrupted.kind = AssignmentEventKind::CoreActionInterrupted;
    actionInterrupted.nowMs = 111;
    Check(authority.ApplyEvent(actionInterrupted) == AuthorityResult::Accepted &&
              authority.ApplyEvent(actionInterrupted) == AuthorityResult::Duplicate,
          "an interrupted Core action is nested and idempotent");

    AssignmentEvent rejectedBind = startEvent;
    rejectedBind.kind = AssignmentEventKind::BindAction;
    rejectedBind.actionId = 0xabc126u;
    rejectedBind.actionTargetGuid = 970;
    rejectedBind.actionSpellId = 585u;
    rejectedBind.nowMs = 112;
    Check(authority.ApplyEvent(rejectedBind) == AuthorityResult::Accepted,
          "a rejected dispatch attempt has an exact action identity");
    AssignmentEvent actionRejected = rejectedBind;
    actionRejected.kind = AssignmentEventKind::CoreActionRejected;
    actionRejected.nowMs = 113;
    Check(authority.ApplyEvent(actionRejected) == AuthorityResult::Accepted &&
              authority.ApplyEvent(actionRejected) == AuthorityResult::Duplicate,
          "a rejected Core dispatch attempt is recorded without releasing ownership");

    Check(authority.CopyAssignment(assignment.lifecycle.id, bound) &&
              bound.lifecycle.state == AssignmentState::InFlight &&
              !bound.lifecycle.executionActionId &&
              bound.lifecycle.lastCoreActionId == rejectedBind.actionId &&
              bound.lifecycle.lastCoreActionOutcome == CoreActionOutcome::Rejected &&
              authority.ActiveCount() == 1u,
          "failed/interrupted/rejected actions all leave the assignment InFlight");

    AssignmentEvent assignmentCompleted = startEvent;
    assignmentCompleted.kind = AssignmentEventKind::Succeed;
    assignmentCompleted.nowMs = 114;
    Check(authority.ApplyEvent(assignmentCompleted) == AuthorityResult::Accepted,
          "the responsibility completes only on its own owner-level completion evidence");
    Check(authority.CopyAssignment(assignment.lifecycle.id, bound) &&
              bound.lifecycle.state == AssignmentState::Satisfied &&
              authority.ActiveCount() == 0u,
          "owner-level completion, not one successful spell, releases the Group-wide slot");

    AssignmentEvent staleGeneration = actionSucceeded;
    ++staleGeneration.generation.value;
    staleGeneration.nowMs = 115;
    Check(authority.ApplyEvent(staleGeneration) == AuthorityResult::LifecycleRejected,
          "a stale AssignmentGeneration cannot replay a Core action terminal");
}

void TestHealCoreActionIdentityAndTerminalCorrelation()
{
    struct HealTerminalCase {
        AssignmentEventKind kind;
        CoreActionOutcome outcome;
        const char* name;
    };
    HealTerminalCase const cases[] = {
        {AssignmentEventKind::CoreActionSucceeded, CoreActionOutcome::Succeeded, "Succeeded"},
        {AssignmentEventKind::CoreActionFailed, CoreActionOutcome::Failed, "Failed"},
        {AssignmentEventKind::CoreActionInterrupted, CoreActionOutcome::Interrupted, "Interrupted"},
        {AssignmentEventKind::CoreActionRejected, CoreActionOutcome::Rejected, "Rejected"}
    };

    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1)) == AuthorityResult::Accepted,
          "Heal action correlation starts from one complete Group observation");
    std::vector<AuthorizedAssignment> accepted;
    AssignmentCandidate const candidate = MakeHealCandidate(100, 200, 4, 50);
    Check(authority.Arbitrate({candidate}, 100, accepted) == AuthorityResult::Accepted &&
              accepted.size() == 1,
          "global authority assigns one exact Priest Heal coverage slot");
    if (accepted.empty())
        return;

    AuthorizedAssignment const assignment = accepted[0];
    MemberBindingGeneration binding;
    binding.value = 1;
    AssignmentEvent start;
    start.kind = AssignmentEventKind::Start;
    start.group = assignment.lifecycle.group;
    start.membership = assignment.lifecycle.membership;
    start.id = assignment.lifecycle.id;
    start.generation = assignment.lifecycle.generation;
    start.actorGuid = 100;
    start.actorBinding = binding;
    start.nowMs = 101;
    Check(authority.ApplyEvent(start) == AuthorityResult::Accepted,
          "the exact Priest owner acknowledges its Heal slot into InFlight");

    AssignmentEvent wrongHealSpell = start;
    wrongHealSpell.kind = AssignmentEventKind::BindAction;
    wrongHealSpell.actionId = 0x6ea100u;
    wrongHealSpell.actionTargetGuid = 200;
    wrongHealSpell.actionSpellId = assignment.healSpellId + 1u;
    wrongHealSpell.nowMs = 102;
    Check(authority.ApplyEvent(wrongHealSpell) == AuthorityResult::LifecycleRejected,
          "a Heal slot cannot bind a different spell than its arbitrated profile");

    AssignmentEvent wrongHealTarget = wrongHealSpell;
    wrongHealTarget.actionSpellId = assignment.healSpellId;
    wrongHealTarget.actionTargetGuid = 100;
    Check(authority.ApplyEvent(wrongHealTarget) == AuthorityResult::LifecycleRejected,
          "a Heal slot cannot bind an action targeting another Group member");

    std::uint64_t const actionIds[] = {
        0x6ea101u, 0x6ea102u, 0x6ea103u, 0x6ea104u
    };
    AssignmentEvent lastTerminal;
    for (std::size_t index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        AssignmentEvent bind = start;
        bind.kind = AssignmentEventKind::BindAction;
        bind.actionId = actionIds[index];
        bind.actionTargetGuid = assignment.slot.subjectGuid;
        bind.actionSpellId = assignment.healSpellId;
        bind.nowMs = 110u + static_cast<std::uint32_t>(index * 10u);
        Check(authority.ApplyEvent(bind) == AuthorityResult::Accepted,
              "Heal Core Action binds exact ActionId, recipient and assigned direct-Heal spell");

        AssignmentEvent wrongAction = bind;
        wrongAction.kind = cases[index].kind;
        ++wrongAction.actionId;
        wrongAction.nowMs += 1u;
        Check(authority.ApplyEvent(wrongAction) == AuthorityResult::LifecycleRejected,
              "Heal terminal with a different ActionId is rejected");

        AssignmentEvent wrongTarget = bind;
        wrongTarget.kind = cases[index].kind;
        ++wrongTarget.actionTargetGuid;
        wrongTarget.nowMs += 2u;
        Check(authority.ApplyEvent(wrongTarget) == AuthorityResult::LifecycleRejected,
              "Heal terminal for a different recipient is rejected");

        AssignmentEvent wrongSpell = bind;
        wrongSpell.kind = cases[index].kind;
        ++wrongSpell.actionSpellId;
        wrongSpell.nowMs += 3u;
        Check(authority.ApplyEvent(wrongSpell) == AuthorityResult::LifecycleRejected,
              "Heal terminal for a different spell is rejected");

        AssignmentEvent terminal = bind;
        terminal.kind = cases[index].kind;
        terminal.nowMs += 4u;
        Check(authority.ApplyEvent(terminal) == AuthorityResult::Accepted,
              "the exact Heal Core terminal outcome is recorded");
        Check(authority.ApplyEvent(terminal) == AuthorityResult::Duplicate,
              "replaying the exact Heal Core terminal is idempotent");

        AuthorizedAssignment afterTerminal;
        Check(authority.CopyAssignment(assignment.lifecycle.id, afterTerminal) &&
                  afterTerminal.lifecycle.state == AssignmentState::InFlight &&
                  !afterTerminal.lifecycle.executionActionId &&
                  afterTerminal.lifecycle.lastCoreActionId == bind.actionId &&
                  afterTerminal.lifecycle.lastCoreActionTargetGuid ==
                      assignment.slot.subjectGuid &&
                  afterTerminal.lifecycle.lastCoreActionSpellId ==
                      assignment.healSpellId &&
                  afterTerminal.lifecycle.lastCoreActionOutcome == cases[index].outcome &&
                  authority.ActiveCount() == 1u,
              "Heal Core outcome is nested under, and does not release, the Group-wide responsibility");
        lastTerminal = terminal;
    }

    // Rebinding the same stable Bot GUID creates a new actor generation. The
    // previous Map/AI instance cannot report a delayed Core terminal afterward.
    Check(authority.PublishObservation(MakeObservation(
              2, 1, ObservationCompleteness::Complete, 2)) == AuthorityResult::Accepted,
          "a new observation publishes the successor Bot binding");
    AuthorizedAssignment retired;
    Check(authority.CopyAssignment(assignment.lifecycle.id, retired) &&
              retired.lifecycle.state == AssignmentState::Cancelled &&
              authority.ActiveCount() == 0u,
          "Group authority retires the predecessor Heal assignment on Bot rebind");

    // The same stable Bot GUID may immediately receive a fresh responsibility
    // in the successor binding. A delayed predecessor Core terminal must not
    // alter that new assignment, even when the logical Heal target/slot match.
    AssignmentCandidate successorCandidate = MakeHealCandidate(
        assignment.lifecycle.ownerGuid, assignment.slot.subjectGuid,
        assignment.slot.discriminator, 60u);
    successorCandidate.ownerBinding.value = 2u;
    std::vector<AuthorizedAssignment> successorRows;
    Check(authority.Arbitrate({successorCandidate}, 120u, successorRows) ==
              AuthorityResult::Accepted && successorRows.size() == 1u,
          "the rebound Bot receives a successor Heal assignment through the same Group authority");
    if (!successorRows.empty()) {
        AuthorizedAssignment const successorBefore = successorRows.front();
        Check(successorBefore.lifecycle.id != assignment.lifecycle.id &&
                  successorBefore.lifecycle.ownerGuid == assignment.lifecycle.ownerGuid &&
                  successorBefore.ownerBinding.value == 2u &&
                  successorBefore.lifecycle.state == AssignmentState::Assigned &&
                  !successorBefore.lifecycle.executionActionId &&
                  !successorBefore.lifecycle.lastCoreActionId,
              "the successor Heal slot has a fresh assignment and actor binding");
        Check(authority.ApplyEvent(lastTerminal) == AuthorityResult::StaleOwnerBinding,
              "a late Heal terminal from the predecessor Bot binding is fenced");

        AuthorizedAssignment successorAfter;
        Check(authority.CopyAssignment(successorBefore.lifecycle.id, successorAfter) &&
                  successorAfter.lifecycle.id == successorBefore.lifecycle.id &&
                  successorAfter.lifecycle.generation == successorBefore.lifecycle.generation &&
                  successorAfter.lifecycle.state == AssignmentState::Assigned &&
                  successorAfter.lifecycle.ownerGuid == successorBefore.lifecycle.ownerGuid &&
                  successorAfter.ownerBinding == successorBefore.ownerBinding &&
                  successorAfter.slot.responsibility == successorBefore.slot.responsibility &&
                  successorAfter.slot.subjectGuid == successorBefore.slot.subjectGuid &&
                  successorAfter.slot.discriminator == successorBefore.slot.discriminator &&
                  successorAfter.lifecycle.executionActionId == successorBefore.lifecycle.executionActionId &&
                  successorAfter.lifecycle.executionTargetGuid == successorBefore.lifecycle.executionTargetGuid &&
                  successorAfter.lifecycle.executionSpellId == successorBefore.lifecycle.executionSpellId &&
                  successorAfter.lifecycle.lastCoreActionId == successorBefore.lifecycle.lastCoreActionId &&
                  successorAfter.lifecycle.lastCoreActionTargetGuid == successorBefore.lifecycle.lastCoreActionTargetGuid &&
                  successorAfter.lifecycle.lastCoreActionSpellId == successorBefore.lifecycle.lastCoreActionSpellId &&
                  successorAfter.lifecycle.lastCoreActionOutcome == successorBefore.lifecycle.lastCoreActionOutcome &&
                  authority.ActiveCount() == 1u,
              "the delayed predecessor terminal leaves the successor Heal assignment completely unchanged");
    }
}

void TestActionCorrelationIsClearedOnTransfer()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1)) == AuthorityResult::Accepted,
          "action transfer starts from a complete Group observation");
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate({MakeCandidate(100, 972, 50)}, 100, accepted) ==
              AuthorityResult::Accepted && accepted.size() == 1,
          "Group authority assigns the action-transfer responsibility");
    if (accepted.empty())
        return;

    AuthorizedAssignment const original = accepted[0];
    MemberBindingGeneration binding;
    binding.value = 1;
    AssignmentEvent start;
    start.kind = AssignmentEventKind::Start;
    start.group = original.lifecycle.group;
    start.membership = original.lifecycle.membership;
    start.id = original.lifecycle.id;
    start.generation = original.lifecycle.generation;
    start.actorGuid = 100;
    start.actorBinding = binding;
    start.nowMs = 101;
    Check(authority.ApplyEvent(start) == AuthorityResult::Accepted,
          "predecessor owner enters InFlight");
    AssignmentEvent bind = start;
    bind.kind = AssignmentEventKind::BindAction;
    bind.actionId = 0x1111u;
    bind.actionTargetGuid = 972;
    bind.actionSpellId = 585u;
    bind.nowMs = 102;
    Check(authority.ApplyEvent(bind) == AuthorityResult::Accepted,
          "predecessor binds its exact Core action");
    AssignmentEvent predecessorActionTerminal = bind;
    predecessorActionTerminal.kind = AssignmentEventKind::CoreActionSucceeded;
    predecessorActionTerminal.nowMs = 103;
    Check(authority.ApplyEvent(predecessorActionTerminal) == AuthorityResult::Accepted,
          "predecessor action result is retained before ownership transfer");

    AssignmentEvent transfer = start;
    transfer.kind = AssignmentEventKind::Transfer;
    transfer.actorGuid = 0;
    transfer.actorBinding = MemberBindingGeneration();
    transfer.newOwnerGuid = 200;
    transfer.nowMs = 104;
    Check(authority.ApplyEvent(transfer, binding) == AuthorityResult::Accepted,
          "global authority transfers the active responsibility");
    AuthorizedAssignment successor;
    Check(authority.CopyAssignment(original.lifecycle.id, successor) &&
              successor.lifecycle.ownerGuid == 200 &&
              successor.lifecycle.generation.value ==
                  original.lifecycle.generation.value + 1u &&
              successor.lifecycle.state == AssignmentState::Transferred &&
              successor.lifecycle.executionActionId == 0u &&
              successor.lifecycle.executionTargetGuid == 0u &&
              successor.lifecycle.executionSpellId == 0u &&
              successor.lifecycle.lastCoreActionId == 0u &&
              successor.lifecycle.lastCoreActionTargetGuid == 0u &&
              successor.lifecycle.lastCoreActionSpellId == 0u &&
              successor.lifecycle.lastCoreActionOutcome == CoreActionOutcome::None,
          "successor generation starts with no predecessor action identity");

    AssignmentEvent staleTerminal = predecessorActionTerminal;
    staleTerminal.nowMs = 105;
    Check(authority.ApplyEvent(staleTerminal) == AuthorityResult::LifecycleRejected,
          "predecessor Core terminal is fenced after transfer");

    AssignmentEvent successorStart = start;
    successorStart.generation = successor.lifecycle.generation;
    successorStart.actorGuid = 200;
    successorStart.nowMs = 106;
    Check(authority.ApplyEvent(successorStart) == AuthorityResult::Accepted,
          "new owner starts the transferred generation");
    AssignmentEvent successorBind = successorStart;
    successorBind.kind = AssignmentEventKind::BindAction;
    successorBind.actionId = 0x2222u;
    successorBind.actionTargetGuid = 972;
    successorBind.actionSpellId = 585u;
    successorBind.nowMs = 107;
    Check(authority.ApplyEvent(successorBind) == AuthorityResult::Accepted,
          "successor binds an independent Core action identity");
    AssignmentEvent successorTerminal = successorBind;
    successorTerminal.kind = AssignmentEventKind::CoreActionSucceeded;
    successorTerminal.nowMs = 108;
    Check(authority.ApplyEvent(successorTerminal) == AuthorityResult::Accepted,
          "successor Core action result is attached only to the transferred generation");
    AuthorizedAssignment afterAction;
    Check(authority.CopyAssignment(original.lifecycle.id, afterAction) &&
              afterAction.lifecycle.state == AssignmentState::InFlight &&
              afterAction.lifecycle.lastCoreActionId == successorBind.actionId &&
              afterAction.lifecycle.lastCoreActionOutcome == CoreActionOutcome::Succeeded,
          "successor action completion preserves the still-active responsibility");
    AssignmentEvent responsibilityComplete = successorStart;
    responsibilityComplete.kind = AssignmentEventKind::Succeed;
    responsibilityComplete.nowMs = 109;
    Check(authority.ApplyEvent(responsibilityComplete) == AuthorityResult::Accepted,
          "successor owner later completes the long-lived assignment explicitly");
}

void TestRaidScaleOwnerLifecycleAt5_20_40()
{
    std::uint32_t const memberCounts[] = {5u, 20u, 40u};
    for (std::size_t scenario = 0;
         scenario < sizeof(memberCounts) / sizeof(memberCounts[0]); ++scenario)
    {
        std::uint32_t const memberCount = memberCounts[scenario];
        std::uint32_t const mapCount = memberCount == 5u ? 1u : 4u;
        GroupRaidObservation observation;
        observation.group = MakeGroup();
        observation.membership.value = 1u;
        observation.epoch.value = 1u;
        observation.sampledAtMs = 100u;
        observation.completeness = ObservationCompleteness::Complete;
        observation.rosterType = memberCount == 5u
            ? GroupRosterType::Party : GroupRosterType::Raid;

        std::map<std::uint32_t, std::uint32_t> partitionMemberCounts;
        std::uint32_t expectedBots = 0u;
        for (std::uint32_t index = 0; index < memberCount; ++index)
        {
            std::uint32_t const partitionIndex = index % mapCount;
            std::uint32_t const mapId = 100u + partitionIndex;
            bool const isBot = ((index / mapCount) % 2u) == 0u;

            GroupRaidObservationMember member;
            member.rosterMember.guid = static_cast<Guid>(1000u + index);
            member.rosterMember.subgroup = memberCount == 5u
                ? 0u : static_cast<std::uint8_t>(index / 5u);
            member.rosterMember.participantKind = isBot
                ? GroupParticipantKind::Bot : GroupParticipantKind::Human;
            member.rosterMember.participantProvenance = isBot
                ? GroupParticipantProvenance::PlayerBotRegistry
                : GroupParticipantProvenance::LiveWorldSession;
            member.completeness = ObservationCompleteness::Complete;
            member.hasMapObservation = true;
            member.partition.mapId = mapId;
            member.partition.instanceId = 1001u;
            member.partition.lifetimeGeneration = 1u;
            member.mapObservation.memberGuid = member.rosterMember.guid;
            member.mapObservation.bindingGeneration.value = 1u;
            if (isBot)
            {
                member.mapObservation.validFields =
                    MemberFieldCombat | MemberFieldTarget;
                member.mapObservation.alive = true;
                member.mapObservation.inCombat = true;
                member.mapObservation.victimGuid =
                    static_cast<Guid>(900000u + index);
                ++expectedBots;
            }
            else
            {
                member.mapObservation.validFields = MemberFieldHealthResources;
                member.mapObservation.health = 100u;
                member.mapObservation.maxHealth = 100u;
            }
            ++partitionMemberCounts[mapId];
            observation.members.push_back(member);
        }

        for (std::map<std::uint32_t, std::uint32_t>::const_iterator it =
                 partitionMemberCounts.begin();
             it != partitionMemberCounts.end(); ++it)
        {
            GroupRaidObservationPartition partition;
            partition.partition.mapId = it->first;
            partition.partition.instanceId = 1001u;
            partition.partition.lifetimeGeneration = 1u;
            partition.epoch = observation.epoch;
            partition.sampledAtMs = observation.sampledAtMs;
            partition.completeness = ObservationCompleteness::Complete;
            partition.memberCount = it->second;
            partition.fresh = true;
            partition.usable = true;
            observation.partitions.push_back(partition);
        }

        GroupRaidAssignmentAuthority authority(MakeGroup());
        Check(authority.PublishObservation(observation) == AuthorityResult::Accepted,
              "5/20/40 mixed Group observation is accepted by one authority");

        GroupRaidCandidateBatch batch;
        Check(BuildGroupRaidCandidateBatch(
                  observation, 101u, 4000u, batch) ==
                  CandidateProductionResult::Produced,
              "5/20/40 raid-wide candidate producer returns eligible Bot work");
        Check(batch.observedBotMembers == expectedBots &&
              batch.eligibleBotMembers == expectedBots &&
              batch.sourcePartitionCount == mapCount &&
              batch.candidates.size() == expectedBots,
              "all eligible Bots contribute from every represented Map partition");

        std::vector<AuthorizedAssignment> accepted;
        Check(authority.Arbitrate(batch.candidates, 101u, accepted) ==
                  AuthorityResult::Accepted &&
              accepted.size() == expectedBots,
              "one Group-wide authority arbitrates the complete 5/20/40 batch");
        if (accepted.size() != expectedBots || accepted.empty())
            continue;

        for (std::size_t index = 0; index < accepted.size(); ++index)
        {
            AuthorizedAssignment const assignment = accepted[index];
            Guid const ownerGuid = assignment.lifecycle.ownerGuid;
            MemberBindingGeneration const ownerBinding = assignment.ownerBinding;
            std::size_t const otherIndex = (index + 1u) % accepted.size();
            Guid const otherOwnerGuid =
                accepted[otherIndex].lifecycle.ownerGuid;
            MemberBindingGeneration const otherOwnerBinding =
                accepted[otherIndex].ownerBinding;

            std::vector<AuthorizedAssignment> pending;
            Check(authority.CopyPendingAssignmentsForOwner(
                      ownerGuid, ownerBinding, 102u, pending) &&
                  pending.size() == 1u &&
                  pending[0].lifecycle.id == assignment.lifecycle.id,
                  "only the exact addressed Bot binding receives its owner row");

            std::vector<AuthorizedAssignment> wrongOwnerRows;
            bool const wrongOwnerCanPoll =
                authority.CopyPendingAssignmentsForOwner(
                    otherOwnerGuid, otherOwnerBinding, 102u, wrongOwnerRows);
            bool const peerRowLeaked = std::any_of(
                wrongOwnerRows.begin(), wrongOwnerRows.end(),
                [&](AuthorizedAssignment const& row) {
                    return row.lifecycle.id == assignment.lifecycle.id;
                });
            Check(wrongOwnerCanPoll && !peerRowLeaked,
                  "another live Bot cannot read a peer's assignment row");

            AssignmentEvent start;
            start.kind = AssignmentEventKind::Start;
            start.group = assignment.lifecycle.group;
            start.membership = assignment.lifecycle.membership;
            start.hasEncounter = assignment.lifecycle.hasEncounter;
            start.encounter = assignment.lifecycle.encounter;
            start.id = assignment.lifecycle.id;
            start.generation = assignment.lifecycle.generation;
            start.actorGuid = ownerGuid;
            start.actorBinding = ownerBinding;
            start.nowMs = 103u;
            Check(authority.ApplyEvent(start) == AuthorityResult::Accepted,
                  "the addressed owner starts its exact lifecycle generation");

            std::vector<AuthorizedAssignment> inFlight;
            Check(authority.CopyInFlightAssignmentsForOwner(
                      ownerGuid, ownerBinding, 104u, inFlight) &&
                  inFlight.size() == 1u &&
                  inFlight[0].lifecycle.id == assignment.lifecycle.id,
                  "the exact owner can observe its InFlight row at raid scale");

            AssignmentEvent succeed = start;
            succeed.kind = AssignmentEventKind::Succeed;
            succeed.nowMs = 105u;
            Check(authority.ApplyEvent(succeed) == AuthorityResult::Accepted &&
                  authority.ApplyEvent(succeed) == AuthorityResult::Duplicate,
                  "owner terminal and exact replay remain idempotent at raid scale");
            AuthorizedAssignment completed;
            Check(authority.CopyAssignment(
                      assignment.lifecycle.id, completed) &&
                  completed.lifecycle.state == AssignmentState::Satisfied,
                  "completed owner lifecycle is retained as a terminal record");
        }

        Check(authority.ActiveCount() == 0u,
              "5/20/40 lifecycle batch releases all global responsibility slots");
    }
}

void TestProcessWideRegistryAndLifetimeFencing() {
    GroupRaidAssignmentAuthorityRegistry& registry =
        GroupRaidAssignmentAuthorityRegistry::Instance();
    GroupIdentity group = MakeGroup();
    std::shared_ptr<GroupRaidAssignmentAuthority> first = registry.Acquire(group);
    std::shared_ptr<GroupRaidAssignmentAuthority> second = registry.Acquire(group);
    Check(first && second && first.get() == second.get(),
          "all consumers acquire one process-wide authority for a Group lifetime");
    if (!first || !second)
        return;

    first->PublishObservation(MakeObservation(1));
    std::vector<AuthorizedAssignment> accepted;
    Check(second->Arbitrate({MakeCandidate(100, 908, 10)}, 100, accepted) ==
          AuthorityResult::Accepted && accepted.size() == 1 && first->ActiveCount() == 1,
          "separate callers share one global assignment namespace");

    std::vector<std::shared_ptr<GroupRaidAssignmentAuthority> > handles(8);
    std::vector<std::thread> threads;
    for (std::size_t i = 0; i < handles.size(); ++i)
        threads.push_back(std::thread([&registry, &handles, group, i]() {
            handles[i] = registry.Acquire(group);
        }));
    for (std::thread& thread : threads)
        thread.join();
    bool allSame = true;
    for (std::shared_ptr<GroupRaidAssignmentAuthority> const& handle : handles)
        allSame = allSame && handle && handle.get() == first.get();
    Check(allSame, "concurrent consumers cannot create duplicate Group authorities");

    GroupIdentity successor = group;
    ++successor.generation;
    std::shared_ptr<GroupRaidAssignmentAuthority> next = registry.Acquire(successor);
    Check(next && next.get() != first.get(),
          "new Group lifetime receives a distinct authority");
    Check(first->Arbitrate({}, 101, accepted) == AuthorityResult::Retired,
          "superseded authority is fenced even while stale shared handles exist");
    Check(!registry.Acquire(group), "older Group generation cannot resurrect authority");
    Check(registry.Retire(successor), "Group lifetime retirement releases current authority");
    Check(!registry.Acquire(successor), "retired Group lifetime cannot be reacquired");
    GroupIdentity later = successor;
    ++later.generation;
    Check(static_cast<bool>(registry.Acquire(later)),
          "strictly newer Group lifetime can acquire a fresh authority");
    registry.Retire(later);

    GroupIdentity absent = later;
    ++absent.generation;
    std::shared_ptr<GroupRaidAssignmentAuthority> absentAuthority =
        registry.Acquire(absent);
    Check(static_cast<bool>(absentAuthority),
          "new current Group lifetime can acquire after prior retirement");
    std::vector<GroupIdentity> activeGroups;
    Check(registry.RetireAbsentGroups(activeGroups) == 1u,
          "authoritative frame absence retires the Group authority");
    std::vector<AssignmentCandidate> noCandidates;
    Check(absentAuthority->Arbitrate(
              noCandidates, 102, accepted) == AuthorityResult::Retired,
          "absent Group lifetime fences retained authority handles");
    Check(!registry.Acquire(absent),
          "absent Group lifetime remains tombstoned against stale reacquisition");
    GroupIdentity replacement = absent;
    ++replacement.generation;
    Check(static_cast<bool>(registry.Acquire(replacement)),
          "a strictly newer Group lifetime can replace the tombstone");
    registry.Retire(replacement);
}


EncounterObjectiveCandidate MakeObjective(
    Guid subject, std::uint32_t objectiveId, std::uint64_t objectiveGeneration,
    std::uint64_t encounterGeneration, std::uint64_t sourceEpoch,
    std::uint8_t requiredActors = 1, std::uint8_t maximumActors = 1)
{
    EncounterObjectiveCandidate objective;
    objective.identity.encounter.group = MakeGroup();
    objective.identity.encounter.encounterId = 4001u;
    objective.identity.encounter.generation = encounterGeneration;
    objective.identity.objectiveId = objectiveId;
    objective.identity.generation = objectiveGeneration;
    objective.sourceObservationEpoch.value = sourceEpoch;
    objective.subjectGuid = subject;
    objective.subjectPartition = {1u, 1u, 1u};
    objective.requiredActorCount = requiredActors;
    objective.maximumActorCount = maximumActors;
    objective.successEvidence.kind =
        EncounterObjectiveEvidenceKind::ObservedSpellAction;
    objective.successEvidence.spellId = 7001u;
    return objective;
}

AssignmentCandidate MakeObjectiveAssignment(
    Guid owner, EncounterObjectiveCandidate const& objective,
    std::uint32_t seat, std::uint32_t priority,
    std::uint64_t bindingGeneration = 1u)
{
    AssignmentCandidate candidate;
    candidate.slot.responsibility = AssignmentResponsibility::EncounterMechanic;
    candidate.slot.subjectGuid = objective.subjectGuid;
    candidate.slot.discriminator = seat;
    candidate.slot.hasObjective = true;
    candidate.slot.objective = objective.identity;
    candidate.ownerGuid = owner;
    candidate.ownerBinding.value = bindingGeneration;
    candidate.priority = priority;
    candidate.hasObjective = true;
    candidate.objective = objective;
    candidate.hasExpiry = false;
    return candidate;
}

EncounterObservationFrame MakeObjectiveEncounterObservation(
    GroupRaidObservation const& group,
    EncounterObjectiveCandidate const& objective,
    std::uint64_t encounterEpoch, std::uint32_t sampledAtMs)
{
    EncounterObservationFrame encounter;
    encounter.group = group.group;
    encounter.membership = group.membership;
    encounter.encounter = objective.identity.encounter;
    encounter.epoch.value = encounterEpoch;
    encounter.sampledAtMs = sampledAtMs;
    encounter.completeness = ObservationCompleteness::Complete;
    encounter.lifecycle = EncounterLifecycleState::Active;
    for (GroupRaidObservationPartition const& source : group.partitions)
    {
        EncounterObservationPartition partition;
        partition.identity = source.partition;
        partition.epoch.value = encounterEpoch;
        partition.sampledAtMs = sampledAtMs;
        partition.subjectCount = 1u;
        partition.completeness = ObservationCompleteness::Complete;
        partition.fresh = true;
        partition.usable = true;
        encounter.partitions.push_back(partition);
    }
    if (!encounter.partitions.empty())
    {
        EncounterSubjectObservation subject;
        subject.guid = objective.subjectGuid;
        subject.entry = 1u;
        subject.kind = EncounterSubjectKind::Creature;
        subject.sourcePartition = objective.subjectPartition;
        encounter.subjects.push_back(subject);
    }
    return encounter;
}

GroupRaidObservedSpellActionFrame MakeObjectiveSpellFrame(
    GroupRaidObservation const& group,
    EncounterObjectiveCandidate const& objective,
    EncounterObservationFrame const& encounter,
    std::vector<Guid> const& actors, std::uint32_t sampledAtMs)
{
    GroupRaidObservedSpellActionFrame frame;
    frame.group = group.group;
    frame.membership = group.membership;
    frame.groupObservationEpoch = group.epoch;
    frame.encounter = encounter.encounter;
    frame.encounterObservationEpoch = encounter.epoch;
    frame.sampledAtMs = sampledAtMs;
    std::uint64_t runtimeId = sampledAtMs + 1u;
    for (Guid guid : actors)
    {
        GroupRaidObservationMember const* actor = nullptr;
        for (GroupRaidObservationMember const& member : group.members)
            if (member.rosterMember.guid == guid)
                actor = &member;
        if (!actor)
            continue;
        GroupRaidObservedSpellAction action;
        action.encounter = encounter.encounter;
        action.membership = group.membership;
        action.groupObservationEpoch = group.epoch;
        action.encounterObservationEpoch = encounter.epoch;
        action.actorPartition = actor->partition;
        for (GroupRaidObservationPartition const& partition : group.partitions)
            if (partition.partition == actor->partition)
                action.mapPartitionEpoch = partition.epoch;
        action.actorBindingGeneration = actor->mapObservation.bindingGeneration;
        action.spellRuntimeId = runtimeId++;
        action.actorGuid = guid;
        action.targetGuid = objective.subjectGuid;
        action.spellId = objective.successEvidence.spellId;
        action.startedAtMs = sampledAtMs - 100u;
        action.finishedAtMs = sampledAtMs;
        action.castTimeMs = 100u;
        action.actorKind = actor->rosterMember.participantKind;
        frame.actions.push_back(action);
    }
    return frame;
}

void TestObjectiveObservedSpellEvidenceRequiresDistinctActors()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    GroupRaidObservation first = MakeObservation(1u);
    Check(authority.PublishObservation(first) == AuthorityResult::Accepted,
          "observed objective settlement begins with a Complete Group frame");
    EncounterObjectiveCandidate objective =
        MakeObjective(900u, 0x7b01u, 1u, 30u, 1u, 2u, 2u);
    std::vector<AuthorizedAssignment> assigned;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, objective, 0u, 100u),
              MakeObjectiveAssignment(200u, objective, 1u, 90u)},
              120u, assigned) == AuthorityResult::Accepted &&
              assigned.size() == 2u,
          "two distinct Bot owners receive the two required objective seats");
    if (assigned.size() != 2u)
        return;

    EncounterObservationFrame firstEncounter =
        MakeObjectiveEncounterObservation(first, objective, 1u, 120u);
    GroupRaidObservedSpellActionFrame firstEvidence =
        MakeObjectiveSpellFrame(first, objective, firstEncounter, {100u}, 120u);
    std::uint8_t contributors = 0u;
    bool satisfied = false;
    Check(authority.SettleObservedSpellActionEvidence(
              objective, firstEncounter, firstEvidence, 120u, 5000u,
              contributors, satisfied) == AuthorityResult::Accepted &&
              contributors == 1u && !satisfied,
          "one positive actor contributes one of two required seats");
    Check(authority.SettleObservedSpellActionEvidence(
              objective, firstEncounter, firstEvidence, 120u, 5000u,
              contributors, satisfied) == AuthorityResult::Duplicate &&
              contributors == 1u && !satisfied,
          "replaying the same successful cast cannot count one actor twice");
    Check(authority.ActiveCount() == 2u,
          "incomplete contributor cardinality keeps remaining objective work active");

    GroupRaidObservation second = MakeObservation(2u);
    Check(authority.PublishObservation(second) == AuthorityResult::Accepted,
          "the next Complete Group epoch preserves outstanding seats");
    objective.sourceObservationEpoch.value = 2u;
    EncounterObservationFrame secondEncounter =
        MakeObjectiveEncounterObservation(second, objective, 2u, 240u);
    GroupRaidObservedSpellActionFrame secondEvidence =
        MakeObjectiveSpellFrame(second, objective, secondEncounter, {100u, 200u}, 240u);
    Check(authority.SettleObservedSpellActionEvidence(
              objective, secondEncounter, secondEvidence, 240u, 5000u,
              contributors, satisfied) == AuthorityResult::Accepted &&
              contributors == 2u && satisfied,
          "the second distinct actor reaches the objective's required cardinality");

    AuthorizedAssignment settledFirst;
    AuthorizedAssignment settledSecond;
    Check(authority.CopyAssignment(
              assigned[0].lifecycle.id, settledFirst) &&
              settledFirst.lifecycle.state == AssignmentState::Satisfied,
          "the exact contributing Bot seat is satisfied by the Authority evidence transition");
    Check(authority.CopyAssignment(
              assigned[1].lifecycle.id, settledSecond) &&
              settledSecond.lifecycle.state == AssignmentState::Satisfied,
          "the second contributing Bot seat is also satisfied");
    Check(authority.ActiveCount() == 0u,
          "successful objective settlement releases every shared assignment slot");

    GroupRaidObservation third = MakeObservation(3u);
    Check(authority.PublishObservation(third) == AuthorityResult::Accepted,
          "a newer Complete Group epoch can continue after objective completion");
    objective.sourceObservationEpoch.value = 3u;
    std::vector<AuthorizedAssignment> duplicateGeneration;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, objective, 0u, 100u),
              MakeObjectiveAssignment(200u, objective, 1u, 90u)},
              360u, duplicateGeneration) == AuthorityResult::Accepted &&
              duplicateGeneration.empty(),
          "a settled objective generation cannot be assigned again");
}

void TestObjectiveOwnerDeathReleasesSeatWithoutTreatingUnknownAsDead()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    GroupRaidObservation initial = MakeObservation(1u);
    Check(authority.PublishObservation(initial) == AuthorityResult::Accepted,
          "objective owner death test starts with a Complete Group frame");

    EncounterObjectiveCandidate objective =
        MakeObjective(900u, 0x7b40u, 1u, 40u, 1u, 1u, 1u);
    std::vector<AuthorizedAssignment> assigned;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, objective, 0u, 100u)},
              120u, assigned) == AuthorityResult::Accepted &&
              assigned.size() == 1u,
          "a current Bot can own an objective while Combat life state is unavailable");
    if (assigned.empty())
        return;

    // The default false value is not evidence without MemberFieldCombat.
    GroupRaidObservation unknownLife = MakeObservation(2u);
    Check(authority.PublishObservation(unknownLife) == AuthorityResult::Accepted &&
              authority.ActiveCount() == 1u,
          "missing Combat fields preserve the active objective assignment");

    GroupRaidObservation deadOwner = MakeObservation(3u);
    for (GroupRaidObservationMember& member : deadOwner.members)
    {
        member.mapObservation.validFields |= MemberFieldCombat;
        member.mapObservation.alive = member.rosterMember.guid != 100u;
    }
    Check(authority.PublishObservation(deadOwner) == AuthorityResult::Accepted &&
              authority.ActiveCount() == 0u,
          "explicit death on the exact current Bot binding cancels its objective assignment");
    AuthorizedAssignment cancelled;
    Check(authority.CopyAssignment(assigned.front().lifecycle.id, cancelled) &&
              cancelled.lifecycle.state == AssignmentState::Cancelled,
          "dead-owner recovery uses the shared Cancel lifecycle and releases its slot");

    objective.sourceObservationEpoch.value = 3u;
    std::vector<AuthorizedAssignment> replacement;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(200u, objective, 0u, 90u)},
              360u, replacement) == AuthorityResult::Accepted &&
              replacement.size() == 1u &&
              replacement.front().lifecycle.ownerGuid == 200u,
          "another current Bot reacquires the released objective seat");

    GroupRaidAssignmentAuthority deadCandidateAuthority(MakeGroup());
    GroupRaidObservation explicitlyDead = MakeObservation(1u);
    for (GroupRaidObservationMember& member : explicitlyDead.members)
    {
        member.mapObservation.validFields |= MemberFieldCombat;
        member.mapObservation.alive = member.rosterMember.guid != 100u;
    }
    Check(deadCandidateAuthority.PublishObservation(explicitlyDead) ==
              AuthorityResult::Accepted,
          "initial-arbitration fixture has an explicit dead owner observation");
    EncounterObjectiveCandidate deadCandidateObjective = objective;
    deadCandidateObjective.sourceObservationEpoch.value = 1u;
    std::vector<AuthorizedAssignment> rejected;
    Check(deadCandidateAuthority.Arbitrate({
              MakeObjectiveAssignment(100u, deadCandidateObjective, 0u, 100u)},
              120u, rejected) == AuthorityResult::Accepted && rejected.empty(),
          "a Bot explicitly observed dead cannot receive a new objective assignment");
}

void TestObjectiveSubjectIdentityIncludesMapLifetime()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    GroupRaidObservation observation = MakeObservation(1u);
    MapPartitionIdentity const firstPartition = observation.partitions.front().partition;
    MapPartitionIdentity secondPartition = firstPartition;
    secondPartition.mapId = 2u;
    secondPartition.instanceId = 2u;
    observation.partitions.front().memberCount = 1u;
    GroupRaidObservationPartition secondMap = observation.partitions.front();
    secondMap.partition = secondPartition;
    secondMap.memberCount = 1u;
    observation.partitions.push_back(secondMap);
    observation.members[1].partition = secondPartition;
    Check(authority.PublishObservation(observation) == AuthorityResult::Accepted,
          "two-Map Group observation accepts a raid shard with a repeated Creature GUID");

    EncounterObjectiveCandidate firstTarget =
        MakeObjective(900u, 0x7b3fu, 1u, 39u, 1u, 1u, 1u);
    Check(authority.ReconcileEncounterLifecycle(
              firstTarget.identity.encounter, true) == AuthorityResult::Accepted,
          "exact Map-lifetime target identity registers under the Active Encounter");
    std::vector<AuthorizedAssignment> assigned;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, firstTarget, 0u, 100u)},
              120u, assigned) == AuthorityResult::Accepted &&
              assigned.size() == 1u,
          "first Map shard can reserve work for its target GUID");
    if (assigned.empty())
        return;

    EncounterObservationFrame alive =
        MakeObjectiveEncounterObservation(observation, firstTarget, 1u, 140u);
    alive.subjects.front().alive = EncounterFactState::False;
    Check(authority.ReconcileObjectiveSubjectLife(
              alive, 140u, 5000u) == AuthorityResult::Accepted &&
              authority.ActiveCount() == 0u,
          "the first Map lifetime's explicit target death retires only its exact seat");

    GroupRaidObservation next = observation;
    next.epoch.value = 2u;
    for (GroupRaidObservationPartition& partition : next.partitions)
        partition.epoch.value = 2u;
    Check(authority.PublishObservation(next) == AuthorityResult::Accepted,
          "a new Group epoch retains both exact Map partitions");
    EncounterObjectiveCandidate sameGuidOtherMap =
        MakeObjective(900u, 0x7b3eu, 1u, 39u, 2u, 1u, 1u);
    sameGuidOtherMap.subjectPartition = secondPartition;
    EncounterObjectiveCandidate firstMapOtherSubject =
        MakeObjective(901u, 0x7b3du, 1u, 39u, 2u, 1u, 1u);
    firstMapOtherSubject.subjectPartition = firstPartition;
    std::vector<AuthorizedAssignment> otherMapAssigned;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, sameGuidOtherMap, 0u, 100u),
              MakeObjectiveAssignment(100u, firstMapOtherSubject, 0u, 90u)},
              180u, otherMapAssigned) == AuthorityResult::Accepted &&
              otherMapAssigned.size() == 2u,
          "equal GUIDs on separate Map lifetimes can own independent objective seats");

    EncounterObservationFrame foreignRemoval =
        MakeObjectiveEncounterObservation(next, sameGuidOtherMap, 2u, 220u);
    foreignRemoval.completeness = ObservationCompleteness::Partial;
    for (EncounterObservationPartition& partition : foreignRemoval.partitions)
        partition.completeness = ObservationCompleteness::Partial;
    foreignRemoval.subjects.clear();
    EncounterSubjectRemovalObservation otherMapRemoval;
    otherMapRemoval.guid = 900u;
    otherMapRemoval.entry = 14507u;
    otherMapRemoval.kind = EncounterSubjectKind::Creature;
    otherMapRemoval.sourcePartition = firstPartition;
    foreignRemoval.removedSubjects.push_back(otherMapRemoval);
    Check(authority.ReconcileObjectiveSubjectLife(
              foreignRemoval, 220u, 5000u) == AuthorityResult::Accepted &&
              authority.ActiveCount() == 2u,
          "terminal removal for one Map lifetime does not cancel the same GUID on a peer Map");

    EncounterObservationFrame overflow =
        MakeObjectiveEncounterObservation(next, sameGuidOtherMap, 3u, 240u);
    overflow.completeness = ObservationCompleteness::Partial;
    for (EncounterObservationPartition& partition : overflow.partitions)
        partition.completeness = ObservationCompleteness::Partial;
    overflow.removedSubjectPartitionsTruncated.push_back(secondPartition);
    Check(authority.ReconcileObjectiveSubjectLife(
              overflow, 240u, 5000u) == AuthorityResult::Accepted &&
              authority.ActiveCount() == 1u,
          "removal-history overflow cancels only active objectives on the exact affected Map lifetime");
    AuthorizedAssignment cancelledShard;
    AuthorizedAssignment preservedShard;
    Check(authority.CopyAssignment(
              otherMapAssigned[0].lifecycle.id, cancelledShard) &&
          authority.CopyAssignment(
              otherMapAssigned[1].lifecycle.id, preservedShard) &&
          cancelledShard.lifecycle.state == AssignmentState::Cancelled &&
          preservedShard.lifecycle.state == AssignmentState::Assigned,
          "Map-local overflow uses shared cancellation and preserves peer-Map work");

    GroupRaidObservation afterOverflow = next;
    afterOverflow.epoch.value = 3u;
    for (GroupRaidObservationPartition& partition : afterOverflow.partitions)
        partition.epoch.value = 3u;
    Check(authority.PublishObservation(afterOverflow) == AuthorityResult::Accepted,
          "new Group epoch continues with the unaffected Map partition");
    EncounterObjectiveCandidate nextFirstMap =
        MakeObjective(902u, 0x7b3cu, 1u, 39u, 3u, 1u, 1u);
    nextFirstMap.subjectPartition = firstPartition;
    EncounterObjectiveCandidate nextSecondMap =
        MakeObjective(903u, 0x7b3bu, 1u, 39u, 3u, 1u, 1u);
    nextSecondMap.subjectPartition = secondPartition;
    std::vector<AuthorizedAssignment> afterOverflowAssignments;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, nextFirstMap, 0u, 100u),
              MakeObjectiveAssignment(100u, nextSecondMap, 0u, 90u)},
              260u, afterOverflowAssignments) == AuthorityResult::Accepted &&
              afterOverflowAssignments.size() == 1u &&
              afterOverflowAssignments.front().objective.subjectPartition ==
                  firstPartition,
          "truncated removal history fences new objectives only on its Map lifetime");

    EncounterObservationFrame truncatedEvidence =
        MakeObjectiveEncounterObservation(
            afterOverflow, nextSecondMap, 4u, 280u);
    GroupRaidObservedSpellActionFrame lateMapEvidence =
        MakeObjectiveSpellFrame(
            afterOverflow, nextSecondMap, truncatedEvidence, {100u}, 280u);
    std::uint8_t truncatedContributors = 0u;
    bool truncatedSatisfied = false;
    Check(authority.SettleObservedSpellActionEvidence(
              nextSecondMap, truncatedEvidence, lateMapEvidence,
              280u, 5000u, truncatedContributors,
              truncatedSatisfied) == AuthorityResult::LifecycleRejected,
          "terminal evidence cannot settle objectives on a Map with truncated removal history");
}

void TestObjectiveTargetTerminalRemovalReleasesAndFencesExactMapSubject()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    GroupRaidObservation first = MakeObservation(1u);
    Check(authority.PublishObservation(first) == AuthorityResult::Accepted,
          "terminal target removal begins from a Complete Group observation");

    EncounterObjectiveCandidate objective =
        MakeObjective(900u, 0x7b45u, 1u, 40u, 1u, 1u, 1u);
    Check(authority.ReconcileEncounterLifecycle(
              objective.identity.encounter, true) == AuthorityResult::Accepted,
          "terminal removal test registers the exact Active Encounter");

    std::vector<AuthorizedAssignment> assigned;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, objective, 0u, 100u)},
              120u, assigned) == AuthorityResult::Accepted &&
              assigned.size() == 1u,
          "a Bot initially receives the exact Map-bound Objective seat");
    if (assigned.empty())
        return;

    EncounterObservationFrame removed =
        MakeObjectiveEncounterObservation(first, objective, 1u, 180u);
    removed.completeness = ObservationCompleteness::Partial;
    removed.partitions.front().completeness = ObservationCompleteness::Partial;
    removed.subjects.clear();
    EncounterSubjectRemovalObservation terminal;
    terminal.guid = objective.subjectGuid;
    terminal.entry = 14507u;
    terminal.kind = EncounterSubjectKind::Creature;
    terminal.sourcePartition = objective.subjectPartition;
    removed.removedSubjects.push_back(terminal);
    Check(authority.ReconcileObjectiveSubjectLife(
              removed, 180u, 5000u) == AuthorityResult::Accepted &&
              authority.ActiveCount() == 0u,
          "an exact terminal removal cancels the target seat despite Partial subject census");

    AuthorizedAssignment cancelled;
    Check(authority.CopyAssignment(
              assigned.front().lifecycle.id, cancelled) &&
          cancelled.lifecycle.state == AssignmentState::Cancelled,
          "terminal object removal uses shared Cancel lifecycle and releases its slot");

    GroupRaidObservedSpellActionFrame lateEvidence =
        MakeObjectiveSpellFrame(first, objective, removed, {100u}, 180u);
    std::uint8_t contributors = 0u;
    bool satisfied = false;
    Check(authority.SettleObservedSpellActionEvidence(
              objective, removed, lateEvidence, 180u, 5000u,
              contributors, satisfied) == AuthorityResult::LifecycleRejected,
          "positive Spell evidence cannot settle after its exact target was removed");

    GroupRaidObservation second = MakeObservation(2u);
    Check(authority.PublishObservation(second) == AuthorityResult::Accepted,
          "new Group epoch can arbitrate after exact terminal removal");
    objective.sourceObservationEpoch.value = 2u;
    std::vector<AuthorizedAssignment> blocked;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(200u, objective, 0u, 100u)},
              240u, blocked) == AuthorityResult::Accepted && blocked.empty(),
          "a fresh candidate cannot reacquire a terminally removed Map-local GUID");

    GroupRaidObservation third = MakeObservation(3u);
    Check(authority.PublishObservation(third) == AuthorityResult::Accepted,
          "next Group epoch remains available for a positively reappearing target");
    objective.sourceObservationEpoch.value = 3u;
    EncounterObservationFrame reappeared =
        MakeObjectiveEncounterObservation(third, objective, 2u, 300u);
    reappeared.subjects.front().alive = EncounterFactState::True;
    Check(authority.ReconcileObjectiveSubjectLife(
              reappeared, 300u, 5000u) == AuthorityResult::Accepted,
          "a positive current subject observation clears its exact removal fence");
    std::vector<AuthorizedAssignment> reacquired;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(200u, objective, 0u, 100u)},
              300u, reacquired) == AuthorityResult::Accepted &&
              reacquired.size() == 1u,
          "positive reappearance permits a newly arbitrated assignment without reviving the cancelled one");
}

void TestObjectiveSubjectDeathReleasesSeatsWithoutTreatingAbsenceAsDeath()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    GroupRaidObservation first = MakeObservation(1u);
    Check(authority.PublishObservation(first) == AuthorityResult::Accepted,
          "objective subject death starts from a Complete Group frame");

    EncounterObjectiveCandidate objective =
        MakeObjective(900u, 0x7b40u, 1u, 40u, 1u, 1u, 1u);
    Check(authority.ReconcileEncounterLifecycle(
              objective.identity.encounter, true) == AuthorityResult::Accepted,
          "subject death test registers the exact Active Encounter generation");

    std::vector<AuthorizedAssignment> assigned;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, objective, 0u, 100u)},
              120u, assigned) == AuthorityResult::Accepted &&
              assigned.size() == 1u,
          "a current Bot receives the target-bound Objective seat");
    if (assigned.empty())
        return;

    EncounterObservationFrame noSubject =
        MakeObjectiveEncounterObservation(first, objective, 1u, 180u);
    noSubject.completeness = ObservationCompleteness::Partial;
    noSubject.partitions.front().completeness = ObservationCompleteness::Partial;
    noSubject.subjects.clear();
    Check(authority.ReconcileObjectiveSubjectLife(noSubject, 180u, 5000u) ==
              AuthorityResult::Accepted && authority.ActiveCount() == 1u,
          "a missing subject in a Partial census does not imply despawn or death");

    EncounterObservationFrame unknownLife =
        MakeObjectiveEncounterObservation(first, objective, 2u, 240u);
    unknownLife.completeness = ObservationCompleteness::Partial;
    unknownLife.partitions.front().completeness = ObservationCompleteness::Partial;
    Check(authority.ReconcileObjectiveSubjectLife(
              unknownLife, 240u, 5000u) == AuthorityResult::Accepted &&
              authority.ActiveCount() == 1u,
          "an Unknown Creature life fact preserves the active Objective seat");

    EncounterObservationFrame staleLife =
        MakeObjectiveEncounterObservation(first, objective, 3u, 100u);
    staleLife.completeness = ObservationCompleteness::Partial;
    staleLife.partitions.front().completeness = ObservationCompleteness::Partial;
    staleLife.subjects.front().alive = EncounterFactState::False;
    Check(authority.ReconcileObjectiveSubjectLife(
              staleLife, 5000u, 100u) == AuthorityResult::IncompleteObservation &&
              authority.ActiveCount() == 1u,
          "a stale target-life frame cannot retire current work");

    EncounterObservationFrame foreignLifetime =
        MakeObjectiveEncounterObservation(first, objective, 4u, 300u);
    foreignLifetime.completeness = ObservationCompleteness::Partial;
    foreignLifetime.partitions.front().completeness = ObservationCompleteness::Partial;
    foreignLifetime.subjects.front().alive = EncounterFactState::False;
    ++foreignLifetime.subjects.front().sourcePartition.lifetimeGeneration;
    Check(authority.ReconcileObjectiveSubjectLife(
              foreignLifetime, 300u, 5000u) == AuthorityResult::Accepted &&
              authority.ActiveCount() == 1u,
          "the same GUID from a different Map lifetime cannot retire the assignment");

    EncounterObservationFrame deadLife =
        MakeObjectiveEncounterObservation(first, objective, 5u, 360u);
    deadLife.completeness = ObservationCompleteness::Partial;
    deadLife.partitions.front().completeness = ObservationCompleteness::Partial;
    deadLife.subjects.front().alive = EncounterFactState::False;
    Check(authority.ReconcileObjectiveSubjectLife(
              deadLife, 360u, 5000u) == AuthorityResult::Accepted &&
              authority.ActiveCount() == 0u,
          "an explicitly dead Creature in a fresh Partial Map frame cancels its Objective");

    EncounterObservationFrame staleAlive =
        MakeObjectiveEncounterObservation(first, objective, 4u, 350u);
    staleAlive.completeness = ObservationCompleteness::Partial;
    staleAlive.partitions.front().completeness = ObservationCompleteness::Partial;
    staleAlive.subjects.front().alive = EncounterFactState::True;
    Check(authority.ReconcileObjectiveSubjectLife(
              staleAlive, 370u, 5000u) == AuthorityResult::StaleObservation &&
              authority.ActiveCount() == 0u,
          "an older Alive frame cannot reverse the newer explicit death fact");

    AuthorizedAssignment cancelled;
    Check(authority.CopyAssignment(
              assigned.front().lifecycle.id, cancelled) &&
              cancelled.lifecycle.state == AssignmentState::Cancelled,
          "target death uses the shared Cancel lifecycle and releases the global slot");

    GroupRaidObservedSpellActionFrame lateEvidence =
        MakeObjectiveSpellFrame(first, objective, deadLife, {100u}, 360u);
    std::uint8_t lateContributors = 0u;
    bool lateSatisfied = false;
    Check(authority.SettleObservedSpellActionEvidence(
              objective, deadLife, lateEvidence, 360u, 5000u,
              lateContributors, lateSatisfied) == AuthorityResult::LifecycleRejected,
          "positive Spell evidence cannot settle work after its exact target is known dead");

    GroupRaidObservation second = MakeObservation(2u);
    Check(authority.PublishObservation(second) == AuthorityResult::Accepted,
          "a newer Complete Group frame can arbitrate after target death");
    objective.sourceObservationEpoch.value = 2u;
    EncounterObjectiveCandidate otherObjective =
        MakeObjective(901u, 0x7b41u, 1u, 40u, 2u, 1u, 1u);
    otherObjective.sourceObservationEpoch.value = 2u;
    std::vector<AuthorizedAssignment> afterDeath;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(200u, objective, 0u, 100u),
              MakeObjectiveAssignment(200u, otherObjective, 0u, 90u)},
              420u, afterDeath) == AuthorityResult::Accepted &&
              afterDeath.size() == 1u &&
              afterDeath.front().slot.subjectGuid == otherObjective.subjectGuid,
          "the dead target is blocked while an unrelated live objective remains assignable");

    GroupRaidObservation third = MakeObservation(3u);
    Check(authority.PublishObservation(third) == AuthorityResult::Accepted,
          "the following Group observation opens a fresh candidate batch");
    objective.sourceObservationEpoch.value = 3u;
    EncounterObservationFrame respawned =
        MakeObjectiveEncounterObservation(third, objective, 6u, 480u);
    respawned.subjects.front().alive = EncounterFactState::True;
    Check(authority.ReconcileObjectiveSubjectLife(
              respawned, 480u, 5000u) == AuthorityResult::Accepted,
          "an exact current observation of the same GUID alive clears the death fence");
    std::vector<AuthorizedAssignment> reacquired;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(200u, objective, 0u, 100u)},
              540u, reacquired) == AuthorityResult::Accepted &&
              reacquired.size() == 1u,
          "a respawned target can receive new Objective ownership after fresh arbitration");
}

void TestEncounterLifecycleRetiresObjectiveAssignmentsAndEvidence()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    GroupRaidObservation first = MakeObservation(1u);
    Check(authority.PublishObservation(first) == AuthorityResult::Accepted,
          "Encounter lifecycle cleanup starts with a Complete Group observation");

    EncounterObjectiveCandidate objective =
        MakeObjective(900u, 0x7b30u, 1u, 30u, 1u, 2u, 2u);
    Check(authority.ReconcileEncounterLifecycle(
              objective.identity.encounter, true) == AuthorityResult::Accepted,
          "a current Active Encounter generation is registered with the Authority");

    std::vector<AuthorizedAssignment> assigned;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, objective, 0u, 100u),
              MakeObjectiveAssignment(200u, objective, 1u, 90u)},
              120u, assigned) == AuthorityResult::Accepted &&
              assigned.size() == 2u,
          "active Encounter objectives receive two Group-wide responsibility seats");
    if (assigned.size() != 2u)
        return;

    EncounterObservationFrame activeEncounter =
        MakeObjectiveEncounterObservation(first, objective, 1u, 120u);
    GroupRaidObservedSpellActionFrame firstEvidence =
        MakeObjectiveSpellFrame(first, objective, activeEncounter, {100u}, 120u);
    std::uint8_t contributors = 0u;
    bool satisfied = false;
    Check(authority.SettleObservedSpellActionEvidence(
              objective, activeEncounter, firstEvidence, 120u, 5000u,
              contributors, satisfied) == AuthorityResult::Accepted &&
              contributors == 1u && !satisfied,
          "one positive Spell contributor is retained while the objective remains incomplete");

    Check(authority.ReconcileEncounterLifecycle(
              objective.identity.encounter, false) == AuthorityResult::Accepted,
          "a complete authoritative Ended frame closes the exact Encounter generation");
    Check(authority.ActiveCount() == 0u,
          "Encounter end immediately releases every outstanding objective assignment");
    for (AuthorizedAssignment const& original : assigned)
    {
        AuthorizedAssignment retired;
        Check(authority.CopyAssignment(original.lifecycle.id, retired) &&
                  retired.lifecycle.state == AssignmentState::Cancelled,
              "Encounter end transitions each active objective seat through Cancel");
    }
    std::vector<AuthorizedAssignment> active;
    Check(authority.CopyActiveObjectiveAssignments(130u, active) &&
              active.empty(),
          "closed Encounter objective seats are no longer exported to Map executors");

    contributors = 99u;
    satisfied = true;
    Check(authority.SettleObservedSpellActionEvidence(
              objective, activeEncounter, firstEvidence, 130u, 5000u,
              contributors, satisfied) == AuthorityResult::LifecycleRejected &&
              contributors == 0u && !satisfied,
          "late positive evidence cannot recreate a ledger after the Encounter is Ended");

    GroupRaidObservation second = MakeObservation(2u);
    Check(authority.PublishObservation(second) == AuthorityResult::Accepted,
          "a later Complete Group frame can open a successor Encounter");
    EncounterIdentity successor = objective.identity.encounter;
    successor.encounterId = 4002u;
    successor.generation = 31u;
    Check(authority.ReconcileEncounterLifecycle(successor, true) ==
              AuthorityResult::Accepted,
          "a new Active Encounter generation replaces the closed lifecycle token");

    EncounterObjectiveCandidate nextObjective =
        MakeObjective(901u, 0x7b31u, 1u, 31u, 2u, 1u, 1u);
    nextObjective.identity.encounter = successor;
    std::vector<AuthorizedAssignment> nextAssigned;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, nextObjective, 0u, 100u)},
              240u, nextAssigned) == AuthorityResult::Accepted &&
              nextAssigned.size() == 1u,
          "the successor Encounter can acquire new objective work");

    GroupRaidObservation third = MakeObservation(3u);
    Check(authority.PublishObservation(third) == AuthorityResult::Accepted,
          "another Group epoch allows stale-generation rejection coverage");
    EncounterObjectiveCandidate staleObjective = objective;
    staleObjective.sourceObservationEpoch.value = 3u;
    std::vector<AuthorizedAssignment> stale;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(200u, staleObjective, 0u, 100u)},
              360u, stale) == AuthorityResult::Accepted && stale.empty(),
          "a delayed candidate from an ended Encounter cannot displace successor work");
}

void TestObjectiveEvidenceSelectionIsStableAcrossFrameOrder()
{
    auto settle = [](std::vector<Guid> const& actorOrder,
                     AssignmentState& owner100State,
                     AssignmentState& owner200State,
                     std::uint8_t& contributorCount)
    {
        GroupRaidAssignmentAuthority authority(MakeGroup());
        GroupRaidObservation observation = MakeObservation(1u);
        if (authority.PublishObservation(observation) != AuthorityResult::Accepted)
            return false;

        EncounterObjectiveCandidate objective =
            MakeObjective(900u, 0x7b06u, 1u, 35u, 1u, 1u, 2u);
        std::vector<AuthorizedAssignment> assigned;
        if (authority.Arbitrate({
                MakeObjectiveAssignment(100u, objective, 0u, 100u),
                MakeObjectiveAssignment(200u, objective, 1u, 90u)},
                120u, assigned) != AuthorityResult::Accepted ||
            assigned.size() != 2u)
            return false;

        EncounterObservationFrame encounter =
            MakeObjectiveEncounterObservation(observation, objective, 1u, 120u);
        GroupRaidObservedSpellActionFrame evidence =
            MakeObjectiveSpellFrame(observation, objective, encounter,
                                    actorOrder, 120u);
        bool satisfied = false;
        AuthorityResult const result =
            authority.SettleObservedSpellActionEvidence(
                objective, encounter, evidence, 120u, 5000u,
                contributorCount, satisfied);
        if (result != AuthorityResult::Accepted || !satisfied ||
            contributorCount != 1u)
            return false;

        AuthorizedAssignment originalOwner100;
        AuthorizedAssignment originalOwner200;
        bool foundOwner100 = false;
        bool foundOwner200 = false;
        for (AuthorizedAssignment const& assignment : assigned)
            if (assignment.lifecycle.ownerGuid == 100u)
            {
                originalOwner100 = assignment;
                foundOwner100 = true;
            }
            else if (assignment.lifecycle.ownerGuid == 200u)
            {
                originalOwner200 = assignment;
                foundOwner200 = true;
            }
        AuthorizedAssignment owner100;
        AuthorizedAssignment owner200;
        if (!foundOwner100 || !foundOwner200 ||
            !authority.CopyAssignment(originalOwner100.lifecycle.id, owner100) ||
            !authority.CopyAssignment(originalOwner200.lifecycle.id, owner200))
            return false;
        owner100State = owner100.lifecycle.state;
        owner200State = owner200.lifecycle.state;
        return authority.ActiveCount() == 0u;
    };

    AssignmentState forwardOwner100 = AssignmentState::Proposed;
    AssignmentState forwardOwner200 = AssignmentState::Proposed;
    AssignmentState reverseOwner100 = AssignmentState::Proposed;
    AssignmentState reverseOwner200 = AssignmentState::Proposed;
    std::uint8_t forwardCount = 0u;
    std::uint8_t reverseCount = 0u;
    Check(settle({100u, 200u}, forwardOwner100, forwardOwner200, forwardCount),
          "forward observer order settles one bounded objective contributor");
    Check(settle({200u, 100u}, reverseOwner100, reverseOwner200, reverseCount),
          "reverse observer order settles one bounded objective contributor");
    Check(forwardCount == 1u && reverseCount == 1u,
          "observer order cannot change the required distinct-contributor count");
    Check(forwardOwner100 == AssignmentState::Satisfied &&
              forwardOwner200 == AssignmentState::Cancelled &&
              reverseOwner100 == forwardOwner100 &&
              reverseOwner200 == forwardOwner200,
          "the same stable GUID is selected regardless of Map callback arrival order");
}

void TestObjectiveEvidenceRefreshesContributorBindingWithoutDoubleCounting()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    GroupRaidObservation first = MakeObservation(1u);
    Check(authority.PublishObservation(first) == AuthorityResult::Accepted,
          "binding refresh test starts from a Complete Group frame");
    EncounterObjectiveCandidate objective =
        MakeObjective(900u, 0x7b04u, 1u, 33u, 1u, 2u, 2u);
    std::vector<AuthorizedAssignment> initialSeats;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, objective, 0u, 100u),
              MakeObjectiveAssignment(200u, objective, 1u, 90u)},
              120u, initialSeats) == AuthorityResult::Accepted &&
              initialSeats.size() == 2u,
          "two Bot seats are initially reserved for the two-contributor objective");
    if (initialSeats.size() != 2u)
        return;

    EncounterObservationFrame firstEncounter =
        MakeObjectiveEncounterObservation(first, objective, 1u, 120u);
    GroupRaidObservedSpellActionFrame firstEvidence =
        MakeObjectiveSpellFrame(first, objective, firstEncounter, {100u}, 120u);
    std::uint8_t contributors = 0u;
    bool satisfied = false;
    Check(authority.SettleObservedSpellActionEvidence(
              objective, firstEncounter, firstEvidence, 120u, 5000u,
              contributors, satisfied) == AuthorityResult::Accepted &&
              contributors == 1u && !satisfied,
          "the first binding of Bot 100 contributes one distinct actor");

    GroupRaidObservation rebound = MakeObservation(
        2u, 1u, ObservationCompleteness::Complete, 2u);
    Check(authority.PublishObservation(rebound) == AuthorityResult::Accepted,
          "new current Bot bindings supersede old assignment bindings");
    objective.sourceObservationEpoch.value = 2u;
    std::vector<AuthorizedAssignment> reboundSeats;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, objective, 0u, 100u, 2u),
              MakeObjectiveAssignment(200u, objective, 1u, 90u, 2u)},
              240u, reboundSeats) == AuthorityResult::Accepted &&
              reboundSeats.size() == 2u,
          "both objective seats can be re-acquired under the new bindings");
    if (reboundSeats.size() != 2u)
        return;

    EncounterObservationFrame secondEncounter =
        MakeObjectiveEncounterObservation(rebound, objective, 2u, 260u);
    GroupRaidObservedSpellActionFrame sameActorNewBinding =
        MakeObjectiveSpellFrame(rebound, objective, secondEncounter, {100u}, 260u);
    Check(authority.SettleObservedSpellActionEvidence(
              objective, secondEncounter, sameActorNewBinding, 260u, 5000u,
              contributors, satisfied) == AuthorityResult::Accepted &&
              contributors == 1u && !satisfied,
          "the same stable GUID under a new binding refreshes provenance but does not count twice");

    EncounterObservationFrame thirdEncounter =
        MakeObjectiveEncounterObservation(rebound, objective, 3u, 280u);
    GroupRaidObservedSpellActionFrame secondActor =
        MakeObjectiveSpellFrame(rebound, objective, thirdEncounter, {200u}, 280u);
    Check(authority.SettleObservedSpellActionEvidence(
              objective, thirdEncounter, secondActor, 280u, 5000u,
              contributors, satisfied) == AuthorityResult::Accepted &&
              contributors == 2u && satisfied,
          "a second stable GUID reaches the required distinct contributor count");

    AuthorizedAssignment settledFirst;
    AuthorizedAssignment settledSecond;
    Check(authority.CopyAssignment(
              reboundSeats[0].lifecycle.id, settledFirst) &&
              settledFirst.lifecycle.state == AssignmentState::Satisfied,
          "the rebound first Bot seat settles against its refreshed binding");
    Check(authority.CopyAssignment(
              reboundSeats[1].lifecycle.id, settledSecond) &&
              settledSecond.lifecycle.state == AssignmentState::Satisfied,
          "the second Bot seat settles through the same Authority evidence frame");
}

void TestHumanObservedEvidenceCompletesWithoutBotOwnerImpersonation()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    GroupRaidObservation observation = MakeObservation(1u);
    observation.members[1].rosterMember.participantKind = GroupParticipantKind::Human;
    observation.members[1].rosterMember.participantProvenance =
        GroupParticipantProvenance::LiveWorldSession;
    Check(authority.PublishObservation(observation) == AuthorityResult::Accepted,
          "Human contributions share the same Complete Group observation contract");
    EncounterObjectiveCandidate objective =
        MakeObjective(900u, 0x7b02u, 1u, 31u, 1u, 1u, 1u);
    std::vector<AuthorizedAssignment> assigned;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, objective, 0u, 100u)},
              120u, assigned) == AuthorityResult::Accepted &&
              assigned.size() == 1u,
          "the Bot owner receives the available objective execution seat");
    if (assigned.empty())
        return;

    AssignmentEvent forged;
    forged.kind = AssignmentEventKind::SatisfyByEvidence;
    forged.group = assigned[0].lifecycle.group;
    forged.membership = assigned[0].lifecycle.membership;
    forged.hasEncounter = assigned[0].lifecycle.hasEncounter;
    forged.encounter = assigned[0].lifecycle.encounter;
    forged.hasObjective = assigned[0].lifecycle.hasObjective;
    forged.objective = assigned[0].lifecycle.objective;
    forged.id = assigned[0].lifecycle.id;
    forged.generation = assigned[0].lifecycle.generation;
    forged.nowMs = 121u;
    Check(authority.ApplyEvent(forged) == AuthorityResult::LifecycleRejected,
          "owner/event ingress cannot forge the internal evidence terminal");

    EncounterObservationFrame encounter =
        MakeObjectiveEncounterObservation(observation, objective, 1u, 120u);
    GroupRaidObservedSpellActionFrame evidence =
        MakeObjectiveSpellFrame(observation, objective, encounter, {200u}, 120u);
    std::uint8_t contributors = 0u;
    bool satisfied = false;
    Check(authority.SettleObservedSpellActionEvidence(
              objective, encounter, evidence, 120u, 5000u,
              contributors, satisfied) == AuthorityResult::Accepted &&
              contributors == 1u && satisfied,
          "one Human positive action can satisfy an unpinned one-actor objective");
    AuthorizedAssignment retiredBotSeat;
    Check(authority.CopyAssignment(assigned[0].lifecycle.id, retiredBotSeat) &&
              retiredBotSeat.lifecycle.state == AssignmentState::Cancelled &&
              authority.ActiveCount() == 0u,
          "Human evidence cancels obsolete Bot work without impersonating its owner");
}

void TestObservedSpellEvidenceDoesNotSatisfyExpiredAssignment()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    GroupRaidObservation observation = MakeObservation(1u);
    Check(authority.PublishObservation(observation) == AuthorityResult::Accepted,
          "expired-seat evidence test begins with a Complete Group observation");
    EncounterObjectiveCandidate objective =
        MakeObjective(900u, 0x7b05u, 1u, 34u, 1u, 1u, 1u);
    AssignmentCandidate candidate =
        MakeObjectiveAssignment(100u, objective, 0u, 100u);
    candidate.hasExpiry = true;
    candidate.expiresAtMs = 200u;
    std::vector<AuthorizedAssignment> assigned;
    Check(authority.Arbitrate({candidate}, 120u, assigned) ==
              AuthorityResult::Accepted && assigned.size() == 1u,
          "objective execution seat is assigned with an earlier lease deadline");
    if (assigned.empty())
        return;

    EncounterObservationFrame encounter =
        MakeObjectiveEncounterObservation(observation, objective, 1u, 240u);
    GroupRaidObservedSpellActionFrame evidence =
        MakeObjectiveSpellFrame(observation, objective, encounter, {100u}, 240u);
    std::uint8_t contributors = 0u;
    bool satisfied = false;
    Check(authority.SettleObservedSpellActionEvidence(
              objective, encounter, evidence, 240u, 5000u,
              contributors, satisfied) == AuthorityResult::Accepted &&
              contributors == 1u && satisfied,
          "the objective may be satisfied by positive evidence after the seat lease elapsed");
    AuthorizedAssignment expired;
    Check(authority.CopyAssignment(assigned[0].lifecycle.id, expired) &&
              expired.lifecycle.state == AssignmentState::Expired,
          "the expired seat remains Expired rather than being rewritten to Satisfied");
    Check(authority.ActiveCount() == 0u,
          "expired objective work releases its shared assignment slot");
}

void TestPinnedObjectiveEvidenceRequiresOneExactActor()
{
    EncounterObjectiveCandidate objective =
        MakeObjective(900u, 0x7b03u, 1u, 32u, 1u, 2u, 2u);
    objective.successEvidence.actorGuid = 200u;
    Check(!objective.IsValid(),
          "a pinned contributor cannot be combined with a multi-actor threshold");
    objective.requiredActorCount = 1u;
    objective.maximumActorCount = 1u;
    Check(objective.IsValid(),
          "a pinned spell-action objective has exactly one required actor");
}

void TestCopyActiveObjectiveAssignmentsIsExactAndLeaseBounded()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1u)) == AuthorityResult::Accepted,
          "objective snapshot starts from a Complete Group observation");
    EncounterObjectiveCandidate objective = MakeObjective(900u, 0x7a01u, 1u, 3u, 1u, 1u, 2u);
    AssignmentCandidate candidate = MakeObjectiveAssignment(100u, objective, 0u, 100u);
    candidate.hasExpiry = true;
    candidate.expiresAtMs = 6000u;
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate({candidate}, 100u, accepted) == AuthorityResult::Accepted &&
              accepted.size() == 1u,
          "a bounded objective seat is accepted by the Group Authority");

    std::vector<AuthorizedAssignment> active;
    Check(authority.CopyActiveObjectiveAssignments(1100u, active) && active.size() == 1u,
          "Authority exports the current active objective seat as a value");
    Check(active[0].hasObjective && active[0].slot.hasObjective &&
              active[0].lifecycle.hasObjective && active[0].lifecycle.ownerGuid == 100u &&
              active[0].slot.discriminator == 0u &&
              active[0].objective.identity == objective.identity,
          "exported row preserves exact objective, owner and seat identity");

    Check(authority.PublishObservation(MakeObservation(2u)) == AuthorityResult::Accepted,
          "fresh Group epoch retains a still-current objective reservation");
    Check(authority.CopyActiveObjectiveAssignments(1200u, active) && active.size() == 1u &&
              active[0].objective.sourceObservationEpoch.value == 1u,
          "active definition remains exportable while its source epoch is historical");
    Check(authority.CopyActiveObjectiveAssignments(6000u, active) && active.empty(),
          "expired objective lease is not exported as active capacity");

    GroupRaidObservation rebound = MakeObservation(3u, 1u,
        ObservationCompleteness::Complete, 2u);
    Check(authority.PublishObservation(rebound) == AuthorityResult::Accepted,
          "fresh actor binding may supersede the old objective owner");
    Check(authority.CopyActiveObjectiveAssignments(1300u, active) && active.empty(),
          "stale owner binding is never exported as active objective capacity");
}
void TestEncounterObjectiveAssignmentsUseGroupWideGenerationScopedSeats()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1u)) ==
              AuthorityResult::Accepted,
          "objective seats require one complete Group observation");
    EncounterObjectiveCandidate first =
        MakeObjective(900u, 0x5001u, 1u, 3u, 1u, 2u, 3u);
    EncounterObjectiveCandidate secondObjective =
        MakeObjective(900u, 0x5002u, 1u, 3u, 1u, 1u, 1u);
    EncounterObjectiveCandidate otherEncounter =
        MakeObjective(900u, 0x5001u, 1u, 4u, 1u, 1u, 1u);
    std::vector<AssignmentCandidate> candidates;
    candidates.push_back(MakeObjectiveAssignment(100u, first, 0u, 100u));
    candidates.push_back(MakeObjectiveAssignment(200u, first, 0u, 95u));
    candidates.push_back(MakeObjectiveAssignment(100u, first, 1u, 90u));
    candidates.push_back(MakeObjectiveAssignment(200u, first, 1u, 85u));
    candidates.push_back(MakeObjectiveAssignment(200u, secondObjective, 0u, 80u));
    candidates.push_back(MakeObjectiveAssignment(200u, otherEncounter, 0u, 75u));
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate(candidates, 100u, accepted) ==
              AuthorityResult::Accepted,
          "one complete Group objective candidate batch is arbitrated globally");
    Check(accepted.size() == 4u,
          "seat and per-objective Bot exclusivity coexist with independent objective keys");
    std::size_t firstSeats = 0u, secondObjectives = 0u, otherEncounters = 0u;
    bool owner100Seat0 = false, owner200Seat1 = false;
    for (AuthorizedAssignment const& assignment : accepted)
    {
        Check(assignment.hasObjective && assignment.slot.hasObjective &&
                  assignment.lifecycle.hasObjective &&
                  assignment.objective.identity == assignment.slot.objective &&
                  assignment.lifecycle.objective == assignment.objective.identity,
              "slot, authority receipt and lifecycle carry the exact objective identity");
        if (assignment.objective.identity.objectiveId == 0x5001u &&
            assignment.objective.identity.encounter.generation == 3u)
        {
            ++firstSeats;
            owner100Seat0 = owner100Seat0 ||
                (assignment.lifecycle.ownerGuid == 100u &&
                 assignment.slot.discriminator == 0u);
            owner200Seat1 = owner200Seat1 ||
                (assignment.lifecycle.ownerGuid == 200u &&
                 assignment.slot.discriminator == 1u);
        }
        else if (assignment.objective.identity.objectiveId == 0x5002u)
            ++secondObjectives;
        else if (assignment.objective.identity.encounter.generation == 4u)
            ++otherEncounters;
    }
    Check(firstSeats == 2u && owner100Seat0 && owner200Seat1,
          "different Bots win distinct seats while one Bot cannot reserve multiple seats");
    Check(secondObjectives == 1u && otherEncounters == 1u,
          "different objectives and encounter generations do not collide on subject/seat alone");
}

void TestEncounterObjectiveGenerationRolloverCancelsOldOwner()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1u)) ==
              AuthorityResult::Accepted,
          "objective activation starts from a complete Group observation");
    EncounterObjectiveCandidate generationOne =
        MakeObjective(901u, 0x6001u, 1u, 7u, 1u, 1u, 2u);
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, generationOne, 0u, 100u)},
              100u, accepted) == AuthorityResult::Accepted && accepted.size() == 1u,
          "first objective generation receives one Group-wide owner");
    if (accepted.empty())
        return;

    AuthorizedAssignment const oldAssignment = accepted.front();
    AssignmentEvent start;
    start.kind = AssignmentEventKind::Start;
    start.group = oldAssignment.lifecycle.group;
    start.membership = oldAssignment.lifecycle.membership;
    start.hasEncounter = oldAssignment.lifecycle.hasEncounter;
    start.encounter = oldAssignment.lifecycle.encounter;
    start.hasObjective = oldAssignment.lifecycle.hasObjective;
    start.objective = oldAssignment.lifecycle.objective;
    start.id = oldAssignment.lifecycle.id;
    start.generation = oldAssignment.lifecycle.generation;
    start.actorGuid = oldAssignment.lifecycle.ownerGuid;
    start.actorBinding = oldAssignment.ownerBinding;
    start.nowMs = 101u;
    Check(authority.ApplyEvent(start) == AuthorityResult::Accepted,
          "the predecessor enters InFlight under its exact Bot binding");

    Check(authority.PublishObservation(MakeObservation(2u)) ==
              AuthorityResult::Accepted,
          "a newer Group observation can carry a reactivated objective");
    EncounterObjectiveCandidate generationTwo = generationOne;
    generationTwo.identity.generation = 2u;
    generationTwo.sourceObservationEpoch.value = 2u;
    std::vector<AuthorizedAssignment> replacement;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(200u, generationTwo, 0u, 100u)},
              200u, replacement) == AuthorityResult::Accepted && replacement.size() == 1u,
          "strictly newer objective generation receives replacement ownership");
    if (replacement.empty())
        return;

    AuthorizedAssignment oldCurrent;
    Check(authority.CopyAssignment(oldAssignment.lifecycle.id, oldCurrent) &&
              oldCurrent.lifecycle.state == AssignmentState::Cancelled,
          "reactivation cancels predecessor work through the shared lifecycle");
    Check(replacement.front().objective.identity.generation == 2u &&
              replacement.front().lifecycle.encounter == generationTwo.identity.encounter,
          "the replacement lifecycle retains exact Encounter and objective generations");

    AssignmentEvent wrongObjectiveTerminal = start;
    wrongObjectiveTerminal.kind = AssignmentEventKind::Succeed;
    ++wrongObjectiveTerminal.objective.generation;
    wrongObjectiveTerminal.nowMs = 201u;
    Check(authority.ApplyEvent(wrongObjectiveTerminal) == AuthorityResult::LifecycleRejected,
          "a terminal with a different objective identity is rejected");
    AssignmentEvent staleSuccess = start;
    staleSuccess.kind = AssignmentEventKind::Succeed;
    staleSuccess.nowMs = 202u;
    Check(authority.ApplyEvent(staleSuccess) == AuthorityResult::LifecycleRejected,
          "an old owner terminal cannot satisfy a cancelled predecessor generation");
    AuthorizedAssignment stillCurrent;
    Check(authority.CopyAssignment(replacement.front().lifecycle.id, stillCurrent) &&
              stillCurrent.lifecycle.state == AssignmentState::Assigned &&
              stillCurrent.lifecycle.objective.generation == 2u,
          "predecessor terminals cannot mutate the successor objective");
}

void TestEncounterObjectiveCandidatesFailClosedOnEpochDefinitionAndSeat()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1u)) ==
              AuthorityResult::Accepted,
          "objective validation begins with a complete Group observation");
    EncounterObjectiveCandidate objective =
        MakeObjective(902u, 0x7001u, 1u, 8u, 1u, 1u, 2u);
    std::vector<AssignmentCandidate> candidates;
    AssignmentCandidate staleEpoch =
        MakeObjectiveAssignment(100u, objective, 0u, 100u);
    staleEpoch.objective.sourceObservationEpoch.value = 2u;
    candidates.push_back(staleEpoch);
    AssignmentCandidate wrongIdentity =
        MakeObjectiveAssignment(200u, objective, 0u, 90u);
    ++wrongIdentity.slot.objective.generation;
    candidates.push_back(wrongIdentity);
    AssignmentCandidate outOfRangeSeat =
        MakeObjectiveAssignment(200u, objective, 2u, 80u);
    candidates.push_back(outOfRangeSeat);
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate(candidates, 100u, accepted) ==
              AuthorityResult::Accepted && accepted.empty(),
          "stale source epochs, mismatched slot identities and out-of-range seats fail closed");

    Check(authority.PublishObservation(MakeObservation(2u)) ==
              AuthorityResult::Accepted,
          "a later Group observation can be used after the invalid objective batch");
    EncounterObjectiveCandidate current = objective;
    current.sourceObservationEpoch.value = 2u;
    std::vector<AssignmentCandidate> conflicting;
    conflicting.push_back(MakeObjectiveAssignment(100u, current, 0u, 100u));
    EncounterObjectiveCandidate changedDefinition = current;
    changedDefinition.maximumActorCount = 3u;
    conflicting.push_back(MakeObjectiveAssignment(200u, changedDefinition, 1u, 90u));
    Check(authority.Arbitrate(conflicting, 101u, accepted) ==
              AuthorityResult::Accepted && accepted.empty(),
          "one objective generation cannot be redefined within one batch");
}


void TestObjectiveInvalidAssignmentIdCannotCancelPredecessor()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1u)) ==
              AuthorityResult::Accepted,
          "duplicate-ID fencing starts from a complete Group observation");
    EncounterObjectiveCandidate generationOne =
        MakeObjective(904u, 0x7100u, 1u, 10u, 1u, 1u, 2u);
    std::vector<AuthorizedAssignment> first;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, generationOne, 0u, 100u)},
              100u, first) == AuthorityResult::Accepted && first.size() == 1u,
          "predecessor objective is initially assigned");
    if (first.empty())
        return;

    Check(authority.PublishObservation(MakeObservation(2u)) ==
              AuthorityResult::Accepted,
          "a new complete observation can present the next generation");
    EncounterObjectiveCandidate generationTwo = generationOne;
    generationTwo.identity.generation = 2u;
    generationTwo.sourceObservationEpoch.value = 2u;
    AssignmentCandidate invalidReplacement =
        MakeObjectiveAssignment(200u, generationTwo, 0u, 100u);
    invalidReplacement.id = first.front().lifecycle.id; // duplicate ID is rejected
    std::vector<AuthorizedAssignment> replacement;
    Check(authority.Arbitrate({invalidReplacement}, 200u, replacement) ==
              AuthorityResult::Accepted && replacement.empty(),
          "a duplicate AssignmentId rejects the newer candidate");
    AuthorizedAssignment predecessor;
    Check(authority.CopyAssignment(first.front().lifecycle.id, predecessor) &&
              predecessor.lifecycle.state == AssignmentState::Assigned &&
              predecessor.lifecycle.objective.generation == 1u,
          "invalid successor identity cannot retire a valid predecessor assignment");
}

void TestEncounterObjectiveAssignmentLeaseCannotOutliveDeadline()
{
    GroupRaidAssignmentAuthority authority(MakeGroup());
    Check(authority.PublishObservation(MakeObservation(1u)) ==
              AuthorityResult::Accepted,
          "objective deadline test starts from a complete Group observation");
    EncounterObjectiveCandidate objective =
        MakeObjective(903u, 0x7002u, 1u, 9u, 1u, 1u, 1u);
    objective.hasDeadline = true;
    objective.deadlineAtMs = 150u;
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate({
              MakeObjectiveAssignment(100u, objective, 0u, 100u)},
              100u, accepted) == AuthorityResult::Accepted && accepted.size() == 1u,
          "deadline-bearing objective receives a bounded owner lease");
    if (accepted.empty())
        return;
    Check(accepted.front().lifecycle.hasExpiry &&
              accepted.front().lifecycle.expiresAtMs == 150u,
          "the initial assignment lease is capped at the objective deadline");

    AssignmentEvent start;
    start.kind = AssignmentEventKind::Start;
    start.group = accepted.front().lifecycle.group;
    start.membership = accepted.front().lifecycle.membership;
    start.hasEncounter = accepted.front().lifecycle.hasEncounter;
    start.encounter = accepted.front().lifecycle.encounter;
    start.hasObjective = accepted.front().lifecycle.hasObjective;
    start.objective = accepted.front().lifecycle.objective;
    start.id = accepted.front().lifecycle.id;
    start.generation = accepted.front().lifecycle.generation;
    start.actorGuid = 100u;
    start.actorBinding.value = 1u;
    start.nowMs = 101u;
    Check(authority.ApplyEvent(start) == AuthorityResult::Accepted,
          "the exact objective owner can start before its deadline");
    AssignmentEvent renew = start;
    renew.kind = AssignmentEventKind::RenewLease;
    renew.nowMs = 102u;
    renew.leaseUntilMs = 151u;
    Check(authority.ApplyEvent(renew) == AuthorityResult::InvalidLease,
          "owner heartbeat cannot extend beyond the objective deadline");
}

}
int main() {
    TestObjectiveObservedSpellEvidenceRequiresDistinctActors();
    TestObjectiveOwnerDeathReleasesSeatWithoutTreatingUnknownAsDead();
    TestObjectiveTargetTerminalRemovalReleasesAndFencesExactMapSubject();
        TestObjectiveSubjectDeathReleasesSeatsWithoutTreatingAbsenceAsDeath();
    TestObjectiveSubjectIdentityIncludesMapLifetime();
    TestEncounterLifecycleRetiresObjectiveAssignmentsAndEvidence();
    TestObjectiveEvidenceSelectionIsStableAcrossFrameOrder();
    TestObjectiveEvidenceRefreshesContributorBindingWithoutDoubleCounting();
    TestObservedSpellEvidenceDoesNotSatisfyExpiredAssignment();
    TestHumanObservedEvidenceCompletesWithoutBotOwnerImpersonation();
    TestPinnedObjectiveEvidenceRequiresOneExactActor();
    TestCopyActiveObjectiveAssignmentsIsExactAndLeaseBounded();
    TestEncounterObjectiveAssignmentsUseGroupWideGenerationScopedSeats();
    TestEncounterObjectiveGenerationRolloverCancelsOldOwner();
    TestEncounterObjectiveCandidatesFailClosedOnEpochDefinitionAndSeat();
    TestEncounterObjectiveAssignmentLeaseCannotOutliveDeadline();
    TestObjectiveInvalidAssignmentIdCannotCancelPredecessor();
    TestHealAssignmentsAllowMultipleOwnersPerTarget();
    TestHealAssignmentCancelledWhenTargetMovesToAnotherMap();
    TestBindInFlightHealActionInGroupAuthority();
    TestGroupIdentityAndGlobalConflict();
    TestPriorityAndAtomicTransferFencing();
    TestMembershipAndPartialFencing();
    TestWrongGroupAndBindingDrift();
    TestExpiryAndDeterministicBatchBoundary();
    TestAddressedAssignmentDeliveryAndOwnerLifecycle();
    TestInFlightLeaseRenewalAndOwnerOutcomes();
    TestOwnerTypedTerminalOutcomes();
    TestExactCoreActionAssignmentCorrelation();
    TestHealCoreActionIdentityAndTerminalCorrelation();
    TestActionCorrelationIsClearedOnTransfer();
    TestRaidScaleOwnerLifecycleAt5_20_40();
    TestProcessWideRegistryAndLifetimeFencing();
    if (failures) return EXIT_FAILURE;
    std::cout << "PASS: Group/Raid global Assignment authority tests" << std::endl;
    return EXIT_SUCCESS;
}
