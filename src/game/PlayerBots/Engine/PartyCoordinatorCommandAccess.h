#ifndef MANGOS_PARTYBOT_PARTY_COORDINATOR_COMMAND_ACCESS_H
#define MANGOS_PARTYBOT_PARTY_COORDINATOR_COMMAND_ACCESS_H

#include "DecisionTypes.h"
#include <cstdint>
#include <memory>

namespace PartyBotEngine
{
class PartyCoordinator;
struct Reservation;
struct ThreatReservation;
struct PartySnapshot;
struct HostileOwnershipLease;
enum class HostileAssignmentKind : std::uint8_t;
enum class EncounterTraceEventClass : std::uint8_t;
enum class EncounterTraceAdmission : std::uint8_t;

struct PartyCoordinatorShardIdentity
{
    std::uint64_t incarnationId = 0;
    std::uint32_t groupId = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    bool IsValid() const { return incarnationId != 0 && groupId != 0; }
};

// The pointer constructor is compatibility-only for isolated fixtures that
// intentionally own unregistered private Coordinator objects.
class PartyCoordinatorCommandAccess
{
public:
    PartyCoordinatorCommandAccess(
        PartyCoordinator& legacyFixtureCoordinator,
        PartyCoordinatorShardIdentity shardIdentity);
    explicit PartyCoordinatorCommandAccess(
        PartyCoordinatorShardIdentity shardIdentity);

    bool TryReserve(Reservation const& reservation, std::uint32_t nowMs) const;
    bool HasReservation(ReservationType type, Guid targetGuid,
        Guid exceptOwner, std::uint32_t nowMs) const;
    std::uint32_t GetReservedAmount(ReservationType type, Guid targetGuid,
        Guid exceptOwner, std::uint32_t nowMs) const;
    bool ReleaseReservation(ReservationType type, Guid targetGuid,
        Guid ownerGuid) const;
    bool ReleaseReservation(ReservationType type, Guid targetGuid,
        Guid ownerGuid, ActionId actionId, std::uint32_t spellId) const;

    bool TryAssignHostile(Guid hostileGuid, Guid ownerGuid,
        HostileAssignmentKind kind, PartySnapshot const& snapshot,
        std::uint32_t expiresAtMs, std::uint32_t nowMs) const;
    bool GetHostileAssignment(Guid hostileGuid, std::uint32_t nowMs,
        HostileOwnershipLease& lease) const;
    bool IsHostileAssignmentCurrent(Guid hostileGuid, Guid ownerGuid,
        std::uint64_t leaseId, PartySnapshot const& snapshot,
        std::uint32_t nowMs) const;
    bool RenewHostileAssignment(Guid hostileGuid, Guid ownerGuid,
        std::uint64_t leaseId, PartySnapshot const& snapshot,
        std::uint32_t expiresAtMs, std::uint32_t nowMs) const;
    bool ReconcileHostileAssignments(
        PartySnapshot const& snapshot, std::uint32_t nowMs) const;
    std::uint8_t GetFormationSlot(Guid botGuid) const;

    ActionId NextActionId() const;
    bool TryReserveThreatImpact(
        ThreatReservation const& reservation, std::uint32_t nowMs) const;
    float GetReservedThreatImpact(Guid hostileGuid, Guid threatOwnerGuid,
        ThreatActionId exceptActionId, std::uint32_t nowMs) const;
    void ReleaseThreatAction(ThreatActionId actionId) const;
    void ReleaseThreatAction(ThreatActionId actionId, Guid ownerGuid) const;
    void InvalidateSnapshot() const;
    EncounterTraceAdmission TryAdmitEncounterTraceEvent(
        std::uint64_t encounterId, EncounterTraceEventClass eventClass) const;
    std::uint32_t NextEncounterSequence() const;

    PartyCoordinatorShardIdentity const& GetShardIdentity() const
    { return m_shardIdentity; }

private:
    PartyCoordinator* Resolve(
        std::shared_ptr<PartyCoordinator>& resolvedShard) const;
    PartyCoordinator* m_legacyFixtureCoordinator = nullptr;
    PartyCoordinatorShardIdentity m_shardIdentity;
};
}

#endif
