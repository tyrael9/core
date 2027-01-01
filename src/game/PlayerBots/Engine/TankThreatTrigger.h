#ifndef MANGOS_PARTYBOT_TANK_THREAT_TRIGGER_H
#define MANGOS_PARTYBOT_TANK_THREAT_TRIGGER_H

#include "DecisionContext.h"
#include "HostileOwnership.h"
#include "Trigger.h"

#include <algorithm>
#include <cmath>

namespace PartyBotEngine
{
// Initial Tank-role threat acquisition policy.
//
// This policy is deliberately separate from the Main Tank assignment: a
// Tank-role bot may be an off-tank, while a human Main Tank remains the party's
// assist anchor. Candidate generation requires a complete hostile-source
// snapshot and only considers current, same-shard party victims.
class TankThreatTrigger final : public Trigger
{
public:
    std::string const& GetName() const override { return m_name; }

    bool IsActive(DecisionContext const& context) const override
    {
        PartyRole const role = static_cast<PartyRole>(context.bot.roleId);
        return context.bot.online && context.bot.alive &&
            (role == PartyRole::Tank || role == PartyRole::MainTank) &&
            context.bot.mapId == context.snapshot.mapId &&
            context.bot.instanceId == context.snapshot.instanceId;
    }

    void CollectCandidates(DecisionContext const& context,
                           std::vector<ActionCandidate>& candidates) const override
    {
        if (!IsActive(context) || !context.snapshot.hostilesComplete)
            return;

        // A complete same-shard scan is the only authority to revoke stale
        // ownership. Seed the Main Tank's actual primary target even when it
        // is a human member and therefore has no Tank Trigger of its own.
        context.coordinator.ReconcileHostileAssignments(
            context.snapshot, context.nowMs);
        PartyMemberSnapshot const* mainTank =
            FindUniqueMainTank(context.snapshot);
        if (mainTank && mainTank->victimGuid)
            context.coordinator.TryAssignHostile(
                mainTank->victimGuid, mainTank->guid,
                HostileAssignmentKind::MainTankPrimary,
                context.snapshot, context.nowMs + HostileAssignmentLeaseDurationMs,
                context.nowMs);

        // Renew only assignments already owned by this Tank, plus the shared
        // Main Tank primary record. A complete snapshot has already reconciled
        // stale rows; a generation mismatch or changed split anchor fails closed.
        for (HostileSnapshot const& hostile : context.snapshot.hostiles)
        {
            HostileOwnershipLease lease;
            if (!hostile.guid || !context.coordinator.GetHostileAssignment(
                    hostile.guid, context.nowMs, lease))
                continue;
            bool const ownedByThisTank = lease.ownerGuid == context.bot.guid;
            bool const isMainTankPrimary = mainTank &&
                lease.kind == HostileAssignmentKind::MainTankPrimary &&
                lease.ownerGuid == mainTank->guid;
            if (ownedByThisTank || isMainTankPrimary)
                context.coordinator.RenewHostileAssignment(
                    lease.hostileGuid, lease.ownerGuid, lease.leaseId,
                    context.snapshot,
                    context.nowMs + HostileAssignmentLeaseDurationMs,
                    context.nowMs);
        }

        for (HostileSnapshot const& hostile : context.snapshot.hostiles)
        {
            if (!hostile.guid ||
                !HasUniqueHostileIdentity(context.snapshot, hostile.guid) ||
                !hostile.alive || hostile.crowdControlProtected ||
                hostile.guid == context.bot.guid ||
                hostile.guid == context.bot.victimGuid)
                continue;

            PartyMemberSnapshot const* victim =
                ResolvePartyVictim(context.snapshot, hostile);
            if (!victim || victim->guid == context.bot.guid)
                continue;

            HostileAssignmentKind assignmentKind = HostileAssignmentKind::TankPeel;
            if (mainTank && victim->guid == mainTank->guid)
            {
                // SplitAdd is an explicit off-tank assignment, never a way
                // for the Main Tank to claim its own secondary attackers.
                // The Main Tank's primary target remains its exclusive claim.
                if (context.bot.guid == mainTank->guid ||
                    !mainTank->victimGuid ||
                    hostile.guid == mainTank->victimGuid)
                    continue;
                assignmentKind = HostileAssignmentKind::SplitAdd;
            }
            else if (IsTank(*victim))
                continue;

            ActionCandidate candidate;
            bool const targetAlreadySelected =
                context.bot.selectionGuid == hostile.guid;
            candidate.actionName = targetAlreadySelected
                ? "core_attack_target"
                : "core_select_hostile_target";
            candidate.capabilities = targetAlreadySelected
                ? static_cast<std::uint32_t>(ActionCapabilityAutoAttack)
                : static_cast<std::uint32_t>(ActionCapabilityTargetSelection);
            candidate.targetGuid = hostile.guid;
            candidate.hostileAssignmentKind =
                static_cast<std::uint8_t>(assignmentKind);
            candidate.basePriority = GetPeelPriority(*victim);
            candidate.channel = ActionChannel::Targeting;
            candidates.push_back(candidate);
        }
    }

private:
    enum { HostileAssignmentLeaseDurationMs = 3000 };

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

