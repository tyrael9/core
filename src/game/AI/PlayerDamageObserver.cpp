#include "PlayerDamageObserver.h"
#include <array>
#include <atomic>

namespace
{
constexpr std::size_t MaxPlayerDamageObservers = 8;
std::array<std::atomic<PlayerDamageObserver*>, MaxPlayerDamageObservers> s_observers = {{
    ATOMIC_VAR_INIT(nullptr), ATOMIC_VAR_INIT(nullptr),
    ATOMIC_VAR_INIT(nullptr), ATOMIC_VAR_INIT(nullptr),
    ATOMIC_VAR_INIT(nullptr), ATOMIC_VAR_INIT(nullptr),
    ATOMIC_VAR_INIT(nullptr), ATOMIC_VAR_INIT(nullptr)
}};
}

bool RegisterPlayerDamageObserver(PlayerDamageObserver* observer)
{
    if (!observer)
        return false;
    for (auto& slot : s_observers)
        if (slot.load(std::memory_order_acquire) == observer)
            return true;

    for (auto& slot : s_observers)
    {
        PlayerDamageObserver* expected = nullptr;
        if (slot.compare_exchange_strong(expected, observer,
                std::memory_order_release, std::memory_order_relaxed))
            return true;
    }
    return false;
}

bool UnregisterPlayerDamageObserver(PlayerDamageObserver* observer)
{
    if (!observer)
        return false;
    for (auto& slot : s_observers)
    {
        PlayerDamageObserver* current = slot.load(std::memory_order_acquire);
        if (current == observer)
            return slot.compare_exchange_strong(
                current, nullptr, std::memory_order_release,
                std::memory_order_relaxed);
    }
    return false;
}

void NotifyPlayerDamageObservers(PlayerDamageObservation const& event)
{
    for (auto& slot : s_observers)
    {
        if (PlayerDamageObserver* observer = slot.load(std::memory_order_acquire))
        {
            try
            {
                observer->OnPlayerDamageObserved(event);
            }
            catch (...)
            {
                // Optional telemetry must not change authoritative Core behavior.
            }
        }
    }
}
