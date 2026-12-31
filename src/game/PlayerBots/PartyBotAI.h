/*
* This program is free software; you can redistribute it and/or modify
* it under the terms of the GNU General Public License as published by
* the Free Software Foundation; either version 2 of the License, or
* (at your option) any later version.
*
* This program is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
* GNU General Public License for more details.
*
* You should have received a copy of the GNU General Public License
* along with this program; if not, write to the Free Software
* Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
*/

#ifndef MANGOS_PARTYBOTAI_H
#define MANGOS_PARTYBOTAI_H

#include "CombatBotBaseAI.h"
#include "Engine/DecisionTraceEvents.h"
#include "Engine/DecisionTrace.h"
#include "Engine/PartyCoordinatorLease.h"
#include "Engine/PartyBotEngine.h"
#include "Engine/BotBehaviorState.h"
#include "Engine/CoreCommandRuntime.h"
#include <map>
#include <memory>
#include <tuple>

enum RaidTargetIcon : uint8;

namespace PartyBotEngine
{
class ThreatReservationTerminalListener;
class HealReservationTerminalListener;
class ControlReservationTerminalListener;
}

class PartyBotAI : public CombatBotBaseAI, public PartyBotEngine::EngineActionObserver,
                   public PartyBotEngine::CoreCommandRuntime
{
public:

    struct PendingCastTraceCorrelation
    {
        uint64 actionId = 0;
        uint64 encounterId = 0;
        uint64 targetGuid = 0;
        uint32 spellId = 0;
        bool spellBound = false;
        uint64 coordinatorIncarnationId = 0;
        uint32 groupId = 0;
        uint32 mapId = 0;
        uint32 instanceId = 0;
        uint64 mapBindingGeneration = 0;
        uint32 elapsedAtPrepareMs = 0;
        uint32 preparedAtMs = 0;
    };

    PartyBotAI(Player* pLeader, Player* pClone, CombatBotRoles role, uint8 race, uint8 class_, uint8 level, uint32 mapId, uint32 instanceId, float x, float y, float z, float o)
        : CombatBotBaseAI(), m_race(race), m_class(class_), m_level(level), m_mapId(mapId), m_instanceId(instanceId), m_x(x), m_y(y), m_z(z), m_o(o)
    {
        InitializeDecisionTraceOutput();
        m_role = role;
        m_leaderGuid = pLeader->GetObjectGuid();
        m_cloneGuid = pClone ? pClone->GetObjectGuid() : ObjectGuid();
        m_updateTimer.Reset(2000);
    }
    PartyBotAI(Player* pLeader, uint32 mapId, uint32 instanceId, float x, float y, float z, float o)
        : CombatBotBaseAI(), m_mapId(mapId), m_instanceId(instanceId), m_x(x), m_y(y), m_z(z), m_o(o)
    {
        InitializeDecisionTraceOutput();
        m_role = ROLE_INVALID;
        m_leaderGuid = pLeader->GetObjectGuid();
        m_updateTimer.Reset(2000);
    }

    void InitializeDecisionTraceOutput();
    void BeginDecisionTraceTick();

    bool OnSessionLoaded(PlayerBotEntry* entry, WorldSession* sess) final;
    void OnPlayerLogin() final;
    void UpdateAI(uint32 const diff) final;
    void OnPacketReceived(WorldPacket const* packet) final;

    void CloneFromPlayer(Player const* pPlayer);
    void AddToPlayerGroup();

    bool CanTryToCastSpell(Unit const* pTarget, SpellEntry const* pSpellEntry) const final;
    void TraceDecision(char const* event, Unit const* pTarget, SpellEntry const* pSpellEntry,
                       char const* reason, uint32 detail = 0) const final;
    uint64 OnSpellCastPreparing(uint32 spellId, uint64 coreTargetGuid,
                                uint64& encounterId, uint64& traceTargetGuid,
                                bool& engineAction);
    void OnSpellCastFinished(uint64 actionId, uint64 encounterId,
                             uint32 spellId, uint64 targetGuid,
                             bool success, bool interrupted, bool engineAction,
                             bool hasTargetMissCondition, uint8 targetMissCondition);
    void CapturePendingCastTraceCorrelation(PendingCastTraceCorrelation& correlation);
    void ClearPendingCastTraceCorrelation(uint64 actionId = 0, uint64 encounterId = 0,
                                          bool engineAction = false) const;
    PartyBotEngine::ItemUseId OnItemUsePreparing(uint64 itemGuid, uint32 itemEntry, uint32 itemCount,
        uint8 bagIndex, uint8 itemSlot, uint8 requestedSpellSlot);
    PartyBotEngine::ItemUseChildId OnItemUseChildPreparing(PartyBotEngine::ItemUseId itemUseId, uint8 slotIndex,
        uint32 spellId, bool triggered);
    void OnItemUseSlotSkipped(PartyBotEngine::ItemUseId itemUseId, uint8 slotIndex);
    void OnItemUseDispatchComplete(PartyBotEngine::ItemUseId itemUseId);
    void OnItemUseChildFinished(PartyBotEngine::ItemUseId itemUseId, PartyBotEngine::ItemUseChildId childId,
        uint32 spellId, bool success, bool interrupted);
    void OnItemUseMutation(PartyBotEngine::ItemUseId itemUseId, PartyBotEngine::ItemUseChildId childId, uint64 itemGuid,
        uint32 itemEntry, uint8 kind, uint8 phase, uint8 slotIndex,
        uint32 beforeCount, uint32 afterCount, int32 beforeCharges,
        int32 afterCharges, bool itemExistsAfter);
    bool BindPointMovementRequest(
        PartyBotEngine::CoreCommandMovePointIdentity const& identity,
        std::uint64_t requestIdentity) final;
    void CancelPointMovementRequest(std::uint64_t requestIdentity) final;
    bool OwnsPointMovementRequest(
        PartyBotEngine::CoreCommandPointMovementIdentity const& identity) const final;
    PartyBotEngine::CoreCommandResult InspectDismountForCombat(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid targetGuid) const final;
    PartyBotEngine::CoreCommandResult StartDismountForCombat(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid targetGuid) final;
    PartyBotEngine::CoreCommandResult InspectMovePoint(
        PartyBotEngine::CoreCommandMovePointIdentity const& identity) const final;
    PartyBotEngine::CoreCommandResult StartMovePoint(
        PartyBotEngine::CoreCommandMovePointIdentity const& identity) final;

    PartyBotEngine::CoreCommandResult InspectStopPointMovement(
        PartyBotEngine::CoreCommandPointMovementIdentity const& identity) const final;
    PartyBotEngine::CoreCommandResult StartStopPointMovement(
        PartyBotEngine::CoreCommandPointMovementIdentity const& identity) final;
    void OnPointMovementFinished(std::uint64_t requestIdentity,
        std::uint32_t pointId, bool naturalCompletion, float finalDistance);
    void OnAliveStateChanged(bool wasAlive, bool isAlive) final;
    void OnDamageTaken(uint64 attackerGuid, uint32 damage,
                       uint32 healthBefore, uint32 healthAfter,
                       uint32 spellId, uint8 damageType) final;
    void OnServerShutdown() final;
    void OnMapLeave(uint32 mapId, uint32 instanceId) final;
    void OnEngineActionEvent(
        PartyBotEngine::EngineActionTraceEvent const& event) final;
    bool CopySpellActionCorrelation(
        CoreRuntime::SpellRuntimeId spellRuntimeId,
        PartyBotEngine::Guid actorGuid,
        PartyBotEngine::SpellActionCorrelation& correlation) const final;
    PartyBotEngine::CoreCommandResult InspectCancelOwnCast(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        std::uint32_t spellId,
        PartyBotEngine::CoreCommandCastIdentity const& castIdentity) const final;
    PartyBotEngine::CoreCommandResult StartCancelOwnCast(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        std::uint32_t spellId,
        PartyBotEngine::CoreCommandCastIdentity const& castIdentity) final;
    PartyBotEngine::CoreCommandResult InspectAutoResurrectSelf(
        PartyBotEngine::CoreCommandResurrectionIdentity const& identity) const final;
    PartyBotEngine::CoreCommandResult StartAutoResurrectSelf(
        PartyBotEngine::CoreCommandResurrectionIdentity const& identity) final;
    char const* GetDpsMainTankAssistPreflightRejectionReason(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        std::uint32_t expectedGroupId,
        PartyBotEngine::Guid mainTankGuid,
        PartyBotEngine::Guid targetGuid) const final;
    std::uint32_t GetResurrectionSpellId() const final;
    bool CanResurrectGroupMember(
        PartyBotEngine::CoreCommandGroupResurrectionIdentity const& identity,
        std::uint32_t spellId) const final;
    bool StartGroupResurrection(
        PartyBotEngine::CoreCommandGroupResurrectionIdentity const& identity,
        std::uint32_t spellId) final;
    PartyBotEngine::ThreatImpactEstimate EstimateDirectHealThreatImpact(
        PartyBotEngine::CoreCommandDirectHealThreatEstimateIdentity const& identity) const final;
    bool CanCastDirectHeal(
        PartyBotEngine::CoreCommandDirectHealIdentity const& identity) const final;
    bool StartDirectHeal(
        PartyBotEngine::CoreCommandDirectHealStartIdentity const& identity) final;
    PartyBotEngine::ThreatImpactEstimate EstimateDirectDamageThreatImpact(
        PartyBotEngine::CoreCommandDirectDamageEstimateIdentity const& identity) const final;
    char const* GetDirectDamagePreflightRejectionReason(
        PartyBotEngine::CoreCommandDirectDamageIdentity const& identity) const;
    bool CanCastDirectDamage(
        PartyBotEngine::CoreCommandDirectDamageIdentity const& identity) const final;
    bool StartDirectDamage(
        PartyBotEngine::CoreCommandDirectDamageStartIdentity const& identity) final;
    bool CanCastCrowdControl(
        PartyBotEngine::CoreCommandCrowdControlIdentity const& identity,
        PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const final;
    bool StartCrowdControl(
        PartyBotEngine::CoreCommandCrowdControlIdentity const& identity,
        PartyBotEngine::Guid targetGuid, std::uint32_t spellId) final;
    char const* GetWarriorTauntPreflightRejectionReason(
        PartyBotEngine::CoreCommandWarriorTauntIdentity const& identity,
        PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const final;
    bool StartWarriorTaunt(
        PartyBotEngine::CoreCommandWarriorTauntIdentity const& identity,
        PartyBotEngine::Guid targetGuid, std::uint32_t spellId) final;
    char const* GetWarriorLastStandPreflightRejectionReason(
        PartyBotEngine::CoreCommandGroupActorIdentity const& identity,
        PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const final;
    bool StartWarriorLastStand(
        PartyBotEngine::CoreCommandGroupActorIdentity const& identity,
        PartyBotEngine::Guid targetGuid, std::uint32_t spellId) final;
    char const* GetWarriorShieldBlockPreflightRejectionReason(
        PartyBotEngine::CoreCommandGroupActorIdentity const& identity,
        PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const final;
    bool StartWarriorShieldBlock(
        PartyBotEngine::CoreCommandGroupActorIdentity const& identity,
        PartyBotEngine::Guid targetGuid, std::uint32_t spellId) final;
    char const* GetWarriorShieldWallPreflightRejectionReason(
        PartyBotEngine::CoreCommandGroupActorIdentity const& identity,
        PartyBotEngine::Guid targetGuid, std::uint32_t spellId) const final;
    bool StartWarriorShieldWall(
        PartyBotEngine::CoreCommandGroupActorIdentity const& identity,
        PartyBotEngine::Guid targetGuid, std::uint32_t spellId) final;
    char const* GetSelectHostileTargetPreflightRejectionReason(
        PartyBotEngine::CoreCommandActorIdentity const& actor,
        PartyBotEngine::Guid targetGuid) const final;
    bool StartSelectHostileTarget(
        PartyBotEngine::CoreCommandActorIdentity const& actor,
        PartyBotEngine::Guid targetGuid) final;
    PartyBotEngine::CoreCommandResult InspectFaceTarget(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid targetGuid) const final;
    PartyBotEngine::CoreCommandResult StartFaceTarget(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid targetGuid) final;
    PartyBotEngine::CoreCommandResult InspectAttackTarget(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        std::uint32_t expectedGroupId,
        PartyBotEngine::Guid targetGuid,
        PartyBotEngine::Guid mainTankAssistGuid) const final;
    PartyBotEngine::CoreCommandResult StartAttackTarget(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        std::uint32_t expectedGroupId,
        PartyBotEngine::Guid targetGuid,
        PartyBotEngine::Guid mainTankAssistGuid) final;
    char const* GetClearIdleTargetPreflightRejectionReason(
        PartyBotEngine::CoreCommandActorIdentity const& actor,
        PartyBotEngine::Guid expectedSelectionGuid) const final;
    bool StartClearIdleTarget(
        PartyBotEngine::CoreCommandActorIdentity const& actor,
        PartyBotEngine::Guid expectedSelectionGuid) final;
    PartyBotEngine::CoreCommandResult InspectClearStaleTarget(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid expectedSelectionGuid,
        PartyBotEngine::Guid expectedVictimGuid,
        bool expectedInCombat) const final;
    PartyBotEngine::CoreCommandResult StartClearStaleTarget(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid expectedSelectionGuid,
        PartyBotEngine::Guid expectedVictimGuid,
        bool expectedInCombat) final;
    PartyBotEngine::CoreCommandResult InspectStopAutoAttack(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid expectedVictimGuid) const final;
    PartyBotEngine::CoreCommandResult StartStopAutoAttack(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid expectedVictimGuid) final;
    PartyBotEngine::CoreCommandResult InspectStopUnattackableTarget(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid expectedVictimGuid) const final;
    PartyBotEngine::CoreCommandResult StartStopUnattackableTarget(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid expectedVictimGuid) final;
    PartyBotEngine::CoreFollowActionResult InspectFollowPartyMember(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::CoreCommandGroupMemberIdentity const& memberIdentity,
        std::uint8_t formationSlot) const final;
    PartyBotEngine::CoreFollowActionResult StartFollowPartyMember(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::CoreCommandGroupMemberIdentity const& memberIdentity,
        std::uint8_t formationSlot, float followDistance, float followAngle) final;
    PartyBotEngine::CoreCommandResult InspectMoveDistance(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::CoreCommandMovementIdentity const& movementIdentity,
        PartyBotEngine::Guid targetGuid, float distance) const final;
    PartyBotEngine::CoreCommandResult StartMoveDistance(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::CoreCommandMovementIdentity const& movementIdentity,
        PartyBotEngine::Guid targetGuid, float distance) final;
    PartyBotEngine::CoreCommandResult InspectChaseTarget(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::CoreCommandMovementIdentity const& movementIdentity,
        PartyBotEngine::Guid targetGuid, float chaseDistance,
        float chaseAngle) const final;
    PartyBotEngine::CoreCommandResult StartChaseTarget(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::CoreCommandMovementIdentity const& movementIdentity,
        PartyBotEngine::Guid targetGuid, float chaseDistance,
        float chaseAngle) final;
    PartyBotEngine::CoreCommandResult InspectStopChase(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid expectedVictimGuid) const final;
    PartyBotEngine::CoreCommandResult StartStopChase(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid expectedVictimGuid) final;
    PartyBotEngine::CoreCommandResult InspectStopStaleChase(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid expectedVictimGuid,
        PartyBotEngine::Guid expectedStaleChaseGuid) const final;
    PartyBotEngine::CoreCommandResult StartStopStaleChase(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid expectedVictimGuid,
        PartyBotEngine::Guid expectedStaleChaseGuid) final;
    PartyBotEngine::CoreCommandResult InspectStopFollowing(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid expectedFollowTargetGuid) const final;
    PartyBotEngine::CoreCommandResult StartStopFollowing(
        PartyBotEngine::CoreCommandActorIdentity const& actorIdentity,
        PartyBotEngine::Guid expectedFollowTargetGuid) final;
    bool CopyFollowMovementObservation(
        PartyBotEngine::Guid& targetGuid, std::uint8_t& formationSlot);
    Player* GetPartyLeader() const;
    bool IsPartyInCombat() const;
    bool AttackStart(Unit* pVictim);
    Unit* SelectAttackTarget(Player* pLeader) const;
    Unit* SelectPartyAttackTarget() const;
    Player* SelectResurrectionTarget() const;
    Player* SelectShieldTarget() const;
    Unit* GetMarkedTarget(RaidTargetIcon mark) const;
    bool CanUseCrowdControl(SpellEntry const* pSpellEntry, Unit* pTarget) const;
    bool DrinkAndEat();
    bool ShouldAutoRevive() const;
    bool IsValidDistancingTarget(Unit* pTarget, Unit* pEnemy);
    Unit* GetDistancingTarget(Unit* pEnemy);
    bool RunAwayFromTarget(Unit* pEnemy);
    bool CrowdControlMarkedTargets();
    bool EnterCombatDruidForm();
    bool ShouldEnterStealth() const;
    bool EnterStealthIfNeeded(SpellEntry const* pStealthSpell);

    bool CheckForDispelTargets();
    void UpdateInCombatAI() final;
    void UpdateOutOfCombatAI() final;
    void UpdateInCombatAI_Paladin() final;
    void UpdateOutOfCombatAI_Paladin() final;
    void UpdateInCombatAI_Shaman() final;
    void UpdateOutOfCombatAI_Shaman() final;
    void UpdateInCombatAI_Hunter() final;
    void UpdateOutOfCombatAI_Hunter() final;
    void UpdateInCombatAI_Mage() final;
    void UpdateOutOfCombatAI_Mage() final;
    void UpdateInCombatAI_Priest() final;
    void UpdateOutOfCombatAI_Priest() final;
    void UpdateInCombatAI_Warlock() final;
    void UpdateOutOfCombatAI_Warlock() final;
    void UpdateInCombatAI_Warrior() final;
    void UpdateOutOfCombatAI_Warrior() final;
    void UpdateInCombatAI_Rogue() final;
    void UpdateOutOfCombatAI_Rogue() final;
    void UpdateInCombatAI_Druid() final;
    void UpdateOutOfCombatAI_Druid() final;

    std::vector<RaidTargetIcon> m_marksToCC;
    std::vector<RaidTargetIcon> m_marksToFocus;
    ShortTimeTracker m_updateTimer;
    mutable PartyBotEngine::DecisionTrace m_decisionTrace;
    ObjectGuid m_leaderGuid;
    ObjectGuid m_cloneGuid;
    uint8 m_race = 0;
    uint8 m_class = 0;
    uint8 m_level = 0;
    uint32 m_mapId = 0;
    uint32 m_instanceId = 0;
    float m_x = 0.0f;
    float m_y = 0.0f;
    float m_z = 0.0f;
    float m_o = 0.0f;
    bool m_resetSpellData = false;
    uint32 m_ownerOfflineTimer = 0;

    // The host adapter owns the current Bot Follow target/formation identity.
    PartyBotEngine::Guid m_currentFollowTargetGuid = 0;
    std::uint8_t m_currentFollowFormationSlot = 0xff;

    // Party/map/instance shard and per-bot decision engine; shard mutation stays map-thread confined.
    // Opaque strong lifetime pin; production Host has no Coordinator capability.
    PartyBotEngine::PartyCoordinatorLease m_partyCoordinator;
    std::shared_ptr<PartyBotEngine::ThreatReservationTerminalListener> m_threatReservationTerminalListener;
    std::shared_ptr<PartyBotEngine::HealReservationTerminalListener> m_healReservationTerminalListener;
    std::shared_ptr<PartyBotEngine::ControlReservationTerminalListener> m_controlReservationTerminalListener;
    PartyBotEngine::PartyBotEngine m_partyBotEngine;
    PartyBotEngine::BotBehaviorStateMachine m_botBehaviorStateMachine;
    uint32 m_partyCoordinatorGroupId = 0;
    uint32 m_partyCoordinatorMapId = 0;
    uint32 m_partyCoordinatorInstanceId = 0;
    uint64 m_partyCoordinatorIncarnationId = 0;
    uint32 m_engineShadowTraceMs = 0;
    bool m_engineShadowStrategiesRegistered = false;
    bool m_newEngineStrategiesRegistered = false;
    // Per-instance simulator seam; -1 keeps the process configuration authoritative.
    int32 m_simulatorExecutionAuthorityOverride = -1;
    // Explicit opt-in for isolated spell-adapter simulator fixtures only.
    // Production direct damage requires a complete Group/Raid assignment.
    bool m_simulatorAllowUnassignedDirectDamageForFixture = false;
    uint32 m_simulatorNewEngineTickCount = 0;
    // Test-only stage markers used by the Core-backed Group/Raid simulator.
    uint32 m_simulatorGroupRaidUpdateStage = 0;
    uint32 m_simulatorGroupRaidShadowStage = 0;
    uint32 m_simulatorGroupRaidLeaseRenewalCount = 0;
    uint32 m_simulatorGroupRaidReceiptStage = 0;
    uint32 m_simulatorGroupRaidPendingCount = 0;
    uint32 m_simulatorGroupRaidPendingHealerCount = 0;
    uint32 m_simulatorGroupRaidHealGateMask = 0;
    mutable uint32 m_simulatorGroupRaidHealCastPreflightStage = 0;
    uint32 m_simulatorGroupRaidHealRuntimeIsPartyBot = 0;
    uint32 m_simulatorGroupRaidHealRuntimeMatchesActor = 0;
    int32 m_simulatorGroupRaidHealRuntimeAuthorityBefore = -1;
    uint32 m_simulatorGroupRaidHealPreflightCalled = 0;
    uint32 m_simulatorGroupRaidHealDecisionStage = 0;
    uint32 m_simulatorGroupRaidHealRejectEvidenceMask = 0;
    uint32 m_simulatorGroupRaidHealCurrentSpellId = 0;
    uint32 m_simulatorGroupRaidHealStartResult = 0;
    uint64 m_simulatorGroupRaidHealAssignmentId = 0;
    uint32 m_simulatorLegacyPolicyEntryCount = 0;
    uint32 m_simulatorLegacyPolicyDispatchCount = 0;
    uint32 m_simulatorEngineDecisionCycleCount = 0;
    uint32 m_simulatorEngineCandidateCount = 0;
    // One trace row per in-flight root Spell; a later action attempt must not
    // overwrite an earlier action's delayed Core finish correlation.
    mutable std::map<std::tuple<uint64, uint64, bool>, PendingCastTraceCorrelation> m_pendingCastTraceCorrelations;
    // The currently executing CastSpell attempt/result pair is synchronous;
    // completed Spell correlations remain independently keyed above.
    mutable uint64 m_pendingCastTraceResultActionId = 0;
    mutable uint64 m_pendingCastTraceResultEncounterId = 0;
    mutable bool m_pendingCastTraceResultEngineAction = false;
    uint64 m_activeEngineActionId = 0;
    uint64 m_activeEngineActionEncounterId = 0;
    uint64 m_activeEngineActionTargetGuid = 0;
    uint32 m_activeEngineActionSpellId = 0;
    bool m_activeEngineActionSpellBound = false;
    // Prevent duplicate direct-damage dispatch while awaiting its Core terminal.
    uint64 m_pendingDirectDamageActionId = 0;
    // Group/Raid execution correlation captured before the Core cast is started.
    bool m_pendingGroupRaidActionBound = false;
    PartyBotEngine::ActionId m_pendingGroupRaidCoreActionId = 0;
    PartyBotEngine::Guid m_pendingGroupRaidActionTargetGuid = 0;
    std::uint32_t m_pendingGroupRaidActionSpellId = 0;
    bool m_pendingGroupRaidActionSpellBound = false;
    uint32 m_pendingGroupRaidCoreGroupId = 0;
    uint64 m_pendingGroupRaidGroupGeneration = 0;
    uint64 m_pendingGroupRaidMembershipGeneration = 0;
    uint64 m_pendingGroupRaidAssignmentId = 0;
    uint64 m_pendingGroupRaidAssignmentGeneration = 0;
    uint64 m_pendingGroupRaidOwnerBindingGeneration = 0;
    // F66m: one exact single-target control action may be in flight per Bot.
    PartyBotEngine::ActionId m_pendingCrowdControlActionId = 0;
    PartyBotEngine::Guid m_pendingCrowdControlTargetGuid = 0;
    std::uint64_t m_pendingCrowdControlEncounterId = 0;
    std::uint32_t m_pendingCrowdControlSpellId = 0;
    std::uint32_t m_pendingCrowdControlGroupId = 0;
    std::uint32_t m_pendingCrowdControlMapId = 0;
    std::uint32_t m_pendingCrowdControlInstanceId = 0;
    bool m_pendingCrowdControlSpellBound = false;
    // Engine Action/Encounter identities stay in this Bot-owned bridge record;
    // generic Core movement stores only the independent request identity.
    struct PendingPointMovementRequest
    {
        PartyBotEngine::ActionId actionId = 0;
        std::uint64_t encounterId = 0;
        std::uint32_t pointId = 0;
        float arrivalTolerance = 1.5f;
        std::uint32_t mapId = 0;
        std::uint32_t instanceId = 0;
        std::uint64_t mapLifetimeGeneration = 0;
        std::uint64_t ownerBindingGeneration = 0;
    };
    // MotionMaster stacks point generators; retain one bridge record per opaque
    // Core request identity so an older move can resume after a newer one ends.
    std::map<std::uint64_t, PendingPointMovementRequest> m_pendingPointMovementRequests;

    void ClearPendingDirectDamageAction();
    void ClearPendingPointMovementRequest();
    void ClearPendingGroupRaidAction();
    void ClearPendingCrowdControlAction();
    void UpdatePartyBotEngineShadow();
};


// Resolve the PartyBot instance that owns an already-started lifecycle correlation.
// Prefer the active AI; only fall back to the Session owner while it remains bound
// to this exact Player (for example, while PlayerControlledAI is temporarily active).
PartyBotAI* ResolvePartyBotAIForObserver(Player* player);

#endif
