#ifndef MANGOS_PARTYBOT_PARTY_COORDINATOR_LEASE_SIMULATOR_ACCESS_H
#define MANGOS_PARTYBOT_PARTY_COORDINATOR_LEASE_SIMULATOR_ACCESS_H

#include "PartyCoordinator.h"
#include "PartyCoordinatorLease.h"
#include <memory>

namespace PartyBotEngine
{
// Deliberately available only to the Core-backed simulator translation unit.
// Production PartyBotAI stores the opaque lease and never receives this escape.
class PartyCoordinatorLeaseSimulatorAccess
{
public:
    static std::shared_ptr<PartyCoordinator> Get(
        PartyCoordinatorLease const& lease)
    {
        return lease.m_coordinator;
    }
};
}

#endif
