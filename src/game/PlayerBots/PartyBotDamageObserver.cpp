#include "Common.h"
#include "PartyBotDamageObserver.h"
#include "AI/PlayerDamageObserver.h"
#include "PartyBotDamageObservationAdapter.h"
#include "Engine/ObservedDamageNotification.h"

namespace
{
class PartyBotDamageObserver final : public PlayerDamageObserver
{
public:
    void OnPlayerDamageObserved(PlayerDamageObservation const& event) override
    {
        PartyBotEngine::ObservedDamageEvent const observed =
            MakePartyBotObservedDamageEvent(event);
        PartyBotEngine::NotifyObservedDamage(observed);
    }
};
PartyBotDamageObserver s_partyBotDamageObserver;
}

bool RegisterPartyBotDamageObserver()
{
    return RegisterPlayerDamageObserver(&s_partyBotDamageObserver);
}
void UnregisterPartyBotDamageObserver()
{
    UnregisterPlayerDamageObserver(&s_partyBotDamageObserver);
}
