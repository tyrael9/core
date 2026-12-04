# Phase 7 — Combat-role and party-coordination architecture

Status: planning and acceptance contract, refreshed 2026-12-03 PT. Phase 7 remains **in progress**. This document separates the Tank, DPS and cross-role coordination tracks; it does not claim that any of them is production-ready.

## Architectural decision

Phase 7 is three role-policy tracks over the existing PartyBotEngine, not three new engines:

- **7A — Tank AI:** establish and maintain threat, recognize and recover aggro loss, use defensive tools deliberately, and handle multiple hostile sources.
- **7B — DPS AI:** select and retain a safe assist target, contribute damage under an explicit threat policy, and execute class/role-appropriate actions without breaking party control or crowd control.
- **7C — Party Coordination:** arbitrate shared targets and adds, coordinate CC/interrupt/dispel ownership, and reconcile role intents with healer reservations and party-wide safety.

The shared Engine remains responsible for immutable snapshots, deterministic candidate arbitration, action validation/execution lifecycle, reservations, cache invalidation and terminal results. Tank/DPS/Healer policies produce role-specific intents against those shared contracts. Do not duplicate the scheduler, action lifecycle or Core adapters per role.

The Main Tank designation is the party's assist anchor; it is not proof that the designated member is currently generating sufficient threat, nor does it override a critical survival rescue or a CC veto. The Tank role identifies an actor expected to establish/hold threat; Main Tank is a Group assignment and may be a human Player. Keep those concepts distinct in snapshots and tests.

Phase 6 remains the owner of healer selection, healing spell profiles and heal safety. Phase 7C may coordinate heal reservations and party-wide assignments, but it must not replace or weaken Phase 6's accepted survival-first order: emergency rescue, tank safety, party stabilization, mana efficiency, then threat as a lower-order concern. Unknown/incomplete spell or threat closure continues to fail closed.

## Current evidence and honest status

### 7A — Tank AI: F59a/F59b and bounded two-hostile behavior validated; F59c identity guards validated; F59d pending CI

Existing threat references, threat budgets/reservations and Main Tank identity remain shared foundations. F59a adds a test-only TankThreatTrigger and passed the trusted five-Player Core simulator: the off-tank selected a healer-peel hostile, preserved the separate human Main Tank's target, and raised its real ThreatManager threat from 0 to 140 against healer threat 60. Trusted push [#47230963674](https://github.com/tyrael9/core/actions/runs/47230963674) reached aggregate Runtime PASS; PR-safe [#47230974372](https://github.com/tyrael9/core/actions/runs/47230974372) passed public validation.

