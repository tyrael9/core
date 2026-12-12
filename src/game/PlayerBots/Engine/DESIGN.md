# PartyBotEngine — current design and implementation plan

## 1. Product goal

Build a dependable Group/Raid-wide PartyBotEngine for the deployed Vanilla 1.12.1 / client build 5875 server. The same architecture must coordinate a five-member party, a 20-player raid and a 40-player raid as one complete Group. Human Players and Bots participate in one global tactical model for healing, tanking, damage, crowd control, recovery and encounter mechanics. Correctness, predictable resource use and diagnosability take priority over maximizing Bot count.

This is an independent decision engine implemented against the pinned vMaNGOS C++14 Core. It is not a rewrite of the Player/session/group runtime, and it is not a per-role migration that lets old and new policies compete.

## 2. Compatibility and operational baseline

- Core baseline: `0e3ff01e76d4758e8a7c3108b2717cc785ed56fa`
- Client/data: Vanilla 1.12.1 / build 5875
- Language: C++14
- Target: Linux ARM64, Oracle A1 (1 OCPU / 6 GB)
- No external inference service or new database schema
- No production image publication, deployment or live-realm modification without explicit approval

The detailed Core API constraints are in `VMANGOS-API-AUDIT.md`; architecture and authority rules are in `ARCHITECTURE.md` and `GROUP-RAID-CONTRACT.md`; encounter capabilities are in `ENCOUNTER-ARCHITECTURE.md`; milestone status and evidence are in `ROADMAP.md`.

## 3. Runtime authority

The runtime has three explicit modes:

- **Legacy (default):** the existing PartyBot policy remains active.
- **Shadow:** PartyBotEngine evaluates and records decisions; Legacy remains the executor. Shadow is diagnostic only.
- **NewEngine:** PartyBotEngine is the sole decision authority. It must never fall through to Legacy healing, combat, class rotation, tank/assist, CC, dispel or target-selection policy.

