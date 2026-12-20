#ifndef MANGOS_PARTYBOT_CORE_ACTION_RESOLVER_H
#define MANGOS_PARTYBOT_CORE_ACTION_RESOLVER_H

#include "PlayerBots/Engine/DecisionTypes.h"

class Map;
class Player;
class Unit;

namespace PartyBotEngine
{
struct DecisionContext;

enum class CoreActionResolveStatus : std::uint8_t
{
    Resolved,
    MissingActor,
    ActorSnapshotMismatch,
    ActorOutOfWorld,
    MissingMap,
    SnapshotMapMismatch,
    SnapshotInstanceMismatch,
    EncounterScopeMismatch,
    TargetNotFound,
    TargetOutOfWorld,
    TargetMapMismatch,
    TargetInstanceMismatch
};

// Borrowed Core objects are scoped to one synchronous call on the owning Map
// thread. The Engine must not retain this view or any contained pointer.
struct CoreActionResolution
{
    CoreActionResolveStatus status = CoreActionResolveStatus::MissingActor;
    Player* actor = nullptr;
    Unit* target = nullptr;
    Map* map = nullptr;
    char const* reason = "core_action_actor_missing";
    bool IsResolved() const { return status == CoreActionResolveStatus::Resolved; }
};

class CoreActionResolver
{
public:
    virtual ~CoreActionResolver() = default;
    virtual CoreActionResolution ResolveUnitContext(
        DecisionContext const& context, Guid targetGuid) const = 0;
};
}

#endif
