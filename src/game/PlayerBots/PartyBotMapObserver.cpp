#include "Common.h"
#include "PartyBotMapObserver.h"
#include "PartyBotMapObservationCapture.h"
#include "Maps/MapRuntimeObserver.h"
#include "Maps/Map.h"
#include "Objects/Player.h"
#include "Group/Group.h"
#include "ObjectMgr.h"
#include "ObjectAccessor.h"
#include "World.h"
#include "PlayerBotMgr.h"
#include "PartyBotAI.h"
#include "Engine/GroupRaidObservationStore.h"
#include "Engine/GroupRaidWorldCoordinator.h"
#include <algorithm>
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
        PartyBotEngine::GroupRaid::PublishGroupRosterObservationFrame(groupRosterFrame);
        // Expire stalled Map observations after the previous fan-out has joined
        // and before the next one starts. Map/Group cursors retain epoch fencing.
        PartyBotEngine::GroupRaid::ExpireStaleMapMemberPartitions(
            rosterSampledAtMs, 5000u);
    }
    void OnMapUpdateFinished(Map& map) override
    {
        PartyBotHost::MapMemberPartitionFrame const frame =
            PartyBotHost::CapturePartyBotMapMemberPartitionFrame(map);
        PartyBotEngine::GroupRaid::PublishMapMemberPartitionObservationFrame(
            frame.partition, frame.sampledAtMs, frame.observations);
    }
    void OnPlayerRemovingFromMap(
        PlayerRemovingFromMapObservation const& observation) override
    {
        std::uint64_t const actorGuid = observation.actorGuid;
        if (!actorGuid || !observation.mapLifetimeGeneration)
            return;

        {
            std::lock_guard<std::mutex> lock(m_spellCorrelationMutex);
            for (auto it = m_spellCorrelations.begin(); it != m_spellCorrelations.end();)
            {
                bool const belongsToLeavingBinding =
                    it->second.actorGuid == actorGuid &&
                    it->second.mapId == observation.mapId &&
                    it->second.instanceId == observation.instanceId &&
                    it->second.mapLifetimeGeneration ==
                        observation.mapLifetimeGeneration;
                if (!belongsToLeavingBinding)
                {
                    ++it;
                    continue;
                }

                // Map::Remove(false) intentionally leaves an in-flight root
                // SpellEvent intact. Core copied its live runtime identities
                // into this value event, so retain only matching correlations;
                // their later terminal can reject the stale owner binding.
                bool const liveRootSpell = std::find(
                    observation.currentSpellRuntimeIds.begin(),
                    observation.currentSpellRuntimeIds.end(),
                    it->first) != observation.currentSpellRuntimeIds.end();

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
            for (auto it = m_itemUseDispatches.begin();
                 it != m_itemUseDispatches.end();)
            {
                if (it->second.actorGuid == actorGuid &&
                    it->second.mapId == observation.mapId &&
                    it->second.instanceId == observation.instanceId &&
                    it->second.mapLifetimeGeneration ==
                        observation.mapLifetimeGeneration)
                    it = m_itemUseDispatches.erase(it);
                else
                    ++it;
            }
            for (auto it = m_itemUseChildren.begin();
                 it != m_itemUseChildren.end();)
            {
                if (it->second.actorGuid == actorGuid &&
                    it->second.mapId == observation.mapId &&
                    it->second.instanceId == observation.instanceId &&
                    it->second.mapLifetimeGeneration ==
                        observation.mapLifetimeGeneration)
                    it = m_itemUseChildren.erase(it);
                else
                    ++it;
            }
        }

        std::uint64_t const oldBindingGeneration =
            observation.mapBindingGeneration;
        if (oldBindingGeneration)
        {
            std::uint64_t const tombstoneBindingGeneration =
                NextCoreRuntimeIdentityGeneration();
            PartyBotEngine::GroupRaid::MapPartitionIdentity const partition = {
                observation.mapId, observation.instanceId,
                observation.mapLifetimeGeneration };
            PartyBotEngine::GroupRaid::InvalidateMapMemberPartitionMember(
                partition, actorGuid, oldBindingGeneration,
                tombstoneBindingGeneration, WorldTimer::getMSTime());
        }
        if (observation.groupId)
            PartyBotEngine::NotifyTargetRemovedFromMap(
                observation.groupId, observation.mapId,
                observation.instanceId, actorGuid);
    }
    void OnPointMovementFinished(
        PointMovementFinishedObservation const& observation) override
    {
        if (!observation.moverGuid || !observation.requestIdentity ||
            !observation.mapLifetimeGeneration)
            return;

        Player* const player = sObjectAccessor.FindPlayer(
            ObjectGuid(observation.moverGuid));
        if (!player || !player->IsInWorld())
            return;
        Map* const map = player->GetMap();
        if (!map || map->GetId() != observation.mapId ||
            map->GetInstanceId() != observation.instanceId ||
            map->GetLifetimeGeneration() != observation.mapLifetimeGeneration)
            return;

        PartyBotAI* const partyBotAI = dynamic_cast<PartyBotAI*>(player->AI());
        if (partyBotAI)
            partyBotAI->OnPointMovementFinished(
                observation.requestIdentity, observation.pointId,
                observation.naturalCompletion, observation.finalDistance);
    }

    void OnMapDestroying(
        MapDestroyingObservation const& observation) override
    {
        {
            std::lock_guard<std::mutex> lock(m_spellCorrelationMutex);
            for (auto it = m_spellCorrelations.begin(); it != m_spellCorrelations.end();)
                if (it->second.mapId == observation.mapId &&
                    it->second.instanceId == observation.instanceId &&
                    it->second.mapLifetimeGeneration ==
                        observation.mapLifetimeGeneration &&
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
            for (auto it = m_itemUseDispatches.begin();
                 it != m_itemUseDispatches.end();)
            {
                if (it->second.mapId == observation.mapId &&
                    it->second.instanceId == observation.instanceId &&
                    it->second.mapLifetimeGeneration ==
                        observation.mapLifetimeGeneration)
                    it = m_itemUseDispatches.erase(it);
                else
                    ++it;
            }
            for (auto it = m_itemUseChildren.begin();
                 it != m_itemUseChildren.end();)
            {
                if (it->second.mapId == observation.mapId &&
                    it->second.instanceId == observation.instanceId &&
                    it->second.mapLifetimeGeneration ==
                        observation.mapLifetimeGeneration)
                    it = m_itemUseChildren.erase(it);
                else
                    ++it;
            }
        }
        PartyBotEngine::GroupRaid::MapPartitionIdentity const partition = {
            observation.mapId, observation.instanceId,
            observation.mapLifetimeGeneration };
        PartyBotEngine::GroupRaid::RetireMapMemberPartition(
            partition);
    }
    void OnWorldMapUpdateFinished() override
    {
        // All Map workers have joined. The generic Core bridge supplies only
        // detached clock values; Engine owns Group/Raid reduction, candidate
        // production, Heal coverage composition and global arbitration.
        std::uint32_t const observationSampledAtMs = WorldTimer::getMSTime();
        std::uint32_t const arbitrationNowMs = WorldTimer::getMSTime();
        PartyBotEngine::GroupRaid::ProcessGroupRaidWorldFrame(
            observationSampledAtMs, arbitrationNowMs);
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
