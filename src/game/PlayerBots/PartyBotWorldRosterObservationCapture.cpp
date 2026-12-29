#include "Common.h"
#include "PartyBotWorldRosterObservationCapture.h"
#include "Group/Group.h"
#include "ObjectMgr.h"
#include "PlayerBotMgr.h"
#include <utility>

namespace PartyBotHost
{
std::vector<PartyBotEngine::GroupRaid::GroupRosterObservation>
CapturePartyBotWorldRosterObservationFrame(std::uint32_t sampledAtMs)
{
    using namespace PartyBotEngine::GroupRaid;

    std::vector<GroupRosterObservation> groupRosterFrame;
    for (auto groupItr = sObjectMgr.GetGroupMapBegin();
         groupItr != sObjectMgr.GetGroupMapEnd(); ++groupItr)
    {
        Group* const group = groupItr->second;
        if (!group || group->isBGGroup() || !group->GetId() ||
            !group->GetLifetimeGeneration())
            continue;

        GroupRosterObservation observation;
        observation.group.coreGroupId = group->GetId();
        observation.group.generation = group->GetLifetimeGeneration();
        observation.sampledAtMs = sampledAtMs;
        observation.completeness = ObservationCompleteness::Complete;
        observation.rosterType = group->isRaidGroup()
            ? GroupRosterType::Raid
            : GroupRosterType::Party;
        observation.members.reserve(group->GetMembersCount());

        for (Group::MemberSlotList::const_iterator member =
                 group->GetMemberSlots().begin();
             member != group->GetMemberSlots().end(); ++member)
        {
            GroupRosterMember value;
            value.guid = member->guid.GetRawValue();
            value.name = member->name;
            value.subgroup = member->group;
            value.assistant = member->assistant;
            // PlayerBotMgr retains authoritative Bot identities, including offline Bots.
            if (sPlayerBotMgr.IsPermanentBot(member->guid.GetCounter()))
            {
                value.participantKind = GroupParticipantKind::Bot;
                value.participantProvenance =
                    GroupParticipantProvenance::PlayerBotRegistry;
            }
            else
            {
                value.participantKind = GroupParticipantKind::Human;
                value.participantProvenance =
                    GroupParticipantProvenance::CharacterCache;
            }
            observation.members.push_back(std::move(value));
        }

        groupRosterFrame.push_back(std::move(observation));
    }

    return groupRosterFrame;
}
} // namespace PartyBotHost
