#include "PartyBotEngine.h"
#include "Action.h"
#include "DecisionContext.h"
#include "ItemUseTerminalListener.h"
#include "ActionResultListener.h"
#include "CoreSpellTerminalListener.h"
#include "PointMovementTerminalListener.h"
#include "Multiplier.h"
#include "Strategy.h"
#include "Trigger.h"
#include "PartyCoordinatorEncounterView.h"
#include "PartyCoordinatorLease.h"
#include "PartySnapshotGroupObservation.h"
#include "PartyCoordinator.h"
#include "PartyCoordinatorCommandAccess.h"
#include "Runtime/CoreRuntimeIdentity.h"
#include "GroupRaidContract.h"
#include "GroupRaidAssignmentTypes.h"
#include "GroupRaidAssignmentAuthority.h"
#include "GroupRaidOwnerReceiptEngine.h"
#include "GroupRosterRegistry.h"
#include "MapMemberPartitionRegistry.h"
#include "GroupRaidObservationRegistry.h"
#include "GroupRaidWorldCoordinator.h"
#include "GroupRaidObservationStore.h"
#include "EncounterObservationStore.h"
#include "GroupRaidSpatialGeometryProviderCatalog.h"
#include "GroupRaidSpatialIntentProviderCatalog.h"
#include "MapLocalSpatialIntentConstraintConsumer.h"
#include "ObservedDamageNotification.h"
#include "HostileOwnership.h"
#include "ItemUseAggregate.h"
#include "CoreCommandRuntime.h"
#include "AttackTargetAction.h"
#include "ClearIdleTargetAction.h"
#include "SelectHostileTargetAction.h"
#include "StopAutoAttackAction.h"
#include "StopUnattackableTargetAction.h"
#include "StopFollowingAction.h"
#include "StopChaseAction.h"
#include "StopStaleChaseAction.h"
#include "ChaseTargetAction.h"
#include "MoveDistanceAction.h"
#include "MovePointAction.h"
#include "DismountForCombatAction.h"
#include "CancelOwnCastAction.h"
#include "SpellSnapshotTypes.h"
#include "StopPointMovementAction.h"
#include "HardConstraintMovementRecoveryTrigger.h"
#include "Value.h"
#include "CachedValue.h"
#include "ValueCache.h"
#include "ShadowStrategies.h"
#include "DpsAssistTrigger.h"
#include "ProductionStrategies.h"
#include "TankThreatTrigger.h"
#include "TankAggroRecoveryTrigger.h"
#include "TankTauntTrigger.h"
#include "TankTauntAction.h"
#include "TankLastStandAction.h"
#include "TankLastStandTrigger.h"
#include "TankLastStandPolicy.h"
#include "TankShieldBlockAction.h"
#include "TankShieldBlockTrigger.h"
#include "TankShieldBlockPolicy.h"
#include "TankShieldWallAction.h"
#include "TankShieldWallTrigger.h"
#include "TankShieldWallPolicy.h"
#include "HealerPolicy.h"
#include "HealerSurvivalPolicy.h"
#include "HostileDamageSourcePolicy.h"
#include "ObservedDamageRatePolicy.h"
#include "PeriodicDamageObservationPolicy.h"
#include "ShamanHealingPolicy.h"
#include "PriestHealingPolicy.h"
#include "HealingForecast.h"
#include "PriestDirectHealAction.h"
#include "PriestSmiteDirectDamageAction.h"
#include "DirectHealThreatComponents.h"
#include "DirectHealImpactContract.h"
#include "DirectDamageImpactContract.h"
#include "Spells/AuraProcResultContract.h"
#include "FollowPartyLeaderTrigger.h"
#include "FollowPartyMemberAction.h"
#include "BotBehaviorState.h"
#include "EncounterContent/ZulGurub/MandokirWatchProvider.h"
#include "AutoResurrectSelfTrigger.h"
#include "AutoResurrectSelfAction.h"
#include "ResurrectionPolicy.h"
#include "ResurrectGroupMemberTrigger.h"
#include "ResurrectGroupMemberAction.h"
#include "StopFollowingUnsafeTrigger.h"
#include "ThreatBudget.h"
#include "ThreatBudgetPolicy.h"
#include "HardActionConstraints.h"
#include "ThreatReservationTerminalListener.h"
#include "HealReservationTerminalListener.h"
#include "ControlReservationTerminalListener.h"
#include <algorithm>
#include <cassert>
#include <atomic>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>
using namespace PartyBotEngine;
using namespace PartyBotEngine::GroupRaid;

static_assert(!std::is_convertible<std::uint64_t, ItemUseId>::value,
              "Raw integers must not implicitly become Engine item-use root IDs.");
static_assert(!std::is_convertible<ItemUseId, ItemUseChildId>::value &&
              !std::is_convertible<ItemUseChildId, ItemUseId>::value,
              "Engine root and child identities must remain distinct types.");
static_assert(!std::is_convertible<CoreRuntime::ItemUseDispatchId, ItemUseId>::value &&
              !std::is_convertible<CoreRuntime::SpellRuntimeId, ItemUseChildId>::value,
              "Core dispatch/spell identities must not convert to Engine IDs.");

namespace {
class TestAction : public Action {
public:
    explicit TestAction(std::string name) : m_name(std::move(name)) {}
    std::string const& GetName() const override { return m_name; }
    bool IsPossible(DecisionContext const&, ActionCandidate const&, std::string& reason) const override {
        ++possibleChecks;
        if (!possible) reason = "test_impossible";
        return possible;
    }
    bool IsUseful(DecisionContext const&, ActionCandidate const&, std::string& reason) const override {
        ++usefulChecks;
        if (!useful) reason = "test_useless";
        return useful;
    }
    std::uint32_t GetPendingLifetimeMs() const override { return pendingLifetimeMs; }
    ActionResult Execute(DecisionContext&, ActionCandidate const& candidate) override {
        ++executeCount;
        lastThreatActionId = candidate.threatActionId;
        if (executionOrder)
            executionOrder->push_back(m_name);
        return result;
    }
    ThreatImpactEstimate EstimateThreatImpact(DecisionContext const& context,
                                               ActionCandidate const& candidate) const override {
        if (returnDefaultUnknown)
            return Action::EstimateThreatImpact(context, candidate);
        if (useThreatImpact) {
            ThreatImpactEstimate estimate = threatImpact;
            estimate.snapshotEpoch = context.snapshot.epoch;
            return estimate;
        }
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "test_action_has_no_threat";
        return estimate;
    }
    bool possible = true, useful = true, useThreatImpact = false;
    bool returnDefaultUnknown = false;
    std::uint32_t pendingLifetimeMs = 0;
    mutable std::uint32_t possibleChecks = 0;
    mutable std::uint32_t usefulChecks = 0;
    ActionResult result = ActionResult::Success;
    ThreatImpactEstimate threatImpact;
    ThreatActionId lastThreatActionId = 0;
    std::uint32_t executeCount = 0;
    std::vector<std::string>* executionOrder = nullptr;
private:
    std::string m_name;
};
class DependencyRegisteringTestAction final : public Action {
public:
    DependencyRegisteringTestAction(
        std::string name, std::string childName,
        ActionContinuationEnqueueResult& enqueueResult,
        ActionResult executionResult = ActionResult::Success)
        : m_name(std::move(name)), m_childName(std::move(childName)),
          m_enqueueResult(enqueueResult), m_executionResult(executionResult) {}

    std::string const& GetName() const override { return m_name; }
    bool IsPossible(DecisionContext const&, ActionCandidate const&, std::string&) const override {
        return true;
    }
    bool IsUseful(DecisionContext const&, ActionCandidate const&, std::string&) const override {
        return true;
    }
    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "test_dependency_parent_no_threat";
        return estimate;
    }
    ActionResult Execute(DecisionContext& context, ActionCandidate const& candidate) override {
        ActionDependencyRequest request;
        request.lifetimeMs = 1500;

        ActionDependencyPrerequisite actionResult;
        actionResult.source = ActionDependencyEventSource::ActionResult;
        actionResult.actionId = candidate.actionId;
        actionResult.encounterId = context.encounter.encounterId;
        actionResult.targetGuid = candidate.targetGuid;
        actionResult.spellId = candidate.spellId;
        actionResult.expectedActionName = candidate.actionName;
        actionResult.requiredActionResult = ActionResult::Success;
        actionResult.requiredAttempted = true;
        request.prerequisites.push_back(actionResult);

        ActionDependencyPrerequisite spellTerminal;
        spellTerminal.source = ActionDependencyEventSource::CoreSpellTerminal;
        spellTerminal.actionId = candidate.actionId;
        spellTerminal.encounterId = context.encounter.encounterId;
        spellTerminal.targetGuid = candidate.targetGuid;
        spellTerminal.spellId = candidate.spellId;
        spellTerminal.requiredStatus = CoreSpellTerminalStatus::Succeeded;
        request.prerequisites.push_back(spellTerminal);

        ActionCandidate child;
        child.actionName = m_childName;
        child.targetGuid = candidate.targetGuid;
        child.basePriority = 25.0f;
        child.finalPriority = 25.0f;
        child.channel = ActionChannel::Utility;
        m_enqueueResult = context.continuationSink
            ? context.continuationSink->QueueActionDependency(context, request, child)
            : ActionContinuationEnqueueResult::Invalid;
        return m_executionResult;
    }

private:
    std::string m_name;
    std::string m_childName;
    ActionContinuationEnqueueResult& m_enqueueResult;
    ActionResult m_executionResult;
};

class CaptureReservationTraceSink final : public ReservationTraceSink {
public:
    void RecordReservationEvent(DecisionContext const&,
                                ReservationTraceEvent const& event) override {
        reasonStorage.push_back(std::make_shared<std::string>(
            event.reason ? event.reason : "none"));
        ReservationTraceEvent captured = event;
        captured.reason = reasonStorage.back()->c_str();
        events.push_back(captured);
    }
    void RecordEngineActionEvent(DecisionContext const&,
                                 EngineActionTraceEvent const& event) override {
        // EngineActionTraceEvent owns its text; a normal value copy remains
        // valid after the synchronous dispatcher callback has returned.
        actionEvents.push_back(event);
    }
    std::vector<std::shared_ptr<std::string>> reasonStorage;
    std::vector<ReservationTraceEvent> events;
    std::vector<EngineActionTraceEvent> actionEvents;
};
class CaptureActionResultListener final : public ActionResultListener {
public:
    void OnActionResult(DecisionContext const&, ActionResultEvent const& event) override {
        events.push_back(event);
    }
    std::vector<ActionResultEvent> events;
};

class CaptureCoreSpellTerminalListener final : public CoreSpellTerminalListener {
public:
    void OnCoreSpellTerminal(CoreSpellTerminalEvent const& event) override { events.push_back(event); }
    std::vector<CoreSpellTerminalEvent> events;
};
class MockDirectHealRuntime final : public CoreCommandRuntime
{
public:
    ThreatImpactEstimate EstimateDirectHealThreatImpact(
        CoreCommandDirectHealThreatEstimateIdentity const& identity) const override
    {
        lastThreatEstimateIdentity = identity;
        ThreatImpactEstimate estimate;
        estimate.snapshotEpoch = identity.snapshotEpoch;
        estimate.reason = "mock_direct_heal_threat_estimate_unknown";
        return estimate;
    }
    bool CanCastDirectHeal(
        CoreCommandDirectHealIdentity const& identity) const override
    {
        lastIdentity = identity;
        return canCast;
    }
    bool StartDirectHeal(
        CoreCommandDirectHealStartIdentity const& identity) override
    {
        lastStartIdentity = identity;
        observedActionId = identity.actionId;
        if (coordinator)
            observedOwnReservation = coordinator->GetReservedAmount(
                ReservationType::Heal, identity.command.recipient.guid,
                otherOwnerGuid, nowMs);
        return startSucceeds;
    }
    Guid otherOwnerGuid = 0;
    PartyCoordinator* coordinator = nullptr;
    std::uint32_t nowMs = 1000u;
    mutable CoreCommandDirectHealIdentity lastIdentity;
    mutable CoreCommandDirectHealThreatEstimateIdentity lastThreatEstimateIdentity;
    CoreCommandDirectHealStartIdentity lastStartIdentity;
    ActionId observedActionId = 0;
    std::uint32_t observedOwnReservation = 0;
    bool canCast = true;
    bool startSucceeds = true;
};

class MockStopPointMovementRuntime final : public CoreCommandRuntime
{
public:
    bool OwnsPointMovementRequest(
        CoreCommandPointMovementIdentity const& identity) const override
    {
        ++ownershipChecks;
        lastIdentity = identity;
        return ownsRequest && Matches(identity);
    }

    CoreCommandResult InspectStopPointMovement(
        CoreCommandPointMovementIdentity const& identity) const override
    {
        ++inspectCount;
        lastIdentity = identity;
        CoreCommandResult result;
        result.result = Matches(identity) && inspectSucceeds
            ? ActionResult::Success : ActionResult::Impossible;
        result.reason = result.result == ActionResult::Success
            ? "mock_stop_point_preflight_passed"
            : "mock_stop_point_preflight_rejected";
        return result;
    }

    CoreCommandResult StartStopPointMovement(
        CoreCommandPointMovementIdentity const& identity) override
    {
        ++startCount;
        lastIdentity = identity;
        CoreCommandResult result;
        result.result = Matches(identity) && startSucceeds
            ? ActionResult::Success : ActionResult::Failed;
        result.reason = result.result == ActionResult::Success
            ? "mock_stop_point_started" : "mock_stop_point_failed";
        return result;
    }

    bool Matches(CoreCommandPointMovementIdentity const& identity) const
    {
        return identity.actor.guid == expectedActorGuid &&
            identity.requestIdentity == expectedRequestIdentity &&
            identity.pointId == expectedPointId &&
            identity.encounterId == expectedEncounterId &&
            identity.encounterMapId == expectedMapId &&
            identity.encounterInstanceId == expectedInstanceId &&
            identity.encounterActive;
    }

    Guid expectedActorGuid = 0;
    std::uint64_t expectedRequestIdentity = 0;
    std::uint32_t expectedPointId = 0;
    std::uint64_t expectedEncounterId = 0;
    std::uint32_t expectedMapId = 0;
    std::uint32_t expectedInstanceId = 0;
    bool ownsRequest = true;
    bool inspectSucceeds = true;
    bool startSucceeds = true;
    mutable std::uint32_t ownershipChecks = 0;
    mutable std::uint32_t inspectCount = 0;
    std::uint32_t startCount = 0;
    mutable CoreCommandPointMovementIdentity lastIdentity;
};

class MockDirectDamageRuntime final : public CoreCommandRuntime
{
public:

    ThreatImpactEstimate EstimateDirectDamageThreatImpact(
        CoreCommandDirectDamageEstimateIdentity const& identity) const override
    {
        ++estimateCount;
        lastEstimateIdentity = identity;
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::Complete;
        estimate.snapshotEpoch = identity.snapshotEpoch;
        estimate.reservationDurationMs = 15000;
        estimate.reason = "mock_smite_upper_bound";
        ThreatImpactEntry impact;
        impact.threatOwnerGuid = identity.command.actor.actor.guid;
        impact.hostileGuid = identity.command.targetGuid;
        impact.threatPoints = 15.0f;
        impact.source = ThreatImpactSource::DirectDamage;
        impact.bound = ThreatImpactBound::UpperBound;
        estimate.impacts.push_back(impact);
        lastSpellId = identity.command.spellId;
        return estimate;
    }

    bool CanCastDirectDamage(
        CoreCommandDirectDamageIdentity const& identity) const override
    {
        ++preflightCount;
        lastIdentity = identity;
        return canCast;
    }

    bool StartDirectDamage(
        CoreCommandDirectDamageStartIdentity const& identity) override
    {
        ++startCount;
        lastStartIdentity = identity;
        lastMainTankGuid = identity.command.mainTankGuid;
        lastTargetGuid = identity.command.targetGuid;
        lastSpellId = identity.command.spellId;
        lastActionId = identity.actionId;
        lastThreatActionId = identity.threatActionId;
        return startSucceeds;
    }

    bool canCast = true;
    bool startSucceeds = true;
    mutable std::uint32_t estimateCount = 0;
    mutable std::uint32_t preflightCount = 0;
    std::uint32_t startCount = 0;
    mutable std::uint32_t lastSpellId = 0;
    mutable CoreCommandDirectDamageIdentity lastIdentity;
    mutable CoreCommandDirectDamageEstimateIdentity lastEstimateIdentity;
    CoreCommandDirectDamageStartIdentity lastStartIdentity;
    Guid lastMainTankGuid = 0;
    Guid lastTargetGuid = 0;
    ActionId lastActionId = 0;
    ThreatActionId lastThreatActionId = 0;
};

class MockWarriorTauntRuntime final : public CoreCommandRuntime
{
public:
    char const* GetWarriorTauntPreflightRejectionReason(
        CoreCommandWarriorTauntIdentity const& identity,
        Guid targetGuid, std::uint32_t spellId) const override
    {
        ++preflightCount;
        ++diagnosticPreflightCount;
        lastIdentity = identity;
        if (!identity.actor.actor.guid || !identity.actor.groupId ||
            !identity.actor.groupLifetimeGeneration ||
            !identity.expectedVictim.guid ||
            identity.expectedVictim.groupId != identity.actor.groupId ||
            !identity.expectedVictim.online || !identity.expectedVictim.alive ||
            !targetGuid || spellId != WarriorTauntSpellId)
            return "warrior_taunt_identity_invalid";
        if (!preflightRejectionReason.empty())
            return preflightRejectionReason.c_str();
        return canCast ? nullptr : "warrior_taunt_live_preflight_rejected";
    }

    bool StartWarriorTaunt(
        CoreCommandWarriorTauntIdentity const& identity,
        Guid targetGuid, std::uint32_t spellId) override
    {
        ++startCount;
        lastIdentity = identity;
        return identity.actor.actor.guid && identity.actor.groupId &&
            identity.actor.groupLifetimeGeneration &&
            identity.expectedVictim.guid && targetGuid &&
            spellId == WarriorTauntSpellId && startSucceeds;
    }

    bool canCast = true;
    bool startSucceeds = true;
    std::string preflightRejectionReason;
    mutable CoreCommandWarriorTauntIdentity lastIdentity;
    mutable std::uint32_t preflightCount = 0;
    mutable std::uint32_t diagnosticPreflightCount = 0;
    std::uint32_t startCount = 0;
};

class MockWarriorLastStandRuntime final : public CoreCommandRuntime
{
public:
    char const* GetWarriorLastStandPreflightRejectionReason(
        CoreCommandGroupActorIdentity const& identity,
        Guid targetGuid, std::uint32_t spellId) const override
    {
        ++preflightCount;
        lastIdentity = identity;
        if (!identity.actor.guid || !identity.groupId ||
            !identity.groupLifetimeGeneration || targetGuid != identity.actor.guid ||
            spellId != WarriorLastStandSpellId)
            return "warrior_last_stand_identity_invalid";
        return rejectionReason.empty() ? nullptr : rejectionReason.c_str();
    }

    bool StartWarriorLastStand(
        CoreCommandGroupActorIdentity const& identity,
        Guid targetGuid, std::uint32_t spellId) override
    {
        ++startCount;
        lastIdentity = identity;
        return identity.actor.guid && identity.groupId &&
            identity.groupLifetimeGeneration && targetGuid == identity.actor.guid &&
            spellId == WarriorLastStandSpellId && startSucceeds;
    }

    std::string rejectionReason;
    bool startSucceeds = true;
    mutable CoreCommandGroupActorIdentity lastIdentity;
    mutable std::uint32_t preflightCount = 0;
    std::uint32_t startCount = 0;
};

class MockWarriorShieldBlockRuntime final : public CoreCommandRuntime
{
public:
    char const* GetWarriorShieldBlockPreflightRejectionReason(
        CoreCommandGroupActorIdentity const& identity,
        Guid targetGuid, std::uint32_t spellId) const override
    {
        ++preflightCount;
        lastIdentity = identity;
        if (!identity.actor.guid || !identity.groupId ||
            !identity.groupLifetimeGeneration || targetGuid != identity.actor.guid ||
            spellId != WarriorShieldBlockSpellId)
            return "warrior_shield_block_identity_invalid";
        return rejectionReason.empty() ? nullptr : rejectionReason.c_str();
    }

    bool StartWarriorShieldBlock(
        CoreCommandGroupActorIdentity const& identity,
        Guid targetGuid, std::uint32_t spellId) override
    {
        ++startCount;
        lastIdentity = identity;
        return identity.actor.guid && identity.groupId &&
            identity.groupLifetimeGeneration && targetGuid == identity.actor.guid &&
            spellId == WarriorShieldBlockSpellId && startSucceeds;
    }

    std::string rejectionReason;
    bool startSucceeds = true;
    mutable CoreCommandGroupActorIdentity lastIdentity;
    mutable std::uint32_t preflightCount = 0;
    std::uint32_t startCount = 0;
};

class MockWarriorShieldWallRuntime final : public CoreCommandRuntime
{
public:
    char const* GetWarriorShieldWallPreflightRejectionReason(
        CoreCommandGroupActorIdentity const& identity,
        Guid targetGuid, std::uint32_t spellId) const override
    {
        ++preflightCount;
        lastIdentity = identity;
        if (!identity.actor.guid || !identity.groupId ||
            !identity.groupLifetimeGeneration || targetGuid != identity.actor.guid ||
            spellId != WarriorShieldWallSpellId)
            return "warrior_shield_wall_identity_invalid";
        return rejectionReason.empty() ? nullptr : rejectionReason.c_str();
    }

    bool StartWarriorShieldWall(
        CoreCommandGroupActorIdentity const& identity,
        Guid targetGuid, std::uint32_t spellId) override
    {
        ++startCount;
        lastIdentity = identity;
        return identity.actor.guid && identity.groupId &&
            identity.groupLifetimeGeneration && targetGuid == identity.actor.guid &&
            spellId == WarriorShieldWallSpellId && startSucceeds;
    }

    std::string rejectionReason;
    bool startSucceeds = true;
    mutable CoreCommandGroupActorIdentity lastIdentity;
    mutable std::uint32_t preflightCount = 0;
    std::uint32_t startCount = 0;
};

class CapturePointMovementTerminalListener final : public PointMovementTerminalListener {
public:
    void OnPointMovementTerminal(PointMovementTerminalEvent const& event) override {
        events.push_back(event);
    }
    std::vector<PointMovementTerminalEvent> events;
};
class CaptureItemUseTerminalListener final : public ItemUseTerminalListener {
public:
    void OnItemUseTerminal(ItemUseTerminalEvent const& event) override {
        events.push_back(event);
    }
    std::vector<ItemUseTerminalEvent> events;
};
class RegisterCoreSpellTerminalListenerDuringCallback final : public CoreSpellTerminalListener {
public:
    RegisterCoreSpellTerminalListenerDuringCallback(
        PartyBotEngine::PartyBotEngine& engine,
        std::shared_ptr<CoreSpellTerminalListener> next)
        : m_engine(engine), m_next(std::move(next)) {}
    void OnCoreSpellTerminal(CoreSpellTerminalEvent const& event) override {
        events.push_back(event);
        if (!registered) registered = m_engine.AddCoreSpellTerminalListener(m_next);
    }
    std::vector<CoreSpellTerminalEvent> events;
    bool registered = false;
private:
    PartyBotEngine::PartyBotEngine& m_engine;
    std::shared_ptr<CoreSpellTerminalListener> m_next;
};
class TestTrigger : public Trigger {
public:
    explicit TestTrigger(std::string name) : m_name(std::move(name)) {}
    std::string const& GetName() const override { return m_name; }
    std::uint32_t GetCheckIntervalMs() const override { return intervalMs; }
    bool IsActive(DecisionContext const&) const override { ++activeChecks; return active; }
    void CollectCandidates(DecisionContext const&, std::vector<ActionCandidate>& out) const override {
        out.insert(out.end(), generated.begin(), generated.end());
    }
    bool active = true;
    std::uint32_t intervalMs = 0;
    mutable std::uint32_t activeChecks = 0;
    std::vector<ActionCandidate> generated;
private:
    std::string m_name;
};
class TestMultiplier : public Multiplier {
public:
    TestMultiplier(std::string name, float factor) : m_name(std::move(name)), m_factor(factor) {}
    std::string const& GetName() const override { return m_name; }
    float GetValue(DecisionContext const&, ActionCandidate const&) const override { return m_factor; }
private:
    std::string m_name;
    float m_factor;
};
struct Fixture {
    PartySnapshot snapshot;
    PartyMemberSnapshot bot;
    PartyCoordinator coordinator;
    DecisionContext context;
    Fixture() : context(snapshot, bot, coordinator, 1000) {
        snapshot.epoch = 7; snapshot.groupId = 5; snapshot.mapId = 33;
        snapshot.instanceId = 101; bot.guid = 11; bot.mapId = 33;
        bot.instanceId = 101; bot.online = true; bot.alive = true;
    }
};
ActionCandidate Candidate(std::string name, float priority, ActionChannel channel) {
    ActionCandidate c; c.actionName = std::move(name); c.targetGuid = 22;
    c.basePriority = priority; c.channel = channel; return c;
}

void StartHardConstraintTestEncounter(Fixture& fixture)
{
    fixture.snapshot.groupId = 91;
    fixture.snapshot.mapId = 33;
    fixture.snapshot.instanceId = 101;
    PartyMemberSnapshot inCombatBot = fixture.bot;
    inCombatBot.inCombat = true;
    fixture.snapshot.members.push_back(inCombatBot);
    EncounterTransition const started =
        fixture.coordinator.ObserveEncounter(fixture.snapshot, 1000, 30000);
    assert(started.kind == EncounterTransitionKind::Started);
}

HardActionConstraint MakeStayWithinConstraint(
    Guid actorGuid, std::uint64_t encounterId,
    std::uint32_t nowMs, float anchorX, float anchorY, float radiusYards)
{
    HardActionConstraint constraint;
    constraint.actorGuid = actorGuid;
    constraint.encounterId = encounterId;
    constraint.observedAtMs = nowMs;
    constraint.lifetimeMs = 5000u;
    constraint.kind = HardActionConstraintKind::StayWithinRadius2D;
    constraint.anchorX = anchorX;
    constraint.anchorY = anchorY;
    constraint.radiusYards = radiusYards;
    return constraint;
}

HardActionConstraint MakeNoThreatConstraint(
    Guid actorGuid, std::uint64_t encounterId,
    std::uint32_t nowMs, Guid hostileGuid)
{
    HardActionConstraint constraint;
    constraint.actorGuid = actorGuid;
    constraint.referenceGuid = hostileGuid;
    constraint.encounterId = encounterId;
    constraint.observedAtMs = nowMs;
    constraint.lifetimeMs = 5000u;
    constraint.kind = HardActionConstraintKind::NoThreatIncreaseAgainst;
    return constraint;
}

PartySnapshot MakeMandokirWatchSnapshot(
    Fixture const& fixture, std::uint32_t epoch, std::uint32_t sampledAtMs,
    bool fearActive, bool auraComplete, float playerX,
    Guid watchedActorGuid = 0)
{
    PartySnapshot snapshot = fixture.snapshot;
    snapshot.epoch = epoch;
    snapshot.capturedAtMs = sampledAtMs;
    snapshot.hasGroupRaidObservation = true;
    snapshot.groupIdentity.coreGroupId = snapshot.groupId;
    snapshot.groupIdentity.generation = 3u;
    if (!watchedActorGuid)
        watchedActorGuid = fixture.bot.guid;

    GroupRaid::GroupRaidObservation observation;
    observation.group = snapshot.groupIdentity;
    observation.membership.value = 1u;
    observation.epoch.value = epoch;
    observation.sampledAtMs = sampledAtMs;
    observation.completeness = GroupRaid::ObservationCompleteness::Complete;
    observation.rosterType = GroupRaid::GroupRosterType::Party;

    GroupRaid::GroupRaidObservationPartition partition;
    partition.partition.mapId = snapshot.mapId;
    partition.partition.instanceId = snapshot.instanceId;
    partition.partition.lifetimeGeneration = 1u;
    partition.epoch.value = epoch;
    partition.sampledAtMs = sampledAtMs;
    partition.completeness = GroupRaid::ObservationCompleteness::Complete;
    partition.memberCount = watchedActorGuid == fixture.bot.guid ? 1u : 2u;
    partition.fresh = true;
    partition.usable = true;
    observation.partitions.push_back(partition);

    auto addMember = [&](Guid actorGuid, bool watched, float x)
    {
        GroupRaid::GroupRaidObservationMember member;
        member.rosterMember.guid = actorGuid;
        member.completeness = GroupRaid::ObservationCompleteness::Complete;
        member.hasMapObservation = true;
        member.partition = partition.partition;
        member.mapObservation.memberGuid = actorGuid;
        member.mapObservation.bindingGeneration.value = 1u;
        member.mapObservation.validFields =
            GroupRaid::MemberFieldPosition | GroupRaid::MemberFieldAuras;
        member.mapObservation.x = x;
        member.mapObservation.y = 0.0f;
        member.mapObservation.z = 0.0f;
        member.mapObservation.orientation = 0.0f;
        // The watched actor has Partial Aura evidence in the incomplete case;
        // the teammate's independently complete empty list stays Complete.
        member.mapObservation.auraCompleteness =
            watched && !auraComplete
            ? GroupRaid::ObservationCompleteness::Partial
            : GroupRaid::ObservationCompleteness::Complete;
        if (watched)
        {
            GroupRaid::MapMemberAuraObservation watchAura;
            watchAura.spellId = 24314u;
            watchAura.casterGuid = 9000u;
            watchAura.stackCount = 1u;
            watchAura.stackCountKnown = true;
            watchAura.remainingMs = 5000u;
            watchAura.remainingTimeKnown = true;
            member.mapObservation.auras.push_back(watchAura);
            if (fearActive)
            {
                GroupRaid::MapMemberAuraObservation fearAura = watchAura;
                fearAura.spellId = 19134u;
                fearAura.remainingMs = 500u;
                member.mapObservation.auras.push_back(fearAura);
            }
        }
        observation.members.push_back(member);
    };
    addMember(watchedActorGuid, true, playerX);
    if (watchedActorGuid != fixture.bot.guid)
        addMember(fixture.bot.guid, false, 1.0f);
    snapshot.groupRaidObservation = observation;

    HostileSnapshot mandokir;
    mandokir.guid = 9000u;
    mandokir.entry = 11382u;
    mandokir.alive = true;
    mandokir.positionValid = true;
    mandokir.x = 20.0f;
    mandokir.y = 20.0f;
    snapshot.hostiles.push_back(mandokir);
    return snapshot;
}

HardActionConstraint const* FindConstraint(
    HardActionConstraintSet const& set, Guid actorGuid,
    HardActionConstraintKind kind)
{
    for (HardActionConstraint const& constraint : set.constraints)
        if (constraint.actorGuid == actorGuid && constraint.kind == kind)
            return &constraint;
    return nullptr;
}

void TestHardConstraintMovementRecoveryStopsOnlyOwnedPointMovement()
{
    auto exercise = [](
        HardActionConstraintKind kind,
        HardActionConstraintCoverage coverage,
        bool markActorIncomplete,
        bool ownsRequest,
        bool expectCandidate,
        bool expectExecuted,
        bool expired)
    {
        Fixture fixture;
        StartHardConstraintTestEncounter(fixture);
        fixture.bot.pointMovementRequestIdentity = 81001u;
        fixture.bot.pointMovementPointId = 27u;

        MockStopPointMovementRuntime runtime;
        runtime.expectedActorGuid = fixture.bot.guid;
        runtime.expectedRequestIdentity = fixture.bot.pointMovementRequestIdentity;
        runtime.expectedPointId = fixture.bot.pointMovementPointId;
        runtime.expectedEncounterId = fixture.coordinator.GetEncounterId();
        runtime.expectedMapId = fixture.snapshot.mapId;
        runtime.expectedInstanceId = fixture.snapshot.instanceId;
        runtime.ownsRequest = ownsRequest;

        DecisionContext context(
            fixture.snapshot, fixture.bot, fixture.coordinator, 1100u,
            nullptr, nullptr, nullptr, nullptr, &runtime);
        assert(context.encounter.active && context.encounter.encounterId);

        HardActionConstraintSet& set = fixture.snapshot.hardActionConstraints;
        set.coverage = coverage;
        set.snapshotEpoch = fixture.snapshot.epoch;
        if (markActorIncomplete)
            set.incompleteActorGuids.push_back(fixture.bot.guid);

        HardActionConstraint constraint;
        constraint.actorGuid = fixture.bot.guid;
        constraint.encounterId = context.encounter.encounterId;
        constraint.observedAtMs = expired ? 1000u : 1100u;
        constraint.lifetimeMs = expired ? 50u : 5000u;
        constraint.kind = kind;
        if (kind == HardActionConstraintKind::StayWithinRadius2D ||
            kind == HardActionConstraintKind::StayOutsideRadius2D)
        {
            constraint.anchorX = fixture.bot.x;
            constraint.anchorY = fixture.bot.y;
            constraint.radiusYards = 2.0f;
        }
        else if (kind == HardActionConstraintKind::NoAutoAttackAgainst)
            constraint.referenceGuid = 9000u;
        set.constraints.push_back(constraint);
        assert(set.IsValidForSnapshot(fixture.snapshot.epoch));

        std::shared_ptr<Strategy> strategy(
            new Strategy("hard_constraint_movement_recovery_test"));
        strategy->AddTrigger(std::shared_ptr<Trigger>(
            new HardConstraintMovementRecoveryTrigger()));
        PartyBotEngine::PartyBotEngine engine;
        assert(engine.RegisterAction(
            std::shared_ptr<Action>(new StopPointMovementAction())));
        engine.AddStrategy(strategy);

        DecisionReport report = engine.Evaluate(context);
        if (!expectCandidate)
        {
            assert(report.candidates.empty());
            assert(report.selectedIndices.empty());
            assert(runtime.startCount == 0u && runtime.inspectCount == 0u);
            return;
        }

        assert(report.candidates.size() == 1u);
        assert(report.candidates[0].candidate.actionName ==
               "core_stop_point_movement");
        assert(report.candidates[0].candidate.channel == ActionChannel::Movement);
        assert(HasActionCapability(
            report.candidates[0].candidate.capabilities,
            ActionCapabilityMovementCancellation));

        if (!ownsRequest)
        {
            assert(report.selectedIndices.empty());
            assert(report.candidates[0].status == CandidateStatus::RejectedImpossible);
            assert(runtime.startCount == 0u && runtime.inspectCount == 0u);
            return;
        }

        assert(report.selectedIndices.size() == 1u);
        assert(report.candidates[0].status == CandidateStatus::Selected);
        engine.ExecuteSelected(context, report);
        assert(report.candidates[0].status == CandidateStatus::Executed);
        assert(runtime.ownershipChecks >= 2u);
        assert(runtime.inspectCount == 1u);
        assert(runtime.startCount == (expectExecuted ? 1u : 0u));
        assert(runtime.lastIdentity.actor.guid == fixture.bot.guid);
        assert(runtime.lastIdentity.requestIdentity == 81001u);
        assert(runtime.lastIdentity.pointId == 27u);
        assert(runtime.lastIdentity.encounterId == context.encounter.encounterId);
    };

    // A known Complete spatial constraint may retire the exact current request.
    exercise(HardActionConstraintKind::NoMovement,
             HardActionConstraintCoverage::Complete,
             false, true, true, true, false);

    // Safe stop-only recovery remains available under Partial actor coverage;
    // ordinary progress-making Movement candidates still fail closed.
    exercise(HardActionConstraintKind::StayWithinRadius2D,
             HardActionConstraintCoverage::Partial,
             true, true, true, true, false);

    // AvoidCircle can cancel a currently owned movement generator, but it
    // remains a stop-only recovery action under Partial actor coverage.
    exercise(HardActionConstraintKind::StayOutsideRadius2D,
             HardActionConstraintCoverage::Partial,
             true, true, true, true, false);

    // The trigger is positive-only: combat/threat constraints alone do not stop movement.
    exercise(HardActionConstraintKind::NoAutoAttackAgainst,
             HardActionConstraintCoverage::Complete,
             false, true, false, false, false);

    // An expired spatial row cannot trigger a cancellation.
    exercise(HardActionConstraintKind::NoMovement,
             HardActionConstraintCoverage::Complete,
             false, true, false, false, true);

    // A request not owned by this Bot's Engine bridge is never stopped.
    exercise(HardActionConstraintKind::NoMovement,
             HardActionConstraintCoverage::Complete,
             false, false, true, false, false);

    // The capability bit alone is not authority to bypass Partial. A
    // current spatial row for this exact actor/encounter is also required.
    {
        Fixture fixture;
        StartHardConstraintTestEncounter(fixture);
        DecisionContext context(
            fixture.snapshot, fixture.bot, fixture.coordinator, 1100u);
        ActionCandidate cancellation = Candidate(
            "untrusted_movement_cancellation", 1000.0f, ActionChannel::Movement);
        cancellation.capabilities = ActionCapabilityMovementCancellation;
        ThreatImpactEstimate noThreat;
        noThreat.completeness = ThreatImpactCompleteness::NoThreat;
        noThreat.snapshotEpoch = fixture.snapshot.epoch;

        HardActionConstraintSet partial;
        partial.coverage = HardActionConstraintCoverage::Partial;
        partial.snapshotEpoch = fixture.snapshot.epoch;
        partial.incompleteActorGuids.push_back(fixture.bot.guid);
        assert(EvaluateHardActionConstraints(
            partial, fixture.snapshot.epoch, context.encounter.encounterId,
            fixture.bot.guid, cancellation, noThreat, 1100u) ==
            HardActionConstraintResult::IncompleteCoverage);

        HardActionConstraint unrelated;
        unrelated.actorGuid = fixture.bot.guid;
        unrelated.referenceGuid = 9000u;
        unrelated.encounterId = context.encounter.encounterId;
        unrelated.observedAtMs = 1100u;
        unrelated.lifetimeMs = 5000u;
        unrelated.kind = HardActionConstraintKind::NoAutoAttackAgainst;
        partial.constraints.push_back(unrelated);
        assert(EvaluateHardActionConstraints(
            partial, fixture.snapshot.epoch, context.encounter.encounterId,
            fixture.bot.guid, cancellation, noThreat, 1100u) ==
            HardActionConstraintResult::IncompleteCoverage);

        HardActionConstraint spatial;
        spatial.actorGuid = fixture.bot.guid;
        spatial.encounterId = context.encounter.encounterId;
        spatial.observedAtMs = 1100u;
        spatial.lifetimeMs = 5000u;
        spatial.kind = HardActionConstraintKind::NoMovement;
        partial.constraints.push_back(spatial);
        assert(EvaluateHardActionConstraints(
            partial, fixture.snapshot.epoch, context.encounter.encounterId,
            fixture.bot.guid, cancellation, noThreat, 1100u) ==
            HardActionConstraintResult::Allowed);

        partial.constraints.back().observedAtMs = 1000u;
        partial.constraints.back().lifetimeMs = 50u;
        assert(EvaluateHardActionConstraints(
            partial, fixture.snapshot.epoch, context.encounter.encounterId,
            fixture.bot.guid, cancellation, noThreat, 1100u) ==
            HardActionConstraintResult::IncompleteCoverage);
    }
}

void TestMandokirWatchBuildsScopedConstraintsAndTracksFearReanchor()
{
    Fixture fixture;
    StartHardConstraintTestEncounter(fixture);
    std::uint64_t const encounterId = fixture.coordinator.GetEncounterId();
    Guid const watchedHumanGuid = fixture.bot.guid + 1000u;
    EncounterContent::ZulGurub::MandokirWatchProvider provider;
    HardActionConstraintSet initialSet;

    // Shared Group/Raid evidence may describe a Human, not only the Bot
    // currently executing the decision cycle.
    PartySnapshot initial = MakeMandokirWatchSnapshot(
        fixture, 7u, 1000u, false, true, 0.0f, watchedHumanGuid);
    assert(provider.Build(initial, encounterId, 1000u, initialSet));
    assert(initialSet.coverage == HardActionConstraintCoverage::Complete);
    assert(initialSet.snapshotEpoch == 7u);
    assert(FindConstraint(initialSet, watchedHumanGuid,
                          HardActionConstraintKind::NoMovement));
    assert(FindConstraint(initialSet, watchedHumanGuid,
                          HardActionConstraintKind::NoAutoAttackAgainst));
    assert(FindConstraint(initialSet, watchedHumanGuid,
                          HardActionConstraintKind::NoThreatIncreaseAgainst));

    ThreatImpactEstimate noThreat;
    noThreat.completeness = ThreatImpactCompleteness::NoThreat;
    noThreat.snapshotEpoch = initialSet.snapshotEpoch;

    ActionCandidate movement = Candidate("move_while_watched", 10.0f,
                                         ActionChannel::Movement);
    assert(EvaluateHardActionConstraints(
        initialSet, initialSet.snapshotEpoch, encounterId,
        watchedHumanGuid, movement, noThreat, 1000u) ==
        HardActionConstraintResult::MovementForbidden);

    ActionCandidate cast = Candidate("test_cast", 20.0f,
                                     ActionChannel::GlobalCooldown);
    // A non-threatening cast is not forbidden merely because Watch is active.
    cast.capabilities = ActionCapabilitySpellCast;
    assert(EvaluateHardActionConstraints(
        initialSet, initialSet.snapshotEpoch, encounterId,
        watchedHumanGuid, cast, noThreat, 1000u) ==
        HardActionConstraintResult::Allowed);

    ActionCandidate attack = Candidate("arbitrary_attack_action", 20.0f,
                                       ActionChannel::Targeting);
    attack.capabilities = ActionCapabilityAutoAttack;
    attack.targetGuid = 9000u;
    assert(EvaluateHardActionConstraints(
        initialSet, initialSet.snapshotEpoch, encounterId,
        watchedHumanGuid, attack, noThreat, 1000u) ==
        HardActionConstraintResult::AutoAttackForbidden);

    ActionCandidate attackOtherAdd = attack;
    attackOtherAdd.targetGuid = 9001u;
    assert(EvaluateHardActionConstraints(
        initialSet, initialSet.snapshotEpoch, encounterId,
        watchedHumanGuid, attackOtherAdd, noThreat, 1000u) ==
        HardActionConstraintResult::Allowed);

    ActionCandidate attackUnknownTarget = attack;
    attackUnknownTarget.targetGuid = 0;
    assert(EvaluateHardActionConstraints(
        initialSet, initialSet.snapshotEpoch, encounterId,
        watchedHumanGuid, attackUnknownTarget, noThreat, 1000u) ==
        HardActionConstraintResult::AutoAttackForbidden);

    // Diagnostic names do not grant semantics; typed capabilities do.
    ActionCandidate nameOnly = Candidate("core_attack_target", 20.0f,
                                         ActionChannel::Targeting);
    assert(EvaluateHardActionConstraints(
        initialSet, initialSet.snapshotEpoch, encounterId,
        watchedHumanGuid, nameOnly, noThreat, 1000u) ==
        HardActionConstraintResult::Allowed);

    ThreatImpactEstimate predictedThreat;
    predictedThreat.completeness = ThreatImpactCompleteness::Complete;
    predictedThreat.snapshotEpoch = initialSet.snapshotEpoch;
    predictedThreat.impacts.push_back({
        watchedHumanGuid, 9000u, 5.0f,
        ThreatImpactSource::DirectDamage, ThreatImpactBound::UpperBound});
    ActionCandidate harmful = Candidate(
        "candidate_with_predicted_threat", 20.0f, ActionChannel::Utility);
    harmful.capabilities = ActionCapabilitySpellCast;
    assert(EvaluateHardActionConstraints(
        initialSet, initialSet.snapshotEpoch, encounterId,
        watchedHumanGuid, harmful, predictedThreat, 1000u) ==
        HardActionConstraintResult::ThreatIncreaseAgainstProtectedHostile);

    PartySnapshot fearSample = MakeMandokirWatchSnapshot(
        fixture, 8u, 1100u, true, true, 5.0f, watchedHumanGuid);
    HardActionConstraintSet fearSet;
    assert(provider.Build(fearSample, encounterId, 1100u, fearSet));
    HardActionConstraint const* fearMovement = FindConstraint(
        fearSet, watchedHumanGuid, HardActionConstraintKind::StayWithinRadius2D);
    assert(fearSet.coverage == HardActionConstraintCoverage::Complete);
    assert(fearMovement && fearMovement->anchorX == 5.0f &&
           fearMovement->radiusYards == 8.0f);

    PartySnapshot afterFear = MakeMandokirWatchSnapshot(
        fixture, 9u, 1200u, false, true, 6.0f, watchedHumanGuid);
    HardActionConstraintSet afterFearSet;
    assert(provider.Build(afterFear, encounterId, 1200u, afterFearSet));
    HardActionConstraint const* resetMovement = FindConstraint(
        afterFearSet, watchedHumanGuid,
        HardActionConstraintKind::StayWithinRadius2D);
    assert(resetMovement && resetMovement->anchorX == 5.0f &&
           resetMovement->radiusYards == 2.0f);

    // Partial Aura evidence cannot prove Watch ended. Only that actor is held
    // fail-closed; the fully observed teammate remains free to act.
    PartySnapshot partial = MakeMandokirWatchSnapshot(
        fixture, 10u, 1300u, false, false, 6.0f, watchedHumanGuid);
    partial.groupRaidObservation.members[0].mapObservation.auras.clear();
    HardActionConstraintSet partialSet;
    assert(provider.Build(partial, encounterId, 1300u, partialSet));
    assert(partialSet.coverage == HardActionConstraintCoverage::Partial);
    assert(partialSet.incompleteActorGuids.size() == 1u &&
           partialSet.incompleteActorGuids.front() == watchedHumanGuid);
    assert(FindConstraint(partialSet, watchedHumanGuid,
                          HardActionConstraintKind::StayWithinRadius2D));
    assert(EvaluateHardActionConstraints(
        partialSet, partialSet.snapshotEpoch, encounterId,
        watchedHumanGuid, cast, noThreat, 1300u) ==
        HardActionConstraintResult::IncompleteCoverage);
    assert(EvaluateHardActionConstraints(
        partialSet, partialSet.snapshotEpoch, encounterId,
        fixture.bot.guid, cast, noThreat, 1300u) ==
        HardActionConstraintResult::Allowed);

    PartySnapshot ended = MakeMandokirWatchSnapshot(
        fixture, 11u, 1400u, false, true, 6.0f, watchedHumanGuid);
    ended.groupRaidObservation.members[0].mapObservation.auras.clear();
    HardActionConstraintSet endedSet;
    assert(provider.Build(ended, encounterId, 1400u, endedSet));
    assert(endedSet.coverage == HardActionConstraintCoverage::Complete);
    assert(endedSet.constraints.empty());
}

void TestHardActionConstraintsScopeMovementAndThreatAndRevalidateDispatch()
{
    // Movement is constrained by an exact actor/encounter/time row. Missing
    // destinations are unknown, not silently treated as stationary.
    {
        Fixture f;
        StartHardConstraintTestEncounter(f);
        DecisionContext context(f.snapshot, f.bot, f.coordinator, 1000);
        assert(context.encounter.encounterId != 0);
        f.snapshot.hardActionConstraints.coverage =
            HardActionConstraintCoverage::Complete;
        f.snapshot.hardActionConstraints.snapshotEpoch = f.snapshot.epoch;
        f.snapshot.hardActionConstraints.constraints.push_back(
            MakeStayWithinConstraint(f.bot.guid, context.encounter.encounterId,
                                     context.nowMs, 0.0f, 0.0f, 2.0f));

        PartyBotEngine::PartyBotEngine engine;
        auto allowed = std::make_shared<TestAction>("move_allowed");
        auto outside = std::make_shared<TestAction>("move_outside");
        auto unknownDestination = std::make_shared<TestAction>("move_unknown_destination");
        assert(engine.RegisterAction(allowed) && engine.RegisterAction(outside) &&
               engine.RegisterAction(unknownDestination));

        auto trigger = std::make_shared<TestTrigger>("hard_constraint_movement_trigger");
        ActionCandidate insideCandidate = Candidate(
            "move_allowed", 40.0f, ActionChannel::Movement);
        insideCandidate.hasDestination = true;
        insideCandidate.destinationX = 1.5f;
        insideCandidate.destinationY = 0.0f;
        trigger->generated.push_back(insideCandidate);

        ActionCandidate outsideCandidate = Candidate(
            "move_outside", 50.0f, ActionChannel::Movement);
        outsideCandidate.hasDestination = true;
        outsideCandidate.destinationX = 2.5f;
        outsideCandidate.destinationY = 0.0f;
        trigger->generated.push_back(outsideCandidate);
        trigger->generated.push_back(Candidate(
            "move_unknown_destination", 30.0f, ActionChannel::Movement));

        auto strategy = std::make_shared<Strategy>("hard_constraint_movement_strategy");
        strategy->AddTrigger(trigger);
        engine.AddStrategy(strategy);

        DecisionReport report = engine.Evaluate(context);
        assert(report.selectedIndices.size() == 1);
        assert(report.candidates.size() == 3);
        assert(report.candidates[0].status == CandidateStatus::Selected);
        assert(report.candidates[1].status == CandidateStatus::RejectedHardConstraint);
        assert(report.candidates[2].status == CandidateStatus::RejectedHardConstraint);
        assert(report.candidates[1].reason ==
               "hard_constraint_movement_outside_allowed_radius");
        assert(report.candidates[2].reason ==
               "hard_constraint_movement_destination_unknown");
        assert(SummarizeDecisionReport(report).hardConstraintVetoCount == 2u);
        engine.ExecuteSelected(context, report);
        assert(allowed->executeCount == 1u);
        assert(outside->executeCount == 0u && unknownDestination->executeCount == 0u);
    }

    // Threat suppression is scoped to the watched actor's increase against
    // one exact hostile. Other-hostile threat remains eligible; Unknown is vetoed.
    {
        Fixture f;
        StartHardConstraintTestEncounter(f);
        DecisionContext context(f.snapshot, f.bot, f.coordinator, 1000);
        Guid const mandokirGuid = 11382;
        f.snapshot.hardActionConstraints.coverage =
            HardActionConstraintCoverage::Complete;
        f.snapshot.hardActionConstraints.snapshotEpoch = f.snapshot.epoch;
        f.snapshot.hardActionConstraints.constraints.push_back(
            MakeNoThreatConstraint(f.bot.guid, context.encounter.encounterId,
                                   context.nowMs, mandokirGuid));

        PartyBotEngine::PartyBotEngine engine;
        auto bossThreat = std::make_shared<TestAction>("threat_mandokir");
        bossThreat->useThreatImpact = true;
        bossThreat->threatImpact.completeness = ThreatImpactCompleteness::Complete;
        bossThreat->threatImpact.reservationDurationMs = 1000u;
        bossThreat->threatImpact.impacts.push_back({
            f.bot.guid, mandokirGuid, 5.0f,
            ThreatImpactSource::DirectDamage, ThreatImpactBound::UpperBound});
        auto otherThreat = std::make_shared<TestAction>("threat_other");
        otherThreat->useThreatImpact = true;
        otherThreat->threatImpact.completeness = ThreatImpactCompleteness::Complete;
        otherThreat->threatImpact.reservationDurationMs = 1000u;
        otherThreat->threatImpact.impacts.push_back({
            f.bot.guid, 11383, 5.0f,
            ThreatImpactSource::DirectDamage, ThreatImpactBound::UpperBound});
        auto unknownThreat = std::make_shared<TestAction>("threat_unknown");
        unknownThreat->returnDefaultUnknown = true;
        assert(engine.RegisterAction(bossThreat) && engine.RegisterAction(otherThreat) &&
               engine.RegisterAction(unknownThreat));

        auto trigger = std::make_shared<TestTrigger>("hard_constraint_threat_trigger");
        trigger->generated.push_back(Candidate(
            "threat_mandokir", 50.0f, ActionChannel::GlobalCooldown));
        trigger->generated.push_back(Candidate(
            "threat_other", 40.0f, ActionChannel::Utility));
        trigger->generated.push_back(Candidate(
            "threat_unknown", 30.0f, ActionChannel::Targeting));
        auto strategy = std::make_shared<Strategy>("hard_constraint_threat_strategy");
        strategy->AddTrigger(trigger);
        engine.AddStrategy(strategy);

        DecisionReport report = engine.Evaluate(context);
        assert(report.candidates.size() == 3);
        assert(report.candidates[0].status == CandidateStatus::RejectedHardConstraint);
        assert(report.candidates[0].reason ==
               "hard_constraint_threat_increase_against_protected_hostile");
        assert(report.candidates[1].status != CandidateStatus::RejectedHardConstraint);
        assert(report.candidates[2].status == CandidateStatus::RejectedHardConstraint);
        assert(report.candidates[2].reason == "hard_constraint_threat_estimate_unknown");
        assert(SummarizeDecisionReport(report).hardConstraintVetoCount == 2u);
    }

    // A Partial source cannot be interpreted as an empty constraint list.
    // The default NotConfigured state remains a separate no-provider case.
    {
        Fixture f;
        StartHardConstraintTestEncounter(f);
        DecisionContext context(f.snapshot, f.bot, f.coordinator, 1000);
        f.snapshot.hardActionConstraints.coverage =
            HardActionConstraintCoverage::Partial;
        f.snapshot.hardActionConstraints.snapshotEpoch = f.snapshot.epoch;

        PartyBotEngine::PartyBotEngine engine;
        auto action = std::make_shared<TestAction>("partial_constraint_safe_looking_action");
        assert(engine.RegisterAction(action));
        auto trigger = std::make_shared<TestTrigger>("partial_constraint_trigger");
        trigger->generated.push_back(Candidate(
            "partial_constraint_safe_looking_action", 20.0f, ActionChannel::Utility));
        auto strategy = std::make_shared<Strategy>("partial_constraint_strategy");
        strategy->AddTrigger(trigger);
        engine.AddStrategy(strategy);
        DecisionReport report = engine.Evaluate(context);
        assert(report.candidates.size() == 1);
        assert(report.candidates[0].status == CandidateStatus::RejectedHardConstraint);
        assert(report.candidates[0].reason == "hard_constraint_source_partial");
        assert(report.selectedIndices.empty());
    }

    // Immediate Selected candidates are checked again after scoring, before
    // any reservation or adapter call.
    {
        Fixture f;
        StartHardConstraintTestEncounter(f);
        DecisionContext context(f.snapshot, f.bot, f.coordinator, 1000);
        PartyBotEngine::PartyBotEngine engine;
        auto action = std::make_shared<TestAction>("dispatch_revalidation_action");
        assert(engine.RegisterAction(action));
        auto trigger = std::make_shared<TestTrigger>("dispatch_revalidation_trigger");
        trigger->generated.push_back(Candidate(
            "dispatch_revalidation_action", 20.0f, ActionChannel::Utility));
        auto strategy = std::make_shared<Strategy>("dispatch_revalidation_strategy");
        strategy->AddTrigger(trigger);
        engine.AddStrategy(strategy);
        DecisionReport report = engine.Evaluate(context);
        assert(report.selectedIndices.size() == 1);
        assert(action->executeCount == 0u);

        f.snapshot.hardActionConstraints.coverage =
            HardActionConstraintCoverage::Partial;
        f.snapshot.hardActionConstraints.snapshotEpoch = f.snapshot.epoch;
        engine.ExecuteSelected(context, report);
        assert(action->executeCount == 0u);
        assert(report.candidates[0].status == CandidateStatus::RejectedHardConstraint);
        assert(report.candidates[0].actionResult == ActionResult::Skipped);
        assert(report.candidates[0].reason == "hard_constraint_source_partial");
    }

    // Pending actions are re-scored with the new context; a newly partial
    // constraint source rejects the queued work before dispatch.
    {
        Fixture f;
        StartHardConstraintTestEncounter(f);
        DecisionContext initialContext(f.snapshot, f.bot, f.coordinator, 1000);
        PartyBotEngine::PartyBotEngine engine;
        auto action = std::make_shared<TestAction>("pending_constraint_action");
        action->pendingLifetimeMs = 1000u;
        assert(engine.RegisterAction(action));
        ActionCandidate candidate = Candidate(
            "pending_constraint_action", 20.0f, ActionChannel::Utility);
        assert(engine.QueuePendingAction(initialContext, candidate) ==
               PendingActionEnqueueResult::Queued);

        f.snapshot.hardActionConstraints.coverage =
            HardActionConstraintCoverage::Partial;
        f.snapshot.hardActionConstraints.snapshotEpoch = f.snapshot.epoch;
        DecisionContext currentContext(f.snapshot, f.bot, f.coordinator, 1100);
        DecisionReport emptyReport;
        emptyReport.snapshotEpoch = f.snapshot.epoch;
        PendingActionDispatchSummary dispatch =
            engine.ExecuteDecisionCycle(currentContext, emptyReport);
        assert(dispatch.rejected == 1u);
        assert(action->executeCount == 0u);
        assert(engine.GetPendingActionCount() == 0u);
    }
}

// A queued auto-attack is not grandfathered by the snapshot that enqueued it.
// On the next owning decision frame the exact current hard constraint must
// veto Mandokir/unknown targets while preserving attacks on unrelated adds.
void TestSpatialPartialCoverageOnlyBlocksMovementChannel()
{
    Fixture fixture;
    StartHardConstraintTestEncounter(fixture);
    std::uint64_t const encounterId = fixture.coordinator.GetEncounterId();

    HardActionConstraintSet spatialPartial;
    spatialPartial.snapshotEpoch = fixture.snapshot.epoch;
    spatialPartial.coverage = HardActionConstraintCoverage::Partial;
    spatialPartial.incompleteActionChannels =
        1u << static_cast<std::uint8_t>(ActionChannel::Movement);
    assert(spatialPartial.IsValidForSnapshot(fixture.snapshot.epoch));

    ThreatImpactEstimate noThreat;
    noThreat.completeness = ThreatImpactCompleteness::NoThreat;
    noThreat.snapshotEpoch = fixture.snapshot.epoch;

    ActionCandidate movement = Candidate(
        "spatial_partial_move", 10.0f, ActionChannel::Movement);
    assert(EvaluateHardActionConstraints(
        spatialPartial, fixture.snapshot.epoch, encounterId,
        fixture.bot.guid, movement, noThreat, 1000u) ==
        HardActionConstraintResult::IncompleteCoverage);

    ActionCandidate cast = Candidate(
        "spatial_partial_cast", 20.0f, ActionChannel::GlobalCooldown);
    cast.capabilities = ActionCapabilitySpellCast;
    assert(EvaluateHardActionConstraints(
        spatialPartial, fixture.snapshot.epoch, encounterId,
        fixture.bot.guid, cast, noThreat, 1000u) ==
        HardActionConstraintResult::Allowed);

    ActionCandidate target = Candidate(
        "spatial_partial_target", 15.0f, ActionChannel::Targeting);
    assert(EvaluateHardActionConstraints(
        spatialPartial, fixture.snapshot.epoch, encounterId,
        fixture.bot.guid, target, noThreat, 1000u) ==
        HardActionConstraintResult::Allowed);

    ActionCandidate utility = Candidate(
        "spatial_partial_utility", 15.0f, ActionChannel::Utility);
    utility.capabilities = ActionCapabilityItemUse;
    assert(EvaluateHardActionConstraints(
        spatialPartial, fixture.snapshot.epoch, encounterId,
        fixture.bot.guid, utility, noThreat, 1000u) ==
        HardActionConstraintResult::Allowed);

    HardActionConstraintSet globalPartial;
    globalPartial.snapshotEpoch = fixture.snapshot.epoch;
    globalPartial.coverage = HardActionConstraintCoverage::Partial;
    assert(globalPartial.IsValidForSnapshot(fixture.snapshot.epoch));
    assert(EvaluateHardActionConstraints(
        globalPartial, fixture.snapshot.epoch, encounterId,
        fixture.bot.guid, cast, noThreat, 1000u) ==
        HardActionConstraintResult::IncompleteCoverage);

    spatialPartial.incompleteActionChannels |= 1u << 12u;
    assert(!spatialPartial.IsValidForSnapshot(fixture.snapshot.epoch));
}

void TestPendingAutoAttackConstraintRevalidatesAgainstCurrentSnapshot()
{
    auto exercise = [](Guid targetGuid, bool shouldExecute)
    {
        Fixture fixture;
        StartHardConstraintTestEncounter(fixture);
        DecisionContext initialContext(
            fixture.snapshot, fixture.bot, fixture.coordinator, 1000u);
        PartyBotEngine::PartyBotEngine engine;
        auto action = std::make_shared<TestAction>("pending_watch_auto_attack");
        action->pendingLifetimeMs = 2000u;
        assert(engine.RegisterAction(action));

        ActionCandidate candidate = Candidate(
            "pending_watch_auto_attack", 20.0f, ActionChannel::Targeting);
        candidate.capabilities = ActionCapabilityAutoAttack;
        candidate.targetGuid = targetGuid;
        assert(engine.QueuePendingAction(initialContext, candidate) ==
               PendingActionEnqueueResult::Queued);
        assert(action->executeCount == 0u);

        // Same Group/Map/Instance/owner/encounter, but a fresh snapshot epoch
        // now carries the Provider's current actor-scoped boss constraint.
        ++fixture.snapshot.epoch;
        HardActionConstraintSet& set = fixture.snapshot.hardActionConstraints;
        set.coverage = HardActionConstraintCoverage::Complete;
        set.snapshotEpoch = fixture.snapshot.epoch;
        HardActionConstraint constraint;
        constraint.actorGuid = fixture.bot.guid;
        constraint.referenceGuid = 9000u;
        constraint.encounterId = fixture.coordinator.GetEncounterId();
        constraint.observedAtMs = 1100u;
        constraint.lifetimeMs = 5000u;
        constraint.kind = HardActionConstraintKind::NoAutoAttackAgainst;
        assert(constraint.IsValid());
        set.constraints.push_back(constraint);
        assert(set.IsValidForSnapshot(fixture.snapshot.epoch));

        DecisionContext currentContext(
            fixture.snapshot, fixture.bot, fixture.coordinator, 1100u);
        PendingActionDispatchSummary const dispatch =
            engine.ExecutePendingActions(currentContext);
        assert(dispatch.dequeued == 1u);
        assert(engine.GetPendingActionCount() == 0u);
        if (shouldExecute)
        {
            assert(dispatch.rejected == 0u);
            assert(dispatch.selected == 1u && dispatch.executed == 1u);
            assert(action->executeCount == 1u);
        }
        else
        {
            assert(dispatch.rejected == 1u);
            assert(dispatch.selected == 0u && dispatch.executed == 0u);
            assert(action->executeCount == 0u);
        }
    };

    exercise(9000u, false); // Mandokir itself
    exercise(9001u, true);  // an unrelated add remains attackable
    exercise(0u, false);    // an unresolved target fails closed
}

bool PublishDirectHealAssignmentFixture(
    Fixture& fixture, Guid targetGuid, std::uint32_t spellId,
    std::uint32_t groupId, std::uint64_t groupGeneration,
    std::uint64_t bindingGeneration, std::uint32_t nowMs,
    std::shared_ptr<PartyBotEngine::GroupRaid::GroupRaidAssignmentAuthority>& authority,
    PartyBotEngine::GroupRaid::AuthorizedAssignment& assigned,
    bool startAssignment = true,
    std::uint32_t assignmentLifetimeMs = 10000u)
{
    using namespace PartyBotEngine::GroupRaid;
    fixture.snapshot.groupId = groupId;
    fixture.snapshot.groupIdentity.coreGroupId = groupId;
    fixture.snapshot.groupIdentity.generation = groupGeneration;
    fixture.snapshot.capturedAtMs = nowMs;
    fixture.bot.isPlayerBot = true;
    fixture.bot.classId = 5u;
    fixture.bot.roleId = static_cast<std::uint8_t>(PartyRole::Healer);
    fixture.bot.online = true;
    fixture.bot.alive = true;
    fixture.bot.mapId = fixture.snapshot.mapId;
    fixture.bot.instanceId = fixture.snapshot.instanceId;
    fixture.bot.directHealSpells = {{spellId, 120u, 25u}};

    GroupRosterObservation roster;
    roster.group = fixture.snapshot.groupIdentity;
    roster.sampledAtMs = nowMs;
    roster.completeness = ObservationCompleteness::Complete;
    roster.rosterType = GroupRosterType::Party;
    GroupRosterMember owner;
    owner.guid = fixture.bot.guid;
    owner.participantKind = GroupParticipantKind::Bot;
    owner.participantProvenance = GroupParticipantProvenance::PlayerBotRegistry;
    GroupRosterMember recipient;
    recipient.guid = targetGuid;
    recipient.participantKind = GroupParticipantKind::Human;
    recipient.participantProvenance = GroupParticipantProvenance::LiveWorldSession;
    roster.members = {owner, recipient};

    GroupRosterRegistry::Instance().ClearForTests();
    GroupRaidObservationRegistry::Instance().ClearForTests();
    GroupRosterRegistry::Instance().PublishFrame({roster});
    GroupRosterCursor rosterCursor;
    if (!GroupRosterRegistry::Instance().CopyCurrentComplete(
            fixture.snapshot.groupIdentity, rosterCursor))
        return false;

    MapMemberPartitionObservation partition;
    partition.group = fixture.snapshot.groupIdentity;
    partition.membership = rosterCursor.membership;
    partition.partition.mapId = fixture.snapshot.mapId;
    partition.partition.instanceId = fixture.snapshot.instanceId;
    partition.partition.lifetimeGeneration = 1u;
    partition.epoch.value = 1u;
    partition.sampledAtMs = nowMs;
    partition.completeness = ObservationCompleteness::Complete;

    MapMemberObservation ownerObservation;
    ownerObservation.memberGuid = fixture.bot.guid;
    ownerObservation.bindingGeneration.value = bindingGeneration;
    ownerObservation.validFields = MemberFieldHealthResources |
        MemberFieldHealerIdentity | MemberFieldHealSpellProfiles;
    ownerObservation.health = fixture.bot.health ? fixture.bot.health : 100u;
    ownerObservation.maxHealth = fixture.bot.maxHealth ? fixture.bot.maxHealth : 100u;
    ownerObservation.power = fixture.bot.power;
    ownerObservation.maxPower = fixture.bot.maxPower ? fixture.bot.maxPower : 500u;
    ownerObservation.classId = fixture.bot.classId;
    ownerObservation.isHealerBot = true;
    ownerObservation.alive = true;
    MapMemberDirectHealSpellProfile profile;
    profile.spellId = spellId;
    profile.baseHealing = 120u;
    profile.manaCost = 25u;
    profile.castTimeMs = 0u;
    profile.supportedSingleTargetDirect = true;
    ownerObservation.directHealSpellProfiles.push_back(profile);

    MapMemberObservation targetObservation;
    targetObservation.memberGuid = targetGuid;
    targetObservation.bindingGeneration.value = 1u;
    targetObservation.validFields = MemberFieldHealthResources;
    PartyMemberSnapshot const* target = fixture.snapshot.FindMember(targetGuid);
    targetObservation.health = target ? target->health : 50u;
    targetObservation.maxHealth = target ? target->maxHealth : 100u;
    targetObservation.alive = true;
    partition.members = {ownerObservation, targetObservation};

    MapMemberPartitionCursor mapCursor;
    if (ApplyMapMemberPartitionObservation(mapCursor, partition) !=
        MapMemberPartitionApplyResult::AcceptedComplete)
        return false;

    GroupRaidObservationRegistry::Instance().BeginFrame();
    std::vector<MapMemberPartitionCursor> partitions{mapCursor};
    GroupRaidReductionResult const reduced =
        GroupRaidObservationRegistry::Instance().ReduceAndPublish(
            rosterCursor, partitions, nowMs);
    GroupRaidObservationRegistry::Instance().EndFrame();
    if (reduced != GroupRaidReductionResult::AcceptedComplete)
        return false;

    GroupRaidObservation observation;
    if (!GroupRaidObservationRegistry::Instance().CopyCurrent(
            fixture.snapshot.groupIdentity, rosterCursor.membership,
            nowMs, GroupRaidObservationRegistry::DefaultMaxSourceAgeMs,
            observation))
        return false;
    fixture.snapshot.groupRoster = rosterCursor;
    fixture.snapshot.hasCompleteGroupRoster = true;
    fixture.snapshot.groupRaidObservation = observation;
    fixture.snapshot.hasGroupRaidObservation = true;

    authority = GroupRaidAssignmentAuthorityRegistry::Instance().Acquire(
        fixture.snapshot.groupIdentity);
    if (!authority ||
        authority->PublishObservation(observation) != AuthorityResult::Accepted)
        return false;

    AssignmentCandidate candidate;
    candidate.slot.responsibility = AssignmentResponsibility::Healer;
    candidate.slot.subjectGuid = targetGuid;
    candidate.ownerGuid = fixture.bot.guid;
    candidate.ownerBinding.value = bindingGeneration;
    candidate.priority = 100u;
    candidate.hasExpiry = true;
    candidate.expiresAtMs = nowMs + assignmentLifetimeMs;
    candidate.healSpellId = spellId;
    candidate.healCoverageAmount = 50u;
    candidate.healManaCost = 25u;
    candidate.healCastTimeMs = 0u;
    std::vector<AuthorizedAssignment> accepted;
    if (authority->Arbitrate({candidate}, nowMs, accepted) !=
            AuthorityResult::Accepted || accepted.size() != 1u)
        return false;
    assigned = accepted.front();
    if (!startAssignment)
        return true;

    AssignmentEvent start;
    start.kind = AssignmentEventKind::Start;
    start.group = assigned.lifecycle.group;
    start.membership = assigned.lifecycle.membership;
    start.id = assigned.lifecycle.id;
    start.generation = assigned.lifecycle.generation;
    start.actorGuid = fixture.bot.guid;
    start.actorBinding = candidate.ownerBinding;
    start.nowMs = nowMs + 1u;
    return authority->ApplyEvent(start) == AuthorityResult::Accepted;
}

ItemUseRequestDescriptor ItemUseRequest(
    std::uint32_t nowMs = 1000, std::uint32_t lifetimeMs = 5000)
{
    ItemUseRequestDescriptor request;
    request.actionId = 91;
    request.encounterId = 17;
    request.actorGuid = 100;
    request.itemGuid = 200;
    request.itemEntry = 118;
    request.requestedSpellSlot = ItemUseAggregateTracker::UnknownSlot;
    request.itemCountBefore = 1;
    request.startedAtMs = nowMs;
    request.lifetimeMs = lifetimeMs;
    return request;
}

void TestItemUseAggregateWaitsForFanoutClosure()
{
    ItemUseAggregateTracker tracker;
    ItemUseId root = {};
    assert(tracker.Begin(ItemUseRequest(), root) == ItemUseTrackerResult::Accepted);
    assert(static_cast<bool>(root));

    ItemUseChildId first = {}, second = {};
    assert(tracker.RegisterChild(root, 0, 439, false, first) ==
           ItemUseTrackerResult::Accepted);
    assert(tracker.RegisterChild(root, 2, 440, true, second) ==
           ItemUseTrackerResult::Accepted);
    assert(tracker.MarkSlotSkipped(root, 1) == ItemUseTrackerResult::Accepted);

    ItemUseTerminalEvent terminal;
    assert(tracker.RecordChildTerminal(root, first,
        ItemUseChildStatus::Succeeded, 1010, terminal) ==
        ItemUseTrackerResult::Accepted);
    // A synchronous first child does not close the logical item request.
    assert(tracker.GetPendingRootCount() == 1);
    assert(tracker.RecordChildTerminal(root, second,
        ItemUseChildStatus::Succeeded, 1011, terminal) ==
        ItemUseTrackerResult::Accepted);
    assert(tracker.GetPendingRootCount() == 1);

    assert(tracker.CloseDispatch(root, 1012, terminal) ==
           ItemUseTrackerResult::Completed);
    assert(terminal.itemUseId == root);
    assert(terminal.actionId == 91);
    assert(terminal.encounterId == 17);
    assert(terminal.status == ItemUseAggregateStatus::AllSucceeded);
    assert(terminal.childCount == 2);
    assert(terminal.completedChildCount == 2);
    assert(terminal.succeededChildCount == 2);
    assert(terminal.skippedSlotCount == 1);
    assert(terminal.children[0].childId == first);
    assert(terminal.children[0].slotIndex == 0);
    assert(terminal.children[0].spellId == 439);
    assert(!terminal.children[0].triggered);
    assert(terminal.children[0].status == ItemUseChildStatus::Succeeded);
    assert(terminal.children[0].terminalAtMs == 1010);
    assert(terminal.children[1].childId == second);
    assert(terminal.children[1].slotIndex == 2);
    assert(terminal.children[1].spellId == 440);
    assert(terminal.children[1].triggered);
    assert(terminal.children[1].status == ItemUseChildStatus::Succeeded);
    assert(terminal.children[1].terminalAtMs == 1011);
    assert(tracker.GetPendingRootCount() == 0);
    assert(tracker.RecordChildTerminal(root, first,
        ItemUseChildStatus::Succeeded, 1013, terminal) ==
        ItemUseTrackerResult::AlreadySettled);
}

void TestItemUseAggregateDelayedChildAndPartialOutcomes()
{
    ItemUseAggregateTracker tracker;
    ItemUseId root = {};
    assert(tracker.Begin(ItemUseRequest(), root) == ItemUseTrackerResult::Accepted);
    ItemUseChildId first = {}, delayed = {}, failed = {};
    assert(tracker.RegisterChild(root, 0, 439, false, first) ==
           ItemUseTrackerResult::Accepted);
    assert(tracker.RegisterChild(root, 1, 440, true, delayed) ==
           ItemUseTrackerResult::Accepted);
    assert(tracker.RegisterChild(root, 3, 441, true, failed) ==
           ItemUseTrackerResult::Accepted);

    ItemUseTerminalEvent terminal;
    assert(tracker.RecordChildTerminal(root, first,
        ItemUseChildStatus::Succeeded, 1010, terminal) ==
        ItemUseTrackerResult::Accepted);
    assert(tracker.RecordChildTerminal(root, failed,
        ItemUseChildStatus::Failed, 1011, terminal) ==
        ItemUseTrackerResult::Accepted);
    assert(tracker.CloseDispatch(root, 1012, terminal) ==
           ItemUseTrackerResult::Accepted);
    assert(tracker.GetPendingRootCount() == 1);

    // Dispatch is closed, but the root stays pending until the delayed child
    // reaches its own Core Spell terminal.
    assert(tracker.RecordChildTerminal(root, delayed,
        ItemUseChildStatus::Succeeded, 2500, terminal) ==
        ItemUseTrackerResult::Completed);
    assert(terminal.status == ItemUseAggregateStatus::PartialSuccess);
    assert(terminal.childCount == 3);
    assert(terminal.completedChildCount == 3);
    assert(terminal.succeededChildCount == 2);
    assert(terminal.failedChildCount == 1);
    assert(terminal.interruptedChildCount == 0);
}

void TestItemUseAggregateAllFailureAndInterruptStatuses()
{
    ItemUseAggregateTracker tracker;
    ItemUseTerminalEvent terminal;
    ItemUseId failedRoot = {};
    assert(tracker.Begin(ItemUseRequest(), failedRoot) == ItemUseTrackerResult::Accepted);
    ItemUseChildId failedA = {}, failedB = {};
    assert(tracker.RegisterChild(failedRoot, 0, 439, false, failedA) ==
           ItemUseTrackerResult::Accepted);
    assert(tracker.RegisterChild(failedRoot, 1, 440, true, failedB) ==
           ItemUseTrackerResult::Accepted);
    assert(tracker.RecordChildTerminal(failedRoot, failedA,
        ItemUseChildStatus::Failed, 1010, terminal) ==
        ItemUseTrackerResult::Accepted);
    assert(tracker.RecordChildTerminal(failedRoot, failedB,
        ItemUseChildStatus::Interrupted, 1011, terminal) ==
        ItemUseTrackerResult::Accepted);
    assert(tracker.CloseDispatch(failedRoot, 1012, terminal) ==
           ItemUseTrackerResult::Completed);
    assert(terminal.status == ItemUseAggregateStatus::AllFailed);
    assert(terminal.failedChildCount == 1);
    assert(terminal.interruptedChildCount == 1);

    ItemUseId interruptedRoot = {};
    assert(tracker.Begin(ItemUseRequest(2000), interruptedRoot) ==
           ItemUseTrackerResult::Accepted);
    ItemUseChildId interruptedA = {}, interruptedB = {};
    assert(tracker.RegisterChild(interruptedRoot, 0, 439, false, interruptedA) ==
           ItemUseTrackerResult::Accepted);
    assert(tracker.RegisterChild(interruptedRoot, 1, 440, true, interruptedB) ==
           ItemUseTrackerResult::Accepted);
    assert(tracker.RecordChildTerminal(interruptedRoot, interruptedA,
        ItemUseChildStatus::Interrupted, 2010, terminal) ==
        ItemUseTrackerResult::Accepted);
    assert(tracker.RecordChildTerminal(interruptedRoot, interruptedB,
        ItemUseChildStatus::Interrupted, 2011, terminal) ==
        ItemUseTrackerResult::Accepted);
    assert(tracker.CloseDispatch(interruptedRoot, 2012, terminal) ==
           ItemUseTrackerResult::Completed);
    assert(terminal.status == ItemUseAggregateStatus::AllInterrupted);
}

void TestItemUseAggregateRecordsMutationSeparately()
{
    ItemUseAggregateTracker tracker;
    ItemUseId root = {};
    assert(tracker.Begin(ItemUseRequest(), root) == ItemUseTrackerResult::Accepted);
    ItemUseChildId child = {};
    assert(tracker.RegisterChild(root, 0, 439, false, child) ==
           ItemUseTrackerResult::Accepted);

    ItemUseMutationEvent mutation;
    mutation.itemUseId = root;
    mutation.childId = child;
    mutation.itemGuid = 200;
    mutation.itemEntry = 118;
    mutation.kind = ItemUseMutationKind::ItemDestroyed;
    mutation.phase = ItemUseMutationPhase::BeforeEffects;
    mutation.beforeCount = 1;
    mutation.afterCount = 0;
    mutation.itemExistsAfter = false;
    mutation.occurredAtMs = 1010;
    assert(tracker.RecordMutation(mutation) == ItemUseTrackerResult::Accepted);

    ItemUseMutationEvent stackMutation = mutation;
    stackMutation.itemGuid = 201;
    stackMutation.kind = ItemUseMutationKind::CountChanged;
    stackMutation.phase = ItemUseMutationPhase::BeforeEffects;
    stackMutation.beforeCount = 2;
    stackMutation.afterCount = 1;
    stackMutation.itemExistsAfter = true;
    stackMutation.occurredAtMs = 1011;
    assert(tracker.RecordMutation(stackMutation) == ItemUseTrackerResult::Accepted);

    ItemUseMutationEvent reagentMutation = mutation;
    reagentMutation.itemGuid = 0;
    reagentMutation.kind = ItemUseMutationKind::ReagentConsumed;
    reagentMutation.phase = ItemUseMutationPhase::BeforeEffects;
    reagentMutation.beforeCount = 3;
    reagentMutation.afterCount = 0;
    reagentMutation.itemExistsAfter = false;
    reagentMutation.occurredAtMs = 1012;
    assert(tracker.RecordMutation(reagentMutation) == ItemUseTrackerResult::Accepted);

    ItemUseMutationEvent invalidStackMutation = stackMutation;
    invalidStackMutation.itemGuid = 0;
    assert(tracker.RecordMutation(invalidStackMutation) ==
           ItemUseTrackerResult::Invalid);

    ItemUseTerminalEvent terminal;
    assert(tracker.RecordChildTerminal(root, child,
        ItemUseChildStatus::Interrupted, 1013, terminal) ==
        ItemUseTrackerResult::Accepted);
    assert(tracker.CloseDispatch(root, 1014, terminal) ==
           ItemUseTrackerResult::Completed);
    assert(terminal.status == ItemUseAggregateStatus::AllInterrupted);
    assert(terminal.observedMutationCount == 3);

    ItemUseMutationEvent emitted;
    assert(tracker.PopMutationEvent(emitted));
    assert(emitted.itemUseId == root);
    assert(emitted.childId == child);
    assert(emitted.kind == ItemUseMutationKind::ItemDestroyed);
    assert(emitted.beforeCount == 1 && emitted.afterCount == 0);
    assert(!emitted.itemExistsAfter);

    assert(tracker.PopMutationEvent(emitted));
    assert(emitted.itemGuid == 201);
    assert(emitted.kind == ItemUseMutationKind::CountChanged);
    assert(emitted.phase == ItemUseMutationPhase::BeforeEffects);
    assert(emitted.beforeCount == 2 && emitted.afterCount == 1);
    assert(emitted.itemExistsAfter);

    assert(tracker.PopMutationEvent(emitted));
    assert(emitted.itemGuid == 0);
    assert(emitted.itemEntry == 118);
    assert(emitted.kind == ItemUseMutationKind::ReagentConsumed);
    assert(emitted.phase == ItemUseMutationPhase::BeforeEffects);
    assert(emitted.beforeCount == 3 && emitted.afterCount == 0);
    assert(!emitted.itemExistsAfter);
    assert(!tracker.PopMutationEvent(emitted));
}

void TestItemUseAggregateNoChildrenDuplicateSlotsAndCapacity()
{
    ItemUseAggregateTracker tracker;
    ItemUseTerminalEvent terminal;
    ItemUseId empty = {};
    assert(tracker.Begin(ItemUseRequest(), empty) == ItemUseTrackerResult::Accepted);
    assert(tracker.MarkSlotSkipped(empty, 0) == ItemUseTrackerResult::Accepted);
    assert(tracker.MarkSlotSkipped(empty, 0) == ItemUseTrackerResult::SlotAlreadyReported);
    assert(tracker.CloseDispatch(empty, 1001, terminal) ==
           ItemUseTrackerResult::Completed);
    assert(terminal.status == ItemUseAggregateStatus::NoChildren);
    assert(terminal.skippedSlotCount == 1);

    ItemUseId active[ItemUseAggregateTracker::Capacity] = {};
    for (std::size_t i = 0; i < ItemUseAggregateTracker::Capacity; ++i)
        assert(tracker.Begin(ItemUseRequest(
            static_cast<std::uint32_t>(2000 + i)), active[i]) ==
            ItemUseTrackerResult::Accepted);
    ItemUseId overflow = {};
    assert(tracker.Begin(ItemUseRequest(3000), overflow) == ItemUseTrackerResult::Full);
    for (std::size_t i = 0; i < ItemUseAggregateTracker::Capacity; ++i)
        assert(tracker.CloseDispatch(active[i], 4000, terminal) ==
            ItemUseTrackerResult::Completed);
}

void TestItemUseAggregateLateChildCannotBeatDeadline()
{
    ItemUseAggregateTracker tracker;
    ItemUseId root = {};
    std::uint32_t const start = 0xfffffff0u;
    assert(tracker.Begin(ItemUseRequest(start, 40), root) ==
           ItemUseTrackerResult::Accepted);
    ItemUseChildId child = {};
    assert(tracker.RegisterChild(root, 0, 439, false, child) ==
           ItemUseTrackerResult::Accepted);

    ItemUseTerminalEvent terminal;
    assert(tracker.CloseDispatch(root, 0x00000017u, terminal) ==
           ItemUseTrackerResult::Accepted);
    assert(tracker.GetPendingRootCount() == 1);

    // Exact expiry is wrap-safe. The delayed Core child did finish, but its
    // terminal arrived after the root deadline and cannot turn it into success.
    assert(tracker.RecordChildTerminal(root, child,
        ItemUseChildStatus::Succeeded, 0x00000018u, terminal) ==
        ItemUseTrackerResult::Completed);
    assert(terminal.status == ItemUseAggregateStatus::Expired);
    assert(terminal.itemUseId == root);
    assert(terminal.childCount == 1);
    assert(terminal.completedChildCount == 1);
    assert(terminal.succeededChildCount == 1);
    assert(tracker.GetPendingRootCount() == 0);
    assert(tracker.RecordChildTerminal(root, child,
        ItemUseChildStatus::Succeeded, 0x00000019u, terminal) ==
        ItemUseTrackerResult::AlreadySettled);

    ItemUseId closeRoot = {};
    assert(tracker.Begin(ItemUseRequest(3000, 100), closeRoot) ==
           ItemUseTrackerResult::Accepted);
    assert(tracker.RegisterChild(closeRoot, 0, 439, false, child) ==
           ItemUseTrackerResult::Accepted);
    assert(tracker.CloseDispatch(closeRoot, 3100, terminal) ==
           ItemUseTrackerResult::Completed);
    assert(terminal.status == ItemUseAggregateStatus::Expired);
    assert(terminal.completedChildCount == 0);
    assert(tracker.GetPendingRootCount() == 0);
}

void TestItemUseAggregateExpiryAndClockWrap()
{
    ItemUseAggregateTracker tracker;
    ItemUseId root = {};
    std::uint32_t const start = 0xfffffff0u;
    assert(tracker.Begin(ItemUseRequest(start, 40), root) ==
           ItemUseTrackerResult::Accepted);
    ItemUseChildId child = {};
    assert(tracker.RegisterChild(root, 0, 439, false, child) ==
           ItemUseTrackerResult::Accepted);
    assert(!ItemUseAggregateTracker::IsExpired(0x00000010u, 0x00000018u));
    std::vector<ItemUseTerminalEvent> expired;
    assert(tracker.PruneExpired(0x00000017u, expired) == 0);
    assert(tracker.PruneExpired(0x00000018u, expired) == 1);
    assert(expired.size() == 1);
    assert(expired[0].itemUseId == root);
    assert(expired[0].status == ItemUseAggregateStatus::Expired);
    assert(expired[0].completedChildCount == 0);
    ItemUseTerminalEvent lateTerminal;
    assert(tracker.CloseDispatch(root, 0x00000019u, lateTerminal) ==
           ItemUseTrackerResult::AlreadySettled);
}

class TestCoreAdapter final : public CoreCommandRuntime {
public:
    CoreFollowActionResult InspectFollowPartyMember(
        CoreCommandActorIdentity const& actorIdentity,
        CoreCommandGroupMemberIdentity const& memberIdentity,
        std::uint8_t formationSlot) const override {
        ++followInspectCalls;
        inspectedFollowTargetGuid = memberIdentity.guid;
        inspectedFollowSlot = formationSlot;
        inspectedSnapshotGroupId = memberIdentity.groupId;
        inspectedBotGuid = actorIdentity.guid;
        inspectedBotMapId = actorIdentity.mapId;
        inspectedBotInstanceId = actorIdentity.instanceId;
        inspectedBotOnline = actorIdentity.online;
        inspectedBotAlive = actorIdentity.alive;
        inspectedMemberMapId = memberIdentity.mapId;
        inspectedMemberInstanceId = memberIdentity.instanceId;
        inspectedMemberOnline = memberIdentity.online;
        inspectedMemberAlive = memberIdentity.alive;
        CoreFollowActionResult result;
        result.status = CoreFollowActionStatus::Ready;
        result.reason = "test_follow_preflight_ready";
        return result;
    }
    CoreFollowActionResult StartFollowPartyMember(
        CoreCommandActorIdentity const& actorIdentity,
        CoreCommandGroupMemberIdentity const& memberIdentity,
        std::uint8_t formationSlot, float followDistance, float followAngle) override {
        ++followStartCalls;
        startedFollowTargetGuid = memberIdentity.guid;
        startedFollowSlot = formationSlot;
        startedFollowGroupId = memberIdentity.groupId;
        startedFollowMapId = memberIdentity.mapId;
        startedFollowInstanceId = memberIdentity.instanceId;
        startedFollowOnline = memberIdentity.online;
        startedFollowAlive = memberIdentity.alive;
        startedFollowBotGuid = actorIdentity.guid;
        startedFollowDistance = followDistance;
        startedFollowAngle = followAngle;
        CoreFollowActionResult result;
        result.status = CoreFollowActionStatus::Started;
        result.reason = "test_follow_command_started";
        return result;
    }
    std::uint32_t GetResurrectionSpellId() const override {
        ++resurrectionSpellIdReads;
        return resurrectionSpellId;
    }
    bool CanResurrectGroupMember(
        CoreCommandGroupResurrectionIdentity const& identity,
        std::uint32_t spellId) const override {
        ++resurrectionPreflightCalls;
        observedResurrectionTargetGuid = identity.target.guid;
        observedResurrectionSpellId = spellId;
        observedResurrectionBotGuid = identity.actor.guid;
        observedResurrectionGroupId = identity.target.groupId;
        observedResurrectionMapId = identity.target.mapId;
        observedResurrectionInstanceId = identity.target.instanceId;
        observedResurrectionGroupGeneration = identity.groupLifetimeGeneration;
        observedResurrectionActorOnline = identity.actor.online;
        observedResurrectionActorAlive = identity.actor.alive;
        observedResurrectionTargetOnline = identity.target.online;
        observedResurrectionTargetAlive = identity.target.alive;
        return canResurrectGroupMember && spellId == resurrectionSpellId;
    }
    bool StartGroupResurrection(
        CoreCommandGroupResurrectionIdentity const& identity,
        std::uint32_t spellId) override {
        ++resurrectionStartCalls;
        startedResurrectionTargetGuid = identity.target.guid;
        startedResurrectionSpellId = spellId;
        startedResurrectionBotGuid = identity.actor.guid;
        startedResurrectionGroupGeneration = identity.groupLifetimeGeneration;
        return startResurrectionSucceeds && spellId == resurrectionSpellId;
    }
    char const* GetClearIdleTargetPreflightRejectionReason(
        CoreCommandActorIdentity const& actor, Guid expectedSelectionGuid) const override {
        ++clearIdlePreflightCalls;
        observedClearIdleSelectionGuid = expectedSelectionGuid;
        observedClearIdleBotGuid = actor.guid;
        observedClearIdleMapId = actor.mapId;
        observedClearIdleInstanceId = actor.instanceId;
        observedClearIdleBotMapId = actor.botMapId;
        observedClearIdleBotInstanceId = actor.botInstanceId;
        observedClearIdleOnline = actor.online;
        observedClearIdleAlive = actor.alive;
        return clearIdlePreflightReason;
    }
    bool StartClearIdleTarget(
        CoreCommandActorIdentity const& actor, Guid expectedSelectionGuid) override {
        ++clearIdleStartCalls;
        if (GetClearIdleTargetPreflightRejectionReason(actor, expectedSelectionGuid))
            return false;
        return clearIdleStartSucceeds;
    }
    char const* GetSelectHostileTargetPreflightRejectionReason(
        CoreCommandActorIdentity const& actor, Guid targetGuid) const override {
        ++selectTargetPreflightCalls;
        observedSelectTargetGuid = targetGuid;
        observedSelectTargetBotGuid = actor.guid;
        observedSelectTargetMapId = actor.mapId;
        observedSelectTargetInstanceId = actor.instanceId;
        observedSelectTargetBotMapId = actor.botMapId;
        observedSelectTargetBotInstanceId = actor.botInstanceId;
        observedSelectTargetOnline = actor.online;
        observedSelectTargetAlive = actor.alive;
        return selectTargetPreflightReason;
    }
    bool StartSelectHostileTarget(
        CoreCommandActorIdentity const& actor, Guid targetGuid) override {
        ++selectTargetStartCalls;
        startedSelectTargetGuid = targetGuid;
        if (GetSelectHostileTargetPreflightRejectionReason(actor, targetGuid))
            return false;
        return selectTargetStartSucceeds;
    }
    char const* GetDpsMainTankAssistPreflightRejectionReason(
        CoreCommandActorIdentity const& actorIdentity, std::uint32_t expectedGroupId,
        Guid mainTankGuid, Guid targetGuid) const override {
        ++attackTargetAssistPreflightCalls;
        observedAttackTargetAssistGuid = mainTankGuid;
        observedAttackTargetAssistTargetGuid = targetGuid;
        observedAttackTargetAssistBotGuid = actorIdentity.guid;
        observedAttackTargetAssistGroupId = expectedGroupId;
        return attackTargetAssistPreflightReason;
    }
    CoreCommandResult InspectAttackTarget(
        CoreCommandActorIdentity const& actorIdentity, std::uint32_t expectedGroupId,
        Guid targetGuid, Guid mainTankAssistGuid) const override {
        ++attackTargetInspectCalls;
        observedAttackTargetGuid = targetGuid;
        observedAttackTargetMainTankAssistGuid = mainTankAssistGuid;
        observedAttackTargetBotGuid = actorIdentity.guid;
        observedAttackTargetMapId = actorIdentity.mapId;
        observedAttackTargetInstanceId = actorIdentity.instanceId;
        observedAttackTargetBotMapId = actorIdentity.botMapId;
        observedAttackTargetBotInstanceId = actorIdentity.botInstanceId;
        observedAttackTargetOnline = actorIdentity.online;
        observedAttackTargetAlive = actorIdentity.alive;
        observedAttackTargetGroupId = expectedGroupId;
        if (mainTankAssistGuid) {
            char const* const rejection = GetDpsMainTankAssistPreflightRejectionReason(
                actorIdentity, expectedGroupId, mainTankAssistGuid, targetGuid);
            if (rejection) {
                CoreCommandResult rejected;
                rejected.result = ActionResult::Impossible;
                rejected.reason = rejection;
                return rejected;
            }
        }
        CoreCommandResult result;
        result.result = attackTargetInspectResult;
        result.reason = attackTargetInspectReason;
        return result;
    }
    CoreCommandResult StartAttackTarget(
        CoreCommandActorIdentity const& actorIdentity, std::uint32_t expectedGroupId,
        Guid targetGuid, Guid mainTankAssistGuid) override {
        ++attackTargetStartCalls;
        startedAttackTargetGuid = targetGuid;
        startedAttackTargetMainTankAssistGuid = mainTankAssistGuid;
        startedAttackTargetGroupId = expectedGroupId;
        CoreCommandResult const current =
            InspectAttackTarget(actorIdentity, expectedGroupId, targetGuid, mainTankAssistGuid);
        if (current.result != ActionResult::Success)
            return current;
        CoreCommandResult result;
        result.result = attackTargetStartResult;
        result.reason = attackTargetStartReason;
        return result;
    }
    CoreCommandResult InspectStopAutoAttack(
        CoreCommandActorIdentity const& actorIdentity, Guid victimGuid) const override
    {
        ++stopAutoAttackInspectCalls;
        observedStopAutoAttackVictimGuid = victimGuid;
        observedStopAutoAttackBotGuid = actorIdentity.guid;
        observedStopAutoAttackMapId = actorIdentity.mapId;
        observedStopAutoAttackInstanceId = actorIdentity.instanceId;
        observedStopAutoAttackBotMapId = actorIdentity.botMapId;
        observedStopAutoAttackBotInstanceId = actorIdentity.botInstanceId;
        observedStopAutoAttackOnline = actorIdentity.online;
        observedStopAutoAttackAlive = actorIdentity.alive;
        CoreCommandResult result;
        result.result = stopAutoAttackInspectResult;
        result.reason = stopAutoAttackInspectReason;
        return result;
    }
    CoreCommandResult StartStopAutoAttack(
        CoreCommandActorIdentity const& actorIdentity, Guid victimGuid) override
    {
        ++stopAutoAttackStartCalls;
        startedStopAutoAttackVictimGuid = victimGuid;
        startedStopAutoAttackBotGuid = actorIdentity.guid;
        startedStopAutoAttackMapId = actorIdentity.mapId;
        startedStopAutoAttackInstanceId = actorIdentity.instanceId;
        startedStopAutoAttackBotMapId = actorIdentity.botMapId;
        startedStopAutoAttackBotInstanceId = actorIdentity.botInstanceId;
        startedStopAutoAttackOnline = actorIdentity.online;
        startedStopAutoAttackAlive = actorIdentity.alive;
        CoreCommandResult result;
        result.result = stopAutoAttackStartResult;
        result.reason = stopAutoAttackStartReason;
        return result;
    }
    CoreCommandResult InspectStopUnattackableTarget(
        CoreCommandActorIdentity const& actorIdentity, Guid victimGuid) const override
    {
        ++stopUnattackableInspectCalls;
        observedStopUnattackableVictimGuid = victimGuid;
        observedStopUnattackableBotGuid = actorIdentity.guid;
        observedStopUnattackableMapId = actorIdentity.mapId;
        observedStopUnattackableInstanceId = actorIdentity.instanceId;
        observedStopUnattackableBotMapId = actorIdentity.botMapId;
        observedStopUnattackableBotInstanceId = actorIdentity.botInstanceId;
        observedStopUnattackableOnline = actorIdentity.online;
        observedStopUnattackableAlive = actorIdentity.alive;
        CoreCommandResult result;
        result.result = stopUnattackableInspectResult;
        result.reason = stopUnattackableInspectReason;
        return result;
    }
    CoreCommandResult StartStopUnattackableTarget(
        CoreCommandActorIdentity const& actorIdentity, Guid victimGuid) override
    {
        ++stopUnattackableStartCalls;
        startedStopUnattackableVictimGuid = victimGuid;
        startedStopUnattackableBotGuid = actorIdentity.guid;
        startedStopUnattackableMapId = actorIdentity.mapId;
        startedStopUnattackableInstanceId = actorIdentity.instanceId;
        startedStopUnattackableBotMapId = actorIdentity.botMapId;
        startedStopUnattackableBotInstanceId = actorIdentity.botInstanceId;
        startedStopUnattackableOnline = actorIdentity.online;
        startedStopUnattackableAlive = actorIdentity.alive;
        CoreCommandResult result;
        result.result = stopUnattackableStartResult;
        result.reason = stopUnattackableStartReason;
        return result;
    }
    bool OwnsPointMovementRequest(
        CoreCommandPointMovementIdentity const& identity) const override
    {
        ++stopPointOwnsCalls;
        observedStopPointBotGuid = identity.actor.guid;
        observedStopPointActorGuid = identity.actor.guid;
        observedStopPointRequestIdentity = identity.requestIdentity;
        observedStopPointId = identity.pointId;
        observedStopPointMapId = identity.actor.mapId;
        observedStopPointInstanceId = identity.actor.instanceId;
        observedStopPointEncounterId = identity.encounterId;
        observedStopPointEncounterActive = identity.encounterActive;
        return stopPointRequestOwned && identity.actor.guid != 0;
    }
    CoreCommandResult InspectStopPointMovement(
        CoreCommandPointMovementIdentity const& identity) const override
    {
        ++stopPointInspectCalls;
        observedStopPointBotGuid = identity.actor.guid;
        observedStopPointActorGuid = identity.actor.guid;
        observedStopPointRequestIdentity = identity.requestIdentity;
        observedStopPointId = identity.pointId;
        observedStopPointMapId = identity.actor.mapId;
        observedStopPointInstanceId = identity.actor.instanceId;
        observedStopPointEncounterId = identity.encounterId;
        observedStopPointEncounterActive = identity.encounterActive;
        CoreCommandResult result;
        result.result = stopPointInspectResult;
        result.reason = stopPointInspectReason;
        return result;
    }
    CoreCommandResult StartStopPointMovement(
        CoreCommandPointMovementIdentity const& identity) override
    {
        ++stopPointStartCalls;
        startedStopPointBotGuid = identity.actor.guid;
        startedStopPointActorGuid = identity.actor.guid;
        startedStopPointRequestIdentity = identity.requestIdentity;
        startedStopPointId = identity.pointId;
        CoreCommandResult const current = InspectStopPointMovement(identity);
        if (current.result != ActionResult::Success)
            return current;
        CoreCommandResult result;
        result.result = stopPointStartResult;
        result.reason = stopPointStartReason;
        return result;
    }
    CoreCommandResult InspectDismountForCombat(
        CoreCommandActorIdentity const& actorIdentity, Guid targetGuid) const override
    {
        ++dismountInspectCalls;
        observedDismountTargetGuid = targetGuid;
        observedDismountBotGuid = actorIdentity.guid;
        observedDismountMapId = actorIdentity.mapId;
        observedDismountInstanceId = actorIdentity.instanceId;
        observedDismountBotMapId = actorIdentity.botMapId;
        observedDismountBotInstanceId = actorIdentity.botInstanceId;
        observedDismountOnline = actorIdentity.online;
        observedDismountAlive = actorIdentity.alive;
        CoreCommandResult result;
        result.result = dismountInspectResult;
        result.reason = dismountInspectReason;
        return result;
    }
    CoreCommandResult StartDismountForCombat(
        CoreCommandActorIdentity const& actorIdentity, Guid targetGuid) override
    {
        ++dismountStartCalls;
        startedDismountTargetGuid = targetGuid;
        startedDismountBotGuid = actorIdentity.guid;
        startedDismountMapId = actorIdentity.mapId;
        startedDismountInstanceId = actorIdentity.instanceId;
        startedDismountBotMapId = actorIdentity.botMapId;
        startedDismountBotInstanceId = actorIdentity.botInstanceId;
        startedDismountOnline = actorIdentity.online;
        startedDismountAlive = actorIdentity.alive;
        CoreCommandResult const current =
            InspectDismountForCombat(actorIdentity, targetGuid);
        if (current.result != ActionResult::Success)
            return current;
        CoreCommandResult result;
        result.result = dismountStartResult;
        result.reason = dismountStartReason;
        return result;
    }
    CoreCommandResult InspectCancelOwnCast(
        CoreCommandActorIdentity const& actorIdentity,
        std::uint32_t spellId, CoreCommandCastIdentity const& castIdentity) const override
    {
        ++cancelOwnCastInspectCalls;
        observedCancelOwnCastSpellId = spellId;
        observedCancelOwnCastBotGuid = actorIdentity.guid;
        observedCancelOwnCastMapId = actorIdentity.mapId;
        observedCancelOwnCastActionId = castIdentity.actionId;
        observedCancelOwnCastEncounterId = castIdentity.encounterId;
        observedCancelOwnCastTargetGuid = castIdentity.spellTargetGuid;
        observedCancelOwnCastTraceTargetGuid = castIdentity.traceTargetGuid;
        observedCancelOwnCastSpellType = castIdentity.spellType;
        observedCancelOwnCastSpellState = castIdentity.spellState;
        observedCancelOwnCastEngineAction = castIdentity.engineAction;
        observedCancelOwnCastOnline = actorIdentity.online;
        observedCancelOwnCastAlive = actorIdentity.alive;
        observedCancelOwnCastBotMapId = actorIdentity.botMapId;
        observedCancelOwnCastBotInstanceId = actorIdentity.botInstanceId;
        CoreCommandResult result;
        result.result = cancelOwnCastInspectResult;
        result.reason = cancelOwnCastInspectReason;
        return result;
    }
    CoreCommandResult StartCancelOwnCast(
        CoreCommandActorIdentity const& actorIdentity,
        std::uint32_t spellId, CoreCommandCastIdentity const& castIdentity) override
    {
        ++cancelOwnCastStartCalls;
        startedCancelOwnCastSpellId = spellId;
        startedCancelOwnCastBotGuid = actorIdentity.guid;
        CoreCommandResult const current = InspectCancelOwnCast(actorIdentity, spellId, castIdentity);
        if (current.result != ActionResult::Success)
            return current;
        CoreCommandResult result;
        result.result = cancelOwnCastStartResult;
        result.reason = cancelOwnCastStartReason;
        return result;
    }
    CoreCommandResult InspectMovePoint(
        CoreCommandMovePointIdentity const& identity) const override
    {
        ++movePointInspectCalls;
        observedMovePointIdentity = identity;
        observedMovePointActionId = identity.actionId;
        observedMovePointPointId = identity.pointId;
        observedMovePointBotGuid = identity.actor.guid;
        observedMovePointMapId = identity.actor.mapId;
        observedMovePointX = identity.destinationX;
        observedMovePointY = identity.destinationY;
        observedMovePointZ = identity.destinationZ;
        observedMovePointArrivalTolerance = identity.arrivalTolerance;
        observedMovePointSpeed = identity.speed;
        observedMovePointFinalOrientation = identity.finalOrientation;
        CoreCommandResult result;
        result.result = movePointInspectResult;
        result.reason = movePointInspectReason;
        return result;
    }
    CoreCommandResult StartMovePoint(
        CoreCommandMovePointIdentity const& identity) override
    {
        ++movePointStartCalls;
        startedMovePointIdentity = identity;
        startedMovePointActionId = identity.actionId;
        startedMovePointPointId = identity.pointId;
        startedMovePointBotGuid = identity.actor.guid;
        startedMovePointX = identity.destinationX;
        startedMovePointY = identity.destinationY;
        startedMovePointZ = identity.destinationZ;
        startedMovePointArrivalTolerance = identity.arrivalTolerance;
        startedMovePointSpeed = identity.speed;
        startedMovePointFinalOrientation = identity.finalOrientation;
        CoreCommandResult const current = InspectMovePoint(identity);
        if (current.result != ActionResult::Success)
            return current;
        CoreCommandResult result;
        result.result = movePointStartResult;
        result.reason = movePointStartReason;
        return result;
    }
    CoreCommandResult InspectMoveDistance(
        CoreCommandActorIdentity const& actorIdentity,
        CoreCommandMovementIdentity const& movementIdentity,
        Guid targetGuid, float distance) const override
    {
        ++moveDistanceInspectCalls;
        observedMoveDistanceGuid = targetGuid;
        observedMoveDistanceBotGuid = actorIdentity.guid;
        observedMoveDistanceMapId = actorIdentity.mapId;
        observedMoveDistanceActorIdentity = actorIdentity;
        observedMoveDistanceMovementIdentity = movementIdentity;
        observedMoveDistanceDistance = distance;
        CoreCommandResult result;
        result.result = moveDistanceInspectResult;
        result.reason = moveDistanceInspectReason;
        return result;
    }
    CoreCommandResult StartMoveDistance(
        CoreCommandActorIdentity const& actorIdentity,
        CoreCommandMovementIdentity const& movementIdentity,
        Guid targetGuid, float distance) override
    {
        ++moveDistanceStartCalls;
        startedMoveDistanceGuid = targetGuid;
        startedMoveDistanceBotGuid = actorIdentity.guid;
        startedMoveDistanceActorIdentity = actorIdentity;
        startedMoveDistanceMovementIdentity = movementIdentity;
        startedMoveDistanceDistance = distance;
        CoreCommandResult const current =
            InspectMoveDistance(actorIdentity, movementIdentity, targetGuid, distance);
        if (current.result != ActionResult::Success)
            return current;
        CoreCommandResult result;
        result.result = moveDistanceStartResult;
        result.reason = moveDistanceStartReason;
        return result;
    }
    CoreCommandResult InspectChaseTarget(
        CoreCommandActorIdentity const& actorIdentity,
        CoreCommandMovementIdentity const& movementIdentity,
        Guid targetGuid, float chaseDistance, float chaseAngle) const override
    {
        ++chaseTargetInspectCalls;
        observedChaseTargetGuid = targetGuid;
        observedChaseTargetActorIdentity = actorIdentity;
        observedChaseTargetMovementIdentity = movementIdentity;
        observedChaseTargetDistance = chaseDistance;
        observedChaseTargetAngle = chaseAngle;
        CoreCommandResult result;
        result.result = chaseTargetInspectResult;
        result.reason = chaseTargetInspectReason;
        return result;
    }
    CoreCommandResult StartChaseTarget(
        CoreCommandActorIdentity const& actorIdentity,
        CoreCommandMovementIdentity const& movementIdentity,
        Guid targetGuid, float chaseDistance, float chaseAngle) override
    {
        ++chaseTargetStartCalls;
        startedChaseTargetGuid = targetGuid;
        startedChaseTargetActorIdentity = actorIdentity;
        startedChaseTargetMovementIdentity = movementIdentity;
        startedChaseTargetDistance = chaseDistance;
        startedChaseTargetAngle = chaseAngle;
        CoreCommandResult const current = InspectChaseTarget(
            actorIdentity, movementIdentity, targetGuid,
            chaseDistance, chaseAngle);
        if (current.result != ActionResult::Success)
            return current;
        CoreCommandResult result;
        result.result = chaseTargetStartResult;
        result.reason = chaseTargetStartReason;
        return result;
    }
    CoreCommandResult InspectStopChase(
        CoreCommandActorIdentity const& actorIdentity, Guid expectedVictimGuid) const override
    {
        ++stopChaseInspectCalls;
        observedStopChaseVictimGuid = expectedVictimGuid;
        observedStopChaseBotGuid = actorIdentity.guid;
        observedStopChaseMapId = actorIdentity.mapId;
        observedStopChaseInstanceId = actorIdentity.instanceId;
        observedStopChaseBotMapId = actorIdentity.botMapId;
        observedStopChaseBotInstanceId = actorIdentity.botInstanceId;
        observedStopChaseOnline = actorIdentity.online;
        observedStopChaseAlive = actorIdentity.alive;
        CoreCommandResult result;
        result.result = stopChaseInspectResult;
        result.reason = stopChaseInspectReason;
        return result;
    }
    CoreCommandResult StartStopChase(
        CoreCommandActorIdentity const& actorIdentity, Guid expectedVictimGuid) override
    {
        ++stopChaseStartCalls;
        startedStopChaseVictimGuid = expectedVictimGuid;
        startedStopChaseBotGuid = actorIdentity.guid;
        CoreCommandResult const current = InspectStopChase(actorIdentity, expectedVictimGuid);
        if (current.result != ActionResult::Success)
            return current;
        CoreCommandResult result;
        result.result = stopChaseStartResult;
        result.reason = stopChaseStartReason;
        return result;
    }
    CoreCommandResult InspectStopStaleChase(
        CoreCommandActorIdentity const& actorIdentity, Guid expectedVictimGuid,
        Guid expectedStaleChaseGuid) const override
    {
        ++stopStaleChaseInspectCalls;
        observedStopStaleChaseGuid = expectedStaleChaseGuid;
        observedStopStaleChaseVictimGuid = expectedVictimGuid;
        observedStopStaleChaseBotGuid = actorIdentity.guid;
        observedStopStaleChaseMapId = actorIdentity.mapId;
        observedStopStaleChaseInstanceId = actorIdentity.instanceId;
        observedStopStaleChaseBotMapId = actorIdentity.botMapId;
        observedStopStaleChaseBotInstanceId = actorIdentity.botInstanceId;
        observedStopStaleChaseOnline = actorIdentity.online;
        observedStopStaleChaseAlive = actorIdentity.alive;
        CoreCommandResult result;
        result.result = stopStaleChaseInspectResult;
        result.reason = stopStaleChaseInspectReason;
        return result;
    }
    CoreCommandResult StartStopStaleChase(
        CoreCommandActorIdentity const& actorIdentity, Guid expectedVictimGuid,
        Guid expectedStaleChaseGuid) override
    {
        ++stopStaleChaseStartCalls;
        startedStopStaleChaseGuid = expectedStaleChaseGuid;
        startedStopStaleChaseVictimGuid = expectedVictimGuid;
        startedStopStaleChaseBotGuid = actorIdentity.guid;
        CoreCommandResult const current = InspectStopStaleChase(
            actorIdentity, expectedVictimGuid, expectedStaleChaseGuid);
        if (current.result != ActionResult::Success)
            return current;
        CoreCommandResult result;
        result.result = stopStaleChaseStartResult;
        result.reason = stopStaleChaseStartReason;
        return result;
    }
    mutable std::uint32_t stopStaleChaseInspectCalls = 0;
    std::uint32_t stopStaleChaseStartCalls = 0;
    mutable Guid observedStopStaleChaseGuid = 0;
    mutable Guid observedStopStaleChaseVictimGuid = 0;
    mutable Guid observedStopStaleChaseBotGuid = 0;
    mutable std::uint32_t observedStopStaleChaseMapId = 0;
    mutable std::uint32_t observedStopStaleChaseInstanceId = 0;
    mutable std::uint32_t observedStopStaleChaseBotMapId = 0;
    mutable std::uint32_t observedStopStaleChaseBotInstanceId = 0;
    mutable bool observedStopStaleChaseOnline = false;
    mutable bool observedStopStaleChaseAlive = false;
    Guid startedStopStaleChaseGuid = 0;
    Guid startedStopStaleChaseVictimGuid = 0;
    Guid startedStopStaleChaseBotGuid = 0;
    ActionResult stopStaleChaseInspectResult = ActionResult::Success;
    char const* stopStaleChaseInspectReason = "stop_stale_chase_live_preflight_passed";
    ActionResult stopStaleChaseStartResult = ActionResult::Success;
    char const* stopStaleChaseStartReason =
        "stop_stale_chase_expired_targeted_generators_preserving_combat";
    CoreCommandResult InspectStopFollowing(
        CoreCommandActorIdentity const& actorIdentity, Guid expectedFollowTargetGuid) const override
    {
        ++stopFollowingInspectCalls;
        observedStopFollowingTargetGuid=expectedFollowTargetGuid;
        observedStopFollowingBotGuid=actorIdentity.guid;
        observedStopFollowingMapId=actorIdentity.mapId;
        observedStopFollowingInstanceId=actorIdentity.instanceId;
        observedStopFollowingBotMapId=actorIdentity.botMapId;
        observedStopFollowingBotInstanceId=actorIdentity.botInstanceId;
        observedStopFollowingOnline=actorIdentity.online;
        observedStopFollowingAlive=actorIdentity.alive;
        CoreCommandResult result;
        result.result=stopFollowingInspectResult;
        result.reason=stopFollowingInspectReason;
        return result;
    }
    CoreCommandResult StartStopFollowing(
        CoreCommandActorIdentity const& actorIdentity, Guid expectedFollowTargetGuid) override
    {
        ++stopFollowingStartCalls;
        startedStopFollowingTargetGuid=expectedFollowTargetGuid;
        startedStopFollowingBotGuid=actorIdentity.guid;
        CoreCommandResult result;
        result.result=stopFollowingStartResult;
        result.reason=stopFollowingStartReason;
        return result;
    }
    mutable std::uint32_t followInspectCalls = 0;
    std::uint32_t followStartCalls = 0;
    mutable Guid inspectedFollowTargetGuid = 0;
    Guid startedFollowTargetGuid = 0;
    mutable std::uint8_t inspectedFollowSlot = InvalidFormationSlot;
    mutable Guid inspectedBotGuid = 0;
    mutable std::uint32_t inspectedSnapshotGroupId = 0;
    mutable std::uint32_t inspectedBotMapId = 0;
    mutable std::uint32_t inspectedBotInstanceId = 0;
    mutable bool inspectedBotOnline = false;
    mutable bool inspectedBotAlive = false;
    mutable std::uint32_t inspectedMemberMapId = 0;
    mutable std::uint32_t inspectedMemberInstanceId = 0;
    mutable bool inspectedMemberOnline = false;
    mutable bool inspectedMemberAlive = false;
    Guid startedFollowBotGuid = 0;
    std::uint32_t startedFollowGroupId = 0;
    std::uint32_t startedFollowMapId = 0;
    std::uint32_t startedFollowInstanceId = 0;
    bool startedFollowOnline = false;
    bool startedFollowAlive = false;
    std::uint8_t startedFollowSlot = InvalidFormationSlot;
    float startedFollowDistance = 0.0f;
    float startedFollowAngle = 0.0f;
    mutable std::uint32_t resurrectionSpellIdReads = 0;
    mutable std::uint32_t resurrectionPreflightCalls = 0;
    std::uint32_t resurrectionStartCalls = 0;
    std::uint32_t resurrectionSpellId = 0;
    bool canResurrectGroupMember = true;
    bool startResurrectionSucceeds = true;
    mutable Guid observedResurrectionTargetGuid = 0;
    mutable std::uint32_t observedResurrectionSpellId = 0;
    mutable Guid observedResurrectionBotGuid = 0;
    mutable std::uint32_t observedResurrectionGroupId = 0;
    mutable std::uint32_t observedResurrectionMapId = 0;
    mutable std::uint32_t observedResurrectionInstanceId = 0;
    mutable std::uint64_t observedResurrectionGroupGeneration = 0;
    mutable bool observedResurrectionActorOnline = false;
    mutable bool observedResurrectionActorAlive = false;
    mutable bool observedResurrectionTargetOnline = false;
    mutable bool observedResurrectionTargetAlive = false;
    Guid startedResurrectionTargetGuid = 0;
    std::uint32_t startedResurrectionSpellId = 0;
    Guid startedResurrectionBotGuid = 0;
    std::uint64_t startedResurrectionGroupGeneration = 0;
    mutable std::uint32_t clearIdlePreflightCalls = 0;
    std::uint32_t clearIdleStartCalls = 0;
    char const* clearIdlePreflightReason = nullptr;
    bool clearIdleStartSucceeds = true;
    mutable Guid observedClearIdleSelectionGuid = 0;
    mutable Guid observedClearIdleBotGuid = 0;
    mutable std::uint32_t observedClearIdleMapId = 0;
    mutable std::uint32_t observedClearIdleInstanceId = 0;
    mutable std::uint32_t observedClearIdleBotMapId = 0;
    mutable std::uint32_t observedClearIdleBotInstanceId = 0;
    mutable bool observedClearIdleOnline = false;
    mutable bool observedClearIdleAlive = false;
    mutable std::uint32_t selectTargetPreflightCalls = 0;
    std::uint32_t selectTargetStartCalls = 0;
    char const* selectTargetPreflightReason = nullptr;
    bool selectTargetStartSucceeds = true;
    mutable Guid observedSelectTargetGuid = 0;
    mutable Guid observedSelectTargetBotGuid = 0;
    mutable std::uint32_t observedSelectTargetMapId = 0;
    mutable std::uint32_t observedSelectTargetInstanceId = 0;
    mutable std::uint32_t observedSelectTargetBotMapId = 0;
    mutable std::uint32_t observedSelectTargetBotInstanceId = 0;
    mutable bool observedSelectTargetOnline = false;
    mutable bool observedSelectTargetAlive = false;
    Guid startedSelectTargetGuid = 0;
    mutable std::uint32_t attackTargetInspectCalls = 0;
    std::uint32_t attackTargetStartCalls = 0;
    mutable std::uint32_t attackTargetAssistPreflightCalls = 0;
    ActionResult attackTargetInspectResult = ActionResult::Success;
    char const* attackTargetInspectReason = "attack_target_live_preflight_passed";
    ActionResult attackTargetStartResult = ActionResult::Success;
    char const* attackTargetStartReason = "attack_target_auto_attack_request_accepted";
    char const* attackTargetAssistPreflightReason = nullptr;
    mutable Guid observedAttackTargetGuid = 0;
    mutable Guid observedAttackTargetMainTankAssistGuid = 0;
    mutable Guid observedAttackTargetBotGuid = 0;
    mutable Guid observedAttackTargetAssistGuid = 0;
    mutable Guid observedAttackTargetAssistTargetGuid = 0;
    mutable Guid observedAttackTargetAssistBotGuid = 0;
    mutable std::uint32_t observedAttackTargetAssistGroupId = 0;
    mutable std::uint32_t observedAttackTargetMapId = 0;
    mutable std::uint32_t observedAttackTargetInstanceId = 0;
    mutable std::uint32_t observedAttackTargetBotMapId = 0;
    mutable std::uint32_t observedAttackTargetBotInstanceId = 0;
    mutable std::uint32_t observedAttackTargetGroupId = 0;
    mutable bool observedAttackTargetOnline = false;
    mutable bool observedAttackTargetAlive = false;
    Guid startedAttackTargetGuid = 0;
    Guid startedAttackTargetMainTankAssistGuid = 0;
    std::uint32_t startedAttackTargetGroupId = 0;
    mutable std::uint32_t stopAutoAttackInspectCalls=0;
    std::uint32_t stopAutoAttackStartCalls=0;
    ActionResult stopAutoAttackInspectResult=ActionResult::Success;
    char const* stopAutoAttackInspectReason="test_stop_auto_attack_preflight_passed";
    ActionResult stopAutoAttackStartResult=ActionResult::Success;
    char const* stopAutoAttackStartReason="stop_auto_attack_stopped_expected_victim";
    mutable Guid observedStopAutoAttackVictimGuid = 0;
    mutable Guid observedStopAutoAttackBotGuid = 0;
    mutable std::uint32_t observedStopAutoAttackMapId = 0;
    mutable std::uint32_t observedStopAutoAttackInstanceId = 0;
    mutable std::uint32_t observedStopAutoAttackBotMapId = 0;
    mutable std::uint32_t observedStopAutoAttackBotInstanceId = 0;
    mutable bool observedStopAutoAttackOnline = false;
    mutable bool observedStopAutoAttackAlive = false;
    Guid startedStopAutoAttackVictimGuid = 0;
    Guid startedStopAutoAttackBotGuid = 0;
    std::uint32_t startedStopAutoAttackMapId = 0;
    std::uint32_t startedStopAutoAttackInstanceId = 0;
    std::uint32_t startedStopAutoAttackBotMapId = 0;
    std::uint32_t startedStopAutoAttackBotInstanceId = 0;
    bool startedStopAutoAttackOnline = false;
    bool startedStopAutoAttackAlive = false;
    mutable std::uint32_t stopUnattackableInspectCalls = 0;
    std::uint32_t stopUnattackableStartCalls = 0;
    ActionResult stopUnattackableInspectResult = ActionResult::Success;
    char const* stopUnattackableInspectReason = "stop_unattackable_target_live_preflight_passed";
    ActionResult stopUnattackableStartResult = ActionResult::Success;
    char const* stopUnattackableStartReason = "stop_unattackable_target_stopped";
    mutable Guid observedStopUnattackableVictimGuid = 0;
    mutable Guid observedStopUnattackableBotGuid = 0;
    mutable std::uint32_t observedStopUnattackableMapId = 0;
    mutable std::uint32_t observedStopUnattackableInstanceId = 0;
    mutable std::uint32_t observedStopUnattackableBotMapId = 0;
    mutable std::uint32_t observedStopUnattackableBotInstanceId = 0;
    mutable bool observedStopUnattackableOnline = false;
    mutable bool observedStopUnattackableAlive = false;
    Guid startedStopUnattackableVictimGuid = 0;
    Guid startedStopUnattackableBotGuid = 0;
    std::uint32_t startedStopUnattackableMapId = 0;
    std::uint32_t startedStopUnattackableInstanceId = 0;
    std::uint32_t startedStopUnattackableBotMapId = 0;
    std::uint32_t startedStopUnattackableBotInstanceId = 0;
    bool startedStopUnattackableOnline = false;
    bool startedStopUnattackableAlive = false;
    mutable std::uint32_t dismountInspectCalls = 0;
    std::uint32_t dismountStartCalls = 0;
    ActionResult dismountInspectResult = ActionResult::Success;
    char const* dismountInspectReason =
        "dismount_for_combat_live_preflight_passed";
    ActionResult dismountStartResult = ActionResult::Success;
    char const* dismountStartReason =
        "dismount_for_combat_unmounted_without_combat_side_effects";
    mutable Guid observedDismountTargetGuid = 0;
    mutable Guid observedDismountBotGuid = 0;
    mutable std::uint32_t observedDismountMapId = 0;
    mutable std::uint32_t observedDismountInstanceId = 0;
    mutable std::uint32_t observedDismountBotMapId = 0;
    mutable std::uint32_t observedDismountBotInstanceId = 0;
    mutable bool observedDismountOnline = false;
    mutable bool observedDismountAlive = false;
    Guid startedDismountTargetGuid = 0;
    Guid startedDismountBotGuid = 0;
    std::uint32_t startedDismountMapId = 0;
    std::uint32_t startedDismountInstanceId = 0;
    std::uint32_t startedDismountBotMapId = 0;
    std::uint32_t startedDismountBotInstanceId = 0;
    bool startedDismountOnline = false;
    bool startedDismountAlive = false;
    mutable std::uint32_t cancelOwnCastInspectCalls = 0;
    std::uint32_t cancelOwnCastStartCalls = 0;
    ActionResult cancelOwnCastInspectResult = ActionResult::Success;
    char const* cancelOwnCastInspectReason =
        "cancel_own_cast_live_spell_identity_verified";
    ActionResult cancelOwnCastStartResult = ActionResult::Success;
    char const* cancelOwnCastStartReason =
        "cancel_own_cast_core_interrupted_exact_spell";
    mutable std::uint32_t observedCancelOwnCastSpellId = 0;
    mutable Guid observedCancelOwnCastBotGuid = 0;
    mutable std::uint32_t observedCancelOwnCastMapId = 0;
    mutable ActionId observedCancelOwnCastActionId = 0;
    mutable std::uint64_t observedCancelOwnCastEncounterId = 0;
    mutable Guid observedCancelOwnCastTargetGuid = 0;
    mutable Guid observedCancelOwnCastTraceTargetGuid = 0;
    mutable std::uint8_t observedCancelOwnCastSpellType = 0xff;
    mutable std::uint32_t observedCancelOwnCastSpellState = 0;
    mutable bool observedCancelOwnCastEngineAction = false;
    mutable bool observedCancelOwnCastOnline = false;
    mutable bool observedCancelOwnCastAlive = false;
    mutable std::uint32_t observedCancelOwnCastBotMapId = 0;
    mutable std::uint32_t observedCancelOwnCastBotInstanceId = 0;
    std::uint32_t startedCancelOwnCastSpellId = 0;
    Guid startedCancelOwnCastBotGuid = 0;
    mutable std::uint32_t movePointInspectCalls = 0;
    std::uint32_t movePointStartCalls = 0;
    ActionResult movePointInspectResult = ActionResult::Success;
    char const* movePointInspectReason = "move_point_live_preflight_passed";
    ActionResult movePointStartResult = ActionResult::Success;
    char const* movePointStartReason = "move_point_core_request_accepted";
    mutable CoreCommandMovePointIdentity observedMovePointIdentity;
    CoreCommandMovePointIdentity startedMovePointIdentity;
    mutable ActionId observedMovePointActionId = 0;
    mutable std::uint32_t observedMovePointPointId = 0;
    mutable Guid observedMovePointBotGuid = 0;
    mutable std::uint32_t observedMovePointMapId = 0;
    mutable float observedMovePointX = 0.0f;
    mutable float observedMovePointY = 0.0f;
    mutable float observedMovePointZ = 0.0f;
    mutable float observedMovePointArrivalTolerance = 0.0f;
    mutable float observedMovePointSpeed = 0.0f;
    mutable float observedMovePointFinalOrientation = 0.0f;
    ActionId startedMovePointActionId = 0;
    std::uint32_t startedMovePointPointId = 0;
    Guid startedMovePointBotGuid = 0;
    float startedMovePointX = 0.0f;
    float startedMovePointY = 0.0f;
    float startedMovePointZ = 0.0f;
    float startedMovePointArrivalTolerance = 0.0f;
    float startedMovePointSpeed = 0.0f;
    float startedMovePointFinalOrientation = 0.0f;
    mutable std::uint32_t moveDistanceInspectCalls = 0;
    std::uint32_t moveDistanceStartCalls = 0;
    ActionResult moveDistanceInspectResult = ActionResult::Success;
    char const* moveDistanceInspectReason = "move_distance_live_preflight_passed";
    ActionResult moveDistanceStartResult = ActionResult::Success;
    char const* moveDistanceStartReason =
        "move_distance_core_request_accepted_over_preserved_targeted_movement";
    mutable Guid observedMoveDistanceGuid = 0;
    mutable Guid observedMoveDistanceBotGuid = 0;
    mutable std::uint32_t observedMoveDistanceMapId = 0;
    mutable CoreCommandActorIdentity observedMoveDistanceActorIdentity;
    mutable CoreCommandMovementIdentity observedMoveDistanceMovementIdentity;
    mutable float observedMoveDistanceDistance = 0.0f;
    Guid startedMoveDistanceGuid = 0;
    Guid startedMoveDistanceBotGuid = 0;
    CoreCommandActorIdentity startedMoveDistanceActorIdentity;
    CoreCommandMovementIdentity startedMoveDistanceMovementIdentity;
    float startedMoveDistanceDistance = 0.0f;
    mutable std::uint32_t chaseTargetInspectCalls = 0;
    std::uint32_t chaseTargetStartCalls = 0;
    ActionResult chaseTargetInspectResult = ActionResult::Success;
    char const* chaseTargetInspectReason = "chase_target_live_preflight_passed";
    ActionResult chaseTargetStartResult = ActionResult::Success;
    char const* chaseTargetStartReason =
        "chase_target_core_movement_request_accepted";
    mutable Guid observedChaseTargetGuid = 0;
    mutable CoreCommandActorIdentity observedChaseTargetActorIdentity;
    mutable CoreCommandMovementIdentity observedChaseTargetMovementIdentity;
    mutable float observedChaseTargetDistance = 0.0f;
    mutable float observedChaseTargetAngle = 0.0f;
    Guid startedChaseTargetGuid = 0;
    CoreCommandActorIdentity startedChaseTargetActorIdentity;
    CoreCommandMovementIdentity startedChaseTargetMovementIdentity;
    float startedChaseTargetDistance = 0.0f;
    float startedChaseTargetAngle = 0.0f;
    mutable std::uint32_t stopChaseInspectCalls = 0;
    std::uint32_t stopChaseStartCalls = 0;
    ActionResult stopChaseInspectResult = ActionResult::Success;
    char const* stopChaseInspectReason = "stop_chase_live_preflight_passed";
    ActionResult stopChaseStartResult = ActionResult::Success;
    char const* stopChaseStartReason =
        "stop_chase_expired_targeted_movement_preserving_combat";
    mutable Guid observedStopChaseVictimGuid = 0;
    mutable Guid observedStopChaseBotGuid = 0;
    mutable std::uint32_t observedStopChaseMapId = 0;
    mutable std::uint32_t observedStopChaseInstanceId = 0;
    mutable std::uint32_t observedStopChaseBotMapId = 0;
    mutable std::uint32_t observedStopChaseBotInstanceId = 0;
    mutable bool observedStopChaseOnline = false;
    mutable bool observedStopChaseAlive = false;
    Guid startedStopChaseVictimGuid = 0;
    Guid startedStopChaseBotGuid = 0;
    mutable std::uint32_t stopFollowingInspectCalls = 0;
    std::uint32_t stopFollowingStartCalls = 0;
    ActionResult stopFollowingInspectResult = ActionResult::Success;
    char const* stopFollowingInspectReason = "stop_following_live_preflight_passed";
    ActionResult stopFollowingStartResult = ActionResult::Success;
    char const* stopFollowingStartReason = "stop_following_stopped";
    mutable Guid observedStopFollowingTargetGuid = 0;
    mutable Guid observedStopFollowingBotGuid = 0;
    mutable std::uint32_t observedStopFollowingMapId = 0;
    mutable std::uint32_t observedStopFollowingInstanceId = 0;
    mutable std::uint32_t observedStopFollowingBotMapId = 0;
    mutable std::uint32_t observedStopFollowingBotInstanceId = 0;
    mutable bool observedStopFollowingOnline = false;
    mutable bool observedStopFollowingAlive = false;
    Guid startedStopFollowingTargetGuid = 0;
    Guid startedStopFollowingBotGuid = 0;
    mutable std::uint32_t stopPointOwnsCalls = 0;
    mutable std::uint32_t stopPointInspectCalls = 0;
    std::uint32_t stopPointStartCalls = 0;
    bool stopPointRequestOwned = true;
    ActionResult stopPointInspectResult = ActionResult::Success;
    char const* stopPointInspectReason = "stop_point_movement_live_generator_matches_snapshot";
    ActionResult stopPointStartResult = ActionResult::Success;
    char const* stopPointStartReason =
        "stop_point_movement_expired_matching_engine_generator";
    mutable Guid observedStopPointBotGuid = 0;
    mutable Guid observedStopPointActorGuid = 0;
    mutable std::uint64_t observedStopPointRequestIdentity = 0;
    mutable std::uint32_t observedStopPointId = 0;
    mutable std::uint32_t observedStopPointMapId = 0;
    mutable std::uint32_t observedStopPointInstanceId = 0;
    mutable std::uint64_t observedStopPointEncounterId = 0;
    mutable bool observedStopPointEncounterActive = false;
    Guid startedStopPointBotGuid = 0;
    Guid startedStopPointActorGuid = 0;
    std::uint64_t startedStopPointRequestIdentity = 0;
    std::uint32_t startedStopPointId = 0;
};

;

void TestFollowPartyMemberActionPassesEngineFormationGeometryToHost()
{
    PartySnapshot snapshot;
    snapshot.groupId = 93;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    PartyMemberSnapshot bot;
    bot.guid = 11;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.isPlayerBot = true;
    snapshot.members.push_back(bot);
    PartyMemberSnapshot target;
    target.guid = 22;
    target.mapId = snapshot.mapId;
    target.instanceId = snapshot.instanceId;
    target.online = true;
    target.alive = true;
    snapshot.members.push_back(target);

    PartyCoordinator coordinator;
    TestCoreAdapter runtime;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 1000);
    context.coreActionRuntime = &runtime;

    FollowPartyMemberAction action;
    ActionCandidate candidate;
    candidate.actionId = 1;
    candidate.targetGuid = 22;
    candidate.formationSlot = 2;
    ActionExecutionResult const execution = action.ExecuteDetailed(context, candidate);
    FollowFormationOffset const expected = GetFollowFormationOffset(2);

    assert(execution.result == ActionResult::Success);
    assert(runtime.followInspectCalls == 1 && runtime.followStartCalls == 1);
    assert(runtime.inspectedFollowTargetGuid == candidate.targetGuid);
    assert(runtime.startedFollowTargetGuid == candidate.targetGuid);
    assert(runtime.inspectedFollowSlot == candidate.formationSlot);
    assert(runtime.inspectedSnapshotGroupId == snapshot.groupId);
    assert(runtime.inspectedBotGuid == bot.guid);
    assert(runtime.inspectedBotMapId == snapshot.mapId);
    assert(runtime.inspectedBotInstanceId == snapshot.instanceId);
    assert(runtime.inspectedBotOnline == bot.online);
    assert(runtime.inspectedBotAlive == bot.alive);
    assert(runtime.inspectedMemberMapId == target.mapId);
    assert(runtime.inspectedMemberInstanceId == target.instanceId);
    assert(runtime.inspectedMemberOnline == target.online);
    assert(runtime.inspectedMemberAlive == target.alive);
    assert(runtime.startedFollowBotGuid == bot.guid);
    assert(runtime.startedFollowGroupId == snapshot.groupId);
    assert(runtime.startedFollowMapId == target.mapId);
    assert(runtime.startedFollowInstanceId == target.instanceId);
    assert(runtime.startedFollowOnline == target.online);
    assert(runtime.startedFollowAlive == target.alive);
    assert(runtime.startedFollowSlot == candidate.formationSlot);
    assert(runtime.startedFollowDistance == expected.distance);
    assert(runtime.startedFollowAngle == expected.angle);
}

void TestPartyBotEnginePublishesItemUseRootAndIndependentMutation()
{
    PartyBotEngine::PartyBotEngine engine;
    auto listener = std::make_shared<CaptureItemUseTerminalListener>();
    assert(engine.AddItemUseTerminalListener(listener));

    ItemUseId root = {};
    assert(engine.BeginItemUse(ItemUseRequest(), root) ==
           ItemUseTrackerResult::Accepted);
    assert(static_cast<bool>(root));
    assert(engine.GetPendingItemUseCount() == 1);

    ItemUseChildId child = {};
    assert(engine.RegisterItemUseChild(root, 0, 439, false, child) ==
           ItemUseTrackerResult::Accepted);

    ItemUseMutationEvent mutation;
    mutation.itemUseId = root;
    mutation.childId = child;
    mutation.itemGuid = 200;
    mutation.itemEntry = 118;
    mutation.kind = ItemUseMutationKind::ChargeChanged;
    mutation.phase = ItemUseMutationPhase::AfterEffects;
    mutation.slotIndex = 0;
    mutation.beforeCharges = -2;
    mutation.afterCharges = -1;
    mutation.itemExistsAfter = true;
    mutation.occurredAtMs = 1010;
    assert(engine.RecordItemUseMutation(mutation) == ItemUseTrackerResult::Accepted);

    ItemUseTerminalEvent terminal;
    assert(engine.RecordItemUseChildTerminal(
        root, child, ItemUseChildStatus::Succeeded, 1011) ==
        ItemUseTrackerResult::Accepted);
    assert(listener->events.empty());
    assert(engine.CloseItemUseDispatch(root, 1012) ==
           ItemUseTrackerResult::Completed);

    assert(engine.GetPendingItemUseCount() == 0);
    assert(listener->events.size() == 1);
    assert(listener->events[0].itemUseId == root);
    assert(listener->events[0].status == ItemUseAggregateStatus::AllSucceeded);
    assert(listener->events[0].observedMutationCount == 1);
    assert(listener->events[0].succeededChildCount == 1);

    ItemUseMutationEvent emitted;
    assert(engine.PopItemUseMutationEvent(emitted));
    assert(emitted.itemUseId == root);
    assert(emitted.childId == child);
    assert(emitted.kind == ItemUseMutationKind::ChargeChanged);
    assert(emitted.beforeCharges == -2 && emitted.afterCharges == -1);
    assert(!engine.PopItemUseMutationEvent(emitted));
}

void TestCoreCommandActorIdentityPreservesRosterAndSnapshotMap()
{
    PartySnapshot snapshot;
    snapshot.groupId = 53;
    snapshot.mapId = 34;
    snapshot.instanceId = 102;
    snapshot.epoch = 11;

    PartyMemberSnapshot bot;
    bot.guid = 13;
    bot.mapId = 35;
    bot.instanceId = 103;
    bot.online = true;
    bot.alive = true;
    snapshot.members.push_back(bot);

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 1800);
    CoreCommandActorIdentity const identity = context.GetCoreCommandActorIdentity();
    assert(identity.guid == bot.guid);
    assert(identity.mapId == snapshot.mapId);
    assert(identity.instanceId == snapshot.instanceId);
    assert(identity.botMapId == bot.mapId);
    assert(identity.botInstanceId == bot.instanceId);
    assert(identity.botMapId != identity.mapId);
    assert(identity.botInstanceId != identity.instanceId);
    assert(identity.online == bot.online);
    assert(identity.alive == bot.alive);
}

void TestCoreCommandGroupActorIdentityCarriesGroupLifetime()
{
    PartySnapshot snapshot;
    snapshot.groupId = 54;
    snapshot.mapId = 34;
    snapshot.instanceId = 102;
    snapshot.groupIdentity.coreGroupId = snapshot.groupId;
    snapshot.groupIdentity.generation = 901;

    PartyMemberSnapshot bot;
    bot.guid = 14;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    snapshot.members.push_back(bot);

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 1801);
    CoreCommandGroupActorIdentity const identity =
        context.GetCoreCommandGroupActorIdentity();
    assert(identity.actor.guid == bot.guid);
    assert(identity.actor.mapId == snapshot.mapId);
    assert(identity.actor.instanceId == snapshot.instanceId);
    assert(identity.groupId == snapshot.groupId);
    assert(identity.groupLifetimeGeneration == 901);

    PartySnapshot invalid = snapshot;
    invalid.groupIdentity.coreGroupId = 0;
    DecisionContext invalidContext(
        invalid, invalid.members.front(), coordinator, 1802);
    CoreCommandGroupActorIdentity const invalidIdentity =
        invalidContext.GetCoreCommandGroupActorIdentity();
    assert(invalidIdentity.groupId == 0);
    assert(invalidIdentity.groupLifetimeGeneration == 0);
}

void TestClearIdleTargetActionUsesResolverFreeCommand()
{
    PartySnapshot snapshot;
    snapshot.groupId = 51;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.epoch = 9;

    PartyMemberSnapshot bot;
    bot.guid = 11;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.isPlayerBot = true;
    bot.selectionGuid = 22;
    snapshot.members.push_back(bot);

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 1600);
    TestCoreAdapter runtime;
    context.coreActionRuntime = &runtime;

    ClearIdleTargetAction action;
    ActionCandidate candidate;
    candidate.actionId = 703;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));

    ActionExecutionResult const started = action.ExecuteDetailed(context, candidate);
    assert(started.result == ActionResult::Success);
    assert(started.reason == "clear_idle_target_cleared");
    assert(runtime.clearIdlePreflightCalls == 3);
    assert(runtime.clearIdleStartCalls == 1);
    assert(runtime.observedClearIdleSelectionGuid == bot.selectionGuid);
    assert(runtime.observedClearIdleBotGuid == bot.guid);
    assert(runtime.observedClearIdleMapId == snapshot.mapId);
    assert(runtime.observedClearIdleInstanceId == snapshot.instanceId);
    assert(runtime.observedClearIdleBotMapId == bot.mapId);
    assert(runtime.observedClearIdleBotInstanceId == bot.instanceId);
    assert(runtime.observedClearIdleOnline == bot.online);
    assert(runtime.observedClearIdleAlive == bot.alive);

    runtime.clearIdlePreflightReason = "clear_idle_target_spell_in_progress";
    candidate.actionId = 704;
    ActionExecutionResult const vetoed = action.ExecuteDetailed(context, candidate);
    assert(vetoed.result == ActionResult::Impossible);
    assert(vetoed.reason == "clear_idle_target_spell_in_progress");
    assert(runtime.clearIdleStartCalls == 1);
}





void TestCancelOwnCastActionUsesResolverFreeCommand()
{
    static_assert(std::is_standard_layout<CoreCommandCastIdentity>::value &&
                  std::is_trivially_copyable<CoreCommandCastIdentity>::value,
                  "CoreCommandCastIdentity must remain a copied scalar value.");
    static_assert(static_cast<std::uint8_t>(SpellSnapshotSlot::Generic) == 1,
                  "Generic spell-slot snapshot value must match Core");
    static_assert(static_cast<std::uint8_t>(SpellSnapshotSlot::Channeled) == 3,
                  "Channeled spell-slot snapshot value must match Core");
    static_assert(static_cast<std::uint32_t>(SpellSnapshotState::Preparing) == 1,
                  "Preparing spell-state snapshot value must match Core");
    static_assert(static_cast<std::uint32_t>(SpellSnapshotState::Casting) == 2,
                  "Casting spell-state snapshot value must match Core");
    static_assert(static_cast<std::uint32_t>(SpellSnapshotState::Delayed) == 5,
                  "Delayed spell-state snapshot value must match Core");

    PartySnapshot snapshot;
    snapshot.groupId = 59;
    snapshot.mapId = 41;
    snapshot.instanceId = 109;
    snapshot.epoch = 17;

    PartyMemberSnapshot bot;
    bot.guid = 20;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.currentSpellId = 2050;
    bot.currentSpellState =
        static_cast<std::uint32_t>(SpellSnapshotState::Preparing);
    bot.currentSpellType =
        static_cast<std::uint8_t>(SpellSnapshotSlot::Generic);
    bot.currentSpellTargetGuid = 30;
    bot.currentSpellActionId = 901;
    bot.currentSpellEncounterId = 902;
    bot.currentSpellTraceTargetGuid = 30;
    bot.currentSpellEngineAction = true;
    snapshot.members.push_back(bot);

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 2400);
    TestCoreAdapter runtime;
    context.coreActionRuntime = &runtime;

    CancelOwnCastAction action;
    ActionCandidate candidate;
    candidate.actionId = 0xcace2001ull;
    candidate.spellId = bot.currentSpellId;
    candidate.targetGuid = 0;

    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));
    ThreatImpactEstimate const preparingEstimate =
        action.EstimateThreatImpact(context, candidate);
    assert(preparingEstimate.completeness == ThreatImpactCompleteness::NoThreat);
    assert(preparingEstimate.reason ==
        "cancel_own_preparing_cast_has_no_applied_spell_effect");

    ActionExecutionResult const cancelled = action.ExecuteDetailed(context, candidate);
    assert(cancelled.result == ActionResult::Success);
    assert(cancelled.reason == "cancel_own_cast_core_interrupted_exact_spell");
    assert(runtime.cancelOwnCastInspectCalls == 2);
    assert(runtime.cancelOwnCastStartCalls == 1);
    assert(runtime.observedCancelOwnCastSpellId == bot.currentSpellId);
    assert(runtime.observedCancelOwnCastBotGuid == bot.guid);
    assert(runtime.observedCancelOwnCastMapId == snapshot.mapId);
    assert(runtime.observedCancelOwnCastActionId == bot.currentSpellActionId);
    assert(runtime.observedCancelOwnCastEncounterId == bot.currentSpellEncounterId);
    assert(runtime.observedCancelOwnCastTargetGuid == bot.currentSpellTargetGuid);
    assert(runtime.observedCancelOwnCastTraceTargetGuid ==
        bot.currentSpellTraceTargetGuid);
    assert(runtime.observedCancelOwnCastSpellType == bot.currentSpellType);
    assert(runtime.observedCancelOwnCastSpellState == bot.currentSpellState);
    assert(runtime.observedCancelOwnCastEngineAction == bot.currentSpellEngineAction);
    assert(runtime.observedCancelOwnCastOnline == bot.online);
    assert(runtime.observedCancelOwnCastAlive == bot.alive);
    assert(runtime.observedCancelOwnCastBotMapId == bot.mapId);
    assert(runtime.observedCancelOwnCastBotInstanceId == bot.instanceId);
    assert(runtime.startedCancelOwnCastSpellId == bot.currentSpellId);
    assert(runtime.startedCancelOwnCastBotGuid == bot.guid);

    runtime.cancelOwnCastInspectResult = ActionResult::Impossible;
    runtime.cancelOwnCastInspectReason =
        "cancel_own_cast_live_spell_identity_mismatch";
    candidate.actionId = 0xcace2002ull;
    ActionExecutionResult const staleRejected =
        action.ExecuteDetailed(context, candidate);
    assert(staleRejected.result == ActionResult::Impossible);
    assert(staleRejected.reason ==
        "cancel_own_cast_live_spell_identity_mismatch");
    assert(runtime.cancelOwnCastStartCalls == 1);

    snapshot.members.front().currentSpellState =
        static_cast<std::uint32_t>(SpellSnapshotState::Casting);
    ThreatImpactEstimate const castingEstimate =
        action.EstimateThreatImpact(context, candidate);
    assert(castingEstimate.completeness == ThreatImpactCompleteness::Unknown);
    assert(castingEstimate.reason ==
        "cancel_own_cast_state_cleanup_threat_not_fully_audited");

    snapshot.members.front().currentSpellState =
        static_cast<std::uint32_t>(SpellSnapshotState::Delayed);
    ThreatImpactEstimate const delayedEstimate =
        action.EstimateThreatImpact(context, candidate);
    assert(delayedEstimate.completeness == ThreatImpactCompleteness::Unknown);

    candidate.targetGuid = 31;
    assert(!action.IsPossible(context, candidate, reason));
    candidate.targetGuid = 0;
    candidate.spellId++;
    assert(!action.IsPossible(context, candidate, reason));
    candidate.spellId = bot.currentSpellId;
    snapshot.members.front().currentSpellType = 0;
    assert(!action.IsPossible(context, candidate, reason));
}

void TestDismountForCombatActionUsesResolverFreeCommand()
{
    PartySnapshot snapshot;
    snapshot.groupId = 58;
    snapshot.mapId = 40;
    snapshot.instanceId = 108;
    snapshot.epoch = 16;

    PartyMemberSnapshot bot;
    bot.guid = 19;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.mounted = true;
    bot.taxiFlying = false;
    bot.selectionGuid = 29;
    snapshot.members.push_back(bot);

    HostileSnapshot hostile;
    hostile.guid = 29;
    hostile.alive = true;
    snapshot.hostiles.push_back(hostile);

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 2300);
    TestCoreAdapter runtime;
    context.coreActionRuntime = &runtime;

    DismountForCombatAction action;
    ActionCandidate candidate;
    candidate.actionId = 724;
    candidate.targetGuid = hostile.guid;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));

    ActionExecutionResult const dismounted = action.ExecuteDetailed(context, candidate);
    assert(dismounted.result == ActionResult::Success);
    assert(dismounted.reason ==
        "dismount_for_combat_unmounted_without_combat_side_effects");
    assert(runtime.dismountInspectCalls == 2);
    assert(runtime.dismountStartCalls == 1);
    assert(runtime.observedDismountTargetGuid == hostile.guid);
    assert(runtime.observedDismountBotGuid == bot.guid);
    assert(runtime.observedDismountMapId == snapshot.mapId);
    assert(runtime.observedDismountInstanceId == snapshot.instanceId);
    assert(runtime.observedDismountBotMapId == bot.mapId);
    assert(runtime.observedDismountBotInstanceId == bot.instanceId);
    assert(runtime.observedDismountOnline == bot.online);
    assert(runtime.observedDismountAlive == bot.alive);
    assert(runtime.startedDismountTargetGuid == hostile.guid);
    assert(runtime.startedDismountBotGuid == bot.guid);
    assert(runtime.startedDismountMapId == snapshot.mapId);
    assert(runtime.startedDismountInstanceId == snapshot.instanceId);
    assert(runtime.startedDismountBotMapId == bot.mapId);
    assert(runtime.startedDismountBotInstanceId == bot.instanceId);
    assert(runtime.startedDismountOnline == bot.online);
    assert(runtime.startedDismountAlive == bot.alive);

    runtime.dismountInspectResult = ActionResult::Useless;
    runtime.dismountInspectReason =
        "dismount_for_combat_actor_not_mounted_or_on_taxi";
    ActionExecutionResult const vetoed = action.ExecuteDetailed(context, candidate);
    assert(vetoed.result == ActionResult::Useless);
    assert(vetoed.reason ==
        "dismount_for_combat_actor_not_mounted_or_on_taxi");
    assert(runtime.dismountStartCalls == 1);

    candidate.actionId = 0;
    ActionExecutionResult const missingActionId =
        action.ExecuteDetailed(context, candidate);
    assert(missingActionId.result == ActionResult::Impossible);
    assert(missingActionId.reason == "core_action_missing_action_id");

    candidate.actionId = 725;
    snapshot.members.front().selectionGuid = 99;
    assert(!action.IsPossible(context, candidate, reason));
    ActionExecutionResult const snapshotVeto =
        action.ExecuteDetailed(context, candidate);
    assert(snapshotVeto.result == ActionResult::Impossible);
    assert(std::string(snapshotVeto.reason) ==
        "dismount_for_combat_not_mounted_for_selected_hostile");
}

void TestMovePointActionUsesResolverFreeCommand()
{
    PartySnapshot snapshot;
    snapshot.groupId = 57;
    snapshot.mapId = 39;
    snapshot.instanceId = 107;
    snapshot.epoch = 15;

    PartyMemberSnapshot bot;
    bot.guid = 17;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.isPlayerBot = true;
    bot.inCombat = false;
    bot.victimGuid = 0;
    bot.currentSpellId = 0;
    bot.x = 0.0f;
    bot.y = 6.0f;
    bot.z = 4.0f;
    snapshot.members.push_back(bot);

    PartyMemberSnapshot combatMember;
    combatMember.guid = 18;
    combatMember.mapId = snapshot.mapId;
    combatMember.instanceId = snapshot.instanceId;
    combatMember.online = true;
    combatMember.alive = true;
    combatMember.inCombat = true;
    snapshot.members.push_back(combatMember);

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 2200);
    TestCoreAdapter runtime;
    context.coreActionRuntime = &runtime;

    MovePointAction action(1.75f, 6.5f, 1.25f);
    ActionCandidate candidate;
    candidate.actionId = 0x10000002aULL;
    candidate.targetGuid = 0;
    candidate.hasDestination = true;
    candidate.destinationX = 12.0f;
    candidate.destinationY = 6.0f;
    candidate.destinationZ = 4.0f;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));

    ActionExecutionResult const started = action.ExecuteDetailed(context, candidate);
    assert(started.result == ActionResult::Success);
    assert(started.reason == "move_point_core_request_accepted");
    assert(runtime.movePointInspectCalls == 3);
    assert(runtime.movePointStartCalls == 1);
    assert(runtime.observedMovePointActionId == candidate.actionId);
    assert(runtime.observedMovePointPointId == 42u);
    assert(runtime.observedMovePointBotGuid == bot.guid);
    assert(runtime.observedMovePointMapId == snapshot.mapId);
    assert(runtime.observedMovePointIdentity.actor.guid == bot.guid);
    assert(runtime.observedMovePointIdentity.actor.mapId == snapshot.mapId);
    assert(runtime.observedMovePointIdentity.actor.instanceId == snapshot.instanceId);
    assert(runtime.observedMovePointIdentity.actor.botMapId == snapshot.mapId);
    assert(runtime.observedMovePointIdentity.actor.botInstanceId == snapshot.instanceId);
    assert(runtime.observedMovePointIdentity.actor.online);
    assert(runtime.observedMovePointIdentity.actor.alive);
    assert(runtime.observedMovePointIdentity.actionId == candidate.actionId);
    assert(runtime.observedMovePointIdentity.pointId == 42u);
    assert(runtime.observedMovePointIdentity.encounterId == 0u);
    assert(!runtime.observedMovePointIdentity.encounterActive);
    assert(runtime.startedMovePointIdentity.actor.guid == bot.guid);
    assert(runtime.startedMovePointIdentity.actionId == candidate.actionId);
    assert(runtime.startedMovePointIdentity.pointId == 42u);
    assert(std::fabs(runtime.observedMovePointX - 12.0f) < 0.0001f);
    assert(std::fabs(runtime.observedMovePointY - 6.0f) < 0.0001f);
    assert(std::fabs(runtime.observedMovePointZ - 4.0f) < 0.0001f);
    assert(std::fabs(runtime.observedMovePointArrivalTolerance - 1.75f) < 0.0001f);
    assert(std::fabs(runtime.observedMovePointSpeed - 6.5f) < 0.0001f);
    assert(std::fabs(runtime.observedMovePointFinalOrientation - 1.25f) < 0.0001f);
    assert(runtime.startedMovePointActionId == candidate.actionId);
    assert(runtime.startedMovePointPointId == 42u);
    assert(runtime.startedMovePointBotGuid == bot.guid);
    assert(std::fabs(runtime.startedMovePointX - 12.0f) < 0.0001f);
    assert(std::fabs(runtime.startedMovePointArrivalTolerance - 1.75f) < 0.0001f);
    assert(std::fabs(runtime.startedMovePointSpeed - 6.5f) < 0.0001f);
    assert(std::fabs(runtime.startedMovePointFinalOrientation - 1.25f) < 0.0001f);

    runtime.movePointInspectResult = ActionResult::Useless;
    runtime.movePointInspectReason = "move_point_actor_would_replace_unrelated_movement";
    ActionExecutionResult const vetoed = action.ExecuteDetailed(context, candidate);
    assert(vetoed.result == ActionResult::Useless);
    assert(vetoed.reason == "move_point_actor_would_replace_unrelated_movement");
    assert(runtime.movePointStartCalls == 1);

    candidate.actionId = 0;
    ActionExecutionResult const missingId = action.ExecuteDetailed(context, candidate);
    assert(missingId.result == ActionResult::Impossible);
    assert(runtime.movePointStartCalls == 1);

    MovePointAction invalidTolerance(0.0f, 0.0f, -10.0f);
    MovePointAction invalidSpeed(1.5f, -1.0f, -10.0f);
    MovePointAction invalidOrientation(1.5f, 2.0f,
        std::numeric_limits<float>::quiet_NaN());
    candidate.actionId = 0x10000002aULL;
    assert(!invalidTolerance.IsPossible(context, candidate, reason));
    assert(!invalidSpeed.IsPossible(context, candidate, reason));
    assert(!invalidOrientation.IsPossible(context, candidate, reason));
}

void TestMoveDistanceActionUsesResolverFreeCommand()
{
    PartySnapshot snapshot;
    snapshot.groupId = 56;
    snapshot.mapId = 38;
    snapshot.instanceId = 106;
    snapshot.epoch = 14;
    PartyMemberSnapshot bot;
    bot.guid = 16;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.isPlayerBot = true;
    bot.victimGuid = 27;
    bot.chaseTargetGuid = 27;
    bot.followTargetGuid = 18;
    bot.x = 0.0f;
    bot.y = 6.0f;
    bot.z = 4.0f;
    snapshot.members.push_back(bot);
    PartyMemberSnapshot followMember;
    followMember.guid = 18;
    followMember.mapId = snapshot.mapId;
    followMember.instanceId = snapshot.instanceId;
    followMember.online = true;
    followMember.alive = true;
    snapshot.members.push_back(followMember);
    HostileSnapshot hostile;
    hostile.guid = 27;
    hostile.alive = true;
    hostile.positionValid = true;
    hostile.x = 5.0f;
    hostile.y = 6.0f;
    hostile.z = 4.0f;
    snapshot.hostiles.push_back(hostile);

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 2100);
    TestCoreAdapter runtime;
    context.coreActionRuntime = &runtime;

    MoveDistanceAction action(9.5f);
    ActionCandidate candidate;
    candidate.actionId = 720;
    candidate.targetGuid = hostile.guid;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));
    ActionExecutionResult const moved = action.ExecuteDetailed(context, candidate);
    assert(moved.result == ActionResult::Success);
    assert(moved.reason ==
           "move_distance_core_request_accepted_over_preserved_targeted_movement");
    assert(runtime.moveDistanceInspectCalls == 3);
    assert(runtime.moveDistanceStartCalls == 1);
    assert(runtime.observedMoveDistanceGuid == hostile.guid);
    assert(runtime.observedMoveDistanceBotGuid == bot.guid);
    assert(runtime.observedMoveDistanceMapId == snapshot.mapId);
    assert(runtime.observedMoveDistanceActorIdentity.guid == bot.guid);
    assert(runtime.observedMoveDistanceActorIdentity.mapId == snapshot.mapId);
    assert(runtime.observedMoveDistanceActorIdentity.instanceId == snapshot.instanceId);
    assert(runtime.observedMoveDistanceActorIdentity.botMapId == bot.mapId);
    assert(runtime.observedMoveDistanceActorIdentity.botInstanceId == bot.instanceId);
    assert(runtime.observedMoveDistanceActorIdentity.online);
    assert(runtime.observedMoveDistanceActorIdentity.alive);
    assert(runtime.observedMoveDistanceMovementIdentity.chaseTargetGuid == bot.chaseTargetGuid);
    assert(runtime.observedMoveDistanceMovementIdentity.followTargetGuid == bot.followTargetGuid);
    assert(runtime.observedMoveDistanceMovementIdentity.followTarget.guid == followMember.guid);
    assert(runtime.observedMoveDistanceMovementIdentity.followTarget.groupId == snapshot.groupId);
    assert(runtime.observedMoveDistanceMovementIdentity.followTarget.mapId == snapshot.mapId);
    assert(runtime.observedMoveDistanceMovementIdentity.followTarget.instanceId == snapshot.instanceId);
    assert(runtime.observedMoveDistanceMovementIdentity.followTarget.online);
    assert(runtime.observedMoveDistanceMovementIdentity.followTarget.alive);
    assert(std::fabs(runtime.observedMoveDistanceDistance - 9.5f) < 0.0001f);
    assert(runtime.startedMoveDistanceGuid == hostile.guid);
    assert(runtime.startedMoveDistanceBotGuid == bot.guid);
    assert(runtime.startedMoveDistanceActorIdentity.guid == bot.guid);
    assert(runtime.startedMoveDistanceMovementIdentity.chaseTargetGuid == bot.chaseTargetGuid);
    assert(runtime.startedMoveDistanceMovementIdentity.followTargetGuid == bot.followTargetGuid);
    assert(runtime.startedMoveDistanceMovementIdentity.followTarget.guid == followMember.guid);
    assert(std::fabs(runtime.startedMoveDistanceDistance - 9.5f) < 0.0001f);

    candidate.actionId = 723;
    candidate.targetGuid = 99;
    std::uint32_t const inspectBeforeMalformed = runtime.moveDistanceInspectCalls;
    ActionExecutionResult const malformed = action.ExecuteDetailed(context, candidate);
    assert(malformed.result == ActionResult::Impossible);
    assert(malformed.reason ==
           "move_distance_snapshot_victim_or_configuration_invalid");
    assert(runtime.moveDistanceInspectCalls == inspectBeforeMalformed);
    assert(runtime.moveDistanceStartCalls == 1);

    candidate.targetGuid = hostile.guid;
    runtime.moveDistanceInspectResult = ActionResult::Useless;
    runtime.moveDistanceInspectReason = "move_distance_unrelated_movement_active";
    ActionExecutionResult const vetoed = action.ExecuteDetailed(context, candidate);
    assert(vetoed.result == ActionResult::Useless);
    assert(vetoed.reason == "move_distance_unrelated_movement_active");
    assert(runtime.moveDistanceStartCalls == 1);

    MoveDistanceAction invalidNan(std::numeric_limits<float>::quiet_NaN());
    MoveDistanceAction invalidZero(0.0f);
    assert(!invalidNan.IsPossible(context, candidate, reason));
    assert(!invalidZero.IsPossible(context, candidate, reason));
}

void TestChaseTargetActionUsesResolverFreeCommand()
{
    PartySnapshot snapshot;
    snapshot.groupId = 55;
    snapshot.mapId = 37;
    snapshot.instanceId = 105;
    snapshot.epoch = 13;

    PartyMemberSnapshot bot;
    bot.guid = 15;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.isPlayerBot = true;
    bot.victimGuid = 26;
    bot.chaseTargetGuid = 29;
    bot.followTargetGuid = 28;
    snapshot.members.push_back(bot);
    PartyMemberSnapshot followMember;
    followMember.guid = 28;
    followMember.mapId = snapshot.mapId;
    followMember.instanceId = snapshot.instanceId;
    followMember.online = true;
    followMember.alive = true;
    snapshot.members.push_back(followMember);

    HostileSnapshot hostile;
    hostile.guid = 26;
    hostile.alive = true;
    snapshot.hostiles.push_back(hostile);

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 2000);
    TestCoreAdapter runtime;
    context.coreActionRuntime = &runtime;

    ChaseTargetAction action(1.75f, 0.35f);
    ActionCandidate candidate;
    candidate.actionId = 721;
    candidate.targetGuid = hostile.guid;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));

    ActionExecutionResult const chased = action.ExecuteDetailed(context, candidate);
    assert(chased.result == ActionResult::Success);
    assert(chased.reason == "chase_target_core_movement_request_accepted");
    assert(runtime.chaseTargetInspectCalls == 3);
    assert(runtime.chaseTargetStartCalls == 1);
    assert(runtime.observedChaseTargetGuid == hostile.guid);
    assert(runtime.observedChaseTargetActorIdentity.guid == bot.guid);
    assert(runtime.observedChaseTargetActorIdentity.mapId == snapshot.mapId);
    assert(runtime.observedChaseTargetActorIdentity.instanceId == snapshot.instanceId);
    assert(runtime.observedChaseTargetActorIdentity.botMapId == bot.mapId);
    assert(runtime.observedChaseTargetActorIdentity.botInstanceId == bot.instanceId);
    assert(runtime.observedChaseTargetActorIdentity.online == bot.online);
    assert(runtime.observedChaseTargetActorIdentity.alive == bot.alive);
    assert(runtime.observedChaseTargetMovementIdentity.groupId == snapshot.groupId);
    assert(runtime.observedChaseTargetMovementIdentity.chaseTargetGuid == bot.chaseTargetGuid);
    assert(runtime.observedChaseTargetMovementIdentity.followTargetGuid == bot.followTargetGuid);
    assert(runtime.observedChaseTargetMovementIdentity.followTarget.guid == followMember.guid);
    assert(runtime.observedChaseTargetMovementIdentity.followTarget.groupId == snapshot.groupId);
    assert(runtime.observedChaseTargetMovementIdentity.followTarget.mapId == followMember.mapId);
    assert(runtime.observedChaseTargetMovementIdentity.followTarget.instanceId == followMember.instanceId);
    assert(runtime.observedChaseTargetMovementIdentity.followTarget.online == followMember.online);
    assert(runtime.observedChaseTargetMovementIdentity.followTarget.alive == followMember.alive);
    assert(std::fabs(runtime.observedChaseTargetDistance - 1.75f) < 0.0001f);
    assert(std::fabs(runtime.observedChaseTargetAngle - 0.35f) < 0.0001f);
    assert(runtime.startedChaseTargetGuid == hostile.guid);
    assert(runtime.startedChaseTargetActorIdentity.guid == bot.guid);
    assert(runtime.startedChaseTargetMovementIdentity.followTarget.guid == followMember.guid);
    assert(runtime.startedChaseTargetMovementIdentity.followTarget.groupId == snapshot.groupId);
    assert(std::fabs(runtime.startedChaseTargetDistance - 1.75f) < 0.0001f);
    assert(std::fabs(runtime.startedChaseTargetAngle - 0.35f) < 0.0001f);

    candidate.actionId = 722;
    candidate.targetGuid = 99;
    std::uint32_t const inspectBeforeMalformed = runtime.chaseTargetInspectCalls;
    ActionExecutionResult const malformed = action.ExecuteDetailed(context, candidate);
    assert(malformed.result == ActionResult::Impossible);
    assert(malformed.reason == "chase_target_snapshot_victim_or_configuration_invalid");
    assert(runtime.chaseTargetInspectCalls == inspectBeforeMalformed);
    assert(runtime.chaseTargetStartCalls == 1);

    candidate.targetGuid = hostile.guid;
    runtime.chaseTargetInspectResult = ActionResult::Useless;
    runtime.chaseTargetInspectReason = "chase_target_same_core_chase_already_active";
    ActionExecutionResult const vetoed = action.ExecuteDetailed(context, candidate);
    assert(vetoed.result == ActionResult::Useless);
    assert(vetoed.reason == "chase_target_same_core_chase_already_active");
    assert(runtime.chaseTargetStartCalls == 1);

    ChaseTargetAction invalid(std::numeric_limits<float>::quiet_NaN(), 0.0f);
    assert(!invalid.IsPossible(context, candidate, reason));
}

void TestStopChaseActionUsesResolverFreeCommand()
{
    PartySnapshot snapshot;
    snapshot.groupId = 56;
    snapshot.mapId = 38;
    snapshot.instanceId = 106;
    snapshot.epoch = 14;

    PartyMemberSnapshot bot;
    bot.guid = 16;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.isPlayerBot = true;
    bot.victimGuid = 27;
    bot.chaseTargetGuid = 27;
    snapshot.members.push_back(bot);

    HostileSnapshot hostile;
    hostile.guid = 27;
    hostile.alive = true;
    snapshot.hostiles.push_back(hostile);

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 2100);
    TestCoreAdapter runtime;
    context.coreActionRuntime = &runtime;

    StopChaseAction action;
    ActionCandidate candidate;
    candidate.actionId = 722;
    candidate.targetGuid = hostile.guid;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));

    ActionExecutionResult const stopped = action.ExecuteDetailed(context, candidate);
    assert(stopped.result == ActionResult::Success);
    assert(stopped.reason ==
           "stop_chase_expired_targeted_movement_preserving_combat");
    assert(runtime.stopChaseInspectCalls == 3);
    assert(runtime.stopChaseStartCalls == 1);
    assert(runtime.observedStopChaseVictimGuid == hostile.guid);
    assert(runtime.observedStopChaseBotGuid == bot.guid);
    assert(runtime.observedStopChaseMapId == snapshot.mapId);
    assert(runtime.observedStopChaseInstanceId == snapshot.instanceId);
    assert(runtime.observedStopChaseBotMapId == bot.mapId);
    assert(runtime.observedStopChaseBotInstanceId == bot.instanceId);
    assert(runtime.observedStopChaseOnline == bot.online);
    assert(runtime.observedStopChaseAlive == bot.alive);
    assert(runtime.startedStopChaseVictimGuid == hostile.guid);
    assert(runtime.startedStopChaseBotGuid == bot.guid);

    candidate.actionId = 723;
    candidate.targetGuid = 99;
    std::uint32_t const beforeMalformed = runtime.stopChaseInspectCalls;
    ActionExecutionResult const malformed = action.ExecuteDetailed(context, candidate);
    assert(malformed.result == ActionResult::Impossible);
    assert(malformed.reason == "stop_chase_snapshot_victim_or_chase_invalid");
    assert(runtime.stopChaseInspectCalls == beforeMalformed);
    assert(runtime.stopChaseStartCalls == 1);

    candidate.targetGuid = hostile.guid;
    candidate.actionId = 724;
    runtime.stopChaseInspectResult = ActionResult::Useless;
    runtime.stopChaseInspectReason = "stop_chase_no_current_chase";
    ActionExecutionResult const stale = action.ExecuteDetailed(context, candidate);
    assert(stale.result == ActionResult::Useless);
    assert(stale.reason == "stop_chase_no_current_chase");
    assert(runtime.stopChaseStartCalls == 1);

    runtime.stopChaseInspectResult = ActionResult::Success;
    runtime.stopChaseStartResult = ActionResult::Failed;
    runtime.stopChaseStartReason = "stop_chase_expiry_postcondition_failed";
    candidate.actionId = 725;
    ActionExecutionResult const failed = action.ExecuteDetailed(context, candidate);
    assert(failed.result == ActionResult::Failed);
    assert(failed.reason == "stop_chase_expiry_postcondition_failed");
}
void TestStopStaleChaseActionUsesResolverFreeCommand()
{
    PartySnapshot snapshot;
    snapshot.groupId = 57;
    snapshot.mapId = 39;
    snapshot.instanceId = 107;
    snapshot.epoch = 15;

    PartyMemberSnapshot bot;
    bot.guid = 17;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.isPlayerBot = true;
    bot.victimGuid = 28;
    bot.chaseTargetGuid = 29;
    snapshot.members.push_back(bot);

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 2200);
    TestCoreAdapter runtime;
    context.coreActionRuntime = &runtime;

    StopStaleChaseAction action;
    ActionCandidate candidate;
    candidate.actionId = 726;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));

    ActionExecutionResult const stopped = action.ExecuteDetailed(context, candidate);
    assert(stopped.result == ActionResult::Success);
    assert(stopped.reason ==
           "stop_stale_chase_expired_targeted_generators_preserving_combat");
    assert(runtime.stopStaleChaseInspectCalls == 3);
    assert(runtime.stopStaleChaseStartCalls == 1);
    assert(runtime.observedStopStaleChaseGuid == bot.chaseTargetGuid);
    assert(runtime.observedStopStaleChaseVictimGuid == bot.victimGuid);
    assert(runtime.observedStopStaleChaseBotGuid == bot.guid);
    assert(runtime.observedStopStaleChaseMapId == snapshot.mapId);
    assert(runtime.observedStopStaleChaseInstanceId == snapshot.instanceId);
    assert(runtime.observedStopStaleChaseBotMapId == bot.mapId);
    assert(runtime.observedStopStaleChaseBotInstanceId == bot.instanceId);
    assert(runtime.observedStopStaleChaseOnline == bot.online);
    assert(runtime.observedStopStaleChaseAlive == bot.alive);
    assert(runtime.startedStopStaleChaseGuid == bot.chaseTargetGuid);
    assert(runtime.startedStopStaleChaseVictimGuid == bot.victimGuid);
    assert(runtime.startedStopStaleChaseBotGuid == bot.guid);

    candidate.actionId = 727;
    candidate.targetGuid = 98;
    std::uint32_t const beforeMalformed = runtime.stopStaleChaseInspectCalls;
    ActionExecutionResult const malformed = action.ExecuteDetailed(context, candidate);
    assert(malformed.result == ActionResult::Impossible);
    assert(malformed.reason == "stop_stale_chase_snapshot_stale_or_invalid");
    assert(runtime.stopStaleChaseInspectCalls == beforeMalformed);
    assert(runtime.stopStaleChaseStartCalls == 1);

    candidate.targetGuid = 0;
    candidate.actionId = 728;
    runtime.stopStaleChaseInspectResult = ActionResult::Impossible;
    runtime.stopStaleChaseInspectReason = "stop_stale_chase_live_generator_mismatch";
    ActionExecutionResult const stale = action.ExecuteDetailed(context, candidate);
    assert(stale.result == ActionResult::Impossible);
    assert(stale.reason == "stop_stale_chase_live_generator_mismatch");
    assert(runtime.stopStaleChaseStartCalls == 1);

    runtime.stopStaleChaseInspectResult = ActionResult::Success;
    runtime.stopStaleChaseStartResult = ActionResult::Failed;
    runtime.stopStaleChaseStartReason = "stop_stale_chase_expiry_postcondition_failed";
    candidate.actionId = 729;
    ActionExecutionResult const failed = action.ExecuteDetailed(context, candidate);
    assert(failed.result == ActionResult::Failed);
    assert(failed.reason == "stop_stale_chase_expiry_postcondition_failed");

    PartySnapshot currentVictimSnapshot = snapshot;
    currentVictimSnapshot.members[0].chaseTargetGuid =
        currentVictimSnapshot.members[0].victimGuid;
    PartyCoordinator currentVictimCoordinator;
    DecisionContext currentVictimContext(
        currentVictimSnapshot, currentVictimSnapshot.members.front(),
        currentVictimCoordinator, 2300);
    assert(!action.IsPossible(currentVictimContext, ActionCandidate(), reason));
    assert(reason == "stop_stale_chase_missing_stale_chase_snapshot");
}

void TestStopPointMovementActionUsesResolverFreeCommand()
{
    PartySnapshot snapshot;
    snapshot.groupId = 53;
    snapshot.mapId = 35;
    snapshot.instanceId = 103;
    snapshot.epoch = 11;

    PartyMemberSnapshot bot;
    bot.guid = 13;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.isPlayerBot = true;
    bot.pointMovementRequestIdentity = 9001;
    bot.pointMovementPointId = 321;
    snapshot.members.push_back(bot);

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 1800);
    TestCoreAdapter runtime;
    context.coreActionRuntime = &runtime;

    StopPointMovementAction action;
    ActionCandidate candidate;
    candidate.actionId = 706;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));

    ActionExecutionResult const started = action.ExecuteDetailed(context, candidate);
    assert(started.result == ActionResult::Success);
    assert(started.reason ==
           "stop_point_movement_expired_matching_engine_generator");
    assert(runtime.stopPointOwnsCalls == 2);
    assert(runtime.stopPointInspectCalls == 2);
    assert(runtime.stopPointStartCalls == 1);
    assert(runtime.observedStopPointBotGuid == bot.guid);
    assert(runtime.observedStopPointActorGuid == bot.guid);
    assert(runtime.observedStopPointRequestIdentity ==
           bot.pointMovementRequestIdentity);
    assert(runtime.observedStopPointId == bot.pointMovementPointId);
    assert(runtime.observedStopPointMapId == snapshot.mapId);
    assert(runtime.observedStopPointInstanceId == snapshot.instanceId);
    assert(runtime.observedStopPointEncounterId == 0);
    assert(!runtime.observedStopPointEncounterActive);
    assert(runtime.startedStopPointBotGuid == bot.guid);
    assert(runtime.startedStopPointActorGuid == bot.guid);
    assert(runtime.startedStopPointRequestIdentity ==
           bot.pointMovementRequestIdentity);
    assert(runtime.startedStopPointId == bot.pointMovementPointId);

    runtime.stopPointInspectResult = ActionResult::Impossible;
    runtime.stopPointInspectReason =
        "stop_point_movement_live_generator_identity_mismatch";
    candidate.actionId = 707;
    ActionExecutionResult const stale = action.ExecuteDetailed(context, candidate);
    assert(stale.result == ActionResult::Impossible);
    assert(stale.reason ==
           "stop_point_movement_live_generator_identity_mismatch");
    assert(runtime.stopPointStartCalls == 1);

    runtime.stopPointRequestOwned = false;
    assert(!action.IsPossible(context, candidate, reason));
    assert(reason == "stop_point_movement_request_not_owned");
}
void TestSelectHostileTargetActionUsesResolverFreeCommand()
{
    PartySnapshot snapshot;
    snapshot.groupId = 52;
    snapshot.mapId = 34;
    snapshot.instanceId = 102;
    snapshot.epoch = 10;

    PartyMemberSnapshot bot;
    bot.guid = 12;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.isPlayerBot = true;
    bot.selectionGuid = 21;
    snapshot.members.push_back(bot);

    HostileSnapshot hostile;
    hostile.guid = 23;
    hostile.alive = true;
    snapshot.hostiles.push_back(hostile);

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 1700);
    TestCoreAdapter runtime;
    context.coreActionRuntime = &runtime;

    SelectHostileTargetAction action;
    ActionCandidate candidate;
    candidate.actionId = 705;
    candidate.targetGuid = hostile.guid;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));

    ActionExecutionResult const started = action.ExecuteDetailed(context, candidate);
    assert(started.result == ActionResult::Success);
    assert(started.reason == "select_hostile_target_selected");
    assert(runtime.selectTargetPreflightCalls == 3);
    assert(runtime.selectTargetStartCalls == 1);
    assert(runtime.observedSelectTargetGuid == hostile.guid);
    assert(runtime.observedSelectTargetBotGuid == bot.guid);
    assert(runtime.observedSelectTargetMapId == snapshot.mapId);
    assert(runtime.observedSelectTargetInstanceId == snapshot.instanceId);
    assert(runtime.observedSelectTargetBotMapId == bot.mapId);
    assert(runtime.observedSelectTargetBotInstanceId == bot.instanceId);
    assert(runtime.observedSelectTargetOnline == bot.online);
    assert(runtime.observedSelectTargetAlive == bot.alive);
    assert(runtime.startedSelectTargetGuid == hostile.guid);

    runtime.selectTargetPreflightReason = "select_hostile_target_not_attackable";
    candidate.actionId = 706;
    ActionExecutionResult const vetoed = action.ExecuteDetailed(context, candidate);
    assert(vetoed.result == ActionResult::Impossible);
    assert(vetoed.reason == "select_hostile_target_not_attackable");
    assert(runtime.selectTargetStartCalls == 1);
}

void TestAttackTargetActionUsesResolverFreeCommand()
{
    PartySnapshot snapshot;
    snapshot.groupId = 54;
    snapshot.mapId = 36;
    snapshot.instanceId = 104;
    snapshot.epoch = 12;

    PartyMemberSnapshot bot;
    bot.guid = 14;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.isPlayerBot = true;
    bot.selectionGuid = 25;
    snapshot.members.push_back(bot);

    HostileSnapshot hostile;
    hostile.guid = 25;
    hostile.alive = true;
    snapshot.hostiles.push_back(hostile);

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 1900);
    TestCoreAdapter runtime;
    context.coreActionRuntime = &runtime;

    AttackTargetAction action;
    ActionCandidate candidate;
    candidate.actionId = 712;
    candidate.targetGuid = hostile.guid;
    candidate.mainTankAssistGuid = 26;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));

    ActionExecutionResult const started = action.ExecuteDetailed(context, candidate);
    assert(started.result == ActionResult::Success);
    assert(started.reason == "attack_target_auto_attack_request_accepted");
    assert(runtime.attackTargetInspectCalls == 3);
    assert(runtime.attackTargetStartCalls == 1);
    assert(runtime.attackTargetAssistPreflightCalls == 3);
    assert(runtime.observedAttackTargetGuid == hostile.guid);
    assert(runtime.observedAttackTargetMainTankAssistGuid == candidate.mainTankAssistGuid);
    assert(runtime.observedAttackTargetBotGuid == bot.guid);
    assert(runtime.observedAttackTargetMapId == snapshot.mapId);
    assert(runtime.observedAttackTargetInstanceId == snapshot.instanceId);
    assert(runtime.observedAttackTargetBotMapId == bot.mapId);
    assert(runtime.observedAttackTargetBotInstanceId == bot.instanceId);
    assert(runtime.observedAttackTargetOnline == bot.online);
    assert(runtime.observedAttackTargetAlive == bot.alive);
    assert(runtime.observedAttackTargetGroupId == snapshot.groupId);
    assert(runtime.observedAttackTargetAssistGuid == candidate.mainTankAssistGuid);
    assert(runtime.observedAttackTargetAssistTargetGuid == hostile.guid);
    assert(runtime.observedAttackTargetAssistBotGuid == bot.guid);
    assert(runtime.observedAttackTargetAssistGroupId == snapshot.groupId);
    assert(runtime.startedAttackTargetGuid == hostile.guid);
    assert(runtime.startedAttackTargetMainTankAssistGuid == candidate.mainTankAssistGuid);
    assert(runtime.startedAttackTargetGroupId == snapshot.groupId);

    runtime.attackTargetInspectResult = ActionResult::Useless;
    runtime.attackTargetInspectReason = "attack_target_actor_mounted";
    candidate.actionId = 713;
    ActionExecutionResult const useless = action.ExecuteDetailed(context, candidate);
    assert(useless.result == ActionResult::Useless);
    assert(useless.reason == "attack_target_actor_mounted");
    assert(runtime.attackTargetStartCalls == 1);

    runtime.attackTargetInspectResult = ActionResult::Impossible;
    runtime.attackTargetInspectReason = "attack_target_live_selection_mismatch";
    candidate.actionId = 714;
    ActionExecutionResult const stale = action.ExecuteDetailed(context, candidate);
    assert(stale.result == ActionResult::Impossible);
    assert(stale.reason == "attack_target_live_selection_mismatch");
    assert(runtime.attackTargetStartCalls == 1);

    runtime.attackTargetInspectResult = ActionResult::Success;
    runtime.attackTargetStartResult = ActionResult::Failed;
    runtime.attackTargetStartReason = "attack_target_core_attack_postcondition_failed";
    candidate.actionId = 715;
    ActionExecutionResult const failed = action.ExecuteDetailed(context, candidate);
    assert(failed.result == ActionResult::Failed);
    assert(failed.reason == "attack_target_core_attack_postcondition_failed");
    assert(runtime.attackTargetStartCalls == 2);

    candidate.actionId = 716;
    candidate.targetGuid = 99;
    std::uint32_t const inspectionsBeforeMalformedIntent = runtime.attackTargetInspectCalls;
    ActionExecutionResult const malformed = action.ExecuteDetailed(context, candidate);
    assert(malformed.result == ActionResult::Impossible);
    assert(malformed.reason == "attack_target_not_selected_live_hostile_snapshot");
    assert(runtime.attackTargetInspectCalls == inspectionsBeforeMalformedIntent);
    assert(runtime.attackTargetStartCalls == 2);
}

void TestStopAutoAttackActionUsesResolverFreeCommand()
{
    PartySnapshot snapshot; snapshot.groupId=53; snapshot.mapId=35; snapshot.instanceId=103; snapshot.epoch=11;
    PartyMemberSnapshot bot; bot.guid=13; bot.mapId=snapshot.mapId; bot.instanceId=snapshot.instanceId;
    bot.online=true; bot.alive=true; bot.isPlayerBot=true; bot.victimGuid=24; bot.selectionGuid=24;
    snapshot.members.push_back(bot);
    PartyCoordinator coordinator; DecisionContext context(snapshot,snapshot.members.front(),coordinator,1800);
    TestCoreAdapter runtime; context.coreActionRuntime=&runtime;
    StopAutoAttackAction action; ActionCandidate candidate; candidate.actionId=707; std::string reason;
    assert(action.IsPossible(context,candidate,reason)); assert(action.IsUseful(context,candidate,reason));
    ActionExecutionResult const started=action.ExecuteDetailed(context,candidate);
    assert(started.result==ActionResult::Success&&started.reason=="stop_auto_attack_stopped_expected_victim");
    assert(runtime.stopAutoAttackInspectCalls==2&&runtime.stopAutoAttackStartCalls==1);
    assert(runtime.observedStopAutoAttackVictimGuid == bot.victimGuid);
    assert(runtime.observedStopAutoAttackBotGuid == bot.guid);
    assert(runtime.observedStopAutoAttackMapId == snapshot.mapId);
    assert(runtime.observedStopAutoAttackInstanceId == snapshot.instanceId);
    assert(runtime.observedStopAutoAttackBotMapId == bot.mapId);
    assert(runtime.observedStopAutoAttackBotInstanceId == bot.instanceId);
    assert(runtime.observedStopAutoAttackOnline == bot.online);
    assert(runtime.observedStopAutoAttackAlive == bot.alive);
    assert(runtime.startedStopAutoAttackVictimGuid == bot.victimGuid);
    assert(runtime.startedStopAutoAttackBotGuid == bot.guid);
    assert(runtime.startedStopAutoAttackMapId == snapshot.mapId);
    assert(runtime.startedStopAutoAttackInstanceId == snapshot.instanceId);
    assert(runtime.startedStopAutoAttackBotMapId == bot.mapId);
    assert(runtime.startedStopAutoAttackBotInstanceId == bot.instanceId);
    assert(runtime.startedStopAutoAttackOnline == bot.online);
    assert(runtime.startedStopAutoAttackAlive == bot.alive);
    candidate.targetGuid=99; candidate.actionId=711;
    std::uint32_t const inspectCallsBeforeInvalidIntent=runtime.stopAutoAttackInspectCalls;
    ActionExecutionResult const invalidIntent=action.ExecuteDetailed(context,candidate);
    assert(invalidIntent.result==ActionResult::Impossible);
    assert(invalidIntent.reason=="stop_auto_attack_snapshot_intent_invalid");
    assert(runtime.stopAutoAttackInspectCalls==inspectCallsBeforeInvalidIntent);
    candidate.targetGuid=0;
    runtime.stopAutoAttackInspectResult=ActionResult::Useless;
    runtime.stopAutoAttackInspectReason="stop_auto_attack_melee_already_stopped"; candidate.actionId=708;
    ActionExecutionResult const useless=action.ExecuteDetailed(context,candidate);
    assert(useless.result==ActionResult::Useless&&useless.reason=="stop_auto_attack_melee_already_stopped");
    assert(runtime.stopAutoAttackStartCalls==1);
    runtime.stopAutoAttackInspectResult=ActionResult::Impossible;
    runtime.stopAutoAttackInspectReason="stop_auto_attack_live_victim_mismatch"; candidate.actionId=709;
    ActionExecutionResult const stale=action.ExecuteDetailed(context,candidate);
    assert(stale.result==ActionResult::Impossible&&stale.reason=="stop_auto_attack_live_victim_mismatch");
    assert(runtime.stopAutoAttackStartCalls==1);
    runtime.stopAutoAttackInspectResult=ActionResult::Success;
    runtime.stopAutoAttackStartResult=ActionResult::Failed;
    runtime.stopAutoAttackStartReason="stop_auto_attack_postcondition_failed"; candidate.actionId=710;
    ActionExecutionResult const failed=action.ExecuteDetailed(context,candidate);
    assert(failed.result==ActionResult::Failed&&failed.reason=="stop_auto_attack_postcondition_failed");
    assert(runtime.stopAutoAttackStartCalls==2);
}

void TestStopFollowingActionUsesResolverFreeCommand()
{
    PartySnapshot snapshot;
    snapshot.groupId=55;snapshot.mapId=37;snapshot.instanceId=105;snapshot.epoch=13;
    PartyMemberSnapshot bot;
    bot.guid=15;bot.mapId=snapshot.mapId;bot.instanceId=snapshot.instanceId;
    bot.online=true;bot.alive=true;bot.isPlayerBot=true;bot.followTargetGuid=26;
    snapshot.members.push_back(bot);
    PartyCoordinator coordinator;
    DecisionContext context(snapshot,snapshot.members.front(),coordinator,2000);
    TestCoreAdapter runtime;
    context.coreActionRuntime=&runtime;
    StopFollowingAction action;
    ActionCandidate candidate;candidate.actionId=717;
    std::string reason;
    assert(action.IsPossible(context,candidate,reason));
    assert(action.IsUseful(context,candidate,reason));
    ActionExecutionResult const stopped=action.ExecuteDetailed(context,candidate);
    assert(stopped.result==ActionResult::Success);
    assert(stopped.reason=="stop_following_stopped");
    assert(runtime.stopFollowingInspectCalls==2&&runtime.stopFollowingStartCalls==1);
    assert(runtime.observedStopFollowingTargetGuid==bot.followTargetGuid);
    assert(runtime.observedStopFollowingBotGuid==bot.guid);
    assert(runtime.observedStopFollowingMapId==snapshot.mapId);
    assert(runtime.observedStopFollowingInstanceId==snapshot.instanceId);
    assert(runtime.observedStopFollowingBotMapId==bot.mapId);
    assert(runtime.observedStopFollowingBotInstanceId==bot.instanceId);
    assert(runtime.observedStopFollowingOnline);
    assert(runtime.observedStopFollowingAlive);
    assert(runtime.startedStopFollowingTargetGuid==bot.followTargetGuid);
    assert(runtime.startedStopFollowingBotGuid==bot.guid);

    candidate.targetGuid=99;candidate.actionId=718;
    std::uint32_t const inspectionsBeforeMalformed=runtime.stopFollowingInspectCalls;
    ActionExecutionResult const malformed=action.ExecuteDetailed(context,candidate);
    assert(malformed.result==ActionResult::Impossible);
    assert(malformed.reason=="stop_following_snapshot_intent_invalid");
    assert(runtime.stopFollowingInspectCalls==inspectionsBeforeMalformed);
    assert(runtime.stopFollowingStartCalls==1);

    candidate.targetGuid=0;
    runtime.stopFollowingInspectResult=ActionResult::Impossible;
    runtime.stopFollowingInspectReason="stop_following_live_target_mismatch";
    candidate.actionId=719;
    ActionExecutionResult const stale=action.ExecuteDetailed(context,candidate);
    assert(stale.result==ActionResult::Impossible&&stale.reason=="stop_following_live_target_mismatch");
    assert(runtime.stopFollowingStartCalls==1);

    runtime.stopFollowingInspectResult=ActionResult::Useless;
    runtime.stopFollowingInspectReason="stop_following_not_currently_following";
    candidate.actionId=720;
    ActionExecutionResult const noLongerFollowing=action.ExecuteDetailed(context,candidate);
    assert(noLongerFollowing.result==ActionResult::Useless);
    assert(noLongerFollowing.reason=="stop_following_not_currently_following");
    assert(runtime.stopFollowingStartCalls==1);

    runtime.stopFollowingInspectResult=ActionResult::Success;
    runtime.stopFollowingStartResult=ActionResult::Failed;
    runtime.stopFollowingStartReason="stop_following_postcondition_failed";
    candidate.actionId=721;
    ActionExecutionResult const failed=action.ExecuteDetailed(context,candidate);
    assert(failed.result==ActionResult::Failed);
    assert(failed.reason=="stop_following_postcondition_failed");
    assert(runtime.stopFollowingStartCalls==2);
}

void TestStopUnattackableTargetActionUsesResolverFreeCommand()
{
    PartySnapshot snapshot;
    snapshot.groupId = 54;
    snapshot.mapId = 36;
    snapshot.instanceId = 104;
    snapshot.epoch = 12;
    PartyMemberSnapshot bot;
    bot.guid = 14;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.isPlayerBot = true;
    bot.victimGuid = 25;
    bot.victimAttackable = false;
    snapshot.members.push_back(bot);
    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 1900);
    TestCoreAdapter runtime;
    context.coreActionRuntime = &runtime;
    StopUnattackableTargetAction action;
    ActionCandidate candidate;
    candidate.actionId = 712;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));
    ActionExecutionResult const stopped = action.ExecuteDetailed(context, candidate);
    assert(stopped.result == ActionResult::Success);
    assert(stopped.reason == "stop_unattackable_target_stopped");
    assert(runtime.stopUnattackableInspectCalls == 2);
    assert(runtime.stopUnattackableStartCalls == 1);
    assert(runtime.observedStopUnattackableVictimGuid == bot.victimGuid);
    assert(runtime.observedStopUnattackableBotGuid == bot.guid);
    assert(runtime.observedStopUnattackableMapId == snapshot.mapId);
    assert(runtime.observedStopUnattackableInstanceId == snapshot.instanceId);
    assert(runtime.observedStopUnattackableBotMapId == bot.mapId);
    assert(runtime.observedStopUnattackableBotInstanceId == bot.instanceId);
    assert(runtime.observedStopUnattackableOnline == bot.online);
    assert(runtime.observedStopUnattackableAlive == bot.alive);
    assert(runtime.startedStopUnattackableVictimGuid == bot.victimGuid);
    assert(runtime.startedStopUnattackableBotGuid == bot.guid);
    assert(runtime.startedStopUnattackableMapId == snapshot.mapId);
    assert(runtime.startedStopUnattackableInstanceId == snapshot.instanceId);
    assert(runtime.startedStopUnattackableBotMapId == bot.mapId);
    assert(runtime.startedStopUnattackableBotInstanceId == bot.instanceId);
    assert(runtime.startedStopUnattackableOnline == bot.online);
    assert(runtime.startedStopUnattackableAlive == bot.alive);

    candidate.targetGuid = 99;
    candidate.actionId = 713;
    std::uint32_t const inspectionsBeforeMalformed = runtime.stopUnattackableInspectCalls;
    ActionExecutionResult const malformed = action.ExecuteDetailed(context, candidate);
    assert(malformed.result == ActionResult::Impossible);
    assert(malformed.reason == "stop_unattackable_target_snapshot_intent_invalid");
    assert(runtime.stopUnattackableInspectCalls == inspectionsBeforeMalformed);
    assert(runtime.stopUnattackableStartCalls == 1);

    candidate.targetGuid = 0;
    runtime.stopUnattackableInspectResult = ActionResult::Useless;
    runtime.stopUnattackableInspectReason = "stop_unattackable_target_live_victim_still_attackable";
    candidate.actionId = 714;
    ActionExecutionResult const staleNegativeSnapshot = action.ExecuteDetailed(context, candidate);
    assert(staleNegativeSnapshot.result == ActionResult::Useless);
    assert(staleNegativeSnapshot.reason == "stop_unattackable_target_live_victim_still_attackable");
    assert(runtime.stopUnattackableStartCalls == 1);

    runtime.stopUnattackableInspectResult = ActionResult::Impossible;
    runtime.stopUnattackableInspectReason = "stop_unattackable_target_live_victim_mismatch";
    candidate.actionId = 715;
    ActionExecutionResult const staleVictim = action.ExecuteDetailed(context, candidate);
    assert(staleVictim.result == ActionResult::Impossible);
    assert(staleVictim.reason == "stop_unattackable_target_live_victim_mismatch");
    assert(runtime.stopUnattackableStartCalls == 1);

    runtime.stopUnattackableInspectResult = ActionResult::Success;
    runtime.stopUnattackableStartResult = ActionResult::Failed;
    runtime.stopUnattackableStartReason = "stop_unattackable_target_postcondition_failed";
    candidate.actionId = 716;
    ActionExecutionResult const failed = action.ExecuteDetailed(context, candidate);
    assert(failed.result == ActionResult::Failed);
    assert(failed.reason == "stop_unattackable_target_postcondition_failed");
    assert(runtime.stopUnattackableStartCalls == 2);
}


void TestActionQueueIsBoundedPriorityOrderedAndStable()
{
    ActionQueue queue;
    ActionQueue::Entry entry;
    assert(queue.Empty());
    assert(!queue.PopNext(entry));

    assert(queue.Push(10, 10.0f));
    assert(queue.Push(11, 30.0f));
    assert(queue.Push(12, 30.0f));
    assert(queue.Push(13, 20.0f));
    assert(queue.Size() == 4);

    assert(queue.PopNext(entry) && entry.reportIndex == 11);
    assert(queue.PopNext(entry) && entry.reportIndex == 12); // Stable FIFO for equal priority.
    assert(queue.PopNext(entry) && entry.reportIndex == 13);
    assert(queue.PopNext(entry) && entry.reportIndex == 10);
    assert(queue.Empty());

    for (std::size_t i = 0; i < ActionQueue::Capacity; ++i)
        assert(queue.Push(i, static_cast<float>(i)));
    assert(queue.Size() == ActionQueue::Capacity);
    assert(!queue.Push(999, 1000.0f)); // Full queues fail closed; no queued item is evicted.
    assert(!queue.Push(1000, std::numeric_limits<float>::quiet_NaN()));
    assert(queue.Size() == ActionQueue::Capacity);
    queue.Clear();
    assert(queue.Empty());
}

void TestExecuteSelectedDispatchesByPriorityWithStableTies()
{
    Fixture f;
    PartyBotEngine::PartyBotEngine engine;
    DecisionReport report;
    report.snapshotEpoch = f.snapshot.epoch;
    std::vector<std::string> executionOrder;

    auto appendSelected = [&](std::string const& name, float priority) {
        auto action = std::make_shared<TestAction>(name);
        action->executionOrder = &executionOrder;
        assert(engine.RegisterAction(action));
        CandidateEvaluation evaluation;
        evaluation.candidate = Candidate(name, priority, ActionChannel::Utility);
        evaluation.candidate.finalPriority = priority;
        evaluation.status = CandidateStatus::Selected;
        evaluation.threatImpact.completeness = ThreatImpactCompleteness::NoThreat;
        evaluation.threatImpact.snapshotEpoch = f.snapshot.epoch;
        std::size_t const index = report.candidates.size();
        report.candidates.push_back(evaluation);
        report.selectedIndices.push_back(index);
    };

    // Deliberately make report order differ from execution priority.
    appendSelected("low", 10.0f);
    appendSelected("high", 30.0f);
    appendSelected("tie_first", 30.0f);
    appendSelected("tie_second", 30.0f);
    appendSelected("middle", 20.0f);

    engine.ExecuteSelected(f.context, report);

    std::vector<std::string> const expected = {
        "high", "tie_first", "tie_second", "middle", "low"
    };
    assert(executionOrder == expected);
    for (CandidateEvaluation const& evaluation : report.candidates) {
        assert(evaluation.status == CandidateStatus::Executed);
        assert(evaluation.actionResult == ActionResult::Success);
    }
}

void TestExecuteSelectedHonorsPerDispatchLimit()
{
    Fixture f;
    PartyBotEngine::PartyBotEngine engine;
    DecisionReport report;
    report.snapshotEpoch = f.snapshot.epoch;
    std::vector<std::string> executionOrder;

    for (std::size_t i = 0; i < 10; ++i) {
        std::string const name = "bounded_" + std::to_string(i);
        auto action = std::make_shared<TestAction>(name);
        action->executionOrder = &executionOrder;
        assert(engine.RegisterAction(action));
        CandidateEvaluation evaluation;
        evaluation.candidate = Candidate(name, static_cast<float>(i + 1), ActionChannel::Utility);
        evaluation.candidate.finalPriority = static_cast<float>(i + 1);
        evaluation.status = CandidateStatus::Selected;
        evaluation.threatImpact.completeness = ThreatImpactCompleteness::NoThreat;
        evaluation.threatImpact.snapshotEpoch = f.snapshot.epoch;
        report.candidates.push_back(evaluation);
        report.selectedIndices.push_back(i);
    }

    engine.ExecuteSelected(f.context, report);

    assert(executionOrder.size() == 8);
    for (std::size_t i = 0; i < 8; ++i) {
        std::string const expected = "bounded_" + std::to_string(9 - i);
        assert(executionOrder[i] == expected);
        assert(report.candidates[9 - i].status == CandidateStatus::Executed);
    }
    assert(report.candidates[0].status == CandidateStatus::Selected);
    assert(report.candidates[1].status == CandidateStatus::Selected);
}

void TestPendingActionQueueDeduplicatesAndPreservesOriginalExpiry()
{
    PendingActionQueue queue;
    ActionCandidate candidate = Candidate("heal", 10.0f, ActionChannel::GlobalCooldown);
    candidate.strategyName = "routine_heal";
    candidate.spellId = 2050;
    candidate.finalPriority = 10.0f;

    assert(queue.Enqueue(candidate, 1000, 200) == PendingActionEnqueueResult::Queued);
    assert(queue.Size() == 1);

    ActionCandidate refreshed = candidate;
    refreshed.strategyName = "emergency_heal";
    refreshed.finalPriority = 30.0f;
    // Same logical action identity updates its current payload/priority, but
    // does not get a new FIFO position or a later expiry deadline.
    assert(queue.Enqueue(refreshed, 1050, 500) ==
           PendingActionEnqueueResult::UpdatedExisting);
    assert(queue.Size() == 1);

    PendingActionQueue::Entry entry;
    assert(queue.PopNext(1199, entry));
    assert(entry.candidate.strategyName == "emergency_heal");
    assert(entry.candidate.spellId == 2050);
    assert(entry.priority == 30.0f);
    assert(entry.enqueuedAtMs == 1000);
    assert(entry.expiresAtMs == 1200);

    PendingActionQueue expiryQueue;
    assert(expiryQueue.Enqueue(candidate, 1000, 200) == PendingActionEnqueueResult::Queued);
    assert(expiryQueue.Enqueue(refreshed, 1050, 500) ==
           PendingActionEnqueueResult::UpdatedExisting);
    assert(!expiryQueue.PopNext(1200, entry));
    assert(expiryQueue.Empty());
}

void TestPendingActionQueuePriorityFifoExpiryAndClockWrap()
{
    PendingActionQueue queue;
    PendingActionQueue::Entry entry;
    ActionCandidate low = Candidate("low", 10.0f, ActionChannel::Utility);
    ActionCandidate high = Candidate("high", 30.0f, ActionChannel::Utility);
    ActionCandidate tie = Candidate("tie", 30.0f, ActionChannel::Utility);
    low.finalPriority = 10.0f;
    high.finalPriority = 30.0f;
    tie.finalPriority = 30.0f;

    assert(queue.Enqueue(low, 100, 1000) == PendingActionEnqueueResult::Queued);
    assert(queue.Enqueue(high, 100, 1000) == PendingActionEnqueueResult::Queued);
    assert(queue.Enqueue(tie, 100, 1000) == PendingActionEnqueueResult::Queued);
    assert(queue.PopNext(100, entry) && entry.candidate.actionName == "high");
    assert(queue.PopNext(100, entry) && entry.candidate.actionName == "tie");
    assert(queue.PopNext(100, entry) && entry.candidate.actionName == "low");

    assert(queue.Enqueue(low, 1000, 100) == PendingActionEnqueueResult::Queued);
    assert(queue.PruneExpired(1099) == 0);
    assert(queue.PruneExpired(1100) == 1);
    assert(queue.Empty());

    PendingActionQueue wrapped;
    std::uint32_t const start = 0xfffffff0u;
    assert(wrapped.Enqueue(low, start, 32) == PendingActionEnqueueResult::Queued);
    assert(wrapped.PruneExpired(0x0fu) == 0);
    assert(wrapped.PruneExpired(0x10u) == 1);
    assert(wrapped.Empty());
}

void TestPendingActionQueueAgePromotionPreventsPriorityStarvation()
{
    PendingActionQueue queue;
    PendingActionQueue::Entry entry;
    ActionCandidate oldest = Candidate("oldest", 1.0f, ActionChannel::Utility);
    ActionCandidate freshHigh = Candidate("fresh_high", 1000.0f, ActionChannel::Utility);
    ActionCandidate nextHigh = Candidate("next_high", 2000.0f, ActionChannel::Utility);
    oldest.finalPriority = 1.0f;
    freshHigh.finalPriority = 1000.0f;
    nextHigh.finalPriority = 2000.0f;

    assert(queue.Enqueue(oldest, 1000, 10000) == PendingActionEnqueueResult::Queued);
    assert(queue.Enqueue(freshHigh, 3999, 10000) == PendingActionEnqueueResult::Queued);
    // At 2,999 ms the oldest action has not reached the fairness boundary.
    assert(queue.PopNext(3999, entry) && entry.candidate.actionName == "fresh_high");

    assert(queue.Enqueue(nextHigh, 4000, 10000) == PendingActionEnqueueResult::Queued);
    // At exactly 3,000 ms, age promotion outranks a newly arrived higher priority action.
    assert(queue.PopNext(4000, entry) && entry.candidate.actionName == "oldest");
    assert(queue.PopNext(4000, entry) && entry.candidate.actionName == "next_high");

    PendingActionQueue promoted;
    ActionCandidate older = Candidate("older", 1.0f, ActionChannel::Utility);
    ActionCandidate newer = Candidate("newer", 5000.0f, ActionChannel::Utility);
    older.finalPriority = 1.0f;
    newer.finalPriority = 5000.0f;
    assert(promoted.Enqueue(older, 100, 10000) == PendingActionEnqueueResult::Queued);
    assert(promoted.Enqueue(newer, 1000, 10000) == PendingActionEnqueueResult::Queued);
    // When both are promoted, longest wait wins even if its priority is lower.
    assert(promoted.PopNext(3100, entry) && entry.candidate.actionName == "older");

    PendingActionQueue wrapped;
    std::uint32_t const start = 0xfffffff0u;
    assert(wrapped.Enqueue(oldest, start, 10000) == PendingActionEnqueueResult::Queued);
    assert(wrapped.Enqueue(freshHigh, start + 2999u, 10000) ==
           PendingActionEnqueueResult::Queued);
    assert(wrapped.PopNext(start + 2999u, entry) &&
           entry.candidate.actionName == "fresh_high");
    assert(wrapped.Enqueue(nextHigh, start + 3000u, 10000) ==
           PendingActionEnqueueResult::Queued);
    assert(wrapped.PopNext(start + 3000u, entry) &&
           entry.candidate.actionName == "oldest");
}

void BeginContinuationTestEncounter(Fixture& f)
{
    f.snapshot.epoch = 8;
    f.bot.inCombat = true;
    f.snapshot.members.clear();
    f.snapshot.members.push_back(f.bot);
    EncounterTransition const started =
        f.coordinator.ObserveEncounter(f.snapshot, f.context.nowMs, 10000);
    assert(started.kind == EncounterTransitionKind::Started);
    assert(started.encounterId != 0);
    // The Fixture's pre-existing context was constructed before this encounter.
    assert(!f.context.encounter.active);
}

DecisionContext MakeCurrentContinuationTestContext(Fixture& f)
{
    DecisionContext context(f.snapshot, f.bot, f.coordinator, f.context.nowMs);
    assert(context.encounter.active);
    return context;
}

ActionCandidate MakeContinuationParent(ActionId actionId = 77)
{
    ActionCandidate parent = Candidate("parent_spell", 50.0f, ActionChannel::GlobalCooldown);
    parent.actionId = actionId;
    parent.targetGuid = 22;
    parent.spellId = 2050;
    return parent;
}

ActionCandidate MakeContinuationCandidate()
{
    ActionCandidate candidate = Candidate("followup_action", 30.0f, ActionChannel::Utility);
    candidate.finalPriority = 30.0f;
    return candidate;
}

void TestCoreSpellSuccessReleasesAndExecutesBoundedContinuation()
{
    Fixture f;
    BeginContinuationTestEncounter(f);
    PartyBotEngine::PartyBotEngine engine;
    auto child = std::make_shared<TestAction>("followup_action");
    child->pendingLifetimeMs = 2000;
    assert(engine.RegisterAction(child));

    ActionCandidate const parent = MakeContinuationParent();
    ActionCandidate const continuation = MakeContinuationCandidate();
    assert(engine.QueueActionContinuation(MakeCurrentContinuationTestContext(f), parent, continuation, 1500) ==
           ActionContinuationEnqueueResult::Queued);
    assert(engine.GetPendingContinuationCount() == 1);
    assert(engine.GetPendingActionCount() == 0);

    CoreSpellTerminalEvent terminal;
    terminal.actionId = parent.actionId;
    terminal.encounterId = f.coordinator.GetEncounterId();
    terminal.targetGuid = parent.targetGuid;
    terminal.spellId = parent.spellId;
    terminal.occurredAtMs = 1200;
    terminal.status = CoreSpellTerminalStatus::Succeeded;
    engine.NotifyCoreSpellTerminal(terminal);

    assert(engine.GetPendingContinuationCount() == 0);
    assert(engine.GetPendingActionCount() == 1);
    DecisionContext nextTick(f.snapshot, f.bot, f.coordinator, 1201);
    PendingActionDispatchSummary const dispatched = engine.ExecutePendingActions(nextTick);
    assert(dispatched.dequeued == 1 && dispatched.selected == 1 && dispatched.executed == 1);
    assert(child->executeCount == 1);
    assert(engine.GetPendingActionCount() == 0);
}

void TestFailedInterruptedAndMismatchedTerminalsNeverReleaseContinuations()
{
    CoreSpellTerminalStatus const failures[] = {
        CoreSpellTerminalStatus::Failed,
        CoreSpellTerminalStatus::Interrupted
    };
    for (CoreSpellTerminalStatus status : failures)
    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("followup_action");
        child->pendingLifetimeMs = 2000;
        assert(engine.RegisterAction(child));
        ActionCandidate const parent = MakeContinuationParent();
        assert(engine.QueueActionContinuation(
            MakeCurrentContinuationTestContext(f), parent, MakeContinuationCandidate(), 1500) ==
            ActionContinuationEnqueueResult::Queued);
        CoreSpellTerminalEvent terminal;
        terminal.actionId = parent.actionId;
        terminal.encounterId = f.coordinator.GetEncounterId();
        terminal.targetGuid = parent.targetGuid;
        terminal.spellId = parent.spellId;
        terminal.occurredAtMs = 1200;
        terminal.status = status;
        engine.NotifyCoreSpellTerminal(terminal);
        assert(engine.GetPendingContinuationCount() == 0);
        assert(engine.GetPendingActionCount() == 0);
        DecisionContext nextTick(f.snapshot, f.bot, f.coordinator, 1201);
        engine.ExecutePendingActions(nextTick);
        assert(child->executeCount == 0);
    }

    Fixture f;
    BeginContinuationTestEncounter(f);
    PartyBotEngine::PartyBotEngine engine;
    auto child = std::make_shared<TestAction>("followup_action");
    child->pendingLifetimeMs = 2000;
    assert(engine.RegisterAction(child));
    ActionCandidate const parent = MakeContinuationParent();
    assert(engine.QueueActionContinuation(
        MakeCurrentContinuationTestContext(f), parent, MakeContinuationCandidate(), 1500) ==
        ActionContinuationEnqueueResult::Queued);
    CoreSpellTerminalEvent mismatched;
    mismatched.actionId = parent.actionId;
    mismatched.encounterId = f.coordinator.GetEncounterId();
    mismatched.targetGuid = parent.targetGuid + 1;
    mismatched.spellId = parent.spellId;
    mismatched.occurredAtMs = 1200;
    mismatched.status = CoreSpellTerminalStatus::Succeeded;
    engine.NotifyCoreSpellTerminal(mismatched);
    assert(engine.GetPendingContinuationCount() == 0);
    assert(engine.GetPendingActionCount() == 0);
}

void TestContinuationExpiryEncounterIsolationCapacityAndLateTerminalRace()
{
    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("followup_action");
        child->pendingLifetimeMs = 2000;
        assert(engine.RegisterAction(child));
        ActionCandidate const parent = MakeContinuationParent();
        assert(engine.QueueActionContinuation(
            MakeCurrentContinuationTestContext(f), parent, MakeContinuationCandidate(), 100) ==
            ActionContinuationEnqueueResult::Queued);
        CoreSpellTerminalEvent expired;
        expired.actionId = parent.actionId;
        expired.encounterId = f.coordinator.GetEncounterId();
        expired.targetGuid = parent.targetGuid;
        expired.spellId = parent.spellId;
        expired.occurredAtMs = 1100;
        expired.status = CoreSpellTerminalStatus::Succeeded;
        engine.NotifyCoreSpellTerminal(expired);
        assert(engine.GetPendingContinuationCount() == 0);
        assert(engine.GetPendingActionCount() == 0);
    }

    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("followup_action");
        child->pendingLifetimeMs = 2000;
        assert(engine.RegisterAction(child));
        ActionCandidate const parent = MakeContinuationParent();
        assert(engine.QueueActionContinuation(
            MakeCurrentContinuationTestContext(f), parent, MakeContinuationCandidate(), 1000) ==
            ActionContinuationEnqueueResult::Queued);
        CoreSpellTerminalEvent foreign;
        foreign.actionId = parent.actionId;
        foreign.encounterId = f.coordinator.GetEncounterId() + 1;
        foreign.targetGuid = parent.targetGuid;
        foreign.spellId = parent.spellId;
        foreign.occurredAtMs = 1100;
        foreign.status = CoreSpellTerminalStatus::Succeeded;
        engine.NotifyCoreSpellTerminal(foreign);
        assert(engine.GetPendingContinuationCount() == 1);
        assert(engine.GetPendingActionCount() == 0);
        engine.ResetDecisionState();
        assert(engine.GetPendingContinuationCount() == 0);
    }

    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("followup_action");
        child->pendingLifetimeMs = 2000;
        assert(engine.RegisterAction(child));
        assert(engine.QueueActionContinuation(
            MakeCurrentContinuationTestContext(f), MakeContinuationParent(500), MakeContinuationCandidate(), 100) ==
            ActionContinuationEnqueueResult::Queued);
        DecisionContext afterExpiry(f.snapshot, f.bot, f.coordinator, 1100);
        PendingActionDispatchSummary const pruned = engine.ExecutePendingActions(afterExpiry);
        assert(pruned.expiredContinuations == 1);
        assert(engine.GetPendingContinuationCount() == 0);
        assert(engine.GetPendingActionCount() == 0 && child->executeCount == 0);
    }

    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("followup_action");
        child->pendingLifetimeMs = 2000;
        assert(engine.RegisterAction(child));
        ActionCandidate const parent = MakeContinuationParent(199);
        CoreSpellTerminalEvent alreadyFinished;
        alreadyFinished.actionId = parent.actionId;
        alreadyFinished.encounterId = f.coordinator.GetEncounterId();
        alreadyFinished.targetGuid = parent.targetGuid;
        alreadyFinished.spellId = parent.spellId;
        alreadyFinished.occurredAtMs = 1100;
        alreadyFinished.status = CoreSpellTerminalStatus::Succeeded;
        engine.NotifyCoreSpellTerminal(alreadyFinished);
        DecisionContext tooLate(f.snapshot, f.bot, f.coordinator, 2200);
        assert(engine.QueueActionContinuation(
            tooLate, parent, MakeContinuationCandidate(), 1000) ==
            ActionContinuationEnqueueResult::Expired);
        assert(engine.GetPendingContinuationCount() == 0);
        assert(engine.GetPendingActionCount() == 0);
    }

    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("followup_action");
        child->pendingLifetimeMs = 5000;
        assert(engine.RegisterAction(child));
        ActionCandidate const continuation = MakeContinuationCandidate();
        for (ActionId id = 1; id <= ActionContinuationQueue::Capacity; ++id) {
            ActionCandidate parent = MakeContinuationParent(id);
            assert(engine.QueueActionContinuation(
                MakeCurrentContinuationTestContext(f), parent, continuation, 4000) ==
                ActionContinuationEnqueueResult::Queued);
        }
        assert(engine.GetPendingContinuationCount() == ActionContinuationQueue::Capacity);
        assert(engine.QueueActionContinuation(
            MakeCurrentContinuationTestContext(f), MakeContinuationParent(33), continuation, 4000) ==
            ActionContinuationEnqueueResult::Full);
        assert(engine.QueueActionContinuation(
            MakeCurrentContinuationTestContext(f), MakeContinuationParent(1), continuation, 4000) ==
            ActionContinuationEnqueueResult::DuplicateParent);
    }

    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("followup_action");
        child->pendingLifetimeMs = 2000;
        assert(engine.RegisterAction(child));
        ActionCandidate const parent = MakeContinuationParent(99);
        CoreSpellTerminalEvent alreadyFinished;
        alreadyFinished.actionId = parent.actionId;
        alreadyFinished.encounterId = f.coordinator.GetEncounterId();
        alreadyFinished.targetGuid = parent.targetGuid;
        alreadyFinished.spellId = parent.spellId;
        alreadyFinished.occurredAtMs = 1100;
        alreadyFinished.status = CoreSpellTerminalStatus::Succeeded;
        engine.NotifyCoreSpellTerminal(alreadyFinished);
        DecisionContext afterTerminal(f.snapshot, f.bot, f.coordinator, 1200);
        assert(engine.QueueActionContinuation(
            afterTerminal, parent, MakeContinuationCandidate(), 1000) ==
            ActionContinuationEnqueueResult::ReleasedImmediately);
        assert(engine.GetPendingContinuationCount() == 0);
        assert(engine.GetPendingActionCount() == 1);

        PartySnapshot foreignSnapshot = f.snapshot;
        PartyMemberSnapshot foreignBot = f.bot;
        foreignSnapshot.groupId += 1;
        foreignSnapshot.mapId += 1;
        foreignSnapshot.instanceId += 1;
        foreignBot.mapId = foreignSnapshot.mapId;
        foreignBot.instanceId = foreignSnapshot.instanceId;
        DecisionContext foreignContext(foreignSnapshot, foreignBot, f.coordinator, 1201);
        PendingActionDispatchSummary const stale =
            engine.ExecutePendingActions(foreignContext);
        assert(stale.staleContext == 1 && stale.executed == 0);
        assert(child->executeCount == 0 && engine.GetPendingActionCount() == 0);
    }
}

ActionTerminalPrerequisite MakePrerequisite(
    ActionId actionId, std::uint64_t encounterId, Guid targetGuid,
    std::uint32_t spellId, CoreSpellTerminalStatus status)
{
    ActionTerminalPrerequisite prerequisite;
    prerequisite.actionId = actionId;
    prerequisite.encounterId = encounterId;
    prerequisite.targetGuid = targetGuid;
    prerequisite.spellId = spellId;
    prerequisite.requiredStatus = status;
    return prerequisite;
}

ActionDependencyRequest MakeDependencyRequest(
    std::uint32_t lifetimeMs, ActionTerminalPrerequisite const& prerequisite)
{
    ActionDependencyRequest request;
    request.lifetimeMs = lifetimeMs;
    request.prerequisites.push_back(prerequisite);
    return request;
}

void TestRejectedContinuationIsTombstonedUntilQueueReset()
{
    ActionContinuationQueue queue;
    PendingActionQueue::Context scope;
    scope.groupId = 5;
    scope.mapId = 33;
    scope.instanceId = 101;
    scope.botGuid = 11;
    scope.encounterId = 77;
    scope.encounterActive = true;
    scope.scoped = true;

    ActionTerminalPrerequisite const parent = MakePrerequisite(
        2101, 77, 22, 2050, CoreSpellTerminalStatus::Succeeded);
    ActionDependencyRequest request = MakeDependencyRequest(1000, parent);
    ActionCandidate candidate = Candidate(
        "rejected_parent_child", 20.0f, ActionChannel::Utility);
    candidate.finalPriority = 20.0f;

    assert(queue.Enqueue(request, candidate, 1000, scope, 1000) ==
           ActionContinuationEnqueueResult::Queued);
    CoreSpellTerminalEvent failed;
    failed.actionId = parent.actionId;
    failed.encounterId = parent.encounterId;
    failed.targetGuid = parent.targetGuid;
    failed.spellId = parent.spellId;
    failed.occurredAtMs = 1100;
    failed.status = CoreSpellTerminalStatus::Failed;
    queue.ObserveTerminal(failed);

    std::vector<ActionContinuationQueue::Entry> ready;
    queue.CollectReady(ready);
    assert(ready.empty() && queue.Empty());
    assert(queue.Enqueue(request, candidate, 1200, scope, 1200) ==
           ActionContinuationEnqueueResult::DuplicateParent);

    // A reset starts a new lifecycle and clears the settled-key history.
    queue.Clear();
    assert(queue.Enqueue(request, candidate, 1200, scope, 1200) ==
           ActionContinuationEnqueueResult::Queued);
}

void TestCoreTerminalCannotSatisfyActionResultPrerequisite()
{
    ActionContinuationQueue queue;
    PendingActionQueue::Context scope;
    scope.groupId = 5;
    scope.mapId = 33;
    scope.instanceId = 101;
    scope.botGuid = 11;
    scope.encounterId = 77;
    scope.encounterActive = true;
    scope.scoped = true;

    ActionDependencyRequest request;
    request.lifetimeMs = 1000;
    ActionDependencyPrerequisite prerequisite;
    prerequisite.source = ActionDependencyEventSource::ActionResult;
    prerequisite.actionId = 2001;
    prerequisite.encounterId = 77;
    prerequisite.targetGuid = 22;
    prerequisite.spellId = 2050;
    prerequisite.expectedActionName = "action_result_parent";
    prerequisite.requiredActionResult = ActionResult::Success;
    prerequisite.requiredAttempted = true;
    request.prerequisites.push_back(prerequisite);

    ActionCandidate candidate = Candidate(
        "action_result_child", 20.0f, ActionChannel::Utility);
    candidate.finalPriority = 20.0f;
    assert(queue.Enqueue(request, candidate, 1000, scope, 1000) ==
           ActionContinuationEnqueueResult::Queued);

    CoreSpellTerminalEvent terminal;
    terminal.actionId = 2001;
    terminal.encounterId = 77;
    terminal.targetGuid = 22;
    terminal.spellId = 2050;
    terminal.occurredAtMs = 1100;
    terminal.status = CoreSpellTerminalStatus::Succeeded;
    queue.ObserveTerminal(terminal);

    std::vector<ActionContinuationQueue::Entry> ready;
    queue.CollectReady(ready);
    assert(ready.empty());
    assert(queue.Size() == 1);

    ActionResultEvent result;
    result.actionId = 2001;
    result.encounterId = 77;
    result.candidate = Candidate(
        "action_result_parent", 20.0f, ActionChannel::GlobalCooldown);
    result.candidate.spellId = 2050;
    result.candidate.actionId = 2001;
    result.result = ActionResult::Success;
    result.attempted = true;
    result.occurredAtMs = 1200;
    queue.ObserveActionResult(result);
    queue.CollectReady(ready);
    assert(ready.size() == 1);
    assert(queue.Empty());
}

void TestActionResultAndCoreSpellPrerequisitesAreDistinctAndAnded()
{
    Fixture f;
    BeginContinuationTestEncounter(f);
    DecisionContext activeContext = MakeCurrentContinuationTestContext(f);
    PartyBotEngine::PartyBotEngine engine;
    auto child = std::make_shared<TestAction>("mixed_result_and_spell_child");
    child->pendingLifetimeMs = 2000;
    assert(engine.RegisterAction(child));

    ActionContinuationEnqueueResult enqueueResult = ActionContinuationEnqueueResult::Invalid;
    auto parent = std::make_shared<DependencyRegisteringTestAction>(
        "mixed_result_and_spell_parent", "mixed_result_and_spell_child", enqueueResult);
    assert(engine.RegisterAction(parent));

    auto trigger = std::make_shared<TestTrigger>("mixed_result_and_spell_trigger");
    ActionCandidate parentCandidate = Candidate(
        "mixed_result_and_spell_parent", 50.0f, ActionChannel::GlobalCooldown);
    parentCandidate.spellId = 2050;
    trigger->generated.push_back(parentCandidate);
    auto strategy = std::make_shared<Strategy>("mixed_result_and_spell_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport report = engine.Evaluate(activeContext);
    assert(report.selectedIndices.size() == 1);
    engine.ExecuteSelected(activeContext, report);
    ActionId const parentActionId =
        report.candidates[report.selectedIndices[0]].actionId;
    assert(parentActionId != 0);
    assert(enqueueResult == ActionContinuationEnqueueResult::Queued);

    // The ActionResult event is generated synchronously after Execute returns.
    // It must satisfy only the typed ActionResult prerequisite, not the Core
    // Spell::finish prerequisite, even though both share one action ID.
    assert(engine.GetPendingContinuationCount() == 1);
    assert(engine.GetPendingActionCount() == 0);

    CoreSpellTerminalEvent terminal;
    terminal.actionId = parentActionId;
    terminal.encounterId = f.coordinator.GetEncounterId();
    terminal.targetGuid = parentCandidate.targetGuid;
    terminal.spellId = parentCandidate.spellId;
    terminal.occurredAtMs = 1100;
    terminal.status = CoreSpellTerminalStatus::Succeeded;
    engine.NotifyCoreSpellTerminal(terminal);

    assert(engine.GetPendingContinuationCount() == 0);
    assert(engine.GetPendingActionCount() == 1);
    DecisionContext nextTick(f.snapshot, f.bot, f.coordinator, 1101);
    PendingActionDispatchSummary const dispatch = engine.ExecutePendingActions(nextTick);
    assert(dispatch.selected == 1 && dispatch.executed == 1);
    assert(child->executeCount == 1);
}

void TestLateActionResultDependencyRegistrationUsesRecentEventHistory()
{
    Fixture f;
    BeginContinuationTestEncounter(f);
    DecisionContext activeContext = MakeCurrentContinuationTestContext(f);
    PartyBotEngine::PartyBotEngine engine;
    auto parent = std::make_shared<TestAction>("late_action_result_parent");
    auto child = std::make_shared<TestAction>("late_action_result_child");
    child->pendingLifetimeMs = 2000;
    assert(engine.RegisterAction(parent) && engine.RegisterAction(child));

    auto trigger = std::make_shared<TestTrigger>("late_action_result_trigger");
    ActionCandidate parentCandidate = Candidate(
        "late_action_result_parent", 50.0f, ActionChannel::GlobalCooldown);
    parentCandidate.spellId = 2050;
    trigger->generated.push_back(parentCandidate);
    auto strategy = std::make_shared<Strategy>("late_action_result_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport report = engine.Evaluate(activeContext);
    assert(report.selectedIndices.size() == 1);
    engine.ExecuteSelected(activeContext, report);
    ActionId const parentActionId = report.candidates[report.selectedIndices[0]].actionId;
    assert(parentActionId != 0);

    CoreSpellTerminalEvent terminal;
    terminal.actionId = parentActionId;
    terminal.encounterId = f.coordinator.GetEncounterId();
    terminal.targetGuid = parentCandidate.targetGuid;
    terminal.spellId = parentCandidate.spellId;
    terminal.occurredAtMs = 1050;
    terminal.status = CoreSpellTerminalStatus::Succeeded;
    engine.NotifyCoreSpellTerminal(terminal);

    ActionDependencyRequest request;
    request.lifetimeMs = 1200;
    ActionDependencyPrerequisite actionResult;
    actionResult.source = ActionDependencyEventSource::ActionResult;
    actionResult.actionId = parentActionId;
    actionResult.encounterId = f.coordinator.GetEncounterId();
    actionResult.targetGuid = parentCandidate.targetGuid;
    actionResult.spellId = parentCandidate.spellId;
    actionResult.expectedActionName = parentCandidate.actionName;
    actionResult.requiredActionResult = ActionResult::Success;
    actionResult.requiredAttempted = true;
    request.prerequisites.push_back(actionResult);

    ActionDependencyPrerequisite spellTerminal;
    spellTerminal.source = ActionDependencyEventSource::CoreSpellTerminal;
    spellTerminal.actionId = parentActionId;
    spellTerminal.encounterId = f.coordinator.GetEncounterId();
    spellTerminal.targetGuid = parentCandidate.targetGuid;
    spellTerminal.spellId = parentCandidate.spellId;
    spellTerminal.requiredStatus = CoreSpellTerminalStatus::Succeeded;
    request.prerequisites.push_back(spellTerminal);

    ActionCandidate childCandidate = Candidate(
        "late_action_result_child", 25.0f, ActionChannel::Utility);
    childCandidate.finalPriority = 25.0f;
    DecisionContext lateContext(f.snapshot, f.bot, f.coordinator, 1100);
    assert(engine.QueueActionDependency(lateContext, request, childCandidate) ==
           ActionContinuationEnqueueResult::ReleasedImmediately);
    assert(engine.GetPendingContinuationCount() == 0);
    assert(engine.GetPendingActionCount() == 1);

    DecisionContext nextTick(f.snapshot, f.bot, f.coordinator, 1101);
    PendingActionDispatchSummary const dispatch = engine.ExecutePendingActions(nextTick);
    assert(dispatch.selected == 1 && dispatch.executed == 1);
    assert(child->executeCount == 1);
}

void TestPointMovementTerminalDependencyUsesCorrelationStatusAndHistory()
{
    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("movement_followup");
        child->pendingLifetimeMs = 2000;
        assert(engine.RegisterAction(child));
        auto listener = std::make_shared<CapturePointMovementTerminalListener>();
        assert(engine.AddPointMovementTerminalListener(listener));

        PointMovementTerminalEvent reached;
        reached.actionId = 8801;
        reached.encounterId = f.coordinator.GetEncounterId();
        reached.moverGuid = f.bot.guid;
        reached.pointId = 17;
        reached.status = PointMovementTerminalStatus::Reached;
        reached.occurredAtMs = 1100;
        reached.finalDistance = 0.25f;
        engine.NotifyPointMovementTerminal(reached);
        assert(listener->events.size() == 1);
        assert(listener->events[0].actionId == reached.actionId);
        assert(listener->events[0].status == PointMovementTerminalStatus::Reached);

        ActionDependencyRequest request;
        request.lifetimeMs = 1200;
        ActionDependencyPrerequisite prerequisite;
        prerequisite.source = ActionDependencyEventSource::PointMovementTerminal;
        prerequisite.actionId = reached.actionId;
        prerequisite.encounterId = reached.encounterId;
        prerequisite.targetGuid = reached.moverGuid;
        prerequisite.pointId = reached.pointId;
        prerequisite.requiredMovementStatus = PointMovementTerminalStatus::Reached;
        request.prerequisites.push_back(prerequisite);
        ActionCandidate continuation = Candidate(
            "movement_followup", 25.0f, ActionChannel::Utility);
        continuation.finalPriority = 25.0f;

        DecisionContext lateContext(
            f.snapshot, f.bot, f.coordinator, reached.occurredAtMs + 1);
        assert(engine.QueueActionDependency(lateContext, request, continuation) ==
               ActionContinuationEnqueueResult::ReleasedImmediately);
        assert(engine.GetPendingContinuationCount() == 0);
        assert(engine.GetPendingActionCount() == 1);

        DecisionContext nextTick(
            f.snapshot, f.bot, f.coordinator, reached.occurredAtMs + 2);
        PendingActionDispatchSummary const dispatched =
            engine.ExecutePendingActions(nextTick);
        assert(dispatched.selected == 1 && dispatched.executed == 1);
        assert(child->executeCount == 1);
    }

    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("movement_interrupted_followup");
        child->pendingLifetimeMs = 2000;
        assert(engine.RegisterAction(child));

        ActionDependencyRequest request;
        request.lifetimeMs = 1200;
        ActionDependencyPrerequisite prerequisite;
        prerequisite.source = ActionDependencyEventSource::PointMovementTerminal;
        prerequisite.actionId = 8802;
        prerequisite.encounterId = f.coordinator.GetEncounterId();
        prerequisite.targetGuid = f.bot.guid;
        prerequisite.pointId = 18;
        prerequisite.requiredMovementStatus = PointMovementTerminalStatus::Reached;
        request.prerequisites.push_back(prerequisite);
        ActionCandidate continuation = Candidate(
            "movement_interrupted_followup", 25.0f, ActionChannel::Utility);
        continuation.finalPriority = 25.0f;
        assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), request, continuation) ==
               ActionContinuationEnqueueResult::Queued);

        PointMovementTerminalEvent interrupted;
        interrupted.actionId = prerequisite.actionId;
        interrupted.encounterId = prerequisite.encounterId;
        interrupted.moverGuid = prerequisite.targetGuid;
        interrupted.pointId = prerequisite.pointId;
        interrupted.status = PointMovementTerminalStatus::Interrupted;
        interrupted.occurredAtMs = 1100;
        interrupted.finalDistance = 4.0f;
        engine.NotifyPointMovementTerminal(interrupted);
        assert(engine.GetPendingContinuationCount() == 0);
        assert(engine.GetPendingActionCount() == 0);
        DecisionContext nextTick(f.snapshot, f.bot, f.coordinator, 1101);
        engine.ExecutePendingActions(nextTick);
        assert(child->executeCount == 0);
    }

    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("movement_failed_arrival_followup");
        child->pendingLifetimeMs = 2000;
        assert(engine.RegisterAction(child));

        ActionDependencyRequest request;
        request.lifetimeMs = 1200;
        ActionDependencyPrerequisite prerequisite;
        prerequisite.source = ActionDependencyEventSource::PointMovementTerminal;
        prerequisite.actionId = 8803;
        prerequisite.encounterId = f.coordinator.GetEncounterId();
        prerequisite.targetGuid = f.bot.guid;
        prerequisite.pointId = 19;
        prerequisite.requiredMovementStatus = PointMovementTerminalStatus::Reached;
        request.prerequisites.push_back(prerequisite);
        ActionCandidate continuation = Candidate(
            "movement_failed_arrival_followup", 25.0f, ActionChannel::Utility);
        continuation.finalPriority = 25.0f;
        assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), request, continuation) ==
               ActionContinuationEnqueueResult::Queued);

        PointMovementTerminalEvent failedArrival;
        failedArrival.actionId = prerequisite.actionId;
        failedArrival.encounterId = prerequisite.encounterId;
        failedArrival.moverGuid = prerequisite.targetGuid;
        failedArrival.pointId = prerequisite.pointId;
        failedArrival.status = PointMovementTerminalStatus::Failed;
        failedArrival.occurredAtMs = 1100;
        failedArrival.finalDistance = 3.0f;
        engine.NotifyPointMovementTerminal(failedArrival);
        assert(engine.GetPendingContinuationCount() == 0);
        assert(engine.GetPendingActionCount() == 0);
        DecisionContext nextTick(f.snapshot, f.bot, f.coordinator, 1101);
        engine.ExecutePendingActions(nextTick);
        assert(child->executeCount == 0);
    }
}
void TestItemUseTerminalDependencyUsesCorrelationStatusAndHistory()
{
    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("item_use_success_followup");
        child->pendingLifetimeMs = 2000;
        assert(engine.RegisterAction(child));

        ItemUseTerminalEvent terminal;
        terminal.actionId = 8804;
        terminal.encounterId = f.coordinator.GetEncounterId();
        terminal.itemUseId = ItemUseId(9001);
        terminal.actorGuid = f.bot.guid;
        terminal.status = ItemUseAggregateStatus::AllSucceeded;
        terminal.occurredAtMs = 1100;
        engine.NotifyItemUseTerminal(terminal);

        ActionDependencyRequest request;
        request.lifetimeMs = 1200;
        ActionDependencyPrerequisite prerequisite;
        prerequisite.source = ActionDependencyEventSource::ItemUseTerminal;
        prerequisite.actionId = terminal.actionId;
        prerequisite.encounterId = terminal.encounterId;
        prerequisite.itemUseId = terminal.itemUseId;
        prerequisite.requiredItemUseStatus = ItemUseAggregateStatus::AllSucceeded;
        request.prerequisites.push_back(prerequisite);

        ActionCandidate continuation = Candidate(
            "item_use_success_followup", 25.0f, ActionChannel::Utility);
        continuation.finalPriority = 25.0f;
        DecisionContext lateContext(
            f.snapshot, f.bot, f.coordinator, terminal.occurredAtMs + 1);
        assert(engine.QueueActionDependency(lateContext, request, continuation) ==
               ActionContinuationEnqueueResult::ReleasedImmediately);
        assert(engine.GetPendingContinuationCount() == 0);
        assert(engine.GetPendingActionCount() == 1);

        DecisionContext nextTick(
            f.snapshot, f.bot, f.coordinator, terminal.occurredAtMs + 2);
        PendingActionDispatchSummary const dispatched =
            engine.ExecutePendingActions(nextTick);
        assert(dispatched.selected == 1 && dispatched.executed == 1);
        assert(child->executeCount == 1);
    }

    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("item_use_failure_followup");
        child->pendingLifetimeMs = 2000;
        assert(engine.RegisterAction(child));

        ActionDependencyRequest request;
        request.lifetimeMs = 1200;
        ActionDependencyPrerequisite prerequisite;
        prerequisite.source = ActionDependencyEventSource::ItemUseTerminal;
        prerequisite.actionId = 8805;
        prerequisite.encounterId = f.coordinator.GetEncounterId();
        prerequisite.itemUseId = ItemUseId(9002);
        prerequisite.requiredItemUseStatus = ItemUseAggregateStatus::AllSucceeded;
        request.prerequisites.push_back(prerequisite);
        ActionCandidate continuation = Candidate(
            "item_use_failure_followup", 25.0f, ActionChannel::Utility);
        continuation.finalPriority = 25.0f;
        assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), request, continuation) ==
               ActionContinuationEnqueueResult::Queued);
        assert(engine.GetPendingContinuationCount() == 1);

        // Same action/encounter but another itemUseId must not satisfy this
        // continuation. A matching root with a failed aggregate must reject it.
        ItemUseTerminalEvent unrelated;
        unrelated.actionId = prerequisite.actionId;
        unrelated.encounterId = prerequisite.encounterId;
        unrelated.itemUseId = ItemUseId(9003);
        unrelated.status = ItemUseAggregateStatus::AllSucceeded;
        unrelated.occurredAtMs = 1100;
        engine.NotifyItemUseTerminal(unrelated);
        assert(engine.GetPendingContinuationCount() == 1);
        assert(engine.GetPendingActionCount() == 0);

        ItemUseTerminalEvent failed;
        failed.actionId = prerequisite.actionId;
        failed.encounterId = prerequisite.encounterId;
        failed.itemUseId = prerequisite.itemUseId;
        failed.status = ItemUseAggregateStatus::AllFailed;
        failed.occurredAtMs = 1101;
        engine.NotifyItemUseTerminal(failed);
        assert(engine.GetPendingContinuationCount() == 0);
        assert(engine.GetPendingActionCount() == 0);

        DecisionContext nextTick(f.snapshot, f.bot, f.coordinator, 1102);
        engine.ExecutePendingActions(nextTick);
        assert(child->executeCount == 0);
    }

    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("item_use_queued_success_followup");
        child->pendingLifetimeMs = 2000;
        assert(engine.RegisterAction(child));

        ActionDependencyRequest request;
        request.lifetimeMs = 1200;
        ActionDependencyPrerequisite prerequisite;
        prerequisite.source = ActionDependencyEventSource::ItemUseTerminal;
        prerequisite.actionId = 8806;
        prerequisite.encounterId = f.coordinator.GetEncounterId();
        prerequisite.itemUseId = ItemUseId(9004);
        prerequisite.requiredItemUseStatus = ItemUseAggregateStatus::AllSucceeded;
        request.prerequisites.push_back(prerequisite);
        ActionCandidate continuation = Candidate(
            "item_use_queued_success_followup", 25.0f, ActionChannel::Utility);
        continuation.finalPriority = 25.0f;

        assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), request, continuation) ==
               ActionContinuationEnqueueResult::Queued);
        assert(engine.GetPendingContinuationCount() == 1);
        assert(engine.GetPendingActionCount() == 0);

        ItemUseTerminalEvent terminal;
        terminal.actionId = prerequisite.actionId;
        terminal.encounterId = prerequisite.encounterId;
        terminal.itemUseId = prerequisite.itemUseId;
        terminal.status = ItemUseAggregateStatus::AllSucceeded;
        terminal.occurredAtMs = 1100;
        engine.NotifyItemUseTerminal(terminal);
        assert(engine.GetPendingContinuationCount() == 0);
        assert(engine.GetPendingActionCount() == 1);

        DecisionContext nextTick(f.snapshot, f.bot, f.coordinator, 1101);
        PendingActionDispatchSummary const dispatched =
            engine.ExecutePendingActions(nextTick);
        assert(dispatched.selected == 1 && dispatched.executed == 1);
        assert(child->executeCount == 1);
    }
}

void TestFailedActionResultRejectsMixedDependency()
{
    Fixture f;
    BeginContinuationTestEncounter(f);
    DecisionContext activeContext = MakeCurrentContinuationTestContext(f);
    PartyBotEngine::PartyBotEngine engine;
    auto child = std::make_shared<TestAction>("failed_action_result_child");
    child->pendingLifetimeMs = 2000;
    assert(engine.RegisterAction(child));

    ActionContinuationEnqueueResult enqueueResult = ActionContinuationEnqueueResult::Invalid;
    auto parent = std::make_shared<DependencyRegisteringTestAction>(
        "failed_action_result_parent", "failed_action_result_child",
        enqueueResult, ActionResult::Failed);
    assert(engine.RegisterAction(parent));

    auto trigger = std::make_shared<TestTrigger>("failed_action_result_trigger");
    ActionCandidate parentCandidate = Candidate(
        "failed_action_result_parent", 50.0f, ActionChannel::GlobalCooldown);
    parentCandidate.spellId = 2050;
    trigger->generated.push_back(parentCandidate);
    auto strategy = std::make_shared<Strategy>("failed_action_result_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport report = engine.Evaluate(activeContext);
    assert(report.selectedIndices.size() == 1);
    engine.ExecuteSelected(activeContext, report);
    assert(enqueueResult == ActionContinuationEnqueueResult::Queued);
    assert(report.candidates[report.selectedIndices[0]].actionResult == ActionResult::Failed);
    // A failed synchronous adapter result rejects the ActionResult branch;
    // a later successful Core Spell terminal cannot resurrect this dependency.
    assert(engine.GetPendingContinuationCount() == 0);
    assert(engine.GetPendingActionCount() == 0);

    CoreSpellTerminalEvent terminal;
    terminal.actionId = report.candidates[report.selectedIndices[0]].actionId;
    terminal.encounterId = f.coordinator.GetEncounterId();
    terminal.targetGuid = parentCandidate.targetGuid;
    terminal.spellId = parentCandidate.spellId;
    terminal.occurredAtMs = 1100;
    terminal.status = CoreSpellTerminalStatus::Succeeded;
    engine.NotifyCoreSpellTerminal(terminal);
    assert(engine.GetPendingContinuationCount() == 0);
    assert(engine.GetPendingActionCount() == 0);
    assert(child->executeCount == 0);
}

void TestActionDependenciesRequireAllAndPrerequisites()
{
    Fixture f;
    BeginContinuationTestEncounter(f);
    PartyBotEngine::PartyBotEngine engine;
    auto child = std::make_shared<TestAction>("followup_and");
    child->pendingLifetimeMs = 2000;
    assert(engine.RegisterAction(child));

    std::uint64_t const encounterId = f.coordinator.GetEncounterId();
    ActionCandidate candidate = Candidate("followup_and", 30.0f, ActionChannel::Utility);
    candidate.finalPriority = 30.0f;
    ActionDependencyRequest request;
    request.lifetimeMs = 1500;
    request.prerequisites.push_back(MakePrerequisite(
        1001, encounterId, 22, 2050, CoreSpellTerminalStatus::Succeeded));
    request.prerequisites.push_back(MakePrerequisite(
        1002, encounterId, 23, 2061, CoreSpellTerminalStatus::Succeeded));

    assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), request, candidate) ==
           ActionContinuationEnqueueResult::Queued);
    assert(engine.GetPendingContinuationCount() == 1);

    CoreSpellTerminalEvent first;
    first.actionId = 1001;
    first.encounterId = encounterId;
    first.targetGuid = 22;
    first.spellId = 2050;
    first.occurredAtMs = 1100;
    first.status = CoreSpellTerminalStatus::Succeeded;
    engine.NotifyCoreSpellTerminal(first);
    assert(engine.GetPendingContinuationCount() == 1);
    assert(engine.GetPendingActionCount() == 0);

    CoreSpellTerminalEvent second;
    second.actionId = 1002;
    second.encounterId = encounterId;
    second.targetGuid = 23;
    second.spellId = 2061;
    second.occurredAtMs = 1200;
    second.status = CoreSpellTerminalStatus::Succeeded;
    engine.NotifyCoreSpellTerminal(second);
    assert(engine.GetPendingContinuationCount() == 0);
    assert(engine.GetPendingActionCount() == 1);

    DecisionContext nextTick(f.snapshot, f.bot, f.coordinator, 1201);
    PendingActionDispatchSummary const dispatch = engine.ExecutePendingActions(nextTick);
    assert(dispatch.selected == 1 && dispatch.executed == 1);
    assert(child->executeCount == 1);

    // The same completed parent set must not release a second child when a
    // caller retries after the original continuation has already dispatched.
    DecisionContext retryContext(f.snapshot, f.bot, f.coordinator, 1300);
    assert(engine.QueueActionDependency(retryContext, request, candidate) ==
           ActionContinuationEnqueueResult::DuplicateParent);
    ActionDependencyRequest reorderedRequest = request;
    std::reverse(reorderedRequest.prerequisites.begin(),
                 reorderedRequest.prerequisites.end());
    assert(engine.QueueActionDependency(retryContext, reorderedRequest, candidate) ==
           ActionContinuationEnqueueResult::DuplicateParent);
    assert(engine.GetPendingActionCount() == 0);
}

void TestLateDependencyRegistrationUsesLatestTerminalAndWrapSafeTime()
{
    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("late_multi_prerequisite");
        child->pendingLifetimeMs = 2000;
        assert(engine.RegisterAction(child));

        std::uint64_t const encounterId = f.coordinator.GetEncounterId();
        ActionDependencyRequest request;
        request.lifetimeMs = 300;
        request.prerequisites.push_back(MakePrerequisite(
            1601, encounterId, 22, 2050, CoreSpellTerminalStatus::Succeeded));
        request.prerequisites.push_back(MakePrerequisite(
            1602, encounterId, 23, 2061, CoreSpellTerminalStatus::Succeeded));
        ActionCandidate candidate = Candidate(
            "late_multi_prerequisite", 30.0f, ActionChannel::Utility);
        candidate.finalPriority = 30.0f;

        // Completion notifications may arrive out of prerequisite order.
        CoreSpellTerminalEvent later;
        later.actionId = 1602;
        later.encounterId = encounterId;
        later.targetGuid = 23;
        later.spellId = 2061;
        later.occurredAtMs = 1500;
        later.status = CoreSpellTerminalStatus::Succeeded;
        engine.NotifyCoreSpellTerminal(later);

        CoreSpellTerminalEvent earlier;
        earlier.actionId = 1601;
        earlier.encounterId = encounterId;
        earlier.targetGuid = 22;
        earlier.spellId = 2050;
        earlier.occurredAtMs = 1100;
        earlier.status = CoreSpellTerminalStatus::Succeeded;
        engine.NotifyCoreSpellTerminal(earlier);

        DecisionContext lateContext(f.snapshot, f.bot, f.coordinator, 1700);
        assert(engine.QueueActionDependency(lateContext, request, candidate) ==
               ActionContinuationEnqueueResult::ReleasedImmediately);
        assert(engine.GetPendingContinuationCount() == 0);
        assert(engine.GetPendingActionCount() == 1);

        // The lifetime is anchored to the latest parent terminal (1500), not
        // to this late registration (1700) or the earlier terminal (1100).
        DecisionContext expiryContext(f.snapshot, f.bot, f.coordinator, 1800);
        PendingActionDispatchSummary const expired =
            engine.ExecutePendingActions(expiryContext);
        assert(expired.expired == 1 && expired.executed == 0);
        assert(engine.GetPendingActionCount() == 0);
        assert(child->executeCount == 0);
    }

    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto child = std::make_shared<TestAction>("wrap_safe_dependency");
        child->pendingLifetimeMs = 1000;
        assert(engine.RegisterAction(child));

        std::uint64_t const encounterId = f.coordinator.GetEncounterId();
        ActionDependencyRequest request;
        request.lifetimeMs = 40;
        request.prerequisites.push_back(MakePrerequisite(
            1701, encounterId, 22, 2050, CoreSpellTerminalStatus::Succeeded));
        request.prerequisites.push_back(MakePrerequisite(
            1702, encounterId, 23, 2061, CoreSpellTerminalStatus::Succeeded));
        ActionCandidate candidate = Candidate(
            "wrap_safe_dependency", 30.0f, ActionChannel::Utility);
        candidate.finalPriority = 30.0f;

        CoreSpellTerminalEvent beforeWrap;
        beforeWrap.actionId = 1701;
        beforeWrap.encounterId = encounterId;
        beforeWrap.targetGuid = 22;
        beforeWrap.spellId = 2050;
        beforeWrap.occurredAtMs = 0xfffffff0u;
        beforeWrap.status = CoreSpellTerminalStatus::Succeeded;
        engine.NotifyCoreSpellTerminal(beforeWrap);

        CoreSpellTerminalEvent afterWrap;
        afterWrap.actionId = 1702;
        afterWrap.encounterId = encounterId;
        afterWrap.targetGuid = 23;
        afterWrap.spellId = 2061;
        afterWrap.occurredAtMs = 10u;
        afterWrap.status = CoreSpellTerminalStatus::Succeeded;
        engine.NotifyCoreSpellTerminal(afterWrap);

        DecisionContext afterWrapContext(f.snapshot, f.bot, f.coordinator, 40u);
        assert(engine.QueueActionDependency(afterWrapContext, request, candidate) ==
               ActionContinuationEnqueueResult::ReleasedImmediately);
        assert(engine.GetPendingActionCount() == 1);

        DecisionContext wrappedExpiry(f.snapshot, f.bot, f.coordinator, 50u);
        PendingActionDispatchSummary const expired =
            engine.ExecutePendingActions(wrappedExpiry);
        assert(expired.expired == 1 && expired.executed == 0);
        assert(engine.GetPendingActionCount() == 0);
        assert(child->executeCount == 0);
    }
}

void TestLateDependencyRegistrationRejectsKnownFailedParent()
{
    Fixture f;
    BeginContinuationTestEncounter(f);
    PartyBotEngine::PartyBotEngine engine;
    auto child = std::make_shared<TestAction>("late_failed_parent_child");
    child->pendingLifetimeMs = 2000;
    assert(engine.RegisterAction(child));

    std::uint64_t const encounterId = f.coordinator.GetEncounterId();
    ActionDependencyRequest request;
    request.lifetimeMs = 1000;
    request.prerequisites.push_back(MakePrerequisite(
        1801, encounterId, 22, 2050, CoreSpellTerminalStatus::Succeeded));
    request.prerequisites.push_back(MakePrerequisite(
        1802, encounterId, 23, 2061, CoreSpellTerminalStatus::Succeeded));
    ActionCandidate candidate = Candidate(
        "late_failed_parent_child", 30.0f, ActionChannel::Utility);
    candidate.finalPriority = 30.0f;

    // One AND prerequisite has already failed before the continuation is
    // registered; another prerequisite has not completed.
    CoreSpellTerminalEvent failed;
    failed.actionId = 1801;
    failed.encounterId = encounterId;
    failed.targetGuid = 22;
    failed.spellId = 2050;
    failed.occurredAtMs = 1100;
    failed.status = CoreSpellTerminalStatus::Failed;
    engine.NotifyCoreSpellTerminal(failed);

    DecisionContext lateContext(f.snapshot, f.bot, f.coordinator, 1200);
    assert(engine.QueueActionDependency(lateContext, request, candidate) ==
           ActionContinuationEnqueueResult::ParentTerminalRejected);
    assert(engine.GetPendingContinuationCount() == 0);
    assert(engine.GetPendingActionCount() == 0);
    assert(child->executeCount == 0);
}

void TestAlternativeDependencyKeepsRejectedBranchUntilGroupResolution()
{
    Fixture f;
    BeginContinuationTestEncounter(f);
    PartyBotEngine::PartyBotEngine engine;
    auto eligible = std::make_shared<TestAction>("alternative_eligible");
    auto rejected = std::make_shared<TestAction>("alternative_rejected");
    eligible->pendingLifetimeMs = rejected->pendingLifetimeMs = 2000;
    assert(engine.RegisterAction(eligible) && engine.RegisterAction(rejected));

    std::uint64_t const encounterId = f.coordinator.GetEncounterId();
    ActionTerminalPrerequisite const succeededParent = MakePrerequisite(
        1901, encounterId, 22, 2050, CoreSpellTerminalStatus::Succeeded);
    ActionDependencyRequest eligibleRequest = MakeDependencyRequest(
        1000, succeededParent);
    eligibleRequest.alternativeGroupId = 703;
    eligibleRequest.alternativeIndex = 0;
    eligibleRequest.alternativeCount = 2;
    ActionDependencyRequest rejectedRequest = eligibleRequest;
    rejectedRequest.alternativeIndex = 1;
    rejectedRequest.prerequisites[0].requiredStatus = CoreSpellTerminalStatus::Failed;

    ActionCandidate eligibleCandidate = Candidate(
        "alternative_eligible", 10.0f, ActionChannel::Utility);
    ActionCandidate rejectedCandidate = Candidate(
        "alternative_rejected", 100.0f, ActionChannel::Utility);
    eligibleCandidate.finalPriority = 10.0f;
    rejectedCandidate.finalPriority = 100.0f;

    assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), eligibleRequest, eligibleCandidate) ==
           ActionContinuationEnqueueResult::Queued);

    CoreSpellTerminalEvent succeeded;
    succeeded.actionId = succeededParent.actionId;
    succeeded.encounterId = encounterId;
    succeeded.targetGuid = succeededParent.targetGuid;
    succeeded.spellId = succeededParent.spellId;
    succeeded.occurredAtMs = 1100;
    succeeded.status = CoreSpellTerminalStatus::Succeeded;
    engine.NotifyCoreSpellTerminal(succeeded);

    // A failed branch is normal in a one-of-N group. It must not be surfaced
    // as a globally rejected parent while another branch remains eligible.
    DecisionContext lateContext(f.snapshot, f.bot, f.coordinator, 1200);
    assert(engine.QueueActionDependency(lateContext, rejectedRequest, rejectedCandidate) ==
           ActionContinuationEnqueueResult::Queued);
    assert(engine.GetPendingContinuationCount() == 0);
    assert(engine.GetPendingActionCount() == 1);

    DecisionContext dispatchContext(f.snapshot, f.bot, f.coordinator, 1201);
    PendingActionDispatchSummary const dispatched =
        engine.ExecutePendingActions(dispatchContext);
    assert(dispatched.executed == 1);
    assert(eligible->executeCount == 1);
    assert(rejected->executeCount == 0);
}

void TestActionDependenciesRejectFailedAndInvalidAndPrerequisites()
{
    Fixture f;
    BeginContinuationTestEncounter(f);
    PartyBotEngine::PartyBotEngine engine;
    auto child = std::make_shared<TestAction>("followup_and_failure");
    child->pendingLifetimeMs = 2000;
    assert(engine.RegisterAction(child));

    std::uint64_t const encounterId = f.coordinator.GetEncounterId();
    ActionCandidate candidate = Candidate(
        "followup_and_failure", 20.0f, ActionChannel::Utility);
    candidate.finalPriority = 20.0f;
    ActionDependencyRequest request;
    request.lifetimeMs = 1500;
    request.prerequisites.push_back(MakePrerequisite(
        1101, encounterId, 22, 2050, CoreSpellTerminalStatus::Succeeded));
    request.prerequisites.push_back(MakePrerequisite(
        1102, encounterId, 23, 2061, CoreSpellTerminalStatus::Succeeded));
    assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), request, candidate) ==
           ActionContinuationEnqueueResult::Queued);

    CoreSpellTerminalEvent success;
    success.actionId = 1101;
    success.encounterId = encounterId;
    success.targetGuid = 22;
    success.spellId = 2050;
    success.occurredAtMs = 1100;
    success.status = CoreSpellTerminalStatus::Succeeded;
    engine.NotifyCoreSpellTerminal(success);

    CoreSpellTerminalEvent failed;
    failed.actionId = 1102;
    failed.encounterId = encounterId;
    failed.targetGuid = 23;
    failed.spellId = 2061;
    failed.occurredAtMs = 1200;
    failed.status = CoreSpellTerminalStatus::Failed;
    engine.NotifyCoreSpellTerminal(failed);
    assert(engine.GetPendingContinuationCount() == 0);
    assert(engine.GetPendingActionCount() == 0);
    DecisionContext nextTick(f.snapshot, f.bot, f.coordinator, 1201);
    engine.ExecutePendingActions(nextTick);
    assert(child->executeCount == 0);

    ActionDependencyRequest duplicate = MakeDependencyRequest(
        1000, MakePrerequisite(1201, encounterId, 22, 2050,
                               CoreSpellTerminalStatus::Succeeded));
    duplicate.prerequisites.push_back(duplicate.prerequisites[0]);
    assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), duplicate, candidate) ==
           ActionContinuationEnqueueResult::Invalid);

    ActionDependencyRequest wrongEncounter = MakeDependencyRequest(
        1000, MakePrerequisite(1202, encounterId + 1, 22, 2050,
                               CoreSpellTerminalStatus::Succeeded));
    assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), wrongEncounter, candidate) ==
           ActionContinuationEnqueueResult::ParentEncounterInactive);
}

void TestActionAlternativeGroupsWaitForAllBranchesAndChoosePriority()
{
    Fixture f;
    BeginContinuationTestEncounter(f);
    PartyBotEngine::PartyBotEngine engine;
    std::vector<std::string> order;
    auto lower = std::make_shared<TestAction>("alternative_lower");
    auto higher = std::make_shared<TestAction>("alternative_higher");
    lower->pendingLifetimeMs = higher->pendingLifetimeMs = 2000;
    lower->executionOrder = higher->executionOrder = &order;
    assert(engine.RegisterAction(lower) && engine.RegisterAction(higher));

    std::uint64_t const encounterId = f.coordinator.GetEncounterId();
    ActionTerminalPrerequisite const parent = MakePrerequisite(
        1301, encounterId, 22, 2050, CoreSpellTerminalStatus::Succeeded);
    ActionDependencyRequest lowerRequest = MakeDependencyRequest(1500, parent);
    lowerRequest.alternativeGroupId = 700;
    lowerRequest.alternativeIndex = 0;
    lowerRequest.alternativeCount = 2;
    ActionDependencyRequest higherRequest = lowerRequest;
    higherRequest.alternativeIndex = 1;

    ActionCandidate lowerCandidate = Candidate(
        "alternative_lower", 10.0f, ActionChannel::Utility);
    lowerCandidate.finalPriority = 10.0f;
    ActionCandidate higherCandidate = Candidate(
        "alternative_higher", 30.0f, ActionChannel::Utility);
    higherCandidate.finalPriority = 30.0f;

    assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), lowerRequest, lowerCandidate) ==
           ActionContinuationEnqueueResult::Queued);
    CoreSpellTerminalEvent terminal;
    terminal.actionId = parent.actionId;
    terminal.encounterId = encounterId;
    terminal.targetGuid = parent.targetGuid;
    terminal.spellId = parent.spellId;
    terminal.occurredAtMs = 1100;
    terminal.status = CoreSpellTerminalStatus::Succeeded;
    engine.NotifyCoreSpellTerminal(terminal);
    // One registered branch is not enough to settle an alternative group.
    assert(engine.GetPendingContinuationCount() == 1);
    assert(engine.GetPendingActionCount() == 0);

    // The second branch is registered after the Core terminal. Its prereq is
    // seeded from the recent-terminal ledger and the group resolves atomically.
    assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), higherRequest, higherCandidate) ==
           ActionContinuationEnqueueResult::ReleasedImmediately);
    assert(engine.GetPendingContinuationCount() == 0);
    assert(engine.GetPendingActionCount() == 1);
    DecisionContext nextTick(f.snapshot, f.bot, f.coordinator, 1200);
    PendingActionDispatchSummary const dispatch = engine.ExecutePendingActions(nextTick);
    assert(dispatch.selected == 1 && dispatch.executed == 1);
    assert(order.size() == 1 && order[0] == "alternative_higher");
    assert(lower->executeCount == 0 && higher->executeCount == 1);

    // A resolved alternative group ID is single-use within its owner context.
    DecisionContext duplicateContext(f.snapshot, f.bot, f.coordinator, 1201);
    assert(engine.QueueActionDependency(
        duplicateContext, higherRequest, higherCandidate) ==
        ActionContinuationEnqueueResult::DuplicateParent);
    assert(engine.GetPendingContinuationCount() == 0);
    assert(engine.GetPendingActionCount() == 0);
}

void TestActionAlternativeGroupsUseFifoForPriorityTiesAndCancelOnExpiry()
{
    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        std::vector<std::string> order;
        auto first = std::make_shared<TestAction>("alternative_first");
        auto second = std::make_shared<TestAction>("alternative_second");
        first->pendingLifetimeMs = second->pendingLifetimeMs = 2000;
        first->executionOrder = second->executionOrder = &order;
        assert(engine.RegisterAction(first) && engine.RegisterAction(second));

        std::uint64_t const encounterId = f.coordinator.GetEncounterId();
        ActionTerminalPrerequisite const parent = MakePrerequisite(
            1401, encounterId, 22, 2050, CoreSpellTerminalStatus::Succeeded);
        ActionDependencyRequest firstRequest = MakeDependencyRequest(1500, parent);
        firstRequest.alternativeGroupId = 701;
        firstRequest.alternativeIndex = 0;
        firstRequest.alternativeCount = 2;
        ActionDependencyRequest secondRequest = firstRequest;
        secondRequest.alternativeIndex = 1;
        ActionCandidate firstCandidate = Candidate(
            "alternative_first", 20.0f, ActionChannel::Utility);
        ActionCandidate secondCandidate = Candidate(
            "alternative_second", 20.0f, ActionChannel::Utility);
        firstCandidate.finalPriority = secondCandidate.finalPriority = 20.0f;

        assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), firstRequest, firstCandidate) ==
               ActionContinuationEnqueueResult::Queued);
        assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), secondRequest, secondCandidate) ==
               ActionContinuationEnqueueResult::Queued);
        CoreSpellTerminalEvent terminal;
        terminal.actionId = parent.actionId;
        terminal.encounterId = encounterId;
        terminal.targetGuid = parent.targetGuid;
        terminal.spellId = parent.spellId;
        terminal.occurredAtMs = 1100;
        terminal.status = CoreSpellTerminalStatus::Succeeded;
        engine.NotifyCoreSpellTerminal(terminal);
        DecisionContext nextTick(f.snapshot, f.bot, f.coordinator, 1200);
        engine.ExecutePendingActions(nextTick);
        assert(order.size() == 1 && order[0] == "alternative_first");
        assert(first->executeCount == 1 && second->executeCount == 0);
    }

    {
        Fixture f;
        BeginContinuationTestEncounter(f);
        PartyBotEngine::PartyBotEngine engine;
        auto first = std::make_shared<TestAction>("expired_alternative_first");
        auto second = std::make_shared<TestAction>("expired_alternative_second");
        first->pendingLifetimeMs = second->pendingLifetimeMs = 2000;
        assert(engine.RegisterAction(first) && engine.RegisterAction(second));
        std::uint64_t const encounterId = f.coordinator.GetEncounterId();
        ActionTerminalPrerequisite const parent = MakePrerequisite(
            1501, encounterId, 22, 2050, CoreSpellTerminalStatus::Succeeded);
        ActionDependencyRequest firstRequest = MakeDependencyRequest(100, parent);
        firstRequest.alternativeGroupId = 702;
        firstRequest.alternativeIndex = 0;
        firstRequest.alternativeCount = 2;
        ActionDependencyRequest secondRequest = MakeDependencyRequest(500, parent);
        secondRequest.alternativeGroupId = 702;
        secondRequest.alternativeIndex = 1;
        secondRequest.alternativeCount = 2;
        ActionCandidate firstCandidate = Candidate(
            "expired_alternative_first", 20.0f, ActionChannel::Utility);
        ActionCandidate secondCandidate = Candidate(
            "expired_alternative_second", 10.0f, ActionChannel::Utility);
        firstCandidate.finalPriority = 20.0f;
        secondCandidate.finalPriority = 10.0f;
        assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), firstRequest, firstCandidate) ==
               ActionContinuationEnqueueResult::Queued);
        assert(engine.QueueActionDependency(MakeCurrentContinuationTestContext(f), secondRequest, secondCandidate) ==
               ActionContinuationEnqueueResult::Queued);
        DecisionContext expiryTick(f.snapshot, f.bot, f.coordinator, 1100);
        PendingActionDispatchSummary const pruned = engine.ExecutePendingActions(expiryTick);
        assert(pruned.expiredContinuations == 2);
        assert(engine.GetPendingContinuationCount() == 0);
        assert(engine.GetPendingActionCount() == 0);

        // Expiry settles and tombstones the group as a whole; a delayed retry
        // cannot register only one new branch under the old group ID.
        assert(engine.QueueActionDependency(
            expiryTick, secondRequest, secondCandidate) ==
            ActionContinuationEnqueueResult::DuplicateParent);
    }
}

void TestPendingActionQueueRejectsInvalidAndFullEntries()
{
    PendingActionQueue queue;
    ActionCandidate valid = Candidate("valid", 1.0f, ActionChannel::Utility);
    valid.finalPriority = 1.0f;

    assert(queue.Enqueue(valid, 100, 0) == PendingActionEnqueueResult::Invalid);
    assert(queue.Enqueue(valid, 100, 0x80000000u) == PendingActionEnqueueResult::Invalid);

    ActionCandidate noName = valid;
    noName.actionName.clear();
    assert(queue.Enqueue(noName, 100, 100) == PendingActionEnqueueResult::Invalid);

    ActionCandidate nanPriority = valid;
    nanPriority.finalPriority = std::numeric_limits<float>::quiet_NaN();
    assert(queue.Enqueue(nanPriority, 100, 100) == PendingActionEnqueueResult::Invalid);

    ActionCandidate invalidDestination = valid;
    invalidDestination.hasDestination = true;
    invalidDestination.destinationX = std::numeric_limits<float>::infinity();
    assert(queue.Enqueue(invalidDestination, 100, 100) == PendingActionEnqueueResult::Invalid);

    for (std::size_t i = 0; i < PendingActionQueue::Capacity; ++i) {
        ActionCandidate candidate = Candidate(
            "pending_" + std::to_string(i), static_cast<float>(i), ActionChannel::Utility);
        candidate.finalPriority = static_cast<float>(i);
        assert(queue.Enqueue(candidate, 100, 1000) == PendingActionEnqueueResult::Queued);
    }
    assert(queue.Size() == PendingActionQueue::Capacity);

    ActionCandidate overflow = Candidate("overflow", 1000.0f, ActionChannel::Utility);
    overflow.finalPriority = 1000.0f;
    assert(queue.Enqueue(overflow, 100, 1000) == PendingActionEnqueueResult::Full);
    assert(queue.Size() == PendingActionQueue::Capacity);

    queue.Clear();
    assert(queue.Empty());
}

void TestReadyContinuationRetriesAfterPendingQueueBackpressure()
{
    Fixture f;
    BeginContinuationTestEncounter(f);
    PartyBotEngine::PartyBotEngine engine;

    // Occupy every PendingActionQueue slot with distinct, eligible actions.
    for (std::size_t i = 0; i < PendingActionQueue::Capacity; ++i) {
        std::string const name = "backpressure_filler_" + std::to_string(i);
        auto filler = std::make_shared<TestAction>(name);
        filler->pendingLifetimeMs = 5000;
        assert(engine.RegisterAction(filler));
        ActionCandidate candidate = Candidate(
            name, static_cast<float>(i + 1), ActionChannel::Utility);
        candidate.finalPriority = static_cast<float>(i + 1);
        assert(engine.QueuePendingAction(MakeCurrentContinuationTestContext(f), candidate) ==
               PendingActionEnqueueResult::Queued);
    }
    assert(engine.GetPendingActionCount() == PendingActionQueue::Capacity);

    auto child = std::make_shared<TestAction>("backpressure_child");
    child->pendingLifetimeMs = 5000;
    assert(engine.RegisterAction(child));

    std::uint64_t const encounterId = f.coordinator.GetEncounterId();
    ActionTerminalPrerequisite const parent = MakePrerequisite(
        2201, encounterId, 22, 2050, CoreSpellTerminalStatus::Succeeded);
    ActionDependencyRequest request = MakeDependencyRequest(2000, parent);
    ActionCandidate childCandidate = Candidate(
        "backpressure_child", 1000.0f, ActionChannel::Utility);
    childCandidate.finalPriority = 1000.0f;

    // The parent completed before registration. The ready continuation cannot
    // enter the full pending queue and must remain in the bounded ready backlog.
    CoreSpellTerminalEvent terminal;
    terminal.actionId = parent.actionId;
    terminal.encounterId = parent.encounterId;
    terminal.targetGuid = parent.targetGuid;
    terminal.spellId = parent.spellId;
    terminal.occurredAtMs = 900;
    terminal.status = CoreSpellTerminalStatus::Succeeded;
    engine.NotifyCoreSpellTerminal(terminal);

    DecisionContext registrationContext(f.snapshot, f.bot, f.coordinator, 1000);
    assert(engine.QueueActionDependency(
        registrationContext, request, childCandidate) ==
        ActionContinuationEnqueueResult::Queued);
    assert(engine.GetPendingActionCount() == PendingActionQueue::Capacity);
    assert(engine.GetPendingContinuationCount() == 1);
    assert(child->executeCount == 0);

    // One dispatch frees a slot; end-of-dispatch retry transfers the ready
    // continuation to PendingActionQueue without bypassing its normal checks.
    DecisionContext firstDispatchContext(f.snapshot, f.bot, f.coordinator, 1001);
    PendingActionDispatchSummary const firstDispatch =
        engine.ExecutePendingActions(firstDispatchContext);
    assert(firstDispatch.executed == 1);
    assert(engine.GetPendingContinuationCount() == 0);
    assert(engine.GetPendingActionCount() == PendingActionQueue::Capacity);
    assert(child->executeCount == 0);

    // The deferred child is now in the ordinary pending queue and wins on its
    // current priority; no second registration or duplicate parent event is needed.
    DecisionContext secondDispatchContext(f.snapshot, f.bot, f.coordinator, 1002);
    PendingActionDispatchSummary const secondDispatch =
        engine.ExecutePendingActions(secondDispatchContext);
    assert(secondDispatch.executed == 1);
    assert(child->executeCount == 1);
}

void TestEnginePendingQueueRevalidatesCurrentEligibilityAndResetClearsIt()
{
    Fixture f;
    PartyBotEngine::PartyBotEngine engine;
    auto action = std::make_shared<TestAction>("pending_heal");
    action->pendingLifetimeMs = 1000;
    assert(engine.RegisterAction(action));
    ActionCandidate candidate = Candidate(
        "pending_heal", 20.0f, ActionChannel::GlobalCooldown);
    assert(engine.QueuePendingAction(f.context, candidate) ==
        PendingActionEnqueueResult::Queued);
    assert(engine.GetPendingActionCount() == 1);
    assert(action->possibleChecks == 1 && action->usefulChecks == 1);

    action->useful = false;
    DecisionContext laterContext(f.snapshot, f.bot, f.coordinator, 1100);
    PendingActionDispatchSummary const rejected =
        engine.ExecutePendingActions(laterContext);
    assert(rejected.dequeued == 1 && rejected.rejected == 1);
    assert(rejected.executed == 0 && action->executeCount == 0);
    assert(action->possibleChecks == 2 && action->usefulChecks == 2);
    assert(engine.GetPendingActionCount() == 0);

    action->useful = true;
    assert(engine.QueuePendingAction(laterContext, candidate) ==
        PendingActionEnqueueResult::Queued);
    engine.InvalidateDecisionState();
    assert(engine.GetPendingActionCount() == 1);
    engine.ResetDecisionState();
    assert(engine.GetPendingActionCount() == 0);
}

void TestEnginePendingQueueDropsForeignGroupMapAndInstanceContext()
{
    Fixture f;
    PartyBotEngine::PartyBotEngine engine;
    auto action = std::make_shared<TestAction>("pending_move");
    action->pendingLifetimeMs = 1000;
    assert(engine.RegisterAction(action));
    ActionCandidate candidate = Candidate(
        "pending_move", 15.0f, ActionChannel::Movement);
    assert(engine.QueuePendingAction(f.context, candidate) ==
        PendingActionEnqueueResult::Queued);

    PartySnapshot foreignSnapshot = f.snapshot;
    PartyMemberSnapshot foreignBot = f.bot;
    foreignSnapshot.groupId = 6;
    foreignSnapshot.mapId = 34;
    foreignSnapshot.instanceId = 202;
    foreignBot.mapId = 34;
    foreignBot.instanceId = 202;
    DecisionContext foreignContext(foreignSnapshot, foreignBot, f.coordinator, 1100);
    PendingActionDispatchSummary const stale =
        engine.ExecutePendingActions(foreignContext);
    assert(stale.dequeued == 1 && stale.staleContext == 1);
    assert(stale.executed == 0 && action->executeCount == 0);
    assert(engine.GetPendingActionCount() == 0);
}

void TestEnginePendingQueuePriorityChannelDeferralPreservesOriginalExpiry()
{
    Fixture f;
    PartyBotEngine::PartyBotEngine engine;
    std::vector<std::string> order;
    auto low = std::make_shared<TestAction>("pending_low");
    auto high = std::make_shared<TestAction>("pending_high");
    low->pendingLifetimeMs = 500;
    high->pendingLifetimeMs = 500;
    low->executionOrder = &order;
    high->executionOrder = &order;
    assert(engine.RegisterAction(low) && engine.RegisterAction(high));

    ActionCandidate lowCandidate = Candidate(
        "pending_low", 10.0f, ActionChannel::GlobalCooldown);
    ActionCandidate highCandidate = Candidate(
        "pending_high", 30.0f, ActionChannel::GlobalCooldown);
    assert(engine.QueuePendingAction(f.context, lowCandidate) ==
        PendingActionEnqueueResult::Queued);
    assert(engine.QueuePendingAction(f.context, highCandidate) ==
        PendingActionEnqueueResult::Queued);

    DecisionContext firstTick(f.snapshot, f.bot, f.coordinator, 1100);
    PendingActionDispatchSummary const first =
        engine.ExecutePendingActions(firstTick);
    assert(first.dequeued == 2 && first.selected == 1 && first.executed == 1);
    assert(first.requeued == 1 && engine.GetPendingActionCount() == 1);
    assert(order.size() == 1 && order[0] == "pending_high");

    DecisionContext expiredTick(f.snapshot, f.bot, f.coordinator, 1500);
    PendingActionDispatchSummary const expired =
        engine.ExecutePendingActions(expiredTick);
    assert(expired.expired == 1 && expired.dequeued == 0);
    assert(engine.GetPendingActionCount() == 0);
    assert(order.size() == 1);
}

void TestEnginePendingQueueFairnessSurvivesRevalidatedWorkSort()
{
    Fixture f;
    PartyBotEngine::PartyBotEngine engine;
    std::vector<std::string> order;
    auto oldest = std::make_shared<TestAction>("pending_oldest");
    auto freshHigh = std::make_shared<TestAction>("pending_fresh_high");
    oldest->pendingLifetimeMs = 10000;
    freshHigh->pendingLifetimeMs = 10000;
    oldest->executionOrder = &order;
    freshHigh->executionOrder = &order;
    assert(engine.RegisterAction(oldest) && engine.RegisterAction(freshHigh));

    ActionCandidate oldestCandidate = Candidate(
        "pending_oldest", 1.0f, ActionChannel::GlobalCooldown);
    oldestCandidate.finalPriority = 1.0f;
    ActionCandidate freshHighCandidate = Candidate(
        "pending_fresh_high", 1000.0f, ActionChannel::GlobalCooldown);
    freshHighCandidate.finalPriority = 1000.0f;

    DecisionContext oldestEnqueue(f.snapshot, f.bot, f.coordinator, 1000);
    DecisionContext highEnqueue(f.snapshot, f.bot, f.coordinator, 3999);
    assert(engine.QueuePendingAction(oldestEnqueue, oldestCandidate) ==
           PendingActionEnqueueResult::Queued);
    assert(engine.QueuePendingAction(highEnqueue, freshHighCandidate) ==
           PendingActionEnqueueResult::Queued);

    DecisionContext fairnessTick(f.snapshot, f.bot, f.coordinator, 4000);
    PendingActionDispatchSummary const first =
        engine.ExecutePendingActions(fairnessTick);
    // The executor revalidates and sorts its local work vector after PopNext.
    // It must use the same comparator or the queue's age promotion is lost.
    assert(first.selected == 1 && first.executed == 1 && first.requeued == 1);
    assert(order.size() == 1 && order[0] == "pending_oldest");
    assert(engine.GetPendingActionCount() == 1);

    DecisionContext nextTick(f.snapshot, f.bot, f.coordinator, 4100);
    PendingActionDispatchSummary const second =
        engine.ExecutePendingActions(nextTick);
    assert(second.selected == 1 && second.executed == 1);
    assert(order.size() == 2 && order[1] == "pending_fresh_high");
    assert(engine.GetPendingActionCount() == 0);
}

void TestDecisionCycleQueuesOptInActionsAndDispatchesPendingWork()
{
    Fixture f;
    PartyBotEngine::PartyBotEngine engine;
    auto action = std::make_shared<TestAction>("deferred_cast");
    action->pendingLifetimeMs = 1000;
    assert(engine.RegisterAction(action));

    auto trigger = std::make_shared<TestTrigger>("deferred_trigger");
    trigger->generated.push_back(Candidate(
        "deferred_cast", 50.0f, ActionChannel::GlobalCooldown));
    auto strategy = std::make_shared<Strategy>("deferred_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport report = engine.Evaluate(f.context);
    assert(report.selectedIndices.size() == 1);
    PendingActionDispatchSummary cycle = engine.ExecuteDecisionCycle(f.context, report);
    assert(cycle.newlyQueued == 1);
    assert(cycle.executed == 1);
    assert(action->executeCount == 1);
    assert(engine.GetPendingActionCount() == 0);
    assert(report.candidates[report.selectedIndices[0]].status == CandidateStatus::Executed);
    assert(SummarizeDecisionReport(report).executedCount == 1);
}

void TestDecisionCycleBlocksPendingChannelsAndHonorsOriginalExpiry()
{
    Fixture f;
    PartyBotEngine::PartyBotEngine engine;
    auto pending = std::make_shared<TestAction>("old_pending");
    auto immediate = std::make_shared<TestAction>("current_immediate");
    pending->pendingLifetimeMs = 500;
    assert(engine.RegisterAction(pending) && engine.RegisterAction(immediate));

    ActionCandidate oldCandidate = Candidate(
        "old_pending", 10.0f, ActionChannel::GlobalCooldown);
    assert(engine.QueuePendingAction(f.context, oldCandidate) ==
        PendingActionEnqueueResult::Queued);

    auto trigger = std::make_shared<TestTrigger>("immediate_trigger");
    trigger->generated.push_back(Candidate(
        "current_immediate", 30.0f, ActionChannel::GlobalCooldown));
    auto strategy = std::make_shared<Strategy>("immediate_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport report = engine.Evaluate(f.context);
    PendingActionDispatchSummary first = engine.ExecuteDecisionCycle(f.context, report);
    assert(immediate->executeCount == 1);
    assert(pending->executeCount == 0);
    assert(first.requeued == 1);
    assert(engine.GetPendingActionCount() == 1);

    DecisionContext expiredContext(f.snapshot, f.bot, f.coordinator, 1500);
    DecisionReport emptyReport;
    emptyReport.snapshotEpoch = f.snapshot.epoch;
    PendingActionDispatchSummary expired =
        engine.ExecuteDecisionCycle(expiredContext, emptyReport);
    assert(expired.expired == 1);
    assert(pending->executeCount == 0);
    assert(engine.GetPendingActionCount() == 0);
}


void TestValueCacheEpochExpiryInvalidationAndTypeSafety()
{
    ValueCache cache;
    std::uint32_t computeCount = 0;
    auto compute = [&computeCount]() { return ++computeCount; };
    assert(cache.GetOrCompute<int>("party.health", 7, 1000, 200, compute) == 1);
    assert(cache.GetOrCompute<int>("party.health", 7, 1100, 200, compute) == 1);
    assert(computeCount == 1 && cache.Size() == 1);
    assert(cache.GetOrCompute<int>("party.health", 8, 1150, 200, compute) == 2);
    assert(computeCount == 2);
    assert(cache.Invalidate("party.health"));
    assert(cache.GetOrCompute<int>("party.health", 8, 1160, 200, compute) == 3);
    assert(!cache.Invalidate("missing"));

    std::uint32_t stringComputes = 0;
    std::string const typed = cache.GetOrCompute<std::string>(
        "party.health", 8, 1170, 200,
        [&stringComputes]() { ++stringComputes; return std::string("typed"); });
    assert(typed == "typed" && stringComputes == 1);
    assert(cache.PruneExpired(1370) == 1);
    assert(cache.Size() == 0);
    cache.GetOrCompute<int>("wrapped", 1, 0xfffffff0u, 32, []() { return 42; });
    assert(cache.PruneExpired(0x0fu) == 0);
    assert(cache.PruneExpired(0x10u) == 1);
    assert(cache.GetOrCompute<int>("uncached", 1, 10, 0, compute) == 4);
    assert(cache.GetOrCompute<int>("uncached", 1, 10, 0x80000000u, compute) == 5);
}

void TestValueCacheCapacityFailsOpenWithoutEvictingLiveEntries()
{
    ValueCache cache;
    for (std::size_t i = 0; i < ValueCache::Capacity; ++i) {
        std::string const key = "value_" + std::to_string(i);
        assert(cache.GetOrCompute<std::uint32_t>(
            key, 1, 100, 1000, [i]() { return static_cast<std::uint32_t>(i); }) == i);
    }
    assert(cache.Size() == ValueCache::Capacity);
    std::uint32_t overflowComputes = 0;
    auto overflow = [&overflowComputes]() { return ++overflowComputes; };
    assert(cache.GetOrCompute<std::uint32_t>("overflow", 1, 100, 1000, overflow) == 1);
    assert(cache.GetOrCompute<std::uint32_t>("overflow", 1, 101, 1000, overflow) == 2);
    assert(overflowComputes == 2 && cache.Size() == ValueCache::Capacity);
    assert(cache.GetOrCompute<std::uint32_t>(
        "value_0", 1, 101, 1000, []() { return 999u; }) == 0);
}

void TestCachedValueUsesContextEpochAndExplicitInvalidation()
{
    Fixture f;
    ValueCache cache;
    DecisionContext context(f.snapshot, f.bot, f.coordinator, 1000, nullptr, &cache);
    std::uint32_t computeCount = 0;
    CachedValue<std::uint32_t> value(
        "party.member_count", 500,
        [&computeCount](DecisionContext const& decision) {
            ++computeCount;
            return static_cast<std::uint32_t>(decision.snapshot.members.size());
        });
    f.snapshot.members.resize(2);
    assert(value.Get(context) == 2);
    f.snapshot.members.resize(3);
    assert(value.Get(context) == 2);
    assert(computeCount == 1);
    f.snapshot.epoch++;
    assert(value.Get(context) == 3 && computeCount == 2);
    assert(cache.Invalidate(value.GetName()));
    f.snapshot.members.resize(4);
    assert(value.Get(context) == 4 && computeCount == 3);
}

void TestTriggerSchedulerCadenceInvalidationAndClockWrap()
{
    TriggerScheduler scheduler;
    assert(scheduler.ShouldEvaluate("healer/emergency", 500, 1000));
    assert(!scheduler.ShouldEvaluate("healer/emergency", 500, 1499));
    assert(scheduler.ShouldEvaluate("healer/emergency", 500, 1500));
    assert(scheduler.Invalidate("healer/emergency"));
    assert(scheduler.ShouldEvaluate("healer/emergency", 500, 1501));
    assert(!scheduler.ShouldEvaluate("healer/emergency", 500, 1502));
    assert(scheduler.ShouldEvaluate("always", 0, 10));
    assert(scheduler.ShouldEvaluate("always", 0, 11));

    TriggerScheduler wrapped;
    std::uint32_t const start = 0xfffffff0u;
    assert(wrapped.ShouldEvaluate("wrapped", 32, start));
    assert(!wrapped.ShouldEvaluate("wrapped", 32, 0x0fu));
    assert(wrapped.ShouldEvaluate("wrapped", 32, 0x10u));
}

void TestTriggerSchedulerCapacityFailsOpen()
{
    TriggerScheduler scheduler;
    for (std::size_t i = 0; i < TriggerScheduler::Capacity; ++i) {
        std::string const key = "trigger_" + std::to_string(i);
        assert(scheduler.ShouldEvaluate(key, 1000, 100));
        assert(!scheduler.ShouldEvaluate(key, 1000, 101));
    }
    assert(scheduler.Size() == TriggerScheduler::Capacity);
    assert(scheduler.ShouldEvaluate("overflow", 1000, 100));
    assert(scheduler.ShouldEvaluate("overflow", 1000, 101));
    assert(scheduler.Size() == TriggerScheduler::Capacity);
}

void TestEngineTriggerCadenceAndExplicitInvalidation()
{
    Fixture f;
    PartyBotEngine::PartyBotEngine engine;
    auto action = std::make_shared<TestAction>("cadenced");
    assert(engine.RegisterAction(action));
    auto trigger = std::make_shared<TestTrigger>("periodic");
    trigger->intervalMs = 500;
    trigger->generated.push_back(Candidate("cadenced", 10.0f, ActionChannel::Utility));
    auto strategy = std::make_shared<Strategy>("test_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport first = engine.Evaluate(f.context);
    assert(!first.candidates.empty() && trigger->activeChecks == 1);
    assert(first.triggerEvaluations.size() == 1);
    assert(first.triggerEvaluations[0].strategyName == "test_strategy");
    assert(first.triggerEvaluations[0].triggerName == "periodic");
    assert(first.triggerEvaluations[0].intervalMs == 500);
    assert(first.triggerEvaluations[0].candidateCount == 1);
    assert(first.triggerEvaluations[0].status == TriggerEvaluationStatus::Active);
    assert(first.candidates[0].candidate.triggerName == "periodic");

    DecisionContext earlyContext(f.snapshot, f.bot, f.coordinator, 1499);
    DecisionReport early = engine.Evaluate(earlyContext);
    assert(early.candidates.empty() && trigger->activeChecks == 1);
    assert(early.triggerEvaluations.size() == 1);
    assert(early.triggerEvaluations[0].status == TriggerEvaluationStatus::CadenceSkipped);

    assert(engine.InvalidateTrigger("test_strategy", "periodic"));
    DecisionContext invalidatedContext(f.snapshot, f.bot, f.coordinator, 1500);
    DecisionReport invalidated = engine.Evaluate(invalidatedContext);
    assert(!invalidated.candidates.empty() && trigger->activeChecks == 2);
    assert(invalidated.triggerEvaluations[0].status == TriggerEvaluationStatus::Active);

    engine.InvalidateDecisionState();
    DecisionContext allInvalidatedContext(f.snapshot, f.bot, f.coordinator, 1501);
    DecisionReport allInvalidated = engine.Evaluate(allInvalidatedContext);
    assert(!allInvalidated.candidates.empty() && trigger->activeChecks == 3);
    assert(allInvalidated.triggerEvaluations[0].status == TriggerEvaluationStatus::Active);

    engine.ResetDecisionState();
    DecisionContext resetContext(f.snapshot, f.bot, f.coordinator, 1502);
    DecisionReport reset = engine.Evaluate(resetContext);
    assert(!reset.candidates.empty() && trigger->activeChecks == 4);
    assert(reset.triggerEvaluations[0].status == TriggerEvaluationStatus::Active);

    trigger->active = false;
    DecisionContext inactiveContext(f.snapshot, f.bot, f.coordinator, 2002);
    DecisionReport inactive = engine.Evaluate(inactiveContext);
    assert(inactive.candidates.empty() && trigger->activeChecks == 5);
    assert(inactive.triggerEvaluations.size() == 1);
    assert(inactive.triggerEvaluations[0].status == TriggerEvaluationStatus::Inactive);
    assert(inactive.triggerEvaluations[0].candidateCount == 0);
}

void TestTriggerTraceSelectionPrioritizesActionableRows()
{
    DecisionReport report;
    auto add = [&report](TriggerEvaluationStatus status, std::uint32_t candidateCount,
                         char const* name) {
        TriggerEvaluation evaluation;
        evaluation.status = status;
        evaluation.candidateCount = candidateCount;
        evaluation.triggerName = name;
        report.triggerEvaluations.push_back(evaluation);
    };

    // Registration order intentionally puts inactive rows before an active row.
    add(TriggerEvaluationStatus::Inactive, 0, "inactive_first");
    add(TriggerEvaluationStatus::Active, 1, "active_one");
    add(TriggerEvaluationStatus::CadenceSkipped, 0, "cadence_first");
    add(TriggerEvaluationStatus::Active, 0, "active_empty");
    add(TriggerEvaluationStatus::Active, 4, "active_four");
    add(TriggerEvaluationStatus::Inactive, 0, "inactive_second");
    add(TriggerEvaluationStatus::CadenceSkipped, 0, "cadence_second");

    std::vector<std::size_t> const selected =
        SelectPriorityTriggerEvaluationIndices(report, 4);
    assert(selected.size() == 4);
    assert(selected[0] == 4); // Most candidate-producing active trigger.
    assert(selected[1] == 1); // Next candidate-producing active trigger.
    assert(selected[2] == 3); // Active but did not produce candidates.
    assert(selected[3] == 0); // Inactive precedes cadence-skipped.
    assert(SelectPriorityTriggerEvaluationIndices(report, 0).empty());
    assert(SelectPriorityTriggerEvaluationIndices(report, 20).size() == 7);
}

void TestEngineTriggerObservationCapacityIsBounded()
{
    Fixture f;
    PartyBotEngine::PartyBotEngine engine;
    for (std::uint32_t i = 0; i < DecisionReport::MaxTriggerEvaluations + 6; ++i)
    {
        auto trigger = std::make_shared<TestTrigger>("trigger_" + std::to_string(i));
        auto strategy = std::make_shared<Strategy>("strategy_" + std::to_string(i));
        strategy->AddTrigger(trigger);
        engine.AddStrategy(strategy);
    }

    DecisionReport report = engine.Evaluate(f.context);
    assert(report.triggerEvaluations.size() == DecisionReport::MaxTriggerEvaluations);
    assert(report.omittedTriggerEvaluations == 6);
}

void TestEngineActionAttemptAndResultTrace()
{
    Fixture f;
    f.snapshot.groupId = 91;
    f.snapshot.mapId = 33;
    f.snapshot.instanceId = 101;
    PartyMemberSnapshot inCombatBot = f.bot;
    inCombatBot.inCombat = true;
    f.snapshot.members.push_back(inCombatBot);
    EncounterTransition const started =
        f.coordinator.ObserveEncounter(f.snapshot, 1000, 30000);
    assert(started.kind == EncounterTransitionKind::Started);

    CaptureReservationTraceSink traceSink;
    DecisionContext context(f.snapshot, f.bot, f.coordinator, f.context.nowMs);
    context.reservationTrace = &traceSink;

    PartyBotEngine::PartyBotEngine engine;
    auto success = std::make_shared<TestAction>("engine_heal");
    auto failure = std::make_shared<TestAction>("engine_move");
    failure->result = ActionResult::Failed;
    assert(engine.RegisterAction(success));
    assert(engine.RegisterAction(failure));

    ActionCandidate heal = Candidate("engine_heal", 20.0f, ActionChannel::Utility);
    heal.spellId = 2050;
    ActionCandidate move = Candidate("engine_move", 10.0f, ActionChannel::Movement);
    move.targetGuid = 44;
    auto trigger = std::make_shared<TestTrigger>("adapter_outcomes");
    trigger->generated.push_back(heal);
    trigger->generated.push_back(move);
    auto strategy = std::make_shared<Strategy>("engine_adapter");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport report = engine.Evaluate(context);
    assert(report.selectedIndices.size() == 2);
    engine.ExecuteSelected(context, report);

    assert(success->executeCount == 1 && failure->executeCount == 1);
    assert(traceSink.actionEvents.size() == 4);
    EngineActionTraceEvent const& firstAttempt = traceSink.actionEvents[0];
    EngineActionTraceEvent const& firstResult = traceSink.actionEvents[1];
    EngineActionTraceEvent const& secondAttempt = traceSink.actionEvents[2];
    EngineActionTraceEvent const& secondResult = traceSink.actionEvents[3];

    assert(firstAttempt.stage == EngineActionTraceStage::Attempt);
    assert(firstAttempt.actionId != 0);
    assert(firstAttempt.actionId == firstResult.actionId);
    assert(firstAttempt.encounterId == started.encounterId);
    assert(firstResult.encounterId == started.encounterId);
    assert(firstAttempt.actionName == std::string("engine_heal"));
    assert(firstAttempt.targetGuid == 22 && firstAttempt.spellId == 2050);
    assert(firstAttempt.attempted && firstAttempt.result == ActionResult::NotAttempted);
    assert(firstResult.stage == EngineActionTraceStage::Result);
    assert(firstResult.attempted && firstResult.result == ActionResult::Success);
    assert(firstResult.reason == std::string("adapter_returned_success"));

    assert(secondAttempt.stage == EngineActionTraceStage::Attempt);
    assert(secondAttempt.actionId != 0 && secondAttempt.actionId != firstAttempt.actionId);
    assert(secondAttempt.actionId == secondResult.actionId);
    assert(secondAttempt.encounterId == started.encounterId);
    assert(secondResult.encounterId == started.encounterId);
    assert(secondAttempt.actionName == std::string("engine_move"));
    assert(secondAttempt.targetGuid == 44);
    assert(secondAttempt.attempted);
    assert(secondResult.stage == EngineActionTraceStage::Result);
    assert(secondResult.attempted && secondResult.result == ActionResult::Failed);
    assert(secondResult.reason == std::string("action_execution_not_successful"));

    for (std::size_t index : report.selectedIndices)
    {
        CandidateEvaluation const& evaluation = report.candidates[index];
        assert(evaluation.actionId != 0);
        assert(evaluation.actionId == evaluation.candidate.actionId);
    }
    assert(report.candidates[report.selectedIndices[0]].actionId !=
           report.candidates[report.selectedIndices[1]].actionId);
    assert(report.candidates[report.selectedIndices[0]].threatActionId == 0);
}

void TestThreatReservationTerminalListenerReleasesOnlyMatchingOwnerAndEncounter()
{
    auto coordinator = std::make_shared<PartyCoordinator>();
    PartySnapshot snapshot;
    snapshot.groupId = 71;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.epoch = 1;
    PartyMemberSnapshot member;
    member.guid = 42;
    member.online = true;
    member.alive = true;
    member.inCombat = true;
    snapshot.members.push_back(member);
    EncounterTransition started = coordinator->ObserveEncounter(snapshot, 1000, 30000);
    assert(started.kind == EncounterTransitionKind::Started);
    assert(started.encounterId != 0);

    ThreatReservation reservation;
    reservation.ownerGuid = 42;
    reservation.threatOwnerGuid = 42;
    reservation.hostileGuid = 9001;
    reservation.actionId = coordinator->NextActionId();
    reservation.threatPoints = 17.0f;
    reservation.expiresAtMs = 5000;
    assert(coordinator->TryReserveThreatImpact(reservation, 1000));

    ThreatReservation otherOwner = reservation;
    otherOwner.ownerGuid = 43;
    otherOwner.threatOwnerGuid = 43;
    otherOwner.actionId = coordinator->NextActionId();
    otherOwner.threatPoints = 9.0f;
    assert(coordinator->TryReserveThreatImpact(otherOwner, 1000));

    ThreatReservationTerminalListener listener(42, coordinator);
    CoreSpellTerminalEvent terminal;
    terminal.actionId = reservation.actionId;
    terminal.encounterId = started.encounterId + 1;
    terminal.status = CoreSpellTerminalStatus::Succeeded;
    listener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetThreatReservationCount() == 2);

    terminal.encounterId = started.encounterId;
    terminal.actionId = otherOwner.actionId;
    terminal.status = CoreSpellTerminalStatus::Succeeded;
    listener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetThreatReservationCount() == 2);

    terminal.actionId = reservation.actionId;
    const CoreSpellTerminalStatus terminalStatuses[] = {
        CoreSpellTerminalStatus::Succeeded,
        CoreSpellTerminalStatus::Failed,
        CoreSpellTerminalStatus::Interrupted
    };
    for (CoreSpellTerminalStatus status : terminalStatuses)
    {
        // Reinsert the bot's row to verify every Core terminal outcome releases it.
        if (!coordinator->TryReserveThreatImpact(reservation, 1000))
            assert(coordinator->GetThreatReservationCount() == 2);
        terminal.status = status;
        listener.OnCoreSpellTerminal(terminal);
        assert(coordinator->GetReservedThreatImpact(
            9001, 42, 0, 1000) == 0.0f);
        assert(coordinator->GetReservedThreatImpact(
            9001, 42, 0, 1000) == 0.0f);
        assert(coordinator->GetThreatReservationCount() == 1);
    }

    // A terminal delivered after its coordinator has been destroyed is inert.
    terminal.actionId = reservation.actionId;
    coordinator.reset();
    listener.OnCoreSpellTerminal(terminal);
}

void TestThreatReservationTerminalListenerReleasesNoEncounterTerminalWithoutCrossShardCollision()
{
    auto sourceCoordinator = std::make_shared<PartyCoordinator>();
    auto destinationCoordinator = std::make_shared<PartyCoordinator>();
    Guid const ownerGuid = 4200;

    ActionId const sourceActionId = sourceCoordinator->NextActionId();
    ActionId const destinationActionId = destinationCoordinator->NextActionId();
    assert(sourceActionId != 0 && destinationActionId != 0);
    assert(sourceActionId != destinationActionId);
    assert(sourceCoordinator->GetEncounterId() == 0);
    assert(destinationCoordinator->GetEncounterId() == 0);

    ThreatReservation sourceReservation;
    sourceReservation.ownerGuid = ownerGuid;
    sourceReservation.threatOwnerGuid = ownerGuid;
    sourceReservation.hostileGuid = 9101;
    sourceReservation.actionId = sourceActionId;
    sourceReservation.threatPoints = 17.0f;
    sourceReservation.expiresAtMs = 5000;
    assert(sourceCoordinator->TryReserveThreatImpact(sourceReservation, 1000));

    ThreatReservation successorReservation = sourceReservation;
    successorReservation.hostileGuid = 9102;
    successorReservation.actionId = destinationActionId;
    successorReservation.threatPoints = 19.0f;
    assert(destinationCoordinator->TryReserveThreatImpact(successorReservation, 1000));

    ThreatReservationTerminalListener sourceListener(ownerGuid, sourceCoordinator);
    ThreatReservationTerminalListener destinationListener(ownerGuid, destinationCoordinator);
    CoreSpellTerminalEvent terminal;
    terminal.actionId = sourceActionId;
    terminal.encounterId = 0;
    terminal.status = CoreSpellTerminalStatus::Interrupted;

    // A terminal for an out-of-encounter action still releases its exact source
    // row. Rebinding the old event to a new coordinator must not release the
    // successor row owned by the same Bot.
    sourceListener.OnCoreSpellTerminal(terminal);
    assert(sourceCoordinator->GetThreatReservationCount() == 0);
    destinationListener.OnCoreSpellTerminal(terminal);
    assert(destinationCoordinator->GetThreatReservationCount() == 1);
    assert(destinationCoordinator->GetReservedThreatImpact(
        9102, ownerGuid, 0, 1000) == 19.0f);
}

void TestPartyCoordinatorTerminalListenersResolveExactShardKeys()
{
    using namespace PartyBotEngine;

    std::uint32_t const groupId = 921003u;
    std::uint32_t const mapId = 921004u;
    std::uint32_t const instanceId = 921005u;
    std::uint32_t const otherMapId = 921006u;
    Guid const ownerGuid = 921001u;
    Guid const otherOwnerGuid = 921002u;
    Guid const hostileGuid = 921007u;
    Guid const healTargetGuid = 921008u;
    Guid const controlTargetGuid = 921009u;

    std::shared_ptr<PartyCoordinator> const coordinator =
        GetOrCreatePartyCoordinator(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> const otherMapCoordinator =
        GetOrCreatePartyCoordinator(groupId, otherMapId, instanceId);
    assert(coordinator && otherMapCoordinator);

    PartySnapshot snapshot;
    snapshot.groupId = groupId;
    snapshot.mapId = mapId;
    snapshot.instanceId = instanceId;
    snapshot.epoch = 1u;
    PartyMemberSnapshot member;
    member.guid = ownerGuid;
    member.online = true;
    member.alive = true;
    member.inCombat = true;
    snapshot.members.push_back(member);
    EncounterTransition const started =
        coordinator->ObserveEncounter(snapshot, 1000u, 30000u);
    assert(started.kind == EncounterTransitionKind::Started);
    assert(started.encounterId != 0u);

    ThreatReservation threat;
    threat.ownerGuid = ownerGuid;
    threat.threatOwnerGuid = ownerGuid;
    threat.hostileGuid = hostileGuid;
    threat.actionId = coordinator->NextThreatActionId();
    threat.threatPoints = 17.0f;
    threat.expiresAtMs = 5000u;
    assert(threat.actionId && coordinator->TryReserveThreatImpact(threat, 1000u));

    ThreatReservation otherMapThreat = threat;
    otherMapThreat.actionId = otherMapCoordinator->NextThreatActionId();
    otherMapThreat.hostileGuid = hostileGuid + 1u;
    assert(otherMapThreat.actionId && otherMapThreat.actionId != threat.actionId);
    assert(otherMapCoordinator->TryReserveThreatImpact(otherMapThreat, 1000u));

    ThreatReservationTerminalListener threatListener(ownerGuid);
    threatListener.SetShard(groupId, mapId, instanceId);
    CoreSpellTerminalEvent terminal;
    terminal.actionId = threat.actionId;
    terminal.encounterId = started.encounterId + 1u;
    terminal.status = CoreSpellTerminalStatus::Interrupted;
    threatListener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetThreatReservationCount() == 1u);

    terminal.encounterId = started.encounterId;
    threatListener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetThreatReservationCount() == 0u);
    assert(otherMapCoordinator->GetThreatReservationCount() == 1u);

    // Rebinding the same listener routes its next terminal to the new exact shard.
    threatListener.SetShard(groupId, otherMapId, instanceId);
    terminal.actionId = otherMapThreat.actionId;
    terminal.encounterId = 0u;
    threatListener.OnCoreSpellTerminal(terminal);
    assert(otherMapCoordinator->GetThreatReservationCount() == 0u);

    Reservation heal;
    heal.type = ReservationType::Heal;
    heal.targetGuid = healTargetGuid;
    heal.ownerGuid = ownerGuid;
    heal.expiresAtMs = 5000u;
    heal.amount = 450u;
    heal.spellId = 2050u;
    heal.actionId = coordinator->NextActionId();
    assert(heal.actionId && coordinator->TryReserve(heal, 1000u));
    Reservation otherHeal = heal;
    otherHeal.ownerGuid = otherOwnerGuid;
    otherHeal.amount = 300u;
    otherHeal.actionId = coordinator->NextActionId();
    assert(coordinator->TryReserve(otherHeal, 1000u));

    HealReservationTerminalListener healListener(ownerGuid);
    healListener.SetShard(groupId, mapId, instanceId);
    terminal.actionId = heal.actionId;
    terminal.targetGuid = healTargetGuid;
    terminal.spellId = heal.spellId;
    terminal.encounterId = started.encounterId + 1u;
    healListener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetReservedAmount(
        ReservationType::Heal, healTargetGuid, 0, 1000u) == 750u);
    terminal.encounterId = started.encounterId;
    healListener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetReservedAmount(
        ReservationType::Heal, healTargetGuid, 0, 1000u) == 300u);

    Reservation crowdControl;
    crowdControl.type = ReservationType::CrowdControl;
    crowdControl.targetGuid = controlTargetGuid;
    crowdControl.ownerGuid = ownerGuid;
    crowdControl.expiresAtMs = 5000u;
    crowdControl.spellId = 118u;
    crowdControl.actionId = coordinator->NextActionId();
    assert(coordinator->TryReserve(crowdControl, 1000u));
    Reservation interrupt = crowdControl;
    interrupt.type = ReservationType::Interrupt;
    interrupt.spellId = 1766u;
    interrupt.actionId = coordinator->NextActionId();
    assert(coordinator->TryReserve(interrupt, 1000u));
    Reservation dispel = crowdControl;
    dispel.type = ReservationType::Dispel;
    dispel.spellId = 527u;
    dispel.actionId = coordinator->NextActionId();
    assert(coordinator->TryReserve(dispel, 1000u));

    ControlReservationTerminalListener controlListener(ownerGuid);
    controlListener.SetShard(groupId, mapId, instanceId);
    terminal.targetGuid = controlTargetGuid;
    terminal.actionId = crowdControl.actionId;
    terminal.spellId = crowdControl.spellId;
    terminal.encounterId = started.encounterId + 1u;
    controlListener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetReservations().size() == 4u);

    terminal.targetGuid = controlTargetGuid + 1u;
    terminal.encounterId = started.encounterId;
    controlListener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetReservations().size() == 4u);

    terminal.targetGuid = controlTargetGuid;
    terminal.actionId = crowdControl.actionId;
    terminal.spellId = crowdControl.spellId;
    controlListener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetReservations().size() == 3u);
    terminal.actionId = interrupt.actionId;
    terminal.spellId = interrupt.spellId;
    controlListener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetReservations().size() == 2u);
    terminal.actionId = dispel.actionId;
    terminal.spellId = dispel.spellId;
    terminal.encounterId = 0u;
    controlListener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetReservations().size() == 1u);
    assert(coordinator->GetReservations().front().type == ReservationType::Heal);
    assert(coordinator->GetReservations().front().ownerGuid == otherOwnerGuid);
}

void TestReleaseReservationsForTargetClearsEveryOwnerAndType()
{
    PartyCoordinator coordinator;
    Guid const departingTarget = 780;
    Guid const retainedTarget = 781;

    Reservation firstHeal;
    firstHeal.type = ReservationType::Heal;
    firstHeal.targetGuid = departingTarget;
    firstHeal.ownerGuid = 901;
    firstHeal.expiresAtMs = 5000;
    firstHeal.amount = 35;
    firstHeal.spellId = 2050;
    firstHeal.actionId = coordinator.NextActionId();
    Reservation otherHeal = firstHeal;
    otherHeal.ownerGuid = 902;
    otherHeal.amount = 45;
    otherHeal.actionId = coordinator.NextActionId();
    assert(firstHeal.actionId && otherHeal.actionId);
    assert(coordinator.TryReserve(firstHeal, 1000));
    assert(coordinator.TryReserve(otherHeal, 1000));

    Reservation crowdControl;
    crowdControl.type = ReservationType::CrowdControl;
    crowdControl.targetGuid = departingTarget;
    crowdControl.ownerGuid = 903;
    crowdControl.actionId = coordinator.NextActionId();
    crowdControl.spellId = 118;
    crowdControl.expiresAtMs = 5000;
    assert(crowdControl.actionId && coordinator.TryReserve(crowdControl, 1000));

    Reservation exclusiveTarget;
    exclusiveTarget.type = ReservationType::Target;
    exclusiveTarget.targetGuid = departingTarget;
    exclusiveTarget.ownerGuid = 904;
    exclusiveTarget.expiresAtMs = 5000;
    assert(coordinator.TryReserve(exclusiveTarget, 1000));

    Reservation retainedHeal = firstHeal;
    retainedHeal.targetGuid = retainedTarget;
    retainedHeal.ownerGuid = 901;
    retainedHeal.amount = 21;
    retainedHeal.actionId = coordinator.NextActionId();
    assert(coordinator.TryReserve(retainedHeal, 1000));
    Reservation retainedTargetReservation = exclusiveTarget;
    retainedTargetReservation.targetGuid = retainedTarget;
    retainedTargetReservation.ownerGuid = 902;
    assert(coordinator.TryReserve(retainedTargetReservation, 1000));

    assert(coordinator.GetReservations().size() == 6);
    assert(coordinator.GetReservedAmount(
        ReservationType::Heal, departingTarget, 0, 1100) == 80);

    assert(coordinator.ReleaseReservationsForTarget(departingTarget));
    assert(std::none_of(
        coordinator.GetReservations().begin(), coordinator.GetReservations().end(),
        [departingTarget](Reservation const& row) {
            return row.targetGuid == departingTarget;
        }));
    assert(coordinator.GetReservations().size() == 2);
    assert(coordinator.GetReservedAmount(
        ReservationType::Heal, retainedTarget, 0, 1100) == 21);
    assert(coordinator.HasReservation(
        ReservationType::Target, retainedTarget, 0, 1100));
    assert(!coordinator.ReleaseReservationsForTarget(departingTarget));
    assert(!coordinator.ReleaseReservationsForTarget(0));
}


void TestTargetRemovalNotificationUsesOnlyExactCoordinatorShard()
{
    std::uint32_t const groupId = 900101u;
    std::uint32_t const otherGroupId = 900102u;
    std::uint32_t const mapId = 33u;
    std::uint32_t const otherMapId = 34u;
    std::uint32_t const instanceId = 101u;
    std::uint32_t const otherInstanceId = 102u;
    Guid const targetGuid = 990001u;

    std::shared_ptr<PartyCoordinator> exact =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        PartyCoordinatorRegistry::GetOrCreate(groupId, otherMapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherInstance =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, otherInstanceId);
    std::shared_ptr<PartyCoordinator> otherGroup =
        PartyCoordinatorRegistry::GetOrCreate(otherGroupId, mapId, instanceId);
    assert(exact && otherMap && otherInstance && otherGroup);

    auto reserveTarget = [targetGuid](
        std::shared_ptr<PartyCoordinator> const& coordinator, Guid ownerGuid)
    {
        Reservation reservation;
        reservation.type = ReservationType::CrowdControl;
        reservation.targetGuid = targetGuid;
        reservation.ownerGuid = ownerGuid;
        reservation.expiresAtMs = 5000u;
        reservation.spellId = 118u;
        reservation.actionId = coordinator->NextActionId();
        assert(reservation.actionId);
        assert(coordinator->TryReserve(reservation, 1000u));
    };

    reserveTarget(exact, 990011u);
    reserveTarget(otherMap, 990012u);
    reserveTarget(otherInstance, 990013u);
    reserveTarget(otherGroup, 990014u);

    assert(NotifyTargetRemovedFromMap(groupId, mapId, instanceId, targetGuid));
    assert(!exact->HasReservation(
        ReservationType::CrowdControl, targetGuid, 0, 1100u));
    assert(otherMap->HasReservation(
        ReservationType::CrowdControl, targetGuid, 0, 1100u));
    assert(otherInstance->HasReservation(
        ReservationType::CrowdControl, targetGuid, 0, 1100u));
    assert(otherGroup->HasReservation(
        ReservationType::CrowdControl, targetGuid, 0, 1100u));

    assert(!NotifyTargetRemovedFromMap(0, mapId, instanceId, targetGuid));
    assert(!NotifyTargetRemovedFromMap(groupId, mapId, instanceId, 0));
    assert(!NotifyTargetRemovedFromMap(900103u, mapId, instanceId, targetGuid));
}

void TestPartyMemberUnavailableNotificationCleansBothRolesOnExactShard()
{
    std::uint32_t const groupId = 900111u;
    std::uint32_t const otherGroupId = 900112u;
    std::uint32_t const mapId = 43u;
    std::uint32_t const otherMapId = 44u;
    std::uint32_t const instanceId = 111u;
    std::uint32_t const otherInstanceId = 112u;
    Guid const memberGuid = 991001u;
    Guid const ownerGuid = 991002u;
    Guid const otherTargetGuid = 991003u;

    std::shared_ptr<PartyCoordinator> exact =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        PartyCoordinatorRegistry::GetOrCreate(groupId, otherMapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherInstance =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, otherInstanceId);
    std::shared_ptr<PartyCoordinator> otherGroup =
        PartyCoordinatorRegistry::GetOrCreate(otherGroupId, mapId, instanceId);
    assert(exact && otherMap && otherInstance && otherGroup);

    auto reserveMemberRows = [memberGuid, ownerGuid, otherTargetGuid](
        std::shared_ptr<PartyCoordinator> const& coordinator)
    {
        Reservation targetingMember;
        targetingMember.type = ReservationType::Heal;
        targetingMember.targetGuid = memberGuid;
        targetingMember.ownerGuid = ownerGuid;
        targetingMember.expiresAtMs = 5000u;
        targetingMember.amount = 25u;
        targetingMember.spellId = 2050u;
        targetingMember.actionId = coordinator->NextActionId();
        assert(targetingMember.actionId &&
            coordinator->TryReserve(targetingMember, 1000u));

        Reservation ownedByMember;
        ownedByMember.type = ReservationType::CrowdControl;
        ownedByMember.targetGuid = otherTargetGuid;
        ownedByMember.ownerGuid = memberGuid;
        ownedByMember.expiresAtMs = 5000u;
        ownedByMember.spellId = 118u;
        ownedByMember.actionId = coordinator->NextActionId();
        assert(ownedByMember.actionId &&
            coordinator->TryReserve(ownedByMember, 1000u));

        ThreatReservation threat;
        threat.ownerGuid = memberGuid;
        threat.threatOwnerGuid = memberGuid + 1u;
        threat.hostileGuid = otherTargetGuid;
        threat.actionId = coordinator->NextThreatActionId();
        threat.threatPoints = 17.0f;
        threat.expiresAtMs = 5000u;
        assert(threat.actionId &&
            coordinator->TryReserveThreatImpact(threat, 1000u));
    };

    reserveMemberRows(exact);
    reserveMemberRows(otherMap);
    reserveMemberRows(otherInstance);
    reserveMemberRows(otherGroup);
    assert(exact->GetThreatReservationCount() == 1u);

    assert(NotifyPartyMemberUnavailable(groupId, mapId, instanceId, memberGuid));
    assert(!exact->HasReservation(ReservationType::Heal, memberGuid, 0, 1100u));
    assert(!exact->HasReservation(ReservationType::CrowdControl, otherTargetGuid, 0, 1100u));
    assert(exact->GetThreatReservationCount() == 0u);

    // Identical member GUIDs in other Map/instance/Group shards are untouched.
    auto assertOtherShardRetained = [memberGuid, otherTargetGuid](
        std::shared_ptr<PartyCoordinator> const& coordinator)
    {
        assert(coordinator->HasReservation(
            ReservationType::Heal, memberGuid, 0, 1100u));
        assert(coordinator->HasReservation(
            ReservationType::CrowdControl, otherTargetGuid, 0, 1100u));
        assert(coordinator->GetThreatReservationCount() == 1u);
    };
    assertOtherShardRetained(otherMap);
    assertOtherShardRetained(otherInstance);
    assertOtherShardRetained(otherGroup);

    assert(!NotifyPartyMemberUnavailable(0, mapId, instanceId, memberGuid));
    assert(!NotifyPartyMemberUnavailable(groupId, mapId, instanceId, 0));
    assert(!NotifyPartyMemberUnavailable(900113u, mapId, instanceId, memberGuid));
}

void TestNotifyPartyCoordinatorOwnerReleasedOnlyCleansOwnerRowsOnExactShard()
{
    std::uint32_t const groupId = 900121u;
    std::uint32_t const otherGroupId = 900122u;
    std::uint32_t const mapId = 51u;
    std::uint32_t const otherMapId = 52u;
    std::uint32_t const instanceId = 121u;
    std::uint32_t const otherInstanceId = 122u;
    Guid const ownerGuid = 992001u;
    Guid const otherOwnerGuid = 992002u;
    Guid const ownerTargetGuid = 992003u;
    Guid const ownerHealTargetGuid = 992005u;
    Guid const hostileGuid = 992004u;
    std::shared_ptr<PartyCoordinator> exact =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        PartyCoordinatorRegistry::GetOrCreate(groupId, otherMapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherInstance =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, otherInstanceId);
    std::shared_ptr<PartyCoordinator> otherGroup =
        PartyCoordinatorRegistry::GetOrCreate(otherGroupId, mapId, instanceId);
    assert(exact && otherMap && otherInstance && otherGroup);

    auto seed = [ownerGuid, otherOwnerGuid, ownerTargetGuid,
                 ownerHealTargetGuid, hostileGuid](
        std::shared_ptr<PartyCoordinator> const& coordinator,
        std::uint32_t localGroupId, std::uint32_t localMapId,
        std::uint32_t localInstanceId)
    {
        PartySnapshot snapshot;
        snapshot.groupId = localGroupId;
        snapshot.mapId = localMapId;
        snapshot.instanceId = localInstanceId;
        snapshot.epoch = 1u;
        snapshot.capturedAtMs = 1000u;
        snapshot.hostilesComplete = true;

        PartyMemberSnapshot mainTank;
        mainTank.guid = ownerGuid;
        mainTank.roleId = static_cast<std::uint8_t>(PartyRole::MainTank);
        mainTank.mapId = localMapId;
        mainTank.instanceId = localInstanceId;
        mainTank.online = true;
        mainTank.alive = true;
        mainTank.inCombat = true;
        mainTank.isMainTank = true;
        mainTank.victimGuid = hostileGuid;
        mainTank.victimAttackable = true;
        snapshot.members.push_back(mainTank);

        HostileSnapshot hostile;
        hostile.guid = hostileGuid;
        hostile.victimGuid = ownerGuid;
        hostile.alive = true;
        snapshot.hostiles.push_back(hostile);

        EncounterTransition const started =
            coordinator->ObserveEncounter(snapshot, 1000u, 30000u);
        assert(started.kind == EncounterTransitionKind::Started);
        assert(coordinator->TryAssignHostile(
            hostileGuid, ownerGuid, HostileAssignmentKind::MainTankPrimary,
            snapshot, 5000u, 1000u));

        Reservation ownedControl;
        ownedControl.type = ReservationType::CrowdControl;
        ownedControl.targetGuid = ownerTargetGuid;
        ownedControl.ownerGuid = ownerGuid;
        ownedControl.expiresAtMs = 5000u;
        ownedControl.spellId = 118u;
        ownedControl.actionId = coordinator->NextActionId();
        assert(ownedControl.actionId &&
            coordinator->TryReserve(ownedControl, 1000u));

        Reservation ownedHeal;
        ownedHeal.type = ReservationType::Heal;
        ownedHeal.targetGuid = ownerHealTargetGuid;
        ownedHeal.ownerGuid = ownerGuid;
        ownedHeal.expiresAtMs = 5000u;
        ownedHeal.amount = 31u;
        ownedHeal.spellId = 2050u;
        ownedHeal.actionId = coordinator->NextActionId();
        assert(ownedHeal.actionId &&
            coordinator->TryReserve(ownedHeal, 1000u));

        // A different owner has work targeting this Bot. Owner-only cleanup
        // must leave this row intact even though its target GUID equals ownerGuid.
        Reservation targetingOwner;
        targetingOwner.type = ReservationType::Heal;
        targetingOwner.targetGuid = ownerGuid;
        targetingOwner.ownerGuid = otherOwnerGuid;
        targetingOwner.expiresAtMs = 5000u;
        targetingOwner.amount = 25u;
        targetingOwner.spellId = 2050u;
        targetingOwner.actionId = coordinator->NextActionId();
        assert(targetingOwner.actionId &&
            coordinator->TryReserve(targetingOwner, 1000u));

        ThreatReservation threat;
        threat.ownerGuid = ownerGuid;
        threat.threatOwnerGuid = ownerGuid + 1u;
        threat.hostileGuid = ownerTargetGuid;
        threat.actionId = coordinator->NextThreatActionId();
        threat.threatPoints = 13.0f;
        threat.expiresAtMs = 5000u;
        assert(threat.actionId &&
            coordinator->TryReserveThreatImpact(threat, 1000u));
    };

    seed(exact, groupId, mapId, instanceId);
    seed(otherMap, groupId, otherMapId, instanceId);
    seed(otherInstance, groupId, mapId, otherInstanceId);
    seed(otherGroup, otherGroupId, mapId, instanceId);

    assert(exact->GetHostileAssignmentCount() == 1u);
    assert(exact->GetThreatReservationCount() == 1u);
    assert(NotifyPartyCoordinatorOwnerReleased(groupId, mapId, instanceId, ownerGuid));

    // Owner Heal/CC/Threat/hostile-lease rows are retired.
    assert(!exact->HasReservation(
        ReservationType::Target, hostileGuid, 0, 1100u));
    assert(!exact->HasReservation(
        ReservationType::CrowdControl, ownerTargetGuid, 0, 1100u));
    assert(!exact->HasReservation(
        ReservationType::Heal, ownerHealTargetGuid, 0, 1100u));
    assert(exact->GetThreatReservationCount() == 0u);
    assert(exact->GetHostileAssignmentCount() == 0u);

    // A peer-owned reservation targeting this Bot is not an owner row.
    assert(exact->HasReservation(
        ReservationType::Heal, ownerGuid, 0, 1100u));

    // Identical GUIDs in foreign Group/Map/instance shards are untouched.
    auto assertForeignShardRetained = [ownerGuid, ownerTargetGuid,
                                       ownerHealTargetGuid, hostileGuid](
        std::shared_ptr<PartyCoordinator> const& coordinator)
    {
        assert(coordinator->HasReservation(
            ReservationType::Target, hostileGuid, 0, 1100u));
        assert(coordinator->HasReservation(
            ReservationType::CrowdControl, ownerTargetGuid, 0, 1100u));
        assert(coordinator->HasReservation(
            ReservationType::Heal, ownerHealTargetGuid, 0, 1100u));
        assert(coordinator->HasReservation(
            ReservationType::Heal, ownerGuid, 0, 1100u));
        assert(coordinator->GetThreatReservationCount() == 1u);
        assert(coordinator->GetHostileAssignmentCount() == 1u);
    };
    assertForeignShardRetained(otherMap);
    assertForeignShardRetained(otherInstance);
    assertForeignShardRetained(otherGroup);

    assert(!NotifyPartyCoordinatorOwnerReleased(0, mapId, instanceId, ownerGuid));
    assert(!NotifyPartyCoordinatorOwnerReleased(groupId, mapId, instanceId, 0));
    assert(!NotifyPartyCoordinatorOwnerReleased(900123u, mapId, instanceId, ownerGuid));
}


void TestNotifyResurrectionReservationReleasedOnlyCleansExactShard()
{
    std::uint32_t const groupId = 900131u;
    std::uint32_t const otherGroupId = 900132u;
    std::uint32_t const mapId = 61u;
    std::uint32_t const otherMapId = 62u;
    std::uint32_t const instanceId = 131u;
    std::uint32_t const otherInstanceId = 132u;
    Guid const ownerGuid = 993001u;
    Guid const otherOwnerGuid = 993002u;
    Guid const targetGuid = 993003u;
    Guid const unrelatedTargetGuid = 993004u;

    std::shared_ptr<PartyCoordinator> exact =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        PartyCoordinatorRegistry::GetOrCreate(groupId, otherMapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherInstance =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, otherInstanceId);
    std::shared_ptr<PartyCoordinator> otherGroup =
        PartyCoordinatorRegistry::GetOrCreate(otherGroupId, mapId, instanceId);
    assert(exact && otherMap && otherInstance && otherGroup);

    auto seed = [ownerGuid, targetGuid](
        std::shared_ptr<PartyCoordinator> const& coordinator)
    {
        Reservation pending;
        pending.type = ReservationType::Resurrection;
        pending.targetGuid = targetGuid;
        pending.ownerGuid = ownerGuid;
        pending.spellId = 2010u;
        pending.expiresAtMs = 5000u;
        assert(coordinator->TryReserve(pending, 1000u));
    };
    seed(exact);
    seed(otherMap);
    seed(otherInstance);
    seed(otherGroup);

    Reservation unrelated;
    unrelated.type = ReservationType::Resurrection;
    unrelated.targetGuid = unrelatedTargetGuid;
    unrelated.ownerGuid = otherOwnerGuid;
    unrelated.spellId = 2010u;
    unrelated.expiresAtMs = 5000u;
    assert(exact->TryReserve(unrelated, 1000u));

    assert(NotifyResurrectionReservationReleased(
        groupId, mapId, instanceId, targetGuid, ownerGuid));
    assert(!exact->HasReservation(
        ReservationType::Resurrection, targetGuid, 0u, 1100u));
    assert(exact->HasReservation(
        ReservationType::Resurrection, unrelatedTargetGuid, 0u, 1100u));

    // The same target/owner identity in foreign shards is not part of this terminal.
    assert(otherMap->HasReservation(
        ReservationType::Resurrection, targetGuid, 0u, 1100u));
    assert(otherInstance->HasReservation(
        ReservationType::Resurrection, targetGuid, 0u, 1100u));
    assert(otherGroup->HasReservation(
        ReservationType::Resurrection, targetGuid, 0u, 1100u));

    // Missing owner/target/shard identity and a duplicate terminal fail closed.
    assert(!NotifyResurrectionReservationReleased(
        groupId, mapId, instanceId, targetGuid, ownerGuid));
    assert(!NotifyResurrectionReservationReleased(
        groupId, mapId, instanceId, targetGuid, otherOwnerGuid));
    assert(!NotifyResurrectionReservationReleased(
        0u, mapId, instanceId, targetGuid, ownerGuid));
    assert(!NotifyResurrectionReservationReleased(
        groupId, mapId, instanceId, 0u, ownerGuid));
    assert(!NotifyResurrectionReservationReleased(
        groupId, mapId, instanceId, targetGuid, 0u));
    assert(!NotifyResurrectionReservationReleased(
        900133u, mapId, instanceId, targetGuid, ownerGuid));
}


void TestPartyCoordinatorSnapshotStateIsEngineOwnedAndExactShard()
{
    std::uint32_t const groupId = 900201u;
    std::uint32_t const otherGroupId = 900202u;
    std::uint32_t const mapId = 101u;
    std::uint32_t const otherMapId = 102u;
    std::uint32_t const instanceId = 201u;
    std::uint32_t const otherInstanceId = 202u;
    Guid const ownerGuid = 994101u;
    Guid const departedTargetGuid = 994102u;

    std::shared_ptr<PartyCoordinator> exact =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        PartyCoordinatorRegistry::GetOrCreate(groupId, otherMapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherInstance =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, otherInstanceId);
    std::shared_ptr<PartyCoordinator> otherGroup =
        PartyCoordinatorRegistry::GetOrCreate(otherGroupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> stale = std::make_shared<PartyCoordinator>();
    assert(exact && otherMap && otherInstance && otherGroup);
    assert(!GetPartyCoordinatorSnapshotIfFresh(*exact, groupId, mapId, instanceId, 1000u, 250u));

    std::uint32_t const epoch = NextPartyCoordinatorSnapshotEpoch(*exact, groupId, mapId, instanceId);
    assert(epoch == 1u);
    PartySnapshot snapshot;
    snapshot.groupId = groupId;
    snapshot.mapId = mapId;
    snapshot.instanceId = instanceId;
    snapshot.epoch = epoch;
    snapshot.capturedAtMs = 1000u;
    PartyMemberSnapshot member;
    member.guid = ownerGuid;
    member.online = true;
    snapshot.members.push_back(member);
    assert(PublishPartyCoordinatorSnapshot(*exact, groupId, mapId, instanceId, snapshot, 1000u));
    PartySnapshot const* cached =
        GetPartyCoordinatorSnapshotIfFresh(*exact, groupId, mapId, instanceId, 1250u, 250u);
    assert(cached && cached->epoch == epoch && cached->members.size() == 1u);
    assert(!GetPartyCoordinatorSnapshotIfFresh(*exact, groupId, mapId, instanceId, 1251u, 250u));
    assert(!GetPartyCoordinatorSnapshotIfFresh(*stale, groupId, mapId, instanceId, 1000u, 250u));

    Reservation heal;
    heal.type = ReservationType::Heal;
    heal.targetGuid = departedTargetGuid;
    heal.ownerGuid = ownerGuid;
    heal.expiresAtMs = 5000u;
    heal.amount = 30u;
    heal.spellId = 2050u;
    heal.actionId = exact->NextActionId();
    assert(heal.actionId && exact->TryReserve(heal, 1000u));
    std::vector<std::uint64_t> const currentMembers = {ownerGuid};
    assert(ReconcilePartyCoordinatorHealReservationsForMembers(*exact, groupId, mapId, instanceId, currentMembers));
    assert(exact->GetReservations().empty());
    assert(!GetPartyCoordinatorSnapshotIfFresh(*exact, groupId, mapId, instanceId, 1000u, 250u));

    assert(NextPartyCoordinatorSnapshotEpoch(*stale, groupId, mapId, instanceId) == 1u);
    assert(!NextPartyCoordinatorSnapshotEpoch(*exact, 0u, mapId, instanceId));
    assert(!InvalidatePartyCoordinatorSnapshot(*exact, 0u, mapId, instanceId));
    assert(!PublishPartyCoordinatorSnapshot(*exact, 0u, mapId, instanceId, snapshot, 1000u));
    PartySnapshot wrongIdentity = snapshot;
    wrongIdentity.groupId = otherGroupId;
    assert(!PublishPartyCoordinatorSnapshot(*exact, groupId, mapId, instanceId, wrongIdentity, 1000u));
    assert(!PublishPartyCoordinatorSnapshot(*exact, groupId, otherMapId, instanceId, snapshot, 1000u));
    assert(!PublishPartyCoordinatorSnapshot(*exact, groupId, mapId, otherInstanceId, snapshot, 1000u));
}
void TestPartyCoordinatorSnapshotStateRoutesByIncarnation()
{
    std::uint32_t const groupId = 900211u;
    std::uint32_t const mapId = 111u;
    std::uint32_t const instanceId = 211u;
    std::uint32_t const otherMapId = 112u;
    Guid const ownerGuid = 994111u;
    Guid const departedTargetGuid = 994112u;

    std::shared_ptr<PartyCoordinator> exact =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        PartyCoordinatorRegistry::GetOrCreate(groupId, otherMapId, instanceId);
    assert(exact && otherMap);

    std::uint64_t const incarnationId =
        GetPartyCoordinatorIncarnationId(groupId, mapId, instanceId);
    assert(incarnationId && incarnationId == exact->GetIncarnationId());
    assert(!GetPartyCoordinatorSnapshotIfFresh(
        0u, groupId, mapId, instanceId, 1000u, 250u));
    assert(!GetPartyCoordinatorSnapshotIfFresh(
        incarnationId, groupId, otherMapId, instanceId, 1000u, 250u));

    std::uint32_t const epoch = NextPartyCoordinatorSnapshotEpoch(
        incarnationId, groupId, mapId, instanceId);
    assert(epoch == 1u);
    PartySnapshot snapshot;
    snapshot.groupId = groupId;
    snapshot.mapId = mapId;
    snapshot.instanceId = instanceId;
    snapshot.epoch = epoch;
    snapshot.capturedAtMs = 1000u;
    PartyMemberSnapshot member;
    member.guid = ownerGuid;
    member.online = true;
    snapshot.members.push_back(member);
    assert(PublishPartyCoordinatorSnapshot(
        incarnationId, groupId, mapId, instanceId, snapshot, 1000u));
    PartySnapshot const* cached = GetPartyCoordinatorSnapshotIfFresh(
        incarnationId, groupId, mapId, instanceId, 1250u, 250u);
    assert(cached && cached->epoch == epoch && cached->members.size() == 1u);
    assert(!GetPartyCoordinatorSnapshotIfFresh(
        incarnationId, groupId, mapId, instanceId, 1251u, 250u));
    assert(!PublishPartyCoordinatorSnapshot(
        incarnationId, groupId, mapId, instanceId + 1u, snapshot, 1000u));

    Reservation heal;
    heal.type = ReservationType::Heal;
    heal.targetGuid = departedTargetGuid;
    heal.ownerGuid = ownerGuid;
    heal.expiresAtMs = 5000u;
    heal.amount = 30u;
    heal.spellId = 2050u;
    heal.actionId = exact->NextActionId();
    assert(heal.actionId && exact->TryReserve(heal, 1000u));
    assert(otherMap->TryReserve(heal, 1000u));
    std::vector<std::uint64_t> const currentMembers = {ownerGuid};
    assert(ReconcilePartyCoordinatorHealReservationsForMembers(
        incarnationId, groupId, mapId, instanceId, currentMembers));
    assert(exact->GetReservations().empty());
    assert(otherMap->GetReservations().size() == 1u);
    assert(!GetPartyCoordinatorSnapshotIfFresh(
        incarnationId, groupId, mapId, instanceId, 1000u, 250u));
    assert(!InvalidatePartyCoordinatorSnapshot(
        incarnationId, groupId, otherMapId, instanceId));

    // A recreated shard with the same key must not accept the prior token.
    exact.reset();
    std::shared_ptr<PartyCoordinator> replacement =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    assert(replacement);
    std::uint64_t const replacementIncarnationId =
        GetPartyCoordinatorIncarnationId(groupId, mapId, instanceId);
    assert(replacementIncarnationId &&
           replacementIncarnationId != incarnationId);
    assert(!GetPartyCoordinatorSnapshotIfFresh(
        incarnationId, groupId, mapId, instanceId, 1000u, 250u));
    assert(!InvalidatePartyCoordinatorSnapshot(
        incarnationId, groupId, mapId, instanceId));
    assert(!NextPartyCoordinatorSnapshotEpoch(
        incarnationId, groupId, mapId, instanceId));
    assert(NextPartyCoordinatorSnapshotEpoch(
        replacementIncarnationId, groupId, mapId, instanceId) == 1u);
}

void TestConfigureAndPrunePartyCoordinatorUsesExactShard()
{
    std::uint32_t const groupId = 900141u;
    std::uint32_t const otherGroupId = 900142u;
    std::uint32_t const mapId = 71u;
    std::uint32_t const otherMapId = 72u;
    std::uint32_t const instanceId = 141u;
    std::uint32_t const otherInstanceId = 142u;
    Guid const expiredTarget = 994001u;
    Guid const liveTarget = 994002u;
    Guid const ownerGuid = 994003u;

    std::shared_ptr<PartyCoordinator> exact =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        PartyCoordinatorRegistry::GetOrCreate(groupId, otherMapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherInstance =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, otherInstanceId);
    std::shared_ptr<PartyCoordinator> otherGroup =
        PartyCoordinatorRegistry::GetOrCreate(otherGroupId, mapId, instanceId);
    assert(exact && otherMap && otherInstance && otherGroup);

    auto seedExpired = [expiredTarget, ownerGuid](
        std::shared_ptr<PartyCoordinator> const& coordinator)
    {
        Reservation expired;
        expired.type = ReservationType::Resurrection;
        expired.targetGuid = expiredTarget;
        expired.ownerGuid = ownerGuid;
        expired.spellId = 2010u;
        expired.expiresAtMs = 1500u;
        assert(coordinator->TryReserve(expired, 1000u));
    };
    seedExpired(exact);
    seedExpired(otherMap);
    seedExpired(otherInstance);
    seedExpired(otherGroup);

    Reservation live;
    live.type = ReservationType::Resurrection;
    live.targetGuid = liveTarget;
    live.ownerGuid = ownerGuid;
    live.spellId = 2010u;
    live.expiresAtMs = 3000u;
    assert(exact->TryReserve(live, 1000u));

    assert(ConfigureAndPrunePartyCoordinator(
        groupId, mapId, instanceId, 0u, 0u, 1500u));

    // Expiry and trace-budget configuration are applied to the exact shard only.
    assert(exact->GetReservations().size() == 1u);
    assert(exact->HasReservation(
        ReservationType::Resurrection, liveTarget, 0u, 1500u));

    // Foreign shard state is retained even when its identical row is now expired.
    assert(otherMap->GetReservations().size() == 1u);
    assert(otherInstance->GetReservations().size() == 1u);
    assert(otherGroup->GetReservations().size() == 1u);

    assert(!ConfigureAndPrunePartyCoordinator(
        0u, mapId, instanceId, 10u, 10u, 1500u));
    assert(!ConfigureAndPrunePartyCoordinator(
        900143u, mapId, instanceId, 10u, 10u, 1500u));
}

void TestObservePartyCoordinatorEncounterUsesExactShard()
{
    std::uint32_t const groupId = 900151u;
    std::uint32_t const otherGroupId = 900152u;
    std::uint32_t const mapId = 73u;
    std::uint32_t const otherMapId = 74u;
    std::uint32_t const instanceId = 151u;
    std::uint32_t const otherInstanceId = 152u;

    std::shared_ptr<PartyCoordinator> exact =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        PartyCoordinatorRegistry::GetOrCreate(groupId, otherMapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherInstance =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, otherInstanceId);
    std::shared_ptr<PartyCoordinator> otherGroup =
        PartyCoordinatorRegistry::GetOrCreate(otherGroupId, mapId, instanceId);
    assert(exact && otherMap && otherInstance && otherGroup);

    PartySnapshot snapshot;
    snapshot.groupId = groupId;
    snapshot.mapId = mapId;
    snapshot.instanceId = instanceId;
    snapshot.epoch = 1u;
    PartyMemberSnapshot member;
    member.guid = 994011u;
    member.online = true;
    member.alive = true;
    member.inCombat = true;
    snapshot.members.push_back(member);

    EncounterTransition transition;
    assert(ObservePartyCoordinatorEncounter(
        groupId, mapId, instanceId, snapshot, 1000u, 30000u, transition));
    assert(transition.kind == EncounterTransitionKind::Started);
    assert(transition.encounterId != 0u);
    assert(transition.groupId == groupId);
    assert(transition.mapId == mapId);
    assert(transition.instanceId == instanceId);
    assert(exact->HasActiveEncounter());
    assert(!otherMap->HasActiveEncounter());
    assert(!otherInstance->HasActiveEncounter());
    assert(!otherGroup->HasActiveEncounter());

    // The routing key and detached snapshot must agree in every shard dimension.
    PartySnapshot wrongGroup = snapshot;
    wrongGroup.groupId = otherGroupId;
    wrongGroup.epoch = 2u;
    assert(!ObservePartyCoordinatorEncounter(
        groupId, mapId, instanceId, wrongGroup, 1100u, 30000u, transition));
    assert(transition.kind == EncounterTransitionKind::None);

    PartySnapshot wrongMap = snapshot;
    wrongMap.mapId = otherMapId;
    wrongMap.epoch = 2u;
    assert(!ObservePartyCoordinatorEncounter(
        groupId, mapId, instanceId, wrongMap, 1100u, 30000u, transition));
    assert(transition.kind == EncounterTransitionKind::None);

    PartySnapshot wrongInstance = snapshot;
    wrongInstance.instanceId = otherInstanceId;
    wrongInstance.epoch = 2u;
    assert(!ObservePartyCoordinatorEncounter(
        groupId, mapId, instanceId, wrongInstance, 1100u, 30000u, transition));
    assert(transition.kind == EncounterTransitionKind::None);

    PartySnapshot missingEpoch = snapshot;
    missingEpoch.epoch = 0u;
    assert(!ObservePartyCoordinatorEncounter(
        groupId, mapId, instanceId, missingEpoch, 1100u, 30000u, transition));
    assert(!ObservePartyCoordinatorEncounter(
        0u, mapId, instanceId, snapshot, 1100u, 30000u, transition));
    assert(!ObservePartyCoordinatorEncounter(
        900153u, mapId, instanceId, snapshot, 1100u, 30000u, transition));

    // Rejected cross-shard attempts never start encounters in foreign coordinators.
    assert(!otherMap->HasActiveEncounter());
    assert(!otherInstance->HasActiveEncounter());
    assert(!otherGroup->HasActiveEncounter());
}

void TestClosePartyCoordinatorEncounterUsesExactShard()
{
    std::uint32_t const groupId = 900171u;
    std::uint32_t const otherGroupId = 900172u;
    std::uint32_t const mapId = 77u;
    std::uint32_t const otherMapId = 78u;
    std::uint32_t const instanceId = 171u;
    std::uint32_t const otherInstanceId = 172u;
    Guid const memberGuid = 994031u;

    std::shared_ptr<PartyCoordinator> exact =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        PartyCoordinatorRegistry::GetOrCreate(groupId, otherMapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherInstance =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, otherInstanceId);
    std::shared_ptr<PartyCoordinator> otherGroup =
        PartyCoordinatorRegistry::GetOrCreate(otherGroupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> inactive =
        PartyCoordinatorRegistry::GetOrCreate(900173u, mapId, instanceId);
    assert(exact && otherMap && otherInstance && otherGroup && inactive);

    auto startEncounter = [memberGuid](std::shared_ptr<PartyCoordinator> const& coordinator,
                                       std::uint32_t snapshotGroup,
                                       std::uint32_t snapshotMap,
                                       std::uint32_t snapshotInstance)
    {
        PartySnapshot snapshot;
        snapshot.groupId = snapshotGroup;
        snapshot.mapId = snapshotMap;
        snapshot.instanceId = snapshotInstance;
        snapshot.epoch = 1u;
        PartyMemberSnapshot member;
        member.guid = memberGuid;
        member.online = true;
        member.alive = true;
        member.inCombat = true;
        snapshot.members.push_back(member);
        EncounterTransition const started =
            coordinator->ObserveEncounter(snapshot, 1000u, 30000u);
        assert(started.kind == EncounterTransitionKind::Started);
        return started.encounterId;
    };
    std::uint64_t const exactEncounter =
        startEncounter(exact, groupId, mapId, instanceId);
    startEncounter(otherMap, groupId, otherMapId, instanceId);
    startEncounter(otherInstance, groupId, mapId, otherInstanceId);
    startEncounter(otherGroup, otherGroupId, mapId, instanceId);

    EncounterTransition transition;
    transition.kind = EncounterTransitionKind::Ended;
    transition.encounterId = 999u;
    assert(ClosePartyCoordinatorEncounter(
        groupId, mapId, instanceId, 1200u, "last_partybot_left_map", transition));
    assert(transition.kind == EncounterTransitionKind::Ended);
    assert(transition.encounterId == exactEncounter);
    assert(transition.groupId == groupId);
    assert(transition.mapId == mapId);
    assert(transition.instanceId == instanceId);
    assert(std::string(transition.reason) == "last_partybot_left_map");
    assert(!exact->HasActiveEncounter());
    assert(otherMap->HasActiveEncounter());
    assert(otherInstance->HasActiveEncounter());
    assert(otherGroup->HasActiveEncounter());

    // Repeated close, wrong/zero key and an inactive registered shard fail closed.
    assert(!ClosePartyCoordinatorEncounter(
        groupId, mapId, instanceId, 1300u, "duplicate_close", transition));
    assert(transition.kind == EncounterTransitionKind::None);
    assert(transition.encounterId == 0u);
    assert(!ClosePartyCoordinatorEncounter(
        0u, mapId, instanceId, 1300u, "zero_group", transition));
    assert(transition.kind == EncounterTransitionKind::None);
    assert(!ClosePartyCoordinatorEncounter(
        groupId, mapId, instanceId, 1300u, nullptr, transition));
    assert(transition.kind == EncounterTransitionKind::None);
    assert(!ClosePartyCoordinatorEncounter(
        groupId, mapId, instanceId, 1300u, "", transition));
    assert(transition.kind == EncounterTransitionKind::None);
    assert(!ClosePartyCoordinatorEncounter(
        900174u, mapId, instanceId, 1300u, "missing_shard", transition));
    assert(!ClosePartyCoordinatorEncounter(
        groupId, 79u, instanceId, 1300u, "wrong_map", transition));
    assert(!ClosePartyCoordinatorEncounter(
        groupId, mapId, 173u, 1300u, "wrong_instance", transition));
    assert(!ClosePartyCoordinatorEncounter(
        900173u, mapId, instanceId, 1300u, "inactive", transition));
    assert(transition.kind == EncounterTransitionKind::None);

    // Closed exact encounter still retains its one reserved encounter Terminal.
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::Terminal) == EncounterTraceAdmission::Accepted);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::Terminal) == EncounterTraceAdmission::Suppressed);
    assert(otherMap->HasActiveEncounter());
    assert(otherInstance->HasActiveEncounter());
    assert(otherGroup->HasActiveEncounter());
}

void TestGetOrCreatePartyCoordinatorUsesExactShard()
{
    std::uint32_t const groupId = 900191u;
    std::uint32_t const otherGroupId = 900192u;
    std::uint32_t const mapId = 91u;
    std::uint32_t const otherMapId = 92u;
    std::uint32_t const instanceId = 191u;
    std::uint32_t const otherInstanceId = 192u;

    std::shared_ptr<PartyCoordinator> exact =
        GetOrCreatePartyCoordinator(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> sameShard =
        GetOrCreatePartyCoordinator(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherGroup =
        GetOrCreatePartyCoordinator(otherGroupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        GetOrCreatePartyCoordinator(groupId, otherMapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherInstance =
        GetOrCreatePartyCoordinator(groupId, mapId, otherInstanceId);

    assert(exact && sameShard && otherGroup && otherMap && otherInstance);
    assert(exact == sameShard);
    assert(exact != otherGroup);
    assert(exact != otherMap);
    assert(exact != otherInstance);
    assert(PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId) == exact);
    assert(!GetOrCreatePartyCoordinator(0u, mapId, instanceId));
    assert(!PartyCoordinatorRegistry::GetExisting(0u, mapId, instanceId));
}
void TestGetPartyCoordinatorEncounterViewUsesExactShard()
{
    std::uint32_t const groupId = 900181u;
    std::uint32_t const otherGroupId = 900182u;
    std::uint32_t const mapId = 81u;
    std::uint32_t const otherMapId = 82u;
    std::uint32_t const instanceId = 181u;
    std::uint32_t const otherInstanceId = 182u;
    Guid const memberGuid = 994041u;

    std::shared_ptr<PartyCoordinator> exact =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        PartyCoordinatorRegistry::GetOrCreate(groupId, otherMapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherInstance =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, otherInstanceId);
    std::shared_ptr<PartyCoordinator> otherGroup =
        PartyCoordinatorRegistry::GetOrCreate(otherGroupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> inactive =
        PartyCoordinatorRegistry::GetOrCreate(900183u, mapId, instanceId);
    assert(exact && otherMap && otherInstance && otherGroup && inactive);

    std::uint64_t const exactIncarnation =
        GetPartyCoordinatorIncarnationId(groupId, mapId, instanceId);
    std::uint64_t const otherMapIncarnation =
        GetPartyCoordinatorIncarnationId(groupId, otherMapId, instanceId);
    std::uint64_t const otherInstanceIncarnation =
        GetPartyCoordinatorIncarnationId(groupId, mapId, otherInstanceId);
    std::uint64_t const otherGroupIncarnation =
        GetPartyCoordinatorIncarnationId(otherGroupId, mapId, instanceId);
    std::uint64_t const inactiveIncarnation =
        GetPartyCoordinatorIncarnationId(900183u, mapId, instanceId);
    assert(exactIncarnation && otherMapIncarnation &&
        otherInstanceIncarnation && otherGroupIncarnation && inactiveIncarnation);
    assert(exactIncarnation != otherMapIncarnation);
    assert(exactIncarnation != otherInstanceIncarnation);
    assert(exactIncarnation != otherGroupIncarnation);
    assert(exactIncarnation != inactiveIncarnation);

    auto startEncounter = [memberGuid](std::shared_ptr<PartyCoordinator> const& coordinator,
                                       std::uint32_t snapshotGroup,
                                       std::uint32_t snapshotMap,
                                       std::uint32_t snapshotInstance)
    {
        PartySnapshot snapshot;
        snapshot.groupId = snapshotGroup;
        snapshot.mapId = snapshotMap;
        snapshot.instanceId = snapshotInstance;
        snapshot.epoch = 1u;
        PartyMemberSnapshot member;
        member.guid = memberGuid;
        member.online = true;
        member.alive = true;
        member.inCombat = true;
        snapshot.members.push_back(member);
        EncounterTransition const started =
            coordinator->ObserveEncounter(snapshot, 1000u, 30000u);
        assert(started.kind == EncounterTransitionKind::Started);
        return started.encounterId;
    };

    std::uint64_t const exactEncounter =
        startEncounter(exact, groupId, mapId, instanceId);
    startEncounter(otherMap, groupId, otherMapId, instanceId);
    startEncounter(otherInstance, groupId, mapId, otherInstanceId);
    startEncounter(otherGroup, otherGroupId, mapId, instanceId);

    PartyCoordinatorEncounterView view;
    view.encounterId = 999u;
    view.groupId = 999u;
    assert(GetPartyCoordinatorEncounterView(
        exactIncarnation, groupId, mapId, instanceId, 1250u, view));
    assert(view.encounterId == exactEncounter);
    assert(view.groupId == groupId);
    assert(view.mapId == mapId);
    assert(view.instanceId == instanceId);
    assert(view.elapsedMs == 250u);
    assert(view.active);

    // The correct token cannot be replayed against another Group/Map/instance,
    // even when the supplied shard key looks otherwise plausible.
    assert(!GetPartyCoordinatorEncounterView(
        otherMapIncarnation, groupId, mapId, instanceId, 1250u, view));
    assert(view.encounterId == 0u && view.groupId == 0u &&
           view.mapId == 0u && view.instanceId == 0u && view.elapsedMs == 0u &&
           !view.active);
    assert(!GetPartyCoordinatorEncounterView(
        exactIncarnation, otherGroupId, mapId, instanceId, 1250u, view));
    assert(view.encounterId == 0u);
    assert(!GetPartyCoordinatorEncounterView(
        exactIncarnation, groupId, otherMapId, instanceId, 1250u, view));
    assert(view.encounterId == 0u);
    assert(!GetPartyCoordinatorEncounterView(
        exactIncarnation, groupId, mapId, otherInstanceId, 1250u, view));
    assert(view.encounterId == 0u);

    // A token minted for an unregistered standalone object cannot impersonate
    // the exact registered shard.
    std::shared_ptr<PartyCoordinator> stale(new PartyCoordinator());
    assert(!GetPartyCoordinatorEncounterView(
        stale->GetIncarnationId(), groupId, mapId, instanceId, 1250u, view));
    assert(view.encounterId == 0u);

    // Inactive and missing shards fail closed and reset the complete output.
    assert(!GetPartyCoordinatorEncounterView(
        inactiveIncarnation, 900183u, mapId, instanceId, 1250u, view));
    assert(view.encounterId == 0u && view.groupId == 0u &&
           view.mapId == 0u && view.instanceId == 0u && view.elapsedMs == 0u &&
           !view.active);
    assert(!GetPartyCoordinatorEncounterView(
        exactIncarnation, 900184u, mapId, instanceId, 1250u, view));
    assert(view.encounterId == 0u);
    assert(!GetPartyCoordinatorEncounterView(
        exactIncarnation, 0u, mapId, instanceId, 1250u, view));
    assert(view.encounterId == 0u);
    assert(GetPartyCoordinatorIncarnationId(900184u, mapId, instanceId) == 0u);

    assert(exact->HasActiveEncounter());
    assert(otherMap->HasActiveEncounter());
    assert(otherInstance->HasActiveEncounter());
    assert(otherGroup->HasActiveEncounter());
}

void TestPartyCoordinatorIncarnationChangesAfterShardRecreation()
{
    std::uint32_t const groupId = 900194u;
    std::uint32_t const mapId = 94u;
    std::uint32_t const instanceId = 194u;
    Guid const memberGuid = 994044u;

    std::shared_ptr<PartyCoordinator> original =
        GetOrCreatePartyCoordinator(groupId, mapId, instanceId);
    assert(original);
    std::uint64_t const originalIncarnation =
        GetPartyCoordinatorIncarnationId(groupId, mapId, instanceId);
    assert(originalIncarnation != 0u);
    assert(originalIncarnation == original->GetIncarnationId());

    auto startEncounter = [memberGuid, groupId, mapId, instanceId](
        std::shared_ptr<PartyCoordinator> const& coordinator)
    {
        PartySnapshot snapshot;
        snapshot.groupId = groupId;
        snapshot.mapId = mapId;
        snapshot.instanceId = instanceId;
        snapshot.epoch = 1u;
        PartyMemberSnapshot member;
        member.guid = memberGuid;
        member.online = true;
        member.alive = true;
        member.inCombat = true;
        snapshot.members.push_back(member);
        EncounterTransition const started =
            coordinator->ObserveEncounter(snapshot, 1000u, 30000u);
        assert(started.kind == EncounterTransitionKind::Started);
        return started.encounterId;
    };

    std::uint64_t const originalEncounter = startEncounter(original);
    PartyCoordinatorEncounterView view;
    assert(GetPartyCoordinatorEncounterView(
        originalIncarnation, groupId, mapId, instanceId, 1100u, view));
    assert(view.encounterId == originalEncounter);

    // The registry holds weak references. Once its final owner disappears,
    // the same shard key may acquire a new Coordinator but never the old token.
    original.reset();
    assert(GetPartyCoordinatorIncarnationId(groupId, mapId, instanceId) == 0u);

    std::shared_ptr<PartyCoordinator> replacement =
        GetOrCreatePartyCoordinator(groupId, mapId, instanceId);
    assert(replacement);
    std::uint64_t const replacementIncarnation =
        GetPartyCoordinatorIncarnationId(groupId, mapId, instanceId);
    assert(replacementIncarnation != 0u);
    assert(replacementIncarnation != originalIncarnation);
    assert(replacementIncarnation == replacement->GetIncarnationId());

    std::uint64_t const replacementEncounter = startEncounter(replacement);
    assert(replacementEncounter != originalEncounter);
    assert(!GetPartyCoordinatorEncounterView(
        originalIncarnation, groupId, mapId, instanceId, 1100u, view));
    assert(view.encounterId == 0u && view.groupId == 0u &&
           view.mapId == 0u && view.instanceId == 0u && view.elapsedMs == 0u &&
           !view.active);
    assert(GetPartyCoordinatorEncounterView(
        replacementIncarnation, groupId, mapId, instanceId, 1100u, view));
    assert(view.encounterId == replacementEncounter);
}
void TestDecisionContextCapturesDetachedEncounterView()
{
    PartyCoordinator coordinator;
    PartySnapshot snapshot;
    snapshot.groupId = 900195u;
    snapshot.mapId = 95u;
    snapshot.instanceId = 195u;
    snapshot.epoch = 1u;
    PartyMemberSnapshot bot;
    bot.guid = 994055u;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.inCombat = true;
    snapshot.members.push_back(bot);
    EncounterTransition const started = coordinator.ObserveEncounter(snapshot, 1000u, 30000u);
    assert(started.kind == EncounterTransitionKind::Started && started.encounterId);
    DecisionContext const context(snapshot, bot, coordinator, 1250u);
    assert(context.encounter.active);
    assert(context.encounter.encounterId == started.encounterId);
    assert(context.encounter.groupId == snapshot.groupId);
    assert(context.encounter.mapId == snapshot.mapId);
    assert(context.encounter.instanceId == snapshot.instanceId);
    assert(context.encounter.elapsedMs == 250u);

    CoreCommandPointMovementIdentity const stopIdentity =
        context.GetCoreCommandPointMovementIdentity();
    assert(stopIdentity.encounterActive && stopIdentity.encounterId == started.encounterId);
    assert(stopIdentity.encounterMapId == snapshot.mapId);
    assert(stopIdentity.encounterInstanceId == snapshot.instanceId);
    CoreCommandMovePointIdentity const moveIdentity =
        context.GetCoreCommandMovePointIdentity(77u, 88u, 1.0f, 2.0f, 3.0f, 0.5f, 7.0f, 0.0f);
    assert(moveIdentity.encounterActive && moveIdentity.encounterId == started.encounterId);
    assert(moveIdentity.encounterMapId == snapshot.mapId);
    assert(moveIdentity.encounterInstanceId == snapshot.instanceId);

    EncounterTransition const ended = coordinator.CloseEncounter(1500u, "decision_context_capture_test");
    assert(ended.kind == EncounterTransitionKind::Ended);
    assert(!coordinator.HasActiveEncounter());
    // The value captured by this synchronous context is stable after Coordinator close.
    assert(context.encounter.active && context.encounter.encounterId == started.encounterId);
    assert(context.encounter.elapsedMs == 250u);
    CoreCommandPointMovementIdentity const retainedStopIdentity =
        context.GetCoreCommandPointMovementIdentity();
    assert(retainedStopIdentity.encounterActive && retainedStopIdentity.encounterId == started.encounterId);

    DecisionContext const inactiveContext(snapshot, bot, coordinator, 1600u);
    assert(!inactiveContext.encounter.active);
    assert(inactiveContext.encounter.encounterId == 0u);
    assert(inactiveContext.encounter.groupId == 0u);
    assert(inactiveContext.encounter.mapId == 0u);
    assert(inactiveContext.encounter.instanceId == 0u);
    assert(inactiveContext.encounter.elapsedMs == 0u);
    CoreCommandMovePointIdentity const inactiveMoveIdentity =
        inactiveContext.GetCoreCommandMovePointIdentity(78u, 89u, 4.0f, 5.0f, 6.0f, 0.5f, 7.0f, 0.0f);
    assert(!inactiveMoveIdentity.encounterActive && inactiveMoveIdentity.encounterId == 0u);
}

void TestObservePartyCoordinatorMemberStateChangesUsesExactShard()
{
    std::uint32_t const groupId = 900161u;
    std::uint32_t const otherGroupId = 900162u;
    std::uint32_t const mapId = 75u;
    std::uint32_t const otherMapId = 76u;
    std::uint32_t const instanceId = 161u;
    std::uint32_t const otherInstanceId = 162u;
    Guid const humanGuid = 994021u;

    std::shared_ptr<PartyCoordinator> exact =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        PartyCoordinatorRegistry::GetOrCreate(groupId, otherMapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherInstance =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, otherInstanceId);
    std::shared_ptr<PartyCoordinator> otherGroup =
        PartyCoordinatorRegistry::GetOrCreate(otherGroupId, mapId, instanceId);
    assert(exact && otherMap && otherInstance && otherGroup);

    auto makeSnapshot = [humanGuid](std::uint32_t snapshotGroup,
                                    std::uint32_t snapshotMap,
                                    std::uint32_t snapshotInstance)
    {
        PartySnapshot snapshot;
        snapshot.groupId = snapshotGroup;
        snapshot.mapId = snapshotMap;
        snapshot.instanceId = snapshotInstance;
        snapshot.epoch = 1u;
        PartyMemberSnapshot human;
        human.guid = humanGuid;
        human.online = true;
        human.alive = true;
        human.health = 100u;
        human.maxHealth = 100u;
        human.inCombat = true;
        snapshot.members.push_back(human);
        return snapshot;
    };
    PartySnapshot exactSnapshot = makeSnapshot(groupId, mapId, instanceId);
    PartySnapshot otherMapSnapshot = makeSnapshot(groupId, otherMapId, instanceId);
    PartySnapshot otherInstanceSnapshot = makeSnapshot(groupId, mapId, otherInstanceId);
    PartySnapshot otherGroupSnapshot = makeSnapshot(otherGroupId, mapId, instanceId);

    auto startAndPrime = [](std::shared_ptr<PartyCoordinator> const& coordinator,
                            PartySnapshot const& snapshot)
    {
        EncounterTransition const started =
            coordinator->ObserveEncounter(snapshot, 1000u, 30000u);
        assert(started.kind == EncounterTransitionKind::Started);
        assert(coordinator->ObserveNonBotPartyMemberStateChanges(snapshot).empty());
    };
    startAndPrime(exact, exactSnapshot);
    startAndPrime(otherMap, otherMapSnapshot);
    startAndPrime(otherInstance, otherInstanceSnapshot);
    startAndPrime(otherGroup, otherGroupSnapshot);

    // One wrapper call advances only the baseline in the exact addressed shard.
    exactSnapshot.members[0].health = 70u;
    std::vector<PartyMemberStateChange> changes;
    assert(ObservePartyCoordinatorMemberStateChanges(
        groupId, mapId, instanceId, exactSnapshot, changes));
    assert(changes.size() == 1u);
    assert(changes[0].memberGuid == humanGuid);
    assert(changes[0].healthBefore == 100u && changes[0].healthAfter == 70u);

    // Foreign coordinators retain their independent 100-HP baselines.
    otherMapSnapshot.members[0].health = 80u;
    otherInstanceSnapshot.members[0].health = 75u;
    otherGroupSnapshot.members[0].health = 65u;
    auto assertForeignBaseline = [humanGuid](
        std::shared_ptr<PartyCoordinator> const& coordinator,
        PartySnapshot const& snapshot, std::uint32_t expectedHealth)
    {
        std::vector<PartyMemberStateChange> foreignChanges =
            coordinator->ObserveNonBotPartyMemberStateChanges(snapshot);
        assert(foreignChanges.size() == 1u);
        assert(foreignChanges[0].memberGuid == humanGuid);
        assert(foreignChanges[0].healthBefore == 100u);
        assert(foreignChanges[0].healthAfter == expectedHealth);
    };
    assertForeignBaseline(otherMap, otherMapSnapshot, 80u);
    assertForeignBaseline(otherInstance, otherInstanceSnapshot, 75u);
    assertForeignBaseline(otherGroup, otherGroupSnapshot, 65u);

    // Wrong snapshot provenance and invalid epochs clear output but never touch the baseline.
    PartySnapshot wrongGroup = exactSnapshot;
    wrongGroup.groupId = otherGroupId;
    wrongGroup.members[0].health = 50u;
    assert(!ObservePartyCoordinatorMemberStateChanges(
        groupId, mapId, instanceId, wrongGroup, changes));
    assert(changes.empty());

    PartySnapshot wrongMap = exactSnapshot;
    wrongMap.mapId = otherMapId;
    wrongMap.members[0].health = 45u;
    assert(!ObservePartyCoordinatorMemberStateChanges(
        groupId, mapId, instanceId, wrongMap, changes));
    assert(changes.empty());

    PartySnapshot wrongInstance = exactSnapshot;
    wrongInstance.instanceId = otherInstanceId;
    wrongInstance.members[0].health = 40u;
    assert(!ObservePartyCoordinatorMemberStateChanges(
        groupId, mapId, instanceId, wrongInstance, changes));
    assert(changes.empty());

    PartySnapshot missingEpoch = exactSnapshot;
    missingEpoch.epoch = 0u;
    assert(!ObservePartyCoordinatorMemberStateChanges(
        groupId, mapId, instanceId, missingEpoch, changes));
    assert(!ObservePartyCoordinatorMemberStateChanges(
        0u, mapId, instanceId, exactSnapshot, changes));

    PartySnapshot missingShard = exactSnapshot;
    missingShard.groupId = 900163u;
    assert(!ObservePartyCoordinatorMemberStateChanges(
        900163u, mapId, instanceId, missingShard, changes));
    assert(changes.empty());

    // The exact baseline remained at 70 across every rejected sample.
    exactSnapshot.members[0].health = 55u;
    assert(ObservePartyCoordinatorMemberStateChanges(
        groupId, mapId, instanceId, exactSnapshot, changes));
    assert(changes.size() == 1u);
    assert(changes[0].healthBefore == 70u && changes[0].healthAfter == 55u);

    // A live shard without an active encounter is not sampled.
    std::uint32_t const inactiveGroup = 900164u;
    std::shared_ptr<PartyCoordinator> inactive =
        PartyCoordinatorRegistry::GetOrCreate(inactiveGroup, mapId, instanceId);
    PartySnapshot inactiveSnapshot = makeSnapshot(inactiveGroup, mapId, instanceId);
    changes.push_back(PartyMemberStateChange{});
    assert(!ObservePartyCoordinatorMemberStateChanges(
        inactiveGroup, mapId, instanceId, inactiveSnapshot, changes));
    assert(changes.empty());
    assert(inactive && !inactive->HasActiveEncounter());
}

void TestTryBeginPartyCoordinatorHeartbeatUsesExactShard()
{
    std::uint32_t const groupId = 900171u;
    std::uint32_t const otherGroupId = 900172u;
    std::uint32_t const mapId = 77u;
    std::uint32_t const otherMapId = 78u;
    std::uint32_t const instanceId = 171u;
    std::uint32_t const otherInstanceId = 172u;
    Guid const memberGuid = 994031u;

    std::shared_ptr<PartyCoordinator> exact =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        PartyCoordinatorRegistry::GetOrCreate(groupId, otherMapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherInstance =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, otherInstanceId);
    std::shared_ptr<PartyCoordinator> otherGroup =
        PartyCoordinatorRegistry::GetOrCreate(otherGroupId, mapId, instanceId);
    assert(exact && otherMap && otherInstance && otherGroup);

    auto makeSnapshot = [memberGuid](std::uint32_t snapshotGroup,
                                     std::uint32_t snapshotMap,
                                     std::uint32_t snapshotInstance)
    {
        PartySnapshot snapshot;
        snapshot.groupId = snapshotGroup;
        snapshot.mapId = snapshotMap;
        snapshot.instanceId = snapshotInstance;
        snapshot.epoch = 1u;
        PartyMemberSnapshot member;
        member.guid = memberGuid;
        member.online = true;
        member.alive = true;
        member.inCombat = true;
        snapshot.members.push_back(member);
        return snapshot;
    };
    PartySnapshot exactSnapshot = makeSnapshot(groupId, mapId, instanceId);
    PartySnapshot otherMapSnapshot = makeSnapshot(groupId, otherMapId, instanceId);
    PartySnapshot otherInstanceSnapshot = makeSnapshot(groupId, mapId, otherInstanceId);
    PartySnapshot otherGroupSnapshot = makeSnapshot(otherGroupId, mapId, instanceId);

    auto startEncounter = [](std::shared_ptr<PartyCoordinator> const& coordinator,
                              PartySnapshot const& snapshot)
    {
        EncounterTransition const started =
            coordinator->ObserveEncounter(snapshot, 1000u, 30000u);
        assert(started.kind == EncounterTransitionKind::Started);
    };
    startEncounter(exact, exactSnapshot);
    startEncounter(otherMap, otherMapSnapshot);
    startEncounter(otherInstance, otherInstanceSnapshot);
    startEncounter(otherGroup, otherGroupSnapshot);

    EncounterHeartbeat heartbeat;
    assert(TryBeginPartyCoordinatorHeartbeat(
        groupId, mapId, instanceId, exactSnapshot, 1000u, 2000u, heartbeat));
    assert(heartbeat.encounterId == exact->GetEncounterId());
    assert(heartbeat.sequence == 2u);
    assert(heartbeat.groupId == groupId);
    assert(heartbeat.mapId == mapId);
    assert(heartbeat.instanceId == instanceId);
    assert(heartbeat.elapsedMs == 0u);

    // The shared gate suppresses a duplicate from another Bot on the same shard.
    EncounterHeartbeat duplicate;
    assert(!TryBeginPartyCoordinatorHeartbeat(
        groupId, mapId, instanceId, exactSnapshot, 1000u, 2000u, duplicate));
    assert(duplicate.encounterId == 0u && duplicate.sequence == 0u);

    // The exact-shard wrapper did not consume heartbeat state in any foreign shard.
    assert(otherMap->TryBeginEncounterHeartbeat(1000u, 2000u, duplicate));
    assert(duplicate.sequence == 2u && duplicate.mapId == otherMapId);
    assert(otherInstance->TryBeginEncounterHeartbeat(1000u, 2000u, duplicate));
    assert(duplicate.sequence == 2u && duplicate.instanceId == otherInstanceId);
    assert(otherGroup->TryBeginEncounterHeartbeat(1000u, 2000u, duplicate));
    assert(duplicate.sequence == 2u && duplicate.groupId == otherGroupId);

    auto rejectedAndCleared = [&](std::uint32_t routeGroup,
                                  PartySnapshot const& snapshot)
    {
        heartbeat.encounterId = 987654u;
        heartbeat.sequence = 123u;
        assert(!TryBeginPartyCoordinatorHeartbeat(
            routeGroup, mapId, instanceId, snapshot, 3000u, 2000u, heartbeat));
        assert(heartbeat.encounterId == 0u && heartbeat.sequence == 0u);
    };

    PartySnapshot wrongGroup = exactSnapshot;
    wrongGroup.groupId = otherGroupId;
    rejectedAndCleared(groupId, wrongGroup);
    PartySnapshot wrongMap = exactSnapshot;
    wrongMap.mapId = otherMapId;
    rejectedAndCleared(groupId, wrongMap);
    PartySnapshot wrongInstance = exactSnapshot;
    wrongInstance.instanceId = otherInstanceId;
    rejectedAndCleared(groupId, wrongInstance);
    PartySnapshot missingEpoch = exactSnapshot;
    missingEpoch.epoch = 0u;
    rejectedAndCleared(groupId, missingEpoch);
    rejectedAndCleared(0u, exactSnapshot);

    PartySnapshot missingShard = makeSnapshot(900173u, mapId, instanceId);
    rejectedAndCleared(900173u, missingShard);

    // Rejected attempts above do not consume or advance the exact heartbeat gate.
    assert(TryBeginPartyCoordinatorHeartbeat(
        groupId, mapId, instanceId, exactSnapshot, 3000u, 2000u, heartbeat));
    assert(heartbeat.sequence == 3u);
    assert(heartbeat.elapsedMs == 2000u);

    // Interval validation remains delegated to the Coordinator's wrap-safe gate.
    assert(!TryBeginPartyCoordinatorHeartbeat(
        groupId, mapId, instanceId, exactSnapshot, 5000u, 0u, heartbeat));
    assert(heartbeat.encounterId == 0u && heartbeat.sequence == 0u);
    assert(!TryBeginPartyCoordinatorHeartbeat(
        groupId, mapId, instanceId, exactSnapshot, 5000u, 0x80000000u, heartbeat));
    assert(heartbeat.encounterId == 0u && heartbeat.sequence == 0u);

    std::uint32_t const inactiveGroup = 900174u;
    std::shared_ptr<PartyCoordinator> inactive =
        PartyCoordinatorRegistry::GetOrCreate(inactiveGroup, mapId, instanceId);
    PartySnapshot inactiveSnapshot = makeSnapshot(inactiveGroup, mapId, instanceId);
    assert(!TryBeginPartyCoordinatorHeartbeat(
        inactiveGroup, mapId, instanceId, inactiveSnapshot, 1000u, 2000u, heartbeat));
    assert(heartbeat.encounterId == 0u && heartbeat.sequence == 0u);
    assert(inactive && !inactive->HasActiveEncounter());
}

void TestTryAdmitPartyCoordinatorTraceEventUsesExactShardAndClosedTerminal()
{
    std::uint32_t const groupId = 900181u;
    std::uint32_t const otherGroupId = 900182u;
    std::uint32_t const mapId = 79u;
    std::uint32_t const otherMapId = 80u;
    std::uint32_t const instanceId = 181u;
    std::uint32_t const otherInstanceId = 182u;
    Guid const memberGuid = 994041u;

    std::shared_ptr<PartyCoordinator> exact =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        PartyCoordinatorRegistry::GetOrCreate(groupId, otherMapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherInstance =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, otherInstanceId);
    std::shared_ptr<PartyCoordinator> otherGroup =
        PartyCoordinatorRegistry::GetOrCreate(otherGroupId, mapId, instanceId);
    assert(exact && otherMap && otherInstance && otherGroup);

    auto startEncounter = [memberGuid](std::shared_ptr<PartyCoordinator> const& coordinator,
                                       std::uint32_t snapshotGroup,
                                       std::uint32_t snapshotMap,
                                       std::uint32_t snapshotInstance)
    {
        PartySnapshot snapshot;
        snapshot.groupId = snapshotGroup;
        snapshot.mapId = snapshotMap;
        snapshot.instanceId = snapshotInstance;
        snapshot.epoch = 1u;
        PartyMemberSnapshot member;
        member.guid = memberGuid;
        member.online = true;
        member.alive = true;
        member.inCombat = true;
        snapshot.members.push_back(member);
        EncounterTransition const started =
            coordinator->ObserveEncounter(snapshot, 1000u, 30000u);
        assert(started.kind == EncounterTransitionKind::Started);
        return started.encounterId;
    };
    std::uint64_t const exactEncounter =
        startEncounter(exact, groupId, mapId, instanceId);
    std::uint64_t const mapEncounter =
        startEncounter(otherMap, groupId, otherMapId, instanceId);
    std::uint64_t const instanceEncounter =
        startEncounter(otherInstance, groupId, mapId, otherInstanceId);
    std::uint64_t const groupEncounter =
        startEncounter(otherGroup, otherGroupId, mapId, instanceId);

    exact->ConfigureEncounterTraceBudget(1u, 1u);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::Detail) == EncounterTraceAdmission::Accepted);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::Detail) == EncounterTraceAdmission::EmitLimitMarker);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::Detail) == EncounterTraceAdmission::Suppressed);

    // Supplying the wrong shard key cannot consume another shard's budget.
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, mapEncounter,
        EncounterTraceEventClass::Detail) == EncounterTraceAdmission::Suppressed);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, 0u,
        EncounterTraceEventClass::Important) == EncounterTraceAdmission::Suppressed);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        0u, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::Important) == EncounterTraceAdmission::Suppressed);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        900183u, mapId, instanceId, 900184u,
        EncounterTraceEventClass::Important) == EncounterTraceAdmission::Suppressed);

    // Each foreign shard still has its own independent trace budget.
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, otherMapId, instanceId, mapEncounter,
        EncounterTraceEventClass::Detail) == EncounterTraceAdmission::Accepted);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, otherInstanceId, instanceEncounter,
        EncounterTraceEventClass::Detail) == EncounterTraceAdmission::Accepted);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        otherGroupId, mapId, instanceId, groupEncounter,
        EncounterTraceEventClass::Detail) == EncounterTraceAdmission::Accepted);

    // Terminal remains available once after close, even after detail budget exhaustion.
    EncounterTransition const ended = exact->CloseEncounter(2000u, "test_close");
    assert(ended.kind == EncounterTransitionKind::Ended);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::Terminal) == EncounterTraceAdmission::Accepted);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::Terminal) == EncounterTraceAdmission::Suppressed);
}

void TestNextPartyCoordinatorEncounterSequenceUsesExactShard()
{
    std::uint32_t const groupId = 900191u;
    std::uint32_t const otherGroupId = 900192u;
    std::uint32_t const mapId = 81u;
    std::uint32_t const otherMapId = 82u;
    std::uint32_t const instanceId = 191u;
    std::uint32_t const otherInstanceId = 192u;
    Guid const memberGuid = 994051u;

    std::shared_ptr<PartyCoordinator> exact =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherMap =
        PartyCoordinatorRegistry::GetOrCreate(groupId, otherMapId, instanceId);
    std::shared_ptr<PartyCoordinator> otherInstance =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, otherInstanceId);
    std::shared_ptr<PartyCoordinator> otherGroup =
        PartyCoordinatorRegistry::GetOrCreate(otherGroupId, mapId, instanceId);
    assert(exact && otherMap && otherInstance && otherGroup);
    exact->ConfigureEncounterTraceBudget(10u, 2u);

    auto startEncounter = [memberGuid](std::shared_ptr<PartyCoordinator> const& coordinator,
                                       std::uint32_t snapshotGroup,
                                       std::uint32_t snapshotMap,
                                       std::uint32_t snapshotInstance)
    {
        PartySnapshot snapshot;
        snapshot.groupId = snapshotGroup;
        snapshot.mapId = snapshotMap;
        snapshot.instanceId = snapshotInstance;
        snapshot.epoch = 1u;
        PartyMemberSnapshot member;
        member.guid = memberGuid;
        member.online = true;
        member.alive = true;
        member.inCombat = true;
        snapshot.members.push_back(member);
        EncounterTransition const started =
            coordinator->ObserveEncounter(snapshot, 1000u, 30000u);
        assert(started.kind == EncounterTransitionKind::Started);
        return started.encounterId;
    };

    std::uint64_t const exactEncounter =
        startEncounter(exact, groupId, mapId, instanceId);
    std::uint64_t const mapEncounter =
        startEncounter(otherMap, groupId, otherMapId, instanceId);
    std::uint64_t const instanceEncounter =
        startEncounter(otherInstance, groupId, mapId, otherInstanceId);
    std::uint64_t const groupEncounter =
        startEncounter(otherGroup, otherGroupId, mapId, instanceId);

    // The exact active shard advances from its encounter-start sequence only.
    assert(NextPartyCoordinatorEncounterSequence(
        groupId, mapId, instanceId, exactEncounter, EncounterTraceEventClass::Important) == 2u);
    assert(NextPartyCoordinatorEncounterSequence(
        groupId, mapId, instanceId, exactEncounter, EncounterTraceEventClass::Important) == 3u);

    // An exact but stale EncounterId, invalid Group, or missing shard fails closed.
    assert(NextPartyCoordinatorEncounterSequence(
        groupId, mapId, instanceId, exactEncounter + 1u, EncounterTraceEventClass::Important) == 0u);
    assert(NextPartyCoordinatorEncounterSequence(
        0u, mapId, instanceId, exactEncounter, EncounterTraceEventClass::Important) == 0u);
    assert(NextPartyCoordinatorEncounterSequence(
        900193u, mapId, instanceId, 900194u, EncounterTraceEventClass::Important) == 0u);

    // A mismatched routing key may resolve another live shard, but cannot spend its sequence.
    assert(NextPartyCoordinatorEncounterSequence(
        groupId, otherMapId, instanceId, exactEncounter, EncounterTraceEventClass::Important) == 0u);
    assert(NextPartyCoordinatorEncounterSequence(
        groupId, mapId, otherInstanceId, exactEncounter, EncounterTraceEventClass::Important) == 0u);
    assert(NextPartyCoordinatorEncounterSequence(
        otherGroupId, mapId, instanceId, exactEncounter, EncounterTraceEventClass::Important) == 0u);

    // Rejected requests did not consume any of the four independent sequences.
    assert(NextPartyCoordinatorEncounterSequence(
        groupId, mapId, instanceId, exactEncounter, EncounterTraceEventClass::Important) == 4u);
    assert(NextPartyCoordinatorEncounterSequence(
        groupId, otherMapId, instanceId, mapEncounter, EncounterTraceEventClass::Important) == 2u);
    assert(NextPartyCoordinatorEncounterSequence(
        groupId, mapId, otherInstanceId, instanceEncounter, EncounterTraceEventClass::Important) == 2u);
    assert(NextPartyCoordinatorEncounterSequence(
        otherGroupId, mapId, instanceId, groupEncounter, EncounterTraceEventClass::Important) == 2u);

    EncounterTransition const ended = exact->CloseEncounter(2000u, "test_close");
    assert(ended.kind == EncounterTransitionKind::Ended);
    assert(NextPartyCoordinatorEncounterSequence(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::Important) == 0u);

    // Multiple Core Spell finishes may follow encounter close. They receive
    // separately bounded sequences and do not consume the encounter Terminal.
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::ActionTerminal) == EncounterTraceAdmission::Accepted);
    assert(NextPartyCoordinatorEncounterSequence(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::ActionTerminal) == 6u);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::ActionTerminal) == EncounterTraceAdmission::Accepted);
    assert(NextPartyCoordinatorEncounterSequence(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::ActionTerminal) == 7u);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::ActionTerminal) == EncounterTraceAdmission::Suppressed);
    assert(NextPartyCoordinatorEncounterSequence(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::ActionTerminal) == 0u);

    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::Terminal) == EncounterTraceAdmission::Accepted);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::Terminal) == EncounterTraceAdmission::Suppressed);

    std::uint64_t const nextEncounter = startEncounter(exact, groupId, mapId, instanceId);
    assert(nextEncounter != exactEncounter);
    assert(TryAdmitPartyCoordinatorTraceEvent(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::ActionTerminal) == EncounterTraceAdmission::Suppressed);
    assert(NextPartyCoordinatorEncounterSequence(
        groupId, mapId, instanceId, exactEncounter,
        EncounterTraceEventClass::ActionTerminal) == 0u);
    assert(NextPartyCoordinatorEncounterSequence(
        groupId, mapId, instanceId, nextEncounter,
        EncounterTraceEventClass::Important) == 2u);
}

void TestHealReservationRosterReconciliationRemovesDepartedTargetsAndOwners()
{
    PartyCoordinator coordinator;
    Guid const currentOwner = 901;
    Guid const currentTarget = 902;
    Guid const unrelatedCurrentTarget = 903;
    Guid const departedTarget = 904;
    Guid const departedOwner = 905;
    std::vector<Guid> const currentMembers = {
        currentOwner, currentTarget, unrelatedCurrentTarget
    };

    Reservation validHeal;
    validHeal.type = ReservationType::Heal;
    validHeal.targetGuid = currentTarget;
    validHeal.ownerGuid = currentOwner;
    validHeal.expiresAtMs = 5000;
    validHeal.amount = 25;
    validHeal.spellId = 2050;
    validHeal.actionId = coordinator.NextActionId();

    Reservation departedTargetHeal = validHeal;
    departedTargetHeal.targetGuid = departedTarget;
    departedTargetHeal.actionId = coordinator.NextActionId();

    Reservation departedOwnerHeal = validHeal;
    departedOwnerHeal.ownerGuid = departedOwner;
    departedOwnerHeal.actionId = coordinator.NextActionId();

    Reservation departedTargetAndOwnerHeal = validHeal;
    departedTargetAndOwnerHeal.targetGuid = departedTarget;
    departedTargetAndOwnerHeal.ownerGuid = departedOwner;
    departedTargetAndOwnerHeal.amount = 31;
    departedTargetAndOwnerHeal.actionId = coordinator.NextActionId();

    Reservation nonHealReservation;
    nonHealReservation.type = ReservationType::Target;
    nonHealReservation.targetGuid = departedTarget;
    nonHealReservation.ownerGuid = currentOwner;
    nonHealReservation.expiresAtMs = 5000;

    assert(validHeal.actionId && departedTargetHeal.actionId &&
        departedOwnerHeal.actionId && departedTargetAndOwnerHeal.actionId);
    assert(coordinator.TryReserve(validHeal, 1000));
    assert(coordinator.TryReserve(departedTargetHeal, 1000));
    assert(coordinator.TryReserve(departedOwnerHeal, 1000));
    assert(coordinator.TryReserve(departedTargetAndOwnerHeal, 1000));
    assert(coordinator.TryReserve(nonHealReservation, 1000));
    assert(coordinator.GetReservations().size() == 5);

    assert(coordinator.ReconcileHealReservationsForMembers(currentMembers));
    auto const reconciled = coordinator.GetReservations();
    assert(reconciled.size() == 2);
    assert(std::any_of(reconciled.begin(), reconciled.end(),
        [validHeal](Reservation const& row)
        {
            return row.type == ReservationType::Heal &&
                row.actionId == validHeal.actionId &&
                row.targetGuid == validHeal.targetGuid &&
                row.ownerGuid == validHeal.ownerGuid;
        }));
    assert(std::none_of(reconciled.begin(), reconciled.end(),
        [departedTarget, departedOwner](Reservation const& row)
        {
            return row.type == ReservationType::Heal &&
                (row.targetGuid == departedTarget ||
                 row.ownerGuid == departedOwner);
        }));
    assert(std::any_of(reconciled.begin(), reconciled.end(),
        [departedTarget](Reservation const& row)
        {
            return row.type == ReservationType::Target &&
                row.targetGuid == departedTarget;
        }));

    assert(!coordinator.ReconcileHealReservationsForMembers(currentMembers));
    assert(!coordinator.ReconcileHealReservationsForMembers(
        std::vector<Guid>()));
    assert(coordinator.GetReservations().size() == 2);
}

void TestHealReservationTimeoutPrunesPerOwnerAndHandlesClockWrap()
{
    PartyCoordinator coordinator;
    Guid const targetGuid = 790;
    Guid const unrelatedTargetGuid = 791;

    Reservation first;
    first.type = ReservationType::Heal;
    first.targetGuid = targetGuid;
    first.ownerGuid = 901;
    first.expiresAtMs = 1500;
    first.amount = 35;
    first.spellId = 2050;
    first.actionId = coordinator.NextActionId();
    Reservation second = first;
    second.ownerGuid = 902;
    second.expiresAtMs = 2500;
    second.amount = 45;
    second.actionId = coordinator.NextActionId();
    Reservation unrelated = first;
    unrelated.targetGuid = unrelatedTargetGuid;
    unrelated.ownerGuid = 901;
    unrelated.expiresAtMs = 5000;
    unrelated.amount = 21;
    unrelated.actionId = coordinator.NextActionId();

    assert(first.actionId && second.actionId && unrelated.actionId);
    assert(coordinator.TryReserve(first, 1000));
    assert(coordinator.TryReserve(second, 1000));
    assert(coordinator.TryReserve(unrelated, 1000));
    assert(coordinator.GetReservedAmount(ReservationType::Heal, targetGuid, 0, 1499) == 80);

    // Reservations expire independently per owner: the earlier deadline
    // drops only the first healer's amount, not its peer or another target.
    assert(coordinator.GetReservedAmount(ReservationType::Heal, targetGuid, 0, 1500) == 45);
    assert(coordinator.GetReservations().size() == 2);
    assert(coordinator.GetReservedAmount(
        ReservationType::Heal, unrelatedTargetGuid, 0, 1500) == 21);
    assert(coordinator.GetReservedAmount(ReservationType::Heal, targetGuid, 0, 2499) == 45);

    // The final owner expires inclusively at its deadline and a successor can
    // claim the now-unreserved target without touching the unrelated target.
    assert(coordinator.GetReservedAmount(ReservationType::Heal, targetGuid, 0, 2500) == 0);
    assert(coordinator.GetReservations().size() == 1);
    Reservation successor = first;
    successor.ownerGuid = 903;
    successor.expiresAtMs = 5000;
    successor.amount = 17;
    successor.actionId = coordinator.NextActionId();
    assert(coordinator.TryReserve(successor, 2500));
    assert(coordinator.GetReservedAmount(ReservationType::Heal, targetGuid, 0, 2500) == 17);
    assert(coordinator.GetReservedAmount(
        ReservationType::Heal, unrelatedTargetGuid, 0, 2500) == 21);

    // Core's uint32 millisecond clock wraps. A short future deadline across
    // UINT32_MAX remains live before wrap and expires exactly at the deadline.
    PartyCoordinator wrapped;
    std::uint32_t const beforeWrap = 0xfffffff0u;
    Reservation wrapHeal = first;
    wrapHeal.targetGuid = targetGuid + 1;
    wrapHeal.ownerGuid = 904;
    wrapHeal.expiresAtMs = 0x00000010u;
    wrapHeal.amount = 11;
    wrapHeal.actionId = wrapped.NextActionId();
    assert(wrapped.TryReserve(wrapHeal, beforeWrap));
    assert(wrapped.GetReservedAmount(
        ReservationType::Heal, wrapHeal.targetGuid, 0, 0xffffffffu) == 11);
    assert(wrapped.GetReservedAmount(
        ReservationType::Heal, wrapHeal.targetGuid, 0, 0x00000010u) == 0);
    assert(wrapped.GetReservations().empty());
}

void TestHealReservationsAggregateAcrossBotsAndReleaseOnlyExactCast()
{
    auto coordinator = std::make_shared<PartyCoordinator>();
    Guid const targetGuid = 700;
    Guid const healerGuid = 701;
    Guid const otherHealerGuid = 702;

    Reservation first;
    first.type = ReservationType::Heal;
    first.targetGuid = targetGuid;
    first.ownerGuid = healerGuid;
    first.expiresAtMs = 5000;
    first.amount = 450;
    first.spellId = 2050;
    first.actionId = coordinator->NextActionId();
    assert(first.actionId && coordinator->TryReserve(first, 1000));

    Reservation other = first;
    other.ownerGuid = otherHealerGuid;
    other.amount = 300;
    other.actionId = coordinator->NextActionId();
    assert(coordinator->TryReserve(other, 1000));
    assert(coordinator->GetReservedAmount(
        ReservationType::Heal, targetGuid, 0, 1100) == 750);

    Reservation successor = first;
    successor.amount = 125;
    successor.spellId = 2052;
    successor.actionId = coordinator->NextActionId();
    assert(successor.actionId != first.actionId);
    assert(coordinator->TryReserve(successor, 1200));
    assert(coordinator->GetReservedAmount(
        ReservationType::Heal, targetGuid, 0, 1200) == 425);

    HealReservationTerminalListener listener(healerGuid, coordinator);
    CoreSpellTerminalEvent terminal;
    terminal.actionId = first.actionId;
    terminal.encounterId = 0;
    terminal.targetGuid = targetGuid;
    terminal.spellId = first.spellId;
    terminal.status = CoreSpellTerminalStatus::Interrupted;
    listener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetReservedAmount(
        ReservationType::Heal, targetGuid, 0, 1200) == 425);

    terminal.actionId = successor.actionId;
    terminal.spellId = first.spellId;
    listener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetReservedAmount(
        ReservationType::Heal, targetGuid, 0, 1200) == 425);

    terminal.spellId = successor.spellId;
    terminal.targetGuid = targetGuid + 1;
    listener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetReservedAmount(
        ReservationType::Heal, targetGuid, 0, 1200) == 425);

    terminal.targetGuid = targetGuid;
    terminal.encounterId = 1;
    listener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetReservedAmount(
        ReservationType::Heal, targetGuid, 0, 1200) == 425);

    terminal.encounterId = 0;
    listener.OnCoreSpellTerminal(terminal);
    assert(coordinator->GetReservedAmount(
        ReservationType::Heal, targetGuid, 0, 1200) == 300);

    Reservation huge = other;
    huge.targetGuid = targetGuid + 2;
    huge.amount = std::numeric_limits<std::uint32_t>::max();
    huge.actionId = coordinator->NextActionId();
    assert(coordinator->TryReserve(huge, 1300));
    Reservation overflow = huge;
    overflow.ownerGuid = otherHealerGuid + 1;
    overflow.amount = 1;
    overflow.actionId = coordinator->NextActionId();
    assert(coordinator->TryReserve(overflow, 1300));
    assert(coordinator->GetReservedAmount(
        ReservationType::Heal, targetGuid + 2, 0, 1300) ==
        std::numeric_limits<std::uint32_t>::max());
}

void TestPriestHealReservationStartRollbackAndTerminalRelease()
{
    Fixture successful;
    successful.bot.classId = PriestDirectHealAction::PriestClassId;
    successful.bot.roleId = static_cast<std::uint8_t>(PartyRole::Healer);
    successful.bot.isPlayerBot = true;
    successful.bot.power = 500;
    successful.bot.directHealSpells = {{2050, 120, 25}};
    successful.snapshot.groupIdentity.coreGroupId = successful.snapshot.groupId;
    successful.snapshot.groupIdentity.generation = 7301u;
    PartyMemberSnapshot target;
    target.guid = 22;
    target.roleId = static_cast<std::uint8_t>(PartyRole::Tank);
    target.health = 30;
    target.maxHealth = 100;
    target.online = true;
    target.alive = true;
    target.isMainTank = true;
    target.mapId = successful.snapshot.mapId;
    target.instanceId = successful.snapshot.instanceId;
    successful.snapshot.members.push_back(target);

    MockDirectHealRuntime successRuntime;
    successRuntime.coordinator = &successful.coordinator;
    successRuntime.otherOwnerGuid = 33;
    Reservation other;
    other.type = ReservationType::Heal;
    other.targetGuid = 22;
    other.ownerGuid = 33;
    other.expiresAtMs = 10000;
    other.amount = 20;
    other.spellId = 2050;
    other.actionId = successful.coordinator.NextActionId();
    assert(successful.coordinator.TryReserve(other, 1000));

    GroupRaid::AuthorizedAssignment successfulHealAssignment;
    std::shared_ptr<GroupRaid::GroupRaidAssignmentAuthority> successfulHealAuthority;
    assert(PublishDirectHealAssignmentFixture(
        successful, 22u, 2050u, 7301u, 7301u, 1u, 1000u,
        successfulHealAuthority, successfulHealAssignment));
    DecisionContext successContext(
        successful.snapshot, successful.bot, successful.coordinator, 1000,
        nullptr, nullptr, nullptr, nullptr, &successRuntime);
    CoreCommandDirectHealIdentity const directHealIdentity =
        successContext.GetCoreCommandDirectHealIdentity(22, 2050u);
    assert(directHealIdentity.actor.actor.guid == successful.bot.guid);
    assert(directHealIdentity.actor.groupId == successful.snapshot.groupId);
    assert(directHealIdentity.actor.groupLifetimeGeneration ==
        successful.snapshot.groupIdentity.generation);
    assert(directHealIdentity.recipient.guid == 22);
    assert(directHealIdentity.recipient.groupId == successful.snapshot.groupId);
    assert(directHealIdentity.recipient.mapId == successful.snapshot.mapId);
    assert(directHealIdentity.recipient.instanceId == successful.snapshot.instanceId);
    assert(directHealIdentity.spellId == 2050u);

    PartySnapshot invalidGroupSnapshot = successful.snapshot;
    invalidGroupSnapshot.groupIdentity.generation = 0;
    DecisionContext invalidGroupContext(
        invalidGroupSnapshot, successful.bot, successful.coordinator, 1000);
    CoreCommandDirectHealIdentity const invalidDirectHealIdentity =
        invalidGroupContext.GetCoreCommandDirectHealIdentity(22, 2050u);
    assert(!invalidDirectHealIdentity.actor.groupId);
    assert(!invalidDirectHealIdentity.actor.groupLifetimeGeneration);
    assert(!invalidDirectHealIdentity.recipient.guid);
    assert(!invalidDirectHealIdentity.spellId);

    ActionCandidate candidate = Candidate(
        "core_priest_direct_heal", 80.0f, ActionChannel::GlobalCooldown);
    candidate.targetGuid = 22;
    candidate.spellId = 2050;
    candidate.actionId = successful.coordinator.NextActionId();

    PriestDirectHealAction action;
    std::string reason;
    assert(action.IsPossible(successContext, candidate, reason));
    assert(action.IsUseful(successContext, candidate, reason));
    ActionExecutionResult started = action.ExecuteDetailed(successContext, candidate);
    assert(started.result == ActionResult::Success);
    assert(started.reason == "priest_direct_heal_core_cast_started");
    assert(successRuntime.observedOwnReservation == 50);
    assert(successRuntime.observedActionId == candidate.actionId);
    assert(successRuntime.lastStartIdentity.IsValid());
    assert(successRuntime.lastStartIdentity.command.actor.actor.guid == successful.bot.guid);
    assert(successRuntime.lastStartIdentity.group == successful.snapshot.groupIdentity);
    assert(successRuntime.lastStartIdentity.membership == successful.snapshot.groupRoster.membership);
    assert(successRuntime.lastStartIdentity.assignmentId == successfulHealAssignment.lifecycle.id);
    assert(successRuntime.lastStartIdentity.assignmentGeneration == successfulHealAssignment.lifecycle.generation);
    assert(successRuntime.lastStartIdentity.ownerBinding.value == 1u);
    assert(successRuntime.lastStartIdentity.ownerGuid == successful.bot.guid);
    assert(successRuntime.lastStartIdentity.actionId == candidate.actionId);
    assert(successRuntime.lastIdentity.actor.actor.guid == successful.bot.guid);
    assert(successRuntime.lastIdentity.actor.groupId == successful.snapshot.groupId);
    assert(successRuntime.lastIdentity.actor.groupLifetimeGeneration ==
        successful.snapshot.groupIdentity.generation);
    assert(successRuntime.lastIdentity.recipient.guid == 22);
    assert(successRuntime.lastIdentity.recipient.groupId == successful.snapshot.groupId);
    assert(successRuntime.lastIdentity.recipient.mapId == successful.snapshot.mapId);
    assert(successRuntime.lastIdentity.recipient.instanceId == successful.snapshot.instanceId);
    assert(successRuntime.lastIdentity.spellId == 2050u);
    assert(successful.coordinator.GetReservedAmount(
        ReservationType::Heal, 22, 0, 1000) == 70);

    std::shared_ptr<PartyCoordinator> coordinator(
        &successful.coordinator, [](PartyCoordinator*) {});
    HealReservationTerminalListener listener(11, coordinator);
    CoreSpellTerminalEvent terminal;
    terminal.actionId = candidate.actionId;
    terminal.encounterId = 0;
    terminal.targetGuid = candidate.targetGuid;
    terminal.spellId = candidate.spellId;
    terminal.status = CoreSpellTerminalStatus::Succeeded;
    listener.OnCoreSpellTerminal(terminal);
    assert(successful.coordinator.GetReservedAmount(
        ReservationType::Heal, 22, 0, 1000) == 20);

    // Every Core terminal status releases only this action's exact heal row.
    // The other healer's reservation is preserved, including on duplicate delivery.
    CoreSpellTerminalStatus const terminalStatuses[] = {
        CoreSpellTerminalStatus::Failed,
        CoreSpellTerminalStatus::Interrupted
    };
    for (CoreSpellTerminalStatus status : terminalStatuses)
    {
        Reservation pendingHeal;
        pendingHeal.type = ReservationType::Heal;
        pendingHeal.targetGuid = 22;
        pendingHeal.ownerGuid = 11;
        pendingHeal.expiresAtMs = 10000;
        pendingHeal.amount = 50;
        pendingHeal.spellId = 2050;
        pendingHeal.actionId = successful.coordinator.NextActionId();
        assert(pendingHeal.actionId);
        assert(successful.coordinator.TryReserve(pendingHeal, 1100));
        assert(successful.coordinator.GetReservedAmount(
            ReservationType::Heal, 22, 0, 1200) == 70);

        CoreSpellTerminalEvent retryTerminal = terminal;
        retryTerminal.actionId = pendingHeal.actionId;
        retryTerminal.status = status;
        listener.OnCoreSpellTerminal(retryTerminal);
        assert(successful.coordinator.GetReservedAmount(
            ReservationType::Heal, 22, 0, 1200) == 20);
        listener.OnCoreSpellTerminal(retryTerminal);
        assert(successful.coordinator.GetReservedAmount(
            ReservationType::Heal, 22, 0, 1200) == 20);
    }

    Fixture failed;
    failed.bot.classId = PriestDirectHealAction::PriestClassId;
    failed.bot.roleId = static_cast<std::uint8_t>(PartyRole::Healer);
    failed.bot.isPlayerBot = true;
    failed.bot.power = 500;
    failed.bot.directHealSpells = {{2050, 120, 25}};
    failed.snapshot.groupIdentity.coreGroupId = failed.snapshot.groupId;
    failed.snapshot.groupIdentity.generation = 7302u;
    target.guid = 22;
    target.health = 30;
    target.maxHealth = 100;
    failed.snapshot.members.push_back(target);
    MockDirectHealRuntime failRuntime;
    failRuntime.coordinator = &failed.coordinator;
    failRuntime.otherOwnerGuid = 33;
    failRuntime.startSucceeds = false;
    other.actionId = failed.coordinator.NextActionId();
    assert(failed.coordinator.TryReserve(other, 1000));
    GroupRaid::AuthorizedAssignment failedHealAssignment;
    std::shared_ptr<GroupRaid::GroupRaidAssignmentAuthority> failedHealAuthority;
    assert(PublishDirectHealAssignmentFixture(
        failed, 22u, 2050u, 7302u, 7302u, 1u, 1000u,
        failedHealAuthority, failedHealAssignment));
    DecisionContext failedContext(
        failed.snapshot, failed.bot, failed.coordinator, 1000,
        nullptr, nullptr, nullptr, nullptr, &failRuntime);
    candidate.actionId = failed.coordinator.NextActionId();
    ActionExecutionResult rejected = action.ExecuteDetailed(failedContext, candidate);
    assert(rejected.result == ActionResult::Impossible);
    assert(rejected.reason == "priest_direct_heal_core_cast_rejected");
    assert(failRuntime.observedOwnReservation == 50);
    assert(failRuntime.observedActionId == candidate.actionId);
    assert(failRuntime.lastStartIdentity.assignmentId == failedHealAssignment.lifecycle.id);
    assert(failRuntime.lastStartIdentity.actionId == candidate.actionId);
    GroupRaid::AuthorizedAssignment failedHealAfterRollback;
    assert(failedHealAuthority->CopyAssignment(
        failedHealAssignment.lifecycle.id, failedHealAfterRollback));
    assert(failedHealAfterRollback.lifecycle.state == GroupRaid::AssignmentState::InFlight);
    assert(!failedHealAfterRollback.lifecycle.executionActionId);
    assert(failedHealAfterRollback.lifecycle.lastCoreActionId == candidate.actionId);
    assert(failedHealAfterRollback.lifecycle.lastCoreActionOutcome ==
        GroupRaid::CoreActionOutcome::Rejected);
    assert(failRuntime.lastIdentity.actor.groupLifetimeGeneration ==
        failed.snapshot.groupIdentity.generation);
    assert(failRuntime.lastIdentity.recipient.guid == candidate.targetGuid);
    assert(failRuntime.lastIdentity.spellId == candidate.spellId);
    assert(failed.coordinator.GetReservedAmount(
        ReservationType::Heal, 22, 0, 1000) == 20);
}

void TestPriestDirectHealReservationSubtractsIncomingForecasts()
{
    Fixture f;
    f.bot.classId = PriestDirectHealAction::PriestClassId;
    f.bot.roleId = static_cast<std::uint8_t>(PartyRole::Healer);
    f.bot.isPlayerBot = true;
    f.bot.power = 500;
    f.bot.directHealSpells = {{2050, 120, 25}};
    f.snapshot.groupIdentity.coreGroupId = f.snapshot.groupId;
    f.snapshot.groupIdentity.generation = 7303u;

    PartyMemberSnapshot target;
    target.guid = 22;
    target.roleId = static_cast<std::uint8_t>(PartyRole::Tank);
    target.health = 30;
    target.maxHealth = 100;
    target.online = true;
    target.alive = true;
    target.isMainTank = true;
    target.mapId = f.snapshot.mapId;
    target.instanceId = f.snapshot.instanceId;
    target.periodicHealRemainingAmount = 10;
    target.allSchoolAbsorbRemainingAmount = 5;
    f.snapshot.members.push_back(target);

    PartyMemberSnapshot humanCaster;
    humanCaster.guid = 44;
    humanCaster.roleId = static_cast<std::uint8_t>(PartyRole::Unknown);
    humanCaster.health = 100;
    humanCaster.maxHealth = 100;
    humanCaster.online = true;
    humanCaster.alive = true;
    humanCaster.mapId = f.snapshot.mapId;
    humanCaster.instanceId = f.snapshot.instanceId;
    humanCaster.currentSpellTargetGuid = target.guid;
    humanCaster.currentSpellHealingAmount = 10;
    f.snapshot.members.push_back(humanCaster);

    Reservation other;
    other.type = ReservationType::Heal;
    other.targetGuid = target.guid;
    other.ownerGuid = 33;
    other.expiresAtMs = 10000;
    other.amount = 20;
    other.spellId = 2050;
    other.actionId = f.coordinator.NextActionId();
    assert(f.coordinator.TryReserve(other, 1000));

    MockDirectHealRuntime runtime;
    runtime.coordinator = &f.coordinator;
    runtime.otherOwnerGuid = other.ownerGuid;
    GroupRaid::AuthorizedAssignment healAssignment;
    std::shared_ptr<GroupRaid::GroupRaidAssignmentAuthority> healAuthority;
    assert(PublishDirectHealAssignmentFixture(
        f, target.guid, 2050u, 7303u, 7303u, 1u, 1000u,
        healAuthority, healAssignment));
    DecisionContext context(
        f.snapshot, f.bot, f.coordinator, 1000,
        nullptr, nullptr, nullptr, nullptr, &runtime);
    ActionCandidate candidate = Candidate(
        "core_priest_direct_heal", 80.0f, ActionChannel::GlobalCooldown);
    candidate.targetGuid = target.guid;
    candidate.spellId = 2050;
    candidate.actionId = f.coordinator.NextActionId();

    PriestDirectHealAction action;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));
    ActionExecutionResult started = action.ExecuteDetailed(context, candidate);
    assert(started.result == ActionResult::Success);
    assert(runtime.lastIdentity.actor.groupLifetimeGeneration ==
        f.snapshot.groupIdentity.generation);
    assert(runtime.lastIdentity.recipient.guid == target.guid);
    assert(runtime.lastIdentity.spellId == candidate.spellId);
    assert(runtime.observedOwnReservation == 25);
    assert(f.coordinator.GetReservedAmount(
        ReservationType::Heal, target.guid, 0, 1000) == 45);

    // Once the forecast and reservations cover the remaining deficit, the
    // action becomes useless and cannot create another Heal reservation.
    f.snapshot.members[0].periodicHealRemainingAmount = 40;
    f.snapshot.members[0].allSchoolAbsorbRemainingAmount = 15;
    f.snapshot.members[1].currentSpellHealingAmount = 10;
    // Keep the test's original second reservation and the Bot's own reservation:
    // the aggregate now covers 70 missing health exactly.
    assert(!action.IsUseful(context, candidate, reason));
}

void TestClosingEncounterClearsInFlightHealAndThreatReservations()
{
    auto coordinator = std::make_shared<PartyCoordinator>();
    PartySnapshot snapshot;
    snapshot.groupId = 72;
    snapshot.mapId = 33;
    snapshot.instanceId = 102;
    snapshot.epoch = 1;
    PartyMemberSnapshot member;
    member.guid = 52;
    member.online = true;
    member.alive = true;
    member.inCombat = true;
    snapshot.members.push_back(member);
    EncounterTransition started = coordinator->ObserveEncounter(snapshot, 1000, 30000);
    assert(started.kind == EncounterTransitionKind::Started);
    std::uint64_t const closedEncounterId = started.encounterId;

    Guid const targetGuid = 700;
    Guid const otherTargetGuid = 701;
    Reservation firstHeal;
    firstHeal.type = ReservationType::Heal;
    firstHeal.targetGuid = targetGuid;
    firstHeal.ownerGuid = 52;
    firstHeal.expiresAtMs = 10000;
    firstHeal.amount = 35;
    firstHeal.spellId = 2050;
    firstHeal.actionId = coordinator->NextActionId();

    Reservation secondHeal = firstHeal;
    secondHeal.ownerGuid = 53;
    secondHeal.amount = 45;
    secondHeal.actionId = coordinator->NextActionId();

    Reservation otherTargetHeal = firstHeal;
    otherTargetHeal.targetGuid = otherTargetGuid;
    otherTargetHeal.ownerGuid = 53;
    otherTargetHeal.amount = 21;
    otherTargetHeal.actionId = coordinator->NextActionId();

    assert(firstHeal.actionId && secondHeal.actionId && otherTargetHeal.actionId);
    assert(coordinator->TryReserve(firstHeal, 1000));
    assert(coordinator->TryReserve(secondHeal, 1000));
    assert(coordinator->TryReserve(otherTargetHeal, 1000));
    assert(coordinator->GetReservedAmount(ReservationType::Heal, targetGuid, 0, 1000) == 80);
    assert(coordinator->GetReservedAmount(ReservationType::Heal, otherTargetGuid, 0, 1000) == 21);

    ThreatReservation threatReservation;
    threatReservation.ownerGuid = 52;
    threatReservation.threatOwnerGuid = 52;
    threatReservation.hostileGuid = 9002;
    threatReservation.actionId = coordinator->NextActionId();
    threatReservation.threatPoints = 12.0f;
    threatReservation.expiresAtMs = 10000;
    assert(coordinator->TryReserveThreatImpact(threatReservation, 1000));
    assert(coordinator->GetThreatReservationCount() == 1);

    EncounterTransition ended = coordinator->CloseEncounter(1500, "test_terminal");
    assert(ended.kind == EncounterTransitionKind::Ended);
    assert(ended.encounterId == closedEncounterId);
    assert(coordinator->GetThreatReservationCount() == 0);
    auto const reservationsAfterTeardown = coordinator->GetReservations();
    assert(std::none_of(reservationsAfterTeardown.begin(),
        reservationsAfterTeardown.end(), [](Reservation const& row)
        {
            return row.type == ReservationType::Heal;
        }));
    assert(coordinator->GetReservedAmount(ReservationType::Heal, targetGuid, 0, 1500) == 0);
    assert(coordinator->GetReservedAmount(ReservationType::Heal, otherTargetGuid, 0, 1500) == 0);

    // A terminal from the closed encounter must not release a successor's row.
    snapshot.epoch = 2;
    EncounterTransition successorEncounter =
        coordinator->ObserveEncounter(snapshot, 1600, 30000);
    assert(successorEncounter.kind == EncounterTransitionKind::Started);
    assert(successorEncounter.encounterId != closedEncounterId);

    Reservation successorHeal = secondHeal;
    successorHeal.amount = 17;
    successorHeal.expiresAtMs = 10000;
    successorHeal.actionId = coordinator->NextActionId();
    assert(successorHeal.actionId && coordinator->TryReserve(successorHeal, 1600));

    HealReservationTerminalListener listener(53, coordinator);
    CoreSpellTerminalEvent lateTerminal;
    lateTerminal.actionId = secondHeal.actionId;
    lateTerminal.encounterId = closedEncounterId;
    lateTerminal.targetGuid = targetGuid;
    lateTerminal.spellId = secondHeal.spellId;
    lateTerminal.status = CoreSpellTerminalStatus::Succeeded;
    listener.OnCoreSpellTerminal(lateTerminal);
    assert(coordinator->GetReservedAmount(ReservationType::Heal, targetGuid, 0, 1600) == 17);
}

void TestOwnerAssignmentReceiptIdentityFenceIsExactAndFailClosed()
{
    using namespace PartyBotEngine;
    using namespace PartyBotEngine::GroupRaid;

    Fixture fixture;
    std::shared_ptr<GroupRaidAssignmentAuthority> authority;
    AuthorizedAssignment assigned;
    std::uint32_t const nowMs = 1400u;
    assert(PublishDirectHealAssignmentFixture(
        fixture, 22003u, 2061u, 73302u, 54u, 79u, nowMs,
        authority, assigned));

    GroupIdentity const group = assigned.lifecycle.group;
    MembershipGeneration const membership = assigned.lifecycle.membership;
    Guid const ownerGuid = fixture.bot.guid;
    MemberBindingGeneration const binding = assigned.ownerBinding;
    ObservationEpoch const sourceEpoch = assigned.lifecycle.sourceObservationEpoch;
    assert(IsCurrentOwnerAssignmentReceipt(
        assigned, group, membership, ownerGuid, binding, sourceEpoch));

    GroupIdentity wrongGroup = group;
    ++wrongGroup.generation;
    assert(!IsCurrentOwnerAssignmentReceipt(
        assigned, wrongGroup, membership, ownerGuid, binding, sourceEpoch));

    MembershipGeneration wrongMembership = membership;
    ++wrongMembership.value;
    assert(!IsCurrentOwnerAssignmentReceipt(
        assigned, group, wrongMembership, ownerGuid, binding, sourceEpoch));

    assert(!IsCurrentOwnerAssignmentReceipt(
        assigned, group, membership, ownerGuid + 1u, binding, sourceEpoch));

    MemberBindingGeneration wrongBinding = binding;
    ++wrongBinding.value;
    assert(!IsCurrentOwnerAssignmentReceipt(
        assigned, group, membership, ownerGuid, wrongBinding, sourceEpoch));

    ObservationEpoch invalidEpoch;
    assert(!IsCurrentOwnerAssignmentReceipt(
        assigned, group, membership, ownerGuid, binding, invalidEpoch));

    AuthorizedAssignment futureSource = assigned;
    ++futureSource.lifecycle.sourceObservationEpoch.value;
    assert(!IsCurrentOwnerAssignmentReceipt(
        futureSource, group, membership, ownerGuid, binding, sourceEpoch));

    AuthorizedAssignment invalidAssignment = assigned;
    invalidAssignment.lifecycle.id.value = 0;
    assert(!IsCurrentOwnerAssignmentReceipt(
        invalidAssignment, group, membership, ownerGuid, binding, sourceEpoch));

    AuthorizedAssignment missingSubject = assigned;
    missingSubject.slot.subjectGuid = 0;
    assert(!IsCurrentOwnerAssignmentReceipt(
        missingSubject, group, membership, ownerGuid, binding, sourceEpoch));
}

void TestCopyCurrentGroupRaidOwnerObservationIsExactAndFailClosed()
{
    using namespace PartyBotEngine;
    using namespace PartyBotEngine::GroupRaid;

    Fixture fixture;
    std::shared_ptr<GroupRaidAssignmentAuthority> authority;
    AuthorizedAssignment assigned;
    std::uint32_t const nowMs = 1500u;
    assert(PublishDirectHealAssignmentFixture(
        fixture, 22004u, 2061u, 73303u, 55u, 80u, nowMs,
        authority, assigned));

    GroupRaidObservation const current = fixture.snapshot.groupRaidObservation;
    GroupIdentity const group = fixture.snapshot.groupIdentity;
    MembershipGeneration const membership = fixture.snapshot.groupRoster.membership;
    Guid const ownerGuid = fixture.bot.guid;
    MemberBindingGeneration const binding = assigned.ownerBinding;
    GroupRaidObservationMember copied;
    assert(CopyCurrentGroupRaidOwnerObservation(
        current, group, membership, ownerGuid, binding,
        fixture.snapshot.mapId, fixture.snapshot.instanceId, copied));
    assert(copied.rosterMember.guid == ownerGuid);
    assert(copied.rosterMember.participantKind == GroupParticipantKind::Bot);
    assert(copied.hasMapObservation);
    assert(copied.mapObservation.bindingGeneration == binding);
    assert(copied.partition.mapId == fixture.snapshot.mapId);
    assert(copied.partition.instanceId == fixture.snapshot.instanceId);

    auto findOwner = [ownerGuid](GroupRaidObservation& observation)
        -> GroupRaidObservationMember*
    {
        for (GroupRaidObservationMember& member : observation.members)
            if (member.rosterMember.guid == ownerGuid)
                return &member;
        return nullptr;
    };

    GroupIdentity wrongGroup = group;
    ++wrongGroup.generation;
    assert(!CopyCurrentGroupRaidOwnerObservation(
        current, wrongGroup, membership, ownerGuid, binding,
        fixture.snapshot.mapId, fixture.snapshot.instanceId, copied));

    MembershipGeneration wrongMembership = membership;
    ++wrongMembership.value;
    assert(!CopyCurrentGroupRaidOwnerObservation(
        current, group, wrongMembership, ownerGuid, binding,
        fixture.snapshot.mapId, fixture.snapshot.instanceId, copied));

    assert(!CopyCurrentGroupRaidOwnerObservation(
        current, group, membership, ownerGuid + 1u, binding,
        fixture.snapshot.mapId, fixture.snapshot.instanceId, copied));

    MemberBindingGeneration invalidBinding;
    assert(!CopyCurrentGroupRaidOwnerObservation(
        current, group, membership, ownerGuid, invalidBinding,
        fixture.snapshot.mapId, fixture.snapshot.instanceId, copied));

    GroupRaidObservation invalidEpoch = current;
    invalidEpoch.epoch.value = 0u;
    assert(!CopyCurrentGroupRaidOwnerObservation(
        invalidEpoch, group, membership, ownerGuid, binding,
        fixture.snapshot.mapId, fixture.snapshot.instanceId, copied));

    GroupRaidObservation partial = current;
    partial.completeness = ObservationCompleteness::Partial;
    assert(!CopyCurrentGroupRaidOwnerObservation(
        partial, group, membership, ownerGuid, binding,
        fixture.snapshot.mapId, fixture.snapshot.instanceId, copied));

    GroupRaidObservation nonBot = current;
    GroupRaidObservationMember* row = findOwner(nonBot);
    assert(row);
    row->rosterMember.participantKind = GroupParticipantKind::Human;
    assert(!CopyCurrentGroupRaidOwnerObservation(
        nonBot, group, membership, ownerGuid, binding,
        fixture.snapshot.mapId, fixture.snapshot.instanceId, copied));

    GroupRaidObservation noMapObservation = current;
    row = findOwner(noMapObservation);
    assert(row);
    row->hasMapObservation = false;
    assert(!CopyCurrentGroupRaidOwnerObservation(
        noMapObservation, group, membership, ownerGuid, binding,
        fixture.snapshot.mapId, fixture.snapshot.instanceId, copied));

    GroupRaidObservation staleBinding = current;
    row = findOwner(staleBinding);
    assert(row);
    ++row->mapObservation.bindingGeneration.value;
    assert(!CopyCurrentGroupRaidOwnerObservation(
        staleBinding, group, membership, ownerGuid, binding,
        fixture.snapshot.mapId, fixture.snapshot.instanceId, copied));

    GroupRaidObservation wrongMap = current;
    row = findOwner(wrongMap);
    assert(row);
    ++row->partition.mapId;
    assert(!CopyCurrentGroupRaidOwnerObservation(
        wrongMap, group, membership, ownerGuid, binding,
        fixture.snapshot.mapId, fixture.snapshot.instanceId, copied));

    GroupRaidObservation wrongInstance = current;
    row = findOwner(wrongInstance);
    assert(row);
    ++row->partition.instanceId;
    assert(!CopyCurrentGroupRaidOwnerObservation(
        wrongInstance, group, membership, ownerGuid, binding,
        fixture.snapshot.mapId, fixture.snapshot.instanceId, copied));

    GroupRaidObservation missingOwner = current;
    missingOwner.members.erase(
        std::remove_if(missingOwner.members.begin(), missingOwner.members.end(),
            [ownerGuid](GroupRaidObservationMember const& member)
            {
                return member.rosterMember.guid == ownerGuid;
            }),
        missingOwner.members.end());
    assert(!CopyCurrentGroupRaidOwnerObservation(
        missingOwner, group, membership, ownerGuid, binding,
        fixture.snapshot.mapId, fixture.snapshot.instanceId, copied));

    GroupRaidObservation duplicateOwner = current;
    row = findOwner(duplicateOwner);
    assert(row);
    GroupRaidObservationMember duplicate = *row;
    duplicateOwner.members.push_back(duplicate);
    assert(!CopyCurrentGroupRaidOwnerObservation(
        duplicateOwner, group, membership, ownerGuid, binding,
        fixture.snapshot.mapId, fixture.snapshot.instanceId, copied));

    assert(copied.rosterMember.guid == 0u);
}

void TestCopyUniqueGroupRaidObservationMemberIsExactAndFailClosed()
{
    using namespace PartyBotEngine;
    using namespace PartyBotEngine::GroupRaid;

    Fixture fixture;
    std::shared_ptr<GroupRaidAssignmentAuthority> authority;
    AuthorizedAssignment assigned;
    std::uint32_t const nowMs = 1600u;
    assert(PublishDirectHealAssignmentFixture(
        fixture, 22005u, 2061u, 73304u, 56u, 81u, nowMs,
        authority, assigned));

    GroupRaidObservation const current = fixture.snapshot.groupRaidObservation;
    Guid const recipientGuid = assigned.slot.subjectGuid;
    assert(recipientGuid != 0u && recipientGuid != fixture.bot.guid);

    GroupRaidObservationMember copied;
    assert(CopyUniqueGroupRaidObservationMember(current, recipientGuid, copied));
    assert(copied.rosterMember.guid == recipientGuid);

    // A duplicate for an unrelated member does not make the requested row ambiguous.
    GroupRaidObservation unrelatedDuplicate = current;
    auto owner = std::find_if(unrelatedDuplicate.members.begin(),
        unrelatedDuplicate.members.end(),
        [&fixture](GroupRaidObservationMember const& member)
        { return member.rosterMember.guid == fixture.bot.guid; });
    assert(owner != unrelatedDuplicate.members.end());
    unrelatedDuplicate.members.push_back(*owner);
    assert(CopyUniqueGroupRaidObservationMember(
        unrelatedDuplicate, recipientGuid, copied));
    assert(copied.rosterMember.guid == recipientGuid);

    // Missing and duplicate requested rows must fail closed and clear output.
    GroupRaidObservation missing = current;
    missing.members.erase(
        std::remove_if(missing.members.begin(), missing.members.end(),
            [recipientGuid](GroupRaidObservationMember const& member)
            { return member.rosterMember.guid == recipientGuid; }),
        missing.members.end());
    assert(!CopyUniqueGroupRaidObservationMember(missing, recipientGuid, copied));
    assert(copied.rosterMember.guid == 0u);

    GroupRaidObservation duplicate = current;
    auto recipient = std::find_if(duplicate.members.begin(), duplicate.members.end(),
        [recipientGuid](GroupRaidObservationMember const& member)
        { return member.rosterMember.guid == recipientGuid; });
    assert(recipient != duplicate.members.end());
    duplicate.members.push_back(*recipient);
    assert(!CopyUniqueGroupRaidObservationMember(duplicate, recipientGuid, copied));
    assert(copied.rosterMember.guid == 0u);

    assert(!CopyUniqueGroupRaidObservationMember(current, 0u, copied));
    assert(copied.rosterMember.guid == 0u);
}

void TestGroupRaidOwnerReceiptSnapshotIdentityEvidenceIsEngineOwnedAndFailClosed()
{
    using namespace PartyBotEngine;
    using namespace PartyBotEngine::GroupRaid;

    PartySnapshot snapshot;
    GroupIdentity expectedGroup;
    expectedGroup.coreGroupId = 73u;
    expectedGroup.generation = 19u;

    snapshot.hasCompleteGroupRoster = true;
    snapshot.hasGroupRaidObservation = true;
    snapshot.groupIdentity = expectedGroup;
    snapshot.groupRoster.group = expectedGroup;
    snapshot.groupRoster.membership.value = 5u;
    snapshot.groupRaidObservation.group = expectedGroup;
    snapshot.groupRaidObservation.membership = snapshot.groupRoster.membership;
    snapshot.groupRaidObservation.epoch.value = 11u;
    snapshot.groupRaidObservation.completeness = ObservationCompleteness::Complete;

    assert(HasCompleteGroupRaidOwnerReceiptSnapshot(snapshot));
    GroupRaidOwnerReceiptSnapshotIdentityEvidence evidence =
        BuildGroupRaidOwnerReceiptSnapshotIdentityEvidence(snapshot, expectedGroup);
    assert(evidence.matchesExpectedGroup);
    assert(evidence.membership == snapshot.groupRoster.membership);
    assert(evidence.observationEpoch == snapshot.groupRaidObservation.epoch);

    // The early gate fails closed on absent or partial inputs before the Host
    // attempts to resolve the live Group.
    snapshot.hasCompleteGroupRoster = false;
    assert(!HasCompleteGroupRaidOwnerReceiptSnapshot(snapshot));
    snapshot.hasCompleteGroupRoster = true;
    snapshot.hasGroupRaidObservation = false;
    assert(!HasCompleteGroupRaidOwnerReceiptSnapshot(snapshot));
    snapshot.hasGroupRaidObservation = true;
    snapshot.groupRaidObservation.completeness = ObservationCompleteness::Partial;
    assert(!HasCompleteGroupRaidOwnerReceiptSnapshot(snapshot));
    snapshot.groupRaidObservation.completeness = ObservationCompleteness::Complete;
    snapshot.groupRaidObservation.epoch.value = 0u;
    assert(!HasCompleteGroupRaidOwnerReceiptSnapshot(snapshot));
    snapshot.groupRaidObservation.epoch.value = 11u;

    // Each published identity component is independently fenced against the
    // exact live Group identity, including membership-generation equality.
    snapshot.groupIdentity.generation += 1u;
    assert(!BuildGroupRaidOwnerReceiptSnapshotIdentityEvidence(
        snapshot, expectedGroup).matchesExpectedGroup);
    snapshot.groupIdentity = expectedGroup;
    snapshot.groupRoster.group.coreGroupId += 1u;
    assert(!BuildGroupRaidOwnerReceiptSnapshotIdentityEvidence(
        snapshot, expectedGroup).matchesExpectedGroup);
    snapshot.groupRoster.group = expectedGroup;
    snapshot.groupRaidObservation.group.generation += 1u;
    assert(!BuildGroupRaidOwnerReceiptSnapshotIdentityEvidence(
        snapshot, expectedGroup).matchesExpectedGroup);
    snapshot.groupRaidObservation.group = expectedGroup;
    snapshot.groupRaidObservation.membership.value += 1u;
    assert(!BuildGroupRaidOwnerReceiptSnapshotIdentityEvidence(
        snapshot, expectedGroup).matchesExpectedGroup);

    GroupIdentity invalidGroup;
    assert(!BuildGroupRaidOwnerReceiptSnapshotIdentityEvidence(
        snapshot, invalidGroup).matchesExpectedGroup);
}

void TestOwnerHealReceiptSnapshotEvidenceIsEngineOwnedAndFailClosed()
{
    using namespace PartyBotEngine;
    using namespace PartyBotEngine::GroupRaid;

    Fixture fixture;
    std::shared_ptr<GroupRaidAssignmentAuthority> authority;
    AuthorizedAssignment assignment;
    std::uint32_t const nowMs = 1700u;
    Guid const recipientGuid = 22006u;
    assert(PublishDirectHealAssignmentFixture(
        fixture, recipientGuid, 2061u, 22007u, 82u, 57u, nowMs,
        authority, assignment));

    GroupRaidObservation const observation = fixture.snapshot.groupRaidObservation;
    GroupRaidObservationMember ownerObservation;
    GroupRaidObservationMember recipientObservation;
    assert(CopyUniqueGroupRaidObservationMember(
        observation, fixture.bot.guid, ownerObservation));
    assert(CopyUniqueGroupRaidObservationMember(
        observation, recipientGuid, recipientObservation));

    PartyMemberSnapshot botSnapshot = fixture.bot;
    botSnapshot.roleId = static_cast<std::uint8_t>(PartyRole::Healer);
    PartyMemberSnapshot recipientSnapshot;
    recipientSnapshot.guid = recipientGuid;
    recipientSnapshot.mapId = fixture.snapshot.mapId;
    recipientSnapshot.instanceId = fixture.snapshot.instanceId;
    recipientSnapshot.health = 50u;
    recipientSnapshot.maxHealth = 100u;
    recipientSnapshot.online = true;
    recipientSnapshot.alive = true;
    PartySnapshot snapshotWithRecipient = fixture.snapshot;
    snapshotWithRecipient.members.push_back(recipientSnapshot);

    OwnerHealReceiptSnapshotEvidence evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, ownerObservation, true, recipientObservation,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(evidence.sameOwningPartition);
    assert(evidence.supportedHealer);
    assert(evidence.validSpellProfile);
    assert(evidence.validRecipientSnapshot);
    assert(evidence.foundRecipientSnapshot);
    assert(evidence.matchingSpellProfile);
    assert(!evidence.sameHealAlreadyCasting);
    assert(!evidence.botBusy);

    // Engine owns the GUID lookup. Full-health remains "found" even though it
    // is not a Pending-valid recipient, preserving InFlight's existing success gate.
    PartySnapshot missingRecipientSnapshot = snapshotWithRecipient;
    missingRecipientSnapshot.members.clear();
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        missingRecipientSnapshot, true, true, ownerObservation, true,
        recipientObservation, botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.foundRecipientSnapshot && !evidence.validRecipientSnapshot);
    PartySnapshot fullHealthSnapshot = snapshotWithRecipient;
    fullHealthSnapshot.members.front().health = fullHealthSnapshot.members.front().maxHealth;
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        fullHealthSnapshot, true, true, ownerObservation, true,
        recipientObservation, botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(evidence.foundRecipientSnapshot && !evidence.validRecipientSnapshot);

    // A repeated spell row is not safe for Pending receipt, but the InFlight
    // exact-profile predicate retains its historical any-matching-row semantics.
    botSnapshot.directHealSpells.push_back(botSnapshot.directHealSpells.front());
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, ownerObservation, true, recipientObservation,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.validSpellProfile);
    assert(evidence.matchingSpellProfile);

    // The two snapshot-derived busy facts are independent and exact-target aware.
    botSnapshot.currentSpellId = assignment.healSpellId;
    botSnapshot.currentSpellTargetGuid = recipientGuid;
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, ownerObservation, true, recipientObservation,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(evidence.botBusy);
    assert(evidence.sameHealAlreadyCasting);
    botSnapshot.currentSpellTargetGuid = recipientGuid + 1u;
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, ownerObservation, true, recipientObservation,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(evidence.botBusy);
    assert(!evidence.sameHealAlreadyCasting);

    // Partition freshness and identity are fail-closed; no snapshot health fact
    // may compensate for an absent, partial, cross-Map or stale-lifetime row.
    GroupRaidObservationMember crossMapRecipient = recipientObservation;
    ++crossMapRecipient.partition.mapId;
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, ownerObservation, true, crossMapRecipient,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.sameOwningPartition);
    assert(!evidence.validRecipientSnapshot);
    GroupRaidObservationMember partialRecipient = recipientObservation;
    partialRecipient.completeness = ObservationCompleteness::Partial;
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, ownerObservation, true, partialRecipient,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.sameOwningPartition);
    GroupRaidObservationMember staleLifetimeRecipient = recipientObservation;
    ++staleLifetimeRecipient.partition.lifetimeGeneration;
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, ownerObservation, true, staleLifetimeRecipient,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.sameOwningPartition);
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, ownerObservation, false, recipientObservation,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.sameOwningPartition);

    // Recipient snapshot health/online/alive and class/role/profile identity are
    // all detached facts. None of these checks needs a live Core pointer.
    PartyMemberSnapshot invalidRecipient = recipientSnapshot;
    invalidRecipient.health = invalidRecipient.maxHealth;
    snapshotWithRecipient.members[0] = invalidRecipient;
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, ownerObservation, true, recipientObservation,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.validRecipientSnapshot);
    invalidRecipient = recipientSnapshot;
    invalidRecipient.online = false;
    snapshotWithRecipient.members[0] = invalidRecipient;
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, ownerObservation, true, recipientObservation,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.validRecipientSnapshot);
    invalidRecipient = recipientSnapshot;
    invalidRecipient.alive = false;
    snapshotWithRecipient.members[0] = invalidRecipient;
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, ownerObservation, true, recipientObservation,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.validRecipientSnapshot);
    invalidRecipient = recipientSnapshot;
    invalidRecipient.mapId += 1u;
    snapshotWithRecipient.members[0] = invalidRecipient;
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, ownerObservation, true, recipientObservation,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.validRecipientSnapshot);
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, false, true, ownerObservation, true, recipientObservation,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.supportedHealer);
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, false, ownerObservation, true, recipientObservation,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.supportedHealer);
    botSnapshot.roleId = static_cast<std::uint8_t>(PartyRole::Tank);
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, ownerObservation, true, recipientObservation,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.supportedHealer);

    botSnapshot.roleId = static_cast<std::uint8_t>(PartyRole::Healer);
    GroupRaidObservationMember incompleteOwner = ownerObservation;
    incompleteOwner.mapObservation.validFields &=
        ~static_cast<std::uint32_t>(MemberFieldHealSpellProfiles);
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, incompleteOwner, true, recipientObservation,
        botSnapshot, assignment,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.supportedHealer);

    AuthorizedAssignment oversizedCoverage = assignment;
    oversizedCoverage.healCoverageAmount = 1000u;
    evidence = BuildOwnerHealReceiptSnapshotEvidence(
        snapshotWithRecipient, true, true, ownerObservation, true, recipientObservation,
        fixture.bot, oversizedCoverage,
        fixture.snapshot.mapId, fixture.snapshot.instanceId);
    assert(!evidence.validSpellProfile);
    assert(!evidence.matchingSpellProfile);
}

void TestOwnerHealLiveRecipientEvidenceIsComposedByEngine()
{
    using namespace PartyBotEngine;

    OwnerHealReceiptSnapshotEvidence snapshot;
    snapshot.sameOwningPartition = true;
    snapshot.supportedHealer = true;
    snapshot.validSpellProfile = true;
    snapshot.foundRecipientSnapshot = true;
    snapshot.validRecipientSnapshot = true;
    snapshot.matchingSpellProfile = true;

    OwnerHealRecipientLiveEvidence live;
    live.resolvedOnOwningMap = true;
    live.isPlayer = true;
    live.matchesResolvedPlayer = true;
    live.inWorld = true;
    live.alive = true;
    live.sameGroup = true;
    live.groupMember = true;
    live.sameMap = true;
    live.injured = true;

    PendingHealReceiptEvidence const pending =
        BuildPendingHealReceiptEvidence(snapshot, live);
    assert(pending.supportedHealer);
    assert(pending.validSpellProfile);
    assert(pending.validRecipientSnapshot);
    assert(pending.validLiveRecipient);
    assert(EvaluatePendingHealReceipt(pending) ==
        PendingHealReceiptDecision::RequestCorePreflight);

    InFlightHealReceiptEvidence inFlight =
        BuildInFlightHealReceiptEvidence(snapshot, live, false);
    assert(inFlight.recipientContextComplete);
    assert(inFlight.recipientAlive);
    assert(!inFlight.recipientAtFullHealth);
    assert(!inFlight.hasExecutionAction);
    assert(inFlight.supportedHealer);
    assert(inFlight.matchingSpellProfile);
    assert(EvaluateInFlightHealReceipt(inFlight) ==
        InFlightHealReceiptDecision::RequestCorePreflight);

    // Full-health remains a found InFlight recipient and can satisfy the
    // existing no-action Succeeded rule; it is not Pending-valid.
    live.injured = false;
    live.atFullHealth = true;
    inFlight = BuildInFlightHealReceiptEvidence(snapshot, live, false);
    assert(inFlight.recipientContextComplete);
    assert(inFlight.recipientAtFullHealth);
    assert(EvaluateInFlightHealReceipt(inFlight) ==
        InFlightHealReceiptDecision::Succeed);
    PendingHealReceiptEvidence const fullHealthPending =
        BuildPendingHealReceiptEvidence(snapshot, live);
    assert(!fullHealthPending.validLiveRecipient);
    assert(EvaluatePendingHealReceipt(fullHealthPending) ==
        PendingHealReceiptDecision::Reject);

    // A missing Player/Group/Map fact rejects Pending but is nonterminal for
    // InFlight until a complete local context returns.
    live.isPlayer = false;
    assert(!BuildPendingHealReceiptEvidence(snapshot, live).validLiveRecipient);
    inFlight = BuildInFlightHealReceiptEvidence(snapshot, live, false);
    assert(!inFlight.recipientContextComplete);
    assert(EvaluateInFlightHealReceipt(inFlight) ==
        InFlightHealReceiptDecision::KeepPending);
    live.isPlayer = true;
    live.matchesResolvedPlayer = false;
    assert(!BuildPendingHealReceiptEvidence(snapshot, live).validLiveRecipient);
    inFlight = BuildInFlightHealReceiptEvidence(snapshot, live, false);
    assert(!inFlight.recipientContextComplete);
    assert(EvaluateInFlightHealReceipt(inFlight) ==
        InFlightHealReceiptDecision::KeepPending);
    live.matchesResolvedPlayer = true;
    live.sameGroup = false;
    assert(!BuildPendingHealReceiptEvidence(snapshot, live).validLiveRecipient);
    inFlight = BuildInFlightHealReceiptEvidence(snapshot, live, false);
    assert(!inFlight.recipientContextComplete);
    assert(EvaluateInFlightHealReceipt(inFlight) ==
        InFlightHealReceiptDecision::KeepPending);
    live.sameGroup = true;
    live.groupMember = false;
    assert(!BuildPendingHealReceiptEvidence(snapshot, live).validLiveRecipient);
    inFlight = BuildInFlightHealReceiptEvidence(snapshot, live, false);
    assert(!inFlight.recipientContextComplete);
    assert(EvaluateInFlightHealReceipt(inFlight) ==
        InFlightHealReceiptDecision::KeepPending);
    live.groupMember = true;
    live.sameMap = false;
    assert(!BuildPendingHealReceiptEvidence(snapshot, live).validLiveRecipient);
    inFlight = BuildInFlightHealReceiptEvidence(snapshot, live, false);
    assert(!inFlight.recipientContextComplete);
    assert(EvaluateInFlightHealReceipt(inFlight) ==
        InFlightHealReceiptDecision::KeepPending);

    snapshot.sameOwningPartition = false;
    live.sameMap = true;
    inFlight = BuildInFlightHealReceiptEvidence(snapshot, live, false);
    assert(!inFlight.recipientContextComplete);
    assert(EvaluateInFlightHealReceipt(inFlight) ==
        InFlightHealReceiptDecision::KeepPending);
    snapshot.sameOwningPartition = true;
    snapshot.foundRecipientSnapshot = false;
    inFlight = BuildInFlightHealReceiptEvidence(snapshot, live, false);
    assert(!inFlight.recipientContextComplete);
    assert(EvaluateInFlightHealReceipt(inFlight) ==
        InFlightHealReceiptDecision::KeepPending);
}

void TestOwnerAddOwnershipSnapshotEvidenceIsEngineOwnedAndFailClosed()
{
    using namespace PartyBotEngine;
    using namespace PartyBotEngine::GroupRaid;

    Guid const subjectGuid = 42002u;
    PartySnapshot snapshot;
    snapshot.hostilesComplete = true;
    HostileSnapshot hostile;
    hostile.guid = subjectGuid;
    hostile.alive = true;
    snapshot.hostiles.push_back(hostile);

    PartyMemberSnapshot botSnapshot;
    botSnapshot.online = true;
    botSnapshot.alive = true;
    botSnapshot.inCombat = true;
    botSnapshot.victimGuid = subjectGuid;

    GroupRaidObservationMember observedOwner;
    observedOwner.hasMapObservation = true;
    observedOwner.mapObservation.alive = true;
    observedOwner.mapObservation.inCombat = true;
    observedOwner.mapObservation.victimGuid = subjectGuid;

    OwnerAddOwnershipSnapshotEvidence evidence =
        BuildOwnerAddOwnershipSnapshotEvidence(
            snapshot, botSnapshot, observedOwner, subjectGuid);
    assert(evidence.hostilesComplete && evidence.hostileFound && evidence.hostileAlive);
    assert(!evidence.hostileCrowdControlProtected);
    assert(evidence.snapshotOwnerOnline && evidence.snapshotOwnerAlive);
    assert(evidence.snapshotOwnerInCombat && evidence.snapshotOwnerVictimMatches);
    assert(evidence.mapOwnerAlive && evidence.mapOwnerInCombat &&
        evidence.mapOwnerVictimMatches);

    // Incomplete or absent hostile observations never become positive hostile facts.
    snapshot.hostilesComplete = false;
    evidence = BuildOwnerAddOwnershipSnapshotEvidence(
        snapshot, botSnapshot, observedOwner, subjectGuid);
    assert(!evidence.hostilesComplete && evidence.hostileFound && evidence.hostileAlive);
    snapshot.hostilesComplete = true;
    snapshot.hostiles.clear();
    evidence = BuildOwnerAddOwnershipSnapshotEvidence(
        snapshot, botSnapshot, observedOwner, subjectGuid);
    assert(!evidence.hostileFound && !evidence.hostileAlive);

    snapshot.hostiles.push_back(hostile);
    snapshot.hostiles.front().alive = false;
    evidence = BuildOwnerAddOwnershipSnapshotEvidence(
        snapshot, botSnapshot, observedOwner, subjectGuid);
    assert(evidence.hostileFound && !evidence.hostileAlive);
    snapshot.hostiles.front().alive = true;
    snapshot.hostiles.front().crowdControlProtected = true;
    evidence = BuildOwnerAddOwnershipSnapshotEvidence(
        snapshot, botSnapshot, observedOwner, subjectGuid);
    assert(evidence.hostileCrowdControlProtected);
    snapshot.hostiles.front().crowdControlProtected = false;

    // Bot snapshot state and Map-published owner state remain distinct facts.
    botSnapshot.online = false;
    evidence = BuildOwnerAddOwnershipSnapshotEvidence(
        snapshot, botSnapshot, observedOwner, subjectGuid);
    assert(!evidence.snapshotOwnerOnline && evidence.snapshotOwnerAlive);
    botSnapshot.online = true;
    botSnapshot.alive = false;
    evidence = BuildOwnerAddOwnershipSnapshotEvidence(
        snapshot, botSnapshot, observedOwner, subjectGuid);
    assert(evidence.snapshotOwnerOnline && !evidence.snapshotOwnerAlive);
    botSnapshot.alive = true;
    botSnapshot.inCombat = false;
    evidence = BuildOwnerAddOwnershipSnapshotEvidence(
        snapshot, botSnapshot, observedOwner, subjectGuid);
    assert(!evidence.snapshotOwnerInCombat);
    botSnapshot.inCombat = true;
    botSnapshot.victimGuid = subjectGuid + 1u;
    evidence = BuildOwnerAddOwnershipSnapshotEvidence(
        snapshot, botSnapshot, observedOwner, subjectGuid);
    assert(!evidence.snapshotOwnerVictimMatches);
    botSnapshot.victimGuid = subjectGuid;

    observedOwner.mapObservation.alive = false;
    evidence = BuildOwnerAddOwnershipSnapshotEvidence(
        snapshot, botSnapshot, observedOwner, subjectGuid);
    assert(!evidence.mapOwnerAlive);
    observedOwner.mapObservation.alive = true;
    observedOwner.mapObservation.inCombat = false;
    evidence = BuildOwnerAddOwnershipSnapshotEvidence(
        snapshot, botSnapshot, observedOwner, subjectGuid);
    assert(!evidence.mapOwnerInCombat);
    observedOwner.mapObservation.inCombat = true;
    observedOwner.mapObservation.victimGuid = subjectGuid + 1u;
    evidence = BuildOwnerAddOwnershipSnapshotEvidence(
        snapshot, botSnapshot, observedOwner, subjectGuid);
    assert(!evidence.mapOwnerVictimMatches);

    // A zero subject GUID cannot match a zero owner victim and cannot resolve a hostile.
    botSnapshot.victimGuid = 0u;
    observedOwner.mapObservation.victimGuid = 0u;
    evidence = BuildOwnerAddOwnershipSnapshotEvidence(
        snapshot, botSnapshot, observedOwner, 0u);
    assert(!evidence.hostileFound && !evidence.snapshotOwnerVictimMatches &&
        !evidence.mapOwnerVictimMatches);
}

void TestPendingHealReceiptPolicySeparatesContradictionsFromCoreVetoes()
{
    using namespace PartyBotEngine;
    PendingHealReceiptEvidence evidence;

    // Incomplete or contradictory owner-side evidence is a terminal rejection.
    assert(EvaluatePendingHealReceipt(evidence) ==
        PendingHealReceiptDecision::Reject);
    evidence.supportedHealer = true;
    evidence.validSpellProfile = true;
    evidence.validRecipientSnapshot = true;
    evidence.validLiveRecipient = true;

    // A ready assignment asks its owning-Map host for live Core preflight.
    assert(EvaluatePendingHealReceipt(evidence) ==
        PendingHealReceiptDecision::RequestCorePreflight);

    // Busy Bot and transient Core readiness vetoes leave the exact row pending.
    evidence.botBusy = true;
    assert(EvaluatePendingHealReceipt(evidence) ==
        PendingHealReceiptDecision::KeepPending);
    evidence.botBusy = false;
    evidence.corePreflight = PendingHealReceiptPreflight::Rejected;
    assert(EvaluatePendingHealReceipt(evidence) ==
        PendingHealReceiptDecision::KeepPending);

    // Only positive live preflight can advance this exact pending proposal.
    evidence.corePreflight = PendingHealReceiptPreflight::Accepted;
    assert(EvaluatePendingHealReceipt(evidence) ==
        PendingHealReceiptDecision::Start);

    // A contradictory fact always dominates a stale/positive preflight result.
    evidence.validLiveRecipient = false;
    assert(EvaluatePendingHealReceipt(evidence) ==
        PendingHealReceiptDecision::Reject);
}

void TestInFlightHealReceiptPolicyPreservesTerminalAndLeaseSemantics()
{
    using namespace PartyBotEngine;
    InFlightHealReceiptEvidence evidence;
    evidence.recipientContextComplete = true;
    assert(EvaluateInFlightHealReceipt(evidence) ==
        InFlightHealReceiptDecision::Interrupt);

    evidence.recipientAlive = true;
    evidence.recipientAtFullHealth = true;
    assert(EvaluateInFlightHealReceipt(evidence) ==
        InFlightHealReceiptDecision::Succeed);
    evidence.hasExecutionAction = true;
    evidence.supportedHealer = true;
    evidence.matchingSpellProfile = true;
    assert(EvaluateInFlightHealReceipt(evidence) ==
        InFlightHealReceiptDecision::RequestCorePreflight);

    evidence.sameHealAlreadyCasting = true;
    evidence.botBusy = true;
    assert(EvaluateInFlightHealReceipt(evidence) ==
        InFlightHealReceiptDecision::RenewLease);
    evidence.sameHealAlreadyCasting = false;
    assert(EvaluateInFlightHealReceipt(evidence) ==
        InFlightHealReceiptDecision::KeepPending);
    evidence.botBusy = false;
    evidence.corePreflight = InFlightHealReceiptPreflight::Rejected;
    assert(EvaluateInFlightHealReceipt(evidence) ==
        InFlightHealReceiptDecision::KeepPending);
    evidence.corePreflight = InFlightHealReceiptPreflight::Accepted;
    assert(EvaluateInFlightHealReceipt(evidence) ==
        InFlightHealReceiptDecision::RenewLease);

    evidence.supportedHealer = false;
    assert(EvaluateInFlightHealReceipt(evidence) ==
        InFlightHealReceiptDecision::Interrupt);
}

void TestPendingAddOwnershipReceiptEvidenceIsComposedByEngine()
{
    using namespace PartyBotEngine;

    OwnerAddOwnershipSnapshotEvidence snapshot;
    snapshot.hostilesComplete = true;
    snapshot.hostileFound = true;
    snapshot.hostileAlive = true;
    snapshot.snapshotOwnerOnline = true;
    snapshot.snapshotOwnerAlive = true;
    snapshot.snapshotOwnerInCombat = true;
    snapshot.snapshotOwnerVictimMatches = true;
    snapshot.mapOwnerAlive = true;
    snapshot.mapOwnerInCombat = true;
    snapshot.mapOwnerVictimMatches = true;

    PendingAddOwnershipLiveEvidence live;
    live.targetResolved = true;
    live.targetAlive = true;
    live.targetInWorld = true;
    live.targetOnOwningMap = true;
    live.victimResolved = true;
    live.victimMatchesTarget = true;
    live.victimAlive = true;
    live.victimInWorld = true;
    live.victimOnOwningMap = true;
    live.victimGuidMatchesSubject = true;

    PendingAddOwnershipReceiptEvidence evidence =
        BuildPendingAddOwnershipReceiptEvidence(snapshot, live);
    assert(evidence.ownsObservedVictim);
    assert(evidence.completeOwnerPreflight);
    assert(!evidence.ownerOrTargetRefutesAssignment);
    assert(EvaluatePendingAddOwnershipReceipt(evidence) ==
        PendingAddOwnershipReceiptDecision::Start);

    live.victimMatchesTarget = false;
    evidence = BuildPendingAddOwnershipReceiptEvidence(snapshot, live);
    assert(!evidence.ownsObservedVictim);
    assert(evidence.ownerOrTargetRefutesAssignment);
    assert(EvaluatePendingAddOwnershipReceipt(evidence) ==
        PendingAddOwnershipReceiptDecision::Reject);

    snapshot.hostilesComplete = false;
    evidence = BuildPendingAddOwnershipReceiptEvidence(snapshot, live);
    assert(!evidence.completeOwnerPreflight);
    assert(EvaluatePendingAddOwnershipReceipt(evidence) ==
        PendingAddOwnershipReceiptDecision::KeepPending);

    snapshot.hostilesComplete = true;
    live.victimMatchesTarget = true;
    live.victimGuidMatchesSubject = false;
    evidence = BuildPendingAddOwnershipReceiptEvidence(snapshot, live);
    assert(!evidence.ownsObservedVictim);
    assert(!evidence.ownerOrTargetRefutesAssignment);
    assert(EvaluatePendingAddOwnershipReceipt(evidence) ==
        PendingAddOwnershipReceiptDecision::KeepPending);
}

void TestPendingAddOwnershipReceiptRequiresCompleteContradictoryEvidenceToReject()
{
    using namespace PartyBotEngine;
    PendingAddOwnershipReceiptEvidence evidence;
    assert(EvaluatePendingAddOwnershipReceipt(evidence) ==
        PendingAddOwnershipReceiptDecision::KeepPending);
    evidence.ownerOrTargetRefutesAssignment = true;
    assert(EvaluatePendingAddOwnershipReceipt(evidence) ==
        PendingAddOwnershipReceiptDecision::KeepPending);
    evidence.completeOwnerPreflight = true;
    assert(EvaluatePendingAddOwnershipReceipt(evidence) ==
        PendingAddOwnershipReceiptDecision::Reject);
    evidence.ownsObservedVictim = true;
    assert(EvaluatePendingAddOwnershipReceipt(evidence) ==
        PendingAddOwnershipReceiptDecision::Start);
}

void TestInFlightAddOwnershipReceiptEvidenceIsComposedByEngine()
{
    using namespace PartyBotEngine;

    OwnerAddOwnershipSnapshotEvidence snapshot;
    snapshot.hostilesComplete = true;
    snapshot.hostileFound = true;
    snapshot.hostileAlive = true;
    snapshot.snapshotOwnerOnline = true;
    snapshot.snapshotOwnerAlive = true;
    snapshot.snapshotOwnerInCombat = true;
    snapshot.snapshotOwnerVictimMatches = true;
    snapshot.mapOwnerAlive = true;
    snapshot.mapOwnerInCombat = true;
    snapshot.mapOwnerVictimMatches = true;

    InFlightAddOwnershipLiveEvidence live;
    live.targetResolvedOnOwningMap = true;
    live.targetAlive = true;
    live.actorAlive = true;
    live.victimResolved = true;
    live.victimMatchesTarget = true;
    live.victimAlive = true;
    live.victimInWorld = true;
    live.victimOnOwningMap = true;

    InFlightAddOwnershipReceiptEvidence evidence =
        BuildInFlightAddOwnershipReceiptEvidence(snapshot, live);
    assert(!evidence.victimDrifted);
    assert(EvaluateInFlightAddOwnershipReceipt(evidence) ==
        InFlightAddOwnershipReceiptDecision::RenewLease);

    live.actorAlive = false;
    evidence = BuildInFlightAddOwnershipReceiptEvidence(snapshot, live);
    assert(evidence.victimDrifted);
    assert(EvaluateInFlightAddOwnershipReceipt(evidence) ==
        InFlightAddOwnershipReceiptDecision::Interrupt);

    live.targetAlive = false;
    evidence = BuildInFlightAddOwnershipReceiptEvidence(snapshot, live);
    assert(EvaluateInFlightAddOwnershipReceipt(evidence) ==
        InFlightAddOwnershipReceiptDecision::Succeed);

    live.targetAlive = true;
    live.targetResolvedOnOwningMap = false;
    evidence = BuildInFlightAddOwnershipReceiptEvidence(snapshot, live);
    assert(EvaluateInFlightAddOwnershipReceipt(evidence) ==
        InFlightAddOwnershipReceiptDecision::KeepPending);

    live.targetResolvedOnOwningMap = true;
    live.actorAlive = true;
    snapshot.hostilesComplete = false;
    evidence = BuildInFlightAddOwnershipReceiptEvidence(snapshot, live);
    assert(!evidence.hostilesComplete);
    assert(EvaluateInFlightAddOwnershipReceipt(evidence) ==
        InFlightAddOwnershipReceiptDecision::KeepPending);

    snapshot.hostilesComplete = true;
    snapshot.hostileCrowdControlProtected = true;
    evidence = BuildInFlightAddOwnershipReceiptEvidence(snapshot, live);
    assert(EvaluateInFlightAddOwnershipReceipt(evidence) ==
        InFlightAddOwnershipReceiptDecision::KeepPending);
}

void TestInFlightAddOwnershipReceiptPreservesFailClosedEvidenceRules()
{
    using namespace PartyBotEngine;
    InFlightAddOwnershipReceiptEvidence evidence;
    assert(EvaluateInFlightAddOwnershipReceipt(evidence) ==
        InFlightAddOwnershipReceiptDecision::KeepPending);
    evidence.targetResolvedOnOwningMap = true;
    evidence.targetAlive = false;
    assert(EvaluateInFlightAddOwnershipReceipt(evidence) ==
        InFlightAddOwnershipReceiptDecision::Succeed);

    evidence.targetAlive = true;
    evidence.victimDrifted = true;
    assert(EvaluateInFlightAddOwnershipReceipt(evidence) ==
        InFlightAddOwnershipReceiptDecision::Interrupt);
    evidence.victimDrifted = false;
    evidence.hostilesComplete = true;
    evidence.hostileAlive = true;
    evidence.hostileCrowdControlProtected = true;
    evidence.snapshotOwnerInCombat = true;
    evidence.snapshotOwnerVictimMatches = true;
    evidence.mapOwnerInCombat = true;
    evidence.mapOwnerVictimMatches = true;
    assert(EvaluateInFlightAddOwnershipReceipt(evidence) ==
        InFlightAddOwnershipReceiptDecision::KeepPending);
    evidence.hostileCrowdControlProtected = false;
    assert(EvaluateInFlightAddOwnershipReceipt(evidence) ==
        InFlightAddOwnershipReceiptDecision::RenewLease);

    evidence.mapOwnerVictimMatches = false;
    assert(EvaluateInFlightAddOwnershipReceipt(evidence) ==
        InFlightAddOwnershipReceiptDecision::KeepPending);
}

void TestOwnerReceiptDecisionDispatchOwnsTypedLifecycleTransitions()
{
    using namespace PartyBotEngine;
    using namespace PartyBotEngine::GroupRaid;

    auto assertState = [](std::shared_ptr<GroupRaidAssignmentAuthority> const& authority,
                          AuthorizedAssignment const& assignment,
                          AssignmentState expected)
    {
        AuthorizedAssignment current;
        assert(authority->CopyAssignment(assignment.lifecycle.id, current));
        assert(current.lifecycle.state == expected);
    };

    Fixture pendingHealReject;
    std::shared_ptr<GroupRaidAssignmentAuthority> pendingHealRejectAuthority;
    AuthorizedAssignment pendingHealRejectAssignment;
    std::uint32_t const pendingHealRejectNow = 1800u;
    assert(PublishDirectHealAssignmentFixture(
        pendingHealReject, 23001u, 2061u, 73401u, 91u, 101u,
        pendingHealRejectNow, pendingHealRejectAuthority,
        pendingHealRejectAssignment, false));
    assert(!ApplyOwnerReceiptDecision(pendingHealRejectAssignment, pendingHealRejectNow + 1u,
        PendingHealReceiptDecision::KeepPending).transitionAttempted);
    assert(!ApplyOwnerReceiptDecision(pendingHealRejectAssignment, pendingHealRejectNow + 1u,
        PendingHealReceiptDecision::RequestCorePreflight).transitionAttempted);
    OwnerReceiptTransitionResult const pendingHealRejectResult =
        ApplyOwnerReceiptDecision(pendingHealRejectAssignment, pendingHealRejectNow + 2u,
            PendingHealReceiptDecision::Reject);
    assert(pendingHealRejectResult.transitionAttempted);
    assert(pendingHealRejectResult.transition == OwnerAssignmentTransition::Reject);
    assert(pendingHealRejectResult.authorityResult == AuthorityResult::Accepted);
    assertState(pendingHealRejectAuthority, pendingHealRejectAssignment, AssignmentState::Rejected);

    Fixture pendingHealStart;
    std::shared_ptr<GroupRaidAssignmentAuthority> pendingHealStartAuthority;
    AuthorizedAssignment pendingHealStartAssignment;
    std::uint32_t const pendingHealStartNow = 1900u;
    assert(PublishDirectHealAssignmentFixture(
        pendingHealStart, 23002u, 2061u, 73402u, 92u, 102u,
        pendingHealStartNow, pendingHealStartAuthority, pendingHealStartAssignment, false));
    OwnerReceiptTransitionResult const pendingHealStartResult =
        ApplyOwnerReceiptDecision(pendingHealStartAssignment, pendingHealStartNow + 2u,
            PendingHealReceiptDecision::Start);
    assert(pendingHealStartResult.transitionAttempted);
    assert(pendingHealStartResult.transition == OwnerAssignmentTransition::Start);
    assert(pendingHealStartResult.authorityResult == AuthorityResult::Accepted);
    assertState(pendingHealStartAuthority, pendingHealStartAssignment, AssignmentState::InFlight);

    Fixture inFlightHeal;
    std::shared_ptr<GroupRaidAssignmentAuthority> inFlightHealAuthority;
    AuthorizedAssignment inFlightHealAssignment;
    std::uint32_t const inFlightHealNow = 2000u;
    assert(PublishDirectHealAssignmentFixture(
        inFlightHeal, 23003u, 2061u, 73403u, 93u, 103u,
        inFlightHealNow, inFlightHealAuthority, inFlightHealAssignment, true, 1000u));
    assert(!ApplyOwnerReceiptDecision(inFlightHealAssignment, inFlightHealNow + 2u,
        InFlightHealReceiptDecision::KeepPending).transitionAttempted);
    assert(!ApplyOwnerReceiptDecision(inFlightHealAssignment, inFlightHealNow + 2u,
        InFlightHealReceiptDecision::RequestCorePreflight).transitionAttempted);
    OwnerReceiptTransitionResult const healRenew =
        ApplyOwnerReceiptDecision(inFlightHealAssignment, inFlightHealNow + 3u,
            InFlightHealReceiptDecision::RenewLease);
    assert(healRenew.transitionAttempted);
    assert(healRenew.transition == OwnerAssignmentTransition::RenewLease);
    assert(healRenew.authorityResult == AuthorityResult::Accepted);
    assertState(inFlightHealAuthority, inFlightHealAssignment, AssignmentState::InFlight);
    OwnerReceiptTransitionResult const healSucceed =
        ApplyOwnerReceiptDecision(inFlightHealAssignment, inFlightHealNow + 4u,
            InFlightHealReceiptDecision::Succeed);
    assert(healSucceed.transitionAttempted);
    assert(healSucceed.transition == OwnerAssignmentTransition::Succeed);
    assert(healSucceed.authorityResult == AuthorityResult::Accepted);
    assertState(inFlightHealAuthority, inFlightHealAssignment, AssignmentState::Satisfied);

    Fixture inFlightHealInterrupt;
    std::shared_ptr<GroupRaidAssignmentAuthority> inFlightHealInterruptAuthority;
    AuthorizedAssignment inFlightHealInterruptAssignment;
    std::uint32_t const inFlightHealInterruptNow = 2100u;
    assert(PublishDirectHealAssignmentFixture(
        inFlightHealInterrupt, 23004u, 2061u, 73404u, 94u, 104u,
        inFlightHealInterruptNow, inFlightHealInterruptAuthority,
        inFlightHealInterruptAssignment));
    OwnerReceiptTransitionResult const healInterrupt =
        ApplyOwnerReceiptDecision(inFlightHealInterruptAssignment,
            inFlightHealInterruptNow + 2u, InFlightHealReceiptDecision::Interrupt);
    assert(healInterrupt.transitionAttempted);
    assert(healInterrupt.transition == OwnerAssignmentTransition::Interrupt);
    assert(healInterrupt.authorityResult == AuthorityResult::Accepted);
    assertState(inFlightHealInterruptAuthority, inFlightHealInterruptAssignment,
        AssignmentState::Interrupted);

    Fixture pendingAddReject;
    std::shared_ptr<GroupRaidAssignmentAuthority> pendingAddRejectAuthority;
    AuthorizedAssignment pendingAddRejectAssignment;
    std::uint32_t const pendingAddRejectNow = 2200u;
    assert(PublishDirectHealAssignmentFixture(
        pendingAddReject, 23005u, 2061u, 73405u, 95u, 105u,
        pendingAddRejectNow, pendingAddRejectAuthority, pendingAddRejectAssignment, false));
    assert(!ApplyOwnerReceiptDecision(pendingAddRejectAssignment, pendingAddRejectNow + 1u,
        PendingAddOwnershipReceiptDecision::KeepPending).transitionAttempted);
    OwnerReceiptTransitionResult const pendingAddRejectResult =
        ApplyOwnerReceiptDecision(pendingAddRejectAssignment, pendingAddRejectNow + 2u,
            PendingAddOwnershipReceiptDecision::Reject);
    assert(pendingAddRejectResult.transitionAttempted);
    assert(pendingAddRejectResult.transition == OwnerAssignmentTransition::Reject);
    assert(pendingAddRejectResult.authorityResult == AuthorityResult::Accepted);
    assertState(pendingAddRejectAuthority, pendingAddRejectAssignment, AssignmentState::Rejected);

    Fixture pendingAddStart;
    std::shared_ptr<GroupRaidAssignmentAuthority> pendingAddStartAuthority;
    AuthorizedAssignment pendingAddStartAssignment;
    std::uint32_t const pendingAddStartNow = 2300u;
    assert(PublishDirectHealAssignmentFixture(
        pendingAddStart, 23006u, 2061u, 73406u, 96u, 106u,
        pendingAddStartNow, pendingAddStartAuthority, pendingAddStartAssignment, false));
    OwnerReceiptTransitionResult const pendingAddStartResult =
        ApplyOwnerReceiptDecision(pendingAddStartAssignment, pendingAddStartNow + 2u,
            PendingAddOwnershipReceiptDecision::Start);
    assert(pendingAddStartResult.transitionAttempted);
    assert(pendingAddStartResult.transition == OwnerAssignmentTransition::Start);
    assert(pendingAddStartResult.authorityResult == AuthorityResult::Accepted);
    assertState(pendingAddStartAuthority, pendingAddStartAssignment, AssignmentState::InFlight);

    Fixture inFlightAdd;
    std::shared_ptr<GroupRaidAssignmentAuthority> inFlightAddAuthority;
    AuthorizedAssignment inFlightAddAssignment;
    std::uint32_t const inFlightAddNow = 2400u;
    assert(PublishDirectHealAssignmentFixture(
        inFlightAdd, 23007u, 2061u, 73407u, 97u, 107u,
        inFlightAddNow, inFlightAddAuthority, inFlightAddAssignment, true, 1000u));
    assert(!ApplyOwnerReceiptDecision(inFlightAddAssignment, inFlightAddNow + 2u,
        InFlightAddOwnershipReceiptDecision::KeepPending).transitionAttempted);
    OwnerReceiptTransitionResult const addRenew =
        ApplyOwnerReceiptDecision(inFlightAddAssignment, inFlightAddNow + 3u,
            InFlightAddOwnershipReceiptDecision::RenewLease);
    assert(addRenew.transitionAttempted);
    assert(addRenew.transition == OwnerAssignmentTransition::RenewLease);
    assert(addRenew.authorityResult == AuthorityResult::Accepted);
    OwnerReceiptTransitionResult const addSucceed =
        ApplyOwnerReceiptDecision(inFlightAddAssignment, inFlightAddNow + 4u,
            InFlightAddOwnershipReceiptDecision::Succeed);
    assert(addSucceed.transitionAttempted);
    assert(addSucceed.transition == OwnerAssignmentTransition::Succeed);
    assert(addSucceed.authorityResult == AuthorityResult::Accepted);
    assertState(inFlightAddAuthority, inFlightAddAssignment, AssignmentState::Satisfied);

    Fixture inFlightAddInterrupt;
    std::shared_ptr<GroupRaidAssignmentAuthority> inFlightAddInterruptAuthority;
    AuthorizedAssignment inFlightAddInterruptAssignment;
    std::uint32_t const inFlightAddInterruptNow = 2500u;
    assert(PublishDirectHealAssignmentFixture(
        inFlightAddInterrupt, 23008u, 2061u, 73408u, 98u, 108u,
        inFlightAddInterruptNow, inFlightAddInterruptAuthority, inFlightAddInterruptAssignment));
    OwnerReceiptTransitionResult const addInterrupt =
        ApplyOwnerReceiptDecision(inFlightAddInterruptAssignment,
            inFlightAddInterruptNow + 2u, InFlightAddOwnershipReceiptDecision::Interrupt);
    assert(addInterrupt.transitionAttempted);
    assert(addInterrupt.transition == OwnerAssignmentTransition::Interrupt);
    assert(addInterrupt.authorityResult == AuthorityResult::Accepted);
    assertState(inFlightAddInterruptAuthority, inFlightAddInterruptAssignment,
        AssignmentState::Interrupted);
}

void TestEngineOwnsGroupRaidOwnerAssignmentEventMutation()
{
    using namespace PartyBotEngine;
    using namespace PartyBotEngine::GroupRaid;
    Fixture fixture;
    std::shared_ptr<GroupRaidAssignmentAuthority> authority;
    AuthorizedAssignment assigned;
    Guid const targetGuid = 22002u;
    std::uint32_t const spellId = 2061u;
    std::uint64_t const bindingGeneration = 78u;
    std::uint32_t const nowMs = 1200u;
    assert(PublishDirectHealAssignmentFixture(
        fixture, targetGuid, spellId, 73301u, 53u, bindingGeneration,
        nowMs, authority, assigned));

    GroupRosterCursor currentRoster;
    GroupRaidObservation currentObservation;
    std::uint32_t failureStage = 0;
    assert(CopyCurrentGroupRaidOwnerReceiptObservations(
        assigned.lifecycle.group, assigned.lifecycle.membership,
        assigned.lifecycle.sourceObservationEpoch, nowMs,
        currentRoster, currentObservation, failureStage));
    assert(failureStage == 6u);

    // The registry-backed Engine facade must reject a reused/stale Group ID
    // and a stale observation epoch before returning receipt rows.
    GroupIdentity staleGroup = assigned.lifecycle.group;
    ++staleGroup.generation;
    GroupRosterCursor staleRoster;
    GroupRaidObservation staleObservation;
    failureStage = 0;
    assert(!CopyCurrentGroupRaidOwnerReceiptObservations(
        staleGroup, assigned.lifecycle.membership,
        assigned.lifecycle.sourceObservationEpoch, nowMs,
        staleRoster, staleObservation, failureStage));
    assert(failureStage == 4u);

    ObservationEpoch staleExpectedEpoch = assigned.lifecycle.sourceObservationEpoch;
    ++staleExpectedEpoch.value;
    failureStage = 0;
    assert(!CopyCurrentGroupRaidOwnerReceiptObservations(
        assigned.lifecycle.group, assigned.lifecycle.membership,
        staleExpectedEpoch, nowMs,
        staleRoster, staleObservation, failureStage));
    assert(failureStage == 5u);

    std::vector<AuthorizedAssignment> pendingRows;
    std::vector<AuthorizedAssignment> inFlightRows;
    assert(CopyPendingGroupRaidAssignmentsForOwner(
        assigned.lifecycle.group, fixture.bot.guid, assigned.ownerBinding,
        nowMs, pendingRows));
    assert(pendingRows.empty());
    assert(CopyInFlightGroupRaidAssignmentsForOwner(
        assigned.lifecycle.group, fixture.bot.guid, assigned.ownerBinding,
        nowMs, inFlightRows));
    assert(inFlightRows.size() == 1u);

    assert(ApplyGroupRaidOwnerAssignmentTransition(
        assigned, nowMs + 10u, OwnerAssignmentTransition::Interrupt) ==
        AuthorityResult::Accepted);
    AuthorizedAssignment updated;
    assert(authority->CopyAssignment(assigned.lifecycle.id, updated));
    assert(updated.lifecycle.state == AssignmentState::Interrupted);

    // The Engine derives every event identity from the authorized row. A stale
    // Group lifetime therefore fails closed without touching the live authority.
    AuthorizedAssignment stale = assigned;
    ++stale.lifecycle.group.generation;
    assert(ApplyGroupRaidOwnerAssignmentTransition(
        stale, nowMs + 11u, OwnerAssignmentTransition::Interrupt) ==
        AuthorityResult::OwnerUnavailable);
    // A stale higher generation must not retire/replace the active authority.
    assert(GroupRaidAssignmentAuthorityRegistry::Instance().Acquire(
        assigned.lifecycle.group) == authority);
}

void TestCoreSpellTerminalRoutesGroupRaidAssignmentToEngine()
{
    using namespace PartyBotEngine;
    using namespace PartyBotEngine::GroupRaid;

    auto verify = [](std::uint32_t groupId,
                     CoreSpellTerminalStatus status,
                     CoreActionOutcome expectedOutcome,
                     bool exerciseStaleReceipts)
    {
        Fixture fixture;
        std::shared_ptr<GroupRaidAssignmentAuthority> authority;
        AuthorizedAssignment assigned;
        Guid const targetGuid = 22001u;
        std::uint32_t const spellId = 2061u;
        std::uint64_t const bindingGeneration = 77u;
        std::uint32_t const nowMs = 1000u;
        assert(PublishDirectHealAssignmentFixture(
            fixture, targetGuid, spellId, groupId, 51u, bindingGeneration,
            nowMs, authority, assigned));
        assert(authority);

        std::uint64_t const actionId = 0xabc00000ull + groupId;
        AssignmentEvent bind;
        bind.kind = AssignmentEventKind::BindAction;
        bind.group = assigned.lifecycle.group;
        bind.membership = assigned.lifecycle.membership;
        bind.id = assigned.lifecycle.id;
        bind.generation = assigned.lifecycle.generation;
        bind.actorGuid = fixture.bot.guid;
        bind.actorBinding.value = bindingGeneration;
        bind.actionId = actionId;
        bind.actionTargetGuid = targetGuid;
        bind.actionSpellId = spellId;
        bind.nowMs = nowMs + 2u;
        assert(authority->ApplyEvent(bind) == AuthorityResult::Accepted);

        CoreSpellTerminalEvent terminal;
        terminal.actionId = actionId;
        terminal.targetGuid = targetGuid;
        terminal.spellId = spellId;
        terminal.occurredAtMs = nowMs + 3u;
        terminal.status = status;
        terminal.groupRaidAssignment.groupId = groupId;
        terminal.groupRaidAssignment.groupGeneration = 51u;
        terminal.groupRaidAssignment.membershipGeneration =
            assigned.lifecycle.membership.value;
        terminal.groupRaidAssignment.assignmentId = assigned.lifecycle.id.value;
        terminal.groupRaidAssignment.assignmentGeneration =
            assigned.lifecycle.generation.value;
        terminal.groupRaidAssignment.ownerGuid = fixture.bot.guid;
        terminal.groupRaidAssignment.ownerBindingGeneration = bindingGeneration;

        PartyBotEngine::PartyBotEngine engine;
        if (exerciseStaleReceipts)
        {
            CoreSpellTerminalEvent staleBinding = terminal;
            ++staleBinding.groupRaidAssignment.ownerBindingGeneration;
            engine.NotifyCoreSpellTerminal(staleBinding);

            CoreSpellTerminalEvent staleTarget = terminal;
            ++staleTarget.targetGuid;
            engine.NotifyCoreSpellTerminal(staleTarget);

            AuthorizedAssignment unchanged;
            assert(authority->CopyAssignment(assigned.lifecycle.id, unchanged));
            assert(unchanged.lifecycle.executionActionId == actionId);
            assert(unchanged.lifecycle.lastCoreActionOutcome ==
                CoreActionOutcome::None);
        }

        engine.NotifyCoreSpellTerminal(terminal);
        AuthorizedAssignment completed;
        assert(authority->CopyAssignment(assigned.lifecycle.id, completed));
        assert(completed.lifecycle.executionActionId == 0);
        assert(completed.lifecycle.lastCoreActionId == actionId);
        assert(completed.lifecycle.lastCoreActionOutcome == expectedOutcome);

        // A duplicate native terminal must not change the completed outcome.
        engine.NotifyCoreSpellTerminal(terminal);
        AuthorizedAssignment duplicate;
        assert(authority->CopyAssignment(assigned.lifecycle.id, duplicate));
        assert(duplicate.lifecycle.lastCoreActionId == actionId);
        assert(duplicate.lifecycle.lastCoreActionOutcome == expectedOutcome);
    };

    verify(930001u, CoreSpellTerminalStatus::Succeeded,
        CoreActionOutcome::Succeeded, true);
    verify(930002u, CoreSpellTerminalStatus::Failed,
        CoreActionOutcome::Failed, false);
    verify(930003u, CoreSpellTerminalStatus::Interrupted,
        CoreActionOutcome::Interrupted, false);
}

void TestCoreSpellTerminalListenersDeliverOwnedEventsAndAreBounded()
{
    PartyBotEngine::PartyBotEngine engine;
    auto first = std::make_shared<CaptureCoreSpellTerminalListener>();
    auto late = std::make_shared<CaptureCoreSpellTerminalListener>();
    auto registering = std::make_shared<RegisterCoreSpellTerminalListenerDuringCallback>(engine, late);
    assert(engine.AddCoreSpellTerminalListener(first));
    assert(!engine.AddCoreSpellTerminalListener(first));
    assert(!engine.AddCoreSpellTerminalListener(std::shared_ptr<CoreSpellTerminalListener>()));
    assert(engine.AddCoreSpellTerminalListener(registering));
    assert(engine.GetCoreSpellTerminalListenerCount() == 2);
    CoreSpellTerminalEvent event;
    event.actionId = 0x12345678u;
    event.encounterId = 0x87654321u;
    event.targetGuid = 0x1122334455667788ull;
    event.spellId = 2061;
    event.occurredAtMs = 4567;
    event.status = CoreSpellTerminalStatus::Succeeded;
    // No DecisionContext, trace sink or EngineActionObserver participates.
    engine.NotifyCoreSpellTerminal(event);
    assert(first->events.size() == 1 && registering->events.size() == 1);
    assert(late->events.empty() && registering->registered);
    assert(first->events[0].actionId == event.actionId);
    assert(first->events[0].encounterId == event.encounterId);
    assert(first->events[0].targetGuid == event.targetGuid);
    assert(first->events[0].spellId == event.spellId);
    assert(first->events[0].occurredAtMs == event.occurredAtMs);
    assert(first->events[0].status == CoreSpellTerminalStatus::Succeeded);
    event.actionId += 1;
    event.status = CoreSpellTerminalStatus::Interrupted;
    engine.NotifyCoreSpellTerminal(event);
    assert(first->events.size() == 2 && registering->events.size() == 2);
    assert(late->events.size() == 1);
    assert(late->events[0].actionId == event.actionId);
    assert(late->events[0].status == CoreSpellTerminalStatus::Interrupted);
    std::vector<std::shared_ptr<CaptureCoreSpellTerminalListener>> extras;
    while (engine.GetCoreSpellTerminalListenerCount() < 32) {
        auto extra = std::make_shared<CaptureCoreSpellTerminalListener>();
        assert(engine.AddCoreSpellTerminalListener(extra));
        extras.push_back(extra);
    }
    assert(engine.GetCoreSpellTerminalListenerCount() == 32);
    assert(!engine.AddCoreSpellTerminalListener(std::make_shared<CaptureCoreSpellTerminalListener>()));
}
void TestActionResultListenersReceiveDispatchOutcomesWithoutTraceSinks()
{
    Fixture f;
    PartyBotEngine::PartyBotEngine engine;
    auto success = std::make_shared<TestAction>("listener_success");
    auto failure = std::make_shared<TestAction>("listener_failure");
    failure->result = ActionResult::Failed;
    assert(engine.RegisterAction(success) && engine.RegisterAction(failure));

    auto listener = std::make_shared<CaptureActionResultListener>();
    assert(engine.AddActionResultListener(listener));
    assert(engine.GetActionResultListenerCount() == 1);
    assert(!engine.AddActionResultListener(listener));
    assert(!engine.AddActionResultListener(std::shared_ptr<ActionResultListener>()));

    auto trigger = std::make_shared<TestTrigger>("listener_outcomes");
    trigger->generated.push_back(Candidate(
        "listener_success", 20.0f, ActionChannel::Utility));
    trigger->generated.push_back(Candidate(
        "listener_failure", 10.0f, ActionChannel::Movement));
    auto strategy = std::make_shared<Strategy>("listener_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    // No ReservationTraceSink or EngineActionObserver is installed. Listener
    // delivery must not depend on diagnostics being enabled.
    DecisionReport report = engine.Evaluate(f.context);
    assert(report.selectedIndices.size() == 2);
    engine.ExecuteSelected(f.context, report);

    assert(listener->events.size() == 2);
    ActionResultEvent const& first = listener->events[0];
    ActionResultEvent const& second = listener->events[1];
    assert(first.attempted && first.result == ActionResult::Success);
    assert(first.reason == "adapter_returned_success");
    assert(first.candidate.actionName == "listener_success");
    assert(first.actionId != 0 && first.actionId == first.candidate.actionId);
    assert(first.snapshotEpoch == f.snapshot.epoch && first.occurredAtMs == f.context.nowMs);
    assert(second.attempted && second.result == ActionResult::Failed);
    assert(second.reason == "action_execution_not_successful");
    assert(second.candidate.actionName == "listener_failure");
    assert(second.actionId != 0 && second.actionId == second.candidate.actionId);
}

void TestActionResultListenersAreBoundedAndSnapshotDuringDispatch()
{
    Fixture f;
    PartyBotEngine::PartyBotEngine engine;
    auto action = std::make_shared<TestAction>("listener_mutation");
    auto nextAction = std::make_shared<TestAction>("listener_mutation_next");
    assert(engine.RegisterAction(action) && engine.RegisterAction(nextAction));
    auto first = std::make_shared<CaptureActionResultListener>();
    auto second = std::make_shared<CaptureActionResultListener>();
    assert(engine.AddActionResultListener(first));

    class RegisterDuringCallback final : public ActionResultListener {
    public:
        RegisterDuringCallback(::PartyBotEngine::PartyBotEngine& engine,
                               std::shared_ptr<ActionResultListener> next)
            : engine(engine), next(std::move(next)) {}
        void OnActionResult(DecisionContext const&,
                            ActionResultEvent const&) override {
            if (!registered) {
                assert(engine.AddActionResultListener(next));
                registered = true;
            }
        }
        ::PartyBotEngine::PartyBotEngine& engine;
        std::shared_ptr<ActionResultListener> next;
        bool registered = false;
    };
    auto registering = std::make_shared<RegisterDuringCallback>(engine, second);
    assert(engine.AddActionResultListener(registering));

    auto trigger = std::make_shared<TestTrigger>("listener_mutation_trigger");
    trigger->generated.push_back(Candidate(
        "listener_mutation", 20.0f, ActionChannel::Utility));
    trigger->generated.push_back(Candidate(
        "listener_mutation_next", 10.0f, ActionChannel::Movement));
    auto strategy = std::make_shared<Strategy>("listener_mutation_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport report = engine.Evaluate(f.context);
    engine.ExecuteSelected(f.context, report);
    assert(first->events.size() == 2);
    assert(second->events.size() == 1);
    assert(second->events[0].candidate.actionName == "listener_mutation_next");
    assert(engine.GetActionResultListenerCount() == 3);

    std::vector<std::shared_ptr<ActionResultListener>> extras;
    while (engine.GetActionResultListenerCount() < 32) {
        auto extra = std::make_shared<CaptureActionResultListener>();
        assert(engine.AddActionResultListener(extra));
        extras.push_back(extra);
    }
    assert(engine.GetActionResultListenerCount() == 32);
    assert(!engine.AddActionResultListener(
        std::make_shared<CaptureActionResultListener>()));
}

void TestCandidateTraceSelectionPreservesArbitrationSelectionAfterExecution()
{
    DecisionReport report;
    auto add = [&report](float priority, CandidateStatus status) {
        CandidateEvaluation evaluation;
        evaluation.candidate.finalPriority = priority;
        evaluation.status = status;
        report.candidates.push_back(evaluation);
    };

    add(70.0f, CandidateStatus::NotSelected);    // index 0
    add(10.0f, CandidateStatus::Executed);       // index 1, selected originally
    add(99.0f, CandidateStatus::RejectedMissingAction); // index 2
    add(90.0f, CandidateStatus::ExecutionFailed); // index 3, selected originally
    add(80.0f, CandidateStatus::RejectedImpossible); // index 4
    add(std::numeric_limits<float>::quiet_NaN(), CandidateStatus::RejectedInvalidPriority); // index 5
    report.selectedIndices = {1, 3};

    std::vector<std::size_t> const selected =
        SelectPriorityCandidateEvaluationIndices(report, 3);
    assert(selected.size() == 3);
    assert(selected[0] == 3); // A selected action remains first after execution failure.
    assert(selected[1] == 1); // Then the other selected action, despite lower priority.
    assert(selected[2] == 2); // Highest-priority unselected alternative.
    assert(SelectPriorityCandidateEvaluationIndices(report, 0).empty());
    assert(SelectPriorityCandidateEvaluationIndices(report, 20).size() == 6);

    DecisionSummary const summary = SummarizeDecisionReport(report);
    assert(summary.candidateCount == 6);
    assert(summary.selectedCount == 2);
    assert(summary.candidateDetailLimit == DecisionReport::MaxCandidateTraceRows);
    assert(summary.candidateDetailOmitted == 3);
}

void TestDecisionSummaryCountsAllArbitrationOutcomes()
{
    DecisionReport report;
    report.selectedIndices = {0, 1, 2};

    auto add = [&report](CandidateStatus status, char const* reason) {
        CandidateEvaluation evaluation;
        evaluation.status = status;
        evaluation.reason = reason ? reason : "";
        report.candidates.push_back(evaluation);
    };

    add(CandidateStatus::Selected, "");
    add(CandidateStatus::Executed, "");
    add(CandidateStatus::ExecutionFailed, "adapter_failed");
    add(CandidateStatus::NotSelected, "lower_priority_same_channel");
    add(CandidateStatus::RejectedMissingAction, "action_not_registered");
    add(CandidateStatus::RejectedImpossible, "out_of_range");
    add(CandidateStatus::RejectedUseless, "already_full_health");
    add(CandidateStatus::RejectedMultiplier, "hard_safety_veto");
    add(CandidateStatus::RejectedInvalidPriority, "non_finite_final_priority");
    add(CandidateStatus::RejectedThreatUnknown, "threat_impact_unknown");
    add(CandidateStatus::RejectedThreatBudget, "threat_budget_exceeded");
    // NotSelected without the channel-arbitration reason is not a channel loser.
    add(CandidateStatus::NotSelected, "other_not_selected");
    add(CandidateStatus::Queued, "pending_action_queued");

    DecisionSummary const summary = SummarizeDecisionReport(report);
    assert(summary.candidateCount == 13);
    assert(summary.selectedCount == 3);
    assert(summary.channelLoserCount == 1);
    assert(summary.missingActionCount == 1);
    assert(summary.impossibleCount == 1);
    assert(summary.uselessCount == 1);
    assert(summary.multiplierVetoCount == 1);
    assert(summary.invalidPriorityCount == 1);
    assert(summary.threatUnknownCount == 1);
    assert(summary.threatBudgetVetoCount == 1);
    assert(summary.executedCount == 1);
    assert(summary.executionFailedCount == 1);
    assert(summary.pendingQueuedCount == 1);
}

void TestPriorityAndChannelArbitration() {
    Fixture f; PartyBotEngine::PartyBotEngine engine;
    auto heal = std::make_shared<TestAction>("heal");
    auto shield = std::make_shared<TestAction>("shield");
    auto move = std::make_shared<TestAction>("move");
    assert(engine.RegisterAction(heal)); assert(engine.RegisterAction(shield)); assert(engine.RegisterAction(move));
    auto trigger = std::make_shared<TestTrigger>("party_needs_help");
    trigger->generated.push_back(Candidate("heal", 10.0f, ActionChannel::GlobalCooldown));
    trigger->generated.push_back(Candidate("shield", 8.0f, ActionChannel::GlobalCooldown));
    trigger->generated.push_back(Candidate("move", 4.0f, ActionChannel::Movement));
    auto strategy = std::make_shared<Strategy>("healer"); strategy->AddTrigger(trigger); engine.AddStrategy(strategy);
    engine.AddMultiplier(std::make_shared<TestMultiplier>("emergency_boost", 2.0f));
    DecisionReport report = engine.Evaluate(f.context);
    assert(report.snapshotEpoch == 7 && report.selectedIndices.size() == 2);
    assert(report.candidates[report.selectedIndices[0]].candidate.actionName == "heal");
    assert(report.candidates[report.selectedIndices[1]].candidate.actionName == "move");
    assert(report.candidates[1].reason == "lower_priority_same_channel");
    assert(heal->executeCount == 0 && shield->executeCount == 0 && move->executeCount == 0);
    engine.ExecuteSelected(f.context, report);
    assert(heal->executeCount == 1 && shield->executeCount == 0 && move->executeCount == 1);
    assert(report.candidates[report.selectedIndices[0]].status == CandidateStatus::Executed);
}
void TestEligibilityRejections() {
    Fixture f; PartyBotEngine::PartyBotEngine engine;
    auto impossible = std::make_shared<TestAction>("impossible"); impossible->possible = false;
    auto useless = std::make_shared<TestAction>("useless"); useless->useful = false;
    assert(engine.RegisterAction(impossible) && engine.RegisterAction(useless));
    auto trigger = std::make_shared<TestTrigger>("eligibility");
    trigger->generated.push_back(Candidate("impossible", 10.0f, ActionChannel::GlobalCooldown));
    trigger->generated.push_back(Candidate("useless", 9.0f, ActionChannel::GlobalCooldown));
    trigger->generated.push_back(Candidate("missing", 8.0f, ActionChannel::GlobalCooldown));
    auto strategy = std::make_shared<Strategy>("test"); strategy->AddTrigger(trigger); engine.AddStrategy(strategy);
    DecisionReport report = engine.Evaluate(f.context);
    assert(report.selectedIndices.empty());
    assert(report.candidates[0].status == CandidateStatus::RejectedImpossible);
    assert(report.candidates[0].reason == "test_impossible");
    assert(report.candidates[1].status == CandidateStatus::RejectedUseless);
    assert(report.candidates[1].reason == "test_useless");
    assert(report.candidates[2].status == CandidateStatus::RejectedMissingAction);
}
PartySnapshot MakeHostileOwnershipSnapshot()
{
    PartySnapshot snapshot;
    snapshot.groupId = 71;
    snapshot.mapId = 33;
    snapshot.instanceId = 7;
    snapshot.epoch = 1;
    snapshot.capturedAtMs = 1000;
    snapshot.hostilesComplete = true;

    PartyMemberSnapshot mainTank;
    mainTank.guid = 1001;
    mainTank.roleId = static_cast<std::uint8_t>(PartyRole::MainTank);
    mainTank.mapId = snapshot.mapId;
    mainTank.instanceId = snapshot.instanceId;
    mainTank.online = true;
    mainTank.alive = true;
    mainTank.inCombat = true;
    mainTank.isMainTank = true;
    mainTank.victimGuid = 9000;
    mainTank.victimAttackable = true;
    snapshot.members.push_back(mainTank);

    PartyMemberSnapshot offTank;
    offTank.guid = 1002;
    offTank.roleId = static_cast<std::uint8_t>(PartyRole::Tank);
    offTank.mapId = snapshot.mapId;
    offTank.instanceId = snapshot.instanceId;
    offTank.online = true;
    offTank.alive = true;
    snapshot.members.push_back(offTank);

    PartyMemberSnapshot secondTank = offTank;
    secondTank.guid = 1003;
    snapshot.members.push_back(secondTank);

    PartyMemberSnapshot dps;
    dps.guid = 1004;
    dps.roleId = static_cast<std::uint8_t>(PartyRole::RangedDamage);
    dps.mapId = snapshot.mapId;
    dps.instanceId = snapshot.instanceId;
    dps.online = true;
    dps.alive = true;
    dps.victimGuid = 9001;
    snapshot.members.push_back(dps);

    PartyMemberSnapshot healer;
    healer.guid = 1005;
    healer.roleId = static_cast<std::uint8_t>(PartyRole::Healer);
    healer.mapId = snapshot.mapId;
    healer.instanceId = snapshot.instanceId;
    healer.online = true;
    healer.alive = true;
    healer.victimGuid = 9002;
    snapshot.members.push_back(healer);

    HostileSnapshot primary;
    primary.guid = 9000;
    primary.victimGuid = mainTank.guid;
    primary.alive = true;
    snapshot.hostiles.push_back(primary);

    HostileSnapshot secondary;
    secondary.guid = 9001;
    secondary.victimGuid = dps.guid;
    secondary.alive = true;
    snapshot.hostiles.push_back(secondary);

    HostileSnapshot healerPeel;
    healerPeel.guid = 9002;
    healerPeel.victimGuid = healer.guid;
    healerPeel.alive = true;
    snapshot.hostiles.push_back(healerPeel);
    return snapshot;
}

void TestPartyCoordinatorLeasePinsWeakRegistryLifetime()
{
    std::shared_ptr<PartyCoordinator> coordinator =
        std::make_shared<PartyCoordinator>();
    std::weak_ptr<PartyCoordinator> weakCoordinator = coordinator;
    PartyCoordinatorLease empty;
    assert(!empty && empty == nullptr);

    PartyCoordinatorLease lease = coordinator;
    PartyCoordinatorLease copied = lease;
    assert(lease.IsValid() && copied.IsValid());
    assert(lease == copied);
    assert(lease == coordinator);
    assert(coordinator == copied);

    coordinator.reset();
    assert(!weakCoordinator.expired());
    lease.Reset();
    assert(!weakCoordinator.expired());
    copied.Reset();
    assert(weakCoordinator.expired());
    assert(!lease && lease == nullptr);
}

void TestPartyCoordinatorCommandAccessUsesExactShard()
{
    using namespace PartyBotEngine;
    std::uint32_t const groupId = 900196u;
    std::uint32_t const mapId = 96u;
    std::uint32_t const instanceId = 196u;
    std::uint32_t const foreignMapId = 97u;

    std::shared_ptr<PartyCoordinator> exact =
        GetOrCreatePartyCoordinator(groupId, mapId, instanceId);
    std::shared_ptr<PartyCoordinator> foreignMap =
        GetOrCreatePartyCoordinator(groupId, foreignMapId, instanceId);
    assert(exact && foreignMap);

    PartyCoordinatorShardIdentity exactIdentity;
    exactIdentity.incarnationId =
        GetPartyCoordinatorIncarnationId(groupId, mapId, instanceId);
    exactIdentity.groupId = groupId;
    exactIdentity.mapId = mapId;
    exactIdentity.instanceId = instanceId;
    assert(exactIdentity.IsValid());

    PartyCoordinatorShardIdentity wrongMapIdentity = exactIdentity;
    wrongMapIdentity.mapId = foreignMapId;
    PartyCoordinatorCommandAccess exactAccess(exactIdentity);
    PartyCoordinatorCommandAccess wrongMapAccess(wrongMapIdentity);

    PartySnapshot snapshot = MakeHostileOwnershipSnapshot();
    snapshot.groupId = groupId;
    snapshot.mapId = mapId;
    snapshot.instanceId = instanceId;
    for (PartyMemberSnapshot& member : snapshot.members)
    {
        member.mapId = mapId;
        member.instanceId = instanceId;
    }
    EncounterTransition const started =
        exact->ObserveEncounter(snapshot, 1000u, 30000u);
    assert(started.kind == EncounterTransitionKind::Started);
    assert(exactAccess.TryAdmitEncounterTraceEvent(
        started.encounterId, EncounterTraceEventClass::Important) ==
        EncounterTraceAdmission::Accepted);
    std::uint32_t const traceSequence = exactAccess.NextEncounterSequence();
    assert(traceSequence != 0u);
    assert(wrongMapAccess.TryAdmitEncounterTraceEvent(
        started.encounterId, EncounterTraceEventClass::Important) ==
        EncounterTraceAdmission::Suppressed);
    assert(wrongMapAccess.NextEncounterSequence() == 0u);

    Reservation healReservation;
    healReservation.type = ReservationType::Heal;
    healReservation.targetGuid = 9100u;
    healReservation.ownerGuid = 1002u;
    healReservation.expiresAtMs = 5000u;
    healReservation.amount = 45u;
    healReservation.spellId = 2061u;
    healReservation.actionId = exactAccess.NextActionId();
    assert(healReservation.actionId != 0u);
    assert(exactAccess.TryReserve(healReservation, 1000u));
    assert(exactAccess.HasReservation(
        ReservationType::Heal, 9100u, 0u, 1000u));
    assert(exactAccess.GetReservedAmount(
        ReservationType::Heal, 9100u, 0u, 1000u) == 45u);
    assert(wrongMapAccess.HasReservation(
        ReservationType::Heal, 9100u, 0u, 1000u));
    assert(wrongMapAccess.GetReservedAmount(
        ReservationType::Heal, 9100u, 0u, 1000u) == 0xffffffffu);
    assert(!wrongMapAccess.TryReserve(healReservation, 1000u));
    assert(exactAccess.ReleaseReservation(
        ReservationType::Heal, 9100u, 1002u,
        healReservation.actionId, healReservation.spellId));
    assert(exactAccess.GetReservedAmount(
        ReservationType::Heal, 9100u, 0u, 1000u) == 0u);

    exact->ReconcileFormationAssignments(snapshot);
    assert(exactAccess.GetFormationSlot(1002u) ==
        exact->GetFormationSlot(1002u));

    assert(exactAccess.TryAssignHostile(
        9001u, 1002u, HostileAssignmentKind::SplitAdd,
        snapshot, 5000u, 1000u));
    HostileOwnershipLease lease;
    assert(exactAccess.GetHostileAssignment(9001u, 1000u, lease));
    assert(lease.ownerGuid == 1002u);
    assert(lease.kind == HostileAssignmentKind::SplitAdd);
    assert(exactAccess.IsHostileAssignmentCurrent(
        9001u, 1002u, lease.leaseId, snapshot, 1000u));
    assert(exactAccess.RenewHostileAssignment(
        9001u, 1002u, lease.leaseId, snapshot, 6000u, 1100u));
    assert(exactAccess.IsHostileAssignmentCurrent(
        9001u, 1002u, lease.leaseId, snapshot, 1100u));
    assert(!wrongMapAccess.IsHostileAssignmentCurrent(
        9001u, 1002u, lease.leaseId, snapshot, 1100u));
    exactAccess.ReconcileHostileAssignments(snapshot, 1200u);
    assert(exactAccess.IsHostileAssignmentCurrent(
        9001u, 1002u, lease.leaseId, snapshot, 1200u));
    assert(!wrongMapAccess.TryAssignHostile(
        9002u, 1002u, HostileAssignmentKind::TankPeel,
        snapshot, 5000u, 1000u));
    assert(!wrongMapAccess.GetHostileAssignment(9001u, 1000u, lease));

    ActionId const actionId = exactAccess.NextActionId();
    assert(actionId != 0u);
    ThreatReservation reservation;
    reservation.ownerGuid = 1002u;
    reservation.threatOwnerGuid = 1002u;
    reservation.hostileGuid = 9001u;
    reservation.actionId = actionId;
    reservation.threatPoints = 12.5f;
    reservation.expiresAtMs = 5000u;
    assert(exactAccess.TryReserveThreatImpact(reservation, 1000u));
    assert(exact->GetReservedThreatImpact(9001u, 1002u, 0u, 1000u) == 12.5f);
    assert(exactAccess.GetReservedThreatImpact(
        9001u, 1002u, 0u, 1000u) == 12.5f);

    wrongMapAccess.ReleaseThreatAction(actionId);
    assert(!wrongMapAccess.TryReserveThreatImpact(reservation, 1000u));
    assert(exact->GetReservedThreatImpact(9001u, 1002u, 0u, 1000u) == 12.5f);
    exactAccess.ReleaseThreatAction(actionId);
    assert(exact->GetReservedThreatImpact(9001u, 1002u, 0u, 1000u) == 0.0f);
    exact->SetSnapshot(snapshot);
    assert(exact->GetSnapshotIfFresh(1000u, 1000u) != nullptr);
    exactAccess.InvalidateSnapshot();
    assert(exact->GetSnapshotIfFresh(1000u, 1000u) == nullptr);

    std::uint64_t const staleIncarnation = exactIdentity.incarnationId;
    exact.reset();
    assert(GetPartyCoordinatorIncarnationId(groupId, mapId, instanceId) == 0u);
    std::shared_ptr<PartyCoordinator> replacement =
        GetOrCreatePartyCoordinator(groupId, mapId, instanceId);
    assert(replacement);
    std::uint64_t const replacementIncarnation =
        GetPartyCoordinatorIncarnationId(groupId, mapId, instanceId);
    assert(replacementIncarnation != 0u);
    assert(replacementIncarnation != staleIncarnation);
    assert(exactAccess.NextActionId() == 0u);
    assert(exactAccess.NextEncounterSequence() == 0u);
    assert(exactAccess.TryAdmitEncounterTraceEvent(
        started.encounterId, EncounterTraceEventClass::Important) ==
        EncounterTraceAdmission::Suppressed);
    assert(!exactAccess.TryReserveThreatImpact(reservation, 1000u));

    PartyCoordinatorShardIdentity replacementIdentity = exactIdentity;
    replacementIdentity.incarnationId = replacementIncarnation;
    PartyCoordinatorCommandAccess replacementAccess(replacementIdentity);
    assert(replacementAccess.NextActionId() != 0u);

    PartyCoordinator privateFixtureCoordinator;
    PartyCoordinatorShardIdentity privateIdentity = exactIdentity;
    privateIdentity.incarnationId = privateFixtureCoordinator.GetIncarnationId();
    PartyCoordinatorCommandAccess privateAccess(
        privateFixtureCoordinator, privateIdentity);
    assert(privateAccess.NextActionId() != 0u);
    assert(GetPartyCoordinatorIncarnationId(groupId, mapId, instanceId) ==
        replacementIncarnation);
}

void TestHostileOwnershipLeasesEnforceExclusiveRolesAndSplitTargets()
{
    PartyCoordinator coordinator;
    PartySnapshot snapshot = MakeHostileOwnershipSnapshot();
    EncounterTransition const started =
        coordinator.ObserveEncounter(snapshot, 1000, 30000);
    assert(started.kind == EncounterTransitionKind::Started);
    assert(started.encounterId != 0);

    assert(coordinator.TryAssignHostile(
        9000, 1001, HostileAssignmentKind::MainTankPrimary,
        snapshot, 5000, 1000));
    assert(coordinator.TryAssignHostile(
        9002, 1002, HostileAssignmentKind::TankPeel,
        snapshot, 5000, 1000));
    assert(coordinator.TryAssignHostile(
        9001, 1002, HostileAssignmentKind::SplitAdd,
        snapshot, 5000, 1000));
    assert(coordinator.GetHostileAssignmentCount() == 3);

    // A hostile has one owner, even when another Tank proposes a valid split.
    assert(!coordinator.TryAssignHostile(
        9001, 1003, HostileAssignmentKind::SplitAdd,
        snapshot, 5000, 1100));
    assert(!coordinator.TryAssignHostile(
        9002, 1003, HostileAssignmentKind::TankPeel,
        snapshot, 5000, 1100));
    // The primary Main Tank target cannot be claimed as a peel/split by an add Tank.
    assert(!coordinator.TryAssignHostile(
        9000, 1002, HostileAssignmentKind::TankPeel,
        snapshot, 5000, 1100));
    assert(!coordinator.TryAssignHostile(
        9000, 1002, HostileAssignmentKind::SplitAdd,
        snapshot, 5000, 1100));
    assert(!coordinator.TryAssignHostile(
        9001, 1001, HostileAssignmentKind::MainTankPrimary,
        snapshot, 5000, 1100));

    // Role gates keep DPS/healer members from claiming Tank work.
    assert(!coordinator.TryAssignHostile(
        9002, 1004, HostileAssignmentKind::TankPeel,
        snapshot, 5000, 1100));
    assert(!coordinator.TryAssignHostile(
        9002, 1005, HostileAssignmentKind::TankPeel,
        snapshot, 5000, 1100));

    // A secondary add may still be attacking the Main Tank; the off-tank can
    // explicitly split it as long as it is not the Main Tank's primary hostile.
    PartyCoordinator mainTankAddCoordinator;
    PartySnapshot mainTankAddSnapshot = snapshot;
    mainTankAddSnapshot.hostiles[1].victimGuid = 1001;
    EncounterTransition const mainTankAddStarted =
        mainTankAddCoordinator.ObserveEncounter(mainTankAddSnapshot, 1000, 30000);
    assert(mainTankAddStarted.kind == EncounterTransitionKind::Started);
    assert(mainTankAddCoordinator.TryAssignHostile(
        9001, 1002, HostileAssignmentKind::SplitAdd,
        mainTankAddSnapshot, 5000, 1000));
    assert(!mainTankAddCoordinator.ReconcileHostileAssignments(
        mainTankAddSnapshot, 1100));
    assert(mainTankAddCoordinator.GetHostileAssignmentCount() == 1);
    HostileOwnershipLease mainTankAddLease;
    assert(mainTankAddCoordinator.GetHostileAssignment(9001, 1100, mainTankAddLease));
    assert(mainTankAddLease.ownerGuid == 1002 &&
        mainTankAddLease.kind == HostileAssignmentKind::SplitAdd);

    HostileOwnershipLease lease;
    assert(coordinator.GetHostileAssignment(9000, 1100, lease));
    assert(lease.ownerGuid == 1001 &&
        lease.kind == HostileAssignmentKind::MainTankPrimary);
    assert(coordinator.GetHostileAssignment(9001, 1100, lease));
    assert(lease.ownerGuid == 1002 &&
        lease.kind == HostileAssignmentKind::SplitAdd &&
        lease.mainTankTargetGuid == 9000);
    assert(coordinator.HasHostileAssignment(9001, 1001, 1100));
    assert(!coordinator.HasHostileAssignment(9001, 1002, 1100));

    // Reclaim by the same owner refreshes one lease instead of duplicating it.
    assert(coordinator.TryAssignHostile(
        9001, 1002, HostileAssignmentKind::SplitAdd,
        snapshot, 6000, 1200));
    assert(coordinator.GetHostileAssignmentCount() == 3);

    // An incomplete hostile scan cannot revoke existing ownership.
    PartySnapshot incomplete = snapshot;
    incomplete.epoch = 2;
    incomplete.hostilesComplete = false;
    assert(!coordinator.ReconcileHostileAssignments(incomplete, 1300));
    assert(coordinator.GetHostileAssignmentCount() == 3);

    // A complete scan releases a despawned hostile and a split whose observed
    // victim changed. The Main Tank primary assignment remains valid.
    PartySnapshot changed = snapshot;
    changed.epoch = 3;
    changed.hostiles.erase(changed.hostiles.begin() + 2);
    changed.hostiles[1].victimGuid = 1005;
    changed.members[4].victimGuid = 0;
    assert(coordinator.ReconcileHostileAssignments(changed, 1400));
    assert(coordinator.GetHostileAssignmentCount() == 1);
    assert(coordinator.GetHostileAssignment(9000, 1400, lease));
    assert(!coordinator.GetHostileAssignment(9001, 1400, lease));
    assert(!coordinator.GetHostileAssignment(9002, 1400, lease));
    assert(coordinator.HasReservation(ReservationType::Target, 9000, 0, 1400));
    assert(!coordinator.HasReservation(ReservationType::Target, 9001, 0, 1400));
    assert(!coordinator.HasReservation(ReservationType::Target, 9002, 0, 1400));

    // Target switching by the Main Tank invalidates MainTankPrimary; the
    // coordinator never carries that owner into a different hostile.
    changed.members[0].victimGuid = 9001;
    changed.members[0].victimAttackable = true;
    changed.hostiles[0].victimGuid = 1001;
    assert(coordinator.ReconcileHostileAssignments(changed, 1500));
    assert(coordinator.GetHostileAssignmentCount() == 0);

    // CC and death are authoritative only in a complete same-shard scan.
    HostileSnapshot nextAdd;
    nextAdd.guid = 9003;
    nextAdd.victimGuid = 1005;
    nextAdd.alive = true;
    changed.hostiles.push_back(nextAdd);
    assert(coordinator.TryAssignHostile(
        9003, 1002, HostileAssignmentKind::TankPeel,
        changed, 6000, 1600));
    changed.epoch = 4;
    changed.hostiles.back().crowdControlProtected = true;
    assert(coordinator.ReconcileHostileAssignments(changed, 1700));
    assert(coordinator.GetHostileAssignmentCount() == 0);

    changed.hostiles.back().crowdControlProtected = false;
    assert(coordinator.TryAssignHostile(
        9003, 1002, HostileAssignmentKind::TankPeel,
        changed, 6000, 1800));
    changed.epoch = 5;
    changed.hostiles.back().alive = false;
    assert(coordinator.ReconcileHostileAssignments(changed, 1900));
    assert(coordinator.GetHostileAssignmentCount() == 0);

    // A missing owner is also removed once the hostile closure is complete.
    changed.hostiles.back().alive = true;
    assert(coordinator.TryAssignHostile(
        9003, 1002, HostileAssignmentKind::TankPeel,
        changed, 6000, 2000));
    changed.members.erase(changed.members.begin() + 1);
    changed.epoch = 6;
    assert(coordinator.ReconcileHostileAssignments(changed, 2100));
    assert(coordinator.GetHostileAssignmentCount() == 0);
}

void TestHostileOwnershipLeasesExpireAndCloseWithEncounter()
{
    PartyCoordinator coordinator;
    PartySnapshot snapshot = MakeHostileOwnershipSnapshot();
    std::uint32_t const start = 0xfffffff0u;
    // Zero is a valid wrapped deadline, not an empty-lease sentinel.
    std::uint32_t const expiry = 0u;
    EncounterTransition const started =
        coordinator.ObserveEncounter(snapshot, start, 30000);
    assert(started.kind == EncounterTransitionKind::Started);
    assert(coordinator.TryAssignHostile(
        9000, 1001, HostileAssignmentKind::MainTankPrimary,
        snapshot, expiry, start));

    HostileOwnershipLease lease;
    assert(coordinator.GetHostileAssignment(9000, 0xfffffff8u, lease));
    assert(coordinator.GetHostileAssignmentCount() == 1);
    coordinator.PruneExpired(0u);
    assert(coordinator.GetHostileAssignmentCount() == 0);
    assert(!coordinator.HasReservation(ReservationType::Target, 9000, 0, 0u));

    // A fresh lease is removed by the matching owner release and also by the
    // encounter terminal; reservations never leak to a successor encounter.
    assert(coordinator.TryAssignHostile(
        9000, 1001, HostileAssignmentKind::MainTankPrimary,
        snapshot, 0x80u, 0x20u));
    assert(coordinator.GetHostileAssignmentCount() == 1);
    coordinator.ReleaseOwner(1001);
    assert(coordinator.GetHostileAssignmentCount() == 0);
    assert(!coordinator.HasReservation(ReservationType::Target, 9000, 0, 0x21u));
    EncounterTransition const ownerReleased =
        coordinator.CloseEncounter(0x25u, "owner_release_test");
    assert(ownerReleased.kind == EncounterTransitionKind::Ended);

    EncounterTransition const secondStarted =
        coordinator.ObserveEncounter(snapshot, 0x30u, 30000);
    assert(secondStarted.kind == EncounterTransitionKind::Started);
    assert(coordinator.TryAssignHostile(
        9000, 1001, HostileAssignmentKind::MainTankPrimary,
        snapshot, 0x80u, 0x30u));
    assert(coordinator.GetHostileAssignmentCount() == 1);

    // Generic target-reservation renewal keeps the typed lease deadline in sync.
    Reservation renewal;
    renewal.type = ReservationType::Target;
    renewal.targetGuid = 9000;
    renewal.ownerGuid = 1001;
    renewal.expiresAtMs = 0x90u;
    assert(coordinator.TryReserve(renewal, 0x35u));
    HostileOwnershipLease renewedLease;
    assert(coordinator.GetHostileAssignment(9000, 0x36u, renewedLease));
    assert(renewedLease.expiresAtMs == 0x90u);

    // Both target-release APIs remove the ownership lease as well as its
    // generic arbitration row; no orphan reservation can block a later claim.
    assert(coordinator.ReleaseReservation(
        ReservationType::Target, 9000, 1001));
    assert(coordinator.GetHostileAssignmentCount() == 0);
    assert(!coordinator.HasReservation(ReservationType::Target, 9000, 0, 0x40u));

    assert(coordinator.TryAssignHostile(
        9000, 1001, HostileAssignmentKind::MainTankPrimary,
        snapshot, 0x90u, 0x41u));
    assert(coordinator.ReleaseReservationsForTarget(9000));
    assert(coordinator.GetHostileAssignmentCount() == 0);
    assert(!coordinator.HasReservation(ReservationType::Target, 9000, 0, 0x42u));

    assert(coordinator.TryAssignHostile(
        9000, 1001, HostileAssignmentKind::MainTankPrimary,
        snapshot, 0x90u, 0x43u));
    EncounterTransition const ended = coordinator.CloseEncounter(0x50u, "test_close");
    assert(ended.kind == EncounterTransitionKind::Ended);
    assert(coordinator.GetHostileAssignmentCount() == 0);
    assert(!coordinator.HasReservation(ReservationType::Target, 9000, 0, 0x50u));
}


void TestTankDpsDecisionsConsumeHostileLeases()
{
    PartySnapshot snapshot = MakeHostileOwnershipSnapshot();
    snapshot.hostiles.erase(snapshot.hostiles.begin() + 2); // MT primary + one add
    snapshot.hostiles[1].victimGuid = 1001; // secondary add is attacking Main Tank
    snapshot.members[0].victimAttackable = true;
    snapshot.members[1].victimGuid = 0;
    snapshot.members[1].selectionGuid = 0;
    snapshot.members[2].victimGuid = 0;
    snapshot.members[2].selectionGuid = 0;
    snapshot.members[3].victimGuid = 0;
    snapshot.hostilesComplete = true;

    PartyCoordinator coordinator;
    EncounterTransition const started =
        coordinator.ObserveEncounter(snapshot, 1000, 30000);
    assert(started.kind == EncounterTransitionKind::Started);

    // Pure Engine adapters keep this unit harness independent of Core headers.
    // The Core Select/Attack adapters use the same Coordinator lease predicate
    // again during their final map-thread dispatch checks.
    class NoThreatTargetAction final : public Action
    {
    public:
        explicit NoThreatTargetAction(std::string name) : m_name(name) {}
        std::string const& GetName() const override { return m_name; }
        bool IsPossible(DecisionContext const&, ActionCandidate const&,
                        std::string&) const override { return true; }
        bool IsUseful(DecisionContext const&, ActionCandidate const&,
                      std::string&) const override { return true; }
        ActionResult Execute(DecisionContext&, ActionCandidate const&) override
        { return ActionResult::Success; }
        ThreatImpactEstimate EstimateThreatImpact(
            DecisionContext const& context, ActionCandidate const&) const override
        {
            ThreatImpactEstimate estimate;
            estimate.completeness = ThreatImpactCompleteness::NoThreat;
            estimate.snapshotEpoch = context.snapshot.epoch;
            estimate.reason = "test_target_request_no_threat";
            return estimate;
        }
    private:
        std::string m_name;
    };

    auto installTankPolicy = [](PartyBotEngine::PartyBotEngine& engine) {
        assert(engine.RegisterAction(std::shared_ptr<Action>(
            new NoThreatTargetAction("core_select_hostile_target"))));
        assert(engine.RegisterAction(std::shared_ptr<Action>(
            new NoThreatTargetAction("core_attack_target"))));
        std::shared_ptr<Strategy> strategy(new Strategy("tank_lease_arbitration"));
        strategy->AddTrigger(std::shared_ptr<Trigger>(new TankThreatTrigger()));
        engine.AddStrategy(strategy);
    };

    PartyBotEngine::PartyBotEngine firstTankEngine;
    installTankPolicy(firstTankEngine);
    DecisionContext firstTankContext(
        snapshot, snapshot.members[1], coordinator, 1100);
    DecisionReport firstTankReport = firstTankEngine.Evaluate(firstTankContext);
    assert(firstTankReport.candidates.size() == 1);
    assert(firstTankReport.selectedIndices.size() == 1);
    std::size_t const firstIndex = firstTankReport.selectedIndices[0];
    ActionCandidate const firstCandidate =
        firstTankReport.candidates[firstIndex].candidate;
    assert(firstCandidate.targetGuid == 9001);
    assert(firstCandidate.hostileAssignmentKind ==
        static_cast<std::uint8_t>(HostileAssignmentKind::SplitAdd));
    assert(firstCandidate.hostileLeaseId != 0);

    HostileOwnershipLease primaryLease;
    assert(coordinator.GetHostileAssignment(9000, 1100, primaryLease));
    assert(primaryLease.ownerGuid == 1001);
    assert(primaryLease.kind == HostileAssignmentKind::MainTankPrimary);
    HostileOwnershipLease splitLease;
    assert(coordinator.GetHostileAssignment(9001, 1100, splitLease));
    assert(splitLease.ownerGuid == 1002);
    assert(splitLease.kind == HostileAssignmentKind::SplitAdd);
    assert(splitLease.leaseId == firstCandidate.hostileLeaseId);

    // After the hostile begins targeting its assigned Tank, the owner can
    // renew the same lease from a complete snapshot without changing identity.
    PartySnapshot afterTankTakesAggro = snapshot;
    afterTankTakesAggro.hostiles[1].victimGuid = 1002;
    assert(coordinator.RenewHostileAssignment(
        9001, 1002, firstCandidate.hostileLeaseId,
        afterTankTakesAggro, 6500, 1200));
    assert(coordinator.GetHostileAssignment(9001, 1200, splitLease));
    assert(splitLease.leaseId == firstCandidate.hostileLeaseId);
    assert(splitLease.expiresAtMs == 6500);
    assert(!coordinator.RenewHostileAssignment(
        9001, 1003, firstCandidate.hostileLeaseId,
        afterTankTakesAggro, 7000, 1250));

    // A second Tank sees the same hostile but cannot steal the first Tank's
    // split. A failed claim leaves the target unselected.
    PartyBotEngine::PartyBotEngine secondTankEngine;
    installTankPolicy(secondTankEngine);
    DecisionContext secondTankContext(
        snapshot, snapshot.members[2], coordinator, 1150);
    DecisionReport secondTankReport = secondTankEngine.Evaluate(secondTankContext);
    assert(secondTankReport.candidates.size() == 1);
    assert(secondTankReport.selectedIndices.empty());
    assert(secondTankReport.candidates[0].status == CandidateStatus::RejectedImpossible);
    assert(secondTankReport.candidates[0].reason ==
        "hostile_ownership_conflict_or_invalid");
    assert(coordinator.GetHostileAssignment(9001, 1150, splitLease));
    assert(splitLease.ownerGuid == 1002 &&
        splitLease.leaseId == firstCandidate.hostileLeaseId);

    // Renewing the same assignment preserves identity; release/reassign creates
    // a new generation and invalidates old select/attack candidates.
    assert(coordinator.TryAssignHostile(
        9001, 1002, HostileAssignmentKind::SplitAdd,
        snapshot, 7000, 1200));
    assert(coordinator.GetHostileAssignment(9001, 1200, splitLease));
    assert(splitLease.leaseId == firstCandidate.hostileLeaseId);

    assert(coordinator.ReleaseHostileAssignment(9001, 1002));
    assert(coordinator.TryAssignHostile(
        9001, 1003, HostileAssignmentKind::SplitAdd,
        snapshot, 7000, 1250));
    assert(coordinator.GetHostileAssignment(9001, 1250, splitLease));
    assert(splitLease.ownerGuid == 1003);
    assert(splitLease.leaseId != firstCandidate.hostileLeaseId);
    assert(!coordinator.IsHostileAssignmentCurrent(
        9001, 1002, firstCandidate.hostileLeaseId, snapshot, 1250));
    assert(coordinator.IsHostileAssignmentCurrent(
        9001, 1003, splitLease.leaseId, snapshot, 1250));

    // Both action stages use this same owner/generation predicate; the
    // Core-backed simulator separately proves Select and Attack reject it
    // during final live dispatch after a lease transfer.
    assert(!coordinator.IsHostileAssignmentCurrent(
        9001, 1002, firstCandidate.hostileLeaseId, snapshot, 1250));
    assert(coordinator.IsHostileAssignmentCurrent(
        9001, 1003, splitLease.leaseId, snapshot, 1250));

    // DPS remains on the Main Tank primary target and does not take the
    // Off-tank's SplitAdd even though that hostile is also hitting the Main Tank.
    PartyBotEngine::PartyBotEngine dpsEngine;
    assert(dpsEngine.RegisterAction(std::shared_ptr<Action>(
        new NoThreatTargetAction("core_select_hostile_target"))));
    assert(dpsEngine.RegisterAction(std::shared_ptr<Action>(
        new NoThreatTargetAction("core_attack_target"))));
    std::shared_ptr<Strategy> dpsStrategy(new Strategy("dps_lease_assist"));
    dpsStrategy->AddTrigger(std::shared_ptr<Trigger>(new DpsAssistTrigger()));
    dpsEngine.AddStrategy(dpsStrategy);
    DecisionContext dpsContext(
        snapshot, snapshot.members[3], coordinator, 1300);
    DecisionReport dpsReport = dpsEngine.Evaluate(dpsContext);
    assert(dpsReport.candidates.size() == 1);
    assert(dpsReport.candidates[0].candidate.targetGuid == 9000);
    assert(dpsReport.candidates[0].candidate.basePriority == 300.0f);
    assert(dpsReport.selectedIndices.size() == 1);
    assert(dpsReport.candidates[dpsReport.selectedIndices[0]].candidate.targetGuid == 9000);
    assert(coordinator.GetHostileAssignment(9001, 1300, splitLease));
    assert(splitLease.ownerGuid == 1003);
}

void TestHostileOwnershipLeasesRejectIncompleteAndAmbiguousIdentity()
{
    PartyCoordinator coordinator;
    PartySnapshot snapshot = MakeHostileOwnershipSnapshot();
    EncounterTransition const started =
        coordinator.ObserveEncounter(snapshot, 1000, 30000);
    assert(started.kind == EncounterTransitionKind::Started);

    // A DPS actor is not eligible to own an off-tank split.
    assert(!coordinator.TryAssignHostile(
        9001, 1004, HostileAssignmentKind::SplitAdd,
        snapshot, 5000, 1000));

    PartySnapshot incomplete = snapshot;
    incomplete.hostilesComplete = false;
    assert(!coordinator.TryAssignHostile(
        9001, 1002, HostileAssignmentKind::SplitAdd,
        incomplete, 5000, 1000));

    PartySnapshot duplicateHostile = snapshot;
    duplicateHostile.hostiles.push_back(duplicateHostile.hostiles[1]);
    assert(!coordinator.TryAssignHostile(
        9001, 1002, HostileAssignmentKind::SplitAdd,
        duplicateHostile, 5000, 1000));

    PartySnapshot duplicateOwner = snapshot;
    duplicateOwner.members.push_back(duplicateOwner.members[1]);
    assert(!coordinator.TryAssignHostile(
        9001, 1002, HostileAssignmentKind::SplitAdd,
        duplicateOwner, 5000, 1000));

    PartySnapshot crowdControlled = snapshot;
    crowdControlled.hostiles[1].crowdControlProtected = true;
    assert(!coordinator.TryAssignHostile(
        9001, 1002, HostileAssignmentKind::SplitAdd,
        crowdControlled, 5000, 1000));

    PartySnapshot dead = snapshot;
    dead.hostiles[1].alive = false;
    assert(!coordinator.TryAssignHostile(
        9001, 1002, HostileAssignmentKind::SplitAdd,
        dead, 5000, 1000));

    assert(coordinator.GetHostileAssignmentCount() == 0);
}

void TestReservationOwnershipAndExpiry() {
    PartyCoordinator coordinator;
    Reservation r;
    r.type = ReservationType::CrowdControl;
    r.targetGuid = 101;
    r.ownerGuid = 201;
    r.actionId = coordinator.NextActionId();
    r.spellId = 118;
    r.expiresAtMs = 1500;
    assert(r.actionId && coordinator.TryReserve(r, 1000));
    assert(coordinator.HasReservation(ReservationType::CrowdControl, 101, 202, 1100));
    assert(!coordinator.HasReservation(ReservationType::CrowdControl, 101, 201, 1100));
    Reservation conflict = r;
    conflict.ownerGuid = 202;
    conflict.actionId = coordinator.NextActionId();
    assert(!coordinator.TryReserve(conflict, 1200));
    coordinator.PruneExpired(1500);
    assert(!coordinator.HasReservation(ReservationType::CrowdControl, 101, 202, 1500));
    assert(coordinator.GetReservations().empty());
}

void TestControlReservationsAreActionScopedAndTerminalReleased()
{
    std::shared_ptr<PartyCoordinator> coordinator(new PartyCoordinator());
    Guid const targetGuid = 101;
    Guid const ownerGuid = 201;
    Guid const competingOwnerGuid = 202;

    Reservation missingIdentity;
    missingIdentity.type = ReservationType::CrowdControl;
    missingIdentity.targetGuid = targetGuid;
    missingIdentity.ownerGuid = ownerGuid;
    missingIdentity.expiresAtMs = 5000;
    assert(!coordinator->TryReserve(missingIdentity, 1000));

    Reservation crowdControl;
    crowdControl.type = ReservationType::CrowdControl;
    crowdControl.targetGuid = targetGuid;
    crowdControl.ownerGuid = ownerGuid;
    crowdControl.actionId = coordinator->NextActionId();
    crowdControl.spellId = 118;
    crowdControl.expiresAtMs = 5000;
    assert(crowdControl.actionId && coordinator->TryReserve(crowdControl, 1000));

    Reservation interrupt = crowdControl;
    interrupt.type = ReservationType::Interrupt;
    interrupt.actionId = coordinator->NextActionId();
    interrupt.spellId = 1766;
    assert(interrupt.actionId && coordinator->TryReserve(interrupt, 1000));

    Reservation dispel = crowdControl;
    dispel.type = ReservationType::Dispel;
    dispel.actionId = coordinator->NextActionId();
    dispel.spellId = 527;
    assert(dispel.actionId && coordinator->TryReserve(dispel, 1000));
    assert(coordinator->GetReservations().size() == 3);

    Reservation competitor = crowdControl;
    competitor.ownerGuid = competingOwnerGuid;
    competitor.actionId = coordinator->NextActionId();
    assert(!coordinator->TryReserve(competitor, 1100));

    // A same-owner successor replaces the same target/type row. A late
    // terminal for its predecessor must not release the successor's claim.
    ActionId const staleCrowdControlActionId = crowdControl.actionId;
    crowdControl.actionId = coordinator->NextActionId();
    assert(crowdControl.actionId &&
        coordinator->TryReserve(crowdControl, 1200));
    assert(coordinator->GetReservations().size() == 3);
    assert(!coordinator->ReleaseReservation(
        ReservationType::CrowdControl, targetGuid, ownerGuid,
        staleCrowdControlActionId, 118));
    // The legacy owner/target-only release API cannot bypass action identity.
    assert(!coordinator->ReleaseReservation(
        ReservationType::CrowdControl, targetGuid, ownerGuid));
    assert(coordinator->GetReservations().size() == 3);

    ControlReservationTerminalListener listener(ownerGuid, coordinator);
    CoreSpellTerminalEvent event;
    event.actionId = staleCrowdControlActionId;
    event.targetGuid = targetGuid;
    event.spellId = 118;
    event.encounterId = 777;
    listener.OnCoreSpellTerminal(event);
    assert(coordinator->GetReservations().size() == 3);

    event.actionId = crowdControl.actionId;
    event.encounterId = 0; // out-of-combat terminals are valid without an encounter
    listener.OnCoreSpellTerminal(event);
    assert(coordinator->GetReservations().size() == 2);

    event.actionId = interrupt.actionId;
    event.spellId = interrupt.spellId;
    listener.OnCoreSpellTerminal(event);
    assert(coordinator->GetReservations().size() == 1);
    assert(std::any_of(coordinator->GetReservations().begin(),
        coordinator->GetReservations().end(),
        [](Reservation const& row) { return row.type == ReservationType::Dispel; }));

    event.actionId = dispel.actionId;
    event.spellId = dispel.spellId;
    listener.OnCoreSpellTerminal(event);
    assert(coordinator->GetReservations().empty());

    // Missing IDs remain fail-closed on both reserve and release paths.
    assert(!coordinator->ReleaseReservation(
        ReservationType::Interrupt, targetGuid, ownerGuid, 0, 1766));
    Reservation noDispelIdentity;
    noDispelIdentity.type = ReservationType::Dispel;
    noDispelIdentity.targetGuid = targetGuid;
    noDispelIdentity.ownerGuid = ownerGuid;
    noDispelIdentity.expiresAtMs = 5000;
    assert(!coordinator->TryReserve(noDispelIdentity, 2000));
}
void TestResurrectionReservationOwnershipExpiryAndCompetition()
{
    PartyCoordinator coordinator;
    Reservation first;
    first.type = ReservationType::Resurrection;
    first.targetGuid = 7001;
    first.ownerGuid = 8001;
    first.spellId = 2010;
    first.expiresAtMs = 5000;
    assert(coordinator.TryReserve(first, 1000));
    assert(coordinator.HasReservation(ReservationType::Resurrection, 7001, 8002, 1100));

    // A second Bot cannot reserve the same corpse while the first cast is pending.
    Reservation competing = first;
    competing.ownerGuid = 8002;
    assert(!coordinator.TryReserve(competing, 1200));
    assert(!coordinator.ReleaseReservation(
        ReservationType::Resurrection, 7001, 8002));
    assert(coordinator.HasReservation(ReservationType::Resurrection, 7001, 8002, 1300));

    // Exact terminal cleanup for the first Bot leaves unrelated resurrection work intact.
    Reservation unrelated = first;
    unrelated.targetGuid = 7002;
    unrelated.ownerGuid = 8002;
    unrelated.expiresAtMs = 6000;
    assert(coordinator.TryReserve(unrelated, 1300));
    assert(coordinator.ReleaseReservation(
        ReservationType::Resurrection, 7001, 8001));
    assert(!coordinator.HasReservation(ReservationType::Resurrection, 7001, 0, 1400));
    assert(coordinator.HasReservation(ReservationType::Resurrection, 7002, 8001, 1400));
    assert(coordinator.GetReservations().size() == 1);

    // Missing Core terminal cannot strand a corpse indefinitely: the bounded
    // reservation expires and another Bot can claim it at the deadline.
    Reservation expiring = first;
    expiring.expiresAtMs = 2000;
    assert(coordinator.TryReserve(expiring, 1500));
    coordinator.PruneExpired(2000);
    assert(coordinator.GetReservations().size() == 1);
    assert(coordinator.TryReserve(competing, 2000));
    assert(coordinator.HasReservation(ReservationType::Resurrection, 7001, 8001, 2000));
}

void TestThreatReservationAggregationAndActionRelease() {
    PartyCoordinator coordinator;
    ThreatActionId const actionOne = coordinator.NextThreatActionId();
    ThreatActionId const actionTwo = coordinator.NextThreatActionId();
    assert(actionOne && actionTwo && actionOne != actionTwo);

    ThreatReservation botPetDamage;
    botPetDamage.ownerGuid = 1001;
    botPetDamage.threatOwnerGuid = 2001; // The pet, not the bot, receives Core threat.
    botPetDamage.hostileGuid = 3001;
    botPetDamage.actionId = actionOne;
    botPetDamage.threatPoints = 12.5f;
    botPetDamage.expiresAtMs = 1500;
    assert(coordinator.TryReserveThreatImpact(botPetDamage, 1000));
    assert(std::fabs(coordinator.GetReservedThreatImpact(3001, 2001, 0, 1100) - 12.5f) < 0.0001f);

    // Re-submitting one action/hostile/recipient row replaces it rather than double-counting.
    botPetDamage.threatPoints = 17.5f;
    assert(coordinator.TryReserveThreatImpact(botPetDamage, 1100));
    assert(std::fabs(coordinator.GetReservedThreatImpact(3001, 2001, 0, 1100) - 17.5f) < 0.0001f);

    // One logical action may fan out to another hostile and/or another actual threat owner.
    ThreatReservation secondHostile = botPetDamage;
    secondHostile.hostileGuid = 3002;
    secondHostile.threatPoints = 4.0f;
    assert(coordinator.TryReserveThreatImpact(secondHostile, 1100));
    ThreatReservation botSelfDamage = botPetDamage;
    botSelfDamage.threatOwnerGuid = 1001;
    botSelfDamage.threatPoints = 6.0f;
    assert(coordinator.TryReserveThreatImpact(botSelfDamage, 1100));

    ThreatReservation concurrentAction = botPetDamage;
    concurrentAction.ownerGuid = 1002;
    concurrentAction.actionId = actionTwo;
    concurrentAction.threatPoints = 2.5f;
    assert(coordinator.TryReserveThreatImpact(concurrentAction, 1100));

    assert(coordinator.GetThreatReservationCount() == 4);
    assert(std::fabs(coordinator.GetReservedThreatImpact(3001, 2001, 0, 1100) - 20.0f) < 0.0001f);
    assert(std::fabs(coordinator.GetReservedThreatImpact(3001, 2001, actionOne, 1100) - 2.5f) < 0.0001f);
    assert(std::fabs(coordinator.GetReservedThreatImpact(3002, 2001, 0, 1100) - 4.0f) < 0.0001f);
    assert(std::fabs(coordinator.GetReservedThreatImpact(3001, 1001, 0, 1100) - 6.0f) < 0.0001f);
    assert(coordinator.GetReservedThreatImpact(3001, 9999, 0, 1100) == 0.0f);

    // Completing one action releases every hostile/recipient row it created.
    coordinator.ReleaseThreatAction(actionOne);
    assert(coordinator.GetThreatReservationCount() == 1);
    assert(std::fabs(coordinator.GetReservedThreatImpact(3001, 2001, 0, 1100) - 2.5f) < 0.0001f);
    assert(coordinator.GetReservedThreatImpact(3002, 2001, 0, 1100) == 0.0f);

    // Owner cleanup is by the bot that owns the action, not by the pet GUID that receives threat.
    coordinator.ReleaseOwner(1002);
    assert(coordinator.GetThreatReservationCount() == 0);
    assert(coordinator.GetReservedThreatImpact(3001, 2001, 0, 1100) == 0.0f);
}

void TestThreatReservationExpiryAndClockWrap() {
    PartyCoordinator coordinator;
    ThreatReservation reservation;
    reservation.ownerGuid = 10;
    reservation.threatOwnerGuid = 20;
    reservation.hostileGuid = 30;
    reservation.actionId = coordinator.NextThreatActionId();
    reservation.threatPoints = 8.25f;
    reservation.expiresAtMs = 1500;
    assert(coordinator.TryReserveThreatImpact(reservation, 1000));
    assert(std::fabs(coordinator.GetReservedThreatImpact(30, 20, 0, 1499) - 8.25f) < 0.0001f);
    assert(coordinator.GetReservedThreatImpact(30, 20, 0, 1500) == 0.0f);
    // Read-only budget queries ignore expired rows without mutating the coordinator.
    assert(coordinator.GetThreatReservationCount() == 1);
    coordinator.PruneExpired(1500);
    assert(coordinator.GetThreatReservationCount() == 0);

    reservation.actionId = coordinator.NextThreatActionId();
    reservation.expiresAtMs = 0x10u;
    assert(coordinator.TryReserveThreatImpact(reservation, 0xfffffff0u));
    assert(std::fabs(coordinator.GetReservedThreatImpact(30, 20, 0, 0xffffffffu) - 8.25f) < 0.0001f);
    assert(coordinator.GetReservedThreatImpact(30, 20, 0, 0x10u) == 0.0f);
    assert(coordinator.GetThreatReservationCount() == 1);
    coordinator.PruneExpired(0x10u);
    assert(coordinator.GetThreatReservationCount() == 0);
}

void TestThreatReservationValidationAndBoundedCapacity() {
    PartyCoordinator coordinator;
    ThreatReservation invalid;
    // A missing logical action owner must be rejected even when all other fields are valid.
    invalid.ownerGuid = 0;
    invalid.threatOwnerGuid = 2;
    invalid.hostileGuid = 3;
    invalid.actionId = coordinator.NextThreatActionId();
    invalid.threatPoints = 1.0f;
    invalid.expiresAtMs = 2000;
    assert(!coordinator.TryReserveThreatImpact(invalid, 1000));

    ThreatReservation valid = invalid;
    valid.ownerGuid = 1;
    valid.threatOwnerGuid = 2;
    valid.hostileGuid = 3;
    valid.actionId = coordinator.NextThreatActionId();
    valid.expiresAtMs = 2000;
    assert(valid.actionId && coordinator.TryReserveThreatImpact(valid, 1000));

    ThreatReservation candidate = valid;
    candidate.actionId = coordinator.NextThreatActionId();
    candidate.ownerGuid = 0;
    assert(!coordinator.TryReserveThreatImpact(candidate, 1000));
    candidate = valid; candidate.actionId = coordinator.NextThreatActionId(); candidate.threatOwnerGuid = 0;
    assert(!coordinator.TryReserveThreatImpact(candidate, 1000));
    candidate = valid; candidate.actionId = coordinator.NextThreatActionId(); candidate.hostileGuid = 0;
    assert(!coordinator.TryReserveThreatImpact(candidate, 1000));
    candidate = valid; candidate.actionId = 0;
    assert(!coordinator.TryReserveThreatImpact(candidate, 1000));
    candidate = valid; candidate.actionId = coordinator.NextThreatActionId(); candidate.threatPoints = 0.0f;
    assert(!coordinator.TryReserveThreatImpact(candidate, 1000));
    candidate = valid; candidate.actionId = coordinator.NextThreatActionId(); candidate.threatPoints = -1.0f;
    assert(!coordinator.TryReserveThreatImpact(candidate, 1000));
    candidate = valid; candidate.actionId = coordinator.NextThreatActionId(); candidate.threatPoints = std::nanf("");
    assert(!coordinator.TryReserveThreatImpact(candidate, 1000));
    candidate = valid; candidate.actionId = coordinator.NextThreatActionId();
    candidate.threatPoints = std::numeric_limits<float>::infinity();
    assert(!coordinator.TryReserveThreatImpact(candidate, 1000));
    candidate = valid; candidate.actionId = coordinator.NextThreatActionId(); candidate.expiresAtMs = 1000;
    assert(!coordinator.TryReserveThreatImpact(candidate, 1000));
    candidate = valid; candidate.actionId = coordinator.NextThreatActionId(); candidate.expiresAtMs = 0x800003e8u;
    assert(!coordinator.TryReserveThreatImpact(candidate, 1000));

    coordinator.ReleaseOwner(1);
    assert(coordinator.GetThreatReservationCount() == 0);

    ThreatReservation first;
    for (std::uint32_t i = 0; i < 128; ++i) {
        ThreatReservation row;
        row.ownerGuid = 100;
        row.threatOwnerGuid = 1000 + i;
        row.hostileGuid = 2000 + i;
        row.actionId = coordinator.NextThreatActionId();
        row.threatPoints = 1.0f;
        row.expiresAtMs = 5000;
        assert(row.actionId && coordinator.TryReserveThreatImpact(row, 1000));
        if (i == 0)
            first = row;
    }
    assert(coordinator.GetThreatReservationCount() == 128);

    ThreatReservation overflow = first;
    overflow.hostileGuid = 99999;
    overflow.actionId = coordinator.NextThreatActionId();
    assert(!coordinator.TryReserveThreatImpact(overflow, 1000));
    assert(coordinator.GetThreatReservationCount() == 128);

    // An idempotent refresh remains legal at capacity.
    first.threatPoints = 2.0f;
    assert(coordinator.TryReserveThreatImpact(first, 1000));
    assert(coordinator.GetThreatReservationCount() == 128);
    assert(std::fabs(coordinator.GetReservedThreatImpact(first.hostileGuid,
        first.threatOwnerGuid, 0, 1000) - 2.0f) < 0.0001f);

    coordinator.ReleaseOwner(100);
    assert(coordinator.GetThreatReservationCount() == 0);
}

void TestInvalidPriorityAndMultiplierVeto() {
    Fixture f; PartyBotEngine::PartyBotEngine engine;
    auto action = std::make_shared<TestAction>("damage"); assert(engine.RegisterAction(action));
    auto trigger = std::make_shared<TestTrigger>("invalid");
    trigger->generated.push_back(Candidate("damage", std::nanf(""), ActionChannel::GlobalCooldown));
    trigger->generated.push_back(Candidate("damage", 5.0f, ActionChannel::Movement));
    auto strategy = std::make_shared<Strategy>("test"); strategy->AddTrigger(trigger); engine.AddStrategy(strategy);
    engine.AddMultiplier(std::make_shared<TestMultiplier>("encounter_veto", 0.0f));
    DecisionReport report = engine.Evaluate(f.context);
    assert(report.selectedIndices.empty());
    assert(report.candidates[0].status == CandidateStatus::RejectedInvalidPriority);
    assert(report.candidates[1].status == CandidateStatus::RejectedMultiplier);
    assert(report.candidates[1].reason == "encounter_veto");
}
void TestSnapshotCacheFreshnessAndEpoch() {
    PartyCoordinator coordinator;
    assert(coordinator.GetSnapshotIfFresh(1000, 250) == nullptr);

    std::uint32_t const firstEpoch = coordinator.NextSnapshotEpoch();
    PartySnapshot snapshot;
    snapshot.groupId = 101;
    snapshot.capturedAtMs = 1000;
    snapshot.epoch = firstEpoch;
    coordinator.SetSnapshot(snapshot);

    PartySnapshot const* fresh = coordinator.GetSnapshotIfFresh(1250, 250);
    assert(fresh && fresh->groupId == 101 && fresh->epoch == firstEpoch);
    assert(coordinator.GetSnapshotIfFresh(1251, 250) == nullptr);
    assert(coordinator.NextSnapshotEpoch() == firstEpoch + 1);

    PartySnapshot wrapped;
    wrapped.capturedAtMs = 0xfffffff0u;
    coordinator.SetSnapshot(wrapped);
    assert(coordinator.GetSnapshotIfFresh(10u, 26u) != nullptr);
    assert(coordinator.GetSnapshotIfFresh(11u, 26u) == nullptr);

    coordinator.InvalidateSnapshot();
    assert(coordinator.GetSnapshotIfFresh(10u, 100u) == nullptr);
}

void TestCoordinatorRegistryIdentityAndBattlegroundBypass() {
    assert(!PartyCoordinatorRegistry::GetOrCreate(0, 1, 1));

    std::shared_ptr<PartyCoordinator> const first =
        PartyCoordinatorRegistry::GetOrCreate(700001, 1, 10);
    std::shared_ptr<PartyCoordinator> const same =
        PartyCoordinatorRegistry::GetOrCreate(700001, 1, 10);
    std::shared_ptr<PartyCoordinator> const otherMap =
        PartyCoordinatorRegistry::GetOrCreate(700001, 2, 10);
    std::shared_ptr<PartyCoordinator> const otherInstance =
        PartyCoordinatorRegistry::GetOrCreate(700001, 1, 11);

    assert(first && same && first == same);
    assert(otherMap && first != otherMap);
    assert(otherInstance && first != otherInstance);

    std::vector<std::shared_ptr<PartyCoordinator>> concurrent(8);
    std::vector<std::thread> workers;
    for (std::size_t i = 0; i < concurrent.size(); ++i) {
        workers.emplace_back([&concurrent, i]() {
            concurrent[i] = PartyCoordinatorRegistry::GetOrCreate(700002, 571, 42);
        });
    }
    for (auto& worker : workers)
        worker.join();

    for (auto const& shard : concurrent)
        assert(shard && shard == concurrent.front());

    PartyCoordinatorRegistry::PruneExpired();
}

void ConfigureMember(PartyMemberSnapshot& member, Guid guid, PartyRole role,
                     std::uint32_t health, std::uint32_t maxHealth, bool mainTank = false) {
    member.guid = guid;
    member.roleId = static_cast<std::uint8_t>(role);
    member.health = health;
    member.maxHealth = maxHealth;
    member.online = true;
    member.alive = true;
    member.isMainTank = mainTank;
}
void TestObservedDamageWindowIsBoundedAttributedAndShardScoped()
{
    PartySnapshot snapshot;
    snapshot.groupId = 812;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.epoch = 1;
    PartyMemberSnapshot member;
    member.guid = 9001;
    member.online = true;
    member.alive = true;
    member.inCombat = true;
    member.health = 900;
    member.maxHealth = 1000;
    snapshot.members.push_back(member);

    PartyCoordinator inactive;
    ObservedDamageEvent event;
    event.targetGuid = 9001;
    event.attackerGuid = 7001;
    event.damageAmount = 40;
    event.healthBefore = 900;
    event.healthAfter = 860;
    event.spellId = 1234;
    event.damageType = 2;
    event.spellAbsorbedAmount = 13;
    event.spellResistedAmount = 7;
    event.spellMitigationDetailsKnown = true;
    event.occurredAtMs = 1500;
    assert(!inactive.RecordObservedDamage(event, 1500));

    PartyCoordinator coordinator;
    assert(coordinator.ObserveEncounter(snapshot, 1000, 30000).kind ==
        EncounterTransitionKind::Started);
    assert(coordinator.RecordObservedDamage(event, 1500));

    // The encounter-wide history retains a source's hits on other party
    // members so a target switch cannot be hidden by target-specific filtering.
    ObservedDamageEvent switchedTarget = event;
    switchedTarget.targetGuid = 9002;
    switchedTarget.healthBefore = 900;
    switchedTarget.healthAfter = 880;
    switchedTarget.damageAmount = 20;
    switchedTarget.occurredAtMs = 1600;
    assert(coordinator.RecordObservedDamage(switchedTarget, 1600));

    std::vector<ObservedDamageEvent> copied;
    assert(coordinator.CopyRecentObservedDamageEvents(9001, 2000, 1000, copied));
    assert(copied.size() == 1);
    assert(copied[0].targetGuid == 9001);
    assert(coordinator.CopyRecentObservedDamageEvents(9002, 2000, 1000, copied));
    assert(copied.size() == 1 && copied[0].targetGuid == 9002);
    assert(coordinator.CopyRecentEncounterObservedDamageEvents(2000, 1000, copied));
    assert(copied.size() == 2);
    assert(copied[0].targetGuid == 9001 && copied[1].targetGuid == 9002);
    assert(copied[0].targetGuid == event.targetGuid);
    assert(copied[0].attackerGuid == event.attackerGuid);
    assert(copied[0].damageAmount == 40);
    assert(copied[0].healthBefore == 900 && copied[0].healthAfter == 860);
    assert(copied[0].spellId == 1234 && copied[0].damageType == 2);
    assert(copied[0].spellAbsorbedAmount == 13);
    assert(copied[0].spellResistedAmount == 7);
    assert(copied[0].spellMitigationDetailsKnown);
    assert(!copied[0].mitigationDetailsKnown);
    assert(copied[0].occurredAtMs == 1500);
    assert(copied[0].groupId == snapshot.groupId);
    assert(copied[0].mapId == snapshot.mapId);
    assert(copied[0].instanceId == snapshot.instanceId);

    // A complete interval with no hits for a third member is valid. A later
    // estimator must still require its own minimum number of samples.
    assert(coordinator.CopyRecentObservedDamageEvents(9003, 2000, 1000, copied));
    assert(copied.empty());
    assert(!coordinator.CopyRecentObservedDamageEvents(
        9001, 2000, PartyCoordinator::MaxObservedDamageWindowMs + 1, copied));
    assert(!coordinator.CopyRecentObservedDamageEvents(9001, 1999, 1000, copied));

    // An event without a resolved attacker invalidates the observation window.
    ObservedDamageEvent unattributed = event;
    unattributed.attackerGuid = 0;
    unattributed.occurredAtMs = 1600;
    unattributed.healthBefore = 860;
    unattributed.healthAfter = 840;
    unattributed.damageAmount = 20;
    assert(!coordinator.RecordObservedDamage(unattributed, 1600));
    assert(!coordinator.CopyRecentObservedDamageEvents(9001, 2000, 1000, copied));
    assert(copied.empty());

    // End/start boundaries never leak observations across encounters.
    assert(coordinator.CloseEncounter(2100, "test_close").kind ==
        EncounterTransitionKind::Ended);
    assert(!coordinator.CopyRecentObservedDamageEvents(9001, 3000, 1000, copied));
    snapshot.epoch = 2;
    assert(coordinator.ObserveEncounter(snapshot, 3000, 30000).kind ==
        EncounterTransitionKind::Started);
    assert(coordinator.CopyRecentObservedDamageEvents(9001, 4000, 1000, copied));
    assert(copied.empty());

    // A malformed health delta creates an explicit gap instead of vanishing.
    event.occurredAtMs = 4100;
    event.healthBefore = 800;
    event.healthAfter = 700;
    event.damageAmount = 99;
    assert(!coordinator.RecordObservedDamage(event, 4100));
    assert(!coordinator.CopyRecentObservedDamageEvents(9001, 4200, 1000, copied));
}

void TestObservedDamageWindowOverflowAndClockWrapFailClosed()
{
    PartySnapshot snapshot;
    snapshot.groupId = 813;
    snapshot.mapId = 33;
    snapshot.instanceId = 102;
    snapshot.epoch = 1;
    PartyMemberSnapshot member;
    member.guid = 9101;
    member.online = true;
    member.alive = true;
    member.inCombat = true;
    member.health = 1000;
    member.maxHealth = 1000;
    snapshot.members.push_back(member);

    PartyCoordinator overflow;
    assert(overflow.ObserveEncounter(snapshot, 0, 30000).kind ==
        EncounterTransitionKind::Started);
    for (std::uint32_t i = 0; i <= PartyCoordinator::MaxObservedDamageEvents; ++i)
    {
        ObservedDamageEvent event;
        event.targetGuid = 9101;
        event.attackerGuid = 8100 + i;
        event.damageAmount = 1;
        event.healthBefore = 1000 - i;
        event.healthAfter = event.healthBefore - 1;
        event.occurredAtMs = 1000 + i;
        assert(overflow.RecordObservedDamage(event, event.occurredAtMs));
    }

    std::vector<ObservedDamageEvent> copied;
    assert(!overflow.CopyRecentObservedDamageEvents(9101, 2000, 1500, copied));
    assert(copied.empty());
    // The dropped event is now older than the query window, so retained history
    // can again be complete; all retained observations are older than the window.
    assert(overflow.CopyRecentObservedDamageEvents(9101, 4000, 1500, copied));
    assert(copied.empty());

    PartyCoordinator wrap;
    snapshot.groupId = 814;
    snapshot.instanceId = 103;
    snapshot.epoch = 1;
    std::uint32_t const start = 0xFFFFFC00u;
    assert(wrap.ObserveEncounter(snapshot, start, 30000).kind ==
        EncounterTransitionKind::Started);
    ObservedDamageEvent wrapEvent;
    wrapEvent.targetGuid = 9101;
    wrapEvent.attackerGuid = 8101;
    wrapEvent.damageAmount = 25;
    wrapEvent.healthBefore = 1000;
    wrapEvent.healthAfter = 975;
    wrapEvent.occurredAtMs = start + 500u;
    assert(wrap.RecordObservedDamage(wrapEvent, wrapEvent.occurredAtMs));
    std::uint32_t const now = start + 1600u;
    assert(wrap.CopyRecentObservedDamageEvents(9101, now, 1500, copied));
    assert(copied.size() == 1 && copied[0].occurredAtMs == wrapEvent.occurredAtMs);

    // GetExisting returns only a live entry and never creates a shard.
    assert(!PartyCoordinatorRegistry::GetExisting(0, 33, 1));
    assert(!PartyCoordinatorRegistry::GetExisting(8123456, 33, 9999));
    std::shared_ptr<PartyCoordinator> created =
        PartyCoordinatorRegistry::GetOrCreate(8123456, 33, 9999);
    assert(created);
    assert(PartyCoordinatorRegistry::GetExisting(8123456, 33, 9999) == created);
    assert(!PartyCoordinatorRegistry::GetExisting(8123456, 33, 10000));
    created.reset();
    assert(!PartyCoordinatorRegistry::GetExisting(8123456, 33, 9999));
}

void TestNonBotPartyMemberStateChangesAreSampledWithoutDuplicates() {
    PartyCoordinator coordinator;
    PartySnapshot snapshot;
    snapshot.groupId = 995;
    snapshot.mapId = 1;
    snapshot.instanceId = 9;
    snapshot.epoch = 1;
    PartyMemberSnapshot human;
    human.guid = 996; human.online = true; human.alive = true;
    human.health = 100; human.maxHealth = 100; human.inCombat = true;
    PartyMemberSnapshot bot = human;
    bot.guid = 997; bot.isPlayerBot = true; bot.health = 80;
    snapshot.members.push_back(human);
    snapshot.members.push_back(bot);

    assert(coordinator.ObserveEncounter(snapshot, 1000, 30000).kind ==
           EncounterTransitionKind::Started);
    assert(coordinator.ObserveNonBotPartyMemberStateChanges(snapshot).empty());
    snapshot.members[0].health = 65;
    snapshot.members[1].health = 40;
    std::vector<PartyMemberStateChange> changes =
        coordinator.ObserveNonBotPartyMemberStateChanges(snapshot);
    assert(changes.size() == 1 && changes[0].memberGuid == human.guid);
    assert(changes[0].healthBefore == 100 && changes[0].healthAfter == 65);
    assert(changes[0].wasAlive && changes[0].isAlive);
    assert(coordinator.ObserveNonBotPartyMemberStateChanges(snapshot).empty());

    snapshot.members[0].health = 0; snapshot.members[0].alive = false;
    changes = coordinator.ObserveNonBotPartyMemberStateChanges(snapshot);
    assert(changes.size() == 1 && changes[0].wasAlive && !changes[0].isAlive);
    assert(changes[0].healthBefore == 65 && changes[0].healthAfter == 0);
    assert(coordinator.ObserveNonBotPartyMemberStateChanges(snapshot).empty());

    snapshot.members[0].health = 50; snapshot.members[0].alive = true;
    changes = coordinator.ObserveNonBotPartyMemberStateChanges(snapshot);
    assert(changes.size() == 1 && !changes[0].wasAlive && changes[0].isAlive);

    snapshot.members.erase(snapshot.members.begin());
    assert(coordinator.ObserveNonBotPartyMemberStateChanges(snapshot).empty());
    snapshot.members.insert(snapshot.members.begin(), human);
    snapshot.members[0].health = 25;
    assert(coordinator.ObserveNonBotPartyMemberStateChanges(snapshot).empty());

    assert(coordinator.CloseEncounter(2000, "test_close").kind ==
           EncounterTransitionKind::Ended);
    snapshot.members[0].health = 10;
    assert(coordinator.ObserveNonBotPartyMemberStateChanges(snapshot).empty());
}

void TestNonBotPartyMemberStateSamplingRejectsForeignShardSnapshots() {
    PartyCoordinator coordinator;
    PartySnapshot snapshot;
    snapshot.groupId = 995;
    snapshot.mapId = 1;
    snapshot.instanceId = 9;
    snapshot.epoch = 1;
    PartyMemberSnapshot human;
    human.guid = 996;
    human.online = true;
    human.alive = true;
    human.health = 100;
    human.maxHealth = 100;
    human.inCombat = true;
    snapshot.members.push_back(human);

    assert(coordinator.ObserveEncounter(snapshot, 1000, 30000).kind ==
           EncounterTransitionKind::Started);
    assert(coordinator.ObserveNonBotPartyMemberStateChanges(snapshot).empty());

    // Each mismatched identity is ignored without destroying the valid
    // baseline. Returning to the owning shard must report the accumulated
    // state delta against the original observation.
    snapshot.members[0].health = 80;
    snapshot.groupId = 996;
    assert(coordinator.ObserveNonBotPartyMemberStateChanges(snapshot).empty());
    snapshot.groupId = 995;

    snapshot.members[0].health = 70;
    snapshot.mapId = 2;
    assert(coordinator.ObserveNonBotPartyMemberStateChanges(snapshot).empty());
    snapshot.mapId = 1;

    snapshot.members[0].health = 60;
    snapshot.instanceId = 10;
    assert(coordinator.ObserveNonBotPartyMemberStateChanges(snapshot).empty());
    snapshot.instanceId = 9;

    std::vector<PartyMemberStateChange> changes =
        coordinator.ObserveNonBotPartyMemberStateChanges(snapshot);
    assert(changes.size() == 1);
    assert(changes[0].memberGuid == human.guid);
    assert(changes[0].healthBefore == 100 && changes[0].healthAfter == 60);
    assert(coordinator.ObserveNonBotPartyMemberStateChanges(snapshot).empty());
}

void TestSupportedSingleTargetDirectHealSpellShape() {
    constexpr std::uint32_t kUnitCaster = 1;
    constexpr std::uint32_t kUnitFriendNearCaster = 3;
    constexpr std::uint32_t kUnitFriend = 21;
    constexpr std::uint32_t kUnit = 25;
    constexpr std::uint32_t kPartyAoeAtSource = 33;
    constexpr std::uint32_t kUnitParty = 35;
    constexpr std::uint32_t kUnitFriendChainHeal = 45;
    constexpr std::uint32_t kUnitRaid = 57;

    auto supportedMode = [](std::uint32_t mode)
    {
        return IsSupportedDirectHealTargetMode(
            mode, kUnitFriend, kUnitParty, kUnitRaid, kUnit, kUnitCaster);
    };

    assert(supportedMode(kUnitFriend));
    assert(supportedMode(kUnitParty));
    assert(supportedMode(kUnitRaid));
    assert(supportedMode(kUnit));
    assert(supportedMode(kUnitCaster));
    assert(IsSupportedDirectHealTargetRelation(true, true));
    assert(!IsSupportedDirectHealTargetRelation(true, false));
    assert(IsSupportedDirectHealTargetRelation(false, false));
    assert(!supportedMode(kUnitFriendNearCaster));
    assert(!supportedMode(kPartyAoeAtSource));
    assert(!supportedMode(kUnitFriendChainHeal));

    assert(IsSupportedSingleTargetDirectHealEffectShape(
        1, true, false, true, true, false));
    assert(IsSupportedSingleTargetDirectHealEffectShape(
        1, true, true, false, false, true));

    // Multiple effects, mixed effects, no selected target, two selected
    // targets and unsupported implicit target modes all remain outside scope.
    assert(!IsSupportedSingleTargetDirectHealEffectShape(
        2, true, false, true, true, false));
    assert(!IsSupportedSingleTargetDirectHealEffectShape(
        1, false, false, true, true, false));
    assert(!IsSupportedSingleTargetDirectHealEffectShape(
        1, true, true, true, false, false));
    assert(!IsSupportedSingleTargetDirectHealEffectShape(
        1, true, false, false, true, true));
    assert(!IsSupportedSingleTargetDirectHealEffectShape(
        1, true, false, true, false, false));
    assert(!IsSupportedSingleTargetDirectHealEffectShape(
        0, true, false, true, true, false));
}

void TestExactSingleResolvedDirectDamageTargetContract()
{
    ResolvedDirectDamageTarget target;
    target.targetGuid = 9001;
    target.timeDelayMs = 0;
    target.effectMask = 0x01;
    target.missCondition = 0;
    target.reflectResult = 0;

    auto accepted = [&target](std::uint64_t expectedGuid = 9001,
                              std::uint32_t unitCount = 1,
                              std::uint32_t gameObjectCount = 0,
                              std::uint32_t itemCount = 0)
    {
        return IsExactSingleResolvedDirectDamageTarget(
            expectedGuid, unitCount, gameObjectCount, itemCount,
            target, 0, 0x01, 0, 0);
    };

    assert(accepted());

    // The resolved recipient and the entire target fan-out must be exact.
    assert(!accepted(0));
    assert(!accepted(9002));
    assert(!accepted(9001, 0));
    assert(!accepted(9001, 2));
    assert(!accepted(9001, 1, 1, 0));
    assert(!accepted(9001, 1, 0, 1));

    // No delayed, reflected, missed, deleted or already-processed impact is safe.
    target.timeDelayMs = 1;
    assert(!accepted());
    target.timeDelayMs = (static_cast<std::uint64_t>(1) << 32);
    assert(!accepted()); // A large delay must not narrow or wrap to zero.
    target.timeDelayMs = 0;
    target.effectMask = 0x03;
    assert(!accepted());
    target.effectMask = 0x01;
    target.missCondition = 1;
    assert(!accepted());
    target.missCondition = 0;
    target.reflectResult = 1;
    assert(!accepted());
    target.reflectResult = 0;
    target.deleted = true;
    assert(!accepted());
    target.deleted = false;
    target.processed = true;
    assert(!accepted());
    target.processed = false;
    assert(accepted());
}

void TestResolvedDirectDamageImpactContextRequiresLiveHostileOnSameShard()
{
    ResolvedDirectDamageImpactContext context;
    context.expectedCasterGuid = 10;
    context.currentCasterGuid = 10;
    context.expectedTargetGuid = 9001;
    context.currentTargetGuid = 9001;
    context.expectedGroupId = 300;
    context.currentGroupId = 300;
    context.expectedMapId = 33;
    context.casterMapId = 33;
    context.targetMapId = 33;
    context.expectedInstanceId = 7;
    context.casterInstanceId = 7;
    context.targetInstanceId = 7;
    context.casterIsGroupMember = true;
    context.casterGroupIsBattleground = false;
    context.casterAndTargetShareMap = true;
    context.casterInWorld = true;
    context.targetInWorld = true;
    context.casterAlive = true;
    context.targetAlive = true;
    context.targetIsHostileCreature = true;
    context.targetAttackable = true;

    assert(IsCurrentLiveGroupDirectDamageImpactContext(context));

    // World Map 0 and non-instanced Instance 0 are valid identities.
    ResolvedDirectDamageImpactContext worldContext = context;
    worldContext.expectedMapId = worldContext.casterMapId =
        worldContext.targetMapId = 0;
    worldContext.expectedInstanceId = worldContext.casterInstanceId =
        worldContext.targetInstanceId = 0;
    assert(IsCurrentLiveGroupDirectDamageImpactContext(worldContext));

    auto rejectedAfterMutation = [&context](auto mutation)
    {
        ResolvedDirectDamageImpactContext changed = context;
        mutation(changed);
        assert(!IsCurrentLiveGroupDirectDamageImpactContext(changed));
    };

    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.expectedCasterGuid = 0; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.currentCasterGuid = 11; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.expectedTargetGuid = 0; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.currentTargetGuid = 9002; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.expectedGroupId = 0; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.currentGroupId = 301; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.casterIsGroupMember = false; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.casterGroupIsBattleground = true; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.casterMapId = 34; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.targetMapId = 34; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.expectedInstanceId = 8; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.casterInstanceId = 8; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.targetInstanceId = 8; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.casterAndTargetShareMap = false; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.casterInWorld = false; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.targetInWorld = false; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.casterAlive = false; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.targetAlive = false; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.targetIsHostileCreature = false; });
    rejectedAfterMutation([](ResolvedDirectDamageImpactContext& c) { c.targetAttackable = false; });
}

void TestExactSingleResolvedDirectHealTargetContract()
{
    ResolvedDirectHealTarget target;
    target.targetGuid = 77;
    target.timeDelayMs = 0;
    target.effectMask = 0x01;
    target.missCondition = 0;
    target.reflectResult = 0;

    auto accepted = [&target](std::uint64_t expectedGuid = 77,
                              std::uint32_t unitCount = 1,
                              std::uint32_t gameObjectCount = 0,
                              std::uint32_t itemCount = 0)
    {
        return IsExactSingleResolvedDirectHealTarget(
            expectedGuid, unitCount, gameObjectCount, itemCount,
            target, 0, 0x01, 0, 0);
    };

    assert(accepted());

    // Exact recipient identity and a single resolved Unit are mandatory.
    assert(!accepted(0));
    assert(!accepted(78));
    assert(!accepted(77, 0));
    assert(!accepted(77, 2));
    assert(!accepted(77, 1, 1, 0));
    assert(!accepted(77, 1, 0, 1));

    // A nominally single Unit row is not enough if its impact state differs.
    target.timeDelayMs = 1;
    assert(!accepted());
    target.timeDelayMs = (static_cast<std::uint64_t>(1) << 32);
    assert(!accepted()); // The impact delay must never be narrowed or wrap to zero.
    target.timeDelayMs = 0;
    target.effectMask = 0x03;
    assert(!accepted());
    target.effectMask = 0x01;
    target.missCondition = 1;
    assert(!accepted());
    target.missCondition = 0;
    target.reflectResult = 1;
    assert(!accepted());
    target.reflectResult = 0;
    target.deleted = true;
    assert(!accepted());
    target.deleted = false;
    target.processed = true;
    assert(!accepted());
    target.processed = false;
    assert(accepted());
}

void TestResolvedDirectHealImpactContextRequiresSameLiveGroupShard()
{
    ResolvedDirectHealImpactContext context;
    context.expectedCasterGuid = 10;
    context.currentCasterGuid = 10;
    context.expectedRecipientGuid = 20;
    context.currentRecipientGuid = 20;
    context.expectedGroupId = 300;
    context.casterGroupId = 300;
    context.recipientGroupId = 300;
    context.expectedMapId = 33;
    context.casterMapId = 33;
    context.recipientMapId = 33;
    context.expectedInstanceId = 7;
    context.casterInstanceId = 7;
    context.recipientInstanceId = 7;
    context.expectedMapLifetimeGeneration = 90;
    context.casterMapLifetimeGeneration = 90;
    context.recipientMapLifetimeGeneration = 90;
    context.casterAndRecipientShareGroup = true;
    context.casterIsGroupMember = true;
    context.recipientIsGroupMember = true;
    context.casterAndRecipientShareMap = true;
    context.casterInWorld = true;
    context.recipientInWorld = true;
    context.casterAlive = true;
    context.recipientAlive = true;

    assert(IsCurrentLiveGroupDirectHealImpactContext(context));

    // Vanilla world Map 0 and non-instanced Instance 0 are valid identities.
    ResolvedDirectHealImpactContext worldContext = context;
    worldContext.expectedMapId = worldContext.casterMapId =
        worldContext.recipientMapId = 0;
    worldContext.expectedInstanceId = worldContext.casterInstanceId =
        worldContext.recipientInstanceId = 0;
    assert(IsCurrentLiveGroupDirectHealImpactContext(worldContext));

    auto rejectedAfterMutation = [&context](auto mutation)
    {
        ResolvedDirectHealImpactContext changed = context;
        mutation(changed);
        assert(!IsCurrentLiveGroupDirectHealImpactContext(changed));
    };

    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.expectedCasterGuid = 0; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.currentCasterGuid = 11; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.expectedRecipientGuid = 0; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.currentRecipientGuid = 21; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.expectedGroupId = 0; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.casterGroupId = 301; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.recipientGroupId = 301; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.casterAndRecipientShareGroup = false; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.casterIsGroupMember = false; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.recipientIsGroupMember = false; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.casterMapId = 34; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.recipientMapId = 34; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.casterAndRecipientShareMap = false; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.casterInstanceId = 8; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.recipientInstanceId = 8; });

    // A replacement Map can reuse the same (mapId, instanceId) pair. It must
    // still fail the old cast's impact context on its new lifetime generation.
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.expectedMapLifetimeGeneration = 0; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.casterMapLifetimeGeneration = 91; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.recipientMapLifetimeGeneration = 91; });

    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.casterInWorld = false; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.recipientInWorld = false; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.casterAlive = false; });
    rejectedAfterMutation([](ResolvedDirectHealImpactContext& c) { c.recipientAlive = false; });
}


void TestDirectHealThreatRecipientSetIdentity()
{
    std::vector<std::uint64_t> const expected{101, 202, 303};
    assert(IsCanonicalDirectHealThreatRecipientSet(expected));
    assert(IsExactDirectHealThreatRecipientSet(expected, expected));

    std::vector<std::uint64_t> const empty;
    assert(IsCanonicalDirectHealThreatRecipientSet(empty));
    assert(IsExactDirectHealThreatRecipientSet(empty, empty));

    assert(!IsExactDirectHealThreatRecipientSet(
        expected, std::vector<std::uint64_t>{101, 202}));
    assert(!IsExactDirectHealThreatRecipientSet(
        expected, std::vector<std::uint64_t>{101, 202, 303, 404}));
    assert(!IsExactDirectHealThreatRecipientSet(
        expected, std::vector<std::uint64_t>{101, 202, 404}));
    assert(!IsExactDirectHealThreatRecipientSet(
        expected, std::vector<std::uint64_t>{202, 101, 303}));
    assert(!IsExactDirectHealThreatRecipientSet(
        expected, std::vector<std::uint64_t>{101, 202, 202, 303}));
    assert(!IsExactDirectHealThreatRecipientSet(
        expected, std::vector<std::uint64_t>{0, 101, 202, 303}));
    assert(!IsExactDirectHealThreatRecipientSet(
        std::vector<std::uint64_t>{101, 202, 202},
        std::vector<std::uint64_t>{101, 202, 202}));
    assert(!IsExactDirectHealThreatRecipientSet(
        expected, std::vector<std::uint64_t>{}));

    std::vector<DirectHealThreatRecipientSnapshot> const threatExpected{
        {101, 0.0f}, {202, 250.0f}, {303, 600.5f}};
    assert(IsCanonicalDirectHealThreatRecipientSnapshot(threatExpected));
    assert(IsExactDirectHealThreatRecipientSnapshot(threatExpected, threatExpected));
    assert(HaveSameDirectHealThreatRecipientGuids(threatExpected, threatExpected));

    std::vector<DirectHealThreatRecipientSnapshot> changedAmount = threatExpected;
    changedAmount[1].threat += 0.25f;
    assert(HaveSameDirectHealThreatRecipientGuids(threatExpected, changedAmount));
    assert(!IsExactDirectHealThreatRecipientSnapshot(threatExpected, changedAmount));

    std::vector<DirectHealThreatRecipientSnapshot> changedIdentity = threatExpected;
    changedIdentity[1].hostileGuid = 204;
    assert(!HaveSameDirectHealThreatRecipientGuids(threatExpected, changedIdentity));
    assert(!IsExactDirectHealThreatRecipientSnapshot(threatExpected, changedIdentity));

    assert(!IsCanonicalDirectHealThreatRecipientSnapshot(
        std::vector<DirectHealThreatRecipientSnapshot>{{101, 100.0f}, {101, 200.0f}}));
    assert(!IsCanonicalDirectHealThreatRecipientSnapshot(
        std::vector<DirectHealThreatRecipientSnapshot>{{0, 100.0f}}));
    assert(!IsCanonicalDirectHealThreatRecipientSnapshot(
        std::vector<DirectHealThreatRecipientSnapshot>{{101, -1.0f}}));
    assert(!IsCanonicalDirectHealThreatRecipientSnapshot(
        std::vector<DirectHealThreatRecipientSnapshot>{
            {101, std::numeric_limits<float>::quiet_NaN()}}));
    assert(!IsCanonicalDirectHealThreatRecipientSnapshot(
        std::vector<DirectHealThreatRecipientSnapshot>{
            {101, std::numeric_limits<float>::infinity()}}));
}

void TestAuraProcResultContract() {
    enum class ProcResult {
        CantTrigger,
        Failed,
        Ok
    };

    using AuraProcResultContract::ResolveOnProcResult;

    auto const cantTrigger = ResolveOnProcResult(
        ProcResult::CantTrigger, ProcResult::CantTrigger, ProcResult::Failed,
        true, false);
    assert(cantTrigger.skipCurrentAura);
    assert(!cantTrigger.markAnyAuraProc);
    assert(!cantTrigger.updateChargeUsage);
    assert(!cantTrigger.consumeCharge);

    auto const failedNoBurn = ResolveOnProcResult(
        ProcResult::Failed, ProcResult::CantTrigger, ProcResult::Failed,
        true, false);
    assert(!failedNoBurn.skipCurrentAura);
    assert(failedNoBurn.markAnyAuraProc);
    assert(failedNoBurn.updateChargeUsage);
    assert(!failedNoBurn.consumeCharge);

    auto const failedBurn = ResolveOnProcResult(
        ProcResult::Failed, ProcResult::CantTrigger, ProcResult::Failed,
        true, true);
    assert(failedBurn.markAnyAuraProc);
    assert(failedBurn.updateChargeUsage);
    assert(failedBurn.consumeCharge);

    auto const successDefault = ResolveOnProcResult(
        ProcResult::Ok, ProcResult::CantTrigger, ProcResult::Failed,
        true, false);
    assert(!successDefault.skipCurrentAura);
    assert(successDefault.markAnyAuraProc);
    assert(successDefault.updateChargeUsage);
    assert(successDefault.consumeCharge);

    auto const successFailureBurn = ResolveOnProcResult(
        ProcResult::Ok, ProcResult::CantTrigger, ProcResult::Failed,
        true, true);
    assert(successFailureBurn.markAnyAuraProc);
    assert(successFailureBurn.updateChargeUsage);
    assert(!successFailureBurn.consumeCharge);

    auto const chargeLess = ResolveOnProcResult(
        ProcResult::Ok, ProcResult::CantTrigger, ProcResult::Failed,
        false, false);
    assert(!chargeLess.skipCurrentAura);
    assert(chargeLess.markAnyAuraProc);
    assert(!chargeLess.updateChargeUsage);
    assert(!chargeLess.consumeCharge);
}

void TestDirectHealHelpfulProcRiskClassifier() {
    constexpr std::uint32_t kDealHelpfulSpell = 1u << 4;
    constexpr std::uint32_t kTakeHelpfulSpell = 1u << 7;
    constexpr std::uint32_t kHarmfulSpell = 1u << 10;
    constexpr std::uint32_t kHelpfulSpellMask =
        kDealHelpfulSpell | kTakeHelpfulSpell;

    assert(!HasPotentialHelpfulSpellProc(
        false, false, 0, kDealHelpfulSpell));
    assert(HasPotentialHelpfulSpellProc(
        true, false, 0, kDealHelpfulSpell));
    assert(HasPotentialHelpfulSpellProc(
        false, true, 0, kDealHelpfulSpell));
    assert(HasPotentialHelpfulSpellProc(
        false, false, kDealHelpfulSpell, kDealHelpfulSpell));
    assert(HasPotentialHelpfulSpellProc(
        false, false, kTakeHelpfulSpell, kTakeHelpfulSpell));
    assert(!HasPotentialHelpfulSpellProc(
        false, false, kHarmfulSpell, kHelpfulSpellMask));
    assert(!HasPotentialHelpfulSpellProc(
        false, false, kDealHelpfulSpell, kTakeHelpfulSpell));

    // The typed closure inventory preserves why the estimator must stay
    // Unknown, including an AuraScript even when no proc flag is configured.
    std::uint32_t const casterAuraScriptRisk =
        ClassifyDirectHealHelpfulProcClosure(
            true, false, 0, kDealHelpfulSpell);
    assert(casterAuraScriptRisk ==
        (DIRECT_HEAL_CLOSURE_RISK_ACTIVE_AURA_SCRIPT |
         DIRECT_HEAL_CLOSURE_RISK_AURA_SCRIPT_CHECK_PROC |
         DIRECT_HEAL_CLOSURE_RISK_AURA_SCRIPT_PROC));
    assert(HasDirectHealEffectClosureRisk(
        casterAuraScriptRisk,
        DIRECT_HEAL_CLOSURE_RISK_ACTIVE_AURA_SCRIPT));
    assert(HasDirectHealEffectClosureRisk(
        casterAuraScriptRisk,
        DIRECT_HEAL_CLOSURE_RISK_AURA_SCRIPT_CHECK_PROC));
    assert(HasDirectHealEffectClosureRisk(
        casterAuraScriptRisk,
        DIRECT_HEAL_CLOSURE_RISK_AURA_SCRIPT_PROC));

    std::uint32_t const targetProcRisk =
        ClassifyDirectHealHelpfulProcClosure(
            false, false, kTakeHelpfulSpell, kTakeHelpfulSpell);
    assert(targetProcRisk == DIRECT_HEAL_CLOSURE_RISK_HELPFUL_PROC_FLAG);
    assert(!HasDirectHealEffectClosureRisk(
        targetProcRisk, DIRECT_HEAL_CLOSURE_RISK_ACTIVE_AURA_SCRIPT));

    std::uint32_t const combinedProcRisk =
        ClassifyDirectHealHelpfulProcClosure(
            true, true, kDealHelpfulSpell, kDealHelpfulSpell);
    assert(HasDirectHealEffectClosureRisk(
        combinedProcRisk,
        DIRECT_HEAL_CLOSURE_RISK_ACTIVE_AURA_SCRIPT));
    assert(HasDirectHealEffectClosureRisk(
        combinedProcRisk,
        DIRECT_HEAL_CLOSURE_RISK_HARDCODED_HELPFUL_PROC));
    assert(HasDirectHealEffectClosureRisk(
        combinedProcRisk,
        DIRECT_HEAL_CLOSURE_RISK_HELPFUL_PROC_FLAG));

    std::uint32_t const secondaryEffectRisk =
        ClassifyDirectHealSecondaryEffectClosure(true, true, true, true);
    assert(secondaryEffectRisk ==
        (DIRECT_HEAL_CLOSURE_RISK_TRIGGER_SPELL |
         DIRECT_HEAL_CLOSURE_RISK_TRIGGER_MISSILE |
         DIRECT_HEAL_CLOSURE_RISK_DUMMY_EFFECT |
         DIRECT_HEAL_CLOSURE_RISK_SCRIPT_EFFECT));
    assert(ClassifyDirectHealSpellScriptClosure(false) ==
        DIRECT_HEAL_CLOSURE_RISK_NONE);
    assert(ClassifyDirectHealSpellScriptClosure(true) ==
        DIRECT_HEAL_CLOSURE_RISK_CONFIGURED_SPELL_SCRIPT);

    // A configured SpellScript can issue nested casts outside the generic
    // proc-flag path; it is fail-closed until its callback is audited.
    assert(!HasUnboundedDirectHealSpellScript(false));
    assert(HasUnboundedDirectHealSpellScript(true));

    // TriggerSpell/Missile explicitly dispatch child casts, while Dummy and
    // ScriptEffect can issue hard-coded or ScriptMgr-driven nested casts.
    assert(!HasUnboundedDirectHealSecondarySpellEffect(
        false, false, false, false));
    assert(HasUnboundedDirectHealSecondarySpellEffect(
        true, false, false, false));
    assert(HasUnboundedDirectHealSecondarySpellEffect(
        false, true, false, false));
    assert(HasUnboundedDirectHealSecondarySpellEffect(
        false, false, true, false));
    assert(HasUnboundedDirectHealSecondarySpellEffect(
        false, false, false, true));

    // Add-target-trigger auras are checked at their actual active effect
    // index, including nonzero slots; inactive or nonmatching slots are safe.
    assert(!HasMatchingAddTargetTriggerAuraEffect(false, true, true));
    assert(!HasMatchingAddTargetTriggerAuraEffect(true, false, true));
    assert(!HasMatchingAddTargetTriggerAuraEffect(true, true, false));
    assert(HasMatchingAddTargetTriggerAuraEffect(true, true, true));
}

void TestDirectHealThreatComponentsSplitAcrossAllHostileReferences() {
    DirectHealThreatComponents components;

    // Core divides helpful healing assist and positive flat spell threat over
    // every HostileReference independently; only the assist path receives the
    // heal's spell threat multiplier before ThreatCalcHelper runs.
    assert(CalculateDirectHealThreatComponents(
        200.0f, 0.5f, 1.5f, 24.0f, 4, components));
    assert(std::fabs(components.assistThreatPerReference - 37.5f) < 0.0001f);
    assert(std::fabs(components.flatThreatPerReference - 6.0f) < 0.0001f);

    // Paladin's healing-assist coefficient is 25%; a zero flat row contributes
    // no second component and must not be mistaken for a missing recipient.
    assert(CalculateDirectHealThreatComponents(
        100.0f, 0.25f, 2.0f, 0.0f, 2, components));
    assert(std::fabs(components.assistThreatPerReference - 25.0f) < 0.0001f);
    assert(components.flatThreatPerReference == 0.0f);

    // No references cannot be treated as a completed estimate: callers must
    // preserve Unknown until the action's other threat/proc paths are closed.
    assert(!CalculateDirectHealThreatComponents(
        100.0f, 0.5f, 1.0f, 0.0f, 0, components));
    assert(components.assistThreatPerReference == 0.0f);
    assert(components.flatThreatPerReference == 0.0f);

    assert(!CalculateDirectHealThreatComponents(
        -1.0f, 0.5f, 1.0f, 0.0f, 1, components));
    assert(!CalculateDirectHealThreatComponents(
        100.0f, 1.1f, 1.0f, 0.0f, 1, components));
    assert(!CalculateDirectHealThreatComponents(
        100.0f, 0.5f, -1.0f, 0.0f, 1, components));
    assert(!CalculateDirectHealThreatComponents(
        100.0f, 0.5f, 1.0f, -1.0f, 1, components));
    assert(!CalculateDirectHealThreatComponents(
        std::numeric_limits<float>::max(), 1.0f, 2.0f,
        0.0f, 1, components));
}

void TestPriestSmiteDirectDamageActionBindsExactMainTankAssistAndActionId()
{
    Fixture f;
    f.bot.classId = PriestSmiteDirectDamageAction::PriestClassId;
    f.bot.roleId = static_cast<std::uint8_t>(PartyRole::RangedDamage);
    f.bot.isPlayerBot = true;
    f.snapshot.capturedAtMs = 1000;
    f.snapshot.hostilesComplete = true;
    f.snapshot.groupIdentity.coreGroupId = f.snapshot.groupId;
    f.snapshot.groupIdentity.generation = 6601u;

    PartyMemberSnapshot botMember;
    ConfigureMember(botMember, f.bot.guid, PartyRole::RangedDamage, 100, 100);
    botMember.mapId = f.snapshot.mapId;
    botMember.instanceId = f.snapshot.instanceId;
    f.snapshot.members.push_back(botMember);

    PartyMemberSnapshot tank;
    ConfigureMember(tank, 12, PartyRole::MainTank, 100, 100, true);
    tank.mapId = f.snapshot.mapId;
    tank.instanceId = f.snapshot.instanceId;
    tank.victimGuid = 22;
    f.snapshot.members.push_back(tank);

    HostileSnapshot hostile;
    hostile.guid = 22;
    hostile.victimGuid = tank.guid;
    hostile.alive = true;
    hostile.crowdControlProtected = false;
    f.snapshot.hostiles.push_back(hostile);

    MockDirectDamageRuntime runtime;
    DecisionContext context(f.snapshot, f.bot, f.coordinator, 1000,
        nullptr, nullptr, nullptr, nullptr, &runtime);

    PriestSmiteDirectDamageAction action;
    ActionCandidate candidate = Candidate(
        action.GetName(), 100.0f, ActionChannel::GlobalCooldown);
    candidate.targetGuid = hostile.guid;
    candidate.mainTankAssistGuid = tank.guid;
    candidate.spellId = PriestSmiteDirectDamageAction::SmiteRank1SpellId;

    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));

    DecisionContext const freshnessBoundaryContext(
        f.snapshot, f.bot, f.coordinator, 1250);
    assert(action.IsPossible(freshnessBoundaryContext, candidate, reason));
    DecisionContext const staleSnapshotContext(
        f.snapshot, f.bot, f.coordinator, 1251);
    assert(!action.IsPossible(staleSnapshotContext, candidate, reason));
    assert(reason == "priest_smite_direct_damage_snapshot_stale");

    ThreatImpactEstimate const estimate =
        action.EstimateThreatImpact(context, candidate);
    assert(estimate.completeness == ThreatImpactCompleteness::Complete);
    assert(estimate.snapshotEpoch == f.snapshot.epoch);
    assert(runtime.lastEstimateIdentity.snapshotEpoch == f.snapshot.epoch);
    assert(runtime.lastEstimateIdentity.command.actor.actor.guid == f.bot.guid);
    assert(runtime.lastEstimateIdentity.command.actor.groupId == f.snapshot.groupId);
    assert(runtime.lastEstimateIdentity.command.actor.groupLifetimeGeneration ==
        f.snapshot.groupIdentity.generation);
    assert(runtime.lastEstimateIdentity.command.mainTankGuid == tank.guid);
    assert(runtime.lastEstimateIdentity.command.targetGuid == hostile.guid);
    assert(runtime.lastEstimateIdentity.command.spellId ==
        PriestSmiteDirectDamageAction::SmiteRank1SpellId);
    assert(estimate.impacts.size() == 1);
    assert(estimate.impacts[0].hostileGuid == hostile.guid);
    assert(estimate.impacts[0].threatOwnerGuid == f.bot.guid);
    assert(estimate.impacts[0].bound == ThreatImpactBound::UpperBound);

    candidate.actionId = 901;
    candidate.threatActionId = 901;
    ActionExecutionResult const execution =
        action.ExecuteDetailed(context, candidate);
    assert(execution.result == ActionResult::Success);
    assert(runtime.preflightCount == 1);
    assert(runtime.startCount == 1);
    assert(runtime.lastIdentity.actor.actor.guid == f.bot.guid);
    assert(runtime.lastIdentity.actor.groupId == f.snapshot.groupId);
    assert(runtime.lastIdentity.actor.groupLifetimeGeneration ==
        f.snapshot.groupIdentity.generation);
    assert(runtime.lastIdentity.mainTankGuid == tank.guid);
    assert(runtime.lastIdentity.targetGuid == hostile.guid);
    assert(runtime.lastIdentity.spellId == PriestSmiteDirectDamageAction::SmiteRank1SpellId);
    assert(runtime.lastMainTankGuid == tank.guid);
    assert(runtime.lastTargetGuid == hostile.guid);
    assert(runtime.lastSpellId == PriestSmiteDirectDamageAction::SmiteRank1SpellId);
    assert(runtime.lastActionId == candidate.actionId);
    assert(runtime.lastThreatActionId == candidate.threatActionId);
    assert(runtime.lastStartIdentity.IsValid());
    assert(runtime.lastStartIdentity.command.mainTankGuid == tank.guid);
    assert(runtime.lastStartIdentity.command.targetGuid == hostile.guid);
    assert(runtime.lastStartIdentity.command.spellId ==
        PriestSmiteDirectDamageAction::SmiteRank1SpellId);
    assert(runtime.lastStartIdentity.ownerGuid == f.bot.guid);
    assert(runtime.lastStartIdentity.actionId == candidate.actionId);
    assert(runtime.lastStartIdentity.threatActionId == candidate.threatActionId);
    assert(!runtime.lastStartIdentity.hasGroupRaidAssignment);

    // Main Tank target changes are not silently retargeted.
    f.snapshot.members[1].victimGuid = 23;
    assert(!action.IsPossible(context, candidate, reason));
    f.snapshot.members[1].victimGuid = hostile.guid;

    // Incomplete hostile closure and CC-protected targets fail closed.
    f.snapshot.hostilesComplete = false;
    assert(!action.IsPossible(context, candidate, reason));
    f.snapshot.hostilesComplete = true;
    f.snapshot.hostiles[0].crowdControlProtected = true;
    assert(!action.IsPossible(context, candidate, reason));
    f.snapshot.hostiles[0].crowdControlProtected = false;

    // Wrong role/spell and missing exact action reservation identity are rejected.
    f.bot.roleId = static_cast<std::uint8_t>(PartyRole::Healer);
    assert(!action.IsPossible(context, candidate, reason));
    assert(reason == "priest_smite_direct_damage_invalid_actor_or_candidate");
    f.bot.roleId = static_cast<std::uint8_t>(PartyRole::RangedDamage);
    candidate.spellId = 586;
    assert(!action.IsPossible(context, candidate, reason));
    assert(reason == "priest_smite_direct_damage_invalid_actor_or_candidate");
    candidate.spellId = PriestSmiteDirectDamageAction::SmiteRank1SpellId;
    candidate.threatActionId = 0;
    ActionExecutionResult const missingThreatId =
        action.ExecuteDetailed(context, candidate);
    assert(missingThreatId.result == ActionResult::Impossible);
    assert(missingThreatId.reason ==
        "priest_smite_direct_damage_action_identity_invalid");
    assert(runtime.startCount == 1);
}

void TestPriestDirectHealActionRemainsFailClosedUntilThreatClosure() {
    Fixture f;
    f.bot.classId = PriestDirectHealAction::PriestClassId;
    f.bot.roleId = static_cast<std::uint8_t>(PartyRole::Healer);
    f.bot.isPlayerBot = true;
    f.bot.power = 500;
    f.bot.directHealSpells = {{2050, 120, 25}};
    f.snapshot.groupIdentity.coreGroupId = f.snapshot.groupId;
    f.snapshot.groupIdentity.generation = 7401u;

    PartyMemberSnapshot target;
    ConfigureMember(target, 22, PartyRole::Tank, 30, 100, true);
    target.mapId = f.snapshot.mapId;
    target.instanceId = f.snapshot.instanceId;
    f.snapshot.members.push_back(target);

    HostileSnapshot oneReferenceHostile;
    oneReferenceHostile.guid = 9101u;
    oneReferenceHostile.alive = true;
    ThreatEntrySnapshot oneReferenceEntry;
    oneReferenceEntry.unitGuid = target.guid;
    oneReferenceHostile.threat.push_back(oneReferenceEntry);
    f.snapshot.hostiles.push_back(oneReferenceHostile);

    HostileSnapshot twoReferenceHostile;
    twoReferenceHostile.guid = 9102u;
    twoReferenceHostile.alive = true;
    ThreatEntrySnapshot firstReference;
    firstReference.unitGuid = target.guid;
    ThreatEntrySnapshot secondReference;
    secondReference.unitGuid = target.guid;
    twoReferenceHostile.threat.push_back(firstReference);
    twoReferenceHostile.threat.push_back(secondReference);
    f.snapshot.hostiles.push_back(twoReferenceHostile);

    ActionCandidate candidate = Candidate(
        "core_priest_direct_heal", 75.0f, ActionChannel::GlobalCooldown);
    candidate.targetGuid = target.guid;
    candidate.spellId = 2050;

    MockDirectHealRuntime runtime;
    DecisionContext healContext(
        f.snapshot, f.bot, f.coordinator, 1000,
        nullptr, nullptr, nullptr, nullptr, &runtime);
    PriestDirectHealAction action;
    std::string reason;
    assert(action.IsPossible(healContext, candidate, reason));
    assert(action.IsUseful(healContext, candidate, reason));

    ThreatImpactEstimate const estimate =
        action.EstimateThreatImpact(healContext, candidate);
    assert(estimate.completeness == ThreatImpactCompleteness::Unknown);
    assert(estimate.snapshotEpoch == f.snapshot.epoch);
    assert(estimate.impacts.empty());
    assert(!estimate.reason.empty());
    assert(runtime.lastThreatEstimateIdentity.snapshotEpoch == f.snapshot.epoch);
    assert(runtime.lastThreatEstimateIdentity.command.actor.actor.guid == f.bot.guid);
    assert(runtime.lastThreatEstimateIdentity.command.actor.groupId == f.snapshot.groupId);
    assert(runtime.lastThreatEstimateIdentity.command.recipient.guid == target.guid);
    assert(runtime.lastThreatEstimateIdentity.command.spellId == candidate.spellId);
    assert(runtime.lastThreatEstimateIdentity.hostiles.size() == 2);
    auto const* oneReferenceSummary =
        runtime.lastThreatEstimateIdentity.FindHostile(oneReferenceHostile.guid);
    auto const* twoReferences =
        runtime.lastThreatEstimateIdentity.FindHostile(twoReferenceHostile.guid);
    assert(oneReferenceSummary && oneReferenceSummary->alive &&
        oneReferenceSummary->hasExactlyOneRecipientThreatEntry);
    assert(twoReferences && twoReferences->alive &&
        !twoReferences->hasExactlyOneRecipientThreatEntry);

    // The action may be exercised in isolation, but the Engine must reject it
    // before any Core side effect until the entire heal threat envelope closes.
    PartyBotEngine::PartyBotEngine engine;
    assert(engine.RegisterAction(std::shared_ptr<Action>(
        new PriestDirectHealAction())));
    std::shared_ptr<TestTrigger> trigger(new TestTrigger("priest_heal_probe"));
    trigger->generated.push_back(candidate);
    std::shared_ptr<Strategy> strategy(new Strategy("priest_heal_probe"));
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);
    DecisionReport report = engine.Evaluate(f.context);
    assert(report.selectedIndices.empty());
    assert(report.candidates.size() == 1);
    assert(report.candidates[0].status == CandidateStatus::RejectedThreatUnknown);
    assert(report.candidates[0].reason == "threat_impact_estimate_unknown");

    f.bot.power = 1;
    assert(!action.IsPossible(f.context, candidate, reason));
    f.bot.power = 500;
    f.snapshot.members[0].health = f.snapshot.members[0].maxHealth;
    assert(!action.IsPossible(f.context, candidate, reason));
    f.snapshot.members[0].health = 30;

    // Every boundary remains snapshot-local and fail-closed before Core.
    candidate.channel = ActionChannel::Utility;
    assert(!action.IsPossible(f.context, candidate, reason));
    candidate.channel = ActionChannel::GlobalCooldown;
    f.bot.currentSpellId = 2050;
    assert(!action.IsPossible(f.context, candidate, reason));
    f.bot.currentSpellId = 0;
    f.bot.directHealSpells.clear();
    assert(!action.IsPossible(f.context, candidate, reason));
    f.bot.directHealSpells = {{2050, 120, 25}};
    f.snapshot.members[0].alive = false;
    assert(!action.IsPossible(f.context, candidate, reason));
    f.snapshot.members[0].alive = true;
    f.snapshot.members[0].online = false;
    assert(!action.IsPossible(f.context, candidate, reason));
    f.snapshot.members[0].online = true;
    f.snapshot.members[0].mapId += 1;
    assert(!action.IsPossible(f.context, candidate, reason));
}

void TestPriestDirectHealSelectionUsesAffordableClosestRank() {
    PartyMemberSnapshot healer;
    ConfigureMember(healer, 11, PartyRole::Healer, 100, 100);
    healer.isPlayerBot = true;
    healer.power = 500;
    healer.directHealSpells = {
        {501, 1200, 250},
        {502, 800, 180},
        {503, 400, 90},
        {504, 200, 40}
    };

    PriestDirectHealSelection selection;
    assert(SelectPriestDirectHealSpell(healer, 700, selection));
    assert(selection.spellId == 502);
    assert(selection.baseHealing == 800);
    assert(selection.manaCost == 180);

    // When no affordable rank covers the deficit, use the strongest
    // affordable rank rather than selecting an unaffordable larger spell.
    healer.power = 100;
    assert(SelectPriestDirectHealSpell(healer, 700, selection));
    assert(selection.spellId == 503);
    assert(selection.baseHealing == 400);
    assert(selection.manaCost == 90);

    // If all affordable ranks under-heal, choose the strongest one.
    healer.power = 500;
    assert(SelectPriestDirectHealSpell(healer, 1300, selection));
    assert(selection.spellId == 501);
    assert(selection.baseHealing == 1200);

    // Equal healing chooses lower mana, then lower spell ID deterministically.
    healer.directHealSpells = {
        {602, 800, 180},
        {601, 800, 120},
        {600, 800, 120}
    };
    assert(SelectPriestDirectHealSpell(healer, 700, selection));
    assert(selection.spellId == 600);
    assert(selection.manaCost == 120);

    healer.directHealSpells.push_back({600, 1000, 100});
    assert(!SelectPriestDirectHealSpell(healer, 700, selection));
    assert(!selection.IsValid());

    healer.directHealSpells.clear();
    assert(!SelectPriestDirectHealSpell(healer, 700, selection));
    healer.directHealSpells = {{700, 800, 180}};
    healer.isPlayerBot = false;
    assert(!SelectPriestDirectHealSpell(healer, 700, selection));
    healer.isPlayerBot = true;
    healer.online = false;
    assert(!SelectPriestDirectHealSpell(healer, 700, selection));
    healer.online = true;
    healer.alive = false;
    assert(!SelectPriestDirectHealSpell(healer, 700, selection));
    healer.alive = true;
    healer.roleId = static_cast<std::uint8_t>(PartyRole::Tank);
    assert(!SelectPriestDirectHealSpell(healer, 700, selection));
}

void TestShamanLesserHealingWavePolicyUsesExplicitRankAllowList()
{
    PartySnapshot snapshot;
    snapshot.groupId = 911;
    snapshot.mapId = 1;
    snapshot.instanceId = 13;
    snapshot.epoch = 92;

    PartyMemberSnapshot shaman, tank;
    ConfigureMember(shaman, 111, PartyRole::Healer, 100, 100);
    shaman.classId = 7; // Vanilla Shaman.
    shaman.isPlayerBot = true;
    shaman.power = 200;
    shaman.mapId = snapshot.mapId;
    shaman.instanceId = snapshot.instanceId;
    shaman.directHealSpells = {
        {8004, 170, 105, 1500, true},
        {8008, 257, 145, 1500, true},
        {8010, 349, 185, 1500, true},
        {10466, 450, 235, 1500, true},
        {10467, 620, 305, 1500, true},
        {10468, 850, 380, 1500, true},
        // Chain Heal has a Heal effect, but is not a Lesser Healing Wave rank
        // and its target fan-out is not supported by the one-target adapter.
        {1064, 1200, 260, 2500, false},
        // A different class' larger direct heal is not eligible either.
        {2050, 2000, 20, 2000, true}
    };

    ConfigureMember(tank, 222, PartyRole::Tank, 100, 400, true);
    tank.mapId = snapshot.mapId;
    tank.instanceId = snapshot.instanceId;
    snapshot.members = {shaman, tank};

    DirectHealSpellSelection selected;
    assert(SelectShamanLesserHealingWave(
        *snapshot.FindMember(shaman.guid), 300, selected));
    assert(selected.spellId == 8010);
    assert(selected.baseHealing == 349);
    assert(selected.manaCost == 185);
    assert(selected.castTimeMs == 1500);

    // When the best rank is unaffordable, fall back to the strongest
    // affordable LHW rank, not Chain Heal or another class' direct heal.
    snapshot.members[0].power = 160;
    assert(SelectShamanLesserHealingWave(snapshot.members[0], 300, selected));
    assert(selected.spellId == 8008);
    assert(selected.baseHealing == 257);
    assert(selected.manaCost == 145);
    assert(selected.castTimeMs == 1500);

    HealerDecisionSelection decision;
    assert(SelectShamanHealingDecision(snapshot, shaman.guid, decision));
    assert(decision.IsValid());
    assert(decision.target.targetGuid == tank.guid);
    assert(decision.target.missingHealth == 300);
    assert(decision.spell.spellId == 8008);

    snapshot.members[0].power = 100;
    assert(!SelectShamanLesserHealingWave(snapshot.members[0], 300, selected));
    assert(!selected.IsValid());

    // The adapter is class-locked and cannot be reused as a Paladin/Priest picker.
    snapshot.members[0].power = 200;
    snapshot.members[0].classId = 2;
    assert(!SelectShamanLesserHealingWave(snapshot.members[0], 300, selected));
    assert(!selected.IsValid());

    assert(IsShamanLesserHealingWaveRank(8004));
    assert(IsShamanLesserHealingWaveRank(8008));
    assert(IsShamanLesserHealingWaveRank(8010));
    assert(IsShamanLesserHealingWaveRank(10466));
    assert(IsShamanLesserHealingWaveRank(10467));
    assert(IsShamanLesserHealingWaveRank(10468));
    // These stale IDs are not Lesser Healing Wave ranks in Vanilla 1.12.1.
    assert(!IsShamanLesserHealingWaveRank(10469));
    assert(!IsShamanLesserHealingWaveRank(10470));
    assert(!IsShamanLesserHealingWaveRank(10471));
    assert(!IsShamanLesserHealingWaveRank(1064));
    assert(!IsShamanLesserHealingWaveRank(2050));
}

void TestClassNeutralHealerPolicyAcceptsPaladinProfile()
{
    PartySnapshot snapshot;
    snapshot.groupId = 910;
    snapshot.mapId = 1;
    snapshot.instanceId = 12;
    snapshot.epoch = 91;

    PartyMemberSnapshot paladin, tank;
    ConfigureMember(paladin, 101, PartyRole::Healer, 100, 100);
    paladin.classId = 2; // Vanilla Paladin; the shared policy has no Priest gate.
    paladin.isPlayerBot = true;
    paladin.power = 40;
    paladin.directHealSpells = {
        {1501, 70, 20, 2500, true},
        {1502, 120, 35, 3500, true},
        // A larger spell with an unsupported fan-out shape must not win rank selection.
        {1503, 900, 0, 0, false}
    };
    paladin.mapId = snapshot.mapId;
    paladin.instanceId = snapshot.instanceId;

    ConfigureMember(tank, 202, PartyRole::Tank, 20, 100, true);
    tank.mapId = snapshot.mapId;
    tank.instanceId = snapshot.instanceId;
    snapshot.members = {paladin, tank};

    HealerTargetSelection target;
    assert(SelectHealerTarget(snapshot, paladin.guid, target));
    assert(target.targetGuid == tank.guid);
    assert(target.missingHealth == 80);
    assert(target.deficitBasisPoints == 8000);
    assert(GetUncoveredMissingHealth(
        snapshot, *snapshot.FindMember(tank.guid), paladin.guid, nullptr, 0) == 80);

    DirectHealSpellSelection spell;
    assert(SelectDirectHealSpell(*snapshot.FindMember(paladin.guid), 80, spell));
    assert(spell.spellId == 1502);
    assert(spell.baseHealing == 120);
    assert(spell.manaCost == 35);

    // Cast time is available to a class adapter for its rank policy, but does
    // not authorize dispatch or imply that the current threat gate accepts it.
    assert(snapshot.FindMember(paladin.guid)->directHealSpells[0].castTimeMs == 2500);

    // If no affordable supported rank covers the deficit, choose the strongest
    // affordable supported under-heal. The unsupported stronger row stays out.
    snapshot.members[0].power = 25;
    assert(SelectDirectHealSpell(snapshot.members[0], 80, spell));
    assert(spell.spellId == 1501);

    HealerDecisionSelection decision;
    assert(SelectHealerDecision(snapshot, paladin.guid, decision));
    assert(decision.IsValid());
    assert(decision.target.targetGuid == tank.guid);
    assert(decision.spell.spellId == 1501);

    // The legacy Priest entry point retains its explicit class restriction.
    PriestHealingTargetSelection priestTarget;
    assert(!SelectPriestHealingTarget(snapshot, paladin.guid, priestTarget));
    assert(!priestTarget.IsValid());

    snapshot.members[0].roleId =
        static_cast<std::uint8_t>(PartyRole::Tank);
    assert(!SelectHealerTarget(snapshot, paladin.guid, target));
    assert(!target.IsValid());
}

void TestSurvivalFirstHealerTargetPrioritizesEmergencyAndTankSafety()
{
    HealerSurvivalPolicyConfig config;
    config.emergencyHealthFloorBasisPoints = 2000;
    config.tankSafetyFloorBasisPoints = 4500;
    config.emergencyLeadTimeMs = 200;

    auto makeCandidate = [](Guid guid, std::uint32_t effectiveHealth,
                            std::uint32_t maxHealth,
                            std::uint32_t uncoveredMissingHealth)
    {
        HealerSurvivalCandidate candidate;
        candidate.targetGuid = guid;
        candidate.effectiveHealth = effectiveHealth;
        candidate.maxHealth = maxHealth;
        candidate.uncoveredMissingHealth = uncoveredMissingHealth;
        return candidate;
    };

    HealerSurvivalCandidate tank = makeCandidate(101, 400, 1000, 600);
    tank.isTank = true;
    tank.isMainTank = true;
    tank.healArrivalMs = 1200;
    tank.healArrivalKnown = true;
    tank.arrivalForecastComplete = true;
    tank.projectedHealthAtHealArrival = 360;

    HealerSurvivalCandidate injured = makeCandidate(202, 260, 1000, 740);
    std::vector<HealerSurvivalCandidate> candidates = {injured, tank};
    HealerTargetSelection selected;
    HealerSurvivalPriorityTier selectedTier;
    assert(SelectHealerTargetSurvivalFirst(
        candidates, config, selected, &selectedTier));
    assert(selected.targetGuid == tank.targetGuid);
    assert(selectedTier == HealerSurvivalPriorityTier::TankSafety);

    // An imminent non-tank rescue overrides ordinary tank-safety work.
    HealerSurvivalCandidate emergency = makeCandidate(303, 300, 1000, 700);
    emergency.healArrivalMs = 1000;
    emergency.healArrivalKnown = true;
    emergency.timeToDeathKnown = true;
    emergency.timeToDeathMs = 1100;
    candidates = {tank, injured, emergency};
    assert(SelectHealerTargetSurvivalFirst(
        candidates, config, selected, &selectedTier));
    assert(selected.targetGuid == emergency.targetGuid);
    assert(selectedTier == HealerSurvivalPriorityTier::Emergency);

    // Within the emergency tier, earliest known death beats a lower health
    // percentage when that lower-health target has more time remaining.
    HealerSurvivalCandidate soonest = makeCandidate(404, 180, 1000, 820);
    soonest.healArrivalMs = 1000;
    soonest.healArrivalKnown = true;
    soonest.timeToDeathKnown = true;
    soonest.timeToDeathMs = 700;
    HealerSurvivalCandidate lowerHealth = makeCandidate(505, 100, 1000, 900);
    lowerHealth.healArrivalMs = 1000;
    lowerHealth.healArrivalKnown = true;
    lowerHealth.timeToDeathKnown = true;
    lowerHealth.timeToDeathMs = 900;
    candidates = {lowerHealth, soonest};
    assert(SelectHealerTargetSurvivalFirst(
        candidates, config, selected, &selectedTier));
    assert(selected.targetGuid == soonest.targetGuid);
    assert(selectedTier == HealerSurvivalPriorityTier::Emergency);

    // Routine stabilization compares normalized health, not raw missing
    // points from characters with different max-health pools.
    HealerSurvivalCandidate twentyFivePercent =
        makeCandidate(606, 250, 1000, 750);
    HealerSurvivalCandidate twentyTwoPercent =
        makeCandidate(707, 44, 200, 156);
    HealerSurvivalCandidate healthyTank = makeCandidate(808, 800, 1000, 200);
    healthyTank.isTank = true;
    candidates = {twentyFivePercent, healthyTank, twentyTwoPercent};
    assert(SelectHealerTargetSurvivalFirst(
        candidates, config, selected, &selectedTier));
    assert(selected.targetGuid == twentyTwoPercent.targetGuid);
    assert(selectedTier == HealerSurvivalPriorityTier::PartyStability);

    // An incomplete projection must not convert an uninitialized zero value
    // into a fabricated emergency; the configured tank floor still applies.
    HealerSurvivalCandidate unknownForecastTank =
        makeCandidate(909, 400, 1000, 600);
    unknownForecastTank.isTank = true;
    unknownForecastTank.projectedHealthAtHealArrival = 0;
    HealerSurvivalCandidate unknownForecastParty =
        makeCandidate(1001, 350, 1000, 650);
    unknownForecastParty.projectedHealthAtHealArrival = 0;
    candidates = {unknownForecastParty, unknownForecastTank};
    assert(SelectHealerTargetSurvivalFirst(
        candidates, config, selected, &selectedTier));
    assert(selected.targetGuid == unknownForecastTank.targetGuid);
    assert(selectedTier == HealerSurvivalPriorityTier::TankSafety);


    // A known time-to-death without a known heal arrival must not be compared
    // against a default zero-millisecond arrival and promoted to Emergency.
    HealerSurvivalCandidate unknownArrival =
        makeCandidate(1050, 500, 1000, 500);
    unknownArrival.timeToDeathKnown = true;
    unknownArrival.timeToDeathMs = 1;
    candidates = {unknownArrival};
    assert(SelectHealerTargetSurvivalFirst(
        candidates, config, selected, &selectedTier));
    assert(selected.targetGuid == unknownArrival.targetGuid);
    assert(selectedTier == HealerSurvivalPriorityTier::PartyStability);

    // A complete arrival projection without a known arrival instant is malformed.
    unknownArrival.arrivalForecastComplete = true;
    unknownArrival.projectedHealthAtHealArrival = 500;
    candidates = {unknownArrival};
    assert(!SelectHealerTargetSurvivalFirst(
        candidates, config, selected, &selectedTier));
    assert(!selected.IsValid());

    HealerSurvivalCandidate tiedHigh = makeCandidate(1202, 300, 1000, 700);
    HealerSurvivalCandidate tiedLow = makeCandidate(1101, 300, 1000, 700);
    candidates = {tiedHigh, tiedLow};
    assert(SelectHealerTargetSurvivalFirst(
        candidates, config, selected, &selectedTier));
    assert(selected.targetGuid == tiedLow.targetGuid);

    HealerSurvivalPolicyConfig invalidConfig = config;
    invalidConfig.tankSafetyFloorBasisPoints = 10001;
    assert(!SelectHealerTargetSurvivalFirst(
        candidates, invalidConfig, selected, &selectedTier));
    assert(!selected.IsValid());

    candidates = {tiedLow, tiedLow};
    assert(!SelectHealerTargetSurvivalFirst(
        candidates, config, selected, &selectedTier));
    assert(!selected.IsValid());

    HealerSurvivalCandidate malformed = makeCandidate(1303, 300, 1000, 700);
    malformed.isMainTank = true;
    malformed.isTank = false;
    candidates = {malformed};
    assert(!SelectHealerTargetSurvivalFirst(
        candidates, config, selected, &selectedTier));
    assert(!selected.IsValid());
}

void TestObservedDamageSourceClosureRequiresCompleteCurrentHostileSet()
{
    std::uint32_t const nowMs = 10000;
    Guid const targetGuid = 22001;
    ObservedDamageSourceClosureConfig config;
    config.groupId = 220;
    config.mapId = 33;
    config.instanceId = 101;
    config.maxSnapshotAgeMs = 250;
    config.observationWindowMs = 3000;
    config.minimumSamplesPerSource = 2;

    PartySnapshot snapshot;
    snapshot.groupId = config.groupId;
    snapshot.mapId = config.mapId;
    snapshot.instanceId = config.instanceId;
    snapshot.epoch = 77;
    snapshot.capturedAtMs = nowMs - 50;
    snapshot.hostilesComplete = true;

    PartyMemberSnapshot target;
    target.guid = targetGuid;
    target.mapId = config.mapId;
    target.instanceId = config.instanceId;
    target.health = 300;
    target.maxHealth = 1000;
    target.online = true;
    target.alive = true;
    snapshot.members.push_back(target);
    PartyMemberSnapshot otherTarget = target;
    otherTarget.guid = 22002;
    snapshot.members.push_back(otherTarget);

    auto addHostile = [&](Guid guid)
    {
        HostileSnapshot hostile;
        hostile.guid = guid;
        hostile.victimGuid = targetGuid;
        hostile.health = 500;
        hostile.maxHealth = 1000;
        hostile.positionValid = true;
        hostile.alive = true;
        snapshot.hostiles.push_back(hostile);
    };
    addHostile(23001);
    addHostile(23002);

    auto makeEvent = [&](Guid attackerGuid, std::uint32_t occurredAtMs)
    {
        ObservedDamageEvent event;
        event.targetGuid = targetGuid;
        event.attackerGuid = attackerGuid;
        event.damageAmount = 25;
        event.healthBefore = 500;
        event.healthAfter = 475;
        event.spellId = 0;
        event.damageType = 0;
        event.occurredAtMs = occurredAtMs;
        event.groupId = config.groupId;
        event.mapId = config.mapId;
        event.instanceId = config.instanceId;
        return event;
    };

    std::vector<ObservedDamageEvent> events = {
        makeEvent(23001, nowMs - 1200),
        makeEvent(23001, nowMs - 300),
        makeEvent(23002, nowMs - 1000),
        makeEvent(23002, nowMs - 200)
    };
    ObservedDamageSourceClosureAssessment assessment;
    assert(AssessObservedDamageSourceClosure(
        snapshot, targetGuid, events, nowMs, config, assessment));
    assert(assessment.IsComplete());
    assert(assessment.reason == ObservedDamageSourceClosureReason::None);
    assert(assessment.sourceCount == 2);
    assert(assessment.totalSampleCount == 4);
    assert(assessment.sources[0].attackerGuid == 23001);
    assert(assessment.sources[0].sampleCount == 2);
    assert(assessment.sources[0].oldestSampleAgeMs == 1200);
    assert(assessment.sources[0].newestSampleAgeMs == 300);
    assert(assessment.sources[1].attackerGuid == 23002);
    assert(assessment.sources[1].sampleCount == 2);

    // A current hostile's hit on another party member inside the encounter
    // window proves it changed targets; its earlier samples cannot be reused.
    std::vector<ObservedDamageEvent> targetSwitched = events;
    ObservedDamageEvent switchedHit = makeEvent(23001, nowMs - 100);
    switchedHit.targetGuid = otherTarget.guid;
    targetSwitched.push_back(switchedHit);
    assert(!AssessObservedDamageSourceClosure(
        snapshot, targetGuid, targetSwitched, nowMs, config, assessment));
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::TargetChangedDuringWindow);

    // Damage to an unrelated party member from an attacker outside this
    // target's current hostile set does not invalidate this target's sources.
    std::vector<ObservedDamageEvent> unrelatedPartyDamage = events;
    ObservedDamageEvent unrelatedHit = makeEvent(23998, nowMs - 100);
    unrelatedHit.targetGuid = otherTarget.guid;
    unrelatedPartyDamage.push_back(unrelatedHit);
    assert(AssessObservedDamageSourceClosure(
        snapshot, targetGuid, unrelatedPartyDamage, nowMs, config, assessment));

    PartySnapshot incomplete = snapshot;
    incomplete.hostilesComplete = false;
    assert(!AssessObservedDamageSourceClosure(
        incomplete, targetGuid, events, nowMs, config, assessment));
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::IncompleteHostileSet);

    std::vector<ObservedDamageEvent> oneSourceOnly = {
        makeEvent(23001, nowMs - 1200),
        makeEvent(23001, nowMs - 300)
    };
    assert(!AssessObservedDamageSourceClosure(
        snapshot, targetGuid, oneSourceOnly, nowMs, config, assessment));
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::InsufficientSamples);

    // A source change inside the observation window invalidates the interval.
    std::vector<ObservedDamageEvent> switchedSource = events;
    switchedSource.push_back(makeEvent(23999, nowMs - 100));
    assert(!AssessObservedDamageSourceClosure(
        snapshot, targetGuid, switchedSource, nowMs, config, assessment));
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::ForeignObservedSource);

    // A newly targeting hostile cannot inherit an older source's rate.
    PartySnapshot newAttacker = snapshot;
    HostileSnapshot newcomer;
    newcomer.guid = 23003;
    newcomer.victimGuid = targetGuid;
    newcomer.health = 700;
    newcomer.maxHealth = 1000;
    newcomer.positionValid = true;
    newcomer.alive = true;
    newAttacker.hostiles.push_back(newcomer);
    assert(!AssessObservedDamageSourceClosure(
        newAttacker, targetGuid, events, nowMs, config, assessment));
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::InsufficientSamples);

    std::vector<ObservedDamageEvent> sameTimestamp = {
        makeEvent(23001, nowMs - 500),
        makeEvent(23001, nowMs - 500),
        makeEvent(23002, nowMs - 1000),
        makeEvent(23002, nowMs - 200)
    };
    assert(!AssessObservedDamageSourceClosure(
        snapshot, targetGuid, sameTimestamp, nowMs, config, assessment));
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::InsufficientSamples);

    std::vector<ObservedDamageEvent> staleSource = {
        makeEvent(23001, nowMs - 4000),
        makeEvent(23001, nowMs - 500),
        makeEvent(23002, nowMs - 1000),
        makeEvent(23002, nowMs - 200)
    };
    assert(!AssessObservedDamageSourceClosure(
        snapshot, targetGuid, staleSource, nowMs, config, assessment));
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::InsufficientSamples);

    PartySnapshot foreign = snapshot;
    foreign.instanceId += 1;
    assert(!AssessObservedDamageSourceClosure(
        foreign, targetGuid, events, nowMs, config, assessment));
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::ForeignShardSnapshot);

    PartySnapshot oldSnapshot = snapshot;
    oldSnapshot.capturedAtMs = nowMs - 1000;
    assert(!AssessObservedDamageSourceClosure(
        oldSnapshot, targetGuid, events, nowMs, config, assessment));
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::StaleSnapshot);

    assert(!AssessObservedDamageSourceClosure(
        snapshot, 99999, events, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageSourceClosureReason::MissingTarget);

    PartySnapshot deadHostile = snapshot;
    deadHostile.hostiles[0].alive = false;
    assert(!AssessObservedDamageSourceClosure(
        deadHostile, targetGuid, events, nowMs, config, assessment));
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::InvalidCurrentHostile);

    PartySnapshot duplicateHostile = snapshot;
    duplicateHostile.hostiles.push_back(duplicateHostile.hostiles[0]);
    assert(!AssessObservedDamageSourceClosure(
        duplicateHostile, targetGuid, events, nowMs, config, assessment));
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::DuplicateHostileGuid);

    std::vector<ObservedDamageEvent> malformed = events;
    malformed[0].damageAmount += 1;
    assert(!AssessObservedDamageSourceClosure(
        snapshot, targetGuid, malformed, nowMs, config, assessment));
    assert(assessment.reason ==
        ObservedDamageSourceClosureReason::MalformedObservedEvent);

    ObservedDamageSourceClosureConfig wrongConfig = config;
    wrongConfig.minimumSamplesPerSource = 1;
    assert(!AssessObservedDamageSourceClosure(
        snapshot, targetGuid, events, nowMs, wrongConfig, assessment));
    assert(assessment.reason == ObservedDamageSourceClosureReason::InvalidConfig);
}

void TestObservedDamageRateRequiresTwoCompleteMeleeWindows()
{
    std::uint32_t const nowMs = 10000;
    Guid const targetGuid = 32001;
    ObservedDamageRateConfig config;
    config.sourceClosure.groupId = 320;
    config.sourceClosure.mapId = 33;
    config.sourceClosure.instanceId = 101;
    config.sourceClosure.maxSnapshotAgeMs = 250;
    config.sourceClosure.observationWindowMs = 8000;
    config.sourceClosure.minimumSamplesPerSource = 2;
    config.minimumSamplesPerSourcePerWindow = 2;
    config.minimumSampleSpanMs = 1000;

    PartySnapshot snapshot;
    snapshot.groupId = config.sourceClosure.groupId;
    snapshot.mapId = config.sourceClosure.mapId;
    snapshot.instanceId = config.sourceClosure.instanceId;
    snapshot.epoch = 91;
    snapshot.capturedAtMs = nowMs - 25;
    snapshot.hostilesComplete = true;
    PartyMemberSnapshot target;
    target.guid = targetGuid;
    target.mapId = snapshot.mapId;
    target.instanceId = snapshot.instanceId;
    target.health = 300;
    target.maxHealth = 1000;
    target.online = true;
    target.alive = true;
    snapshot.members.push_back(target);
    PartyMemberSnapshot otherTarget = target;
    otherTarget.guid = 32002;
    snapshot.members.push_back(otherTarget);

    auto addHostile = [&](Guid guid)
    {
        HostileSnapshot hostile;
        hostile.guid = guid;
        hostile.victimGuid = targetGuid;
        hostile.health = 500;
        hostile.maxHealth = 1000;
        hostile.positionValid = true;
        hostile.alive = true;
        snapshot.hostiles.push_back(hostile);
    };
    addHostile(33001);
    addHostile(33002);

    auto makeEvent = [&](Guid attacker, std::uint32_t ageMs,
                         std::uint32_t healthLoss, std::uint32_t physicalMitigation)
    {
        ObservedDamageEvent event;
        event.targetGuid = targetGuid;
        event.attackerGuid = attacker;
        event.damageAmount = healthLoss;
        event.healthBefore = 500;
        event.healthAfter = 500 - healthLoss;
        event.spellId = 0;
        event.damageType = 0;
        event.physicalMitigationAmount = physicalMitigation;
        event.absorbedAmount = 2;
        event.resistedAmount = 1;
        event.mitigationDetailsKnown = true;
        event.occurredAtMs = nowMs - ageMs;
        event.groupId = snapshot.groupId;
        event.mapId = snapshot.mapId;
        event.instanceId = snapshot.instanceId;
        return event;
    };
    std::vector<ObservedDamageEvent> events = {
        makeEvent(33001, 7500, 10, 5),
        makeEvent(33002, 6500, 7, 5),
        makeEvent(33001, 5500, 10, 5),
        makeEvent(33002, 4500, 7, 5),
        makeEvent(33001, 3500, 12, 5),
        makeEvent(33002, 2500, 8, 5),
        makeEvent(33001, 1500, 12, 5),
        makeEvent(33002, 500, 8, 5)
    };

    ObservedDamageRateAssessment assessment;
    assert(AssessObservedDamageRate(snapshot, targetGuid, events, nowMs, config, assessment));
    assert(assessment.IsComplete());
    assert(assessment.sourceCount == 2 && assessment.totalSampleCount == 8);
    assert(assessment.sources[0].attackerGuid == 33001);
    assert(assessment.sources[0].previousWindowPressurePerSecond == 18);
    assert(assessment.sources[0].recentWindowPressurePerSecond == 20);
    assert(assessment.sources[0].conservativePressurePerSecond == 20);
    assert(assessment.sources[1].attackerGuid == 33002);
    assert(assessment.sources[1].previousWindowPressurePerSecond == 15);
    assert(assessment.sources[1].recentWindowPressurePerSecond == 16);
    assert(assessment.sources[1].conservativePressurePerSecond == 16);
    assert(assessment.totalPressurePerSecond == 36);
    assert(assessment.timeToHealthDepletionLowerBoundMs == 8333);

    // A single current hostile with a large adjacent-window jump is not a
    // stable pressure source. Do not let the other source's stable rate mask it.
    std::vector<ObservedDamageEvent> unstablePerSourceRate = events;
    for (std::size_t index : {std::size_t(4), std::size_t(6)})
    {
        unstablePerSourceRate[index].damageAmount = 100;
        unstablePerSourceRate[index].healthAfter = 400;
    }
    assert(!AssessObservedDamageRate(
        snapshot, targetGuid, unstablePerSourceRate, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::UnstableSourceRate);
    assert(assessment.sourceClosureReason == ObservedDamageSourceClosureReason::None);
    assert(!assessment.IsComplete());
    assert(assessment.sources.empty() && assessment.totalPressurePerSecond == 0);

    ObservedDamageRateConfig invalidRateRatio = config;
    invalidRateRatio.maximumAdjacentWindowRateRatioBasisPoints = 9999;
    assert(!AssessObservedDamageRate(
        snapshot, targetGuid, events, nowMs, invalidRateRatio, assessment));
    assert(assessment.reason == ObservedDamageRateReason::InvalidConfig);

    // Encounter-wide history must reject a current source that hit another
    // party member during this target's otherwise complete rate window.
    std::vector<ObservedDamageEvent> targetChangedRates = events;
    ObservedDamageEvent switchedTargetEvent = makeEvent(33001, 100, 10, 5);
    switchedTargetEvent.targetGuid = 32002;
    targetChangedRates.push_back(switchedTargetEvent);
    assert(!AssessObservedDamageRate(
        snapshot, targetGuid, targetChangedRates, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::SourceClosureRejected);
    assert(assessment.sourceClosureReason ==
        ObservedDamageSourceClosureReason::TargetChangedDuringWindow);

    // An unrelated attacker damaging a different member does not contaminate
    // this target's forecast or the current hostile set.
    std::vector<ObservedDamageEvent> unrelatedTargetDamage = events;
    ObservedDamageEvent unrelatedTargetHit = makeEvent(33999, 100, 10, 5);
    unrelatedTargetHit.targetGuid = otherTarget.guid;
    unrelatedTargetDamage.push_back(unrelatedTargetHit);
    assert(AssessObservedDamageRate(
        snapshot, targetGuid, unrelatedTargetDamage, nowMs, config, assessment));
    assert(assessment.totalPressurePerSecond == 36);

    // Both age bands can satisfy sample-count/span checks while the newest
    // sample is still too old to represent a current pressure regime.
    std::vector<ObservedDamageEvent> staleRecent = events;
    staleRecent[4].occurredAtMs = nowMs - 4000;
    staleRecent[6].occurredAtMs = nowMs - 3000;
    staleRecent[5].occurredAtMs = nowMs - 4000;
    staleRecent[7].occurredAtMs = nowMs - 3000;
    assert(!AssessObservedDamageRate(snapshot, targetGuid, staleRecent, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::StaleRecentWindow);

    ObservedDamageRateConfig invalidFreshness = config;
    invalidFreshness.maximumNewestSampleAgeMs =
        config.GetWindowMs() / 2u + 1u;
    assert(!AssessObservedDamageRate(snapshot, targetGuid, events, nowMs, invalidFreshness, assessment));
    assert(assessment.reason == ObservedDamageRateReason::InvalidConfig);

    std::vector<ObservedDamageEvent> missingRecent = events;
    missingRecent.erase(missingRecent.begin() + 6);
    assert(!AssessObservedDamageRate(snapshot, targetGuid, missingRecent, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::InsufficientWindowSamples);

    std::vector<ObservedDamageEvent> narrowSpan = events;
    narrowSpan[2].occurredAtMs = nowMs - 7400;
    assert(!AssessObservedDamageRate(snapshot, targetGuid, narrowSpan, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::InsufficientWindowSpan);

    std::vector<ObservedDamageEvent> dotMixed = events;
    dotMixed[0].damageType = 2;
    assert(!AssessObservedDamageRate(snapshot, targetGuid, dotMixed, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::UnsupportedDamageMechanic);

    std::vector<ObservedDamageEvent> spellMixed = events;
    spellMixed[0].damageType = 1;
    spellMixed[0].spellId = 25307;
    spellMixed[0].spellAbsorbedAmount = 44;
    spellMixed[0].spellResistedAmount = 12;
    spellMixed[0].spellMitigationDetailsKnown = true;
    assert(!AssessObservedDamageRate(snapshot, targetGuid, spellMixed, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::UnsupportedDamageMechanic);

    std::vector<ObservedDamageEvent> missingMitigation = events;
    missingMitigation[0].mitigationDetailsKnown = false;
    assert(!AssessObservedDamageRate(snapshot, targetGuid, missingMitigation, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::MissingMitigationDetails);

    std::vector<ObservedDamageEvent> spellIdMismatch = events;
    spellIdMismatch[0].spellId = 999;
    assert(!AssessObservedDamageRate(snapshot, targetGuid, spellIdMismatch, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::UnsupportedDamageMechanic);

    std::vector<ObservedDamageEvent> foreign = events;
    foreign.push_back(makeEvent(33999, 250, 10, 5));
    assert(!AssessObservedDamageRate(snapshot, targetGuid, foreign, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::SourceClosureRejected);
    assert(assessment.sourceClosureReason == ObservedDamageSourceClosureReason::ForeignObservedSource);

    ObservedDamageRateConfig shortWindow = config;
    shortWindow.sourceClosure.observationWindowMs = 3000;
    assert(!AssessObservedDamageRate(snapshot, targetGuid, events, nowMs, shortWindow, assessment));
    assert(assessment.reason == ObservedDamageRateReason::InvalidConfig);

    PartySnapshot stale = snapshot;
    stale.capturedAtMs = nowMs - 1000;
    assert(!AssessObservedDamageRate(stale, targetGuid, events, nowMs, config, assessment));
    assert(assessment.reason == ObservedDamageRateReason::SourceClosureRejected);
    assert(assessment.sourceClosureReason == ObservedDamageSourceClosureReason::StaleSnapshot);
}

PeriodicDamageAuraSnapshot MakePeriodicDamageAuraSnapshot(
    std::uint32_t capturedAtMs, std::uint32_t remainingDurationMs,
    std::uint32_t completedTicks, std::uint32_t nextTickMs = 3000u)
{
    PeriodicDamageAuraSnapshot aura;
    aura.spellId = 10894;
    aura.casterGuid = 7001;
    aura.targetGuid = 9001;
    aura.groupId = 812;
    aura.mapId = 33;
    aura.instanceId = 101;
    aura.applyTimeSeconds = 12345;
    aura.capturedAtMs = capturedAtMs;
    aura.remainingDurationMs = remainingDurationMs;
    aura.maxDurationMs = 18000;
    aura.periodMs = 3000;
    aura.nextTickMs = nextTickMs;
    aura.completedTicks = completedTicks;
    aura.maxTicks = 6;
    aura.present = true;
    aura.casterResolved = true;
    aura.targetAlive = true;
    aura.periodicDamage = true;
    return aura;
}

ObservedDamageEvent MakePeriodicDamageEvent(
    std::uint32_t occurredAtMs, std::uint32_t healthBefore,
    std::uint32_t healthAfter, std::uint32_t absorbed = 0)
{
    ObservedDamageEvent event;
    event.targetGuid = 9001;
    event.attackerGuid = 7001;
    event.damageAmount = healthBefore - healthAfter;
    event.healthBefore = healthBefore;
    event.healthAfter = healthAfter;
    event.spellId = 10894;
    event.occurredAtMs = occurredAtMs;
    event.damageType = PeriodicDamageEffectType;
    event.periodicAbsorbedAmount = absorbed;
    event.periodicResistedAmount = 0;
    event.periodicMitigationDetailsKnown = true;
    event.groupId = 812;
    event.mapId = 33;
    event.instanceId = 101;
    return event;
}

void TestPeriodicDamageObservationRequiresNaturalStableAuraTicks()
{
    PeriodicDamageAuraSnapshot before =
        MakePeriodicDamageAuraSnapshot(1000, 17000, 0, 1000);
    PeriodicDamageAuraSnapshot after =
        MakePeriodicDamageAuraSnapshot(6000, 12000, 2, 3000);
    std::vector<PeriodicDamageAuraSnapshot> current = {after};
    std::vector<ObservedDamageEvent> events = {
        MakePeriodicDamageEvent(2000, 1000, 900, 24),
        MakePeriodicDamageEvent(5000, 900, 800, 0)
    };

    PeriodicDamageObservationAssessment assessment;
    assert(AssessPeriodicDamageObservation(
        before, after, current, events, true, assessment));
    assert(assessment.complete);
    assert(assessment.reason == PeriodicDamageObservationReason::None);
    assert(assessment.tickCount == 2);
    assert(assessment.totalHealthLoss == 200);
    assert(assessment.totalAbsorbed == 24);

    assert(!AssessPeriodicDamageObservation(
        before, after, current, events, false, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::IncompleteHistory);

    PeriodicDamageAuraSnapshot missingCaster = before;
    missingCaster.casterGuid = 0;
    missingCaster.casterResolved = false;
    assert(!AssessPeriodicDamageObservation(
        missingCaster, after, current, events, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::MissingCaster);

    PeriodicDamageAuraSnapshot scripted = before;
    scripted.scripted = true;
    assert(!AssessPeriodicDamageObservation(
        scripted, after, current, events, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::UnsupportedAura);

    PeriodicDamageAuraSnapshot area = before;
    area.areaAura = true;
    assert(!AssessPeriodicDamageObservation(
        area, after, current, events, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::UnsupportedAura);

    PeriodicDamageAuraSnapshot wrongType = before;
    wrongType.periodicDamage = false;
    assert(!AssessPeriodicDamageObservation(
        wrongType, after, current, events, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::UnsupportedAura);

    PeriodicDamageAuraSnapshot noDuration = before;
    noDuration.remainingDurationMs = 0;
    assert(!AssessPeriodicDamageObservation(
        noDuration, after, current, events, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::InvalidDuration);

    PeriodicDamageAuraSnapshot noPeriod = before;
    noPeriod.periodMs = 0;
    assert(!AssessPeriodicDamageObservation(
        noPeriod, after, current, events, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::InvalidCadence);

    std::vector<PeriodicDamageAuraSnapshot> overlapping = {after, after};
    overlapping[1].casterGuid = 8002;
    assert(!AssessPeriodicDamageObservation(
        before, after, overlapping, events, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::OverlappingApplication);

    PeriodicDamageAuraSnapshot refreshed = after;
    refreshed.applyTimeSeconds += 1;
    std::vector<PeriodicDamageAuraSnapshot> refreshedCurrent = {refreshed};
    assert(!AssessPeriodicDamageObservation(
        before, refreshed, refreshedCurrent, events, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::RefreshedDuringWindow);

    PeriodicDamageAuraSnapshot durationReset = after;
    durationReset.remainingDurationMs = before.remainingDurationMs;
    std::vector<PeriodicDamageAuraSnapshot> durationResetCurrent = {durationReset};
    assert(!AssessPeriodicDamageObservation(
        before, durationReset, durationResetCurrent, events, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::RefreshedDuringWindow);

    PeriodicDamageAuraSnapshot tickResetBefore = before;
    tickResetBefore.completedTicks = 1;
    PeriodicDamageAuraSnapshot tickReset = after;
    tickReset.completedTicks = 0;
    std::vector<PeriodicDamageAuraSnapshot> tickResetCurrent = {tickReset};
    assert(!AssessPeriodicDamageObservation(
        tickResetBefore, tickReset, tickResetCurrent, events, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::RefreshedDuringWindow);

    std::vector<ObservedDamageEvent> duplicateTimestamp = events;
    duplicateTimestamp[1].occurredAtMs = duplicateTimestamp[0].occurredAtMs;
    assert(!AssessPeriodicDamageObservation(
        before, after, current, duplicateTimestamp, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::DuplicateTimestamp);

    std::vector<ObservedDamageEvent> cadenceMismatch = events;
    cadenceMismatch[1].occurredAtMs = 3000;
    assert(!AssessPeriodicDamageObservation(
        before, after, current, cadenceMismatch, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::CadenceMismatch);

    std::vector<ObservedDamageEvent> sourceChanged = events;
    sourceChanged[1].attackerGuid = 8002;
    assert(!AssessPeriodicDamageObservation(
        before, after, current, sourceChanged, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::EventIdentityMismatch);

    std::vector<ObservedDamageEvent> wrongShard = events;
    wrongShard[1].instanceId = 102;
    assert(!AssessPeriodicDamageObservation(
        before, after, current, wrongShard, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::EventIdentityMismatch);

    std::vector<ObservedDamageEvent> missingMitigation = events;
    missingMitigation[0].periodicMitigationDetailsKnown = false;
    assert(!AssessPeriodicDamageObservation(
        before, after, current, missingMitigation, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::MissingMitigationDetails);

    std::vector<ObservedDamageEvent> missingTick = events;
    missingTick.pop_back();
    assert(!AssessPeriodicDamageObservation(
        before, after, current, missingTick, true, assessment));
    assert(assessment.reason == PeriodicDamageObservationReason::EventCountMismatch);
}

void TestPriestHealingTargetSelectionIsDeterministicAndSnapshotBounded()
{
    PartySnapshot snapshot;
    snapshot.groupId = 901;
    snapshot.mapId = 1;
    snapshot.instanceId = 9;
    snapshot.epoch = 84;

    PartyMemberSnapshot healer, mainTank, ranged, melee, foreignMap, foreignInstance;
    ConfigureMember(healer, 11, PartyRole::Healer, 90, 100);
    healer.classId = 5;
    healer.isPlayerBot = true;
    healer.power = 60;
    healer.mapId = snapshot.mapId;
    healer.instanceId = snapshot.instanceId;
    healer.directHealSpells = {{2050, 100, 20}, {2052, 600, 55}};

    ConfigureMember(mainTank, 22, PartyRole::Tank, 20, 100, true);
    mainTank.mapId = snapshot.mapId;
    mainTank.instanceId = snapshot.instanceId;

    // Same 20% current health as the Main Tank; the exact-ratio tie goes to tank.
    ConfigureMember(ranged, 33, PartyRole::RangedDamage, 100, 500);
    ranged.mapId = snapshot.mapId;
    ranged.instanceId = snapshot.instanceId;

    ConfigureMember(melee, 44, PartyRole::MainTank, 21, 100);
    melee.mapId = snapshot.mapId;
    melee.instanceId = snapshot.instanceId;

    ConfigureMember(foreignMap, 55, PartyRole::RangedDamage, 1, 100);
    foreignMap.mapId = snapshot.mapId + 1;
    foreignMap.instanceId = snapshot.instanceId;

    ConfigureMember(foreignInstance, 66, PartyRole::RangedDamage, 1, 100);
    foreignInstance.mapId = snapshot.mapId;
    foreignInstance.instanceId = snapshot.instanceId + 1;

    PartyMemberSnapshot offline, dead, full, contradictory;
    ConfigureMember(offline, 77, PartyRole::RangedDamage, 1, 100);
    offline.mapId = snapshot.mapId; offline.instanceId = snapshot.instanceId;
    offline.online = false;
    ConfigureMember(dead, 88, PartyRole::RangedDamage, 1, 100);
    dead.mapId = snapshot.mapId; dead.instanceId = snapshot.instanceId;
    dead.alive = false;
    ConfigureMember(full, 99, PartyRole::RangedDamage, 100, 100);
    full.mapId = snapshot.mapId; full.instanceId = snapshot.instanceId;
    ConfigureMember(contradictory, 100, PartyRole::RangedDamage, 0, 100);
    contradictory.mapId = snapshot.mapId; contradictory.instanceId = snapshot.instanceId;

    snapshot.members = {healer, mainTank, ranged, melee, foreignMap,
                        foreignInstance, offline, dead, full, contradictory};

    PriestHealingTargetSelection target;
    assert(SelectPriestHealingTarget(snapshot, healer.guid, target));
    assert(target.targetGuid == mainTank.guid);
    assert(target.missingHealth == 80);
    assert(target.deficitBasisPoints == 8000);

    // A lower health fraction beats Main Tank preference.
    snapshot.members[1].health = 35;
    assert(SelectPriestHealingTarget(snapshot, healer.guid, target));
    assert(target.targetGuid == ranged.guid);
    assert(target.missingHealth == 400);

    // Equal percentages among non-tanks prefer the larger absolute deficit.
    snapshot.members[1].health = 50;
    snapshot.members[1].isMainTank = false;
    snapshot.members[2].health = 20;
    snapshot.members[2].maxHealth = 100;
    snapshot.members[2].roleId = static_cast<std::uint8_t>(PartyRole::RangedDamage);
    snapshot.members[2].isMainTank = false;
    snapshot.members[3].health = 200;
    snapshot.members[3].maxHealth = 1000;
    snapshot.members[3].roleId = static_cast<std::uint8_t>(PartyRole::RangedDamage);
    snapshot.members[3].isMainTank = false;
    assert(SelectPriestHealingTarget(snapshot, healer.guid, target));
    assert(target.targetGuid == melee.guid); // Same ratio, 800 missing beats 80.

    // A final exact tie falls back to stable, lower GUID.
    snapshot.members[2].health = 100;
    snapshot.members[2].maxHealth = 500;
    snapshot.members[3].health = 100;
    snapshot.members[3].maxHealth = 500;
    assert(SelectPriestHealingTarget(snapshot, healer.guid, target));
    assert(target.targetGuid == ranged.guid);

    // Roster order does not change the choice.
    std::reverse(snapshot.members.begin(), snapshot.members.end());
    assert(SelectPriestHealingTarget(snapshot, healer.guid, target));
    assert(target.targetGuid == ranged.guid);

    PriestHealingDecisionSelection decision;
    // The selected target has 400 missing health; rank 2052 covers it and
    // remains affordable, while rank 2050 under-heals.
    assert(SelectPriestHealingDecision(snapshot, healer.guid, decision));
    assert(decision.IsValid());
    assert(decision.target.targetGuid == ranged.guid);
    assert(decision.target.missingHealth == 400);
    assert(decision.spell.spellId == 2052);
    assert(decision.spell.manaCost == 55);

    // Without an affordable direct-heal rank, do not return a target-only plan.
    auto healerIt = std::find_if(
        snapshot.members.begin(), snapshot.members.end(),
        [&healer](PartyMemberSnapshot const& member)
        {
            return member.guid == healer.guid;
        });
    assert(healerIt != snapshot.members.end());
    healerIt->power = 10;
    assert(!SelectPriestHealingDecision(snapshot, healer.guid, decision));
    assert(!decision.IsValid());

    // Duplicate member GUIDs make identity ambiguous and fail closed.
    healerIt->power = 60;
    snapshot.members.push_back(snapshot.members[1]);
    assert(!SelectPriestHealingTarget(snapshot, healer.guid, target));
    assert(!target.IsValid());

    snapshot.members.pop_back();
    assert(!SelectPriestHealingTarget(snapshot, 0, target));
    assert(!target.IsValid());

    // A stale/non-healer actor must never generate a Priest heal decision.
    healerIt = std::find_if(
        snapshot.members.begin(), snapshot.members.end(),
        [&healer](PartyMemberSnapshot const& member)
        {
            return member.guid == healer.guid;
        });
    assert(healerIt != snapshot.members.end());
    healerIt->classId = 8;
    assert(!SelectPriestHealingTarget(snapshot, healer.guid, target));
    healerIt->classId = 5;
    healerIt->roleId = static_cast<std::uint8_t>(PartyRole::Tank);
    assert(!SelectPriestHealingDecision(snapshot, healer.guid, decision));
}

void TestPriestHealingTargetSelectionAccountsForOtherBotHealReservations()
{
    PartySnapshot snapshot;
    snapshot.groupId = 902;
    snapshot.mapId = 1;
    snapshot.instanceId = 9;
    snapshot.epoch = 85;
    PartyMemberSnapshot healer, tank, ranged;
    ConfigureMember(healer, 11, PartyRole::Healer, 100, 100);
    healer.classId = 5;
    healer.isPlayerBot = true;
    healer.power = 100;
    healer.mapId = snapshot.mapId;
    healer.instanceId = snapshot.instanceId;
    healer.directHealSpells = {{2050, 100, 20}, {2052, 600, 55}};
    ConfigureMember(tank, 22, PartyRole::Tank, 100, 1000, true);
    tank.mapId = snapshot.mapId;
    tank.instanceId = snapshot.instanceId;
    ConfigureMember(ranged, 33, PartyRole::RangedDamage, 100, 500);
    ranged.mapId = snapshot.mapId;
    ranged.instanceId = snapshot.instanceId;
    snapshot.members = {healer, tank, ranged};

    PartyCoordinator coordinator;
    Reservation tankCovered;
    tankCovered.type = ReservationType::Heal;
    tankCovered.targetGuid = tank.guid;
    tankCovered.ownerGuid = 77;
    tankCovered.expiresAtMs = 5000;
    tankCovered.amount = 900;
    tankCovered.spellId = 2050;
    tankCovered.actionId = coordinator.NextActionId();
    assert(coordinator.TryReserve(tankCovered, 1000));

    PriestHealingTargetSelection selection;
    assert(SelectPriestHealingTarget(snapshot, healer.guid, selection));
    assert(selection.targetGuid == tank.guid && selection.missingHealth == 900);
    assert(SelectPriestHealingTarget(
        snapshot, healer.guid, coordinator, 1100, selection));
    assert(selection.targetGuid == ranged.guid && selection.missingHealth == 400);

    PriestHealingDecisionSelection decision;
    assert(SelectPriestHealingDecision(
        snapshot, healer.guid, coordinator, 1100, decision));
    assert(decision.IsValid() && decision.target.targetGuid == ranged.guid);
    assert(decision.target.missingHealth == 400 && decision.spell.spellId == 2052);

    Reservation rangedCovered = tankCovered;
    rangedCovered.targetGuid = ranged.guid;
    rangedCovered.amount = 400;
    rangedCovered.actionId = coordinator.NextActionId();
    assert(coordinator.TryReserve(rangedCovered, 1100));
    assert(!SelectPriestHealingTarget(
        snapshot, healer.guid, coordinator, 1200, selection));
    assert(!selection.IsValid());

    assert(coordinator.ReleaseReservation(
        ReservationType::Heal, ranged.guid, tankCovered.ownerGuid));
    rangedCovered.ownerGuid = healer.guid;
    rangedCovered.amount = 100;
    rangedCovered.actionId = coordinator.NextActionId();
    assert(coordinator.TryReserve(rangedCovered, 1200));
    assert(SelectPriestHealingTarget(
        snapshot, healer.guid, coordinator, 1300, selection));
    assert(selection.targetGuid == ranged.guid && selection.missingHealth == 400);
}

void TestPriestHealingTargetSelectionAccountsForIncomingHealsHotsAndAbsorbs()
{
    PartySnapshot snapshot;
    snapshot.groupId = 903;
    snapshot.mapId = 1;
    snapshot.instanceId = 9;
    snapshot.epoch = 86;

    PartyMemberSnapshot healer, tank, ranged, humanCaster, engineCaster;
    ConfigureMember(healer, 11, PartyRole::Healer, 100, 100);
    healer.classId = 5;
    healer.isPlayerBot = true;
    healer.mapId = snapshot.mapId;
    healer.instanceId = snapshot.instanceId;

    ConfigureMember(tank, 22, PartyRole::Tank, 400, 1000, true);
    tank.mapId = snapshot.mapId;
    tank.instanceId = snapshot.instanceId;
    tank.periodicHealRemainingAmount = 180;
    tank.allSchoolAbsorbRemainingAmount = 120;

    ConfigureMember(ranged, 33, PartyRole::RangedDamage, 400, 500);
    ranged.mapId = snapshot.mapId;
    ranged.instanceId = snapshot.instanceId;

    // A human healer's non-Engine direct cast is visible through the caster's
    // target GUID and Core-derived amount. Engine casts are intentionally not
    // counted here because their shared reservation is authoritative.
    ConfigureMember(humanCaster, 44, PartyRole::Unknown, 100, 100);
    humanCaster.mapId = snapshot.mapId;
    humanCaster.instanceId = snapshot.instanceId;
    humanCaster.currentSpellTargetGuid = tank.guid;
    humanCaster.currentSpellHealingAmount = 200;

    ConfigureMember(engineCaster, 55, PartyRole::Healer, 100, 100);
    engineCaster.isPlayerBot = true;
    engineCaster.mapId = snapshot.mapId;
    engineCaster.instanceId = snapshot.instanceId;
    engineCaster.currentSpellTargetGuid = tank.guid;
    engineCaster.currentSpellHealingAmount = 900;
    engineCaster.currentSpellEngineAction = true;

    snapshot.members = {healer, tank, ranged, humanCaster, engineCaster};

    PartyCoordinator coordinator;
    Reservation engineReservation;
    engineReservation.type = ReservationType::Heal;
    engineReservation.targetGuid = tank.guid;
    engineReservation.ownerGuid = engineCaster.guid;
    engineReservation.expiresAtMs = 5000;
    engineReservation.amount = 100;
    engineReservation.spellId = 2050;
    engineReservation.actionId = coordinator.NextActionId();
    assert(coordinator.TryReserve(engineReservation, 1000));

    PriestHealingTargetSelection selection;
    // 200 pending cast + 180 remaining HoT + 120 all-school absorb +
    // 100 Engine reservation exactly cover the Tank's 600 health deficit.
    // The Engine cast's deliberately huge amount is not double counted.
    assert(SelectPriestHealingTarget(
        snapshot, healer.guid, coordinator, 1100, selection));
    assert(selection.targetGuid == ranged.guid);
    assert(selection.missingHealth == 100);

    // A Bot cast without its matching reservation is not credited twice:
    // the cast amount is ignored while currentSpellEngineAction is true.
    snapshot.members[1].periodicHealRemainingAmount = 0;
    snapshot.members[1].allSchoolAbsorbRemainingAmount = 0;
    snapshot.members[3].currentSpellHealingAmount = 0;
    assert(SelectPriestHealingTarget(
        snapshot, healer.guid, selection));
    assert(selection.targetGuid == tank.guid);
    assert(selection.missingHealth == 600);

    // Non-Engine concurrent casts are additive, but the aggregate is capped
    // at the target's current missing health and cannot wrap uint32 arithmetic.
    snapshot.members[3].currentSpellEngineAction = false;
    snapshot.members[3].currentSpellHealingAmount =
        std::numeric_limits<std::uint32_t>::max();
    snapshot.members[1].periodicHealRemainingAmount =
        std::numeric_limits<std::uint32_t>::max();
    snapshot.members[1].allSchoolAbsorbRemainingAmount =
        std::numeric_limits<std::uint32_t>::max();
    assert(SelectPriestHealingTarget(
        snapshot, healer.guid, selection));
    assert(selection.targetGuid == ranged.guid);
    assert(selection.missingHealth == 100);
}

void TestCoreRandomDitherBoundsMatchVanillaCore()
{
    std::uint32_t minimum = 99;
    std::uint32_t maximum = 99;
    assert(GetCoreRandomDitherBounds(9.25f, minimum, maximum));
    assert(minimum == 9 && maximum == 10);
    assert(GetCoreRandomDitherBounds(9.0f, minimum, maximum));
    assert(minimum == 9 && maximum == 9);
    assert(GetCoreRandomDitherBounds(0.25f, minimum, maximum));
    assert(minimum == 0 && maximum == 1);
    assert(!GetCoreRandomDitherBounds(0.0f, minimum, maximum));
    assert(minimum == 0 && maximum == 0);
    assert(!GetCoreRandomDitherBounds(-0.25f, minimum, maximum));
    assert(!GetCoreRandomDitherBounds(
        std::numeric_limits<float>::infinity(), minimum, maximum));
    assert(!GetCoreRandomDitherBounds(
        static_cast<float>(std::numeric_limits<std::int32_t>::max()),
        minimum, maximum));
}

void TestSchoolAwareAbsorbProjection()
{
    SchoolAbsorbForecastSnapshot fireShield;
    fireShield.spellId = 17;
    fireShield.schoolMask = 1u << 2; // Core SPELL_SCHOOL_MASK_FIRE
    fireShield.remainingAmount = 20;
    fireShield.remainingDurationMs = 1000;
    std::vector<SchoolAbsorbForecastSnapshot> shields(1, fireShield);

    HealingTimelineProjection projection;
    std::vector<HealingTimelineEvent> frostHit;
    assert(AppendDamageTimelineEvent(11, 133, 100, 15, frostHit, 1u << 4));
    assert(ProjectHealingTimeline(100, 100, frostHit, shields, false, projection));
    assert(projection.finalHealth == 85);
    assert(projection.appliedDamage == 15 && projection.absorbedDamage == 0);

    std::vector<HealingTimelineEvent> fireHit;
    assert(AppendDamageTimelineEvent(11, 133, 100, 15, fireHit, 1u << 2));
    assert(ProjectHealingTimeline(100, 100, fireHit, shields, false, projection));
    assert(projection.finalHealth == 100);
    assert(projection.appliedDamage == 0 && projection.absorbedDamage == 15);

    std::vector<HealingTimelineEvent> repeatedFire;
    assert(AppendDamageTimelineEvent(11, 133, 100, 15, repeatedFire, 1u << 2));
    assert(AppendDamageTimelineEvent(12, 133, 200, 15, repeatedFire, 1u << 2));
    assert(ProjectHealingTimeline(100, 100, repeatedFire, shields, false, projection));
    assert(projection.finalHealth == 90);
    assert(projection.absorbedDamage == 20 && projection.appliedDamage == 10);

    // School masks are bitsets: a Fire|Frost hit matches a Fire shield.
    std::vector<HealingTimelineEvent> combinedSchool;
    assert(AppendDamageTimelineEvent(
        11, 133, 100, 12, combinedSchool, (1u << 2) | (1u << 4)));
    assert(ProjectHealingTimeline(
        100, 100, combinedSchool, shields, false, projection));
    assert(projection.finalHealth == 100 && projection.absorbedDamage == 12);

    // A shield is unavailable at its exact expiration timestamp.
    std::vector<HealingTimelineEvent> expiredHit;
    assert(AppendDamageTimelineEvent(11, 133, 1000, 12, expiredHit, 1u << 2));
    assert(ProjectHealingTimeline(100, 100, expiredHit, shields, false, projection));
    assert(projection.finalHealth == 88 && projection.absorbedDamage == 0);

    // Unknown school cannot consume an active, school-specific shield safely.
    std::vector<HealingTimelineEvent> unknownHit;
    assert(AppendDamageTimelineEvent(11, 133, 100, 12, unknownHit));
    assert(!ProjectHealingTimeline(100, 100, unknownHit, shields, false, projection));
    assert(!projection.valid);

    // At one timestamp Core hit order is unknown. Different match sets veto.
    std::vector<HealingTimelineEvent> mixedSchoolHits;
    assert(AppendDamageTimelineEvent(11, 133, 100, 5, mixedSchoolHits, 1u << 2));
    assert(AppendDamageTimelineEvent(12, 133, 100, 5, mixedSchoolHits, 1u << 4));
    assert(!ProjectHealingTimeline(
        100, 100, mixedSchoolHits, shields, false, projection));
    assert(!projection.valid);

    // Same-time hits with identical school applicability may be aggregated.
    std::vector<HealingTimelineEvent> sameSchoolHits;
    assert(AppendDamageTimelineEvent(11, 133, 100, 15, sameSchoolHits, 1u << 2));
    assert(AppendDamageTimelineEvent(12, 133, 100, 15, sameSchoolHits, 1u << 2));
    assert(ProjectHealingTimeline(
        100, 100, sameSchoolHits, shields, false, projection));
    assert(projection.finalHealth == 90);
    assert(projection.absorbedDamage == 20 && projection.appliedDamage == 10);

    // A truncated snapshot never credits a partial shield set.
    assert(ProjectHealingTimeline(
        100, 100, fireHit, shields, true, projection));
    assert(projection.schoolAbsorbForecastIncomplete);
    assert(projection.absorbedDamage == 0 && projection.finalHealth == 85);

    SchoolAbsorbForecastSnapshot invalidShield = fireShield;
    invalidShield.schoolMask = 0x80;
    std::vector<SchoolAbsorbForecastSnapshot> malformed(1, invalidShield);
    assert(!ProjectHealingTimeline(
        100, 100, fireHit, malformed, false, projection));
}

void TestHealingTimelineProjectionOrdersHoTsAndCapsOverheal()
{
    PeriodicHealForecastSnapshot renew;
    renew.casterGuid = 11;
    renew.spellId = 139;
    renew.firstTickMs = 50;
    renew.periodMs = 100;
    renew.remainingTicks = 3;
    renew.healingPerTick = 15;

    std::vector<HealingTimelineEvent> events;
    assert(AppendPeriodicHealForecastEvents(renew, events));
    assert(events.size() == 3);
    assert(events[0].arrivalMs == 50);
    assert(events[1].arrivalMs == 150);
    assert(events[2].arrivalMs == 250);
    PartyMemberSnapshot directCaster;
    directCaster.guid = 22;
    directCaster.currentSpellId = 2052;
    directCaster.currentSpellState = 1; // Core snapshot says preparing/casting.
    directCaster.currentSpellTargetGuid = 99;
    directCaster.currentSpellHealingAmount = 20;
    directCaster.currentSpellRemainingCastMs = 100;
    assert(AppendInFlightDirectHealForecastEvent(directCaster, 99, events));
    assert(events.back().arrivalMs == 100);
    assert(events.back().sourceGuid == directCaster.guid);

    PeriodicHealForecastSnapshot fractionalRenew;
    fractionalRenew.casterGuid = 12;
    fractionalRenew.spellId = 139;
    fractionalRenew.firstTickMs = 25;
    fractionalRenew.periodMs = 100;
    fractionalRenew.remainingTicks = 3;
    fractionalRenew.healingPerTick = 9;
    fractionalRenew.healingPerTickUpperBound = 10;
    std::vector<HealingTimelineEvent> boundedHotEvents;
    assert(AppendPeriodicHealForecastEvents(fractionalRenew, boundedHotEvents));
    assert(boundedHotEvents.size() == 3);
    assert(boundedHotEvents[0].amount == 9 &&
           boundedHotEvents[0].maximumAmount == 10);
    assert(boundedHotEvents[1].maximumAmount == 10);
    assert(boundedHotEvents[2].maximumAmount == 10);

    HealingTimelineProjection projection;
    assert(ProjectHealingTimeline(50, 100, boundedHotEvents, projection));
    assert(projection.finalHealth == 77 && projection.maximumFinalHealth == 80);
    assert(projection.effectiveHealing == 27 &&
           projection.maximumEffectiveHealing == 30);
    assert(projection.overheal == 0 && projection.maximumOverheal == 0);

    PeriodicHealForecastSnapshot oneBoundedTick = fractionalRenew;
    oneBoundedTick.remainingTicks = 1;
    std::vector<HealingTimelineEvent> boundedOverheal;
    assert(AppendPeriodicHealForecastEvents(oneBoundedTick, boundedOverheal));
    assert(ProjectHealingTimeline(95, 100, boundedOverheal, projection));
    assert(projection.finalHealth == 100 && projection.maximumFinalHealth == 100);
    assert(projection.effectiveHealing == 5 &&
           projection.maximumEffectiveHealing == 5);
    assert(projection.overheal == 4 && projection.maximumOverheal == 5);

    PeriodicHealForecastSnapshot firstBoundedTick = fractionalRenew;
    firstBoundedTick.firstTickMs = 100;
    firstBoundedTick.remainingTicks = 1;
    PeriodicHealForecastSnapshot secondBoundedTick = fractionalRenew;
    secondBoundedTick.firstTickMs = 200;
    secondBoundedTick.remainingTicks = 1;
    std::vector<HealingTimelineEvent> boundedInterleaving;
    assert(AppendPeriodicHealForecastEvents(firstBoundedTick, boundedInterleaving));
    assert(AppendDamageTimelineEvent(55, 133, 150, 30, boundedInterleaving));
    assert(AppendPeriodicHealForecastEvents(secondBoundedTick, boundedInterleaving));
    assert(ProjectHealingTimeline(70, 100, boundedInterleaving, projection));
    assert(projection.finalHealth == 58 && projection.maximumFinalHealth == 60);
    assert(projection.effectiveHealing == 18 &&
           projection.maximumEffectiveHealing == 20);
    assert(projection.appliedDamage == 30 &&
           projection.maximumAppliedDamage == 30);

    assert(ProjectHealingTimeline(75, 100, events, projection));
    assert(projection.valid);
    assert(projection.eventCount == 4);
    assert(projection.finalHealth == 100);
    assert(projection.effectiveHealing == 25);
    assert(projection.overheal == 40);
    assert(!projection.concurrentAttributionUnknown);
    assert(projection.simultaneousArrivalGroups == 0);

    std::vector<HealingTimelineEvent> concurrent;
    assert(AppendDirectHealForecastEvent(33, 2050, 100, 30, concurrent));
    assert(AppendDirectHealForecastEvent(44, 2052, 100, 30, concurrent));
    assert(ProjectHealingTimeline(60, 100, concurrent, projection));
    assert(projection.finalHealth == 100);
    assert(projection.effectiveHealing == 40);
    assert(projection.overheal == 20);
    assert(projection.simultaneousArrivalGroups == 1);
    assert(projection.concurrentAttributionUnknown);

    // Explicit damage between heal arrivals changes the later heal's effective
    // amount. The projection must process distinct timestamps chronologically.
    std::vector<HealingTimelineEvent> interleaved;
    assert(AppendDirectHealForecastEvent(33, 2050, 100, 20, interleaved));
    assert(AppendDamageTimelineEvent(55, 0, 150, 30, interleaved));
    assert(AppendDirectHealForecastEvent(44, 2052, 200, 20, interleaved));
    assert(ProjectHealingTimeline(70, 100, interleaved, projection));
    assert(projection.finalHealth == 80);
    assert(projection.effectiveHealing == 40);
    assert(projection.overheal == 0);
    assert(projection.appliedDamage == 30);

    // Damage before the first heal creates a larger deficit, but the heal still
    // caps effective healing at the health missing when it arrives.
    std::vector<HealingTimelineEvent> damageBeforeHeal;
    assert(AppendDamageTimelineEvent(55, 133, 50, 40, damageBeforeHeal));
    assert(AppendDirectHealForecastEvent(44, 2052, 100, 50, damageBeforeHeal));
    assert(ProjectHealingTimeline(100, 100, damageBeforeHeal, projection));
    assert(projection.finalHealth == 100);
    assert(projection.appliedDamage == 40);
    assert(projection.effectiveHealing == 40);
    assert(projection.overheal == 10);

    // Heal and damage sharing a timestamp have no proven Core order; fail closed.
    std::vector<HealingTimelineEvent> ambiguousSameTime;
    assert(AppendDirectHealForecastEvent(33, 2050, 100, 15, ambiguousSameTime));
    assert(AppendDamageTimelineEvent(55, 133, 100, 15, ambiguousSameTime));
    assert(!ProjectHealingTimeline(50, 100, ambiguousSameTime, projection));
    assert(!projection.valid);

    // A normal heal must not be projected as a resurrection after lethal damage.
    std::vector<HealingTimelineEvent> lethalDamageThenHeal;
    assert(AppendDamageTimelineEvent(55, 0, 100, 20, lethalDamageThenHeal));
    assert(AppendDirectHealForecastEvent(44, 2052, 200, 20, lethalDamageThenHeal));
    assert(!ProjectHealingTimeline(20, 100, lethalDamageThenHeal, projection));
    assert(!projection.valid);

    std::size_t const eventCountBeforeInvalid = events.size();
    PeriodicHealForecastSnapshot invalid = renew;
    invalid.periodMs = 0;
    assert(!AppendPeriodicHealForecastEvents(invalid, events));
    invalid = fractionalRenew;
    invalid.healingPerTickUpperBound = 8;
    assert(!AppendPeriodicHealForecastEvents(invalid, events));
    invalid = fractionalRenew;
    invalid.healingPerTick = 0;
    invalid.healingPerTickUpperBound = 1;
    std::vector<HealingTimelineEvent> subOneEvents;
    assert(AppendPeriodicHealForecastEvents(invalid, subOneEvents));
    assert(subOneEvents.size() == 3);
    assert(subOneEvents[0].amount == 0 &&
           subOneEvents[0].maximumAmount == 1);
    assert(events.size() == eventCountBeforeInvalid);
    assert(!AppendDirectHealForecastEvent(0, 2052, 100, 20, events));
    directCaster.currentSpellEngineAction = true;
    std::size_t const beforeEngineCast = events.size();
    assert(!AppendInFlightDirectHealForecastEvent(directCaster, 99, events));
    assert(events.size() == beforeEngineCast);
    directCaster.currentSpellEngineAction = false;
    assert(!AppendInFlightDirectHealForecastEvent(directCaster, 100, events));
    directCaster.currentSpellRemainingCastMs = 0;
    std::vector<HealingTimelineEvent> instantDirectEvents;
    assert(AppendInFlightDirectHealForecastEvent(
        directCaster, 99, instantDirectEvents));
    assert(instantDirectEvents.size() == 1);
    assert(instantDirectEvents[0].arrivalMs == 0);
    assert(instantDirectEvents[0].amount == 20);
    assert(ProjectHealingTimeline(50, 100, instantDirectEvents, projection));
    assert(projection.finalHealth == 70 && projection.effectiveHealing == 20);

    // A timer of zero does not make an absent/invalid heal eligible.
    directCaster.currentSpellHealingAmount = 0;
    assert(!AppendInFlightDirectHealForecastEvent(
        directCaster, 99, instantDirectEvents));
    assert(instantDirectEvents.size() == 1);

    std::vector<HealingTimelineEvent> malformed(1);
    assert(!ProjectHealingTimeline(10, 100, malformed, projection));
    assert(!projection.valid);
    assert(!ProjectHealingTimeline(101, 100, concurrent, projection));
    assert(!projection.valid);
}

void TestHealingTriageShadowStrategy() {
    PartySnapshot snapshot; snapshot.epoch = 81;
    PartyMemberSnapshot healer, tank, damage;
    ConfigureMember(healer, 11, PartyRole::Healer, 100, 100);
    ConfigureMember(tank, 22, PartyRole::Tank, 40, 100, true);
    ConfigureMember(damage, 33, PartyRole::RangedDamage, 20, 100);
    snapshot.members = {healer, tank, damage};
    PartyCoordinator coordinator;
    DecisionContext context(snapshot, healer, coordinator, 1000);
    PartyBotEngine::PartyBotEngine engine;
    RegisterDefaultShadowStrategies(engine);

    DecisionReport report = engine.Evaluate(context);
    assert(report.candidates.size() == 2);
    assert(report.selectedIndices.empty());
    for (CandidateEvaluation const& candidate : report.candidates) {
        assert(candidate.candidate.actionName == "shadow_heal_triage");
        assert(candidate.status == CandidateStatus::RejectedThreatUnknown);
        assert(candidate.reason == "threat_impact_estimate_unknown");
    }
}
void TestTankPeelTargetShadowStrategy() {
    PartySnapshot snapshot; snapshot.epoch = 82;
    PartyMemberSnapshot tankBot, mainTank, healer;
    ConfigureMember(tankBot, 11, PartyRole::Tank, 100, 100);
    ConfigureMember(mainTank, 22, PartyRole::Unknown, 100, 100, true);
    ConfigureMember(healer, 33, PartyRole::Healer, 100, 100);
    snapshot.members = {tankBot, mainTank, healer};
    HostileSnapshot attackingHealer;
    attackingHealer.guid = 3001; attackingHealer.victimGuid = healer.guid; attackingHealer.alive = true;
    HostileSnapshot attackingMainTank;
    attackingMainTank.guid = 3002; attackingMainTank.victimGuid = mainTank.guid; attackingMainTank.alive = true;
    snapshot.hostiles = {attackingHealer, attackingMainTank};
    PartyCoordinator coordinator;
    DecisionContext context(snapshot, tankBot, coordinator, 1000);
    PartyBotEngine::PartyBotEngine engine;
    RegisterDefaultShadowStrategies(engine);

    DecisionReport report = engine.Evaluate(context);
    assert(report.candidates.size() == 1);
    assert(report.selectedIndices.empty());
    assert(report.candidates[0].candidate.strategyName == "tank_target");
    assert(report.candidates[0].candidate.targetGuid == attackingHealer.guid);
    assert(report.candidates[0].status == CandidateStatus::RejectedThreatUnknown);
}
void TestDpsAssistTargetShadowStrategy() {
    PartySnapshot snapshot; snapshot.epoch = 83;
    PartyMemberSnapshot dpsBot, mainTank, healer;
    ConfigureMember(dpsBot, 11, PartyRole::MeleeDamage, 100, 100);
    ConfigureMember(mainTank, 22, PartyRole::Tank, 100, 100, true);
    ConfigureMember(healer, 33, PartyRole::Healer, 100, 100);
    mainTank.victimGuid = 4002;
    snapshot.members = {dpsBot, mainTank, healer};
    HostileSnapshot attackingHealer;
    attackingHealer.guid = 4001; attackingHealer.victimGuid = healer.guid; attackingHealer.alive = true;
    HostileSnapshot mainTankTarget;
    mainTankTarget.guid = 4002; mainTankTarget.alive = true;
    snapshot.hostiles = {attackingHealer, mainTankTarget};
    PartyCoordinator coordinator;
    DecisionContext context(snapshot, dpsBot, coordinator, 1000);
    PartyBotEngine::PartyBotEngine engine;
    RegisterDefaultShadowStrategies(engine);

    DecisionReport report = engine.Evaluate(context);
    assert(report.candidates.size() == 2);
    assert(report.selectedIndices.empty());
    for (CandidateEvaluation const& candidate : report.candidates) {
        assert(candidate.candidate.strategyName == "dps_target");
        assert(candidate.status == CandidateStatus::RejectedThreatUnknown);
    }
}


ActionCandidate const* FindDpsAssistCandidate(
    std::vector<ActionCandidate> const& candidates, Guid targetGuid)
{
    for (ActionCandidate const& candidate : candidates)
        if (candidate.targetGuid == targetGuid)
            return &candidate;
    return nullptr;
}

void TestDpsAssistPolicyComposition()
{
    DpsAssistTrigger trigger;
    assert(trigger.GetName() == "dps_assist");

    // A DPS bot must follow the Main Tank's target even while its current
    // victim is a different hostile. Healer peel remains a lower-priority
    // alternative, and crowd-control-protected targets are never proposed.
    PartySnapshot snapshot;
    snapshot.epoch = 84;
    snapshot.hostilesComplete = true;
    PartyMemberSnapshot dpsBot, mainTank, healer;
    ConfigureMember(dpsBot, 11, PartyRole::RangedDamage, 100, 100);
    ConfigureMember(mainTank, 22, PartyRole::Tank, 100, 100, true);
    ConfigureMember(healer, 33, PartyRole::Healer, 100, 100);
    mainTank.victimGuid = 4002;
    dpsBot.victimGuid = 4003;
    dpsBot.selectionGuid = 4003;
    snapshot.members = {dpsBot, mainTank, healer};

    HostileSnapshot healerPeel;
    healerPeel.guid = 4001;
    healerPeel.victimGuid = healer.guid;
    healerPeel.alive = true;
    HostileSnapshot mainTankTarget;
    mainTankTarget.guid = 4002;
    mainTankTarget.alive = true;
    HostileSnapshot currentBotVictim;
    currentBotVictim.guid = 4003;
    currentBotVictim.victimGuid = dpsBot.guid;
    currentBotVictim.alive = true;
    HostileSnapshot crowdControlTarget;
    crowdControlTarget.guid = 4004;
    crowdControlTarget.alive = true;
    crowdControlTarget.crowdControlProtected = true;
    snapshot.hostiles = {
        healerPeel, mainTankTarget, currentBotVictim, crowdControlTarget
    };

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, dpsBot, coordinator, 1000);
    assert(trigger.IsActive(context));

    std::vector<ActionCandidate> candidates;
    trigger.CollectCandidates(context, candidates);
    assert(candidates.size() == 2);
    ActionCandidate const* mainTankCandidate =
        FindDpsAssistCandidate(candidates, mainTankTarget.guid);
    ActionCandidate const* healerCandidate =
        FindDpsAssistCandidate(candidates, healerPeel.guid);
    assert(mainTankCandidate && healerCandidate);
    assert(mainTankCandidate->actionName == "core_select_hostile_target");
    assert(healerCandidate->actionName == "core_select_hostile_target");
    assert(mainTankCandidate->channel == ActionChannel::Targeting);
    assert(mainTankCandidate->basePriority == 300.0f);
    assert(mainTankCandidate->mainTankAssistGuid == mainTank.guid);
    assert(healerCandidate->mainTankAssistGuid == 0);
    assert(healerCandidate->basePriority == 260.0f);
    assert(mainTankCandidate->basePriority > healerCandidate->basePriority);
    assert(!FindDpsAssistCandidate(candidates, currentBotVictim.guid));
    assert(!FindDpsAssistCandidate(candidates, crowdControlTarget.guid));

    // Once the Main Tank target is selected, the policy advances to the
    // existing auto-attack action. It still proposes the switch while the
    // bot's old victim differs from the Main Tank target.
    dpsBot.selectionGuid = mainTankTarget.guid;
    candidates.clear();
    trigger.CollectCandidates(context, candidates);
    mainTankCandidate = FindDpsAssistCandidate(candidates, mainTankTarget.guid);
    assert(mainTankCandidate);
    assert(mainTankCandidate->actionName == "core_attack_target");
    assert(mainTankCandidate->mainTankAssistGuid == mainTank.guid);

    // A non-Main-Tank tank assist still outranks an emergency healer peel.
    PartySnapshot roleSnapshot;
    roleSnapshot.epoch = 85;
    roleSnapshot.hostilesComplete = true;
    PartyMemberSnapshot roleBot, offTank, roleHealer;
    ConfigureMember(roleBot, 101, PartyRole::MeleeDamage, 100, 100);
    ConfigureMember(offTank, 102, PartyRole::Tank, 100, 100, false);
    ConfigureMember(roleHealer, 103, PartyRole::Healer, 100, 100);
    offTank.victimGuid = 5001;
    roleSnapshot.members = {roleBot, offTank, roleHealer};
    HostileSnapshot offTankTarget;
    offTankTarget.guid = 5001;
    offTankTarget.alive = true;
    HostileSnapshot roleHealerPeel;
    roleHealerPeel.guid = 5002;
    roleHealerPeel.victimGuid = roleHealer.guid;
    roleHealerPeel.alive = true;
    roleSnapshot.hostiles = {offTankTarget, roleHealerPeel};
    DecisionContext roleContext(roleSnapshot, roleBot, coordinator, 2000);
    candidates.clear();
    trigger.CollectCandidates(roleContext, candidates);
    ActionCandidate const* offTankCandidate =
        FindDpsAssistCandidate(candidates, offTankTarget.guid);
    ActionCandidate const* rolePeelCandidate =
        FindDpsAssistCandidate(candidates, roleHealerPeel.guid);
    assert(offTankCandidate && rolePeelCandidate);
    assert(offTankCandidate->basePriority == 280.0f);
    assert(offTankCandidate->mainTankAssistGuid == 0);
    assert(rolePeelCandidate->mainTankAssistGuid == 0);
    assert(rolePeelCandidate->basePriority == 260.0f);
    assert(offTankCandidate->basePriority > rolePeelCandidate->basePriority);

    // If the hostile's live victim is outside the party, use only accessible,
    // online party threat references to identify a peel target.
    PartySnapshot fallbackSnapshot;
    fallbackSnapshot.epoch = 86;
    fallbackSnapshot.hostilesComplete = true;
    PartyMemberSnapshot fallbackBot, fallbackHealer, fallbackTank;
    ConfigureMember(fallbackBot, 201, PartyRole::RangedDamage, 100, 100);
    ConfigureMember(fallbackHealer, 202, PartyRole::Healer, 100, 100);
    ConfigureMember(fallbackTank, 203, PartyRole::Tank, 100, 100);
    fallbackSnapshot.members = {fallbackBot, fallbackHealer, fallbackTank};
    HostileSnapshot fallbackHostile;
    fallbackHostile.guid = 6001;
    fallbackHostile.victimGuid = 9999;
    fallbackHostile.alive = true;
    ThreatEntrySnapshot inaccessibleTankThreat;
    inaccessibleTankThreat.unitGuid = fallbackTank.guid;
    inaccessibleTankThreat.threat = 900.0f;
    inaccessibleTankThreat.online = true;
    inaccessibleTankThreat.accessible = false;
    ThreatEntrySnapshot offlineTankThreat;
    offlineTankThreat.unitGuid = fallbackTank.guid;
    offlineTankThreat.threat = 800.0f;
    offlineTankThreat.online = false;
    offlineTankThreat.accessible = true;
    ThreatEntrySnapshot healerThreat;
    healerThreat.unitGuid = fallbackHealer.guid;
    healerThreat.threat = 5.0f;
    healerThreat.online = true;
    healerThreat.accessible = true;
    ThreatEntrySnapshot inaccessibleForeignThreat = inaccessibleTankThreat;
    inaccessibleForeignThreat.unitGuid = 2998;
    ThreatEntrySnapshot offlineForeignThreat = offlineTankThreat;
    offlineForeignThreat.unitGuid = 2999;
    ThreatEntrySnapshot nonFiniteForeignThreat;
    nonFiniteForeignThreat.unitGuid = 2997;
    nonFiniteForeignThreat.threat =
        std::numeric_limits<float>::quiet_NaN();
    nonFiniteForeignThreat.online = true;
    nonFiniteForeignThreat.accessible = true;
    fallbackHostile.threat = {
        inaccessibleForeignThreat, offlineForeignThreat,
        nonFiniteForeignThreat, healerThreat
    };
    fallbackSnapshot.hostiles = {fallbackHostile};
    DecisionContext fallbackContext(
        fallbackSnapshot, fallbackBot, coordinator, 3000);
    candidates.clear();
    trigger.CollectCandidates(fallbackContext, candidates);
    ActionCandidate const* fallbackCandidate =
        FindDpsAssistCandidate(candidates, fallbackHostile.guid);
    assert(fallbackCandidate);
    assert(fallbackCandidate->mainTankAssistGuid == 0);
    assert(fallbackCandidate->basePriority == 260.0f);

    // An inaccessible/offline party row must not be discarded in favour of
    // a lower-threat healer row: the unknown row may be the real threat leader.
    PartySnapshot inaccessiblePartyThreat = fallbackSnapshot;
    inaccessiblePartyThreat.hostiles[0].threat.push_back(inaccessibleTankThreat);
    DecisionContext inaccessibleThreatContext(
        inaccessiblePartyThreat, fallbackBot, coordinator, 3100);
    candidates.clear();
    trigger.CollectCandidates(inaccessibleThreatContext, candidates);
    assert(candidates.empty());

    // Duplicate party threat rows and tied highest threat are ambiguous; neither
    // may be resolved by threat-list iteration order.
    ThreatEntrySnapshot validTankThreat;
    validTankThreat.unitGuid = fallbackTank.guid;
    validTankThreat.threat = 10.0f;
    validTankThreat.online = true;
    validTankThreat.accessible = true;
    PartySnapshot duplicatePartyThreat = fallbackSnapshot;
    duplicatePartyThreat.hostiles[0].threat.push_back(validTankThreat);
    duplicatePartyThreat.hostiles[0].threat.push_back(validTankThreat);
    DecisionContext duplicateThreatContext(
        duplicatePartyThreat, fallbackBot, coordinator, 3200);
    candidates.clear();
    trigger.CollectCandidates(duplicateThreatContext, candidates);
    assert(candidates.empty());

    ThreatEntrySnapshot tiedTankThreat = validTankThreat;
    tiedTankThreat.threat = healerThreat.threat;
    PartySnapshot tiedPartyThreat = fallbackSnapshot;
    tiedPartyThreat.hostiles[0].threat.push_back(tiedTankThreat);
    DecisionContext tiedThreatContext(
        tiedPartyThreat, fallbackBot, coordinator, 3300);
    candidates.clear();
    trigger.CollectCandidates(tiedThreatContext, candidates);
    assert(candidates.empty());

    // Incomplete scans and ambiguous snapshot identity fail closed before
    // either target selection or attack candidates can be proposed.
    PartySnapshot incompleteSnapshot = snapshot;
    incompleteSnapshot.hostilesComplete = false;
    DecisionContext incompleteContext(
        incompleteSnapshot, dpsBot, coordinator, 3400);
    candidates.clear();
    trigger.CollectCandidates(incompleteContext, candidates);
    assert(candidates.empty());

    PartySnapshot duplicateMemberSnapshot = snapshot;
    duplicateMemberSnapshot.members.push_back(mainTank);
    DecisionContext duplicateMemberContext(
        duplicateMemberSnapshot, dpsBot, coordinator, 3500);
    candidates.clear();
    trigger.CollectCandidates(duplicateMemberContext, candidates);
    assert(candidates.empty());

    PartySnapshot duplicateHostileSnapshot = snapshot;
    duplicateHostileSnapshot.hostiles.push_back(mainTankTarget);
    DecisionContext duplicateHostileContext(
        duplicateHostileSnapshot, dpsBot, coordinator, 3600);
    candidates.clear();
    trigger.CollectCandidates(duplicateHostileContext, candidates);
    assert(candidates.empty());

    // Dead/offline assist members, unassigned hostiles, non-DPS bots and
    // unavailable DPS bots must not generate actionable candidates.
    PartySnapshot inactiveSnapshot;
    inactiveSnapshot.epoch = 87;
    inactiveSnapshot.hostilesComplete = true;
    PartyMemberSnapshot inactiveBot, deadMainTank;
    ConfigureMember(inactiveBot, 301, PartyRole::RangedDamage, 100, 100);
    ConfigureMember(deadMainTank, 302, PartyRole::MainTank, 100, 100, true);
    deadMainTank.alive = false;
    deadMainTank.victimGuid = 7001;
    inactiveSnapshot.members = {inactiveBot, deadMainTank};
    HostileSnapshot unassignedHostile;
    unassignedHostile.guid = 7001;
    unassignedHostile.alive = true;
    HostileSnapshot crowdControlOnly;
    crowdControlOnly.guid = 7002;
    crowdControlOnly.alive = true;
    crowdControlOnly.crowdControlProtected = true;
    inactiveSnapshot.hostiles = {unassignedHostile, crowdControlOnly};
    DecisionContext inactiveContext(
        inactiveSnapshot, inactiveBot, coordinator, 4000);
    candidates.clear();
    trigger.CollectCandidates(inactiveContext, candidates);
    assert(candidates.empty());

    inactiveBot.roleId = static_cast<std::uint8_t>(PartyRole::Healer);
    DecisionContext nonDpsContext(
        inactiveSnapshot, inactiveBot, coordinator, 4000);
    assert(!trigger.IsActive(nonDpsContext));
    inactiveBot.roleId = static_cast<std::uint8_t>(PartyRole::RangedDamage);
    inactiveBot.online = false;
    assert(!trigger.IsActive(nonDpsContext));
    inactiveBot.online = true;
    inactiveBot.alive = false;
    assert(!trigger.IsActive(nonDpsContext));
}


void TestProductionStrategyRegistryIncludesDpsAssist()
{
    PartySnapshot snapshot;
    snapshot.groupId = 900;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.epoch = 9001;
    snapshot.hostilesComplete = true;

    PartyMemberSnapshot dpsBot, mainTank, healer;
    ConfigureMember(dpsBot, 11, PartyRole::RangedDamage, 100, 100);
    ConfigureMember(mainTank, 22, PartyRole::MainTank, 100, 100, true);
    ConfigureMember(healer, 33, PartyRole::Healer, 100, 100);
    snapshot.groupLeaderGuid = dpsBot.guid;
    mainTank.victimGuid = 4002;
    healer.victimGuid = 4001;
    snapshot.members = {dpsBot, mainTank, healer};

    HostileSnapshot healerPeel;
    healerPeel.guid = 4001;
    healerPeel.victimGuid = healer.guid;
    healerPeel.alive = true;
    HostileSnapshot mainTankTarget;
    mainTankTarget.guid = 4002;
    mainTankTarget.alive = true;
    HostileSnapshot crowdControlTarget;
    crowdControlTarget.guid = 4003;
    crowdControlTarget.alive = true;
    crowdControlTarget.crowdControlProtected = true;
    snapshot.hostiles = {healerPeel, mainTankTarget, crowdControlTarget};

    PartyCoordinator coordinator;
    TestCoreAdapter runtime;
    PartyBotEngine::PartyBotEngine engine;
    assert(RegisterInitialNewEngineStrategies(engine));

    DecisionContext selectContext(snapshot, snapshot.members[0], coordinator, 1000);
    selectContext.coreActionRuntime = &runtime;
    DecisionReport selectReport = engine.Evaluate(selectContext);
    std::size_t mainTankSelectIndex = selectReport.candidates.size();
    std::size_t healerPeelIndex = selectReport.candidates.size();
    for (std::size_t i = 0; i < selectReport.candidates.size(); ++i)
    {
        CandidateEvaluation const& candidate = selectReport.candidates[i];
        if (candidate.candidate.targetGuid == mainTankTarget.guid &&
            candidate.candidate.actionName == "core_select_hostile_target")
            mainTankSelectIndex = i;
        if (candidate.candidate.targetGuid == healerPeel.guid &&
            candidate.candidate.actionName == "core_select_hostile_target")
            healerPeelIndex = i;
        assert(candidate.candidate.targetGuid != crowdControlTarget.guid);
    }
    assert(mainTankSelectIndex < selectReport.candidates.size());
    assert(healerPeelIndex < selectReport.candidates.size());
    assert(selectReport.candidates[mainTankSelectIndex].candidate.strategyName ==
           "new_engine_dps_assist");
    assert(selectReport.candidates[mainTankSelectIndex].status ==
           CandidateStatus::Selected);
    assert(selectReport.candidates[healerPeelIndex].status ==
           CandidateStatus::NotSelected);
    assert(selectReport.selectedIndices.size() == 1);
    assert(selectReport.selectedIndices[0] == mainTankSelectIndex);

    PartySnapshot attackSnapshot = snapshot;
    ++attackSnapshot.epoch;
    attackSnapshot.members[0].selectionGuid = mainTankTarget.guid;
    DecisionContext attackContext(
        attackSnapshot, attackSnapshot.members[0], coordinator, 2500);
    attackContext.coreActionRuntime = &runtime;
    DecisionReport attackReport = engine.Evaluate(attackContext);
    std::size_t mainTankAttackIndex = attackReport.candidates.size();
    for (std::size_t i = 0; i < attackReport.candidates.size(); ++i)
    {
        CandidateEvaluation const& candidate = attackReport.candidates[i];
        if (candidate.candidate.targetGuid == mainTankTarget.guid &&
            candidate.candidate.actionName == "core_attack_target")
            mainTankAttackIndex = i;
        assert(candidate.candidate.targetGuid != crowdControlTarget.guid);
    }
    assert(mainTankAttackIndex < attackReport.candidates.size());
    assert(attackReport.candidates[mainTankAttackIndex].candidate.strategyName ==
           "new_engine_dps_assist");
    assert(attackReport.candidates[mainTankAttackIndex].status ==
           CandidateStatus::Selected);
    assert(attackReport.selectedIndices.size() == 1);
    assert(attackReport.selectedIndices[0] == mainTankAttackIndex);
}

void TestProductionStrategyRegistryIncludesTankThreat()
{
    PartySnapshot snapshot;
    snapshot.groupId = 900;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.epoch = 9002;
    snapshot.hostilesComplete = true;

    PartyMemberSnapshot tankBot, mainTank, healer;
    ConfigureMember(tankBot, 11, PartyRole::Tank, 100, 100);
    tankBot.inCombat = true;
    ConfigureMember(mainTank, 22, PartyRole::Unknown, 100, 100, true);
    ConfigureMember(healer, 33, PartyRole::Healer, 100, 100);
    for (PartyMemberSnapshot* member : {&tankBot, &mainTank, &healer})
    {
        member->mapId = snapshot.mapId;
        member->instanceId = snapshot.instanceId;
    }
    snapshot.groupLeaderGuid = tankBot.guid;
    mainTank.victimGuid = 5003;
    mainTank.victimAttackable = true;
    snapshot.members = {tankBot, mainTank, healer};

    HostileSnapshot healerPeel;
    healerPeel.guid = 5001;
    healerPeel.victimGuid = healer.guid;
    healerPeel.alive = true;
    HostileSnapshot mainTankPrimary;
    mainTankPrimary.guid = 5003;
    mainTankPrimary.victimGuid = mainTank.guid;
    mainTankPrimary.alive = true;
    HostileSnapshot crowdControl;
    crowdControl.guid = 5004;
    crowdControl.victimGuid = healer.guid;
    crowdControl.alive = true;
    crowdControl.crowdControlProtected = true;
    snapshot.hostiles = {healerPeel, mainTankPrimary, crowdControl};

    PartyCoordinator coordinator;
    assert(coordinator.ObserveEncounter(snapshot, 1000, 30000).kind ==
           EncounterTransitionKind::Started);
    TestCoreAdapter runtime;
    PartyBotEngine::PartyBotEngine engine;
    assert(RegisterInitialNewEngineStrategies(engine));

    DecisionContext context(snapshot, tankBot, coordinator, 1100);
    context.coreActionRuntime = &runtime;
    DecisionReport report = engine.Evaluate(context);
    std::size_t peelIndex = report.candidates.size();
    for (std::size_t i = 0; i < report.candidates.size(); ++i)
    {
        CandidateEvaluation const& candidate = report.candidates[i];
        if (candidate.candidate.targetGuid == healerPeel.guid &&
            candidate.candidate.actionName == "core_select_hostile_target")
            peelIndex = i;
        assert(candidate.candidate.targetGuid != crowdControl.guid);
        assert(candidate.candidate.targetGuid != mainTankPrimary.guid);
    }
    assert(peelIndex < report.candidates.size());
    assert(report.candidates[peelIndex].candidate.strategyName ==
           "new_engine_tank_threat");
    assert(report.candidates[peelIndex].candidate.basePriority == 320.0f);
    assert(report.candidates[peelIndex].status == CandidateStatus::Selected);

    HostileOwnershipLease primaryLease;
    assert(coordinator.GetHostileAssignment(
        mainTankPrimary.guid, context.nowMs, primaryLease));
    assert(primaryLease.ownerGuid == mainTank.guid);
    assert(primaryLease.kind == HostileAssignmentKind::MainTankPrimary);
    HostileOwnershipLease peelLease;
    assert(coordinator.GetHostileAssignment(
        healerPeel.guid, context.nowMs, peelLease));
    assert(peelLease.ownerGuid == tankBot.guid);
    assert(peelLease.kind == HostileAssignmentKind::TankPeel);
}

ActionCandidate const* FindTankThreatCandidate(
    std::vector<ActionCandidate> const& candidates, Guid targetGuid)
{
    for (ActionCandidate const& candidate : candidates)
        if (candidate.targetGuid == targetGuid)
            return &candidate;
    return nullptr;
}

void TestTankThreatPolicyComposition()
{
    TankThreatTrigger trigger;
    assert(trigger.GetName() == "tank_threat");

    PartySnapshot snapshot;
    snapshot.groupId = 900;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.epoch = 9001;
    snapshot.hostilesComplete = true;

    PartyMemberSnapshot tankBot, assignedMainTank, healer, damage, support;
    ConfigureMember(tankBot, 11, PartyRole::Tank, 100, 100, false);
    ConfigureMember(assignedMainTank, 22, PartyRole::Unknown, 100, 100, true);
    ConfigureMember(healer, 33, PartyRole::Healer, 100, 100);
    ConfigureMember(damage, 44, PartyRole::RangedDamage, 100, 100);
    ConfigureMember(support, 55, PartyRole::Support, 100, 100);
    for (PartyMemberSnapshot* member :
         {&tankBot, &assignedMainTank, &healer, &damage, &support})
    {
        member->mapId = snapshot.mapId;
        member->instanceId = snapshot.instanceId;
    }
    tankBot.victimGuid = 5005;
    tankBot.selectionGuid = 5005;
    snapshot.members = {tankBot, assignedMainTank, healer, damage, support};

    HostileSnapshot healerPeel;
    healerPeel.guid = 5001;
    healerPeel.victimGuid = healer.guid;
    healerPeel.alive = true;

    HostileSnapshot damagePeel;
    damagePeel.guid = 5002;
    damagePeel.victimGuid = damage.guid;
    damagePeel.alive = true;

    HostileSnapshot assignedMainTankTarget;
    assignedMainTankTarget.guid = 5003;
    assignedMainTankTarget.victimGuid = assignedMainTank.guid;
    assignedMainTankTarget.alive = true;

    HostileSnapshot crowdControl;
    crowdControl.guid = 5004;
    crowdControl.victimGuid = healer.guid;
    crowdControl.alive = true;
    crowdControl.crowdControlProtected = true;

    HostileSnapshot currentTankVictim;
    currentTankVictim.guid = 5005;
    currentTankVictim.victimGuid = tankBot.guid;
    currentTankVictim.alive = true;

    HostileSnapshot deadHostile;
    deadHostile.guid = 5006;
    deadHostile.victimGuid = healer.guid;
    deadHostile.alive = false;

    HostileSnapshot fallbackHealerPeel;
    fallbackHealerPeel.guid = 5007;
    fallbackHealerPeel.victimGuid = 9999; // current victim is outside the party

    ThreatEntrySnapshot inaccessibleForeign;
    inaccessibleForeign.unitGuid = 66;
    inaccessibleForeign.threat = 900.0f;
    inaccessibleForeign.online = true;
    inaccessibleForeign.accessible = false;

    ThreatEntrySnapshot offlineForeign;
    offlineForeign.unitGuid = 67;
    offlineForeign.threat = 800.0f;
    offlineForeign.online = false;
    offlineForeign.accessible = true;

    ThreatEntrySnapshot nonFiniteForeign;
    nonFiniteForeign.unitGuid = 68;
    nonFiniteForeign.threat = std::numeric_limits<float>::infinity();
    nonFiniteForeign.online = true;
    nonFiniteForeign.accessible = true;

    ThreatEntrySnapshot tankThreat;
    tankThreat.unitGuid = tankBot.guid;
    tankThreat.threat = 1.0f;
    tankThreat.online = true;
    tankThreat.accessible = true;

    ThreatEntrySnapshot validHealerThreat;
    validHealerThreat.unitGuid = healer.guid;
    validHealerThreat.threat = 5.0f;
    validHealerThreat.online = true;
    validHealerThreat.accessible = true;
    fallbackHealerPeel.alive = true;
    fallbackHealerPeel.threat = {
        inaccessibleForeign, offlineForeign, nonFiniteForeign,
        tankThreat, validHealerThreat
    };

    snapshot.hostiles = {
        healerPeel, damagePeel, assignedMainTankTarget, crowdControl,
        currentTankVictim, deadHostile, fallbackHealerPeel
    };

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, tankBot, coordinator, 1000);
    assert(trigger.IsActive(context));

    std::vector<ActionCandidate> candidates;
    trigger.CollectCandidates(context, candidates);
    assert(candidates.size() == 3);

    ActionCandidate const* healerCandidate =
        FindTankThreatCandidate(candidates, healerPeel.guid);
    ActionCandidate const* damageCandidate =
        FindTankThreatCandidate(candidates, damagePeel.guid);
    ActionCandidate const* fallbackCandidate =
        FindTankThreatCandidate(candidates, fallbackHealerPeel.guid);
    assert(healerCandidate && damageCandidate && fallbackCandidate);
    assert(healerCandidate->actionName == "core_select_hostile_target");
    assert(damageCandidate->actionName == "core_select_hostile_target");
    assert(fallbackCandidate->actionName == "core_select_hostile_target");
    assert(healerCandidate->basePriority == 320.0f);
    assert(damageCandidate->basePriority == 260.0f);
    assert(fallbackCandidate->basePriority == 320.0f);
    assert(healerCandidate->channel == ActionChannel::Targeting);
    assert(!FindTankThreatCandidate(candidates, assignedMainTankTarget.guid));
    assert(!FindTankThreatCandidate(candidates, currentTankVictim.guid));
    assert(!FindTankThreatCandidate(candidates, crowdControl.guid));
    assert(!FindTankThreatCandidate(candidates, deadHostile.guid));

    // "Complete" hostile closure must not make an ambiguous duplicate target
    // identity eligible by whichever row happens to be visited first.
    PartySnapshot duplicateHostileIdentity = snapshot;
    duplicateHostileIdentity.hostiles.push_back(healerPeel);
    DecisionContext duplicateHostileContext(
        duplicateHostileIdentity, tankBot, coordinator, 1050);
    std::vector<ActionCandidate> duplicateHostileCandidates;
    trigger.CollectCandidates(duplicateHostileContext, duplicateHostileCandidates);
    assert(!FindTankThreatCandidate(
        duplicateHostileCandidates, healerPeel.guid));

    // A victim GUID must also resolve to exactly one current Group member.
    PartySnapshot duplicateVictimIdentity = snapshot;
    duplicateVictimIdentity.members.push_back(healer);
    DecisionContext duplicateVictimContext(
        duplicateVictimIdentity, tankBot, coordinator, 1060);
    std::vector<ActionCandidate> duplicateVictimCandidates;
    trigger.CollectCandidates(duplicateVictimContext, duplicateVictimCandidates);
    assert(!FindTankThreatCandidate(
        duplicateVictimCandidates, healerPeel.guid));

    // A duplicate high-threat Main Tank row must invalidate the entire
    // fallback ranking; merely skipping it would incorrectly select the
    // lower-threat DPS row and peel a target that belongs to the Main Tank.
    HostileSnapshot duplicateThreatFallback;
    duplicateThreatFallback.guid = 5008;
    duplicateThreatFallback.victimGuid = 9999; // current victim is outside the party
    duplicateThreatFallback.alive = true;
    ThreatEntrySnapshot duplicateMainTankLow;
    duplicateMainTankLow.unitGuid = assignedMainTank.guid;
    duplicateMainTankLow.threat = 1100.0f;
    duplicateMainTankLow.online = true;
    duplicateMainTankLow.accessible = true;
    ThreatEntrySnapshot duplicateMainTankHigh = duplicateMainTankLow;
    duplicateMainTankHigh.threat = 1200.0f;
    ThreatEntrySnapshot uniqueDamageThreat;
    uniqueDamageThreat.unitGuid = damage.guid;
    uniqueDamageThreat.threat = 900.0f;
    uniqueDamageThreat.online = true;
    uniqueDamageThreat.accessible = true;
    duplicateThreatFallback.threat = {
        duplicateMainTankLow, duplicateMainTankHigh, uniqueDamageThreat
    };
    PartySnapshot duplicateThreatRows = snapshot;
    duplicateThreatRows.hostiles.push_back(duplicateThreatFallback);
    DecisionContext duplicateThreatContext(
        duplicateThreatRows, tankBot, coordinator, 1070);
    std::vector<ActionCandidate> duplicateThreatCandidates;
    trigger.CollectCandidates(
        duplicateThreatContext, duplicateThreatCandidates);
    assert(!FindTankThreatCandidate(
        duplicateThreatCandidates, duplicateThreatFallback.guid));

    // A unique but unusable Main Tank row must not be dropped while a
    // lower-threat DPS is selected as the inferred victim.
    HostileSnapshot inaccessibleMainTankFallback;
    inaccessibleMainTankFallback.guid = 5011;
    inaccessibleMainTankFallback.victimGuid = 9999;
    inaccessibleMainTankFallback.alive = true;
    ThreatEntrySnapshot inaccessibleMainTankThreat = duplicateMainTankLow;
    inaccessibleMainTankThreat.threat = 1200.0f;
    inaccessibleMainTankThreat.accessible = false;
    inaccessibleMainTankFallback.threat = {
        inaccessibleMainTankThreat, uniqueDamageThreat
    };
    PartySnapshot inaccessibleMainTankRows = snapshot;
    inaccessibleMainTankRows.hostiles.push_back(inaccessibleMainTankFallback);
    DecisionContext inaccessibleMainTankContext(
        inaccessibleMainTankRows, tankBot, coordinator, 1075);
    std::vector<ActionCandidate> inaccessibleMainTankCandidates;
    trigger.CollectCandidates(
        inaccessibleMainTankContext, inaccessibleMainTankCandidates);
    assert(!FindTankThreatCandidate(
        inaccessibleMainTankCandidates, inaccessibleMainTankFallback.guid));

    HostileSnapshot offlineMainTankFallback = inaccessibleMainTankFallback;
    offlineMainTankFallback.guid = 5012;
    offlineMainTankFallback.threat[0].accessible = true;
    offlineMainTankFallback.threat[0].online = false;
    PartySnapshot offlineMainTankRows = snapshot;
    offlineMainTankRows.hostiles.push_back(offlineMainTankFallback);
    DecisionContext offlineMainTankContext(
        offlineMainTankRows, tankBot, coordinator, 1076);
    std::vector<ActionCandidate> offlineMainTankCandidates;
    trigger.CollectCandidates(offlineMainTankContext, offlineMainTankCandidates);
    assert(!FindTankThreatCandidate(
        offlineMainTankCandidates, offlineMainTankFallback.guid));

    HostileSnapshot nonFiniteMainTankFallback = inaccessibleMainTankFallback;
    nonFiniteMainTankFallback.guid = 5013;
    nonFiniteMainTankFallback.threat[0].accessible = true;
    nonFiniteMainTankFallback.threat[0].threat =
        std::numeric_limits<float>::infinity();
    PartySnapshot nonFiniteMainTankRows = snapshot;
    nonFiniteMainTankRows.hostiles.push_back(nonFiniteMainTankFallback);
    DecisionContext nonFiniteMainTankContext(
        nonFiniteMainTankRows, tankBot, coordinator, 1077);
    std::vector<ActionCandidate> nonFiniteMainTankCandidates;
    trigger.CollectCandidates(
        nonFiniteMainTankContext, nonFiniteMainTankCandidates);
    assert(!FindTankThreatCandidate(
        nonFiniteMainTankCandidates, nonFiniteMainTankFallback.guid));

    // A finite but negative Main Tank threat row is not a valid ranking
    // input either; dropping it could otherwise make lower-threat DPS win.
    HostileSnapshot negativeMainTankFallback = inaccessibleMainTankFallback;
    negativeMainTankFallback.guid = 5015;
    negativeMainTankFallback.threat[0].accessible = true;
    negativeMainTankFallback.threat[0].online = true;
    negativeMainTankFallback.threat[0].threat = -0.01f;
    PartySnapshot negativeMainTankRows = snapshot;
    negativeMainTankRows.hostiles.push_back(negativeMainTankFallback);
    DecisionContext negativeMainTankContext(
        negativeMainTankRows, tankBot, coordinator, 1078);
    std::vector<ActionCandidate> negativeMainTankCandidates;
    trigger.CollectCandidates(
        negativeMainTankContext, negativeMainTankCandidates);
    assert(!FindTankThreatCandidate(
        negativeMainTankCandidates, negativeMainTankFallback.guid));

    // Even two fully readable rows do not identify a victim when their
    // highest Core threat values tie; the result must not depend on list order.
    HostileSnapshot tiedHighestThreatFallback;
    tiedHighestThreatFallback.guid = 5014;
    tiedHighestThreatFallback.victimGuid = 9999;
    tiedHighestThreatFallback.alive = true;
    ThreatEntrySnapshot tiedMainTankThreat = duplicateMainTankLow;
    tiedMainTankThreat.threat = 900.0f;
    ThreatEntrySnapshot tiedDamageThreat = uniqueDamageThreat;
    tiedDamageThreat.threat = 900.0f;
    tiedHighestThreatFallback.threat = {
        tiedDamageThreat, tiedMainTankThreat
    };
    PartySnapshot tiedHighestThreatRows = snapshot;
    tiedHighestThreatRows.hostiles.push_back(tiedHighestThreatFallback);
    DecisionContext tiedHighestThreatContext(
        tiedHighestThreatRows, tankBot, coordinator, 1078);
    std::vector<ActionCandidate> tiedHighestThreatCandidates;
    trigger.CollectCandidates(
        tiedHighestThreatContext, tiedHighestThreatCandidates);
    assert(!FindTankThreatCandidate(
        tiedHighestThreatCandidates, tiedHighestThreatFallback.guid));

    HostileSnapshot tiedHighestThreatReverse = tiedHighestThreatFallback;
    tiedHighestThreatReverse.guid = 5016;
    std::reverse(
        tiedHighestThreatReverse.threat.begin(),
        tiedHighestThreatReverse.threat.end());
    PartySnapshot tiedHighestThreatReverseRows = snapshot;
    tiedHighestThreatReverseRows.hostiles.push_back(tiedHighestThreatReverse);
    DecisionContext tiedHighestThreatReverseContext(
        tiedHighestThreatReverseRows, tankBot, coordinator, 1079);
    std::vector<ActionCandidate> tiedHighestThreatReverseCandidates;
    trigger.CollectCandidates(
        tiedHighestThreatReverseContext, tiedHighestThreatReverseCandidates);
    assert(!FindTankThreatCandidate(
        tiedHighestThreatReverseCandidates, tiedHighestThreatReverse.guid));

    // A duplicate party GUID must also invalidate fallback inference when
    // the Core victim itself is outside the party and each threat row is unique.
    HostileSnapshot duplicateMemberFallback;
    duplicateMemberFallback.guid = 5009;
    duplicateMemberFallback.victimGuid = 9999;
    duplicateMemberFallback.alive = true;
    duplicateMemberFallback.threat = {tankThreat, validHealerThreat};
    PartySnapshot duplicateFallbackMembers = snapshot;
    duplicateFallbackMembers.members.push_back(assignedMainTank);
    duplicateFallbackMembers.hostiles.push_back(duplicateMemberFallback);
    DecisionContext duplicateFallbackMemberContext(
        duplicateFallbackMembers, tankBot, coordinator, 1080);
    std::vector<ActionCandidate> duplicateFallbackMemberCandidates;
    trigger.CollectCandidates(
        duplicateFallbackMemberContext, duplicateFallbackMemberCandidates);
    assert(!FindTankThreatCandidate(
        duplicateFallbackMemberCandidates, duplicateMemberFallback.guid));

    // An incomplete member identity must not allow fallback ranking either.
    HostileSnapshot missingMemberFallback;
    missingMemberFallback.guid = 5010;
    missingMemberFallback.victimGuid = 9999;
    missingMemberFallback.alive = true;
    missingMemberFallback.threat = {tankThreat, validHealerThreat};
    PartySnapshot missingFallbackMember = snapshot;
    missingFallbackMember.members[4].guid = 0;
    missingFallbackMember.hostiles.push_back(missingMemberFallback);
    DecisionContext missingFallbackMemberContext(
        missingFallbackMember, tankBot, coordinator, 1090);
    std::vector<ActionCandidate> missingFallbackMemberCandidates;
    trigger.CollectCandidates(
        missingFallbackMemberContext, missingFallbackMemberCandidates);
    assert(!FindTankThreatCandidate(
        missingFallbackMemberCandidates, missingMemberFallback.guid));

    tankBot.selectionGuid = healerPeel.guid;
    PartySnapshot selectedSnapshot = snapshot;
    selectedSnapshot.members[0] = tankBot;
    DecisionContext selectedContext(
        selectedSnapshot, tankBot, coordinator, 1100);
    candidates.clear();
    trigger.CollectCandidates(selectedContext, candidates);
    healerCandidate = FindTankThreatCandidate(candidates, healerPeel.guid);
    assert(healerCandidate);
    assert(healerCandidate->actionName == "core_attack_target");

    // A Main Tank assignment is not a substitute for an acting Tank role.
    PartyMemberSnapshot damageMainTank = tankBot;
    damageMainTank.roleId = static_cast<std::uint8_t>(PartyRole::RangedDamage);
    damageMainTank.isMainTank = true;
    DecisionContext assignedOnlyContext(
        snapshot, damageMainTank, coordinator, 1200);
    assert(!trigger.IsActive(assignedOnlyContext));

    // Incomplete hostile-source closure must never produce a Tank target.
    PartySnapshot incomplete = snapshot;
    incomplete.hostilesComplete = false;
    DecisionContext incompleteContext(
        incomplete, tankBot, coordinator, 1300);
    candidates.clear();
    trigger.CollectCandidates(incompleteContext, candidates);
    assert(candidates.empty());

    // A same-GUID party member from a different map/instance is not a victim
    // candidate for this snapshot.
    PartySnapshot foreignVictim = snapshot;
    foreignVictim.members[2].instanceId += 1;
    foreignVictim.hostiles.resize(1);
    foreignVictim.hostiles[0].victimGuid = healer.guid;
    DecisionContext foreignContext(
        foreignVictim, tankBot, coordinator, 1400);
    candidates.clear();
    trigger.CollectCandidates(foreignContext, candidates);
    assert(candidates.empty());
}

void ConfigureThreat(HostileSnapshot& hostile, Guid victimGuid, float victimThreat,
                     Guid memberGuid, float memberThreat, bool meleeReachable) {
    hostile.guid = 9001;
    hostile.victimGuid = victimGuid;
    hostile.alive = true;
    ThreatEntrySnapshot victim;
    victim.unitGuid = victimGuid;
    victim.threat = victimThreat;
    victim.online = true;
    victim.accessible = true;
    ThreatEntrySnapshot member;
    member.unitGuid = memberGuid;
    member.threat = memberThreat;
    member.online = true;
    member.accessible = true;
    member.meleeReachable = meleeReachable;
    hostile.threat = {victim, member};
}
bool HasTankAggroRecoveryCandidate(
    PartySnapshot const& snapshot, PartyMemberSnapshot const& tank,
    std::uint32_t nowMs, Guid hostileGuid, char const* expectedAction)
{
    PartyCoordinator coordinator;
    DecisionContext context(snapshot, tank, coordinator, nowMs);
    TankAggroRecoveryTrigger trigger;
    std::vector<ActionCandidate> candidates;
    trigger.CollectCandidates(context, candidates);
    for (ActionCandidate const& candidate : candidates)
    {
        if (candidate.targetGuid == hostileGuid &&
            candidate.actionName == expectedAction)
            return true;
    }
    return false;
}

void TestWarriorLastStandSnapshotPolicyAndCoreDispatchFailClosed()
{
    PartySnapshot snapshot;
    snapshot.groupId = 904;
    snapshot.groupIdentity.coreGroupId = snapshot.groupId;
    snapshot.groupIdentity.generation = 9041;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.epoch = 9040;

    PartyMemberSnapshot tank;
    ConfigureMember(tank, 11, PartyRole::Tank, 10, 100, false);
    tank.classId = 1u;
    tank.isPlayerBot = true;
    tank.inCombat = true;
    tank.powerType = 1u;
    tank.power = 100u;
    tank.mapId = snapshot.mapId;
    tank.instanceId = snapshot.instanceId;
    tank.tankLastStandSpells.push_back(
        TankLastStandSpellSnapshot{WarriorLastStandSpellId, 0u, 0u, true, false, true});
    snapshot.members = {tank};

    PartyCoordinator coordinator;
    MockWarriorLastStandRuntime runtime;
    DecisionContext context(
        snapshot, tank, coordinator, 1010, nullptr, nullptr, nullptr, nullptr, &runtime);

    TankLastStandTrigger trigger;
    assert(trigger.GetName() == "tank_warrior_last_stand");
    assert(trigger.IsActive(context));
    std::vector<ActionCandidate> candidates;
    trigger.CollectCandidates(context, candidates);
    assert(candidates.size() == 1);
    ActionCandidate candidate = candidates.front();
    candidate.actionId = 90401u; // CoreAction requires a stable nonzero dispatch identity.
    assert(candidate.actionId != 0u);
    assert(candidate.actionName == "core_warrior_last_stand");
    assert(candidate.targetGuid == tank.guid);
    assert(candidate.spellId == WarriorLastStandSpellId);
    assert(candidate.channel == ActionChannel::GlobalCooldown);
    assert(candidate.basePriority == 620.0f);

    TankLastStandAction action;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));
    assert(runtime.lastIdentity.actor.guid == tank.guid);
    assert(runtime.lastIdentity.groupId == snapshot.groupId);
    assert(runtime.lastIdentity.groupLifetimeGeneration == 9041);
    ThreatImpactEstimate const estimate =
        action.EstimateThreatImpact(context, candidate);
    assert(estimate.completeness == ThreatImpactCompleteness::NoThreat);
    assert(estimate.snapshotEpoch == snapshot.epoch);
    assert(estimate.impacts.empty());

    runtime.rejectionReason = "warrior_last_stand_live_health_above_threshold";
    ActionExecutionResult const staleRejected =
        action.ExecuteDetailed(context, candidate);
    assert(staleRejected.result == ActionResult::Impossible);
    assert(staleRejected.reason == runtime.rejectionReason);
    assert(runtime.startCount == 0);

    runtime.rejectionReason.clear();
    ActionExecutionResult const started =
        action.ExecuteDetailed(context, candidate);
    assert(started.result == ActionResult::Success);
    assert(started.reason == "warrior_last_stand_core_cast_started");
    assert(runtime.startCount == 1);

    runtime.startSucceeds = false;
    ActionExecutionResult const castRejected =
        action.ExecuteDetailed(context, candidate);
    assert(castRejected.result == ActionResult::Impossible);
    assert(castRejected.reason == "warrior_last_stand_core_cast_rejected");
    assert(runtime.startCount == 2);

    PartySnapshot aboveThreshold = snapshot;
    aboveThreshold.members[0].health = 20u;
    assert(!trigger.IsActive(DecisionContext(
        aboveThreshold, aboveThreshold.members[0], coordinator, 1011)));
    assert(EstimateWarriorLastStandThreatImpact(
        aboveThreshold, aboveThreshold.members[0], WarriorLastStandSpellId
    ).completeness == ThreatImpactCompleteness::Unknown);

    PartySnapshot notInCombat = snapshot;
    notInCombat.members[0].inCombat = false;
    assert(!trigger.IsActive(DecisionContext(
        notInCombat, notInCombat.members[0], coordinator, 1012)));

    PartySnapshot duplicateSpell = snapshot;
    duplicateSpell.members[0].tankLastStandSpells.push_back(
        duplicateSpell.members[0].tankLastStandSpells.front());
    DecisionContext duplicateContext(
        duplicateSpell, duplicateSpell.members[0], coordinator, 1013);
    candidates.clear();
    trigger.CollectCandidates(duplicateContext, candidates);
    assert(candidates.empty());

    // A free defensive spell may use a DBC power type different from the
    // actor's current resource type; resource-type equality matters only
    // when the spell actually consumes power.
    PartySnapshot freeSpellDifferentPowerType = snapshot;
    freeSpellDifferentPowerType.members[0].tankLastStandSpells[0].powerType = 0u;
    DecisionContext freeSpellContext(
        freeSpellDifferentPowerType, freeSpellDifferentPowerType.members[0],
        coordinator, 1014);
    candidates.clear();
    trigger.CollectCandidates(freeSpellContext, candidates);
    assert(candidates.size() == 1);

    PartySnapshot paidSpellWrongPowerType = snapshot;
    paidSpellWrongPowerType.members[0].tankLastStandSpells[0].powerCost = 1u;
    paidSpellWrongPowerType.members[0].tankLastStandSpells[0].powerType = 0u;
    DecisionContext paidSpellContext(
        paidSpellWrongPowerType, paidSpellWrongPowerType.members[0],
        coordinator, 1015);
    candidates.clear();
    trigger.CollectCandidates(paidSpellContext, candidates);
    assert(candidates.empty());

    PartySnapshot cooldown = snapshot;
    cooldown.members[0].tankLastStandSpells[0].hasGlobalCooldown = true;
    DecisionContext cooldownContext(
        cooldown, cooldown.members[0], coordinator, 1016);
    candidates.clear();
    trigger.CollectCandidates(cooldownContext, candidates);
    assert(candidates.empty());

    PartySnapshot wrongClass = snapshot;
    wrongClass.members[0].classId = 2u;
    DecisionContext wrongClassContext(
        wrongClass, wrongClass.members[0], coordinator, 1015);
    candidates.clear();
    trigger.CollectCandidates(wrongClassContext, candidates);
    assert(candidates.empty());
}

void TestWarriorShieldBlockSnapshotPolicyAndCoreDispatchFailClosed()
{
    PartySnapshot snapshot; snapshot.groupId = 905; snapshot.groupIdentity.coreGroupId = 905; snapshot.groupIdentity.generation = 9051; snapshot.mapId = 33; snapshot.instanceId = 101; snapshot.epoch = 9050;
    PartyMemberSnapshot tank; ConfigureMember(tank, 12, PartyRole::Tank, 100, 100, false);
    tank.classId = 1u; tank.isPlayerBot = true; tank.inCombat = true; tank.powerType = 1u; tank.power = 100u;
    tank.mapId = snapshot.mapId; tank.instanceId = snapshot.instanceId;
    TankShieldBlockSpellSnapshot profile; profile.spellId = WarriorShieldBlockSpellId;
    profile.powerCost = 10u; profile.powerType = 1u; profile.ready = true; profile.hasGlobalCooldown = false;
    profile.auraActive = false; profile.hasShield = true; profile.defensiveStance = true; profile.supportedBlockAura = true;
    tank.tankShieldBlockSpells.push_back(profile); snapshot.members = {tank};
    PartyCoordinator coordinator; MockWarriorShieldBlockRuntime runtime;
    DecisionContext context(snapshot, tank, coordinator, 1010, nullptr, nullptr, nullptr, nullptr, &runtime);
    TankShieldBlockTrigger trigger; assert(trigger.GetName() == "tank_warrior_shield_block");
    assert(trigger.IsActive(context)); std::vector<ActionCandidate> candidates;
    trigger.CollectCandidates(context, candidates); assert(candidates.size() == 1);
    ActionCandidate candidate = candidates.front(); candidate.actionId = 90501u;
    assert(candidate.actionName == "core_warrior_shield_block");
    assert(candidate.targetGuid == tank.guid && candidate.spellId == WarriorShieldBlockSpellId);
    assert(candidate.channel == ActionChannel::GlobalCooldown && candidate.basePriority == 580.0f);
    TankShieldBlockAction action; std::string reason;
    assert(action.IsPossible(context, candidate, reason)); assert(action.IsUseful(context, candidate, reason));
    assert(runtime.lastIdentity.actor.guid == tank.guid && runtime.lastIdentity.groupId == snapshot.groupId && runtime.lastIdentity.groupLifetimeGeneration == 9051);
    ThreatImpactEstimate const impact = action.EstimateThreatImpact(context, candidate);
    assert(impact.completeness == ThreatImpactCompleteness::NoThreat);
    assert(impact.snapshotEpoch == snapshot.epoch && impact.impacts.empty());
    runtime.rejectionReason = "warrior_shield_block_gcd_active";
    ActionExecutionResult const stale = action.ExecuteDetailed(context, candidate);
    assert(stale.result == ActionResult::Impossible && stale.reason == runtime.rejectionReason && runtime.startCount == 0);
    runtime.rejectionReason.clear(); ActionExecutionResult const started = action.ExecuteDetailed(context, candidate);
    assert(started.result == ActionResult::Success && started.reason == "warrior_shield_block_core_cast_started" && runtime.startCount == 1);
    runtime.startSucceeds = false; ActionExecutionResult const failed = action.ExecuteDetailed(context, candidate);
    assert(failed.result == ActionResult::Impossible && failed.reason == "warrior_shield_block_core_cast_rejected" && runtime.startCount == 2);
    PartySnapshot copy = snapshot; copy.members[0].tankShieldBlockSpells[0].hasShield = false;
    assert(!FindUniqueWarriorShieldBlockSpell(copy.members[0]));
    assert(EstimateWarriorShieldBlockThreatImpact(copy, copy.members[0], WarriorShieldBlockSpellId).completeness == ThreatImpactCompleteness::Unknown);
    copy = snapshot; copy.members[0].tankShieldBlockSpells[0].defensiveStance = false; assert(!FindUniqueWarriorShieldBlockSpell(copy.members[0]));
    copy = snapshot; copy.members[0].tankShieldBlockSpells[0].auraActive = true; assert(!FindUniqueWarriorShieldBlockSpell(copy.members[0]));
    copy = snapshot; copy.members[0].tankShieldBlockSpells[0].hasGlobalCooldown = true; assert(!FindUniqueWarriorShieldBlockSpell(copy.members[0]));
    copy = snapshot; copy.members[0].tankShieldBlockSpells[0].powerCost = 101u; assert(!FindUniqueWarriorShieldBlockSpell(copy.members[0]));
    copy = snapshot; copy.members[0].tankShieldBlockSpells.push_back(copy.members[0].tankShieldBlockSpells.front());
    DecisionContext duplicate(copy, copy.members[0], coordinator, 1011); candidates.clear(); trigger.CollectCandidates(duplicate, candidates); assert(candidates.empty());
    copy = snapshot; copy.members[0].inCombat = false;
    assert(!trigger.IsActive(DecisionContext(copy, copy.members[0], coordinator, 1012)));
    copy = snapshot; copy.members[0].mapId++;
    assert(!IsWarriorShieldBlockSnapshotEligible(copy, copy.members[0], WarriorShieldBlockSpellId));
}


void TestWarriorShieldWallSnapshotPolicyAndCoreDispatchFailClosed()
{
    PartySnapshot snapshot;
    snapshot.groupId = 906; snapshot.groupIdentity.coreGroupId = snapshot.groupId; snapshot.groupIdentity.generation = 9061; snapshot.mapId = 33; snapshot.instanceId = 101;
    snapshot.epoch = 9060; snapshot.hostilesComplete = true;
    PartyMemberSnapshot tank;
    ConfigureMember(tank, 13, PartyRole::Tank, 35, 100, false);
    tank.classId = 1u; tank.isPlayerBot = true; tank.inCombat = true;
    tank.powerType = 1u; tank.power = 100u;
    tank.mapId = snapshot.mapId; tank.instanceId = snapshot.instanceId;
    TankShieldWallSpellSnapshot profile;
    profile.spellId = WarriorShieldWallSpellId; profile.powerType = 1u;
    profile.ready = true; profile.hasGlobalCooldown = false; profile.auraActive = false;
    profile.hasShield = true; profile.defensiveStance = true;
    profile.supportedDamageReduction = true;
    tank.tankShieldWallSpells.push_back(profile);
    snapshot.members = {tank};
    HostileSnapshot incoming;
    incoming.guid = 90601; incoming.victimGuid = tank.guid; incoming.alive = true;
    snapshot.hostiles.push_back(incoming);

    PartyCoordinator coordinator;
    MockWarriorShieldWallRuntime runtime;
    DecisionContext context(snapshot, tank, coordinator, 1010, nullptr, nullptr,
                            nullptr, nullptr, &runtime);
    TankShieldWallTrigger trigger;
    assert(trigger.GetName() == "tank_warrior_shield_wall");
    assert(trigger.IsActive(context));
    std::vector<ActionCandidate> candidates;
    trigger.CollectCandidates(context, candidates);
    assert(candidates.size() == 1);
    ActionCandidate candidate = candidates.front();
    candidate.actionId = 90601u;
    assert(candidate.actionName == "core_warrior_shield_wall");
    assert(candidate.targetGuid == tank.guid && candidate.spellId == WarriorShieldWallSpellId);
    assert(candidate.channel == ActionChannel::GlobalCooldown && candidate.basePriority == 610.0f);

    TankShieldWallAction action;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));
    assert(runtime.lastIdentity.actor.guid == tank.guid);
    assert(runtime.lastIdentity.groupId == snapshot.groupId);
    assert(runtime.lastIdentity.groupLifetimeGeneration == 9061);
    ThreatImpactEstimate const impact = action.EstimateThreatImpact(context, candidate);
    assert(impact.completeness == ThreatImpactCompleteness::NoThreat);
    assert(impact.snapshotEpoch == snapshot.epoch && impact.impacts.empty());

    runtime.rejectionReason = "warrior_shield_wall_gcd_active";
    ActionExecutionResult const stale = action.ExecuteDetailed(context, candidate);
    assert(stale.result == ActionResult::Impossible &&
           stale.reason == runtime.rejectionReason && runtime.startCount == 0);
    runtime.rejectionReason.clear();
    ActionExecutionResult const started = action.ExecuteDetailed(context, candidate);
    assert(started.result == ActionResult::Success &&
           started.reason == "warrior_shield_wall_core_cast_started" && runtime.startCount == 1);
    runtime.startSucceeds = false;
    ActionExecutionResult const failed = action.ExecuteDetailed(context, candidate);
    assert(failed.result == ActionResult::Impossible &&
           failed.reason == "warrior_shield_wall_core_cast_rejected" && runtime.startCount == 2);

    PartySnapshot copy = snapshot;
    copy.members[0].health = 40u;
    assert(!trigger.IsActive(DecisionContext(copy, copy.members[0], coordinator, 1011)));
    copy = snapshot; copy.hostilesComplete = false;
    assert(!HasUniqueWarriorShieldWallIncomingHostile(copy, copy.members[0]));
    copy = snapshot; copy.hostiles[0].victimGuid = 99999u;
    assert(!HasUniqueWarriorShieldWallIncomingHostile(copy, copy.members[0]));
    copy = snapshot; copy.hostiles[0].crowdControlProtected = true;
    assert(!HasUniqueWarriorShieldWallIncomingHostile(copy, copy.members[0]));
    copy = snapshot; copy.hostiles.push_back(copy.hostiles.front());
    assert(!HasUniqueWarriorShieldWallIncomingHostile(copy, copy.members[0]));
    copy = snapshot; copy.members[0].tankShieldWallSpells[0].hasShield = false;
    assert(!FindUniqueWarriorShieldWallSpell(copy.members[0]));
    copy = snapshot; copy.members[0].tankShieldWallSpells[0].defensiveStance = false;
    assert(!FindUniqueWarriorShieldWallSpell(copy.members[0]));
    copy = snapshot; copy.members[0].tankShieldWallSpells[0].auraActive = true;
    assert(!FindUniqueWarriorShieldWallSpell(copy.members[0]));
    copy = snapshot; copy.members[0].tankShieldWallSpells[0].hasGlobalCooldown = true;
    assert(!FindUniqueWarriorShieldWallSpell(copy.members[0]));
    copy = snapshot; copy.members[0].tankShieldWallSpells[0].ready = false;
    assert(!FindUniqueWarriorShieldWallSpell(copy.members[0]));
    copy = snapshot; copy.members[0].tankShieldWallSpells[0].powerCost = 101u;
    assert(!FindUniqueWarriorShieldWallSpell(copy.members[0]));
    copy = snapshot; copy.members[0].tankShieldWallSpells.push_back(copy.members[0].tankShieldWallSpells.front());
    assert(!FindUniqueWarriorShieldWallSpell(copy.members[0]));
    copy = snapshot; copy.members[0].mapId++;
    assert(!IsWarriorShieldWallSnapshotEligible(copy, copy.members[0], WarriorShieldWallSpellId));
    copy = snapshot; copy.members[0].inCombat = false;
    assert(!trigger.IsActive(DecisionContext(copy, copy.members[0], coordinator, 1012)));
}

void TestWarriorTauntSnapshotPolicyThreatBudgetAndCorePreflight()
{
    PartySnapshot snapshot;
    snapshot.groupId = 902;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.epoch = 9020;
    snapshot.capturedAtMs = 1000;
    snapshot.hostilesComplete = true;
    snapshot.groupIdentity.coreGroupId = snapshot.groupId;
    snapshot.groupIdentity.generation = 901;

    PartyMemberSnapshot tank, healer;
    ConfigureMember(tank, 11, PartyRole::Tank, 100, 100, false);
    ConfigureMember(healer, 33, PartyRole::Healer, 100, 100);
    for (PartyMemberSnapshot* member : {&tank, &healer})
    {
        member->mapId = snapshot.mapId;
        member->instanceId = snapshot.instanceId;
    }
    tank.classId = 1u;
    tank.isPlayerBot = true;
    tank.powerType = 1u;
    tank.power = 20u;
    tank.tankTauntSpells.push_back(TankTauntSpellSnapshot{
        WarriorTauntSpellId, 0u, 1u, true, false, true
    });
    healer.victimGuid = 0;
    snapshot.members = {tank, healer};

    HostileSnapshot hostile;
    hostile.guid = 9001;
    hostile.victimGuid = healer.guid;
    hostile.alive = true;
    ThreatEntrySnapshot tankThreat;
    tankThreat.unitGuid = tank.guid;
    tankThreat.threat = 50.0f;
    tankThreat.online = true;
    tankThreat.accessible = true;
    ThreatEntrySnapshot healerThreat;
    healerThreat.unitGuid = healer.guid;
    healerThreat.threat = 100.0f;
    healerThreat.online = true;
    healerThreat.accessible = true;
    hostile.threat = {tankThreat, healerThreat};
    snapshot.hostiles = {hostile};

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, tank, coordinator, 1010);
    CoreCommandWarriorTauntIdentity const detachedIdentity =
        context.GetCoreCommandWarriorTauntIdentity(hostile.guid);
    assert(detachedIdentity.actor.actor.guid == tank.guid);
    assert(detachedIdentity.actor.groupId == snapshot.groupId);
    assert(detachedIdentity.actor.groupLifetimeGeneration == 901);
    assert(detachedIdentity.expectedVictim.guid == healer.guid);
    assert(detachedIdentity.expectedVictim.groupId == snapshot.groupId);
    assert(detachedIdentity.expectedVictim.mapId == snapshot.mapId);
    assert(detachedIdentity.expectedVictim.instanceId == snapshot.instanceId);
    assert(detachedIdentity.expectedVictim.online && detachedIdentity.expectedVictim.alive);

    PartySnapshot duplicateTauntHostile = snapshot;
    duplicateTauntHostile.hostiles.push_back(duplicateTauntHostile.hostiles.front());
    DecisionContext duplicateDtoHostileContext(
        duplicateTauntHostile, duplicateTauntHostile.members.front(), coordinator, 1010);
    CoreCommandWarriorTauntIdentity const duplicateIdentity =
        duplicateDtoHostileContext.GetCoreCommandWarriorTauntIdentity(hostile.guid);
    assert(!duplicateIdentity.actor.groupId && !duplicateIdentity.expectedVictim.guid);

    PartySnapshot missingVictimMember = snapshot;
    missingVictimMember.members.pop_back();
    DecisionContext missingVictimContext(
        missingVictimMember, missingVictimMember.members.front(), coordinator, 1010);
    CoreCommandWarriorTauntIdentity const missingVictimIdentity =
        missingVictimContext.GetCoreCommandWarriorTauntIdentity(hostile.guid);
    assert(!missingVictimIdentity.actor.groupId && !missingVictimIdentity.expectedVictim.guid);

    PartySnapshot invalidGroupIdentity = snapshot;
    invalidGroupIdentity.groupIdentity.generation = 0;
    DecisionContext invalidGroupContext(
        invalidGroupIdentity, invalidGroupIdentity.members.front(), coordinator, 1010);
    CoreCommandWarriorTauntIdentity const invalidIdentity =
        invalidGroupContext.GetCoreCommandWarriorTauntIdentity(hostile.guid);
    assert(!invalidIdentity.actor.groupId && !invalidIdentity.expectedVictim.guid);

    TankTauntTrigger trigger;
    assert(trigger.GetName() == "tank_warrior_taunt");
    assert(trigger.IsActive(context));

    std::vector<ActionCandidate> candidates;
    trigger.CollectCandidates(context, candidates);
    assert(candidates.size() == 1);
    ActionCandidate candidate = candidates.front();
    assert(candidate.actionName == "core_warrior_taunt");
    assert(candidate.targetGuid == hostile.guid);
    assert(candidate.spellId == WarriorTauntSpellId);
    assert(candidate.channel == ActionChannel::GlobalCooldown);
    assert(candidate.basePriority == 520.0f);

    TankTauntAction action;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));
    ThreatImpactEstimate const estimate =
        action.EstimateThreatImpact(context, candidate);
    assert(estimate.completeness == ThreatImpactCompleteness::Complete);
    assert(estimate.snapshotEpoch == snapshot.epoch);
    assert(estimate.reservationDurationMs == 2500u);
    assert(estimate.impacts.size() == 1);
    assert(estimate.impacts[0].threatOwnerGuid == tank.guid);
    assert(estimate.impacts[0].hostileGuid == hostile.guid);
    assert(std::fabs(estimate.impacts[0].threatPoints - 50.0f) < 0.001f);
    assert(estimate.impacts[0].source == ThreatImpactSource::FlatSpellThreat);
    assert(estimate.impacts[0].bound == ThreatImpactBound::Exact);

    // CoreAction must re-run the live preflight at dispatch. A rejected
    // preflight must not call StartWarriorTaunt and therefore has no cast side effect.
    MockWarriorTauntRuntime runtime;
    DecisionContext runtimeContext(
        snapshot, tank, coordinator, 1011, nullptr, nullptr, nullptr, nullptr, &runtime);
    candidate.actionId = 7001;
    ActionExecutionResult const started =
        action.ExecuteDetailed(runtimeContext, candidate);
    assert(started.result == ActionResult::Success);
    assert(runtime.preflightCount == 1 && runtime.startCount == 1);
    assert(runtime.lastIdentity.actor.actor.guid == tank.guid);
    assert(runtime.lastIdentity.actor.groupId == snapshot.groupId);
    assert(runtime.lastIdentity.actor.groupLifetimeGeneration == 901);
    assert(runtime.lastIdentity.expectedVictim.guid == healer.guid);

    runtime.canCast = false;
    ActionExecutionResult const rejected =
        action.ExecuteDetailed(runtimeContext, candidate);
    assert(rejected.result == ActionResult::Impossible);
    assert(rejected.reason == "warrior_taunt_live_preflight_rejected");
    assert(runtime.preflightCount == 2 && runtime.startCount == 1);

    // A Core cast rejection after successful preflight is reported separately.
    runtime.canCast = true;
    runtime.startSucceeds = false;
    ActionExecutionResult const castRejected =
        action.ExecuteDetailed(runtimeContext, candidate);
    assert(castRejected.result == ActionResult::Impossible);
    assert(castRejected.reason == "warrior_taunt_core_cast_rejected");
    assert(runtime.preflightCount == 3 && runtime.startCount == 2);

    // ThreatBudget requires a unique, accessible Tank threat row too. Never
    // interpret a missing Tank reference as a free/zero threat baseline.
    HostileSnapshot noTankRow = hostile;
    noTankRow.threat.erase(noTankRow.threat.begin());
    PartySnapshot noTankThreatSnapshot = snapshot;
    noTankThreatSnapshot.hostiles = {noTankRow};
    ThreatImpactEstimate const noTankEstimate =
        EstimateWarriorTauntThreatImpact(
            noTankThreatSnapshot, tank, hostile.guid, WarriorTauntSpellId);
    assert(noTankEstimate.completeness == ThreatImpactCompleteness::Unknown);
    assert(noTankEstimate.impacts.empty());

    // The target can be taunted only while it is attacking a current,
    // same-shard, non-Tank Group member.
    PartySnapshot ccSnapshot = snapshot;
    ccSnapshot.hostiles[0].crowdControlProtected = true;
    DecisionContext ccContext(ccSnapshot, tank, coordinator, 1012);
    candidates.clear();
    trigger.CollectCandidates(ccContext, candidates);
    assert(candidates.empty());

    PartySnapshot tankVictimSnapshot = snapshot;
    tankVictimSnapshot.hostiles[0].victimGuid = tank.guid;
    DecisionContext tankVictimContext(tankVictimSnapshot, tank, coordinator, 1013);
    candidates.clear();
    trigger.CollectCandidates(tankVictimContext, candidates);
    assert(candidates.empty());

    PartySnapshot mainTankVictimSnapshot = snapshot;
    mainTankVictimSnapshot.members[1].isMainTank = true;
    DecisionContext mainTankContext(mainTankVictimSnapshot, tank, coordinator, 1014);
    candidates.clear();
    trigger.CollectCandidates(mainTankContext, candidates);
    assert(candidates.empty());

    PartySnapshot incompleteSnapshot = snapshot;
    incompleteSnapshot.hostilesComplete = false;
    DecisionContext incompleteContext(incompleteSnapshot, tank, coordinator, 1015);
    candidates.clear();
    trigger.CollectCandidates(incompleteContext, candidates);
    assert(candidates.empty());

    PartySnapshot unknownThreatSnapshot = snapshot;
    unknownThreatSnapshot.hostiles[0].threat[1].accessible = false;
    DecisionContext unknownThreatContext(unknownThreatSnapshot, tank, coordinator, 1016);
    candidates.clear();
    trigger.CollectCandidates(unknownThreatContext, candidates);
    assert(candidates.empty());

    PartySnapshot duplicateTankThreatSnapshot = snapshot;
    duplicateTankThreatSnapshot.hostiles[0].threat.push_back(
        duplicateTankThreatSnapshot.hostiles[0].threat[0]);
    assert(EstimateWarriorTauntThreatImpact(
        duplicateTankThreatSnapshot, tank, hostile.guid, WarriorTauntSpellId
    ).completeness == ThreatImpactCompleteness::Unknown);

    PartySnapshot duplicateThreatSnapshot = snapshot;
    duplicateThreatSnapshot.hostiles[0].threat.push_back(
        duplicateThreatSnapshot.hostiles[0].threat[1]);
    DecisionContext duplicateThreatContext(duplicateThreatSnapshot, tank, coordinator, 1017);
    candidates.clear();
    trigger.CollectCandidates(duplicateThreatContext, candidates);
    assert(candidates.empty());

    PartySnapshot duplicateSpellSnapshot = snapshot;
    duplicateSpellSnapshot.members[0].tankTauntSpells.push_back(
        duplicateSpellSnapshot.members[0].tankTauntSpells.front());
    DecisionContext duplicateSpellContext(
        duplicateSpellSnapshot, duplicateSpellSnapshot.members[0], coordinator, 1018);
    candidates.clear();
    trigger.CollectCandidates(duplicateSpellContext, candidates);
    assert(candidates.empty());

    PartySnapshot wrongResourceSnapshot = snapshot;
    wrongResourceSnapshot.members[0].powerType = 0u;
    DecisionContext wrongResourceContext(
        wrongResourceSnapshot, wrongResourceSnapshot.members[0], coordinator, 1019);
    candidates.clear();
    trigger.CollectCandidates(wrongResourceContext, candidates);
    assert(candidates.empty());

    PartySnapshot unaffordableSnapshot = snapshot;
    unaffordableSnapshot.members[0].power = 0u;
    unaffordableSnapshot.members[0].tankTauntSpells[0].powerCost = 1u;
    DecisionContext unaffordableContext(
        unaffordableSnapshot, unaffordableSnapshot.members[0], coordinator, 1020);
    candidates.clear();
    trigger.CollectCandidates(unaffordableContext, candidates);
    assert(candidates.empty());

    PartySnapshot cooldownSnapshot = snapshot;
    cooldownSnapshot.members[0].tankTauntSpells[0].hasGlobalCooldown = true;
    DecisionContext cooldownContext(
        cooldownSnapshot, cooldownSnapshot.members[0], coordinator, 1020);
    candidates.clear();
    trigger.CollectCandidates(cooldownContext, candidates);
    assert(candidates.empty());

    PartySnapshot notReadySnapshot = snapshot;
    notReadySnapshot.members[0].tankTauntSpells[0].ready = false;
    DecisionContext notReadyContext(
        notReadySnapshot, notReadySnapshot.members[0], coordinator, 1021);
    candidates.clear();
    trigger.CollectCandidates(notReadyContext, candidates);
    assert(candidates.empty());

    PartySnapshot unsupportedShapeSnapshot = snapshot;
    unsupportedShapeSnapshot.members[0].tankTauntSpells[0].supportedSingleTargetTaunt = false;
    DecisionContext unsupportedShapeContext(
        unsupportedShapeSnapshot, unsupportedShapeSnapshot.members[0], coordinator, 1021);
    candidates.clear();
    trigger.CollectCandidates(unsupportedShapeContext, candidates);
    assert(candidates.empty());

    PartySnapshot castingSnapshot = snapshot;
    castingSnapshot.members[0].currentSpellId = 116;
    DecisionContext castingContext(
        castingSnapshot, castingSnapshot.members[0], coordinator, 1022);
    candidates.clear();
    trigger.CollectCandidates(castingContext, candidates);
    assert(candidates.empty());

    PartySnapshot duplicateHostileSnapshot = snapshot;
    duplicateHostileSnapshot.hostiles.push_back(hostile);
    DecisionContext duplicateHostileContext(
        duplicateHostileSnapshot, tank, coordinator, 1023);
    candidates.clear();
    trigger.CollectCandidates(duplicateHostileContext, candidates);
    assert(candidates.empty());
}

void TestShadowWarriorTauntDiagnosticIsReadOnlyAndExplainsLiveGates()
{
    PartySnapshot snapshot;
    snapshot.groupId = 903;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.epoch = 9030;
    snapshot.capturedAtMs = 1000;
    snapshot.hostilesComplete = true;
    snapshot.groupIdentity.coreGroupId = snapshot.groupId;
    snapshot.groupIdentity.generation = 902;

    PartyMemberSnapshot tank, healer;
    ConfigureMember(tank, 11, PartyRole::Tank, 100, 100, false);
    ConfigureMember(healer, 33, PartyRole::Healer, 100, 100);
    for (PartyMemberSnapshot* member : {&tank, &healer})
    {
        member->mapId = snapshot.mapId;
        member->instanceId = snapshot.instanceId;
    }
    tank.classId = 1u;
    tank.isPlayerBot = true;
    tank.powerType = 1u;
    tank.power = 20u;
    tank.tankTauntSpells.push_back(TankTauntSpellSnapshot{
        WarriorTauntSpellId, 0u, 1u, true, false, true
    });
    snapshot.members = {tank, healer};

    HostileSnapshot hostile;
    hostile.guid = 9003;
    hostile.victimGuid = healer.guid;
    hostile.alive = true;
    ThreatEntrySnapshot tankThreat;
    tankThreat.unitGuid = tank.guid;
    tankThreat.threat = 50.0f;
    tankThreat.online = true;
    tankThreat.accessible = true;
    ThreatEntrySnapshot healerThreat;
    healerThreat.unitGuid = healer.guid;
    healerThreat.threat = 100.0f;
    healerThreat.online = true;
    healerThreat.accessible = true;
    hostile.threat = {tankThreat, healerThreat};
    snapshot.hostiles = {hostile};

    PartyCoordinator coordinator;
    MockWarriorTauntRuntime runtime;
    PartyBotEngine::PartyBotEngine engine;
    RegisterDefaultShadowStrategies(engine);

    auto evaluate = [&]() {
        DecisionContext context(
            snapshot, tank, coordinator, 1010, nullptr, nullptr, nullptr,
            &engine, &runtime);
        return engine.Evaluate(context);
    };
    auto findTaunt = [](DecisionReport const& report) -> CandidateEvaluation const* {
        for (CandidateEvaluation const& candidate : report.candidates)
            if (candidate.candidate.actionName == "shadow_warrior_taunt_diagnostic")
                return &candidate;
        return nullptr;
    };

    DecisionReport report = evaluate();
    CandidateEvaluation const* taunt = findTaunt(report);
    assert(taunt);
    assert(taunt->status == CandidateStatus::Selected);
    assert(runtime.diagnosticPreflightCount == 1);
    assert(runtime.startCount == 0); // Shadow evaluation never casts or starts the action.

    runtime.preflightRejectionReason = "warrior_taunt_out_of_range";
    report = evaluate();
    taunt = findTaunt(report);
    assert(taunt);
    assert(taunt->status == CandidateStatus::RejectedUseless);
    assert(taunt->reason == "warrior_taunt_out_of_range");
    assert(runtime.startCount == 0);

    runtime.preflightRejectionReason.clear();
    tank.tankTauntSpells[0].hasGlobalCooldown = true;
    snapshot.members[0] = tank;
    report = evaluate();
    taunt = findTaunt(report);
    assert(taunt);
    assert(taunt->status == CandidateStatus::RejectedImpossible);
    assert(taunt->reason == "warrior_taunt_gcd_active");
    assert(runtime.diagnosticPreflightCount == 2);
    assert(runtime.startCount == 0);
}

void TestTankAggroRecoveryRequiresExistingThreatAndCoreSwitchMargin()
{
    TankAggroRecoveryTrigger trigger;
    assert(trigger.GetName() == "tank_aggro_recovery");

    PartySnapshot snapshot;
    snapshot.groupId = 901;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.epoch = 9010;
    snapshot.capturedAtMs = 1000;
    snapshot.hostilesComplete = true;

    PartyMemberSnapshot tank, mainTank, healer, damage, support;
    ConfigureMember(tank, 11, PartyRole::Tank, 100, 100, false);
    ConfigureMember(mainTank, 22, PartyRole::Unknown, 100, 100, true);
    ConfigureMember(healer, 33, PartyRole::Healer, 100, 100);
    ConfigureMember(damage, 44, PartyRole::RangedDamage, 100, 100);
    ConfigureMember(support, 55, PartyRole::Support, 100, 100);
    for (PartyMemberSnapshot* member :
         {&tank, &mainTank, &healer, &damage, &support})
    {
        member->mapId = snapshot.mapId;
        member->instanceId = snapshot.instanceId;
    }
    snapshot.members = {tank, mainTank, healer, damage, support};

    HostileSnapshot hostile;
    ConfigureThreat(hostile, damage.guid, 100.0f, tank.guid, 50.0f, true);
    snapshot.hostiles = {hostile};

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, tank, coordinator, 1010);
    assert(trigger.IsActive(context));
    assert(HasTankAggroRecoveryCandidate(
        snapshot, tank, 1010, hostile.guid, "core_select_hostile_target"));

    // Once the target is selected, recovery advances to the existing Core
    // attack adapter rather than repeatedly requesting selection.
    PartyMemberSnapshot selectedTank = tank;
    selectedTank.selectionGuid = hostile.guid;
    snapshot.members[0] = selectedTank;
    assert(HasTankAggroRecoveryCandidate(
        snapshot, selectedTank, 1010, hostile.guid, "core_attack_target"));

    // Core uses a strict >110% comparison for a challenger in melee reach.
    HostileSnapshot meleeBoundary;
    ConfigureThreat(meleeBoundary, damage.guid, 100.0f, tank.guid, 110.0f, true);
    PartySnapshot meleeAtBoundary = snapshot;
    meleeAtBoundary.hostiles = {meleeBoundary};
    assert(HasTankAggroRecoveryCandidate(
        meleeAtBoundary, selectedTank, 1010, hostile.guid, "core_attack_target"));
    HostileSnapshot meleeAbove;
    ConfigureThreat(meleeAbove, damage.guid, 100.0f, tank.guid, 110.01f, true);
    PartySnapshot meleeAboveThreshold = snapshot;
    meleeAboveThreshold.hostiles = {meleeAbove};
    assert(!HasTankAggroRecoveryCandidate(
        meleeAboveThreshold, selectedTank, 1010, hostile.guid, "core_attack_target"));

    // A challenger outside melee reach must exceed 130%, not 110%.
    HostileSnapshot rangedBoundary;
    ConfigureThreat(rangedBoundary, damage.guid, 100.0f, tank.guid, 130.0f, false);
    PartySnapshot rangedAtBoundary = snapshot;
    rangedAtBoundary.hostiles = {rangedBoundary};
    assert(HasTankAggroRecoveryCandidate(
        rangedAtBoundary, selectedTank, 1010, hostile.guid, "core_attack_target"));
    HostileSnapshot rangedAbove;
    ConfigureThreat(rangedAbove, damage.guid, 100.0f, tank.guid, 130.01f, false);
    PartySnapshot rangedAboveThreshold = snapshot;
    rangedAboveThreshold.hostiles = {rangedAbove};
    assert(!HasTankAggroRecoveryCandidate(
        rangedAboveThreshold, selectedTank, 1010, hostile.guid, "core_attack_target"));

    // No recovery is needed when Core already targets the acting Tank, and an
    // off-tank must never take a target currently owned by the human Main Tank.
    HostileSnapshot tankVictim;
    ConfigureThreat(tankVictim, tank.guid, 100.0f, tank.guid, 50.0f, true);
    PartySnapshot alreadyTankVictim = snapshot;
    alreadyTankVictim.hostiles = {tankVictim};
    assert(!HasTankAggroRecoveryCandidate(
        alreadyTankVictim, selectedTank, 1010, hostile.guid, "core_attack_target"));
    HostileSnapshot mainTankVictim;
    ConfigureThreat(mainTankVictim, mainTank.guid, 100.0f, tank.guid, 50.0f, true);
    PartySnapshot assignedMainTankVictim = snapshot;
    assignedMainTankVictim.hostiles = {mainTankVictim};
    assert(!HasTankAggroRecoveryCandidate(
        assignedMainTankVictim, selectedTank, 1010, hostile.guid, "core_attack_target"));

    // This is recovery, not initial acquisition: the Tank must have a real,
    // non-zero, readable Core threat reference already on the hostile.
    HostileSnapshot noPriorThreat;
    ConfigureThreat(noPriorThreat, damage.guid, 100.0f, tank.guid, 0.0f, true);
    PartySnapshot initialAggroOnly = snapshot;
    initialAggroOnly.hostiles = {noPriorThreat};
    assert(!HasTankAggroRecoveryCandidate(
        initialAggroOnly, selectedTank, 1010, hostile.guid, "core_attack_target"));

    HostileSnapshot inaccessibleTankThreat;
    ConfigureThreat(inaccessibleTankThreat, damage.guid, 100.0f, tank.guid, 50.0f, true);
    inaccessibleTankThreat.threat[1].accessible = false;
    PartySnapshot inaccessible = snapshot;
    inaccessible.hostiles = {inaccessibleTankThreat};
    assert(!HasTankAggroRecoveryCandidate(
        inaccessible, selectedTank, 1010, hostile.guid, "core_attack_target"));

    HostileSnapshot offlineTankThreat;
    ConfigureThreat(offlineTankThreat, damage.guid, 100.0f, tank.guid, 50.0f, true);
    offlineTankThreat.threat[1].online = false;
    PartySnapshot offline = snapshot;
    offline.hostiles = {offlineTankThreat};
    assert(!HasTankAggroRecoveryCandidate(
        offline, selectedTank, 1010, hostile.guid, "core_attack_target"));

    HostileSnapshot duplicateTankThreat;
    ConfigureThreat(duplicateTankThreat, damage.guid, 100.0f, tank.guid, 50.0f, true);
    duplicateTankThreat.threat.push_back(duplicateTankThreat.threat[1]);
    PartySnapshot duplicate = snapshot;
    duplicate.hostiles = {duplicateTankThreat};
    assert(!HasTankAggroRecoveryCandidate(
        duplicate, selectedTank, 1010, hostile.guid, "core_attack_target"));

    PartySnapshot stale = snapshot;
    assert(!HasTankAggroRecoveryCandidate(
        stale, selectedTank, 1251, hostile.guid, "core_attack_target"));
    PartySnapshot incomplete = snapshot;
    incomplete.hostilesComplete = false;
    assert(!HasTankAggroRecoveryCandidate(
        incomplete, selectedTank, 1010, hostile.guid, "core_attack_target"));
    PartySnapshot ccProtected = snapshot;
    ccProtected.hostiles[0].crowdControlProtected = true;
    assert(!HasTankAggroRecoveryCandidate(
        ccProtected, selectedTank, 1010, hostile.guid, "core_attack_target"));

    // F59b multi-hostile isolation: preserve independent healer/DPS peel
    // candidates, but do not steal a Main Tank target, break CC, or issue a
    // redundant retarget for the hostile the Tank is already fighting.
    HostileSnapshot healerAdd;
    ConfigureThreat(healerAdd, healer.guid, 100.0f, tank.guid, 50.0f, true);
    healerAdd.guid = 9101;
    HostileSnapshot damageAdd;
    ConfigureThreat(damageAdd, damage.guid, 100.0f, tank.guid, 50.0f, true);
    damageAdd.guid = 9102;
    HostileSnapshot mainTankAdd;
    ConfigureThreat(mainTankAdd, mainTank.guid, 100.0f, tank.guid, 50.0f, true);
    mainTankAdd.guid = 9103;
    HostileSnapshot controlledAdd;
    ConfigureThreat(controlledAdd, healer.guid, 100.0f, tank.guid, 50.0f, true);
    controlledAdd.guid = 9104;
    controlledAdd.crowdControlProtected = true;
    HostileSnapshot tankEngagedAdd;
    ConfigureThreat(tankEngagedAdd, healer.guid, 100.0f, tank.guid, 50.0f, true);
    tankEngagedAdd.guid = 9105;

    PartySnapshot multiHostile = snapshot;
    multiHostile.hostiles = {
        damageAdd, mainTankAdd, controlledAdd, healerAdd, tankEngagedAdd
    };
    PartyMemberSnapshot tankWithCurrentTarget = selectedTank;
    tankWithCurrentTarget.victimGuid = tankEngagedAdd.guid;
    DecisionContext multiHostileContext(
        multiHostile, tankWithCurrentTarget, coordinator, 1010);
    std::vector<ActionCandidate> multiHostileCandidates;
    trigger.CollectCandidates(multiHostileContext, multiHostileCandidates);
    assert(multiHostileCandidates.size() == 2);
    ActionCandidate const* healerAddCandidate =
        FindTankThreatCandidate(multiHostileCandidates, healerAdd.guid);
    ActionCandidate const* damageAddCandidate =
        FindTankThreatCandidate(multiHostileCandidates, damageAdd.guid);
    assert(healerAddCandidate && damageAddCandidate);
    assert(healerAddCandidate->basePriority == 400.0f);
    assert(damageAddCandidate->basePriority == 340.0f);
    assert(healerAddCandidate->actionName == "core_select_hostile_target");
    assert(damageAddCandidate->actionName == "core_select_hostile_target");
    assert(!FindTankThreatCandidate(multiHostileCandidates, mainTankAdd.guid));
    assert(!FindTankThreatCandidate(multiHostileCandidates, controlledAdd.guid));
    assert(!FindTankThreatCandidate(multiHostileCandidates, tankEngagedAdd.guid));

    // Ambiguous duplicate hostile identities invalidate recovery rather than
    // allowing one of the duplicate rows to win by iteration order.
    PartySnapshot duplicateHostileIdentity = snapshot;
    duplicateHostileIdentity.hostiles = {healerAdd, healerAdd};
    assert(!HasTankAggroRecoveryCandidate(
        duplicateHostileIdentity, selectedTank, 1010,
        healerAdd.guid, "core_attack_target"));

    // Once the bot is already attacking this hostile, Core's auto-attack owns
    // subsequent threat generation; don't issue a redundant Attack request.
    PartyMemberSnapshot alreadyAttacking = selectedTank;
    alreadyAttacking.victimGuid = hostile.guid;
    snapshot.members[0] = alreadyAttacking;
    assert(!HasTankAggroRecoveryCandidate(
        snapshot, alreadyAttacking, 1010, hostile.guid, "core_attack_target"));

    PartyMemberSnapshot nonTank = tank;
    nonTank.roleId = static_cast<std::uint8_t>(PartyRole::RangedDamage);
    DecisionContext nonTankContext(snapshot, nonTank, coordinator, 1010);
    assert(!trigger.IsActive(nonTankContext));
}

void TestActionThreatImpactContractDefaultsUnknownAndValidatesCompleteness() {
    Fixture f;
    TestAction action("damage");
    action.returnDefaultUnknown = true;
    ActionCandidate candidate = Candidate("damage", 10.0f, ActionChannel::GlobalCooldown);

    ThreatImpactEstimate unknown = action.EstimateThreatImpact(f.context, candidate);
    assert(unknown.completeness == ThreatImpactCompleteness::Unknown);
    assert(unknown.snapshotEpoch == f.snapshot.epoch);
    assert(unknown.reason == "action_threat_impact_not_implemented");
    assert(IsWellFormedThreatImpactEstimate(unknown));
    assert(IsThreatImpactEstimateForSnapshot(unknown, f.snapshot.epoch));
    assert(!IsThreatImpactEstimateForSnapshot(unknown, f.snapshot.epoch + 1));
    assert(!IsThreatImpactEstimateForSnapshot(unknown, 0));
    ThreatImpactEstimate noThreat;
    noThreat.completeness = ThreatImpactCompleteness::NoThreat;
    noThreat.snapshotEpoch = f.snapshot.epoch;
    assert(IsWellFormedThreatImpactEstimate(noThreat));
    assert(IsThreatImpactEstimateForSnapshot(noThreat, f.snapshot.epoch));
    noThreat.impacts.push_back(ThreatImpactEntry());
    assert(!IsWellFormedThreatImpactEstimate(noThreat));

    ThreatImpactEstimate complete;
    complete.completeness = ThreatImpactCompleteness::Complete;
    complete.snapshotEpoch = f.snapshot.epoch;
    assert(!IsWellFormedThreatImpactEstimate(complete));
    complete.reservationDurationMs = 1000;
    ThreatImpactEntry impact;
    impact.threatOwnerGuid = f.bot.guid;
    impact.hostileGuid = 9001;
    impact.threatPoints = 12.5f;
    impact.source = ThreatImpactSource::DirectHealAssist;
    impact.bound = ThreatImpactBound::UpperBound;
    complete.impacts.push_back(impact);
    assert(IsWellFormedThreatImpactEstimate(complete));
    assert(IsThreatImpactEstimateForSnapshot(complete, f.snapshot.epoch));
    complete.reservationDurationMs = 0;
    assert(!IsWellFormedThreatImpactEstimate(complete));
    complete.reservationDurationMs = 0x80000000u;
    assert(!IsWellFormedThreatImpactEstimate(complete));
    complete.reservationDurationMs = 1000;

    complete.impacts[0].source = ThreatImpactSource::PeriodicDamage;
    assert(IsWellFormedThreatImpactEstimate(complete));
    complete.impacts[0].source = ThreatImpactSource::PeriodicPowerAssist;
    assert(IsWellFormedThreatImpactEstimate(complete));
    complete.impacts[0].source = ThreatImpactSource::PeriodicManaLeech;
    assert(IsWellFormedThreatImpactEstimate(complete));
    complete.impacts[0].source = ThreatImpactSource::FlatSpellThreat;
    assert(IsWellFormedThreatImpactEstimate(complete));

    complete.impacts[0].threatPoints = std::nanf("");
    assert(!IsWellFormedThreatImpactEstimate(complete));
    complete.impacts[0].threatPoints = 12.5f;
    complete.impacts[0].source = static_cast<ThreatImpactSource>(255);
    assert(!IsWellFormedThreatImpactEstimate(complete));
    complete.impacts[0].source = ThreatImpactSource::DirectHealAssist;
    complete.impacts[0].bound = static_cast<ThreatImpactBound>(255);
    assert(!IsWellFormedThreatImpactEstimate(complete));

    ThreatImpactEstimate missingReason = unknown;
    missingReason.reason.clear();
    assert(!IsWellFormedThreatImpactEstimate(missingReason));
    ThreatImpactEstimate missingEpoch = unknown;
    missingEpoch.snapshotEpoch = 0;
    assert(!IsWellFormedThreatImpactEstimate(missingEpoch));
}

ThreatImpactEstimate MakeThreatEstimate(std::uint32_t epoch, Guid threatOwnerGuid,
                                             Guid hostileGuid, float threatPoints,
                                             std::uint32_t reservationDurationMs = 1000) {
    ThreatImpactEstimate estimate;
    estimate.completeness = ThreatImpactCompleteness::Complete;
    estimate.snapshotEpoch = epoch;
    estimate.reservationDurationMs = reservationDurationMs;
    estimate.reason = "test_complete_threat_estimate";
    ThreatImpactEntry impact;
    impact.threatOwnerGuid = threatOwnerGuid;
    impact.hostileGuid = hostileGuid;
    impact.threatPoints = threatPoints;
    impact.source = ThreatImpactSource::DirectDamage;
    impact.bound = ThreatImpactBound::UpperBound;
    estimate.impacts.push_back(impact);
    return estimate;
}

void TestThreatImpactBudgetUsesFanoutAndReservations() {
    PartySnapshot snapshot;
    snapshot.epoch = 90;
    snapshot.capturedAtMs = 1000;
    PartyMemberSnapshot tank, dps;
    ConfigureMember(tank, 101, PartyRole::Tank, 100, 100, true);
    ConfigureMember(dps, 202, PartyRole::RangedDamage, 100, 100);
    snapshot.members = {tank, dps};

    HostileSnapshot first, second;
    ConfigureThreat(first, tank.guid, 100.0f, dps.guid, 90.0f, true);
    first.guid = 9001;
    ConfigureThreat(second, tank.guid, 100.0f, dps.guid, 95.0f, false);
    second.guid = 9002;
    snapshot.hostiles = {first, second};

    PartyCoordinator coordinator;
    ThreatImpactEstimate fanout;
    fanout.completeness = ThreatImpactCompleteness::Complete;
    fanout.snapshotEpoch = snapshot.epoch;
    fanout.reservationDurationMs = 1000;
    fanout.reason = "multi_hostile_fanout";
    ThreatImpactEntry firstPart;
    firstPart.threatOwnerGuid = dps.guid;
    firstPart.hostileGuid = first.guid;
    firstPart.threatPoints = 9.0f;
    ThreatImpactEntry secondPart = firstPart;
    secondPart.threatPoints = 8.0f;
    ThreatImpactEntry secondHostile = firstPart;
    secondHostile.hostileGuid = second.guid;
    secondHostile.threatPoints = 20.0f;
    fanout.impacts = {firstPart, secondPart, secondHostile};

    ThreatImpactTotals localSelected;
    ThreatImpactBudgetResult safe = AssessThreatImpactBudget(
        snapshot, fanout, coordinator, 1000, 250, &localSelected);
    assert(safe.status == ThreatImpactBudgetStatus::Safe);
    assert(std::fabs(localSelected[ThreatImpactKey(first.guid, dps.guid)] - 17.0) < 0.0001);
    assert(std::fabs(localSelected[ThreatImpactKey(second.guid, dps.guid)] - 20.0) < 0.0001);

    ThreatImpactEstimate competing = MakeThreatEstimate(snapshot.epoch, dps.guid, first.guid, 4.0f);
    ThreatImpactBudgetResult localConflict = AssessThreatImpactBudget(
        snapshot, competing, coordinator, 1000, 250, &localSelected);
    assert(localConflict.status == ThreatImpactBudgetStatus::Exceeded);
    assert(localConflict.reason == "projected_threat_exceeds_core_headroom");

    ThreatReservation inFlight;
    inFlight.ownerGuid = 303;
    inFlight.threatOwnerGuid = dps.guid;
    inFlight.hostileGuid = first.guid;
    inFlight.actionId = coordinator.NextThreatActionId();
    inFlight.threatPoints = 3.0f;
    inFlight.expiresAtMs = 1500;
    assert(coordinator.TryReserveThreatImpact(inFlight, 1000));
    ThreatImpactEstimate overReserved = MakeThreatEstimate(snapshot.epoch, dps.guid, first.guid, 18.0f);
    ThreatImpactBudgetResult reservationConflict = AssessThreatImpactBudget(
        snapshot, overReserved, coordinator, 1000, 250, nullptr);
    assert(reservationConflict.status == ThreatImpactBudgetStatus::Exceeded);
    assert(std::fabs(reservationConflict.alreadyReserved - 3.0f) < 0.0001f);
    assert(std::fabs(reservationConflict.projectedThreat - 21.0) < 0.0001);
}

void TestF66iCoreDamageUpperBoundUsesThreatBudgetAndInFlightReservations()
{
    PartySnapshot snapshot;
    snapshot.epoch = 166;
    snapshot.capturedAtMs = 1000;

    PartyMemberSnapshot tank, dps;
    ConfigureMember(tank, 1101, PartyRole::Tank, 100, 100, true);
    ConfigureMember(dps, 1202, PartyRole::RangedDamage, 100, 100);
    snapshot.members = {tank, dps};

    HostileSnapshot hostile;
    ConfigureThreat(hostile, tank.guid, 100.0f, dps.guid, 80.0f, false);
    hostile.guid = 66001;
    snapshot.hostiles = {hostile};

    // Mirrors F66h's Core estimate shape: direct damage and flat SpellThreat
    // stay separate rows, both marked UpperBound for the same recipient pair.
    ThreatImpactEstimate estimate;
    estimate.completeness = ThreatImpactCompleteness::Complete;
    estimate.snapshotEpoch = snapshot.epoch;
    estimate.reservationDurationMs = 15000;
    estimate.reason = "f66i_core_damage_and_flat_threat_upper_bound";
    ThreatImpactEntry direct;
    direct.threatOwnerGuid = dps.guid;
    direct.hostileGuid = hostile.guid;
    direct.threatPoints = 24.0f;
    direct.source = ThreatImpactSource::DirectDamage;
    direct.bound = ThreatImpactBound::UpperBound;
    ThreatImpactEntry flat = direct;
    flat.threatPoints = 6.0f;
    flat.source = ThreatImpactSource::FlatSpellThreat;
    estimate.impacts = {direct, flat};

    assert(IsWellFormedThreatImpactEstimate(estimate));
    assert(estimate.impacts[0].bound == ThreatImpactBound::UpperBound);
    assert(estimate.impacts[1].bound == ThreatImpactBound::UpperBound);

    PartyCoordinator coordinator;
    ThreatImpactBudgetResult initial = AssessThreatImpactBudget(
        snapshot, estimate, coordinator, 1000, 250, nullptr);
    // Ranged threshold is 130, Tank threat is 100, and the DPS has 80;
    // the exact headroom is 50, so this 30-point upper bound is admissible.
    assert(initial.status == ThreatImpactBudgetStatus::Safe);
    assert(initial.hostileGuid == hostile.guid);
    assert(initial.threatOwnerGuid == dps.guid);
    assert(std::fabs(initial.rawHeadroom - 50.0f) < 0.0001f);
    assert(std::fabs(initial.candidateThreat - 30.0) < 0.0001);

    ThreatReservation own;
    own.ownerGuid = dps.guid;
    own.threatOwnerGuid = dps.guid;
    own.hostileGuid = hostile.guid;
    own.actionId = coordinator.NextThreatActionId();
    own.threatPoints = 30.0f;
    own.expiresAtMs = 16000;
    assert(own.actionId);
    assert(coordinator.TryReserveThreatImpact(own, 1000));

    ThreatReservation competing;
    competing.ownerGuid = 1303;
    competing.threatOwnerGuid = dps.guid;
    competing.hostileGuid = hostile.guid;
    competing.actionId = coordinator.NextThreatActionId();
    competing.threatPoints = 10.0f;
    competing.expiresAtMs = 16000;
    assert(competing.actionId && competing.actionId != own.actionId);
    assert(coordinator.TryReserveThreatImpact(competing, 1000));
    assert(std::fabs(coordinator.GetReservedThreatImpact(
        hostile.guid, dps.guid, 0, 1000) - 40.0f) < 0.0001f);

    // Rechecking after prepare excludes only this action's 30-point hold.
    // The other action's 10 points remain, so 30 + 10 <= 50 is still safe.
    ThreatImpactBudgetResult selfExcluded = AssessThreatImpactBudget(
        snapshot, estimate, coordinator, 1000, 250, nullptr, own.actionId);
    assert(selfExcluded.status == ThreatImpactBudgetStatus::Safe);
    assert(std::fabs(selfExcluded.alreadyReserved - 10.0f) < 0.0001f);
    assert(std::fabs(selfExcluded.projectedThreat - 40.0) < 0.0001);

    // The default path counts both reservations. It must fail closed rather
    // than silently treating a stale/unknown action ID as this action's hold.
    ThreatImpactBudgetResult doubleCountVisible = AssessThreatImpactBudget(
        snapshot, estimate, coordinator, 1000, 250, nullptr);
    assert(doubleCountVisible.status == ThreatImpactBudgetStatus::Exceeded);
    assert(std::fabs(doubleCountVisible.alreadyReserved - 40.0f) < 0.0001f);
    assert(std::fabs(doubleCountVisible.projectedThreat - 70.0) < 0.0001);

    // The exact excluded action ID cannot hide another owner's reservation.
    ThreatImpactBudgetResult wrongOwnerExcluded = AssessThreatImpactBudget(
        snapshot, estimate, coordinator, 1000, 250, nullptr,
        competing.actionId);
    assert(wrongOwnerExcluded.status == ThreatImpactBudgetStatus::Exceeded);
    assert(std::fabs(wrongOwnerExcluded.alreadyReserved - 30.0f) < 0.0001f);
    assert(std::fabs(wrongOwnerExcluded.projectedThreat - 60.0) < 0.0001);

    coordinator.ReleaseThreatAction(own.actionId, own.ownerGuid);
    assert(std::fabs(coordinator.GetReservedThreatImpact(
        hostile.guid, dps.guid, 0, 1000) - 10.0f) < 0.0001f);
    coordinator.ReleaseThreatAction(competing.actionId, competing.ownerGuid);
    assert(coordinator.GetThreatReservationCount() == 0u);
    ThreatImpactBudgetResult afterRelease = AssessThreatImpactBudget(
        snapshot, estimate, coordinator, 1000, 250, nullptr);
    assert(afterRelease.status == ThreatImpactBudgetStatus::Safe);

    ThreatImpactEstimate stale = estimate;
    stale.snapshotEpoch = snapshot.epoch - 1u;
    ThreatImpactBudgetResult staleResult = AssessThreatImpactBudget(
        snapshot, stale, coordinator, 1000, 250, nullptr);
    assert(staleResult.status == ThreatImpactBudgetStatus::Unknown);
    assert(staleResult.reason == "threat_impact_estimate_invalid_or_stale");
}

void TestThreatImpactBudgetUnknownAndCurrentVictimCases() {
    PartySnapshot snapshot;
    snapshot.epoch = 91;
    snapshot.capturedAtMs = 1000;
    PartyMemberSnapshot tank, dps;
    ConfigureMember(tank, 101, PartyRole::Tank, 100, 100, true);
    ConfigureMember(dps, 202, PartyRole::RangedDamage, 100, 100);
    snapshot.members = {tank, dps};
    HostileSnapshot hostile;
    ConfigureThreat(hostile, tank.guid, 100.0f, dps.guid, 90.0f, true);
    snapshot.hostiles = {hostile};
    PartyCoordinator coordinator;

    ThreatImpactEstimate unknown;
    unknown.snapshotEpoch = snapshot.epoch;
    unknown.reason = "periodic_and_flat_threat_not_enumerated";
    ThreatImpactBudgetResult unknownResult = AssessThreatImpactBudget(
        snapshot, unknown, coordinator, 1000, 250, nullptr);
    assert(unknownResult.status == ThreatImpactBudgetStatus::Unknown);
    assert(unknownResult.reason == "threat_impact_estimate_unknown");

    ThreatImpactEstimate petImpact = MakeThreatEstimate(snapshot.epoch, 999, hostile.guid, 5.0f);
    ThreatImpactBudgetResult missingPetSnapshot = AssessThreatImpactBudget(
        snapshot, petImpact, coordinator, 1000, 250, nullptr);
    assert(missingPetSnapshot.status == ThreatImpactBudgetStatus::Unknown);
    assert(missingPetSnapshot.reason == "threat_budget_snapshot_unknown");

    // Pet GUID remains the actual threat owner. The Player owner is an
    // identity/cleanup relationship, not a replacement threat recipient.
    PartyCompanionSnapshot pet;
    pet.guid = 999;
    pet.ownerGuid = dps.guid;
    pet.online = true;
    pet.alive = true;
    pet.mapId = snapshot.mapId;
    pet.instanceId = snapshot.instanceId;
    snapshot.companions.push_back(pet);
    ThreatEntrySnapshot petThreat;
    petThreat.unitGuid = pet.guid;
    petThreat.threat = 30.0f;
    petThreat.online = true;
    petThreat.accessible = true;
    petThreat.meleeReachable = false;
    snapshot.hostiles[0].threat.push_back(petThreat);

    ThreatBudgetAssessment petBudget =
        AssessThreatBudget(snapshot, hostile.guid, pet.guid, 1000, 250);
    assert(petBudget.status == ThreatBudgetStatus::BudgetAvailable);
    assert(std::fabs(petBudget.thresholdMultiplier - 1.3f) < 0.0001f);
    assert(std::fabs(petBudget.memberThreat - 30.0f) < 0.0001f);
    assert(std::fabs(petBudget.rawHeadroom - 100.0f) < 0.0001f);

    ThreatImpactBudgetResult petImpactSafe = AssessThreatImpactBudget(
        snapshot, petImpact, coordinator, 1000, 250, nullptr);
    assert(petImpactSafe.status == ThreatImpactBudgetStatus::Safe);
    assert(petImpactSafe.threatOwnerGuid == pet.guid);

    PartySnapshot duplicatePet = snapshot;
    duplicatePet.companions.push_back(pet);
    assert(AssessThreatBudget(duplicatePet, hostile.guid, pet.guid, 1000, 250)
        .unknownReason == ThreatBudgetUnknownReason::MissingOrDuplicateCompanion);

    PartySnapshot missingPetOwner = snapshot;
    missingPetOwner.members = {tank};
    assert(AssessThreatBudget(missingPetOwner, hostile.guid, pet.guid, 1000, 250)
        .unknownReason == ThreatBudgetUnknownReason::MissingOrDuplicateCompanionOwner);

    PartySnapshot offlinePet = snapshot;
    offlinePet.companions[0].online = false;
    assert(AssessThreatBudget(offlinePet, hostile.guid, pet.guid, 1000, 250)
        .unknownReason == ThreatBudgetUnknownReason::CompanionNotOnlineOrAlive);

    PartySnapshot petVictimSnapshot = snapshot;
    petVictimSnapshot.hostiles[0].victimGuid = pet.guid;
    assert(AssessThreatBudget(petVictimSnapshot, hostile.guid, pet.guid, 1000, 250)
        .status == ThreatBudgetStatus::CurrentVictim);

    ThreatImpactEstimate tankImpact = MakeThreatEstimate(snapshot.epoch, tank.guid, hostile.guid, 500.0f);
    ThreatImpactBudgetResult currentVictim = AssessThreatImpactBudget(
        snapshot, tankImpact, coordinator, 1000, 250, nullptr);
    assert(currentVictim.status == ThreatImpactBudgetStatus::Safe);
    assert(currentVictim.reason == "projected_threat_within_core_headroom");

    ThreatImpactEstimate noThreat;
    noThreat.completeness = ThreatImpactCompleteness::NoThreat;
    noThreat.snapshotEpoch = snapshot.epoch;
    noThreat.reason = "movement_action_has_no_threat";
    assert(AssessThreatImpactBudget(snapshot, noThreat, coordinator, 1000, 250, nullptr).status ==
           ThreatImpactBudgetStatus::Safe);

    ThreatImpactEstimate stale = MakeThreatEstimate(snapshot.epoch + 1, dps.guid, hostile.guid, 5.0f);
    assert(AssessThreatImpactBudget(snapshot, stale, coordinator, 1000, 250, nullptr).status ==
           ThreatImpactBudgetStatus::Unknown);
}

void PrepareEngineThreatFixture(Fixture& f) {
    f.snapshot.capturedAtMs = 1000;
    PartyMemberSnapshot tank;
    ConfigureMember(tank, 101, PartyRole::Tank, 100, 100, true);
    ConfigureMember(f.bot, 202, PartyRole::RangedDamage, 100, 100);
    f.snapshot.members = {tank, f.bot};
    HostileSnapshot hostile;
    ConfigureThreat(hostile, tank.guid, 100.0f, f.bot.guid, 90.0f, true);
    f.snapshot.hostiles = {hostile};
}

void TestEngineThreatBudgetPetRecipientReservation() {
    Fixture f;
    f.snapshot.capturedAtMs = 1000;
    f.bot.guid = 11;
    f.bot.online = true;
    f.bot.alive = true;

    PartyMemberSnapshot tank;
    ConfigureMember(tank, 22, PartyRole::Tank, 100, 100, true);
    f.snapshot.members = {f.bot, tank};

    PartyCompanionSnapshot pet;
    pet.guid = 33;
    pet.ownerGuid = f.bot.guid;
    pet.online = true;
    pet.alive = true;
    pet.mapId = f.snapshot.mapId;
    pet.instanceId = f.snapshot.instanceId;
    f.snapshot.companions = {pet};

    HostileSnapshot hostile;
    ConfigureThreat(hostile, tank.guid, 100.0f, pet.guid, 30.0f, false);
    f.snapshot.hostiles = {hostile};

    auto action = std::make_shared<TestAction>("pet_damage");
    action->useThreatImpact = true;
    action->threatImpact = MakeThreatEstimate(
        f.snapshot.epoch, pet.guid, hostile.guid, 10.0f);
    PartyBotEngine::PartyBotEngine engine;
    assert(engine.RegisterAction(action));
    auto trigger = std::make_shared<TestTrigger>("pet_damage_trigger");
    trigger->generated.push_back(Candidate("pet_damage", 10.0f, ActionChannel::GlobalCooldown));
    auto strategy = std::make_shared<Strategy>("pet_damage_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport report = engine.Evaluate(f.context);
    assert(report.selectedIndices.size() == 1);
    assert(report.candidates[0].status == CandidateStatus::Selected);
    engine.ExecuteSelected(f.context, report);
    assert(report.candidates[0].status == CandidateStatus::Executed);
    assert(std::fabs(f.coordinator.GetReservedThreatImpact(
        hostile.guid, pet.guid, 0, 1000) - 10.0f) < 0.0001f);
    assert(f.coordinator.GetReservedThreatImpact(
        hostile.guid, f.bot.guid, 0, 1000) == 0.0f);

    f.coordinator.ReleaseOwner(f.bot.guid);
    assert(f.coordinator.GetReservedThreatImpact(
        hostile.guid, pet.guid, 0, 1000) == 0.0f);
}

void TestEngineThreatBudgetSelectionAndExecutionReservations() {
    Fixture f;
    PrepareEngineThreatFixture(f);
    CaptureReservationTraceSink traceSink;
    f.context.reservationTrace = &traceSink;
    PartyBotEngine::PartyBotEngine engine;
    std::shared_ptr<TestAction> action = std::make_shared<TestAction>("damage");
    action->useThreatImpact = true;
    action->threatImpact = MakeThreatEstimate(f.snapshot.epoch, f.bot.guid, 9001, 15.0f);
    assert(engine.RegisterAction(action));
    auto trigger = std::make_shared<TestTrigger>("threat_action");
    trigger->generated.push_back(Candidate("damage", 10.0f, ActionChannel::GlobalCooldown));
    auto strategy = std::make_shared<Strategy>("damage_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport report = engine.Evaluate(f.context);
    assert(report.selectedIndices.size() == 1);
    CandidateEvaluation& selected = report.candidates[report.selectedIndices.front()];
    assert(selected.status == CandidateStatus::Selected);
    engine.ExecuteSelected(f.context, report);
    assert(action->executeCount == 1);
    assert(selected.status == CandidateStatus::Executed);
    assert(selected.threatActionId != 0);
    assert(action->lastThreatActionId == selected.threatActionId);
    assert(selected.candidate.threatActionId == selected.threatActionId);
    assert(std::fabs(f.coordinator.GetReservedThreatImpact(9001, f.bot.guid, 0, 1000) - 15.0f) < 0.0001f);
    assert(traceSink.events.size() == 2);
    assert(traceSink.events[0].stage == ReservationTraceStage::Attempt);
    assert(traceSink.events[0].actionId == selected.threatActionId);
    assert(traceSink.events[0].ownerGuid == f.bot.guid);
    assert(traceSink.events[0].threatOwnerGuid == f.bot.guid);
    assert(traceSink.events[0].hostileGuid == 9001);
    assert(std::fabs(traceSink.events[0].threatPoints - 15.0f) < 0.0001f);
    assert(traceSink.events[1].stage == ReservationTraceStage::Result);
    assert(traceSink.events[1].accepted);
    assert(traceSink.events[1].reason == std::string("coordinator_accepted"));

    f.coordinator.ReleaseThreatAction(selected.threatActionId);
    assert(f.coordinator.GetReservedThreatImpact(9001, f.bot.guid, 0, 1000) == 0.0f);
}

void TestEngineThreatBudgetRejectsUnknownAndOverBudgetCandidates() {
    Fixture f;
    PrepareEngineThreatFixture(f);
    PartyBotEngine::PartyBotEngine engine;
    std::shared_ptr<TestAction> unknown = std::make_shared<TestAction>("unknown");
    unknown->useThreatImpact = true;
    unknown->threatImpact.snapshotEpoch = f.snapshot.epoch;
    unknown->threatImpact.reason = "action_has_unmodelled_threat_sources";
    std::shared_ptr<TestAction> overBudget = std::make_shared<TestAction>("over_budget");
    overBudget->useThreatImpact = true;
    overBudget->threatImpact = MakeThreatEstimate(f.snapshot.epoch, f.bot.guid, 9001, 15.0f);
    assert(engine.RegisterAction(unknown));
    assert(engine.RegisterAction(overBudget));

    ThreatReservation existing;
    existing.ownerGuid = 303;
    existing.threatOwnerGuid = f.bot.guid;
    existing.hostileGuid = 9001;
    existing.actionId = f.coordinator.NextThreatActionId();
    existing.threatPoints = 6.0f;
    existing.expiresAtMs = 1500;
    assert(f.coordinator.TryReserveThreatImpact(existing, 1000));

    auto trigger = std::make_shared<TestTrigger>("unsafe_threat_actions");
    trigger->generated.push_back(Candidate("unknown", 20.0f, ActionChannel::Utility));
    trigger->generated.push_back(Candidate("over_budget", 10.0f, ActionChannel::Movement));
    auto strategy = std::make_shared<Strategy>("damage_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport report = engine.Evaluate(f.context);
    assert(report.selectedIndices.empty());
    assert(report.candidates[0].status == CandidateStatus::RejectedThreatUnknown);
    assert(report.candidates[1].status == CandidateStatus::RejectedThreatBudget);
    assert(unknown->executeCount == 0 && overBudget->executeCount == 0);
}

void TestEngineReleasesThreatReservationWhenExecutionFails() {
    Fixture f;
    PrepareEngineThreatFixture(f);
    CaptureReservationTraceSink traceSink;
    f.context.reservationTrace = &traceSink;
    PartyBotEngine::PartyBotEngine engine;
    std::shared_ptr<TestAction> action = std::make_shared<TestAction>("failing_damage");
    action->useThreatImpact = true;
    action->threatImpact = MakeThreatEstimate(f.snapshot.epoch, f.bot.guid, 9001, 15.0f);
    action->result = ActionResult::Failed;
    assert(engine.RegisterAction(action));
    auto trigger = std::make_shared<TestTrigger>("failing_threat_action");
    trigger->generated.push_back(Candidate("failing_damage", 10.0f, ActionChannel::GlobalCooldown));
    auto strategy = std::make_shared<Strategy>("damage_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport report = engine.Evaluate(f.context);
    assert(report.selectedIndices.size() == 1);
    engine.ExecuteSelected(f.context, report);
    CandidateEvaluation const& evaluation = report.candidates[report.selectedIndices.front()];
    assert(evaluation.status == CandidateStatus::ExecutionFailed);
    assert(action->executeCount == 1);
    assert(f.coordinator.GetThreatReservationCount() == 0);
    assert(f.coordinator.GetReservedThreatImpact(9001, f.bot.guid, 0, 1000) == 0.0f);
    assert(traceSink.events.size() == 3);
    assert(traceSink.events[0].stage == ReservationTraceStage::Attempt);
    assert(traceSink.events[1].stage == ReservationTraceStage::Result);
    assert(traceSink.events[1].accepted);
    assert(traceSink.events[2].stage == ReservationTraceStage::Release);
    assert(traceSink.events[2].actionId == traceSink.events[0].actionId);
    assert(traceSink.events[2].reservationRows == 1);
    assert(traceSink.events[2].reason == std::string("action_execution_failed"));
}

void TestEngineRevalidatesReservationsImmediatelyBeforeExecution() {
    Fixture f;
    PrepareEngineThreatFixture(f);
    CaptureReservationTraceSink traceSink;
    f.context.reservationTrace = &traceSink;
    PartyBotEngine::PartyBotEngine engine;
    std::shared_ptr<TestAction> action = std::make_shared<TestAction>("revalidated_damage");
    action->useThreatImpact = true;
    action->threatImpact = MakeThreatEstimate(f.snapshot.epoch, f.bot.guid, 9001, 15.0f);
    assert(engine.RegisterAction(action));

    auto trigger = std::make_shared<TestTrigger>("revalidate_before_execute");
    trigger->generated.push_back(Candidate("revalidated_damage", 10.0f, ActionChannel::GlobalCooldown));
    auto strategy = std::make_shared<Strategy>("damage_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport report = engine.Evaluate(f.context);
    assert(report.selectedIndices.size() == 1);
    assert(report.candidates[report.selectedIndices[0]].status == CandidateStatus::Selected);

    // Another bot reserves six points after our decision but before dispatch.
    ThreatReservation racing;
    racing.ownerGuid = 303;
    racing.threatOwnerGuid = f.bot.guid;
    racing.hostileGuid = 9001;
    racing.actionId = f.coordinator.NextThreatActionId();
    racing.threatPoints = 6.0f;
    racing.expiresAtMs = 1500;
    assert(f.coordinator.TryReserveThreatImpact(racing, 1000));

    engine.ExecuteSelected(f.context, report);
    CandidateEvaluation const& result = report.candidates[report.selectedIndices[0]];
    assert(result.status == CandidateStatus::ExecutionFailed);
    assert(result.reason == "projected_threat_exceeds_core_headroom");
    assert(result.threatActionId == 0);
    assert(action->executeCount == 0);
    assert(f.coordinator.GetThreatReservationCount() == 1);
    assert(std::fabs(f.coordinator.GetReservedThreatImpact(9001, f.bot.guid, 0, 1000) - 6.0f) <
           0.0001f);
    assert(traceSink.events.size() == 1);
    assert(traceSink.events[0].stage == ReservationTraceStage::BudgetVeto);
    assert(traceSink.events[0].hostileGuid == 9001);
    assert(traceSink.events[0].threatOwnerGuid == f.bot.guid);
    assert(std::fabs(traceSink.events[0].alreadyReserved - 6.0f) < 0.0001f);
    assert(traceSink.events[0].reason == std::string("projected_threat_exceeds_core_headroom"));
    assert(result.actionId != 0);
    assert(traceSink.actionEvents.size() == 1);
    assert(traceSink.actionEvents[0].stage == EngineActionTraceStage::Result);
    assert(traceSink.actionEvents[0].actionId == result.actionId);
    assert(!traceSink.actionEvents[0].attempted);
    assert(traceSink.actionEvents[0].result == ActionResult::Failed);
    assert(traceSink.actionEvents[0].reason ==
           std::string("projected_threat_exceeds_core_headroom"));
}

void TestEngineRollsBackPartialFanoutWhenReservationCapacityIsReached() {
    Fixture f;
    PrepareEngineThreatFixture(f);
    CaptureReservationTraceSink traceSink;
    f.context.reservationTrace = &traceSink;

    // Leave exactly one slot. The action fans out to the current Tank and
    // the DPS bot; ordered insertion accepts one row, then must fail closed
    // and roll the first row back without deleting any other bot's reservation.
    for (std::uint32_t i = 0; i < 127; ++i) {
        ThreatReservation existing;
        existing.ownerGuid = 900;
        existing.threatOwnerGuid = 5000 + i;
        existing.hostileGuid = 6000 + i;
        existing.actionId = f.coordinator.NextThreatActionId();
        existing.threatPoints = 0.25f;
        existing.expiresAtMs = 2000;
        assert(existing.actionId);
        assert(f.coordinator.TryReserveThreatImpact(existing, 1000));
    }
    assert(f.coordinator.GetThreatReservationCount() == 127);

    PartyBotEngine::PartyBotEngine engine;
    auto resultListener = std::make_shared<CaptureActionResultListener>();
    assert(engine.AddActionResultListener(resultListener));
    std::shared_ptr<TestAction> action = std::make_shared<TestAction>("fanout_damage");
    action->useThreatImpact = true;
    action->threatImpact = MakeThreatEstimate(f.snapshot.epoch, f.bot.guid, 9001, 1.0f);
    ThreatImpactEntry tankImpact;
    tankImpact.threatOwnerGuid = 101; // The current victim is not an over-aggro challenger.
    tankImpact.hostileGuid = 9001;
    tankImpact.threatPoints = 1.0f;
    tankImpact.source = ThreatImpactSource::DirectDamage;
    tankImpact.bound = ThreatImpactBound::UpperBound;
    action->threatImpact.impacts.push_back(tankImpact);
    assert(engine.RegisterAction(action));

    auto trigger = std::make_shared<TestTrigger>("fanout_capacity");
    trigger->generated.push_back(Candidate("fanout_damage", 10.0f, ActionChannel::GlobalCooldown));
    auto strategy = std::make_shared<Strategy>("damage_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport report = engine.Evaluate(f.context);
    assert(report.selectedIndices.size() == 1);
    assert(report.candidates[report.selectedIndices[0]].status == CandidateStatus::Selected);

    engine.ExecuteSelected(f.context, report);
    CandidateEvaluation const& result = report.candidates[report.selectedIndices[0]];    assert(result.status == CandidateStatus::ExecutionFailed);
    assert(result.reason == "threat_reservation_failed");
    assert(result.threatActionId == 0);
    assert(action->executeCount == 0);
    assert(resultListener->events.size() == 1);
    assert(!resultListener->events[0].attempted);
    assert(resultListener->events[0].result == ActionResult::Failed);
    assert(resultListener->events[0].reason == "threat_reservation_failed");
    assert(resultListener->events[0].actionId == result.actionId);
    assert(f.coordinator.GetThreatReservationCount() == 127);
    assert(f.coordinator.GetReservedThreatImpact(9001, 101, 0, 1000) == 0.0f);
    assert(f.coordinator.GetReservedThreatImpact(9001, f.bot.guid, 0, 1000) == 0.0f);
    assert(traceSink.events.size() == 5);
    assert(traceSink.events[0].stage == ReservationTraceStage::Attempt);
    assert(traceSink.events[1].stage == ReservationTraceStage::Result);
    assert(traceSink.events[1].accepted);
    assert(traceSink.events[2].stage == ReservationTraceStage::Attempt);
    assert(traceSink.events[3].stage == ReservationTraceStage::Result);
    assert(!traceSink.events[3].accepted);
    assert(traceSink.events[3].reason == std::string("coordinator_rejected"));
    assert(traceSink.events[4].stage == ReservationTraceStage::Release);
    assert(traceSink.events[4].reservationRows == 1);
    assert(traceSink.events[4].reason == std::string("partial_acquire_rollback"));
}

void TestEngineThreatBudgetAccountsForHigherPriorityCandidates() {
    Fixture f;
    PrepareEngineThreatFixture(f);
    PartyBotEngine::PartyBotEngine engine;
    std::shared_ptr<TestAction> first = std::make_shared<TestAction>("first");
    std::shared_ptr<TestAction> second = std::make_shared<TestAction>("second");
    first->useThreatImpact = second->useThreatImpact = true;
    first->threatImpact = MakeThreatEstimate(f.snapshot.epoch, f.bot.guid, 9001, 12.0f);
    second->threatImpact = MakeThreatEstimate(f.snapshot.epoch, f.bot.guid, 9001, 12.0f);
    assert(engine.RegisterAction(first) && engine.RegisterAction(second));

    auto trigger = std::make_shared<TestTrigger>("simultaneous_channels");
    trigger->generated.push_back(Candidate("first", 20.0f, ActionChannel::Movement));
    trigger->generated.push_back(Candidate("second", 10.0f, ActionChannel::Utility));
    auto strategy = std::make_shared<Strategy>("damage_strategy");
    strategy->AddTrigger(trigger);
    engine.AddStrategy(strategy);

    DecisionReport report = engine.Evaluate(f.context);
    assert(report.selectedIndices.size() == 1);
    assert(report.candidates[report.selectedIndices.front()].candidate.actionName == "first");
    assert(report.candidates[1].status == CandidateStatus::RejectedThreatBudget);
}

void TestPendingDispatchAggregatesThreatImpactAcrossCandidates()
{
    Fixture f;
    PrepareEngineThreatFixture(f);
    PartyBotEngine::PartyBotEngine engine;
    auto higher = std::make_shared<TestAction>("pending_higher");
    auto lower = std::make_shared<TestAction>("pending_lower");
    higher->pendingLifetimeMs = 1000;
    lower->pendingLifetimeMs = 1000;
    higher->useThreatImpact = lower->useThreatImpact = true;
    higher->threatImpact = MakeThreatEstimate(
        f.snapshot.epoch, f.bot.guid, 9001, 12.0f);
    lower->threatImpact = MakeThreatEstimate(
        f.snapshot.epoch, f.bot.guid, 9001, 12.0f);
    higher->threatImpact.reservationDurationMs = 1000;
    lower->threatImpact.reservationDurationMs = 1000;
    assert(engine.RegisterAction(higher) && engine.RegisterAction(lower));

    ActionCandidate highCandidate = Candidate(
        "pending_higher", 20.0f, ActionChannel::Movement);
    ActionCandidate lowCandidate = Candidate(
        "pending_lower", 10.0f, ActionChannel::Utility);
    assert(engine.QueuePendingAction(f.context, highCandidate) ==
        PendingActionEnqueueResult::Queued);
    assert(engine.QueuePendingAction(f.context, lowCandidate) ==
        PendingActionEnqueueResult::Queued);

    PendingActionDispatchSummary const dispatch =
        engine.ExecutePendingActions(f.context);
    assert(dispatch.dequeued == 2);
    assert(dispatch.selected == 1 && dispatch.executed == 1);
    assert(dispatch.requeued == 1);
    assert(higher->executeCount == 1 && lower->executeCount == 0);
    assert(engine.GetPendingActionCount() == 1);

    DecisionContext expiredContext(
        f.snapshot, f.bot, f.coordinator, f.context.nowMs + 1000);
    PendingActionDispatchSummary const expired =
        engine.ExecutePendingActions(expiredContext);
    assert(expired.expired == 1);
    assert(engine.GetPendingActionCount() == 0);
}

void TestThreatBudgetCoreThresholdProjection() {
    PartySnapshot snapshot;
    snapshot.capturedAtMs = 1000;
    PartyMemberSnapshot tank, dps;
    ConfigureMember(tank, 101, PartyRole::Tank, 100, 100, true);
    ConfigureMember(dps, 202, PartyRole::RangedDamage, 100, 100);
    HostileSnapshot hostile;
    ConfigureThreat(hostile, tank.guid, 100.0f, dps.guid, 90.0f, true);
    snapshot.members = {tank, dps};
    snapshot.hostiles = {hostile};

    ThreatBudgetAssessment melee = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250);
    assert(melee.status == ThreatBudgetStatus::BudgetAvailable);
    assert(melee.unknownReason == ThreatBudgetUnknownReason::None);
    assert(melee.usesMeleeThreshold && melee.thresholdMultiplier == 1.1f);
    assert(melee.currentVictimThreat == 100.0f && melee.memberThreat == 90.0f);
    assert(std::fabs(melee.thresholdThreat - 110.0f) < 0.0001f);
    assert(std::fabs(melee.rawHeadroom - 20.0f) < 0.0001f);

    snapshot.hostiles[0].threat[1].meleeReachable = false;
    snapshot.hostiles[0].threat[1].accessible = false;
    snapshot.hostiles[0].threat[1].threat = 120.0f;
    ThreatBudgetAssessment ranged = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250);
    assert(ranged.status == ThreatBudgetStatus::BudgetAvailable);
    assert(!ranged.usesMeleeThreshold && ranged.thresholdMultiplier == 1.3f);
    assert(std::fabs(ranged.thresholdThreat - 130.0f) < 0.0001f);
    assert(std::fabs(ranged.rawHeadroom - 10.0f) < 0.0001f);
}
void TestThreatBudgetStrictCoreThresholdBoundaries() {
    PartySnapshot snapshot;
    snapshot.capturedAtMs = 1000;
    PartyMemberSnapshot tank, dps;
    ConfigureMember(tank, 301, PartyRole::Tank, 100, 100, true);
    ConfigureMember(dps, 302, PartyRole::RangedDamage, 100, 100);
    HostileSnapshot hostile;
    ConfigureThreat(hostile, tank.guid, 100.0f, dps.guid, 109.0f, true);
    snapshot.members = {tank, dps};
    snapshot.hostiles = {hostile};

    snapshot.hostiles[0].threat[1].threat = std::nextafter(110.0f, 0.0f);
    ThreatBudgetAssessment justBelowMelee = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250);
    assert(justBelowMelee.status == ThreatBudgetStatus::BudgetAvailable);
    assert(justBelowMelee.rawHeadroom > 0.0f);

    snapshot.hostiles[0].threat[1].threat = 110.0f;
    ThreatBudgetAssessment atMelee = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250);
    assert(atMelee.status == ThreatBudgetStatus::AtOrOverBudget);
    assert(atMelee.rawHeadroom == 0.0f);

    snapshot.hostiles[0].threat[1].threat = std::nextafter(110.0f, 200.0f);
    ThreatBudgetAssessment aboveMelee = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250);
    assert(aboveMelee.status == ThreatBudgetStatus::AtOrOverBudget);
    assert(aboveMelee.rawHeadroom < 0.0f);

    snapshot.hostiles[0].threat[1].meleeReachable = false;
    snapshot.hostiles[0].threat[1].threat = std::nextafter(130.0f, 0.0f);
    ThreatBudgetAssessment justBelowRanged = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250);
    assert(justBelowRanged.status == ThreatBudgetStatus::BudgetAvailable);
    snapshot.hostiles[0].threat[1].threat = 130.0f;
    ThreatBudgetAssessment atRanged = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250);
    assert(atRanged.status == ThreatBudgetStatus::AtOrOverBudget);
    assert(atRanged.rawHeadroom == 0.0f);
    snapshot.hostiles[0].threat[1].threat = std::nextafter(130.0f, 200.0f);
    assert(AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250).status ==
           ThreatBudgetStatus::AtOrOverBudget);
}

void TestThreatBudgetRejectsStaleSnapshotsAndHandlesClockWrap() {
    PartySnapshot snapshot;
    snapshot.capturedAtMs = 1000;
    PartyMemberSnapshot tank, dps;
    ConfigureMember(tank, 501, PartyRole::Tank, 100, 100, true);
    ConfigureMember(dps, 502, PartyRole::RangedDamage, 100, 100);
    HostileSnapshot hostile;
    ConfigureThreat(hostile, tank.guid, 100.0f, dps.guid, 50.0f, true);
    snapshot.members = {tank, dps};
    snapshot.hostiles = {hostile};

    ThreatBudgetAssessment stale = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1251, 250);
    assert(stale.status == ThreatBudgetStatus::Unknown);
    assert(stale.unknownReason == ThreatBudgetUnknownReason::StaleSnapshot);

    snapshot.capturedAtMs = 0xfffffff0u;
    ThreatBudgetAssessment wrappedFresh =
        AssessThreatBudget(snapshot, hostile.guid, dps.guid, 10u, 26u);
    assert(wrappedFresh.status == ThreatBudgetStatus::BudgetAvailable);
    ThreatBudgetAssessment wrappedStale =
        AssessThreatBudget(snapshot, hostile.guid, dps.guid, 11u, 26u);
    assert(wrappedStale.unknownReason == ThreatBudgetUnknownReason::StaleSnapshot);
}
void TestThreatBudgetUnknownAndCurrentVictimStates() {
    PartySnapshot snapshot;
    snapshot.capturedAtMs = 1000;
    PartyMemberSnapshot tank, dps;
    ConfigureMember(tank, 401, PartyRole::Tank, 100, 100, true);
    ConfigureMember(dps, 402, PartyRole::RangedDamage, 100, 100);
    HostileSnapshot hostile;
    ConfigureThreat(hostile, tank.guid, 100.0f, dps.guid, 50.0f, true);
    snapshot.members = {tank, dps};
    snapshot.hostiles = {hostile};

    ThreatBudgetAssessment current = AssessThreatBudget(snapshot, hostile.guid, tank.guid, 1000, 250);
    assert(current.status == ThreatBudgetStatus::CurrentVictim);
    assert(current.currentVictimGuid == tank.guid);

    snapshot.hostiles[0].victimGuid = 0;
    ThreatBudgetAssessment noVictim = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250);
    assert(noVictim.status == ThreatBudgetStatus::Unknown);
    assert(noVictim.unknownReason == ThreatBudgetUnknownReason::MissingCurrentVictim);
    snapshot.hostiles[0].victimGuid = tank.guid;

    snapshot.hostiles[0].threat.erase(snapshot.hostiles[0].threat.begin());
    ThreatBudgetAssessment missingVictim = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250);
    assert(missingVictim.unknownReason == ThreatBudgetUnknownReason::MissingOrDuplicateVictimThreat);
    ConfigureThreat(snapshot.hostiles[0], tank.guid, 100.0f, dps.guid, 50.0f, true);
    snapshot.hostiles[0].threat[1].online = false;
    ThreatBudgetAssessment offlineMember = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250);
    assert(offlineMember.unknownReason == ThreatBudgetUnknownReason::MemberThreatOffline);

    snapshot.hostiles[0].threat[1].online = true;
    snapshot.hostiles[0].threat[0].threat = std::nanf("");
    ThreatBudgetAssessment invalidVictim = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250);
    assert(invalidVictim.unknownReason == ThreatBudgetUnknownReason::InvalidVictimThreat);

    snapshot.hostiles[0].threat[0].threat = 100.0f;
    snapshot.members[1].alive = false;
    ThreatBudgetAssessment deadMember = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250);
    assert(deadMember.unknownReason == ThreatBudgetUnknownReason::MemberNotOnlineOrAlive);
    snapshot.members[1].alive = true;
    snapshot.hostiles[0].alive = false;
    ThreatBudgetAssessment deadHostile = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250);
    assert(deadHostile.unknownReason == ThreatBudgetUnknownReason::HostileNotAlive);

    snapshot.hostiles[0].alive = true;
    ConfigureThreat(snapshot.hostiles[0], tank.guid,
                    std::numeric_limits<float>::max(), dps.guid, 50.0f, true);
    ThreatBudgetAssessment overflow = AssessThreatBudget(snapshot, hostile.guid, dps.guid, 1000, 250);
    assert(overflow.status == ThreatBudgetStatus::Unknown);
    assert(overflow.unknownReason == ThreatBudgetUnknownReason::InvalidBudgetProjection);
}

void TestEncounterLifecycleStartSettleAndSequence()
{
    PartyCoordinator coordinator;
    PartySnapshot snapshot;
    snapshot.groupId = 700;
    snapshot.mapId = 0; // World map zero is valid and must not suppress tracing.
    snapshot.instanceId = 12;
    snapshot.epoch = 1;

    PartyMemberSnapshot tank;
    tank.guid = 701;
    tank.online = true;
    tank.alive = true;
    tank.inCombat = false;
    snapshot.members.push_back(tank);

    EncounterTransition none = coordinator.ObserveEncounter(snapshot, 1000, 10000);
    assert(none.kind == EncounterTransitionKind::None);
    assert(!coordinator.HasActiveEncounter());
    assert(coordinator.NextEncounterSequence() == 0);

    snapshot.members[0].inCombat = true;
    EncounterTransition started = coordinator.ObserveEncounter(snapshot, 1000, 10000);
    assert(started.kind == EncounterTransitionKind::Started);
    assert(started.encounterId != 0 && started.sequence == 1);
    assert(started.groupId == snapshot.groupId && started.mapId == 0);
    assert(started.instanceId == snapshot.instanceId);
    assert(started.elapsedMs == 0 && std::string(started.reason) == "combat_detected");
    assert(coordinator.GetEncounterId() == started.encounterId);
    assert(coordinator.NextEncounterSequence() == 2);

    // A second bot observing the same party combat does not start a duplicate trace.
    EncounterTransition duplicate = coordinator.ObserveEncounter(snapshot, 2000, 10000);
    assert(duplicate.kind == EncounterTransitionKind::None);
    assert(duplicate.encounterId == 0);

    // Combat seen on a later snapshot refreshes the settle clock.
    snapshot.epoch = 2;
    EncounterTransition active = coordinator.ObserveEncounter(snapshot, 3000, 10000);
    assert(active.kind == EncounterTransitionKind::None);
    snapshot.members[0].inCombat = false;
    snapshot.epoch = 3;

    EncounterTransition beforeSettle = coordinator.ObserveEncounter(snapshot, 12999, 10000);
    assert(beforeSettle.kind == EncounterTransitionKind::None);
    assert(coordinator.HasActiveEncounter());

    EncounterTransition ended = coordinator.ObserveEncounter(snapshot, 13000, 10000);
    assert(ended.kind == EncounterTransitionKind::Ended);
    assert(ended.encounterId == started.encounterId);
    assert(ended.sequence == 3);
    assert(ended.groupId == snapshot.groupId && ended.mapId == 0);
    assert(ended.instanceId == snapshot.instanceId);
    assert(ended.elapsedMs == 12000);
    assert(std::string(ended.reason) == "combat_settled");
    assert(!coordinator.HasActiveEncounter());
    assert(coordinator.NextEncounterSequence() == 0);
    assert(coordinator.ObserveEncounter(snapshot, 14000, 10000).kind ==
           EncounterTransitionKind::None);
}

void TestEncounterLifecycleRejectsForeignShardSnapshots()
{
    PartyCoordinator coordinator;
    PartySnapshot snapshot;
    snapshot.groupId = 710;
    snapshot.mapId = 11;
    snapshot.instanceId = 12;
    snapshot.epoch = 1;

    PartyMemberSnapshot member;
    member.guid = 711;
    member.online = true;
    member.alive = true;
    member.inCombat = true;
    snapshot.members.push_back(member);

    EncounterTransition const started =
        coordinator.ObserveEncounter(snapshot, 1000, 5000);
    assert(started.kind == EncounterTransitionKind::Started);
    assert(started.encounterId != 0);

    auto rejectForeignShard = [&coordinator, &started](PartySnapshot foreign)
    {
        // Combat on another shard must not refresh this encounter's settle clock.
        foreign.epoch += 1;
        foreign.members[0].inCombat = true;
        EncounterTransition const foreignCombat =
            coordinator.ObserveEncounter(foreign, 9000, 5000);
        assert(foreignCombat.kind == EncounterTransitionKind::None);
        assert(coordinator.HasActiveEncounter());
        assert(coordinator.GetEncounterId() == started.encounterId);

        // Nor may an idle snapshot from another shard close the old encounter.
        foreign.epoch += 1;
        foreign.members[0].inCombat = false;
        EncounterTransition const foreignIdle =
            coordinator.ObserveEncounter(foreign, 9500, 5000);
        assert(foreignIdle.kind == EncounterTransitionKind::None);
        assert(coordinator.HasActiveEncounter());
        assert(coordinator.GetEncounterId() == started.encounterId);
    };

    PartySnapshot foreignGroup = snapshot;
    ++foreignGroup.groupId;
    rejectForeignShard(foreignGroup);

    PartySnapshot foreignMap = snapshot;
    ++foreignMap.mapId;
    rejectForeignShard(foreignMap);

    PartySnapshot foreignInstance = snapshot;
    ++foreignInstance.instanceId;
    rejectForeignShard(foreignInstance);

    // Only a valid observation on the owning shard may settle/close the trace.
    snapshot.members[0].inCombat = false;
    snapshot.epoch = 2;
    EncounterTransition const beforeSettle =
        coordinator.ObserveEncounter(snapshot, 5999, 5000);
    assert(beforeSettle.kind == EncounterTransitionKind::None);
    assert(coordinator.HasActiveEncounter());

    EncounterTransition const ended =
        coordinator.ObserveEncounter(snapshot, 6000, 5000);
    assert(ended.kind == EncounterTransitionKind::Ended);
    assert(ended.encounterId == started.encounterId);
    assert(ended.elapsedMs == 5000);
    assert(std::string(ended.reason) == "combat_settled");
    assert(!coordinator.HasActiveEncounter());
}

void TestEncounterLifecycleCompanionWrapAndExplicitClose()
{
    PartyCoordinator coordinator;
    PartySnapshot snapshot;
    snapshot.groupId = 800;
    snapshot.mapId = 1;
    snapshot.instanceId = 2;
    snapshot.epoch = 1;

    PartyCompanionSnapshot pet;
    pet.guid = 801;
    pet.online = true;
    pet.alive = true;
    pet.inCombat = true;
    snapshot.companions.push_back(pet);

    std::uint32_t const start = 0xfffffff0u;
    EncounterTransition started = coordinator.ObserveEncounter(snapshot, start, 5000);
    assert(started.kind == EncounterTransitionKind::Started);
    assert(started.encounterId != 0);

    snapshot.companions[0].inCombat = false;
    snapshot.epoch = 2;
    EncounterTransition beforeWrapSafeSettle =
        coordinator.ObserveEncounter(snapshot, static_cast<std::uint32_t>(start + 4999u), 5000);
    assert(beforeWrapSafeSettle.kind == EncounterTransitionKind::None);

    EncounterTransition wrappedEnd =
        coordinator.ObserveEncounter(snapshot, static_cast<std::uint32_t>(start + 5000u), 5000);
    assert(wrappedEnd.kind == EncounterTransitionKind::Ended);
    assert(wrappedEnd.encounterId == started.encounterId);
    assert(wrappedEnd.elapsedMs == 5000);

    // Explicit party teardown closes an active trace once, without mutating Core state.
    snapshot.companions[0].inCombat = true;
    snapshot.epoch = 3;
    EncounterTransition restarted = coordinator.ObserveEncounter(snapshot, 100, 5000);
    assert(restarted.kind == EncounterTransitionKind::Started);
    EncounterTransition closed = coordinator.CloseEncounter(600, "party_unavailable");
    assert(closed.kind == EncounterTransitionKind::Ended);
    assert(closed.encounterId == restarted.encounterId);
    assert(closed.elapsedMs == 500);
    assert(std::string(closed.reason) == "party_unavailable");
    assert(coordinator.CloseEncounter(700, "duplicate_close").kind ==
           EncounterTransitionKind::None);
}


void TestEncounterWipeClosesImmediatelyAndClearsReservations()
{
    PartyCoordinator coordinator;
    PartySnapshot snapshot;
    snapshot.groupId = 899;
    snapshot.mapId = 33;
    snapshot.instanceId = 7;
    snapshot.epoch = 1;

    for (Guid guid = 1; guid <= 5; ++guid)
    {
        PartyMemberSnapshot member;
        member.guid = guid;
        member.online = true;
        member.alive = true;
        member.inCombat = guid == 1;
        member.isPlayerBot = guid != 1;
        snapshot.members.push_back(member);
    }

    EncounterTransition started = coordinator.ObserveEncounter(snapshot, 1000, 30000);
    assert(started.kind == EncounterTransitionKind::Started);
    assert(coordinator.HasActiveEncounter());

    Reservation reservation;
    reservation.targetGuid = 77;
    reservation.ownerGuid = 2;
    reservation.expiresAtMs = 60000;
    assert(coordinator.TryReserve(reservation, 1000));

    // A party wipe must clear additive Heal reservations too, not only
    // exclusive Target rows and in-flight threat-impact reservations.
    Reservation firstHeal;
    firstHeal.type = ReservationType::Heal;
    firstHeal.targetGuid = 78;
    firstHeal.ownerGuid = 2;
    firstHeal.expiresAtMs = 60000;
    firstHeal.amount = 35;
    firstHeal.spellId = 2050;
    firstHeal.actionId = coordinator.NextActionId();
    Reservation secondHeal = firstHeal;
    secondHeal.ownerGuid = 3;
    secondHeal.amount = 45;
    secondHeal.actionId = coordinator.NextActionId();
    assert(firstHeal.actionId && secondHeal.actionId);
    assert(coordinator.TryReserve(firstHeal, 1000));
    assert(coordinator.TryReserve(secondHeal, 1000));
    assert(coordinator.GetReservedAmount(ReservationType::Heal, 78, 0, 1000) == 80);

    ThreatReservation threat;
    threat.ownerGuid = 2;
    threat.threatOwnerGuid = 2;
    threat.hostileGuid = 88;
    threat.actionId = 1;
    threat.threatPoints = 25.0f;
    threat.expiresAtMs = 60000;
    assert(coordinator.TryReserveThreatImpact(threat, 1000));
    assert(coordinator.GetReservations().size() == 3);
    assert(coordinator.GetThreatReservationCount() == 1);

    // One death is not a wipe while any online party member remains alive.
    snapshot.epoch = 2;
    snapshot.members[0].alive = false;
    snapshot.members[0].inCombat = false;
    EncounterTransition partialDeath = coordinator.ObserveEncounter(snapshot, 2000, 30000);
    assert(partialDeath.kind == EncounterTransitionKind::None);
    assert(coordinator.HasActiveEncounter());
    assert(coordinator.GetReservations().size() == 3);
    assert(coordinator.GetReservedAmount(ReservationType::Heal, 78, 0, 2000) == 80);
    assert(coordinator.GetThreatReservationCount() == 1);

    // A complete online-roster wipe closes immediately, not after quiet-settle.
    snapshot.epoch = 3;
    for (PartyMemberSnapshot& member : snapshot.members)
        member.alive = false;
    EncounterTransition wiped = coordinator.ObserveEncounter(snapshot, 2500, 30000);
    assert(wiped.kind == EncounterTransitionKind::Ended);
    assert(wiped.reason && std::string(wiped.reason) == "party_wipe");
    assert(!coordinator.HasActiveEncounter());
    assert(coordinator.GetReservations().empty());
    assert(coordinator.GetReservedAmount(ReservationType::Heal, 78, 0, 2500) == 0);
    assert(coordinator.GetThreatReservationCount() == 0);

    // Repeated dead snapshots cannot emit a second terminal or mutate state.
    snapshot.epoch = 4;
    EncounterTransition repeatedWipe = coordinator.ObserveEncounter(snapshot, 3000, 30000);
    assert(repeatedWipe.kind == EncounterTransitionKind::None);
    assert(coordinator.GetReservations().empty());
    assert(coordinator.GetThreatReservationCount() == 0);

    // A resurrected member alone does not reopen combat; new combat does.
    snapshot.epoch = 5;
    snapshot.members[0].alive = true;
    EncounterTransition resurrected = coordinator.ObserveEncounter(snapshot, 4000, 30000);
    assert(resurrected.kind == EncounterTransitionKind::None);
    snapshot.epoch = 6;
    snapshot.members[0].inCombat = true;
    EncounterTransition restarted = coordinator.ObserveEncounter(snapshot, 5000, 30000);
    assert(restarted.kind == EncounterTransitionKind::Started);
    assert(restarted.encounterId != started.encounterId);

    // An empty online roster is unknown, not a wipe.
    PartyCoordinator offlineCoordinator;
    snapshot.epoch = 1;
    snapshot.members[0].alive = true;
    snapshot.members[0].online = true;
    snapshot.members[0].inCombat = true;
    EncounterTransition offlineStart =
        offlineCoordinator.ObserveEncounter(snapshot, 1000, 30000);
    assert(offlineStart.kind == EncounterTransitionKind::Started);
    snapshot.epoch = 2;
    for (PartyMemberSnapshot& member : snapshot.members)
        member.online = false;
    EncounterTransition allOffline =
        offlineCoordinator.ObserveEncounter(snapshot, 2000, 30000);
    assert(allOffline.kind == EncounterTransitionKind::None);
    assert(offlineCoordinator.HasActiveEncounter());
}


void TestEncounterHeartbeatIsSharedThrottledSequencedAndWrapSafe()
{
    PartyCoordinator coordinator;
    PartySnapshot snapshot;
    snapshot.groupId = 900;
    snapshot.mapId = 0;
    snapshot.instanceId = 3;
    snapshot.epoch = 1;

    PartyMemberSnapshot member;
    member.guid = 901;
    member.online = true;
    member.alive = true;
    member.inCombat = true;
    snapshot.members.push_back(member);

    std::uint32_t const start = 1000;
    EncounterTransition started = coordinator.ObserveEncounter(snapshot, start, 10000);
    assert(started.kind == EncounterTransitionKind::Started);

    EncounterHeartbeat heartbeat;
    assert(!coordinator.TryBeginEncounterHeartbeat(start, 0, heartbeat));
    assert(!coordinator.TryBeginEncounterHeartbeat(start, 0x80000000u, heartbeat));
    assert(coordinator.TryBeginEncounterHeartbeat(start, 2000, heartbeat));
    assert(heartbeat.encounterId == started.encounterId);
    assert(heartbeat.sequence == 2);
    assert(heartbeat.groupId == snapshot.groupId);
    assert(heartbeat.mapId == 0);
    assert(heartbeat.instanceId == snapshot.instanceId);
    assert(heartbeat.elapsedMs == 0);

    // All bots share the coordinator, so a second bot cannot duplicate the
    // same party heartbeat at the same map tick.
    EncounterHeartbeat duplicate;
    assert(!coordinator.TryBeginEncounterHeartbeat(start, 2000, duplicate));
    assert(!coordinator.TryBeginEncounterHeartbeat(start + 1999u, 2000, duplicate));
    assert(coordinator.TryBeginEncounterHeartbeat(start + 2000u, 2000, duplicate));
    assert(duplicate.encounterId == started.encounterId);
    assert(duplicate.sequence == 3);
    assert(duplicate.elapsedMs == 2000);

    EncounterTransition closed = coordinator.CloseEncounter(start + 2500u, "test_close");
    assert(closed.kind == EncounterTransitionKind::Ended);
    assert(!coordinator.TryBeginEncounterHeartbeat(start + 3000u, 2000, duplicate));

    // A new encounter resets the shared heartbeat gate and its sequence.
    snapshot.epoch = 2;
    EncounterTransition restarted =
        coordinator.ObserveEncounter(snapshot, start + 4000u, 10000);
    assert(restarted.kind == EncounterTransitionKind::Started);
    assert(restarted.encounterId != started.encounterId);
    assert(coordinator.TryBeginEncounterHeartbeat(start + 4000u, 2000, duplicate));
    assert(duplicate.encounterId == restarted.encounterId);
    assert(duplicate.sequence == 2);
    assert(duplicate.elapsedMs == 0);

    // Unsigned elapsed time keeps the interval gate correct across wraparound.
    PartyCoordinator wrappedCoordinator;
    snapshot.epoch = 1;
    std::uint32_t const wrapStart = 0xfffffff0u;
    EncounterTransition wrappedStart =
        wrappedCoordinator.ObserveEncounter(snapshot, wrapStart, 10000);
    assert(wrappedStart.kind == EncounterTransitionKind::Started);
    assert(wrappedCoordinator.TryBeginEncounterHeartbeat(wrapStart, 2000, heartbeat));
    assert(!wrappedCoordinator.TryBeginEncounterHeartbeat(
        static_cast<std::uint32_t>(wrapStart + 1999u), 2000, duplicate));
    assert(wrappedCoordinator.TryBeginEncounterHeartbeat(
        static_cast<std::uint32_t>(wrapStart + 2000u), 2000, duplicate));
    assert(duplicate.sequence == 3);
    assert(duplicate.elapsedMs == 2000);
}


void TestEncounterTraceBudgetIsPartyWideBoundedAndTerminalReserved()
{
    PartyCoordinator coordinator;
    PartySnapshot snapshot;
    snapshot.groupId = 990;
    snapshot.mapId = 1;
    snapshot.instanceId = 9;
    snapshot.epoch = 1;
    PartyMemberSnapshot member;
    member.guid = 991;
    member.online = true;
    member.alive = true;
    member.inCombat = true;
    snapshot.members.push_back(member);

    EncounterTransition started = coordinator.ObserveEncounter(snapshot, 1000, 10000);
    assert(started.kind == EncounterTransitionKind::Started);
    assert(coordinator.TryAdmitEncounterTraceEvent(
        started.encounterId, EncounterTraceEventClass::Important) ==
        EncounterTraceAdmission::Accepted); // encounter_start

    for (std::uint32_t i = 0; i < PartyCoordinator::MaxDetailTraceEvents; ++i)
        assert(coordinator.TryAdmitEncounterTraceEvent(
            started.encounterId, EncounterTraceEventClass::Detail) ==
            EncounterTraceAdmission::Accepted);
    assert(coordinator.TryAdmitEncounterTraceEvent(
        started.encounterId, EncounterTraceEventClass::Detail) ==
        EncounterTraceAdmission::EmitLimitMarker);
    assert(coordinator.TryAdmitEncounterTraceEvent(
        started.encounterId, EncounterTraceEventClass::Detail) ==
        EncounterTraceAdmission::Suppressed);

    // The terminal event remains admissible after the encounter is closed,
    // even after the ordinary budget has been exhausted.
    EncounterTransition ended = coordinator.CloseEncounter(2000, "test_close");
    assert(ended.kind == EncounterTransitionKind::Ended);
    assert(coordinator.TryAdmitEncounterTraceEvent(
        ended.encounterId, EncounterTraceEventClass::Terminal) ==
        EncounterTraceAdmission::Accepted);
    assert(coordinator.TryAdmitEncounterTraceEvent(
        ended.encounterId, EncounterTraceEventClass::Terminal) ==
        EncounterTraceAdmission::Suppressed);

    // A new encounter receives a fresh budget and a distinct encounter ID.
    snapshot.epoch = 2;
    EncounterTransition restarted = coordinator.ObserveEncounter(snapshot, 3000, 10000);
    assert(restarted.kind == EncounterTransitionKind::Started);
    assert(restarted.encounterId != started.encounterId);
    assert(coordinator.TryAdmitEncounterTraceEvent(
        restarted.encounterId, EncounterTraceEventClass::Detail) ==
        EncounterTraceAdmission::Accepted);

    PartyCoordinator importantCoordinator;
    EncounterTransition importantStart =
        importantCoordinator.ObserveEncounter(snapshot, 4000, 10000);
    assert(importantStart.kind == EncounterTransitionKind::Started);
    for (std::uint32_t i = 0; i < PartyCoordinator::MaxImportantTraceEvents; ++i)
        assert(importantCoordinator.TryAdmitEncounterTraceEvent(
            importantStart.encounterId, EncounterTraceEventClass::Important) ==
            EncounterTraceAdmission::Accepted);
    assert(importantCoordinator.TryAdmitEncounterTraceEvent(
        importantStart.encounterId, EncounterTraceEventClass::Important) ==
        EncounterTraceAdmission::EmitLimitMarker);
    assert(importantCoordinator.TryAdmitEncounterTraceEvent(
        importantStart.encounterId, EncounterTraceEventClass::Important) ==
        EncounterTraceAdmission::Suppressed);
}


void TestEncounterTraceBudgetConfigurationIsClampedAndBounded()
{
    PartySnapshot snapshot;
    snapshot.groupId = 992;
    snapshot.mapId = 1;
    snapshot.instanceId = 9;
    snapshot.epoch = 1;
    PartyMemberSnapshot member;
    member.guid = 993;
    member.online = true;
    member.alive = true;
    member.inCombat = true;
    snapshot.members.push_back(member);

    PartyCoordinator small;
    small.ConfigureEncounterTraceBudget(2, 1);
    EncounterTransition smallStart = small.ObserveEncounter(snapshot, 1000, 10000);
    assert(smallStart.kind == EncounterTransitionKind::Started);
    assert(small.TryAdmitEncounterTraceEvent(
        smallStart.encounterId, EncounterTraceEventClass::Important) ==
        EncounterTraceAdmission::Accepted);
    assert(small.TryAdmitEncounterTraceEvent(
        smallStart.encounterId, EncounterTraceEventClass::Important) ==
        EncounterTraceAdmission::EmitLimitMarker);
    assert(small.TryAdmitEncounterTraceEvent(
        smallStart.encounterId, EncounterTraceEventClass::Important) ==
        EncounterTraceAdmission::Suppressed);

    // Zero is clamped to one, preserving an explicit overflow marker.
    PartyCoordinator minimum;
    minimum.ConfigureEncounterTraceBudget(0, 0);
    EncounterTransition minimumStart = minimum.ObserveEncounter(snapshot, 2000, 10000);
    assert(minimumStart.kind == EncounterTransitionKind::Started);
    assert(minimum.TryAdmitEncounterTraceEvent(
        minimumStart.encounterId, EncounterTraceEventClass::Detail) ==
        EncounterTraceAdmission::Accepted);
    assert(minimum.TryAdmitEncounterTraceEvent(
        minimumStart.encounterId, EncounterTraceEventClass::Detail) ==
        EncounterTraceAdmission::EmitLimitMarker);

    // Oversized settings are clamped to a finite hard ceiling.
    PartyCoordinator maximum;
    maximum.ConfigureEncounterTraceBudget(999999, 999999);
    EncounterTransition maximumStart = maximum.ObserveEncounter(snapshot, 3000, 10000);
    assert(maximumStart.kind == EncounterTransitionKind::Started);
    for (std::uint32_t i = 0; i < PartyCoordinator::HardMaxDetailTraceEvents; ++i)
        assert(maximum.TryAdmitEncounterTraceEvent(
            maximumStart.encounterId, EncounterTraceEventClass::Detail) ==
            EncounterTraceAdmission::Accepted);
    assert(maximum.TryAdmitEncounterTraceEvent(
        maximumStart.encounterId, EncounterTraceEventClass::Detail) ==
        EncounterTraceAdmission::EmitLimitMarker);
}

}
void TestActionCandidatePreservesStableItemIdentity() {
    ActionCandidate candidate;
    assert(candidate.itemGuid == 0);
    assert(candidate.itemEntry == 0);
    assert(candidate.itemPosition == 0xffff);
    assert(candidate.itemSpellSlot == 0xff);
    candidate.itemGuid = 0x1122334455667788ULL;
    candidate.itemEntry = 2457;
    candidate.itemPosition = 0x0203;
    candidate.itemSpellSlot = 1;
    CandidateEvaluation evaluation;
    evaluation.candidate = candidate;
    ActionCandidate copied = evaluation.candidate;
    assert(copied.itemGuid == candidate.itemGuid);
    assert(copied.itemEntry == candidate.itemEntry);
    assert(copied.itemPosition == candidate.itemPosition);
    assert(copied.itemSpellSlot == candidate.itemSpellSlot);
}



class SingleCandidateTestTrigger final : public Trigger {
public:
    std::string const& GetName() const override { return m_name; }
    bool IsActive(DecisionContext const&) const override { return true; }
    void CollectCandidates(DecisionContext const&, std::vector<ActionCandidate>& candidates) const override {
        ActionCandidate candidate;
        candidate.actionName = "clear_policy_test_action";
        candidate.basePriority = 1.0f;
        candidate.channel = ActionChannel::Utility;
        candidates.push_back(candidate);
    }
private:
    std::string m_name = "single_candidate_test";
};

void TestClearPoliciesRemovesStrategiesActionsAndPendingWork() {
    PartySnapshot snapshot;
    snapshot.groupId = 1;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.epoch = 1;
    PartyMemberSnapshot bot;
    bot.guid = 10;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    snapshot.members.push_back(bot);
    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members[0], coordinator, 1000);

    PartyBotEngine::PartyBotEngine engine;
    assert(engine.RegisterAction(std::make_shared<TestAction>("clear_policy_test_action")));
    std::shared_ptr<Strategy> strategy(new Strategy("clear_policy_test"));
    strategy->AddTrigger(std::make_shared<SingleCandidateTestTrigger>());
    engine.AddStrategy(strategy);
    assert(engine.Evaluate(context).candidates.size() == 1);

    engine.ClearPolicies();
    DecisionReport const cleared = engine.Evaluate(context);
    assert(cleared.candidates.empty());
    assert(engine.GetPendingActionCount() == 0);
}

void TestFormationAssignmentsRemainStableAcrossRosterAndLeaderChanges() {
    PartySnapshot snapshot;
    snapshot.groupId = 93;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.groupLeaderGuid = 100;

    PartyMemberSnapshot leader;
    leader.guid = 100;
    leader.mapId = snapshot.mapId;
    leader.instanceId = snapshot.instanceId;
    leader.online = true;
    leader.alive = true;
    snapshot.members.push_back(leader);

    auto addBot = [&snapshot](Guid guid) {
        PartyMemberSnapshot bot;
        bot.guid = guid;
        bot.mapId = snapshot.mapId;
        bot.instanceId = snapshot.instanceId;
        bot.online = true;
        bot.alive = true;
        bot.isPlayerBot = true;
        snapshot.members.push_back(bot);
    };
    addBot(50);
    addBot(20);
    addBot(40);
    addBot(30);

    PartyCoordinator coordinator;
    coordinator.ReconcileFormationAssignments(snapshot);
    assert(coordinator.GetFormationSlot(20) == 0);
    assert(coordinator.GetFormationSlot(30) == 1);
    assert(coordinator.GetFormationSlot(40) == 2);
    assert(coordinator.GetFormationSlot(50) == 3);
    assert(coordinator.GetFormationSlot(100) == InvalidFormationSlot);

    // Death does not release an in-world Bot's slot; resurrection can reuse its place.
    for (PartyMemberSnapshot& member : snapshot.members)
        if (member.guid == 40)
            member.alive = false;
    coordinator.ReconcileFormationAssignments(snapshot);
    assert(coordinator.GetFormationSlot(40) == 2);

    // Snapshot/Group member iteration order must not reshuffle existing Bots.
    std::reverse(snapshot.members.begin(), snapshot.members.end());
    coordinator.ReconcileFormationAssignments(snapshot);
    assert(coordinator.GetFormationSlot(20) == 0);
    assert(coordinator.GetFormationSlot(30) == 1);
    assert(coordinator.GetFormationSlot(40) == 2);
    assert(coordinator.GetFormationSlot(50) == 3);

    // A Bot promoted to leader releases its own slot; other assignments remain stable.
    snapshot.groupLeaderGuid = 30;
    coordinator.ReconcileFormationAssignments(snapshot);
    assert(coordinator.GetFormationSlot(30) == InvalidFormationSlot);
    assert(coordinator.GetFormationSlot(20) == 0);
    assert(coordinator.GetFormationSlot(40) == 2);
    assert(coordinator.GetFormationSlot(50) == 3);

    // A newly joined Bot takes the lowest vacant slot without moving incumbents.
    addBot(60);
    coordinator.ReconcileFormationAssignments(snapshot);
    assert(coordinator.GetFormationSlot(60) == 1);
    assert(coordinator.GetFormationSlot(20) == 0);
    assert(coordinator.GetFormationSlot(40) == 2);
    assert(coordinator.GetFormationSlot(50) == 3);

    // Departed members release their slot, which is then available to a newcomer.
    snapshot.members.erase(
        std::remove_if(snapshot.members.begin(), snapshot.members.end(),
            [](PartyMemberSnapshot const& member) { return member.guid == 40; }),
        snapshot.members.end());
    addBot(70);
    coordinator.ReconcileFormationAssignments(snapshot);
    assert(coordinator.GetFormationSlot(70) == 2);
    assert(coordinator.GetFormationSlot(20) == 0);
    assert(coordinator.GetFormationSlot(60) == 1);
    assert(coordinator.GetFormationSlot(50) == 3);

    // The bounded four-slot allocator never gives an excess Bot a shared position.
    addBot(80);
    coordinator.ReconcileFormationAssignments(snapshot);
    assert(coordinator.GetFormationSlot(80) == InvalidFormationSlot);
    assert(coordinator.GetFormationSlot(20) == 0);
    assert(coordinator.GetFormationSlot(70) == 2);

    // Group identity changes reset the old assignment domain deterministically.
    snapshot.groupId = 94;
    snapshot.groupLeaderGuid = 20;
    coordinator.ReconcileFormationAssignments(snapshot);
    assert(coordinator.GetFormationSlot(20) == InvalidFormationSlot);
    assert(coordinator.GetFormationSlot(30) == 0);
    assert(coordinator.GetFormationSlot(50) == 1);
    assert(coordinator.GetFormationSlot(60) == 2);
    assert(coordinator.GetFormationSlot(70) == 3);
    assert(coordinator.GetFormationSlot(80) == InvalidFormationSlot);

    // A map transition also resets slots; current-map membership is re-evaluated.
    snapshot.mapId = 34;
    snapshot.groupLeaderGuid = 50;
    for (PartyMemberSnapshot& member : snapshot.members)
        member.mapId = snapshot.mapId;
    coordinator.ReconcileFormationAssignments(snapshot);
    assert(coordinator.GetFormationSlot(50) == InvalidFormationSlot);
    assert(coordinator.GetFormationSlot(20) == 0);
    assert(coordinator.GetFormationSlot(30) == 1);
    assert(coordinator.GetFormationSlot(60) == 2);
    assert(coordinator.GetFormationSlot(70) == 3);

    // Instance transitions use a distinct formation assignment domain as well.
    snapshot.instanceId = 202;
    snapshot.groupLeaderGuid = 70;
    for (PartyMemberSnapshot& member : snapshot.members)
        member.instanceId = snapshot.instanceId;
    coordinator.ReconcileFormationAssignments(snapshot);
    assert(coordinator.GetFormationSlot(70) == InvalidFormationSlot);
    assert(coordinator.GetFormationSlot(20) == 0);
    assert(coordinator.GetFormationSlot(30) == 1);
    assert(coordinator.GetFormationSlot(50) == 2);
    assert(coordinator.GetFormationSlot(60) == 3);
    assert(coordinator.GetFormationSlot(80) == InvalidFormationSlot);

    FollowFormationOffset const slot0 = GetFollowFormationOffset(0);
    FollowFormationOffset const slot1 = GetFollowFormationOffset(1);
    FollowFormationOffset const slot2 = GetFollowFormationOffset(2);
    FollowFormationOffset const slot3 = GetFollowFormationOffset(3);
    FollowFormationOffset const invalid = GetFollowFormationOffset(InvalidFormationSlot);
    assert(slot0.distance == 2.5f && std::fabs(slot0.angle - 3.14159265358979323846f) < 0.0001f);
    assert(slot1.distance == 3.25f && slot1.angle < slot0.angle);
    assert(slot2.distance == 3.25f && slot2.angle > slot0.angle);
    assert(slot3.distance == 4.75f && slot3.angle == slot0.angle);
    assert(invalid.distance == slot0.distance && invalid.angle == slot0.angle);

    // Generic slotless requests retain the old same-target no-op contract.
    assert(IsSameTargetFollowRequestNoOp(123, InvalidFormationSlot, 123, 0));
    // Production requests are no-ops only when both target and slot match.
    assert(IsSameTargetFollowRequestNoOp(123, 0, 123, 0));
    assert(!IsSameTargetFollowRequestNoOp(123, 1, 123, 0));
    assert(!IsSameTargetFollowRequestNoOp(124, 1, 123, 0));
    assert(!IsSameTargetFollowRequestNoOp(0, InvalidFormationSlot, 0, 0));
}

void TestFollowPartyLeaderTriggerRequiresIdleBotAndLiveLeader() {
    PartySnapshot snapshot;
    snapshot.groupId = 2;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.epoch = 7;
    snapshot.groupLeaderGuid = 22;

    PartyMemberSnapshot bot;
    bot.guid = 11;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = true;
    bot.isPlayerBot = true;
    snapshot.members.push_back(bot);

    PartyMemberSnapshot leader;
    leader.guid = 22;
    leader.mapId = snapshot.mapId;
    leader.instanceId = snapshot.instanceId;
    leader.online = true;
    leader.alive = true;
    snapshot.members.push_back(leader);

    PartyCoordinator coordinator;
    coordinator.ReconcileFormationAssignments(snapshot);
    FollowPartyLeaderTrigger trigger;
    DecisionContext idleContext(snapshot, snapshot.members[0], coordinator, 1000);
    assert(trigger.IsActive(idleContext));
    std::vector<ActionCandidate> candidates;
    trigger.CollectCandidates(idleContext, candidates);
    assert(candidates.size() == 1);
    assert(candidates[0].actionName == "core_follow_party_member");
    assert(candidates[0].targetGuid == snapshot.groupLeaderGuid);
    assert(candidates[0].channel == ActionChannel::Movement);
    assert(candidates[0].formationSlot == 0);

    snapshot.members[0].followTargetGuid = snapshot.groupLeaderGuid;
    snapshot.members[0].followFormationSlot = 0;
    DecisionContext followingContext(snapshot, snapshot.members[0], coordinator, 2000);
    candidates.clear();
    trigger.CollectCandidates(followingContext, candidates);
    assert(candidates.empty());

    snapshot.members[0].followFormationSlot = 1;
    DecisionContext wrongFormationContext(snapshot, snapshot.members[0], coordinator, 2500);
    candidates.clear();
    trigger.CollectCandidates(wrongFormationContext, candidates);
    assert(candidates.size() == 1);
    assert(candidates[0].targetGuid == snapshot.groupLeaderGuid);
    assert(candidates[0].formationSlot == 0);

    snapshot.members[0].followTargetGuid = 0;
    snapshot.members[0].inCombat = true;
    DecisionContext combatContext(snapshot, snapshot.members[0], coordinator, 3000);
    assert(!trigger.IsActive(combatContext));
    candidates.clear();
    trigger.CollectCandidates(combatContext, candidates);
    assert(candidates.empty());

    snapshot.members[0].inCombat = false;
    snapshot.members[1].online = false;
    DecisionContext offlineLeaderContext(snapshot, snapshot.members[0], coordinator, 4000);
    assert(trigger.IsActive(offlineLeaderContext));
    candidates.clear();
    trigger.CollectCandidates(offlineLeaderContext, candidates);
    assert(candidates.empty());
}


void TestBotBehaviorStateMachineTransitionsAndTimeoutClockWrap() {
    PartySnapshot snapshot;
    snapshot.groupId = 21; snapshot.mapId = 33; snapshot.instanceId = 101;
    snapshot.groupLeaderGuid = 22;
    PartyMemberSnapshot bot;
    bot.guid = 11; bot.mapId = snapshot.mapId; bot.instanceId = snapshot.instanceId;
    bot.online = true; bot.alive = true; snapshot.members.push_back(bot);
    PartyMemberSnapshot leader;
    leader.guid = 22; leader.mapId = snapshot.mapId; leader.instanceId = snapshot.instanceId;
    leader.online = true; leader.alive = true; snapshot.members.push_back(leader);

    BotBehaviorStateMachine machine;
    BotBehaviorStateObservation state = machine.Observe(snapshot, snapshot.members[0], 0xfffffff0u);
    assert(state.changed && state.state == BotBehaviorState::Idle);
    assert(state.previousState == BotBehaviorState::Unknown);
    assert(state.reason == std::string("initial_state_observed"));

    snapshot.members[0].followTargetGuid = snapshot.groupLeaderGuid;
    state = machine.Observe(snapshot, snapshot.members[0], 0xfffffff8u);
    assert(state.changed && state.state == BotBehaviorState::FollowingLeader);
    assert(state.reason == std::string("following_group_leader"));
    state = machine.Observe(snapshot, snapshot.members[0], 0x20u);
    assert(!state.changed && state.elapsedMs == 0x28u);

    snapshot.members[0].inCombat = true;
    state = machine.Observe(snapshot, snapshot.members[0], 0x40u);
    assert(state.changed && state.state == BotBehaviorState::Combat);
    assert(state.reason == std::string("combat_entered"));
    snapshot.members[0].inCombat = false;
    snapshot.members[0].followTargetGuid = 0;
    state = machine.Observe(snapshot, snapshot.members[0], 0x50u);
    assert(state.changed && state.state == BotBehaviorState::Idle);
    assert(state.reason == std::string("combat_ended"));

    snapshot.members[0].followTargetGuid = 99;
    state = machine.Observe(snapshot, snapshot.members[0], 0x60u);
    assert(state.changed && state.state == BotBehaviorState::FollowingUnavailableTarget);
    assert(state.reason == std::string("follow_target_unavailable"));

    state = machine.Observe(snapshot, snapshot.members[0],
        0x60u + InvalidFollowTargetTimeoutMs - 1);
    assert(!state.changed && !state.HasTimedOut(InvalidFollowTargetTimeoutMs));
    state = machine.Observe(snapshot, snapshot.members[0],
        0x60u + InvalidFollowTargetTimeoutMs);
    assert(state.HasTimedOut(InvalidFollowTargetTimeoutMs));
    assert(state.elapsedMs == InvalidFollowTargetTimeoutMs);

    snapshot.groupId = 22;
    state = machine.Observe(snapshot, snapshot.members[0],
        0x60u + InvalidFollowTargetTimeoutMs + 1);
    assert(state.changed && state.reason == std::string("party_context_changed"));
    assert(state.elapsedMs == 0);

    // Core death states must not collapse corpse and released ghost into one
    // generic dead value: NewEngine recovery policy needs the distinction.
    snapshot.members[0].followTargetGuid = 0;
    snapshot.members[0].alive = false;
    snapshot.members[0].deathState = PartyMemberDeathState::Dying;
    state = machine.Observe(snapshot, snapshot.members[0],
        0x60u + InvalidFollowTargetTimeoutMs + 2);
    assert(state.changed && state.state == BotBehaviorState::Corpse);
    assert(state.reason == std::string("became_corpse"));
    snapshot.members[0].deathState = PartyMemberDeathState::ReleasedGhost;
    state = machine.Observe(snapshot, snapshot.members[0],
        0x60u + InvalidFollowTargetTimeoutMs + 3);
    assert(state.changed && state.state == BotBehaviorState::ReleasedGhost);
    assert(state.reason == std::string("spirit_released"));
    snapshot.members[0].deathState = PartyMemberDeathState::Resurrecting;
    state = machine.Observe(snapshot, snapshot.members[0],
        0x60u + InvalidFollowTargetTimeoutMs + 4);
    assert(state.changed && state.state == BotBehaviorState::Resurrecting);
    assert(state.reason == std::string("resurrection_started"));
    snapshot.members[0].deathState = PartyMemberDeathState::Alive;
    snapshot.members[0].alive = true;
    state = machine.Observe(snapshot, snapshot.members[0],
        0x60u + InvalidFollowTargetTimeoutMs + 5);
    assert(state.changed && state.state == BotBehaviorState::Idle);
    assert(state.reason == std::string("resurrected"));
}

void TestAutoResurrectSelfPolicyDistinguishesCorpseAndReleasedGhost() {
    PartySnapshot snapshot;
    snapshot.groupId = 41;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.groupIdentity.coreGroupId = snapshot.groupId;
    snapshot.groupIdentity.generation = 7;
    snapshot.hasCompleteGroupRoster = true;
    snapshot.hasGroupRaidObservation = true;
    snapshot.groupRoster.group = snapshot.groupIdentity;
    snapshot.groupRoster.membership.value = 3;
    snapshot.groupRoster.epoch.value = 4;
    snapshot.groupRoster.sampledAtMs = 1000;
    snapshot.groupRoster.completeness = GroupRaid::ObservationCompleteness::Complete;
    snapshot.groupRoster.rosterType = GroupRaid::GroupRosterType::Party;
    snapshot.groupRoster.initialized = true;
    snapshot.groupRoster.hasCompleteRoster = true;
    snapshot.groupRaidObservation.group = snapshot.groupIdentity;
    snapshot.groupRaidObservation.membership = snapshot.groupRoster.membership;
    snapshot.groupRaidObservation.epoch.value = 19; // Independent reducer epoch.
    snapshot.groupRaidObservation.sampledAtMs = 1000;
    snapshot.groupRaidObservation.completeness = GroupRaid::ObservationCompleteness::Complete;
    snapshot.groupRaidObservation.rosterType = GroupRaid::GroupRosterType::Party;

    auto addMember = [&](Guid guid, std::uint8_t classId, bool alive,
                         bool inCombat, std::uint32_t mapId,
                         std::uint32_t instanceId, float x)
    {
        GroupRaid::GroupRosterMember rosterMember;
        rosterMember.guid = guid;
        rosterMember.participantKind = guid == 100
            ? GroupRaid::GroupParticipantKind::Bot
            : GroupRaid::GroupParticipantKind::Human;
        rosterMember.participantProvenance =
            GroupRaid::GroupParticipantProvenance::LiveWorldSession;
        snapshot.groupRoster.members.push_back(rosterMember);
        GroupRaid::GroupRaidObservationMember observed;
        observed.rosterMember = rosterMember;
        observed.completeness = GroupRaid::ObservationCompleteness::Complete;
        observed.hasMapObservation = true;
        observed.partition.mapId = mapId;
        observed.partition.instanceId = instanceId;
        observed.partition.lifetimeGeneration = 1;
        observed.mapObservation.memberGuid = guid;
        observed.mapObservation.bindingGeneration.value = 1;
        observed.mapObservation.validFields =
            GroupRaid::MemberFieldCombat |
            GroupRaid::MemberFieldHealerIdentity |
            GroupRaid::MemberFieldPosition;
        observed.mapObservation.classId = classId;
        observed.mapObservation.alive = alive;
        observed.mapObservation.inCombat = inCombat;
        observed.mapObservation.x = x;
        observed.mapObservation.y = 0.0f;
        observed.mapObservation.z = 0.0f;
        snapshot.groupRaidObservation.members.push_back(observed);
    };

    PartyMemberSnapshot bot;
    bot.guid = 100;
    bot.mapId = snapshot.mapId;
    bot.instanceId = snapshot.instanceId;
    bot.online = true;
    bot.alive = false;
    bot.deathState = PartyMemberDeathState::Corpse;
    bot.x = 0.0f; bot.y = 0.0f; bot.z = 0.0f;
    snapshot.members.push_back(bot);
    PartyMemberSnapshot nearby;
    nearby.guid = 200;
    nearby.classId = 8;
    nearby.mapId = snapshot.mapId;
    nearby.instanceId = snapshot.instanceId;
    nearby.online = true;
    nearby.alive = true;
    nearby.x = 10.0f; nearby.y = 0.0f; nearby.z = 0.0f;
    snapshot.members.push_back(nearby);
    addMember(bot.guid, 1, false, false, snapshot.mapId, snapshot.instanceId, 0.0f);
    addMember(nearby.guid, nearby.classId, true, false,
        snapshot.mapId, snapshot.instanceId, nearby.x);

    assert(ShouldAutoResurrectSelf(snapshot, snapshot.members[0]));
    PartyCoordinator coordinator;
    AutoResurrectSelfTrigger trigger;
    DecisionContext corpseContext(snapshot, snapshot.members[0], coordinator, 1000);
    std::vector<ActionCandidate> candidates;
    trigger.CollectCandidates(corpseContext, candidates);
    assert(candidates.size() == 1);
    assert(candidates[0].actionName == "core_resurrect_self");
    assert(candidates[0].targetGuid == 0);
    assert(candidates[0].channel == ActionChannel::Utility);

    // A remote healer suppresses corpse self-resurrection.
    snapshot.groupRaidObservation.members[1].mapObservation.classId = 5;
    snapshot.groupRaidObservation.members[1].partition.mapId = 44;
    snapshot.groupRaidObservation.members[1].partition.instanceId = 201;
    assert(!ShouldAutoResurrectSelf(snapshot, snapshot.members[0]));
    candidates.clear();
    trigger.CollectCandidates(corpseContext, candidates);
    assert(candidates.empty());

    // Combat on any remote member suppresses corpse self-resurrection.
    snapshot.groupRaidObservation.members[1].mapObservation.classId = 8;
    snapshot.groupRaidObservation.members[1].mapObservation.inCombat = true;
    assert(!ShouldAutoResurrectSelf(snapshot, snapshot.members[0]));
    snapshot.groupRaidObservation.members[1].mapObservation.inCombat = false;

    // A remote non-healer does not satisfy the local-nearby requirement.
    snapshot.groupRaidObservation.members[1].partition.mapId = 44;
    snapshot.groupRaidObservation.members[1].partition.instanceId = 201;
    assert(!ShouldAutoResurrectSelf(snapshot, snapshot.members[0]));

    // A same-Map living non-healer must be within 15 yards and same instance.
    snapshot.groupRaidObservation.members[1].partition.mapId = snapshot.mapId;
    snapshot.groupRaidObservation.members[1].partition.instanceId = snapshot.instanceId;
    snapshot.groupRaidObservation.members[1].mapObservation.x = 16.0f;
    assert(!ShouldAutoResurrectSelf(snapshot, snapshot.members[0]));
    snapshot.groupRaidObservation.members[1].mapObservation.x = 10.0f;
    snapshot.groupRaidObservation.members[1].partition.instanceId = 102;
    assert(!ShouldAutoResurrectSelf(snapshot, snapshot.members[0]));
    snapshot.groupRaidObservation.members[1].partition.instanceId = snapshot.instanceId;

    // Partial global data and missing Map rows fail closed for corpses.
    snapshot.groupRaidObservation.completeness = GroupRaid::ObservationCompleteness::Partial;
    assert(!ShouldAutoResurrectSelf(snapshot, snapshot.members[0]));
    snapshot.groupRaidObservation.completeness = GroupRaid::ObservationCompleteness::Complete;
    snapshot.groupRaidObservation.members[1].hasMapObservation = false;
    assert(!ShouldAutoResurrectSelf(snapshot, snapshot.members[0]));
    snapshot.groupRaidObservation.members[1].hasMapObservation = true;

    snapshot.members[0].deathState = PartyMemberDeathState::Dying;
    assert(!ShouldAutoResurrectSelf(snapshot, snapshot.members[0]));
    snapshot.members[0].deathState = PartyMemberDeathState::CorpseFalling;
    assert(!ShouldAutoResurrectSelf(snapshot, snapshot.members[0]));

    // Released ghosts retain the legacy fast path even when the global view is partial.
    snapshot.members[0].deathState = PartyMemberDeathState::ReleasedGhost;
    snapshot.groupRaidObservation.completeness = GroupRaid::ObservationCompleteness::Partial;
    snapshot.groupRaidObservation.members[1].mapObservation.classId = 5;
    snapshot.groupRaidObservation.members[1].mapObservation.inCombat = true;
    assert(ShouldAutoResurrectSelf(snapshot, snapshot.members[0]));
    candidates.clear();
    DecisionContext ghostContext(snapshot, snapshot.members[0], coordinator, 2000);
    trigger.CollectCandidates(ghostContext, candidates);
    assert(candidates.size() == 1 &&
        candidates[0].actionName == "core_resurrect_self");
    snapshot.members[0].online = false;
    assert(!ShouldAutoResurrectSelf(snapshot, snapshot.members[0]));
}

void TestAutoResurrectSelfActionUsesResolverFreeCommand()
{
    static_assert(std::is_base_of<CoreCommandAction, AutoResurrectSelfAction>::value,
        "AutoResurrectSelf must remain a resolver-free command action.");
    PartySnapshot snapshot;
    snapshot.groupId = 42;
    snapshot.groupIdentity.coreGroupId = snapshot.groupId;
    snapshot.groupIdentity.generation = 17;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    PartyMemberSnapshot ghost;
    ghost.guid = 101;
    ghost.mapId = snapshot.mapId;
    ghost.instanceId = snapshot.instanceId;
    ghost.online = true;
    ghost.alive = false;
    ghost.deathState = PartyMemberDeathState::ReleasedGhost;
    snapshot.members.push_back(ghost);

    class MockAutoResurrectRuntime final : public CoreCommandRuntime {
    public:
        CoreCommandResult InspectAutoResurrectSelf(
            CoreCommandResurrectionIdentity const& identity) const override {
            ++inspectCalls;
            inspectedIdentity = identity;
            CoreCommandResult result;
            result.result = ActionResult::Success;
            result.reason = "mock_auto_resurrect_self_preflight";
            return result;
        }
        CoreCommandResult StartAutoResurrectSelf(
            CoreCommandResurrectionIdentity const& identity) override {
            ++startCalls;
            startedIdentity = identity;
            CoreCommandResult result;
            result.result = ActionResult::Success;
            result.reason = "mock_auto_resurrect_self_completed";
            return result;
        }
        mutable std::uint32_t inspectCalls = 0;
        std::uint32_t startCalls = 0;
        mutable CoreCommandResurrectionIdentity inspectedIdentity;
        CoreCommandResurrectionIdentity startedIdentity;
    } runtime;

    PartyCoordinator coordinator;
    DecisionContext context(snapshot, snapshot.members.front(), coordinator, 1000);
    context.coreActionRuntime = &runtime;
    AutoResurrectSelfAction action;
    ActionCandidate candidate;
    candidate.actionId = 0xacce5501ull;
    std::string reason;
    assert(action.IsPossible(context, candidate, reason));
    assert(action.IsUseful(context, candidate, reason));
    ActionExecutionResult const result = action.ExecuteDetailed(context, candidate);
    assert(result.result == ActionResult::Success);
    assert(result.reason == "mock_auto_resurrect_self_completed");
    assert(runtime.inspectCalls == 1);
    assert(runtime.startCalls == 1);

    assert(runtime.inspectedIdentity.actor.guid == ghost.guid);
    assert(runtime.inspectedIdentity.actor.mapId == snapshot.mapId);
    assert(runtime.inspectedIdentity.actor.instanceId == snapshot.instanceId);
    assert(runtime.inspectedIdentity.actor.botMapId == ghost.mapId);
    assert(runtime.inspectedIdentity.actor.botInstanceId == ghost.instanceId);
    assert(runtime.inspectedIdentity.actor.online);
    assert(!runtime.inspectedIdentity.actor.alive);
    assert(runtime.inspectedIdentity.groupId == snapshot.groupId);
    assert(runtime.inspectedIdentity.groupLifetimeGeneration ==
        snapshot.groupIdentity.generation);
    assert(runtime.inspectedIdentity.releasedGhost);

    assert(runtime.startedIdentity.actor.guid == ghost.guid);
    assert(runtime.startedIdentity.groupId == snapshot.groupId);
    assert(runtime.startedIdentity.groupLifetimeGeneration ==
        snapshot.groupIdentity.generation);
    assert(runtime.startedIdentity.releasedGhost);

    PartySnapshot invalidGroupIdentity = snapshot;
    invalidGroupIdentity.groupIdentity.coreGroupId = 0;
    DecisionContext invalidIdentityContext(
        invalidGroupIdentity, invalidGroupIdentity.members.front(), coordinator, 1001);
    CoreCommandResurrectionIdentity const invalidIdentity =
        invalidIdentityContext.GetCoreCommandResurrectionIdentity();
    assert(!invalidIdentity.groupId);
    assert(!invalidIdentity.groupLifetimeGeneration);
}

void TestResurrectGroupMemberTriggerAndActionEligibility() {
    PartySnapshot snapshot;
    snapshot.groupId = 51;
    snapshot.groupIdentity.coreGroupId = snapshot.groupId;
    snapshot.groupIdentity.generation = 23;
    snapshot.mapId = 33;
    snapshot.instanceId = 101;
    snapshot.groupLeaderGuid = 10;

    PartyMemberSnapshot leader;
    leader.guid = 10;
    leader.mapId = snapshot.mapId;
    leader.instanceId = snapshot.instanceId;
    leader.online = true;
    leader.alive = true;
    snapshot.members.push_back(leader);

    PartyMemberSnapshot caster;
    caster.guid = 11;
    caster.classId = 5;
    caster.mapId = snapshot.mapId;
    caster.instanceId = snapshot.instanceId;
    caster.online = true;
    caster.alive = true;
    caster.isPlayerBot = true;
    caster.resurrectionSpellId = 2006;
    snapshot.members.push_back(caster);

    PartyMemberSnapshot corpse;
    corpse.guid = 22;
    corpse.classId = 8;
    corpse.mapId = snapshot.mapId;
    corpse.instanceId = snapshot.instanceId;
    corpse.online = true;
    corpse.alive = false;
    corpse.deathState = PartyMemberDeathState::Corpse;
    snapshot.members.push_back(corpse);

    PartyCoordinator coordinator;
    ResurrectGroupMemberTrigger trigger;
    ResurrectGroupMemberAction action;
    DecisionContext context(snapshot, snapshot.members[1], coordinator, 1000);
    std::vector<ActionCandidate> candidates;
    trigger.CollectCandidates(context, candidates);
    assert(candidates.size() == 1);
    assert(candidates[0].actionName == "core_resurrect_group_member");
    assert(candidates[0].targetGuid == corpse.guid);
    assert(candidates[0].spellId == 2006);
    assert(candidates[0].channel == ActionChannel::GlobalCooldown);

    std::string reason;
    assert(action.IsPossible(context, candidates[0], reason));
    assert(action.IsUseful(context, candidates[0], reason));
    ThreatImpactEstimate const estimate = action.EstimateThreatImpact(context, candidates[0]);
    assert(estimate.completeness == ThreatImpactCompleteness::NoThreat);
    assert(estimate.snapshotEpoch == snapshot.epoch);

    TestCoreAdapter runtime;
    runtime.resurrectionSpellId = 2006;
    context.coreActionRuntime = &runtime;
    ActionCandidate executable = candidates[0];
    executable.actionId = 701;
    ActionExecutionResult const started = action.ExecuteDetailed(context, executable);
    assert(started.result == ActionResult::Success);
    assert(started.reason == "resurrect_group_member_core_cast_started");
    assert(runtime.resurrectionSpellIdReads == 2);
    assert(runtime.resurrectionPreflightCalls == 2);
    assert(runtime.resurrectionStartCalls == 1);
    assert(runtime.observedResurrectionTargetGuid == corpse.guid);
    assert(runtime.observedResurrectionSpellId == 2006);
    assert(runtime.observedResurrectionBotGuid == caster.guid);
    assert(runtime.observedResurrectionGroupId == snapshot.groupId);
    assert(runtime.observedResurrectionMapId == snapshot.mapId);
    assert(runtime.observedResurrectionInstanceId == snapshot.instanceId);
    assert(runtime.observedResurrectionGroupGeneration ==
        snapshot.groupIdentity.generation);
    assert(runtime.observedResurrectionActorOnline &&
        runtime.observedResurrectionActorAlive);
    assert(runtime.observedResurrectionTargetOnline &&
        !runtime.observedResurrectionTargetAlive);
    assert(runtime.startedResurrectionTargetGuid == corpse.guid);
    assert(runtime.startedResurrectionSpellId == 2006);
    assert(runtime.startedResurrectionBotGuid == caster.guid);
    assert(runtime.startedResurrectionGroupGeneration ==
        snapshot.groupIdentity.generation);

    // The Engine owns the shared corpse reservation before command dispatch.
    // It remains in-flight until the real Spell terminal, not the host return.
    assert(coordinator.HasReservation(
        ReservationType::Resurrection, corpse.guid, 0, context.nowMs));
    assert(coordinator.GetReservations().size() == 1);
    assert(coordinator.ReleaseReservation(
        ReservationType::Resurrection, corpse.guid, caster.guid));
    assert(!coordinator.HasReservation(
        ReservationType::Resurrection, corpse.guid, 0, context.nowMs));

    // The live host veto occurs before reserving or dispatching a Core cast.
    runtime.canResurrectGroupMember = false;
    executable.actionId = 702;
    ActionExecutionResult const vetoed = action.ExecuteDetailed(context, executable);
    assert(vetoed.result == ActionResult::Impossible);
    assert(vetoed.reason == "resurrect_group_member_live_preflight_rejected");
    assert(runtime.resurrectionPreflightCalls == 3);
    assert(runtime.resurrectionStartCalls == 1);
    assert(coordinator.GetReservations().empty());

    // A synchronous Core cast rejection rolls back only this Bot's reservation.
    runtime.canResurrectGroupMember = true;
    runtime.startResurrectionSucceeds = false;
    executable.actionId = 703;
    ActionExecutionResult const rejected = action.ExecuteDetailed(context, executable);
    assert(rejected.result == ActionResult::Failed);
    assert(rejected.reason == "resurrect_group_member_core_cast_rejected");
    assert(runtime.resurrectionPreflightCalls == 5);
    assert(runtime.resurrectionStartCalls == 2);
    assert(coordinator.GetReservations().empty());

    // Resurrection is only offered to a living same-shard Corpse, never a
    // released ghost, corpse-falling transition or target with a pending offer.
    snapshot.members[2].deathState = PartyMemberDeathState::ReleasedGhost;
    DecisionContext ghost(snapshot, snapshot.members[1], coordinator, 1100);
    candidates.clear(); trigger.CollectCandidates(ghost, candidates);
    assert(candidates.empty());
    snapshot.members[2].deathState = PartyMemberDeathState::CorpseFalling;
    DecisionContext falling(snapshot, snapshot.members[1], coordinator, 1200);
    candidates.clear(); trigger.CollectCandidates(falling, candidates);
    assert(candidates.empty());
    snapshot.members[2].deathState = PartyMemberDeathState::Corpse;
    snapshot.members[2].resurrectionPending = true;
    DecisionContext pendingOffer(snapshot, snapshot.members[1], coordinator, 1300);
    candidates.clear(); trigger.CollectCandidates(pendingOffer, candidates);
    assert(candidates.empty());
    snapshot.members[2].resurrectionPending = false;

    snapshot.members[1].resurrectionSpellId = 0;
    DecisionContext noSpell(snapshot, snapshot.members[1], coordinator, 1400);
    candidates.clear(); trigger.CollectCandidates(noSpell, candidates);
    assert(candidates.empty());
    snapshot.members[1].resurrectionSpellId = 2006;
    snapshot.members[1].inDuel = true;
    DecisionContext duel(snapshot, snapshot.members[1], coordinator, 1500);
    candidates.clear(); trigger.CollectCandidates(duel, candidates);
    assert(candidates.empty());
    snapshot.members[1].inDuel = false;
    snapshot.members[1].currentSpellId = 2050;
    DecisionContext casting(snapshot, snapshot.members[1], coordinator, 1600);
    candidates.clear(); trigger.CollectCandidates(casting, candidates);
    assert(candidates.empty());
    snapshot.members[1].currentSpellId = 0;
    snapshot.members[1].inCombat = true;
    DecisionContext combat(snapshot, snapshot.members[1], coordinator, 1700);
    candidates.clear(); trigger.CollectCandidates(combat, candidates);
    assert(candidates.empty());
    snapshot.members[1].inCombat = false;

    snapshot.members[2].mapId = 34;
    DecisionContext foreignMap(snapshot, snapshot.members[1], coordinator, 1800);
    candidates.clear(); trigger.CollectCandidates(foreignMap, candidates);
    assert(candidates.empty());
    snapshot.members[2].mapId = snapshot.mapId;

    PartySnapshot invalidGroupIdentity = snapshot;
    invalidGroupIdentity.groupIdentity.coreGroupId = 0;
    DecisionContext invalidIdentityContext(
        invalidGroupIdentity, invalidGroupIdentity.members[1], coordinator, 1850);
    invalidIdentityContext.coreActionRuntime = &runtime;
    std::uint32_t const preflightCallsBeforeInvalidIdentity =
        runtime.resurrectionPreflightCalls;
    ActionCandidate invalidIdentityCandidate;
    invalidIdentityCandidate.actionId = 704;
    invalidIdentityCandidate.targetGuid = corpse.guid;
    invalidIdentityCandidate.spellId = 2006;
    ActionExecutionResult const invalidIdentityResult =
        action.ExecuteDetailed(invalidIdentityContext, invalidIdentityCandidate);
    assert(invalidIdentityResult.result == ActionResult::Impossible);
    assert(invalidIdentityResult.reason ==
        "resurrect_group_member_live_preflight_rejected");
    assert(runtime.resurrectionPreflightCalls == preflightCallsBeforeInvalidIdentity);
    assert(coordinator.GetReservations().empty());

    Reservation reserved;
    reserved.type = ReservationType::Resurrection;
    reserved.targetGuid = corpse.guid;
    reserved.ownerGuid = 33;
    reserved.spellId = 2008;
    reserved.expiresAtMs = 5000;
    assert(coordinator.TryReserve(reserved, 1900));
    DecisionContext alreadyReserved(snapshot, snapshot.members[1], coordinator, 2000);
    candidates.clear(); trigger.CollectCandidates(alreadyReserved, candidates);
    assert(candidates.empty());
}

void TestCoordinatorReleasesOnlyExactReservationOwnerAndTarget() {
    PartyCoordinator coordinator;
    Reservation first;
    first.type = ReservationType::Resurrection;
    first.targetGuid = 100;
    first.ownerGuid = 1;
    first.spellId = 2006;
    first.expiresAtMs = 10000;
    assert(coordinator.TryReserve(first, 1000));

    Reservation second;
    second.type = ReservationType::Resurrection;
    second.targetGuid = 200;
    second.ownerGuid = 1;
    second.spellId = 2006;
    second.expiresAtMs = 10000;
    assert(coordinator.TryReserve(second, 1000));

    Reservation third;
    third.type = ReservationType::Dispel;
    third.targetGuid = 100;
    third.ownerGuid = 1;
    third.actionId = coordinator.NextActionId();
    third.spellId = 527;
    third.expiresAtMs = 10000;
    assert(third.actionId && coordinator.TryReserve(third, 1000));

    assert(coordinator.GetReservations().size() == 3);
    assert(coordinator.ReleaseReservation(ReservationType::Resurrection, 100, 1));
    assert(coordinator.GetReservations().size() == 2);
    assert(!coordinator.ReleaseReservation(ReservationType::Resurrection, 100, 1));
    assert(!coordinator.ReleaseReservation(ReservationType::Resurrection, 200, 2));
    assert(std::any_of(coordinator.GetReservations().begin(),
        coordinator.GetReservations().end(), [](Reservation const& row)
        {
            return row.type == ReservationType::Resurrection &&
                row.targetGuid == 200 && row.ownerGuid == 1;
        }));
    assert(std::any_of(coordinator.GetReservations().begin(),
        coordinator.GetReservations().end(), [](Reservation const& row)
        {
            return row.type == ReservationType::Dispel &&
                row.targetGuid == 100 && row.ownerGuid == 1;
        }));
}

void TestProductionFollowTriggersRetargetStopAndRecover() {
    PartySnapshot snapshot;
    snapshot.groupId = 31; snapshot.mapId = 33; snapshot.instanceId = 101;
    snapshot.epoch = 9; snapshot.groupLeaderGuid = 22;
    PartyMemberSnapshot bot;
    bot.guid = 11; bot.mapId = snapshot.mapId; bot.instanceId = snapshot.instanceId;
    bot.online = true; bot.alive = true; bot.isPlayerBot = true; snapshot.members.push_back(bot);
    PartyMemberSnapshot leader;
    leader.guid = 22; leader.mapId = snapshot.mapId; leader.instanceId = snapshot.instanceId;
    leader.online = true; leader.alive = true; snapshot.members.push_back(leader);

    PartyCoordinator coordinator;
    coordinator.ReconcileFormationAssignments(snapshot);
    FollowPartyLeaderTrigger follow;
    StopFollowingUnsafeTrigger stop;
    std::vector<ActionCandidate> candidates;
    DecisionContext idle(snapshot, snapshot.members[0], coordinator, 1000);
    follow.CollectCandidates(idle, candidates);
    assert(candidates.size() == 1 && candidates[0].actionName == "core_follow_party_member");
    assert(candidates[0].formationSlot == 0);

    snapshot.members[0].followTargetGuid = snapshot.groupLeaderGuid;
    snapshot.members[0].followFormationSlot = 0;
    DecisionContext following(snapshot, snapshot.members[0], coordinator, 2000);
    candidates.clear(); follow.CollectCandidates(following, candidates);
    assert(candidates.empty() && !stop.IsActive(following));

    PartyMemberSnapshot nextLeader;
    nextLeader.guid = 33;
    nextLeader.mapId = snapshot.mapId;
    nextLeader.instanceId = snapshot.instanceId;
    nextLeader.online = true;
    nextLeader.alive = true;
    snapshot.members.push_back(nextLeader);

    // The original leader remains online/in-group, but another live member is
    // elected. Existing followers retarget immediately to the new leader.
    snapshot.groupLeaderGuid = nextLeader.guid;
    coordinator.ReconcileFormationAssignments(snapshot);
    DecisionContext leaderHandoff(snapshot, snapshot.members[0], coordinator, 2500);
    assert(leaderHandoff.botBehaviorState == BotBehaviorState::FollowingPartyMember);
    candidates.clear();
    follow.CollectCandidates(leaderHandoff, candidates);
    assert(candidates.size() == 1);
    assert(candidates[0].actionName == "core_follow_party_member");
    assert(candidates[0].targetGuid == nextLeader.guid);
    assert(candidates[0].formationSlot == 0);
    assert(!stop.IsActive(leaderHandoff));

    snapshot.members[0].followTargetGuid = nextLeader.guid;
    snapshot.members[0].followFormationSlot = 0;
    DecisionContext followingNewLeader(snapshot, snapshot.members[0], coordinator, 2750);
    candidates.clear();
    follow.CollectCandidates(followingNewLeader, candidates);
    assert(candidates.empty() && !stop.IsActive(followingNewLeader));

    snapshot.members[0].inCombat = true;
    DecisionContext combat(snapshot, snapshot.members[0], coordinator, 3000);
    assert(!follow.IsActive(combat) && stop.IsActive(combat));
    candidates.clear(); stop.CollectCandidates(combat, candidates);
    assert(candidates.size() == 1 && candidates[0].actionName == "core_stop_following");
    assert(candidates[0].channel == ActionChannel::Movement);

    snapshot.members[0].inCombat = false;
    snapshot.members[0].followTargetGuid = 0;
    DecisionContext recovered(snapshot, snapshot.members[0], coordinator, 4000);
    candidates.clear(); follow.CollectCandidates(recovered, candidates);
    assert(candidates.size() == 1 && candidates[0].targetGuid == snapshot.groupLeaderGuid);

    snapshot.members[0].followTargetGuid = 99;
    DecisionContext staleMember(snapshot, snapshot.members[0], coordinator, 5000,
        nullptr, nullptr, nullptr, nullptr, nullptr,
        BotBehaviorState::FollowingUnavailableTarget, 1000);
    candidates.clear(); follow.CollectCandidates(staleMember, candidates);
    assert(candidates.size() == 1 && candidates[0].targetGuid == snapshot.groupLeaderGuid);
    assert(!stop.IsActive(staleMember));

    snapshot.members[2].online = false;
    DecisionContext noLeaderBeforeTimeout(snapshot, snapshot.members[0], coordinator, 6000,
        nullptr, nullptr, nullptr, nullptr, nullptr,
        BotBehaviorState::FollowingUnavailableTarget, InvalidFollowTargetTimeoutMs - 1);
    assert(follow.IsActive(noLeaderBeforeTimeout) && !stop.IsActive(noLeaderBeforeTimeout));
    candidates.clear();
    follow.CollectCandidates(noLeaderBeforeTimeout, candidates);
    assert(candidates.empty());
    DecisionContext noLeaderTimedOut(snapshot, snapshot.members[0], coordinator, 7000,
        nullptr, nullptr, nullptr, nullptr, nullptr,
        BotBehaviorState::FollowingUnavailableTarget, InvalidFollowTargetTimeoutMs);
    assert(follow.IsActive(noLeaderTimedOut) && stop.IsActive(noLeaderTimedOut));
    candidates.clear();
    follow.CollectCandidates(noLeaderTimedOut, candidates);
    assert(candidates.empty());
    candidates.clear(); stop.CollectCandidates(noLeaderTimedOut, candidates);
    assert(candidates.size() == 1 && candidates[0].actionName == "core_stop_following");
}


void TestGroupRaidContractTypedIdentitiesAndMembershipGeneration()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 71001;
    group.generation = 1;
    assert(group.IsValid());

    GroupIdentity recreated = group;
    recreated.generation = 2;
    assert(recreated.IsValid() && recreated != group);

    MembershipGeneration membership;
    membership.value = 1;
    assert(membership.IsValid() && membership.TryAdvance());
    assert(membership.value == 2);
    membership.value = std::numeric_limits<std::uint64_t>::max();
    assert(!membership.TryAdvance());
    assert(membership.value == std::numeric_limits<std::uint64_t>::max());

    EncounterIdentity encounter;
    encounter.group = group;
    encounter.encounterId = 17;
    encounter.generation = 3;
    assert(encounter.IsValid());

    EncounterIdentity foreignEncounter = encounter;
    foreignEncounter.group = recreated;
    assert(foreignEncounter.IsValid());
    assert(foreignEncounter.group != encounter.group);
    assert(foreignEncounter != encounter);

    AssignmentId assignmentId;
    assignmentId.value = 91;
    AssignmentGeneration assignmentGeneration;
    assignmentGeneration.value = 1;
    assert(assignmentId.IsValid() && assignmentGeneration.IsValid());
}

void TestGroupRaidObservationCursorIsMonotonicAndFailClosed()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 71002;
    group.generation = 1;

    GroupObservationCursor cursor;
    GroupObservationStamp stamp;
    stamp.group = group;
    stamp.membership.value = 4;
    stamp.epoch.value = 10;
    stamp.completeness = ObservationCompleteness::Unknown;
    stamp.sampledAtMs = 100;
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::Accepted);
    assert(cursor.initialized);
    assert(!CanTreatMissingAsAbsent(cursor.completeness));

    stamp.epoch.value = 11;
    stamp.completeness = ObservationCompleteness::Partial;
    stamp.sampledAtMs = 200;
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::Accepted);
    assert(!CanTreatMissingAsAbsent(cursor.completeness));

    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::Duplicate);
    stamp.epoch.value = 9;
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::OutOfOrderEpoch);

    stamp.epoch.value = 12;
    stamp.completeness = ObservationCompleteness::Complete;
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::Accepted);
    assert(CanTreatMissingAsAbsent(cursor.completeness));

    stamp.membership.value = 3;
    stamp.epoch.value = 99;
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::StaleMembership);
    assert(cursor.membership.value == 4 && cursor.epoch.value == 12);

    // MembershipGeneration changes, but the Group-wide ObservationEpoch
    // remains strictly monotonic and is never reset.
    stamp.membership.value = 5;
    stamp.epoch.value = 1;
    stamp.completeness = ObservationCompleteness::Unknown;
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::OutOfOrderEpoch);
    assert(cursor.membership.value == 4 && cursor.epoch.value == 12);
    stamp.epoch.value = 13;
    stamp.sampledAtMs = 200;
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::Accepted);
    assert(cursor.membership.value == 5 && cursor.epoch.value == 13);
    assert(!CanTreatMissingAsAbsent(cursor.completeness));

    GroupIdentity replacedGroup = group;
    replacedGroup.generation = 2;
    stamp.group = replacedGroup;
    stamp.membership.value = 1;
    stamp.epoch.value = 1;
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::WrongGroup);

    GroupObservationStamp invalid;
    assert(ApplyObservation(cursor, invalid) == ObservationApplyResult::InvalidIdentity);
}

void TestGroupRaidAssignmentLifecycleIsDeterministicAndIdempotent()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 71003;
    group.generation = 2;
    MembershipGeneration membership;
    membership.value = 7;
    EncounterIdentity encounter;
    encounter.group = group;
    encounter.encounterId = 31;
    encounter.generation = 5;
    AssignmentId id;
    id.value = 101;
    AssignmentGeneration generation;
    generation.value = 1;
    ObservationEpoch sourceEpoch;
    sourceEpoch.value = 22;

    AssignmentRecord record;
    assert(InitializeAssignmentProposal(record, group, membership, true,
        encounter, id, generation, sourceEpoch, false, 0));
    assert(record.IsValid() && record.state == AssignmentState::Proposed);

    AssignmentEvent event;
    event.group = group;
    event.membership = membership;
    event.hasEncounter = true;
    event.encounter = encounter;
    event.id = id;
    event.generation = generation;
    event.kind = AssignmentEventKind::Assign;
    event.newOwnerGuid = 5001;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Applied);
    assert(record.state == AssignmentState::Assigned && record.ownerGuid == 5001);
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Duplicate);

    event.kind = AssignmentEventKind::Start;
    event.actorGuid = 5001;
    event.newOwnerGuid = 0;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Applied);
    assert(record.state == AssignmentState::InFlight);
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Duplicate);

    event.kind = AssignmentEventKind::Succeed;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Applied);
    assert(record.state == AssignmentState::Satisfied);
    assert(IsTerminalAssignmentState(record.state));
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Duplicate);

    // A terminal assignment cannot be reopened by another local actor.
    event.kind = AssignmentEventKind::Start;
    event.actorGuid = 5001;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::IllegalTransition);
}

void TestGroupRaidAssignmentRejectsForeignAndStaleIdentities()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 71004;
    group.generation = 1;
    MembershipGeneration membership;
    membership.value = 1;
    EncounterIdentity encounter;
    encounter.group = group;
    encounter.encounterId = 44;
    encounter.generation = 1;
    AssignmentId id;
    id.value = 201;
    AssignmentGeneration generation;
    generation.value = 1;
    ObservationEpoch epoch;
    epoch.value = 1;

    AssignmentRecord record;
    assert(InitializeAssignmentProposal(record, group, membership, true,
        encounter, id, generation, epoch, false, 0));

    AssignmentEvent event;
    event.kind = AssignmentEventKind::Assign;
    event.group = group;
    event.membership = membership;
    event.hasEncounter = true;
    event.encounter = encounter;
    event.id = id;
    event.generation = generation;
    event.newOwnerGuid = 6001;

    event.group.generation = 2;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::WrongGroup);
    event.group = group;

    event.membership.value = 2;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::StaleMembership);
    event.membership = membership;

    event.encounter.generation = 2;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::StaleEncounter);
    event.encounter = encounter;
    event.hasEncounter = false;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::StaleEncounter);
    event.hasEncounter = true;

    event.id.value = 202;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::StaleAssignmentId);
    event.id = id;

    event.generation.value = 2;
    assert(ApplyAssignmentEvent(record, event) ==
        AssignmentApplyResult::StaleAssignmentGeneration);
    assert(record.state == AssignmentState::Proposed && record.ownerGuid == 0);
}

void TestGroupRaidAssignmentTransferFencesPredecessorTerminals()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 71005;
    group.generation = 1;
    MembershipGeneration membership;
    membership.value = 8;
    AssignmentId id;
    id.value = 301;
    AssignmentGeneration generation;
    generation.value = 1;
    ObservationEpoch epoch;
    epoch.value = 4;

    AssignmentRecord record;
    assert(InitializeAssignmentProposal(record, group, membership, false,
        EncounterIdentity(), id, generation, epoch, false, 0));

    AssignmentEvent event;
    event.group = group;
    event.membership = membership;
    event.id = id;
    event.generation = generation;
    event.kind = AssignmentEventKind::Assign;
    event.newOwnerGuid = 7001;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Applied);

    event.kind = AssignmentEventKind::Start;
    event.actorGuid = 7001;
    event.newOwnerGuid = 0;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Applied);

    AssignmentEvent predecessorTerminal = event;
    predecessorTerminal.kind = AssignmentEventKind::Succeed;

    event.kind = AssignmentEventKind::Transfer;
    event.newOwnerGuid = 7002;
    // The current Bot owner may report action outcomes, but cannot transfer
    // the Group/Raid-wide assignment authority to another owner.
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::WrongOwner);
    assert(record.generation.value == 1 && record.ownerGuid == 7001);
    event.actorGuid = 0; // The global Group/Raid authority commits the transfer.
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Applied);
    assert(record.generation.value == 2);
    assert(record.ownerGuid == 7002);
    assert(record.state == AssignmentState::Transferred);

    // A delayed terminal from the previous owner/generation cannot release or
    // otherwise mutate the successor's assignment.
    assert(ApplyAssignmentEvent(record, predecessorTerminal) ==
        AssignmentApplyResult::StaleAssignmentGeneration);
    assert(record.ownerGuid == 7002 &&
        record.state == AssignmentState::Transferred);

    event.generation = record.generation;
    event.actorGuid = 7002;
    event.newOwnerGuid = 0;
    event.kind = AssignmentEventKind::Start;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Applied);
    event.kind = AssignmentEventKind::Succeed;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Applied);
    assert(record.state == AssignmentState::Satisfied);
}

void TestGroupRaidAssignmentExpiryUsesWrapSafeTimeAndExplicitEvidence()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 71006;
    group.generation = 1;
    MembershipGeneration membership;
    membership.value = 1;
    AssignmentId id;
    id.value = 401;
    AssignmentGeneration generation;
    generation.value = 1;
    ObservationEpoch epoch;
    epoch.value = 1;

    AssignmentRecord record;
    assert(InitializeAssignmentProposal(record, group, membership, false,
        EncounterIdentity(), id, generation, epoch, true, 3));

    AssignmentEvent event;
    event.kind = AssignmentEventKind::Expire;
    event.group = group;
    event.membership = membership;
    event.id = id;
    event.generation = generation;
    event.nowMs = 0xfffffffeu;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::NotExpired);
    assert(record.state == AssignmentState::Proposed);

    event.nowMs = 3;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Applied);
    assert(record.state == AssignmentState::Expired);
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Duplicate);

    // Unknown/partial observations never expire an assignment by implication.
    assert(!CanTreatMissingAsAbsent(ObservationCompleteness::Unknown));
    assert(!CanTreatMissingAsAbsent(ObservationCompleteness::Partial));

    AssignmentRecord cancelled;
    assert(InitializeAssignmentProposal(cancelled, group, membership, false,
        EncounterIdentity(), id, generation, epoch, false, 0));
    event.kind = AssignmentEventKind::Cancel;
    event.nowMs = 0;
    event.actorGuid = 5001;
    assert(ApplyAssignmentEvent(cancelled, event) == AssignmentApplyResult::WrongOwner);
    assert(cancelled.state == AssignmentState::Proposed);
    event.actorGuid = 0;
    assert(ApplyAssignmentEvent(cancelled, event) == AssignmentApplyResult::Applied);
    assert(cancelled.state == AssignmentState::Cancelled);
}


void TestGroupRaidObservationCursorRejectsStaleSampleTimesAndInvalidCompleteness()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 71007;
    group.generation = 1;
    GroupObservationCursor cursor;
    GroupObservationStamp stamp;
    stamp.group = group;
    stamp.membership.value = 1;
    stamp.epoch.value = 1;
    stamp.completeness = ObservationCompleteness::Complete;
    stamp.sampledAtMs = 1000;
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::Accepted);
    stamp.epoch.value = 2;
    stamp.sampledAtMs = 999;
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::StaleSampleTime);
    assert(cursor.epoch.value == 1 && cursor.sampledAtMs == 1000);
    stamp.membership.value = 2;
    stamp.epoch.value = 1;
    stamp.sampledAtMs = 998;
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::StaleSampleTime);
    assert(cursor.membership.value == 1 && cursor.epoch.value == 1);
    stamp.epoch.value = 2;
    stamp.sampledAtMs = 1000;
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::Accepted);
    assert(cursor.membership.value == 2 && cursor.epoch.value == 2);
    stamp.epoch.value = 3;
    stamp.sampledAtMs = 1000;
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::Accepted);
    stamp.epoch.value = 4;
    stamp.sampledAtMs = 999;
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::StaleSampleTime);

    GroupObservationCursor wrapCursor;
    GroupObservationStamp wrapStamp = stamp;
    wrapStamp.membership.value = 1;
    wrapStamp.epoch.value = 10;
    wrapStamp.sampledAtMs = 0xfffffffeu;
    assert(ApplyObservation(wrapCursor, wrapStamp) == ObservationApplyResult::Accepted);
    wrapStamp.epoch.value = 11;
    wrapStamp.sampledAtMs = 1u;
    assert(ApplyObservation(wrapCursor, wrapStamp) == ObservationApplyResult::Accepted);
    wrapStamp.epoch.value = 12;
    wrapStamp.sampledAtMs = 0xfffffffdu;
    assert(ApplyObservation(wrapCursor, wrapStamp) == ObservationApplyResult::StaleSampleTime);

    stamp.epoch.value = 3;
    stamp.sampledAtMs = 1001;
    stamp.completeness = static_cast<ObservationCompleteness>(255);
    assert(ApplyObservation(cursor, stamp) == ObservationApplyResult::InvalidCompleteness);
}

void TestGroupRaidAssignmentAuthorityChecksAreAppliedBeforeDuplicateResults()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 71008;
    group.generation = 1;
    MembershipGeneration membership;
    membership.value = 1;
    AssignmentId id;
    id.value = 501;
    AssignmentGeneration generation;
    generation.value = 1;
    ObservationEpoch epoch;
    epoch.value = 1;
    AssignmentRecord assigned;
    assert(InitializeAssignmentProposal(assigned, group, membership, false,
        EncounterIdentity(), id, generation, epoch, false, 0));
    AssignmentEvent event;
    event.group = group;
    event.membership = membership;
    event.id = id;
    event.generation = generation;
    event.kind = AssignmentEventKind::Assign;
    event.newOwnerGuid = 8001;
    assert(ApplyAssignmentEvent(assigned, event) == AssignmentApplyResult::Applied);
    event.actorGuid = 8001;
    assert(ApplyAssignmentEvent(assigned, event) == AssignmentApplyResult::WrongOwner);
    assert(assigned.ownerGuid == 8001 && assigned.state == AssignmentState::Assigned);

    AssignmentRecord expiring;
    assert(InitializeAssignmentProposal(expiring, group, membership, false,
        EncounterIdentity(), id, generation, epoch, true, 5));
    event.actorGuid = 0;
    event.kind = AssignmentEventKind::Expire;
    event.newOwnerGuid = 0;
    event.nowMs = 5;
    assert(ApplyAssignmentEvent(expiring, event) == AssignmentApplyResult::Applied);
    event.actorGuid = 8001;
    assert(ApplyAssignmentEvent(expiring, event) == AssignmentApplyResult::WrongOwner);
    event.actorGuid = 0;
    assert(ApplyAssignmentEvent(expiring, event) == AssignmentApplyResult::Duplicate);
}

void TestGroupRaidAssignmentRejectsInvalidAndExhaustedTransfers()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 71009;
    group.generation = 1;
    MembershipGeneration membership;
    membership.value = 1;
    AssignmentId id;
    id.value = 601;
    AssignmentGeneration generation;
    generation.value = 1;
    ObservationEpoch epoch;
    epoch.value = 1;
    AssignmentRecord record;
    assert(InitializeAssignmentProposal(record, group, membership, false,
        EncounterIdentity(), id, generation, epoch, false, 0));
    AssignmentEvent event;
    event.group = group;
    event.membership = membership;
    event.id = id;
    event.generation = generation;
    event.kind = AssignmentEventKind::Assign;
    event.newOwnerGuid = 9001;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Applied);
    event.kind = AssignmentEventKind::Transfer;
    event.newOwnerGuid = 0;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::InvalidNewOwner);
    event.newOwnerGuid = 9001;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::InvalidNewOwner);
    assert(record.generation.value == 1 && record.ownerGuid == 9001);
    record.generation.value = std::numeric_limits<std::uint64_t>::max();
    event.generation = record.generation;
    event.newOwnerGuid = 9002;
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::GenerationExhausted);
    assert(record.generation.value == std::numeric_limits<std::uint64_t>::max());
    assert(record.ownerGuid == 9001);
    record.state = static_cast<AssignmentState>(255);
    assert(!record.IsValid());
    assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::InvalidState);
}

void TestGroupRaidAssignmentOwnerFailureAndInterruptionTerminals()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 71010;
    group.generation = 1;
    MembershipGeneration membership;
    membership.value = 2;
    AssignmentId id;
    id.value = 701;
    AssignmentGeneration generation;
    generation.value = 1;
    ObservationEpoch epoch;
    epoch.value = 8;
    auto makeInFlight = [&]() {
        AssignmentRecord record;
        assert(InitializeAssignmentProposal(record, group, membership, false,
            EncounterIdentity(), id, generation, epoch, false, 0));
        AssignmentEvent event;
        event.group = group;
        event.membership = membership;
        event.id = id;
        event.generation = generation;
        event.kind = AssignmentEventKind::Assign;
        event.newOwnerGuid = 9101;
        assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Applied);
        event.kind = AssignmentEventKind::Start;
        event.actorGuid = 9101;
        event.newOwnerGuid = 0;
        assert(ApplyAssignmentEvent(record, event) == AssignmentApplyResult::Applied);
        return record;
    };
    AssignmentRecord failed = makeInFlight();
    AssignmentEvent event;
    event.group = group;
    event.membership = membership;
    event.id = id;
    event.generation = generation;
    event.actorGuid = 9999;
    event.kind = AssignmentEventKind::Fail;
    assert(ApplyAssignmentEvent(failed, event) == AssignmentApplyResult::WrongOwner);
    event.actorGuid = 9101;
    assert(ApplyAssignmentEvent(failed, event) == AssignmentApplyResult::Applied);
    assert(failed.state == AssignmentState::Failed);
    assert(ApplyAssignmentEvent(failed, event) == AssignmentApplyResult::Duplicate);

    AssignmentRecord interrupted = makeInFlight();
    event.kind = AssignmentEventKind::Interrupt;
    assert(ApplyAssignmentEvent(interrupted, event) == AssignmentApplyResult::Applied);
    assert(interrupted.state == AssignmentState::Interrupted);
    assert(ApplyAssignmentEvent(interrupted, event) == AssignmentApplyResult::Duplicate);
}


GroupRaid::GroupRosterObservation MakeGroupRosterObservation(
    GroupRaid::GroupIdentity const& group, std::uint64_t epoch,
    std::uint32_t sampledAtMs, GroupRaid::GroupRosterType rosterType,
    std::size_t memberCount)
{
    using namespace GroupRaid;
    GroupRosterObservation observation;
    observation.group = group;
    observation.epoch.value = epoch;
    observation.sampledAtMs = sampledAtMs;
    observation.completeness = ObservationCompleteness::Complete;
    observation.rosterType = rosterType;
    for (std::size_t i = 0; i < memberCount; ++i)
    {
        GroupRosterMember member;
        member.guid = static_cast<Guid>(100000 + i + 1);
        member.name = "Member" + std::to_string(i + 1);
        member.subgroup = rosterType == GroupRosterType::Party
            ? 0 : static_cast<std::uint8_t>(i / 5);
        member.assistant = (i % 7) == 0;
        switch (i % 3)
        {
            case 0:
                member.participantKind = GroupParticipantKind::Human;
                member.participantProvenance = GroupParticipantProvenance::CharacterCache;
                break;
            case 1:
                member.participantKind = GroupParticipantKind::Bot;
                member.participantProvenance = GroupParticipantProvenance::PlayerBotRegistry;
                break;
            default:
                member.participantKind = GroupParticipantKind::Unknown;
                member.participantProvenance = GroupParticipantProvenance::Unknown;
                break;
        }
        observation.members.push_back(member);
    }
    return observation;
}


EncounterSpatialGeometryProviderResult EmitWorldFixtureSpatialGeometry(
    GroupRaidObservation const& group,
    EncounterObservationFrame const& encounter,
    std::uint32_t nowMs,
    std::vector<EncounterSpatialGeometry>& output)
{
    output.clear();
    if (group.partitions.size() != 1u || encounter.partitions.size() != 1u ||
        group.partitions.front().partition != encounter.partitions.front().identity)
        return EncounterSpatialGeometryProviderResult::InvalidObservation;

    EncounterSpatialGeometry geometry;
    geometry.encounter = encounter.encounter;
    geometry.sourcePartition = encounter.partitions.front().identity;
    geometry.sourceEpoch = encounter.partitions.front().epoch;
    geometry.sourceEpochDomain = EncounterSpatialEpochDomain::EncounterMapPartition;
    geometry.geometryId = 0x5101u;
    geometry.generation = 1u;
    geometry.observedAtMs = encounter.partitions.front().sampledAtMs;
    geometry.validFromMs = nowMs - 100u;
    geometry.validUntilMs = nowMs + 5000u;
    geometry.kind = EncounterSpatialGeometryKind::Circle;
    geometry.origin.x = 20.0f;
    geometry.origin.y = 30.0f;
    geometry.origin.z = 0.0f;
    geometry.radiusYards = 5.0f;
    geometry.verticalToleranceYards = 2.0f;
    output.push_back(geometry);
    return EncounterSpatialGeometryProviderResult::Produced;
}

EncounterSpatialIntentProviderResult EmitWorldFixtureSpatialIntent(
    GroupRaidObservation const& group,
    EncounterObservationFrame const& encounter,
    EncounterSpatialGeometryFrame const& geometry,
    EncounterSpatialPositionRelationFrame const& relations,
    std::uint32_t nowMs,
    std::vector<EncounterSpatialIntent>& output,
    std::vector<std::uint64_t>& incompleteActors)
{
    output.clear();
    incompleteActors.clear();
    if (geometry.geometries.size() != 1u)
        return EncounterSpatialIntentProviderResult::InvalidObservation;

    GroupRaidObservationMember const* actor = nullptr;
    for (GroupRaidObservationMember const& member : group.members)
        if (member.partition == geometry.geometries.front().sourcePartition)
        {
            actor = &member;
            break;
        }
    if (!actor || !actor->hasMapObservation ||
        !actor->mapObservation.bindingGeneration.IsValid())
        return EncounterSpatialIntentProviderResult::IncompleteObservation;

    EncounterSpatialGeometry const& shape = geometry.geometries.front();
    EncounterSpatialPositionRelation const* relation =
        FindEncounterSpatialRelation(
            relations, actor->rosterMember.guid, shape.geometryId,
            shape.generation, actor->partition);
    if (!relation || !IsResolvedEncounterSpatialPointRelation(relation->relation))
        return EncounterSpatialIntentProviderResult::IncompleteObservation;

    EncounterSpatialIntent intent;
    intent.encounter = encounter.encounter;
    intent.intentId = 0x5102u;
    intent.generation = 1u;
    intent.actorGuid = actor->rosterMember.guid;
    intent.actorBinding = actor->mapObservation.bindingGeneration;
    intent.sourcePartition = actor->partition;
    intent.geometryId = shape.geometryId;
    intent.geometryGeneration = shape.generation;
    intent.kind = EncounterSpatialIntentKind::AvoidCircle;
    intent.observedAtMs = nowMs;
    intent.validFromMs = shape.validFromMs;
    intent.validUntilMs = shape.validUntilMs;
    output.push_back(intent);
    return EncounterSpatialIntentProviderResult::Produced;
}

void TestWorldSpatialProvidersPublishMapConsumptionAndCoordinatorConstraint()
{
    using namespace PartyBotEngine;
    using namespace PartyBotEngine::GroupRaid;

    std::uint32_t const nowMs = 50000u;
    GroupIdentity const group = {0xf1005101u, 0x5101u};
    MapPartitionIdentity const partition = {33u, 0x5101u, 0x51010001u};

    // The fixture registers providers only for this test. Production catalogs
    // remain empty; all provider inputs are detached observation values.
    GroupRosterRegistry::Instance().ClearForTests();
    MapMemberPartitionRegistry::Instance().ClearForTests();
    GroupRaidObservationRegistry::Instance().ClearForTests();
    ClearEncounterObservationStoresForTests();
    EncounterSpatialGeometryFrameStore::Instance().ClearForTests();
    EncounterSpatialPositionRelationFrameStore::Instance().ClearForTests();
    EncounterSpatialIntentFrameStore::Instance().ClearForTests();
    GroupRaidSpatialGeometryProviderCatalog::Instance().ResetForTests();
    GroupRaidSpatialIntentProviderCatalog::Instance().ResetForTests();

    GroupRosterObservation roster = MakeGroupRosterObservation(
        group, 1u, nowMs, GroupRosterType::Party, 1u);
    assert(roster.members.size() == 1u);
    Guid const actorGuid = roster.members.front().guid;
    roster.members.front().participantKind = GroupParticipantKind::Bot;
    roster.members.front().participantProvenance =
        GroupParticipantProvenance::PlayerBotRegistry;
    assert(PublishGroupRosterObservationFrame({roster}) == 1u);

    GroupRosterCursor currentRoster;
    assert(CopyCurrentCompleteGroupRoster(group, currentRoster));
    assert(currentRoster.membership.IsValid());

    MapMemberPartitionObservation memberFrame;
    memberFrame.group = group;
    memberFrame.membership = currentRoster.membership;
    memberFrame.partition = partition;
    memberFrame.sampledAtMs = nowMs;
    memberFrame.completeness = ObservationCompleteness::Complete;
    MapMemberObservation member;
    member.memberGuid = actorGuid;
    member.bindingGeneration.value = 9u;
    member.validFields = MemberFieldPosition | MemberFieldCombat;
    member.x = 20.0f;
    member.y = 30.0f;
    member.z = 0.0f;
    member.orientation = 0.0f;
    member.alive = true;
    member.inCombat = true;
    memberFrame.members.push_back(member);
    assert(PublishMapMemberPartitionObservationFrame(
        partition, nowMs, {memberFrame}));

    EncounterMapPartitionObservation encounterMapFrame;
    encounterMapFrame.group = group;
    encounterMapFrame.membership = currentRoster.membership;
    encounterMapFrame.partition = partition;
    encounterMapFrame.sampledAtMs = nowMs;
    encounterMapFrame.completeness = ObservationCompleteness::Complete;
    encounterMapFrame.activity = EncounterMapActivityState::Active;
    encounterMapFrame.activityAuthoritative = true;
    assert(PublishEncounterMapPartitionObservationFrame(
        partition, nowMs, {encounterMapFrame}) ==
        EncounterMapPartitionPublishResult::Accepted);

    GroupRaidSpatialGeometryProviderCatalog& geometryCatalog =
        GroupRaidSpatialGeometryProviderCatalog::Instance();
    GroupRaidSpatialIntentProviderCatalog& intentCatalog =
        GroupRaidSpatialIntentProviderCatalog::Instance();
    std::uint32_t const geometryProviderId = 0xf151u;
    std::uint32_t const intentProviderId = 0xf152u;
    assert(geometryCatalog.RegisterProvider(
        geometryProviderId, EmitWorldFixtureSpatialGeometry));
    assert(intentCatalog.RegisterProvider(
        intentProviderId, EmitWorldFixtureSpatialIntent));

    // This is the real World barrier: it reduces current roster/Map values,
    // creates the Group-wide Encounter, then builds and publishes geometry,
    // position-relation and intent frames in production order.
    ProcessGroupRaidWorldFrame(nowMs, nowMs);

    GroupRaidObservation groupObservation;
    assert(CopyCurrentGroupRaidObservation(
        group, currentRoster.membership, nowMs,
        GroupRaidObservationDefaultMaxSourceAgeMs(), groupObservation));
    assert(groupObservation.completeness == ObservationCompleteness::Complete);
    assert(groupObservation.members.size() == 1u);
    EncounterObservationFrame encounter;
    assert(CopyCurrentEncounterObservation(
        group, currentRoster.membership, nowMs,
        EncounterObservationDefaultMaxSourceAgeMs(), encounter));
    assert(encounter.lifecycle == EncounterLifecycleState::Active);
    assert(encounter.completeness == ObservationCompleteness::Complete);

    EncounterSpatialGeometryFrame geometry;
    assert(EncounterSpatialGeometryFrameStore::Instance().CopyCurrent(
        group, currentRoster.membership, encounter.encounter,
        groupObservation.epoch, encounter.epoch, nowMs,
        MaxEncounterSpatialFrameAgeMs, geometry));
    assert(geometry.coverage == EncounterSpatialGeometryFrameCoverage::Complete);
    assert(geometry.geometries.size() == 1u);

    EncounterSpatialPositionRelationFrame relations;
    assert(EncounterSpatialPositionRelationFrameStore::Instance().CopyCurrent(
        group, currentRoster.membership, encounter.encounter,
        groupObservation.epoch, encounter.epoch, geometry.sampledAtMs,
        nowMs, MaxEncounterSpatialFrameAgeMs, relations));
    assert(relations.coverage == EncounterSpatialPositionRelationCoverage::Complete);
    assert(relations.relations.size() == 1u);
    assert(relations.relations.front().relation == EncounterSpatialPointRelation::Inside);

    EncounterSpatialIntentFrame intents;
    assert(EncounterSpatialIntentFrameStore::Instance().CopyCurrent(
        group, currentRoster.membership, encounter.encounter,
        groupObservation.epoch, encounter.epoch, geometry.sampledAtMs,
        relations.sampledAtMs, nowMs, MaxEncounterSpatialFrameAgeMs, intents));
    assert(intents.coverage == EncounterSpatialIntentCoverage::Complete);
    assert(intents.intents.size() == 1u);
    assert(intents.intents.front().kind == EncounterSpatialIntentKind::AvoidCircle);

    PartySnapshot snapshot;
    snapshot.groupId = group.coreGroupId;
    snapshot.mapId = partition.mapId;
    snapshot.instanceId = partition.instanceId;
    snapshot.epoch = 77u;
    snapshot.capturedAtMs = nowMs;
    snapshot.groupIdentity = group;
    snapshot.groupRoster = currentRoster;
    snapshot.hasCompleteGroupRoster = true;
    snapshot.groupRaidObservation = groupObservation;
    snapshot.hasGroupRaidObservation = true;

    PartyCoordinatorEncounterView localEncounter;
    localEncounter.encounterId = 0xfeed5101u; // Deliberately not the Group-wide ID.
    localEncounter.groupId = snapshot.groupId;
    localEncounter.mapId = snapshot.mapId;
    localEncounter.instanceId = snapshot.instanceId;
    localEncounter.active = true;

    HardActionConstraintSet spatialConstraints;
    assert(BuildCurrentMapLocalSpatialConstraintSet(
        snapshot, partition, actorGuid, localEncounter, nowMs,
        spatialConstraints));
    assert(spatialConstraints.coverage == HardActionConstraintCoverage::Complete);
    assert(spatialConstraints.constraints.size() == 1u);
    assert(spatialConstraints.constraints.front().kind ==
        HardActionConstraintKind::StayOutsideRadius2D);
    assert(spatialConstraints.constraints.front().encounterId ==
        localEncounter.encounterId);

    HardActionConstraintSet contentConstraints;
    HardActionConstraintSet merged;
    assert(MergeHardActionConstraintSets(
        contentConstraints, spatialConstraints, snapshot.epoch, merged));

    std::shared_ptr<PartyCoordinator> coordinator = GetOrCreatePartyCoordinator(
        snapshot.groupId, snapshot.mapId, snapshot.instanceId);
    assert(coordinator);
    coordinator->SetSnapshot(snapshot);
    std::uint64_t const incarnation = GetPartyCoordinatorIncarnationId(
        snapshot.groupId, snapshot.mapId, snapshot.instanceId);
    assert(incarnation);
    assert(PublishPartyCoordinatorHardActionConstraints(
        incarnation, snapshot.groupId, snapshot.mapId, snapshot.instanceId,
        snapshot, merged));
    PartySnapshot const* published = coordinator->GetSnapshotIfFresh(nowMs, 1000u);
    assert(published && published->hardActionConstraints.coverage ==
        HardActionConstraintCoverage::Complete);

    ThreatImpactEstimate noThreat;
    noThreat.completeness = ThreatImpactCompleteness::NoThreat;
    noThreat.snapshotEpoch = snapshot.epoch;
    ActionCandidate movement = Candidate(
        "spatial_test_move_inside_hazard", 10.0f, ActionChannel::Movement);
    movement.hasDestination = true;
    movement.destinationX = 20.0f;
    movement.destinationY = 30.0f;
    assert(EvaluateHardActionConstraints(
        published->hardActionConstraints, snapshot.epoch,
        localEncounter.encounterId, actorGuid, movement, noThreat, nowMs) ==
        HardActionConstraintResult::MovementInsideForbiddenRadius);

    ActionCandidate spell = Candidate(
        "spatial_test_non_movement_action", 20.0f, ActionChannel::GlobalCooldown);
    spell.capabilities = ActionCapabilitySpellCast;
    assert(EvaluateHardActionConstraints(
        published->hardActionConstraints, snapshot.epoch,
        localEncounter.encounterId, actorGuid, spell, noThreat, nowMs) ==
        HardActionConstraintResult::Allowed);

    // A stale snapshot/source chain cannot leak the old positive rule. Missing
    // current intent coverage becomes Movement-only Partial; other channels
    // remain usable by their own independent providers.
    HardActionConstraintSet stale;
    assert(!BuildCurrentMapLocalSpatialConstraintSet(
        snapshot, partition, actorGuid, localEncounter,
        nowMs + MaxEncounterSpatialFrameAgeMs + 1u, stale));
    assert(stale.coverage == HardActionConstraintCoverage::Partial);
    assert(stale.incompleteActionChannels ==
        (1u << static_cast<std::uint8_t>(ActionChannel::Movement)));
    assert(EvaluateHardActionConstraints(
        stale, snapshot.epoch, localEncounter.encounterId,
        actorGuid, movement, noThreat, nowMs) ==
        HardActionConstraintResult::IncompleteCoverage);
    assert(EvaluateHardActionConstraints(
        stale, snapshot.epoch, localEncounter.encounterId,
        actorGuid, spell, noThreat, nowMs) ==
        HardActionConstraintResult::Allowed);

    // An active Group-wide session whose current World frame disappears is
    // not treated as absent: spatial Movement remains fail-closed.
    BeginEncounterObservationWorldFrame();
    EndEncounterObservationWorldFrame({group});
    snapshot.hasGroupRaidObservation = false;
    HardActionConstraintSet activeUnavailable;
    assert(!BuildCurrentMapLocalSpatialConstraintSet(
        snapshot, partition, actorGuid, localEncounter, nowMs,
        activeUnavailable));
    assert(activeUnavailable.coverage == HardActionConstraintCoverage::Partial);
    assert(activeUnavailable.incompleteActionChannels ==
        (1u << static_cast<std::uint8_t>(ActionChannel::Movement)));
    assert(EvaluateHardActionConstraints(
        activeUnavailable, snapshot.epoch, localEncounter.encounterId,
        actorGuid, movement, noThreat, nowMs) ==
        HardActionConstraintResult::IncompleteCoverage);
    assert(EvaluateHardActionConstraints(
        activeUnavailable, snapshot.epoch, localEncounter.encounterId,
        actorGuid, spell, noThreat, nowMs) ==
        HardActionConstraintResult::Allowed);

    assert(intentCatalog.UnregisterProvider(intentProviderId));
    assert(geometryCatalog.UnregisterProvider(geometryProviderId));
    coordinator.reset();
    EncounterSpatialIntentFrameStore::Instance().ClearForTests();
    EncounterSpatialPositionRelationFrameStore::Instance().ClearForTests();
    EncounterSpatialGeometryFrameStore::Instance().ClearForTests();
    ClearEncounterObservationStoresForTests();

    // No active Group-wide spatial session is neutral even when the
    // ordinary open-world snapshot has no complete Group/Raid observation.
    snapshot.hasGroupRaidObservation = false;
    snapshot.groupRaidObservation = GroupRaidObservation();
    HardActionConstraintSet noSpatialEncounter;
    assert(BuildCurrentMapLocalSpatialConstraintSet(
        snapshot, partition, actorGuid, localEncounter, nowMs,
        noSpatialEncounter));
    assert(noSpatialEncounter.coverage == HardActionConstraintCoverage::NotConfigured);
    assert(EvaluateHardActionConstraints(
        noSpatialEncounter, snapshot.epoch, localEncounter.encounterId,
        actorGuid, movement, noThreat, nowMs) ==
        HardActionConstraintResult::Allowed);

    GroupRaidObservationRegistry::Instance().ClearForTests();
    MapMemberPartitionRegistry::Instance().ClearForTests();
    GroupRosterRegistry::Instance().ClearForTests();
}

void TestGroupRosterAcceptsFiveTwentyFortyMembersAndPreservesUnknown()
{
    using namespace PartyBotEngine::GroupRaid;
    const std::size_t counts[] = {5, 20, 40};
    for (std::size_t n = 0; n < sizeof(counts) / sizeof(counts[0]); ++n)
    {
        GroupIdentity group;
        group.coreGroupId = static_cast<std::uint32_t>(71100 + n);
        group.generation = 1;
        GroupRosterType const type = counts[n] == 5
            ? GroupRosterType::Party : GroupRosterType::Raid;
        GroupRosterObservation observation = MakeGroupRosterObservation(
            group, 1, 100, type, counts[n]);

        std::reverse(observation.members.begin(), observation.members.end());
        GroupRosterCursor cursor;
        assert(ApplyGroupRosterObservation(cursor, observation) ==
            GroupRosterApplyResult::AcceptedComplete);
        assert(cursor.hasCompleteRoster);
        assert(cursor.members.size() == counts[n]);
        assert(cursor.membership.value == 1);
        for (std::size_t i = 1; i < cursor.members.size(); ++i)
            assert(cursor.members[i - 1].guid < cursor.members[i].guid);

        bool foundUnknown = false;
        for (auto const& member : cursor.members)
            if (member.participantKind == GroupParticipantKind::Unknown)
            {
                foundUnknown = true;
                assert(member.participantProvenance ==
                    GroupParticipantProvenance::Unknown);
            }
        assert(foundUnknown);
    }
}

void TestGroupRosterMembershipGenerationTracksOnlyGuidSetChanges()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 71110;
    group.generation = 1;
    GroupRosterCursor cursor;
    GroupRosterObservation observation = MakeGroupRosterObservation(
        group, 1, 100, GroupRosterType::Raid, 20);
    assert(ApplyGroupRosterObservation(cursor, observation) ==
        GroupRosterApplyResult::AcceptedComplete);
    assert(cursor.membership.value == 1);

    std::reverse(observation.members.begin(), observation.members.end());
    observation.epoch.value = 2;
    observation.sampledAtMs = 200;
    for (auto& member : observation.members)
        member.subgroup = static_cast<std::uint8_t>((member.subgroup + 1) % 8);
    assert(ApplyGroupRosterObservation(cursor, observation) ==
        GroupRosterApplyResult::AcceptedComplete);
    assert(cursor.membership.value == 1);
    assert(cursor.epoch.value == 2);
    assert(cursor.members.front().guid == 100001);
    assert(cursor.members.front().subgroup == 1);

    observation.epoch.value = 3;
    observation.sampledAtMs = 300;
    GroupRosterMember joined = observation.members.back();
    joined.guid = 200001;
    joined.name = "JoinedMember";
    observation.members.push_back(joined);
    assert(ApplyGroupRosterObservation(cursor, observation) ==
        GroupRosterApplyResult::AcceptedComplete);
    assert(cursor.membership.value == 2 && cursor.members.size() == 21);

    observation.epoch.value = 4;
    observation.sampledAtMs = 400;
    observation.members.erase(
        std::find_if(observation.members.begin(), observation.members.end(),
            [](GroupRosterMember const& member) { return member.guid == 100001; }));
    assert(ApplyGroupRosterObservation(cursor, observation) ==
        GroupRosterApplyResult::AcceptedComplete);
    assert(cursor.membership.value == 3 && cursor.members.size() == 20);
}

void TestGroupRosterIncompleteObservationNeverErasesLastCompleteRoster()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 71111;
    group.generation = 1;
    GroupRosterCursor cursor;
    GroupRosterObservation complete = MakeGroupRosterObservation(
        group, 1, 100, GroupRosterType::Raid, 40);
    assert(ApplyGroupRosterObservation(cursor, complete) ==
        GroupRosterApplyResult::AcceptedComplete);
    std::vector<GroupRosterMember> const lastComplete = cursor.members;

    GroupRosterObservation partial = complete;
    partial.epoch.value = 2;
    partial.sampledAtMs = 200;
    partial.completeness = ObservationCompleteness::Partial;
    partial.members.resize(5);
    assert(ApplyGroupRosterObservation(cursor, partial) ==
        GroupRosterApplyResult::AcceptedIncomplete);
    assert(cursor.completeness == ObservationCompleteness::Partial);
    assert(cursor.membership.value == 1);
    assert(cursor.members.size() == 40);
    assert(SameGroupRosterIdentitySet(cursor.members, lastComplete));

    GroupRosterObservation unknown = complete;
    unknown.epoch.value = 3;
    unknown.sampledAtMs = 300;
    unknown.completeness = ObservationCompleteness::Unknown;
    unknown.members.clear();
    assert(ApplyGroupRosterObservation(cursor, unknown) ==
        GroupRosterApplyResult::AcceptedIncomplete);
    assert(cursor.membership.value == 1 && cursor.members.size() == 40);
    assert(cursor.completeness == ObservationCompleteness::Unknown);

    GroupRosterObservation next = MakeGroupRosterObservation(
        group, 4, 400, GroupRosterType::Raid, 21);
    assert(ApplyGroupRosterObservation(cursor, next) ==
        GroupRosterApplyResult::AcceptedComplete);
    assert(cursor.membership.value == 2 && cursor.members.size() == 21);
}

void TestGroupRosterRejectsMalformedDuplicateAndOversizedRows()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 71112;
    group.generation = 1;
    GroupRosterCursor cursor;
    GroupRosterObservation observation = MakeGroupRosterObservation(
        group, 1, 100, GroupRosterType::Party, 5);

    GroupRosterObservation invalid = observation;
    invalid.members.clear();
    assert(ApplyGroupRosterObservation(cursor, invalid) ==
        GroupRosterApplyResult::EmptyRoster);
    assert(!cursor.initialized);

    invalid = observation;
    invalid.members[1].guid = invalid.members[0].guid;
    assert(ApplyGroupRosterObservation(cursor, invalid) ==
        GroupRosterApplyResult::DuplicateMember);

    invalid = observation;
    invalid.members[0].guid = 0;
    assert(ApplyGroupRosterObservation(cursor, invalid) ==
        GroupRosterApplyResult::InvalidMember);

    invalid = observation;
    invalid.members[0].subgroup = 1;
    assert(ApplyGroupRosterObservation(cursor, invalid) ==
        GroupRosterApplyResult::InvalidMember);

    invalid = MakeGroupRosterObservation(
        group, 1, 100, GroupRosterType::Party, 6);
    assert(ApplyGroupRosterObservation(cursor, invalid) ==
        GroupRosterApplyResult::PartyRosterTooLarge);

    invalid = MakeGroupRosterObservation(
        group, 1, 100, GroupRosterType::Raid, 41);
    assert(ApplyGroupRosterObservation(cursor, invalid) ==
        GroupRosterApplyResult::TooManyMembers);

    invalid = observation;
    invalid.members[0].participantKind = GroupParticipantKind::Bot;
    invalid.members[0].participantProvenance = GroupParticipantProvenance::CharacterCache;
    assert(ApplyGroupRosterObservation(cursor, invalid) ==
        GroupRosterApplyResult::InvalidMember);

    invalid = observation;
    invalid.rosterType = static_cast<GroupRosterType>(255);
    assert(ApplyGroupRosterObservation(cursor, invalid) ==
        GroupRosterApplyResult::InvalidRosterType);
    assert(!cursor.initialized);
}

void TestGroupRosterRejectsWrongGroupStaleEpochAndStaleTimeAtomically()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 71113;
    group.generation = 1;
    GroupRosterCursor cursor;
    GroupRosterObservation observation = MakeGroupRosterObservation(
        group, 10, 0xfffffffeu, GroupRosterType::Raid, 5);
    assert(ApplyGroupRosterObservation(cursor, observation) ==
        GroupRosterApplyResult::AcceptedComplete);

    GroupRosterObservation delayed = observation;
    delayed.epoch.value = 11;
    delayed.sampledAtMs = 0xfffffffdu;
    assert(ApplyGroupRosterObservation(cursor, delayed) ==
        GroupRosterApplyResult::StaleSampleTime);
    assert(cursor.epoch.value == 10 && cursor.membership.value == 1);

    GroupRosterObservation wrapped = observation;
    wrapped.epoch.value = 11;
    wrapped.sampledAtMs = 1;
    assert(ApplyGroupRosterObservation(cursor, wrapped) ==
        GroupRosterApplyResult::AcceptedComplete);

    GroupRosterObservation oldEpoch = wrapped;
    oldEpoch.epoch.value = 10;
    oldEpoch.sampledAtMs = 2;
    assert(ApplyGroupRosterObservation(cursor, oldEpoch) ==
        GroupRosterApplyResult::OutOfOrderEpoch);
    assert(cursor.epoch.value == 11 && cursor.sampledAtMs == 1);

    GroupRosterObservation foreign = wrapped;
    foreign.group.generation = 2;
    foreign.epoch.value = 12;
    foreign.sampledAtMs = 2;
    assert(ApplyGroupRosterObservation(cursor, foreign) ==
        GroupRosterApplyResult::WrongGroup);
    assert(cursor.group.generation == 1);
}

void TestMemberBindingGenerationIsIndependentAndMonotonic()
{
    using namespace PartyBotEngine::GroupRaid;
    MemberBindingCursor cursor;
    assert(AdvanceMemberBindingGeneration(cursor, 88001) ==
        MemberBindingApplyResult::Initialized);
    assert(cursor.generation.value == 1);
    assert(AdvanceMemberBindingGeneration(cursor, 88001) ==
        MemberBindingApplyResult::Rebound);
    assert(cursor.generation.value == 2);
    assert(AdvanceMemberBindingGeneration(cursor, 88002) ==
        MemberBindingApplyResult::WrongMember);
    assert(cursor.generation.value == 2);

    cursor.generation.value = std::numeric_limits<std::uint64_t>::max();
    assert(AdvanceMemberBindingGeneration(cursor, 88001) ==
        MemberBindingApplyResult::GenerationExhausted);
    assert(cursor.generation.value == std::numeric_limits<std::uint64_t>::max());
    assert(AdvanceMemberBindingGeneration(cursor, 0) ==
        MemberBindingApplyResult::InvalidMember);
}


PartyBotEngine::GroupRaid::MapMemberObservation MakeMapMemberObservation(
    PartyBotEngine::Guid guid,
    std::uint64_t binding, std::uint32_t validFields)
{
    using namespace PartyBotEngine::GroupRaid;
    MapMemberObservation observation;
    observation.memberGuid = guid;
    observation.bindingGeneration.value = binding;
    observation.validFields = validFields;
    if (validFields & MemberFieldAuras)
        observation.auraCompleteness = ObservationCompleteness::Complete;
    if (validFields & MemberFieldHealthResources)
    {
        observation.health = 80;
        observation.maxHealth = 100;
        observation.power = 30;
        observation.maxPower = 60;
    }
    if (validFields & MemberFieldPosition)
    {
        observation.x = 1.0f;
        observation.y = 2.0f;
        observation.z = 3.0f;
        observation.orientation = 0.5f;
    }
    if (validFields & MemberFieldCombat)
    {
        observation.alive = true;
        observation.inCombat = false;
    }
    if (validFields & MemberFieldHealerIdentity)
        observation.classId = 1u;
    return observation;
}

void TestMapMemberPartitionCursorFencesIdentityMembershipAndFreshness()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 72100;
    group.generation = 3;
    MapPartitionIdentity partition;
    partition.mapId = 0;
    partition.instanceId = 0;
    partition.lifetimeGeneration = 9;

    MapMemberPartitionObservation observation;
    observation.group = group;
    observation.membership.value = 4;
    observation.partition = partition;
    observation.epoch.value = 1;
    observation.sampledAtMs = 100;
    observation.completeness = ObservationCompleteness::Complete;
    observation.members.push_back(MakeMapMemberObservation(
        90002, 1, MemberFieldHealthResources | MemberFieldCombat));
    observation.members.push_back(MakeMapMemberObservation(
        90001, 1, MemberFieldHealthResources | MemberFieldPosition));

    MapMemberPartitionCursor cursor;
    assert(ApplyMapMemberPartitionObservation(cursor, observation) ==
        MapMemberPartitionApplyResult::AcceptedComplete);
    assert(cursor.hasCompleteObservation && cursor.members.size() == 2);
    assert(cursor.members.front().memberGuid == 90001);

    // Unknown/Partial means missing local fields are not absent members.
    // Preserve the last complete local partition while advancing freshness.
    observation.epoch.value = 2;
    observation.sampledAtMs = 200;
    observation.completeness = ObservationCompleteness::Partial;
    observation.members.clear();
    assert(ApplyMapMemberPartitionObservation(cursor, observation) ==
        MapMemberPartitionApplyResult::AcceptedIncomplete);
    assert(cursor.hasCompleteObservation && cursor.members.size() == 2);
    assert(cursor.epoch.value == 2);

    // A new membership generation invalidates every previously complete row,
    // even when the new publication is incomplete.
    observation.membership.value = 5;
    observation.epoch.value = 3;
    observation.sampledAtMs = 300;
    observation.completeness = ObservationCompleteness::Unknown;
    assert(ApplyMapMemberPartitionObservation(cursor, observation) ==
        MapMemberPartitionApplyResult::AcceptedIncomplete);
    assert(!cursor.hasCompleteObservation && cursor.members.empty());

    MapMemberPartitionObservation stale = observation;
    stale.membership.value = 4;
    stale.epoch.value = 4;
    stale.sampledAtMs = 400;
    assert(ApplyMapMemberPartitionObservation(cursor, stale) ==
        MapMemberPartitionApplyResult::StaleMembership);

    MapMemberPartitionObservation foreign = observation;
    foreign.membership.value = 5;
    foreign.partition.lifetimeGeneration = 10;
    foreign.epoch.value = 4;
    foreign.sampledAtMs = 400;
    assert(ApplyMapMemberPartitionObservation(cursor, foreign) ==
        MapMemberPartitionApplyResult::WrongPartition);

    MapMemberPartitionObservation outOfOrder = observation;
    outOfOrder.membership.value = 5;
    outOfOrder.epoch.value = 2;
    outOfOrder.sampledAtMs = 500;
    assert(ApplyMapMemberPartitionObservation(cursor, outOfOrder) ==
        MapMemberPartitionApplyResult::OutOfOrderEpoch);
}

void TestMapMemberPartitionRejectsMalformedDuplicateAndStaleBindings()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupIdentity group;
    group.coreGroupId = 72101;
    group.generation = 1;
    MapPartitionIdentity partition;
    partition.mapId = 1;
    partition.instanceId = 77;
    partition.lifetimeGeneration = 2;

    MapMemberPartitionObservation observation;
    observation.group = group;
    observation.membership.value = 1;
    observation.partition = partition;
    observation.epoch.value = 1;
    observation.sampledAtMs = 100;
    observation.completeness = ObservationCompleteness::Complete;
    observation.members.push_back(MakeMapMemberObservation(
        91001, 2, MemberFieldHealthResources));

    MapMemberPartitionCursor cursor;
    assert(ApplyMapMemberPartitionObservation(cursor, observation) ==
        MapMemberPartitionApplyResult::AcceptedComplete);

    observation.epoch.value = 2;
    observation.sampledAtMs = 200;
    observation.members.front().bindingGeneration.value = 1;
    assert(ApplyMapMemberPartitionObservation(cursor, observation) ==
        MapMemberPartitionApplyResult::StaleBinding);

    observation.epoch.value = 3;
    observation.sampledAtMs = 300;
    observation.members.front().bindingGeneration.value = 3;
    observation.members.push_back(observation.members.front());
    assert(ApplyMapMemberPartitionObservation(cursor, observation) ==
        MapMemberPartitionApplyResult::DuplicateMember);

    observation.members.pop_back();
    observation.epoch.value = 4;
    observation.sampledAtMs = 400;
    observation.members.front().validFields |= (1u << 31);
    assert(ApplyMapMemberPartitionObservation(cursor, observation) ==
        MapMemberPartitionApplyResult::InvalidMember);

    observation.members.front().validFields = MemberFieldPosition;
    observation.members.front().bindingGeneration.value = 3;
    observation.members.front().x = std::numeric_limits<float>::quiet_NaN();
    observation.epoch.value = 5;
    observation.sampledAtMs = 500;
    assert(ApplyMapMemberPartitionObservation(cursor, observation) ==
        MapMemberPartitionApplyResult::InvalidMember);
}

void TestMapMemberPartitionRegistryFencesStaleFramesAndRetiredMapWriters()
{
    using namespace PartyBotEngine::GroupRaid;
    MapMemberPartitionRegistry& registry = MapMemberPartitionRegistry::Instance();
    registry.ClearForTests();

    GroupIdentity group;
    group.coreGroupId = 73200;
    group.generation = 4;
    MapPartitionIdentity firstMap;
    firstMap.mapId = 33;
    firstMap.instanceId = 101;
    firstMap.lifetimeGeneration = 100;

    MapMemberPartitionObservation first;
    first.group = group;
    first.membership.value = 7;
    first.partition = firstMap;
    first.completeness = ObservationCompleteness::Complete;
    first.members.push_back(MakeMapMemberObservation(
        92001, 2, KnownMemberObservationFieldMask()));
    std::vector<MapMemberPartitionObservation> frame(1, first);
    assert(registry.PublishFrame(firstMap, 1000, frame) ==
        MapMemberPartitionRegistry::PublishResult::Accepted);

    MapMemberPartitionCursor copied;
    assert(registry.CopyCurrentComplete(group, firstMap, copied));
    assert(copied.members.size() == 1);
    assert(copied.members.front().bindingGeneration.value == 2);

    // A malformed newer lifetime cannot evict a valid current partition.
    MapPartitionIdentity malformedMap = firstMap;
    malformedMap.lifetimeGeneration = 101;
    MapMemberPartitionObservation malformed = first;
    malformed.partition = malformedMap;
    malformed.members.front().validFields |= (1u << 31);
    std::vector<MapMemberPartitionObservation> malformedFrame(1, malformed);
    assert(registry.PublishFrame(malformedMap, 5, malformedFrame) ==
        MapMemberPartitionRegistry::PublishResult::InvalidObservation);
    assert(registry.CopyCurrentComplete(group, firstMap, copied));
    assert(copied.members.front().bindingGeneration.value == 2);

    assert(registry.PublishFrame(firstMap, 900, frame) ==
        MapMemberPartitionRegistry::PublishResult::StaleSampleTime);
    assert(registry.CopyCurrentComplete(group, firstMap, copied));
    assert(copied.sampledAtMs == 1000);

    // Map::Remove makes this shard incomplete while retaining a binding fence.
    assert(registry.InvalidateMember(firstMap, 92001, 2, 3, 1100));
    std::vector<MapMemberPartitionCursor> partitions;
    assert(registry.CopyPartitionsForGroup(group, partitions) == 1);
    assert(partitions.front().completeness == ObservationCompleteness::Partial);
    assert(partitions.front().members.front().bindingGeneration.value == 3);

    MapMemberPartitionObservation staleBinding = first;
    staleBinding.members.front().bindingGeneration.value = 2;
    frame.assign(1, staleBinding);
    assert(registry.PublishFrame(firstMap, 1200, frame) ==
        MapMemberPartitionRegistry::PublishResult::StaleBinding);
    assert(registry.CopyPartitionsForGroup(group, partitions) == 1);
    assert(partitions.front().completeness == ObservationCompleteness::Partial);

    MapMemberPartitionObservation rebound = first;
    rebound.members.front().bindingGeneration.value = 4;
    frame.assign(1, rebound);
    assert(registry.PublishFrame(firstMap, 1300, frame) ==
        MapMemberPartitionRegistry::PublishResult::Accepted);
    assert(registry.CopyCurrentComplete(group, firstMap, copied));
    assert(copied.members.front().bindingGeneration.value == 4);

    // A new Map object reusing the same map/instance supersedes the old one.
    MapPartitionIdentity replacementMap = firstMap;
    replacementMap.lifetimeGeneration = 102;
    MapMemberPartitionObservation replacement = first;
    replacement.partition = replacementMap;
    replacement.members.front().bindingGeneration.value = 4;
    frame.assign(1, replacement);
    assert(registry.PublishFrame(replacementMap, 10, frame) ==
        MapMemberPartitionRegistry::PublishResult::Accepted);
    assert(registry.PublishFrame(firstMap, 1400, frame) ==
        MapMemberPartitionRegistry::PublishResult::StalePartition);
    assert(!registry.RetirePartition(firstMap));
    assert(registry.CopyCurrentComplete(group, replacementMap, copied));
    assert(copied.members.front().bindingGeneration.value == 4);

    assert(registry.RetirePartition(replacementMap));
    assert(!registry.CopyCurrentComplete(group, replacementMap, copied));
    assert(registry.PublishFrame(replacementMap, 20, frame) ==
        MapMemberPartitionRegistry::PublishResult::RetiredPartition);

    MapPartitionIdentity thirdMap = replacementMap;
    thirdMap.lifetimeGeneration = 103;
    MapMemberPartitionObservation third = replacement;
    third.partition = thirdMap;
    third.members.front().bindingGeneration.value = 5;
    frame.assign(1, third);
    assert(registry.PublishFrame(thirdMap, 30, frame) ==
        MapMemberPartitionRegistry::PublishResult::Accepted);
    assert(!registry.RetirePartition(replacementMap));
    assert(registry.CopyCurrentComplete(group, thirdMap, copied));
    assert(copied.members.front().bindingGeneration.value == 5);

    // Empty frames clear one Map's rows without fabricating a Group-wide empty.
    std::vector<MapMemberPartitionObservation> empty;
    assert(registry.PublishFrame(thirdMap, 40, empty) ==
        MapMemberPartitionRegistry::PublishResult::Accepted);
    assert(registry.CopyPartitionsForGroup(group, partitions) == 0);
    registry.ClearForTests();
}

void TestMapMemberPartitionRegistryRetainsIndependentConcurrentMapFrames()
{
    using namespace PartyBotEngine::GroupRaid;
    MapMemberPartitionRegistry& registry = MapMemberPartitionRegistry::Instance();
    registry.ClearForTests();
    GroupIdentity group;
    group.coreGroupId = 73201;
    group.generation = 1;

    MapPartitionIdentity firstMap;
    firstMap.mapId = 1;
    firstMap.instanceId = 0;
    firstMap.lifetimeGeneration = 201;
    MapPartitionIdentity secondMap;
    secondMap.mapId = 2;
    secondMap.instanceId = 55;
    secondMap.lifetimeGeneration = 202;

    MapMemberPartitionObservation first;
    first.group = group;
    first.membership.value = 1;
    first.partition = firstMap;
    first.completeness = ObservationCompleteness::Complete;
    first.members.push_back(MakeMapMemberObservation(
        93001, 1, KnownMemberObservationFieldMask()));
    MapMemberPartitionObservation second = first;
    second.partition = secondMap;
    second.members.clear();
    second.members.push_back(MakeMapMemberObservation(
        93002, 1, KnownMemberObservationFieldMask()));

    std::atomic<bool> firstOk(true);
    std::atomic<bool> secondOk(true);
    std::thread firstWriter([&]()
    {
        std::vector<MapMemberPartitionObservation> values(1, first);
        for (std::uint32_t tick = 1; tick <= 100; ++tick)
            if (registry.PublishFrame(firstMap, tick, values) !=
                MapMemberPartitionRegistry::PublishResult::Accepted)
                firstOk.store(false);
    });
    std::thread secondWriter([&]()
    {
        std::vector<MapMemberPartitionObservation> values(1, second);
        for (std::uint32_t tick = 1; tick <= 100; ++tick)
            if (registry.PublishFrame(secondMap, tick, values) !=
                MapMemberPartitionRegistry::PublishResult::Accepted)
                secondOk.store(false);
    });
    firstWriter.join();
    secondWriter.join();

    std::vector<MapMemberPartitionCursor> partitions;
    assert(firstOk.load() && secondOk.load());
    assert(registry.CopyPartitionsForGroup(group, partitions) == 2);
    assert(partitions[0].members.size() == 1);
    assert(partitions[1].members.size() == 1);
    assert(partitions[0].partition != partitions[1].partition);
    assert(registry.RetirePartition(firstMap));
    assert(registry.CopyPartitionsForGroup(group, partitions) == 1);
    assert(partitions.front().partition == secondMap);
    registry.ClearForTests();
}
void TestMapMemberPartitionRegistryExpiresStaleFramesAcrossClockWrap()
{
    using namespace PartyBotEngine::GroupRaid;
    MapMemberPartitionRegistry& registry = MapMemberPartitionRegistry::Instance();
    registry.ClearForTests();
    GroupIdentity group;
    group.coreGroupId = 73202;
    group.generation = 1;
    MapPartitionIdentity partition;
    partition.mapId = 33;
    partition.instanceId = 88;
    partition.lifetimeGeneration = 300;
    MapMemberPartitionObservation observation;
    observation.group = group;
    observation.membership.value = 1;
    observation.partition = partition;
    observation.completeness = ObservationCompleteness::Complete;
    observation.members.push_back(MakeMapMemberObservation(
        94001, 10, KnownMemberObservationFieldMask()));
    std::vector<MapMemberPartitionObservation> frame(1, observation);
    assert(registry.PublishFrame(partition, 0xfffffff0u, frame) ==
        MapMemberPartitionRegistry::PublishResult::Accepted);
    assert(registry.ExpireStalePartitions(0x20u, 100u) == 0);
    std::vector<MapMemberPartitionCursor> partitions;
    assert(registry.CopyPartitionsForGroup(group, partitions) == 1);
    assert(partitions.front().completeness == ObservationCompleteness::Complete);
    assert(partitions.front().epoch.value == 1);
    assert(registry.ExpireStalePartitions(0x90u, 100u) == 1);
    assert(registry.CopyPartitionsForGroup(group, partitions) == 1);
    assert(partitions.front().completeness == ObservationCompleteness::Unknown);
    assert(!partitions.front().hasCompleteObservation);
    assert(partitions.front().members.empty());
    assert(partitions.front().epoch.value == 1);
    assert(partitions.front().sampledAtMs == 0x90u);
    assert(registry.PublishFrame(partition, 0x80u, frame) ==
        MapMemberPartitionRegistry::PublishResult::StaleSampleTime);
    assert(registry.ExpireStalePartitions(0x91u, 0x80000000u) == 0);
    assert(registry.PublishFrame(partition, 0x91u, frame) ==
        MapMemberPartitionRegistry::PublishResult::Accepted);
    MapMemberPartitionCursor current;
    assert(registry.CopyCurrentComplete(group, partition, current));
    assert(current.epoch.value == 2);
    assert(current.members.size() == 1);
    registry.ClearForTests();
}
void TestMapMemberPartitionRegistryExpiresEachGroupCursorIndependently()
{
    using namespace PartyBotEngine::GroupRaid;
    MapMemberPartitionRegistry& registry = MapMemberPartitionRegistry::Instance();
    registry.ClearForTests();
    MapPartitionIdentity partition;
    partition.mapId = 33;
    partition.instanceId = 89;
    partition.lifetimeGeneration = 301;
    GroupIdentity firstGroup;
    firstGroup.coreGroupId = 73203;
    firstGroup.generation = 1;
    GroupIdentity secondGroup;
    secondGroup.coreGroupId = 73204;
    secondGroup.generation = 1;
    MapMemberPartitionObservation first;
    first.group = firstGroup;
    first.membership.value = 1;
    first.partition = partition;
    first.completeness = ObservationCompleteness::Complete;
    first.members.push_back(MakeMapMemberObservation(
        94002, 20, KnownMemberObservationFieldMask()));
    MapMemberPartitionObservation second = first;
    second.group = secondGroup;
    second.members.clear();
    second.members.push_back(MakeMapMemberObservation(
        94003, 30, KnownMemberObservationFieldMask()));
    std::vector<MapMemberPartitionObservation> frame;
    frame.push_back(first);
    frame.push_back(second);
    assert(registry.PublishFrame(partition, 1000u, frame) ==
        MapMemberPartitionRegistry::PublishResult::Accepted);
    assert(registry.InvalidateMember(partition, 94002, 20, 21, 5500u));
    assert(registry.ExpireStalePartitions(6101u, 5000u) == 1);
    std::vector<MapMemberPartitionCursor> firstPartitions;
    std::vector<MapMemberPartitionCursor> secondPartitions;
    assert(registry.CopyPartitionsForGroup(firstGroup, firstPartitions) == 1);
    assert(firstPartitions.front().completeness == ObservationCompleteness::Partial);
    assert(firstPartitions.front().sampledAtMs == 5500u);
    assert(registry.CopyPartitionsForGroup(secondGroup, secondPartitions) == 1);
    assert(secondPartitions.front().completeness == ObservationCompleteness::Unknown);
    assert(!secondPartitions.front().hasCompleteObservation);
    assert(secondPartitions.front().members.empty());
    assert(secondPartitions.front().sampledAtMs == 6101u);
    registry.ClearForTests();
}
void TestGroupRosterRegistryPublishesOnlyCurrentCompleteGeneration()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupRosterRegistry& registry = GroupRosterRegistry::Instance();
    registry.ClearForTests();

    GroupIdentity firstIdentity;
    firstIdentity.coreGroupId = 71300;
    firstIdentity.generation = 1;
    GroupRosterObservation first = MakeGroupRosterObservation(
        firstIdentity, 1, 100, GroupRosterType::Party, 5);
    std::vector<GroupRosterObservation> frame;
    frame.push_back(first);
    assert(registry.PublishFrame(frame) == 1);

    GroupRosterCursor current;
    assert(registry.CopyCurrentComplete(firstIdentity, current));
    assert(current.hasCompleteRoster && current.members.size() == 5);
    assert(current.membership.value == 1);

    GroupIdentity replacementIdentity = firstIdentity;
    replacementIdentity.generation = 2;
    GroupRosterObservation replacement = MakeGroupRosterObservation(
        replacementIdentity, 1, 200, GroupRosterType::Party, 5);
    frame.clear();
    frame.push_back(replacement);
    assert(registry.PublishFrame(frame) == 1);
    assert(!registry.CopyCurrentComplete(firstIdentity, current));
    assert(registry.CopyCurrentComplete(replacementIdentity, current));
    assert(current.group == replacementIdentity);
    assert(current.membership.value == 1);

    // A Group absent from the next World capture is removed rather than
    // leaving a stale roster visible to Map workers.
    frame.clear();
    assert(registry.PublishFrame(frame) == 0);
    assert(!registry.CopyCurrentComplete(replacementIdentity, current));
    registry.ClearForTests();
}

void TestPartySnapshotGroupObservationViewIsEngineOwnedAndFailClosed()
{
    using namespace PartyBotEngine;
    using namespace PartyBotEngine::GroupRaid;

    GroupRosterRegistry& rosterRegistry = GroupRosterRegistry::Instance();
    GroupRaidObservationRegistry& observationRegistry =
        GroupRaidObservationRegistry::Instance();
    rosterRegistry.ClearForTests();
    observationRegistry.ClearForTests();

    GroupIdentity group;
    group.coreGroupId = 71388u;
    group.generation = 4u;
    std::vector<GroupRosterObservation> frame;
    frame.push_back(MakeGroupRosterObservation(
        group, 1u, 1000u, GroupRosterType::Party, 5u));
    assert(rosterRegistry.PublishFrame(frame) == 1u);

    GroupRosterCursor roster;
    assert(rosterRegistry.CopyCurrentComplete(group, roster));
    std::vector<MapMemberPartitionCursor> noPartitions;
    assert(observationRegistry.ReduceAndPublish(
        roster, noPartitions, 1100u) ==
        GroupRaidReductionResult::AcceptedPartial);

    PartySnapshotGroupObservationView current =
        CapturePartySnapshotGroupObservation(group, 1100u);
    assert(current.group == group);
    assert(current.hasCompleteGroupRoster);
    assert(current.groupRoster.membership.value == 1u);
    assert(current.groupRoster.members.size() == 5u);
    assert(current.hasGroupRaidObservation);
    assert(current.groupRaidObservation.group == group);
    assert(current.groupRaidObservation.membership ==
        current.groupRoster.membership);

    PartySnapshot snapshot;
    snapshot.groupIdentity = group;
    snapshot.hasCompleteGroupRoster = current.hasCompleteGroupRoster;
    snapshot.groupRoster = current.groupRoster;
    snapshot.hasGroupRaidObservation = current.hasGroupRaidObservation;
    snapshot.groupRaidObservation = current.groupRaidObservation;
    assert(MatchesPartySnapshotGroupObservation(snapshot, current));

    snapshot.groupRoster.members.front().name = "Changed";
    assert(!MatchesPartySnapshotGroupObservation(snapshot, current));
    snapshot.groupRoster = current.groupRoster;
    ++snapshot.groupRaidObservation.epoch.value;
    assert(!MatchesPartySnapshotGroupObservation(snapshot, current));
    snapshot.groupRaidObservation = current.groupRaidObservation;

    // The current complete roster remains visible, but the 5-second
    // Group/Raid source-age gate rejects an expired observation.
    PartySnapshotGroupObservationView stale =
        CapturePartySnapshotGroupObservation(group, 7000u);
    assert(stale.hasCompleteGroupRoster);
    assert(!stale.hasGroupRaidObservation);
    assert(!MatchesPartySnapshotGroupObservation(snapshot, stale));

    GroupIdentity replacement = group;
    ++replacement.generation;
    PartySnapshotGroupObservationView wrongGeneration =
        CapturePartySnapshotGroupObservation(replacement, 1100u);
    assert(wrongGeneration.group == replacement);
    assert(!wrongGeneration.hasCompleteGroupRoster);
    assert(!wrongGeneration.hasGroupRaidObservation);
    assert(!MatchesPartySnapshotGroupObservation(snapshot, wrongGeneration));

    GroupIdentity invalid;
    PartySnapshotGroupObservationView missing =
        CapturePartySnapshotGroupObservation(invalid, 1100u);
    assert(!missing.hasCompleteGroupRoster);
    assert(!missing.hasGroupRaidObservation);
    assert(!MatchesPartySnapshotGroupObservation(snapshot, missing));

    rosterRegistry.ClearForTests();
    observationRegistry.ClearForTests();
}

void TestGroupRaidWorldFrameCoordinatorRetiresAbsentAuthorities()
{
    using namespace PartyBotEngine;
    using namespace PartyBotEngine::GroupRaid;

    // A World frame with no current complete roster must retire the prior
    // process-wide authority, preserving its generation tombstone.
    GroupRosterRegistry::Instance().ClearForTests();
    MapMemberPartitionRegistry::Instance().ClearForTests();
    GroupRaidObservationRegistry::Instance().ClearForTests();

    GroupIdentity group;
    group.coreGroupId = 0xf00000e1u;
    group.generation = 0x1234u;
    GroupRaidAssignmentAuthorityRegistry& registry =
        GroupRaidAssignmentAuthorityRegistry::Instance();
    std::shared_ptr<GroupRaidAssignmentAuthority> authority = registry.Acquire(group);
    assert(authority);

    ProcessGroupRaidWorldFrame(1000u, 1000u);

    assert(!registry.GetExisting(group));
    assert(!registry.Acquire(group));
    GroupRosterRegistry::Instance().ClearForTests();
    MapMemberPartitionRegistry::Instance().ClearForTests();
    GroupRaidObservationRegistry::Instance().ClearForTests();
}

void TestObservedDamageNotificationRoutesOnlyExactActiveEncounterShard()
{
    using namespace PartyBotEngine;

    std::uint32_t const groupId = 8123457u;
    std::uint32_t const mapId = 33u;
    std::uint32_t const instanceId = 9998u;
    std::shared_ptr<PartyCoordinator> coordinator =
        PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
    assert(coordinator);

    PartySnapshot snapshot;
    snapshot.groupId = groupId;
    snapshot.mapId = mapId;
    snapshot.instanceId = instanceId;
    snapshot.epoch = 1u;
    PartyMemberSnapshot member;
    member.guid = 900111u;
    member.online = true;
    member.alive = true;
    member.inCombat = true;
    member.health = 900u;
    member.maxHealth = 1000u;
    snapshot.members.push_back(member);
    assert(coordinator->ObserveEncounter(snapshot, 1000u, 30000u).kind ==
        EncounterTransitionKind::Started);

    ObservedDamageEvent event;
    event.groupId = groupId;
    event.mapId = mapId;
    event.instanceId = instanceId;
    event.targetGuid = member.guid;
    event.attackerGuid = 700111u;
    event.damageAmount = 40u;
    event.healthBefore = 900u;
    event.healthAfter = 860u;
    event.occurredAtMs = 1500u;
    assert(NotifyObservedDamage(event));

    std::vector<ObservedDamageEvent> copied;
    assert(coordinator->CopyRecentEncounterObservedDamageEvents(
        2000u, 1000u, copied));
    assert(copied.size() == 1u);
    assert(copied.front().targetGuid == member.guid);
    assert(copied.front().groupId == groupId);
    assert(copied.front().mapId == mapId);
    assert(copied.front().instanceId == instanceId);

    ObservedDamageEvent wrongMap = event;
    wrongMap.mapId = mapId + 1u;
    assert(!NotifyObservedDamage(wrongMap));
    ObservedDamageEvent wrongInstance = event;
    wrongInstance.instanceId = instanceId + 1u;
    assert(!NotifyObservedDamage(wrongInstance));
    ObservedDamageEvent wrongGroup = event;
    wrongGroup.groupId = groupId + 1u;
    assert(!NotifyObservedDamage(wrongGroup));
    ObservedDamageEvent malformed = event;
    malformed.attackerGuid = 0;
    assert(!NotifyObservedDamage(malformed));

    assert(coordinator->CopyRecentEncounterObservedDamageEvents(
        2000u, 1000u, copied));
    assert(copied.size() == 1u);
    assert(copied.front().attackerGuid == event.attackerGuid);
}

void TestGroupRaidObservationStoreFacadeOwnsRegistryOperations()
{
    using namespace PartyBotEngine::GroupRaid;
    GroupRosterRegistry::Instance().ClearForTests();
    MapMemberPartitionRegistry::Instance().ClearForTests();
    GroupRaidObservationRegistry::Instance().ClearForTests();

    GroupIdentity group;
    group.coreGroupId = 99101u;
    group.generation = 7u;
    GroupRosterObservation roster;
    roster.group = group;
    roster.sampledAtMs = 100u;
    roster.completeness = ObservationCompleteness::Complete;
    roster.rosterType = GroupRosterType::Party;
    GroupRosterMember member;
    member.guid = 99001u;
    member.participantKind = GroupParticipantKind::Human;
    member.participantProvenance = GroupParticipantProvenance::LiveWorldSession;
    roster.members.push_back(member);

    assert(PublishGroupRosterObservationFrame({roster}) == 1u);
    GroupRosterCursor rosterCursor;
    assert(CopyCurrentCompleteGroupRoster(group, rosterCursor));
    assert(rosterCursor.membership.IsValid());
    assert(rosterCursor.members.size() == 1u);
    std::vector<GroupRosterCursor> allRosters;
    assert(CopyAllCurrentCompleteGroupRosters(allRosters) == 1u);
    assert(allRosters.size() == 1u && allRosters.front().group == group);

    MapPartitionIdentity partition;
    partition.mapId = 0u;
    partition.instanceId = 0u;
    partition.lifetimeGeneration = 71u;
    MapMemberPartitionObservation local;
    local.group = group;
    local.membership = rosterCursor.membership;
    local.partition = partition;
    local.sampledAtMs = 100u;
    local.completeness = ObservationCompleteness::Complete;
    MapMemberObservation localMember;
    localMember.memberGuid = member.guid;
    localMember.bindingGeneration.value = 7u;
    localMember.validFields = MemberFieldHealthResources | MemberFieldCombat;
    localMember.health = 80u;
    localMember.maxHealth = 100u;
    localMember.alive = true;
    local.members.push_back(localMember);

    assert(PublishMapMemberPartitionObservationFrame(
        partition, 100u, {local}));
    std::vector<MapMemberPartitionCursor> partitions;
    assert(CopyMapMemberPartitionsForGroup(group, partitions) == 1u);
    assert(partitions.size() == 1u &&
        partitions.front().partition == partition &&
        partitions.front().members.size() == 1u);
    assert(GroupRaidObservationDefaultMaxSourceAgeMs() == 5000u);
    assert(GroupRaidObservationDefaultMaxSampleSkewMs() == 1000u);

    BeginGroupRaidObservationFrame();
    assert(ReduceAndPublishGroupRaidObservation(
        rosterCursor, partitions, 100u,
        GroupRaidObservationDefaultMaxSourceAgeMs(),
        GroupRaidObservationDefaultMaxSampleSkewMs()) ==
        GroupRaidReductionResult::AcceptedComplete);
    EndGroupRaidObservationFrame();
    GroupRaidObservation reduced;
    assert(CopyCurrentGroupRaidObservation(
        group, rosterCursor.membership, 100u,
        GroupRaidObservationDefaultMaxSourceAgeMs(), reduced));
    assert(reduced.completeness == ObservationCompleteness::Complete);
    assert(reduced.members.size() == 1u &&
        reduced.members.front().hasMapObservation &&
        reduced.members.front().mapObservation.health == 80u);

    assert(InvalidateMapMemberPartitionMember(
        partition, member.guid, 7u, 8u, 200u));

    local.sampledAtMs = 300u;
    local.members.front().bindingGeneration.value = 9u;
    assert(PublishMapMemberPartitionObservationFrame(
        partition, 300u, {local}));
    assert(ExpireStaleMapMemberPartitions(6000u, 5000u) == 1u);
    assert(RetireMapMemberPartition(partition));
    assert(!RetireMapMemberPartition(partition));

    GroupRosterRegistry::Instance().ClearForTests();
    MapMemberPartitionRegistry::Instance().ClearForTests();
    GroupRaidObservationRegistry::Instance().ClearForTests();
}

int main() {
    TestHardConstraintMovementRecoveryStopsOnlyOwnedPointMovement();
    TestMandokirWatchBuildsScopedConstraintsAndTracksFearReanchor();
    TestHardActionConstraintsScopeMovementAndThreatAndRevalidateDispatch();
    TestSpatialPartialCoverageOnlyBlocksMovementChannel();
    TestPendingAutoAttackConstraintRevalidatesAgainstCurrentSnapshot();
    TestMapMemberPartitionCursorFencesIdentityMembershipAndFreshness();
    TestMapMemberPartitionRejectsMalformedDuplicateAndStaleBindings();
    TestMapMemberPartitionRegistryFencesStaleFramesAndRetiredMapWriters();
    TestMapMemberPartitionRegistryRetainsIndependentConcurrentMapFrames();
    TestMapMemberPartitionRegistryExpiresStaleFramesAcrossClockWrap();
    TestMapMemberPartitionRegistryExpiresEachGroupCursorIndependently();
    TestGroupRosterRegistryPublishesOnlyCurrentCompleteGeneration();
    TestGroupRaidObservationStoreFacadeOwnsRegistryOperations();
    TestPartySnapshotGroupObservationViewIsEngineOwnedAndFailClosed();
    TestGroupRosterAcceptsFiveTwentyFortyMembersAndPreservesUnknown();
    TestGroupRosterMembershipGenerationTracksOnlyGuidSetChanges();
    TestGroupRosterIncompleteObservationNeverErasesLastCompleteRoster();
    TestGroupRosterRejectsMalformedDuplicateAndOversizedRows();
    TestGroupRosterRejectsWrongGroupStaleEpochAndStaleTimeAtomically();
    TestMemberBindingGenerationIsIndependentAndMonotonic();
    TestGroupRaidObservationCursorRejectsStaleSampleTimesAndInvalidCompleteness();
    TestGroupRaidAssignmentAuthorityChecksAreAppliedBeforeDuplicateResults();
    TestGroupRaidAssignmentRejectsInvalidAndExhaustedTransfers();
    TestGroupRaidAssignmentOwnerFailureAndInterruptionTerminals();
    TestGroupRaidContractTypedIdentitiesAndMembershipGeneration();
    TestGroupRaidObservationCursorIsMonotonicAndFailClosed();
    TestGroupRaidAssignmentLifecycleIsDeterministicAndIdempotent();
    TestGroupRaidAssignmentRejectsForeignAndStaleIdentities();
    TestGroupRaidAssignmentTransferFencesPredecessorTerminals();
    TestGroupRaidAssignmentExpiryUsesWrapSafeTimeAndExplicitEvidence();
    TestActionCandidatePreservesStableItemIdentity();
    TestClearPoliciesRemovesStrategiesActionsAndPendingWork();
    TestFormationAssignmentsRemainStableAcrossRosterAndLeaderChanges();
    TestFollowPartyLeaderTriggerRequiresIdleBotAndLiveLeader();
    TestBotBehaviorStateMachineTransitionsAndTimeoutClockWrap();
    TestAutoResurrectSelfPolicyDistinguishesCorpseAndReleasedGhost();
    TestAutoResurrectSelfActionUsesResolverFreeCommand();
    TestResurrectGroupMemberTriggerAndActionEligibility();
    TestCoordinatorReleasesOnlyExactReservationOwnerAndTarget();
    TestProductionFollowTriggersRetargetStopAndRecover();
    TestValueCacheEpochExpiryInvalidationAndTypeSafety();
    TestValueCacheCapacityFailsOpenWithoutEvictingLiveEntries();
    TestCachedValueUsesContextEpochAndExplicitInvalidation();
    TestTriggerSchedulerCadenceInvalidationAndClockWrap();
    TestTriggerSchedulerCapacityFailsOpen();
    TestEngineTriggerCadenceAndExplicitInvalidation();
    TestTriggerTraceSelectionPrioritizesActionableRows();
    TestEngineTriggerObservationCapacityIsBounded();
    TestEngineActionAttemptAndResultTrace();
    TestActionResultListenersReceiveDispatchOutcomesWithoutTraceSinks();
    TestActionResultListenersAreBoundedAndSnapshotDuringDispatch();
    TestThreatReservationTerminalListenerReleasesOnlyMatchingOwnerAndEncounter();
    TestThreatReservationTerminalListenerReleasesNoEncounterTerminalWithoutCrossShardCollision();
    TestPartyCoordinatorTerminalListenersResolveExactShardKeys();
    TestHealReservationsAggregateAcrossBotsAndReleaseOnlyExactCast();
    TestHealReservationTimeoutPrunesPerOwnerAndHandlesClockWrap();
    TestReleaseReservationsForTargetClearsEveryOwnerAndType();
    TestTargetRemovalNotificationUsesOnlyExactCoordinatorShard();
    TestPartyMemberUnavailableNotificationCleansBothRolesOnExactShard();
    TestNotifyPartyCoordinatorOwnerReleasedOnlyCleansOwnerRowsOnExactShard();
    TestNotifyResurrectionReservationReleasedOnlyCleansExactShard();
    TestPartyCoordinatorSnapshotStateIsEngineOwnedAndExactShard();
    TestPartyCoordinatorSnapshotStateRoutesByIncarnation();
    TestConfigureAndPrunePartyCoordinatorUsesExactShard();
    TestObservePartyCoordinatorEncounterUsesExactShard();
    TestClosePartyCoordinatorEncounterUsesExactShard();
    TestGetOrCreatePartyCoordinatorUsesExactShard();
    TestGetPartyCoordinatorEncounterViewUsesExactShard();
    TestPartyCoordinatorIncarnationChangesAfterShardRecreation();
    TestDecisionContextCapturesDetachedEncounterView();
    TestPartyCoordinatorLeasePinsWeakRegistryLifetime();
    TestPartyCoordinatorCommandAccessUsesExactShard();
    TestObservePartyCoordinatorMemberStateChangesUsesExactShard();
    TestTryBeginPartyCoordinatorHeartbeatUsesExactShard();
    TestTryAdmitPartyCoordinatorTraceEventUsesExactShardAndClosedTerminal();
    TestNextPartyCoordinatorEncounterSequenceUsesExactShard();
    TestHealReservationRosterReconciliationRemovesDepartedTargetsAndOwners();
    TestPriestHealReservationStartRollbackAndTerminalRelease();
    TestClosingEncounterClearsInFlightHealAndThreatReservations();
    TestOwnerAssignmentReceiptIdentityFenceIsExactAndFailClosed();
    TestCopyCurrentGroupRaidOwnerObservationIsExactAndFailClosed();
    TestCopyUniqueGroupRaidObservationMemberIsExactAndFailClosed();
    TestGroupRaidOwnerReceiptSnapshotIdentityEvidenceIsEngineOwnedAndFailClosed();
    TestOwnerHealReceiptSnapshotEvidenceIsEngineOwnedAndFailClosed();
    TestOwnerHealLiveRecipientEvidenceIsComposedByEngine();
    TestOwnerAddOwnershipSnapshotEvidenceIsEngineOwnedAndFailClosed();
    TestPendingHealReceiptPolicySeparatesContradictionsFromCoreVetoes();
    TestInFlightHealReceiptPolicyPreservesTerminalAndLeaseSemantics();
    TestPendingAddOwnershipReceiptEvidenceIsComposedByEngine();
    TestPendingAddOwnershipReceiptRequiresCompleteContradictoryEvidenceToReject();
    TestInFlightAddOwnershipReceiptEvidenceIsComposedByEngine();
    TestInFlightAddOwnershipReceiptPreservesFailClosedEvidenceRules();
    TestOwnerReceiptDecisionDispatchOwnsTypedLifecycleTransitions();
    TestEngineOwnsGroupRaidOwnerAssignmentEventMutation();
    TestCoreSpellTerminalRoutesGroupRaidAssignmentToEngine();
    TestCoreSpellTerminalListenersDeliverOwnedEventsAndAreBounded();
    TestCoreSpellSuccessReleasesAndExecutesBoundedContinuation();
    TestRejectedContinuationIsTombstonedUntilQueueReset();
    TestCoreTerminalCannotSatisfyActionResultPrerequisite();
    TestActionResultAndCoreSpellPrerequisitesAreDistinctAndAnded();
    TestLateActionResultDependencyRegistrationUsesRecentEventHistory();
    TestPointMovementTerminalDependencyUsesCorrelationStatusAndHistory();
    TestItemUseTerminalDependencyUsesCorrelationStatusAndHistory();
    TestFailedActionResultRejectsMixedDependency();
    TestActionDependenciesRequireAllAndPrerequisites();
    TestLateDependencyRegistrationUsesLatestTerminalAndWrapSafeTime();
    TestLateDependencyRegistrationRejectsKnownFailedParent();
    TestAlternativeDependencyKeepsRejectedBranchUntilGroupResolution();
    TestActionDependenciesRejectFailedAndInvalidAndPrerequisites();
    TestActionAlternativeGroupsWaitForAllBranchesAndChoosePriority();
    TestActionAlternativeGroupsUseFifoForPriorityTiesAndCancelOnExpiry();
    TestFailedInterruptedAndMismatchedTerminalsNeverReleaseContinuations();
    TestContinuationExpiryEncounterIsolationCapacityAndLateTerminalRace();
    TestCandidateTraceSelectionPreservesArbitrationSelectionAfterExecution();
    TestDecisionSummaryCountsAllArbitrationOutcomes();
    TestActionQueueIsBoundedPriorityOrderedAndStable();
    TestPendingActionQueueDeduplicatesAndPreservesOriginalExpiry();
    TestPendingActionQueuePriorityFifoExpiryAndClockWrap();
    TestPendingActionQueueAgePromotionPreventsPriorityStarvation();
    TestPendingActionQueueRejectsInvalidAndFullEntries();
    TestReadyContinuationRetriesAfterPendingQueueBackpressure();
    TestEnginePendingQueueRevalidatesCurrentEligibilityAndResetClearsIt();
    TestEnginePendingQueueDropsForeignGroupMapAndInstanceContext();
    TestEnginePendingQueuePriorityChannelDeferralPreservesOriginalExpiry();
    TestEnginePendingQueueFairnessSurvivesRevalidatedWorkSort();
    TestDecisionCycleQueuesOptInActionsAndDispatchesPendingWork();
    TestDecisionCycleBlocksPendingChannelsAndHonorsOriginalExpiry();
    TestPartyBotEnginePublishesItemUseRootAndIndependentMutation();
    TestItemUseAggregateWaitsForFanoutClosure();
    TestItemUseAggregateDelayedChildAndPartialOutcomes();
    TestItemUseAggregateAllFailureAndInterruptStatuses();
    TestItemUseAggregateRecordsMutationSeparately();
    TestItemUseAggregateNoChildrenDuplicateSlotsAndCapacity();
    TestItemUseAggregateExpiryAndClockWrap();
    TestItemUseAggregateLateChildCannotBeatDeadline();
    TestFollowPartyMemberActionPassesEngineFormationGeometryToHost();
    TestCoreCommandActorIdentityPreservesRosterAndSnapshotMap();
    TestCoreCommandGroupActorIdentityCarriesGroupLifetime();
    TestClearIdleTargetActionUsesResolverFreeCommand();
    TestSelectHostileTargetActionUsesResolverFreeCommand();
    TestAttackTargetActionUsesResolverFreeCommand();
    TestStopAutoAttackActionUsesResolverFreeCommand();
    TestStopUnattackableTargetActionUsesResolverFreeCommand();
    TestStopFollowingActionUsesResolverFreeCommand();
    TestCancelOwnCastActionUsesResolverFreeCommand();
    TestDismountForCombatActionUsesResolverFreeCommand();
    TestMovePointActionUsesResolverFreeCommand();
    TestMoveDistanceActionUsesResolverFreeCommand();
    TestChaseTargetActionUsesResolverFreeCommand();
    TestStopChaseActionUsesResolverFreeCommand();
    TestStopStaleChaseActionUsesResolverFreeCommand();
    TestStopPointMovementActionUsesResolverFreeCommand();
    TestExecuteSelectedDispatchesByPriorityWithStableTies();    TestExecuteSelectedHonorsPerDispatchLimit();
    TestPriorityAndChannelArbitration(); TestEligibilityRejections();
    TestHostileOwnershipLeasesEnforceExclusiveRolesAndSplitTargets();
    TestHostileOwnershipLeasesExpireAndCloseWithEncounter();
    TestTankDpsDecisionsConsumeHostileLeases();
    TestHostileOwnershipLeasesRejectIncompleteAndAmbiguousIdentity();
    TestReservationOwnershipAndExpiry();
    TestControlReservationsAreActionScopedAndTerminalReleased();
    TestResurrectionReservationOwnershipExpiryAndCompetition();
    TestThreatReservationAggregationAndActionRelease();
    TestThreatReservationExpiryAndClockWrap();
    TestThreatReservationValidationAndBoundedCapacity();
    TestInvalidPriorityAndMultiplierVeto();
    TestSnapshotCacheFreshnessAndEpoch();
    TestCoordinatorRegistryIdentityAndBattlegroundBypass();
    TestEncounterLifecycleStartSettleAndSequence();
    TestEncounterLifecycleRejectsForeignShardSnapshots();
    TestEncounterLifecycleCompanionWrapAndExplicitClose();
    TestEncounterWipeClosesImmediatelyAndClearsReservations();
    TestEncounterHeartbeatIsSharedThrottledSequencedAndWrapSafe();
    TestEncounterTraceBudgetIsPartyWideBoundedAndTerminalReserved();
    TestEncounterTraceBudgetConfigurationIsClampedAndBounded();
    TestObservedDamageNotificationRoutesOnlyExactActiveEncounterShard();
    TestObservedDamageWindowIsBoundedAttributedAndShardScoped();
    TestObservedDamageWindowOverflowAndClockWrapFailClosed();
    TestNonBotPartyMemberStateChangesAreSampledWithoutDuplicates();
    TestNonBotPartyMemberStateSamplingRejectsForeignShardSnapshots();
    TestSupportedSingleTargetDirectHealSpellShape();
    TestExactSingleResolvedDirectDamageTargetContract();
    TestResolvedDirectDamageImpactContextRequiresLiveHostileOnSameShard();
    TestExactSingleResolvedDirectHealTargetContract();
    TestResolvedDirectHealImpactContextRequiresSameLiveGroupShard();
    TestDirectHealThreatRecipientSetIdentity();
    TestAuraProcResultContract();
    TestDirectHealHelpfulProcRiskClassifier();
    TestDirectHealThreatComponentsSplitAcrossAllHostileReferences();
    TestPriestDirectHealActionRemainsFailClosedUntilThreatClosure();
    TestPriestSmiteDirectDamageActionBindsExactMainTankAssistAndActionId();
    TestPriestDirectHealSelectionUsesAffordableClosestRank();
    TestShamanLesserHealingWavePolicyUsesExplicitRankAllowList();
    TestClassNeutralHealerPolicyAcceptsPaladinProfile();
    TestSurvivalFirstHealerTargetPrioritizesEmergencyAndTankSafety();
    TestObservedDamageSourceClosureRequiresCompleteCurrentHostileSet();
    TestObservedDamageRateRequiresTwoCompleteMeleeWindows();
    TestPeriodicDamageObservationRequiresNaturalStableAuraTicks();
    TestPriestHealingTargetSelectionIsDeterministicAndSnapshotBounded();
    TestPriestHealingTargetSelectionAccountsForOtherBotHealReservations();
    TestPriestHealingTargetSelectionAccountsForIncomingHealsHotsAndAbsorbs();
    TestCoreRandomDitherBoundsMatchVanillaCore();
    TestSchoolAwareAbsorbProjection();
    TestHealingTimelineProjectionOrdersHoTsAndCapsOverheal();
    TestPriestDirectHealReservationSubtractsIncomingForecasts();
    TestHealingTriageShadowStrategy();
    TestTankPeelTargetShadowStrategy();
    TestDpsAssistTargetShadowStrategy();
    TestDpsAssistPolicyComposition();
    TestProductionStrategyRegistryIncludesDpsAssist();
    TestProductionStrategyRegistryIncludesTankThreat();
    TestTankThreatPolicyComposition();
    TestWarriorLastStandSnapshotPolicyAndCoreDispatchFailClosed();
    TestWarriorShieldBlockSnapshotPolicyAndCoreDispatchFailClosed();
    TestWarriorShieldWallSnapshotPolicyAndCoreDispatchFailClosed();
    TestWarriorTauntSnapshotPolicyThreatBudgetAndCorePreflight();
    TestShadowWarriorTauntDiagnosticIsReadOnlyAndExplainsLiveGates();
    TestTankAggroRecoveryRequiresExistingThreatAndCoreSwitchMargin();
    TestActionThreatImpactContractDefaultsUnknownAndValidatesCompleteness();
    TestThreatImpactBudgetUsesFanoutAndReservations();
    TestF66iCoreDamageUpperBoundUsesThreatBudgetAndInFlightReservations();
    TestThreatImpactBudgetUnknownAndCurrentVictimCases();
    TestEngineThreatBudgetPetRecipientReservation();
    TestEngineThreatBudgetSelectionAndExecutionReservations();
    TestEngineThreatBudgetRejectsUnknownAndOverBudgetCandidates();
    TestEngineThreatBudgetAccountsForHigherPriorityCandidates();
    TestPendingDispatchAggregatesThreatImpactAcrossCandidates();
    TestEngineRevalidatesReservationsImmediatelyBeforeExecution();
    TestEngineRollsBackPartialFanoutWhenReservationCapacityIsReached();
    TestEngineReleasesThreatReservationWhenExecutionFails();
    TestThreatBudgetCoreThresholdProjection();
    TestThreatBudgetStrictCoreThresholdBoundaries();
    TestThreatBudgetUnknownAndCurrentVictimStates();
    TestThreatBudgetRejectsStaleSnapshotsAndHandlesClockWrap();
    TestGroupRaidWorldFrameCoordinatorRetiresAbsentAuthorities();
    TestWorldSpatialProvidersPublishMapConsumptionAndCoordinatorConstraint();
    std::cout << "PartyBotEngine tests passed\n";
    return 0;
}
