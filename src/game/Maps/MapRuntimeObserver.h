#ifndef MANGOS_MAP_RUNTIME_OBSERVER_H
#define MANGOS_MAP_RUNTIME_OBSERVER_H
#include <cstdint>
#include <vector>
#include "Runtime/CoreRuntimeIdentity.h"
enum class PlayerItemUseMutationKind : std::uint8_t { SpellCharge = 0, StackCountChanged = 1, ItemDestroyed = 2, ReagentConsumed = 3 };
enum class PlayerItemUseMutationPhase : std::uint8_t { BeforeEffects = 0, AfterEffects = 2 };
struct PlayerSpellTargetResultObservation
{
    std::uint64_t targetGuid = 0;
    bool processed = false;
    bool deleted = false;
    std::uint8_t missCondition = 0;
    std::uint8_t reflectResult = 0;
    bool critical = false;
};

struct PlayerSpellPreparingObservation
{
    CoreRuntime::SpellRuntimeId spellRuntimeId{};
    std::uint64_t actorGuid = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint64_t mapLifetimeGeneration = 0;
    std::uint32_t spellId = 0;
    std::uint64_t targetGuid = 0;
};

struct PlayerSpellTerminalObservation
{
    CoreRuntime::SpellRuntimeId spellRuntimeId{};
    std::uint64_t actorGuid = 0;
    std::uint32_t spellId = 0;
    std::uint32_t castTimeMs = 0;
    std::uint32_t remainingCastTimeMs = 0;
    bool success = false;
    bool interrupted = false;
    std::vector<PlayerSpellTargetResultObservation> targetResults;
};

// Copied facts for a completed point movement. No Core object pointer crosses
// the passive observer boundary; the consumer resolves moverGuid on its owner thread.
struct PointMovementFinishedObservation
{
    std::uint64_t moverGuid = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint64_t mapLifetimeGeneration = 0;
    std::uint64_t requestIdentity = 0;
    std::uint32_t pointId = 0;
    bool naturalCompletion = false;
    float finalDistance = 0.0f;
};

// A completed Map update exports only the exact Map incarnation and the
// Player GUIDs present on that Map. Consumers may re-resolve each actor on the
// owning Map thread, but no Map/Player object is borrowed across this boundary.
struct MapUpdateFinishedObservation
{
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint64_t mapLifetimeGeneration = 0;
    std::vector<std::uint64_t> playerGuids;
};

// Map destruction and Player removal are passive lifecycle facts. These
// payloads deliberately carry identities/scalars instead of borrowing Core
// Map/Player objects into observer implementations.
struct MapDestroyingObservation
{
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint64_t mapLifetimeGeneration = 0;
};

enum class MapRuntimeObjectKind : std::uint8_t
{
    Creature = 0,
    GameObject = 1
};

// Object lifecycle notifications are detached scalar identities. They do not
// imply that a Map's streamed grids or full instance encounter roster is known.
enum class MapRuntimeObjectRemovalKind : std::uint8_t
{
    Permanent = 0,
    GridUnload = 1
};

struct MapObjectLifecycleObservation
{
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint64_t mapLifetimeGeneration = 0;
    std::uint64_t objectGuid = 0;
    std::uint32_t entry = 0;
    MapRuntimeObjectKind kind = MapRuntimeObjectKind::Creature;
    bool added = false;
    // RemoveFromWorld is also used while a streamed grid is unloaded. That is
    // a residency transition, not evidence that the encounter object despawned.
    MapRuntimeObjectRemovalKind removalKind = MapRuntimeObjectRemovalKind::Permanent;
};

struct PlayerRemovingFromMapObservation
{
    std::uint64_t actorGuid = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint64_t mapLifetimeGeneration = 0;
    std::uint64_t mapBindingGeneration = 0;
    std::uint32_t groupId = 0;
    // Root Spell identities still present in the Player's current-spell slots
    // when Map::Remove begins. This lets the Host retain only terminals that
    // can still arrive after a non-destructive detach/rebind.
    std::vector<CoreRuntime::SpellRuntimeId> currentSpellRuntimeIds;
};

