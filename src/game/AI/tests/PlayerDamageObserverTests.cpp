#include "AI/PlayerDamageObserver.h"
#include "Maps/MapRuntimeObserver.h"
#include "Server/WorldLifecycleService.h"
#include <cassert>
#include <cstdint>
#include <stdexcept>
#include <type_traits>
static_assert(std::is_standard_layout<PointMovementFinishedObservation>::value,
              "Point-movement observer payload must remain a standard-layout value type");
static_assert(std::is_trivially_copyable<PointMovementFinishedObservation>::value,
              "Point-movement observer payload must remain trivially copyable");

namespace
{
class RecordingMapObserver final : public MapRuntimeObserver
{
public:
    void OnPointMovementFinished(
        PointMovementFinishedObservation const& observation) override
    {
        ++movementFinished;
        lastMovement = observation;
    }
    void OnPlayerSpellFinished(PlayerSpellTerminalObservation const& event) override
    {
        ++spellFinished;
        lastSpellTerminal = event;
    }
    void OnMapDestroying(MapDestroyingObservation const& observation) override
    {
        ++mapDestroyed;
        lastMapDestroying = observation;
    }
    void OnPlayerRemovingFromMap(
        PlayerRemovingFromMapObservation const& observation) override
    {
        ++playersRemoved;
        lastPlayerRemoval = observation;
    }
    void OnPlayerItemUseStarted(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId dispatchId, std::uint64_t itemGuid,
        std::uint32_t entry, std::uint32_t count, std::uint8_t bag, std::uint8_t slot, std::uint8_t requested) override
    { ++itemUseStarts; lastActorGuid=actorGuid; lastDispatchId=dispatchId; lastItemGuid=itemGuid; lastEntry=entry; lastCount=count; lastBag=bag; lastItemSlot=slot; lastRequested=requested; }
    void OnPlayerItemUseChildPreparing(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId dispatchId, CoreRuntime::SpellRuntimeId identity, std::uint8_t slot, std::uint32_t spellId, bool triggered) override
    { ++childPreparing; lastActorGuid=actorGuid; lastDispatchId=dispatchId; lastSpellIdentity=identity; lastSlot=slot; lastSpellId=spellId; lastTriggered=triggered; }
    void OnPlayerItemUseSlotSkipped(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId dispatchId, std::uint8_t slot) override
    { ++slotSkipped; lastActorGuid=actorGuid; lastDispatchId=dispatchId; lastSlot=slot; }
    void OnPlayerItemUseDispatchFinished(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId dispatchId) override
    { ++dispatchFinished; lastActorGuid=actorGuid; lastDispatchId=dispatchId; }
    void OnPlayerItemUseChildFinished(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId identity, std::uint32_t spellId, bool success, bool interrupted) override
    { ++childFinished; lastActorGuid=actorGuid; lastSpellIdentity=identity; lastSpellId=spellId; lastSuccess=success; lastInterrupted=interrupted; }
    void OnPlayerItemUseMutation(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId identity, PlayerItemUseMutationObservation const& event) override
    { ++mutations; lastActorGuid=actorGuid; lastSpellIdentity=identity; lastMutation=event; }
    unsigned itemUseStarts=0, childPreparing=0, slotSkipped=0, dispatchFinished=0, childFinished=0, mutations=0;
    unsigned movementFinished=0;
    unsigned spellFinished=0;
    unsigned mapDestroyed=0;
    unsigned playersRemoved=0;
    PlayerSpellTerminalObservation lastSpellTerminal;
    PointMovementFinishedObservation lastMovement;
    MapDestroyingObservation lastMapDestroying;
    PlayerRemovingFromMapObservation lastPlayerRemoval;
    CoreRuntime::ItemUseDispatchId lastDispatchId{}; CoreRuntime::SpellRuntimeId lastSpellIdentity{}; std::uint64_t lastActorGuid=0,lastItemGuid=0;
    std::uint32_t lastEntry=0,lastCount=0,lastSpellId=0;
    std::uint8_t lastBag=0,lastItemSlot=0,lastRequested=0,lastSlot=0xff;
    bool lastTriggered=false,lastSuccess=false,lastInterrupted=false;
    PlayerItemUseMutationObservation lastMutation;
};

class ThrowingMapObserver final : public MapRuntimeObserver
{
public:
    void OnMapDestroying(MapDestroyingObservation const&) override
    {
        ++calls;
        throw std::runtime_error("map observer failure");
    }
    unsigned calls = 0;
};

class RecordingWorldLifecycleProbe final : public WorldLifecycleService
{
public:
    void OnWorldMapUpdateStarting() override { ++starts; }
    void OnWorldMapUpdateFinished() override { ++finishes; }
    unsigned starts = 0;
    unsigned finishes = 0;
};

class RecordingObserver final : public PlayerDamageObserver
{
public:
    void OnPlayerDamageObserved(PlayerDamageObservation const& event) override
    {
        ++calls;
        last = event;
    }
    std::uint32_t calls = 0;
    PlayerDamageObservation last;
};

class ThrowingObserver final : public PlayerDamageObserver
{
public:
    void OnPlayerDamageObserved(PlayerDamageObservation const&) override
    {
        ++calls;
        throw std::runtime_error("observer failure");
    }
    std::uint32_t calls = 0;
};
}
int main()
{
    PlayerDamageObservation event;
    event.victimGuid = 11;
    event.attackerGuid = 22;
    event.groupId = 33;
    event.mapId = 44;
    event.instanceId = 55;
    event.damageAmount = 17;
    event.healthBefore = 100;
    event.healthAfter = 83;
    event.spellId = 585;
    event.occurredAtMs = 123456;
    event.damageType = 1;
    event.spellAbsorbedAmount = 3;
    event.spellResistedAmount = 2;
    event.spellMitigationDetailsKnown = true;

    NotifyPlayerDamageObservers(event); // no subscribers: no-op
    RecordingObserver first, second;
    assert(RegisterPlayerDamageObserver(&first));
    assert(RegisterPlayerDamageObserver(&second));
    assert(RegisterPlayerDamageObserver(&first)); // idempotent
    NotifyPlayerDamageObservers(event);
    assert(first.calls == 1 && second.calls == 1);
    assert(first.last.victimGuid == 11 && first.last.attackerGuid == 22);
    assert(first.last.groupId == 33 && first.last.mapId == 44 && first.last.instanceId == 55);
    assert(first.last.damageAmount == 17 && first.last.healthBefore == 100 &&
           first.last.healthAfter == 83);
    assert(first.last.spellId == 585 && first.last.occurredAtMs == 123456);
    assert(first.last.spellAbsorbedAmount == 3 && first.last.spellResistedAmount == 2 &&
           first.last.spellMitigationDetailsKnown);
    assert(UnregisterPlayerDamageObserver(&first));
    // Re-registering an already-live observer after an earlier empty slot
    // must not install a duplicate subscription.
    assert(RegisterPlayerDamageObserver(&second));
    NotifyPlayerDamageObservers(event);
    assert(first.calls == 1 && second.calls == 2);
    assert(UnregisterPlayerDamageObserver(&second));
    assert(!UnregisterPlayerDamageObserver(&second));
    NotifyPlayerDamageObservers(event);
    assert(second.calls == 2);

    // Optional telemetry must isolate one broken subscriber and continue to
    // deliver the same authoritative damage fact to later subscribers.
    ThrowingObserver throwing;
    RecordingObserver afterThrow;
    assert(RegisterPlayerDamageObserver(&throwing));
    assert(RegisterPlayerDamageObserver(&afterThrow));
    NotifyPlayerDamageObservers(event);
    assert(throwing.calls == 1 && afterThrow.calls == 1);
    assert(UnregisterPlayerDamageObserver(&throwing));
    assert(UnregisterPlayerDamageObserver(&afterThrow));

    // The generic registry is deliberately bounded. A ninth distinct
    // observer fails closed, while duplicate registration remains idempotent.
    RecordingObserver capacityObservers[8];
    RecordingObserver overflow;
    for (unsigned i = 0; i < 8; ++i)
        assert(RegisterPlayerDamageObserver(&capacityObservers[i]));
    assert(RegisterPlayerDamageObserver(&capacityObservers[0]));
    assert(!RegisterPlayerDamageObserver(&overflow));
    NotifyPlayerDamageObservers(event);
    for (unsigned i = 0; i < 8; ++i)
        assert(capacityObservers[i].calls == 1);
    assert(overflow.calls == 0);
    for (unsigned i = 0; i < 8; ++i)
        assert(UnregisterPlayerDamageObserver(&capacityObservers[i]));

    RecordingMapObserver mapObserver;
    RecordingMapObserver mapObserverSecond;
    PlayerSpellTerminalObservation spellTerminal;
    spellTerminal.spellRuntimeId = CoreRuntime::SpellRuntimeId(9003);
    spellTerminal.actorGuid = 9004;
    spellTerminal.spellId = 585;
    spellTerminal.success = true;
    spellTerminal.interrupted = false;
    PlayerSpellTargetResultObservation spellTarget;
    spellTarget.targetGuid = 9005;
    spellTarget.processed = true;
    spellTarget.deleted = false;
    spellTarget.missCondition = 0;
    spellTarget.reflectResult = 0;
    spellTarget.critical = true;
    spellTerminal.castTimeMs = 2500;
    spellTerminal.remainingCastTimeMs = 1750;
    spellTerminal.targetResults.push_back(spellTarget);
    PlayerItemUseMutationObservation mutation;
    mutation.itemGuid=7001; mutation.itemEntry=118; mutation.kind=PlayerItemUseMutationKind::ReagentConsumed;
    mutation.phase=PlayerItemUseMutationPhase::BeforeEffects; mutation.slotIndex=0xff; mutation.beforeCount=3; mutation.afterCount=2; mutation.itemExistsAfter=true;
    // Item-use events are optional and inert when no observer is registered.
    std::uint64_t const itemUseActorGuid = 9006;
    NotifyPlayerItemUseStarted(itemUseActorGuid,CoreRuntime::ItemUseDispatchId(9001),7001,118,3,0,4,2);
    NotifyPlayerItemUseChildPreparing(itemUseActorGuid,CoreRuntime::ItemUseDispatchId(9001),CoreRuntime::SpellRuntimeId(9002),2,2374,true);
    NotifyPlayerItemUseSlotSkipped(itemUseActorGuid,CoreRuntime::ItemUseDispatchId(9001),1);
    NotifyPlayerItemUseMutation(itemUseActorGuid,CoreRuntime::SpellRuntimeId(9002),mutation);
    NotifyPlayerItemUseChildFinished(itemUseActorGuid,CoreRuntime::SpellRuntimeId(9002),2374,true,false);
    NotifyPlayerItemUseDispatchFinished(itemUseActorGuid,CoreRuntime::ItemUseDispatchId(9001));
    PointMovementFinishedObservation movement;
    movement.moverGuid = 9100;
    movement.mapId = 44;
    movement.instanceId = 55;
    movement.mapLifetimeGeneration = 66;
    movement.requestIdentity = 8001;
    movement.pointId = 17;
    movement.naturalCompletion = true;
    movement.finalDistance = 0.75f;
    MapDestroyingObservation mapDestroying;
    mapDestroying.mapId = 44;
    mapDestroying.instanceId = 55;
    mapDestroying.mapLifetimeGeneration = 66;
    PlayerRemovingFromMapObservation playerRemoval;
    playerRemoval.actorGuid = 9200;
    playerRemoval.mapId = 44;
    playerRemoval.instanceId = 55;
    playerRemoval.mapLifetimeGeneration = 66;
    playerRemoval.mapBindingGeneration = 77;
    playerRemoval.groupId = 33;
    playerRemoval.currentSpellRuntimeIds.push_back(
        CoreRuntime::SpellRuntimeId(9201));
    playerRemoval.currentSpellRuntimeIds.push_back(
        CoreRuntime::SpellRuntimeId(9202));
    NotifyPointMovementFinished(movement); // no subscribers: no-op
    NotifyMapDestroying(mapDestroying);
    NotifyPlayerRemovingFromMap(playerRemoval);
    NotifyPlayerSpellFinished(spellTerminal);
    assert(mapObserver.spellFinished == 0 && mapObserverSecond.spellFinished == 0);
    assert(mapObserver.movementFinished == 0 && mapObserverSecond.movementFinished == 0);
    assert(mapObserver.mapDestroyed == 0 && mapObserverSecond.mapDestroyed == 0);
    assert(mapObserver.playersRemoved == 0 && mapObserverSecond.playersRemoved == 0);
    assert(mapObserver.itemUseStarts == 0 && mapObserverSecond.itemUseStarts == 0);
    assert(mapObserver.childPreparing == 0 && mapObserverSecond.childPreparing == 0);
    assert(mapObserver.mutations == 0 && mapObserverSecond.mutations == 0);
    // World-level Map phase callbacks are optional lifecycle-service hooks,
    // not subscriptions in the Map/actor observer registry.
    WorldLifecycleService noOpWorldLifecycle;
    noOpWorldLifecycle.OnWorldMapUpdateStarting();
    noOpWorldLifecycle.OnWorldMapUpdateFinished();
    RecordingWorldLifecycleProbe worldLifecycle;
    worldLifecycle.OnWorldMapUpdateStarting();
    worldLifecycle.OnWorldMapUpdateFinished();
    assert(worldLifecycle.starts == 1 && worldLifecycle.finishes == 1);
    worldLifecycle.OnWorldMapUpdateStarting();
    assert(worldLifecycle.starts == 2 && worldLifecycle.finishes == 1);
    worldLifecycle.OnWorldMapUpdateFinished();
    assert(worldLifecycle.starts == 2 && worldLifecycle.finishes == 2);

    // Map observer registration remains idempotent and independent.
    assert(RegisterMapRuntimeObserver(&mapObserver));
    assert(RegisterMapRuntimeObserver(&mapObserverSecond));
    assert(RegisterMapRuntimeObserver(&mapObserverSecond));
    assert(UnregisterMapRuntimeObserver(&mapObserver));
    assert(RegisterMapRuntimeObserver(&mapObserverSecond));
    assert(UnregisterMapRuntimeObserver(&mapObserverSecond));
    assert(RegisterMapRuntimeObserver(&mapObserverSecond));
    NotifyMapDestroying(mapDestroying);
    NotifyPlayerRemovingFromMap(playerRemoval);
    assert(mapObserverSecond.mapDestroyed == 1);
    assert(mapObserverSecond.lastMapDestroying.mapId == 44 &&
           mapObserverSecond.lastMapDestroying.instanceId == 55 &&
           mapObserverSecond.lastMapDestroying.mapLifetimeGeneration == 66);
    assert(mapObserverSecond.playersRemoved == 1);
    assert(mapObserverSecond.lastPlayerRemoval.actorGuid == 9200);
    assert(mapObserverSecond.lastPlayerRemoval.mapId == 44 &&
           mapObserverSecond.lastPlayerRemoval.instanceId == 55 &&
           mapObserverSecond.lastPlayerRemoval.mapLifetimeGeneration == 66);
    assert(mapObserverSecond.lastPlayerRemoval.mapBindingGeneration == 77 &&
           mapObserverSecond.lastPlayerRemoval.groupId == 33);
    assert(mapObserverSecond.lastPlayerRemoval.currentSpellRuntimeIds.size() == 2);
    assert(mapObserverSecond.lastPlayerRemoval.currentSpellRuntimeIds[0] ==
           CoreRuntime::SpellRuntimeId(9201));
    assert(mapObserverSecond.lastPlayerRemoval.currentSpellRuntimeIds[1] ==
           CoreRuntime::SpellRuntimeId(9202));
    NotifyPlayerItemUseStarted(itemUseActorGuid,CoreRuntime::ItemUseDispatchId(9001),7001,118,3,0,4,2);
    NotifyPlayerItemUseChildPreparing(itemUseActorGuid,CoreRuntime::ItemUseDispatchId(9001),CoreRuntime::SpellRuntimeId(9002),2,2374,true);
    NotifyPlayerItemUseSlotSkipped(itemUseActorGuid,CoreRuntime::ItemUseDispatchId(9001),1);
    NotifyPlayerItemUseMutation(itemUseActorGuid,CoreRuntime::SpellRuntimeId(9002),mutation);
    NotifyPlayerItemUseChildFinished(itemUseActorGuid,CoreRuntime::SpellRuntimeId(9002),2374,true,false);
    NotifyPlayerItemUseDispatchFinished(itemUseActorGuid,CoreRuntime::ItemUseDispatchId(9001));
    assert(mapObserverSecond.itemUseStarts==1 && mapObserverSecond.lastDispatchId==CoreRuntime::ItemUseDispatchId(9001));
    assert(mapObserverSecond.lastItemGuid==7001 && mapObserverSecond.lastEntry==118 && mapObserverSecond.lastCount==3);
    assert(mapObserverSecond.lastBag==0 && mapObserverSecond.lastItemSlot==4 && mapObserverSecond.lastRequested==2);
    assert(mapObserverSecond.childPreparing==1 && mapObserverSecond.lastSpellIdentity==CoreRuntime::SpellRuntimeId(9002) && mapObserverSecond.lastSpellId==2374 && mapObserverSecond.lastTriggered);
    assert(mapObserverSecond.slotSkipped==1 && mapObserverSecond.lastSlot==1);
    assert(mapObserverSecond.mutations==1 && mapObserverSecond.lastMutation.kind==PlayerItemUseMutationKind::ReagentConsumed && mapObserverSecond.lastMutation.beforeCount==3 && mapObserverSecond.lastMutation.afterCount==2);
    assert(mapObserverSecond.childFinished==1 && mapObserverSecond.lastSpellId==2374 && mapObserverSecond.lastSuccess && !mapObserverSecond.lastInterrupted);
    assert(mapObserverSecond.dispatchFinished==1 && mapObserverSecond.lastDispatchId==CoreRuntime::ItemUseDispatchId(9001));
    assert(mapObserverSecond.lastActorGuid==itemUseActorGuid);
    NotifyPlayerSpellFinished(spellTerminal);
    assert(mapObserverSecond.spellFinished == 1);
    assert(mapObserverSecond.lastSpellTerminal.spellRuntimeId ==
           CoreRuntime::SpellRuntimeId(9003));
    assert(mapObserverSecond.lastSpellTerminal.actorGuid == 9004);
    assert(mapObserverSecond.lastSpellTerminal.spellId == 585);
    assert(mapObserverSecond.lastSpellTerminal.castTimeMs == 2500);
    assert(mapObserverSecond.lastSpellTerminal.remainingCastTimeMs == 1750);
    assert(mapObserverSecond.lastSpellTerminal.success &&
           !mapObserverSecond.lastSpellTerminal.interrupted);
    assert(mapObserverSecond.lastSpellTerminal.targetResults.size() == 1);
    assert(mapObserverSecond.lastSpellTerminal.targetResults.front().targetGuid == 9005);
    assert(mapObserverSecond.lastSpellTerminal.targetResults.front().processed);
    assert(!mapObserverSecond.lastSpellTerminal.targetResults.front().deleted);
    assert(mapObserverSecond.lastSpellTerminal.targetResults.front().missCondition == 0);
    assert(mapObserverSecond.lastSpellTerminal.targetResults.front().reflectResult == 0);
    assert(mapObserverSecond.lastSpellTerminal.targetResults.front().critical);
    NotifyPointMovementFinished(movement);
    assert(mapObserverSecond.movementFinished == 1);
    assert(mapObserverSecond.lastMovement.moverGuid == 9100);
    assert(mapObserverSecond.lastMovement.mapId == 44 &&
           mapObserverSecond.lastMovement.instanceId == 55 &&
           mapObserverSecond.lastMovement.mapLifetimeGeneration == 66);
    assert(mapObserverSecond.lastMovement.requestIdentity == 8001);
    assert(mapObserverSecond.lastMovement.pointId == 17);
    assert(mapObserverSecond.lastMovement.naturalCompletion);
    assert(mapObserverSecond.lastMovement.finalDistance == 0.75f);

    PointMovementFinishedObservation interruptedMovement = movement;
    interruptedMovement.requestIdentity = 8002;
    interruptedMovement.pointId = 19;
    interruptedMovement.naturalCompletion = false;
    interruptedMovement.finalDistance = 4.5f;
    NotifyPointMovementFinished(interruptedMovement);
    assert(mapObserverSecond.movementFinished==2);
    assert(mapObserverSecond.lastMovement.moverGuid==9100);
    assert(mapObserverSecond.lastMovement.mapId==44 &&
           mapObserverSecond.lastMovement.instanceId==55 &&
           mapObserverSecond.lastMovement.mapLifetimeGeneration==66);
    assert(mapObserverSecond.lastMovement.requestIdentity==8002);
    assert(mapObserverSecond.lastMovement.pointId==19);
    assert(!mapObserverSecond.lastMovement.naturalCompletion &&
           mapObserverSecond.lastMovement.finalDistance==4.5f);
    assert(UnregisterMapRuntimeObserver(&mapObserverSecond));

    // A throwing passive Map observer must not suppress delivery to later
    // subscribers for the same Map lifecycle event.
    ThrowingMapObserver throwingMapObserver;
    RecordingMapObserver afterThrowMapObserver;
    assert(RegisterMapRuntimeObserver(&throwingMapObserver));
    assert(RegisterMapRuntimeObserver(&afterThrowMapObserver));
    NotifyMapDestroying(mapDestroying);
    assert(throwingMapObserver.calls == 1 &&
           afterThrowMapObserver.mapDestroyed == 1);
    assert(afterThrowMapObserver.lastMapDestroying.mapId == 44);
    assert(UnregisterMapRuntimeObserver(&throwingMapObserver));
    assert(UnregisterMapRuntimeObserver(&afterThrowMapObserver));

    // The Map observer registry is bounded to eight slots, just like the
    // damage observer. Duplicate registration is idempotent; overflow fails
    // closed and every admitted observer still receives exactly one event.
    RecordingMapObserver mapCapacityObservers[8];
    RecordingMapObserver mapOverflow;
    for (unsigned i = 0; i < 8; ++i)
        assert(RegisterMapRuntimeObserver(&mapCapacityObservers[i]));
    assert(RegisterMapRuntimeObserver(&mapCapacityObservers[0]));
    assert(!RegisterMapRuntimeObserver(&mapOverflow));
    NotifyMapDestroying(mapDestroying);
    for (unsigned i = 0; i < 8; ++i)
        assert(mapCapacityObservers[i].mapDestroyed == 1);
    assert(mapOverflow.mapDestroyed == 0);
    for (unsigned i = 0; i < 8; ++i)
        assert(UnregisterMapRuntimeObserver(&mapCapacityObservers[i]));

    return 0;
}
