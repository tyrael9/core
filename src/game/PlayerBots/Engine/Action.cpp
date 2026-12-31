#include "Action.h"
#include "DecisionContext.h"

namespace PartyBotEngine
{
ThreatImpactEstimate Action::EstimateThreatImpact(
    DecisionContext const& context, ActionCandidate const&) const
{
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = context.snapshot.epoch;
    estimate.reason = "action_threat_impact_not_implemented";
    return estimate;
}
} // namespace PartyBotEngine
