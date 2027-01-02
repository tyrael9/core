#ifndef MANGOS_WORLD_LIFECYCLE_SERVICE_H
#define MANGOS_WORLD_LIFECYCLE_SERVICE_H

#include <cstdint>

// Optional, non-owning host callbacks at stable World lifecycle boundaries.
// The callbacks are synchronous on their invoking thread. Configuration is a
// notification only: hosts read and own their settings without a World handle.
// OnWorldUpdate runs on the World thread; shutdown runs after map workers stop
// and before KickAll.
class WorldLifecycleService
{
    public:
        virtual ~WorldLifecycleService() = default;

        // Hosts may subscribe to only the lifecycle boundaries they need.
        // Unoverridden notifications are intentionally no-ops.
        virtual void OnWorldConfigLoaded() {}
        virtual void OnWorldDataLoaded() {}
        virtual void OnWorldUpdate(std::uint32_t) {}
        // MapManager invokes these on the World thread around Map worker fan-out.
        virtual void OnWorldMapUpdateStarting() {}
        virtual void OnWorldMapUpdateFinished() {}
        virtual void OnWorldShutdown() {}
};

#endif
