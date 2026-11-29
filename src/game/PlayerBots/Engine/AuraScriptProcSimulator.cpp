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
#include "SpellCaster.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "ThreatManager.h"
#include "World.h"

#include <cmath>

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
    uint32 rootCheckProcCount = 0;
    uint32 rootAttackerCheckProcCount = 0;
    uint32 rootRecipientCheckProcCount = 0;
    uint32 childCheckProcCount = 0;
    uint32 onProcCount = 0;
    bool scriptAttached = false;
    SpellCastResult childCastResult = SPELL_FAILED_ERROR;
};

AuraProcFixtureState* s_auraProcFixtureState = nullptr;

class SimulatorAuraProcScript final : public AuraScript
{
public:
    optional<SpellProcEventTriggerCheck> OnCheckProc(
        Unit const* /*owner*/, Unit* /*victim*/, SpellAuraHolder* /*holder*/,
        SpellEntry const* procSpell, uint32 /*procFlag*/, uint32 /*procExtra*/,
        WeaponAttackType /*attType*/, bool isVictim) override
    {
        if (!s_auraProcFixtureState || !procSpell)
            return optional<SpellProcEventTriggerCheck>();

        if (procSpell->Id == s_auraProcFixtureState->rootSpellId)
        {
            ++s_auraProcFixtureState->rootCheckProcCount;
            // The instant self-heal is observed on both proc sides. Accept
            // only the caster/attacker side so the synthetic aura dispatches
            // exactly one child instead of duplicating it on the recipient side.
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

        // This fixture dispatches the proc event before applying root
        // healing through Core DealHeal. Measure the child inside this callback;
        // derive the root contribution after that DealHeal call completes.
        uint32 const childHealthBefore = victim->GetHealth();
        state.childCastResult = owner->CastSpell(
            victim, ChildHealSpellId, true, nullptr, triggeredByAura,
            owner->GetObjectGuid(), procSpell);
        state.childEffectiveGain = victim->GetHealth() > childHealthBefore
            ? victim->GetHealth() - childHealthBefore
            : 0;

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
    bool rejectNextCast = false;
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

    SpellCastResult OnCheckCast(Spell* /*spell*/, bool /*strict*/) const override
    {
        if (!s_spellScriptFixtureState)
            return SPELL_FAILED_BAD_TARGETS;

        SpellScriptFixtureState& state = *s_spellScriptFixtureState;
        ++state.checkCount;
        if (state.rejectNextCast)
        {
            ++state.rejectedCheckCount;
            return SPELL_FAILED_BAD_TARGETS;
        }

        ++state.acceptedCheckCount;
        return SPELL_CAST_OK;
    }

    void OnSuccessfulStart(Spell* /*spell*/) const override
    {
        if (s_spellScriptFixtureState)
            ++s_spellScriptFixtureState->successfulStartCount;
    }

    void OnCast(Spell* /*spell*/) const override
    {
        if (s_spellScriptFixtureState)
            ++s_spellScriptFixtureState->onCastCount;
    }

    bool OnEffectExecute(Spell* /*spell*/, SpellEffectIndex effIdx) const override
    {
        if (s_spellScriptFixtureState)
        {
            ++s_spellScriptFixtureState->effectExecuteCount;
            if (effIdx == EFFECT_INDEX_0)
                ++s_spellScriptFixtureState->effectIndexZeroCount;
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

    void OnSuccessfulFinish(Spell* /*spell*/) const override
    {
        if (s_spellScriptFixtureState)
            ++s_spellScriptFixtureState->successfulFinishCount;
    }
};

struct FlashOfLightChildScriptState
{
    uint32 factoryCount = 0;
    uint32 initCount = 0;
    uint32 effectCount = 0;
    uint32 effectIndexZeroCount = 0;
    uint32 hitCount = 0;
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

    bool OnEffectExecute(Spell* /*spell*/, SpellEffectIndex effIdx) const override
    {
        if (s_flashOfLightChildScriptState)
        {
            ++s_flashOfLightChildScriptState->effectCount;
            if (effIdx == EFFECT_INDEX_0)
                ++s_flashOfLightChildScriptState->effectIndexZeroCount;
        }
        return true;
    }

    void OnHit(Spell* /*spell*/, SpellMissInfo missInfo) const override
    {
        if (s_flashOfLightChildScriptState && missInfo == SPELL_MISS_NONE)
            ++s_flashOfLightChildScriptState->hitCount;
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
    Script* const previousScript = sScriptMgr.ExchangeScript(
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
    sScriptMgr.ExchangeScript(syntheticScriptId, previousScript);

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
    Script* const previousScript = sScriptMgr.ExchangeScript(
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
    sScriptMgr.ExchangeScript(syntheticScriptId, previousScript);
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
    bool passed = false;

    SpellEntry* childSpell = const_cast<SpellEntry*>(childSpellConst);
    uint32 const oldScriptId = childSpellConst->ScriptId;
    uint32 const syntheticScriptId = sScriptMgr.GetScriptIdsCount();
    Script fixtureScript;
    fixtureScript.Name = "PartyBotFlashOfLightChildSimulatorFixture";
    fixtureScript.GetSpellScript = &CreateFlashOfLightChildSpellScript;
    Script* const previousScript =
        sScriptMgr.ExchangeScript(syntheticScriptId, &fixtureScript);
    childSpell->ScriptId = syntheticScriptId;

    FlashOfLightChildScriptState state;
    s_flashOfLightChildScriptState = &state;

    SpellCastResult castResult = SPELL_FAILED_ERROR;
    uint32 healGain = 0;
    float hostile0Delta = 0.0f;
    float hostile1Delta = 0.0f;
    float hostile0RecipientThreatDelta = 0.0f;
    float hostile1RecipientThreatDelta = 0.0f;
    float expectedPerReference = 0.0f;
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
        if (!caster || !target || !hostile0 || !hostile1)
            break;

        caster->SetFactionTemplateId(1);
        target->SetFactionTemplateId(1);
        hostile0->SetFactionTemplateId(2);
        hostile1->SetFactionTemplateId(2);

        caster->SetLevel(60);
        target->SetLevel(60);
        hostile0->SetLevel(60);
        hostile1->SetLevel(60);
        target->SetMaxHealth(5000);
        target->SetHealth(1);

        hostile0->SetInCombatWith(target);
        hostile1->SetInCombatWith(target);
        hostile0->AddThreat(target, 100.0f);
        hostile1->AddThreat(target, 100.0f);

        // The hostile references are attached to the healed recipient, but
        // Core applies heal-assist threat to the real caster/healer entry.
        float const hostile0RecipientThreatBefore =
            hostile0->GetThreatManager().getThreat(target);
        float const hostile1RecipientThreatBefore =
            hostile1->GetThreatManager().getThreat(target);
        float const hostile0HealerThreatBefore =
            hostile0->GetThreatManager().getThreat(caster);
        float const hostile1HealerThreatBefore =
            hostile1->GetThreatManager().getThreat(caster);
        if (hostile0RecipientThreatBefore <= 0.0f ||
            hostile1RecipientThreatBefore <= 0.0f)
            break;

        SpellThreatEntry const* rootThreat =
            sSpellMgr.GetSpellThreatEntry(FlashOfLightSpellId);
        SpellThreatEntry const* childThreat =
            sSpellMgr.GetSpellThreatEntry(FlashOfLightChildHealSpellId);
        noFlatThreat =
            (!rootThreat || rootThreat->threat == 0) &&
            (!childThreat || childThreat->threat == 0);

        uint32 const healthBefore = target->GetHealth();
        castResult = caster->CastSpell(
            target, flashSpellConst, true, nullptr, nullptr, caster->GetObjectGuid());
        uint32 const healthAfter = target->GetHealth();
        healGain = healthAfter > healthBefore ? healthAfter - healthBefore : 0;

        hostile0Delta =
            hostile0->GetThreatManager().getThreat(caster) - hostile0HealerThreatBefore;
        hostile1Delta =
            hostile1->GetThreatManager().getThreat(caster) - hostile1HealerThreatBefore;
        hostile0RecipientThreatDelta =
            hostile0->GetThreatManager().getThreat(target) - hostile0RecipientThreatBefore;
        hostile1RecipientThreatDelta =
            hostile1->GetThreatManager().getThreat(target) - hostile1RecipientThreatBefore;
        recipientThreatPreserved =
            Near(hostile0RecipientThreatDelta, 0.0f) &&
            Near(hostile1RecipientThreatDelta, 0.0f);

        float const classThreatModifier =
            caster->GetClass() == CLASS_PALADIN ? 0.25f : 0.5f;
        expectedPerReference = noFlatThreat
            ? classThreatModifier * static_cast<float>(healGain) *
                sSpellMgr.GetSpellThreatMultiplier(childSpellConst) / 2.0f
            : 0.0f;

        callbackParity =
            state.factoryCount == 1 &&
            state.initCount == 1 &&
            state.effectCount == 1 &&
            state.effectIndexZeroCount == 1 &&
            state.hitCount == 1;
        threatParity =
            noFlatThreat &&
            recipientThreatPreserved &&
            expectedPerReference > 0.0f &&
            Near(hostile0Delta, expectedPerReference) &&
            Near(hostile1Delta, expectedPerReference);

        passed =
            castResult == SPELL_CAST_OK &&
            healGain > 0 &&
            callbackParity &&
            threatParity;
    }
    while (false);

    s_flashOfLightChildScriptState = nullptr;
    childSpell->ScriptId = oldScriptId;
    Script* const removedFixture =
        sScriptMgr.ExchangeScript(syntheticScriptId, previousScript);
    scriptSlotRestored =
        removedFixture == &fixtureScript &&
        childSpell->ScriptId == oldScriptId;
    passed = passed && scriptSlotRestored;

    sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
        "[PartyBotSimulator] F56e Flash of Light ScriptEffect child-heal: "
        "rootSpell=%u rootEffectMask=%u childSpell=%u castResult=%u "
        "factory=%u init=%u effect=%u effect0=%u hit=%u healGain=%u refs=2 "
        "noFlatThreat=%u expectedPerReference=%.3f "
        "recipientThreatDelta=%.3f/%.3f recipientThreatPreserved=%u "
        "actualHealerThreat=%.3f/%.3f callbackParity=%u threatParity=%u "
        "scriptSlotRestored=%u.",
        FlashOfLightSpellId, scriptEffectMask, FlashOfLightChildHealSpellId,
        static_cast<uint32>(castResult), state.factoryCount, state.initCount,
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
    map->Update(1);
    sMapMgr.DeleteTestMap(map);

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

    return passed;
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
    bool passed = false;
    bool scriptSlotRestored = false;
    bool actorAuraRestored = false;
    uint32 const oldAuraScriptId = auraSpellConst->ScriptId;

    uint32 const syntheticScriptId = sScriptMgr.GetScriptIdsCount();
    Script fixtureScript;
    fixtureScript.Name = "PartyBotNaturalPlayerAuraProcFixture";
    fixtureScript.GetAuraScript = &CreateSimulatorAuraProcScript;
    Script* const previousScript = sScriptMgr.ExchangeScript(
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
    bool noFlatThreat = false;
    bool callbackParity = false;
    bool threatParity = false;

    do
    {
        auraSource = map.SummonCreature(
            creatureEntry, 2.0f, 6.0f, 0.0f, 0.0f);
        hostile0 = map.SummonCreature(
            creatureEntry, 4.0f, 6.0f, 0.0f, 0.0f);
        hostile1 = map.SummonCreature(
            creatureEntry, 6.0f, 6.0f, 0.0f, 0.0f);
        if (!auraSource || !hostile0 || !hostile1)
            break;

        auraSource->SetFactionTemplateId(caster->GetFactionTemplateId());
        hostile0->SetFactionTemplateId(hostileFaction);
        hostile1->SetFactionTemplateId(hostileFaction);
        auraSource->SetLevel(60);
        hostile0->SetLevel(60);
        hostile1->SetLevel(60);

        caster->SetMaxHealth(5000);
        caster->SetHealth(1);
        hostile0->SetInCombatWith(caster);
        hostile1->SetInCombatWith(caster);
        hostile0->AddThreat(caster, 100.0f);
        hostile1->AddThreat(caster, 100.0f);

        float const hostile0Before = hostile0->GetThreatManager().getThreat(caster);
        float const hostile1Before = hostile1->GetThreatManager().getThreat(caster);
        if (hostile0Before <= 0.0f || hostile1Before <= 0.0f)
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
        expectedPerReference = totalThreat / 2.0f;

        callbackParity =
            state.scriptAttached &&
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
            expectedPerReference > 0.0f &&
            Near(hostile0Delta, expectedPerReference) &&
            Near(hostile1Delta, expectedPerReference);

        passed =
            castResult == SPELL_CAST_OK &&
            totalEffectiveGain > 0 &&
            callbackParity &&
            threatParity;
    }
    while (false);

    if (caster->HasAura(SimulatorAuraSpellId))
        caster->RemoveAurasDueToSpell(SimulatorAuraSpellId);
    actorAuraRestored = !caster->HasAura(SimulatorAuraSpellId);

    s_auraProcFixtureState = nullptr;
    auraSpell->ScriptId = oldAuraScriptId;
    Script* const removedFixture =
        sScriptMgr.ExchangeScript(syntheticScriptId, previousScript);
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

    if (auraSource)
        map.AddObjectToRemoveList(auraSource);
    if (hostile0)
        map.AddObjectToRemoveList(hostile0);
    if (hostile1)
        map.AddObjectToRemoveList(hostile1);
    map.Update(1);

    bool const fixtureActorsRemoved =
        (!auraSourceGuid || map.GetCreature(auraSourceGuid) == nullptr) &&
        (!hostile0Guid || map.GetCreature(hostile0Guid) == nullptr) &&
        (!hostile1Guid || map.GetCreature(hostile1Guid) == nullptr);
    passed = passed && fixtureActorsRemoved;

    sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
        "[PartyBotSimulator] F56f natural Player AuraScript proc: "
        "naturalPlayerCast=1 rootSpell=%u castResult=%u class=%u "
        "rootCheck=%u attackerCheck=%u recipientCheck=%u childCheck=%u "
        "onProc=%u childCast=%u rootGain=%u childGain=%u totalGain=%u refs=2 "
        "noFlatThreat=%u expectedPerReference=%.3f actualThreat=%.3f/%.3f "
        "callbackParity=%u threatParity=%u actorAuraRestored=%u "
        "scriptSlotRestored=%u fixtureActorsRemoved=%u.",
        RootHealSpellId, static_cast<uint32>(castResult),
        static_cast<uint32>(caster->GetClass()),
        state.rootCheckProcCount, state.rootAttackerCheckProcCount,
        state.rootRecipientCheckProcCount, state.childCheckProcCount,
        state.onProcCount, state.childCastResult == SPELL_CAST_OK,
        rootGain, state.childEffectiveGain, totalEffectiveGain,
        noFlatThreat, expectedPerReference, hostile0Delta, hostile1Delta,
        callbackParity, threatParity, actorAuraRestored,
        scriptSlotRestored, fixtureActorsRemoved);

    if (passed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F56f used a real in-world Priest Player's non-triggered Desperate Prayer cast to generate the natural helpful proc event; Core ran the AuraScript attacker/recipient checks and one triggered Lesser Heal child, both heal gains and both hostile ThreatManager deltas matched, and the Player aura plus temporary ScriptMgr slot were restored without synthetic ProcSystemArguments.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F56f natural Player AuraScript proc-generation fixture failed.");

    return passed;
}

} // namespace PartyBotEngine
