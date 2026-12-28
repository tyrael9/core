#ifndef MANGOS_PARTYBOT_HEAL_RESERVATION_TERMINAL_LISTENER_H
#define MANGOS_PARTYBOT_HEAL_RESERVATION_TERMINAL_LISTENER_H

#include "CoreSpellTerminalListener.h"
#include "PartyCoordinatorTerminalDispatch.h"
#include "PartyCoordinator.h"
#include <memory>

namespace PartyBotEngine
{
class HealReservationTerminalListener final : public CoreSpellTerminalListener
{
public:
    explicit HealReservationTerminalListener(Guid ownerGuid)
        : m_ownerGuid(ownerGuid)
    {
    }

    HealReservationTerminalListener(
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

    void OnCoreSpellTerminal(CoreSpellTerminalEvent const& event) override
    {
        if (!m_ownerGuid || !event.actionId || !event.targetGuid || !event.spellId)
            return;

        if (m_groupId)
        {
            ReleasePartyCoordinatorHealReservationOnTerminal(
                m_groupId, m_mapId, m_instanceId, event.targetGuid,
                m_ownerGuid, event.actionId, event.spellId, event.encounterId);
            return;
        }

        std::shared_ptr<PartyCoordinator> coordinator = m_legacyCoordinator.lock();
        if (!coordinator || (event.encounterId &&
            coordinator->GetEncounterId() != event.encounterId))
            return;
        coordinator->ReleaseReservation(ReservationType::Heal, event.targetGuid,
            m_ownerGuid, event.actionId, event.spellId);
    }

private:
    Guid m_ownerGuid = 0;
    std::uint32_t m_groupId = 0;
    std::uint32_t m_mapId = 0;
    std::uint32_t m_instanceId = 0;
    std::weak_ptr<PartyCoordinator> m_legacyCoordinator;
};
} // namespace PartyBotEngine

#endif
