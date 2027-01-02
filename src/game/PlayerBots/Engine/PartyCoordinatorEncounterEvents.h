#ifndef MANGOS_PARTYBOT_COORDINATOR_ENCOUNTER_EVENTS_H
#define MANGOS_PARTYBOT_COORDINATOR_ENCOUNTER_EVENTS_H

#include "DecisionTypes.h"

namespace PartyBotEngine
{
enum class EncounterTransitionKind : std::uint8_t { None, Started, Ended };

struct PartyMemberStateChange
{
    Guid memberGuid = 0;
    std::uint32_t healthBefore = 0, healthAfter = 0;
    std::uint32_t maxHealthBefore = 0, maxHealthAfter = 0;
    bool wasAlive = false, isAlive = false;
};

struct EncounterHeartbeat
{
    std::uint64_t encounterId = 0;
    std::uint32_t sequence = 0;
    std::uint32_t groupId = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint32_t elapsedMs = 0;
};

enum class EncounterTraceEventClass : std::uint8_t
{
    Detail,
    Important,
    ActionTerminal,
    Terminal
};

enum class EncounterTraceAdmission : std::uint8_t
{
    Accepted,
    Suppressed,
    EmitLimitMarker
};

struct EncounterTransition {
    EncounterTransitionKind kind = EncounterTransitionKind::None;
    std::uint64_t encounterId = 0;
    std::uint32_t sequence = 0;
    std::uint32_t groupId = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint32_t elapsedMs = 0;
    char const* reason = "none";
};
}
#endif