An unimplemented behavior is a deliberate no-op. Production NewEngine registration remains intentionally narrow: `FollowPartyMemberAction`, `StopFollowingAction`, `AutoResurrectSelfAction` and `ResurrectGroupMemberAction` provide movement and resurrection/recovery lifecycle behavior only. Priest healing and all Tank/DPS/class combat policies remain unregistered. F62a validates a real Warrior Defensive Stance/Taunt Core spell lifecycle. F62b adds an unregistered Warrior Taunt Trigger/Action, value-only spell/CC snapshots, threat-budget accounting and final Core preflight; its bounded Core dispatch passed trusted [#47553022522](https://github.com/tyrael9/core/actions/runs/47553022522) and PR-safe [#47553028305](https://github.com/tyrael9/core/actions/runs/47553028305). The later CC integration regression on [368c73e](https://github.com/tyrael9/core/commit/368c73ec333e90bb40c7aead0bfbcb3fb4dd1d61) also passed trusted [#47561515300](https://github.com/tyrael9/core/actions/runs/47561515300) and PR-safe [#47561522556](https://github.com/tyrael9/core/actions/runs/47561522556). F62c adds a candidate-only Shadow diagnostic and a Core-backed fixture for read-only dispatch plus stale-snapshot live-range rejection; it does not execute or register Taunt. F63a's Warrior Last Stand self-health Aura Trigger/Action passed corrected trusted Core runtime [#47595840835](https://github.com/tyrael9/core/actions/runs/47595840835); the fixture validates the value-only snapshot, strict CoreAction live preflight, no-threat classification and actual Aura/health effect. F63a remains deliberately unregistered in production. F66b's 592-row damage-profile inventory and F66c's real Player Smite cast are accepted at their named diagnostic scopes by Trusted [#47791086492](https://github.com/tyrael9/core/actions/runs/47791086492), artifact [#16048070286](https://github.com/tyrael9/core/actions/runs/47791086492/artifacts/16048070286). F66d's latest TargetInfo in Trusted [#47892760904](https://github.com/tyrael9/core/actions/runs/47892760904) proves `SPELL_MISS_REFLECT` / `SPELL_MISS_NONE`; the processed-state sample was not observed, and the previous 4% caster-resist explanation was incorrect. [0c6ddf1](https://github.com/tyrael9/core/commit/0c6ddf1d82beb43d351faed4bb6d241106c2e06f) gates the actual static reflectability bit, isolates a Passive hostile and proves caster HP loss without unrelated melee. F66c/d/e run in a dedicated Smite Damage fixture; Trusted confirmed the previous `playerHeal=0` was a test-boundary error and now reports `playerHeal=1`. F66e still needs successful runtime; no DPS damage Action, impact reservation or Tank/DPS/Healer combat strategy is production-registered. These remain bounded fixtures/diagnostics, not a complete combat AI. NewEngine is not yet a playable combat AI.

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

A CI pass is not an in-game test. A simulator pass proves only its asserted Core fixtures, not overall gameplay quality. Legacy remains the default while NewEngine policies are incomplete. Every production policy requires Core accepted/rejected/terminal, stale-snapshot, resource, threat, cleanup and no-Legacy-fallback coverage.

No merge, image publication, deployment or realm-side change is authorised by CI alone.

## 8. Current implementation position (2026-12-08)

Phase 5 death/recovery and generic movement foundations are closed with trusted Core runtime evidence. The first production NewEngine behavior remains narrow Group-leader Follow plus StopFollowing; Legacy is still the default and the other combat policies remain development work.

Phase 6 remains a Priest-first healer safety slice, not a production healer. Current test-only evidence includes target/rank selection, Heal reservations, direct heals/HoTs/absorbs, bounded timeline, ordered damage/heal cases, named helpful-proc and target-trigger paths, bounded nested-child protection, and direct-heal threat deltas for one successful target's hostile-reference set. F55a–F55f prove only their named impact/threat gates. F56a/F56b cover typed fail-closed effect risks and shared Core AuraProc result/charge semantics. F56c exercises synthetic Core AuraScript proc dispatch/DealHeal/triggered child healing. F56d passed trusted runtime for the real Lesser Heal SpellScript factory/init/callback/veto path. F56e adds one Flash of Light rank-1 SCRIPT_EFFECT to child 19993 healing and per-hostile threat fixture. Its corrected trusted run passed on #2484 with effective heal 70, two exact 17.500 healer-threat deltas, unchanged recipient threat entries, all child callback parity and ScriptMgr restoration assertions passing. Natural Player proc generation remains a separate next H3 gate. F56c remains synthetic and does not prove natural Player proc generation.

Still blocked from production:
- `PriestDirectHealAction` whole-action threat remains Unknown; no Priest Healing Strategy is registered.
- F56d closes only the tested Lesser Heal SpellScript path; F56e tests only Flash of Light rank 1 and child 19993, while other ScriptEffect/child paths stay fail-closed.
- Core cast-time acceptance/rejection and complete Succeeded/Failed/Interrupted HealReservation, mana, GCD and cooldown lifecycle are not yet validated. Keep the current `m_timer > 0` deferred-cast veto.
- Druid, Shaman, Paladin, Warrior, Mage, Warlock, Hunter and Rogue production strategies remain unimplemented.
- Phase 2b now publishes the full static Group MemberSlot roster into PartySnapshot as immutable values, with Group lifetime identity; the five-Player live snapshot remains map-local. Map-owned dynamic-state partitions, binding-generation lifecycle, Group-wide reduction, one cross-subgroup assignment authority and assignment-bound Bot execution remain unimplemented. Implement Phase 2c of GROUP-RAID-CONTRACT.md before expanding CC/interrupt/dispel/heal ownership or encounter mechanics.

## 9. Near-term implementation order

The project has a mature decision-engine foundation but not a production combat AI. The next stage is intentionally ordered around establishing the global tactical domain before adding more action execution:

1. **Phase 2c — Map-local live observations:** publish bounded value snapshots on the owning Map thread, with Group/membership/binding identity, timestamps, and explicit per-field completeness.
2. **Phase 3 — Group-wide reducer:** reconcile all Map partitions into one Group/Raid context; reject stale generations and retain Unknown/Partial when a partition is missing.
3. **Phase 4 — one global Assignment authority:** arbitrate shared target/add, role, healing, CC/interrupt/dispel and mechanic ownership across the complete Group. Use typed identity/generations, deterministic conflict resolution, idempotent renewal and stale-terminal-safe transfer/cleanup; include observed human Main Tank/contributions.
4. **Phase 5 — addressed execution:** each Bot executes only work addressed to it and revalidates the exact assignment generation and live Core preconditions on its owning Map thread. Five-member scenes remain regression; add 20-/40-member mixed human/Bot fixtures.
5. **Only after the global contract is accepted**, migrate HealReservation and target/control lease primitives behind the shared authority, then add more interrupt/dispel/CC execution, mechanic constraints, spatial tactics, GameObject interaction and encounter-specific strategies such as Zul'Gurub.


The current NewEngine production boundary remains four generic movement/recovery actions. Tank, Healer and DPS combat remain unregistered. No merge, image publication, production deployment or live-realm change is implied by these milestones.

No merge, image publication, production deployment or live-realm change is implied by these milestones.