#ifndef MANGOS_PARTYBOT_DECISION_CONTEXT_H
#define MANGOS_PARTYBOT_DECISION_CONTEXT_H

#include <string>
#include "PartyCoordinator.h"
#include "PartyCoordinatorCommandAccess.h"
#include "PartyCoordinatorEncounterView.h"
#include "PartySnapshot.h"
#include "BotBehaviorState.h"

namespace PartyBotEngine {
class CoreCommandRuntime;
struct DecisionContext;
class ActionContinuationSink;
class ValueCache;

inline PartyCoordinatorEncounterView CaptureDecisionContextEncounterView(
    PartyCoordinator const& partyCoordinator, std::uint32_t nowMs)
{
    PartyCoordinatorEncounterView view;
    if (!partyCoordinator.HasActiveEncounter())
        return view;
    view.encounterId = partyCoordinator.GetEncounterId();
    view.groupId = partyCoordinator.GetEncounterGroupId();
    view.mapId = partyCoordinator.GetEncounterMapId();
    view.instanceId = partyCoordinator.GetEncounterInstanceId();
    if (!view.encounterId || !view.groupId)
        return PartyCoordinatorEncounterView{};
    view.elapsedMs = partyCoordinator.GetEncounterElapsedMs(nowMs);
    view.active = true;
    return view;
}

enum class ReservationTraceStage : std::uint8_t {
    BudgetVeto,
    Attempt,
    Result,
    Release
};

enum class EngineActionTraceStage : std::uint8_t {
    Attempt,
    Result
};

struct EngineActionTraceEvent {
    EngineActionTraceStage stage = EngineActionTraceStage::Attempt;
    ActionId actionId = 0;
    std::uint64_t encounterId = 0;
    std::string actionName = "none";
    Guid targetGuid = 0;
    std::uint32_t spellId = 0;
    ActionChannel channel = ActionChannel::GlobalCooldown;
    float priority = 0.0f;
    ActionResult result = ActionResult::NotAttempted;
    bool attempted = false;
    std::string reason = "none";
};

struct ReservationTraceEvent {
    ReservationTraceStage stage = ReservationTraceStage::Attempt;
    ThreatActionId actionId = 0;
    Guid ownerGuid = 0;
    Guid threatOwnerGuid = 0;
    Guid hostileGuid = 0;
    float threatPoints = 0.0f;
    float rawHeadroom = 0.0f;
    float alreadyReserved = 0.0f;
    std::uint32_t expiresAtMs = 0;
    std::uint32_t reservationRows = 0;
    bool accepted = false;
    char const* reason = "none";
};

// Optional observer. Strategy/Shadow leaves this null. The host receives only
// a detached action event and may bind its ActionId to a Core Spell lifecycle.
class EngineActionObserver {
public:
    virtual ~EngineActionObserver() {}
    virtual void OnEngineActionEvent(EngineActionTraceEvent const& event) = 0;
};

class ReservationTraceSink {
public:
    virtual ~ReservationTraceSink() {}
    virtual void RecordReservationEvent(DecisionContext const& context,
                                        ReservationTraceEvent const& event) = 0;
    // Reports the Engine adapter call boundary and its synchronous Action::Execute
    // result. The observer must not interpret this as proof of a final Core effect.
    virtual void RecordEngineActionEvent(DecisionContext const&,
                                         EngineActionTraceEvent const&) {}
};

// Resolver-free host view of the current policy state. It deliberately omits
// EngineActionObserver, continuation/cache internals or Core objects.
// References are valid only for the synchronous command call; host code must
// not retain this view or use it as a cross-Map object handle.
// Detached actor/Map value for commands that do not need roster observations.
// It carries both the snapshot's owning Map and the Bot member's separately
// observed Map so the host can retain the exact roster/snapshot consistency fence.
struct CoreCommandActorIdentity
{
    Guid guid = 0;
    std::uint32_t mapId = 0;          // owning Map in the current roster snapshot
    std::uint32_t instanceId = 0;     // owning Instance in the current roster snapshot
    std::uint32_t botMapId = 0;       // Bot member's independently observed Map
    std::uint32_t botInstanceId = 0;  // Bot member's independently observed Instance
    bool online = false;
    bool alive = false;
};

// Detached local Group actor identity for self-targeted Core commands.
// Engine owns tactical eligibility; the owning-Map host revalidates only
// the actor's live Map binding and the current Group object lifetime.
struct CoreCommandGroupActorIdentity
{
    CoreCommandActorIdentity actor;
    std::uint32_t groupId = 0;
    std::uint64_t groupLifetimeGeneration = 0;
};

// Detached local identity for self-resurrection execution. Engine owns
// corpse/ghost eligibility from Group/Raid observations; the owning-Map host
// revalidates only local actor, Group lifetime and expected death-state facts.
struct CoreCommandResurrectionIdentity
{
    CoreCommandActorIdentity actor;
    std::uint32_t groupId = 0;
    std::uint64_t groupLifetimeGeneration = 0;
    bool releasedGhost = false;
};

// Detached identity for one target member in the current Group/Map snapshot.
// The host still resolves the live Player and validates current Group membership.
struct CoreCommandGroupMemberIdentity
{
    Guid guid = 0;
    std::uint32_t groupId = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    bool online = false;
    bool alive = false;
};

// Detached identity for a Warrior Taunt against one observed Group member.
// Engine owns hostile/role/threat policy; the owning-Map host re-resolves the
// target and verifies that the hostile still has this exact live victim.
struct CoreCommandWarriorTauntIdentity
{
    CoreCommandGroupActorIdentity actor;
    CoreCommandGroupMemberIdentity expectedVictim;
};

// Detached actor/Group/encounter/action identity for one exclusive CC command.
// Engine owns snapshot eligibility and reservation policy; the host revalidates
// only the actor's current Group/encounter binding and live Core cast legality.
struct CoreCommandCrowdControlIdentity
{
    CoreCommandGroupActorIdentity actor;
    ActionId actionId = 0;
    std::uint64_t encounterId = 0;
};

// Detached preflight identity for the diagnostic Priest direct-damage command.
// Engine owns snapshot candidate policy; the owning-Map host revalidates this
// actor/Group generation and the exact MainTank/target/spell request.
struct CoreCommandDirectDamageIdentity
{
    CoreCommandGroupActorIdentity actor;
    Guid mainTankGuid = 0;
    Guid targetGuid = 0;
    std::uint32_t spellId = 0;
};

// Detached start identity for the diagnostic Priest direct-damage command.
// Engine owns threat budget/reservations and exact Group/Raid AddOwnership binding;
// the owning-Map host validates only current encounter/actor/Group/target/Spell state.
struct CoreCommandDirectDamageStartIdentity
{
    CoreCommandDirectDamageIdentity command;
    GroupRaid::GroupIdentity group;
    GroupRaid::MembershipGeneration membership;
    GroupRaid::AssignmentId assignmentId;
    GroupRaid::AssignmentGeneration assignmentGeneration;
    GroupRaid::MemberBindingGeneration ownerBinding;
    Guid ownerGuid = 0;
    ActionId actionId = 0;
    ThreatActionId threatActionId = 0;
    std::uint64_t encounterId = 0;
    std::uint32_t encounterGroupId = 0;
    std::uint32_t encounterMapId = 0;
    std::uint32_t encounterInstanceId = 0;
    bool hasGroupRaidAssignment = false;

