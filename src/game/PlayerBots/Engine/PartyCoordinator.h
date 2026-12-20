#ifndef MANGOS_PARTYBOT_PARTY_COORDINATOR_H
#define MANGOS_PARTYBOT_PARTY_COORDINATOR_H
#include "PartySnapshot.h"
#include "HostileOwnership.h"
#include "Formation.h"
#include <memory>
#include <vector>
namespace PartyBotEngine {
struct Reservation {
    ReservationType type = ReservationType::Target;
    Guid targetGuid = 0, ownerGuid = 0;
    std::uint32_t expiresAtMs = 0, amount = 0, spellId = 0;
    ActionId actionId = 0;
};

// A pending threat-producing action may affect multiple hostiles and may
// generate threat under a pet/guardian GUID rather than the acting bot GUID.
// ownerGuid identifies the bot that owns the action; threatOwnerGuid is the
// exact Unit GUID whose ThreatManager reference will receive the threat.
struct ThreatReservation {
    Guid ownerGuid = 0;
    Guid threatOwnerGuid = 0;
    Guid hostileGuid = 0;
    ThreatActionId actionId = 0;
    float threatPoints = 0.0f;
    std::uint32_t expiresAtMs = 0;
};

// Narrow capability presented to synchronous Core command hosts. It exposes
// only command-scoped reservation/lifecycle operations; observation history,
// assignment, formation and encounter mutation stay private to Engine policy.
class CoreCommandCoordinator
{
public:
    virtual ~CoreCommandCoordinator() = default;

    virtual bool TryReserve(Reservation const& reservation, std::uint32_t nowMs) = 0;
    virtual bool HasReservation(ReservationType type, Guid targetGuid,
                                Guid exceptOwner, std::uint32_t nowMs) = 0;
    virtual std::uint32_t GetReservedAmount(ReservationType type, Guid targetGuid,
                                            Guid exceptOwner, std::uint32_t nowMs) = 0;
    virtual bool ReleaseReservation(ReservationType type, Guid targetGuid,
                                    Guid ownerGuid) = 0;
    virtual bool ReleaseReservation(ReservationType type, Guid targetGuid,
                                    Guid ownerGuid, ActionId actionId,
                                    std::uint32_t spellId) = 0;
    virtual void ReleaseThreatAction(ThreatActionId actionId, Guid ownerGuid) = 0;

    virtual std::uint64_t GetEncounterId() const = 0;
    virtual std::uint32_t GetEncounterGroupId() const = 0;
    virtual std::uint32_t GetEncounterMapId() const = 0;
    virtual std::uint32_t GetEncounterInstanceId() const = 0;
    virtual bool HasActiveEncounter() const = 0;
    virtual void InvalidateSnapshot() = 0;
};


enum class EncounterTransitionKind : std::uint8_t { None, Started, Ended };

struct PartyMemberStateChange
{
    Guid memberGuid = 0;
    std::uint32_t healthBefore = 0, healthAfter = 0;
    std::uint32_t maxHealthBefore = 0, maxHealthAfter = 0;
    bool wasAlive = false, isAlive = false;
};

// Actual post-mitigation health loss from Unit::DealDamage; historical only.
struct ObservedDamageEvent
{
    Guid targetGuid = 0;
    Guid attackerGuid = 0;
    std::uint32_t damageAmount = 0;
    std::uint32_t healthBefore = 0;
    std::uint32_t healthAfter = 0;
    std::uint32_t spellId = 0;
    std::uint32_t occurredAtMs = 0;
    std::uint8_t damageType = 0;
    // Present only for ordinary melee DIRECT_DAMAGE events carrying Core CleanDamage.
    std::uint32_t physicalMitigationAmount = 0, absorbedAmount = 0;
    std::int32_t resistedAmount = 0;
    bool mitigationDetailsKnown = false;
    // Spell-direct CleanDamage carries absorb/resist, but no physical mitigation.
    std::uint32_t spellAbsorbedAmount = 0;
    std::int32_t spellResistedAmount = 0;
    bool spellMitigationDetailsKnown = false;
    // Real Aura::PeriodicTick CleanDamage absorb/resist, separate from direct spells.
    std::uint32_t periodicAbsorbedAmount = 0;
    std::int32_t periodicResistedAmount = 0;
    bool periodicMitigationDetailsKnown = false;
    std::uint32_t groupId = 0, mapId = 0, instanceId = 0;
};

struct EncounterHeartbeat
{
    std::uint64_t encounterId = 0;
    std::uint32_t sequence = 0;
    std::uint32_t groupId = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint32_t elapsedMs = 0;
};

enum class EncounterTraceEventClass : std::uint8_t
{
    Detail,
    Important,
    Terminal
};

enum class EncounterTraceAdmission : std::uint8_t
{
    Accepted,
    Suppressed,
    EmitLimitMarker
};

struct EncounterTransition {
    EncounterTransitionKind kind = EncounterTransitionKind::None;
    std::uint64_t encounterId = 0;
    std::uint32_t sequence = 0;
    std::uint32_t groupId = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint32_t elapsedMs = 0;
    char const* reason = "none";
};

class PartyCoordinator : public CoreCommandCoordinator {
public:
    bool TryReserve(Reservation const& reservation, std::uint32_t nowMs) override;
    bool HasReservation(ReservationType type, Guid targetGuid, Guid exceptOwner, std::uint32_t nowMs) override;
    std::uint32_t GetReservedAmount(ReservationType type, Guid targetGuid, Guid exceptOwner, std::uint32_t nowMs) override;
    static std::uint32_t const MaxObservedDamageEvents = 128;
    static std::uint32_t const MaxObservedDamageWindowMs = 8000;
    bool RecordObservedDamage(ObservedDamageEvent const& event, std::uint32_t nowMs);
    bool CopyRecentObservedDamageEvents(Guid targetGuid, std::uint32_t nowMs,
                                        std::uint32_t windowMs,
                                        std::vector<ObservedDamageEvent>& events) const;
    // Encounter-wide view used to detect when a current hostile source
    // recently changed targets; target-filtered history alone cannot see that transition.
    bool CopyRecentEncounterObservedDamageEvents(
        std::uint32_t nowMs, std::uint32_t windowMs,
        std::vector<ObservedDamageEvent>& events) const;
    void ReleaseOwner(Guid ownerGuid);
    // A target leaving its map shard invalidates reservations held by any owner.
    bool ReleaseReservationsForTarget(Guid targetGuid);
    // Reconcile Heal rows against the live same-Map Group roster on the Map thread.
    bool ReconcileHealReservationsForMembers(std::vector<Guid> const& memberGuids);
    bool ReleaseReservation(ReservationType type, Guid targetGuid, Guid ownerGuid) override;
    bool ReleaseReservation(ReservationType type, Guid targetGuid, Guid ownerGuid,
                            ActionId actionId, std::uint32_t spellId) override;

