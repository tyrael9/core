#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
singleton_impl_header="$ROOT/src/framework/Policies/SingletonImp.h"
singleton_lifetime_header="$ROOT/src/framework/Policies/ObjectLifeTime.h"
singleton_lifetime_source="$ROOT/src/framework/Policies/ObjectLifeTime.cpp"

# Simulator fixtures must live outside the generic game library.
game_cmake="$ROOT/src/game/CMakeLists.txt"
mangosd_cmake="$ROOT/src/mangosd/CMakeLists.txt"
master_source="$ROOT/src/mangosd/Master.cpp"
script_mgr_header="$ROOT/src/game/ScriptMgr.h"
script_mgr_source="$ROOT/src/game/ScriptMgr.cpp"
simulator_access_header="$ROOT/src/game/PlayerBots/Engine/ScriptMgrSimulatorAccess.h"
simulator_access_source="$ROOT/src/game/PlayerBots/Engine/ScriptMgrSimulatorAccess.cpp"
simulator_host_cmake="$ROOT/src/mangosd/CMakeLists.txt"
targeted_movement_header="$ROOT/src/game/Movement/TargetedMovementGenerator.h"
follow_action_header="$ROOT/src/game/PlayerBots/Engine/FollowPartyMemberAction.h"
core_command_runtime_header="$ROOT/src/game/PlayerBots/Engine/CoreCommandRuntime.h"
partybot_ai_header="$ROOT/src/game/PlayerBots/PartyBotAI.h"
partybot_ai_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
player_bot_ai_source="$ROOT/src/game/PlayerBots/PlayerBotAI.cpp"
player_bot_ai_header_source="$ROOT/src/game/PlayerBots/PlayerBotAI.h"
playerbot_ai_source="$ROOT/src/game/PlayerBots/PlayerBotAI.cpp"
playerbot_mgr_source="$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp"
sql_operations_source="$ROOT/src/shared/Database/SqlOperations.cpp"
sql_operations_header="$ROOT/src/shared/Database/SqlOperations.h"
player_header_source="$ROOT/src/game/Objects/Player.h"
character_handler_source="$ROOT/src/game/Handlers/CharacterHandler.cpp"
world_session_header="$ROOT/src/game/Server/WorldSession.h"
spell_source="$ROOT/src/game/Spells/Spell.cpp"
map_runtime_observer_header="$ROOT/src/game/Maps/MapRuntimeObserver.h"
map_runtime_observer_source="$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
map_source="$ROOT/src/game/Maps/Map.cpp"
snapshot_builder_source="$ROOT/src/game/PlayerBots/PartySnapshotBuilder.cpp"
partybot_map_observer_source="$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"
point_movement_observer_source="$ROOT/src/game/PlayerBots/PartyBotPointMovementObserver.cpp"
map_observation_capture_source="$ROOT/src/game/PlayerBots/PartyBotMapObservationCapture.cpp"
world_roster_capture_source="$ROOT/src/game/PlayerBots/PartyBotWorldRosterObservationCapture.cpp"
map_observation_capture_header="$ROOT/src/game/PlayerBots/PartyBotMapObservationCapture.h"
party_spell_correlation_store_source="$ROOT/src/game/PlayerBots/PartyBotSpellActionCorrelationStore.cpp"
party_spell_correlation_store_header="$ROOT/src/game/PlayerBots/PartyBotSpellActionCorrelationStore.h"
party_spell_correlation_store_test="$ROOT/src/game/PlayerBots/tests/PartyBotSpellActionCorrelationStoreTests.cpp"
party_item_use_correlation_store_source="$ROOT/src/game/PlayerBots/PartyBotItemUseCorrelationStore.cpp"
party_item_use_correlation_store_header="$ROOT/src/game/PlayerBots/PartyBotItemUseCorrelationStore.h"
party_item_use_correlation_store_test="$ROOT/src/game/PlayerBots/tests/PartyBotItemUseCorrelationStoreTests.cpp"
core_heal_capture_header="$ROOT/src/game/PlayerBots/CoreHealObservationCapture.h"
group_raid_world_coordinator_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidWorldCoordinator.h"
group_raid_world_coordinator_source="$ROOT/src/game/PlayerBots/Engine/GroupRaidWorldCoordinator.cpp"
group_raid_observation_store_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationStore.h"
group_raid_observation_store_source="$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationStore.cpp"
player_source="$ROOT/src/game/Objects/Player.cpp"
player_taxi_source="$ROOT/src/game/Objects/PlayerTaxi.cpp"
map_source="$ROOT/src/game/Maps/Map.cpp"
world_source="$ROOT/src/game/World.cpp"
world_session_source="$ROOT/src/game/Server/WorldSession.cpp"
core_combat_simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"

# WorldSessions retain a non-owning policy provider. Register PlayerBotMgr
# before World so std::atexit LIFO destroys World and residual Sessions first.
master_run_block="$(sed -n '/^int Master::Run()/,/^}/p' "$master_source")"
world_destructor_block="$(sed -n '/^World::~World()/,/^void World::NotifyWorldMapUpdateStarting()/p' "$world_source")"
world_session_destructor_block="$(sed -n '/^WorldSession::~WorldSession()/,/^void WorldSession::SetSessionOwnedContext(/p' "$world_session_source")"
manager_singleton_line="$(grep -nF 'PlayerBotMgr& playerBotMgr = sPlayerBotMgr;' <<<"$master_run_block" | head -1 | cut -d: -f1)"
first_world_singleton_line="$(grep -nF 'sWorld' <<<"$master_run_block" | head -1 | cut -d: -f1)"
if [[ -z "$manager_singleton_line" || -z "$first_world_singleton_line" ]] ||
   (( manager_singleton_line >= first_world_singleton_line )) ||
   [[ "$(grep -Fc 'sWorld.SetLifecycleService(&playerBotMgr);' <<<"$master_run_block")" != "1" ]] ||
   [[ "$(grep -Fc 'sWorld.SetSessionPolicyProvider(&playerBotMgr);' <<<"$master_run_block")" != "1" ]] ||
   ! grep -Fq 'LifeTimePolicy::ScheduleCall(&DestroySingleton);' "$singleton_impl_header" ||
   ! grep -Fq 'at_exit(destroyer);' "$singleton_lifetime_header" ||
   ! grep -Fq 'std::atexit((void (*)())p);' "$singleton_lifetime_source" ||
   ! grep -Fq 'LogoutPlayer(CanSavePlayerData());' <<<"$world_session_destructor_block" ||
   ! grep -Fq 'delete m_sessions.begin()->second;' <<<"$world_destructor_block"; then
    echo "::error::WorldSession's non-owning policy provider must outlive World::~World Session destruction; initialize PlayerBotMgr before the World Singleton."
    exit 1
fi
echo "[CoreBoundary] PASS: PlayerBotMgr provider Singleton is registered before World so std::atexit LIFO keeps the policy alive through residual WorldSession destruction."

simulator_runner="$ROOT/tools/partybot-simulator/run-ci.sh"
session_owned_ai_probe_block="$(sed -n '/^class SimulatorSessionOwnedAIProbe final/,/^class SimulatorSessionOwnedContextProbe/p' "$core_combat_simulator_source")"
session_policy_fixture_block="$(sed -n '/^bool RunWorldSessionPolicyBoundarySmokeTest(Map& map)/,/^bool RunGroupRaidPhase2cScaleSmokeTest(/p' "$core_combat_simulator_source")"
database_session_fixture_block="$(sed -n '/^bool RunDatabaseBackedSessionLoginSmokeTest()/,/^bool RunWorldSessionPolicyBoundarySmokeTest(Map& map)/p' "$core_combat_simulator_source")"
player_bot_ai_session_loaded_block="$(sed -n '/^bool PlayerBotAI::OnSessionLoaded(PlayerBotEntry\* entry, WorldSession\* sess)/,/^}/p' "$player_bot_ai_source")"
database_population_ai_block="$(sed -n '/^class SimulatorPopulateAreaBotAIProbe final/,/^class SimulatorSessionOwnedContextProbe/p' "$core_combat_simulator_source")"
database_login_pump_block="$(sed -n '/^bool PumpDatabaseLoginResultQueue(/,/^bool RunDatabaseBackedSessionLoginSmokeTest()/p' "$core_combat_simulator_source")"
world_add_session_block="$(sed -n '/^void World::AddSession_(WorldSession\* s)/,/^void World::UpdateSessions(uint32 diff)/p' "$world_source")"
force_player_logout_block="$(sed -n '/^bool WorldSession::ForcePlayerLogoutDelay(/,/^bool WorldSession::Update(PacketFilter& updater)/p' "$world_session_source")"
player_add_to_world_block="$(sed -n '/^void Player::AddToWorld()/,/^void Player::RemoveFromWorld()/p' "$player_source")"
if ! grep -Fq 'void OnPlayerLogin() override' <<<"$session_owned_ai_probe_block" ||
   ! grep -Fq 'me->GetSession()->HasSessionOwnedContext()' <<<"$session_owned_ai_probe_block" ||
   ! grep -Fq 'CreateSimulatorPlayer(' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'loginSession.LogoutPlayer(false)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'loginCallbackOrdered' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'loginPlayerCleaned' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'RunWorldSessionPolicyBoundarySmokeTest(*map)' "$core_combat_simulator_source" ||
   ! grep -Fq 'SetAI(sessionAI);' <<<"$player_add_to_world_block" ||
   ! grep -Fq 'sessionAI->SetPlayer(this);' <<<"$player_add_to_world_block" ||
   ! grep -Fq 'sessionAI->OnPlayerLogin();' <<<"$player_add_to_world_block"; then
    echo "::error::Generic session-owned PlayerAI login must be exercised with a non-Bot context through real Map::Add/Player::AddToWorld and cleaned with LogoutPlayer(false)."
    exit 1
fi
login_set_ai_line="$(grep -nF 'SetAI(sessionAI);' <<<"$player_add_to_world_block" | head -1 | cut -d: -f1)"
login_set_player_line="$(grep -nF 'sessionAI->SetPlayer(this);' <<<"$player_add_to_world_block" | head -1 | cut -d: -f1)"
login_callback_line="$(grep -nF 'sessionAI->OnPlayerLogin();' <<<"$player_add_to_world_block" | head -1 | cut -d: -f1)"
if [[ -z "$login_set_ai_line" || -z "$login_set_player_line" || -z "$login_callback_line" ]] ||
   (( login_set_ai_line >= login_set_player_line || login_set_player_line >= login_callback_line )); then
    echo "::error::Player::AddToWorld must bind the generic AI and its Player before OnPlayerLogin."
    exit 1
fi
echo "[CoreBoundary] PASS: generic non-Bot SessionOwnedAI receives Player::AddToWorld OnPlayerLogin after SetAI/SetPlayer and is removed through the real logout path."

# Any failed DB-backed simulator registration must detach any live Session
# from its stack-local WorldSessionPolicy provider before that provider leaves scope.
if ! grep -Fq 'WorldSession* const survivingRosterSession =' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'sWorld.FindSession(rosterEntry->accountId);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'survivingRosterSession->SetSessionPolicy(&sPlayerBotMgr);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'if (botSession)' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botSession->SetSessionPolicy(&sPlayerBotMgr);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'if (creatorSession)' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorSession->SetSessionPolicy(&sPlayerBotMgr);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botManager.RemoveRuntimeBot(creatorEntry->playerGUID);' <<<"$database_session_fixture_block"; then
    echo "::error::DB-backed fixture must rebind any surviving roster Session after the retirement attempt, and detach all failed-registration Sessions from stack-local WorldSessionPolicy providers."
    exit 1
fi
echo "[CoreBoundary] PASS: DB-backed simulator rebinds any surviving roster Session and detaches failed-registration Sessions from stack-local policy providers."

# The simulator must drive real DB-backed Session login, LoadFromDB account
# authorization, the in-LoadFromDB BeforeAddToMap hook, Map insertion and
# SaveToDB readback through its disposable CharacterDatabase.
save_to_db_block="$(sed -n '/^void Player::SaveToDB(bool online, bool force)/,/^void Player::SaveInventoryAndGoldToDB()/p' "$player_source")"
if ! grep -Fq 'botManager.AddBot(botGuid)' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botManager.UpdateManagedBotsOnce();' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'return sess->LoginPlayer(entry->playerGUID);' <<<"$player_bot_ai_session_loaded_block" ||
   ! grep -Fq 'CharacterDatabase.ProcessResultQueue();' <<<"$database_login_pump_block" ||
   ! grep -Fq 'sWorld.UpdateSessions(0);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'beforeAddToMapCalls == 1' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'class SimulatorPopulateAreaBotAIProbe final : public PopulateAreaBotAI' <<<"$database_population_ai_block" ||
   ! grep -Fq 'PopulateAreaBotAI::BeforeAddToMap(player);' <<<"$database_population_ai_block" ||
   ! grep -Fq 'new SimulatorPopulateAreaBotAIProbe(' <<<"$database_session_fixture_block" ||
   ! grep -Fq '1u, 1568.0f, -4405.87f, 8.13f' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botAI->sourceMapChanged' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botAI->destinationMapBound' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botAI->destinationPositionSelected' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'populationTargetInstance' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botPlayer->GetMap() ==' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botPlayer->GetSession() == botSession' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botPlayer->SaveToDB();' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'ordinaryPlayer->SaveToDB();' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'wrongAccountRejected' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'CanLoadCharacterForSession(guid.GetCounter(), dbAccountId)' "$player_source" ||
   ! grep -Fq 'sessionAI->BeforeAddToMap(this);' "$player_source" ||
   ! grep -Fq 'if (!alreadyOnline && !pCurrChar->GetMap()->Add(pCurrChar))' "$character_handler_source" ||
   ! grep -Fq 'session->HandlePlayerLogin((LoginQueryHolder*)holder);' "$character_handler_source" ||
   ! grep -Fq 'if (IsSavingDisabled())' <<<"$save_to_db_block" ||
   ! grep -Fq 'CharacterDatabase.CommitTransaction();' <<<"$save_to_db_block"; then
    echo "::error::DB-backed Session login fixture must drive the real async LoginQueryHolder callback, LoadFromDB account check, BeforeAddToMap, Map::Add and SaveToDB transaction/readback."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator drives disposable DB-backed Session login using real PopulateAreaBotAI relocation, destination Map/instance/position checks, account mismatch rejection, SaveToDB policy and SQL readback."

# LoginQueryHolder submission is ownership-sensitive: if the DB result queue is
# unavailable, both login entry points must clear loading and retain/delete the
# holder locally. The simulator stops the test CharacterDatabase only after
# all DB-backed fixtures, then drives the real LoginPlayer failure path.
opcode_login_block="$(sed -n '/^void WorldSession::HandlePlayerLoginOpcode/,/^}/p' "$character_handler_source")"
session_login_block="$(sed -n '/^bool WorldSession::LoginPlayer/,/^}/p' "$character_handler_source")"
login_holder_initialize_block="$(sed -n '/^bool LoginQueryHolder::Initialize()/,/^}/p' "$character_handler_source")"
login_holder_setquery_block="$(sed -n '/^bool SqlQueryHolder::SetQuery/,/^}/p' "$sql_operations_source")"
login_holder_setpquery_block="$(sed -n '/^bool SqlQueryHolder::SetPQuery/,/^}/p' "$sql_operations_source")"
player_login_query_enum_block="$(sed -n '/^enum PlayerLoginQueryIndex/,/^};/p' "$player_header_source")"
opcode_init_failure_block="$(sed -n '/if (!holder->Initialize())/,/m_playerLoading = true;/p' <<<"$opcode_login_block")"
session_init_failure_block="$(sed -n '/if (!holder->Initialize())/,/m_playerLoading = true;/p' <<<"$session_login_block")"
simulator_shutdown_block="$(sed -n '/^int Master::Run()/,/^bool StartDB/p' "$master_source")"
simulator_bot_mgr_block="$(sed -n '/^class SimulatorSessionPolicyPlayerBotMgr final/,/^class SimulatorSessionOwnedAIProbe final/p' "$core_combat_simulator_source")"
bot_manager_update_block="$(sed -n '/^void PlayerBotMgr::Update(uint32 diff)/,/^\/\*/p' "$playerbot_mgr_source")"
bot_manager_logout_block="$(sed -n '/^void PlayerBotMgr::OnBotLogout/,/^}/p' "$playerbot_mgr_source")"
login_submission_fixture_block="$(sed -n '/^bool RunLoginQueryHolderManagerRetirementSmokeTest()/,/^}/p' "$core_combat_simulator_source")"
login_opcode_fixture_block="$(sed -n '/^bool RunPlayerLoginOpcodeQueueRejectionSmokeTest()/,/^}/p' "$core_combat_simulator_source")"
session_offline_update_block="$(sed -n '/^bool WorldSession::Update(PacketFilter& updater)/,/^bool WorldSession::CanProcessPackets()/p' "$world_session_source")"
world_update_sessions_block="$(sed -n '/^void World::UpdateSessions(uint32 diff)/,/^void World::ProcessCliCommands()/p' "$world_source")"
if ! grep -Fq 'if (!CharacterDatabase.DelayQueryHolderUnsafe(' <<<"$opcode_login_block" ||
   ! grep -Fq 'm_playerLoading = false;' <<<"$opcode_login_block" ||
   ! grep -Fq 'delete holder;' <<<"$opcode_login_block" ||
   ! grep -Fq 'if (!CharacterDatabase.DelayQueryHolderUnsafe(' <<<"$session_login_block" ||
   ! grep -Fq 'm_playerLoading = false;' <<<"$session_login_block" ||
   ! grep -Fq 'delete holder;' <<<"$session_login_block" ||
   ! grep -Fq 'return false;' <<<"$session_login_block" ||
   ! grep -Fq 'CharacterDatabase.ProcessResultQueue();' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'CharacterDatabase.HasAsyncQuery()' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'CharacterDatabase.StopServer();' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'manager.RegisterLoadingFailureBot(playerGuid, accountId)' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'manager.UpdateManagedBotsOnce();' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'managerRetired' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'entryOffline' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'loadingCountCleared' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'sessionContextRetained' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'sessionOnlyEntryOwner' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'sWorld.UpdateSessions(0);' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'sessionRetired' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'entryReleased' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'RegisterLoadingFailureBot(' <<<"$simulator_bot_mgr_block" ||
   ! grep -Fq '++m_stats.loadingCount;' <<<"$simulator_bot_mgr_block" ||
   ! grep -Fq 'iter->second->ai->OnSessionLoaded(iter->second.get(), sess)' <<<"$bot_manager_update_block" ||
   ! grep -Fq 'DeleteBot(iter);' <<<"$bot_manager_update_block" ||
   ! grep -Fq 'iter = m_bots.erase(iter);' <<<"$bot_manager_update_block" ||
   ! grep -Fq 'e->state = PB_STATE_OFFLINE;' <<<"$bot_manager_logout_block" ||
   ! grep -Fq 'if (IsSessionOwnedContextOffline())' <<<"$session_offline_update_block" ||
   ! grep -Fq 'LogoutPlayer(CanSavePlayerData());' <<<"$session_offline_update_block" ||
   ! grep -Fq 'return false;' <<<"$session_offline_update_block" ||
   ! grep -Fq 'WorldSessionFilter updater(pSession);' <<<"$world_update_sessions_block" ||
   ! grep -Fq 'if (!pSession->Update(updater))' <<<"$world_update_sessions_block" ||
   ! grep -Fq 'delete pSession;' <<<"$world_update_sessions_block" ||
   ! grep -Fq 'RegisterRosterLoadingFailureBot(' <<<"$simulator_bot_mgr_block" ||
   ! grep -Fq 'entry->customBot = false;' <<<"$simulator_bot_mgr_block" ||
   ! grep -Fq 'entry->state = PB_STATE_OFFLINE;' <<<"$simulator_bot_mgr_block" ||
   ! grep -Fq 'rosterManager.Start();' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'rosterManager.AddBot(rosterPlayerGuid)' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'rosterManager.UpdateManagedBotsOnce();' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'rosterEntryRetained' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'rosterFirstSessionRetired' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'rosterRetryAccepted' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'rosterRetrySameEntry' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'rosterRetryEntryRetained' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'rosterRetrySessionRetired' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'rosterEntryReleased' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'm_confEnableRandomBots' <<<"$bot_manager_update_block" ||
   ! grep -Fq 'if (!m_confEnableRandomBots && !iter->second->customBot)' <<<"$bot_manager_update_block" ||
   ! grep -Fq 'if (iter->second->customBot)' <<<"$bot_manager_update_block" ||
   ! grep -A3 -F 'if (iter->second->customBot)' <<<"$bot_manager_update_block" | grep -Fq '++iter;' ||
   ! grep -Fq 'RunPlayerLoginOpcodeQueueRejectionSmokeTest();' <<<"$login_submission_fixture_block" ||
   ! grep -Fq 'return passed && rosterPassed && packetHandlerPassed;' <<<"$login_submission_fixture_block" ||
   ! grep -Fq '::socketpair(AF_UNIX, SOCK_STREAM, 0, socketPair) == 0' <<<"$login_opcode_fixture_block" ||
   ! grep -Fq 'std::make_shared<WorldSocket>(std::move(asyncSocket))' <<<"$login_opcode_fixture_block" ||
   ! grep -Fq 'WorldSession session(' <<<"$login_opcode_fixture_block" ||
   ! grep -Fq 'SEC_ADMINISTRATOR' <<<"$login_opcode_fixture_block" ||
   ! grep -Fq 'new WorldPacket(CMSG_PLAYER_LOGIN, sizeof(uint64))' <<<"$login_opcode_fixture_block" ||
   ! grep -Fq 'session.QueueBinaryPacket(loginPacket);' <<<"$login_opcode_fixture_block" ||
   ! grep -Fq 'session.ProcessPackets(filter);' <<<"$login_opcode_fixture_block" ||
   ! grep -Fq 'session.HasRecentPacket(packetType)' <<<"$login_opcode_fixture_block" ||
   ! grep -Fq 'packetDispatched' <<<"$login_opcode_fixture_block" ||
   ! grep -Fq 'loadingCleared' <<<"$login_opcode_fixture_block" ||
   ! grep -Fq 'noPendingQuery' <<<"$login_opcode_fixture_block" ||
   ! grep -Fq 'if (!holder->Initialize())' <<<"$opcode_login_block" ||
   ! grep -Fq 'm_playerLoading = true;' <<<"$opcode_login_block" ||
   ! grep -Fq 'PartyBotEngine::RunLoginQueryHolderManagerRetirementSmokeTest()' <<<"$simulator_shutdown_block" ||
   ! grep -Fq 'world_thread.join();' <<<"$simulator_shutdown_block" ||
   ! grep -Fq 'if (partyBotSimulator && World::GetExitCode() == SHUTDOWN_EXIT_CODE' <<<"$simulator_shutdown_block"; then
    echo "::error::LoginQueryHolder rejection must cover the real CMSG_PLAYER_LOGIN binary decode/opcode dispatch, handler holder initialization/submission rejection, loading cleanup, custom-Bot retirement and ordinary roster-Bot same-Entry retry."
    exit 1
fi
echo "[CoreBoundary] PASS: LoginQueryHolder rejection exercises socket-backed CMSG_PLAYER_LOGIN packet dispatch plus custom-Bot retirement and ordinary roster-Bot same-Entry OFFLINE retry."

# LoginQueryHolder::Initialize has a fixed query-slot contract. Its only false
# results come from SqlQueryHolder SetPQuery/SetQuery validation, not row data
# or a live DB lookup. Pin the aggregate result and both callers' failure order:
# delete the holder and return before exposing PlayerLoading=true.
login_holder_setquery_count="$(grep -Fc 'res &= SetPQuery(' <<<"$login_holder_initialize_block" || true)"
opcode_init_delete_line="$(grep -nF 'delete holder;' <<<"$opcode_init_failure_block" | head -1 | cut -d: -f1 || true)"
opcode_init_return_line="$(grep -nF 'return;' <<<"$opcode_init_failure_block" | head -1 | cut -d: -f1 || true)"
opcode_init_loading_line="$(grep -nF 'm_playerLoading = true;' <<<"$opcode_init_failure_block" | head -1 | cut -d: -f1 || true)"
session_init_delete_line="$(grep -nF 'delete holder;' <<<"$session_init_failure_block" | head -1 | cut -d: -f1 || true)"
session_init_return_line="$(grep -nF 'return false;' <<<"$session_init_failure_block" | head -1 | cut -d: -f1 || true)"
session_init_loading_line="$(grep -nF 'm_playerLoading = true;' <<<"$session_init_failure_block" | head -1 | cut -d: -f1 || true)"
if ! grep -Fq 'SetSize(MAX_PLAYER_LOGIN_QUERY);' <<<"$login_holder_initialize_block" ||
   ! grep -Fq 'bool res = true;' <<<"$login_holder_initialize_block" ||
   ! grep -Fq 'res &= SetPQuery(' <<<"$login_holder_initialize_block" ||
   ! grep -Fq 'return res;' <<<"$login_holder_initialize_block" ||
   (( login_holder_setquery_count < 21 )) ||
   ! grep -Fq 'MAX_PLAYER_LOGIN_QUERY' <<<"$player_login_query_enum_block" ||
   ! grep -Fq 'if(!format)' <<<"$login_holder_setpquery_block" ||
   ! grep -Fq 'if(res == -1)' <<<"$login_holder_setpquery_block" ||
   ! grep -Fq 'return SetQuery(index,std::string(szQuery));' <<<"$login_holder_setpquery_block" ||
   ! grep -Fq 'if(m_queries.size() <= index)' <<<"$login_holder_setquery_block" ||
   ! grep -Fq 'if(!m_queries[index].first.empty())' <<<"$login_holder_setquery_block" ||
   ! grep -Fq 'return false;' <<<"$login_holder_setquery_block" ||
   [[ -z "$opcode_init_delete_line" || -z "$opcode_init_return_line" || -z "$opcode_init_loading_line" ]] ||
   (( opcode_init_delete_line >= opcode_init_return_line || opcode_init_return_line >= opcode_init_loading_line )) ||
   [[ -z "$session_init_delete_line" || -z "$session_init_return_line" || -z "$session_init_loading_line" ]] ||
   (( session_init_delete_line >= session_init_return_line || session_init_return_line >= session_init_loading_line )); then
    echo "::error::LoginQueryHolder::Initialize must aggregate SetPQuery failures, and both login callers must delete/return before marking the Session loading."
    exit 1
fi
echo "[CoreBoundary] PASS: LoginQueryHolder initialization failure is bounded to query-slot/format validation, and both login callers release the holder before setting PlayerLoading."

# A simulator-only one-shot failure seam must exercise the real Initialize()
# false path without adding Bot-specific logic to CharacterHandler or production.
login_holder_simulator_fixture_block="$login_submission_fixture_block"
simulator_cmake_block="$(sed -n '/^if(BUILD_PARTYBOT_CORE_SIMULATOR)/,/^#add_dependencies game/p' "$game_cmake")"
if ! grep -Fq '#if defined(MANGOS_ENABLE_SQL_QUERY_HOLDER_FAILURE_INJECTION)' "$sql_operations_header" ||
   ! grep -Fq 'namespace SqlQueryHolderTestHooks' "$sql_operations_header" ||
   ! grep -Fq '#if defined(MANGOS_ENABLE_SQL_QUERY_HOLDER_FAILURE_INJECTION)' "$sql_operations_source" ||
   ! grep -Fq 'thread_local SqlQueryHolderFailureInjectionState g_sqlQueryHolderFailureInjection' "$sql_operations_source" ||
   ! grep -Fq 'state.queryIndex != queryIndex' "$sql_operations_source" ||
   ! grep -Fq 'state.armed = false;' "$sql_operations_source" ||
   ! grep -Fq '[SqlQueryHolderTestHooks] Injected one-shot SetPQuery failure' "$sql_operations_source" ||
   ! grep -Fq 'return false;' <<<"$(sed -n '/ConsumeSqlQueryHolderFailureInjection(index)/,/^#endif/p' "$sql_operations_source")" ||
   ! grep -Fq 'target_compile_definitions(shared PRIVATE MANGOS_ENABLE_SQL_QUERY_HOLDER_FAILURE_INJECTION=1)' <<<"$simulator_cmake_block" ||
   ! grep -Fq 'target_compile_definitions(partybot_simulator PRIVATE MANGOS_ENABLE_SQL_QUERY_HOLDER_FAILURE_INJECTION=1)' <<<"$simulator_cmake_block" ||
   ! grep -A2 -F 'option(BUILD_PARTYBOT_CORE_SIMULATOR' "$game_cmake" | grep -Fq 'OFF' ||
   grep -Fq 'MANGOS_ENABLE_SQL_QUERY_HOLDER_FAILURE_INJECTION' "$mangosd_cmake" ||
   grep -Fq 'SqlQueryHolderTestHooks' "$character_handler_source" ||
   grep -Fq 'SqlQueryHolderTestHooks' "$playerbot_mgr_source" ||
   grep -Fq 'SqlQueryHolderTestHooks' "$world_session_header" ||
   ! grep -Fq '#include "Database/SqlOperations.h"' "$core_combat_simulator_source" ||
   ! grep -Fq 'SqlQueryHolderTestHooks::ArmFailureOnCurrentThread(' <<<"$login_holder_simulator_fixture_block" ||
   ! grep -Fq 'PLAYER_LOGIN_QUERY_LOADGROUP' <<<"$login_holder_simulator_fixture_block" ||
   ! grep -Fq 'SqlQueryHolderTestHooks::WasFailureTriggeredOnCurrentThread()' <<<"$login_holder_simulator_fixture_block" ||
   ! grep -Fq 'SqlQueryHolderTestHooks::ClearFailureOnCurrentThread();' <<<"$login_holder_simulator_fixture_block" ||
   ! grep -Fq 'rosterInitializeFailureInjected && rosterRequestRejected' <<<"$login_holder_simulator_fixture_block" ||
   ! grep -Fq 'initializeFailureInjected=%u' <<<"$login_holder_simulator_fixture_block"; then
    echo "::error::LoginQueryHolder Initialize failure must be injected once at the generic SetPQuery boundary, confined to simulator-enabled builds, and proven through the real roster Bot login/retirement/retry fixture."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator-only one-shot SqlQueryHolder failure injection reaches LoginQueryHolder::Initialize through real WorldSession::LoginPlayer, preserving roster Entry/Session retirement and same-Entry retry."


# The DB-backed Bot lifecycle fixture must exercise an actual PlayerBotEntry
# shared between the PlayerBotMgr map and WorldSession, then prove the Session
# is the last owner after Manager removal and releases it at Session teardown.
simulator_bot_mgr_block="$(sed -n '/^class SimulatorSessionPolicyPlayerBotMgr final/,/^class SimulatorSessionOwnedAIProbe final/p' "$core_combat_simulator_source")"
bot_manager_add_block="$(sed -n '/^bool PlayerBotMgr::AddBot(uint32 playerGUID/,/^}/p' "$playerbot_mgr_source")"
bot_manager_update_block="$(sed -n '/^void PlayerBotMgr::Update(uint32 diff)/,/^\/\*/p' "$playerbot_mgr_source")"
bot_manager_delete_block="$(sed -n '/^bool PlayerBotMgr::DeleteBot(std::map/,/^}/p' "$playerbot_mgr_source")"
bot_manager_logout_block="$(sed -n '/^void PlayerBotMgr::OnBotLogout/,/^}/p' "$playerbot_mgr_source")"
bot_ai_remove_block="$(sed -n '/^void PlayerBotAI::Remove()/,/^}/p' "$playerbot_ai_source")"
if ! grep -Fq 'std::shared_ptr<PlayerBotEntry> RegisterRuntimeBot(' <<<"$simulator_bot_mgr_block" ||
   ! grep -Fq 'botManager.AddBot(botGuid)' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'bool const botAddAccepted' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'sWorld.SetSessionPolicyProvider(&botManager);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botSession->PlayerLoading()' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'WorldSession* session = new WorldSession(accountId' <<<"$bot_manager_add_block" ||
   ! grep -Fq 'session->SetSessionOwnedContext(e);' <<<"$bot_manager_add_block" ||
   ! grep -Fq 'sWorld.AddSession(session);' <<<"$bot_manager_add_block" ||
   ! grep -Fq 'm_stats.loadingCount++;' <<<"$bot_manager_add_block" ||
   ! grep -Fq 'iter->second->ai->OnSessionLoaded(iter->second.get(), sess)' <<<"$bot_manager_update_block" ||
   ! grep -Fq 'OnBotLogin(iter->second.get());' <<<"$bot_manager_update_block" ||
   ! grep -Fq 'm_stats.loadingCount--;' <<<"$bot_manager_update_block" ||
   ! grep -Fq 'entry->ai.reset(ai);' <<<"$simulator_bot_mgr_block" ||
   ! grep -Fq 'entry->customBot = true;' <<<"$simulator_bot_mgr_block" ||
   ! grep -Fq 'botSession->GetSessionOwnedAI() == botAI' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botCurrentSession->RequestSessionOwnedRemoval();' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botReplacementHandoffPassed' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botManager.UpdateManagedBotsOnce();' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botManagerEntryRemoved' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botManagerOffline' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botSessionOwnsContext' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botEntryLifetime.use_count() == 1' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botEntry.reset();' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'sWorld.UpdateSessions(0);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botEntryLifetime.expired()' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'if (iter->second->requestRemoval)' <<<"$bot_manager_update_block" ||
   ! grep -Fq 'DeleteBot(iter);' <<<"$bot_manager_update_block" ||
   ! grep -Fq 'sess->LogoutPlayer(m_confAllowSaving);' <<<"$bot_manager_update_block" ||
   ! grep -Fq 'iter = m_bots.erase(iter);' <<<"$bot_manager_update_block" ||
   ! grep -Fq 'OnBotLogout(iter->second.get());' <<<"$bot_manager_delete_block" ||
   ! grep -Fq 'e->state = PB_STATE_OFFLINE;' <<<"$bot_manager_logout_block" ||
   ! grep -Fq 'me = nullptr;' <<<"$bot_ai_remove_block"; then
    echo "::error::DB-backed Bot lifecycle must bind a real PlayerBotEntry to the Session, process requestRemoval through PlayerBotMgr::Update, detach Player/AI, retain only the Session owner after map erasure, and release the entry when World retires the Session."
    exit 1
fi
echo "[CoreBoundary] PASS: real PlayerBotEntry Manager removal and final Session-owned shared-context release are covered by the DB-backed simulator."

# The second production Bot entry point accepts an owned AI, allocates a fresh
# Player GUID/account, stores the PlayerBotEntry, and delegates to AddBot(uint32).
# PlayerCreatorAI then exercises the real SpawnNewPlayer Map/Player creation path.
bot_manager_add_ai_block="$(sed -n '/^bool PlayerBotMgr::AddBot(PlayerBotAI/,/^}/p' "$playerbot_mgr_source")"
player_creator_ai_block="$(sed -n '/^class PlayerCreatorAI:/,/^};/p' "$player_bot_ai_header_source")"
player_bot_spawn_block="$(sed -n '/^bool PlayerBotAI::SpawnNewPlayer(/,/^}/p' "$player_bot_ai_source")"
simulator_creator_ai_block="$(sed -n '/^class SimulatorPlayerCreatorAI final/,/^class SimulatorSessionOwnedAIProbe final/p' "$core_combat_simulator_source")"
if ! grep -Fq 'botManager.AddBot(creatorAI)' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botManager.FindManagedBot(creatorAI)' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botManager.SetNextGeneratedAccountId(720000u);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorEntry->playerGUID' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorEntry->accountId' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorAddAccepted' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorPlayerLoaded' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorLoginObserved' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorBotRetired' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'new SimulatorPlayerCreatorAI(' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'void OnPlayerLogin() override' <<<"$simulator_creator_ai_block" ||
   ! grep -Fq 'loginObservedSessionOwner' <<<"$simulator_creator_ai_block" ||
   ! grep -Fq 'e->ai.reset(ai);' <<<"$bot_manager_add_ai_block" ||
   ! grep -Fq 'e->accountId = GenBotAccountId();' <<<"$bot_manager_add_ai_block" ||
   ! grep -Fq 'e->playerGUID = sObjectMgr.GeneratePlayerLowGuid();' <<<"$bot_manager_add_ai_block" ||
   ! grep -Fq 'e->customBot = true;' <<<"$bot_manager_add_ai_block" ||
   ! grep -Fq 'ai->botEntry = e.get();' <<<"$bot_manager_add_ai_block" ||
   ! grep -Fq 'm_bots.insert({ e->playerGUID, e });' <<<"$bot_manager_add_ai_block" ||
   ! grep -Fq 'return AddBot(e->playerGUID, false);' <<<"$bot_manager_add_ai_block" ||
   ! grep -Fq 'bool OnSessionLoaded(PlayerBotEntry* entry, WorldSession* sess) override' <<<"$player_creator_ai_block" ||
   ! grep -Fq 'return SpawnNewPlayer(sess, m_class, m_race, m_mapId, m_instanceId, m_x, m_y, m_z, m_o);' <<<"$player_creator_ai_block" ||
   ! grep -Fq 'Player* newChar = new Player(sess);' <<<"$player_bot_spawn_block" ||
   ! grep -Fq 'newChar->Create(guid, name, race_, class_' <<<"$player_bot_spawn_block" ||
   ! grep -Fq 'Map* map = sMapMgr.FindMap(mapId, instanceId);' <<<"$player_bot_spawn_block" ||
   ! grep -Fq 'if (!newChar->GetMap()->Add(newChar))' <<<"$player_bot_spawn_block" ||
   ! grep -Fq 'sess->SetPlayer(newChar);' <<<"$player_bot_spawn_block" ||
   ! grep -Fq 'sObjectAccessor.AddObject(newChar);' <<<"$player_bot_spawn_block" ||
   ! grep -Fq 'creatorPlayerDetachedFromMap' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorRemovalRequested' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorReplacementRegistered' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorReplacementContextNotTransferred' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'missingPlayerReplacementRemovalRequested' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'creatorEntryRetainedForManagerCleanup' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorManagerEntryRemoved' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorManagerOffline' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorEntryReleasedFromManager' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorReplacementSessionRetired' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorOffMapReplacementCleanupPassed' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'Bot off-Map replacement cleanup:' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'sWorld.AddSessionToSessionsMap(noPlayerOldSession);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'noPlayerOldSession->GetPlayer() == nullptr' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'sWorld.AddSession(noPlayerReplacementSession);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'noPlayerOldSessionRetired' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'noPlayerReplacementPinned' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'noPlayerRemovalRequested' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'noPlayerManagerEntryRemoved' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'noPlayerManagerOffline' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'noPlayerReplacementSessionRetired' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'noPlayerEntryReleased' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'noPlayerReplacementCleanupPassed' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'inactiveContextOldSessionRegistered' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'inactiveContextSourceOffline' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'inactiveContextOldSessionNotPinned' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'inactiveContextReplacementRegistered' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'inactiveContextReplacementPinned' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'inactiveContextReplacementHasNoContext' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'inactiveContextRemovalNotRequested' <<<"$database_session_fixture_block" ||
   ! grep -A1 -F 'bool const inactiveContextRemovalNotRequested =' <<<"$database_session_fixture_block" | grep -Fxq '        !inactiveContextEntry->requestRemoval;' ||
   ! grep -Fq 'inactiveContextOldSessionRetired' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'inactiveContextManagerEntryRetained' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'inactiveContextManagerRemainsOffline' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'inactiveContextReplacementSessionRetired' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'inactiveContextEntryReleased' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'removalNotRequested=' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'inactiveContextReplacementCleanupPassed' <<<"$database_session_fixture_block" ||
   ! grep -Fq '#include "Server/WorldSocket.h"' "$core_combat_simulator_source" ||
   ! grep -Fq '#include "PacketBroadcast/PlayerBroadcaster.h"' "$core_combat_simulator_source" ||
   ! grep -Fq '::socketpair(AF_UNIX, SOCK_STREAM, 0, socketPair)' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'IO::Networking::SocketDescriptor descriptor(' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'std::make_shared<WorldSocket>(std::move(asyncSocket))' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botCurrentSession->TransferSessionOwnedContextTo(' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'sWorld.AddSessionToSessionsMap(socketBackedOldSession);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'sWorld.AddSession(socketBackedReplacementSession);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'socketBackedWorldSocket->IsClosing()' <<<"$database_session_fixture_block" ||
   ! grep -Fq '::recv(socketBackedPeerDescriptor' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botSocketBackedRemovalNotRequested = !botEntry->requestRemoval;' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botSocketBackedLoginCallback' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botSocketBackedContextTransferred' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botSocketBackedSamePlayer' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botSocketBackedMapPreserved' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botSocketBackedMasterTransferred' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botSocketBackedManagerStillOnline' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botSocketBackedHandoffPassed' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'bool botSocketBackedHandoffPassed = false;' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botSocketBackedHandoffPassed &&' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'Bot socket-backed replacement-Session handoff:' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'Bot inactive-context replacement cleanup:' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'Bot no-Player replacement cleanup:' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'creatorEntryLifetime.expired()' <<<"$database_session_fixture_block"; then
    echo "::error::AddBot(PlayerBotAI*) must allocate a real Bot Player, then off-Map Session replacement must request owner retirement, delete the Player, retire the Manager entry and clean the replacement Session."
    exit 1
fi
echo "[CoreBoundary] PASS: AddBot(PlayerBotAI*) generated GUID/account, PlayerCreatorAI SpawnNewPlayer and final Session-owned PlayerBotEntry release are covered by the DB-backed simulator."

# An invalid saved taxi route is processed after BeforeAddToMap(). The real
# LoadFromDB fallback must return the Player to homebind, rebind Map/instance,
# and clear the stale taxi route before CharacterHandler inserts the Player.
taxi_load_from_db_block="$(sed -n '/^bool Player::LoadFromDB(ObjectGuid guid,/,/^}/p' "$player_source")"
player_taxi_load_block="$(sed -n '/^bool PlayerTaxi::LoadTaxiDestinationsFromString(/,/^}/p' "$player_taxi_source")"
taxi_fallback_block="$(sed -n '/if (!m_taxi.LoadTaxiDestinationsFromString(taxi_nodes, GetTeam()))/,/m_taxi.ClearTaxiDestinations();/p' <<<"$taxi_load_from_db_block")"
before_add_taxi_line="$(grep -nF 'sessionAI->BeforeAddToMap(this);' <<<"$taxi_load_from_db_block" | head -1 | cut -d: -f1)"
taxi_load_line="$(grep -nF 'if (!m_taxi.LoadTaxiDestinationsFromString(taxi_nodes, GetTeam()))' <<<"$taxi_load_from_db_block" | head -1 | cut -d: -f1)"
if [[ -z "$before_add_taxi_line" || -z "$taxi_load_line" ]] ||
   (( before_add_taxi_line >= taxi_load_line )) ||
   ! grep -Fq 'char const* taxiPath;' <<<"$database_session_fixture_block" ||
   ! grep -Fq '"999999 999998"' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'new SimulatorPopulateAreaBotAIProbe(' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'taxiAI->sourceMapChanged' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'taxiAI->destinationMapBound' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'taxiBeforeAddObserved' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'taxiPlayer->GetTaxi().empty()' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'taxiPlayer->GetMapId() == start->mapId' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'taxiPlayer->GetMap() == sMapMgr.FindMap(start->mapId, taxiHomebindInstance)' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'taxiPlayer->FindMap() == taxiPlayer->GetMap()' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'taxiPlayer->IsWithinDist3d(start->positionX, start->positionY' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'if (!path)' <<<"$player_taxi_load_block" ||
   ! grep -Fq 'if (!nodeEntry)' <<<"$taxi_fallback_block" ||
   ! grep -Fq 'RelocateToHomebind();' <<<"$taxi_fallback_block" ||
   ! grep -Fq 'SetLocationInstanceId(sMapMgr.GetContinentInstanceId(GetMapId(), GetPositionX(), GetPositionY()));' <<<"$taxi_fallback_block" ||
   ! grep -Fq 'SetMap(sMapMgr.CreateMap(GetMapId(), this));' <<<"$taxi_fallback_block" ||
   ! grep -Fq 'm_taxi.ClearTaxiDestinations();' <<<"$taxi_fallback_block" ||
   ! grep -Fq 'taxiFallbackObserved' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'taxiRetired' <<<"$database_session_fixture_block"; then
    echo "::error::The DB-backed invalid-taxi fixture must execute after the production BeforeAddToMap hook and verify homebind coordinates, Map/instance rebinding and taxi-state cleanup."
    exit 1
fi
echo "[CoreBoundary] PASS: invalid saved taxi path runs after production BeforeAddToMap and verifies homebind Map/instance/position rebinding plus taxi destination cleanup."

# Replacement-session login must keep the old Player online in World's
# disconnected-session set, then exercise the production alreadyOnline path.
if ! grep -Fq 'sWorld.AddSession(replacementSession);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'sWorld.UpdateSessions(0);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'CONFIG_BOOL_FORCE_LOGOUT_DELAY' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'sWorld.SetSessionPolicyProvider(&replacementSessionPolicy);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'replacementSessionPolicy.AddTempBot(ordinaryAccount, 20000);' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'replacementSession->LoginPlayer(ObjectGuid(HIGHGUID_PLAYER, ordinaryGuid))' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'oldSessionDetached' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'replacementOwnsSamePlayer' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'replacementPreservedMapBinding' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'replacementTransferredMaster' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'replacementAlreadyOnlineNoReAdd' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'replacementRetired' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'if (!RemoveSession(s->GetAccountId(), true))' <<<"$world_add_session_block" ||
   ! grep -Fq 'bool World::RemoveSession(uint32 accountId, bool forSessionReplacement)' "$world_source" ||
   ! grep -Fq 'itr->second->KickPlayer(forSessionReplacement);' "$world_source" ||
   ! grep -Fq 'void WorldSession::KickPlayer(bool forSessionReplacement)' "$world_session_source" ||
   ! grep -Fq '!forSessionReplacement && HasSessionOwnedContext()' "$world_session_source" ||
   ! grep -Fq '!old->second->ForcePlayerLogoutDelay(true)' <<<"$world_add_session_block" ||
   ! grep -Fq 'SetDisconnectedSession();' <<<"$force_player_logout_block" ||
   ! grep -Fq 'alreadyOnline = true;' "$character_handler_source" ||
   ! grep -Fq 'WorldSession* oldSession = pCurrChar->GetSession();' "$character_handler_source" ||
   ! grep -Fq 'oldSession->SetPlayer(nullptr);' "$character_handler_source" ||
   ! grep -Fq 'pCurrChar->SetSession(this);' "$character_handler_source" ||
   ! grep -Fq 'pCurrMasterPlayer->GetSession()->SetMasterPlayer(nullptr);' "$character_handler_source" ||
   ! grep -Fq 'pCurrMasterPlayer->SetSession(this);' "$character_handler_source"; then
    echo "::error::Replacement-Session fixture must use World::AddSession/UpdateSessions, ForcePlayerLogoutDelay and the actual HandlePlayerLogin alreadyOnline handoff with same Player/Map/MasterPlayer ownership."
    exit 1
fi
echo "[CoreBoundary] PASS: replacement WorldSession reattaches the same online Player through alreadyOnline and retires the disconnected old Session."

# A session-owned Bot context must remain live on an account replacement and
# move exactly once to the replacement Session before the Player is rebound.
if ! grep -Fq 'bool WorldSession::TransferSessionOwnedContextTo(WorldSession* replacement)' "$world_session_source" ||
   ! grep -Fq 'if (!replacement || replacement == this || replacement->m_sessionOwnedContext)' "$world_session_source" ||
   ! grep -Fq 'if (m_sessionOwnedContext->IsOffline())' "$world_session_source" ||
   ! grep -Fq 'replacement->m_sessionOwnedContext = std::move(m_sessionOwnedContext);' "$world_session_source" ||
   ! grep -Fq 'if (forSessionReplacement && HasSessionOwnedContext()' "$world_session_source" ||
   ! grep -Fq '!GetPlayer() || !GetPlayer()->FindMap() || !GetPlayer()->IsInWorld()' "$world_session_source" ||
   ! grep -Fq 'RequestSessionOwnedRemoval();' <<<"$force_player_logout_block" ||
   ! grep -Fq 'else if (!forSessionReplacement && HasSessionOwnedContext() &&' "$world_session_source" ||
   ! grep -Fq '!IsSessionOwnedContextOffline())' "$world_session_source" ||
   ! grep -Fq 'void KickPlayer(bool forSessionReplacement = false);' "$world_session_header" ||
   ! grep -Fq 'if (forSessionReplacement && !IsSessionOwnedContextOffline())' "$world_session_source" ||
   ! grep -Fq 'ForcePlayerLogoutDelay(bool forSessionReplacement = false);' "$world_session_header" ||
   ! grep -Fq 'oldSession->TransferSessionOwnedContextTo(this)' "$character_handler_source" ||
   ! grep -Fq 'botReplacementContextTransferred' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botReplacementSamePlayer' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botReplacementMapPreserved' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botReplacementSavePolicyPreserved' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botReplacementRemovalNotRequested' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'bool const botReplacementRemovalNotRequested =' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botReplacementRemovalNotRequested && botOldSessionRetired' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'removalNotRequested=%u' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botReplacementManagerStillOnline' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botReplacementHandoffPassed' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botReplacementNullDestinationRejected' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botReplacementSelfDestinationRejected' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botReplacementOccupiedDestinationRejected' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botReplacementOfflineContextRejected' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botReplacementActiveGuardFailuresPassed' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'botReplacementFailClosedGuardsPassed' <<<"$database_session_fixture_block" ||
   ! grep -Fq 'Bot replacement-Session fail-closed guards:' <<<"$database_session_fixture_block"; then
    echo "::error::Bot replacement-Session handoff must preserve the active generic context, transfer it exactly once, retain Player/Map and Manager/save-policy ownership, and exercise null/self/occupied/offline fail-closed guards."
    exit 1
fi
echo "[CoreBoundary] PASS: DB-backed Bot handoff preserves Player/Map/Manager ownership and rejects null, self, occupied and offline context-transfer destinations/sources without losing context."



# The same live Player must survive Map::Remove(false)/Map::Add with the same
# Session-owned AI, but receive a fresh Map-local binding generation.
map_player_remove_block="$(sed -n '/^void Map::Remove(Player\* player, bool remove)/,/^template<class T>/p' "$map_source")"
map_player_add_block="$(sed -n '/^bool Map::Add(Player\* player)/,/^void Map::ExistingPlayerLogin/p' "$map_source")"
map_detach_line="$(grep -nF 'map.Remove(loginPlayer, false);' <<<"$session_policy_fixture_block" | head -1 | cut -d: -f1)"
map_readd_line="$(grep -nF 'map.Add(loginPlayer)' <<<"$session_policy_fixture_block" | head -1 | cut -d: -f1)"
if [[ -z "$map_detach_line" || -z "$map_readd_line" ]] || (( map_detach_line >= map_readd_line )); then
    echo "::error::The real same-Player Map detach must precede its re-add in the Session-owned AI fixture."
    exit 1
fi
if ! grep -Fq 'map.Remove(loginPlayer, false);' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'map.Add(loginPlayer)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'mapBindingWasLiveBeforeDetach' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'sessionOwnerSurvivedMapDetach' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'mapBindingGenerationAdvanced' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'mapReAddCallbackObserved' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'loginAI->loginCallbackCalls == 2' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'player->SetMapBindingGeneration(0);' <<<"$map_player_remove_block" ||
   ! grep -Fq 'player->ResetMap();' <<<"$map_player_remove_block" ||
   ! grep -Fq 'player->SetMapBindingGeneration(NextCoreRuntimeIdentityGeneration());' <<<"$map_player_add_block" ||
   ! grep -Fq 'player->AddToWorld();' <<<"$map_player_add_block"; then
    echo "::error::Session-owned PlayerAI must survive real Map detach/re-add while the same Player receives a fresh Map binding and a second login callback."
    exit 1
fi
echo "[CoreBoundary] PASS: same-Player Map detach/re-add preserves Session AI ownership and advances Map binding identity."


# DB-backed Session-owned AI login is asynchronous. Queue initialization failure
# must propagate to PlayerBotMgr's existing failure/retirement path.
session_login_block="$(sed -n '/^bool WorldSession::LoginPlayer(/,/^}/p' "$character_handler_source")"
playerbot_login_block="$(sed -n '/^bool PlayerBotAI::OnSessionLoaded(/,/^}/p' "$playerbot_ai_source")"
partybot_login_block="$(sed -n '/^bool PartyBotAI::OnSessionLoaded(/,/^}/p' "$partybot_ai_source")"
manager_login_block="$(sed -n '/if (iter->second->ai->OnSessionLoaded(/,/^[[:space:]]*++iter;/p' "$playerbot_mgr_source")"
if ! grep -Fq 'bool LoginPlayer(ObjectGuid playerGuid);' "$world_session_header" ||
   ! grep -Fq 'bool WorldSession::LoginPlayer(ObjectGuid loginPlayerGuid)' <<<"$session_login_block" ||
   ! grep -Fq 'if (!holder->Initialize())' <<<"$session_login_block" ||
   ! grep -Fq 'return false;' <<<"$session_login_block" ||
   ! grep -Fq 'm_playerLoading = true;' <<<"$session_login_block" ||
   ! grep -Fq 'DelayQueryHolderUnsafe(' <<<"$session_login_block" ||
   ! grep -Fq 'return true;' <<<"$session_login_block" ||
   ! grep -Fq 'return sess->LoginPlayer(entry->playerGUID);' <<<"$playerbot_login_block" ||
   ! grep -Fq 'return sess->LoginPlayer(entry->playerGUID);' <<<"$partybot_login_block" ||
   ! grep -Fq 'else' <<<"$manager_login_block" ||
   ! grep -Fq 'DeleteBot(iter);' <<<"$manager_login_block"; then
    echo "::error::Failed DB login-query initialization must reach PlayerBotMgr's existing cleanup path."
    exit 1
fi
echo "[CoreBoundary] PASS: DB-backed Session-owned login initialization failure propagates through both AI adapters to manager cleanup."

# Spell remains a generic Core event publisher. Bot correlation/policy belongs
# to the optional MapRuntimeObserver host adapter, never Spell::prepare/finish.
spell_prepare_block="$(sed -n '/^SpellCastResult Spell::prepare(Aura\* triggeredByAura/,/^    m_delayed =/p' "$spell_source")"
if ! grep -Fq '#include "MapRuntimeObserver.h"' "$spell_source" ||
   ! grep -Fq 'PlayerSpellPreparingObservation observation;' <<<"$spell_prepare_block" ||
   ! grep -Fq 'observation.spellRuntimeId = GetRuntimeIdentityGeneration();' <<<"$spell_prepare_block" ||
   ! grep -Fq 'observation.actorGuid = player->GetObjectGuid().GetRawValue();' <<<"$spell_prepare_block" ||
   ! grep -Fq 'observation.mapLifetimeGeneration = map->GetLifetimeGeneration();' <<<"$spell_prepare_block" ||
   ! grep -Fq 'NotifyPlayerSpellPreparing(observation);' <<<"$spell_prepare_block" ||
   ! grep -Fq 'virtual void OnPlayerSpellPreparing(PlayerSpellPreparingObservation const&)' "$map_runtime_observer_header" ||
   ! grep -Fq 'NotifyPlayerSpellFinished(observation);' "$spell_source" ||
   grep -Eq 'PartyBotAI|PlayerBotAI|PlayerBotMgr|PlayerBotEntry|CombatBotBaseAI|PartyCoordinator|PartyBotEngine|PartySnapshotBuilder' "$spell_source"; then
    echo "::error::Core Spell must publish detached generic spell observations and remain free of Bot policy/types."
    exit 1
fi
echo "[CoreBoundary] PASS: Spell prepare/finish publish detached generic observations; Bot correlation remains outside Spell.cpp."

# Spell correlation state is a Host-only value store, not Observer routing state.
partybot_spell_action_observer_source="$ROOT/src/game/PlayerBots/PartyBotSpellActionObserver.cpp"
party_spell_prepare_block="$(sed -n '/^    void OnPlayerSpellPreparing(/,/^    void OnPlayerSpellFinished(/p' "$partybot_spell_action_observer_source")"
party_spell_terminal_block="$(sed -n '/^    void OnPlayerSpellFinished(/,/^};/p' "$partybot_spell_action_observer_source")"
party_spell_remove_block="$(sed -n '/^    void OnPlayerRemovingFromMap(/,/^    void OnPointMovementFinished(/p' "$partybot_map_observer_source")"
party_spell_destroy_block="$(sed -n '/^    void OnMapDestroying(/,/^private:/p' "$partybot_map_observer_source")"
if ! grep -Fq 'PlayerSpellPreparingObservation const& observation' <<<"$party_spell_prepare_block" ||
   ! grep -Fq 'map->GetLifetimeGeneration() != observation.mapLifetimeGeneration' <<<"$party_spell_prepare_block" ||
   ! grep -Fq 'dynamic_cast<PartyBotAI*>(player->AI())' <<<"$party_spell_prepare_block" ||
   ! grep -Fq 'partyBotAI->OnSpellCastPreparing(' <<<"$party_spell_prepare_block" ||
   ! grep -Fq 'PartyBotEngine::RecordPartyBotSpellActionCorrelation(' <<<"$party_spell_prepare_block" ||
   grep -Fq 'ResolvePartyBotAIForObserver(player)' <<<"$party_spell_prepare_block" ||
   grep -Eq 'CastSpell|DoCastSpell|AttackStart|CoreCommandRuntime' <<<"$party_spell_prepare_block" ||
   ! grep -Fq 'PartyBotHost::TakePartyBotSpellActionCorrelationValue(' <<<"$party_spell_terminal_block" ||
   ! grep -Fq 'ResolvePartyBotAIForObserver(player)' <<<"$party_spell_terminal_block" ||
   ! grep -Fq 'RetirePartyBotSpellActionCorrelationsOnPlayerRemoval(' <<<"$party_spell_remove_block" ||
   ! grep -Fq 'RetirePartyBotSpellActionCorrelationsOnMapDestroying(' <<<"$party_spell_destroy_block" ||
   grep -Eq 'm_spellCorrelations|m_detachedSpellCorrelations|m_spellCorrelationMutex|RecordSpellCorrelation|CopySpellCorrelation|RetireSpellCorrelation' "$partybot_map_observer_source" ||
   ! grep -Fq 'std::map<CoreRuntime::SpellRuntimeId' "$party_spell_correlation_store_source" ||
   ! grep -Fq 'std::set<CoreRuntime::SpellRuntimeId> m_detachedSpellCorrelations' "$party_spell_correlation_store_source" ||
   ! grep -Fq 'currentSpellRuntimeIds.begin()' "$party_spell_correlation_store_source" ||
   ! grep -Fq 'currentSpellRuntimeIds.end()' "$party_spell_correlation_store_source" ||
   ! grep -Fq 'm_detachedSpellCorrelations.insert(it->first)' "$party_spell_correlation_store_source" ||
   ! grep -Fq 'bool CopyPartyBotSpellActionCorrelationValue(' "$party_spell_correlation_store_header" ||
   grep -Eq '(Player|Unit|Group|Map|Spell|Aura)[[:space:]]*\*' "$party_spell_correlation_store_header" ||
   ! grep -Fq 'TestPlayerRemovalPreservesOnlyLiveRootSpellAndMapDestroyKeepsDetached();' "$party_spell_correlation_store_test" ||
   ! grep -Fq 'TestRecordClearsDetachedMarkerAndRetireRequiresExactOwnerBinding();' "$party_spell_correlation_store_test" ||
   [[ "$(grep -Fc 'PlayerBots/PartyBotSpellActionCorrelationStore.cpp' "$ROOT/src/game/CMakeLists.txt" || true)" != "1" ]] ||
   ! grep -Fq 'PartyBotSpellActionCorrelationStore.cpp' "$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"; then
    echo "::error::Spell correlation must live in a pointer-free Host store with exact detach/Map-destroy lifecycle and pure regression coverage."
    exit 1
fi
echo "[CoreBoundary] PASS: Spell correlation storage/lifecycle is isolated from MapObserver and covered by pure Host-store tests."

simulator_runner="$ROOT/tools/partybot-simulator/run-ci.sh"
simulator_workflow="$ROOT/.github/workflows/partybot-core-build.yml"
if ! grep -Fq '*cmakelists.txt|*.cmake|*.cmake.in|.github/*|tools/*|*.yml|*.yaml|*.toml|*.ini)' "$simulator_workflow"; then
    echo "::error::CMake, workflow and tooling changes must be classified as code and trigger ARM64 validation."
    exit 1
fi

if ! grep -Fq "option(BUILD_PARTYBOT_CORE_SIMULATOR" "$game_cmake" ||
   ! grep -A1 -F "option(BUILD_PARTYBOT_CORE_SIMULATOR" "$game_cmake" | grep -Fq "OFF"; then
    echo "::error::Core simulator build option must default OFF for production builds."
    exit 1
fi
game_source_block="$(sed -n '/^set (game_SRCS/,/^)/p' "$game_cmake")"
simulator_source_block="$(sed -n '/^  add_library(partybot_simulator STATIC/,/^  set_target_properties(partybot_simulator PROPERTIES FOLDER "Test Hosts")/p' "$game_cmake")"
for simulator_source in \
    CoreCombatSimulator.cpp \
    AuraScriptProcSimulator.cpp \
    NaturalMeleeDamageSimulator.cpp \
    NaturalSpellDamageSimulator.cpp \
    NaturalPeriodicDamageSimulator.cpp \
    ScriptMgrSimulatorAccess.cpp; do
    source_path="PlayerBots/Engine/$simulator_source"
    source_count="$(grep -Fc "$source_path" "$game_cmake" || true)"
    if [[ "$source_count" != "1" ]] ||
       ! grep -Fq "$source_path" <<<"$simulator_source_block" ||
       grep -Fq "$source_path" <<<"$game_source_block"; then
        echo "::error::$source_path must belong only to the opt-in partybot_simulator target, never game_SRCS."
        exit 1
    fi
done
if ! grep -Fq "add_library(partybot_simulator STATIC" <<<"$simulator_source_block" ||
   ! grep -Fq "target_link_libraries(partybot_simulator PUBLIC game)" <<<"$simulator_source_block" ||
   grep -Fq "target_compile_definitions(game" "$game_cmake"; then
    echo "::error::Simulator fixtures must be a separate support library; the production game target must remain simulator-free."
    exit 1
fi
simulator_support_link_line="$(grep -nF 'target_link_libraries(${PARTYBOT_SIMULATOR_EXECUTABLE_NAME} partybot_simulator)' "$mangosd_cmake" | cut -d: -f1 || true)"
simulator_game_link_line="$(grep -nF 'configure_mangosd_target(${PARTYBOT_SIMULATOR_EXECUTABLE_NAME} game)' "$mangosd_cmake" | cut -d: -f1 || true)"
if ! grep -Fq "set(PARTYBOT_SIMULATOR_EXECUTABLE_NAME mangosd-simulator)" "$mangosd_cmake" ||
   [[ -z "$simulator_support_link_line" || -z "$simulator_game_link_line" ]] ||
   (( simulator_support_link_line >= simulator_game_link_line )) ||
   ! grep -Fq "PRIVATE PARTYBOT_CORE_SIMULATOR=1" "$mangosd_cmake"; then
    echo "::error::mangosd-simulator must link partybot_simulator before the ordinary game/scripts/shared/framework chain and own the simulator compile definition."
    exit 1
fi
production_mangosd_block="$(sed -n '/# The installed production daemon/,/# Trusted CI opts/p' "$mangosd_cmake")"
if grep -q "PARTYBOT_CORE_SIMULATOR" <<<"$production_mangosd_block"; then
    echo "::error::The installed production mangosd target must not receive simulator compile definitions."
    exit 1
fi
if grep -q "ExchangeScript" "$script_mgr_header" "$script_mgr_source" ||
   ! grep -Fq "ExchangeScriptForSimulator(uint32 scriptId, Script* replacement)" "$simulator_access_header" ||
   ! grep -Fq "Script* ExchangeScriptForSimulator(uint32 scriptId, Script* replacement)" "$simulator_access_source" ||
   ! grep -Fq "ExchangeScriptForSimulator(" "$ROOT/src/game/PlayerBots/Engine/AuraScriptProcSimulator.cpp" ||
   ! grep -Fq "ScriptMgrSimulatorAccess.cpp" <<<"$simulator_source_block"; then
    echo "::error::ScriptMgr slot mutation must be implemented only by simulator-owned support code, not the generic ScriptMgr API."
    exit 1
fi
if grep -Eq "GetFollowDistance|GetFollowAngle" "$targeted_movement_header" "$core_combat_simulator_source" ||
   grep -Eq "FollowMovementGenerator|MotionMaster|TargetedMovementGenerator|MoveFollow" "$follow_action_header" ||
   grep -Eq "GetFollowFormationOffset|Engine/Formation.h" "$partybot_ai_header" "$partybot_ai_source" ||
   ! grep -Fq "InspectFollowPartyMember" "$follow_action_header" ||
   ! grep -Fq "StartFollowPartyMember" "$follow_action_header" ||
   ! grep -Fq "GetFollowFormationOffset(candidate.formationSlot)" "$follow_action_header" ||
   ! grep -Fq "offset.distance, offset.angle" "$follow_action_header" ||
   ! grep -Fq "std::uint8_t, float, float" "$core_command_runtime_header" ||
   ! grep -Fq "MoveFollow(target, followDistance, followAngle)" "$partybot_ai_source" ||
   ! grep -Fq "CopyPartyBotFollowMovementObservation" "$snapshot_builder_source" ||
   ! grep -Fq "CopyFollowMovementObservation" "$map_observation_capture_source" ||
   grep -Fq '"PlayerBots/PartyBotAI.h"' "$snapshot_builder_source"; then
    echo "::error::Follow policy geometry must stay in Engine; the PartyBot host may only validate live state, forward scalar MoveFollow parameters, and publish value-only observations."
    exit 1
fi
# Scalar command actions must not acquire the borrowed Core object resolver.
command_runtime="$ROOT/src/game/PlayerBots/Engine/CoreCommandRuntime.h"
command_action="$ROOT/src/game/PlayerBots/Engine/CoreCommandAction.h"
decision_context="$ROOT/src/game/PlayerBots/Engine/DecisionContext.h"
engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
party_coordinator_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinator.h"
if grep -nE 'CoreCommandContext|GetCoreCommandContext' "$decision_context" ||
   grep -nE 'CoreCommandCoordinator|class PartyCoordinator[[:space:]]*:[[:space:]]' "$party_coordinator_header"; then
    echo "::error::Legacy CoreCommandContext/CoreCommandCoordinator host facade was reintroduced; command hosts must receive detached value DTOs."
    exit 1
fi

engine_action_observer_block="$(sed -n '/class EngineActionObserver/,/^};/p' "$decision_context")"
partybot_action_observer_decl="$(sed -n '/void OnEngineActionEvent(/,/);/p' "$partybot_ai_header")"
partybot_action_observer_impl="$(sed -n '/void PartyBotAI::OnEngineActionEvent(/,/^}/p' "$partybot_ai_source")"
crowd_control_start_block="$(sed -n '/^bool PartyBotAI::StartCrowdControl(/,/^char const\* PartyBotAI::GetWarriorTauntPreflightRejectionReason/p' "$partybot_ai_source")"
crowd_control_action="$ROOT/src/game/PlayerBots/Engine/MagePolymorphCrowdControlAction.h"
if grep -Eq 'DecisionContext|context[.]|coordinator[.]' <<<"$engine_action_observer_block" ||
   grep -Eq 'DecisionContext|context[.]|coordinator[.]' <<<"$partybot_action_observer_decl" ||
   grep -Eq 'DecisionContext|context[.]|coordinator[.]' <<<"$partybot_action_observer_impl" ||
   ! grep -Fq 'std::uint64_t encounterId = 0;' "$decision_context" ||
   ! grep -Fq 'event.encounterId = executionContext.encounter.encounterId;' "$engine_source" ||
   ! grep -Fq 'm_activeEngineActionEncounterId = event.encounterId;' <<<"$partybot_action_observer_impl" ||
   ! grep -Fq 'if (castResult != SPELL_CAST_OK || !m_pendingCrowdControlSpellBound)' <<<"$crowd_control_start_block" ||
   ! grep -Fq 'context.coordinator.ReleaseReservation(' "$crowd_control_action"; then
    echo "::error::EngineActionObserver must receive only a detached action event; CC success must require exact Core Spell binding so Engine owns synchronous reservation rollback."
    exit 1
fi
echo "[CoreBoundary] PASS: EngineActionObserver receives a self-contained action event only; Core Host has no DecisionContext/Coordinator access and CC reservation rollback remains Engine-owned."
required_party_coordinator_methods=(
    "bool TryReserve("
    "bool HasReservation("
    "std::uint32_t GetReservedAmount("
    "bool ReleaseReservation("
    "void ReleaseThreatAction(ThreatActionId actionId, Guid ownerGuid)"
    "std::uint64_t GetEncounterId() const"
    "std::uint32_t GetEncounterGroupId() const"
    "std::uint32_t GetEncounterMapId() const"
    "std::uint32_t GetEncounterInstanceId() const"
    "bool HasActiveEncounter() const"
    "void InvalidateSnapshot()"
)
if ! grep -Fq 'class PartyCoordinator {' "$party_coordinator_header"; then
    echo "::error::PartyCoordinator must remain a concrete Engine coordinator without a Core-host capability base."
    exit 1
fi
for method in "${required_party_coordinator_methods[@]}"; do
    if ! grep -Fq "$method" "$party_coordinator_header"; then
        echo "::error::PartyCoordinator lost Engine-owned capability: $method"
        exit 1
    fi
done
command_action_files=(
    "$ROOT/src/game/PlayerBots/Engine/FollowPartyMemberAction.h"
    "$ROOT/src/game/PlayerBots/Engine/PriestDirectHealAction.h"
    "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h"
    "$ROOT/src/game/PlayerBots/Engine/MagePolymorphCrowdControlAction.h"
    "$ROOT/src/game/PlayerBots/Engine/TankTauntAction.h"
    "$ROOT/src/game/PlayerBots/Engine/TankLastStandAction.h"
    "$ROOT/src/game/PlayerBots/Engine/TankShieldBlockAction.h"
    "$ROOT/src/game/PlayerBots/Engine/TankShieldWallAction.h"
    "$ROOT/src/game/PlayerBots/Engine/ResurrectGroupMemberAction.h"
    "$ROOT/src/game/PlayerBots/Engine/ClearIdleTargetAction.h"
    "$ROOT/src/game/PlayerBots/Engine/ClearStaleTargetAction.h"
    "$ROOT/src/game/PlayerBots/Engine/SelectHostileTargetAction.h"
    "$ROOT/src/game/PlayerBots/Engine/AttackTargetAction.h"
    "$ROOT/src/game/PlayerBots/Engine/StopAutoAttackAction.h"
    "$ROOT/src/game/PlayerBots/Engine/StopUnattackableTargetAction.h"
    "$ROOT/src/game/PlayerBots/Engine/StopFollowingAction.h"
    "$ROOT/src/game/PlayerBots/Engine/FaceTargetAction.h"
    "$ROOT/src/game/PlayerBots/Engine/StopPointMovementAction.h"
    "$ROOT/src/game/PlayerBots/Engine/StopChaseAction.h"
    "$ROOT/src/game/PlayerBots/Engine/StopStaleChaseAction.h"
    "$ROOT/src/game/PlayerBots/Engine/ChaseTargetAction.h"
    "$ROOT/src/game/PlayerBots/Engine/MoveDistanceAction.h"
    "$ROOT/src/game/PlayerBots/Engine/MovePointAction.h"
    "$ROOT/src/game/PlayerBots/Engine/DismountForCombatAction.h"
    "$ROOT/src/game/PlayerBots/Engine/CancelOwnCastAction.h"
    "$ROOT/src/game/PlayerBots/Engine/AutoResurrectSelfAction.h"
)
if grep -nE '(Player|Unit|Map|Creature|Spell)[[:space:]]*(const[[:space:]]*)?[*&]' "$command_runtime" ||
   grep -n 'DecisionContext' "$command_runtime" ||
   grep -n 'CoreActionResolver' "$command_runtime" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|ResolveUnitContext' "$command_action" ||
   grep -Fq '#include "CoreActionRuntime.h"' "$decision_context" ||
   ! grep -Fq 'CoreCommandRuntime* coreActionRuntime' "$decision_context" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|coreActionResolver' "$decision_context" "$engine_source" ||
   [[ -e "$ROOT/src/game/PlayerBots/Engine/CoreActionRuntime.h" ]] ||
   [[ -e "$ROOT/src/game/PlayerBots/Engine/CoreAction.h" ]] ||
   [[ -e "$ROOT/src/game/PlayerBots/Engine/CoreActionResolver.h" ]] ||

   [[ -e "$ROOT/src/game/PlayerBots/Engine/tests/support/CoreAction.h" ]] ||
   [[ -e "$ROOT/src/game/PlayerBots/Engine/tests/support/CoreActionResolver.h" ]] ||
   grep -nE 'CoreActionResolver|CoreActionResolution|tests/support/CoreAction' "$core_combat_simulator_source" "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp" ||
   grep -Fq '#include "CoreActionRuntime.h"' "$partybot_ai_header" ||
   grep -Fq 'public PartyBotEngine::CoreActionResolver' "$partybot_ai_header" ||
   grep -Fq 'PartyBotAI::ResolveUnitContext' "$partybot_ai_source" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|ResolveUnitContext' "$partybot_ai_header" "$partybot_ai_source" ||
   ! grep -Fq 'public PartyBotEngine::CoreCommandRuntime' "$partybot_ai_header" ||
   ! grep -Fq 'class SimulatorCoreAdapter final : public CoreCommandRuntime' "$core_combat_simulator_source" ||
   ! grep -Fq 'class TestCoreAdapter final : public CoreCommandRuntime' "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp" ||
   ! grep -Fq 'new SimulatorCoreItemUtilityUseAction(map)' "$core_combat_simulator_source" ||
   ! grep -Fq 'class SimulatorCorePlayerPointMoveAction final : public Action' "$core_combat_simulator_source" ||
   ! grep -Fq 'new SimulatorCorePlayerPointMoveAction(' "$core_combat_simulator_source" ||
   ! grep -Fq '            map, enginePointId, movementArrivalTolerance, movementFollowupCandidate' "$core_combat_simulator_source" ||
   grep -Fq '&itemAI, &itemAI);' "$core_combat_simulator_source"; then
    echo "::error::Engine/simulator command boundaries must not reintroduce the retired borrowed Core object resolver."
    exit 1
fi
for action_file in "${command_action_files[@]}"; do
    if ! grep -Fq '#include "CoreCommandAction.h"' "$action_file" ||
       ! grep -Fq 'public CoreCommandAction' "$action_file" ||
       grep -nE 'CoreActionResolution|CoreActionResolver|resolved[.]|#include "[^"]*(Player|Unit|Map|Spell|Creature)[.]h"' "$action_file"; then
        echo "::error::Command-only Engine action leaked Core object resolution or Core gameplay headers: $action_file"
        exit 1
    fi
done
dismount_action="$ROOT/src/game/PlayerBots/Engine/DismountForCombatAction.h"
production_dismount_block="$(sed -n '/PartyBotAI::InspectDismountForCombat(/,/PartyBotEngine::CoreCommandResult PartyBotAI::InspectMovePoint(/p' "$partybot_ai_source")"
dismount_test_adapter_block="$(sed -n '/CoreCommandResult InspectDismountForCombat(/,/CoreCommandResult InspectCancelOwnCast(/p' "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp")"
if ! grep -Fq "InspectDismountForCombat" "$command_runtime" ||
   ! grep -Fq "StartDismountForCombat" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid) const" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid)" "$command_runtime" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$production_dismount_block" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$dismount_test_adapter_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$production_dismount_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$production_dismount_block" ||
   ! grep -Fq "actor->GetSelectionGuid() != expectedTargetGuid" <<<"$production_dismount_block" ||
   ! grep -Fq "actor->GetTargetGuid() != expectedTargetGuid" <<<"$production_dismount_block" ||
   ! grep -Fq "actor->CanAttack(target)" <<<"$production_dismount_block" ||
   ! grep -Fq "actor->GetCurrentSpell(CurrentSpellTypes(spellIndex))" <<<"$production_dismount_block" ||
   ! grep -Fq "observedDismountBotMapId = actorIdentity.botMapId" <<<"$dismount_test_adapter_block" ||
   ! grep -Fq "observedDismountBotInstanceId = actorIdentity.botInstanceId" <<<"$dismount_test_adapter_block" ||
   ! grep -Fq "observedDismountOnline = actorIdentity.online" <<<"$dismount_test_adapter_block" ||
   ! grep -Fq "observedDismountAlive = actorIdentity.alive" <<<"$dismount_test_adapter_block" ||
   grep -Eq 'CoreCommandContext|context\.|HostileSnapshot' <<<"$production_dismount_block" ||
   grep -Eq 'CoreCommandContext|context\.' <<<"$dismount_test_adapter_block" ||
   grep -Eq 'CoreCommandContext|GetCoreCommandContext' "$dismount_action" ||
   ! grep -Fq "InspectDismountForCombat" "$partybot_ai_header" ||
   ! grep -Fq "StartDismountForCombat" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectDismountForCombat" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartDismountForCombat" "$partybot_ai_source" ||
   ! grep -Fq "DismountForCombatAction" "$core_combat_simulator_source" ||
   ! grep -Fq "UnitDismountResult const dismountResult = actor->Unmount()" "$partybot_ai_source" ||
   ! grep -Fq "dismountCommandOnly" "$core_combat_simulator_source" ||
   ! grep -Fq "dismountRaceCommandOnly" "$core_combat_simulator_source" ||
   ! grep -Fq "taxiDismountCommandOnly" "$core_combat_simulator_source" ||
   ! grep -Fq "TestDismountForCombatActionUsesResolverFreeCommand" "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp" ||
   grep -nE 'ObjectGuid|Unmount|CanAttack|GetSelectionGuid|GetTargetGuid|GetCurrentSpell|GetThreatManager|CoreActionResolver|CoreActionResolution' "$dismount_action"; then
    echo "::error::DismountForCombat must be a resolver-free GUID command with owning-Map live preflight and native Unmount/postcondition checks."
    exit 1
fi
cancel_own_cast_action="$ROOT/src/game/PlayerBots/Engine/CancelOwnCastAction.h"
cancel_own_cast_host_block="$(sed -n '/PartyBotAI::InspectCancelOwnCast(/,/PartyBotAI::InspectAutoResurrectSelf(/p' "$partybot_ai_source")"
cancel_own_cast_simulator_block="$(sed -n '/CoreCommandResult InspectCancelOwnCast(/,/CoreCommandResult InspectFaceTarget(/p' "$core_combat_simulator_source")"
cancel_own_cast_identity_block="$(sed -n '/^struct CoreCommandCastIdentity$/,/^};/p' "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h")"
spell_snapshot_types="$ROOT/src/game/PlayerBots/Engine/SpellSnapshotTypes.h"
spell_caster_header="$ROOT/src/game/Objects/SpellCaster.h"
spell_header="$ROOT/src/game/Spells/Spell.h"
if ! grep -Fq "InspectCancelOwnCast" "$command_runtime" ||
   ! grep -Fq "StartCancelOwnCast" "$command_runtime" ||
   ! grep -A2 -F "InspectCancelOwnCast(" "$command_runtime" | grep -Fq "CoreCommandActorIdentity const&, std::uint32_t," ||
   ! grep -A2 -F "InspectCancelOwnCast(" "$command_runtime" | grep -Fq "CoreCommandCastIdentity const&" ||
   ! grep -A2 -F "StartCancelOwnCast(" "$command_runtime" | grep -Fq "CoreCommandActorIdentity const&, std::uint32_t," ||
   ! grep -A2 -F "StartCancelOwnCast(" "$command_runtime" | grep -Fq "CoreCommandCastIdentity const&" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandCastIdentity const& castIdentity" "$partybot_ai_header" ||
   ! grep -Fq "std::uint32_t spellId" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$cancel_own_cast_host_block" ||
   ! grep -Fq "CoreCommandCastIdentity const& castIdentity" <<<"$cancel_own_cast_host_block" ||
   ! grep -Fq "std::uint32_t spellId" <<<"$cancel_own_cast_host_block" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$cancel_own_cast_simulator_block" ||
   ! grep -Fq "CoreCommandCastIdentity const& castIdentity" <<<"$cancel_own_cast_simulator_block" ||
   ! grep -Fq "std::uint32_t spellId" <<<"$cancel_own_cast_simulator_block" ||
   grep -Eq 'CoreCommandContext|context\.' <<<"$cancel_own_cast_host_block" ||
   grep -Eq 'CoreCommandContext|context\.' <<<"$cancel_own_cast_simulator_block" ||
   ! grep -Fq "GetCoreCommandActorIdentity()" "$cancel_own_cast_action" ||
   ! grep -Fq "GetCoreCommandCastIdentity()" "$cancel_own_cast_action" ||
   grep -Eq 'CoreCommandContext|GetCoreCommandContext' "$cancel_own_cast_action" ||
   ! grep -Fq "identity.spellId = bot.currentSpellId" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h" ||
   ! grep -Fq "identity.actionId = bot.currentSpellActionId" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h" ||
   ! grep -Fq "identity.encounterId = bot.currentSpellEncounterId" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h" ||
   ! grep -Fq "identity.spellTargetGuid = bot.currentSpellTargetGuid" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h" ||
   ! grep -Fq "identity.traceTargetGuid = bot.currentSpellTraceTargetGuid" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h" ||
   ! grep -Fq "std::uint32_t spellId = 0" <<<"$cancel_own_cast_identity_block" ||
   ! grep -Fq "ActionId actionId = 0" <<<"$cancel_own_cast_identity_block" ||
   ! grep -Fq "std::uint64_t encounterId = 0" <<<"$cancel_own_cast_identity_block" ||
   ! grep -Fq "Guid spellTargetGuid = 0" <<<"$cancel_own_cast_identity_block" ||
   ! grep -Fq "Guid traceTargetGuid = 0" <<<"$cancel_own_cast_identity_block" ||
   ! grep -Fq "std::uint8_t spellType = 0xff" <<<"$cancel_own_cast_identity_block" ||
   ! grep -Fq "std::uint32_t spellState = 0" <<<"$cancel_own_cast_identity_block" ||
   ! grep -Fq "bool engineAction = false" <<<"$cancel_own_cast_identity_block" ||
   ! grep -Fq "spellId != castIdentity.spellId" <<<"$cancel_own_cast_host_block" ||
   ! grep -Fq "spellId != castIdentity.spellId" <<<"$cancel_own_cast_simulator_block" ||
   ! grep -Fq "actor->GetMapId() != actorIdentity.mapId" <<<"$cancel_own_cast_host_block" ||
   ! grep -Fq "actor->GetInstanceId() != actorIdentity.instanceId" <<<"$cancel_own_cast_host_block" ||
   ! grep -Fq "actor->GetMapId() != actorIdentity.mapId" <<<"$cancel_own_cast_simulator_block" ||
   ! grep -Fq "actor->GetInstanceId() != actorIdentity.instanceId" <<<"$cancel_own_cast_simulator_block" ||
   ! grep -Fq "correlation.actionId != castIdentity.actionId" <<<"$cancel_own_cast_host_block" ||
   ! grep -Fq "correlation.encounterId != castIdentity.encounterId" <<<"$cancel_own_cast_host_block" ||
   ! grep -Fq "correlation.targetGuid != castIdentity.traceTargetGuid" <<<"$cancel_own_cast_host_block" ||
   ! grep -Fq "castIdentity.spellTargetGuid" <<<"$cancel_own_cast_host_block" ||
   ! grep -Fq "correlation.actionId != castIdentity.actionId" <<<"$cancel_own_cast_simulator_block" ||
   ! grep -Fq "correlation.encounterId != castIdentity.encounterId" <<<"$cancel_own_cast_simulator_block" ||
   ! grep -Fq "correlation.targetGuid != castIdentity.traceTargetGuid" <<<"$cancel_own_cast_simulator_block" ||
   ! grep -Fq "castIdentity.spellTargetGuid" <<<"$cancel_own_cast_simulator_block" ||
   ! grep -Fq "static_assert(std::is_standard_layout<CoreCommandCastIdentity>" "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp" ||
   ! grep -Fq "InspectCancelOwnCast" "$partybot_ai_header" ||
   ! grep -Fq "StartCancelOwnCast" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectCancelOwnCast" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartCancelOwnCast" "$partybot_ai_source" ||
   ! grep -Fq "InspectCancelOwnCast" "$core_combat_simulator_source" ||
   ! grep -Fq "StartCancelOwnCast" "$core_combat_simulator_source" ||
   ! grep -Fq "actor->InterruptSpell(spellType, true)" "$partybot_ai_source" ||
   ! grep -Fq "actor->InterruptSpell(spellType, true)" "$core_combat_simulator_source" ||
   ! grep -Fq 'Generic = 1' "$spell_snapshot_types" ||
   ! grep -Fq 'Channeled = 3' "$spell_snapshot_types" ||
   ! grep -Fq 'Preparing = 1' "$spell_snapshot_types" ||
   ! grep -Fq 'Casting = 2' "$spell_snapshot_types" ||
   ! grep -Fq 'Delayed = 5' "$spell_snapshot_types" ||
   ! grep -Eq 'CURRENT_GENERIC_SPELL[[:space:]]*=[[:space:]]*1' "$spell_caster_header" ||
   ! grep -Eq 'CURRENT_CHANNELED_SPELL[[:space:]]*=[[:space:]]*3' "$spell_caster_header" ||
   ! grep -Eq 'SPELL_STATE_PREPARING[[:space:]]*=[[:space:]]*1' "$spell_header" ||
   ! grep -Eq 'SPELL_STATE_CASTING[[:space:]]*=[[:space:]]*2' "$spell_header" ||
   ! grep -Eq 'SPELL_STATE_DELAYED[[:space:]]*=[[:space:]]*5' "$spell_header" ||
   ! grep -Fq "TestCancelOwnCastActionUsesResolverFreeCommand" "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp" ||
   ! grep -Fq "cancelCommandOnly" "$core_combat_simulator_source" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|SpellRuntimeId|GetCurrentSpell|InterruptSpell|(^|[^[:alnum:]_])(Player|Unit|Map|Creature|Spell)[[:space:]]*(const[[:space:]]*)?[*&]|#include "[^"]*(Player|Unit|Map|Creature|Spell)[.]h"' "$cancel_own_cast_action"; then
    echo "::error::CancelOwnCast must use detached actor/cast values; Core owns live Spell identity, canonical interruption and exact correlation checks."
    exit 1
fi
auto_resurrect_self_action="$ROOT/src/game/PlayerBots/Engine/AutoResurrectSelfAction.h"
resurrection_policy="$ROOT/src/game/PlayerBots/Engine/ResurrectionPolicy.h"
decision_context="$ROOT/src/game/PlayerBots/Engine/DecisionContext.h"
resurrection_identity_block="$(sed -n '/^struct CoreCommandResurrectionIdentity/,/^};/p' "$decision_context")"
resurrection_identity_getter="$(sed -n '/CoreCommandResurrectionIdentity GetCoreCommandResurrectionIdentity()/,/^    }/p' "$decision_context")"
auto_resurrect_inspect_block="$(sed -n '/PartyBotAI::InspectAutoResurrectSelf(/,/^}/p' "$partybot_ai_source")"
auto_resurrect_start_block="$(sed -n '/PartyBotAI::StartAutoResurrectSelf(/,/^}/p' "$partybot_ai_source")"
if ! grep -Fq "InspectAutoResurrectSelf(CoreCommandResurrectionIdentity const&)" "$command_runtime" ||
   ! grep -Fq "StartAutoResurrectSelf(CoreCommandResurrectionIdentity const&)" "$command_runtime" ||
   ! grep -Fq "PartyBotEngine::CoreCommandResurrectionIdentity const& identity" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandResurrectionIdentity const& identity" <<<"$auto_resurrect_inspect_block" ||
   ! grep -Fq "CoreCommandResurrectionIdentity const& identity" <<<"$auto_resurrect_start_block" ||
   ! grep -Fq "CoreCommandActorIdentity actor;" <<<"$resurrection_identity_block" ||
   ! grep -Fq "std::uint32_t groupId = 0;" <<<"$resurrection_identity_block" ||
   ! grep -Fq "std::uint64_t groupLifetimeGeneration = 0;" <<<"$resurrection_identity_block" ||
   ! grep -Fq "bool releasedGhost = false;" <<<"$resurrection_identity_block" ||
   ! grep -Fq "identity.actor = GetCoreCommandActorIdentity();" <<<"$resurrection_identity_getter" ||
   ! grep -Fq "snapshot.groupIdentity.IsValid()" <<<"$resurrection_identity_getter" ||
   ! grep -Fq "snapshot.groupIdentity.coreGroupId == snapshot.groupId" <<<"$resurrection_identity_getter" ||
   ! grep -Fq "identity.groupLifetimeGeneration = snapshot.groupIdentity.generation;" <<<"$resurrection_identity_getter" ||
   ! grep -Fq "identity.releasedGhost" <<<"$resurrection_identity_getter" ||
   ! grep -Fq "GetCoreCommandResurrectionIdentity()" "$auto_resurrect_self_action" ||
   grep -nE 'CoreCommandContext|GetCoreCommandContext' "$auto_resurrect_self_action" ||
   ! grep -Fq "actor->GetDeathState()" <<<"$auto_resurrect_inspect_block" ||
   ! grep -Fq "group->GetLifetimeGeneration()" <<<"$auto_resurrect_inspect_block" ||
   ! grep -Fq "group->IsMember(actor->GetObjectGuid())" <<<"$auto_resurrect_inspect_block" ||
   ! grep -Fq "actor->ResurrectPlayer(0.5f)" <<<"$auto_resurrect_start_block" ||
   ! grep -Fq "actor->SpawnCorpseBones()" <<<"$auto_resurrect_start_block" ||
   ! grep -Fq "TestAutoResurrectSelfActionUsesResolverFreeCommand" "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp" ||
   grep -nE 'CopyCurrentComplete|GroupRosterRegistry|GroupRaidObservationRegistry|ShouldAutoResurrectSelf|PartySnapshot|PartyMemberSnapshot|CoreCommandContext|context\.' <<<"$auto_resurrect_inspect_block" ||
   grep -nE 'GroupReference|getFirstMember|getSource|IsWithinDistInMap|CoreActionResolver|CoreActionResolution|ResolveUnitContext|(^|[^[:alnum:]_])(Player|Unit|Map|Creature|Spell)[[:space:]]*(const[[:space:]]*)?[*&]|#include "[^"]*(Player|Unit|Map|Creature|Spell|Group)[.]h"' "$auto_resurrect_self_action"; then
    echo "::error::AutoResurrectSelf must pass only detached actor/Group-lifetime/death-state values; Engine owns complete Group/Raid corpse eligibility and the owning-Map host validates only local Core state."
    exit 1
fi
if grep -Fq "for (PartyMemberSnapshot const& member : snapshot.members)" "$resurrection_policy" ||
   ! grep -Fq "snapshot.groupRaidObservation" "$resurrection_policy" ||
   ! grep -Fq "ObservationCompleteness::Complete" "$resurrection_policy" ||
   ! grep -Fq "MemberFieldCombat" "$resurrection_policy" ||
   ! grep -Fq "MemberFieldHealerIdentity" "$resurrection_policy" ||
   ! grep -Fq "MemberFieldPosition" "$resurrection_policy"; then
    echo "::error::Corpse resurrection policy must remain Engine-owned and use complete Group/Raid observations, failing closed on missing fields."
    exit 1
fi

group_resurrection_action="$ROOT/src/game/PlayerBots/Engine/ResurrectGroupMemberAction.h"
group_resurrection_dto="$(sed -n '/^struct CoreCommandGroupResurrectionIdentity/,/^};/p' "$decision_context")"
group_resurrection_getter="$(sed -n '/CoreCommandGroupResurrectionIdentity GetCoreCommandGroupResurrectionIdentity(/,/^    }/p' "$decision_context")"
group_resurrection_host_block="$(sed -n '/bool PartyBotAI::CanResurrectGroupMember(/,/PartyBotEngine::ThreatImpactEstimate PartyBotAI::EstimateDirectHealThreatImpact(/p' "$partybot_ai_source")"
group_resurrection_test="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
if ! grep -Fq "CanResurrectGroupMember(" "$command_runtime" ||
   ! grep -Fq "StartGroupResurrection(" "$command_runtime" ||
   ! grep -Fq "CoreCommandGroupResurrectionIdentity const&" "$command_runtime" ||
   ! grep -Fq "PartyBotEngine::CoreCommandGroupResurrectionIdentity const& identity" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandGroupResurrectionIdentity const& identity" <<<"$group_resurrection_host_block" ||
   ! grep -Fq "CoreCommandActorIdentity actor;" <<<"$group_resurrection_dto" ||
   ! grep -Fq "CoreCommandGroupMemberIdentity target;" <<<"$group_resurrection_dto" ||
   ! grep -Fq "std::uint64_t groupLifetimeGeneration = 0;" <<<"$group_resurrection_dto" ||
   ! grep -Fq "GetCoreCommandGroupMemberIdentity(targetGuid)" <<<"$group_resurrection_getter" ||
   ! grep -Fq "snapshot.groupIdentity.coreGroupId == snapshot.groupId" <<<"$group_resurrection_getter" ||
   ! grep -Fq "identity.groupLifetimeGeneration = snapshot.groupIdentity.generation" <<<"$group_resurrection_getter" ||
   ! grep -Fq "GetCoreCommandGroupResurrectionIdentity(candidate.targetGuid)" "$group_resurrection_action" ||
   grep -nE 'CoreCommandContext|GetCoreCommandContext|Player[[:space:]]*[*&]|Unit[[:space:]]*[*&]|Map[[:space:]]*[*&]|Group[[:space:]]*[*&]|CastSpell|GetMap|CanAttack' "$group_resurrection_action" ||
   ! grep -Fq "context.coordinator.TryReserve(reservation, context.nowMs)" "$group_resurrection_action" ||
   ! grep -Fq "context.coordinator.ReleaseReservation(" "$group_resurrection_action" ||
   ! grep -Fq "context.coordinator.InvalidateSnapshot()" "$group_resurrection_action" ||
   ! grep -Fq "target->GetDeathState() != CORPSE" <<<"$group_resurrection_host_block" ||
   ! grep -Fq "group->GetLifetimeGeneration() != identity.groupLifetimeGeneration" <<<"$group_resurrection_host_block" ||
   ! grep -Fq "group->IsMember(actor->GetObjectGuid())" <<<"$group_resurrection_host_block" ||
   ! grep -Fq "group->IsMember(target->GetObjectGuid())" <<<"$group_resurrection_host_block" ||
   ! grep -Fq "me->CastSpell(target, m_resurrectionSpell, false)" <<<"$group_resurrection_host_block" ||
   grep -nE 'CoreCommandContext|context\.|TryReserve|HasReservation|ReleaseReservation|InvalidateSnapshot' <<<"$group_resurrection_host_block" ||
   ! grep -Fq "synchronous Core cast rejection rolls back only this Bot's reservation" "$group_resurrection_test" ||
   ! grep -Fq "observedResurrectionGroupGeneration" "$group_resurrection_test"; then
    echo "::error::Group resurrection must send only detached actor/target/Group-lifetime values; Engine owns reservation acquire/rollback and the real Spell terminal releases the held row."
    exit 1
fi
echo "[CoreBoundary] PASS: Group resurrection uses detached values; Engine owns corpse reservation arbitration/rollback and the Map host only validates live Core state and dispatches CastSpell."

select_target_action="$ROOT/src/game/PlayerBots/Engine/SelectHostileTargetAction.h"
if ! grep -Fq "GetSelectHostileTargetPreflightRejectionReason" "$command_runtime" ||
   ! grep -Fq "StartSelectHostileTarget" "$command_runtime" ||
   ! grep -Fq "GetSelectHostileTargetPreflightRejectionReason" "$partybot_ai_source" ||
   ! grep -Fq "StartSelectHostileTarget" "$partybot_ai_source"; then
    echo "::error::SelectHostileTarget must use a GUID-only host preflight/command implementation."
    exit 1
fi
if grep -nE 'IsLiveCrowdControlProtected|CanAttack|SetSelectionGuid|GetSelectionGuid|GetTargetGuid' "$select_target_action"; then
    echo "::error::SelectHostileTarget Engine action must not read or mutate live Core selection/target state."
    exit 1
fi

# This command needs only a detached actor/Map identity value, never a party snapshot.
actor_identity_block="$(sed -n '/struct CoreCommandActorIdentity/,/^};/p' "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h")"
decision_context_identity_getter="$(sed -n '/CoreCommandActorIdentity GetCoreCommandActorIdentity()/,/^    }/p' "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h")"
production_select_host_block="$(sed -n '/PartyBotAI::GetSelectHostileTargetPreflightRejectionReason(/,/PartyBotAI::InspectAttackTarget(/p' "$partybot_ai_source")"
simulator_select_host_block="$(sed -n '/GetSelectHostileTargetPreflightRejectionReason(/,/CoreCommandResult InspectAttackTarget(/p' "$core_combat_simulator_source")"
if ! grep -Fq "std::uint32_t botMapId = 0;" <<<"$actor_identity_block" ||
   ! grep -Fq "std::uint32_t botInstanceId = 0;" <<<"$actor_identity_block" ||
   ! grep -Fq "bot.mapId" <<<"$decision_context_identity_getter" ||
   ! grep -Fq "bot.instanceId" <<<"$decision_context_identity_getter" ||
   ! grep -Fq "CoreCommandActorIdentity const&" "$command_runtime" ||
   ! grep -Fq "GetCoreCommandActorIdentity()" "$select_target_action" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const&" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$simulator_select_host_block" ||
   grep -Fq "PartySnapshot" <<<"$actor_identity_block" ||
   grep -Fq "PartyMemberSnapshot" <<<"$actor_identity_block" ||
   grep -Fq "CoreCommandContext" <<<"$production_select_host_block" ||
   grep -Fq "CoreCommandContext" <<<"$simulator_select_host_block" ||
   grep -Fq "context.snapshot" <<<"$production_select_host_block" ||
   grep -Fq "context.bot" <<<"$production_select_host_block" ||
   grep -Fq "context.snapshot" <<<"$simulator_select_host_block" ||
   grep -Fq "context.bot" <<<"$simulator_select_host_block" ||
   ! grep -Fq "actor.botMapId != actor.mapId" <<<"$production_select_host_block" ||
   ! grep -Fq "actor.botInstanceId != actor.instanceId" <<<"$production_select_host_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$simulator_select_host_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$simulator_select_host_block"; then
    echo "::error::SelectHostileTarget must use only detached actor/Map identity."
    exit 1
fi
# ClearIdleTarget host commands must carry only actor identity plus expected selection GUID.
production_clear_idle_host_block="$(sed -n '/PartyBotAI::GetClearIdleTargetPreflightRejectionReason(/,/PartyBotAI::InspectClearStaleTarget(/p' "$partybot_ai_source")"
if ! grep -Fq "CoreCommandActorIdentity const&" "$command_runtime" ||
   ! grep -Fq "GetCoreCommandActorIdentity()" "$ROOT/src/game/PlayerBots/Engine/ClearIdleTargetAction.h" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const&" "$partybot_ai_header" ||
   grep -Fq "CoreCommandContext" <<<"$production_clear_idle_host_block" ||
   grep -Fq "context.snapshot" <<<"$production_clear_idle_host_block" ||
   grep -Fq "context.bot" <<<"$production_clear_idle_host_block" ||
   ! grep -Fq "actor.botMapId != actor.mapId" <<<"$production_clear_idle_host_block" ||
   ! grep -Fq "actor.botInstanceId != actor.instanceId" <<<"$production_clear_idle_host_block"; then
    echo "::error::ClearIdleTarget must use only detached actor identity and expected selection GUID."
    exit 1
fi
# Require a separately named real-host fixture for stale-identity, race, combat
# and active-Spell vetoes. The older combined action fixture is not a substitute.
clear_idle_host_fixture="$(sed -n '/^bool RunEngineCoreClearIdleTargetHostSmokeTest(Map& map)/,/^bool RunEngineCoreSelectHostileTargetSmokeTest(Map& map)/p' "$core_combat_simulator_source")"
for required in \
    "PartyBotAI host(" \
    "CoreCommandActorIdentity actor;" \
    "GetClearIdleTargetPreflightRejectionReason" \
    "StartClearIdleTarget" \
    "clear_idle_target_actor_context_invalid" \
    "clear_idle_target_snapshot_context_invalid" \
    "clear_idle_target_live_selection_mismatch" \
    "clear_idle_target_player_not_idle" \
    "clear_idle_target_spell_in_progress" \
    "wrongActorNoSideEffect" \
    "wrongMapNoSideEffect" \
    "wrongInstanceNoSideEffect" \
    "wrongBotMapNoSideEffect" \
    "wrongBotInstanceNoSideEffect" \
    "selectionDriftNoSideEffect" \
    "combatNoSideEffect" \
    "castNoSideEffect" \
    "ClearIdleTarget host fixture:"; do
    if [[ "$clear_idle_host_fixture" != *"$required"* ]]; then
        echo "::error::ClearIdleTarget live-host fixture is missing $required."
        exit 1
    fi
done
if ! grep -Fq "RunEngineCoreClearIdleTargetHostSmokeTest(*map)" "$core_combat_simulator_source" ||
   ! grep -Fq "clearIdleTargetHostPassed" "$core_combat_simulator_source"; then
    echo "::error::ClearIdleTarget live-host fixture must be required by the aggregate simulator matrix."
    exit 1
fi
for runner_required in \
    "wrongBotMap=1" "wrongBotMapNoSideEffect=1" \
    "wrongBotInstance=1" "wrongBotInstanceNoSideEffect=1" \
    "[PartyBotSimulator] PASS: ClearIdleTarget used the real PartyBotAI owning-Map host to clear a missing idle selection, and rejected wrong actor/snapshot Map/Instance/Bot-member Map/Instance, live selection drift, combat and an active Core Spell without side effects." \
    "[PartyBotSimulator] StopFollowingAction:" "staleTargetRejected=1" "pointMovementPreserved=1"; do
    if ! grep -Fq "$runner_required" "$simulator_runner"; then
        echo "::error::Trusted simulator runner is missing the matching Core fixture assertion $runner_required."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: ClearIdleTarget has a separately gated real-host fixture for actor/Map/instance identity, selection drift, combat and active-Spell no-side-effect rejection."
stop_auto_attack_action="$ROOT/src/game/PlayerBots/Engine/StopAutoAttackAction.h"
production_stop_auto_attack_block="$(sed -n '/PartyBotAI::InspectStopAutoAttack(/,/PartyBotEngine::CoreCommandResult PartyBotAI::InspectStopUnattackableTarget(/p' "$partybot_ai_source")"
simulator_stop_auto_attack_block="$(sed -n '/CoreCommandResult InspectStopAutoAttack(/,/CoreCommandResult InspectStopUnattackableTarget(/p' "$core_combat_simulator_source")"
stop_auto_attack_test_adapter_block="$(sed -n '/CoreCommandResult InspectStopAutoAttack(/,/CoreCommandResult InspectStopUnattackableTarget(/p' "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp")"
if ! grep -Fq "InspectStopAutoAttack" "$command_runtime" ||
   ! grep -Fq "StartStopAutoAttack" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid) const" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid)" "$command_runtime" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$production_stop_auto_attack_block" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$simulator_stop_auto_attack_block" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$stop_auto_attack_test_adapter_block" ||
   ! grep -Fq "actorIdentity.botMapId!=actorIdentity.mapId" <<<"$production_stop_auto_attack_block" ||
   ! grep -Fq "actorIdentity.botMapId!=actorIdentity.mapId" <<<"$simulator_stop_auto_attack_block" ||
   ! grep -Fq "actorIdentity.botInstanceId!=actorIdentity.instanceId" <<<"$production_stop_auto_attack_block" ||
   ! grep -Fq "actorIdentity.botInstanceId!=actorIdentity.instanceId" <<<"$simulator_stop_auto_attack_block" ||
   ! grep -Fq "observedStopAutoAttackBotMapId = actorIdentity.botMapId" <<<"$stop_auto_attack_test_adapter_block" ||
   ! grep -Fq "observedStopAutoAttackBotInstanceId = actorIdentity.botInstanceId" <<<"$stop_auto_attack_test_adapter_block" ||
   ! grep -Fq "observedStopAutoAttackOnline = actorIdentity.online" <<<"$stop_auto_attack_test_adapter_block" ||
   ! grep -Fq "observedStopAutoAttackAlive = actorIdentity.alive" <<<"$stop_auto_attack_test_adapter_block" ||
   grep -Eq 'CoreCommandContext|context\.' <<<"$production_stop_auto_attack_block" ||
   grep -Eq 'CoreCommandContext|context\.' <<<"$simulator_stop_auto_attack_block" ||
   grep -Eq 'CoreCommandContext|GetCoreCommandContext' "$stop_auto_attack_action" ||
   grep -Eq 'CoreCommandContext|context\.' <<<"$stop_auto_attack_test_adapter_block" ||
   ! grep -Fq "InspectStopAutoAttack" "$partybot_ai_header" ||
   ! grep -Fq "StartStopAutoAttack" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectStopAutoAttack" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartStopAutoAttack" "$partybot_ai_source" ||
   ! grep -Fq "InspectStopAutoAttack" "$core_combat_simulator_source" ||
   ! grep -Fq "StartStopAutoAttack" "$core_combat_simulator_source" ||
   ! grep -Fq "AttackStop()" "$partybot_ai_source" ||
   ! grep -Fq "AttackStop()" "$core_combat_simulator_source" ||
   ! grep -Fq "CURRENT_FIRST_NON_MELEE_SPELL" "$partybot_ai_source" ||
   ! grep -Fq "CURRENT_FIRST_NON_MELEE_SPELL" "$core_combat_simulator_source" ||
   ! grep -Fq "GetAttackers()" "$partybot_ai_source" ||
   ! grep -Fq "GetAttackers()" "$core_combat_simulator_source" ||
   grep -nE "AttackStop|GetVictim|GetAttackers|HasUnitState|GetCurrentSpell|GetThreatManager" "$stop_auto_attack_action"; then
    echo "::error::StopAutoAttack must use a GUID-only Engine command and matching owning-Map host implementations."
    exit 1
fi
stop_unattackable_action="$ROOT/src/game/PlayerBots/Engine/StopUnattackableTargetAction.h"
stop_unattackable_test_adapter_block="$(sed -n '/CoreCommandResult InspectStopUnattackableTarget(/,/bool OwnsPointMovementRequest(/p' "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp")"
production_stop_unattackable_block="$(sed -n '/PartyBotAI::InspectStopUnattackableTarget(/,/PartyBotEngine::CoreFollowActionResult PartyBotAI::InspectFollowPartyMember(/p' "$partybot_ai_source")"
simulator_stop_unattackable_block="$(sed -n '/CoreCommandResult InspectStopUnattackableTarget(/,/CoreCommandResult InspectMoveDistance(/p' "$core_combat_simulator_source")"
if ! grep -Fq "InspectStopUnattackableTarget" "$command_runtime" ||
   ! grep -Fq "StartStopUnattackableTarget" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid) const" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid)" "$command_runtime" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$production_stop_unattackable_block" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$simulator_stop_unattackable_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$production_stop_unattackable_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$simulator_stop_unattackable_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$production_stop_unattackable_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$simulator_stop_unattackable_block" ||
   ! grep -Fq "expectedVictimGuid" <<<"$production_stop_unattackable_block" ||
   ! grep -Fq "expectedVictimGuid" <<<"$simulator_stop_unattackable_block" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$stop_unattackable_test_adapter_block" ||
   ! grep -Fq "observedStopUnattackableBotMapId = actorIdentity.botMapId" <<<"$stop_unattackable_test_adapter_block" ||
   ! grep -Fq "observedStopUnattackableBotInstanceId = actorIdentity.botInstanceId" <<<"$stop_unattackable_test_adapter_block" ||
   ! grep -Fq "observedStopUnattackableOnline = actorIdentity.online" <<<"$stop_unattackable_test_adapter_block" ||
   ! grep -Fq "observedStopUnattackableAlive = actorIdentity.alive" <<<"$stop_unattackable_test_adapter_block" ||
   grep -Eq 'CoreCommandContext|context\.' <<<"$stop_unattackable_test_adapter_block" ||
   grep -Eq 'CoreCommandContext|context\.' <<<"$production_stop_unattackable_block" ||
   grep -Eq 'CoreCommandContext|context\.' <<<"$simulator_stop_unattackable_block" ||
   grep -Eq 'CoreCommandContext|GetCoreCommandContext' "$stop_unattackable_action" ||
   ! grep -Fq "InspectStopUnattackableTarget" "$partybot_ai_header" ||
   ! grep -Fq "StartStopUnattackableTarget" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectStopUnattackableTarget" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartStopUnattackableTarget" "$partybot_ai_source" ||
   ! grep -Fq "InspectStopUnattackableTarget" "$core_combat_simulator_source" ||
   ! grep -Fq "StartStopUnattackableTarget" "$core_combat_simulator_source" ||
   ! grep -Fq "AttackStop()" "$partybot_ai_source" ||
   ! grep -Fq "AttackStop()" "$core_combat_simulator_source" ||
   ! grep -Fq "actor->CanAttack(victim)" "$partybot_ai_source" ||
   ! grep -Fq "actor->CanAttack(victim)" "$core_combat_simulator_source" ||
   grep -nE "AttackStop|GetVictim|GetAttackers|CanAttack|IsInEvadeMode|IsGameMaster" "$stop_unattackable_action"; then
    echo "::error::StopUnattackableTarget must use a GUID-only Engine command and matching owning-Map live preflight/AttackStop hosts."
    exit 1
fi
follow_party_member_action="$ROOT/src/game/PlayerBots/Engine/FollowPartyMemberAction.h"
follow_party_member_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
follow_party_member_host_block="$(sed -n '/PartyBotAI::InspectFollowPartyMember(/,/^}/p; /PartyBotAI::StartFollowPartyMember(/,/^}/p' "$partybot_ai_source")"
follow_party_member_runtime_block="$(sed -n '/virtual CoreFollowActionResult InspectFollowPartyMember(/,/\/\/ Stop only the current follow/p' "$command_runtime")"
follow_party_member_inspect_decl="$(sed -n '/InspectFollowPartyMember(/,+4p' "$partybot_ai_header")"
follow_party_member_start_decl="$(sed -n '/StartFollowPartyMember(/,+4p' "$partybot_ai_header")"
if ! grep -Fq "CoreCommandActorIdentity const&" <<<"$follow_party_member_runtime_block" ||
   ! grep -Fq "CoreCommandGroupMemberIdentity const&" <<<"$follow_party_member_runtime_block" ||
   grep -Fq "CoreCommandContext" <<<"$follow_party_member_runtime_block" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$follow_party_member_inspect_decl" ||
   ! grep -Fq "CoreCommandGroupMemberIdentity const& memberIdentity" <<<"$follow_party_member_inspect_decl" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$follow_party_member_start_decl" ||
   ! grep -Fq "CoreCommandGroupMemberIdentity const& memberIdentity" <<<"$follow_party_member_start_decl" ||
   grep -Fq "CoreCommandContext" <<<"$follow_party_member_inspect_decl" ||
   grep -Fq "CoreCommandContext" <<<"$follow_party_member_start_decl" ||
   ! grep -Fq "context.GetCoreCommandActorIdentity()" "$follow_party_member_action" ||
   ! grep -Fq "context.GetCoreCommandGroupMemberIdentity(candidate.targetGuid)" "$follow_party_member_action" ||
   grep -nE "CoreCommandContext|GetCoreCommandContext" "$follow_party_member_action" ||
   grep -nE "context\.(bot|snapshot|coordinator)" <<<"$follow_party_member_host_block" ||
   ! grep -Fq "memberIdentity.guid" <<<"$follow_party_member_host_block" ||
   ! grep -Fq "memberIdentity.groupId" <<<"$follow_party_member_host_block" ||
   ! grep -Fq "memberIdentity.mapId" <<<"$follow_party_member_host_block" ||
   ! grep -Fq "memberIdentity.instanceId" <<<"$follow_party_member_host_block" ||
   ! grep -Fq "memberIdentity.online" <<<"$follow_party_member_host_block" ||
   ! grep -Fq "memberIdentity.alive" <<<"$follow_party_member_host_block" ||
   ! grep -Fq "actorGroup->isBGGroup()" <<<"$follow_party_member_host_block" ||
   ! grep -Fq "actorGroup->GetId() != memberIdentity.groupId" <<<"$follow_party_member_host_block" ||
   ! grep -Fq "actorGroup->IsMember(actor->GetObjectGuid())" <<<"$follow_party_member_host_block" ||
   ! grep -Fq "actorGroup->IsMember(target->GetObjectGuid())" <<<"$follow_party_member_host_block" ||
   ! grep -Fq "actor->IsFriendlyTo(target)" <<<"$follow_party_member_host_block" ||
   ! grep -Fq "GetCurrentPartyBotFollow(actor)" <<<"$follow_party_member_host_block" ||
   ! grep -Fq "motionMaster->IsUsingIdleOrDefaultMovement()" <<<"$follow_party_member_host_block" ||
   ! grep -Fq "TestFollowPartyMemberActionPassesEngineFormationGeometryToHost();" "$follow_party_member_tests" ||
   ! grep -Fq "CoreCommandGroupMemberIdentity const& memberIdentity" "$follow_party_member_tests" ||
   ! grep -Fq "RunEngineCoreFollowPartyMemberActionSmokeTest" "$core_combat_simulator_source"; then
    echo "::error::FollowPartyMember must carry only detached actor/member identity; preserve owning-Map live Group, membership, friendliness, casting and movement preflight."
    exit 1
fi
echo "[CoreBoundary] PASS: FollowPartyMember transports detached Bot and target-member identity; host retains live Group and movement validation."

stop_following_action="$ROOT/src/game/PlayerBots/Engine/StopFollowingAction.h"
production_stop_following_block="$(sed -n '/PartyBotAI::InspectStopFollowing(/,/PartyBotAI::CopyFollowMovementObservation(/p' "$partybot_ai_source")"
simulator_stop_following_block="$(sed -n '/^class SimulatorCoreAdapter final/,/^};/p' "$core_combat_simulator_source")"
simulator_stop_following_command_block="$(sed -n '/CoreCommandResult InspectStopFollowing(/,/char const\* GetDpsMainTankAssistPreflightRejectionReason(/p' "$core_combat_simulator_source")"
if ! grep -Fq "InspectStopFollowing(CoreCommandActorIdentity const&, Guid) const" "$command_runtime" ||
   ! grep -Fq "StartStopFollowing(CoreCommandActorIdentity const&, Guid)" "$command_runtime" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_source" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$simulator_stop_following_command_block" ||
   ! grep -Fq "context.GetCoreCommandActorIdentity()" "$stop_following_action" ||
   grep -nE "CoreCommandContext|GetCoreCommandContext" "$stop_following_action" ||
   grep -nE "context\.(bot|snapshot)" <<<"$production_stop_following_block" ||
   grep -nE "context\.(bot|snapshot)|CoreCommandContext" <<<"$simulator_stop_following_command_block" ||
   ! grep -Fq "actorIdentity.mapId" <<<"$production_stop_following_block" ||
   ! grep -Fq "actorIdentity.instanceId" <<<"$production_stop_following_block" ||
   ! grep -Fq "actorIdentity.botMapId!=actorIdentity.mapId" <<<"$production_stop_following_block" ||
   ! grep -Fq "actorIdentity.botInstanceId!=actorIdentity.instanceId" <<<"$production_stop_following_block" ||
   ! grep -Fq "actorIdentity.guid" <<<"$production_stop_following_block" ||
   ! grep -Fq "actorIdentity.mapId" <<<"$simulator_stop_following_command_block" ||
   ! grep -Fq "actorIdentity.instanceId" <<<"$simulator_stop_following_command_block" ||
   ! grep -Fq "actorIdentity.botMapId!=actorIdentity.mapId" <<<"$simulator_stop_following_command_block" ||
   ! grep -Fq "actorIdentity.botInstanceId!=actorIdentity.instanceId" <<<"$simulator_stop_following_command_block" ||
   ! grep -Fq "actorIdentity.guid" <<<"$simulator_stop_following_command_block" ||
   ! grep -Fq "InspectStopFollowing" "$command_runtime" ||
   ! grep -Fq "StartStopFollowing" "$command_runtime" ||
   ! grep -Fq "InspectStopFollowing" "$partybot_ai_header" ||
   ! grep -Fq "StartStopFollowing" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectStopFollowing" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartStopFollowing" "$partybot_ai_source" ||
   ! grep -Fq "InspectStopFollowing(" <<<"$simulator_stop_following_block" ||
   ! grep -Fq "StartStopFollowing(" <<<"$simulator_stop_following_block" ||
   ! grep -Fq "GetCurrentPartyBotFollow(actor)" <<<"$production_stop_following_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$production_stop_following_block" ||
   ! grep -Fq "FOLLOW_MOTION_TYPE" <<<"$simulator_stop_following_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$simulator_stop_following_block" ||
   grep -nE "CoreActionResolver|CoreActionResolution|MotionMaster|MovementGenerator|FollowMovementGenerator|MovementExpired|GetMotionMaster|HasUnitState|GetTarget|GetMap" "$stop_following_action" ||
   grep -nE '#include "[^"]*(Player|Unit|Map)[^"]*"' "$stop_following_action"; then
    echo "::error::StopFollowingAction must be a resolver-free GUID command with matching owning-Map production/simulator movement hosts."
    exit 1
fi
echo "[CoreBoundary] PASS: StopFollowingAction is resolver-free; production and simulator hosts revalidate exact follow identity and preserve other movement."


# MoveDistance transports only detached actor/movement facts; snapshot hostile
# policy stays in Engine and owning-Map hosts own live Core validation.
move_distance_action="$ROOT/src/game/PlayerBots/Engine/MoveDistanceAction.h"
move_distance_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
move_distance_runtime_contract="$(sed -n '/virtual CoreCommandResult InspectMoveDistance(/,/virtual CoreCommandResult InspectChaseTarget(/p' "$command_runtime")"
move_distance_production_block="$(sed -n '/PartyBotAI::InspectMoveDistance(/,/PartyBotEngine::CoreCommandResult PartyBotAI::InspectChaseTarget(/p' "$partybot_ai_source")"
move_distance_simulator_block="$(sed -n '/CoreCommandResult InspectMoveDistance(/,/CoreCommandResult InspectChaseTarget(/p' "$core_combat_simulator_source")"
move_distance_test_adapter_block="$(sed -n '/CoreCommandResult InspectMoveDistance(/,/CoreCommandResult InspectChaseTarget(/p' "$move_distance_tests")"
if ! grep -Fq "CoreCommandActorIdentity const&" <<<"$move_distance_runtime_contract" ||
   ! grep -Fq "CoreCommandMovementIdentity const&" <<<"$move_distance_runtime_contract" ||
   grep -Fq "CoreCommandContext" <<<"$move_distance_runtime_contract" ||
   ! grep -Fq "CoreCommandMovementIdentity const& movementIdentity" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandMovementIdentity const& movementIdentity" <<<"$move_distance_production_block" ||
   ! grep -Fq "CoreCommandMovementIdentity const& movementIdentity" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "CoreCommandMovementIdentity const& movementIdentity" <<<"$move_distance_test_adapter_block" ||
   ! grep -Fq "context.GetCoreCommandActorIdentity()" "$move_distance_action" ||
   ! grep -Fq "context.GetCoreCommandMovementIdentity()" "$move_distance_action" ||
   grep -nE "CoreCommandContext|GetCoreCommandContext" "$move_distance_action" ||
   grep -nE "CoreCommandContext|context\." <<<"$move_distance_production_block" ||
   grep -nE "CoreCommandContext|context\." <<<"$move_distance_simulator_block" ||
   grep -nE "CoreCommandContext|context\." <<<"$move_distance_test_adapter_block" ||
   ! grep -Fq "movementIdentity.chaseTargetGuid" <<<"$move_distance_production_block" ||
   ! grep -Fq "movementIdentity.followTargetGuid" <<<"$move_distance_production_block" ||
   ! grep -Fq "CoreCommandGroupMemberIdentity const& followMember" <<<"$move_distance_production_block" ||
   ! grep -Fq "followMember.guid != followGuid" <<<"$move_distance_production_block" ||
   ! grep -Fq "followMember.online" <<<"$move_distance_production_block" ||
   ! grep -Fq "followMember.alive" <<<"$move_distance_production_block" ||
   ! grep -Fq "movementIdentity.chaseTargetGuid" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "movementIdentity.followTargetGuid" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "CoreCommandGroupMemberIdentity const& followMember" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "followMember.guid != followGuid" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "followMember.online" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "followMember.alive" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "motion->MoveDistance(target, distance)" <<<"$move_distance_production_block" ||
   ! grep -Fq "motion->MoveDistance(target, distance)" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "observedMoveDistanceMovementIdentity.followTarget.groupId == snapshot.groupId" "$move_distance_tests" ||
   ! grep -Fq "observedMoveDistanceActorIdentity.botMapId == bot.mapId" "$move_distance_tests"; then
    echo "::error::MoveDistanceAction must send only detached actor/movement identities; production and simulator hosts must retain live owning-Map movement validation and native MoveDistance postconditions."
    exit 1
fi
move_distance_runtime_context_count="$(grep -Fc 'CoreCommandContext const&' "$command_runtime" || true)"
move_distance_host_context_count="$(grep -Fc 'CoreCommandContext const&' "$partybot_ai_header" || true)"
if (( move_distance_runtime_context_count > 29 || move_distance_host_context_count > 30 )); then
    echo "::error::MoveDistance decoupling ratchet regressed: CoreCommandRuntime=${move_distance_runtime_context_count}, PartyBotAI=${move_distance_host_context_count}."
    exit 1
fi
echo "[CoreBoundary] PASS: MoveDistanceAction transports detached Actor/Movement identity; Engine retains snapshot policy and owning-Map hosts retain live target/movement checks."

# ChaseTarget uses the same narrow movement value as MoveDistance. Snapshot
# hostility remains Engine policy; the hosts only consume detached actor/follow
# identity, re-resolve live objects on their owning Map and invoke native Chase.
chase_target_action="$ROOT/src/game/PlayerBots/Engine/ChaseTargetAction.h"
chase_target_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
chase_target_runtime_contract="$(sed -n '/virtual CoreCommandResult InspectChaseTarget(/,/virtual CoreCommandResult InspectStopChase(/p' "$command_runtime")"
chase_target_production_block="$(sed -n '/PartyBotAI::InspectChaseTarget(/,/PartyBotEngine::CoreCommandResult PartyBotAI::InspectStopChase(/p' "$partybot_ai_source")"
chase_target_simulator_block="$(sed -n '/CoreCommandResult InspectChaseTarget(/,/CoreCommandResult InspectStopChase(/p' "$core_combat_simulator_source")"
chase_target_test_adapter_block="$(sed -n '/CoreCommandResult InspectChaseTarget(/,/CoreCommandResult InspectStopChase(/p' "$chase_target_tests")"
if ! grep -Fq "CoreCommandActorIdentity const&" <<<"$chase_target_runtime_contract" ||
   ! grep -Fq "CoreCommandMovementIdentity const&" <<<"$chase_target_runtime_contract" ||
   grep -Fq "CoreCommandContext" <<<"$chase_target_runtime_contract" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandMovementIdentity const& movementIdentity" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$chase_target_production_block" ||
   ! grep -Fq "CoreCommandMovementIdentity const& movementIdentity" <<<"$chase_target_production_block" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$chase_target_simulator_block" ||
   ! grep -Fq "CoreCommandMovementIdentity const& movementIdentity" <<<"$chase_target_simulator_block" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$chase_target_test_adapter_block" ||
   ! grep -Fq "CoreCommandMovementIdentity const& movementIdentity" <<<"$chase_target_test_adapter_block" ||
   ! grep -Fq "context.GetCoreCommandActorIdentity()" "$chase_target_action" ||
   ! grep -Fq "context.GetCoreCommandMovementIdentity()" "$chase_target_action" ||
   grep -nE "CoreCommandContext|GetCoreCommandContext" "$chase_target_action" ||
   ! grep -Fq "FindHostile(candidate.targetGuid)" "$chase_target_action" ||
   ! grep -Fq "!hostile || !hostile->alive" "$chase_target_action" ||
   grep -nE "CoreCommandContext|context\.|HostileSnapshot" <<<"$chase_target_production_block" ||
   grep -nE "CoreCommandContext|context\.|HostileSnapshot" <<<"$chase_target_simulator_block" ||
   grep -nE "CoreCommandContext|context\." <<<"$chase_target_test_adapter_block" ||
   ! grep -Fq "movementIdentity.followTargetGuid != followGuid" <<<"$chase_target_production_block" ||
   ! grep -Fq "CoreCommandGroupMemberIdentity const& followMember" <<<"$chase_target_production_block" ||
   ! grep -Fq "followMember.guid != followGuid" <<<"$chase_target_production_block" ||
   ! grep -Fq "followMember.groupId != movementIdentity.groupId" <<<"$chase_target_production_block" ||
   ! grep -Fq "followMember.online" <<<"$chase_target_production_block" ||
   ! grep -Fq "followMember.alive" <<<"$chase_target_production_block" ||
   ! grep -Fq "movementIdentity.followTargetGuid != followGuid" <<<"$chase_target_simulator_block" ||
   ! grep -Fq "CoreCommandGroupMemberIdentity const& followMember" <<<"$chase_target_simulator_block" ||
   ! grep -Fq "followMember.guid != followGuid" <<<"$chase_target_simulator_block" ||
   ! grep -Fq "followMember.groupId != movementIdentity.groupId" <<<"$chase_target_simulator_block" ||
   ! grep -Fq "followMember.online" <<<"$chase_target_simulator_block" ||
   ! grep -Fq "followMember.alive" <<<"$chase_target_simulator_block" ||
   ! grep -Fq "motion->MoveChase(target, chaseDistance, chaseAngle)" <<<"$chase_target_production_block" ||
   ! grep -Fq "motion->MoveChase(target, chaseDistance, chaseAngle)" <<<"$chase_target_simulator_block" ||
   ! grep -Fq "observedChaseTargetMovementIdentity.groupId == snapshot.groupId" "$chase_target_tests" ||
   ! grep -Fq "observedChaseTargetMovementIdentity.followTarget.groupId == snapshot.groupId" "$chase_target_tests"; then
    echo "::error::ChaseTarget must transport detached Actor/Movement identity; owning-Map production and simulator hosts must retain live target, Follow identity and native Chase postconditions."
    exit 1
fi
chase_target_runtime_context_count="$(grep -Fc 'CoreCommandContext const&' "$command_runtime" || true)"
chase_target_host_context_count="$(grep -Fc 'CoreCommandContext const&' "$partybot_ai_header" || true)"
if (( chase_target_runtime_context_count > 27 || chase_target_host_context_count > 28 )); then
    echo "::error::ChaseTarget decoupling ratchet regressed: CoreCommandRuntime=${chase_target_runtime_context_count}, PartyBotAI=${chase_target_host_context_count}."
    exit 1
fi
echo "[CoreBoundary] PASS: ChaseTargetAction transports detached Actor/Movement identity; snapshot hostility stays in Engine and owning-Map hosts retain native Chase/follow validation."


# The Core-backed simulator host must implement the same GUID-only target
# selection capability as PartyBotAI; the default fail-closed runtime methods
# would otherwise make F64b and the MainTank handoff fixtures fail after the
# Engine action was migrated off CoreActionResolver.
simulator_runtime_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
simulator_runtime_block="$(sed -n '/^class SimulatorCoreAdapter final/,/^};/p' "$simulator_runtime_source")"
if [[ -z "$simulator_runtime_block" ]] ||
   ! grep -Fq "GetSelectHostileTargetPreflightRejectionReason(" <<<"$simulator_runtime_block" ||
   ! grep -Fq "StartSelectHostileTarget(" <<<"$simulator_runtime_block" ||
   ! grep -Fq 'm_map.GetUnit(ObjectGuid(targetGuid))' <<<"$simulator_runtime_block" ||
   ! grep -Fq 'actor->CanAttack(target)' <<<"$simulator_runtime_block" ||
   ! grep -Fq 'actor->SetSelectionGuid' <<<"$simulator_runtime_block"; then
    echo "::error::SimulatorCoreAdapter must implement live GUID resolution, attackability preflight and native target selection."
    exit 1
fi
echo "[CoreBoundary] PASS: production and simulator hosts implement the GUID-only hostile-selection command."
echo "[CoreBoundary] PASS: scalar command actions use CoreCommandRuntime without borrowed Core objects."
selector_target_action="$ROOT/src/game/PlayerBots/Engine/SelectHostileTargetAction.h"
attack_target_action="$ROOT/src/game/PlayerBots/Engine/AttackTargetAction.h"
production_attack_target_block="$(sed -n '/PartyBotAI::InspectAttackTarget(/,/PartyBotAI::GetClearIdleTargetPreflightRejectionReason(/p' "$partybot_ai_source")"
production_dps_assist_block="$(sed -n '/^[[:space:]]*char const\* PartyBotAI::GetDpsMainTankAssistPreflightRejectionReason(/,/^PartyBotEngine::ItemUseId PartyBotAI::OnItemUsePreparing(/p' "$partybot_ai_source")"
simulator_attack_target_block="$(sed -n '/CoreCommandResult InspectAttackTarget(/,/CoreCommandResult InspectStopAutoAttack(/p' "$core_combat_simulator_source")"
simulator_dps_assist_block="$(sed -n '/^[[:space:]]*char const\* GetDpsMainTankAssistPreflightRejectionReason(/,/^[[:space:]]*private:/p' "$core_combat_simulator_source")"
phase5_assist_diagnostic="$(sed -n '/phase5BotAI->GetDpsMainTankAssistPreflightRejectionReason(/,+4p' "$core_combat_simulator_source")"
if ! grep -Fq "actionDiagnosticContext.GetCoreCommandActorIdentity()" <<<"$phase5_assist_diagnostic" ||
   ! grep -Fq "actionSnapshot->groupId" <<<"$phase5_assist_diagnostic"; then
    echo "::error::Core-backed simulator diagnostics must pass detached MainTank-assist identity and Group ID."
    exit 1
fi
if ! grep -Fq "GetCoreCommandActorIdentity" "$attack_target_action" ||
   grep -Fq "GetCoreCommandContext" "$attack_target_action" ||
   grep -Fq "GetCoreCommandContext" "$selector_target_action" ||
   ! grep -Fq "CoreCommandActorIdentity const&" "$command_runtime" ||
   ! grep -Fq "std::uint32_t, Guid, Guid" "$command_runtime" ||
   grep -Fq "CoreCommandContext" <<<"$production_attack_target_block" ||
   grep -Fq "CoreCommandContext" <<<"$production_dps_assist_block" ||
   grep -Fq "context.snapshot" <<<"$production_attack_target_block" ||
   grep -Fq "context.bot" <<<"$production_attack_target_block" ||
   grep -Fq "CoreCommandContext" <<<"$simulator_attack_target_block" ||
   grep -Fq "CoreCommandContext" <<<"$simulator_dps_assist_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$production_attack_target_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$production_attack_target_block" ||
   ! grep -Fq "group->GetId() != expectedGroupId" <<<"$production_dps_assist_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$simulator_attack_target_block" ||
   ! grep -Fq "group->GetId() != expectedGroupId" <<<"$simulator_dps_assist_block" ||
   ! grep -Fq "InspectAttackTarget" "$command_runtime" ||
   ! grep -Fq "StartAttackTarget" "$command_runtime" ||
   ! grep -Fq "PartyBotAI::InspectAttackTarget" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartAttackTarget" "$partybot_ai_source" ||
   ! grep -Fq "InspectAttackTarget" "$partybot_ai_header" ||
   ! grep -Fq "StartAttackTarget" "$partybot_ai_header" ||
   ! grep -Fq "GetDpsMainTankAssistPreflightRejectionReason" "$partybot_ai_source" ||
   ! grep -Fq "IsLiveCrowdControlProtected(target)" "$partybot_ai_source" ||
   ! grep -Fq "actor->CanAttack(target)" "$partybot_ai_source" ||
   ! grep -Fq "actor->Attack(target, true)" "$partybot_ai_source" ||
   grep -nE 'GetDpsMainTankAssistPreflightRejectionReason|IsLiveCrowdControlProtected|CanAttack|Attack[[:space:]]*\(|GetVictim|GetSelectionGuid|GetTargetGuid|GetHealth|GetThreatManager|IsMounted|HasAuraType|HasUnitState' "$attack_target_action"; then
    echo "::error::AttackTarget must send only scalar GUID intents; the owning-Map production host owns MainTank, live CC/attackability and native Attack validation."
    exit 1
fi
if [[ -z "$simulator_runtime_block" ]] ||
   ! grep -Fq "InspectAttackTarget(" <<<"$simulator_runtime_block" ||
   ! grep -Fq "StartAttackTarget(" <<<"$simulator_runtime_block" ||
   ! grep -Fq 'm_map.GetUnit(ObjectGuid(targetGuid))' <<<"$simulator_runtime_block" ||
   ! grep -Fq 'GetDpsMainTankAssistPreflightRejectionReason(' <<<"$simulator_runtime_block" ||
   ! grep -Fq 'IsLiveCrowdControlProtected(target)' <<<"$simulator_runtime_block" ||
   ! grep -Fq 'actor->CanAttack(target)' <<<"$simulator_runtime_block" ||
   ! grep -Fq 'actor->Attack(target, true)' <<<"$simulator_runtime_block"; then
    echo "::error::SimulatorCoreAdapter must mirror the owning-Map AttackTarget command contract."
    exit 1
fi
echo "[CoreBoundary] PASS: AttackTargetAction is resolver-free and production/simulator hosts own native Attack validation."

face_target_action="$ROOT/src/game/PlayerBots/Engine/FaceTargetAction.h"
production_face_target_block="$(sed -n '/PartyBotAI::InspectFaceTarget(/,/PartyBotAI::GetSelectHostileTargetPreflightRejectionReason(/p' "$partybot_ai_source")"
simulator_face_target_block="$(sed -n '/CoreCommandResult InspectFaceTarget(/,/CoreCommandResult InspectClearStaleTarget(/p' "$core_combat_simulator_source")"
face_fixture_contexts="$(
    sed -n '/DecisionContext faceContext(/,/PartyBotEngine faceEngine/p' "$core_combat_simulator_source"
    sed -n '/DecisionContext faceFriendlyContext(/,/PartyBotEngine faceFriendlyEngine/p' "$core_combat_simulator_source"
    sed -n '/DecisionContext faceMovingContext(/,/DecisionReport faceMovingReport/p' "$core_combat_simulator_source"
)"
if ! grep -Fq "InspectFaceTarget" "$command_runtime" ||
   ! grep -Fq "StartFaceTarget" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid) const" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid)" "$command_runtime" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$production_face_target_block" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$simulator_face_target_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$production_face_target_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$production_face_target_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$simulator_face_target_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$simulator_face_target_block" ||
   grep -Eq 'CoreCommandContext|context\.' <<<"$production_face_target_block" ||
   grep -Eq 'CoreCommandContext|context\.' <<<"$simulator_face_target_block" ||
   grep -Eq 'CoreCommandContext|GetCoreCommandContext' "$face_target_action" ||
   ! grep -Fq "InspectFaceTarget" "$partybot_ai_header" ||
   ! grep -Fq "StartFaceTarget" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectFaceTarget" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartFaceTarget" "$partybot_ai_source" ||
   ! grep -Fq "actor->SetFacingToObject(target)" <<<"$production_face_target_block" ||
   ! grep -Fq "actor->CanAttack(target)" <<<"$production_face_target_block" ||
   ! grep -Fq "actor->IsFacingTarget(target)" <<<"$production_face_target_block" ||
   ! grep -Fq "InspectFaceTarget(" <<<"$simulator_runtime_block" ||
   ! grep -Fq "StartFaceTarget(" <<<"$simulator_runtime_block" ||
   ! grep -Fq 'm_map.GetUnit(ObjectGuid(targetGuid))' <<<"$simulator_runtime_block" ||
   ! grep -Fq "actor->SetFacingToObject(target)" <<<"$simulator_runtime_block" ||
   ! grep -Fq "actor->CanAttack(target)" <<<"$simulator_runtime_block" ||
   ! grep -Fq "actor->IsFacingTarget(target)" <<<"$simulator_runtime_block" ||
   ! grep -Fq "&actionRuntime, nullptr," <<<"$face_fixture_contexts" ||
   grep -Fq "&actionRuntime, &actionRuntime);" <<<"$face_fixture_contexts" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|SetFacingToObject|IsFacingTarget|CanAttack|GetMap|GetMotionMaster|SetSelectionGuid|GetTargetGuid|GetVictim|GetCurrentSpell|HasUnitState|#include "[^"]*(Player|Unit|Map|Creature|Spell)[.]h"' "$face_target_action"; then
    echo "::error::FaceTargetAction must be a resolver-free GUID command; live Core facing validation belongs to both owning-Map hosts, and simulator fixtures must omit the object resolver."
    exit 1
fi
echo "[CoreBoundary] PASS: FaceTargetAction is resolver-free; production/simulator hosts own live target checks and native facing, with no object resolver in its fixtures."


clear_stale_target_action="$ROOT/src/game/PlayerBots/Engine/ClearStaleTargetAction.h"
production_clear_stale_target_block="$(sed -n '/PartyBotAI::InspectClearStaleTarget(/,/PartyBotAI::InspectStopAutoAttack(/p' "$partybot_ai_source")"
simulator_clear_stale_target_block="$(sed -n '/CoreCommandResult InspectClearStaleTarget(/,/Match the production PartyBotAI host contract:/p' "$core_combat_simulator_source")"
clear_stale_fixture_contexts="$(
    sed -n '/DecisionContext clearStaleContext(/,/PartyBotEngine clearStaleEngine/p' "$core_combat_simulator_source"
    sed -n '/DecisionContext clearStaleAcceptedContext(/,/DecisionReport clearStaleAcceptedReport/p' "$core_combat_simulator_source"
)"
if ! grep -Fq "InspectClearStaleTarget" "$command_runtime" ||
   ! grep -Fq "StartClearStaleTarget" "$command_runtime" ||
   ! grep -Fq "InspectClearStaleTarget" "$partybot_ai_header" ||
   ! grep -Fq "StartClearStaleTarget" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectClearStaleTarget" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartClearStaleTarget" "$partybot_ai_source" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid expectedSelectionGuid" "$command_runtime" ||
   ! grep -Fq "Guid expectedVictimGuid, bool expectedInCombat" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_header" ||
   ! grep -Fq "Guid expectedVictimGuid" "$partybot_ai_header" ||
   ! grep -Fq "bool expectedInCombat" "$partybot_ai_header" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$production_clear_stale_target_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$production_clear_stale_target_block" ||
   ! grep -Fq "expectedVictimGuid" <<<"$production_clear_stale_target_block" ||
   ! grep -Fq "actor->GetSelectionGuid().GetRawValue() != expectedSelectionGuid" <<<"$production_clear_stale_target_block" ||
   ! grep -Fq "actor->GetTargetGuid().GetRawValue() != expectedSelectionGuid" <<<"$production_clear_stale_target_block" ||
   ! grep -Fq "expectedInCombat" <<<"$production_clear_stale_target_block" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$simulator_clear_stale_target_block" ||
   ! grep -Fq "Guid expectedVictimGuid" <<<"$simulator_clear_stale_target_block" ||
   ! grep -Fq "bool expectedInCombat" <<<"$simulator_clear_stale_target_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$simulator_clear_stale_target_block" ||
   ! grep -Fq "actor->GetSelectionGuid().GetRawValue() != expectedSelectionGuid" <<<"$simulator_clear_stale_target_block" ||
   ! grep -Fq "actor->GetTargetGuid().GetRawValue() != expectedSelectionGuid" <<<"$simulator_clear_stale_target_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$simulator_clear_stale_target_block" ||
   grep -Eq 'CoreCommandContext|context\.' <<<"$production_clear_stale_target_block" ||
   grep -Eq 'CoreCommandContext|context\.' <<<"$simulator_clear_stale_target_block" ||
   ! grep -Fq "GetCoreCommandActorIdentity()" "$clear_stale_target_action" ||
   grep -Eq 'CoreCommandContext|GetCoreCommandContext' "$clear_stale_target_action" ||
   ! grep -Fq "context.bot.victimGuid" "$clear_stale_target_action" ||
   ! grep -Fq "context.bot.inCombat" "$clear_stale_target_action" ||
   ! grep -Fq "expectedSelection.IsUnit()" <<<"$production_clear_stale_target_block" ||
   ! grep -Fq "map->GetUnit(expectedSelection)" <<<"$production_clear_stale_target_block" ||
   ! grep -Fq "actor->SetSelectionGuid(ObjectGuid())" <<<"$production_clear_stale_target_block" ||
   ! grep -Fq "actor->GetCurrentSpell" <<<"$production_clear_stale_target_block" ||
   ! grep -Fq "actor->GetVictim()" <<<"$production_clear_stale_target_block" ||
   ! grep -Fq "actor->IsInCombat()" <<<"$production_clear_stale_target_block" ||
   ! grep -Fq '"clear_stale_target_cleared_selection_preserving_combat"' <<<"$production_clear_stale_target_block" ||
   ! grep -Fq "InspectClearStaleTarget(" <<<"$simulator_runtime_block" ||
   ! grep -Fq "StartClearStaleTarget(" <<<"$simulator_runtime_block" ||
   ! grep -Fq 'm_map.GetUnit(expectedSelection)' <<<"$simulator_runtime_block" ||
   ! grep -Fq 'actor->SetSelectionGuid(ObjectGuid())' <<<"$simulator_runtime_block" ||
   ! grep -Fq 'actor->GetCurrentSpell' <<<"$simulator_runtime_block" ||
   ! grep -Fq '"clear_stale_target_cleared_selection_preserving_combat"' <<<"$simulator_runtime_block" ||
   ! grep -Fq '&actionRuntime, nullptr, &actionRuntime);' <<<"$clear_stale_fixture_contexts" ||
   grep -Fq '&actionRuntime, nullptr, &actionRuntime, &actionRuntime);' <<<"$clear_stale_fixture_contexts" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|ObjectGuid|SetSelectionGuid|GetSelectionGuid|GetTargetGuid|GetVictim|GetCurrentSpell|HasUnitState|GetMap|#include "[^"]*(Player|Unit|Map|Creature|Spell)[.]h"' "$clear_stale_target_action"; then
    echo "::error::ClearStaleTargetAction must be a resolver-free GUID command; owning-Map host owns unit validation/selection mutation and simulator fixtures must omit the object resolver."
    exit 1
fi
echo "[CoreBoundary] PASS: ClearStaleTargetAction is resolver-free; owning-Map host owns live stale-selection checks and preserves victim/combat/attacker/threat state."


if ! grep -B1 -F '#include "PlayerBots/Engine/CoreCombatSimulator.h"' "$master_source" | grep -Fq "#ifdef PARTYBOT_CORE_SIMULATOR" ||
   ! grep -Fq "bool const partyBotSimulator = false;" "$master_source" ||
   ! grep -Fq "build/src/mangosd/mangosd-simulator" "$simulator_runner" ||
   ! grep -Fq "BUILD_PARTYBOT_CORE_SIMULATOR=ON" "$simulator_workflow"; then
    echo "::error::Master simulator startup, Trusted runner and workflow must agree on the isolated simulator host."
    exit 1
fi
echo "[CoreBoundary] PASS: fixture sources are in a dedicated simulator support library; game, ScriptMgr API and installed mangosd remain simulator-free."

# Ratchet only the Core seams already migrated behind generic observers.
# Intentionally excluded until their own refactors are complete:
# Spell, PlayerAI, Group, World, ScriptMgr and Master.
generic_core_files=(
    "src/game/Maps/Map.cpp"
    "src/game/Maps/Map.h"
    "src/game/Maps/MapManager.cpp"
    "src/game/Maps/MapRuntimeObserver.h"
    "src/game/Maps/MapRuntimeObserver.cpp"
    "src/game/Objects/Unit.cpp"
    "src/game/Objects/Player.cpp"
    "src/game/AI/PlayerDamageObserver.h"
    "src/game/AI/PlayerDamageObserver.cpp"
    "src/game/Objects/SpellCaster.cpp"
    "src/game/Movement/MotionMaster.h"
    "src/game/Movement/MotionMaster.cpp"
    "src/game/Movement/PointMovementGenerator.h"
    "src/game/Movement/PointMovementGenerator.cpp"
)

for relative_path in "${generic_core_files[@]}"; do
    source_file="$ROOT/$relative_path"
    if [[ ! -f "$source_file" ]]; then
        echo "::error::Missing audited Core boundary file: $relative_path"
        exit 1
    fi

    if grep -nE '(^|[^[:alnum:]_])PartyBot([[:alnum:]_]|$)|partybot|PartyCoordinator|m_partyBot|^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"][^">]*(PlayerBots|Engine)/' "$source_file"; then
        echo "::error::PartyBot/Engine coupling found in migrated generic Core file: $relative_path"
        exit 1
    fi

    if grep -nE '\bIsBot(Session)?[[:space:]]*\(' "$source_file"; then
        echo "::error::Bot identity predicate found in migrated generic Core file: $relative_path"
        exit 1
    fi
done

# Map::HaveRealPlayers must use the neutral Session-owned-AI context contract;
# generic Map code must never ask Player/WorldSession whether an actor is a Bot.
map_source="$ROOT/src/game/Maps/Map.cpp"
map_real_players_block="$(sed -n '/^bool Map::HaveRealPlayers() const/,/^}/p' "$map_source")"
if grep -nE '\bIsBot(Session)?[[:space:]]*\(' <<<"$map_real_players_block" ||
   ! grep -Fq 'Player* const player = itr.getSource();' <<<"$map_real_players_block" ||
   ! grep -Fq 'WorldSession* const session = player ? player->GetSession() : nullptr;' <<<"$map_real_players_block" ||
   ! grep -Fq '!session || !session->HasSessionOwnedContext()' <<<"$map_real_players_block" ||
   ! grep -Fq '#include "WorldSession.h"' "$map_source"; then
    echo "::error::Map::HaveRealPlayers must use the null-safe, generic SessionOwnedAIContext contract rather than Bot identity."
    exit 1
fi
echo "[CoreBoundary] PASS: Map::HaveRealPlayers uses neutral Session-owned-context presence, not Bot identity."

# Unit movement-origin classification is generic Session ownership, not Bot identity.
unit_source="$ROOT/src/game/Objects/Unit.cpp"
moved_by_player_block="$(sed -n '/^bool Unit::IsMovedByPlayer() const/,/^}/p' "$unit_source")"
if grep -nE '\bIsBot(Session)?[[:space:]]*\(' <<<"$moved_by_player_block" ||
   ! grep -Fq 'Player const* const player = IsPlayer()' <<<"$moved_by_player_block" ||
   ! grep -Fq 'WorldSession* const session = player ? player->GetSession() : nullptr;' <<<"$moved_by_player_block" ||
   ! grep -Fq 'player->IsControlledByOwnClient()' <<<"$moved_by_player_block" ||
   ! grep -Fq '(!session || !session->HasSessionOwnedContext())' <<<"$moved_by_player_block" ||
   ! grep -Fq 'WorldPackets::Misc::SetActiveMover activeMover;' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'loginSession.HandleSetActiveMoverOpcode(activeMover);' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'loginSession.GetClientMoverGuid() == loginPlayerGuid' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'loginPlayer->IsMovedByPlayer()' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'loginSession.SetSessionOwnedContext(' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'std::shared_ptr<SessionOwnedAIContext>()' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'loginSession.SetSessionOwnedContext(loginContext);' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'sessionOwnedMovementSuppressed' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'ordinaryClientMovementRecognized' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'sessionOwnedMovementRestored' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'clientMoverReset' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'loginPlayer->SetControlledBy(nullptr);' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'dynamic_cast<PlayerControlledAI*>(temporaryAI)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'loginPlayer->RemoveTemporaryAI();' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'sessionOwnedContextRetainedDuringTemporaryControl' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'temporaryAIReattached' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'loginAI->me == loginPlayer' <<<"$session_policy_fixture_block" ||
   grep -Fq 'loginPlayer->SetAI(' <<<"$session_policy_fixture_block" ||
   ! grep -Fq '#include "WorldSession.h"' "$unit_source"; then
    echo "::error::Unit::IsMovedByPlayer and session-owned AI restoration must be exercised through real Player/WorldSession/Core temporary-control APIs; direct SetAI test setup is not accepted."
    exit 1
fi
echo "[CoreBoundary] PASS: Unit::IsMovedByPlayer uses neutral Session ownership; Core-backed fixture toggles the client mover and restores the Session-owned AI after temporary PlayerControlledAI control."

# Self-targeted Warrior defensive commands carry only detached actor/Group identity.
party_bot_ai_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
party_bot_ai_header="$ROOT/src/game/PlayerBots/PartyBotAI.h"
warrior_self_methods=(
    "GetWarriorLastStandPreflightRejectionReason"
    "StartWarriorLastStand"
    "GetWarriorShieldBlockPreflightRejectionReason"
    "StartWarriorShieldBlock"
    "GetWarriorShieldWallPreflightRejectionReason"
    "StartWarriorShieldWall"
)
for method in "${warrior_self_methods[@]}"; do
    method_block="$(sed -n "/^.*PartyBotAI::${method}(/,/^}/p" "$party_bot_ai_source")"
    if [[ -z "$method_block" ]] ||
       ! grep -Fq "CoreCommandGroupActorIdentity const& identity" <<<"$method_block" ||
       grep -Eq 'CoreCommandContext|context\.|coordinator\.' <<<"$method_block"; then
        echo "::error::${method} must receive detached Group actor identity and must not access Engine context or Coordinator."
        exit 1
    fi
done

if ! grep -Fq "CoreCommandGroupActorIdentity const&" "$ROOT/src/game/PlayerBots/Engine/CoreCommandRuntime.h" ||
   ! grep -Fq "GetCoreCommandGroupActorIdentity()" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h"; then
    echo "::error::Warrior self-defensive commands are missing the detached Group actor identity contract."
    exit 1
fi

for action_source in \
    "$ROOT/src/game/PlayerBots/Engine/TankLastStandAction.h" \
    "$ROOT/src/game/PlayerBots/Engine/TankShieldBlockAction.h" \
    "$ROOT/src/game/PlayerBots/Engine/TankShieldWallAction.h"; do
    if ! grep -Fq "GetCoreCommandGroupActorIdentity()" "$action_source" ||
       ! grep -Fq "context.coordinator.InvalidateSnapshot()" "$action_source"; then
        echo "::error::Warrior self-action policy must construct detached identity and invalidate Engine snapshot after successful dispatch."
        exit 1
    fi
done

runtime_context_count="$(grep -Fc 'CoreCommandContext const&' "$ROOT/src/game/PlayerBots/Engine/CoreCommandRuntime.h" || true)"
host_context_count="$(grep -Fc 'CoreCommandContext const&' "$party_bot_ai_header" || true)"
if [[ "$runtime_context_count" -ne 0 || "$host_context_count" -ne 0 ]]; then
    echo "::error::Detached Heal/DirectDamage Start boundary regressed: CoreCommandRuntime=${runtime_context_count}, PartyBotAI=${host_context_count}; expected 0/0."
    exit 1
fi
echo "[CoreBoundary] PASS: Warrior self-defensive commands use detached Group actor identity; Engine owns snapshot invalidation."

# Crowd Control transports only detached actor/Group/encounter/action identity.
# Snapshot eligibility and reservation acquisition/rollback remain in Engine.
crowd_control_methods=(
    "CanCastCrowdControl"
    "StartCrowdControl"
)
for method in "${crowd_control_methods[@]}"; do
    method_block="$(sed -n "/^.*PartyBotAI::${method}(/,/^}/p" "$party_bot_ai_source")"
    if [[ -z "$method_block" ]] ||
       ! grep -Fq "CoreCommandCrowdControlIdentity const& identity" <<<"$method_block" ||
       grep -Eq 'CoreCommandContext|context\.|coordinator\.|snapshot\.' <<<"$method_block"; then
        echo "::error::${method} must use detached Crowd Control identity and must not access Engine snapshots or Coordinator."
        exit 1
    fi
done

cc_action="$ROOT/src/game/PlayerBots/Engine/MagePolymorphCrowdControlAction.h"
if ! grep -Fq "GetCoreCommandCrowdControlIdentity(candidate.actionId)" "$cc_action" ||
   ! grep -Fq "context.coordinator.TryReserve(reservation, context.nowMs)" "$cc_action" ||
   ! grep -Fq "context.coordinator.ReleaseReservation(" "$cc_action" ||
   ! grep -Fq "context.coordinator.InvalidateSnapshot()" "$cc_action" ||
   ! grep -Fq "struct CoreCommandCrowdControlIdentity" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h"; then
    echo "::error::Crowd Control identity/reservation/rollback must remain Engine-owned."
    exit 1
fi

# Warrior Taunt transports only actor/Group and the snapshot-observed victim.
# Engine retains role, hostile, CC and threat-budget policy.
warrior_taunt_methods=(
    "GetWarriorTauntPreflightRejectionReason"
    "StartWarriorTaunt"
)
for method in "${warrior_taunt_methods[@]}"; do
    method_block="$(sed -n "/^.*PartyBotAI::${method}(/,/^}/p" "$party_bot_ai_source")"
    if [[ -z "$method_block" ]] ||
       ! grep -Fq "CoreCommandWarriorTauntIdentity const& identity" <<<"$method_block" ||
       grep -Eq 'CoreCommandContext|context\.|coordinator\.|snapshot\.' <<<"$method_block"; then
        echo "::error::${method} must use detached Warrior Taunt identity and must not access Engine snapshots or Coordinator."
        exit 1
    fi
done

taunt_action="$ROOT/src/game/PlayerBots/Engine/TankTauntAction.h"
if ! grep -Fq "GetCoreCommandWarriorTauntIdentity(candidate.targetGuid)" "$taunt_action" ||
   ! grep -Fq "context.coordinator.InvalidateSnapshot()" "$taunt_action" ||
   grep -Eq 'CanCastWarriorTaunt|GetCoreCommandContext' "$taunt_action" ||
   ! grep -Fq "struct CoreCommandWarriorTauntIdentity" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h" ||
   ! grep -Fq "GetCoreCommandWarriorTauntIdentity(" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h"; then
    echo "::error::Warrior Taunt must pass a detached actor/Group/victim DTO and leave snapshot invalidation in Engine."
    exit 1
fi

# The F62b Engine Taunt fixture must drive the same Core Unit update path as
# the already-validated F62a direct-cast control. Player::Update is not a
# substitute here: the queued SpellEvent must be advanced through Unit::Update.
warrior_taunt_observation="$(sed -n '/This smoke test receives the shared Test map/,/castStillPendingAfterObservation =/p' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp")"
if [[ -z "$warrior_taunt_observation" ]] ||
   ! grep -Fq 'tank->Unit::Update(50u, 50u);' <<<"$warrior_taunt_observation" ||
   grep -Fq 'tank->Update(50u, 50u);' <<<"$warrior_taunt_observation"; then
    echo "::error::F62b Taunt observation must advance the accepted SpellEvent through the same explicit Unit::Update path used by F62a."
    exit 1
fi
echo "[CoreBoundary] PASS: F62b advances the accepted Taunt through the validated Core Unit::Update SpellEvent path."

runtime_context_count="$(grep -Fc 'CoreCommandContext const&' "$ROOT/src/game/PlayerBots/Engine/CoreCommandRuntime.h" || true)"
host_context_count="$(grep -Fc 'CoreCommandContext const&' "$partybot_ai_header" || true)"
if [[ "$runtime_context_count" -ne 0 || "$host_context_count" -ne 0 ]]; then
    echo "::error::Detached Heal/DirectDamage Start boundary regressed: CoreCommandRuntime=${runtime_context_count}, PartyBotAI=${host_context_count}; expected 0/0."
    exit 1
fi
echo "[CoreBoundary] PASS: Warrior Taunt uses detached actor/Group/victim identity; Heal and DirectDamage Start expose no CoreCommandContext parameter."

# DirectDamage threat estimate consumes only detached action identity plus epoch.
direct_damage_estimate_runtime_block="$(sed -n '/virtual ThreatImpactEstimate EstimateDirectDamageThreatImpact(/,/virtual bool CanCastDirectDamage(/p' "$command_runtime")"
direct_damage_estimate_host_block="$(sed -n '/PartyBotAI::EstimateDirectDamageThreatImpact(/,/^}/p' "$partybot_ai_source")"
direct_damage_estimate_action_block="$(sed -n '/    ThreatImpactEstimate EstimateThreatImpact(/,/    bool IsPossible(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
if ! grep -Fq "struct CoreCommandDirectDamageEstimateIdentity" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h" ||
   ! grep -Fq "CoreCommandDirectDamageIdentity command;" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h" ||
   ! grep -Fq "std::uint64_t snapshotEpoch = 0;" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h" ||
   ! grep -Fq "CoreCommandDirectDamageEstimateIdentity const&" <<<"$direct_damage_estimate_runtime_block" ||
   ! grep -Fq "CoreCommandDirectDamageEstimateIdentity const& estimateIdentity" <<<"$direct_damage_estimate_host_block" ||
   grep -Eq 'CoreCommandContext|context\.|snapshot\.|coordinator\.' <<<"$direct_damage_estimate_host_block" ||
   ! grep -Fq "GetCoreCommandDirectDamageEstimateIdentity(" <<<"$direct_damage_estimate_action_block" ||
   grep -Fq "CoreCommandContext" <<<"$direct_damage_estimate_action_block"; then
    echo "::error::DirectDamage threat estimate must receive detached actor/Group/target/spell identity plus snapshot epoch, never the full CoreCommandContext."
    exit 1
fi
echo "[CoreBoundary] PASS: DirectDamage threat estimate receives only detached action identity and snapshot epoch; live Core target/Spell resolution remains owning-Map local."

# The read-only DirectHeal estimator receives only a detached identity and the
# minimal per-hostile threat-row facts it actually consumes.
direct_heal_estimate_runtime_block="$(sed -n '/virtual ThreatImpactEstimate EstimateDirectHealThreatImpact(/,/virtual bool CanCastDirectHeal(/p' "$command_runtime")"
direct_heal_estimate_host_block="$(sed -n '/PartyBotAI::EstimateDirectHealThreatImpact(/,/^}/p' "$party_bot_ai_source")"
direct_heal_estimate_action_block="$(sed -n '/    ThreatImpactEstimate EstimateThreatImpact(/,/    bool IsPossible(/p' "$ROOT/src/game/PlayerBots/Engine/PriestDirectHealAction.h")"
direct_heal_components_block="$(sed -n '/inline ThreatImpactEstimate EstimateDirectHealingThreatComponents(/,/^}/p' "$ROOT/src/game/PlayerBots/CoreThreatImpactEstimator.h")"
direct_heal_action_estimator_block="$(sed -n '/inline ThreatImpactEstimate EstimateSupportedInstantDirectHealThreat(/,/^}/p' "$ROOT/src/game/PlayerBots/CoreThreatImpactEstimator.h")"
direct_heal_estimate_getter="$(sed -n '/GetCoreCommandDirectHealThreatEstimateIdentity(/,/^    }/p' "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h")"
direct_heal_estimate_builder="$(sed -n '/BuildCoreCommandDirectHealThreatEstimateIdentityFromSnapshot(/,/^}/p' "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h")"
if ! grep -Fq "CoreCommandDirectHealThreatEstimateIdentity const&" <<<"$direct_heal_estimate_runtime_block" ||
   ! grep -Fq "CoreCommandDirectHealThreatHostileIdentity" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h" ||
   ! grep -Fq "hasExactlyOneRecipientThreatEntry" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h" ||
   ! grep -Fq "BuildCoreCommandDirectHealThreatEstimateIdentityFromSnapshot(" <<<"$direct_heal_estimate_getter" ||
   ! grep -Fq "PartyMemberSnapshot const& bot" <<<"$direct_heal_estimate_builder" ||
   ! grep -Fq "snapshot.hostiles" <<<"$direct_heal_estimate_builder" ||
   ! grep -Fq "threat.unitGuid == identity.command.recipient.guid" <<<"$direct_heal_estimate_builder" ||
   ! grep -Fq "CoreCommandDirectHealThreatEstimateIdentity const& estimateIdentity" <<<"$direct_heal_estimate_host_block" ||
   grep -Eq 'CoreCommandContext|context\.|snapshot\.|coordinator\.' <<<"$direct_heal_estimate_host_block" ||
   ! grep -Fq "GetCoreCommandDirectHealThreatEstimateIdentity(" <<<"$direct_heal_estimate_action_block" ||
   grep -Fq "CoreCommandContext" <<<"$direct_heal_estimate_action_block" ||
   grep -Fq "PartySnapshot const&" <<<"$direct_heal_components_block" ||
   grep -Fq "snapshot.FindMember" <<<"$direct_heal_components_block" ||
   grep -Fq "snapshot.FindHostile" <<<"$direct_heal_components_block" ||
   ! grep -Fq "estimateIdentity.FindHostile(hostileGuid)" <<<"$direct_heal_components_block" ||
   grep -Fq "PartySnapshot const&" <<<"$direct_heal_action_estimator_block"; then
    echo "::error::DirectHeal threat estimation must consume only detached command/epoch and minimal hostile threat-row projection; full CoreCommandContext/PartySnapshot must not cross the host boundary."
    exit 1
fi
echo "[CoreBoundary] PASS: DirectHeal estimate and Start consume detached DTOs; Engine owns Group/Raid assignment selection, action binding and synchronous rejection rollback."

# Core-backed simulator estimator fixtures must use the same compact snapshot projection,
# never pass full PartySnapshot into the direct-heal threat estimators.
direct_heal_simulator_component_calls="$(grep -Fc 'EstimateDirectHealingThreatComponents(' "$core_combat_simulator_source" || true)"
direct_heal_simulator_action_calls="$(grep -Fc 'EstimateSupportedInstantDirectHealThreat(' "$core_combat_simulator_source" || true)"
direct_heal_simulator_projection_calls="$(grep -Fc 'BuildCoreCommandDirectHealThreatEstimateIdentityFromSnapshot(' "$core_combat_simulator_source" || true)"
if [[ "$direct_heal_simulator_component_calls" -ne 9 ||
      "$direct_heal_simulator_action_calls" -ne 3 ||
      "$direct_heal_simulator_projection_calls" -ne 12 ]]; then
    echo "::error::All simulator direct-heal threat estimator fixtures must use the detached snapshot projection; components=${direct_heal_simulator_component_calls}, action=${direct_heal_simulator_action_calls}, projections=${direct_heal_simulator_projection_calls}."
    exit 1
fi
echo "[CoreBoundary] PASS: all Core-backed simulator direct-heal threat fixtures use the detached projection DTO."

# Group/Raid authority atomically selects exactly one current Heal assignment and
# binds the exact action identity. The owning-Map host must not query assignment
# state or read the Group/Raid registries to decide which responsibility to run.
heal_authority_source="$ROOT/src/game/PlayerBots/Engine/GroupRaidAssignmentAuthority.h"
heal_engine_action_source="$ROOT/src/game/PlayerBots/Engine/PriestDirectHealAction.h"
heal_start_dto_block="$(sed -n '/struct CoreCommandDirectHealStartIdentity/,/^};/p' "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h")"
heal_bind_block="$(sed -n '/AuthorityResult BindInFlightHealAction(/,/^    }/p' "$heal_authority_source")"
heal_engine_prepare_block="$(sed -n '/static bool PrepareGroupRaidStartIdentity(/,/^    }/p' "$heal_engine_action_source")"
if ! grep -Fq "AssignmentEventKind::BindAction" <<<"$heal_bind_block" ||
   ! grep -Fq "lifecycle.state != AssignmentState::InFlight" <<<"$heal_bind_block" ||
   ! grep -Fq "matchingCount != 1u" <<<"$heal_bind_block" ||
   ! grep -Fq "owner->mapObservation.bindingGeneration != ownerBinding" <<<"$heal_bind_block" ||
   ! grep -Fq "CoreCommandDirectHealStartIdentity" <<<"$heal_start_dto_block" ||
   ! grep -Fq "assignmentGeneration" <<<"$heal_start_dto_block" ||
   ! grep -Fq "BindInFlightHealAction(" <<<"$heal_engine_prepare_block" ||
   ! grep -Fq "GroupRaid::CopyCurrentCompleteGroupRoster" <<<"$heal_engine_prepare_block" ||
   ! grep -Fq "GroupRaid::CopyCurrentGroupRaidObservation" <<<"$heal_engine_prepare_block"; then
    echo "::error::DirectHeal assignment selection/BindAction must remain an atomic Engine/GroupRaid-authority responsibility with a detached Start receipt."
    exit 1
fi
echo "[CoreBoundary] PASS: DirectHeal assignment selection and BindAction are Engine/GroupRaid-authority owned; Core Start receives only the detached receipt."

# DirectDamage live preflight must consume only a detached actor/Group/target DTO.
direct_damage_identity_header="$ROOT/src/game/PlayerBots/Engine/DecisionContext.h"
direct_damage_runtime_block="$(sed -n '/virtual bool CanCastDirectDamage(/,/virtual bool StartDirectDamage(/p' "$command_runtime")"
direct_damage_preflight_block="$(sed -n '/PartyBotAI::GetDirectDamagePreflightRejectionReason(/,/^}/p' "$partybot_ai_source")"
direct_damage_possible_block="$(sed -n '/    bool IsPossible(/,/    bool IsUseful(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
direct_damage_validate_block="$(sed -n '/ActionExecutionResult ValidateCoreCommand(/,/ActionExecutionResult ExecuteCoreCommand(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
if ! grep -Fq "struct CoreCommandDirectDamageIdentity" "$direct_damage_identity_header" ||
   ! grep -Fq "CoreCommandGroupActorIdentity actor;" "$direct_damage_identity_header" ||
   ! grep -Fq "Guid mainTankGuid = 0;" "$direct_damage_identity_header" ||
   ! grep -Fq "Guid targetGuid = 0;" "$direct_damage_identity_header" ||
   ! grep -Fq "GetCoreCommandDirectDamageIdentity(" "$direct_damage_identity_header" ||
   ! grep -Fq "CoreCommandDirectDamageIdentity const&" <<<"$direct_damage_runtime_block" ||
   ! grep -Fq "CoreCommandDirectDamageIdentity const& identity" "$ROOT/src/game/PlayerBots/PartyBotAI.h" ||
   ! grep -Fq "CoreCommandDirectDamageIdentity const& identity" <<<"$direct_damage_preflight_block" ||
   ! grep -Fq "group->GetLifetimeGeneration() != groupActor.groupLifetimeGeneration" <<<"$direct_damage_preflight_block" ||
   ! grep -Fq "GetDpsMainTankAssistPreflightRejectionReason(" <<<"$direct_damage_preflight_block" ||
   ! grep -Fq "IsLiveCrowdControlProtected(hostile)" <<<"$direct_damage_preflight_block" ||
   ! grep -Fq "CanTryToCastSpell(hostile, spell)" <<<"$direct_damage_preflight_block" ||
   grep -Eq 'CoreCommandContext|context\.|snapshot\.|coordinator\.' <<<"$direct_damage_preflight_block" ||
   ! grep -Fq "GetCoreCommandDirectDamageIdentity(" <<<"$direct_damage_validate_block" ||
   grep -Fq "CoreCommandContext" <<<"$direct_damage_validate_block" ||
   ! grep -Fq "static_cast<std::uint32_t>(" <<<"$direct_damage_possible_block" ||
   ! grep -Fq "context.nowMs - context.snapshot.capturedAtMs) > 250u" <<<"$direct_damage_possible_block" ||
   ! grep -Fq 'priest_smite_direct_damage_snapshot_stale' <<<"$direct_damage_possible_block" ||
   grep -Fq "capturedAtMs" <<<"$direct_damage_preflight_block" ||
   ! grep -Fq "context.GetCoreCommandDirectDamageIdentity(" "$core_combat_simulator_source"; then
    echo "::error::DirectDamage live preflight must receive detached actor/Group/target identity; snapshot policy remains in Engine and live Core checks remain on the owning Map."
    exit 1
fi
echo "[CoreBoundary] PASS: DirectDamage preflight consumes detached identity; Engine retains snapshot candidate policy and the owning-Map host retains live Group-generation, MainTank, target, CC and Core cast checks."

# DirectHeal preflight transports detached actor/Group/recipient/spell identity.
direct_heal_simulator_call_count="$(grep -Fc 'CanCastDirectHeal(' "$core_combat_simulator_source" || true)"
direct_heal_simulator_dto_count="$(grep -Fc 'GetCoreCommandDirectHealIdentity(' "$core_combat_simulator_source" || true)"
if [[ "$direct_heal_simulator_call_count" -ne "$direct_heal_simulator_dto_count" ]]; then
    echo "::error::Every Core simulator DirectHeal preflight must use the detached actor/Group/recipient/spell identity DTO."
    exit 1
fi
direct_heal_runtime_block="$(sed -n '/virtual bool CanCastDirectHeal(/,/virtual bool StartDirectHeal(/p' "$command_runtime")"
direct_heal_start_runtime_block="$(sed -n '/virtual bool StartDirectHeal(/,/virtual ThreatImpactEstimate EstimateDirectDamageThreatImpact(/p' "$command_runtime")"
direct_heal_preflight_block="$(sed -n '/^bool PartyBotAI::CanCastDirectHeal(/,/^}/p' "$partybot_ai_source")"
direct_heal_estimate_block="$(sed -n '/^PartyBotEngine::ThreatImpactEstimate PartyBotAI::EstimateDirectHealThreatImpact(/,/^}/p' "$partybot_ai_source")"
direct_heal_start_block="$(sed -n '/^bool PartyBotAI::StartDirectHeal(/,/^}/p' "$partybot_ai_source")"
direct_heal_validate_block="$(sed -n '/ActionExecutionResult ValidateCoreCommand(/,/ActionExecutionResult ExecuteCoreCommand(/p' "$ROOT/src/game/PlayerBots/Engine/PriestDirectHealAction.h")"
if ! grep -Fq "struct CoreCommandDirectHealIdentity" "$direct_damage_identity_header" ||
   ! grep -Fq "CoreCommandGroupActorIdentity actor;" "$direct_damage_identity_header" ||
   ! grep -Fq "CoreCommandGroupMemberIdentity recipient;" "$direct_damage_identity_header" ||
   ! grep -Fq "GetCoreCommandDirectHealIdentity(" "$direct_damage_identity_header" ||
   ! grep -Fq "CoreCommandDirectHealIdentity const&" <<<"$direct_heal_runtime_block" ||
   ! grep -Fq "CoreCommandDirectHealIdentity const& identity" "$party_bot_ai_header" ||
   ! grep -Fq "CoreCommandDirectHealIdentity const& identity" <<<"$direct_heal_preflight_block" ||
   ! grep -Fq "group->GetLifetimeGeneration() != groupActor.groupLifetimeGeneration" <<<"$direct_heal_preflight_block" ||
   ! grep -Fq "target->GetGroup() != group" <<<"$direct_heal_preflight_block" ||
   ! grep -Fq "target->GetMap() != map" <<<"$direct_heal_preflight_block" ||
   ! grep -Fq "IsSupportedSingleTargetDirectHealSpellShape(spell)" <<<"$direct_heal_preflight_block" ||
   ! grep -Fq "CanTryToCastSpell(target, spell)" <<<"$direct_heal_preflight_block" ||
   grep -Eq 'CoreCommandContext|context\.|snapshot\.|coordinator\.' <<<"$direct_heal_preflight_block" ||
   ! grep -Fq "GetCoreCommandDirectHealIdentity(" <<<"$direct_heal_validate_block" ||
   grep -Fq "CoreCommandContext" <<<"$direct_heal_validate_block" ||
   ! grep -Fq "CoreCommandDirectHealThreatEstimateIdentity const& estimateIdentity" <<<"$direct_heal_estimate_block" ||
   grep -Eq 'CoreCommandContext|context\.|snapshot\.|coordinator\.' <<<"$direct_heal_estimate_block" ||
   ! grep -Fq "CoreCommandDirectHealStartIdentity const&" <<<"$direct_heal_start_runtime_block" ||
   ! grep -Fq "CoreCommandDirectHealStartIdentity const& identity" "$party_bot_ai_header" ||
   ! grep -Fq "CoreCommandDirectHealStartIdentity const& identity" <<<"$direct_heal_start_block" ||
   grep -Eq 'CoreCommandContext|context|snapshot|coordinator|GroupRosterRegistry|GroupRaidObservationRegistry|CopyInFlightAssignmentsForOwner|AssignmentEvent|BindAction' <<<"$direct_heal_start_block" ||
   ! grep -Fq "BindInFlightHealAction(" "$ROOT/src/game/PlayerBots/Engine/PriestDirectHealAction.h" ||
   ! grep -Fq "CoreActionRejected" "$ROOT/src/game/PlayerBots/Engine/PriestDirectHealAction.h" ||
   ! grep -Fq "authority->ApplyEvent(rejected)" "$ROOT/src/game/PlayerBots/Engine/PriestDirectHealAction.h" ||
   ! grep -Fq "CoreCommandDirectHealStartIdentity" "$ROOT/src/game/PlayerBots/Engine/DecisionContext.h"; then
    echo "::error::DirectHeal live preflight must consume detached actor/Group/recipient/spell identity while Engine owns snapshot eligibility and the owning-Map host owns live recipient and Core cast checks."
    exit 1
fi
echo "[CoreBoundary] PASS: DirectHeal estimate/preflight/Start use detached DTOs; Engine owns snapshot eligibility, Group/Raid assignment selection, BindAction and rejection rollback; Core host owns live validation and ordinary cast dispatch."

creature_source="$ROOT/src/game/Objects/Creature.cpp"
player_header="$ROOT/src/game/Objects/Player.h"
session_header="$ROOT/src/game/Server/WorldSession.h"
session_source="$ROOT/src/game/Server/WorldSession.cpp"
player_ai_header="$ROOT/src/game/AI/PlayerAI.h"
bot_ai_header="$ROOT/src/game/PlayerBots/PlayerBotAI.h"
session_context_header="$ROOT/src/game/Server/SessionOwnedAIContext.h"
bot_mgr_header="$ROOT/src/game/PlayerBots/PlayerBotMgr.h"
character_handler_source="$ROOT/src/game/Handlers/CharacterHandler.cpp"
battleground_source="$ROOT/src/game/Battlegrounds/BattleGround.cpp"
battleground_reward_block="$(sed -n '/^void BattleGround::RewardMark(/,/^}/p' "$battleground_source")"
if grep -nE 'PlayerBotMgr|PlayerBotAI|PlayerBotEntry|sPlayerBotMgr|GetBot\(' "$player_source" "$player_header"; then
    echo "::error::Generic Player code must not inspect PlayerBotEntry or depend on Bot manager/AI types."
    exit 1
fi
if grep -nE '\bIsBot(Session)?[[:space:]]*\(' "$player_source" "$player_header" "$session_header" "$session_source" "$session_context_header" ||
   ! grep -Fq "GetSession()->ShouldMarkItemUseSpellClientStarted(" "$player_source" ||
   ! grep -Fq "GetSession()->CanLoadCharacterForSession(" "$player_source" ||
   ! grep -Fq "GetSession()->CanChangeCharacterRace(" "$player_source" ||
   ! grep -Fq "GetSession()->GetSessionOwnedAI()" "$player_source" ||
   ! grep -Fq "PlayerAI* GetSessionOwnedAI() const;" "$session_header" ||
   ! grep -Fq "bool HasSessionOwnedContext() const" "$session_header" ||
   ! grep -Fq "std::shared_ptr<SessionOwnedAIContext> m_sessionOwnedContext;" "$session_header" ||
   ! grep -Fq "PlayerAI* WorldSession::GetSessionOwnedAI() const" "$session_source" ||
   ! grep -Fq "virtual void BeforeAddToMap(Player* /*player*/) {}" "$player_ai_header" ||
   ! grep -Fq "virtual void OnPlayerLogin() {}" "$player_ai_header"; then
    echo "::error::Player lifecycle must use the generic Session-owned PlayerAI interface."
    exit 1
fi

# Keep the real DB-login callback, pre-Map callback and later dungeon-reset
# fallback ordered. The simulator drives this exact LoadFromDB path.
load_from_db_block="$(sed -n '/^bool Player::LoadFromDB(ObjectGuid guid,/,/^}/p' "$player_source")"
handle_player_login_block="$(sed -n '/^void WorldSession::HandlePlayerLogin(/,/^}/p' "$character_handler_source")"

if ! grep -Fq 'if (PlayerAI* sessionAI = GetSession()->GetSessionOwnedAI())' <<<"$load_from_db_block"; then
    echo "::error::LoadFromDB no longer resolves the generic Session-owned PlayerAI before its Map-add path."
    exit 1
fi
if ! grep -Fq 'sessionAI->BeforeAddToMap(this);' <<<"$load_from_db_block"; then
    echo "::error::LoadFromDB no longer invokes Session-owned BeforeAddToMap."
    exit 1
fi
if ! grep -Fq 'pCurrChar->LoadFromDB(playerGuid, holder)' <<<"$handle_player_login_block"; then
    echo "::error::CharacterHandler no longer calls Player::LoadFromDB for the DB-backed login."
    exit 1
fi
if ! grep -Fq 'pCurrChar->GetMap()->Add(pCurrChar)' <<<"$handle_player_login_block"; then
    echo "::error::CharacterHandler no longer inserts the loaded Player into its selected Map."
    exit 1
fi

# These production branches are intentionally checked against the whole source
# file to avoid brittle nested-sed extraction of a long LoadFromDB method.
if ! grep -Fq 'if (!state || state->GetInstanceId() != instanceId)' "$player_source"; then
    echo "::error::Player::LoadFromDB lost its missing/stale dungeon-state gate."
    exit 1
fi
if ! grep -Fq 'else if (GetMapId() == MAP_NAXXRAMAS)' "$player_source"; then
    echo "::error::Player::LoadFromDB lost the Naxxramas safe-location fallback branch."
    exit 1
fi
if ! grep -Fq 'Relocate(3362.15f, -3379.35f, 144.782f, 6.28319f);' "$player_source"; then
    echo "::error::Naxxramas fallback coordinates changed; review the client-build-specific safe location."
    exit 1
fi
if ! grep -Fq 'SetLocationMapId(MAP_EASTERN_KINGDOMS);' "$player_source"; then
    echo "::error::Naxxramas fallback no longer relocates the Player to Eastern Kingdoms."
    exit 1
fi
if ! grep -Fq 'dungeonFallbackAI->beforeAddMapId == MAP_NAXXRAMAS' "$core_combat_simulator_source"; then
    echo "::error::Dungeon fallback fixture no longer proves BeforeAddToMap observed the original Naxxramas location."
    exit 1
fi
if ! grep -Fq 'dungeonFallbackAI->loginMapId == MAP_EASTERN_KINGDOMS' "$core_combat_simulator_source"; then
    echo "::error::Dungeon fallback fixture no longer proves OnPlayerLogin observed the fallback continent."
    exit 1
fi
if ! grep -Fq 'dungeonFallbackSeeded' "$core_combat_simulator_source"; then
    echo "::error::Dungeon fallback fixture no longer verifies the stale saved character instance."
    exit 1
fi
if ! grep -Fq 'dungeonFallbackNoPersonalBind' "$core_combat_simulator_source"; then
    echo "::error::Dungeon fallback fixture no longer verifies the missing personal/group bind."
    exit 1
fi
if ! grep -Fq 'dungeonFallbackRetired' "$core_combat_simulator_source"; then
    echo "::error::Dungeon fallback fixture no longer retires the Session and PlayerAI."
    exit 1
fi
if ! grep -Fq 'dungeonFallbackPassed && ordinarySessionRegistered' "$core_combat_simulator_source"; then
    echo "::error::Dungeon fallback fixture is not part of the DB-backed login aggregate pass gate."
    exit 1
fi

before_add_line="$(awk 'index($0, "sessionAI->BeforeAddToMap(this);") { print NR; exit }' "$player_source")"
instance_state_line="$(awk 'index($0, "DungeonPersistentState* state = GetBoundInstanceSaveForSelfOrGroup(GetMapId());") { print NR; exit }' "$player_source")"
if [[ -z "$before_add_line" || -z "$instance_state_line" ]]; then
    echo "::error::Unable to locate BeforeAddToMap and dungeon persistent-state validation in Player.cpp."
    exit 1
fi
if (( before_add_line >= instance_state_line )); then
    echo "::error::BeforeAddToMap must execute before dungeon persistent-state validation/fallback."
    exit 1
fi

db_load_line="$(awk 'index($0, "pCurrChar->LoadFromDB(playerGuid, holder)") { print NR; exit }' "$character_handler_source")"
map_add_line="$(awk 'index($0, "pCurrChar->GetMap()->Add(pCurrChar)") { print NR; exit }' "$character_handler_source")"
if [[ -z "$db_load_line" || -z "$map_add_line" ]]; then
    echo "::error::Unable to locate LoadFromDB and Map::Add calls in CharacterHandler.cpp."
    exit 1
fi
if (( db_load_line >= map_add_line )); then
    echo "::error::Character login must complete LoadFromDB (including BeforeAddToMap and dungeon fallback) before adding the Player to its Map."
    exit 1
fi
echo "[CoreBoundary] PASS: DB-backed LoadFromDB executes BeforeAddToMap before the missing/stale dungeon persistent-state fallback, and the simulator verifies Naxx safe-location recovery before Map::Add."

# Population-area AI must bind the Player to the exact destination Map and
# continent instance it sampled; changing only the scalar map ID is insufficient.
populate_area_block="$(sed -n '/^void PopulateAreaBotAI::BeforeAddToMap(/,/^}/p' "$playerbot_ai_source")"
populate_area_fixture="$(sed -n '/^bool RunPopulateAreaMapBindingSmokeTest()/,/^}/p' "$core_combat_simulator_source")"
if ! grep -Fq 'sMapMgr.GetContinentInstanceId(_map, _x, _y)' <<<"$populate_area_block" ||
   ! grep -Fq 'player->SetLocationInstanceId(targetInstanceId);' <<<"$populate_area_block" ||
   ! grep -Fq 'Map* map = sMapMgr.CreateMap(_map, player);' <<<"$populate_area_block" ||
   ! grep -Fq 'player->SetMap(map);' <<<"$populate_area_block" ||
   ! grep -Fq 'for (uint32 attempt = 0; attempt < 64 && !positionFound; ++attempt)' <<<"$populate_area_block" ||
   ! grep -Fq 'player->SetLocationInstanceId(originalInstanceId);' <<<"$populate_area_block" ||
   grep -Fq 'while (!map->GetWalkRandomPosition' <<<"$populate_area_block" ||
   grep -Fq 'player->SetLocationMapId(_map);' <<<"$populate_area_block" ||
   ! grep -Fq 'player->GetMap() == expectedMap' <<<"$populate_area_fixture" ||
   ! grep -Fq 'player->GetMap()->GetInstanceId() == targetInstanceId' <<<"$populate_area_fixture" ||
   ! grep -Fq 'RunPopulateAreaMapBindingSmokeTest()' "$core_combat_simulator_source"; then
    echo "::error::PopulateAreaBotAI must bind its Player to the destination Map/continent instance and retain the Core-backed identity fixture."
    exit 1
fi
echo "[CoreBoundary] PASS: PopulateAreaBotAI binds the Player to the destination Map and continent instance; Core-backed identity fixture is required."

# Socketless packet delivery is a generic PlayerAI callback, not a concrete Bot cast.
if grep -nE 'PlayerBotAI|GetBot\(\)->ai' "$session_source" ||
   ! grep -Fq '#include "PlayerAI.h"' "$session_source" ||
   ! grep -Fq 'class WorldPacket;' "$player_ai_header" ||
   ! grep -Fq 'virtual void OnPacketReceived(WorldPacket const* /*packet*/) {}' "$player_ai_header" ||
   ! grep -Fq 'void OnPacketReceived(WorldPacket const* /*packet*/) override {}' "$bot_ai_header"; then
    echo "::error::WorldSession packet forwarding must use the generic PlayerAI callback; Bot AI may only override it."
    exit 1
fi

# Character login must use the generic Session save capability, not Bot manager policy.
if grep -nE "PlayerBotMgr|sPlayerBotMgr|IsSavingAllowed|GetBot\\(|SetBot\\(" "$character_handler_source" ||
   ! grep -Fq "if (!CanSavePlayerData())" "$character_handler_source" ||
   ! grep -Fq "bool CanSavePlayerData() const;" "$session_header"; then
    echo "::error::Character login save policy must use WorldSession::CanSavePlayerData and must not depend on PlayerBotMgr."
    exit 1
fi
echo "[CoreBoundary] PASS: Character login uses the generic WorldSession save-capability contract."

# WorldSession delegates session-host policy through an optional value-only provider.
world_session_policy_header="$ROOT/src/game/Server/WorldSessionPolicy.h"
session_policy_world_header="$ROOT/src/game/World.h"
session_policy_world_source="$ROOT/src/game/World.cpp"
session_policy_bot_mgr_source="$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp"
session_account_auth_block="$(sed -n '/^bool PlayerBotMgr::CanLoadCharacterForSession(/,/^}/p' "$session_policy_bot_mgr_source")"
if grep -nE "PlayerBotMgr|sPlayerBotMgr|ForceAccountConnection|IsSavingAllowed|IsChatBot" "$session_source" ||
   grep -nF 'PlayerBotMgr.h' "$session_source" ||
   ! grep -Fq '#include "WorldSessionPolicy.h"' "$session_source" ||
   ! grep -Fq "WorldSessionPolicy const* m_sessionPolicy;" "$session_header" ||
   ! grep -Fq "void SetSessionPolicy(WorldSessionPolicy const* policy);" "$session_header" ||
   ! grep -Fq "virtual bool CanSavePlayerData(bool hasSessionOwnedContext) const = 0;" "$world_session_policy_header" ||
   ! grep -Fq "virtual bool ShouldMarkItemUseSpellClientStarted(" "$world_session_policy_header" ||
   ! grep -Fq "virtual bool CanLoadCharacterForSession(" "$world_session_policy_header" ||
   ! grep -Fq "virtual bool CanChangeCharacterRace(" "$world_session_policy_header" ||
   ! grep -Fq "bool ShouldMarkItemUseSpellClientStarted(uint32 playerGuid) const;" "$session_header" ||
   ! grep -Fq "bool CanLoadCharacterForSession(uint32 playerGuid, uint32 databaseAccountId) const;" "$session_header" ||
   ! grep -Fq "bool CanChangeCharacterRace(uint32 playerGuid) const;" "$session_header" ||
   ! grep -Fq "bool WorldSession::ShouldMarkItemUseSpellClientStarted(uint32 playerGuid) const" "$session_source" ||
   ! grep -Fq "bool WorldSession::CanLoadCharacterForSession(" "$session_source" ||
   ! grep -Fq "bool WorldSession::CanChangeCharacterRace(uint32 playerGuid) const" "$session_source" ||
   ! grep -Fq "virtual bool CanReceiveBattlegroundReward(" "$world_session_policy_header" ||
   ! grep -Fq "bool CanReceiveBattlegroundReward(uint32 playerGuid) const;" "$session_header" ||
   ! grep -Fq "bool WorldSession::CanReceiveBattlegroundReward(uint32 playerGuid) const" "$session_source" ||
   ! grep -Fq "bool PlayerBotMgr::CanReceiveBattlegroundReward(" "$session_policy_bot_mgr_source" ||
   ! grep -Fq "return iter == m_bots.end() || !iter->second;" "$session_policy_bot_mgr_source" ||
   ! grep -Fq "CanReceiveBattlegroundReward(pPlayer->GetGUIDLow())" <<<"$battleground_reward_block" ||
   grep -nE '\bIsBot(Session)?[[:space:]]*\(' <<<"$battleground_reward_block" ||
   ! grep -Fq "botBattlegroundRewardDenied" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "ordinaryBattlegroundRewardAllowed" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "genericContextBattlegroundRewardAllowed" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "bool PlayerBotMgr::CanLoadCharacterForSession(" "$session_policy_bot_mgr_source" ||
   ! grep -Fq "auto const iter = m_bots.find(playerGuid);" <<<"$session_account_auth_block" ||
   ! grep -Fq "iter->second->playerGUID == playerGuid" <<<"$session_account_auth_block" ||
   ! grep -Fq "iter->second->accountId == sessionAccountId" <<<"$session_account_auth_block" ||
   ! grep -Fq "iter->second->state != PB_STATE_OFFLINE" <<<"$session_account_auth_block" ||
   ! grep -Fq "IsPermanentBot(pPlayer->GetGUIDLow())" "$session_policy_bot_mgr_source" ||
   ! grep -Fq "return databaseAccountId == sessionAccountId;" "$world_session_policy_header" ||
   ! grep -Fq "ShouldMarkItemUseSpellClientStarted(" "$session_source" ||
   ! grep -Fq "CanLoadCharacterForSession(" "$session_source" ||
   ! grep -Fq "CanChangeCharacterRace(" "$session_source" ||
   ! grep -Fq "return !hasSessionOwnedContext;" "$world_session_policy_header" ||
   ! grep -Fq "bool WorldSession::CanSavePlayerData() const" "$session_source" ||
   ! grep -Fq "m_sessionPolicy->CanSavePlayerData(HasSessionOwnedContext())" "$session_source" ||
   ! grep -Fq "bool PlayerBotMgr::CanSavePlayerData(bool hasSessionOwnedContext) const" "$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp" ||
   ! grep -Fq "virtual bool ShouldKeepSessionAlive(uint32 accountId, bool hasSessionOwnedContext," "$world_session_policy_header" ||
   ! grep -Fq "virtual bool CanProcessPacketsWithoutSocket(uint32 playerGuid) const = 0;" "$world_session_policy_header" ||
   ! grep -Fq "class PlayerBotMgr : public WorldSessionPolicy" "$bot_mgr_header" ||
   ! grep -Fq '#include "WorldSessionPolicy.h"' "$bot_mgr_header" ||
   ! grep -Fq 'WorldSessionPolicy const* m_sessionPolicyProvider = nullptr;' "$session_policy_world_header" ||
   ! grep -Fq 'void SetSessionPolicyProvider(WorldSessionPolicy const* policy)' "$session_policy_world_header" ||
   ! grep -Fq 'sWorld.SetSessionPolicyProvider(&playerBotMgr);' "$master_source" ||
   ! grep -Fq 's->SetSessionPolicy(m_sessionPolicyProvider);' "$session_policy_world_source" ||
   grep -Fq 'session->SetSessionPolicy(this);' "$session_policy_bot_mgr_source"; then
    echo "::error::WorldSession host policy must be generic, optional and scalar-only; the composition root injects one provider and World attaches it to every session."
    exit 1
fi
echo "[CoreBoundary] PASS: WorldSession delegates save/keep-alive/socketless-packet policy through the optional scalar WorldSessionPolicy seam."

# The generic WorldSession owns only a neutral context, not PlayerBotEntry state.
if grep -nE 'PlayerBotEntry|GetBot\(|SetBot\(|PB_STATE_|requestRemoval|m_bot' "$session_header" "$session_source" ||
   ! grep -Fq 'class SessionOwnedAIContext;' "$session_header" ||
   ! grep -Fq 'std::shared_ptr<SessionOwnedAIContext> m_sessionOwnedContext;' "$session_header" ||
   ! grep -Fq 'virtual PlayerAI* GetPlayerAI() const = 0;' "$session_context_header" ||
   grep -nE '\bIsBot(Session)?[[:space:]]*\(' "$session_context_header" "$bot_mgr_header" ||
   ! grep -Fq 'virtual bool IsOffline() const = 0;' "$session_context_header" ||
   ! grep -Fq 'virtual bool IsOffline() const = 0;' "$session_context_header" ||
   ! grep -Fq 'virtual void RequestRemoval() = 0;' "$session_context_header" ||
   ! grep -Fq 'struct PlayerBotEntry : public SessionOwnedAIContext' "$bot_mgr_header" ||
   ! grep -Fq 'bool IsOffline() const override { return state == PB_STATE_OFFLINE; }' "$bot_mgr_header" ||
   ! grep -Fq 'void RequestRemoval() override { requestRemoval = true; }' "$bot_mgr_header"; then
    echo "::error::WorldSession must access Bot lifecycle only through SessionOwnedAIContext; concrete Bot entry state belongs to the PlayerBot host."
    exit 1
fi

# The simulator must use the generic session context contract as production does.
if grep -nE "GetBot\\(|SetBot\\(" "$core_combat_simulator_source"; then
    echo "::error::CoreCombatSimulator must not call retired WorldSession Bot-entry accessors."
    exit 1
fi
if ! grep -Fq "SetSessionOwnedContext" "$core_combat_simulator_source" ||
   ! grep -Fq "GetSessionOwnedAI()" "$core_combat_simulator_source" ||
   ! grep -Fq "HasSessionOwnedAIContext(Player const* player)" "$core_combat_simulator_source" ||
   ! grep -Fq "exactBotAccountAuthorized" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "unrelatedCharacterAccountDenied" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "wrongSessionAccountDenied" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "ordinaryItemClientOriginAllowed" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "ordinaryRaceChangeAllowed" <<<"$session_policy_fixture_block" ||
   grep -nE '\bIsBot(Session)?[[:space:]]*\(' "$core_combat_simulator_source"; then
    echo "::error::CoreCombatSimulator must exercise neutral session-origin/mutability policy and exact GUID/account authorization without Bot identity helpers."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator Bot session fixtures use only the generic SessionOwnedAIContext API."

# Forced socket-loss cleanup must follow the neutral session-owned AI lifecycle,
# not branch on whether the attached AI happens to identify as a Bot.
forced_logout_block="$(sed -n '/^bool WorldSession::ForcePlayerLogoutDelay(/,/^}/p' "$session_source")"
if ! grep -Fq 'if (HasSessionOwnedContext())' <<<"$forced_logout_block" ||
   grep -Fq 'if (IsBot())' <<<"$forced_logout_block"; then
    echo "::error::Forced logout cleanup must use generic SessionOwnedAIContext presence, not Bot identity."
    exit 1
fi
echo "[CoreBoundary] PASS: forced logout cleanup is keyed by the generic SessionOwnedAIContext."

# World delegates host lifecycle to a neutral, injected service. Bot-specific
# config registration and manager access belong to the composition root/host.
world_source="$ROOT/src/game/World.cpp"
world_header="$ROOT/src/game/World.h"
world_lifecycle_header="$ROOT/src/game/Server/WorldLifecycleService.h"
master_source="$ROOT/src/mangosd/Master.cpp"
bot_mgr_source="$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp"
misc_handler_source="$ROOT/src/game/Handlers/MiscHandler.cpp"
world_lifecycle_simulator="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
bot_config_identifiers=(
    CONFIG_BOOL_PLAYER_BOT_SHOW_IN_WHO_LIST
    CONFIG_BOOL_PARTY_BOT_SKIP_CHECKS
    CONFIG_UINT32_PARTY_BOT_MAX_BOTS
    CONFIG_UINT32_PARTY_BOT_AUTO_EQUIP
    CONFIG_UINT32_BATTLE_BOT_AUTO_EQUIP
    CONFIG_UINT32_PARTY_BOT_RANDOM_GEAR_LEVEL_DIFFERENCE
)
for config_key in "${bot_config_identifiers[@]}"; do
    if grep -nF "$config_key" "$world_header" "$world_source" "$world_lifecycle_header"; then
        echo "::error::Bot-only config key $config_key leaked into generic World/lifecycle code."
        exit 1
    fi
    if grep -R -nF --include='*.cpp' --include='*.h' "$config_key" "$ROOT/src/game/PlayerBots"; then
        echo "::error::Retired World config enum $config_key remains in Bot C++ sources; use PlayerBotMgr-owned settings."
        exit 1
    fi
done
if grep -nE 'PlayerBotMgr|sPlayerBotMgr|PlayerBotAutoEquip|PlayerBot.ShowInWhoList|PartyBot.MaxBots|PartyBot.SkipChecks|PartyBot.AutoEquip|BattleBot.AutoEquip|PartyBot.RandomGearLevelDifference' "$world_source" ||
   ! grep -Fq '#include "Server/WorldLifecycleService.h"' "$world_source" ||
   ! grep -Fq 'WorldLifecycleService* m_lifecycleService = nullptr;' "$world_header" ||
   ! grep -Fq 'void SetLifecycleService(WorldLifecycleService* service)' "$world_header" ||
   ! grep -Fq 'virtual void OnWorldConfigLoaded() {}' "$world_lifecycle_header" ||
   grep -Fq 'OnWorldConfigLoaded(World& world)' "$world_lifecycle_header" ||
   ! grep -Fq 'virtual void OnWorldDataLoaded() {}' "$world_lifecycle_header" ||
   ! grep -Fq 'virtual void OnWorldUpdate(std::uint32_t) {}' "$world_lifecycle_header" ||
   ! grep -Fq 'virtual void OnWorldShutdown() {}' "$world_lifecycle_header" ||
   grep -nE 'PlayerBot|PartyBot|BattleBot|Engine|class World;' "$world_lifecycle_header"; then
    echo "::error::World lifecycle must remain a neutral no-argument config notification with no Bot policy in generic World."
    exit 1
fi
lifecycle_guard_count="$(grep -Fc 'if (m_lifecycleService)' "$world_source" || true)"
if [[ "$lifecycle_guard_count" -ne 6 ]]; then
    echo "::error::Every optional World lifecycle dispatch must remain null-guarded (expected six guards, found $lifecycle_guard_count)."
    exit 1
fi
if ! grep -Fq 'm_lifecycleService->OnWorldConfigLoaded()' "$world_source" ||
   grep -Fq 'OnWorldConfigLoaded(*this)' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldDataLoaded()' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldUpdate(diff)' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldMapUpdateStarting()' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldMapUpdateFinished()' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldShutdown()' "$world_source"; then
    echo "::error::World is missing a required neutral lifecycle callback."
    exit 1
fi
if ! grep -Fq 'bool RunWorldLifecycleServiceContractSmokeTest()' "$world_lifecycle_simulator" ||
   ! grep -Fq 'WorldLifecycleService noOpService;' "$world_lifecycle_simulator" ||
   ! grep -Fq 'partialService.OnWorldUpdate(37u);' "$world_lifecycle_simulator" ||
   ! grep -Fq 'if (!RunWorldLifecycleServiceContractSmokeTest())' "$world_lifecycle_simulator" ||
   ! grep -Fq '#include "PlayerBots/PlayerBotMgr.h"' "$master_source" ||
   ! grep -Fq 'sWorld.SetLifecycleService(&playerBotMgr);' "$master_source" ||
   ! grep -Fq 'sWorld.SetSessionPolicyProvider(&playerBotMgr);' "$master_source" ||
   ! grep -Fq 'class PlayerBotMgr : public WorldSessionPolicy, public WorldLifecycleService' "$bot_mgr_header" ||
   ! grep -Fq 'void OnWorldConfigLoaded() override;' "$bot_mgr_header" ||
   ! grep -Fq 'void PlayerBotMgr::LoadHostConfig()' "$bot_mgr_source" ||
   ! grep -Fq 'void PlayerBotMgr::OnWorldConfigLoaded()' "$bot_mgr_source" ||
   ! grep -Fq 'LoadHostConfig();' "$bot_mgr_source" ||
   ! grep -Fq 'void PlayerBotMgr::OnWorldDataLoaded()' "$bot_mgr_source" ||
   ! grep -Fq 'void PlayerBotMgr::OnWorldUpdate(uint32 diff)' "$bot_mgr_source" ||
   ! grep -Fq 'void PlayerBotMgr::OnWorldShutdown()' "$bot_mgr_source"; then
    echo "::error::The composition root must inject generic lifecycle and session-policy providers; the Bot host must implement their neutral contracts."
    exit 1
fi
if ! grep -Fq 'WorldSessionPolicy const* m_sessionPolicyProvider = nullptr;' "$world_header" ||
   ! grep -Fq 'void SetSessionPolicyProvider(WorldSessionPolicy const* policy)' "$world_header" ||
   ! grep -Fq 's->SetSessionPolicy(m_sessionPolicyProvider);' "$world_source" ||
   ! grep -Fq 'ShouldIncludeSessionOwnedPlayersInWhoList() const { return false; }' "$ROOT/src/game/Server/WorldSessionPolicy.h" ||
   ! grep -Fq 'bool WorldSession::ShouldIncludeSessionOwnedPlayersInWhoList() const' "$ROOT/src/game/Server/WorldSession.cpp" ||
   ! grep -Fq 'ShouldIncludeSessionOwnedPlayersInWhoList() const override { return m_confShowInWhoList; }' "$bot_mgr_header" ||
   ! grep -Fq 'task.includeSessionOwnedPlayers = ShouldIncludeSessionOwnedPlayersInWhoList();' "$misc_handler_source" ||
   ! grep -Fq 'pPlayer->GetSession()->HasSessionOwnedContext()' "$misc_handler_source" ||
   grep -nE 'CONFIG_BOOL_PLAYER_BOT_SHOW_IN_WHO_LIST|showBotsInWhoList|pPlayer->IsBot\(\)' "$misc_handler_source"; then
    echo "::error::Who List visibility must consume a copied neutral session-policy capability, not World Bot config or Bot identity."
    exit 1
fi
for setting in 'm_confShowInWhoList = sConfig.GetBoolDefault("PlayerBot.ShowInWhoList", false)' 'm_confMaxPartyBots = sConfig.GetIntDefault("PartyBot.MaxBots", 0)' 'm_confSkipPartyBotChecks = sConfig.GetBoolDefault("PartyBot.SkipChecks", false)' 'm_confPartyBotAutoEquip = LoadPlayerBotAutoEquipMode("PartyBot.AutoEquip")' 'm_confBattleBotAutoEquip = LoadPlayerBotAutoEquipMode("BattleBot.AutoEquip")' 'm_confRandomGearLevelDifference = sConfig.GetIntDefault("PartyBot.RandomGearLevelDifference", 10)'; do
    if ! grep -Fq "$setting" "$bot_mgr_source"; then
        echo "::error::PlayerBotMgr does not own/load its Bot setting: $setting"
        exit 1
    fi
done
if ! grep -Fq 'GetPartyBotAutoEquipMode()' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   ! grep -Fq 'GetBattleBotAutoEquipMode()' "$ROOT/src/game/PlayerBots/BattleBotAI.cpp" ||
   ! grep -Fq 'GetRandomGearLevelDifference()' "$ROOT/src/game/PlayerBots/CombatBotBaseAI.cpp" ||
   ! grep -Fq 'm_confMaxPartyBots' "$bot_mgr_source" ||
   ! grep -Fq 'm_confSkipPartyBotChecks' "$bot_mgr_source"; then
    echo "::error::Bot execution paths must read settings from the Bot host, not World's generic config array."
    exit 1
fi
echo "[CoreBoundary] PASS: Bot configuration is PlayerBotMgr-owned and World lifecycle config is a neutral notification."
# ChatHandler command helpers are outside PlayerBotMgr and must use its public host getters.
partybot_add_requirement_block="$(sed -n '/^bool ChatHandler::PartyBotAddRequirementCheck/,/^}/p' "$bot_mgr_source")"
partybot_add_command_block="$(sed -n '/^bool ChatHandler::HandlePartyBotAddCommand/,/^}/p' "$bot_mgr_source")"
if ! grep -Fq "sPlayerBotMgr.GetMaxPartyBots()" <<<"$partybot_add_requirement_block" ||
   ! grep -Fq "sPlayerBotMgr.SkipPartyBotChecks()" <<<"$partybot_add_requirement_block" ||
   ! grep -Fq "maxPartyBots &&" <<<"$partybot_add_requirement_block" ||
   ! grep -Fq "!skipPartyBotChecks" <<<"$partybot_add_requirement_block" ||
   ! grep -Fq "sPlayerBotMgr.SkipPartyBotChecks()" <<<"$partybot_add_command_block" ||
   ! grep -Fq "|| skipPartyBotChecks" <<<"$partybot_add_command_block" ||
   grep -nE "m_confMaxPartyBots|m_confSkipPartyBotChecks" <<<"$partybot_add_requirement_block" ||
   grep -nE "m_confMaxPartyBots|m_confSkipPartyBotChecks" <<<"$partybot_add_command_block"; then
    echo "::error::ChatHandler PartyBot commands must read Bot settings through PlayerBotMgr public getters, not manager-owned fields."
    exit 1
fi
echo "[CoreBoundary] PASS: ChatHandler PartyBot commands consume PlayerBotMgr settings through public host getters."
# Cooldown expiry is compared on the owning Map clock. A not-yet-updated Map has a
# default TimePoint, so the shared helper falls back to World time and finally Clock::now.
spell_caster_source="$ROOT/src/game/Objects/SpellCaster.cpp"
spell_cooldown_helper="$(sed -n '/^TimePoint SpellCaster::GetCooldownClockTime() const/,/^}/p' "$spell_caster_source")"
spell_gcd_block="$(sed -n '/^void SpellCaster::AddGCD(/,/^}/p' "$spell_caster_source")"
spell_cooldown_block="$(sed -n '/^void SpellCaster::AddCooldown(/,/^}/p' "$spell_caster_source")"
spell_permanent_cooldown_block="$(sed -n '/^bool SpellCaster::IsSpellOnPermanentCooldown(/,/^}/p' "$spell_caster_source")"
spell_lockout_block="$(sed -n '/^void SpellCaster::LockOutSpells(/,/^}/p' "$spell_caster_source")"
spell_expire_block="$(sed -n '/^bool SpellCaster::GetExpireTime(/,/^}/p' "$spell_caster_source")"
if [[ -z "$spell_cooldown_helper" ]] ||
   ! grep -Fq "Map const* const map = GetMap();" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "if (mapNow != TimePoint())" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "TimePoint const worldNow = sWorld.GetCurrentClockTime();" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "Clock::now()" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_gcd_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_cooldown_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_permanent_cooldown_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_lockout_block" ||
   ! grep -Fq "GetCatCDExpireTime(catExpireTime)" <<<"$spell_expire_block"; then
    echo "::error::SpellCaster cooldown/GCD/permanent/lockout paths must use the shared initialized-Map clock helper."
    exit 1
fi
echo "[CoreBoundary] PASS: SpellCaster cooldown/GCD/permanent/lockout paths use the shared initialized-Map clock helper."

# Player overrides SpellCaster::AddCooldown. It must share the same clock
# for existing-entry checks, permanent/ordinary inserts and cooldown-category GCD.
player_cooldown_block="$(sed -n '/^void Player::AddCooldown(/,/^void Player::RemoveSpellCooldown(/p' "$player_source")"
spell_permanent_cooldown_block="$(sed -n '/^bool SpellCaster::IsSpellOnPermanentCooldown(/,/^}/p' "$spell_caster_source")"
spell_lockout_block="$(sed -n '/^void SpellCaster::LockOutSpells(/,/^}/p' "$spell_caster_source")"
spell_expire_block="$(sed -n '/^bool SpellCaster::GetExpireTime(/,/^}/p' "$spell_caster_source")"
if [[ -z "$player_cooldown_block" ]] ||
   ! grep -Fq "TimePoint const now = GetCooldownClockTime();" <<<"$player_cooldown_block" ||
   ! grep -Fq "cdData->IsSpellCDExpired(now)" <<<"$player_cooldown_block" ||
   ! grep -Fq "cdData->IsCatCDExpired(now)" <<<"$player_cooldown_block" ||
   ! grep -Fq "m_cooldownMap.AddCooldown(now," <<<"$player_cooldown_block" ||
   ! grep -Fq "std::chrono::milliseconds(recTime) + now" <<<"$player_cooldown_block"; then
    echo "::error::Player cooldown insertion/expiry checks and SpellCaster permanent/lockout readers must share the owning Map clock, with World fallback only off-Map."
    exit 1
fi
echo "[CoreBoundary] PASS: Player and SpellCaster cooldown/lockout paths share the owning Map clock."

# Creature overrides SpellCaster::AddCooldown as well; keep it in the same clock domain.
creature_cooldown_block="$(sed -n '/^void Creature::AddCooldown(/,/^time_t Creature::GetRespawnTimeEx(/p' "$creature_source")"
if [[ -z "$creature_cooldown_block" ]] ||
   ! grep -Fq "TimePoint const now = GetCooldownClockTime();" <<<"$creature_cooldown_block" ||
   ! grep -Fq "m_cooldownMap.AddCooldown(now," <<<"$creature_cooldown_block"; then
    echo "::error::Creature cooldown insertion must use the owning Map clock, with World fallback only off-Map."
    exit 1
fi
echo "[CoreBoundary] PASS: Creature cooldown insertion uses the owning Map clock."

# Item-use ownership was moved behind passive MapRuntimeObserver events. Keep
# Bot correlation helpers out of generic Spell and PlayerAI APIs even while
# their separate deferred-spell/admission work remains under audit.
item_use_generic_files=(
    "src/game/Spells/Spell.h"
    "src/game/Spells/Spell.cpp"
    "src/game/AI/PlayerAI.h"
    "src/game/AI/PlayerAI.cpp"
)
for relative_path in "${item_use_generic_files[@]}"; do
    source_file="$ROOT/$relative_path"
    if grep -nE 'PartyBotItemUse|HasPartyBotItemUseCorrelation|GetPartyBotItemUse|OnItemUse(Preparing|ChildPreparing|SlotSkipped|DispatchComplete|ChildFinished|Mutation)' "$source_file"; then
        echo "::error::Bot-specific item-use correlation found in generic Core API: $relative_path"
        exit 1
    fi
done

# The generic ItemUse event family transports only copied identities/scalars.
# Keep the six callbacks and their Notify relays complete, strongly typed and
# free of borrowed Player/Spell objects.
item_use_runtime_header="$ROOT/src/game/Maps/MapRuntimeObserver.h"
item_use_runtime_source="$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
item_use_partybot_bridge="$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp"
item_use_partybot_lifecycle="$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"
item_use_partybot_ai="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
item_use_observer_interface="$(sed -n '/^class MapRuntimeObserver$/,/^};/p' "$item_use_runtime_header")"
required_item_use_callbacks=(
    "virtual void OnPlayerItemUseStarted(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId, std::uint64_t, std::uint32_t, std::uint32_t, std::uint8_t, std::uint8_t, std::uint8_t) {}"
    "virtual void OnPlayerItemUseChildPreparing(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId, CoreRuntime::SpellRuntimeId, std::uint8_t, std::uint32_t, bool) {}"
    "virtual void OnPlayerItemUseSlotSkipped(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId, std::uint8_t) {}"
    "virtual void OnPlayerItemUseDispatchFinished(std::uint64_t actorGuid, CoreRuntime::ItemUseDispatchId) {}"
    "virtual void OnPlayerItemUseChildFinished(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId, std::uint32_t, bool, bool) {}"
    "virtual void OnPlayerItemUseMutation(std::uint64_t actorGuid, CoreRuntime::SpellRuntimeId, PlayerItemUseMutationObservation const&) {}"
)
for required in "${required_item_use_callbacks[@]}"; do
    if ! grep -Fq "$required" <<<"$item_use_observer_interface"; then
        echo "::error::Generic MapRuntimeObserver is missing a value-only ItemUse callback: $required"
        exit 1
    fi
done
if grep -nE 'OnPlayerItemUse[^;]*(Player|Spell)[[:space:]]*[*&]' <<<"$item_use_observer_interface"; then
    echo "::error::Generic ItemUse observer callbacks must not borrow Player or Spell objects."
    exit 1
fi

required_item_use_notify_relays=(
    "o.OnPlayerItemUseStarted(actorGuid,d,itemGuid,itemEntry,count,bag,slot,requestedSlot);"
    "o.OnPlayerItemUseChildPreparing(actorGuid,d,identity,slot,spellId,triggered);"
    "o.OnPlayerItemUseSlotSkipped(actorGuid,d,slot);"
    "o.OnPlayerItemUseDispatchFinished(actorGuid,d);"
    "o.OnPlayerItemUseChildFinished(actorGuid,identity,spellId,success,interrupted);"
    "o.OnPlayerItemUseMutation(actorGuid,identity,event);"
)
for required in "${required_item_use_notify_relays[@]}"; do
    if ! grep -Fq "$required" "$item_use_runtime_source"; then
        echo "::error::Generic MapRuntimeObserver Notify path is missing its ItemUse value relay: $required"
        exit 1
    fi
done

# Bridge correlation belongs to the Bot host. Every terminal/mutation must
# re-resolve the actor GUID and validate the exact Map/Instance/lifetime/binding.
item_use_started_block="$(sed -n '/^    void OnPlayerItemUseStarted(/,/^    void OnPlayerItemUseChildPreparing(/p' "$item_use_partybot_bridge")"
item_use_child_prepare_block="$(sed -n '/^    void OnPlayerItemUseChildPreparing(/,/^    void OnPlayerItemUseSlotSkipped(/p' "$item_use_partybot_bridge")"
item_use_slot_skipped_block="$(sed -n '/^    void OnPlayerItemUseSlotSkipped(/,/^    void OnPlayerItemUseDispatchFinished(/p' "$item_use_partybot_bridge")"
item_use_dispatch_finished_block="$(sed -n '/^    void OnPlayerItemUseDispatchFinished(/,/^    void OnPlayerItemUseChildFinished(/p' "$item_use_partybot_bridge")"
item_use_child_finished_block="$(sed -n '/^    void OnPlayerItemUseChildFinished(/,/^    void OnPlayerItemUseMutation(/p' "$item_use_partybot_bridge")"
item_use_mutation_block="$(sed -n '/^    void OnPlayerItemUseMutation(/,/^    void OnMapUpdateFinished(/p' "$item_use_partybot_bridge")"
item_use_binding_helper="$(sed -n '/^    static bool IsCurrentItemUseBinding(/,/^    }/p' "$item_use_partybot_bridge")"
for callback_block in \
    "$item_use_started_block" \
    "$item_use_child_prepare_block" \
    "$item_use_slot_skipped_block" \
    "$item_use_dispatch_finished_block" \
    "$item_use_child_finished_block" \
    "$item_use_mutation_block"; do
    if [[ -z "$callback_block" ]] || ! grep -Fq "FindItemUseObserverActor(actorGuid)" <<<"$callback_block"; then
        echo "::error::Every ItemUse bridge callback must resolve the actor from its detached GUID."
        exit 1
    fi
done
for callback_block in \
    "$item_use_child_prepare_block" \
    "$item_use_slot_skipped_block" \
    "$item_use_dispatch_finished_block" \
    "$item_use_child_finished_block" \
    "$item_use_mutation_block"; do
    if ! grep -Fq "IsCurrentItemUseBinding(player," <<<"$callback_block"; then
        echo "::error::Every ItemUse child/terminal/mutation callback must verify its captured owner binding."
        exit 1
    fi
done
if [[ -z "$item_use_binding_helper" ]] ||
   ! grep -Fq "player->GetObjectGuid().GetRawValue()!=value.actorGuid" <<<"$item_use_binding_helper" ||
   ! grep -Fq "player->GetMapBindingGeneration()==value.mapBindingGeneration" <<<"$item_use_binding_helper" ||
   ! grep -Fq "map->GetId()==value.mapId" <<<"$item_use_binding_helper" ||
   ! grep -Fq "map->GetInstanceId()==value.instanceId" <<<"$item_use_binding_helper" ||
   ! grep -Fq "map->GetLifetimeGeneration()==value.mapLifetimeGeneration" <<<"$item_use_binding_helper" ||
   ! grep -Fq "value.mapBindingGeneration" <<<"$item_use_started_block" ||
   ! grep -Fq "map->GetLifetimeGeneration()" <<<"$item_use_started_block"; then
    echo "::error::ItemUse correlation must capture and revalidate actor, Map, Instance, Map lifetime and Player binding generations."
    exit 1
fi

# ItemUse correlation state is detached Host data; live actor/Map/binding checks stay in Observer.
item_use_map_remove_block="$(sed -n '/^    void OnPlayerRemovingFromMap(/,/^    void OnPointMovementFinished(/p' "$item_use_partybot_lifecycle")"
item_use_map_destroy_block="$(sed -n '/^    void OnMapDestroying(/,/^};/p' "$item_use_partybot_lifecycle")"
if [[ -z "$item_use_map_remove_block" || -z "$item_use_map_destroy_block" ]] ||
   ! grep -Fq "PartyBotHost::RecordPartyBotItemUseDispatchCorrelation(dispatchId, value)" <<<"$item_use_started_block" ||
   ! grep -Fq "PartyBotHost::RecordPartyBotItemUseChildCorrelation(spellIdentity, child)" <<<"$item_use_child_prepare_block" ||
   ! grep -Fq "PartyBotHost::TakePartyBotItemUseDispatchCorrelation(dispatchId, dispatch)" <<<"$item_use_dispatch_finished_block" ||
   ! grep -Fq "PartyBotHost::TakePartyBotItemUseChildCorrelation(identity, child)" <<<"$item_use_child_finished_block" ||
   ! grep -Fq "PartyBotHost::CopyPartyBotItemUseChildCorrelation(identity, child)" <<<"$item_use_mutation_block" ||
   ! grep -Fq "RetirePartyBotItemUseCorrelationsOnPlayerRemoval(" <<<"$item_use_map_remove_block" ||
   ! grep -Fq "RetirePartyBotItemUseCorrelationsOnMapDestroying(" <<<"$item_use_map_destroy_block" ||
   ! grep -Fq "observation.mapLifetimeGeneration" <<<"$item_use_map_remove_block" ||
   ! grep -Fq "observation.mapLifetimeGeneration" <<<"$item_use_map_destroy_block" ||
   grep -Eq "m_itemUseMutex|m_itemUseDispatches|m_itemUseChildren" "$item_use_partybot_bridge" ||
   ! grep -Fq "std::map<CoreRuntime::ItemUseDispatchId" "$party_item_use_correlation_store_source" ||
   ! grep -Fq "std::map<CoreRuntime::SpellRuntimeId" "$party_item_use_correlation_store_source" ||
   ! grep -Fq "std::lock_guard<std::mutex> lock(m_mutex)" "$party_item_use_correlation_store_source" ||
   ! grep -Fq "value.actorGuid==actor" "$party_item_use_correlation_store_source" ||
   ! grep -Fq "value.mapLifetimeGeneration==life" "$party_item_use_correlation_store_source" ||
   ! grep -Fq "bool CopyPartyBotItemUseChildCorrelation(" "$party_item_use_correlation_store_header" ||
   grep -Eq "(Player|Unit|Group|Map|Spell|Aura)[[:space:]]*\*" "$party_item_use_correlation_store_header" ||
   ! grep -Fq "TestPlayerRemovalAndMapDestroyRetireOnlyExactLifetimes();" "$party_item_use_correlation_store_test" ||
   ! grep -Fq "TestChildRowsCanBeCopiedForMutationThenConsumedAtTerminal();" "$party_item_use_correlation_store_test" ||
   [[ "$(grep -Fc 'PlayerBots/PartyBotItemUseCorrelationStore.cpp' "$ROOT/src/game/CMakeLists.txt" || true)" != "1" ]] ||
   ! grep -Fq "PartyBotItemUseCorrelationStore.cpp" "$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"; then
    echo "::error::ItemUse correlation must be isolated in a pointer-free Host store with exact Player/Map-lifetime cleanup and copy/consume regression coverage."
    exit 1
fi
echo "[CoreBoundary] PASS: ItemUse dispatch/child correlation is isolated from MapObserver; live Map-binding checks remain in the observer."

# PartyBotAI consumes these callbacks as Engine tracker observations only.
item_use_ai_preparing="$(sed -n '/^PartyBotEngine::ItemUseId PartyBotAI::OnItemUsePreparing(/,/^}/p' "$item_use_partybot_ai")"
item_use_ai_child_preparing="$(sed -n '/^PartyBotEngine::ItemUseChildId PartyBotAI::OnItemUseChildPreparing(/,/^}/p' "$item_use_partybot_ai")"
item_use_ai_slot_skipped="$(sed -n '/^void PartyBotAI::OnItemUseSlotSkipped(/,/^}/p' "$item_use_partybot_ai")"
item_use_ai_dispatch_finished="$(sed -n '/^void PartyBotAI::OnItemUseDispatchComplete(/,/^}/p' "$item_use_partybot_ai")"
item_use_ai_child_finished="$(sed -n '/^void PartyBotAI::OnItemUseChildFinished(/,/^}/p' "$item_use_partybot_ai")"
item_use_ai_mutation="$(sed -n '/^void PartyBotAI::OnItemUseMutation(/,/^}/p' "$item_use_partybot_ai")"
item_use_ai_blocks=(
    "$item_use_ai_preparing"
    "$item_use_ai_child_preparing"
    "$item_use_ai_slot_skipped"
    "$item_use_ai_dispatch_finished"
    "$item_use_ai_child_finished"
    "$item_use_ai_mutation"
)
item_use_ai_calls=(
    "m_partyBotEngine.BeginItemUse"
    "m_partyBotEngine.RegisterItemUseChild"
    "m_partyBotEngine.MarkItemUseSlotSkipped"
    "m_partyBotEngine.CloseItemUseDispatch"
    "m_partyBotEngine.RecordItemUseChildTerminal"
    "m_partyBotEngine.RecordItemUseMutation"
)
for index in "${!item_use_ai_blocks[@]}"; do
    if [[ -z "${item_use_ai_blocks[$index]}" ]] ||
       ! grep -Fq "${item_use_ai_calls[$index]}" <<<"${item_use_ai_blocks[$index]}" ||
       grep -nE 'DoCastSpell|CastSpell[[:space:]]*\(|Attack[[:space:]]*\(|MoveChase|MovePoint' <<<"${item_use_ai_blocks[$index]}"; then
        echo "::error::PartyBotAI ItemUse callbacks must update Engine tracker state without dispatching gameplay commands."
        exit 1
    fi
done
if grep -Fq "ResolvePartyBotAIForObserver(player)" <<<"$item_use_started_block"; then
    echo "::error::A new ItemUse dispatch must belong to the active PlayerAI, not a sidelined Session-owned Bot AI."
    exit 1
fi
for callback_block in \
    "$item_use_child_prepare_block" \
    "$item_use_slot_skipped_block" \
    "$item_use_dispatch_finished_block" \
    "$item_use_child_finished_block" \
    "$item_use_mutation_block"; do
    if ! grep -Fq "ResolvePartyBotAIForObserver(player)" <<<"$callback_block"; then
        echo "::error::An existing ItemUse transaction must route continuation/terminal events to its active or Session-owned PartyBotAI."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: ItemUse starts remain active-AI-only; correlated continuation/terminal callbacks resolve the current owner across temporary control."
echo "[CoreBoundary] PASS: all six ItemUse events are value-only, owner-binding fenced, and routed to Engine tracker state without Core command dispatch."

# Live Core snapshot capture belongs to the host adapter, not the policy module.
engine_snapshot_builder_header="$ROOT/src/game/PlayerBots/Engine/PartySnapshotBuilder.h"
engine_snapshot_builder_source="$ROOT/src/game/PlayerBots/Engine/PartySnapshotBuilder.cpp"
host_snapshot_builder_header="$ROOT/src/game/PlayerBots/PartySnapshotBuilder.h"
host_snapshot_builder_source="$ROOT/src/game/PlayerBots/PartySnapshotBuilder.cpp"
if [[ -e "$engine_snapshot_builder_header" || -e "$engine_snapshot_builder_source" ||
      ! -f "$host_snapshot_builder_header" || ! -f "$host_snapshot_builder_source" ]]; then
    echo "::error::Core-reading PartySnapshotBuilder must live in PlayerBots host, outside Engine policy."
    exit 1
fi
if ! grep -Fq 'namespace PartyBotHost' "$host_snapshot_builder_header" ||
   ! grep -Fq 'namespace PartyBotHost' "$host_snapshot_builder_source" ||
   ! grep -Fq 'PlayerBots/PartySnapshotBuilder.cpp' "$ROOT/src/game/CMakeLists.txt" ||
   grep -Fq 'PlayerBots/Engine/PartySnapshotBuilder.cpp' "$ROOT/src/game/CMakeLists.txt" ||
   grep -Fq 'Engine/PartySnapshotBuilder.h' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   grep -Fq 'Engine/PartySnapshotBuilder.h' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp" ||
   grep -Fq 'PlayerBots/Engine/PartySnapshotBuilder.h' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp" ||
   ! grep -Fq 'using ::PartyBotHost::PartySnapshotBuilder;' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::PartySnapshotBuilder Core reads must be owned by the PlayerBots host adapter and built outside Engine."
    exit 1
fi
echo "[CoreBoundary] PASS: Core snapshot capture is isolated in the PlayerBot host adapter."

# Core-backed threat/Heal observation is Host-side runtime estimation, not
# Engine policy. These helpers resolve live Core objects locally and return
# detached Engine value DTOs/scalars; Engine never includes or calls them.
core_threat_estimator_host="$ROOT/src/game/PlayerBots/CoreThreatImpactEstimator.h"
core_heal_observation_host="$ROOT/src/game/PlayerBots/CoreHealObservation.h"
engine_core_threat_estimator="$ROOT/src/game/PlayerBots/Engine/CoreThreatImpactEstimator.h"
engine_core_heal_observation="$ROOT/src/game/PlayerBots/Engine/CoreHealObservation.h"
if [[ ! -f "$core_threat_estimator_host" || ! -f "$core_heal_observation_host" ||
      -e "$engine_core_threat_estimator" || -e "$engine_core_heal_observation" ]]; then
    echo "::error::Core-backed threat/Heal estimators must live in the PlayerBots Host, not Engine."
    exit 1
fi
if ! grep -Fq 'namespace PartyBotHost' "$core_threat_estimator_host" ||
   ! grep -Fq 'namespace PartyBotHost' "$core_heal_observation_host" ||
   ! grep -Fq '#include "CoreHealObservation.h"' "$core_threat_estimator_host" ||
   [[ "$(grep -Fc 'PartyBotEngine::IsSupportedDirectHealTargetMode(' "$core_heal_observation_host")" -ne 2 ]] ||
   ! grep -Fq '#include "CoreThreatImpactEstimator.h"' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   ! grep -Fq '#include "CoreThreatImpactEstimator.h"' "$ROOT/src/game/PlayerBots/PartySnapshotBuilder.cpp" ||
   ! grep -Fq '#include "CoreHealObservation.h"' "$map_observation_capture_source" ||
   grep -Fq '#include "CoreHealObservation.h"' "$partybot_map_observer_source" ||
   ! grep -Fq 'PlayerBots/CoreThreatImpactEstimator.h' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp" ||
   grep -Fq 'PlayerBots/Engine/CoreThreatImpactEstimator.h' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp" ||
   ! grep -Fq 'PartyBotHost::EstimateSupportedInstantDirectHealThreat(' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp" ||
   ! grep -Fq 'PartyBotHost::EstimateSupportedDirectDamageThreatUpperBound(' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp" ||
   ! grep -Fq 'PartyBotHost::EstimateSupportedInstantDirectHealThreat(' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   ! grep -Fq 'PartyBotHost::EstimateSupportedDirectDamageThreatUpperBound(' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   ! grep -Fq 'PartyBotHost::CoreHealObservation::EstimateInFlightDirectHeal(' "$map_observation_capture_source" ||
   grep -Fq 'PartyBotHost::CoreHealObservation::EstimateInFlightDirectHeal(' "$partybot_map_observer_source"; then
    echo "::error::Core-backed threat/Heal estimators must be reached only through the PartyBots Host."
    exit 1
fi
engine_estimator_references="$(find "$ROOT/src/game/PlayerBots/Engine" -type f \( -name '*.h' -o -name '*.cpp' \) ! -name 'CoreCombatSimulator.cpp' -exec grep -nHE 'Engine/Core(ThreatImpactEstimator|HealObservation)\.h|PartyBotEngine::CoreHealObservation|EstimateSupportedDirectDamageThreatUpperBound|EstimateSupportedInstantDirectHealThreat' {} + 2>/dev/null || true)"
if [[ -n "$engine_estimator_references" ]]; then
    echo "::error::Production Engine code must not depend on Core-backed Heal/threat runtime estimators:"
    echo "$engine_estimator_references"
    exit 1
fi
echo "[CoreBoundary] PASS: Core-backed threat/Heal runtime estimation is Host-owned; Engine consumes detached estimates."
# CoreCombatSimulator is test infrastructure under the Engine directory, but
# Core-backed estimator symbols must still be called through the Host ABI.
simulator_core_threat_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
required_simulator_host_estimator_symbols=(
    "PartyBotHost::EstimateAppliedDirectDamageComponent("
    "PartyBotHost::DirectDamageThreatUpperBound"
    "PartyBotHost::EstimateDirectHealingThreatComponents("
    "PartyBotHost::EstimateNegativeFlatSpellThreatComponent("
    "PartyBotHost::NegativeFlatSpellThreatTarget"
    "PartyBotHost::EstimateAppliedPeriodicDamageComponent("
    "PartyBotHost::EstimateAppliedPeriodicHealingAssistComponent("
    "PartyBotHost::EstimateAppliedPeriodicPowerAssistComponent("
    "PartyBotHost::EstimateAppliedPeriodicManaLeechComponent("
)
for required in "${required_simulator_host_estimator_symbols[@]}"; do
    if ! grep -Fq "$required" "$simulator_core_threat_source"; then
        echo "::error::CoreCombatSimulator must call the moved Core estimator explicitly through PartyBotHost: $required"
        exit 1
    fi
done

# Movement correlation is a generic Core request identity and terminal value;
# Engine Action/Encounter identity must stay in the PlayerBots bridge.
movement_generic_files=(
    "$ROOT/src/game/Movement/MotionMaster.h"
    "$ROOT/src/game/Movement/MotionMaster.cpp"
    "$ROOT/src/game/Movement/PointMovementGenerator.h"
    "$ROOT/src/game/Movement/PointMovementGenerator.cpp"
    "$ROOT/src/game/AI/PlayerAI.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE 'MovePointForEngine|EngineActionId|engineEncounterId|OnPointMovementResult|PlayerPointMovementResult|m_engineActionId|m_engineEncounterId|engineArrivalTolerance' "${movement_generic_files[@]}"; then
    echo "::error::Engine-specific movement correlation found in generic Core movement/AI APIs."
    exit 1
fi
if grep -nE '\b(PartyBot|PlayerBots|PartyCoordinator|PartyBotEngine|ActionId|EncounterId)\b' "${movement_generic_files[@]}"; then
    echo "::error::PartyBot policy/identity leaked into generic movement or observer APIs."
    exit 1
fi

# Movement completion crosses the passive Core observer boundary as copied
# scalar identity/state, never as a borrowed Unit pointer. The PartyBot bridge
# resolves the mover GUID on the owning thread and fences the original Map lifetime.
movement_observer_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE 'OnPointMovementFinished[[:space:]]*\([[:space:]]*Unit[[:space:]]*\*|NotifyPointMovementFinished[[:space:]]*\([[:space:]]*Unit[[:space:]]*\*|Unit[[:space:]]*\* mover' "${movement_observer_files[@]}"; then
    echo "::error::Point-movement observer must not transport a borrowed Unit pointer."
    exit 1
fi
movement_observation_block="$(sed -n '/^struct PointMovementFinishedObservation$/,/^};/p' "$ROOT/src/game/Maps/MapRuntimeObserver.h")"
required_movement_fields=(
    "std::uint64_t moverGuid"
    "std::uint32_t mapId"
    "std::uint32_t instanceId"
    "std::uint64_t mapLifetimeGeneration"
    "std::uint64_t requestIdentity"
    "std::uint32_t pointId"
    "bool naturalCompletion"
    "float finalDistance"
)
if [[ -z "$movement_observation_block" ]] ||
   grep -nE '[*&]|CoreRuntime::|PartyBot|PlayerBots' <<<"$movement_observation_block"; then
    echo "::error::PointMovementFinishedObservation must remain a pointer-free scalar value type."
    exit 1
fi
for field in "${required_movement_fields[@]}"; do
    if ! grep -Fq "$field" <<<"$movement_observation_block"; then
        echo "::error::PointMovementFinishedObservation is missing required field: $field"
        exit 1
    fi
done
if ! grep -Fq 'OnPointMovementFinished(PointMovementFinishedObservation const&)' "$ROOT/src/game/Maps/MapRuntimeObserver.h" ||
   ! grep -Fq 'NotifyPointMovementFinished(PointMovementFinishedObservation const& observation)' "$ROOT/src/game/Maps/MapRuntimeObserver.h" ||
   ! grep -Fq 'ObjectGuid(observation.moverGuid)' "$point_movement_observer_source" ||
   ! grep -Fq 'map->GetLifetimeGeneration() != observation.mapLifetimeGeneration' "$point_movement_observer_source" ||
   ! grep -Fq 'NotifyPointMovementFinished(observation)' "$ROOT/src/game/Movement/PointMovementGenerator.cpp"; then
    echo "::error::Point-movement completion must publish copied identity and require GUID/Map-lifetime revalidation in the PartyBot bridge."
    exit 1
fi
echo "[CoreBoundary] PASS: point-movement payload is pointer-free and the bridge revalidates mover GUID/Map lifetime."


# A real Map::Remove(false) calls the owning PlayerAI's OnMapLeave before
# releasing the Player. The Bot bridge must retire pending PointMovement
# correlation before a late Core terminal can be associated with the old actor.
point_map_leave_fixture="$(sed -n '/^    \/\/ F39c:/,/^    \/\/ F43:/p' "$core_combat_simulator_source")"
required_point_map_leave_checks=(
    'PartyBotAI::PendingPointMovementRequest f39cPendingRequest'
    'm_pendingPointMovementRequests.emplace('
    'MovePointWithObservation('
    'GetRuntimeRequestIdentity() == f39cRequestIdentity'
    'map.Remove(f39cPlayer, false)'
    'm_pendingPointMovementRequests.empty()'
    'OnPointMovementFinished('
    'bool const f39PointMovementLeavePassed ='
    'PASS: F39c Map::Remove(false) invoked the PartyBotAI Map-leave cleanup'
)
if [[ -z "$point_map_leave_fixture" ]]; then
    echo "::error::The F39c Point Movement Map-leave cleanup fixture is missing."
    exit 1
fi
for expected in "${required_point_map_leave_checks[@]}"; do
    if ! grep -Fq "$expected" <<<"$point_map_leave_fixture"; then
        echo "::error::F39c Point Movement Map-leave fixture is missing required lifecycle assertion: $expected"
        exit 1
    fi
done
echo "[CoreBoundary] PASS: real Map::Remove(false) retires the PartyBotAI pending PointMovement correlation before a late terminal can reuse the departed actor."
if ! grep -Fq '!f39PointMovementLeavePassed' "$core_combat_simulator_source"; then
    echo "::error::F39c Point Movement Map-leave proof must participate in the aggregate Core-backed simulator result."
    exit 1
fi

# Core Player death clears the MotionMaster via DirectClean while the Player
# remains in-world. The generic point terminal must reach the current PartyBotAI
# exactly once as Interrupted and retire its bridge request before Session logout.
point_death_fixture="$(sed -n '/^    \/\/ F39d:/,/^    \/\/ F43:/p' "$core_combat_simulator_source")"
required_point_death_checks=(
    'SetDeathState(JUST_DIED)'
    'AddPointMovementTerminalListener('
    'PartyBotAI::PendingPointMovementRequest f39dPendingRequest'
    'm_pendingPointMovementRequests.emplace('
    'MovePointWithObservation('
    'GetRuntimeRequestIdentity() == f39dRequestIdentity'
    'PointMovementTerminalStatus::Interrupted'
    'f39dTerminalListener->events.size() == 1u'
    'f39dAI->m_pendingPointMovementRequests.empty()'
    'bool const f39PointMovementDeathPassed ='
    'PASS: F39d Core Player death finalized the active PointMovementGenerator'
)
if [[ -z "$point_death_fixture" ]]; then
    echo "::error::The F39d Point Movement death-cleanup fixture is missing."
    exit 1
fi
for expected in "${required_point_death_checks[@]}"; do
    if ! grep -Fq "$expected" <<<"$point_death_fixture"; then
        echo "::error::F39d Point Movement death fixture is missing required lifecycle assertion: $expected"
        exit 1
    fi
done
echo "[CoreBoundary] PASS: Core Player death delivers one correlated Interrupted PointMovement terminal and retires the owning PartyBotAI request."
if ! grep -Fq '!f39PointMovementDeathPassed' "$core_combat_simulator_source"; then
    echo "::error::F39d Point Movement death proof must participate in the aggregate Core-backed simulator result."
    exit 1
fi

# During charm, Player::SetControlledBy swaps the active PlayerAI while the
# Session retains its original AI. MoveFollow's real Clear() finalizes the point
# request; the Host observer must route that terminal to the retained Session AI.
point_control_fixture="$(sed -n '/^    \/\/ F39e:/,/^    \/\/ F39f:/p' "$core_combat_simulator_source")"
required_point_control_checks=(
    'std::shared_ptr<SimulatorPartyBotSessionOwnedContext> f39eContext'
    'f39eSession.SetSessionOwnedContext(f39eContext)'
    'CreateSimulatorPlayer('
    'f39ePlayer->SetControlledBy(healer)'
    'f39ePlayer->GetMotionMaster()->MoveFollow(healer, 1.0f, 0.0f)'
    'f39eSession.GetSessionOwnedAI() == f39eAI.get()'
    'PointMovementTerminalStatus::Interrupted'
    'f39eTerminalListener->events.size() == 1u'
    'f39eAI->m_pendingPointMovementRequests.empty()'
    'f39ePlayer->RemoveTemporaryAI()'
    'bool const f39PointMovementControlPassed ='
    'PASS: charm-style temporary Player control routed the interrupted PointMovement terminal'
)
if [[ -z "$point_control_fixture" ]]; then
    echo "::error::The F39e temporary-control Point Movement fixture is missing."
    exit 1
fi
for expected in "${required_point_control_checks[@]}"; do
    if ! grep -Fq "$expected" <<<"$point_control_fixture"; then
        echo "::error::F39e temporary-control fixture is missing required lifecycle assertion: $expected"
        exit 1
    fi
done
if ! grep -Fq 'class SimulatorPartyBotSessionOwnedContext final : public SessionOwnedAIContext' "$core_combat_simulator_source"; then
    echo "::error::F39e must use an explicit SessionOwnedAIContext fixture adapter for the retained PartyBotAI."
    exit 1
fi
if ! grep -Fq 'ResolvePartyBotAIForObserver(player)' "$point_movement_observer_source"; then
    echo "::error::Point-movement terminals must use the shared active/Session owner resolver."
    exit 1
fi
observer_ai_resolver_block="$(sed -n '/^PartyBotAI\* ResolvePartyBotAIForObserver(/,/^}/p' "$partybot_ai_source")"
if [[ -z "$observer_ai_resolver_block" ]] ||
   ! grep -Fq 'if (!player)' <<<"$observer_ai_resolver_block" ||
   ! grep -Fq 'dynamic_cast<PartyBotAI*>(player->AI())' <<<"$observer_ai_resolver_block" ||
   ! grep -Fq 'activeAI->me == player' <<<"$observer_ai_resolver_block" ||
   ! grep -Fq 'player->GetSession()' <<<"$observer_ai_resolver_block" ||
   ! grep -Fq 'session->GetSessionOwnedAI()' <<<"$observer_ai_resolver_block" ||
   ! grep -Fq 'sessionOwnedAI->me == player' <<<"$observer_ai_resolver_block"; then
    echo "::error::The observer resolver must prefer the active AI and accept a Session-owned fallback only while it is bound to the same Player."
    exit 1
fi
echo "[CoreBoundary] PASS: temporary Player control routes the correlated Point Movement terminal to the retained Session-owned PartyBotAI."
if ! grep -Fq '!f39PointMovementControlPassed' "$core_combat_simulator_source"; then
    echo "::error::F39e temporary-control proof must participate in the aggregate Core-backed simulator result."
    exit 1
fi

temporary_control_observer_fixture="$(sed -n '/^    \/\/ F39f:/,/^    \/\/ F43:/p' "$core_combat_simulator_source")"
if [[ -z "$temporary_control_observer_fixture" ]]; then
    echo "::error::The F39f temporary-control ItemUse/Spell fixture is missing."
    exit 1
fi
for expected in \
    'NotifyPlayerItemUseStarted(' \
    'NotifyPlayerItemUseChildPreparing(' \
    'NotifyPlayerItemUseDispatchFinished(' \
    'NotifyPlayerItemUseMutation(' \
    'NotifyPlayerItemUseChildFinished(' \
    'NotifyPlayerItemUseSlotSkipped(' \
    'skippedSlotCount == 1u' \
    'NotifyPlayerSpellPreparing(preparing)' \
    'NotifyPlayerSpellPreparing(newPreparing)' \
    'NotifyPlayerSpellFinished(terminal)' \
    'CopyPartyBotItemUseDispatchCorrelation(' \
    'CopyPartyBotItemUseChildCorrelation(' \
    'CopyPartyBotSpellActionCorrelationValue(' \
    'f39fGuid.GetRawValue(), map.GetId(), map.GetInstanceId(),' \
    'map.GetLifetimeGeneration(), f39fSpellValue)' \
    'f39fNewItemRejected' \
    'f39fNewSpellRejected' \
    'f39fAI->m_activeEngineActionSpellBound;' \
    'f39fItemTerminal' \
    'f39fSpellTerminal' \
    'bool const f39fTemporaryControlObserverPassed =' \
    'PASS: correlated ItemUse and Spell terminals reached the retained Session-owned PartyBotAI'; do
    if ! printf '%s\n' "$temporary_control_observer_fixture" | grep -Fq "$expected"; then
        echo "::error::F39f temporary-control fixture is missing required observer assertion: $expected"
        exit 1
    fi
done
if ! grep -Fq '!f39fTemporaryControlObserverPassed' "$core_combat_simulator_source"; then
    echo "::error::F39f must participate in the aggregate Core-backed simulator result."
    exit 1
fi
echo "[CoreBoundary] PASS: temporary-control ItemUse/Spell continuations and terminals return to the exact Session-owned PlayerAI; new starts remain active-AI-only."

# Exercise MotionMaster's reset=true expiry path with two stacked Engine Point
# requests. The replaced request must be Interrupted; the resumed request must
# fail closed on its non-arrival distance rather than being reported Reached.
point_reset_expiry_fixture="$(sed -n '/^    \/\/ F39b:/,/^    \/\/ F43:/p' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp")"
required_point_reset_expiry_checks=(
    'MovementExpired(true)'
    'resetExpiryBIdentityCaptured'
    'resetExpiryBInterrupted'
    'PointMovementTerminalStatus::Interrupted'
    'resetExpiryAResumed'
    'resetExpiryAFailedClosed'
    'PointMovementTerminalStatus::Failed'
    'finalDistance > movementArrivalTolerance'
    'PASS: F39b MovementExpired(true) interrupted the top stacked Engine point request'
)
if [[ -z "$point_reset_expiry_fixture" ]]; then
    echo "::error::The F39b Point MovementExpired(true) fixture is missing."
    exit 1
fi
for expected in "${required_point_reset_expiry_checks[@]}"; do
    if ! grep -Fq "$expected" <<<"$point_reset_expiry_fixture"; then
        echo "::error::The F39b reset-expiry fixture is missing required check: $expected"
        exit 1
    fi
done
reset_expiry_identity_line="$(grep -nF 'bool const resetExpiryBIdentityCaptured' <<<"$point_reset_expiry_fixture" | head -n 1 | cut -d: -f1)"
reset_expiry_call_line="$(grep -nF 'GetMotionMaster()->MovementExpired(true)' <<<"$point_reset_expiry_fixture" | head -n 1 | cut -d: -f1)"
if [[ -z "$reset_expiry_identity_line" || -z "$reset_expiry_call_line" ]] ||
   (( reset_expiry_identity_line >= reset_expiry_call_line )); then
    echo "::error::F39b must capture the exact current B generator/request identity before MovementExpired(true) removes it."
    exit 1
fi
echo "[CoreBoundary] PASS: Point MovementExpired(true) tests exact pre-expiry identity, Interrupted replacement and failed-closed reset terminals."

# Item-use observation carries actor GUIDs and strong Core identities; the
# bridge resolves the actor on the owning Map thread and revalidates its binding.
item_use_observer_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE '(OnPlayerItemUse|NotifyPlayerItemUse)[A-Za-z]*[[:space:]]*\([[:space:]]*Player[[:space:]]*\*' "${item_use_observer_files[@]}"; then
    echo "::error::Item-use observer APIs must carry actor GUIDs, not borrowed Player pointers."
    exit 1
fi
echo "[CoreBoundary] PASS: item-use observer contracts carry actor GUIDs and Core identities."
if ! grep -q 'value.mapBindingGeneration=mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp" ||
   ! grep -q 'child.mapBindingGeneration=dispatch.mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp" ||
   ! grep -q 'player->GetMapBindingGeneration()==value.mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp"; then
    echo "::error::Item-use correlation must capture, propagate and revalidate the Player Map binding generation."
    exit 1
fi
echo "[CoreBoundary] PASS: item-use correlation revalidates Player Map binding generation."


# Spell terminal reporting is value-only: the callback and notifier may not
# borrow Player/Spell objects or expose Engine action identity.
spell_terminal_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE 'OnPlayerSpellFinished[[:space:]]*\([[:space:]]*(Player|Spell)[[:space:]]*[*&]|NotifyPlayerSpellFinished[[:space:]]*\([[:space:]]*(Player|Spell)[[:space:]]*[*&]' "${spell_terminal_files[@]}"; then
    echo "::error::Spell terminal observer must carry value-only facts, not borrowed Core objects."
    exit 1
fi
if grep -nE 'NotifyPlayerSpellFinished[[:space:]]*\([[:space:]]*\*' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Spell finish must not pass live Core object references to observers."
    exit 1
fi

# Action correlation must live in the bridge/simulator registry, never on Core Spell.
spell_trace_coupling_refs="$(grep -RIlE 'm_partyBotTrace|GetPartyBotTrace|IsPartyBotTrace|SetPartyBotTraceCorrelation|OnPlayerSpellPreparingLegacySimulator|NotifyPlayerSpellPreparingLegacySimulator' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$spell_trace_coupling_refs" ]]; then
    echo "::error::Bot trace identity or borrowed prepare callback escaped Core Spell."
    printf '%s\n' "$spell_trace_coupling_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: Core Spell has no Bot trace identity and no borrowed prepare callback."


# The observer contracts must stay passive: no action admission, authorization,
# pre-impact policy or Engine action identity is allowed in these generic APIs.
observer_headers=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/AI/PlayerDamageObserver.h"
)
if grep -nE 'PartyBot|partybot|PartyCoordinator|ActionId|EncounterId|EngineAction|Admission|Authorize|PreImpact' "${observer_headers[@]}"; then
    echo "::error::A generic Core observer contract contains Bot/Engine policy or identity."
    exit 1
fi

echo "[CoreBoundary] PASS: migrated generic Map/Player/Unit/observer/SpellCaster seams contain no PartyBot policy dependency."
echo "[CoreBoundary] PASS: item-use correlation remains outside generic Spell/PlayerAI APIs."
echo "[CoreBoundary] PASS: movement correlation uses generic Core identities and passive terminal observations."
# The owning-Map snapshot bridge must read Bot spell action identity only
# from its SpellRuntimeId-keyed correlation registry, never from Core Spell fields.
if grep -nE 'GetPartyBotTrace(ActionId|EncounterId|TargetGuid)|IsPartyBotTraceEngineAction' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"; then
    echo "::error::PartyBotMapObserver must source Spell action metadata from its bridge-owned correlation registry."
    exit 1
fi

echo "[CoreBoundary] PASS: Spell terminal observations contain values only and are not Bot-trace gated."
echo "[CoreBoundary] PASS: in-flight Heal action metadata is sourced from bridge-owned SpellRuntimeId correlation."
# The old Heal-only admission interface and deferred Core Spell transaction
# have been removed. Keep this boundary closed: policy stays in owning-Map Bot
# preflight, while ordinary Core owns cast/impact/GCD/resource/threat semantics.
retired_spell_policy_pattern='PlayerSpellCastAdmission|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|OnDirectDamageSpellCastPreImpactAuthorize|m_partyBotDeferred|SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission|PartyBotSpellAdmission|CapturePartyBotDeferred|IsPartyBotDeferred|CommitPartyBotDeferred|RejectPartyBotDeferred'
retired_spell_policy_refs="$(grep -RIlE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$retired_spell_policy_refs" ]]; then
    echo "::error::Retired spell-admission/deferred transaction symbols returned to game source."
    printf '%s\n' "$retired_spell_policy_refs"
    grep -RInE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' || true
    exit 1
fi
if [[ -e "$ROOT/src/game/AI/PlayerSpellCastAdmission.h" ]]; then
    echo "::error::The retired PlayerSpellCastAdmission capability header must remain deleted."
    exit 1
fi
echo "[CoreBoundary] PASS: no PlayerSpellCastAdmission API or deferred spell transaction remains in PlayerAI, Spell or PlayerBots."

spell_cpp_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.cpp" | sort || true)"
spell_h_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.h" | sort || true)"
if [[ -n "$spell_cpp_engine_includes" || -n "$spell_h_engine_includes" ]] ||
   grep -nE 'PartyBotEngine::|PlayerBots/Engine' "$ROOT/src/game/Spells/Spell.cpp" "$ROOT/src/game/Spells/Spell.h" ||
   grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]([^">]*/)?PlayerBots/Engine/' "$ROOT/src/game/AI/PlayerAI.h" ||
   grep -nF '#include "PlayerAI.h"' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Generic Spell must not depend on PlayerAI or PartyBot Engine contracts."
    exit 1
fi
echo "[CoreBoundary] PASS: generic Spell and PlayerAI are independent of PartyBot Engine headers/contracts."

# Crowd Control no longer has a generic Spell deferred-admission or pre-impact
# authorization path. Its exact live target and reservation checks run in the
# owning Bot's CanCast/Start preflight before ordinary Core DoCastSpell.
cc_deferred_symbols='DeferCrowdControlEffectsUntilImpact|OnCrowdControlSpellCastPreImpactAuthorize|crowdControlEffectsRequested|CapturePartyBotDeferredCrowdControl|IsPartyBotDeferredCrowdControl|IsSafePartyBotDeferredCrowdControl'
if grep -nE "$cc_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Crowd Control must stay outside the generic Core deferred Spell transaction."
    exit 1
fi
echo "[CoreBoundary] PASS: Crowd Control uses ordinary Core casts with owning-Map preflight."

# The owning-Map CC preflight must retain the exact static Polymorph profile;
# the old generic Spell shape gate was moved here rather than weakened.
cc_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
for cc_profile_fact in \
    'spell->Effect[1] != SPELL_EFFECT_APPLY_AURA' \
    'spell->EffectApplyAuraName[1] != SPELL_AURA_TRANSFORM' \
    'spell->Effect[2] != SPELL_EFFECT_DISPEL_MECHANIC' \
    'spell->EffectImplicitTargetA[2] != TARGET_UNIT_ENEMY' \
    'spell->EffectRadiusIndex[2] != 0' \
    'spell->EffectChainTarget[2] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$cc_profile_fact" "$cc_preflight"; then
        echo "::error::PartyBotAI CC preflight lost a required static Polymorph profile constraint: $cc_profile_fact"
        exit 1
    fi
done
echo "[CoreBoundary] PASS: owning-Map CC preflight enforces the exact reagent-free Polymorph profile."
if grep -nE 'm_partyBotDeferred|m_deferredCastState' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::CoreCombatSimulator must validate deferred Spell behavior through runtime outcomes, not private Spell storage."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator does not inspect private deferred Spell state."

# Direct-damage DBC policy belongs to the owning-Map PartyBot preflight.
# Spell's remaining helper is limited to cast-instance and resolved-target facts.
direct_damage_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
if ! grep -qF 'IsSupportedPartyBotDirectDamageSpellProfile(spell)' "$direct_damage_preflight"; then
    echo "::error::Direct-damage DBC profile must be checked by PartyBotAI before ordinary Core dispatch."
    exit 1
fi
for direct_damage_profile_fact in \
    'spell->ScriptId != 0' \
    'spell->speed != 0.0f' \
    '!spell->IsDirectDamageSpell()' \
    'spell->IsReflectableSpell()' \
    'spell->IsAreaOfEffectSpell()' \
    'spell->CanTriggerWeaponProcs()' \
    'spell->HasDirectThreatIncreaseEffect()' \
    'spell->EquippedItemClass != -1' \
    'spell->Effect[0] != SPELL_EFFECT_SCHOOL_DAMAGE' \
    'spell->EffectImplicitTargetA[0] != TARGET_UNIT_ENEMY' \
    'spell->EffectChainTarget[0] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$direct_damage_profile_fact" "$direct_damage_preflight"; then
        echo "::error::PartyBotAI direct-damage profile lost a static SpellEntry constraint: $direct_damage_profile_fact"
        exit 1
    fi
done
# Direct-damage DBC/profile and tactical races belong exclusively to the owning-Map
# PartyBot dispatch preflight. Generic PlayerAI/Spell must not retain a second
# direct-damage admission, target-shape, context-capture or pre-impact path.
direct_damage_deferred_symbols='DeferDirectDamageEffectsUntilImpact|OnDirectDamageSpellCastPreImpactAuthorize|directDamageEffectsRequested|CapturePartyBotDeferredDirectDamageImpactContext|IsPartyBotDeferredDirectDamageImpactContextCurrent|IsSafePartyBotDeferredDirectDamageShape|PartyBotDeferredDirectDamage'
if grep -nE "$direct_damage_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Direct damage must use ordinary Core casts after owning-Map Engine preflight; legacy deferred hooks are forbidden."
    exit 1
fi
echo "[CoreBoundary] PASS: direct damage has no generic Core deferred-admission or pre-impact policy path."

# DirectDamage Start transports an Engine-produced identity/assignment receipt.
# Threat budget and action-scoped reservation are handled by PartyBotEngine before
# ExecuteCoreCommand; the action binds AddOwnership and rolls it back on rejection.
direct_damage_start_runtime_block="$(sed -n '/virtual bool StartDirectDamage(/,/virtual bool CanCastCrowdControl(/p' "$command_runtime")"
direct_damage_start_host_block="$(sed -n '/^bool PartyBotAI::StartDirectDamage(/,/^}/p' "$partybot_ai_source")"
direct_damage_start_action_block="$(sed -n '/    ActionExecutionResult ExecuteCoreCommand(/,/    static ActionExecutionResult Reject(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
direct_damage_prepare_block="$(sed -n '/    static bool PrepareGroupRaidStartIdentity(/,/    static void RejectBoundAssignment(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
direct_damage_reject_block="$(sed -n '/    static void RejectBoundAssignment(/,/    static ActionExecutionResult Reject(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
if ! grep -Fq "CoreCommandDirectDamageStartIdentity const&" <<< "$direct_damage_start_runtime_block" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const& identity" "$party_bot_ai_header" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const& identity" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const&" <<< "$direct_damage_start_action_block" ||
   ! grep -Fq "AssignmentResponsibility::AddOwnership" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "GroupRaid::CopyCurrentCompleteGroupRoster" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "GroupRaid::CopyCurrentGroupRaidObservation" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "AssignmentEventKind::BindAction" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "boundAssignment = *matchingAssignment;" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "CoreActionRejected" <<< "$direct_damage_reject_block" ||
   ! grep -Fq "authority->ApplyEvent(rejected)" <<< "$direct_damage_reject_block" ||
   ! grep -Fq "context.coordinator.InvalidateSnapshot()" <<< "$direct_damage_start_action_block" ||
   ! grep -Fq "CanCastDirectDamage(command)" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "identity.ownerBinding.value != me->GetMapBindingGeneration()" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "DoCastSpell(hostile, spell)" <<< "$direct_damage_start_host_block" ||
   grep -nE 'CoreCommandContext|context\.|snapshot\.|PartySnapshotBuilder|DecisionContext dispatchContext|AssessThreatImpactBudget|ReserveDirectDamageThreatRows|GroupRosterRegistry|GroupRaidObservationRegistry|GroupRaidAssignmentAuthorityRegistry|AssignmentEvent|BindAction' <<< "$direct_damage_start_host_block" ||
   grep -Fq "AssessThreatImpactBudget(" <<< "$direct_damage_start_host_block" ||
   grep -Fq "TryReserveThreatImpact(" <<< "$direct_damage_start_host_block" ||
   grep -Fq "ReserveDirectDamageThreatRows" "$partybot_ai_source"; then
    echo "::error::DirectDamage Start must receive an Engine-owned DTO; Engine owns threat reservations and AddOwnership bind/rejection, while the Core host keeps only live preflight and ordinary cast dispatch."
    exit 1
fi
if ! grep -Fq "AssessThreatImpactBudget(" "$engine_source" ||
   ! grep -Fq "TryReserveThreatImpact(" "$engine_source" ||
   ! grep -Fq "ReleaseThreatAction(actionId)" "$engine_source"; then
    echo "::error::PartyBotEngine must retain centralized ThreatBudget, reservation acquisition and action-failure rollback before/after DirectDamage dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: DirectDamage Start uses detached action/assignment identity; Engine owns threat budget/reservation and AddOwnership bind/rollback; owning-Map host retains live checks and ordinary Core DoCastSpell."

# No alternate Spell transaction state or opaque handles may remain.
deferred_state_refs="$(grep -RIlE 'SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$deferred_state_refs" ]]; then
    echo "::error::Deferred Spell state must be completely absent from generic Core and simulator source."
    printf '%s\n' "$deferred_state_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: no deferred Spell state/handle remains in the Core source tree."
echo "[CoreBoundary] PASS: Spell public header and implementation contain no Engine contract imports."

# Engine actions consume spell correlation through the host contract, not the concrete
# PartyBot Map observer implementation. The host performs actor/current-Map/lifetime
# validation before consulting its private SpellRuntimeId registry.
cancel_action="$ROOT/src/game/PlayerBots/Engine/CancelOwnCastAction.h"
if grep -nE 'PartyBotMapObserver\.h|CopyPartyBotSpellActionCorrelation|^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]Map\.h[">]' "$cancel_action"; then
    echo "::error::CancelOwnCastAction must use CoreCommandRuntime and must not depend on the concrete Map observer registry."
    exit 1
fi
if ! grep -q 'CopySpellActionCorrelation' "$ROOT/src/game/PlayerBots/Engine/CoreCommandRuntime.h" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   ! grep -q 'GetLifetimeGeneration' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Spell correlation host adapter is missing its typed value contract or current Map/lifetime validation."
    exit 1
fi
echo "[CoreBoundary] PASS: Engine cancel action obtains SpellRuntimeId correlation through its host interface."

# Simulator fixtures keep the generic spell-correlation contract on the current Map.
# Live object access stays inside explicit Map-owned test actions; the bridge
# itself implements only the scalar CoreCommandRuntime contract.
simulator_runtime="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if ! grep -q 'bool CopySpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'currentMap->GetLifetimeGeneration()' "$simulator_runtime"; then
    echo "::error::SimulatorCoreAdapter must resolve SpellRuntimeId correlation through the bridge and validate the current Map lifetime."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator CoreActionRuntime resolves Spell correlation through the current-Map bridge contract."

# Shaman timed-Heal fixtures must exercise ordinary Core lifecycle.
# Keep their PlayerAI probes passive; no legacy deferred-admission adapter may
# return to the F57b/F57d rank fixtures.
simulator_spell_fixtures="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
f57b_fixture="$(sed -n '/F57b ordinary Core lifecycle:/,/F57c:/p' "$simulator_spell_fixtures")"
f57d_fixture="$(sed -n '/F57d ordinary Core lifecycle:/,/F56ak:/p' "$simulator_spell_fixtures")"
for fixture_name in F57b F57d; do
    fixture_body="$f57b_fixture"
    if [[ "$fixture_name" == "F57d" ]]; then
        fixture_body="$f57d_fixture"
    fi
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$fixture_body"; then
        echo "::error::$fixture_name must prove ordinary Core cast/interrupt lifecycle without the deferred-admission transaction."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: Shaman LHW rank fixtures use passive Core lifecycle observation, not deferred admission."

# The deleted-target projectile fixture needs a deterministic live-target control.
f54g_deleted_fixture="$(sed -n '/F54g deleted-target boundary:/,/F54n:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54g_deleted_fixture" ]] ||
   ! grep -q 'SPELL_ATTR_EX3_ALWAYS_HIT' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedAlwaysHitApplied' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedSavedRootAttributesEx3' <<< "$f54g_deleted_fixture"; then
    echo "::error::F54g deleted-target fixture must force the live control projectile to hit and restore the shared SpellEntry flags."
    exit 1
fi
echo "[CoreBoundary] PASS: F54g delayed-projectile control hit is deterministic and restores the DBC SpellEntry."

f54q_fixture="$(sed -n '/F54q: exercise ordinary Core timed-cast interruption/,/F54r:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54q_fixture" ]] ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls' <<< "$f54q_fixture" ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54q_fixture" ||
   ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$f54q_fixture" ||
   ! grep -q 'gcdCommittedAtPrepare' <<< "$f54q_fixture" ||
   ! grep -q 'gcdResetOnInterrupt' <<< "$f54q_fixture"; then
    echo "::error::F54q must use a passive lifecycle probe and ordinary Core timed-cast interruption, not deferred admission."
    exit 1
fi
echo "[CoreBoundary] PASS: F54q interruption uses ordinary Core timed-cast lifecycle without admission policy."

# Direct-Heal target relation belongs to the owning-Map Bot preflight.
# For a caster-target spell, a different injured member of the same Group must
# be rejected before an ordinary Core Spell is dispatched.
f54n_fixture="$(sed -n '/F54n: the first whole-action Complete case is Desperate Prayer/,/F54o:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54n_fixture" ]] ||
   ! grep -q 'f54nWrongRecipientRejected' <<< "$f54n_fixture" ||
   ! grep -q 'f54nOtherGroupRecipientGuid' <<< "$f54n_fixture" ||
   ! grep -q 'tank->GetGroup() == group.get()' <<< "$f54n_fixture" ||
   ! grep -q 'f54nSnapshot->FindMember(f54nOtherGroupRecipientGuid)' <<< "$f54n_fixture" ||
   ! grep -q 'f54nHealerAI->CanCastDirectHeal(' <<< "$f54n_fixture"; then
    echo "::error::F54n must prove the owning-Map Bot preflight rejects a non-caster same-Group target before Core dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: caster-target Heal recipient policy is enforced by owning-Map Bot preflight before Core dispatch."

# F56an recipient policy must run in the owning-Map Bot preflight, before Core dispatch.
# Anchor both markers to their standalone comments; the diagnostic log line
# repeats the start text and must not open a second sed range through the file tail.
f56an_fixture="$(sed -n '/^[[:space:]]*\/\/ F56an owning-Map Priest Bot direct-Heal preflight:$/,/^[[:space:]]*\/\/ F56ao:/p' "$simulator_spell_fixtures")"
if [[ -z "$f56an_fixture" ]] ||
   ! grep -q 'PartyBotAI' <<< "$f56an_fixture" ||
   ! grep -q 'CanCastDirectHeal' <<< "$f56an_fixture" ||
   ! grep -q 'EstimateSupportedInstantDirectHealThreat' <<< "$f56an_fixture" ||
   ! grep -q 'f56anCastTimeEstimateUnknown' <<< "$f56an_fixture" ||
   ! grep -q 'f56anNoCoreDispatch' <<< "$f56an_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|->CastSpell[[:space:]]*\(|DoCastSpell[[:space:]]*\(|StartDirectHeal[[:space:]]*\(' <<< "$f56an_fixture"; then
    echo "::error::F56an must use owning-Map PartyBotAI preflight, keep cast-time Heal estimation Unknown and dispatch no Core spell."
    exit 1
fi
echo "[CoreBoundary] PASS: F56an Group-recipient policy is checked by PartyBotAI before any Core spell dispatch."

# F54u cross-Map recipient lifecycle must use ordinary Core cast semantics.
# Preserve the real Map transfer and same-Group membership while forbidding
# the old admission adapter and its pre-impact policy callbacks.
f54u_fixture="$(sed -n '/F54u: an ordinary Core cast must lose an explicit recipient/,/^[[:space:]]*f54uPassed =/p' "$simulator_spell_fixtures")"
if [[ -z "$f54u_fixture" ]] ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNoAdmissionCapability' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNativeFailed' <<< "$f54u_fixture" ||
   ! grep -q 'f54uGcdRetainedAfterFailure' <<< "$f54u_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|destinationAdapter|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|f54uAdapter' <<< "$f54u_fixture"; then
    echo "::error::F54u must exercise ordinary Core cross-Map target-loss lifecycle with no deferred-admission adapter."
    exit 1
fi
echo "[CoreBoundary] PASS: F54u cross-Map target-loss fixture uses passive ordinary-Core lifecycle observation, not admission policy."

# F55b–F55d now use ordinary Core Spell semantics with passive value observers.
# The old Group/hostile-snapshot denial adapter must not return to these fixtures.
f55b_fixture="$(sed -n '/^[[:space:]]*\/\/ F55b: remove the caster from its real five-member Group/,/^[[:space:]]*\/\/ F55c: add a third live hostile reference/p' "$simulator_spell_fixtures")"
f55c_fixture="$(sed -n '/^[[:space:]]*\/\/ F55c: add a third live hostile reference/,/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/p' "$simulator_spell_fixtures")"
f55d_fixture="$(sed -n '/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/,/^[[:space:]]*\/\/ F54q: exercise ordinary Core timed-cast interruption/p' "$simulator_spell_fixtures")"
for fixture_name in F55b F55c F55d; do
    fixture_body="$f55b_fixture"
    case "$fixture_name" in
        F55c) fixture_body="$f55c_fixture" ;;
        F55d) fixture_body="$f55d_fixture" ;;
    esac
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmission|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|authorizeSkipped|terminalFailed|noEffects' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'CastSpell(healer, f54nDesperatePrayer, false)' <<< "$fixture_body" ||
       ! grep -q 'countPendingSpellEvent' <<< "$fixture_body" ||
       ! grep -qE 'terminalSucceeded|terminalSuccess' <<< "$fixture_body"; then
        echo "::error::$fixture_name must use ordinary Core Player::CastSpell and passive lifecycle observation; deferred admission/rejection assertions are forbidden."
        exit 1
    fi
done
if ! grep -q 'RemoveMember(f55bCasterGuid, GROUP_LEAVE)' <<< "$f55b_fixture" ||
   ! grep -q 'f55cLateReferenceAdded' <<< "$f55c_fixture" ||
   ! grep -q 'f55cThreatFanoutMatches' <<< "$f55c_fixture" ||
   ! grep -q 'f55dMutationApplied' <<< "$f55d_fixture" ||
   ! grep -q 'f55dThreatFanoutMatches' <<< "$f55d_fixture" ||
   ! grep -q 'f55eStableSnapshotAccepted' <<< "$f55d_fixture"; then
    echo "::error::F55b–F55d ordinary-Core Group/hostile-reference mutation and impact assertions are incomplete."
    exit 1
fi
echo "[CoreBoundary] PASS: F55b–F55d use passive ordinary-Core Heal lifecycle and no deferred admission adapter."

# The simulator must use the same passive ordinary-Core lifecycle as production.
if grep -nE 'dynamic_cast<.*Admission|std::is_base_of<.*Admission' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Simulator fixtures must not probe the retired admission capability."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator spell lifecycle probes are passive and use ordinary Core commands."

echo "[CoreBoundary] Scope is intentionally partial; remaining generic Core touchpoints stay gated by CORE-BOUNDARY-AUDIT.md."


# Compile and execute passive MapRuntimeObserver contract tests.
observer_test_dir="$(mktemp -d)"
trap 'rm -rf "$observer_test_dir"' EXIT
"${CXX:-c++}" -std=c++14 -pthread -I"$ROOT/src/game" \
    "$ROOT/src/game/AI/tests/PlayerDamageObserverTests.cpp" \
    "$ROOT/src/game/AI/PlayerDamageObserver.cpp" \
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp" \
    -o "$observer_test_dir/player-observer-contract-tests"
"$observer_test_dir/player-observer-contract-tests"
echo "[CoreBoundary] PASS: passive observer contract tests"

echo "[CoreBoundary] PASS: ChatHandler PartyBot commands consume PlayerBotMgr settings through public host getters."

# Cooldown expiry is compared on the owning Map clock. A not-yet-updated Map has a
# default TimePoint, so the shared helper falls back to World time and finally Clock::now.
spell_caster_source="$ROOT/src/game/Objects/SpellCaster.cpp"
spell_cooldown_helper="$(sed -n '/^TimePoint SpellCaster::GetCooldownClockTime() const/,/^}/p' "$spell_caster_source")"
spell_gcd_block="$(sed -n '/^void SpellCaster::AddGCD(/,/^}/p' "$spell_caster_source")"
spell_cooldown_block="$(sed -n '/^void SpellCaster::AddCooldown(/,/^}/p' "$spell_caster_source")"
spell_permanent_cooldown_block="$(sed -n '/^bool SpellCaster::IsSpellOnPermanentCooldown(/,/^}/p' "$spell_caster_source")"
spell_lockout_block="$(sed -n '/^void SpellCaster::LockOutSpells(/,/^}/p' "$spell_caster_source")"
spell_expire_block="$(sed -n '/^bool SpellCaster::GetExpireTime(/,/^}/p' "$spell_caster_source")"
if [[ -z "$spell_cooldown_helper" ]] ||
   ! grep -Fq "Map const* const map = GetMap();" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "if (mapNow != TimePoint())" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "TimePoint const worldNow = sWorld.GetCurrentClockTime();" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "Clock::now()" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_gcd_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_cooldown_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_permanent_cooldown_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_lockout_block" ||
   ! grep -Fq "GetCatCDExpireTime(catExpireTime)" <<<"$spell_expire_block"; then
    echo "::error::SpellCaster cooldown/GCD/permanent/lockout paths must use the shared initialized-Map clock helper."
    exit 1
fi
echo "[CoreBoundary] PASS: SpellCaster cooldown/GCD/permanent/lockout paths use the shared initialized-Map clock helper."

# Player overrides SpellCaster::AddCooldown. It must share the same clock
# for existing-entry checks, permanent/ordinary inserts and cooldown-category GCD.
player_cooldown_block="$(sed -n '/^void Player::AddCooldown(/,/^void Player::RemoveSpellCooldown(/p' "$player_source")"
spell_permanent_cooldown_block="$(sed -n '/^bool SpellCaster::IsSpellOnPermanentCooldown(/,/^}/p' "$spell_caster_source")"
spell_lockout_block="$(sed -n '/^void SpellCaster::LockOutSpells(/,/^}/p' "$spell_caster_source")"
spell_expire_block="$(sed -n '/^bool SpellCaster::GetExpireTime(/,/^}/p' "$spell_caster_source")"
if [[ -z "$player_cooldown_block" ]] ||
   ! grep -Fq "TimePoint const now = GetCooldownClockTime();" <<<"$player_cooldown_block" ||
   ! grep -Fq "cdData->IsSpellCDExpired(now)" <<<"$player_cooldown_block" ||
   ! grep -Fq "cdData->IsCatCDExpired(now)" <<<"$player_cooldown_block" ||
   ! grep -Fq "m_cooldownMap.AddCooldown(now," <<<"$player_cooldown_block" ||
   ! grep -Fq "std::chrono::milliseconds(recTime) + now" <<<"$player_cooldown_block"; then
    echo "::error::Player cooldown insertion/expiry checks and SpellCaster permanent/lockout readers must share the owning Map clock, with World fallback only off-Map."
    exit 1
fi
echo "[CoreBoundary] PASS: Player and SpellCaster cooldown/lockout paths share the owning Map clock."

# Creature overrides SpellCaster::AddCooldown as well; keep it in the same clock domain.
creature_cooldown_block="$(sed -n '/^void Creature::AddCooldown(/,/^time_t Creature::GetRespawnTimeEx(/p' "$creature_source")"
if [[ -z "$creature_cooldown_block" ]] ||
   ! grep -Fq "TimePoint const now = GetCooldownClockTime();" <<<"$creature_cooldown_block" ||
   ! grep -Fq "m_cooldownMap.AddCooldown(now," <<<"$creature_cooldown_block"; then
    echo "::error::Creature cooldown insertion must use the owning Map clock, with World fallback only off-Map."
    exit 1
fi
echo "[CoreBoundary] PASS: Creature cooldown insertion uses the owning Map clock."

# Item-use ownership was moved behind passive MapRuntimeObserver events. Keep
# Bot correlation helpers out of generic Spell and PlayerAI APIs even while
# their separate deferred-spell/admission work remains under audit.
item_use_generic_files=(
    "src/game/Spells/Spell.h"
    "src/game/Spells/Spell.cpp"
    "src/game/AI/PlayerAI.h"
    "src/game/AI/PlayerAI.cpp"
)
for relative_path in "${item_use_generic_files[@]}"; do
    source_file="$ROOT/$relative_path"
    if grep -nE 'PartyBotItemUse|HasPartyBotItemUseCorrelation|GetPartyBotItemUse|OnItemUse(Preparing|ChildPreparing|SlotSkipped|DispatchComplete|ChildFinished|Mutation)' "$source_file"; then
        echo "::error::Bot-specific item-use correlation found in generic Core API: $relative_path"
        exit 1
    fi
done

# Movement correlation is a generic Core request identity and terminal value;
# Engine Action/Encounter identity must stay in the PlayerBots bridge.
movement_generic_files=(
    "$ROOT/src/game/Movement/MotionMaster.h"
    "$ROOT/src/game/Movement/MotionMaster.cpp"
    "$ROOT/src/game/Movement/PointMovementGenerator.h"
    "$ROOT/src/game/Movement/PointMovementGenerator.cpp"
    "$ROOT/src/game/AI/PlayerAI.h"
)
if grep -nE 'MovePointForEngine|EngineActionId|engineEncounterId|OnPointMovementResult|PlayerPointMovementResult|m_engineActionId|m_engineEncounterId|engineArrivalTolerance' "${movement_generic_files[@]}"; then
    echo "::error::Engine-specific movement correlation found in generic Core movement/AI APIs."
    exit 1
fi

# Item-use observation carries actor GUIDs and strong Core identities; the
# bridge resolves the actor on the owning Map thread and revalidates its binding.
item_use_observer_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE '(OnPlayerItemUse|NotifyPlayerItemUse)[A-Za-z]*[[:space:]]*\([[:space:]]*Player[[:space:]]*\*' "${item_use_observer_files[@]}"; then
    echo "::error::Item-use observer APIs must carry actor GUIDs, not borrowed Player pointers."
    exit 1
fi
echo "[CoreBoundary] PASS: item-use observer contracts carry actor GUIDs and Core identities."
if ! grep -q 'value.mapBindingGeneration=mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp" ||
   ! grep -q 'child.mapBindingGeneration=dispatch.mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp" ||
   ! grep -q 'player->GetMapBindingGeneration()==value.mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp"; then
    echo "::error::Item-use correlation must capture, propagate and revalidate the Player Map binding generation."
    exit 1
fi
echo "[CoreBoundary] PASS: item-use correlation revalidates Player Map binding generation."


# Spell terminal reporting is value-only: the callback and notifier may not
# borrow Player/Spell objects or expose Engine action identity.
spell_terminal_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE 'OnPlayerSpellFinished[[:space:]]*\([[:space:]]*(Player|Spell)[[:space:]]*[*&]|NotifyPlayerSpellFinished[[:space:]]*\([[:space:]]*(Player|Spell)[[:space:]]*[*&]' "${spell_terminal_files[@]}"; then
    echo "::error::Spell terminal observer must carry value-only facts, not borrowed Core objects."
    exit 1
fi
if grep -nE 'NotifyPlayerSpellFinished[[:space:]]*\([[:space:]]*\*' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Spell finish must not pass live Core object references to observers."
    exit 1
fi

# Action correlation must live in the bridge/simulator registry, never on Core Spell.
spell_trace_coupling_refs="$(grep -RIlE 'm_partyBotTrace|GetPartyBotTrace|IsPartyBotTrace|SetPartyBotTraceCorrelation|OnPlayerSpellPreparingLegacySimulator|NotifyPlayerSpellPreparingLegacySimulator' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$spell_trace_coupling_refs" ]]; then
    echo "::error::Bot trace identity or borrowed prepare callback escaped Core Spell."
    printf '%s\n' "$spell_trace_coupling_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: Core Spell has no Bot trace identity and no borrowed prepare callback."


# The observer contracts must stay passive: no action admission, authorization,
# pre-impact policy or Engine action identity is allowed in these generic APIs.
observer_headers=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/AI/PlayerDamageObserver.h"
)
if grep -nE 'PartyBot|partybot|PartyCoordinator|ActionId|EncounterId|EngineAction|Admission|Authorize|PreImpact' "${observer_headers[@]}"; then
    echo "::error::A generic Core observer contract contains Bot/Engine policy or identity."
    exit 1
fi

echo "[CoreBoundary] PASS: migrated generic Map/Player/Unit/observer/SpellCaster seams contain no PartyBot policy dependency."
echo "[CoreBoundary] PASS: item-use correlation remains outside generic Spell/PlayerAI APIs."
echo "[CoreBoundary] PASS: movement correlation uses generic Core identities and passive terminal observations."
# The owning-Map snapshot bridge must read Bot spell action identity only
# from its SpellRuntimeId-keyed correlation registry, never from Core Spell fields.
if grep -nE 'GetPartyBotTrace(ActionId|EncounterId|TargetGuid)|IsPartyBotTraceEngineAction' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"; then
    echo "::error::PartyBotMapObserver must source Spell action metadata from its bridge-owned correlation registry."
    exit 1
fi

echo "[CoreBoundary] PASS: Spell terminal observations contain values only and are not Bot-trace gated."
echo "[CoreBoundary] PASS: in-flight Heal action metadata is sourced from bridge-owned SpellRuntimeId correlation."
# The old Heal-only admission interface and deferred Core Spell transaction
# have been removed. Keep this boundary closed: policy stays in owning-Map Bot
# preflight, while ordinary Core owns cast/impact/GCD/resource/threat semantics.
retired_spell_policy_pattern='PlayerSpellCastAdmission|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|OnDirectDamageSpellCastPreImpactAuthorize|m_partyBotDeferred|SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission|PartyBotSpellAdmission|CapturePartyBotDeferred|IsPartyBotDeferred|CommitPartyBotDeferred|RejectPartyBotDeferred'
retired_spell_policy_refs="$(grep -RIlE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$retired_spell_policy_refs" ]]; then
    echo "::error::Retired spell-admission/deferred transaction symbols returned to game source."
    printf '%s\n' "$retired_spell_policy_refs"
    grep -RInE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' || true
    exit 1
fi
if [[ -e "$ROOT/src/game/AI/PlayerSpellCastAdmission.h" ]]; then
    echo "::error::The retired PlayerSpellCastAdmission capability header must remain deleted."
    exit 1
fi
echo "[CoreBoundary] PASS: no PlayerSpellCastAdmission API or deferred spell transaction remains in PlayerAI, Spell or PlayerBots."

spell_cpp_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.cpp" | sort || true)"
spell_h_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.h" | sort || true)"
if [[ -n "$spell_cpp_engine_includes" || -n "$spell_h_engine_includes" ]] ||
   grep -nE 'PartyBotEngine::|PlayerBots/Engine' "$ROOT/src/game/Spells/Spell.cpp" "$ROOT/src/game/Spells/Spell.h" ||
   grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]([^">]*/)?PlayerBots/Engine/' "$ROOT/src/game/AI/PlayerAI.h" ||
   grep -nF '#include "PlayerAI.h"' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Generic Spell must not depend on PlayerAI or PartyBot Engine contracts."
    exit 1
fi
echo "[CoreBoundary] PASS: generic Spell and PlayerAI are independent of PartyBot Engine headers/contracts."

# Crowd Control no longer has a generic Spell deferred-admission or pre-impact
# authorization path. Its exact live target and reservation checks run in the
# owning Bot's CanCast/Start preflight before ordinary Core DoCastSpell.
cc_deferred_symbols='DeferCrowdControlEffectsUntilImpact|OnCrowdControlSpellCastPreImpactAuthorize|crowdControlEffectsRequested|CapturePartyBotDeferredCrowdControl|IsPartyBotDeferredCrowdControl|IsSafePartyBotDeferredCrowdControl'
if grep -nE "$cc_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Crowd Control must stay outside the generic Core deferred Spell transaction."
    exit 1
fi
echo "[CoreBoundary] PASS: Crowd Control uses ordinary Core casts with owning-Map preflight."

# The owning-Map CC preflight must retain the exact static Polymorph profile;
# the old generic Spell shape gate was moved here rather than weakened.
cc_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
for cc_profile_fact in \
    'spell->Effect[1] != SPELL_EFFECT_APPLY_AURA' \
    'spell->EffectApplyAuraName[1] != SPELL_AURA_TRANSFORM' \
    'spell->Effect[2] != SPELL_EFFECT_DISPEL_MECHANIC' \
    'spell->EffectImplicitTargetA[2] != TARGET_UNIT_ENEMY' \
    'spell->EffectRadiusIndex[2] != 0' \
    'spell->EffectChainTarget[2] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$cc_profile_fact" "$cc_preflight"; then
        echo "::error::PartyBotAI CC preflight lost a required static Polymorph profile constraint: $cc_profile_fact"
        exit 1
    fi
done
echo "[CoreBoundary] PASS: owning-Map CC preflight enforces the exact reagent-free Polymorph profile."
if grep -nE 'm_partyBotDeferred|m_deferredCastState' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::CoreCombatSimulator must validate deferred Spell behavior through runtime outcomes, not private Spell storage."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator does not inspect private deferred Spell state."

# Direct-damage DBC policy belongs to the owning-Map PartyBot preflight.
# Spell's remaining helper is limited to cast-instance and resolved-target facts.
direct_damage_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
if ! grep -qF 'IsSupportedPartyBotDirectDamageSpellProfile(spell)' "$direct_damage_preflight"; then
    echo "::error::Direct-damage DBC profile must be checked by PartyBotAI before ordinary Core dispatch."
    exit 1
fi
for direct_damage_profile_fact in \
    'spell->ScriptId != 0' \
    'spell->speed != 0.0f' \
    '!spell->IsDirectDamageSpell()' \
    'spell->IsReflectableSpell()' \
    'spell->IsAreaOfEffectSpell()' \
    'spell->CanTriggerWeaponProcs()' \
    'spell->HasDirectThreatIncreaseEffect()' \
    'spell->EquippedItemClass != -1' \
    'spell->Effect[0] != SPELL_EFFECT_SCHOOL_DAMAGE' \
    'spell->EffectImplicitTargetA[0] != TARGET_UNIT_ENEMY' \
    'spell->EffectChainTarget[0] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$direct_damage_profile_fact" "$direct_damage_preflight"; then
        echo "::error::PartyBotAI direct-damage profile lost a static SpellEntry constraint: $direct_damage_profile_fact"
        exit 1
    fi
done
# Direct-damage DBC/profile and tactical races belong exclusively to the owning-Map
# PartyBot dispatch preflight. Generic PlayerAI/Spell must not retain a second
# direct-damage admission, target-shape, context-capture or pre-impact path.
direct_damage_deferred_symbols='DeferDirectDamageEffectsUntilImpact|OnDirectDamageSpellCastPreImpactAuthorize|directDamageEffectsRequested|CapturePartyBotDeferredDirectDamageImpactContext|IsPartyBotDeferredDirectDamageImpactContextCurrent|IsSafePartyBotDeferredDirectDamageShape|PartyBotDeferredDirectDamage'
if grep -nE "$direct_damage_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Direct damage must use ordinary Core casts after owning-Map Engine preflight; legacy deferred hooks are forbidden."
    exit 1
fi
echo "[CoreBoundary] PASS: direct damage has no generic Core deferred-admission or pre-impact policy path."

# DirectDamage Start transports an Engine-produced identity/assignment receipt.
# Threat budget and action-scoped reservation are handled by PartyBotEngine before
# ExecuteCoreCommand; the action binds AddOwnership and rolls it back on rejection.
direct_damage_start_runtime_block="$(sed -n '/virtual bool StartDirectDamage(/,/virtual bool CanCastCrowdControl(/p' "$command_runtime")"
direct_damage_start_host_block="$(sed -n '/^bool PartyBotAI::StartDirectDamage(/,/^}/p' "$partybot_ai_source")"
direct_damage_start_action_block="$(sed -n '/    ActionExecutionResult ExecuteCoreCommand(/,/    static ActionExecutionResult Reject(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
direct_damage_prepare_block="$(sed -n '/    static bool PrepareGroupRaidStartIdentity(/,/    static void RejectBoundAssignment(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
direct_damage_reject_block="$(sed -n '/    static void RejectBoundAssignment(/,/    static ActionExecutionResult Reject(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
if ! grep -Fq "CoreCommandDirectDamageStartIdentity const&" <<< "$direct_damage_start_runtime_block" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const& identity" "$party_bot_ai_header" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const& identity" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const&" <<< "$direct_damage_start_action_block" ||
   ! grep -Fq "AssignmentResponsibility::AddOwnership" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "GroupRaid::CopyCurrentCompleteGroupRoster" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "GroupRaid::CopyCurrentGroupRaidObservation" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "AssignmentEventKind::BindAction" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "boundAssignment = *matchingAssignment;" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "CoreActionRejected" <<< "$direct_damage_reject_block" ||
   ! grep -Fq "authority->ApplyEvent(rejected)" <<< "$direct_damage_reject_block" ||
   ! grep -Fq "context.coordinator.InvalidateSnapshot()" <<< "$direct_damage_start_action_block" ||
   ! grep -Fq "CanCastDirectDamage(command)" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "identity.ownerBinding.value != me->GetMapBindingGeneration()" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "DoCastSpell(hostile, spell)" <<< "$direct_damage_start_host_block" ||
   grep -nE 'CoreCommandContext|context\.|snapshot\.|PartySnapshotBuilder|DecisionContext dispatchContext|AssessThreatImpactBudget|ReserveDirectDamageThreatRows|GroupRosterRegistry|GroupRaidObservationRegistry|GroupRaidAssignmentAuthorityRegistry|AssignmentEvent|BindAction' <<< "$direct_damage_start_host_block" ||
   grep -Fq "AssessThreatImpactBudget(" <<< "$direct_damage_start_host_block" ||
   grep -Fq "TryReserveThreatImpact(" <<< "$direct_damage_start_host_block" ||
   grep -Fq "ReserveDirectDamageThreatRows" "$partybot_ai_source"; then
    echo "::error::DirectDamage Start must receive an Engine-owned DTO; Engine owns threat reservations and AddOwnership bind/rejection, while the Core host keeps only live preflight and ordinary cast dispatch."
    exit 1
fi
if ! grep -Fq "AssessThreatImpactBudget(" "$engine_source" ||
   ! grep -Fq "TryReserveThreatImpact(" "$engine_source" ||
   ! grep -Fq "ReleaseThreatAction(actionId)" "$engine_source"; then
    echo "::error::PartyBotEngine must retain centralized ThreatBudget, reservation acquisition and action-failure rollback before/after DirectDamage dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: DirectDamage Start uses detached action/assignment identity; Engine owns threat budget/reservation and AddOwnership bind/rollback; owning-Map host retains live checks and ordinary Core DoCastSpell."

# No alternate Spell transaction state or opaque handles may remain.
deferred_state_refs="$(grep -RIlE 'SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$deferred_state_refs" ]]; then
    echo "::error::Deferred Spell state must be completely absent from generic Core and simulator source."
    printf '%s\n' "$deferred_state_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: no deferred Spell state/handle remains in the Core source tree."
echo "[CoreBoundary] PASS: Spell public header and implementation contain no Engine contract imports."

# Engine actions consume spell correlation through the host contract, not the concrete
# PartyBot Map observer implementation. The host performs actor/current-Map/lifetime
# validation before consulting its private SpellRuntimeId registry.
cancel_action="$ROOT/src/game/PlayerBots/Engine/CancelOwnCastAction.h"
if grep -nE 'PartyBotMapObserver\.h|CopyPartyBotSpellActionCorrelation|^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]Map\.h[">]' "$cancel_action"; then
    echo "::error::CancelOwnCastAction must use CoreActionRuntime and must not depend on the concrete Map observer registry."
    exit 1
fi
if ! grep -q 'CopySpellActionCorrelation' "$ROOT/src/game/PlayerBots/Engine/CoreCommandRuntime.h" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   ! grep -q 'GetLifetimeGeneration' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Spell correlation host adapter is missing its typed value contract or current Map/lifetime validation."
    exit 1
fi
echo "[CoreBoundary] PASS: Engine cancel action obtains SpellRuntimeId correlation through its host interface."

# The simulator host is also a CoreActionRuntime implementation. Keep it on
# the same typed, current-Map correlation contract instead of silently falling
# back to CoreActionRuntime's fail-closed default.
simulator_runtime="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if ! grep -q 'bool CopySpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'currentMap->GetLifetimeGeneration()' "$simulator_runtime"; then
    echo "::error::SimulatorCoreAdapter must resolve SpellRuntimeId correlation through the bridge and validate the current Map lifetime."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator CoreActionRuntime resolves Spell correlation through the current-Map bridge contract."

# Shaman timed-Heal fixtures must exercise ordinary Core lifecycle.
# Keep their PlayerAI probes passive; no legacy deferred-admission adapter may
# return to the F57b/F57d rank fixtures.
simulator_spell_fixtures="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
f57b_fixture="$(sed -n '/F57b ordinary Core lifecycle:/,/F57c:/p' "$simulator_spell_fixtures")"
f57d_fixture="$(sed -n '/F57d ordinary Core lifecycle:/,/F56ak:/p' "$simulator_spell_fixtures")"
for fixture_name in F57b F57d; do
    fixture_body="$f57b_fixture"
    if [[ "$fixture_name" == "F57d" ]]; then
        fixture_body="$f57d_fixture"
    fi
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$fixture_body"; then
        echo "::error::$fixture_name must prove ordinary Core cast/interrupt lifecycle without the deferred-admission transaction."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: Shaman LHW rank fixtures use passive Core lifecycle observation, not deferred admission."

# The deleted-target projectile fixture needs a deterministic live-target control.
f54g_deleted_fixture="$(sed -n '/F54g deleted-target boundary:/,/F54n:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54g_deleted_fixture" ]] ||
   ! grep -q 'SPELL_ATTR_EX3_ALWAYS_HIT' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedAlwaysHitApplied' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedSavedRootAttributesEx3' <<< "$f54g_deleted_fixture"; then
    echo "::error::F54g deleted-target fixture must force the live control projectile to hit and restore the shared SpellEntry flags."
    exit 1
fi
echo "[CoreBoundary] PASS: F54g delayed-projectile control hit is deterministic and restores the DBC SpellEntry."

f54q_fixture="$(sed -n '/F54q: exercise ordinary Core timed-cast interruption/,/F54r:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54q_fixture" ]] ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls' <<< "$f54q_fixture" ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54q_fixture" ||
   ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$f54q_fixture" ||
   ! grep -q 'gcdCommittedAtPrepare' <<< "$f54q_fixture" ||
   ! grep -q 'gcdResetOnInterrupt' <<< "$f54q_fixture"; then
    echo "::error::F54q must use a passive lifecycle probe and ordinary Core timed-cast interruption, not deferred admission."
    exit 1
fi
echo "[CoreBoundary] PASS: F54q interruption uses ordinary Core timed-cast lifecycle without admission policy."

# Direct-Heal target relation belongs to the owning-Map Bot preflight.
# For a caster-target spell, a different injured member of the same Group must
# be rejected before an ordinary Core Spell is dispatched.
f54n_fixture="$(sed -n '/F54n: the first whole-action Complete case is Desperate Prayer/,/F54o:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54n_fixture" ]] ||
   ! grep -q 'f54nWrongRecipientRejected' <<< "$f54n_fixture" ||
   ! grep -q 'f54nOtherGroupRecipientGuid' <<< "$f54n_fixture" ||
   ! grep -q 'tank->GetGroup() == group.get()' <<< "$f54n_fixture" ||
   ! grep -q 'f54nSnapshot->FindMember(f54nOtherGroupRecipientGuid)' <<< "$f54n_fixture" ||
   ! grep -q 'f54nHealerAI->CanCastDirectHeal(' <<< "$f54n_fixture"; then
    echo "::error::F54n must prove the owning-Map Bot preflight rejects a non-caster same-Group target before Core dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: caster-target Heal recipient policy is enforced by owning-Map Bot preflight before Core dispatch."

# F56an recipient policy must run in the owning-Map Bot preflight, before Core dispatch.
# Anchor both markers to their standalone comments; the diagnostic log line
# repeats the start text and must not open a second sed range through the file tail.
f56an_fixture="$(sed -n '/^[[:space:]]*\/\/ F56an owning-Map Priest Bot direct-Heal preflight:$/,/^[[:space:]]*\/\/ F56ao:/p' "$simulator_spell_fixtures")"
if [[ -z "$f56an_fixture" ]] ||
   ! grep -q 'PartyBotAI' <<< "$f56an_fixture" ||
   ! grep -q 'CanCastDirectHeal' <<< "$f56an_fixture" ||
   ! grep -q 'EstimateSupportedInstantDirectHealThreat' <<< "$f56an_fixture" ||
   ! grep -q 'f56anCastTimeEstimateUnknown' <<< "$f56an_fixture" ||
   ! grep -q 'f56anNoCoreDispatch' <<< "$f56an_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|->CastSpell[[:space:]]*\(|DoCastSpell[[:space:]]*\(|StartDirectHeal[[:space:]]*\(' <<< "$f56an_fixture"; then
    echo "::error::F56an must use owning-Map PartyBotAI preflight, keep cast-time Heal estimation Unknown and dispatch no Core spell."
    exit 1
fi
echo "[CoreBoundary] PASS: F56an Group-recipient policy is checked by PartyBotAI before any Core spell dispatch."

# F54u cross-Map recipient lifecycle must use ordinary Core cast semantics.
# Preserve the real Map transfer and same-Group membership while forbidding
# the old admission adapter and its pre-impact policy callbacks.
f54u_fixture="$(sed -n '/F54u: an ordinary Core cast must lose an explicit recipient/,/^[[:space:]]*f54uPassed =/p' "$simulator_spell_fixtures")"
if [[ -z "$f54u_fixture" ]] ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNoAdmissionCapability' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNativeFailed' <<< "$f54u_fixture" ||
   ! grep -q 'f54uGcdRetainedAfterFailure' <<< "$f54u_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|destinationAdapter|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|f54uAdapter' <<< "$f54u_fixture"; then
    echo "::error::F54u must exercise ordinary Core cross-Map target-loss lifecycle with no deferred-admission adapter."
    exit 1
fi
echo "[CoreBoundary] PASS: F54u cross-Map target-loss fixture uses passive ordinary-Core lifecycle observation, not admission policy."

# F55b–F55d now use ordinary Core Spell semantics with passive value observers.
# The old Group/hostile-snapshot denial adapter must not return to these fixtures.
f55b_fixture="$(sed -n '/^[[:space:]]*\/\/ F55b: remove the caster from its real five-member Group/,/^[[:space:]]*\/\/ F55c: add a third live hostile reference/p' "$simulator_spell_fixtures")"
f55c_fixture="$(sed -n '/^[[:space:]]*\/\/ F55c: add a third live hostile reference/,/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/p' "$simulator_spell_fixtures")"
f55d_fixture="$(sed -n '/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/,/^[[:space:]]*\/\/ F54q: exercise ordinary Core timed-cast interruption/p' "$simulator_spell_fixtures")"
for fixture_name in F55b F55c F55d; do
    fixture_body="$f55b_fixture"
    case "$fixture_name" in
        F55c) fixture_body="$f55c_fixture" ;;
        F55d) fixture_body="$f55d_fixture" ;;
    esac
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmission|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|authorizeSkipped|terminalFailed|noEffects' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'CastSpell(healer, f54nDesperatePrayer, false)' <<< "$fixture_body" ||
       ! grep -q 'countPendingSpellEvent' <<< "$fixture_body" ||
       ! grep -qE 'terminalSucceeded|terminalSuccess' <<< "$fixture_body"; then
        echo "::error::$fixture_name must use ordinary Core Player::CastSpell and passive lifecycle observation; deferred admission/rejection assertions are forbidden."
        exit 1
    fi
done
if ! grep -q 'RemoveMember(f55bCasterGuid, GROUP_LEAVE)' <<< "$f55b_fixture" ||
   ! grep -q 'f55cLateReferenceAdded' <<< "$f55c_fixture" ||
   ! grep -q 'f55cThreatFanoutMatches' <<< "$f55c_fixture" ||
   ! grep -q 'f55dMutationApplied' <<< "$f55d_fixture" ||
   ! grep -q 'f55dThreatFanoutMatches' <<< "$f55d_fixture" ||
   ! grep -q 'f55eStableSnapshotAccepted' <<< "$f55d_fixture"; then
    echo "::error::F55b–F55d ordinary-Core Group/hostile-reference mutation and impact assertions are incomplete."
    exit 1
fi
echo "[CoreBoundary] PASS: F55b–F55d use passive ordinary-Core Heal lifecycle and no deferred admission adapter."

# The simulator must use the same passive ordinary-Core lifecycle as production.
if grep -nE 'dynamic_cast<.*Admission|std::is_base_of<.*Admission' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Simulator fixtures must not probe the retired admission capability."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator spell lifecycle probes are passive and use ordinary Core commands."

echo "[CoreBoundary] Scope is intentionally partial; remaining generic Core touchpoints stay gated by CORE-BOUNDARY-AUDIT.md."


# Compile and execute passive MapRuntimeObserver contract tests.
observer_test_dir="$(mktemp -d)"
trap 'rm -rf "$observer_test_dir"' EXIT
"${CXX:-c++}" -std=c++14 -pthread -I"$ROOT/src/game" \
    "$ROOT/src/game/AI/tests/PlayerDamageObserverTests.cpp" \
    "$ROOT/src/game/AI/PlayerDamageObserver.cpp" \
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp" \
    -o "$observer_test_dir/player-observer-contract-tests"
"$observer_test_dir/player-observer-contract-tests"

stop_point_action="$ROOT/src/game/PlayerBots/Engine/StopPointMovementAction.h"
stop_point_dto="$(sed -n '/^struct CoreCommandPointMovementIdentity/,/^};/p' "$decision_context")"
stop_point_getter="$(sed -n '/CoreCommandPointMovementIdentity GetCoreCommandPointMovementIdentity()/,/^    }/p' "$decision_context")"
production_stop_point_block="$(sed -n '/bool PartyBotAI::OwnsPointMovementRequest(/,/void PartyBotAI::OnPointMovementFinished(/p' "$partybot_ai_source")"
runtime_stop_point_block="$(sed -n '/virtual CoreCommandResult InspectStopPointMovement(/,/A direct MainTank-assist intent/p' "$command_runtime")"
stop_point_fixture_contexts="$(
    sed -n '/DecisionContext stopPointBridgeContext(/,/ActionId const moveToStopActionA/p' "$core_combat_simulator_source"
    sed -n '/DecisionContext stopPointContextA(/,/DecisionReport stopPointReportA/p' "$core_combat_simulator_source"
    sed -n '/DecisionContext legacyPointContext(/,/DecisionReport legacyPointReport/p' "$core_combat_simulator_source"
    sed -n '/DecisionContext stopPointContextC(/,/DecisionReport stopPointReportC/p' "$core_combat_simulator_source"
)"
if ! grep -Fq "OwnsPointMovementRequest(" "$command_runtime" ||
   ! grep -Fq "InspectStopPointMovement(" "$command_runtime" ||
   ! grep -Fq "StartStopPointMovement(" "$command_runtime" ||
   ! grep -Fq "CoreCommandPointMovementIdentity const&" "$command_runtime" ||
   ! grep -Fq "PartyBotEngine::CoreCommandPointMovementIdentity const& identity" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandActorIdentity actor;" <<<"$stop_point_dto" ||
   ! grep -Fq "std::uint64_t requestIdentity = 0;" <<<"$stop_point_dto" ||
   ! grep -Fq "std::uint32_t pointId = 0;" <<<"$stop_point_dto" ||
   ! grep -Fq "std::uint64_t encounterId = 0;" <<<"$stop_point_dto" ||
   ! grep -Fq "identity.encounterId = encounter.encounterId;" <<<"$stop_point_getter" ||
   ! grep -Fq "identity.encounterActive = encounter.active;" <<<"$stop_point_getter" ||
   ! grep -Fq "GetCoreCommandPointMovementIdentity()" "$stop_point_action" ||
   grep -nE 'CoreCommandContext|GetCoreCommandContext' "$stop_point_action" ||
   grep -nE 'CoreCommandContext|context\.|CoreCommandCoordinator' <<<"$production_stop_point_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$runtime_stop_point_block" ||
   ! grep -Fq "PartyBotEngine::GetPartyCoordinatorEncounterView(" <<<"$production_stop_point_block" ||
   ! grep -Fq "encounter.encounterId != identity.encounterId" <<<"$production_stop_point_block" ||
   ! grep -Fq "encounter.groupId != m_partyCoordinatorGroupId" <<<"$production_stop_point_block" ||
   ! grep -Fq "encounter.mapId != identity.encounterMapId" <<<"$production_stop_point_block" ||
   ! grep -Fq "encounter.instanceId != identity.encounterInstanceId" <<<"$production_stop_point_block" ||
   grep -Fq "m_partyCoordinator->GetEncounterId()" <<<"$production_stop_point_block" ||
   ! grep -Fq "GetLifetimeGeneration()" <<<"$production_stop_point_block" ||
   ! grep -Fq "GetMapBindingGeneration()" <<<"$production_stop_point_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$production_stop_point_block" ||
   ! grep -Fq "GetRuntimeRequestIdentity()" <<<"$production_stop_point_block" ||
   ! grep -Fq "TestStopPointMovementActionUsesResolverFreeCommand" "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp" ||
   [[ "$(grep -Fc '&engineActionAI, nullptr, &engineActionAI);' <<<"$stop_point_fixture_contexts")" -ne 4 ]] ||
   grep -Fq '&engineActionAI, nullptr, &engineActionAI, &engineActionAI);' <<<"$stop_point_fixture_contexts"; then
    echo "::error::StopPointMovement must send a detached actor/request/encounter identity; the owning-Map host must retain request lifetime/binding checks and exact native generator expiry."
    exit 1
fi
echo "[CoreBoundary] PASS: StopPointMovement uses detached request/encounter identity; the host retains live request, binding, Map lifetime and native expiry validation."

stop_chase_action="$ROOT/src/game/PlayerBots/Engine/StopChaseAction.h"
runtime_stop_chase_block="$(sed -n '/virtual CoreCommandResult InspectStopChase(/,/virtual CoreCommandResult InspectStopStaleChase(/p' "$command_runtime")"
production_stop_chase_block="$(sed -n '/PartyBotAI::InspectStopChase(/,/PartyBotAI::InspectStopStaleChase(/p' "$partybot_ai_source")"
simulator_stop_chase_block="$(sed -n '/CoreCommandResult InspectStopChase(/,/CoreCommandResult InspectStopStaleChase(/p' "$core_combat_simulator_source")"
stop_chase_fixture="$(sed -n '/bool RunEngineCoreStopChaseSmokeTest(Map& map)/,/bool RunEngineCoreMoveDistanceSmokeTest(Map& map)/p' "$core_combat_simulator_source")"
if ! grep -Fq "InspectStopChase(" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid) const" <<<"$runtime_stop_chase_block" ||
   ! grep -Fq "StartStopChase(" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid)" <<<"$runtime_stop_chase_block" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_source" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$simulator_stop_chase_block" ||
   grep -Fq "CoreCommandContext" <<<"$production_stop_chase_block" ||
   grep -Fq "context." <<<"$production_stop_chase_block" ||
   grep -Fq "CoreCommandContext" <<<"$simulator_stop_chase_block" ||
   grep -Fq "context." <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$production_stop_chase_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$production_stop_chase_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "InspectStopChase" "$partybot_ai_header" ||
   ! grep -Fq "StartStopChase" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectStopChase" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartStopChase" "$partybot_ai_source" ||
   ! grep -Fq "InspectStopChase(" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "StartStopChase(" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$production_stop_chase_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "GetThreatManager()" <<<"$production_stop_chase_block" ||
   ! grep -Fq "GetAttackers()" <<<"$production_stop_chase_block" ||
   ! grep -Fq "UNIT_STATE_MELEE_ATTACKING" <<<"$production_stop_chase_block" ||
   ! grep -Fq "CHASE_MOTION_TYPE" <<<"$simulator_stop_chase_block" ||
   [[ "$(grep -Fc '&actionRuntime, nullptr, &actionRuntime)' <<<"$stop_chase_fixture")" -ne 4 ]] ||
   ! grep -Fq '"[PartyBotSimulator] StopChaseAction: registered=%u selected=%u followStackedBefore=%u stopped=%u followDropped=%u statePreserved=%u staleRejected=%u pointRejected=%u pointRestored=%u victimRaceRejected=%u cleanup=%u."' <<<"$stop_chase_fixture" ||
   grep -Fq '&actionRuntime, nullptr, &actionRuntime, &actionRuntime)' <<<"$stop_chase_fixture" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|MotionMaster|MovementGenerator|ChaseMovementGenerator|FollowMovementGenerator|MovementExpired|GetMotionMaster|AttackStop|CombatStop|GetVictim|GetTargetGuid|GetThreatManager|#include "[^"]*(Player|Unit|Map|Spell|Creature)[.]h"' "$stop_chase_action"; then
    echo "::error::StopChaseAction must be a resolver-free GUID command; owning-Map hosts own Chase/Follow stack inspection, native expiry and full combat/threat/spell state-preservation checks."
    exit 1
fi
echo "[CoreBoundary] PASS: StopChaseAction is resolver-free; production and simulator hosts preserve Chase/Follow expiry semantics and reject unrelated/stale movement."

for stop_chase_source_required in \
    "registered=1" "selected=1" "followStackedBefore=1" "stopped=1" \
    "followDropped=1" "statePreserved=1" "staleRejected=1" \
    "pointRejected=1" "pointRestored=1" "victimRaceRejected=1" "cleanup=1"; do
    if ! grep -Fq "\"$stop_chase_source_required\"" "$simulator_runner"; then
        echo "::error::Trusted simulator runner is missing StopChase field assertion $stop_chase_source_required."
        exit 1
    fi
done


for stop_chase_required in \
    "[PartyBotSimulator] StopChaseAction:" "followStackedBefore=1" \
    "followDropped=1" "statePreserved=1" "staleRejected=1" \
    "pointRejected=1" "pointRestored=1" "victimRaceRejected=1" \
    "cleanup=1"; do
    if ! grep -Fq "$stop_chase_required" "$simulator_runner"; then
        echo "::error::Trusted simulator runner is missing StopChase fixture assertion $stop_chase_required."
        exit 1
    fi
done

stop_stale_chase_action="$ROOT/src/game/PlayerBots/Engine/StopStaleChaseAction.h"
stop_stale_chase_pure_test="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
production_stop_stale_chase_block="$(sed -n '/PartyBotAI::InspectStopStaleChase(/,/PartyBotAI::InspectStopFollowing(/p' "$partybot_ai_source")"
simulator_stop_stale_chase_block="$(sed -n '/CoreCommandResult InspectStopStaleChase(/,/CoreCommandResult InspectStopFollowing(/p' "$core_combat_simulator_source")"
stop_stale_chase_fixture="$(sed -n '/bool RunEngineCoreStopStaleChaseActionSmokeTest(Map& map)/,/bool RunEngineCoreStopChaseSmokeTest(Map& map)/p' "$core_combat_simulator_source")"
stop_stale_chase_pure_test_block="$(sed -n '/void TestStopStaleChaseActionUsesResolverFreeCommand()/,/void TestStopPointMovementActionUsesResolverFreeCommand()/p' "$stop_stale_chase_pure_test")"
if ! grep -Fq "InspectStopStaleChase" "$command_runtime" ||
   ! grep -Fq "StartStopStaleChase" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid, Guid) const" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid, Guid)" "$command_runtime" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity, Guid expectedVictimGuid" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "expectedStaleChaseGuid" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "expectedStaleChaseGuid" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "liveVictimGuid != expectedVictimGuid" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "liveVictimGuid != expectedVictimGuid" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "GetThreatManager()" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "GetAttackers()" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "UNIT_STATE_MELEE_ATTACKING" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "observedStopStaleChaseVictimGuid == bot.victimGuid" <<<"$stop_stale_chase_pure_test_block" ||
   ! grep -Fq "observedStopStaleChaseBotMapId == bot.mapId" <<<"$stop_stale_chase_pure_test_block" ||
   ! grep -Fq "observedStopStaleChaseBotInstanceId == bot.instanceId" <<<"$stop_stale_chase_pure_test_block" ||
   ! grep -Fq "observedStopStaleChaseOnline == bot.online" <<<"$stop_stale_chase_pure_test_block" ||
   ! grep -Fq "observedStopStaleChaseAlive == bot.alive" <<<"$stop_stale_chase_pure_test_block" ||
   [[ "$(grep -Fc '&actionRuntime);' <<<"$stop_stale_chase_fixture")" -ne 4 ]] ||
   grep -Fq '&actionRuntime, &actionRuntime);' <<<"$stop_stale_chase_fixture" ||
   grep -nE 'CoreCommandContext|GetCoreCommandContext|CoreActionResolver|CoreActionResolution|MotionMaster|MovementGenerator|ChaseMovementGenerator|FollowMovementGenerator|MovementExpired|GetMotionMaster|AttackStop|CombatStop|GetVictim|GetTargetGuid|GetThreatManager|#include "[^"]*(Player|Unit|Map|Spell|Creature)[.]h"' "$stop_stale_chase_action"; then
    echo "::error::StopStaleChaseAction must carry detached actor identity plus expected victim/stale-Chase GUIDs; production and simulator hosts must revalidate both live targets, identity, and movement/combat postconditions."
    exit 1
fi
echo "[CoreBoundary] PASS: StopStaleChaseAction uses detached actor identity plus two snapshot GUIDs; owning-Map hosts preserve the live victim while expiring only the stale Chase."

chase_target_action="$ROOT/src/game/PlayerBots/Engine/ChaseTargetAction.h"
engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
production_chase_target_block="$(sed -n '/PartyBotAI::InspectChaseTarget(/,/PartyBotAI::InspectStopChase(/p' "$partybot_ai_source")"
simulator_chase_target_block="$(sed -n '/CoreCommandResult InspectChaseTarget(/,/CoreCommandResult InspectStopChase(/p' "$core_combat_simulator_source")"
chase_target_fixture="$(sed -n '/bool RunEngineCoreChaseTargetSmokeTest(Map& map)/,/bool RunEngineCoreStopStaleChaseActionSmokeTest(Map& map)/p' "$core_combat_simulator_source")"
chase_target_pure_test="$(sed -n '/void TestChaseTargetActionUsesResolverFreeCommand()/,/void TestStopChaseActionUsesResolverFreeCommand()/p' "$engine_tests")"
if ! grep -Fq "InspectChaseTarget" "$command_runtime" ||
   ! grep -Fq "StartChaseTarget" "$command_runtime" ||
   ! grep -Fq "InspectChaseTarget" "$partybot_ai_header" ||
   ! grep -Fq "StartChaseTarget" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectChaseTarget" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartChaseTarget" "$partybot_ai_source" ||
   ! grep -Fq "InspectChaseTarget(" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "StartChaseTarget(" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "MoveChase(target, chaseDistance, chaseAngle)" <<<"$production_chase_target_block" ||
   ! grep -Fq "MoveChase(target, chaseDistance, chaseAngle)" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "CHASE_MOTION_TYPE" <<<"$production_chase_target_block" ||
   ! grep -Fq "CHASE_MOTION_TYPE" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "CanReachWithMeleeAutoAttack(target)" <<<"$production_chase_target_block" ||
   ! grep -Fq "CanReachWithMeleeAutoAttack(target)" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "chase_target_follow_target_stale" <<<"$production_chase_target_block" ||
   ! grep -Fq "chase_target_follow_target_stale" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "UNIT_STATE_CAN_NOT_MOVE" <<<"$production_chase_target_block" ||
   ! grep -Fq "UNIT_STATE_CAN_NOT_MOVE" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "GetCurrentSpell" <<<"$production_chase_target_block" ||
   ! grep -Fq "GetCurrentSpell" <<<"$simulator_chase_target_block" ||
   [[ "$(grep -Fc '&actionRuntime);' <<<"$chase_target_fixture")" -lt 7 ]] ||
   grep -Fq '&actionRuntime, &actionRuntime);' <<<"$chase_target_fixture" ||
   ! grep -Fq "TestChaseTargetActionUsesResolverFreeCommand();" "$engine_tests" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|ResolveUnitContext|MotionMaster|MovementGenerator|ChaseMovementGenerator|FollowMovementGenerator|MoveChase|GetMotionMaster|CanAttack|GetVictim|GetMap|GetCurrentSpell|HasUnitState|#include "[^"]*(Player|Unit|Map|Spell|Creature)[.]h"' "$chase_target_action"; then
    echo "::error::ChaseTargetAction must be a resolver-free GUID/scalar command; production and simulator owning-Map hosts must preserve Chase/Follow, melee reach, movement and cast safety."
    exit 1
fi
echo "[CoreBoundary] PASS: ChaseTargetAction is resolver-free; owning-Map hosts own live preflight and native MoveChase, with regressions for Follow, reachability, movement and cast safety."

echo "[CoreBoundary] PASS: passive observer contract tests"


move_distance_action="$ROOT/src/game/PlayerBots/Engine/MoveDistanceAction.h"
move_distance_production_block="$(sed -n '/PartyBotAI::InspectMoveDistance(/,/PartyBotAI::InspectChaseTarget(/p' "$partybot_ai_source")"
move_distance_simulator_block="$(sed -n '/CoreCommandResult InspectMoveDistance(/,/CoreCommandResult InspectChaseTarget(/p' "$core_combat_simulator_source")"
move_distance_fixture="$(sed -n '/bool RunEngineCoreMoveDistanceSmokeTest(Map& map)/,/bool RunEngineCoreDpsAssistSmokeTest(Map& map)/p' "$core_combat_simulator_source")"
move_distance_pure_test="$(sed -n '/void TestMoveDistanceActionUsesResolverFreeCommand()/,/void TestChaseTargetActionUsesResolverFreeCommand()/p' "$engine_tests")"
if ! grep -Fq "InspectMoveDistance" "$command_runtime" ||
   ! grep -Fq "StartMoveDistance" "$command_runtime" ||
   ! grep -Fq "InspectMoveDistance" "$partybot_ai_header" ||
   ! grep -Fq "StartMoveDistance" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectMoveDistance" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartMoveDistance" "$partybot_ai_source" ||
   ! grep -Fq "InspectMoveDistance(" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "StartMoveDistance(" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "MoveDistance(target, distance)" <<<"$move_distance_production_block" ||
   ! grep -Fq "MoveDistance(target, distance)" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "DISTANCING_MOTION_TYPE" <<<"$move_distance_production_block" ||
   ! grep -Fq "DISTANCING_MOTION_TYPE" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "preservedMovementRemains" <<<"$move_distance_production_block" ||
   ! grep -Fq "preservedMovementRemains" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "move_distance_follow_target_stale" <<<"$move_distance_production_block" ||
   ! grep -Fq "move_distance_follow_target_stale" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "move_distance_chase_does_not_match_current_victim" <<<"$move_distance_production_block" ||
   ! grep -Fq "move_distance_chase_does_not_match_current_victim" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "GetCurrentSpell" <<<"$move_distance_production_block" ||
   ! grep -Fq "GetCurrentSpell" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "move_distance_actor_position_invalid" <<<"$move_distance_production_block" ||
   ! grep -Fq "move_distance_actor_position_invalid" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "MaNGOS::IsValidMapCoord" <<<"$move_distance_production_block" ||
   ! grep -Fq "MaNGOS::IsValidMapCoord" <<<"$move_distance_simulator_block" ||
   [[ "$(grep -Fc '&actionRuntime);' <<<"$move_distance_fixture")" -ne 4 ]] ||
   grep -Fq '&actionRuntime, &actionRuntime);' <<<"$move_distance_fixture" ||
   ! grep -Fq "TestMoveDistanceActionUsesResolverFreeCommand();" "$engine_tests" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|ResolveUnitContext|MotionMaster|MovementGenerator|ChaseMovementGenerator|FollowMovementGenerator|(^|[^[:alnum:]_])MoveDistance[[:space:]]*\(|GetMotionMaster|CanAttack|GetVictim|GetMap|GetCurrentSpell|HasUnitState|IsValidMapCoord|#include "[^"]*(Player|Unit|Map|Spell|Creature)[.]h"' "$move_distance_action"; then
    echo "::error::MoveDistanceAction must be a resolver-free GUID/distance command; owning-Map hosts must preserve native Distancing stacking, exact underlying-generator restore and movement safety."
    exit 1
fi
echo "[CoreBoundary] PASS: MoveDistanceAction is resolver-free; owning-Map hosts own geometry and native MoveDistance, preserving the exact underlying Chase/Follow generator."


move_point_action="$ROOT/src/game/PlayerBots/Engine/MovePointAction.h"
move_point_dto="$(sed -n '/^struct CoreCommandMovePointIdentity/,/^};/p' "$decision_context")"
move_point_getter="$(sed -n '/CoreCommandMovePointIdentity GetCoreCommandMovePointIdentity(/,/^    }/p' "$decision_context")"
move_point_runtime_block="$(sed -n '/virtual bool BindPointMovementRequest(/,/virtual CoreCommandResult InspectStopPointMovement(/p' "$command_runtime")"
move_point_host_decl_block="$(sed -n '/bool BindPointMovementRequest(/,/CoreCommandResult InspectStopPointMovement(/p' "$partybot_ai_header")"
move_point_bind_block="$(sed -n '/bool PartyBotAI::BindPointMovementRequest(/,/void PartyBotAI::ClearPendingPointMovementRequest(/p' "$partybot_ai_source")"
move_point_production_block="$(sed -n '/PartyBotAI::InspectMovePoint(/,/PartyBotEngine::CoreCommandResult PartyBotAI::InspectMoveDistance(/p' "$partybot_ai_source")"
move_point_start_block="$(sed -n '/PartyBotAI::StartMovePoint(/,/PartyBotEngine::CoreCommandResult PartyBotAI::InspectMoveDistance(/p' "$partybot_ai_source")"
move_point_terminal_block="$(sed -n '/void PartyBotAI::OnPointMovementFinished(/,/void PartyBotAI::OnEngineActionEvent(/p' "$partybot_ai_source")"
move_point_sim_fixture="$(sed -n '/bool const movementTerminalListenerRegistered =/,/\/\/ F43: cancellation is bound to the exact Engine-owned point movement/p' "$core_combat_simulator_source")"
move_point_pure_test="$(sed -n '/void TestMovePointActionUsesResolverFreeCommand()/,/void TestMoveDistanceActionUsesResolverFreeCommand()/p' "$engine_tests")"
move_point_sim_bind_block="$(sed -n '/bool StartSimulatorTrackedPointMovement(/,/class SimulatorStopPointMovementTrigger/p' "$core_combat_simulator_source")"
move_point_sim_stop_trigger_block="$(sed -n '/class SimulatorStopPointMovementTrigger/,/class SimulatorSelectHostileTargetTrigger/p' "$core_combat_simulator_source")"
move_point_sim_player_block="$(sed -n '/class SimulatorCorePlayerPointMoveAction/,/class SimulatorCorePlayerHealAction/p' "$core_combat_simulator_source")"
cancel_point_runtime_block="$(sed -n '/virtual void CancelPointMovementRequest(/,/virtual bool OwnsPointMovementRequest(/p' "$command_runtime")"
cancel_point_host_decl_block="$(sed -n '/void CancelPointMovementRequest(/,/bool OwnsPointMovementRequest(/p' "$partybot_ai_header")"
cancel_point_host_impl_block="$(sed -n '/void PartyBotAI::CancelPointMovementRequest(/,/bool PartyBotAI::OwnsPointMovementRequest(/p' "$partybot_ai_source")"
if ! grep -Fq "virtual void CancelPointMovementRequest(std::uint64_t)" <<<"$cancel_point_runtime_block" ||
   grep -Fq "CoreCommandContext" <<<"$cancel_point_runtime_block" ||
   ! grep -Fq "void CancelPointMovementRequest(std::uint64_t requestIdentity) final;" <<<"$cancel_point_host_decl_block" ||
   grep -Fq "CoreCommandContext" <<<"$cancel_point_host_decl_block" ||
   ! grep -Fq "m_pendingPointMovementRequests.erase(requestIdentity)" <<<"$cancel_point_host_impl_block" ||
   grep -Fq "CoreCommandContext" <<<"$cancel_point_host_impl_block" ||
   [[ "$(grep -oF 'CancelPointMovementRequest(requestIdentity)' <<<"$move_point_start_block" | wc -l | tr -d ' ')" != "2" ]] ||
   grep -Fq "CancelPointMovementRequest(context" "$core_combat_simulator_source" ||
   [[ "$(grep -oF 'CancelPointMovementRequest(requestIdentity)' "$core_combat_simulator_source" | wc -l | tr -d ' ')" != "2" ]] ||
   ! grep -Fq "InspectMovePoint" "$command_runtime" ||
   ! grep -Fq "StartMovePoint" "$command_runtime" ||
   ! grep -Fq "CoreCommandMovePointIdentity const&" <<<"$move_point_runtime_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$move_point_runtime_block" ||
   ! grep -Fq "InspectMovePoint" "$partybot_ai_header" ||
   ! grep -Fq "StartMovePoint" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectMovePoint" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartMovePoint" "$partybot_ai_source" ||
   ! grep -Fq "CoreCommandMovePointIdentity const&" <<<"$move_point_host_decl_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$move_point_host_decl_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$move_point_bind_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$move_point_production_block" ||
   grep -nE 'CoreCommandContext|GetCoreCommandContext' "$move_point_action" ||
   ! grep -Fq "GenerateMovementRequestIdentity" <<<"$move_point_start_block" ||
   ! grep -Fq "BindPointMovementRequest" <<<"$move_point_start_block" ||
   ! grep -Fq "MovePointWithObservation" <<<"$move_point_start_block" ||
   ! grep -Fq "GetRuntimeRequestIdentity" <<<"$move_point_start_block" ||
   ! grep -Fq "GetPointId" <<<"$move_point_start_block" ||
   ! grep -Fq "CancelPointMovementRequest" <<<"$move_point_start_block" ||
   ! grep -Fq "struct CoreCommandMovePointIdentity" <<<"$move_point_dto" ||
   ! grep -Fq "CoreCommandActorIdentity actor;" <<<"$move_point_dto" ||
   ! grep -Fq "ActionId actionId = 0;" <<<"$move_point_dto" ||
   ! grep -Fq "std::uint32_t pointId = 0;" <<<"$move_point_dto" ||
   ! grep -Fq "std::uint64_t encounterId = 0;" <<<"$move_point_dto" ||
   ! grep -Fq "float destinationX = 0.0f;" <<<"$move_point_dto" ||
   ! grep -Fq "identity.actor = GetCoreCommandActorIdentity();" <<<"$move_point_getter" ||
   ! grep -Fq "identity.encounterId = encounter.encounterId;" <<<"$move_point_getter" ||
   ! grep -Fq "identity.encounterActive = encounter.active;" <<<"$move_point_getter" ||
   ! grep -Fq "GetCoreCommandMovePointIdentity(" "$move_point_action" ||
   ! grep -Fq "m_activeEngineActionId != identity.actionId" <<<"$move_point_production_block" ||
   ! grep -Fq "m_activeEngineActionEncounterId != identity.encounterId" <<<"$move_point_production_block" ||
   ! grep -Fq "m_activeEngineActionTargetGuid != 0" <<<"$move_point_production_block" ||
   ! grep -Fq "MaNGOS::IsValidMapCoord(identity.destinationX, identity.destinationY, identity.destinationZ)" <<<"$move_point_production_block" ||
   ! grep -Fq "PartyBotEngine::GetPartyCoordinatorEncounterView(" <<<"$move_point_production_block" ||
   ! grep -Fq "encounter.encounterId != identity.encounterId" <<<"$move_point_production_block" ||
   ! grep -Fq "encounter.groupId != m_partyCoordinatorGroupId" <<<"$move_point_production_block" ||
   grep -Fq "m_partyCoordinator->HasActiveEncounter()" <<<"$move_point_production_block" ||
   grep -Fq "m_partyCoordinator->GetEncounterId()" <<<"$move_point_production_block" ||
   ! grep -Fq "encounter.groupId != m_partyCoordinatorGroupId" <<<"$move_point_production_block" ||
   grep -Fq "m_partyCoordinator->HasActiveEncounter()" <<<"$move_point_production_block" ||
   grep -Fq "m_partyCoordinator->GetEncounterId()" <<<"$move_point_production_block" ||
   ! grep -Fq "encounter.mapId != identity.encounterMapId" <<<"$move_point_production_block" ||
   ! grep -Fq "encounter.instanceId != identity.encounterInstanceId" <<<"$move_point_production_block" ||
   ! grep -Fq "PartyBotEngine::GetPartyCoordinatorEncounterView(" <<<"$move_point_bind_block" ||
   ! grep -Fq "encounter.encounterId != identity.encounterId" <<<"$move_point_bind_block" ||
   ! grep -Fq "encounter.groupId != m_partyCoordinatorGroupId" <<<"$move_point_bind_block" ||
   grep -Fq "m_partyCoordinator->HasActiveEncounter()" <<<"$move_point_bind_block" ||
   grep -Fq "m_partyCoordinator->GetEncounterId()" <<<"$move_point_bind_block" ||
   ! grep -Fq "encounter.encounterId != identity.encounterId" <<<"$move_point_bind_block" ||
   ! grep -Fq "encounter.groupId != m_partyCoordinatorGroupId" <<<"$move_point_bind_block" ||
   grep -Fq "m_partyCoordinator->HasActiveEncounter()" <<<"$move_point_bind_block" ||
   grep -Fq "m_partyCoordinator->GetEncounterId()" <<<"$move_point_bind_block" ||
   ! grep -Fq "encounter.mapId != identity.encounterMapId" <<<"$move_point_bind_block" ||
   ! grep -Fq "encounter.instanceId != identity.encounterInstanceId" <<<"$move_point_bind_block" ||
   ! grep -Fq "(m_activeEngineActionTargetGuid &&" <<<"$move_point_bind_block" ||
   ! grep -Fq "m_activeEngineActionTargetGuid != actorIdentity.guid" <<<"$move_point_bind_block" ||
   ! grep -Fq "map->GetLifetimeGeneration()" <<<"$move_point_bind_block" ||
   ! grep -Fq "GetMapBindingGeneration()" <<<"$move_point_bind_block" ||
   ! grep -Fq "ownerBindingGeneration" <<<"$move_point_terminal_block" ||
   ! grep -Fq "mapLifetimeGeneration" <<<"$move_point_terminal_block" ||
   ! grep -Fq "NotifyPointMovementTerminal(event)" <<<"$move_point_terminal_block" ||
   ! grep -Fq "outOfBoundsReport" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "move_point_live_actor_or_destination_invalid" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "outOfBoundsNoSideEffect" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "AddPointMovementTerminalListener" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "movePointReached" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "movePointActionId" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "TestMovePointActionUsesResolverFreeCommand();" "$engine_tests" ||
   ! grep -Fq "observedMovePointIdentity.actor.guid == bot.guid" <<<"$move_point_pure_test" ||
   ! grep -Fq "observedMovePointIdentity.actor.mapId == snapshot.mapId" <<<"$move_point_pure_test" ||
   ! grep -Fq "observedMovePointIdentity.encounterId == 0u" <<<"$move_point_pure_test" ||
   ! grep -Fq "!runtime.observedMovePointIdentity.encounterActive" <<<"$move_point_pure_test" ||
   ! grep -Fq "GetCoreCommandMovePointIdentity(" <<<"$move_point_sim_bind_block" ||
   ! grep -Fq "BindPointMovementRequest(" <<<"$move_point_sim_bind_block" ||
   ! grep -Fq "movePointIdentity, requestIdentity" <<<"$move_point_sim_bind_block" ||
   ! grep -Fq "GetCoreCommandPointMovementIdentity()" <<<"$move_point_sim_stop_trigger_block" ||
   ! grep -Fq "OwnsPointMovementRequest(" <<<"$move_point_sim_stop_trigger_block" ||
   ! grep -Fq "GetCoreCommandMovePointIdentity(" <<<"$move_point_sim_player_block" ||
   ! grep -Fq "BindPointMovementRequest(" <<<"$move_point_sim_player_block" ||
   ! grep -Fq "movePointIdentity, requestIdentity" <<<"$move_point_sim_player_block" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|ResolveUnitContext|MotionMaster|MovementGenerator|PointMovementGenerator|MovePointWithObservation|(^|[^[:alnum:]_])MovePoint[[:space:]]*\(|GetMotionMaster|BindPointMovementRequest|Player\.h|Unit\.h|Map\.h|Spell\.h' "$move_point_action"; then
    echo "::error::MovePointAction must send a detached Actor/Action/Point/Encounter/geometry DTO; the owning-Map host must retain live Coordinator/Map checks, bind the opaque Core request token and preserve Map lifetime/Player binding correlation through its delayed typed terminal."
    exit 1
fi
echo "[CoreBoundary] PASS: point-movement cancellation is keyed only by opaque request identity; Action/Encounter, Map lifetime and Player binding checks remain on bind/ownership/terminal paths."
move_point_runtime_context_count="$(grep -Fc 'CoreCommandContext const&' "$command_runtime" || true)"
move_point_host_context_count="$(grep -Fc 'CoreCommandContext const&' "$partybot_ai_header" || true)"
if (( move_point_runtime_context_count > 17 || move_point_host_context_count > 18 )); then
    echo "::error::MovePoint decoupling ratchet regressed; CoreCommandRuntime and PartyBotAI context counts exceeded their post-slice ceilings."
    exit 1
fi
echo "[CoreBoundary] PASS: MovePoint transports detached Actor/Action/Point/Encounter/geometry identity; Engine owns snapshot intent, the owning-Map host owns live Coordinator/Map validation, request binding and delayed Map/Player-generation-fenced terminal correlation."


# Group lifetime identities use a generic atomic monotonic counter. Exhaustion
# reserves zero permanently; roster publication must reject that invalid token.
group_lifetime_header="$ROOT/src/game/Group/GroupLifetimeGeneration.h"
group_lifetime_source="$ROOT/src/game/Group/Group.cpp"
group_lifetime_api="$ROOT/src/game/Group/Group.h"
group_lifetime_test="$ROOT/src/game/Group/tests/GroupLifetimeGenerationTests.cpp"
group_lifetime_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
group_lifetime_observer="$partybot_map_observer_source"
group_lifetime_zero_guard_count="$(( $(grep -Fc '!group->GetLifetimeGeneration()' "$group_lifetime_observer" || true) + $(grep -Fc '!group->GetLifetimeGeneration()' "$map_observation_capture_source" || true) + $(grep -Fc '!group->GetLifetimeGeneration()' "$world_roster_capture_source" || true) ))"
if ! grep -Fq "class GroupLifetimeGenerationCounter" "$group_lifetime_header" ||
   ! grep -Fq "std::atomic<Value> m_lastIssued" "$group_lifetime_header" ||
   ! grep -Fq "compare_exchange_weak" "$group_lifetime_header" ||
   ! grep -Fq "std::numeric_limits<Value>::max()" "$group_lifetime_header" ||
   ! grep -Fq "return 0;" "$group_lifetime_header" ||
   ! grep -Fq "GroupLifetimeGenerationCounter s_groupLifetimeGenerationCounter" "$group_lifetime_source" ||
   ! grep -Fq "m_lifetimeGeneration(s_groupLifetimeGenerationCounter.Next())" "$group_lifetime_source" ||
   grep -Fq "NextGroupLifetimeGeneration" "$group_lifetime_source" ||
   ! grep -Fq "GetLifetimeGeneration() const" "$group_lifetime_api" ||
   ! grep -Fq "treat zero as invalid" "$group_lifetime_api" ||
   (( group_lifetime_zero_guard_count < 2 )) ||
   ! grep -Fq "TestGroupLifetimeGenerationStartsAtOneAndIsMonotonic" "$group_lifetime_test" ||
   ! grep -Fq "TestGroupLifetimeGenerationExhaustionDoesNotWrapOrReuse" "$group_lifetime_test" ||
   ! grep -Fq "TestGroupLifetimeGenerationConcurrentAllocationsAreUnique" "$group_lifetime_test" ||
   ! grep -Fq 'src/game/Group/tests/GroupLifetimeGenerationTests.cpp' "$group_lifetime_runner" ||
   ! grep -Fq -- '-std=c++14' "$group_lifetime_runner" ||
   ! grep -Fq -- '-pthread' "$group_lifetime_runner"; then
    echo "::error::Group lifetime generation must be monotonic, concurrency-safe, fail closed at uint64 exhaustion, and tested in the CI pure-test runner; Group roster publication must reject zero."
    exit 1
fi
echo "[CoreBoundary] PASS: Group lifetime generation is atomic, monotonic, non-wrapping, zero-invalid on exhaustion, and covered by sequential/concurrent regression tests."


# Reloaded PlayerBot host config treats a nonpositive RandomBot.Refresh as a
# disabled periodic schedule; the pure helper prevents unsigned divide-by-zero.
random_bot_refresh_header="$ROOT/src/game/PlayerBots/RandomBotRefreshSchedule.h"
random_bot_refresh_test="$ROOT/src/game/PlayerBots/tests/RandomBotRefreshScheduleTests.cpp"
random_bot_refresh_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
random_bot_refresh_config="$ROOT/src/mangosd/mangosd.conf.dist.in"
random_bot_manager_source="$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp"
random_bot_manager_load_block="$(sed -n '/void PlayerBotMgr::LoadConfig()/,/void PlayerBotMgr::LoadHostConfig()/p' "$random_bot_manager_source")"
random_bot_manager_load_path="$(sed -n '/void PlayerBotMgr::Load()/,/void PlayerBotMgr::FlushEncounterTracesForShutdown()/p' "$random_bot_manager_source")"
random_bot_manager_update_block="$(sed -n '/void PlayerBotMgr::Update(uint32 diff)/,/^\/\*/p' "$random_bot_manager_source")"
if ! grep -Fq "NormalizeRandomBotRefreshInterval" "$random_bot_refresh_header" ||
   ! grep -Fq "configuredMs > 0" "$random_bot_refresh_header" ||
   ! grep -Fq "CountDueRandomBotRefreshes" "$random_bot_refresh_header" ||
   ! grep -Fq "refreshIntervalMs" "$random_bot_refresh_header" ||
   ! grep -Fq "return 0u;" "$random_bot_refresh_header" ||
   ! grep -Fq "NormalizeRandomBotRefreshInterval(randomBotRefreshMs)" <<<"$random_bot_manager_load_block" ||
   ! grep -Fq "m_lastBotsRefresh = m_elapsedTime" <<<"$random_bot_manager_load_block" ||
   ! grep -Fq "LoadHostConfig();" <<<"$random_bot_manager_load_path" ||
   ! grep -Fq "CountDueRandomBotRefreshes(" <<<"$random_bot_manager_update_block" ||
   grep -Fq "/ m_confRandomBotsRefresh" <<<"$random_bot_manager_update_block" ||
   ! grep -Fq "0 or a negative value to disable periodic random-Bot balancing" "$random_bot_refresh_config" ||
   ! grep -Fq "TestNonpositiveRefreshIntervalsDisablePeriodicBalancing" "$random_bot_refresh_test" ||
   ! grep -Fq "TestPositiveRefreshIntervalsRemainMilliseconds" "$random_bot_refresh_test" ||
   ! grep -Fq "TestRefreshSchedulePreservesUnsignedElapsedWrap" "$random_bot_refresh_test" ||
   ! grep -Fq "RandomBotRefreshScheduleTests.cpp" "$random_bot_refresh_runner"; then
    echo "::error::PlayerBotMgr reload must refresh host config; nonpositive RandomBot.Refresh must disable periodic balancing without division by zero and must be covered by pure tests."
    exit 1
fi
echo "[CoreBoundary] PASS: PlayerBotMgr::Load reloads host config; nonpositive RandomBot.Refresh is disabled safely and covered by pure schedule tests."
creature_source="$ROOT/src/game/Objects/Creature.cpp"
player_header="$ROOT/src/game/Objects/Player.h"
session_header="$ROOT/src/game/Server/WorldSession.h"
session_source="$ROOT/src/game/Server/WorldSession.cpp"
player_ai_header="$ROOT/src/game/AI/PlayerAI.h"
bot_ai_header="$ROOT/src/game/PlayerBots/PlayerBotAI.h"
session_context_header="$ROOT/src/game/Server/SessionOwnedAIContext.h"
bot_mgr_header="$ROOT/src/game/PlayerBots/PlayerBotMgr.h"
character_handler_source="$ROOT/src/game/Handlers/CharacterHandler.cpp"
battleground_source="$ROOT/src/game/Battlegrounds/BattleGround.cpp"
battleground_reward_block="$(sed -n '/^void BattleGround::RewardMark(/,/^}/p' "$battleground_source")"
if grep -nE 'PlayerBotMgr|PlayerBotAI|PlayerBotEntry|sPlayerBotMgr|GetBot\(' "$player_source" "$player_header"; then
    echo "::error::Generic Player code must not inspect PlayerBotEntry or depend on Bot manager/AI types."
    exit 1
fi
if grep -nE '\bIsBot(Session)?[[:space:]]*\(' "$player_source" "$player_header" "$session_header" "$session_source" "$session_context_header" ||
   ! grep -Fq "GetSession()->ShouldMarkItemUseSpellClientStarted(" "$player_source" ||
   ! grep -Fq "GetSession()->CanLoadCharacterForSession(" "$player_source" ||
   ! grep -Fq "GetSession()->CanChangeCharacterRace(" "$player_source" ||
   ! grep -Fq "GetSession()->GetSessionOwnedAI()" "$player_source" ||
   ! grep -Fq "PlayerAI* GetSessionOwnedAI() const;" "$session_header" ||
   ! grep -Fq "bool HasSessionOwnedContext() const" "$session_header" ||
   ! grep -Fq "std::shared_ptr<SessionOwnedAIContext> m_sessionOwnedContext;" "$session_header" ||
   ! grep -Fq "PlayerAI* WorldSession::GetSessionOwnedAI() const" "$session_source" ||
   ! grep -Fq "virtual void BeforeAddToMap(Player* /*player*/) {}" "$player_ai_header" ||
   ! grep -Fq "virtual void OnPlayerLogin() {}" "$player_ai_header"; then
    echo "::error::Player lifecycle must use the generic Session-owned PlayerAI interface."
    exit 1
fi

# Socketless packet delivery is a generic PlayerAI callback, not a concrete Bot cast.
if grep -nE 'PlayerBotAI|GetBot\(\)->ai' "$session_source" ||
   ! grep -Fq '#include "PlayerAI.h"' "$session_source" ||
   ! grep -Fq 'class WorldPacket;' "$player_ai_header" ||
   ! grep -Fq 'virtual void OnPacketReceived(WorldPacket const* /*packet*/) {}' "$player_ai_header" ||
   ! grep -Fq 'void OnPacketReceived(WorldPacket const* /*packet*/) override {}' "$bot_ai_header"; then
    echo "::error::WorldSession packet forwarding must use the generic PlayerAI callback; Bot AI may only override it."
    exit 1
fi

# Character login must use the generic Session save capability, not Bot manager policy.
if grep -nE "PlayerBotMgr|sPlayerBotMgr|IsSavingAllowed|GetBot\\(|SetBot\\(" "$character_handler_source" ||
   ! grep -Fq "if (!CanSavePlayerData())" "$character_handler_source" ||
   ! grep -Fq "bool CanSavePlayerData() const;" "$session_header"; then
    echo "::error::Character login save policy must use WorldSession::CanSavePlayerData and must not depend on PlayerBotMgr."
    exit 1
fi
echo "[CoreBoundary] PASS: Character login uses the generic WorldSession save-capability contract."

# WorldSession delegates session-host policy through an optional value-only provider.
world_session_policy_header="$ROOT/src/game/Server/WorldSessionPolicy.h"
session_policy_world_header="$ROOT/src/game/World.h"
session_policy_world_source="$ROOT/src/game/World.cpp"
session_policy_bot_mgr_source="$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp"
session_account_auth_block="$(sed -n '/^bool PlayerBotMgr::CanLoadCharacterForSession(/,/^}/p' "$session_policy_bot_mgr_source")"
if grep -nE "PlayerBotMgr|sPlayerBotMgr|ForceAccountConnection|IsSavingAllowed|IsChatBot" "$session_source" ||
   grep -nF 'PlayerBotMgr.h' "$session_source" ||
   ! grep -Fq '#include "WorldSessionPolicy.h"' "$session_source" ||
   ! grep -Fq "WorldSessionPolicy const* m_sessionPolicy;" "$session_header" ||
   ! grep -Fq "void SetSessionPolicy(WorldSessionPolicy const* policy);" "$session_header" ||
   ! grep -Fq "virtual bool CanSavePlayerData(bool hasSessionOwnedContext) const = 0;" "$world_session_policy_header" ||
   ! grep -Fq "virtual bool ShouldMarkItemUseSpellClientStarted(" "$world_session_policy_header" ||
   ! grep -Fq "virtual bool CanLoadCharacterForSession(" "$world_session_policy_header" ||
   ! grep -Fq "virtual bool CanChangeCharacterRace(" "$world_session_policy_header" ||
   ! grep -Fq "bool ShouldMarkItemUseSpellClientStarted(uint32 playerGuid) const;" "$session_header" ||
   ! grep -Fq "bool CanLoadCharacterForSession(uint32 playerGuid, uint32 databaseAccountId) const;" "$session_header" ||
   ! grep -Fq "bool CanChangeCharacterRace(uint32 playerGuid) const;" "$session_header" ||
   ! grep -Fq "bool WorldSession::ShouldMarkItemUseSpellClientStarted(uint32 playerGuid) const" "$session_source" ||
   ! grep -Fq "bool WorldSession::CanLoadCharacterForSession(" "$session_source" ||
   ! grep -Fq "bool WorldSession::CanChangeCharacterRace(uint32 playerGuid) const" "$session_source" ||
   ! grep -Fq "virtual bool CanReceiveBattlegroundReward(" "$world_session_policy_header" ||
   ! grep -Fq "bool CanReceiveBattlegroundReward(uint32 playerGuid) const;" "$session_header" ||
   ! grep -Fq "bool WorldSession::CanReceiveBattlegroundReward(uint32 playerGuid) const" "$session_source" ||
   ! grep -Fq "bool PlayerBotMgr::CanReceiveBattlegroundReward(" "$session_policy_bot_mgr_source" ||
   ! grep -Fq "return iter == m_bots.end() || !iter->second;" "$session_policy_bot_mgr_source" ||
   ! grep -Fq "CanReceiveBattlegroundReward(pPlayer->GetGUIDLow())" <<<"$battleground_reward_block" ||
   grep -nE '\bIsBot(Session)?[[:space:]]*\(' <<<"$battleground_reward_block" ||
   ! grep -Fq "botBattlegroundRewardDenied" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "ordinaryBattlegroundRewardAllowed" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "genericContextBattlegroundRewardAllowed" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "bool PlayerBotMgr::CanLoadCharacterForSession(" "$session_policy_bot_mgr_source" ||
   ! grep -Fq "auto const iter = m_bots.find(playerGuid);" <<<"$session_account_auth_block" ||
   ! grep -Fq "iter->second->playerGUID == playerGuid" <<<"$session_account_auth_block" ||
   ! grep -Fq "iter->second->accountId == sessionAccountId" <<<"$session_account_auth_block" ||
   ! grep -Fq "iter->second->state != PB_STATE_OFFLINE" <<<"$session_account_auth_block" ||
   ! grep -Fq "IsPermanentBot(pPlayer->GetGUIDLow())" "$session_policy_bot_mgr_source" ||
   ! grep -Fq "return databaseAccountId == sessionAccountId;" "$world_session_policy_header" ||
   ! grep -Fq "ShouldMarkItemUseSpellClientStarted(" "$session_source" ||
   ! grep -Fq "CanLoadCharacterForSession(" "$session_source" ||
   ! grep -Fq "CanChangeCharacterRace(" "$session_source" ||
   ! grep -Fq "return !hasSessionOwnedContext;" "$world_session_policy_header" ||
   ! grep -Fq "bool WorldSession::CanSavePlayerData() const" "$session_source" ||
   ! grep -Fq "m_sessionPolicy->CanSavePlayerData(HasSessionOwnedContext())" "$session_source" ||
   ! grep -Fq "bool PlayerBotMgr::CanSavePlayerData(bool hasSessionOwnedContext) const" "$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp" ||
   ! grep -Fq "virtual bool ShouldKeepSessionAlive(uint32 accountId, bool hasSessionOwnedContext," "$world_session_policy_header" ||
   ! grep -Fq "virtual bool CanProcessPacketsWithoutSocket(uint32 playerGuid) const = 0;" "$world_session_policy_header" ||
   ! grep -Fq "class PlayerBotMgr : public WorldSessionPolicy" "$bot_mgr_header" ||
   ! grep -Fq '#include "WorldSessionPolicy.h"' "$bot_mgr_header" ||
   ! grep -Fq 'WorldSessionPolicy const* m_sessionPolicyProvider = nullptr;' "$session_policy_world_header" ||
   ! grep -Fq 'void SetSessionPolicyProvider(WorldSessionPolicy const* policy)' "$session_policy_world_header" ||
   ! grep -Fq 'sWorld.SetSessionPolicyProvider(&playerBotMgr);' "$master_source" ||
   ! grep -Fq 's->SetSessionPolicy(m_sessionPolicyProvider);' "$session_policy_world_source" ||
   grep -Fq 'session->SetSessionPolicy(this);' "$session_policy_bot_mgr_source"; then
    echo "::error::WorldSession host policy must be generic, optional and scalar-only; the composition root injects one provider and World attaches it to every session."
    exit 1
fi
echo "[CoreBoundary] PASS: WorldSession delegates save/keep-alive/socketless-packet policy through the optional scalar WorldSessionPolicy seam."

# The generic WorldSession owns only a neutral context, not PlayerBotEntry state.
if grep -nE 'PlayerBotEntry|GetBot\(|SetBot\(|PB_STATE_|requestRemoval|m_bot' "$session_header" "$session_source" ||
   ! grep -Fq 'class SessionOwnedAIContext;' "$session_header" ||
   ! grep -Fq 'std::shared_ptr<SessionOwnedAIContext> m_sessionOwnedContext;' "$session_header" ||
   ! grep -Fq 'virtual PlayerAI* GetPlayerAI() const = 0;' "$session_context_header" ||
   grep -nE '\bIsBot(Session)?[[:space:]]*\(' "$session_context_header" "$bot_mgr_header" ||
   ! grep -Fq 'virtual bool IsOffline() const = 0;' "$session_context_header" ||
   ! grep -Fq 'virtual bool IsOffline() const = 0;' "$session_context_header" ||
   ! grep -Fq 'virtual void RequestRemoval() = 0;' "$session_context_header" ||
   ! grep -Fq 'struct PlayerBotEntry : public SessionOwnedAIContext' "$bot_mgr_header" ||
   ! grep -Fq 'bool IsOffline() const override { return state == PB_STATE_OFFLINE; }' "$bot_mgr_header" ||
   ! grep -Fq 'void RequestRemoval() override { requestRemoval = true; }' "$bot_mgr_header"; then
    echo "::error::WorldSession must access Bot lifecycle only through SessionOwnedAIContext; concrete Bot entry state belongs to the PlayerBot host."
    exit 1
fi

# The simulator must use the generic session context contract as production does.
if grep -nE "GetBot\\(|SetBot\\(" "$core_combat_simulator_source"; then
    echo "::error::CoreCombatSimulator must not call retired WorldSession Bot-entry accessors."
    exit 1
fi
if ! grep -Fq "SetSessionOwnedContext" "$core_combat_simulator_source" ||
   ! grep -Fq "GetSessionOwnedAI()" "$core_combat_simulator_source" ||
   ! grep -Fq "HasSessionOwnedAIContext(Player const* player)" "$core_combat_simulator_source" ||
   ! grep -Fq "exactBotAccountAuthorized" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "unrelatedCharacterAccountDenied" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "wrongSessionAccountDenied" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "ordinaryItemClientOriginAllowed" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "ordinaryRaceChangeAllowed" <<<"$session_policy_fixture_block" ||
   grep -nE '\bIsBot(Session)?[[:space:]]*\(' "$core_combat_simulator_source"; then
    echo "::error::CoreCombatSimulator must exercise neutral session-origin/mutability policy and exact GUID/account authorization without Bot identity helpers."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator Bot session fixtures use only the generic SessionOwnedAIContext API."

# Forced socket-loss cleanup must follow the neutral session-owned AI lifecycle,
# not branch on whether the attached AI happens to identify as a Bot.
forced_logout_block="$(sed -n '/^bool WorldSession::ForcePlayerLogoutDelay(/,/^}/p' "$session_source")"
if ! grep -Fq 'if (HasSessionOwnedContext())' <<<"$forced_logout_block" ||
   grep -Fq 'if (IsBot())' <<<"$forced_logout_block"; then
    echo "::error::Forced logout cleanup must use generic SessionOwnedAIContext presence, not Bot identity."
    exit 1
fi
echo "[CoreBoundary] PASS: forced logout cleanup is keyed by the generic SessionOwnedAIContext."

# World delegates host lifecycle to a neutral, injected service. Bot-specific
# config registration and manager access belong to the composition root/host.
world_source="$ROOT/src/game/World.cpp"
world_header="$ROOT/src/game/World.h"
world_lifecycle_header="$ROOT/src/game/Server/WorldLifecycleService.h"
master_source="$ROOT/src/mangosd/Master.cpp"
bot_mgr_source="$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp"
misc_handler_source="$ROOT/src/game/Handlers/MiscHandler.cpp"
world_lifecycle_simulator="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
bot_config_identifiers=(
    CONFIG_BOOL_PLAYER_BOT_SHOW_IN_WHO_LIST
    CONFIG_BOOL_PARTY_BOT_SKIP_CHECKS
    CONFIG_UINT32_PARTY_BOT_MAX_BOTS
    CONFIG_UINT32_PARTY_BOT_AUTO_EQUIP
    CONFIG_UINT32_BATTLE_BOT_AUTO_EQUIP
    CONFIG_UINT32_PARTY_BOT_RANDOM_GEAR_LEVEL_DIFFERENCE
)
for config_key in "${bot_config_identifiers[@]}"; do
    if grep -nF "$config_key" "$world_header" "$world_source" "$world_lifecycle_header"; then
        echo "::error::Bot-only config key $config_key leaked into generic World/lifecycle code."
        exit 1
    fi
    if grep -R -nF --include='*.cpp' --include='*.h' "$config_key" "$ROOT/src/game/PlayerBots"; then
        echo "::error::Retired World config enum $config_key remains in Bot C++ sources; use PlayerBotMgr-owned settings."
        exit 1
    fi
done
if grep -nE 'PlayerBotMgr|sPlayerBotMgr|PlayerBotAutoEquip|PlayerBot.ShowInWhoList|PartyBot.MaxBots|PartyBot.SkipChecks|PartyBot.AutoEquip|BattleBot.AutoEquip|PartyBot.RandomGearLevelDifference' "$world_source" ||
   ! grep -Fq '#include "Server/WorldLifecycleService.h"' "$world_source" ||
   ! grep -Fq 'WorldLifecycleService* m_lifecycleService = nullptr;' "$world_header" ||
   ! grep -Fq 'void SetLifecycleService(WorldLifecycleService* service)' "$world_header" ||
   ! grep -Fq 'virtual void OnWorldConfigLoaded() {}' "$world_lifecycle_header" ||
   grep -Fq 'OnWorldConfigLoaded(World& world)' "$world_lifecycle_header" ||
   ! grep -Fq 'virtual void OnWorldDataLoaded() {}' "$world_lifecycle_header" ||
   ! grep -Fq 'virtual void OnWorldUpdate(std::uint32_t) {}' "$world_lifecycle_header" ||
   ! grep -Fq 'virtual void OnWorldShutdown() {}' "$world_lifecycle_header" ||
   grep -nE 'PlayerBot|PartyBot|BattleBot|Engine|class World;' "$world_lifecycle_header"; then
    echo "::error::World lifecycle must remain a neutral no-argument config notification with no Bot policy in generic World."
    exit 1
fi
lifecycle_guard_count="$(grep -Fc 'if (m_lifecycleService)' "$world_source" || true)"
if [[ "$lifecycle_guard_count" -ne 6 ]]; then
    echo "::error::Every optional World lifecycle dispatch must remain null-guarded (expected six guards, found $lifecycle_guard_count)."
    exit 1
fi
if ! grep -Fq 'm_lifecycleService->OnWorldConfigLoaded()' "$world_source" ||
   grep -Fq 'OnWorldConfigLoaded(*this)' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldDataLoaded()' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldUpdate(diff)' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldMapUpdateStarting()' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldMapUpdateFinished()' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldShutdown()' "$world_source"; then
    echo "::error::World is missing a required neutral lifecycle callback."
    exit 1
fi
if ! grep -Fq 'bool RunWorldLifecycleServiceContractSmokeTest()' "$world_lifecycle_simulator" ||
   ! grep -Fq 'WorldLifecycleService noOpService;' "$world_lifecycle_simulator" ||
   ! grep -Fq 'partialService.OnWorldUpdate(37u);' "$world_lifecycle_simulator" ||
   ! grep -Fq 'if (!RunWorldLifecycleServiceContractSmokeTest())' "$world_lifecycle_simulator" ||
   ! grep -Fq '#include "PlayerBots/PlayerBotMgr.h"' "$master_source" ||
   ! grep -Fq 'sWorld.SetLifecycleService(&playerBotMgr);' "$master_source" ||
   ! grep -Fq 'sWorld.SetSessionPolicyProvider(&playerBotMgr);' "$master_source" ||
   ! grep -Fq 'class PlayerBotMgr : public WorldSessionPolicy, public WorldLifecycleService' "$bot_mgr_header" ||
   ! grep -Fq 'void OnWorldConfigLoaded() override;' "$bot_mgr_header" ||
   ! grep -Fq 'void PlayerBotMgr::LoadHostConfig()' "$bot_mgr_source" ||
   ! grep -Fq 'void PlayerBotMgr::OnWorldConfigLoaded()' "$bot_mgr_source" ||
   ! grep -Fq 'LoadHostConfig();' "$bot_mgr_source" ||
   ! grep -Fq 'void PlayerBotMgr::OnWorldDataLoaded()' "$bot_mgr_source" ||
   ! grep -Fq 'void PlayerBotMgr::OnWorldUpdate(uint32 diff)' "$bot_mgr_source" ||
   ! grep -Fq 'void PlayerBotMgr::OnWorldShutdown()' "$bot_mgr_source"; then
    echo "::error::The composition root must inject generic lifecycle and session-policy providers; the Bot host must implement their neutral contracts."
    exit 1
fi
if ! grep -Fq 'WorldSessionPolicy const* m_sessionPolicyProvider = nullptr;' "$world_header" ||
   ! grep -Fq 'void SetSessionPolicyProvider(WorldSessionPolicy const* policy)' "$world_header" ||
   ! grep -Fq 's->SetSessionPolicy(m_sessionPolicyProvider);' "$world_source" ||
   ! grep -Fq 'ShouldIncludeSessionOwnedPlayersInWhoList() const { return false; }' "$ROOT/src/game/Server/WorldSessionPolicy.h" ||
   ! grep -Fq 'bool WorldSession::ShouldIncludeSessionOwnedPlayersInWhoList() const' "$ROOT/src/game/Server/WorldSession.cpp" ||
   ! grep -Fq 'ShouldIncludeSessionOwnedPlayersInWhoList() const override { return m_confShowInWhoList; }' "$bot_mgr_header" ||
   ! grep -Fq 'task.includeSessionOwnedPlayers = ShouldIncludeSessionOwnedPlayersInWhoList();' "$misc_handler_source" ||
   ! grep -Fq 'pPlayer->GetSession()->HasSessionOwnedContext()' "$misc_handler_source" ||
   grep -nE 'CONFIG_BOOL_PLAYER_BOT_SHOW_IN_WHO_LIST|showBotsInWhoList|pPlayer->IsBot\(\)' "$misc_handler_source"; then
    echo "::error::Who List visibility must consume a copied neutral session-policy capability, not World Bot config or Bot identity."
    exit 1
fi
for setting in 'm_confShowInWhoList = sConfig.GetBoolDefault("PlayerBot.ShowInWhoList", false)' 'm_confMaxPartyBots = sConfig.GetIntDefault("PartyBot.MaxBots", 0)' 'm_confSkipPartyBotChecks = sConfig.GetBoolDefault("PartyBot.SkipChecks", false)' 'm_confPartyBotAutoEquip = LoadPlayerBotAutoEquipMode("PartyBot.AutoEquip")' 'm_confBattleBotAutoEquip = LoadPlayerBotAutoEquipMode("BattleBot.AutoEquip")' 'm_confRandomGearLevelDifference = sConfig.GetIntDefault("PartyBot.RandomGearLevelDifference", 10)'; do
    if ! grep -Fq "$setting" "$bot_mgr_source"; then
        echo "::error::PlayerBotMgr does not own/load its Bot setting: $setting"
        exit 1
    fi
done
if ! grep -Fq 'GetPartyBotAutoEquipMode()' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   ! grep -Fq 'GetBattleBotAutoEquipMode()' "$ROOT/src/game/PlayerBots/BattleBotAI.cpp" ||
   ! grep -Fq 'GetRandomGearLevelDifference()' "$ROOT/src/game/PlayerBots/CombatBotBaseAI.cpp" ||
   ! grep -Fq 'm_confMaxPartyBots' "$bot_mgr_source" ||
   ! grep -Fq 'm_confSkipPartyBotChecks' "$bot_mgr_source"; then
    echo "::error::Bot execution paths must read settings from the Bot host, not World's generic config array."
    exit 1
fi
echo "[CoreBoundary] PASS: Bot configuration is PlayerBotMgr-owned and World lifecycle config is a neutral notification."
# ChatHandler command helpers are outside PlayerBotMgr and must use its public host getters.
partybot_add_requirement_block="$(sed -n '/^bool ChatHandler::PartyBotAddRequirementCheck/,/^}/p' "$bot_mgr_source")"
partybot_add_command_block="$(sed -n '/^bool ChatHandler::HandlePartyBotAddCommand/,/^}/p' "$bot_mgr_source")"
if ! grep -Fq "sPlayerBotMgr.GetMaxPartyBots()" <<<"$partybot_add_requirement_block" ||
   ! grep -Fq "sPlayerBotMgr.SkipPartyBotChecks()" <<<"$partybot_add_requirement_block" ||
   ! grep -Fq "maxPartyBots &&" <<<"$partybot_add_requirement_block" ||
   ! grep -Fq "!skipPartyBotChecks" <<<"$partybot_add_requirement_block" ||
   ! grep -Fq "sPlayerBotMgr.SkipPartyBotChecks()" <<<"$partybot_add_command_block" ||
   ! grep -Fq "|| skipPartyBotChecks" <<<"$partybot_add_command_block" ||
   grep -nE "m_confMaxPartyBots|m_confSkipPartyBotChecks" <<<"$partybot_add_requirement_block" ||
   grep -nE "m_confMaxPartyBots|m_confSkipPartyBotChecks" <<<"$partybot_add_command_block"; then
    echo "::error::ChatHandler PartyBot commands must read Bot settings through PlayerBotMgr public getters, not manager-owned fields."
    exit 1
fi
echo "[CoreBoundary] PASS: ChatHandler PartyBot commands consume PlayerBotMgr settings through public host getters."
# Cooldown expiry is compared on the owning Map clock. A not-yet-updated Map has a
# default TimePoint, so the shared helper falls back to World time and finally Clock::now.
spell_caster_source="$ROOT/src/game/Objects/SpellCaster.cpp"
spell_cooldown_helper="$(sed -n '/^TimePoint SpellCaster::GetCooldownClockTime() const/,/^}/p' "$spell_caster_source")"
spell_gcd_block="$(sed -n '/^void SpellCaster::AddGCD(/,/^}/p' "$spell_caster_source")"
spell_cooldown_block="$(sed -n '/^void SpellCaster::AddCooldown(/,/^}/p' "$spell_caster_source")"
spell_permanent_cooldown_block="$(sed -n '/^bool SpellCaster::IsSpellOnPermanentCooldown(/,/^}/p' "$spell_caster_source")"
spell_lockout_block="$(sed -n '/^void SpellCaster::LockOutSpells(/,/^}/p' "$spell_caster_source")"
spell_expire_block="$(sed -n '/^bool SpellCaster::GetExpireTime(/,/^}/p' "$spell_caster_source")"
if [[ -z "$spell_cooldown_helper" ]] ||
   ! grep -Fq "Map const* const map = GetMap();" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "if (mapNow != TimePoint())" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "TimePoint const worldNow = sWorld.GetCurrentClockTime();" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "Clock::now()" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_gcd_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_cooldown_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_permanent_cooldown_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_lockout_block" ||
   ! grep -Fq "GetCatCDExpireTime(catExpireTime)" <<<"$spell_expire_block"; then
    echo "::error::SpellCaster cooldown/GCD/permanent/lockout paths must use the shared initialized-Map clock helper."
    exit 1
fi
echo "[CoreBoundary] PASS: SpellCaster cooldown/GCD/permanent/lockout paths use the shared initialized-Map clock helper."

# Player overrides SpellCaster::AddCooldown. It must share the same clock
# for existing-entry checks, permanent/ordinary inserts and cooldown-category GCD.
player_cooldown_block="$(sed -n '/^void Player::AddCooldown(/,/^void Player::RemoveSpellCooldown(/p' "$player_source")"
spell_permanent_cooldown_block="$(sed -n '/^bool SpellCaster::IsSpellOnPermanentCooldown(/,/^}/p' "$spell_caster_source")"
spell_lockout_block="$(sed -n '/^void SpellCaster::LockOutSpells(/,/^}/p' "$spell_caster_source")"
spell_expire_block="$(sed -n '/^bool SpellCaster::GetExpireTime(/,/^}/p' "$spell_caster_source")"
if [[ -z "$player_cooldown_block" ]] ||
   ! grep -Fq "TimePoint const now = GetCooldownClockTime();" <<<"$player_cooldown_block" ||
   ! grep -Fq "cdData->IsSpellCDExpired(now)" <<<"$player_cooldown_block" ||
   ! grep -Fq "cdData->IsCatCDExpired(now)" <<<"$player_cooldown_block" ||
   ! grep -Fq "m_cooldownMap.AddCooldown(now," <<<"$player_cooldown_block" ||
   ! grep -Fq "std::chrono::milliseconds(recTime) + now" <<<"$player_cooldown_block"; then
    echo "::error::Player cooldown insertion/expiry checks and SpellCaster permanent/lockout readers must share the owning Map clock, with World fallback only off-Map."
    exit 1
fi
echo "[CoreBoundary] PASS: Player and SpellCaster cooldown/lockout paths share the owning Map clock."

# Creature overrides SpellCaster::AddCooldown as well; keep it in the same clock domain.
creature_cooldown_block="$(sed -n '/^void Creature::AddCooldown(/,/^time_t Creature::GetRespawnTimeEx(/p' "$creature_source")"
if [[ -z "$creature_cooldown_block" ]] ||
   ! grep -Fq "TimePoint const now = GetCooldownClockTime();" <<<"$creature_cooldown_block" ||
   ! grep -Fq "m_cooldownMap.AddCooldown(now," <<<"$creature_cooldown_block"; then
    echo "::error::Creature cooldown insertion must use the owning Map clock, with World fallback only off-Map."
    exit 1
fi
echo "[CoreBoundary] PASS: Creature cooldown insertion uses the owning Map clock."

# Item-use ownership was moved behind passive MapRuntimeObserver events. Keep
# Bot correlation helpers out of generic Spell and PlayerAI APIs even while
# their separate deferred-spell/admission work remains under audit.
item_use_generic_files=(
    "src/game/Spells/Spell.h"
    "src/game/Spells/Spell.cpp"
    "src/game/AI/PlayerAI.h"
    "src/game/AI/PlayerAI.cpp"
)
for relative_path in "${item_use_generic_files[@]}"; do
    source_file="$ROOT/$relative_path"
    if grep -nE 'PartyBotItemUse|HasPartyBotItemUseCorrelation|GetPartyBotItemUse|OnItemUse(Preparing|ChildPreparing|SlotSkipped|DispatchComplete|ChildFinished|Mutation)' "$source_file"; then
        echo "::error::Bot-specific item-use correlation found in generic Core API: $relative_path"
        exit 1
    fi
done

# Live Core snapshot capture belongs to the host adapter, not the policy module.
engine_snapshot_builder_header="$ROOT/src/game/PlayerBots/Engine/PartySnapshotBuilder.h"
engine_snapshot_builder_source="$ROOT/src/game/PlayerBots/Engine/PartySnapshotBuilder.cpp"
host_snapshot_builder_header="$ROOT/src/game/PlayerBots/PartySnapshotBuilder.h"
host_snapshot_builder_source="$ROOT/src/game/PlayerBots/PartySnapshotBuilder.cpp"
if [[ -e "$engine_snapshot_builder_header" || -e "$engine_snapshot_builder_source" ||
      ! -f "$host_snapshot_builder_header" || ! -f "$host_snapshot_builder_source" ]]; then
    echo "::error::Core-reading PartySnapshotBuilder must live in PlayerBots host, outside Engine policy."
    exit 1
fi
if ! grep -Fq 'namespace PartyBotHost' "$host_snapshot_builder_header" ||
   ! grep -Fq 'namespace PartyBotHost' "$host_snapshot_builder_source" ||
   ! grep -Fq 'PlayerBots/PartySnapshotBuilder.cpp' "$ROOT/src/game/CMakeLists.txt" ||
   grep -Fq 'PlayerBots/Engine/PartySnapshotBuilder.cpp' "$ROOT/src/game/CMakeLists.txt" ||
   grep -Fq 'Engine/PartySnapshotBuilder.h' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   grep -Fq 'Engine/PartySnapshotBuilder.h' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp" ||
   grep -Fq 'PlayerBots/Engine/PartySnapshotBuilder.h' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp" ||
   ! grep -Fq 'using ::PartyBotHost::PartySnapshotBuilder;' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::PartySnapshotBuilder Core reads must be owned by the PlayerBots host adapter and built outside Engine."
    exit 1
fi
echo "[CoreBoundary] PASS: Core snapshot capture is isolated in the PlayerBot host adapter."

# Movement correlation is a generic Core request identity and terminal value;
# Engine Action/Encounter identity must stay in the PlayerBots bridge.
movement_generic_files=(
    "$ROOT/src/game/Movement/MotionMaster.h"
    "$ROOT/src/game/Movement/MotionMaster.cpp"
    "$ROOT/src/game/Movement/PointMovementGenerator.h"
    "$ROOT/src/game/Movement/PointMovementGenerator.cpp"
    "$ROOT/src/game/AI/PlayerAI.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE 'MovePointForEngine|EngineActionId|engineEncounterId|OnPointMovementResult|PlayerPointMovementResult|m_engineActionId|m_engineEncounterId|engineArrivalTolerance' "${movement_generic_files[@]}"; then
    echo "::error::Engine-specific movement correlation found in generic Core movement/AI APIs."
    exit 1
fi
if grep -nE '\b(PartyBot|PlayerBots|PartyCoordinator|PartyBotEngine|ActionId|EncounterId)\b' "${movement_generic_files[@]}"; then
    echo "::error::PartyBot policy/identity leaked into generic movement or observer APIs."
    exit 1
fi

# Movement completion crosses the passive Core observer boundary as copied
# scalar identity/state, never as a borrowed Unit pointer. The PartyBot bridge
# resolves the mover GUID on the owning thread and fences the original Map lifetime.
movement_observer_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE 'OnPointMovementFinished[[:space:]]*\([[:space:]]*Unit[[:space:]]*\*|NotifyPointMovementFinished[[:space:]]*\([[:space:]]*Unit[[:space:]]*\*|Unit[[:space:]]*\* mover' "${movement_observer_files[@]}"; then
    echo "::error::Point-movement observer must not transport a borrowed Unit pointer."
    exit 1
fi
movement_observation_block="$(sed -n '/^struct PointMovementFinishedObservation$/,/^};/p' "$ROOT/src/game/Maps/MapRuntimeObserver.h")"
required_movement_fields=(
    "std::uint64_t moverGuid"
    "std::uint32_t mapId"
    "std::uint32_t instanceId"
    "std::uint64_t mapLifetimeGeneration"
    "std::uint64_t requestIdentity"
    "std::uint32_t pointId"
    "bool naturalCompletion"
    "float finalDistance"
)
if [[ -z "$movement_observation_block" ]] ||
   grep -nE '[*&]|CoreRuntime::|PartyBot|PlayerBots' <<<"$movement_observation_block"; then
    echo "::error::PointMovementFinishedObservation must remain a pointer-free scalar value type."
    exit 1
fi
for field in "${required_movement_fields[@]}"; do
    if ! grep -Fq "$field" <<<"$movement_observation_block"; then
        echo "::error::PointMovementFinishedObservation is missing required field: $field"
        exit 1
    fi
done
if ! grep -Fq 'OnPointMovementFinished(PointMovementFinishedObservation const&)' "$ROOT/src/game/Maps/MapRuntimeObserver.h" ||
   ! grep -Fq 'NotifyPointMovementFinished(PointMovementFinishedObservation const& observation)' "$ROOT/src/game/Maps/MapRuntimeObserver.h" ||
   ! grep -Fq 'ObjectGuid(observation.moverGuid)' "$point_movement_observer_source" ||
   ! grep -Fq 'map->GetLifetimeGeneration() != observation.mapLifetimeGeneration' "$point_movement_observer_source" ||
   ! grep -Fq 'NotifyPointMovementFinished(observation)' "$ROOT/src/game/Movement/PointMovementGenerator.cpp"; then
    echo "::error::Point-movement completion must publish copied identity and require GUID/Map-lifetime revalidation in the PartyBot bridge."
    exit 1
fi
echo "[CoreBoundary] PASS: point-movement payload is pointer-free and the bridge revalidates mover GUID/Map lifetime."

# Item-use observation carries actor GUIDs and strong Core identities; the
# bridge resolves the actor on the owning Map thread and revalidates its binding.
item_use_observer_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE '(OnPlayerItemUse|NotifyPlayerItemUse)[A-Za-z]*[[:space:]]*\([[:space:]]*Player[[:space:]]*\*' "${item_use_observer_files[@]}"; then
    echo "::error::Item-use observer APIs must carry actor GUIDs, not borrowed Player pointers."
    exit 1
fi
echo "[CoreBoundary] PASS: item-use observer contracts carry actor GUIDs and Core identities."
if ! grep -q 'value.mapBindingGeneration=mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp" ||
   ! grep -q 'child.mapBindingGeneration=dispatch.mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp" ||
   ! grep -q 'player->GetMapBindingGeneration()==value.mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp"; then
    echo "::error::Item-use correlation must capture, propagate and revalidate the Player Map binding generation."
    exit 1
fi
echo "[CoreBoundary] PASS: item-use correlation revalidates Player Map binding generation."


# Spell terminal reporting is value-only: the callback and notifier may not
# borrow Player/Spell objects or expose Engine action identity.
spell_terminal_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE 'OnPlayerSpellFinished[[:space:]]*\([[:space:]]*(Player|Spell)[[:space:]]*[*&]|NotifyPlayerSpellFinished[[:space:]]*\([[:space:]]*(Player|Spell)[[:space:]]*[*&]' "${spell_terminal_files[@]}"; then
    echo "::error::Spell terminal observer must carry value-only facts, not borrowed Core objects."
    exit 1
fi
if grep -nE 'NotifyPlayerSpellFinished[[:space:]]*\([[:space:]]*\*' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Spell finish must not pass live Core object references to observers."
    exit 1
fi

# Action correlation must live in the bridge/simulator registry, never on Core Spell.
spell_trace_coupling_refs="$(grep -RIlE 'm_partyBotTrace|GetPartyBotTrace|IsPartyBotTrace|SetPartyBotTraceCorrelation|OnPlayerSpellPreparingLegacySimulator|NotifyPlayerSpellPreparingLegacySimulator' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$spell_trace_coupling_refs" ]]; then
    echo "::error::Bot trace identity or borrowed prepare callback escaped Core Spell."
    printf '%s\n' "$spell_trace_coupling_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: Core Spell has no Bot trace identity and no borrowed prepare callback."


# The observer contracts must stay passive: no action admission, authorization,
# pre-impact policy or Engine action identity is allowed in these generic APIs.
observer_headers=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/AI/PlayerDamageObserver.h"
)
if grep -nE 'PartyBot|partybot|PartyCoordinator|ActionId|EncounterId|EngineAction|Admission|Authorize|PreImpact' "${observer_headers[@]}"; then
    echo "::error::A generic Core observer contract contains Bot/Engine policy or identity."
    exit 1
fi

echo "[CoreBoundary] PASS: migrated generic Map/Player/Unit/observer/SpellCaster seams contain no PartyBot policy dependency."
echo "[CoreBoundary] PASS: item-use correlation remains outside generic Spell/PlayerAI APIs."
echo "[CoreBoundary] PASS: movement correlation uses generic Core identities and passive terminal observations."
# The owning-Map snapshot bridge must read Bot spell action identity only
# from its SpellRuntimeId-keyed correlation registry, never from Core Spell fields.
if grep -nE 'GetPartyBotTrace(ActionId|EncounterId|TargetGuid)|IsPartyBotTraceEngineAction' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"; then
    echo "::error::PartyBotMapObserver must source Spell action metadata from its bridge-owned correlation registry."
    exit 1
fi

echo "[CoreBoundary] PASS: Spell terminal observations contain values only and are not Bot-trace gated."
echo "[CoreBoundary] PASS: in-flight Heal action metadata is sourced from bridge-owned SpellRuntimeId correlation."
# The old Heal-only admission interface and deferred Core Spell transaction
# have been removed. Keep this boundary closed: policy stays in owning-Map Bot
# preflight, while ordinary Core owns cast/impact/GCD/resource/threat semantics.
retired_spell_policy_pattern='PlayerSpellCastAdmission|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|OnDirectDamageSpellCastPreImpactAuthorize|m_partyBotDeferred|SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission|PartyBotSpellAdmission|CapturePartyBotDeferred|IsPartyBotDeferred|CommitPartyBotDeferred|RejectPartyBotDeferred'
retired_spell_policy_refs="$(grep -RIlE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$retired_spell_policy_refs" ]]; then
    echo "::error::Retired spell-admission/deferred transaction symbols returned to game source."
    printf '%s\n' "$retired_spell_policy_refs"
    grep -RInE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' || true
    exit 1
fi
if [[ -e "$ROOT/src/game/AI/PlayerSpellCastAdmission.h" ]]; then
    echo "::error::The retired PlayerSpellCastAdmission capability header must remain deleted."
    exit 1
fi
echo "[CoreBoundary] PASS: no PlayerSpellCastAdmission API or deferred spell transaction remains in PlayerAI, Spell or PlayerBots."

spell_cpp_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.cpp" | sort || true)"
spell_h_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.h" | sort || true)"
if [[ -n "$spell_cpp_engine_includes" || -n "$spell_h_engine_includes" ]] ||
   grep -nE 'PartyBotEngine::|PlayerBots/Engine' "$ROOT/src/game/Spells/Spell.cpp" "$ROOT/src/game/Spells/Spell.h" ||
   grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]([^">]*/)?PlayerBots/Engine/' "$ROOT/src/game/AI/PlayerAI.h" ||
   grep -nF '#include "PlayerAI.h"' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Generic Spell must not depend on PlayerAI or PartyBot Engine contracts."
    exit 1
fi
echo "[CoreBoundary] PASS: generic Spell and PlayerAI are independent of PartyBot Engine headers/contracts."

# Crowd Control no longer has a generic Spell deferred-admission or pre-impact
# authorization path. Its exact live target and reservation checks run in the
# owning Bot's CanCast/Start preflight before ordinary Core DoCastSpell.
cc_deferred_symbols='DeferCrowdControlEffectsUntilImpact|OnCrowdControlSpellCastPreImpactAuthorize|crowdControlEffectsRequested|CapturePartyBotDeferredCrowdControl|IsPartyBotDeferredCrowdControl|IsSafePartyBotDeferredCrowdControl'
if grep -nE "$cc_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Crowd Control must stay outside the generic Core deferred Spell transaction."
    exit 1
fi
echo "[CoreBoundary] PASS: Crowd Control uses ordinary Core casts with owning-Map preflight."

# The owning-Map CC preflight must retain the exact static Polymorph profile;
# the old generic Spell shape gate was moved here rather than weakened.
cc_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
for cc_profile_fact in \
    'spell->Effect[1] != SPELL_EFFECT_APPLY_AURA' \
    'spell->EffectApplyAuraName[1] != SPELL_AURA_TRANSFORM' \
    'spell->Effect[2] != SPELL_EFFECT_DISPEL_MECHANIC' \
    'spell->EffectImplicitTargetA[2] != TARGET_UNIT_ENEMY' \
    'spell->EffectRadiusIndex[2] != 0' \
    'spell->EffectChainTarget[2] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$cc_profile_fact" "$cc_preflight"; then
        echo "::error::PartyBotAI CC preflight lost a required static Polymorph profile constraint: $cc_profile_fact"
        exit 1
    fi
done
echo "[CoreBoundary] PASS: owning-Map CC preflight enforces the exact reagent-free Polymorph profile."
if grep -nE 'm_partyBotDeferred|m_deferredCastState' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::CoreCombatSimulator must validate deferred Spell behavior through runtime outcomes, not private Spell storage."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator does not inspect private deferred Spell state."

# Direct-damage DBC policy belongs to the owning-Map PartyBot preflight.
# Spell's remaining helper is limited to cast-instance and resolved-target facts.
direct_damage_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
if ! grep -qF 'IsSupportedPartyBotDirectDamageSpellProfile(spell)' "$direct_damage_preflight"; then
    echo "::error::Direct-damage DBC profile must be checked by PartyBotAI before ordinary Core dispatch."
    exit 1
fi
for direct_damage_profile_fact in \
    'spell->ScriptId != 0' \
    'spell->speed != 0.0f' \
    '!spell->IsDirectDamageSpell()' \
    'spell->IsReflectableSpell()' \
    'spell->IsAreaOfEffectSpell()' \
    'spell->CanTriggerWeaponProcs()' \
    'spell->HasDirectThreatIncreaseEffect()' \
    'spell->EquippedItemClass != -1' \
    'spell->Effect[0] != SPELL_EFFECT_SCHOOL_DAMAGE' \
    'spell->EffectImplicitTargetA[0] != TARGET_UNIT_ENEMY' \
    'spell->EffectChainTarget[0] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$direct_damage_profile_fact" "$direct_damage_preflight"; then
        echo "::error::PartyBotAI direct-damage profile lost a static SpellEntry constraint: $direct_damage_profile_fact"
        exit 1
    fi
done
# Direct-damage DBC/profile and tactical races belong exclusively to the owning-Map
# PartyBot dispatch preflight. Generic PlayerAI/Spell must not retain a second
# direct-damage admission, target-shape, context-capture or pre-impact path.
direct_damage_deferred_symbols='DeferDirectDamageEffectsUntilImpact|OnDirectDamageSpellCastPreImpactAuthorize|directDamageEffectsRequested|CapturePartyBotDeferredDirectDamageImpactContext|IsPartyBotDeferredDirectDamageImpactContextCurrent|IsSafePartyBotDeferredDirectDamageShape|PartyBotDeferredDirectDamage'
if grep -nE "$direct_damage_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Direct damage must use ordinary Core casts after owning-Map Engine preflight; legacy deferred hooks are forbidden."
    exit 1
fi
echo "[CoreBoundary] PASS: direct damage has no generic Core deferred-admission or pre-impact policy path."

# DirectDamage Start transports an Engine-produced identity/assignment receipt.
# Threat budget and action-scoped reservation are handled by PartyBotEngine before
# ExecuteCoreCommand; the action binds AddOwnership and rolls it back on rejection.
direct_damage_start_runtime_block="$(sed -n '/virtual bool StartDirectDamage(/,/virtual bool CanCastCrowdControl(/p' "$command_runtime")"
direct_damage_start_host_block="$(sed -n '/^bool PartyBotAI::StartDirectDamage(/,/^}/p' "$partybot_ai_source")"
direct_damage_start_action_block="$(sed -n '/    ActionExecutionResult ExecuteCoreCommand(/,/    static ActionExecutionResult Reject(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
direct_damage_prepare_block="$(sed -n '/    static bool PrepareGroupRaidStartIdentity(/,/    static void RejectBoundAssignment(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
direct_damage_reject_block="$(sed -n '/    static void RejectBoundAssignment(/,/    static ActionExecutionResult Reject(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
if ! grep -Fq "CoreCommandDirectDamageStartIdentity const&" <<< "$direct_damage_start_runtime_block" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const& identity" "$party_bot_ai_header" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const& identity" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const&" <<< "$direct_damage_start_action_block" ||
   ! grep -Fq "AssignmentResponsibility::AddOwnership" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "GroupRaid::CopyCurrentCompleteGroupRoster" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "GroupRaid::CopyCurrentGroupRaidObservation" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "AssignmentEventKind::BindAction" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "boundAssignment = *matchingAssignment;" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "CoreActionRejected" <<< "$direct_damage_reject_block" ||
   ! grep -Fq "authority->ApplyEvent(rejected)" <<< "$direct_damage_reject_block" ||
   ! grep -Fq "context.coordinator.InvalidateSnapshot()" <<< "$direct_damage_start_action_block" ||
   ! grep -Fq "CanCastDirectDamage(command)" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "identity.ownerBinding.value != me->GetMapBindingGeneration()" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "DoCastSpell(hostile, spell)" <<< "$direct_damage_start_host_block" ||
   grep -nE 'CoreCommandContext|context\.|snapshot\.|PartySnapshotBuilder|DecisionContext dispatchContext|AssessThreatImpactBudget|ReserveDirectDamageThreatRows|GroupRosterRegistry|GroupRaidObservationRegistry|GroupRaidAssignmentAuthorityRegistry|AssignmentEvent|BindAction' <<< "$direct_damage_start_host_block" ||
   grep -Fq "AssessThreatImpactBudget(" <<< "$direct_damage_start_host_block" ||
   grep -Fq "TryReserveThreatImpact(" <<< "$direct_damage_start_host_block" ||
   grep -Fq "ReserveDirectDamageThreatRows" "$partybot_ai_source"; then
    echo "::error::DirectDamage Start must receive an Engine-owned DTO; Engine owns threat reservations and AddOwnership bind/rejection, while the Core host keeps only live preflight and ordinary cast dispatch."
    exit 1
fi
if ! grep -Fq "AssessThreatImpactBudget(" "$engine_source" ||
   ! grep -Fq "TryReserveThreatImpact(" "$engine_source" ||
   ! grep -Fq "ReleaseThreatAction(actionId)" "$engine_source"; then
    echo "::error::PartyBotEngine must retain centralized ThreatBudget, reservation acquisition and action-failure rollback before/after DirectDamage dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: DirectDamage Start uses detached action/assignment identity; Engine owns threat budget/reservation and AddOwnership bind/rollback; owning-Map host retains live checks and ordinary Core DoCastSpell."

# No alternate Spell transaction state or opaque handles may remain.
deferred_state_refs="$(grep -RIlE 'SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$deferred_state_refs" ]]; then
    echo "::error::Deferred Spell state must be completely absent from generic Core and simulator source."
    printf '%s\n' "$deferred_state_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: no deferred Spell state/handle remains in the Core source tree."
echo "[CoreBoundary] PASS: Spell public header and implementation contain no Engine contract imports."

# Engine actions consume spell correlation through the host contract, not the concrete
# PartyBot Map observer implementation. The host performs actor/current-Map/lifetime
# validation before consulting its private SpellRuntimeId registry.
cancel_action="$ROOT/src/game/PlayerBots/Engine/CancelOwnCastAction.h"
if grep -nE 'PartyBotMapObserver\.h|CopyPartyBotSpellActionCorrelation|^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]Map\.h[">]' "$cancel_action"; then
    echo "::error::CancelOwnCastAction must use CoreCommandRuntime and must not depend on the concrete Map observer registry."
    exit 1
fi
if ! grep -q 'CopySpellActionCorrelation' "$ROOT/src/game/PlayerBots/Engine/CoreCommandRuntime.h" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   ! grep -q 'GetLifetimeGeneration' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Spell correlation host adapter is missing its typed value contract or current Map/lifetime validation."
    exit 1
fi
echo "[CoreBoundary] PASS: Engine cancel action obtains SpellRuntimeId correlation through its host interface."

# Simulator fixtures keep the generic spell-correlation contract on the current Map.
# Live object access stays inside explicit Map-owned test actions; the bridge
# itself implements only the scalar CoreCommandRuntime contract.
simulator_runtime="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if ! grep -q 'bool CopySpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'currentMap->GetLifetimeGeneration()' "$simulator_runtime"; then
    echo "::error::SimulatorCoreAdapter must resolve SpellRuntimeId correlation through the bridge and validate the current Map lifetime."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator CoreActionRuntime resolves Spell correlation through the current-Map bridge contract."

# Shaman timed-Heal fixtures must exercise ordinary Core lifecycle.
# Keep their PlayerAI probes passive; no legacy deferred-admission adapter may
# return to the F57b/F57d rank fixtures.
simulator_spell_fixtures="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
f57b_fixture="$(sed -n '/F57b ordinary Core lifecycle:/,/F57c:/p' "$simulator_spell_fixtures")"
f57d_fixture="$(sed -n '/F57d ordinary Core lifecycle:/,/F56ak:/p' "$simulator_spell_fixtures")"
for fixture_name in F57b F57d; do
    fixture_body="$f57b_fixture"
    if [[ "$fixture_name" == "F57d" ]]; then
        fixture_body="$f57d_fixture"
    fi
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$fixture_body"; then
        echo "::error::$fixture_name must prove ordinary Core cast/interrupt lifecycle without the deferred-admission transaction."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: Shaman LHW rank fixtures use passive Core lifecycle observation, not deferred admission."

# The deleted-target projectile fixture needs a deterministic live-target control.
f54g_deleted_fixture="$(sed -n '/F54g deleted-target boundary:/,/F54n:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54g_deleted_fixture" ]] ||
   ! grep -q 'SPELL_ATTR_EX3_ALWAYS_HIT' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedAlwaysHitApplied' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedSavedRootAttributesEx3' <<< "$f54g_deleted_fixture"; then
    echo "::error::F54g deleted-target fixture must force the live control projectile to hit and restore the shared SpellEntry flags."
    exit 1
fi
echo "[CoreBoundary] PASS: F54g delayed-projectile control hit is deterministic and restores the DBC SpellEntry."

f54q_fixture="$(sed -n '/F54q: exercise ordinary Core timed-cast interruption/,/F54r:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54q_fixture" ]] ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls' <<< "$f54q_fixture" ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54q_fixture" ||
   ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$f54q_fixture" ||
   ! grep -q 'gcdCommittedAtPrepare' <<< "$f54q_fixture" ||
   ! grep -q 'gcdResetOnInterrupt' <<< "$f54q_fixture"; then
    echo "::error::F54q must use a passive lifecycle probe and ordinary Core timed-cast interruption, not deferred admission."
    exit 1
fi
echo "[CoreBoundary] PASS: F54q interruption uses ordinary Core timed-cast lifecycle without admission policy."

# Direct-Heal target relation belongs to the owning-Map Bot preflight.
# For a caster-target spell, a different injured member of the same Group must
# be rejected before an ordinary Core Spell is dispatched.
f54n_fixture="$(sed -n '/F54n: the first whole-action Complete case is Desperate Prayer/,/F54o:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54n_fixture" ]] ||
   ! grep -q 'f54nWrongRecipientRejected' <<< "$f54n_fixture" ||
   ! grep -q 'f54nOtherGroupRecipientGuid' <<< "$f54n_fixture" ||
   ! grep -q 'tank->GetGroup() == group.get()' <<< "$f54n_fixture" ||
   ! grep -q 'f54nSnapshot->FindMember(f54nOtherGroupRecipientGuid)' <<< "$f54n_fixture" ||
   ! grep -q 'f54nHealerAI->CanCastDirectHeal(' <<< "$f54n_fixture"; then
    echo "::error::F54n must prove the owning-Map Bot preflight rejects a non-caster same-Group target before Core dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: caster-target Heal recipient policy is enforced by owning-Map Bot preflight before Core dispatch."

# F56an recipient policy must run in the owning-Map Bot preflight, before Core dispatch.
# Anchor both markers to their standalone comments; the diagnostic log line
# repeats the start text and must not open a second sed range through the file tail.
f56an_fixture="$(sed -n '/^[[:space:]]*\/\/ F56an owning-Map Priest Bot direct-Heal preflight:$/,/^[[:space:]]*\/\/ F56ao:/p' "$simulator_spell_fixtures")"
if [[ -z "$f56an_fixture" ]] ||
   ! grep -q 'PartyBotAI' <<< "$f56an_fixture" ||
   ! grep -q 'CanCastDirectHeal' <<< "$f56an_fixture" ||
   ! grep -q 'EstimateSupportedInstantDirectHealThreat' <<< "$f56an_fixture" ||
   ! grep -q 'f56anCastTimeEstimateUnknown' <<< "$f56an_fixture" ||
   ! grep -q 'f56anNoCoreDispatch' <<< "$f56an_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|->CastSpell[[:space:]]*\(|DoCastSpell[[:space:]]*\(|StartDirectHeal[[:space:]]*\(' <<< "$f56an_fixture"; then
    echo "::error::F56an must use owning-Map PartyBotAI preflight, keep cast-time Heal estimation Unknown and dispatch no Core spell."
    exit 1
fi
echo "[CoreBoundary] PASS: F56an Group-recipient policy is checked by PartyBotAI before any Core spell dispatch."

# F54u cross-Map recipient lifecycle must use ordinary Core cast semantics.
# Preserve the real Map transfer and same-Group membership while forbidding
# the old admission adapter and its pre-impact policy callbacks.
f54u_fixture="$(sed -n '/F54u: an ordinary Core cast must lose an explicit recipient/,/^[[:space:]]*f54uPassed =/p' "$simulator_spell_fixtures")"
if [[ -z "$f54u_fixture" ]] ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNoAdmissionCapability' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNativeFailed' <<< "$f54u_fixture" ||
   ! grep -q 'f54uGcdRetainedAfterFailure' <<< "$f54u_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|destinationAdapter|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|f54uAdapter' <<< "$f54u_fixture"; then
    echo "::error::F54u must exercise ordinary Core cross-Map target-loss lifecycle with no deferred-admission adapter."
    exit 1
fi
echo "[CoreBoundary] PASS: F54u cross-Map target-loss fixture uses passive ordinary-Core lifecycle observation, not admission policy."

# F55b–F55d now use ordinary Core Spell semantics with passive value observers.
# The old Group/hostile-snapshot denial adapter must not return to these fixtures.
f55b_fixture="$(sed -n '/^[[:space:]]*\/\/ F55b: remove the caster from its real five-member Group/,/^[[:space:]]*\/\/ F55c: add a third live hostile reference/p' "$simulator_spell_fixtures")"
f55c_fixture="$(sed -n '/^[[:space:]]*\/\/ F55c: add a third live hostile reference/,/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/p' "$simulator_spell_fixtures")"
f55d_fixture="$(sed -n '/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/,/^[[:space:]]*\/\/ F54q: exercise ordinary Core timed-cast interruption/p' "$simulator_spell_fixtures")"
for fixture_name in F55b F55c F55d; do
    fixture_body="$f55b_fixture"
    case "$fixture_name" in
        F55c) fixture_body="$f55c_fixture" ;;
        F55d) fixture_body="$f55d_fixture" ;;
    esac
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmission|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|authorizeSkipped|terminalFailed|noEffects' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'CastSpell(healer, f54nDesperatePrayer, false)' <<< "$fixture_body" ||
       ! grep -q 'countPendingSpellEvent' <<< "$fixture_body" ||
       ! grep -qE 'terminalSucceeded|terminalSuccess' <<< "$fixture_body"; then
        echo "::error::$fixture_name must use ordinary Core Player::CastSpell and passive lifecycle observation; deferred admission/rejection assertions are forbidden."
        exit 1
    fi
done
if ! grep -q 'RemoveMember(f55bCasterGuid, GROUP_LEAVE)' <<< "$f55b_fixture" ||
   ! grep -q 'f55cLateReferenceAdded' <<< "$f55c_fixture" ||
   ! grep -q 'f55cThreatFanoutMatches' <<< "$f55c_fixture" ||
   ! grep -q 'f55dMutationApplied' <<< "$f55d_fixture" ||
   ! grep -q 'f55dThreatFanoutMatches' <<< "$f55d_fixture" ||
   ! grep -q 'f55eStableSnapshotAccepted' <<< "$f55d_fixture"; then
    echo "::error::F55b–F55d ordinary-Core Group/hostile-reference mutation and impact assertions are incomplete."
    exit 1
fi
echo "[CoreBoundary] PASS: F55b–F55d use passive ordinary-Core Heal lifecycle and no deferred admission adapter."

# The simulator must use the same passive ordinary-Core lifecycle as production.
if grep -nE 'dynamic_cast<.*Admission|std::is_base_of<.*Admission' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Simulator fixtures must not probe the retired admission capability."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator spell lifecycle probes are passive and use ordinary Core commands."

echo "[CoreBoundary] Scope is intentionally partial; remaining generic Core touchpoints stay gated by CORE-BOUNDARY-AUDIT.md."


# Compile and execute passive MapRuntimeObserver contract tests.
observer_test_dir="$(mktemp -d)"
trap 'rm -rf "$observer_test_dir"' EXIT
"${CXX:-c++}" -std=c++14 -pthread -I"$ROOT/src/game" \
    "$ROOT/src/game/AI/tests/PlayerDamageObserverTests.cpp" \
    "$ROOT/src/game/AI/PlayerDamageObserver.cpp" \
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp" \
    -o "$observer_test_dir/player-observer-contract-tests"
"$observer_test_dir/player-observer-contract-tests"
echo "[CoreBoundary] PASS: passive observer contract tests"

echo "[CoreBoundary] PASS: ChatHandler PartyBot commands consume PlayerBotMgr settings through public host getters."

# Cooldown expiry is compared on the owning Map clock. A not-yet-updated Map has a
# default TimePoint, so the shared helper falls back to World time and finally Clock::now.
spell_caster_source="$ROOT/src/game/Objects/SpellCaster.cpp"
spell_cooldown_helper="$(sed -n '/^TimePoint SpellCaster::GetCooldownClockTime() const/,/^}/p' "$spell_caster_source")"
spell_gcd_block="$(sed -n '/^void SpellCaster::AddGCD(/,/^}/p' "$spell_caster_source")"
spell_cooldown_block="$(sed -n '/^void SpellCaster::AddCooldown(/,/^}/p' "$spell_caster_source")"
spell_permanent_cooldown_block="$(sed -n '/^bool SpellCaster::IsSpellOnPermanentCooldown(/,/^}/p' "$spell_caster_source")"
spell_lockout_block="$(sed -n '/^void SpellCaster::LockOutSpells(/,/^}/p' "$spell_caster_source")"
spell_expire_block="$(sed -n '/^bool SpellCaster::GetExpireTime(/,/^}/p' "$spell_caster_source")"
if [[ -z "$spell_cooldown_helper" ]] ||
   ! grep -Fq "Map const* const map = GetMap();" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "if (mapNow != TimePoint())" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "TimePoint const worldNow = sWorld.GetCurrentClockTime();" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "Clock::now()" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_gcd_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_cooldown_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_permanent_cooldown_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_lockout_block" ||
   ! grep -Fq "GetCatCDExpireTime(catExpireTime)" <<<"$spell_expire_block"; then
    echo "::error::SpellCaster cooldown/GCD/permanent/lockout paths must use the shared initialized-Map clock helper."
    exit 1
fi
echo "[CoreBoundary] PASS: SpellCaster cooldown/GCD/permanent/lockout paths use the shared initialized-Map clock helper."

# Player overrides SpellCaster::AddCooldown. It must share the same clock
# for existing-entry checks, permanent/ordinary inserts and cooldown-category GCD.
player_cooldown_block="$(sed -n '/^void Player::AddCooldown(/,/^void Player::RemoveSpellCooldown(/p' "$player_source")"
spell_permanent_cooldown_block="$(sed -n '/^bool SpellCaster::IsSpellOnPermanentCooldown(/,/^}/p' "$spell_caster_source")"
spell_lockout_block="$(sed -n '/^void SpellCaster::LockOutSpells(/,/^}/p' "$spell_caster_source")"
spell_expire_block="$(sed -n '/^bool SpellCaster::GetExpireTime(/,/^}/p' "$spell_caster_source")"
if [[ -z "$player_cooldown_block" ]] ||
   ! grep -Fq "TimePoint const now = GetCooldownClockTime();" <<<"$player_cooldown_block" ||
   ! grep -Fq "cdData->IsSpellCDExpired(now)" <<<"$player_cooldown_block" ||
   ! grep -Fq "cdData->IsCatCDExpired(now)" <<<"$player_cooldown_block" ||
   ! grep -Fq "m_cooldownMap.AddCooldown(now," <<<"$player_cooldown_block" ||
   ! grep -Fq "std::chrono::milliseconds(recTime) + now" <<<"$player_cooldown_block"; then
    echo "::error::Player cooldown insertion/expiry checks and SpellCaster permanent/lockout readers must share the owning Map clock, with World fallback only off-Map."
    exit 1
fi
echo "[CoreBoundary] PASS: Player and SpellCaster cooldown/lockout paths share the owning Map clock."

# Creature overrides SpellCaster::AddCooldown as well; keep it in the same clock domain.
creature_cooldown_block="$(sed -n '/^void Creature::AddCooldown(/,/^time_t Creature::GetRespawnTimeEx(/p' "$creature_source")"
if [[ -z "$creature_cooldown_block" ]] ||
   ! grep -Fq "TimePoint const now = GetCooldownClockTime();" <<<"$creature_cooldown_block" ||
   ! grep -Fq "m_cooldownMap.AddCooldown(now," <<<"$creature_cooldown_block"; then
    echo "::error::Creature cooldown insertion must use the owning Map clock, with World fallback only off-Map."
    exit 1
fi
echo "[CoreBoundary] PASS: Creature cooldown insertion uses the owning Map clock."

# Item-use ownership was moved behind passive MapRuntimeObserver events. Keep
# Bot correlation helpers out of generic Spell and PlayerAI APIs even while
# their separate deferred-spell/admission work remains under audit.
item_use_generic_files=(
    "src/game/Spells/Spell.h"
    "src/game/Spells/Spell.cpp"
    "src/game/AI/PlayerAI.h"
    "src/game/AI/PlayerAI.cpp"
)
for relative_path in "${item_use_generic_files[@]}"; do
    source_file="$ROOT/$relative_path"
    if grep -nE 'PartyBotItemUse|HasPartyBotItemUseCorrelation|GetPartyBotItemUse|OnItemUse(Preparing|ChildPreparing|SlotSkipped|DispatchComplete|ChildFinished|Mutation)' "$source_file"; then
        echo "::error::Bot-specific item-use correlation found in generic Core API: $relative_path"
        exit 1
    fi
done

# Movement correlation is a generic Core request identity and terminal value;
# Engine Action/Encounter identity must stay in the PlayerBots bridge.
movement_generic_files=(
    "$ROOT/src/game/Movement/MotionMaster.h"
    "$ROOT/src/game/Movement/MotionMaster.cpp"
    "$ROOT/src/game/Movement/PointMovementGenerator.h"
    "$ROOT/src/game/Movement/PointMovementGenerator.cpp"
    "$ROOT/src/game/AI/PlayerAI.h"
)
if grep -nE 'MovePointForEngine|EngineActionId|engineEncounterId|OnPointMovementResult|PlayerPointMovementResult|m_engineActionId|m_engineEncounterId|engineArrivalTolerance' "${movement_generic_files[@]}"; then
    echo "::error::Engine-specific movement correlation found in generic Core movement/AI APIs."
    exit 1
fi

# Item-use observation carries actor GUIDs and strong Core identities; the
# bridge resolves the actor on the owning Map thread and revalidates its binding.
item_use_observer_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE '(OnPlayerItemUse|NotifyPlayerItemUse)[A-Za-z]*[[:space:]]*\([[:space:]]*Player[[:space:]]*\*' "${item_use_observer_files[@]}"; then
    echo "::error::Item-use observer APIs must carry actor GUIDs, not borrowed Player pointers."
    exit 1
fi
echo "[CoreBoundary] PASS: item-use observer contracts carry actor GUIDs and Core identities."
if ! grep -q 'value.mapBindingGeneration=mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp" ||
   ! grep -q 'child.mapBindingGeneration=dispatch.mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp" ||
   ! grep -q 'player->GetMapBindingGeneration()==value.mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp"; then
    echo "::error::Item-use correlation must capture, propagate and revalidate the Player Map binding generation."
    exit 1
fi
echo "[CoreBoundary] PASS: item-use correlation revalidates Player Map binding generation."


# Spell terminal reporting is value-only: the callback and notifier may not
# borrow Player/Spell objects or expose Engine action identity.
spell_terminal_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE 'OnPlayerSpellFinished[[:space:]]*\([[:space:]]*(Player|Spell)[[:space:]]*[*&]|NotifyPlayerSpellFinished[[:space:]]*\([[:space:]]*(Player|Spell)[[:space:]]*[*&]' "${spell_terminal_files[@]}"; then
    echo "::error::Spell terminal observer must carry value-only facts, not borrowed Core objects."
    exit 1
fi
if grep -nE 'NotifyPlayerSpellFinished[[:space:]]*\([[:space:]]*\*' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Spell finish must not pass live Core object references to observers."
    exit 1
fi

# Action correlation must live in the bridge/simulator registry, never on Core Spell.
spell_trace_coupling_refs="$(grep -RIlE 'm_partyBotTrace|GetPartyBotTrace|IsPartyBotTrace|SetPartyBotTraceCorrelation|OnPlayerSpellPreparingLegacySimulator|NotifyPlayerSpellPreparingLegacySimulator' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$spell_trace_coupling_refs" ]]; then
    echo "::error::Bot trace identity or borrowed prepare callback escaped Core Spell."
    printf '%s\n' "$spell_trace_coupling_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: Core Spell has no Bot trace identity and no borrowed prepare callback."


# The observer contracts must stay passive: no action admission, authorization,
# pre-impact policy or Engine action identity is allowed in these generic APIs.
observer_headers=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/AI/PlayerDamageObserver.h"
)
if grep -nE 'PartyBot|partybot|PartyCoordinator|ActionId|EncounterId|EngineAction|Admission|Authorize|PreImpact' "${observer_headers[@]}"; then
    echo "::error::A generic Core observer contract contains Bot/Engine policy or identity."
    exit 1
fi

echo "[CoreBoundary] PASS: migrated generic Map/Player/Unit/observer/SpellCaster seams contain no PartyBot policy dependency."
echo "[CoreBoundary] PASS: item-use correlation remains outside generic Spell/PlayerAI APIs."
echo "[CoreBoundary] PASS: movement correlation uses generic Core identities and passive terminal observations."
# The owning-Map snapshot bridge must read Bot spell action identity only
# from its SpellRuntimeId-keyed correlation registry, never from Core Spell fields.
if grep -nE 'GetPartyBotTrace(ActionId|EncounterId|TargetGuid)|IsPartyBotTraceEngineAction' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"; then
    echo "::error::PartyBotMapObserver must source Spell action metadata from its bridge-owned correlation registry."
    exit 1
fi

echo "[CoreBoundary] PASS: Spell terminal observations contain values only and are not Bot-trace gated."
echo "[CoreBoundary] PASS: in-flight Heal action metadata is sourced from bridge-owned SpellRuntimeId correlation."
# The old Heal-only admission interface and deferred Core Spell transaction
# have been removed. Keep this boundary closed: policy stays in owning-Map Bot
# preflight, while ordinary Core owns cast/impact/GCD/resource/threat semantics.
retired_spell_policy_pattern='PlayerSpellCastAdmission|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|OnDirectDamageSpellCastPreImpactAuthorize|m_partyBotDeferred|SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission|PartyBotSpellAdmission|CapturePartyBotDeferred|IsPartyBotDeferred|CommitPartyBotDeferred|RejectPartyBotDeferred'
retired_spell_policy_refs="$(grep -RIlE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$retired_spell_policy_refs" ]]; then
    echo "::error::Retired spell-admission/deferred transaction symbols returned to game source."
    printf '%s\n' "$retired_spell_policy_refs"
    grep -RInE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' || true
    exit 1
fi
if [[ -e "$ROOT/src/game/AI/PlayerSpellCastAdmission.h" ]]; then
    echo "::error::The retired PlayerSpellCastAdmission capability header must remain deleted."
    exit 1
fi
echo "[CoreBoundary] PASS: no PlayerSpellCastAdmission API or deferred spell transaction remains in PlayerAI, Spell or PlayerBots."

spell_cpp_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.cpp" | sort || true)"
spell_h_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.h" | sort || true)"
if [[ -n "$spell_cpp_engine_includes" || -n "$spell_h_engine_includes" ]] ||
   grep -nE 'PartyBotEngine::|PlayerBots/Engine' "$ROOT/src/game/Spells/Spell.cpp" "$ROOT/src/game/Spells/Spell.h" ||
   grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]([^">]*/)?PlayerBots/Engine/' "$ROOT/src/game/AI/PlayerAI.h" ||
   grep -nF '#include "PlayerAI.h"' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Generic Spell must not depend on PlayerAI or PartyBot Engine contracts."
    exit 1
fi
echo "[CoreBoundary] PASS: generic Spell and PlayerAI are independent of PartyBot Engine headers/contracts."

# Crowd Control no longer has a generic Spell deferred-admission or pre-impact
# authorization path. Its exact live target and reservation checks run in the
# owning Bot's CanCast/Start preflight before ordinary Core DoCastSpell.
cc_deferred_symbols='DeferCrowdControlEffectsUntilImpact|OnCrowdControlSpellCastPreImpactAuthorize|crowdControlEffectsRequested|CapturePartyBotDeferredCrowdControl|IsPartyBotDeferredCrowdControl|IsSafePartyBotDeferredCrowdControl'
if grep -nE "$cc_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Crowd Control must stay outside the generic Core deferred Spell transaction."
    exit 1
fi
echo "[CoreBoundary] PASS: Crowd Control uses ordinary Core casts with owning-Map preflight."

# The owning-Map CC preflight must retain the exact static Polymorph profile;
# the old generic Spell shape gate was moved here rather than weakened.
cc_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
for cc_profile_fact in \
    'spell->Effect[1] != SPELL_EFFECT_APPLY_AURA' \
    'spell->EffectApplyAuraName[1] != SPELL_AURA_TRANSFORM' \
    'spell->Effect[2] != SPELL_EFFECT_DISPEL_MECHANIC' \
    'spell->EffectImplicitTargetA[2] != TARGET_UNIT_ENEMY' \
    'spell->EffectRadiusIndex[2] != 0' \
    'spell->EffectChainTarget[2] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$cc_profile_fact" "$cc_preflight"; then
        echo "::error::PartyBotAI CC preflight lost a required static Polymorph profile constraint: $cc_profile_fact"
        exit 1
    fi
done
echo "[CoreBoundary] PASS: owning-Map CC preflight enforces the exact reagent-free Polymorph profile."
if grep -nE 'm_partyBotDeferred|m_deferredCastState' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::CoreCombatSimulator must validate deferred Spell behavior through runtime outcomes, not private Spell storage."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator does not inspect private deferred Spell state."

# Direct-damage DBC policy belongs to the owning-Map PartyBot preflight.
# Spell's remaining helper is limited to cast-instance and resolved-target facts.
direct_damage_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
if ! grep -qF 'IsSupportedPartyBotDirectDamageSpellProfile(spell)' "$direct_damage_preflight"; then
    echo "::error::Direct-damage DBC profile must be checked by PartyBotAI before ordinary Core dispatch."
    exit 1
fi
for direct_damage_profile_fact in \
    'spell->ScriptId != 0' \
    'spell->speed != 0.0f' \
    '!spell->IsDirectDamageSpell()' \
    'spell->IsReflectableSpell()' \
    'spell->IsAreaOfEffectSpell()' \
    'spell->CanTriggerWeaponProcs()' \
    'spell->HasDirectThreatIncreaseEffect()' \
    'spell->EquippedItemClass != -1' \
    'spell->Effect[0] != SPELL_EFFECT_SCHOOL_DAMAGE' \
    'spell->EffectImplicitTargetA[0] != TARGET_UNIT_ENEMY' \
    'spell->EffectChainTarget[0] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$direct_damage_profile_fact" "$direct_damage_preflight"; then
        echo "::error::PartyBotAI direct-damage profile lost a static SpellEntry constraint: $direct_damage_profile_fact"
        exit 1
    fi
done
# Direct-damage DBC/profile and tactical races belong exclusively to the owning-Map
# PartyBot dispatch preflight. Generic PlayerAI/Spell must not retain a second
# direct-damage admission, target-shape, context-capture or pre-impact path.
direct_damage_deferred_symbols='DeferDirectDamageEffectsUntilImpact|OnDirectDamageSpellCastPreImpactAuthorize|directDamageEffectsRequested|CapturePartyBotDeferredDirectDamageImpactContext|IsPartyBotDeferredDirectDamageImpactContextCurrent|IsSafePartyBotDeferredDirectDamageShape|PartyBotDeferredDirectDamage'
if grep -nE "$direct_damage_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Direct damage must use ordinary Core casts after owning-Map Engine preflight; legacy deferred hooks are forbidden."
    exit 1
fi
echo "[CoreBoundary] PASS: direct damage has no generic Core deferred-admission or pre-impact policy path."

# DirectDamage Start transports an Engine-produced identity/assignment receipt.
# Threat budget and action-scoped reservation are handled by PartyBotEngine before
# ExecuteCoreCommand; the action binds AddOwnership and rolls it back on rejection.
direct_damage_start_runtime_block="$(sed -n '/virtual bool StartDirectDamage(/,/virtual bool CanCastCrowdControl(/p' "$command_runtime")"
direct_damage_start_host_block="$(sed -n '/^bool PartyBotAI::StartDirectDamage(/,/^}/p' "$partybot_ai_source")"
direct_damage_start_action_block="$(sed -n '/    ActionExecutionResult ExecuteCoreCommand(/,/    static ActionExecutionResult Reject(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
direct_damage_prepare_block="$(sed -n '/    static bool PrepareGroupRaidStartIdentity(/,/    static void RejectBoundAssignment(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
direct_damage_reject_block="$(sed -n '/    static void RejectBoundAssignment(/,/    static ActionExecutionResult Reject(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
if ! grep -Fq "CoreCommandDirectDamageStartIdentity const&" <<< "$direct_damage_start_runtime_block" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const& identity" "$party_bot_ai_header" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const& identity" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const&" <<< "$direct_damage_start_action_block" ||
   ! grep -Fq "AssignmentResponsibility::AddOwnership" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "GroupRaid::CopyCurrentCompleteGroupRoster" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "GroupRaid::CopyCurrentGroupRaidObservation" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "AssignmentEventKind::BindAction" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "boundAssignment = *matchingAssignment;" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "CoreActionRejected" <<< "$direct_damage_reject_block" ||
   ! grep -Fq "authority->ApplyEvent(rejected)" <<< "$direct_damage_reject_block" ||
   ! grep -Fq "context.coordinator.InvalidateSnapshot()" <<< "$direct_damage_start_action_block" ||
   ! grep -Fq "CanCastDirectDamage(command)" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "identity.ownerBinding.value != me->GetMapBindingGeneration()" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "DoCastSpell(hostile, spell)" <<< "$direct_damage_start_host_block" ||
   grep -nE 'CoreCommandContext|context\.|snapshot\.|PartySnapshotBuilder|DecisionContext dispatchContext|AssessThreatImpactBudget|ReserveDirectDamageThreatRows|GroupRosterRegistry|GroupRaidObservationRegistry|GroupRaidAssignmentAuthorityRegistry|AssignmentEvent|BindAction' <<< "$direct_damage_start_host_block" ||
   grep -Fq "AssessThreatImpactBudget(" <<< "$direct_damage_start_host_block" ||
   grep -Fq "TryReserveThreatImpact(" <<< "$direct_damage_start_host_block" ||
   grep -Fq "ReserveDirectDamageThreatRows" "$partybot_ai_source"; then
    echo "::error::DirectDamage Start must receive an Engine-owned DTO; Engine owns threat reservations and AddOwnership bind/rejection, while the Core host keeps only live preflight and ordinary cast dispatch."
    exit 1
fi
if ! grep -Fq "AssessThreatImpactBudget(" "$engine_source" ||
   ! grep -Fq "TryReserveThreatImpact(" "$engine_source" ||
   ! grep -Fq "ReleaseThreatAction(actionId)" "$engine_source"; then
    echo "::error::PartyBotEngine must retain centralized ThreatBudget, reservation acquisition and action-failure rollback before/after DirectDamage dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: DirectDamage Start uses detached action/assignment identity; Engine owns threat budget/reservation and AddOwnership bind/rollback; owning-Map host retains live checks and ordinary Core DoCastSpell."

# No alternate Spell transaction state or opaque handles may remain.
deferred_state_refs="$(grep -RIlE 'SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$deferred_state_refs" ]]; then
    echo "::error::Deferred Spell state must be completely absent from generic Core and simulator source."
    printf '%s\n' "$deferred_state_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: no deferred Spell state/handle remains in the Core source tree."
echo "[CoreBoundary] PASS: Spell public header and implementation contain no Engine contract imports."

# Engine actions consume spell correlation through the host contract, not the concrete
# PartyBot Map observer implementation. The host performs actor/current-Map/lifetime
# validation before consulting its private SpellRuntimeId registry.
cancel_action="$ROOT/src/game/PlayerBots/Engine/CancelOwnCastAction.h"
if grep -nE 'PartyBotMapObserver\.h|CopyPartyBotSpellActionCorrelation|^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]Map\.h[">]' "$cancel_action"; then
    echo "::error::CancelOwnCastAction must use CoreActionRuntime and must not depend on the concrete Map observer registry."
    exit 1
fi
if ! grep -q 'CopySpellActionCorrelation' "$ROOT/src/game/PlayerBots/Engine/CoreCommandRuntime.h" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   ! grep -q 'GetLifetimeGeneration' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Spell correlation host adapter is missing its typed value contract or current Map/lifetime validation."
    exit 1
fi
echo "[CoreBoundary] PASS: Engine cancel action obtains SpellRuntimeId correlation through its host interface."

# The simulator host is also a CoreActionRuntime implementation. Keep it on
# the same typed, current-Map correlation contract instead of silently falling
# back to CoreActionRuntime's fail-closed default.
simulator_runtime="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if ! grep -q 'bool CopySpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'currentMap->GetLifetimeGeneration()' "$simulator_runtime"; then
    echo "::error::SimulatorCoreAdapter must resolve SpellRuntimeId correlation through the bridge and validate the current Map lifetime."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator CoreActionRuntime resolves Spell correlation through the current-Map bridge contract."

# Shaman timed-Heal fixtures must exercise ordinary Core lifecycle.
# Keep their PlayerAI probes passive; no legacy deferred-admission adapter may
# return to the F57b/F57d rank fixtures.
simulator_spell_fixtures="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
f57b_fixture="$(sed -n '/F57b ordinary Core lifecycle:/,/F57c:/p' "$simulator_spell_fixtures")"
f57d_fixture="$(sed -n '/F57d ordinary Core lifecycle:/,/F56ak:/p' "$simulator_spell_fixtures")"
for fixture_name in F57b F57d; do
    fixture_body="$f57b_fixture"
    if [[ "$fixture_name" == "F57d" ]]; then
        fixture_body="$f57d_fixture"
    fi
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$fixture_body"; then
        echo "::error::$fixture_name must prove ordinary Core cast/interrupt lifecycle without the deferred-admission transaction."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: Shaman LHW rank fixtures use passive Core lifecycle observation, not deferred admission."

# The deleted-target projectile fixture needs a deterministic live-target control.
f54g_deleted_fixture="$(sed -n '/F54g deleted-target boundary:/,/F54n:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54g_deleted_fixture" ]] ||
   ! grep -q 'SPELL_ATTR_EX3_ALWAYS_HIT' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedAlwaysHitApplied' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedSavedRootAttributesEx3' <<< "$f54g_deleted_fixture"; then
    echo "::error::F54g deleted-target fixture must force the live control projectile to hit and restore the shared SpellEntry flags."
    exit 1
fi
echo "[CoreBoundary] PASS: F54g delayed-projectile control hit is deterministic and restores the DBC SpellEntry."

f54q_fixture="$(sed -n '/F54q: exercise ordinary Core timed-cast interruption/,/F54r:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54q_fixture" ]] ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls' <<< "$f54q_fixture" ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54q_fixture" ||
   ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$f54q_fixture" ||
   ! grep -q 'gcdCommittedAtPrepare' <<< "$f54q_fixture" ||
   ! grep -q 'gcdResetOnInterrupt' <<< "$f54q_fixture"; then
    echo "::error::F54q must use a passive lifecycle probe and ordinary Core timed-cast interruption, not deferred admission."
    exit 1
fi
echo "[CoreBoundary] PASS: F54q interruption uses ordinary Core timed-cast lifecycle without admission policy."

# Direct-Heal target relation belongs to the owning-Map Bot preflight.
# For a caster-target spell, a different injured member of the same Group must
# be rejected before an ordinary Core Spell is dispatched.
f54n_fixture="$(sed -n '/F54n: the first whole-action Complete case is Desperate Prayer/,/F54o:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54n_fixture" ]] ||
   ! grep -q 'f54nWrongRecipientRejected' <<< "$f54n_fixture" ||
   ! grep -q 'f54nOtherGroupRecipientGuid' <<< "$f54n_fixture" ||
   ! grep -q 'tank->GetGroup() == group.get()' <<< "$f54n_fixture" ||
   ! grep -q 'f54nSnapshot->FindMember(f54nOtherGroupRecipientGuid)' <<< "$f54n_fixture" ||
   ! grep -q 'f54nHealerAI->CanCastDirectHeal(' <<< "$f54n_fixture"; then
    echo "::error::F54n must prove the owning-Map Bot preflight rejects a non-caster same-Group target before Core dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: caster-target Heal recipient policy is enforced by owning-Map Bot preflight before Core dispatch."

# F56an recipient policy must run in the owning-Map Bot preflight, before Core dispatch.
# Anchor both markers to their standalone comments; the diagnostic log line
# repeats the start text and must not open a second sed range through the file tail.
f56an_fixture="$(sed -n '/^[[:space:]]*\/\/ F56an owning-Map Priest Bot direct-Heal preflight:$/,/^[[:space:]]*\/\/ F56ao:/p' "$simulator_spell_fixtures")"
if [[ -z "$f56an_fixture" ]] ||
   ! grep -q 'PartyBotAI' <<< "$f56an_fixture" ||
   ! grep -q 'CanCastDirectHeal' <<< "$f56an_fixture" ||
   ! grep -q 'EstimateSupportedInstantDirectHealThreat' <<< "$f56an_fixture" ||
   ! grep -q 'f56anCastTimeEstimateUnknown' <<< "$f56an_fixture" ||
   ! grep -q 'f56anNoCoreDispatch' <<< "$f56an_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|->CastSpell[[:space:]]*\(|DoCastSpell[[:space:]]*\(|StartDirectHeal[[:space:]]*\(' <<< "$f56an_fixture"; then
    echo "::error::F56an must use owning-Map PartyBotAI preflight, keep cast-time Heal estimation Unknown and dispatch no Core spell."
    exit 1
fi
echo "[CoreBoundary] PASS: F56an Group-recipient policy is checked by PartyBotAI before any Core spell dispatch."

# F54u cross-Map recipient lifecycle must use ordinary Core cast semantics.
# Preserve the real Map transfer and same-Group membership while forbidding
# the old admission adapter and its pre-impact policy callbacks.
f54u_fixture="$(sed -n '/F54u: an ordinary Core cast must lose an explicit recipient/,/^[[:space:]]*f54uPassed =/p' "$simulator_spell_fixtures")"
if [[ -z "$f54u_fixture" ]] ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNoAdmissionCapability' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNativeFailed' <<< "$f54u_fixture" ||
   ! grep -q 'f54uGcdRetainedAfterFailure' <<< "$f54u_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|destinationAdapter|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|f54uAdapter' <<< "$f54u_fixture"; then
    echo "::error::F54u must exercise ordinary Core cross-Map target-loss lifecycle with no deferred-admission adapter."
    exit 1
fi
echo "[CoreBoundary] PASS: F54u cross-Map target-loss fixture uses passive ordinary-Core lifecycle observation, not admission policy."

# F55b–F55d now use ordinary Core Spell semantics with passive value observers.
# The old Group/hostile-snapshot denial adapter must not return to these fixtures.
f55b_fixture="$(sed -n '/^[[:space:]]*\/\/ F55b: remove the caster from its real five-member Group/,/^[[:space:]]*\/\/ F55c: add a third live hostile reference/p' "$simulator_spell_fixtures")"
f55c_fixture="$(sed -n '/^[[:space:]]*\/\/ F55c: add a third live hostile reference/,/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/p' "$simulator_spell_fixtures")"
f55d_fixture="$(sed -n '/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/,/^[[:space:]]*\/\/ F54q: exercise ordinary Core timed-cast interruption/p' "$simulator_spell_fixtures")"
for fixture_name in F55b F55c F55d; do
    fixture_body="$f55b_fixture"
    case "$fixture_name" in
        F55c) fixture_body="$f55c_fixture" ;;
        F55d) fixture_body="$f55d_fixture" ;;
    esac
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmission|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|authorizeSkipped|terminalFailed|noEffects' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'CastSpell(healer, f54nDesperatePrayer, false)' <<< "$fixture_body" ||
       ! grep -q 'countPendingSpellEvent' <<< "$fixture_body" ||
       ! grep -qE 'terminalSucceeded|terminalSuccess' <<< "$fixture_body"; then
        echo "::error::$fixture_name must use ordinary Core Player::CastSpell and passive lifecycle observation; deferred admission/rejection assertions are forbidden."
        exit 1
    fi
done
if ! grep -q 'RemoveMember(f55bCasterGuid, GROUP_LEAVE)' <<< "$f55b_fixture" ||
   ! grep -q 'f55cLateReferenceAdded' <<< "$f55c_fixture" ||
   ! grep -q 'f55cThreatFanoutMatches' <<< "$f55c_fixture" ||
   ! grep -q 'f55dMutationApplied' <<< "$f55d_fixture" ||
   ! grep -q 'f55dThreatFanoutMatches' <<< "$f55d_fixture" ||
   ! grep -q 'f55eStableSnapshotAccepted' <<< "$f55d_fixture"; then
    echo "::error::F55b–F55d ordinary-Core Group/hostile-reference mutation and impact assertions are incomplete."
    exit 1
fi
echo "[CoreBoundary] PASS: F55b–F55d use passive ordinary-Core Heal lifecycle and no deferred admission adapter."

# The simulator must use the same passive ordinary-Core lifecycle as production.
if grep -nE 'dynamic_cast<.*Admission|std::is_base_of<.*Admission' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Simulator fixtures must not probe the retired admission capability."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator spell lifecycle probes are passive and use ordinary Core commands."

echo "[CoreBoundary] Scope is intentionally partial; remaining generic Core touchpoints stay gated by CORE-BOUNDARY-AUDIT.md."


# Compile and execute passive MapRuntimeObserver contract tests.
observer_test_dir="$(mktemp -d)"
trap 'rm -rf "$observer_test_dir"' EXIT
"${CXX:-c++}" -std=c++14 -pthread -I"$ROOT/src/game" \
    "$ROOT/src/game/AI/tests/PlayerDamageObserverTests.cpp" \
    "$ROOT/src/game/AI/PlayerDamageObserver.cpp" \
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp" \
    -o "$observer_test_dir/player-observer-contract-tests"
"$observer_test_dir/player-observer-contract-tests"

stop_point_action="$ROOT/src/game/PlayerBots/Engine/StopPointMovementAction.h"
stop_point_dto="$(sed -n '/^struct CoreCommandPointMovementIdentity/,/^};/p' "$decision_context")"
stop_point_getter="$(sed -n '/CoreCommandPointMovementIdentity GetCoreCommandPointMovementIdentity()/,/^    }/p' "$decision_context")"
production_stop_point_block="$(sed -n '/bool PartyBotAI::OwnsPointMovementRequest(/,/void PartyBotAI::OnPointMovementFinished(/p' "$partybot_ai_source")"
runtime_stop_point_block="$(sed -n '/virtual CoreCommandResult InspectStopPointMovement(/,/A direct MainTank-assist intent/p' "$command_runtime")"
stop_point_fixture_contexts="$(
    sed -n '/DecisionContext stopPointBridgeContext(/,/ActionId const moveToStopActionA/p' "$core_combat_simulator_source"
    sed -n '/DecisionContext stopPointContextA(/,/DecisionReport stopPointReportA/p' "$core_combat_simulator_source"
    sed -n '/DecisionContext legacyPointContext(/,/DecisionReport legacyPointReport/p' "$core_combat_simulator_source"
    sed -n '/DecisionContext stopPointContextC(/,/DecisionReport stopPointReportC/p' "$core_combat_simulator_source"
)"
if ! grep -Fq "OwnsPointMovementRequest(" "$command_runtime" ||
   ! grep -Fq "InspectStopPointMovement(" "$command_runtime" ||
   ! grep -Fq "StartStopPointMovement(" "$command_runtime" ||
   ! grep -Fq "CoreCommandPointMovementIdentity const&" "$command_runtime" ||
   ! grep -Fq "PartyBotEngine::CoreCommandPointMovementIdentity const& identity" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandActorIdentity actor;" <<<"$stop_point_dto" ||
   ! grep -Fq "std::uint64_t requestIdentity = 0;" <<<"$stop_point_dto" ||
   ! grep -Fq "std::uint32_t pointId = 0;" <<<"$stop_point_dto" ||
   ! grep -Fq "std::uint64_t encounterId = 0;" <<<"$stop_point_dto" ||
   ! grep -Fq "identity.encounterId = encounter.encounterId;" <<<"$stop_point_getter" ||
   ! grep -Fq "identity.encounterActive = encounter.active;" <<<"$stop_point_getter" ||
   ! grep -Fq "GetCoreCommandPointMovementIdentity()" "$stop_point_action" ||
   grep -nE 'CoreCommandContext|GetCoreCommandContext' "$stop_point_action" ||
   grep -nE 'CoreCommandContext|context\.|CoreCommandCoordinator' <<<"$production_stop_point_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$runtime_stop_point_block" ||
   ! grep -Fq "PartyBotEngine::GetPartyCoordinatorEncounterView(" <<<"$production_stop_point_block" ||
   ! grep -Fq "encounter.encounterId != identity.encounterId" <<<"$production_stop_point_block" ||
   ! grep -Fq "encounter.groupId != m_partyCoordinatorGroupId" <<<"$production_stop_point_block" ||
   ! grep -Fq "encounter.mapId != identity.encounterMapId" <<<"$production_stop_point_block" ||
   ! grep -Fq "encounter.instanceId != identity.encounterInstanceId" <<<"$production_stop_point_block" ||
   grep -Fq "m_partyCoordinator->GetEncounterId()" <<<"$production_stop_point_block" ||
   ! grep -Fq "GetLifetimeGeneration()" <<<"$production_stop_point_block" ||
   ! grep -Fq "GetMapBindingGeneration()" <<<"$production_stop_point_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$production_stop_point_block" ||
   ! grep -Fq "GetRuntimeRequestIdentity()" <<<"$production_stop_point_block" ||
   ! grep -Fq "TestStopPointMovementActionUsesResolverFreeCommand" "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp" ||
   [[ "$(grep -Fc '&engineActionAI, nullptr, &engineActionAI);' <<<"$stop_point_fixture_contexts")" -ne 4 ]] ||
   grep -Fq '&engineActionAI, nullptr, &engineActionAI, &engineActionAI);' <<<"$stop_point_fixture_contexts"; then
    echo "::error::StopPointMovement must send a detached actor/request/encounter identity; the owning-Map host must retain request lifetime/binding checks and exact native generator expiry."
    exit 1
fi
echo "[CoreBoundary] PASS: StopPointMovement uses detached request/encounter identity; the host retains live request, binding, Map lifetime and native expiry validation."

stop_chase_action="$ROOT/src/game/PlayerBots/Engine/StopChaseAction.h"
runtime_stop_chase_block="$(sed -n '/virtual CoreCommandResult InspectStopChase(/,/virtual CoreCommandResult InspectStopStaleChase(/p' "$command_runtime")"
production_stop_chase_block="$(sed -n '/PartyBotAI::InspectStopChase(/,/PartyBotAI::InspectStopStaleChase(/p' "$partybot_ai_source")"
simulator_stop_chase_block="$(sed -n '/CoreCommandResult InspectStopChase(/,/CoreCommandResult InspectStopStaleChase(/p' "$core_combat_simulator_source")"
stop_chase_fixture="$(sed -n '/bool RunEngineCoreStopChaseSmokeTest(Map& map)/,/bool RunEngineCoreMoveDistanceSmokeTest(Map& map)/p' "$core_combat_simulator_source")"
if ! grep -Fq "InspectStopChase(" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid) const" <<<"$runtime_stop_chase_block" ||
   ! grep -Fq "StartStopChase(" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid)" <<<"$runtime_stop_chase_block" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_source" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$simulator_stop_chase_block" ||
   grep -Fq "CoreCommandContext" <<<"$production_stop_chase_block" ||
   grep -Fq "context." <<<"$production_stop_chase_block" ||
   grep -Fq "CoreCommandContext" <<<"$simulator_stop_chase_block" ||
   grep -Fq "context." <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$production_stop_chase_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$production_stop_chase_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "InspectStopChase" "$partybot_ai_header" ||
   ! grep -Fq "StartStopChase" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectStopChase" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartStopChase" "$partybot_ai_source" ||
   ! grep -Fq "InspectStopChase(" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "StartStopChase(" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$production_stop_chase_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "GetThreatManager()" <<<"$production_stop_chase_block" ||
   ! grep -Fq "GetAttackers()" <<<"$production_stop_chase_block" ||
   ! grep -Fq "UNIT_STATE_MELEE_ATTACKING" <<<"$production_stop_chase_block" ||
   ! grep -Fq "CHASE_MOTION_TYPE" <<<"$simulator_stop_chase_block" ||
   [[ "$(grep -Fc '&actionRuntime, nullptr, &actionRuntime)' <<<"$stop_chase_fixture")" -ne 4 ]] ||
   ! grep -Fq '"[PartyBotSimulator] StopChaseAction: registered=%u selected=%u followStackedBefore=%u stopped=%u followDropped=%u statePreserved=%u staleRejected=%u pointRejected=%u pointRestored=%u victimRaceRejected=%u cleanup=%u."' <<<"$stop_chase_fixture" ||
   grep -Fq '&actionRuntime, nullptr, &actionRuntime, &actionRuntime)' <<<"$stop_chase_fixture" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|MotionMaster|MovementGenerator|ChaseMovementGenerator|FollowMovementGenerator|MovementExpired|GetMotionMaster|AttackStop|CombatStop|GetVictim|GetTargetGuid|GetThreatManager|#include "[^"]*(Player|Unit|Map|Spell|Creature)[.]h"' "$stop_chase_action"; then
    echo "::error::StopChaseAction must be a resolver-free GUID command; owning-Map hosts own Chase/Follow stack inspection, native expiry and full combat/threat/spell state-preservation checks."
    exit 1
fi
echo "[CoreBoundary] PASS: StopChaseAction is resolver-free; production and simulator hosts preserve Chase/Follow expiry semantics and reject unrelated/stale movement."

for stop_chase_source_required in \
    "registered=1" "selected=1" "followStackedBefore=1" "stopped=1" \
    "followDropped=1" "statePreserved=1" "staleRejected=1" \
    "pointRejected=1" "pointRestored=1" "victimRaceRejected=1" "cleanup=1"; do
    if ! grep -Fq "\"$stop_chase_source_required\"" "$simulator_runner"; then
        echo "::error::Trusted simulator runner is missing StopChase field assertion $stop_chase_source_required."
        exit 1
    fi
done


for stop_chase_required in \
    "[PartyBotSimulator] StopChaseAction:" "followStackedBefore=1" \
    "followDropped=1" "statePreserved=1" "staleRejected=1" \
    "pointRejected=1" "pointRestored=1" "victimRaceRejected=1" \
    "cleanup=1"; do
    if ! grep -Fq "$stop_chase_required" "$simulator_runner"; then
        echo "::error::Trusted simulator runner is missing StopChase fixture assertion $stop_chase_required."
        exit 1
    fi
done

stop_stale_chase_action="$ROOT/src/game/PlayerBots/Engine/StopStaleChaseAction.h"
stop_stale_chase_pure_test="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
production_stop_stale_chase_block="$(sed -n '/PartyBotAI::InspectStopStaleChase(/,/PartyBotAI::InspectStopFollowing(/p' "$partybot_ai_source")"
simulator_stop_stale_chase_block="$(sed -n '/CoreCommandResult InspectStopStaleChase(/,/CoreCommandResult InspectStopFollowing(/p' "$core_combat_simulator_source")"
stop_stale_chase_fixture="$(sed -n '/bool RunEngineCoreStopStaleChaseActionSmokeTest(Map& map)/,/bool RunEngineCoreStopChaseSmokeTest(Map& map)/p' "$core_combat_simulator_source")"
stop_stale_chase_pure_test_block="$(sed -n '/void TestStopStaleChaseActionUsesResolverFreeCommand()/,/void TestStopPointMovementActionUsesResolverFreeCommand()/p' "$stop_stale_chase_pure_test")"
if ! grep -Fq "InspectStopStaleChase" "$command_runtime" ||
   ! grep -Fq "StartStopStaleChase" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid, Guid) const" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid, Guid)" "$command_runtime" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity, Guid expectedVictimGuid" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "expectedStaleChaseGuid" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "expectedStaleChaseGuid" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "liveVictimGuid != expectedVictimGuid" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "liveVictimGuid != expectedVictimGuid" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "GetThreatManager()" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "GetAttackers()" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "UNIT_STATE_MELEE_ATTACKING" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "observedStopStaleChaseVictimGuid == bot.victimGuid" <<<"$stop_stale_chase_pure_test_block" ||
   ! grep -Fq "observedStopStaleChaseBotMapId == bot.mapId" <<<"$stop_stale_chase_pure_test_block" ||
   ! grep -Fq "observedStopStaleChaseBotInstanceId == bot.instanceId" <<<"$stop_stale_chase_pure_test_block" ||
   ! grep -Fq "observedStopStaleChaseOnline == bot.online" <<<"$stop_stale_chase_pure_test_block" ||
   ! grep -Fq "observedStopStaleChaseAlive == bot.alive" <<<"$stop_stale_chase_pure_test_block" ||
   [[ "$(grep -Fc '&actionRuntime);' <<<"$stop_stale_chase_fixture")" -ne 4 ]] ||
   grep -Fq '&actionRuntime, &actionRuntime);' <<<"$stop_stale_chase_fixture" ||
   grep -nE 'CoreCommandContext|GetCoreCommandContext|CoreActionResolver|CoreActionResolution|MotionMaster|MovementGenerator|ChaseMovementGenerator|FollowMovementGenerator|MovementExpired|GetMotionMaster|AttackStop|CombatStop|GetVictim|GetTargetGuid|GetThreatManager|#include "[^"]*(Player|Unit|Map|Spell|Creature)[.]h"' "$stop_stale_chase_action"; then
    echo "::error::StopStaleChaseAction must carry detached actor identity plus expected victim/stale-Chase GUIDs; production and simulator hosts must revalidate both live targets, identity, and movement/combat postconditions."
    exit 1
fi
echo "[CoreBoundary] PASS: StopStaleChaseAction uses detached actor identity plus two snapshot GUIDs; owning-Map hosts preserve the live victim while expiring only the stale Chase."

chase_target_action="$ROOT/src/game/PlayerBots/Engine/ChaseTargetAction.h"
engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
production_chase_target_block="$(sed -n '/PartyBotAI::InspectChaseTarget(/,/PartyBotAI::InspectStopChase(/p' "$partybot_ai_source")"
simulator_chase_target_block="$(sed -n '/CoreCommandResult InspectChaseTarget(/,/CoreCommandResult InspectStopChase(/p' "$core_combat_simulator_source")"
chase_target_fixture="$(sed -n '/bool RunEngineCoreChaseTargetSmokeTest(Map& map)/,/bool RunEngineCoreStopStaleChaseActionSmokeTest(Map& map)/p' "$core_combat_simulator_source")"
chase_target_pure_test="$(sed -n '/void TestChaseTargetActionUsesResolverFreeCommand()/,/void TestStopChaseActionUsesResolverFreeCommand()/p' "$engine_tests")"
if ! grep -Fq "InspectChaseTarget" "$command_runtime" ||
   ! grep -Fq "StartChaseTarget" "$command_runtime" ||
   ! grep -Fq "InspectChaseTarget" "$partybot_ai_header" ||
   ! grep -Fq "StartChaseTarget" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectChaseTarget" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartChaseTarget" "$partybot_ai_source" ||
   ! grep -Fq "InspectChaseTarget(" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "StartChaseTarget(" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "MoveChase(target, chaseDistance, chaseAngle)" <<<"$production_chase_target_block" ||
   ! grep -Fq "MoveChase(target, chaseDistance, chaseAngle)" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "CHASE_MOTION_TYPE" <<<"$production_chase_target_block" ||
   ! grep -Fq "CHASE_MOTION_TYPE" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "CanReachWithMeleeAutoAttack(target)" <<<"$production_chase_target_block" ||
   ! grep -Fq "CanReachWithMeleeAutoAttack(target)" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "chase_target_follow_target_stale" <<<"$production_chase_target_block" ||
   ! grep -Fq "chase_target_follow_target_stale" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "UNIT_STATE_CAN_NOT_MOVE" <<<"$production_chase_target_block" ||
   ! grep -Fq "UNIT_STATE_CAN_NOT_MOVE" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "GetCurrentSpell" <<<"$production_chase_target_block" ||
   ! grep -Fq "GetCurrentSpell" <<<"$simulator_chase_target_block" ||
   [[ "$(grep -Fc '&actionRuntime);' <<<"$chase_target_fixture")" -lt 7 ]] ||
   grep -Fq '&actionRuntime, &actionRuntime);' <<<"$chase_target_fixture" ||
   ! grep -Fq "TestChaseTargetActionUsesResolverFreeCommand();" "$engine_tests" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|ResolveUnitContext|MotionMaster|MovementGenerator|ChaseMovementGenerator|FollowMovementGenerator|MoveChase|GetMotionMaster|CanAttack|GetVictim|GetMap|GetCurrentSpell|HasUnitState|#include "[^"]*(Player|Unit|Map|Spell|Creature)[.]h"' "$chase_target_action"; then
    echo "::error::ChaseTargetAction must be a resolver-free GUID/scalar command; production and simulator owning-Map hosts must preserve Chase/Follow, melee reach, movement and cast safety."
    exit 1
fi
echo "[CoreBoundary] PASS: ChaseTargetAction is resolver-free; owning-Map hosts own live preflight and native MoveChase, with regressions for Follow, reachability, movement and cast safety."

echo "[CoreBoundary] PASS: passive observer contract tests"


move_distance_action="$ROOT/src/game/PlayerBots/Engine/MoveDistanceAction.h"
move_distance_production_block="$(sed -n '/PartyBotAI::InspectMoveDistance(/,/PartyBotAI::InspectChaseTarget(/p' "$partybot_ai_source")"
move_distance_simulator_block="$(sed -n '/CoreCommandResult InspectMoveDistance(/,/CoreCommandResult InspectChaseTarget(/p' "$core_combat_simulator_source")"
move_distance_fixture="$(sed -n '/bool RunEngineCoreMoveDistanceSmokeTest(Map& map)/,/bool RunEngineCoreDpsAssistSmokeTest(Map& map)/p' "$core_combat_simulator_source")"
move_distance_pure_test="$(sed -n '/void TestMoveDistanceActionUsesResolverFreeCommand()/,/void TestChaseTargetActionUsesResolverFreeCommand()/p' "$engine_tests")"
if ! grep -Fq "InspectMoveDistance" "$command_runtime" ||
   ! grep -Fq "StartMoveDistance" "$command_runtime" ||
   ! grep -Fq "InspectMoveDistance" "$partybot_ai_header" ||
   ! grep -Fq "StartMoveDistance" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectMoveDistance" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartMoveDistance" "$partybot_ai_source" ||
   ! grep -Fq "InspectMoveDistance(" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "StartMoveDistance(" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "MoveDistance(target, distance)" <<<"$move_distance_production_block" ||
   ! grep -Fq "MoveDistance(target, distance)" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "DISTANCING_MOTION_TYPE" <<<"$move_distance_production_block" ||
   ! grep -Fq "DISTANCING_MOTION_TYPE" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "preservedMovementRemains" <<<"$move_distance_production_block" ||
   ! grep -Fq "preservedMovementRemains" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "move_distance_follow_target_stale" <<<"$move_distance_production_block" ||
   ! grep -Fq "move_distance_follow_target_stale" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "move_distance_chase_does_not_match_current_victim" <<<"$move_distance_production_block" ||
   ! grep -Fq "move_distance_chase_does_not_match_current_victim" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "GetCurrentSpell" <<<"$move_distance_production_block" ||
   ! grep -Fq "GetCurrentSpell" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "move_distance_actor_position_invalid" <<<"$move_distance_production_block" ||
   ! grep -Fq "move_distance_actor_position_invalid" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "MaNGOS::IsValidMapCoord" <<<"$move_distance_production_block" ||
   ! grep -Fq "MaNGOS::IsValidMapCoord" <<<"$move_distance_simulator_block" ||
   [[ "$(grep -Fc '&actionRuntime);' <<<"$move_distance_fixture")" -ne 4 ]] ||
   grep -Fq '&actionRuntime, &actionRuntime);' <<<"$move_distance_fixture" ||
   ! grep -Fq "TestMoveDistanceActionUsesResolverFreeCommand();" "$engine_tests" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|ResolveUnitContext|MotionMaster|MovementGenerator|ChaseMovementGenerator|FollowMovementGenerator|(^|[^[:alnum:]_])MoveDistance[[:space:]]*\(|GetMotionMaster|CanAttack|GetVictim|GetMap|GetCurrentSpell|HasUnitState|IsValidMapCoord|#include "[^"]*(Player|Unit|Map|Spell|Creature)[.]h"' "$move_distance_action"; then
    echo "::error::MoveDistanceAction must be a resolver-free GUID/distance command; owning-Map hosts must preserve native Distancing stacking, exact underlying-generator restore and movement safety."
    exit 1
fi
echo "[CoreBoundary] PASS: MoveDistanceAction is resolver-free; owning-Map hosts own geometry and native MoveDistance, preserving the exact underlying Chase/Follow generator."


move_point_action="$ROOT/src/game/PlayerBots/Engine/MovePointAction.h"
move_point_dto="$(sed -n '/^struct CoreCommandMovePointIdentity/,/^};/p' "$decision_context")"
move_point_getter="$(sed -n '/CoreCommandMovePointIdentity GetCoreCommandMovePointIdentity(/,/^    }/p' "$decision_context")"
move_point_runtime_block="$(sed -n '/virtual bool BindPointMovementRequest(/,/virtual CoreCommandResult InspectStopPointMovement(/p' "$command_runtime")"
move_point_host_decl_block="$(sed -n '/bool BindPointMovementRequest(/,/CoreCommandResult InspectStopPointMovement(/p' "$partybot_ai_header")"
move_point_bind_block="$(sed -n '/bool PartyBotAI::BindPointMovementRequest(/,/void PartyBotAI::ClearPendingPointMovementRequest(/p' "$partybot_ai_source")"
move_point_production_block="$(sed -n '/PartyBotAI::InspectMovePoint(/,/PartyBotEngine::CoreCommandResult PartyBotAI::InspectMoveDistance(/p' "$partybot_ai_source")"
move_point_start_block="$(sed -n '/PartyBotAI::StartMovePoint(/,/PartyBotEngine::CoreCommandResult PartyBotAI::InspectMoveDistance(/p' "$partybot_ai_source")"
move_point_terminal_block="$(sed -n '/void PartyBotAI::OnPointMovementFinished(/,/void PartyBotAI::OnEngineActionEvent(/p' "$partybot_ai_source")"
move_point_sim_fixture="$(sed -n '/bool const movementTerminalListenerRegistered =/,/\/\/ F43: cancellation is bound to the exact Engine-owned point movement/p' "$core_combat_simulator_source")"
move_point_pure_test="$(sed -n '/void TestMovePointActionUsesResolverFreeCommand()/,/void TestMoveDistanceActionUsesResolverFreeCommand()/p' "$engine_tests")"
move_point_sim_bind_block="$(sed -n '/bool StartSimulatorTrackedPointMovement(/,/class SimulatorStopPointMovementTrigger/p' "$core_combat_simulator_source")"
move_point_sim_stop_trigger_block="$(sed -n '/class SimulatorStopPointMovementTrigger/,/class SimulatorSelectHostileTargetTrigger/p' "$core_combat_simulator_source")"
move_point_sim_player_block="$(sed -n '/class SimulatorCorePlayerPointMoveAction/,/class SimulatorCorePlayerHealAction/p' "$core_combat_simulator_source")"
cancel_point_runtime_block="$(sed -n '/virtual void CancelPointMovementRequest(/,/virtual bool OwnsPointMovementRequest(/p' "$command_runtime")"
cancel_point_host_decl_block="$(sed -n '/void CancelPointMovementRequest(/,/bool OwnsPointMovementRequest(/p' "$partybot_ai_header")"
cancel_point_host_impl_block="$(sed -n '/void PartyBotAI::CancelPointMovementRequest(/,/bool PartyBotAI::OwnsPointMovementRequest(/p' "$partybot_ai_source")"
if ! grep -Fq "virtual void CancelPointMovementRequest(std::uint64_t)" <<<"$cancel_point_runtime_block" ||
   grep -Fq "CoreCommandContext" <<<"$cancel_point_runtime_block" ||
   ! grep -Fq "void CancelPointMovementRequest(std::uint64_t requestIdentity) final;" <<<"$cancel_point_host_decl_block" ||
   grep -Fq "CoreCommandContext" <<<"$cancel_point_host_decl_block" ||
   ! grep -Fq "m_pendingPointMovementRequests.erase(requestIdentity)" <<<"$cancel_point_host_impl_block" ||
   grep -Fq "CoreCommandContext" <<<"$cancel_point_host_impl_block" ||
   [[ "$(grep -oF 'CancelPointMovementRequest(requestIdentity)' <<<"$move_point_start_block" | wc -l | tr -d ' ')" != "2" ]] ||
   grep -Fq "CancelPointMovementRequest(context" "$core_combat_simulator_source" ||
   [[ "$(grep -oF 'CancelPointMovementRequest(requestIdentity)' "$core_combat_simulator_source" | wc -l | tr -d ' ')" != "2" ]] ||
   ! grep -Fq "InspectMovePoint" "$command_runtime" ||
   ! grep -Fq "StartMovePoint" "$command_runtime" ||
   ! grep -Fq "CoreCommandMovePointIdentity const&" <<<"$move_point_runtime_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$move_point_runtime_block" ||
   ! grep -Fq "InspectMovePoint" "$partybot_ai_header" ||
   ! grep -Fq "StartMovePoint" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectMovePoint" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartMovePoint" "$partybot_ai_source" ||
   ! grep -Fq "CoreCommandMovePointIdentity const&" <<<"$move_point_host_decl_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$move_point_host_decl_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$move_point_bind_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$move_point_production_block" ||
   grep -nE 'CoreCommandContext|GetCoreCommandContext' "$move_point_action" ||
   ! grep -Fq "GenerateMovementRequestIdentity" <<<"$move_point_start_block" ||
   ! grep -Fq "BindPointMovementRequest" <<<"$move_point_start_block" ||
   ! grep -Fq "MovePointWithObservation" <<<"$move_point_start_block" ||
   ! grep -Fq "GetRuntimeRequestIdentity" <<<"$move_point_start_block" ||
   ! grep -Fq "GetPointId" <<<"$move_point_start_block" ||
   ! grep -Fq "CancelPointMovementRequest" <<<"$move_point_start_block" ||
   ! grep -Fq "struct CoreCommandMovePointIdentity" <<<"$move_point_dto" ||
   ! grep -Fq "CoreCommandActorIdentity actor;" <<<"$move_point_dto" ||
   ! grep -Fq "ActionId actionId = 0;" <<<"$move_point_dto" ||
   ! grep -Fq "std::uint32_t pointId = 0;" <<<"$move_point_dto" ||
   ! grep -Fq "std::uint64_t encounterId = 0;" <<<"$move_point_dto" ||
   ! grep -Fq "float destinationX = 0.0f;" <<<"$move_point_dto" ||
   ! grep -Fq "identity.actor = GetCoreCommandActorIdentity();" <<<"$move_point_getter" ||
   ! grep -Fq "identity.encounterId = encounter.encounterId;" <<<"$move_point_getter" ||
   ! grep -Fq "identity.encounterActive = encounter.active;" <<<"$move_point_getter" ||
   ! grep -Fq "GetCoreCommandMovePointIdentity(" "$move_point_action" ||
   ! grep -Fq "m_activeEngineActionId != identity.actionId" <<<"$move_point_production_block" ||
   ! grep -Fq "m_activeEngineActionEncounterId != identity.encounterId" <<<"$move_point_production_block" ||
   ! grep -Fq "m_activeEngineActionTargetGuid != 0" <<<"$move_point_production_block" ||
   ! grep -Fq "MaNGOS::IsValidMapCoord(identity.destinationX, identity.destinationY, identity.destinationZ)" <<<"$move_point_production_block" ||
   ! grep -Fq "PartyBotEngine::GetPartyCoordinatorEncounterView(" <<<"$move_point_production_block" ||
   ! grep -Fq "encounter.encounterId != identity.encounterId" <<<"$move_point_production_block" ||
   ! grep -Fq "encounter.groupId != m_partyCoordinatorGroupId" <<<"$move_point_production_block" ||
   grep -Fq "m_partyCoordinator->HasActiveEncounter()" <<<"$move_point_production_block" ||
   grep -Fq "m_partyCoordinator->GetEncounterId()" <<<"$move_point_production_block" ||
   ! grep -Fq "encounter.mapId != identity.encounterMapId" <<<"$move_point_production_block" ||
   ! grep -Fq "encounter.instanceId != identity.encounterInstanceId" <<<"$move_point_production_block" ||
   ! grep -Fq "PartyBotEngine::GetPartyCoordinatorEncounterView(" <<<"$move_point_bind_block" ||
   ! grep -Fq "encounter.encounterId != identity.encounterId" <<<"$move_point_bind_block" ||
   ! grep -Fq "encounter.groupId != m_partyCoordinatorGroupId" <<<"$move_point_bind_block" ||
   grep -Fq "m_partyCoordinator->HasActiveEncounter()" <<<"$move_point_bind_block" ||
   grep -Fq "m_partyCoordinator->GetEncounterId()" <<<"$move_point_bind_block" ||
   ! grep -Fq "encounter.mapId != identity.encounterMapId" <<<"$move_point_bind_block" ||
   ! grep -Fq "encounter.instanceId != identity.encounterInstanceId" <<<"$move_point_bind_block" ||
   ! grep -Fq "(m_activeEngineActionTargetGuid &&" <<<"$move_point_bind_block" ||
   ! grep -Fq "m_activeEngineActionTargetGuid != actorIdentity.guid" <<<"$move_point_bind_block" ||
   ! grep -Fq "map->GetLifetimeGeneration()" <<<"$move_point_bind_block" ||
   ! grep -Fq "GetMapBindingGeneration()" <<<"$move_point_bind_block" ||
   ! grep -Fq "ownerBindingGeneration" <<<"$move_point_terminal_block" ||
   ! grep -Fq "mapLifetimeGeneration" <<<"$move_point_terminal_block" ||
   ! grep -Fq "NotifyPointMovementTerminal(event)" <<<"$move_point_terminal_block" ||
   ! grep -Fq "outOfBoundsReport" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "move_point_live_actor_or_destination_invalid" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "outOfBoundsNoSideEffect" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "AddPointMovementTerminalListener" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "movePointReached" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "movePointActionId" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "TestMovePointActionUsesResolverFreeCommand();" "$engine_tests" ||
   ! grep -Fq "observedMovePointIdentity.actor.guid == bot.guid" <<<"$move_point_pure_test" ||
   ! grep -Fq "observedMovePointIdentity.actor.mapId == snapshot.mapId" <<<"$move_point_pure_test" ||
   ! grep -Fq "observedMovePointIdentity.encounterId == 0u" <<<"$move_point_pure_test" ||
   ! grep -Fq "!runtime.observedMovePointIdentity.encounterActive" <<<"$move_point_pure_test" ||
   ! grep -Fq "GetCoreCommandMovePointIdentity(" <<<"$move_point_sim_bind_block" ||
   ! grep -Fq "BindPointMovementRequest(" <<<"$move_point_sim_bind_block" ||
   ! grep -Fq "movePointIdentity, requestIdentity" <<<"$move_point_sim_bind_block" ||
   ! grep -Fq "GetCoreCommandPointMovementIdentity()" <<<"$move_point_sim_stop_trigger_block" ||
   ! grep -Fq "OwnsPointMovementRequest(" <<<"$move_point_sim_stop_trigger_block" ||
   ! grep -Fq "GetCoreCommandMovePointIdentity(" <<<"$move_point_sim_player_block" ||
   ! grep -Fq "BindPointMovementRequest(" <<<"$move_point_sim_player_block" ||
   ! grep -Fq "movePointIdentity, requestIdentity" <<<"$move_point_sim_player_block" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|ResolveUnitContext|MotionMaster|MovementGenerator|PointMovementGenerator|MovePointWithObservation|(^|[^[:alnum:]_])MovePoint[[:space:]]*\(|GetMotionMaster|BindPointMovementRequest|Player\.h|Unit\.h|Map\.h|Spell\.h' "$move_point_action"; then
    echo "::error::MovePointAction must send a detached Actor/Action/Point/Encounter/geometry DTO; the owning-Map host must retain live Coordinator/Map checks, bind the opaque Core request token and preserve Map lifetime/Player binding correlation through its delayed typed terminal."
    exit 1
fi
echo "[CoreBoundary] PASS: point-movement cancellation is keyed only by opaque request identity; Action/Encounter, Map lifetime and Player binding checks remain on bind/ownership/terminal paths."
move_point_runtime_context_count="$(grep -Fc 'CoreCommandContext const&' "$command_runtime" || true)"
move_point_host_context_count="$(grep -Fc 'CoreCommandContext const&' "$partybot_ai_header" || true)"
if (( move_point_runtime_context_count > 17 || move_point_host_context_count > 18 )); then
    echo "::error::MovePoint decoupling ratchet regressed; CoreCommandRuntime and PartyBotAI context counts exceeded their post-slice ceilings."
    exit 1
fi
echo "[CoreBoundary] PASS: MovePoint transports detached Actor/Action/Point/Encounter/geometry identity; Engine owns snapshot intent, the owning-Map host owns live Coordinator/Map validation, request binding and delayed Map/Player-generation-fenced terminal correlation."


# Group lifetime identities use a generic atomic monotonic counter. Exhaustion
# reserves zero permanently; roster publication must reject that invalid token.
group_lifetime_header="$ROOT/src/game/Group/GroupLifetimeGeneration.h"
group_lifetime_source="$ROOT/src/game/Group/Group.cpp"
group_lifetime_api="$ROOT/src/game/Group/Group.h"
group_lifetime_test="$ROOT/src/game/Group/tests/GroupLifetimeGenerationTests.cpp"
group_lifetime_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
group_lifetime_observer="$partybot_map_observer_source"
group_lifetime_zero_guard_count="$(( $(grep -Fc '!group->GetLifetimeGeneration()' "$group_lifetime_observer" || true) + $(grep -Fc '!group->GetLifetimeGeneration()' "$map_observation_capture_source" || true) + $(grep -Fc '!group->GetLifetimeGeneration()' "$world_roster_capture_source" || true) ))"
if ! grep -Fq "class GroupLifetimeGenerationCounter" "$group_lifetime_header" ||
   ! grep -Fq "std::atomic<Value> m_lastIssued" "$group_lifetime_header" ||
   ! grep -Fq "compare_exchange_weak" "$group_lifetime_header" ||
   ! grep -Fq "std::numeric_limits<Value>::max()" "$group_lifetime_header" ||
   ! grep -Fq "return 0;" "$group_lifetime_header" ||
   ! grep -Fq "GroupLifetimeGenerationCounter s_groupLifetimeGenerationCounter" "$group_lifetime_source" ||
   ! grep -Fq "m_lifetimeGeneration(s_groupLifetimeGenerationCounter.Next())" "$group_lifetime_source" ||
   grep -Fq "NextGroupLifetimeGeneration" "$group_lifetime_source" ||
   ! grep -Fq "GetLifetimeGeneration() const" "$group_lifetime_api" ||
   ! grep -Fq "treat zero as invalid" "$group_lifetime_api" ||
   (( group_lifetime_zero_guard_count < 2 )) ||
   ! grep -Fq "TestGroupLifetimeGenerationStartsAtOneAndIsMonotonic" "$group_lifetime_test" ||
   ! grep -Fq "TestGroupLifetimeGenerationExhaustionDoesNotWrapOrReuse" "$group_lifetime_test" ||
   ! grep -Fq "TestGroupLifetimeGenerationConcurrentAllocationsAreUnique" "$group_lifetime_test" ||
   ! grep -Fq 'src/game/Group/tests/GroupLifetimeGenerationTests.cpp' "$group_lifetime_runner" ||
   ! grep -Fq -- '-std=c++14' "$group_lifetime_runner" ||
   ! grep -Fq -- '-pthread' "$group_lifetime_runner"; then
    echo "::error::Group lifetime generation must be monotonic, concurrency-safe, fail closed at uint64 exhaustion, and tested in the CI pure-test runner; Group roster publication must reject zero."
    exit 1
fi
echo "[CoreBoundary] PASS: Group lifetime generation is atomic, monotonic, non-wrapping, zero-invalid on exhaustion, and covered by sequential/concurrent regression tests."


# Reloaded PlayerBot host config treats a nonpositive RandomBot.Refresh as a
# disabled periodic schedule; the pure helper prevents unsigned divide-by-zero.
random_bot_refresh_header="$ROOT/src/game/PlayerBots/RandomBotRefreshSchedule.h"
random_bot_refresh_test="$ROOT/src/game/PlayerBots/tests/RandomBotRefreshScheduleTests.cpp"
random_bot_refresh_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
random_bot_refresh_config="$ROOT/src/mangosd/mangosd.conf.dist.in"
random_bot_manager_source="$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp"
random_bot_manager_load_block="$(sed -n '/void PlayerBotMgr::LoadConfig()/,/void PlayerBotMgr::LoadHostConfig()/p' "$random_bot_manager_source")"
random_bot_manager_load_path="$(sed -n '/void PlayerBotMgr::Load()/,/void PlayerBotMgr::FlushEncounterTracesForShutdown()/p' "$random_bot_manager_source")"
random_bot_manager_update_block="$(sed -n '/void PlayerBotMgr::Update(uint32 diff)/,/^\/\*/p' "$random_bot_manager_source")"
if ! grep -Fq "NormalizeRandomBotRefreshInterval" "$random_bot_refresh_header" ||
   ! grep -Fq "configuredMs > 0" "$random_bot_refresh_header" ||
   ! grep -Fq "CountDueRandomBotRefreshes" "$random_bot_refresh_header" ||
   ! grep -Fq "refreshIntervalMs" "$random_bot_refresh_header" ||
   ! grep -Fq "return 0u;" "$random_bot_refresh_header" ||
   ! grep -Fq "NormalizeRandomBotRefreshInterval(randomBotRefreshMs)" <<<"$random_bot_manager_load_block" ||
   ! grep -Fq "m_lastBotsRefresh = m_elapsedTime" <<<"$random_bot_manager_load_block" ||
   ! grep -Fq "LoadHostConfig();" <<<"$random_bot_manager_load_path" ||
   ! grep -Fq "CountDueRandomBotRefreshes(" <<<"$random_bot_manager_update_block" ||
   grep -Fq "/ m_confRandomBotsRefresh" <<<"$random_bot_manager_update_block" ||
   ! grep -Fq "0 or a negative value to disable periodic random-Bot balancing" "$random_bot_refresh_config" ||
   ! grep -Fq "TestNonpositiveRefreshIntervalsDisablePeriodicBalancing" "$random_bot_refresh_test" ||
   ! grep -Fq "TestPositiveRefreshIntervalsRemainMilliseconds" "$random_bot_refresh_test" ||
   ! grep -Fq "TestRefreshSchedulePreservesUnsignedElapsedWrap" "$random_bot_refresh_test" ||
   ! grep -Fq "RandomBotRefreshScheduleTests.cpp" "$random_bot_refresh_runner"; then
    echo "::error::PlayerBotMgr reload must refresh host config; nonpositive RandomBot.Refresh must disable periodic balancing without division by zero and must be covered by pure tests."
    exit 1
fi
echo "[CoreBoundary] PASS: PlayerBotMgr::Load reloads host config; nonpositive RandomBot.Refresh is disabled safely and covered by pure schedule tests."
creature_source="$ROOT/src/game/Objects/Creature.cpp"
player_header="$ROOT/src/game/Objects/Player.h"
session_header="$ROOT/src/game/Server/WorldSession.h"
session_source="$ROOT/src/game/Server/WorldSession.cpp"
player_ai_header="$ROOT/src/game/AI/PlayerAI.h"
bot_ai_header="$ROOT/src/game/PlayerBots/PlayerBotAI.h"
session_context_header="$ROOT/src/game/Server/SessionOwnedAIContext.h"
bot_mgr_header="$ROOT/src/game/PlayerBots/PlayerBotMgr.h"
character_handler_source="$ROOT/src/game/Handlers/CharacterHandler.cpp"
battleground_source="$ROOT/src/game/Battlegrounds/BattleGround.cpp"
battleground_reward_block="$(sed -n '/^void BattleGround::RewardMark(/,/^}/p' "$battleground_source")"
if grep -nE 'PlayerBotMgr|PlayerBotAI|PlayerBotEntry|sPlayerBotMgr|GetBot\(' "$player_source" "$player_header"; then
    echo "::error::Generic Player code must not inspect PlayerBotEntry or depend on Bot manager/AI types."
    exit 1
fi
if grep -nE '\bIsBot(Session)?[[:space:]]*\(' "$player_source" "$player_header" "$session_header" "$session_source" "$session_context_header" ||
   ! grep -Fq "GetSession()->ShouldMarkItemUseSpellClientStarted(" "$player_source" ||
   ! grep -Fq "GetSession()->CanLoadCharacterForSession(" "$player_source" ||
   ! grep -Fq "GetSession()->CanChangeCharacterRace(" "$player_source" ||
   ! grep -Fq "GetSession()->GetSessionOwnedAI()" "$player_source" ||
   ! grep -Fq "PlayerAI* GetSessionOwnedAI() const;" "$session_header" ||
   ! grep -Fq "bool HasSessionOwnedContext() const" "$session_header" ||
   ! grep -Fq "std::shared_ptr<SessionOwnedAIContext> m_sessionOwnedContext;" "$session_header" ||
   ! grep -Fq "PlayerAI* WorldSession::GetSessionOwnedAI() const" "$session_source" ||
   ! grep -Fq "virtual void BeforeAddToMap(Player* /*player*/) {}" "$player_ai_header" ||
   ! grep -Fq "virtual void OnPlayerLogin() {}" "$player_ai_header"; then
    echo "::error::Player lifecycle must use the generic Session-owned PlayerAI interface."
    exit 1
fi

# Socketless packet delivery is a generic PlayerAI callback, not a concrete Bot cast.
if grep -nE 'PlayerBotAI|GetBot\(\)->ai' "$session_source" ||
   ! grep -Fq '#include "PlayerAI.h"' "$session_source" ||
   ! grep -Fq 'class WorldPacket;' "$player_ai_header" ||
   ! grep -Fq 'virtual void OnPacketReceived(WorldPacket const* /*packet*/) {}' "$player_ai_header" ||
   ! grep -Fq 'void OnPacketReceived(WorldPacket const* /*packet*/) override {}' "$bot_ai_header"; then
    echo "::error::WorldSession packet forwarding must use the generic PlayerAI callback; Bot AI may only override it."
    exit 1
fi

# Character login must use the generic Session save capability, not Bot manager policy.
if grep -nE "PlayerBotMgr|sPlayerBotMgr|IsSavingAllowed|GetBot\\(|SetBot\\(" "$character_handler_source" ||
   ! grep -Fq "if (!CanSavePlayerData())" "$character_handler_source" ||
   ! grep -Fq "bool CanSavePlayerData() const;" "$session_header"; then
    echo "::error::Character login save policy must use WorldSession::CanSavePlayerData and must not depend on PlayerBotMgr."
    exit 1
fi
echo "[CoreBoundary] PASS: Character login uses the generic WorldSession save-capability contract."

# WorldSession delegates session-host policy through an optional value-only provider.
world_session_policy_header="$ROOT/src/game/Server/WorldSessionPolicy.h"
session_policy_world_header="$ROOT/src/game/World.h"
session_policy_world_source="$ROOT/src/game/World.cpp"
session_policy_bot_mgr_source="$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp"
session_account_auth_block="$(sed -n '/^bool PlayerBotMgr::CanLoadCharacterForSession(/,/^}/p' "$session_policy_bot_mgr_source")"
if grep -nE "PlayerBotMgr|sPlayerBotMgr|ForceAccountConnection|IsSavingAllowed|IsChatBot" "$session_source" ||
   grep -nF 'PlayerBotMgr.h' "$session_source" ||
   ! grep -Fq '#include "WorldSessionPolicy.h"' "$session_source" ||
   ! grep -Fq "WorldSessionPolicy const* m_sessionPolicy;" "$session_header" ||
   ! grep -Fq "void SetSessionPolicy(WorldSessionPolicy const* policy);" "$session_header" ||
   ! grep -Fq "virtual bool CanSavePlayerData(bool hasSessionOwnedContext) const = 0;" "$world_session_policy_header" ||
   ! grep -Fq "virtual bool ShouldMarkItemUseSpellClientStarted(" "$world_session_policy_header" ||
   ! grep -Fq "virtual bool CanLoadCharacterForSession(" "$world_session_policy_header" ||
   ! grep -Fq "virtual bool CanChangeCharacterRace(" "$world_session_policy_header" ||
   ! grep -Fq "bool ShouldMarkItemUseSpellClientStarted(uint32 playerGuid) const;" "$session_header" ||
   ! grep -Fq "bool CanLoadCharacterForSession(uint32 playerGuid, uint32 databaseAccountId) const;" "$session_header" ||
   ! grep -Fq "bool CanChangeCharacterRace(uint32 playerGuid) const;" "$session_header" ||
   ! grep -Fq "bool WorldSession::ShouldMarkItemUseSpellClientStarted(uint32 playerGuid) const" "$session_source" ||
   ! grep -Fq "bool WorldSession::CanLoadCharacterForSession(" "$session_source" ||
   ! grep -Fq "bool WorldSession::CanChangeCharacterRace(uint32 playerGuid) const" "$session_source" ||
   ! grep -Fq "virtual bool CanReceiveBattlegroundReward(" "$world_session_policy_header" ||
   ! grep -Fq "bool CanReceiveBattlegroundReward(uint32 playerGuid) const;" "$session_header" ||
   ! grep -Fq "bool WorldSession::CanReceiveBattlegroundReward(uint32 playerGuid) const" "$session_source" ||
   ! grep -Fq "bool PlayerBotMgr::CanReceiveBattlegroundReward(" "$session_policy_bot_mgr_source" ||
   ! grep -Fq "return iter == m_bots.end() || !iter->second;" "$session_policy_bot_mgr_source" ||
   ! grep -Fq "CanReceiveBattlegroundReward(pPlayer->GetGUIDLow())" <<<"$battleground_reward_block" ||
   grep -nE '\bIsBot(Session)?[[:space:]]*\(' <<<"$battleground_reward_block" ||
   ! grep -Fq "botBattlegroundRewardDenied" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "ordinaryBattlegroundRewardAllowed" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "genericContextBattlegroundRewardAllowed" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "bool PlayerBotMgr::CanLoadCharacterForSession(" "$session_policy_bot_mgr_source" ||
   ! grep -Fq "auto const iter = m_bots.find(playerGuid);" <<<"$session_account_auth_block" ||
   ! grep -Fq "iter->second->playerGUID == playerGuid" <<<"$session_account_auth_block" ||
   ! grep -Fq "iter->second->accountId == sessionAccountId" <<<"$session_account_auth_block" ||
   ! grep -Fq "iter->second->state != PB_STATE_OFFLINE" <<<"$session_account_auth_block" ||
   ! grep -Fq "IsPermanentBot(pPlayer->GetGUIDLow())" "$session_policy_bot_mgr_source" ||
   ! grep -Fq "return databaseAccountId == sessionAccountId;" "$world_session_policy_header" ||
   ! grep -Fq "ShouldMarkItemUseSpellClientStarted(" "$session_source" ||
   ! grep -Fq "CanLoadCharacterForSession(" "$session_source" ||
   ! grep -Fq "CanChangeCharacterRace(" "$session_source" ||
   ! grep -Fq "return !hasSessionOwnedContext;" "$world_session_policy_header" ||
   ! grep -Fq "bool WorldSession::CanSavePlayerData() const" "$session_source" ||
   ! grep -Fq "m_sessionPolicy->CanSavePlayerData(HasSessionOwnedContext())" "$session_source" ||
   ! grep -Fq "bool PlayerBotMgr::CanSavePlayerData(bool hasSessionOwnedContext) const" "$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp" ||
   ! grep -Fq "virtual bool ShouldKeepSessionAlive(uint32 accountId, bool hasSessionOwnedContext," "$world_session_policy_header" ||
   ! grep -Fq "virtual bool CanProcessPacketsWithoutSocket(uint32 playerGuid) const = 0;" "$world_session_policy_header" ||
   ! grep -Fq "class PlayerBotMgr : public WorldSessionPolicy" "$bot_mgr_header" ||
   ! grep -Fq '#include "WorldSessionPolicy.h"' "$bot_mgr_header" ||
   ! grep -Fq 'WorldSessionPolicy const* m_sessionPolicyProvider = nullptr;' "$session_policy_world_header" ||
   ! grep -Fq 'void SetSessionPolicyProvider(WorldSessionPolicy const* policy)' "$session_policy_world_header" ||
   ! grep -Fq 'sWorld.SetSessionPolicyProvider(&playerBotMgr);' "$master_source" ||
   ! grep -Fq 's->SetSessionPolicy(m_sessionPolicyProvider);' "$session_policy_world_source" ||
   grep -Fq 'session->SetSessionPolicy(this);' "$session_policy_bot_mgr_source"; then
    echo "::error::WorldSession host policy must be generic, optional and scalar-only; the composition root injects one provider and World attaches it to every session."
    exit 1
fi
echo "[CoreBoundary] PASS: WorldSession delegates save/keep-alive/socketless-packet policy through the optional scalar WorldSessionPolicy seam."

# The socketless inbound packet gate must consume the neutral host capability,
# and ProcessPackets must enforce that gate before dequeuing client packets.
socketless_packet_gate_block="$(sed -n '/^bool WorldSession::CanProcessPackets() const/,/^}/p' "$session_source")"
socketless_process_packet_block="$(sed -n '/^void WorldSession::ProcessPackets(PacketFilter& updater)/,/^}/p' "$session_source")"
chatbot_socketless_policy_block="$(sed -n '/^bool PlayerBotMgr::CanProcessPacketsWithoutSocket(uint32 playerGuid) const/,/^}/p' "$session_policy_bot_mgr_source")"
if ! grep -Fq '(m_socket && !m_socket->IsClosing())' <<<"$socketless_packet_gate_block" ||
   ! grep -Fq 'HasSessionOwnedContext()' <<<"$socketless_packet_gate_block" ||
   ! grep -Fq '!IsSessionOwnedContextOffline()' <<<"$socketless_packet_gate_block" ||
   ! grep -Fq 'm_sessionPolicy && m_sessionPolicy->CanProcessPacketsWithoutSocket(_player->GetGUIDLow())' <<<"$socketless_packet_gate_block" ||
   ! grep -Fq 'while (CanProcessPackets() && m_recvQueue[updater.PacketProcessType()].next(packet, updater))' <<<"$socketless_process_packet_block" ||
   ! grep -Fq 'return IsChatBot(playerGuid);' <<<"$chatbot_socketless_policy_block" ||
   ! grep -Fq 'chatBotSocketlessPacketsAllowed' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'bool const ordinarySocketlessPacketsRejected =' <<<"$session_policy_fixture_block" ||
   ! grep -Fq '!chatSession.HasSessionOwnedContext() && !chatSession.CanProcessPackets();' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'ordinarySocketlessPacketsRejected' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'ordinaryInboundPacketFilter.SetProcessType(PACKET_PROCESS_MAP)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'chatSession.ProcessPackets(ordinaryInboundPacketFilter)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq '!chatSession.HasRecentPacket(PACKET_PROCESS_MAP)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'ordinaryPolicyInboundPacketQueueBlocked' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'socketlessAIPacketDelivered' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'chatSession.QueuePacket(std::unique_ptr<ClientPacket const>(' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'new NullClientPacket(CMSG_BUG)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'chatSession.ProcessPackets(chatInboundPacketFilter)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'chatBotInboundPacketDequeued' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'chatSession.HasRecentPacket(PACKET_PROCESS_MAP)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyPacketSession.QueuePacket(std::unique_ptr<ClientPacket const>(' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'bool const noPolicyNoContextSocketlessDenied =' <<<"$session_policy_fixture_block" ||
   ! grep -Fq '!noPolicyPacketSession.HasSessionOwnedContext() &&' <<<"$session_policy_fixture_block" ||
   ! grep -Fq '!noPolicyPacketSession.CanProcessPackets();' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyNoContextSocketlessDenied' <<<"$session_policy_fixture_block" ||
   ! grep -Fq '!noPolicyPacketSession.HasRecentPacket(PACKET_PROCESS_MAP)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyInboundPacketQueueBlocked' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'std::shared_ptr<SimulatorSessionOwnedAIProbe> noPolicyPacketAI;' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'std::shared_ptr<SimulatorSessionOwnedContextProbe> noPolicyPacketContext;' <<<"$session_policy_fixture_block" ||
   ! awk '/std::shared_ptr<SimulatorSessionOwnedAIProbe> noPolicyPacketAI;/ { ai = NR } /std::shared_ptr<SimulatorSessionOwnedContextProbe> noPolicyPacketContext;/ { context = NR } /WorldSession noPolicyPacketSession\(/ { session = NR } /Player noPolicyPacketPlayer\(/ { player = NR } END { exit !(ai > 0 && context > 0 && session > 0 && player > 0 && ai < session && context < session && session < player) }' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyPacketAI.reset(new SimulatorSessionOwnedAIProbe());' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'new SimulatorSessionOwnedContextProbe(noPolicyPacketAI.get(), false)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyPacketSession.SetSessionOwnedContext(noPolicyPacketContext);' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyPacketSession.GetSessionOwnedAI() == noPolicyPacketAI.get()' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyPacketSession.CanProcessPackets();' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyContextSocketlessAllowed' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyContextInboundPacketDequeued' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyPacketContext->SetOffline(true)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyOfflineContextSocketlessDenied' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyOfflineContextPacketFilter.SetProcessType(PACKET_PROCESS_MAP)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyPacketSession.ProcessPackets(noPolicyOfflineContextPacketFilter)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyOfflineContextQueueBlocked' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'policy.RegisterChatBot(noPolicyPlayerGuid)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyPacketSession.SetSessionPolicy(&policy)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'policy.CanProcessPacketsWithoutSocket(noPolicyPlayerGuid)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'chatBotProviderAllowsActiveContext' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'chatBotContextPacketFilter.SetProcessType(PACKET_PROCESS_MAP)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyPacketSession.ProcessPackets(chatBotContextPacketFilter)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'chatBotProviderContextQueueDequeued' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'chatBotProviderOfflineContextDenied' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'chatBotOfflineContextPacketFilter.SetProcessType(PACKET_PROCESS_MAP)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyPacketSession.ProcessPackets(chatBotOfflineContextPacketFilter)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'chatBotProviderOfflineContextQueueBlocked' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyContextPacketFilter.SetProcessType(PACKET_PROCESS_MAP)' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyPacketSession.ProcessPackets(noPolicyContextPacketFilter)' <<<"$session_policy_fixture_block" ||
   [[ $(grep -Fc 'noPolicyPacketSession.ProcessPackets(noPolicyInboundPacketFilter);' <<<"$session_policy_fixture_block") -ne 1 ]] ||
   ! grep -Eq 'DEFINE_HANDLER\(CMSG_BUG,[[:space:]]*STATUS_NEVER,[[:space:]]*PACKET_PROCESS_MAP' "$ROOT/src/game/Server/Protocol/Opcodes.cpp" ||
   ! grep -Fq 'chatBotInboundPacketDequeued && ordinarySocketlessPacketsRejected &&' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'ordinaryPolicyInboundPacketQueueBlocked && noPolicyNoContextSocketlessDenied' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyContextSocketlessAllowed && noPolicyContextInboundPacketDequeued' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyOfflineContextSocketlessDenied && noPolicyOfflineContextQueueBlocked' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'chatBotProviderAllowsActiveContext && chatBotProviderContextQueueDequeued' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'chatBotProviderOfflineContextDenied && chatBotProviderOfflineContextQueueBlocked' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'temporaryLeaseExpired && chatBotSocketlessPacketsAllowed' <<<"$session_policy_fixture_block" ||
   grep -nE 'PlayerBot|PartyBot|ChatBot|IsBot(Session)?[[:space:]]*\(' <<<"$socketless_packet_gate_block"; then
    echo "::error::Socketless inbound packet processing must be gated by generic SessionOwnedAIContext/WorldSessionPolicy facts, with ChatBot eligibility and generic AI packet delivery covered by the Core fixture."
    exit 1
fi
echo "[CoreBoundary] PASS: socketless inbound packet processing enforces the generic Session policy gate; ChatBot eligibility and PlayerAI packet delivery remain fixture-protected."

# The generic WorldSession owns only a neutral context, not PlayerBotEntry state.
if grep -nE 'PlayerBotEntry|GetBot\(|SetBot\(|PB_STATE_|requestRemoval|m_bot' "$session_header" "$session_source" ||
   ! grep -Fq 'class SessionOwnedAIContext;' "$session_header" ||
   ! grep -Fq 'std::shared_ptr<SessionOwnedAIContext> m_sessionOwnedContext;' "$session_header" ||
   ! grep -Fq 'virtual PlayerAI* GetPlayerAI() const = 0;' "$session_context_header" ||
   grep -nE '\bIsBot(Session)?[[:space:]]*\(' "$session_context_header" "$bot_mgr_header" ||
   ! grep -Fq 'virtual bool IsOffline() const = 0;' "$session_context_header" ||
   ! grep -Fq 'virtual bool IsOffline() const = 0;' "$session_context_header" ||
   ! grep -Fq 'virtual void RequestRemoval() = 0;' "$session_context_header" ||
   ! grep -Fq 'struct PlayerBotEntry : public SessionOwnedAIContext' "$bot_mgr_header" ||
   ! grep -Fq 'bool IsOffline() const override { return state == PB_STATE_OFFLINE; }' "$bot_mgr_header" ||
   ! grep -Fq 'void RequestRemoval() override { requestRemoval = true; }' "$bot_mgr_header"; then
    echo "::error::WorldSession must access Bot lifecycle only through SessionOwnedAIContext; concrete Bot entry state belongs to the PlayerBot host."
    exit 1
fi

# The simulator must use the generic session context contract as production does.
if grep -nE "GetBot\\(|SetBot\\(" "$core_combat_simulator_source"; then
    echo "::error::CoreCombatSimulator must not call retired WorldSession Bot-entry accessors."
    exit 1
fi
if ! grep -Fq "SetSessionOwnedContext" "$core_combat_simulator_source" ||
   ! grep -Fq "GetSessionOwnedAI()" "$core_combat_simulator_source" ||
   ! grep -Fq "HasSessionOwnedAIContext(Player const* player)" "$core_combat_simulator_source" ||
   ! grep -Fq "exactBotAccountAuthorized" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "unrelatedCharacterAccountDenied" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "wrongSessionAccountDenied" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "ordinaryItemClientOriginAllowed" <<<"$session_policy_fixture_block" ||
   ! grep -Fq "ordinaryRaceChangeAllowed" <<<"$session_policy_fixture_block" ||
   grep -nE '\bIsBot(Session)?[[:space:]]*\(' "$core_combat_simulator_source"; then
    echo "::error::CoreCombatSimulator must exercise neutral session-origin/mutability policy and exact GUID/account authorization without Bot identity helpers."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator Bot session fixtures use only the generic SessionOwnedAIContext API."

# Forced socket-loss cleanup must follow the neutral session-owned AI lifecycle,
# not branch on whether the attached AI happens to identify as a Bot.
forced_logout_block="$(sed -n '/^bool WorldSession::ForcePlayerLogoutDelay(/,/^}/p' "$session_source")"
if ! grep -Fq 'if (HasSessionOwnedContext())' <<<"$forced_logout_block" ||
   grep -Fq 'if (IsBot())' <<<"$forced_logout_block"; then
    echo "::error::Forced logout cleanup must use generic SessionOwnedAIContext presence, not Bot identity."
    exit 1
fi
echo "[CoreBoundary] PASS: forced logout cleanup is keyed by the generic SessionOwnedAIContext."

# World delegates host lifecycle to a neutral, injected service. Bot-specific
# config registration and manager access belong to the composition root/host.
world_source="$ROOT/src/game/World.cpp"
world_header="$ROOT/src/game/World.h"
world_lifecycle_header="$ROOT/src/game/Server/WorldLifecycleService.h"
master_source="$ROOT/src/mangosd/Master.cpp"
bot_mgr_source="$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp"
misc_handler_source="$ROOT/src/game/Handlers/MiscHandler.cpp"
world_lifecycle_simulator="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
bot_config_identifiers=(
    CONFIG_BOOL_PLAYER_BOT_SHOW_IN_WHO_LIST
    CONFIG_BOOL_PARTY_BOT_SKIP_CHECKS
    CONFIG_UINT32_PARTY_BOT_MAX_BOTS
    CONFIG_UINT32_PARTY_BOT_AUTO_EQUIP
    CONFIG_UINT32_BATTLE_BOT_AUTO_EQUIP
    CONFIG_UINT32_PARTY_BOT_RANDOM_GEAR_LEVEL_DIFFERENCE
)
for config_key in "${bot_config_identifiers[@]}"; do
    if grep -nF "$config_key" "$world_header" "$world_source" "$world_lifecycle_header"; then
        echo "::error::Bot-only config key $config_key leaked into generic World/lifecycle code."
        exit 1
    fi
    if grep -R -nF --include='*.cpp' --include='*.h' "$config_key" "$ROOT/src/game/PlayerBots"; then
        echo "::error::Retired World config enum $config_key remains in Bot C++ sources; use PlayerBotMgr-owned settings."
        exit 1
    fi
done
if grep -nE 'PlayerBotMgr|sPlayerBotMgr|PlayerBotAutoEquip|PlayerBot.ShowInWhoList|PartyBot.MaxBots|PartyBot.SkipChecks|PartyBot.AutoEquip|BattleBot.AutoEquip|PartyBot.RandomGearLevelDifference' "$world_source" ||
   ! grep -Fq '#include "Server/WorldLifecycleService.h"' "$world_source" ||
   ! grep -Fq 'WorldLifecycleService* m_lifecycleService = nullptr;' "$world_header" ||
   ! grep -Fq 'void SetLifecycleService(WorldLifecycleService* service)' "$world_header" ||
   ! grep -Fq 'virtual void OnWorldConfigLoaded() {}' "$world_lifecycle_header" ||
   grep -Fq 'OnWorldConfigLoaded(World& world)' "$world_lifecycle_header" ||
   ! grep -Fq 'virtual void OnWorldDataLoaded() {}' "$world_lifecycle_header" ||
   ! grep -Fq 'virtual void OnWorldUpdate(std::uint32_t) {}' "$world_lifecycle_header" ||
   ! grep -Fq 'virtual void OnWorldShutdown() {}' "$world_lifecycle_header" ||
   grep -nE 'PlayerBot|PartyBot|BattleBot|Engine|class World;' "$world_lifecycle_header"; then
    echo "::error::World lifecycle must remain a neutral no-argument config notification with no Bot policy in generic World."
    exit 1
fi
lifecycle_guard_count="$(grep -Fc 'if (m_lifecycleService)' "$world_source" || true)"
if [[ "$lifecycle_guard_count" -ne 6 ]]; then
    echo "::error::Every optional World lifecycle dispatch must remain null-guarded (expected six guards, found $lifecycle_guard_count)."
    exit 1
fi
if ! grep -Fq 'm_lifecycleService->OnWorldConfigLoaded()' "$world_source" ||
   grep -Fq 'OnWorldConfigLoaded(*this)' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldDataLoaded()' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldUpdate(diff)' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldMapUpdateStarting()' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldMapUpdateFinished()' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldShutdown()' "$world_source"; then
    echo "::error::World is missing a required neutral lifecycle callback."
    exit 1
fi
if ! grep -Fq 'bool RunWorldLifecycleServiceContractSmokeTest()' "$world_lifecycle_simulator" ||
   ! grep -Fq 'WorldLifecycleService noOpService;' "$world_lifecycle_simulator" ||
   ! grep -Fq 'partialService.OnWorldUpdate(37u);' "$world_lifecycle_simulator" ||
   ! grep -Fq 'if (!RunWorldLifecycleServiceContractSmokeTest())' "$world_lifecycle_simulator" ||
   ! grep -Fq '#include "PlayerBots/PlayerBotMgr.h"' "$master_source" ||
   ! grep -Fq 'sWorld.SetLifecycleService(&playerBotMgr);' "$master_source" ||
   ! grep -Fq 'sWorld.SetSessionPolicyProvider(&playerBotMgr);' "$master_source" ||
   ! grep -Fq 'class PlayerBotMgr : public WorldSessionPolicy, public WorldLifecycleService' "$bot_mgr_header" ||
   ! grep -Fq 'void OnWorldConfigLoaded() override;' "$bot_mgr_header" ||
   ! grep -Fq 'void PlayerBotMgr::LoadHostConfig()' "$bot_mgr_source" ||
   ! grep -Fq 'void PlayerBotMgr::OnWorldConfigLoaded()' "$bot_mgr_source" ||
   ! grep -Fq 'LoadHostConfig();' "$bot_mgr_source" ||
   ! grep -Fq 'void PlayerBotMgr::OnWorldDataLoaded()' "$bot_mgr_source" ||
   ! grep -Fq 'void PlayerBotMgr::OnWorldUpdate(uint32 diff)' "$bot_mgr_source" ||
   ! grep -Fq 'void PlayerBotMgr::OnWorldShutdown()' "$bot_mgr_source"; then
    echo "::error::The composition root must inject generic lifecycle and session-policy providers; the Bot host must implement their neutral contracts."
    exit 1
fi
if ! grep -Fq 'WorldSessionPolicy const* m_sessionPolicyProvider = nullptr;' "$world_header" ||
   ! grep -Fq 'void SetSessionPolicyProvider(WorldSessionPolicy const* policy)' "$world_header" ||
   ! grep -Fq 's->SetSessionPolicy(m_sessionPolicyProvider);' "$world_source" ||
   ! grep -Fq 'ShouldIncludeSessionOwnedPlayersInWhoList() const { return false; }' "$ROOT/src/game/Server/WorldSessionPolicy.h" ||
   ! grep -Fq 'bool WorldSession::ShouldIncludeSessionOwnedPlayersInWhoList() const' "$ROOT/src/game/Server/WorldSession.cpp" ||
   ! grep -Fq 'ShouldIncludeSessionOwnedPlayersInWhoList() const override { return m_confShowInWhoList; }' "$bot_mgr_header" ||
   ! grep -Fq 'task.includeSessionOwnedPlayers = ShouldIncludeSessionOwnedPlayersInWhoList();' "$misc_handler_source" ||
   ! grep -Fq 'pPlayer->GetSession()->HasSessionOwnedContext()' "$misc_handler_source" ||
   grep -nE 'CONFIG_BOOL_PLAYER_BOT_SHOW_IN_WHO_LIST|showBotsInWhoList|pPlayer->IsBot\(\)' "$misc_handler_source"; then
    echo "::error::Who List visibility must consume a copied neutral session-policy capability, not World Bot config or Bot identity."
    exit 1
fi
for setting in 'm_confShowInWhoList = sConfig.GetBoolDefault("PlayerBot.ShowInWhoList", false)' 'm_confMaxPartyBots = sConfig.GetIntDefault("PartyBot.MaxBots", 0)' 'm_confSkipPartyBotChecks = sConfig.GetBoolDefault("PartyBot.SkipChecks", false)' 'm_confPartyBotAutoEquip = LoadPlayerBotAutoEquipMode("PartyBot.AutoEquip")' 'm_confBattleBotAutoEquip = LoadPlayerBotAutoEquipMode("BattleBot.AutoEquip")' 'm_confRandomGearLevelDifference = sConfig.GetIntDefault("PartyBot.RandomGearLevelDifference", 10)'; do
    if ! grep -Fq "$setting" "$bot_mgr_source"; then
        echo "::error::PlayerBotMgr does not own/load its Bot setting: $setting"
        exit 1
    fi
done
if ! grep -Fq 'GetPartyBotAutoEquipMode()' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   ! grep -Fq 'GetBattleBotAutoEquipMode()' "$ROOT/src/game/PlayerBots/BattleBotAI.cpp" ||
   ! grep -Fq 'GetRandomGearLevelDifference()' "$ROOT/src/game/PlayerBots/CombatBotBaseAI.cpp" ||
   ! grep -Fq 'm_confMaxPartyBots' "$bot_mgr_source" ||
   ! grep -Fq 'm_confSkipPartyBotChecks' "$bot_mgr_source"; then
    echo "::error::Bot execution paths must read settings from the Bot host, not World's generic config array."
    exit 1
fi
echo "[CoreBoundary] PASS: Bot configuration is PlayerBotMgr-owned and World lifecycle config is a neutral notification."
# ChatHandler command helpers are outside PlayerBotMgr and must use its public host getters.
partybot_add_requirement_block="$(sed -n '/^bool ChatHandler::PartyBotAddRequirementCheck/,/^}/p' "$bot_mgr_source")"
partybot_add_command_block="$(sed -n '/^bool ChatHandler::HandlePartyBotAddCommand/,/^}/p' "$bot_mgr_source")"
if ! grep -Fq "sPlayerBotMgr.GetMaxPartyBots()" <<<"$partybot_add_requirement_block" ||
   ! grep -Fq "sPlayerBotMgr.SkipPartyBotChecks()" <<<"$partybot_add_requirement_block" ||
   ! grep -Fq "maxPartyBots &&" <<<"$partybot_add_requirement_block" ||
   ! grep -Fq "!skipPartyBotChecks" <<<"$partybot_add_requirement_block" ||
   ! grep -Fq "sPlayerBotMgr.SkipPartyBotChecks()" <<<"$partybot_add_command_block" ||
   ! grep -Fq "|| skipPartyBotChecks" <<<"$partybot_add_command_block" ||
   grep -nE "m_confMaxPartyBots|m_confSkipPartyBotChecks" <<<"$partybot_add_requirement_block" ||
   grep -nE "m_confMaxPartyBots|m_confSkipPartyBotChecks" <<<"$partybot_add_command_block"; then
    echo "::error::ChatHandler PartyBot commands must read Bot settings through PlayerBotMgr public getters, not manager-owned fields."
    exit 1
fi
echo "[CoreBoundary] PASS: ChatHandler PartyBot commands consume PlayerBotMgr settings through public host getters."
# Cooldown expiry is compared on the owning Map clock. A not-yet-updated Map has a
# default TimePoint, so the shared helper falls back to World time and finally Clock::now.
spell_caster_source="$ROOT/src/game/Objects/SpellCaster.cpp"
spell_cooldown_helper="$(sed -n '/^TimePoint SpellCaster::GetCooldownClockTime() const/,/^}/p' "$spell_caster_source")"
spell_gcd_block="$(sed -n '/^void SpellCaster::AddGCD(/,/^}/p' "$spell_caster_source")"
spell_cooldown_block="$(sed -n '/^void SpellCaster::AddCooldown(/,/^}/p' "$spell_caster_source")"
spell_permanent_cooldown_block="$(sed -n '/^bool SpellCaster::IsSpellOnPermanentCooldown(/,/^}/p' "$spell_caster_source")"
spell_lockout_block="$(sed -n '/^void SpellCaster::LockOutSpells(/,/^}/p' "$spell_caster_source")"
spell_expire_block="$(sed -n '/^bool SpellCaster::GetExpireTime(/,/^}/p' "$spell_caster_source")"
if [[ -z "$spell_cooldown_helper" ]] ||
   ! grep -Fq "Map const* const map = GetMap();" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "if (mapNow != TimePoint())" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "TimePoint const worldNow = sWorld.GetCurrentClockTime();" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "Clock::now()" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_gcd_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_cooldown_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_permanent_cooldown_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_lockout_block" ||
   ! grep -Fq "GetCatCDExpireTime(catExpireTime)" <<<"$spell_expire_block"; then
    echo "::error::SpellCaster cooldown/GCD/permanent/lockout paths must use the shared initialized-Map clock helper."
    exit 1
fi
echo "[CoreBoundary] PASS: SpellCaster cooldown/GCD/permanent/lockout paths use the shared initialized-Map clock helper."

# Player overrides SpellCaster::AddCooldown. It must share the same clock
# for existing-entry checks, permanent/ordinary inserts and cooldown-category GCD.
player_cooldown_block="$(sed -n '/^void Player::AddCooldown(/,/^void Player::RemoveSpellCooldown(/p' "$player_source")"
spell_permanent_cooldown_block="$(sed -n '/^bool SpellCaster::IsSpellOnPermanentCooldown(/,/^}/p' "$spell_caster_source")"
spell_lockout_block="$(sed -n '/^void SpellCaster::LockOutSpells(/,/^}/p' "$spell_caster_source")"
spell_expire_block="$(sed -n '/^bool SpellCaster::GetExpireTime(/,/^}/p' "$spell_caster_source")"
if [[ -z "$player_cooldown_block" ]] ||
   ! grep -Fq "TimePoint const now = GetCooldownClockTime();" <<<"$player_cooldown_block" ||
   ! grep -Fq "cdData->IsSpellCDExpired(now)" <<<"$player_cooldown_block" ||
   ! grep -Fq "cdData->IsCatCDExpired(now)" <<<"$player_cooldown_block" ||
   ! grep -Fq "m_cooldownMap.AddCooldown(now," <<<"$player_cooldown_block" ||
   ! grep -Fq "std::chrono::milliseconds(recTime) + now" <<<"$player_cooldown_block"; then
    echo "::error::Player cooldown insertion/expiry checks and SpellCaster permanent/lockout readers must share the owning Map clock, with World fallback only off-Map."
    exit 1
fi
echo "[CoreBoundary] PASS: Player and SpellCaster cooldown/lockout paths share the owning Map clock."

# Creature overrides SpellCaster::AddCooldown as well; keep it in the same clock domain.
creature_cooldown_block="$(sed -n '/^void Creature::AddCooldown(/,/^time_t Creature::GetRespawnTimeEx(/p' "$creature_source")"
if [[ -z "$creature_cooldown_block" ]] ||
   ! grep -Fq "TimePoint const now = GetCooldownClockTime();" <<<"$creature_cooldown_block" ||
   ! grep -Fq "m_cooldownMap.AddCooldown(now," <<<"$creature_cooldown_block"; then
    echo "::error::Creature cooldown insertion must use the owning Map clock, with World fallback only off-Map."
    exit 1
fi
echo "[CoreBoundary] PASS: Creature cooldown insertion uses the owning Map clock."

# Item-use ownership was moved behind passive MapRuntimeObserver events. Keep
# Bot correlation helpers out of generic Spell and PlayerAI APIs even while
# their separate deferred-spell/admission work remains under audit.
item_use_generic_files=(
    "src/game/Spells/Spell.h"
    "src/game/Spells/Spell.cpp"
    "src/game/AI/PlayerAI.h"
    "src/game/AI/PlayerAI.cpp"
)
for relative_path in "${item_use_generic_files[@]}"; do
    source_file="$ROOT/$relative_path"
    if grep -nE 'PartyBotItemUse|HasPartyBotItemUseCorrelation|GetPartyBotItemUse|OnItemUse(Preparing|ChildPreparing|SlotSkipped|DispatchComplete|ChildFinished|Mutation)' "$source_file"; then
        echo "::error::Bot-specific item-use correlation found in generic Core API: $relative_path"
        exit 1
    fi
done

# Live Core snapshot capture belongs to the host adapter, not the policy module.
engine_snapshot_builder_header="$ROOT/src/game/PlayerBots/Engine/PartySnapshotBuilder.h"
engine_snapshot_builder_source="$ROOT/src/game/PlayerBots/Engine/PartySnapshotBuilder.cpp"
host_snapshot_builder_header="$ROOT/src/game/PlayerBots/PartySnapshotBuilder.h"
host_snapshot_builder_source="$ROOT/src/game/PlayerBots/PartySnapshotBuilder.cpp"
if [[ -e "$engine_snapshot_builder_header" || -e "$engine_snapshot_builder_source" ||
      ! -f "$host_snapshot_builder_header" || ! -f "$host_snapshot_builder_source" ]]; then
    echo "::error::Core-reading PartySnapshotBuilder must live in PlayerBots host, outside Engine policy."
    exit 1
fi
if ! grep -Fq 'namespace PartyBotHost' "$host_snapshot_builder_header" ||
   ! grep -Fq 'namespace PartyBotHost' "$host_snapshot_builder_source" ||
   ! grep -Fq 'PlayerBots/PartySnapshotBuilder.cpp' "$ROOT/src/game/CMakeLists.txt" ||
   grep -Fq 'PlayerBots/Engine/PartySnapshotBuilder.cpp' "$ROOT/src/game/CMakeLists.txt" ||
   grep -Fq 'Engine/PartySnapshotBuilder.h' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   grep -Fq 'Engine/PartySnapshotBuilder.h' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp" ||
   grep -Fq 'PlayerBots/Engine/PartySnapshotBuilder.h' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp" ||
   ! grep -Fq 'using ::PartyBotHost::PartySnapshotBuilder;' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::PartySnapshotBuilder Core reads must be owned by the PlayerBots host adapter and built outside Engine."
    exit 1
fi
echo "[CoreBoundary] PASS: Core snapshot capture is isolated in the PlayerBot host adapter."

# Movement correlation is a generic Core request identity and terminal value;
# Engine Action/Encounter identity must stay in the PlayerBots bridge.
movement_generic_files=(
    "$ROOT/src/game/Movement/MotionMaster.h"
    "$ROOT/src/game/Movement/MotionMaster.cpp"
    "$ROOT/src/game/Movement/PointMovementGenerator.h"
    "$ROOT/src/game/Movement/PointMovementGenerator.cpp"
    "$ROOT/src/game/AI/PlayerAI.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE 'MovePointForEngine|EngineActionId|engineEncounterId|OnPointMovementResult|PlayerPointMovementResult|m_engineActionId|m_engineEncounterId|engineArrivalTolerance' "${movement_generic_files[@]}"; then
    echo "::error::Engine-specific movement correlation found in generic Core movement/AI APIs."
    exit 1
fi
if grep -nE '\b(PartyBot|PlayerBots|PartyCoordinator|PartyBotEngine|ActionId|EncounterId)\b' "${movement_generic_files[@]}"; then
    echo "::error::PartyBot policy/identity leaked into generic movement or observer APIs."
    exit 1
fi

# Movement completion crosses the passive Core observer boundary as copied
# scalar identity/state, never as a borrowed Unit pointer. The PartyBot bridge
# resolves the mover GUID on the owning thread and fences the original Map lifetime.
movement_observer_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE 'OnPointMovementFinished[[:space:]]*\([[:space:]]*Unit[[:space:]]*\*|NotifyPointMovementFinished[[:space:]]*\([[:space:]]*Unit[[:space:]]*\*|Unit[[:space:]]*\* mover' "${movement_observer_files[@]}"; then
    echo "::error::Point-movement observer must not transport a borrowed Unit pointer."
    exit 1
fi
movement_observation_block="$(sed -n '/^struct PointMovementFinishedObservation$/,/^};/p' "$ROOT/src/game/Maps/MapRuntimeObserver.h")"
required_movement_fields=(
    "std::uint64_t moverGuid"
    "std::uint32_t mapId"
    "std::uint32_t instanceId"
    "std::uint64_t mapLifetimeGeneration"
    "std::uint64_t requestIdentity"
    "std::uint32_t pointId"
    "bool naturalCompletion"
    "float finalDistance"
)
if [[ -z "$movement_observation_block" ]] ||
   grep -nE '[*&]|CoreRuntime::|PartyBot|PlayerBots' <<<"$movement_observation_block"; then
    echo "::error::PointMovementFinishedObservation must remain a pointer-free scalar value type."
    exit 1
fi
for field in "${required_movement_fields[@]}"; do
    if ! grep -Fq "$field" <<<"$movement_observation_block"; then
        echo "::error::PointMovementFinishedObservation is missing required field: $field"
        exit 1
    fi
done
if ! grep -Fq 'OnPointMovementFinished(PointMovementFinishedObservation const&)' "$ROOT/src/game/Maps/MapRuntimeObserver.h" ||
   ! grep -Fq 'NotifyPointMovementFinished(PointMovementFinishedObservation const& observation)' "$ROOT/src/game/Maps/MapRuntimeObserver.h" ||
   ! grep -Fq 'ObjectGuid(observation.moverGuid)' "$point_movement_observer_source" ||
   ! grep -Fq 'map->GetLifetimeGeneration() != observation.mapLifetimeGeneration' "$point_movement_observer_source" ||
   ! grep -Fq 'NotifyPointMovementFinished(observation)' "$ROOT/src/game/Movement/PointMovementGenerator.cpp"; then
    echo "::error::Point-movement completion must publish copied identity and require GUID/Map-lifetime revalidation in the PartyBot bridge."
    exit 1
fi
echo "[CoreBoundary] PASS: point-movement payload is pointer-free and the bridge revalidates mover GUID/Map lifetime."

# Item-use observation carries actor GUIDs and strong Core identities; the
# bridge resolves the actor on the owning Map thread and revalidates its binding.
item_use_observer_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE '(OnPlayerItemUse|NotifyPlayerItemUse)[A-Za-z]*[[:space:]]*\([[:space:]]*Player[[:space:]]*\*' "${item_use_observer_files[@]}"; then
    echo "::error::Item-use observer APIs must carry actor GUIDs, not borrowed Player pointers."
    exit 1
fi
echo "[CoreBoundary] PASS: item-use observer contracts carry actor GUIDs and Core identities."
if ! grep -q 'value.mapBindingGeneration=mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp" ||
   ! grep -q 'child.mapBindingGeneration=dispatch.mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp" ||
   ! grep -q 'player->GetMapBindingGeneration()==value.mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp"; then
    echo "::error::Item-use correlation must capture, propagate and revalidate the Player Map binding generation."
    exit 1
fi
echo "[CoreBoundary] PASS: item-use correlation revalidates Player Map binding generation."


# Spell terminal reporting is value-only: the callback and notifier may not
# borrow Player/Spell objects or expose Engine action identity.
spell_terminal_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE 'OnPlayerSpellFinished[[:space:]]*\([[:space:]]*(Player|Spell)[[:space:]]*[*&]|NotifyPlayerSpellFinished[[:space:]]*\([[:space:]]*(Player|Spell)[[:space:]]*[*&]' "${spell_terminal_files[@]}"; then
    echo "::error::Spell terminal observer must carry value-only facts, not borrowed Core objects."
    exit 1
fi
if grep -nE 'NotifyPlayerSpellFinished[[:space:]]*\([[:space:]]*\*' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Spell finish must not pass live Core object references to observers."
    exit 1
fi

# Action correlation must live in the bridge/simulator registry, never on Core Spell.
spell_trace_coupling_refs="$(grep -RIlE 'm_partyBotTrace|GetPartyBotTrace|IsPartyBotTrace|SetPartyBotTraceCorrelation|OnPlayerSpellPreparingLegacySimulator|NotifyPlayerSpellPreparingLegacySimulator' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$spell_trace_coupling_refs" ]]; then
    echo "::error::Bot trace identity or borrowed prepare callback escaped Core Spell."
    printf '%s\n' "$spell_trace_coupling_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: Core Spell has no Bot trace identity and no borrowed prepare callback."


# The observer contracts must stay passive: no action admission, authorization,
# pre-impact policy or Engine action identity is allowed in these generic APIs.
observer_headers=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/AI/PlayerDamageObserver.h"
)
if grep -nE 'PartyBot|partybot|PartyCoordinator|ActionId|EncounterId|EngineAction|Admission|Authorize|PreImpact' "${observer_headers[@]}"; then
    echo "::error::A generic Core observer contract contains Bot/Engine policy or identity."
    exit 1
fi

echo "[CoreBoundary] PASS: migrated generic Map/Player/Unit/observer/SpellCaster seams contain no PartyBot policy dependency."
echo "[CoreBoundary] PASS: item-use correlation remains outside generic Spell/PlayerAI APIs."
echo "[CoreBoundary] PASS: movement correlation uses generic Core identities and passive terminal observations."
# The owning-Map snapshot bridge must read Bot spell action identity only
# from its SpellRuntimeId-keyed correlation registry, never from Core Spell fields.
if grep -nE 'GetPartyBotTrace(ActionId|EncounterId|TargetGuid)|IsPartyBotTraceEngineAction' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"; then
    echo "::error::PartyBotMapObserver must source Spell action metadata from its bridge-owned correlation registry."
    exit 1
fi

echo "[CoreBoundary] PASS: Spell terminal observations contain values only and are not Bot-trace gated."
echo "[CoreBoundary] PASS: in-flight Heal action metadata is sourced from bridge-owned SpellRuntimeId correlation."
# The old Heal-only admission interface and deferred Core Spell transaction
# have been removed. Keep this boundary closed: policy stays in owning-Map Bot
# preflight, while ordinary Core owns cast/impact/GCD/resource/threat semantics.
retired_spell_policy_pattern='PlayerSpellCastAdmission|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|OnDirectDamageSpellCastPreImpactAuthorize|m_partyBotDeferred|SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission|PartyBotSpellAdmission|CapturePartyBotDeferred|IsPartyBotDeferred|CommitPartyBotDeferred|RejectPartyBotDeferred'
retired_spell_policy_refs="$(grep -RIlE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$retired_spell_policy_refs" ]]; then
    echo "::error::Retired spell-admission/deferred transaction symbols returned to game source."
    printf '%s\n' "$retired_spell_policy_refs"
    grep -RInE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' || true
    exit 1
fi
if [[ -e "$ROOT/src/game/AI/PlayerSpellCastAdmission.h" ]]; then
    echo "::error::The retired PlayerSpellCastAdmission capability header must remain deleted."
    exit 1
fi
echo "[CoreBoundary] PASS: no PlayerSpellCastAdmission API or deferred spell transaction remains in PlayerAI, Spell or PlayerBots."

spell_cpp_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.cpp" | sort || true)"
spell_h_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.h" | sort || true)"
if [[ -n "$spell_cpp_engine_includes" || -n "$spell_h_engine_includes" ]] ||
   grep -nE 'PartyBotEngine::|PlayerBots/Engine' "$ROOT/src/game/Spells/Spell.cpp" "$ROOT/src/game/Spells/Spell.h" ||
   grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]([^">]*/)?PlayerBots/Engine/' "$ROOT/src/game/AI/PlayerAI.h" ||
   grep -nF '#include "PlayerAI.h"' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Generic Spell must not depend on PlayerAI or PartyBot Engine contracts."
    exit 1
fi
echo "[CoreBoundary] PASS: generic Spell and PlayerAI are independent of PartyBot Engine headers/contracts."

# Crowd Control no longer has a generic Spell deferred-admission or pre-impact
# authorization path. Its exact live target and reservation checks run in the
# owning Bot's CanCast/Start preflight before ordinary Core DoCastSpell.
cc_deferred_symbols='DeferCrowdControlEffectsUntilImpact|OnCrowdControlSpellCastPreImpactAuthorize|crowdControlEffectsRequested|CapturePartyBotDeferredCrowdControl|IsPartyBotDeferredCrowdControl|IsSafePartyBotDeferredCrowdControl'
if grep -nE "$cc_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Crowd Control must stay outside the generic Core deferred Spell transaction."
    exit 1
fi
echo "[CoreBoundary] PASS: Crowd Control uses ordinary Core casts with owning-Map preflight."

# The owning-Map CC preflight must retain the exact static Polymorph profile;
# the old generic Spell shape gate was moved here rather than weakened.
cc_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
for cc_profile_fact in \
    'spell->Effect[1] != SPELL_EFFECT_APPLY_AURA' \
    'spell->EffectApplyAuraName[1] != SPELL_AURA_TRANSFORM' \
    'spell->Effect[2] != SPELL_EFFECT_DISPEL_MECHANIC' \
    'spell->EffectImplicitTargetA[2] != TARGET_UNIT_ENEMY' \
    'spell->EffectRadiusIndex[2] != 0' \
    'spell->EffectChainTarget[2] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$cc_profile_fact" "$cc_preflight"; then
        echo "::error::PartyBotAI CC preflight lost a required static Polymorph profile constraint: $cc_profile_fact"
        exit 1
    fi
done
echo "[CoreBoundary] PASS: owning-Map CC preflight enforces the exact reagent-free Polymorph profile."
if grep -nE 'm_partyBotDeferred|m_deferredCastState' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::CoreCombatSimulator must validate deferred Spell behavior through runtime outcomes, not private Spell storage."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator does not inspect private deferred Spell state."

# Direct-damage DBC policy belongs to the owning-Map PartyBot preflight.
# Spell's remaining helper is limited to cast-instance and resolved-target facts.
direct_damage_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
if ! grep -qF 'IsSupportedPartyBotDirectDamageSpellProfile(spell)' "$direct_damage_preflight"; then
    echo "::error::Direct-damage DBC profile must be checked by PartyBotAI before ordinary Core dispatch."
    exit 1
fi
for direct_damage_profile_fact in \
    'spell->ScriptId != 0' \
    'spell->speed != 0.0f' \
    '!spell->IsDirectDamageSpell()' \
    'spell->IsReflectableSpell()' \
    'spell->IsAreaOfEffectSpell()' \
    'spell->CanTriggerWeaponProcs()' \
    'spell->HasDirectThreatIncreaseEffect()' \
    'spell->EquippedItemClass != -1' \
    'spell->Effect[0] != SPELL_EFFECT_SCHOOL_DAMAGE' \
    'spell->EffectImplicitTargetA[0] != TARGET_UNIT_ENEMY' \
    'spell->EffectChainTarget[0] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$direct_damage_profile_fact" "$direct_damage_preflight"; then
        echo "::error::PartyBotAI direct-damage profile lost a static SpellEntry constraint: $direct_damage_profile_fact"
        exit 1
    fi
done
# Direct-damage DBC/profile and tactical races belong exclusively to the owning-Map
# PartyBot dispatch preflight. Generic PlayerAI/Spell must not retain a second
# direct-damage admission, target-shape, context-capture or pre-impact path.
direct_damage_deferred_symbols='DeferDirectDamageEffectsUntilImpact|OnDirectDamageSpellCastPreImpactAuthorize|directDamageEffectsRequested|CapturePartyBotDeferredDirectDamageImpactContext|IsPartyBotDeferredDirectDamageImpactContextCurrent|IsSafePartyBotDeferredDirectDamageShape|PartyBotDeferredDirectDamage'
if grep -nE "$direct_damage_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Direct damage must use ordinary Core casts after owning-Map Engine preflight; legacy deferred hooks are forbidden."
    exit 1
fi
echo "[CoreBoundary] PASS: direct damage has no generic Core deferred-admission or pre-impact policy path."

# DirectDamage Start transports an Engine-produced identity/assignment receipt.
# Threat budget and action-scoped reservation are handled by PartyBotEngine before
# ExecuteCoreCommand; the action binds AddOwnership and rolls it back on rejection.
direct_damage_start_runtime_block="$(sed -n '/virtual bool StartDirectDamage(/,/virtual bool CanCastCrowdControl(/p' "$command_runtime")"
direct_damage_start_host_block="$(sed -n '/^bool PartyBotAI::StartDirectDamage(/,/^}/p' "$partybot_ai_source")"
direct_damage_start_action_block="$(sed -n '/    ActionExecutionResult ExecuteCoreCommand(/,/    static ActionExecutionResult Reject(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
direct_damage_prepare_block="$(sed -n '/    static bool PrepareGroupRaidStartIdentity(/,/    static void RejectBoundAssignment(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
direct_damage_reject_block="$(sed -n '/    static void RejectBoundAssignment(/,/    static ActionExecutionResult Reject(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
if ! grep -Fq "CoreCommandDirectDamageStartIdentity const&" <<< "$direct_damage_start_runtime_block" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const& identity" "$party_bot_ai_header" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const& identity" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const&" <<< "$direct_damage_start_action_block" ||
   ! grep -Fq "AssignmentResponsibility::AddOwnership" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "GroupRaid::CopyCurrentCompleteGroupRoster" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "GroupRaid::CopyCurrentGroupRaidObservation" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "AssignmentEventKind::BindAction" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "boundAssignment = *matchingAssignment;" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "CoreActionRejected" <<< "$direct_damage_reject_block" ||
   ! grep -Fq "authority->ApplyEvent(rejected)" <<< "$direct_damage_reject_block" ||
   ! grep -Fq "context.coordinator.InvalidateSnapshot()" <<< "$direct_damage_start_action_block" ||
   ! grep -Fq "CanCastDirectDamage(command)" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "identity.ownerBinding.value != me->GetMapBindingGeneration()" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "DoCastSpell(hostile, spell)" <<< "$direct_damage_start_host_block" ||
   grep -nE 'CoreCommandContext|context\.|snapshot\.|PartySnapshotBuilder|DecisionContext dispatchContext|AssessThreatImpactBudget|ReserveDirectDamageThreatRows|GroupRosterRegistry|GroupRaidObservationRegistry|GroupRaidAssignmentAuthorityRegistry|AssignmentEvent|BindAction' <<< "$direct_damage_start_host_block" ||
   grep -Fq "AssessThreatImpactBudget(" <<< "$direct_damage_start_host_block" ||
   grep -Fq "TryReserveThreatImpact(" <<< "$direct_damage_start_host_block" ||
   grep -Fq "ReserveDirectDamageThreatRows" "$partybot_ai_source"; then
    echo "::error::DirectDamage Start must receive an Engine-owned DTO; Engine owns threat reservations and AddOwnership bind/rejection, while the Core host keeps only live preflight and ordinary cast dispatch."
    exit 1
fi
if ! grep -Fq "AssessThreatImpactBudget(" "$engine_source" ||
   ! grep -Fq "TryReserveThreatImpact(" "$engine_source" ||
   ! grep -Fq "ReleaseThreatAction(actionId)" "$engine_source"; then
    echo "::error::PartyBotEngine must retain centralized ThreatBudget, reservation acquisition and action-failure rollback before/after DirectDamage dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: DirectDamage Start uses detached action/assignment identity; Engine owns threat budget/reservation and AddOwnership bind/rollback; owning-Map host retains live checks and ordinary Core DoCastSpell."

# No alternate Spell transaction state or opaque handles may remain.
deferred_state_refs="$(grep -RIlE 'SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$deferred_state_refs" ]]; then
    echo "::error::Deferred Spell state must be completely absent from generic Core and simulator source."
    printf '%s\n' "$deferred_state_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: no deferred Spell state/handle remains in the Core source tree."
echo "[CoreBoundary] PASS: Spell public header and implementation contain no Engine contract imports."

# Engine actions consume spell correlation through the host contract, not the concrete
# PartyBot Map observer implementation. The host performs actor/current-Map/lifetime
# validation before consulting its private SpellRuntimeId registry.
cancel_action="$ROOT/src/game/PlayerBots/Engine/CancelOwnCastAction.h"
if grep -nE 'PartyBotMapObserver\.h|CopyPartyBotSpellActionCorrelation|^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]Map\.h[">]' "$cancel_action"; then
    echo "::error::CancelOwnCastAction must use CoreCommandRuntime and must not depend on the concrete Map observer registry."
    exit 1
fi
if ! grep -q 'CopySpellActionCorrelation' "$ROOT/src/game/PlayerBots/Engine/CoreCommandRuntime.h" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   ! grep -q 'GetLifetimeGeneration' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Spell correlation host adapter is missing its typed value contract or current Map/lifetime validation."
    exit 1
fi
echo "[CoreBoundary] PASS: Engine cancel action obtains SpellRuntimeId correlation through its host interface."

# Simulator fixtures keep the generic spell-correlation contract on the current Map.
# Live object access stays inside explicit Map-owned test actions; the bridge
# itself implements only the scalar CoreCommandRuntime contract.
simulator_runtime="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if ! grep -q 'bool CopySpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'currentMap->GetLifetimeGeneration()' "$simulator_runtime"; then
    echo "::error::SimulatorCoreAdapter must resolve SpellRuntimeId correlation through the bridge and validate the current Map lifetime."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator CoreActionRuntime resolves Spell correlation through the current-Map bridge contract."

# Shaman timed-Heal fixtures must exercise ordinary Core lifecycle.
# Keep their PlayerAI probes passive; no legacy deferred-admission adapter may
# return to the F57b/F57d rank fixtures.
simulator_spell_fixtures="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
f57b_fixture="$(sed -n '/F57b ordinary Core lifecycle:/,/F57c:/p' "$simulator_spell_fixtures")"
f57d_fixture="$(sed -n '/F57d ordinary Core lifecycle:/,/F56ak:/p' "$simulator_spell_fixtures")"
for fixture_name in F57b F57d; do
    fixture_body="$f57b_fixture"
    if [[ "$fixture_name" == "F57d" ]]; then
        fixture_body="$f57d_fixture"
    fi
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$fixture_body"; then
        echo "::error::$fixture_name must prove ordinary Core cast/interrupt lifecycle without the deferred-admission transaction."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: Shaman LHW rank fixtures use passive Core lifecycle observation, not deferred admission."

# The deleted-target projectile fixture needs a deterministic live-target control.
f54g_deleted_fixture="$(sed -n '/F54g deleted-target boundary:/,/F54n:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54g_deleted_fixture" ]] ||
   ! grep -q 'SPELL_ATTR_EX3_ALWAYS_HIT' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedAlwaysHitApplied' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedSavedRootAttributesEx3' <<< "$f54g_deleted_fixture"; then
    echo "::error::F54g deleted-target fixture must force the live control projectile to hit and restore the shared SpellEntry flags."
    exit 1
fi
echo "[CoreBoundary] PASS: F54g delayed-projectile control hit is deterministic and restores the DBC SpellEntry."

f54q_fixture="$(sed -n '/F54q: exercise ordinary Core timed-cast interruption/,/F54r:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54q_fixture" ]] ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls' <<< "$f54q_fixture" ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54q_fixture" ||
   ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$f54q_fixture" ||
   ! grep -q 'gcdCommittedAtPrepare' <<< "$f54q_fixture" ||
   ! grep -q 'gcdResetOnInterrupt' <<< "$f54q_fixture"; then
    echo "::error::F54q must use a passive lifecycle probe and ordinary Core timed-cast interruption, not deferred admission."
    exit 1
fi
echo "[CoreBoundary] PASS: F54q interruption uses ordinary Core timed-cast lifecycle without admission policy."

# Direct-Heal target relation belongs to the owning-Map Bot preflight.
# For a caster-target spell, a different injured member of the same Group must
# be rejected before an ordinary Core Spell is dispatched.
f54n_fixture="$(sed -n '/F54n: the first whole-action Complete case is Desperate Prayer/,/F54o:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54n_fixture" ]] ||
   ! grep -q 'f54nWrongRecipientRejected' <<< "$f54n_fixture" ||
   ! grep -q 'f54nOtherGroupRecipientGuid' <<< "$f54n_fixture" ||
   ! grep -q 'tank->GetGroup() == group.get()' <<< "$f54n_fixture" ||
   ! grep -q 'f54nSnapshot->FindMember(f54nOtherGroupRecipientGuid)' <<< "$f54n_fixture" ||
   ! grep -q 'f54nHealerAI->CanCastDirectHeal(' <<< "$f54n_fixture"; then
    echo "::error::F54n must prove the owning-Map Bot preflight rejects a non-caster same-Group target before Core dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: caster-target Heal recipient policy is enforced by owning-Map Bot preflight before Core dispatch."

# F56an recipient policy must run in the owning-Map Bot preflight, before Core dispatch.
# Anchor both markers to their standalone comments; the diagnostic log line
# repeats the start text and must not open a second sed range through the file tail.
f56an_fixture="$(sed -n '/^[[:space:]]*\/\/ F56an owning-Map Priest Bot direct-Heal preflight:$/,/^[[:space:]]*\/\/ F56ao:/p' "$simulator_spell_fixtures")"
if [[ -z "$f56an_fixture" ]] ||
   ! grep -q 'PartyBotAI' <<< "$f56an_fixture" ||
   ! grep -q 'CanCastDirectHeal' <<< "$f56an_fixture" ||
   ! grep -q 'EstimateSupportedInstantDirectHealThreat' <<< "$f56an_fixture" ||
   ! grep -q 'f56anCastTimeEstimateUnknown' <<< "$f56an_fixture" ||
   ! grep -q 'f56anNoCoreDispatch' <<< "$f56an_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|->CastSpell[[:space:]]*\(|DoCastSpell[[:space:]]*\(|StartDirectHeal[[:space:]]*\(' <<< "$f56an_fixture"; then
    echo "::error::F56an must use owning-Map PartyBotAI preflight, keep cast-time Heal estimation Unknown and dispatch no Core spell."
    exit 1
fi
echo "[CoreBoundary] PASS: F56an Group-recipient policy is checked by PartyBotAI before any Core spell dispatch."

# F54u cross-Map recipient lifecycle must use ordinary Core cast semantics.
# Preserve the real Map transfer and same-Group membership while forbidding
# the old admission adapter and its pre-impact policy callbacks.
f54u_fixture="$(sed -n '/F54u: an ordinary Core cast must lose an explicit recipient/,/^[[:space:]]*f54uPassed =/p' "$simulator_spell_fixtures")"
if [[ -z "$f54u_fixture" ]] ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNoAdmissionCapability' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNativeFailed' <<< "$f54u_fixture" ||
   ! grep -q 'f54uGcdRetainedAfterFailure' <<< "$f54u_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|destinationAdapter|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|f54uAdapter' <<< "$f54u_fixture"; then
    echo "::error::F54u must exercise ordinary Core cross-Map target-loss lifecycle with no deferred-admission adapter."
    exit 1
fi
echo "[CoreBoundary] PASS: F54u cross-Map target-loss fixture uses passive ordinary-Core lifecycle observation, not admission policy."

# F55b–F55d now use ordinary Core Spell semantics with passive value observers.
# The old Group/hostile-snapshot denial adapter must not return to these fixtures.
f55b_fixture="$(sed -n '/^[[:space:]]*\/\/ F55b: remove the caster from its real five-member Group/,/^[[:space:]]*\/\/ F55c: add a third live hostile reference/p' "$simulator_spell_fixtures")"
f55c_fixture="$(sed -n '/^[[:space:]]*\/\/ F55c: add a third live hostile reference/,/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/p' "$simulator_spell_fixtures")"
f55d_fixture="$(sed -n '/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/,/^[[:space:]]*\/\/ F54q: exercise ordinary Core timed-cast interruption/p' "$simulator_spell_fixtures")"
for fixture_name in F55b F55c F55d; do
    fixture_body="$f55b_fixture"
    case "$fixture_name" in
        F55c) fixture_body="$f55c_fixture" ;;
        F55d) fixture_body="$f55d_fixture" ;;
    esac
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmission|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|authorizeSkipped|terminalFailed|noEffects' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'CastSpell(healer, f54nDesperatePrayer, false)' <<< "$fixture_body" ||
       ! grep -q 'countPendingSpellEvent' <<< "$fixture_body" ||
       ! grep -qE 'terminalSucceeded|terminalSuccess' <<< "$fixture_body"; then
        echo "::error::$fixture_name must use ordinary Core Player::CastSpell and passive lifecycle observation; deferred admission/rejection assertions are forbidden."
        exit 1
    fi
done
if ! grep -q 'RemoveMember(f55bCasterGuid, GROUP_LEAVE)' <<< "$f55b_fixture" ||
   ! grep -q 'f55cLateReferenceAdded' <<< "$f55c_fixture" ||
   ! grep -q 'f55cThreatFanoutMatches' <<< "$f55c_fixture" ||
   ! grep -q 'f55dMutationApplied' <<< "$f55d_fixture" ||
   ! grep -q 'f55dThreatFanoutMatches' <<< "$f55d_fixture" ||
   ! grep -q 'f55eStableSnapshotAccepted' <<< "$f55d_fixture"; then
    echo "::error::F55b–F55d ordinary-Core Group/hostile-reference mutation and impact assertions are incomplete."
    exit 1
fi
echo "[CoreBoundary] PASS: F55b–F55d use passive ordinary-Core Heal lifecycle and no deferred admission adapter."

# The simulator must use the same passive ordinary-Core lifecycle as production.
if grep -nE 'dynamic_cast<.*Admission|std::is_base_of<.*Admission' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Simulator fixtures must not probe the retired admission capability."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator spell lifecycle probes are passive and use ordinary Core commands."

echo "[CoreBoundary] Scope is intentionally partial; remaining generic Core touchpoints stay gated by CORE-BOUNDARY-AUDIT.md."


# Compile and execute passive MapRuntimeObserver contract tests.
observer_test_dir="$(mktemp -d)"
trap 'rm -rf "$observer_test_dir"' EXIT
"${CXX:-c++}" -std=c++14 -pthread -I"$ROOT/src/game" \
    "$ROOT/src/game/AI/tests/PlayerDamageObserverTests.cpp" \
    "$ROOT/src/game/AI/PlayerDamageObserver.cpp" \
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp" \
    -o "$observer_test_dir/player-observer-contract-tests"
"$observer_test_dir/player-observer-contract-tests"
echo "[CoreBoundary] PASS: passive observer contract tests"

echo "[CoreBoundary] PASS: ChatHandler PartyBot commands consume PlayerBotMgr settings through public host getters."

# Cooldown expiry is compared on the owning Map clock. A not-yet-updated Map has a
# default TimePoint, so the shared helper falls back to World time and finally Clock::now.
spell_caster_source="$ROOT/src/game/Objects/SpellCaster.cpp"
spell_cooldown_helper="$(sed -n '/^TimePoint SpellCaster::GetCooldownClockTime() const/,/^}/p' "$spell_caster_source")"
spell_gcd_block="$(sed -n '/^void SpellCaster::AddGCD(/,/^}/p' "$spell_caster_source")"
spell_cooldown_block="$(sed -n '/^void SpellCaster::AddCooldown(/,/^}/p' "$spell_caster_source")"
spell_permanent_cooldown_block="$(sed -n '/^bool SpellCaster::IsSpellOnPermanentCooldown(/,/^}/p' "$spell_caster_source")"
spell_lockout_block="$(sed -n '/^void SpellCaster::LockOutSpells(/,/^}/p' "$spell_caster_source")"
spell_expire_block="$(sed -n '/^bool SpellCaster::GetExpireTime(/,/^}/p' "$spell_caster_source")"
if [[ -z "$spell_cooldown_helper" ]] ||
   ! grep -Fq "Map const* const map = GetMap();" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "if (mapNow != TimePoint())" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "TimePoint const worldNow = sWorld.GetCurrentClockTime();" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "Clock::now()" <<<"$spell_cooldown_helper" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_gcd_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_cooldown_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_permanent_cooldown_block" ||
   ! grep -Fq "GetCooldownClockTime()" <<<"$spell_lockout_block" ||
   ! grep -Fq "GetCatCDExpireTime(catExpireTime)" <<<"$spell_expire_block"; then
    echo "::error::SpellCaster cooldown/GCD/permanent/lockout paths must use the shared initialized-Map clock helper."
    exit 1
fi
echo "[CoreBoundary] PASS: SpellCaster cooldown/GCD/permanent/lockout paths use the shared initialized-Map clock helper."

# Player overrides SpellCaster::AddCooldown. It must share the same clock
# for existing-entry checks, permanent/ordinary inserts and cooldown-category GCD.
player_cooldown_block="$(sed -n '/^void Player::AddCooldown(/,/^void Player::RemoveSpellCooldown(/p' "$player_source")"
spell_permanent_cooldown_block="$(sed -n '/^bool SpellCaster::IsSpellOnPermanentCooldown(/,/^}/p' "$spell_caster_source")"
spell_lockout_block="$(sed -n '/^void SpellCaster::LockOutSpells(/,/^}/p' "$spell_caster_source")"
spell_expire_block="$(sed -n '/^bool SpellCaster::GetExpireTime(/,/^}/p' "$spell_caster_source")"
if [[ -z "$player_cooldown_block" ]] ||
   ! grep -Fq "TimePoint const now = GetCooldownClockTime();" <<<"$player_cooldown_block" ||
   ! grep -Fq "cdData->IsSpellCDExpired(now)" <<<"$player_cooldown_block" ||
   ! grep -Fq "cdData->IsCatCDExpired(now)" <<<"$player_cooldown_block" ||
   ! grep -Fq "m_cooldownMap.AddCooldown(now," <<<"$player_cooldown_block" ||
   ! grep -Fq "std::chrono::milliseconds(recTime) + now" <<<"$player_cooldown_block"; then
    echo "::error::Player cooldown insertion/expiry checks and SpellCaster permanent/lockout readers must share the owning Map clock, with World fallback only off-Map."
    exit 1
fi
echo "[CoreBoundary] PASS: Player and SpellCaster cooldown/lockout paths share the owning Map clock."

# Creature overrides SpellCaster::AddCooldown as well; keep it in the same clock domain.
creature_cooldown_block="$(sed -n '/^void Creature::AddCooldown(/,/^time_t Creature::GetRespawnTimeEx(/p' "$creature_source")"
if [[ -z "$creature_cooldown_block" ]] ||
   ! grep -Fq "TimePoint const now = GetCooldownClockTime();" <<<"$creature_cooldown_block" ||
   ! grep -Fq "m_cooldownMap.AddCooldown(now," <<<"$creature_cooldown_block"; then
    echo "::error::Creature cooldown insertion must use the owning Map clock, with World fallback only off-Map."
    exit 1
fi
echo "[CoreBoundary] PASS: Creature cooldown insertion uses the owning Map clock."

# Item-use ownership was moved behind passive MapRuntimeObserver events. Keep
# Bot correlation helpers out of generic Spell and PlayerAI APIs even while
# their separate deferred-spell/admission work remains under audit.
item_use_generic_files=(
    "src/game/Spells/Spell.h"
    "src/game/Spells/Spell.cpp"
    "src/game/AI/PlayerAI.h"
    "src/game/AI/PlayerAI.cpp"
)
for relative_path in "${item_use_generic_files[@]}"; do
    source_file="$ROOT/$relative_path"
    if grep -nE 'PartyBotItemUse|HasPartyBotItemUseCorrelation|GetPartyBotItemUse|OnItemUse(Preparing|ChildPreparing|SlotSkipped|DispatchComplete|ChildFinished|Mutation)' "$source_file"; then
        echo "::error::Bot-specific item-use correlation found in generic Core API: $relative_path"
        exit 1
    fi
done

# Movement correlation is a generic Core request identity and terminal value;
# Engine Action/Encounter identity must stay in the PlayerBots bridge.
movement_generic_files=(
    "$ROOT/src/game/Movement/MotionMaster.h"
    "$ROOT/src/game/Movement/MotionMaster.cpp"
    "$ROOT/src/game/Movement/PointMovementGenerator.h"
    "$ROOT/src/game/Movement/PointMovementGenerator.cpp"
    "$ROOT/src/game/AI/PlayerAI.h"
)
if grep -nE 'MovePointForEngine|EngineActionId|engineEncounterId|OnPointMovementResult|PlayerPointMovementResult|m_engineActionId|m_engineEncounterId|engineArrivalTolerance' "${movement_generic_files[@]}"; then
    echo "::error::Engine-specific movement correlation found in generic Core movement/AI APIs."
    exit 1
fi

# Item-use observation carries actor GUIDs and strong Core identities; the
# bridge resolves the actor on the owning Map thread and revalidates its binding.
item_use_observer_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE '(OnPlayerItemUse|NotifyPlayerItemUse)[A-Za-z]*[[:space:]]*\([[:space:]]*Player[[:space:]]*\*' "${item_use_observer_files[@]}"; then
    echo "::error::Item-use observer APIs must carry actor GUIDs, not borrowed Player pointers."
    exit 1
fi
echo "[CoreBoundary] PASS: item-use observer contracts carry actor GUIDs and Core identities."
if ! grep -q 'value.mapBindingGeneration=mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp" ||
   ! grep -q 'child.mapBindingGeneration=dispatch.mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp" ||
   ! grep -q 'player->GetMapBindingGeneration()==value.mapBindingGeneration' "$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp"; then
    echo "::error::Item-use correlation must capture, propagate and revalidate the Player Map binding generation."
    exit 1
fi
echo "[CoreBoundary] PASS: item-use correlation revalidates Player Map binding generation."


# Spell terminal reporting is value-only: the callback and notifier may not
# borrow Player/Spell objects or expose Engine action identity.
spell_terminal_files=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
)
if grep -nE 'OnPlayerSpellFinished[[:space:]]*\([[:space:]]*(Player|Spell)[[:space:]]*[*&]|NotifyPlayerSpellFinished[[:space:]]*\([[:space:]]*(Player|Spell)[[:space:]]*[*&]' "${spell_terminal_files[@]}"; then
    echo "::error::Spell terminal observer must carry value-only facts, not borrowed Core objects."
    exit 1
fi
if grep -nE 'NotifyPlayerSpellFinished[[:space:]]*\([[:space:]]*\*' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Spell finish must not pass live Core object references to observers."
    exit 1
fi

# Action correlation must live in the bridge/simulator registry, never on Core Spell.
spell_trace_coupling_refs="$(grep -RIlE 'm_partyBotTrace|GetPartyBotTrace|IsPartyBotTrace|SetPartyBotTraceCorrelation|OnPlayerSpellPreparingLegacySimulator|NotifyPlayerSpellPreparingLegacySimulator' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$spell_trace_coupling_refs" ]]; then
    echo "::error::Bot trace identity or borrowed prepare callback escaped Core Spell."
    printf '%s\n' "$spell_trace_coupling_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: Core Spell has no Bot trace identity and no borrowed prepare callback."


# The observer contracts must stay passive: no action admission, authorization,
# pre-impact policy or Engine action identity is allowed in these generic APIs.
observer_headers=(
    "$ROOT/src/game/Maps/MapRuntimeObserver.h"
    "$ROOT/src/game/AI/PlayerDamageObserver.h"
)
if grep -nE 'PartyBot|partybot|PartyCoordinator|ActionId|EncounterId|EngineAction|Admission|Authorize|PreImpact' "${observer_headers[@]}"; then
    echo "::error::A generic Core observer contract contains Bot/Engine policy or identity."
    exit 1
fi

echo "[CoreBoundary] PASS: migrated generic Map/Player/Unit/observer/SpellCaster seams contain no PartyBot policy dependency."
echo "[CoreBoundary] PASS: item-use correlation remains outside generic Spell/PlayerAI APIs."
echo "[CoreBoundary] PASS: movement correlation uses generic Core identities and passive terminal observations."
# The owning-Map snapshot bridge must read Bot spell action identity only
# from its SpellRuntimeId-keyed correlation registry, never from Core Spell fields.
if grep -nE 'GetPartyBotTrace(ActionId|EncounterId|TargetGuid)|IsPartyBotTraceEngineAction' "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"; then
    echo "::error::PartyBotMapObserver must source Spell action metadata from its bridge-owned correlation registry."
    exit 1
fi

echo "[CoreBoundary] PASS: Spell terminal observations contain values only and are not Bot-trace gated."
echo "[CoreBoundary] PASS: in-flight Heal action metadata is sourced from bridge-owned SpellRuntimeId correlation."
# The old Heal-only admission interface and deferred Core Spell transaction
# have been removed. Keep this boundary closed: policy stays in owning-Map Bot
# preflight, while ordinary Core owns cast/impact/GCD/resource/threat semantics.
retired_spell_policy_pattern='PlayerSpellCastAdmission|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|OnDirectDamageSpellCastPreImpactAuthorize|m_partyBotDeferred|SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission|PartyBotSpellAdmission|CapturePartyBotDeferred|IsPartyBotDeferred|CommitPartyBotDeferred|RejectPartyBotDeferred'
retired_spell_policy_refs="$(grep -RIlE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$retired_spell_policy_refs" ]]; then
    echo "::error::Retired spell-admission/deferred transaction symbols returned to game source."
    printf '%s\n' "$retired_spell_policy_refs"
    grep -RInE "$retired_spell_policy_pattern" "$ROOT/src/game/AI" "$ROOT/src/game/Spells" "$ROOT/src/game/PlayerBots" --include='*.h' --include='*.cpp' || true
    exit 1
fi
if [[ -e "$ROOT/src/game/AI/PlayerSpellCastAdmission.h" ]]; then
    echo "::error::The retired PlayerSpellCastAdmission capability header must remain deleted."
    exit 1
fi
echo "[CoreBoundary] PASS: no PlayerSpellCastAdmission API or deferred spell transaction remains in PlayerAI, Spell or PlayerBots."

spell_cpp_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.cpp" | sort || true)"
spell_h_engine_includes="$(grep -oE '"PlayerBots/Engine/[^"]+"' "$ROOT/src/game/Spells/Spell.h" | sort || true)"
if [[ -n "$spell_cpp_engine_includes" || -n "$spell_h_engine_includes" ]] ||
   grep -nE 'PartyBotEngine::|PlayerBots/Engine' "$ROOT/src/game/Spells/Spell.cpp" "$ROOT/src/game/Spells/Spell.h" ||
   grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]([^">]*/)?PlayerBots/Engine/' "$ROOT/src/game/AI/PlayerAI.h" ||
   grep -nF '#include "PlayerAI.h"' "$ROOT/src/game/Spells/Spell.cpp"; then
    echo "::error::Generic Spell must not depend on PlayerAI or PartyBot Engine contracts."
    exit 1
fi
echo "[CoreBoundary] PASS: generic Spell and PlayerAI are independent of PartyBot Engine headers/contracts."

# Crowd Control no longer has a generic Spell deferred-admission or pre-impact
# authorization path. Its exact live target and reservation checks run in the
# owning Bot's CanCast/Start preflight before ordinary Core DoCastSpell.
cc_deferred_symbols='DeferCrowdControlEffectsUntilImpact|OnCrowdControlSpellCastPreImpactAuthorize|crowdControlEffectsRequested|CapturePartyBotDeferredCrowdControl|IsPartyBotDeferredCrowdControl|IsSafePartyBotDeferredCrowdControl'
if grep -nE "$cc_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Crowd Control must stay outside the generic Core deferred Spell transaction."
    exit 1
fi
echo "[CoreBoundary] PASS: Crowd Control uses ordinary Core casts with owning-Map preflight."

# The owning-Map CC preflight must retain the exact static Polymorph profile;
# the old generic Spell shape gate was moved here rather than weakened.
cc_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
for cc_profile_fact in \
    'spell->Effect[1] != SPELL_EFFECT_APPLY_AURA' \
    'spell->EffectApplyAuraName[1] != SPELL_AURA_TRANSFORM' \
    'spell->Effect[2] != SPELL_EFFECT_DISPEL_MECHANIC' \
    'spell->EffectImplicitTargetA[2] != TARGET_UNIT_ENEMY' \
    'spell->EffectRadiusIndex[2] != 0' \
    'spell->EffectChainTarget[2] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$cc_profile_fact" "$cc_preflight"; then
        echo "::error::PartyBotAI CC preflight lost a required static Polymorph profile constraint: $cc_profile_fact"
        exit 1
    fi
done
echo "[CoreBoundary] PASS: owning-Map CC preflight enforces the exact reagent-free Polymorph profile."
if grep -nE 'm_partyBotDeferred|m_deferredCastState' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::CoreCombatSimulator must validate deferred Spell behavior through runtime outcomes, not private Spell storage."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator does not inspect private deferred Spell state."

# Direct-damage DBC policy belongs to the owning-Map PartyBot preflight.
# Spell's remaining helper is limited to cast-instance and resolved-target facts.
direct_damage_preflight="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
if ! grep -qF 'IsSupportedPartyBotDirectDamageSpellProfile(spell)' "$direct_damage_preflight"; then
    echo "::error::Direct-damage DBC profile must be checked by PartyBotAI before ordinary Core dispatch."
    exit 1
fi
for direct_damage_profile_fact in \
    'spell->ScriptId != 0' \
    'spell->speed != 0.0f' \
    '!spell->IsDirectDamageSpell()' \
    'spell->IsReflectableSpell()' \
    'spell->IsAreaOfEffectSpell()' \
    'spell->CanTriggerWeaponProcs()' \
    'spell->HasDirectThreatIncreaseEffect()' \
    'spell->EquippedItemClass != -1' \
    'spell->Effect[0] != SPELL_EFFECT_SCHOOL_DAMAGE' \
    'spell->EffectImplicitTargetA[0] != TARGET_UNIT_ENEMY' \
    'spell->EffectChainTarget[0] > 1' \
    'spell->EffectTriggerSpell[2] != 0' \
    'spell->ReagentCount[index]'; do
    if ! grep -qF "$direct_damage_profile_fact" "$direct_damage_preflight"; then
        echo "::error::PartyBotAI direct-damage profile lost a static SpellEntry constraint: $direct_damage_profile_fact"
        exit 1
    fi
done
# Direct-damage DBC/profile and tactical races belong exclusively to the owning-Map
# PartyBot dispatch preflight. Generic PlayerAI/Spell must not retain a second
# direct-damage admission, target-shape, context-capture or pre-impact path.
direct_damage_deferred_symbols='DeferDirectDamageEffectsUntilImpact|OnDirectDamageSpellCastPreImpactAuthorize|directDamageEffectsRequested|CapturePartyBotDeferredDirectDamageImpactContext|IsPartyBotDeferredDirectDamageImpactContextCurrent|IsSafePartyBotDeferredDirectDamageShape|PartyBotDeferredDirectDamage'
if grep -nE "$direct_damage_deferred_symbols" \
    "$ROOT/src/game/AI/PlayerAI.h" \
    "$ROOT/src/game/Spells/Spell.h" \
    "$ROOT/src/game/Spells/Spell.cpp" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.h" \
    "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Direct damage must use ordinary Core casts after owning-Map Engine preflight; legacy deferred hooks are forbidden."
    exit 1
fi
echo "[CoreBoundary] PASS: direct damage has no generic Core deferred-admission or pre-impact policy path."

# DirectDamage Start transports an Engine-produced identity/assignment receipt.
# Threat budget and action-scoped reservation are handled by PartyBotEngine before
# ExecuteCoreCommand; the action binds AddOwnership and rolls it back on rejection.
direct_damage_start_runtime_block="$(sed -n '/virtual bool StartDirectDamage(/,/virtual bool CanCastCrowdControl(/p' "$command_runtime")"
direct_damage_start_host_block="$(sed -n '/^bool PartyBotAI::StartDirectDamage(/,/^}/p' "$partybot_ai_source")"
direct_damage_start_action_block="$(sed -n '/    ActionExecutionResult ExecuteCoreCommand(/,/    static ActionExecutionResult Reject(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
direct_damage_prepare_block="$(sed -n '/    static bool PrepareGroupRaidStartIdentity(/,/    static void RejectBoundAssignment(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
direct_damage_reject_block="$(sed -n '/    static void RejectBoundAssignment(/,/    static ActionExecutionResult Reject(/p' "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h")"
if ! grep -Fq "CoreCommandDirectDamageStartIdentity const&" <<< "$direct_damage_start_runtime_block" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const& identity" "$party_bot_ai_header" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const& identity" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "CoreCommandDirectDamageStartIdentity const&" <<< "$direct_damage_start_action_block" ||
   ! grep -Fq "AssignmentResponsibility::AddOwnership" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "GroupRaid::CopyCurrentCompleteGroupRoster" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "GroupRaid::CopyCurrentGroupRaidObservation" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "AssignmentEventKind::BindAction" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "boundAssignment = *matchingAssignment;" <<< "$direct_damage_prepare_block" ||
   ! grep -Fq "CoreActionRejected" <<< "$direct_damage_reject_block" ||
   ! grep -Fq "authority->ApplyEvent(rejected)" <<< "$direct_damage_reject_block" ||
   ! grep -Fq "context.coordinator.InvalidateSnapshot()" <<< "$direct_damage_start_action_block" ||
   ! grep -Fq "CanCastDirectDamage(command)" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "identity.ownerBinding.value != me->GetMapBindingGeneration()" <<< "$direct_damage_start_host_block" ||
   ! grep -Fq "DoCastSpell(hostile, spell)" <<< "$direct_damage_start_host_block" ||
   grep -nE 'CoreCommandContext|context\.|snapshot\.|PartySnapshotBuilder|DecisionContext dispatchContext|AssessThreatImpactBudget|ReserveDirectDamageThreatRows|GroupRosterRegistry|GroupRaidObservationRegistry|GroupRaidAssignmentAuthorityRegistry|AssignmentEvent|BindAction' <<< "$direct_damage_start_host_block" ||
   grep -Fq "AssessThreatImpactBudget(" <<< "$direct_damage_start_host_block" ||
   grep -Fq "TryReserveThreatImpact(" <<< "$direct_damage_start_host_block" ||
   grep -Fq "ReserveDirectDamageThreatRows" "$partybot_ai_source"; then
    echo "::error::DirectDamage Start must receive an Engine-owned DTO; Engine owns threat reservations and AddOwnership bind/rejection, while the Core host keeps only live preflight and ordinary cast dispatch."
    exit 1
fi
if ! grep -Fq "AssessThreatImpactBudget(" "$engine_source" ||
   ! grep -Fq "TryReserveThreatImpact(" "$engine_source" ||
   ! grep -Fq "ReleaseThreatAction(actionId)" "$engine_source"; then
    echo "::error::PartyBotEngine must retain centralized ThreatBudget, reservation acquisition and action-failure rollback before/after DirectDamage dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: DirectDamage Start uses detached action/assignment identity; Engine owns threat budget/reservation and AddOwnership bind/rollback; owning-Map host retains live checks and ordinary Core DoCastSpell."

# No alternate Spell transaction state or opaque handles may remain.
deferred_state_refs="$(grep -RIlE 'SpellDeferredCastState|m_deferredCastState|HasDeferredSpellAdmission' "$ROOT/src/game" --include='*.h' --include='*.cpp' | sed "s#^$ROOT/##" | sort || true)"
if [[ -n "$deferred_state_refs" ]]; then
    echo "::error::Deferred Spell state must be completely absent from generic Core and simulator source."
    printf '%s\n' "$deferred_state_refs"
    exit 1
fi
echo "[CoreBoundary] PASS: no deferred Spell state/handle remains in the Core source tree."
echo "[CoreBoundary] PASS: Spell public header and implementation contain no Engine contract imports."

# Engine actions consume spell correlation through the host contract, not the concrete
# PartyBot Map observer implementation. The host performs actor/current-Map/lifetime
# validation before consulting its private SpellRuntimeId registry.
cancel_action="$ROOT/src/game/PlayerBots/Engine/CancelOwnCastAction.h"
if grep -nE 'PartyBotMapObserver\.h|CopyPartyBotSpellActionCorrelation|^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]Map\.h[">]' "$cancel_action"; then
    echo "::error::CancelOwnCastAction must use CoreActionRuntime and must not depend on the concrete Map observer registry."
    exit 1
fi
if ! grep -q 'CopySpellActionCorrelation' "$ROOT/src/game/PlayerBots/Engine/CoreCommandRuntime.h" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp" ||
   ! grep -q 'GetLifetimeGeneration' "$ROOT/src/game/PlayerBots/PartyBotAI.cpp"; then
    echo "::error::Spell correlation host adapter is missing its typed value contract or current Map/lifetime validation."
    exit 1
fi
echo "[CoreBoundary] PASS: Engine cancel action obtains SpellRuntimeId correlation through its host interface."

# The simulator host is also a CoreActionRuntime implementation. Keep it on
# the same typed, current-Map correlation contract instead of silently falling
# back to CoreActionRuntime's fail-closed default.
simulator_runtime="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if ! grep -q 'bool CopySpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'CopyPartyBotSpellActionCorrelation(' "$simulator_runtime" ||
   ! grep -q 'currentMap->GetLifetimeGeneration()' "$simulator_runtime"; then
    echo "::error::SimulatorCoreAdapter must resolve SpellRuntimeId correlation through the bridge and validate the current Map lifetime."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator CoreActionRuntime resolves Spell correlation through the current-Map bridge contract."

# Shaman timed-Heal fixtures must exercise ordinary Core lifecycle.
# Keep their PlayerAI probes passive; no legacy deferred-admission adapter may
# return to the F57b/F57d rank fixtures.
simulator_spell_fixtures="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
f57b_fixture="$(sed -n '/F57b ordinary Core lifecycle:/,/F57c:/p' "$simulator_spell_fixtures")"
f57d_fixture="$(sed -n '/F57d ordinary Core lifecycle:/,/F56ak:/p' "$simulator_spell_fixtures")"
for fixture_name in F57b F57d; do
    fixture_body="$f57b_fixture"
    if [[ "$fixture_name" == "F57d" ]]; then
        fixture_body="$f57d_fixture"
    fi
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmissionPolicy|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$fixture_body"; then
        echo "::error::$fixture_name must prove ordinary Core cast/interrupt lifecycle without the deferred-admission transaction."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: Shaman LHW rank fixtures use passive Core lifecycle observation, not deferred admission."

# The deleted-target projectile fixture needs a deterministic live-target control.
f54g_deleted_fixture="$(sed -n '/F54g deleted-target boundary:/,/F54n:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54g_deleted_fixture" ]] ||
   ! grep -q 'SPELL_ATTR_EX3_ALWAYS_HIT' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedAlwaysHitApplied' <<< "$f54g_deleted_fixture" ||
   ! grep -q 'f54gDeletedSavedRootAttributesEx3' <<< "$f54g_deleted_fixture"; then
    echo "::error::F54g deleted-target fixture must force the live control projectile to hit and restore the shared SpellEntry flags."
    exit 1
fi
echo "[CoreBoundary] PASS: F54g delayed-projectile control hit is deterministic and restores the DBC SpellEntry."

f54q_fixture="$(sed -n '/F54q: exercise ordinary Core timed-cast interruption/,/F54r:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54q_fixture" ]] ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls' <<< "$f54q_fixture" ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54q_fixture" ||
   ! grep -q 'InterruptSpell(CURRENT_GENERIC_SPELL, true)' <<< "$f54q_fixture" ||
   ! grep -q 'gcdCommittedAtPrepare' <<< "$f54q_fixture" ||
   ! grep -q 'gcdResetOnInterrupt' <<< "$f54q_fixture"; then
    echo "::error::F54q must use a passive lifecycle probe and ordinary Core timed-cast interruption, not deferred admission."
    exit 1
fi
echo "[CoreBoundary] PASS: F54q interruption uses ordinary Core timed-cast lifecycle without admission policy."

# Direct-Heal target relation belongs to the owning-Map Bot preflight.
# For a caster-target spell, a different injured member of the same Group must
# be rejected before an ordinary Core Spell is dispatched.
f54n_fixture="$(sed -n '/F54n: the first whole-action Complete case is Desperate Prayer/,/F54o:/p' "$simulator_spell_fixtures")"
if [[ -z "$f54n_fixture" ]] ||
   ! grep -q 'f54nWrongRecipientRejected' <<< "$f54n_fixture" ||
   ! grep -q 'f54nOtherGroupRecipientGuid' <<< "$f54n_fixture" ||
   ! grep -q 'tank->GetGroup() == group.get()' <<< "$f54n_fixture" ||
   ! grep -q 'f54nSnapshot->FindMember(f54nOtherGroupRecipientGuid)' <<< "$f54n_fixture" ||
   ! grep -q 'f54nHealerAI->CanCastDirectHeal(' <<< "$f54n_fixture"; then
    echo "::error::F54n must prove the owning-Map Bot preflight rejects a non-caster same-Group target before Core dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: caster-target Heal recipient policy is enforced by owning-Map Bot preflight before Core dispatch."

# F56an recipient policy must run in the owning-Map Bot preflight, before Core dispatch.
# Anchor both markers to their standalone comments; the diagnostic log line
# repeats the start text and must not open a second sed range through the file tail.
f56an_fixture="$(sed -n '/^[[:space:]]*\/\/ F56an owning-Map Priest Bot direct-Heal preflight:$/,/^[[:space:]]*\/\/ F56ao:/p' "$simulator_spell_fixtures")"
if [[ -z "$f56an_fixture" ]] ||
   ! grep -q 'PartyBotAI' <<< "$f56an_fixture" ||
   ! grep -q 'CanCastDirectHeal' <<< "$f56an_fixture" ||
   ! grep -q 'EstimateSupportedInstantDirectHealThreat' <<< "$f56an_fixture" ||
   ! grep -q 'f56anCastTimeEstimateUnknown' <<< "$f56an_fixture" ||
   ! grep -q 'f56anNoCoreDispatch' <<< "$f56an_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|->CastSpell[[:space:]]*\(|DoCastSpell[[:space:]]*\(|StartDirectHeal[[:space:]]*\(' <<< "$f56an_fixture"; then
    echo "::error::F56an must use owning-Map PartyBotAI preflight, keep cast-time Heal estimation Unknown and dispatch no Core spell."
    exit 1
fi
echo "[CoreBoundary] PASS: F56an Group-recipient policy is checked by PartyBotAI before any Core spell dispatch."

# F54u cross-Map recipient lifecycle must use ordinary Core cast semantics.
# Preserve the real Map transfer and same-Group membership while forbidding
# the old admission adapter and its pre-impact policy callbacks.
f54u_fixture="$(sed -n '/F54u: an ordinary Core cast must lose an explicit recipient/,/^[[:space:]]*f54uPassed =/p' "$simulator_spell_fixtures")"
if [[ -z "$f54u_fixture" ]] ||
   ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNoAdmissionCapability' <<< "$f54u_fixture" ||
   ! grep -q 'f54uNativeFailed' <<< "$f54u_fixture" ||
   ! grep -q 'f54uGcdRetainedAfterFailure' <<< "$f54u_fixture" ||
   grep -nE 'SimulatorDeferredSpellAdmissionAI|destinationAdapter|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|f54uAdapter' <<< "$f54u_fixture"; then
    echo "::error::F54u must exercise ordinary Core cross-Map target-loss lifecycle with no deferred-admission adapter."
    exit 1
fi
echo "[CoreBoundary] PASS: F54u cross-Map target-loss fixture uses passive ordinary-Core lifecycle observation, not admission policy."

# F55b–F55d now use ordinary Core Spell semantics with passive value observers.
# The old Group/hostile-snapshot denial adapter must not return to these fixtures.
f55b_fixture="$(sed -n '/^[[:space:]]*\/\/ F55b: remove the caster from its real five-member Group/,/^[[:space:]]*\/\/ F55c: add a third live hostile reference/p' "$simulator_spell_fixtures")"
f55c_fixture="$(sed -n '/^[[:space:]]*\/\/ F55c: add a third live hostile reference/,/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/p' "$simulator_spell_fixtures")"
f55d_fixture="$(sed -n '/^[[:space:]]*\/\/ F55d: keep the same two hostile GUIDs/,/^[[:space:]]*\/\/ F54q: exercise ordinary Core timed-cast interruption/p' "$simulator_spell_fixtures")"
for fixture_name in F55b F55c F55d; do
    fixture_body="$f55b_fixture"
    case "$fixture_name" in
        F55c) fixture_body="$f55c_fixture" ;;
        F55d) fixture_body="$f55d_fixture" ;;
    esac
    if [[ -z "$fixture_body" ]] ||
       grep -nE 'SimulatorDeferredSpellAdmissionAI|PlayerSpellCastAdmission|OnSpellCastAdmissionIntent|OnSpellCastPreImpactAuthorize|intentCalls|authorizeCalls|authorizeSkipped|terminalFailed|noEffects' <<< "$fixture_body" ||
       ! grep -q 'SimulatorSpellLifecycleProbeAI' <<< "$fixture_body" ||
       ! grep -q 'CastSpell(healer, f54nDesperatePrayer, false)' <<< "$fixture_body" ||
       ! grep -q 'countPendingSpellEvent' <<< "$fixture_body" ||
       ! grep -qE 'terminalSucceeded|terminalSuccess' <<< "$fixture_body"; then
        echo "::error::$fixture_name must use ordinary Core Player::CastSpell and passive lifecycle observation; deferred admission/rejection assertions are forbidden."
        exit 1
    fi
done
if ! grep -q 'RemoveMember(f55bCasterGuid, GROUP_LEAVE)' <<< "$f55b_fixture" ||
   ! grep -q 'f55cLateReferenceAdded' <<< "$f55c_fixture" ||
   ! grep -q 'f55cThreatFanoutMatches' <<< "$f55c_fixture" ||
   ! grep -q 'f55dMutationApplied' <<< "$f55d_fixture" ||
   ! grep -q 'f55dThreatFanoutMatches' <<< "$f55d_fixture" ||
   ! grep -q 'f55eStableSnapshotAccepted' <<< "$f55d_fixture"; then
    echo "::error::F55b–F55d ordinary-Core Group/hostile-reference mutation and impact assertions are incomplete."
    exit 1
fi
echo "[CoreBoundary] PASS: F55b–F55d use passive ordinary-Core Heal lifecycle and no deferred admission adapter."

# The simulator must use the same passive ordinary-Core lifecycle as production.
if grep -nE 'dynamic_cast<.*Admission|std::is_base_of<.*Admission' "$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"; then
    echo "::error::Simulator fixtures must not probe the retired admission capability."
    exit 1
fi
echo "[CoreBoundary] PASS: simulator spell lifecycle probes are passive and use ordinary Core commands."

echo "[CoreBoundary] Scope is intentionally partial; remaining generic Core touchpoints stay gated by CORE-BOUNDARY-AUDIT.md."


# Compile and execute passive MapRuntimeObserver contract tests.
observer_test_dir="$(mktemp -d)"
trap 'rm -rf "$observer_test_dir"' EXIT
"${CXX:-c++}" -std=c++14 -pthread -I"$ROOT/src/game" \
    "$ROOT/src/game/AI/tests/PlayerDamageObserverTests.cpp" \
    "$ROOT/src/game/AI/PlayerDamageObserver.cpp" \
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp" \
    -o "$observer_test_dir/player-observer-contract-tests"
"$observer_test_dir/player-observer-contract-tests"

stop_point_action="$ROOT/src/game/PlayerBots/Engine/StopPointMovementAction.h"
stop_point_dto="$(sed -n '/^struct CoreCommandPointMovementIdentity/,/^};/p' "$decision_context")"
stop_point_getter="$(sed -n '/CoreCommandPointMovementIdentity GetCoreCommandPointMovementIdentity()/,/^    }/p' "$decision_context")"
production_stop_point_block="$(sed -n '/bool PartyBotAI::OwnsPointMovementRequest(/,/void PartyBotAI::OnPointMovementFinished(/p' "$partybot_ai_source")"
runtime_stop_point_block="$(sed -n '/virtual CoreCommandResult InspectStopPointMovement(/,/A direct MainTank-assist intent/p' "$command_runtime")"
stop_point_fixture_contexts="$(
    sed -n '/DecisionContext stopPointBridgeContext(/,/ActionId const moveToStopActionA/p' "$core_combat_simulator_source"
    sed -n '/DecisionContext stopPointContextA(/,/DecisionReport stopPointReportA/p' "$core_combat_simulator_source"
    sed -n '/DecisionContext legacyPointContext(/,/DecisionReport legacyPointReport/p' "$core_combat_simulator_source"
    sed -n '/DecisionContext stopPointContextC(/,/DecisionReport stopPointReportC/p' "$core_combat_simulator_source"
)"
if ! grep -Fq "OwnsPointMovementRequest(" "$command_runtime" ||
   ! grep -Fq "InspectStopPointMovement(" "$command_runtime" ||
   ! grep -Fq "StartStopPointMovement(" "$command_runtime" ||
   ! grep -Fq "CoreCommandPointMovementIdentity const&" "$command_runtime" ||
   ! grep -Fq "PartyBotEngine::CoreCommandPointMovementIdentity const& identity" "$partybot_ai_header" ||
   ! grep -Fq "CoreCommandActorIdentity actor;" <<<"$stop_point_dto" ||
   ! grep -Fq "std::uint64_t requestIdentity = 0;" <<<"$stop_point_dto" ||
   ! grep -Fq "std::uint32_t pointId = 0;" <<<"$stop_point_dto" ||
   ! grep -Fq "std::uint64_t encounterId = 0;" <<<"$stop_point_dto" ||
   ! grep -Fq "identity.encounterId = encounter.encounterId;" <<<"$stop_point_getter" ||
   ! grep -Fq "identity.encounterActive = encounter.active;" <<<"$stop_point_getter" ||
   ! grep -Fq "GetCoreCommandPointMovementIdentity()" "$stop_point_action" ||
   grep -nE 'CoreCommandContext|GetCoreCommandContext' "$stop_point_action" ||
   grep -nE 'CoreCommandContext|context\.|CoreCommandCoordinator' <<<"$production_stop_point_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$runtime_stop_point_block" ||
   ! grep -Fq "PartyBotEngine::GetPartyCoordinatorEncounterView(" <<<"$production_stop_point_block" ||
   ! grep -Fq "encounter.encounterId != identity.encounterId" <<<"$production_stop_point_block" ||
   ! grep -Fq "encounter.groupId != m_partyCoordinatorGroupId" <<<"$production_stop_point_block" ||
   ! grep -Fq "encounter.mapId != identity.encounterMapId" <<<"$production_stop_point_block" ||
   ! grep -Fq "encounter.instanceId != identity.encounterInstanceId" <<<"$production_stop_point_block" ||
   grep -Fq "m_partyCoordinator->GetEncounterId()" <<<"$production_stop_point_block" ||
   ! grep -Fq "GetLifetimeGeneration()" <<<"$production_stop_point_block" ||
   ! grep -Fq "GetMapBindingGeneration()" <<<"$production_stop_point_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$production_stop_point_block" ||
   ! grep -Fq "GetRuntimeRequestIdentity()" <<<"$production_stop_point_block" ||
   ! grep -Fq "TestStopPointMovementActionUsesResolverFreeCommand" "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp" ||
   [[ "$(grep -Fc '&engineActionAI, nullptr, &engineActionAI);' <<<"$stop_point_fixture_contexts")" -ne 4 ]] ||
   grep -Fq '&engineActionAI, nullptr, &engineActionAI, &engineActionAI);' <<<"$stop_point_fixture_contexts"; then
    echo "::error::StopPointMovement must send a detached actor/request/encounter identity; the owning-Map host must retain request lifetime/binding checks and exact native generator expiry."
    exit 1
fi
echo "[CoreBoundary] PASS: StopPointMovement uses detached request/encounter identity; the host retains live request, binding, Map lifetime and native expiry validation."

stop_chase_action="$ROOT/src/game/PlayerBots/Engine/StopChaseAction.h"
runtime_stop_chase_block="$(sed -n '/virtual CoreCommandResult InspectStopChase(/,/virtual CoreCommandResult InspectStopStaleChase(/p' "$command_runtime")"
production_stop_chase_block="$(sed -n '/PartyBotAI::InspectStopChase(/,/PartyBotAI::InspectStopStaleChase(/p' "$partybot_ai_source")"
simulator_stop_chase_block="$(sed -n '/CoreCommandResult InspectStopChase(/,/CoreCommandResult InspectStopStaleChase(/p' "$core_combat_simulator_source")"
stop_chase_fixture="$(sed -n '/bool RunEngineCoreStopChaseSmokeTest(Map& map)/,/bool RunEngineCoreMoveDistanceSmokeTest(Map& map)/p' "$core_combat_simulator_source")"
if ! grep -Fq "InspectStopChase(" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid) const" <<<"$runtime_stop_chase_block" ||
   ! grep -Fq "StartStopChase(" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid)" <<<"$runtime_stop_chase_block" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_source" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity" <<<"$simulator_stop_chase_block" ||
   grep -Fq "CoreCommandContext" <<<"$production_stop_chase_block" ||
   grep -Fq "context." <<<"$production_stop_chase_block" ||
   grep -Fq "CoreCommandContext" <<<"$simulator_stop_chase_block" ||
   grep -Fq "context." <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$production_stop_chase_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$production_stop_chase_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "InspectStopChase" "$partybot_ai_header" ||
   ! grep -Fq "StartStopChase" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectStopChase" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartStopChase" "$partybot_ai_source" ||
   ! grep -Fq "InspectStopChase(" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "StartStopChase(" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$production_stop_chase_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$simulator_stop_chase_block" ||
   ! grep -Fq "GetThreatManager()" <<<"$production_stop_chase_block" ||
   ! grep -Fq "GetAttackers()" <<<"$production_stop_chase_block" ||
   ! grep -Fq "UNIT_STATE_MELEE_ATTACKING" <<<"$production_stop_chase_block" ||
   ! grep -Fq "CHASE_MOTION_TYPE" <<<"$simulator_stop_chase_block" ||
   [[ "$(grep -Fc '&actionRuntime, nullptr, &actionRuntime)' <<<"$stop_chase_fixture")" -ne 4 ]] ||
   ! grep -Fq '"[PartyBotSimulator] StopChaseAction: registered=%u selected=%u followStackedBefore=%u stopped=%u followDropped=%u statePreserved=%u staleRejected=%u pointRejected=%u pointRestored=%u victimRaceRejected=%u cleanup=%u."' <<<"$stop_chase_fixture" ||
   grep -Fq '&actionRuntime, nullptr, &actionRuntime, &actionRuntime)' <<<"$stop_chase_fixture" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|MotionMaster|MovementGenerator|ChaseMovementGenerator|FollowMovementGenerator|MovementExpired|GetMotionMaster|AttackStop|CombatStop|GetVictim|GetTargetGuid|GetThreatManager|#include "[^"]*(Player|Unit|Map|Spell|Creature)[.]h"' "$stop_chase_action"; then
    echo "::error::StopChaseAction must be a resolver-free GUID command; owning-Map hosts own Chase/Follow stack inspection, native expiry and full combat/threat/spell state-preservation checks."
    exit 1
fi
echo "[CoreBoundary] PASS: StopChaseAction is resolver-free; production and simulator hosts preserve Chase/Follow expiry semantics and reject unrelated/stale movement."

for stop_chase_source_required in \
    "registered=1" "selected=1" "followStackedBefore=1" "stopped=1" \
    "followDropped=1" "statePreserved=1" "staleRejected=1" \
    "pointRejected=1" "pointRestored=1" "victimRaceRejected=1" "cleanup=1"; do
    if ! grep -Fq "\"$stop_chase_source_required\"" "$simulator_runner"; then
        echo "::error::Trusted simulator runner is missing StopChase field assertion $stop_chase_source_required."
        exit 1
    fi
done


for stop_chase_required in \
    "[PartyBotSimulator] StopChaseAction:" "followStackedBefore=1" \
    "followDropped=1" "statePreserved=1" "staleRejected=1" \
    "pointRejected=1" "pointRestored=1" "victimRaceRejected=1" \
    "cleanup=1"; do
    if ! grep -Fq "$stop_chase_required" "$simulator_runner"; then
        echo "::error::Trusted simulator runner is missing StopChase fixture assertion $stop_chase_required."
        exit 1
    fi
done

stop_stale_chase_action="$ROOT/src/game/PlayerBots/Engine/StopStaleChaseAction.h"
stop_stale_chase_pure_test="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
production_stop_stale_chase_block="$(sed -n '/PartyBotAI::InspectStopStaleChase(/,/PartyBotAI::InspectStopFollowing(/p' "$partybot_ai_source")"
simulator_stop_stale_chase_block="$(sed -n '/CoreCommandResult InspectStopStaleChase(/,/CoreCommandResult InspectStopFollowing(/p' "$core_combat_simulator_source")"
stop_stale_chase_fixture="$(sed -n '/bool RunEngineCoreStopStaleChaseActionSmokeTest(Map& map)/,/bool RunEngineCoreStopChaseSmokeTest(Map& map)/p' "$core_combat_simulator_source")"
stop_stale_chase_pure_test_block="$(sed -n '/void TestStopStaleChaseActionUsesResolverFreeCommand()/,/void TestStopPointMovementActionUsesResolverFreeCommand()/p' "$stop_stale_chase_pure_test")"
if ! grep -Fq "InspectStopStaleChase" "$command_runtime" ||
   ! grep -Fq "StartStopStaleChase" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid, Guid) const" "$command_runtime" ||
   ! grep -Fq "CoreCommandActorIdentity const&, Guid, Guid)" "$command_runtime" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotEngine::CoreCommandActorIdentity const& actorIdentity" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "CoreCommandActorIdentity const& actorIdentity, Guid expectedVictimGuid" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "expectedStaleChaseGuid" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "expectedStaleChaseGuid" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "liveVictimGuid != expectedVictimGuid" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "liveVictimGuid != expectedVictimGuid" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "actorIdentity.botMapId != actorIdentity.mapId" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "actorIdentity.botInstanceId != actorIdentity.instanceId" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "MovementExpired(false)" <<<"$simulator_stop_stale_chase_block" ||
   ! grep -Fq "GetThreatManager()" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "GetAttackers()" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "UNIT_STATE_MELEE_ATTACKING" <<<"$production_stop_stale_chase_block" ||
   ! grep -Fq "observedStopStaleChaseVictimGuid == bot.victimGuid" <<<"$stop_stale_chase_pure_test_block" ||
   ! grep -Fq "observedStopStaleChaseBotMapId == bot.mapId" <<<"$stop_stale_chase_pure_test_block" ||
   ! grep -Fq "observedStopStaleChaseBotInstanceId == bot.instanceId" <<<"$stop_stale_chase_pure_test_block" ||
   ! grep -Fq "observedStopStaleChaseOnline == bot.online" <<<"$stop_stale_chase_pure_test_block" ||
   ! grep -Fq "observedStopStaleChaseAlive == bot.alive" <<<"$stop_stale_chase_pure_test_block" ||
   [[ "$(grep -Fc '&actionRuntime);' <<<"$stop_stale_chase_fixture")" -ne 4 ]] ||
   grep -Fq '&actionRuntime, &actionRuntime);' <<<"$stop_stale_chase_fixture" ||
   grep -nE 'CoreCommandContext|GetCoreCommandContext|CoreActionResolver|CoreActionResolution|MotionMaster|MovementGenerator|ChaseMovementGenerator|FollowMovementGenerator|MovementExpired|GetMotionMaster|AttackStop|CombatStop|GetVictim|GetTargetGuid|GetThreatManager|#include "[^"]*(Player|Unit|Map|Spell|Creature)[.]h"' "$stop_stale_chase_action"; then
    echo "::error::StopStaleChaseAction must carry detached actor identity plus expected victim/stale-Chase GUIDs; production and simulator hosts must revalidate both live targets, identity, and movement/combat postconditions."
    exit 1
fi
echo "[CoreBoundary] PASS: StopStaleChaseAction uses detached actor identity plus two snapshot GUIDs; owning-Map hosts preserve the live victim while expiring only the stale Chase."

chase_target_action="$ROOT/src/game/PlayerBots/Engine/ChaseTargetAction.h"
engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
production_chase_target_block="$(sed -n '/PartyBotAI::InspectChaseTarget(/,/PartyBotAI::InspectStopChase(/p' "$partybot_ai_source")"
simulator_chase_target_block="$(sed -n '/CoreCommandResult InspectChaseTarget(/,/CoreCommandResult InspectStopChase(/p' "$core_combat_simulator_source")"
chase_target_fixture="$(sed -n '/bool RunEngineCoreChaseTargetSmokeTest(Map& map)/,/bool RunEngineCoreStopStaleChaseActionSmokeTest(Map& map)/p' "$core_combat_simulator_source")"
chase_target_pure_test="$(sed -n '/void TestChaseTargetActionUsesResolverFreeCommand()/,/void TestStopChaseActionUsesResolverFreeCommand()/p' "$engine_tests")"
if ! grep -Fq "InspectChaseTarget" "$command_runtime" ||
   ! grep -Fq "StartChaseTarget" "$command_runtime" ||
   ! grep -Fq "InspectChaseTarget" "$partybot_ai_header" ||
   ! grep -Fq "StartChaseTarget" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectChaseTarget" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartChaseTarget" "$partybot_ai_source" ||
   ! grep -Fq "InspectChaseTarget(" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "StartChaseTarget(" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "MoveChase(target, chaseDistance, chaseAngle)" <<<"$production_chase_target_block" ||
   ! grep -Fq "MoveChase(target, chaseDistance, chaseAngle)" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "CHASE_MOTION_TYPE" <<<"$production_chase_target_block" ||
   ! grep -Fq "CHASE_MOTION_TYPE" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "CanReachWithMeleeAutoAttack(target)" <<<"$production_chase_target_block" ||
   ! grep -Fq "CanReachWithMeleeAutoAttack(target)" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "chase_target_follow_target_stale" <<<"$production_chase_target_block" ||
   ! grep -Fq "chase_target_follow_target_stale" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "UNIT_STATE_CAN_NOT_MOVE" <<<"$production_chase_target_block" ||
   ! grep -Fq "UNIT_STATE_CAN_NOT_MOVE" <<<"$simulator_chase_target_block" ||
   ! grep -Fq "GetCurrentSpell" <<<"$production_chase_target_block" ||
   ! grep -Fq "GetCurrentSpell" <<<"$simulator_chase_target_block" ||
   [[ "$(grep -Fc '&actionRuntime);' <<<"$chase_target_fixture")" -lt 7 ]] ||
   grep -Fq '&actionRuntime, &actionRuntime);' <<<"$chase_target_fixture" ||
   ! grep -Fq "TestChaseTargetActionUsesResolverFreeCommand();" "$engine_tests" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|ResolveUnitContext|MotionMaster|MovementGenerator|ChaseMovementGenerator|FollowMovementGenerator|MoveChase|GetMotionMaster|CanAttack|GetVictim|GetMap|GetCurrentSpell|HasUnitState|#include "[^"]*(Player|Unit|Map|Spell|Creature)[.]h"' "$chase_target_action"; then
    echo "::error::ChaseTargetAction must be a resolver-free GUID/scalar command; production and simulator owning-Map hosts must preserve Chase/Follow, melee reach, movement and cast safety."
    exit 1
fi
echo "[CoreBoundary] PASS: ChaseTargetAction is resolver-free; owning-Map hosts own live preflight and native MoveChase, with regressions for Follow, reachability, movement and cast safety."

echo "[CoreBoundary] PASS: passive observer contract tests"


move_distance_action="$ROOT/src/game/PlayerBots/Engine/MoveDistanceAction.h"
move_distance_production_block="$(sed -n '/PartyBotAI::InspectMoveDistance(/,/PartyBotAI::InspectChaseTarget(/p' "$partybot_ai_source")"
move_distance_simulator_block="$(sed -n '/CoreCommandResult InspectMoveDistance(/,/CoreCommandResult InspectChaseTarget(/p' "$core_combat_simulator_source")"
move_distance_fixture="$(sed -n '/bool RunEngineCoreMoveDistanceSmokeTest(Map& map)/,/bool RunEngineCoreDpsAssistSmokeTest(Map& map)/p' "$core_combat_simulator_source")"
move_distance_pure_test="$(sed -n '/void TestMoveDistanceActionUsesResolverFreeCommand()/,/void TestChaseTargetActionUsesResolverFreeCommand()/p' "$engine_tests")"
if ! grep -Fq "InspectMoveDistance" "$command_runtime" ||
   ! grep -Fq "StartMoveDistance" "$command_runtime" ||
   ! grep -Fq "InspectMoveDistance" "$partybot_ai_header" ||
   ! grep -Fq "StartMoveDistance" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectMoveDistance" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartMoveDistance" "$partybot_ai_source" ||
   ! grep -Fq "InspectMoveDistance(" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "StartMoveDistance(" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "MoveDistance(target, distance)" <<<"$move_distance_production_block" ||
   ! grep -Fq "MoveDistance(target, distance)" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "DISTANCING_MOTION_TYPE" <<<"$move_distance_production_block" ||
   ! grep -Fq "DISTANCING_MOTION_TYPE" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "preservedMovementRemains" <<<"$move_distance_production_block" ||
   ! grep -Fq "preservedMovementRemains" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "move_distance_follow_target_stale" <<<"$move_distance_production_block" ||
   ! grep -Fq "move_distance_follow_target_stale" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "move_distance_chase_does_not_match_current_victim" <<<"$move_distance_production_block" ||
   ! grep -Fq "move_distance_chase_does_not_match_current_victim" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "GetCurrentSpell" <<<"$move_distance_production_block" ||
   ! grep -Fq "GetCurrentSpell" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "move_distance_actor_position_invalid" <<<"$move_distance_production_block" ||
   ! grep -Fq "move_distance_actor_position_invalid" <<<"$move_distance_simulator_block" ||
   ! grep -Fq "MaNGOS::IsValidMapCoord" <<<"$move_distance_production_block" ||
   ! grep -Fq "MaNGOS::IsValidMapCoord" <<<"$move_distance_simulator_block" ||
   [[ "$(grep -Fc '&actionRuntime);' <<<"$move_distance_fixture")" -ne 4 ]] ||
   grep -Fq '&actionRuntime, &actionRuntime);' <<<"$move_distance_fixture" ||
   ! grep -Fq "TestMoveDistanceActionUsesResolverFreeCommand();" "$engine_tests" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|ResolveUnitContext|MotionMaster|MovementGenerator|ChaseMovementGenerator|FollowMovementGenerator|(^|[^[:alnum:]_])MoveDistance[[:space:]]*\(|GetMotionMaster|CanAttack|GetVictim|GetMap|GetCurrentSpell|HasUnitState|IsValidMapCoord|#include "[^"]*(Player|Unit|Map|Spell|Creature)[.]h"' "$move_distance_action"; then
    echo "::error::MoveDistanceAction must be a resolver-free GUID/distance command; owning-Map hosts must preserve native Distancing stacking, exact underlying-generator restore and movement safety."
    exit 1
fi
echo "[CoreBoundary] PASS: MoveDistanceAction is resolver-free; owning-Map hosts own geometry and native MoveDistance, preserving the exact underlying Chase/Follow generator."


move_point_action="$ROOT/src/game/PlayerBots/Engine/MovePointAction.h"
move_point_dto="$(sed -n '/^struct CoreCommandMovePointIdentity/,/^};/p' "$decision_context")"
move_point_getter="$(sed -n '/CoreCommandMovePointIdentity GetCoreCommandMovePointIdentity(/,/^    }/p' "$decision_context")"
move_point_runtime_block="$(sed -n '/virtual bool BindPointMovementRequest(/,/virtual CoreCommandResult InspectStopPointMovement(/p' "$command_runtime")"
move_point_host_decl_block="$(sed -n '/bool BindPointMovementRequest(/,/CoreCommandResult InspectStopPointMovement(/p' "$partybot_ai_header")"
move_point_bind_block="$(sed -n '/bool PartyBotAI::BindPointMovementRequest(/,/void PartyBotAI::ClearPendingPointMovementRequest(/p' "$partybot_ai_source")"
move_point_production_block="$(sed -n '/PartyBotAI::InspectMovePoint(/,/PartyBotEngine::CoreCommandResult PartyBotAI::InspectMoveDistance(/p' "$partybot_ai_source")"
move_point_start_block="$(sed -n '/PartyBotAI::StartMovePoint(/,/PartyBotEngine::CoreCommandResult PartyBotAI::InspectMoveDistance(/p' "$partybot_ai_source")"
move_point_terminal_block="$(sed -n '/void PartyBotAI::OnPointMovementFinished(/,/void PartyBotAI::OnEngineActionEvent(/p' "$partybot_ai_source")"
move_point_sim_fixture="$(sed -n '/bool const movementTerminalListenerRegistered =/,/\/\/ F43: cancellation is bound to the exact Engine-owned point movement/p' "$core_combat_simulator_source")"
move_point_pure_test="$(sed -n '/void TestMovePointActionUsesResolverFreeCommand()/,/void TestMoveDistanceActionUsesResolverFreeCommand()/p' "$engine_tests")"
move_point_sim_bind_block="$(sed -n '/bool StartSimulatorTrackedPointMovement(/,/class SimulatorStopPointMovementTrigger/p' "$core_combat_simulator_source")"
move_point_sim_stop_trigger_block="$(sed -n '/class SimulatorStopPointMovementTrigger/,/class SimulatorSelectHostileTargetTrigger/p' "$core_combat_simulator_source")"
move_point_sim_player_block="$(sed -n '/class SimulatorCorePlayerPointMoveAction/,/class SimulatorCorePlayerHealAction/p' "$core_combat_simulator_source")"
cancel_point_runtime_block="$(sed -n '/virtual void CancelPointMovementRequest(/,/virtual bool OwnsPointMovementRequest(/p' "$command_runtime")"
cancel_point_host_decl_block="$(sed -n '/void CancelPointMovementRequest(/,/bool OwnsPointMovementRequest(/p' "$partybot_ai_header")"
cancel_point_host_impl_block="$(sed -n '/void PartyBotAI::CancelPointMovementRequest(/,/bool PartyBotAI::OwnsPointMovementRequest(/p' "$partybot_ai_source")"
if ! grep -Fq "virtual void CancelPointMovementRequest(std::uint64_t)" <<<"$cancel_point_runtime_block" ||
   grep -Fq "CoreCommandContext" <<<"$cancel_point_runtime_block" ||
   ! grep -Fq "void CancelPointMovementRequest(std::uint64_t requestIdentity) final;" <<<"$cancel_point_host_decl_block" ||
   grep -Fq "CoreCommandContext" <<<"$cancel_point_host_decl_block" ||
   ! grep -Fq "m_pendingPointMovementRequests.erase(requestIdentity)" <<<"$cancel_point_host_impl_block" ||
   grep -Fq "CoreCommandContext" <<<"$cancel_point_host_impl_block" ||
   [[ "$(grep -oF 'CancelPointMovementRequest(requestIdentity)' <<<"$move_point_start_block" | wc -l | tr -d ' ')" != "2" ]] ||
   grep -Fq "CancelPointMovementRequest(context" "$core_combat_simulator_source" ||
   [[ "$(grep -oF 'CancelPointMovementRequest(requestIdentity)' "$core_combat_simulator_source" | wc -l | tr -d ' ')" != "2" ]] ||
   ! grep -Fq "InspectMovePoint" "$command_runtime" ||
   ! grep -Fq "StartMovePoint" "$command_runtime" ||
   ! grep -Fq "CoreCommandMovePointIdentity const&" <<<"$move_point_runtime_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$move_point_runtime_block" ||
   ! grep -Fq "InspectMovePoint" "$partybot_ai_header" ||
   ! grep -Fq "StartMovePoint" "$partybot_ai_header" ||
   ! grep -Fq "PartyBotAI::InspectMovePoint" "$partybot_ai_source" ||
   ! grep -Fq "PartyBotAI::StartMovePoint" "$partybot_ai_source" ||
   ! grep -Fq "CoreCommandMovePointIdentity const&" <<<"$move_point_host_decl_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$move_point_host_decl_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$move_point_bind_block" ||
   grep -nE 'CoreCommandContext|context\.' <<<"$move_point_production_block" ||
   grep -nE 'CoreCommandContext|GetCoreCommandContext' "$move_point_action" ||
   ! grep -Fq "GenerateMovementRequestIdentity" <<<"$move_point_start_block" ||
   ! grep -Fq "BindPointMovementRequest" <<<"$move_point_start_block" ||
   ! grep -Fq "MovePointWithObservation" <<<"$move_point_start_block" ||
   ! grep -Fq "GetRuntimeRequestIdentity" <<<"$move_point_start_block" ||
   ! grep -Fq "GetPointId" <<<"$move_point_start_block" ||
   ! grep -Fq "CancelPointMovementRequest" <<<"$move_point_start_block" ||
   ! grep -Fq "struct CoreCommandMovePointIdentity" <<<"$move_point_dto" ||
   ! grep -Fq "CoreCommandActorIdentity actor;" <<<"$move_point_dto" ||
   ! grep -Fq "ActionId actionId = 0;" <<<"$move_point_dto" ||
   ! grep -Fq "std::uint32_t pointId = 0;" <<<"$move_point_dto" ||
   ! grep -Fq "std::uint64_t encounterId = 0;" <<<"$move_point_dto" ||
   ! grep -Fq "float destinationX = 0.0f;" <<<"$move_point_dto" ||
   ! grep -Fq "identity.actor = GetCoreCommandActorIdentity();" <<<"$move_point_getter" ||
   ! grep -Fq "identity.encounterId = encounter.encounterId;" <<<"$move_point_getter" ||
   ! grep -Fq "identity.encounterActive = encounter.active;" <<<"$move_point_getter" ||
   ! grep -Fq "GetCoreCommandMovePointIdentity(" "$move_point_action" ||
   ! grep -Fq "m_activeEngineActionId != identity.actionId" <<<"$move_point_production_block" ||
   ! grep -Fq "m_activeEngineActionEncounterId != identity.encounterId" <<<"$move_point_production_block" ||
   ! grep -Fq "m_activeEngineActionTargetGuid != 0" <<<"$move_point_production_block" ||
   ! grep -Fq "MaNGOS::IsValidMapCoord(identity.destinationX, identity.destinationY, identity.destinationZ)" <<<"$move_point_production_block" ||
   ! grep -Fq "PartyBotEngine::GetPartyCoordinatorEncounterView(" <<<"$move_point_production_block" ||
   ! grep -Fq "encounter.encounterId != identity.encounterId" <<<"$move_point_production_block" ||
   ! grep -Fq "encounter.groupId != m_partyCoordinatorGroupId" <<<"$move_point_production_block" ||
   grep -Fq "m_partyCoordinator->HasActiveEncounter()" <<<"$move_point_production_block" ||
   grep -Fq "m_partyCoordinator->GetEncounterId()" <<<"$move_point_production_block" ||
   ! grep -Fq "encounter.mapId != identity.encounterMapId" <<<"$move_point_production_block" ||
   ! grep -Fq "encounter.instanceId != identity.encounterInstanceId" <<<"$move_point_production_block" ||
   ! grep -Fq "PartyBotEngine::GetPartyCoordinatorEncounterView(" <<<"$move_point_bind_block" ||
   ! grep -Fq "encounter.encounterId != identity.encounterId" <<<"$move_point_bind_block" ||
   ! grep -Fq "encounter.groupId != m_partyCoordinatorGroupId" <<<"$move_point_bind_block" ||
   grep -Fq "m_partyCoordinator->HasActiveEncounter()" <<<"$move_point_bind_block" ||
   grep -Fq "m_partyCoordinator->GetEncounterId()" <<<"$move_point_bind_block" ||
   ! grep -Fq "encounter.mapId != identity.encounterMapId" <<<"$move_point_bind_block" ||
   ! grep -Fq "encounter.instanceId != identity.encounterInstanceId" <<<"$move_point_bind_block" ||
   ! grep -Fq "(m_activeEngineActionTargetGuid &&" <<<"$move_point_bind_block" ||
   ! grep -Fq "m_activeEngineActionTargetGuid != actorIdentity.guid" <<<"$move_point_bind_block" ||
   ! grep -Fq "map->GetLifetimeGeneration()" <<<"$move_point_bind_block" ||
   ! grep -Fq "GetMapBindingGeneration()" <<<"$move_point_bind_block" ||
   ! grep -Fq "ownerBindingGeneration" <<<"$move_point_terminal_block" ||
   ! grep -Fq "mapLifetimeGeneration" <<<"$move_point_terminal_block" ||
   ! grep -Fq "NotifyPointMovementTerminal(event)" <<<"$move_point_terminal_block" ||
   ! grep -Fq "outOfBoundsReport" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "move_point_live_actor_or_destination_invalid" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "outOfBoundsNoSideEffect" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "AddPointMovementTerminalListener" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "movePointReached" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "movePointActionId" <<<"$move_point_sim_fixture" ||
   ! grep -Fq "TestMovePointActionUsesResolverFreeCommand();" "$engine_tests" ||
   ! grep -Fq "observedMovePointIdentity.actor.guid == bot.guid" <<<"$move_point_pure_test" ||
   ! grep -Fq "observedMovePointIdentity.actor.mapId == snapshot.mapId" <<<"$move_point_pure_test" ||
   ! grep -Fq "observedMovePointIdentity.encounterId == 0u" <<<"$move_point_pure_test" ||
   ! grep -Fq "!runtime.observedMovePointIdentity.encounterActive" <<<"$move_point_pure_test" ||
   ! grep -Fq "GetCoreCommandMovePointIdentity(" <<<"$move_point_sim_bind_block" ||
   ! grep -Fq "BindPointMovementRequest(" <<<"$move_point_sim_bind_block" ||
   ! grep -Fq "movePointIdentity, requestIdentity" <<<"$move_point_sim_bind_block" ||
   ! grep -Fq "GetCoreCommandPointMovementIdentity()" <<<"$move_point_sim_stop_trigger_block" ||
   ! grep -Fq "OwnsPointMovementRequest(" <<<"$move_point_sim_stop_trigger_block" ||
   ! grep -Fq "GetCoreCommandMovePointIdentity(" <<<"$move_point_sim_player_block" ||
   ! grep -Fq "BindPointMovementRequest(" <<<"$move_point_sim_player_block" ||
   ! grep -Fq "movePointIdentity, requestIdentity" <<<"$move_point_sim_player_block" ||
   grep -nE 'CoreActionResolver|CoreActionResolution|ResolveUnitContext|MotionMaster|MovementGenerator|PointMovementGenerator|MovePointWithObservation|(^|[^[:alnum:]_])MovePoint[[:space:]]*\(|GetMotionMaster|BindPointMovementRequest|Player\.h|Unit\.h|Map\.h|Spell\.h' "$move_point_action"; then
    echo "::error::MovePointAction must send a detached Actor/Action/Point/Encounter/geometry DTO; the owning-Map host must retain live Coordinator/Map checks, bind the opaque Core request token and preserve Map lifetime/Player binding correlation through its delayed typed terminal."
    exit 1
fi
echo "[CoreBoundary] PASS: point-movement cancellation is keyed only by opaque request identity; Action/Encounter, Map lifetime and Player binding checks remain on bind/ownership/terminal paths."
move_point_runtime_context_count="$(grep -Fc 'CoreCommandContext const&' "$command_runtime" || true)"
move_point_host_context_count="$(grep -Fc 'CoreCommandContext const&' "$partybot_ai_header" || true)"
if (( move_point_runtime_context_count > 17 || move_point_host_context_count > 18 )); then
    echo "::error::MovePoint decoupling ratchet regressed; CoreCommandRuntime and PartyBotAI context counts exceeded their post-slice ceilings."
    exit 1
fi
echo "[CoreBoundary] PASS: MovePoint transports detached Actor/Action/Point/Encounter/geometry identity; Engine owns snapshot intent, the owning-Map host owns live Coordinator/Map validation, request binding and delayed Map/Player-generation-fenced terminal correlation."


# Group lifetime identities use a generic atomic monotonic counter. Exhaustion
# reserves zero permanently; roster publication must reject that invalid token.
group_lifetime_header="$ROOT/src/game/Group/GroupLifetimeGeneration.h"
group_lifetime_source="$ROOT/src/game/Group/Group.cpp"
group_lifetime_api="$ROOT/src/game/Group/Group.h"
group_lifetime_test="$ROOT/src/game/Group/tests/GroupLifetimeGenerationTests.cpp"
group_lifetime_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
group_lifetime_observer="$partybot_map_observer_source"
group_lifetime_zero_guard_count="$(( $(grep -Fc '!group->GetLifetimeGeneration()' "$group_lifetime_observer" || true) + $(grep -Fc '!group->GetLifetimeGeneration()' "$map_observation_capture_source" || true) + $(grep -Fc '!group->GetLifetimeGeneration()' "$world_roster_capture_source" || true) ))"
if ! grep -Fq "class GroupLifetimeGenerationCounter" "$group_lifetime_header" ||
   ! grep -Fq "std::atomic<Value> m_lastIssued" "$group_lifetime_header" ||
   ! grep -Fq "compare_exchange_weak" "$group_lifetime_header" ||
   ! grep -Fq "std::numeric_limits<Value>::max()" "$group_lifetime_header" ||
   ! grep -Fq "return 0;" "$group_lifetime_header" ||
   ! grep -Fq "GroupLifetimeGenerationCounter s_groupLifetimeGenerationCounter" "$group_lifetime_source" ||
   ! grep -Fq "m_lifetimeGeneration(s_groupLifetimeGenerationCounter.Next())" "$group_lifetime_source" ||
   grep -Fq "NextGroupLifetimeGeneration" "$group_lifetime_source" ||
   ! grep -Fq "GetLifetimeGeneration() const" "$group_lifetime_api" ||
   ! grep -Fq "treat zero as invalid" "$group_lifetime_api" ||
   (( group_lifetime_zero_guard_count < 2 )) ||
   ! grep -Fq "TestGroupLifetimeGenerationStartsAtOneAndIsMonotonic" "$group_lifetime_test" ||
   ! grep -Fq "TestGroupLifetimeGenerationExhaustionDoesNotWrapOrReuse" "$group_lifetime_test" ||
   ! grep -Fq "TestGroupLifetimeGenerationConcurrentAllocationsAreUnique" "$group_lifetime_test" ||
   ! grep -Fq 'src/game/Group/tests/GroupLifetimeGenerationTests.cpp' "$group_lifetime_runner" ||
   ! grep -Fq -- '-std=c++14' "$group_lifetime_runner" ||
   ! grep -Fq -- '-pthread' "$group_lifetime_runner"; then
    echo "::error::Group lifetime generation must be monotonic, concurrency-safe, fail closed at uint64 exhaustion, and tested in the CI pure-test runner; Group roster publication must reject zero."
    exit 1
fi
echo "[CoreBoundary] PASS: Group lifetime generation is atomic, monotonic, non-wrapping, zero-invalid on exhaustion, and covered by sequential/concurrent regression tests."


# Reloaded PlayerBot host config treats a nonpositive RandomBot.Refresh as a
# disabled periodic schedule; the pure helper prevents unsigned divide-by-zero.
random_bot_refresh_header="$ROOT/src/game/PlayerBots/RandomBotRefreshSchedule.h"
random_bot_refresh_test="$ROOT/src/game/PlayerBots/tests/RandomBotRefreshScheduleTests.cpp"
random_bot_refresh_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
random_bot_refresh_config="$ROOT/src/mangosd/mangosd.conf.dist.in"
random_bot_manager_source="$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp"
random_bot_manager_load_block="$(sed -n '/void PlayerBotMgr::LoadConfig()/,/void PlayerBotMgr::LoadHostConfig()/p' "$random_bot_manager_source")"
random_bot_manager_load_path="$(sed -n '/void PlayerBotMgr::Load()/,/void PlayerBotMgr::FlushEncounterTracesForShutdown()/p' "$random_bot_manager_source")"
random_bot_manager_update_block="$(sed -n '/void PlayerBotMgr::Update(uint32 diff)/,/^\/\*/p' "$random_bot_manager_source")"
if ! grep -Fq "NormalizeRandomBotRefreshInterval" "$random_bot_refresh_header" ||
   ! grep -Fq "configuredMs > 0" "$random_bot_refresh_header" ||
   ! grep -Fq "CountDueRandomBotRefreshes" "$random_bot_refresh_header" ||
   ! grep -Fq "refreshIntervalMs" "$random_bot_refresh_header" ||
   ! grep -Fq "return 0u;" "$random_bot_refresh_header" ||
   ! grep -Fq "NormalizeRandomBotRefreshInterval(randomBotRefreshMs)" <<<"$random_bot_manager_load_block" ||
   ! grep -Fq "m_lastBotsRefresh = m_elapsedTime" <<<"$random_bot_manager_load_block" ||
   ! grep -Fq "LoadHostConfig();" <<<"$random_bot_manager_load_path" ||
   ! grep -Fq "CountDueRandomBotRefreshes(" <<<"$random_bot_manager_update_block" ||
   grep -Fq "/ m_confRandomBotsRefresh" <<<"$random_bot_manager_update_block" ||
   ! grep -Fq "0 or a negative value to disable periodic random-Bot balancing" "$random_bot_refresh_config" ||
   ! grep -Fq "TestNonpositiveRefreshIntervalsDisablePeriodicBalancing" "$random_bot_refresh_test" ||
   ! grep -Fq "TestPositiveRefreshIntervalsRemainMilliseconds" "$random_bot_refresh_test" ||
   ! grep -Fq "TestRefreshSchedulePreservesUnsignedElapsedWrap" "$random_bot_refresh_test" ||
   ! grep -Fq "RandomBotRefreshScheduleTests.cpp" "$random_bot_refresh_runner"; then
    echo "::error::PlayerBotMgr reload must refresh host config; nonpositive RandomBot.Refresh must disable periodic balancing without division by zero and must be covered by pure tests."
    exit 1
fi
echo "[CoreBoundary] PASS: PlayerBotMgr::Load reloads host config; nonpositive RandomBot.Refresh is disabled safely and covered by pure schedule tests."

# The Map observer is a Core lifecycle bridge: it forwards only detached shard
# identity for target departure. Coordinator lookup and reservation/lease
# mutation must remain inside the Engine API.
partybot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
if grep -nE 'PartyCoordinatorRegistry|ReleaseReservationsForTarget|PartyCoordinator\.h' "$partybot_map_observer_source"; then
    echo "::error::PartyBotMapObserver must not resolve or mutate PartyCoordinator state on a Core lifecycle callback."
    exit 1
fi
if ! grep -Fq 'PartyBotEngine::NotifyTargetRemovedFromMap(' "$partybot_map_observer_source" ||
   ! grep -Fq 'bool NotifyTargetRemovedFromMap(' "$partybot_engine_header" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId)' "$partybot_engine_source" ||
   ! grep -Fq 'coordinator->ReleaseReservationsForTarget(targetGuid)' "$partybot_engine_source" ||
   ! grep -Fq 'TestTargetRemovalNotificationUsesOnlyExactCoordinatorShard' "$partybot_engine_tests"; then
    echo "::error::Target removal must cross the Core/Engine boundary as scalar Group/Map/target identity and be routed/tested by Engine."
    exit 1
fi
echo "[CoreBoundary] PASS: target departure is forwarded as detached Group/Map/target values; Engine alone resolves the shard and releases reservations/leases."

# Damage callbacks are a passive Core bridge. The Engine owns coordinator
# lookup, active-encounter/shard authorization and storage of historical facts.
if grep -nE 'PartyCoordinator|PartyCoordinatorRegistry|GetExisting|HasActiveEncounter|RecordObservedDamage|GetEncounter(Group|Map|Instance)Id' "$ROOT/src/game/PlayerBots/PartyBotDamageObserver.cpp" ||
   ! grep -Fq 'MakePartyBotObservedDamageEvent(event)' "$ROOT/src/game/PlayerBots/PartyBotDamageObserver.cpp" ||
   ! grep -Fq 'PartyBotEngine::NotifyObservedDamage(observed)' "$ROOT/src/game/PlayerBots/PartyBotDamageObserver.cpp" ||
   ! grep -Fq 'Engine/ObservedDamageEvent.h' "$ROOT/src/game/PlayerBots/PartyBotDamageObservationAdapter.h" ||
   ! grep -Fq 'observed.groupId = event.groupId' "$ROOT/src/game/PlayerBots/PartyBotDamageObservationAdapter.h" ||
   ! grep -Fq 'observed.mapId = event.mapId' "$ROOT/src/game/PlayerBots/PartyBotDamageObservationAdapter.h" ||
   ! grep -Fq 'observed.instanceId = event.instanceId' "$ROOT/src/game/PlayerBots/PartyBotDamageObservationAdapter.h" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(' "$ROOT/src/game/PlayerBots/Engine/ObservedDamageNotification.cpp" ||
   ! grep -Fq 'coordinator->HasActiveEncounter()' "$ROOT/src/game/PlayerBots/Engine/ObservedDamageNotification.cpp" ||
   ! grep -Fq 'coordinator->RecordObservedDamage(event, event.occurredAtMs)' "$ROOT/src/game/PlayerBots/Engine/ObservedDamageNotification.cpp" ||
   ! grep -Fq 'TestObservedDamageNotificationRoutesOnlyExactActiveEncounterShard' "$partybot_engine_tests"; then
    echo "::error::Damage observer must forward detached facts only; Engine must own active-encounter routing and exact shard authorization."
    exit 1
fi
echo "[CoreBoundary] PASS: passive damage observer forwards detached values; Engine owns coordinator lookup and active encounter/shard policy."

# The World observer is a trigger only. Group/Raid observation reduction,
# candidate production (including Heal coverage), and global assignment
# arbitration are Engine responsibilities; Core contributes only timestamps.
# The generic World lifecycle host forwards only detached timestamps to the Engine coordinator.
world_update_finished_block="$(sed -n '/^void OnPartyBotWorldMapUpdateFinished()/,/^}/p' "$ROOT/src/game/PlayerBots/PartyBotWorldLifecycle.cpp")"
if [[ "$(grep -Fc 'ProcessGroupRaidWorldFrame(' <<<"$world_update_finished_block" || true)" != "1" ]] ||
   grep -nE 'GroupRosterRegistry|MapMemberPartitionRegistry|GroupRaidObservationRegistry|GroupRaidAssignmentAuthorityRegistry|CopyPartitionsForGroup|BuildGroupRaidCandidateBatch|AppendGroupRaidHealCandidates|Arbitrate\(' <<<"$world_update_finished_block" ||
   ! grep -Fq 'WorldTimer::getMSTime()' <<<"$world_update_finished_block" ||
   grep -Fq 'GroupRaidObservationRegistry.h' "$partybot_map_observer_source" ||
   grep -Fq 'GroupRaidAssignmentAuthority.h' "$partybot_map_observer_source" ||
   grep -Fq 'GroupRaidCandidateProducer.h' "$partybot_map_observer_source" ||
   ! grep -Fq 'ProcessGroupRaidWorldFrame(' "$group_raid_world_coordinator_header" ||
   ! grep -Fq 'CopyAllCurrentCompleteGroupRosters(currentGroupRosters)' "$group_raid_world_coordinator_source" ||
   ! grep -Fq 'CopyMapMemberPartitionsForGroup(roster.group, partitions)' "$group_raid_world_coordinator_source" ||
   ! grep -Fq 'BeginGroupRaidObservationFrame()' "$group_raid_world_coordinator_source" ||
   ! grep -Fq 'ReduceAndPublishGroupRaidObservation(' "$group_raid_world_coordinator_source" ||
   ! grep -Fq 'EndGroupRaidObservationFrame()' "$group_raid_world_coordinator_source" ||
   ! grep -Fq 'CopyCurrentGroupRaidObservation(' "$group_raid_world_coordinator_source" ||
   ! grep -Fq 'authority->PublishObservation(observation)' "$group_raid_world_coordinator_source" ||
   ! grep -Fq 'BuildGroupRaidCandidateBatch(' "$group_raid_world_coordinator_source" ||
   ! grep -Fq 'authority->CopyActiveHealAssignments(' "$group_raid_world_coordinator_source" ||
   ! grep -Fq 'AppendGroupRaidHealCandidates(' "$group_raid_world_coordinator_source" ||
   ! grep -Fq 'authority->Arbitrate(batch.candidates' "$group_raid_world_coordinator_source" ||
   ! grep -Fq 'assignmentRegistry.RetireAbsentGroups(activeGroupIdentities)' "$group_raid_world_coordinator_source" ||
   grep -nE 'WorldTimer|MapRuntimeObserver|PartyBotMapObserver|PartyBotAI|(Player|Unit|Map|Group)[^;]*\*' "$group_raid_world_coordinator_source" ||
   [[ "$(grep -Fc 'PlayerBots/Engine/GroupRaidWorldCoordinator.cpp' "$game_cmake" || true)" != "1" ]] ||
   ! grep -Fq 'TestGroupRaidWorldFrameCoordinatorRetiresAbsentAuthorities' "$partybot_engine_tests" ||
   ! grep -Fq 'GroupRaidWorldCoordinator.cpp' "$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"; then
    echo "::error::World-thread Group/Raid policy must live in the Core-independent Engine coordinator; the generic Core observer may only forward timestamps."
    exit 1
fi
echo "[CoreBoundary] PASS: World observer only triggers a Core-independent Engine owner for Group/Raid reduction, Heal coverage, candidate production and global arbitration."

# Core Spell terminal assignment transitions are Engine policy. PartyBotAI
# captures only detached assignment identity; the Engine resolves the global
# Group authority and applies the exact terminal outcome before continuations.
spell_terminal_host_block="$(sed -n '/^void PartyBotAI::OnSpellCastFinished(/,/^std::uint32_t PartyBotAI::GetResurrectionSpellId/p' "$partybot_ai_source")"
spell_terminal_engine_block="$(sed -n '/^void PartyBotEngine::NotifyCoreSpellTerminal(/,/^bool PartyBotEngine::AddItemUseTerminalListener/p' "$partybot_engine_source")"
core_spell_terminal_header="$ROOT/src/game/PlayerBots/Engine/CoreSpellTerminalEvent.h"
if grep -nE 'GroupRaidAssignmentAuthorityRegistry|AssignmentEvent|ApplyEvent\(' <<<"$spell_terminal_host_block"; then
    echo "::error::PartyBotAI::OnSpellCastFinished must not resolve GroupRaid authority or mutate assignment lifecycle."
    exit 1
fi
if ! grep -Fq 'struct GroupRaidAssignmentTerminalReceipt' "$core_spell_terminal_header" ||
   ! grep -A1 -Fq 'PartyBotEngine::GroupRaidAssignmentTerminalReceipt& receipt =' <<<"$spell_terminal_host_block" ||
   ! grep -Fq 'event.groupRaidAssignment;' <<<"$spell_terminal_host_block" ||
   ! grep -Fq 'receipt.groupId = m_pendingGroupRaidCoreGroupId' <<<"$spell_terminal_host_block" ||
   ! grep -Fq 'receipt.ownerBindingGeneration = m_pendingGroupRaidOwnerBindingGeneration' <<<"$spell_terminal_host_block" ||
   ! grep -Fq 'GroupRaidAssignmentAuthorityRegistry::Instance().Acquire(identity)' <<<"$spell_terminal_engine_block" ||
   ! grep -Fq 'authority->ApplyEvent(terminal)' <<<"$spell_terminal_engine_block" ||
   ! grep -Fq 'terminalKindKnown = false' <<<"$spell_terminal_engine_block" ||
   ! grep -Fq 'TestCoreSpellTerminalRoutesGroupRaidAssignmentToEngine' "$partybot_engine_tests"; then
    echo "::error::Group/Raid spell terminal must cross the Host boundary as a detached receipt and be applied/tested by Engine."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBotAI forwards a detached Group/Raid assignment terminal receipt; Engine alone resolves Authority and applies the Core outcome."

# Recipient-row lookup and snapshot-only completeness/partition/health evidence
# are Engine-owned. The owning-Map host must not rescan rows or duplicate those
# facts; it retains live Core recipient resolution and Group membership checks.
# Cover the shared orchestrator and all four owning-Map responsibility handlers.
addressed_owner_receipt_block="$(sed -n '/^    enum class AddressedAssignmentEvent/,/^}$/p' "$partybot_ai_source")"
addressed_owner_receipt_orchestrator_block="$(sed -n '/^    AddressedAssignmentProgress ProcessAddressedGroupRaidAssignments(/,/^    }/p' "$partybot_ai_source")"
owner_pending_heal_handler="$(sed -n '/^    AddressedOwnerReceiptHandlerResult ProcessPendingHealOwnerReceipt(/,/^    }/p' "$partybot_ai_source")"
owner_pending_add_handler="$(sed -n '/^    AddressedOwnerReceiptHandlerResult ProcessPendingAddOwnershipOwnerReceipt(/,/^    }/p' "$partybot_ai_source")"
owner_inflight_heal_handler="$(sed -n '/^    AddressedOwnerReceiptHandlerResult ProcessInFlightHealOwnerReceipt(/,/^    }/p' "$partybot_ai_source")"
owner_inflight_add_handler="$(sed -n '/^    AddressedOwnerReceiptHandlerResult ProcessInFlightAddOwnershipOwnerReceipt(/,/^    }/p' "$partybot_ai_source")"
owner_live_capture_helpers="$(sed -n '/^    PartyBotEngine::OwnerHealRecipientLiveEvidence CaptureOwnerHealRecipientLiveEvidence(/,/^    struct OwnerHealCorePreflightResult/p' "$partybot_ai_source")"
owner_heal_preflight_adapter="$(sed -n '/^    OwnerHealCorePreflightResult RunOwnerHealCorePreflight(/,/^    AddressedOwnerReceiptHandlerResult ProcessPendingHealOwnerReceipt(/p' "$partybot_ai_source")"
owner_receipt_engine_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidOwnerReceiptEngine.h"
owner_receipt_engine_source="$ROOT/src/game/PlayerBots/Engine/GroupRaidOwnerReceiptEngine.cpp"
recipient_copy_calls="$(grep -Fc 'CopyUniqueGroupRaidObservationMember(' <<<"$addressed_owner_receipt_block" || true)"
if [[ "$recipient_copy_calls" != "2" ]] ||
   grep -Fq 'for (GroupRaidObservationMember const& member : currentObservation.members)' <<<"$addressed_owner_receipt_block" ||
   ! grep -Fq 'bool CopyUniqueGroupRaidObservationMember(' "$owner_receipt_engine_header" ||
   ! grep -Fq 'bool CopyUniqueGroupRaidObservationMember(' "$owner_receipt_engine_source" ||
   ! grep -Fq 'OwnerHealReceiptSnapshotEvidence BuildOwnerHealReceiptSnapshotEvidence(' "$owner_receipt_engine_header" ||
   ! grep -Fq 'OwnerHealReceiptSnapshotEvidence BuildOwnerHealReceiptSnapshotEvidence(' "$owner_receipt_engine_source" ||
   ! grep -Fq 'observedRecipient.completeness == GroupRaid::ObservationCompleteness::Complete' "$owner_receipt_engine_source" ||
   ! grep -Fq 'GroupRaid::MemberFieldHealthResources' "$owner_receipt_engine_source" ||
   ! grep -Fq 'TestCopyUniqueGroupRaidObservationMemberIsExactAndFailClosed' "$partybot_engine_tests"; then
    echo "::error::Owner receipt recipient-row and snapshot-evidence gates must be Engine-owned and covered by pure tests."
    exit 1
fi
echo "[CoreBoundary] PASS: recipient-row copies and snapshot completeness/partition/health gates are Engine-owned; live Core and Group checks remain Map-local."

# Pending and InFlight Heal receipts consume one Engine-owned composition of
# snapshot/profile/partition facts. Core Host retains live Player/Group checks
# and authoritative CanCastDirectHeal preflight only.
heal_receipt_host_block="$addressed_owner_receipt_block"
heal_receipt_engine_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidOwnerReceiptEngine.h"
heal_snapshot_fact_calls="$(grep -Fc 'BuildOwnerHealReceiptSnapshotEvidence(' <<<"$heal_receipt_host_block" || true)"
if [[ "$heal_snapshot_fact_calls" != "2" ]] ||
   grep -Fq 'for (PartyBotEngine::DirectHealSpellSnapshot const& profile :' <<<"$heal_receipt_host_block" ||
   grep -Fq 'observedOwner->mapObservation.isHealerBot' <<<"$heal_receipt_host_block" ||
   grep -Fq 'MemberFieldHealSpellProfiles' <<<"$heal_receipt_host_block" ||
   grep -Fq 'MemberFieldHealerIdentity' <<<"$heal_receipt_host_block" ||
   grep -Fq 'observedRecipient.partition.' <<<"$heal_receipt_host_block" ||
   grep -Fq 'snapshot.FindMember(' <<<"$heal_receipt_host_block" ||
   ! grep -Fq 'struct OwnerHealReceiptSnapshotEvidence' "$heal_receipt_engine_header" ||
   ! grep -Fq 'bool foundRecipientSnapshot = false' "$heal_receipt_engine_header" ||
   ! grep -Fq 'PartySnapshot const& snapshot' "$heal_receipt_engine_header" ||
   ! grep -Fq 'BuildOwnerHealReceiptSnapshotEvidence(' "$heal_receipt_engine_header" ||
   ! grep -Fq 'snapshot.FindMember(assignment.slot.subjectGuid)' "$owner_receipt_engine_source" ||
   ! grep -Fq 'BuildInFlightHealReceiptEvidence(' <<<"$heal_receipt_host_block" ||
   ! grep -Fq 'CanCastDirectHeal(' <<<"$heal_receipt_host_block" ||
   ! grep -Fq 'recipient->GetGroup() == coreGroup' <<<"$owner_live_capture_helpers" ||
   ! grep -Fq 'coreGroup->IsMember(recipient->GetObjectGuid())' <<<"$owner_live_capture_helpers" ||
   ! grep -Fq 'TestOwnerHealReceiptSnapshotEvidenceIsEngineOwnedAndFailClosed' "$partybot_engine_tests"; then
    echo "::error::Heal receipt snapshot facts must be composed in Engine while live owning-Map recipient/Group checks and Core preflight remain in Host."
    exit 1
fi
echo "[CoreBoundary] PASS: Heal snapshot/profile/partition evidence is Engine-owned; live Core resolution, Group membership and cast preflight remain Map-local."

# AddOwnership receipt snapshot facts and policy evidence are composed in Engine.
# Host supplies only detached booleans sampled from live Core objects on the
# owning Map; it must not reconstruct Start/Reject/Interrupt/lease predicates.
add_owner_receipt_host_block="$addressed_owner_receipt_block"
add_owner_snapshot_calls="$(grep -Fc 'BuildOwnerAddOwnershipSnapshotEvidence(' <<<"$add_owner_receipt_host_block" || true)"
pending_add_evidence_calls="$(grep -Fc 'BuildPendingAddOwnershipReceiptEvidence(' <<<"$add_owner_receipt_host_block" || true)"
inflight_add_evidence_calls="$(grep -Fc 'BuildInFlightAddOwnershipReceiptEvidence(' <<<"$add_owner_receipt_host_block" || true)"
if [[ "$add_owner_snapshot_calls" != "2" ||
      "$pending_add_evidence_calls" != "1" ||
      "$inflight_add_evidence_calls" != "1" ]] ||
   grep -nE 'snapshot\.hostilesComplete|snapshot\.FindHostile\(|botSnapshot\.(online|alive|inCombat|victimGuid)|observedOwner->mapObservation\.(alive|inCombat|victimGuid)|ownsObservedVictim|completeOwnerPreflight|ownerOrTargetRefutesAssignment|victimDrifted[[:space:]]*=' <<<"$add_owner_receipt_host_block" ||
   ! grep -Fq 'struct OwnerAddOwnershipSnapshotEvidence' "$owner_receipt_engine_header" ||
   ! grep -Fq 'OwnerAddOwnershipSnapshotEvidence BuildOwnerAddOwnershipSnapshotEvidence(' "$owner_receipt_engine_header" ||
   ! grep -Fq 'OwnerAddOwnershipSnapshotEvidence BuildOwnerAddOwnershipSnapshotEvidence(' "$owner_receipt_engine_source" ||
   ! grep -Fq 'snapshot.FindHostile(subjectGuid)' "$owner_receipt_engine_source" ||
   ! grep -Fq 'BuildPendingAddOwnershipReceiptEvidence(' "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h" ||
   ! grep -Fq 'BuildInFlightAddOwnershipReceiptEvidence(' "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h" ||
   ! grep -Fq 'PendingAddOwnershipReceiptEvidence BuildPendingAddOwnershipReceiptEvidence(' "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp" ||
   ! grep -Fq 'InFlightAddOwnershipReceiptEvidence BuildInFlightAddOwnershipReceiptEvidence(' "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp" ||
   ! grep -Fq 'actor->GetMap()->GetUnit(' <<<"$add_owner_receipt_host_block" ||
   ! grep -Fq 'actor->GetVictim()' <<<"$add_owner_receipt_host_block" ||
   ! grep -Fq 'liveVictim->IsInWorld()' <<<"$add_owner_receipt_host_block" ||
   ! grep -Fq 'liveVictim->GetMap()' <<<"$add_owner_receipt_host_block" ||
   ! grep -Fq 'localSubject->IsInWorld()' <<<"$add_owner_receipt_host_block" ||
   ! grep -Fq 'localSubject->GetMap()' <<<"$add_owner_receipt_host_block" ||
   ! grep -Fq 'TestOwnerAddOwnershipSnapshotEvidenceIsEngineOwnedAndFailClosed' "$partybot_engine_tests" ||
   ! grep -Fq 'TestPendingAddOwnershipReceiptEvidenceIsComposedByEngine' "$partybot_engine_tests" ||
   ! grep -Fq 'TestInFlightAddOwnershipReceiptEvidenceIsComposedByEngine' "$partybot_engine_tests"; then
    echo "::error::AddOwnership receipt policy must be Engine-composed from detached facts while live Core resolution remains on the owning-Map Host."
    exit 1
fi
echo "[CoreBoundary] PASS: AddOwnership snapshot and receipt-policy evidence is Engine-owned; Host supplies only live owning-Map facts."

# Core object sampling is isolated behind Host-only capture adapters that
# return value DTOs. Responsibility-specific handlers consume those DTOs and
# contain no direct Player/Unit/Map lookups or victim reads.
heal_capture_calls="$(grep -Fc 'CaptureOwnerHealRecipientLiveEvidence(' <<<"$addressed_owner_receipt_block" || true)"
pending_add_capture_calls="$(grep -Fc 'CapturePendingAddOwnershipLiveEvidence(' <<<"$addressed_owner_receipt_block" || true)"
inflight_add_capture_calls="$(grep -Fc 'CaptureInFlightAddOwnershipLiveEvidence(' <<<"$addressed_owner_receipt_block" || true)"
if [[ "$heal_capture_calls" != "3" || "$pending_add_capture_calls" != "2" || "$inflight_add_capture_calls" != "2" ]] ||
   ! grep -Fq 'BuildPendingHealReceiptEvidence(' <<<"$owner_pending_heal_handler" ||
   ! grep -Fq 'BuildInFlightHealReceiptEvidence(' <<<"$owner_inflight_heal_handler" ||
   ! grep -Fq 'CapturePendingAddOwnershipLiveEvidence(actor, subjectGuid)' <<<"$owner_pending_add_handler" ||
   ! grep -Fq 'CaptureInFlightAddOwnershipLiveEvidence(actor, subjectGuid)' <<<"$owner_inflight_add_handler" ||
   grep -Fq 'GetUnit(' <<<"$owner_pending_heal_handler" ||
   grep -Fq 'GetUnit(' <<<"$owner_inflight_heal_handler" ||
   grep -Fq 'GetVictim()' <<<"$owner_pending_add_handler" ||
   grep -Fq 'GetUnit(' <<<"$owner_pending_add_handler" ||
   grep -Fq 'GetVictim()' <<<"$owner_inflight_add_handler" ||
   grep -Fq 'GetUnit(' <<<"$owner_inflight_add_handler" ||
   ! grep -Fq 'actor->GetMap()->GetUnit(' <<<"$owner_live_capture_helpers" ||
   ! grep -Fq 'actor->GetVictim()' <<<"$owner_live_capture_helpers" ||
   ! grep -Fq 'recipient->GetGroup() == coreGroup' <<<"$owner_live_capture_helpers" ||
   ! grep -Fq 'coreGroup->IsMember(recipient->GetObjectGuid())' <<<"$owner_live_capture_helpers" ||
   ! grep -Fq 'recipientUnit == recipient' <<<"$owner_live_capture_helpers" ||
   ! grep -Fq 'matchesResolvedPlayer' "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h" ||
   ! grep -Fq 'live.matchesResolvedPlayer' "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp" ||
   ! grep -Fq 'localSubject->IsInWorld()' <<<"$owner_live_capture_helpers" ||
   ! grep -Fq 'liveVictim->IsInWorld()' <<<"$owner_live_capture_helpers" ||
   ! grep -Fq 'TestOwnerHealLiveRecipientEvidenceIsComposedByEngine' "$partybot_engine_tests" ||
   ! grep -Fq 'BuildPendingHealReceiptEvidence(' "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h" ||
   ! grep -Fq 'BuildInFlightHealReceiptEvidence(' "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h" ||
   ! grep -Fq 'recipientContextComplete' "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"; then
    echo "::error::Owner receipt handlers must consume detached live evidence captured by Host-only helpers, while Engine owns evidence composition and fail-closed Heal reduction."
    exit 1
fi
echo "[CoreBoundary] PASS: owner receipt handlers consume detached live-evidence DTOs; all Core lookups and validation remain in Host capture helpers."

# Owning-Map Heal readiness is a host capability, but it is no longer
# embedded in the responsibility handlers. Engine consumes only its bool result.
if [[ "$(grep -Fc 'RunOwnerHealCorePreflight(' <<<"$addressed_owner_receipt_block" || true)" != "3" ]] ||
   ! grep -Fq 'coreActionRuntime.CanCastDirectHeal(' <<<"$owner_heal_preflight_adapter" ||
   ! grep -Fq 'BuildCoreCommandDirectHealIdentity(' <<<"$owner_heal_preflight_adapter" ||
   ! grep -Fq 'PartyBotEngine::PartySnapshot const& snapshot' <<<"$owner_heal_preflight_adapter" ||
   ! grep -Fq 'PartyBotEngine::PartyMemberSnapshot const& botSnapshot' <<<"$owner_heal_preflight_adapter" ||
   grep -Fq 'DecisionContext' <<<"$owner_heal_preflight_adapter" ||
   grep -Fq 'healContext' <<<"$addressed_owner_receipt_block" ||
   grep -Fq 'PartyCoordinator' <<<"$addressed_owner_receipt_orchestrator_block" ||
   ! grep -Fq 'ProcessAddressedGroupRaidAssignments(' <<<"$addressed_owner_receipt_orchestrator_block" ||
   grep -Fq 'me, *snapshot, *botSnapshot, *m_partyCoordinator,' "$partybot_ai_source" ||
   ! grep -Fq 'm_simulatorGroupRaidHealCastPreflightStage = 0xfffffffdu' <<<"$owner_heal_preflight_adapter" ||
   grep -Fq 'CanCastDirectHeal(' <<<"$owner_pending_heal_handler" ||
   grep -Fq 'CanCastDirectHeal(' <<<"$owner_inflight_heal_handler" ||
   grep -Fq 'm_simulatorExecutionAuthorityOverride' <<<"$owner_pending_heal_handler" ||
   grep -Fq 'm_simulatorExecutionAuthorityOverride' <<<"$owner_inflight_heal_handler" ||
   ! grep -Fq 'preflight.accepted' <<<"$owner_pending_heal_handler" ||
   ! grep -Fq 'preflight.accepted' <<<"$owner_inflight_heal_handler"; then
    echo "::error::Owner Heal preflight and simulator-only dispatch diagnostics must be isolated behind one owning-Map host adapter; Engine consumes only its result."
    exit 1
fi
echo "[CoreBoundary] PASS: direct Heal preflight and simulator dispatch breadcrumbs are isolated in a Host-only adapter; Heal handlers consume a bool result."

# Decision-to-transition mapping and Authority application are Engine-owned for
# all four owner receipt flows. The Host submits the typed decision and
# accounts for the returned result; it cannot select a generic transition.
owner_receipt_dispatch_calls="$(grep -Fc 'ApplyOwnerReceiptDecision(' <<<"$addressed_owner_receipt_block" || true)"
engine_dispatch_declarations="$(grep -Fc 'OwnerReceiptTransitionResult ApplyOwnerReceiptDecision(' "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h" || true)"
engine_dispatch_definitions="$(grep -Fc 'OwnerReceiptTransitionResult ApplyOwnerReceiptDecision(' "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp" || true)"
pending_heal_handler_count="$(grep -Fc 'AddressedOwnerReceiptHandlerResult ProcessPendingHealOwnerReceipt(' <<<"$addressed_owner_receipt_block" || true)"
pending_add_handler_count="$(grep -Fc 'AddressedOwnerReceiptHandlerResult ProcessPendingAddOwnershipOwnerReceipt(' <<<"$addressed_owner_receipt_block" || true)"
inflight_heal_handler_count="$(grep -Fc 'AddressedOwnerReceiptHandlerResult ProcessInFlightHealOwnerReceipt(' <<<"$addressed_owner_receipt_block" || true)"
inflight_add_handler_count="$(grep -Fc 'AddressedOwnerReceiptHandlerResult ProcessInFlightAddOwnershipOwnerReceipt(' <<<"$addressed_owner_receipt_block" || true)"
if ! grep -Fq 'enum class AddressedAssignmentEvent' <<<"$addressed_owner_receipt_block" ||
   ! grep -Fq 'struct AddressedOwnerReceiptHandlerResult' <<<"$addressed_owner_receipt_block" ||
   ! grep -Fq 'void AccumulateAddressedAssignmentHandlerResult(' <<<"$addressed_owner_receipt_block" ||
   grep -Fq 'AddressedAssignmentProgress& progress' <<<"$owner_pending_heal_handler" ||
   grep -Fq 'AddressedAssignmentProgress& progress' <<<"$owner_pending_add_handler" ||
   grep -Fq 'AddressedAssignmentProgress& progress' <<<"$owner_inflight_heal_handler" ||
   grep -Fq 'AddressedAssignmentProgress& progress' <<<"$owner_inflight_add_handler" ||
   grep -Fq 'progress.' <<<"$owner_pending_heal_handler" ||
   grep -Fq 'progress.' <<<"$owner_pending_add_handler" ||
   grep -Fq 'progress.' <<<"$owner_inflight_heal_handler" ||
   grep -Fq 'progress.' <<<"$owner_inflight_add_handler" ||
   ! grep -Fq 'result.event = AddressedAssignmentEvent::Started' <<<"$owner_pending_heal_handler" ||
   ! grep -Fq 'result.event = AddressedAssignmentEvent::Succeeded' <<<"$owner_inflight_heal_handler"; then
    echo "::error::Owner-receipt handlers must return detached event/diagnostic values; only the orchestrator may aggregate lifecycle counters and simulator diagnostics."
    exit 1
fi
echo "[CoreBoundary] PASS: owner-receipt handlers return value-only outcomes/diagnostics; the orchestrator owns aggregation."
if [[ "$owner_receipt_dispatch_calls" != "5" ||
      "$engine_dispatch_declarations" != "4" ||
      "$engine_dispatch_definitions" != "4" ||
      "$pending_heal_handler_count" != "1" ||
      "$pending_add_handler_count" != "1" ||
      "$inflight_heal_handler_count" != "1" ||
      "$inflight_add_handler_count" != "1" ]] ||
   ! grep -Fq 'AccumulateAddressedAssignmentHandlerResult(progress, ProcessPendingHealOwnerReceipt(receiptContext, assignment))' <<<"$addressed_owner_receipt_orchestrator_block" ||
   ! grep -Fq 'AccumulateAddressedAssignmentHandlerResult(progress, ProcessPendingAddOwnershipOwnerReceipt(receiptContext, assignment))' <<<"$addressed_owner_receipt_orchestrator_block" ||
   ! grep -Fq 'AccumulateAddressedAssignmentHandlerResult(progress, ProcessInFlightHealOwnerReceipt(receiptContext, assignment))' <<<"$addressed_owner_receipt_orchestrator_block" ||
   ! grep -Fq 'AccumulateAddressedAssignmentHandlerResult(progress, ProcessInFlightAddOwnershipOwnerReceipt(receiptContext, assignment))' <<<"$addressed_owner_receipt_orchestrator_block" ||
   grep -Fq 'ApplyOwnerReceiptDecision(' <<<"$addressed_owner_receipt_orchestrator_block" ||
   grep -Fq 'GetUnit(' <<<"$addressed_owner_receipt_orchestrator_block" ||
   grep -Fq 'GetVictim()' <<<"$addressed_owner_receipt_orchestrator_block" ||
   grep -Fq 'CanCastDirectHeal(' <<<"$addressed_owner_receipt_orchestrator_block" ||
   grep -Fq 'ApplyGroupRaidOwnerAssignmentTransition(' <<<"$addressed_owner_receipt_block" ||
   grep -Fq 'OwnerAssignmentTransition::' <<<"$addressed_owner_receipt_block" ||
   ! grep -Fq 'struct OwnerReceiptTransitionResult' "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h" ||
   ! grep -Fq 'ApplyOwnerReceiptTransition(' "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp" ||
   ! grep -Fq 'TestOwnerReceiptDecisionDispatchOwnsTypedLifecycleTransitions' "$partybot_engine_tests" ||
   ! grep -Fq 'CanCastDirectHeal(' <<<"$addressed_owner_receipt_block" ||
   ! grep -Fq 'actor->GetMap()->GetUnit(' <<<"$addressed_owner_receipt_block" ||
   ! grep -Fq 'actor->GetVictim()' <<<"$addressed_owner_receipt_block"; then
    echo "::error::Owner receipt decision-to-transition dispatch must be Engine-owned while real Core preflight and owning-Map resolution remain Host-owned."
    exit 1
fi
echo "[CoreBoundary] PASS: all four typed receipt-decision flows dispatch transitions in Engine; Host retains live owning-Map Core checks."

# Group/Raid receipt completeness, source epoch, group identity and membership
# comparisons are pure snapshot policy and belong to Engine. The owning-Map
# Host must retain only live Core Group/lifetime acquisition and pass that
# identity into the detached Engine check.
group_snapshot_host_block="$addressed_owner_receipt_block"
if grep -nE 'snapshot\.(hasCompleteGroupRoster|hasGroupRaidObservation|groupIdentity|groupRoster|groupRaidObservation)' <<<"$group_snapshot_host_block" ||
   ! grep -Fq 'HasCompleteGroupRaidOwnerReceiptSnapshot(snapshot)' <<<"$group_snapshot_host_block" ||
   ! grep -Fq 'BuildGroupRaidOwnerReceiptSnapshotIdentityEvidence(' <<<"$group_snapshot_host_block" ||
   ! grep -Fq 'snapshotIdentity.membership' <<<"$group_snapshot_host_block" ||
   ! grep -Fq 'snapshotIdentity.observationEpoch' <<<"$group_snapshot_host_block" ||
   ! grep -Fq 'bool HasCompleteGroupRaidOwnerReceiptSnapshot(' "$owner_receipt_engine_header" ||
   ! grep -Fq 'bool HasCompleteGroupRaidOwnerReceiptSnapshot(' "$owner_receipt_engine_source" ||
   ! grep -Fq 'snapshot.groupRaidObservation.epoch.IsValid()' "$owner_receipt_engine_source" ||
   ! grep -Fq 'snapshot.groupIdentity != expectedGroup' "$owner_receipt_engine_source" ||
   ! grep -Fq 'snapshot.groupRoster.group != expectedGroup' "$owner_receipt_engine_source" ||
   ! grep -Fq 'snapshot.groupRaidObservation.group != expectedGroup' "$owner_receipt_engine_source" ||
   ! grep -Fq 'snapshot.groupRaidObservation.membership != snapshot.groupRoster.membership' "$owner_receipt_engine_source" ||
   ! grep -Fq 'TestGroupRaidOwnerReceiptSnapshotIdentityEvidenceIsEngineOwnedAndFailClosed' "$partybot_engine_tests" ||
   ! grep -Fq 'actor->GetGroup()' <<<"$group_snapshot_host_block" ||
   ! grep -Fq 'coreGroup->GetLifetimeGeneration()' <<<"$group_snapshot_host_block" ||
   ! grep -Fq 'coreGroup->isBGGroup()' <<<"$group_snapshot_host_block"; then
    echo "::error::Group/Raid snapshot completeness and identity policy must be Engine-owned while live Core Group acquisition and lifetime identity remain on the owning Map."
    exit 1
fi
echo "[CoreBoundary] PASS: Group/Raid snapshot completeness/epoch/identity/membership gates are Engine-owned; live Group lifetime acquisition remains Map-local."

# Live Core crowd-control policy remains owned by the owning-Map Host.
# The Core-backed simulator includes that Host adapter directly; Engine has no
# compatibility bridge for live Unit policy.
cc_host_policy="$ROOT/src/game/PlayerBots/CoreCrowdControlPolicy.h"
cc_partybot_ai="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
cc_snapshot_builder="$ROOT/src/game/PlayerBots/PartySnapshotBuilder.cpp"
cc_simulator="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if [[ ! -f "$cc_host_policy" ]] ||
   ! grep -Fq '#include "Unit.h"' "$cc_host_policy" ||
   ! grep -Fq 'namespace PartyBotHost' "$cc_host_policy" ||
   ! grep -Fq 'inline bool IsLiveCrowdControlProtected(::Unit const* unit)' "$cc_host_policy" ||
   ! grep -Fq 'HasBreakableByDamageCrowdControlAura()' "$cc_host_policy" ||
   ! grep -Fq 'IsPolymorphed()' "$cc_host_policy" ||
   ! grep -Fq '#include "CoreCrowdControlPolicy.h"' "$cc_partybot_ai" ||
   ! grep -Fq '#include "CoreCrowdControlPolicy.h"' "$cc_snapshot_builder" ||
   [[ "$(grep -Fc 'PartyBotHost::IsLiveCrowdControlProtected(' "$cc_partybot_ai" || true)" != "4" ]] ||
   [[ "$(grep -Fc 'PartyBotHost::IsLiveCrowdControlProtected(' "$cc_snapshot_builder" || true)" != "1" ]] ||
   ! grep -Fq 'hostile.crowdControlProtected = PartyBotHost::IsLiveCrowdControlProtected(hostileUnit);' "$cc_snapshot_builder" ||
   grep -nE '(^|[^[:alnum:]_:])IsLiveCrowdControlProtected\(' "$cc_partybot_ai" ||
   grep -nE '(^|[^[:alnum:]_:])IsLiveCrowdControlProtected\(' "$cc_snapshot_builder" ||
   ! grep -Fq '#include "PlayerBots/CoreCrowdControlPolicy.h"' "$cc_simulator" ||
   [[ "$(grep -Fc 'PartyBotHost::IsLiveCrowdControlProtected(' "$cc_simulator" || true)" != "4" ]] ||
   grep -nE '(^|[^[:alnum:]_:])IsLiveCrowdControlProtected\(' "$cc_simulator"; then
    echo "::error::Live Core crowd-control policy must be implemented in PartyBotHost and included directly by the simulator; no Engine compatibility bridge is allowed."
    exit 1
fi
if grep -R -nE 'CrowdControlPolicy\.h|IsLiveCrowdControlProtected' "$ROOT/src/game/PlayerBots/Engine" --include='*.h' --include='*.cpp' --exclude='CoreCombatSimulator.cpp'; then
    echo "::error::Production Engine must not include or call live Core crowd-control policy."
    exit 1
fi
echo "[CoreBoundary] PASS: live Core crowd-control policy is Host-only; production Engine consumes detached snapshot facts; simulator includes Host directly."

# DBC-backed Warrior spell-shape checks are Core Host responsibilities.
# The simulator includes the Host adapter directly; Engine contains no
# SpellEntry compatibility bridge.
warrior_profile_host="$ROOT/src/game/PlayerBots/CoreWarriorDefensiveSpellProfile.h"
warrior_profile_ai="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
warrior_profile_snapshot="$ROOT/src/game/PlayerBots/PartySnapshotBuilder.cpp"
warrior_profile_simulator="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if [[ ! -f "$warrior_profile_host" ]] ||
   ! grep -Fq '#include "Spell.h"' "$warrior_profile_host" ||
   ! grep -Fq '#include "PlayerBots/Engine/WarriorDefensiveSpellIds.h"' "$warrior_profile_host" ||
   ! grep -Fq 'namespace PartyBotHost' "$warrior_profile_host" ||
   ! grep -Fq '::SpellEntry const* spell, ::SpellEntry const* healthAuraSpell' "$warrior_profile_host" ||
   ! grep -Fq 'IsSupportedWarriorShieldBlockProfile(::SpellEntry const* spell)' "$warrior_profile_host" ||
   ! grep -Fq 'IsSupportedWarriorShieldWallProfile(::SpellEntry const* spell)' "$warrior_profile_host" ||
   ! grep -Fq 'GetRecoveryTime() != 5000u' "$warrior_profile_host" ||
   ! grep -Fq 'GetRecoveryTime() != 1800000u' "$warrior_profile_host" ||
   ! grep -Fq 'CalculateSimpleValue(EFFECT_INDEX_0) != -75' "$warrior_profile_host" ||
   ! grep -Fq '#include "CoreWarriorDefensiveSpellProfile.h"' "$warrior_profile_ai" ||
   ! grep -Fq '#include "CoreWarriorDefensiveSpellProfile.h"' "$warrior_profile_snapshot" ||
   [[ "$(grep -Fc 'PartyBotHost::IsSupportedWarriorLastStandProfile(' "$warrior_profile_ai" || true)" != "1" ]] ||
   [[ "$(grep -Fc 'PartyBotHost::IsSupportedWarriorShieldBlockProfile(' "$warrior_profile_ai" || true)" != "1" ]] ||
   [[ "$(grep -Fc 'PartyBotHost::IsSupportedWarriorShieldWallProfile(' "$warrior_profile_ai" || true)" != "1" ]] ||
   [[ "$(grep -Fc 'PartyBotHost::IsSupportedWarriorLastStandProfile(' "$warrior_profile_snapshot" || true)" != "1" ]] ||
   [[ "$(grep -Fc 'PartyBotHost::IsSupportedWarriorShieldBlockProfile(' "$warrior_profile_snapshot" || true)" != "1" ]] ||
   [[ "$(grep -Fc 'PartyBotHost::IsSupportedWarriorShieldWallProfile(' "$warrior_profile_snapshot" || true)" != "1" ]] ||
   grep -nE '(^|[^[:alnum:]_:])IsSupportedWarrior(LastStand|ShieldBlock|ShieldWall)Profile\(' "$warrior_profile_ai" ||
   grep -nE '(^|[^[:alnum:]_:])IsSupportedWarrior(LastStand|ShieldBlock|ShieldWall)Profile\(' "$warrior_profile_snapshot" ||
   ! grep -Fq '#include "PlayerBots/CoreWarriorDefensiveSpellProfile.h"' "$warrior_profile_simulator" ||
   [[ "$(grep -Fc 'PartyBotHost::IsSupportedWarriorLastStandProfile(' "$warrior_profile_simulator" || true)" != "1" ]] ||
   [[ "$(grep -Fc 'PartyBotHost::IsSupportedWarriorShieldBlockProfile(' "$warrior_profile_simulator" || true)" != "1" ]] ||
   [[ "$(grep -Fc 'PartyBotHost::IsSupportedWarriorShieldWallProfile(' "$warrior_profile_simulator" || true)" != "1" ]] ||
   grep -nE '(^|[^[:alnum:]_:])IsSupportedWarrior(LastStand|ShieldBlock|ShieldWall)Profile\(' "$warrior_profile_simulator"; then
    echo "::error::Warrior SpellEntry profile inspection must live in PartyBotHost; Engine and simulator must not use compatibility bridges."
    exit 1
fi
if grep -R -nE 'WarriorDefensiveSpellProfile\.h|IsSupportedWarrior(LastStand|ShieldBlock|ShieldWall)Profile' "$ROOT/src/game/PlayerBots/Engine" --include='*.h' --include='*.cpp' --exclude='CoreCombatSimulator.cpp'; then
    echo "::error::Production Engine must not include or call Core SpellEntry profile helpers."
    exit 1
fi
echo "[CoreBoundary] PASS: Warrior SpellEntry profile checks are Host-only; Engine consumes detached support flags; simulator includes Host directly."



# DecisionTrace is an Engine value consumer; Core Player/Unit/SpellEntry facts
# must be sampled by the owning-Map Host before crossing this boundary.
trace_header="$ROOT/src/game/PlayerBots/Engine/DecisionTrace.h"
trace_source="$ROOT/src/game/PlayerBots/Engine/DecisionTrace.cpp"
trace_host="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
trace_simulator="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if grep -nE '#include[[:space:]]+"(Player|Unit|SpellEntry)\.h"|class (Player|Unit|SpellEntry);|Player[[:space:]]+const[[:space:]]*\*|Unit[[:space:]]+const[[:space:]]*\*|SpellEntry[[:space:]]+const[[:space:]]*\*|bot->Get(GUIDLow|Class|Health|MaxHealth)|target->GetGUIDLow|spell->(Id|SpellName)' "$trace_header" "$trace_source"; then
    echo "::error::DecisionTrace must consume detached actor/target/spell values, not Core gameplay objects."
    exit 1
fi
if grep -nE '#include[[:space:]]+"(Config/Config|Log|World)\.h"|sConfig|sLog|LOG_BASIC|LOG_LVL_MINIMAL' "$trace_source"; then
    echo "::error::DecisionTrace Engine implementation must not read Core Config or Log services."
    exit 1
fi
if ! grep -Fq 'using OutputSink = void (*)(char const* line);' "$trace_header" ||
   ! grep -Fq 'void BeginTick(bool enabled) const;' "$trace_header" ||
   ! grep -Fq 'void WriteLog(char const* format, ...) const ATTR_PRINTF(2, 3);' "$trace_header" ||
   ! grep -Fq 'std::vsnprintf(message, sizeof(message), format, args)' "$trace_source" ||
   ! grep -Fq 'm_outputSink(message);' "$trace_source" ||
   ! grep -Fq '#include "Log.h"' "$trace_host" ||
   ! grep -Fq 'void WritePartyBotDecisionTraceLog(char const* line)' "$trace_host" ||
   ! grep -Fq 'sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL, "%s", line);' "$trace_host" ||
   ! grep -Fq 'm_decisionTrace.SetOutputSink(&WritePartyBotDecisionTraceLog);' "$trace_host" ||
   ! grep -Fq 'm_decisionTrace.BeginTick(sConfig.GetBoolDefault("PlayerBot.DecisionTrace", false));' "$trace_host" ||
   [[ "$(grep -Fc 'InitializeDecisionTraceOutput();' "$ROOT/src/game/PlayerBots/PartyBotAI.h" || true)" != "3" ]] ||
   ! grep -Fq 'void PartyBotAI::BeginDecisionTraceTick()' "$trace_host" ||
   ! grep -Fq 'BeginDecisionTraceTick();' "$trace_host"; then
    echo "::error::DecisionTrace enablement and output must be injected by the owning-Map PartyBotAI Host."
    exit 1
fi
if [[ "$(grep -Fc '.BeginDecisionTraceTick();' "$trace_simulator" || true)" != "9" ]] ||
   grep -nE '\.m_decisionTrace[.]BeginTick[(]' "$trace_simulator"; then
    echo "::error::CoreCombatSimulator must route all DecisionTrace tick setup through the PartyBotAI Host."
    exit 1
fi

   if ! grep -Fq 'struct DecisionTraceActor' "$trace_header" ||
   ! grep -Fq 'std::is_trivially_copyable<DecisionTraceActor>::value' "$trace_header" ||
   ! grep -Fq 'DecisionTraceActor const& actor' "$trace_header" ||
   ! grep -Fq 'MakeDecisionTraceActor(' "$trace_host" ||
   ! grep -Fq 'MakeDecisionTraceActorWithHealth(' "$trace_host" ||
   ! grep -Fq 'actor.health = bot->GetHealth();' "$trace_host" ||
   ! grep -Fq 'actor.maxHealth = bot->GetMaxHealth();' "$trace_host" ||
   ! grep -Fq 'm_decisionTrace.Record(actor, event, targetGuidLow, spellId, spellName' "$trace_host"; then
    echo "::error::DecisionTrace detached-value projection or Host sampling is incomplete."
    exit 1
fi
if grep -nE 'm_decisionTrace[.][A-Za-z]+[(][[:space:]]*me[[:space:]]*,' "$trace_host"; then
    echo "::error::PartyBotAI must project Core Player data before calling DecisionTrace."
    exit 1
fi
if [[ "$(grep -Fc 'MakeSimulatorDecisionTraceActor(' "$trace_simulator" || true)" != "11" ]] ||
   ! grep -Fq 'DecisionTraceActor MakeSimulatorDecisionTraceActor(' "$trace_simulator" ||
   ! grep -Fq 'DecisionTrace const& trace' "$trace_simulator" ||
   ! grep -Fq 'DecisionTraceActor actor = {};' "$trace_simulator" ||
   grep -Fq 'PartyBotEngine::DecisionTraceActor actor' "$trace_simulator" ||
   ! grep -Fq 'if (!trace.IsEnabled() || !bot)' "$trace_simulator" ||
   ! grep -Fq '#include "PlayerBots/Engine/DecisionTrace.h"' "$trace_simulator" ||
   ! grep -Fq 'MakeSimulatorDecisionTraceActor(partyTraceAI.m_decisionTrace, tank)' "$trace_simulator" ||
   ! grep -Fq 'MakeSimulatorDecisionTraceActor(engineActionAI.m_decisionTrace, healer)' "$trace_simulator" ||
   grep -nE 'm_decisionTrace[.][A-Za-z]+[(][[:space:]]*(tank|healer)[[:space:]]*,' "$trace_simulator"; then
    echo "::error::CoreCombatSimulator must project Player facts in its test Host before calling DecisionTrace."
    exit 1
fi
echo "[CoreBoundary] PASS: DecisionTrace receives detached values and Host-injected config/log services; production and simulator Hosts own Core access."

 
# Who List policy is copied to an async task as a scalar before scheduling.
who_list_task_block="$(sed -n '/^class WhoListClientQueryTask$/,/^};/p' "$misc_handler_source")"
who_list_handler_block="$(sed -n '/^void WorldSession::HandleWhoOpcode(/,/^}/p' "$misc_handler_source")"
who_list_snapshot_line="$(grep -nF 'task.includeSessionOwnedPlayers = ShouldIncludeSessionOwnedPlayersInWhoList();' "$misc_handler_source" | head -1 | cut -d: -f1 || true)"
who_list_dispatch_line="$(grep -nF 'sWorld.AddAsyncTask(std::move(task));' "$misc_handler_source" | head -1 | cut -d: -f1 || true)"
if ! grep -Fq 'void SetShowInWhoList(bool visible)' "$core_combat_simulator_source" ||
   ! grep -Fq 'whoListHiddenByDefault' <<< "$session_policy_fixture_block" ||
   ! grep -Fq 'whoListVisibleWhenEnabled' <<< "$session_policy_fixture_block" ||
   ! grep -Fq 'whoListHiddenWithoutPolicy' <<< "$session_policy_fixture_block" ||
   ! grep -Fq 'bool includeSessionOwnedPlayers;' <<< "$who_list_task_block" ||
   ! grep -Fq 'if (!includeSessionOwnedPlayers && pPlayer->GetSession()->HasSessionOwnedContext())' <<< "$who_list_task_block" ||
   grep -nE 'ShouldIncludeSessionOwnedPlayersInWhoList|m_sessionPolicy|WorldSessionPolicy' <<< "$who_list_task_block" ||
   ! grep -Fq 'task.includeSessionOwnedPlayers = ShouldIncludeSessionOwnedPlayersInWhoList();' <<< "$who_list_handler_block" ||
   [[ -z "$who_list_snapshot_line" || -z "$who_list_dispatch_line" ]] ||
   [[ "$who_list_snapshot_line" -ge "$who_list_dispatch_line" ]]; then
    echo "::error::Who List visibility must be host-policy sampled and copied to the async task before dispatch; the worker must consume only the bool."
    exit 1
fi
echo "[CoreBoundary] PASS: Who List policy is sampled on the request path and copied as a bool; async task does not re-enter Session policy."

 
# Creature::AddCooldown must have a real Map-clock/World-clock runtime fixture.
creature_cooldown_probe_block="$(sed -n '/^class SimulatorCreatureCooldownProbe final : public Creature$/,/^};/p' "$core_combat_simulator_source")"
creature_cooldown_fixture_block="$(sed -n '/^bool RunCreatureCooldownMapClockSmokeTest(Map& map)$/,/^}/p' "$core_combat_simulator_source")"
creature_cooldown_aggregate_line="$(grep -nF 'bool const creatureCooldownPassed =' "$core_combat_simulator_source" | head -1 | cut -d: -f1 || true)"
if ! grep -Fq 'm_cooldownMap.FindBySpellId(spellId)' <<< "$creature_cooldown_probe_block" ||
   ! grep -Fq 'GetSpellCDExpireTime(expiry)' <<< "$creature_cooldown_probe_block" ||
   ! grep -Fq 'map.GetCurrentClockTime()' <<< "$creature_cooldown_fixture_block" ||
   ! grep -Fq 'sWorld.GetCurrentClockTime()' <<< "$creature_cooldown_fixture_block" ||
   ! grep -Fq 'creature->AddCooldown(&cooldownSpell, nullptr, false, cooldownDurationMs);' <<< "$creature_cooldown_fixture_block" ||
   ! grep -Fq 'mapClockBeforeAdd + std::chrono::milliseconds(cooldownDurationMs)' <<< "$creature_cooldown_fixture_block" ||
   ! grep -Fq 'creature->UpdateCooldowns(mapClockBeforeAdd);' <<< "$creature_cooldown_fixture_block" ||
   ! grep -Fq 'creature->UpdateCooldowns(mapClockAfterExpiry);' <<< "$creature_cooldown_fixture_block" ||
   ! grep -Fq 'deadlineAnchoredToMap && retainedAtMapClock &&' <<< "$creature_cooldown_fixture_block" ||
   ! grep -Fq 'prunedAfterMapDeadline && detached' <<< "$creature_cooldown_fixture_block" ||
   [[ -z "$creature_cooldown_aggregate_line" ]] ||
   ! grep -Fq 'creatureCooldownPassed && creatureCombatPassed' "$core_combat_simulator_source"; then
    echo "::error::Creature::AddCooldown needs a Map/World-skew Core-backed runtime fixture and aggregate gate."
    exit 1
fi
echo "[CoreBoundary] PASS: Creature final cooldown override is covered by a Map/World-skew runtime fixture and the aggregate simulator."

 
# Map destruction and Player removal are immutable lifecycle observations. The
# generic Core callback must not lend Map/Player objects to observer consumers.
map_runtime_header="$ROOT/src/game/Maps/MapRuntimeObserver.h"
map_runtime_source="$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
map_lifecycle_test="$ROOT/src/game/AI/tests/PlayerDamageObserverTests.cpp"
map_source="$ROOT/src/game/Maps/Map.cpp"
map_destroying_api="$(sed -n '/^struct MapDestroyingObservation$/,/^};/p' "$map_runtime_header")"
player_removal_api="$(sed -n '/^struct PlayerRemovingFromMapObservation$/,/^};/p' "$map_runtime_header")"
map_removal_core_block="$(sed -n '/^void Map::Remove(Player\* player, bool remove)/,/^}/p' "$map_source")"
map_destroy_core_block="$(sed -n '/^Map::~Map()/,/^}/p' "$map_source")"
map_removal_host_block="$(sed -n '/^    void OnPlayerRemovingFromMap(/,/^    void OnPointMovementFinished(/p' "$partybot_map_observer_source")"
map_destroy_host_block="$(sed -n '/^    void OnMapDestroying(/,/^private:/p' "$partybot_map_observer_source")"
if [[ -z "$map_destroying_api" || -z "$player_removal_api" ]] ||
   ! grep -Fq "std::uint32_t mapId = 0;" <<<"$map_destroying_api" ||
   ! grep -Fq "std::uint32_t instanceId = 0;" <<<"$map_destroying_api" ||
   ! grep -Fq "std::uint64_t mapLifetimeGeneration = 0;" <<<"$map_destroying_api" ||
   ! grep -Fq "std::uint64_t actorGuid = 0;" <<<"$player_removal_api" ||
   ! grep -Fq "std::uint64_t mapBindingGeneration = 0;" <<<"$player_removal_api" ||
   ! grep -Fq "std::uint32_t groupId = 0;" <<<"$player_removal_api" ||
   ! grep -Fq "std::vector<CoreRuntime::SpellRuntimeId> currentSpellRuntimeIds;" <<<"$player_removal_api" ||
   ! grep -Fq "OnMapDestroying(MapDestroyingObservation const&)" "$map_runtime_header" ||
   ! grep -Fq "OnPlayerRemovingFromMap(PlayerRemovingFromMapObservation const&)" "$map_runtime_header" ||
   grep -nE "OnMapDestroying\([^)]*(Map|Player)[[:space:]]*[*&]|OnPlayerRemovingFromMap\([^)]*(Map|Player)[[:space:]]*[*&]" "$map_runtime_header" ||
   ! grep -Fq "NotifyMapDestroying(observation);" <<<"$map_destroy_core_block" ||
   ! grep -Fq "observation.currentSpellRuntimeIds.push_back(spellRuntimeId);" <<<"$map_removal_core_block" ||
   ! grep -Fq "observation.mapBindingGeneration = player->GetMapBindingGeneration();" <<<"$map_removal_core_block" ||
   ! grep -Fq "NotifyPlayerRemovingFromMap(observation);" <<<"$map_removal_core_block" ||
   ! grep -Fq "player->SetMapBindingGeneration(0);" <<<"$map_removal_core_block" ||
   ! grep -Fq "o.OnMapDestroying(observation);" "$map_runtime_source" ||
   ! grep -Fq "o.OnPlayerRemovingFromMap(observation);" "$map_runtime_source" ||
   grep -nE "OnMapDestroying\([^)]*(Map|Player)[[:space:]]*[*&]|OnPlayerRemovingFromMap\([^)]*(Map|Player)[[:space:]]*[*&]|NotifyMapDestroying\([^)]*(Map|Player)[[:space:]]*[*&]|NotifyPlayerRemovingFromMap\([^)]*(Map|Player)[[:space:]]*[*&]" "$map_runtime_header" "$map_runtime_source" ||
   [[ -z "$map_removal_host_block" || -z "$map_destroy_host_block" ]] ||
   grep -nE "Map const&|Player const&|Map[[:space:]]*\*|Player[[:space:]]*\*" <<<"$map_removal_host_block$map_destroy_host_block" ||
   ! grep -Fq "observation.currentSpellRuntimeIds" <<<"$map_removal_host_block" ||
   ! grep -Fq "currentSpellRuntimeIds.begin()" "$party_spell_correlation_store_source" ||
   ! grep -Fq "currentSpellRuntimeIds.end()" "$party_spell_correlation_store_source" ||
   ! grep -Fq "m_detachedSpellCorrelations.insert(it->first)" "$party_spell_correlation_store_source" ||
   ! grep -Fq "observation.mapBindingGeneration" <<<"$map_removal_host_block" ||
   ! grep -Fq "observation.groupId" <<<"$map_removal_host_block" ||
   ! grep -Fq "observation.mapLifetimeGeneration" <<<"$map_destroy_host_block" ||
   ! grep -Fq "NotifyMapDestroying(mapDestroying)" "$map_lifecycle_test" ||
   ! grep -Fq "NotifyPlayerRemovingFromMap(playerRemoval)" "$map_lifecycle_test" ||
   ! grep -Fq "lastPlayerRemoval.currentSpellRuntimeIds[1]" "$map_lifecycle_test"; then
    echo "::error::Map destruction/removal observer lifecycle must transport copied identities only, preserve live Spell terminal fencing, and be covered by value-event tests."
    exit 1
fi
echo "[CoreBoundary] PASS: Map destruction and Player removal observers carry detached lifecycle identities; borrowed Map/Player refs remain outside these callbacks."

 
# SpellHandler forwards the client's generic ItemUse protocol metadata only.
# It must not import Bot policy/Engine or reinterpret bag/slot/spell-slot data.
spell_handler_source="$ROOT/src/game/Handlers/SpellHandler.cpp"
spell_handler_item_use_block="$(sed -n '/^void WorldSession::HandleUseItemOpcode(/,/^}/p' "$spell_handler_source")"
if [[ -z "$spell_handler_item_use_block" ]] ||
   grep -nE 'PlayerBot|PartyBot|PartyCoordinator|PartyBotEngine|PlayerBots/Engine' "$spell_handler_source" ||
   ! grep -Fq 'pUser->CastItemUseSpell(pItem, const_cast<SpellCastTargets&>(packet.targets),' <<<"$spell_handler_item_use_block" ||
   ! grep -Fq 'packet.bagIndex, packet.slot, packet.spellSlot);' <<<"$spell_handler_item_use_block"; then
    echo "::error::SpellHandler must remain a generic ItemUse packet validator/metadata forwarder; Bot policy belongs outside this handler."
    exit 1
fi
echo "[CoreBoundary] PASS: SpellHandler keeps generic ItemUse validation and forwards bag/slot/spell-slot metadata without Bot/Engine dependencies."

 
# Generated PartyBots take the in-memory SpawnNewPlayer route, not LoginPlayer.
# Pin the real AddBot -> PartyBotAI -> Player::Create path and prove that both a
# direct SaveToDB attempt and a save-enabled Manager logout still cannot persist.
temporary_partybot_source="$ROOT/src/game/PlayerBots/PlayerBotAI.cpp"
partybot_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
player_source="$ROOT/src/game/Objects/Player.cpp"
temporary_partybot_fixture_block="$(sed -n '/^bool RunTemporaryPartyBotSpawnLifecycleSmokeTest(Map& map)$/,/^}/p' "$core_combat_simulator_source")"
if [[ -z "$temporary_partybot_fixture_block" ]] ||
   ! grep -Fq 'if (!RunTemporaryPartyBotSpawnLifecycleSmokeTest(map))' "$core_combat_simulator_source" ||
   ! grep -Fq 'PlayerBotAI* const temporaryAI = new PartyBotAI(' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'manager.AddBot(temporaryAI)' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'manager.UpdateManagedBotsOnce()' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'botPlayer->IsSavingDisabled()' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'botPlayer->GetBoundInstance(map.GetId())' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'generatedInstanceBindNonPermanent' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'SELECT guid FROM character_instance WHERE guid = %u AND instance = %u' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'SELECT id FROM instance WHERE id = %u AND map = %u' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'owningMapInstanceStatePreexisted' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'generatedPlayerReusesOwningMapState' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'owningMapInstanceStateRetainedAfterSpawn' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'owningMapInstanceStateRetainedAfterLogout' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'MapPersistentState* const owningMapPersistentState = map.GetPersistentState();' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'mapInstanceRowPresentAfterLogout' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'map.GetPersistentState() == owningMapPersistentState' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'm_persistentState = sMapPersistentStateMgr.AddPersistentState(m_mapEntry, GetInstanceId(), 0, IsDungeon());' "$ROOT/src/game/Maps/Map.cpp" ||
   ! grep -Fq 'if (!load)' "$ROOT/src/game/Maps/MapPersistentStateMgr.cpp" ||
   ! grep -Fq 'dungeonState->SaveToDB();' "$ROOT/src/game/Maps/MapPersistentStateMgr.cpp" ||
   ! grep -Fq 'time(nullptr) + 3600, true, true' "$temporary_partybot_source" ||
   ! grep -Fq 'newChar->BindToInstance(state, false, true);' "$temporary_partybot_source" ||
   ! grep -Fq 'botPlayer->SaveToDB(false, true)' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'manager.SetSavingAllowed(true)' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'manager.IsSavingAllowedForTest()' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'sess->LogoutPlayer(m_confAllowSaving)' "$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp" ||
   ! grep -Fq '!cleanupSession->IsLogingOut()' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'SELECT guid FROM characters WHERE guid = %u' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'entryLifetime.use_count() == 1' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'sWorld.UpdateSessions(0)' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'entryReleased' <<<"$temporary_partybot_fixture_block" ||
   ! grep -Fq 'if (!RunTemporaryPartyBotSpawnLifecycleSmokeTest(map))' "$core_combat_simulator_source" ||
   ! grep -Fq 'return SpawnNewPlayer(sess, m_class, m_race' "$partybot_source" ||
   ! grep -Fq 'bool PlayerBotAI::SpawnNewPlayer(' "$temporary_partybot_source" ||
   ! grep -Fq 'm_saveDisabled = true; // only temporary bots are created this way' "$player_source"; then
    echo "::error::Temporary PartyBot lifecycle must exercise PlayerBotMgr::AddBot(PlayerBotAI*), PartyBotAI::SpawnNewPlayer, save-disabled Player::Create, save-enabled logout and final Session/Entry cleanup."
    exit 1
fi
temporary_partybot_post_logout_state_block="$(sed -n '/bool const owningMapInstanceStateRetainedAfterLogout =/,/;/p' <<<"$temporary_partybot_fixture_block")"
if [[ -z "$temporary_partybot_post_logout_state_block" ]] ||
   grep -Fq 'instanceBind->state' <<<"$temporary_partybot_post_logout_state_block"; then
    echo "::error::Post-logout Map persistent-state validation must use the Map-owned snapshot, never the destroyed Player's InstancePlayerBind."
    exit 1
fi
echo "[CoreBoundary] PASS: generated temporary PartyBot uses the real in-memory spawn path, stays non-persistent, and validates Map-owned state without dereferencing the retired Player binding."

# Generic PlayerAI callbacks are separate lifecycle/actor hooks, not Bot policy.
# In particular, per-actor damage invalidation/trace and Group-wide passive
# damage observation intentionally serve different audiences and must coexist.
player_ai_header="$ROOT/src/game/AI/PlayerAI.h"
unit_source="$ROOT/src/game/Objects/Unit.cpp"
map_source="$ROOT/src/game/Maps/Map.cpp"
bot_mgr_source="$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp"
player_bot_ai_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
player_damage_observer_source="$ROOT/src/game/PlayerBots/PartyBotDamageObserver.cpp"
observed_damage_notification_source="$ROOT/src/game/PlayerBots/Engine/ObservedDamageNotification.cpp"
player_ai_damage_api="$(grep -A2 -F 'virtual void OnDamageTaken(' "$player_ai_header")"
unit_damage_callback_block="$(sed -n '/auto NotifyPlayerDamageTaken =/,/^[[:space:]]*};/p' "$unit_source")"
player_death_state_block="$(sed -n '/^void Player::SetDeathState(DeathState s)/,/^}/p' "$player_source")"
map_player_remove_block="$(sed -n '/^void Map::Remove(Player\* player, bool remove)/,/^}/p' "$map_source")"
bot_shutdown_flush_block="$(sed -n '/^void PlayerBotMgr::FlushEncounterTracesForShutdown()/,/^}/p' "$bot_mgr_source")"
partybot_actor_damage_block="$(sed -n '/^void PartyBotAI::OnDamageTaken(/,/^}/p' "$player_bot_ai_source")"
if [[ -z "$player_ai_damage_api" || -z "$unit_damage_callback_block" ||
      -z "$player_death_state_block" || -z "$map_player_remove_block" ||
      -z "$bot_shutdown_flush_block" || -z "$partybot_actor_damage_block" ]] ||
   ! grep -Fq 'virtual void OnAliveStateChanged(bool /*wasAlive*/, bool /*isAlive*/) {}' "$player_ai_header" ||
   ! grep -Fq 'virtual void OnServerShutdown() {}' "$player_ai_header" ||
   ! grep -Fq 'virtual void OnMapLeave(uint32 /*mapId*/, uint32 /*instanceId*/) {}' "$player_ai_header" ||
   ! grep -Fq 'playerAI->OnAliveStateChanged(cur, IsAlive());' <<<"$player_death_state_block" ||
   ! grep -Fq 'Unit::SetDeathState(s);' <<<"$player_death_state_block" ||
   ! grep -Fq 'player->AI()->OnMapLeave(GetId(), GetInstanceId());' <<<"$map_player_remove_block" ||
   ! grep -Fq 'entry.second->ai->OnServerShutdown();' <<<"$bot_shutdown_flush_block" ||
   ! grep -Fq 'm_partyBotEngine.InvalidateDecisionState();' <<<"$partybot_actor_damage_block" ||
   ! grep -Fq 'RecordEncounterDamageTaken(' <<<"$partybot_actor_damage_block" ||
   ! grep -Fq 'NotifyPlayerDamageObservers(event);' <<<"$unit_damage_callback_block" ||
   ! grep -Fq 'observer->OnDamageTaken(' <<<"$unit_damage_callback_block" ||
   ! grep -Fq 'event.attackerGuid, event.damageAmount, healthBefore, healthAfter,' <<<"$unit_damage_callback_block" ||
   ! grep -Fq 'event.spellId, event.damageType);' <<<"$unit_damage_callback_block" ||
   ! grep -Fq 'MakePartyBotObservedDamageEvent(event)' "$player_damage_observer_source" ||
   ! grep -Fq 'PartyBotEngine::NotifyObservedDamage(observed);' "$player_damage_observer_source" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(' "$observed_damage_notification_source" ||
   grep -nE 'PlayerBot|PartyBot|PartyCoordinator|Engine' "$unit_source" ||
   grep -nE 'PlayerBot|PartyBot|PartyCoordinator|Engine' "$player_ai_header"; then
    echo "::error::PlayerAI lifecycle hooks and damage paths must remain generic: death/map/shutdown callbacks are distinct, per-actor damage invalidates that AI's decision state, and the passive value observer separately feeds Group/Raid damage without Bot coupling in generic Core."
    exit 1
fi
echo "[CoreBoundary] PASS: PlayerAI lifecycle callbacks stay generic; actor-scoped damage invalidation/trace and Group-wide value-only damage observation remain separate, complementary paths."

# Death and source-Map departure report a detached member-unavailable identity.
# Engine resolves only the retained (Group, Map, instance) shard and releases
# both target-side and owner-side rows; Host callbacks do not mutate Coordinator.
member_unavailable_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
member_unavailable_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
member_unavailable_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
member_unavailable_ai_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
member_unavailable_ai_header="$ROOT/src/game/PlayerBots/PartyBotAI.h"
partybot_death_block="$(sed -n '/^void PartyBotAI::OnAliveStateChanged(/,/^}/p' "$member_unavailable_ai_source")"
partybot_map_leave_block="$(sed -n '/^void PartyBotAI::OnMapLeave(/,/^}/p' "$member_unavailable_ai_source")"
if [[ -z "$partybot_death_block" || -z "$partybot_map_leave_block" ]] ||
   ! grep -Fq 'bool NotifyPartyMemberUnavailable(' "$member_unavailable_engine_header" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId)' "$member_unavailable_engine_source" ||
   ! grep -Fq 'coordinator->ReleaseReservationsForTarget(memberGuid);' "$member_unavailable_engine_source" ||
   ! grep -Fq 'coordinator->ReleaseOwner(memberGuid);' "$member_unavailable_engine_source" ||
   ! grep -Fq 'PartyBotEngine::NotifyPartyMemberUnavailable(' <<<"$partybot_death_block" ||
   ! grep -Fq 'PartyBotEngine::NotifyPartyMemberUnavailable(' <<<"$partybot_map_leave_block" ||
   grep -nE 'ReleaseReservationsForTarget|ReleaseOwner' <<<"$partybot_death_block$partybot_map_leave_block" ||
   ! grep -Fq 'uint32 m_partyCoordinatorGroupId = 0;' "$member_unavailable_ai_header" ||
   ! grep -Fq 'm_partyCoordinatorGroupId = group->GetId();' "$member_unavailable_ai_source" ||
   ! grep -Fq 'm_partyCoordinatorGroupId = 0;' "$member_unavailable_ai_source" ||
   ! grep -Fq 'TestPartyMemberUnavailableNotificationCleansBothRolesOnExactShard' "$member_unavailable_tests" ||
   ! grep -Fq 'f55uOwnerOneAI->m_partyCoordinatorGroupId = f55uGroup->GetId();' "$core_combat_simulator_source" ||
   ! grep -Fq 'f55uOwnerTwoAI->m_partyCoordinatorGroupId = f55uGroup->GetId();' "$core_combat_simulator_source" ||
   ! grep -Fq 'f55vLeaverAI->m_partyCoordinatorGroupId = f55vGroupId;' "$core_combat_simulator_source" ||
   ! grep -Fq 'f55vPeerAI->m_partyCoordinatorGroupId = f55vGroupId;' "$core_combat_simulator_source" ||
   ! grep -Fq 'F55u DungeonMap unload assertion missing' "$simulator_runner"; then
    echo "::error::PartyBot death/map-leave reservation cleanup must use detached retained-shard identity and the Engine-owned member-unavailable route; Host callbacks must not mutate Coordinator rows."
    exit 1
fi
echo "[CoreBoundary] PASS: death/map-leave cleanup forwards the retained Group/Map/instance identity; Engine releases both target and owner reservations only in that exact shard."

# Other Host lifecycle exits may release only this Bot's rows. Keep that operation
# behind the Engine exact-shard API and make its narrower semantics explicit.
owner_release_api_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
owner_release_api_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
owner_release_test_source="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
owner_release_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
owner_release_call_count="$(grep -Fc 'PartyBotEngine::NotifyPartyCoordinatorOwnerReleased(' "$owner_release_host_source" || true)"
if [[ "$owner_release_call_count" != "4" ]] ||
   grep -nF -- 'm_partyCoordinator->ReleaseOwner(' "$owner_release_host_source" ||
   ! grep -Fq 'bool NotifyPartyCoordinatorOwnerReleased(' "$owner_release_api_header" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId)' "$owner_release_api_source" ||
   ! grep -Fq 'coordinator->ReleaseOwner(ownerGuid);' "$owner_release_api_source" ||
   ! grep -Fq 'TestNotifyPartyCoordinatorOwnerReleasedOnlyCleansOwnerRowsOnExactShard' "$owner_release_test_source"; then
    echo "::error::Owner-only reservation cleanup must be mediated by the Engine exact-shard API, preserve target-side work and be used by the four existing Host exit paths."
    exit 1
fi
echo "[CoreBoundary] PASS: four Host owner-only exits delegate to an exact-shard Engine operation; target-side reservations are preserved."
# Resurrection Core Spell terminal releases only its exact corpse/owner row
# through the Engine-resolved retained Group/Map/instance shard.
resurrection_terminal_api_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
resurrection_terminal_api_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
resurrection_terminal_test_source="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
resurrection_terminal_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
resurrection_terminal_block="$(sed -n '/^void PartyBotAI::OnSpellCastFinished(/,/^}/p' "$resurrection_terminal_host_source")"
resurrection_terminal_call_count="$(grep -Fc 'PartyBotEngine::NotifyResurrectionReservationReleased(' "$resurrection_terminal_host_source" || true)"
if [[ "$resurrection_terminal_call_count" != "1" ]] ||
   grep -nF -- 'm_partyCoordinator->ReleaseReservation(' <<<"$resurrection_terminal_block" ||
   ! grep -Fq 'bool NotifyResurrectionReservationReleased(' "$resurrection_terminal_api_header" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId)' "$resurrection_terminal_api_source" ||
   ! grep -Fq 'ReservationType::Resurrection, targetGuid, ownerGuid' "$resurrection_terminal_api_source" ||
   ! grep -Fq 'm_partyCoordinatorGroupId, m_partyCoordinatorMapId' <<<"$resurrection_terminal_block" ||
   ! grep -Fq 'TestNotifyResurrectionReservationReleasedOnlyCleansExactShard' "$resurrection_terminal_test_source"; then
    echo "::error::Resurrection terminal cleanup must forward the retained exact shard and owner/target identity to Engine; Host must not mutate Coordinator reservations."
    exit 1
fi
echo "[CoreBoundary] PASS: resurrection terminal cleanup releases only the exact Engine-owned corpse/owner reservation in the retained shard."

# Per-tick Coordinator maintenance is an Engine operation, not a Host mutation.
coordinator_maintenance_api_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
coordinator_maintenance_api_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
coordinator_maintenance_test_source="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
coordinator_maintenance_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
coordinator_maintenance_call_count="$(grep -Fc 'PartyBotEngine::ConfigureAndPrunePartyCoordinator(' "$coordinator_maintenance_host_source" || true)"
if [[ "$coordinator_maintenance_call_count" != "1" ]] ||
   grep -nE 'm_partyCoordinator->(ConfigureEncounterTraceBudget|PruneExpired)\(' "$coordinator_maintenance_host_source" ||
   ! grep -Fq 'bool ConfigureAndPrunePartyCoordinator(' "$coordinator_maintenance_api_header" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId)' "$coordinator_maintenance_api_source" ||
   ! grep -Fq 'coordinator->ConfigureEncounterTraceBudget(detailLimit, importantLimit);' "$coordinator_maintenance_api_source" ||
   ! grep -Fq 'coordinator->PruneExpired(nowMs);' "$coordinator_maintenance_api_source" ||
   ! grep -Fq 'TestConfigureAndPrunePartyCoordinatorUsesExactShard' "$coordinator_maintenance_test_source"; then
    echo "::error::Per-tick PartyCoordinator trace-budget setup and expiry pruning must be mediated by the Engine exact-shard API."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyCoordinator trace-budget setup and expiry pruning are Engine-owned and exact-shard scoped."

# Encounter observation mutates shared encounter state and therefore belongs
# behind the Engine's exact-shard/value-snapshot entrypoint.
encounter_observation_api_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
encounter_observation_api_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
encounter_observation_test_source="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
encounter_observation_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
encounter_observation_call_count="$(grep -Fc 'PartyBotEngine::ObservePartyCoordinatorEncounter(' "$encounter_observation_host_source" || true)"
if [[ "$encounter_observation_call_count" != "1" ]] ||
   grep -nF -- 'm_partyCoordinator->ObserveEncounter(' "$encounter_observation_host_source" ||
   ! grep -Fq 'struct PartySnapshot;' "$encounter_observation_api_header" ||
   ! grep -Fq 'struct EncounterTransition;' "$encounter_observation_api_header" ||
   ! grep -Fq 'bool ObservePartyCoordinatorEncounter(' "$encounter_observation_api_header" ||
   ! grep -Fq 'snapshot.groupId != groupId' "$encounter_observation_api_source" ||
   ! grep -Fq 'snapshot.mapId != mapId' "$encounter_observation_api_source" ||
   ! grep -Fq 'snapshot.instanceId != instanceId' "$encounter_observation_api_source" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId)' "$encounter_observation_api_source" ||
   ! grep -Fq 'coordinator->ObserveEncounter(snapshot, nowMs, settleMs)' "$encounter_observation_api_source" ||
   ! grep -Fq 'TestObservePartyCoordinatorEncounterUsesExactShard' "$encounter_observation_test_source"; then
    echo "::error::Encounter observation must be routed through the Engine using the matching detached snapshot and exact existing Group/Map/instance shard."
    exit 1
fi
echo "[CoreBoundary] PASS: encounter observation is Engine-owned, value-only, and fenced to the exact Group/Map/instance snapshot identity."

# Non-Bot party-member state baselines are Coordinator-owned shared state.
# Host may trace returned detached changes, but only Engine may sample them.
member_state_api_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
member_state_api_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
member_state_test_source="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
member_state_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
member_state_call_count="$(grep -Fc 'PartyBotEngine::ObservePartyCoordinatorMemberStateChanges(' "$member_state_host_source" || true)"
if [[ "$member_state_call_count" != "1" ]] ||
   grep -nF -- 'm_partyCoordinator->ObserveNonBotPartyMemberStateChanges(' "$member_state_host_source" ||
   ! grep -Fq 'struct PartyMemberStateChange;' "$member_state_api_header" ||
   ! grep -Fq 'bool ObservePartyCoordinatorMemberStateChanges(' "$member_state_api_header" ||
   ! grep -Fq 'snapshot.groupId != groupId' "$member_state_api_source" ||
   ! grep -Fq 'snapshot.mapId != mapId' "$member_state_api_source" ||
   ! grep -Fq 'snapshot.instanceId != instanceId' "$member_state_api_source" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId)' "$member_state_api_source" ||
   ! grep -Fq 'coordinator->HasActiveEncounter()' "$member_state_api_source" ||
   ! grep -Fq 'coordinator->ObserveNonBotPartyMemberStateChanges(snapshot)' "$member_state_api_source" ||
   ! grep -Fq 'TestObservePartyCoordinatorMemberStateChangesUsesExactShard' "$member_state_test_source"; then
    echo "::error::Non-Bot member-state sampling must be Engine-owned, active-encounter-only, and fenced to the exact Group/Map/instance snapshot."
    exit 1
fi
echo "[CoreBoundary] PASS: non-Bot member-state sampling uses the exact active Coordinator shard and returns detached changes to Host."

# Shared party heartbeat interval and sequence are Coordinator state. Route
# mutation through Engine and require exact snapshot provenance.
heartbeat_api_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
heartbeat_api_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
heartbeat_test_source="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
heartbeat_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
heartbeat_call_count="$(grep -Fc 'PartyBotEngine::TryBeginPartyCoordinatorHeartbeat(' "$heartbeat_host_source" || true)"
if [[ "$heartbeat_call_count" != "1" ]] ||
   grep -nF -- 'm_partyCoordinator->TryBeginEncounterHeartbeat(' "$heartbeat_host_source" ||
   ! grep -Fq 'struct EncounterHeartbeat;' "$heartbeat_api_header" ||
   ! grep -Fq 'bool TryBeginPartyCoordinatorHeartbeat(' "$heartbeat_api_header" ||
   ! grep -Fq 'heartbeat = EncounterHeartbeat{};' "$heartbeat_api_source" ||
   ! grep -Fq 'snapshot.groupId != groupId' "$heartbeat_api_source" ||
   ! grep -Fq 'snapshot.mapId != mapId' "$heartbeat_api_source" ||
   ! grep -Fq 'snapshot.instanceId != instanceId' "$heartbeat_api_source" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId)' "$heartbeat_api_source" ||
   ! grep -Fq 'coordinator->HasActiveEncounter()' "$heartbeat_api_source" ||
   ! grep -Fq 'coordinator->TryBeginEncounterHeartbeat(nowMs, intervalMs, heartbeat)' "$heartbeat_api_source" ||
   ! grep -Fq 'TestTryBeginPartyCoordinatorHeartbeatUsesExactShard' "$heartbeat_test_source"; then
    echo "::error::Party heartbeat throttle/sequence mutation must be Engine-owned, active-encounter-only, and fenced to the exact Group/Map/instance snapshot."
    exit 1
fi
echo "[CoreBoundary] PASS: party heartbeat mutation is Engine-owned and exact-shard scoped; Host keeps trace admission/output."

# Trace budget counters and one-shot terminal admission are shared Coordinator
# state. Engine routes them by exact Group/Map/instance, without an active-only
# fence so the closed encounter's reserved Terminal event remains admissible.
trace_admission_api_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
trace_admission_api_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
trace_admission_test_source="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
trace_admission_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
trace_admission_call_count="$(grep -Fc 'PartyBotEngine::TryAdmitPartyCoordinatorTraceEvent(' "$trace_admission_host_source" || true)"
if [[ "$trace_admission_call_count" != "4" ]] ||
   grep -nE '(m_partyCoordinator->|coordinator\.)TryAdmitEncounterTraceEvent\(' "$trace_admission_host_source" ||
   ! grep -Fq 'enum class EncounterTraceEventClass : std::uint8_t;' "$trace_admission_api_header" ||
   ! grep -Fq 'enum class EncounterTraceAdmission : std::uint8_t;' "$trace_admission_api_header" ||
   ! grep -Fq 'EncounterTraceAdmission TryAdmitPartyCoordinatorTraceEvent(' "$trace_admission_api_header" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId)' "$trace_admission_api_source" ||
   ! grep -Fq 'coordinator->TryAdmitEncounterTraceEvent(encounterId, eventClass)' "$trace_admission_api_source" ||
   ! grep -Fq 'TestTryAdmitPartyCoordinatorTraceEventUsesExactShardAndClosedTerminal' "$trace_admission_test_source"; then
    echo "::error::Party trace admission must be Engine-owned and exact-shard scoped without blocking the reserved post-close Terminal event."
    exit 1
fi
echo "[CoreBoundary] PASS: trace admission is exact-shard Engine-owned; terminal trace remains available after encounter close."

# Encounter sequence allocation is shared Coordinator state. Ordinary trace
# rows require the active exact shard; delayed Core Spell terminals use a
# bounded ActionTerminal budget tied to the retained last encounter identity.
sequence_api_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
sequence_api_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
sequence_coordinator_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinator.h"
sequence_coordinator_source="$ROOT/src/game/PlayerBots/Engine/PartyCoordinator.cpp"
sequence_test_source="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
sequence_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
sequence_terminal_block="$(sed -n '/^void PartyBotAI::OnSpellCastFinished(/,/^}/p' "$sequence_host_source")"
sequence_close_block="$(sed -n '/^EncounterTransition PartyCoordinator::CloseEncounter/,/^}/p' "$sequence_coordinator_source")"
sequence_call_count="$(grep -Fc 'PartyBotEngine::NextPartyCoordinatorEncounterSequence(' "$sequence_host_source" || true)"
# Shadow member-state tracing adds one more Engine-routed sequence allocation (11 -> 12).
if [[ "$sequence_call_count" != "12" ]] ||
   grep -nE '(m_partyCoordinator->|coordinator\.)NextEncounterSequence\(' "$sequence_host_source" ||
   ! grep -Fq 'std::uint32_t NextPartyCoordinatorEncounterSequence(' "$sequence_api_header" ||
   ! grep -Fq 'EncounterTraceEventClass eventClass)' "$sequence_api_header" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId)' "$sequence_api_source" ||
   ! grep -Fq 'coordinator->HasEncounterTraceIdentity(encounterId, groupId, mapId, instanceId)' "$sequence_api_source" ||
   ! grep -Fq 'if (eventClass == EncounterTraceEventClass::ActionTerminal)' "$sequence_api_source" ||
   ! grep -Fq 'coordinator->NextEncounterActionTerminalSequence(' "$sequence_api_source" ||
   ! grep -Fq 'encounterId, groupId, mapId, instanceId);' "$sequence_api_source" ||
   ! grep -Fq 'coordinator->NextEncounterSequence()' "$sequence_api_source" ||
   ! grep -Fq 'bool HasEncounterTraceIdentity(' "$sequence_coordinator_header" ||
   ! grep -Fq 'NextEncounterActionTerminalSequence(' "$sequence_coordinator_header" ||
   ! grep -Fq 'ActionTerminal,' "$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorEncounterEvents.h" ||
   ! grep -Fq 'm_traceBudgetGroupId = snapshot.groupId;' "$sequence_coordinator_source" ||
   ! grep -Fq 'm_traceBudgetMapId = snapshot.mapId;' "$sequence_coordinator_source" ||
   ! grep -Fq 'm_traceBudgetInstanceId = snapshot.instanceId;' "$sequence_coordinator_source" ||
   ! grep -Fq 'eventClass == EncounterTraceEventClass::ActionTerminal' "$sequence_coordinator_source" ||
   ! grep -Fq 'm_traceActionTerminalEvents >= m_traceImportantLimit' "$sequence_coordinator_source" ||
   ! grep -Fq 'm_traceActionTerminalSequences >= m_traceActionTerminalEvents' "$sequence_coordinator_source" ||
   grep -Fq 'm_encounterSequence = 0;' <<<"$sequence_close_block" ||
   ! grep -Fq 'PartyBotEngine::EncounterTraceEventClass::ActionTerminal' <<<"$sequence_terminal_block" ||
   ! grep -Fq 'm_partyCoordinatorGroupId' <<<"$sequence_terminal_block" ||
   grep -nE 'm_partyCoordinator->(HasActiveEncounter|GetEncounterId|GetEncounterGroupId|GetEncounterMapId|GetEncounterInstanceId)\(' <<<"$sequence_terminal_block" ||
   ! grep -Fq 'TestNextPartyCoordinatorEncounterSequenceUsesExactShard' "$sequence_test_source" ||
   ! grep -Fq 'EncounterTraceEventClass::ActionTerminal' "$sequence_test_source"; then
    echo "::error::Encounter sequences must remain exact-shard Engine-owned; delayed Core Spell terminals must use the bounded retained-identity route."
    exit 1
fi
echo "[CoreBoundary] PASS: ordinary sequences remain active/exact-shard; delayed Core Spell terminals use a bounded retained-identity route; Host has no direct sequence mutation."


# Delayed Core cast terminal traces are retained per (EncounterId, ActionId),
# not in a single mutable slot shared by multiple asynchronous root Spells.
cast_trace_header="$ROOT/src/game/PlayerBots/PartyBotAI.h"
cast_trace_host="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
cast_trace_prepare_block="$(sed -n '/^uint64 PartyBotAI::OnSpellCastPreparing(/,/^}/p' "$cast_trace_host")"
cast_trace_finish_block="$(sed -n '/^void PartyBotAI::OnSpellCastFinished(/,/^}/p' "$cast_trace_host")"
cast_trace_clear_block="$(sed -n '/^void PartyBotAI::ClearPendingCastTraceCorrelation(/,/^}/p' "$cast_trace_host")"
if ! grep -Fq 'std::map<std::tuple<uint64, uint64, bool>, PendingCastTraceCorrelation> m_pendingCastTraceCorrelations;' "$cast_trace_header" ||
   ! grep -Fq 'mapBindingGeneration = 0;' "$cast_trace_header" ||
   ! grep -Fq 'CapturePendingCastTraceCorrelation(PendingCastTraceCorrelation& correlation);' "$cast_trace_header" ||
   ! grep -Fq 'CapturePendingCastTraceCorrelation(pendingTrace->second);' <<<"$cast_trace_prepare_block" ||
   ! grep -Fq 'coordinatorIncarnationId = 0;' "$cast_trace_header" ||
   ! grep -Fq 'traceCoordinatorIncarnationId = pendingTrace.coordinatorIncarnationId;' <<<"$cast_trace_finish_block" ||
   ! grep -Fq 'GetPartyCoordinatorIncarnationId(' <<<"$cast_trace_finish_block" ||
   ! grep -Fq 'me->GetMapBindingGeneration() != traceMapBindingGeneration' <<<"$cast_trace_finish_block" ||
   grep -Fq '!m_partyCoordinator || !m_partyCoordinatorGroupId' <<<"$cast_trace_finish_block" ||
   ! grep -Fq 'std::make_tuple(event.encounterId, event.actionId, true)' "$cast_trace_host" ||
   ! grep -Fq 'it != m_pendingCastTraceCorrelations.end() && !it->second.spellBound' <<<"$cast_trace_clear_block"; then
    echo "::error::Delayed Core cast terminal trace must retain an exact per-action Coordinator incarnation/shard identity and reject stale Coordinator recreation and Map bindings."
    exit 1
fi
echo "[CoreBoundary] PASS: delayed Core cast terminal trace retains keyed prepare-time Coordinator incarnation/shard and is Map-binding plus shard-incarnation fenced."

# A new synchronous cast attempt may retire only its own unbound attempt; it
# must not clear an earlier root Spell awaiting its asynchronous Core terminal.
cast_trace_decision_block="$(sed -n '/^void PartyBotAI::TraceDecision(/,/^uint64 PartyBotAI::OnSpellCastPreparing(/p' "$cast_trace_host")"
if ! grep -Fq 'm_pendingCastTraceCorrelations[std::make_tuple(' <<<"$cast_trace_decision_block" ||
   ! grep -Fq 'm_pendingCastTraceResultActionId' <<<"$cast_trace_decision_block" ||
   ! grep -Fq 'm_pendingCastTraceResultEngineAction = matchesEngineAction;' <<<"$cast_trace_decision_block" ||
   ! grep -Fq 'A Spell-bound row survives until its own Core finish.' <<<"$cast_trace_clear_block" ||
   ! grep -Fq 'if (it != m_pendingCastTraceCorrelations.end() && !it->second.spellBound)' <<<"$cast_trace_clear_block"; then
    echo "::error::Concurrent cast attempts must preserve earlier Spell-bound correlations while pairing each synchronous result independently."
    exit 1
fi
echo "[CoreBoundary] PASS: concurrent cast attempts preserve each Spell-bound correlation by EncounterId/ActionId and Engine/legacy source."

# Snapshot and consume exactly the finishing Spell's row before notifying Engine:
# a successful listener may synchronously dispatch a continuation and re-enter.
cast_terminal_order_block="$(sed -n '/^void PartyBotAI::OnSpellCastFinished(/,/^std::uint32_t PartyBotAI::GetResurrectionSpellId()/p' "$cast_trace_host")"
cast_terminal_snapshot_line="$(grep -nF 'pendingTrace = std::move(pendingTraceIt->second);' <<<"$cast_terminal_order_block" | head -n 1 | cut -d: -f1)"
cast_terminal_notify_line="$(grep -nF 'm_partyBotEngine.NotifyCoreSpellTerminal(event);' <<<"$cast_terminal_order_block" | head -n 1 | cut -d: -f1)"
if [[ -z "$cast_terminal_snapshot_line" || -z "$cast_terminal_notify_line" ||
      "$cast_terminal_snapshot_line" -ge "$cast_terminal_notify_line" ]] ||
   ! grep -Fq 'm_pendingCastTraceCorrelations.erase(pendingTraceIt);' <<<"$cast_terminal_order_block" ||
   ! grep -Fq 'm_pendingCastTraceResultEngineAction == engineAction' <<<"$cast_terminal_order_block" ||
   ! grep -Fq 'traceCoordinatorIncarnationId = pendingTrace.coordinatorIncarnationId;' <<<"$cast_terminal_order_block"; then
    echo "::error::OnSpellCastFinished must consume only its exact trace row before re-entrant Engine continuation dispatch."
    exit 1
fi
echo "[CoreBoundary] PASS: Core terminal trace consumes its exact keyed correlation before re-entrant Engine continuation dispatch."

cast_trace_simulator="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if ! grep -Fq 'engineActionAI.m_partyCoordinatorIncarnationId =' "$cast_trace_simulator" ||
   ! grep -Fq 'engineActionAI.m_partyCoordinatorIncarnationId != 0' "$cast_trace_simulator" ||
   ! grep -Fq 'engineActionAI.m_pendingCastTraceCorrelations.empty()' "$cast_trace_simulator" ||
   ! grep -Fq 'engineActionAI.m_pendingCastTraceResultActionId == 0' "$cast_trace_simulator" ||
   grep -Fq 'm_pendingCastTraceActionId' "$cast_trace_simulator"; then
    echo "::error::Core-backed simulator must assert all keyed cast trace rows and the synchronous result pair are retired, without referencing the removed single-slot field."
    exit 1
fi
echo "[CoreBoundary] PASS: Core-backed simulator validates keyed cast-trace cleanup and does not reference the removed single-slot state."

# The Engine trace API resolves Coordinator shards only through the exact-shard
# registry. Keep the delayed-terminal simulator fixture registered; a local
# make_shared Coordinator proves listener delivery but cannot prove trace routing.
if ! grep -Fq 'PartyCoordinatorRegistry::GetOrCreate(' "$cast_trace_simulator" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(' "$cast_trace_simulator" ||
   ! grep -Fq 'traceCoordinatorRegistered' "$cast_trace_simulator" ||
   ! grep -Fq 'traceEncounterStarted' "$cast_trace_simulator" ||
   ! grep -Fq 'snapshot.groupId = 0x80000000u | (map.GetInstanceId() & 0x7fffffffu);' <<<"$(sed -n '/bool RunEngineCorePlayerSpellHealSmokeTest(/,/^}/p' "$cast_trace_simulator")" ||
   grep -Fq 'std::shared_ptr<PartyCoordinator> coordinator(new PartyCoordinator());' <<<"$(sed -n '/bool RunEngineCorePlayerSpellHealSmokeTest(/,/^}/p' "$cast_trace_simulator")"; then
    echo "::error::Engine Spell terminal simulator must use and verify the exact registered Coordinator shard required by Engine admission/sequence routing."
    exit 1
fi
echo "[CoreBoundary] PASS: delayed Core action-terminal fixture uses the exact registered Coordinator shard required by Engine routing."

cast_trace_runner="$ROOT/tools/partybot-simulator/run-ci.sh"
if ! grep -Fq 'snapshot.groupId = 0x80000000u | (map.GetInstanceId() & 0x7fffffffu);' "$cast_trace_simulator" ||
   grep -Fq 'group=3 map=33 instance=' "$cast_trace_runner" ||
   ! grep -Fq 'f24_group_id=' "$cast_trace_runner" ||
   ! grep -Fq 'group=$f24_group_id' "$cast_trace_runner"; then
    echo "::error::The delayed-terminal trace fixture must use its isolated high-bit Group shard, and run-ci must match F24 candidate rows using the Group ID parsed from that fixture's summary."
    exit 1
fi
echo "[CoreBoundary] PASS: the delayed-terminal fixture uses an isolated synthetic shard and the run-ci F24 parser follows its emitted Group ID."

# The two-Bot F13 target-change budget probe is a second Engine-routed trace
# fixture. Its coordinator must live in a distinct registered shard; otherwise
# AttackStart's GetExisting route fails closed and the 1,025 target switches
# never exercise the shared detail budget.
trace_budget_fixture="$(sed -n '/std::shared_ptr<PartyCoordinator> partyTraceCoordinator =/,/F14: observe an ordinary Player/p' "$cast_trace_simulator")"
if ! grep -Fq 'traceBudgetSnapshot.groupId = 0xc0000000u | (map.GetInstanceId() & 0x3fffffffu);' <<<"$trace_budget_fixture" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetOrCreate(' <<<"$trace_budget_fixture" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(' <<<"$trace_budget_fixture" ||
   ! grep -Fq 'partyTraceCoordinatorIncarnationId =' <<<"$trace_budget_fixture" ||
   ! grep -Fq 'traceBudgetCoordinatorIncarnationId =' <<<"$trace_budget_fixture" ||
   ! grep -Fq 'traceBudgetCoordinatorIncarnationId &&' <<<"$trace_budget_fixture" ||
   ! grep -Fq 'partyTraceAI.m_partyCoordinatorIncarnationId =' <<<"$trace_budget_fixture" ||
   ! grep -Fq 'secondPartyTraceAI.m_partyCoordinatorIncarnationId =' <<<"$trace_budget_fixture" ||
   ! grep -Fq 'partyTraceCoordinatorIncarnationId;' <<<"$trace_budget_fixture" ||
   ! grep -Fq 'traceBudgetCoordinatorIncarnationId;' <<<"$trace_budget_fixture" ||
   ! grep -Fq 'traceBudgetCoordinatorRegistered' <<<"$trace_budget_fixture" ||
   grep -Fq 'std::shared_ptr<PartyCoordinator> traceBudgetCoordinator(new PartyCoordinator());' <<<"$trace_budget_fixture" ||
   ! grep -Fq 'reason=detail_budget_exhausted' "$cast_trace_runner"; then
    echo "::error::The two-Bot detail-budget fixture must bind both PartyBotAI Hosts to each registered shard's immutable incarnation token, restore the original token, and retain the one-shot detail-overflow runtime assertion."
    exit 1
fi
echo "[CoreBoundary] PASS: the two-Bot trace-budget fixture uses registered exact-shard incarnation tokens and retains the one-shot detail-overflow runtime gate."

# Explicit encounter closure is an Engine-owned exact-shard mutation. Host retains
# lifecycle reason/identity, Map-thread scheduling and terminal trace output only.
close_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
close_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
close_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
close_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
if grep -Fq 'm_partyCoordinator->CloseEncounter(' "$close_host_source"; then
    echo "::error::PartyBotAI must not mutate PartyCoordinator encounter closure directly."
    exit 1
fi
close_host_calls="$(grep -Fc 'PartyBotEngine::ClosePartyCoordinatorEncounter(' "$close_host_source" || true)"
if [[ "$close_host_calls" != "5" ]] ||
   ! grep -Fq 'nowMs, "last_partybot_left_map", transition)' "$close_host_source" ||
   ! grep -Fq 'nowMs, "server_shutdown", transition)' "$close_host_source" ||
   ! grep -Fq 'nowMs, "engine_shadow_disabled", transition)' "$close_host_source" ||
   ! grep -Fq 'nowMs, "party_unavailable", transition)' "$close_host_source" ||
   ! grep -Fq 'nowMs, "party_changed", transition)' "$close_host_source"; then
    echo "::error::All five explicit Host close exits must route their retained Group/Map/instance key and original reason through Engine."
    exit 1
fi
close_engine_block="$(sed -n '/^bool ClosePartyCoordinatorEncounter(/,/^}/p' "$close_engine_source")"
if [[ -z "$close_engine_block" ]] ||
   ! grep -Fq 'transition = EncounterTransition{};' <<<"$close_engine_block" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId)' <<<"$close_engine_block" ||
   ! grep -Fq 'coordinator->HasActiveEncounter()' <<<"$close_engine_block" ||
   ! grep -Fq 'coordinator->GetEncounterGroupId() != groupId' <<<"$close_engine_block" ||
   ! grep -Fq 'coordinator->GetEncounterMapId() != mapId' <<<"$close_engine_block" ||
   ! grep -Fq 'coordinator->GetEncounterInstanceId() != instanceId' <<<"$close_engine_block" ||
   ! grep -Fq 'coordinator->CloseEncounter(nowMs, reason)' <<<"$close_engine_block" ||
   ! grep -Fq 'transition.kind == EncounterTransitionKind::Ended' <<<"$close_engine_block" ||
   ! grep -Fq 'ClosePartyCoordinatorEncounter' "$close_engine_header"; then
    echo "::error::Engine close API must reset output, resolve only an existing active exact shard, and return the detached matching Ended transition."
    exit 1
fi
if ! grep -Fq 'void TestClosePartyCoordinatorEncounterUsesExactShard()' "$close_engine_tests" ||
   ! grep -Fq 'TestClosePartyCoordinatorEncounterUsesExactShard();' "$close_engine_tests" ||
   ! grep -Fq 'last_partybot_left_map' "$close_engine_tests" ||
   ! grep -Fq 'missing_shard' "$close_engine_tests" ||
   ! grep -Fq 'wrong_instance' "$close_engine_tests" ||
   ! grep -Fq 'duplicate_close' "$close_engine_tests"; then
    echo "::error::Pure Engine tests must cover exact-shard close, foreign-shard isolation, missing/wrong identities, duplicate close and terminal preservation."
    exit 1
fi

# The F15 simulator Host objects retain the exact Group key whenever their
# Coordinator pointer switches between the real Group shard and the synthetic
# trace-budget shard. Without this, the new Engine exact-shard close correctly
# fails closed during OnServerShutdown and the runtime marker is lost.
close_simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if [[ "$(grep -Fc 'partyTraceAI.m_partyCoordinatorGroupId = group->GetId();' "$close_simulator_source" || true)" != "2" ]] ||
   [[ "$(grep -Fc 'secondPartyTraceAI.m_partyCoordinatorGroupId = group->GetId();' "$close_simulator_source" || true)" != "2" ]] ||
   [[ "$(grep -Fc 'partyTraceAI.m_partyCoordinatorGroupId = traceBudgetSnapshot.groupId;' "$close_simulator_source" || true)" != "1" ]] ||
   [[ "$(grep -Fc 'secondPartyTraceAI.m_partyCoordinatorGroupId = traceBudgetSnapshot.groupId;' "$close_simulator_source" || true)" != "1" ]]; then
    echo "::error::F15 simulator Host fixtures must retain exact Group IDs across original and trace-budget Coordinator bindings."
    exit 1
fi
# Cast-trace Host code consumes only the Engine's detached exact-shard encounter view.
cast_view_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
cast_capture_block="$(sed -n '/^void PartyBotAI::CapturePendingCastTraceCorrelation(/,/^}/p' "$cast_view_host_source")"
cast_decision_block="$(sed -n '/^void PartyBotAI::TraceDecision(/,/^}/p' "$cast_view_host_source")"
cast_prepare_block="$(sed -n '/^uint64 PartyBotAI::OnSpellCastPreparing(/,/^}/p' "$cast_view_host_source")"
cast_trace_blocks="$(printf '%s\n%s\n%s\n' "$cast_capture_block" "$cast_decision_block" "$cast_prepare_block")"
for forbidden_cast_read in \
    'm_partyCoordinator->HasActiveEncounter(' \
    'm_partyCoordinator->GetEncounterId(' \
    'm_partyCoordinator->GetEncounterGroupId(' \
    'm_partyCoordinator->GetEncounterMapId(' \
    'm_partyCoordinator->GetEncounterInstanceId(' \
    'm_partyCoordinator->GetEncounterElapsedMs('; do
    if grep -Fq "$forbidden_cast_read" <<<"$cast_trace_blocks"; then
        echo "::error::Cast-trace Host methods must not inspect Coordinator encounter state: $forbidden_cast_read"
        exit 1
    fi
done
cast_view_calls="$(grep -Fc 'PartyBotEngine::GetPartyCoordinatorEncounterView(' <<<"$cast_trace_blocks" || true)"
if [[ "$cast_view_calls" != "4" ]] ||
   ! grep -Fq 'coordinator->GetIncarnationId() != expectedIncarnationId' "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp" ||
   ! grep -Fq 'void TestGetPartyCoordinatorEncounterViewUsesExactShard()' "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp" ||
   ! grep -Fq 'TestGetPartyCoordinatorEncounterViewUsesExactShard();' "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"; then
    echo "::error::Cast-trace Host paths must use the detached exact-shard encounter view and must not inspect Coordinator state."
    exit 1
fi
echo "[CoreBoundary] PASS: cast-trace correlation consumes the Engine-owned detached encounter view; Host does not read Coordinator encounter state."

# The last-mile direct-damage and crowd-control Host guards consume only
# Engine's detached exact-shard encounter view; no Host-side Coordinator reads.
direct_damage_block="$(sed -n '/^bool PartyBotAI::StartDirectDamage(/,/^}/p' "$close_host_source")"
crowd_control_block="$(sed -n '/^bool PartyBotAI::CanCastCrowdControl(/,/^}/p' "$close_host_source")"
encounter_guard_blocks="$(printf '%s\n%s\n' "$direct_damage_block" "$crowd_control_block")"
for forbidden_encounter_read in 'm_partyCoordinator->HasActiveEncounter(' 'm_partyCoordinator->GetEncounterId(' 'm_partyCoordinator->GetEncounterGroupId(' 'm_partyCoordinator->GetEncounterMapId(' 'm_partyCoordinator->GetEncounterInstanceId(' 'm_partyCoordinator->GetEncounterElapsedMs('; do
    if grep -Fq "$forbidden_encounter_read" <<<"$encounter_guard_blocks"; then
        echo "::error::Direct-damage and crowd-control Host guards must not inspect Coordinator encounter state: $forbidden_encounter_read"
        exit 1
    fi
done
if [[ "$(grep -Fc 'GetPartyCoordinatorEncounterView(' <<<"$encounter_guard_blocks" || true)" != "2" ]] ||
   ! grep -Fq 'encounter.encounterId != identity.encounterId' <<<"$direct_damage_block" ||
   ! grep -Fq 'encounter.groupId != identity.encounterGroupId' <<<"$direct_damage_block" ||
   ! grep -Fq 'encounter.mapId != identity.encounterMapId' <<<"$direct_damage_block" ||
   ! grep -Fq 'encounter.instanceId != identity.encounterInstanceId' <<<"$direct_damage_block" ||
   ! grep -Fq 'encounter.groupId != identity.actor.groupId' <<<"$crowd_control_block" ||
   ! grep -Fq 'encounter.mapId != identity.actor.actor.mapId' <<<"$crowd_control_block" ||
   ! grep -Fq 'encounter.instanceId != identity.actor.actor.instanceId' <<<"$crowd_control_block"; then
    echo "::error::Direct-damage and crowd-control guards must compare detached Engine view identity exactly."
    exit 1
fi
echo "[CoreBoundary] PASS: direct-damage and crowd-control Host guards consume detached exact-shard encounter identity."

# Lifecycle/observer trace callbacks consume only detached Engine encounter views.
alive_state_block="$(sed -n '/^void PartyBotAI::OnAliveStateChanged(/,/^}/p' "$cast_view_host_source")"
damage_taken_block="$(sed -n '/^void PartyBotAI::OnDamageTaken(/,/^}/p' "$cast_view_host_source")"
attack_start_block="$(sed -n '/^bool PartyBotAI::AttackStart(/,/^}/p' "$cast_view_host_source")"
lifecycle_trace_blocks="$(printf '%s\n%s\n%s\n' "$alive_state_block" "$damage_taken_block" "$attack_start_block")"
for forbidden_lifecycle_read in 'm_partyCoordinator->HasActiveEncounter(' 'm_partyCoordinator->GetEncounterId(' 'm_partyCoordinator->GetEncounterGroupId(' 'm_partyCoordinator->GetEncounterMapId(' 'm_partyCoordinator->GetEncounterInstanceId(' 'm_partyCoordinator->GetEncounterElapsedMs('; do
    if grep -Fq "$forbidden_lifecycle_read" <<<"$lifecycle_trace_blocks"; then
        echo "::error::Encounter lifecycle trace callbacks must not inspect Coordinator state: $forbidden_lifecycle_read"
        exit 1
    fi
done
if [[ "$(grep -Fc 'PartyBotEngine::GetPartyCoordinatorEncounterView(' <<<"$alive_state_block" || true)" != "1" ]] ||
   [[ "$(grep -Fc 'PartyBotEngine::GetPartyCoordinatorEncounterView(' <<<"$damage_taken_block" || true)" != "1" ]] ||
   [[ "$(grep -Fc 'PartyBotEngine::GetPartyCoordinatorEncounterView(' <<<"$attack_start_block" || true)" != "1" ]] ||
   ! grep -Fq 'EncounterTraceEventClass::Important' <<<"$alive_state_block" ||
   ! grep -Fq 'EncounterTraceEventClass::Detail' <<<"$damage_taken_block" ||
   ! grep -Fq 'EncounterTraceEventClass::Detail' <<<"$attack_start_block" ||
   ! grep -Fq 'RecordEncounterAliveState(' <<<"$alive_state_block" ||
   ! grep -Fq 'RecordEncounterDamageTaken(' <<<"$damage_taken_block" ||
   ! grep -Fq 'RecordEncounterTargetChange(' <<<"$attack_start_block"; then
    echo "::error::Lifecycle trace callbacks must retain their event classes and records while using one detached encounter view each."
    exit 1
fi
echo "[CoreBoundary] PASS: alive/damage/legacy target-change traces use detached Engine encounter views with unchanged event classes."

# The large shadow observer captures one detached encounter view and reuses its identity
# for member-state, decision-summary, trigger and candidate trace rows.
shadow_trace_block="$(sed -n '/^void PartyBotAI::UpdatePartyBotEngineShadow(/,/^}/p' "$cast_view_host_source")"
for forbidden_shadow_read in 'm_partyCoordinator->HasActiveEncounter(' 'm_partyCoordinator->GetEncounterId(' 'm_partyCoordinator->GetEncounterGroupId(' 'm_partyCoordinator->GetEncounterMapId(' 'm_partyCoordinator->GetEncounterInstanceId(' 'm_partyCoordinator->GetEncounterElapsedMs('; do
    if grep -Fq "$forbidden_shadow_read" <<<"$shadow_trace_block"; then
        echo "::error::UpdatePartyBotEngineShadow must not inspect Coordinator encounter state directly: $forbidden_shadow_read"
        exit 1
    fi
done
if [[ "$(grep -Fc 'PartyBotEngine::GetPartyCoordinatorEncounterView(' <<<"$shadow_trace_block" || true)" != "1" ]] ||
   ! grep -Fq 'bool const hasActiveEncounterView' <<<"$shadow_trace_block" ||
   ! grep -Fq 'RecordEncounterPartyMemberState(' <<<"$shadow_trace_block" ||
   ! grep -Fq 'RecordEncounterDecisionSummary(' <<<"$shadow_trace_block" ||
   ! grep -Fq 'RecordEncounterTriggerSummary(' <<<"$shadow_trace_block" ||
   ! grep -Fq 'RecordEncounterTrigger(' <<<"$shadow_trace_block" ||
   ! grep -Fq 'RecordEncounterCandidate(' <<<"$shadow_trace_block" ||
   grep -Fq '*m_partyCoordinator, snapshot->groupId' <<<"$shadow_trace_block" ||
   ! grep -Fq 'uint32 const sequence = PartyBotEngine::NextPartyCoordinatorEncounterSequence(' <<<"$shadow_trace_block"; then
    echo "::error::Shadow trace rows must share one detached encounter view and Engine-routed admission/sequence ownership."
    exit 1
fi
echo "[CoreBoundary] PASS: shadow observer member-state/decision/trigger/candidate traces share one detached Engine encounter view."

# Spell/CC simulator Hosts use registered exact Group/Map/instance Coordinators.
f66j_fixture_block="$(sed -n '/std::unique_ptr<PartyBotAI> f66jAI;/,/F66j Engine-dispatched Smite lifecycle/p' "$core_combat_simulator_source")"
f66m_fixture_block="$(sed -n '/std::shared_ptr<PartyCoordinator> f66mCoordinator =/,/if (controlListener)/p' "$core_combat_simulator_source")"
if ! grep -Fq 'PartyCoordinatorRegistry::GetOrCreate(' <<<"$f66j_fixture_block" ||
   ! grep -Fq 'f66jGroup->GetId(), map.GetId(), map.GetInstanceId()' <<<"$f66j_fixture_block" ||
   ! grep -Fq 'f66jAI->m_partyCoordinatorGroupId = f66jGroup->GetId();' <<<"$f66j_fixture_block" ||
   ! grep -Fq 'f66jAI->m_partyCoordinatorIncarnationId =' <<<"$f66j_fixture_block" ||
   ! grep -Fq 'GetPartyCoordinatorIncarnationId(' <<<"$f66j_fixture_block" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(' <<<"$f66j_fixture_block" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetOrCreate(' <<<"$f66m_fixture_block" ||
   ! grep -Fq 'group->GetId(), map.GetId(), map.GetInstanceId()' <<<"$f66m_fixture_block" ||
   ! grep -Fq 'actionRuntime->m_partyCoordinatorGroupId = group->GetId();' <<<"$f66m_fixture_block" ||
   ! grep -Fq 'actionRuntime->m_partyCoordinatorIncarnationId =' <<<"$f66m_fixture_block" ||
   ! grep -Fq 'GetPartyCoordinatorIncarnationId(' <<<"$f66m_fixture_block" ||
   ! grep -Fq 'uint64 const previousCoordinatorIncarnationId =' "$core_combat_simulator_source" ||
   ! grep -Fq 'actionRuntime->m_partyCoordinatorIncarnationId =' "$core_combat_simulator_source" ||
   ! grep -Fq 'previousCoordinatorIncarnationId;' "$core_combat_simulator_source" ||
   ! grep -Fq 'uint32 const previousCoordinatorGroupId =' "$core_combat_simulator_source" ||
   ! grep -Fq 'actionRuntime->m_partyCoordinatorGroupId =' "$core_combat_simulator_source" ||
   ! grep -Fq 'previousCoordinatorGroupId;' "$core_combat_simulator_source" ||
   ! grep -Fq 'f66mCoordinator->ReleaseReservation(' "$core_combat_simulator_source" ||
   ! grep -Fq 'ReservationType::CrowdControl,' "$core_combat_simulator_source" ||
   ! grep -Fq 'engineCrowdControlTargetGuid,' "$core_combat_simulator_source" ||
   grep -Fq 'f66mCoordinator->ReleaseOwner(' "$core_combat_simulator_source"; then
    echo "::error::F66j/F66m simulator spell Hosts must use registered exact shards, preserve/restore Group identity, and clean only the fixture CC reservation."
    exit 1
fi
echo "[CoreBoundary] PASS: F66j DirectDamage and F66m CC simulator Hosts use registered exact Group/Map/instance Coordinator shards and restore isolated Host bindings."

# F66j must use a real timed Core Spell for the Interrupted terminal. The
# instant Smite profile remains appropriate for the successful impact and
# preflight-denial probes, but cannot establish an in-flight interruption.
f66j_interrupted_block="$(sed -n '/restore the original timed DBC profile/,/Keep the later CC\/budget denial probes/p' "$core_combat_simulator_source")"
if [[ -z "$f66j_interrupted_block" ]] ||
   ! grep -Fq 'f66jMutableSmite->CastingTimeIndex = f66jOriginalCastingTimeIndex;' <<<"$f66j_interrupted_block" ||
   ! grep -Fq 'f66jInterruptedCastTimeMs > 0u' <<<"$f66j_interrupted_block" ||
   ! grep -Fq 'f66jInterruptedActionSucceeded' <<<"$f66j_interrupted_block" ||
   ! grep -Fq 'f66jInterruptedSpellPrepared' <<<"$f66j_interrupted_block" ||
   ! grep -Fq 'f66jAI->m_pendingDirectDamageActionId == f66jInterruptedActionId' <<<"$f66j_interrupted_block" ||
   ! grep -Fq 'CoreSpellTerminalStatus::Interrupted' <<<"$f66j_interrupted_block"; then
    echo "::error::F66j interrupted terminal must originate from the exact in-flight timed Smite action and retain its reservation until Core reports Interrupted."
    exit 1
fi
echo "[CoreBoundary] PASS: F66j interruption fixture uses the original timed Smite profile and asserts exact pending-action Interrupted cleanup."



# Move-point Host preflight/binding/ownership consumes the detached Engine encounter view.
move_point_inspect_block="$(sed -n '/^PartyBotEngine::CoreCommandResult PartyBotAI::InspectMovePoint(/,/^}/p' "$close_host_source")"
move_point_bind_block="$(sed -n '/^bool PartyBotAI::BindPointMovementRequest(/,/^}/p' "$close_host_source")"
move_point_owns_block="$(sed -n '/^bool PartyBotAI::OwnsPointMovementRequest(/,/^}/p' "$close_host_source")"
move_point_guard_blocks="$(printf '%s\n%s\n%s\n' "$move_point_inspect_block" "$move_point_bind_block" "$move_point_owns_block")"
for forbidden_move_point_read in 'm_partyCoordinator->HasActiveEncounter(' 'm_partyCoordinator->GetEncounterId(' 'm_partyCoordinator->GetEncounterGroupId(' 'm_partyCoordinator->GetEncounterMapId(' 'm_partyCoordinator->GetEncounterInstanceId(' 'm_partyCoordinator->GetEncounterElapsedMs('; do
    if grep -Fq "$forbidden_move_point_read" <<<"$move_point_guard_blocks"; then
        echo "::error::Move-point Host guards must not inspect Coordinator encounter state: $forbidden_move_point_read"
        exit 1
    fi
done
if [[ "$(grep -Fc 'GetPartyCoordinatorEncounterView(' <<<"$move_point_guard_blocks" || true)" != "3" ]] ||
   [[ "$(grep -Fc 'encounter.groupId != m_partyCoordinatorGroupId' <<<"$move_point_guard_blocks" || true)" != "3" ]] ||
   [[ "$(grep -Fc 'encounter.encounterId != identity.encounterId' <<<"$move_point_guard_blocks" || true)" != "3" ]] ||
   [[ "$(grep -Fc 'encounter.mapId != identity.encounterMapId' <<<"$move_point_guard_blocks" || true)" != "3" ]] ||
   [[ "$(grep -Fc 'encounter.instanceId != identity.encounterInstanceId' <<<"$move_point_guard_blocks" || true)" != "3" ]]; then
    echo "::error::All three move-point Host guards must validate the detached exact-shard Group/Map/instance/encounter identity."
    exit 1
fi
echo "[CoreBoundary] PASS: move-point inspect/bind/ownership guards consume detached exact-shard encounter identity."

echo "[CoreBoundary] PASS: F15 simulator shutdown fixtures retain exact Group IDs across every Coordinator binding transition."

echo "[CoreBoundary] PASS: all five explicit Host encounter closes are Engine-owned, exact-shard fenced, and covered by detached-transition regressions."

# Production PartyBotAI asks Engine to acquire a shard; registry storage stays
# behind the Engine API. Simulator fixtures may still register isolated shards.
registry_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
registry_host_header="$ROOT/src/game/PlayerBots/PartyBotAI.h"
registry_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
registry_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
registry_test_source="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
registry_host_block="$(sed -n '/^void PartyBotAI::UpdatePartyBotEngineShadow(/,/^}/p' "$registry_host_source")"
registry_lease_engine_block="$(sed -n '/^PartyCoordinatorLease GetOrCreatePartyCoordinatorLease(/,/^}/p' "$registry_engine_source")"
registry_engine_block="$(sed -n '/^std::shared_ptr<PartyCoordinator> GetOrCreatePartyCoordinator(/,/^}/p' "$registry_engine_source")"
if grep -Fq 'PartyCoordinatorRegistry::' <<<"$registry_host_block" ||
   [[ "$(grep -Fc 'PartyBotEngine::GetOrCreatePartyCoordinatorLease(' <<<"$registry_host_block" || true)" != "1" ]] ||
   grep -Fq 'PartyBotEngine::GetOrCreatePartyCoordinator(' <<<"$registry_host_block" ||
   grep -Fq '#include "Engine/PartyCoordinator.h"' "$registry_host_header" ||
   grep -Fq '#include "Engine/PartyCoordinator.h"' "$registry_host_source" ||
   ! grep -Fq '#include "Engine/PartyCoordinatorTraceLimits.h"' "$registry_host_source" ||
   ! grep -Fq 'PartyCoordinatorLease GetOrCreatePartyCoordinatorLease(' "$registry_engine_header" ||
   ! grep -Fq 'return PartyCoordinatorLease(' <<<"$registry_lease_engine_block" ||
   ! grep -Fq 'GetOrCreatePartyCoordinator(groupId, mapId, instanceId)' <<<"$registry_lease_engine_block" ||
   ! grep -Fq 'std::shared_ptr<PartyCoordinator> GetOrCreatePartyCoordinator(' "$registry_engine_header" ||
   ! grep -Fq 'if (!groupId)' <<<"$registry_engine_block" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId)' <<<"$registry_engine_block" ||
   ! grep -Fq 'void TestGetOrCreatePartyCoordinatorUsesExactShard()' "$registry_test_source" ||
   ! grep -Fq 'TestGetOrCreatePartyCoordinatorUsesExactShard();' "$registry_test_source" ||
   ! grep -Fq 'exact == sameShard' "$registry_test_source" ||
   ! grep -Fq 'exact != otherGroup' "$registry_test_source" ||
   ! grep -Fq 'exact != otherMap' "$registry_test_source" ||
   ! grep -Fq 'exact != otherInstance' "$registry_test_source" ||
   ! grep -Fq 'GetOrCreatePartyCoordinator(0u, mapId, instanceId)' "$registry_test_source"; then
    echo "::error::Production Host must obtain Coordinator shards through the fail-closed Engine API; pure tests must pin exact-shard reuse/isolation and zero-Group rejection."
    exit 1
fi
echo "[CoreBoundary] PASS: production Host Coordinator shard acquisition is Engine-routed; exact-shard reuse/isolation and zero-Group rejection are covered."

# Snapshot cache ownership belongs to PartyBotEngine. The Host builder may
# inspect Core state and publish detached values, but cannot mutate Coordinator.
party_snapshot_builder_header="$ROOT/src/game/PlayerBots/PartySnapshotBuilder.h"
party_snapshot_builder_source="$ROOT/src/game/PlayerBots/PartySnapshotBuilder.cpp"
party_snapshot_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
party_snapshot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
party_snapshot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
party_snapshot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
party_snapshot_builder_block="$(sed -n '/^PartySnapshot const\* PartySnapshotBuilder::GetOrBuild(/,/^bool PartySnapshotBuilder::Build/p' "$party_snapshot_builder_source")"
snapshot_group_observation_header="$ROOT/src/game/PlayerBots/Engine/PartySnapshotGroupObservation.h"
if grep -Eq 'GroupRosterRegistry|GroupRaidObservationRegistry|CopyCurrentComplete|SameGroupRosterProjection' "$party_snapshot_builder_source" ||
   ! grep -Fq '#include "Engine/PartySnapshotGroupObservation.h"' "$party_snapshot_builder_source" ||
   ! grep -Fq 'PartyBotEngine::CapturePartySnapshotGroupObservation(' "$party_snapshot_builder_source" ||
   ! grep -Fq 'PartyBotEngine::MatchesPartySnapshotGroupObservation(' "$party_snapshot_builder_source" ||
   ! grep -Fq 'struct PartySnapshotGroupObservationView' "$snapshot_group_observation_header" ||
   ! grep -Fq 'GroupRaid::CopyCurrentCompleteGroupRoster(' "$party_snapshot_engine_source" ||
   ! grep -Fq 'GroupRaid::CopyCurrentGroupRaidObservation(' "$party_snapshot_engine_source" ||
   ! grep -Fq 'bool MatchesPartySnapshotGroupObservation(' "$party_snapshot_engine_source" ||
   ! grep -Fq 'void TestPartySnapshotGroupObservationViewIsEngineOwnedAndFailClosed()' "$party_snapshot_engine_tests" ||
   ! grep -Fq 'TestPartySnapshotGroupObservationViewIsEngineOwnedAndFailClosed();' "$party_snapshot_engine_tests"; then
    echo "::error::Current Group/Raid registry reads and cached snapshot projection comparison must be Engine-owned; the Host builder must only consume a detached view."
    exit 1
fi

if grep -Fq 'Engine/PartyCoordinator.h' "$party_snapshot_builder_header" ||
   ! grep -Fq 'PartyBotEngine::PartyCoordinator& coordinator' "$party_snapshot_builder_header" ||
   grep -Fq 'coordinator.' <<<"$party_snapshot_builder_block" ||
   ! grep -Fq 'PartyBotEngine::GetPartyCoordinatorSnapshotIfFresh(' <<<"$party_snapshot_builder_block" ||
   ! grep -Fq 'PartyBotEngine::ReconcilePartyCoordinatorHealReservationsForMembers(' <<<"$party_snapshot_builder_block" ||
   ! grep -Fq 'PartyBotEngine::InvalidatePartyCoordinatorSnapshot(' <<<"$party_snapshot_builder_block" ||
   ! grep -Fq 'PartyBotEngine::NextPartyCoordinatorSnapshotEpoch(' <<<"$party_snapshot_builder_block" ||
   ! grep -Fq 'PartyBotEngine::PublishPartyCoordinatorSnapshot(' <<<"$party_snapshot_builder_block" ||
   ! grep -Fq 'std::uint64_t coordinatorIncarnationId' "$party_snapshot_builder_header" ||
   ! grep -Fq 'me, m_partyCoordinatorIncarnationId, m_partyCoordinatorGroupId,' "$party_snapshot_host_source" ||
   grep -Fq 'me, *m_partyCoordinator, m_partyCoordinatorGroupId,' "$party_snapshot_host_source" ||
   ! grep -Fq 'return GetOrBuild(bot, coordinator, group->GetId(), map->GetId(),' "$party_snapshot_builder_source" ||
   ! grep -Fq 'PartySnapshot const* GetPartyCoordinatorSnapshotIfFresh(' "$party_snapshot_engine_header" ||
   ! grep -Fq 'bool PublishPartyCoordinatorSnapshot(' "$party_snapshot_engine_header" ||
   ! grep -Fq 'ResolvePartyCoordinatorForIncarnation(' "$party_snapshot_engine_source" ||
   ! grep -Fq 'PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId)' "$party_snapshot_engine_source" ||
   ! grep -Fq 'coordinator->GetIncarnationId() != expectedIncarnationId' "$party_snapshot_engine_source" ||
   ! grep -Fq 'coordinator.ReconcileHealReservationsForMembers(memberGuids);' "$party_snapshot_engine_source" ||
   ! grep -Fq 'coordinator.ReconcileHostileAssignments(snapshot, nowMs);' "$party_snapshot_engine_source" ||
   ! grep -Fq 'coordinator.ReconcileFormationAssignments(snapshot);' "$party_snapshot_engine_source" ||
   ! grep -Fq 'void TestPartyCoordinatorSnapshotStateIsEngineOwnedAndExactShard()' "$party_snapshot_engine_tests" ||
   ! grep -Fq 'TestPartyCoordinatorSnapshotStateIsEngineOwnedAndExactShard();' "$party_snapshot_engine_tests" ||
   ! grep -Fq 'void TestPartyCoordinatorSnapshotStateRoutesByIncarnation()' "$party_snapshot_engine_tests" ||
   ! grep -Fq 'TestPartyCoordinatorSnapshotStateRoutesByIncarnation();' "$party_snapshot_engine_tests"; then
    echo "::error::PartySnapshotBuilder must remain a Core-reading Host while Engine owns exact-shard snapshot cache, epoch, reservation reconciliation and publication."
    exit 1
fi

# Production Core Spell terminal listeners route by exact shard values. The
# legacy weak Coordinator overload is kept only for standalone simulator fixtures.
partybot_terminal_listener_block="$(sed -n '/Production terminal listeners retain only the exact shard key/,/PartyBotEngine::ConfigureAndPrunePartyCoordinator/p' "$party_snapshot_host_source")"
if grep -Fq 'm_partyCoordinator)' <<<"$partybot_terminal_listener_block" ||
   grep -Fq 'SetCoordinator(m_partyCoordinator)' <<<"$partybot_terminal_listener_block" ||
   ! grep -Fq 'm_threatReservationTerminalListener->SetShard(' <<<"$partybot_terminal_listener_block" ||
   ! grep -Fq 'm_healReservationTerminalListener->SetShard(' <<<"$partybot_terminal_listener_block" ||
   ! grep -Fq 'm_controlReservationTerminalListener->SetShard(' <<<"$partybot_terminal_listener_block" ||
   ! grep -Fq 'void ReleasePartyCoordinatorThreatActionOnTerminal(' "$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorTerminalDispatch.h" ||
   ! grep -Fq 'void ReleasePartyCoordinatorHealReservationOnTerminal(' "$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorTerminalDispatch.h" ||
   ! grep -Fq 'void ReleasePartyCoordinatorControlReservationsOnTerminal(' "$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorTerminalDispatch.h" ||
   ! grep -Fq 'ReleasePartyCoordinatorThreatActionOnTerminal(' "$party_snapshot_engine_source" ||
   ! grep -Fq 'ReleasePartyCoordinatorHealReservationOnTerminal(' "$party_snapshot_engine_source" ||
   ! grep -Fq 'ReleasePartyCoordinatorControlReservationsOnTerminal(' "$party_snapshot_engine_source" ||
   ! grep -Fq 'TestPartyCoordinatorTerminalListenersResolveExactShardKeys();' "$party_snapshot_engine_tests"; then
    echo "::error::Production Core Spell terminal listeners must route by exact Group/Map/instance values through Engine."
    exit 1
fi


# Coordinator incarnation identity replaces Host-held shared-pointer identity fences.
partybot_coordinator_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinator.h"
partybot_coordinator_source="$ROOT/src/game/PlayerBots/Engine/PartyCoordinator.cpp"
partybot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_host_header="$ROOT/src/game/PlayerBots/PartyBotAI.h"
partybot_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
pending_cast_trace_correlation_block="$(sed -n '/struct PendingCastTraceCorrelation/,/^    };/p' "$partybot_host_header")"
partybot_encounter_view_calls="$(grep -A2 'GetPartyCoordinatorEncounterView(' "$partybot_host_source")"
if ! grep -Fq 'PartyCoordinator();' "$partybot_coordinator_header" ||
   ! grep -Fq 'std::uint64_t GetIncarnationId() const' "$partybot_coordinator_header" ||
   ! grep -Fq 'std::uint64_t m_incarnationId = 0;' "$partybot_coordinator_header" ||
   ! grep -Fq 'AllocateCoordinatorIncarnationId()' "$partybot_coordinator_source" ||
   ! grep -Fq 'GetPartyCoordinatorIncarnationId(' "$partybot_engine_header" ||
   ! grep -Fq 'GetPartyCoordinatorIncarnationId(' "$partybot_engine_source" ||
   ! grep -Fq 'coordinator->GetIncarnationId() != expectedIncarnationId' "$partybot_engine_source" ||
   grep -Fq 'std::shared_ptr<PartyBotEngine::PartyCoordinator> coordinator;' <<<"$pending_cast_trace_correlation_block" ||
   ! grep -Fq 'uint64 coordinatorIncarnationId = 0;' <<<"$pending_cast_trace_correlation_block" ||
   ! grep -Fq 'correlation.coordinatorIncarnationId = m_partyCoordinatorIncarnationId;' "$partybot_host_source" ||
   ! grep -Fq 'traceCoordinatorIncarnationId' "$partybot_host_source" ||
   ! grep -Fq 'GetPartyCoordinatorIncarnationId(' "$partybot_host_source" ||
   [[ "$(grep -Fc 'm_partyCoordinatorIncarnationId,' <<<"$partybot_encounter_view_calls" || true)" != "13" ]] ||
   grep -Fq 'm_partyCoordinator, m_partyCoordinatorGroupId' <<<"$partybot_encounter_view_calls" ||
   ! grep -Fq 'void TestPartyCoordinatorIncarnationChangesAfterShardRecreation()' "$partybot_engine_tests" ||
   ! grep -Fq 'TestPartyCoordinatorIncarnationChangesAfterShardRecreation();' "$partybot_engine_tests"; then
    echo "::error::Encounter views and pending cast trace correlations must use immutable Coordinator incarnation IDs, not retained Host Coordinator pointers."
    exit 1
fi
echo "[CoreBoundary] PASS: Coordinator incarnation ID protects exact-shard encounter views and delayed cast terminals without Host pointer retention."

echo "[CoreBoundary] PASS: PartySnapshotBuilder only captures Core values; Engine owns exact-shard snapshot cache, epoch, Heal reconciliation and publication."

 
# Action and movement Host validation is authorized by the immutable Coordinator
# incarnation and exact Group/Map/instance shard lookup. A retained shared_ptr is
# still owned for DecisionContext/lifecycle, but its presence is not a second
# authorization predicate in these five production entry points.
token_direct_damage_block="$(sed -n '/^bool PartyBotAI::StartDirectDamage(/,/^}/p' "$partybot_host_source")"
token_crowd_control_block="$(sed -n '/^bool PartyBotAI::CanCastCrowdControl(/,/^}/p' "$partybot_host_source")"
token_move_point_inspect_block="$(sed -n '/^PartyBotEngine::CoreCommandResult PartyBotAI::InspectMovePoint(/,/^}/p' "$partybot_host_source")"
token_move_point_bind_block="$(sed -n '/^bool PartyBotAI::BindPointMovementRequest(/,/^}/p' "$partybot_host_source")"
token_move_point_owns_block="$(sed -n '/^bool PartyBotAI::OwnsPointMovementRequest(/,/^}/p' "$partybot_host_source")"
for token_host_block in \
    "$token_direct_damage_block" \
    "$token_crowd_control_block" \
    "$token_move_point_inspect_block" \
    "$token_move_point_bind_block" \
    "$token_move_point_owns_block"; do
    if grep -Fq '!m_partyCoordinator' <<<"$token_host_block" ||
       [[ "$(grep -Fc 'GetPartyCoordinatorEncounterView(' <<<"$token_host_block" || true)" != "1" ]] ||
       [[ "$(grep -Fc 'm_partyCoordinatorIncarnationId' <<<"$token_host_block" || true)" != "1" ]]; then
        echo "::error::These five Host validation paths must use exactly one incarnation-routed encounter view and may not gate on retained Coordinator pointer presence."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: Direct Damage, Crowd Control and all Move-point Host validation paths use exact-shard incarnation identity without a redundant Coordinator pointer gate."


# DecisionContext keeps only the mutable Coordinator command surface by
# reference. Encounter identity/lifecycle is captured once as a detached value;
# Engine policy and action continuation scoping must consume that value.
decision_context_header="$ROOT/src/game/PlayerBots/Engine/DecisionContext.h"
decision_context_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
decision_context_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
decision_context_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
decision_context_block="$(sed -n '/^struct DecisionContext {/,/^};/p' "$decision_context_header")"
if ! grep -Fq '#include "PartyCoordinatorEncounterView.h"' "$decision_context_header" ||
   grep -Fq '#include "PartyCoordinatorEncounterView.h"' "$decision_context_engine_header" ||
   ! grep -Fq 'struct PartyCoordinatorEncounterView;' "$decision_context_engine_header" ||
   ! grep -Fq 'struct PartyCoordinatorEncounterView' "$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorEncounterView.h" ||
   ! grep -Fq 'bool active = false;' "$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorEncounterView.h" ||
   ! grep -Fq 'PartyCoordinatorEncounterView encounter;' <<<"$decision_context_block" ||
   ! grep -Fq 'encounter(CaptureDecisionContextEncounterView(partyCoordinator, timeMs))' <<<"$decision_context_block" ||
   ! grep -Fq 'PartyCoordinatorCommandAccess coordinator;' <<<"$decision_context_block" ||
   grep -Eq 'coordinator\.(GetEncounter|HasActiveEncounter)' <<<"$decision_context_block" ||
   grep -Eq '(context|executionContext|evaluationContext)\.coordinator\.(GetEncounter|HasActiveEncounter)' "$decision_context_engine_source" ||
   ! grep -Fq 'context.encounter.active' "$decision_context_engine_source" ||
   ! grep -Fq 'executionContext.encounter.encounterId' "$decision_context_engine_source" ||
   ! grep -Fq 'void TestDecisionContextCapturesDetachedEncounterView()' "$decision_context_tests" ||
   ! grep -Fq 'TestDecisionContextCapturesDetachedEncounterView();' "$decision_context_tests"; then
    echo "::error::DecisionContext must capture detached encounter identity once; Engine policy must read the value and reserve Coordinator reference use for mutable operations."
    exit 1
fi
echo "[CoreBoundary] PASS: DecisionContext encounter reads are detached values; Coordinator reference remains only for the mutable Engine command surface."


# Production DecisionContext mutation access is an Engine-owned exact-shard
# facade. Only pure/simulator fixtures may construct the legacy raw-pointer path.
command_access_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorCommandAccess.h"
command_access_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
command_access_context_header="$ROOT/src/game/PlayerBots/Engine/DecisionContext.h"
command_access_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
command_access_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
command_access_context_block="$(sed -n '/^struct DecisionContext {/,/^};/p' "$command_access_context_header")"
command_access_host_block="$(sed -n '/^void PartyBotAI::UpdatePartyBotEngineShadow(/,/^}/p' "$command_access_host_source")"
if ! grep -Fq 'struct PartyCoordinatorShardIdentity' "$command_access_header" ||
   ! grep -Fq 'class PartyCoordinatorCommandAccess' "$command_access_header" ||
   ! grep -Fq 'PartyCoordinator* m_legacyFixtureCoordinator' "$command_access_header" ||
   ! grep -Fq 'ResolvePartyCoordinatorForIncarnation(' "$command_access_engine_source" ||
   ! grep -Fq 'PartyCoordinatorCommandAccess::Resolve(' "$command_access_engine_source" ||
   ! grep -Fq 'bool PartyCoordinatorCommandAccess::TryAssignHostile(' "$command_access_engine_source" ||
   ! grep -Fq 'bool PartyCoordinatorCommandAccess::GetHostileAssignment(' "$command_access_engine_source" ||
   ! grep -Fq 'ActionId PartyCoordinatorCommandAccess::NextActionId()' "$command_access_engine_source" ||
   ! grep -Fq 'bool PartyCoordinatorCommandAccess::TryReserveThreatImpact(' "$command_access_engine_source" ||
   ! grep -Fq 'void PartyCoordinatorCommandAccess::ReleaseThreatAction(' "$command_access_engine_source" ||
   ! grep -Fq 'PartyCoordinatorCommandAccess coordinator;' <<<"$command_access_context_block" ||
   grep -Fq 'PartyCoordinator& coordinator;' <<<"$command_access_context_block" ||
   ! grep -Fq 'PartyCoordinatorShardIdentity const& shardIdentity' <<<"$command_access_context_block" ||
   ! grep -Fq 'PartyCoordinatorShardIdentity const coordinatorShard' <<<"$command_access_host_block" ||
   ! grep -Fq 'coordinatorShard, encounterView' <<<"$command_access_host_block" ||
   grep -Fq '*m_partyCoordinator,' <<<"$command_access_host_block" ||
   ! grep -Fq 'void TestPartyCoordinatorCommandAccessUsesExactShard()' "$command_access_tests" ||
   ! grep -Fq 'TestPartyCoordinatorCommandAccessUsesExactShard();' "$command_access_tests"; then
    echo "::error::Production DecisionContext must use incarnation-routed PartyCoordinatorCommandAccess; raw Coordinator access is compatibility-only for unregistered fixtures."
    exit 1
fi
for command_access_call in \
    'evaluationContext.coordinator.TryAssignHostile(' \
    'evaluationContext.coordinator.GetHostileAssignment(' \
    'executionContext.coordinator.NextActionId()' \
    'executionContext.coordinator.TryReserveThreatImpact(' \
    'executionContext.coordinator.ReleaseThreatAction('; do
    if ! grep -Fq "$command_access_call" "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"; then
        echo "::error::Engine mutable operation must remain behind the DecisionContext command-access façade: $command_access_call"
        exit 1
    fi
done
derived_context_binding_count="$(grep -F 'context.coordinator, context.encounter, context.nowMs,' "$command_access_engine_source" | wc -l | tr -d ' ')"
if [[ "$derived_context_binding_count" -ne 4 ]] ||
   grep -Fq 'context.coordinator, context.nowMs,' "$command_access_engine_source"; then
    echo "::error::All four derived Engine DecisionContexts must forward the captured encounter view; do not reconstruct them from a Coordinator and timestamp."
    exit 1
fi
trace_source="$ROOT/src/game/PlayerBots/Engine/DecisionTrace.cpp"
if ! grep -Fq 'EncounterTraceAdmission PartyCoordinatorCommandAccess::TryAdmitEncounterTraceEvent(' "$command_access_engine_source" ||
   ! grep -Fq 'std::uint32_t PartyCoordinatorCommandAccess::NextEncounterSequence()' "$command_access_engine_source" ||
   ! grep -Fq 'context.encounter.elapsedMs' "$trace_source" ||
   ! grep -Fq 'context.coordinator.TryAdmitEncounterTraceEvent(' "$trace_source" ||
   ! grep -Fq 'context.coordinator.NextEncounterSequence()' "$trace_source" ||
   grep -Eq 'context\.coordinator\.(HasActiveEncounter|GetEncounterId|GetEncounterElapsedMs)' "$trace_source"; then
    echo "::error::DecisionTrace must consume detached encounter metadata and route trace admission/sequence commands through the exact-shard façade."
    exit 1
fi
echo "[CoreBoundary] PASS: DecisionContext mutation access is exact-incarnation routed and all derived contexts preserve the captured encounter value."
echo "[CoreBoundary] PASS: DecisionTrace consumes detached encounter metadata and exact-shard trace commands."
simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if grep -Eq 'context\.coordinator\.' "$simulator_source"; then
    echo "::error::CoreCombatSimulator must consume detached DecisionContext values, not Coordinator operations."
    exit 1
fi
if grep -Eq 'm_partyCoordinator[[:space:]]*->[[:space:]]*|\*[[:space:]]*[[:alnum:]_]+(->|\.)m_partyCoordinator\b|shared_ptr<PartyCoordinator>[^;]*=[[:space:]]*[[:alnum:]_]+(->|\.)m_partyCoordinator\b' "$simulator_source"; then
    echo "::error::CoreCombatSimulator must unwrap the opaque Host lease only through PartyCoordinatorLeaseSimulatorAccess."
    exit 1
fi
echo "[CoreBoundary] PASS: CoreCombatSimulator consumes detached DecisionContext values without Coordinator reads; lease unwrapping is explicit."
host_ai_header="$ROOT/src/game/PlayerBots/PartyBotAI.h"
host_ai_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
engine_public_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
lease_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorLease.h"
simulator_lease_access="$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorLeaseSimulatorAccess.h"
if ! grep -Fq 'class PartyCoordinatorLease' "$lease_header" ||
   ! grep -Fq 'PartyCoordinatorLease GetOrCreatePartyCoordinatorLease(' "$engine_public_header" ||
   ! grep -Fq 'PartyCoordinatorLease m_partyCoordinator;' "$host_ai_header" ||
   grep -Fq 'shared_ptr<PartyBotEngine::PartyCoordinator> m_partyCoordinator' "$host_ai_header" ||
   ! grep -Fq 'GetOrCreatePartyCoordinatorLease(' "$host_ai_source" ||
   grep -Fq 'GetOrCreatePartyCoordinator(' "$host_ai_source" ||
   ! grep -Fq 'class PartyCoordinatorLeaseSimulatorAccess' "$simulator_lease_access" ||
   ! grep -Fq 'PartyCoordinatorLeaseSimulatorAccess.h' "$simulator_source" ||
   grep -Fq 'PartyCoordinatorLeaseSimulatorAccess' "$host_ai_header" ||
   grep -Fq 'PartyCoordinatorLeaseSimulatorAccess' "$host_ai_source"; then
    echo "::error::Production PartyBotAI must retain only an opaque Coordinator lifetime lease; raw Coordinator access is simulator-only."
    exit 1
fi
if grep -Eq 'm_partyCoordinator->|\*m_partyCoordinator|m_partyCoordinator\.get\(' "$host_ai_source"; then
    echo "::error::Production PartyBotAI may not dereference or extract its Coordinator lifetime lease."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBotAI retains an opaque Coordinator lease; concrete shard access is simulator-only."
trace_limits_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorTraceLimits.h"
if grep -Fq '#include "Engine/PartyCoordinator.h"' "$host_ai_source" ||
   grep -Fq 'PartyCoordinator::' "$host_ai_source" ||
   ! grep -Fq '#include "Engine/PartyCoordinatorTraceLimits.h"' "$host_ai_source" ||
   ! grep -Fq 'kPartyCoordinatorHardMaxDetailTraceEvents' "$host_ai_source" ||
   ! grep -Fq 'kPartyCoordinatorHardMaxImportantTraceEvents' "$host_ai_source" ||
   ! grep -Fq 'HardMaxDetailTraceEvents = kPartyCoordinatorHardMaxDetailTraceEvents' "$ROOT/src/game/PlayerBots/Engine/PartyCoordinator.h" ||
   ! grep -Fq 'HardMaxImportantTraceEvents = kPartyCoordinatorHardMaxImportantTraceEvents' "$ROOT/src/game/PlayerBots/Engine/PartyCoordinator.h" ||
   ! grep -Fq 'constexpr std::uint32_t kPartyCoordinatorHardMaxDetailTraceEvents = 4096u;' "$trace_limits_header" ||
   ! grep -Fq 'constexpr std::uint32_t kPartyCoordinatorHardMaxImportantTraceEvents = 1024u;' "$trace_limits_header"; then
    echo "::error::Production PartyBotAI must depend only on shared trace-limit values, not the concrete PartyCoordinator definition."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBotAI no longer includes or names the concrete PartyCoordinator type; trace caps are shared value constants."


# Owner-receipt registry reads are compiled behind the Engine translation unit.
# The Host sees copied values and a narrow call contract, not registry headers.
owner_receipt_api_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidOwnerReceiptEngine.h"
owner_receipt_api_source="$ROOT/src/game/PlayerBots/Engine/GroupRaidOwnerReceiptEngine.cpp"
owner_receipt_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
owner_receipt_test_source="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
owner_receipt_registry_test="$(sed -n '/^void TestEngineOwnsGroupRaidOwnerAssignmentEventMutation()/,/^}/p' "$owner_receipt_test_source")"
if grep -Fq '#include "GroupRaidObservationRegistry.h"' "$owner_receipt_api_header" ||
   grep -Fq '#include "GroupRosterRegistry.h"' "$owner_receipt_api_header" ||
   grep -Eq 'inline bool Copy(CurrentGroupRaidOwnerReceiptObservations|PendingGroupRaidAssignmentsForOwner|InFlightGroupRaidAssignmentsForOwner)\(' "$owner_receipt_api_header" ||
   ! grep -Fq 'bool CopyCurrentGroupRaidOwnerReceiptObservations(' "$owner_receipt_api_header" ||
   ! grep -Fq 'bool CopyPendingGroupRaidAssignmentsForOwner(' "$owner_receipt_api_header" ||
   ! grep -Fq 'bool CopyInFlightGroupRaidAssignmentsForOwner(' "$owner_receipt_api_header" ||
   ! grep -Fq '#include "GroupRaidObservationStore.h"' "$owner_receipt_api_source" ||
   ! grep -Fq 'bool CopyCurrentGroupRaidOwnerReceiptObservations(' "$owner_receipt_api_source" ||
   ! grep -Fq 'bool CopyPendingGroupRaidAssignmentsForOwner(' "$owner_receipt_api_source" ||
   ! grep -Fq 'bool CopyInFlightGroupRaidAssignmentsForOwner(' "$owner_receipt_api_source" ||
   grep -Eq 'GroupRosterRegistry::|GroupRaidObservationRegistry::|GroupRaidAssignmentAuthorityRegistry::' "$owner_receipt_host_source" ||
   ! grep -Fq 'assert(failureStage == 4u);' <<<"$owner_receipt_registry_test" ||
   ! grep -Fq 'assert(failureStage == 5u);' <<<"$owner_receipt_registry_test"; then
    echo "::error::Owner-receipt registry lookups must be out-of-line Engine operations; Host headers and source must not expose or query registries, and stale Group/epoch paths must be tested."
    exit 1
fi
echo "[CoreBoundary] PASS: owner-receipt registry reads are compiled behind Engine APIs; Host receives detached values and stale Group/epoch queries fail closed."


# Shared owner-assignment value contracts are independent of the authority implementation.
# The receipt helper consumes only types; the mutex/registry authority stays behind its own header.
assignment_types_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidAssignmentTypes.h"
assignment_authority_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidAssignmentAuthority.h"
owner_receipt_helper_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidOwnerReceiptEngine.h"
if ! grep -Fq '#include "GroupRaidAssignmentContract.h"' "$assignment_types_header" ||
   ! grep -Fq 'struct AssignmentSlot' "$assignment_types_header" ||
   ! grep -Fq 'struct AssignmentCandidate' "$assignment_types_header" ||
   ! grep -Fq 'struct AuthorizedAssignment' "$assignment_types_header" ||
   ! grep -Fq 'enum class AuthorityResult' "$assignment_types_header" ||
   grep -Fq 'class GroupRaidAssignmentAuthority' "$assignment_types_header" ||
   grep -Fq 'class GroupRaidAssignmentAuthorityRegistry' "$assignment_types_header" ||
   ! grep -Fq '#include "GroupRaidAssignmentTypes.h"' "$assignment_authority_header" ||
   ! grep -Fq 'class GroupRaidAssignmentAuthority' "$assignment_authority_header" ||
   ! grep -Fq 'class GroupRaidAssignmentAuthorityRegistry' "$assignment_authority_header" ||
   ! grep -Fq '#include "GroupRaidAssignmentTypes.h"' "$owner_receipt_helper_header" ||
   grep -Fq '#include "GroupRaidAssignmentAuthority.h"' "$owner_receipt_helper_header" ||
   ! grep -Fq '#include "GroupRaidAssignmentTypes.h"' "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"; then
    echo "::error::Owner-receipt value contracts must compile independently from the assignment authority class/registry implementation."
    exit 1
fi
echo "[CoreBoundary] PASS: owner-receipt helper includes only shared assignment value types; authority class and registry remain in the implementation header."


# Owner-receipt value predicates and evidence projection are compiled Engine operations.
# Host translation units consume detached value APIs, not inline policy implementations.
owner_receipt_helper_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidOwnerReceiptEngine.h"
owner_receipt_engine_source="$ROOT/src/game/PlayerBots/Engine/GroupRaidOwnerReceiptEngine.cpp"
owner_receipt_host_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
owner_receipt_test_source="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
if grep -Eq 'inline (bool|GroupRaidOwnerReceiptSnapshotIdentityEvidence|OwnerHealReceiptSnapshotEvidence|OwnerAddOwnershipSnapshotEvidence)[[:space:]]+(IsCurrentOwnerAssignmentReceipt|HasCompleteGroupRaidOwnerReceiptSnapshot|BuildGroupRaidOwnerReceiptSnapshotIdentityEvidence|CopyUniqueGroupRaidObservationMember|BuildOwnerHealReceiptSnapshotEvidence|BuildOwnerAddOwnershipSnapshotEvidence|CopyCurrentGroupRaidOwnerObservation)' "$owner_receipt_helper_header" ||
   grep -Eq '^[[:space:]]*inline[[:space:]]' "$owner_receipt_helper_header" ||
   ! grep -Fq 'bool IsCurrentOwnerAssignmentReceipt(' "$owner_receipt_helper_header" ||
   ! grep -Fq 'bool HasCompleteGroupRaidOwnerReceiptSnapshot(' "$owner_receipt_helper_header" ||
   ! grep -Fq 'GroupRaidOwnerReceiptSnapshotIdentityEvidence' "$owner_receipt_helper_header" ||
   ! grep -Fq 'BuildGroupRaidOwnerReceiptSnapshotIdentityEvidence(' "$owner_receipt_helper_header" ||
   ! grep -Fq 'bool CopyUniqueGroupRaidObservationMember(' "$owner_receipt_helper_header" ||
   ! grep -Fq 'OwnerHealReceiptSnapshotEvidence BuildOwnerHealReceiptSnapshotEvidence(' "$owner_receipt_helper_header" ||
   ! grep -Fq 'OwnerAddOwnershipSnapshotEvidence BuildOwnerAddOwnershipSnapshotEvidence(' "$owner_receipt_helper_header" ||
   ! grep -Fq 'bool CopyCurrentGroupRaidOwnerObservation(' "$owner_receipt_helper_header" ||
   ! grep -Fq 'bool IsCurrentOwnerAssignmentReceipt(' "$owner_receipt_engine_source" ||
   ! grep -Fq 'bool HasCompleteGroupRaidOwnerReceiptSnapshot(' "$owner_receipt_engine_source" ||
   ! grep -Fq 'BuildGroupRaidOwnerReceiptSnapshotIdentityEvidence(' "$owner_receipt_engine_source" ||
   ! grep -Fq 'bool CopyUniqueGroupRaidObservationMember(' "$owner_receipt_engine_source" ||
   ! grep -Fq 'BuildOwnerHealReceiptSnapshotEvidence(' "$owner_receipt_engine_source" ||
   ! grep -Fq 'BuildOwnerAddOwnershipSnapshotEvidence(' "$owner_receipt_engine_source" ||
   ! grep -Fq 'bool CopyCurrentGroupRaidOwnerObservation(' "$owner_receipt_engine_source" ||
   ! grep -Fq 'TestOwnerAssignmentReceiptIdentityFenceIsExactAndFailClosed();' "$owner_receipt_test_source" ||
   ! grep -Fq 'TestGroupRaidOwnerReceiptSnapshotIdentityEvidenceIsEngineOwnedAndFailClosed();' "$owner_receipt_test_source" ||
   ! grep -Fq 'TestCopyUniqueGroupRaidObservationMemberIsExactAndFailClosed();' "$owner_receipt_test_source" ||
   ! grep -Fq 'TestOwnerHealReceiptSnapshotEvidenceIsEngineOwnedAndFailClosed();' "$owner_receipt_test_source" ||
   ! grep -Fq 'TestOwnerAddOwnershipSnapshotEvidenceIsEngineOwnedAndFailClosed();' "$owner_receipt_test_source" ||
   ! grep -Fq 'TestCopyCurrentGroupRaidOwnerObservationIsExactAndFailClosed();' "$owner_receipt_test_source"; then
    echo "::error::Owner-receipt identity/completeness/evidence helpers must be compiled in PartyBotEngine.cpp, with pure exact/fail-closed tests retained."
    exit 1
fi
echo "[CoreBoundary] PASS: owner-receipt value predicates and snapshot evidence projections are compiled Engine functions, not inline Host-visible implementations."


# Owner Receipt is a dedicated compiled Engine module, not part of the generic
# PartyBotEngine translation unit. Both production and pure-test builds must
# compile the module so declarations cannot silently become link-only dead code.
owner_receipt_module_source="$ROOT/src/game/PlayerBots/Engine/GroupRaidOwnerReceiptEngine.cpp"
generic_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
game_source_list="$ROOT/src/game/CMakeLists.txt"
pure_engine_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
if ! grep -Fq 'PlayerBots/Engine/GroupRaidOwnerReceiptEngine.cpp' "$game_source_list" ||
   ! grep -Fq 'Engine/GroupRaidOwnerReceiptEngine.cpp' "$pure_engine_runner" ||
   ! grep -Fq 'bool CopyCurrentGroupRaidOwnerReceiptObservations(' "$owner_receipt_module_source" ||
   ! grep -Fq 'bool CopyPendingGroupRaidAssignmentsForOwner(' "$owner_receipt_module_source" ||
   ! grep -Fq 'bool CopyInFlightGroupRaidAssignmentsForOwner(' "$owner_receipt_module_source" ||
   ! grep -Fq 'BuildOwnerHealReceiptSnapshotEvidence(' "$owner_receipt_module_source" ||
   ! grep -Fq 'BuildOwnerAddOwnershipSnapshotEvidence(' "$owner_receipt_module_source" ||
   grep -Eq '^(bool|GroupRaidOwnerReceiptSnapshotIdentityEvidence|OwnerHealReceiptSnapshotEvidence|OwnerAddOwnershipSnapshotEvidence)[[:space:]]+(IsCurrentOwnerAssignmentReceipt|HasCompleteGroupRaidOwnerReceiptSnapshot|BuildGroupRaidOwnerReceiptSnapshotIdentityEvidence|CopyUniqueGroupRaidObservationMember|BuildOwnerHealReceiptSnapshotEvidence|BuildOwnerAddOwnershipSnapshotEvidence|CopyCurrentGroupRaidOwnerObservation|CopyCurrentGroupRaidOwnerReceiptObservations|CopyPendingGroupRaidAssignmentsForOwner|CopyInFlightGroupRaidAssignmentsForOwner)\(' "$generic_engine_source"; then
    echo "::error::Owner Receipt must be compiled as its own Engine module and included by production and pure-test builds."
    exit 1
fi
echo "[CoreBoundary] PASS: Owner Receipt implementation is isolated in its dedicated Engine translation unit and compiled by both build paths."

# Map-local live Core capture stays in the Host, but all GroupRoster and
# MapMemberPartition registry operations must cross one compiled Engine facade.
if grep -Eq 'GroupRosterRegistry|MapMemberPartitionRegistry|::Instance\\(\\)\\.(PublishFrame|CopyCurrentComplete|ExpireStalePartitions|InvalidateMember|RetirePartition)' "$partybot_map_observer_source" ||
   grep -Fq '#include "Engine/GroupRosterRegistry.h"' "$partybot_map_observer_source" ||
   grep -Fq '#include "Engine/MapMemberPartitionRegistry.h"' "$partybot_map_observer_source" ||
   ! grep -Fq '#include "Engine/GroupRaidObservationStore.h"' "$partybot_map_observer_source" ||
   ! grep -Fq 'PublishGroupRosterObservationFrame(frame)' "$ROOT/src/game/PlayerBots/PartyBotWorldLifecycle.cpp" ||
   ! grep -Fq '#include "PartyBotMapObservationCapture.h"' "$ROOT/src/game/PlayerBots/PartyBotMapSnapshotObserver.cpp" ||
   ! grep -Fq 'CapturePartyBotMapMemberPartitionFrame(observation)' "$ROOT/src/game/PlayerBots/PartyBotMapSnapshotObserver.cpp" ||
   grep -Fq 'OnMapUpdateFinished(Map&)' "$map_runtime_observer_header" ||
   grep -Fq 'o.OnMapUpdateFinished(map)' "$map_runtime_observer_source" ||
   ! grep -Fq 'OnMapUpdateFinished(MapUpdateFinishedObservation const& observation)' "$map_runtime_observer_header" ||
   ! grep -Fq 'bool HasMapRuntimeObservers()' "$map_runtime_observer_source" ||
   ! grep -Fq 'return HasObservers();' "$map_runtime_observer_source" ||
   ! grep -Fq 'if (HasMapRuntimeObservers())' "$map_source" ||
   ! grep -Fq 'observation.playerGuids.push_back(' "$map_source" ||
   ! grep -Fq 'MapUpdateFinishedObservation observation;' "$map_source" ||
   ! grep -Fq 'o.OnMapUpdateFinished(observation)' "$map_runtime_observer_source" ||
   ! grep -Fq 'ObjectGuid(playerGuid)' "$map_observation_capture_source" ||
   ! grep -Fq 'map->GetLifetimeGeneration() !=' "$map_observation_capture_source" ||
   ! grep -Fq 'healTarget->GetMap() == map' "$map_observation_capture_source" ||
   grep -Fq 'healTarget->GetMap() == &map' "$map_observation_capture_source" ||
   grep -Fq 'map.GetPlayers()' "$partybot_map_observer_source" ||
   ! grep -Fq '#include "Engine/GroupRaidObservationStore.h"' "$map_observation_capture_source" ||
   ! grep -Fq '#include "CoreHealObservationCapture.h"' "$map_observation_capture_source" ||
   grep -Fq '#include "PartySnapshotBuilder.h"' "$map_observation_capture_source" ||
   ! grep -Fq '#include "CoreHealObservationCapture.h"' "$ROOT/src/game/PlayerBots/PartySnapshotBuilder.h" ||
   ! grep -Fq 'void CaptureCoreIncomingHealCredits(' "$core_heal_capture_header" ||
   ! grep -Fq 'void CaptureCoreDirectHealSpellProfiles(' "$core_heal_capture_header" ||
   grep -Fq 'void CaptureCoreIncomingHealCredits(' "$ROOT/src/game/PlayerBots/PartySnapshotBuilder.h" ||
   grep -Fq 'void CaptureCoreDirectHealSpellProfiles(' "$ROOT/src/game/PlayerBots/PartySnapshotBuilder.h" ||
   ! grep -Fq '#include "PartyBotSpellActionCorrelationStore.h"' "$map_observation_capture_source" ||
   ! grep -Fq 'MapMemberPartitionFrame CapturePartyBotMapMemberPartitionFrame(' "$map_observation_capture_source" ||
   ! grep -Fq 'MapUpdateFinishedObservation const& observation' "$map_observation_capture_source" ||
   grep -Fq 'CapturePartyBotMapMemberPartitionFrame(Map& map)' "$map_observation_capture_source" ||
   ! grep -Fq 'CopyCurrentCompleteGroupRoster(identity, roster)' "$map_observation_capture_source" ||
   ! grep -Fq 'return captured;' "$map_observation_capture_source" ||
   ! grep -Fq 'local.sampledAtMs = captured.sampledAtMs;' "$map_observation_capture_source" ||
   grep -Fq 'local.captured.sampledAtMs' "$map_observation_capture_source" ||
   grep -Eq '(Player|Unit|Group|Spell|Aura)[[:space:]]*\*' "$map_observation_capture_header" ||
   [[ "$(grep -Fc 'PlayerBots/PartyBotMapObservationCapture.cpp' "$game_cmake" || true)" != "1" ]] ||
   ! grep -Fq 'ExpireStaleMapMemberPartitions(sampledAtMs, 5000u)' "$ROOT/src/game/PlayerBots/PartyBotWorldLifecycle.cpp" ||
   ! grep -Fq 'PublishMapMemberPartitionObservationFrame(' "$ROOT/src/game/PlayerBots/PartyBotMapSnapshotObserver.cpp" ||
   ! grep -Fq 'InvalidateMapMemberPartitionMember(' "$partybot_map_observer_source" ||
   ! grep -Fq 'RetireMapMemberPartition(' "$partybot_map_observer_source" ||
   grep -Eq 'GroupRosterRegistry|MapMemberPartitionRegistry' "$group_raid_observation_store_header" ||
   ! grep -Fq '#include "GroupRosterRegistry.h"' "$group_raid_observation_store_source" ||
   ! grep -Fq '#include "MapMemberPartitionRegistry.h"' "$group_raid_observation_store_source" ||
   ! grep -Fq 'GroupRosterRegistry::Instance().PublishFrame(observations)' "$group_raid_observation_store_source" ||
   ! grep -Fq 'GroupRosterRegistry::Instance().CopyCurrentComplete(group, cursor)' "$group_raid_observation_store_source" ||
   ! grep -Fq 'MapMemberPartitionRegistry::Instance().ExpireStalePartitions(' "$group_raid_observation_store_source" ||
   ! grep -Fq 'MapMemberPartitionRegistry::Instance().PublishFrame(' "$group_raid_observation_store_source" ||
   ! grep -Fq 'MapMemberPartitionRegistry::Instance().InvalidateMember(' "$group_raid_observation_store_source" ||
   ! grep -Fq 'MapMemberPartitionRegistry::Instance().RetirePartition(partition)' "$group_raid_observation_store_source" ||
   [[ "$(grep -Fc 'PlayerBots/Engine/GroupRaidObservationStore.cpp' "$game_cmake" || true)" != "1" ]] ||
   [[ "$(grep -Fc 'Engine/GroupRaidObservationStore.cpp' "$pure_engine_runner" || true)" != "1" ]] ||
   ! grep -Fq 'TestGroupRaidObservationStoreFacadeOwnsRegistryOperations();' "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"; then
    echo "::error::PartyBotMapObserver may capture live Core values but must access GroupRoster/MapMemberPartition storage only through the compiled Engine facade."
    exit 1
fi
echo "[CoreBoundary] PASS: Map Host captures live Core values; Engine facade exclusively owns GroupRoster/MapMemberPartition registry operations."

# All production Engine/Host consumers route observation storage through the
# compiled facade. Concrete registries are included/called only by its .cpp;
# pure tests may still address registry implementations directly.
storage_consumer_sources=(
    "$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"
    "$ROOT/src/game/PlayerBots/PartyBotMapSnapshotObserver.cpp"
    "$ROOT/src/game/PlayerBots/PartyBotMapObservationCapture.cpp"
    "$ROOT/src/game/PlayerBots/PartyBotWorldLifecycle.cpp"
    "$ROOT/src/game/PlayerBots/Engine/GroupRaidWorldCoordinator.cpp"
    "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
    "$ROOT/src/game/PlayerBots/Engine/GroupRaidOwnerReceiptEngine.cpp"
    "$ROOT/src/game/PlayerBots/Engine/PriestDirectHealAction.h"
    "$ROOT/src/game/PlayerBots/Engine/PriestSmiteDirectDamageAction.h"
)
for consumer in "${storage_consumer_sources[@]}"; do
    if grep -Eq '#include ["<](GroupRosterRegistry|MapMemberPartitionRegistry|GroupRaidObservationRegistry)\.h[">]|(GroupRosterRegistry|MapMemberPartitionRegistry|GroupRaidObservationRegistry)::Instance' "$consumer"; then
        echo "::error::Production Host/Engine consumer must route Group/Raid observation storage through GroupRaidObservationStore."
        exit 1
    fi
done
if ! grep -Fq '#include "GroupRaidObservationRegistry.h"' "$group_raid_observation_store_source" ||
   ! grep -Fq 'CopyAllCurrentCompleteGroupRosters(' "$group_raid_observation_store_source" ||
   ! grep -Fq 'CopyMapMemberPartitionsForGroup(' "$group_raid_observation_store_source" ||
   ! grep -Fq 'BeginGroupRaidObservationFrame()' "$group_raid_observation_store_source" ||
   ! grep -Fq 'ReduceAndPublishGroupRaidObservation(' "$group_raid_observation_store_source" ||
   ! grep -Fq 'EndGroupRaidObservationFrame()' "$group_raid_observation_store_source" ||
   ! grep -Fq 'CopyCurrentGroupRaidObservation(' "$group_raid_observation_store_source" ||
   ! grep -Fq 'GroupRaidObservationDefaultMaxSourceAgeMs()' "$group_raid_observation_store_source" ||
   ! grep -Fq 'GroupRaidObservationDefaultMaxSampleSkewMs()' "$group_raid_observation_store_source" ||
   ! grep -Fq 'GroupRosterRegistry::Instance().CopyAllCurrentComplete(cursors)' "$group_raid_observation_store_source" ||
   ! grep -Fq 'MapMemberPartitionRegistry::Instance().CopyPartitionsForGroup(' "$group_raid_observation_store_source" ||
   ! grep -Fq 'GroupRaidObservationRegistry::Instance().BeginFrame()' "$group_raid_observation_store_source" ||
   ! grep -Fq 'GroupRaidObservationRegistry::Instance().ReduceAndPublish(' "$group_raid_observation_store_source" ||
   ! grep -Fq 'GroupRaidObservationRegistry::Instance().EndFrame()' "$group_raid_observation_store_source" ||
   ! grep -Fq 'GroupRaidObservationRegistry::Instance().CopyCurrent(' "$group_raid_observation_store_source" ||
   ! grep -Fq 'TestGroupRaidObservationStoreFacadeOwnsRegistryOperations();' "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"; then
    echo "::error::GroupRaidObservationStore must own the remaining Engine-side roster, partition and Group/Raid observation registry calls."
    exit 1
fi
echo "[CoreBoundary] PASS: all production Host/Engine Group/Raid observation storage calls route through GroupRaidObservationStore."


# World-thread roster capture is Host-only: sample live Group slots and Bot
# provenance before Map fan-out, then publish detached values from the observer.
world_roster_capture_source="$ROOT/src/game/PlayerBots/PartyBotWorldRosterObservationCapture.cpp"
world_roster_capture_header="$ROOT/src/game/PlayerBots/PartyBotWorldRosterObservationCapture.h"
world_lifecycle_source="$ROOT/src/game/PlayerBots/PartyBotWorldLifecycle.cpp"
if ! grep -Fq '#include "PartyBotWorldRosterObservationCapture.h"' "$world_lifecycle_source" ||
   ! grep -Fq 'CapturePartyBotWorldRosterObservationFrame(sampledAtMs)' "$world_lifecycle_source" ||
   ! grep -Fq 'PublishGroupRosterObservationFrame(frame)' "$world_lifecycle_source" ||
   ! grep -Fq 'ExpireStaleMapMemberPartitions(sampledAtMs, 5000u)' "$world_lifecycle_source" ||
   grep -Eq 'sObjectMgr\.GetGroupMap|sPlayerBotMgr\.IsPermanentBot|Group::MemberSlotList' "$partybot_map_observer_source" ||
   ! grep -Fq '#include "Group/Group.h"' "$world_roster_capture_source" ||
   ! grep -Fq '#include "ObjectMgr.h"' "$world_roster_capture_source" ||
   ! grep -Fq '#include "PlayerBotMgr.h"' "$world_roster_capture_source" ||
   ! grep -Fq 'sObjectMgr.GetGroupMapBegin()' "$world_roster_capture_source" ||
   ! grep -Fq 'sPlayerBotMgr.IsPermanentBot(' "$world_roster_capture_source" ||
   ! grep -Fq 'value.guid = member->guid.GetRawValue()' "$world_roster_capture_source" ||
   ! grep -Fq 'value.name = member->name' "$world_roster_capture_source" ||
   ! grep -Fq 'return groupRosterFrame;' "$world_roster_capture_source" ||
   grep -Eq '(Player|Group)[[:space:]]*\*' "$world_roster_capture_header" ||
   [[ "$(grep -Fc 'PlayerBots/PartyBotWorldRosterObservationCapture.cpp' "$game_cmake" || true)" != "1" ]]; then
    echo "::error::World roster capture must remain a Host-only World-thread value projection; the observer only publishes the detached frame and preserves expiry ordering."
    exit 1
fi
echo "[CoreBoundary] PASS: World-thread Group roster capture is isolated from Observer routing and publishes detached values before Map fan-out."


# World Map-update phase notifications belong to the generic World lifecycle
# host, not the Map/actor observer registry. Preserve the World thread and the
# exact pre-fan-out / post-worker callback points.
world_lifecycle_service_header="$ROOT/src/game/Server/WorldLifecycleService.h"
world_source="$ROOT/src/game/World.cpp"
map_manager_source="$ROOT/src/game/Maps/MapManager.cpp"
map_runtime_observer_header="$ROOT/src/game/Maps/MapRuntimeObserver.h"
map_runtime_observer_source="$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
playerbot_mgr_header="$ROOT/src/game/PlayerBots/PlayerBotMgr.h"
playerbot_mgr_source="$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp"
partybot_world_lifecycle_source="$ROOT/src/game/PlayerBots/PartyBotWorldLifecycle.cpp"
partybot_world_lifecycle_header="$ROOT/src/game/PlayerBots/PartyBotWorldLifecycle.h"
if ! grep -Fq 'virtual void OnWorldMapUpdateStarting() {}' "$world_lifecycle_service_header" ||
   ! grep -Fq 'virtual void OnWorldMapUpdateFinished() {}' "$world_lifecycle_service_header" ||
   ! grep -Fq 'm_lifecycleService->OnWorldMapUpdateStarting()' "$world_source" ||
   ! grep -Fq 'm_lifecycleService->OnWorldMapUpdateFinished()' "$world_source" ||
   [[ "$(grep -Fc 'sWorld.NotifyWorldMapUpdateStarting();' "$map_manager_source" || true)" != "1" ]] ||
   [[ "$(grep -Fc 'sWorld.NotifyWorldMapUpdateFinished();' "$map_manager_source" || true)" != "1" ]] ||
   grep -Eq 'OnWorldMapUpdate(Starting|Finished)|NotifyWorldMapUpdate(Starting|Finished)' "$map_runtime_observer_header" "$map_runtime_observer_source" ||
   ! grep -Fq 'void OnWorldMapUpdateStarting() override;' "$playerbot_mgr_header" ||
   ! grep -Fq 'void OnWorldMapUpdateFinished() override;' "$playerbot_mgr_header" ||
   ! grep -Fq 'PartyBotHost::OnPartyBotWorldMapUpdateStarting();' "$playerbot_mgr_source" ||
   ! grep -Fq 'PartyBotHost::OnPartyBotWorldMapUpdateFinished();' "$playerbot_mgr_source" ||
   ! grep -Fq 'CapturePartyBotWorldRosterObservationFrame(sampledAtMs)' "$partybot_world_lifecycle_source" ||
   ! grep -Fq 'PublishGroupRosterObservationFrame(frame)' "$partybot_world_lifecycle_source" ||
   ! grep -Fq 'ExpireStaleMapMemberPartitions(sampledAtMs, 5000u)' "$partybot_world_lifecycle_source" ||
   ! grep -Fq 'ProcessGroupRaidWorldFrame(' "$partybot_world_lifecycle_source" ||
   grep -Eq '(Player|Group)[[:space:]]*\*' "$partybot_world_lifecycle_header" ||
   [[ "$(grep -Fc 'PlayerBots/PartyBotWorldLifecycle.cpp' "$game_cmake" || true)" != "1" ]]; then
    echo "::error::World Map-update phases must route through WorldLifecycleService on the original World-thread boundaries; MapRuntimeObserver remains Map/actor scoped."
    exit 1
fi
echo "[CoreBoundary] PASS: World Map-update phase callbacks route through WorldLifecycleService and PartyBot Host preserves roster publication, 5000ms expiry, and post-worker arbitration."


# The World-phase unit fixture has migrated with the production callback API.
world_phase_unit_test="$ROOT/src/game/AI/tests/PlayerDamageObserverTests.cpp"
recording_map_observer_block="$(sed -n '/class RecordingMapObserver final/,/^};/p' "$world_phase_unit_test")"
if ! grep -Fq '#include "Server/WorldLifecycleService.h"' "$world_phase_unit_test" ||
   ! grep -Fq 'class RecordingWorldLifecycleProbe final : public WorldLifecycleService' "$world_phase_unit_test" ||
   ! grep -Fq 'noOpWorldLifecycle.OnWorldMapUpdateStarting();' "$world_phase_unit_test" ||
   ! grep -Fq 'worldLifecycle.OnWorldMapUpdateFinished();' "$world_phase_unit_test" ||
   grep -Eq 'OnWorldMapUpdate(Starting|Finished)' <<< "$recording_map_observer_block" ||
   grep -Eq 'NotifyWorldMapUpdate(Starting|Finished)' "$world_phase_unit_test"; then
    echo "::error::World Map-update phase tests must target WorldLifecycleService; MapRuntimeObserver tests must stay Map-scoped."
    exit 1
fi
echo "[CoreBoundary] PASS: World Map-update lifecycle tests exercise optional no-op and explicit phase hooks outside MapRuntimeObserver."

# Observer registration, Host value stores and Map snapshot capture are
# separate interfaces. Do not make higher-level consumers include the
# observer subscription header just to reach a value-store/capture helper.
observer_public_header="$ROOT/src/game/PlayerBots/PartyBotMapObserver.h"
spell_correlation_public_header="$ROOT/src/game/PlayerBots/PartyBotSpellActionCorrelationStore.h"
map_capture_public_header="$ROOT/src/game/PlayerBots/PartyBotMapObservationCapture.h"
follow_capture_public_header="$ROOT/src/game/PlayerBots/PartyBotFollowMovementCapture.h"
map_capture_source="$ROOT/src/game/PlayerBots/PartyBotMapObservationCapture.cpp"
snapshot_builder_source="$ROOT/src/game/PlayerBots/PartySnapshotBuilder.cpp"
partybot_ai_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
spell_store_source="$ROOT/src/game/PlayerBots/PartyBotSpellActionCorrelationStore.cpp"
spell_correlation_simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if grep -Eq 'SpellActionCorrelation|CopyPartyBotFollowMovementObservation|class Player' "$observer_public_header" ||
   ! grep -Fq 'bool RegisterPartyBotMapObserver();' "$observer_public_header" ||
   ! grep -Fq 'void UnregisterPartyBotMapObserver();' "$observer_public_header" ||
   ! grep -Fq 'bool RecordPartyBotSpellActionCorrelation(' "$spell_correlation_public_header" ||
   ! grep -Fq 'bool CopyPartyBotSpellActionCorrelation(' "$spell_correlation_public_header" ||
   ! grep -Fq 'void RetirePartyBotSpellActionCorrelation(' "$spell_correlation_public_header" ||
   ! grep -Fq 'bool CopyPartyBotFollowMovementObservation(' "$follow_capture_public_header" ||
   ! grep -Fq 'Player& player' "$follow_capture_public_header" ||
   ! grep -Fq '#include "PartyBotFollowMovementCapture.h"' "$map_capture_source" ||
   ! grep -Fq 'bool CopyPartyBotFollowMovementObservation(' "$map_capture_source" ||
   ! grep -Fq 'PartyBotHost::CopyPartyBotFollowMovementObservation(' "$snapshot_builder_source" ||
   ! grep -Fq '#include "PlayerBots/PartyBotFollowMovementCapture.h"' "$snapshot_builder_source" ||
   ! grep -Fq '#include "PlayerBots/PartyBotSpellActionCorrelationStore.h"' "$snapshot_builder_source" ||
   ! grep -Fq '#include "PartyBotSpellActionCorrelationStore.h"' "$partybot_ai_source" ||
   ! grep -Fq '#include "PartyBotSpellActionCorrelationStore.h"' "$map_capture_source" ||
   ! grep -Fq '#include "PlayerBots/PartyBotSpellActionCorrelationStore.h"' "$spell_correlation_simulator_source" || \
   ! grep -Fq 'CopyPartyBotSpellActionCorrelation(' "$spell_correlation_simulator_source" || \
   ! grep -Fq 'RecordPartyBotSpellActionCorrelation(' "$spell_correlation_simulator_source" || \
   ! grep -Fq 'RetirePartyBotSpellActionCorrelation(' "$spell_correlation_simulator_source" || \
   grep -Fq '#include "PartyBotMapObserver.h"' "$partybot_ai_source" ||
   grep -Fq '#include "PartyBotMapObserver.h"' "$map_capture_source" ||
   grep -Fq '#include "PartyBotMapObserver.h"' "$spell_store_source" ||
   grep -Fq 'CopyPartyBotFollowMovementObservation(' "$partybot_map_observer_source"; then
    echo "::error::PartyBotMapObserver.h must remain registration-only; Spell correlation and live follow observation must use their narrow Host interfaces."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBot observer registration, Spell correlation storage and live follow observation use separate narrow headers, including the simulator Host."


# ItemUse lifecycle callbacks are a separate Host observer subscription. Keep
# live actor/Map/binding validation with this callback owner, not the Map
# snapshot/Spell/Map-lifecycle observer.
item_use_observer_public_header="$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.h"
item_use_observer_source="$ROOT/src/game/PlayerBots/PartyBotItemUseObserver.cpp"
partybot_map_observer_source="$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"
if ! grep -Fq 'bool RegisterPartyBotItemUseObserver();' "$item_use_observer_public_header" ||
   ! grep -Fq 'void UnregisterPartyBotItemUseObserver();' "$item_use_observer_public_header" ||
   ! grep -Fq 'class PartyBotItemUseObserver final : public MapRuntimeObserver' "$item_use_observer_source" ||
   ! grep -Fq '#include "PartyBotItemUseCorrelationStore.h"' "$item_use_observer_source" ||
   ! grep -Fq '#include "PartyBotItemUseObserver.h"' "$partybot_map_observer_source" ||
   ! grep -Fq 'RegisterPartyBotItemUseObserver()' "$partybot_map_observer_source" ||
   ! grep -Fq 'UnregisterPartyBotItemUseObserver()' "$partybot_map_observer_source" ||
   ! grep -Fq 'if (!RegisterPartyBotItemUseObserver())' "$partybot_map_observer_source" ||
   ! grep -Fq 'UnregisterMapRuntimeObserver(&s_partyBotMapObserver);' "$partybot_map_observer_source" ||
   grep -Eq 'FindItemUseObserverActor|IsCurrentItemUseBinding|OnPlayerItemUse(Started|ChildPreparing|SlotSkipped|DispatchFinished|ChildFinished|Mutation)' "$partybot_map_observer_source" ||
   [[ "$(grep -Fc 'PlayerBots/PartyBotItemUseObserver.cpp' "$game_cmake" || true)" != "1" ]]; then
    echo "::error::ItemUse lifecycle routing must live in its own Host observer, be registered with rollback, and be compiled exactly once."
    exit 1
fi
for callback in OnPlayerItemUseStarted OnPlayerItemUseChildPreparing OnPlayerItemUseSlotSkipped OnPlayerItemUseDispatchFinished OnPlayerItemUseChildFinished OnPlayerItemUseMutation; do
    if ! grep -Fq "void ${callback}(" "$item_use_observer_source"; then
        echo "::error::ItemUse observer is missing callback ${callback}."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: ItemUse lifecycle routing has a dedicated Host observer; Map observer registration is atomic and all six callback contracts remain present."


# Spell prepare/finish callbacks are a dedicated Host observer subscription;
# Player-removal and Map-destroy cleanup remains on the Map lifecycle observer.
spell_action_observer_header="$ROOT/src/game/PlayerBots/PartyBotSpellActionObserver.h"
spell_action_observer_source="$ROOT/src/game/PlayerBots/PartyBotSpellActionObserver.cpp"
partybot_map_lifecycle_source="$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"
if ! grep -Fq 'bool RegisterPartyBotSpellActionObserver();' "$spell_action_observer_header" ||
   ! grep -Fq 'void UnregisterPartyBotSpellActionObserver();' "$spell_action_observer_header" ||
   ! grep -Fq 'class PartyBotSpellActionObserver final : public MapRuntimeObserver' "$spell_action_observer_source" ||
   ! grep -Fq '#include "PartyBotSpellActionCorrelationStore.h"' "$spell_action_observer_source" ||
   ! grep -Fq '#include "PartyBotSpellActionObserver.h"' "$partybot_map_lifecycle_source" ||
   ! grep -Fq 'RegisterPartyBotSpellActionObserver()' "$partybot_map_lifecycle_source" ||
   ! grep -Fq 'UnregisterPartyBotSpellActionObserver()' "$partybot_map_lifecycle_source" ||
   ! grep -Fq 'if (!RegisterPartyBotSpellActionObserver())' "$partybot_map_lifecycle_source" ||
   ! grep -Fq 'UnregisterPartyBotItemUseObserver();' "$partybot_map_lifecycle_source" ||
   ! grep -Fq 'UnregisterMapRuntimeObserver(&s_partyBotMapObserver);' "$partybot_map_lifecycle_source" ||
   grep -Eq 'OnPlayerSpell(Preparing|Finished)' "$partybot_map_lifecycle_source" ||
   [[ "$(grep -Fc 'PlayerBots/PartyBotSpellActionObserver.cpp' "$game_cmake" || true)" != "1" ]]; then
    echo "::error::Spell prepare/finish routing must have its own Host observer; Map lifecycle cleanup and aggregate registration rollback must remain intact."
    exit 1
fi
for callback in OnPlayerSpellPreparing OnPlayerSpellFinished; do
    if ! grep -Fq "void ${callback}(" "$spell_action_observer_source"; then
        echo "::error::Spell Action observer is missing callback ${callback}."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: Spell prepare/finish routing has a dedicated Host observer; Map lifecycle cleanup remains separate and all three subscriptions register atomically."

# Point movement completion is an independent Host observer subscription. The
# generic event remains pointer-free; the bridge re-resolves the same live
# Player and validates its exact Map/instance/lifetime before notifying AI.
point_movement_observer_header="$ROOT/src/game/PlayerBots/PartyBotPointMovementObserver.h"
point_movement_observer_source="$ROOT/src/game/PlayerBots/PartyBotPointMovementObserver.cpp"
point_movement_map_lifecycle_source="$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"
point_movement_callback_block="$(sed -n '/^    void OnPointMovementFinished(/,/^    }/p' "$point_movement_observer_source")"
point_movement_registration_failure="$(sed -n '/if (!RegisterPartyBotPointMovementObserver())/,/^    }/p' "$point_movement_map_lifecycle_source")"
if ! grep -Fq 'bool RegisterPartyBotPointMovementObserver();' "$point_movement_observer_header" ||
   ! grep -Fq 'void UnregisterPartyBotPointMovementObserver();' "$point_movement_observer_header" ||
   ! grep -Fq 'class PartyBotPointMovementObserver final : public MapRuntimeObserver' "$point_movement_observer_source" ||
   ! grep -Fq 'PointMovementFinishedObservation const& observation' <<<"$point_movement_callback_block" ||
   ! grep -Fq 'sObjectAccessor.FindPlayer(' <<<"$point_movement_callback_block" ||
   ! grep -Fq 'ObjectGuid(observation.moverGuid)' <<<"$point_movement_callback_block" ||
   ! grep -Fq 'player->IsInWorld()' <<<"$point_movement_callback_block" ||
   ! grep -Fq 'map->GetId() != observation.mapId' <<<"$point_movement_callback_block" ||
   ! grep -Fq 'map->GetInstanceId() != observation.instanceId' <<<"$point_movement_callback_block" ||
   ! grep -Fq 'map->GetLifetimeGeneration() != observation.mapLifetimeGeneration' <<<"$point_movement_callback_block" ||
   ! grep -Fq 'ResolvePartyBotAIForObserver(player)' <<<"$point_movement_callback_block" ||
   ! grep -Fq 'observation.requestIdentity, observation.pointId' <<<"$point_movement_callback_block" ||
   ! grep -Fq 'observation.naturalCompletion, observation.finalDistance' <<<"$point_movement_callback_block" ||
   grep -Fq 'OnPointMovementFinished' "$point_movement_map_lifecycle_source" ||
   ! grep -Fq '#include "PartyBotPointMovementObserver.h"' "$point_movement_map_lifecycle_source" ||
   ! grep -Fq 'RegisterPartyBotPointMovementObserver()' "$point_movement_map_lifecycle_source" ||
   ! grep -Fq 'UnregisterPartyBotPointMovementObserver()' "$point_movement_map_lifecycle_source" ||
   ! grep -Fq 'UnregisterPartyBotSpellActionObserver();' <<<"$point_movement_registration_failure" ||
   ! grep -Fq 'UnregisterPartyBotItemUseObserver();' <<<"$point_movement_registration_failure" ||
   ! grep -Fq 'UnregisterMapRuntimeObserver(&s_partyBotMapObserver);' <<<"$point_movement_registration_failure" ||
   [[ "$(grep -Fc 'PlayerBots/PartyBotPointMovementObserver.cpp' "$game_cmake" || true)" != "1" ]]; then
    echo "::error::Point movement completion must use a dedicated observer with exact live-player/Map fences and aggregate registration rollback."
    exit 1
fi
echo "[CoreBoundary] PASS: Point movement completion is isolated from Map lifecycle routing with exact mover/Map validation and atomic observer registration."

# The Map-update callback carries a detached Map/instance/lifetime and
# Player-GUID frame into the dedicated Host snapshot subscription, separate
# from Player/Map teardown routing. Host re-resolves live actors on the owner thread.
map_snapshot_observer_header="$ROOT/src/game/PlayerBots/PartyBotMapSnapshotObserver.h"
map_snapshot_observer_source="$ROOT/src/game/PlayerBots/PartyBotMapSnapshotObserver.cpp"
map_snapshot_lifecycle_source="$ROOT/src/game/PlayerBots/PartyBotMapObserver.cpp"
map_snapshot_callback_block="$(sed -n '/^    void OnMapUpdateFinished(/,/^    }/p' "$map_snapshot_observer_source")"
map_snapshot_registration_failure="$(sed -n '/if (!RegisterPartyBotMapSnapshotObserver())/,/^    }/p' "$map_snapshot_lifecycle_source")"
if ! grep -Fq 'bool RegisterPartyBotMapSnapshotObserver();' "$map_snapshot_observer_header" ||
   ! grep -Fq 'void UnregisterPartyBotMapSnapshotObserver();' "$map_snapshot_observer_header" ||
   ! grep -Fq 'class PartyBotMapSnapshotObserver final : public MapRuntimeObserver' "$map_snapshot_observer_source" ||
   ! grep -Fq 'void OnMapUpdateFinished(' <<<"$map_snapshot_callback_block" ||
   ! grep -Fq 'MapUpdateFinishedObservation const& observation' <<<"$map_snapshot_callback_block" ||
   ! grep -Fq 'CapturePartyBotMapMemberPartitionFrame(observation)' <<<"$map_snapshot_callback_block" ||
   grep -Fq 'OnMapUpdateFinished(Map& map)' <<<"$map_snapshot_callback_block" ||
   ! grep -Fq 'PublishMapMemberPartitionObservationFrame(' <<<"$map_snapshot_callback_block" ||
   grep -Eq 'OnMapUpdateFinished|PartyBotMapObservationCapture' "$map_snapshot_lifecycle_source" ||
   ! grep -Fq '#include "PartyBotMapSnapshotObserver.h"' "$map_snapshot_lifecycle_source" ||
   ! grep -Fq 'RegisterPartyBotMapSnapshotObserver()' "$map_snapshot_lifecycle_source" ||
   ! grep -Fq 'UnregisterPartyBotMapSnapshotObserver()' "$map_snapshot_lifecycle_source" ||
   ! grep -Fq 'UnregisterPartyBotPointMovementObserver();' <<<"$map_snapshot_registration_failure" ||
   ! grep -Fq 'UnregisterPartyBotSpellActionObserver();' <<<"$map_snapshot_registration_failure" ||
   ! grep -Fq 'UnregisterPartyBotItemUseObserver();' <<<"$map_snapshot_registration_failure" ||
   ! grep -Fq 'UnregisterMapRuntimeObserver(&s_partyBotMapObserver);' <<<"$map_snapshot_registration_failure" ||
   ! grep -Fq 'UnregisterPartyBotMapSnapshotObserver();' "$map_snapshot_lifecycle_source" ||
   [[ "$(grep -Fc 'PlayerBots/PartyBotMapSnapshotObserver.cpp' "$game_cmake" || true)" != "1" ]]; then
    echo "::error::Owning-Map snapshot callback must use a dedicated Host observer with detached capture and full aggregate rollback."
    exit 1
fi
echo "[CoreBoundary] PASS: Map snapshot capture consumes a detached Map-update frame in a dedicated owning-Map observer; lifecycle routing is separate and five subscriptions register atomically."

# A non-null SessionOwnedAIContext with no WorldSessionPolicy provider must
# retain the generic fallback matrix for every policy-backed Session capability.
no_policy_context_fallback_block="$(sed -n '/WorldSession noPolicyContextSession(/,/WorldSession temporarySession(/p' <<<"$session_policy_fixture_block")"
if ! grep -Fq 'noPolicyContextSession.SetSessionOwnedContext(noPolicyContext);' <<<"$no_policy_context_fallback_block" ||
   grep -Fq 'noPolicyContextSession.SetSessionPolicy(' <<<"$no_policy_context_fallback_block" ||
   ! grep -Fq '!noPolicyContextSession.CanSavePlayerData()' <<<"$no_policy_context_fallback_block" ||
   ! grep -Fq '!noPolicyContextSession.ShouldMarkItemUseSpellClientStarted(' <<<"$no_policy_context_fallback_block" ||
   ! grep -Fq '!noPolicyContextSession.CanChangeCharacterRace(' <<<"$no_policy_context_fallback_block" ||
   ! grep -Fq 'noPolicyContextSession.CanLoadCharacterForSession(' <<<"$no_policy_context_fallback_block" ||
   ! grep -Fq '!noPolicyContextSession.CanLoadCharacterForSession(' <<<"$no_policy_context_fallback_block" ||
   ! grep -Fq 'noPolicyContextSession.CanReceiveBattlegroundReward(' <<<"$no_policy_context_fallback_block" ||
   ! grep -Fq '!noPolicyContextSession.ShouldKeepSessionAlive()' <<<"$no_policy_context_fallback_block" ||
   ! grep -Fq '!noPolicyContextSession.ShouldIncludeSessionOwnedPlayersInWhoList()' <<<"$no_policy_context_fallback_block" ||
   ! grep -Fq 'noPolicyContextDefaultsPassed &&' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'noPolicyContextDefaults=%u' "$core_combat_simulator_source" ||
   ! grep -Fq 'noPolicyContextDefaultsPassed ? 1u : 0u' "$core_combat_simulator_source"; then
    echo "::error::SessionOwnedAIContext without WorldSessionPolicy must retain the exact generic capability fallback matrix."
    exit 1
fi
echo "[CoreBoundary] PASS: non-null SessionOwnedAIContext without a policy provider preserves generic save/item/race/account/BG/keep-alive/Who defaults."

# One live Session may replace its borrowed WorldSessionPolicy provider, but
# each provider must outlive the Session and every decision must be re-read.
policy_provider_rebind_block="$(sed -n '/SimulatorSessionPolicyPlayerBotMgr providerA;/,/WorldSession temporarySession(/p' <<<"$session_policy_fixture_block")"
if ! grep -Fq 'WorldSession providerSwapSession(' <<<"$policy_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSession.SetSessionOwnedContext(providerSwapContext);' <<<"$policy_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSession.SetSessionPolicy(&providerA);' <<<"$policy_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSession.SetSessionPolicy(&providerB);' <<<"$policy_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSession.SetSessionPolicy(nullptr);' <<<"$policy_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSession.CanSavePlayerData()' <<<"$policy_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSession.ShouldIncludeSessionOwnedPlayersInWhoList()' <<<"$policy_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSession.CanLoadCharacterForSession(' <<<"$policy_provider_rebind_block" ||
   ! grep -Fq 'providerA.SetItemUseClientOriginAllowed(true);' <<<"$policy_provider_rebind_block" ||
   ! grep -Fq 'providerB.SetItemUseClientOriginAllowed(false);' <<<"$policy_provider_rebind_block" ||
   ! grep -Fq 'providerA.SetKeepAliveAllowed(true);' <<<"$policy_provider_rebind_block" ||
   ! grep -Fq 'providerB.SetKeepAliveAllowed(false);' <<<"$policy_provider_rebind_block" ||
   [[ "$(grep -Fc 'providerSwapSession.ShouldKeepSessionAlive()' <<<"$policy_provider_rebind_block")" != "4" ]] ||
   ! grep -Fq 'providerA.SetRaceChangeAllowed(true);' <<<"$policy_provider_rebind_block" ||
   ! grep -Fq 'providerB.SetRaceChangeAllowed(false);' <<<"$policy_provider_rebind_block" ||
   [[ "$(grep -Fc 'providerSwapSession.ShouldMarkItemUseSpellClientStarted(providerSwapGuid)' <<<"$policy_provider_rebind_block")" != "4" ]] ||
   [[ "$(grep -Fc 'providerSwapSession.CanChangeCharacterRace(providerSwapGuid)' <<<"$policy_provider_rebind_block")" != "4" ]] ||
   ! grep -Fq 'providerSwapItemUseRacePassed &&' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'providerSwapItemUseRace=%u' "$core_combat_simulator_source" ||
   ! grep -Fq 'providerSwapItemUseRacePassed ? 1u : 0u' "$core_combat_simulator_source" ||
   ! grep -Fq 'bool ShouldMarkItemUseSpellClientStarted(' "$core_combat_simulator_source" ||
   ! grep -Fq 'm_itemUseClientOriginOverride = true;' "$core_combat_simulator_source" ||
   ! grep -Fq '? m_itemUseClientOriginAllowed : !hasSessionOwnedContext;' "$core_combat_simulator_source" ||
   ! grep -Fq 'm_raceChangeOverride = true;' "$core_combat_simulator_source" ||
   ! grep -Fq '? m_raceChangeAllowed : !hasSessionOwnedContext;' "$core_combat_simulator_source" ||
   ! grep -Fq 'm_keepAliveOverride = true;' "$core_combat_simulator_source" ||
   ! grep -Fq ': PlayerBotMgr::ShouldKeepSessionAlive(' "$core_combat_simulator_source" ||
   ! grep -Fq 'bool CanChangeCharacterRace(' "$core_combat_simulator_source" ||
   ! grep -Fq 'providerSwapSession.CanReceiveBattlegroundReward(providerSwapGuid)' <<<"$policy_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSession.GetSessionOwnedAI() == providerSwapAI.get()' <<<"$policy_provider_rebind_block" ||
   ! grep -Fq 'providerSwapMatrixPassed &&' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'providerSwapMatrix=%u' "$core_combat_simulator_source" ||
   ! grep -Fq 'providerSwapMatrixPassed ? 1u : 0u' "$core_combat_simulator_source"; then
    echo "::error::WorldSessionPolicy provider replacement must re-evaluate live capabilities while preserving SessionOwnedAIContext and provider lifetimes."
    exit 1
fi
echo "[CoreBoundary] PASS: live WorldSessionPolicy A/B/A replacement re-evaluates every capability and preserves generic fallback semantics when test overrides are disabled."

# Socketless packet eligibility must follow live WorldSessionPolicy replacement.
# This Session has no SessionOwnedAIContext, so the provider capability is the
# only path that can authorize its real queued ClientPacket.
socketless_provider_rebind_block="$(sed -n '/A provider swap must re-evaluate the socketless packet capability/,/No provider is installed on this Session. Attaching only the neutral/p' <<<"$session_policy_fixture_block")"
if ! grep -Fq 'providerA.RegisterChatBot(noPolicyPlayerGuid);' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'noPolicyPacketSession.SetSessionPolicy(&providerA);' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'noPolicyPacketSession.SetSessionPolicy(&providerB);' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'noPolicyPacketSession.SetSessionPolicy(nullptr);' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'providerA.CanProcessPacketsWithoutSocket(noPolicyPlayerGuid)' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'providerB.CanProcessPacketsWithoutSocket(noPolicyPlayerGuid)' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSocketlessProviderAAllowed' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSocketlessProviderAQueueDequeued' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSocketlessProviderBDenied' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSocketlessProviderBQueueBlocked' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSocketlessProviderAReboundAllowed' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSocketlessProviderAReboundQueueDequeued' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSocketlessDetachedFallbackDenied' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSocketlessDetachedQueueBlocked' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSocketlessPacketMatrixPassed =' <<<"$socketless_provider_rebind_block" ||
   ! grep -Fq 'providerSwapSocketlessPacketMatrixPassed &&' <<<"$session_policy_fixture_block" ||
   ! grep -Fq 'providerSwapSocketlessPackets=%u' "$core_combat_simulator_source" ||
   ! grep -Fq 'providerSwapSocketlessPacketMatrixPassed ? 1u : 0u' "$core_combat_simulator_source"; then
    echo "::error::Socketless packet eligibility must re-evaluate the current WorldSessionPolicy provider through A/B/A replacement and null-detach on a real queued packet."
    exit 1
fi
echo "[CoreBoundary] PASS: socketless Session packet eligibility immediately follows provider A/B/A replacement and null-detach; queued packets are consumed or retained accordingly."


# Keep the generic PlayerDamageObserver registry passive, exception-isolated
# and bounded. These tests protect the contract without introducing Bot policy
# into generic Core and ensure a failed subscriber cannot suppress later ones.
damage_observer_source="$ROOT/src/game/AI/PlayerDamageObserver.cpp"
damage_observer_header="$ROOT/src/game/AI/PlayerDamageObserver.h"
damage_observer_test="$ROOT/src/game/AI/tests/PlayerDamageObserverTests.cpp"
damage_observer_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
if ! grep -Fq 'constexpr std::size_t MaxPlayerDamageObservers = 8;' "$damage_observer_source" ||
   ! grep -Fq 'catch (...)' "$damage_observer_source" ||
   ! grep -Fq 'class ThrowingObserver final : public PlayerDamageObserver' "$damage_observer_test" ||
   ! grep -Fq 'throw std::runtime_error("observer failure");' "$damage_observer_test" ||
   ! grep -Fq 'assert(throwing.calls == 1 && afterThrow.calls == 1);' "$damage_observer_test" ||
   ! grep -Fq 'RecordingObserver capacityObservers[8];' "$damage_observer_test" ||
   ! grep -Fq 'assert(!RegisterPlayerDamageObserver(&overflow));' "$damage_observer_test" ||
   ! grep -Fq 'assert(capacityObservers[i].calls == 1);' "$damage_observer_test" ||
   ! grep -Fq 'src/game/AI/tests/PlayerDamageObserverTests.cpp' "$damage_observer_runner"; then
    echo "::error::PlayerDamageObserver must remain an eight-slot passive registry that isolates throwing subscribers, continues delivery and rejects overflow; the regression must run in the pure test suite."
    exit 1
fi
echo "[CoreBoundary] PASS: generic damage observer is bounded, exception-isolated and regression-tested for continued delivery and overflow rejection."

# Keep the generic MapRuntimeObserver registry passive, exception-isolated and
# bounded. A failed Map/Spell/ItemUse/movement observer must not suppress later
# subscribers, and overflow must fail closed instead of silently replacing one.
map_runtime_observer_source="$ROOT/src/game/Maps/MapRuntimeObserver.cpp"
map_runtime_observer_test="$ROOT/src/game/AI/tests/PlayerDamageObserverTests.cpp"
map_runtime_observer_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
if ! grep -Fq 'constexpr std::size_t MaxMapRuntimeObservers = 8;' "$map_runtime_observer_source" ||
   ! grep -Fq 'catch (...) { /* passive observer */ }' "$map_runtime_observer_source" ||
   ! grep -Fq 'class ThrowingMapObserver final : public MapRuntimeObserver' "$map_runtime_observer_test" ||
   ! grep -Fq 'throw std::runtime_error("map observer failure");' "$map_runtime_observer_test" ||
   ! grep -Fq 'afterThrowMapObserver.mapDestroyed == 1' "$map_runtime_observer_test" ||
   ! grep -Fq 'RecordingMapObserver mapCapacityObservers[8];' "$map_runtime_observer_test" ||
   ! grep -Fq 'assert(!RegisterMapRuntimeObserver(&mapOverflow));' "$map_runtime_observer_test" ||
   ! grep -Fq 'assert(mapCapacityObservers[i].mapDestroyed == 1);' "$map_runtime_observer_test" ||
   ! grep -Fq 'src/game/AI/tests/PlayerDamageObserverTests.cpp' "$map_runtime_observer_runner"; then
    echo "::error::MapRuntimeObserver must remain an eight-slot passive registry that isolates throwing subscribers, continues delivery and rejects overflow; the regression must run in the pure test suite."
    exit 1
fi
echo "[CoreBoundary] PASS: generic MapRuntimeObserver is bounded, exception-isolated and regression-tested for continued delivery and overflow rejection."

# Reservation listener public headers keep PartyCoordinator opaque. The legacy
# weak-Coordinator simulator path is implemented out-of-line in PartyBotEngine.
reservation_listener_headers=(
    "$ROOT/src/game/PlayerBots/Engine/HealReservationTerminalListener.h"
    "$ROOT/src/game/PlayerBots/Engine/ControlReservationTerminalListener.h"
    "$ROOT/src/game/PlayerBots/Engine/ThreatReservationTerminalListener.h"
)
for listener_header in "${reservation_listener_headers[@]}"; do
    if grep -Fq '#include "PartyCoordinator.h"' "$listener_header" ||
       ! grep -Fq 'class PartyCoordinator;' "$listener_header" ||
       ! grep -Fq 'void OnCoreSpellTerminal(CoreSpellTerminalEvent const& event) override;' "$listener_header"; then
        echo "::error::Reservation listener headers must forward-declare PartyCoordinator and keep terminal callback bodies out-of-line."
        exit 1
    fi
done
partybot_ai_header="$ROOT/src/game/PlayerBots/PartyBotAI.h"
partybot_ai_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
if grep -Fq '#include "AI/PlayerAI.h"' "$partybot_ai_header" ||
   grep -Fq '#include "Group.h"' "$partybot_ai_header" ||
   grep -Fq '#include "ObjectAccessor.h"' "$partybot_ai_header" ||
   ! grep -Fq 'enum RaidTargetIcon : uint8;' "$partybot_ai_header" ||
   ! grep -Fq '#include "AI/PlayerAI.h"' "$partybot_ai_source" ||
   ! grep -Fq '#include "Group.h"' "$partybot_ai_source" ||
   ! grep -Fq '#include "ObjectAccessor.h"' "$partybot_ai_source" ||
   ! grep -Fq 'enum RaidTargetIcon : uint8' "$ROOT/src/game/Group/Group.h"; then
    echo "::error::PartyBotAI.h must keep PlayerAI/Group/ObjectAccessor implementation dependencies local to PartyBotAI.cpp and forward-declare RaidTargetIcon."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBotAI public header keeps PlayerAI, Group and ObjectAccessor implementation dependencies local; RaidTargetIcon remains forward-declared."
for listener in ThreatReservationTerminalListener HealReservationTerminalListener ControlReservationTerminalListener; do
    if grep -Fq "#include \"Engine/${listener}.h\"" "$partybot_ai_header" ||
       ! grep -Fq "#include \"Engine/${listener}.h\"" "$partybot_ai_source" ||
       ! grep -Fq "${listener}::OnCoreSpellTerminal(" "$partybot_engine_source"; then
        echo "::error::Concrete reservation listeners must be included by implementation files, not PartyBotAI.h."
        exit 1
    fi
done
if ! grep -Fq '#include "HealReservationTerminalListener.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "ControlReservationTerminalListener.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "ThreatReservationTerminalListener.h"' "$partybot_engine_source"; then
    echo "::error::PartyBotEngine.cpp must own complete listener implementations."
    exit 1
fi
echo "[CoreBoundary] PASS: reservation listener and PartyBotAI public headers no longer include PartyCoordinator.h; legacy simulator callbacks remain in Engine implementation."

# CoreCombatSimulator is a separate implementation consumer of all three
# reservation listener concrete types; PartyBotAI.h intentionally only
# forward-declares them, so the simulator must include what it constructs.
core_combat_simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
for listener in HealReservationTerminalListener ControlReservationTerminalListener ThreatReservationTerminalListener; do
    if ! grep -Fq "#include \"PlayerBots/Engine/${listener}.h\"" "$core_combat_simulator_source"; then
        echo "::error::CoreCombatSimulator must explicitly include the concrete listener type it constructs: ${listener}."
        exit 1
    fi
done
echo "[CoreBoundary] PASS: CoreCombatSimulator explicitly includes each concrete reservation listener it constructs."


# Character login remains an account-addressed async bridge. The callback
# must resolve the live Session only after query completion, release the holder
# if the Session disappeared, and keep Bot identity/policy outside this Core path.
character_login_callback_block="$(sed -n '/void HandlePlayerLoginCallback(/,/^    }/p' "$character_handler_source")"
login_player_submit_block="$(sed -n '/^bool WorldSession::LoginPlayer(/,/^}/p' "$character_handler_source")"
if grep -nE 'PlayerBot(Mgr|AI|Entry)|sPlayerBotMgr|IsSavingAllowed|IsBot[[:space:]]*\(|GetBot[[:space:]]*\(|SetBot[[:space:]]*\(' "$character_handler_source" ||
   ! grep -Fq 'sWorld.FindSession(((LoginQueryHolder*)holder)->GetAccountId())' <<<"$character_login_callback_block" ||
   ! grep -Fq 'delete holder;' <<<"$character_login_callback_block" ||
   ! grep -Fq 'session->HandlePlayerLogin((LoginQueryHolder*)holder);' <<<"$character_login_callback_block" ||
   ! grep -Fq 'if (!holder->Initialize())' <<<"$login_player_submit_block" ||
   ! grep -Fq 'return false;' <<<"$login_player_submit_block" ||
   ! grep -Fq 'if (!CharacterDatabase.DelayQueryHolderUnsafe(&chrHandler, &CharacterHandler::HandlePlayerLoginCallback, holder))' <<<"$login_player_submit_block" ||
   ! grep -Fq 'm_playerLoading = false;' <<<"$login_player_submit_block" ||
   ! grep -Fq 'return true;' <<<"$login_player_submit_block" ||
   ! grep -Fq 'if (!CanSavePlayerData())' "$character_handler_source" ||
   ! grep -Fq 'CanLoadCharacterForSession(guid.GetCounter(), dbAccountId)' "$ROOT/src/game/Objects/Player.cpp"; then
    echo "::error::Character login must retain account-addressed async Session reacquisition, holder cleanup, explicit LoginPlayer queue success/failure, and neutral Session save/account capabilities without Bot identity."
    exit 1
fi
echo "[CoreBoundary] PASS: Character login async handoff and neutral Session save/account capability boundaries remain Bot-identity-free."

# Character enumeration follows the same account-addressed async lifetime rule:
# queue only the scalar account ID, reacquire the live Session in the callback,
# and move the unique result only when that Session still exists.
character_enum_callback_block="$(sed -n '/void HandleCharEnumCallback(/,/^    }/p' "$character_handler_source")"
character_enum_submit_block="$(sed -n '/^void WorldSession::HandleCharEnumOpcode(/,/^}/p' "$character_handler_source")"
character_enum_no_session_guard="$(sed -n '/^        if (!session)$/,/^        }$/p' <<<"$character_enum_callback_block" | tr '\n' '|')"
character_enum_no_session_line="$(grep -nF 'if (!session)' <<<"$character_enum_callback_block" | head -1 | cut -d: -f1)"
character_enum_forward_line="$(grep -nF 'session->HandleCharEnum(std::move(result));' <<<"$character_enum_callback_block" | head -1 | cut -d: -f1)"
if ! grep -Fq 'void HandleCharEnumCallback(std::unique_ptr<QueryResult> result, uint32 account)' <<<"$character_enum_callback_block" ||
   ! grep -Fq 'WorldSession* session = sWorld.FindSession(account);' <<<"$character_enum_callback_block" ||
   [[ "$character_enum_no_session_guard" != '        if (!session)|        {|            return;|        }|' || -z "$character_enum_no_session_line" || -z "$character_enum_forward_line" ]] ||
   (( character_enum_no_session_line >= character_enum_forward_line )) ||
   grep -Eq 'WorldSession[[:space:]]*\*|\[this\]' <<<"$character_enum_submit_block" ||
   grep -Fq 'sWorld.FindSession(account)' <<<"$character_enum_submit_block" ||
   ! grep -Fq 'std::move(result)' <<<"$character_enum_callback_block"; then
    echo "::error::Character Enum must queue only an account scalar, reacquire Session after the async query, require the exact missing-Session early-return branch, and move the unique result only to the live Session."
    exit 1
fi
echo "[CoreBoundary] PASS: Character Enum uses account-addressed async Session reacquisition and unique-result handoff without retaining a Session across the query wait."


# Coordinator terminal-dispatch declarations are consumed only by the Engine
# implementation, not by the public PartyBotEngine interface. Keep the header
# dependency local to its implementation translation unit.
partybot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
if grep -Fq '#include "PartyCoordinatorTerminalDispatch.h"' "$partybot_engine_header" ||
   ! grep -Fq '#include "PartyCoordinatorTerminalDispatch.h"' "$partybot_engine_source" ||
   ! grep -Fq 'void ReleasePartyCoordinatorThreatActionOnTerminal(' "$partybot_engine_source" ||
   ! grep -Fq 'void ReleasePartyCoordinatorHealReservationOnTerminal(' "$partybot_engine_source" ||
   ! grep -Fq 'void ReleasePartyCoordinatorControlReservationsOnTerminal(' "$partybot_engine_source"; then
    echo "::error::Coordinator terminal-dispatch declarations must remain implementation-local to PartyBotEngine.cpp."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBotEngine public header no longer imports implementation-only Coordinator terminal-dispatch declarations."

 
# The Engine public interface only declares these types; concrete consumers own
# their complete definitions. Keep include ownership explicit and checkable.
partybot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_ai_header="$ROOT/src/game/PlayerBots/PartyBotAI.h"
partybot_ai_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
lease_simulator_access="$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorLeaseSimulatorAccess.h"
if grep -Fq '#include "PartyCoordinatorEncounterView.h"' "$partybot_engine_header" ||
   grep -Fq '#include "PartyCoordinatorLease.h"' "$partybot_engine_header" ||
   ! grep -Fq 'struct PartyCoordinatorEncounterView;' "$partybot_engine_header" ||
   ! grep -Fq 'class PartyCoordinatorLease;' "$partybot_engine_header" ||
   ! grep -Fq '#include "PartyCoordinatorEncounterView.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "PartyCoordinatorLease.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "Engine/PartyCoordinatorLease.h"' "$partybot_ai_header" ||
   ! grep -Fq '#include "Engine/PartyCoordinatorEncounterView.h"' "$partybot_ai_source" ||
   ! grep -Fq '#include "Engine/PartyCoordinatorLease.h"' "$partybot_ai_source" ||
   ! grep -Fq '#include "PartyCoordinatorEncounterView.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "PartyCoordinatorLease.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "PartyCoordinatorLease.h"' "$lease_simulator_access"; then
    echo "::error::PartyBotEngine must forward-declare the encounter view and lease; concrete consumers must explicitly include their definitions."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBotEngine forward-declares detached encounter view and lease; Host, Engine implementation, tests and simulator accessor own complete-type includes."


# Strategy and Multiplier are opaque registrations in the public Engine
# interface. Keep their complete definitions in the Engine implementation and
# in direct consumers that construct or derive from these types.
partybot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
core_combat_simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
shadow_strategy_source="$ROOT/src/game/PlayerBots/Engine/ShadowStrategies.cpp"
production_strategy_source="$ROOT/src/game/PlayerBots/Engine/ProductionStrategies.cpp"
if grep -Fq '#include "Multiplier.h"' "$partybot_engine_header" ||
   grep -Fq '#include "Strategy.h"' "$partybot_engine_header" ||
   ! grep -Fq 'class Multiplier;' "$partybot_engine_header" ||
   ! grep -Fq 'class Strategy;' "$partybot_engine_header" ||
   ! grep -Fq '#include "Multiplier.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "Strategy.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "Multiplier.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "Strategy.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "PlayerBots/Engine/Strategy.h"' "$core_combat_simulator_source" ||
   ! grep -Fq '#include "PlayerBots/Engine/Trigger.h"' "$core_combat_simulator_source" ||
   ! grep -Fq '#include "Strategy.h"' "$shadow_strategy_source" ||
   ! grep -Fq '#include "Trigger.h"' "$shadow_strategy_source" ||
   ! grep -Fq '#include "Strategy.h"' "$production_strategy_source" ||
   ! grep -Fq '#include "Trigger.h"' "$production_strategy_source"; then
    echo "::error::PartyBotEngine must forward-declare Strategy/Multiplier; each implementation consumer must directly include the complete Strategy and Trigger types it uses."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBotEngine public header keeps Strategy and Multiplier opaque; Engine, tests and all concrete Strategy/Trigger consumers own required definitions."


# The Engine interface stores ItemUseTerminalListener behind shared_ptr only.
# ActionContinuationQueue consumes the detached terminal event value, not the
# listener interface; only implementation/tests own the concrete listener type.
partybot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
action_continuation_queue="$ROOT/src/game/PlayerBots/Engine/ActionContinuationQueue.h"
if grep -Fq '#include "ItemUseTerminalListener.h"' "$partybot_engine_header" ||
   ! grep -Fq 'class ItemUseTerminalListener;' "$partybot_engine_header" ||
   ! grep -Fq '#include "ItemUseTerminalListener.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "ItemUseTerminalListener.h"' "$partybot_engine_tests" ||
   grep -Fq '#include "ItemUseTerminalListener.h"' "$action_continuation_queue" ||
   ! grep -Fq '#include "ItemUseAggregate.h"' "$action_continuation_queue"; then
    echo "::error::ItemUseTerminalListener must remain opaque in PartyBotEngine.h and out of ActionContinuationQueue; direct consumers own its definition and the queue owns ItemUseAggregate."
    exit 1
fi
echo "[CoreBoundary] PASS: ItemUse terminal listener interface is implementation/test-local; ActionContinuationQueue depends only on the aggregate event contract."


# Engine policy and continuation queues consume detached terminal/result event
# values. Listener interfaces are registration/dispatch dependencies only.
partybot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
core_combat_simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
action_continuation_queue="$ROOT/src/game/PlayerBots/Engine/ActionContinuationQueue.h"
action_result_listener="$ROOT/src/game/PlayerBots/Engine/ActionResultListener.h"
core_spell_listener="$ROOT/src/game/PlayerBots/Engine/CoreSpellTerminalListener.h"
point_movement_listener="$ROOT/src/game/PlayerBots/Engine/PointMovementTerminalListener.h"
if grep -Fq '#include "ActionResultListener.h"' "$partybot_engine_header" ||
   grep -Fq '#include "CoreSpellTerminalListener.h"' "$partybot_engine_header" ||
   grep -Fq '#include "PointMovementTerminalListener.h"' "$partybot_engine_header" ||
   ! grep -Fq '#include "ActionResultEvent.h"' "$partybot_engine_header" ||
   ! grep -Fq '#include "CoreSpellTerminalEvent.h"' "$partybot_engine_header" ||
   ! grep -Fq '#include "PointMovementTerminalEvent.h"' "$partybot_engine_header" ||
   ! grep -Fq 'class ActionResultListener;' "$partybot_engine_header" ||
   ! grep -Fq 'class CoreSpellTerminalListener;' "$partybot_engine_header" ||
   ! grep -Fq 'class PointMovementTerminalListener;' "$partybot_engine_header" ||
   grep -Fq '#include "ActionResultListener.h"' "$action_continuation_queue" ||
   grep -Fq '#include "CoreSpellTerminalListener.h"' "$action_continuation_queue" ||
   grep -Fq '#include "PointMovementTerminalListener.h"' "$action_continuation_queue" ||
   ! grep -Fq '#include "ActionResultEvent.h"' "$action_continuation_queue" ||
   ! grep -Fq '#include "CoreSpellTerminalEvent.h"' "$action_continuation_queue" ||
   ! grep -Fq '#include "PointMovementTerminalEvent.h"' "$action_continuation_queue" ||
   ! grep -Fq '#include "PlayerBots/Engine/ItemUseTerminalListener.h"' "$core_combat_simulator_source" ||
   ! grep -Fq '#include "ActionResultListener.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "CoreSpellTerminalListener.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "PointMovementTerminalListener.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "ActionResultListener.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "CoreSpellTerminalListener.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "PointMovementTerminalListener.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "PlayerBots/Engine/CoreSpellTerminalListener.h"' "$core_combat_simulator_source" ||
   ! grep -Fq '#include "PlayerBots/Engine/PointMovementTerminalListener.h"' "$core_combat_simulator_source" ||
   ! grep -Fq '#include "ActionResultEvent.h"' "$action_result_listener" ||
   grep -Fq '#include "DecisionContext.h"' "$action_result_listener" ||
   ! grep -Fq 'struct DecisionContext;' "$action_result_listener" ||
   ! grep -Fq '#include "CoreSpellTerminalEvent.h"' "$core_spell_listener" ||
   ! grep -Fq '#include "PointMovementTerminalEvent.h"' "$point_movement_listener"; then
    echo "::error::Event DTOs must be independent from listener interfaces; public Engine and continuation headers consume only DTOs, with listener definitions included by direct implementers."
    exit 1
fi
echo "[CoreBoundary] PASS: ActionResult/CoreSpell/PointMovement event DTOs are decoupled from listener interfaces and DecisionContext implementation dependencies."

# ActionContinuation itself consumes prerequisite status/value types only. Keep
# listener interfaces out of this lower-level cross-tick contract as well.
action_continuation_header="$ROOT/src/game/PlayerBots/Engine/ActionContinuation.h"
if grep -Fq '#include "ActionResultListener.h"' "$action_continuation_header" ||
   grep -Fq '#include "CoreSpellTerminalListener.h"' "$action_continuation_header" ||
   grep -Fq '#include "PointMovementTerminalListener.h"' "$action_continuation_header" ||
   grep -Fq '#include "ItemUseTerminalListener.h"' "$action_continuation_header" ||
   ! grep -Fq '#include "CoreSpellTerminalEvent.h"' "$action_continuation_header" ||
   ! grep -Fq '#include "PointMovementTerminalEvent.h"' "$action_continuation_header" ||
   ! grep -Fq '#include "ItemUseAggregate.h"' "$action_continuation_header"; then
    echo "::error::ActionContinuation.h must depend on detached terminal/value contracts, not listener interfaces."
    exit 1
fi
echo "[CoreBoundary] PASS: ActionContinuation prerequisite contract depends only on terminal event/value types, not listener interfaces."


# Action is opaque in the public Engine interface. Only implementation,
# derivation and simulator consumers own its full virtual contract.
partybot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
shadow_strategy_source="$ROOT/src/game/PlayerBots/Engine/ShadowStrategies.cpp"
production_strategy_source="$ROOT/src/game/PlayerBots/Engine/ProductionStrategies.cpp"
core_command_action="$ROOT/src/game/PlayerBots/Engine/CoreCommandAction.h"
core_combat_simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if grep -Fq '#include "Action.h"' "$partybot_engine_header" ||
   ! grep -Fq '#include "DecisionTypes.h"' "$partybot_engine_header" ||
   ! grep -Fq 'class Action;' "$partybot_engine_header" ||
   ! grep -Fq '#include "Action.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "Action.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "Action.h"' "$shadow_strategy_source" ||
   ! grep -Fq '#include "Action.h"' "$production_strategy_source" ||
   ! grep -Fq '#include "Action.h"' "$core_command_action" ||
   ! grep -Fq '#include "PlayerBots/Engine/Action.h"' "$core_combat_simulator_source"; then
    echo "::error::PartyBotEngine.h must forward-declare Action; direct implementation, derived-action, test and simulator consumers must own Action.h."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBotEngine public header keeps Action opaque; concrete Action consumers own Action.h."

# The base Action contract does not queue continuations. Keep the prerequisite/
# sink contract owned by the Engine queue boundary rather than Action.h.
action_header="$ROOT/src/game/PlayerBots/Engine/Action.h"
if grep -Fq '#include "ActionContinuation.h"' "$action_header"; then
    echo "::error::Action.h must not import ActionContinuation.h; the base Action contract is independent from continuation queueing."
    exit 1
fi
echo "[CoreBoundary] PASS: Action base contract does not import continuation queue types."

# The Action base API mentions DecisionContext only by reference. Keep its
# complete Core/party snapshot context out of the public header.
action_header_test="$ROOT/src/game/PlayerBots/Engine/tests/ActionHeaderBoundaryTests.cpp"
action_source="$ROOT/src/game/PlayerBots/Engine/Action.cpp"
game_cmake="$ROOT/src/game/CMakeLists.txt"
engine_test_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
if grep -Fq '#include "DecisionContext.h"' "$action_header" ||
   ! grep -Fq 'struct DecisionContext;' "$action_header" ||
   ! grep -Fq '#include <string>' "$action_header" ||
   ! grep -Fq '#include <cstdint>' "$action_header" ||
   ! grep -Fq '#include "Action.h"' "$action_source" ||
   ! grep -Fq '#include "DecisionContext.h"' "$action_source" ||
   ! grep -Fq 'Action::EstimateThreatImpact' "$action_source" ||
   ! grep -Fq 'PlayerBots/Engine/Action.cpp' "$game_cmake" ||
   ! grep -Fq 'ActionHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "Action.h"' "$action_header_test"; then
    echo "::error::Action.h must forward-declare DecisionContext; only Action.cpp may own the complete context dependency, and the standalone header test must remain wired."
    exit 1
fi
echo "[CoreBoundary] PASS: Action public header forward-declares DecisionContext; the out-of-line default owns the complete context."

# Complete DecisionContext is owned by files that read its fields. The
# Engine public header needs only the forward declaration.
engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
command_action="$ROOT/src/game/PlayerBots/Engine/CoreCommandAction.h"
shadow_source="$ROOT/src/game/PlayerBots/Engine/ShadowStrategies.cpp"
engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
if ! grep -Fq 'struct DecisionContext;' "$engine_header" ||
   ! grep -Fq '#include "DecisionContext.h"' "$engine_source" ||
   ! grep -Fq '#include "DecisionContext.h"' "$command_action" ||
   ! grep -Fq '#include "DecisionContext.h"' "$shadow_source" ||
   ! grep -Fq '#include "DecisionContext.h"' "$engine_tests"; then
    echo "::error::Full DecisionContext ownership must be explicit in the Engine implementation, CoreCommandAction, ShadowStrategies and unit tests; the public Engine header must forward-declare it."
    exit 1
fi
echo "[CoreBoundary] PASS: DecisionContext is forward-declared in the public Engine header and included by complete-type consumers."

# CoreCommandRuntime identity arguments are all const-reference contracts.
# Keep their declarations local instead of importing DecisionContext.h.
command_runtime="$ROOT/src/game/PlayerBots/Engine/CoreCommandRuntime.h"
runtime_header_test="$ROOT/src/game/PlayerBots/Engine/tests/CoreCommandRuntimeHeaderBoundaryTests.cpp"
for identity in CoreCommandActorIdentity CoreCommandCastIdentity CoreCommandGroupActorIdentity CoreCommandCrowdControlIdentity CoreCommandWarriorTauntIdentity CoreCommandResurrectionIdentity CoreCommandGroupMemberIdentity CoreCommandGroupResurrectionIdentity CoreCommandPointMovementIdentity CoreCommandMovePointIdentity CoreCommandMovementIdentity CoreCommandDirectDamageIdentity CoreCommandDirectDamageEstimateIdentity CoreCommandDirectDamageStartIdentity CoreCommandDirectHealIdentity CoreCommandDirectHealStartIdentity CoreCommandDirectHealThreatEstimateIdentity; do
    if ! grep -Fq "struct $identity;" "$command_runtime"; then
        echo "::error::CoreCommandRuntime.h must forward-declare $identity because it is used only through detached reference parameters."
        exit 1
    fi
done
if grep -Fq '#include "DecisionContext.h"' "$command_runtime" || ! grep -Fq '#include "CoreCommandRuntime.h"' "$runtime_header_test" || ! grep -Fq 'CoreCommandRuntimeHeaderBoundaryTests.cpp' "$engine_test_runner"; then
    echo "::error::CoreCommandRuntime header must remain independently includable without DecisionContext."
    exit 1
fi
echo "[CoreBoundary] PASS: CoreCommandRuntime declares its detached identity references without importing DecisionContext."


# Trigger and Multiplier mention DecisionContext only through references. Strategy
# retains Trigger behind shared_ptr, so these interfaces must not force the
# complete context or Trigger definitions into unrelated consumers.
trigger_header="$ROOT/src/game/PlayerBots/Engine/Trigger.h"
multiplier_header="$ROOT/src/game/PlayerBots/Engine/Multiplier.h"
strategy_header="$ROOT/src/game/PlayerBots/Engine/Strategy.h"
trigger_multiplier_header_test="$ROOT/src/game/PlayerBots/Engine/tests/TriggerMultiplierHeaderBoundaryTests.cpp"
engine_test_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
core_combat_simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
shadow_strategy_source="$ROOT/src/game/PlayerBots/Engine/ShadowStrategies.cpp"
production_strategy_source="$ROOT/src/game/PlayerBots/Engine/ProductionStrategies.cpp"
if grep -Fq '#include "DecisionContext.h"' "$trigger_header" ||
   grep -Fq '#include "DecisionContext.h"' "$multiplier_header" ||
   ! grep -Fq '#include "DecisionTypes.h"' "$trigger_header" ||
   ! grep -Fq '#include "DecisionTypes.h"' "$multiplier_header" ||
   ! grep -Fq 'struct DecisionContext;' "$trigger_header" ||
   ! grep -Fq 'struct DecisionContext;' "$multiplier_header" ||
   ! grep -Fq '#include <cstdint>' "$trigger_header" ||
   ! grep -Fq '#include <string>' "$trigger_header" ||
   ! grep -Fq '#include <vector>' "$trigger_header" ||
   ! grep -Fq '#include <string>' "$multiplier_header" ||
   grep -Fq '#include "Trigger.h"' "$strategy_header" ||
   ! grep -Fq 'class Trigger;' "$strategy_header" ||
   ! grep -Fq '#include <memory>' "$strategy_header" ||
   ! grep -Fq '#include <string>' "$strategy_header" ||
   ! grep -Fq '#include <utility>' "$strategy_header" ||
   ! grep -Fq '#include <vector>' "$strategy_header" ||
   grep -Fq '#include "DecisionContext.h"' "$trigger_multiplier_header_test" ||
   ! grep -Fq '#include "Trigger.h"' "$trigger_multiplier_header_test" ||
   ! grep -Fq '#include "Multiplier.h"' "$trigger_multiplier_header_test" ||
   ! grep -Fq '#include "Strategy.h"' "$trigger_multiplier_header_test" ||
   ! grep -Fq 'TriggerMultiplierHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "Trigger.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "Trigger.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "PlayerBots/Engine/Trigger.h"' "$core_combat_simulator_source" ||
   ! grep -Fq '#include "Trigger.h"' "$shadow_strategy_source" ||
   ! grep -Fq '#include "Trigger.h"' "$production_strategy_source"; then
    echo "::error::Trigger/Multiplier must forward-declare DecisionContext, Strategy must forward-declare Trigger, and concrete consumers plus the standalone boundary test must own their direct dependencies."
    exit 1
fi
for trigger_file in \
    "$ROOT/src/game/PlayerBots/Engine/AutoResurrectSelfTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/DpsAssistTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/FollowPartyLeaderTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/ResurrectGroupMemberTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/StopFollowingUnsafeTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/TankAggroRecoveryTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/TankLastStandTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/TankShieldBlockTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/TankShieldWallTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/TankTauntTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/TankThreatTrigger.h"; do
    if ! grep -Fq '#include "DecisionContext.h"' "$trigger_file"; then
        echo "::error::Concrete Trigger header must directly include DecisionContext.h because its inline policy consumes context fields: $trigger_file"
        exit 1
    fi
done
echo "[CoreBoundary] PASS: Trigger/Multiplier interfaces are DecisionContext-opaque; Strategy is Trigger-opaque; context-reading Trigger implementations own the complete context."


# Value<T> is an interface-only contract: it accepts DecisionContext by
# reference. CachedValue is a separate template implementation that reads the
# complete context and the cache; keep that dependency out of Value.h.
value_header="$ROOT/src/game/PlayerBots/Engine/Value.h"
cached_value_header="$ROOT/src/game/PlayerBots/Engine/CachedValue.h"
value_header_test="$ROOT/src/game/PlayerBots/Engine/tests/ValueHeaderBoundaryTests.cpp"
engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
engine_test_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
if grep -Fq '#include "DecisionContext.h"' "$value_header" ||
   grep -Fq '#include "ValueCache.h"' "$value_header" ||
   ! grep -Fq 'struct DecisionContext;' "$value_header" ||
   ! grep -Fq 'virtual T Get(DecisionContext const& context) const = 0;' "$value_header" ||
   grep -Fq '#include "DecisionContext.h"' "$value_header_test" ||
   ! grep -Fq '#include "Value.h"' "$value_header_test" ||
   ! grep -Fq '#include "CachedValue.h"' "$engine_tests" ||
   ! grep -Fq '#include "ValueCache.h"' "$engine_tests" ||
   ! grep -Fq 'ValueHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "DecisionContext.h"' "$cached_value_header" ||
   ! grep -Fq '#include "Value.h"' "$cached_value_header" ||
   ! grep -Fq '#include "ValueCache.h"' "$cached_value_header" ||
   ! grep -Fq '#include <cstdint>' "$cached_value_header" ||
   ! grep -Fq '#include <functional>' "$cached_value_header" ||
   ! grep -Fq '#include <string>' "$cached_value_header" ||
   ! grep -Fq '#include <utility>' "$cached_value_header" ||
   ! grep -Fq 'class CachedValue final : public Value<T>' "$cached_value_header"; then
    echo "::error::Value<T> must remain a DecisionContext-opaque interface; CachedValue must own the complete context/cache dependencies and test wiring."
    exit 1
fi
echo "[CoreBoundary] PASS: Value<T> is context-opaque; CachedValue owns its complete policy/cache implementation dependencies."


# The command-access adapter is a narrow interface. It owns detached scalar
# aliases and forward declarations; Core Coordinator and snapshot implementations
# belong to implementation/test consumers.
command_access_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorCommandAccess.h"
command_access_header_test="$ROOT/src/game/PlayerBots/Engine/tests/PartyCoordinatorCommandAccessHeaderBoundaryTests.cpp"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
engine_test_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
if grep -Fq '#include "PartyCoordinator.h"' "$command_access_header" ||
   grep -Fq '#include "PartySnapshot.h"' "$command_access_header" ||
   grep -Fq '#include "HostileOwnership.h"' "$command_access_header" ||
   ! grep -Fq '#include "DecisionTypes.h"' "$command_access_header" ||
   ! grep -Fq 'class PartyCoordinator;' "$command_access_header" ||
   ! grep -Fq 'struct Reservation;' "$command_access_header" ||
   ! grep -Fq 'struct ThreatReservation;' "$command_access_header" ||
   ! grep -Fq 'struct PartySnapshot;' "$command_access_header" ||
   ! grep -Fq 'struct HostileOwnershipLease;' "$command_access_header" ||
   ! grep -Fq 'enum class HostileAssignmentKind : std::uint8_t;' "$command_access_header" ||
   ! grep -Fq 'enum class EncounterTraceEventClass : std::uint8_t;' "$command_access_header" ||
   ! grep -Fq 'enum class EncounterTraceAdmission : std::uint8_t;' "$command_access_header" ||
   grep -Eq '#include "(PartyCoordinator|PartySnapshot|HostileOwnership)\.h"' "$command_access_header_test" ||
   ! grep -Fq '#include "PartyCoordinatorCommandAccess.h"' "$command_access_header_test" ||
   ! grep -Fq 'PartyCoordinatorCommandAccessHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "PartyCoordinator.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "PartyCoordinatorCommandAccess.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "PartyCoordinator.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "PartyCoordinatorCommandAccess.h"' "$partybot_engine_tests"; then
    echo "::error::PartyCoordinatorCommandAccess must expose only forward-declared Coordinator/snapshot/lease contracts, while implementation and test consumers own complete definitions."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyCoordinatorCommandAccess is detached from the full PartyCoordinator implementation header."


# DecisionTrace exposes only reference-based context/snapshot/event APIs. Its
# public header must own the detached trace contracts, not the full context.
decision_context_header="$ROOT/src/game/PlayerBots/Engine/DecisionContext.h"
decision_trace_events_header="$ROOT/src/game/PlayerBots/Engine/DecisionTraceEvents.h"
decision_trace_header="$ROOT/src/game/PlayerBots/Engine/DecisionTrace.h"
decision_trace_source="$ROOT/src/game/PlayerBots/Engine/DecisionTrace.cpp"
decision_trace_header_test="$ROOT/src/game/PlayerBots/Engine/tests/DecisionTraceHeaderBoundaryTests.cpp"
engine_test_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
partybot_ai_header="$ROOT/src/game/PlayerBots/PartyBotAI.h"
if grep -Fq '#include "Engine/DecisionContext.h"' "$decision_trace_header" ||
   ! grep -Fq '#include "DecisionTraceEvents.h"' "$decision_trace_header" ||
   ! grep -Fq 'struct DecisionContext;' "$decision_trace_header" ||
   ! grep -Fq 'struct PartySnapshot;' "$decision_trace_header" ||
   ! grep -Fq 'struct EncounterHeartbeat;' "$decision_trace_header" ||
   ! grep -Fq 'class DecisionTrace : public ReservationTraceSink' "$decision_trace_header" ||
   ! grep -Fq '#include "DecisionTraceEvents.h"' "$decision_context_header" ||
   grep -Eq '^enum class ReservationTraceStage|^enum class EngineActionTraceStage|^struct EngineActionTraceEvent|^struct ReservationTraceEvent|^class EngineActionObserver|^class ReservationTraceSink' "$decision_context_header" ||
   ! grep -Fq 'struct ReservationTraceEvent' "$decision_trace_events_header" ||
   ! grep -Fq 'struct EngineActionTraceEvent' "$decision_trace_events_header" ||
   ! grep -Fq 'class ReservationTraceSink' "$decision_trace_events_header" ||
   ! grep -Fq '#include "Engine/DecisionContext.h"' "$decision_trace_source" ||
   grep -Fq 'Engine/DecisionContext.h' "$decision_trace_header_test" ||
   ! grep -Fq '#include "DecisionTrace.h"' "$decision_trace_header_test" ||
   ! grep -Fq 'DecisionTraceHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "Engine/DecisionTrace.h"' "$partybot_ai_header"; then
    echo "::error::DecisionTrace must depend on detached trace contracts and forward declarations; only implementation code may include the complete DecisionContext."
    exit 1
fi
echo "[CoreBoundary] PASS: DecisionTrace public header is independent of the complete DecisionContext."


# F62b's disposable Core Taunt hostile must not inherit a randomized template
# level: Taunt is resistible, while this fixture is intended to verify Engine
# dispatch, Core effect and threat cleanup rather than random hit chance.
core_combat_simulator="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if ! grep -Fq 'hostile.creature->SetLevel(1u);' "$core_combat_simulator" ||
   ! grep -Fq 'hostileLevelPinned = hostile.creature->GetLevel() == 1u;' "$core_combat_simulator" ||
   ! grep -Fq 'hostileLevelPinned=%u hostileLevel=%u' "$core_combat_simulator" ||
   ! grep -Fq 'permanentThreatRetained && hostileLevelPinned && cleaned' "$core_combat_simulator"; then
    echo "::error::F62b must pin the disposable hostile level and assert/log that deterministic test fixture state."
    exit 1
fi
echo "[CoreBoundary] PASS: F62b simulator Taunt fixture pins its hostile level to remove random level-based resist variance."

# PartyBotAI publicly implements EngineActionObserver and exposes
# EngineActionTraceEvent in its override. Keep both direct interface and
# event-contract ownership explicit instead of relying on DecisionTrace.h.
if ! grep -Fq '#include "Engine/DecisionTraceEvents.h"' "$ROOT/src/game/PlayerBots/PartyBotAI.h" ||
   ! grep -Fq '#include "Engine/DecisionTrace.h"' "$ROOT/src/game/PlayerBots/PartyBotAI.h"; then
    echo "::error::PartyBotAI must directly include both its trace event contract and DecisionTrace interface."
    exit 1
fi

# DecisionContext stores only the opaque command adapter and accepts the
# concrete PartyCoordinator by reference. Keep Coordinator implementation
# details inside the Engine implementation translation unit.
decision_context_header="$ROOT/src/game/PlayerBots/Engine/DecisionContext.h"
decision_context_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
decision_context_header_test="$ROOT/src/game/PlayerBots/Engine/tests/DecisionContextHeaderBoundaryTests.cpp"
if grep -Fq '#include "PartyCoordinator.h"' "$decision_context_header" ||
   ! grep -Fq 'class PartyCoordinator;' "$decision_context_header" ||
   ! grep -Fq 'PartyCoordinatorEncounterView CaptureDecisionContextEncounterView(' "$decision_context_header" ||
   ! grep -Fq 'PartyCoordinatorShardIdentity MakeLegacyDecisionContextShardIdentity(' "$decision_context_header" ||
   ! grep -Fq '#include "PartyCoordinator.h"' "$decision_context_source" ||
   ! grep -Fq 'PartyCoordinatorEncounterView CaptureDecisionContextEncounterView(' "$decision_context_source" ||
   ! grep -Fq 'PartyCoordinatorShardIdentity MakeLegacyDecisionContextShardIdentity(' "$decision_context_source" ||
   ! grep -Fq 'DecisionContextHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "DecisionContext.h"' "$decision_context_header_test" ||
   grep -Fq 'PartyCoordinator.h' "$decision_context_header_test"; then
    echo "::error::DecisionContext must keep PartyCoordinator opaque in its public header, with helper implementations owned by the Engine implementation and a standalone header test."
    exit 1
fi
echo "[CoreBoundary] PASS: DecisionContext public header no longer imports the full PartyCoordinator implementation."

# Encounter lifecycle/trace records are detached DTO contracts shared by the
# Coordinator implementation and its observers. Keep them out of the monolithic
# Coordinator header so consumers can own the values without importing policy.
coordinator_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinator.h"
coordinator_event_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorEncounterEvents.h"
coordinator_event_test="$ROOT/src/game/PlayerBots/Engine/tests/PartyCoordinatorEncounterEventsHeaderBoundaryTests.cpp"
partybot_ai_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
if ! grep -Fq '#include "PartyCoordinatorEncounterEvents.h"' "$coordinator_header" ||
   grep -Eq '^enum class EncounterTransitionKind|^struct PartyMemberStateChange|^struct EncounterHeartbeat|^enum class EncounterTraceEventClass|^enum class EncounterTraceAdmission|^struct EncounterTransition' "$coordinator_header" ||
   ! grep -Fq 'enum class EncounterTransitionKind' "$coordinator_event_header" ||
   ! grep -Fq 'struct PartyMemberStateChange' "$coordinator_event_header" ||
   ! grep -Fq 'struct EncounterHeartbeat' "$coordinator_event_header" ||
   ! grep -Fq 'enum class EncounterTraceEventClass' "$coordinator_event_header" ||
   ! grep -Fq 'enum class EncounterTraceAdmission' "$coordinator_event_header" ||
   ! grep -Fq 'struct EncounterTransition' "$coordinator_event_header" ||
   grep -Fq '#include "PartyCoordinator.h"' "$coordinator_event_header" ||
   ! grep -Fq '#include "Engine/PartyCoordinatorEncounterEvents.h"' "$partybot_ai_source" ||
   ! grep -Fq 'PartyCoordinatorEncounterEventsHeaderBoundaryTests.cpp' "$engine_test_runner"; then
    echo "::error::Coordinator encounter/trace DTOs must live in a standalone value header; PartyBotAI must include that contract directly instead of relying on PartyCoordinator.h transitively."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBot encounter/trace consumers own the detached Coordinator event contract."

# Reservation and threat-reservation rows are detached values shared by Engine
# Actions and the Coordinator implementation. Consumers that construct rows
# must import the DTO contract directly rather than inheriting Coordinator.h.
coordinator_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinator.h"
reservation_types_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorReservationTypes.h"
reservation_types_test="$ROOT/src/game/PlayerBots/Engine/tests/PartyCoordinatorReservationTypesHeaderBoundaryTests.cpp"
resurrect_action_header="$ROOT/src/game/PlayerBots/Engine/ResurrectGroupMemberAction.h"
if ! grep -Fq '#include "PartyCoordinatorReservationTypes.h"' "$coordinator_header" ||
   grep -Eq '^struct Reservation|^struct ThreatReservation' "$coordinator_header" ||
   ! grep -Fq 'struct Reservation' "$reservation_types_header" ||
   ! grep -Fq 'struct ThreatReservation' "$reservation_types_header" ||
   grep -Fq '#include "PartyCoordinator.h"' "$reservation_types_header" ||
   ! grep -Fq '#include "PartyCoordinatorReservationTypes.h"' "$resurrect_action_header" ||
   ! grep -Fq 'PartyCoordinatorReservationTypesHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "PartyCoordinatorReservationTypes.h"' "$reservation_types_test" ||
   grep -Fq 'PartyCoordinator.h' "$reservation_types_test"; then
    echo "::error::Reservation DTOs must live in their own value header; Coordinator and action consumers must include that contract explicitly."
    exit 1
fi
echo "[CoreBoundary] PASS: reservation and threat-reservation DTOs are independent of PartyCoordinator.h."

# Assignment-aware Trigger policies read the complete lease and enum values.
# They must import the detached HostileOwnership value contract directly.
dps_assist_trigger="$ROOT/src/game/PlayerBots/Engine/DpsAssistTrigger.h"
tank_threat_trigger="$ROOT/src/game/PlayerBots/Engine/TankThreatTrigger.h"
assignment_trigger_test="$ROOT/src/game/PlayerBots/Engine/tests/HostileAssignmentTriggerHeaderBoundaryTests.cpp"
if ! grep -Fq '#include "HostileOwnership.h"' "$dps_assist_trigger" ||
   ! grep -Fq '#include "HostileOwnership.h"' "$tank_threat_trigger" ||
   ! grep -Fq 'HostileOwnershipLease assignment;' "$dps_assist_trigger" ||
   ! grep -Fq 'HostileOwnershipLease lease;' "$tank_threat_trigger" ||
   ! grep -Fq 'HostileAssignmentKind::SplitAdd' "$dps_assist_trigger" ||
   ! grep -Fq 'HostileAssignmentKind::MainTankPrimary' "$tank_threat_trigger" ||
   ! grep -Fq 'HostileAssignmentTriggerHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "DpsAssistTrigger.h"' "$assignment_trigger_test" ||
   ! grep -Fq '#include "TankThreatTrigger.h"' "$assignment_trigger_test" ||
   grep -Fq '#include "PartyCoordinator.h"' "$assignment_trigger_test"; then
    echo "::error::Assignment-aware triggers must directly own the detached HostileOwnership value contract and compile independently of PartyCoordinator.h."
    exit 1
fi
echo "[CoreBoundary] PASS: DPS/Tank assignment triggers directly include the HostileOwnership value contract."

# PartySnapshotGroupObservation is a detached value view. It needs the
# Group/Raid observation DTOs but not the reducer's algorithm implementation.
snapshot_group_view_header="$ROOT/src/game/PlayerBots/Engine/PartySnapshotGroupObservation.h"
observation_types_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationTypes.h"
observation_reducer_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationReducer.h"
snapshot_group_view_test="$ROOT/src/game/PlayerBots/Engine/tests/PartySnapshotGroupObservationHeaderBoundaryTests.cpp"
if ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$snapshot_group_view_header" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$snapshot_group_view_header" ||
   ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$observation_reducer_header" ||
   grep -Eq '^enum GroupRaidObservationIssue|^struct GroupRaidObservationMember|^struct GroupRaidObservationPartition|^struct GroupRaidObservation|^enum class GroupRaidReductionResult' "$observation_reducer_header" ||
   ! grep -Fq 'enum GroupRaidObservationIssue' "$observation_types_header" ||
   ! grep -Fq 'struct GroupRaidObservationMember' "$observation_types_header" ||
   ! grep -Fq 'struct GroupRaidObservationPartition' "$observation_types_header" ||
   ! grep -Fq 'struct GroupRaidObservation' "$observation_types_header" ||
   ! grep -Fq 'enum class GroupRaidReductionResult' "$observation_types_header" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$observation_types_header" ||
   ! grep -Fq 'PartySnapshotGroupObservationHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "PartySnapshotGroupObservation.h"' "$snapshot_group_view_test" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$snapshot_group_view_test"; then
    echo "::error::PartySnapshotGroupObservation must own detached Group/Raid observation DTOs without importing the reducer algorithm header."
    exit 1
fi
echo "[CoreBoundary] PASS: PartySnapshot Group/Raid view depends on observation DTOs, not the reducer implementation."

# Storage and assignment consumers need the observation value contract, not the
# reducer algorithms. The registry remains the one consumer that owns reduction.
observation_store_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationStore.h"
assignment_authority_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidAssignmentAuthority.h"
observation_registry_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationRegistry.h"
observation_store_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidObservationStoreHeaderBoundaryTests.cpp"
assignment_authority_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidAssignmentAuthorityHeaderBoundaryTests.cpp"
if ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$observation_store_header" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$observation_store_header" ||
   ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$assignment_authority_header" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$assignment_authority_header" ||
   ! grep -Fq '#include "GroupRaidObservationReducer.h"' "$observation_registry_header" ||
   ! grep -Fq 'GroupRaidObservationStoreHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq 'GroupRaidAssignmentAuthorityHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "GroupRaidObservationStore.h"' "$observation_store_test" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$observation_store_test" ||
   ! grep -Fq '#include "GroupRaidAssignmentAuthority.h"' "$assignment_authority_test" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$assignment_authority_test"; then
    echo "::error::Group/Raid storage and assignment consumers must depend directly on observation DTOs while the registry retains the reducer implementation."
    exit 1
fi
echo "[CoreBoundary] PASS: Group/Raid Store and Assignment Authority consume detached observation DTOs; the Registry retains reducer ownership."

# Observation capacity limits are part of the detached value contract, not
# implementation details of the reducer algorithm header.
if ! grep -Fq 'static std::size_t const MaxGroupRaidMembers = 40;' "$observation_types_header" ||
   ! grep -Fq 'static std::size_t const MaxGroupRaidPartitions = 40;' "$observation_types_header" ||
   grep -Eq '^static std::size_t const MaxGroupRaid(Members|Partitions)' "$observation_reducer_header"; then
    echo "::error::Group/Raid observation capacity limits must be owned by the DTO contract, not the reducer implementation."
    exit 1
fi
echo "[CoreBoundary] PASS: Group/Raid observation capacity limits are owned by the detached DTO contract."

# PartySnapshot stores a Group/Raid observation value and must not import reducer
# algorithms merely to obtain its complete DTO definition.
party_snapshot_header="$ROOT/src/game/PlayerBots/Engine/PartySnapshot.h"
party_snapshot_test="$ROOT/src/game/PlayerBots/Engine/tests/PartySnapshotHeaderBoundaryTests.cpp"
if ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$party_snapshot_header" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$party_snapshot_header" ||
   ! grep -Fq 'PartySnapshotHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "PartySnapshot.h"' "$party_snapshot_test" ||
   grep -Fq 'GroupRaidObservationReducer.h' "$party_snapshot_test"; then
    echo "::error::PartySnapshot must own the Group/Raid observation DTO without importing reducer implementation."
    exit 1
fi
echo "[CoreBoundary] PASS: PartySnapshot depends on detached Group/Raid observation DTOs only."

# Candidate Producer consumes AssignmentCandidate/AuthorizedAssignment and the
# observation DTOs. It does not call or store the Group/Raid Authority.
candidate_producer_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidCandidateProducer.h"
candidate_producer_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidCandidateProducerHeaderBoundaryTests.cpp"
candidate_producer_tests_source="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidCandidateProducerTests.cpp"
if ! grep -Fq '#include "GroupRaidAssignmentTypes.h"' "$candidate_producer_header" ||
   ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$candidate_producer_header" ||
   grep -Fq '#include "GroupRaidAssignmentAuthority.h"' "$candidate_producer_header" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$candidate_producer_header" ||
   ! grep -Fq 'GroupRaidCandidateProducerHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "GroupRaidCandidateProducer.h"' "$candidate_producer_test" ||
   grep -Fq 'GroupRaidAssignmentAuthority.h' "$candidate_producer_test" ||
   ! grep -Fq '#include "GroupRaidAssignmentAuthority.h"' "$candidate_producer_tests_source"; then
    echo "::error::Candidate Producer must depend on detached assignment/observation values, not the Assignment Authority implementation."
    exit 1
fi
echo "[CoreBoundary] PASS: Group/Raid Candidate Producer owns value-type dependencies without the Authority."

# Owner Receipt consumes assignment and observation values. Keep both DTO
# dependencies direct and forbid a reducer implementation dependency.
owner_receipt_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidOwnerReceiptEngine.h"
owner_receipt_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidOwnerReceiptEngineHeaderBoundaryTests.cpp"
if ! grep -Fq '#include "GroupRaidAssignmentTypes.h"' "$owner_receipt_header" ||
   ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$owner_receipt_header" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$owner_receipt_header" ||
   ! grep -Fq 'GroupRaidOwnerReceiptEngineHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "GroupRaidOwnerReceiptEngine.h"' "$owner_receipt_test" ||
   grep -Fq 'GroupRaidObservationReducer.h' "$owner_receipt_test"; then
    echo "::error::Owner Receipt must explicitly own assignment and observation DTOs without importing reducer implementation."
    exit 1
fi
echo "[CoreBoundary] PASS: Owner Receipt explicitly owns detached Group/Raid DTO dependencies."

# Assignment value consumers need stable identities and assignment lifecycle
# contracts, not the full Group/Raid roster/Map contract.
group_raid_contract_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidContract.h"
group_raid_identity_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidIdentityTypes.h"
group_raid_assignment_contract="$ROOT/src/game/PlayerBots/Engine/GroupRaidAssignmentContract.h"
group_raid_assignment_types="$ROOT/src/game/PlayerBots/Engine/GroupRaidAssignmentTypes.h"
identity_boundary_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidIdentityTypesHeaderBoundaryTests.cpp"
assignment_contract_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidAssignmentContractHeaderBoundaryTests.cpp"
assignment_types_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidAssignmentTypesHeaderBoundaryTests.cpp"
if ! grep -Fq '#include "GroupRaidIdentityTypes.h"' "$group_raid_contract_header" ||
   ! grep -Fq '#include "GroupRaidAssignmentContract.h"' "$group_raid_contract_header" ||
   grep -Eq '^struct GroupIdentity|^struct MembershipGeneration|^struct ObservationEpoch|^struct EncounterIdentity|^struct AssignmentId|^struct AssignmentGeneration|^struct MemberBindingGeneration' "$group_raid_contract_header" ||
   grep -Eq '^enum class AssignmentState|^enum class AssignmentEventKind|^struct AssignmentRecord|^struct AssignmentEvent|^inline AssignmentApplyResult ApplyAssignmentEvent' "$group_raid_contract_header" ||
   grep -Fq 'case AssignmentEventKind::' "$group_raid_contract_header" ||
   grep -Fq 'AssignmentDeadlineReached' "$group_raid_contract_header" ||
   ! grep -Fq 'struct GroupIdentity' "$group_raid_identity_header" ||
   ! grep -Fq 'struct MemberBindingGeneration' "$group_raid_identity_header" ||
   grep -Fq '#include "GroupRaidContract.h"' "$group_raid_identity_header" ||
   ! grep -Fq 'enum class AssignmentState' "$group_raid_assignment_contract" ||
   ! grep -Fq 'struct AssignmentRecord' "$group_raid_assignment_contract" ||
   ! grep -Fq 'struct AssignmentEvent' "$group_raid_assignment_contract" ||
   ! grep -Fq '#include "GroupRaidIdentityTypes.h"' "$group_raid_assignment_contract" ||
   grep -Fq '#include "GroupRaidContract.h"' "$group_raid_assignment_contract" ||
   ! grep -Fq '#include "GroupRaidAssignmentContract.h"' "$group_raid_assignment_types" ||
   grep -Fq '#include "GroupRaidContract.h"' "$group_raid_assignment_types" ||
   ! grep -Fq 'GroupRaidIdentityTypesHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq 'GroupRaidAssignmentContractHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq 'GroupRaidAssignmentTypesHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "GroupRaidIdentityTypes.h"' "$identity_boundary_test" ||
   grep -Fq 'GroupRaidContract.h' "$identity_boundary_test" ||
   ! grep -Fq '#include "GroupRaidAssignmentContract.h"' "$assignment_contract_test" ||
   grep -Fq 'GroupRaidContract.h' "$assignment_contract_test" ||
   ! grep -Fq '#include "GroupRaidAssignmentTypes.h"' "$assignment_types_test" ||
   grep -Fq 'GroupRaidContract.h' "$assignment_types_test"; then
    echo "::error::Group/Raid identity and assignment lifecycle DTOs must be independently owned and compile without the full GroupRaid contract."
    exit 1
fi
echo "[CoreBoundary] PASS: Group/Raid assignment consumers are decoupled from the full roster/map contract."

# Group/Raid source DTOs, cursor algorithms and compatibility aggregation
# have distinct owners. The reducer must import the algorithm contract directly.
group_raid_source_types="$ROOT/src/game/PlayerBots/Engine/GroupRaidSourceObservationTypes.h"
group_raid_source_algorithms="$ROOT/src/game/PlayerBots/Engine/GroupRaidSourceObservationAlgorithms.h"
group_raid_observation_types="$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationTypes.h"
group_raid_source_types_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidSourceObservationTypesHeaderBoundaryTests.cpp"
group_raid_source_algorithms_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidSourceObservationAlgorithmsHeaderBoundaryTests.cpp"
group_raid_reducer="$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationReducer.h"
group_roster_registry="$ROOT/src/game/PlayerBots/Engine/GroupRosterRegistry.h"
group_roster_registry_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRosterRegistryHeaderBoundaryTests.cpp"
if ! grep -Fq '#include "GroupRaidSourceObservationTypes.h"' "$group_raid_contract_header" ||
   ! grep -Fq '#include "GroupRaidSourceObservationAlgorithms.h"' "$group_raid_contract_header" ||
   ! grep -Fq '#include "GroupRaidAssignmentContract.h"' "$group_raid_contract_header" ||
   ! grep -Fq '#include "GroupRaidSourceObservationTypes.h"' "$group_raid_source_algorithms" ||
   grep -Fq '#include "GroupRaidContract.h"' "$group_raid_source_algorithms" ||
   grep -Fq '#include "GroupRaidAssignmentContract.h"' "$group_raid_source_algorithms" ||
   ! grep -Fq '#include "GroupRaidSourceObservationAlgorithms.h"' "$group_raid_reducer" ||
   ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$group_raid_reducer" ||
   ! grep -Fq '#include "GroupRaidIdentityTypes.h"' "$group_raid_observation_types" ||
   ! grep -Fq '#include "GroupRaidSourceObservationTypes.h"' "$group_raid_observation_types" ||
   grep -Fq '#include "GroupRaidContract.h"' "$group_raid_observation_types" ||
   ! grep -Fq 'struct GroupRosterMember' "$group_raid_source_types" ||
   ! grep -Fq 'struct MapMemberObservation' "$group_raid_source_types" ||
   ! grep -Fq 'struct MapMemberPartitionCursor' "$group_raid_source_types" ||
   grep -Fq 'ApplyGroupRosterObservation(' "$group_raid_source_types" ||
   grep -Fq 'ApplyMapMemberPartitionObservation(' "$group_raid_source_types" ||
   ! grep -Fq 'inline ObservationApplyResult ApplyObservation' "$group_raid_source_algorithms" ||
   ! grep -Fq 'inline MemberBindingApplyResult AdvanceMemberBindingGeneration' "$group_raid_source_algorithms" ||
   ! grep -Fq 'inline bool SameGroupRosterIdentitySet' "$group_raid_source_algorithms" ||
   ! grep -Fq 'inline GroupRosterApplyResult ApplyGroupRosterObservation' "$group_raid_source_algorithms" ||
   ! grep -Fq 'inline MapMemberPartitionApplyResult ApplyMapMemberPartitionObservation' "$group_raid_source_algorithms" ||
   grep -Fq 'inline ObservationApplyResult ApplyObservation' "$group_raid_contract_header" ||
   grep -Fq 'inline MemberBindingApplyResult AdvanceMemberBindingGeneration' "$group_raid_contract_header" ||
   grep -Fq 'inline bool SameGroupRosterIdentitySet' "$group_raid_contract_header" ||
   grep -Fq 'inline GroupRosterApplyResult ApplyGroupRosterObservation' "$group_raid_contract_header" ||
   grep -Fq 'inline MapMemberPartitionApplyResult ApplyMapMemberPartitionObservation' "$group_raid_contract_header" ||
   ! grep -Fq 'GroupRaidSourceObservationTypesHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq 'GroupRaidSourceObservationAlgorithmsHeaderBoundaryTests.cpp' "$engine_test_runner" ||
    ! grep -Fq 'GroupRosterRegistryHeaderBoundaryTests.cpp' "$engine_test_runner" ||
    ! grep -Fq '#include "GroupRosterRegistry.h"' "$group_roster_registry_test" ||
    grep -Fq 'GroupRaidContract.h' "$group_roster_registry_test" ||
    ! grep -Fq '#include "GroupRaidSourceObservationAlgorithms.h"' "$group_roster_registry" ||
    grep -Fq '#include "GroupRaidContract.h"' "$group_roster_registry" ||
    grep -Fq '#include "GroupRaidAssignmentContract.h"' "$group_roster_registry" ||
   ! grep -Fq '#include "GroupRaidSourceObservationTypes.h"' "$group_raid_source_types_test" ||
   grep -Fq 'GroupRaidContract.h' "$group_raid_source_types_test" ||
   ! grep -Fq '#include "GroupRaidSourceObservationAlgorithms.h"' "$group_raid_source_algorithms_test" ||
   ! grep -Fq 'using PartyBotEngine::Guid;' "$group_raid_source_algorithms_test" ||
   grep -Fq 'GroupRaidContract.h' "$group_raid_source_algorithms_test"; then
    echo "::error::Group/Raid source observation DTO, algorithm and compatibility header boundaries have drifted."
    exit 1
fi
echo "[CoreBoundary] PASS: Group/Raid source DTOs, pure cursor algorithms and compatibility aggregate have separate direct dependencies."
echo "[CoreBoundary] PASS: GroupRosterRegistry imports the focused source-observation algorithms contract, not the compatibility aggregate or assignment contract."

# F66c proves real Core Smite impact, not level-based spell-hit chance. The
# disposable target must be pinned so randomized template levels cannot cause
# a successful completed cast to produce a zero-damage simulator outcome.
smite_simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
smite_simulator_runner="$ROOT/tools/partybot-simulator/run-ci.sh"
if ! grep -Fq 'f66cHostile.creature->SetLevel(1u);' "$smite_simulator_source" ||
   ! grep -Fq 'f66cHostileLevelPinned &&' "$smite_simulator_source" ||
   ! grep -Fq 'f66cHostileLevel == 1u && f66cDamageApplied' "$smite_simulator_source" ||
   ! grep -Fq 'f66cHostileLevel = f66cHostile.creature->GetLevel();' "$smite_simulator_source" ||
   grep -Fq 'f66cHostile.creature ? f66cHostile.creature->GetLevel() : 0u' "$smite_simulator_source" ||
   ! grep -Fq 'hostileLevelPinned=1 hostileLevel=1' "$smite_simulator_runner"; then
    echo "::error::F66c must pin its disposable Smite target to level 1 and verify that pin in the Core simulator output."
    exit 1
fi
echo "[CoreBoundary] PASS: F66c Core Smite impact fixture pins hostile level independently of randomized creature templates."

# The legacy PlayerAI movement callback is intentionally retained and is
# distinct from the detached PointMovement observer. Pin its default no-op
# contract, producer ordering, Player guards and the absence of Bot overrides.
player_ai_header="$ROOT/src/game/AI/PlayerAI.h"
point_movement_generator_source="$ROOT/src/game/Movement/PointMovementGenerator.cpp"
partybot_ai_header="$ROOT/src/game/PlayerBots/PartyBotAI.h"
player_bot_ai_header="$ROOT/src/game/PlayerBots/PlayerBotAI.h"
combat_bot_base_ai_header="$ROOT/src/game/PlayerBots/CombatBotBaseAI.h"
player_ai_movementinform_contract="$(sed -n '/virtual void MovementInform(uint32 MovementType/,/virtual void OnPacketReceived/p' "$player_ai_header")"
point_movement_finalize_block="$(sed -n '/void PointMovementGenerator<T>::Finalize(T& unit)/,/^}/p' "$point_movement_generator_source")"
point_movement_player_dispatch="$(sed -n '/void PointMovementGenerator<Player>::MovementInform(Player& player)/,/^}/p' "$point_movement_generator_source")"
point_observer_line="$(grep -nF 'NotifyPointMovementFinished(observation);' <<<"$point_movement_finalize_block" | head -1 | cut -d: -f1)"
legacy_movement_line="$(grep -nF 'MovementInform(unit);' <<<"$point_movement_finalize_block" | head -1 | cut -d: -f1)"
if ! grep -Fq 'virtual void MovementInform(uint32 MovementType, uint32 Data = 0) {}' <<<"$player_ai_movementinform_contract" ||
   ! grep -Fq 'NotifyPointMovementFinished(observation);' <<<"$point_movement_finalize_block" ||
   ! grep -Fq 'MovementInform(unit);' <<<"$point_movement_finalize_block" ||
   [[ -z "$point_observer_line" || -z "$legacy_movement_line" ]] ||
   (( point_observer_line >= legacy_movement_line )) ||
   ! grep -Fq 'if (!player.IsAlive())' <<<"$point_movement_player_dispatch" ||
   ! grep -Fq 'if (player.AI())' <<<"$point_movement_player_dispatch" ||
   ! grep -Fq 'player.AI()->MovementInform(POINT_MOTION_TYPE, m_id);' <<<"$point_movement_player_dispatch" ||
   grep -Fq 'MovementInform' "$partybot_ai_header" ||
   grep -Fq 'MovementInform' "$player_bot_ai_header" ||
   grep -Fq 'MovementInform' "$combat_bot_base_ai_header"; then
    echo "::error::Legacy PlayerAI MovementInform must remain a generic guarded no-op callback after detached PointMovement terminal publication, with no Bot override."
    exit 1
fi
echo "[CoreBoundary] PASS: legacy PlayerAI MovementInform remains distinct from the detached PointMovement observer and follows its guarded Core dispatch."

# Player::Update dispatches a scalar AI tick only for in-world Players, after
# native Unit update and before closing the delayed-teleport allowance.
player_update_source="$ROOT/src/game/Objects/Player.cpp"
player_ai_update_source="$ROOT/src/game/AI/PlayerAI.cpp"
partybot_update_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
playerbot_update_source="$ROOT/src/game/PlayerBots/PlayerBotAI.cpp"
player_update_block="$(sed -n '/void Player::Update(uint32 update_diff, uint32 p_time)/,/^}/p' "$player_update_source")"
player_ai_default_update_block="$(sed -n '/void PlayerAI::UpdateAI(uint32 const/,/^}/p' "$player_ai_update_source")"
partybot_update_block="$(sed -n '/void PartyBotAI::UpdateAI(uint32 const diff)/,/^}/p' "$partybot_update_source")"
playerbot_update_block="$(sed -n '/void PlayerBotAI::UpdateAI(uint32 const diff)/,/^}/p' "$playerbot_update_source")"
unit_update_line="$(grep -nF 'Unit::Update(update_diff, p_time);' <<<"$player_update_block" | head -1 | cut -d: -f1)"
ai_update_line="$(grep -nF 'm_AI->UpdateAI(p_time);' <<<"$player_update_block" | head -1 | cut -d: -f1)"
delay_teleport_line="$(grep -nF 'SetCanDelayTeleport(false);' <<<"$player_update_block" | head -1 | cut -d: -f1)"
if ! grep -Fq 'if (!IsInWorld())' <<<"$player_update_block" ||
   ! grep -Fq 'if (m_AI)' <<<"$player_update_block" ||
   [[ -z "$unit_update_line" || -z "$ai_update_line" || -z "$delay_teleport_line" ]] ||
   (( unit_update_line >= ai_update_line || ai_update_line >= delay_teleport_line )) ||
   ! grep -Fq 'void PlayerAI::UpdateAI(uint32 const /*diff*/)' <<<"$player_ai_default_update_block" ||
   grep -Fq 'PlayerBotMgr' "$player_update_source" ||
   ! grep -Fq 'void PartyBotAI::UpdateAI(uint32 const diff)' <<<"$partybot_update_block" ||
   ! grep -Fq 'void PlayerBotAI::UpdateAI(uint32 const diff)' <<<"$playerbot_update_block"; then
    echo "::error::PlayerAI UpdateAI must remain a generic in-world tick dispatch after Unit::Update and before teleport-delay reset; Host overrides own their tick semantics."
    exit 1
fi
echo "[CoreBoundary] PASS: PlayerAI UpdateAI remains a neutral per-Player tick dispatched after Unit::Update with Bot behavior owned by Host overrides."

# PlayerAI::Remove has distinct ownership paths: base/temporary AI can self-delete,
# while PlayerBotAI only detaches and remains owned by PlayerBotEntry::unique_ptr.
player_remove_source="$ROOT/src/game/Objects/Player.cpp"
player_ai_remove_source="$ROOT/src/game/AI/PlayerAI.cpp"
playerbot_remove_source="$ROOT/src/game/PlayerBots/PlayerBotAI.cpp"
playerbot_ai_header="$ROOT/src/game/PlayerBots/PlayerBotAI.h"
playerbot_mgr_header="$ROOT/src/game/PlayerBots/PlayerBotMgr.h"
playerbot_mgr_source="$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp"
player_destructor_block="$(sed -n '/Player::~Player()/,/^}/p' "$player_remove_source")"
player_remove_ai_block="$(sed -n '/void Player::RemoveAI()/,/^}/p' "$player_remove_source")"
player_remove_temporary_block="$(sed -n '/void Player::RemoveTemporaryAI()/,/^}/p' "$player_remove_source")"
player_controlled_set_block="$(sed -n '/void Player::SetControlledBy(Unit\* pWho)/,/^}/p' "$player_remove_source")"
player_ai_remove_block="$(sed -n '/void PlayerAI::Remove()/,/^}/p' "$player_ai_remove_source")"
playerbot_remove_block="$(sed -n '/void PlayerBotAI::Remove()/,/^}/p' "$playerbot_remove_source")"
playerbot_delete_block="$(sed -n '/bool PlayerBotMgr::DeleteBot(std::map<uint64/,/^}/p' "$playerbot_mgr_source")"
player_controlled_update_block="$(sed -n '/void PlayerControlledAI::UpdateAI(/,/^}/p' "$player_ai_remove_source")"
if ! grep -Fq 'RemoveAI();' <<<"$player_destructor_block" ||
   ! grep -Fq 'm_AI->Remove();' <<<"$player_remove_ai_block" ||
   ! grep -Fq 'RemoveAI();' <<<"$player_remove_temporary_block" ||
   ! grep -Fq 'me->SetAI(nullptr);' <<<"$player_ai_remove_block" ||
   ! grep -Fq 'delete this;' <<<"$player_ai_remove_block" ||
   ! grep -Fq 'if (me->AI() == this)' <<<"$playerbot_remove_block" ||
   ! grep -Fq 'me->SetAI(nullptr);' <<<"$playerbot_remove_block" ||
   ! grep -Fq 'me = nullptr;' <<<"$playerbot_remove_block" ||
   grep -Fq 'delete this;' <<<"$playerbot_remove_block" ||
   ! grep -Fq 'virtual ~PlayerBotAI() override' "$playerbot_ai_header" ||
   ! grep -Fq 'Remove();' "$playerbot_ai_header" ||
   ! grep -Fq 'std::unique_ptr<PlayerBotAI> ai;' "$playerbot_mgr_header" ||
   ! grep -Fq 'OnBotLogout(iter->second.get());' <<<"$playerbot_delete_block" ||
   grep -Fq 'delete ' <<<"$playerbot_delete_block" ||
   ! grep -Fq 'if (!sessionAI || sessionAI != m_AI)' <<<"$player_controlled_set_block" ||
   ! grep -Fq 'delete m_AI;' <<<"$player_controlled_set_block" ||
   ! grep -Fq 'm_AI = nullptr;' <<<"$player_controlled_set_block" ||
   ! grep -Fq 'RemoveAI();' <<<"$player_controlled_update_block"; then
    echo "::error::PlayerAI Remove must preserve base self-delete, PlayerBotAI entry ownership, temporary-control detachment and Manager-owned destruction semantics."
    exit 1
fi
echo "[CoreBoundary] PASS: PlayerAI Remove preserves distinct Core self-deletion and PlayerBotEntry-owned AI lifetime paths."
        if (!session)\n        {\n            return;\n        }' || -z "$character_enum_no_session_line" || -z "$character_enum_forward_line" ]] ||
   (( character_enum_no_session_line >= character_enum_forward_line )) ||
   ! grep -Fq 'CharacterDatabase.AsyncPQuery(&chrHandler, &CharacterHandler::HandleCharEnumCallback, GetAccountId(),' <<<"$character_enum_submit_block" ||
   grep -Eq 'WorldSession[[:space:]]*\*|\[this\]' <<<"$character_enum_submit_block" ||
   grep -Fq 'sWorld.FindSession(account)' <<<"$character_enum_submit_block" ||
   ! grep -Fq 'std::move(result)' <<<"$character_enum_callback_block"; then
    echo "::error::Character Enum must queue only an account scalar, reacquire Session after the async query, discard the unique result when Session vanished, and move it only to the live Session."
    exit 1
fi
echo "[CoreBoundary] PASS: Character Enum uses account-addressed async Session reacquisition and unique-result handoff without retaining a Session across the query wait."


# Coordinator terminal-dispatch declarations are consumed only by the Engine
# implementation, not by the public PartyBotEngine interface. Keep the header
# dependency local to its implementation translation unit.
partybot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
if grep -Fq '#include "PartyCoordinatorTerminalDispatch.h"' "$partybot_engine_header" ||
   ! grep -Fq '#include "PartyCoordinatorTerminalDispatch.h"' "$partybot_engine_source" ||
   ! grep -Fq 'void ReleasePartyCoordinatorThreatActionOnTerminal(' "$partybot_engine_source" ||
   ! grep -Fq 'void ReleasePartyCoordinatorHealReservationOnTerminal(' "$partybot_engine_source" ||
   ! grep -Fq 'void ReleasePartyCoordinatorControlReservationsOnTerminal(' "$partybot_engine_source"; then
    echo "::error::Coordinator terminal-dispatch declarations must remain implementation-local to PartyBotEngine.cpp."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBotEngine public header no longer imports implementation-only Coordinator terminal-dispatch declarations."

 
# The Engine public interface only declares these types; concrete consumers own
# their complete definitions. Keep include ownership explicit and checkable.
partybot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_ai_header="$ROOT/src/game/PlayerBots/PartyBotAI.h"
partybot_ai_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
lease_simulator_access="$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorLeaseSimulatorAccess.h"
if grep -Fq '#include "PartyCoordinatorEncounterView.h"' "$partybot_engine_header" ||
   grep -Fq '#include "PartyCoordinatorLease.h"' "$partybot_engine_header" ||
   ! grep -Fq 'struct PartyCoordinatorEncounterView;' "$partybot_engine_header" ||
   ! grep -Fq 'class PartyCoordinatorLease;' "$partybot_engine_header" ||
   ! grep -Fq '#include "PartyCoordinatorEncounterView.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "PartyCoordinatorLease.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "Engine/PartyCoordinatorLease.h"' "$partybot_ai_header" ||
   ! grep -Fq '#include "Engine/PartyCoordinatorEncounterView.h"' "$partybot_ai_source" ||
   ! grep -Fq '#include "Engine/PartyCoordinatorLease.h"' "$partybot_ai_source" ||
   ! grep -Fq '#include "PartyCoordinatorEncounterView.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "PartyCoordinatorLease.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "PartyCoordinatorLease.h"' "$lease_simulator_access"; then
    echo "::error::PartyBotEngine must forward-declare the encounter view and lease; concrete consumers must explicitly include their definitions."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBotEngine forward-declares detached encounter view and lease; Host, Engine implementation, tests and simulator accessor own complete-type includes."


# Strategy and Multiplier are opaque registrations in the public Engine
# interface. Keep their complete definitions in the Engine implementation and
# in direct consumers that construct or derive from these types.
partybot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
core_combat_simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
shadow_strategy_source="$ROOT/src/game/PlayerBots/Engine/ShadowStrategies.cpp"
production_strategy_source="$ROOT/src/game/PlayerBots/Engine/ProductionStrategies.cpp"
if grep -Fq '#include "Multiplier.h"' "$partybot_engine_header" ||
   grep -Fq '#include "Strategy.h"' "$partybot_engine_header" ||
   ! grep -Fq 'class Multiplier;' "$partybot_engine_header" ||
   ! grep -Fq 'class Strategy;' "$partybot_engine_header" ||
   ! grep -Fq '#include "Multiplier.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "Strategy.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "Multiplier.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "Strategy.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "PlayerBots/Engine/Strategy.h"' "$core_combat_simulator_source" ||
   ! grep -Fq '#include "PlayerBots/Engine/Trigger.h"' "$core_combat_simulator_source" ||
   ! grep -Fq '#include "Strategy.h"' "$shadow_strategy_source" ||
   ! grep -Fq '#include "Trigger.h"' "$shadow_strategy_source" ||
   ! grep -Fq '#include "Strategy.h"' "$production_strategy_source" ||
   ! grep -Fq '#include "Trigger.h"' "$production_strategy_source"; then
    echo "::error::PartyBotEngine must forward-declare Strategy/Multiplier; each implementation consumer must directly include the complete Strategy and Trigger types it uses."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBotEngine public header keeps Strategy and Multiplier opaque; Engine, tests and all concrete Strategy/Trigger consumers own required definitions."


# The Engine interface stores ItemUseTerminalListener behind shared_ptr only.
# ActionContinuationQueue consumes the detached terminal event value, not the
# listener interface; only implementation/tests own the concrete listener type.
partybot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
action_continuation_queue="$ROOT/src/game/PlayerBots/Engine/ActionContinuationQueue.h"
if grep -Fq '#include "ItemUseTerminalListener.h"' "$partybot_engine_header" ||
   ! grep -Fq 'class ItemUseTerminalListener;' "$partybot_engine_header" ||
   ! grep -Fq '#include "ItemUseTerminalListener.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "ItemUseTerminalListener.h"' "$partybot_engine_tests" ||
   grep -Fq '#include "ItemUseTerminalListener.h"' "$action_continuation_queue" ||
   ! grep -Fq '#include "ItemUseAggregate.h"' "$action_continuation_queue"; then
    echo "::error::ItemUseTerminalListener must remain opaque in PartyBotEngine.h and out of ActionContinuationQueue; direct consumers own its definition and the queue owns ItemUseAggregate."
    exit 1
fi
echo "[CoreBoundary] PASS: ItemUse terminal listener interface is implementation/test-local; ActionContinuationQueue depends only on the aggregate event contract."


# Engine policy and continuation queues consume detached terminal/result event
# values. Listener interfaces are registration/dispatch dependencies only.
partybot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
core_combat_simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
action_continuation_queue="$ROOT/src/game/PlayerBots/Engine/ActionContinuationQueue.h"
action_result_listener="$ROOT/src/game/PlayerBots/Engine/ActionResultListener.h"
core_spell_listener="$ROOT/src/game/PlayerBots/Engine/CoreSpellTerminalListener.h"
point_movement_listener="$ROOT/src/game/PlayerBots/Engine/PointMovementTerminalListener.h"
if grep -Fq '#include "ActionResultListener.h"' "$partybot_engine_header" ||
   grep -Fq '#include "CoreSpellTerminalListener.h"' "$partybot_engine_header" ||
   grep -Fq '#include "PointMovementTerminalListener.h"' "$partybot_engine_header" ||
   ! grep -Fq '#include "ActionResultEvent.h"' "$partybot_engine_header" ||
   ! grep -Fq '#include "CoreSpellTerminalEvent.h"' "$partybot_engine_header" ||
   ! grep -Fq '#include "PointMovementTerminalEvent.h"' "$partybot_engine_header" ||
   ! grep -Fq 'class ActionResultListener;' "$partybot_engine_header" ||
   ! grep -Fq 'class CoreSpellTerminalListener;' "$partybot_engine_header" ||
   ! grep -Fq 'class PointMovementTerminalListener;' "$partybot_engine_header" ||
   grep -Fq '#include "ActionResultListener.h"' "$action_continuation_queue" ||
   grep -Fq '#include "CoreSpellTerminalListener.h"' "$action_continuation_queue" ||
   grep -Fq '#include "PointMovementTerminalListener.h"' "$action_continuation_queue" ||
   ! grep -Fq '#include "ActionResultEvent.h"' "$action_continuation_queue" ||
   ! grep -Fq '#include "CoreSpellTerminalEvent.h"' "$action_continuation_queue" ||
   ! grep -Fq '#include "PointMovementTerminalEvent.h"' "$action_continuation_queue" ||
   ! grep -Fq '#include "PlayerBots/Engine/ItemUseTerminalListener.h"' "$core_combat_simulator_source" ||
   ! grep -Fq '#include "ActionResultListener.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "CoreSpellTerminalListener.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "PointMovementTerminalListener.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "ActionResultListener.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "CoreSpellTerminalListener.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "PointMovementTerminalListener.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "PlayerBots/Engine/CoreSpellTerminalListener.h"' "$core_combat_simulator_source" ||
   ! grep -Fq '#include "PlayerBots/Engine/PointMovementTerminalListener.h"' "$core_combat_simulator_source" ||
   ! grep -Fq '#include "ActionResultEvent.h"' "$action_result_listener" ||
   grep -Fq '#include "DecisionContext.h"' "$action_result_listener" ||
   ! grep -Fq 'struct DecisionContext;' "$action_result_listener" ||
   ! grep -Fq '#include "CoreSpellTerminalEvent.h"' "$core_spell_listener" ||
   ! grep -Fq '#include "PointMovementTerminalEvent.h"' "$point_movement_listener"; then
    echo "::error::Event DTOs must be independent from listener interfaces; public Engine and continuation headers consume only DTOs, with listener definitions included by direct implementers."
    exit 1
fi
echo "[CoreBoundary] PASS: ActionResult/CoreSpell/PointMovement event DTOs are decoupled from listener interfaces and DecisionContext implementation dependencies."

# ActionContinuation itself consumes prerequisite status/value types only. Keep
# listener interfaces out of this lower-level cross-tick contract as well.
action_continuation_header="$ROOT/src/game/PlayerBots/Engine/ActionContinuation.h"
if grep -Fq '#include "ActionResultListener.h"' "$action_continuation_header" ||
   grep -Fq '#include "CoreSpellTerminalListener.h"' "$action_continuation_header" ||
   grep -Fq '#include "PointMovementTerminalListener.h"' "$action_continuation_header" ||
   grep -Fq '#include "ItemUseTerminalListener.h"' "$action_continuation_header" ||
   ! grep -Fq '#include "CoreSpellTerminalEvent.h"' "$action_continuation_header" ||
   ! grep -Fq '#include "PointMovementTerminalEvent.h"' "$action_continuation_header" ||
   ! grep -Fq '#include "ItemUseAggregate.h"' "$action_continuation_header"; then
    echo "::error::ActionContinuation.h must depend on detached terminal/value contracts, not listener interfaces."
    exit 1
fi
echo "[CoreBoundary] PASS: ActionContinuation prerequisite contract depends only on terminal event/value types, not listener interfaces."


# Action is opaque in the public Engine interface. Only implementation,
# derivation and simulator consumers own its full virtual contract.
partybot_engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
shadow_strategy_source="$ROOT/src/game/PlayerBots/Engine/ShadowStrategies.cpp"
production_strategy_source="$ROOT/src/game/PlayerBots/Engine/ProductionStrategies.cpp"
core_command_action="$ROOT/src/game/PlayerBots/Engine/CoreCommandAction.h"
core_combat_simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if grep -Fq '#include "Action.h"' "$partybot_engine_header" ||
   ! grep -Fq '#include "DecisionTypes.h"' "$partybot_engine_header" ||
   ! grep -Fq 'class Action;' "$partybot_engine_header" ||
   ! grep -Fq '#include "Action.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "Action.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "Action.h"' "$shadow_strategy_source" ||
   ! grep -Fq '#include "Action.h"' "$production_strategy_source" ||
   ! grep -Fq '#include "Action.h"' "$core_command_action" ||
   ! grep -Fq '#include "PlayerBots/Engine/Action.h"' "$core_combat_simulator_source"; then
    echo "::error::PartyBotEngine.h must forward-declare Action; direct implementation, derived-action, test and simulator consumers must own Action.h."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBotEngine public header keeps Action opaque; concrete Action consumers own Action.h."

# The base Action contract does not queue continuations. Keep the prerequisite/
# sink contract owned by the Engine queue boundary rather than Action.h.
action_header="$ROOT/src/game/PlayerBots/Engine/Action.h"
if grep -Fq '#include "ActionContinuation.h"' "$action_header"; then
    echo "::error::Action.h must not import ActionContinuation.h; the base Action contract is independent from continuation queueing."
    exit 1
fi
echo "[CoreBoundary] PASS: Action base contract does not import continuation queue types."

# The Action base API mentions DecisionContext only by reference. Keep its
# complete Core/party snapshot context out of the public header.
action_header_test="$ROOT/src/game/PlayerBots/Engine/tests/ActionHeaderBoundaryTests.cpp"
action_source="$ROOT/src/game/PlayerBots/Engine/Action.cpp"
game_cmake="$ROOT/src/game/CMakeLists.txt"
engine_test_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
if grep -Fq '#include "DecisionContext.h"' "$action_header" ||
   ! grep -Fq 'struct DecisionContext;' "$action_header" ||
   ! grep -Fq '#include <string>' "$action_header" ||
   ! grep -Fq '#include <cstdint>' "$action_header" ||
   ! grep -Fq '#include "Action.h"' "$action_source" ||
   ! grep -Fq '#include "DecisionContext.h"' "$action_source" ||
   ! grep -Fq 'Action::EstimateThreatImpact' "$action_source" ||
   ! grep -Fq 'PlayerBots/Engine/Action.cpp' "$game_cmake" ||
   ! grep -Fq 'ActionHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "Action.h"' "$action_header_test"; then
    echo "::error::Action.h must forward-declare DecisionContext; only Action.cpp may own the complete context dependency, and the standalone header test must remain wired."
    exit 1
fi
echo "[CoreBoundary] PASS: Action public header forward-declares DecisionContext; the out-of-line default owns the complete context."

# Complete DecisionContext is owned by files that read its fields. The
# Engine public header needs only the forward declaration.
engine_header="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.h"
engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
command_action="$ROOT/src/game/PlayerBots/Engine/CoreCommandAction.h"
shadow_source="$ROOT/src/game/PlayerBots/Engine/ShadowStrategies.cpp"
engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
if ! grep -Fq 'struct DecisionContext;' "$engine_header" ||
   ! grep -Fq '#include "DecisionContext.h"' "$engine_source" ||
   ! grep -Fq '#include "DecisionContext.h"' "$command_action" ||
   ! grep -Fq '#include "DecisionContext.h"' "$shadow_source" ||
   ! grep -Fq '#include "DecisionContext.h"' "$engine_tests"; then
    echo "::error::Full DecisionContext ownership must be explicit in the Engine implementation, CoreCommandAction, ShadowStrategies and unit tests; the public Engine header must forward-declare it."
    exit 1
fi
echo "[CoreBoundary] PASS: DecisionContext is forward-declared in the public Engine header and included by complete-type consumers."

# CoreCommandRuntime identity arguments are all const-reference contracts.
# Keep their declarations local instead of importing DecisionContext.h.
command_runtime="$ROOT/src/game/PlayerBots/Engine/CoreCommandRuntime.h"
runtime_header_test="$ROOT/src/game/PlayerBots/Engine/tests/CoreCommandRuntimeHeaderBoundaryTests.cpp"
for identity in CoreCommandActorIdentity CoreCommandCastIdentity CoreCommandGroupActorIdentity CoreCommandCrowdControlIdentity CoreCommandWarriorTauntIdentity CoreCommandResurrectionIdentity CoreCommandGroupMemberIdentity CoreCommandGroupResurrectionIdentity CoreCommandPointMovementIdentity CoreCommandMovePointIdentity CoreCommandMovementIdentity CoreCommandDirectDamageIdentity CoreCommandDirectDamageEstimateIdentity CoreCommandDirectDamageStartIdentity CoreCommandDirectHealIdentity CoreCommandDirectHealStartIdentity CoreCommandDirectHealThreatEstimateIdentity; do
    if ! grep -Fq "struct $identity;" "$command_runtime"; then
        echo "::error::CoreCommandRuntime.h must forward-declare $identity because it is used only through detached reference parameters."
        exit 1
    fi
done
if grep -Fq '#include "DecisionContext.h"' "$command_runtime" || ! grep -Fq '#include "CoreCommandRuntime.h"' "$runtime_header_test" || ! grep -Fq 'CoreCommandRuntimeHeaderBoundaryTests.cpp' "$engine_test_runner"; then
    echo "::error::CoreCommandRuntime header must remain independently includable without DecisionContext."
    exit 1
fi
echo "[CoreBoundary] PASS: CoreCommandRuntime declares its detached identity references without importing DecisionContext."


# Trigger and Multiplier mention DecisionContext only through references. Strategy
# retains Trigger behind shared_ptr, so these interfaces must not force the
# complete context or Trigger definitions into unrelated consumers.
trigger_header="$ROOT/src/game/PlayerBots/Engine/Trigger.h"
multiplier_header="$ROOT/src/game/PlayerBots/Engine/Multiplier.h"
strategy_header="$ROOT/src/game/PlayerBots/Engine/Strategy.h"
trigger_multiplier_header_test="$ROOT/src/game/PlayerBots/Engine/tests/TriggerMultiplierHeaderBoundaryTests.cpp"
engine_test_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
core_combat_simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
shadow_strategy_source="$ROOT/src/game/PlayerBots/Engine/ShadowStrategies.cpp"
production_strategy_source="$ROOT/src/game/PlayerBots/Engine/ProductionStrategies.cpp"
if grep -Fq '#include "DecisionContext.h"' "$trigger_header" ||
   grep -Fq '#include "DecisionContext.h"' "$multiplier_header" ||
   ! grep -Fq '#include "DecisionTypes.h"' "$trigger_header" ||
   ! grep -Fq '#include "DecisionTypes.h"' "$multiplier_header" ||
   ! grep -Fq 'struct DecisionContext;' "$trigger_header" ||
   ! grep -Fq 'struct DecisionContext;' "$multiplier_header" ||
   ! grep -Fq '#include <cstdint>' "$trigger_header" ||
   ! grep -Fq '#include <string>' "$trigger_header" ||
   ! grep -Fq '#include <vector>' "$trigger_header" ||
   ! grep -Fq '#include <string>' "$multiplier_header" ||
   grep -Fq '#include "Trigger.h"' "$strategy_header" ||
   ! grep -Fq 'class Trigger;' "$strategy_header" ||
   ! grep -Fq '#include <memory>' "$strategy_header" ||
   ! grep -Fq '#include <string>' "$strategy_header" ||
   ! grep -Fq '#include <utility>' "$strategy_header" ||
   ! grep -Fq '#include <vector>' "$strategy_header" ||
   grep -Fq '#include "DecisionContext.h"' "$trigger_multiplier_header_test" ||
   ! grep -Fq '#include "Trigger.h"' "$trigger_multiplier_header_test" ||
   ! grep -Fq '#include "Multiplier.h"' "$trigger_multiplier_header_test" ||
   ! grep -Fq '#include "Strategy.h"' "$trigger_multiplier_header_test" ||
   ! grep -Fq 'TriggerMultiplierHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "Trigger.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "Trigger.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "PlayerBots/Engine/Trigger.h"' "$core_combat_simulator_source" ||
   ! grep -Fq '#include "Trigger.h"' "$shadow_strategy_source" ||
   ! grep -Fq '#include "Trigger.h"' "$production_strategy_source"; then
    echo "::error::Trigger/Multiplier must forward-declare DecisionContext, Strategy must forward-declare Trigger, and concrete consumers plus the standalone boundary test must own their direct dependencies."
    exit 1
fi
for trigger_file in \
    "$ROOT/src/game/PlayerBots/Engine/AutoResurrectSelfTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/DpsAssistTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/FollowPartyLeaderTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/ResurrectGroupMemberTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/StopFollowingUnsafeTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/TankAggroRecoveryTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/TankLastStandTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/TankShieldBlockTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/TankShieldWallTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/TankTauntTrigger.h" \
    "$ROOT/src/game/PlayerBots/Engine/TankThreatTrigger.h"; do
    if ! grep -Fq '#include "DecisionContext.h"' "$trigger_file"; then
        echo "::error::Concrete Trigger header must directly include DecisionContext.h because its inline policy consumes context fields: $trigger_file"
        exit 1
    fi
done
echo "[CoreBoundary] PASS: Trigger/Multiplier interfaces are DecisionContext-opaque; Strategy is Trigger-opaque; context-reading Trigger implementations own the complete context."


# Value<T> is an interface-only contract: it accepts DecisionContext by
# reference. CachedValue is a separate template implementation that reads the
# complete context and the cache; keep that dependency out of Value.h.
value_header="$ROOT/src/game/PlayerBots/Engine/Value.h"
cached_value_header="$ROOT/src/game/PlayerBots/Engine/CachedValue.h"
value_header_test="$ROOT/src/game/PlayerBots/Engine/tests/ValueHeaderBoundaryTests.cpp"
engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
engine_test_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
if grep -Fq '#include "DecisionContext.h"' "$value_header" ||
   grep -Fq '#include "ValueCache.h"' "$value_header" ||
   ! grep -Fq 'struct DecisionContext;' "$value_header" ||
   ! grep -Fq 'virtual T Get(DecisionContext const& context) const = 0;' "$value_header" ||
   grep -Fq '#include "DecisionContext.h"' "$value_header_test" ||
   ! grep -Fq '#include "Value.h"' "$value_header_test" ||
   ! grep -Fq '#include "CachedValue.h"' "$engine_tests" ||
   ! grep -Fq '#include "ValueCache.h"' "$engine_tests" ||
   ! grep -Fq 'ValueHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "DecisionContext.h"' "$cached_value_header" ||
   ! grep -Fq '#include "Value.h"' "$cached_value_header" ||
   ! grep -Fq '#include "ValueCache.h"' "$cached_value_header" ||
   ! grep -Fq '#include <cstdint>' "$cached_value_header" ||
   ! grep -Fq '#include <functional>' "$cached_value_header" ||
   ! grep -Fq '#include <string>' "$cached_value_header" ||
   ! grep -Fq '#include <utility>' "$cached_value_header" ||
   ! grep -Fq 'class CachedValue final : public Value<T>' "$cached_value_header"; then
    echo "::error::Value<T> must remain a DecisionContext-opaque interface; CachedValue must own the complete context/cache dependencies and test wiring."
    exit 1
fi
echo "[CoreBoundary] PASS: Value<T> is context-opaque; CachedValue owns its complete policy/cache implementation dependencies."


# The command-access adapter is a narrow interface. It owns detached scalar
# aliases and forward declarations; Core Coordinator and snapshot implementations
# belong to implementation/test consumers.
command_access_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorCommandAccess.h"
command_access_header_test="$ROOT/src/game/PlayerBots/Engine/tests/PartyCoordinatorCommandAccessHeaderBoundaryTests.cpp"
partybot_engine_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
partybot_engine_tests="$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp"
engine_test_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
if grep -Fq '#include "PartyCoordinator.h"' "$command_access_header" ||
   grep -Fq '#include "PartySnapshot.h"' "$command_access_header" ||
   grep -Fq '#include "HostileOwnership.h"' "$command_access_header" ||
   ! grep -Fq '#include "DecisionTypes.h"' "$command_access_header" ||
   ! grep -Fq 'class PartyCoordinator;' "$command_access_header" ||
   ! grep -Fq 'struct Reservation;' "$command_access_header" ||
   ! grep -Fq 'struct ThreatReservation;' "$command_access_header" ||
   ! grep -Fq 'struct PartySnapshot;' "$command_access_header" ||
   ! grep -Fq 'struct HostileOwnershipLease;' "$command_access_header" ||
   ! grep -Fq 'enum class HostileAssignmentKind : std::uint8_t;' "$command_access_header" ||
   ! grep -Fq 'enum class EncounterTraceEventClass : std::uint8_t;' "$command_access_header" ||
   ! grep -Fq 'enum class EncounterTraceAdmission : std::uint8_t;' "$command_access_header" ||
   grep -Eq '#include "(PartyCoordinator|PartySnapshot|HostileOwnership)\.h"' "$command_access_header_test" ||
   ! grep -Fq '#include "PartyCoordinatorCommandAccess.h"' "$command_access_header_test" ||
   ! grep -Fq 'PartyCoordinatorCommandAccessHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "PartyCoordinator.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "PartyCoordinatorCommandAccess.h"' "$partybot_engine_source" ||
   ! grep -Fq '#include "PartyCoordinator.h"' "$partybot_engine_tests" ||
   ! grep -Fq '#include "PartyCoordinatorCommandAccess.h"' "$partybot_engine_tests"; then
    echo "::error::PartyCoordinatorCommandAccess must expose only forward-declared Coordinator/snapshot/lease contracts, while implementation and test consumers own complete definitions."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyCoordinatorCommandAccess is detached from the full PartyCoordinator implementation header."


# DecisionTrace exposes only reference-based context/snapshot/event APIs. Its
# public header must own the detached trace contracts, not the full context.
decision_context_header="$ROOT/src/game/PlayerBots/Engine/DecisionContext.h"
decision_trace_events_header="$ROOT/src/game/PlayerBots/Engine/DecisionTraceEvents.h"
decision_trace_header="$ROOT/src/game/PlayerBots/Engine/DecisionTrace.h"
decision_trace_source="$ROOT/src/game/PlayerBots/Engine/DecisionTrace.cpp"
decision_trace_header_test="$ROOT/src/game/PlayerBots/Engine/tests/DecisionTraceHeaderBoundaryTests.cpp"
engine_test_runner="$ROOT/src/game/PlayerBots/Engine/tests/run_tests.sh"
partybot_ai_header="$ROOT/src/game/PlayerBots/PartyBotAI.h"
if grep -Fq '#include "Engine/DecisionContext.h"' "$decision_trace_header" ||
   ! grep -Fq '#include "DecisionTraceEvents.h"' "$decision_trace_header" ||
   ! grep -Fq 'struct DecisionContext;' "$decision_trace_header" ||
   ! grep -Fq 'struct PartySnapshot;' "$decision_trace_header" ||
   ! grep -Fq 'struct EncounterHeartbeat;' "$decision_trace_header" ||
   ! grep -Fq 'class DecisionTrace : public ReservationTraceSink' "$decision_trace_header" ||
   ! grep -Fq '#include "DecisionTraceEvents.h"' "$decision_context_header" ||
   grep -Eq '^enum class ReservationTraceStage|^enum class EngineActionTraceStage|^struct EngineActionTraceEvent|^struct ReservationTraceEvent|^class EngineActionObserver|^class ReservationTraceSink' "$decision_context_header" ||
   ! grep -Fq 'struct ReservationTraceEvent' "$decision_trace_events_header" ||
   ! grep -Fq 'struct EngineActionTraceEvent' "$decision_trace_events_header" ||
   ! grep -Fq 'class ReservationTraceSink' "$decision_trace_events_header" ||
   ! grep -Fq '#include "Engine/DecisionContext.h"' "$decision_trace_source" ||
   grep -Fq 'Engine/DecisionContext.h' "$decision_trace_header_test" ||
   ! grep -Fq '#include "DecisionTrace.h"' "$decision_trace_header_test" ||
   ! grep -Fq 'DecisionTraceHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "Engine/DecisionTrace.h"' "$partybot_ai_header"; then
    echo "::error::DecisionTrace must depend on detached trace contracts and forward declarations; only implementation code may include the complete DecisionContext."
    exit 1
fi
echo "[CoreBoundary] PASS: DecisionTrace public header is independent of the complete DecisionContext."


# F62b's disposable Core Taunt hostile must not inherit a randomized template
# level: Taunt is resistible, while this fixture is intended to verify Engine
# dispatch, Core effect and threat cleanup rather than random hit chance.
core_combat_simulator="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
if ! grep -Fq 'hostile.creature->SetLevel(1u);' "$core_combat_simulator" ||
   ! grep -Fq 'hostileLevelPinned = hostile.creature->GetLevel() == 1u;' "$core_combat_simulator" ||
   ! grep -Fq 'hostileLevelPinned=%u hostileLevel=%u' "$core_combat_simulator" ||
   ! grep -Fq 'permanentThreatRetained && hostileLevelPinned && cleaned' "$core_combat_simulator"; then
    echo "::error::F62b must pin the disposable hostile level and assert/log that deterministic test fixture state."
    exit 1
fi
echo "[CoreBoundary] PASS: F62b simulator Taunt fixture pins its hostile level to remove random level-based resist variance."

# PartyBotAI publicly implements EngineActionObserver and exposes
# EngineActionTraceEvent in its override. Keep both direct interface and
# event-contract ownership explicit instead of relying on DecisionTrace.h.
if ! grep -Fq '#include "Engine/DecisionTraceEvents.h"' "$ROOT/src/game/PlayerBots/PartyBotAI.h" ||
   ! grep -Fq '#include "Engine/DecisionTrace.h"' "$ROOT/src/game/PlayerBots/PartyBotAI.h"; then
    echo "::error::PartyBotAI must directly include both its trace event contract and DecisionTrace interface."
    exit 1
fi

# DecisionContext stores only the opaque command adapter and accepts the
# concrete PartyCoordinator by reference. Keep Coordinator implementation
# details inside the Engine implementation translation unit.
decision_context_header="$ROOT/src/game/PlayerBots/Engine/DecisionContext.h"
decision_context_source="$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp"
decision_context_header_test="$ROOT/src/game/PlayerBots/Engine/tests/DecisionContextHeaderBoundaryTests.cpp"
if grep -Fq '#include "PartyCoordinator.h"' "$decision_context_header" ||
   ! grep -Fq 'class PartyCoordinator;' "$decision_context_header" ||
   ! grep -Fq 'PartyCoordinatorEncounterView CaptureDecisionContextEncounterView(' "$decision_context_header" ||
   ! grep -Fq 'PartyCoordinatorShardIdentity MakeLegacyDecisionContextShardIdentity(' "$decision_context_header" ||
   ! grep -Fq '#include "PartyCoordinator.h"' "$decision_context_source" ||
   ! grep -Fq 'PartyCoordinatorEncounterView CaptureDecisionContextEncounterView(' "$decision_context_source" ||
   ! grep -Fq 'PartyCoordinatorShardIdentity MakeLegacyDecisionContextShardIdentity(' "$decision_context_source" ||
   ! grep -Fq 'DecisionContextHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "DecisionContext.h"' "$decision_context_header_test" ||
   grep -Fq 'PartyCoordinator.h' "$decision_context_header_test"; then
    echo "::error::DecisionContext must keep PartyCoordinator opaque in its public header, with helper implementations owned by the Engine implementation and a standalone header test."
    exit 1
fi
echo "[CoreBoundary] PASS: DecisionContext public header no longer imports the full PartyCoordinator implementation."

# Encounter lifecycle/trace records are detached DTO contracts shared by the
# Coordinator implementation and its observers. Keep them out of the monolithic
# Coordinator header so consumers can own the values without importing policy.
coordinator_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinator.h"
coordinator_event_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorEncounterEvents.h"
coordinator_event_test="$ROOT/src/game/PlayerBots/Engine/tests/PartyCoordinatorEncounterEventsHeaderBoundaryTests.cpp"
partybot_ai_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
if ! grep -Fq '#include "PartyCoordinatorEncounterEvents.h"' "$coordinator_header" ||
   grep -Eq '^enum class EncounterTransitionKind|^struct PartyMemberStateChange|^struct EncounterHeartbeat|^enum class EncounterTraceEventClass|^enum class EncounterTraceAdmission|^struct EncounterTransition' "$coordinator_header" ||
   ! grep -Fq 'enum class EncounterTransitionKind' "$coordinator_event_header" ||
   ! grep -Fq 'struct PartyMemberStateChange' "$coordinator_event_header" ||
   ! grep -Fq 'struct EncounterHeartbeat' "$coordinator_event_header" ||
   ! grep -Fq 'enum class EncounterTraceEventClass' "$coordinator_event_header" ||
   ! grep -Fq 'enum class EncounterTraceAdmission' "$coordinator_event_header" ||
   ! grep -Fq 'struct EncounterTransition' "$coordinator_event_header" ||
   grep -Fq '#include "PartyCoordinator.h"' "$coordinator_event_header" ||
   ! grep -Fq '#include "Engine/PartyCoordinatorEncounterEvents.h"' "$partybot_ai_source" ||
   ! grep -Fq 'PartyCoordinatorEncounterEventsHeaderBoundaryTests.cpp' "$engine_test_runner"; then
    echo "::error::Coordinator encounter/trace DTOs must live in a standalone value header; PartyBotAI must include that contract directly instead of relying on PartyCoordinator.h transitively."
    exit 1
fi
echo "[CoreBoundary] PASS: PartyBot encounter/trace consumers own the detached Coordinator event contract."

# Reservation and threat-reservation rows are detached values shared by Engine
# Actions and the Coordinator implementation. Consumers that construct rows
# must import the DTO contract directly rather than inheriting Coordinator.h.
coordinator_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinator.h"
reservation_types_header="$ROOT/src/game/PlayerBots/Engine/PartyCoordinatorReservationTypes.h"
reservation_types_test="$ROOT/src/game/PlayerBots/Engine/tests/PartyCoordinatorReservationTypesHeaderBoundaryTests.cpp"
resurrect_action_header="$ROOT/src/game/PlayerBots/Engine/ResurrectGroupMemberAction.h"
if ! grep -Fq '#include "PartyCoordinatorReservationTypes.h"' "$coordinator_header" ||
   grep -Eq '^struct Reservation|^struct ThreatReservation' "$coordinator_header" ||
   ! grep -Fq 'struct Reservation' "$reservation_types_header" ||
   ! grep -Fq 'struct ThreatReservation' "$reservation_types_header" ||
   grep -Fq '#include "PartyCoordinator.h"' "$reservation_types_header" ||
   ! grep -Fq '#include "PartyCoordinatorReservationTypes.h"' "$resurrect_action_header" ||
   ! grep -Fq 'PartyCoordinatorReservationTypesHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "PartyCoordinatorReservationTypes.h"' "$reservation_types_test" ||
   grep -Fq 'PartyCoordinator.h' "$reservation_types_test"; then
    echo "::error::Reservation DTOs must live in their own value header; Coordinator and action consumers must include that contract explicitly."
    exit 1
fi
echo "[CoreBoundary] PASS: reservation and threat-reservation DTOs are independent of PartyCoordinator.h."

# Assignment-aware Trigger policies read the complete lease and enum values.
# They must import the detached HostileOwnership value contract directly.
dps_assist_trigger="$ROOT/src/game/PlayerBots/Engine/DpsAssistTrigger.h"
tank_threat_trigger="$ROOT/src/game/PlayerBots/Engine/TankThreatTrigger.h"
assignment_trigger_test="$ROOT/src/game/PlayerBots/Engine/tests/HostileAssignmentTriggerHeaderBoundaryTests.cpp"
if ! grep -Fq '#include "HostileOwnership.h"' "$dps_assist_trigger" ||
   ! grep -Fq '#include "HostileOwnership.h"' "$tank_threat_trigger" ||
   ! grep -Fq 'HostileOwnershipLease assignment;' "$dps_assist_trigger" ||
   ! grep -Fq 'HostileOwnershipLease lease;' "$tank_threat_trigger" ||
   ! grep -Fq 'HostileAssignmentKind::SplitAdd' "$dps_assist_trigger" ||
   ! grep -Fq 'HostileAssignmentKind::MainTankPrimary' "$tank_threat_trigger" ||
   ! grep -Fq 'HostileAssignmentTriggerHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "DpsAssistTrigger.h"' "$assignment_trigger_test" ||
   ! grep -Fq '#include "TankThreatTrigger.h"' "$assignment_trigger_test" ||
   grep -Fq '#include "PartyCoordinator.h"' "$assignment_trigger_test"; then
    echo "::error::Assignment-aware triggers must directly own the detached HostileOwnership value contract and compile independently of PartyCoordinator.h."
    exit 1
fi
echo "[CoreBoundary] PASS: DPS/Tank assignment triggers directly include the HostileOwnership value contract."

# PartySnapshotGroupObservation is a detached value view. It needs the
# Group/Raid observation DTOs but not the reducer's algorithm implementation.
snapshot_group_view_header="$ROOT/src/game/PlayerBots/Engine/PartySnapshotGroupObservation.h"
observation_types_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationTypes.h"
observation_reducer_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationReducer.h"
snapshot_group_view_test="$ROOT/src/game/PlayerBots/Engine/tests/PartySnapshotGroupObservationHeaderBoundaryTests.cpp"
if ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$snapshot_group_view_header" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$snapshot_group_view_header" ||
   ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$observation_reducer_header" ||
   grep -Eq '^enum GroupRaidObservationIssue|^struct GroupRaidObservationMember|^struct GroupRaidObservationPartition|^struct GroupRaidObservation|^enum class GroupRaidReductionResult' "$observation_reducer_header" ||
   ! grep -Fq 'enum GroupRaidObservationIssue' "$observation_types_header" ||
   ! grep -Fq 'struct GroupRaidObservationMember' "$observation_types_header" ||
   ! grep -Fq 'struct GroupRaidObservationPartition' "$observation_types_header" ||
   ! grep -Fq 'struct GroupRaidObservation' "$observation_types_header" ||
   ! grep -Fq 'enum class GroupRaidReductionResult' "$observation_types_header" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$observation_types_header" ||
   ! grep -Fq 'PartySnapshotGroupObservationHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "PartySnapshotGroupObservation.h"' "$snapshot_group_view_test" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$snapshot_group_view_test"; then
    echo "::error::PartySnapshotGroupObservation must own detached Group/Raid observation DTOs without importing the reducer algorithm header."
    exit 1
fi
echo "[CoreBoundary] PASS: PartySnapshot Group/Raid view depends on observation DTOs, not the reducer implementation."

# Storage and assignment consumers need the observation value contract, not the
# reducer algorithms. The registry remains the one consumer that owns reduction.
observation_store_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationStore.h"
assignment_authority_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidAssignmentAuthority.h"
observation_registry_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationRegistry.h"
observation_store_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidObservationStoreHeaderBoundaryTests.cpp"
assignment_authority_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidAssignmentAuthorityHeaderBoundaryTests.cpp"
if ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$observation_store_header" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$observation_store_header" ||
   ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$assignment_authority_header" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$assignment_authority_header" ||
   ! grep -Fq '#include "GroupRaidObservationReducer.h"' "$observation_registry_header" ||
   ! grep -Fq 'GroupRaidObservationStoreHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq 'GroupRaidAssignmentAuthorityHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "GroupRaidObservationStore.h"' "$observation_store_test" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$observation_store_test" ||
   ! grep -Fq '#include "GroupRaidAssignmentAuthority.h"' "$assignment_authority_test" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$assignment_authority_test"; then
    echo "::error::Group/Raid storage and assignment consumers must depend directly on observation DTOs while the registry retains the reducer implementation."
    exit 1
fi
echo "[CoreBoundary] PASS: Group/Raid Store and Assignment Authority consume detached observation DTOs; the Registry retains reducer ownership."

# Observation capacity limits are part of the detached value contract, not
# implementation details of the reducer algorithm header.
if ! grep -Fq 'static std::size_t const MaxGroupRaidMembers = 40;' "$observation_types_header" ||
   ! grep -Fq 'static std::size_t const MaxGroupRaidPartitions = 40;' "$observation_types_header" ||
   grep -Eq '^static std::size_t const MaxGroupRaid(Members|Partitions)' "$observation_reducer_header"; then
    echo "::error::Group/Raid observation capacity limits must be owned by the DTO contract, not the reducer implementation."
    exit 1
fi
echo "[CoreBoundary] PASS: Group/Raid observation capacity limits are owned by the detached DTO contract."

# PartySnapshot stores a Group/Raid observation value and must not import reducer
# algorithms merely to obtain its complete DTO definition.
party_snapshot_header="$ROOT/src/game/PlayerBots/Engine/PartySnapshot.h"
party_snapshot_test="$ROOT/src/game/PlayerBots/Engine/tests/PartySnapshotHeaderBoundaryTests.cpp"
if ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$party_snapshot_header" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$party_snapshot_header" ||
   ! grep -Fq 'PartySnapshotHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "PartySnapshot.h"' "$party_snapshot_test" ||
   grep -Fq 'GroupRaidObservationReducer.h' "$party_snapshot_test"; then
    echo "::error::PartySnapshot must own the Group/Raid observation DTO without importing reducer implementation."
    exit 1
fi
echo "[CoreBoundary] PASS: PartySnapshot depends on detached Group/Raid observation DTOs only."

# Candidate Producer consumes AssignmentCandidate/AuthorizedAssignment and the
# observation DTOs. It does not call or store the Group/Raid Authority.
candidate_producer_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidCandidateProducer.h"
candidate_producer_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidCandidateProducerHeaderBoundaryTests.cpp"
candidate_producer_tests_source="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidCandidateProducerTests.cpp"
if ! grep -Fq '#include "GroupRaidAssignmentTypes.h"' "$candidate_producer_header" ||
   ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$candidate_producer_header" ||
   grep -Fq '#include "GroupRaidAssignmentAuthority.h"' "$candidate_producer_header" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$candidate_producer_header" ||
   ! grep -Fq 'GroupRaidCandidateProducerHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "GroupRaidCandidateProducer.h"' "$candidate_producer_test" ||
   grep -Fq 'GroupRaidAssignmentAuthority.h' "$candidate_producer_test" ||
   ! grep -Fq '#include "GroupRaidAssignmentAuthority.h"' "$candidate_producer_tests_source"; then
    echo "::error::Candidate Producer must depend on detached assignment/observation values, not the Assignment Authority implementation."
    exit 1
fi
echo "[CoreBoundary] PASS: Group/Raid Candidate Producer owns value-type dependencies without the Authority."

# Owner Receipt consumes assignment and observation values. Keep both DTO
# dependencies direct and forbid a reducer implementation dependency.
owner_receipt_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidOwnerReceiptEngine.h"
owner_receipt_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidOwnerReceiptEngineHeaderBoundaryTests.cpp"
if ! grep -Fq '#include "GroupRaidAssignmentTypes.h"' "$owner_receipt_header" ||
   ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$owner_receipt_header" ||
   grep -Fq '#include "GroupRaidObservationReducer.h"' "$owner_receipt_header" ||
   ! grep -Fq 'GroupRaidOwnerReceiptEngineHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "GroupRaidOwnerReceiptEngine.h"' "$owner_receipt_test" ||
   grep -Fq 'GroupRaidObservationReducer.h' "$owner_receipt_test"; then
    echo "::error::Owner Receipt must explicitly own assignment and observation DTOs without importing reducer implementation."
    exit 1
fi
echo "[CoreBoundary] PASS: Owner Receipt explicitly owns detached Group/Raid DTO dependencies."

# Assignment value consumers need stable identities and assignment lifecycle
# contracts, not the full Group/Raid roster/Map contract.
group_raid_contract_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidContract.h"
group_raid_identity_header="$ROOT/src/game/PlayerBots/Engine/GroupRaidIdentityTypes.h"
group_raid_assignment_contract="$ROOT/src/game/PlayerBots/Engine/GroupRaidAssignmentContract.h"
group_raid_assignment_types="$ROOT/src/game/PlayerBots/Engine/GroupRaidAssignmentTypes.h"
identity_boundary_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidIdentityTypesHeaderBoundaryTests.cpp"
assignment_contract_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidAssignmentContractHeaderBoundaryTests.cpp"
assignment_types_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidAssignmentTypesHeaderBoundaryTests.cpp"
if ! grep -Fq '#include "GroupRaidIdentityTypes.h"' "$group_raid_contract_header" ||
   ! grep -Fq '#include "GroupRaidAssignmentContract.h"' "$group_raid_contract_header" ||
   grep -Eq '^struct GroupIdentity|^struct MembershipGeneration|^struct ObservationEpoch|^struct EncounterIdentity|^struct AssignmentId|^struct AssignmentGeneration|^struct MemberBindingGeneration' "$group_raid_contract_header" ||
   grep -Eq '^enum class AssignmentState|^enum class AssignmentEventKind|^struct AssignmentRecord|^struct AssignmentEvent|^inline AssignmentApplyResult ApplyAssignmentEvent' "$group_raid_contract_header" ||
   grep -Fq 'case AssignmentEventKind::' "$group_raid_contract_header" ||
   grep -Fq 'AssignmentDeadlineReached' "$group_raid_contract_header" ||
   ! grep -Fq 'struct GroupIdentity' "$group_raid_identity_header" ||
   ! grep -Fq 'struct MemberBindingGeneration' "$group_raid_identity_header" ||
   grep -Fq '#include "GroupRaidContract.h"' "$group_raid_identity_header" ||
   ! grep -Fq 'enum class AssignmentState' "$group_raid_assignment_contract" ||
   ! grep -Fq 'struct AssignmentRecord' "$group_raid_assignment_contract" ||
   ! grep -Fq 'struct AssignmentEvent' "$group_raid_assignment_contract" ||
   ! grep -Fq '#include "GroupRaidIdentityTypes.h"' "$group_raid_assignment_contract" ||
   grep -Fq '#include "GroupRaidContract.h"' "$group_raid_assignment_contract" ||
   ! grep -Fq '#include "GroupRaidAssignmentContract.h"' "$group_raid_assignment_types" ||
   grep -Fq '#include "GroupRaidContract.h"' "$group_raid_assignment_types" ||
   ! grep -Fq 'GroupRaidIdentityTypesHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq 'GroupRaidAssignmentContractHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq 'GroupRaidAssignmentTypesHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq '#include "GroupRaidIdentityTypes.h"' "$identity_boundary_test" ||
   grep -Fq 'GroupRaidContract.h' "$identity_boundary_test" ||
   ! grep -Fq '#include "GroupRaidAssignmentContract.h"' "$assignment_contract_test" ||
   grep -Fq 'GroupRaidContract.h' "$assignment_contract_test" ||
   ! grep -Fq '#include "GroupRaidAssignmentTypes.h"' "$assignment_types_test" ||
   grep -Fq 'GroupRaidContract.h' "$assignment_types_test"; then
    echo "::error::Group/Raid identity and assignment lifecycle DTOs must be independently owned and compile without the full GroupRaid contract."
    exit 1
fi
echo "[CoreBoundary] PASS: Group/Raid assignment consumers are decoupled from the full roster/map contract."

# Group/Raid source DTOs, cursor algorithms and compatibility aggregation
# have distinct owners. The reducer must import the algorithm contract directly.
group_raid_source_types="$ROOT/src/game/PlayerBots/Engine/GroupRaidSourceObservationTypes.h"
group_raid_source_algorithms="$ROOT/src/game/PlayerBots/Engine/GroupRaidSourceObservationAlgorithms.h"
group_raid_observation_types="$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationTypes.h"
group_raid_source_types_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidSourceObservationTypesHeaderBoundaryTests.cpp"
group_raid_source_algorithms_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidSourceObservationAlgorithmsHeaderBoundaryTests.cpp"
group_raid_reducer="$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationReducer.h"
group_roster_registry="$ROOT/src/game/PlayerBots/Engine/GroupRosterRegistry.h"
group_roster_registry_test="$ROOT/src/game/PlayerBots/Engine/tests/GroupRosterRegistryHeaderBoundaryTests.cpp"
if ! grep -Fq '#include "GroupRaidSourceObservationTypes.h"' "$group_raid_contract_header" ||
   ! grep -Fq '#include "GroupRaidSourceObservationAlgorithms.h"' "$group_raid_contract_header" ||
   ! grep -Fq '#include "GroupRaidAssignmentContract.h"' "$group_raid_contract_header" ||
   ! grep -Fq '#include "GroupRaidSourceObservationTypes.h"' "$group_raid_source_algorithms" ||
   grep -Fq '#include "GroupRaidContract.h"' "$group_raid_source_algorithms" ||
   grep -Fq '#include "GroupRaidAssignmentContract.h"' "$group_raid_source_algorithms" ||
   ! grep -Fq '#include "GroupRaidSourceObservationAlgorithms.h"' "$group_raid_reducer" ||
   ! grep -Fq '#include "GroupRaidObservationTypes.h"' "$group_raid_reducer" ||
   ! grep -Fq '#include "GroupRaidIdentityTypes.h"' "$group_raid_observation_types" ||
   ! grep -Fq '#include "GroupRaidSourceObservationTypes.h"' "$group_raid_observation_types" ||
   grep -Fq '#include "GroupRaidContract.h"' "$group_raid_observation_types" ||
   ! grep -Fq 'struct GroupRosterMember' "$group_raid_source_types" ||
   ! grep -Fq 'struct MapMemberObservation' "$group_raid_source_types" ||
   ! grep -Fq 'struct MapMemberPartitionCursor' "$group_raid_source_types" ||
   grep -Fq 'ApplyGroupRosterObservation(' "$group_raid_source_types" ||
   grep -Fq 'ApplyMapMemberPartitionObservation(' "$group_raid_source_types" ||
   ! grep -Fq 'inline ObservationApplyResult ApplyObservation' "$group_raid_source_algorithms" ||
   ! grep -Fq 'inline MemberBindingApplyResult AdvanceMemberBindingGeneration' "$group_raid_source_algorithms" ||
   ! grep -Fq 'inline bool SameGroupRosterIdentitySet' "$group_raid_source_algorithms" ||
   ! grep -Fq 'inline GroupRosterApplyResult ApplyGroupRosterObservation' "$group_raid_source_algorithms" ||
   ! grep -Fq 'inline MapMemberPartitionApplyResult ApplyMapMemberPartitionObservation' "$group_raid_source_algorithms" ||
   grep -Fq 'inline ObservationApplyResult ApplyObservation' "$group_raid_contract_header" ||
   grep -Fq 'inline MemberBindingApplyResult AdvanceMemberBindingGeneration' "$group_raid_contract_header" ||
   grep -Fq 'inline bool SameGroupRosterIdentitySet' "$group_raid_contract_header" ||
   grep -Fq 'inline GroupRosterApplyResult ApplyGroupRosterObservation' "$group_raid_contract_header" ||
   grep -Fq 'inline MapMemberPartitionApplyResult ApplyMapMemberPartitionObservation' "$group_raid_contract_header" ||
   ! grep -Fq 'GroupRaidSourceObservationTypesHeaderBoundaryTests.cpp' "$engine_test_runner" ||
   ! grep -Fq 'GroupRaidSourceObservationAlgorithmsHeaderBoundaryTests.cpp' "$engine_test_runner" ||
    ! grep -Fq 'GroupRosterRegistryHeaderBoundaryTests.cpp' "$engine_test_runner" ||
    ! grep -Fq '#include "GroupRosterRegistry.h"' "$group_roster_registry_test" ||
    grep -Fq 'GroupRaidContract.h' "$group_roster_registry_test" ||
    ! grep -Fq '#include "GroupRaidSourceObservationAlgorithms.h"' "$group_roster_registry" ||
    grep -Fq '#include "GroupRaidContract.h"' "$group_roster_registry" ||
    grep -Fq '#include "GroupRaidAssignmentContract.h"' "$group_roster_registry" ||
   ! grep -Fq '#include "GroupRaidSourceObservationTypes.h"' "$group_raid_source_types_test" ||
   grep -Fq 'GroupRaidContract.h' "$group_raid_source_types_test" ||
   ! grep -Fq '#include "GroupRaidSourceObservationAlgorithms.h"' "$group_raid_source_algorithms_test" ||
   ! grep -Fq 'using PartyBotEngine::Guid;' "$group_raid_source_algorithms_test" ||
   grep -Fq 'GroupRaidContract.h' "$group_raid_source_algorithms_test"; then
    echo "::error::Group/Raid source observation DTO, algorithm and compatibility header boundaries have drifted."
    exit 1
fi
echo "[CoreBoundary] PASS: Group/Raid source DTOs, pure cursor algorithms and compatibility aggregate have separate direct dependencies."
echo "[CoreBoundary] PASS: GroupRosterRegistry imports the focused source-observation algorithms contract, not the compatibility aggregate or assignment contract."

# F66c proves real Core Smite impact, not level-based spell-hit chance. The
# disposable target must be pinned so randomized template levels cannot cause
# a successful completed cast to produce a zero-damage simulator outcome.
smite_simulator_source="$ROOT/src/game/PlayerBots/Engine/CoreCombatSimulator.cpp"
smite_simulator_runner="$ROOT/tools/partybot-simulator/run-ci.sh"
if ! grep -Fq 'f66cHostile.creature->SetLevel(1u);' "$smite_simulator_source" ||
   ! grep -Fq 'f66cHostileLevelPinned &&' "$smite_simulator_source" ||
   ! grep -Fq 'f66cHostileLevel == 1u && f66cDamageApplied' "$smite_simulator_source" ||
   ! grep -Fq 'f66cHostileLevel = f66cHostile.creature->GetLevel();' "$smite_simulator_source" ||
   grep -Fq 'f66cHostile.creature ? f66cHostile.creature->GetLevel() : 0u' "$smite_simulator_source" ||
   ! grep -Fq 'hostileLevelPinned=1 hostileLevel=1' "$smite_simulator_runner"; then
    echo "::error::F66c must pin its disposable Smite target to level 1 and verify that pin in the Core simulator output."
    exit 1
fi
echo "[CoreBoundary] PASS: F66c Core Smite impact fixture pins hostile level independently of randomized creature templates."

# The legacy PlayerAI movement callback is intentionally retained and is
# distinct from the detached PointMovement observer. Pin its default no-op
# contract, producer ordering, Player guards and the absence of Bot overrides.
player_ai_header="$ROOT/src/game/AI/PlayerAI.h"
point_movement_generator_source="$ROOT/src/game/Movement/PointMovementGenerator.cpp"
partybot_ai_header="$ROOT/src/game/PlayerBots/PartyBotAI.h"
player_bot_ai_header="$ROOT/src/game/PlayerBots/PlayerBotAI.h"
combat_bot_base_ai_header="$ROOT/src/game/PlayerBots/CombatBotBaseAI.h"
player_ai_movementinform_contract="$(sed -n '/virtual void MovementInform(uint32 MovementType/,/virtual void OnPacketReceived/p' "$player_ai_header")"
point_movement_finalize_block="$(sed -n '/void PointMovementGenerator<T>::Finalize(T& unit)/,/^}/p' "$point_movement_generator_source")"
point_movement_player_dispatch="$(sed -n '/void PointMovementGenerator<Player>::MovementInform(Player& player)/,/^}/p' "$point_movement_generator_source")"
point_observer_line="$(grep -nF 'NotifyPointMovementFinished(observation);' <<<"$point_movement_finalize_block" | head -1 | cut -d: -f1)"
legacy_movement_line="$(grep -nF 'MovementInform(unit);' <<<"$point_movement_finalize_block" | head -1 | cut -d: -f1)"
if ! grep -Fq 'virtual void MovementInform(uint32 MovementType, uint32 Data = 0) {}' <<<"$player_ai_movementinform_contract" ||
   ! grep -Fq 'NotifyPointMovementFinished(observation);' <<<"$point_movement_finalize_block" ||
   ! grep -Fq 'MovementInform(unit);' <<<"$point_movement_finalize_block" ||
   [[ -z "$point_observer_line" || -z "$legacy_movement_line" ]] ||
   (( point_observer_line >= legacy_movement_line )) ||
   ! grep -Fq 'if (!player.IsAlive())' <<<"$point_movement_player_dispatch" ||
   ! grep -Fq 'if (player.AI())' <<<"$point_movement_player_dispatch" ||
   ! grep -Fq 'player.AI()->MovementInform(POINT_MOTION_TYPE, m_id);' <<<"$point_movement_player_dispatch" ||
   grep -Fq 'MovementInform' "$partybot_ai_header" ||
   grep -Fq 'MovementInform' "$player_bot_ai_header" ||
   grep -Fq 'MovementInform' "$combat_bot_base_ai_header"; then
    echo "::error::Legacy PlayerAI MovementInform must remain a generic guarded no-op callback after detached PointMovement terminal publication, with no Bot override."
    exit 1
fi
echo "[CoreBoundary] PASS: legacy PlayerAI MovementInform remains distinct from the detached PointMovement observer and follows its guarded Core dispatch."

# Player::Update dispatches a scalar AI tick only for in-world Players, after
# native Unit update and before closing the delayed-teleport allowance.
player_update_source="$ROOT/src/game/Objects/Player.cpp"
player_ai_update_source="$ROOT/src/game/AI/PlayerAI.cpp"
partybot_update_source="$ROOT/src/game/PlayerBots/PartyBotAI.cpp"
playerbot_update_source="$ROOT/src/game/PlayerBots/PlayerBotAI.cpp"
player_update_block="$(sed -n '/void Player::Update(uint32 update_diff, uint32 p_time)/,/^}/p' "$player_update_source")"
player_ai_default_update_block="$(sed -n '/void PlayerAI::UpdateAI(uint32 const/,/^}/p' "$player_ai_update_source")"
partybot_update_block="$(sed -n '/void PartyBotAI::UpdateAI(uint32 const diff)/,/^}/p' "$partybot_update_source")"
playerbot_update_block="$(sed -n '/void PlayerBotAI::UpdateAI(uint32 const diff)/,/^}/p' "$playerbot_update_source")"
unit_update_line="$(grep -nF 'Unit::Update(update_diff, p_time);' <<<"$player_update_block" | head -1 | cut -d: -f1)"
ai_update_line="$(grep -nF 'm_AI->UpdateAI(p_time);' <<<"$player_update_block" | head -1 | cut -d: -f1)"
delay_teleport_line="$(grep -nF 'SetCanDelayTeleport(false);' <<<"$player_update_block" | head -1 | cut -d: -f1)"
if ! grep -Fq 'if (!IsInWorld())' <<<"$player_update_block" ||
   ! grep -Fq 'if (m_AI)' <<<"$player_update_block" ||
   [[ -z "$unit_update_line" || -z "$ai_update_line" || -z "$delay_teleport_line" ]] ||
   (( unit_update_line >= ai_update_line || ai_update_line >= delay_teleport_line )) ||
   ! grep -Fq 'void PlayerAI::UpdateAI(uint32 const /*diff*/)' <<<"$player_ai_default_update_block" ||
   grep -Fq 'PlayerBotMgr' "$player_update_source" ||
   ! grep -Fq 'void PartyBotAI::UpdateAI(uint32 const diff)' <<<"$partybot_update_block" ||
   ! grep -Fq 'void PlayerBotAI::UpdateAI(uint32 const diff)' <<<"$playerbot_update_block"; then
    echo "::error::PlayerAI UpdateAI must remain a generic in-world tick dispatch after Unit::Update and before teleport-delay reset; Host overrides own their tick semantics."
    exit 1
fi
echo "[CoreBoundary] PASS: PlayerAI UpdateAI remains a neutral per-Player tick dispatched after Unit::Update with Bot behavior owned by Host overrides."

# PlayerAI::Remove has distinct ownership paths: base/temporary AI can self-delete,
# while PlayerBotAI only detaches and remains owned by PlayerBotEntry::unique_ptr.
player_remove_source="$ROOT/src/game/Objects/Player.cpp"
player_ai_remove_source="$ROOT/src/game/AI/PlayerAI.cpp"
playerbot_remove_source="$ROOT/src/game/PlayerBots/PlayerBotAI.cpp"
playerbot_ai_header="$ROOT/src/game/PlayerBots/PlayerBotAI.h"
playerbot_mgr_header="$ROOT/src/game/PlayerBots/PlayerBotMgr.h"
playerbot_mgr_source="$ROOT/src/game/PlayerBots/PlayerBotMgr.cpp"
player_destructor_block="$(sed -n '/Player::~Player()/,/^}/p' "$player_remove_source")"
player_remove_ai_block="$(sed -n '/void Player::RemoveAI()/,/^}/p' "$player_remove_source")"
player_remove_temporary_block="$(sed -n '/void Player::RemoveTemporaryAI()/,/^}/p' "$player_remove_source")"
player_controlled_set_block="$(sed -n '/void Player::SetControlledBy(Unit\* pWho)/,/^}/p' "$player_remove_source")"
player_ai_remove_block="$(sed -n '/void PlayerAI::Remove()/,/^}/p' "$player_ai_remove_source")"
playerbot_remove_block="$(sed -n '/void PlayerBotAI::Remove()/,/^}/p' "$playerbot_remove_source")"
playerbot_delete_block="$(sed -n '/bool PlayerBotMgr::DeleteBot(std::map<uint64/,/^}/p' "$playerbot_mgr_source")"
player_controlled_update_block="$(sed -n '/void PlayerControlledAI::UpdateAI(/,/^}/p' "$player_ai_remove_source")"
if ! grep -Fq 'RemoveAI();' <<<"$player_destructor_block" ||
   ! grep -Fq 'm_AI->Remove();' <<<"$player_remove_ai_block" ||
   ! grep -Fq 'RemoveAI();' <<<"$player_remove_temporary_block" ||
   ! grep -Fq 'me->SetAI(nullptr);' <<<"$player_ai_remove_block" ||
   ! grep -Fq 'delete this;' <<<"$player_ai_remove_block" ||
   ! grep -Fq 'if (me->AI() == this)' <<<"$playerbot_remove_block" ||
   ! grep -Fq 'me->SetAI(nullptr);' <<<"$playerbot_remove_block" ||
   ! grep -Fq 'me = nullptr;' <<<"$playerbot_remove_block" ||
   grep -Fq 'delete this;' <<<"$playerbot_remove_block" ||
   ! grep -Fq 'virtual ~PlayerBotAI() override' "$playerbot_ai_header" ||
   ! grep -Fq 'Remove();' "$playerbot_ai_header" ||
   ! grep -Fq 'std::unique_ptr<PlayerBotAI> ai;' "$playerbot_mgr_header" ||
   ! grep -Fq 'OnBotLogout(iter->second.get());' <<<"$playerbot_delete_block" ||
   grep -Fq 'delete ' <<<"$playerbot_delete_block" ||
   ! grep -Fq 'if (!sessionAI || sessionAI != m_AI)' <<<"$player_controlled_set_block" ||
   ! grep -Fq 'delete m_AI;' <<<"$player_controlled_set_block" ||
   ! grep -Fq 'm_AI = nullptr;' <<<"$player_controlled_set_block" ||
   ! grep -Fq 'RemoveAI();' <<<"$player_controlled_update_block"; then
    echo "::error::PlayerAI Remove must preserve base self-delete, PlayerBotAI entry ownership, temporary-control detachment and Manager-owned destruction semantics."
    exit 1
fi
echo "[CoreBoundary] PASS: PlayerAI Remove preserves distinct Core self-deletion and PlayerBotEntry-owned AI lifetime paths."
