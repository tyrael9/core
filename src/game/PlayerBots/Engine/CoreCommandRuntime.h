#ifndef MANGOS_PARTYBOT_CORE_COMMAND_RUNTIME_H
#define MANGOS_PARTYBOT_CORE_COMMAND_RUNTIME_H

#include "DecisionTypes.h"
#include "SpellActionCorrelation.h"

namespace PartyBotEngine
{
struct CoreCommandContext;
struct CoreCommandActorIdentity;
struct CoreCommandResurrectionIdentity;
struct CoreCommandGroupMemberIdentity;
struct CoreCommandGroupResurrectionIdentity;
struct CoreCommandMovementIdentity;

enum class CoreFollowActionStatus : std::uint8_t
{
    Ready, Started, Impossible, Useless, Unavailable, Failed
};

// Each command receives the narrowest detached value contract needed by its host.
struct CoreFollowActionResult
{
    CoreFollowActionStatus status = CoreFollowActionStatus::Unavailable;
    char const* reason = "follow_party_member_host_capability_unavailable";
};

struct CoreCommandResult
{
    ActionResult result = ActionResult::Impossible;
    char const* reason = "core_command_capability_unavailable";
};

class CoreCommandRuntime
{
public:
    virtual ~CoreCommandRuntime() {}
    // The Engine resolves formation policy to scalar movement parameters.
    // The host only validates live Core state and dispatches the ordinary command.
    virtual CoreFollowActionResult InspectFollowPartyMember(
        CoreCommandActorIdentity const&, CoreCommandGroupMemberIdentity const&,
        std::uint8_t) const { return {}; }
    virtual CoreFollowActionResult StartFollowPartyMember(
        CoreCommandActorIdentity const&, CoreCommandGroupMemberIdentity const&,
        std::uint8_t, float, float) { return {}; }

    // Stop only the current follow whose live target matches the snapshot GUID.
    virtual CoreCommandResult InspectStopFollowing(CoreCommandActorIdentity const&, Guid) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "stop_following_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartStopFollowing(CoreCommandActorIdentity const&, Guid)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "stop_following_command_unavailable";
        return result;
    }

