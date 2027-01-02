#ifndef MANGOS_PARTYBOT_MAP_OBSERVATION_CAPTURE_H
#define MANGOS_PARTYBOT_MAP_OBSERVATION_CAPTURE_H

#include "Engine/GroupRaidObservationReducer.h"
#include "Engine/EncounterObservationTypes.h"
#include "Maps/MapRuntimeObserver.h"
#include <cstdint>
#include <vector>


namespace PartyBotHost
{
// A detached Map-thread sample. The borrowed Map reference is consumed
// synchronously by CapturePartyBotMapMemberPartitionFrame and never retained.
struct MapMemberPartitionFrame
{
    PartyBotEngine::GroupRaid::MapPartitionIdentity partition;
    std::uint32_t sampledAtMs = 0;
    std::vector<PartyBotEngine::GroupRaid::MapMemberPartitionObservation> observations;
    std::vector<PartyBotEngine::GroupRaid::EncounterMapPartitionObservation>
        encounterObservations;
};

// Host-only forwarding of generic Map object lifecycle values into the
// detached Engine roster. No Core pointer crosses this boundary.
void ObservePartyBotMapObjectLifecycle(
    MapObjectLifecycleObservation const& observation);

// Host-only Core sampling; the returned frame contains values only.
MapMemberPartitionFrame CapturePartyBotMapMemberPartitionFrame(
    MapUpdateFinishedObservation const& observation);

}

#endif
