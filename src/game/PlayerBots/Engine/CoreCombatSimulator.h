#ifndef MANGOS_PARTYBOT_CORE_COMBAT_SIMULATOR_H
#define MANGOS_PARTYBOT_CORE_COMBAT_SIMULATOR_H

#include <cstdint>

class Map;
class Player;

namespace PartyBotEngine
{
bool RunCoreMapLifecycleSmokeTest(std::uint32_t mapId);
bool RunLoginQueryHolderManagerRetirementSmokeTest();
bool RunAuraScriptProcSimulatorSmokeTest(std::uint32_t mapId);
bool RunSpellScriptSimulatorSmokeTest(std::uint32_t mapId);
bool RunFlashOfLightScriptEffectSimulatorSmokeTest(std::uint32_t mapId);
bool RunNaturalMeleeDamageSimulatorSmokeTest(std::uint32_t mapId);
bool RunNaturalSpellDirectDamageObservationSimulatorSmokeTest(
    Map& map, Player* target, std::uint32_t hostileFaction);
bool RunNaturalPeriodicDamageObservationSimulatorSmokeTest(
    Map& map, Player* target, std::uint32_t hostileFaction);
bool RunNaturalPeriodicDamageRefreshSimulatorSmokeTest(
    Map& map, Player* target, std::uint32_t hostileFaction);
bool RunNaturalPlayerAuraProcSimulatorSmokeTest(
    Map& map, Player* caster, std::uint32_t hostileFaction);
}

#endif
