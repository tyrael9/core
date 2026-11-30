# PartyBotEngine roadmap

The product goal is a complete, independent PartyBot AI for the pinned Vanilla 1.12.1 / build 5875 vMaNGOS Core. In NewEngine mode the Engine is the sole AI decision authority: unsupported behavior must be a deliberate no-op, never a fallback to Legacy policy.

Legacy PartyBot fixes are maintenance work and do not count as NewEngine milestones.

## Status vocabulary

- **[x] Complete (scoped):** the phase's stated foundation/slice is implemented and supported by the evidence listed here. This does not imply every future extension is complete.
- **[~] In progress:** meaningful implementation exists, but named acceptance gaps remain.
- **[ ] Not started:** no substantive implementation for that phase yet.
- Compile CI, trusted Core simulator, in-game testing and deployment are separate evidence levels.

## Current overall position — 2026-11-30 PT

**Project status:** Phase 6 / Healer remains in progress. H1/H2 are complete only at pure policy/profile scope; H3 retains narrow trusted Core-runtime gates and the existing fail-closed cast boundary. F58a remains pure-policy validated and is not wired into production. F58b actual post-mitigation damage history is trusted-runtime validated for grouped human Players without PlayerAI. F58c now has a dedicated trusted Core fixture proving two current hostile sources, four actual damage events, complete snapshot enumeration and fail-closed incomplete/foreign-source cases. Damage-rate/TTD inference, F58a integration, healer action registration, broader effect closure, positive cast-time admission and end-to-end resource lifecycle remain open.

