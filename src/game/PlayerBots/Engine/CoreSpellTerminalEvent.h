#ifndef MANGOS_PARTYBOT_CORE_SPELL_TERMINAL_EVENT_H
#define MANGOS_PARTYBOT_CORE_SPELL_TERMINAL_EVENT_H

#include <cstdint>

namespace PartyBotEngine
{
enum class CoreSpellTerminalStatus : std::uint8_t
{
    Succeeded,
    Failed,
    Interrupted
};

struct GroupRaidAssignmentTerminalReceipt
{
    std::uint32_t groupId = 0;
    std::uint64_t groupGeneration = 0;
    std::uint64_t membershipGeneration = 0;
    std::uint64_t assignmentId = 0;
    std::uint64_t assignmentGeneration = 0;
    std::uint64_t ownerGuid = 0;
    std::uint64_t ownerBindingGeneration = 0;

    bool IsValid() const
    {
        return groupId && groupGeneration && membershipGeneration &&
            assignmentId && assignmentGeneration && ownerGuid &&
            ownerBindingGeneration;
    }
};

// Final Core Spell::finish outcome; separate from synchronous Action::Execute.
struct CoreSpellTerminalEvent
{
    std::uint64_t actionId = 0;
    std::uint64_t encounterId = 0;
    std::uint64_t targetGuid = 0;
    std::uint32_t spellId = 0;
    std::uint32_t occurredAtMs = 0;
    CoreSpellTerminalStatus status = CoreSpellTerminalStatus::Failed;
    bool hasTargetMissCondition = false;
    std::uint8_t targetMissCondition = 0;
    GroupRaidAssignmentTerminalReceipt groupRaidAssignment;
};
} // namespace PartyBotEngine

#endif