    // Explicit, encounter-scoped one-owner-per-hostile claims. Different
    // hostiles may be split across Tank owners; one hostile cannot be claimed
    // by competing roles. Claims are validated against complete value snapshots.
    static std::size_t const MaxHostileOwnershipLeases = 64;
    bool TryAssignHostile(Guid hostileGuid, Guid ownerGuid,
                          HostileAssignmentKind kind, PartySnapshot const& snapshot,
                          std::uint32_t expiresAtMs, std::uint32_t nowMs);
    bool GetHostileAssignment(Guid hostileGuid, std::uint32_t nowMs,
                              HostileOwnershipLease& lease);
    bool IsHostileAssignmentCurrent(
        Guid hostileGuid, Guid ownerGuid, std::uint64_t leaseId,
        PartySnapshot const& snapshot, std::uint32_t nowMs);
    bool RenewHostileAssignment(
        Guid hostileGuid, Guid ownerGuid, std::uint64_t leaseId,
        PartySnapshot const& snapshot, std::uint32_t expiresAtMs,
        std::uint32_t nowMs);
    bool HasHostileAssignment(Guid hostileGuid, Guid exceptOwner,
                              std::uint32_t nowMs);
    bool ReleaseHostileAssignment(Guid hostileGuid, Guid ownerGuid);
    // Incomplete/cross-shard snapshots never release ownership. Complete
    // snapshots reconcile death, despawn, CC, owner departure and target switches.
    bool ReconcileHostileAssignments(PartySnapshot const& snapshot, std::uint32_t nowMs);
    std::size_t GetHostileAssignmentCount() const
    { return m_hostileOwnershipLeases.size(); }

    // Stable, value-only formation slots shared by every Bot in this party shard.
    void ReconcileFormationAssignments(PartySnapshot const& snapshot)
    { m_formationAssignments.Reconcile(snapshot); }
    std::uint8_t GetFormationSlot(Guid botGuid) const
    { return m_formationAssignments.GetSlot(botGuid); }
    void PruneExpired(std::uint32_t nowMs);
    std::vector<Reservation> const& GetReservations() const { return m_reservations; }

    // Action IDs are process-wide and nonzero so late Core terminals cannot
    // collide with a successor action after map-shard rebinding.
    ActionId NextActionId();
    ThreatActionId NextThreatActionId() { return NextActionId(); }
    bool TryReserveThreatImpact(ThreatReservation const& reservation, std::uint32_t nowMs);
    float GetReservedThreatImpact(Guid hostileGuid, Guid threatOwnerGuid,
                                  ThreatActionId exceptActionId, std::uint32_t nowMs) const;
    void ReleaseThreatAction(ThreatActionId actionId);
    void ReleaseThreatAction(ThreatActionId actionId, Guid ownerGuid) override;
    std::size_t GetThreatReservationCount() const { return m_threatReservations.size(); }

