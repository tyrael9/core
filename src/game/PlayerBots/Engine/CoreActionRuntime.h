#ifndef MANGOS_PARTYBOT_CORE_ACTION_RUNTIME_H
#define MANGOS_PARTYBOT_CORE_ACTION_RUNTIME_H

#include "DecisionTypes.h"
#include "SpellActionCorrelation.h"

class Map;
class Player;
class Unit;

namespace PartyBotEngine
{
struct DecisionContext;

enum class CoreActionResolveStatus : std::uint8_t
{
    Resolved,
    MissingActor,
    ActorSnapshotMismatch,
    ActorOutOfWorld,
    MissingMap,
    SnapshotMapMismatch,
    SnapshotInstanceMismatch,
    EncounterScopeMismatch,
    TargetNotFound,
    TargetOutOfWorld,
    TargetMapMismatch,
    TargetInstanceMismatch
};

// Raw Core pointers are an ephemeral map-thread view only. CoreAction must not
// retain this object or any contained pointer after its synchronous Execute.
struct CoreActionResolution
{
    CoreActionResolveStatus status = CoreActionResolveStatus::MissingActor;
    Player* actor = nullptr;
    Unit* target = nullptr;
    Map* map = nullptr;
    char const* reason = "core_action_actor_missing";

    bool IsResolved() const { return status == CoreActionResolveStatus::Resolved; }
};

enum class CoreFollowActionStatus : std::uint8_t
{
    Ready, Started, Impossible, Useless, Unavailable, Failed
};

// The Engine sends only identity and formation values across this boundary.
struct CoreFollowActionResult
{
    CoreFollowActionStatus status = CoreFollowActionStatus::Unavailable;
    char const* reason = "follow_party_member_host_capability_unavailable";
};

class CoreActionRuntime
{
public:
    virtual ~CoreActionRuntime() {}
    virtual CoreActionResolution ResolveUnitContext(
        DecisionContext const& context, Guid targetGuid) const = 0;

    // The Engine resolves formation policy to scalar movement parameters.
    // The host only validates live Core state and dispatches the ordinary command.
    virtual CoreFollowActionResult InspectFollowPartyMember(
        DecisionContext const&, Guid, std::uint8_t) const { return {}; }
    virtual CoreFollowActionResult StartFollowPartyMember(
        DecisionContext const&, Guid, std::uint8_t, float, float) { return {}; }

    // Resolve the Engine association for a Core-owned SpellRuntimeId without
    // exposing the PartyBot observer registry to Engine actions. Implementations
    // must validate the actor against their current owning-Map binding.
    virtual bool CopySpellActionCorrelation(
        CoreRuntime::SpellRuntimeId, Guid, SpellActionCorrelation&) const
    { return false; }

    // Bridge-owned correlation for a generic Core movement request. The Core
    // receives only its opaque request identity, never Engine Action/Encounter IDs.
    virtual bool BindPointMovementRequest(
        DecisionContext const&, Guid, ActionId, std::uint64_t,
        std::uint64_t, std::uint32_t, float) { return false; }
    virtual void CancelPointMovementRequest(
        DecisionContext const&, std::uint64_t) {}
    virtual bool OwnsPointMovementRequest(
        DecisionContext const&, Guid, std::uint64_t, std::uint32_t) const
    { return false; }

    // A direct MainTank-assist intent is bound to that member's observed
    // victim. Hosts must re-resolve Group membership and live victim before
    // Select/Attack; the default fails closed.
    virtual char const* GetDpsMainTankAssistPreflightRejectionReason(
        DecisionContext const&, Guid, Guid) const
    {
        return "dps_assist_main_tank_live_preflight_unavailable";
    }

    // Optional host capability used by the Engine's generic group-resurrection
    // action. Core/PartyBotAI owns spellbook and class-specific cast checks.
    virtual std::uint32_t GetResurrectionSpellId() const { return 0; }
    virtual bool CanResurrectGroupMember(
        DecisionContext const&, Guid, std::uint32_t) const { return false; }
    virtual bool StartGroupResurrection(
        DecisionContext const&, Guid, std::uint32_t) { return false; }

