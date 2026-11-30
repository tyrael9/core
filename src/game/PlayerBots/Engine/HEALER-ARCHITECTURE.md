# Cross-class healer architecture

Status: design contract and rollout plan, 2026-11-29. This document does not claim that Priest healing is production-enabled or that Paladin/Shaman/Druid adapters already exist; the F56e Flash of Light fixture is a Core behavior probe, not a Paladin adapter.

## Decision

Build one shared PartyBotEngine healing pipeline with explicit per-class adapters. Do not create four independent healer engines, and do not treat class-neutral infrastructure as proof that every spell is supported.

Priest remains the first safety vertical slice. Shaman Lesser Healing Wave is the next adapter trial because its six ranks use an ordinary single-target Heal effect that fits the generic profile model. Paladin follows as a separate scripted-heal capability: Holy Light and Flash of Light are not ordinary Heal-effect profiles and require explicit Core script-effect/child-cast auditing before they can enter the shared action path. Druid follows after the direct-heal contract survives another class.

## Verified current state

The branch already contains useful shared infrastructure:

- `PartySnapshot` carries class/role identity, party health and resources, map/instance identity, in-flight spell data, value-only direct-heal spell rows, bounded periodic-heal forecasts and bounded school-absorb forecasts.
- `HealingForecast` models ordered Heal/Damage events and lower/upper outcome bounds. HoT tick values preserve Core random-dither bounds rather than inventing an exact future tick.
- `PartyCoordinator` reservations prevent multiple bots from independently claiming the same uncovered heal deficit.
- `Action::EstimateThreatImpact` defaults to `Unknown`; the threat budget accepts only an epoch-matched complete estimate or explicit `NoThreat`. Unknown/incomplete fan-out remains fail-closed.
- `PlayerAI` exposes generic spell lifecycle/admission hooks, but admission is opt-in and the defaults do not authorize a cast.

These are shared mechanisms, not yet a complete shared healer implementation. Important current Priest-only gates remain:

1. `PartySnapshotBuilder.cpp` collects value-only direct-heal profiles for healer-role Paladin, Shaman, Priest and Druid bots. Rows contain spell ID, positive direct-heal base amount, Core-calculated mana cost, actor-adjusted Core cast time and a strict `supportedSingleTargetDirect` effect-shape flag. This catalog is validated at build/runtime fixture level; its shape flag is not whole-action safety.
2. `HealerPolicy.h` now owns class-neutral uncovered-health accounting, incoming-credit, target triage, Heal-reservation and deterministic direct-heal rank selection. `PriestHealingPolicy.h` preserves Priest-named compatibility wrappers and the explicit Priest class gate.
3. `PriestDirectHealAction.h` and `PartyBotAI::CanCastDirectHeal` remain Priest-only. No Paladin/Shaman/Druid action adapter exists yet; a later adapter must apply its own spell allow-list and class-specific policy.
4. No healing action/strategy is registered in production NewEngine. Default spell-cast admission remains `Unmanaged`; whole-action healing threat remains fail-closed until complete proc/child-effect fan-out and the relevant Core admission shape are proven.

## Non-negotiable safety boundaries

### Spell-shape support is explicit

A class adapter may select only spell profiles whose behavior is explicitly modeled and tested. At minimum the profile must distinguish:

- direct single-target friendly healing;
- self-only healing;
- periodic healing (HoT);
- direct multi-target/group healing;
- jump/chain healing;
- hybrid direct-plus-periodic effects;
- channelled healing;
- triggered/child casts and scripted effects.

Unknown target selectors, scripts, AuraScripts, triggered child graphs, projectiles, effect fan-out or unresolved spell data do not silently degrade to a single-target heal. They are unsupported and must be rejected or remain diagnostic-only.

### F54o is not a universal healing-cast permission

The currently validated deferred-admission path is intentionally narrow: a non-triggered, non-scripted, zero-projectile-speed, instant single-effect Mana heal whose sole resolved recipient is the caster, with no delayed effect. The generic hook names do not make party-target casts, cast-time heals, chained heals, AoE heals or scripted effects safe. Expanding that Core admission shape requires its own fixtures and threat/effect proof.

### F54u is a negative safety proof

F54u validates that a queued spell targeting a Group member who moved to another Map/instance is rejected before authorization, with exactly one Failed terminal and no side effects. It does not validate successful cross-Map healing and does not broaden the admission contract.

### Whole-action threat must be complete

The estimate must enumerate every hostile/actual-recipient pair affected by the root cast and every supported triggered/child/proc effect. It is not enough to estimate only the nominal heal target or only the root spell. If any effect, recipient or threat owner is unknown, the entire action estimate is `Unknown` and the action remains blocked. A zero estimate is allowed only when the adapter can prove `NoThreat` for the complete action.

## Shared pipeline contract

The shared engine owns the lifecycle and party-level math:

