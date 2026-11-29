#ifndef MANGOS_PARTYBOT_CORE_COMBAT_SIMULATOR_H
#define MANGOS_PARTYBOT_CORE_COMBAT_SIMULATOR_H

#include <cstdint>

namespace PartyBotEngine
{
bool RunCoreMapLifecycleSmokeTest(std::uint32_t mapId);
bool RunAuraScriptProcSimulatorSmokeTest(std::uint32_t mapId);
bool RunSpellScriptSimulatorSmokeTest(std::uint32_t mapId);
bool RunFlashOfLightScriptEffectSimulatorSmokeTest(std::uint32_t mapId);
}

#endif
