# PartyBotEngine — current design and implementation plan

## 1. Product goal

Build a dependable five-player PartyBot group for the deployed Vanilla 1.12.1 / client build 5875 server. One human player and a small number of PartyBots should coordinate healing, tanking, damage, crowd control, recovery and instance mechanics. Correctness, predictable resource use and diagnosability take priority over maximizing bot count.

This is an independent decision engine implemented against the pinned vMaNGOS C++14 Core. It is not a rewrite of the Player/session/group runtime, and it is not a per-role migration that lets old and new policies compete.

## 2. Compatibility and operational baseline

- Core baseline: `0e3ff01e76d4758e8a7c3108b2717cc785ed56fa`
- Client/data: Vanilla 1.12.1 / build 5875
- Language: C++14
- Target: Linux ARM64, Oracle A1 (1 OCPU / 6 GB)
- No external inference service or new database schema
- No production image publication, deployment or live-realm modification without explicit approval

The detailed Core API constraints are in `VMANGOS-API-AUDIT.md`; architecture and authority rules are in `ARCHITECTURE.md`; milestone status and evidence are in `ROADMAP.md`.

## 3. Runtime authority

The runtime has three explicit modes:

- **Legacy (default):** the existing PartyBot policy remains active.
- **Shadow:** PartyBotEngine evaluates and records decisions; Legacy remains the executor. Shadow is diagnostic only.
- **NewEngine:** PartyBotEngine is the sole decision authority. It must never fall through to Legacy healing, combat, class rotation, tank/assist, CC, dispel or target-selection policy.

