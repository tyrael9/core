#ifndef _PLAYERBOTMGR_H
#define _PLAYERBOTMGR_H

#include "Common.h"
#include "Policies/Singleton.h"
#include "Database/DatabaseEnv.h"
#include "PlayerBotAI.h"
#include "SessionOwnedAIContext.h"
#include "WorldSessionPolicy.h"
#include "Server/WorldLifecycleService.h"
#include "BattleGroundDefines.h"

#include <vector>
#include <memory>

class PlayerBotAI;
class WorldSession;
class Player;

enum PlayerBotAutoEquip
{
    PLAYER_BOT_AUTO_EQUIP_STARTING_GEAR = 0,
    PLAYER_BOT_AUTO_EQUIP_RANDOM_GEAR = 1,
    PLAYER_BOT_AUTO_EQUIP_PREMADE_GEAR = 2,
};

enum PlayerBotState
{
    PB_STATE_OFFLINE,
    PB_STATE_LOADING,
    PB_STATE_ONLINE
};

struct PlayerBotEntry : public SessionOwnedAIContext
{
    uint64 playerGUID;
    std::string name;
    uint32 accountId;

    uint32 chance;
    uint8 state; //Online, in queue or offline
    bool isChatBot; // bot des joueurs en discussion via le site.
    bool customBot; // Enabled even if PlayerBot system disabled (AutoTesting system for example)
    bool requestRemoval;
    std::unique_ptr<PlayerBotAI> ai;

    PlayerBotEntry(uint64 guid, uint32 account, uint32 chance_): playerGUID(guid), accountId(account), chance(chance_), state(PB_STATE_OFFLINE), isChatBot(false), customBot(false), requestRemoval(false), ai(nullptr)
    {}
    PlayerBotEntry(): playerGUID(0), accountId(0), chance(100.0f), state(PB_STATE_OFFLINE), isChatBot(false), customBot(false), requestRemoval(false), ai(nullptr)
    {}

    PlayerAI* GetPlayerAI() const override { return ai.get(); }
    bool IsOffline() const override { return state == PB_STATE_OFFLINE; }
    void RequestRemoval() override { requestRemoval = true; }
};

struct PlayerBotStats
{
    /* Stats */
    uint32 onlineCount;
    uint32 loadingCount;
    uint32 totalBots;
    uint32 onlineChat;

    /* Config */
    uint32 confMaxOnline;
    uint32 confMinOnline;
    uint32 confRandomBotsRefresh;
    uint32 confUpdateDiff;

    PlayerBotStats() 
    : onlineCount(0), loadingCount(0), totalBots(0), onlineChat(0),
    confMaxOnline(0), confMinOnline(0), confRandomBotsRefresh(0), confUpdateDiff(0) {}
};


class PlayerBotMgr : public WorldSessionPolicy, public WorldLifecycleService
{
    public:
        PlayerBotMgr();
        ~PlayerBotMgr();

        void Load();

        void OnWorldConfigLoaded() override;
        void OnWorldDataLoaded() override;
        void OnWorldUpdate(uint32 diff) override;
        void OnWorldMapUpdateStarting() override;
        void OnWorldMapUpdateFinished() override;
        void OnWorldShutdown() override;


        bool AddBot(PlayerBotAI* ai);
        bool AddBot(uint32 playerGuid, bool chatBot = false, PlayerBotAI* pAI = nullptr);
        bool DeleteBot(std::map<uint64, std::shared_ptr<PlayerBotEntry>>::iterator iter);
        bool DeleteBot(uint32 playerGuid);

        bool AddRandomBot();

        void AddBattleBot(BattleGroundQueueTypeId queueType, Team botTeam, uint32 botLevel, bool temporary);
        void DeleteBattleBots();

        void DeleteAll();
        void AddAllBots();


        bool CanSavePlayerData(bool hasSessionOwnedContext) const override;
        bool CanLoadCharacterForSession(uint32 playerGuid, uint32 databaseAccountId,
                                        uint32 sessionAccountId,
                                        bool hasSessionOwnedContext) const override;
        bool CanReceiveBattlegroundReward(uint32 playerGuid,
                                          bool hasSessionOwnedContext) const override;
        bool ShouldKeepSessionAlive(uint32 accountId, bool hasSessionOwnedContext,
                                    bool sessionOwnedContextOffline) const override;
        bool CanProcessPacketsWithoutSocket(uint32 playerGuid) const override;
        bool ShouldIncludeSessionOwnedPlayersInWhoList() const override { return m_confShowInWhoList; }
        bool IsPermanentBot(uint32 playerGuid);
        bool IsSavingAllowed() const { return m_confAllowSaving; }
        uint32 GetMaxPartyBots() const { return m_confMaxPartyBots; }
        bool SkipPartyBotChecks() const { return m_confSkipPartyBotChecks; }
        uint32 GetPartyBotAutoEquipMode() const { return m_confPartyBotAutoEquip; }
        uint32 GetBattleBotAutoEquipMode() const { return m_confBattleBotAutoEquip; }
        uint32 GetRandomGearLevelDifference() const { return m_confRandomGearLevelDifference; }

        PlayerBotStats& GetStats(){ return m_stats; }
        void Start() { m_confEnableRandomBots = true; }
    private:
        bool ForceAccountConnection(uint32 accountId, bool hasSessionOwnedContext,
                                    bool sessionOwnedContextOffline) const;
        bool IsChatBot(uint32 playerGuid) const;
        uint32 GenBotAccountId() { return ++m_maxAccountId; }
        void LoadConfig();
        bool AddOrRemoveBot();
        bool DeleteRandomBot();
        // Retire PartyBot-owned observers and actors after world updates stop.
        // World calls this once before kicking ordinary Player sessions.
        void Shutdown();
        // Flush map-owned PartyBot encounter boundaries after world updates stop.
        void FlushEncounterTracesForShutdown();
    protected:
        // Testable Host lifecycle hooks stay subclass-only, not public API.
        void Update(uint32 diff);
        void OnBotLogout(PlayerBotEntry *e);
        void OnBotLogin(PlayerBotEntry *e);
        void AddTempBot(uint32 account, uint32 time);
        void RefreshTempBot(uint32 account);
        bool LoadBotRosterFromDatabase();
        void LoadHostConfig();

        // How long since last update?
        uint32 m_elapsedTime;
        uint32 m_lastBotsRefresh;
        uint32 m_lastUpdate;
        uint32 m_totalChance;
        uint32 m_maxAccountId;
        time_t m_lastBattleBotQueueUpdate;

        std::map<uint64 /*pl guid*/, std::shared_ptr<PlayerBotEntry>> m_bots;
        std::map<uint32 /*account*/, uint32> m_tempBots;
        PlayerBotStats m_stats;

        uint32 m_confMinRandomBots;
        uint32 m_confMaxRandomBots;
        uint32 m_confRandomBotsRefresh;
        uint32 m_confUpdateDiff;
        bool m_confAllowSaving;
        bool m_confDebug;
        bool m_confEnableRandomBots;
        bool m_confBattleBotAutoJoin;
        bool m_confShowInWhoList;
        uint32 m_confMaxPartyBots;
        bool m_confSkipPartyBotChecks;
        uint32 m_confPartyBotAutoEquip;
        uint32 m_confBattleBotAutoEquip;
        uint32 m_confRandomGearLevelDifference;
};

#define sPlayerBotMgr MaNGOS::Singleton<PlayerBotMgr>::Instance()
#endif
