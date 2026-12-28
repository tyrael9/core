#ifndef MANGOS_PARTYBOT_PARTY_SNAPSHOT_BUILDER_H
#define MANGOS_PARTYBOT_PARTY_SNAPSHOT_BUILDER_H

#include "Engine/GroupRaidContract.h"
#include "Engine/PartySnapshot.h"
#include <cstdint>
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
    // Production entry: route snapshot state by immutable shard incarnation and
    // exact Group/Map/instance identity; no Coordinator object crosses this boundary.
    static PartyBotEngine::PartySnapshot const* GetOrBuild(
        Player* bot, std::uint64_t coordinatorIncarnationId,
        std::uint32_t groupId, std::uint32_t mapId,
        std::uint32_t instanceId, std::uint32_t nowMs,
        std::uint32_t maxAgeMs);
    // Legacy simulator entry: isolated unregistered fixtures may provide their
    // private Coordinator directly. Production PartyBotAI must not use this path.
    static PartyBotEngine::PartySnapshot const* GetOrBuild(
        Player* bot, PartyBotEngine::PartyCoordinator& coordinator,
        std::uint32_t groupId, std::uint32_t mapId,
        std::uint32_t instanceId, std::uint32_t nowMs,
        std::uint32_t maxAgeMs);
    // Simulator convenience: derive the same key from the live actor's Group/Map.
    static PartyBotEngine::PartySnapshot const* GetOrBuild(
        Player* bot, PartyBotEngine::PartyCoordinator& coordinator,
        std::uint32_t nowMs, std::uint32_t maxAgeMs);

private:
    static PartyBotEngine::PartySnapshot const* GetOrBuildInternal(
        Player* bot, PartyBotEngine::PartyCoordinator* legacyCoordinator,
        std::uint64_t coordinatorIncarnationId,
        std::uint32_t groupId, std::uint32_t mapId,
        std::uint32_t instanceId, std::uint32_t nowMs,
        std::uint32_t maxAgeMs);
    static bool Build(Player* bot, PartyBotEngine::PartySnapshot& snapshot,
                      std::uint32_t epoch, std::uint32_t nowMs);
};
}

#endif