F59b adds TankAggroRecoveryTrigger, pure tests and a Core simulator fixture for a real hostile switching from the Tank to the healer and back after normal Tank damage crosses Core's strict 110%/130% threat boundary. The trusted push [#47238418837](https://github.com/tyrael9/core/actions/runs/47238418837) executed the fixture and reported `tankThreatBefore=140`, `tankThreatAfter=360`, `healerThreat=260`, `threshold=338`, `victimRestored=1` and `cleanup=1`; all Test-map stages were 1, GDB/wrapper exited 0 and the simulator's top-level result was `passed=1 exitCode=0`. The workflow nevertheless failed because the exact PASS sentence was printed with `hreat` after the unescaped `%` formatting tokens. Commit [0598144](https://github.com/tyrael9/core/commit/05981449345d93a19a9460fb5c08938036bb0111) fixes the format string and [1a64d88](https://github.com/tyrael9/core/commit/1a64d881db60db99fc56ce8e7e899c5063f8bd9d) makes future marker mismatches visible while retaining exact matching. The corrected code/test head [44475b9](https://github.com/tyrael9/core/commit/44475b9e897c10a39834a6416bca0e982bf5d03f) passed corrected-head PR-safe validation [#47249087320](https://github.com/tyrael9/core/actions/runs/47249087320) and trusted push [#47249078890](https://github.com/tyrael9/core/actions/runs/47249078890). The trusted five-Player Core fixture observed the Tank lose the healer's threat lead and recover it using normal attacks: Tank threat `140→360`, healer threat `260`, strict ranged threshold `338`, actual Creature victim restored to Tank, cleanup successful, every Test-map stage 1, GDB/wrapper exit 0 and aggregate Runtime PASS. Artifact [#15797741128](https://github.com/tyrael9/core/actions/runs/47249078890/artifacts/15797741128). F59b is accepted for this bounded normal-threat recovery slice; Taunt/Growl, defenses, sustained tanking and multiple-add arbitration remain separate acceptance gates.

A bounded two-hostile follow-on at [4c3e255f](https://github.com/tyrael9/core/commit/4c3e255f4b4c4703180778939a3a2d292b77f162) adds a second live hostile attacking a separate RangedDamage member. Its first trusted attempt [#47250973186](https://github.com/tyrael9/core/actions/runs/47250973186) exposed a fixture-ordering problem because the second add was seeded before the F44 DPS snapshot; [822efe3](https://github.com/tyrael9/core/commit/822efe388308dbbab634195f4713530a28675c02) moved that setup after the Main Tank handoff. The corrected fixture passed trusted [#47256570775](https://github.com/tyrael9/core/actions/runs/47256570775) and PR-safe [#47256578707](https://github.com/tyrael9/core/actions/runs/47256578707). It required healer-over-DPS priorities of 320/260 during acquisition and 400/340 during recovery, and preserved the secondary hostile's actual Core victim as the DPS while the Tank recovered the healer add. The F44 snapshot/handoff, F59a acquisition, F59b recovery, all Test-map stages, cleanup and final simulator `passed=1 exitCode=0` passed; GDB/wrapper exited 0. Artifact [#15805821473](https://github.com/tyrael9/core/actions/runs/47256570775/artifacts/15805821473). This is a bounded two-hostile isolation proof only; explicit add ownership, split assignments, live CC collection and broader target-churn arbitration remain open.

The pure regression suite checks a mixed hostile list: healer and DPS peel candidates are retained with their expected priorities, while a Main Tank-owned hostile, a CC-protected hostile and the Tank's current victim are excluded; duplicate hostile identity is rejected. F59c at [15097ad](https://github.com/tyrael9/core/commit/15097adec852268c78098d8c2db4285ae4413ece) extends acquisition-side fail-closed coverage to duplicated hostile GUID rows and duplicated Group member GUIDs used for victim resolution. Trusted [#47281589047](https://github.com/tyrael9/core/actions/runs/47281589047) and PR-safe [#47281597712](https://github.com/tyrael9/core/actions/runs/47281597712) passed; the new duplicate-identity assertions are pure-policy tests, not a new Core malformed-snapshot fixture.

F59d source commit [7f754c4](https://github.com/tyrael9/core/commit/7f754c4561773ae2c242381d17de216e05353023) closes a subtler fallback-ranking hazard. A duplicate threat row for a high-threat Main Tank cannot safely be handled by dropping just that row, because the remaining unique lower-threat DPS row could then be selected as the inferred victim. The policy now validates the entire party identity/threat-row set before fallback ranking: every snapshot member GUID must be nonzero and unique, and each party GUID may have at most one row in that hostile's threat list. Any ambiguity rejects the whole fallback. A pure regression covers duplicate Main Tank rows at 1100/1200 with one unique DPS row at 900 and expects no Tank candidate; non-party foreign/offline/malformed rows remain ignored as before. This is pure Engine evidence only. The source commit is not yet validated by PR-safe or trusted CI, and no dedicated Core-backed malformed threat-row fixture exists.

Acceptance gates:

1. **Role and threat snapshot:** distinguish the acting Tank role, assigned Main Tank, current victim, live hostile references and current Core threat values. Missing, stale, foreign-shard or inaccessible values must remain unknown rather than being inferred from role labels. Before fallback victim ranking, party member GUIDs must be nonzero/unique and every party GUID must have at most one threat row; any ambiguity invalidates the whole fallback ranking rather than dropping one row and potentially selecting a lower-threat DPS over an ambiguous Main Tank.
2. **Threat establishment and maintenance:** F59a is the first bounded acquisition proof: it selects an off-tank target, executes Core select/attack actions and measures a real Unit::DealDamage / ThreatManager delta (140 Tank threat versus 60 healer threat). Its trusted runtime passed. Sustained maintenance across repeated party damage/healing, natural auto-attack timing and target changes remains required; target selection alone is insufficient.
3. **Aggro-loss recovery:** F59b adds a normal-threat recovery intent. It requires existing Tank threat, complete accessible same-shard rows and a current non-Tank party victim; it respects the strict Core 110% melee / 130% ranged switch thresholds and fails closed on unknown state. A five-Player Core fixture exercises healer pull, refreshed snapshot, Engine attack and actual Creature victim return. Corrected-head PR-safe [#47249087320](https://github.com/tyrael9/core/actions/runs/47249087320) and trusted Core runtime [#47249078890](https://github.com/tyrael9/core/actions/runs/47249078890) both passed; the trusted marker recorded Tank threat `140→360`, healer threat `260`, ranged threshold `338`, victim restoration and cleanup, with all-one Test-map stages, GDB/wrapper exit 0 and aggregate Runtime PASS. F59b's bounded normal-threat aggro-recovery gate is validated. Class Taunt/Growl availability, successful cast/effect lifecycle and defensive recovery are separate future gates.
4. **Defensive response:** test each supported defensive action against a configured survival condition and verify the actual Core Aura/cooldown/resource result. No universal fixed health percentage is assumed; thresholds are configuration.
5. **Multiple-hostile handling:** test a second/add hostile, target ownership and threat recovery without overriding CC protection or causing unsafe target churn. Positioning/pathing behavior needs its own explicit acceptance if added; it is not implied by threat tests.

### 7B — DPS AI: initial assist prototype and tests exist; complete DPS slice remains open

F44 is useful but bounded evidence: pure policy tests and a trusted Core fixture cover Main Tank target priority, healer-peel fallback, CC-candidate exclusion, staged target selection followed by attack, and handoff after the Main Tank changes target. This is simulator/test-only. The current CC protection row is a test-only overlay because the snapshot builder does not yet derive that protection from live auras.

Acceptance gates:

1. **Assist contract:** prefer the current eligible Main Tank target; define and test deterministic fallback when the Main Tank or its target is unavailable. Do not confuse the Main Tank role assignment with the live target/victim.
2. **Target safety:** reject dead, friendly, inaccessible, stale, out-of-world and CC-protected targets using both snapshot eligibility and final live Core validation. Production CC protection must be derived from real Core state, not a fixture overlay.
3. **Select-to-attack continuity:** selection and attack are separate actions. Rebuild/invalidate the snapshot after selection and re-resolve the target before attack; a target switch between stages must never cause an attack on the stale target.
4. **Threat-aware damage:** use an explicit, current threat budget/owner model for damage actions. Test real damage and resulting threat against Core; do not treat a DPS assist decision as proof that executing every damage ability is safe.
5. **Role/class action policy:** add resource, cooldown, rotation and interrupt behavior only behind named supported-action profiles and their own pure/Core acceptance. No class rotation is implied by generic attack adapters.

### 7C — Party Coordination: shared primitives exist; end-to-end arbitration remains open

Existing snapshots, reservations, action arbitration and F44 assist behavior are building blocks, not a complete encounter coordinator.

Acceptance gates:

1. **Target/add ownership:** assign a clear owner or explicit split policy for each hostile. Reject conflicting Tank/DPS claims, duplicate assignments and stale ownership after death, despawn, replacement or target switch.
2. **CC/interrupt/dispel ownership:** make assignments deterministic and exclusive where the mechanic requires one owner. Verify actual Core aura/cast state and release/reassign ownership on success, failure, interruption, immunity or target removal.
3. **Healer integration:** consume and respect Phase 6 HealReservation/terminal outcomes; do not implement a second healer picker or reorder the survival-first contract. A reservation is not proof that a heal cast is authorized or will land.
4. **Party arbitration:** combine role intents against one fresh party/encounter view, apply deterministic priority and dependencies, invalidate the view after successful mutations, and preserve exact action terminal/cleanup semantics.
5. **Cross-role regression:** in one five-Player Core fixture, exercise Tank target/threat, DPS assist/damage, a healer reservation, and at least one CC/interrupt conflict. Assert the final Core state, not only the proposed candidates.

## Completion and rollout rules

A sub-track is not complete because a pure policy test, generic adapter, or another role's fixture passes. Mark each gate complete only with its named evidence:

- **Pure policy:** deterministic positive/negative inputs, malformed/incomplete input rejection and stable tie-breaking.
- **Core-backed simulator:** real five-Player Group/hostile actors and actual Core state transitions; assert exact target GUIDs, victim changes, threat deltas, Aura/cooldown/resource outcomes and cleanup as relevant.
- **CI:** PR-safe tests/build/syntax and trusted Core runtime are separate evidence levels. A skipped private runtime is not a runtime pass.
- **Gameplay/deployment:** simulator success is not in-game validation and does not authorize production registration or deployment.

Keep Legacy as the default runtime path. When NewEngine is explicitly selected it remains exclusive; unsupported actions are no-ops/fail-closed and must never fall through to Legacy decisions. No Tank, DPS, CC, interrupt or dispel production registration is implied by this roadmap.
