#include "Common.h"
#include "PartyBotMapObjectLifecycleObserver.h"
#include "PartyBotMapObservationCapture.h"
#include "Maps/MapRuntimeObserver.h"

namespace
{
class PartyBotMapObjectLifecycleObserver final : public MapRuntimeObserver
{
public:
    void OnMapObjectLifecycle(
        MapObjectLifecycleObservation const& observation) override
    {
        PartyBotHost::ObservePartyBotMapObjectLifecycle(observation);
    }
};

PartyBotMapObjectLifecycleObserver s_partyBotMapObjectLifecycleObserver;
}

bool RegisterPartyBotMapObjectLifecycleObserver()
{
    return RegisterMapRuntimeObserver(&s_partyBotMapObjectLifecycleObserver);
}

void UnregisterPartyBotMapObjectLifecycleObserver()
{
    UnregisterMapRuntimeObserver(&s_partyBotMapObjectLifecycleObserver);
}
