#ifndef MANGOS_PARTYBOT_OBSERVED_DAMAGE_NOTIFICATION_H
#define MANGOS_PARTYBOT_OBSERVED_DAMAGE_NOTIFICATION_H

#include "ObservedDamageEvent.h"

namespace PartyBotEngine
{

// Engine policy validates the event and routes it to the exact active
// (Group, Map, Instance) encounter shard. Core callbacks pass detached facts only.
bool NotifyObservedDamage(ObservedDamageEvent const& event);

} // namespace PartyBotEngine

#endif
