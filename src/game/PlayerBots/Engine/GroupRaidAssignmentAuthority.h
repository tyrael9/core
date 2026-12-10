#ifndef MANGOS_PARTYBOT_GROUP_RAID_ASSIGNMENT_AUTHORITY_H
#define MANGOS_PARTYBOT_GROUP_RAID_ASSIGNMENT_AUTHORITY_H

#include "GroupRaidObservationReducer.h"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

// Phase 4 authority is rooted only in GroupIdentity. Map and subgroup are
// deliberately absent from the authority key and from the conflict namespace.
enum class AssignmentResponsibility : std::uint8_t
{
    PrimaryTarget, AddOwnership, Peel, DpsAssist, Healer, CrowdControl,
    Interrupt, Dispel, EncounterMechanic, WorldInteraction
};

struct AssignmentSlot
{
    AssignmentResponsibility responsibility = AssignmentResponsibility::PrimaryTarget;
    Guid subjectGuid = 0;
    std::uint32_t discriminator = 0;
};

inline bool operator<(AssignmentSlot const& a, AssignmentSlot const& b)
{
    if (a.responsibility != b.responsibility)
        return static_cast<std::uint8_t>(a.responsibility) <
            static_cast<std::uint8_t>(b.responsibility);
    if (a.subjectGuid != b.subjectGuid)
        return a.subjectGuid < b.subjectGuid;
    return a.discriminator < b.discriminator;
}

struct AssignmentCandidate
{
    AssignmentSlot slot;
    Guid ownerGuid = 0;
    MemberBindingGeneration ownerBinding;
    std::uint32_t priority = 0;
    AssignmentId id;
    std::uint32_t expiresAtMs = 0;
    bool hasExpiry = true;
};

struct AuthorizedAssignment
{
    AssignmentRecord lifecycle;
    AssignmentSlot slot;
    MemberBindingGeneration ownerBinding;
    std::uint32_t priority = 0;
};

enum class AuthorityResult : std::uint8_t
{
    Accepted, Duplicate, InvalidGroup, WrongGroup, StaleMembership,
    StaleObservation, IncompleteObservation, InvalidCandidate, OwnerUnavailable,
    SlotConflict, MissingAssignment, LifecycleRejected, GenerationExhausted,
    IdExhausted
};

class GroupRaidAssignmentAuthority
{
public:
    explicit GroupRaidAssignmentAuthority(GroupIdentity group) : m_group(group) {}

    GroupIdentity GetGroupIdentity() const { return m_group; }

