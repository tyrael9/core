#ifndef MANGOS_PARTYBOT_HOSTILE_OWNERSHIP_H
#define MANGOS_PARTYBOT_HOSTILE_OWNERSHIP_H

#include "PartySnapshot.h"

#include <cstddef>
#include <cstdint>

namespace PartyBotEngine
{
enum class HostileAssignmentKind : std::uint8_t
{
    MainTankPrimary,
    TankPeel,
    SplitAdd
};

// Value-only encounter-scoped ownership lease. observedVictimGuid records the
// target that motivated the claim; a Tank may retain the lease after Core
// switches the hostile's victim to the assigned Tank. SplitAdd also records
// the Main Tank's primary target so a later assist-target switch invalidates
// the old split rather than silently carrying it into a new encounter shape.
struct HostileOwnershipLease
{
    Guid hostileGuid = 0;
    Guid ownerGuid = 0;
    // Process-unique generation prevents an old candidate from becoming valid
    // after the same hostile has been released and reassigned.
    std::uint64_t leaseId = 0;
    Guid observedVictimGuid = 0;
    Guid mainTankTargetGuid = 0;
    std::uint32_t groupId = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint64_t encounterId = 0;
    std::uint32_t expiresAtMs = 0;
    HostileAssignmentKind kind = HostileAssignmentKind::MainTankPrimary;
};

class HostileOwnershipPolicy
{
public:
    static bool BuildLease(PartySnapshot const& snapshot, Guid hostileGuid,
                           Guid ownerGuid, HostileAssignmentKind kind,
                           std::uint64_t encounterId, std::uint32_t expiresAtMs,
                           HostileOwnershipLease& lease)
    {
        if (!snapshot.hostilesComplete || !snapshot.groupId || !snapshot.epoch ||
            !encounterId || !hostileGuid || !ownerGuid)
            return false;

        HostileSnapshot const* hostile = FindUniqueHostile(snapshot, hostileGuid);
        PartyMemberSnapshot const* owner = FindUniqueMember(snapshot, ownerGuid);
        PartyMemberSnapshot const* mainTank = FindUniqueMainTank(snapshot);
        if (!hostile || !hostile->alive || hostile->crowdControlProtected ||
            !owner || !IsCurrentMember(snapshot, *owner) || !mainTank ||
            !IsCurrentMember(snapshot, *mainTank))
            return false;

        HostileOwnershipLease candidate;
        candidate.hostileGuid = hostileGuid;
        candidate.ownerGuid = ownerGuid;
        candidate.observedVictimGuid = hostile->victimGuid;
        candidate.groupId = snapshot.groupId;
        candidate.mapId = snapshot.mapId;
        candidate.instanceId = snapshot.instanceId;
        candidate.encounterId = encounterId;
        candidate.expiresAtMs = expiresAtMs;
        candidate.kind = kind;

        switch (kind)
        {
            case HostileAssignmentKind::MainTankPrimary:
                if (ownerGuid != mainTank->guid ||
                    mainTank->victimGuid != hostileGuid ||
                    !mainTank->victimAttackable ||
                    hostile->victimGuid != ownerGuid)
                    return false;
                candidate.mainTankTargetGuid = hostileGuid;
                break;

            case HostileAssignmentKind::TankPeel:
            {
                if (!IsTank(*owner) || hostileGuid == mainTank->victimGuid ||
                    !IsNonTankPartyVictim(snapshot, hostile->victimGuid) ||
                    hostile->victimGuid == ownerGuid)
                    return false;
                break;
            }

            case HostileAssignmentKind::SplitAdd:
            {
                if (static_cast<PartyRole>(owner->roleId) != PartyRole::Tank ||
                    owner->isMainTank || owner->guid == mainTank->guid ||
                    !mainTank->victimGuid || !mainTank->victimAttackable ||
                    hostileGuid == mainTank->victimGuid ||
                    !IsSplitVictim(snapshot, hostile->victimGuid, ownerGuid))
                    return false;
                candidate.mainTankTargetGuid = mainTank->victimGuid;
                break;
            }

            default:
                return false;
        }

        lease = candidate;
        return true;
    }

