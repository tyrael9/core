#ifndef MANGOS_PARTYBOT_GROUP_RAID_IDENTITY_TYPES_H
#define MANGOS_PARTYBOT_GROUP_RAID_IDENTITY_TYPES_H

#include "DecisionTypes.h"

#include <cstdint>
#include <limits>

namespace PartyBotEngine {
namespace GroupRaid {

// Stable value-only role-mask bits shared by Map observations and encounter
// content contracts; these are not CombatBotRoles enum values.
enum GroupRaidEncounterRoleMask : std::uint32_t
{
    GroupRaidRoleTank = 1u << 0,
    GroupRaidRoleMeleeDps = 1u << 1,
    GroupRaidRoleRangedDps = 1u << 2,
    GroupRaidRoleHealer = 1u << 3
};
inline std::uint32_t KnownGroupRaidEncounterRoleMask()
{
    return GroupRaidRoleTank | GroupRaidRoleMeleeDps |
        GroupRaidRoleRangedDps | GroupRaidRoleHealer;
}

// Strong, value-only identities. Group generation distinguishes reuse of a
// Core Group ID; map/instance are deliberately not part of GroupIdentity.
struct GroupIdentity
{
    std::uint32_t coreGroupId = 0;
    std::uint64_t generation = 0;

    bool IsValid() const { return coreGroupId != 0 && generation != 0; }
};

inline bool operator==(GroupIdentity const& left, GroupIdentity const& right)
{
    return left.coreGroupId == right.coreGroupId &&
        left.generation == right.generation;
}
inline bool operator!=(GroupIdentity const& left, GroupIdentity const& right)
{
    return !(left == right);
}

struct MembershipGeneration
{
    std::uint64_t value = 0;

    bool IsValid() const { return value != 0; }
    bool TryAdvance()
    {
        if (value == std::numeric_limits<std::uint64_t>::max())
            return false;
        ++value;
        return true;
    }
};
inline bool operator==(MembershipGeneration left, MembershipGeneration right)
{
    return left.value == right.value;
}
inline bool operator!=(MembershipGeneration left, MembershipGeneration right)
{
    return !(left == right);
}

struct ObservationEpoch
{
    std::uint64_t value = 0;
    bool IsValid() const { return value != 0; }
};
inline bool operator==(ObservationEpoch left, ObservationEpoch right)
{
    return left.value == right.value;
}
inline bool operator!=(ObservationEpoch left, ObservationEpoch right)
{
    return !(left == right);
}

struct EncounterIdentity
{
    GroupIdentity group;
    std::uint64_t encounterId = 0;
    std::uint64_t generation = 0;

    bool IsValid() const
    {
        return group.IsValid() && encounterId != 0 && generation != 0;
    }
};
inline bool operator==(EncounterIdentity const& left,
                       EncounterIdentity const& right)
{
    return left.group == right.group &&
        left.encounterId == right.encounterId &&
        left.generation == right.generation;
}
inline bool operator!=(EncounterIdentity const& left,
                       EncounterIdentity const& right)
{
    return !(left == right);
}

struct AssignmentId
{
    std::uint64_t value = 0;
    bool IsValid() const { return value != 0; }
};
inline bool operator==(AssignmentId left, AssignmentId right)
{
    return left.value == right.value;
}
inline bool operator!=(AssignmentId left, AssignmentId right)
{
    return !(left == right);
}

struct AssignmentGeneration
{
    std::uint64_t value = 0;
    bool IsValid() const { return value != 0; }
};
inline bool operator==(AssignmentGeneration left, AssignmentGeneration right)
{
    return left.value == right.value;
}
inline bool operator!=(AssignmentGeneration left, AssignmentGeneration right)
{
    return !(left == right);
}

// A MemberBindingGeneration identifies one live actor/session binding for
// a stable roster GUID. It advances on reconnect, AI/session rebind or Map
// transfer when a new actor binding supersedes the previous one.
struct MemberBindingGeneration
{
    std::uint64_t value = 0;
    bool IsValid() const { return value != 0; }
    bool TryAdvance()
    {
        if (value == std::numeric_limits<std::uint64_t>::max())
            return false;
        ++value;
        return true;
    }
};
inline bool operator==(MemberBindingGeneration left, MemberBindingGeneration right)
{ return left.value == right.value; }
inline bool operator!=(MemberBindingGeneration left, MemberBindingGeneration right)
{ return !(left == right); }

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
