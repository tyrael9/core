#ifndef MANGOS_PARTYBOT_MAP_OBSERVER_H
#define MANGOS_PARTYBOT_MAP_OBSERVER_H

// PartyBot's Map/Player lifecycle subscription and aggregate observer owner.
// Snapshot, movement, spell and item-use routes have narrow Host observers.
bool RegisterPartyBotMapObserver();
void UnregisterPartyBotMapObserver();

#endif
