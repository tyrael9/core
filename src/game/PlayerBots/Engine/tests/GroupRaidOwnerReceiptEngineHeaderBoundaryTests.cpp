#include "GroupRaidOwnerReceiptEngine.h"

#include <type_traits>

using namespace PartyBotEngine;

static_assert(sizeof(GroupRaid::GroupRaidObservation) > 0 &&
                  sizeof(GroupRaid::GroupRaidObservationMember) > 0,
              "Owner Receipt must receive complete detached observation DTOs");
static_assert(std::is_same<
                  decltype(&CopyUniqueGroupRaidObservationMember),
                  bool (*)(GroupRaid::GroupRaidObservation const&,
                           std::uint64_t,
                           GroupRaid::GroupRaidObservationMember&)>::value,
              "Owner Receipt member extraction must use the detached observation contract");
static_assert(std::is_same<
                  decltype(&CopyCurrentGroupRaidOwnerObservation),
                  bool (*)(GroupRaid::GroupRaidObservation const&,
                           GroupRaid::GroupIdentity const&,
                           GroupRaid::MembershipGeneration,
                           Guid, GroupRaid::MemberBindingGeneration,
                           std::uint32_t, std::uint32_t,
                           GroupRaid::GroupRaidObservationMember&)>::value,
              "Owner Receipt observation fence must remain value/reference based");
