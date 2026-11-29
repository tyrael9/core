# PartyBotEngine roadmap

The product goal is a complete, independent PartyBot AI for the pinned Vanilla 1.12.1 / build 5875 vMaNGOS Core. In NewEngine mode the Engine is the sole AI decision authority: unsupported behavior must be a deliberate no-op, never a fallback to Legacy policy.

Legacy PartyBot fixes are maintenance work and do not count as NewEngine milestones.

## Status vocabulary

- **[x] Complete (scoped):** the phase's stated foundation/slice is implemented and supported by the evidence listed here. This does not imply every future extension is complete.
- **[~] In progress:** meaningful implementation exists, but named acceptance gaps remain.
- **[ ] Not started:** no substantive implementation for that phase yet.
- Compile CI, trusted Core simulator, in-game testing and deployment are separate evidence levels.

## Current overall position — 2026-11-29 PT

**Project status:** Phase 6 / Healer is still in progress. H1 and H2 are complete only at policy/profile scope; H3 has trusted-runtime-validated narrow gates and remains blocked on remaining effect-closure, cast-time and resource-lifecycle proof.

**Branch:** `work/partybot-engine-foundation`; implementation HEAD reviewed for this sync [`b1b3a2e`](https://github.com/tyrael9/core/commit/b1b3a2e5d9a6a25d2f10f4b23d7d8cabaaf21e4a) (2026-11-29). F56f source/test was introduced in [`e05f312`](https://github.com/tyrael9/core/commit/e05f3125ef9cf8a47f4ef1857892f359f2de5cad), with the initial runner gate in [`e76f798`](https://github.com/tyrael9/core/commit/e76f7987f89315e9a8cf12500c1179469e1d8cdf) and proc/threat correction in [`b1b3a2e`](https://github.com/tyrael9/core/commit/b1b3a2e5d9a6a25d2f10f4b23d7d8cabaaf21e4a). F56f's fixture-level trusted marker passed in push #2556; the full workflow failed only after GDB because a runner grep expected the older LOS PASS sentence. The stable-prefix matcher is corrected in this sync before a clean trusted rerun. PR-safe [#2557](https://github.com/tyrael9/core/actions/runs/46318676868) passed pure tests, report collector, CMake configure, full ARM64 / Vanilla 5875 build and runner syntax. Generic CI #2694 was skipped by explicit branch workflow exclusion, not failed. PR #1 remains Open / Draft against the pinned Vanilla 5875 base.

### Latest validation

- **F55f trusted runtime:** push [#2429](https://github.com/tyrael9/core/actions/runs/46211975563) passed the full pipeline and Core-backed simulator. One real direct heal applied 496 effective healing to one recipient with three hostile references; actual per-reference threat deltas were `82.667/82.667/82.667`, matching Core's expected value. Artifact: [#15289364772](https://github.com/tyrael9/core/actions/runs/46211975563/artifacts/15289364772).
- **F56a regression:** trusted push [#2433](https://github.com/tyrael9/core/actions/runs/46217025980) passed the full ARM64 build and Core-backed simulator; it repeated F55f with gain 325 and exact `54.167/54.167/54.167` deltas, final Runtime PASS and normal GDB exit. Matching PR-safe [#2434](https://github.com/tyrael9/core/actions/runs/46217030337) passed.
- **F56b shared AuraProc result contract:** trusted push [#2443](https://github.com/tyrael9/core/actions/runs/46222634634) and PR-safe [#2444](https://github.com/tyrael9/core/actions/runs/46222638723) passed. Core and pure tests share the same `AuraProcResultContract` for CANT_TRIGGER/FAILED/OK and charge-burning semantics; this does not expand cast authorization.
- **F56d PR-safe #2468:** [success](https://github.com/tyrael9/core/actions/runs/46241416933) on `a8bb948`; pure tests, report collector, Configure, full ARM64 build and harness syntax passed. Private runtime was skipped by design.
- **F56d trusted push #2467:** [success](https://github.com/tyrael9/core/actions/runs/46241413276) on `a8bb948`; the complete fixture-backed simulator passed. The SpellScript marker reported `factory=2 init=2 check=2 acceptedCheck=1 rejectedCheck=1`, each success callback exactly once, `rejectedHeal=0`, and all parity/slot-restoration flags `1`; final Runtime PASS and normal GDB exit. Artifact [#15302591071](https://github.com/tyrael9/core/actions/runs/46241413276).
- **F56e trusted push #2469:** [failed](https://github.com/tyrael9/core/actions/runs/46249822077) at the new threat assertion after pure tests, report collector, full ARM64 build, harness syntax, fixture-secret preflight and earlier simulator fixtures passed. Flash of Light 19750 reached child 19993 and its ScriptMgr callbacks; `healGain=68`, callback parity and ScriptMgr restoration were `1`, but expected healer threat `17.000` was measured as `0.000/0.000`. The test sampled each hostile's threat entry for the healed recipient instead of the healer/caster entry to which Core applies heal-assist threat. This is an incorrect test oracle, not proof that the heal produced no threat.
- **F56e PR-safe #2470:** [success](https://github.com/tyrael9/core/actions/runs/46249827017) for pure tests, report collector, Configure, full ARM64 build and harness syntax; private Core runtime was skipped by design. The branch now checks that the recipient's pre-existing threat entry is preserved and measures heal-assist delta against the healer/caster entry. Trusted rerun is pending.
- **F56e corrected trusted rerun #2484:** [success](https://github.com/tyrael9/core/actions/runs/46251750754) on `c9a9c5d`; pure tests, report collector, Configure, full ARM64 build, harness syntax, required fixture-secret preflight and Core-backed simulator all passed. The marker reported `healGain=70`, `expectedPerReference=17.500`, `actualHealerThreat=17.500/17.500`, `recipientThreatDelta=0.000/0.000`, `callbackParity=1`, `threatParity=1`, and `scriptSlotRestored=1`; final Runtime PASS. Artifact [#15306502615](https://github.com/tyrael9/core/actions/runs/46251750754/artifacts/15306502615).
- **F56c trusted predecessor #2461:** [success](https://github.com/tyrael9/core/actions/runs/46233412925); root/child gains 380/51, total 431, exact `107.750/107.750` threat deltas, final Runtime PASS and normal GDB exit. Artifact [#15299357992](https://github.com/tyrael9/core/actions/runs/46233412925/artifacts/15299357992).
The earlier F56c trusted attempt #2455 exposed an invalid NPC spell-cast assumption; the corrected fixture explicitly documents synthetic Core proc-dispatch/DealHeal scope.

### Current healer state

H1/H2 remain pure policy/profile work; no Shaman LHW dispatch exists. H3 has scoped trusted-runtime gates F55a–F55f. F55f proves actual direct-heal assist-threat distribution for one successful heal target and all three hostile references attached to that target; it does not prove every recipient/effect shape.

F54f/g/h/m provide named real Core examples of helpful PROC_TRIGGER_SPELL, SPELL_AURA_ADD_TARGET_TRIGGER, nested child heals and bounded child-loop protection. F56a classifies active AuraScript, hard-coded/helpful proc, SpellScript, TriggerSpell, TriggerMissile, Dummy and ScriptEffect risks separately, retaining fail-closed decisions. F56b validates shared Core AuraProc result/charge semantics. F56c exercises Core ProcDamageAndSpell with synthetic ProcSystemArguments, a Core DealHeal root and one triggered Lesser Heal child; trusted #2461 passed its exact 380/51/431 healing and 107.750-per-hostile scope. F56d validates actual ScriptMgr SpellScript creation and accepted/rejected callback lifecycle on Lesser Heal; trusted #2467 passed. F56e validates the hard-coded Flash of Light rank-1 SCRIPT_EFFECT → child 19993 path; trusted #2484 measured 70 healing and exact 17.500/17.500 healer threat with zero recipient-entry drift. F56f's fixture marker passed in trusted push #2556: it rejected one CAST_END-only proc, accepted one natural heal-impact proc, ran one Lesser Heal child, measured root/child gains 300/56, enumerated three live hostile refs and matched every per-reference threat delta at 59.333, confirmed no pending root cast and restored all temporary state. The workflow failed after normal GDB exit because a stale runner grep did not match the LOS PASS line after F56f appended context; the stable-prefix gate is corrected here and a clean trusted rerun remains. The fixture remains part of RunEngineCorePlayerHealLosSmokeTest and the aggregate Core map stage matrix.

F54f/g/h/m provide named real Core examples of helpful `PROC_TRIGGER_SPELL`, `SPELL_AURA_ADD_TARGET_TRIGGER`, nested child heals and bounded child-loop protection. F56a classifies active AuraScript, hard-coded/helpful proc, SpellScript, TriggerSpell, TriggerMissile, Dummy and ScriptEffect risks separately, retaining fail-closed decisions. F56b validates shared Core AuraProc result/charge semantics. F56c exercises Core `ProcDamageAndSpell` with synthetic `ProcSystemArguments`, a Core `DealHeal` root and one triggered Lesser Heal child; trusted #2461 passed its exact 380/51/431 healing and 107.750-per-hostile scope. F56d validates actual ScriptMgr SpellScript creation and accepted/rejected callback lifecycle on Lesser Heal; trusted #2467 passed. F56e validates the hard-coded Flash of Light rank-1 `SCRIPT_EFFECT` → child 19993 path and child callback; trusted #2484 measured 70 healing, exact `17.500/17.500` healer threat and zero recipient-entry drift, with all callbacks and ScriptMgr restoration passing. F56f is now implemented on `e05f312`: the fixture casts Desperate Prayer (19236) as a real non-triggered Player spell and drives that Player's own Core update loop twice so the queued spell event and natural helpful AuraScript proc can execute in order; it requires attacker/recipient callback accounting, exactly one triggered Lesser Heal child, positive root/child effective healing, per-hostile threat parity, no remaining active non-melee root cast after the Player updates, and full ScriptMgr/aura/actor cleanup. PR-safe #2536 passes the updated fixture, runner syntax and full ARM64 build but skips secret-backed runtime in PR context; trusted runtime validation remains pending. The fixture is called from `RunEngineCorePlayerHealLosSmokeTest`, its result gates that test's PASS status, and the enclosing `playerHealLosPassed` result is required by the aggregate Core map stage matrix; the Player session is logged out and checked after the fixture.

F56c does not prove natural Player cast proc generation. F56d closes only the tested Lesser Heal SpellScript callback/veto lifecycle. F56e closes only Flash of Light rank 1's hard-coded ScriptEffect branch and child spell 19993; it does not authorize other ScriptEffect IDs, Holy Light, DB spell_scripts or arbitrary child graphs. F56f's fixture passed its complete trusted marker in #2556, but the obsolete exact LOS PASS matcher blocked aggregate Runtime PASS after GDB exited normally. This sync fixes that matcher; a clean trusted rerun must still emit aggregate Runtime PASS. Remaining H3 work includes additional supported effect/child graphs, Core cast-time acceptance/rejection, and Succeeded/Failed/Interrupted HealReservation/mana/GCD/cooldown lifecycle proof.

No healer action/strategy is production-registered. Legacy remains the default runtime path; the Core `m_timer > 0` deferred-cast veto remains in force.

## Project-wide phase status

| Phase | Scope | Status | What is actually established / what remains |
|---|---|---|---|
| 0 | Pinned baseline and repository foundation | **[x]** | Vanilla 1.12.1 / build 5875 Core baseline is pinned; branch/PR validation foundation exists. |
| 1 | Core lifecycle host and integration boundary | **[~]** | PartyBot lifecycle hosting and operational boundaries are established, including lifecycle regression coverage. Action-specific Core API audits and some operational integration remain ongoing. |
| 2 | Generic decision-engine foundation | **[x]** | Strategy / Trigger / Action / Value / Multiplier, typed snapshots/cache, trigger scheduling, deterministic arbitration, bounded immediate/pending queues, dependencies/continuations and result handling are implemented. |
| 2.5 | Core-backed test infrastructure | **[x]** | Isolated Vanilla 5875 simulator exercises real Core Players, Groups, spells, threat, movement, items, death/recovery and map/instance transitions. It is a fixture/test harness, not a full encounter simulator. |
| 3 | Encounter trace and post-fight diagnostics | **[~]** | Bounded structured trace, lifecycle/decision events and local read-only report collector exist. Richer AI/Boss state, some ordinary-member per-hit details, wider trace coverage and deployment-side diagnostics integration remain open. |
| 4 | NewEngine authority, dispatch and generic Core actions | **[~]** | Exclusive NewEngine/no-Legacy-fallback mode, map-thread resolution, action-specific preflight and 17 generic CoreAction adapters are implemented/tested. Only `FollowPartyMemberAction` and `StopFollowingAction` are registered in production NewEngine; Legacy remains the default runtime mode. Most generic adapters and combat policies are not production behavior. |
| 5 | Party coordination lifecycle and formation | **[x]** | Stable formation slots, leader handoff, real five-Player/four-Bot same-map formation, wipe/death/resurrection recovery, reservations and source/destination map/instance lifecycle have trusted Core simulator coverage. |
| 6 | Healer vertical slice | **[~]** | Shared healing policy and class profile infrastructure are present. F55a–F55f have trusted-runtime-validated narrow gates. F54f/g/h/m cover named proc/target-trigger/nested-child paths. F56a/F56b cover typed fail-closed effect-risk and shared proc-result semantics; F56c's synthetic AuraScript dispatch/child-heal fixture, F56d's Lesser Heal SpellScript lifecycle/veto and F56e's Flash of Light 19750→19993 ScriptEffect child-heal path passed their scoped trusted tests. F56f's real Player-cast proc fixture passed every marker assertion in trusted #2556, including CAST_END rejection, one heal-impact proc/child, complete three-reference threat parity and cleanup; the overall workflow needs a clean rerun after fixing a stale LOS PASS text matcher. Broader child/effect closure, cast-time admission and end-to-end reservation/mana/GCD/cooldown lifecycle remain open. No healer action is production-registered.
| 7 | Party-wide combat coordination | **[~]** | Hostile snapshots, threat budgets/reservations and initial Tank/DPS assist policy experiments exist. Full target/add assignment, healer distribution, CC/interrupt/dispel coordination and robust encounter-wide arbitration remain open. |
| 8 | Vanilla dungeon/raid encounter strategies | **[ ]** | Not started. No dungeon/raid encounter strategy set is implemented. |

### Production behavior boundary

Production NewEngine currently registers only:
- `FollowPartyMemberAction`
- `StopFollowingAction`

The generic adapter library is broader than its production registrations. No Priest, Shaman, Paladin or Druid healing strategy/action is registered; attack, CC, interrupt, dispel and encounter behaviors must not be inferred from simulator-only policy tests. Legacy remains the default mode. NewEngine, when explicitly selected, is exclusive and never falls through to Legacy decisions.

## Phase 6 — healer architecture milestones

Phase 6 is a Priest-first safety vertical slice and a staged shared pipeline, **not** an all-class healer implementation.

| Healer milestone | Scope | Status | Evidence / boundary |
|---|---|---|---|
| H0 | Shared healer contract and rollout design | **[x]** | Recorded in [HEALER-ARCHITECTURE.md](HEALER-ARCHITECTURE.md). |
| H1 | Class-neutral policy and value-only healer spell catalog | **[x]** | `HealerPolicy.h` extracts missing-health, incoming-credit, triage, reservation and rank selection. Snapshot catalog covers healer-role Priest, Paladin, Shaman and Druid with Core mana/cast-time metadata and a strict supported-shape bit. Pure tests and trusted Core CI pass. |
| H2 | Shaman Lesser Healing Wave profile adapter | **[x]** | Pure policy adapter with explicit six-rank allow-list (8004, 8008, 8010, 10469, 10470, 10471); tests class/role, rank, affordability, fallback and cast-time propagation. No spell dispatch or production action. |
| H3 | Core cast-time admission and dynamic effect/threat closure | **[~]** | F55a–F55f are trusted-runtime validated at scoped gates. F56c covers synthetic Core AuraScript dispatch/child behavior; F56d validates real Lesser Heal SpellScript callbacks/veto; F56e validates one hard-coded Flash of Light rank-1 ScriptEffect/19993 child-heal path. F56f's natural Player-cast marker passed trusted #2556 (CAST_END rejected, one heal-impact proc/child, all three hostile refs matched, root cast settled); aggregate Runtime PASS awaits a clean rerun after correcting the runner's stale LOS PASS matcher. Remaining: broader effect/child cases, Core-backed cast-time admission/rejection, and full Succeeded/Failed/Interrupted HealReservation with mana/GCD/cooldown lifecycle.
| H4 | Reassess Priest adapter against the shared contract | **[ ]** | Keep production registration off until parity and complete threat closure are demonstrated. |
| H5 | Paladin Holy Light / Flash of Light scripted-heal adapter | **[ ]** | Separate ScriptEffect/child-cast audit; do not treat these as ordinary Heal-effect profiles. |
| H6 | Druid direct, HoT and hybrid slices; later channel/AoE | **[ ]** | Separate spell-shape, timing, form and recipient acceptance gates. |

### H3 progress and remaining blockers

H2's Shaman Lesser Healing Wave six-rank allow-list and 1.5-second cast-time metadata remain **pure policy/profile** evidence. They do not register a spell action or authorize a cast.

**F55a–F55e** establish narrow Core admission-context predicates: exact resolved target shape; same live Group/Map/Instance; hostile-reference GUID identity; same-reference raw threat-value stability; and a non-empty stable snapshot comparator. The associated trusted fixtures reject drift before authorization/effects and verify terminal/event cleanup. These gates are still restricted to the existing instant self-targeted safety path.

**F55f — successful-target threat fan-out/delta** is trusted-runtime validated. The five-Player Core fixture applied a real direct heal with effective gain 325 to one recipient, captured exactly three hostile references, found no positive spell_threat table bonus, verified all owners allow assist threat, and measured `54.167/54.167/54.167` actual ThreatManager deltas against the `54.167` Core-derived expected per-reference amount. `deltaMatches=1`; fixture cleanup and aggregate Runtime PASS succeeded. The earlier trusted run also measured gain 496 and `82.667` for each of three references. This proves one successful target's attached hostile-reference fan-out, not a blanket Group broadcast or every target-selector shape.

**Existing representative effect fixtures are real and useful:**
- F54f executes delayed `PROC_TRIGGER_SPELL` child healing from caster-side and recipient-side helpful procs and matches per-hostile threat deltas.
- F54g covers `SPELL_AURA_ADD_TARGET_TRIGGER` normal five-target fan-out, an immune member being skipped, a reflected root redirecting the child heal to caster, and a target deleted after projectile launch.
- F54h measures a real root → child → grandchild heal chain for five targets.
- F54m covers a bounded four-cast child chain and cycle/depth protection.

These fixtures do not prove all possible proc configurations, active AuraScript/SpellScript callback behavior, arbitrary ScriptEffect branches or arbitrary-depth child graphs.

**F56a — typed effect-closure risk inventory** adds bitwise classifications for active AuraScript, hard-coded helpful proc, helpful-proc flags, configured SpellScript, TriggerSpell, TriggerMissile, Dummy and ScriptEffect. The existing bool predicates delegate to these classifiers and preserve their prior fail-closed result. Compile-time and runtime pure tests verify each category and independent composition. PR-safe #2434 and trusted push #2433 passed; trusted #2433 also completed the Core-backed simulator and normal GDB exit. This is an auditability/testability step, not closure or cast permission.

**Remaining H3 sequence:** (1) rerun the corrected stable-prefix LOS runner gate on trusted push and require aggregate simulator Runtime PASS plus normal GDB exit (the complete F56f fixture marker already passed in #2556); (2) extend supported child-effect closure over exact successful recipients and per-hostile threat deltas, while keeping unknown graphs fail-closed; (3) prove Core cast-time acceptance/rejection with live target/threat revalidation; (4) verify Succeeded/Failed/Interrupted HealReservation, mana, GCD and cooldown lifecycle. Keep m_timer > 0 deferred-cast veto and do not register any healer action until every gate is closed.

## Numbering: phases, F-work items and H-healer milestones

These identifiers are different axes and must not be mixed:

- **Phase N** is the project-wide roadmap stage (0–8 above).
- **Fxx / F54a…F54u / F55a… / F56a…** is the engineering work-item/test-milestone sequence. F55a–F55f are trusted-runtime-validated scoped gates; F56a adds typed risk categories; F56b validates shared AuraProc result/charge semantics; F56c validates a synthetic AuraScript proc-dispatch/child-heal fixture; F56d validates Lesser Heal SpellScript lifecycle/veto; F56e validates one real Flash of Light ScriptEffect/19993 child-heal path including actual healer threat and recipient-threat preservation. F56f implements a real non-triggered Player-cast natural AuraScript-proc fixture; trusted run #2556 passed its complete fixture marker and normal GDB exit, but the obsolete LOS PASS text matcher prevented aggregate Runtime PASS; the stable-prefix gate correction needs a clean trusted rerun. F-items do not grant permission to broaden the instant self-heal admission shape; wider spell/effect, cast-time and resource settlement remain gated.
- **H0 / H1 / H2 / H3…** is the healer-architecture capability sequence in [HEALER-ARCHITECTURE.md](HEALER-ARCHITECTURE.md). H1 and H2 are complete at policy/profile scope; H3 is now in progress, not complete.
- F-items can implement or validate parts of a Phase or H-milestone. There is no one-to-one numeric conversion between F54 and H3; F55a/F55b are task IDs nested under H3, not renamings of the H3 capability.

## F54 latest safety boundary

F54u is trusted-runtime validated on commit `ae1f3f9` (included in current HEAD). Its five-Player fixture moves a live Group recipient to a distinct Stockades Map/instance while preserving the original Group and queued target GUID. The source Map cannot resolve that GUID; Core rejects through `CheckCast(false)` before pre-impact authorization. The terminal fires exactly once as Failed (`success=0`, `interrupted=0`), the SpellEvent is reaped, health/mana/threat/cooldown/GCD remain unchanged, and Map/instance/Group/adapter state is restored. See [TESTING.md](TESTING.md) for the detailed fixture contract and artifact.

F54u is a **negative safety proof**, not successful cross-Map healing and not broader cast permission. F54o remains the narrow instant self-heal admission proof. All healer actions remain unregistered.

## F55a — exact resolved single-recipient impact contract

Code commit [`f7d5201`](https://github.com/tyrael9/core/commit/f7d52013803ad3fa7b34a6330a200f9a54530b25) adds `DirectHealImpactContract.h`, a value-only predicate for the exact Core-resolved target row. `Spell::IsSafePartyBotDeferredSelfHealShape()` now feeds its resolved `TargetInfo` and Unit/GO/Item target counts into that shared predicate. The accepted F54o shape is unchanged: the expected recipient remains the caster, exactly one Unit target is present, no GO/Item target exists, effect mask is exactly `0x01`, delay is zero, miss/reflect are absent, and the target row is neither deleted nor processed.

Pure Engine coverage includes every positive/negative condition and a delay greater than 32 bits, proving Core's `uint64` impact delay is not narrowed or allowed to wrap into the instant path. The final F55a code revision passed PR-safe [#46132022118](https://github.com/tyrael9/core/actions/runs/46132022118) and trusted push [#46132017347](https://github.com/tyrael9/core/actions/runs/46132017347). The trusted run completed the existing fixture-backed simulator through F54u, final `Runtime PASS` and normal GDB exit; it does not contain a dedicated F55a marker or prove a successful party-target/cast-time heal.

F55a does not prove Group membership, map/instance identity, dynamic hostile-reference fan-out, proc/child-effect closure or whole-action threat completeness. It does not broaden F54o, enable Shaman LHW, or register a healer action. H3 remains in progress.

## F55f — successful direct-heal target threat fan-out/deltas (trusted runtime validated)

Trusted push [#2429](https://github.com/tyrael9/core/actions/runs/46211975563) first validated the five-Player direct-heal fixture: one real heal applied 496 effective healing; the exact recipient had three hostile references; no positive spell_threat bonus applied; all owners permitted assist threat; and each ThreatManager delta was 82.667, matching the expected per-reference amount. Artifact [#15289364772](https://github.com/tyrael9/core/actions/runs/46211975563/artifacts/15289364772).

The F56a regression run [#2433](https://github.com/tyrael9/core/actions/runs/46217025980) repeated the full fixture with effective gain 325 and exact `54.167/54.167/54.167` actual deltas; `recipientSetExact=1`, `noSpellThreatBonus=1`, `ownersAllowAssistThreat=1`, `deltaMatches=1`. Final Runtime PASS and normal GDB exit were observed. Artifact [#15292975909](https://github.com/tyrael9/core/actions/runs/46217025980/artifacts/15292975909).

This closes the measured fan-out for one successful direct-heal target and its three live hostile references. It does not prove every recipient/effect shape of multi-target healing, arbitrary proc/script child graphs or cast-time healing.

## F56a — typed fail-closed effect-closure risk inventory (validated)

Commits [`c77dacb`](https://github.com/tyrael9/core/commit/c77dacbd73ad7ae08834cc096f65727b9d9cad30) and [`329b002`](https://github.com/tyrael9/core/commit/329b0025f817e19926f80c322476d0c8ae421441) add separate risk bits for active AuraScript, hard-coded helpful proc, helpful-proc flags, configured SpellScript, TriggerSpell, TriggerMissile, Dummy and ScriptEffect. Existing estimator-facing boolean checks delegate to the typed classifiers and preserve the previous fail-closed decisions. Compile-time assertions and `TestDirectHealHelpfulProcRiskClassifier` cover individual and combined categories.

PR-safe [#2434](https://github.com/tyrael9/core/actions/runs/46217030337) and trusted push [#2433](https://github.com/tyrael9/core/actions/runs/46217025980) both passed. The trusted run included the full ARM64 build and Core simulator regression; artifact [#15292975909](https://github.com/tyrael9/core/actions/runs/46217025980/artifacts/15292975909). F56a is a typed inventory and testability improvement only; no risk category was authorized and no production cast path was widened.

## F56b — shared Core AuraProc result/charge contract (trusted and PR CI passed)

`AuraProcResultContract.h` extracts Core's interpretation of `SPELL_AURA_PROC_CANT_TRIGGER`, `SPELL_AURA_PROC_FAILED` and `SPELL_AURA_PROC_OK` into a shared value contract. Core's `HandleTriggers` path and standalone Engine tests consume the same helper. Tests cover charge consumption/retention and the `SPELL_ATTR_PROC_FAILURE_BURNS_CHARGE` exception. Trusted push [#2443](https://github.com/tyrael9/core/actions/runs/46222634634) and PR-safe [#2444](https://github.com/tyrael9/core/actions/runs/46222638723) passed. This shares semantics and tests; it does not authorize a new spell shape.

## F56c — AuraScript callback/child-heal fixture (trusted runtime validated)

The initial fixture used a non-triggered Desperate Prayer cast by a summoned Creature. Trusted push [#2455](https://github.com/tyrael9/core/actions/runs/46230394040) compiled successfully but failed its runtime assertion: `CastSpell` returned `SPELL_CAST_OK` without applying the Priest-only spell effect to the Creature, so no root callback or child heal occurred.

The current code on HEAD [`75b25e7`](https://github.com/tyrael9/core/commit/75b25e7e2bcf3f6122c7e8cf8cdb199d394de5d7) dispatches synthetic `ProcSystemArguments` through the real Core `SpellCaster::ProcDamageAndSpell` entry point, uses Core `DealHeal` for the root effect, and lets AuraScript `OnProc` cast one real triggered Lesser Heal child. The fixture requires two root OnCheckProc observations (one accepted attacker side and one rejected recipient side), exactly one OnProc, no recursive child proc check, positive root/child effective healing and matching threat deltas on both hostile references. Deferred procs are drained only from the fixture Creature's own queue.

This proves a scoped Core AuraScript callback-dispatch/child-effect path, not natural Player spell-cast proc generation or arbitrary AuraScript/SpellScript closure. Trusted push [#2461](https://github.com/tyrael9/core/actions/runs/46233412925) passed full ARM64 build, Core-backed simulator, final Runtime PASS and normal GDB exit. Its marker measured rootGain=380, childGain=51, totalGain=431, OnCheckProc attacker/recipient counts 1/1, one OnProc and exact 107.750/107.750 hostile ThreatManager deltas. Artifact [#15299357992](https://github.com/tyrael9/core/actions/runs/46233412925/artifacts/15299357992). PR-safe [#2462](https://github.com/tyrael9/core/actions/runs/46233416812) passed tests/build; private runtime skipped by design. F56c is closed only for this synthetic Core proc-dispatch fixture, not natural Player proc generation or arbitrary scripts.

## F56d — real SpellScript factory/callback and veto lifecycle (trusted runtime validated)

The fixture attaches a temporary ScriptMgr SpellScript to the real Vanilla Lesser Heal SpellEntry. Trusted push [#2467](https://github.com/tyrael9/core/actions/runs/46241413276) on source/test HEAD [a8bb948](https://github.com/tyrael9/core/commit/a8bb948c0b218c6c2c84cd84b21c7390031a748d) passed the full ARM64 build and Core-backed simulator. The diagnostic was `factory=2 init=2 check=2 acceptedCheck=1 rejectedCheck=1 start=1 onCast=1 effect=1 effect0=1 hit=1 afterHit=1 finish=1 acceptedResult=255 rejectedResult=10 healGain=55 rejectedHeal=0`; all parity flags and ScriptMgr slot/SpellEntry ScriptId restoration were 1. Final Runtime PASS and normal GDB exit; artifact [#15302591071](https://github.com/tyrael9/core/actions/runs/46241413276). Matching PR-safe [#2468](https://github.com/tyrael9/core/actions/runs/46241416933) passed pure tests, report collector, Configure, full ARM64 build and harness syntax; private runtime skipped by design.

This closes only the named Lesser Heal SpellScript factory/lifecycle and OnCheckCast-veto fixture, not arbitrary spells or scripts.

## F56e — Flash of Light ScriptEffect to 19993 child-heal fixture (trusted runtime validated)

Flash of Light rank 1 (19750) follows the pinned Core's hard-coded Paladin family / icon 242 branch and casts triggered child spell 19993. The fixture validates the loaded root's family/icon/single-ScriptEffect shape and the child's Heal shape, installs a temporary ScriptMgr SpellScript on child 19993, executes the real root ScriptEffect, and checks the child factory/init/effect/OnHit callbacks, positive effective healing, absence of positive flat spell-threat rows, healer/caster threat on both hostile ThreatManagers, unchanged recipient entries, and exact ScriptMgr/SpellEntry cleanup.

The first trusted attempt [#2469](https://github.com/tyrael9/core/actions/runs/46249822077) exposed a test-oracle bug: it sampled the healed recipient's threat entry instead of the healer/caster entry. The fixture was corrected in [#c9a9c5d](https://github.com/tyrael9/core/commit/c9a9c5dace9274097661c6e3683d709942c2f5ed). PR-safe [#2485](https://github.com/tyrael9/core/actions/runs/46251755527) passed the full pure/test/build/syntax path. Trusted push [#2484](https://github.com/tyrael9/core/actions/runs/46251750754) then passed all stages including the Core-backed simulator: `healGain=70`, expected healer threat `17.500`, actual `17.500/17.500`, recipient threat delta `0.000/0.000`, `callbackParity=1`, `threatParity=1` and `scriptSlotRestored=1`. Final Runtime PASS; artifact [#15306502615](https://github.com/tyrael9/core/actions/runs/46251750754/artifacts/15306502615).

This closes only the hard-coded Flash of Light rank-1 root/child pair; it does not authorize Holy Light, other ScriptEffect IDs, DB `spell_scripts` or arbitrary script/child graphs. It is a Core behavior probe, not a Paladin adapter.


## Acceptance and operational constraints

A milestone is closed only when its scoped code/docs/tests agree and the evidence level is explicit. A green compile does not prove runtime; a trusted simulator does not prove in-game quality; neither authorizes deployment.

- Keep NewEngine exclusive with no Legacy policy fallback.
- Keep unsupported/unknown actions fail-closed.
- Keep party/map-thread ownership and bounded work explicit.
- Preserve the existing owner-disconnect, instance and resurrection lifecycle regressions.
- Keep PR #1 Draft and the base pinned.
- Do not merge, publish an image, deploy Oracle or change the live realm as part of roadmap work.