    bool IsValid() const
    {
        CoreCommandGroupActorIdentity const& actor = command.actor;
        if (!actor.actor.guid || !actor.actor.online || !actor.actor.alive ||
            !actor.groupId || !actor.groupLifetimeGeneration ||
            actor.actor.mapId != actor.actor.botMapId ||
            actor.actor.instanceId != actor.actor.botInstanceId ||
            !command.mainTankGuid || !command.targetGuid || !command.spellId ||
            ownerGuid != actor.actor.guid ||
            !actionId || !threatActionId || threatActionId != actionId)
            return false;

        if (!hasGroupRaidAssignment)
            return !group.IsValid() && !membership.IsValid() &&
                !assignmentId.IsValid() && !assignmentGeneration.IsValid() &&
                !ownerBinding.IsValid();

        return group.IsValid() &&
            group.coreGroupId == actor.groupId &&
            group.generation == actor.groupLifetimeGeneration &&
            membership.IsValid() && assignmentId.IsValid() &&
            assignmentGeneration.IsValid() && ownerBinding.IsValid();
    }
};

// Detached inputs for the direct-damage threat upper-bound estimate.
// The estimator needs the epoch tag and requested command identity only;
// it does not need the complete PartySnapshot or Coordinator.
struct CoreCommandDirectDamageEstimateIdentity
{
    CoreCommandDirectDamageIdentity command;
    std::uint64_t snapshotEpoch = 0;
};

// Detached preflight identity for a single Group recipient heal.
// Snapshot role/health/affordability policy stays in Engine; the owning-Map
// host re-resolves the recipient and validates live Group/Map/Spell state.
struct CoreCommandDirectHealIdentity
{
    CoreCommandGroupActorIdentity actor;
    CoreCommandGroupMemberIdentity recipient;
    std::uint32_t spellId = 0;
};

// A Heal start carries the exact Engine-authorized Group/Raid assignment.
// Core may validate the live Group/Map and dispatch the spell, but it cannot
// discover, choose or bind assignments.
struct CoreCommandDirectHealStartIdentity
{
    CoreCommandDirectHealIdentity command;
    GroupRaid::GroupIdentity group;
    GroupRaid::MembershipGeneration membership;
    GroupRaid::AssignmentId assignmentId;
    GroupRaid::AssignmentGeneration assignmentGeneration;
    GroupRaid::MemberBindingGeneration ownerBinding;
    Guid ownerGuid = 0;
    ActionId actionId = 0;

