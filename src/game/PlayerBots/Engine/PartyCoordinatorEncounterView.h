#ifndef MANGOS_PARTYBOT_PARTY_COORDINATOR_ENCOUNTER_VIEW_H
#define MANGOS_PARTYBOT_PARTY_COORDINATOR_ENCOUNTER_VIEW_H
#include <cstdint>
namespace PartyBotEngine
{
// Immutable, detached encounter identity captured for one synchronous
// DecisionContext. An inactive view is always all-zero with active=false.
struct PartyCoordinatorEncounterView
{
    std::uint64_t encounterId = 0;
    std::uint32_t groupId = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint32_t elapsedMs = 0;
    bool active = false;
};
}
#endif
