#ifndef MANGOS_PARTYBOT_PARTYBOT_ENGINE_H
#define MANGOS_PARTYBOT_PARTYBOT_ENGINE_H
#include "DecisionTypes.h"
#include "ActionResultEvent.h"
#include "CoreSpellTerminalEvent.h"
#include "PointMovementTerminalEvent.h"
#include "ItemUseAggregate.h"
#include "ActionContinuationQueue.h"
#include "ActionQueue.h"
#include "TriggerScheduler.h"
#include "ValueCache.h"
#include <cstdint>
#include <map>
#include <memory>
#include <vector>
namespace PartyBotEngine {
class Multiplier;
class PartyCoordinator;
class Strategy;
struct DecisionContext;
class Action;
class ActionResultListener;
class CoreSpellTerminalListener;
class PointMovementTerminalListener;
class ItemUseTerminalListener;
class PartyCoordinatorLease;
struct PartyCoordinatorEncounterView;
struct PartySnapshot;
struct HardActionConstraintSet;
struct EncounterTransition;
struct PartyMemberStateChange;
struct EncounterHeartbeat;
enum class EncounterTraceEventClass : std::uint8_t;
enum class EncounterTraceAdmission : std::uint8_t;
struct OwnerAddOwnershipSnapshotEvidence;
struct OwnerHealReceiptSnapshotEvidence;
namespace GroupRaid {
struct AssignmentEvent;
struct AuthorizedAssignment;
enum class AuthorityResult : std::uint8_t;
}
// Hosts submit an authorized owner row plus a typed lifecycle transition.
// Engine derives the exact event identity, lease deadline and authority target.
enum class OwnerAssignmentTransition : std::uint8_t
{
    Reject,
    Start,
    Succeed,
    Interrupt,
    RenewLease
};
struct OwnerReceiptTransitionResult
{
    bool transitionAttempted = false;
    OwnerAssignmentTransition transition = OwnerAssignmentTransition::Reject;
    GroupRaid::AuthorityResult authorityResult{};
};
GroupRaid::AuthorityResult ApplyGroupRaidOwnerAssignmentTransition(
    GroupRaid::AuthorizedAssignment const& assignment,
    std::uint32_t nowMs, OwnerAssignmentTransition transition);
// Lower-level detached event entrypoint retained for Engine lifecycle adapters.
GroupRaid::AuthorityResult ApplyGroupRaidOwnerAssignmentEvent(
    GroupRaid::AssignmentEvent const& event);
// Core lifecycle adapters report target departure as detached identity values.
// Engine resolves the exact Group/Map shard and owns reservation/lease cleanup.
// Production Host receives an opaque strong lifetime lease, never a Coordinator capability.
PartyCoordinatorLease GetOrCreatePartyCoordinatorLease(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId);
// Concrete shard acquisition remains available to Engine/simulator fixtures only.
// Group zero (Battleground groups) fails closed and remains on the legacy path.
std::shared_ptr<PartyCoordinator> GetOrCreatePartyCoordinator(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId);
// Return the immutable incarnation ID of the existing exact shard; zero means absent.
std::uint64_t GetPartyCoordinatorIncarnationId(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId);
// Snapshot construction stays in the owning-Map Host; cache/epoch/reconciliation
// and publication of the detached value stay in Engine. Production snapshot access
// resolves the existing exact shard by immutable incarnation ID and key. The
// Coordinator-reference overloads remain only for isolated, unregistered fixtures.
PartySnapshot const* GetPartyCoordinatorSnapshotIfFresh(
    PartyCoordinator& coordinator, std::uint32_t groupId, std::uint32_t mapId,
    std::uint32_t instanceId, std::uint32_t nowMs, std::uint32_t maxAgeMs);
bool ReconcilePartyCoordinatorHealReservationsForMembers(
    PartyCoordinator& coordinator, std::uint32_t groupId, std::uint32_t mapId,
    std::uint32_t instanceId, std::vector<std::uint64_t> const& memberGuids);
bool InvalidatePartyCoordinatorSnapshot(
    PartyCoordinator& coordinator, std::uint32_t groupId, std::uint32_t mapId,
    std::uint32_t instanceId);
std::uint32_t NextPartyCoordinatorSnapshotEpoch(
    PartyCoordinator& coordinator, std::uint32_t groupId, std::uint32_t mapId,
    std::uint32_t instanceId);
bool PublishPartyCoordinatorSnapshot(
    PartyCoordinator& coordinator, std::uint32_t groupId, std::uint32_t mapId,
    std::uint32_t instanceId, PartySnapshot snapshot, std::uint32_t nowMs);

PartySnapshot const* GetPartyCoordinatorSnapshotIfFresh(
    std::uint64_t expectedIncarnationId, std::uint32_t groupId,
    std::uint32_t mapId, std::uint32_t instanceId,
    std::uint32_t nowMs, std::uint32_t maxAgeMs);
bool ReconcilePartyCoordinatorHealReservationsForMembers(
    std::uint64_t expectedIncarnationId, std::uint32_t groupId,
    std::uint32_t mapId, std::uint32_t instanceId,
    std::vector<std::uint64_t> const& memberGuids);
bool InvalidatePartyCoordinatorSnapshot(
    std::uint64_t expectedIncarnationId, std::uint32_t groupId,
    std::uint32_t mapId, std::uint32_t instanceId);
std::uint32_t NextPartyCoordinatorSnapshotEpoch(
    std::uint64_t expectedIncarnationId, std::uint32_t groupId,
    std::uint32_t mapId, std::uint32_t instanceId);
bool PublishPartyCoordinatorSnapshot(
    std::uint64_t expectedIncarnationId, std::uint32_t groupId,
    std::uint32_t mapId, std::uint32_t instanceId,
    PartySnapshot snapshot, std::uint32_t nowMs);
bool NotifyTargetRemovedFromMap(std::uint32_t groupId, std::uint32_t mapId,
                                std::uint32_t instanceId, std::uint64_t targetGuid);
// A dead or departing party member releases target-side and owner-side rows in one exact shard.
bool NotifyPartyMemberUnavailable(std::uint32_t groupId, std::uint32_t mapId,
                                  std::uint32_t instanceId, std::uint64_t memberGuid);
// Retire only rows owned by one Bot; reservations targeting that Bot remain intact.
bool NotifyPartyCoordinatorOwnerReleased(std::uint32_t groupId, std::uint32_t mapId,
                                         std::uint32_t instanceId, std::uint64_t ownerGuid);
// Release only the exact resurrection corpse reservation when its Core Spell terminates.
bool NotifyResurrectionReservationReleased(std::uint32_t groupId, std::uint32_t mapId,
                                           std::uint32_t instanceId, std::uint64_t targetGuid,
                                           std::uint64_t ownerGuid);
// Apply per-tick coordinator maintenance only to an already-existing exact shard.
bool ConfigureAndPrunePartyCoordinator(std::uint32_t groupId, std::uint32_t mapId,
                                       std::uint32_t instanceId,
                                       std::uint32_t detailLimit,
                                       std::uint32_t importantLimit,
                                       std::uint32_t nowMs);
// Observe an encounter only through its existing exact shard and matching snapshot identity.
bool ObservePartyCoordinatorEncounter(std::uint32_t groupId, std::uint32_t mapId,
                                      std::uint32_t instanceId,
                                      PartySnapshot const& snapshot,
                                      std::uint32_t nowMs, std::uint32_t settleMs,
                                      EncounterTransition& transition);
bool PublishPartyCoordinatorHardActionConstraints(
    std::uint64_t expectedIncarnationId,
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    PartySnapshot const& snapshot,
    HardActionConstraintSet const& constraints);
// Close an active encounter only through its existing exact Group/Map/instance shard.
// The transition is detached value data; Host retains trace formatting/output.
bool ClosePartyCoordinatorEncounter(std::uint32_t groupId, std::uint32_t mapId,
                                    std::uint32_t instanceId, std::uint32_t nowMs,
                                    char const* reason,
                                    EncounterTransition& transition);
// Read a detached active-encounter view from the exact registered shard.
// The immutable Coordinator incarnation ID replaces a Host-held pointer identity fence.
bool GetPartyCoordinatorEncounterView(
    std::uint64_t expectedIncarnationId,
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint32_t nowMs, PartyCoordinatorEncounterView& view);
// Sample non-Bot member state only through the active exact shard; results are detached values.
bool ObservePartyCoordinatorMemberStateChanges(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    PartySnapshot const& snapshot, std::vector<PartyMemberStateChange>& changes);
// Begin a shared party heartbeat only for the exact active shard and snapshot.
bool TryBeginPartyCoordinatorHeartbeat(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    PartySnapshot const& snapshot, std::uint32_t nowMs, std::uint32_t intervalMs,
    EncounterHeartbeat& heartbeat);
// Admission is exact-shard routed; Terminal remains admissible after encounter close.
EncounterTraceAdmission TryAdmitPartyCoordinatorTraceEvent(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t encounterId, EncounterTraceEventClass eventClass);
// Ordinary trace sequences require the active exact shard; ActionTerminal also
// supports bounded Core Spell completion callbacks delivered after combat settles.
std::uint32_t NextPartyCoordinatorEncounterSequence(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t encounterId, EncounterTraceEventClass eventClass);

// The owning-Map host supplies live facts and performs the Core preflight;
// Engine policy decides whether a pending Heal assignment is rejected, left
// pending, or may enter its Start transition.
enum class PendingHealReceiptPreflight : std::uint8_t
{
    NotChecked,
    Rejected,
    Accepted
};
enum class PendingHealReceiptDecision : std::uint8_t
{
    Reject,
    KeepPending,
    RequestCorePreflight,
    Start
};
// Detached facts captured from a live recipient on its owning Map.
// Core pointers are consumed only by the Host capture adapter.
struct OwnerHealRecipientLiveEvidence
{
    bool resolvedOnOwningMap = false;
    bool isPlayer = false;
    bool matchesResolvedPlayer = false;
    bool inWorld = false;
    bool alive = false;
    bool sameGroup = false;
    bool groupMember = false;
    bool sameMap = false;
    bool injured = false;
    bool atFullHealth = false;
};
struct PendingHealReceiptEvidence
{
    bool supportedHealer = false;
    bool validSpellProfile = false;
    bool validRecipientSnapshot = false;
    bool validLiveRecipient = false;
    bool botBusy = false;
    PendingHealReceiptPreflight corePreflight = PendingHealReceiptPreflight::NotChecked;
};
PendingHealReceiptEvidence BuildPendingHealReceiptEvidence(
    OwnerHealReceiptSnapshotEvidence const& snapshot,
    OwnerHealRecipientLiveEvidence const& live);
PendingHealReceiptDecision EvaluatePendingHealReceipt(
    PendingHealReceiptEvidence const& evidence);
OwnerReceiptTransitionResult ApplyOwnerReceiptDecision(
    GroupRaid::AuthorizedAssignment const& assignment, std::uint32_t nowMs,
    PendingHealReceiptDecision decision);

enum class InFlightHealReceiptPreflight : std::uint8_t
{
    NotChecked,
    Rejected,
    Accepted
};
enum class InFlightHealReceiptDecision : std::uint8_t
{
    KeepPending,
    Interrupt,
    Succeed,
    RequestCorePreflight,
    RenewLease
};
struct InFlightHealReceiptEvidence
{
    bool recipientContextComplete = false;
    bool recipientAlive = false;
    bool recipientAtFullHealth = false;
    bool hasExecutionAction = false;
    bool supportedHealer = false;
    bool matchingSpellProfile = false;
    bool sameHealAlreadyCasting = false;
    bool botBusy = false;
    InFlightHealReceiptPreflight corePreflight = InFlightHealReceiptPreflight::NotChecked;
};
InFlightHealReceiptEvidence BuildInFlightHealReceiptEvidence(
    OwnerHealReceiptSnapshotEvidence const& snapshot,
    OwnerHealRecipientLiveEvidence const& live,
    bool hasExecutionAction);
InFlightHealReceiptDecision EvaluateInFlightHealReceipt(
    InFlightHealReceiptEvidence const& evidence);
OwnerReceiptTransitionResult ApplyOwnerReceiptDecision(
    GroupRaid::AuthorizedAssignment const& assignment, std::uint32_t nowMs,
    InFlightHealReceiptDecision decision);

enum class PendingAddOwnershipReceiptDecision : std::uint8_t
{
    KeepPending,
    Reject,
    Start
};
struct PendingAddOwnershipLiveEvidence
{
    bool targetResolved = false;
    bool targetAlive = false;
    bool targetInWorld = false;
    bool targetOnOwningMap = false;
    bool victimResolved = false;
    bool victimMatchesTarget = false;
    bool victimAlive = false;
    bool victimInWorld = false;
    bool victimOnOwningMap = false;
    bool victimGuidMatchesSubject = false;
};
struct PendingAddOwnershipReceiptEvidence
{
    bool ownsObservedVictim = false;
    bool completeOwnerPreflight = false;
    bool ownerOrTargetRefutesAssignment = false;
};
PendingAddOwnershipReceiptEvidence BuildPendingAddOwnershipReceiptEvidence(
    OwnerAddOwnershipSnapshotEvidence const& snapshot,
    PendingAddOwnershipLiveEvidence const& live);
PendingAddOwnershipReceiptDecision EvaluatePendingAddOwnershipReceipt(
    PendingAddOwnershipReceiptEvidence const& evidence);
OwnerReceiptTransitionResult ApplyOwnerReceiptDecision(
    GroupRaid::AuthorizedAssignment const& assignment, std::uint32_t nowMs,
    PendingAddOwnershipReceiptDecision decision);

enum class InFlightAddOwnershipReceiptDecision : std::uint8_t
{
    KeepPending,
    Interrupt,
    Succeed,
    RenewLease
};
struct InFlightAddOwnershipLiveEvidence
{
    bool targetResolvedOnOwningMap = false;
    bool targetAlive = false;
    bool actorAlive = false;
    bool victimResolved = false;
    bool victimMatchesTarget = false;
    bool victimAlive = false;
    bool victimInWorld = false;
    bool victimOnOwningMap = false;
};
struct InFlightAddOwnershipReceiptEvidence
{
    bool targetResolvedOnOwningMap = false;
    bool targetAlive = false;
    bool victimDrifted = false;
    bool hostilesComplete = false;
    bool hostileAlive = false;
    bool hostileCrowdControlProtected = false;
    bool snapshotOwnerInCombat = false;
    bool snapshotOwnerVictimMatches = false;
    bool mapOwnerInCombat = false;
    bool mapOwnerVictimMatches = false;
};
InFlightAddOwnershipReceiptEvidence BuildInFlightAddOwnershipReceiptEvidence(
    OwnerAddOwnershipSnapshotEvidence const& snapshot,
    InFlightAddOwnershipLiveEvidence const& live);
InFlightAddOwnershipReceiptDecision EvaluateInFlightAddOwnershipReceipt(
    InFlightAddOwnershipReceiptEvidence const& evidence);
OwnerReceiptTransitionResult ApplyOwnerReceiptDecision(
    GroupRaid::AuthorizedAssignment const& assignment, std::uint32_t nowMs,
    InFlightAddOwnershipReceiptDecision decision);
struct PendingActionDispatchSummary
{
    std::size_t expired = 0;
    std::size_t expiredContinuations = 0;
    std::size_t dequeued = 0;
    std::size_t staleContext = 0;
    std::size_t rejected = 0;
    std::size_t requeued = 0;
    std::size_t queueFull = 0;
    std::size_t selected = 0;
    std::size_t executed = 0;
    std::size_t failed = 0;
    std::size_t newlyQueued = 0;
    std::vector<CandidateEvaluation> completedCandidates;
};

class PartyBotEngine : public ActionContinuationSink {
public:
    void AddStrategy(std::shared_ptr<Strategy> strategy);
    bool RegisterAction(std::shared_ptr<Action> action);
    // Drop installed policy registrations while preserving Core lifecycle listeners.
    void ClearPolicies();
    bool AddActionResultListener(std::shared_ptr<ActionResultListener> listener);
    bool AddCoreSpellTerminalListener(std::shared_ptr<CoreSpellTerminalListener> listener);
    std::size_t GetCoreSpellTerminalListenerCount() const { return m_coreSpellTerminalListeners.size(); }
    void NotifyCoreSpellTerminal(CoreSpellTerminalEvent const& event) const;
    bool AddPointMovementTerminalListener(std::shared_ptr<PointMovementTerminalListener> listener);
    std::size_t GetPointMovementTerminalListenerCount() const { return m_pointMovementTerminalListeners.size(); }
    void NotifyPointMovementTerminal(PointMovementTerminalEvent const& event) const;
    bool AddItemUseTerminalListener(std::shared_ptr<ItemUseTerminalListener> listener);
    ItemUseTrackerResult BeginItemUse(ItemUseRequestDescriptor const& request, ItemUseId& itemUseId);
    ItemUseTrackerResult RegisterItemUseChild(ItemUseId itemUseId, std::uint8_t slotIndex,
        std::uint32_t spellId, bool triggered, ItemUseChildId& childId);
    ItemUseTrackerResult MarkItemUseSlotSkipped(ItemUseId itemUseId, std::uint8_t slotIndex);
    ItemUseTrackerResult CloseItemUseDispatch(ItemUseId itemUseId, std::uint32_t nowMs);
    ItemUseTrackerResult RecordItemUseChildTerminal(ItemUseId itemUseId, ItemUseChildId childId,
        ItemUseChildStatus status, std::uint32_t nowMs);
    ItemUseTrackerResult RecordItemUseMutation(ItemUseMutationEvent const& event);
    std::size_t PruneExpiredItemUses(std::uint32_t nowMs);
    std::size_t ExpireAllItemUses(std::uint32_t nowMs);
    bool PopItemUseMutationEvent(ItemUseMutationEvent& event);
    std::size_t GetPendingItemUseCount() const { return m_itemUseAggregateTracker.GetPendingRootCount(); }
    void NotifyItemUseTerminal(ItemUseTerminalEvent const& event) const;
    ActionContinuationEnqueueResult QueueActionDependency(
        DecisionContext const& context, ActionDependencyRequest const& request,
        ActionCandidate const& continuationCandidate) const override;
    ActionContinuationEnqueueResult QueueActionContinuation(
        DecisionContext const& context, ActionCandidate const& parentCandidate,
        ActionCandidate const& continuationCandidate, std::uint32_t lifetimeMs) const override;
    std::size_t GetPendingContinuationCount() const { return m_actionContinuationQueue.Size(); }
    std::size_t GetActionResultListenerCount() const {
        return m_actionResultListeners.size();
    }
    void AddMultiplier(std::shared_ptr<Multiplier> multiplier);
    bool InvalidateValue(std::string const& name) const;
    void InvalidateAllValues() const;
    void InvalidateDecisionState() const;
    void ResetDecisionState() const;
    bool InvalidateTrigger(std::string const& strategyName,
                           std::string const& triggerName) const;
    void InvalidateAllTriggers() const;
    DecisionReport Evaluate(DecisionContext const& context) const;
    PendingActionEnqueueResult QueuePendingAction(
        DecisionContext const& context, ActionCandidate const& candidate) const;
    std::size_t QueueSelectedActions(
        DecisionContext const& context, DecisionReport& report) const;
    PendingActionDispatchSummary ExecutePendingActions(
        DecisionContext& context, std::size_t maxActionsPerDispatch = 8,
        std::uint32_t blockedChannelMask = 0) const;
    PendingActionDispatchSummary ExecuteDecisionCycle(
        DecisionContext& context, DecisionReport& report) const;
    std::size_t GetPendingActionCount() const { return m_pendingActionQueue.Size(); }
    void ClearPendingActions() const {
        m_pendingActionQueue.Clear();
        m_actionContinuationQueue.Clear();
        m_recentCoreSpellTerminals.clear();
        m_recentActionResults.clear();
        m_recentPointMovementTerminals.clear();
        m_recentItemUseTerminals.clear();
        m_itemUseAggregateTracker.Clear();
    }
    // Only call when Strategy mode owns the relevant decision domain.
    void ExecuteSelected(DecisionContext& context, DecisionReport& report) const;
private:
    CandidateEvaluation EvaluateCandidate(
        DecisionContext const& context, ActionCandidate candidate) const;
    void NotifyActionResult(DecisionContext const& context,
                            CandidateEvaluation const& evaluation,
                            ActionId actionId, bool attempted,
                            ActionResult result, char const* reason) const;
    std::shared_ptr<Action> FindAction(std::string const& name) const;
    bool ReleaseContinuation(ActionContinuationQueue::Entry const& entry,
                             std::uint32_t nowMs, bool& pendingQueueFull) const;
    bool ReleaseReadyActionDependencies(
        std::uint32_t nowMs, ActionCandidate const* registeringCandidate = nullptr) const;
    void RememberCoreSpellTerminal(CoreSpellTerminalEvent const& event) const;
    void RememberActionResult(ActionResultEvent const& event) const;
    void RememberPointMovementTerminal(PointMovementTerminalEvent const& event) const;
    void RememberItemUseTerminal(ItemUseTerminalEvent const& event) const;
    std::vector<std::shared_ptr<Strategy>> m_strategies;
    std::map<std::string, std::shared_ptr<Action>> m_actions;
    std::vector<std::shared_ptr<Multiplier>> m_multipliers;
    std::vector<std::shared_ptr<ActionResultListener>> m_actionResultListeners;
    std::vector<std::shared_ptr<CoreSpellTerminalListener>> m_coreSpellTerminalListeners;
    std::vector<std::shared_ptr<PointMovementTerminalListener>> m_pointMovementTerminalListeners;
    std::vector<std::shared_ptr<ItemUseTerminalListener>> m_itemUseTerminalListeners;
    mutable ItemUseAggregateTracker m_itemUseAggregateTracker;
    mutable ValueCache m_valueCache;
    mutable TriggerScheduler m_triggerScheduler;
    mutable PendingActionQueue m_pendingActionQueue;
    mutable ActionContinuationQueue m_actionContinuationQueue;
    mutable std::vector<CoreSpellTerminalEvent> m_recentCoreSpellTerminals;
    mutable std::vector<ActionResultEvent> m_recentActionResults;
    mutable std::vector<PointMovementTerminalEvent> m_recentPointMovementTerminals;
    mutable std::vector<ItemUseTerminalEvent> m_recentItemUseTerminals;
};
}
#endif