    bool IsValid() const
    {
        return command.actor.actor.guid && command.actor.actor.online &&
            command.actor.actor.alive && command.actor.groupId &&
            command.actor.groupLifetimeGeneration &&
            command.recipient.guid &&
            command.recipient.groupId == group.coreGroupId &&
            command.spellId && group.IsValid() &&
            command.actor.groupId == group.coreGroupId &&
            command.actor.groupLifetimeGeneration == group.generation &&
            membership.IsValid() && assignmentId.IsValid() &&
            assignmentGeneration.IsValid() && ownerBinding.IsValid() &&
            ownerGuid == command.actor.actor.guid && actionId != 0;
    }
};

// Read-only threat estimation receives only the command identity, epoch and
// the per-hostile facts actually consumed by the estimator.
struct CoreCommandDirectHealThreatHostileIdentity
{
    Guid guid = 0;
    bool alive = false;
    bool hasExactlyOneRecipientThreatEntry = false;
};

struct CoreCommandDirectHealThreatEstimateIdentity
{
    CoreCommandDirectHealIdentity command;
    std::uint32_t snapshotEpoch = 0;
    std::vector<CoreCommandDirectHealThreatHostileIdentity> hostiles;

    CoreCommandDirectHealThreatHostileIdentity const* FindHostile(Guid guid) const
    {
        for (CoreCommandDirectHealThreatHostileIdentity const& hostile : hostiles)
            if (hostile.guid == guid)
                return &hostile;
        return nullptr;
    }
};

inline CoreCommandDirectHealIdentity BuildCoreCommandDirectHealIdentity(
    PartySnapshot const& snapshot, PartyMemberSnapshot const& bot,
    Guid recipientGuid, std::uint32_t spellId)
{
    CoreCommandDirectHealIdentity identity;
    identity.actor.actor = CoreCommandActorIdentity{
        bot.guid, snapshot.mapId, snapshot.instanceId,
        bot.mapId, bot.instanceId, bot.online, bot.alive};
    if (snapshot.groupIdentity.IsValid() &&
        snapshot.groupIdentity.coreGroupId == snapshot.groupId)
    {
        identity.actor.groupId = snapshot.groupId;
        identity.actor.groupLifetimeGeneration = snapshot.groupIdentity.generation;
    }

    PartyMemberSnapshot const* recipient = snapshot.FindMember(recipientGuid);
    if (recipient)
        identity.recipient = CoreCommandGroupMemberIdentity{
            recipient->guid, snapshot.groupId, recipient->mapId,
            recipient->instanceId, recipient->online, recipient->alive};
    identity.spellId = spellId;

    if (!identity.actor.actor.guid || !identity.actor.actor.online ||
        !identity.actor.actor.alive ||
        identity.actor.actor.mapId != identity.actor.actor.botMapId ||
        identity.actor.actor.instanceId != identity.actor.actor.botInstanceId ||
        !identity.actor.groupId || !identity.actor.groupLifetimeGeneration ||
        !identity.recipient.guid || !identity.recipient.online ||
        !identity.recipient.alive ||
        identity.recipient.groupId != identity.actor.groupId ||
        identity.recipient.mapId != identity.actor.actor.mapId ||
        identity.recipient.instanceId != identity.actor.actor.instanceId ||
        !identity.spellId)
        return {};
    return identity;
}

inline CoreCommandDirectHealThreatEstimateIdentity
BuildCoreCommandDirectHealThreatEstimateIdentityFromSnapshot(
    PartySnapshot const& snapshot, PartyMemberSnapshot const& bot,
    Guid recipientGuid, std::uint32_t spellId)
{
    CoreCommandDirectHealThreatEstimateIdentity identity;
    identity.snapshotEpoch = snapshot.epoch;
    identity.command = BuildCoreCommandDirectHealIdentity(
        snapshot, bot, recipientGuid, spellId);
    if (!identity.command.recipient.guid)
        return identity;

    for (HostileSnapshot const& hostile : snapshot.hostiles)
    {
        std::uint32_t recipientThreatEntryCount = 0;
        for (ThreatEntrySnapshot const& threat : hostile.threat)
            if (threat.unitGuid == identity.command.recipient.guid &&
                recipientThreatEntryCount < 2)
                ++recipientThreatEntryCount;

        CoreCommandDirectHealThreatHostileIdentity hostileIdentity;
        hostileIdentity.guid = hostile.guid;
        hostileIdentity.alive = hostile.alive;
        hostileIdentity.hasExactlyOneRecipientThreatEntry =
            recipientThreatEntryCount == 1;
        identity.hostiles.push_back(hostileIdentity);
    }
    return identity;
}

inline CoreCommandDirectHealThreatEstimateIdentity
BuildCoreCommandDirectHealThreatEstimateIdentityFromSnapshot(
    PartySnapshot const& snapshot, Guid actorGuid, Guid recipientGuid,
    std::uint32_t spellId)
{
    CoreCommandDirectHealThreatEstimateIdentity identity;
    identity.snapshotEpoch = snapshot.epoch;
    PartyMemberSnapshot const* bot = snapshot.FindMember(actorGuid);
    return bot
        ? BuildCoreCommandDirectHealThreatEstimateIdentityFromSnapshot(
              snapshot, *bot, recipientGuid, spellId)
        : identity;
}

// Detached identity for one local Group corpse-resurrection command. Engine
// owns eligibility and reservation policy; the owning-Map host re-resolves
// both Players and validates live Group lifetime/membership before the cast.
struct CoreCommandGroupResurrectionIdentity
{
    CoreCommandActorIdentity actor;
    CoreCommandGroupMemberIdentity target;
    std::uint64_t groupLifetimeGeneration = 0;
};

// Detached owner/encounter identity for stopping one previously accepted
// Engine point-movement request. The host compares it with its bridge-owned
// request record and current live Coordinator without receiving Engine context.
struct CoreCommandPointMovementIdentity
{
    CoreCommandActorIdentity actor;
    std::uint64_t requestIdentity = 0;
    std::uint32_t pointId = 0;
    std::uint64_t encounterId = 0;
    std::uint32_t encounterMapId = 0;
    std::uint32_t encounterInstanceId = 0;
    bool encounterActive = false;
};

// Detached intent for starting one bounded Point movement request. It carries
// only Actor/Map identity, Action/Point correlation, encounter scope and scalar
// geometry; the host owns the opaque Core request token and all live checks.
struct CoreCommandMovePointIdentity
{
    CoreCommandActorIdentity actor;
    ActionId actionId = 0;
    std::uint32_t pointId = 0;
    std::uint64_t encounterId = 0;
    std::uint32_t encounterMapId = 0;
    std::uint32_t encounterInstanceId = 0;
    bool encounterActive = false;
    float destinationX = 0.0f;
    float destinationY = 0.0f;
    float destinationZ = 0.0f;
    float arrivalTolerance = 0.0f;
    float speed = 0.0f;
    float finalOrientation = 0.0f;
};

// Detached movement facts required to validate an existing Chase or Follow.
// This is a small value contract, not a view of the complete party snapshot.
struct CoreCommandMovementIdentity
{
    std::uint32_t groupId = 0;
    Guid chaseTargetGuid = 0;
    Guid followTargetGuid = 0;
    CoreCommandGroupMemberIdentity followTarget;
};

// Scalar snapshot of the Engine-owned root cast being cancelled. It carries no
// Spell pointer or Core runtime ID; the owning-Map host re-resolves the current
// slot and verifies its live runtime correlation against these values.
struct CoreCommandCastIdentity
{
    std::uint32_t spellId = 0;
    ActionId actionId = 0;
    std::uint64_t encounterId = 0;
    Guid spellTargetGuid = 0;
    Guid traceTargetGuid = 0;
    std::uint8_t spellType = 0xff;
    std::uint32_t spellState = 0;
    bool engineAction = false;
};

inline PartyCoordinatorShardIdentity MakeLegacyDecisionContextShardIdentity(
    PartyCoordinator const& partyCoordinator, PartySnapshot const& snapshot)
{
    PartyCoordinatorShardIdentity shard;
    shard.incarnationId = partyCoordinator.GetIncarnationId();
    shard.groupId = snapshot.groupId;
    shard.mapId = snapshot.mapId;
    shard.instanceId = snapshot.instanceId;
    return shard;
}

inline PartyCoordinatorEncounterView ValidateDecisionContextEncounterView(
    PartyCoordinatorShardIdentity const& shard,
    PartyCoordinatorEncounterView const& supplied)
{
    if (!shard.IsValid() || !supplied.active || !supplied.encounterId ||
        supplied.groupId != shard.groupId || supplied.mapId != shard.mapId ||
        supplied.instanceId != shard.instanceId)
        return PartyCoordinatorEncounterView{};
    return supplied;
}

struct DecisionContext {
    // Legacy fixture constructor: supports intentionally unregistered private shards.
    DecisionContext(PartySnapshot const& partySnapshot, PartyMemberSnapshot const& botSnapshot,
                    PartyCoordinator& partyCoordinator, std::uint32_t timeMs,
                    ReservationTraceSink* traceSink = nullptr,
                    ValueCache* decisionValueCache = nullptr,
                    EngineActionObserver* actionObserver = nullptr,
                    ActionContinuationSink const* continuationSink = nullptr,
                    CoreCommandRuntime* actionRuntime = nullptr,
                    BotBehaviorState resolvedBehaviorState = BotBehaviorState::Unknown,
                    std::uint32_t resolvedBehaviorStateElapsedMs = 0)
        : snapshot(partySnapshot), bot(botSnapshot),
          coordinator(partyCoordinator, MakeLegacyDecisionContextShardIdentity(
              partyCoordinator, partySnapshot)),
          encounter(CaptureDecisionContextEncounterView(partyCoordinator, timeMs)),
          nowMs(timeMs), reservationTrace(traceSink), valueCache(decisionValueCache),
          engineActionObserver(actionObserver), continuationSink(continuationSink),
          coreActionRuntime(actionRuntime),
          botBehaviorState(resolvedBehaviorState == BotBehaviorState::Unknown
              ? ResolveBotBehaviorState(partySnapshot, botSnapshot) : resolvedBehaviorState),
          botBehaviorStateElapsedMs(resolvedBehaviorStateElapsedMs) {}

