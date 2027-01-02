#ifndef MANGOS_PARTYBOT_COORDINATOR_RESERVATION_TYPES_H
#define MANGOS_PARTYBOT_COORDINATOR_RESERVATION_TYPES_H

#include "DecisionTypes.h"

namespace PartyBotEngine
{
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
}
#endif