An unimplemented behavior is a deliberate no-op. Production NewEngine registration remains intentionally narrow: `FollowPartyMemberAction`, `StopFollowingAction`, `AutoResurrectSelfAction` and `ResurrectGroupMemberAction` provide movement and resurrection/recovery lifecycle behavior only. Priest healing and all Tank/DPS/class combat policies remain unregistered. F62a validates a real Warrior Defensive Stance/Taunt Core spell lifecycle. F62b adds an unregistered Warrior Taunt Trigger/Action, value-only spell/CC snapshots, threat-budget accounting and final Core preflight; its bounded Core dispatch passed trusted [#47553022522](https://github.com/tyrael9/core/actions/runs/47553022522) and PR-safe [#47553028305](https://github.com/tyrael9/core/actions/runs/47553028305). The later CC integration regression on [368c73e](https://github.com/tyrael9/core/commit/368c73ec333e90bb40c7aead0bfbcb3fb4dd1d61) also passed trusted [#47561515300](https://github.com/tyrael9/core/actions/runs/47561515300) and PR-safe [#47561522556](https://github.com/tyrael9/core/actions/runs/47561522556). F62c adds a candidate-only Shadow diagnostic and a Core-backed fixture for read-only dispatch plus stale-snapshot live-range rejection; it does not execute or register Taunt. F63a's Warrior Last Stand self-health Aura Trigger/Action passed corrected trusted Core runtime [#47595840835](https://github.com/tyrael9/core/actions/runs/47595840835); the fixture validates the value-only snapshot, strict CoreAction live preflight, no-threat classification and actual Aura/health effect. F63a remains deliberately unregistered in production. F66b's 592-row damage-profile inventory and F66c's real Player Smite cast are accepted at their named diagnostic scopes by Trusted [#47791086492](https://github.com/tyrael9/core/actions/runs/47791086492), artifact [#16048070286](https://github.com/tyrael9/core/actions/runs/47791086492/artifacts/16048070286). F66d passed in that run but failed to reproduce reflected caster damage in Trusted [#47887351016](https://github.com/tyrael9/core/actions/runs/47887351016); F66e was not reached. F66e adds a test-only real Smite hit/crit and direct-versus-flat ThreatManager parity fixture on code head [9e6e27f](https://github.com/tyrael9/core/commit/9e6e27f487158a59b6ac098355a2e7ec070c94b4); PR-safe [#47887368890](https://github.com/tyrael9/core/actions/runs/47887368890) passed public tests and ARM64 / Vanilla 5875 build, with private runtime skipped by policy; Trusted [#47887351016](https://github.com/tyrael9/core/actions/runs/47887351016) passed build/harness/preflight but failed in simulator: F66d did not damage the caster on the repeat run and F66e was not reached; Test-map also reported `playerHeal=0`. No DPS damage Action, impact reservation or Tank/DPS/Healer combat strategy is production-registered. These are bounded fixtures/diagnostics, not a complete combat AI. NewEngine is not yet a playable combat AI.

## 4. Decision and execution pipeline

1. Build or reuse a value-only snapshot for the current Group/map/instance.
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

`PartyBotAI` remains the Core lifecycle/map-thread host. `PartyCoordinatorRegistry` shares one coordinator among same-Group/map/instance bots; each bot owns its engine, strategy composition and pending decision work. Snapshots retain only GUIDs and scalar values. No Core `Player`, `Unit`, `Spell` or `Aura` pointer may outlive the map-thread build/execute call.

Same-map coordinator mutation stays on its owning Map update context. Cross-map transitions close/release the old shard on the source Map thread and reacquire a destination shard after insertion. Resolve GUIDs again immediately before execution. No database, network or inference work is allowed on map threads.

Owner reconnect and bot lifetime persistence remain host responsibilities. Their lifecycle tests must stay intact as engine behavior expands.

## 6. Strategy composition

One decision queue composes state, generic safety, class, role, party and encounter strategies. Roles are policy context, not separate executors. A Priest Healer should eventually arbitrate generic, Priest, healer, party and encounter actions in the same queue.

## 7. Validation and rollout

Pure C++14 tests cover deterministic policy and state-machine contracts. The dedicated PartyBot workflow validates pure tests, the read-only report collector, Configure, full Linux ARM64 / Vanilla 5875 Server+Realm compilation and simulator-harness syntax. Trusted push runs additionally execute the fixture-backed Core simulator when its data secrets are available; PR runs intentionally skip the secret-backed runtime.

A CI pass is not an in-game test. A simulator pass proves only its asserted Core fixtures, not overall gameplay quality. Legacy remains the default while NewEngine policies are incomplete. Every production policy requires Core accepted/rejected/terminal, stale-snapshot, resource, threat, cleanup and no-Legacy-fallback coverage.

No merge, image publication, deployment or realm-side change is authorised by CI alone.

## 8. Current implementation position (2026-12-07)

Phase 5 death/recovery and generic movement foundations are closed with trusted Core runtime evidence. The first production NewEngine behavior remains narrow Group-leader Follow plus StopFollowing; Legacy is still the default and the other combat policies remain development work.

Phase 6 remains a Priest-first healer safety slice, not a production healer. Current test-only evidence includes target/rank selection, Heal reservations, direct heals/HoTs/absorbs, bounded timeline, ordered damage/heal cases, named helpful-proc and target-trigger paths, bounded nested-child protection, and direct-heal threat deltas for one successful target's hostile-reference set. F55a–F55f prove only their named impact/threat gates. F56a/F56b cover typed fail-closed effect risks and shared Core AuraProc result/charge semantics. F56c exercises synthetic Core AuraScript proc dispatch/DealHeal/triggered child healing. F56d passed trusted runtime for the real Lesser Heal SpellScript factory/init/callback/veto path. F56e adds one Flash of Light rank-1 SCRIPT_EFFECT to child 19993 healing and per-hostile threat fixture. Its corrected trusted run passed on #2484 with effective heal 70, two exact 17.500 healer-threat deltas, unchanged recipient threat entries, all child callback parity and ScriptMgr restoration assertions passing. Natural Player proc generation remains a separate next H3 gate. F56c remains synthetic and does not prove natural Player proc generation.

Still blocked from production:
- `PriestDirectHealAction` whole-action threat remains Unknown; no Priest Healing Strategy is registered.
- F56d closes only the tested Lesser Heal SpellScript path; F56e tests only Flash of Light rank 1 and child 19993, while other ScriptEffect/child paths stay fail-closed.
- Core cast-time acceptance/rejection and complete Succeeded/Failed/Interrupted HealReservation, mana, GCD and cooldown lifecycle are not yet validated. Keep the current `m_timer > 0` deferred-cast veto.
- Druid, Shaman, Paladin, Warrior, Mage, Warlock, Hunter and Rogue production strategies remain unimplemented.
- Party-wide target/threat/CC/interrupt/dispel policy and dungeon/raid encounter strategies remain future phases.

## 9. Near-term implementation order

The project has a complete decision-engine foundation, but not a production combat AI. Priorities are sequenced by the evidence needed to safely execute real actions:

1. **Stabilize the current F66 gate:** diagnose why the accepted F66d reflected Smite case did not reproduce caster damage in Trusted [#47887351016](https://github.com/tyrael9/core/actions/runs/47887351016); record the Core reflect result/miss/mitigation path and make the fixture deterministic. Independently diagnose the same run's Test-map `playerHeal=0` / `CoreMapLifecycle=0` regression.
2. **Run F66e:** once the F66d prerequisite is stable, execute the real non-reflected Smite impact/threat-parity fixture and validate its direct-damage plus flat SpellThreatEntry reconciliation. Keep it diagnostic-only.
3. **Close Phase 6 H3:** continue natural Player proc-generation, supported effect/child graph closure, exact successful-recipient threat deltas, live target/threat revalidation for any timed cast, and reservation/resource success/failure/interruption/timeout/teardown closure. Preserve the deferred-cast veto until every boundary is proven.
4. **Build a minimal production role vertical slice:** implement one bounded class/role action only after its whole-action impact, threat, resource, GCD/cooldown, CC and terminal reservation contracts are closed. No simulator-only action is promoted automatically.
5. **Complete cross-role coordination:** exclusive CC/interrupt/dispel assignment, integrate Phase 6 HealReservations, then prove Tank + Healer + DPS ownership and final Core state in a five-Player fixture.
6. **Expand encounter coverage:** after generic role loops are sustained and safe, add Vanilla dungeon/raid encounter strategies and progression-specific mechanics.

The current NewEngine production boundary remains four generic movement/recovery actions. Tank, Healer and DPS combat remain unregistered. No merge, image publication, production deployment or live-realm change is implied by these milestones.

No merge, image publication, production deployment or live-realm change is implied by these milestones.