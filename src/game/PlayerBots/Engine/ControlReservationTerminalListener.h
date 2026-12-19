#ifndef MANGOS_PARTYBOT_CONTROL_RESERVATION_TERMINAL_LISTENER_H
#define MANGOS_PARTYBOT_CONTROL_RESERVATION_TERMINAL_LISTENER_H

#include "CoreSpellTerminalListener.h"
#include "PartyCoordinator.h"
#include <memory>

namespace PartyBotEngine
{
// Control reservations are exclusive per target/type and action-scoped.
// A Core Spell terminal releases only the exact action/spell row; delayed
// terminals from a superseded action cannot release its successor's claim.
class ControlReservationTerminalListener final : public CoreSpellTerminalListener
{
public:
    ControlReservationTerminalListener(
        Guid ownerGuid, std::shared_ptr<PartyCoordinator> const& coordinator)
        : m_ownerGuid(ownerGuid), m_coordinator(coordinator)
    {
    }

    void SetCoordinator(std::shared_ptr<PartyCoordinator> const& coordinator)
    {
        m_coordinator = coordinator;
    }

    void OnCoreSpellTerminal(CoreSpellTerminalEvent const& event) override
    {
        if (!m_ownerGuid || !event.actionId || !event.targetGuid || !event.spellId)
            return;

        std::shared_ptr<PartyCoordinator> coordinator = m_coordinator.lock();
        if (!coordinator || (event.encounterId &&
            coordinator->GetEncounterId() != event.encounterId))
            return;

        coordinator->ReleaseReservation(ReservationType::CrowdControl,
            event.targetGuid, m_ownerGuid, event.actionId, event.spellId);
        coordinator->ReleaseReservation(ReservationType::Interrupt,
            event.targetGuid, m_ownerGuid, event.actionId, event.spellId);
        coordinator->ReleaseReservation(ReservationType::Dispel,
            event.targetGuid, m_ownerGuid, event.actionId, event.spellId);
    }

private:
    Guid m_ownerGuid = 0;
    std::weak_ptr<PartyCoordinator> m_coordinator;
};
} // namespace PartyBotEngine

#endif
