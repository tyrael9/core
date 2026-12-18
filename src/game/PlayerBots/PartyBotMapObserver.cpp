#include "Common.h"
#include "PartyBotMapObserver.h"
#include "Maps/MapRuntimeObserver.h"
#include "Maps/Map.h"
#include "Objects/Player.h"
#include "Group/Group.h"
#include "ObjectMgr.h"
#include "ObjectAccessor.h"
#include "World.h"
#include "PlayerBotMgr.h"
#include "CombatBotBaseAI.h"
#include "PartyBotAI.h"
#include "Spell.h"
#include "Engine/GroupRosterRegistry.h"
#include "Engine/MapMemberPartitionRegistry.h"
#include "Engine/GroupRaidObservationRegistry.h"
#include "Engine/GroupRaidAssignmentAuthority.h"
#include "Engine/GroupRaidCandidateProducer.h"
#include "Engine/CoreHealObservation.h"
#include "Engine/PartySnapshotBuilder.h"
#include "Engine/PartyCoordinator.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>
namespace
{
Player* FindItemUseObserverActor(std::uint64_t actorGuid)
{
    return actorGuid
        ? sObjectAccessor.FindPlayer(ObjectGuid(actorGuid))
        : nullptr;
}

class PartyBotMapObserver final : public MapRuntimeObserver
{
public:
    void OnPlayerSpellPreparing(
        PlayerSpellPreparingObservation const& observation) override
    {
        if (!observation.spellRuntimeId || !observation.actorGuid ||
            !observation.spellId || !observation.mapLifetimeGeneration)
            return;

        Player* const player = sObjectAccessor.FindPlayer(
            ObjectGuid(observation.actorGuid));
        Map* const map = player ? player->GetMap() : nullptr;
        if (!map || map->GetId() != observation.mapId ||
            map->GetInstanceId() != observation.instanceId ||
            map->GetLifetimeGeneration() != observation.mapLifetimeGeneration)
            return;

        PartyBotAI* const partyBotAI = dynamic_cast<PartyBotAI*>(player->AI());
        if (!partyBotAI)
            return;

        std::uint64_t encounterId = 0;
        std::uint64_t traceTargetGuid = 0;
        bool engineAction = false;
        std::uint64_t const actionId = partyBotAI->OnSpellCastPreparing(
            observation.spellId, observation.targetGuid,
            encounterId, traceTargetGuid, engineAction);
        if (actionId || encounterId || traceTargetGuid || engineAction)
        {
            PartyBotEngine::SpellActionCorrelation correlation;
            correlation.actorGuid = observation.actorGuid;
            correlation.actionId = actionId;
            correlation.encounterId = encounterId;
            correlation.targetGuid = traceTargetGuid;
            correlation.spellId = observation.spellId;
            correlation.mapId = observation.mapId;
            correlation.instanceId = observation.instanceId;
            correlation.mapLifetimeGeneration = observation.mapLifetimeGeneration;
            correlation.engineAction = engineAction;
            RecordSpellCorrelation(observation.spellRuntimeId, correlation);
        }
    }

    void OnPlayerSpellFinished(
        PlayerSpellTerminalObservation const& observation) override
    {
        if (!observation.spellRuntimeId || !observation.actorGuid ||
            !observation.spellId)
            return;

        PartyBotEngine::SpellActionCorrelation correlation;
        {
            std::lock_guard<std::mutex> lock(m_spellCorrelationMutex);
            auto const it = m_spellCorrelations.find(observation.spellRuntimeId);
            if (it == m_spellCorrelations.end())
                return;
            correlation = it->second;
            m_spellCorrelations.erase(it);
            m_detachedSpellCorrelations.erase(observation.spellRuntimeId);
        }

        // The correlation's Map identity describes where the action started.
        // A live Root SpellEvent may outlast a non-destructive detach/rebind
        // (and even the origin Map). Resolve the same actor by GUID on the
        // current world state; its AI/Group authority rejects stale bindings.
        if (correlation.actorGuid != observation.actorGuid ||
            correlation.spellId != observation.spellId)
            return;

        bool hasTargetMissCondition = false;
        std::uint8_t targetMissCondition = 0;
        for (PlayerSpellTargetResultObservation const& targetResult :
             observation.targetResults)
        {
            if (targetResult.targetGuid != correlation.targetGuid)
                continue;
            hasTargetMissCondition = true;
            targetMissCondition = targetResult.missCondition;
            break;
        }

        Player* const player = sObjectAccessor.FindPlayer(
            ObjectGuid(observation.actorGuid));
        PartyBotAI* const partyBotAI = player
            ? dynamic_cast<PartyBotAI*>(player->AI()) : nullptr;
        if (partyBotAI)
            partyBotAI->OnSpellCastFinished(
                correlation.actionId, correlation.encounterId,
                correlation.spellId, correlation.targetGuid,
                observation.success, observation.interrupted,
                correlation.engineAction, hasTargetMissCondition,
                targetMissCondition);
    }

