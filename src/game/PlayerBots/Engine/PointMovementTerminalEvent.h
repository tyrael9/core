#ifndef MANGOS_PARTYBOT_POINT_MOVEMENT_TERMINAL_EVENT_H
#define MANGOS_PARTYBOT_POINT_MOVEMENT_TERMINAL_EVENT_H

#include "DecisionTypes.h"
#include <cstdint>

namespace PartyBotEngine
{
enum class PointMovementTerminalStatus : std::uint8_t
{
    Reached,
    Interrupted,
    Failed
};

struct PointMovementTerminalEvent
{
    ActionId actionId = 0;
    std::uint64_t encounterId = 0;
    Guid moverGuid = 0;
    std::uint32_t pointId = 0;
    PointMovementTerminalStatus status = PointMovementTerminalStatus::Failed;
    std::uint32_t occurredAtMs = 0;
    float finalDistance = 0.0f;
};
} // namespace PartyBotEngine

#endif
