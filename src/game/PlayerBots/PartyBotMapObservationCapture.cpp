#include "Common.h"
#include "PartyBotMapObservationCapture.h"
#include "PartyBotFollowMovementCapture.h"
#include "PartyBotSpellActionCorrelationStore.h"
#include "CoreHealObservationCapture.h"
#include "Maps/Map.h"
#include "Maps/InstanceData.h"
#include "Objects/Player.h"
#include "Objects/Creature.h"
#include "Objects/GameObject.h"
#include "Group/Group.h"
#include "World.h"
#include "ObjectAccessor.h"
#include "PlayerBotMgr.h"
#include "CombatBotBaseAI.h"
#include "PartyBotAI.h"
#include "Spell.h"
#include "Spells/SpellAuras.h"
#include "CoreHealObservation.h"
#include "Engine/GroupRaidObservationStore.h"
#include "Engine/EncounterObservationStore.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

namespace PartyBotHost
{
namespace
{
bool CopyDetachedInstanceEncounterSources(
    InstanceData const* instanceData,
    PartyBotEngine::GroupRaid::EncounterInstanceSourceSnapshot& detached)
{
    using namespace PartyBotEngine::GroupRaid;
    detached = EncounterInstanceSourceSnapshot();
    if (!instanceData) return false;
    ::InstanceEncounterSourceSnapshot source;
    if (!instanceData->CopyEncounterSourceSnapshot(source) || !source.IsValid())
        return false;
    switch (source.completeness)
    {
        case ::InstanceEncounterSourceCompleteness::Unknown: return true;
        case ::InstanceEncounterSourceCompleteness::Partial:
            detached.completeness = EncounterInstanceSourceCompleteness::Partial; break;
        case ::InstanceEncounterSourceCompleteness::Complete:
            detached.completeness = EncounterInstanceSourceCompleteness::Complete; break;
        default: return false;
    }
    detached.sourceSetId = source.sourceSetId;
    detached.schemaVersion = source.schemaVersion;
    detached.sources.reserve(source.sources.size());
    for (::InstanceEncounterSourceObservation const& row : source.sources)
    {
        EncounterInstanceSourceObservation copy;
        copy.sourceId = row.sourceId;
        copy.subjectEntry = row.subjectEntry;
        copy.phaseEvidenceAuraSpellId = row.phaseEvidenceAuraSpellId;
        copy.positivePhaseId = row.positivePhaseId;
        copy.progressGroupId = row.progressGroupId;
        copy.progressObserverGroupId = row.progressObserverGroupId;
        copy.progressObserverAuraSpellId = row.progressObserverAuraSpellId;
        switch (row.state)
        {
            case ::InstanceEncounterSourceState::Unknown: copy.state = EncounterInstanceSourceState::Unknown; break;
            case ::InstanceEncounterSourceState::NotStarted: copy.state = EncounterInstanceSourceState::NotStarted; break;
            case ::InstanceEncounterSourceState::InProgress: copy.state = EncounterInstanceSourceState::InProgress; break;
            case ::InstanceEncounterSourceState::Failed: copy.state = EncounterInstanceSourceState::Failed; break;
            case ::InstanceEncounterSourceState::Completed: copy.state = EncounterInstanceSourceState::Completed; break;
            case ::InstanceEncounterSourceState::Special: copy.state = EncounterInstanceSourceState::Special; break;
            default: return false;
        }
        if (!copy.IsValid()) return false;
        detached.sources.push_back(copy);
    }
    if (!detached.IsValid())
    {
        detached = EncounterInstanceSourceSnapshot();
        return false;
    }
    return true;
}

bool CaptureEncounterCreatureAuras(
    Creature* creature, PartyBotEngine::Guid guid,
    PartyBotEngine::GroupRaid::EncounterSubjectObservation& subject)
{
    using namespace PartyBotEngine::GroupRaid;
    if (!creature || !guid)
        return false;
    Unit::SpellAuraHolderMap const& holders = creature->GetSpellAuraHolderMap();
    if (holders.size() > MaxEncounterObservationAurasPerSubject)
        return false;

    std::vector<EncounterAuraObservation> captured;
    captured.reserve(holders.size());
    for (Unit::SpellAuraHolderMap::const_iterator itr = holders.begin();
         itr != holders.end(); ++itr)
    {
        SpellAuraHolder* const holder = itr->second;
        if (!holder || holder->IsDeleted())
            return false;
        EncounterAuraObservation aura;
        aura.spellId = holder->GetId();
        aura.casterGuid = holder->GetCasterGuid().GetRawValue();
        aura.targetGuid = guid;
        std::uint32_t const stackCount = holder->GetStackAmount();
        if (stackCount && stackCount <= 0xffu)
        {
            aura.stackCount = static_cast<std::uint8_t>(stackCount);
            aura.stackCountKnown = true;
        }
        std::int32_t const remainingMs = holder->GetAuraDuration();
        if (remainingMs >= 0)
        {
            aura.remainingMs = static_cast<std::uint32_t>(remainingMs);
            aura.remainingTimeKnown = true;
        }
        if (!aura.IsValidFor(guid))
            return false;
        for (EncounterAuraObservation const& previous : captured)
            if (previous.spellId == aura.spellId &&
                previous.casterGuid == aura.casterGuid)
                return false;
        captured.push_back(aura);
    }
    subject.auras.swap(captured);
    subject.validFields |= EncounterSubjectHasAuras;
    return true;
}

void CaptureGroupPlayerAuras(
    Player* player, PartyBotEngine::Guid guid,
    PartyBotEngine::GroupRaid::MapMemberObservation& member)
{
    using namespace PartyBotEngine::GroupRaid;
    if (!player || !guid)
        return;

    Unit::SpellAuraHolderMap const& holders = player->GetSpellAuraHolderMap();
    std::size_t const captureLimit =
        std::min<std::size_t>(holders.size(), MaxMapMemberAuras);
    std::vector<MapMemberAuraObservation> captured;
    captured.reserve(captureLimit);
    bool complete = holders.size() <= MaxMapMemberAuras;
    std::size_t visited = 0;
    for (Unit::SpellAuraHolderMap::const_iterator itr = holders.begin();
         itr != holders.end(); ++itr)
    {
        if (visited >= MaxMapMemberAuras)
        {
            complete = false;
            break;
        }
        ++visited;
        SpellAuraHolder* const holder = itr->second;
        if (!holder || holder->IsDeleted())
        {
            complete = false;
            continue;
        }

        MapMemberAuraObservation aura;
        aura.spellId = holder->GetId();
        aura.casterGuid = holder->GetCasterGuid().GetRawValue();
        std::uint32_t const stackCount = holder->GetStackAmount();
        if (stackCount && stackCount <= 0xffu)
        {
            aura.stackCount = static_cast<std::uint8_t>(stackCount);
            aura.stackCountKnown = true;
        }
        std::int32_t const remainingMs = holder->GetAuraDuration();
        if (remainingMs >= 0)
        {
            aura.remainingMs = static_cast<std::uint32_t>(remainingMs);
            aura.remainingTimeKnown = true;
        }
        if (!aura.IsValid())
        {
            complete = false;
            continue;
        }

        bool duplicate = false;
        for (MapMemberAuraObservation const& previous : captured)
            if (previous.spellId == aura.spellId &&
                previous.casterGuid == aura.casterGuid)
            {
                duplicate = true;
                break;
            }
        if (duplicate)
        {
            complete = false;
            continue;
        }
        captured.push_back(aura);
    }

    member.auras.swap(captured);
    member.auraCompleteness = complete
        ? ObservationCompleteness::Complete
        : ObservationCompleteness::Partial;
    member.validFields |= MemberFieldAuras;
}

void CaptureEncounterMapCreature(
    Creature* creature, Map* map,
    PartyBotEngine::GroupRaid::MapPartitionIdentity const& partition,
    std::map<PartyBotEngine::Guid,
        PartyBotEngine::GroupRaid::EncounterSubjectObservation>& subjects)
{
    using namespace PartyBotEngine::GroupRaid;
    if (!creature || !map || !creature->IsInWorld() ||
        creature->GetMap() != map ||
        map->GetLifetimeGeneration() != partition.lifetimeGeneration)
        return;
    PartyBotEngine::Guid const guid = creature->GetObjectGuid().GetRawValue();
    std::uint32_t const entry = creature->GetEntry();
    if (!guid || !entry || subjects.find(guid) != subjects.end() ||
        subjects.size() >= MaxEncounterObservationSubjects)
        return;
    EncounterSubjectObservation subject;
    subject.guid = guid;
    subject.entry = entry;
    subject.kind = EncounterSubjectKind::Creature;
    subject.sourcePartition = partition;
    subject.alive = creature->IsAlive()
        ? EncounterFactState::True : EncounterFactState::False;
    std::uint32_t const maxHealth = creature->GetMaxHealth();
    std::uint32_t const health = creature->GetHealth();
    if (maxHealth && health <= maxHealth)
    {
        subject.health = health;
        subject.maxHealth = maxHealth;
        subject.validFields |= EncounterSubjectHasHealth;
    }
    Unit* const victim = creature->GetVictim();
    if (victim)
    {
        PartyBotEngine::Guid const victimGuid =
            victim->GetObjectGuid().GetRawValue();
        if (victimGuid)
        {
            subject.victim.state = EncounterGuidFactState::Present;
            subject.victim.value = victimGuid;
            subject.validFields |= EncounterSubjectHasVictim;
        }
    }
    else
    {
        subject.victim.state = EncounterGuidFactState::None;
        subject.validFields |= EncounterSubjectHasVictim;
    }
    float const x = creature->GetPositionX(), y = creature->GetPositionY();
    float const z = creature->GetPositionZ(), o = creature->GetOrientation();
    if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::isfinite(o))
    {
        subject.position.x = x; subject.position.y = y;
        subject.position.z = z; subject.position.orientation = o;
        subject.validFields |= EncounterSubjectHasPosition;
    }
    // Publish Aura completeness only when the entire bounded list is valid.
    CaptureEncounterCreatureAuras(creature, guid, subject);
    subjects.emplace(guid, std::move(subject));
}

void CaptureEncounterGameObject(
    GameObject* go, Map* map,
    PartyBotEngine::GroupRaid::MapPartitionIdentity const& partition,
    std::map<PartyBotEngine::Guid,
        PartyBotEngine::GroupRaid::EncounterSubjectObservation>& subjects)
{
    using namespace PartyBotEngine::GroupRaid;
    if (!go || !map || !go->IsInWorld() || go->GetMap() != map ||
        map->GetLifetimeGeneration() != partition.lifetimeGeneration)
        return;
    PartyBotEngine::Guid const guid = go->GetObjectGuid().GetRawValue();
    std::uint32_t const entry = go->GetEntry();
    if (!guid || !entry || subjects.find(guid) != subjects.end() ||
        subjects.size() >= MaxEncounterObservationSubjects)
        return;
    EncounterSubjectObservation subject;
    subject.guid = guid; subject.entry = entry;
    subject.kind = EncounterSubjectKind::GameObject;
    subject.sourcePartition = partition;
    subject.gameObjectState.objectType =
        static_cast<std::uint32_t>(go->GetGoType());
    subject.gameObjectState.state =
        static_cast<std::uint32_t>(go->GetGoState());
    subject.gameObjectState.lootState =
        static_cast<std::uint32_t>(go->getLootState());
    subject.gameObjectState.flags = go->GetUInt32Value(GAMEOBJECT_FLAGS);
    subject.gameObjectState.dynamicFlags =
        go->GetUInt32Value(GAMEOBJECT_DYN_FLAGS);
    subject.gameObjectState.spawned = go->isSpawned();
    subject.validFields |= EncounterSubjectHasGameObjectState;
    float const x = go->GetPositionX(), y = go->GetPositionY();
    float const z = go->GetPositionZ(), o = go->GetOrientation();
    if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::isfinite(o))
    {
        subject.position.x = x; subject.position.y = y;
        subject.position.z = z; subject.position.orientation = o;
        subject.validFields |= EncounterSubjectHasPosition;
    }
    subjects.emplace(guid, std::move(subject));
}

