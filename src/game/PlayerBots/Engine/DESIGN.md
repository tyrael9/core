# PartyBotEngine — current design and implementation plan

## 1. Product goal

Build a dependable Group/Raid-wide PartyBotEngine for the deployed Vanilla 1.12.1 / client build 5875 server. The same architecture must coordinate a five-member party, a 20-player raid and a 40-player raid as one complete Group. Human Players and Bots participate in one global tactical model for healing, tanking, damage, crowd control, recovery and encounter mechanics. Correctness, predictable resource use and diagnosability take priority over maximizing Bot count.

This is an independent decision engine implemented against the pinned vMaNGOS C++14 Core. It is not a rewrite of the Player/session/group runtime, and it is not a per-role migration that lets old and new policies compete.


## 1A. Core boundary and integration model

The Engine is an in-process, plugin-like policy module, not a second implementation of Core gameplay. It reads value-only observations and sends commands through a narrow adapter on the owning Map thread. The same Core cast/attack/movement/item APIs and the same game rules must apply to Bots and ordinary Players.

Core-side changes are limited to small, optional, domain-neutral observation or command seams where an existing API is insufficient. Generic Core gameplay code must not include PartyBotEngine headers, store PartyBot-specific fields, invoke Group/Raid policy, or branch on Bot/Engine origin to alter cast, resource, GCD, cooldown, Aura, proc, threat or movement semantics. Core-backed simulator orchestration belongs in a separate test target, not production server startup.

This boundary is normative. The **Architecture Gate / Core Boundary Audit remains open**, but it is not a blanket freeze on Engine-owned development. Apply P0 correctness and safety gates before a capability is integrated; continue P1 observer, Session/Map and residual Host audits in parallel; P2 mechanical cleanup may proceed without blocking feature work. Bounded policy additions are allowed only within their documented proof scopes. Full role rotations and encounter actions remain gated by their own Core lifecycle evidence. See `CORE-BOUNDARY-AUDIT.md`, `ARCHITECTURE.md` and `ROADMAP.md`.

## 2. Compatibility and operational baseline

- Core baseline: `0e3ff01e76d4758e8a7c3108b2717cc785ed56fa`
- Client/data: Vanilla 1.12.1 / build 5875
- Language: C++14
- Target: Linux ARM64, Oracle A1 (1 OCPU / 6 GB)
- No external inference service or new database schema
- No production image publication, deployment or live-realm modification without explicit approval

The detailed Core API constraints are in `VMANGOS-API-AUDIT.md`; architecture and authority rules are in `ARCHITECTURE.md` and `GROUP-RAID-CONTRACT.md`; encounter capabilities are in `ENCOUNTER-ARCHITECTURE.md`; milestone status and evidence are in `ROADMAP.md`.

## 3. Runtime authority

The runtime has one PartyBot decision path: `PartyBotEngine`. The Legacy/Shadow/NewEngine authority selector and the `PlayerBot.EngineAuthority` / `PlayerBot.EngineShadow` settings were retired in §144. `PlayerBot.EngineEnabled` is the sole runtime opt-in and defaults to `0`.

`PartyBotAI::UpdateAI()` retains Bot initialization and owner/lifecycle handling, calls `UpdatePartyBotEngine()` and returns. When Engine is disabled, no Legacy policy or Engine decision is dispatched; disabling Engine does not restore a fallback. When enabled, Engine is the exclusive decision authority. Unimplemented behavior is a deliberate no-op, never a Legacy class rotation, heal, tank/assist, CC, dispel or target-selection fallback. Core-backed simulator fixtures may set a test-only per-instance Engine enable bit; that is test infrastructure, not a second production mode.

