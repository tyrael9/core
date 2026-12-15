#ifndef MANGOS_MAP_RUNTIME_OBSERVER_H
#define MANGOS_MAP_RUNTIME_OBSERVER_H
#include <cstdint>
class Map;
class Player;
// Generic runtime notifications only. World callbacks run on the World
// thread; Map callbacks run on the owning Map thread. References are borrowed
// during the callback and may not be retained or used across threads.
// Register during initialization; unregister only after Map workers join.
class MapRuntimeObserver
{
public:
    virtual ~MapRuntimeObserver() = default;
    virtual void OnWorldMapUpdateStarting() {}
    virtual void OnWorldMapUpdateFinished() {}
    virtual void OnMapUpdateFinished(Map&) {}
    virtual void OnMapDestroying(Map const&) {}
    virtual void OnPlayerRemovingFromMap(Map const&, Player const&) {}
};
bool RegisterMapRuntimeObserver(MapRuntimeObserver* observer);
bool UnregisterMapRuntimeObserver(MapRuntimeObserver* observer);
void NotifyWorldMapUpdateStarting();
void NotifyWorldMapUpdateFinished();
void NotifyMapUpdateFinished(Map& map);
void NotifyMapDestroying(Map const& map);
void NotifyPlayerRemovingFromMap(Map const& map, Player const& player);
std::uint64_t NextCoreRuntimeIdentityGeneration();
#endif
