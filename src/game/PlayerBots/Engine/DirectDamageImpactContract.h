#ifndef MANGOS_PARTYBOT_DIRECT_DAMAGE_IMPACT_CONTRACT_H
#define MANGOS_PARTYBOT_DIRECT_DAMAGE_IMPACT_CONTRACT_H

#include <cstdint>

namespace PartyBotEngine
{

// Value-only view of one Core Spell::TargetInfo row. This contract is separate
// from DirectHealImpactContract: damage recipients are hostile Units and do
// not belong to the caster's party Group.
struct ResolvedDirectDamageTarget
{
    std::uint64_t targetGuid = 0;
    std::uint64_t timeDelayMs = 0;
    std::uint8_t effectMask = 0;
    std::uint8_t missCondition = 0;
    std::uint8_t reflectResult = 0;
    bool deleted = false;
    bool processed = false;
};

// A damage action may authorize effects only for the exact single hostile Unit
// row it selected. Any delay, miss, reflection, duplicate recipient, GO/Item
// fan-out, deletion or prior processing must fail closed.
inline bool IsExactSingleResolvedDirectDamageTarget(
    std::uint64_t expectedTargetGuid,
    std::uint32_t resolvedUnitTargetCount,
    std::uint32_t resolvedGameObjectTargetCount,
    std::uint32_t resolvedItemTargetCount,
    ResolvedDirectDamageTarget const& target,
    std::uint64_t expectedDelayMs,
    std::uint8_t expectedEffectMask,
    std::uint8_t noMissCondition,
    std::uint8_t noReflectResult)
{
    return expectedTargetGuid &&
        resolvedUnitTargetCount == 1 &&
        resolvedGameObjectTargetCount == 0 &&
        resolvedItemTargetCount == 0 &&
        target.targetGuid == expectedTargetGuid &&
        target.timeDelayMs == expectedDelayMs &&
        target.effectMask == expectedEffectMask &&
        target.missCondition == noMissCondition &&
        target.reflectResult == noReflectResult &&
        !target.deleted && !target.processed;
}

// Value-only identity snapshot for a damage spell's caster and hostile target.
// Unlike direct heals, the hostile must not be a member of the caster's Group;
// it must remain an attackable hostile on the same live Map/instance shard.
struct ResolvedDirectDamageImpactContext
{
    std::uint64_t expectedCasterGuid = 0;
    std::uint64_t currentCasterGuid = 0;
    std::uint64_t expectedTargetGuid = 0;
    std::uint64_t currentTargetGuid = 0;

    std::uint32_t expectedGroupId = 0;
    std::uint32_t currentGroupId = 0;

    std::uint32_t expectedMapId = 0;
    std::uint32_t casterMapId = 0;
    std::uint32_t targetMapId = 0;
    std::uint32_t expectedInstanceId = 0;
    std::uint32_t casterInstanceId = 0;
    std::uint32_t targetInstanceId = 0;

    bool casterIsGroupMember = false;
    bool casterGroupIsBattleground = false;
    bool casterAndTargetShareMap = false;
    bool casterInWorld = false;
    bool targetInWorld = false;
    bool casterAlive = false;
    bool targetAlive = false;
    bool targetIsHostileCreature = false;
    bool targetAttackable = false;
};

// This is an identity/liveness gate only. Spell profile, resolved target rows,
// live crowd-control state, proc/child closure and the complete Core threat
// impact remain independent authorization gates.
inline bool IsCurrentLiveGroupDirectDamageImpactContext(
    ResolvedDirectDamageImpactContext const& context)
{
    return context.expectedCasterGuid &&
        context.expectedTargetGuid &&
        context.expectedGroupId &&
        context.currentCasterGuid == context.expectedCasterGuid &&
        context.currentTargetGuid == context.expectedTargetGuid &&
        context.currentGroupId == context.expectedGroupId &&
        context.casterIsGroupMember &&
        !context.casterGroupIsBattleground &&
        context.casterMapId == context.expectedMapId &&
        context.targetMapId == context.expectedMapId &&
        context.casterInstanceId == context.expectedInstanceId &&
        context.targetInstanceId == context.expectedInstanceId &&
        context.casterAndTargetShareMap &&
        context.casterInWorld &&
        context.targetInWorld &&
        context.casterAlive &&
        context.targetAlive &&
        context.targetIsHostileCreature &&
        context.targetAttackable;
}

} // namespace PartyBotEngine

#endif
