#ifndef MANGOS_PLAYER_DAMAGE_OBSERVER_H
#define MANGOS_PLAYER_DAMAGE_OBSERVER_H
#include <cstdint>

// Generic, read-only facts emitted after Core has applied damage to a Player.
// This interface deliberately contains no PlayerBots/Engine types or policy.
struct PlayerDamageObservation
{
    std::uint64_t victimGuid = 0;
    std::uint64_t attackerGuid = 0;
    std::uint32_t groupId = 0;
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint32_t damageAmount = 0;
    std::uint32_t healthBefore = 0;
    std::uint32_t healthAfter = 0;
    std::uint32_t spellId = 0;
    std::uint32_t occurredAtMs = 0;
    std::uint32_t physicalMitigationAmount = 0;
    std::uint32_t absorbedAmount = 0;
    std::int32_t resistedAmount = -1;
    std::uint32_t spellAbsorbedAmount = 0;
    std::int32_t spellResistedAmount = -1;
    std::uint32_t periodicAbsorbedAmount = 0;
    std::int32_t periodicResistedAmount = -1;
    std::uint8_t damageType = 0;
    bool mitigationDetailsKnown = false;
    bool spellMitigationDetailsKnown = false;
    bool periodicMitigationDetailsKnown = false;
};

// Observers run synchronously on the Player's owning Map thread. Register
// during single-threaded world initialization and unregister after Map workers
// have joined. Callbacks copy values only, do not alter gameplay, and retain no
// Core pointers. Exceptions are swallowed so telemetry cannot abort damage.
class PlayerDamageObserver
{
public:
    virtual ~PlayerDamageObserver() = default;
    virtual void OnPlayerDamageObserved(PlayerDamageObservation const& event) = 0;
};

bool RegisterPlayerDamageObserver(PlayerDamageObserver* observer);
bool UnregisterPlayerDamageObserver(PlayerDamageObserver* observer);
void NotifyPlayerDamageObservers(PlayerDamageObservation const& event);

#endif
