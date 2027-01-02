#include "DecisionContext.h"

#include <type_traits>

namespace PartyBotEngine {
using CaptureDecisionContextEncounterViewSignature =
    PartyCoordinatorEncounterView (*)(PartyCoordinator const&, std::uint32_t);
using MakeLegacyDecisionContextShardIdentitySignature =
    PartyCoordinatorShardIdentity (*)(PartyCoordinator const&, PartySnapshot const&);

static_assert(std::is_same<
                  decltype(&CaptureDecisionContextEncounterView),
                  CaptureDecisionContextEncounterViewSignature>::value,
              "DecisionContext must expose the detached encounter capture helper");
static_assert(std::is_same<
                  decltype(&MakeLegacyDecisionContextShardIdentity),
                  MakeLegacyDecisionContextShardIdentitySignature>::value,
              "DecisionContext must expose the legacy shard identity helper");
static_assert(sizeof(DecisionContext) > sizeof(void*),
              "DecisionContext must remain a complete public context value");
} // namespace PartyBotEngine
