#include "GroupRaidObservationStore.h"

#include <type_traits>
#include <vector>

using namespace PartyBotEngine::GroupRaid;

static_assert(sizeof(GroupRaidObservation) > 0,
              "the observation store must expose a complete detached payload");
static_assert(std::is_same<
                  decltype(&ReduceAndPublishGroupRaidObservation),
                  GroupRaidReductionResult (*)(
                      GroupRosterCursor const&,
                      std::vector<MapMemberPartitionCursor> const&,
                      std::uint32_t, std::uint32_t, std::uint32_t)>::value,
              "the store facade must expose the detached reduction-result contract");
static_assert(std::is_same<
                  decltype(&CopyCurrentGroupRaidObservation),
                  bool (*)(GroupIdentity const&, MembershipGeneration,
                           std::uint32_t, std::uint32_t,
                           GroupRaidObservation&)>::value,
              "the store facade must expose the complete observation value by reference");
