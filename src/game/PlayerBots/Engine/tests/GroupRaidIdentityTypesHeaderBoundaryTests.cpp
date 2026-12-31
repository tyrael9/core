#include "GroupRaidIdentityTypes.h"

#include <type_traits>

using namespace PartyBotEngine::GroupRaid;

static_assert(std::is_trivially_copyable<GroupIdentity>::value &&
                  std::is_trivially_copyable<MembershipGeneration>::value &&
                  std::is_trivially_copyable<ObservationEpoch>::value,
              "Group/Raid identity and epoch values must remain detached trivial values");
static_assert(std::is_trivially_copyable<EncounterIdentity>::value &&
                  std::is_trivially_copyable<MemberBindingGeneration>::value &&
                  std::is_trivially_copyable<AssignmentId>::value &&
                  std::is_trivially_copyable<AssignmentGeneration>::value,
              "assignment and binding identities must remain detached trivial values");
