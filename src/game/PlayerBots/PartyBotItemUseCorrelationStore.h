#ifndef MANGOS_PARTYBOT_ITEM_USE_CORRELATION_STORE_H
#define MANGOS_PARTYBOT_ITEM_USE_CORRELATION_STORE_H
#include "Engine/ItemUseAggregate.h"
#include "Runtime/CoreRuntimeIdentity.h"
#include <cstdint>
namespace PartyBotHost
{
struct ItemUseDispatchCorrelation
{
    std::uint64_t actorGuid = 0;
    PartyBotEngine::ItemUseId itemUseId{};
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint64_t mapLifetimeGeneration = 0;
    std::uint64_t mapBindingGeneration = 0;
};
struct ItemUseChildCorrelation
{
    std::uint64_t actorGuid = 0;
    PartyBotEngine::ItemUseId itemUseId{};
    PartyBotEngine::ItemUseChildId childId{};
    std::uint32_t spellId = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint64_t mapLifetimeGeneration = 0;
    std::uint64_t mapBindingGeneration = 0;
};
bool RecordPartyBotItemUseDispatchCorrelation(CoreRuntime::ItemUseDispatchId, ItemUseDispatchCorrelation const&);
bool CopyPartyBotItemUseDispatchCorrelation(CoreRuntime::ItemUseDispatchId, ItemUseDispatchCorrelation&);
bool TakePartyBotItemUseDispatchCorrelation(CoreRuntime::ItemUseDispatchId, ItemUseDispatchCorrelation&);
bool RecordPartyBotItemUseChildCorrelation(CoreRuntime::SpellRuntimeId, ItemUseChildCorrelation const&);
bool CopyPartyBotItemUseChildCorrelation(CoreRuntime::SpellRuntimeId, ItemUseChildCorrelation&);
bool TakePartyBotItemUseChildCorrelation(CoreRuntime::SpellRuntimeId, ItemUseChildCorrelation&);
void RetirePartyBotItemUseCorrelationsOnPlayerRemoval(std::uint64_t actorGuid, std::uint32_t mapId, std::uint32_t instanceId, std::uint64_t mapLifetimeGeneration);
void RetirePartyBotItemUseCorrelationsOnMapDestroying(std::uint32_t mapId, std::uint32_t instanceId, std::uint64_t mapLifetimeGeneration);
}
#endif