void CaptureEncounterCreature(
    Creature* creature,
    Map* map,
    PartyBotEngine::GroupRaid::MapPartitionIdentity const& partition,
    std::map<PartyBotEngine::Guid,
        PartyBotEngine::GroupRaid::EncounterSubjectObservation>& subjects,
    bool& sourceComplete)
{
    using namespace PartyBotEngine::GroupRaid;
    if (!creature || !map)
        return;
    if (!creature->IsInWorld() || creature->GetMap() != map ||
        map->GetLifetimeGeneration() != partition.lifetimeGeneration)
    {
        sourceComplete = false;
        return;
    }

    PartyBotEngine::Guid const guid = creature->GetObjectGuid().GetRawValue();
    if (!guid)
    {
        sourceComplete = false;
        return;
    }
    if (subjects.find(guid) != subjects.end())
        return;
    if (subjects.size() >= MaxEncounterObservationSubjects)
    {
        sourceComplete = false;
        return;
    }

    EncounterSubjectObservation subject;
    subject.guid = guid;
    subject.entry = creature->GetEntry();
    subject.kind = EncounterSubjectKind::Creature;
    subject.sourcePartition = partition;
    if (!subject.entry)
    {
        sourceComplete = false;
        return;
    }

    subject.alive = creature->IsAlive()
        ? EncounterFactState::True : EncounterFactState::False;

    std::uint32_t const maxHealth = creature->GetMaxHealth();
    std::uint32_t const health = creature->GetHealth();
    if (maxHealth && health <= maxHealth)
    {
        subject.health = health;
        subject.maxHealth = maxHealth;
        subject.validFields |= EncounterSubjectHasHealth;
    }
    else
        sourceComplete = false;

    Unit* const victim = creature->GetVictim();
    if (victim)
    {
        PartyBotEngine::Guid const victimGuid = victim->GetObjectGuid().GetRawValue();
        if (victimGuid)
        {
            subject.victim.state = EncounterGuidFactState::Present;
            subject.victim.value = victimGuid;
            subject.validFields |= EncounterSubjectHasVictim;
        }
        else
            sourceComplete = false;
    }
    else
    {
        subject.victim.state = EncounterGuidFactState::None;
        subject.validFields |= EncounterSubjectHasVictim;
    }

    float const x = creature->GetPositionX();
    float const y = creature->GetPositionY();
    float const z = creature->GetPositionZ();
    float const orientation = creature->GetOrientation();
    if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z) &&
        std::isfinite(orientation))
    {
        subject.position.x = x;
        subject.position.y = y;
        subject.position.z = z;
        subject.position.orientation = orientation;
        subject.validFields |= EncounterSubjectHasPosition;
    }
    else
        sourceComplete = false;

    Spell* currentSpell = creature->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    bool channeling = false;
    if (!currentSpell)
    {
        currentSpell = creature->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
        channeling = currentSpell != nullptr;
    }
    if (!currentSpell)
        currentSpell = creature->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL);

    if (currentSpell && currentSpell->m_spellInfo)
    {
        subject.hasCast = EncounterFactState::True;
        subject.cast.spellId = currentSpell->m_spellInfo->Id;
        subject.cast.targetGuid =
            currentSpell->m_targets.getUnitTargetGuid().GetRawValue();
        subject.cast.durationMs = currentSpell->GetCastedTime();
        subject.cast.channeling = channeling;
        subject.validFields |= EncounterSubjectHasCast;
    }
    else if (currentSpell)
        sourceComplete = false;
    else
    {
        subject.hasCast = EncounterFactState::False;
        subject.validFields |= EncounterSubjectHasCast;
    }

    if (!CaptureEncounterCreatureAuras(creature, guid, subject))
        sourceComplete = false;

    subjects.emplace(guid, std::move(subject));
}
}
void ObservePartyBotMapObjectLifecycle(
    MapObjectLifecycleObservation const& observation)
{
    if (!observation.mapLifetimeGeneration || !observation.objectGuid ||
        !observation.entry)
        return;
    using namespace PartyBotEngine::GroupRaid;
    MapPartitionIdentity const partition = {
        observation.mapId, observation.instanceId,
        observation.mapLifetimeGeneration };
    EncounterSubjectKind kind = EncounterSubjectKind::Unknown;
    if (observation.kind == MapRuntimeObjectKind::Creature)
        kind = EncounterSubjectKind::Creature;
    else if (observation.kind == MapRuntimeObjectKind::GameObject)
        kind = EncounterSubjectKind::GameObject;
    else
        return;

    EncounterMapObjectRemovalKind removalKind =
        EncounterMapObjectRemovalKind::Terminal;
    if (observation.removalKind == MapRuntimeObjectRemovalKind::GridUnload)
        removalKind = EncounterMapObjectRemovalKind::GridUnload;
    else if (observation.removalKind != MapRuntimeObjectRemovalKind::Terminal)
        return;

    // Both removal kinds leave the current Map roster. Only Terminal is
    // retained as positive removal evidence; GridUnload is a residency change.
    ObserveEncounterMapObjectLifecycle(
        partition, observation.objectGuid, observation.entry,
        kind, observation.added, removalKind);
    MarkEncounterMapPartitionIncomplete(
        partition, WorldTimer::getMSTime());
}

