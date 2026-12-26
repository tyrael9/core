#ifndef MANGOS_PARTYBOT_CORE_SPELL_TERMINAL_LISTENER_H
#define MANGOS_PARTYBOT_CORE_SPELL_TERMINAL_LISTENER_H
#include <cstdint>
namespace PartyBotEngine {
enum class CoreSpellTerminalStatus : std::uint8_t { Succeeded, Failed, Interrupted };

// Detached owner/assignment identity captured by the owning-Map Host before
// the Core terminal is forwarded. The Engine resolves and mutates Authority.
struct GroupRaidAssignmentTerminalReceipt {
    std::uint32_t groupId = 0;
    std::uint64_t groupGeneration = 0;
    std::uint64_t membershipGeneration = 0;
    std::uint64_t assignmentId = 0;
    std::uint64_t assignmentGeneration = 0;
    std::uint64_t ownerGuid = 0;
    std::uint64_t ownerBindingGeneration = 0;

    bool IsValid() const {
        return groupId && groupGeneration && membershipGeneration &&
            assignmentId && assignmentGeneration && ownerGuid &&
            ownerBindingGeneration;
    }
};
// Final Core Spell::finish outcome; separate from synchronous Action::Execute.
struct CoreSpellTerminalEvent {
    std::uint64_t actionId = 0;
    std::uint64_t encounterId = 0;
    std::uint64_t targetGuid = 0;
    std::uint32_t spellId = 0;
    std::uint32_t occurredAtMs = 0;
    CoreSpellTerminalStatus status = CoreSpellTerminalStatus::Failed;
    // Captured from the exact target row before Spell::finish tears it down.
    bool hasTargetMissCondition = false;
    std::uint8_t targetMissCondition = 0;
    GroupRaidAssignmentTerminalReceipt groupRaidAssignment;
};
class CoreSpellTerminalListener {
public:
    virtual ~CoreSpellTerminalListener() {}
    virtual void OnCoreSpellTerminal(CoreSpellTerminalEvent const& event) = 0;
};
}
#endif
