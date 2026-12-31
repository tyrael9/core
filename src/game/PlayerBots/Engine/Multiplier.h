#ifndef MANGOS_PARTYBOT_MULTIPLIER_H
#define MANGOS_PARTYBOT_MULTIPLIER_H

#include "DecisionTypes.h"
#include <string>

namespace PartyBotEngine {
struct DecisionContext;

class Multiplier {
public:
    virtual ~Multiplier() {}
    virtual std::string const& GetName() const = 0;
    virtual float GetValue(DecisionContext const&, ActionCandidate const&) const = 0;
};
}
#endif