1. Build an immutable, value-only party snapshot. Collect supported healer-class direct-heal spell profiles and preserve Core-calculated cost/cast time plus a conservative shape classification. No Core object pointers escape snapshot construction.
2. Compute each member's raw missing health and supported incoming healing/absorb credit. Use only conservative lower bounds for uncertain future healing.
3. Subtract current in-flight heals and active Heal reservations without double-counting the acting bot's own reservation.
4. Produce a triage candidate using generic policy inputs: effective health fraction, uncovered deficit, role priority, and deterministic tie-breaks.
5. Ask the class adapter to choose a spell from the actor's supported spell catalog and current resource budget.
6. Re-resolve live Core actor/target/spell state immediately before cast. Re-check Group membership, Map/instance, alive/online state, range, LOS, cast state, GCD/cooldown and mana cost.
7. Obtain a complete action-level threat envelope and assess all hostile/recipient pairs against current Core threat, reservations and other candidates in the report.
8. Reserve the target deficit with action/encounter correlation, start the Core cast, then reconcile/release reservations on every terminal outcome (success, failure, interruption, actor/target removal or timeout).

Shared code must not contain per-class spell IDs or assume that every healer uses mana, direct heals, one target, or the same ranking policy.

## Survival-first healing priority (accepted design)

The intended healer decision order is survival-first, not threat-first:

1. **Emergency rescue (P0):** treat any party member as an emergency when conservative effective/projected health is at or below the configured critical floor, or a trustworthy time-to-death estimate falls inside the selected heal's landing time plus a configurable rescue lead. This overrides ordinary role preference: a non-tank who will die before the heal lands outranks a tank who is below (but not imminently losing) the tank safety line.
2. **Tank safety (P1):** when no P0 rescue is active, stabilize the Tank/Main Tank if effective health is below the configured tank safety floor, or a complete lower-bound forecast projects it below that floor by heal arrival.
3. **Party stabilization (P2):** heal the remaining members according to normalized effective health, trustworthy remaining survival time and uncovered deficit. A tank preference is only a deterministic tie-break here, not a hard tank-first rule.
4. **Mana efficiency (P3):** choose the least costly spell that still meets the required survival outcome. A cheaper under-heal must not be selected when it allows a preventable death; mana reserve/regen optimization follows survival constraints and is not yet implemented.
5. **Threat handling (P4):** threat is a lower-order tactical concern, not a reason to suppress a known lifesaving heal. A complete, quantified threat envelope may eventually permit an explicit emergency risk override of the ordinary threat budget. **Unknown/incomplete effect, recipient or threat-owner closure remains a hard fail-closed admission blocker** and can never be overridden by a priority label. Live Core validation and impact revalidation remain mandatory.

Thresholds and emergency lead time are explicit policy configuration, not hard-coded universal health percentages. A time-to-death estimate can establish the P0 heal deadline only when the selected spell's heal-arrival time is also explicitly known; an incomplete or missing arrival forecast must not be treated as a zero-millisecond heal. Projected health at arrival is the conservative lower bound before the candidate heal itself lands. Within the same urgency tier, a known shorter time-to-death wins; then lower normalized effective health, Main Tank/Tank tie-breaks, larger uncovered deficit and stable GUID order resolve ties.

### Current implementation boundary

The existing `HealerPolicy.h` picker still selects by effective-health ratio, with Tank/Main Tank only as an exact-ratio tie-break. It does not currently project time-to-death or hostile damage. `HealingForecast` can project explicit Heal/Damage timeline events, but the current `PartySnapshot`/builder does not provide a predictive hostile-damage schedule. F58a introduces a separate pure ranking helper that consumes explicit assessments; it does not fabricate missing forecasts, replace the existing picker, connect an enemy-damage model, authorize casts or register a healer action. Live integration requires a trusted damage-input producer, spell-specific landing forecasts and Core-side revalidation.

This is an accepted target policy and staged engineering plan, not a claim that all five priorities are already active in game.

## F58a — survival-first target ranking (pure policy)

F58a adds `HealerSurvivalPolicy.h` as an independent deterministic policy primitive. It consumes value-only candidate assessments and caller-supplied emergency/tank safety thresholds. Its ordering is Emergency rescue → Tank safety → Party stability, followed by known TTD, normalized effective health, Tank/Main Tank tie-breaks, uncovered deficit and stable GUID.

The helper requires `healArrivalKnown` before comparing TTD with a rescue deadline. If an arrival forecast is marked complete while its heal-arrival instant is unknown, the candidate is invalid. The projected health-at-arrival field means the conservative lower bound immediately before this candidate's heal effects land; the candidate must never credit its own pending heal to establish its priority.

Pure tests cover emergency non-tank rescue over tank safety, tank safety over routine stabilization, earliest known TTD, normalized health across different max-health pools, incomplete arrival forecast, unknown arrival with known TTD, deterministic ties, duplicate identity and malformed roles/thresholds.