    static PartyRole RoleOf(PartyMemberSnapshot const& member)
    {
        return static_cast<PartyRole>(member.roleId);
    }

    static bool IsTank(PartyMemberSnapshot const& member)
    {
        PartyRole const role = RoleOf(member);
        return member.isMainTank || role == PartyRole::Tank ||
               role == PartyRole::MainTank;
    }

    static bool IsCurrentPartyMember(PartySnapshot const& snapshot,
                                     PartyMemberSnapshot const& member)
    {
        return member.online && member.alive &&
            member.mapId == snapshot.mapId &&
            member.instanceId == snapshot.instanceId;
    }

    static bool HasUniqueHostileIdentity(PartySnapshot const& snapshot,
                                         Guid hostileGuid)
    {
        if (!hostileGuid)
            return false;

        std::size_t matches = 0;
        for (HostileSnapshot const& candidate : snapshot.hostiles)
        {
            if (candidate.guid == hostileGuid && ++matches > 1)
                return false;
        }
        return matches == 1;
    }

    static bool HasReliablePartyThreatOrdering(
        PartySnapshot const& snapshot, HostileSnapshot const& hostile)
    {
        // Fallback ranking compares every party member represented in this
        // hostile's threat list. A duplicate Group GUID/row, or one unusable
        // party threat row, could hide the true highest-threat owner and make
        // a lower-threat DPS appear to be the victim.
        for (std::size_t i = 0; i < snapshot.members.size(); ++i)
        {
            PartyMemberSnapshot const& member = snapshot.members[i];
            Guid const memberGuid = member.guid;
            if (!memberGuid)
                return false;

            for (std::size_t j = i + 1; j < snapshot.members.size(); ++j)
                if (snapshot.members[j].guid == memberGuid)
                    return false;

            ThreatEntrySnapshot const* partyThreat = nullptr;
            for (ThreatEntrySnapshot const& entry : hostile.threat)
            {
                if (entry.unitGuid != memberGuid)
                    continue;
                if (partyThreat)
                    return false;
                partyThreat = &entry;
            }

            // Do not drop an unreadable Tank/Main Tank row and rank a lower
            // DPS row instead. Foreign/non-party rows are not ranking inputs.
            if (partyThreat &&
                (!IsCurrentPartyMember(snapshot, member) ||
                 !partyThreat->online || !partyThreat->accessible ||
                 !std::isfinite(partyThreat->threat) ||
                 partyThreat->threat < 0.0f))
                return false;
        }
        return true;
    }

    static PartyMemberSnapshot const* FindUniqueMember(
        PartySnapshot const& snapshot, Guid memberGuid)
    {
        if (!memberGuid)
            return nullptr;

        PartyMemberSnapshot const* found = nullptr;
        for (PartyMemberSnapshot const& member : snapshot.members)
        {
            if (member.guid != memberGuid)
                continue;
            if (found)
                return nullptr;
            found = &member;
        }
        return found;
    }

    static PartyMemberSnapshot const* ResolvePartyVictim(
        PartySnapshot const& snapshot, HostileSnapshot const& hostile)
    {
        if (PartyMemberSnapshot const* victim =
                FindUniqueMember(snapshot, hostile.victimGuid))
        {
            if (IsCurrentPartyMember(snapshot, *victim))
                return victim;
        }

        // If Core's current victim is not a current party member, any
        // duplicate/missing member identity, duplicate row, unusable party
        // row, or tied highest threat makes the fallback ranking ambiguous.
        // Do not drop one row and select a lower-threat DPS instead.
        if (!HasReliablePartyThreatOrdering(snapshot, hostile))
            return nullptr;

        // Use only accessible, online, finite same-shard party threat entries.
        // Unknown, foreign or malformed values must never create a tank intent.
        PartyMemberSnapshot const* bestMember = nullptr;
        float bestThreat = -1.0f;
        bool ambiguousHighestThreat = false;
        for (ThreatEntrySnapshot const& entry : hostile.threat)
        {
            if (!entry.unitGuid || !entry.online || !entry.accessible ||
                !std::isfinite(entry.threat) || entry.threat < 0.0f)
                continue;

            PartyMemberSnapshot const* member =
                FindUniqueMember(snapshot, entry.unitGuid);
            if (!member || !IsCurrentPartyMember(snapshot, *member))
                continue;

            if (!bestMember || entry.threat > bestThreat)
            {
                bestMember = member;
                bestThreat = entry.threat;
                ambiguousHighestThreat = false;
            }
            else if (entry.threat == bestThreat)
                ambiguousHighestThreat = true;
        }
        // Core's current victim is unavailable/outside this Group. Equal
        // highest party threat values do not identify a unique victim; do not
        // let threat-list iteration order choose which member to peel.
        return ambiguousHighestThreat ? nullptr : bestMember;
    }

    static float GetPeelPriority(PartyMemberSnapshot const& victim)
    {
        PartyRole const role = RoleOf(victim);
        if (role == PartyRole::Healer)
            return 320.0f;
        if (role == PartyRole::MeleeDamage ||
            role == PartyRole::RangedDamage)
            return 260.0f;
        if (role == PartyRole::Support)
            return 230.0f;
        return 220.0f;
    }

    std::string m_name = "tank_threat";
};
} // namespace PartyBotEngine

#endif
