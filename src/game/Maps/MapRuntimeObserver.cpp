#include "MapRuntimeObserver.h"
#include <array>
#include <atomic>
#include <limits>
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
void NotifyWorldMapUpdateStarting()
{
    NotifyObservers([](MapRuntimeObserver& o){ o.OnWorldMapUpdateStarting(); });
}
void NotifyWorldMapUpdateFinished()
{
    NotifyObservers([](MapRuntimeObserver& o){ o.OnWorldMapUpdateFinished(); });
}
void NotifyMapUpdateFinished(Map& map)
{
    NotifyObservers([&map](MapRuntimeObserver& o){ o.OnMapUpdateFinished(map); });
}
void NotifyMapDestroying(Map const& map)
{
    NotifyObservers([&map](MapRuntimeObserver& o){ o.OnMapDestroying(map); });
}
void NotifyPlayerRemovingFromMap(Map const& map, Player const& player)
{
    NotifyObservers([&map,&player](MapRuntimeObserver& o){ o.OnPlayerRemovingFromMap(map,player); });
}
void NotifyPointMovementFinished(Unit* mover, std::uint64_t requestIdentity,
                                 std::uint32_t pointId, bool naturalCompletion,
                                 float finalDistance)
{
    NotifyObservers([=](MapRuntimeObserver& o) {
        o.OnPointMovementFinished(mover, requestIdentity, pointId,
                                  naturalCompletion, finalDistance);
    });
}
void NotifyPlayerSpellPreparing(PlayerSpellPreparingObservation const& observation)
{
    NotifyObservers([&observation](MapRuntimeObserver& o) {
        o.OnPlayerSpellPreparing(observation);
    });
}
void NotifyPlayerSpellPreparingLegacySimulator(Player& player, Spell& spell)
{
    NotifyObservers([&player,&spell](MapRuntimeObserver& o) {
        o.OnPlayerSpellPreparingLegacySimulator(player, spell);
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
