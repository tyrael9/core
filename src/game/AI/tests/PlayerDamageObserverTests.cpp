#include "AI/PlayerDamageObserver.h"
#include "Maps/MapRuntimeObserver.h"
#include <cassert>
#include <cstdint>
namespace
{
class RecordingMapObserver final : public MapRuntimeObserver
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

    RecordingMapObserver mapObserver;
    RecordingMapObserver mapObserverSecond;
    assert(RegisterMapRuntimeObserver(&mapObserver));
    assert(RegisterMapRuntimeObserver(&mapObserverSecond));
    assert(RegisterMapRuntimeObserver(&mapObserverSecond));
    NotifyWorldMapUpdateStarting();
    NotifyWorldMapUpdateFinished();
    assert(mapObserver.starts == 1 && mapObserver.finishes == 1);
    assert(mapObserverSecond.starts == 1 && mapObserverSecond.finishes == 1);
    assert(UnregisterMapRuntimeObserver(&mapObserver));
    assert(RegisterMapRuntimeObserver(&mapObserverSecond));
    NotifyWorldMapUpdateStarting();
    assert(mapObserver.starts == 1 && mapObserverSecond.starts == 2);
    assert(UnregisterMapRuntimeObserver(&mapObserverSecond));
    NotifyWorldMapUpdateFinished();
    assert(mapObserverSecond.finishes == 1);
    return 0;
}