    // Derived Engine contexts clone the narrow access token and the already
    // captured encounter value; they never reacquire a Coordinator or reread it.
    DecisionContext(PartySnapshot const& partySnapshot, PartyMemberSnapshot const& botSnapshot,
                    PartyCoordinatorCommandAccess const& commandAccess,
                    PartyCoordinatorEncounterView const& encounterView,
                    std::uint32_t timeMs,
                    ReservationTraceSink* traceSink = nullptr,
                    ValueCache* decisionValueCache = nullptr,
                    EngineActionObserver* actionObserver = nullptr,
                    ActionContinuationSink const* continuationSink = nullptr,
                    CoreCommandRuntime* actionRuntime = nullptr,
                    BotBehaviorState resolvedBehaviorState = BotBehaviorState::Unknown,
                    std::uint32_t resolvedBehaviorStateElapsedMs = 0)
        : snapshot(partySnapshot), bot(botSnapshot), coordinator(commandAccess),
          encounter(encounterView), nowMs(timeMs), reservationTrace(traceSink),
          valueCache(decisionValueCache), engineActionObserver(actionObserver),
          continuationSink(continuationSink), coreActionRuntime(actionRuntime),
          botBehaviorState(resolvedBehaviorState == BotBehaviorState::Unknown
              ? ResolveBotBehaviorState(partySnapshot, botSnapshot) : resolvedBehaviorState),
          botBehaviorStateElapsedMs(resolvedBehaviorStateElapsedMs) {}

