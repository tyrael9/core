#ifndef MANGOS_PARTYBOT_TANK_AGGRO_RECOVERY_TRIGGER_H
#define MANGOS_PARTYBOT_TANK_AGGRO_RECOVERY_TRIGGER_H

#include "DecisionContext.h"
#include "ThreatBudget.h"
#include "Trigger.h"

#include <cmath>

namespace PartyBotEngine
{
// F59b: recognize a Tank that has lost an existing hostile threat lead to
// another live party member. This trigger only requests renewed normal attacks;
// it does not bypass Core's 110%/130% victim-selection threshold or cast Taunt.
// Class-specific Taunt/Growl must be a separate spell action with independent
// availability, immunity, range, cooldown and final live-target preflight.
class TankAggroRecoveryTrigger final : public Trigger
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

        for (HostileSnapshot const& hostile : context.snapshot.hostiles)
        {
            if (!hostile.guid || !hostile.alive || hostile.crowdControlProtected ||
                hostile.guid == context.bot.guid ||
                hostile.guid == context.bot.victimGuid)
                continue;

            PartyMemberSnapshot const* victim =
                FindUniqueMember(context.snapshot, hostile.victimGuid);
            if (!victim || !IsCurrentPartyMember(context.snapshot, *victim) ||
                victim->guid == context.bot.guid || IsTank(*victim))
                continue;

            // Both the current victim and the acting Tank must have one
            // accessible, online, finite Core threat row. Duplicate, offline,
            // inaccessible or malformed references never authorize recovery.
            if (!HasUsableThreatEntry(hostile, victim->guid) ||
                !HasUsableThreatEntry(hostile, context.bot.guid))
                continue;

            ThreatBudgetAssessment const budget = AssessThreatBudget(
                context.snapshot, hostile.guid, context.bot.guid,
                context.nowMs, MaxSnapshotAgeMs);
            if ((budget.status != ThreatBudgetStatus::BudgetAvailable &&
                 budget.status != ThreatBudgetStatus::AtOrOverBudget) ||
                budget.currentVictimGuid != victim->guid ||
                budget.currentVictimThreat <= 0.0f ||
                budget.memberThreat <= 0.0f ||
                // Core's selectNextVictim uses strict > 110% in melee and
                // strict > 130% at range. At equality, keep attacking; above
                // the threshold, don't spam a target the Core should switch to.
                budget.memberThreat > budget.thresholdThreat)
                continue;

            ActionCandidate candidate;
            candidate.actionName = context.bot.selectionGuid == hostile.guid
                ? "core_attack_target"
                : "core_select_hostile_target";
            candidate.targetGuid = hostile.guid;
            candidate.basePriority = GetRecoveryPriority(*victim);
            candidate.channel = ActionChannel::Targeting;
            candidates.push_back(candidate);
        }
    }

private:
    enum { MaxSnapshotAgeMs = 250 };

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

    static bool IsTank(PartyMemberSnapshot const& member)
    {
        PartyRole const role = static_cast<PartyRole>(member.roleId);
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

    static ThreatEntrySnapshot const* FindUniqueThreatEntry(
        HostileSnapshot const& hostile, Guid unitGuid)
    {
        ThreatEntrySnapshot const* found = nullptr;
        for (ThreatEntrySnapshot const& entry : hostile.threat)
        {
            if (entry.unitGuid != unitGuid)
                continue;
            if (found)
                return nullptr;
            found = &entry;
        }
        return found;
    }

    static bool HasUsableThreatEntry(HostileSnapshot const& hostile, Guid unitGuid)
    {
        ThreatEntrySnapshot const* entry =
            FindUniqueThreatEntry(hostile, unitGuid);
        return entry && entry->online && entry->accessible &&
            std::isfinite(entry->threat) && entry->threat >= 0.0f;
    }

    static float GetRecoveryPriority(PartyMemberSnapshot const& victim)
    {
        PartyRole const role = static_cast<PartyRole>(victim.roleId);
        if (role == PartyRole::Healer)
            return 400.0f;
        if (role == PartyRole::MeleeDamage ||
            role == PartyRole::RangedDamage)
            return 340.0f;
        if (role == PartyRole::Support)
            return 310.0f;
        return 300.0f;
    }

    std::string m_name = "tank_aggro_recovery";
};
} // namespace PartyBotEngine

#endif