    void OnPlayerItemUseStarted(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId dispatchId,
        std::uint64_t itemGuid, std::uint32_t itemEntry, std::uint32_t itemCount,
        std::uint8_t bagIndex, std::uint8_t itemSlot, std::uint8_t requestedSlot) override
    {
        Player* const player = FindItemUseObserverActor(actorGuid);
        if (!player || !dispatchId) return;
        PartyBotAI* bot=dynamic_cast<PartyBotAI*>(player->AI()); Map* map=player->GetMap();
        std::uint64_t const mapBindingGeneration = player->GetMapBindingGeneration();
        if (!bot || !map || !mapBindingGeneration) return;
        PartyBotEngine::ItemUseId itemUseId=bot->OnItemUsePreparing(itemGuid,itemEntry,itemCount,bagIndex,itemSlot,requestedSlot);
        if (!itemUseId) return;
        ItemUseDispatchCorrelation value;
        value.actorGuid=player->GetObjectGuid().GetRawValue(); value.itemUseId=itemUseId;
        value.mapId=map->GetId(); value.instanceId=map->GetInstanceId();
        value.mapLifetimeGeneration=map->GetLifetimeGeneration();
        value.mapBindingGeneration=mapBindingGeneration;
        std::lock_guard<std::mutex> lock(m_itemUseMutex); m_itemUseDispatches[dispatchId]=value;
    }
    void OnPlayerItemUseChildPreparing(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId dispatchId,
        CoreRuntime::SpellRuntimeId spellIdentity, std::uint8_t slotIndex, std::uint32_t spellId, bool triggered) override
    {
        Player* const player = FindItemUseObserverActor(actorGuid);
        if (!player || !dispatchId || !spellIdentity) return;
        ItemUseDispatchCorrelation dispatch;
        { std::lock_guard<std::mutex> lock(m_itemUseMutex); auto it=m_itemUseDispatches.find(dispatchId);
          if(it==m_itemUseDispatches.end()) return; dispatch=it->second; }
        if (!IsCurrentItemUseBinding(player,dispatch)) return;
        PartyBotAI* bot=dynamic_cast<PartyBotAI*>(player->AI()); if(!bot) return;
        PartyBotEngine::ItemUseChildId childId=bot->OnItemUseChildPreparing(dispatch.itemUseId,slotIndex,spellId,triggered);
        if (!childId) return;
        ItemUseChildCorrelation child;
        child.actorGuid=dispatch.actorGuid; child.itemUseId=dispatch.itemUseId; child.childId=childId;
        child.spellId=spellId; child.mapId=dispatch.mapId; child.instanceId=dispatch.instanceId;
        child.mapLifetimeGeneration=dispatch.mapLifetimeGeneration;
        child.mapBindingGeneration=dispatch.mapBindingGeneration;
        std::lock_guard<std::mutex> lock(m_itemUseMutex); m_itemUseChildren[spellIdentity]=child;
    }
    void OnPlayerItemUseSlotSkipped(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId dispatchId, std::uint8_t slotIndex) override
    {
        Player* const player = FindItemUseObserverActor(actorGuid);
        if (!player || !dispatchId) return;
        ItemUseDispatchCorrelation dispatch;
        { std::lock_guard<std::mutex> lock(m_itemUseMutex); auto it=m_itemUseDispatches.find(dispatchId);
          if(it==m_itemUseDispatches.end()) return; dispatch=it->second; }
        if (!IsCurrentItemUseBinding(player,dispatch)) return;
        if (PartyBotAI* bot=dynamic_cast<PartyBotAI*>(player->AI())) bot->OnItemUseSlotSkipped(dispatch.itemUseId,slotIndex);
    }
    void OnPlayerItemUseDispatchFinished(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId dispatchId) override
    {
        Player* const player = FindItemUseObserverActor(actorGuid);
        if (!player || !dispatchId) return;
        ItemUseDispatchCorrelation dispatch;
        { std::lock_guard<std::mutex> lock(m_itemUseMutex); auto it=m_itemUseDispatches.find(dispatchId);
          if(it==m_itemUseDispatches.end()) return; dispatch=it->second; m_itemUseDispatches.erase(it); }
        if (!IsCurrentItemUseBinding(player,dispatch)) return;
        if (PartyBotAI* bot=dynamic_cast<PartyBotAI*>(player->AI())) bot->OnItemUseDispatchComplete(dispatch.itemUseId);
    }
    void OnPlayerItemUseChildFinished(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId identity,
        std::uint32_t spellId, bool success, bool interrupted) override
    {
        Player* const player = FindItemUseObserverActor(actorGuid);
        if (!player || !identity) return;
        ItemUseChildCorrelation child;
        { std::lock_guard<std::mutex> lock(m_itemUseMutex); auto it=m_itemUseChildren.find(identity);
          if(it==m_itemUseChildren.end()) return; child=it->second; m_itemUseChildren.erase(it); }
        if (!IsCurrentItemUseBinding(player,child)) return;
        if (PartyBotAI* bot=dynamic_cast<PartyBotAI*>(player->AI()))
            bot->OnItemUseChildFinished(child.itemUseId,child.childId,spellId?spellId:child.spellId,success,interrupted);
    }
    void OnPlayerItemUseMutation(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId identity,
        PlayerItemUseMutationObservation const& event) override
    {
        Player* const player = FindItemUseObserverActor(actorGuid);
        if (!player || !identity) return;
        ItemUseChildCorrelation child;
        { std::lock_guard<std::mutex> lock(m_itemUseMutex); auto it=m_itemUseChildren.find(identity);
          if(it==m_itemUseChildren.end()) return; child=it->second; }
        if (!IsCurrentItemUseBinding(player,child)) return;
        if (PartyBotAI* bot=dynamic_cast<PartyBotAI*>(player->AI()))
            bot->OnItemUseMutation(child.itemUseId,child.childId,event.itemGuid,event.itemEntry,
                static_cast<std::uint8_t>(event.kind),static_cast<std::uint8_t>(event.phase),event.slotIndex,
                event.beforeCount,event.afterCount,event.beforeCharges,event.afterCharges,event.itemExistsAfter);
    }

