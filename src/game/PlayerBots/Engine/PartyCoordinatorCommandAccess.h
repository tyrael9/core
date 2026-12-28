#ifndef MANGOS_PARTYBOT_PARTY_COORDINATOR_COMMAND_ACCESS_H
#define MANGOS_PARTYBOT_PARTY_COORDINATOR_COMMAND_ACCESS_H

#include "PartyCoordinator.h"
#include <cstdint>
#include <memory>

namespace PartyBotEngine
{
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

    bool TryAssignHostile(Guid hostileGuid, Guid ownerGuid,
        HostileAssignmentKind kind, PartySnapshot const& snapshot,
        std::uint32_t expiresAtMs, std::uint32_t nowMs) const;
    bool GetHostileAssignment(Guid hostileGuid, std::uint32_t nowMs,
        HostileOwnershipLease& lease) const;
    ActionId NextActionId() const;
    bool TryReserveThreatImpact(
        ThreatReservation const& reservation, std::uint32_t nowMs) const;
    void ReleaseThreatAction(ThreatActionId actionId) const;
    void ReleaseThreatAction(ThreatActionId actionId, Guid ownerGuid) const;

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
