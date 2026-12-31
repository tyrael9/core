#include "Action.h"

namespace PartyBotEngine
{
class HeaderBoundaryAction final : public Action
{
public:
    std::string const& GetName() const override
    {
        static std::string const name("action_header_boundary");
        return name;
    }

    bool IsPossible(DecisionContext const&, ActionCandidate const&,
                    std::string& reason) const override
    {
        reason.clear();
        return true;
    }

    bool IsUseful(DecisionContext const&, ActionCandidate const&,
                  std::string& reason) const override
    {
        reason.clear();
        return true;
    }

    ActionResult Execute(DecisionContext&, ActionCandidate const&) override
    {
        return ActionResult::Success;
    }
};
} // namespace PartyBotEngine

int main()
{
    PartyBotEngine::HeaderBoundaryAction action;
    return action.GetName() == "action_header_boundary" ? 0 : 1;
}
