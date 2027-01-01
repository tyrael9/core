#ifndef MANGOS_PARTYBOT_ENCOUNTER_PROVIDER_CATALOG_H
#define MANGOS_PARTYBOT_ENCOUNTER_PROVIDER_CATALOG_H

#include "ZulGurub/MandokirWatchProvider.h"

#include <cstdint>
#include <map>
#include <mutex>
#include <tuple>

namespace PartyBotEngine {
namespace EncounterContent {

class EncounterProviderCatalog
{
public:
    static EncounterProviderCatalog& Instance()
    {
        static EncounterProviderCatalog catalog;
        return catalog;
    }

    bool BuildHardActionConstraints(
        std::uint32_t groupId, std::uint32_t mapId,
        std::uint32_t instanceId, PartySnapshot const& snapshot,
        std::uint64_t encounterId, std::uint32_t nowMs,
        HardActionConstraintSet& constraints)
    {
        constraints = HardActionConstraintSet();
        if (!groupId || snapshot.groupId != groupId ||
            snapshot.mapId != mapId || snapshot.instanceId != instanceId ||
            !snapshot.epoch)
            return false;

        std::lock_guard<std::mutex> lock(m_mutex);
        Key const key(groupId, mapId, instanceId,
                      snapshot.groupIdentity.generation);
        if (!encounterId)
        {
            m_sessions.erase(key);
            return true;
        }
        Prune(nowMs);
        auto found = m_sessions.find(key);
        if (found == m_sessions.end())
        {
            if (m_sessions.size() >= MaxSessions)
                return false;
            found = m_sessions.emplace(key, Session()).first;
        }

        Session& session = found->second;
        if (session.encounterId != encounterId)
        {
            session.provider.Reset();
            session.encounterId = encounterId;
        }
        session.lastTouchedAtMs = nowMs;
        return session.provider.Build(snapshot, encounterId, nowMs, constraints);
    }

    void ResetForTests()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_sessions.clear();
    }

private:
    using Key = std::tuple<std::uint32_t, std::uint32_t,
                           std::uint32_t, std::uint64_t>;
    struct Session
    {
        std::uint64_t encounterId = 0;
        std::uint32_t lastTouchedAtMs = 0;
        ZulGurub::MandokirWatchProvider provider;
    };

    static std::uint32_t const MaxSessions = 64u;
    static std::uint32_t const IdleSessionLifetimeMs = 60000u;

    void Prune(std::uint32_t nowMs)
    {
        for (auto it = m_sessions.begin(); it != m_sessions.end();)
        {
            if (static_cast<std::uint32_t>(
                    nowMs - it->second.lastTouchedAtMs) >=
                IdleSessionLifetimeMs)
                it = m_sessions.erase(it);
            else
                ++it;
        }
    }

    std::mutex m_mutex;
    std::map<Key, Session> m_sessions;
};

} // namespace EncounterContent
} // namespace PartyBotEngine

#endif
