#ifndef MANGOS_PARTYBOT_WORLD_LIFECYCLE_H
#define MANGOS_PARTYBOT_WORLD_LIFECYCLE_H

namespace PartyBotHost
{
// World-thread host hooks dispatched by PlayerBotMgr's WorldLifecycleService.
void OnPartyBotWorldMapUpdateStarting();
void OnPartyBotWorldMapUpdateFinished();
}

#endif
