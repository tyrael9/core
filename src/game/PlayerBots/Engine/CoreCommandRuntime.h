#ifndef MANGOS_PARTYBOT_CORE_COMMAND_RUNTIME_H
#define MANGOS_PARTYBOT_CORE_COMMAND_RUNTIME_H

#include "DecisionTypes.h"
#include "SpellActionCorrelation.h"

namespace PartyBotEngine
{
struct CoreCommandDirectDamageIdentity;
struct CoreCommandDirectDamageEstimateIdentity;
struct CoreCommandDirectDamageStartIdentity;
struct CoreCommandDirectHealIdentity;
struct CoreCommandDirectHealStartIdentity;
struct CoreCommandDirectHealThreatEstimateIdentity;
struct CoreCommandActorIdentity;
struct CoreCommandCastIdentity;
struct CoreCommandGroupActorIdentity;
struct CoreCommandCrowdControlIdentity;
struct CoreCommandWarriorTauntIdentity;
struct CoreCommandResurrectionIdentity;
struct CoreCommandGroupMemberIdentity;
struct CoreCommandGroupResurrectionIdentity;
struct CoreCommandPointMovementIdentity;
struct CoreCommandMovePointIdentity;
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

    // The Engine supplies detached Action/Encounter intent; the owning-Map
    // host owns only the opaque Core request token and pending-record lifetime.
    virtual bool BindPointMovementRequest(
        CoreCommandMovePointIdentity const&, std::uint64_t) { return false; }
    virtual void CancelPointMovementRequest(std::uint64_t) {}
    virtual bool OwnsPointMovementRequest(
        CoreCommandPointMovementIdentity const&) const { return false; }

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

    // Start native Core Point movement from detached Action/Encounter intent.
    // The owning-Map host repeats live checks, binds an opaque Core request token
    // and invokes MovePointWithObservation through ordinary Core movement APIs.
    virtual CoreCommandResult InspectMovePoint(
        CoreCommandMovePointIdentity const&) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "move_point_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartMovePoint(CoreCommandMovePointIdentity const&)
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
        CoreCommandPointMovementIdentity const&) const
    {
        CoreCommandResult result;
        result.result = ActionResult::Impossible;
        result.reason = "stop_point_movement_host_capability_unavailable";
        return result;
    }
    virtual CoreCommandResult StartStopPointMovement(
        CoreCommandPointMovementIdentity const&)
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
        CoreCommandDirectHealThreatEstimateIdentity const&) const
    {
        ThreatImpactEstimate estimate;
        estimate.reason = "core_direct_heal_threat_estimator_unavailable";
        return estimate;
    }
    virtual bool CanCastDirectHeal(
        CoreCommandDirectHealIdentity const&) const { return false; }
    virtual bool StartDirectHeal(
        CoreCommandDirectHealStartIdentity const&) { return false; }

    // F66j: the first direct-damage CoreAction is deliberately limited to
    // Priest Smite (585) on the current Main Tank assist target. Hosts that do
    // not implement all live checks remain fail-closed.
    virtual ThreatImpactEstimate EstimateDirectDamageThreatImpact(
        CoreCommandDirectDamageEstimateIdentity const&) const
    {
        ThreatImpactEstimate estimate;
        estimate.reason = "core_direct_damage_threat_estimator_unavailable";
        return estimate;
    }
    virtual bool CanCastDirectDamage(
        CoreCommandDirectDamageIdentity const&) const { return false; }
    // Engine supplies the exact action/assignment identity after applying its
    // threat budget and action-scoped reservations. The host only validates
    // live owning-Map state and starts the ordinary Core Spell.
    virtual bool StartDirectDamage(
        CoreCommandDirectDamageStartIdentity const&) { return false; }

    // F66m: one explicitly supported, single-target Mage Polymorph action.
    // Engine owns snapshot eligibility and the action-scoped reservation;
    // the owning-Map host revalidates live actor/Group/encounter and Core cast state.
    virtual bool CanCastCrowdControl(
        CoreCommandCrowdControlIdentity const&, Guid, std::uint32_t) const { return false; }
    virtual bool StartCrowdControl(
        CoreCommandCrowdControlIdentity const&, Guid, std::uint32_t) { return false; }

    // F62b: the first class-specific Tank spell adapter is Vanilla Warrior
    // Taunt (355). Hosts that do not implement the live Core preflight remain
    // fail-closed; the snapshot alone can never authorize a cast.
    // Engine supplies only the observed actor/Group and expected victim.
    // Snapshot hostility, role, threat and taunt policy remain Engine-owned.
    // The owning-Map host re-resolves the live hostile/victim and performs
    // only current Core legality checks before ordinary CastSpell dispatch.
    virtual char const* GetWarriorTauntPreflightRejectionReason(
        CoreCommandWarriorTauntIdentity const&, Guid, std::uint32_t) const
    { return "warrior_taunt_live_preflight_unavailable"; }
    virtual bool StartWarriorTaunt(
        CoreCommandWarriorTauntIdentity const&, Guid, std::uint32_t) { return false; }

    // Self-targeted Warrior defensive commands receive only detached actor/Group
    // identity. Snapshot eligibility and invalidation remain in Engine.
    virtual char const* GetWarriorLastStandPreflightRejectionReason(
        CoreCommandGroupActorIdentity const&, Guid, std::uint32_t) const
    { return "warrior_last_stand_live_preflight_unavailable"; }
    virtual bool StartWarriorLastStand(
        CoreCommandGroupActorIdentity const&, Guid, std::uint32_t) { return false; }

    virtual char const* GetWarriorShieldBlockPreflightRejectionReason(
        CoreCommandGroupActorIdentity const&, Guid, std::uint32_t) const
    { return "warrior_shield_block_live_preflight_unavailable"; }
    virtual bool StartWarriorShieldBlock(
        CoreCommandGroupActorIdentity const&, Guid, std::uint32_t) { return false; }

    virtual char const* GetWarriorShieldWallPreflightRejectionReason(
        CoreCommandGroupActorIdentity const&, Guid, std::uint32_t) const
    { return "warrior_shield_wall_live_preflight_unavailable"; }
    virtual bool StartWarriorShieldWall(
        CoreCommandGroupActorIdentity const&, Guid, std::uint32_t) { return false; }
};
}

#endif
