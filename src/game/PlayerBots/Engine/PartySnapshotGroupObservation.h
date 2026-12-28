#ifndef MANGOS_PARTYBOT_PARTY_SNAPSHOT_GROUP_OBSERVATION_H
#define MANGOS_PARTYBOT_PARTY_SNAPSHOT_GROUP_OBSERVATION_H

#include "GroupRaidObservationReducer.h"
#include <cstdint>

namespace PartyBotEngine
{
struct PartySnapshot;

// A detached copy of the current World-published Group/Raid observation.
// Registry ownership and freshness policy remain inside Engine.
struct PartySnapshotGroupObservationView
{
    GroupRaid::GroupIdentity group;
    GroupRaid::GroupRosterCursor groupRoster;
    GroupRaid::GroupRaidObservation groupRaidObservation;
    bool hasCompleteGroupRoster = false;
    bool hasGroupRaidObservation = false;
};

PartySnapshotGroupObservationView CapturePartySnapshotGroupObservation(
    GroupRaid::GroupIdentity const& group, std::uint32_t nowMs);

// Compare only the same projection that historically guarded the Host cache:
// roster identity/member metadata plus the Group/Raid observation epoch.
bool MatchesPartySnapshotGroupObservation(
    PartySnapshot const& snapshot,
    PartySnapshotGroupObservationView const& current);
}

#endif
