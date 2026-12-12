#ifndef MANGOS_PARTYBOT_PARTY_SNAPSHOT_BUILDER_H
#define MANGOS_PARTYBOT_PARTY_SNAPSHOT_BUILDER_H
#include "PartyCoordinator.h"
class Player;
class Map;
namespace PartyBotEngine {
// Captures the same conservative, Map-local HoT and all-school absorb credit
// used by PartySnapshotBuilder. Must be called on the target's owning Map thread.
void CaptureCoreIncomingHealCredits(
    Player* member, Map* map,
    std::uint32_t& periodicHealRemainingAmount,
    std::uint32_t& allSchoolAbsorbRemainingAmount);
void CaptureCoreDirectHealSpellProfiles(
    Player* member,
    std::vector<GroupRaid::MapMemberDirectHealSpellProfile>& profiles);

class PartySnapshotBuilder {
public:
    // Returns a cached snapshot when it is within maxAgeMs, otherwise rebuilds it.
    // The caller must retain the coordinator and use this only on its owning map thread.
    static PartySnapshot const* GetOrBuild(Player* bot, PartyCoordinator& coordinator,
                                           std::uint32_t nowMs, std::uint32_t maxAgeMs);
private:
    static bool Build(Player* bot, PartySnapshot& snapshot,
                      std::uint32_t epoch, std::uint32_t nowMs);
};
}
#endif
