#include "Common.h"
#include "PartyBotMapSnapshotObserver.h"
#include "Maps/MapRuntimeObserver.h"
#include "PartyBotMapObservationCapture.h"
#include "Engine/GroupRaidObservationStore.h"

namespace
{
class PartyBotMapSnapshotObserver final : public MapRuntimeObserver
{
public:
    void OnMapUpdateFinished(
        MapUpdateFinishedObservation const& observation) override
    {
        PartyBotHost::MapMemberPartitionFrame const frame =
            PartyBotHost::CapturePartyBotMapMemberPartitionFrame(observation);
        PartyBotEngine::GroupRaid::PublishMapMemberPartitionObservationFrame(
            frame.partition, frame.sampledAtMs, frame.observations);
    }
};
PartyBotMapSnapshotObserver s_partyBotMapSnapshotObserver;
}

bool RegisterPartyBotMapSnapshotObserver()
{
    return RegisterMapRuntimeObserver(&s_partyBotMapSnapshotObserver);
}

void UnregisterPartyBotMapSnapshotObserver()
{
    UnregisterMapRuntimeObserver(&s_partyBotMapSnapshotObserver);
}
