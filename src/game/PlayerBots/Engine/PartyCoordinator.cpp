#include "PartyCoordinator.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <map>
#include <mutex>
#include <tuple>
#include <utility>

namespace PartyBotEngine {
// These integral constants are passed by reference to std::min in both the
// coordinator and map-thread config adapter, so C++14 requires definitions.
std::uint32_t const PartyCoordinator::HardMaxDetailTraceEvents;
std::uint32_t const PartyCoordinator::HardMaxImportantTraceEvents;
std::uint32_t const PartyCoordinator::MaxObservedDamageEvents;
std::uint32_t const PartyCoordinator::MaxObservedDamageWindowMs;
std::size_t const PartyCoordinator::MaxHostileOwnershipLeases;

namespace {
using RegistryKey = std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>;
using Registry = std::map<RegistryKey, std::weak_ptr<PartyCoordinator>>;
constexpr std::size_t MaxThreatReservations = 128;

std::atomic<std::uint64_t>& GetNextEncounterId()
{
    static std::atomic<std::uint64_t> nextId(1);
    return nextId;
}

std::atomic<std::uint64_t>& GetNextCoordinatorIncarnationId()
{
    static std::atomic<std::uint64_t> nextId(1);
    return nextId;
}

std::uint64_t AllocateCoordinatorIncarnationId()
{
    std::atomic<std::uint64_t>& nextId = GetNextCoordinatorIncarnationId();
    std::uint64_t candidate = nextId.load(std::memory_order_relaxed);
    while (candidate)
    {
        // Exhaustion permanently disables new incarnation tokens rather than
        // wrapping and allowing a stale cast correlation to match a new shard.
        std::uint64_t const next = candidate + 1;
        if (nextId.compare_exchange_weak(
                candidate, next, std::memory_order_relaxed,
                std::memory_order_relaxed))
            return candidate;
    }
    return 0;
}

// Core spell terminals may arrive when no encounter is active and after a Bot
// has changed map shards. Process-wide IDs prevent a late terminal from one
// coordinator from colliding with a successor action in another coordinator.
std::atomic<ActionId>& GetNextGlobalActionId()
{
    static std::atomic<ActionId> nextId(1);
    return nextId;
}

std::atomic<std::uint64_t>& GetNextGlobalHostileLeaseId()
{
    static std::atomic<std::uint64_t> nextId(1);
    return nextId;
}

std::uint64_t AllocateGlobalHostileLeaseId()
{
    std::atomic<std::uint64_t>& nextId = GetNextGlobalHostileLeaseId();
    std::uint64_t candidate = nextId.load(std::memory_order_relaxed);
    while (candidate)
    {
        std::uint64_t const next = candidate + 1;
        if (nextId.compare_exchange_weak(candidate, next,
                std::memory_order_relaxed, std::memory_order_relaxed))
            return candidate;
    }
    return 0;
}

ActionId AllocateGlobalActionId()
{
    std::atomic<ActionId>& nextId = GetNextGlobalActionId();
    ActionId candidate = nextId.load(std::memory_order_relaxed);
    while (candidate)
    {
        // When the uint64 namespace is exhausted, leave the counter at zero
        // permanently rather than wrapping and reusing an outstanding ID.
        ActionId const next = candidate + 1;
        if (nextId.compare_exchange_weak(
                candidate, next, std::memory_order_relaxed,
                std::memory_order_relaxed))
            return candidate;
    }
    return 0;
}

bool HasElapsed(std::uint32_t nowMs, std::uint32_t sinceMs, std::uint32_t durationMs)
{
    std::uint32_t const elapsed = nowMs - sinceMs;
    // Keep the unsigned subtraction wrap-safe while rejecting backwards or
    // unsupported half-range clock jumps.
    return elapsed < 0x80000000u && elapsed >= durationMs;
}

Registry& GetRegistry() {
    static Registry registry;
    return registry;
}

std::mutex& GetRegistryMutex() {
    static std::mutex mutex;
    return mutex;
}

void PruneExpiredEntries(Registry& registry) {
    for (auto itr = registry.begin(); itr != registry.end();) {
        if (itr->second.expired())
            itr = registry.erase(itr);
        else
            ++itr;
    }
}
}

PartyCoordinator::PartyCoordinator()
    : m_incarnationId(AllocateCoordinatorIncarnationId())
{
}

bool PartyCoordinator::RecordObservedDamage(ObservedDamageEvent const& event,
                                             std::uint32_t nowMs)
{
    if (!m_encounterActive || !m_encounterId)
        return false;
    auto markIncomplete = [this, nowMs]()
    {
        m_observedDamageIncompleteAtMs = nowMs;
        m_hasObservedDamageIncomplete = true;
    };
    std::uint32_t const eventAge = nowMs - event.occurredAtMs;
    if (!event.targetGuid || !event.attackerGuid || !event.damageAmount ||
        !event.healthBefore || event.healthAfter >= event.healthBefore ||
        event.damageAmount != event.healthBefore - event.healthAfter ||
        eventAge >= 0x80000000u || eventAge > MaxObservedDamageWindowMs)
    {
        markIncomplete();
        return false;
    }
    auto itr = m_observedDamageEvents.begin();
    while (itr != m_observedDamageEvents.end())
    {
        std::uint32_t const age = nowMs - itr->occurredAtMs;
        if (age >= 0x80000000u)
        {
            markIncomplete();
            itr = m_observedDamageEvents.erase(itr);
        }
        else if (age > MaxObservedDamageWindowMs)
            itr = m_observedDamageEvents.erase(itr);
        else
            ++itr;
    }
    if (m_observedDamageEvents.size() >= MaxObservedDamageEvents)
    {
        m_observedDamageEvents.erase(m_observedDamageEvents.begin());
        markIncomplete();
    }
    ObservedDamageEvent stored = event;
    stored.groupId = m_encounterGroupId;
    stored.mapId = m_encounterMapId;
    stored.instanceId = m_encounterInstanceId;
    m_observedDamageEvents.push_back(stored);
    return true;
}

bool PartyCoordinator::CopyRecentObservedDamageEvents(
    Guid targetGuid, std::uint32_t nowMs, std::uint32_t windowMs,
    std::vector<ObservedDamageEvent>& events) const
{
    if (!targetGuid)
    {
        events.clear();
        return false;
    }
    return CopyRecentObservedDamageEventsImpl(targetGuid, nowMs, windowMs, events);
}

bool PartyCoordinator::CopyRecentEncounterObservedDamageEvents(
    std::uint32_t nowMs, std::uint32_t windowMs,
    std::vector<ObservedDamageEvent>& events) const
{
    return CopyRecentObservedDamageEventsImpl(0, nowMs, windowMs, events);
}

bool PartyCoordinator::CopyRecentObservedDamageEventsImpl(
    Guid targetGuid, std::uint32_t nowMs, std::uint32_t windowMs,
    std::vector<ObservedDamageEvent>& events) const
{
    events.clear();
    if (!windowMs || windowMs > MaxObservedDamageWindowMs ||
        !m_encounterActive || !m_encounterId)
        return false;
    std::uint32_t const encounterAge = nowMs - m_encounterStartedAtMs;
    if (encounterAge >= 0x80000000u || encounterAge < windowMs)
        return false;
    if (m_hasObservedDamageIncomplete)
    {
        std::uint32_t const incompleteAge = nowMs - m_observedDamageIncompleteAtMs;
        if (incompleteAge >= 0x80000000u || incompleteAge <= windowMs)
            return false;
    }
    for (ObservedDamageEvent const& event : m_observedDamageEvents)
    {
        std::uint32_t const age = nowMs - event.occurredAtMs;
        if (age >= 0x80000000u)
        {
            events.clear();
            return false;
        }
        if (age > windowMs || (targetGuid && event.targetGuid != targetGuid))
            continue;
        if (event.groupId != m_encounterGroupId ||
            event.mapId != m_encounterMapId ||
            event.instanceId != m_encounterInstanceId)
        {
            events.clear();
            return false;
        }
        if (!event.targetGuid || !event.attackerGuid)
        {
            events.clear();
            return false;
        }
        events.push_back(event);
    }
    return true;
}

bool PartyCoordinator::IsExpired(std::uint32_t nowMs, std::uint32_t expiresAtMs) {
    return static_cast<std::int32_t>(nowMs - expiresAtMs) >= 0;
}

void PartyCoordinator::PruneExpired(std::uint32_t nowMs) {
    m_reservations.erase(std::remove_if(m_reservations.begin(), m_reservations.end(),
        [nowMs](Reservation const& r) { return IsExpired(nowMs, r.expiresAtMs); }), m_reservations.end());
    m_threatReservations.erase(std::remove_if(m_threatReservations.begin(), m_threatReservations.end(),
        [nowMs](ThreatReservation const& r) { return IsExpired(nowMs, r.expiresAtMs); }),
        m_threatReservations.end());

    std::vector<std::pair<Guid, Guid>> expiredOwnership;
    m_hostileOwnershipLeases.erase(std::remove_if(
        m_hostileOwnershipLeases.begin(), m_hostileOwnershipLeases.end(),
        [nowMs, &expiredOwnership](HostileOwnershipLease const& lease)
        {
            if (!IsExpired(nowMs, lease.expiresAtMs))
                return false;
            expiredOwnership.push_back(std::make_pair(
                lease.hostileGuid, lease.ownerGuid));
            return true;
        }), m_hostileOwnershipLeases.end());
    for (std::pair<Guid, Guid> const& expired : expiredOwnership)
        m_reservations.erase(std::remove_if(
            m_reservations.begin(), m_reservations.end(),
            [&expired](Reservation const& reservation)
            {
                return reservation.type == ReservationType::Target &&
                    reservation.targetGuid == expired.first &&
                    reservation.ownerGuid == expired.second;
            }), m_reservations.end());
}

bool PartyCoordinator::TryReserve(Reservation const& reservation, std::uint32_t nowMs) {
    PruneExpired(nowMs);
    if (!reservation.targetGuid || !reservation.ownerGuid ||
        IsExpired(nowMs, reservation.expiresAtMs))
        return false;

    if (reservation.type == ReservationType::Target) {
        for (HostileOwnershipLease const& lease : m_hostileOwnershipLeases)
            if (lease.hostileGuid == reservation.targetGuid &&
                lease.ownerGuid != reservation.ownerGuid)
                return false;
    }

    if (reservation.type == ReservationType::Heal) {
        // Healing reservations are additive across Bots. A Bot's successor
        // cast replaces only its own row for the same target.
        if (!reservation.actionId || !reservation.amount || !reservation.spellId)
            return false;
        for (auto& existing : m_reservations) {
            if (existing.type == ReservationType::Heal &&
                existing.targetGuid == reservation.targetGuid &&
                existing.ownerGuid == reservation.ownerGuid) {
                existing = reservation;
                return true;
            }
        }
        m_reservations.push_back(reservation);
        return true;
    }

    if ((reservation.type == ReservationType::CrowdControl ||
         reservation.type == ReservationType::Interrupt ||
         reservation.type == ReservationType::Dispel) &&
        (!reservation.actionId || !reservation.spellId))
        return false;

    for (auto& existing : m_reservations) {
        if (existing.type != reservation.type || existing.targetGuid != reservation.targetGuid)
            continue;
        if (existing.ownerGuid != reservation.ownerGuid)
            return false;
        existing = reservation;
        if (reservation.type == ReservationType::Target)
            for (HostileOwnershipLease& lease : m_hostileOwnershipLeases)
                if (lease.hostileGuid == reservation.targetGuid &&
                    lease.ownerGuid == reservation.ownerGuid)
                    lease.expiresAtMs = reservation.expiresAtMs;
        return true;
    }

    m_reservations.push_back(reservation);
    if (reservation.type == ReservationType::Target)
        for (HostileOwnershipLease& lease : m_hostileOwnershipLeases)
            if (lease.hostileGuid == reservation.targetGuid &&
                lease.ownerGuid == reservation.ownerGuid)
                lease.expiresAtMs = reservation.expiresAtMs;
    return true;
}

bool PartyCoordinator::HasReservation(ReservationType type, Guid targetGuid, Guid exceptOwner,
                                       std::uint32_t nowMs) {
    PruneExpired(nowMs);
    for (auto const& reservation : m_reservations) {
        if (reservation.type == type && reservation.targetGuid == targetGuid &&
            reservation.ownerGuid != exceptOwner)
            return true;
    }
    return false;
}

std::uint32_t PartyCoordinator::GetReservedAmount(ReservationType type, Guid targetGuid,
                                                   Guid exceptOwner, std::uint32_t nowMs) {
    PruneExpired(nowMs);
    std::uint32_t total = 0;
    for (auto const& reservation : m_reservations) {
        if (reservation.type == type && reservation.targetGuid == targetGuid &&
            reservation.ownerGuid != exceptOwner) {
            if (reservation.amount > std::numeric_limits<std::uint32_t>::max() - total)
                return std::numeric_limits<std::uint32_t>::max();
            total += reservation.amount;
        }
    }
    return total;
}

bool PartyCoordinator::ReleaseReservation(ReservationType type, Guid targetGuid,
                                                Guid ownerGuid) {
    // CC/interrupt/dispel reservations must be released by their exact
    // Core Spell action/spell terminal, never by owner/target alone.
    if (type == ReservationType::CrowdControl ||
        type == ReservationType::Interrupt ||
        type == ReservationType::Dispel)
        return false;
    if (!targetGuid || !ownerGuid)
        return false;
    std::size_t const originalSize = m_reservations.size();
    m_reservations.erase(std::remove_if(m_reservations.begin(), m_reservations.end(),
        [type, targetGuid, ownerGuid](Reservation const& reservation)
        {
            return reservation.type == type && reservation.targetGuid == targetGuid &&
                reservation.ownerGuid == ownerGuid;
        }), m_reservations.end());
    bool const reservationReleased = m_reservations.size() != originalSize;
    if (type != ReservationType::Target)
        return reservationReleased;

    std::size_t const ownershipSize = m_hostileOwnershipLeases.size();
    m_hostileOwnershipLeases.erase(std::remove_if(
        m_hostileOwnershipLeases.begin(), m_hostileOwnershipLeases.end(),
        [targetGuid, ownerGuid](HostileOwnershipLease const& lease)
        {
            return lease.hostileGuid == targetGuid &&
                lease.ownerGuid == ownerGuid;
        }), m_hostileOwnershipLeases.end());
    return reservationReleased ||
        m_hostileOwnershipLeases.size() != ownershipSize;
}

bool PartyCoordinator::ReleaseReservation(ReservationType type, Guid targetGuid,
                                                Guid ownerGuid, ActionId actionId,
                                                std::uint32_t spellId) {
    bool const actionScopedType =
        type == ReservationType::Heal ||
        type == ReservationType::CrowdControl ||
        type == ReservationType::Interrupt ||
        type == ReservationType::Dispel;
    if (!actionScopedType || !targetGuid || !ownerGuid || !actionId || !spellId)
        return false;
    std::size_t const originalSize = m_reservations.size();
    m_reservations.erase(std::remove_if(m_reservations.begin(), m_reservations.end(),
        [type, targetGuid, ownerGuid, actionId, spellId](Reservation const& reservation)
        {
            return reservation.type == type &&
                reservation.targetGuid == targetGuid &&
                reservation.ownerGuid == ownerGuid &&
                reservation.actionId == actionId &&
                reservation.spellId == spellId;
        }), m_reservations.end());
    return m_reservations.size() != originalSize;
}

void PartyCoordinator::ReleaseOwner(Guid ownerGuid) {
    m_reservations.erase(std::remove_if(m_reservations.begin(), m_reservations.end(),
        [ownerGuid](Reservation const& reservation) { return reservation.ownerGuid == ownerGuid; }),
        m_reservations.end());
    // The logical action owner can differ from the threat recipient (for example a pet).
    m_threatReservations.erase(std::remove_if(m_threatReservations.begin(), m_threatReservations.end(),
        [ownerGuid](ThreatReservation const& reservation) { return reservation.ownerGuid == ownerGuid; }),
        m_threatReservations.end());
    m_hostileOwnershipLeases.erase(std::remove_if(
        m_hostileOwnershipLeases.begin(), m_hostileOwnershipLeases.end(),
        [ownerGuid](HostileOwnershipLease const& lease)
        { return lease.ownerGuid == ownerGuid; }),
        m_hostileOwnershipLeases.end());
}

bool PartyCoordinator::ReleaseReservationsForTarget(Guid targetGuid) {
    if (!targetGuid)
        return false;
    std::size_t const originalSize = m_reservations.size();
    m_reservations.erase(std::remove_if(m_reservations.begin(), m_reservations.end(),
        [targetGuid](Reservation const& reservation) {
            return reservation.targetGuid == targetGuid;
        }), m_reservations.end());
    std::size_t const originalOwnershipSize = m_hostileOwnershipLeases.size();
    m_hostileOwnershipLeases.erase(std::remove_if(
        m_hostileOwnershipLeases.begin(), m_hostileOwnershipLeases.end(),
        [targetGuid](HostileOwnershipLease const& lease)
        { return lease.hostileGuid == targetGuid; }),
        m_hostileOwnershipLeases.end());
    return m_reservations.size() != originalSize ||
        m_hostileOwnershipLeases.size() != originalOwnershipSize;
}

bool PartyCoordinator::ReconcileHealReservationsForMembers(
    std::vector<Guid> const& memberGuids)
{
    // An empty or malformed roster is not authoritative; retain reservations
    // rather than clearing a shard because its snapshot could not be built.
    if (memberGuids.empty())
        return false;

    auto isCurrentMember = [&memberGuids](Guid guid)
    {
        return guid && std::find(
            memberGuids.begin(), memberGuids.end(), guid) != memberGuids.end();
    };

    std::size_t const originalSize = m_reservations.size();
    m_reservations.erase(std::remove_if(
        m_reservations.begin(), m_reservations.end(),
        [&isCurrentMember](Reservation const& reservation)
        {
            return reservation.type == ReservationType::Heal &&
                (!isCurrentMember(reservation.targetGuid) ||
                 !isCurrentMember(reservation.ownerGuid));
        }), m_reservations.end());
    return m_reservations.size() != originalSize;
}

bool PartyCoordinator::TryAssignHostile(
    Guid hostileGuid, Guid ownerGuid, HostileAssignmentKind kind,
    PartySnapshot const& snapshot, std::uint32_t expiresAtMs,
    std::uint32_t nowMs)
{
    PruneExpired(nowMs);
    if (!m_encounterActive || !m_encounterId ||
        snapshot.groupId != m_encounterGroupId ||
        snapshot.mapId != m_encounterMapId ||
        snapshot.instanceId != m_encounterInstanceId ||
        IsExpired(nowMs, expiresAtMs))
        return false;

    HostileOwnershipLease lease;
    if (!HostileOwnershipPolicy::BuildLease(
            snapshot, hostileGuid, ownerGuid, kind, m_encounterId,
            expiresAtMs, lease))
        return false;

    auto existing = std::find_if(
        m_hostileOwnershipLeases.begin(), m_hostileOwnershipLeases.end(),
        [hostileGuid](HostileOwnershipLease const& row)
        { return row.hostileGuid == hostileGuid; });
    if (existing != m_hostileOwnershipLeases.end() &&
        existing->ownerGuid != ownerGuid)
        return false;
    if (existing == m_hostileOwnershipLeases.end() &&
        m_hostileOwnershipLeases.size() >= MaxHostileOwnershipLeases)
        return false;

    // Exact renewals retain their generation; a kind or target-context change
    // gets a new ID even when the owner remains the same.
    bool const sameAssignment = existing != m_hostileOwnershipLeases.end() &&
        existing->kind == lease.kind &&
        existing->observedVictimGuid == lease.observedVictimGuid &&
        existing->mainTankTargetGuid == lease.mainTankTargetGuid &&
        existing->groupId == lease.groupId &&
        existing->mapId == lease.mapId &&
        existing->instanceId == lease.instanceId &&
        existing->encounterId == lease.encounterId;
    lease.leaseId = sameAssignment
        ? existing->leaseId : AllocateGlobalHostileLeaseId();
    if (!lease.leaseId)
        return false;

    // The generic Target reservation remains the shared exclusivity guard,
    // so typed ownership cannot race another target reservation for this GUID.
    Reservation reservation;
    reservation.type = ReservationType::Target;
    reservation.targetGuid = hostileGuid;
    reservation.ownerGuid = ownerGuid;
    reservation.expiresAtMs = expiresAtMs;
    if (!TryReserve(reservation, nowMs))
        return false;

    // TryReserve prunes expired rows and can compact the lease vector. Re-find
    // after it returns rather than keeping an iterator across that mutation.
    existing = std::find_if(
        m_hostileOwnershipLeases.begin(), m_hostileOwnershipLeases.end(),
        [hostileGuid](HostileOwnershipLease const& row)
        { return row.hostileGuid == hostileGuid; });
    if (existing != m_hostileOwnershipLeases.end())
        *existing = lease;
    else
        m_hostileOwnershipLeases.push_back(lease);
    return true;
}

bool PartyCoordinator::GetHostileAssignment(
    Guid hostileGuid, std::uint32_t nowMs, HostileOwnershipLease& lease)
{
    PruneExpired(nowMs);
    if (!hostileGuid)
        return false;
    HostileOwnershipLease const* found = nullptr;
    for (HostileOwnershipLease const& row : m_hostileOwnershipLeases)
    {
        if (row.hostileGuid != hostileGuid)
            continue;
        if (found)
            return false;
        found = &row;
    }
    if (!found)
        return false;
    lease = *found;
    return true;
}

bool PartyCoordinator::IsHostileAssignmentCurrent(
    Guid hostileGuid, Guid ownerGuid, std::uint64_t leaseId,
    PartySnapshot const& snapshot, std::uint32_t nowMs)
{
    PruneExpired(nowMs);
    if (!m_encounterActive || !m_encounterId || !hostileGuid ||
        !ownerGuid || !leaseId ||
        snapshot.groupId != m_encounterGroupId ||
        snapshot.mapId != m_encounterMapId ||
        snapshot.instanceId != m_encounterInstanceId)
        return false;

    HostileOwnershipLease const* found = nullptr;
    for (HostileOwnershipLease const& lease : m_hostileOwnershipLeases)
    {
        if (lease.hostileGuid != hostileGuid)
            continue;
        if (found)
            return false;
        found = &lease;
    }
    return found && found->ownerGuid == ownerGuid &&
        found->leaseId == leaseId &&
        HostileOwnershipPolicy::IsLeaseCurrent(snapshot, *found, m_encounterId);
}

bool PartyCoordinator::RenewHostileAssignment(
    Guid hostileGuid, Guid ownerGuid, std::uint64_t leaseId,
    PartySnapshot const& snapshot, std::uint32_t expiresAtMs,
    std::uint32_t nowMs)
{
    PruneExpired(nowMs);
    if (!m_encounterActive || !m_encounterId || !hostileGuid ||
        !ownerGuid || !leaseId || IsExpired(nowMs, expiresAtMs) ||
        snapshot.groupId != m_encounterGroupId ||
        snapshot.mapId != m_encounterMapId ||
        snapshot.instanceId != m_encounterInstanceId)
        return false;

    HostileOwnershipLease const* found = nullptr;
    for (HostileOwnershipLease const& lease : m_hostileOwnershipLeases)
    {
        if (lease.hostileGuid != hostileGuid)
            continue;
        if (found)
            return false;
        found = &lease;
    }
    if (!found || found->ownerGuid != ownerGuid ||
        found->leaseId != leaseId ||
        !HostileOwnershipPolicy::IsLeaseCurrent(
            snapshot, *found, m_encounterId))
        return false;

    // Reuse the generic Target reservation as the single TTL authority. Its
    // renewal updates the typed lease deadline without changing its generation.
    Reservation reservation;
    reservation.type = ReservationType::Target;
    reservation.targetGuid = hostileGuid;
    reservation.ownerGuid = ownerGuid;
    reservation.expiresAtMs = expiresAtMs;
    return TryReserve(reservation, nowMs);
}

bool PartyCoordinator::HasHostileAssignment(
    Guid hostileGuid, Guid exceptOwner, std::uint32_t nowMs)
{
    PruneExpired(nowMs);
    if (!hostileGuid)
        return false;
    for (HostileOwnershipLease const& lease : m_hostileOwnershipLeases)
        if (lease.hostileGuid == hostileGuid &&
            lease.ownerGuid != exceptOwner)
            return true;
    return false;
}

bool PartyCoordinator::ReleaseHostileAssignment(
    Guid hostileGuid, Guid ownerGuid)
{
    if (!hostileGuid || !ownerGuid)
        return false;
    std::size_t const originalSize = m_hostileOwnershipLeases.size();
    m_hostileOwnershipLeases.erase(std::remove_if(
        m_hostileOwnershipLeases.begin(), m_hostileOwnershipLeases.end(),
        [hostileGuid, ownerGuid](HostileOwnershipLease const& lease)
        {
            return lease.hostileGuid == hostileGuid &&
                lease.ownerGuid == ownerGuid;
        }), m_hostileOwnershipLeases.end());
    bool const reservationReleased = ReleaseReservation(
        ReservationType::Target, hostileGuid, ownerGuid);
    return m_hostileOwnershipLeases.size() != originalSize ||
        reservationReleased;
}

bool PartyCoordinator::ReconcileHostileAssignments(
    PartySnapshot const& snapshot, std::uint32_t nowMs)
{
    PruneExpired(nowMs);
    // A partial source scan cannot prove that a hostile disappeared. Do not
    // prune ownership on incomplete or cross-shard snapshots.
    if (!m_encounterActive || !m_encounterId || !snapshot.hostilesComplete ||
        snapshot.groupId != m_encounterGroupId ||
        snapshot.mapId != m_encounterMapId ||
        snapshot.instanceId != m_encounterInstanceId)
        return false;

    std::vector<std::pair<Guid, Guid>> released;
    m_hostileOwnershipLeases.erase(std::remove_if(
        m_hostileOwnershipLeases.begin(), m_hostileOwnershipLeases.end(),
        [this, &snapshot, &released](HostileOwnershipLease const& lease)
        {
            if (HostileOwnershipPolicy::IsLeaseCurrent(
                    snapshot, lease, m_encounterId))
                return false;
            released.push_back(std::make_pair(
                lease.hostileGuid, lease.ownerGuid));
            return true;
        }), m_hostileOwnershipLeases.end());

    for (std::pair<Guid, Guid> const& row : released)
        m_reservations.erase(std::remove_if(
            m_reservations.begin(), m_reservations.end(),
            [&row](Reservation const& reservation)
            {
                return reservation.type == ReservationType::Target &&
                    reservation.targetGuid == row.first &&
                    reservation.ownerGuid == row.second;
            }), m_reservations.end());
    return !released.empty();
}

ActionId PartyCoordinator::NextActionId() {
    // Action IDs outlive an encounter and may be delivered after a Bot changes
    // map shards. A process-wide namespace prevents cross-coordinator reuse.
    for (std::size_t attempt = 0; attempt <= m_threatReservations.size(); ++attempt) {
        ActionId const candidate = AllocateGlobalActionId();
        if (!candidate)
            return 0;

        bool inUse = false;
        for (ThreatReservation const& reservation : m_threatReservations) {
            if (reservation.actionId == candidate) {
                inUse = true;
                break;
            }
        }
        if (!inUse)
            return candidate;
    }
    return 0;
}

bool PartyCoordinator::TryReserveThreatImpact(ThreatReservation const& reservation,
                                               std::uint32_t nowMs) {
    PruneExpired(nowMs);

    // Deadlines use the same wrap-safe monotonic millisecond domain as GetMSTime.
    // Require a positive signed delta, which also rejects unsupported deadlines
    // more than INT32_MAX milliseconds into the future.
    if (!reservation.ownerGuid || !reservation.threatOwnerGuid || !reservation.hostileGuid ||
        !reservation.actionId || !std::isfinite(reservation.threatPoints) ||
        reservation.threatPoints <= 0.0f ||
        static_cast<std::int32_t>(reservation.expiresAtMs - nowMs) <= 0)
        return false;

    // One row represents one (action, hostile, actual threat-owner) impact.
    // Re-submitting the same row replaces it, so retries are idempotent.
    for (ThreatReservation& existing : m_threatReservations) {
        if (existing.ownerGuid == reservation.ownerGuid &&
            existing.actionId == reservation.actionId &&
            existing.hostileGuid == reservation.hostileGuid &&
            existing.threatOwnerGuid == reservation.threatOwnerGuid) {
            existing = reservation;
            return true;
        }
    }

    // Fail closed at capacity: never evict another in-flight action's budget.
    if (m_threatReservations.size() >= MaxThreatReservations)
        return false;

    m_threatReservations.push_back(reservation);
    return true;
}

float PartyCoordinator::GetReservedThreatImpact(Guid hostileGuid, Guid threatOwnerGuid,
                                                 ThreatActionId exceptActionId,
                                                 std::uint32_t nowMs) const {
    if (!hostileGuid || !threatOwnerGuid)
        return 0.0f;

    double total = 0.0;
    for (ThreatReservation const& reservation : m_threatReservations) {
        if (!IsExpired(nowMs, reservation.expiresAtMs) &&
            reservation.hostileGuid == hostileGuid &&
            reservation.threatOwnerGuid == threatOwnerGuid &&
            (!exceptActionId || reservation.actionId != exceptActionId))
            total += static_cast<double>(reservation.threatPoints);
    }

    // The bounded list and finite inputs keep the double sum safe; saturate the
    // public float result rather than allowing overflow to become a negative/NaN budget.
    double const maxFloat = static_cast<double>(std::numeric_limits<float>::max());
    return static_cast<float>(std::min(total, maxFloat));
}

void PartyCoordinator::ReleaseThreatAction(ThreatActionId actionId) {
    if (!actionId)
        return;
    m_threatReservations.erase(std::remove_if(m_threatReservations.begin(), m_threatReservations.end(),
        [actionId](ThreatReservation const& reservation) { return reservation.actionId == actionId; }),
        m_threatReservations.end());
}

void PartyCoordinator::ReleaseThreatAction(ThreatActionId actionId, Guid ownerGuid) {
    if (!actionId || !ownerGuid)
        return;
    m_threatReservations.erase(std::remove_if(m_threatReservations.begin(), m_threatReservations.end(),
        [actionId, ownerGuid](ThreatReservation const& reservation) {
            return reservation.actionId == actionId && reservation.ownerGuid == ownerGuid;
        }), m_threatReservations.end());
}

EncounterTransition PartyCoordinator::ObserveEncounter(PartySnapshot const& snapshot,
                                                                      std::uint32_t nowMs,
                                                                      std::uint32_t settleMs)
{
    EncounterTransition transition;
    if (!snapshot.groupId || !snapshot.epoch)
        return transition;

    // A wipe is a party-wide state, not the death of one Bot. Require at least
    // one online roster member and no online living members; offline members
    // do not keep an in-world group alive, while an empty snapshot is unknown.
    std::uint32_t onlineMembers = 0;
    std::uint32_t livingMembers = 0;
    for (PartyMemberSnapshot const& member : snapshot.members)
    {
        if (!member.guid || !member.online)
            continue;
        ++onlineMembers;
        if (member.alive)
            ++livingMembers;
    }

    // An active coordinator is owned by one (group, map, instance) shard.
    // A stale snapshot from another shard must never refresh this encounter's
    // quiet-settle clock or close it from a different Map update thread.
    if (m_encounterActive &&
        (snapshot.groupId != m_encounterGroupId ||
         snapshot.mapId != m_encounterMapId ||
         snapshot.instanceId != m_encounterInstanceId))
        return transition;

    if (m_encounterActive && onlineMembers && !livingMembers)
    {
        // Wipe is an immediate encounter terminal. Repeated dead snapshots are
        // naturally idempotent because CloseEncounter clears the active ID.
        EncounterTransition wiped = CloseEncounter(nowMs, "party_wipe");
        m_reservations.clear();
        m_threatReservations.clear();
        return wiped;
    }

    bool combatObserved = false;
    for (PartyMemberSnapshot const& member : snapshot.members)
    {
        if (member.online && member.alive && member.inCombat)
        {
            combatObserved = true;
            break;
        }
    }
    if (!combatObserved)
    {
        for (PartyCompanionSnapshot const& companion : snapshot.companions)
        {
            if (companion.online && companion.alive && companion.inCombat)
            {
                combatObserved = true;
                break;
            }
        }
    }

    if (combatObserved)
    {
        if (!m_encounterActive)
        {
            std::uint64_t encounterId = GetNextEncounterId().fetch_add(1, std::memory_order_relaxed);
            if (!encounterId)
                encounterId = GetNextEncounterId().fetch_add(1, std::memory_order_relaxed);

            m_encounterActive = true;
            m_encounterId = encounterId;
            m_encounterSequence = 1;
            m_encounterGroupId = snapshot.groupId;
            m_encounterMapId = snapshot.mapId;
            m_encounterInstanceId = snapshot.instanceId;
            m_encounterStartedAtMs = nowMs;
            m_traceBudgetEncounterId = encounterId;
            m_traceBudgetGroupId = snapshot.groupId;
            m_traceBudgetMapId = snapshot.mapId;
            m_traceBudgetInstanceId = snapshot.instanceId;
            m_traceActionTerminalEvents = 0;
            m_traceActionTerminalSequences = 0;
            m_traceDetailEvents = 0;
            m_traceImportantEvents = 0;
            m_traceLimitMarkerEmitted = false;
            m_traceTerminalEmitted = false;
            m_lastCombatAtMs = nowMs;
            m_lastEncounterHeartbeatAtMs = 0;
            m_hasEncounterHeartbeat = false;
            m_trackedNonBotPartyMembers.clear();
            m_mandokirWatchConstraints.clear();
            m_observedDamageEvents.clear();
            m_observedDamageIncompleteAtMs = 0;
            m_hasObservedDamageIncomplete = false;

            transition.kind = EncounterTransitionKind::Started;
            transition.encounterId = m_encounterId;
            transition.sequence = m_encounterSequence;
            transition.groupId = snapshot.groupId;
            transition.mapId = snapshot.mapId;
            transition.instanceId = snapshot.instanceId;
            transition.reason = "combat_detected";
            return transition;
        }

        m_lastCombatAtMs = nowMs;
        return transition;
    }

    // The caller supplies a bounded settle interval. Zero or half-range values
    // are not meaningful monotonic deadlines, so do not end an encounter on them.
    if (m_encounterActive && settleMs > 0 && settleMs < 0x80000000u &&
        HasElapsed(nowMs, m_lastCombatAtMs, settleMs))
        return CloseEncounter(nowMs, "combat_settled");

    return transition;
}

EncounterTransition PartyCoordinator::CloseEncounter(std::uint32_t nowMs, char const* reason)
{
    EncounterTransition transition;
    if (!m_encounterActive || !m_encounterId)
        return transition;

    transition.kind = EncounterTransitionKind::Ended;
    transition.encounterId = m_encounterId;
    transition.sequence = NextEncounterSequence();
    transition.groupId = m_encounterGroupId;
    transition.mapId = m_encounterMapId;
    transition.instanceId = m_encounterInstanceId;
    transition.elapsedMs = nowMs - m_encounterStartedAtMs;
    transition.reason = reason ? reason : "explicit_end";

    // Heal reservations are encounter-scoped. A pending cast may never deliver
    // a terminal after teardown, so do not retain its forecast against the next
    // encounter. Other reservation types keep their existing lifecycle.
    m_reservations.erase(std::remove_if(m_reservations.begin(), m_reservations.end(),
        [](Reservation const& reservation)
        {
            return reservation.type == ReservationType::Heal;
        }), m_reservations.end());

    // In-flight threat reservations and hostile ownership are encounter-scoped.
    m_threatReservations.clear();
    std::vector<std::pair<Guid, Guid>> ownershipRows;
    ownershipRows.reserve(m_hostileOwnershipLeases.size());
    for (HostileOwnershipLease const& lease : m_hostileOwnershipLeases)
        ownershipRows.push_back(std::make_pair(
            lease.hostileGuid, lease.ownerGuid));
    m_hostileOwnershipLeases.clear();
    for (std::pair<Guid, Guid> const& row : ownershipRows)
        m_reservations.erase(std::remove_if(
            m_reservations.begin(), m_reservations.end(),
            [&row](Reservation const& reservation)
            {
                return reservation.type == ReservationType::Target &&
                    reservation.targetGuid == row.first &&
                    reservation.ownerGuid == row.second;
            }), m_reservations.end());
    m_encounterActive = false;
    m_encounterId = 0;
    // Preserve the last sequence for bounded delayed ActionTerminal records.
    // A newly started encounter resets it to its own opening sequence.
    m_encounterGroupId = 0;
    m_encounterMapId = 0;
    m_encounterInstanceId = 0;
    m_encounterStartedAtMs = 0;
    m_lastCombatAtMs = 0;
    m_lastEncounterHeartbeatAtMs = 0;
    m_hasEncounterHeartbeat = false;
    m_trackedNonBotPartyMembers.clear();
    m_mandokirWatchConstraints.clear();
    m_observedDamageEvents.clear();
    m_observedDamageIncompleteAtMs = 0;
    m_hasObservedDamageIncomplete = false;
    return transition;
}

bool PartyCoordinator::RefreshHardActionConstraints(
    PartySnapshot const& snapshot, std::uint32_t nowMs)
{
    if (!m_hasSnapshot || !snapshot.groupIdentity.IsValid() ||
        snapshot.groupId != m_snapshot.groupId ||
        snapshot.mapId != m_snapshot.mapId ||
        snapshot.instanceId != m_snapshot.instanceId ||
        snapshot.epoch != m_snapshot.epoch ||
        snapshot.capturedAtMs != m_snapshot.capturedAtMs ||
        snapshot.groupIdentity.coreGroupId != m_snapshot.groupIdentity.coreGroupId ||
        snapshot.groupIdentity.generation != m_snapshot.groupIdentity.generation)
        return false;

    HardActionConstraintSet nextSet;
    if (!m_encounterActive ||
        snapshot.groupId != m_encounterGroupId ||
        snapshot.mapId != m_encounterMapId ||
        snapshot.instanceId != m_encounterInstanceId)
    {
        m_mandokirWatchConstraints.clear();
        m_snapshot.hardActionConstraints = std::move(nextSet);
        return true;
    }

    static std::uint32_t const MaxGroupObservationAgeMs = 5000u;
    static std::uint32_t const MissingAuraLifetimeMs = 1000u;
    static std::uint32_t const WatchSpellId = 24314u;
    static std::uint32_t const FearSpellId = 19134u;
    static std::uint32_t const MandokirEntry = 11382u;

    bool mandokirObservedAlive = false;
    for (HostileSnapshot const& hostile : snapshot.hostiles)
        if (hostile.guid && hostile.entry == MandokirEntry && hostile.alive)
        {
            mandokirObservedAlive = true;
            break;
        }

    bool sourceComplete = snapshot.hasGroupRaidObservation &&
        snapshot.groupRaidObservation.group.coreGroupId ==
            snapshot.groupIdentity.coreGroupId &&
        snapshot.groupRaidObservation.group.generation ==
            snapshot.groupIdentity.generation &&
        snapshot.groupRaidObservation.membership.IsValid() &&
        snapshot.groupRaidObservation.epoch.IsValid();

    GroupRaid::GroupRaidObservationPartition const* localPartition = nullptr;
    std::size_t localPartitionMatches = 0;
    if (sourceComplete)
        for (GroupRaid::GroupRaidObservationPartition const& partition :
             snapshot.groupRaidObservation.partitions)
            if (partition.partition.mapId == snapshot.mapId &&
                partition.partition.instanceId == snapshot.instanceId)
            {
                localPartition = &partition;
                ++localPartitionMatches;
            }

    std::uint32_t sourceAgeMs = 0;
    bool const localPartitionFresh =
        localPartitionMatches == 1 && localPartition &&
        localPartition->partition.IsValid() && localPartition->epoch.IsValid() &&
        localPartition->fresh && localPartition->usable &&
        localPartition->completeness == GroupRaid::ObservationCompleteness::Complete &&
        GroupRaid::ObservationSampleIsNotOlder(nowMs, localPartition->sampledAtMs) &&
        (sourceAgeMs = static_cast<std::uint32_t>(
            nowMs - localPartition->sampledAtMs)) <= MaxGroupObservationAgeMs;
    sourceComplete = sourceComplete && localPartitionFresh;

    std::size_t localObservationCount = 0;
    bool positiveWatchObserved = false;
    std::vector<Guid> localActors;
    auto eraseWatchState = [&](Guid actorGuid)
    {
        m_mandokirWatchConstraints.erase(
            std::remove_if(m_mandokirWatchConstraints.begin(),
                m_mandokirWatchConstraints.end(),
                [&](MandokirWatchConstraintState const& state)
                {
                    return state.actorGuid == actorGuid &&
                        state.encounterId == m_encounterId;
                }),
            m_mandokirWatchConstraints.end());
    };

    if (snapshot.hasGroupRaidObservation)
        for (GroupRaid::GroupRaidObservationMember const& member :
             snapshot.groupRaidObservation.members)
        {
            if (!member.hasMapObservation ||
                member.partition.mapId != snapshot.mapId ||
                member.partition.instanceId != snapshot.instanceId)
                continue;

            ++localObservationCount;
            Guid const actorGuid = member.rosterMember.guid;
            localActors.push_back(actorGuid);
            GroupRaid::MapMemberObservation const& values =
                member.mapObservation;
            if (!actorGuid || values.memberGuid != actorGuid ||
                member.completeness != GroupRaid::ObservationCompleteness::Complete ||
                !values.IsValid())
            {
                sourceComplete = false;
                continue;
            }

            bool const auraFieldPresent =
                (values.validFields & GroupRaid::MemberFieldAuras) != 0;
            bool const auraComplete = values.HasCompleteAuraList();
            if (!auraComplete)
                sourceComplete = false;
            if (!auraFieldPresent)
                continue;

            GroupRaid::MapMemberAuraObservation const* watchAura = nullptr;
            std::size_t watchAuraCount = 0;
            for (GroupRaid::MapMemberAuraObservation const& aura : values.auras)
                if (aura.spellId == WatchSpellId)
                {
                    watchAura = &aura;
                    ++watchAuraCount;
                }

            if (!watchAuraCount)
            {
                if (auraComplete)
                    eraseWatchState(actorGuid);
                continue;
            }

            positiveWatchObserved = true;
            if (watchAuraCount != 1 || !watchAura->casterGuid)
                sourceComplete = false;

            auto stateIt = std::find_if(
                m_mandokirWatchConstraints.begin(),
                m_mandokirWatchConstraints.end(),
                [&](MandokirWatchConstraintState const& state)
                {
                    return state.actorGuid == actorGuid &&
                        state.encounterId == m_encounterId;
                });
            if (stateIt == m_mandokirWatchConstraints.end())
            {
                if (m_mandokirWatchConstraints.size() >=
                    MaxMandokirWatchActors)
                {
                    sourceComplete = false;
                    continue;
                }
                MandokirWatchConstraintState state;
                state.actorGuid = actorGuid;
                state.encounterId = m_encounterId;
                m_mandokirWatchConstraints.push_back(state);
                stateIt = m_mandokirWatchConstraints.end() - 1;
            }

            MandokirWatchConstraintState& state = *stateIt;
            Guid const bossGuid = watchAuraCount == 1
                ? watchAura->casterGuid : 0;
            if (state.bossGuid && bossGuid && state.bossGuid != bossGuid)
                state.hasAnchor = false;
            state.bossGuid = bossGuid;

            if (watchAura->remainingTimeKnown && watchAura->remainingMs)
                state.lifetimeMs = std::min<std::uint32_t>(
                    watchAura->remainingMs,
                    MaxHardActionConstraintLifetimeMs);
            else
            {
                state.lifetimeMs = MissingAuraLifetimeMs;
                sourceComplete = false;
            }
            state.observedAtMs = nowMs;

            bool fearForWatchedBoss = false;
            bool anyFearAura = false;
            for (GroupRaid::MapMemberAuraObservation const& aura : values.auras)
                if (aura.spellId == FearSpellId)
                {
                    anyFearAura = true;
                    if (bossGuid && aura.casterGuid == bossGuid)
                        fearForWatchedBoss = true;
                }
            if (anyFearAura && !fearForWatchedBoss && !auraComplete)
                sourceComplete = false;

            bool const positionKnown =
                (values.validFields & GroupRaid::MemberFieldPosition) != 0 &&
                std::isfinite(values.x) && std::isfinite(values.y);
            if (fearForWatchedBoss)
            {
                if (positionKnown)
                {
                    // Mandokir's script re-anchors during the matching Fear Aura.
                    state.anchorX = values.x;
                    state.anchorY = values.y;
                    state.hasAnchor = true;
                    state.radiusYards = 8.0f;
                }
                else
                    sourceComplete = false;
            }
            else
            {
                state.radiusYards = 2.0f;
                if (!state.hasAnchor && positionKnown)
                {
                    // If observation starts after Aura application, the first
                    // positive Watch sample is the safest available anchor.
                    state.anchorX = values.x;
                    state.anchorY = values.y;
                    state.hasAnchor = true;
                }
            }
        }

    if (!localPartitionFresh ||
        (localPartition && localObservationCount != localPartition->memberCount))
        sourceComplete = false;

    if (localPartitionFresh)
        m_mandokirWatchConstraints.erase(
            std::remove_if(m_mandokirWatchConstraints.begin(),
                m_mandokirWatchConstraints.end(),
                [&](MandokirWatchConstraintState const& state)
                {
                    return state.encounterId == m_encounterId &&
                        std::find(localActors.begin(), localActors.end(),
                                  state.actorGuid) == localActors.end();
                }),
            m_mandokirWatchConstraints.end());

    m_mandokirWatchConstraints.erase(
        std::remove_if(m_mandokirWatchConstraints.begin(),
            m_mandokirWatchConstraints.end(),
            [&](MandokirWatchConstraintState const& state)
            {
                return static_cast<std::uint32_t>(
                    nowMs - state.observedAtMs) >= state.lifetimeMs;
            }),
        m_mandokirWatchConstraints.end());

    bool const hasRetainedWatch = !m_mandokirWatchConstraints.empty();
    bool const watchRelevant = mandokirObservedAlive ||
        positiveWatchObserved || hasRetainedWatch;
    if (!watchRelevant)
    {
        m_mandokirWatchConstraints.clear();
        m_snapshot.hardActionConstraints = HardActionConstraintSet();
        return true;
    }

    nextSet.snapshotEpoch = snapshot.epoch;
    nextSet.coverage = sourceComplete
        ? HardActionConstraintCoverage::Complete
        : HardActionConstraintCoverage::Partial;

    for (MandokirWatchConstraintState const& state :
         m_mandokirWatchConstraints)
    {
        if (!state.actorGuid || state.encounterId != m_encounterId ||
            !state.lifetimeMs ||
            state.lifetimeMs > MaxHardActionConstraintLifetimeMs)
        {
            nextSet.coverage = HardActionConstraintCoverage::Partial;
            continue;
        }

        HardActionConstraint noAttackOrCast;
        noAttackOrCast.actorGuid = state.actorGuid;
        noAttackOrCast.referenceGuid = state.bossGuid;
        noAttackOrCast.encounterId = state.encounterId;
        noAttackOrCast.observedAtMs = state.observedAtMs;
        noAttackOrCast.lifetimeMs = state.lifetimeMs;
        noAttackOrCast.kind = HardActionConstraintKind::NoAttackOrCast;
        nextSet.constraints.push_back(noAttackOrCast);

        if (state.bossGuid)
        {
            HardActionConstraint noThreat;
            noThreat.actorGuid = state.actorGuid;
            noThreat.referenceGuid = state.bossGuid;
            noThreat.encounterId = state.encounterId;
            noThreat.observedAtMs = state.observedAtMs;
            noThreat.lifetimeMs = state.lifetimeMs;
            noThreat.kind = HardActionConstraintKind::NoThreatIncreaseAgainst;
            nextSet.constraints.push_back(noThreat);
        }

        HardActionConstraint movement;
        movement.actorGuid = state.actorGuid;
        movement.encounterId = state.encounterId;
        movement.observedAtMs = state.observedAtMs;
        movement.lifetimeMs = state.lifetimeMs;
        if (state.hasAnchor)
        {
            movement.kind = HardActionConstraintKind::StayWithinRadius2D;
            movement.anchorX = state.anchorX;
            movement.anchorY = state.anchorY;
            movement.radiusYards = state.radiusYards;
        }
        else
            movement.kind = HardActionConstraintKind::NoMovement;
        nextSet.constraints.push_back(movement);
    }

    if (nextSet.constraints.size() > MaxHardActionConstraints)
        nextSet.coverage = HardActionConstraintCoverage::Partial;
    m_snapshot.hardActionConstraints = std::move(nextSet);
    return true;
}

std::vector<PartyMemberStateChange>
PartyCoordinator::ObserveNonBotPartyMemberStateChanges(PartySnapshot const& snapshot)
{
    std::vector<PartyMemberStateChange> changes;
    if (!m_encounterActive)
    {
        m_trackedNonBotPartyMembers.clear();
        return changes;
    }

    // A coordinator belongs to one (group, map, instance) shard. A stale or
    // cross-shard snapshot must neither emit events nor replace that shard's
    // last known member baselines.
    if (snapshot.groupId != m_encounterGroupId ||
        snapshot.mapId != m_encounterMapId ||
        snapshot.instanceId != m_encounterInstanceId)
        return changes;

    std::vector<TrackedNonBotPartyMemberState> current;
    current.reserve(snapshot.members.size());
    for (PartyMemberSnapshot const& member : snapshot.members)
    {
        if (!member.guid || !member.online || member.isPlayerBot)
            continue;

        auto previous = std::find_if(
            m_trackedNonBotPartyMembers.begin(), m_trackedNonBotPartyMembers.end(),
            [&member](TrackedNonBotPartyMemberState const& state)
            {
                return state.memberGuid == member.guid;
            });
        if (previous != m_trackedNonBotPartyMembers.end() &&
            (previous->health != member.health ||
             previous->maxHealth != member.maxHealth ||
             previous->alive != member.alive))
        {
            PartyMemberStateChange change;
            change.memberGuid = member.guid;
            change.healthBefore = previous->health;
            change.healthAfter = member.health;
            change.maxHealthBefore = previous->maxHealth;
            change.maxHealthAfter = member.maxHealth;
            change.wasAlive = previous->alive;
            change.isAlive = member.alive;
            changes.push_back(change);
        }

        TrackedNonBotPartyMemberState state;
        state.memberGuid = member.guid;
        state.health = member.health;
        state.maxHealth = member.maxHealth;
        state.alive = member.alive;
        current.push_back(state);
    }
    // Leaving this map drops the baseline; rejoining starts a fresh observation.
    m_trackedNonBotPartyMembers.swap(current);
    return changes;
}

bool PartyCoordinator::TryBeginEncounterHeartbeat(std::uint32_t nowMs,
                                                    std::uint32_t intervalMs,
                                                    EncounterHeartbeat& heartbeat)
{
    if (!m_encounterActive || !m_encounterId || !intervalMs ||
        intervalMs >= 0x80000000u)
        return false;

    if (m_hasEncounterHeartbeat &&
        !HasElapsed(nowMs, m_lastEncounterHeartbeatAtMs, intervalMs))
        return false;

    m_lastEncounterHeartbeatAtMs = nowMs;
    m_hasEncounterHeartbeat = true;

    heartbeat.encounterId = m_encounterId;
    heartbeat.sequence = NextEncounterSequence();
    heartbeat.groupId = m_encounterGroupId;
    heartbeat.mapId = m_encounterMapId;
    heartbeat.instanceId = m_encounterInstanceId;
    heartbeat.elapsedMs = nowMs - m_encounterStartedAtMs;
    return heartbeat.sequence != 0;
}

std::uint32_t PartyCoordinator::NextEncounterSequence()
{
    if (!m_encounterActive)
        return 0;
    ++m_encounterSequence;
    if (!m_encounterSequence)
        ++m_encounterSequence;
    return m_encounterSequence;
}

std::uint32_t PartyCoordinator::NextEncounterActionTerminalSequence(
    std::uint64_t encounterId, std::uint32_t groupId,
    std::uint32_t mapId, std::uint32_t instanceId)
{
    // Only a previously admitted Core terminal can consume a sequence, and
    // only while its exact last encounter identity is still retained.
    if (!HasEncounterTraceIdentity(encounterId, groupId, mapId, instanceId) ||
        m_traceActionTerminalSequences >= m_traceActionTerminalEvents)
        return 0;

    ++m_encounterSequence;
    if (!m_encounterSequence)
        ++m_encounterSequence;
    ++m_traceActionTerminalSequences;
    return m_encounterSequence;
}

void PartyCoordinator::ConfigureEncounterTraceBudget(std::uint32_t detailLimit,
                                                       std::uint32_t importantLimit)
{
    // Keep the first overflow observable while enforcing absolute per-encounter
    // ceilings, even if an operator enters an accidentally huge value.
    m_traceDetailLimit = std::max<std::uint32_t>(1,
        std::min(detailLimit, HardMaxDetailTraceEvents));
    m_traceImportantLimit = std::max<std::uint32_t>(1,
        std::min(importantLimit, HardMaxImportantTraceEvents));
}

EncounterTraceAdmission PartyCoordinator::TryAdmitEncounterTraceEvent(
    std::uint64_t encounterId, EncounterTraceEventClass eventClass)
{
    // Keep the budget tied to the last encounter ID after CloseEncounter so
    // its terminal boundary can still be emitted through the reserved path.
    if (!encounterId || encounterId != m_traceBudgetEncounterId)
        return EncounterTraceAdmission::Suppressed;

    if (eventClass == EncounterTraceEventClass::Terminal)
    {
        if (m_traceTerminalEmitted)
            return EncounterTraceAdmission::Suppressed;
        m_traceTerminalEmitted = true;
        return EncounterTraceAdmission::Accepted;
    }

    if (eventClass == EncounterTraceEventClass::ActionTerminal)
    {
        // A Core Spell may finish after combat settles. These per-action rows
        // have a separate bounded budget from the one-shot encounter Terminal.
        if (m_traceActionTerminalEvents >= m_traceImportantLimit)
            return EncounterTraceAdmission::Suppressed;
        ++m_traceActionTerminalEvents;
        return EncounterTraceAdmission::Accepted;
    }

    if (!m_encounterActive || m_encounterId != encounterId)
        return EncounterTraceAdmission::Suppressed;

    std::uint32_t& used = eventClass == EncounterTraceEventClass::Important
        ? m_traceImportantEvents : m_traceDetailEvents;
    std::uint32_t const limit = eventClass == EncounterTraceEventClass::Important
        ? m_traceImportantLimit : m_traceDetailLimit;
    if (used < limit)
    {
        ++used;
        return EncounterTraceAdmission::Accepted;
    }

    if (!m_traceLimitMarkerEmitted)
    {
        m_traceLimitMarkerEmitted = true;
        return EncounterTraceAdmission::EmitLimitMarker;
    }
    return EncounterTraceAdmission::Suppressed;
}

std::uint32_t PartyCoordinator::NextSnapshotEpoch() {
    ++m_nextSnapshotEpoch;
    if (m_nextSnapshotEpoch == 0)
        ++m_nextSnapshotEpoch;
    return m_nextSnapshotEpoch;
}

void PartyCoordinator::SetSnapshot(PartySnapshot snapshot) {
    m_snapshot = std::move(snapshot);
    m_hasSnapshot = true;
}

PartySnapshot const* PartyCoordinator::GetSnapshotIfFresh(std::uint32_t nowMs,
                                                            std::uint32_t maxAgeMs) const {
    if (!m_hasSnapshot)
        return nullptr;

    // Unsigned subtraction is intentional: it remains correct across uint32 millisecond wraparound.
    if (static_cast<std::uint32_t>(nowMs - m_snapshot.capturedAtMs) > maxAgeMs)
        return nullptr;

    return &m_snapshot;
}

std::shared_ptr<PartyCoordinator> PartyCoordinatorRegistry::GetOrCreate(std::uint32_t groupId,
                                                                         std::uint32_t mapId,
                                                                         std::uint32_t instanceId) {
    // Group ID zero is used by battleground groups; they stay on the Legacy path.
    if (groupId == 0)
        return std::shared_ptr<PartyCoordinator>();

    std::lock_guard<std::mutex> lock(GetRegistryMutex());
    Registry& registry = GetRegistry();

    // Keep stale weak keys bounded during long-running realms with transient groups.
    if (registry.size() > 64)
        PruneExpiredEntries(registry);

    RegistryKey const key(groupId, mapId, instanceId);
    auto itr = registry.find(key);
    if (itr != registry.end()) {
        std::shared_ptr<PartyCoordinator> existing = itr->second.lock();
        if (existing)
            return existing;
    }

    std::shared_ptr<PartyCoordinator> coordinator = std::make_shared<PartyCoordinator>();
    if (!coordinator->GetIncarnationId())
        return std::shared_ptr<PartyCoordinator>();
    registry[key] = coordinator;
    return coordinator;
}


std::shared_ptr<PartyCoordinator> PartyCoordinatorRegistry::GetExisting(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId)
{
    if (!groupId)
        return std::shared_ptr<PartyCoordinator>();
    std::lock_guard<std::mutex> lock(GetRegistryMutex());
    Registry& registry = GetRegistry();
    auto itr = registry.find(RegistryKey(groupId, mapId, instanceId));
    return itr == registry.end() ? std::shared_ptr<PartyCoordinator>() :
        itr->second.lock();
}

void PartyCoordinatorRegistry::PruneExpired() {
    std::lock_guard<std::mutex> lock(GetRegistryMutex());
    PruneExpiredEntries(GetRegistry());
}
}
