#ifndef MANGOS_PARTYBOT_VALUE_H
#define MANGOS_PARTYBOT_VALUE_H

namespace PartyBotEngine {
struct DecisionContext;

template <class T>
class Value {
public:
    virtual ~Value() {}
    virtual T Get(DecisionContext const& context) const = 0;
};
} // namespace PartyBotEngine

#endif
