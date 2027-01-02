#ifndef MANGOS_PARTYBOT_GROUP_RAID_MAP_PARTITION_IDENTITY_H
#define MANGOS_PARTYBOT_GROUP_RAID_MAP_PARTITION_IDENTITY_H

#include <cstdint>

namespace PartyBotEngine {
namespace GroupRaid {

// One concrete Map object/instance lifetime. The generation distinguishes a
// newly created Map object that reuses the same (mapId, instanceId) pair.
struct MapPartitionIdentity
{
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint64_t lifetimeGeneration = 0;

    bool IsValid() const { return lifetimeGeneration != 0; }
};

inline bool operator==(MapPartitionIdentity const& left,
                       MapPartitionIdentity const& right)
{
    return left.mapId == right.mapId &&
        left.instanceId == right.instanceId &&
        left.lifetimeGeneration == right.lifetimeGeneration;
}

inline bool operator!=(MapPartitionIdentity const& left,
                       MapPartitionIdentity const& right)
{
    return !(left == right);
}

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
