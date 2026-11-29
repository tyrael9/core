# PartyBotEngine roadmap

The product goal is a complete, independent PartyBot AI for the pinned Vanilla 1.12.1 / build 5875 vMaNGOS Core. In NewEngine mode the Engine is the sole AI decision authority: unsupported behavior must be a deliberate no-op, never a fallback to Legacy policy.

Legacy PartyBot fixes are maintenance work and do not count as NewEngine milestones.

## Status vocabulary

- **[x] Complete (scoped):** the phase's stated foundation/slice is implemented and supported by the evidence listed here. This does not imply every future extension is complete.
- **[~] In progress:** meaningful implementation exists, but named acceptance gaps remain.
- **[ ] Not started:** no substantive implementation for that phase yet.
- Compile CI, trusted Core simulator, in-game testing and deployment are separate evidence levels.

## Current overall position — 2026-11-28 PT

**The project is in Phase 6 (Healer), with Phase 0–5 foundations established.** Phase 7 combat coordination is partial; Phase 8 encounter strategies have not started. The repository is not yet a complete/playable autonomous combat AI.

Branch: work/partybot-engine-foundation. Current Core source HEAD: [274211f](https://github.com/tyrael9/core/commit/274211f55a3d16c09274bbb10a1af5c658d9affc). PR [#1](https://github.com/tyrael9/core/pull/1) remains Open / Draft against pinned base validation/partybot-engine-base-0e3ff01 (0e3ff01e76d4758e8a7c3108b2717cc785ed56fa). Keep it Draft. No merge, image publication, Oracle deployment or live-realm change is part of this work.

### Latest validation

- Trusted push [#2408](https://github.com/tyrael9/core/actions/runs/46210865935) for [274211f](https://github.com/tyrael9/core/commit/274211f55a3d16c09274bbb10a1af5c658d9affc): **success**. Pure PartyBotEngine tests, report-collector tests, CMake Configure, full Linux ARM64 / Vanilla 5875 Server and Realm build, simulator-harness syntax, fixture-secret preflight and the Core-backed simulator all passed. The simulator logged `stableSnapshotAccepted=1` and the dedicated F55e PASS marker before the F55d mutation; the same fixture then confirmed same-GUID threat drift rejection, no authorization/effects, exactly-once Failed terminal, event reaping and exact fixture restoration. Aggregate `Runtime PASS` was reached and GDB reported normal process exit. Artifact: [#15290126589](https://github.com/tyrael9/core/actions/runs/46210865935/artifacts/15290126589).
- PR-safe [#2409](https://github.com/tyrael9/core/actions/runs/46210870373) for the same commit: **success**. Pure Engine tests, report collector, Configure, full ARM64 Server/Realm build and harness syntax passed. Private-fixture preflight and simulator were intentionally skipped in PR context; this is compile/test evidence, not a second runtime execution.
- Trusted push [#2396](https://github.com/tyrael9/core/actions/runs/46200921254) remains accepted F55d evidence: the real queued self-heal fixture rejected same-reference raw threat-value drift before authorization/effects, delivered one Failed terminal, reaped the event, restored fixture state, reached final `Runtime PASS` and exited normally under GDB. Artifact: [#15286251728](https://github.com/tyrael9/core/actions/runs/46200921254/artifacts/15286251728).
- Trusted push [#2384](https://github.com/tyrael9/core/actions/runs/46184732906) remains accepted F55c evidence for hostile-reference GUID-set drift (expectedCount=2/currentCount=3), no effects, exactly-once Failed terminal, event reaping, final Runtime PASS and normal GDB exit. Artifact: [#15279712331](https://github.com/tyrael9/core/actions/runs/46184732906/artifacts/15279712331).

F55c and F55d are separate, narrow negative safety gates. F55e is now trusted-runtime validated as a positive non-empty GUID/raw-threat comparator check that runs immediately before F55d's negative mutation in the same queued Core SpellEvent. This remains a comparator proof only; it does not authorize or commit a positive heal, prove threat deltas or close cast-time admission.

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
| 6 | Healer vertical slice | **[~]** | Priest-first forecasts, reservations, spell/effect/threat audits and F54/F55 Core safety fixtures are substantial. H1/H2 are complete at non-production policy/profile scope. H3 has trusted-runtime-validated F55a exact-target, F55b Group/Map/Instance, F55c hostile-reference identity, F55d same-reference raw threat-value drift and F55e non-empty unchanged-snapshot comparator gates. F55e covers only the current self-recipient instant self-heal fixture and does not prove a committed heal or threat delta. Per-successful-heal-target hostile-reference fan-out/deltas, multi-target/proc/child/script closure, cast-time acceptance/rejection and end-to-end terminal/reservation/resource/cooldown cleanup remain open. No healer action/strategy is production-registered. |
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
| H3 | Core cast-time admission and dynamic threat closure | **[~]** | In progress. F55a–F55e are trusted-runtime validated at their explicit narrow gates. F55e's same-Event positive comparator check logged a non-empty stable two-reference snapshot before F55d mutated one raw threat value; F55d then rejected that drift before authorization/effects, with one Failed terminal, event cleanup and exact restoration. Remaining: prove actual threat fan-out/deltas for each successful heal target, close helpful-proc/child/script effects, then add trusted cast-time acceptance/rejection and end-to-end terminal/HealReservation/resource/cooldown lifecycle fixtures before any healer action is enabled. |
| H4 | Reassess Priest adapter against the shared contract | **[ ]** | Keep production registration off until parity and complete threat closure are demonstrated. |
| H5 | Paladin Holy Light / Flash of Light scripted-heal adapter | **[ ]** | Separate ScriptEffect/child-cast audit; do not treat these as ordinary Heal-effect profiles. |
| H6 | Druid direct, HoT and hybrid slices; later channel/AoE | **[ ]** | Separate spell-shape, timing, form and recipient acceptance gates. |

### H3 progress and remaining blockers

H2 retains Shaman Lesser Healing Wave cast-time metadata (1.5 seconds) but only proves pure profile/rank selection. The whole-action threat estimator remains intentionally instant-only because hostile references and affected recipients can change while a cast is pending. F54o proves only the narrow instant, single-effect self Mana-heal admission seam; F54u proves rejection when a queued target moves to another Map/instance.

F55a extracts the exact resolved single-Unit recipient predicate into a value-only contract and makes the F54o self-heal gate reuse it. It requires one exact GUID, one Unit target, no GameObject/Item targets, exact effect mask and zero delay, no miss/reflect, and a target row that is neither deleted nor already processed. The 64-bit Core delay is preserved without narrowing. It is a safety-contract/refactoring step, **not** a party-heal admission change.

F55b adds a Core-owned context snapshot when deferred self-heal preparation is accepted: caster and intended recipient GUIDs, the shared Group ID, and Map/Instance IDs. After Core rebuilds the actual target list, but before pre-impact authorization or any irreversible effects, it re-resolves both Players and requires exact GUID continuity, the same live Group and membership of both GUIDs, the same Map and Instance, and both Players alive/in World. The Core check first preserves the old resolved-target rejection diagnostics, then applies the new context veto. `GetMap()` is not called until World/Alive checks pass, avoiding the detached-Player assertion path.

The trusted simulator now exercises both sides of F55b's Group-context gate. After the self-targeted SpellEvent is queued, the fixture removes the caster from its real Group while leaving it alive/in World on the same Map/Instance; Core rejects the impact-context mismatch before authorization, with no healing, mana, threat, GCD or cooldown effects, exactly-once Failed terminal, event reaping and complete Group/Player restoration. F55b is complete at this scoped identity-gate level. Separately, PartyBotAI registers a per-bot HealReservationTerminalListener; OnSpellCastFinished forwards Engine spell terminals before diagnostic-trace gates, and pure Engine tests cover exact reservation matching. The F55b/F55c simulator fixtures do not yet prove an end-to-end cast-time heal reservation lifecycle; no Group-target or cast-time heal is authorized.

F55c implements a narrow hostile-reference identity sub-gate. The deferred self-heal path captures the recipient's live hostile-reference source GUID set at prepare, canonicalizes it (sorted, nonzero, unique), and requires the exact same set after Core rebuilds impact targets but before authorization or deferred effects. Invalid/stale/cross-map/dead references, duplicate or zero GUIDs and any add/remove/replace drift fail closed. An empty set means only that the captured identity set is still empty; it is not proof of NoThreat. The pure contract covers equality and malformed/drifted sets. The trusted Core fixture queues a real self-heal, adds a third live hostile reference before impact while Group/Map identity remains unchanged, and requires Core's expectedCount=2 currentCount=3 rejection plus no heal/mana/threat/GCD/cooldown side effects, one Failed terminal, event reaping and fixture-state restoration. The corrected fixture ran successfully in trusted push [#2384](https://github.com/tyrael9/core/actions/runs/46184732906): the exact mismatch branch was reached, all no-side-effect/terminal/cleanup assertions passed, and the aggregate run reached final Runtime PASS with normal GDB exit. The matching PR-safe build/test run [#2385](https://github.com/tyrael9/core/actions/runs/46184737867) also passed.

F55c's identity check remains distinct from F55d's value check. F55d records the exact raw Core threat float for each hostile source GUID at prepare and compares the same pairs after Core rebuilds impact targets. The real queued instant self-heal fixture changes one existing reference's threat value while preserving its GUID, the two-reference set, Group, Map and Instance. Trusted push [#2396](https://github.com/tyrael9/core/actions/runs/46200921254) reached the dedicated `impact threat-recipient values changed` rejection, skipped authorization, preserved health/mana/threat/GCD/cooldown/effects, delivered exactly one Failed terminal, reaped the SpellEvent, restored the original reference values and AI adapter, reached final `Runtime PASS`, and exited normally under GDB. The matching PR-safe build/test [#2397](https://github.com/tyrael9/core/actions/runs/46200927420) passed; its simulator step was skipped because PR runs do not receive the private fixture credentials. Artifact: [#15286251728](https://github.com/tyrael9/core/actions/runs/46200921254/artifacts/15286251728).

F55d closes only same-reference numeric drift for the single self-recipient used by the existing instant self-heal admission path. F55e adds a positive comparison of the two live hostile-source GUID/raw-threat pairs against the queued spell's captured snapshot before F55d's negative mutation. Neither fixture proves the complete per-target threat envelope. Core's normal direct-heal path uses the actual health gain returned by DealHeal, applies the class and spell threat modifiers, then calls the healed target's HostileRefManager::threatAssist; that helper distributes the supplied amount across every hostile reference linked to that target (unless single-target mode is selected). Positive spell_threat table entries are also processed for each successful target. A multi-target heal therefore needs a separate snapshot/delta proof for every successful target, plus closure of procs, SpellScripts, AuraScripts and triggered child casts; this is not an unconditional broadcast to every Group member. The current fixture still covers only a self-targeted instant heal. The Core `m_timer > 0` deferred-cast veto must remain. Pure HealReservation terminal-status tests cover Succeeded/Failed/Interrupted, but end-to-end Core cast-time cleanup of mana/GCD/cooldown/reservation remains unproven.

F55e is trusted-runtime validated at source commit [274211f](https://github.com/tyrael9/core/commit/274211f55a3d16c09274bbb10a1af5c658d9affc). Trusted push [#2408](https://github.com/tyrael9/core/actions/runs/46210865935) logged the dedicated F55e marker, final `Runtime PASS` and normal GDB exit; simulator artifact: [#15290126589](https://github.com/tyrael9/core/actions/runs/46210865935/artifacts/15290126589). PR-safe [#2409](https://github.com/tyrael9/core/actions/runs/46210870373) passed build/tests while skipping its private-fixture runtime step. Keep H3 in progress and do not register a healer action until all remaining threat/effect and cast-time lifecycle gates are validated.

F55e's positive snapshot-comparator probe is now trusted-runtime validated. Next H3 work is **F55f — per-successful-heal-target direct-heal threat fan-out/delta validation**, beginning with one real direct-heal target and every hostile reference attached to that target. The fixture must observe Core's actual DealHeal gain, class/spell threat modifiers, reference-count division and each hostile ThreatManager delta, with exact before/after restoration. Then continue explicit helpful-proc/SpellScript/AuraScript/triggered-child closure. Cast-time admission remains a later gate; unknown target sets, hostile recipients, effect/proc graphs or threat owners remain a hard veto.

## Numbering: phases, F-work items and H-healer milestones

These identifiers are different axes and must not be mixed:

- **Phase N** is the project-wide roadmap stage (0–8 above).
- **Fxx / F54a…F54u / F55a…** is the engineering work-item/test-milestone sequence. F54 is the completed historical Priest/healing safety series, with F54u its latest item. F55a–F55e are trusted-runtime-validated scoped gates under H3; F55e validates a non-empty unchanged GUID/raw-threat snapshot in the same queued instant self-heal fixture immediately before F55d's negative drift test. F-items do not grant permission to broaden the instant self-heal admission shape. Per-target threat fan-out/deltas, secondary effects and cast-time lifecycle remain open.
- **H0 / H1 / H2 / H3…** is the healer-architecture capability sequence in [HEALER-ARCHITECTURE.md](HEALER-ARCHITECTURE.md). H1 and H2 are complete at policy/profile scope; H3 is now in progress, not complete.
- F-items can implement or validate parts of a Phase or H-milestone. There is no one-to-one numeric conversion between F54 and H3; F55a/F55b are task IDs nested under H3, not renamings of the H3 capability.

## F54 latest safety boundary

F54u is trusted-runtime validated on commit `ae1f3f9` (included in current HEAD). Its five-Player fixture moves a live Group recipient to a distinct Stockades Map/instance while preserving the original Group and queued target GUID. The source Map cannot resolve that GUID; Core rejects through `CheckCast(false)` before pre-impact authorization. The terminal fires exactly once as Failed (`success=0`, `interrupted=0`), the SpellEvent is reaped, health/mana/threat/cooldown/GCD remain unchanged, and Map/instance/Group/adapter state is restored. See [TESTING.md](TESTING.md) for the detailed fixture contract and artifact.

F54u is a **negative safety proof**, not successful cross-Map healing and not broader cast permission. F54o remains the narrow instant self-heal admission proof. All healer actions remain unregistered.

## F55a — exact resolved single-recipient impact contract

Code commit [`f7d5201`](https://github.com/tyrael9/core/commit/f7d52013803ad3fa7b34a6330a200f9a54530b25) adds `DirectHealImpactContract.h`, a value-only predicate for the exact Core-resolved target row. `Spell::IsSafePartyBotDeferredSelfHealShape()` now feeds its resolved `TargetInfo` and Unit/GO/Item target counts into that shared predicate. The accepted F54o shape is unchanged: the expected recipient remains the caster, exactly one Unit target is present, no GO/Item target exists, effect mask is exactly `0x01`, delay is zero, miss/reflect are absent, and the target row is neither deleted nor processed.

Pure Engine coverage includes every positive/negative condition and a delay greater than 32 bits, proving Core's `uint64` impact delay is not narrowed or allowed to wrap into the instant path. The final F55a code revision passed PR-safe [#46132022118](https://github.com/tyrael9/core/actions/runs/46132022118) and trusted push [#46132017347](https://github.com/tyrael9/core/actions/runs/46132017347). The trusted run completed the existing fixture-backed simulator through F54u, final `Runtime PASS` and normal GDB exit; it does not contain a dedicated F55a marker or prove a successful party-target/cast-time heal.

F55a does not prove Group membership, map/instance identity, dynamic hostile-reference fan-out, proc/child-effect closure or whole-action threat completeness. It does not broaden F54o, enable Shaman LHW, or register a healer action. H3 remains in progress.

## Acceptance and operational constraints

A milestone is closed only when its scoped code/docs/tests agree and the evidence level is explicit. A green compile does not prove runtime; a trusted simulator does not prove in-game quality; neither authorizes deployment.

- Keep NewEngine exclusive with no Legacy policy fallback.
- Keep unsupported/unknown actions fail-closed.
- Keep party/map-thread ownership and bounded work explicit.
- Preserve the existing owner-disconnect, instance and resurrection lifecycle regressions.
- Keep PR #1 Draft and the base pinned.
- Do not merge, publish an image, deploy Oracle or change the live realm as part of roadmap work.
