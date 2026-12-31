#include "GroupRaidSourceObservationAlgorithms.h"

#include <cstdint>
#include <type_traits>
#include <vector>

using namespace PartyBotEngine::GroupRaid;
using PartyBotEngine::Guid;

static_assert(std::is_same<
                  decltype(&ApplyObservation),
                  ObservationApplyResult (*)(GroupObservationCursor&,
                                             GroupObservationStamp const&)>::value,
              "Group observation cursor application must be available from the algorithm header");
static_assert(std::is_same<
                  decltype(&AdvanceMemberBindingGeneration),
                  MemberBindingApplyResult (*)(MemberBindingCursor&, Guid)>::value,
              "Map member binding generation policy must be available from the algorithm header");
static_assert(std::is_same<
                  decltype(&SameGroupRosterIdentitySet),
                  bool (*)(std::vector<GroupRosterMember> const&,
                           std::vector<GroupRosterMember> const&)>::value,
              "Group roster identity comparison must remain a detached algorithm");
static_assert(std::is_same<
                  decltype(&ApplyGroupRosterObservation),
                  GroupRosterApplyResult (*)(GroupRosterCursor&,
                                             GroupRosterObservation const&)>::value,
              "authoritative roster application must use detached DTOs");
static_assert(std::is_same<
                  decltype(&ApplyMapMemberPartitionObservation),
                  MapMemberPartitionApplyResult (*)(MapMemberPartitionCursor&,
                                                    MapMemberPartitionObservation const&)>::value,
              "owning-Map partition application must use detached DTOs");
