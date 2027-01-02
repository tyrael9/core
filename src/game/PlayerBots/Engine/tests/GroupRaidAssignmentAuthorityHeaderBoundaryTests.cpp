#include "GroupRaidAssignmentAuthority.h"

#include <type_traits>

using namespace PartyBotEngine::GroupRaid;

static_assert(sizeof(GroupRaidAssignmentAuthority) > 0,
              "the assignment authority must remain a complete value-owning class");
static_assert(sizeof(GroupRaidObservationMember) > 0 &&
                  sizeof(GroupRaidObservationPartition) > 0 &&
                  sizeof(GroupRaidObservation) > 0,
              "assignment arbitration must receive complete detached observation DTOs");
static_assert(std::is_same<
                  decltype(&GroupRaidAssignmentAuthority::PublishObservation),
                  AuthorityResult (GroupRaidAssignmentAuthority::*)(
                      GroupRaidObservation const&)>::value,
              "the authority must accept the detached observation contract directly");
static_assert(std::is_same<
                  decltype(&GroupRaidAssignmentAuthority::CopyActiveObjectiveAssignments),
                  bool (GroupRaidAssignmentAuthority::*)(
                      std::uint32_t, std::vector<AuthorizedAssignment>&) const>::value,
              "the World producer receives objective rows through a bounded detached snapshot");
static_assert(std::is_same<
                  decltype(&GroupRaidAssignmentAuthority::SettleObservedSpellActionEvidence),
                  AuthorityResult (GroupRaidAssignmentAuthority::*)(
                      EncounterObjectiveCandidate const&,
                      EncounterObservationFrame const&,
                      GroupRaidObservedSpellActionFrame const&,
                      std::uint32_t, std::uint32_t, std::uint8_t&, bool&)>::value,
              "objective spell evidence settlement remains a Group Authority operation");
static_assert(MaxGroupRaidMembers == 40 && MaxGroupRaidPartitions == 40,
              "the detached Group/Raid DTO contract must retain the 40-member/partition bounds");
