#include "PartySnapshotGroupObservation.h"

#include <type_traits>

using namespace PartyBotEngine;

static_assert(sizeof(PartySnapshotGroupObservationView) > 0,
              "snapshot group-observation view must remain a complete value type");
static_assert(std::is_same<
                  decltype(&CapturePartySnapshotGroupObservation),
                  PartySnapshotGroupObservationView (*)(GroupRaid::GroupIdentity const&, std::uint32_t)>::value,
              "snapshot capture must use the detached GroupIdentity contract");
static_assert(std::is_same<
                  decltype(&MatchesPartySnapshotGroupObservation),
                  bool (*)(PartySnapshot const&, PartySnapshotGroupObservationView const&)>::value,
              "snapshot comparison must remain context/snapshot-reference based");
static_assert(sizeof(GroupRaid::GroupRaidObservation) > 0,
              "the detached Group/Raid observation payload must be complete");
