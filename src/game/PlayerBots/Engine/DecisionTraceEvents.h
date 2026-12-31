#ifndef MANGOS_PARTYBOT_DECISION_TRACE_EVENTS_H
#define MANGOS_PARTYBOT_DECISION_TRACE_EVENTS_H

#include "DecisionTypes.h"

#include <string>

namespace PartyBotEngine
{
struct DecisionContext;

enum class ReservationTraceStage : std::uint8_t {
    BudgetVeto,
    Attempt,
    Result,
    Release
};

enum class EngineActionTraceStage : std::uint8_t {
    Attempt,
    Result
};

struct EngineActionTraceEvent {
    EngineActionTraceStage stage = EngineActionTraceStage::Attempt;
    ActionId actionId = 0;
    std::uint64_t encounterId = 0;
    std::string actionName = "none";
    Guid targetGuid = 0;
    std::uint32_t spellId = 0;
    ActionChannel channel = ActionChannel::GlobalCooldown;
    float priority = 0.0f;
    ActionResult result = ActionResult::NotAttempted;
    bool attempted = false;
    std::string reason = "none";
};

struct ReservationTraceEvent {
    ReservationTraceStage stage = ReservationTraceStage::Attempt;
    ThreatActionId actionId = 0;
    Guid ownerGuid = 0;
    Guid threatOwnerGuid = 0;
    Guid hostileGuid = 0;
    float threatPoints = 0.0f;
    float rawHeadroom = 0.0f;
    float alreadyReserved = 0.0f;
    std::uint32_t expiresAtMs = 0;
    std::uint32_t reservationRows = 0;
    bool accepted = false;
    char const* reason = "none";
};

// Optional observer. Strategy/Shadow leaves this null. The host receives only
// a detached action event and may bind its ActionId to a Core Spell lifecycle.
class EngineActionObserver {
public:
    virtual ~EngineActionObserver() {}
    virtual void OnEngineActionEvent(EngineActionTraceEvent const& event) = 0;
};

class ReservationTraceSink {
public:
    virtual ~ReservationTraceSink() {}
    virtual void RecordReservationEvent(DecisionContext const& context,
                                        ReservationTraceEvent const& event) = 0;
    // Reports the Engine adapter call boundary and its synchronous Action::Execute
    // result. The observer must not interpret this as proof of a final Core effect.
    virtual void RecordEngineActionEvent(DecisionContext const&,
                                         EngineActionTraceEvent const&) {}
};
} // namespace PartyBotEngine

#endif
