#ifndef MANGOS_RUNTIME_STRONG_IDENTITY_H
#define MANGOS_RUNTIME_STRONG_IDENTITY_H
#include <cstdint>
namespace RuntimeIdentity
{
template <typename Tag>
class StrongIdentity
{
public:
    using ValueType = std::uint64_t;
    constexpr StrongIdentity() noexcept : m_value(0) {}
    explicit constexpr StrongIdentity(ValueType value) noexcept : m_value(value) {}
    constexpr ValueType Value() const noexcept { return m_value; }
    explicit constexpr operator bool() const noexcept { return m_value != 0; }
    friend constexpr bool operator==(StrongIdentity lhs, StrongIdentity rhs) noexcept { return lhs.m_value == rhs.m_value; }
    friend constexpr bool operator!=(StrongIdentity lhs, StrongIdentity rhs) noexcept { return !(lhs == rhs); }
    friend constexpr bool operator<(StrongIdentity lhs, StrongIdentity rhs) noexcept { return lhs.m_value < rhs.m_value; }
private:
    ValueType m_value;
};
} // namespace RuntimeIdentity
#endif