Validation: pure Engine tests passed; PR-safe [#46350698026](https://github.com/tyrael9/core/actions/runs/46350698026) and trusted current-head [#46350692518](https://github.com/tyrael9/core/actions/runs/46350692518) passed. The trusted run's Core-backed simulator reached aggregate `Runtime PASS` and normal GDB exit; that simulator covers the existing Core regression suite, while F58a itself is validated by pure tests and compilation, not a dedicated runtime dispatch.

**Boundary:** this helper does not replace `HealerPolicy.h`'s existing effective-health picker, derive TTD, add hostile damage prediction to `PartySnapshotBuilder`, select/dispatch a spell, relax the hard threat gate or register a production healer action. F58b now supplies actual damage observations and explicit completeness; F58c must still prove current hostile-source closure and a conservative damage-rate/TTD estimate before any live forecast can influence selection.

## F58b — actual damage observation input (trusted runtime validated)

F58b's implementation is [`4b82c71`](https://github.com/tyrael9/core/commit/4b82c71f1fa2af1f9db6244793e66f2386c4de8a). `Unit::DealDamage`'s post-health-change callback writes the true `healthBefore - healthAfter` loss into the active party-shard coordinator. It uses a non-creating registry lookup and observes grouped human Players as well as Bots, without relying on the victim having a `PlayerAI`. The original Bot diagnostic callback remains intact.

The coordinator retains at most 128 records over 8 seconds, isolated by Group/Map/Instance and active encounter. Overflow, invalid deltas and missing attacker identity mark the observation interval incomplete. Queries reject incomplete intervals and return a valid empty list only when that interval was fully observed. Pure tests cover overflow recovery, wrap-safe timestamps, reset boundaries and registry lookup semantics.

Trusted push [#46369907396](https://github.com/tyrael9/core/actions/runs/46369907396) passed the full ARM64 / Vanilla 5875 build and actual Core simulator. In the live fixture, an ordinary grouped Player's AI pointer was set to null before a real hostile Creature `Unit::DealDamage`; the shared coordinator recorded one exact event with `victimNoAI=1`, `coordinator=1`, `encounterActive=1`, `eventWindowComplete=1`, `eventCount=1`, `damageObserved=1`, `healthDamage=100`, and matching before/after health and attacker GUID. The same member passed the F14 health/death/resurrection trace; both F14 and F58b markers were present, the aggregate simulator reached `Runtime PASS` and GDB exited normally. Artifact [#15353544180](https://github.com/tyrael9/core/actions/runs/46369907396). PR-safe [#46369913804](https://github.com/tyrael9/core/actions/runs/46369913804) passed pure tests, build and syntax; private runtime skipped by design.

**Boundary:** this remains historical damage capture only. There is no TTD estimate and no production picker change. F58c must reconcile every observed source with complete current same-shard hostile snapshots and ensure each hostile's current `victimGuid` still points to the member; a missing/new source, unsupported spell/DoT, mixed regime, incomplete hostile set or insufficient fresh samples must remain Unknown.

## Class adapter contract

Each adapter supplies explicit, independently testable policy for:

- **Eligibility:** supported actor class, healer role, resource model and any class state that gates healing (for example, Druid form).
- **Spell catalog:** ranks actually known by the bot, Core-calculated cost, cast time, range, effect/target shape and a support classification. Store scalar/value data only.
- **Spell selection:** class-specific rank/cost trade-offs and healing style; never assume the highest base amount is always best.
- **Forecast contribution:** the supported healing interval and timing shape of the spell; do not credit unknown scripts or triggers.
- **Threat closure:** every hostile target and threat owner affected by root and child effects, or an explicit Unknown result.
- **Live cast validation:** re-resolve Core spell and target, then verify every supported precondition. Unsupported shapes fail closed.
- **Terminal handling:** consume the shared action/encounter lifecycle and reservation contract without reinterpreting Failed as Interrupted or vice versa.

The adapter returns a value-only candidate/description to the common pipeline; it does not own a separate scheduler, reservation store, snapshot clock or threat-budget implementation.

## Second adapter: Shaman Lesser Healing Wave MVP

Use Shaman Lesser Healing Wave (six known ranks) as the next pure class-adapter trial. The Vanilla 1.12 spell profiles identify these ranks as one friendly-target Heal effect; the rank allow-list is explicit:

- 8004, 8008, 8010, 10469, 10470, 10471;
- use only rows whose snapshot also has `supportedSingleTargetDirect=true`;
- exclude Chain Heal, Healing Wave ranks with unsupported target metadata, totems, proc-triggered spells and all other Shaman healing abilities from this first adapter.

The pure adapter owns only the class/rank allow-list and shared triage/rank-selection composition. It preserves Core-calculated mana cost and cast time. It is not a Core action and cannot dispatch spells. These ranks have nonzero cast time; the current whole-action threat estimator remains instant-only, and F54o's proven admission shape remains self-only. A future action therefore stays blocked until Core cast-time recipient/threat closure and pre-impact admission are separately implemented and trusted-runtime tested.

Acceptance gates:

1. Pure tests cover the Shaman class/role guard, all six known LHW rank IDs, mana affordability, selected rank/base amount/cast time, and rejection of Chain Heal or unrelated direct-heal IDs.
2. Snapshot collection includes the learned ranks only as value data; no Core pointers escape the snapshot.
3. Core-backed tests prove a real accepted cast only after cast-time target/recipient re-resolution, terminal outcomes, mana/GCD/cooldown, complete effect/proc closure and full hostile threat fan-out are modeled.
4. Production registration remains off until all gates pass and a separate review explicitly enables it.

## Paladin scripted-heal follow-on

Holy Light (for example spell 635) and Flash of Light (for example spell 19750) are `SPELL_EFFECT_SCRIPT_EFFECT` carriers in the Vanilla 1.12 spell data, not ordinary `SPELL_EFFECT_HEAL` rows. The pinned Core's `Spell::EffectScriptEffect` contains a Paladin Flash of Light path (spell icon 242) that calculates a dithered amount, applies the Libram of Divinity/Light modifiers and triggers spell 19993 on the recipient. The generic one-target Heal profile must keep rejecting this shape. Holy Light's script-effect/DB script path also requires its own trace from the source spell through the actual child heal before an adapter may claim support.

Paladin remains in scope, but its first implementation must be a separately audited ScriptEffect adapter. Do not whitelist all Paladin ScriptEffect spells, and do not infer action-level threat closure from the nominal heal amount alone.

## Follow-on class slices

- **Shaman:** first implement the bounded Lesser Healing Wave rank family through the ordinary Heal-effect profile. Chain Heal is a separate multi-target/fan-out capability and must model jump order, range, recipient selection and per-hostile threat. Healing Wave ranks need target-mode audit where the profile is not single-target; totems are a separate subsystem.
- **Druid:** Healing Touch is a direct-heal slice; Rejuvenation is periodic; Regrowth is hybrid. Form exit/entry and mana policy are class adapter responsibilities. Tranquility is a later channelled/AoE capability.
- **Shared expansion:** add additional spell shapes only when at least one real class adapter supplies a complete profile and both pure and Core-backed fixtures validate it. Never broaden support by class label alone.

## Rollout sequence

| Milestone | Scope | Exit condition |
|---|---|---|
| H0 (this document) | Record the shared-engine / class-adapter contract and current support limits | Docs agree with current code and trusted evidence |
| H1 | Extract class-neutral missing-health, incoming-credit and reservation helpers without changing Priest decisions | Existing Priest unit/fixture behavior stays identical; generic helper tests pass |
| H2 | Implement a non-production Shaman Lesser Healing Wave profile adapter with an explicit six-rank allow-list | Pure tests prove class/rank filtering, mana and cast-time metadata; no Core dispatch |
| H3 | Extend and validate Core cast-time admission/threat closure for the Shaman direct-heal MVP | **In progress:** F55a–F55f have trusted-runtime-validated scoped gates; F54f/g/h/m validate named proc/target-trigger/bounded-child paths. F56a/F56b add typed fail-closed effect-risk and shared AuraProc result/charge semantics; F56c's synthetic AuraScript dispatcher/child fixture passed trusted runtime (#2461); F56d's real Lesser Heal SpellScript factory/callback/veto fixture passed (#2467); F56e's hard-coded Flash of Light 19750→19993 ScriptEffect child-heal passed trusted runtime (#2484). F56f's natural Player-cast AuraScript proc passed trusted #2558. F56g's two-recipient natural AuraScript child-heal fan-out passed trusted #2564 with exact Player 3-ref and second-recipient 2-ref hostile coverage and shared-hostile actual/expected healer threat `79.667/79.667`; PR-safe #2565 passed build/tests/syntax. F57a's negative 1500ms deferred-cast veto regression passed trusted #2574 (aggregate Runtime PASS, normal GDB exit) and PR-safe #2575. Next H3 work: broaden named effect/child graph closure while unknowns remain fail-closed, then separately design cast-time admission/revalidation, then prove Succeeded/Failed/Interrupted reservation and mana/GCD/cooldown lifecycle. No healer action enabled.
| H4 | Reassess Priest adapter against the common contract; enable neither class by default | Review confirms parity and complete threat closure |
| H5 | Add the separate Paladin Holy Light / Flash of Light ScriptEffect adapter | Core script/child-cast behavior and complete threat effects are audited and trusted-tested |
| H6 | Add Druid direct / HoT / hybrid slices, then separately channel/AoE | Timing, form and multi-target acceptance gates pass |

## H3 progress — F55a/F55b/F55c/F55d/F55e/F55f Core impact safety

F55a extracts Core's exact resolved single Unit-target shape into `DirectHealImpactContract.h` and reuses it from the narrow F54o deferred self-heal gate. Pure tests cover exact GUID, single Unit count, zero GO/Item targets, effect mask, 64-bit zero delay, miss/reflect, and deleted/processed state. F55a does not enable party-target or cast-time healing.

F55b adds a captured impact context to the existing deferred self-heal path: caster/recipient GUID, Group ID, Map ID and Instance ID. At Core impact, after actual target-list resolution but before authorization and effects, Core re-resolves the Players and verifies both remain alive/in World, in the same exact Group and Group membership, and on the same captured Map/Instance. Pure contract tests cover Group/member/GUID/Map/Instance/World/Alive drift and valid zero-valued world Map/Instance IDs.

Trusted PR-safe [#46177348656](https://github.com/tyrael9/core/actions/runs/46177348656) and push [#46177343863](https://github.com/tyrael9/core/actions/runs/46177343863) for commit [`2390efe`](https://github.com/tyrael9/core/commit/2390efe42e8456f2bb329459f0a05354ea0376f4) both passed. The trusted Core simulator exercised both the F54o accepted positive context path and the new F55b live negative path: after a self-targeted SpellEvent was queued, the caster was removed from its real Group while remaining alive/in World on the same Map/Instance. Core emitted the new impact-context rejection for matching caster/recipient GUID and captured Group ID; authorization was skipped, failed terminal fired exactly once, there was no heal/mana/threat/cooldown/GCD effect, the event was reaped and Group/player state restored. Artifact: [#15276392748](https://github.com/tyrael9/core/actions/runs/46177343863/artifacts/15276392748). GDB exited normally and the run reached final `Runtime PASS`.

F55c adds a narrow identity-stability check to that deferred self-heal path. Core captures the exact sorted set of live hostile-reference source GUIDs attached to the recipient when prepare accepts the deferred shape. After rebuilding the impact target list but before pre-impact authorization or deferred effects, Core recollects and validates the same canonical set. Zero/duplicate GUIDs, stale or invalid sources, and any reference add/remove/replace drift veto the cast. The trusted fixture queues the spell before mutation, adds a third live hostile actor's threat reference, preserves Group/Map identity, and requires the Core mismatch branch expectedCount=2 currentCount=3 plus no heal/mana/threat/GCD/cooldown effects, one Failed terminal, event reaping and reference/resource/adapter cleanup. Pure identity-contract tests passed. PR-safe [#2385](https://github.com/tyrael9/core/actions/runs/46184737867) and trusted push [#2384](https://github.com/tyrael9/core/actions/runs/46184732906) both passed; the trusted run reached the exact Core rejection, all negative assertions, final Runtime PASS and normal GDB exit. Artifact: [#15279712331](https://github.com/tyrael9/core/actions/runs/46184732906/artifacts/15279712331).

F55c's identity sub-gate must not be confused with complete dynamic threat closure. F55d now snapshots the exact raw Core threat value for each captured hostile source GUID and rejects an impact when the GUID set is unchanged but any value differs. Pure tests reject same-GUID numeric drift and negative/non-finite values. The real queued instant self-heal fixture mutates one existing reference while preserving both hostile GUIDs and Group/Map/Instance identity. Trusted push [#2396](https://github.com/tyrael9/core/actions/runs/46200921254) reached the dedicated values-changed rejection, skipped authorization/effects, delivered exactly one Failed terminal, reaped the event, restored fixture state, reached final Runtime PASS and exited normally under GDB. Matching PR-safe [#2397](https://github.com/tyrael9/core/actions/runs/46200927420) passed tests/build; its simulator was skipped because private fixture credentials are not exposed to PR runs. Artifact: [#15286251728](https://github.com/tyrael9/core/actions/runs/46200921254/artifacts/15286251728).

F55d validates only same-reference numeric drift on the single self-recipient used by the current instant self-heal path. It does not prove actual successful-heal threat deltas across each target's hostile-reference list, helpful procs, Script/Aura triggers or child casts, or cast-time recipient stability; it does not enable party-target or cast-time healing. PartyBotAI already registers a per-bot HealReservationTerminalListener; OnSpellCastFinished publishes Engine terminal events before diagnostic trace gates, and pure tests cover exact reservation matching. Those pure tests are not a real cast-time heal reservation lifecycle. H3 remains in progress until per-target threat/proc/child closure and trusted cast-time fixtures prove acceptance/rejection plus reservation/resource/cooldown cleanup. Shaman LHW remains non-dispatchable; no healer strategy/action is registered.



## F55d preparation — heal reservation terminal-status matrix (pure tests)

The standalone Engine test TestPriestHealReservationStartRollbackAndTerminalRelease now verifies that the reservation created for a successfully started adapter action is released for all three Core terminal statuses: Succeeded, Failed and Interrupted. Each terminal is correlated by the exact heal type, target, owner, action ID and spell ID; another healer's reservation remains intact, and duplicate terminal delivery is harmless. The separate exact-reservation test continues to cover mismatched action/spell/target/encounter events.

This closes only the pure listener contract. It does not prove a real timed Core heal, nor that Spell::prepare/impact commits or rolls back mana, GCD and cooldown correctly across cast completion, interruption or rejection. The current m_timer > 0 deferred-spell guard must remain until trusted Core-backed cast-time acceptance/rejection and cleanup fixtures pass. No healer dispatch is enabled.



## F55d — same-reference threat-value snapshot (trusted runtime validated)

The deferred instant self-heal now captures each live HostileReference as a canonical (hostile GUID, raw Core threat float) pair at prepare and recollects the same pairs after Core rebuilds the impact target list. The GUID-set check remains separate so F55c keeps its exact historical diagnostic. If the GUID set is unchanged but any existing reference's raw value changes, the new impact-value gate rejects before authorization, GCD/cooldown, power, threat/proc or healing effects. Values must be finite and nonnegative; snapshots are sorted by nonzero unique GUID. The comparison is exact because both samples come from the same Core float storage, not independently calculated estimates.

Pure test TestDirectHealThreatRecipientSetIdentity covers a stable GUID set with one changed threat amount, duplicate/zero GUIDs and negative/NaN/infinite values. The real queued-cast fixture changing only an existing HostileReference value is trusted-runtime validated by push [#2396](https://github.com/tyrael9/core/actions/runs/46200921254): dedicated F55d PASS, final Runtime PASS and normal GDB exit. PR-safe [#2397](https://github.com/tyrael9/core/actions/runs/46200927420) passed its build/test path; simulator skipped for missing PR fixture credentials. Artifact: [#15286251728](https://github.com/tyrael9/core/actions/runs/46200921254/artifacts/15286251728). This remains a self-recipient instant-heal snapshot only; it does not prove threat fan-out to all Group members or proc/child/script closure.

## F55e — non-empty stable threat-snapshot positive comparison (trusted runtime validated)

The queued instant self-heal fixture re-reads the same two live HostileReference entries captured at prepare. It constructs canonical source-GUID and (source GUID, raw Core threat float) vectors and checks them against the captured vectors using `IsExactDirectHealThreatRecipientSet` and `IsExactDirectHealThreatRecipientSnapshot`, the value-only comparison helpers used inside Core's protected impact-context predicate. This is a read-only probe; it neither calls that protected method nor authorizes/commits the queued spell. F55d then mutates one existing reference and retains its negative drift assertions.

Trusted push [#2408](https://github.com/tyrael9/core/actions/runs/46210865935) for source commit [274211f](https://github.com/tyrael9/core/commit/274211f55a3d16c09274bbb10a1af5c658d9affc) passed all tests/build/runtime steps. The F55e marker confirmed the non-empty unchanged snapshot was accepted by the comparator; F55d then confirmed same-reference value drift was rejected with no authorization/effects, exactly one Failed terminal, event reaping, exact threat/reference and adapter restoration. The aggregate run reached final `Runtime PASS`; GDB exited normally. Artifact: [#15290126589](https://github.com/tyrael9/core/actions/runs/46210865935/artifacts/15290126589). PR-safe [#2409](https://github.com/tyrael9/core/actions/runs/46210870373) passed tests/build; private-fixture runtime was skipped by design.

The scope remains a non-empty snapshot-comparator positive check for the existing self-recipient instant-heal fixture. It does not prove a committed heal, each successful target's actual threat fan-out/delta, proc/child/script closure, party-target/multi-target support or cast-time admission. No healer action/strategy is production-registered; the `m_timer > 0` deferred-cast veto remains.

## Latest H3 status — F55f threat deltas, F56a risk inventory, F56b AuraProc contract and F56c callback fixture

F55f remains trusted-runtime validated by push [#2429](https://github.com/tyrael9/core/actions/runs/46211975563): a real successful direct heal applied 496 effective healing to one recipient with three hostile references; each actual ThreatManager delta was 82.667. F56a's trusted regression [#2433](https://github.com/tyrael9/core/actions/runs/46217025980) repeated the fixture with effective gain 325 and exact `54.167/54.167/54.167` deltas; final Runtime PASS and normal GDB exit.

F54f/g/h/m supply real but named examples of helpful `PROC_TRIGGER_SPELL`, `SPELL_AURA_ADD_TARGET_TRIGGER`, a three-cast nested chain and bounded four-cast/loop protection. They are not universal guarantees for arbitrary AuraScript/SpellScript callbacks or child graphs.

F56a commits [`c77dacb`](https://github.com/tyrael9/core/commit/c77dacbd73ad7ae08834cc096f65727b9d9cad30) and [`329b002`](https://github.com/tyrael9/core/commit/329b0025f817e19926f80c322476d0c8ae421441) add independent typed risk flags for active AuraScript, hard-coded helpful proc, helpful-proc flags, configured SpellScript, TriggerSpell, TriggerMissile, Dummy and ScriptEffect. The estimator retains fail-closed decisions. PR-safe #2434 and trusted #2433 passed.

F56b extracts Core's AuraProc result/charge policy to shared `AuraProcResultContract.h`; both Core `HandleTriggers` and pure tests use the same helper for CANT_TRIGGER/FAILED/OK and the failure-burns-charge attribute. Trusted push [#2443](https://github.com/tyrael9/core/actions/runs/46222634634) and PR-safe [#2444](https://github.com/tyrael9/core/actions/runs/46222638723) passed. It does not authorize new casts.

F56c's first trusted attempt [#2455](https://github.com/tyrael9/core/actions/runs/46230394040) failed because a non-triggered Desperate Prayer cast from a summoned Creature returned `SPELL_CAST_OK` without applying the Priest-only heal, so no callback/child ran. The current fixture on HEAD [`75b25e7`](https://github.com/tyrael9/core/commit/75b25e7e2bcf3f6122c7e8cf8cdb199d394de5d7) dispatches synthetic proc data through Core `SpellCaster::ProcDamageAndSpell`, applies root healing with Core `DealHeal`, and lets real AuraScript `OnProc` cast one triggered Lesser Heal child. It asserts attacker-side acceptance, recipient-side rejection, exactly one callback, no recursive child proc check, positive effective healing and matching two-hostile threat deltas. It does not demonstrate the natural proc-generation path of a Player cast.

PR-safe [#2462](https://github.com/tyrael9/core/actions/runs/46233416812) passed the full compile/test path. Trusted push [#2461](https://github.com/tyrael9/core/actions/runs/46233412925) passed the full ARM64 build and simulator: root=380, triggered child=51, total effective heal=431, two hostile deltas=107.750/107.750, callbackParity=1, threatParity=1, final Runtime PASS and normal GDB exit. Artifact [#15299357992](https://github.com/tyrael9/core/actions/runs/46233412925/artifacts/15299357992). F56c is scoped to synthetic ProcSystemArguments dispatch; natural Player proc generation remains unproven.

Next H3 work: add SpellScript factory/callback and ScriptEffect fixtures; extend supported child-effect closure; then prove cast-time acceptance/rejection and complete Succeeded/Failed/Interrupted reservation, mana, GCD and cooldown lifecycle. Keep `m_timer > 0`; do not enable Shaman LHW or register any healer action.

## Production rule

Until a class adapter has a complete spell-shape profile, live Core preflight, complete threat envelope, terminal reconciliation and trusted Core-backed acceptance, it stays unregistered. Missing NewEngine healer behavior remains a safe no-op; it must never fall through to Legacy healer decisions.


## H1 implementation note — generalized value-only spell catalog

The follow-up to the common-policy extraction records direct-heal profiles for all four supported Vanilla healer classes (Paladin, Shaman, Priest and Druid) when their CombatBot role is Healer. Each profile now carries the learned spell ID, positive base direct-heal amount, Core-calculated mana cost, actor-adjusted Core cast time, and a `supportedSingleTargetDirect` shape bit computed from the pinned Core spell definition.

The shape bit is deliberately narrow: one positive single-target direct-heal effect with a supported explicit friendly/self target mode, excluding AoE, chain/fan-out selectors, extra non-heal effects, scripts, weapon procs, reflects and channels. It is a candidate/profile filter only. It does not prove the active aura/proc graph, child-cast closure, full hostile threat set, or whether F54o's deferred pre-impact admission hook accepts the spell. In particular, nonzero cast-time party heals are still blocked by the current threat/admission path.

The shared pure rank selector ignores profile rows without this shape bit. Priest compatibility entry points remain class-gated; a later class adapter must apply its own explicit spell allow-list and class-specific rank/cast-time policy.

## 2026-11-29 evidence update — F56d / F56e

F56d passed trusted Core runtime on source/test HEAD a8bb948: the real ScriptMgr SpellScript factory/init/check/success callback lifecycle for Lesser Heal was observed; a second cast was vetoed in OnCheckCast without healing or success callbacks; and the temporary script slot plus SpellEntry ScriptId were restored. See ROADMAP.md and TESTING.md for the run and artifact.

F56e is a narrow Core behavior probe for Flash of Light rank 1 (19750), not a class adapter. It follows only the pinned Core's hard-coded Paladin family / SpellIconID 242 SCRIPT_EFFECT branch to child spell 19993 and passed trusted push #2484: `healGain=70`, per-hostile healer threat `17.500/17.500`, recipient threat delta `0.000/0.000`, child callbacks, threat parity and ScriptMgr restoration all passed. This does not authorize other ScriptEffect IDs, Holy Light, DB spell_scripts, natural Player proc generation, cast-time admission or end-to-end reservation/resource lifecycle. No Paladin or other healer action is production-registered.

## 2026-11-29 evidence update — F56f implementation

F56f's natural Player-cast proc-generation fixture is implemented in source/test commit e05f312, with CAST_END/full-reference correction in b1b3a2e. It uses an in-world Priest Player's normal non-triggered Desperate Prayer (19236) cast while a temporary AuraScript is attached to that Player, rejects the cast-end-only proc, then requires Core to produce the natural helpful heal-impact proc and run one triggered Lesser Heal child. The fixture checks attacker/recipient OnCheckProc parity, exactly one OnProc, no recursive child proc, separate effective root/child healing, complete live HostileRefManager coverage and every per-hostile healer-threat delta, root-spell settlement from the Player's active non-melee slots, and restoration of the Player aura, ScriptMgr slot, SpellEntry ScriptId and temporary actors. Trusted #2558 validated the full simulator: root/child gains 346/55, refs=3, expected threat 66.833 per reference, noPendingRootCast=1, all parity/cleanup fields=1, final Runtime PASS and normal GDB exit.

The latest source correction advances the isolated Player's own `Unit::Update` twice (configured proc delay + 250 ms per tick). This executes the queued Core `SpellEvent` before the natural deferred proc is drained; calling only `UpdatePendingProcs` would not execute the root cast. The fixture intentionally avoids synthetic `ProcSystemArguments`, direct `ProcDamageAndSpell`, and synthetic root `DealHeal` calls.

Trusted push #2558 completed the full Core-backed simulator and F56f's exact marker: rootCheck=2, castEndCheck=1, attackerCheck=1, recipientCheck=1, onProc=1, childCast=1, refs=3, hostileRefCoverage=1, allThreatRefsMatch=1, noPendingRootCast=1, root/child gains=346/55 and all cleanup flags=1. Final aggregate Runtime PASS and normal GDB exit were observed. PR-safe #2559 passed the full ARM64 build, pure tests, report collector and runner syntax; private runtime was skipped as expected.

## 2026-11-30 evidence update — F56g two-recipient child-heal fan-out

F56g extends the real F56f Player-cast proc callback to a second distinct friendly Creature recipient. The fixture records the actual primary victim passed to OnProc, executes two triggered Lesser Heal children to distinct recipients, and validates each recipient's complete HostileRefManager set. Core's heal-assist path adds threat to the real caster/healer GUID, not the healed target GUID. The Player's three-ref fan-out (two shared hostile refs plus one pre-existing ref) and the second recipient's exact two-ref fan-out are modeled separately; both shared hostile managers must show the sum of the Player recipient's full-set share and the second recipient's two-ref share, while the Player-only third reference must show only the primary component.

Trusted push #2564 on 6e4e88f passed the complete simulator. F56f marker: root/child gains 342/49, refs=3, expected primary per ref=65.167, secondary per ref=14.500, combined shared-hostile expected=79.667, actual=79.667/79.667, all parity/cleanup and noPendingRootCast flags=1. F56g marker: two successful child casts, primary/secondary recipient identities=1, child gains=49/58, primary refs=3, secondary refs=2, exact coverage and threat parity=1, combined shared actual=79.667/79.667, noFlatThreat=1 and cleanup=1. Final Runtime PASS and normal GDB exit were observed. PR-safe #2565 passed the full ARM64 build, pure tests, report collector and runner syntax; private runtime skipped as expected.

F56f/F56g remain named, bounded fixture proofs—not universal AuraScript, SpellScript or secondary-effect closure. Do not widen the production supported spell set, do not authorize cast-time heals, keep `m_timer > 0`, keep unknown graphs fail-closed, and keep every healer action/strategy unregistered until the remaining H3 gates pass.

## F57a — deferred cast-time veto regression (trusted runtime validated)

F57a is a negative safety regression for the existing Core guard in `Spell::prepare` that rejects deferred Engine heal effects when the resolved cast timer is nonzero. It does not remove that guard and does not authorize a timed heal.

The simulator borrows the live Vanilla Lesser Healing Wave rank 1 (spell 8004) `CastingTimeIndex`, verifies that the Player-resolved cast time is exactly 1500ms, and temporarily applies only that index to the otherwise supported Desperate Prayer self-heal test row. The effect selector/target shape remains the existing self-only shape, so the fixture isolates the cast-time branch rather than exercising party-target acceptance. It then uses the real Player `CastSpell` path and requires prepare to return `SPELL_FAILED_ERROR` before pre-impact authorization.

The negative contract requires one intent callback, zero authorization callbacks, exactly one Failed (not Interrupted) terminal, no active generic cast, no surviving fixture-owned `SpellEvent`, unchanged health/mana/threat/cooldown/GCD, and restoration of the Player AI, health/mana and original `CastingTimeIndex`. The fixture is part of the aggregate Core simulator success gate.

Validation status: trusted push [#2574](https://github.com/tyrael9/core/actions/runs/46332493536) passed the full build and Core-backed simulator. Its log recorded `timingProfile=1 castTimeMs=1500 intentSeen=1 rejectedAtPrepare=1 authorizationSkipped=1 terminalFailedOnce=1 currentSpellCleared=1 eventReaped=1 eventUpdates=2`, unchanged health/mana/threat/cooldown/GCD, the F57a PASS marker, aggregate `Runtime PASS` and normal GDB exit. PR-safe [#2575](https://github.com/tyrael9/core/actions/runs/46332498510) also passed build/tests/syntax and skipped the private runtime by design.

This proves only that the current timed-cast veto remains active and side-effect-free for this synthetic test shape. Positive timed-cast admission, party-target recipient revalidation, full threat closure and HealReservation/mana/GCD/cooldown settlement remain unproven. Keep `m_timer > 0`, keep Shaman LHW non-dispatchable, and keep all healer actions unregistered.