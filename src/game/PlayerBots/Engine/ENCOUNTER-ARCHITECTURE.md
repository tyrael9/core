# Raid-wide encounter and mechanic architecture

Status: target architecture and downstream capability contract, refreshed 2026-12-10 PT. This is the Phase 8 consumer of the master roadmap; the Group/Raid foundation it consumes is Phase 7C. The Group/Raid track-local Phase 1–5 labels map to 7C.1–7C.5 (1 identity/contract; 2a–c roster and Map observations; 3 reduction; 4 global assignment; 5a–c addressed execution and Core result correlation). Earlier Foundation Phases 0–5 remain a separate retained Engine/Core substrate. Phase 2c Map-owned collection/partition lifecycle is Trusted-runtime accepted for mixed 20/40-member Groups across four Raid Maps [#48428086661](https://github.com/tyrael9/core/actions/runs/48428086661); Phase 3 Group/Raid reduction and Map-local PartySnapshot/DecisionContext consumption is accepted [#48442867758](https://github.com/tyrael9/core/actions/runs/48442867758). Phase 4 producer/global arbitration is accepted at the narrow observed-victim AddOwnership boundary [#48464390376](https://github.com/tyrael9/core/actions/runs/48464390376), and Phase 5a exact-owner receipt/preflight/InFlight is accepted at bounded scope [#48473308672](https://github.com/tyrael9/core/actions/runs/48473308672). Phase 5b renewal/Core terminals/replay, stale old-binding fencing and targeted expiry/replay/reacquisition have bounded Trusted evidence [#48496188350](https://github.com/tyrael9/core/actions/runs/48496188350), [#48497993902](https://github.com/tyrael9/core/actions/runs/48497993902), [#48506432984](https://github.com/tyrael9/core/actions/runs/48506432984).

The earlier combined Trusted and PR-safe attempts [#48601509521](https://github.com/tyrael9/core/actions/runs/48601509521) and [#48601516705](https://github.com/tyrael9/core/actions/runs/48601516705) both stopped at the ARM64 server build, before simulator execution, because the fixture accessed the removed direct member `AuthorizedAssignment.ownerGuid`. Commit [e4d3f8f](https://github.com/tyrael9/core/commit/e4d3f8f6a7a47f5f90a54afc486d882d01aab6f4) corrected the access to `lifecycle.ownerGuid`. The corrected baseline [082be175](https://github.com/tyrael9/core/commit/082be175c47a5d01aefb3a978fd15c2d1fed38a7) passed PR-safe run [#48604670438](https://github.com/tyrael9/core/actions/runs/48604670438): pure tests, report collector, Configure, full ARM64/5875 build and harness syntax passed; simulator runtime and secret preflight were skipped because this was a PR event. Generic CI Build [#48604670600](https://github.com/tyrael9/core/actions/runs/48604670600) was skipped by path classification, not failed.

The current owner pre-Start Reject and InFlight Group membership 40→39→40 retirement/rejoin fixture are implemented, but require a current-head Trusted runtime PASS. This change adds `TestRaidScaleOwnerLifecycleAt5_20_40`: mixed Human/Bot rosters at 5, 20 and 40 members; four Map partitions for 20/40; one complete candidate batch and one shared authority; exact-owner pending receipt, InFlight polling, Succeeded terminal and exact replay for every eligible Bot. It also checks that one Bot cannot read another Bot's row while both retain their own work. This is pure producer/authority coverage, not a Core-backed 5/20/40 PartyBotAI runtime acceptance. Owner-side 5/20/40 live Core runtime scale and production raid-wide combat policy remain open; no Zul'Gurub boss support is claimed. GROUP-RAID-CONTRACT.md defines the staged boundaries.

## 1. Architectural decision

PartyBotEngine reasons over one complete WoW Core Group as one tactical system. A five-member party, a 20-player raid and a 40-player raid are the same model with different roster cardinality. There is no separate five-player AI, no collection of independent five-player coordinators, and no subgroup-level encounter planner.

One raid-wide coordination authority owns the shared tactical picture and global assignments. Each Bot retains its own Strategy Composition, Action Queue and map-thread executor, but it acts on work selected against the whole Group context. Human Players are first-class observed participants: their roles, targets, casts, auras, positions, threat and mechanic contributions must be considered so Bots do not duplicate an action already being performed by a human.

The current names `PartyBotEngine`, `PartySnapshot` and `PartyCoordinator` may remain for source compatibility. Their intended semantics are the complete Core Group/Raid, not one subgroup. Subgroup IDs are metadata and may affect an actual game rule (for example, a party-limited spell); they are never an AI coordination boundary.

## 2. Group/Raid context and membership

The raid context is identified by the Core Group identity plus a membership/generation identity. It includes every Group member, whether human or Bot, and records at least:

- GUID, subgroup metadata, class, level, and role assignment with an explicit known/unknown state;
- online/in-world/alive/combat state, health and power, current map/instance, position and movement facts;
- current target/victim, cast/channel state, relevant auras/control states and current threat relationships;
- current Main Tank and any globally assigned Tank, healer, support or encounter responsibility;
- availability and freshness/completeness for every observed field.

The set currently participating in a particular encounter is a derived subset of the full roster. A member outside the encounter map/instance, offline, dead, disconnected, crowd-controlled or otherwise ineligible remains represented in the Group context but cannot be silently treated as an available mechanic actor. A member becoming unavailable invalidates or transfers affected assignments using fresh evidence.

A Main Tank may be a human. Human actions are not controlled by the Bot engine, but observable target changes, casts, auras, movement, threat and mechanic outcomes must be reflected in the same global state. The coordinator must not assign a Bot to duplicate a human's already-observed responsibility.

## 3. Raid-wide observation contract

The architecture separates the Group roster from the active encounter observation. Both are immutable, value-only data; Core pointers never cross map-thread boundaries.

A complete `RaidObservation` / `EncounterObservation` contract must represent:

- encounter identity, instance identity, active/inactive state, phase and phase-transition evidence;
- boss and add GUID/entry, health/life state, current victim, threat references and relevant target switches;
- spell casts, channels, cast start/finish/cancellation, spell IDs, cooldown/timer facts when observable;
- auras/debuffs/control effects on bosses, adds, Bots and human Players, including caster/target identity and validity;
- spawned adds, despawn/death, summon relationships and add-to-player target relationships;
- GameObject identity, type, position, state and interaction availability;
- ground/area hazards, safe zones and mechanic markers represented with geometry and time validity;
- encounter-wide counters/state that affect later phases (for example, which High Priest encounter events have occurred);
- observation source, sample epoch/time, completeness and confidence/validity.

Unknown is a first-class value. If a script is incomplete, the Core does not expose a fact, or the observation is stale/incomplete, policy must not infer that the mechanic is absent or that a target/actor is safe. Validate every field against this pinned Vanilla 1.12.1 / vMaNGOS build and its DBC/Core behavior; do not import WotLK/SoD assumptions.

## 4. Mechanic definition and assignment contract

Encounter-specific code should describe mechanics as data/policy inputs to the same engine, not as a separate BossAI or a class-rotation exception. A mechanic definition needs:

1. **Identity and activation:** stable mechanic ID, encounter ID, phase/activation predicate, start time, expected window, deadline or recurrence.
2. **Subjects and actors:** boss/add/GameObject/area GUID or identity; affected target(s); globally eligible actor set and required role/class/ability constraints.
3. **Objective:** explicit success condition and the observation that proves completion.
4. **Assignment:** required actor count, priority, exclusivity/capacity, assigned owner GUID(s), target GUID(s), generation, lease/expiry and transfer policy.
5. **Action contract:** required or prohibited action families, prerequisite, live preflight and terminal result needed to complete the assignment.
6. **Spatial contract:** safe/unsafe region, range, facing, spread/stack/kite/anchor/path requirement and duration, where applicable.
7. **Failure/recovery:** stale or missing observation, actor death/disconnect/CC/map departure, target death/despawn, timeout, failed action, phase change and deterministic reassignment/cleanup.

Assignments are owned globally across the complete Group. Tank target leases, add ownership, CC, interrupt, dispel, healing, defensive cooldown, mechanic soaking, object interaction and positional responsibilities must share one conflict/availability model. Splitting the roster into independent subgroups and later trying to reconcile duplicate assignments is not an acceptable design.

A mechanic assignment may be owned by a Bot or may be satisfied by an observed human contribution. The engine must distinguish an explicit Bot assignment from an observed human action; it must never assume a human accepted an instruction merely because that human is in the roster. When a human visibly handles a mechanic, the shared objective can be marked in progress or satisfied only from authoritative observation.

## 5. Hard constraints and action suppression

Mechanic constraints are hard eligibility rules, not priority multipliers. They are scoped to an actor, target, role set or the whole Group and remain active for an explicit time/phase/window. They take precedence over class/role preferences, relevance scores, threat optimization and ordinary ActionQueue ordering.

The vocabulary must be extensible and typed. Initial constraint kinds include:

- `NoMove`, `NoAttack`, `NoCast`, `NoDispel`, `NoInteract` and target-specific `NoTarget`;
- `MustMaintainAura` / `MustNotRemoveAura`;
- `StayInside`, `StayOutside`, `SpreadFrom`, `StackAt`, `Face` and `KeepRange`;
- action/target exclusions and required actions during a bounded window.

When a new constraint activates, it must suppress incompatible new candidates and revalidate already-selected or pending actions. Where the Core adapter supports safe cancellation, it cancels the incompatible movement/cast/attack; otherwise it prevents dispatch and records that the in-flight action could not be safely cancelled. Constraints are released only on the matching mechanic transition, expiry or authoritative completion, not because an unrelated Bot tick ended.

Examples: Mandokir's Watch behavior requires actor-specific action restrictions during the watched window; Jin'do's Delusions state may be required to make Shades valid targets and must not be blindly dispelled; a boss/add aura or CC state may veto Tank/DPS selection even when damage priority is high.

## 6. Spatial tactics and world interaction

Spatial tactics are expressed independently of class rotations and applied against the complete Group. The observation/constraint model must support at least point/radius, circle, cone, line and bounded area/region geometry, plus temporal validity. Policies can then express spread, stack, avoid, bait, kite, hold an anchor, face/turn, maintain distance and choose a safe path.

A spatial decision must identify whose position matters, the reference object/target, the safe/unsafe region, the start/end window and the completion condition. Missing coordinates, hazard geometry or path validity remain Unknown; the Bot must not invent a safe landing point.

World interaction is a first-class action family. The engine must observe GameObject state and availability, globally assign one eligible actor when interaction is exclusive, execute through an audited Core adapter, and reconcile the resulting state/trigger. This covers egg/nest/object interactions that spawn adds or advance an encounter; it is not limited to spells and Creature targets.

## 7. Zul'Gurub source-driven capability map

The following mappings are derived from the vMaNGOS scripts under `src/scripts/eastern_kingdoms/stranglethorn_vale/zulgurub/`. They describe the generic architecture needed to express the observed behavior; they are not claims that the Bot engine already implements these fights.

| Encounter / script | Source-observed mechanic pattern | Required generic capability |
|---|---|---|
| High Priestess Jeklik (`boss_jeklik.cpp`) | Phase transition; Bat adds; Bat Rider liquid-fire bomb/ground effect; healing, Mind Flay and threat reset behavior | Phase-aware encounter state; global add ownership; target protection/interrupt/dispel policy; timed spatial hazard observation and avoidance; threat reconciliation |
| High Priest Venoxis (`boss_venoxis.cpp`) | Cobra adds; Renew; snake-form phase; poison cloud; parasitic effect/add; threat reset | Add assignment; aura-aware dispel/interrupt eligibility; debuff target tracking; phase transition; area hazard and add lifecycle |
| High Priestess Mar'li (`boss_marli.cpp`) | Egg GameObjects summon spiders; Web changes the target/threat situation and boss charge follows a new target | GameObject observation/use; exclusive interaction assignment; spawned-add ownership; web-target state; live target/threat re-evaluation |
| Bloodlord Mandokir (`boss_mandokir.cpp`) | Watch state punishes prohibited player activity with Decapitate; Charge/Fear and Ohgan/Spirit lifecycle | Actor-scoped hard action constraints; threat/movement/cast observation; timed release; add and resurrection/lifecycle coordination |
| High Priest Thekal encounter (`instance_zulgurub.cpp`, `zulgurub.h`) | Tiger boss trio GUID/state and resurrection eligibility are coordinated by instance logic | Encounter-wide multi-actor state; instance-script observation; resurrection/interrupt assignment; phase and teardown lifecycle |
| High Priestess Arlokk (`boss_arlokk.cpp`) | Marked player attracts Panther pressure; vanish and Panther-form transitions change target/attack context | Mark-aura tracking; raid-wide protection assignment for the marked member; add target ownership; phase/stealth target reacquisition |
| Jin'do the Hexxer (`boss_jindo.cpp`) | Healing Ward and Brain Wash Totem; Hex/Delusions; Shades are only validly attacked by players carrying the required Delusions aura | GameObject/totem target priority; aura-dependent target eligibility; explicit aura-preservation/no-dispel constraint; CC/dispels and Shade assignment |
| Hakkar (`boss_hakkar.cpp`) | Blood Siphon, Corrupted Blood, Cause Insanity, Berserk; surviving High Priest state selects Hakkar Aspects | Full-Group debuff/position model; encounter-wide phase/aspect state; High Priest progression state; timed response and aura/target policy |
| Gahz'ranka (`boss_gahzranka.cpp`) | Frost Breath, Massive Geyser and Slam; spell actions alter threat. The source contains an explicit incomplete-mechanic note for Massive Geyser | Cast/timer observation; spatial response; threat reset/reacquisition; explicit Unknown/unsupported behavior for effects not actually implemented by the pinned Core script |
| Renataki (`boss_renataki.cpp`) | Vanish, Ambush and threat reduction | Global target continuity/reacquisition; defensive assignment; threat and boss-state observation |

Source coverage is not uniform. The ZG directory also contains shared trash/instance logic, while some optional/rotating encounter scripts are absent or incomplete in this tree. An absent script is not proof that a mechanic does not exist; inspect the pinned Core, DBC and any generic spell/instance implementation before declaring support. In particular, never treat a script comment or an external guide as proof that the deployed build executes a mechanic.

## 8. Scaling, topology and acceptance

Five, 20 and 40 members use the same observation, assignment and arbitration semantics. Only collection cost, memory bounds, trace volume and scheduling pressure scale with cardinality. Subgroups may be consulted only where the actual Core/game mechanic is subgroup-limited; they never own separate target, role, mechanic or reservation state.

The current same-map five-Player fixtures are valuable regression samples, not the architectural scope. Raid-wide acceptance requires:

- a complete roster snapshot with mixed human/Bot members and subgroup metadata at 5, 20 and 40 members;
- global uniqueness/conflict tests for Tank/add ownership, healing, CC, interrupt, dispel and mechanic assignments across subgroup boundaries;
- observed human Main Tank and human mechanic contributions preventing duplicate Bot work;
- reassignment/cleanup on death, disconnect, CC, target despawn, Group removal, map/instance departure, phase change and lease expiry;
- hard-constraint tests proving incompatible pending actions are denied or safely cancelled;
- spatial/hazard and GameObject interaction fixtures with authoritative Core outcomes;
- deterministic results independent of subgroup ordering and stable behavior when roster size changes;
- bounded update cost, allocations, snapshots and trace output at the 40-member limit.

A five-member simulator pass proves only the five-member fixture. It does not prove 20/40 roster support, Raid-wide global assignment or live gameplay quality. Manual test-realm participation is not required; the simulator remains the intended acceptance mechanism.

## 9. Implementation boundary

This is a target architecture decision, not a claim that a complete production raid-wide combat policy is already available. Current source has authoritative Group roster publication, owning-Map live member collectors, value-only Map partition storage, Trusted-accepted Phase 3 reduction/consumption, Phase 4 World-thread Group-wide candidate production/one-batch arbitration, and Phase 5a exact-owner Bot receipt/preflight/InFlight at documented boundaries. Phase 5b bounded Trusted evidence covers renewal/Core terminals/duplicate replay, stale old-binding rejection after same-GUID rebind and target-only expiry/replay/reacquisition with Phase 4 transfer cancellation preserved [#48496188350](https://github.com/tyrael9/core/actions/runs/48496188350), [#48497993902](https://github.com/tyrael9/core/actions/runs/48497993902), [#48506432984](https://github.com/tyrael9/core/actions/runs/48506432984). Real owner pre-Start Reject and InFlight Group membership 40→39→40 retirement/rejoin fixtures await the current-head Trusted runtime result; the prior compile failure was fixed by [e4d3f8f](https://github.com/tyrael9/core/commit/e4d3f8f6a7a47f5f90a54afc486d882d01aab6f4). Pure Human/Bot 5/20/40 owner lifecycle tests passed the PR-safe and Trusted pure-test gates; live Core owner-side 5/20/40 scale and production raid-wide combat policy remain open. `Failed` is deferred until Core action/result correlation exists; no Zul'Gurub boss support is claimed. PartyCoordinatorRegistry remains keyed by (groupId,mapId,instanceId) and is only a local observation/execution partition; it must not be widened or mistaken for the global authority.

Map-local Core actions continue to execute on the owning map thread. The global coordinator stores only GUIDs and scalar/value state; the actor and target are resolved and checked against the current Map immediately before side effects. No cross-map Core pointer, synchronous SQL, network or inference work is allowed on the AI update path.

## 10. Required trace

The encounter trace must expose enough evidence to reconstruct global decisions:

- Group/Raid roster generation and full roster completeness;
- mechanic observed/activated/phase-changed/completed/failed;
- assignment proposed/acquired/renewed/transferred/released and exact owner/target/deadline;
- constraint activated/released and which candidate/action was suppressed or cancelled;
- hazard observed/updated/expired and actor region/position decision;
- GameObject observed/assigned/interacted/state-changed;
- human contribution observed and which Bot assignment was consequently avoided;
- global arbitration result, stale observation/unknown fact and final Core action result.

See `DECISION-TRACE.md` for the trace vocabulary and versioning rules.
