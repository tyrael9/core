#include "Trigger.h"
#include "Multiplier.h"
#include "Strategy.h"

#include <cassert>
#include <memory>
#include <string>

namespace PartyBotEngine {
namespace {
class BoundaryTrigger final : public Trigger {
public:
    std::string const& GetName() const override {
        static std::string const name("boundary_trigger");
        return name;
    }

    bool IsActive(DecisionContext const&) const override { return true; }

    void CollectCandidates(DecisionContext const&,
                           std::vector<ActionCandidate>&) const override {}
};

class BoundaryMultiplier final : public Multiplier {
public:
    std::string const& GetName() const override {
        static std::string const name("boundary_multiplier");
        return name;
    }

    float GetValue(DecisionContext const&, ActionCandidate const&) const override {
        return 1.0f;
    }
};
}
}

int main() {
    using namespace PartyBotEngine;
    std::shared_ptr<Trigger> trigger(new BoundaryTrigger());
    Strategy strategy("header-boundary");
    strategy.AddTrigger(trigger);

    assert(strategy.GetName() == "header-boundary");
    assert(strategy.GetTriggers().size() == 1);
    assert(strategy.GetTriggers().front() == trigger);

    BoundaryMultiplier multiplier;
    assert(multiplier.GetName() == "boundary_multiplier");
    return 0;
}
