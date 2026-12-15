#ifndef MANGOS_PARTYBOT_DAMAGE_OBSERVER_H
#define MANGOS_PARTYBOT_DAMAGE_OBSERVER_H
// Register/unregister PartyBot's consumer of generic Core damage observations.
// Register before Map workers start; unregister after they stop.
bool RegisterPartyBotDamageObserver();
void UnregisterPartyBotDamageObserver();
#endif
