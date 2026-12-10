#include "GroupRaidAssignmentAuthority.h"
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

}
int main() {
    TestGroupIdentityAndGlobalConflict();
    TestPriorityAndAtomicTransferFencing();
    TestMembershipAndPartialFencing();
    TestWrongGroupAndBindingDrift();
    TestExpiryAndDeterministicBatchBoundary();
    TestAddressedAssignmentDeliveryAndOwnerLifecycle();
    TestProcessWideRegistryAndLifetimeFencing();
    if (failures) return EXIT_FAILURE;
    std::cout << "PASS: Group/Raid global Assignment authority tests" << std::endl;
    return EXIT_SUCCESS;
}