    // Only Complete, current Group-wide observations can authorize arbitration.
    // A Partial/Unknown update invalidates the previous decision context.
    AuthorityResult PublishObservation(GroupRaidObservation const& observation)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_group.IsValid())
            return AuthorityResult::InvalidGroup;
        if (observation.group != m_group)
            return AuthorityResult::WrongGroup;
        if (!observation.membership.IsValid() || !observation.epoch.IsValid())
            return AuthorityResult::StaleObservation;
        if (m_hasObservation) {
            if (observation.membership.value < m_observation.membership.value)
                return AuthorityResult::StaleMembership;
            if (observation.epoch.value <= m_observation.epoch.value)
                return AuthorityResult::StaleObservation;
        }
        m_observation = observation;
        m_hasObservation = true;
        m_observationUsable =
            observation.completeness == ObservationCompleteness::Complete;
        if (!m_observationUsable)
            CancelAllActiveLocked();
        else
            ReconcileMembershipLocked();
        return m_observationUsable ? AuthorityResult::Accepted :
            AuthorityResult::IncompleteObservation;
    }

    // Candidate ordering is deterministic across the whole Group: priority
    // descending, then owner GUID, subject GUID, responsibility and discriminator.
    // No subgroup/Map-local coordinator participates in arbitration.
    AuthorityResult Arbitrate(std::vector<AssignmentCandidate> candidates,
                              std::uint32_t nowMs,
                              std::vector<AuthorizedAssignment>& accepted)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        accepted.clear();
        if (!m_hasObservation || !m_observationUsable)
            return AuthorityResult::IncompleteObservation;

        std::sort(candidates.begin(), candidates.end(),
            [](AssignmentCandidate const& a, AssignmentCandidate const& b) {
                if (a.priority != b.priority) return a.priority > b.priority;
                if (a.ownerGuid != b.ownerGuid) return a.ownerGuid < b.ownerGuid;
                if (a.slot.subjectGuid != b.slot.subjectGuid)
                    return a.slot.subjectGuid < b.slot.subjectGuid;
                if (a.slot.responsibility != b.slot.responsibility)
                    return static_cast<std::uint8_t>(a.slot.responsibility) <
                        static_cast<std::uint8_t>(b.slot.responsibility);
                return a.slot.discriminator < b.slot.discriminator;
            });

        for (AssignmentCandidate const& candidate : candidates) {
            if (!candidate.ownerGuid || !candidate.slot.subjectGuid ||
                !candidate.ownerBinding.IsValid() ||
                (candidate.hasExpiry &&
                 AssignmentDeadlineReached(nowMs, candidate.expiresAtMs)))
                continue;
            if (!OwnerIsCurrentBot(candidate.ownerGuid, candidate.ownerBinding))
                continue;
            if (m_slots.find(candidate.slot) != m_slots.end())
                continue;

            AssignmentId id = candidate.id;
            if (!id.IsValid()) {
                if (!m_nextId) return AuthorityResult::IdExhausted;
                id.value = m_nextId++;
                if (!m_nextId) m_nextId = 0;
            }
            if (m_records.find(id.value) != m_records.end())
                continue;

            AuthorizedAssignment item;
            if (!InitializeAssignmentProposal(item.lifecycle, m_group,
                    m_observation.membership, false, EncounterIdentity(),
                    id, AssignmentGeneration{1}, m_observation.epoch,
                    candidate.hasExpiry, candidate.expiresAtMs))
                continue;
            item.slot = candidate.slot;
            item.ownerBinding = candidate.ownerBinding;
            item.priority = candidate.priority;

            AssignmentEvent assign;
            assign.kind = AssignmentEventKind::Assign;
            assign.group = m_group;
            assign.membership = m_observation.membership;
            assign.id = id;
            assign.generation = item.lifecycle.generation;
            assign.newOwnerGuid = candidate.ownerGuid;
            if (ApplyAssignmentEvent(item.lifecycle, assign) !=
                AssignmentApplyResult::Applied)
                continue;

            m_records[id.value] = item;
            m_slots[item.slot] = id.value;
            accepted.push_back(item);
        }
        return AuthorityResult::Accepted;
    }

    // The authority serializes lifecycle transitions. Transfer changes owner
    // and AssignmentGeneration in the same critical section (atomic handoff).
    AuthorityResult ApplyEvent(AssignmentEvent const& event,
                               MemberBindingGeneration newOwnerBinding =
                                   MemberBindingGeneration())
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (event.group != m_group)
            return AuthorityResult::WrongGroup;
        if (!m_hasObservation || !m_observationUsable)
            return AuthorityResult::IncompleteObservation;
        if (event.membership != m_observation.membership)
            return AuthorityResult::StaleMembership;
        auto it = m_records.find(event.id.value);
        if (it == m_records.end())
            return AuthorityResult::MissingAssignment;
        AuthorizedAssignment& assignment = it->second;
        AssignmentRecord next = assignment.lifecycle;
        AssignmentApplyResult result = ApplyAssignmentEvent(next, event);
        if (result == AssignmentApplyResult::Duplicate)
            return AuthorityResult::Duplicate;
        if (result == AssignmentApplyResult::GenerationExhausted)
            return AuthorityResult::GenerationExhausted;
        if (result != AssignmentApplyResult::Applied)
            return AuthorityResult::LifecycleRejected;
        if (event.kind == AssignmentEventKind::Transfer) {
            if (!newOwnerBinding.IsValid() ||
                !OwnerIsCurrentBot(event.newOwnerGuid, newOwnerBinding))
                return AuthorityResult::OwnerUnavailable;
            assignment.ownerBinding = newOwnerBinding;
        }
        assignment.lifecycle = next;
        if (IsTerminalAssignmentState(next.state))
            m_slots.erase(assignment.slot);
        return AuthorityResult::Accepted;
    }

    bool CopyAssignment(AssignmentId id, AuthorizedAssignment& out) const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_records.find(id.value);
        if (it == m_records.end()) return false;
        out = it->second;
        return true;
    }

    std::size_t ActiveCount() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_slots.size();
    }

private:
    bool OwnerIsCurrentBot(Guid guid, MemberBindingGeneration binding) const
    {
        for (GroupRaidObservationMember const& member : m_observation.members)
            if (member.rosterMember.guid == guid)
                return member.rosterMember.participantKind == GroupParticipantKind::Bot &&
                    member.hasMapObservation &&
                    member.mapObservation.bindingGeneration == binding;
        return false;
    }

    void CancelAllActiveLocked()
    {
        for (auto& pair : m_records) {
            AssignmentRecord& record = pair.second.lifecycle;
            if (!IsActiveAssignmentState(record.state)) continue;
            AssignmentEvent cancel;
            cancel.kind = AssignmentEventKind::Cancel;
            cancel.group = record.group;
            cancel.membership = record.membership;
            cancel.hasEncounter = record.hasEncounter;
            cancel.encounter = record.encounter;
            cancel.id = record.id;
            cancel.generation = record.generation;
            ApplyAssignmentEvent(record, cancel);
        }
        m_slots.clear();
    }

    void ReconcileMembershipLocked()
    {
        for (auto& pair : m_records) {
            AssignmentRecord& record = pair.second.lifecycle;
            if (!IsActiveAssignmentState(record.state) ||
                record.membership == m_observation.membership)
                continue;
            // Membership drift is a hard fence: old assignments cannot be
            // transferred or completed against the successor roster.
            m_slots.erase(pair.second.slot);
            record.state = AssignmentState::Cancelled;
        }
    }

    GroupIdentity m_group;
    mutable std::mutex m_mutex;
    GroupRaidObservation m_observation;
    bool m_hasObservation = false;
    bool m_observationUsable = false;
    std::uint64_t m_nextId = 1;
    std::map<std::uint64_t, AuthorizedAssignment> m_records;
    std::map<AssignmentSlot, std::uint64_t> m_slots;
};

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
