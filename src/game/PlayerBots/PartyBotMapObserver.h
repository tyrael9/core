#ifndef MANGOS_PARTYBOT_MAP_OBSERVER_H
#define MANGOS_PARTYBOT_MAP_OBSERVER_H

// PartyBot's Map/Player teardown subscription and aggregate observer owner.
// Snapshot, object lifecycle, movement, spell and item-use routes have narrow
// Host observers with independent subscriptions and rollback.
bool RegisterPartyBotMapObserver();
void UnregisterPartyBotMapObserver();

#endif
