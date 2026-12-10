#include "GroupRaidAssignmentAuthority.h"
#include <cstdlib>
#include <iostream>

using namespace PartyBotEngine::GroupRaid;
using PartyBotEngine::Guid;

namespace {
int failures = 0;
void Check(bool ok, char const* name) {
    if (!ok) { std::cerr << "FAIL: " << name << std::endl; ++failures; }
}
GroupIdentity MakeGroup() { GroupIdentity g; g.coreGroupId=77; g.generation=9; return g; }
GroupRaidObservation MakeObservation(std::uint64_t epoch, std::uint64_t membership = 1,
                                     ObservationCompleteness completeness = ObservationCompleteness::Complete) {
    GroupRaidObservation o;
    o.group.coreGroupId = 77; o.group.generation = 9;
    o.membership.value = membership; o.epoch.value = epoch;
    o.completeness = completeness;
    for (Guid guid : {Guid(100), Guid(200)}) {
        GroupRaidObservationMember m;
        m.rosterMember.guid = guid;
        m.rosterMember.participantKind = GroupParticipantKind::Bot;
        m.rosterMember.participantProvenance = GroupParticipantProvenance::PlayerBotRegistry;
        m.hasMapObservation = true;
        m.mapObservation.memberGuid = guid;
        m.mapObservation.bindingGeneration.value = 1;
        m.mapObservation.validFields = MemberFieldHealthResources;
        m.mapObservation.maxHealth = 100;
        m.mapObservation.health = 100;
        o.members.push_back(m);
    }
    return o;
}
AssignmentCandidate MakeMakeCandidate(Guid owner, Guid subject, std::uint32_t priority) {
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
}
}
int main() {
    TestGroupIdentityAndGlobalConflict();
    TestPriorityAndAtomicTransferFencing();
    TestMembershipAndPartialFencing();
    TestWrongGroupAndBindingDrift();
    if (failures) return EXIT_FAILURE;
    std::cout << "PASS: Group/Raid global Assignment authority tests" << std::endl;
    return EXIT_SUCCESS;
}
