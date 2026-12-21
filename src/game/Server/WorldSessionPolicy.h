#ifndef MANGOS_WORLD_SESSION_POLICY_H
#define MANGOS_WORLD_SESSION_POLICY_H

#include "Common.h"

// Optional, domain-neutral server policy attached to each WorldSession by
// the World host. The Core passes only copied scalar facts; policy implementations
// must not retain a Session reference or call back into generic gameplay code.
// Implementations are queried from the World/session update thread and must
// outlive all attached sessions.
class WorldSessionPolicy
{
    public:
        virtual ~WorldSessionPolicy() = default;

        virtual bool CanSavePlayerData(bool hasSessionOwnedContext) const = 0;
        virtual bool ShouldKeepSessionAlive(uint32 accountId, bool hasSessionOwnedContext,
                                            bool sessionOwnedContextOffline) const = 0;
        virtual bool CanProcessPacketsWithoutSocket(uint32 playerGuid) const = 0;

        // These are separate, domain-neutral capabilities: whether an item
        // spell is client-originated, whether a character/account pair may be
        // loaded, and whether character identity mutation is allowed.
        virtual bool ShouldMarkItemUseSpellClientStarted(
            uint32 /*playerGuid*/, bool hasSessionOwnedContext) const
        {
            return !hasSessionOwnedContext;
        }
        virtual bool CanLoadCharacterForSession(
            uint32 /*playerGuid*/, uint32 databaseAccountId,
            uint32 sessionAccountId, bool /*hasSessionOwnedContext*/) const
        {
            return databaseAccountId == sessionAccountId;
        }
        virtual bool CanChangeCharacterRace(
            uint32 /*playerGuid*/, bool hasSessionOwnedContext) const
        {
            return !hasSessionOwnedContext;
        }
        virtual bool CanReceiveBattlegroundReward(
            uint32 /*playerGuid*/, bool /*hasSessionOwnedContext*/) const
        {
            return true;
        }

        // Global visibility preference for players attached to a host-owned AI
        // context. Callers copy this scalar before dispatching async work.
        virtual bool ShouldIncludeSessionOwnedPlayersInWhoList() const { return false; }
};

#endif
