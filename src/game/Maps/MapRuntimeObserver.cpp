#include "MapRuntimeObserver.h"
#include <array>
#include <atomic>
#include <limits>
#include "Map.h"
#include "Objects/Player.h"
namespace
{
constexpr std::size_t MaxMapRuntimeObservers = 8;
std::array<std::atomic<MapRuntimeObserver*>, MaxMapRuntimeObservers> s_observers = {{
    ATOMIC_VAR_INIT(nullptr), ATOMIC_VAR_INIT(nullptr),
    ATOMIC_VAR_INIT(nullptr), ATOMIC_VAR_INIT(nullptr),
    ATOMIC_VAR_INIT(nullptr), ATOMIC_VAR_INIT(nullptr),
    ATOMIC_VAR_INIT(nullptr), ATOMIC_VAR_INIT(nullptr)
}};
std::atomic<std::uint64_t> s_nextCoreRuntimeIdentityGeneration(0);
bool HasObservers()
{
    for (auto& slot : s_observers)
        if (slot.load(std::memory_order_acquire))
            return true;
    return false;
}
template<class Callback>
void NotifyObservers(Callback callback)
{
    for (auto& slot : s_observers)
        if (MapRuntimeObserver* observer = slot.load(std::memory_order_acquire))
            try { callback(*observer); } catch (...) { /* passive observer */ }
}
}
bool RegisterMapRuntimeObserver(MapRuntimeObserver* observer)
{
    if (!observer) return false;
    for (auto& slot : s_observers)
        if (slot.load(std::memory_order_acquire) == observer) return true;
    for (auto& slot : s_observers)
    {
        MapRuntimeObserver* expected = nullptr;
        if (slot.compare_exchange_strong(expected, observer,
                std::memory_order_release, std::memory_order_relaxed)) return true;
    }
    return false;
}
bool UnregisterMapRuntimeObserver(MapRuntimeObserver* observer)
{
    if (!observer) return false;
    for (auto& slot : s_observers)
    {
        MapRuntimeObserver* expected = observer;
        if (slot.compare_exchange_strong(expected, nullptr,
                std::memory_order_release, std::memory_order_relaxed)) return true;
    }
    return false;
}
void NotifyMapUpdateFinished(Map& map)
{
    // Preserve the optional-observer no-op: do not copy a per-Map player
    // frame when no runtime observer is registered.
    if (!HasObservers())
        return;

    // Build the detached frame inside this passive boundary. Allocation or
    // observer failures must never escape into authoritative Map::Update.
    try
    {
        MapUpdateFinishedObservation observation;
        observation.mapId = map.GetId();
        observation.instanceId = map.GetInstanceId();
        observation.mapLifetimeGeneration = map.GetLifetimeGeneration();
        for (auto itr = map.GetPlayers().begin();
             itr != map.GetPlayers().end(); ++itr)
        {
            Player* const player = itr->getSource();
            if (!player || !player->IsInWorld() || player->GetMap() != &map)
                continue;
            observation.playerGuids.push_back(
                player->GetObjectGuid().GetRawValue());
        }
        NotifyObservers([&observation](MapRuntimeObserver& o) {
            o.OnMapUpdateFinished(observation);
        });
    }
    catch (...)
    {
        // Passive snapshot capture is best-effort and cannot change Map update.
    }
}
void NotifyMapDestroying(MapDestroyingObservation const& observation)
{
    NotifyObservers([&observation](MapRuntimeObserver& o) {
        o.OnMapDestroying(observation);
    });
}
void NotifyPlayerRemovingFromMap(PlayerRemovingFromMapObservation const& observation)
{
    NotifyObservers([&observation](MapRuntimeObserver& o) {
        o.OnPlayerRemovingFromMap(observation);
    });
}
void NotifyPointMovementFinished(PointMovementFinishedObservation const& observation)
{
    NotifyObservers([&observation](MapRuntimeObserver& o) {
        o.OnPointMovementFinished(observation);
    });
}
void NotifyPlayerSpellPreparing(PlayerSpellPreparingObservation const& observation)
{
    NotifyObservers([&observation](MapRuntimeObserver& o) {
        o.OnPlayerSpellPreparing(observation);
    });
}
void NotifyPlayerSpellFinished(PlayerSpellTerminalObservation const& observation)
{
    NotifyObservers([&observation](MapRuntimeObserver& o) {
        o.OnPlayerSpellFinished(observation);
    });
}
void NotifyPlayerItemUseStarted(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId d, std::uint64_t itemGuid,
    std::uint32_t itemEntry, std::uint32_t count, std::uint8_t bag,
    std::uint8_t slot, std::uint8_t requestedSlot)
{
    NotifyObservers([=](MapRuntimeObserver& o) { o.OnPlayerItemUseStarted(actorGuid,d,itemGuid,itemEntry,count,bag,slot,requestedSlot); });
}
void NotifyPlayerItemUseChildPreparing(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId d, CoreRuntime::SpellRuntimeId identity,
    std::uint8_t slot, std::uint32_t spellId, bool triggered)
{
    NotifyObservers([=](MapRuntimeObserver& o) { o.OnPlayerItemUseChildPreparing(actorGuid,d,identity,slot,spellId,triggered); });
}
void NotifyPlayerItemUseSlotSkipped(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId d, std::uint8_t slot)
{
    NotifyObservers([=](MapRuntimeObserver& o) { o.OnPlayerItemUseSlotSkipped(actorGuid,d,slot); });
}
void NotifyPlayerItemUseDispatchFinished(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId d)
{
    NotifyObservers([=](MapRuntimeObserver& o) { o.OnPlayerItemUseDispatchFinished(actorGuid,d); });
}
void NotifyPlayerItemUseChildFinished(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId identity,
    std::uint32_t spellId, bool success, bool interrupted)
{
    NotifyObservers([=](MapRuntimeObserver& o) { o.OnPlayerItemUseChildFinished(actorGuid,identity,spellId,success,interrupted); });
}
void NotifyPlayerItemUseMutation(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId identity,
    PlayerItemUseMutationObservation const& event)
{
    NotifyObservers([=](MapRuntimeObserver& o) { o.OnPlayerItemUseMutation(actorGuid,identity,event); });
}
std::uint64_t NextCoreRuntimeIdentityGeneration()
{
    std::uint64_t generation=s_nextCoreRuntimeIdentityGeneration.load(std::memory_order_relaxed);
    while(generation!=std::numeric_limits<std::uint64_t>::max())
        if(s_nextCoreRuntimeIdentityGeneration.compare_exchange_weak(
            generation,generation+1,std::memory_order_relaxed,std::memory_order_relaxed))
            return generation+1;
    return 0;
}
