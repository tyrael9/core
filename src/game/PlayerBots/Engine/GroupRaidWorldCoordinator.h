#ifndef MANGOS_PARTYBOT_GROUP_RAID_WORLD_COORDINATOR_H
#define MANGOS_PARTYBOT_GROUP_RAID_WORLD_COORDINATOR_H

#include <cstdint>

namespace PartyBotEngine
{
namespace GroupRaid
{

// Runs once on the World thread after all Map workers have joined. The caller
// supplies detached clock values; this module owns Group/Raid reduction,
// candidate production and process-wide assignment arbitration.
void ProcessGroupRaidWorldFrame(
    std::uint32_t observationSampledAtMs,
    std::uint32_t arbitrationNowMs);

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