    // One map/instance-scoped encounter lifecycle shared by every bot in the party.
    // Calls consume value-only snapshots; no Core object pointers are retained.
    EncounterTransition ObserveEncounter(PartySnapshot const& snapshot,
                                         std::uint32_t nowMs,
                                         std::uint32_t settleMs);
    EncounterTransition CloseEncounter(std::uint32_t nowMs, char const* reason);
    // Emit one shared, interval-limited party snapshot heartbeat per active encounter.
    bool TryBeginEncounterHeartbeat(std::uint32_t nowMs, std::uint32_t intervalMs,
                                    EncounterHeartbeat& heartbeat);
    std::vector<PartyMemberStateChange> ObserveNonBotPartyMemberStateChanges(
        PartySnapshot const& snapshot);
    std::uint32_t NextEncounterSequence();
    EncounterTraceAdmission TryAdmitEncounterTraceEvent(
        std::uint64_t encounterId, EncounterTraceEventClass eventClass);
    // Defaults keep normal encounter traces compact on the 1 OCPU ARM64 host.
    static std::uint32_t const MaxDetailTraceEvents = 1024;
    static std::uint32_t const MaxImportantTraceEvents = 256;
    // Runtime settings may lower the defaults, but cannot make one encounter unbounded.
    static std::uint32_t const HardMaxDetailTraceEvents = 4096;
    static std::uint32_t const HardMaxImportantTraceEvents = 1024;
    void ConfigureEncounterTraceBudget(std::uint32_t detailLimit,
                                       std::uint32_t importantLimit);
    std::uint64_t GetEncounterId() const override { return m_encounterId; }
    std::uint32_t GetEncounterGroupId() const override { return m_encounterGroupId; }
    std::uint32_t GetEncounterMapId() const override { return m_encounterMapId; }
    std::uint32_t GetEncounterInstanceId() const override { return m_encounterInstanceId; }
    std::uint32_t GetEncounterElapsedMs(std::uint32_t nowMs) const {
        return m_encounterActive ? nowMs - m_encounterStartedAtMs : 0;
    }
    bool HasActiveEncounter() const override { return m_encounterActive; }

    std::uint32_t NextSnapshotEpoch();
    void SetSnapshot(PartySnapshot snapshot);
    void InvalidateSnapshot() override { m_hasSnapshot = false; }
    PartySnapshot const* GetSnapshotIfFresh(std::uint32_t nowMs, std::uint32_t maxAgeMs) const;

private:
    bool CopyRecentObservedDamageEventsImpl(
        Guid targetGuid, std::uint32_t nowMs, std::uint32_t windowMs,
        std::vector<ObservedDamageEvent>& events) const;
    static bool IsExpired(std::uint32_t nowMs, std::uint32_t expiresAtMs);
    std::vector<Reservation> m_reservations;
    std::vector<ThreatReservation> m_threatReservations;
    std::vector<HostileOwnershipLease> m_hostileOwnershipLeases;
    FormationAssignments m_formationAssignments;
    struct TrackedNonBotPartyMemberState
    {
        Guid memberGuid = 0;
        std::uint32_t health = 0, maxHealth = 0;
        bool alive = false;
    };
    std::vector<TrackedNonBotPartyMemberState> m_trackedNonBotPartyMembers;
    std::vector<ObservedDamageEvent> m_observedDamageEvents;
    std::uint32_t m_observedDamageIncompleteAtMs = 0;
    bool m_hasObservedDamageIncomplete = false;
    PartySnapshot m_snapshot;
    std::uint64_t m_encounterId = 0;
    std::uint32_t m_encounterSequence = 0;
    std::uint32_t m_encounterGroupId = 0;
    std::uint32_t m_encounterMapId = 0;
    std::uint32_t m_encounterInstanceId = 0;
    std::uint32_t m_encounterStartedAtMs = 0;
    std::uint32_t m_lastCombatAtMs = 0;
    std::uint32_t m_lastEncounterHeartbeatAtMs = 0;
    std::uint32_t m_nextSnapshotEpoch = 0;
    std::uint64_t m_traceBudgetEncounterId = 0;
    std::uint32_t m_traceDetailEvents = 0;
    std::uint32_t m_traceImportantEvents = 0;
    std::uint32_t m_traceDetailLimit = MaxDetailTraceEvents;
    std::uint32_t m_traceImportantLimit = MaxImportantTraceEvents;
    bool m_traceLimitMarkerEmitted = false;
    bool m_traceTerminalEmitted = false;
    bool m_encounterActive = false;
    bool m_hasEncounterHeartbeat = false;
    bool m_hasSnapshot = false;
};

// Registry holds weak references only. PartyBotAI instances must retain a shared_ptr
// for the lifetime of their current (group,map,instance) shard.
class PartyCoordinatorRegistry {
public:
    static std::shared_ptr<PartyCoordinator> GetOrCreate(std::uint32_t groupId,
                                                          std::uint32_t mapId,
                                                          std::uint32_t instanceId);
    static std::shared_ptr<PartyCoordinator> GetExisting(std::uint32_t groupId,
                                                         std::uint32_t mapId,
                                                         std::uint32_t instanceId);
    static void PruneExpired();
};
}
#endif
