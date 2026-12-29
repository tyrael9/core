#include "Common.h"
#include "PartyBotWorldLifecycle.h"
#include "PartyBotWorldRosterObservationCapture.h"
#include "World.h"
#include "Engine/GroupRaidObservationStore.h"
#include "Engine/GroupRaidWorldCoordinator.h"

namespace PartyBotHost
{
void OnPartyBotWorldMapUpdateStarting()
{
    // Capture once on the World thread, before Map workers fan out. Publish
    // the detached Group frame before expiring stale Map partitions.
    std::uint32_t const sampledAtMs = WorldTimer::getMSTime();
    std::vector<PartyBotEngine::GroupRaid::GroupRosterObservation> const frame =
        CapturePartyBotWorldRosterObservationFrame(sampledAtMs);
    PartyBotEngine::GroupRaid::PublishGroupRosterObservationFrame(frame);
    PartyBotEngine::GroupRaid::ExpireStaleMapMemberPartitions(sampledAtMs, 5000u);
}

void OnPartyBotWorldMapUpdateFinished()
{
    // MapManager calls this only after all Map workers have joined and its
    // synchronous transfer/unload work is complete.
    std::uint32_t const observationSampledAtMs = WorldTimer::getMSTime();
    std::uint32_t const arbitrationNowMs = WorldTimer::getMSTime();
    PartyBotEngine::GroupRaid::ProcessGroupRaidWorldFrame(
        observationSampledAtMs, arbitrationNowMs);
}
} // namespace PartyBotHost
