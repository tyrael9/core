#include "DpsAssistTrigger.h"
#include "TankThreatTrigger.h"

#include <type_traits>

static_assert(std::is_base_of<PartyBotEngine::Trigger,
                              PartyBotEngine::DpsAssistTrigger>::value,
              "DPS assist must remain a Trigger policy");
static_assert(std::is_base_of<PartyBotEngine::Trigger,
                              PartyBotEngine::TankThreatTrigger>::value,
              "Tank threat must remain a Trigger policy");
