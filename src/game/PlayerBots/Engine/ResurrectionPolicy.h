#ifndef MANGOS_PARTYBOT_RESURRECTION_POLICY_H
#define MANGOS_PARTYBOT_RESURRECTION_POLICY_H
#include "PartySnapshot.h"
#include <cmath>
namespace PartyBotEngine
{
inline bool IsResurrectionHealerClass(std::uint8_t classId)
{
    switch (classId) {
        case 2: case 5: case 7: case 11: return true;
        default: return false;
    }
}
inline bool HasCompleteResurrectionGroupObservation(
    PartySnapshot const& snapshot, Guid botGuid)
{
    using namespace GroupRaid;
    if (!botGuid || !snapshot.hasCompleteGroupRoster ||
        !snapshot.hasGroupRaidObservation || !snapshot.groupIdentity.IsValid() ||
        snapshot.groupIdentity.coreGroupId != snapshot.groupId ||
        !snapshot.groupRoster.initialized || !snapshot.groupRoster.hasCompleteRoster ||
        snapshot.groupRoster.group != snapshot.groupIdentity ||
        snapshot.groupRoster.completeness != ObservationCompleteness::Complete ||
        !snapshot.groupRoster.membership.IsValid() || snapshot.groupRoster.members.empty() ||
        snapshot.groupRaidObservation.group != snapshot.groupIdentity ||
        snapshot.groupRaidObservation.membership != snapshot.groupRoster.membership ||
        !snapshot.groupRaidObservation.epoch.IsValid() ||
        snapshot.groupRaidObservation.rosterType != snapshot.groupRoster.rosterType ||
        snapshot.groupRaidObservation.completeness != ObservationCompleteness::Complete ||
        snapshot.groupRaidObservation.issues != GroupRaidIssueNone ||
        snapshot.groupRaidObservation.members.size() != snapshot.groupRoster.members.size())
        return false;
    bool foundBot = false;
    for (std::size_t i = 0; i < snapshot.groupRoster.members.size(); ++i) {
        GroupRosterMember const& rosterMember = snapshot.groupRoster.members[i];
        GroupRaidObservationMember const& observed = snapshot.groupRaidObservation.members[i];
        if (!rosterMember.guid || observed.rosterMember.guid != rosterMember.guid ||
            !observed.partition.IsValid() || !observed.hasMapObservation ||
            observed.completeness != ObservationCompleteness::Complete ||
            !observed.mapObservation.IsValid() ||
            observed.mapObservation.memberGuid != rosterMember.guid ||
            !observed.mapObservation.classId ||
            (observed.mapObservation.validFields &
                (MemberFieldCombat | MemberFieldHealerIdentity)) !=
                (MemberFieldCombat | MemberFieldHealerIdentity))
            return false;
        if (rosterMember.guid == botGuid) {
            if (observed.partition.mapId != snapshot.mapId ||
                observed.partition.instanceId != snapshot.instanceId)
                return false;
            foundBot = true;
        }
    }
    return foundBot;
}
// Released ghosts retain the legacy DEAD fast path. Corpses require one
// complete Group/Raid observation, no other member in combat, no living healer,
// and a nearby living non-healer on the corpse's exact Map/instance.
inline bool ShouldAutoResurrectSelf(
    PartySnapshot const& snapshot, PartyMemberSnapshot const& bot)
{
    if (!bot.guid || !bot.online || bot.alive) return false;
    if (bot.deathState == PartyMemberDeathState::ReleasedGhost) return true;
    if (bot.deathState != PartyMemberDeathState::Corpse ||
        bot.mapId != snapshot.mapId || bot.instanceId != snapshot.instanceId ||
        !std::isfinite(bot.x) || !std::isfinite(bot.y) || !std::isfinite(bot.z) ||
        !HasCompleteResurrectionGroupObservation(snapshot, bot.guid))
        return false;
    bool alivePlayerNearby = false;
    for (GroupRaid::GroupRaidObservationMember const& member :
         snapshot.groupRaidObservation.members) {
        GroupRaid::MapMemberObservation const& mapMember = member.mapObservation;
        if (mapMember.memberGuid == bot.guid) continue;
        if (mapMember.inCombat) return false;
        if (!mapMember.alive) continue;
        if (IsResurrectionHealerClass(mapMember.classId)) return false;
        if (member.partition.mapId != snapshot.mapId ||
            member.partition.instanceId != snapshot.instanceId)
            continue;
        if (!(mapMember.validFields & GroupRaid::MemberFieldPosition)) return false;
        float const dx = mapMember.x - bot.x;
        float const dy = mapMember.y - bot.y;
        float const dz = mapMember.z - bot.z;
        if (dx * dx + dy * dy + dz * dz <= 225.0f) alivePlayerNearby = true;
    }
    return alivePlayerNearby;
}
} // namespace PartyBotEngine
#endif