Production registration remains intentionally narrow. The generic movement/recovery registrations are `FollowPartyMemberAction`, `StopFollowingAction`, `AutoResurrectSelfAction` and `ResurrectGroupMemberAction`. In addition, §§147–148 register two bounded combat policies: **DPS assist**, which follows the Main Tank/party assist target and attacks only from a fresh selected-target snapshot, and **Tank off-tank threat acquisition**, which may select a current party peel/SplitAdd while preserving the Main Tank primary lease. These are target-acquisition/auto-attack policies, not complete class rotations or full Tank/DPS roles; they passed Trusted [#8467](https://github.com/tyrael9/core/actions/runs/53075817447) and PR-safe [#8468](https://github.com/tyrael9/core/actions/runs/53075822915). Priest healing, Tank Taunt/defensives, full Tank/DPS rotations and Phase 8 encounter strategies remain unregistered. The F62a/F62b/F62c, F63a and F66 diagnostic records below remain bounded fixture evidence, not additional production registrations: F62a validated a real Warrior Defensive Stance/Taunt Core spell lifecycle; F62b and the later F63a fixtures exercised test-only Warrior spell/CC snapshot, threat-budget, Core preflight and Aura/health paths; F66b–F66e provide named damage-profile/Spell diagnostics. Unknown threat/effect behavior remains fail-closed.

## 4. Decision and execution pipeline

1. Build or reuse a value-only observation of the complete Core Group roster and the active encounter; map/instance-local views are observation partitions, not independent planning domains.
2. Determine bot state, role context and active encounter.
3. Evaluate due triggers using cached facts and explicit invalidation.
4. Generate named action candidates with target identity and intent.
5. Apply eligibility/usefulness checks, multipliers, vetoes and channel arbitration.
6. Reserve shared party resources/targets where the action contract requires it.
7. Resolve actor and target GUIDs on the owning map thread and repeat action-specific live Core preflight immediately before side effects.
8. Execute through a CoreAction adapter and record the authoritative Core result.
9. Invalidate affected values, release/retain reservations by exact action/encounter correlation and emit bounded trace events.

Evaluation is read-only; execution is separate. Snapshot, queue, cache, reservation, event and trace storage must remain bounded.

## 5. Ownership and threading

`PartyBotAI` remains the Core lifecycle/map-thread host. The target architecture has one authoritative Group/Raid coordinator for the entire Core Group identity and membership generation. It owns global target/add leases, role responsibilities, encounter mechanic assignments and healing/CC/interrupt/dispel reservations across every subgroup and every human/Bot member.

Snapshots are immutable GUID/scalar values. Per-map/instance observations and caches may remain local to respect Core thread ownership, but they must reconcile with the same Group-wide assignment authority; they must not become independent tactical coordinators. Cross-map transitions publish only value data, invalidate stale observations and trigger global lease reconciliation. Every Core action executes on the actor's owning map thread and revalidates the exact global assignment before side effects.

The current source still has map/instance PartyCoordinator shards and same-map five-Player fixture coverage. This is an implementation limitation, not the intended architecture and not evidence of 20/40-member Raid support. `PartyCoordinator` is a legacy implementation name; its target semantics are Group/Raid-wide.

Owner reconnect and Bot lifetime persistence remain host responsibilities. Their lifecycle tests must stay intact as engine behavior expands.
## 6. Strategy composition

One decision queue composes state, generic safety, class, role, Group/Raid and encounter strategies. Roles are policy context, not separate executors. A Priest Healer arbitrates generic, Priest, healer and encounter actions in its own queue while its target selection and Heal reservations are coordinated globally across the entire Group.

## 7. Validation and rollout

Pure C++14 tests cover deterministic policy and state-machine contracts. The dedicated PartyBot workflow validates pure tests, the read-only report collector, Configure, full Linux ARM64 / Vanilla 5875 Server+Realm compilation and simulator-harness syntax. Trusted push runs additionally execute the fixture-backed Core simulator when its data secrets are available; PR runs intentionally skip the secret-backed runtime.

A CI pass is not an in-game test. A simulator pass proves only its asserted Core fixtures, not overall gameplay quality. Engine is the only PartyBot decision path; `PlayerBot.EngineEnabled` remains off by default until strategy coverage and Core-backed validation justify a deliberate opt-in. Every production policy requires Core accepted/rejected/terminal, stale-snapshot, resource, threat and cleanup coverage.

No merge, image publication, deployment or realm-side change is authorised by CI alone.

## 8. Current implementation position (2027-01-01)

At §144, PartyBotAI became an Engine-only Core Host: Legacy runtime policy and Shadow authority are retired; `PlayerBot.EngineEnabled` is the sole opt-in and remains off by default. Production registration includes Follow, Stop Following, Self Resurrection and Group Resurrection, plus the two bounded DPS-assist and Tank off-tank target-acquisition policies accepted in §§147–148. Those policies do not provide complete class rotations, full Tank/DPS roles or general encounter mechanics. The Architecture Gate remains open, with P0/P1/P2 gates applied per capability rather than as a blanket freeze. The Phase 5/6 records that follow retain their original, narrow acceptance scopes and are not permission to register additional actions.

Phase 6 remains a Priest-first healer safety slice, not a production healer. H1/H2 are accepted at pure policy/profile scope. H3 has named Core-backed evidence for Heal impact, threat, lifecycle and dynamic recipient boundaries: F55a–F55s, F56f–F56h natural proc/recipient fan-out, and F56i–F56s Flash of Light ScriptEffect/child callback and threat attribution. F56p/q/r prove named live hostile-reference expansion and contraction at different callback timings; F56s proves two independent roots with overlapping exact-recipient hostile sets and was aggregate Trusted-accepted in [#49090502428](https://github.com/tyrael9/core/actions/runs/49090502428), with 75/77 HP gains and 18.750/19.250 per-reference shares. F56t is aggregate Trusted-accepted in [#49096079568](https://github.com/tyrael9/core/actions/runs/49096079568), with a 77 HP independent-root heal and exact 19.250/19.250/0.000 threat attribution after the preceding child target-death race. F56u is aggregate Trusted-runtime accepted: the accepted-child OnEffectExecute suppression had zero impact, then a fresh root healed 72 HP with exact 18.000/18.000/0.000 threat in [#49097465542](https://github.com/tyrael9/core/actions/runs/49097465542). F56v is aggregate Trusted-runtime accepted in [#49134703772](https://github.com/tyrael9/core/actions/runs/49134703772): the rejected child had no HP/threat impact, then a fresh root healed 68 HP with exact 17.000/17.000/0.000 threat. F56c remains a synthetic proc-dispatch fixture; F56f is the natural Player proc-generation proof. These are named test-only proofs, not full effect closure or a production healer. F56al and F56am then accepted normal-Player Holy Light Core impact/threat diagnostics: a 49-HP self-Heal with three live hostile references at 4.083 assist threat each, and a 47-HP distinct same-Map friendly-recipient Heal with three recipient-owned references at 3.917 each while a caster-only decoy received no Heal threat. F56an implements explicit friendly/Group recipient context guarded by the same live Group, Map and Instance and snapshots recipient hostile references/threat. Its isolated fixture plus F54r/F54s/F54t/F54u and downstream Test-map assertions passed the complete Trusted push [#5410](https://github.com/tyrael9/core/actions/runs/49509689124), including aggregate Runtime PASS. F56ao is aggregate Trusted-runtime accepted in [#5414](https://github.com/tyrael9/core/actions/runs/49585012718) for the same-Group normal-Player Holy Light impact, exact three-reference threat parity and caster-only decoy isolation. These are named diagnostics, not positive Bot timed-cast admission or production healer registration.

Still blocked from production:
- `PriestDirectHealAction` whole-action threat remains Unknown; no Priest Healing Strategy is registered.
- F56d closes only the tested Lesser Heal SpellScript path; F56e tests only Flash of Light rank 1 and child 19993, while other ScriptEffect/child paths stay fail-closed.
- Positive Bot Core-admitted timed-Heal execution and its complete successful impact/terminal/resource lifecycle remain unaccepted. F56an proves the negative same-Group recipient-context and pre-authorization rejection boundary; F56ao adds a normal-Player same-Group Core impact/threat diagnostic, not a Bot action. Keep the current `m_timer > 0` deferred-cast veto.
- Full class combat rotations for Druid, Shaman, Paladin, Warrior, Mage, Warlock, Hunter and Rogue remain unimplemented; the two bounded DPS/Tank target-acquisition policies do not amount to class strategies.
- Group/Raid track 7C.1–7C.5 is accepted at its documented boundaries: complete roster publication, Map-owned live observation partitions, Group-wide reduction, one process-wide Group assignment authority, and addressed Bot execution with exact-owner/Core terminal correlation and lifecycle fencing. 7C.6a–7C.6j are accepted at their documented additive Heal assignment, value-observation, producer, receipt, real Core Heal/terminal and rebind boundaries. Map partitions remain observation/execution boundaries only; all subgroups share one tactical domain and assignment namespace.

Phase 8 progress is tracked in `ENCOUNTER-ARCHITECTURE.md` and `ROADMAP.md`: P8.0 observation/lifecycle/phase evidence and P8.1 Aura/hard-constraint groundwork are integrated at their documented gates; P8.2a–P8.2d provide the generic objective, assignment, Provider-catalog and World-arbitration substrate; P8.2e.1–P8.2e.3 add positive Spell evidence capture and Authority-owned settlement. The §175 stable same-frame contributor-order refinement passed exact-head Trusted-runtime and PR-safe CI at `45a68f86` (Trusted [#53242802221](https://github.com/tyrael9/core/actions/runs/53242802221), PR-safe [#53242806804](https://github.com/tyrael9/core/actions/runs/53242806804)). The production objective Provider registry remains empty, so no live-content objective settlement or Boss support is claimed. P8.3a's detached typed geometry/validity contract remains accepted at `2a2a50ef` (Trusted [#53239830386](https://github.com/tyrael9/core/actions/runs/53239830386), PR-safe [#53239836039](https://github.com/tyrael9/core/actions/runs/53239836039)). P8.3b's pure Inside/Outside/Boundary point-relation evaluator and P8.3c's explicit independent Encounter Map / Group-Raid Map-member epoch domains with bounded shared-clock skew both passed exact-head Trusted-runtime [#53242802221](https://github.com/tyrael9/core/actions/runs/53242802221) and PR-safe [#53242806804](https://github.com/tyrael9/core/actions/runs/53242806804) at `45a68f86`. The Trusted simulator artifact [#18442593879](https://github.com/tyrael9/core/actions/runs/53242802221/artifacts/18442593879) includes `CoreMapLifecycle=1`, final `passed=1 exitCode=0`, aggregate `Runtime PASS` and a passing F62b Warrior Taunt Engine action. P8.3d now source-integrates World-side Provider geometry into an epoch-fenced Group-wide companion frame; exact-head Trusted [#53246295419](https://github.com/tyrael9/core/actions/runs/53246295419) and PR-safe [#53246299662](https://github.com/tyrael9/core/actions/runs/53246299662) passed at cacebcf. Trusted passed the full Core-backed simulator (`CoreMapLifecycle=1`, top-level `passed=1 exitCode=0`, clean GDB/timeout exits, aggregate `Runtime PASS`); inspected artifact [#18444917499](https://github.com/tyrael9/core/actions/runs/53246295419/artifacts/18444917499) includes the F62b Warrior Taunt Engine action PASS. No production spatial Provider is registered, so no live geometry/hazard behavior is claimed; geometry-backed constraints, assignments, movement and GameObject Core interaction remain open.

## 9. Near-term implementation order

The project has two bounded production combat policies, not a complete production combat AI. Continue Engine-first work under the open Architecture Gate; do not return to Legacy strategy refactoring and do not treat the gate as a blanket pause on unrelated, correctly fenced capabilities.

1. **Preserve the accepted Engine/Core boundary.** Keep `PlayerBot.EngineEnabled` default-off and the Engine as the sole decision authority. Continue P0 correctness/safety gates before integrating each capability, P1 observer and Session/Map lifecycle audits in parallel, and P2 mechanical cleanup independently. No Legacy fallback is permitted.
2. **Preserve the P8.2e.3 evidence boundary.** Stable same-frame contributor ordering by actor GUID, SpellRuntimeId and target GUID is accepted at exact head `45a68f86`. Keep the production objective Provider registry empty until a content Provider has source/DBC-verified semantics and end-to-end evidence.
3. **Proceed with P8.3e geometry-backed constraints and spatial assignments.** P8.3d now publishes a detached Group-wide spatial companion frame at the World barrier, with strict Group/membership/Encounter/top-level-epoch binding, exact Map lifetime and source-domain epoch validation, bounded Provider output and retirement. Keep production Providers unregistered until their source semantics are audited. Consume only a current Complete frame to produce generic hard constraints and Group-wide spatial assignments; keep Unknown/Partial fail-closed and preserve the shared Coordinator as the single tactical authority. Express generic spread, stack, avoid, bait, kite, anchor, facing and range objectives. Treat GameObjects, totems and eggs as observable subjects with Group-wide ownership, normal Core interaction actions and authoritative post-action reconciliation. Keep encounter-specific interpretation in Providers; the Coordinator consumes shared player-observable observations and generic objectives/constraints only.
4. **Build P8.4 closed-loop recovery and raid-scale acceptance.** Reconcile objective completion with observed Core effects/results and phase changes; test death/offline, CC, despawn, Group/Map departure, timeout, failed/interrupted actions, constraint activation and reassignment. Preserve deterministic global arbitration and bounded observation/trace/update cost.
5. **Deliver P8.5 source-verified Zul'Gurub vertical slices.** Start with one bounded mechanic only after its reusable observation, geometry/constraint, assignment, Core action, success/failure, recovery and cleanup contracts exist. Mar'li egg interaction remains a useful GameObject proof; Mandokir Watch remains a hard-constraint proof, not a reason to put Boss logic in PartyCoordinator. Do not claim full Boss or instance support from one mechanic fixture.
6. **Continue healer and Core-boundary safety work in parallel.** Keep unknown Heal/proc/effect graphs fail-closed, retain the `m_timer > 0` deferred-cast veto, and do not register Priest healing or any unproven combat action until its complete Core impact/threat/resource/terminal contract is accepted.

No merge, image publication, production deployment or live-realm change is implied by these milestones.