    // Production constructor: consumes only immutable shard and encounter values.
    DecisionContext(PartySnapshot const& partySnapshot, PartyMemberSnapshot const& botSnapshot,
                    PartyCoordinatorShardIdentity const& shardIdentity,
                    PartyCoordinatorEncounterView const& encounterView,
                    std::uint32_t timeMs,
                    ReservationTraceSink* traceSink = nullptr,
                    ValueCache* decisionValueCache = nullptr,
                    EngineActionObserver* actionObserver = nullptr,
                    ActionContinuationSink const* continuationSink = nullptr,
                    CoreCommandRuntime* actionRuntime = nullptr,
                    BotBehaviorState resolvedBehaviorState = BotBehaviorState::Unknown,
                    std::uint32_t resolvedBehaviorStateElapsedMs = 0)
        : snapshot(partySnapshot), bot(botSnapshot), coordinator(shardIdentity),
          encounter(ValidateDecisionContextEncounterView(shardIdentity, encounterView)),
          nowMs(timeMs), reservationTrace(traceSink), valueCache(decisionValueCache),
          engineActionObserver(actionObserver), continuationSink(continuationSink),
          coreActionRuntime(actionRuntime),
          botBehaviorState(resolvedBehaviorState == BotBehaviorState::Unknown
              ? ResolveBotBehaviorState(partySnapshot, botSnapshot) : resolvedBehaviorState),
          botBehaviorStateElapsedMs(resolvedBehaviorStateElapsedMs) {}
    PartySnapshot const& snapshot;
    PartyMemberSnapshot const& bot;
    // Narrow mutable operation surface. Production stores a shard token;
    // only legacy fixtures store a pointer to their private object.
    PartyCoordinatorCommandAccess coordinator;
    // Immutable read-only encounter value captured at context construction.
    PartyCoordinatorEncounterView encounter;