    static bool IsLeaseCurrent(PartySnapshot const& snapshot,
                               HostileOwnershipLease const& lease,
                               std::uint64_t encounterId)
    {
        if (!snapshot.hostilesComplete || !snapshot.groupId || !snapshot.epoch ||
            !lease.hostileGuid || !lease.ownerGuid || !encounterId ||
            lease.encounterId != encounterId ||
            lease.groupId != snapshot.groupId ||
            lease.mapId != snapshot.mapId ||
            lease.instanceId != snapshot.instanceId)
            return false;

        HostileSnapshot const* hostile =
            FindUniqueHostile(snapshot, lease.hostileGuid);
        PartyMemberSnapshot const* owner =
            FindUniqueMember(snapshot, lease.ownerGuid);
        PartyMemberSnapshot const* mainTank = FindUniqueMainTank(snapshot);
        if (!hostile || !hostile->alive || hostile->crowdControlProtected ||
            !owner || !IsCurrentMember(snapshot, *owner) || !mainTank ||
            !IsCurrentMember(snapshot, *mainTank))
            return false;

        switch (lease.kind)
        {
            case HostileAssignmentKind::MainTankPrimary:
                return owner->guid == mainTank->guid &&
                    lease.mainTankTargetGuid == lease.hostileGuid &&
                    mainTank->victimGuid == lease.hostileGuid &&
                    mainTank->victimAttackable &&
                    hostile->victimGuid == lease.ownerGuid;

            case HostileAssignmentKind::TankPeel:
                if (!IsTank(*owner) ||
                    lease.hostileGuid == mainTank->victimGuid)
                    return false;
                if (hostile->victimGuid == lease.ownerGuid)
                    return true;
                return hostile->victimGuid == lease.observedVictimGuid &&
                    hostile->victimGuid != lease.ownerGuid &&
                    IsNonTankPartyVictim(snapshot, lease.observedVictimGuid);

            case HostileAssignmentKind::SplitAdd:
                if (static_cast<PartyRole>(owner->roleId) != PartyRole::Tank ||
                    owner->isMainTank || owner->guid == mainTank->guid ||
                    !lease.mainTankTargetGuid ||
                    mainTank->victimGuid != lease.mainTankTargetGuid ||
                    !mainTank->victimAttackable ||
                    lease.hostileGuid == lease.mainTankTargetGuid)
                    return false;
                if (hostile->victimGuid == lease.ownerGuid)
                    return true;
                return hostile->victimGuid == lease.observedVictimGuid &&
                    IsSplitVictim(snapshot, lease.observedVictimGuid,
                                  lease.ownerGuid);

            default:
                return false;
        }
    }

private:
    static PartyMemberSnapshot const* FindUniqueMember(
        PartySnapshot const& snapshot, Guid guid)
    {
        if (!guid)
            return nullptr;
        PartyMemberSnapshot const* found = nullptr;
        for (PartyMemberSnapshot const& member : snapshot.members)
        {
            if (member.guid != guid)
                continue;
            if (found)
                return nullptr;
            found = &member;
        }
        return found;
    }

    static HostileSnapshot const* FindUniqueHostile(
        PartySnapshot const& snapshot, Guid guid)
    {
        if (!guid)
            return nullptr;
        HostileSnapshot const* found = nullptr;
        for (HostileSnapshot const& hostile : snapshot.hostiles)
        {
            if (hostile.guid != guid)
                continue;
            if (found)
                return nullptr;
            found = &hostile;
        }
        return found;
    }

    static PartyMemberSnapshot const* FindUniqueMainTank(
        PartySnapshot const& snapshot)
    {
        PartyMemberSnapshot const* found = nullptr;
        for (PartyMemberSnapshot const& member : snapshot.members)
        {
            PartyRole const role = static_cast<PartyRole>(member.roleId);
            if (!member.isMainTank && role != PartyRole::MainTank)
                continue;
            if (found)
                return nullptr;
            found = &member;
        }
        return found;
    }

    static bool IsCurrentMember(PartySnapshot const& snapshot,
                                PartyMemberSnapshot const& member)
    {
        return member.guid && member.online && member.alive &&
            member.mapId == snapshot.mapId &&
            member.instanceId == snapshot.instanceId;
    }

    static bool IsTank(PartyMemberSnapshot const& member)
    {
        PartyRole const role = static_cast<PartyRole>(member.roleId);
        return member.isMainTank || role == PartyRole::Tank ||
            role == PartyRole::MainTank;
    }

    static bool IsNonTankPartyVictim(PartySnapshot const& snapshot,
                                     Guid victimGuid)
    {
        PartyMemberSnapshot const* victim =
            FindUniqueMember(snapshot, victimGuid);
        return victim && IsCurrentMember(snapshot, *victim) &&
            !IsTank(*victim);
    }

    static bool IsSplitVictim(PartySnapshot const& snapshot,
                              Guid victimGuid, Guid ownerGuid)
    {
        if (victimGuid == ownerGuid ||
            IsNonTankPartyVictim(snapshot, victimGuid))
            return true;

        // A secondary hostile may currently be hitting the Main Tank while
        // another hostile remains its primary target. An off-tank can split
        // that add, but cannot claim the Main Tank's actual primary hostile
        // (checked by the caller against mainTank->victimGuid).
        PartyMemberSnapshot const* victim =
            FindUniqueMember(snapshot, victimGuid);
        PartyMemberSnapshot const* mainTank = FindUniqueMainTank(snapshot);
        return victim && mainTank &&
            IsCurrentMember(snapshot, *victim) &&
            victim->guid == mainTank->guid;
    }
};
} // namespace PartyBotEngine

#endif
