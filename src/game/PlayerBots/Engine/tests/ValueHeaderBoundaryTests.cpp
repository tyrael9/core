#include "Value.h"

namespace PartyBotEngine {
class BoundaryValue final : public Value<int> {
public:
    int Get(DecisionContext const&) const override { return 42; }
};
}

int main() {
    PartyBotEngine::BoundaryValue value;
    (void)value;
    return 0;
}
