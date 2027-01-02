/*
 * Isolated Core-backed AuraScript callback/triggered-child regression.
 * This runs only from the opt-in PartyBot simulator, after Core initialization
 * and before the world loop or any client-facing listener is started.
 */

#include "CoreCombatSimulator.h"

#include "Creature.h"
#include "Log.h"
#include "Map.h"
#include "MapManager.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "ScriptMgrSimulatorAccess.h"
#include "SpellCaster.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "ThreatManager.h"
#include "World.h"

#include <cmath>
#include <vector>

namespace PartyBotEngine
{
namespace
{
constexpr uint32 SimulatorAuraSpellId = 21562; // Power Word: Fortitude
constexpr uint32 RootHealSpellId = 19236;      // Desperate Prayer (instant self-heal)
constexpr uint32 ChildHealSpellId = 2050;      // Lesser Heal (triggered child)
constexpr uint32 FlashOfLightSpellId = 19750; // Flash of Light rank 1
constexpr uint32 FlashOfLightChildHealSpellId = 19993; // ScriptEffect child

struct AuraProcFixtureState
{
    Unit* target = nullptr;
    uint32 rootSpellId = RootHealSpellId;
    uint32 targetHealthBeforeRoot = 0;
    uint32 rootEffectiveGain = 0;
    uint32 childEffectiveGain = 0;
    Unit* primaryChildTarget = nullptr;
    Unit* secondaryChildTarget = nullptr;
    uint32 secondaryChildEffectiveGain = 0;
    Unit* tertiaryChildTarget = nullptr;
    uint32 tertiaryChildEffectiveGain = 0;
    Unit* quaternaryChildTarget = nullptr;
    uint32 quaternaryChildEffectiveGain = 0;
    uint32 rootCheckProcCount = 0;
    uint32 rootCastEndCheckProcCount = 0;
    uint32 rootAttackerCheckProcCount = 0;
    uint32 rootRecipientCheckProcCount = 0;
    uint32 childCheckProcCount = 0;
    uint32 onProcCount = 0;
    bool scriptAttached = false;
    SpellCastResult childCastResult = SPELL_FAILED_ERROR;
    SpellCastResult secondaryChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult tertiaryChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult quaternaryChildCastResult = SPELL_FAILED_ERROR;
};

AuraProcFixtureState* s_auraProcFixtureState = nullptr;

class SimulatorAuraProcScript final : public AuraScript
{
public:
    optional<SpellProcEventTriggerCheck> OnCheckProc(
        Unit const* /*owner*/, Unit* /*victim*/, SpellAuraHolder* /*holder*/,
        SpellEntry const* procSpell, uint32 /*procFlag*/, uint32 procExtra,
        WeaponAttackType /*attType*/, bool isVictim) override
    {
        if (!s_auraProcFixtureState || !procSpell)
            return optional<SpellProcEventTriggerCheck>();

        if (procSpell->Id == s_auraProcFixtureState->rootSpellId)
        {
            // A normal Player cast can emit an attacker-side CAST_END proc
            // before its impact proc. Observe but reject that event: F56f is
            // proving the natural helpful proc produced by the actual heal.
            if (procExtra & PROC_EX_CAST_END)
            {
                ++s_auraProcFixtureState->rootCastEndCheckProcCount;
                return SPELL_PROC_TRIGGER_FAILED;
            }

            ++s_auraProcFixtureState->rootCheckProcCount;
            // The instant self-heal is observed on both proc sides. Accept
            // only the caster/attacker side so the AuraScript runs exactly one
            // child instead of duplicating it on the recipient side. This is
            // used by both F56c's synthetic dispatcher fixture and F56f's
            // natural non-triggered Player-cast fixture.
            if (isVictim)
            {
                ++s_auraProcFixtureState->rootRecipientCheckProcCount;
                return SPELL_PROC_TRIGGER_FAILED;
            }
            ++s_auraProcFixtureState->rootAttackerCheckProcCount;
            // Deliberately accept the root event even though this aura has no
            // database proc flags. This proves OnCheckProc can override the
            // default eligibility calculation on the real Core path.
            return SPELL_PROC_TRIGGER_OK;
        }

        if (procSpell->Id == ChildHealSpellId)
        {
            ++s_auraProcFixtureState->childCheckProcCount;
            // The child must not recursively enter the same AuraScript proc.
            return SPELL_PROC_TRIGGER_FAILED;
        }

        return SPELL_PROC_TRIGGER_FAILED;
    }

    optional<SpellAuraProcResult> OnProc(
        Unit* owner, Unit* victim, uint32 /*amount*/, int32 /*originalAmount*/,
        Aura* triggeredByAura, SpellEntry const* procSpell, uint32 /*procFlag*/,
        uint32 /*procEx*/, uint32 /*cooldown*/) override
    {
        if (!s_auraProcFixtureState || !owner || !victim ||
            !procSpell || procSpell->Id != s_auraProcFixtureState->rootSpellId)
            return SPELL_AURA_PROC_FAILED;

        AuraProcFixtureState& state = *s_auraProcFixtureState;
        ++state.onProcCount;

        // The shared callback is used by two root-heal paths: F56c applies
        // its synthetic root through Core DealHeal after proc dispatch, while
        // F56f reaches this callback from the natural proc generated by a real
        // Player Spell impact. Measure the triggered child here; each caller
        // derives the root contribution from its complete health delta.
        state.primaryChildTarget = victim;
        uint32 const childHealthBefore = victim->GetHealth();
        state.childCastResult = owner->CastSpell(
            victim, ChildHealSpellId, true, nullptr, triggeredByAura,
            owner->GetObjectGuid(), procSpell);
        state.childEffectiveGain = victim->GetHealth() > childHealthBefore
            ? victim->GetHealth() - childHealthBefore
            : 0;

        // F56g extends this real AuraScript callback to a second distinct
        // child-heal recipient. The fixture caller snapshots and checks that
        // recipient's full, independent hostile-reference set.
        if (state.secondaryChildTarget)
        {
            uint32 const secondaryHealthBefore =
                state.secondaryChildTarget->GetHealth();
            state.secondaryChildCastResult = owner->CastSpell(
                state.secondaryChildTarget, ChildHealSpellId, true, nullptr,
                triggeredByAura, owner->GetObjectGuid(), procSpell);
            state.secondaryChildEffectiveGain =
                state.secondaryChildTarget->GetHealth() > secondaryHealthBefore
                    ? state.secondaryChildTarget->GetHealth() - secondaryHealthBefore
                    : 0;
        }

        // F56aa adds a third sibling after a configured middle-child
        // CheckCast rejection. Its successful cast proves that the one-index
        // veto did not poison later children in the same OnProc callback.
        if (state.tertiaryChildTarget)
        {
            uint32 const tertiaryHealthBefore =
                state.tertiaryChildTarget->GetHealth();
            state.tertiaryChildCastResult = owner->CastSpell(
                state.tertiaryChildTarget, ChildHealSpellId, true, nullptr,
                triggeredByAura, owner->GetObjectGuid(), procSpell);
            state.tertiaryChildEffectiveGain =
                state.tertiaryChildTarget->GetHealth() > tertiaryHealthBefore
                    ? state.tertiaryChildTarget->GetHealth() - tertiaryHealthBefore
                    : 0;
        }

        // F56ad appends a fourth sibling after an earlier CheckCast rejection
        // and an accepted child whose Heal effect is suppressed. It must still
        // reach its own successful Core callbacks and effect.
        if (state.quaternaryChildTarget)
        {
            uint32 const quaternaryHealthBefore =
                state.quaternaryChildTarget->GetHealth();
            state.quaternaryChildCastResult = owner->CastSpell(
                state.quaternaryChildTarget, ChildHealSpellId, true, nullptr,
                triggeredByAura, owner->GetObjectGuid(), procSpell);
            state.quaternaryChildEffectiveGain =
                state.quaternaryChildTarget->GetHealth() > quaternaryHealthBefore
                    ? state.quaternaryChildTarget->GetHealth() - quaternaryHealthBefore
                    : 0;
        }

        // Return a concrete result so Core does not fall through to the
        // hard-coded handler for this aura type. The side effect is the
        // triggered direct-heal child cast above.
        return SPELL_AURA_PROC_OK;
    }
};

AuraScript* CreateSimulatorAuraProcScript(SpellEntry const* /*spell*/)
{
    return new SimulatorAuraProcScript();
}


struct SpellScriptFixtureState
{
    uint32 factoryCount = 0;
    uint32 initCount = 0;
    uint32 checkCount = 0;
    uint32 acceptedCheckCount = 0;
    uint32 rejectedCheckCount = 0;
    uint32 successfulStartCount = 0;
    uint32 onCastCount = 0;
    uint32 effectExecuteCount = 0;
    uint32 effectIndexZeroCount = 0;
    uint32 hitCount = 0;
    uint32 afterHitCount = 0;
    uint32 successfulFinishCount = 0;
    uint32 suppressedEffectCount = 0;
    bool rejectNextCast = false;
    uint32 rejectCheckNumber = 0;
    uint32 suppressEffectCheckNumber = 0;
    uint32 invalidateTargetCheckNumber = 0;
    Spell* invalidateTargetSpell = nullptr;
    Unit* invalidateTargetOnStart = nullptr;
    uint32 invalidatedTargetCount = 0;
    Spell* suppressEffectSpell = nullptr;
    bool suppressEffect = false;
    Unit* removeHostileReferenceOnSuppressedEffect = nullptr;
    Unit* removeReferenceRecipientOnSuppressedEffect = nullptr;
    uint32 removedHostileReferenceOnSuppressedEffectCount = 0;
    float removedRecipientThreatAfterSuppressedEffect = 0.0f;
};

SpellScriptFixtureState* s_spellScriptFixtureState = nullptr;

class SimulatorSpellScript final : public SpellScript
{
public:
    void OnInit(Spell* /*spell*/) override
    {
        if (s_spellScriptFixtureState)
            ++s_spellScriptFixtureState->initCount;
    }

    SpellCastResult OnCheckCast(Spell* spell, bool /*strict*/) const override
    {
        if (!s_spellScriptFixtureState)
            return SPELL_FAILED_BAD_TARGETS;

        SpellScriptFixtureState& state = *s_spellScriptFixtureState;
        ++state.checkCount;
        if (state.invalidateTargetCheckNumber &&
            state.checkCount == state.invalidateTargetCheckNumber)
            state.invalidateTargetSpell = spell;
        if (state.suppressEffectCheckNumber &&
            state.checkCount == state.suppressEffectCheckNumber)
            state.suppressEffectSpell = spell;
        bool const rejectConfiguredCheck =
            state.rejectCheckNumber &&
            state.checkCount == state.rejectCheckNumber;
        if (state.rejectNextCast || rejectConfiguredCheck)
        {
            // This is deliberately a one-shot/one-index veto. F56w uses one
            // child; F56y rejects sibling one, and F56z rejects sibling two.
            state.rejectNextCast = false;
            ++state.rejectedCheckCount;
            return SPELL_FAILED_BAD_TARGETS;
        }

        ++state.acceptedCheckCount;
        return SPELL_CAST_OK;
    }

    void OnSuccessfulStart(Spell* spell) const override
    {
        if (!s_spellScriptFixtureState)
            return;

        SpellScriptFixtureState& state = *s_spellScriptFixtureState;
        ++state.successfulStartCount;
        if (spell && spell == state.invalidateTargetSpell &&
            state.invalidateTargetOnStart)
        {
            Unit* const target = state.invalidateTargetOnStart;
            state.invalidateTargetOnStart = nullptr;
            state.invalidateTargetSpell = nullptr;
            target->SetHealth(0);
            target->SetDeathState(JUST_DIED);
            ++state.invalidatedTargetCount;
        }
    }

    void OnCast(Spell* /*spell*/) const override
    {
        if (s_spellScriptFixtureState)
            ++s_spellScriptFixtureState->onCastCount;
    }

    bool OnEffectExecute(Spell* spell, SpellEffectIndex effIdx) const override
    {
        if (!s_spellScriptFixtureState)
            return true;

        SpellScriptFixtureState& state = *s_spellScriptFixtureState;
        ++state.effectExecuteCount;
        if (effIdx == EFFECT_INDEX_0)
        {
            ++state.effectIndexZeroCount;
            bool const suppressSelectedSpell =
                state.suppressEffectSpell && spell == state.suppressEffectSpell;
            if (state.suppressEffect || suppressSelectedSpell)
            {
                // F56ac composes reference-set mutation and Heal suppression in
                // one accepted sibling callback. Capture and clear only the
                // exact configured recipient/hostile pair before vetoing Heal.
                if (suppressSelectedSpell &&
                    state.removeHostileReferenceOnSuppressedEffect &&
                    state.removeReferenceRecipientOnSuppressedEffect)
                {
                    Unit* const hostile =
                        state.removeHostileReferenceOnSuppressedEffect;
                    Unit* const recipient =
                        state.removeReferenceRecipientOnSuppressedEffect;
                    state.removeHostileReferenceOnSuppressedEffect = nullptr;
                    state.removeReferenceRecipientOnSuppressedEffect = nullptr;
                    uint32 const referencesBefore =
                        recipient->GetHostileRefManager().getSize();
                    recipient->GetHostileRefManager().deleteReference(hostile);
                    uint32 const referencesAfter =
                        recipient->GetHostileRefManager().getSize();
                    state.removedHostileReferenceOnSuppressedEffectCount =
                        referencesBefore > referencesAfter
                            ? referencesBefore - referencesAfter : 0;
                    state.removedRecipientThreatAfterSuppressedEffect =
                        hostile->GetThreatManager().getThreat(recipient);
                }
                ++state.suppressedEffectCount;
                return false;
            }
        }
        return true;
    }

    void OnHit(Spell* /*spell*/, SpellMissInfo missInfo) const override
    {
        if (s_spellScriptFixtureState && missInfo == SPELL_MISS_NONE)
            ++s_spellScriptFixtureState->hitCount;
    }

    void OnAfterHit(Spell* /*spell*/) const override
    {
        if (s_spellScriptFixtureState)
            ++s_spellScriptFixtureState->afterHitCount;
    }

    void OnSuccessfulFinish(Spell* spell) const override
    {
        if (s_spellScriptFixtureState)
        {
            ++s_spellScriptFixtureState->successfulFinishCount;
            if (s_spellScriptFixtureState->suppressEffectSpell == spell)
                s_spellScriptFixtureState->suppressEffectSpell = nullptr;
        }
    }
};

struct F56xTrialResult
{
    SpellCastResult rootCastResult = SPELL_FAILED_ERROR;
    SpellCastResult childCastResult = SPELL_FAILED_ERROR;
    uint32 rootHealGain = 0;
    uint32 childHealGain = 0;
    uint32 hostileRefCount = 0;
    float expectedPerReference = 0.0f;
    float hostile0Delta = 0.0f;
    float hostile1Delta = 0.0f;
    bool refsReady = false;
    bool procCallbacks = false;
    bool spellCallbacks = false;
    bool threatParity = false;
    bool noPendingRootCast = false;
};

struct FlashOfLightChildScriptState
{
    uint32 factoryCount = 0;
    uint32 initCount = 0;
    uint32 checkCount = 0;
    uint32 acceptedCheckCount = 0;
    uint32 rejectedCheckCount = 0;
    uint32 effectCount = 0;
    uint32 effectIndexZeroCount = 0;
    uint32 hitCount = 0;
    uint32 afterHitCount = 0;
    uint32 successfulStartCount = 0;
    uint32 onCastCount = 0;
    uint32 successfulFinishCount = 0;
    uint32 suppressedEffectCount = 0;
    bool rejectCast = false;
    bool suppressEffect = false;
    Unit* invalidateTargetOnStart = nullptr;
    uint32 invalidatedTargetCount = 0;
    Unit* addHostileReferenceOnStart = nullptr;
    Unit* addReferenceRecipientOnStart = nullptr;
    float recipientThreatAfterReferenceAdd = 0.0f;
    uint32 addedHostileReferenceCount = 0;
    Unit* removeHostileReferenceOnStart = nullptr;
    Unit* removeReferenceRecipientOnStart = nullptr;
    float recipientThreatAfterReferenceRemove = 0.0f;
    uint32 removedHostileReferenceCount = 0;
    Unit* removeHostileReferenceOnEffect = nullptr;
    Unit* removeReferenceRecipientOnEffect = nullptr;
    float recipientThreatAfterReferenceRemoveOnEffect = 0.0f;
    uint32 removedHostileReferenceOnEffectCount = 0;
    Unit* addHostileReferenceOnEffect = nullptr;
    Unit* addReferenceRecipientOnEffect = nullptr;
    float recipientThreatAfterReferenceAddOnEffect = 0.0f;
    uint32 addedHostileReferenceOnEffectCount = 0;
    Unit* addSecondHostileReferenceOnEffect = nullptr;
    Unit* addSecondReferenceRecipientOnEffect = nullptr;
    float recipientThreatAfterSecondReferenceAddOnEffect = 0.0f;
    uint32 addedSecondHostileReferenceOnEffectCount = 0;
};

FlashOfLightChildScriptState* s_flashOfLightChildScriptState = nullptr;

class SimulatorFlashOfLightChildSpellScript final : public SpellScript
{
public:
    void OnInit(Spell* /*spell*/) override
    {
        if (s_flashOfLightChildScriptState)
            ++s_flashOfLightChildScriptState->initCount;
    }

    SpellCastResult OnCheckCast(Spell* /*spell*/, bool /*strict*/) const override
    {
        if (!s_flashOfLightChildScriptState)
            return SPELL_FAILED_BAD_TARGETS;

        FlashOfLightChildScriptState& state = *s_flashOfLightChildScriptState;
        ++state.checkCount;
        if (state.rejectCast)
        {
            ++state.rejectedCheckCount;
            return SPELL_FAILED_BAD_TARGETS;
        }

        ++state.acceptedCheckCount;
        return SPELL_CAST_OK;
    }

    void OnSuccessfulStart(Spell* /*spell*/) const override
    {
        if (!s_flashOfLightChildScriptState)
            return;

        FlashOfLightChildScriptState& state = *s_flashOfLightChildScriptState;
        ++state.successfulStartCount;
        if (state.invalidateTargetOnStart)
        {
            Unit* const target = state.invalidateTargetOnStart;
            state.invalidateTargetOnStart = nullptr;
            target->SetHealth(0);
            target->SetDeathState(JUST_DIED);
            ++state.invalidatedTargetCount;
        }
        if (state.addHostileReferenceOnStart && state.addReferenceRecipientOnStart)
        {
            Unit* const hostile = state.addHostileReferenceOnStart;
            Unit* const recipient = state.addReferenceRecipientOnStart;
            state.addHostileReferenceOnStart = nullptr;
            state.addReferenceRecipientOnStart = nullptr;
            hostile->SetInCombatWith(recipient);
            hostile->AddThreat(recipient, 100.0f);
            state.recipientThreatAfterReferenceAdd =
                hostile->GetThreatManager().getThreat(recipient);
            ++state.addedHostileReferenceCount;
        }
        if (state.removeHostileReferenceOnStart && state.removeReferenceRecipientOnStart)
        {
            Unit* const hostile = state.removeHostileReferenceOnStart;
            Unit* const recipient = state.removeReferenceRecipientOnStart;
            state.removeHostileReferenceOnStart = nullptr;
            state.removeReferenceRecipientOnStart = nullptr;
            uint32 const referencesBefore = recipient->GetHostileRefManager().getSize();
            recipient->GetHostileRefManager().deleteReference(hostile);
            uint32 const referencesAfter = recipient->GetHostileRefManager().getSize();
            state.removedHostileReferenceCount =
                referencesBefore > referencesAfter ? referencesBefore - referencesAfter : 0;
            state.recipientThreatAfterReferenceRemove =
                hostile->GetThreatManager().getThreat(recipient);
        }
    }

    void OnCast(Spell* /*spell*/) const override
    {
        if (s_flashOfLightChildScriptState)
            ++s_flashOfLightChildScriptState->onCastCount;
    }

    bool OnEffectExecute(Spell* /*spell*/, SpellEffectIndex effIdx) const override
    {
        if (!s_flashOfLightChildScriptState)
            return true;

        FlashOfLightChildScriptState& state = *s_flashOfLightChildScriptState;
        ++state.effectCount;
        if (effIdx == EFFECT_INDEX_0)
        {
            ++state.effectIndexZeroCount;
            if (state.suppressEffect)
            {
                ++state.suppressedEffectCount;
                return false;
            }
            if (state.removeHostileReferenceOnEffect &&
                state.removeReferenceRecipientOnEffect)
            {
                Unit* const hostile = state.removeHostileReferenceOnEffect;
                Unit* const recipient = state.removeReferenceRecipientOnEffect;
                state.removeHostileReferenceOnEffect = nullptr;
                state.removeReferenceRecipientOnEffect = nullptr;
                uint32 const referencesBefore =
                    recipient->GetHostileRefManager().getSize();
                recipient->GetHostileRefManager().deleteReference(hostile);
                uint32 const referencesAfter =
                    recipient->GetHostileRefManager().getSize();
                state.removedHostileReferenceOnEffectCount =
                    referencesBefore > referencesAfter
                        ? referencesBefore - referencesAfter : 0;
                state.recipientThreatAfterReferenceRemoveOnEffect =
                    hostile->GetThreatManager().getThreat(recipient);
            }
            if (state.addHostileReferenceOnEffect &&
                state.addReferenceRecipientOnEffect)
            {
                Unit* const hostile = state.addHostileReferenceOnEffect;
                Unit* const recipient = state.addReferenceRecipientOnEffect;
                state.addHostileReferenceOnEffect = nullptr;
                state.addReferenceRecipientOnEffect = nullptr;
                uint32 const referencesBefore =
                    recipient->GetHostileRefManager().getSize();
                hostile->SetInCombatWith(recipient);
                hostile->AddThreat(recipient, 100.0f);
                uint32 const referencesAfter =
                    recipient->GetHostileRefManager().getSize();
                state.addedHostileReferenceOnEffectCount =
                    referencesAfter > referencesBefore
                        ? referencesAfter - referencesBefore : 0;
                state.recipientThreatAfterReferenceAddOnEffect =
                    hostile->GetThreatManager().getThreat(recipient);
            }
            if (state.addSecondHostileReferenceOnEffect &&
                state.addSecondReferenceRecipientOnEffect)
            {
                Unit* const hostile = state.addSecondHostileReferenceOnEffect;
                Unit* const recipient = state.addSecondReferenceRecipientOnEffect;
                state.addSecondHostileReferenceOnEffect = nullptr;
                state.addSecondReferenceRecipientOnEffect = nullptr;
                uint32 const referencesBefore =
                    recipient->GetHostileRefManager().getSize();
                hostile->SetInCombatWith(recipient);
                hostile->AddThreat(recipient, 100.0f);
                uint32 const referencesAfter =
                    recipient->GetHostileRefManager().getSize();
                state.addedSecondHostileReferenceOnEffectCount =
                    referencesAfter > referencesBefore
                        ? referencesAfter - referencesBefore : 0;
                state.recipientThreatAfterSecondReferenceAddOnEffect =
                    hostile->GetThreatManager().getThreat(recipient);
            }
        }
        return true;
    }

    void OnHit(Spell* /*spell*/, SpellMissInfo missInfo) const override
    {
        if (s_flashOfLightChildScriptState && missInfo == SPELL_MISS_NONE)
            ++s_flashOfLightChildScriptState->hitCount;
    }

    void OnAfterHit(Spell* /*spell*/) const override
    {
        if (s_flashOfLightChildScriptState)
            ++s_flashOfLightChildScriptState->afterHitCount;
    }

    void OnSuccessfulFinish(Spell* /*spell*/) const override
    {
        if (s_flashOfLightChildScriptState)
            ++s_flashOfLightChildScriptState->successfulFinishCount;
    }
};

SpellScript* CreateFlashOfLightChildSpellScript(SpellEntry const* /*spell*/)
{
    if (s_flashOfLightChildScriptState)
        ++s_flashOfLightChildScriptState->factoryCount;
    return new SimulatorFlashOfLightChildSpellScript();
}

SpellScript* CreateSimulatorSpellScript(SpellEntry const* /*spell*/)
{
    if (s_spellScriptFixtureState)
        ++s_spellScriptFixtureState->factoryCount;
    return new SimulatorSpellScript();
}

uint32 FindSimulatorCreatureEntry()
{
    for (auto const& entry : sObjectMgr.GetCreatureInfoMap())
    {
        CreatureInfo const* info = entry.second.get();
        if (info && info->display_id[0] && info->level_min > 0)
            return entry.first;
    }
    return 0;
}

bool Near(float actual, float expected)
{
    return std::fabs(actual - expected) <= 0.02f;
}
} // namespace

bool RunAuraScriptProcSimulatorSmokeTest(std::uint32_t mapId)
{
    // F56ah is deliberately inventory-only. In the loaded Vanilla 5875 data,
    // Holy Light is a normal Heal effect, not a ScriptEffect carrier; the
    // spell_scripts lookup below is diagnostic only and is not dispatched by
    // this effect. Record the loaded row without fabricating a child spell or
    // mutating ScriptMgr/runtime state.
    constexpr uint32 HolyLightSpellId = 635;
    SpellEntry const* holyLightSpell = sSpellMgr.GetSpellEntry(HolyLightSpellId);
    if (!holyLightSpell)
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56ah could not resolve the loaded Holy Light SpellEntry 635.");
        return false;
    }

    ScriptMapMap::const_iterator holyLightScripts = sSpellScripts.find(HolyLightSpellId);
    uint32 const holyLightScriptRows = holyLightScripts == sSpellScripts.end()
        ? 0u : static_cast<uint32>(holyLightScripts->second.size());

    bool const holyLightDirectHealShape =
        holyLightSpell->SpellFamilyName == SPELLFAMILY_PALADIN &&
        holyLightSpell->Effect[0] == SPELL_EFFECT_HEAL &&
        holyLightSpell->Effect[1] == SPELL_EFFECT_NONE &&
        holyLightSpell->Effect[2] == SPELL_EFFECT_NONE &&
        holyLightSpell->EffectApplyAuraName[0] == 0 &&
        holyLightSpell->EffectApplyAuraName[1] == 0 &&
        holyLightSpell->EffectApplyAuraName[2] == 0 &&
        holyLightSpell->EffectTriggerSpell[0] == 0 &&
        holyLightSpell->EffectTriggerSpell[1] == 0 &&
        holyLightSpell->EffectTriggerSpell[2] == 0 &&
        holyLightSpell->EffectImplicitTargetA[0] == TARGET_UNIT_FRIEND &&
        holyLightSpell->EffectImplicitTargetB[0] == TARGET_NONE &&
        holyLightSpell->EffectImplicitTargetA[1] == TARGET_NONE &&
        holyLightSpell->EffectImplicitTargetB[1] == TARGET_NONE &&
        holyLightSpell->EffectImplicitTargetA[2] == TARGET_NONE &&
        holyLightSpell->EffectImplicitTargetB[2] == TARGET_NONE;

    sLog.Out(LOG_BASIC, LOG_LVL_BASIC,
        "[PartyBotSimulator] F56ah loaded Holy Light direct-Heal inventory: spellId=%u family=%u icon=%u "
        "effect0=%u/%u/%u/%u/%u effect1=%u/%u/%u/%u/%u effect2=%u/%u/%u/%u/%u "
        "scriptRowsDiagnosticOnly=%u directHealShape=%u.",
        HolyLightSpellId, holyLightSpell->SpellFamilyName, holyLightSpell->SpellIconID,
        holyLightSpell->Effect[0], holyLightSpell->EffectApplyAuraName[0],
        holyLightSpell->EffectTriggerSpell[0], holyLightSpell->EffectImplicitTargetA[0],
        holyLightSpell->EffectImplicitTargetB[0],
        holyLightSpell->Effect[1], holyLightSpell->EffectApplyAuraName[1],
        holyLightSpell->EffectTriggerSpell[1], holyLightSpell->EffectImplicitTargetA[1],
        holyLightSpell->EffectImplicitTargetB[1],
        holyLightSpell->Effect[2], holyLightSpell->EffectApplyAuraName[2],
        holyLightSpell->EffectTriggerSpell[2], holyLightSpell->EffectImplicitTargetA[2],
        holyLightSpell->EffectImplicitTargetB[2],
        holyLightScriptRows, holyLightDirectHealShape ? 1u : 0u);

    if (!holyLightDirectHealShape)
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56ah Holy Light no longer matches the audited single-target direct-Heal shape.");
        return false;
    }

    if (holyLightScripts != sSpellScripts.end())
    {
        uint32 rowIndex = 0;
        for (ScriptMap::const_iterator rowItr = holyLightScripts->second.begin();
            rowItr != holyLightScripts->second.end(); ++rowItr, ++rowIndex)
        {
            ScriptInfo const& row = rowItr->second;
            uint32 childSpellId = 0;
            uint32 childSpellFlags = 0;
            if (row.command == SCRIPT_COMMAND_CAST_SPELL)
            {
                childSpellId = row.castSpell.spellId;
                childSpellFlags = row.castSpell.flags;
            }

            sLog.Out(LOG_BASIC, LOG_LVL_BASIC,
                "[PartyBotSimulator] F56ah Holy Light spell_scripts row: index=%u key=%u id=%u delay=%u "
                "command=%u targetType=%u targetParam1=%u targetParam2=%u condition=%u "
                "castSpellId=%u castSpellFlags=%u.",
                rowIndex, rowItr->first, row.id, row.delay, row.command, row.target_type,
                row.target_param1, row.target_param2, row.condition, childSpellId, childSpellFlags);
        }
    }

    uint32 const creatureEntry = FindSimulatorCreatureEntry();
    SpellEntry const* auraSpellConst = sSpellMgr.GetSpellEntry(SimulatorAuraSpellId);
    SpellEntry const* rootSpell = sSpellMgr.GetSpellEntry(RootHealSpellId);
    SpellEntry const* childSpell = sSpellMgr.GetSpellEntry(ChildHealSpellId);
    if (!creatureEntry || !auraSpellConst || !rootSpell || !childSpell ||
        !rootSpell->IsPositiveSpell() || !childSpell->IsPositiveSpell())
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56c could not resolve the fixture Creature or Vanilla heal/aura SpellEntries.");
        return false;
    }

    Map* map = sMapMgr.CreateTestMap(mapId, true, 0.0f, 0.0f);
    if (!map)
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56c could not create its isolated test Map.");
        return false;
    }

    Creature* caster = nullptr;
    Creature* target = nullptr;
    Creature* auraSource = nullptr;
    Creature* hostile0 = nullptr;
    Creature* hostile1 = nullptr;
    bool passed = false;
    uint32 const oldAuraScriptId = auraSpellConst->ScriptId;

    uint32 const syntheticScriptId = sScriptMgr.GetScriptIdsCount();
    Script fixtureScript;
    fixtureScript.Name = "PartyBotAuraProcSimulatorFixture";
    fixtureScript.GetAuraScript = &CreateSimulatorAuraProcScript;
    Script* const previousScript = ExchangeScriptForSimulator(
        syntheticScriptId, &fixtureScript);

    SpellEntry* auraSpell = const_cast<SpellEntry*>(auraSpellConst);
    auraSpell->ScriptId = syntheticScriptId;

    AuraProcFixtureState state;
    s_auraProcFixtureState = &state;

    do
    {
        caster = map->SummonCreature(creatureEntry, 0.0f, 0.0f, 0.0f, 0.0f);
        target = caster; // Preserve the self-targeted fixture shape; no root cast occurs.
        auraSource = map->SummonCreature(creatureEntry, 2.0f, 0.0f, 0.0f, 0.0f);
        hostile0 = map->SummonCreature(creatureEntry, 4.0f, 0.0f, 0.0f, 0.0f);
        hostile1 = map->SummonCreature(creatureEntry, 6.0f, 0.0f, 0.0f, 0.0f);
        if (!caster || !target || !auraSource || !hostile0 || !hostile1)
            break;

        caster->SetFactionTemplateId(1);
        auraSource->SetFactionTemplateId(1);
        hostile0->SetFactionTemplateId(2);
        hostile1->SetFactionTemplateId(2);

        caster->SetLevel(60);
        auraSource->SetLevel(60);
        hostile0->SetLevel(60);
        hostile1->SetLevel(60);
        target->SetMaxHealth(5000);
        target->SetHealth(1);

        hostile0->SetInCombatWith(target);
        hostile1->SetInCombatWith(target);
        hostile0->AddThreat(target, 100.0f);
        hostile1->AddThreat(target, 100.0f);

        float const hostile0Before = hostile0->GetThreatManager().getThreat(target);
        float const hostile1Before = hostile1->GetThreatManager().getThreat(target);
        if (hostile0Before <= 0.0f || hostile1Before <= 0.0f)
            break;

        // Apply the buff from a different friendly unit. Core intentionally
        // suppresses a just-applied aura when its caster GUID is the proc actor;
        // the simulator runs before the world loop advances game time.
        SpellAuraHolder* aura = caster->AddAura(
            SimulatorAuraSpellId, 0, auraSource);
        if (!aura || !caster->HasAura(SimulatorAuraSpellId))
            break;
        state.scriptAttached = aura->GetAuraScript() != nullptr;
        if (!state.scriptAttached)
            break;

        state.target = target;
        state.targetHealthBeforeRoot = target->GetHealth();

        // Keep the fixture actor-neutral: a summoned Creature is not a Priest
        // Player, so casting the Priest-only Desperate Prayer spell here can
        // return SPELL_CAST_OK without applying its class-specific effect.
        // Apply the root heal through Core's normal DealHeal primitive, then
        // feed the equivalent direct-helpful-spell event into the real proc
        // dispatcher. Spell::DoAllEffectOnTarget uses this same ordering:
        // ProcDamageAndSpell first, DealHeal second, assist threat last.
        uint32 const requestedRootHeal = 600;
        caster->ProcDamageAndSpell(ProcSystemArguments(
            target, PROC_FLAG_DEAL_HELPFUL_SPELL, PROC_FLAG_TAKE_HELPFUL_SPELL,
            PROC_EX_NORMAL_HIT, requestedRootHeal, requestedRootHeal,
            BASE_ATTACK, rootSpell));
        // The opt-in simulator exits before the normal World loop. If Core is
        // configured to defer ordinary aura procs, drain only this actor's
        // pending proc queue so both real AuraScript proc sides are exercised.
        uint32 const procDelay = sWorld.getConfig(CONFIG_UINT32_SPELL_PROC_DELAY);
        caster->UpdatePendingProcs(procDelay + 1);

        int32 const rootGain = caster->DealHeal(
            target, requestedRootHeal, rootSpell, false);
        state.rootEffectiveGain = rootGain > 0
            ? static_cast<uint32>(rootGain) : 0;
        if (state.rootEffectiveGain)
        {
            float const classThreatModifier =
                caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
            target->GetHostileRefManager().threatAssist(
                caster,
                static_cast<float>(state.rootEffectiveGain) *
                    classThreatModifier * sSpellMgr.GetSpellThreatMultiplier(rootSpell),
                rootSpell);
        }
        uint32 const totalEffectiveGain = target->GetHealth() -
            state.targetHealthBeforeRoot;
        float const hostile0After = hostile0->GetThreatManager().getThreat(target);
        float const hostile1After = hostile1->GetThreatManager().getThreat(target);
        float const hostile0Delta = hostile0After - hostile0Before;
        float const hostile1Delta = hostile1After - hostile1Before;
        float const expectedPerReference =
            0.5f * static_cast<float>(totalEffectiveGain) / 2.0f;

        bool const callbackParity =
            state.scriptAttached &&
            state.rootCheckProcCount == 2 &&
            state.rootAttackerCheckProcCount == 1 &&
            state.rootRecipientCheckProcCount == 1 &&
            // Triggered child casts do not enter the Core proc pipeline.
            state.childCheckProcCount == 0 &&
            state.onProcCount == 1 &&
            state.childCastResult == SPELL_CAST_OK &&
            state.rootEffectiveGain > 0 &&
            state.childEffectiveGain > 0 &&
            state.rootEffectiveGain + state.childEffectiveGain == totalEffectiveGain;
        bool const threatParity =
            Near(hostile0Delta, expectedPerReference) &&
            Near(hostile1Delta, expectedPerReference);

        bool const rootHealApplied = state.rootEffectiveGain > 0;
        passed = rootHealApplied && callbackParity && threatParity;
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] F56c AuraScript child-heal closure: "
            "rootDispatch=1 scriptAttached=%u rootCheck=%u attackerCheck=%u recipientCheck=%u "
            "childCheck=%u onProc=%u childCast=%u rootHealApplied=%u "
            "rootGain=%u childGain=%u totalGain=%u refs=2 "
            "expectedPerReference=%.3f actualThreat=%.3f/%.3f "
            "callbackParity=%u threatParity=%u.",
            state.scriptAttached, state.rootCheckProcCount,
            state.rootAttackerCheckProcCount, state.rootRecipientCheckProcCount,
            state.childCheckProcCount, state.onProcCount,
            state.childCastResult == SPELL_CAST_OK, rootHealApplied,
            state.rootEffectiveGain, state.childEffectiveGain,
            totalEffectiveGain, expectedPerReference, hostile0Delta,
            hostile1Delta, callbackParity, threatParity);
    }
    while (false);

    if (caster)
        caster->RemoveAurasDueToSpell(SimulatorAuraSpellId);
    s_auraProcFixtureState = nullptr;
    auraSpell->ScriptId = oldAuraScriptId;
    ExchangeScriptForSimulator(syntheticScriptId, previousScript);

    // Test-map destruction owns the temporary summons; request ordinary Core
    // removal first so their threat references and Aura holders are released.
    if (caster)
        map->AddObjectToRemoveList(caster);
    if (target && target != caster)
        map->AddObjectToRemoveList(target);
    if (auraSource)
        map->AddObjectToRemoveList(auraSource);
    if (hostile0)
        map->AddObjectToRemoveList(hostile0);
    if (hostile1)
        map->AddObjectToRemoveList(hostile1);
    map->Update(1);
    sMapMgr.DeleteTestMap(map);

    if (passed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56c exercised the real AuraScript OnCheckProc attacker/recipient checks and one OnProc through Core's ProcDamageAndSpell dispatcher; the fixture applied the root heal through Core DealHeal and OnProc cast one real triggered Lesser Heal child, both effective gains and hostile ThreatManager deltas matched, and all temporary script/Aura/Map state was restored.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56c AuraScript callback/child-heal fixture failed or did not close its measured threat effects.");

    return passed;
}

bool RunSpellScriptSimulatorSmokeTest(std::uint32_t mapId)
{
    uint32 const creatureEntry = FindSimulatorCreatureEntry();
    SpellEntry const* childSpellConst = sSpellMgr.GetSpellEntry(ChildHealSpellId);
    if (!creatureEntry || !childSpellConst ||
        childSpellConst->Effect[EFFECT_INDEX_0] != SPELL_EFFECT_HEAL ||
        !childSpellConst->IsPositiveSpell())
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56d could not resolve a Creature or the Vanilla Lesser Heal effect.");
        return false;
    }

    Map* map = sMapMgr.CreateTestMap(mapId, true, 0.0f, 0.0f);
    if (!map)
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56d could not create its isolated test Map.");
        return false;
    }

    Creature* caster = nullptr;
    Creature* target = nullptr;
    bool passed = false;
    bool factoryAndInitParity = false;
    bool checkParity = false;
    bool callbackParity = false;
    bool rejectionParity = false;
    uint32 const oldScriptId = childSpellConst->ScriptId;
    uint32 const syntheticScriptId = sScriptMgr.GetScriptIdsCount();

    Script fixtureScript;
    fixtureScript.Name = "PartyBotSpellScriptSimulatorFixture";
    fixtureScript.GetSpellScript = &CreateSimulatorSpellScript;
    Script* const previousScript = ExchangeScriptForSimulator(
        syntheticScriptId, &fixtureScript);

    SpellEntry* childSpell = const_cast<SpellEntry*>(childSpellConst);
    childSpell->ScriptId = syntheticScriptId;

    SpellScriptFixtureState state;
    s_spellScriptFixtureState = &state;

    SpellCastResult acceptedResult = SPELL_FAILED_ERROR;
    SpellCastResult rejectedResult = SPELL_CAST_OK;
    uint32 acceptedHeal = 0;
    uint32 rejectedHeal = 0;
    uint32 healthBeforeRejected = 0;

    do
    {
        caster = map->SummonCreature(creatureEntry, 0.0f, 0.0f, 0.0f, 0.0f);
        target = map->SummonCreature(creatureEntry, 2.0f, 0.0f, 0.0f, 0.0f);
        if (!caster || !target)
            break;

        caster->SetFactionTemplateId(1);
        target->SetFactionTemplateId(1);
        caster->SetLevel(60);
        target->SetLevel(60);
        target->SetMaxHealth(5000);
        target->SetHealth(1);

        uint32 const healthBeforeAccepted = target->GetHealth();
        acceptedResult = caster->CastSpell(
            target, childSpell, true, nullptr, nullptr, caster->GetObjectGuid());
        uint32 const healthAfterAccepted = target->GetHealth();
        acceptedHeal = healthAfterAccepted > healthBeforeAccepted
            ? healthAfterAccepted - healthBeforeAccepted : 0;

        // The same real Core SpellEntry is replayed, but the attached SpellScript
        // now vetoes it during CheckCast. No success/effect callback may run.
        state.rejectNextCast = true;
        healthBeforeRejected = target->GetHealth();
        rejectedResult = caster->CastSpell(
            target, childSpell, true, nullptr, nullptr, caster->GetObjectGuid());
        uint32 const healthAfterRejected = target->GetHealth();
        rejectedHeal = healthAfterRejected > healthBeforeRejected
            ? healthAfterRejected - healthBeforeRejected : 0;

        // Triggered spells finish synchronously, while their SpellEvents are
        // still owned by the fixture Unit until the next Core Map update.
        map->Update(1);

        factoryAndInitParity =
            state.factoryCount == 2 && state.initCount == 2;
        checkParity =
            state.checkCount == 2 &&
            state.acceptedCheckCount == 1 &&
            state.rejectedCheckCount == 1;
        callbackParity =
            state.successfulStartCount == 1 &&
            state.onCastCount == 1 &&
            state.effectExecuteCount == 1 &&
            state.effectIndexZeroCount == 1 &&
            state.hitCount == 1 &&
            state.afterHitCount == 1 &&
            state.successfulFinishCount == 1;
        rejectionParity =
            acceptedResult == SPELL_CAST_OK &&
            rejectedResult == SPELL_FAILED_BAD_TARGETS &&
            acceptedHeal > 0 &&
            rejectedHeal == 0 &&
            target->GetHealth() == healthBeforeRejected;

        passed = factoryAndInitParity && checkParity &&
            callbackParity && rejectionParity;
    }
    while (false);

    s_spellScriptFixtureState = nullptr;
    childSpell->ScriptId = oldScriptId;
    ExchangeScriptForSimulator(syntheticScriptId, previousScript);
    bool const scriptSlotRestored = childSpell->ScriptId == oldScriptId;
    passed = passed && scriptSlotRestored;

    sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
        "[PartyBotSimulator] F56d SpellScript lifecycle: "
        "factory=%u init=%u check=%u acceptedCheck=%u rejectedCheck=%u "
        "start=%u onCast=%u effect=%u effect0=%u hit=%u afterHit=%u finish=%u "
        "acceptedResult=%u rejectedResult=%u healGain=%u rejectedHeal=%u "
        "factoryAndInitParity=%u checkParity=%u acceptedCallbackParity=%u "
        "rejectionParity=%u scriptSlotRestored=%u.",
        state.factoryCount, state.initCount, state.checkCount,
        state.acceptedCheckCount, state.rejectedCheckCount,
        state.successfulStartCount, state.onCastCount,
        state.effectExecuteCount, state.effectIndexZeroCount,
        state.hitCount, state.afterHitCount, state.successfulFinishCount,
        static_cast<uint32>(acceptedResult), static_cast<uint32>(rejectedResult),
        acceptedHeal, rejectedHeal, factoryAndInitParity, checkParity,
        callbackParity, rejectionParity, scriptSlotRestored);

    if (caster)
        map->AddObjectToRemoveList(caster);
    if (target)
        map->AddObjectToRemoveList(target);
    map->Update(1);
    sMapMgr.DeleteTestMap(map);

    if (passed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56d created real SpellScript instances through ScriptMgr, exercised OnInit/OnCheckCast/OnSuccessfulStart/OnCast/OnEffectExecute/OnHit/OnAfterHit/OnSuccessfulFinish on a real triggered Lesser Heal, then proved an OnCheckCast veto blocked the second spell's effects and restored the synthetic ScriptMgr slot.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56d SpellScript factory/callback lifecycle fixture failed or did not restore its script slot.");

    return passed;
}


bool RunFlashOfLightScriptEffectSimulatorSmokeTest(std::uint32_t mapId)
{
    uint32 const creatureEntry = FindSimulatorCreatureEntry();
    SpellEntry const* flashSpellConst = sSpellMgr.GetSpellEntry(FlashOfLightSpellId);
    SpellEntry const* childSpellConst =
        sSpellMgr.GetSpellEntry(FlashOfLightChildHealSpellId);

    uint32 scriptEffectMask = 0;
    if (flashSpellConst)
    {
        for (uint32 i = 0; i < MAX_EFFECT_INDEX; ++i)
        {
            if (flashSpellConst->Effect[i] == SPELL_EFFECT_SCRIPT_EFFECT)
                scriptEffectMask |= (1u << i);
        }
    }

    bool const rootShapeValid =
        flashSpellConst &&
        flashSpellConst->SpellFamilyName == SPELLFAMILY_PALADIN &&
        flashSpellConst->SpellIconID == 242 &&
        scriptEffectMask == 1u;
    bool const childShapeValid =
        childSpellConst &&
        childSpellConst->Effect[EFFECT_INDEX_0] == SPELL_EFFECT_HEAL &&
        childSpellConst->IsPositiveSpell();
    if (!creatureEntry || !rootShapeValid || !childShapeValid)
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56e Vanilla Flash of Light/19993 data gate failed: "
            "creature=%u rootPresent=%u family=%u icon=%u scriptEffectMask=%u "
            "childPresent=%u childEffect0=%u childPositive=%u.",
            creatureEntry != 0, flashSpellConst != nullptr,
            flashSpellConst ? flashSpellConst->SpellFamilyName : 0,
            flashSpellConst ? flashSpellConst->SpellIconID : 0,
            scriptEffectMask, childSpellConst != nullptr,
            childSpellConst ? childSpellConst->Effect[EFFECT_INDEX_0] : 0,
            childSpellConst && childSpellConst->IsPositiveSpell());
        return false;
    }

    Map* map = sMapMgr.CreateTestMap(mapId, true, 0.0f, 0.0f);
    if (!map)
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56e could not create its isolated test Map.");
        return false;
    }

    Creature* caster = nullptr;
    Creature* target = nullptr;
    Creature* hostile0 = nullptr;
    Creature* hostile1 = nullptr;
    Creature* hostile2 = nullptr;
    Creature* decoyTarget = nullptr;
    bool passed = false;

    SpellEntry* childSpell = const_cast<SpellEntry*>(childSpellConst);
    uint32 const oldScriptId = childSpellConst->ScriptId;
    uint32 const syntheticScriptId = sScriptMgr.GetScriptIdsCount();
    Script fixtureScript;
    fixtureScript.Name = "PartyBotFlashOfLightChildSimulatorFixture";
    fixtureScript.GetSpellScript = &CreateFlashOfLightChildSpellScript;
    Script* const previousScript =
        ExchangeScriptForSimulator(syntheticScriptId, &fixtureScript);
    childSpell->ScriptId = syntheticScriptId;

    FlashOfLightChildScriptState state;
    FlashOfLightChildScriptState rejectedState;
    FlashOfLightChildScriptState decoyRecipientState;
    FlashOfLightChildScriptState effectVetoState;
    FlashOfLightChildScriptState inverseRejectedState;
    FlashOfLightChildScriptState successfulCompletionState;
    s_flashOfLightChildScriptState = &state;

    SpellCastResult castResult = SPELL_FAILED_ERROR;
    uint32 healGain = 0;
    float hostile0Delta = 0.0f;
    float hostile1Delta = 0.0f;
    float hostile0RecipientThreatDelta = 0.0f;
    float hostile1RecipientThreatDelta = 0.0f;
    float hostile2HealerThreatDelta = 0.0f;
    float hostile2DecoyThreatDelta = 0.0f;
    float expectedPerReference = 0.0f;
    uint32 targetRefCount = 0;
    uint32 decoyRefCount = 0;
    bool targetReferenceSetExact = false;
    bool decoyReferenceSetExact = false;
    bool decoyUnhealed = false;
    bool noThreatLeak = false;
    bool f56iBehaviorPassed = false;
    bool f56jPassed = false;
    bool f56jNoEffects = false;
    bool f56kPassed = false;
    bool f56kCallbackParity = false;
    bool f56kNoCrossRecipientThreat = false;
    bool f56kThreatParity = false;
    SpellCastResult f56kRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56kTargetHealthBefore = 0;
    uint32 f56kTargetHealthAfter = 0;
    uint32 f56kDecoyHealthBefore = 0;
    uint32 f56kDecoyHealthAfter = 0;
    uint32 f56kHealGain = 0;
    float f56kTargetHealerThreatDelta0 = 0.0f;
    float f56kTargetHealerThreatDelta1 = 0.0f;
    float f56kDecoyHealerThreatDelta = 0.0f;
    float f56kTargetRecipientThreatDelta0 = 0.0f;
    float f56kTargetRecipientThreatDelta1 = 0.0f;
    float f56kDecoyRecipientThreatDelta = 0.0f;
    float f56kExpectedPerReference = 0.0f;
    SpellCastResult f56lRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56lTargetHealthBefore = 0;
    uint32 f56lTargetHealthAfter = 0;
    uint32 f56lDecoyHealthBefore = 0;
    uint32 f56lDecoyHealthAfter = 0;
    float f56lHealerThreatDelta0 = 0.0f;
    float f56lHealerThreatDelta1 = 0.0f;
    float f56lDecoyHealerThreatDelta = 0.0f;
    float f56lRecipientThreatDelta0 = 0.0f;
    float f56lRecipientThreatDelta1 = 0.0f;
    float f56lDecoyRecipientThreatDelta = 0.0f;
    bool f56lTargetHealthUnchanged = false;
    bool f56lDecoyHealthUnchanged = false;
    bool f56lNoEffects = false;
    bool f56lPassed = false;
    SpellCastResult f56mRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56mTargetHealthBefore = 0;
    uint32 f56mTargetHealthAfter = 0;
    uint32 f56mDecoyHealthBefore = 0;
    uint32 f56mDecoyHealthAfter = 0;
    float f56mHealerThreatDelta0 = 0.0f;
    float f56mHealerThreatDelta1 = 0.0f;
    float f56mDecoyHealerThreatDelta = 0.0f;
    float f56mRecipientThreatDelta0 = 0.0f;
    float f56mRecipientThreatDelta1 = 0.0f;
    float f56mDecoyRecipientThreatDelta = 0.0f;
    bool f56mTargetHealthUnchanged = false;
    bool f56mDecoyHealthUnchanged = false;
    bool f56mNoEffects = false;
    bool f56mPassed = false;
    SpellCastResult f56nRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56nTargetHealthBefore = 0;
    uint32 f56nTargetHealthAfter = 0;
    uint32 f56nDecoyHealthBefore = 0;
    uint32 f56nDecoyHealthAfter = 0;
    uint32 f56nDecoyHealGain = 0;
    float f56nHealerThreatDelta0 = 0.0f;
    float f56nHealerThreatDelta1 = 0.0f;
    float f56nDecoyHealerThreatDelta = 0.0f;
    float f56nTargetRecipientThreatDelta0 = 0.0f;
    float f56nTargetRecipientThreatDelta1 = 0.0f;
    float f56nTargetRecipientThreatDelta2 = 0.0f;
    float f56nDecoyRecipientThreatDelta0 = 0.0f;
    float f56nDecoyRecipientThreatDelta1 = 0.0f;
    float f56nDecoyRecipientThreatDelta2 = 0.0f;
    float f56nExpectedPerReference = 0.0f;
    bool f56nTargetHealthUnchanged = false;
    bool f56nDecoyHealed = false;
    bool f56nCallbackParity = false;
    bool f56nThreatParity = false;
    bool f56nNoCrossRecipientThreat = false;
    bool f56nPassed = false;
    FlashOfLightChildScriptState targetInvalidatedState;
    SpellCastResult f56oRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56oTargetHealthBefore = 0;
    uint32 f56oTargetHealthAfter = 0;
    uint32 f56oDecoyHealthBefore = 0;
    uint32 f56oDecoyHealthAfter = 0;
    uint32 f56oDecoyHealGain = 0;
    float f56oHealerThreatDelta0 = 0.0f;
    float f56oHealerThreatDelta1 = 0.0f;
    float f56oDecoyHealerThreatDelta = 0.0f;
    float f56oTargetRecipientThreatDelta0 = 0.0f;
    float f56oTargetRecipientThreatDelta1 = 0.0f;
    bool f56oCallbacksOrdered = false;
    bool f56oTargetInvalidated = false;
    bool f56oNoHeal = false;
    bool f56oNoThreat = false;
    bool f56oPassed = false;
    FlashOfLightChildScriptState dynamicReferenceState;
    FlashOfLightChildScriptState dynamicReferenceRemovalState;
    SpellCastResult f56pRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56pTargetHealthBefore = 0;
    uint32 f56pTargetHealthAfter = 0;
    uint32 f56pDecoyHealthBefore = 0;
    uint32 f56pDecoyHealthAfter = 0;
    uint32 f56pDecoyHealGain = 0;
    uint32 f56pInitialRecipientRefCount = 0;
    uint32 f56pFinalRecipientRefCount = 0;
    uint32 f56pObservedRecipientRefCount = 0;
    float f56pHealerThreatDelta0 = 0.0f;
    float f56pHealerThreatDelta1 = 0.0f;
    float f56pHealerThreatDelta2 = 0.0f;
    float f56pDecoyRecipientThreatDelta0 = 0.0f;
    float f56pDecoyRecipientThreatDelta2 = 0.0f;
    float f56pControlRecipientThreatDelta0 = 0.0f;
    float f56pControlRecipientThreatDelta1 = 0.0f;
    float f56pExpectedPerReference = 0.0f;
    bool f56pInitialRecipientSetExact = false;
    bool f56pFinalRecipientSetExact = false;
    bool f56pCallbacksOrdered = false;
    bool f56pThreatParity = false;
    bool f56pNoCrossRecipientThreat = false;
    bool f56pPassed = false;
    SpellCastResult f56qRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56qTargetHealthBefore = 0;
    uint32 f56qTargetHealthAfter = 0;
    uint32 f56qDecoyHealthBefore = 0;
    uint32 f56qDecoyHealthAfter = 0;
    uint32 f56qDecoyHealGain = 0;
    uint32 f56qInitialRecipientRefCount = 0;
    uint32 f56qFinalRecipientRefCount = 0;
    uint32 f56qObservedRecipientRefCount = 0;
    float f56qHealerThreatDelta0 = 0.0f;
    float f56qHealerThreatDelta1 = 0.0f;
    float f56qHealerThreatDelta2 = 0.0f;
    float f56qDecoyRecipientThreatBefore0 = 0.0f;
    float f56qDecoyRecipientThreatBefore2 = 0.0f;
    float f56qDecoyRecipientThreatDelta0 = 0.0f;
    float f56qDecoyRecipientThreatDelta2 = 0.0f;
    float f56qRemovedRecipientThreatAfter = 0.0f;
    float f56qControlRecipientThreatDelta0 = 0.0f;
    float f56qControlRecipientThreatDelta1 = 0.0f;
    float f56qExpectedPerReference = 0.0f;
    bool f56qInitialRecipientSetExact = false;
    bool f56qFinalRecipientSetExact = false;
    bool f56qCallbacksOrdered = false;
    bool f56qThreatParity = false;
    bool f56qNoCrossRecipientThreat = false;
    bool f56qPassed = false;
    FlashOfLightChildScriptState effectTimeReferenceRemovalState;
    SpellCastResult f56rRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56rTargetHealthBefore = 0;
    uint32 f56rTargetHealthAfter = 0;
    uint32 f56rDecoyHealthBefore = 0;
    uint32 f56rDecoyHealthAfter = 0;
    uint32 f56rDecoyHealGain = 0;
    uint32 f56rInitialRecipientRefCount = 0;
    uint32 f56rFinalRecipientRefCount = 0;
    uint32 f56rObservedRecipientRefCount = 0;
    float f56rHealerThreatDelta0 = 0.0f;
    float f56rHealerThreatDelta1 = 0.0f;
    float f56rHealerThreatDelta2 = 0.0f;
    float f56rDecoyRecipientThreatBefore0 = 0.0f;
    float f56rDecoyRecipientThreatBefore2 = 0.0f;
    float f56rDecoyRecipientThreatDelta0 = 0.0f;
    float f56rDecoyRecipientThreatDelta2 = 0.0f;
    float f56rRemovedRecipientThreatAfter = 0.0f;
    float f56rControlRecipientThreatDelta0 = 0.0f;
    float f56rControlRecipientThreatDelta1 = 0.0f;
    float f56rExpectedPerReference = 0.0f;
    bool f56rInitialRecipientSetExact = false;
    bool f56rFinalRecipientSetExact = false;
    bool f56rCallbacksOrdered = false;
    bool f56rThreatParity = false;
    bool f56rNoCrossRecipientThreat = false;
    bool f56rPassed = false;
    FlashOfLightChildScriptState effectTimeReferenceExpansionState;
    SpellCastResult f56afRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56afTargetHealthBefore = 0;
    uint32 f56afTargetHealthAfter = 0;
    uint32 f56afDecoyHealthBefore = 0;
    uint32 f56afDecoyHealthAfter = 0;
    uint32 f56afDecoyHealGain = 0;
    uint32 f56afInitialRecipientRefCount = 0;
    uint32 f56afFinalRecipientRefCount = 0;
    uint32 f56afObservedRecipientRefCount = 0;
    float f56afHealerThreatDelta0 = 0.0f;
    float f56afHealerThreatDelta1 = 0.0f;
    float f56afHealerThreatDelta2 = 0.0f;
    float f56afRecipientThreatBefore0 = 0.0f;
    float f56afRecipientThreatBefore2 = 0.0f;
    float f56afRecipientThreatDelta0 = 0.0f;
    float f56afRecipientThreatDelta2 = 0.0f;
    float f56afAddedRecipientThreat = 0.0f;
    float f56afControlRecipientThreatDelta0 = 0.0f;
    float f56afControlRecipientThreatDelta1 = 0.0f;
    float f56afExpectedPerReference = 0.0f;
    bool f56afInitialRecipientSetExact = false;
    bool f56afFinalRecipientSetExact = false;
    bool f56afCallbacksOrdered = false;
    bool f56afThreatParity = false;
    bool f56afNoCrossRecipientThreat = false;
    bool f56afNoPendingRootCast = false;
    bool f56afPassed = false;
    FlashOfLightChildScriptState effectTimeMultiReferenceExpansionState;
    SpellCastResult f56agRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56agTargetHealthBefore = 0;
    uint32 f56agTargetHealthAfter = 0;
    uint32 f56agDecoyHealthBefore = 0;
    uint32 f56agDecoyHealthAfter = 0;
    uint32 f56agDecoyHealGain = 0;
    uint32 f56agInitialRecipientRefCount = 0;
    uint32 f56agInitialObservedReferenceCount = 0;
    uint32 f56agFinalRecipientRefCount = 0;
    uint32 f56agFinalObservedReferenceCount = 0;
    float f56agHealerThreatDelta0 = 0.0f;
    float f56agHealerThreatDelta1 = 0.0f;
    float f56agHealerThreatDelta2 = 0.0f;
    float f56agRecipientThreatBefore0 = 0.0f;
    float f56agRecipientThreatBefore1 = 0.0f;
    float f56agRecipientThreatBefore2 = 0.0f;
    float f56agRecipientThreatDelta0 = 0.0f;
    float f56agRecipientThreatDelta1 = 0.0f;
    float f56agRecipientThreatDelta2 = 0.0f;
    float f56agAddedRecipientThreat1 = 0.0f;
    float f56agAddedRecipientThreat2 = 0.0f;
    float f56agRemovedRecipientThreatAfter1 = 0.0f;
    float f56agRemovedRecipientThreatAfter2 = 0.0f;
    float f56agControlRecipientThreatDelta0 = 0.0f;
    float f56agControlRecipientThreatDelta1 = 0.0f;
    float f56agControlRecipientThreatDelta2 = 0.0f;
    float f56agExpectedPerReference = 0.0f;
    bool f56agPriorExpansionRetired = false;
    bool f56agInitialRecipientSetExact = false;
    bool f56agFinalRecipientSetExact = false;
    bool f56agCallbacksOrdered = false;
    bool f56agThreatParity = false;
    bool f56agNoCrossRecipientThreat = false;
    bool f56agNoPendingRootCast = false;
    bool f56agReferencesCleaned = false;
    bool f56agPassed = false;
    FlashOfLightChildScriptState f56sTargetRootState;
    FlashOfLightChildScriptState f56sDecoyRootState;
    SpellCastResult f56sTargetRootCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56sDecoyRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56sTargetHealthBefore = 0;
    uint32 f56sTargetHealthAfterTargetRoot = 0;
    uint32 f56sTargetHealthAfterBothRoots = 0;
    uint32 f56sTargetHealGain = 0;
    uint32 f56sDecoyHealthBefore = 0;
    uint32 f56sDecoyHealthAfterTargetRoot = 0;
    uint32 f56sDecoyHealthAfterDecoyRoot = 0;
    uint32 f56sDecoyHealGain = 0;
    uint32 f56sTargetInitialRefs = 0;
    uint32 f56sDecoyInitialRefs = 0;
    uint32 f56sTargetFinalRefs = 0;
    uint32 f56sDecoyFinalRefs = 0;
    uint32 f56sTargetObservedRefs = 0;
    uint32 f56sDecoyObservedRefs = 0;
    float f56sTargetRootHealerThreatDelta0 = 0.0f;
    float f56sTargetRootHealerThreatDelta1 = 0.0f;
    float f56sTargetRootHealerThreatDelta2 = 0.0f;
    float f56sDecoyRootHealerThreatDelta0 = 0.0f;
    float f56sDecoyRootHealerThreatDelta1 = 0.0f;
    float f56sDecoyRootHealerThreatDelta2 = 0.0f;
    float f56sSharedHostileTotalThreatDelta = 0.0f;
    float f56sExpectedTargetPerReference = 0.0f;
    float f56sExpectedDecoyPerReference = 0.0f;
    float f56sExpectedSharedTotal = 0.0f;
    float f56sRecipientThreatDeltaH0Target = 0.0f;
    float f56sRecipientThreatDeltaH1Target = 0.0f;
    float f56sRecipientThreatDeltaH0Decoy = 0.0f;
    float f56sRecipientThreatDeltaH2Decoy = 0.0f;
    bool f56sReferenceSetsExact = false;
    bool f56sTargetRootCallbacks = false;
    bool f56sDecoyRootCallbacks = false;
    bool f56sTargetRootIsolated = false;
    bool f56sDecoyRootIsolated = false;
    bool f56sRecipientRowsUnchanged = false;
    bool f56sThreatParity = false;
    bool f56sPassed = false;
    FlashOfLightChildScriptState f56tValidRootState;
    SpellCastResult f56tRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56tTargetHealthBefore = 0;
    uint32 f56tTargetHealthAfter = 0;
    uint32 f56tTargetHealGain = 0;
    uint32 f56tFailedRootDecoyHealthBefore = 0;
    uint32 f56tFailedRootDecoyHealthAfter = 0;
    uint32 f56tTargetInitialRefs = 0;
    uint32 f56tTargetFinalRefs = 0;
    uint32 f56tTargetObservedRefs = 0;
    float f56tHealerThreatDelta0 = 0.0f;
    float f56tHealerThreatDelta1 = 0.0f;
    float f56tHealerThreatDelta2 = 0.0f;
    float f56tRecipientThreatDelta0 = 0.0f;
    float f56tRecipientThreatDelta1 = 0.0f;
    float f56tFailedRecipientThreatDelta = 0.0f;
    float f56tExpectedPerReference = 0.0f;
    bool f56tSawHostile0 = false;
    bool f56tSawHostile1 = false;
    bool f56tPriorRootNoThreat = false;
    bool f56tReferenceSetExact = false;
    bool f56tCallbacksComplete = false;
    bool f56tTargetIsolated = false;
    bool f56tRecipientRowsUnchanged = false;
    bool f56tThreatParity = false;
    bool f56tPassed = false;
    FlashOfLightChildScriptState f56uSuppressedRootState;
    FlashOfLightChildScriptState f56uValidRootState;
    SpellCastResult f56uSuppressedRootCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56uValidRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56uTargetHealthBefore = 0;
    uint32 f56uTargetHealthAfterSuppressedRoot = 0;
    uint32 f56uTargetHealthAfterValidRoot = 0;
    uint32 f56uValidRootHealGain = 0;
    uint32 f56uTargetInitialRefs = 0;
    uint32 f56uTargetFinalRefs = 0;
    uint32 f56uTargetObservedRefs = 0;
    float f56uSuppressedRootThreatDelta0 = 0.0f;
    float f56uSuppressedRootThreatDelta1 = 0.0f;
    float f56uSuppressedRootThreatDelta2 = 0.0f;
    float f56uHealerThreatDelta0 = 0.0f;
    float f56uHealerThreatDelta1 = 0.0f;
    float f56uHealerThreatDelta2 = 0.0f;
    float f56uRecipientThreatDelta0 = 0.0f;
    float f56uRecipientThreatDelta1 = 0.0f;
    float f56uExpectedPerReference = 0.0f;
    bool f56uSawHostile0 = false;
    bool f56uSawHostile1 = false;
    bool f56uReferenceSetExact = false;
    bool f56uSuppressedCallbacksComplete = false;
    bool f56uValidCallbacksComplete = false;
    bool f56uSuppressedRootNoImpact = false;
    bool f56uValidRootIsolated = false;
    bool f56uRecipientRowsUnchanged = false;
    bool f56uThreatParity = false;
    bool f56uPassed = false;
    FlashOfLightChildScriptState f56vRejectedRootState;
    FlashOfLightChildScriptState f56vValidRootState;
    SpellCastResult f56vRejectedRootCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56vValidRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56vTargetHealthBefore = 0;
    uint32 f56vTargetHealthAfterRejectedRoot = 0;
    uint32 f56vTargetHealthAfterValidRoot = 0;
    uint32 f56vValidRootHealGain = 0;
    uint32 f56vTargetInitialRefs = 0;
    uint32 f56vTargetFinalRefs = 0;
    uint32 f56vTargetObservedRefs = 0;
    uint32 f56vFinalObservedRefs = 0;
    float f56vRejectedRootThreatDelta0 = 0.0f;
    float f56vRejectedRootThreatDelta1 = 0.0f;
    float f56vRejectedRootThreatDelta2 = 0.0f;
    float f56vHealerThreatDelta0 = 0.0f;
    float f56vHealerThreatDelta1 = 0.0f;
    float f56vHealerThreatDelta2 = 0.0f;
    float f56vRecipientThreatDelta0 = 0.0f;
    float f56vRecipientThreatDelta1 = 0.0f;
    float f56vExpectedPerReference = 0.0f;
    bool f56vSawHostile0 = false;
    bool f56vSawHostile1 = false;
    bool f56vFinalSawHostile0 = false;
    bool f56vFinalSawHostile1 = false;
    bool f56vReferenceSetExact = false;
    bool f56vRejectedCallbacksComplete = false;
    bool f56vValidCallbacksComplete = false;
    bool f56vRejectedRootNoImpact = false;
    bool f56vValidRootIsolated = false;
    bool f56vRecipientRowsUnchanged = false;
    bool f56vThreatParity = false;
    bool f56vPassed = false;
    SpellCastResult f56jRootCastResult = SPELL_FAILED_ERROR;
    uint32 f56jTargetHealthBefore = 0;
    uint32 f56jTargetHealthAfter = 0;
    uint32 f56jDecoyHealthBefore = 0;
    uint32 f56jDecoyHealthAfter = 0;
    float f56jHealerThreatDelta0 = 0.0f;
    float f56jHealerThreatDelta1 = 0.0f;
    float f56jRecipientThreatDelta0 = 0.0f;
    float f56jRecipientThreatDelta1 = 0.0f;
    float f56jDecoyHealerThreatDelta = 0.0f;
    float f56jDecoyRecipientThreatDelta = 0.0f;
    bool fixtureActorsRemoved = false;
    bool noFlatThreat = false;
    bool recipientThreatPreserved = false;
    bool callbackParity = false;
    bool threatParity = false;
    bool scriptSlotRestored = false;

    do
    {
        caster = map->SummonCreature(creatureEntry, 0.0f, 0.0f, 0.0f, 0.0f);
        target = map->SummonCreature(creatureEntry, 2.0f, 0.0f, 0.0f, 0.0f);
        hostile0 = map->SummonCreature(creatureEntry, 4.0f, 0.0f, 0.0f, 0.0f);
        hostile1 = map->SummonCreature(creatureEntry, 6.0f, 0.0f, 0.0f, 0.0f);
        decoyTarget = map->SummonCreature(creatureEntry, 8.0f, 0.0f, 0.0f, 0.0f);
        hostile2 = map->SummonCreature(creatureEntry, 10.0f, 0.0f, 0.0f, 0.0f);
        if (!caster || !target || !hostile0 || !hostile1 ||
            !decoyTarget || !hostile2)
            break;

        caster->SetFactionTemplateId(1);
        target->SetFactionTemplateId(1);
        decoyTarget->SetFactionTemplateId(1);
        hostile0->SetFactionTemplateId(2);
        hostile1->SetFactionTemplateId(2);
        hostile2->SetFactionTemplateId(2);

        caster->SetLevel(60);
        target->SetLevel(60);
        decoyTarget->SetLevel(60);
        hostile0->SetLevel(60);
        hostile1->SetLevel(60);
        hostile2->SetLevel(60);
        target->SetMaxHealth(5000);
        target->SetHealth(1);
        decoyTarget->SetMaxHealth(5000);
        decoyTarget->SetHealth(1);

        hostile0->SetInCombatWith(target);
        hostile1->SetInCombatWith(target);
        hostile2->SetInCombatWith(decoyTarget);
        hostile0->AddThreat(target, 100.0f);
        hostile1->AddThreat(target, 100.0f);
        hostile2->AddThreat(decoyTarget, 100.0f);

        // The hostile references are attached to the healed recipient, but
        // Core applies heal-assist threat to the real caster/healer entry.
        float const hostile0RecipientThreatBefore =
            hostile0->GetThreatManager().getThreat(target);
        float const hostile1RecipientThreatBefore =
            hostile1->GetThreatManager().getThreat(target);
        float const hostile2DecoyThreatBefore =
            hostile2->GetThreatManager().getThreat(decoyTarget);
        float const hostile0HealerThreatBefore =
            hostile0->GetThreatManager().getThreat(caster);
        float const hostile1HealerThreatBefore =
            hostile1->GetThreatManager().getThreat(caster);
        float const hostile2HealerThreatBefore =
            hostile2->GetThreatManager().getThreat(caster);
        if (hostile0RecipientThreatBefore <= 0.0f ||
            hostile1RecipientThreatBefore <= 0.0f ||
            hostile2DecoyThreatBefore <= 0.0f ||
            !Near(hostile0HealerThreatBefore, 0.0f) ||
            !Near(hostile1HealerThreatBefore, 0.0f) ||
            !Near(hostile2HealerThreatBefore, 0.0f))
            break;

        // The decoy's only hostile reference must not be mistaken for a
        // reference of the actual heal recipient.
        uint32 targetObservedRefCount = 0;
        bool sawTargetHostile0 = false;
        bool sawTargetHostile1 = false;
        for (auto* ref = target->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++targetObservedRefCount;
            sawTargetHostile0 = sawTargetHostile0 || hostile == hostile0;
            sawTargetHostile1 = sawTargetHostile1 || hostile == hostile1;
        }
        targetRefCount = target->GetHostileRefManager().getSize();
        targetReferenceSetExact =
            targetObservedRefCount == targetRefCount &&
            targetRefCount == 2 && sawTargetHostile0 && sawTargetHostile1;

        uint32 decoyObservedRefCount = 0;
        bool sawDecoyHostile2 = false;
        for (auto* ref = decoyTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++decoyObservedRefCount;
            sawDecoyHostile2 = sawDecoyHostile2 || hostile == hostile2;
        }
        decoyRefCount = decoyTarget->GetHostileRefManager().getSize();
        decoyReferenceSetExact =
            decoyObservedRefCount == decoyRefCount &&
            decoyRefCount == 1 && sawDecoyHostile2;
        if (!targetReferenceSetExact || !decoyReferenceSetExact)
            break;

        SpellThreatEntry const* rootThreat =
            sSpellMgr.GetSpellThreatEntry(FlashOfLightSpellId);
        SpellThreatEntry const* childThreat =
            sSpellMgr.GetSpellThreatEntry(FlashOfLightChildHealSpellId);
        noFlatThreat =
            (!rootThreat || rootThreat->threat == 0) &&
            (!childThreat || childThreat->threat == 0);

        uint32 const healthBefore = target->GetHealth();
        uint32 const decoyHealthBefore = decoyTarget->GetHealth();
        castResult = caster->CastSpell(
            target, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        uint32 const healthAfter = target->GetHealth();
        uint32 const decoyHealthAfter = decoyTarget->GetHealth();
        healGain = healthAfter > healthBefore ? healthAfter - healthBefore : 0;
        decoyUnhealed = decoyHealthAfter == decoyHealthBefore;

        hostile0Delta =
            hostile0->GetThreatManager().getThreat(caster) - hostile0HealerThreatBefore;
        hostile1Delta =
            hostile1->GetThreatManager().getThreat(caster) - hostile1HealerThreatBefore;
        hostile0RecipientThreatDelta =
            hostile0->GetThreatManager().getThreat(target) - hostile0RecipientThreatBefore;
        hostile1RecipientThreatDelta =
            hostile1->GetThreatManager().getThreat(target) - hostile1RecipientThreatBefore;
        hostile2HealerThreatDelta =
            hostile2->GetThreatManager().getThreat(caster) - hostile2HealerThreatBefore;
        hostile2DecoyThreatDelta =
            hostile2->GetThreatManager().getThreat(decoyTarget) - hostile2DecoyThreatBefore;
        recipientThreatPreserved =
            Near(hostile0RecipientThreatDelta, 0.0f) &&
            Near(hostile1RecipientThreatDelta, 0.0f) &&
            Near(hostile2DecoyThreatDelta, 0.0f);
        noThreatLeak = Near(hostile2HealerThreatDelta, 0.0f);

        float const classThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        expectedPerReference = noFlatThreat && targetRefCount
            ? classThreatModifier * static_cast<float>(healGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                static_cast<float>(targetRefCount)
            : 0.0f;

        callbackParity =
            state.factoryCount == 1 &&
            state.initCount == 1 &&
            state.checkCount == 1 &&
            state.acceptedCheckCount == 1 &&
            state.rejectedCheckCount == 0 &&
            state.effectCount == 1 &&
            state.effectIndexZeroCount == 1 &&
            state.hitCount == 1;
        threatParity =
            noFlatThreat &&
            recipientThreatPreserved &&
            expectedPerReference > 0.0f &&
            Near(hostile0Delta, expectedPerReference) &&
            Near(hostile1Delta, expectedPerReference);

        f56iBehaviorPassed =
            targetReferenceSetExact &&
            decoyReferenceSetExact &&
            decoyUnhealed &&
            recipientThreatPreserved &&
            noThreatLeak &&
            threatParity &&
            callbackParity &&
            castResult == SPELL_CAST_OK &&
            healGain > 0;
        passed =
            castResult == SPELL_CAST_OK &&
            healGain > 0 &&
            callbackParity &&
            threatParity;

        // F56j repeats the real root ScriptEffect while the exact child
        // SpellScript vetoes 19993 in Core OnCheckCast. The parent can finish,
        // but the rejected child must create no healing or threat side effects.
        rejectedState.rejectCast = true;
        s_flashOfLightChildScriptState = &rejectedState;
        target->SetHealth(1);
        f56jTargetHealthBefore = target->GetHealth();
        f56jDecoyHealthBefore = decoyTarget->GetHealth();
        float const f56jHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56jHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56jDecoyHealerThreatBefore =
            hostile2->GetThreatManager().getThreat(caster);
        float const f56jRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56jRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);
        float const f56jDecoyRecipientThreatBefore =
            hostile2->GetThreatManager().getThreat(decoyTarget);

        f56jRootCastResult = caster->CastSpell(
            target, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);

        f56jTargetHealthAfter = target->GetHealth();
        f56jDecoyHealthAfter = decoyTarget->GetHealth();
        f56jHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56jHealerThreatBefore0;
        f56jHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56jHealerThreatBefore1;
        f56jDecoyHealerThreatDelta =
            hostile2->GetThreatManager().getThreat(caster) - f56jDecoyHealerThreatBefore;
        f56jRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(target) - f56jRecipientThreatBefore0;
        f56jRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(target) - f56jRecipientThreatBefore1;
        f56jDecoyRecipientThreatDelta =
            hostile2->GetThreatManager().getThreat(decoyTarget) -
            f56jDecoyRecipientThreatBefore;

        s_flashOfLightChildScriptState = &state;
        f56jNoEffects =
            f56jTargetHealthAfter == f56jTargetHealthBefore &&
            f56jDecoyHealthAfter == f56jDecoyHealthBefore &&
            Near(f56jHealerThreatDelta0, 0.0f) &&
            Near(f56jHealerThreatDelta1, 0.0f) &&
            Near(f56jDecoyHealerThreatDelta, 0.0f) &&
            Near(f56jRecipientThreatDelta0, 0.0f) &&
            Near(f56jRecipientThreatDelta1, 0.0f) &&
            Near(f56jDecoyRecipientThreatDelta, 0.0f);
        f56jPassed =
            f56jRootCastResult == SPELL_CAST_OK &&
            rejectedState.factoryCount == 1 &&
            rejectedState.initCount == 1 &&
            rejectedState.checkCount == 1 &&
            rejectedState.acceptedCheckCount == 0 &&
            rejectedState.rejectedCheckCount == 1 &&
            rejectedState.effectCount == 0 &&
            rejectedState.effectIndexZeroCount == 0 &&
            rejectedState.hitCount == 0 &&
            f56jNoEffects;

        // F56k reverses the recipient roles: the one-reference decoy is now
        // the real Flash of Light target, while the two-reference target must
        // remain completely untouched. This proves the split follows the
        // exact child recipient rather than a prior/cached reference set.
        s_flashOfLightChildScriptState = &decoyRecipientState;
        target->SetHealth(1);
        decoyTarget->SetHealth(1);
        f56kTargetHealthBefore = target->GetHealth();
        f56kDecoyHealthBefore = decoyTarget->GetHealth();
        float const f56kTargetHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56kTargetHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56kDecoyHealerThreatBefore =
            hostile2->GetThreatManager().getThreat(caster);
        float const f56kTargetRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56kTargetRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);
        float const f56kDecoyRecipientThreatBefore =
            hostile2->GetThreatManager().getThreat(decoyTarget);

        f56kRootCastResult = caster->CastSpell(
            decoyTarget, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        f56kTargetHealthAfter = target->GetHealth();
        f56kDecoyHealthAfter = decoyTarget->GetHealth();
        f56kHealGain = f56kDecoyHealthAfter > f56kDecoyHealthBefore
            ? f56kDecoyHealthAfter - f56kDecoyHealthBefore
            : 0;
        f56kTargetHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56kTargetHealerThreatBefore0;
        f56kTargetHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56kTargetHealerThreatBefore1;
        f56kDecoyHealerThreatDelta =
            hostile2->GetThreatManager().getThreat(caster) - f56kDecoyHealerThreatBefore;
        f56kTargetRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(target) - f56kTargetRecipientThreatBefore0;
        f56kTargetRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(target) - f56kTargetRecipientThreatBefore1;
        f56kDecoyRecipientThreatDelta =
            hostile2->GetThreatManager().getThreat(decoyTarget) - f56kDecoyRecipientThreatBefore;

        f56kExpectedPerReference =
            noFlatThreat && decoyRefCount
                ? classThreatModifier * static_cast<float>(f56kHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                    static_cast<float>(decoyRefCount)
                : 0.0f;
        f56kCallbackParity =
            decoyRecipientState.factoryCount == 1 &&
            decoyRecipientState.initCount == 1 &&
            decoyRecipientState.checkCount == 1 &&
            decoyRecipientState.acceptedCheckCount == 1 &&
            decoyRecipientState.rejectedCheckCount == 0 &&
            decoyRecipientState.effectCount == 1 &&
            decoyRecipientState.effectIndexZeroCount == 1 &&
            decoyRecipientState.hitCount == 1;
        f56kNoCrossRecipientThreat =
            f56kTargetHealthAfter == f56kTargetHealthBefore &&
            Near(f56kTargetHealerThreatDelta0, 0.0f) &&
            Near(f56kTargetHealerThreatDelta1, 0.0f) &&
            Near(f56kTargetRecipientThreatDelta0, 0.0f) &&
            Near(f56kTargetRecipientThreatDelta1, 0.0f) &&
            Near(f56kDecoyRecipientThreatDelta, 0.0f);
        f56kThreatParity =
            noFlatThreat &&
            decoyReferenceSetExact &&
            f56kExpectedPerReference > 0.0f &&
            Near(f56kDecoyHealerThreatDelta, f56kExpectedPerReference);
        f56kPassed =
            f56kRootCastResult == SPELL_CAST_OK &&
            f56kHealGain > 0 &&
            f56kCallbackParity &&
            f56kNoCrossRecipientThreat &&
            f56kThreatParity;

        // F56l accepts the real ScriptEffect child cast and reaches its exact
        // effect callback, but OnEffectExecute vetoes effect zero before Core
        // invokes SPELL_EFFECT_HEAL. The parent root cast still reports success;
        // neither recipient HP nor any healer/recipient threat entry may move.
        effectVetoState = FlashOfLightChildScriptState();
        effectVetoState.suppressEffect = true;
        s_flashOfLightChildScriptState = &effectVetoState;
        target->SetHealth(1);
        f56lTargetHealthBefore = target->GetHealth();
        f56lDecoyHealthBefore = decoyTarget->GetHealth();
        float const f56lHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56lHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56lDecoyHealerThreatBefore =
            hostile2->GetThreatManager().getThreat(caster);
        float const f56lRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56lRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);
        float const f56lDecoyRecipientThreatBefore =
            hostile2->GetThreatManager().getThreat(decoyTarget);

        f56lRootCastResult = caster->CastSpell(
            target, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);

        f56lTargetHealthAfter = target->GetHealth();
        f56lDecoyHealthAfter = decoyTarget->GetHealth();
        f56lHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56lHealerThreatBefore0;
        f56lHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56lHealerThreatBefore1;
        f56lDecoyHealerThreatDelta =
            hostile2->GetThreatManager().getThreat(caster) - f56lDecoyHealerThreatBefore;
        f56lRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(target) - f56lRecipientThreatBefore0;
        f56lRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(target) - f56lRecipientThreatBefore1;
        f56lDecoyRecipientThreatDelta =
            hostile2->GetThreatManager().getThreat(decoyTarget) -
            f56lDecoyRecipientThreatBefore;
        f56lTargetHealthUnchanged =
            f56lTargetHealthAfter == f56lTargetHealthBefore;
        f56lDecoyHealthUnchanged =
            f56lDecoyHealthAfter == f56lDecoyHealthBefore;
        f56lNoEffects =
            f56lTargetHealthUnchanged &&
            f56lDecoyHealthUnchanged &&
            Near(f56lHealerThreatDelta0, 0.0f) &&
            Near(f56lHealerThreatDelta1, 0.0f) &&
            Near(f56lDecoyHealerThreatDelta, 0.0f) &&
            Near(f56lRecipientThreatDelta0, 0.0f) &&
            Near(f56lRecipientThreatDelta1, 0.0f) &&
            Near(f56lDecoyRecipientThreatDelta, 0.0f);
        f56lPassed =
            f56lRootCastResult == SPELL_CAST_OK &&
            effectVetoState.factoryCount == 1 &&
            effectVetoState.initCount == 1 &&
            effectVetoState.checkCount == 1 &&
            effectVetoState.acceptedCheckCount == 1 &&
            effectVetoState.rejectedCheckCount == 0 &&
            effectVetoState.successfulStartCount == 1 &&
            effectVetoState.onCastCount == 1 &&
            effectVetoState.effectCount == 1 &&
            effectVetoState.effectIndexZeroCount == 1 &&
            effectVetoState.suppressedEffectCount == 1 &&
            // Core still delivers the hit callback after effect dispatch even
            // when OnEffectExecute suppressed the Heal effect itself.
            effectVetoState.hitCount == 1 &&
            effectVetoState.afterHitCount == 1 &&
            effectVetoState.successfulFinishCount == 1 &&
            f56lNoEffects;

        // F56m combines the inverse recipient/reference arrangement from F56k
        // with a real child OnCheckCast rejection. The one-reference decoy is
        // the intended ScriptEffect recipient; the two-reference target is a
        // separate control. Rejection must happen before Start or any effects.
        inverseRejectedState.rejectCast = true;
        s_flashOfLightChildScriptState = &inverseRejectedState;
        f56mTargetHealthBefore = target->GetHealth();
        f56mDecoyHealthBefore = decoyTarget->GetHealth();
        float const f56mHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56mHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56mDecoyHealerThreatBefore =
            hostile2->GetThreatManager().getThreat(caster);
        float const f56mRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56mRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);
        float const f56mDecoyRecipientThreatBefore =
            hostile2->GetThreatManager().getThreat(decoyTarget);

        f56mRootCastResult = caster->CastSpell(
            decoyTarget, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);

        f56mTargetHealthAfter = target->GetHealth();
        f56mDecoyHealthAfter = decoyTarget->GetHealth();
        f56mHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56mHealerThreatBefore0;
        f56mHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56mHealerThreatBefore1;
        f56mDecoyHealerThreatDelta =
            hostile2->GetThreatManager().getThreat(caster) - f56mDecoyHealerThreatBefore;
        f56mRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(target) - f56mRecipientThreatBefore0;
        f56mRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(target) - f56mRecipientThreatBefore1;
        f56mDecoyRecipientThreatDelta =
            hostile2->GetThreatManager().getThreat(decoyTarget) -
            f56mDecoyRecipientThreatBefore;
        f56mTargetHealthUnchanged =
            f56mTargetHealthAfter == f56mTargetHealthBefore;
        f56mDecoyHealthUnchanged =
            f56mDecoyHealthAfter == f56mDecoyHealthBefore;
        f56mNoEffects =
            f56mTargetHealthUnchanged &&
            f56mDecoyHealthUnchanged &&
            Near(f56mHealerThreatDelta0, 0.0f) &&
            Near(f56mHealerThreatDelta1, 0.0f) &&
            Near(f56mDecoyHealerThreatDelta, 0.0f) &&
            Near(f56mRecipientThreatDelta0, 0.0f) &&
            Near(f56mRecipientThreatDelta1, 0.0f) &&
            Near(f56mDecoyRecipientThreatDelta, 0.0f);
        f56mPassed =
            f56mRootCastResult == SPELL_CAST_OK &&
            inverseRejectedState.factoryCount == 1 &&
            inverseRejectedState.initCount == 1 &&
            inverseRejectedState.checkCount == 1 &&
            inverseRejectedState.acceptedCheckCount == 0 &&
            inverseRejectedState.rejectedCheckCount == 1 &&
            inverseRejectedState.successfulStartCount == 0 &&
            inverseRejectedState.onCastCount == 0 &&
            inverseRejectedState.effectCount == 0 &&
            inverseRejectedState.effectIndexZeroCount == 0 &&
            inverseRejectedState.suppressedEffectCount == 0 &&
            inverseRejectedState.hitCount == 0 &&
            inverseRejectedState.afterHitCount == 0 &&
            inverseRejectedState.successfulFinishCount == 0 &&
            f56mNoEffects;

        // F56n is the positive complement to F56l/m: a real Flash of Light
        // child Heal must complete the entire successful SpellScript callback
        // chain, including OnHit, OnAfterHit and OnSuccessfulFinish, for the
        // exact one-reference decoy recipient. Threat must remain on that
        // recipient's hostile reference and must not leak to either control.
        successfulCompletionState = FlashOfLightChildScriptState();
        s_flashOfLightChildScriptState = &successfulCompletionState;
        target->SetHealth(1);
        decoyTarget->SetHealth(1);
        f56nTargetHealthBefore = target->GetHealth();
        f56nDecoyHealthBefore = decoyTarget->GetHealth();

        float const f56nHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56nHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56nDecoyHealerThreatBefore =
            hostile2->GetThreatManager().getThreat(caster);
        float const f56nTargetRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56nTargetRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);
        float const f56nTargetRecipientThreatBefore2 =
            hostile2->GetThreatManager().getThreat(target);
        float const f56nDecoyRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(decoyTarget);
        float const f56nDecoyRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(decoyTarget);
        float const f56nDecoyRecipientThreatBefore2 =
            hostile2->GetThreatManager().getThreat(decoyTarget);

        f56nRootCastResult = caster->CastSpell(
            decoyTarget, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);

        f56nTargetHealthAfter = target->GetHealth();
        f56nDecoyHealthAfter = decoyTarget->GetHealth();
        f56nDecoyHealGain = f56nDecoyHealthAfter > f56nDecoyHealthBefore
            ? f56nDecoyHealthAfter - f56nDecoyHealthBefore
            : 0;
        f56nHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56nHealerThreatBefore0;
        f56nHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56nHealerThreatBefore1;
        f56nDecoyHealerThreatDelta =
            hostile2->GetThreatManager().getThreat(caster) - f56nDecoyHealerThreatBefore;
        f56nTargetRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(target) -
            f56nTargetRecipientThreatBefore0;
        f56nTargetRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(target) -
            f56nTargetRecipientThreatBefore1;
        f56nTargetRecipientThreatDelta2 =
            hostile2->GetThreatManager().getThreat(target) -
            f56nTargetRecipientThreatBefore2;
        f56nDecoyRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(decoyTarget) -
            f56nDecoyRecipientThreatBefore0;
        f56nDecoyRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(decoyTarget) -
            f56nDecoyRecipientThreatBefore1;
        f56nDecoyRecipientThreatDelta2 =
            hostile2->GetThreatManager().getThreat(decoyTarget) -
            f56nDecoyRecipientThreatBefore2;
        f56nTargetHealthUnchanged =
            f56nTargetHealthAfter == f56nTargetHealthBefore;
        f56nDecoyHealed = f56nDecoyHealGain > 0;
        f56nExpectedPerReference =
            noFlatThreat && decoyReferenceSetExact && decoyRefCount == 1
                ? classThreatModifier * static_cast<float>(f56nDecoyHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                    static_cast<float>(decoyRefCount)
                : 0.0f;
        f56nCallbackParity =
            successfulCompletionState.factoryCount == 1 &&
            successfulCompletionState.initCount == 1 &&
            successfulCompletionState.checkCount == 1 &&
            successfulCompletionState.acceptedCheckCount == 1 &&
            successfulCompletionState.rejectedCheckCount == 0 &&
            successfulCompletionState.successfulStartCount == 1 &&
            successfulCompletionState.onCastCount == 1 &&
            successfulCompletionState.effectCount == 1 &&
            successfulCompletionState.effectIndexZeroCount == 1 &&
            successfulCompletionState.suppressedEffectCount == 0 &&
            successfulCompletionState.hitCount == 1 &&
            successfulCompletionState.afterHitCount == 1 &&
            successfulCompletionState.successfulFinishCount == 1;
        f56nThreatParity =
            noFlatThreat && decoyReferenceSetExact &&
            f56nExpectedPerReference > 0.0f &&
            Near(f56nDecoyHealerThreatDelta, f56nExpectedPerReference) &&
            Near(f56nHealerThreatDelta0, 0.0f) &&
            Near(f56nHealerThreatDelta1, 0.0f);
        f56nNoCrossRecipientThreat =
            f56nTargetHealthUnchanged &&
            Near(f56nTargetRecipientThreatDelta0, 0.0f) &&
            Near(f56nTargetRecipientThreatDelta1, 0.0f) &&
            Near(f56nTargetRecipientThreatDelta2, 0.0f) &&
            Near(f56nDecoyRecipientThreatDelta0, 0.0f) &&
            Near(f56nDecoyRecipientThreatDelta1, 0.0f) &&
            Near(f56nDecoyRecipientThreatDelta2, 0.0f);
        f56nPassed =
            f56nRootCastResult == SPELL_CAST_OK &&
            f56nDecoyHealed &&
            f56nTargetHealthUnchanged &&
            f56nCallbackParity &&
            f56nThreatParity &&
            f56nNoCrossRecipientThreat;
        // F56p mutates the child recipient's live HostileRefManager only after
        // its real CheckCast has been accepted. A second hostile is attached from
        // OnSuccessfulStart; Core's subsequent Heal must use the new two-reference
        // set for heal-assist threat instead of the stale pre-check count of one.
        dynamicReferenceState = FlashOfLightChildScriptState();
        dynamicReferenceState.addHostileReferenceOnStart = hostile0;
        dynamicReferenceState.addReferenceRecipientOnStart = decoyTarget;
        s_flashOfLightChildScriptState = &dynamicReferenceState;
        target->SetHealth(1);
        decoyTarget->SetHealth(1);
        f56pTargetHealthBefore = target->GetHealth();
        f56pDecoyHealthBefore = decoyTarget->GetHealth();
        f56pInitialRecipientRefCount = decoyTarget->GetHostileRefManager().getSize();
        bool sawInitialHostile2 = false;
        uint32 initialObservedReferences = 0;
        for (auto* ref = decoyTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++initialObservedReferences;
            sawInitialHostile2 = sawInitialHostile2 || hostile == hostile2;
        }
        f56pInitialRecipientSetExact =
            initialObservedReferences == f56pInitialRecipientRefCount &&
            f56pInitialRecipientRefCount == 1 && sawInitialHostile2;

        float const f56pHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56pHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56pHealerThreatBefore2 =
            hostile2->GetThreatManager().getThreat(caster);
        float const f56pDecoyRecipientThreatBefore2 =
            hostile2->GetThreatManager().getThreat(decoyTarget);
        float const f56pControlRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56pControlRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);
        float const f56pHostile0DecoyThreatBefore =
            hostile0->GetThreatManager().getThreat(decoyTarget);

        f56pRootCastResult = caster->CastSpell(
            decoyTarget, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);

        f56pTargetHealthAfter = target->GetHealth();
        f56pDecoyHealthAfter = decoyTarget->GetHealth();
        f56pDecoyHealGain = f56pDecoyHealthAfter > f56pDecoyHealthBefore
            ? f56pDecoyHealthAfter - f56pDecoyHealthBefore
            : 0;
        f56pFinalRecipientRefCount = decoyTarget->GetHostileRefManager().getSize();
        bool sawFinalHostile0 = false;
        bool sawFinalHostile2 = false;
        for (auto* ref = decoyTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++f56pObservedRecipientRefCount;
            sawFinalHostile0 = sawFinalHostile0 || hostile == hostile0;
            sawFinalHostile2 = sawFinalHostile2 || hostile == hostile2;
        }
        f56pFinalRecipientSetExact =
            f56pObservedRecipientRefCount == f56pFinalRecipientRefCount &&
            f56pFinalRecipientRefCount == 2 && sawFinalHostile0 && sawFinalHostile2;

        f56pHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56pHealerThreatBefore0;
        f56pHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56pHealerThreatBefore1;
        f56pHealerThreatDelta2 =
            hostile2->GetThreatManager().getThreat(caster) - f56pHealerThreatBefore2;
        f56pDecoyRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(decoyTarget) -
            dynamicReferenceState.recipientThreatAfterReferenceAdd;
        f56pDecoyRecipientThreatDelta2 =
            hostile2->GetThreatManager().getThreat(decoyTarget) -
            f56pDecoyRecipientThreatBefore2;
        f56pControlRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(target) -
            f56pControlRecipientThreatBefore0;
        f56pControlRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(target) -
            f56pControlRecipientThreatBefore1;

        float const f56pClassThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        f56pExpectedPerReference =
            noFlatThreat && f56pFinalRecipientRefCount == 2
                ? f56pClassThreatModifier * static_cast<float>(f56pDecoyHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                    static_cast<float>(f56pFinalRecipientRefCount)
                : 0.0f;
        f56pCallbacksOrdered =
            dynamicReferenceState.factoryCount == 1 &&
            dynamicReferenceState.initCount == 1 &&
            dynamicReferenceState.checkCount == 1 &&
            dynamicReferenceState.acceptedCheckCount == 1 &&
            dynamicReferenceState.rejectedCheckCount == 0 &&
            dynamicReferenceState.successfulStartCount == 1 &&
            dynamicReferenceState.addedHostileReferenceCount == 1 &&
            dynamicReferenceState.onCastCount == 1 &&
            dynamicReferenceState.effectCount == 1 &&
            dynamicReferenceState.effectIndexZeroCount == 1 &&
            dynamicReferenceState.suppressedEffectCount == 0 &&
            dynamicReferenceState.hitCount == 1 &&
            dynamicReferenceState.afterHitCount == 1 &&
            dynamicReferenceState.successfulFinishCount == 1;
        f56pThreatParity =
            noFlatThreat && f56pInitialRecipientSetExact &&
            f56pFinalRecipientSetExact && f56pExpectedPerReference > 0.0f &&
            Near(f56pHealerThreatDelta0, f56pExpectedPerReference) &&
            Near(f56pHealerThreatDelta2, f56pExpectedPerReference) &&
            Near(f56pHealerThreatDelta1, 0.0f);
        f56pNoCrossRecipientThreat =
            f56pTargetHealthAfter == f56pTargetHealthBefore &&
            Near(f56pDecoyRecipientThreatDelta0, 0.0f) &&
            Near(f56pDecoyRecipientThreatDelta2, 0.0f) &&
            Near(f56pControlRecipientThreatDelta0, 0.0f) &&
            Near(f56pControlRecipientThreatDelta1, 0.0f);
        f56pPassed =
            f56pRootCastResult == SPELL_CAST_OK &&
            f56pDecoyHealGain > 0 &&
            f56pCallbacksOrdered &&
            f56pThreatParity &&
            f56pNoCrossRecipientThreat;

        // F56q is the inverse of F56p. The previous fixture leaves the decoy
        // with two live hostile references; remove hostile2 only after the real
        // child CheckCast is accepted. Core's following Heal must use the
        // contracted one-reference set, crediting the full assist threat only
        // to hostile0 and no longer touching hostile2.
        dynamicReferenceRemovalState = FlashOfLightChildScriptState();
        dynamicReferenceRemovalState.removeHostileReferenceOnStart = hostile2;
        dynamicReferenceRemovalState.removeReferenceRecipientOnStart = decoyTarget;
        s_flashOfLightChildScriptState = &dynamicReferenceRemovalState;
        target->SetHealth(1);
        decoyTarget->SetHealth(1);
        f56qTargetHealthBefore = target->GetHealth();
        f56qDecoyHealthBefore = decoyTarget->GetHealth();
        f56qInitialRecipientRefCount = decoyTarget->GetHostileRefManager().getSize();
        bool f56qSawInitialHostile0 = false;
        bool f56qSawInitialHostile2 = false;
        uint32 f56qInitialObservedReferences = 0;
        for (auto* ref = decoyTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++f56qInitialObservedReferences;
            f56qSawInitialHostile0 = f56qSawInitialHostile0 || hostile == hostile0;
            f56qSawInitialHostile2 = f56qSawInitialHostile2 || hostile == hostile2;
        }
        f56qInitialRecipientSetExact =
            f56qInitialObservedReferences == f56qInitialRecipientRefCount &&
            f56qInitialRecipientRefCount == 2 &&
            f56qSawInitialHostile0 && f56qSawInitialHostile2;

        float const f56qHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56qHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56qHealerThreatBefore2 =
            hostile2->GetThreatManager().getThreat(caster);
        f56qDecoyRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(decoyTarget);
        f56qDecoyRecipientThreatBefore2 =
            hostile2->GetThreatManager().getThreat(decoyTarget);
        float const f56qControlRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56qControlRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);

        f56qRootCastResult = caster->CastSpell(
            decoyTarget, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);

        f56qTargetHealthAfter = target->GetHealth();
        f56qDecoyHealthAfter = decoyTarget->GetHealth();
        f56qDecoyHealGain = f56qDecoyHealthAfter > f56qDecoyHealthBefore
            ? f56qDecoyHealthAfter - f56qDecoyHealthBefore
            : 0;
        f56qFinalRecipientRefCount = decoyTarget->GetHostileRefManager().getSize();
        bool f56qSawFinalHostile0 = false;
        bool f56qSawFinalHostile2 = false;
        for (auto* ref = decoyTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++f56qObservedRecipientRefCount;
            f56qSawFinalHostile0 = f56qSawFinalHostile0 || hostile == hostile0;
            f56qSawFinalHostile2 = f56qSawFinalHostile2 || hostile == hostile2;
        }
        f56qFinalRecipientSetExact =
            f56qObservedRecipientRefCount == f56qFinalRecipientRefCount &&
            f56qFinalRecipientRefCount == 1 &&
            f56qSawFinalHostile0 && !f56qSawFinalHostile2;

        f56qHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56qHealerThreatBefore0;
        f56qHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56qHealerThreatBefore1;
        f56qHealerThreatDelta2 =
            hostile2->GetThreatManager().getThreat(caster) - f56qHealerThreatBefore2;
        f56qDecoyRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(decoyTarget) -
            f56qDecoyRecipientThreatBefore0;
        f56qDecoyRecipientThreatDelta2 =
            hostile2->GetThreatManager().getThreat(decoyTarget) -
            f56qDecoyRecipientThreatBefore2;
        f56qRemovedRecipientThreatAfter =
            dynamicReferenceRemovalState.recipientThreatAfterReferenceRemove;
        f56qControlRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(target) -
            f56qControlRecipientThreatBefore0;
        f56qControlRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(target) -
            f56qControlRecipientThreatBefore1;

        float const f56qClassThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        f56qExpectedPerReference =
            noFlatThreat && f56qFinalRecipientRefCount == 1
                ? f56qClassThreatModifier * static_cast<float>(f56qDecoyHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(childSpellConst)
                : 0.0f;
        f56qCallbacksOrdered =
            dynamicReferenceRemovalState.factoryCount == 1 &&
            dynamicReferenceRemovalState.initCount == 1 &&
            dynamicReferenceRemovalState.checkCount == 1 &&
            dynamicReferenceRemovalState.acceptedCheckCount == 1 &&
            dynamicReferenceRemovalState.rejectedCheckCount == 0 &&
            dynamicReferenceRemovalState.successfulStartCount == 1 &&
            dynamicReferenceRemovalState.removedHostileReferenceCount == 1 &&
            dynamicReferenceRemovalState.onCastCount == 1 &&
            dynamicReferenceRemovalState.effectCount == 1 &&
            dynamicReferenceRemovalState.effectIndexZeroCount == 1 &&
            dynamicReferenceRemovalState.suppressedEffectCount == 0 &&
            dynamicReferenceRemovalState.hitCount == 1 &&
            dynamicReferenceRemovalState.afterHitCount == 1 &&
            dynamicReferenceRemovalState.successfulFinishCount == 1;
        f56qThreatParity =
            noFlatThreat && f56qInitialRecipientSetExact &&
            f56qFinalRecipientSetExact && f56qExpectedPerReference > 0.0f &&
            Near(f56qHealerThreatDelta0, f56qExpectedPerReference) &&
            Near(f56qHealerThreatDelta1, 0.0f) &&
            Near(f56qHealerThreatDelta2, 0.0f) &&
            Near(f56qRemovedRecipientThreatAfter, 0.0f);
        f56qNoCrossRecipientThreat =
            f56qTargetHealthAfter == f56qTargetHealthBefore &&
            Near(f56qDecoyRecipientThreatDelta0, 0.0f) &&
            Near(f56qControlRecipientThreatDelta0, 0.0f) &&
            Near(f56qControlRecipientThreatDelta1, 0.0f) &&
            f56qDecoyRecipientThreatBefore2 > 0.0f &&
            Near(f56qDecoyRecipientThreatDelta2, -f56qDecoyRecipientThreatBefore2);
        f56qPassed =
            f56qRootCastResult == SPELL_CAST_OK &&
            f56qDecoyHealGain > 0 &&
            f56qCallbacksOrdered &&
            f56qThreatParity &&
            f56qNoCrossRecipientThreat;

        // F56r moves the same live-reference contraction from OnSuccessfulStart
        // into the accepted child's OnEffectExecute callback. This is the last
        // SpellScript gate immediately before Core dispatches the Heal effect.
        // Rebuild the exact two-reference recipient topology left by F56p.
        hostile2->SetInCombatWith(decoyTarget);
        hostile2->AddThreat(decoyTarget, 100.0f);
        effectTimeReferenceRemovalState = FlashOfLightChildScriptState();
        effectTimeReferenceRemovalState.removeHostileReferenceOnEffect = hostile2;
        effectTimeReferenceRemovalState.removeReferenceRecipientOnEffect = decoyTarget;
        s_flashOfLightChildScriptState = &effectTimeReferenceRemovalState;
        target->SetHealth(1);
        decoyTarget->SetHealth(1);
        f56rTargetHealthBefore = target->GetHealth();
        f56rDecoyHealthBefore = decoyTarget->GetHealth();
        f56rInitialRecipientRefCount = decoyTarget->GetHostileRefManager().getSize();
        bool f56rSawInitialHostile0 = false;
        bool f56rSawInitialHostile2 = false;
        uint32 f56rInitialObservedReferences = 0;
        for (auto* ref = decoyTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++f56rInitialObservedReferences;
            f56rSawInitialHostile0 = f56rSawInitialHostile0 || hostile == hostile0;
            f56rSawInitialHostile2 = f56rSawInitialHostile2 || hostile == hostile2;
        }
        f56rInitialRecipientSetExact =
            f56rInitialObservedReferences == f56rInitialRecipientRefCount &&
            f56rInitialRecipientRefCount == 2 &&
            f56rSawInitialHostile0 && f56rSawInitialHostile2;

        float const f56rHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56rHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56rHealerThreatBefore2 =
            hostile2->GetThreatManager().getThreat(caster);
        f56rDecoyRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(decoyTarget);
        f56rDecoyRecipientThreatBefore2 =
            hostile2->GetThreatManager().getThreat(decoyTarget);
        float const f56rControlRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56rControlRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);

        f56rRootCastResult = caster->CastSpell(
            decoyTarget, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);

        f56rTargetHealthAfter = target->GetHealth();
        f56rDecoyHealthAfter = decoyTarget->GetHealth();
        f56rDecoyHealGain = f56rDecoyHealthAfter > f56rDecoyHealthBefore
            ? f56rDecoyHealthAfter - f56rDecoyHealthBefore
            : 0;
        f56rFinalRecipientRefCount = decoyTarget->GetHostileRefManager().getSize();
        bool f56rSawFinalHostile0 = false;
        bool f56rSawFinalHostile2 = false;
        for (auto* ref = decoyTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++f56rObservedRecipientRefCount;
            f56rSawFinalHostile0 = f56rSawFinalHostile0 || hostile == hostile0;
            f56rSawFinalHostile2 = f56rSawFinalHostile2 || hostile == hostile2;
        }
        f56rFinalRecipientSetExact =
            f56rObservedRecipientRefCount == f56rFinalRecipientRefCount &&
            f56rFinalRecipientRefCount == 1 &&
            f56rSawFinalHostile0 && !f56rSawFinalHostile2;

        f56rHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56rHealerThreatBefore0;
        f56rHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56rHealerThreatBefore1;
        f56rHealerThreatDelta2 =
            hostile2->GetThreatManager().getThreat(caster) - f56rHealerThreatBefore2;
        f56rDecoyRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(decoyTarget) -
            f56rDecoyRecipientThreatBefore0;
        f56rDecoyRecipientThreatDelta2 =
            hostile2->GetThreatManager().getThreat(decoyTarget) -
            f56rDecoyRecipientThreatBefore2;
        f56rRemovedRecipientThreatAfter =
            effectTimeReferenceRemovalState.recipientThreatAfterReferenceRemoveOnEffect;
        f56rControlRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(target) -
            f56rControlRecipientThreatBefore0;
        f56rControlRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(target) -
            f56rControlRecipientThreatBefore1;

        float const f56rClassThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        f56rExpectedPerReference =
            noFlatThreat && f56rFinalRecipientRefCount == 1
                ? f56rClassThreatModifier * static_cast<float>(f56rDecoyHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(childSpellConst)
                : 0.0f;
        f56rCallbacksOrdered =
            effectTimeReferenceRemovalState.factoryCount == 1 &&
            effectTimeReferenceRemovalState.initCount == 1 &&
            effectTimeReferenceRemovalState.checkCount == 1 &&
            effectTimeReferenceRemovalState.acceptedCheckCount == 1 &&
            effectTimeReferenceRemovalState.rejectedCheckCount == 0 &&
            effectTimeReferenceRemovalState.successfulStartCount == 1 &&
            effectTimeReferenceRemovalState.onCastCount == 1 &&
            effectTimeReferenceRemovalState.effectCount == 1 &&
            effectTimeReferenceRemovalState.effectIndexZeroCount == 1 &&
            effectTimeReferenceRemovalState.suppressedEffectCount == 0 &&
            effectTimeReferenceRemovalState.removedHostileReferenceOnEffectCount == 1 &&
            effectTimeReferenceRemovalState.hitCount == 1 &&
            effectTimeReferenceRemovalState.afterHitCount == 1 &&
            effectTimeReferenceRemovalState.successfulFinishCount == 1;
        f56rThreatParity =
            noFlatThreat && f56rInitialRecipientSetExact &&
            f56rFinalRecipientSetExact && f56rExpectedPerReference > 0.0f &&
            Near(f56rHealerThreatDelta0, f56rExpectedPerReference) &&
            Near(f56rHealerThreatDelta1, 0.0f) &&
            Near(f56rHealerThreatDelta2, 0.0f) &&
            Near(f56rRemovedRecipientThreatAfter, 0.0f);
        f56rNoCrossRecipientThreat =
            f56rTargetHealthAfter == f56rTargetHealthBefore &&
            Near(f56rDecoyRecipientThreatDelta0, 0.0f) &&
            Near(f56rControlRecipientThreatDelta0, 0.0f) &&
            Near(f56rControlRecipientThreatDelta1, 0.0f) &&
            f56rDecoyRecipientThreatBefore2 > 0.0f &&
            Near(f56rDecoyRecipientThreatDelta2, -f56rDecoyRecipientThreatBefore2);
        f56rPassed =
            f56rRootCastResult == SPELL_CAST_OK &&
            f56rDecoyHealGain > 0 &&
            f56rCallbacksOrdered &&
            f56rThreatParity &&
            f56rNoCrossRecipientThreat;

        // F56af is the effect-time inverse of F56r. Start with only hostile0
        // attached to the decoy recipient, then add hostile2 from the accepted
        // child's OnEffectExecute callback immediately before Core dispatches
        // Heal. Core must distribute the actual assist threat over {0, 2}.
        effectTimeReferenceExpansionState = FlashOfLightChildScriptState();
        effectTimeReferenceExpansionState.addHostileReferenceOnEffect = hostile2;
        effectTimeReferenceExpansionState.addReferenceRecipientOnEffect = decoyTarget;
        s_flashOfLightChildScriptState = &effectTimeReferenceExpansionState;
        target->SetHealth(1);
        decoyTarget->SetHealth(1);
        f56afTargetHealthBefore = target->GetHealth();
        f56afDecoyHealthBefore = decoyTarget->GetHealth();
        f56afInitialRecipientRefCount =
            decoyTarget->GetHostileRefManager().getSize();
        bool f56afSawInitialHostile0 = false;
        bool f56afSawInitialHostile2 = false;
        uint32 f56afInitialObservedReferences = 0;
        for (auto* ref = decoyTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++f56afInitialObservedReferences;
            f56afSawInitialHostile0 = f56afSawInitialHostile0 || hostile == hostile0;
            f56afSawInitialHostile2 = f56afSawInitialHostile2 || hostile == hostile2;
        }
        f56afInitialRecipientSetExact =
            f56afInitialObservedReferences == f56afInitialRecipientRefCount &&
            f56afInitialRecipientRefCount == 1 &&
            f56afSawInitialHostile0 && !f56afSawInitialHostile2;

        float const f56afHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56afHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56afHealerThreatBefore2 =
            hostile2->GetThreatManager().getThreat(caster);
        f56afRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(decoyTarget);
        f56afRecipientThreatBefore2 =
            hostile2->GetThreatManager().getThreat(decoyTarget);
        float const f56afControlRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56afControlRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);

        f56afRootCastResult = caster->CastSpell(
            decoyTarget, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);

        f56afTargetHealthAfter = target->GetHealth();
        f56afDecoyHealthAfter = decoyTarget->GetHealth();
        f56afDecoyHealGain =
            f56afDecoyHealthAfter > f56afDecoyHealthBefore
                ? f56afDecoyHealthAfter - f56afDecoyHealthBefore : 0;
        f56afFinalRecipientRefCount =
            decoyTarget->GetHostileRefManager().getSize();
        bool f56afSawFinalHostile0 = false;
        bool f56afSawFinalHostile1 = false;
        bool f56afSawFinalHostile2 = false;
        for (auto* ref = decoyTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++f56afObservedRecipientRefCount;
            f56afSawFinalHostile0 = f56afSawFinalHostile0 || hostile == hostile0;
            f56afSawFinalHostile1 = f56afSawFinalHostile1 || hostile == hostile1;
            f56afSawFinalHostile2 = f56afSawFinalHostile2 || hostile == hostile2;
        }
        f56afFinalRecipientSetExact =
            f56afObservedRecipientRefCount == f56afFinalRecipientRefCount &&
            f56afFinalRecipientRefCount == 2 &&
            f56afSawFinalHostile0 && !f56afSawFinalHostile1 && f56afSawFinalHostile2;

        f56afHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56afHealerThreatBefore0;
        f56afHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56afHealerThreatBefore1;
        f56afHealerThreatDelta2 =
            hostile2->GetThreatManager().getThreat(caster) - f56afHealerThreatBefore2;
        f56afRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(decoyTarget) -
            f56afRecipientThreatBefore0;
        f56afRecipientThreatDelta2 =
            hostile2->GetThreatManager().getThreat(decoyTarget) -
            f56afRecipientThreatBefore2;
        f56afAddedRecipientThreat =
            effectTimeReferenceExpansionState.recipientThreatAfterReferenceAddOnEffect;
        f56afControlRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(target) -
            f56afControlRecipientThreatBefore0;
        f56afControlRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(target) -
            f56afControlRecipientThreatBefore1;

        float const f56afClassThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        f56afExpectedPerReference =
            noFlatThreat && f56afFinalRecipientRefCount == 2
                ? f56afClassThreatModifier * static_cast<float>(f56afDecoyHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(childSpellConst) / 2.0f
                : 0.0f;
        f56afCallbacksOrdered =
            effectTimeReferenceExpansionState.factoryCount == 1 &&
            effectTimeReferenceExpansionState.initCount == 1 &&
            effectTimeReferenceExpansionState.checkCount == 1 &&
            effectTimeReferenceExpansionState.acceptedCheckCount == 1 &&
            effectTimeReferenceExpansionState.rejectedCheckCount == 0 &&
            effectTimeReferenceExpansionState.successfulStartCount == 1 &&
            effectTimeReferenceExpansionState.onCastCount == 1 &&
            effectTimeReferenceExpansionState.effectCount == 1 &&
            effectTimeReferenceExpansionState.effectIndexZeroCount == 1 &&
            effectTimeReferenceExpansionState.suppressedEffectCount == 0 &&
            effectTimeReferenceExpansionState.addedHostileReferenceOnEffectCount == 1 &&
            effectTimeReferenceExpansionState.hitCount == 1 &&
            effectTimeReferenceExpansionState.afterHitCount == 1 &&
            effectTimeReferenceExpansionState.successfulFinishCount == 1;
        f56afThreatParity =
            noFlatThreat && f56afInitialRecipientSetExact &&
            f56afFinalRecipientSetExact && f56afExpectedPerReference > 0.0f &&
            Near(f56afHealerThreatDelta0, f56afExpectedPerReference) &&
            Near(f56afHealerThreatDelta1, 0.0f) &&
            Near(f56afHealerThreatDelta2, f56afExpectedPerReference) &&
            Near(f56afAddedRecipientThreat, 100.0f) &&
            Near(f56afRecipientThreatDelta0, 0.0f) &&
            Near(f56afRecipientThreatDelta2, f56afAddedRecipientThreat);
        f56afNoCrossRecipientThreat =
            f56afTargetHealthAfter == f56afTargetHealthBefore &&
            Near(f56afControlRecipientThreatDelta0, 0.0f) &&
            Near(f56afControlRecipientThreatDelta1, 0.0f);
        f56afNoPendingRootCast = !caster->IsNonMeleeSpellCasted(false);
        f56afPassed =
            f56afRootCastResult == SPELL_CAST_OK &&
            f56afDecoyHealGain > 0 &&
            f56afCallbacksOrdered &&
            f56afThreatParity &&
            f56afNoCrossRecipientThreat &&
            f56afNoPendingRootCast;

        // F56ag proves that one real child OnEffectExecute callback can add two
        // distinct live hostile references before Core dispatches the Heal. The
        // single pre-existing reference plus both additions must all receive the
        // dynamically divided assist threat. Retire the new rows before F56s so
        // this fixture cannot leak topology into the following exact-set test.
        decoyTarget->GetHostileRefManager().deleteReference(hostile2);
        f56agPriorExpansionRetired =
            decoyTarget->GetHostileRefManager().getSize() == 1 &&
            Near(hostile2->GetThreatManager().getThreat(decoyTarget), 0.0f);
        effectTimeMultiReferenceExpansionState =
            FlashOfLightChildScriptState();
        effectTimeMultiReferenceExpansionState.addHostileReferenceOnEffect = hostile1;
        effectTimeMultiReferenceExpansionState.addReferenceRecipientOnEffect = decoyTarget;
        effectTimeMultiReferenceExpansionState.addSecondHostileReferenceOnEffect = hostile2;
        effectTimeMultiReferenceExpansionState.addSecondReferenceRecipientOnEffect = decoyTarget;
        s_flashOfLightChildScriptState = &effectTimeMultiReferenceExpansionState;
        target->SetHealth(1);
        decoyTarget->SetHealth(1);
        f56agTargetHealthBefore = target->GetHealth();
        f56agDecoyHealthBefore = decoyTarget->GetHealth();
        f56agInitialRecipientRefCount = decoyTarget->GetHostileRefManager().getSize();
        bool f56agSawInitialHostile0 = false;
        bool f56agSawInitialHostile1 = false;
        bool f56agSawInitialHostile2 = false;
        for (auto* ref = decoyTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++f56agInitialObservedReferenceCount;
            f56agSawInitialHostile0 = f56agSawInitialHostile0 || hostile == hostile0;
            f56agSawInitialHostile1 = f56agSawInitialHostile1 || hostile == hostile1;
            f56agSawInitialHostile2 = f56agSawInitialHostile2 || hostile == hostile2;
        }
        f56agRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(decoyTarget);
        f56agRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(decoyTarget);
        f56agRecipientThreatBefore2 =
            hostile2->GetThreatManager().getThreat(decoyTarget);
        f56agInitialRecipientSetExact =
            f56agPriorExpansionRetired &&
            f56agInitialObservedReferenceCount == f56agInitialRecipientRefCount &&
            f56agInitialRecipientRefCount == 1 &&
            f56agSawInitialHostile0 && !f56agSawInitialHostile1 &&
            !f56agSawInitialHostile2 &&
            f56agRecipientThreatBefore0 > 0.0f &&
            Near(f56agRecipientThreatBefore1, 0.0f) &&
            Near(f56agRecipientThreatBefore2, 0.0f);

        float const f56agHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56agHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56agHealerThreatBefore2 =
            hostile2->GetThreatManager().getThreat(caster);
        float const f56agControlRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56agControlRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);
        float const f56agControlRecipientThreatBefore2 =
            hostile2->GetThreatManager().getThreat(target);

        f56agRootCastResult = caster->CastSpell(
            decoyTarget, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);

        f56agTargetHealthAfter = target->GetHealth();
        f56agDecoyHealthAfter = decoyTarget->GetHealth();
        f56agDecoyHealGain =
            f56agDecoyHealthAfter > f56agDecoyHealthBefore
                ? f56agDecoyHealthAfter - f56agDecoyHealthBefore : 0;
        f56agFinalRecipientRefCount = decoyTarget->GetHostileRefManager().getSize();
        bool f56agSawFinalHostile0 = false;
        bool f56agSawFinalHostile1 = false;
        bool f56agSawFinalHostile2 = false;
        for (auto* ref = decoyTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++f56agFinalObservedReferenceCount;
            f56agSawFinalHostile0 = f56agSawFinalHostile0 || hostile == hostile0;
            f56agSawFinalHostile1 = f56agSawFinalHostile1 || hostile == hostile1;
            f56agSawFinalHostile2 = f56agSawFinalHostile2 || hostile == hostile2;
        }
        f56agFinalRecipientSetExact =
            f56agFinalObservedReferenceCount == f56agFinalRecipientRefCount &&
            f56agFinalRecipientRefCount == 3 &&
            f56agSawFinalHostile0 && f56agSawFinalHostile1 && f56agSawFinalHostile2;

        f56agHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56agHealerThreatBefore0;
        f56agHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56agHealerThreatBefore1;
        f56agHealerThreatDelta2 =
            hostile2->GetThreatManager().getThreat(caster) - f56agHealerThreatBefore2;
        f56agRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(decoyTarget) -
            f56agRecipientThreatBefore0;
        f56agRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(decoyTarget) -
            f56agRecipientThreatBefore1;
        f56agRecipientThreatDelta2 =
            hostile2->GetThreatManager().getThreat(decoyTarget) -
            f56agRecipientThreatBefore2;
        f56agAddedRecipientThreat1 =
            effectTimeMultiReferenceExpansionState.recipientThreatAfterReferenceAddOnEffect;
        f56agAddedRecipientThreat2 =
            effectTimeMultiReferenceExpansionState.recipientThreatAfterSecondReferenceAddOnEffect;
        f56agControlRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(target) -
            f56agControlRecipientThreatBefore0;
        f56agControlRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(target) -
            f56agControlRecipientThreatBefore1;
        f56agControlRecipientThreatDelta2 =
            hostile2->GetThreatManager().getThreat(target) -
            f56agControlRecipientThreatBefore2;

        float const f56agClassThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        f56agExpectedPerReference =
            noFlatThreat && f56agFinalRecipientRefCount == 3
                ? f56agClassThreatModifier * static_cast<float>(f56agDecoyHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(childSpellConst) / 3.0f
                : 0.0f;
        f56agCallbacksOrdered =
            effectTimeMultiReferenceExpansionState.factoryCount == 1 &&
            effectTimeMultiReferenceExpansionState.initCount == 1 &&
            effectTimeMultiReferenceExpansionState.checkCount == 1 &&
            effectTimeMultiReferenceExpansionState.acceptedCheckCount == 1 &&
            effectTimeMultiReferenceExpansionState.rejectedCheckCount == 0 &&
            effectTimeMultiReferenceExpansionState.successfulStartCount == 1 &&
            effectTimeMultiReferenceExpansionState.onCastCount == 1 &&
            effectTimeMultiReferenceExpansionState.effectCount == 1 &&
            effectTimeMultiReferenceExpansionState.effectIndexZeroCount == 1 &&
            effectTimeMultiReferenceExpansionState.suppressedEffectCount == 0 &&
            effectTimeMultiReferenceExpansionState.addedHostileReferenceOnEffectCount == 1 &&
            effectTimeMultiReferenceExpansionState.addedSecondHostileReferenceOnEffectCount == 1 &&
            effectTimeMultiReferenceExpansionState.hitCount == 1 &&
            effectTimeMultiReferenceExpansionState.afterHitCount == 1 &&
            effectTimeMultiReferenceExpansionState.successfulFinishCount == 1;
        f56agThreatParity =
            noFlatThreat && f56agInitialRecipientSetExact &&
            f56agFinalRecipientSetExact && f56agExpectedPerReference > 0.0f &&
            Near(f56agHealerThreatDelta0, f56agExpectedPerReference) &&
            Near(f56agHealerThreatDelta1, f56agExpectedPerReference) &&
            Near(f56agHealerThreatDelta2, f56agExpectedPerReference) &&
            Near(f56agRecipientThreatDelta0, 0.0f) &&
            Near(f56agRecipientThreatDelta1, 100.0f) &&
            Near(f56agRecipientThreatDelta2, 100.0f) &&
            Near(f56agAddedRecipientThreat1, 100.0f) &&
            Near(f56agAddedRecipientThreat2, 100.0f);
        f56agNoCrossRecipientThreat =
            f56agTargetHealthAfter == f56agTargetHealthBefore &&
            Near(f56agControlRecipientThreatDelta0, 0.0f) &&
            Near(f56agControlRecipientThreatDelta1, 0.0f) &&
            Near(f56agControlRecipientThreatDelta2, 0.0f);
        f56agNoPendingRootCast = !caster->IsNonMeleeSpellCasted(false);

        // Remove only the two references introduced by this fixture. F56s below
        // expects the decoy recipient to retain hostile0 and gain hostile2 itself.
        decoyTarget->GetHostileRefManager().deleteReference(hostile1);
        decoyTarget->GetHostileRefManager().deleteReference(hostile2);
        f56agRemovedRecipientThreatAfter1 =
            hostile1->GetThreatManager().getThreat(decoyTarget);
        f56agRemovedRecipientThreatAfter2 =
            hostile2->GetThreatManager().getThreat(decoyTarget);
        bool f56agSawCleanupHostile0 = false;
        bool f56agSawCleanupHostile1 = false;
        bool f56agSawCleanupHostile2 = false;
        uint32 f56agCleanupObservedReferences = 0;
        for (auto* ref = decoyTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++f56agCleanupObservedReferences;
            f56agSawCleanupHostile0 = f56agSawCleanupHostile0 || hostile == hostile0;
            f56agSawCleanupHostile1 = f56agSawCleanupHostile1 || hostile == hostile1;
            f56agSawCleanupHostile2 = f56agSawCleanupHostile2 || hostile == hostile2;
        }
        f56agReferencesCleaned =
            f56agCleanupObservedReferences == 1 &&
            decoyTarget->GetHostileRefManager().getSize() == 1 &&
            f56agSawCleanupHostile0 && !f56agSawCleanupHostile1 &&
            !f56agSawCleanupHostile2 &&
            Near(f56agRemovedRecipientThreatAfter1, 0.0f) &&
            Near(f56agRemovedRecipientThreatAfter2, 0.0f) &&
            Near(hostile0->GetThreatManager().getThreat(decoyTarget),
                f56agRecipientThreatBefore0);
        f56agPassed =
            f56agRootCastResult == SPELL_CAST_OK &&
            f56agDecoyHealGain > 0 &&
            f56agCallbacksOrdered &&
            f56agThreatParity &&
            f56agNoCrossRecipientThreat &&
            f56agNoPendingRootCast &&
            f56agReferencesCleaned;



        // F56s executes two independent ScriptEffect roots against two
        // exact recipients whose hostile-reference sets overlap at hostile0:
        // target={hostile0,hostile1}, decoy={hostile0,hostile2}. The shared
        // hostile must accumulate both root-local shares, while each unique
        // hostile receives only the share attributable to its own recipient.
        hostile0->SetInCombatWith(target);
        hostile1->SetInCombatWith(target);
        hostile0->SetInCombatWith(decoyTarget);
        hostile2->SetInCombatWith(decoyTarget);
        hostile0->AddThreat(target, 100.0f);
        hostile1->AddThreat(target, 100.0f);
        hostile0->AddThreat(decoyTarget, 100.0f);
        hostile2->AddThreat(decoyTarget, 100.0f);
        target->SetHealth(1);
        decoyTarget->SetHealth(1);

        f56sTargetInitialRefs = target->GetHostileRefManager().getSize();
        f56sDecoyInitialRefs = decoyTarget->GetHostileRefManager().getSize();
        bool f56sTargetSawHostile0 = false;
        bool f56sTargetSawHostile1 = false;
        bool f56sDecoySawHostile0 = false;
        bool f56sDecoySawHostile2 = false;
        for (auto* ref = target->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++f56sTargetObservedRefs;
            f56sTargetSawHostile0 = f56sTargetSawHostile0 || hostile == hostile0;
            f56sTargetSawHostile1 = f56sTargetSawHostile1 || hostile == hostile1;
        }
        for (auto* ref = decoyTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++f56sDecoyObservedRefs;
            f56sDecoySawHostile0 = f56sDecoySawHostile0 || hostile == hostile0;
            f56sDecoySawHostile2 = f56sDecoySawHostile2 || hostile == hostile2;
        }
        bool const f56sInitialSetsExact =
            f56sTargetObservedRefs == f56sTargetInitialRefs &&
            f56sTargetInitialRefs == 2 &&
            f56sTargetSawHostile0 && f56sTargetSawHostile1 &&
            f56sDecoyObservedRefs == f56sDecoyInitialRefs &&
            f56sDecoyInitialRefs == 2 &&
            f56sDecoySawHostile0 && f56sDecoySawHostile2;

        float const f56sHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56sHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56sHealerThreatBefore2 =
            hostile2->GetThreatManager().getThreat(caster);
        float const f56sH0TargetRecipientBefore =
            hostile0->GetThreatManager().getThreat(target);
        float const f56sH1TargetRecipientBefore =
            hostile1->GetThreatManager().getThreat(target);
        float const f56sH0DecoyRecipientBefore =
            hostile0->GetThreatManager().getThreat(decoyTarget);
        float const f56sH2DecoyRecipientBefore =
            hostile2->GetThreatManager().getThreat(decoyTarget);
        f56sTargetHealthBefore = target->GetHealth();
        f56sDecoyHealthBefore = decoyTarget->GetHealth();

        // Root A heals the two-reference target while root B is still absent.
        f56sTargetRootState = FlashOfLightChildScriptState();
        s_flashOfLightChildScriptState = &f56sTargetRootState;
        f56sTargetRootCastResult = caster->CastSpell(
            target, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);
        f56sTargetHealthAfterTargetRoot = target->GetHealth();
        f56sDecoyHealthAfterTargetRoot = decoyTarget->GetHealth();
        float const f56sH0AfterTargetRoot =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56sH1AfterTargetRoot =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56sH2AfterTargetRoot =
            hostile2->GetThreatManager().getThreat(caster);
        f56sTargetHealGain =
            f56sTargetHealthAfterTargetRoot > f56sTargetHealthBefore
                ? f56sTargetHealthAfterTargetRoot - f56sTargetHealthBefore : 0;

        // Root B heals the overlapping-reference decoy independently.
        f56sDecoyRootState = FlashOfLightChildScriptState();
        s_flashOfLightChildScriptState = &f56sDecoyRootState;
        f56sDecoyRootCastResult = caster->CastSpell(
            decoyTarget, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);
        f56sTargetHealthAfterBothRoots = target->GetHealth();
        f56sDecoyHealthAfterDecoyRoot = decoyTarget->GetHealth();
        f56sDecoyHealGain =
            f56sDecoyHealthAfterDecoyRoot > f56sDecoyHealthAfterTargetRoot
                ? f56sDecoyHealthAfterDecoyRoot - f56sDecoyHealthAfterTargetRoot : 0;

        f56sTargetRootHealerThreatDelta0 =
            f56sH0AfterTargetRoot - f56sHealerThreatBefore0;
        f56sTargetRootHealerThreatDelta1 =
            f56sH1AfterTargetRoot - f56sHealerThreatBefore1;
        f56sTargetRootHealerThreatDelta2 =
            f56sH2AfterTargetRoot - f56sHealerThreatBefore2;
        f56sDecoyRootHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56sH0AfterTargetRoot;
        f56sDecoyRootHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56sH1AfterTargetRoot;
        f56sDecoyRootHealerThreatDelta2 =
            hostile2->GetThreatManager().getThreat(caster) - f56sH2AfterTargetRoot;
        f56sSharedHostileTotalThreatDelta =
            hostile0->GetThreatManager().getThreat(caster) - f56sHealerThreatBefore0;
        f56sExpectedTargetPerReference =
            noFlatThreat && f56sTargetInitialRefs == 2
                ? (caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f) *
                    static_cast<float>(f56sTargetHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(childSpellConst) / 2.0f
                : 0.0f;
        f56sExpectedDecoyPerReference =
            noFlatThreat && f56sDecoyInitialRefs == 2
                ? (caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f) *
                    static_cast<float>(f56sDecoyHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(childSpellConst) / 2.0f
                : 0.0f;
        f56sExpectedSharedTotal =
            f56sExpectedTargetPerReference + f56sExpectedDecoyPerReference;

        f56sTargetFinalRefs = target->GetHostileRefManager().getSize();
        f56sDecoyFinalRefs = decoyTarget->GetHostileRefManager().getSize();
        bool f56sTargetFinalSawHostile0 = false;
        bool f56sTargetFinalSawHostile1 = false;
        bool f56sDecoyFinalSawHostile0 = false;
        bool f56sDecoyFinalSawHostile2 = false;
        uint32 f56sTargetFinalObservedRefs = 0;
        uint32 f56sDecoyFinalObservedRefs = 0;
        for (auto* ref = target->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++f56sTargetFinalObservedRefs;
            f56sTargetFinalSawHostile0 = f56sTargetFinalSawHostile0 || hostile == hostile0;
            f56sTargetFinalSawHostile1 = f56sTargetFinalSawHostile1 || hostile == hostile1;
        }
        for (auto* ref = decoyTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            ++f56sDecoyFinalObservedRefs;
            f56sDecoyFinalSawHostile0 = f56sDecoyFinalSawHostile0 || hostile == hostile0;
            f56sDecoyFinalSawHostile2 = f56sDecoyFinalSawHostile2 || hostile == hostile2;
        }
        f56sReferenceSetsExact =
            f56sInitialSetsExact &&
            f56sTargetFinalObservedRefs == f56sTargetFinalRefs &&
            f56sTargetFinalRefs == 2 &&
            f56sTargetFinalSawHostile0 && f56sTargetFinalSawHostile1 &&
            f56sDecoyFinalObservedRefs == f56sDecoyFinalRefs &&
            f56sDecoyFinalRefs == 2 &&
            f56sDecoyFinalSawHostile0 && f56sDecoyFinalSawHostile2;

        f56sRecipientThreatDeltaH0Target =
            hostile0->GetThreatManager().getThreat(target) - f56sH0TargetRecipientBefore;
        f56sRecipientThreatDeltaH1Target =
            hostile1->GetThreatManager().getThreat(target) - f56sH1TargetRecipientBefore;
        f56sRecipientThreatDeltaH0Decoy =
            hostile0->GetThreatManager().getThreat(decoyTarget) - f56sH0DecoyRecipientBefore;
        f56sRecipientThreatDeltaH2Decoy =
            hostile2->GetThreatManager().getThreat(decoyTarget) - f56sH2DecoyRecipientBefore;
        f56sTargetRootCallbacks =
            f56sTargetRootState.factoryCount == 1 &&
            f56sTargetRootState.initCount == 1 &&
            f56sTargetRootState.checkCount == 1 &&
            f56sTargetRootState.acceptedCheckCount == 1 &&
            f56sTargetRootState.rejectedCheckCount == 0 &&
            f56sTargetRootState.successfulStartCount == 1 &&
            f56sTargetRootState.onCastCount == 1 &&
            f56sTargetRootState.effectCount == 1 &&
            f56sTargetRootState.effectIndexZeroCount == 1 &&
            f56sTargetRootState.suppressedEffectCount == 0 &&
            f56sTargetRootState.hitCount == 1 &&
            f56sTargetRootState.afterHitCount == 1 &&
            f56sTargetRootState.successfulFinishCount == 1;
        f56sDecoyRootCallbacks =
            f56sDecoyRootState.factoryCount == 1 &&
            f56sDecoyRootState.initCount == 1 &&
            f56sDecoyRootState.checkCount == 1 &&
            f56sDecoyRootState.acceptedCheckCount == 1 &&
            f56sDecoyRootState.rejectedCheckCount == 0 &&
            f56sDecoyRootState.successfulStartCount == 1 &&
            f56sDecoyRootState.onCastCount == 1 &&
            f56sDecoyRootState.effectCount == 1 &&
            f56sDecoyRootState.effectIndexZeroCount == 1 &&
            f56sDecoyRootState.suppressedEffectCount == 0 &&
            f56sDecoyRootState.hitCount == 1 &&
            f56sDecoyRootState.afterHitCount == 1 &&
            f56sDecoyRootState.successfulFinishCount == 1;
        f56sTargetRootIsolated =
            f56sTargetHealGain > 0 &&
            f56sDecoyHealthAfterTargetRoot == f56sDecoyHealthBefore &&
            Near(f56sTargetRootHealerThreatDelta2, 0.0f);
        f56sDecoyRootIsolated =
            f56sDecoyHealGain > 0 &&
            f56sTargetHealthAfterBothRoots == f56sTargetHealthAfterTargetRoot &&
            Near(f56sDecoyRootHealerThreatDelta1, 0.0f);
        f56sRecipientRowsUnchanged =
            Near(f56sRecipientThreatDeltaH0Target, 0.0f) &&
            Near(f56sRecipientThreatDeltaH1Target, 0.0f) &&
            Near(f56sRecipientThreatDeltaH0Decoy, 0.0f) &&
            Near(f56sRecipientThreatDeltaH2Decoy, 0.0f);
        f56sThreatParity =
            noFlatThreat &&
            f56sExpectedTargetPerReference > 0.0f &&
            f56sExpectedDecoyPerReference > 0.0f &&
            Near(f56sTargetRootHealerThreatDelta0, f56sExpectedTargetPerReference) &&
            Near(f56sTargetRootHealerThreatDelta1, f56sExpectedTargetPerReference) &&
            Near(f56sTargetRootHealerThreatDelta2, 0.0f) &&
            Near(f56sDecoyRootHealerThreatDelta0, f56sExpectedDecoyPerReference) &&
            Near(f56sDecoyRootHealerThreatDelta1, 0.0f) &&
            Near(f56sDecoyRootHealerThreatDelta2, f56sExpectedDecoyPerReference) &&
            Near(f56sSharedHostileTotalThreatDelta, f56sExpectedSharedTotal) &&
            f56sRecipientRowsUnchanged;
        f56sPassed =
            f56sTargetRootCastResult == SPELL_CAST_OK &&
            f56sDecoyRootCastResult == SPELL_CAST_OK &&
            f56sTargetHealGain > 0 &&
            f56sDecoyHealGain > 0 &&
            f56sTargetRootCallbacks &&
            f56sDecoyRootCallbacks &&
            f56sReferenceSetsExact &&
            f56sTargetRootIsolated &&
            f56sDecoyRootIsolated &&
            f56sThreatParity;

        // F56o closes the live-recipient race after the child has already
        // passed Core OnCheckCast. OnSuccessfulStart runs next in Spell::prepare;
        // invalidate the exact child recipient there, before Core builds/applies
        // the child hit. The ScriptEffect root must not turn that into a heal.
        targetInvalidatedState = FlashOfLightChildScriptState();
        targetInvalidatedState.invalidateTargetOnStart = decoyTarget;
        s_flashOfLightChildScriptState = &targetInvalidatedState;
        target->SetHealth(1);
        decoyTarget->SetHealth(1);
        f56oTargetHealthBefore = target->GetHealth();
        f56oDecoyHealthBefore = decoyTarget->GetHealth();

        float const f56oHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56oHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56oDecoyHealerThreatBefore =
            hostile2->GetThreatManager().getThreat(caster);
        float const f56oTargetRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56oTargetRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);

        f56oRootCastResult = caster->CastSpell(
            decoyTarget, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);

        f56oTargetHealthAfter = target->GetHealth();
        f56oDecoyHealthAfter = decoyTarget->GetHealth();
        f56oDecoyHealGain = f56oDecoyHealthAfter > f56oDecoyHealthBefore
            ? f56oDecoyHealthAfter - f56oDecoyHealthBefore
            : 0;
        f56oHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56oHealerThreatBefore0;
        f56oHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56oHealerThreatBefore1;
        f56oDecoyHealerThreatDelta =
            hostile2->GetThreatManager().getThreat(caster) - f56oDecoyHealerThreatBefore;
        f56oTargetRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(target) -
            f56oTargetRecipientThreatBefore0;
        f56oTargetRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(target) -
            f56oTargetRecipientThreatBefore1;

        f56oCallbacksOrdered =
            targetInvalidatedState.factoryCount == 1 &&
            targetInvalidatedState.initCount == 1 &&
            targetInvalidatedState.checkCount == 1 &&
            targetInvalidatedState.acceptedCheckCount == 1 &&
            targetInvalidatedState.rejectedCheckCount == 0 &&
            targetInvalidatedState.successfulStartCount == 1 &&
            targetInvalidatedState.invalidatedTargetCount == 1 &&
            targetInvalidatedState.onCastCount == 1 &&
            targetInvalidatedState.successfulFinishCount == 1;
        f56oTargetInvalidated =
            !decoyTarget->IsAlive() &&
            f56oDecoyHealthAfter == 0 &&
            target->IsAlive() &&
            f56oTargetHealthAfter == f56oTargetHealthBefore;
        f56oNoHeal =
            f56oTargetInvalidated &&
            f56oDecoyHealGain == 0;
        f56oNoThreat =
            Near(f56oHealerThreatDelta0, 0.0f) &&
            Near(f56oHealerThreatDelta1, 0.0f) &&
            Near(f56oDecoyHealerThreatDelta, 0.0f) &&
            Near(f56oTargetRecipientThreatDelta0, 0.0f) &&
            Near(f56oTargetRecipientThreatDelta1, 0.0f);
        f56oPassed =
            f56oRootCastResult == SPELL_CAST_OK &&
            f56oCallbacksOrdered &&
            f56oTargetInvalidated &&
            f56oNoHeal &&
            f56oNoThreat;
        s_flashOfLightChildScriptState = &state;
        // F56t follows the accepted F56o negative root with a separate,
        // successful Flash of Light root. The failed child must leave no Heal
        // or assist threat behind; the next root may affect only its own live
        // recipient and that recipient's exact hostile-reference set.
        f56tValidRootState = FlashOfLightChildScriptState();
        s_flashOfLightChildScriptState = &f56tValidRootState;
        target->SetHealth(1);
        f56tTargetHealthBefore = target->GetHealth();
        f56tFailedRootDecoyHealthBefore = f56oDecoyHealthBefore;
        f56tFailedRootDecoyHealthAfter = f56oDecoyHealthAfter;
        f56tTargetInitialRefs = target->GetHostileRefManager().getSize();

        for (auto* ref = target->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
            {
                f56tTargetObservedRefs = 0;
                break;
            }

            ++f56tTargetObservedRefs;
            f56tSawHostile0 = f56tSawHostile0 || hostile == hostile0;
            f56tSawHostile1 = f56tSawHostile1 || hostile == hostile1;
        }
        f56tReferenceSetExact =
            f56tTargetObservedRefs == f56tTargetInitialRefs &&
            f56tTargetInitialRefs == 2 &&
            f56tSawHostile0 && f56tSawHostile1;

        float const f56tHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56tHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56tHealerThreatBefore2 =
            hostile2->GetThreatManager().getThreat(caster);
        float const f56tRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56tRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);
        float const f56tFailedRecipientThreatBefore =
            hostile2->GetThreatManager().getThreat(decoyTarget);

        f56tRootCastResult = caster->CastSpell(
            target, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);

        f56tTargetHealthAfter = target->GetHealth();
        f56tTargetHealGain =
            f56tTargetHealthAfter > f56tTargetHealthBefore
                ? f56tTargetHealthAfter - f56tTargetHealthBefore : 0;
        f56tTargetFinalRefs = target->GetHostileRefManager().getSize();
        f56tHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56tHealerThreatBefore0;
        f56tHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56tHealerThreatBefore1;
        f56tHealerThreatDelta2 =
            hostile2->GetThreatManager().getThreat(caster) - f56tHealerThreatBefore2;
        f56tRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(target) - f56tRecipientThreatBefore0;
        f56tRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(target) - f56tRecipientThreatBefore1;
        f56tFailedRecipientThreatDelta =
            hostile2->GetThreatManager().getThreat(decoyTarget) -
            f56tFailedRecipientThreatBefore;
        f56tExpectedPerReference =
            noFlatThreat && f56tTargetInitialRefs == 2 && f56tTargetHealGain > 0
                ? (caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f) *
                    static_cast<float>(f56tTargetHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(childSpellConst) / 2.0f
                : 0.0f;
        f56tPriorRootNoThreat =
            f56oPassed && f56oTargetInvalidated && f56oNoThreat;
        f56tCallbacksComplete =
            f56tValidRootState.factoryCount == 1 &&
            f56tValidRootState.initCount == 1 &&
            f56tValidRootState.checkCount == 1 &&
            f56tValidRootState.acceptedCheckCount == 1 &&
            f56tValidRootState.rejectedCheckCount == 0 &&
            f56tValidRootState.successfulStartCount == 1 &&
            f56tValidRootState.onCastCount == 1 &&
            f56tValidRootState.effectCount == 1 &&
            f56tValidRootState.effectIndexZeroCount == 1 &&
            f56tValidRootState.suppressedEffectCount == 0 &&
            f56tValidRootState.hitCount == 1 &&
            f56tValidRootState.afterHitCount == 1 &&
            f56tValidRootState.successfulFinishCount == 1;
        f56tTargetIsolated =
            f56tRootCastResult == SPELL_CAST_OK &&
            target->IsAlive() &&
            f56tTargetHealthBefore == 1 &&
            f56tTargetHealGain > 0 &&
            f56tTargetHealthAfter - f56tTargetHealthBefore == f56tTargetHealGain &&
            !decoyTarget->IsAlive() &&
            decoyTarget->GetHealth() == f56tFailedRootDecoyHealthAfter &&
            f56tFailedRootDecoyHealthBefore == 1 &&
            f56tFailedRootDecoyHealthAfter == 0;
        f56tRecipientRowsUnchanged =
            Near(f56tRecipientThreatDelta0, 0.0f) &&
            Near(f56tRecipientThreatDelta1, 0.0f) &&
            Near(f56tFailedRecipientThreatDelta, 0.0f);
        f56tThreatParity =
            noFlatThreat &&
            f56tExpectedPerReference > 0.0f &&
            Near(f56tHealerThreatDelta0, f56tExpectedPerReference) &&
            Near(f56tHealerThreatDelta1, f56tExpectedPerReference) &&
            Near(f56tHealerThreatDelta2, 0.0f) &&
            f56tRecipientRowsUnchanged;
        f56tPassed =
            f56tPriorRootNoThreat &&
            f56tRootCastResult == SPELL_CAST_OK &&
            f56tReferenceSetExact &&
            f56tTargetFinalRefs == 2 &&
            f56tCallbacksComplete &&
            f56tTargetIsolated &&
            f56tThreatParity;

        // F56u exercises a distinct failed-child boundary: Core accepts
        // the child cast, but the child SpellScript vetoes its Heal effect from
        // OnEffectExecute. A later independent root must still resolve normally.
        f56uSuppressedRootState = FlashOfLightChildScriptState();
        f56uSuppressedRootState.suppressEffect = true;
        s_flashOfLightChildScriptState = &f56uSuppressedRootState;
        target->SetHealth(1);
        f56uTargetHealthBefore = target->GetHealth();
        f56uTargetInitialRefs = target->GetHostileRefManager().getSize();

        for (auto* ref = target->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
            {
                f56uTargetObservedRefs = 0;
                break;
            }

            ++f56uTargetObservedRefs;
            f56uSawHostile0 = f56uSawHostile0 || hostile == hostile0;
            f56uSawHostile1 = f56uSawHostile1 || hostile == hostile1;
        }
        f56uReferenceSetExact =
            f56uTargetObservedRefs == f56uTargetInitialRefs &&
            f56uTargetInitialRefs == 2 &&
            f56uSawHostile0 && f56uSawHostile1;

        float const f56uSuppressedThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56uSuppressedThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56uSuppressedThreatBefore2 =
            hostile2->GetThreatManager().getThreat(caster);
        float const f56uRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56uRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);

        f56uSuppressedRootCastResult = caster->CastSpell(
            target, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);

        f56uTargetHealthAfterSuppressedRoot = target->GetHealth();
        f56uSuppressedRootThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56uSuppressedThreatBefore0;
        f56uSuppressedRootThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56uSuppressedThreatBefore1;
        f56uSuppressedRootThreatDelta2 =
            hostile2->GetThreatManager().getThreat(caster) - f56uSuppressedThreatBefore2;
        f56uSuppressedCallbacksComplete =
            f56uSuppressedRootState.factoryCount == 1 &&
            f56uSuppressedRootState.initCount == 1 &&
            f56uSuppressedRootState.checkCount == 1 &&
            f56uSuppressedRootState.acceptedCheckCount == 1 &&
            f56uSuppressedRootState.rejectedCheckCount == 0 &&
            f56uSuppressedRootState.successfulStartCount == 1 &&
            f56uSuppressedRootState.onCastCount == 1 &&
            f56uSuppressedRootState.effectCount == 1 &&
            f56uSuppressedRootState.effectIndexZeroCount == 1 &&
            f56uSuppressedRootState.suppressedEffectCount == 1 &&
            f56uSuppressedRootState.hitCount == 1 &&
            f56uSuppressedRootState.afterHitCount == 1 &&
            f56uSuppressedRootState.successfulFinishCount == 1;
        f56uSuppressedRootNoImpact =
            f56uSuppressedRootCastResult == SPELL_CAST_OK &&
            f56uTargetHealthBefore == 1 &&
            f56uTargetHealthAfterSuppressedRoot == f56uTargetHealthBefore &&
            Near(f56uSuppressedRootThreatDelta0, 0.0f) &&
            Near(f56uSuppressedRootThreatDelta1, 0.0f) &&
            Near(f56uSuppressedRootThreatDelta2, 0.0f);

        // The second root uses a fresh script-state object. It must heal the
        // same live recipient exactly once, with no stale suppression flag or
        // threat contribution carried from the failed child.
        f56uValidRootState = FlashOfLightChildScriptState();
        s_flashOfLightChildScriptState = &f56uValidRootState;
        float const f56uValidThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56uValidThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56uValidThreatBefore2 =
            hostile2->GetThreatManager().getThreat(caster);
        float const f56uValidRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56uValidRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);

        f56uValidRootCastResult = caster->CastSpell(
            target, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);

        f56uTargetHealthAfterValidRoot = target->GetHealth();
        f56uValidRootHealGain =
            f56uTargetHealthAfterValidRoot > f56uTargetHealthAfterSuppressedRoot
                ? f56uTargetHealthAfterValidRoot - f56uTargetHealthAfterSuppressedRoot : 0;
        f56uTargetFinalRefs = target->GetHostileRefManager().getSize();
        f56uHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56uValidThreatBefore0;
        f56uHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56uValidThreatBefore1;
        f56uHealerThreatDelta2 =
            hostile2->GetThreatManager().getThreat(caster) - f56uValidThreatBefore2;
        f56uRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(target) - f56uValidRecipientThreatBefore0;
        f56uRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(target) - f56uValidRecipientThreatBefore1;
        f56uExpectedPerReference =
            noFlatThreat && f56uTargetInitialRefs == 2 && f56uValidRootHealGain > 0
                ? (caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f) *
                    static_cast<float>(f56uValidRootHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(childSpellConst) / 2.0f
                : 0.0f;
        f56uValidCallbacksComplete =
            f56uValidRootState.factoryCount == 1 &&
            f56uValidRootState.initCount == 1 &&
            f56uValidRootState.checkCount == 1 &&
            f56uValidRootState.acceptedCheckCount == 1 &&
            f56uValidRootState.rejectedCheckCount == 0 &&
            f56uValidRootState.successfulStartCount == 1 &&
            f56uValidRootState.onCastCount == 1 &&
            f56uValidRootState.effectCount == 1 &&
            f56uValidRootState.effectIndexZeroCount == 1 &&
            f56uValidRootState.suppressedEffectCount == 0 &&
            f56uValidRootState.hitCount == 1 &&
            f56uValidRootState.afterHitCount == 1 &&
            f56uValidRootState.successfulFinishCount == 1;
        f56uValidRootIsolated =
            f56uValidRootCastResult == SPELL_CAST_OK &&
            target->IsAlive() &&
            f56uTargetHealthAfterSuppressedRoot == 1 &&
            f56uValidRootHealGain > 0 &&
            f56uTargetHealthAfterValidRoot - f56uTargetHealthAfterSuppressedRoot ==
                f56uValidRootHealGain &&
            f56uTargetFinalRefs == 2;
        f56uRecipientRowsUnchanged =
            Near(hostile0->GetThreatManager().getThreat(target) -
                     f56uRecipientThreatBefore0, 0.0f) &&
            Near(hostile1->GetThreatManager().getThreat(target) -
                     f56uRecipientThreatBefore1, 0.0f) &&
            Near(f56uRecipientThreatDelta0, 0.0f) &&
            Near(f56uRecipientThreatDelta1, 0.0f);
        f56uThreatParity =
            noFlatThreat &&
            f56uExpectedPerReference > 0.0f &&
            Near(f56uHealerThreatDelta0, f56uExpectedPerReference) &&
            Near(f56uHealerThreatDelta1, f56uExpectedPerReference) &&
            Near(f56uHealerThreatDelta2, 0.0f) &&
            f56uRecipientRowsUnchanged;
        f56uPassed =
            f56uReferenceSetExact &&
            f56uSuppressedCallbacksComplete &&
            f56uSuppressedRootNoImpact &&
            f56uValidCallbacksComplete &&
            f56uValidRootIsolated &&
            f56uThreatParity;

        // F56v rejects the real ScriptEffect child during CheckCast, then
        // proves a fresh independent root can still complete against the same
        // live recipient with no inherited rejection state or side effects.
        f56vRejectedRootState = FlashOfLightChildScriptState();
        f56vRejectedRootState.rejectCast = true;
        s_flashOfLightChildScriptState = &f56vRejectedRootState;
        target->SetHealth(1);
        f56vTargetHealthBefore = target->GetHealth();
        f56vTargetInitialRefs = target->GetHostileRefManager().getSize();
        for (auto* ref = target->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
            {
                f56vTargetObservedRefs = 0;
                break;
            }

            ++f56vTargetObservedRefs;
            f56vSawHostile0 = f56vSawHostile0 || hostile == hostile0;
            f56vSawHostile1 = f56vSawHostile1 || hostile == hostile1;
        }
        f56vReferenceSetExact =
            f56vTargetObservedRefs == f56vTargetInitialRefs &&
            f56vTargetInitialRefs == 2 && f56vSawHostile0 && f56vSawHostile1;

        float const f56vRejectedHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56vRejectedHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56vRejectedHealerThreatBefore2 =
            hostile2->GetThreatManager().getThreat(caster);
        float const f56vRecipientThreatBefore0 =
            hostile0->GetThreatManager().getThreat(target);
        float const f56vRecipientThreatBefore1 =
            hostile1->GetThreatManager().getThreat(target);

        f56vRejectedRootCastResult = caster->CastSpell(
            target, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);
        f56vTargetHealthAfterRejectedRoot = target->GetHealth();
        f56vRejectedRootThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56vRejectedHealerThreatBefore0;
        f56vRejectedRootThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56vRejectedHealerThreatBefore1;
        f56vRejectedRootThreatDelta2 =
            hostile2->GetThreatManager().getThreat(caster) - f56vRejectedHealerThreatBefore2;
        f56vRejectedCallbacksComplete =
            f56vRejectedRootState.factoryCount == 1 &&
            f56vRejectedRootState.initCount == 1 &&
            f56vRejectedRootState.checkCount == 1 &&
            f56vRejectedRootState.acceptedCheckCount == 0 &&
            f56vRejectedRootState.rejectedCheckCount == 1 &&
            f56vRejectedRootState.successfulStartCount == 0 &&
            f56vRejectedRootState.onCastCount == 0 &&
            f56vRejectedRootState.effectCount == 0 &&
            f56vRejectedRootState.effectIndexZeroCount == 0 &&
            f56vRejectedRootState.suppressedEffectCount == 0 &&
            f56vRejectedRootState.hitCount == 0 &&
            f56vRejectedRootState.afterHitCount == 0 &&
            f56vRejectedRootState.successfulFinishCount == 0;
        f56vRejectedRootNoImpact =
            f56vRejectedRootCastResult == SPELL_CAST_OK &&
            f56vTargetHealthAfterRejectedRoot == f56vTargetHealthBefore &&
            Near(f56vRejectedRootThreatDelta0, 0.0f) &&
            Near(f56vRejectedRootThreatDelta1, 0.0f) &&
            Near(f56vRejectedRootThreatDelta2, 0.0f);

        f56vValidRootState = FlashOfLightChildScriptState();
        s_flashOfLightChildScriptState = &f56vValidRootState;
        float const f56vValidHealerThreatBefore0 =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56vValidHealerThreatBefore1 =
            hostile1->GetThreatManager().getThreat(caster);
        float const f56vValidHealerThreatBefore2 =
            hostile2->GetThreatManager().getThreat(caster);
        f56vValidRootCastResult = caster->CastSpell(
            target, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        map->Update(1);
        f56vTargetHealthAfterValidRoot = target->GetHealth();
        f56vValidRootHealGain =
            f56vTargetHealthAfterValidRoot > f56vTargetHealthAfterRejectedRoot
                ? f56vTargetHealthAfterValidRoot - f56vTargetHealthAfterRejectedRoot : 0;
        f56vTargetFinalRefs = target->GetHostileRefManager().getSize();
        for (auto* ref = target->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
            {
                f56vFinalObservedRefs = 0;
                break;
            }

            ++f56vFinalObservedRefs;
            f56vFinalSawHostile0 = f56vFinalSawHostile0 || hostile == hostile0;
            f56vFinalSawHostile1 = f56vFinalSawHostile1 || hostile == hostile1;
        }
        f56vHealerThreatDelta0 =
            hostile0->GetThreatManager().getThreat(caster) - f56vValidHealerThreatBefore0;
        f56vHealerThreatDelta1 =
            hostile1->GetThreatManager().getThreat(caster) - f56vValidHealerThreatBefore1;
        f56vHealerThreatDelta2 =
            hostile2->GetThreatManager().getThreat(caster) - f56vValidHealerThreatBefore2;
        f56vRecipientThreatDelta0 =
            hostile0->GetThreatManager().getThreat(target) - f56vRecipientThreatBefore0;
        f56vRecipientThreatDelta1 =
            hostile1->GetThreatManager().getThreat(target) - f56vRecipientThreatBefore1;
        f56vExpectedPerReference =
            noFlatThreat && f56vTargetInitialRefs == 2 && f56vValidRootHealGain > 0
                ? (caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f) *
                    static_cast<float>(f56vValidRootHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(childSpellConst) / 2.0f
                : 0.0f;
        f56vValidCallbacksComplete =
            f56vValidRootState.factoryCount == 1 &&
            f56vValidRootState.initCount == 1 &&
            f56vValidRootState.checkCount == 1 &&
            f56vValidRootState.acceptedCheckCount == 1 &&
            f56vValidRootState.rejectedCheckCount == 0 &&
            f56vValidRootState.successfulStartCount == 1 &&
            f56vValidRootState.onCastCount == 1 &&
            f56vValidRootState.effectCount == 1 &&
            f56vValidRootState.effectIndexZeroCount == 1 &&
            f56vValidRootState.suppressedEffectCount == 0 &&
            f56vValidRootState.hitCount == 1 &&
            f56vValidRootState.afterHitCount == 1 &&
            f56vValidRootState.successfulFinishCount == 1;
        f56vValidRootIsolated =
            f56vValidRootCastResult == SPELL_CAST_OK &&
            target->IsAlive() &&
            f56vTargetHealthBefore == 1 &&
            f56vTargetHealthAfterRejectedRoot == f56vTargetHealthBefore &&
            f56vValidRootHealGain > 0 &&
            f56vTargetHealthAfterValidRoot - f56vTargetHealthAfterRejectedRoot ==
                f56vValidRootHealGain;
        f56vRecipientRowsUnchanged =
            Near(f56vRecipientThreatDelta0, 0.0f) &&
            Near(f56vRecipientThreatDelta1, 0.0f);
        f56vThreatParity =
            noFlatThreat &&
            f56vExpectedPerReference > 0.0f &&
            Near(f56vHealerThreatDelta0, f56vExpectedPerReference) &&
            Near(f56vHealerThreatDelta1, f56vExpectedPerReference) &&
            Near(f56vHealerThreatDelta2, 0.0f) &&
            f56vRecipientRowsUnchanged;
        f56vPassed =
            f56vReferenceSetExact &&
            f56vRejectedCallbacksComplete &&
            f56vRejectedRootNoImpact &&
            f56vValidCallbacksComplete &&
            f56vValidRootIsolated &&
            f56vTargetFinalRefs == 2 &&
            f56vFinalObservedRefs == f56vTargetFinalRefs &&
            f56vFinalSawHostile0 && f56vFinalSawHostile1 &&
            f56vThreatParity;

        s_flashOfLightChildScriptState = &state;
    }
    while (false);

    s_flashOfLightChildScriptState = nullptr;
    childSpell->ScriptId = oldScriptId;
    Script* const removedFixture =
        ExchangeScriptForSimulator(syntheticScriptId, previousScript);
    scriptSlotRestored =
        removedFixture == &fixtureScript &&
        childSpell->ScriptId == oldScriptId;
    passed = passed && scriptSlotRestored;

    ObjectGuid const casterGuid =
        caster ? caster->GetObjectGuid() : ObjectGuid();
    ObjectGuid const targetGuid =
        target ? target->GetObjectGuid() : ObjectGuid();
    ObjectGuid const hostile0Guid =
        hostile0 ? hostile0->GetObjectGuid() : ObjectGuid();
    ObjectGuid const hostile1Guid =
        hostile1 ? hostile1->GetObjectGuid() : ObjectGuid();
    ObjectGuid const decoyTargetGuid =
        decoyTarget ? decoyTarget->GetObjectGuid() : ObjectGuid();
    ObjectGuid const hostile2Guid =
        hostile2 ? hostile2->GetObjectGuid() : ObjectGuid();

    sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
        "[PartyBotSimulator] F56e Flash of Light ScriptEffect child-heal: "
        "rootSpell=%u rootEffectMask=%u childSpell=%u castResult=%u "
        "factory=%u init=%u check=%u acceptedCheck=%u rejectedCheck=%u "
        "effect=%u effect0=%u hit=%u healGain=%u refs=2 "
        "noFlatThreat=%u expectedPerReference=%.3f "
        "recipientThreatDelta=%.3f/%.3f recipientThreatPreserved=%u "
        "actualHealerThreat=%.3f/%.3f callbackParity=%u threatParity=%u "
        "scriptSlotRestored=%u.",
        FlashOfLightSpellId, scriptEffectMask, FlashOfLightChildHealSpellId,
        static_cast<uint32>(castResult), state.factoryCount, state.initCount,
        state.checkCount, state.acceptedCheckCount, state.rejectedCheckCount,
        state.effectCount, state.effectIndexZeroCount, state.hitCount,
        healGain, noFlatThreat, expectedPerReference,
        hostile0RecipientThreatDelta, hostile1RecipientThreatDelta,
        recipientThreatPreserved, hostile0Delta, hostile1Delta,
        callbackParity, threatParity, scriptSlotRestored);

    if (caster)
        map->AddObjectToRemoveList(caster);
    if (target)
        map->AddObjectToRemoveList(target);
    if (hostile0)
        map->AddObjectToRemoveList(hostile0);
    if (hostile1)
        map->AddObjectToRemoveList(hostile1);
    if (decoyTarget)
        map->AddObjectToRemoveList(decoyTarget);
    if (hostile2)
        map->AddObjectToRemoveList(hostile2);
    map->Update(1);
    fixtureActorsRemoved =
        (!casterGuid || map->GetCreature(casterGuid) == nullptr) &&
        (!targetGuid || map->GetCreature(targetGuid) == nullptr) &&
        (!hostile0Guid || map->GetCreature(hostile0Guid) == nullptr) &&
        (!hostile1Guid || map->GetCreature(hostile1Guid) == nullptr) &&
        (!decoyTargetGuid || map->GetCreature(decoyTargetGuid) == nullptr) &&
        (!hostile2Guid || map->GetCreature(hostile2Guid) == nullptr);
    f56iBehaviorPassed = f56iBehaviorPassed && fixtureActorsRemoved &&
        scriptSlotRestored;
    f56kPassed = f56kPassed && fixtureActorsRemoved && scriptSlotRestored;
    f56lPassed = f56lPassed && fixtureActorsRemoved && scriptSlotRestored;
    f56mPassed = f56mPassed && fixtureActorsRemoved && scriptSlotRestored;
    f56nPassed = f56nPassed && fixtureActorsRemoved && scriptSlotRestored;
    f56pPassed = f56pPassed && fixtureActorsRemoved && scriptSlotRestored;
    f56qPassed = f56qPassed && fixtureActorsRemoved && scriptSlotRestored;
    f56rPassed = f56rPassed && fixtureActorsRemoved && scriptSlotRestored;
    f56afPassed = f56afPassed && fixtureActorsRemoved && scriptSlotRestored;
    f56sPassed = f56sPassed && fixtureActorsRemoved && scriptSlotRestored;
    f56tPassed = f56tPassed && fixtureActorsRemoved && scriptSlotRestored;
    f56uPassed = f56uPassed && fixtureActorsRemoved && scriptSlotRestored;
    f56oPassed = f56oPassed && fixtureActorsRemoved && scriptSlotRestored;
    passed = passed && fixtureActorsRemoved;
    sMapMgr.DeleteTestMap(map);

    sLog.Out(LOG_BASIC, f56iBehaviorPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56i ScriptEffect recipient isolation: "
        "rootSpell=%u childSpell=%u targetRefs=%u decoyRefs=%u "
        "exactTarget=%u decoyUnhealed=%u recipientThreatPreserved=%u "
        "noThreatLeak=%u threatParity=%u callbackParity=%u "
        "scriptSlotRestored=%u cleanup=%u.",
        FlashOfLightSpellId, FlashOfLightChildHealSpellId,
        targetRefCount, decoyRefCount, targetReferenceSetExact,
        decoyUnhealed, recipientThreatPreserved, noThreatLeak,
        threatParity, callbackParity, scriptSlotRestored, fixtureActorsRemoved);
    if (f56iBehaviorPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56i proved the Vanilla Flash of Light "
            "ScriptEffect child heal is confined to its exact recipient: the "
            "decoy recipient remained unchanged, its hostile reference received "
            "no healer threat, the healed recipient's complete hostile-reference "
            "set matched Core's heal-assist split, and script/actor cleanup passed.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56i ScriptEffect recipient-isolation fixture failed.");

    sLog.Out(LOG_BASIC, f56jPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56j ScriptEffect child CheckCast veto: "
        "rootCastResult=%u factory=%u init=%u check=%u acceptedCheck=%u "
        "rejectedCheck=%u effect=%u effect0=%u hit=%u targetHealth=%u/%u "
        "decoyHealth=%u/%u healerThreatDelta=%.3f/%.3f decoyHealerThreatDelta=%.3f "
        "recipientThreatDelta=%.3f/%.3f decoyRecipientThreatDelta=%.3f noEffects=%u.",
        static_cast<uint32>(f56jRootCastResult),
        rejectedState.factoryCount, rejectedState.initCount,
        rejectedState.checkCount, rejectedState.acceptedCheckCount,
        rejectedState.rejectedCheckCount, rejectedState.effectCount,
        rejectedState.effectIndexZeroCount, rejectedState.hitCount,
        f56jTargetHealthBefore, f56jTargetHealthAfter,
        f56jDecoyHealthBefore, f56jDecoyHealthAfter,
        f56jHealerThreatDelta0, f56jHealerThreatDelta1,
        f56jDecoyHealerThreatDelta,
        f56jRecipientThreatDelta0, f56jRecipientThreatDelta1,
        f56jDecoyRecipientThreatDelta, f56jNoEffects ? 1u : 0u);
    if (f56jPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56j proved Core OnCheckCast vetoed the "
            "real Flash of Light child 19993 before its effect callbacks; the "
            "parent ScriptEffect completed but neither recipient health nor any "
            "healer/recipient ThreatManager entry changed.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56j ScriptEffect child-veto/zero-effect fixture failed.");

    sLog.Out(LOG_BASIC, f56kPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56k ScriptEffect inverse recipient/reference split: "
        "rootCastResult=%u targetRefs=%u decoyRefs=%u "
        "targetHealth=%u/%u decoyHealth=%u/%u "
        "targetHealerThreatDelta=%.3f/%.3f decoyHealerThreatDelta=%.3f "
        "targetRecipientThreatDelta=%.3f/%.3f decoyRecipientThreatDelta=%.3f "
        "expectedDecoyPerReference=%.3f actualDecoyHealerThreat=%.3f "
        "callbackParity=%u noCrossRecipientThreat=%u threatParity=%u "
        "scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56kRootCastResult), targetRefCount, decoyRefCount,
        f56kTargetHealthBefore, f56kTargetHealthAfter,
        f56kDecoyHealthBefore, f56kDecoyHealthAfter,
        f56kTargetHealerThreatDelta0, f56kTargetHealerThreatDelta1,
        f56kDecoyHealerThreatDelta,
        f56kTargetRecipientThreatDelta0, f56kTargetRecipientThreatDelta1,
        f56kDecoyRecipientThreatDelta, f56kExpectedPerReference,
        f56kDecoyHealerThreatDelta, f56kCallbackParity ? 1u : 0u,
        f56kNoCrossRecipientThreat ? 1u : 0u, f56kThreatParity ? 1u : 0u,
        scriptSlotRestored, fixtureActorsRemoved);
    if (f56kPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56k verified the inverse Flash of Light "
            "ScriptEffect recipient/reference split: the one-reference decoy was "
            "healed and received its full Core heal-assist share, while the "
            "two-reference recipient and its hostile entries remained unchanged.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56k inverse recipient/reference fixture failed.");

    sLog.Out(LOG_BASIC, f56lPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56l ScriptEffect child OnEffectExecute veto: "
        "rootCastResult=%u factory=%u init=%u check=%u acceptedCheck=%u "
        "rejectedCheck=%u start=%u onCast=%u effect=%u effect0=%u "
        "suppressedEffect=%u hit=%u afterHit=%u finish=%u targetHealth=%u/%u "
        "targetHealthUnchanged=%u decoyHealth=%u/%u decoyHealthUnchanged=%u "
        "healerThreatDelta=%.3f/%.3f "
        "decoyHealerThreatDelta=%.3f recipientThreatDelta=%.3f/%.3f "
        "decoyRecipientThreatDelta=%.3f noEffects=%u scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56lRootCastResult),
        effectVetoState.factoryCount, effectVetoState.initCount,
        effectVetoState.checkCount, effectVetoState.acceptedCheckCount,
        effectVetoState.rejectedCheckCount, effectVetoState.successfulStartCount,
        effectVetoState.onCastCount, effectVetoState.effectCount,
        effectVetoState.effectIndexZeroCount, effectVetoState.suppressedEffectCount,
        effectVetoState.hitCount, effectVetoState.afterHitCount,
        effectVetoState.successfulFinishCount, f56lTargetHealthBefore, f56lTargetHealthAfter,
        f56lTargetHealthUnchanged ? 1u : 0u,
        f56lDecoyHealthBefore, f56lDecoyHealthAfter,
        f56lDecoyHealthUnchanged ? 1u : 0u,
        f56lHealerThreatDelta0, f56lHealerThreatDelta1,
        f56lDecoyHealerThreatDelta,
        f56lRecipientThreatDelta0, f56lRecipientThreatDelta1,
        f56lDecoyRecipientThreatDelta, f56lNoEffects ? 1u : 0u,
        scriptSlotRestored ? 1u : 0u, fixtureActorsRemoved ? 1u : 0u);
    if (f56lPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56l accepted the real Flash of Light child cast but vetoed its 19993 Heal effect in OnEffectExecute before SpellEffects dispatch; neither recipient health nor any healer/recipient ThreatManager entry changed, and child finish plus script/actor cleanup completed.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56l ScriptEffect child-effect-veto fixture failed.");

    sLog.Out(LOG_BASIC, f56mPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56m inverse-recipient ScriptEffect child CheckCast rejection: "
        "rootCastResult=%u factory=%u init=%u check=%u acceptedCheck=%u rejectedCheck=%u "
        "start=%u onCast=%u effect=%u effect0=%u suppressedEffect=%u hit=%u afterHit=%u finish=%u "
        "targetHealthUnchanged=%u decoyHealthUnchanged=%u "
        "healerThreatDelta=%.3f/%.3f decoyHealerThreatDelta=%.3f "
        "recipientThreatDelta=%.3f/%.3f decoyRecipientThreatDelta=%.3f "
        "noEffects=%u scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56mRootCastResult),
        inverseRejectedState.factoryCount, inverseRejectedState.initCount,
        inverseRejectedState.checkCount, inverseRejectedState.acceptedCheckCount,
        inverseRejectedState.rejectedCheckCount, inverseRejectedState.successfulStartCount,
        inverseRejectedState.onCastCount, inverseRejectedState.effectCount,
        inverseRejectedState.effectIndexZeroCount, inverseRejectedState.suppressedEffectCount,
        inverseRejectedState.hitCount, inverseRejectedState.afterHitCount,
        inverseRejectedState.successfulFinishCount,
        f56mTargetHealthUnchanged ? 1u : 0u, f56mDecoyHealthUnchanged ? 1u : 0u,
        f56mHealerThreatDelta0, f56mHealerThreatDelta1, f56mDecoyHealerThreatDelta,
        f56mRecipientThreatDelta0, f56mRecipientThreatDelta1,
        f56mDecoyRecipientThreatDelta, f56mNoEffects ? 1u : 0u,
        scriptSlotRestored ? 1u : 0u, fixtureActorsRemoved ? 1u : 0u);
    if (f56mPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56m rejected the real Flash of Light child 19993 for the inverse one-reference recipient before start/effect callbacks; both recipient HP values and all healer/recipient ThreatManager entries remained unchanged, and script/actor cleanup completed.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56m inverse-recipient child-rejection fixture failed.");

    sLog.Out(LOG_BASIC, f56nPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56n successful Flash of Light child callback completion: "
        "rootCastResult=%u factory=%u init=%u check=%u acceptedCheck=%u rejectedCheck=%u "
        "start=%u onCast=%u effect=%u effect0=%u suppressedEffect=%u hit=%u afterHit=%u finish=%u "
        "targetHealthUnchanged=%u decoyHealed=%u decoyHealGain=%u "
        "healerThreatDelta=%.3f/%.3f decoyHealerThreatDelta=%.3f expectedDecoyPerReference=%.3f "
        "targetRecipientThreatDelta=%.3f/%.3f/%.3f "
        "decoyRecipientThreatDelta=%.3f/%.3f/%.3f "
        "callbackParity=%u threatParity=%u noCrossRecipientThreat=%u "
        "scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56nRootCastResult),
        successfulCompletionState.factoryCount, successfulCompletionState.initCount,
        successfulCompletionState.checkCount, successfulCompletionState.acceptedCheckCount,
        successfulCompletionState.rejectedCheckCount, successfulCompletionState.successfulStartCount,
        successfulCompletionState.onCastCount, successfulCompletionState.effectCount,
        successfulCompletionState.effectIndexZeroCount, successfulCompletionState.suppressedEffectCount,
        successfulCompletionState.hitCount, successfulCompletionState.afterHitCount,
        successfulCompletionState.successfulFinishCount,
        f56nTargetHealthUnchanged ? 1u : 0u, f56nDecoyHealed ? 1u : 0u,
        f56nDecoyHealGain, f56nHealerThreatDelta0, f56nHealerThreatDelta1,
        f56nDecoyHealerThreatDelta, f56nExpectedPerReference,
        f56nTargetRecipientThreatDelta0, f56nTargetRecipientThreatDelta1,
        f56nTargetRecipientThreatDelta2,
        f56nDecoyRecipientThreatDelta0, f56nDecoyRecipientThreatDelta1,
        f56nDecoyRecipientThreatDelta2, f56nCallbackParity ? 1u : 0u,
        f56nThreatParity ? 1u : 0u, f56nNoCrossRecipientThreat ? 1u : 0u,
        scriptSlotRestored ? 1u : 0u, fixtureActorsRemoved ? 1u : 0u);
    if (f56nPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56n completed a real successful 19750→19993 child Heal for the inverse one-reference recipient; OnHit, OnAfterHit and OnSuccessfulFinish each ran once, the one hostile reference received the exact Core heal-assist share, and no control/recipient threat entry changed.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56n successful child callback/threat fixture failed.");

    sLog.Out(LOG_BASIC, f56pPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56p child impact-time hostile-reference expansion: "
        "rootCastResult=%u factory=%u init=%u check=%u acceptedCheck=%u rejectedCheck=%u "
        "start=%u onCast=%u effect=%u effect0=%u hit=%u afterHit=%u finish=%u "
        "addedReference=%u initialRecipientRefs=%u finalRecipientRefs=%u "
        "decoyHealth=%u/%u decoyHealGain=%u controlHealth=%u/%u "
        "healerThreatDelta=%.3f/%.3f/%.3f expectedPerReference=%.3f "
        "decoyRecipientThreatDelta=%.3f/%.3f controlRecipientThreatDelta=%.3f/%.3f "
        "callbacksOrdered=%u threatParity=%u noCrossRecipientThreat=%u "
        "scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56pRootCastResult),
        dynamicReferenceState.factoryCount, dynamicReferenceState.initCount,
        dynamicReferenceState.checkCount, dynamicReferenceState.acceptedCheckCount,
        dynamicReferenceState.rejectedCheckCount, dynamicReferenceState.successfulStartCount,
        dynamicReferenceState.onCastCount, dynamicReferenceState.effectCount,
        dynamicReferenceState.effectIndexZeroCount, dynamicReferenceState.hitCount,
        dynamicReferenceState.afterHitCount, dynamicReferenceState.successfulFinishCount,
        dynamicReferenceState.addedHostileReferenceCount,
        f56pInitialRecipientRefCount, f56pFinalRecipientRefCount,
        f56pDecoyHealthBefore, f56pDecoyHealthAfter, f56pDecoyHealGain,
        f56pTargetHealthBefore, f56pTargetHealthAfter,
        f56pHealerThreatDelta0, f56pHealerThreatDelta1, f56pHealerThreatDelta2,
        f56pExpectedPerReference,
        f56pDecoyRecipientThreatDelta0, f56pDecoyRecipientThreatDelta2,
        f56pControlRecipientThreatDelta0, f56pControlRecipientThreatDelta1,
        f56pCallbacksOrdered ? 1u : 0u, f56pThreatParity ? 1u : 0u,
        f56pNoCrossRecipientThreat ? 1u : 0u,
        scriptSlotRestored ? 1u : 0u, fixtureActorsRemoved ? 1u : 0u);
    if (f56pPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56p added a second live hostile reference to the real 19993 child recipient after CheckCast acceptance; Core split the child heal-assist threat over the updated two-reference set and left control/recipient threat entries unchanged.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56p child impact-time reference-set expansion fixture failed.");

    sLog.Out(LOG_BASIC, f56qPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56q child impact-time hostile-reference contraction: "
        "rootCastResult=%u factory=%u init=%u check=%u acceptedCheck=%u rejectedCheck=%u "
        "start=%u onCast=%u effect=%u effect0=%u hit=%u afterHit=%u finish=%u "
        "removedReference=%u initialRecipientRefs=%u finalRecipientRefs=%u "
        "decoyHealth=%u/%u decoyHealGain=%u controlHealth=%u/%u "
        "healerThreatDelta=%.3f/%.3f/%.3f expectedPerReference=%.3f "
        "decoyRecipientThreatDelta=%.3f/%.3f removedRecipientThreat=%.3f/%.3f "
        "controlRecipientThreatDelta=%.3f/%.3f removedReferenceThreatAfter=%.3f "
        "callbacksOrdered=%u threatParity=%u noCrossRecipientThreat=%u "
        "scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56qRootCastResult),
        dynamicReferenceRemovalState.factoryCount, dynamicReferenceRemovalState.initCount,
        dynamicReferenceRemovalState.checkCount, dynamicReferenceRemovalState.acceptedCheckCount,
        dynamicReferenceRemovalState.rejectedCheckCount, dynamicReferenceRemovalState.successfulStartCount,
        dynamicReferenceRemovalState.onCastCount, dynamicReferenceRemovalState.effectCount,
        dynamicReferenceRemovalState.effectIndexZeroCount, dynamicReferenceRemovalState.hitCount,
        dynamicReferenceRemovalState.afterHitCount, dynamicReferenceRemovalState.successfulFinishCount,
        dynamicReferenceRemovalState.removedHostileReferenceCount,
        f56qInitialRecipientRefCount, f56qFinalRecipientRefCount,
        f56qDecoyHealthBefore, f56qDecoyHealthAfter, f56qDecoyHealGain,
        f56qTargetHealthBefore, f56qTargetHealthAfter,
        f56qHealerThreatDelta0, f56qHealerThreatDelta1, f56qHealerThreatDelta2,
        f56qExpectedPerReference,
        f56qDecoyRecipientThreatDelta0, f56qDecoyRecipientThreatDelta2,
        f56qDecoyRecipientThreatBefore2,
        dynamicReferenceRemovalState.recipientThreatAfterReferenceRemove,
        f56qControlRecipientThreatDelta0, f56qControlRecipientThreatDelta1,
        f56qRemovedRecipientThreatAfter,
        f56qCallbacksOrdered ? 1u : 0u, f56qThreatParity ? 1u : 0u,
        f56qNoCrossRecipientThreat ? 1u : 0u,
        scriptSlotRestored ? 1u : 0u, fixtureActorsRemoved ? 1u : 0u);
    if (f56qPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56q removed the secondary live hostile reference after child CheckCast acceptance; Core credited the full one-reference Heal assist only to the remaining hostile and removed the deleted reference's recipient threat entry.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56q child impact-time reference-set contraction fixture failed.");

    sLog.Out(LOG_BASIC, f56rPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56r child OnEffectExecute hostile-reference contraction: "
        "rootCastResult=%u factory=%u init=%u check=%u acceptedCheck=%u rejectedCheck=%u "
        "start=%u onCast=%u effect=%u effect0=%u removedOnEffect=%u hit=%u afterHit=%u finish=%u "
        "initialRecipientRefs=%u finalRecipientRefs=%u "
        "decoyHealth=%u/%u decoyHealGain=%u controlHealth=%u/%u "
        "healerThreatDelta=%.3f/%.3f/%.3f expectedPerReference=%.3f "
        "decoyRecipientThreatDelta=%.3f/%.3f removedRecipientThreat=%.3f/%.3f "
        "controlRecipientThreatDelta=%.3f/%.3f removedReferenceThreatAfter=%.3f "
        "callbacksOrdered=%u threatParity=%u noCrossRecipientThreat=%u "
        "scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56rRootCastResult),
        effectTimeReferenceRemovalState.factoryCount, effectTimeReferenceRemovalState.initCount,
        effectTimeReferenceRemovalState.checkCount, effectTimeReferenceRemovalState.acceptedCheckCount,
        effectTimeReferenceRemovalState.rejectedCheckCount, effectTimeReferenceRemovalState.successfulStartCount,
        effectTimeReferenceRemovalState.onCastCount, effectTimeReferenceRemovalState.effectCount,
        effectTimeReferenceRemovalState.effectIndexZeroCount,
        effectTimeReferenceRemovalState.removedHostileReferenceOnEffectCount,
        effectTimeReferenceRemovalState.hitCount, effectTimeReferenceRemovalState.afterHitCount,
        effectTimeReferenceRemovalState.successfulFinishCount,
        f56rInitialRecipientRefCount, f56rFinalRecipientRefCount,
        f56rDecoyHealthBefore, f56rDecoyHealthAfter, f56rDecoyHealGain,
        f56rTargetHealthBefore, f56rTargetHealthAfter,
        f56rHealerThreatDelta0, f56rHealerThreatDelta1, f56rHealerThreatDelta2,
        f56rExpectedPerReference,
        f56rDecoyRecipientThreatDelta0, f56rDecoyRecipientThreatDelta2,
        f56rDecoyRecipientThreatBefore2,
        effectTimeReferenceRemovalState.recipientThreatAfterReferenceRemoveOnEffect,
        f56rControlRecipientThreatDelta0, f56rControlRecipientThreatDelta1,
        f56rRemovedRecipientThreatAfter,
        f56rCallbacksOrdered ? 1u : 0u, f56rThreatParity ? 1u : 0u,
        f56rNoCrossRecipientThreat ? 1u : 0u,
        scriptSlotRestored ? 1u : 0u, fixtureActorsRemoved ? 1u : 0u);
    if (f56rPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56r removed the secondary hostile reference inside the accepted child OnEffectExecute callback immediately before Core Heal dispatch; the surviving reference received the complete assist-threat share and the removed recipient row was cleared.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56r effect-time hostile-reference contraction fixture failed.");

    sLog.Out(LOG_BASIC, f56afPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56af effect-time hostile-reference expansion: "
        "rootCastResult=%u factory=%u init=%u check=%u acceptedCheck=%u rejectedCheck=%u "
        "start=%u onCast=%u effect=%u effect0=%u addedOnEffect=%u hit=%u afterHit=%u finish=%u "
        "initialRecipientRefs=%u finalRecipientRefs=%u "
        "decoyHealth=%u/%u decoyHealGain=%u targetHealth=%u/%u "
        "healerThreatDelta0=%.3f healerThreatDelta1=%.3f healerThreatDelta2=%.3f "
        "expectedPerReference=%.3f "
        "recipientThreatDelta0=%.3f recipientThreatDelta2=%.3f addedRecipientThreat=%.3f "
        "controlRecipientThreatDelta0=%.3f controlRecipientThreatDelta1=%.3f "
        "callbacksOrdered=%u threatParity=%u noCrossRecipientThreat=%u "
        "pendingRoot=%u scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56afRootCastResult),
        effectTimeReferenceExpansionState.factoryCount,
        effectTimeReferenceExpansionState.initCount,
        effectTimeReferenceExpansionState.checkCount,
        effectTimeReferenceExpansionState.acceptedCheckCount,
        effectTimeReferenceExpansionState.rejectedCheckCount,
        effectTimeReferenceExpansionState.successfulStartCount,
        effectTimeReferenceExpansionState.onCastCount,
        effectTimeReferenceExpansionState.effectCount,
        effectTimeReferenceExpansionState.effectIndexZeroCount,
        effectTimeReferenceExpansionState.addedHostileReferenceOnEffectCount,
        effectTimeReferenceExpansionState.hitCount,
        effectTimeReferenceExpansionState.afterHitCount,
        effectTimeReferenceExpansionState.successfulFinishCount,
        f56afInitialRecipientRefCount, f56afFinalRecipientRefCount,
        f56afDecoyHealthBefore, f56afDecoyHealthAfter, f56afDecoyHealGain,
        f56afTargetHealthBefore, f56afTargetHealthAfter,
        f56afHealerThreatDelta0, f56afHealerThreatDelta1, f56afHealerThreatDelta2,
        f56afExpectedPerReference,
        f56afRecipientThreatDelta0, f56afRecipientThreatDelta2,
        f56afAddedRecipientThreat,
        f56afControlRecipientThreatDelta0, f56afControlRecipientThreatDelta1,
        f56afCallbacksOrdered ? 1u : 0u, f56afThreatParity ? 1u : 0u,
        f56afNoCrossRecipientThreat ? 1u : 0u,
        f56afNoPendingRootCast ? 1u : 0u,
        scriptSlotRestored ? 1u : 0u, fixtureActorsRemoved ? 1u : 0u);
    if (f56afPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56af added the third live hostile reference inside the accepted child OnEffectExecute callback immediately before Core Heal dispatch; actual heal-assist threat was split over the updated two-reference set.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56af effect-time hostile-reference expansion fixture failed.");


    sLog.Out(LOG_BASIC, f56agPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56ag effect-time multi-reference expansion: "
        "rootCastResult=%u factory=%u init=%u check=%u acceptedCheck=%u rejectedCheck=%u "
        "start=%u onCast=%u effect=%u effect0=%u addedOnEffect=%u addedSecondOnEffect=%u "
        "hit=%u afterHit=%u finish=%u initialRecipientRefs=%u finalRecipientRefs=%u "
        "decoyHealGain=%u recipientThreatBefore0=%.3f recipientThreatBefore1=%.3f recipientThreatBefore2=%.3f "
        "recipientThreatDelta0=%.3f recipientThreatDelta1=%.3f recipientThreatDelta2=%.3f "
        "addedRecipientThreat1=%.3f addedRecipientThreat2=%.3f "
        "removedRecipientThreatAfter1=%.3f removedRecipientThreatAfter2=%.3f "
        "healerThreatDelta0=%.3f healerThreatDelta1=%.3f healerThreatDelta2=%.3f "
        "expectedPerReference=%.3f controlRecipientThreatDelta0=%.3f controlRecipientThreatDelta1=%.3f controlRecipientThreatDelta2=%.3f "
        "priorExpansionRetired=%u initialSetExact=%u finalSetExact=%u callbacksOrdered=%u "
        "threatParity=%u noCrossRecipientThreat=%u pendingRoot=%u refsCleaned=%u "
        "scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56agRootCastResult),
        effectTimeMultiReferenceExpansionState.factoryCount,
        effectTimeMultiReferenceExpansionState.initCount,
        effectTimeMultiReferenceExpansionState.checkCount,
        effectTimeMultiReferenceExpansionState.acceptedCheckCount,
        effectTimeMultiReferenceExpansionState.rejectedCheckCount,
        effectTimeMultiReferenceExpansionState.successfulStartCount,
        effectTimeMultiReferenceExpansionState.onCastCount,
        effectTimeMultiReferenceExpansionState.effectCount,
        effectTimeMultiReferenceExpansionState.effectIndexZeroCount,
        effectTimeMultiReferenceExpansionState.addedHostileReferenceOnEffectCount,
        effectTimeMultiReferenceExpansionState.addedSecondHostileReferenceOnEffectCount,
        effectTimeMultiReferenceExpansionState.hitCount,
        effectTimeMultiReferenceExpansionState.afterHitCount,
        effectTimeMultiReferenceExpansionState.successfulFinishCount,
        f56agInitialRecipientRefCount, f56agFinalRecipientRefCount,
        f56agDecoyHealGain,
        f56agRecipientThreatBefore0, f56agRecipientThreatBefore1,
        f56agRecipientThreatBefore2,
        f56agRecipientThreatDelta0, f56agRecipientThreatDelta1,
        f56agRecipientThreatDelta2,
        f56agAddedRecipientThreat1, f56agAddedRecipientThreat2,
        f56agRemovedRecipientThreatAfter1, f56agRemovedRecipientThreatAfter2,
        f56agHealerThreatDelta0, f56agHealerThreatDelta1,
        f56agHealerThreatDelta2, f56agExpectedPerReference,
        f56agControlRecipientThreatDelta0, f56agControlRecipientThreatDelta1,
        f56agControlRecipientThreatDelta2,
        f56agPriorExpansionRetired ? 1u : 0u,
        f56agInitialRecipientSetExact ? 1u : 0u,
        f56agFinalRecipientSetExact ? 1u : 0u,
        f56agCallbacksOrdered ? 1u : 0u,
        f56agThreatParity ? 1u : 0u,
        f56agNoCrossRecipientThreat ? 1u : 0u,
        f56agNoPendingRootCast ? 1u : 0u,
        f56agReferencesCleaned ? 1u : 0u,
        scriptSlotRestored ? 1u : 0u, fixtureActorsRemoved ? 1u : 0u);
    if (f56agPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56ag added two distinct hostile references inside one accepted ScriptEffect child OnEffectExecute callback; Core split the real Heal-assist threat over all three live references, and both new recipient rows were retired before the next fixture.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56ag effect-time multi-reference expansion fixture failed.");

    sLog.Out(LOG_BASIC, f56sPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56s two-root exact-recipient/shared-hostile isolation: "
        "targetRootCastResult=%u decoyRootCastResult=%u "
        "targetRefs=%u/%u decoyRefs=%u/%u "
        "targetHealth=%u/%u/%u targetHealGain=%u "
        "decoyHealth=%u/%u/%u decoyHealGain=%u "
        "targetRootHealerThreatDelta=%.3f/%.3f/%.3f expectedTargetPerReference=%.3f "
        "decoyRootHealerThreatDelta=%.3f/%.3f/%.3f expectedDecoyPerReference=%.3f "
        "sharedHostileTotalThreatDelta=%.3f expectedSharedTotal=%.3f "
        "recipientThreatDelta=%.3f/%.3f/%.3f/%.3f "
        "targetRootCallbacks=%u decoyRootCallbacks=%u "
        "targetRootIsolated=%u decoyRootIsolated=%u referenceSetsExact=%u "
        "recipientRowsUnchanged=%u threatParity=%u scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56sTargetRootCastResult),
        static_cast<uint32>(f56sDecoyRootCastResult),
        f56sTargetInitialRefs, f56sTargetFinalRefs,
        f56sDecoyInitialRefs, f56sDecoyFinalRefs,
        f56sTargetHealthBefore, f56sTargetHealthAfterTargetRoot,
        f56sTargetHealthAfterBothRoots, f56sTargetHealGain,
        f56sDecoyHealthBefore, f56sDecoyHealthAfterTargetRoot,
        f56sDecoyHealthAfterDecoyRoot, f56sDecoyHealGain,
        f56sTargetRootHealerThreatDelta0, f56sTargetRootHealerThreatDelta1,
        f56sTargetRootHealerThreatDelta2, f56sExpectedTargetPerReference,
        f56sDecoyRootHealerThreatDelta0, f56sDecoyRootHealerThreatDelta1,
        f56sDecoyRootHealerThreatDelta2, f56sExpectedDecoyPerReference,
        f56sSharedHostileTotalThreatDelta, f56sExpectedSharedTotal,
        f56sRecipientThreatDeltaH0Target, f56sRecipientThreatDeltaH1Target,
        f56sRecipientThreatDeltaH0Decoy, f56sRecipientThreatDeltaH2Decoy,
        f56sTargetRootCallbacks ? 1u : 0u, f56sDecoyRootCallbacks ? 1u : 0u,
        f56sTargetRootIsolated ? 1u : 0u, f56sDecoyRootIsolated ? 1u : 0u,
        f56sReferenceSetsExact ? 1u : 0u, f56sRecipientRowsUnchanged ? 1u : 0u,
        f56sThreatParity ? 1u : 0u,
        scriptSlotRestored ? 1u : 0u, fixtureActorsRemoved ? 1u : 0u);
    if (f56sPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56s kept two separate Flash of Light roots isolated across their exact recipients; a shared hostile received the sum of each recipient's per-reference assist threat, while each unique hostile received only its own root share and recipient-side rows stayed unchanged.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56s cross-root exact-recipient/shared-hostile fixture failed.");

    sLog.Out(LOG_BASIC, f56oPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56o child target death after accepted CheckCast: "
        "rootCastResult=%u factory=%u init=%u check=%u acceptedCheck=%u rejectedCheck=%u "
        "start=%u onCast=%u invalidated=%u finish=%u "
        "controlHealth=%u/%u decoyHealth=%u/%u decoyHealGain=%u "
        "healerThreatDelta=%.3f/%.3f decoyHealerThreatDelta=%.3f "
        "targetRecipientThreatDelta=%.3f/%.3f callbacksOrdered=%u "
        "targetInvalidated=%u noHeal=%u noThreat=%u scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56oRootCastResult),
        targetInvalidatedState.factoryCount, targetInvalidatedState.initCount,
        targetInvalidatedState.checkCount, targetInvalidatedState.acceptedCheckCount,
        targetInvalidatedState.rejectedCheckCount, targetInvalidatedState.successfulStartCount,
        targetInvalidatedState.onCastCount, targetInvalidatedState.invalidatedTargetCount,
        targetInvalidatedState.successfulFinishCount,
        f56oTargetHealthBefore, f56oTargetHealthAfter,
        f56oDecoyHealthBefore, f56oDecoyHealthAfter, f56oDecoyHealGain,
        f56oHealerThreatDelta0, f56oHealerThreatDelta1,
        f56oDecoyHealerThreatDelta,
        f56oTargetRecipientThreatDelta0, f56oTargetRecipientThreatDelta1,
        f56oCallbacksOrdered ? 1u : 0u, f56oTargetInvalidated ? 1u : 0u,
        f56oNoHeal ? 1u : 0u, f56oNoThreat ? 1u : 0u,
        scriptSlotRestored ? 1u : 0u, fixtureActorsRemoved ? 1u : 0u);
    if (f56oPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56o invalidated the real 19993 recipient after OnCheckCast accepted and from OnSuccessfulStart; Core applied no child Heal or heal-assist threat, and the independent control recipient remained unchanged.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56o child target-invalidation fixture failed.");

    sLog.Out(LOG_BASIC, f56tPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56t failed-root then independent-root isolation: "
        "priorRootNoThreat=%u failedRootTargetInvalidated=%u rootCastResult=%u "
        "targetRefs=%u/%u targetHealth=%u/%u targetHealGain=%u "
        "failedRootDecoyHealth=%u/%u "
        "healerThreatDelta=%.3f/%.3f/%.3f expectedPerReference=%.3f "
        "recipientThreatDelta=%.3f/%.3f/%.3f "
        "callbacksComplete=%u targetIsolated=%u referenceSetExact=%u "
        "recipientRowsUnchanged=%u threatParity=%u scriptSlotRestored=%u cleanup=%u.",
        f56tPriorRootNoThreat ? 1u : 0u,
        f56oTargetInvalidated ? 1u : 0u,
        static_cast<uint32>(f56tRootCastResult),
        f56tTargetInitialRefs, f56tTargetFinalRefs,
        f56tTargetHealthBefore, f56tTargetHealthAfter, f56tTargetHealGain,
        f56tFailedRootDecoyHealthBefore, f56tFailedRootDecoyHealthAfter,
        f56tHealerThreatDelta0, f56tHealerThreatDelta1, f56tHealerThreatDelta2,
        f56tExpectedPerReference,
        f56tRecipientThreatDelta0, f56tRecipientThreatDelta1,
        f56tFailedRecipientThreatDelta,
        f56tCallbacksComplete ? 1u : 0u, f56tTargetIsolated ? 1u : 0u,
        f56tReferenceSetExact ? 1u : 0u,
        f56tRecipientRowsUnchanged ? 1u : 0u, f56tThreatParity ? 1u : 0u,
        scriptSlotRestored ? 1u : 0u, fixtureActorsRemoved ? 1u : 0u);
    if (f56tPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56t followed an invalidated-after-CheckCast ScriptEffect child with a separate successful root; the second root healed only its live recipient, credited only that recipient's exact hostile references, and left the failed root's unique hostile without healer threat.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56t failed-root/independent-root isolation fixture failed.");

    sLog.Out(LOG_BASIC, f56uPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56u suppressed child effect then independent-root recovery: "
        "failedRootCastResult=%u validRootCastResult=%u targetRefs=%u/%u "
        "targetHealth=%u/%u/%u validRootHealGain=%u "
        "suppressedRootThreatDelta=%.3f/%.3f/%.3f "
        "healerThreatDelta=%.3f/%.3f/%.3f expectedPerReference=%.3f "
        "recipientThreatDelta=%.3f/%.3f "
        "suppressedCallbacksComplete=%u validCallbacksComplete=%u "
        "suppressedRootNoImpact=%u validRootIsolated=%u referenceSetExact=%u "
        "recipientRowsUnchanged=%u threatParity=%u scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56uSuppressedRootCastResult),
        static_cast<uint32>(f56uValidRootCastResult),
        f56uTargetInitialRefs, f56uTargetFinalRefs,
        f56uTargetHealthBefore, f56uTargetHealthAfterSuppressedRoot,
        f56uTargetHealthAfterValidRoot, f56uValidRootHealGain,
        f56uSuppressedRootThreatDelta0, f56uSuppressedRootThreatDelta1,
        f56uSuppressedRootThreatDelta2,
        f56uHealerThreatDelta0, f56uHealerThreatDelta1, f56uHealerThreatDelta2,
        f56uExpectedPerReference,
        f56uRecipientThreatDelta0, f56uRecipientThreatDelta1,
        f56uSuppressedCallbacksComplete ? 1u : 0u,
        f56uValidCallbacksComplete ? 1u : 0u,
        f56uSuppressedRootNoImpact ? 1u : 0u,
        f56uValidRootIsolated ? 1u : 0u,
        f56uReferenceSetExact ? 1u : 0u,
        f56uRecipientRowsUnchanged ? 1u : 0u, f56uThreatParity ? 1u : 0u,
        scriptSlotRestored ? 1u : 0u, fixtureActorsRemoved ? 1u : 0u);
    if (f56uPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56u suppressed the accepted child Heal effect at OnEffectExecute without health/threat impact, then a fresh independent ScriptEffect root healed the same recipient with exact per-reference threat and no inherited suppression state.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56u suppressed-effect/independent-root recovery fixture failed.");

    sLog.Out(LOG_BASIC, f56vPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56v rejected child CheckCast then independent-root recovery: "
        "rejectedRootCastResult=%u validRootCastResult=%u targetRefs=%u/%u "
        "targetHealth=%u/%u/%u validRootHealGain=%u "
        "rejectedRootThreatDelta=%.3f/%.3f/%.3f "
        "healerThreatDelta=%.3f/%.3f/%.3f expectedPerReference=%.3f "
        "recipientThreatDelta=%.3f/%.3f "
        "rejectedCallbacksComplete=%u validCallbacksComplete=%u "
        "rejectedRootNoImpact=%u validRootIsolated=%u referenceSetExact=%u "
        "recipientRowsUnchanged=%u threatParity=%u finalReferenceSetExact=%u "
        "scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56vRejectedRootCastResult),
        static_cast<uint32>(f56vValidRootCastResult),
        f56vTargetInitialRefs, f56vTargetFinalRefs,
        f56vTargetHealthBefore, f56vTargetHealthAfterRejectedRoot,
        f56vTargetHealthAfterValidRoot, f56vValidRootHealGain,
        f56vRejectedRootThreatDelta0, f56vRejectedRootThreatDelta1,
        f56vRejectedRootThreatDelta2,
        f56vHealerThreatDelta0, f56vHealerThreatDelta1, f56vHealerThreatDelta2,
        f56vExpectedPerReference,
        f56vRecipientThreatDelta0, f56vRecipientThreatDelta1,
        f56vRejectedCallbacksComplete ? 1u : 0u,
        f56vValidCallbacksComplete ? 1u : 0u,
        f56vRejectedRootNoImpact ? 1u : 0u,
        f56vValidRootIsolated ? 1u : 0u,
        f56vReferenceSetExact ? 1u : 0u,
        f56vRecipientRowsUnchanged ? 1u : 0u, f56vThreatParity ? 1u : 0u,
        f56vFinalObservedRefs == f56vTargetFinalRefs &&
            f56vFinalSawHostile0 && f56vFinalSawHostile1 ? 1u : 0u,
        scriptSlotRestored ? 1u : 0u, fixtureActorsRemoved ? 1u : 0u);
    if (f56vPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56v rejected the real Flash of Light child at OnCheckCast with no Heal/threat impact, then a fresh independent ScriptEffect root healed the same live recipient with exact per-reference threat and a complete callback chain.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56v rejected-child/independent-root recovery fixture failed.");

    if (passed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56e executed the real Vanilla Flash of Light "
            "Paladin ScriptEffect branch, observed ScriptMgr create the exact 19993 "
            "child-heal SpellScript and effect callback, measured its effective heal "
            "and matched both hostile ThreatManager deltas to Core's heal-assist formula "
            "with no flat spell-threat bonus; the temporary ScriptMgr slot was restored.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56e Flash of Light ScriptEffect/child-heal/threat "
            "fixture failed or did not restore its temporary ScriptMgr slot.");

    return passed && f56iBehaviorPassed && f56jPassed && f56kPassed && f56lPassed && f56mPassed && f56nPassed && f56oPassed && f56pPassed && f56qPassed && f56rPassed && f56afPassed && f56agPassed && f56sPassed && f56tPassed && f56uPassed && f56vPassed;
}


bool RunNaturalPlayerAuraProcSimulatorSmokeTest(
    Map& map, Player* caster, uint32 hostileFaction)
{
    uint32 const creatureEntry = FindSimulatorCreatureEntry();
    SpellEntry const* auraSpellConst = sSpellMgr.GetSpellEntry(SimulatorAuraSpellId);
    SpellEntry const* rootSpellConst = sSpellMgr.GetSpellEntry(RootHealSpellId);
    SpellEntry const* childSpellConst = sSpellMgr.GetSpellEntry(ChildHealSpellId);
    if (!creatureEntry || !caster || !caster->IsInWorld() ||
        caster->GetClass() != CLASS_PRIEST ||
        !caster->HasSpell(RootHealSpellId) ||
        !auraSpellConst || !rootSpellConst || !childSpellConst ||
        rootSpellConst->Effect[EFFECT_INDEX_0] != SPELL_EFFECT_HEAL ||
        childSpellConst->Effect[EFFECT_INDEX_0] != SPELL_EFFECT_HEAL ||
        !rootSpellConst->IsPositiveSpell() ||
        !childSpellConst->IsPositiveSpell())
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56f could not resolve an in-world Priest, its real Desperate Prayer spell, or the Vanilla Aura/child-heal SpellEntries.");
        return false;
    }

    Creature* auraSource = nullptr;
    Creature* hostile0 = nullptr;
    Creature* hostile1 = nullptr;
    Creature* hostile2 = nullptr;
    Creature* secondaryTarget = nullptr;
    // F56y gets its own fresh secondary-only hostile. The original hostile2
    // has already acquired a healer reference during earlier fan-out trials.
    Creature* f56ySecondaryOnlyHostile = nullptr;
    Creature* f56zSecondaryOnlyHostile = nullptr;
    Creature* f56abSecondaryOnlyHostile = nullptr;
    Creature* f56acSecondaryOnlyHostile = nullptr;
    Creature* f56adSecondaryOnlyHostile = nullptr;
    Creature* f56aeSecondaryOnlyHostile = nullptr;
    Creature* f56aeSecondaryTarget = nullptr;
    bool passed = false;
    bool scriptSlotRestored = false;
    bool actorAuraRestored = false;
    uint32 const oldAuraScriptId = auraSpellConst->ScriptId;

    uint32 const syntheticScriptId = sScriptMgr.GetScriptIdsCount();
    Script fixtureScript;
    fixtureScript.Name = "PartyBotNaturalPlayerAuraProcFixture";
    fixtureScript.GetAuraScript = &CreateSimulatorAuraProcScript;
    Script* const previousScript = ExchangeScriptForSimulator(
        syntheticScriptId, &fixtureScript);

    SpellEntry* auraSpell = const_cast<SpellEntry*>(auraSpellConst);
    auraSpell->ScriptId = syntheticScriptId;

    AuraProcFixtureState state;
    state.rootSpellId = RootHealSpellId;
    state.target = caster;
    s_auraProcFixtureState = &state;

    SpellCastResult castResult = SPELL_FAILED_ERROR;
    uint32 totalEffectiveGain = 0;
    uint32 rootGain = 0;
    float hostile0Delta = 0.0f;
    float hostile1Delta = 0.0f;
    float expectedPerReference = 0.0f;
    float combinedSharedThreatPerReference = 0.0f;
    float secondaryHostile0Delta = 0.0f;
    float secondaryHostile1Delta = 0.0f;
    float secondaryHostile2Delta = 0.0f;
    float secondaryHostile0Before = 0.0f;
    float secondaryHostile1Before = 0.0f;
    float secondaryHostile2Before = 0.0f;
    float secondaryExpectedPerReference = 0.0f;
    uint32 secondaryRefCount = 0;
    bool secondaryRefCoverage = false;
    bool secondaryUniqueRefCoverage = false;
    bool secondaryUniqueRefExcludedFromPrimary = false;
    bool secondaryUniqueThreatBaselineClean = false;
    bool f56hPassed = false;
    bool secondaryChildFanoutParity = false;
    bool exactChildRecipientSet = false;
    bool secondaryThreatParity = false;
    bool noFlatThreat = false;
    bool callbackParity = false;
    bool threatParity = false;
    bool hostileRefCoverage = false;
    bool allThreatRefsMatch = false;
    bool noPendingRootCast = false;
    bool f56fPassed = false;
    bool f56gPassed = false;
    bool f56wPassed = false;
    bool f56wScriptSlotRestored = false;
    bool f56wAuraRestored = false;
    bool f56wRejectedProcCallbacks = false;
    bool f56wRejectedSpellCallbacks = false;
    bool f56wRecoveryProcCallbacks = false;
    bool f56wRecoverySpellCallbacks = false;
    bool f56wRejectedThreatParity = false;
    bool f56wRecoveryThreatParity = false;
    bool f56wNoPendingRootCast = false;
    SpellCastResult f56wRejectedRootCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56wRecoveryRootCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56wRejectedChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56wRecoveryChildCastResult = SPELL_FAILED_ERROR;
    uint32 f56wHostileRefCount = 0;
    uint32 f56wRejectedRootHealGain = 0;
    uint32 f56wRejectedChildHealGain = 0;
    uint32 f56wRecoveryRootHealGain = 0;
    uint32 f56wRecoveryChildHealGain = 0;
    float f56wRejectedExpectedPerReference = 0.0f;
    float f56wRecoveryExpectedPerReference = 0.0f;
    float f56wRejectedHostile0Delta = 0.0f;
    float f56wRejectedHostile1Delta = 0.0f;
    float f56wRecoveryHostile0Delta = 0.0f;
    float f56wRecoveryHostile1Delta = 0.0f;
    AuraProcFixtureState f56wRejectedProcState;
    AuraProcFixtureState f56wRecoveryProcState;
    SpellScriptFixtureState f56wRejectedSpellState;
    SpellScriptFixtureState f56wRecoverySpellState;
    bool f56xPassed = false;
    bool f56xNoPendingRootCast = false;
    F56xTrialResult f56xSuppressedTrial;
    F56xTrialResult f56xRecoveryTrial;
    AuraProcFixtureState f56xSuppressedProcState;
    AuraProcFixtureState f56xRecoveryProcState;
    SpellScriptFixtureState f56xSuppressedSpellState;
    SpellScriptFixtureState f56xRecoverySpellState;
    bool f56yPassed = false;
    bool f56yNoPendingRootCast = false;
    bool f56yProcCallbacks = false;
    bool f56ySpellCallbacks = false;
    bool f56yThreatParity = false;
    bool f56yRecipientRowsUnchanged = false;
    bool f56ySecondaryOnlyUnique = false;
    uint32 f56yPrimaryHealGain = 0;
    uint32 f56yPrimaryChildHealGain = 0;
    uint32 f56ySecondaryChildHealGain = 0;
    uint32 f56yPrimaryRefCount = 0;
    uint32 f56ySecondaryRefCount = 0;
    float f56yPrimaryExpectedPerReference = 0.0f;
    float f56ySecondaryExpectedPerReference = 0.0f;
    float f56ySharedHostile0Delta = 0.0f;
    float f56ySharedHostile1Delta = 0.0f;
    float f56ySecondaryOnlyHostileDelta = 0.0f;
    float f56ySecondaryRecipientThreatDelta = 0.0f;
    SpellCastResult f56yRootCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56yPrimaryChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56ySecondaryChildCastResult = SPELL_FAILED_ERROR;
    AuraProcFixtureState f56yProcState;
    SpellScriptFixtureState f56ySpellState;
    bool f56zPassed = false;
    bool f56zNoPendingRootCast = false;
    bool f56zProcCallbacks = false;
    bool f56zSpellCallbacks = false;
    bool f56zThreatParity = false;
    bool f56zRecipientRowsUnchanged = false;
    uint32 f56zPrimaryRefCount = 0;
    uint32 f56zSecondaryRefCount = 0;
    uint32 f56zRootHealGain = 0;
    uint32 f56zFirstChildHealGain = 0;
    uint32 f56zRejectedSecondChildHealGain = 0;
    float f56zRootExpectedPerReference = 0.0f;
    float f56zFirstChildExpectedPerReference = 0.0f;
    float f56zSharedHostile0Delta = 0.0f;
    float f56zSharedHostile1Delta = 0.0f;
    float f56zSecondaryOnlyHostileDelta = 0.0f;
    float f56zSecondaryRecipientThreatDelta = 0.0f;
    SpellCastResult f56zRootCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56zFirstChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56zRejectedSecondChildCastResult = SPELL_FAILED_ERROR;
    AuraProcFixtureState f56zProcState;
    SpellScriptFixtureState f56zSpellState;
    bool f56aaPassed = false;
    bool f56aaNoPendingRootCast = false;
    bool f56aaProcCallbacks = false;
    bool f56aaSpellCallbacks = false;
    bool f56aaThreatParity = false;
    bool f56aaRecipientRowsUnchanged = false;
    bool f56aaSecondaryOnlyUnique = false;
    uint32 f56aaPrimaryRefCount = 0;
    uint32 f56aaSecondaryRefCount = 0;
    uint32 f56aaRootHealGain = 0;
    uint32 f56aaFirstChildHealGain = 0;
    uint32 f56aaRejectedMiddleChildHealGain = 0;
    uint32 f56aaFinalChildHealGain = 0;
    float f56aaRootExpectedPerReference = 0.0f;
    float f56aaFirstChildExpectedPerReference = 0.0f;
    float f56aaFinalChildExpectedPerReference = 0.0f;
    float f56aaSharedHostile0Delta = 0.0f;
    float f56aaSharedHostile1Delta = 0.0f;
    float f56aaSecondaryOnlyHostileDelta = 0.0f;
    float f56aaSecondaryRecipientThreatDelta = 0.0f;
    SpellCastResult f56aaRootCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56aaFirstChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56aaRejectedMiddleChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56aaFinalChildCastResult = SPELL_FAILED_ERROR;
    AuraProcFixtureState f56aaProcState;
    SpellScriptFixtureState f56aaSpellState;
    bool f56abPassed = false;
    bool f56abNoPendingRootCast = false;
    bool f56abProcCallbacks = false;
    bool f56abSpellCallbacks = false;
    bool f56abThreatParity = false;
    bool f56abRecipientRowsUnchanged = false;
    bool f56abSecondaryOnlyUnique = false;
    uint32 f56abPrimaryRefCount = 0;
    uint32 f56abSecondaryRefCount = 0;
    uint32 f56abRootHealGain = 0;
    uint32 f56abFirstChildHealGain = 0;
    uint32 f56abSuppressedMiddleChildHealGain = 0;
    uint32 f56abFinalChildHealGain = 0;
    float f56abRootExpectedPerReference = 0.0f;
    float f56abFirstChildExpectedPerReference = 0.0f;
    float f56abFinalChildExpectedPerReference = 0.0f;
    float f56abSharedHostile0Delta = 0.0f;
    float f56abSharedHostile1Delta = 0.0f;
    float f56abSecondaryOnlyHostileDelta = 0.0f;
    float f56abSecondaryRecipientThreatDelta = 0.0f;
    SpellCastResult f56abRootCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56abFirstChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56abSuppressedMiddleChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56abFinalChildCastResult = SPELL_FAILED_ERROR;
    AuraProcFixtureState f56abProcState;
    SpellScriptFixtureState f56abSpellState;
    bool f56adPassed = false;
    bool f56adNoPendingRootCast = false;
    bool f56adProcCallbacks = false;
    bool f56adSpellCallbacks = false;
    bool f56adThreatParity = false;
    bool f56adRecipientRowsUnchanged = false;
    bool f56adSecondaryOnlyUnique = false;
    uint32 f56adPrimaryRefCount = 0;
    uint32 f56adSecondaryRefCount = 0;
    uint32 f56adRootHealGain = 0;
    uint32 f56adFirstChildHealGain = 0;
    uint32 f56adSuppressedMiddleChildHealGain = 0;
    uint32 f56adFinalChildHealGain = 0;
    float f56adRootExpectedPerReference = 0.0f;
    float f56adFirstChildExpectedPerReference = 0.0f;
    float f56adFinalChildExpectedPerReference = 0.0f;
    float f56adSharedHostile0Delta = 0.0f;
    float f56adSharedHostile1Delta = 0.0f;
    float f56adSecondaryOnlyHostileDelta = 0.0f;
    float f56adSecondaryRecipientThreatDelta = 0.0f;
    SpellCastResult f56adRootCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56adFirstChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56adSuppressedMiddleChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56adFinalChildCastResult = SPELL_FAILED_ERROR;
    AuraProcFixtureState f56adProcState;
    SpellScriptFixtureState f56adSpellState;
    bool f56aePassed = false;
    bool f56aeNoPendingRootCast = false;
    bool f56aeProcCallbacks = false;
    bool f56aeSpellCallbacks = false;
    bool f56aeThreatParity = false;
    bool f56aeSecondaryOnlyUnique = false;
    bool f56aeSecondaryOnlyFinalPrimary = false;
    bool f56aeFinalPrimaryCoverage = false;
    bool f56aeTargetInvalidated = false;
    uint32 f56aePrimaryRefCount = 0;
    uint32 f56aeSecondaryRefCount = 0;
    uint32 f56aeFinalPrimaryRefCount = 0;
    uint32 f56aeUnexpectedSecondaryRefsRemoved = 0;
    uint32 f56aeRootHealGain = 0;
    uint32 f56aeFirstChildHealGain = 0;
    uint32 f56aeSecondChildHealGain = 0;
    uint32 f56aeInvalidatedChildHealGain = 0;
    uint32 f56aeFinalChildHealGain = 0;
    float f56aeRootExpectedPerReference = 0.0f;
    float f56aeFirstChildExpectedPerReference = 0.0f;
    float f56aeSecondChildExpectedPerReference = 0.0f;
    float f56aeFinalChildExpectedPerReference = 0.0f;
    float f56aeSharedHostile0Delta = 0.0f;
    float f56aeSharedHostile1Delta = 0.0f;
    float f56aeSecondaryOnlyHostileDelta = 0.0f;
    SpellCastResult f56aeRootCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56aeFirstChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56aeSecondChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56aeInvalidatedChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56aeFinalChildCastResult = SPELL_FAILED_ERROR;
    AuraProcFixtureState f56aeProcState;
    SpellScriptFixtureState f56aeSpellState;
    uint32 f56adRejectedSecondChildHealGain = 0;
    SpellCastResult f56adRejectedSecondChildCastResult = SPELL_FAILED_ERROR;
    bool f56acPassed = false;
    bool f56acNoPendingRootCast = false;
    bool f56acProcCallbacks = false;
    bool f56acSpellCallbacks = false;
    bool f56acReferencesReady = false;
    bool f56acReferenceRemoved = false;
    bool f56acThreatParity = false;
    bool f56acRecipientRowsReconciled = false;
    uint32 f56acPrimaryRefCount = 0;
    uint32 f56acInitialSecondaryRefCount = 0;
    uint32 f56acFinalSecondaryRefCount = 0;
    uint32 f56acRootHealGain = 0;
    uint32 f56acFirstChildHealGain = 0;
    uint32 f56acSuppressedMiddleChildHealGain = 0;
    uint32 f56acFinalChildHealGain = 0;
    float f56acRootExpectedPerReference = 0.0f;
    float f56acFirstChildExpectedPerReference = 0.0f;
    float f56acFinalChildExpectedPerReference = 0.0f;
    float f56acSharedHostile0Delta = 0.0f;
    float f56acSharedHostile1Delta = 0.0f;
    float f56acRemovedHostileHealerThreatDelta = 0.0f;
    float f56acRemovedRecipientThreatBefore = 0.0f;
    float f56acRemovedRecipientThreatAfter = 0.0f;
    SpellCastResult f56acRootCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56acFirstChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56acSuppressedMiddleChildCastResult = SPELL_FAILED_ERROR;
    SpellCastResult f56acFinalChildCastResult = SPELL_FAILED_ERROR;
    AuraProcFixtureState f56acProcState;
    SpellScriptFixtureState f56acSpellState;
    uint32 hostileRefCount = 0;
    struct HostileThreatSnapshot
    {
        Unit* hostile = nullptr;
        float threatBefore = 0.0f;
    };
    std::vector<HostileThreatSnapshot> hostileThreatSnapshots;
    std::vector<HostileThreatSnapshot> secondaryThreatSnapshots;

    do
    {
        auraSource = map.SummonCreature(
            creatureEntry, 2.0f, 6.0f, 0.0f, 0.0f);
        hostile0 = map.SummonCreature(
            creatureEntry, 4.0f, 6.0f, 0.0f, 0.0f);
        hostile1 = map.SummonCreature(
            creatureEntry, 6.0f, 6.0f, 0.0f, 0.0f);
        hostile2 = map.SummonCreature(
            creatureEntry, 10.0f, 6.0f, 0.0f, 0.0f);
        secondaryTarget = map.SummonCreature(
            creatureEntry, 8.0f, 6.0f, 0.0f, 0.0f);
        if (!auraSource || !hostile0 || !hostile1 || !hostile2 || !secondaryTarget)
            break;

        auraSource->SetFactionTemplateId(caster->GetFactionTemplateId());
        secondaryTarget->SetFactionTemplateId(caster->GetFactionTemplateId());
        hostile0->SetFactionTemplateId(hostileFaction);
        hostile1->SetFactionTemplateId(hostileFaction);
        hostile2->SetFactionTemplateId(hostileFaction);
        auraSource->SetLevel(60);
        secondaryTarget->SetLevel(60);
        hostile0->SetLevel(60);
        hostile1->SetLevel(60);
        hostile2->SetLevel(60);

        caster->SetMaxHealth(5000);
        caster->SetHealth(1);
        secondaryTarget->SetMaxHealth(5000);
        secondaryTarget->SetHealth(1);
        hostile0->SetInCombatWith(caster);
        hostile1->SetInCombatWith(caster);
        hostile0->AddThreat(caster, 100.0f);
        hostile1->AddThreat(caster, 100.0f);
        // Core heal assist adds threat to the real caster (healer), not to the
        // healed target. Reuse these two hostile ThreatManagers for both
        // recipients so the Player's full ref denominator stays unchanged.
        hostile0->SetInCombatWith(secondaryTarget);
        hostile1->SetInCombatWith(secondaryTarget);
        hostile0->AddThreat(secondaryTarget, 100.0f);
        hostile1->AddThreat(secondaryTarget, 100.0f);
        // A third hostile reference belongs only to the secondary recipient.
        // Its healer threat must contain only that recipient's Heal share.
        hostile2->SetInCombatWith(secondaryTarget);
        hostile2->AddThreat(secondaryTarget, 100.0f);

        float const hostile0Before = hostile0->GetThreatManager().getThreat(caster);
        float const hostile1Before = hostile1->GetThreatManager().getThreat(caster);
        secondaryHostile0Before = hostile0->GetThreatManager().getThreat(caster);
        secondaryHostile1Before = hostile1->GetThreatManager().getThreat(caster);
        secondaryHostile2Before = hostile2->GetThreatManager().getThreat(caster);
        secondaryUniqueThreatBaselineClean = secondaryHostile2Before <= 0.01f;
        if (hostile0Before <= 0.0f || hostile1Before <= 0.0f ||
            secondaryHostile0Before <= 0.0f || secondaryHostile1Before <= 0.0f ||
            !secondaryUniqueThreatBaselineClean)
            break;

        bool sawSecondaryHostile0 = false;
        bool sawSecondaryHostile1 = false;
        bool sawSecondaryHostile2 = false;
        for (auto* ref = secondaryTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            secondaryThreatSnapshots.push_back({
                hostile, hostile->GetThreatManager().getThreat(caster)});
            sawSecondaryHostile0 = sawSecondaryHostile0 || hostile == hostile0;
            sawSecondaryHostile1 = sawSecondaryHostile1 || hostile == hostile1;
            sawSecondaryHostile2 = sawSecondaryHostile2 || hostile == hostile2;
        }
        secondaryRefCount = static_cast<uint32>(secondaryThreatSnapshots.size());
        secondaryRefCoverage =
            secondaryRefCount == secondaryTarget->GetHostileRefManager().getSize() &&
            secondaryRefCount == 3 && sawSecondaryHostile0 &&
            sawSecondaryHostile1 && sawSecondaryHostile2;
        secondaryUniqueRefCoverage = sawSecondaryHostile2;
        if (!secondaryRefCoverage)
            break;

        // Heal threat is divided over the recipient's complete live
        // HostileRefManager, which can include references established by the
        // outer LOS fixture before F56f starts. Snapshot every reference and
        // require the two references created here to be part of that set.
        bool sawHostile0 = false;
        bool sawHostile1 = false;
        for (auto* ref = caster->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;

            hostileThreatSnapshots.push_back({
                hostile, hostile->GetThreatManager().getThreat(caster)});
            sawHostile0 = sawHostile0 || hostile == hostile0;
            sawHostile1 = sawHostile1 || hostile == hostile1;
        }
        hostileRefCount = static_cast<uint32>(hostileThreatSnapshots.size());
        hostileRefCoverage =
            hostileRefCount == caster->GetHostileRefManager().getSize() &&
            hostileRefCount >= 2 && sawHostile0 && sawHostile1;
        secondaryUniqueRefExcludedFromPrimary = true;
        for (HostileThreatSnapshot const& snapshot : hostileThreatSnapshots)
            if (snapshot.hostile == hostile2)
                secondaryUniqueRefExcludedFromPrimary = false;
        secondaryUniqueRefCoverage =
            secondaryUniqueRefCoverage && secondaryUniqueRefExcludedFromPrimary &&
            secondaryUniqueThreatBaselineClean;
        if (!hostileRefCoverage || !secondaryRefCoverage ||
            !secondaryUniqueRefCoverage)
            break;

        // The AuraScript is attached to a real in-world Player. Applying it
        // from another friendly actor avoids Core's just-applied-aura proc
        // suppression for the current caster at this same simulator tick.
        SpellAuraHolder* aura = caster->AddAura(
            SimulatorAuraSpellId, 0, auraSource);
        if (!aura || !caster->HasAura(SimulatorAuraSpellId))
            break;
        state.scriptAttached = aura->GetAuraScript() != nullptr;
        if (!state.scriptAttached)
            break;
        state.secondaryChildTarget = secondaryTarget;

        uint32 const healthBefore = caster->GetHealth();
        state.targetHealthBeforeRoot = healthBefore;

        // This is intentionally a normal, non-triggered Player cast. Core's
        // Spell::DoAllEffectOnTarget must naturally produce ProcSystemArguments;
        // this fixture does not call ProcDamageAndSpell or DealHeal itself.
        castResult = caster->CastSpell(caster, rootSpellConst, false);
        if (castResult != SPELL_CAST_OK)
            break;

        // This Player is deliberately isolated from Map's active-object
        // update list. SPELL_CAST_OK only queued a Core SpellEvent; drive the
        // Player's own Unit::Update so m_Events executes the real spell before
        // UpdatePendingProcs drains its natural helpful proc. A second update
        // covers a proc deferred beyond the first Player tick. Triggered child
        // casts from OnProc retain their normal Core execution semantics.
        uint32 const procDelay = sWorld.getConfig(CONFIG_UINT32_SPELL_PROC_DELAY);
        uint32 const playerUpdateMs = procDelay + 250;
        caster->Update(playerUpdateMs, playerUpdateMs);
        caster->Update(playerUpdateMs, playerUpdateMs);

        // Healing/proc deltas prove effects occurred; also require Core to
        // have removed the completed non-triggered root cast from the Player's
        // active non-melee spell slots before the fixture tears down its aura.
        noPendingRootCast = !caster->IsNonMeleeSpellCasted(false);

        uint32 const healthAfter = caster->GetHealth();
        totalEffectiveGain = healthAfter > healthBefore
            ? healthAfter - healthBefore : 0;
        rootGain = totalEffectiveGain >= state.childEffectiveGain
            ? totalEffectiveGain - state.childEffectiveGain : 0;
        state.rootEffectiveGain = rootGain;

        hostile0Delta =
            hostile0->GetThreatManager().getThreat(caster) - hostile0Before;
        hostile1Delta =
            hostile1->GetThreatManager().getThreat(caster) - hostile1Before;

        SpellThreatEntry const* rootThreat =
            sSpellMgr.GetSpellThreatEntry(RootHealSpellId);
        SpellThreatEntry const* childThreat =
            sSpellMgr.GetSpellThreatEntry(ChildHealSpellId);
        noFlatThreat =
            (!rootThreat || rootThreat->threat == 0) &&
            (!childThreat || childThreat->threat == 0);

        float const classThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        float const totalThreat = classThreatModifier *
            (static_cast<float>(rootGain) *
                sSpellMgr.GetSpellThreatMultiplier(rootSpellConst) +
             static_cast<float>(state.childEffectiveGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst));
        expectedPerReference = hostileRefCount
            ? totalThreat / static_cast<float>(hostileRefCount)
            : 0.0f;

        secondaryExpectedPerReference = secondaryRefCount
            ? 0.5f * static_cast<float>(state.secondaryChildEffectiveGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                static_cast<float>(secondaryRefCount)
            : 0.0f;
        combinedSharedThreatPerReference =
            expectedPerReference + secondaryExpectedPerReference;

        // Core records assist threat against the real caster. The two
        // hostile actors are references on both healed recipients, so their
        // final threat delta is the Player's full-set share plus the
        // secondary recipient's independent two-reference share.
        allThreatRefsMatch = hostileRefCoverage && expectedPerReference > 0.0f;
        for (HostileThreatSnapshot const& snapshot : hostileThreatSnapshots)
        {
            float expected = expectedPerReference;
            if (snapshot.hostile == hostile0 || snapshot.hostile == hostile1)
                expected += secondaryExpectedPerReference;
            if (snapshot.hostile == hostile2)
                allThreatRefsMatch = false;
            float const delta = snapshot.hostile->GetThreatManager().getThreat(caster) -
                snapshot.threatBefore;
            if (!Near(delta, expected))
                allThreatRefsMatch = false;
        }

        secondaryChildFanoutParity =
            state.secondaryChildTarget == secondaryTarget &&
            state.secondaryChildCastResult == SPELL_CAST_OK &&
            state.secondaryChildEffectiveGain > 0 &&
            secondaryRefCoverage;
        exactChildRecipientSet =
            state.primaryChildTarget == caster &&
            state.secondaryChildTarget == secondaryTarget &&
            state.childCastResult == SPELL_CAST_OK &&
            state.childEffectiveGain > 0 &&
            state.secondaryChildCastResult == SPELL_CAST_OK &&
            state.secondaryChildEffectiveGain > 0;
        secondaryThreatParity = secondaryRefCoverage &&
            secondaryExpectedPerReference > 0.0f;
        secondaryHostile0Delta =
            hostile0->GetThreatManager().getThreat(caster) -
            secondaryHostile0Before;
        secondaryHostile1Delta =
            hostile1->GetThreatManager().getThreat(caster) -
            secondaryHostile1Before;
        secondaryHostile2Delta =
            hostile2->GetThreatManager().getThreat(caster) -
            secondaryHostile2Before;
        for (HostileThreatSnapshot const& snapshot : secondaryThreatSnapshots)
        {
            float expected = secondaryExpectedPerReference;
            if (snapshot.hostile == hostile0 || snapshot.hostile == hostile1)
                expected += expectedPerReference;
            float const delta =
                snapshot.hostile->GetThreatManager().getThreat(caster) -
                snapshot.threatBefore;
            if (!Near(delta, expected))
                secondaryThreatParity = false;
        }
        f56hPassed =
            secondaryRefCoverage &&
            secondaryUniqueRefCoverage &&
            secondaryUniqueRefExcludedFromPrimary &&
            secondaryUniqueThreatBaselineClean &&
            Near(secondaryHostile2Delta, secondaryExpectedPerReference) &&
            Near(secondaryHostile0Delta, combinedSharedThreatPerReference) &&
            Near(secondaryHostile1Delta, combinedSharedThreatPerReference) &&
            secondaryThreatParity;

        callbackParity =
            state.scriptAttached &&
            state.rootCastEndCheckProcCount == 1 &&
            state.rootCheckProcCount == 2 &&
            state.rootAttackerCheckProcCount == 1 &&
            state.rootRecipientCheckProcCount == 1 &&
            // A triggered child must not recursively enter the proc pipeline.
            state.childCheckProcCount == 0 &&
            state.onProcCount == 1 &&
            state.childCastResult == SPELL_CAST_OK &&
            rootGain > 0 &&
            state.childEffectiveGain > 0 &&
            totalEffectiveGain == rootGain + state.childEffectiveGain;
        threatParity =
            noFlatThreat &&
            hostileRefCoverage &&
            allThreatRefsMatch &&
            Near(hostile0Delta, combinedSharedThreatPerReference) &&
            Near(hostile1Delta, combinedSharedThreatPerReference);

        f56fPassed =
            castResult == SPELL_CAST_OK &&
            noPendingRootCast &&
            totalEffectiveGain > 0 &&
            callbackParity &&
            threatParity;
        f56gPassed =
            secondaryChildFanoutParity &&
            exactChildRecipientSet &&
            secondaryThreatParity;
        passed = f56fPassed && f56gPassed && f56hPassed;


        // F56w covers the natural Player AuraScript path rather than the
        // Flash-of-Light ScriptEffect path: reject its triggered Lesser Heal
        // child in the real SpellScript OnCheckCast callback, then require a
        // fresh independent Player root/proc to execute both heals normally.
        SpellEntry* const f56wChildSpell =
            const_cast<SpellEntry*>(childSpellConst);
        uint32 const f56wOldChildScriptId = f56wChildSpell->ScriptId;
        // The natural AuraScript fixture already occupies GetScriptIdsCount().
        // ExchangeScript replaces an existing slot; it does not allocate one.
        // Give the child SpellScript a distinct slot so it cannot displace the
        // AuraScript responsible for generating the natural Player proc.
        uint32 const f56wSyntheticChildScriptId =
            sScriptMgr.GetScriptIdsCount() + 1;
        Script f56wChildFixtureScript;
        f56wChildFixtureScript.Name = "PartyBotNaturalAuraChildHealSpellFixture";
        f56wChildFixtureScript.GetSpellScript = &CreateSimulatorSpellScript;
        Script* const f56wPreviousChildScript = ExchangeScriptForSimulator(
            f56wSyntheticChildScriptId, &f56wChildFixtureScript);
        f56wChildSpell->ScriptId = f56wSyntheticChildScriptId;

        auto f56wCaptureHostileRefs = [&]() -> bool
        {
            hostileThreatSnapshots.clear();
            bool sawHostile0 = false;
            bool sawHostile1 = false;
            for (auto* ref = caster->GetHostileRefManager().getFirst();
                 ref; ref = ref->next())
            {
                ThreatManager* threatManager = ref->getSource();
                Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
                if (!hostile || !hostile->IsInWorld())
                    return false;

                hostileThreatSnapshots.push_back({
                    hostile, hostile->GetThreatManager().getThreat(caster)});
                sawHostile0 = sawHostile0 || hostile == hostile0;
                sawHostile1 = sawHostile1 || hostile == hostile1;
            }
            f56wHostileRefCount =
                static_cast<uint32>(hostileThreatSnapshots.size());
            return f56wHostileRefCount ==
                    caster->GetHostileRefManager().getSize() &&
                f56wHostileRefCount >= 2 && sawHostile0 && sawHostile1;
        };

        auto f56wAllThreatRefsMatch = [&](float expectedPerReference) -> bool
        {
            if (!std::isfinite(expectedPerReference) ||
                expectedPerReference <= 0.0f ||
                hostileThreatSnapshots.empty())
                return false;

            for (HostileThreatSnapshot const& snapshot : hostileThreatSnapshots)
            {
                if (!snapshot.hostile || !snapshot.hostile->IsInWorld())
                    return false;
                float const delta =
                    snapshot.hostile->GetThreatManager().getThreat(caster) -
                    snapshot.threatBefore;
                if (!Near(delta, expectedPerReference))
                    return false;
            }
            return true;
        };

        // First natural root: the parent self-heal is valid, but the
        // AuraScript-triggered Lesser Heal child is rejected before Start or
        // effects. Its heal contribution and its share of assist threat must
        // both remain zero.
        caster->RemoveAurasDueToSpell(SimulatorAuraSpellId);
        f56wRejectedProcState = AuraProcFixtureState();
        f56wRejectedProcState.rootSpellId = RootHealSpellId;
        f56wRejectedProcState.target = caster;
        s_auraProcFixtureState = &f56wRejectedProcState;
        SpellAuraHolder* f56wRejectedAura =
            caster->AddAura(SimulatorAuraSpellId, 0, auraSource);
        f56wRejectedProcState.scriptAttached =
            f56wRejectedAura && f56wRejectedAura->GetAuraScript() != nullptr;
        f56wRejectedSpellState = SpellScriptFixtureState();
        f56wRejectedSpellState.rejectNextCast = true;
        s_spellScriptFixtureState = &f56wRejectedSpellState;
        caster->RemoveAllCooldowns();
        caster->ResetGCD(rootSpellConst);
        caster->SetHealth(1);
        bool const f56wRejectedRefsReady = f56wCaptureHostileRefs();
        float const f56wRejectedHostile0Before =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56wRejectedHostile1Before =
            hostile1->GetThreatManager().getThreat(caster);
        f56wRejectedRootCastResult =
            caster->CastSpell(caster, rootSpellConst, false);
        caster->Update(playerUpdateMs, playerUpdateMs);
        caster->Update(playerUpdateMs, playerUpdateMs);
        uint32 const f56wRejectedHealthAfter = caster->GetHealth();
        f56wRejectedRootHealGain = f56wRejectedHealthAfter > 1
            ? f56wRejectedHealthAfter - 1 : 0;
        f56wRejectedChildHealGain =
            f56wRejectedProcState.childEffectiveGain;
        f56wRejectedChildCastResult =
            f56wRejectedProcState.childCastResult;
        f56wRejectedHostile0Delta =
            hostile0->GetThreatManager().getThreat(caster) -
            f56wRejectedHostile0Before;
        f56wRejectedHostile1Delta =
            hostile1->GetThreatManager().getThreat(caster) -
            f56wRejectedHostile1Before;
        float const f56wClassThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        f56wRejectedExpectedPerReference = f56wHostileRefCount
            ? f56wClassThreatModifier *
                static_cast<float>(f56wRejectedRootHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(rootSpellConst) /
                static_cast<float>(f56wHostileRefCount)
            : 0.0f;
        f56wRejectedThreatParity =
            noFlatThreat &&
            f56wRejectedRefsReady &&
            f56wRejectedChildHealGain == 0 &&
            f56wAllThreatRefsMatch(f56wRejectedExpectedPerReference);
        f56wRejectedProcCallbacks =
            f56wRejectedProcState.scriptAttached &&
            f56wRejectedProcState.rootCastEndCheckProcCount == 1 &&
            f56wRejectedProcState.rootCheckProcCount == 2 &&
            f56wRejectedProcState.rootAttackerCheckProcCount == 1 &&
            f56wRejectedProcState.rootRecipientCheckProcCount == 1 &&
            f56wRejectedProcState.childCheckProcCount == 0 &&
            f56wRejectedProcState.onProcCount == 1;
        f56wRejectedSpellCallbacks =
            f56wRejectedSpellState.factoryCount == 1 &&
            f56wRejectedSpellState.initCount == 1 &&
            f56wRejectedSpellState.checkCount == 1 &&
            f56wRejectedSpellState.acceptedCheckCount == 0 &&
            f56wRejectedSpellState.rejectedCheckCount == 1 &&
            f56wRejectedSpellState.successfulStartCount == 0 &&
            f56wRejectedSpellState.onCastCount == 0 &&
            f56wRejectedSpellState.effectExecuteCount == 0 &&
            f56wRejectedSpellState.effectIndexZeroCount == 0 &&
            f56wRejectedSpellState.hitCount == 0 &&
            f56wRejectedSpellState.afterHitCount == 0 &&
            f56wRejectedSpellState.successfulFinishCount == 0;

        // Fresh aura/proc and SpellScript state: a new ordinary Player cast
        // must again run its natural AuraScript and complete both Core heals.
        caster->RemoveAurasDueToSpell(SimulatorAuraSpellId);
        f56wRecoveryProcState = AuraProcFixtureState();
        f56wRecoveryProcState.rootSpellId = RootHealSpellId;
        f56wRecoveryProcState.target = caster;
        s_auraProcFixtureState = &f56wRecoveryProcState;
        SpellAuraHolder* f56wRecoveryAura =
            caster->AddAura(SimulatorAuraSpellId, 0, auraSource);
        f56wRecoveryProcState.scriptAttached =
            f56wRecoveryAura && f56wRecoveryAura->GetAuraScript() != nullptr;
        f56wRecoverySpellState = SpellScriptFixtureState();
        s_spellScriptFixtureState = &f56wRecoverySpellState;
        caster->RemoveAllCooldowns();
        caster->ResetGCD(rootSpellConst);
        caster->SetHealth(1);
        bool const f56wRecoveryRefsReady = f56wCaptureHostileRefs();
        float const f56wRecoveryHostile0Before =
            hostile0->GetThreatManager().getThreat(caster);
        float const f56wRecoveryHostile1Before =
            hostile1->GetThreatManager().getThreat(caster);
        f56wRecoveryRootCastResult =
            caster->CastSpell(caster, rootSpellConst, false);
        caster->Update(playerUpdateMs, playerUpdateMs);
        caster->Update(playerUpdateMs, playerUpdateMs);
        uint32 const f56wRecoveryHealthAfter = caster->GetHealth();
        uint32 const f56wRecoveryTotalHealGain = f56wRecoveryHealthAfter > 1
            ? f56wRecoveryHealthAfter - 1 : 0;
        f56wRecoveryChildHealGain =
            f56wRecoveryProcState.childEffectiveGain;
        f56wRecoveryRootHealGain =
            f56wRecoveryTotalHealGain >= f56wRecoveryChildHealGain
                ? f56wRecoveryTotalHealGain - f56wRecoveryChildHealGain : 0;
        f56wRecoveryChildCastResult =
            f56wRecoveryProcState.childCastResult;
        f56wRecoveryHostile0Delta =
            hostile0->GetThreatManager().getThreat(caster) -
            f56wRecoveryHostile0Before;
        f56wRecoveryHostile1Delta =
            hostile1->GetThreatManager().getThreat(caster) -
            f56wRecoveryHostile1Before;
        float const f56wRecoveryTotalThreat =
            f56wClassThreatModifier *
            (static_cast<float>(f56wRecoveryRootHealGain) *
                 sSpellMgr.GetSpellThreatMultiplier(rootSpellConst) +
             static_cast<float>(f56wRecoveryChildHealGain) *
                 sSpellMgr.GetSpellThreatMultiplier(childSpellConst));
        f56wRecoveryExpectedPerReference = f56wHostileRefCount
            ? f56wRecoveryTotalThreat /
                static_cast<float>(f56wHostileRefCount)
            : 0.0f;
        f56wRecoveryThreatParity =
            noFlatThreat &&
            f56wRecoveryRefsReady &&
            f56wRecoveryRootHealGain > 0 &&
            f56wRecoveryChildHealGain > 0 &&
            f56wAllThreatRefsMatch(f56wRecoveryExpectedPerReference);
        f56wRecoveryProcCallbacks =
            f56wRecoveryProcState.scriptAttached &&
            f56wRecoveryProcState.rootCastEndCheckProcCount == 1 &&
            f56wRecoveryProcState.rootCheckProcCount == 2 &&
            f56wRecoveryProcState.rootAttackerCheckProcCount == 1 &&
            f56wRecoveryProcState.rootRecipientCheckProcCount == 1 &&
            f56wRecoveryProcState.childCheckProcCount == 0 &&
            f56wRecoveryProcState.onProcCount == 1 &&
            f56wRecoveryProcState.childCastResult == SPELL_CAST_OK;
        f56wRecoverySpellCallbacks =
            f56wRecoverySpellState.factoryCount == 1 &&
            f56wRecoverySpellState.initCount == 1 &&
            f56wRecoverySpellState.checkCount == 1 &&
            f56wRecoverySpellState.acceptedCheckCount == 1 &&
            f56wRecoverySpellState.rejectedCheckCount == 0 &&
            f56wRecoverySpellState.successfulStartCount == 1 &&
            f56wRecoverySpellState.onCastCount == 1 &&
            f56wRecoverySpellState.effectExecuteCount == 1 &&
            f56wRecoverySpellState.effectIndexZeroCount == 1 &&
            f56wRecoverySpellState.hitCount == 1 &&
            f56wRecoverySpellState.afterHitCount == 1 &&
            f56wRecoverySpellState.successfulFinishCount == 1;
        f56wNoPendingRootCast = !caster->IsNonMeleeSpellCasted(false);

        // F56x extends the natural Player AuraScript path through a later
        // child boundary: allow the triggered Lesser Heal through CheckCast,
        // suppress its actual Heal effect in OnEffectExecute, then prove a
        // fresh Player root/proc completes both heals without inherited veto.
        auto f56xRunTrial = [&](
            AuraProcFixtureState& procState,
            SpellScriptFixtureState& spellState,
            bool suppressChildEffect) -> F56xTrialResult
        {
            F56xTrialResult result;
            caster->RemoveAurasDueToSpell(SimulatorAuraSpellId);
            procState = AuraProcFixtureState();
            procState.rootSpellId = RootHealSpellId;
            procState.target = caster;
            s_auraProcFixtureState = &procState;
            SpellAuraHolder* aura =
                caster->AddAura(SimulatorAuraSpellId, 0, auraSource);
            procState.scriptAttached =
                aura && aura->GetAuraScript() != nullptr;

            spellState = SpellScriptFixtureState();
            spellState.suppressEffect = suppressChildEffect;
            s_spellScriptFixtureState = &spellState;

            caster->RemoveAllCooldowns();
            caster->ResetGCD(rootSpellConst);
            caster->SetHealth(1);
            result.refsReady = f56wCaptureHostileRefs();
            float const hostile0Before =
                hostile0->GetThreatManager().getThreat(caster);
            float const hostile1Before =
                hostile1->GetThreatManager().getThreat(caster);

            result.rootCastResult =
                caster->CastSpell(caster, rootSpellConst, false);
            caster->Update(playerUpdateMs, playerUpdateMs);
            caster->Update(playerUpdateMs, playerUpdateMs);

            uint32 const healthAfter = caster->GetHealth();
            uint32 const totalHealGain = healthAfter > 1 ? healthAfter - 1 : 0;
            result.childHealGain = procState.childEffectiveGain;
            result.rootHealGain = totalHealGain >= result.childHealGain
                ? totalHealGain - result.childHealGain : 0;
            result.childCastResult = procState.childCastResult;
            result.hostile0Delta =
                hostile0->GetThreatManager().getThreat(caster) - hostile0Before;
            result.hostile1Delta =
                hostile1->GetThreatManager().getThreat(caster) - hostile1Before;
            result.hostileRefCount = f56wHostileRefCount;

            float const classThreatModifier =
                caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
            float const rootThreat =
                classThreatModifier *
                static_cast<float>(result.rootHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(rootSpellConst);
            float const childThreat =
                classThreatModifier *
                static_cast<float>(result.childHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst);
            float const totalThreat = rootThreat + childThreat;
            result.expectedPerReference = result.hostileRefCount
                ? totalThreat / static_cast<float>(result.hostileRefCount)
                : 0.0f;

            result.procCallbacks =
                procState.scriptAttached &&
                procState.rootCastEndCheckProcCount == 1 &&
                procState.rootCheckProcCount == 2 &&
                procState.rootAttackerCheckProcCount == 1 &&
                procState.rootRecipientCheckProcCount == 1 &&
                procState.childCheckProcCount == 0 &&
                procState.onProcCount == 1 &&
                procState.childCastResult == SPELL_CAST_OK;
            result.spellCallbacks =
                spellState.factoryCount == 1 &&
                spellState.initCount == 1 &&
                spellState.checkCount == 1 &&
                spellState.acceptedCheckCount == 1 &&
                spellState.rejectedCheckCount == 0 &&
                spellState.successfulStartCount == 1 &&
                spellState.onCastCount == 1 &&
                spellState.effectExecuteCount == 1 &&
                spellState.effectIndexZeroCount == 1 &&
                spellState.suppressedEffectCount ==
                    (suppressChildEffect ? 1u : 0u) &&
                // A direct Heal's OnHit is reached only when Core actually
                // calculates a Heal amount. If OnEffectExecute vetoes the
                // effect, HandleEffects returns before SpellEffects dispatch,
                // so OnHit is correctly absent while OnAfterHit/finish remain.
                spellState.hitCount == (suppressChildEffect ? 0u : 1u) &&
                spellState.afterHitCount == 1 &&
                spellState.successfulFinishCount == 1;
            result.threatParity =
                noFlatThreat &&
                result.refsReady &&
                result.expectedPerReference > 0.0f &&
                f56wAllThreatRefsMatch(result.expectedPerReference);
            result.noPendingRootCast =
                !caster->IsNonMeleeSpellCasted(false);
            return result;
        };

        f56xSuppressedTrial = f56xRunTrial(
            f56xSuppressedProcState, f56xSuppressedSpellState, true);
        f56xRecoveryTrial = f56xRunTrial(
            f56xRecoveryProcState, f56xRecoverySpellState, false);
        f56xNoPendingRootCast =
            f56xSuppressedTrial.noPendingRootCast &&
            f56xRecoveryTrial.noPendingRootCast;
        f56xPassed =
            f56xSuppressedTrial.rootCastResult == SPELL_CAST_OK &&
            f56xSuppressedTrial.childCastResult == SPELL_CAST_OK &&
            f56xSuppressedTrial.rootHealGain > 0 &&
            f56xSuppressedTrial.childHealGain == 0 &&
            f56xSuppressedTrial.procCallbacks &&
            f56xSuppressedTrial.spellCallbacks &&
            f56xSuppressedTrial.threatParity &&
            f56xRecoveryTrial.rootCastResult == SPELL_CAST_OK &&
            f56xRecoveryTrial.childCastResult == SPELL_CAST_OK &&
            f56xRecoveryTrial.rootHealGain > 0 &&
            f56xRecoveryTrial.childHealGain > 0 &&
            f56xRecoveryTrial.procCallbacks &&
            f56xRecoveryTrial.spellCallbacks &&
            f56xRecoveryTrial.threatParity &&
            f56xNoPendingRootCast;
        passed = passed && f56xPassed;

        // F56y verifies sibling isolation inside one natural AuraScript OnProc:
        // the first child (Player recipient) is rejected at CheckCast, but the
        // second child (distinct Creature recipient) must still complete.
        // Earlier fan-out trials have legitimately added the healer to hostile2's
        // threat rows, so create a new hostile that belongs only to secondaryTarget.
        f56ySecondaryOnlyHostile = map.SummonCreature(
            creatureEntry, 12.0f, 6.0f, 0.0f, 0.0f);
        if (!f56ySecondaryOnlyHostile)
            break;
        f56ySecondaryOnlyHostile->SetFactionTemplateId(hostileFaction);
        f56ySecondaryOnlyHostile->SetLevel(60);
        f56ySecondaryOnlyHostile->SetInCombatWith(secondaryTarget);
        f56ySecondaryOnlyHostile->AddThreat(secondaryTarget, 100.0f);

        f56yProcState = AuraProcFixtureState();
        f56yProcState.rootSpellId = RootHealSpellId;
        f56yProcState.target = caster;
        f56yProcState.secondaryChildTarget = secondaryTarget;
        s_auraProcFixtureState = &f56yProcState;

        caster->RemoveAurasDueToSpell(SimulatorAuraSpellId);
        SpellAuraHolder* f56yAura =
            caster->AddAura(SimulatorAuraSpellId, 0, auraSource);
        f56yProcState.scriptAttached =
            f56yAura && f56yAura->GetAuraScript() != nullptr;

        f56ySpellState = SpellScriptFixtureState();
        f56ySpellState.rejectNextCast = true;
        s_spellScriptFixtureState = &f56ySpellState;

        caster->RemoveAllCooldowns();
        caster->ResetGCD(rootSpellConst);
        caster->SetHealth(1);
        secondaryTarget->SetHealth(1);

        struct F56yThreatSnapshot
        {
            Unit* hostile;
            float healerThreatBefore;
            float secondaryRecipientThreatBefore;
            bool primary;
            bool secondary;
        };
        std::vector<F56yThreatSnapshot> f56yThreatSnapshots;
        uint32 f56ySecondaryObservedRefCount = 0;
        bool f56ySecondaryUniqueOnly = false;
        bool f56ySawPrimaryHostile0 = false;
        bool f56ySawPrimaryHostile1 = false;
        bool f56ySawSecondaryHostile0 = false;
        bool f56ySawSecondaryHostile1 = false;
        bool f56ySawSecondaryHostile2 = false;
        bool f56ySawSecondaryOnlyHostile = false;

        for (auto* ref = caster->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;

            f56yThreatSnapshots.push_back({
                hostile,
                threatManager->getThreat(caster),
                threatManager->getThreat(secondaryTarget),
                true,
                false});
            f56ySawPrimaryHostile0 =
                f56ySawPrimaryHostile0 || hostile == hostile0;
            f56ySawPrimaryHostile1 =
                f56ySawPrimaryHostile1 || hostile == hostile1;
        }
        f56yPrimaryRefCount =
            static_cast<uint32>(f56yThreatSnapshots.size());

        for (auto* ref = secondaryTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ++f56ySecondaryObservedRefCount;
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;

            bool alreadyCaptured = false;
            for (F56yThreatSnapshot& snapshot : f56yThreatSnapshots)
            {
                if (snapshot.hostile == hostile)
                {
                    snapshot.secondary = true;
                    alreadyCaptured = true;
                    break;
                }
            }
            if (!alreadyCaptured)
            {
                f56yThreatSnapshots.push_back({
                    hostile,
                    threatManager->getThreat(caster),
                    threatManager->getThreat(secondaryTarget),
                    false,
                    true});
            }
            f56ySawSecondaryHostile0 =
                f56ySawSecondaryHostile0 || hostile == hostile0;
            f56ySawSecondaryHostile1 =
                f56ySawSecondaryHostile1 || hostile == hostile1;
            f56ySawSecondaryHostile2 =
                f56ySawSecondaryHostile2 || hostile == hostile2;
            f56ySawSecondaryOnlyHostile =
                f56ySawSecondaryOnlyHostile ||
                hostile == f56ySecondaryOnlyHostile;
        }
        f56ySecondaryRefCount = f56ySecondaryObservedRefCount;
        for (F56yThreatSnapshot const& snapshot : f56yThreatSnapshots)
            if (snapshot.hostile == f56ySecondaryOnlyHostile)
                f56ySecondaryUniqueOnly = snapshot.secondary && !snapshot.primary;
        f56ySecondaryOnlyUnique = f56ySecondaryUniqueOnly;

        bool const f56yReferencesReady =
            f56yPrimaryRefCount == caster->GetHostileRefManager().getSize() &&
            f56yPrimaryRefCount >= 2 &&
            f56ySecondaryRefCount ==
                secondaryTarget->GetHostileRefManager().getSize() &&
            f56ySecondaryRefCount == 4 &&
            f56ySawPrimaryHostile0 && f56ySawPrimaryHostile1 &&
            f56ySawSecondaryHostile0 && f56ySawSecondaryHostile1 &&
            f56ySawSecondaryHostile2 && f56ySawSecondaryOnlyHostile &&
            f56ySecondaryUniqueOnly &&
            f56yThreatSnapshots.size() == f56yPrimaryRefCount + 1;

        f56yRootCastResult =
            caster->CastSpell(caster, rootSpellConst, false);
        if (f56yRootCastResult == SPELL_CAST_OK)
        {
            caster->Update(playerUpdateMs, playerUpdateMs);
            caster->Update(playerUpdateMs, playerUpdateMs);
        }

        f56yPrimaryHealGain = caster->GetHealth() > 1
            ? caster->GetHealth() - 1 : 0;
        f56yPrimaryChildHealGain = f56yProcState.childEffectiveGain;
        f56ySecondaryChildHealGain =
            f56yProcState.secondaryChildEffectiveGain;
        f56yPrimaryChildCastResult = f56yProcState.childCastResult;
        f56ySecondaryChildCastResult =
            f56yProcState.secondaryChildCastResult;

        float const f56yClassThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        f56yPrimaryExpectedPerReference = f56yPrimaryRefCount
            ? f56yClassThreatModifier *
                static_cast<float>(f56yPrimaryHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(rootSpellConst) /
                static_cast<float>(f56yPrimaryRefCount)
            : 0.0f;
        f56ySecondaryExpectedPerReference = f56ySecondaryRefCount
            ? f56yClassThreatModifier *
                static_cast<float>(f56ySecondaryChildHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                static_cast<float>(f56ySecondaryRefCount)
            : 0.0f;

        f56yThreatParity = noFlatThreat &&
            f56yPrimaryHealGain > 0 &&
            f56yPrimaryChildHealGain == 0 &&
            f56ySecondaryChildHealGain > 0 &&
            f56yPrimaryExpectedPerReference > 0.0f &&
            f56ySecondaryExpectedPerReference > 0.0f &&
            f56yReferencesReady;
        f56yRecipientRowsUnchanged = f56yReferencesReady;
        for (F56yThreatSnapshot const& snapshot : f56yThreatSnapshots)
        {
            if (!snapshot.hostile || !snapshot.hostile->IsInWorld())
            {
                f56yThreatParity = false;
                f56yRecipientRowsUnchanged = false;
                continue;
            }

            float expectedThreat = snapshot.primary
                ? f56yPrimaryExpectedPerReference : 0.0f;
            if (snapshot.secondary)
                expectedThreat += f56ySecondaryExpectedPerReference;

            float const actualThreat =
                snapshot.hostile->GetThreatManager().getThreat(caster) -
                snapshot.healerThreatBefore;
            if (!Near(actualThreat, expectedThreat))
                f56yThreatParity = false;

            if (snapshot.secondary)
            {
                float const recipientDelta =
                    snapshot.hostile->GetThreatManager().getThreat(secondaryTarget) -
                    snapshot.secondaryRecipientThreatBefore;
                if (!Near(recipientDelta, 0.0f))
                    f56yRecipientRowsUnchanged = false;
            }
        }
        auto f56yFindSnapshot = [&](Unit* hostile) -> F56yThreatSnapshot const*
        {
            for (F56yThreatSnapshot const& snapshot : f56yThreatSnapshots)
                if (snapshot.hostile == hostile)
                    return &snapshot;
            return nullptr;
        };
        F56yThreatSnapshot const* f56yHostile0Snapshot =
            f56yFindSnapshot(hostile0);
        F56yThreatSnapshot const* f56yHostile1Snapshot =
            f56yFindSnapshot(hostile1);
        F56yThreatSnapshot const* f56ySecondaryOnlyHostileSnapshot =
            f56yFindSnapshot(f56ySecondaryOnlyHostile);
        if (f56yHostile0Snapshot && f56yHostile1Snapshot &&
            f56ySecondaryOnlyHostileSnapshot)
        {
            f56ySharedHostile0Delta =
                hostile0->GetThreatManager().getThreat(caster) -
                f56yHostile0Snapshot->healerThreatBefore;
            f56ySharedHostile1Delta =
                hostile1->GetThreatManager().getThreat(caster) -
                f56yHostile1Snapshot->healerThreatBefore;
            f56ySecondaryOnlyHostileDelta =
                f56ySecondaryOnlyHostile->GetThreatManager().getThreat(caster) -
                f56ySecondaryOnlyHostileSnapshot->healerThreatBefore;
            f56ySecondaryRecipientThreatDelta =
                f56ySecondaryOnlyHostile->GetThreatManager().getThreat(secondaryTarget) -
                f56ySecondaryOnlyHostileSnapshot->secondaryRecipientThreatBefore;
        }
        else
        {
            f56yThreatParity = false;
            f56yRecipientRowsUnchanged = false;
        }

        f56yProcCallbacks =
            f56yProcState.scriptAttached &&
            f56yProcState.rootCastEndCheckProcCount == 1 &&
            f56yProcState.rootCheckProcCount == 2 &&
            f56yProcState.rootAttackerCheckProcCount == 1 &&
            f56yProcState.rootRecipientCheckProcCount == 1 &&
            f56yProcState.childCheckProcCount == 0 &&
            f56yProcState.onProcCount == 1 &&
            f56yPrimaryChildCastResult == SPELL_FAILED_BAD_TARGETS &&
            f56ySecondaryChildCastResult == SPELL_CAST_OK;
        f56ySpellCallbacks =
            f56ySpellState.factoryCount == 2 &&
            f56ySpellState.initCount == 2 &&
            f56ySpellState.checkCount == 2 &&
            f56ySpellState.acceptedCheckCount == 1 &&
            f56ySpellState.rejectedCheckCount == 1 &&
            f56ySpellState.successfulStartCount == 1 &&
            f56ySpellState.onCastCount == 1 &&
            f56ySpellState.effectExecuteCount == 1 &&
            f56ySpellState.effectIndexZeroCount == 1 &&
            f56ySpellState.hitCount == 1 &&
            f56ySpellState.afterHitCount == 1 &&
            f56ySpellState.successfulFinishCount == 1;
        f56yNoPendingRootCast = !caster->IsNonMeleeSpellCasted(false);
        f56yPassed =
            f56yRootCastResult == SPELL_CAST_OK &&
            f56yPrimaryChildCastResult == SPELL_FAILED_BAD_TARGETS &&
            f56ySecondaryChildCastResult == SPELL_CAST_OK &&
            f56yPrimaryHealGain > 0 &&
            f56yPrimaryChildHealGain == 0 &&
            f56ySecondaryChildHealGain > 0 &&
            secondaryTarget->GetHealth() > 1 &&
            secondaryTarget->GetHealth() - 1 == f56ySecondaryChildHealGain &&
            f56yProcCallbacks &&
            f56ySpellCallbacks &&
            f56yThreatParity &&
            f56yRecipientRowsUnchanged &&
            f56yNoPendingRootCast;
        passed = passed && f56yPassed;

        // F56z reverses F56y's sibling order: the first child succeeds and
        // commits its Heal/threat effects; only the second child is rejected.
        // F56y's unique hostile has now seen healer threat and may be in the
        // Player's current reference set, so F56z seeds a fresh secondary-only
        // hostile to keep the two trials' topologies independent.
        f56zSecondaryOnlyHostile = map.SummonCreature(
            creatureEntry, 14.0f, 6.0f, 0.0f, 0.0f);
        if (f56zSecondaryOnlyHostile)
        {
            f56zSecondaryOnlyHostile->SetFactionTemplateId(hostileFaction);
            f56zSecondaryOnlyHostile->SetLevel(60);
            f56zSecondaryOnlyHostile->SetInCombatWith(secondaryTarget);
            f56zSecondaryOnlyHostile->AddThreat(secondaryTarget, 100.0f);
        }
        f56zProcState = AuraProcFixtureState();
        f56zProcState.rootSpellId = RootHealSpellId;
        f56zProcState.target = caster;
        f56zProcState.secondaryChildTarget = secondaryTarget;
        f56zProcState.scriptAttached =
            caster->HasAura(SimulatorAuraSpellId);
        s_auraProcFixtureState = &f56zProcState;

        f56zSpellState = SpellScriptFixtureState();
        f56zSpellState.rejectCheckNumber = 2;
        s_spellScriptFixtureState = &f56zSpellState;

        caster->RemoveAllCooldowns();
        caster->ResetGCD(rootSpellConst);
        caster->SetHealth(1);
        secondaryTarget->SetHealth(1);

        struct F56zThreatSnapshot
        {
            Unit* hostile;
            float healerThreatBefore;
            float secondaryRecipientThreatBefore;
            bool primary;
            bool secondary;
        };
        std::vector<F56zThreatSnapshot> f56zThreatSnapshots;
        uint32 f56zSecondaryObservedRefCount = 0;
        bool f56zSawPrimaryHostile0 = false;
        bool f56zSawPrimaryHostile1 = false;
        bool f56zSawSecondaryHostile0 = false;
        bool f56zSawSecondaryHostile1 = false;
        bool f56zSawSecondaryOnlyHostile = false;

        for (auto* ref = caster->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;

            f56zThreatSnapshots.push_back({
                hostile,
                threatManager->getThreat(caster),
                threatManager->getThreat(secondaryTarget),
                true,
                false});
            f56zSawPrimaryHostile0 =
                f56zSawPrimaryHostile0 || hostile == hostile0;
            f56zSawPrimaryHostile1 =
                f56zSawPrimaryHostile1 || hostile == hostile1;
        }
        f56zPrimaryRefCount =
            static_cast<uint32>(f56zThreatSnapshots.size());

        for (auto* ref = secondaryTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ++f56zSecondaryObservedRefCount;
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;

            bool alreadyCaptured = false;
            for (F56zThreatSnapshot& snapshot : f56zThreatSnapshots)
            {
                if (snapshot.hostile == hostile)
                {
                    snapshot.secondary = true;
                    alreadyCaptured = true;
                    break;
                }
            }
            if (!alreadyCaptured)
                f56zThreatSnapshots.push_back({
                    hostile,
                    threatManager->getThreat(caster),
                    threatManager->getThreat(secondaryTarget),
                    false,
                    true});

            f56zSawSecondaryHostile0 =
                f56zSawSecondaryHostile0 || hostile == hostile0;
            f56zSawSecondaryHostile1 =
                f56zSawSecondaryHostile1 || hostile == hostile1;
            f56zSawSecondaryOnlyHostile =
                f56zSawSecondaryOnlyHostile ||
                hostile == f56zSecondaryOnlyHostile;
        }
        f56zSecondaryRefCount = f56zSecondaryObservedRefCount;

        bool f56zSecondaryOnlyUnique = false;
        for (F56zThreatSnapshot const& snapshot : f56zThreatSnapshots)
            if (snapshot.hostile == f56zSecondaryOnlyHostile)
                f56zSecondaryOnlyUnique = snapshot.secondary && !snapshot.primary;
        bool const f56zReferencesReady =
            f56zSecondaryOnlyHostile != nullptr &&
            f56zPrimaryRefCount == caster->GetHostileRefManager().getSize() &&
            f56zPrimaryRefCount >= 2 &&
            f56zSecondaryRefCount ==
                secondaryTarget->GetHostileRefManager().getSize() &&
            f56zSecondaryRefCount == 5 &&
            f56zSawPrimaryHostile0 && f56zSawPrimaryHostile1 &&
            f56zSawSecondaryHostile0 && f56zSawSecondaryHostile1 &&
            f56zSawSecondaryOnlyHostile && f56zSecondaryOnlyUnique &&
            f56zThreatSnapshots.size() == f56zPrimaryRefCount + 1;

        f56zRootCastResult =
            f56zReferencesReady
                ? caster->CastSpell(caster, rootSpellConst, false)
                : SPELL_FAILED_ERROR;
        if (f56zRootCastResult == SPELL_CAST_OK)
        {
            caster->Update(playerUpdateMs, playerUpdateMs);
            caster->Update(playerUpdateMs, playerUpdateMs);
        }

        uint32 const f56zTotalPrimaryHealGain = caster->GetHealth() > 1
            ? caster->GetHealth() - 1 : 0;
        f56zFirstChildHealGain = f56zProcState.childEffectiveGain;
        f56zRootHealGain =
            f56zTotalPrimaryHealGain >= f56zFirstChildHealGain
                ? f56zTotalPrimaryHealGain - f56zFirstChildHealGain : 0;
        f56zRejectedSecondChildHealGain =
            f56zProcState.secondaryChildEffectiveGain;
        f56zFirstChildCastResult = f56zProcState.childCastResult;
        f56zRejectedSecondChildCastResult =
            f56zProcState.secondaryChildCastResult;

        float const f56zClassThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        f56zRootExpectedPerReference = f56zPrimaryRefCount
            ? f56zClassThreatModifier * static_cast<float>(f56zRootHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(rootSpellConst) /
                static_cast<float>(f56zPrimaryRefCount)
            : 0.0f;
        f56zFirstChildExpectedPerReference = f56zPrimaryRefCount
            ? f56zClassThreatModifier *
                static_cast<float>(f56zFirstChildHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                static_cast<float>(f56zPrimaryRefCount)
            : 0.0f;

        f56zThreatParity = noFlatThreat && f56zReferencesReady &&
            f56zRootHealGain > 0 && f56zFirstChildHealGain > 0 &&
            f56zRejectedSecondChildHealGain == 0 &&
            f56zRootExpectedPerReference > 0.0f &&
            f56zFirstChildExpectedPerReference > 0.0f;
        f56zRecipientRowsUnchanged = f56zReferencesReady;
        for (F56zThreatSnapshot const& snapshot : f56zThreatSnapshots)
        {
            if (!snapshot.hostile || !snapshot.hostile->IsInWorld())
            {
                f56zThreatParity = false;
                f56zRecipientRowsUnchanged = false;
                continue;
            }

            float const expectedThreat = snapshot.primary
                ? f56zRootExpectedPerReference +
                    f56zFirstChildExpectedPerReference
                : 0.0f;
            float const actualThreat =
                snapshot.hostile->GetThreatManager().getThreat(caster) -
                snapshot.healerThreatBefore;
            if (!Near(actualThreat, expectedThreat))
                f56zThreatParity = false;

            if (snapshot.secondary)
            {
                float const recipientDelta =
                    snapshot.hostile->GetThreatManager().getThreat(secondaryTarget) -
                    snapshot.secondaryRecipientThreatBefore;
                f56zSecondaryRecipientThreatDelta += recipientDelta;
                if (!Near(recipientDelta, 0.0f))
                    f56zRecipientRowsUnchanged = false;
            }
        }

        auto f56zFindSnapshot = [&](Unit* hostile) -> F56zThreatSnapshot const*
        {
            for (F56zThreatSnapshot const& snapshot : f56zThreatSnapshots)
                if (snapshot.hostile == hostile)
                    return &snapshot;
            return nullptr;
        };
        F56zThreatSnapshot const* f56zHostile0Snapshot =
            f56zFindSnapshot(hostile0);
        F56zThreatSnapshot const* f56zHostile1Snapshot =
            f56zFindSnapshot(hostile1);
        F56zThreatSnapshot const* f56zSecondaryOnlySnapshot =
            f56zFindSnapshot(f56zSecondaryOnlyHostile);
        if (f56zHostile0Snapshot && f56zHostile1Snapshot &&
            f56zSecondaryOnlySnapshot)
        {
            f56zSharedHostile0Delta =
                hostile0->GetThreatManager().getThreat(caster) -
                f56zHostile0Snapshot->healerThreatBefore;
            f56zSharedHostile1Delta =
                hostile1->GetThreatManager().getThreat(caster) -
                f56zHostile1Snapshot->healerThreatBefore;
            f56zSecondaryOnlyHostileDelta =
                f56zSecondaryOnlyHostile->GetThreatManager().getThreat(caster) -
                f56zSecondaryOnlySnapshot->healerThreatBefore;
        }
        else
            f56zThreatParity = false;

        f56zProcCallbacks =
            f56zProcState.scriptAttached &&
            f56zProcState.rootCastEndCheckProcCount == 1 &&
            f56zProcState.rootCheckProcCount == 2 &&
            f56zProcState.rootAttackerCheckProcCount == 1 &&
            f56zProcState.rootRecipientCheckProcCount == 1 &&
            f56zProcState.childCheckProcCount == 0 &&
            f56zProcState.onProcCount == 1 &&
            f56zFirstChildCastResult == SPELL_CAST_OK &&
            f56zRejectedSecondChildCastResult == SPELL_FAILED_BAD_TARGETS;
        f56zSpellCallbacks =
            f56zSpellState.factoryCount == 2 &&
            f56zSpellState.initCount == 2 &&
            f56zSpellState.checkCount == 2 &&
            f56zSpellState.acceptedCheckCount == 1 &&
            f56zSpellState.rejectedCheckCount == 1 &&
            f56zSpellState.successfulStartCount == 1 &&
            f56zSpellState.onCastCount == 1 &&
            f56zSpellState.effectExecuteCount == 1 &&
            f56zSpellState.effectIndexZeroCount == 1 &&
            f56zSpellState.hitCount == 1 &&
            f56zSpellState.afterHitCount == 1 &&
            f56zSpellState.successfulFinishCount == 1;
        f56zNoPendingRootCast = !caster->IsNonMeleeSpellCasted(false);
        f56zPassed =
            f56zRootCastResult == SPELL_CAST_OK &&
            f56zFirstChildCastResult == SPELL_CAST_OK &&
            f56zRejectedSecondChildCastResult == SPELL_FAILED_BAD_TARGETS &&
            f56zRootHealGain > 0 &&
            f56zFirstChildHealGain > 0 &&
            f56zRejectedSecondChildHealGain == 0 &&
            secondaryTarget->GetHealth() == 1 &&
            f56zProcCallbacks && f56zSpellCallbacks &&
            f56zThreatParity && f56zRecipientRowsUnchanged &&
            f56zNoPendingRootCast;
        passed = passed && f56zPassed;

        // F56aa extends the two-sibling order tests to three siblings:
        // child 1 succeeds, child 2 is rejected by CheckCast, and child 3
        // must still succeed later in the same natural AuraScript OnProc.
        f56aaProcState = AuraProcFixtureState();
        f56aaProcState.rootSpellId = RootHealSpellId;
        f56aaProcState.target = caster;
        f56aaProcState.secondaryChildTarget = secondaryTarget;
        // The rejected second and successful third child deliberately use
        // the same recipient, separating their own HP deltas by callback.
        f56aaProcState.tertiaryChildTarget = secondaryTarget;
        f56aaProcState.scriptAttached = caster->HasAura(SimulatorAuraSpellId);
        s_auraProcFixtureState = &f56aaProcState;

        f56aaSpellState = SpellScriptFixtureState();
        f56aaSpellState.rejectCheckNumber = 2;
        s_spellScriptFixtureState = &f56aaSpellState;

        caster->RemoveAllCooldowns();
        caster->ResetGCD(rootSpellConst);
        caster->SetHealth(1);
        secondaryTarget->SetHealth(1);

        struct F56aaThreatSnapshot
        {
            Unit* hostile;
            float healerThreatBefore;
            float secondaryRecipientThreatBefore;
            bool primary;
            bool secondary;
        };
        std::vector<F56aaThreatSnapshot> f56aaThreatSnapshots;
        uint32 f56aaSecondaryObservedRefCount = 0;
        bool f56aaSawPrimaryHostile0 = false;
        bool f56aaSawPrimaryHostile1 = false;
        bool f56aaSawSecondaryHostile0 = false;
        bool f56aaSawSecondaryHostile1 = false;
        bool f56aaSawSecondaryOnlyHostile = false;

        for (auto* ref = caster->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            f56aaThreatSnapshots.push_back({
                hostile,
                threatManager->getThreat(caster),
                threatManager->getThreat(secondaryTarget),
                true,
                false});
            f56aaSawPrimaryHostile0 =
                f56aaSawPrimaryHostile0 || hostile == hostile0;
            f56aaSawPrimaryHostile1 =
                f56aaSawPrimaryHostile1 || hostile == hostile1;
        }
        f56aaPrimaryRefCount =
            static_cast<uint32>(f56aaThreatSnapshots.size());

        for (auto* ref = secondaryTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ++f56aaSecondaryObservedRefCount;
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;

            bool alreadyCaptured = false;
            for (F56aaThreatSnapshot& snapshot : f56aaThreatSnapshots)
            {
                if (snapshot.hostile == hostile)
                {
                    snapshot.secondary = true;
                    alreadyCaptured = true;
                    break;
                }
            }
            if (!alreadyCaptured)
                f56aaThreatSnapshots.push_back({
                    hostile,
                    threatManager->getThreat(caster),
                    threatManager->getThreat(secondaryTarget),
                    false,
                    true});

            f56aaSawSecondaryHostile0 =
                f56aaSawSecondaryHostile0 || hostile == hostile0;
            f56aaSawSecondaryHostile1 =
                f56aaSawSecondaryHostile1 || hostile == hostile1;
            f56aaSawSecondaryOnlyHostile =
                f56aaSawSecondaryOnlyHostile ||
                hostile == f56zSecondaryOnlyHostile;
        }
        f56aaSecondaryRefCount = f56aaSecondaryObservedRefCount;
        for (F56aaThreatSnapshot const& snapshot : f56aaThreatSnapshots)
            if (snapshot.hostile == f56zSecondaryOnlyHostile)
                f56aaSecondaryOnlyUnique = snapshot.secondary && !snapshot.primary;
        bool const f56aaReferencesReady =
            f56zSecondaryOnlyHostile != nullptr &&
            f56aaPrimaryRefCount == caster->GetHostileRefManager().getSize() &&
            f56aaPrimaryRefCount >= 2 &&
            f56aaSecondaryRefCount ==
                secondaryTarget->GetHostileRefManager().getSize() &&
            f56aaSecondaryRefCount == 5 &&
            f56aaSawPrimaryHostile0 && f56aaSawPrimaryHostile1 &&
            f56aaSawSecondaryHostile0 && f56aaSawSecondaryHostile1 &&
            f56aaSawSecondaryOnlyHostile && f56aaSecondaryOnlyUnique &&
            f56aaThreatSnapshots.size() == f56aaPrimaryRefCount + 1;

        f56aaRootCastResult = f56aaReferencesReady
            ? caster->CastSpell(caster, rootSpellConst, false)
            : SPELL_FAILED_ERROR;
        if (f56aaRootCastResult == SPELL_CAST_OK)
        {
            caster->Update(playerUpdateMs, playerUpdateMs);
            caster->Update(playerUpdateMs, playerUpdateMs);
        }

        uint32 const f56aaTotalPrimaryHeal = caster->GetHealth() > 1
            ? caster->GetHealth() - 1 : 0;
        f56aaFirstChildHealGain = f56aaProcState.childEffectiveGain;
        f56aaRootHealGain = f56aaTotalPrimaryHeal >= f56aaFirstChildHealGain
            ? f56aaTotalPrimaryHeal - f56aaFirstChildHealGain : 0;
        f56aaRejectedMiddleChildHealGain =
            f56aaProcState.secondaryChildEffectiveGain;
        f56aaFinalChildHealGain =
            f56aaProcState.tertiaryChildEffectiveGain;
        f56aaFirstChildCastResult = f56aaProcState.childCastResult;
        f56aaRejectedMiddleChildCastResult =
            f56aaProcState.secondaryChildCastResult;
        f56aaFinalChildCastResult = f56aaProcState.tertiaryChildCastResult;

        float const f56aaClassThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        f56aaRootExpectedPerReference = f56aaPrimaryRefCount
            ? f56aaClassThreatModifier * static_cast<float>(f56aaRootHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(rootSpellConst) /
                static_cast<float>(f56aaPrimaryRefCount)
            : 0.0f;
        f56aaFirstChildExpectedPerReference = f56aaPrimaryRefCount
            ? f56aaClassThreatModifier *
                static_cast<float>(f56aaFirstChildHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                static_cast<float>(f56aaPrimaryRefCount)
            : 0.0f;
        f56aaFinalChildExpectedPerReference = f56aaSecondaryRefCount
            ? f56aaClassThreatModifier *
                static_cast<float>(f56aaFinalChildHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                static_cast<float>(f56aaSecondaryRefCount)
            : 0.0f;

        f56aaThreatParity = noFlatThreat && f56aaReferencesReady &&
            f56aaRootHealGain > 0 && f56aaFirstChildHealGain > 0 &&
            f56aaRejectedMiddleChildHealGain == 0 &&
            f56aaFinalChildHealGain > 0 &&
            f56aaRootExpectedPerReference > 0.0f &&
            f56aaFirstChildExpectedPerReference > 0.0f &&
            f56aaFinalChildExpectedPerReference > 0.0f;
        f56aaRecipientRowsUnchanged = f56aaReferencesReady;
        for (F56aaThreatSnapshot const& snapshot : f56aaThreatSnapshots)
        {
            if (!snapshot.hostile || !snapshot.hostile->IsInWorld())
            {
                f56aaThreatParity = false;
                f56aaRecipientRowsUnchanged = false;
                continue;
            }

            float expectedThreat = snapshot.primary
                ? f56aaRootExpectedPerReference +
                    f56aaFirstChildExpectedPerReference
                : 0.0f;
            if (snapshot.secondary)
                expectedThreat += f56aaFinalChildExpectedPerReference;
            float const actualThreat =
                snapshot.hostile->GetThreatManager().getThreat(caster) -
                snapshot.healerThreatBefore;
            if (!Near(actualThreat, expectedThreat))
                f56aaThreatParity = false;

            if (snapshot.secondary)
            {
                float const recipientDelta =
                    snapshot.hostile->GetThreatManager().getThreat(secondaryTarget) -
                    snapshot.secondaryRecipientThreatBefore;
                if (!Near(recipientDelta, 0.0f))
                    f56aaRecipientRowsUnchanged = false;
                f56aaSecondaryRecipientThreatDelta += recipientDelta;
            }
        }

        auto f56aaFindSnapshot = [&](Unit* hostile) -> F56aaThreatSnapshot const*
        {
            for (F56aaThreatSnapshot const& snapshot : f56aaThreatSnapshots)
                if (snapshot.hostile == hostile)
                    return &snapshot;
            return nullptr;
        };
        F56aaThreatSnapshot const* f56aaHostile0Snapshot =
            f56aaFindSnapshot(hostile0);
        F56aaThreatSnapshot const* f56aaHostile1Snapshot =
            f56aaFindSnapshot(hostile1);
        F56aaThreatSnapshot const* f56aaSecondaryOnlySnapshot =
            f56aaFindSnapshot(f56zSecondaryOnlyHostile);
        if (f56aaHostile0Snapshot && f56aaHostile1Snapshot &&
            f56aaSecondaryOnlySnapshot)
        {
            f56aaSharedHostile0Delta =
                hostile0->GetThreatManager().getThreat(caster) -
                f56aaHostile0Snapshot->healerThreatBefore;
            f56aaSharedHostile1Delta =
                hostile1->GetThreatManager().getThreat(caster) -
                f56aaHostile1Snapshot->healerThreatBefore;
            f56aaSecondaryOnlyHostileDelta =
                f56zSecondaryOnlyHostile->GetThreatManager().getThreat(caster) -
                f56aaSecondaryOnlySnapshot->healerThreatBefore;
        }
        else
            f56aaThreatParity = false;

        f56aaProcCallbacks =
            f56aaProcState.scriptAttached &&
            f56aaProcState.rootCastEndCheckProcCount == 1 &&
            f56aaProcState.rootCheckProcCount == 2 &&
            f56aaProcState.rootAttackerCheckProcCount == 1 &&
            f56aaProcState.rootRecipientCheckProcCount == 1 &&
            f56aaProcState.childCheckProcCount == 0 &&
            f56aaProcState.onProcCount == 1 &&
            f56aaFirstChildCastResult == SPELL_CAST_OK &&
            f56aaRejectedMiddleChildCastResult == SPELL_FAILED_BAD_TARGETS &&
            f56aaFinalChildCastResult == SPELL_CAST_OK;
        f56aaSpellCallbacks =
            f56aaSpellState.factoryCount == 3 &&
            f56aaSpellState.initCount == 3 &&
            f56aaSpellState.checkCount == 3 &&
            f56aaSpellState.acceptedCheckCount == 2 &&
            f56aaSpellState.rejectedCheckCount == 1 &&
            f56aaSpellState.successfulStartCount == 2 &&
            f56aaSpellState.onCastCount == 2 &&
            f56aaSpellState.effectExecuteCount == 2 &&
            f56aaSpellState.effectIndexZeroCount == 2 &&
            f56aaSpellState.hitCount == 2 &&
            f56aaSpellState.afterHitCount == 2 &&
            f56aaSpellState.successfulFinishCount == 2;
        f56aaNoPendingRootCast = !caster->IsNonMeleeSpellCasted(false);
        f56aaPassed =
            f56aaRootCastResult == SPELL_CAST_OK &&
            f56aaFirstChildCastResult == SPELL_CAST_OK &&
            f56aaRejectedMiddleChildCastResult == SPELL_FAILED_BAD_TARGETS &&
            f56aaFinalChildCastResult == SPELL_CAST_OK &&
            f56aaRootHealGain > 0 &&
            f56aaFirstChildHealGain > 0 &&
            f56aaRejectedMiddleChildHealGain == 0 &&
            f56aaFinalChildHealGain > 0 &&
            secondaryTarget->GetHealth() > 1 &&
            secondaryTarget->GetHealth() - 1 == f56aaFinalChildHealGain &&
            f56aaProcCallbacks && f56aaSpellCallbacks &&
            f56aaThreatParity && f56aaRecipientRowsUnchanged &&
            f56aaNoPendingRootCast;
        passed = passed && f56aaPassed;
        // F56ab tests the later failure boundary: all three child casts
        // pass CheckCast, but the middle child's exact Heal effect is vetoed
        // by OnEffectExecute. The third sibling must still Heal successfully.
        f56abSecondaryOnlyHostile = map.SummonCreature(
            creatureEntry, 16.0f, 6.0f, 0.0f, 0.0f);
        if (!f56abSecondaryOnlyHostile)
            break;
        f56abSecondaryOnlyHostile->SetFactionTemplateId(hostileFaction);
        f56abSecondaryOnlyHostile->SetLevel(60);
        f56abSecondaryOnlyHostile->SetInCombatWith(secondaryTarget);
        f56abSecondaryOnlyHostile->AddThreat(secondaryTarget, 100.0f);

        // F56ab extends the two-sibling order tests to three siblings:
        // child 1 succeeds, child 2 passes CheckCast but its Heal effect is
        // vetoed at OnEffectExecute, and child 3 must still succeed in OnProc.
        f56abProcState = AuraProcFixtureState();
        f56abProcState.rootSpellId = RootHealSpellId;
        f56abProcState.target = caster;
        f56abProcState.secondaryChildTarget = secondaryTarget;
        // The suppressed middle child and successful third child deliberately
        // use the same recipient, separating their own HP deltas by callback.
        f56abProcState.tertiaryChildTarget = secondaryTarget;
        f56abProcState.scriptAttached = caster->HasAura(SimulatorAuraSpellId);
        s_auraProcFixtureState = &f56abProcState;

        f56abSpellState = SpellScriptFixtureState();
        f56abSpellState.suppressEffectCheckNumber = 2;
        s_spellScriptFixtureState = &f56abSpellState;

        caster->RemoveAllCooldowns();
        caster->ResetGCD(rootSpellConst);
        caster->SetHealth(1);
        secondaryTarget->SetHealth(1);

        struct F56abThreatSnapshot
        {
            Unit* hostile;
            float healerThreatBefore;
            float secondaryRecipientThreatBefore;
            bool primary;
            bool secondary;
        };
        std::vector<F56abThreatSnapshot> f56abThreatSnapshots;
        uint32 f56abSecondaryObservedRefCount = 0;
        bool f56abSawPrimaryHostile0 = false;
        bool f56abSawPrimaryHostile1 = false;
        bool f56abSawSecondaryHostile0 = false;
        bool f56abSawSecondaryHostile1 = false;
        bool f56abSawSecondaryOnlyHostile = false;

        for (auto* ref = caster->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            f56abThreatSnapshots.push_back({
                hostile,
                threatManager->getThreat(caster),
                threatManager->getThreat(secondaryTarget),
                true,
                false});
            f56abSawPrimaryHostile0 =
                f56abSawPrimaryHostile0 || hostile == hostile0;
            f56abSawPrimaryHostile1 =
                f56abSawPrimaryHostile1 || hostile == hostile1;
        }
        f56abPrimaryRefCount =
            static_cast<uint32>(f56abThreatSnapshots.size());

        for (auto* ref = secondaryTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ++f56abSecondaryObservedRefCount;
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;

            bool alreadyCaptured = false;
            for (F56abThreatSnapshot& snapshot : f56abThreatSnapshots)
            {
                if (snapshot.hostile == hostile)
                {
                    snapshot.secondary = true;
                    alreadyCaptured = true;
                    break;
                }
            }
            if (!alreadyCaptured)
                f56abThreatSnapshots.push_back({
                    hostile,
                    threatManager->getThreat(caster),
                    threatManager->getThreat(secondaryTarget),
                    false,
                    true});

            f56abSawSecondaryHostile0 =
                f56abSawSecondaryHostile0 || hostile == hostile0;
            f56abSawSecondaryHostile1 =
                f56abSawSecondaryHostile1 || hostile == hostile1;
            f56abSawSecondaryOnlyHostile =
                f56abSawSecondaryOnlyHostile ||
                hostile == f56abSecondaryOnlyHostile;
        }
        f56abSecondaryRefCount = f56abSecondaryObservedRefCount;
        for (F56abThreatSnapshot const& snapshot : f56abThreatSnapshots)
            if (snapshot.hostile == f56abSecondaryOnlyHostile)
                f56abSecondaryOnlyUnique = snapshot.secondary && !snapshot.primary;
        bool const f56abReferencesReady =
            f56abSecondaryOnlyHostile != nullptr &&
            f56abPrimaryRefCount == caster->GetHostileRefManager().getSize() &&
            f56abPrimaryRefCount >= 2 &&
            f56abSecondaryRefCount ==
                secondaryTarget->GetHostileRefManager().getSize() &&
            f56abSecondaryRefCount >= 2 &&
            f56abSawPrimaryHostile0 && f56abSawPrimaryHostile1 &&
            f56abSawSecondaryHostile0 && f56abSawSecondaryHostile1 &&
            f56abSawSecondaryOnlyHostile && f56abSecondaryOnlyUnique &&
            f56abThreatSnapshots.size() == f56abPrimaryRefCount + 1;

        f56abRootCastResult = f56abReferencesReady
            ? caster->CastSpell(caster, rootSpellConst, false)
            : SPELL_FAILED_ERROR;
        if (f56abRootCastResult == SPELL_CAST_OK)
        {
            caster->Update(playerUpdateMs, playerUpdateMs);
            caster->Update(playerUpdateMs, playerUpdateMs);
        }

        uint32 const f56abTotalPrimaryHeal = caster->GetHealth() > 1
            ? caster->GetHealth() - 1 : 0;
        f56abFirstChildHealGain = f56abProcState.childEffectiveGain;
        f56abRootHealGain = f56abTotalPrimaryHeal >= f56abFirstChildHealGain
            ? f56abTotalPrimaryHeal - f56abFirstChildHealGain : 0;
        f56abSuppressedMiddleChildHealGain =
            f56abProcState.secondaryChildEffectiveGain;
        f56abFinalChildHealGain =
            f56abProcState.tertiaryChildEffectiveGain;
        f56abFirstChildCastResult = f56abProcState.childCastResult;
        f56abSuppressedMiddleChildCastResult =
            f56abProcState.secondaryChildCastResult;
        f56abFinalChildCastResult = f56abProcState.tertiaryChildCastResult;

        float const f56abClassThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        f56abRootExpectedPerReference = f56abPrimaryRefCount
            ? f56abClassThreatModifier * static_cast<float>(f56abRootHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(rootSpellConst) /
                static_cast<float>(f56abPrimaryRefCount)
            : 0.0f;
        f56abFirstChildExpectedPerReference = f56abPrimaryRefCount
            ? f56abClassThreatModifier *
                static_cast<float>(f56abFirstChildHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                static_cast<float>(f56abPrimaryRefCount)
            : 0.0f;
        f56abFinalChildExpectedPerReference = f56abSecondaryRefCount
            ? f56abClassThreatModifier *
                static_cast<float>(f56abFinalChildHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                static_cast<float>(f56abSecondaryRefCount)
            : 0.0f;

        f56abThreatParity = noFlatThreat && f56abReferencesReady &&
            f56abRootHealGain > 0 && f56abFirstChildHealGain > 0 &&
            f56abSuppressedMiddleChildHealGain == 0 &&
            f56abFinalChildHealGain > 0 &&
            f56abRootExpectedPerReference > 0.0f &&
            f56abFirstChildExpectedPerReference > 0.0f &&
            f56abFinalChildExpectedPerReference > 0.0f;
        f56abRecipientRowsUnchanged = f56abReferencesReady;
        for (F56abThreatSnapshot const& snapshot : f56abThreatSnapshots)
        {
            if (!snapshot.hostile || !snapshot.hostile->IsInWorld())
            {
                f56abThreatParity = false;
                f56abRecipientRowsUnchanged = false;
                continue;
            }

            float expectedThreat = snapshot.primary
                ? f56abRootExpectedPerReference +
                    f56abFirstChildExpectedPerReference
                : 0.0f;
            if (snapshot.secondary)
                expectedThreat += f56abFinalChildExpectedPerReference;
            float const actualThreat =
                snapshot.hostile->GetThreatManager().getThreat(caster) -
                snapshot.healerThreatBefore;
            if (!Near(actualThreat, expectedThreat))
                f56abThreatParity = false;

            if (snapshot.secondary)
            {
                float const recipientDelta =
                    snapshot.hostile->GetThreatManager().getThreat(secondaryTarget) -
                    snapshot.secondaryRecipientThreatBefore;
                if (!Near(recipientDelta, 0.0f))
                    f56abRecipientRowsUnchanged = false;
                f56abSecondaryRecipientThreatDelta += recipientDelta;
            }
        }

        auto f56abFindSnapshot = [&](Unit* hostile) -> F56abThreatSnapshot const*
        {
            for (F56abThreatSnapshot const& snapshot : f56abThreatSnapshots)
                if (snapshot.hostile == hostile)
                    return &snapshot;
            return nullptr;
        };
        F56abThreatSnapshot const* f56abHostile0Snapshot =
            f56abFindSnapshot(hostile0);
        F56abThreatSnapshot const* f56abHostile1Snapshot =
            f56abFindSnapshot(hostile1);
        F56abThreatSnapshot const* f56abSecondaryOnlySnapshot =
            f56abFindSnapshot(f56abSecondaryOnlyHostile);
        if (f56abHostile0Snapshot && f56abHostile1Snapshot &&
            f56abSecondaryOnlySnapshot)
        {
            f56abSharedHostile0Delta =
                hostile0->GetThreatManager().getThreat(caster) -
                f56abHostile0Snapshot->healerThreatBefore;
            f56abSharedHostile1Delta =
                hostile1->GetThreatManager().getThreat(caster) -
                f56abHostile1Snapshot->healerThreatBefore;
            f56abSecondaryOnlyHostileDelta =
                f56abSecondaryOnlyHostile->GetThreatManager().getThreat(caster) -
                f56abSecondaryOnlySnapshot->healerThreatBefore;
        }
        else
            f56abThreatParity = false;

        f56abProcCallbacks =
            f56abProcState.scriptAttached &&
            f56abProcState.rootCastEndCheckProcCount == 1 &&
            f56abProcState.rootCheckProcCount == 2 &&
            f56abProcState.rootAttackerCheckProcCount == 1 &&
            f56abProcState.rootRecipientCheckProcCount == 1 &&
            f56abProcState.childCheckProcCount == 0 &&
            f56abProcState.onProcCount == 1 &&
            f56abFirstChildCastResult == SPELL_CAST_OK &&
            f56abSuppressedMiddleChildCastResult == SPELL_CAST_OK &&
            f56abFinalChildCastResult == SPELL_CAST_OK;
        f56abSpellCallbacks =
            f56abSpellState.factoryCount == 3 &&
            f56abSpellState.initCount == 3 &&
            f56abSpellState.checkCount == 3 &&
            f56abSpellState.acceptedCheckCount == 3 &&
            f56abSpellState.rejectedCheckCount == 0 &&
            f56abSpellState.successfulStartCount == 3 &&
            f56abSpellState.onCastCount == 3 &&
            f56abSpellState.effectExecuteCount == 3 &&
            f56abSpellState.effectIndexZeroCount == 3 &&
            f56abSpellState.suppressedEffectCount == 1 &&
            f56abSpellState.hitCount == 2 &&
            f56abSpellState.afterHitCount == 3 &&
            f56abSpellState.successfulFinishCount == 3;
        f56abNoPendingRootCast = !caster->IsNonMeleeSpellCasted(false);
        f56abPassed =
            f56abRootCastResult == SPELL_CAST_OK &&
            f56abFirstChildCastResult == SPELL_CAST_OK &&
            f56abSuppressedMiddleChildCastResult == SPELL_CAST_OK &&
            f56abFinalChildCastResult == SPELL_CAST_OK &&
            f56abRootHealGain > 0 &&
            f56abFirstChildHealGain > 0 &&
            f56abSuppressedMiddleChildHealGain == 0 &&
            f56abFinalChildHealGain > 0 &&
            secondaryTarget->GetHealth() > 1 &&
            secondaryTarget->GetHealth() - 1 == f56abFinalChildHealGain &&
            f56abProcCallbacks && f56abSpellCallbacks &&
            f56abThreatParity && f56abRecipientRowsUnchanged &&
            f56abNoPendingRootCast;
        passed = passed && f56abPassed;

        // F56ac combines F56ab's accepted-child Heal suppression with F56r's
        // effect-time recipient-reference contraction. F56ab's hostile cannot
        // be reused: its successful third-child Heal creates a healer-threat
        // row, so it is no longer secondary-only by the time this fixture
        // starts. Seed a fresh hostile with exactly one edge to the secondary
        // recipient for this contraction test.
        if (passed && f56abPassed && secondaryTarget && secondaryTarget->IsInWorld())
        {
            f56acSecondaryOnlyHostile = map.SummonCreature(
                creatureEntry, 17.0f, 8.0f, 0.0f, 0.0f);
            if (!f56acSecondaryOnlyHostile)
                break;
            f56acSecondaryOnlyHostile->SetFactionTemplateId(hostileFaction);
            f56acSecondaryOnlyHostile->SetLevel(60);
            f56acSecondaryOnlyHostile->SetInCombatWith(secondaryTarget);
            f56acSecondaryOnlyHostile->AddThreat(secondaryTarget, 100.0f);
            f56acProcState = AuraProcFixtureState();
            f56acProcState.rootSpellId = RootHealSpellId;
            f56acProcState.target = caster;
            f56acProcState.secondaryChildTarget = secondaryTarget;
            f56acProcState.tertiaryChildTarget = secondaryTarget;
            f56acProcState.scriptAttached = caster->HasAura(SimulatorAuraSpellId);
            s_auraProcFixtureState = &f56acProcState;

            f56acSpellState = SpellScriptFixtureState();
            f56acSpellState.suppressEffectCheckNumber = 2;
            f56acSpellState.removeHostileReferenceOnSuppressedEffect =
                f56acSecondaryOnlyHostile;
            f56acSpellState.removeReferenceRecipientOnSuppressedEffect =
                secondaryTarget;
            s_spellScriptFixtureState = &f56acSpellState;

            caster->RemoveAllCooldowns();
            caster->ResetGCD(rootSpellConst);
            caster->SetHealth(1);
            secondaryTarget->SetHealth(1);

            struct F56acThreatSnapshot
            {
                Unit* hostile = nullptr;
                float healerThreatBefore = 0.0f;
                float secondaryRecipientThreatBefore = 0.0f;
                bool primary = false;
                bool secondary = false;
            };
            std::vector<F56acThreatSnapshot> f56acThreatSnapshots;
            bool f56acSawPrimaryHostile0 = false;
            bool f56acSawPrimaryHostile1 = false;
            bool f56acSawSecondaryHostile0 = false;
            bool f56acSawSecondaryHostile1 = false;
            bool f56acSawRemovedSecondaryOnly = false;

            for (auto* ref = caster->GetHostileRefManager().getFirst();
                 ref; ref = ref->next())
            {
                ThreatManager* const threatManager = ref->getSource();
                Unit* const hostile = threatManager
                    ? threatManager->getOwner() : nullptr;
                if (!hostile || !hostile->IsInWorld())
                    break;
                f56acThreatSnapshots.push_back({
                    hostile,
                    threatManager->getThreat(caster),
                    threatManager->getThreat(secondaryTarget),
                    true,
                    false});
                f56acSawPrimaryHostile0 =
                    f56acSawPrimaryHostile0 || hostile == hostile0;
                f56acSawPrimaryHostile1 =
                    f56acSawPrimaryHostile1 || hostile == hostile1;
            }
            f56acPrimaryRefCount =
                static_cast<uint32>(f56acThreatSnapshots.size());

            for (auto* ref = secondaryTarget->GetHostileRefManager().getFirst();
                 ref; ref = ref->next())
            {
                ThreatManager* const threatManager = ref->getSource();
                Unit* const hostile = threatManager
                    ? threatManager->getOwner() : nullptr;
                if (!hostile || !hostile->IsInWorld())
                    break;
                bool alreadyCaptured = false;
                for (F56acThreatSnapshot& snapshot : f56acThreatSnapshots)
                {
                    if (snapshot.hostile == hostile)
                    {
                        snapshot.secondary = true;
                        alreadyCaptured = true;
                        break;
                    }
                }
                if (!alreadyCaptured)
                    f56acThreatSnapshots.push_back({
                        hostile,
                        threatManager->getThreat(caster),
                        threatManager->getThreat(secondaryTarget),
                        false,
                        true});
                f56acSawSecondaryHostile0 =
                    f56acSawSecondaryHostile0 || hostile == hostile0;
                f56acSawSecondaryHostile1 =
                    f56acSawSecondaryHostile1 || hostile == hostile1;
                f56acSawRemovedSecondaryOnly =
                    f56acSawRemovedSecondaryOnly ||
                    hostile == f56acSecondaryOnlyHostile;
            }
            f56acInitialSecondaryRefCount =
                secondaryTarget->GetHostileRefManager().getSize();
            bool f56acRemovedWasUnique = false;
            for (F56acThreatSnapshot const& snapshot : f56acThreatSnapshots)
            {
                if (snapshot.hostile == f56acSecondaryOnlyHostile)
                    f56acRemovedWasUnique =
                        snapshot.secondary && !snapshot.primary;
            }
            f56acRemovedRecipientThreatBefore =
                f56acSecondaryOnlyHostile->GetThreatManager().getThreat(
                    secondaryTarget);
            f56acReferencesReady =
                f56acPrimaryRefCount == caster->GetHostileRefManager().getSize() &&
                f56acPrimaryRefCount >= 2 &&
                f56acInitialSecondaryRefCount ==
                    secondaryTarget->GetHostileRefManager().getSize() &&
                f56acInitialSecondaryRefCount >= 2 &&
                f56acSawPrimaryHostile0 && f56acSawPrimaryHostile1 &&
                f56acSawSecondaryHostile0 && f56acSawSecondaryHostile1 &&
                f56acSawRemovedSecondaryOnly && f56acRemovedWasUnique &&
                f56acThreatSnapshots.size() == f56acPrimaryRefCount + 1 &&
                f56acRemovedRecipientThreatBefore > 0.0f;

            f56acRootCastResult = f56acReferencesReady
                ? caster->CastSpell(caster, rootSpellConst, false)
                : SPELL_FAILED_ERROR;
            if (f56acRootCastResult == SPELL_CAST_OK)
            {
                caster->Update(playerUpdateMs, playerUpdateMs);
                caster->Update(playerUpdateMs, playerUpdateMs);
            }

            uint32 const f56acTotalPrimaryHeal = caster->GetHealth() > 1
                ? caster->GetHealth() - 1 : 0;
            f56acFirstChildHealGain = f56acProcState.childEffectiveGain;
            f56acRootHealGain =
                f56acTotalPrimaryHeal >= f56acFirstChildHealGain
                    ? f56acTotalPrimaryHeal - f56acFirstChildHealGain : 0;
            f56acSuppressedMiddleChildHealGain =
                f56acProcState.secondaryChildEffectiveGain;
            f56acFinalChildHealGain =
                f56acProcState.tertiaryChildEffectiveGain;
            f56acFirstChildCastResult = f56acProcState.childCastResult;
            f56acSuppressedMiddleChildCastResult =
                f56acProcState.secondaryChildCastResult;
            f56acFinalChildCastResult = f56acProcState.tertiaryChildCastResult;
            f56acFinalSecondaryRefCount =
                secondaryTarget->GetHostileRefManager().getSize();
            // The removed hostile can still retain other references (e.g. to
            // the caster); only the secondary recipient's edge is expected gone.
            bool removedReferenceAbsent = true;
            for (auto* ref = secondaryTarget->GetHostileRefManager().getFirst();
                 ref; ref = ref->next())
            {
                ThreatManager* const threatManager = ref->getSource();
                if (threatManager &&
                    threatManager->getOwner() == f56acSecondaryOnlyHostile)
                    removedReferenceAbsent = false;
            }
            f56acReferenceRemoved =
                f56acSpellState.removedHostileReferenceOnSuppressedEffectCount == 1 &&
                f56acRemovedWasUnique &&
                f56acFinalSecondaryRefCount + 1 ==
                    f56acInitialSecondaryRefCount &&
                removedReferenceAbsent &&
                Near(f56acSpellState.removedRecipientThreatAfterSuppressedEffect, 0.0f);
            f56acRemovedRecipientThreatAfter =
                f56acSecondaryOnlyHostile->GetThreatManager().getThreat(
                    secondaryTarget);
            bool f56acRemovedHostileSnapshotFound = false;
            for (F56acThreatSnapshot const& snapshot : f56acThreatSnapshots)
            {
                if (snapshot.hostile != f56acSecondaryOnlyHostile)
                    continue;
                f56acRemovedHostileHealerThreatDelta =
                    f56acSecondaryOnlyHostile->GetThreatManager().getThreat(caster) -
                    snapshot.healerThreatBefore;
                f56acRemovedHostileSnapshotFound = true;
                break;
            }
            if (!f56acRemovedHostileSnapshotFound)
                f56acThreatParity = false;

            float const classThreatModifier =
                caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
            f56acRootExpectedPerReference = f56acPrimaryRefCount
                ? classThreatModifier * static_cast<float>(f56acRootHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(rootSpellConst) /
                    static_cast<float>(f56acPrimaryRefCount)
                : 0.0f;
            f56acFirstChildExpectedPerReference = f56acPrimaryRefCount
                ? classThreatModifier * static_cast<float>(f56acFirstChildHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                    static_cast<float>(f56acPrimaryRefCount)
                : 0.0f;
            f56acFinalChildExpectedPerReference = f56acFinalSecondaryRefCount
                ? classThreatModifier * static_cast<float>(f56acFinalChildHealGain) *
                    sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                    static_cast<float>(f56acFinalSecondaryRefCount)
                : 0.0f;

            f56acThreatParity = noFlatThreat && f56acReferencesReady &&
                f56acReferenceRemoved &&
                f56acRootHealGain > 0 && f56acFirstChildHealGain > 0 &&
                f56acSuppressedMiddleChildHealGain == 0 &&
                f56acFinalChildHealGain > 0 &&
                f56acRootExpectedPerReference > 0.0f &&
                f56acFirstChildExpectedPerReference > 0.0f &&
                f56acFinalChildExpectedPerReference > 0.0f;
            f56acRecipientRowsReconciled = f56acReferencesReady &&
                f56acRemovedRecipientThreatBefore > 0.0f &&
                Near(f56acRemovedRecipientThreatAfter, 0.0f) &&
                Near(f56acRemovedHostileHealerThreatDelta, 0.0f);
            for (F56acThreatSnapshot const& snapshot : f56acThreatSnapshots)
            {
                if (!snapshot.hostile || !snapshot.hostile->IsInWorld())
                {
                    f56acThreatParity = false;
                    f56acRecipientRowsReconciled = false;
                    continue;
                }
                float expectedThreat = snapshot.primary
                    ? f56acRootExpectedPerReference +
                        f56acFirstChildExpectedPerReference
                    : 0.0f;
                if (snapshot.secondary &&
                    snapshot.hostile != f56acSecondaryOnlyHostile)
                    expectedThreat += f56acFinalChildExpectedPerReference;
                float const actualThreat =
                    snapshot.hostile->GetThreatManager().getThreat(caster) -
                    snapshot.healerThreatBefore;
                if (!Near(actualThreat, expectedThreat))
                    f56acThreatParity = false;
                if (snapshot.secondary)
                {
                    float const recipientAfter =
                        snapshot.hostile->GetThreatManager().getThreat(secondaryTarget);
                    if (snapshot.hostile == f56acSecondaryOnlyHostile)
                    {
                        if (!Near(recipientAfter, 0.0f))
                            f56acRecipientRowsReconciled = false;
                    }
                    else if (!Near(
                                 recipientAfter -
                                     snapshot.secondaryRecipientThreatBefore,
                                 0.0f))
                        f56acRecipientRowsReconciled = false;
                }
            }

            auto f56acFindSnapshot = [&](Unit* hostile) -> F56acThreatSnapshot const*
            {
                for (F56acThreatSnapshot const& snapshot : f56acThreatSnapshots)
                    if (snapshot.hostile == hostile)
                        return &snapshot;
                return nullptr;
            };
            F56acThreatSnapshot const* f56acHostile0Snapshot =
                f56acFindSnapshot(hostile0);
            F56acThreatSnapshot const* f56acHostile1Snapshot =
                f56acFindSnapshot(hostile1);
            if (f56acHostile0Snapshot && f56acHostile1Snapshot)
            {
                f56acSharedHostile0Delta =
                    hostile0->GetThreatManager().getThreat(caster) -
                    f56acHostile0Snapshot->healerThreatBefore;
                f56acSharedHostile1Delta =
                    hostile1->GetThreatManager().getThreat(caster) -
                    f56acHostile1Snapshot->healerThreatBefore;
            }
            else
                f56acThreatParity = false;

            f56acProcCallbacks =
                f56acProcState.scriptAttached &&
                f56acProcState.rootCastEndCheckProcCount == 1 &&
                f56acProcState.rootCheckProcCount == 2 &&
                f56acProcState.rootAttackerCheckProcCount == 1 &&
                f56acProcState.rootRecipientCheckProcCount == 1 &&
                f56acProcState.childCheckProcCount == 0 &&
                f56acProcState.onProcCount == 1 &&
                f56acFirstChildCastResult == SPELL_CAST_OK &&
                f56acSuppressedMiddleChildCastResult == SPELL_CAST_OK &&
                f56acFinalChildCastResult == SPELL_CAST_OK;
            f56acSpellCallbacks =
                f56acSpellState.factoryCount == 3 &&
                f56acSpellState.initCount == 3 &&
                f56acSpellState.checkCount == 3 &&
                f56acSpellState.acceptedCheckCount == 3 &&
                f56acSpellState.rejectedCheckCount == 0 &&
                f56acSpellState.successfulStartCount == 3 &&
                f56acSpellState.onCastCount == 3 &&
                f56acSpellState.effectExecuteCount == 3 &&
                f56acSpellState.effectIndexZeroCount == 3 &&
                f56acSpellState.suppressedEffectCount == 1 &&
                f56acSpellState.hitCount == 2 &&
                f56acSpellState.afterHitCount == 3 &&
                f56acSpellState.successfulFinishCount == 3;
            f56acNoPendingRootCast = !caster->IsNonMeleeSpellCasted(false);
            f56acPassed =
                f56acRootCastResult == SPELL_CAST_OK &&
                f56acFirstChildCastResult == SPELL_CAST_OK &&
                f56acSuppressedMiddleChildCastResult == SPELL_CAST_OK &&
                f56acFinalChildCastResult == SPELL_CAST_OK &&
                f56acRootHealGain > 0 &&
                f56acFirstChildHealGain > 0 &&
                f56acSuppressedMiddleChildHealGain == 0 &&
                f56acFinalChildHealGain > 0 &&
                f56acProcCallbacks && f56acSpellCallbacks &&
                f56acReferencesReady && f56acReferenceRemoved &&
                f56acThreatParity && f56acRecipientRowsReconciled &&
                f56acNoPendingRootCast;
        }
        else
            f56acPassed = false;
        passed = passed && f56acPassed;

        // F56ad composes two distinct child failures in one natural OnProc:
        // child 2 is rejected at CheckCast; child 3 passes CheckCast but its
        // Heal effect is vetoed; child 4 must still complete successfully.
        f56adSecondaryOnlyHostile = map.SummonCreature(
            creatureEntry, 18.0f, 10.0f, 0.0f, 0.0f);
        if (!f56adSecondaryOnlyHostile)
            break;
        f56adSecondaryOnlyHostile->SetFactionTemplateId(hostileFaction);
        f56adSecondaryOnlyHostile->SetLevel(60);
        f56adSecondaryOnlyHostile->SetInCombatWith(secondaryTarget);
        f56adSecondaryOnlyHostile->AddThreat(secondaryTarget, 100.0f);

        // F56ad executes four ordered child attempts: success, CheckCast
        // rejection, OnEffectExecute Heal suppression, then a fresh success.
        f56adProcState = AuraProcFixtureState();
        f56adProcState.rootSpellId = RootHealSpellId;
        f56adProcState.target = caster;
        f56adProcState.secondaryChildTarget = secondaryTarget;
        // All three secondary attempts use the same recipient, allowing the
        // rejected, suppressed and final successful HP deltas to be isolated.
        f56adProcState.tertiaryChildTarget = secondaryTarget;
        f56adProcState.quaternaryChildTarget = secondaryTarget;
        f56adProcState.scriptAttached = caster->HasAura(SimulatorAuraSpellId);
        s_auraProcFixtureState = &f56adProcState;

        f56adSpellState = SpellScriptFixtureState();
        f56adSpellState.rejectCheckNumber = 2;
        f56adSpellState.suppressEffectCheckNumber = 3;
        s_spellScriptFixtureState = &f56adSpellState;

        caster->RemoveAllCooldowns();
        caster->ResetGCD(rootSpellConst);
        caster->SetHealth(1);
        secondaryTarget->SetHealth(1);

        struct F56adThreatSnapshot
        {
            Unit* hostile;
            float healerThreatBefore;
            float secondaryRecipientThreatBefore;
            bool primary;
            bool secondary;
        };
        std::vector<F56adThreatSnapshot> f56adThreatSnapshots;
        uint32 f56adSecondaryObservedRefCount = 0;
        bool f56adSawPrimaryHostile0 = false;
        bool f56adSawPrimaryHostile1 = false;
        bool f56adSawSecondaryHostile0 = false;
        bool f56adSawSecondaryHostile1 = false;
        bool f56adSawSecondaryOnlyHostile = false;

        for (auto* ref = caster->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            f56adThreatSnapshots.push_back({
                hostile,
                threatManager->getThreat(caster),
                threatManager->getThreat(secondaryTarget),
                true,
                false});
            f56adSawPrimaryHostile0 =
                f56adSawPrimaryHostile0 || hostile == hostile0;
            f56adSawPrimaryHostile1 =
                f56adSawPrimaryHostile1 || hostile == hostile1;
        }
        f56adPrimaryRefCount =
            static_cast<uint32>(f56adThreatSnapshots.size());

        for (auto* ref = secondaryTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ++f56adSecondaryObservedRefCount;
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;

            bool alreadyCaptured = false;
            for (F56adThreatSnapshot& snapshot : f56adThreatSnapshots)
            {
                if (snapshot.hostile == hostile)
                {
                    snapshot.secondary = true;
                    alreadyCaptured = true;
                    break;
                }
            }
            if (!alreadyCaptured)
                f56adThreatSnapshots.push_back({
                    hostile,
                    threatManager->getThreat(caster),
                    threatManager->getThreat(secondaryTarget),
                    false,
                    true});

            f56adSawSecondaryHostile0 =
                f56adSawSecondaryHostile0 || hostile == hostile0;
            f56adSawSecondaryHostile1 =
                f56adSawSecondaryHostile1 || hostile == hostile1;
            f56adSawSecondaryOnlyHostile =
                f56adSawSecondaryOnlyHostile ||
                hostile == f56adSecondaryOnlyHostile;
        }
        f56adSecondaryRefCount = f56adSecondaryObservedRefCount;
        for (F56adThreatSnapshot const& snapshot : f56adThreatSnapshots)
            if (snapshot.hostile == f56adSecondaryOnlyHostile)
                f56adSecondaryOnlyUnique = snapshot.secondary && !snapshot.primary;
        bool const f56adReferencesReady =
            f56adSecondaryOnlyHostile != nullptr &&
            f56adPrimaryRefCount == caster->GetHostileRefManager().getSize() &&
            f56adPrimaryRefCount >= 2 &&
            f56adSecondaryRefCount ==
                secondaryTarget->GetHostileRefManager().getSize() &&
            f56adSecondaryRefCount >= 2 &&
            f56adSawPrimaryHostile0 && f56adSawPrimaryHostile1 &&
            f56adSawSecondaryHostile0 && f56adSawSecondaryHostile1 &&
            f56adSawSecondaryOnlyHostile && f56adSecondaryOnlyUnique &&
            // Different recipient sets can have equal cardinality. Require
            // the union to contain the secondary-only hostile instead of
            // assuming the secondary set itself is strictly larger.
            f56adThreatSnapshots.size() >= f56adPrimaryRefCount + 1;

        f56adRootCastResult = f56adReferencesReady
            ? caster->CastSpell(caster, rootSpellConst, false)
            : SPELL_FAILED_ERROR;
        if (f56adRootCastResult == SPELL_CAST_OK)
        {
            caster->Update(playerUpdateMs, playerUpdateMs);
            caster->Update(playerUpdateMs, playerUpdateMs);
        }

        uint32 const f56adTotalPrimaryHeal = caster->GetHealth() > 1
            ? caster->GetHealth() - 1 : 0;
        f56adFirstChildHealGain = f56adProcState.childEffectiveGain;
        f56adRootHealGain = f56adTotalPrimaryHeal >= f56adFirstChildHealGain
            ? f56adTotalPrimaryHeal - f56adFirstChildHealGain : 0;
        f56adRejectedSecondChildHealGain =
            f56adProcState.secondaryChildEffectiveGain;
        f56adSuppressedMiddleChildHealGain =
            f56adProcState.tertiaryChildEffectiveGain;
        f56adFinalChildHealGain =
            f56adProcState.quaternaryChildEffectiveGain;
        f56adFirstChildCastResult = f56adProcState.childCastResult;
        f56adRejectedSecondChildCastResult =
            f56adProcState.secondaryChildCastResult;
        f56adSuppressedMiddleChildCastResult =
            f56adProcState.tertiaryChildCastResult;
        f56adFinalChildCastResult = f56adProcState.quaternaryChildCastResult;

        float const f56adClassThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        f56adRootExpectedPerReference = f56adPrimaryRefCount
            ? f56adClassThreatModifier * static_cast<float>(f56adRootHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(rootSpellConst) /
                static_cast<float>(f56adPrimaryRefCount)
            : 0.0f;
        f56adFirstChildExpectedPerReference = f56adPrimaryRefCount
            ? f56adClassThreatModifier *
                static_cast<float>(f56adFirstChildHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                static_cast<float>(f56adPrimaryRefCount)
            : 0.0f;
        f56adFinalChildExpectedPerReference = f56adSecondaryRefCount
            ? f56adClassThreatModifier *
                static_cast<float>(f56adFinalChildHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                static_cast<float>(f56adSecondaryRefCount)
            : 0.0f;

        f56adThreatParity = noFlatThreat && f56adReferencesReady &&
            f56adRootHealGain > 0 && f56adFirstChildHealGain > 0 &&
            f56adSuppressedMiddleChildHealGain == 0 &&
            f56adFinalChildHealGain > 0 &&
            f56adRootExpectedPerReference > 0.0f &&
            f56adFirstChildExpectedPerReference > 0.0f &&
            f56adFinalChildExpectedPerReference > 0.0f;
        f56adRecipientRowsUnchanged = f56adReferencesReady;
        for (F56adThreatSnapshot const& snapshot : f56adThreatSnapshots)
        {
            if (!snapshot.hostile || !snapshot.hostile->IsInWorld())
            {
                f56adThreatParity = false;
                f56adRecipientRowsUnchanged = false;
                continue;
            }

            float expectedThreat = snapshot.primary
                ? f56adRootExpectedPerReference +
                    f56adFirstChildExpectedPerReference
                : 0.0f;
            if (snapshot.secondary)
                expectedThreat += f56adFinalChildExpectedPerReference;
            float const actualThreat =
                snapshot.hostile->GetThreatManager().getThreat(caster) -
                snapshot.healerThreatBefore;
            if (!Near(actualThreat, expectedThreat))
                f56adThreatParity = false;

            if (snapshot.secondary)
            {
                float const recipientDelta =
                    snapshot.hostile->GetThreatManager().getThreat(secondaryTarget) -
                    snapshot.secondaryRecipientThreatBefore;
                if (!Near(recipientDelta, 0.0f))
                    f56adRecipientRowsUnchanged = false;
                f56adSecondaryRecipientThreatDelta += recipientDelta;
            }
        }

        auto f56adFindSnapshot = [&](Unit* hostile) -> F56adThreatSnapshot const*
        {
            for (F56adThreatSnapshot const& snapshot : f56adThreatSnapshots)
                if (snapshot.hostile == hostile)
                    return &snapshot;
            return nullptr;
        };
        F56adThreatSnapshot const* f56adHostile0Snapshot =
            f56adFindSnapshot(hostile0);
        F56adThreatSnapshot const* f56adHostile1Snapshot =
            f56adFindSnapshot(hostile1);
        F56adThreatSnapshot const* f56adSecondaryOnlySnapshot =
            f56adFindSnapshot(f56adSecondaryOnlyHostile);
        if (f56adHostile0Snapshot && f56adHostile1Snapshot &&
            f56adSecondaryOnlySnapshot)
        {
            f56adSharedHostile0Delta =
                hostile0->GetThreatManager().getThreat(caster) -
                f56adHostile0Snapshot->healerThreatBefore;
            f56adSharedHostile1Delta =
                hostile1->GetThreatManager().getThreat(caster) -
                f56adHostile1Snapshot->healerThreatBefore;
            f56adSecondaryOnlyHostileDelta =
                f56adSecondaryOnlyHostile->GetThreatManager().getThreat(caster) -
                f56adSecondaryOnlySnapshot->healerThreatBefore;
        }
        else
            f56adThreatParity = false;

        f56adProcCallbacks =
            f56adProcState.scriptAttached &&
            f56adProcState.rootCastEndCheckProcCount == 1 &&
            f56adProcState.rootCheckProcCount == 2 &&
            f56adProcState.rootAttackerCheckProcCount == 1 &&
            f56adProcState.rootRecipientCheckProcCount == 1 &&
            f56adProcState.childCheckProcCount == 0 &&
            f56adProcState.onProcCount == 1 &&
            f56adFirstChildCastResult == SPELL_CAST_OK &&
            f56adRejectedSecondChildCastResult == SPELL_FAILED_BAD_TARGETS &&
            f56adSuppressedMiddleChildCastResult == SPELL_CAST_OK &&
            f56adFinalChildCastResult == SPELL_CAST_OK;
        f56adSpellCallbacks =
            f56adSpellState.factoryCount == 4 &&
            f56adSpellState.initCount == 4 &&
            f56adSpellState.checkCount == 4 &&
            f56adSpellState.acceptedCheckCount == 3 &&
            f56adSpellState.rejectedCheckCount == 1 &&
            f56adSpellState.successfulStartCount == 3 &&
            f56adSpellState.onCastCount == 3 &&
            f56adSpellState.effectExecuteCount == 3 &&
            f56adSpellState.effectIndexZeroCount == 3 &&
            f56adSpellState.suppressedEffectCount == 1 &&
            f56adSpellState.hitCount == 2 &&
            f56adSpellState.afterHitCount == 3 &&
            f56adSpellState.successfulFinishCount == 3;
        f56adNoPendingRootCast = !caster->IsNonMeleeSpellCasted(false);
        f56adPassed =
            f56adRootCastResult == SPELL_CAST_OK &&
            f56adFirstChildCastResult == SPELL_CAST_OK &&
            f56adRejectedSecondChildCastResult == SPELL_FAILED_BAD_TARGETS &&
            f56adSuppressedMiddleChildCastResult == SPELL_CAST_OK &&
            f56adFinalChildCastResult == SPELL_CAST_OK &&
            f56adRootHealGain > 0 &&
            f56adFirstChildHealGain > 0 &&
            f56adRejectedSecondChildHealGain == 0 &&
            f56adSuppressedMiddleChildHealGain == 0 &&
            f56adFinalChildHealGain > 0 &&
            secondaryTarget->GetHealth() > 1 &&
            secondaryTarget->GetHealth() - 1 == f56adFinalChildHealGain &&
            f56adProcCallbacks && f56adSpellCallbacks &&
            f56adThreatParity && f56adRecipientRowsUnchanged &&
            f56adNoPendingRootCast;
        passed = passed && f56adPassed;

        // Use a fresh recipient so earlier fixtures cannot leave extra refs
        // or healer-threat rows on this test's denominator.
        f56aeSecondaryTarget = map.SummonCreature(
            creatureEntry, 16.0f, 10.0f, 0.0f, 0.0f);
        f56aeSecondaryOnlyHostile = map.SummonCreature(
            creatureEntry, 20.0f, 10.0f, 0.0f, 0.0f);
        if (!f56aeSecondaryTarget || !f56aeSecondaryOnlyHostile)
            break;
        f56aeSecondaryTarget->SetFactionTemplateId(caster->GetFactionTemplateId());
        f56aeSecondaryTarget->SetLevel(60);
        f56aeSecondaryTarget->SetMaxHealth(5000);
        f56aeSecondaryTarget->SetHealth(1);
        hostile0->SetInCombatWith(f56aeSecondaryTarget);
        hostile1->SetInCombatWith(f56aeSecondaryTarget);
        hostile0->AddThreat(f56aeSecondaryTarget, 100.0f);
        hostile1->AddThreat(f56aeSecondaryTarget, 100.0f);
        f56aeSecondaryOnlyHostile->SetFactionTemplateId(hostileFaction);
        f56aeSecondaryOnlyHostile->SetLevel(60);
        f56aeSecondaryOnlyHostile->SetInCombatWith(f56aeSecondaryTarget);
        f56aeSecondaryOnlyHostile->AddThreat(f56aeSecondaryTarget, 100.0f);

        // Creature creation and the preceding fixtures may leave unrelated
        // proximity/combat references on this fresh actor. Retire those exact
        // source links so the fixture measures a controlled 2-shared + 1-unique
        // recipient topology, without carrying their threat into the assertion.
        for (auto* ref = f56aeSecondaryTarget->GetHostileRefManager().getFirst();
             ref; )
        {
            auto* nextRef = ref->next();
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (hostile && hostile != hostile0 && hostile != hostile1 &&
                hostile != f56aeSecondaryOnlyHostile)
            {
                f56aeSecondaryTarget->GetHostileRefManager().deleteReference(hostile);
                ++f56aeUnexpectedSecondaryRefsRemoved;
            }
            ref = nextRef;
        }

        // F56ae composes a successful earlier child with a later live-recipient
        // invalidation inside the same natural AuraScript OnProc. The fourth
        // sibling must still heal the live primary recipient.
        f56aeProcState = AuraProcFixtureState();
        f56aeProcState.rootSpellId = RootHealSpellId;
        f56aeProcState.target = caster;
        f56aeProcState.secondaryChildTarget = f56aeSecondaryTarget;
        f56aeProcState.tertiaryChildTarget = f56aeSecondaryTarget;
        f56aeProcState.quaternaryChildTarget = caster;
        f56aeProcState.scriptAttached = caster->HasAura(SimulatorAuraSpellId);
        s_auraProcFixtureState = &f56aeProcState;

        f56aeSpellState = SpellScriptFixtureState();
        f56aeSpellState.invalidateTargetCheckNumber = 3;
        f56aeSpellState.invalidateTargetOnStart = f56aeSecondaryTarget;
        s_spellScriptFixtureState = &f56aeSpellState;

        caster->RemoveAllCooldowns();
        caster->ResetGCD(rootSpellConst);
        caster->SetHealth(1);
        f56aeSecondaryTarget->SetHealth(1);

        struct F56aeThreatSnapshot
        {
            Unit* hostile;
            float healerThreatBefore;
            bool primary;
            bool secondary;
            bool finalPrimary;
        };
        std::vector<F56aeThreatSnapshot> f56aeThreatSnapshots;
        bool f56aeSawPrimaryHostile0 = false;
        bool f56aeSawPrimaryHostile1 = false;
        bool f56aeSawSecondaryHostile0 = false;
        bool f56aeSawSecondaryHostile1 = false;
        bool f56aeSawSecondaryOnlyHostile = false;

        for (auto* ref = caster->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;
            f56aeThreatSnapshots.push_back({
                hostile, threatManager->getThreat(caster), true, false, false});
            f56aeSawPrimaryHostile0 =
                f56aeSawPrimaryHostile0 || hostile == hostile0;
            f56aeSawPrimaryHostile1 =
                f56aeSawPrimaryHostile1 || hostile == hostile1;
        }
        f56aePrimaryRefCount =
            static_cast<uint32>(f56aeThreatSnapshots.size());

        for (auto* ref = f56aeSecondaryTarget->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
                break;

            bool alreadyCaptured = false;
            for (F56aeThreatSnapshot& snapshot : f56aeThreatSnapshots)
            {
                if (snapshot.hostile == hostile)
                {
                    snapshot.secondary = true;
                    alreadyCaptured = true;
                    break;
                }
            }
            if (!alreadyCaptured)
                f56aeThreatSnapshots.push_back({
                    hostile, threatManager->getThreat(caster), false, true, false});

            f56aeSawSecondaryHostile0 =
                f56aeSawSecondaryHostile0 || hostile == hostile0;
            f56aeSawSecondaryHostile1 =
                f56aeSawSecondaryHostile1 || hostile == hostile1;
            f56aeSawSecondaryOnlyHostile =
                f56aeSawSecondaryOnlyHostile ||
                hostile == f56aeSecondaryOnlyHostile;
        }
        f56aeSecondaryRefCount =
            static_cast<uint32>(f56aeSecondaryTarget->GetHostileRefManager().getSize());
        for (F56aeThreatSnapshot const& snapshot : f56aeThreatSnapshots)
            if (snapshot.hostile == f56aeSecondaryOnlyHostile)
                f56aeSecondaryOnlyUnique = snapshot.secondary && !snapshot.primary;
        bool const f56aeReferencesReady =
            f56aeSecondaryOnlyHostile != nullptr &&
            f56aePrimaryRefCount == caster->GetHostileRefManager().getSize() &&
            f56aePrimaryRefCount >= 2 &&
            f56aeSecondaryRefCount == f56aeSecondaryTarget->GetHostileRefManager().getSize() &&
            f56aeSecondaryRefCount == 3 &&
            f56aeSawPrimaryHostile0 && f56aeSawPrimaryHostile1 &&
            f56aeSawSecondaryHostile0 && f56aeSawSecondaryHostile1 &&
            f56aeSawSecondaryOnlyHostile && f56aeSecondaryOnlyUnique &&
            f56aeThreatSnapshots.size() == f56aePrimaryRefCount + 1;

        f56aeRootCastResult = f56aeReferencesReady
            ? caster->CastSpell(caster, rootSpellConst, false)
            : SPELL_FAILED_ERROR;
        if (f56aeRootCastResult == SPELL_CAST_OK)
        {
            caster->Update(playerUpdateMs, playerUpdateMs);
            caster->Update(playerUpdateMs, playerUpdateMs);
        }

        // Healing the secondary recipient adds healing-assist threat to the
        // healer in each of that recipient's hostile ThreatManagers. Its
        // secondary-only hostile therefore becomes a new hostile reference
        // on the healer before the fourth sibling heals the primary target.
        // Capture the final live set so the last sibling uses Core's updated
        // denominator rather than the pre-proc primary reference count.
        f56aeFinalPrimaryCoverage = true;
        uint32 f56aeObservedFinalPrimaryRefs = 0;
        for (auto* ref = caster->GetHostileRefManager().getFirst();
             ref; ref = ref->next())
        {
            ThreatManager* threatManager = ref->getSource();
            Unit* hostile = threatManager ? threatManager->getOwner() : nullptr;
            if (!hostile || !hostile->IsInWorld())
            {
                f56aeFinalPrimaryCoverage = false;
                continue;
            }

            ++f56aeObservedFinalPrimaryRefs;
            bool foundSnapshot = false;
            for (F56aeThreatSnapshot& snapshot : f56aeThreatSnapshots)
            {
                if (snapshot.hostile == hostile)
                {
                    snapshot.finalPrimary = true;
                    foundSnapshot = true;
                    break;
                }
            }
            if (!foundSnapshot)
                f56aeFinalPrimaryCoverage = false;
        }
        f56aeFinalPrimaryRefCount =
            static_cast<uint32>(caster->GetHostileRefManager().getSize());
        if (f56aeObservedFinalPrimaryRefs != f56aeFinalPrimaryRefCount ||
            f56aeFinalPrimaryRefCount != f56aePrimaryRefCount + 1)
            f56aeFinalPrimaryCoverage = false;
        for (F56aeThreatSnapshot const& snapshot : f56aeThreatSnapshots)
            if (snapshot.hostile == f56aeSecondaryOnlyHostile)
                f56aeSecondaryOnlyFinalPrimary = snapshot.finalPrimary;
        f56aeFinalPrimaryCoverage =
            f56aeFinalPrimaryCoverage && f56aeSecondaryOnlyFinalPrimary;

        uint32 const f56aeTotalPrimaryHeal = caster->GetHealth() > 1
            ? caster->GetHealth() - 1 : 0;
        f56aeFirstChildHealGain = f56aeProcState.childEffectiveGain;
        f56aeSecondChildHealGain = f56aeProcState.secondaryChildEffectiveGain;
        f56aeInvalidatedChildHealGain = f56aeProcState.tertiaryChildEffectiveGain;
        f56aeFinalChildHealGain = f56aeProcState.quaternaryChildEffectiveGain;
        uint32 const f56aePrimaryChildHeal =
            f56aeFirstChildHealGain + f56aeFinalChildHealGain;
        f56aeRootHealGain = f56aeTotalPrimaryHeal >= f56aePrimaryChildHeal
            ? f56aeTotalPrimaryHeal - f56aePrimaryChildHeal : 0;
        f56aeFirstChildCastResult = f56aeProcState.childCastResult;
        f56aeSecondChildCastResult = f56aeProcState.secondaryChildCastResult;
        f56aeInvalidatedChildCastResult = f56aeProcState.tertiaryChildCastResult;
        f56aeFinalChildCastResult = f56aeProcState.quaternaryChildCastResult;

        float const f56aeClassThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        f56aeRootExpectedPerReference = f56aePrimaryRefCount
            ? f56aeClassThreatModifier * static_cast<float>(f56aeRootHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(rootSpellConst) /
                static_cast<float>(f56aePrimaryRefCount)
            : 0.0f;
        f56aeFirstChildExpectedPerReference = f56aePrimaryRefCount
            ? f56aeClassThreatModifier * static_cast<float>(f56aeFirstChildHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                static_cast<float>(f56aePrimaryRefCount)
            : 0.0f;
        f56aeSecondChildExpectedPerReference = f56aeSecondaryRefCount
            ? f56aeClassThreatModifier * static_cast<float>(f56aeSecondChildHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                static_cast<float>(f56aeSecondaryRefCount)
            : 0.0f;
        f56aeFinalChildExpectedPerReference = f56aeFinalPrimaryRefCount
            ? f56aeClassThreatModifier * static_cast<float>(f56aeFinalChildHealGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst) /
                static_cast<float>(f56aeFinalPrimaryRefCount)
            : 0.0f;

        f56aeThreatParity = noFlatThreat && f56aeReferencesReady &&
            f56aeFinalPrimaryCoverage &&
            f56aeRootHealGain > 0 && f56aeFirstChildHealGain > 0 &&
            f56aeSecondChildHealGain > 0 && f56aeInvalidatedChildHealGain == 0 &&
            f56aeFinalChildHealGain > 0 &&
            f56aeRootExpectedPerReference > 0.0f &&
            f56aeFirstChildExpectedPerReference > 0.0f &&
            f56aeSecondChildExpectedPerReference > 0.0f &&
            f56aeFinalChildExpectedPerReference > 0.0f;
        for (F56aeThreatSnapshot const& snapshot : f56aeThreatSnapshots)
        {
            if (!snapshot.hostile || !snapshot.hostile->IsInWorld())
            {
                f56aeThreatParity = false;
                continue;
            }
            float expectedThreat = snapshot.primary
                ? f56aeRootExpectedPerReference +
                    f56aeFirstChildExpectedPerReference
                : 0.0f;
            if (snapshot.secondary)
                expectedThreat += f56aeSecondChildExpectedPerReference;
            if (snapshot.finalPrimary)
                expectedThreat += f56aeFinalChildExpectedPerReference;
            float const actualThreat =
                snapshot.hostile->GetThreatManager().getThreat(caster) -
                snapshot.healerThreatBefore;
            if (!Near(actualThreat, expectedThreat))
                f56aeThreatParity = false;
        }

        auto f56aeFindSnapshot = [&](Unit* hostile) -> F56aeThreatSnapshot const*
        {
            for (F56aeThreatSnapshot const& snapshot : f56aeThreatSnapshots)
                if (snapshot.hostile == hostile)
                    return &snapshot;
            return nullptr;
        };
        F56aeThreatSnapshot const* f56aeHostile0Snapshot =
            f56aeFindSnapshot(hostile0);
        F56aeThreatSnapshot const* f56aeHostile1Snapshot =
            f56aeFindSnapshot(hostile1);
        F56aeThreatSnapshot const* f56aeSecondaryOnlySnapshot =
            f56aeFindSnapshot(f56aeSecondaryOnlyHostile);
        if (f56aeHostile0Snapshot && f56aeHostile1Snapshot &&
            f56aeSecondaryOnlySnapshot)
        {
            f56aeSharedHostile0Delta =
                hostile0->GetThreatManager().getThreat(caster) -
                f56aeHostile0Snapshot->healerThreatBefore;
            f56aeSharedHostile1Delta =
                hostile1->GetThreatManager().getThreat(caster) -
                f56aeHostile1Snapshot->healerThreatBefore;
            f56aeSecondaryOnlyHostileDelta =
                f56aeSecondaryOnlyHostile->GetThreatManager().getThreat(caster) -
                f56aeSecondaryOnlySnapshot->healerThreatBefore;
        }
        else
            f56aeThreatParity = false;

        f56aeTargetInvalidated =
            f56aeSpellState.invalidatedTargetCount == 1 &&
            !f56aeSecondaryTarget->IsAlive() && f56aeSecondaryTarget->GetHealth() == 0;
        f56aeProcCallbacks =
            f56aeProcState.scriptAttached &&
            f56aeProcState.rootCastEndCheckProcCount == 1 &&
            f56aeProcState.rootCheckProcCount == 2 &&
            f56aeProcState.rootAttackerCheckProcCount == 1 &&
            f56aeProcState.rootRecipientCheckProcCount == 1 &&
            f56aeProcState.childCheckProcCount == 0 &&
            f56aeProcState.onProcCount == 1 &&
            f56aeFirstChildCastResult == SPELL_CAST_OK &&
            f56aeSecondChildCastResult == SPELL_CAST_OK &&
            f56aeInvalidatedChildCastResult == SPELL_CAST_OK &&
            f56aeFinalChildCastResult == SPELL_CAST_OK;
        f56aeSpellCallbacks =
            f56aeSpellState.factoryCount == 4 &&
            f56aeSpellState.initCount == 4 &&
            f56aeSpellState.checkCount == 4 &&
            f56aeSpellState.acceptedCheckCount == 4 &&
            f56aeSpellState.rejectedCheckCount == 0 &&
            f56aeSpellState.successfulStartCount == 4 &&
            f56aeSpellState.invalidatedTargetCount == 1 &&
            f56aeSpellState.onCastCount == 4 &&
            f56aeSpellState.successfulFinishCount == 4;
        f56aeNoPendingRootCast = !caster->IsNonMeleeSpellCasted(false);
        f56aePassed =
            f56aeRootCastResult == SPELL_CAST_OK &&
            f56aeFirstChildCastResult == SPELL_CAST_OK &&
            f56aeSecondChildCastResult == SPELL_CAST_OK &&
            f56aeInvalidatedChildCastResult == SPELL_CAST_OK &&
            f56aeFinalChildCastResult == SPELL_CAST_OK &&
            f56aeRootHealGain > 0 && f56aeFirstChildHealGain > 0 &&
            f56aeSecondChildHealGain > 0 && f56aeInvalidatedChildHealGain == 0 &&
            f56aeFinalChildHealGain > 0 &&
            f56aeTargetInvalidated && f56aeProcCallbacks &&
            f56aeSpellCallbacks && f56aeThreatParity && f56aeNoPendingRootCast;
        passed = passed && f56aePassed;

        if (caster->HasAura(SimulatorAuraSpellId))
            caster->RemoveAurasDueToSpell(SimulatorAuraSpellId);
        f56wAuraRestored = !caster->HasAura(SimulatorAuraSpellId);
        s_auraProcFixtureState = nullptr;
        s_spellScriptFixtureState = nullptr;
        f56wChildSpell->ScriptId = f56wOldChildScriptId;
        Script* const f56wRemovedChildFixture = ExchangeScriptForSimulator(
            f56wSyntheticChildScriptId, f56wPreviousChildScript);
        f56wScriptSlotRestored =
            f56wRemovedChildFixture == &f56wChildFixtureScript &&
            f56wChildSpell->ScriptId == f56wOldChildScriptId;

        f56wPassed =
            f56wRejectedRootCastResult == SPELL_CAST_OK &&
            f56wRejectedRootHealGain > 0 &&
            f56wRejectedChildHealGain == 0 &&
            f56wRejectedProcCallbacks &&
            f56wRejectedSpellCallbacks &&
            f56wRejectedThreatParity &&
            f56wRecoveryRootCastResult == SPELL_CAST_OK &&
            f56wRecoveryProcCallbacks &&
            f56wRecoverySpellCallbacks &&
            f56wRecoveryThreatParity &&
            f56wNoPendingRootCast &&
            f56wAuraRestored &&
            f56wScriptSlotRestored;
        passed = passed && f56wPassed && f56xPassed;
    }
    while (false);

    if (caster->HasAura(SimulatorAuraSpellId))
        caster->RemoveAurasDueToSpell(SimulatorAuraSpellId);
    actorAuraRestored = !caster->HasAura(SimulatorAuraSpellId);

    s_auraProcFixtureState = nullptr;
    auraSpell->ScriptId = oldAuraScriptId;
    Script* const removedFixture =
        ExchangeScriptForSimulator(syntheticScriptId, previousScript);
    scriptSlotRestored =
        removedFixture == &fixtureScript &&
        auraSpell->ScriptId == oldAuraScriptId;
    passed = passed && actorAuraRestored && scriptSlotRestored;

    ObjectGuid const auraSourceGuid =
        auraSource ? auraSource->GetObjectGuid() : ObjectGuid();
    ObjectGuid const hostile0Guid =
        hostile0 ? hostile0->GetObjectGuid() : ObjectGuid();
    ObjectGuid const hostile1Guid =
        hostile1 ? hostile1->GetObjectGuid() : ObjectGuid();
    ObjectGuid const hostile2Guid =
        hostile2 ? hostile2->GetObjectGuid() : ObjectGuid();
    ObjectGuid const secondaryTargetGuid =
        secondaryTarget ? secondaryTarget->GetObjectGuid() : ObjectGuid();
    ObjectGuid const f56ySecondaryOnlyHostileGuid =
        f56ySecondaryOnlyHostile ?
            f56ySecondaryOnlyHostile->GetObjectGuid() : ObjectGuid();
    ObjectGuid const f56zSecondaryOnlyHostileGuid =
        f56zSecondaryOnlyHostile ?
            f56zSecondaryOnlyHostile->GetObjectGuid() : ObjectGuid();
    ObjectGuid const f56abSecondaryOnlyHostileGuid =
        f56abSecondaryOnlyHostile ?
            f56abSecondaryOnlyHostile->GetObjectGuid() : ObjectGuid();
    ObjectGuid const f56acSecondaryOnlyHostileGuid =
        f56acSecondaryOnlyHostile ?
            f56acSecondaryOnlyHostile->GetObjectGuid() : ObjectGuid();
    ObjectGuid const f56adSecondaryOnlyHostileGuid =
        f56adSecondaryOnlyHostile ?
            f56adSecondaryOnlyHostile->GetObjectGuid() : ObjectGuid();
    ObjectGuid const f56aeSecondaryOnlyHostileGuid =
        f56aeSecondaryOnlyHostile ?
            f56aeSecondaryOnlyHostile->GetObjectGuid() : ObjectGuid();
    ObjectGuid const f56aeSecondaryTargetGuid =
        f56aeSecondaryTarget ?
            f56aeSecondaryTarget->GetObjectGuid() : ObjectGuid();
    if (auraSource)
        map.AddObjectToRemoveList(auraSource);
    if (hostile0)
        map.AddObjectToRemoveList(hostile0);
    if (hostile1)
        map.AddObjectToRemoveList(hostile1);
    if (hostile2)
        map.AddObjectToRemoveList(hostile2);
    if (secondaryTarget)
        map.AddObjectToRemoveList(secondaryTarget);
    if (f56ySecondaryOnlyHostile)
        map.AddObjectToRemoveList(f56ySecondaryOnlyHostile);
    if (f56zSecondaryOnlyHostile)
        map.AddObjectToRemoveList(f56zSecondaryOnlyHostile);
    if (f56abSecondaryOnlyHostile)
        map.AddObjectToRemoveList(f56abSecondaryOnlyHostile);
    if (f56acSecondaryOnlyHostile)
        map.AddObjectToRemoveList(f56acSecondaryOnlyHostile);
    if (f56adSecondaryOnlyHostile)
        map.AddObjectToRemoveList(f56adSecondaryOnlyHostile);
    if (f56aeSecondaryOnlyHostile)
        map.AddObjectToRemoveList(f56aeSecondaryOnlyHostile);
    if (f56aeSecondaryTarget)
        map.AddObjectToRemoveList(f56aeSecondaryTarget);
    map.Update(1);

    bool const fixtureActorsRemoved =
        (!auraSourceGuid || map.GetCreature(auraSourceGuid) == nullptr) &&
        (!hostile0Guid || map.GetCreature(hostile0Guid) == nullptr) &&
        (!hostile1Guid || map.GetCreature(hostile1Guid) == nullptr) &&
        (!hostile2Guid || map.GetCreature(hostile2Guid) == nullptr) &&
        (!secondaryTargetGuid || map.GetCreature(secondaryTargetGuid) == nullptr) &&
        (!f56ySecondaryOnlyHostileGuid ||
            map.GetCreature(f56ySecondaryOnlyHostileGuid) == nullptr) &&
        (!f56zSecondaryOnlyHostileGuid ||
            map.GetCreature(f56zSecondaryOnlyHostileGuid) == nullptr) &&
        (!f56abSecondaryOnlyHostileGuid ||
            map.GetCreature(f56abSecondaryOnlyHostileGuid) == nullptr) &&
        (!f56acSecondaryOnlyHostileGuid ||
            map.GetCreature(f56acSecondaryOnlyHostileGuid) == nullptr) &&
        (!f56adSecondaryOnlyHostileGuid ||
            map.GetCreature(f56adSecondaryOnlyHostileGuid) == nullptr) &&
        (!f56aeSecondaryOnlyHostileGuid ||
            map.GetCreature(f56aeSecondaryOnlyHostileGuid) == nullptr) &&
        (!f56aeSecondaryTargetGuid ||
            map.GetCreature(f56aeSecondaryTargetGuid) == nullptr);
    bool const fixtureCleanupPassed =
        actorAuraRestored && scriptSlotRestored && fixtureActorsRemoved;
    passed = passed && fixtureCleanupPassed;

    sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
        "[PartyBotSimulator] F56f natural Player AuraScript proc: "
        "naturalPlayerCast=1 rootSpell=%u castResult=%u class=%u "
        "rootCheck=%u castEndCheck=%u attackerCheck=%u recipientCheck=%u childCheck=%u "
        "onProc=%u childCast=%u rootGain=%u childGain=%u totalGain=%u refs=%u "
        "hostileRefCoverage=%u allThreatRefsMatch=%u noFlatThreat=%u "
        "expectedPerReference=%.3f secondaryExpectedPerReference=%.3f combinedExpectedOnSharedRefs=%.3f actualThreat=%.3f/%.3f "
        "callbackParity=%u threatParity=%u noPendingRootCast=%u "
        "actorAuraRestored=%u scriptSlotRestored=%u fixtureActorsRemoved=%u.",
        RootHealSpellId, static_cast<uint32>(castResult),
        static_cast<uint32>(caster->GetClass()),
        state.rootCheckProcCount, state.rootCastEndCheckProcCount,
        state.rootAttackerCheckProcCount, state.rootRecipientCheckProcCount,
        state.childCheckProcCount, state.onProcCount,
        state.childCastResult == SPELL_CAST_OK,
        rootGain, state.childEffectiveGain, totalEffectiveGain, hostileRefCount,
        hostileRefCoverage, allThreatRefsMatch, noFlatThreat,
        expectedPerReference, secondaryExpectedPerReference,
        combinedSharedThreatPerReference, hostile0Delta, hostile1Delta,
        callbackParity, threatParity, noPendingRootCast,
        actorAuraRestored, scriptSlotRestored, fixtureActorsRemoved);

    if (f56fPassed && fixtureCleanupPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56f used a real in-world Priest Player's non-triggered Desperate Prayer cast to generate the natural helpful heal-impact proc; the cast-end-only proc was rejected, Core ran one AuraScript attacker/recipient check pair and one triggered Lesser Heal child, both heal gains matched, every live hostile ThreatManager delta matched Core's full-reference heal-assist split, the root cast settled and all temporary aura/script/actor state was restored.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56f natural Player AuraScript proc-generation fixture failed.");

    // Always print F56g details so a rejected graph edge is diagnosable.
    sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
        "[PartyBotSimulator] F56g AuraScript child-recipient fan-out: rootSpell=%u childSpell=%u onProc=%u childCasts=%u primaryRecipient=%u secondaryRecipient=%u primaryChildGain=%u secondaryChildGain=%u primaryRefs=%u primaryThreatParity=%u secondaryRefs=%u secondaryRefCoverage=%u secondaryExpectedPerReference=%.3f secondaryCombinedExpected=%.3f secondaryThreat=%.3f/%.3f secondaryThreatParity=%u uniqueSecondaryRef=%u uniqueSecondaryThreat=%.3f uniqueSecondaryExpected=%.3f uniqueSecondaryRefExcludedFromPrimary=%u exactRecipientSet=%u noFlatThreat=%u cleanup=%u.",
        RootHealSpellId, ChildHealSpellId, state.onProcCount,
        state.childCastResult == SPELL_CAST_OK &&
            state.secondaryChildCastResult == SPELL_CAST_OK ? 2u : 0u,
        state.primaryChildTarget == caster,
        state.secondaryChildTarget == secondaryTarget,
        state.childEffectiveGain, state.secondaryChildEffectiveGain,
        hostileRefCount, threatParity, secondaryRefCount,
        secondaryRefCoverage, secondaryExpectedPerReference,
        combinedSharedThreatPerReference,
        secondaryHostile0Delta, secondaryHostile1Delta, secondaryThreatParity,
        secondaryUniqueRefCoverage ? 1u : 0u,
        secondaryHostile2Delta, secondaryExpectedPerReference,
        secondaryUniqueRefExcludedFromPrimary ? 1u : 0u,
        exactChildRecipientSet, noFlatThreat, fixtureCleanupPassed);
    if (f56gPassed && fixtureCleanupPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56g extended the natural Player-cast AuraScript proc to a second distinct heal recipient; the two shared hostile references matched the combined primary and secondary Core assist-threat splits.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56g child-recipient fan-out fixture failed or did not match the per-hostile threat split.");

    sLog.Out(LOG_BASIC, f56hPassed && fixtureCleanupPassed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56h secondary-only hostile-reference threat split: secondaryRefs=%u sharedRefs=2 secondaryUniqueRefs=%u uniqueRefExcludedFromPrimary=%u baselineClean=%u sharedActual=%.3f/%.3f sharedExpected=%.3f uniqueActual=%.3f uniqueExpected=%.3f uniqueOnlySecondary=%u threatParity=%u cleanup=%u.",
        secondaryRefCount,
        secondaryUniqueRefCoverage ? 1u : 0u,
        secondaryUniqueRefExcludedFromPrimary ? 1u : 0u,
        secondaryUniqueThreatBaselineClean ? 1u : 0u,
        secondaryHostile0Delta, secondaryHostile1Delta,
        combinedSharedThreatPerReference, secondaryHostile2Delta,
        secondaryExpectedPerReference,
        Near(secondaryHostile2Delta, secondaryExpectedPerReference) ? 1u : 0u,
        f56hPassed ? 1u : 0u, fixtureCleanupPassed ? 1u : 0u);
    if (f56hPassed && fixtureCleanupPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56h proved a recipient-only hostile reference receives exactly the secondary triggered Heal's Core assist-threat share, while the two shared references receive the combined primary and secondary shares and the secondary-only hostile is absent from the primary recipient's set.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56h secondary-only hostile-reference threat split fixture failed.");

    sLog.Out(LOG_BASIC, f56wPassed && fixtureCleanupPassed
        ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56w natural AuraScript rejected-child recovery: "
        "rejectedRootCast=%u rejectedChildCast=%u rejectedChildCheck=%u "
        "rejectedRootHealGain=%u rejectedChildHealGain=%u rejectedExpected=%.3f "
        "rejectedThreat=%.3f/%.3f rejectedThreatParity=%u "
        "recoveryRootCast=%u recoveryChildCast=%u recoveryChildCheck=%u "
        "recoveryRootHealGain=%u recoveryChildHealGain=%u recoveryExpected=%.3f "
        "recoveryThreat=%.3f/%.3f recoveryThreatParity=%u "
        "procScriptAttached=%u rejectedProcOnProc=%u recoveryProcOnProc=%u "
        "rejectedSpellFactory=%u recoverySpellFactory=%u "
        "procCallbacks=%u rejectedSpellCallbacks=%u recoverySpellCallbacks=%u "
        "hostileRefs=%u noPendingRoot=%u auraRestored=%u "
        "scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56wRejectedRootCastResult),
        static_cast<uint32>(f56wRejectedChildCastResult),
        f56wRejectedSpellState.rejectedCheckCount,
        f56wRejectedRootHealGain, f56wRejectedChildHealGain,
        f56wRejectedExpectedPerReference,
        f56wRejectedHostile0Delta, f56wRejectedHostile1Delta,
        f56wRejectedThreatParity ? 1u : 0u,
        static_cast<uint32>(f56wRecoveryRootCastResult),
        static_cast<uint32>(f56wRecoveryChildCastResult),
        f56wRecoverySpellState.acceptedCheckCount,
        f56wRecoveryRootHealGain, f56wRecoveryChildHealGain,
        f56wRecoveryExpectedPerReference,
        f56wRecoveryHostile0Delta, f56wRecoveryHostile1Delta,
        f56wRecoveryThreatParity ? 1u : 0u,
        f56wRejectedProcState.scriptAttached ? 1u : 0u,
        f56wRejectedProcState.onProcCount,
        f56wRecoveryProcState.onProcCount,
        f56wRejectedSpellState.factoryCount,
        f56wRecoverySpellState.factoryCount,
        f56wRejectedProcCallbacks && f56wRecoveryProcCallbacks ? 1u : 0u,
        f56wRejectedSpellCallbacks ? 1u : 0u,
        f56wRecoverySpellCallbacks ? 1u : 0u,
        f56wHostileRefCount, f56wNoPendingRootCast ? 1u : 0u,
        f56wAuraRestored ? 1u : 0u,
        f56wScriptSlotRestored ? 1u : 0u,
        fixtureCleanupPassed ? 1u : 0u);
    if (f56wPassed && fixtureCleanupPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56w rejected the natural AuraScript-triggered Lesser Heal at Core SpellScript OnCheckCast with no child heal or child threat, then a fresh independent Player root/proc completed both Core heals with exact combined per-reference threat and restored all temporary state.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56w natural AuraScript rejected-child recovery fixture failed.");


    sLog.Out(LOG_BASIC, f56xPassed && fixtureCleanupPassed
        ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56x natural AuraScript child effect suppression: "
        "suppressedRootCast=%u suppressedChildCast=%u suppressedRootHealGain=%u "
        "suppressedChildHealGain=%u suppressedExpected=%.3f "
        "suppressedThreat=%.3f/%.3f suppressedEffect=%u "
        "suppressedHit=%u suppressedAfterHit=%u suppressedFinish=%u "
        "suppressedProcCallbacks=%u suppressedSpellCallbacks=%u "
        "recoveryRootCast=%u recoveryChildCast=%u recoveryRootHealGain=%u "
        "recoveryChildHealGain=%u recoveryExpected=%.3f recoveryThreat=%.3f/%.3f "
        "recoveryHit=%u recoveryAfterHit=%u recoveryFinish=%u "
        "recoveryProcCallbacks=%u recoverySpellCallbacks=%u "
        "hostileRefs=%u noPendingRoot=%u scriptSlotRestored=%u cleanup=%u.",
        static_cast<uint32>(f56xSuppressedTrial.rootCastResult),
        static_cast<uint32>(f56xSuppressedTrial.childCastResult),
        f56xSuppressedTrial.rootHealGain,
        f56xSuppressedTrial.childHealGain,
        f56xSuppressedTrial.expectedPerReference,
        f56xSuppressedTrial.hostile0Delta,
        f56xSuppressedTrial.hostile1Delta,
        f56xSuppressedSpellState.suppressedEffectCount,
        f56xSuppressedSpellState.hitCount,
        f56xSuppressedSpellState.afterHitCount,
        f56xSuppressedSpellState.successfulFinishCount,
        f56xSuppressedTrial.procCallbacks ? 1u : 0u,
        f56xSuppressedTrial.spellCallbacks ? 1u : 0u,
        static_cast<uint32>(f56xRecoveryTrial.rootCastResult),
        static_cast<uint32>(f56xRecoveryTrial.childCastResult),
        f56xRecoveryTrial.rootHealGain,
        f56xRecoveryTrial.childHealGain,
        f56xRecoveryTrial.expectedPerReference,
        f56xRecoveryTrial.hostile0Delta,
        f56xRecoveryTrial.hostile1Delta,
        f56xRecoverySpellState.hitCount,
        f56xRecoverySpellState.afterHitCount,
        f56xRecoverySpellState.successfulFinishCount,
        f56xRecoveryTrial.procCallbacks ? 1u : 0u,
        f56xRecoveryTrial.spellCallbacks ? 1u : 0u,
        f56xSuppressedTrial.hostileRefCount,
        f56xNoPendingRootCast ? 1u : 0u,
        f56wScriptSlotRestored ? 1u : 0u,
        fixtureCleanupPassed ? 1u : 0u);
    if (f56xPassed && fixtureCleanupPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56x let the natural Player AuraScript trigger its Lesser Heal child through CheckCast and the complete callback chain, suppressed only the child Heal effect at OnEffectExecute with exact root-only threat, then completed both heals on a fresh independent proc.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56x natural AuraScript child effect-suppression fixture failed.");

    sLog.Out(LOG_BASIC, f56yPassed && fixtureCleanupPassed
        ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56y sibling AuraScript child CheckCast isolation: "
        "rootCast=%u primaryChildCast=%u secondaryChildCast=%u "
        "primaryHeal=%u primaryChildHeal=%u secondaryChildHeal=%u "
        "primaryRefs=%u secondaryRefs=%u primaryExpected=%.3f secondaryExpected=%.3f "
        "sharedThreat0=%.3f sharedThreat1=%.3f secondaryOnlyThreat=%.3f "
        "secondaryRecipientThreatDelta=%.3f secondaryOnlyUnique=%u "
        "procCallbacks=%u spellCallbacks=%u "
        "threatParity=%u recipientRowsUnchanged=%u pendingRoot=%u cleanup=%u.",
        static_cast<uint32>(f56yRootCastResult),
        static_cast<uint32>(f56yPrimaryChildCastResult),
        static_cast<uint32>(f56ySecondaryChildCastResult),
        f56yPrimaryHealGain, f56yPrimaryChildHealGain,
        f56ySecondaryChildHealGain, f56yPrimaryRefCount,
        f56ySecondaryRefCount, f56yPrimaryExpectedPerReference,
        f56ySecondaryExpectedPerReference, f56ySharedHostile0Delta,
        f56ySharedHostile1Delta, f56ySecondaryOnlyHostileDelta,
        f56ySecondaryRecipientThreatDelta,
        f56ySecondaryOnlyUnique ? 1u : 0u,
        f56yProcCallbacks ? 1u : 0u, f56ySpellCallbacks ? 1u : 0u,
        f56yThreatParity ? 1u : 0u,
        f56yRecipientRowsUnchanged ? 1u : 0u,
        f56yNoPendingRootCast ? 1u : 0u,
        fixtureCleanupPassed ? 1u : 0u);
    if (f56yPassed && fixtureCleanupPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56y rejected the first natural AuraScript child at CheckCast while the second sibling child still healed its independent recipient; only the successful sibling received its recipient-scoped Heal threat, shared hostile deltas matched both live recipient sets, and the secondary recipient's threat rows were unchanged.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56y sibling child isolation fixture failed.");

    sLog.Out(LOG_BASIC, f56zPassed && fixtureCleanupPassed
        ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56z sibling success then CheckCast rejection isolation: "
        "rootCast=%u firstChildCast=%u secondChildCast=%u "
        "rootHeal=%u firstChildHeal=%u rejectedSecondChildHeal=%u "
        "primaryRefs=%u secondaryRefs=%u rootExpected=%.3f firstChildExpected=%.3f "
        "sharedThreat0=%.3f sharedThreat1=%.3f secondaryOnlyThreat=%.3f "
        "secondaryRecipientThreatDelta=%.3f procCallbacks=%u spellCallbacks=%u "
        "threatParity=%u recipientRowsUnchanged=%u pendingRoot=%u cleanup=%u.",
        static_cast<uint32>(f56zRootCastResult),
        static_cast<uint32>(f56zFirstChildCastResult),
        static_cast<uint32>(f56zRejectedSecondChildCastResult),
        f56zRootHealGain, f56zFirstChildHealGain,
        f56zRejectedSecondChildHealGain, f56zPrimaryRefCount,
        f56zSecondaryRefCount, f56zRootExpectedPerReference,
        f56zFirstChildExpectedPerReference, f56zSharedHostile0Delta,
        f56zSharedHostile1Delta, f56zSecondaryOnlyHostileDelta,
        f56zSecondaryRecipientThreatDelta,
        f56zProcCallbacks ? 1u : 0u, f56zSpellCallbacks ? 1u : 0u,
        f56zThreatParity ? 1u : 0u,
        f56zRecipientRowsUnchanged ? 1u : 0u,
        f56zNoPendingRootCast ? 1u : 0u,
        fixtureCleanupPassed ? 1u : 0u);
    if (f56zPassed && fixtureCleanupPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56z completed the first AuraScript sibling child and retained its Heal/threat effects when the second sibling was rejected at CheckCast; the rejected sibling produced no Heal/threat and did not alter the secondary recipient's threat rows.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56z sibling success/rejected-later isolation fixture failed.");

    sLog.Out(LOG_BASIC, f56aaPassed && fixtureCleanupPassed
        ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56aa sibling continuation after middle CheckCast rejection: "
        "rootCast=%u firstChildCast=%u rejectedMiddleChildCast=%u finalChildCast=%u "
        "rootHeal=%u firstChildHeal=%u rejectedMiddleChildHeal=%u finalChildHeal=%u "
        "primaryRefs=%u secondaryRefs=%u rootExpected=%.3f firstChildExpected=%.3f finalChildExpected=%.3f "
        "sharedThreat0=%.3f sharedThreat1=%.3f secondaryOnlyThreat=%.3f "
        "secondaryRecipientThreatDelta=%.3f procCallbacks=%u spellCallbacks=%u "
        "threatParity=%u recipientRowsUnchanged=%u pendingRoot=%u cleanup=%u.",
        static_cast<uint32>(f56aaRootCastResult),
        static_cast<uint32>(f56aaFirstChildCastResult),
        static_cast<uint32>(f56aaRejectedMiddleChildCastResult),
        static_cast<uint32>(f56aaFinalChildCastResult),
        f56aaRootHealGain, f56aaFirstChildHealGain,
        f56aaRejectedMiddleChildHealGain, f56aaFinalChildHealGain,
        f56aaPrimaryRefCount, f56aaSecondaryRefCount,
        f56aaRootExpectedPerReference, f56aaFirstChildExpectedPerReference,
        f56aaFinalChildExpectedPerReference, f56aaSharedHostile0Delta,
        f56aaSharedHostile1Delta, f56aaSecondaryOnlyHostileDelta,
        f56aaSecondaryRecipientThreatDelta,
        f56aaProcCallbacks ? 1u : 0u, f56aaSpellCallbacks ? 1u : 0u,
        f56aaThreatParity ? 1u : 0u,
        f56aaRecipientRowsUnchanged ? 1u : 0u,
        f56aaNoPendingRootCast ? 1u : 0u,
        fixtureCleanupPassed ? 1u : 0u);
    if (f56aaPassed && fixtureCleanupPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56aa continued a natural AuraScript OnProc sibling sequence after its middle child was rejected at CheckCast; the first and third children both healed, the middle child had no effect, and all per-recipient threat rows matched only the successful casts.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56aa three-sibling continuation fixture failed.");

    sLog.Out(LOG_BASIC, f56abPassed && fixtureCleanupPassed
        ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56ab sibling continuation after middle OnEffectExecute suppression: "
        "rootCast=%u firstChildCast=%u suppressedMiddleChildCast=%u finalChildCast=%u "
        "rootHeal=%u firstChildHeal=%u suppressedMiddleChildHeal=%u finalChildHeal=%u "
        "primaryRefs=%u secondaryRefs=%u rootExpected=%.3f firstChildExpected=%.3f finalChildExpected=%.3f "
        "sharedThreat0=%.3f sharedThreat1=%.3f secondaryOnlyThreat=%.3f "
        "secondaryRecipientThreatDelta=%.3f secondaryOnlyUnique=%u middleEffectSuppressed=%u "
        "hitCount=%u afterHitCount=%u finishCount=%u procCallbacks=%u spellCallbacks=%u "
        "threatParity=%u recipientRowsUnchanged=%u pendingRoot=%u cleanup=%u.",
        static_cast<uint32>(f56abRootCastResult),
        static_cast<uint32>(f56abFirstChildCastResult),
        static_cast<uint32>(f56abSuppressedMiddleChildCastResult),
        static_cast<uint32>(f56abFinalChildCastResult),
        f56abRootHealGain, f56abFirstChildHealGain,
        f56abSuppressedMiddleChildHealGain, f56abFinalChildHealGain,
        f56abPrimaryRefCount, f56abSecondaryRefCount,
        f56abRootExpectedPerReference, f56abFirstChildExpectedPerReference,
        f56abFinalChildExpectedPerReference, f56abSharedHostile0Delta,
        f56abSharedHostile1Delta, f56abSecondaryOnlyHostileDelta,
        f56abSecondaryRecipientThreatDelta,
        f56abSecondaryOnlyUnique ? 1u : 0u,
        f56abSpellState.suppressedEffectCount,
        f56abSpellState.hitCount, f56abSpellState.afterHitCount,
        f56abSpellState.successfulFinishCount,
        f56abProcCallbacks ? 1u : 0u, f56abSpellCallbacks ? 1u : 0u,
        f56abThreatParity ? 1u : 0u,
        f56abRecipientRowsUnchanged ? 1u : 0u,
        f56abNoPendingRootCast ? 1u : 0u,
        fixtureCleanupPassed ? 1u : 0u);
    if (f56abPassed && fixtureCleanupPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56ab continued a natural AuraScript OnProc sibling sequence after the middle child passed CheckCast but its Heal effect was suppressed at OnEffectExecute; the third sibling still healed, only successful Heal effects contributed threat, and all three children completed the expected AfterHit/Finish callbacks.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56ab three-sibling continuation fixture failed.");

    sLog.Out(LOG_BASIC, f56acPassed && fixtureCleanupPassed
        ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56ac sibling suppression after recipient-reference contraction: "
        "rootCast=%u firstChildCast=%u suppressedMiddleChildCast=%u finalChildCast=%u "
        "rootHeal=%u firstChildHeal=%u suppressedMiddleChildHeal=%u finalChildHeal=%u "
        "primaryRefs=%u initialSecondaryRefs=%u finalSecondaryRefs=%u referencesReady=%u "
        "rootExpected=%.3f firstChildExpected=%.3f finalChildExpected=%.3f "
        "sharedThreat0=%.3f sharedThreat1=%.3f removedHostileHealerThreatDelta=%.3f "
        "removedRecipientThreatBefore=%.3f removedRecipientThreatAfter=%.3f "
        "referenceRemoved=%u middleEffectSuppressed=%u "
        "hitCount=%u afterHitCount=%u finishCount=%u procCallbacks=%u spellCallbacks=%u "
        "threatParity=%u recipientRowsReconciled=%u pendingRoot=%u cleanup=%u.",
        static_cast<uint32>(f56acRootCastResult),
        static_cast<uint32>(f56acFirstChildCastResult),
        static_cast<uint32>(f56acSuppressedMiddleChildCastResult),
        static_cast<uint32>(f56acFinalChildCastResult),
        f56acRootHealGain, f56acFirstChildHealGain,
        f56acSuppressedMiddleChildHealGain, f56acFinalChildHealGain,
        f56acPrimaryRefCount, f56acInitialSecondaryRefCount,
        f56acFinalSecondaryRefCount, f56acReferencesReady ? 1u : 0u,
        f56acRootExpectedPerReference,
        f56acFirstChildExpectedPerReference, f56acFinalChildExpectedPerReference,
        f56acSharedHostile0Delta, f56acSharedHostile1Delta,
        f56acRemovedHostileHealerThreatDelta,
        f56acRemovedRecipientThreatBefore, f56acRemovedRecipientThreatAfter,
        f56acReferenceRemoved ? 1u : 0u,
        f56acSpellState.suppressedEffectCount,
        f56acSpellState.hitCount, f56acSpellState.afterHitCount,
        f56acSpellState.successfulFinishCount,
        f56acProcCallbacks ? 1u : 0u, f56acSpellCallbacks ? 1u : 0u,
        f56acThreatParity ? 1u : 0u,
        f56acRecipientRowsReconciled ? 1u : 0u,
        f56acNoPendingRootCast ? 1u : 0u,
        fixtureCleanupPassed ? 1u : 0u);
    if (f56acPassed && fixtureCleanupPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56ac contracted the exact secondary recipient's hostile-reference set inside the middle accepted sibling's OnEffectExecute before vetoing Heal; the final sibling still healed using the contracted set, the removed recipient row was cleared, and all remaining ThreatManager deltas matched only successful effects.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56ac suppression/reference-contraction sibling fixture failed.");

    sLog.Out(LOG_BASIC, f56adPassed && fixtureCleanupPassed
        ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56ad four-child mixed-failure continuation: "
        "rootCast=%u firstChildCast=%u rejectedSecondChildCast=%u suppressedThirdChildCast=%u finalChildCast=%u "
        "rootHeal=%u firstChildHeal=%u rejectedSecondChildHeal=%u suppressedThirdChildHeal=%u finalChildHeal=%u "
        "primaryRefs=%u secondaryRefs=%u rootExpected=%.3f firstChildExpected=%.3f finalChildExpected=%.3f "
        "sharedThreat0=%.3f sharedThreat1=%.3f secondaryOnlyThreat=%.3f "
        "secondaryRecipientThreatDelta=%.3f secondaryOnlyUnique=%u rejectedCheck=%u "
        "middleEffectSuppressed=%u hitCount=%u afterHitCount=%u finishCount=%u "
        "procCallbacks=%u spellCallbacks=%u threatParity=%u recipientRowsUnchanged=%u "
        "pendingRoot=%u cleanup=%u.",
        static_cast<uint32>(f56adRootCastResult),
        static_cast<uint32>(f56adFirstChildCastResult),
        static_cast<uint32>(f56adRejectedSecondChildCastResult),
        static_cast<uint32>(f56adSuppressedMiddleChildCastResult),
        static_cast<uint32>(f56adFinalChildCastResult),
        f56adRootHealGain, f56adFirstChildHealGain,
        f56adRejectedSecondChildHealGain, f56adSuppressedMiddleChildHealGain,
        f56adFinalChildHealGain,
        f56adPrimaryRefCount, f56adSecondaryRefCount,
        f56adRootExpectedPerReference, f56adFirstChildExpectedPerReference,
        f56adFinalChildExpectedPerReference, f56adSharedHostile0Delta,
        f56adSharedHostile1Delta, f56adSecondaryOnlyHostileDelta,
        f56adSecondaryRecipientThreatDelta,
        f56adSecondaryOnlyUnique ? 1u : 0u,
        f56adSpellState.rejectedCheckCount,
        f56adSpellState.suppressedEffectCount,
        f56adSpellState.hitCount, f56adSpellState.afterHitCount,
        f56adSpellState.successfulFinishCount,
        f56adProcCallbacks ? 1u : 0u, f56adSpellCallbacks ? 1u : 0u,
        f56adThreatParity ? 1u : 0u,
        f56adRecipientRowsUnchanged ? 1u : 0u,
        f56adNoPendingRootCast ? 1u : 0u,
        fixtureCleanupPassed ? 1u : 0u);
    if (f56adPassed && fixtureCleanupPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56ad ran four natural AuraScript sibling attempts: the second was rejected at CheckCast, the third passed CheckCast but its Heal effect was suppressed at OnEffectExecute, and the fourth still healed; only successful child effects contributed recipient-scoped threat, with exact callback and cleanup parity.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56ad mixed-failure sibling continuation fixture failed.");

    sLog.Out(LOG_BASIC, f56aePassed && fixtureCleanupPassed
        ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
        "[PartyBotSimulator] F56ae sibling target-invalidation continuation: "
        "rootCast=%u firstChildCast=%u secondChildCast=%u invalidatedChildCast=%u finalChildCast=%u "
        "rootHeal=%u firstChildHeal=%u secondChildHeal=%u invalidatedChildHeal=%u finalChildHeal=%u "
        "primaryRefs=%u finalPrimaryRefs=%u secondaryRefs=%u prunedRefs=%u rootExpected=%.3f firstChildExpected=%.3f "
        "secondChildExpected=%.3f finalChildExpected=%.3f sharedThreat0=%.3f "
        "sharedThreat1=%.3f secondaryOnlyThreat=%.3f secondaryOnlyUnique=%u "
        "invalidatedCount=%u targetInvalidated=%u hitCount=%u afterHitCount=%u finishCount=%u "
        "procCallbacks=%u spellCallbacks=%u threatParity=%u pendingRoot=%u cleanup=%u.",
        static_cast<uint32>(f56aeRootCastResult),
        static_cast<uint32>(f56aeFirstChildCastResult),
        static_cast<uint32>(f56aeSecondChildCastResult),
        static_cast<uint32>(f56aeInvalidatedChildCastResult),
        static_cast<uint32>(f56aeFinalChildCastResult),
        f56aeRootHealGain, f56aeFirstChildHealGain,
        f56aeSecondChildHealGain, f56aeInvalidatedChildHealGain,
        f56aeFinalChildHealGain, f56aePrimaryRefCount,
        f56aeFinalPrimaryRefCount, f56aeSecondaryRefCount,
        f56aeUnexpectedSecondaryRefsRemoved,
        f56aeRootExpectedPerReference, f56aeFirstChildExpectedPerReference,
        f56aeSecondChildExpectedPerReference, f56aeFinalChildExpectedPerReference,
        f56aeSharedHostile0Delta, f56aeSharedHostile1Delta,
        f56aeSecondaryOnlyHostileDelta, f56aeSecondaryOnlyUnique ? 1u : 0u,
        f56aeSpellState.invalidatedTargetCount, f56aeTargetInvalidated ? 1u : 0u,
        f56aeSpellState.hitCount, f56aeSpellState.afterHitCount,
        f56aeSpellState.successfulFinishCount,
        f56aeProcCallbacks ? 1u : 0u, f56aeSpellCallbacks ? 1u : 0u,
        f56aeThreatParity ? 1u : 0u, f56aeNoPendingRootCast ? 1u : 0u,
        fixtureCleanupPassed ? 1u : 0u);
    if (f56aePassed && fixtureCleanupPassed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56ae invalidated the third sibling's recipient after CheckCast accepted, preserved the preceding successful child Heal, and accounted for the secondary Heal's expansion of the healer's live threat-reference set before checking the fourth sibling.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56ae sibling target-invalidation continuation fixture failed.");

    if (passed)
        passed = RunNaturalSpellDirectDamageObservationSimulatorSmokeTest(
            map, caster, hostileFaction);

    if (passed)
        passed = RunNaturalPeriodicDamageObservationSimulatorSmokeTest(
            map, caster, hostileFaction);

    if (passed)
        passed = RunNaturalPeriodicDamageRefreshSimulatorSmokeTest(
            map, caster, hostileFaction);

    return passed && f56yPassed && f56zPassed && f56aaPassed && f56abPassed && f56acPassed && f56adPassed && f56aePassed;
}

} // namespace PartyBotEngine
