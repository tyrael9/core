#include "Common.h"
#include "PartyBotSpellActionObserver.h"
#include "PartyBotSpellActionCorrelationStore.h"
#include "Maps/MapRuntimeObserver.h"
#include "Maps/Map.h"
#include "Objects/Player.h"
#include "ObjectAccessor.h"
#include "PartyBotAI.h"

namespace
{
class PartyBotSpellActionObserver final : public MapRuntimeObserver
{
public:
    void OnPlayerSpellPreparing(
        PlayerSpellPreparingObservation const& observation) override
    {
        if (!observation.spellRuntimeId || !observation.actorGuid ||
            !observation.spellId || !observation.mapLifetimeGeneration)
            return;

        Player* const player = sObjectAccessor.FindPlayer(
            ObjectGuid(observation.actorGuid));
        Map* const map = player ? player->GetMap() : nullptr;
        if (!map || map->GetId() != observation.mapId ||
            map->GetInstanceId() != observation.instanceId ||
            map->GetLifetimeGeneration() != observation.mapLifetimeGeneration)
            return;

        PartyBotAI* const partyBotAI = dynamic_cast<PartyBotAI*>(player->AI());
        if (!partyBotAI)
            return;

        std::uint64_t encounterId = 0;
        std::uint64_t traceTargetGuid = 0;
        bool engineAction = false;
        std::uint64_t const actionId = partyBotAI->OnSpellCastPreparing(
            observation.spellId, observation.targetGuid,
            encounterId, traceTargetGuid, engineAction);
        if (actionId || encounterId || traceTargetGuid || engineAction)
        {
            PartyBotEngine::SpellActionCorrelation correlation;
            correlation.actorGuid = observation.actorGuid;
            correlation.actionId = actionId;
            correlation.encounterId = encounterId;
            correlation.targetGuid = traceTargetGuid;
            correlation.spellId = observation.spellId;
            correlation.mapId = observation.mapId;
            correlation.instanceId = observation.instanceId;
            correlation.mapLifetimeGeneration = observation.mapLifetimeGeneration;
            correlation.engineAction = engineAction;
            PartyBotEngine::RecordPartyBotSpellActionCorrelation(
                observation.spellRuntimeId, correlation);
        }
    }

    void OnPlayerSpellFinished(
        PlayerSpellTerminalObservation const& observation) override
    {
        if (!observation.spellRuntimeId || !observation.actorGuid ||
            !observation.spellId)
            return;

        PartyBotEngine::SpellActionCorrelation correlation;
        if (!PartyBotHost::TakePartyBotSpellActionCorrelationValue(
                observation.spellRuntimeId, correlation))
            return;

        // The correlation's Map identity describes where the action started.
        // A live Root SpellEvent may outlast a non-destructive detach/rebind
        // (and even the origin Map). Resolve the same actor by GUID on the
        // current world state; its AI/Group authority rejects stale bindings.
        if (correlation.actorGuid != observation.actorGuid ||
            correlation.spellId != observation.spellId)
            return;

        bool hasTargetMissCondition = false;
        std::uint8_t targetMissCondition = 0;
        for (PlayerSpellTargetResultObservation const& targetResult :
             observation.targetResults)
        {
            if (targetResult.targetGuid != correlation.targetGuid)
                continue;
            hasTargetMissCondition = true;
            targetMissCondition = targetResult.missCondition;
            break;
        }

        Player* const player = sObjectAccessor.FindPlayer(
            ObjectGuid(observation.actorGuid));
        PartyBotAI* const partyBotAI = player
            ? dynamic_cast<PartyBotAI*>(player->AI()) : nullptr;
        if (partyBotAI)
            partyBotAI->OnSpellCastFinished(
                correlation.actionId, correlation.encounterId,
                correlation.spellId, correlation.targetGuid,
                observation.success, observation.interrupted,
                correlation.engineAction, hasTargetMissCondition,
                targetMissCondition);
    }
};

PartyBotSpellActionObserver s_partyBotSpellActionObserver;
}

bool RegisterPartyBotSpellActionObserver()
{
    return RegisterMapRuntimeObserver(&s_partyBotSpellActionObserver);
}

void UnregisterPartyBotSpellActionObserver()
{
    UnregisterMapRuntimeObserver(&s_partyBotSpellActionObserver);
}
