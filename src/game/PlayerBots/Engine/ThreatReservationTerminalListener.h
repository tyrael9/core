#ifndef MANGOS_PARTYBOT_THREAT_RESERVATION_TERMINAL_LISTENER_H
#define MANGOS_PARTYBOT_THREAT_RESERVATION_TERMINAL_LISTENER_H

#include "CoreSpellTerminalListener.h"
#include "PartyCoordinatorTerminalDispatch.h"
#include <memory>

namespace PartyBotEngine
{
class PartyCoordinator;

// Production listeners retain only exact shard identity. The legacy weak
// Coordinator overload remains for standalone Core-backed simulator fixtures.
class ThreatReservationTerminalListener final : public CoreSpellTerminalListener
{
public:
    explicit ThreatReservationTerminalListener(Guid ownerGuid)
        : m_ownerGuid(ownerGuid)
    {
    }

    ThreatReservationTerminalListener(
        Guid ownerGuid, std::shared_ptr<PartyCoordinator> const& coordinator)
        : m_ownerGuid(ownerGuid), m_legacyCoordinator(coordinator)
    {
    }

    void SetShard(std::uint32_t groupId, std::uint32_t mapId,
                  std::uint32_t instanceId)
    {
        m_groupId = groupId;
        m_mapId = mapId;
        m_instanceId = instanceId;
        m_legacyCoordinator.reset();
    }

    void SetCoordinator(std::shared_ptr<PartyCoordinator> const& coordinator)
    {
        m_groupId = m_mapId = m_instanceId = 0;
        m_legacyCoordinator = coordinator;
    }

    void OnCoreSpellTerminal(CoreSpellTerminalEvent const& event) override;
private:
    Guid m_ownerGuid = 0;
    std::uint32_t m_groupId = 0;
    std::uint32_t m_mapId = 0;
    std::uint32_t m_instanceId = 0;
    std::weak_ptr<PartyCoordinator> m_legacyCoordinator;
};
} // namespace PartyBotEngine

#endif
