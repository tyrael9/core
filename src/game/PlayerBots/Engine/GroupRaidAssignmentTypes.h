#ifndef MANGOS_PARTYBOT_GROUP_RAID_ASSIGNMENT_TYPES_H
#define MANGOS_PARTYBOT_GROUP_RAID_ASSIGNMENT_TYPES_H

#include "GroupRaidAssignmentContract.h"
#include <cstdint>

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
    // Heal-only, value-owned execution profile. coverageAmount is the
    // conservative amount reserved by this assignment, not a target lock.
    std::uint32_t healSpellId = 0;
    std::uint32_t healCoverageAmount = 0;
    std::uint32_t healManaCost = 0;
    std::uint32_t healCastTimeMs = 0;
};

struct AuthorizedAssignment
{
    AssignmentRecord lifecycle;
    AssignmentSlot slot;
    MemberBindingGeneration ownerBinding;
    std::uint32_t priority = 0;
    std::uint32_t healSpellId = 0;
    std::uint32_t healCoverageAmount = 0;
    std::uint32_t healManaCost = 0;
    std::uint32_t healCastTimeMs = 0;
};

enum class AuthorityResult : std::uint8_t
{
    Accepted, Duplicate, InvalidGroup, WrongGroup, StaleMembership,
    StaleObservation, IncompleteObservation, InvalidCandidate, OwnerUnavailable,
    SlotConflict, MissingAssignment, LifecycleRejected, GenerationExhausted,
    IdExhausted, AlreadyArbitrated, StaleOwnerBinding, Expired, Retired,
    InvalidLease, StaleLease
};

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
