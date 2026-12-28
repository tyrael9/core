#ifndef MANGOS_PARTYBOT_PARTY_SNAPSHOT_BUILDER_H
#define MANGOS_PARTYBOT_PARTY_SNAPSHOT_BUILDER_H

#include "Engine/GroupRaidContract.h"
#include "Engine/PartySnapshot.h"
#include <cstdint>
#include <memory>
#include <vector>

class Map;
class Player;
namespace PartyBotEngine { class PartyCoordinator; }

namespace PartyBotHost
{
// Core-facing snapshot capture lives in the host adapter, not the policy module.
// All calls must run on the owning Map thread and immediately copy to value data.
void CaptureCoreIncomingHealCredits(
    Player* member, Map* map,
    std::uint32_t& periodicHealRemainingAmount,
    std::uint32_t& allSchoolAbsorbRemainingAmount);
void CaptureCoreDirectHealSpellProfiles(
    Player* member,
    std::vector<PartyBotEngine::GroupRaid::MapMemberDirectHealSpellProfile>& profiles);

class PartySnapshotBuilder
{
public:
    static PartyBotEngine::PartySnapshot const* GetOrBuild(
        Player* bot,
        std::shared_ptr<PartyBotEngine::PartyCoordinator> const& expectedCoordinator,
        std::uint32_t groupId, std::uint32_t mapId,
        std::uint32_t instanceId, std::uint32_t nowMs,
        std::uint32_t maxAgeMs);

private:
    static bool Build(Player* bot, PartyBotEngine::PartySnapshot& snapshot,
                      std::uint32_t epoch, std::uint32_t nowMs);
};
}

#endif