struct PlayerItemUseMutationObservation
{
    std::uint64_t itemGuid = 0; std::uint32_t itemEntry = 0;
    PlayerItemUseMutationKind kind = PlayerItemUseMutationKind::SpellCharge;
    PlayerItemUseMutationPhase phase = PlayerItemUseMutationPhase::BeforeEffects;
    std::uint8_t slotIndex = 0xff;
    std::uint32_t beforeCount = 0, afterCount = 0;
    std::int32_t beforeCharges = 0, afterCharges = 0;
    bool itemExistsAfter = false;
};
// Generic Map/actor runtime notifications only. Map callbacks run on the
// owning Map thread and carry detached identities/values; consumers must
// re-resolve actors locally and validate the exact Map incarnation. Register
// during initialization; unregister only after Map workers join.
class MapRuntimeObserver
{
public:
    virtual ~MapRuntimeObserver() = default;
    virtual void OnMapUpdateFinished(MapUpdateFinishedObservation const& observation) {}
    virtual void OnMapDestroying(MapDestroyingObservation const&) {}
    virtual void OnMapObjectLifecycle(MapObjectLifecycleObservation const&) {}
    virtual void OnPlayerRemovingFromMap(PlayerRemovingFromMapObservation const&) {}
    // Core-owned request identity and copied movement facts; delivery remains
    // passive and occurs on the movement owner's thread.
    virtual void OnPointMovementFinished(PointMovementFinishedObservation const&) {}
    // Spell preparation is reported as copied values only.
    virtual void OnPlayerSpellPreparing(PlayerSpellPreparingObservation const&) {}
    virtual void OnPlayerSpellFinished(PlayerSpellTerminalObservation const&) {}
    // Passive item-use facts carry the actor's stable GUID and Core-owned identities;
    virtual void OnPlayerItemUseStarted(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId, std::uint64_t, std::uint32_t, std::uint32_t, std::uint8_t, std::uint8_t, std::uint8_t) {}
    virtual void OnPlayerItemUseChildPreparing(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId, CoreRuntime::SpellRuntimeId, std::uint8_t, std::uint32_t, bool) {}
    virtual void OnPlayerItemUseSlotSkipped(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId, std::uint8_t) {}
    virtual void OnPlayerItemUseDispatchFinished(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId) {}
    virtual void OnPlayerItemUseChildFinished(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId, std::uint32_t, bool, bool) {}
    virtual void OnPlayerItemUseMutation(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId, PlayerItemUseMutationObservation const&) {}
};
bool RegisterMapRuntimeObserver(MapRuntimeObserver* observer);
bool UnregisterMapRuntimeObserver(MapRuntimeObserver* observer);
bool HasMapRuntimeObservers();
void NotifyMapUpdateFinished(MapUpdateFinishedObservation const& observation);
void NotifyMapDestroying(MapDestroyingObservation const& observation);
void NotifyMapObjectLifecycle(MapObjectLifecycleObservation const& observation);
void NotifyPlayerRemovingFromMap(PlayerRemovingFromMapObservation const& observation);
void NotifyPointMovementFinished(PointMovementFinishedObservation const& observation);
void NotifyPlayerSpellPreparing(PlayerSpellPreparingObservation const& observation);
void NotifyPlayerSpellFinished(PlayerSpellTerminalObservation const& observation);
void NotifyPlayerItemUseStarted(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId, std::uint64_t, std::uint32_t, std::uint32_t, std::uint8_t, std::uint8_t, std::uint8_t);
void NotifyPlayerItemUseChildPreparing(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId, CoreRuntime::SpellRuntimeId, std::uint8_t, std::uint32_t, bool);
void NotifyPlayerItemUseSlotSkipped(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId, std::uint8_t);
void NotifyPlayerItemUseDispatchFinished(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId);
void NotifyPlayerItemUseChildFinished(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId, std::uint32_t, bool, bool);
void NotifyPlayerItemUseMutation(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId, PlayerItemUseMutationObservation const&);
std::uint64_t NextCoreRuntimeIdentityGeneration();
#endif
