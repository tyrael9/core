#include "Common.h"
#include "PartyBotItemUseObserver.h"
#include "PartyBotItemUseCorrelationStore.h"
#include "Maps/MapRuntimeObserver.h"
#include "Maps/Map.h"
#include "Objects/Player.h"
#include "ObjectAccessor.h"
#include "PartyBotAI.h"

namespace
{
// ItemUse event forwarding is isolated here; Map snapshot and teardown hooks
// remain owned by PartyBotMapObserver.
Player* FindItemUseObserverActor(std::uint64_t actorGuid)
{
    return actorGuid
        ? sObjectAccessor.FindPlayer(ObjectGuid(actorGuid))
        : nullptr;
}

class PartyBotItemUseObserver final : public MapRuntimeObserver
{
public:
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
        PartyBotHost::ItemUseDispatchCorrelation value;
        value.actorGuid=player->GetObjectGuid().GetRawValue(); value.itemUseId=itemUseId;
        value.mapId=map->GetId(); value.instanceId=map->GetInstanceId();
        value.mapLifetimeGeneration=map->GetLifetimeGeneration();
        value.mapBindingGeneration=mapBindingGeneration;
        PartyBotHost::RecordPartyBotItemUseDispatchCorrelation(dispatchId, value);
    }
    void OnPlayerItemUseChildPreparing(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId dispatchId,
        CoreRuntime::SpellRuntimeId spellIdentity, std::uint8_t slotIndex, std::uint32_t spellId, bool triggered) override
    {
        Player* const player = FindItemUseObserverActor(actorGuid);
        if (!player || !dispatchId || !spellIdentity) return;
        PartyBotHost::ItemUseDispatchCorrelation dispatch;
        if (!PartyBotHost::CopyPartyBotItemUseDispatchCorrelation(dispatchId, dispatch)) return;
        if (!IsCurrentItemUseBinding(player,dispatch)) return;
        PartyBotAI* bot=dynamic_cast<PartyBotAI*>(player->AI()); if(!bot) return;
        PartyBotEngine::ItemUseChildId childId=bot->OnItemUseChildPreparing(dispatch.itemUseId,slotIndex,spellId,triggered);
        if (!childId) return;
        PartyBotHost::ItemUseChildCorrelation child;
        child.actorGuid=dispatch.actorGuid; child.itemUseId=dispatch.itemUseId; child.childId=childId;
        child.spellId=spellId; child.mapId=dispatch.mapId; child.instanceId=dispatch.instanceId;
        child.mapLifetimeGeneration=dispatch.mapLifetimeGeneration;
        child.mapBindingGeneration=dispatch.mapBindingGeneration;
        PartyBotHost::RecordPartyBotItemUseChildCorrelation(spellIdentity, child);
    }
    void OnPlayerItemUseSlotSkipped(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId dispatchId, std::uint8_t slotIndex) override
    {
        Player* const player = FindItemUseObserverActor(actorGuid);
        if (!player || !dispatchId) return;
        PartyBotHost::ItemUseDispatchCorrelation dispatch;
        if (!PartyBotHost::CopyPartyBotItemUseDispatchCorrelation(dispatchId, dispatch)) return;
        if (!IsCurrentItemUseBinding(player,dispatch)) return;
        if (PartyBotAI* bot=dynamic_cast<PartyBotAI*>(player->AI())) bot->OnItemUseSlotSkipped(dispatch.itemUseId,slotIndex);
    }
    void OnPlayerItemUseDispatchFinished(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId dispatchId) override
    {
        Player* const player = FindItemUseObserverActor(actorGuid);
        if (!player || !dispatchId) return;
        PartyBotHost::ItemUseDispatchCorrelation dispatch;
        if (!PartyBotHost::TakePartyBotItemUseDispatchCorrelation(dispatchId, dispatch)) return;
        if (!IsCurrentItemUseBinding(player,dispatch)) return;
        if (PartyBotAI* bot=dynamic_cast<PartyBotAI*>(player->AI())) bot->OnItemUseDispatchComplete(dispatch.itemUseId);
    }
    void OnPlayerItemUseChildFinished(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId identity,
        std::uint32_t spellId, bool success, bool interrupted) override
    {
        Player* const player = FindItemUseObserverActor(actorGuid);
        if (!player || !identity) return;
        PartyBotHost::ItemUseChildCorrelation child;
        if (!PartyBotHost::TakePartyBotItemUseChildCorrelation(identity, child)) return;
        if (!IsCurrentItemUseBinding(player,child)) return;
        if (PartyBotAI* bot=dynamic_cast<PartyBotAI*>(player->AI()))
            bot->OnItemUseChildFinished(child.itemUseId,child.childId,spellId?spellId:child.spellId,success,interrupted);
    }
    void OnPlayerItemUseMutation(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId identity,
        PlayerItemUseMutationObservation const& event) override
    {
        Player* const player = FindItemUseObserverActor(actorGuid);
        if (!player || !identity) return;
        PartyBotHost::ItemUseChildCorrelation child;
        if (!PartyBotHost::CopyPartyBotItemUseChildCorrelation(identity, child)) return;
        if (!IsCurrentItemUseBinding(player,child)) return;
        if (PartyBotAI* bot=dynamic_cast<PartyBotAI*>(player->AI()))
            bot->OnItemUseMutation(child.itemUseId,child.childId,event.itemGuid,event.itemEntry,
                static_cast<std::uint8_t>(event.kind),static_cast<std::uint8_t>(event.phase),event.slotIndex,
                event.beforeCount,event.afterCount,event.beforeCharges,event.afterCharges,event.itemExistsAfter);
    }
private:
    template<class Correlation>
    static bool IsCurrentItemUseBinding(Player* player, Correlation const& value)
    {
        if (!player || player->GetObjectGuid().GetRawValue()!=value.actorGuid) return false;
        Map* map=player->GetMap();
        return map && player->GetMapBindingGeneration()==value.mapBindingGeneration &&
            map->GetId()==value.mapId && map->GetInstanceId()==value.instanceId &&
            map->GetLifetimeGeneration()==value.mapLifetimeGeneration;
    }
};

PartyBotItemUseObserver s_partyBotItemUseObserver;
}

bool RegisterPartyBotItemUseObserver()
{
    return RegisterMapRuntimeObserver(&s_partyBotItemUseObserver);
}

void UnregisterPartyBotItemUseObserver()
{
    UnregisterMapRuntimeObserver(&s_partyBotItemUseObserver);
}
