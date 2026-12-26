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

        virtual void OnWorldConfigLoaded() = 0;
        virtual void OnWorldDataLoaded() = 0;
        virtual void OnWorldUpdate(std::uint32_t diff) = 0;
        virtual void OnWorldShutdown() = 0;
};

#endif