MapMemberPartitionFrame CapturePartyBotMapMemberPartitionFrame(
    MapUpdateFinishedObservation const& observation)
{
    MapMemberPartitionFrame captured;


    using namespace PartyBotEngine::GroupRaid;

    captured.partition = {
        observation.mapId, observation.instanceId,
        observation.mapLifetimeGeneration };
    captured.sampledAtMs = WorldTimer::getMSTime();
    if (!observation.mapLifetimeGeneration)
        return captured;

    std::map<std::uint32_t, MapMemberPartitionObservation> observationsByGroup;
    std::map<std::uint32_t, EncounterMapPartitionObservation>
        encounterObservationsByGroup;
    std::map<std::uint32_t,
        std::map<PartyBotEngine::Guid, EncounterSubjectObservation>>
        encounterSubjectsByGroup;
    Map* owningMap = nullptr;
    bool instanceSourcesSampled = false;
    EncounterInstanceSourceSnapshot instanceSources;

    // MapRuntimeObserver carries only actor identities. Resolve each Player
    // inside the Host on the owning Map thread and fence it to this exact
    // Map lifetime before reading Group, Spell, Aura or threat facts.
    for (std::uint64_t const playerGuid : observation.playerGuids)
    {
        if (!playerGuid)
            continue;
        Player* const player =
            sObjectAccessor.FindPlayer(ObjectGuid(playerGuid));
        if (!player || !player->IsInWorld())
            continue;
        Map* const map = player->GetMap();
        if (!map || map->GetId() != observation.mapId ||
            map->GetInstanceId() != observation.instanceId ||
            map->GetLifetimeGeneration() !=
                observation.mapLifetimeGeneration)
            continue;

        if (!owningMap)
            owningMap = map;
        else if (owningMap != map)
            continue;

        // Read the instance script only on its owning Map worker, once per update.
        if (!instanceSourcesSampled)
        {
            instanceSourcesSampled = true;
            CopyDetachedInstanceEncounterSources(map->GetInstanceData(), instanceSources);
        }

        Group* const group = player->GetGroup();
        if (!group || group->isBGGroup() || !group->GetId() ||
            !group->GetLifetimeGeneration())
            continue;

        GroupIdentity const identity = {
            group->GetId(), group->GetLifetimeGeneration() };
        GroupRosterCursor roster;
        if (!PartyBotEngine::GroupRaid::CopyCurrentCompleteGroupRoster(identity, roster))
            continue;

        MapMemberPartitionObservation& local = observationsByGroup[group->GetId()];
        EncounterMapPartitionObservation& encounterLocal =
            encounterObservationsByGroup[group->GetId()];
        if (!local.group.IsValid())
        {
            local.group = identity;
            local.membership = roster.membership;
            local.partition = captured.partition;
            local.sampledAtMs = captured.sampledAtMs;
            local.completeness = ObservationCompleteness::Complete;

            encounterLocal.group = identity;
            encounterLocal.membership = roster.membership;
            encounterLocal.partition = captured.partition;
            encounterLocal.sampledAtMs = captured.sampledAtMs;
            // The current source scope is the Group-member combat-reference
            // closure, not every encounter creature or GameObject on the Map.
            // Positive facts are useful, but absence cannot be certified yet.
            encounterLocal.completeness = ObservationCompleteness::Partial;
            encounterLocal.activity = EncounterMapActivityState::Unknown;
            encounterLocal.activityAuthoritative = false;
            encounterLocal.instanceSources = instanceSources;

            // The instance script is the only allowed negative lifecycle source.
            // Its default IsEncounterInProgress() implementation returns false,
            // so a script must explicitly opt in before that value is meaningful.
            InstanceData const* const instanceData = map->GetInstanceData();
            if (instanceData &&
                instanceData->HasAuthoritativeEncounterActivity())
            {
                encounterLocal.activity =
                    instanceData->IsEncounterInProgress()
                        ? EncounterMapActivityState::Active
                        : EncounterMapActivityState::Inactive;
                encounterLocal.activityAuthoritative = true;
            }
        }
        else if (local.group != identity || local.membership != roster.membership)
        {
            // Never merge rows from different Group lifetimes or roster frames.
            local.completeness = ObservationCompleteness::Unknown;
            local.members.clear();
            encounterLocal.completeness = ObservationCompleteness::Unknown;
            encounterLocal.activity = EncounterMapActivityState::Unknown;
            encounterLocal.activityAuthoritative = false;
            encounterLocal.instanceSources = EncounterInstanceSourceSnapshot();
            encounterLocal.subjects.clear();
            encounterSubjectsByGroup[group->GetId()].clear();
            continue;
        }

        PartyBotEngine::Guid const memberGuid = player->GetObjectGuid().GetRawValue();
        auto const rosterMember = std::lower_bound(
            roster.members.begin(), roster.members.end(), memberGuid,
            [](GroupRosterMember const& member, PartyBotEngine::Guid guid)
            { return member.guid < guid; });
        if (rosterMember == roster.members.end() || rosterMember->guid != memberGuid)
        {
            local.completeness = ObservationCompleteness::Partial;
            encounterLocal.completeness = ObservationCompleteness::Partial;
            continue;
        }

        std::uint64_t const bindingGeneration = player->GetMapBindingGeneration();
        if (!bindingGeneration)
        {
            local.completeness = ObservationCompleteness::Partial;
            continue;
        }

        MapMemberObservation member;
        member.memberGuid = memberGuid;
        member.bindingGeneration.value = bindingGeneration;

        // Aura values are copied on this exact owning Map thread. A bounded
        // Partial list retains positive facts but never implies absence.
        CaptureGroupPlayerAuras(player, memberGuid, member);

        // Class/role facts are copied locally. Only a Bot in the authoritative
        // roster can become a healer candidate; Human healer casts still
        // contribute through the separate in-flight Heal value below.
        member.classId = player->GetClass();
        if (rosterMember->participantKind == GroupParticipantKind::Bot)
        {
            bool const supportedHealerClass =
                member.classId == CLASS_PRIEST ||
                member.classId == CLASS_PALADIN ||
                member.classId == CLASS_SHAMAN ||
                member.classId == CLASS_DRUID;
            CombatBotBaseAI* const combatAI =
                dynamic_cast<CombatBotBaseAI*>(player->AI());
            member.isHealerBot = supportedHealerClass && combatAI &&
                combatAI->GetRole() == ROLE_HEALER;
        }
        member.validFields |= MemberFieldHealerIdentity;
        // Spell profiles are capability claims, not generic Player facts.
        // Publish them only when the complete Group roster identifies this
        // actor as a healer Bot; legacy/incomplete test rosters may omit the
        // participant kind and must not accidentally advertise Bot profiles.
        if (member.isHealerBot)
            PartyBotHost::CaptureCoreDirectHealSpellProfiles(
                player, member.directHealSpellProfiles);
        member.validFields |= MemberFieldHealSpellProfiles;
        if (rosterMember->participantKind == GroupParticipantKind::Bot)
        {
            PartyBotHost::CaptureCoreEncounterCapabilities(player, member.encounterCapabilities);
            if (!member.encounterCapabilities.IsEmpty()) member.validFields |= MemberFieldEncounterCapabilities;
        }

        std::uint32_t const maxHealth = player->GetMaxHealth();
        std::uint32_t const health = player->GetHealth();
        if (maxHealth && health <= maxHealth)
        {
            member.health = health;
            member.maxHealth = maxHealth;
            member.power = player->GetPower(player->GetPowerType());
            member.maxPower = player->GetMaxPower(player->GetPowerType());
            member.validFields |= MemberFieldHealthResources;
        }

        // Reuse the exact conservative HoT/absorb projection used by the
        // existing local HealerPolicy. Only guaranteed HoT lower bounds and
        // audited all-school absorb pools become Group-wide value credit.
        PartyBotHost::CaptureCoreIncomingHealCredits(
            player, map, member.periodicHealRemainingAmount,
            member.allSchoolAbsorbRemainingAmount);
        member.validFields |= MemberFieldIncomingHealCredit;

        float const x = player->GetPositionX();
        float const y = player->GetPositionY();
        float const z = player->GetPositionZ();
        float const orientation = player->GetOrientation();
        if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z) &&
            std::isfinite(orientation))
        {
            member.x = x;
            member.y = y;
            member.z = z;
            member.orientation = orientation;
            member.validFields |= MemberFieldPosition;
        }

        member.alive = player->IsAlive();
        member.inCombat = player->IsInCombat();
        member.validFields |= MemberFieldCombat;

        // Positive live combat evidence is retained even if a later optional
        // field (for example a partially initialized Spell) is unavailable.
        Unit* const victim = player->GetVictim();
        if (member.inCombat || victim || !player->GetAttackers().empty())
            encounterLocal.activity = EncounterMapActivityState::Active;
        member.victimGuid = victim ? victim->GetObjectGuid().GetRawValue() : 0;
        member.validFields |= MemberFieldTarget;

        Spell* currentSpell = player->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!currentSpell)
            currentSpell = player->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
        if (!currentSpell)
            currentSpell = player->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL);
        if (currentSpell)
        {
            if (!currentSpell->m_spellInfo)
            {
                local.completeness = ObservationCompleteness::Partial;
                encounterLocal.completeness = ObservationCompleteness::Partial;
                continue;
            }
            member.currentSpellId = currentSpell->m_spellInfo->Id;
            member.currentSpellState = static_cast<std::uint32_t>(currentSpell->getState());

            // Estimate only supported direct heals against a live same-Map
            // Group Player. Unsupported shapes remain zero/Unknown credit.
            Unit* const healTarget = currentSpell->m_targets.getUnitTarget();
            if (healTarget && healTarget->IsInWorld() &&
                healTarget->GetTypeId() == TYPEID_PLAYER &&
                healTarget->GetMap() == map &&
                healTarget->GetMapId() == map->GetId() &&
                healTarget->GetInstanceId() == map->GetInstanceId() &&
                group->IsMember(healTarget->GetObjectGuid()) &&
                healTarget->GetObjectGuid().GetRawValue() ==
                    currentSpell->m_targets.getUnitTargetGuid().GetRawValue())
            {
                std::uint32_t const healAmount =
                    PartyBotHost::CoreHealObservation::EstimateInFlightDirectHeal(
                        currentSpell, healTarget);
                if (healAmount)
                {
                    member.inFlightHealTargetGuid =
                        healTarget->GetObjectGuid().GetRawValue();
                    member.inFlightHealSpellId = currentSpell->m_spellInfo->Id;
                    member.inFlightHealAmount = healAmount;
                    member.inFlightHealRemainingCastMs =
                        currentSpell->GetCastedTime();
                    // Spell owns only gameplay state. Bot action identity
                    // is joined from the bridge registry by typed SpellRuntimeId
                    // and the exact owning Map/actor binding.
                    PartyBotEngine::SpellActionCorrelation correlation;
                    if (PartyBotEngine::CopyPartyBotSpellActionCorrelation(
                            currentSpell->GetRuntimeIdentityGeneration(),
                            player->GetObjectGuid().GetRawValue(),
                            map->GetId(), map->GetInstanceId(),
                            map->GetLifetimeGeneration(), correlation) &&
                        correlation.spellId == member.inFlightHealSpellId &&
                        correlation.targetGuid == member.inFlightHealTargetGuid)
                    {
                        member.inFlightHealActionId = correlation.actionId;
                        member.inFlightHealEngineAction =
                            correlation.engineAction &&
                            correlation.actionId != 0;
                    }
                }
            }
        }
        member.validFields |= MemberFieldCurrentSpell | MemberFieldInFlightHeal;

        if (!member.IsValid())
        {
            local.completeness = ObservationCompleteness::Partial;
            encounterLocal.completeness = ObservationCompleteness::Partial;
            continue;
        }

        // Seed positive subjects from current Group member combat references.
        // Lifecycle-tracked Map objects are merged once after all Players have
        // been sampled; no repeated Map-wide scan occurs.
        bool encounterSourceComplete = true;
        std::map<PartyBotEngine::Guid, EncounterSubjectObservation>&
            encounterSubjects = encounterSubjectsByGroup[group->GetId()];

        if (Unit* const currentVictim = player->GetVictim())
            CaptureEncounterCreature(
                currentVictim->ToCreature(), map, captured.partition,
                encounterSubjects, encounterSourceComplete);

        Unit::AttackerSet const& attackers = player->GetAttackers();
        for (Unit* attacker : attackers)
        {
            if (!attacker || !attacker->IsInWorld() ||
                attacker->GetMap() != map)
            {
                encounterSourceComplete = false;
                continue;
            }
            CaptureEncounterCreature(
                attacker->ToCreature(), map, captured.partition,
                encounterSubjects, encounterSourceComplete);
        }

        if (!encounterSourceComplete)
            encounterLocal.completeness = ObservationCompleteness::Partial;

        local.members.push_back(std::move(member));
    }

    std::vector<EncounterMapObjectIdentity> mapObjects;
    bool mapObjectRosterTruncated = false;
    bool const haveMapObjectRoster = owningMap &&
        CopyEncounterMapObjectRoster(
            captured.partition, mapObjects, mapObjectRosterTruncated);
    if (haveMapObjectRoster)
    {
        for (auto& groupSubjects : encounterSubjectsByGroup)
        {
            std::map<PartyBotEngine::Guid, EncounterSubjectObservation>& subjects =
                groupSubjects.second;
            for (EncounterMapObjectIdentity const& object : mapObjects)
            {
                if (object.kind == EncounterSubjectKind::Creature)
                    CaptureEncounterMapCreature(
                        owningMap->GetCreature(ObjectGuid(object.guid)),
                        owningMap, captured.partition, subjects);
                else if (object.kind == EncounterSubjectKind::GameObject)
                    CaptureEncounterGameObject(
                        owningMap->GetGameObject(ObjectGuid(object.guid)),
                        owningMap, captured.partition, subjects);
            }
        }
    }
    (void)mapObjectRosterTruncated;

    std::vector<EncounterMapObjectIdentity> mapObjectRemovals;
    bool mapObjectRemovalsTruncated = false;
    bool const haveMapObjectRemovals = owningMap &&
        CopyEncounterMapObjectRemovalRoster(
            captured.partition, mapObjectRemovals, mapObjectRemovalsTruncated);

    captured.observations.reserve(observationsByGroup.size());
    for (auto& entry : observationsByGroup)
        captured.observations.push_back(std::move(entry.second));

    captured.encounterObservations.reserve(encounterObservationsByGroup.size());
    for (auto& entry : encounterObservationsByGroup)
    {
        EncounterMapPartitionObservation& encounter = entry.second;
        auto const memberFrame = observationsByGroup.find(entry.first);
        if (memberFrame == observationsByGroup.end() ||
            memberFrame->second.completeness != ObservationCompleteness::Complete)
        {
            if (encounter.completeness == ObservationCompleteness::Complete)
                encounter.completeness = ObservationCompleteness::Partial;
        }

        auto const subjects = encounterSubjectsByGroup.find(entry.first);
        if (subjects != encounterSubjectsByGroup.end())
        {
            encounter.subjects.reserve(subjects->second.size());
            for (auto const& subject : subjects->second)
                encounter.subjects.push_back(subject.second);
        }
        if (haveMapObjectRemovals)
            encounter.removedObjects = mapObjectRemovals;
        encounter.removedObjectsTruncated = mapObjectRemovalsTruncated;
        captured.encounterObservations.push_back(std::move(encounter));
    }

    return captured;

}

bool CopyPartyBotFollowMovementObservation(
    Player& player, std::uint64_t& targetGuid, std::uint8_t& formationSlot)
{
    targetGuid = 0;
    formationSlot = 0xff;
    PartyBotAI* const botAI = dynamic_cast<PartyBotAI*>(player.AI());
    return botAI && botAI->CopyFollowMovementObservation(
        targetGuid, formationSlot);
}
} // namespace PartyBotHost
