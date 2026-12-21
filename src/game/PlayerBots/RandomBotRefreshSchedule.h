#ifndef MANGOS_PLAYER_BOT_RANDOM_REFRESH_SCHEDULE_H
#define MANGOS_PLAYER_BOT_RANDOM_REFRESH_SCHEDULE_H

#include <cstdint>

namespace MaNGOS
{
// Zero disables periodic random-Bot balancing. The default configuration
// supplies a positive interval; nonpositive operator values must never become
// an unsigned divisor.
inline std::uint32_t NormalizeRandomBotRefreshInterval(std::int32_t configuredMs) noexcept
{
    return configuredMs > 0 ? static_cast<std::uint32_t>(configuredMs) : 0u;
}

// Unsigned subtraction deliberately preserves elapsed-time wrap semantics.
inline std::uint32_t CountDueRandomBotRefreshes(
    std::uint32_t elapsedMs, std::uint32_t lastRefreshMs,
    std::uint32_t refreshIntervalMs) noexcept
{
    if (!refreshIntervalMs)
        return 0u;

    return (elapsedMs - lastRefreshMs) / refreshIntervalMs;
}
} // namespace MaNGOS

#endif // MANGOS_PLAYER_BOT_RANDOM_REFRESH_SCHEDULE_H