    // Request native Distancing away from the established current victim.
    // Engine supplies only the victim GUID and requested distance. Core remains
    // responsible for native destination pathing, generator stacking and restore.
    virtual CoreCommandResult InspectMoveDistance(
        CoreCommandActorIdentity const&, CoreCommandMovementIdentity const&,
        Guid, float) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "move_distance_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartMoveDistance(
        CoreCommandActorIdentity const&, CoreCommandMovementIdentity const&,
        Guid, float)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "move_distance_command_unavailable";
        return result;
    }

    // Start native Chase movement toward the established current victim.
    // Engine supplies the victim GUID and scalar movement geometry only.
    // The owning-Map host owns live validation and the ordinary MoveChase call.
    virtual CoreCommandResult InspectChaseTarget(
        CoreCommandActorIdentity const&, CoreCommandMovementIdentity const&,
        Guid, float, float) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "chase_target_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartChaseTarget(
        CoreCommandActorIdentity const&, CoreCommandMovementIdentity const&,
        Guid, float, float)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "chase_target_command_unavailable";
        return result;
    }

    // Cancel a native Chase only while it still targets the Bot's live victim.
    // The host owns Chase/Follow stack inspection, movement expiry and combat-state
    // postconditions; Engine transports detached actor identity plus expected victim GUID.
    virtual CoreCommandResult InspectStopChase(
        CoreCommandActorIdentity const&, Guid) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "stop_chase_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartStopChase(
        CoreCommandActorIdentity const&, Guid)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "stop_chase_command_unavailable";
        return result;
    }

    // Expire a native Chase only when it still targets the captured stale GUID
    // and the Bot's live victim still matches the separately captured victim GUID.
    // Engine transports detached actor identity plus those two snapshot GUIDs.
    virtual CoreCommandResult InspectStopStaleChase(
        CoreCommandActorIdentity const&, Guid, Guid) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "stop_stale_chase_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartStopStaleChase(
        CoreCommandActorIdentity const&, Guid, Guid)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "stop_stale_chase_command_unavailable";
        return result;
    }

    // Face the already-selected hostile using Core's native orientation spline.
    // Engine supplies detached actor identity and the selected hostile GUID;
    // the owning-Map host resolves and validates all live Core state.
    virtual CoreCommandResult InspectFaceTarget(
        CoreCommandActorIdentity const&, Guid) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "face_target_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartFaceTarget(
        CoreCommandActorIdentity const&, Guid)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "face_target_command_unavailable";
        return result;
    }

    // Resolve the Engine association for a Core-owned SpellRuntimeId without
    // exposing the PartyBot observer registry to Engine actions. Implementations
    // must validate the actor against their current owning-Map binding.
    virtual bool CopySpellActionCorrelation(
        CoreRuntime::SpellRuntimeId, Guid, SpellActionCorrelation&) const
    { return false; }

    // Revalidate and cancel only the exact Engine-owned current Spell
    // represented by the value snapshot. Opaque Core runtime identity and
    // borrowed gameplay objects remain inside the owning-Map host; Engine
    // transports a requested spell ID plus detached actor/cast identity values.
    virtual CoreCommandResult InspectCancelOwnCast(
        CoreCommandActorIdentity const&, std::uint32_t,
        CoreCommandCastIdentity const&) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "cancel_own_cast_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartCancelOwnCast(
        CoreCommandActorIdentity const&, std::uint32_t,
        CoreCommandCastIdentity const&)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "cancel_own_cast_command_unavailable";
        return result;
    }

    // Self-resurrection is a self-only command; Group/Raid corpse policy is
    // value-only, while the owning-Map host validates and invokes local Core APIs.
    virtual CoreCommandResult InspectAutoResurrectSelf(CoreCommandResurrectionIdentity const&) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "auto_resurrect_self_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartAutoResurrectSelf(CoreCommandResurrectionIdentity const&)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "auto_resurrect_self_command_unavailable";
        return result;
    }

    // Bridge-owned correlation for a generic Core movement request. The Core
    // receives only its opaque request identity, never Engine Action/Encounter IDs.
    virtual bool BindPointMovementRequest(
        CoreCommandContext const&, Guid, ActionId, std::uint64_t,
        std::uint64_t, std::uint32_t, float) { return false; }
    virtual void CancelPointMovementRequest(std::uint64_t) {}
    virtual bool OwnsPointMovementRequest(
        CoreCommandContext const&, Guid, std::uint64_t, std::uint32_t) const
    { return false; }

    // Dismount only for the exact selected hostile captured by Engine policy.
    // The owning-Map host re-resolves the GUID, repeats all live mount/target/
    // attackability/control/cast checks, and alone calls Player::Unmount().
    virtual CoreCommandResult InspectDismountForCombat(
        CoreCommandActorIdentity const&, Guid) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "dismount_for_combat_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartDismountForCombat(
        CoreCommandActorIdentity const&, Guid)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "dismount_for_combat_command_unavailable";
        return result;
    }

    // Start native Core Point movement from a value-only request. The Bot host
    // owns Action/Encounter/request correlation and binds the opaque Core request
    // identity before invoking MovePointWithObservation.
    virtual CoreCommandResult InspectMovePoint(
        CoreCommandContext const&, ActionId, std::uint32_t,
        float, float, float, float, float, float) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "move_point_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartMovePoint(
        CoreCommandContext const&, ActionId, std::uint32_t,
        float, float, float, float, float, float)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "move_point_command_unavailable";
        return result;
    }

    // Cancel only the exact Engine-owned point-movement request represented by
    // the current value snapshot. The owning-Map host revalidates request and
    // generator identity immediately before invoking native MotionMaster expiry.
    virtual CoreCommandResult InspectStopPointMovement(
        CoreCommandContext const&, Guid, std::uint64_t, std::uint32_t) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "stop_point_movement_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartStopPointMovement(
        CoreCommandContext const&, Guid, std::uint64_t, std::uint32_t)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "stop_point_movement_command_unavailable";
        return result;
    }

    // A direct MainTank-assist intent is bound to that member's observed
    // victim. Hosts must re-resolve Group membership and live victim before
    // Select/Attack; the default fails closed.
    virtual char const* GetDpsMainTankAssistPreflightRejectionReason(
        CoreCommandActorIdentity const&, std::uint32_t, Guid, Guid) const
    {
        return "dps_assist_main_tank_live_preflight_unavailable";
    }

    // Start native auto-attack against the already-selected hostile. Engine
    // passes only value IDs; the owning-Map host rechecks selection, MainTank
    // assist ownership, live CC/attackability and Core's Attack postconditions.
    virtual CoreCommandResult InspectAttackTarget(
        CoreCommandActorIdentity const&, std::uint32_t, Guid, Guid) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "attack_target_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartAttackTarget(
        CoreCommandActorIdentity const&, std::uint32_t, Guid, Guid)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "attack_target_command_unavailable";
        return result;
    }

    // Select a value-snapshot hostile through a GUID-only host command. The
    // host re-resolves and validates the live target immediately before mutation.
    virtual char const* GetSelectHostileTargetPreflightRejectionReason(
        CoreCommandActorIdentity const&, Guid) const
    {
        return "select_hostile_target_live_preflight_unavailable";
    }
    virtual bool StartSelectHostileTarget(CoreCommandActorIdentity const&, Guid)
    { return false; }

    // Clear an idle Bot's stale selection without exposing Player/Unit objects.
    // The host repeats the complete live preflight immediately before mutation.
    virtual char const* GetClearIdleTargetPreflightRejectionReason(
        CoreCommandActorIdentity const&, Guid) const
    {
        return "clear_idle_target_live_preflight_unavailable";
    }
    virtual bool StartClearIdleTarget(CoreCommandActorIdentity const&, Guid)
    { return false; }

    // Clear a stale selection while another encounter victim remains active.
    // Only the selected GUID crosses this boundary; the host preserves victim,
    // melee/combat state, attacker references and threat.
    virtual CoreCommandResult InspectClearStaleTarget(
        CoreCommandActorIdentity const&, Guid expectedSelectionGuid,
        Guid expectedVictimGuid, bool expectedInCombat) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "clear_stale_target_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartClearStaleTarget(
        CoreCommandActorIdentity const&, Guid expectedSelectionGuid,
        Guid expectedVictimGuid, bool expectedInCombat)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "clear_stale_target_command_unavailable";
        return result;
    }

    // Exact-victim melee stop: Engine carries detached actor identity and the
    // expected victim GUID; the owning-Map host owns every live-state check.
    virtual CoreCommandResult InspectStopAutoAttack(
        CoreCommandActorIdentity const&, Guid) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "stop_auto_attack_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartStopAutoAttack(
        CoreCommandActorIdentity const&, Guid)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "stop_auto_attack_command_unavailable";
        return result;
    }

    // Detach only the exact current victim after live owning-Map validation.
    // Engine sends detached actor identity and the expected victim GUID; host
    // revalidates live melee/cast/attacker state and invokes AttackStop without
    // ending combat or mutating victim health/threat.
    // Engine has already validated the negative victimAttackable snapshot;
    // host rechecks the exact live victim on its owning Map.
    virtual CoreCommandResult InspectStopUnattackableTarget(
        CoreCommandActorIdentity const&, Guid) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "stop_unattackable_target_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartStopUnattackableTarget(
        CoreCommandActorIdentity const&, Guid)
    {
        CoreCommandResult result;
        result.result = ActionResult::Failed;
        result.reason = "stop_unattackable_target_command_unavailable";
        return result;
    }

    // Optional host capability used by the Engine's generic group-resurrection
    // action. Core/PartyBotAI owns spellbook and class-specific cast checks.
    virtual std::uint32_t GetResurrectionSpellId() const { return 0; }
    virtual bool CanResurrectGroupMember(
        CoreCommandGroupResurrectionIdentity const&, std::uint32_t) const { return false; }
    virtual bool StartGroupResurrection(
        CoreCommandGroupResurrectionIdentity const&, std::uint32_t) { return false; }

    // The initial Priest direct-heal vertical slice is deliberately optional.
    // Hosts that do not implement it remain fail-closed.
    virtual ThreatImpactEstimate EstimateDirectHealThreatImpact(
        CoreCommandContext const&, Guid, std::uint32_t) const
    {
        ThreatImpactEstimate estimate;
        estimate.reason = "core_direct_heal_threat_estimator_unavailable";
        return estimate;
    }
    virtual bool CanCastDirectHeal(
        CoreCommandContext const&, Guid, std::uint32_t) const { return false; }
    virtual bool StartDirectHeal(
        CoreCommandContext const&, Guid, std::uint32_t, ActionId) { return false; }

    // F66j: the first direct-damage CoreAction is deliberately limited to
    // Priest Smite (585) on the current Main Tank assist target. Hosts that do
    // not implement all live checks remain fail-closed.
    virtual ThreatImpactEstimate EstimateDirectDamageThreatImpact(
        CoreCommandContext const&, Guid, Guid, std::uint32_t) const
    {
        ThreatImpactEstimate estimate;
        estimate.reason = "core_direct_damage_threat_estimator_unavailable";
        return estimate;
    }
    virtual bool CanCastDirectDamage(
        CoreCommandContext const&, Guid, Guid, std::uint32_t) const { return false; }
    virtual bool StartDirectDamage(
        CoreCommandContext const&, Guid, Guid, std::uint32_t,
        ActionId, ThreatActionId) { return false; }

    // F66m: one explicitly supported, single-target Mage Polymorph action.
    // Hosts that do not validate the live target and own an exact reservation
    // remain fail-closed.
    virtual bool CanCastCrowdControl(
        CoreCommandContext const&, Guid, std::uint32_t) const { return false; }
    virtual bool StartCrowdControl(
        CoreCommandContext const&, Guid, std::uint32_t, ActionId) { return false; }

    // F62b: the first class-specific Tank spell adapter is Vanilla Warrior
    // Taunt (355). Hosts that do not implement the live Core preflight remain
    // fail-closed; the snapshot alone can never authorize a cast.
    virtual bool CanCastWarriorTaunt(
        CoreCommandContext const&, Guid, std::uint32_t) const { return false; }
    // Read-only diagnostic companion for Shadow mode. A null result means the
    // same live Core preflight used by TankTauntAction currently passes.
    // Hosts may return a stable reason code without performing any cast.
    virtual char const* GetWarriorTauntPreflightRejectionReason(
        CoreCommandContext const& context, Guid targetGuid, std::uint32_t spellId) const
    {
        return CanCastWarriorTaunt(context, targetGuid, spellId)
            ? nullptr : "warrior_taunt_live_preflight_rejected";
    }
    virtual bool StartWarriorTaunt(
        CoreCommandContext const&, Guid, std::uint32_t) { return false; }

    // F63a: Vanilla Warrior Last Stand is a caster-self defensive action.
    // Hosts without exact live Core validation remain fail-closed.
    virtual char const* GetWarriorLastStandPreflightRejectionReason(
        CoreCommandContext const&, Guid, std::uint32_t) const
    {
        return "warrior_last_stand_live_preflight_unavailable";
    }
    virtual bool StartWarriorLastStand(
        CoreCommandContext const&, Guid, std::uint32_t) { return false; }

    // F63b2 Shield Block host capability; default remains fail-closed.
    virtual char const* GetWarriorShieldBlockPreflightRejectionReason(CoreCommandContext const&, Guid, std::uint32_t) const
    { return "warrior_shield_block_live_preflight_unavailable"; }
    virtual bool StartWarriorShieldBlock(CoreCommandContext const&, Guid, std::uint32_t) { return false; }

    // F63b3 Shield Wall host capability; default keeps unsupported hosts fail-closed.
    virtual char const* GetWarriorShieldWallPreflightRejectionReason(
        CoreCommandContext const&, Guid, std::uint32_t) const
    { return "warrior_shield_wall_live_preflight_unavailable"; }
    virtual bool StartWarriorShieldWall(CoreCommandContext const&, Guid, std::uint32_t) { return false; }
};
}

#endif
