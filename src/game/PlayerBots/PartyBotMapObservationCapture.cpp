#include "Common.h"
#include "PartyBotMapObservationCapture.h"
#include "PartyBotFollowMovementCapture.h"
#include "PartyBotSpellActionCorrelationStore.h"
#include "CoreHealObservationCapture.h"
#include "Maps/Map.h"
#include "Objects/Player.h"
#include "Group/Group.h"
#include "World.h"
#include "ObjectAccessor.h"
#include "PlayerBotMgr.h"
#include "CombatBotBaseAI.h"
#include "PartyBotAI.h"
#include "Spell.h"
#include "CoreHealObservation.h"
#include "Engine/GroupRaidObservationStore.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace PartyBotHost
{
MapMemberPartitionFrame CapturePartyBotMapMemberPartitionFrame(
    MapUpdateFinishedObservation const& observation)
{
    MapMemberPartitionFrame captured;


    using namespace PartyBotEngine::GroupRaid;

    captured.partition = {
        observation.mapId, observation.instanceId,
        observation.mapLifetimeGeneration };
    captured.sampledAtMs = WorldTimer::getMSTime();
    if (!observation.mapLifetimeGeneration)
        return captured;

    std::map<std::uint32_t, MapMemberPartitionObservation> observationsByGroup;

    // MapRuntimeObserver carries only actor identities. Resolve each Player
    // inside the Host on the owning Map thread and fence it to this exact
    // Map lifetime before reading Group, Spell, Aura or threat facts.
    for (std::uint64_t const playerGuid : observation.playerGuids)
    {
        if (!playerGuid)
            continue;
        Player* const player =
            sObjectAccessor.FindPlayer(ObjectGuid(playerGuid));
        if (!player || !player->IsInWorld())
            continue;
        Map* const map = player->GetMap();
        if (!map || map->GetId() != observation.mapId ||
            map->GetInstanceId() != observation.instanceId ||
            map->GetLifetimeGeneration() !=
                observation.mapLifetimeGeneration)
            continue;

        Group* const group = player->GetGroup();
        if (!group || group->isBGGroup() || !group->GetId() ||
            !group->GetLifetimeGeneration())
            continue;

        GroupIdentity const identity = {
            group->GetId(), group->GetLifetimeGeneration() };
        GroupRosterCursor roster;
        if (!PartyBotEngine::GroupRaid::CopyCurrentCompleteGroupRoster(identity, roster))
            continue;

        MapMemberPartitionObservation& local = observationsByGroup[group->GetId()];
        if (!local.group.IsValid())
        {
            local.group = identity;
            local.membership = roster.membership;
            local.partition = captured.partition;
            local.sampledAtMs = captured.sampledAtMs;
            local.completeness = ObservationCompleteness::Complete;
        }
        else if (local.group != identity || local.membership != roster.membership)
        {
            // Never merge rows from different Group lifetimes or roster frames.
            local.completeness = ObservationCompleteness::Unknown;
            local.members.clear();
            continue;
        }

        PartyBotEngine::Guid const memberGuid = player->GetObjectGuid().GetRawValue();
        auto const rosterMember = std::lower_bound(
            roster.members.begin(), roster.members.end(), memberGuid,
            [](GroupRosterMember const& member, PartyBotEngine::Guid guid)
            { return member.guid < guid; });
        if (rosterMember == roster.members.end() || rosterMember->guid != memberGuid)
        {
            local.completeness = ObservationCompleteness::Partial;
            continue;
        }

        std::uint64_t const bindingGeneration = player->GetMapBindingGeneration();
        if (!bindingGeneration)
        {
            local.completeness = ObservationCompleteness::Partial;
            continue;
        }

        MapMemberObservation member;
        member.memberGuid = memberGuid;
        member.bindingGeneration.value = bindingGeneration;

        // Class/role facts are copied locally. Only a Bot in the authoritative
        // roster can become a healer candidate; Human healer casts still
        // contribute through the separate in-flight Heal value below.
        member.classId = player->GetClass();
        if (rosterMember->participantKind == GroupParticipantKind::Bot)
        {
            bool const supportedHealerClass =
                member.classId == CLASS_PRIEST ||
                member.classId == CLASS_PALADIN ||
                member.classId == CLASS_SHAMAN ||
                member.classId == CLASS_DRUID;
            CombatBotBaseAI* const combatAI =
                dynamic_cast<CombatBotBaseAI*>(player->AI());
            member.isHealerBot = supportedHealerClass && combatAI &&
                combatAI->GetRole() == ROLE_HEALER;
        }
        member.validFields |= MemberFieldHealerIdentity;
        // Spell profiles are capability claims, not generic Player facts.
        // Publish them only when the complete Group roster identifies this
        // actor as a healer Bot; legacy/incomplete test rosters may omit the
        // participant kind and must not accidentally advertise Bot profiles.
        if (member.isHealerBot)
            PartyBotHost::CaptureCoreDirectHealSpellProfiles(
                player, member.directHealSpellProfiles);
        member.validFields |= MemberFieldHealSpellProfiles;

        std::uint32_t const maxHealth = player->GetMaxHealth();
        std::uint32_t const health = player->GetHealth();
        if (maxHealth && health <= maxHealth)
        {
            member.health = health;
            member.maxHealth = maxHealth;
            member.power = player->GetPower(player->GetPowerType());
            member.maxPower = player->GetMaxPower(player->GetPowerType());
            member.validFields |= MemberFieldHealthResources;
        }

        // Reuse the exact conservative HoT/absorb projection used by the
        // existing local HealerPolicy. Only guaranteed HoT lower bounds and
        // audited all-school absorb pools become Group-wide value credit.
        PartyBotHost::CaptureCoreIncomingHealCredits(
            player, map, member.periodicHealRemainingAmount,
            member.allSchoolAbsorbRemainingAmount);
        member.validFields |= MemberFieldIncomingHealCredit;

        float const x = player->GetPositionX();
        float const y = player->GetPositionY();
        float const z = player->GetPositionZ();
        float const orientation = player->GetOrientation();
        if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z) &&
            std::isfinite(orientation))
        {
            member.x = x;
            member.y = y;
            member.z = z;
            member.orientation = orientation;
            member.validFields |= MemberFieldPosition;
        }

        member.alive = player->IsAlive();
        member.inCombat = player->IsInCombat();
        member.validFields |= MemberFieldCombat;

        Unit* const victim = player->GetVictim();
        member.victimGuid = victim ? victim->GetObjectGuid().GetRawValue() : 0;
        member.validFields |= MemberFieldTarget;

        Spell* currentSpell = player->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!currentSpell)
            currentSpell = player->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
        if (!currentSpell)
            currentSpell = player->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL);
        if (currentSpell)
        {
            if (!currentSpell->m_spellInfo)
            {
                local.completeness = ObservationCompleteness::Partial;
                continue;
            }
            member.currentSpellId = currentSpell->m_spellInfo->Id;
            member.currentSpellState = static_cast<std::uint32_t>(currentSpell->getState());

            // Estimate only supported direct heals against a live same-Map
            // Group Player. Unsupported shapes remain zero/Unknown credit.
            Unit* const healTarget = currentSpell->m_targets.getUnitTarget();
            if (healTarget && healTarget->IsInWorld() &&
                healTarget->GetTypeId() == TYPEID_PLAYER &&
                healTarget->GetMap() == &map &&
                healTarget->GetMapId() == map->GetId() &&
                healTarget->GetInstanceId() == map->GetInstanceId() &&
                group->IsMember(healTarget->GetObjectGuid()) &&
                healTarget->GetObjectGuid().GetRawValue() ==
                    currentSpell->m_targets.getUnitTargetGuid().GetRawValue())
            {
                std::uint32_t const healAmount =
                    PartyBotHost::CoreHealObservation::EstimateInFlightDirectHeal(
                        currentSpell, healTarget);
                if (healAmount)
                {
                    member.inFlightHealTargetGuid =
                        healTarget->GetObjectGuid().GetRawValue();
                    member.inFlightHealSpellId = currentSpell->m_spellInfo->Id;
                    member.inFlightHealAmount = healAmount;
                    member.inFlightHealRemainingCastMs =
                        currentSpell->GetCastedTime();
                    // Spell owns only gameplay state. Bot action identity
                    // is joined from the bridge registry by typed SpellRuntimeId
                    // and the exact owning Map/actor binding.
                    PartyBotEngine::SpellActionCorrelation correlation;
                    if (PartyBotEngine::CopyPartyBotSpellActionCorrelation(
                            currentSpell->GetRuntimeIdentityGeneration(),
                            player->GetObjectGuid().GetRawValue(),
                            map->GetId(), map->GetInstanceId(),
                            map->GetLifetimeGeneration(), correlation) &&
                        correlation.spellId == member.inFlightHealSpellId &&
                        correlation.targetGuid == member.inFlightHealTargetGuid)
                    {
                        member.inFlightHealActionId = correlation.actionId;
                        member.inFlightHealEngineAction =
                            correlation.engineAction &&
                            correlation.actionId != 0;
                    }
                }
            }
        }
        member.validFields |= MemberFieldCurrentSpell | MemberFieldInFlightHeal;

        if (!member.IsValid())
        {
            local.completeness = ObservationCompleteness::Partial;
            continue;
        }
        local.members.push_back(std::move(member));
    }

    captured.observations.reserve(observationsByGroup.size());
    for (auto& entry : observationsByGroup)
        captured.observations.push_back(std::move(entry.second));

    return captured;

}

bool CopyPartyBotFollowMovementObservation(
    Player& player, std::uint64_t& targetGuid, std::uint8_t& formationSlot)
{
    targetGuid = 0;
    formationSlot = 0xff;
    PartyBotAI* const botAI = dynamic_cast<PartyBotAI*>(player.AI());
    return botAI && botAI->CopyFollowMovementObservation(
        targetGuid, formationSlot);
}
} // namespace PartyBotHost
