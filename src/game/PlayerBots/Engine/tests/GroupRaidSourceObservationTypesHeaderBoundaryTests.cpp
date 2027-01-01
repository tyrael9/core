#include "GroupRaidSourceObservationTypes.h"

#include <cstdint>
#include <type_traits>

using namespace PartyBotEngine::GroupRaid;

static_assert(sizeof(GroupObservationStamp) > 0 &&
                  sizeof(GroupObservationCursor) > 0,
              "Group observation source stamps and cursors must be complete DTOs");
static_assert(sizeof(GroupRosterMember) > 0 &&
                  sizeof(GroupRosterObservation) > 0 &&
                  sizeof(GroupRosterCursor) > 0,
              "authoritative Group roster values must be complete standalone DTOs");
static_assert(sizeof(MapPartitionIdentity) > 0 &&
                  sizeof(MapMemberEncounterCapabilities) > 0 &&
                  sizeof(MapMemberObservation) > 0 &&
                  sizeof(MapMemberPartitionObservation) > 0 &&
                  sizeof(MapMemberPartitionCursor) > 0,
              "owning-Map observation values must be complete standalone DTOs");
static_assert(std::is_same<
                  decltype(&KnownGroupRaidEncounterRoleMask),
                  std::uint32_t (*)()>::value,
              "the identity DTO must own stable encounter role-mask bits");
static_assert(std::is_same<
                  decltype(&KnownMemberObservationFieldMask),
                  std::uint32_t (*)()>::value,
              "the source DTO must own the known Map observation field mask");
static_assert(std::is_same<
                  decltype(&IsValidGroupRosterType),
                  bool (*)(GroupRosterType)>::value,
              "the source DTO must expose Group roster type validation");