**Implementation head:** [7004021](https://github.com/tyrael9/core/commit/7004021a35a4b2113122135a8af6003098b29a13) completes the F58c Core-backed fixture and exact sample-window handling. Trusted push [#46385784535](https://github.com/tyrael9/core/actions/runs/46385784535) passed pure tests, report collector, Configure, full ARM64 / Vanilla 5875 build, harness syntax, fixture-secret preflight, dedicated F58c runner marker and Core-backed simulator; diagnostic: hostilesComplete=1, liveSources=2, events=4, closed=1, source0Samples=2, source1Samples=2, incompleteRejected=1, foreignSourceRejected=1. GDB exited normally and aggregate Runtime PASS followed. Artifact [#15360269537](https://github.com/tyrael9/core/actions/runs/46385784535/artifacts/15360269537). PR-safe [#46385795471](https://github.com/tyrael9/core/actions/runs/46385795471) passed tests, report collector, Configure, full ARM64 / Vanilla 5875 build and runner syntax; private runtime skipped by design. Generic CI Build [#46385784506](https://github.com/tyrael9/core/actions/runs/46385784506) / [#46385795400](https://github.com/tyrael9/core/actions/runs/46385795400) was intentionally skipped by the branch-specific workflow exclusion, not failed. PR [#1](https://github.com/tyrael9/core/pull/1) remains Open / Draft against pinned base validation/partybot-engine-base-0e3ff01.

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
- **F56f trusted push #2558:** [success](https://github.com/tyrael9/core/actions/runs/46321294472); natural non-triggered Desperate Prayer cast, CAST_END rejection, one natural AuraScript heal-impact proc and one Lesser Heal child; root/child gains `346/55`, three-ref hostile coverage, exact `66.833/66.833` healer-threat deltas, `noPendingRootCast=1`, final Runtime PASS and normal GDB exit.
- **F56g trusted push #2564:** [success](https://github.com/tyrael9/core/actions/runs/46327490159) on `6e4e88f`; two distinct child-heal recipients. Marker: child gains `49/58`, primary refs `3`, secondary refs `2`, secondary component `14.500`, shared-hostile combined expected/actual `79.667/79.667`, exact recipient identities, both threat parities and cleanup `1`; final Runtime PASS and normal GDB exit. PR-safe #2565 [success](https://github.com/tyrael9/core/actions/runs/46327495743) passed pure tests, report collector, full ARM64 / Vanilla 5875 build and runner syntax; private runtime skipped as expected.
- **F57a deferred cast-time veto — trusted runtime passed:** code on [`72710f7`](https://github.com/tyrael9/core/commit/72710f7986b8822f8898b3be6ecb6a7d37065619) borrows Vanilla Lesser Healing Wave rank 1 (spell 8004)'s real 1500ms cast-time index and temporarily applies it to the existing self-heal fixture. Core prepare rejects before pre-impact authorization; the fixture checks one Failed terminal, no active cast/effects/resource/threat/GCD/cooldown changes, SpellEvent cleanup and restoration of the test SpellEntry. Trusted push #2574 completed the Core-backed simulator and aggregate `Runtime PASS`; GDB exited normally. PR-safe #2575 passed tests/build/syntax and skipped private runtime as designed. This is a negative guard regression only, not timed-heal acceptance.
The earlier F56c trusted attempt #2455 exposed an invalid NPC spell-cast assumption; the corrected fixture explicitly documents synthetic Core proc-dispatch/DealHeal scope.

### Current healer state

H1/H2 remain pure policy/profile work; no Shaman LHW dispatch exists. H3 has scoped trusted-runtime gates F55a–F55f. F55f proves actual direct-heal assist-threat distribution for one successful heal target and all three hostile references attached to that target; it does not prove every recipient/effect shape.

F56f trusted push #2558 passed the natural non-triggered Player Desperate Prayer path: one CAST_END-only proc rejected, one natural heal-impact proc accepted, one Lesser Heal child, root/child gains 346/55, refs=3, exact 66.833 threat on each hostile reference, noPendingRootCast=1, cleanup=1, final Runtime PASS and normal GDB exit. The earlier #2556 result was only a post-GDB exact-string LOS matcher failure, fixed in 9308b7b. F56f remains a named natural-proc proof, not arbitrary AuraScript closure.

F56g trusted push #2564 passed a second distinct recipient child-heal through the same natural AuraScript OnProc callback: child gains 49/58, primary/secondary recipient refs=3/2, secondary expected per ref=14.500, combined shared-hostile expected/actual=79.667/79.667, exact recipient identities, both threat parities and cleanup=1, final Runtime PASS and normal GDB exit. Core heal-assist threat is recorded against the healer/caster GUID: the two shared hostile entries combine the Player's three-ref share with the secondary target's two-ref share; the Player-only third reference receives only the primary component.

F56c does not prove natural Player-cast proc generation. F56d closes only the tested Lesser Heal SpellScript callback/veto lifecycle. F56e closes only Flash of Light rank 1's hard-coded ScriptEffect branch and child spell 19993; it does not authorize other ScriptEffect IDs, Holy Light, DB spell_scripts or arbitrary child graphs. F56f/F56g are bounded fixture proofs; they do not establish universal AuraScript/SpellScript/effect closure. F57a's negative regression for the existing `m_timer > 0` veto passed trusted runtime; it grants no positive timed-cast permission. Remaining H3 work includes broader supported effect/child graphs, live target/threat revalidation for any future cast-time acceptance, and Succeeded/Failed/Interrupted HealReservation/mana/GCD/cooldown lifecycle proof.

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
| 6 | Healer vertical slice | **[~]** | Shared healing policy and class profile foundations are present, but no healer action is production-registered. F55/F56/F57 retain scoped trusted-runtime proofs; F58a is pure-policy validated; F58b grouped-human actual-damage capture is trusted-runtime validated. F58c now has trusted Core-runtime proof for current two-hostile source closure and incomplete-snapshot/foreign-source negatives. No damage-rate/TTD model, F58a runtime integration, positive cast-time admission or full reservation/resource lifecycle is established. Keep the deferred-cast veto and production registration boundary.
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
| H3 | Core cast-time admission and dynamic effect/threat closure | **[~]** | F55a–F55f are trusted-runtime validated at scoped gates. F56c covers synthetic Core AuraScript dispatch/child behavior; F56d validates real Lesser Heal SpellScript callbacks/veto; F56e validates one hard-coded Flash of Light rank-1 ScriptEffect/19993 child-heal path. F56f is fully trusted-runtime validated by #2558. F56g is fully trusted-runtime validated by #2564: one natural Player cast/proc triggered two child heals to distinct recipients, exact recipient identities, complete three-ref and two-ref HostileRefManager sets, and combined per-hostile healer-threat parity. F57a's negative regression for Core's existing timed-cast prepare veto passed trusted push #2574; this does not validate positive timed-cast admission. Remaining: broader supported effect/child graphs, future positive cast-time acceptance with live target/threat revalidation, and Succeeded/Failed/Interrupted HealReservation with mana/GCD/cooldown lifecycle.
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

**Remaining H3 sequence:** (1) extend named supported proc/secondary-effect graphs beyond F56f/F56g and F54g/h target-trigger/nested-child examples, requiring exact successful recipients and per-hostile threat deltas while unknown graphs remain fail-closed; (2) retain F57a's negative proof for the current cast-time veto, then separately design positive timed-cast admission only after live target/threat revalidation can be guaranteed; (3) verify Succeeded/Failed/Interrupted HealReservation, mana, GCD and cooldown lifecycle. Keep m_timer > 0 deferred-cast veto and do not register any healer action until every gate is closed.

## F58a — survival-first target ranking (pure policy)

F58a adds a separate deterministic selector in `HealerSurvivalPolicy.h`. It ranks explicit candidate assessments in the accepted order: Emergency rescue, Tank safety, Party stability, then deterministic tie-breaks. An emergency non-tank rescue overrides non-emergency tank work; outside emergencies, a tank below its configured safety floor outranks routine stabilization. Thresholds and rescue lead are explicit configuration, not universal hard-coded percentages.

The helper requires explicit completeness flags. `timeToDeathMs` is compared with a heal deadline only when both `timeToDeathKnown` and `healArrivalKnown` are true; a complete projected-health-at-arrival value is invalid unless heal arrival is known. The projected-health value is the conservative lower bound **immediately before the candidate heal lands**, so the candidate cannot count its own heal as proof of urgency. Unknown/incomplete values stay unknown.

The pure tests validate ordering, different max-health pools, tank/emergency overrides, deterministic ties and malformed/incomplete-input rejection. They do **not** add future hostile-hit sampling to `PartySnapshotBuilder`; the current timeline projector consumes caller-supplied damage events. PR-safe [#46350698026](https://github.com/tyrael9/core/actions/runs/46350698026) and trusted current-head [#46350692518](https://github.com/tyrael9/core/actions/runs/46350692518) passed; the trusted simulator's `Runtime PASS` is the existing Core regression suite, not a direct runtime execution of this pure helper. F58a is not live integration, cast authorization, mana optimization, a threat-budget override or production healer registration. The existing effective-health picker remains unchanged until trustworthy incoming-damage/TTD inputs and spell-specific landing forecasts exist.
## F58b — bounded actual-damage observation (trusted runtime validated)

Implementation: [`4b82c71`](https://github.com/tyrael9/core/commit/4b82c71f1fa2af1f9db6244793e66f2386c4de8a) adds a value-only `ObservedDamageEvent` stream to `PartyCoordinator` and a non-creating `PartyCoordinatorRegistry::GetExisting(Group, Map, Instance)` lookup. Core's `Unit::DealDamage` records the actual `healthBefore - healthAfter` delta from its post-health-change notification; the event includes target/attacker GUID, before/after HP, spell ID, damage type and monotonic timestamp. This captures grouped human Players as well as Bots; the existing per-Bot `PlayerAI::OnDamageTaken` diagnostic callback is retained.

Each active encounter shard keeps at most 128 recent events within an 8-second retained horizon. Encounter start/close clears history. Invalid/unattributed records and ring overflow mark the observation window incomplete. `CopyRecentObservedDamageEvents` distinguishes a fully observed empty interval from missing/incomplete history and recovers only after the affected gap ages outside the requested window. The hook uses a non-creating lookup and does not allocate coordinators for unrelated damage events.

The real Core fixture temporarily clears an ordinary grouped Player's `AI()` pointer, confirms it remains null, applies damage through a real hostile Creature `Unit::DealDamage`, restores the prior AI pointer, then reads the active shared Group/Map/Instance coordinator. It requires exact target/attacker identity, actual HP delta, before/after HP, spell ID, damage type and timestamp. The same member also produces the existing health/death/resurrection state trace. Final runtime diagnostics: `victimNoAI=1 coordinator=1 encounterActive=1 eventWindowComplete=1 eventCount=1 damageObserved=1 healthDamage=100 healthRecord=1 deathRecord=1 resurrectionRecord=1`.

Pure tests cover active-encounter gating, exact attribution, valid empty target windows, malformed/unattributed events, overflow/recovery, encounter isolation, clock wrap and non-creating registry lookup. Trusted current-head push [#46369907396](https://github.com/tyrael9/core/actions/runs/46369907396) passed full Linux ARM64 / Vanilla 5875 build and the Core-backed simulator with the F58b-specific marker, legacy F14 marker, aggregate `Runtime PASS` and normal GDB exit; artifact [#15353544180](https://github.com/tyrael9/core/actions/runs/46369907396/artifacts/15353544180). Matching PR-safe [#46369913804](https://github.com/tyrael9/core/actions/runs/46369913804) passed pure tests, report collector, Configure, full build and runner syntax; private runtime skipped by design.

**Boundary:** F58b proves historical actual HP-loss capture only. It does not predict future hits or calculate TTD. F58c now implements the next identity/completeness gate at pure-policy and snapshot-metadata scope; it still does not estimate future damage or change production selection.

## F58c — current hostile-source closure (trusted Core runtime validated)

Implementation commit [04604c4](https://github.com/tyrael9/core/commit/04604c4f5a2fde4fc0d9b99b98828654c245e089) adds PartySnapshot.hostilesComplete, Group/Map/Instance identity to each ObservedDamageEvent, coordinator shard stamping/filtering and the value-only AssessObservedDamageSourceClosure policy in HostileDamageSourcePolicy.h. The policy requires a fresh same-shard snapshot with complete hostile enumeration, a live target, unique live hostile sources still targeting that member, and the configured minimum number of fresh observations at distinct timestamps for every current source. Invalid, incomplete, foreign or mismatched evidence fails closed with a typed reason.

Pure tests cover the positive two-source/two-sample set and rejection of incomplete collection, missing/new/switched sources, stale or same-time samples, foreign shard, stale/missing/dead targets or hostiles, duplicate GUIDs, malformed HP deltas and invalid configuration.

The Core-backed fixture added to CoreCombatSimulator.cpp exercises the actual builder and coordinator. In the real five-Player Group scene, two live hostile Creatures already targeting the same member each deliver two real Unit::DealDamage hits. The fixture copies the resulting shard-scoped observations, calls AssessObservedDamageSourceClosure against the Core-built snapshot, then verifies an incomplete snapshot returns IncompleteHostileSet and an injected foreign attacker returns ForeignObservedSource. The simulator runner requires a dedicated F58c PASS marker.

Trusted push [#46385784535](https://github.com/tyrael9/core/actions/runs/46385784535) passed pure Engine tests, report collector, Configure, full Linux ARM64 / Vanilla 5875 build, simulator harness syntax, fixture-secret preflight and Core-backed simulator. Runtime diagnostic: liveHits=1 snapshotBuilt=1 hostilesComplete=1 liveSources=2 events=4 eventWindowComplete=1 closed=1 source0Samples=2 source1Samples=2 incompleteRejected=1 foreignSourceRejected=1. The dedicated F58c marker appeared, GDB exited normally and aggregate Runtime PASS followed. Artifact [#15360269537](https://github.com/tyrael9/core/actions/runs/46385784535/artifacts/15360269537). Matching PR-safe [#46385795471](https://github.com/tyrael9/core/actions/runs/46385795471) passed pure tests, report collector, Configure, full ARM64 / Vanilla 5875 build and runner syntax; private runtime skipped by design.

**Evidence boundary:** this proves the current two-source same-shard closure path plus incomplete-snapshot and foreign-observation rejection in the tested Core scene. It does not model arbitrary spell/DoT mechanics, estimate a per-source damage rate, predict future hits or calculate TTD. It does not enable the F58a ranker or any healer action.

**Next gate:** build a conservative mitigation-aware source-rate/TTD estimator from multiple bounded windows, with explicit source/mechanic classification, confidence/freshness requirements and fail-closed handling for regime changes, DoTs, source switches and missing observations. Validate that model independently before allowing its results to influence survival-first selection. Keep unknowns Unknown, keep m_timer > 0, and keep healer actions unregistered.
## Numbering: phases, F-work items and H-healer milestones

These identifiers are different axes and must not be mixed:

- **Phase N** is the project-wide roadmap stage (0–8 above).
- **Fxx / F54a…F54u / F55a… / F56a… / F57a… / F58a… / F58b… / F58c…** is the engineering work-item/test-milestone sequence. F58c source closure and the two-source Core fixture are trusted-runtime validated on head 7004021; the next separate gate is a mitigation-aware rate/TTD estimator, not production healer activation.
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
