#ifndef MANGOS_PARTYBOT_DIRECT_HEAL_THREAT_COMPONENTS_H
#define MANGOS_PARTYBOT_DIRECT_HEAL_THREAT_COMPONENTS_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace PartyBotEngine
{
// Proc callbacks may run for either side of a direct heal. The Core caller
// supplies the side-specific helpful-spell proc flag; scripted Aura callbacks
// and audited hard-coded proc cases remain unsafe even without DB proc flags.
// The first production healing slice deliberately accepts exactly one unit
// selector: explicit friendly/party/raid/unit, or self-only CASTER. Chain-heal,
// near-caster, party/AoE, script and location target modes remain outside scope.
inline bool IsSupportedDirectHealTargetMode(
    std::uint32_t targetMode,
    std::uint32_t targetUnitFriend,
    std::uint32_t targetUnitParty,
    std::uint32_t targetUnitRaid,
    std::uint32_t targetUnit,
    std::uint32_t targetUnitCaster)
{
    return targetMode == targetUnitFriend ||
        targetMode == targetUnitParty ||
        targetMode == targetUnitRaid ||
        targetMode == targetUnit ||
        targetMode == targetUnitCaster;
}

inline bool IsSupportedDirectHealTargetRelation(
    bool hasCasterTargetSelector, bool targetIsCaster)
{
    return !hasCasterTargetSelector || targetIsCaster;
}

inline bool IsSupportedSingleTargetDirectHealEffectShape(
    std::uint32_t activeEffectCount,
    bool allActiveEffectsAreDirectHeals,
    bool targetAIsNone,
    bool targetBIsNone,
    bool targetAIsSupportedFriendlyUnit,
    bool targetBIsSupportedFriendlyUnit)
{
    if (activeEffectCount != 1 || !allActiveEffectsAreDirectHeals)
        return false;

    // Exactly one side selects the one explicit unit target. Reject two
    // selectors, zero selectors, and target modes that expand implicitly.
    return (targetAIsNone && targetBIsSupportedFriendlyUnit && !targetBIsNone) ||
        (targetBIsNone && targetAIsSupportedFriendlyUnit && !targetAIsNone);
}

// Typed, value-only inventory of direct-heal secondary-effect paths that
// are not yet closed by the threat estimator. These bits describe why an
// estimate must remain Unknown; setting a bit never grants cast permission.
// Keep the individual sources separate so each can acquire its own Core
// fixture and be removed only after its complete recipient/effect graph is
// measured.
enum DirectHealEffectClosureRisk : std::uint32_t
{
    DIRECT_HEAL_CLOSURE_RISK_NONE = 0,
    DIRECT_HEAL_CLOSURE_RISK_ACTIVE_AURA_SCRIPT = 1u << 0,
    DIRECT_HEAL_CLOSURE_RISK_HARDCODED_HELPFUL_PROC = 1u << 1,
    DIRECT_HEAL_CLOSURE_RISK_HELPFUL_PROC_FLAG = 1u << 2,
    DIRECT_HEAL_CLOSURE_RISK_CONFIGURED_SPELL_SCRIPT = 1u << 3,
    DIRECT_HEAL_CLOSURE_RISK_TRIGGER_SPELL = 1u << 4,
    DIRECT_HEAL_CLOSURE_RISK_TRIGGER_MISSILE = 1u << 5,
    DIRECT_HEAL_CLOSURE_RISK_DUMMY_EFFECT = 1u << 6,
    DIRECT_HEAL_CLOSURE_RISK_SCRIPT_EFFECT = 1u << 7,
    DIRECT_HEAL_CLOSURE_RISK_AURA_SCRIPT_CHECK_PROC = 1u << 8,
    DIRECT_HEAL_CLOSURE_RISK_AURA_SCRIPT_PROC = 1u << 9
};

inline constexpr bool HasDirectHealEffectClosureRisk(
    std::uint32_t risks, DirectHealEffectClosureRisk risk)
{
    return risk != DIRECT_HEAL_CLOSURE_RISK_NONE &&
        (risks & static_cast<std::uint32_t>(risk)) != 0;
}

inline constexpr std::uint32_t ClassifyDirectHealHelpfulProcClosure(
    bool hasAuraScript, bool hasHardcodedProc,
    std::uint32_t configuredProcFlags, std::uint32_t sideHelpfulProcFlag)
{
    std::uint32_t risks = DIRECT_HEAL_CLOSURE_RISK_NONE;
    if (hasAuraScript)
    {
        // The pinned Core has two independent AuraScript proc callbacks:
        // OnCheckProc can override default eligibility, and OnProc can
        // override the aura-type handler. A concrete virtual override set is
        // not introspectable, so both remain opaque closure risks.
        risks |= DIRECT_HEAL_CLOSURE_RISK_ACTIVE_AURA_SCRIPT;
        risks |= DIRECT_HEAL_CLOSURE_RISK_AURA_SCRIPT_CHECK_PROC;
        risks |= DIRECT_HEAL_CLOSURE_RISK_AURA_SCRIPT_PROC;
    }
    if (hasHardcodedProc)
        risks |= DIRECT_HEAL_CLOSURE_RISK_HARDCODED_HELPFUL_PROC;
    if (configuredProcFlags & sideHelpfulProcFlag)
        risks |= DIRECT_HEAL_CLOSURE_RISK_HELPFUL_PROC_FLAG;
    return risks;
}

inline constexpr std::uint32_t ClassifyDirectHealSpellScriptClosure(
    bool hasConfiguredScript)
{
    return hasConfiguredScript
        ? DIRECT_HEAL_CLOSURE_RISK_CONFIGURED_SPELL_SCRIPT
        : DIRECT_HEAL_CLOSURE_RISK_NONE;
}

inline constexpr std::uint32_t ClassifyDirectHealSecondaryEffectClosure(
    bool triggerSpell, bool triggerMissile,
    bool dummyEffect, bool scriptEffect)
{
    std::uint32_t risks = DIRECT_HEAL_CLOSURE_RISK_NONE;
    if (triggerSpell)
        risks |= DIRECT_HEAL_CLOSURE_RISK_TRIGGER_SPELL;
    if (triggerMissile)
        risks |= DIRECT_HEAL_CLOSURE_RISK_TRIGGER_MISSILE;
    if (dummyEffect)
        risks |= DIRECT_HEAL_CLOSURE_RISK_DUMMY_EFFECT;
    if (scriptEffect)
        risks |= DIRECT_HEAL_CLOSURE_RISK_SCRIPT_EFFECT;
    return risks;
}

inline constexpr bool HasPotentialHelpfulSpellProc(
    bool hasAuraScript, bool hasHardcodedProc,
    std::uint32_t configuredProcFlags, std::uint32_t sideHelpfulProcFlag)
{
    return ClassifyDirectHealHelpfulProcClosure(
        hasAuraScript, hasHardcodedProc,
        configuredProcFlags, sideHelpfulProcFlag) !=
            DIRECT_HEAL_CLOSURE_RISK_NONE;
}

// SpellScript callbacks can create secondary spells in OnCast, OnHit,
// OnAfterHit or OnSuccessfulFinish. Until those script-specific effects are
// audited, any spell with a configured ScriptId is outside the estimator's
// closed direct-heal threat set.
inline constexpr bool HasUnboundedDirectHealSpellScript(bool hasConfiguredScript)
{
    return ClassifyDirectHealSpellScriptClosure(hasConfiguredScript) !=
        DIRECT_HEAL_CLOSURE_RISK_NONE;
}

// The pinned Core's TriggerSpell and TriggerMissile handlers create nested
// casts. Dummy and ScriptEffect handlers can also dispatch arbitrary spells
// through hard-coded cases or ScriptMgr callbacks. Until their child spell,
// caster and recipient closure is audited, any such effect makes the direct
// heal's secondary threat recipients unbounded.
inline constexpr bool HasUnboundedDirectHealSecondarySpellEffect(
    bool triggerSpell, bool triggerMissile,
    bool dummyEffect, bool scriptEffect)
{
    return ClassifyDirectHealSecondaryEffectClosure(
        triggerSpell, triggerMissile, dummyEffect, scriptEffect) !=
            DIRECT_HEAL_CLOSURE_RISK_NONE;
}

// Spell::HandleAddTargetTriggerAuras scans active caster auras by their
// individual effect index, not only effect zero. A matching effect can cast a
// secondary spell against each successful target (or the caster on reflect).
inline bool HasMatchingAddTargetTriggerAuraEffect(
    bool hasActiveAuraEffect, bool isAddTargetTrigger,
    bool affectedOnHealingSpell)
{
    return hasActiveAuraEffect && isAddTargetTrigger &&
        affectedOnHealingSpell;
}

// Raw per-reference inputs for the two independent helpful-threat paths in
// Vanilla Core. The assist path applies the class coefficient and spell threat
// multiplier before HostileRefManager::threatAssist fans it out. The positive
// spell_threat row is fanned out separately; ThreatCalcHelper subsequently
// applies the actor's Core threat modifiers to both amounts.
//
// This helper only performs the arithmetic split. It does not prove that the
// cast's target set, active proc closure or secondary threat recipients are
// complete, and must never be used by itself to promote an action to Complete.
struct DirectHealThreatComponents
{
    float assistThreatPerReference = 0.0f;
    float flatThreatPerReference = 0.0f;
};

inline bool CalculateDirectHealThreatComponents(
    float maxEffectiveHealing,
    float classThreatModifier,
    float spellThreatMultiplier,
    float positiveFlatSpellThreat,
    std::size_t hostileReferenceCount,
    DirectHealThreatComponents& components)
{
    components = DirectHealThreatComponents();

    if (!hostileReferenceCount ||
        !std::isfinite(maxEffectiveHealing) || maxEffectiveHealing < 0.0f ||
        !std::isfinite(classThreatModifier) || classThreatModifier < 0.0f ||
        classThreatModifier > 1.0f ||
        !std::isfinite(spellThreatMultiplier) || spellThreatMultiplier < 0.0f ||
        !std::isfinite(positiveFlatSpellThreat) || positiveFlatSpellThreat < 0.0f)
        return false;

    double const divisor = static_cast<double>(hostileReferenceCount);
    double const assist = static_cast<double>(maxEffectiveHealing) *
        static_cast<double>(classThreatModifier) *
        static_cast<double>(spellThreatMultiplier) / divisor;
    double const flat = static_cast<double>(positiveFlatSpellThreat) / divisor;
    double const maxFloat = std::numeric_limits<float>::max();

    if (!std::isfinite(assist) || assist < 0.0 || assist > maxFloat ||
        !std::isfinite(flat) || flat < 0.0 || flat > maxFloat)
        return false;

    components.assistThreatPerReference = static_cast<float>(assist);
    components.flatThreatPerReference = static_cast<float>(flat);
    return std::isfinite(components.assistThreatPerReference) &&
        std::isfinite(components.flatThreatPerReference);
}
// Compile-time matrix: each opaque script/secondary-effect source remains
// independently visible to tests and the estimator. These are deliberately
// fail-closed classifications, not approvals for any additional spell shape.
static_assert(
    ClassifyDirectHealHelpfulProcClosure(true, false, 0, 1u) ==
        (DIRECT_HEAL_CLOSURE_RISK_ACTIVE_AURA_SCRIPT |
         DIRECT_HEAL_CLOSURE_RISK_AURA_SCRIPT_CHECK_PROC |
         DIRECT_HEAL_CLOSURE_RISK_AURA_SCRIPT_PROC),
    "An active AuraScript must remain a distinct closure risk");
static_assert(
    ClassifyDirectHealHelpfulProcClosure(false, true, 0, 1u) ==
        DIRECT_HEAL_CLOSURE_RISK_HARDCODED_HELPFUL_PROC,
    "Hard-coded helpful procs must remain a distinct closure risk");
static_assert(
    ClassifyDirectHealHelpfulProcClosure(false, false, 1u, 1u) ==
        DIRECT_HEAL_CLOSURE_RISK_HELPFUL_PROC_FLAG,
    "Configured helpful proc flags must remain a distinct closure risk");
static_assert(
    ClassifyDirectHealSpellScriptClosure(true) ==
        DIRECT_HEAL_CLOSURE_RISK_CONFIGURED_SPELL_SCRIPT,
    "A configured SpellScript must remain a closure risk");
static_assert(
    ClassifyDirectHealSecondaryEffectClosure(true, false, false, false) ==
        DIRECT_HEAL_CLOSURE_RISK_TRIGGER_SPELL,
    "TriggerSpell must remain independently classified");
static_assert(
    ClassifyDirectHealSecondaryEffectClosure(false, true, false, false) ==
        DIRECT_HEAL_CLOSURE_RISK_TRIGGER_MISSILE,
    "TriggerMissile must remain independently classified");
static_assert(
    ClassifyDirectHealSecondaryEffectClosure(false, false, true, false) ==
        DIRECT_HEAL_CLOSURE_RISK_DUMMY_EFFECT,
    "Dummy effects must remain independently classified");
static_assert(
    ClassifyDirectHealSecondaryEffectClosure(false, false, false, true) ==
        DIRECT_HEAL_CLOSURE_RISK_SCRIPT_EFFECT,
    "ScriptEffect must remain independently classified");
static_assert(
    HasDirectHealEffectClosureRisk(
        ClassifyDirectHealHelpfulProcClosure(true, true, 3u, 1u),
        DIRECT_HEAL_CLOSURE_RISK_ACTIVE_AURA_SCRIPT) &&
    HasDirectHealEffectClosureRisk(
        ClassifyDirectHealHelpfulProcClosure(true, true, 3u, 1u),
        DIRECT_HEAL_CLOSURE_RISK_AURA_SCRIPT_CHECK_PROC) &&
    HasDirectHealEffectClosureRisk(
        ClassifyDirectHealHelpfulProcClosure(true, true, 3u, 1u),
        DIRECT_HEAL_CLOSURE_RISK_AURA_SCRIPT_PROC) &&
    HasDirectHealEffectClosureRisk(
        ClassifyDirectHealHelpfulProcClosure(true, true, 3u, 1u),
        DIRECT_HEAL_CLOSURE_RISK_HARDCODED_HELPFUL_PROC) &&
    HasDirectHealEffectClosureRisk(
        ClassifyDirectHealHelpfulProcClosure(true, true, 3u, 1u),
        DIRECT_HEAL_CLOSURE_RISK_HELPFUL_PROC_FLAG),
    "Independent proc risks must compose without masking one another");

} // namespace PartyBotEngine

#endif
