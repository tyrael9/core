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

The detailed Core API constraints are in `VMANGOS-API-AUDIT.md`; architecture and authority rules are in `ARCHITECTURE.md`; milestone status and evidence are in `ROADMAP.md`.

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

## 8. Current implementation position (2026-12-07)

Phase 5 death/recovery and generic movement foundations are closed with trusted Core runtime evidence. The first production NewEngine behavior remains narrow Group-leader Follow plus StopFollowing; Legacy is still the default and the other combat policies remain development work.

Phase 6 remains a Priest-first healer safety slice, not a production healer. Current test-only evidence includes target/rank selection, Heal reservations, direct heals/HoTs/absorbs, bounded timeline, ordered damage/heal cases, named helpful-proc and target-trigger paths, bounded nested-child protection, and direct-heal threat deltas for one successful target's hostile-reference set. F55a–F55f prove only their named impact/threat gates. F56a/F56b cover typed fail-closed effect risks and shared Core AuraProc result/charge semantics. F56c exercises synthetic Core AuraScript proc dispatch/DealHeal/triggered child healing. F56d passed trusted runtime for the real Lesser Heal SpellScript factory/init/callback/veto path. F56e adds one Flash of Light rank-1 SCRIPT_EFFECT to child 19993 healing and per-hostile threat fixture. Its corrected trusted run passed on #2484 with effective heal 70, two exact 17.500 healer-threat deltas, unchanged recipient threat entries, all child callback parity and ScriptMgr restoration assertions passing. Natural Player proc generation remains a separate next H3 gate. F56c remains synthetic and does not prove natural Player proc generation.

Still blocked from production:
- `PriestDirectHealAction` whole-action threat remains Unknown; no Priest Healing Strategy is registered.
- F56d closes only the tested Lesser Heal SpellScript path; F56e tests only Flash of Light rank 1 and child 19993, while other ScriptEffect/child paths stay fail-closed.
- Core cast-time acceptance/rejection and complete Succeeded/Failed/Interrupted HealReservation, mana, GCD and cooldown lifecycle are not yet validated. Keep the current `m_timer > 0` deferred-cast veto.
- Druid, Shaman, Paladin, Warrior, Mage, Warlock, Hunter and Rogue production strategies remain unimplemented.
- Raid-wide target/threat/CC/interrupt/dispel/mechanic policy and dungeon/raid encounter strategies remain future phases; the current five-Player snapshot fixtures do not establish raid-wide behavior.

## 9. Near-term implementation order

The project has a complete decision-engine foundation, but not a production combat AI. Priorities are sequenced by the evidence needed to safely execute real actions:

1. **Stabilize the current F66 gate:** Trusted [#47892760904](https://github.com/tyrael9/core/actions/runs/47892760904) proved Core `miss=11 / reflectResult=0`, while the runner's unobserved `processed` sample prevented acceptance. Require static `SPELL_INTERNAL_REFLECTABLE`, make the test hostile Passive to exclude melee contamination, and rerun via Trusted [#47895228459](https://github.com/tyrael9/core/actions/runs/47895228459). Keep the independent Test-map fields `playerHeal=1` and `smiteDamage=1`.
2. **Run F66e:** after passive-target F66d passes, execute the isolated non-reflected Smite impact and reconcile direct-damage plus eligible flat SpellThreatEntry threat. Keep it diagnostic-only.
3. **Close Phase 6 H3:** continue natural Player proc-generation, supported effect/child graph closure, exact successful-recipient threat deltas, live target/threat revalidation for any timed cast, and reservation/resource success/failure/interruption/timeout/teardown closure. Preserve the deferred-cast veto until every boundary is proven.
4. **Build a minimal production role vertical slice:** implement one bounded class/role action only after its whole-action impact, threat, resource, GCD/cooldown, CC and terminal reservation contracts are closed. No simulator-only action is promoted automatically.
5. **Complete Group/Raid-wide cross-role coordination:** exclusive CC/interrupt/dispel and mechanic assignment, integrate Phase 6 HealReservations, and ensure one global owner across all subgroups. Keep the five-Player fixture as the baseline regression, then add 20- and 40-member mixed human/Bot fixtures using the same decision semantics.
6. **Establish the encounter mechanic contract before boss work:** implement or prove raid-wide observation, assignment/lease transfer, hard action constraints, spatial tactics, GameObject interaction and trace semantics. Then add Vanilla dungeon/raid encounters against the pinned scripts/DBC/Core. See [ENCOUNTER-ARCHITECTURE.md](ENCOUNTER-ARCHITECTURE.md).

The current NewEngine production boundary remains four generic movement/recovery actions. Tank, Healer and DPS combat remain unregistered. No merge, image publication, production deployment or live-realm change is implied by these milestones.

No merge, image publication, production deployment or live-realm change is implied by these milestones.