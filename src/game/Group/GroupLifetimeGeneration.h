#ifndef MANGOSSERVER_GROUP_LIFETIME_GENERATION_H
#define MANGOSSERVER_GROUP_LIFETIME_GENERATION_H

#include <atomic>
#include <cstdint>
#include <limits>

namespace MaNGOS
{
// Allocates nonzero tokens for generic Group object lifetimes. Zero is reserved
// as an invalid identity; after uint64 exhaustion, allocation fails closed and
// never wraps to a previously issued generation.
class GroupLifetimeGenerationCounter
{
public:
    using Value = std::uint64_t;

    // lastIssued is injectable to make the exhaustion boundary testable.
    explicit GroupLifetimeGenerationCounter(Value lastIssued = 0) noexcept
        : m_lastIssued(lastIssued)
    {
    }

    Value Next() noexcept
    {
        Value current = m_lastIssued.load(std::memory_order_relaxed);
        while (current != std::numeric_limits<Value>::max())
        {
            Value const next = current + 1;
            if (m_lastIssued.compare_exchange_weak(
                    current, next, std::memory_order_relaxed))
                return next;
        }

        return 0;
    }

private:
    std::atomic<Value> m_lastIssued;
};
} // namespace MaNGOS

#endif // MANGOSSERVER_GROUP_LIFETIME_GENERATION_H