    // The initial Priest direct-heal vertical slice is deliberately optional.
    // Hosts that do not implement it remain fail-closed.
    virtual ThreatImpactEstimate EstimateDirectHealThreatImpact(
        DecisionContext const&, Guid, std::uint32_t) const
    {
        ThreatImpactEstimate estimate;
        estimate.reason = "core_direct_heal_threat_estimator_unavailable";
        return estimate;
    }
    virtual bool CanCastDirectHeal(
        DecisionContext const&, Guid, std::uint32_t) const { return false; }
    virtual bool StartDirectHeal(
        DecisionContext const&, Guid, std::uint32_t, ActionId) { return false; }

    // F66j: the first direct-damage CoreAction is deliberately limited to
    // Priest Smite (585) on the current Main Tank assist target. Hosts that do
    // not implement all live checks remain fail-closed.
    virtual ThreatImpactEstimate EstimateDirectDamageThreatImpact(
        DecisionContext const&, Guid, Guid, std::uint32_t) const
    {
        ThreatImpactEstimate estimate;
        estimate.reason = "core_direct_damage_threat_estimator_unavailable";
        return estimate;
    }
    virtual bool CanCastDirectDamage(
        DecisionContext const&, Guid, Guid, std::uint32_t) const { return false; }
    virtual bool StartDirectDamage(
        DecisionContext const&, Guid, Guid, std::uint32_t,
        ActionId, ThreatActionId) { return false; }

    // F66m: one explicitly supported, single-target Mage Polymorph action.
    // Hosts that do not validate the live target and own an exact reservation
    // remain fail-closed.
    virtual bool CanCastCrowdControl(
        DecisionContext const&, Guid, std::uint32_t) const { return false; }
    virtual bool StartCrowdControl(
        DecisionContext const&, Guid, std::uint32_t, ActionId) { return false; }

    // F62b: the first class-specific Tank spell adapter is Vanilla Warrior
    // Taunt (355). Hosts that do not implement the live Core preflight remain
    // fail-closed; the snapshot alone can never authorize a cast.
    virtual bool CanCastWarriorTaunt(
        DecisionContext const&, Guid, std::uint32_t) const { return false; }
    // Read-only diagnostic companion for Shadow mode. A null result means the
    // same live Core preflight used by TankTauntAction currently passes.
    // Hosts may return a stable reason code without performing any cast.
    virtual char const* GetWarriorTauntPreflightRejectionReason(
        DecisionContext const& context, Guid targetGuid, std::uint32_t spellId) const
    {
        return CanCastWarriorTaunt(context, targetGuid, spellId)
            ? nullptr : "warrior_taunt_live_preflight_rejected";
    }
    virtual bool StartWarriorTaunt(
        DecisionContext const&, Guid, std::uint32_t) { return false; }

    // F63a: Vanilla Warrior Last Stand is a caster-self defensive action.
    // Hosts without exact live Core validation remain fail-closed.
    virtual char const* GetWarriorLastStandPreflightRejectionReason(
        DecisionContext const&, Guid, std::uint32_t) const
    {
        return "warrior_last_stand_live_preflight_unavailable";
    }
    virtual bool StartWarriorLastStand(
        DecisionContext const&, Guid, std::uint32_t) { return false; }

    // F63b2 Shield Block host capability; default remains fail-closed.
    virtual char const* GetWarriorShieldBlockPreflightRejectionReason(DecisionContext const&, Guid, std::uint32_t) const
    { return "warrior_shield_block_live_preflight_unavailable"; }
    virtual bool StartWarriorShieldBlock(DecisionContext const&, Guid, std::uint32_t) { return false; }

    // F63b3 Shield Wall host capability; default keeps unsupported hosts fail-closed.
    virtual char const* GetWarriorShieldWallPreflightRejectionReason(
        DecisionContext const&, Guid, std::uint32_t) const
    { return "warrior_shield_wall_live_preflight_unavailable"; }
    virtual bool StartWarriorShieldWall(DecisionContext const&, Guid, std::uint32_t) { return false; }
};
}

#endif
