#ifndef MANGOS_MAP_RUNTIME_OBSERVER_H
#define MANGOS_MAP_RUNTIME_OBSERVER_H
#include <cstdint>
#include <vector>
#include "Runtime/CoreRuntimeIdentity.h"
class Map;
class Player;
class Spell;
class Unit;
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
// Generic runtime notifications only. World callbacks run on the World
// thread; Map callbacks run on the owning Map thread. References are borrowed
// during the callback and may not be retained or used across threads.
// Register during initialization; unregister only after Map workers join.
class MapRuntimeObserver
{
public:
    virtual ~MapRuntimeObserver() = default;
    virtual void OnWorldMapUpdateStarting() {}
    virtual void OnWorldMapUpdateFinished() {}
    virtual void OnMapUpdateFinished(Map&) {}
    virtual void OnMapDestroying(Map const&) {}
    virtual void OnPlayerRemovingFromMap(Map const&, Player const&) {}
    // Opaque Core-owned request identity; completion is passive and reported
    // on the movement owner's thread. False means finalization was interrupted.
    virtual void OnPointMovementFinished(Unit*, std::uint64_t, std::uint32_t,
                                         bool, float) {}
    // Production prepare reporting is passive and value-only. The explicitly
    // named borrowed callback survives only as a simulator compatibility seam
    // for legacy deferred fixtures and old trace assertions; production Bot
    // bridges must never subscribe to it.
    virtual void OnPlayerSpellPreparing(PlayerSpellPreparingObservation const&) {}
    virtual void OnPlayerSpellPreparingLegacySimulator(Player&, Spell&) {}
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
void NotifyWorldMapUpdateStarting();
void NotifyWorldMapUpdateFinished();
void NotifyMapUpdateFinished(Map& map);
void NotifyMapDestroying(Map const& map);
void NotifyPlayerRemovingFromMap(Map const& map, Player const& player);
void NotifyPointMovementFinished(Unit* mover, std::uint64_t requestIdentity,
                                 std::uint32_t pointId, bool naturalCompletion,
                                 float finalDistance);
void NotifyPlayerSpellPreparing(PlayerSpellPreparingObservation const& observation);
void NotifyPlayerSpellPreparingLegacySimulator(Player& player, Spell& spell);
void NotifyPlayerSpellFinished(PlayerSpellTerminalObservation const& observation);
void NotifyPlayerItemUseStarted(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId, std::uint64_t, std::uint32_t, std::uint32_t, std::uint8_t, std::uint8_t, std::uint8_t);
void NotifyPlayerItemUseChildPreparing(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId, CoreRuntime::SpellRuntimeId, std::uint8_t, std::uint32_t, bool);
void NotifyPlayerItemUseSlotSkipped(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId, std::uint8_t);
void NotifyPlayerItemUseDispatchFinished(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId);
void NotifyPlayerItemUseChildFinished(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId, std::uint32_t, bool, bool);
void NotifyPlayerItemUseMutation(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId, PlayerItemUseMutationObservation const&);
std::uint64_t NextCoreRuntimeIdentityGeneration();
#endif
