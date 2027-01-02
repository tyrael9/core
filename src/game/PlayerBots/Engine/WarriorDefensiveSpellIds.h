#ifndef MANGOS_PARTYBOT_WARRIOR_DEFENSIVE_SPELL_IDS_H
#define MANGOS_PARTYBOT_WARRIOR_DEFENSIVE_SPELL_IDS_H

#include <cstdint>

namespace PartyBotEngine
{
constexpr std::uint32_t WarriorLastStandSpellId = 12975u;
// Vanilla 1.12.1 DBC spell 12975 is a Dummy. Core Spell::EffectDummy
// implements it by triggering this caster-self health-increase aura.
constexpr std::uint32_t WarriorLastStandHealthAuraSpellId = 12976u;
// Vanilla 1.12.1 Warrior Shield Block spell and Aura use the same spell ID.
constexpr std::uint32_t WarriorShieldBlockSpellId = 2565u;
// Vanilla 1.12.1 Warrior Shield Wall self-Aura spell.
constexpr std::uint32_t WarriorShieldWallSpellId = 871u;
} // namespace PartyBotEngine

#endif
