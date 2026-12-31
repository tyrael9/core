#include "Engine/DecisionTrace.h"

#include <type_traits>

static_assert(std::is_base_of<PartyBotEngine::ReservationTraceSink,
                              PartyBotEngine::DecisionTrace>::value,
              "DecisionTrace must retain the detached reservation trace interface");
static_assert(sizeof(PartyBotEngine::DecisionTrace) > sizeof(void*),
              "DecisionTrace must remain a complete public value type");
