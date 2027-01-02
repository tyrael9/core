#ifndef MANGOS_PARTYBOT_SPELL_SNAPSHOT_TYPES_H
#define MANGOS_PARTYBOT_SPELL_SNAPSHOT_TYPES_H

#include <cstdint>

namespace PartyBotEngine
{
// Numeric projections of Core's CurrentSpellTypes. These are wire/value
// identifiers copied into PartyMemberSnapshot, not Core enum dependencies.
// tools/partybot-core-boundary/check-source.sh checks them against SpellCaster.h.
enum class SpellSnapshotSlot : std::uint8_t
{
    Generic = 1,
    Channeled = 3
};

// Numeric projections of Core's SpellState. Keep Engine policy independent of
// Spell.h; source ratchets verify the values remain aligned with Vanilla Core.
enum class SpellSnapshotState : std::uint32_t
{
    Preparing = 1,
    Casting = 2,
    Delayed = 5
};

inline bool IsSupportedSpellSnapshotSlot(std::uint8_t value)
{
    return value == static_cast<std::uint8_t>(SpellSnapshotSlot::Generic) ||
        value == static_cast<std::uint8_t>(SpellSnapshotSlot::Channeled);
}

inline bool IsCancellableSpellSnapshotState(std::uint32_t value)
{
    return value == static_cast<std::uint32_t>(SpellSnapshotState::Preparing) ||
        value == static_cast<std::uint32_t>(SpellSnapshotState::Casting) ||
        value == static_cast<std::uint32_t>(SpellSnapshotState::Delayed);
}
} // namespace PartyBotEngine

#endif