    // Returns the same reduced Group/Raid value carried by every Map-local
    // snapshot. Partial observations remain Partial; callers must not treat
    // missing/Unknown rows as empty or complete.
    GroupRaid::GroupRaidObservation const* GetGroupRaidObservation() const
    {
        return snapshot.hasGroupRaidObservation
            ? &snapshot.groupRaidObservation : nullptr;
    }
    std::uint32_t nowMs;
    ReservationTraceSink* reservationTrace;
    ValueCache* valueCache;
    EngineActionObserver* engineActionObserver;
    ActionContinuationSink const* continuationSink;
    // Scalar command bridge. It never transports Core object pointers.
    CoreCommandRuntime* coreActionRuntime;
    CoreCommandActorIdentity GetCoreCommandActorIdentity() const
    {
        return CoreCommandActorIdentity{bot.guid, snapshot.mapId,
            snapshot.instanceId, bot.mapId, bot.instanceId, bot.online, bot.alive};
    }
    CoreCommandGroupActorIdentity GetCoreCommandGroupActorIdentity() const
    {
        CoreCommandGroupActorIdentity identity;
        identity.actor = GetCoreCommandActorIdentity();
        if (snapshot.groupIdentity.IsValid() &&
            snapshot.groupIdentity.coreGroupId == snapshot.groupId)
        {
            identity.groupId = snapshot.groupId;
            identity.groupLifetimeGeneration = snapshot.groupIdentity.generation;
        }
        return identity;
    }
    CoreCommandDirectDamageIdentity GetCoreCommandDirectDamageIdentity(
        Guid mainTankGuid, Guid targetGuid, std::uint32_t spellId) const
    {
        CoreCommandDirectDamageIdentity identity;
        identity.actor = GetCoreCommandGroupActorIdentity();
        identity.mainTankGuid = mainTankGuid;
        identity.targetGuid = targetGuid;
        identity.spellId = spellId;
        if (!identity.actor.actor.guid || !identity.actor.actor.online ||
            !identity.actor.actor.alive ||
            identity.actor.actor.mapId != identity.actor.actor.botMapId ||
            identity.actor.actor.instanceId != identity.actor.actor.botInstanceId ||
            !identity.actor.groupId || !identity.actor.groupLifetimeGeneration ||
            !identity.mainTankGuid || !identity.targetGuid || !identity.spellId)
            return {};
        return identity;
    }
    CoreCommandDirectDamageEstimateIdentity GetCoreCommandDirectDamageEstimateIdentity(
        Guid mainTankGuid, Guid targetGuid, std::uint32_t spellId) const
    {
        CoreCommandDirectDamageEstimateIdentity identity;
        identity.command = GetCoreCommandDirectDamageIdentity(
            mainTankGuid, targetGuid, spellId);
        identity.snapshotEpoch = snapshot.epoch;
        return identity;
    }
    CoreCommandResurrectionIdentity GetCoreCommandResurrectionIdentity() const
    {
        CoreCommandResurrectionIdentity identity;
        identity.actor = GetCoreCommandActorIdentity();
        if (snapshot.groupIdentity.IsValid() &&
            snapshot.groupIdentity.coreGroupId == snapshot.groupId) {
            identity.groupId = snapshot.groupId;
            identity.groupLifetimeGeneration = snapshot.groupIdentity.generation;
        }
        identity.releasedGhost =
            bot.deathState == PartyMemberDeathState::ReleasedGhost;
        return identity;
    }
    CoreCommandGroupMemberIdentity GetCoreCommandGroupMemberIdentity(Guid memberGuid) const
    {
        PartyMemberSnapshot const* member = snapshot.FindMember(memberGuid);
        if (!member)
            return {};
        return CoreCommandGroupMemberIdentity{member->guid, snapshot.groupId,
            member->mapId, member->instanceId, member->online, member->alive};
    }
    CoreCommandDirectHealIdentity GetCoreCommandDirectHealIdentity(
        Guid recipientGuid, std::uint32_t spellId) const
    {
        return BuildCoreCommandDirectHealIdentity(
            snapshot, bot, recipientGuid, spellId);
    }
    CoreCommandDirectHealThreatEstimateIdentity
    GetCoreCommandDirectHealThreatEstimateIdentity(
        Guid recipientGuid, std::uint32_t spellId) const
    {
        return BuildCoreCommandDirectHealThreatEstimateIdentityFromSnapshot(
            snapshot, bot, recipientGuid, spellId);
    }
    CoreCommandWarriorTauntIdentity GetCoreCommandWarriorTauntIdentity(
        Guid hostileGuid) const
    {
        CoreCommandWarriorTauntIdentity identity;
        if (!hostileGuid || !snapshot.hostilesComplete)
            return identity;

        HostileSnapshot const* hostile = nullptr;
        for (HostileSnapshot const& candidate : snapshot.hostiles)
        {
            if (candidate.guid != hostileGuid)
                continue;
            if (hostile)
                return {};
            hostile = &candidate;
        }

        if (!hostile || !hostile->alive || !hostile->victimGuid)
            return identity;

        identity.actor = GetCoreCommandGroupActorIdentity();
        identity.expectedVictim =
            GetCoreCommandGroupMemberIdentity(hostile->victimGuid);
        if (!identity.actor.groupId || !identity.actor.groupLifetimeGeneration ||
            !identity.expectedVictim.guid ||
            identity.expectedVictim.groupId != identity.actor.groupId ||
            identity.expectedVictim.mapId != identity.actor.actor.mapId ||
            identity.expectedVictim.instanceId != identity.actor.actor.instanceId ||
            !identity.expectedVictim.online || !identity.expectedVictim.alive)
            return {};
        return identity;
    }
    CoreCommandCrowdControlIdentity GetCoreCommandCrowdControlIdentity(
        ActionId actionId) const
    {
        CoreCommandCrowdControlIdentity identity;
        identity.actor = GetCoreCommandGroupActorIdentity();
        if (!actionId || !identity.actor.groupId ||
            !identity.actor.groupLifetimeGeneration ||
            !encounter.active ||
            encounter.groupId != identity.actor.groupId ||
            encounter.mapId != snapshot.mapId ||
            encounter.instanceId != snapshot.instanceId ||
            identity.actor.actor.mapId != snapshot.mapId ||
            identity.actor.actor.instanceId != snapshot.instanceId)
            return {};
        identity.actionId = actionId;
        identity.encounterId = encounter.encounterId;
        if (!identity.encounterId)
            return {};
        return identity;
    }
    CoreCommandGroupResurrectionIdentity GetCoreCommandGroupResurrectionIdentity(
        Guid targetGuid) const
    {
        CoreCommandGroupResurrectionIdentity identity;
        identity.actor = GetCoreCommandActorIdentity();
        identity.target = GetCoreCommandGroupMemberIdentity(targetGuid);
        if (snapshot.groupIdentity.IsValid() &&
            snapshot.groupIdentity.coreGroupId == snapshot.groupId &&
            identity.target.guid && identity.target.groupId == snapshot.groupId)
            identity.groupLifetimeGeneration = snapshot.groupIdentity.generation;
        else
            identity.target = {};
        return identity;
    }
    CoreCommandPointMovementIdentity GetCoreCommandPointMovementIdentity() const
    {
        CoreCommandPointMovementIdentity identity;
        identity.actor = GetCoreCommandActorIdentity();
        identity.requestIdentity = bot.pointMovementRequestIdentity;
        identity.pointId = bot.pointMovementPointId;
        identity.encounterId = encounter.encounterId;
        identity.encounterMapId = encounter.mapId;
        identity.encounterInstanceId = encounter.instanceId;
        identity.encounterActive = encounter.active;
        return identity;
    }
    CoreCommandMovePointIdentity GetCoreCommandMovePointIdentity(
        ActionId actionId, std::uint32_t pointId,
        float destinationX, float destinationY, float destinationZ,
        float arrivalTolerance, float speed, float finalOrientation) const
    {
        CoreCommandMovePointIdentity identity;
        identity.actor = GetCoreCommandActorIdentity();
        identity.actionId = actionId;
        identity.pointId = pointId;
        identity.encounterId = encounter.encounterId;
        identity.encounterMapId = encounter.mapId;
        identity.encounterInstanceId = encounter.instanceId;
        identity.encounterActive = encounter.active;
        identity.destinationX = destinationX;
        identity.destinationY = destinationY;
        identity.destinationZ = destinationZ;
        identity.arrivalTolerance = arrivalTolerance;
        identity.speed = speed;
        identity.finalOrientation = finalOrientation;
        return identity;
    }
    CoreCommandMovementIdentity GetCoreCommandMovementIdentity() const
    {
        CoreCommandMovementIdentity identity;
        identity.groupId = snapshot.groupId;
        identity.chaseTargetGuid = bot.chaseTargetGuid;
        identity.followTargetGuid = bot.followTargetGuid;
        identity.followTarget = GetCoreCommandGroupMemberIdentity(bot.followTargetGuid);
        return identity;
    }
    CoreCommandCastIdentity GetCoreCommandCastIdentity() const
    {
        CoreCommandCastIdentity identity;
        identity.spellId = bot.currentSpellId;
        identity.actionId = bot.currentSpellActionId;
        identity.encounterId = bot.currentSpellEncounterId;
        identity.spellTargetGuid = bot.currentSpellTargetGuid;
        identity.traceTargetGuid = bot.currentSpellTraceTargetGuid;
        identity.spellType = bot.currentSpellType;
        identity.spellState = bot.currentSpellState;
        identity.engineAction = bot.currentSpellEngineAction;
        return identity;
    }
    BotBehaviorState botBehaviorState;
    std::uint32_t botBehaviorStateElapsedMs;
};
}
#endif
