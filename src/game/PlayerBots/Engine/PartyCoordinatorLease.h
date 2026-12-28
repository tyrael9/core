#ifndef MANGOS_PARTYBOT_PARTY_COORDINATOR_LEASE_H
#define MANGOS_PARTYBOT_PARTY_COORDINATOR_LEASE_H

#include <cstddef>
#include <memory>
#include <utility>

namespace PartyBotEngine
{
class PartyCoordinator;

// Strong lifetime pin for a weakly registered exact shard. Host code may
// test/copy/reset the lease, but cannot dereference the concrete Coordinator.
class PartyCoordinatorLease
{
public:
    PartyCoordinatorLease() noexcept = default;

    // Intentionally implicit so simulator fixtures can bind a registry-owned
    // shared object without exposing Coordinator access to production Host.
    PartyCoordinatorLease(std::shared_ptr<PartyCoordinator> coordinator) noexcept
        : m_coordinator(std::move(coordinator))
    {
    }

    bool IsValid() const noexcept { return static_cast<bool>(m_coordinator); }
    explicit operator bool() const noexcept { return IsValid(); }
    void Reset() noexcept { m_coordinator.reset(); }

    friend bool operator==(PartyCoordinatorLease const& left,
                           PartyCoordinatorLease const& right) noexcept
    { return left.m_coordinator == right.m_coordinator; }
    friend bool operator!=(PartyCoordinatorLease const& left,
                           PartyCoordinatorLease const& right) noexcept
    { return !(left == right); }

    friend bool operator==(PartyCoordinatorLease const& lease,
                           std::shared_ptr<PartyCoordinator> const& coordinator) noexcept
    { return lease.m_coordinator == coordinator; }
    friend bool operator==(std::shared_ptr<PartyCoordinator> const& coordinator,
                           PartyCoordinatorLease const& lease) noexcept
    { return lease == coordinator; }
    friend bool operator!=(PartyCoordinatorLease const& lease,
                           std::shared_ptr<PartyCoordinator> const& coordinator) noexcept
    { return !(lease == coordinator); }
    friend bool operator!=(std::shared_ptr<PartyCoordinator> const& coordinator,
                           PartyCoordinatorLease const& lease) noexcept
    { return !(coordinator == lease); }

    friend bool operator==(PartyCoordinatorLease const& lease,
                           std::nullptr_t) noexcept
    { return !lease.m_coordinator; }
    friend bool operator==(std::nullptr_t,
                           PartyCoordinatorLease const& lease) noexcept
    { return !lease.m_coordinator; }
    friend bool operator!=(PartyCoordinatorLease const& lease,
                           std::nullptr_t) noexcept
    { return static_cast<bool>(lease.m_coordinator); }
    friend bool operator!=(std::nullptr_t,
                           PartyCoordinatorLease const& lease) noexcept
    { return static_cast<bool>(lease.m_coordinator); }

private:
    std::shared_ptr<PartyCoordinator> m_coordinator;

    friend class PartyCoordinatorLeaseSimulatorAccess;
};
}

#endif