    void OnWorldMapUpdateStarting() override
    {
        // Group::MemberSlot is the authoritative offline-preserving roster. Copy
        // only scalar/string values here on the World thread, before Map updates
        // fan out to worker threads; never publish GroupReference Player pointers.
        std::vector<PartyBotEngine::GroupRaid::GroupRosterObservation> groupRosterFrame;
        uint32 const rosterSampledAtMs = WorldTimer::getMSTime();
        for (auto groupItr = sObjectMgr.GetGroupMapBegin();
             groupItr != sObjectMgr.GetGroupMapEnd(); ++groupItr)
        {
            Group* const group = groupItr->second;
            if (!group || group->isBGGroup() || !group->GetId() ||
                !group->GetLifetimeGeneration())
                continue;
    
            PartyBotEngine::GroupRaid::GroupRosterObservation observation;
            observation.group.coreGroupId = group->GetId();
            observation.group.generation = group->GetLifetimeGeneration();
            observation.sampledAtMs = rosterSampledAtMs;
            observation.completeness =
                PartyBotEngine::GroupRaid::ObservationCompleteness::Complete;
            observation.rosterType = group->isRaidGroup()
                ? PartyBotEngine::GroupRaid::GroupRosterType::Raid
                : PartyBotEngine::GroupRaid::GroupRosterType::Party;
            observation.members.reserve(group->GetMembersCount());
    
            for (Group::MemberSlotList::const_iterator member =
                     group->GetMemberSlots().begin();
                 member != group->GetMemberSlots().end(); ++member)
            {
                PartyBotEngine::GroupRaid::GroupRosterMember value;
                value.guid = member->guid.GetRawValue();
                value.name = member->name;
                value.subgroup = member->group;
                value.assistant = member->assistant;
                // PlayerBotMgr retains authoritative Bot identities, including offline Bots.
                if (sPlayerBotMgr.IsPermanentBot(member->guid.GetCounter()))
                {
                    value.participantKind =
                        PartyBotEngine::GroupRaid::GroupParticipantKind::Bot;
                    value.participantProvenance =
                        PartyBotEngine::GroupRaid::GroupParticipantProvenance::PlayerBotRegistry;
                }
                else
                {
                    value.participantKind =
                        PartyBotEngine::GroupRaid::GroupParticipantKind::Human;
                    value.participantProvenance =
                        PartyBotEngine::GroupRaid::GroupParticipantProvenance::CharacterCache;
                }
                observation.members.push_back(std::move(value));
            }
    
            groupRosterFrame.push_back(std::move(observation));
        }
        PartyBotEngine::GroupRosterRegistry::Instance().PublishFrame(groupRosterFrame);
        // Expire stalled Map observations after the previous fan-out has joined
        // and before the next one starts. Map/Group cursors retain epoch fencing.
        PartyBotEngine::MapMemberPartitionRegistry::Instance().ExpireStalePartitions(
            rosterSampledAtMs, 5000u);
    }
    void OnMapUpdateFinished(Map& map) override
    {
    
        using namespace PartyBotEngine::GroupRaid;
    
        MapPartitionIdentity const partition = {
            map.GetId(), map.GetInstanceId(), map.GetLifetimeGeneration() };
        std::uint32_t const sampledAtMs = WorldTimer::getMSTime();
        std::map<std::uint32_t, MapMemberPartitionObservation> observationsByGroup;
    
        for (auto itr = map.GetPlayers().begin();
             itr != map.GetPlayers().end(); ++itr)
        {
            Player* const player = itr->getSource();
            if (!player || !player->IsInWorld() || player->GetMap() != &map)
                continue;
    
            Group* const group = player->GetGroup();
            if (!group || group->isBGGroup() || !group->GetId() ||
                !group->GetLifetimeGeneration())
                continue;
    
            GroupIdentity const identity = {
                group->GetId(), group->GetLifetimeGeneration() };
            GroupRosterCursor roster;
            if (!PartyBotEngine::GroupRosterRegistry::Instance().CopyCurrentComplete(identity, roster))
                continue;
    
            MapMemberPartitionObservation& local = observationsByGroup[group->GetId()];
            if (!local.group.IsValid())
            {
                local.group = identity;
                local.membership = roster.membership;
                local.partition = partition;
                local.sampledAtMs = sampledAtMs;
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
                PartyBotEngine::CaptureCoreDirectHealSpellProfiles(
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
            PartyBotEngine::CaptureCoreIncomingHealCredits(
                player, &map, member.periodicHealRemainingAmount,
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
                    healTarget->GetMapId() == map.GetId() &&
                    healTarget->GetInstanceId() == map.GetInstanceId() &&
                    group->IsMember(healTarget->GetObjectGuid()) &&
                    healTarget->GetObjectGuid().GetRawValue() ==
                        currentSpell->m_targets.getUnitTargetGuid().GetRawValue())
                {
                    std::uint32_t const healAmount =
                        PartyBotEngine::CoreHealObservation::EstimateInFlightDirectHeal(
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
                                map.GetId(), map.GetInstanceId(),
                                map.GetLifetimeGeneration(), correlation) &&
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
    
        std::vector<MapMemberPartitionObservation> frame;
        frame.reserve(observationsByGroup.size());
        for (auto& entry : observationsByGroup)
            frame.push_back(std::move(entry.second));
    
        PartyBotEngine::MapMemberPartitionRegistry::Instance().PublishFrame(
            partition, sampledAtMs, frame);
    }
    void OnPlayerAddedToWorld(std::uint64_t actorGuid) override
    {
        // Resolve on the same owner thread; PlayerBotMgr retains Bot-specific
        // session inspection and the established AI attachment sequence.
        Player* const player = FindItemUseObserverActor(actorGuid);
        if (!player || player->GetObjectGuid().GetRawValue() != actorGuid)
            return;
        sPlayerBotMgr.OnPlayerInWorld(player);
    }
    void OnPlayerRemovingFromMap(Map const& map, Player const& player) override
    {
        std::uint64_t actorGuid=player.GetObjectGuid().GetRawValue();
        {
            std::lock_guard<std::mutex> lock(m_spellCorrelationMutex);
            for (auto it = m_spellCorrelations.begin(); it != m_spellCorrelations.end();)
            {
                bool const belongsToLeavingBinding =
                    it->second.actorGuid == actorGuid &&
                    it->second.mapId == map.GetId() &&
                    it->second.instanceId == map.GetInstanceId() &&
                    it->second.mapLifetimeGeneration == map.GetLifetimeGeneration();
                if (!belongsToLeavingBinding)
                {
                    ++it;
                    continue;
                }

                // Preserve only a correlation whose exact Spell is still live
                // in a Core current-spell slot. Map::Remove(false) intentionally
                // leaves that SpellEvent intact; its later terminal must reach
                // PartyBotAI so the old owner binding can be rejected and cleared.
                bool liveRootSpell = false;
                for (uint32 slot = 0; slot < CURRENT_MAX_SPELL; ++slot)
                {
                    Spell* const currentSpell =
                        player.GetCurrentSpell(static_cast<CurrentSpellTypes>(slot));
                    if (currentSpell &&
                        currentSpell->GetRuntimeIdentityGeneration() == it->first)
                    {
                        liveRootSpell = true;
                        break;
                    }
                }

                if (liveRootSpell)
                {
                    m_detachedSpellCorrelations.insert(it->first);
                    ++it;
                }
                else
                {
                    m_detachedSpellCorrelations.erase(it->first);
                    it = m_spellCorrelations.erase(it);
                }
            }
        }
        {
            std::lock_guard<std::mutex> lock(m_itemUseMutex);
            for(auto it=m_itemUseDispatches.begin();it!=m_itemUseDispatches.end();)
                if(it->second.actorGuid==actorGuid && it->second.mapId==map.GetId() && it->second.instanceId==map.GetInstanceId() && it->second.mapLifetimeGeneration==map.GetLifetimeGeneration()) it=m_itemUseDispatches.erase(it);
                else ++it;
            for(auto it=m_itemUseChildren.begin();it!=m_itemUseChildren.end();)
                if(it->second.actorGuid==actorGuid && it->second.mapId==map.GetId() && it->second.instanceId==map.GetInstanceId() && it->second.mapLifetimeGeneration==map.GetLifetimeGeneration()) it=m_itemUseChildren.erase(it);
                else ++it;
        }
        std::uint64_t const oldBindingGeneration = player.GetMapBindingGeneration();
        if (oldBindingGeneration)
        {
            std::uint64_t const tombstoneBindingGeneration = NextCoreRuntimeIdentityGeneration();
            PartyBotEngine::GroupRaid::MapPartitionIdentity const partition = {
                map.GetId(), map.GetInstanceId(), map.GetLifetimeGeneration() };
            PartyBotEngine::MapMemberPartitionRegistry::Instance().InvalidateMember(
                partition, player.GetObjectGuid().GetRawValue(), oldBindingGeneration,
                tombstoneBindingGeneration, WorldTimer::getMSTime());
        }
        Group const* group = player.GetGroup();
        if (group && !group->isBGGroup())
        {
            std::shared_ptr<PartyBotEngine::PartyCoordinator> const coordinator =
                PartyBotEngine::PartyCoordinatorRegistry::GetExisting(
                    group->GetId(), map.GetId(), map.GetInstanceId());
            if (coordinator)
                coordinator->ReleaseReservationsForTarget(player.GetObjectGuid().GetRawValue());
        }
    }
    void OnPointMovementFinished(Unit* mover, std::uint64_t requestIdentity,
                                 std::uint32_t pointId, bool naturalCompletion,
                                 float finalDistance) override
    {
        Player* const player = mover ? mover->ToPlayer() : nullptr;
        if (!player)
            return;
        PartyBotAI* const partyBotAI = dynamic_cast<PartyBotAI*>(player->AI());
        if (partyBotAI)
            partyBotAI->OnPointMovementFinished(
                requestIdentity, pointId, naturalCompletion, finalDistance);
    }

    void OnMapDestroying(Map const& map) override
    {
        {
            std::lock_guard<std::mutex> lock(m_spellCorrelationMutex);
            for (auto it = m_spellCorrelations.begin(); it != m_spellCorrelations.end();)
                if (it->second.mapId == map.GetId() &&
                    it->second.instanceId == map.GetInstanceId() &&
                    it->second.mapLifetimeGeneration == map.GetLifetimeGeneration() &&
                    m_detachedSpellCorrelations.find(it->first) ==
                        m_detachedSpellCorrelations.end())
                {
                    it = m_spellCorrelations.erase(it);
                }
                else
                {
                    ++it;
                }
        }
        {
            std::lock_guard<std::mutex> lock(m_itemUseMutex);
            for(auto it=m_itemUseDispatches.begin();it!=m_itemUseDispatches.end();)
                if(it->second.mapId==map.GetId() && it->second.instanceId==map.GetInstanceId() && it->second.mapLifetimeGeneration==map.GetLifetimeGeneration()) it=m_itemUseDispatches.erase(it);
                else ++it;
            for(auto it=m_itemUseChildren.begin();it!=m_itemUseChildren.end();)
                if(it->second.mapId==map.GetId() && it->second.instanceId==map.GetInstanceId() && it->second.mapLifetimeGeneration==map.GetLifetimeGeneration()) it=m_itemUseChildren.erase(it);
                else ++it;
        }
        PartyBotEngine::GroupRaid::MapPartitionIdentity const partition = {
            map.GetId(), map.GetInstanceId(), map.GetLifetimeGeneration() };
        PartyBotEngine::MapMemberPartitionRegistry::Instance().RetirePartition(partition);
    }
    void OnWorldMapUpdateFinished() override
    {
        // All Map::DoUpdate workers, instance switches and delayed far teleports
        // have completed. Reduce every current Map partition exactly once on the
        // World thread and publish one shared Group/Raid value for the next fan-out.
        std::vector<PartyBotEngine::GroupRaid::GroupRosterCursor> currentGroupRosters;
        PartyBotEngine::GroupRosterRegistry::Instance().CopyAllCurrentComplete(
            currentGroupRosters);
    
        PartyBotEngine::GroupRaidObservationRegistry& groupObservationRegistry =
            PartyBotEngine::GroupRaidObservationRegistry::Instance();
        groupObservationRegistry.BeginFrame();
        uint32 const groupObservationSampledAtMs = WorldTimer::getMSTime();
        for (PartyBotEngine::GroupRaid::GroupRosterCursor const& roster :
             currentGroupRosters)
        {
            std::vector<PartyBotEngine::GroupRaid::MapMemberPartitionCursor> partitions;
            PartyBotEngine::MapMemberPartitionRegistry::Instance().CopyPartitionsForGroup(
                roster.group, partitions);
            groupObservationRegistry.ReduceAndPublish(
                roster, partitions, groupObservationSampledAtMs,
                PartyBotEngine::GroupRaidObservationRegistry::DefaultMaxSourceAgeMs,
                PartyBotEngine::GroupRaidObservationRegistry::DefaultMaxSampleSkewMs);
        }
        groupObservationRegistry.EndFrame();
    
        // One World-thread producer builds one complete candidate batch from all
        // Map partitions and submits it once to the process-wide Group authority.
        std::vector<PartyBotEngine::GroupRaid::GroupIdentity> activeGroupIdentities;
        activeGroupIdentities.reserve(currentGroupRosters.size());
        PartyBotEngine::GroupRaid::GroupRaidAssignmentAuthorityRegistry& assignmentRegistry =
            PartyBotEngine::GroupRaid::GroupRaidAssignmentAuthorityRegistry::Instance();
        for (PartyBotEngine::GroupRaid::GroupRosterCursor const& roster :
             currentGroupRosters)
        {
            activeGroupIdentities.push_back(roster.group);
            std::shared_ptr<PartyBotEngine::GroupRaid::GroupRaidAssignmentAuthority>
                authority = assignmentRegistry.Acquire(roster.group);
            if (!authority)
                continue;
            uint32 const arbitrationNowMs = WorldTimer::getMSTime();
            PartyBotEngine::GroupRaid::GroupRaidObservation observation;
            if (!groupObservationRegistry.CopyCurrent(
                    roster.group, roster.membership, arbitrationNowMs,
                    PartyBotEngine::GroupRaidObservationRegistry::DefaultMaxSourceAgeMs,
                    observation))
                continue;
            PartyBotEngine::GroupRaid::AuthorityResult const published =
                authority->PublishObservation(observation);
            if (published != PartyBotEngine::GroupRaid::AuthorityResult::Accepted)
                continue; // Partial/Unknown closes and cancels the gate.
            PartyBotEngine::GroupRaid::GroupRaidCandidateBatch batch;
            PartyBotEngine::GroupRaid::CandidateProductionResult const produced =
                PartyBotEngine::GroupRaid::BuildGroupRaidCandidateBatch(
                    observation, arbitrationNowMs, 5000u, batch);
            if (produced != PartyBotEngine::GroupRaid::CandidateProductionResult::Produced &&
                produced != PartyBotEngine::GroupRaid::CandidateProductionResult::NoCandidates)
                continue;
            // Include active Group-wide Heal reservations before deriving new
            // coverage. The same batch is arbitrated once; no Map owns a planner.
            std::vector<PartyBotEngine::GroupRaid::AuthorizedAssignment>
                activeHealAssignments;
            if (!authority->CopyActiveHealAssignments(
                    arbitrationNowMs, activeHealAssignments))
                continue;
            PartyBotEngine::GroupRaid::CandidateProductionResult const healProduced =
                PartyBotEngine::GroupRaid::AppendGroupRaidHealCandidates(
                    observation, activeHealAssignments, arbitrationNowMs, 5000u, batch);
            if (healProduced != PartyBotEngine::GroupRaid::CandidateProductionResult::Produced &&
                healProduced != PartyBotEngine::GroupRaid::CandidateProductionResult::NoCandidates)
                continue;
    
            std::vector<PartyBotEngine::GroupRaid::AuthorizedAssignment> accepted;
            authority->Arbitrate(batch.candidates, arbitrationNowMs, accepted);
        }
        assignmentRegistry.RetireAbsentGroups(activeGroupIdentities);
    }
public:
    bool RecordSpellCorrelation(
        CoreRuntime::SpellRuntimeId spellRuntimeId,
        PartyBotEngine::SpellActionCorrelation const& correlation)
    {
        if (!spellRuntimeId || !correlation.actorGuid ||
            !correlation.mapLifetimeGeneration)
            return false;
        std::lock_guard<std::mutex> lock(m_spellCorrelationMutex);
        m_detachedSpellCorrelations.erase(spellRuntimeId);
        m_spellCorrelations[spellRuntimeId] = correlation;
        return true;
    }

    void RetireSpellCorrelation(
        CoreRuntime::SpellRuntimeId spellRuntimeId,
        std::uint64_t actorGuid, std::uint32_t mapId,
        std::uint32_t instanceId, std::uint64_t mapLifetimeGeneration)
    {
        if (!spellRuntimeId || !actorGuid)
            return;
        std::lock_guard<std::mutex> lock(m_spellCorrelationMutex);
        auto const it = m_spellCorrelations.find(spellRuntimeId);
        if (it != m_spellCorrelations.end() &&
            it->second.actorGuid == actorGuid &&
            it->second.mapId == mapId &&
            it->second.instanceId == instanceId &&
            it->second.mapLifetimeGeneration == mapLifetimeGeneration)
        {
            m_spellCorrelations.erase(it);
            m_detachedSpellCorrelations.erase(spellRuntimeId);
        }
    }

    bool CopySpellCorrelation(
        CoreRuntime::SpellRuntimeId spellRuntimeId,
        std::uint64_t actorGuid, std::uint32_t mapId,
        std::uint32_t instanceId, std::uint64_t mapLifetimeGeneration,
        PartyBotEngine::SpellActionCorrelation& correlation) const
    {
        if (!spellRuntimeId || !actorGuid)
            return false;
        std::lock_guard<std::mutex> lock(m_spellCorrelationMutex);
        auto const it = m_spellCorrelations.find(spellRuntimeId);
        if (it == m_spellCorrelations.end())
            return false;
        PartyBotEngine::SpellActionCorrelation const& value = it->second;
        if (value.actorGuid != actorGuid || value.mapId != mapId ||
            value.instanceId != instanceId ||
            value.mapLifetimeGeneration != mapLifetimeGeneration)
            return false;
        correlation = value;
        return true;
    }

private:
    struct ItemUseDispatchCorrelation { std::uint64_t actorGuid=0; PartyBotEngine::ItemUseId itemUseId{}; std::uint32_t mapId=0,instanceId=0; std::uint64_t mapLifetimeGeneration=0,mapBindingGeneration=0; };
    struct ItemUseChildCorrelation { std::uint64_t actorGuid=0; PartyBotEngine::ItemUseId itemUseId{}; PartyBotEngine::ItemUseChildId childId{}; std::uint32_t spellId=0,mapId=0,instanceId=0; std::uint64_t mapLifetimeGeneration=0,mapBindingGeneration=0; };
    template<class Correlation>
    static bool IsCurrentItemUseBinding(Player* player, Correlation const& value)
    {
        if (!player || player->GetObjectGuid().GetRawValue()!=value.actorGuid) return false;
        Map* map=player->GetMap();
        return map && player->GetMapBindingGeneration()==value.mapBindingGeneration &&
            map->GetId()==value.mapId && map->GetInstanceId()==value.instanceId &&
            map->GetLifetimeGeneration()==value.mapLifetimeGeneration;
    }
    mutable std::mutex m_spellCorrelationMutex;
    std::map<CoreRuntime::SpellRuntimeId,PartyBotEngine::SpellActionCorrelation> m_spellCorrelations;
    std::set<CoreRuntime::SpellRuntimeId> m_detachedSpellCorrelations;
    std::mutex m_itemUseMutex;
    std::map<CoreRuntime::ItemUseDispatchId,ItemUseDispatchCorrelation> m_itemUseDispatches;
    std::map<CoreRuntime::SpellRuntimeId,ItemUseChildCorrelation> m_itemUseChildren;
};
PartyBotMapObserver s_partyBotMapObserver;
}
namespace PartyBotEngine
{
bool RecordPartyBotSpellActionCorrelation(
    CoreRuntime::SpellRuntimeId spellRuntimeId,
    SpellActionCorrelation const& correlation)
{
    return s_partyBotMapObserver.RecordSpellCorrelation(
        spellRuntimeId, correlation);
}

bool CopyPartyBotSpellActionCorrelation(
    CoreRuntime::SpellRuntimeId spellRuntimeId,
    std::uint64_t actorGuid, std::uint32_t mapId,
    std::uint32_t instanceId, std::uint64_t mapLifetimeGeneration,
    SpellActionCorrelation& correlation)
{
    return s_partyBotMapObserver.CopySpellCorrelation(
        spellRuntimeId, actorGuid, mapId, instanceId,
        mapLifetimeGeneration, correlation);
}

void RetirePartyBotSpellActionCorrelation(
    CoreRuntime::SpellRuntimeId spellRuntimeId,
    std::uint64_t actorGuid, std::uint32_t mapId,
    std::uint32_t instanceId, std::uint64_t mapLifetimeGeneration)
{
    s_partyBotMapObserver.RetireSpellCorrelation(
        spellRuntimeId, actorGuid, mapId, instanceId,
        mapLifetimeGeneration);
}

bool CopyPartyBotFollowMovementObservation(
    Player* player, std::uint64_t& targetGuid, std::uint8_t& formationSlot)
{
    targetGuid = 0;
    formationSlot = 0xff;
    PartyBotAI* const botAI = player
        ? dynamic_cast<PartyBotAI*>(player->AI()) : nullptr;
    return botAI && botAI->CopyFollowMovementObservation(
        targetGuid, formationSlot);
}
}
bool RegisterPartyBotMapObserver()
{
    return RegisterMapRuntimeObserver(&s_partyBotMapObserver);
}
void UnregisterPartyBotMapObserver()
{
    UnregisterMapRuntimeObserver(&s_partyBotMapObserver);
}
