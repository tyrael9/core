#include "ProductionStrategies.h"
#include "FollowPartyLeaderTrigger.h"
#include "DpsAssistTrigger.h"
#include "SelectHostileTargetAction.h"
#include "AttackTargetAction.h"
#include "TankThreatTrigger.h"
#include "AutoResurrectSelfTrigger.h"
#include "AutoResurrectSelfAction.h"
#include "ResurrectGroupMemberTrigger.h"
#include "ResurrectGroupMemberAction.h"
#include "FollowPartyMemberAction.h"
#include "StopFollowingAction.h"
#include "StopFollowingUnsafeTrigger.h"
#include "StopPointMovementAction.h"
#include "HardConstraintMovementRecoveryTrigger.h"
#include "PartyBotEngine.h"
#include "Action.h"
#include "Strategy.h"
#include "Trigger.h"
#include <memory>
namespace PartyBotEngine
{
bool RegisterInitialNewEngineStrategies(PartyBotEngine& engine)
{
    if (!engine.RegisterAction(std::shared_ptr<Action>(new FollowPartyMemberAction())))
        return false;
    if (!engine.RegisterAction(std::shared_ptr<Action>(new StopFollowingAction())))
        return false;
    if (!engine.RegisterAction(std::shared_ptr<Action>(new StopPointMovementAction())))
        return false;
    if (!engine.RegisterAction(std::shared_ptr<Action>(new AutoResurrectSelfAction())))
        return false;
    if (!engine.RegisterAction(std::shared_ptr<Action>(new ResurrectGroupMemberAction())))
        return false;
    if (!engine.RegisterAction(std::shared_ptr<Action>(new SelectHostileTargetAction())))
        return false;
    if (!engine.RegisterAction(std::shared_ptr<Action>(new AttackTargetAction())))
        return false;
    std::shared_ptr<Strategy> strategy(new Strategy("new_engine_party_movement"));
    strategy->AddTrigger(std::shared_ptr<Trigger>(new FollowPartyLeaderTrigger()));
    strategy->AddTrigger(std::shared_ptr<Trigger>(new StopFollowingUnsafeTrigger()));
    strategy->AddTrigger(std::shared_ptr<Trigger>(
        new HardConstraintMovementRecoveryTrigger()));
    strategy->AddTrigger(std::shared_ptr<Trigger>(new AutoResurrectSelfTrigger()));
    strategy->AddTrigger(std::shared_ptr<Trigger>(new ResurrectGroupMemberTrigger()));
    engine.AddStrategy(strategy);

    // Two-stage DPS assist: selection first, auto-attack only on the fresh
    // snapshot after the target selection is visible to the Engine.
    std::shared_ptr<Strategy> dpsAssist(new Strategy("new_engine_dps_assist"));
    dpsAssist->AddTrigger(std::shared_ptr<Trigger>(new DpsAssistTrigger()));
    engine.AddStrategy(dpsAssist);

    // Tank-role off-tanks acquire only bounded party-threat peels. The shared
    // target actions dispatch selection first and attack only from a fresh
    // selected-target snapshot; Main Tank primary ownership remains reserved.
    std::shared_ptr<Strategy> tankThreat(new Strategy("new_engine_tank_threat"));
    tankThreat->AddTrigger(std::shared_ptr<Trigger>(new TankThreatTrigger()));
    engine.AddStrategy(tankThreat);
    return true;
}
}
