#ifndef MANGOS_PARTYBOT_MAP_OBSERVER_H
#define MANGOS_PARTYBOT_MAP_OBSERVER_H

// PartyBot's subscription to the generic Map/actor observer hub.
// Value stores and Map observation capture have their own narrow Host headers.
bool RegisterPartyBotMapObserver();
void UnregisterPartyBotMapObserver();

#endif
