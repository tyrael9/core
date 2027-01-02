#ifndef MANGOS_PARTYBOT_STOP_FOLLOWING_UNSAFE_TRIGGER_H
#define MANGOS_PARTYBOT_STOP_FOLLOWING_UNSAFE_TRIGGER_H
#include "DecisionContext.h"
#include "Trigger.h"
#include "BotBehaviorState.h"
namespace PartyBotEngine
{
// Stop native Follow on combat entry. If the current target left the party and
// no usable leader can be followed, allow a short grace interval before cleanup.
class StopFollowingUnsafeTrigger final : public Trigger
{
public:
    std::string const& GetName() const override { return m_name; }
    std::uint32_t GetCheckIntervalMs() const override { return 0; }
    bool IsActive(DecisionContext const& context) const override
    {
        if (!context.bot.online || !context.bot.alive || !context.bot.followTargetGuid)
            return false;
        if (context.botBehaviorState == BotBehaviorState::Combat)
            return true;
        if (context.botBehaviorState != BotBehaviorState::FollowingUnavailableTarget ||
            context.botBehaviorStateElapsedMs < InvalidFollowTargetTimeoutMs)
            return false;
        PartyMemberSnapshot const* leader =
            context.snapshot.FindMember(context.snapshot.groupLeaderGuid);
        bool const leaderAvailable = leader && leader->online && leader->alive &&
            leader->mapId == context.snapshot.mapId &&
            leader->instanceId == context.snapshot.instanceId;
        return !leaderAvailable;
    }
    void CollectCandidates(DecisionContext const& context,
                           std::vector<ActionCandidate>& candidates) const override
    {
        if (!IsActive(context)) return;
        ActionCandidate candidate;
        candidate.actionName = "core_stop_following";
        candidate.basePriority = context.botBehaviorState == BotBehaviorState::Combat
            ? 100.0f : 80.0f;
        candidate.channel = ActionChannel::Movement;
        candidates.push_back(candidate);
    }
private:
    std::string m_name = "stop_following_unsafe";
};
}
#endif
