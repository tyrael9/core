#ifndef MANGOS_PARTYBOT_CORE_HEAL_OBSERVATION_CAPTURE_H
#define MANGOS_PARTYBOT_CORE_HEAL_OBSERVATION_CAPTURE_H

#include "Engine/GroupRaidContract.h"
#include <cstdint>
#include <vector>

class Map;
class Player;

namespace PartyBotHost
{
// Shared narrow Host declarations for Core-backed Heal value capture.
// Implementations remain in the owning-Map PartySnapshotBuilder.cpp TU;
// callers must execute on the owning Map thread and copy only value data.
void CaptureCoreIncomingHealCredits(
    Player* member, Map* map,
    std::uint32_t& periodicHealRemainingAmount,
    std::uint32_t& allSchoolAbsorbRemainingAmount);
void CaptureCoreDirectHealSpellProfiles(
    Player* member,
    std::vector<PartyBotEngine::GroupRaid::MapMemberDirectHealSpellProfile>& profiles);
void CaptureCoreEncounterCapabilities(Player* member,
    PartyBotEngine::GroupRaid::MapMemberEncounterCapabilities& capabilities);
}

#endif
