#include "PartyCoordinatorCommandAccess.h"

static_assert(sizeof(PartyBotEngine::PartyCoordinatorCommandAccess) >=
              sizeof(PartyBotEngine::PartyCoordinatorShardIdentity),
              "the opaque Coordinator command adapter must remain a complete value type");
