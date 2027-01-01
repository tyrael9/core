# Raid-wide encounter and mechanic architecture

Status: target architecture and downstream capability contract, refreshed 2026-12-31 PT. This is the Phase 8 consumer of the master roadmap; the Group/Raid foundation it consumes is Phase 7C. The Group/Raid track-local Phase 1–5 labels map to 7C.1–7C.5, while the earlier Foundation Phases 0–5 remain a separate retained Engine/Core substrate. 7C.1–7C.5 and Heal-responsibility slices 7C.6a–7C.6j remain accepted at their documented boundaries. §§147–148 now add bounded production DPS assist and Tank off-tank target acquisition, accepted by Trusted [#8467](https://github.com/tyrael9/core/actions/runs/53075817447) and PR-safe [#8468](https://github.com/tyrael9/core/actions/runs/53075822915); these five-Player policy fixtures do not establish raid-scale encounter support. P8.0a, P8.0b and P8.0c.1–.8 are now source-integrated and validated by Trusted/PR-safe CI; c.6 Group-frame transport, c.7 identity binding and c.8 positive-only phase evidence passed exact-head Trusted builds and the Core-backed simulator aggregate. P8.0c.9 Jeklik Phase 1 evidence passed exact-head Trusted/PR-safe validation, including Trusted Core-backed simulator aggregate `Runtime PASS`; P8.0c.10 provider-declared progress groups passed exact-head Trusted/PR-safe validation, including Trusted Core-backed simulator aggregate `Runtime PASS`; P8.0c.11 Hakkar Power Aura agreement is source-integrated with CI pending. P8.0a provides detached value types and fail-closed validation. P8.0b adds `EncounterMapPartitionObservation`/cursor, exact Map-lifetime storage, owner-Map Creature capture from current Group member victim/attacker references, and World-barrier Group-wide reduction. Fresh Partial Map frames contribute only current positive facts; they never imply absence, and older subjects are discarded. The live subject census intentionally remains Partial because it is not an exhaustive Creature/Add/GameObject inventory. P8.0c.1 adds an explicit `InstanceData::HasAuthoritativeEncounterActivity()` opt-in, enabled only by Zul'Gurub; its existing `IsEncounterInProgress()` can authoritatively report lifecycle Active/Inactive independent of census completeness. Group-wide Inactive still requires every exact expected Map partition to provide fresh authoritative Inactive through the settle window. P8.0c.2 adds bounded Create/Remove lifecycle observation for in-world Creatures and GameObjects; P8.0c.3 adds detached raw GameObject type/state/LootState/flags/dynamicFlags/spawned values without inferring interaction availability. P8.0c.4 defines the script-owned stable sourceSetId/schemaVersion roster, explicit Unknown/Partial/Complete source completeness, and eight audited Zul'Gurub Boss-state IDs. P8.0c.5 copies that roster on the owning Map and stores only its Engine-owned value form in the exact Map partition cursor. P8.0c.6 carries one exact partition-scoped roster into the Group-wide frame for each fresh usable Map; same provider IDs must agree on schema version across the Group, and conflicts are redacted to Unknown with an explicit issue. P8.0c.7 adds an optional audited Creature entry to each script source and a positive-only same-Map GUID binding: Unique for one observed match, Ambiguous for multiple, Unknown for none/unmapped. Bindings are checked against the final deduplicated frame subjects and exact Map lifetime. P8.0c.8 adds positive-only phase evidence from pinned transformation Auras, requiring a Unique same-Map subject and a complete Aura list; absence or Unknown Aura completeness never implies Phase 1. Per-Map rows remain distinct because different Map/Instance lifetimes can represent independent encounters. Script-roster completeness is independent from Map subject completeness: all live subject frames remain Partial where the census is incomplete, and no missing Boss/Add/GameObject is inferred absent. Unsupported instance scripts remain Unknown until explicitly audited and opted in. P8.0c.4 DTO/roster validation passed Trusted [#53102283167](https://github.com/tyrael9/core/actions/runs/53102283167) and PR-safe [#53102289596](https://github.com/tyrael9/core/actions/runs/53102289596); P8.0c.5 transport passed Trusted [#53107314719](https://github.com/tyrael9/core/actions/runs/53107314719) including aggregate Core-backed simulator `Runtime PASS`, and PR-safe [#53107318110](https://github.com/tyrael9/core/actions/runs/53107318110) at public build scope. P8.0c.6 and P8.0c.7 were validated at exact HEAD by Trusted [#53112724408](https://github.com/tyrael9/core/actions/runs/53112724408), including Core-backed simulator aggregate `Runtime PASS`, and PR-safe [#53112729212](https://github.com/tyrael9/core/actions/runs/53112729212), which skipped only the private simulator by policy. P8.0c.8 positive-only Aura phase evidence passed Trusted [#53115404781](https://github.com/tyrael9/core/actions/runs/53115404781), including the Core-backed simulator aggregate `Runtime PASS`, and PR-safe [#53115409387](https://github.com/tyrael9/core/actions/runs/53115409387). P8.0c.9 Jeklik Phase 1 evidence passed Trusted [#53117853252](https://github.com/tyrael9/core/actions/runs/53117853252) including Core-backed simulator aggregate `Runtime PASS`, and PR-safe [#53117856525](https://github.com/tyrael9/core/actions/runs/53117856525). P8.0c.10 Trusted [#53120268046](https://github.com/tyrael9/core/actions/runs/53120268046) and PR-safe [#53120273169](https://github.com/tyrael9/core/actions/runs/53120273169) passed; Trusted included Core-backed simulator aggregate `Runtime PASS`. P8.0c.11 Hakkar Power Aura agreement is source-integrated with CI pending. Group-wide source-set reduction, phase interpretation, Boss/Add identity joins, P8.1 hard constraints, mechanic assignments, spatial tactics and Boss strategies remain unimplemented. This document defines the source-driven Zul'Gurub capability contract and ordered acceptance sequence in section 10.

The earlier combined Trusted and PR-safe attempts [#48601509521](https://github.com/tyrael9/core/actions/runs/48601509521) and [#48601516705](https://github.com/tyrael9/core/actions/runs/48601516705) both stopped at the ARM64 server build, before simulator execution, because the fixture accessed the removed direct member `AuthorizedAssignment.ownerGuid`. Commit [e4d3f8f](https://github.com/tyrael9/core/commit/e4d3f8f6a7a47f5f90a54afc486d882d01aab6f4) corrected the access to `lifecycle.ownerGuid`. The corrected baseline [082be175](https://github.com/tyrael9/core/commit/082be175c47a5d01aefb3a978fd15c2d1fed38a7) passed PR-safe run [#48604670438](https://github.com/tyrael9/core/actions/runs/48604670438): pure tests, report collector, Configure, full ARM64/5875 build and harness syntax passed; simulator runtime and secret preflight were skipped because this was a PR event. Generic CI Build [#48604670600](https://github.com/tyrael9/core/actions/runs/48604670600) was skipped by path classification, not failed.

The owner pre-Start Reject and InFlight Group membership 40→39→40 retirement/rejoin fixtures are Core-backed Trusted-runtime accepted at 5/20/40 members. Trusted [#48659714373](https://github.com/tyrael9/core/actions/runs/48659714373) proves real owner-side scale through the same owning-Map PartyBotAI; Trusted [#48711077043](https://github.com/tyrael9/core/actions/runs/48711077043) additionally passes the complete Core simulator and all three 7C.5c Core action-result outcomes. The remaining capability gap is breadth of raid-wide responsibility producers and production role policies beyond the bounded AddOwnership/Heal slices, together with generalized Control/Interrupt/Dispel and encounter-mechanic ownership behind the shared authority. The accepted 7C.6a–7C.6j work now covers the named Group-wide Heal responsibility, owning-Map receipt, real Core action/result correlation and stale-terminal/rebind protections; it does not close Phase 6 H3 direct-Heal threat/proc safety or enable production Priest healing. No Zul'Gurub boss support is claimed; GROUP-RAID-CONTRACT.md defines the staged boundaries.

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

This is a target architecture decision, not a claim that a complete production raid-wide combat policy is already available. Current source has authoritative Group roster publication, owning-Map live member collectors, value-only Map partition storage, Trusted-accepted 7C.3 Group/Raid reduction, 7C.4 World-thread Group-wide candidate production/one-batch arbitration, and 7C.5 exact-owner receipt, owner lifecycle and Core Succeeded/Interrupted/Failed action-result correlation. The bounded 7C.5 lifecycle evidence includes pre-Start Reject, lease renewal/expiry/reacquisition, stale-binding/membership fencing, 40→39→40 rejoin and real owner lifecycle at 5/20/40 members [#48659714373](https://github.com/tyrael9/core/actions/runs/48659714373); corrected aggregate Trusted acceptance for Core action/result correlation is [#48713502224](https://github.com/tyrael9/core/actions/runs/48713502224). The 7C.6a–7C.6j Heal extensions add Group-wide additive responsibility, producer allocation, owning-Map receipt/preflight, real Core success/failure/interruption, 20-member overlap and same-GUID stale-terminal fencing at their documented boundaries. These foundations do not imply a complete production raid-wide combat policy: wider role producers/action adapters, H3 direct-Heal threat/proc closure, generalized control/interrupt/dispel and encounter-mechanic ownership remain open. No Zul'Gurub boss support is claimed. PartyCoordinatorRegistry remains keyed by (groupId,mapId,instanceId) and is only a local observation/execution partition; it must not be widened or mistaken for the global authority.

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

## 10. Zul'Gurub implementation sequence and acceptance gates

The source-driven capability map in section 7 is the product target, not evidence of implemented boss support. Do not implement bosses as isolated scripts before the shared capabilities exist. Build the following reusable layers in order; a small vertical slice may validate each layer as soon as its prerequisites are ready.

1. **P8.0 — Encounter observation and phase state.** P8.0a defines detached, value-only encounter/subject contracts and freshness/identity validation. P8.0b adds exact-lifetime Map partitions, owning-Map sampling and one Group-wide reducer. P8.0c.1 adds the explicit instance-script lifecycle capability, with Zul'Gurub as the first audited opt-in. P8.0c.2 adds detached Create/Remove events for in-world Creatures and GameObjects, a dedicated narrow Host lifecycle subscription, an exact-lifetime Engine object roster, and owning-Map positive subject sampling without repeated Map-wide scans. P8.0c.3 captures raw bounded GameObject state values; P8.0c.4 provides the versioned eight-Boss ZG script roster; P8.0c.5 transports that roster into Engine Map-partition cursors as detached values; P8.0c.6 adds exact partition-scoped snapshots to the Group frame and fail-closed provider schema consistency across Maps; P8.0c.7 adds positive-only `subjectEntry`→Creature GUID binding without absence inference; P8.0c.8 adds positive-only phase evidence from audited Boss transformation Auras with exact Unique subject and complete Aura-list requirements; P8.0c.9 adds Jeklik Bat Form (23966) as positive Phase 1 evidence using the same exact-binding and complete Aura-list requirements. Aura absence does not infer Phase 2. P8.0c.10 adds provider-defined `progressGroupId` membership and per-Map observed, completed and known non-completed counts. A group's `complete` flag requires a Complete script roster and known state for every member; Partial/Unknown inputs never produce an exact total. The ZG High Priest group is exactly Arlokk, Jeklik, Venoxis, Mar'li and Thekal, matching the five instance-state slots used by Hakkar's Power-stack calculation. P8.0c.11 adds a declared Hakkar Power Aura (24692) observer for that progress group. It reports Matches/Mismatch only when both the complete source-state group and the Unique same-Map Hakkar subject's complete Aura list are known; otherwise agreement remains Unknown. This is a read-only diagnostic and does not authorize actions. The object roster remains bounded and only includes objects whose lifecycle notifications were observed; grid streaming, pre-registration objects and output caps prevent a complete instance census. Script-source completeness does not upgrade subject census completeness. All live subject frames remain Partial, and missing/stale subjects never prove absence. Group-wide lifecycle Inactive remains separately authoritative only when every expected Map opts in and reports fresh Inactive through settle.
2. **P8.1 — Hard constraints and action suppression.** Add typed, scoped constraints for actor/group/target/action/phase/time (for example NoAttack/NoCast/NoMove/NoDispel/NoInteract, MustMaintainAura, SpreadFrom and StayOutside). Hard constraints must outrank priorities/multipliers, invalidate incompatible candidates and revalidate queued or pending work. Cancel only through a safe existing Core command; otherwise fail closed before dispatch and trace the unresolved in-flight action.
3. **P8.2 — Group-wide mechanic objectives and assignment.** Turn an activated mechanic into objective candidates with required actor count, role/class/ability eligibility, exclusivity/capacity, deadline, success evidence, owner/target, generation/lease and transfer/recovery policy. One complete Group/Raid authority arbitrates across all subgroups and Map partitions. Observed human actions may satisfy an objective only when authoritative observation proves it; roster membership never means a human accepted a task.
4. **P8.3 — Spatial tactics and world interaction.** Add typed point/radius, circle, cone, line and area geometry with temporal validity; express spread, stack, avoid, bait, kite, anchor, face and range objectives. Treat GameObjects/totems/eggs as observable subjects and interaction actions with global ownership and authoritative post-action reconciliation, not as special cases of Creature targeting.
5. **P8.4 — Closed-loop recovery and raid scale.** Link objective completion to observed Core effects/results, phase changes and explicit success predicates. Test death, disconnect/offline, CC, target despawn, Group/Map departure, timeout, failed/interrupted actions, constraint activation and assignment transfer. Require deterministic arbitration under subgroup reorder and mixed human/Bot membership, plus bounded update/trace cost.
6. **P8.5 — Source-verified Zul'Gurub vertical slices.** Start with one precisely bounded mechanic (Mandokir Watch is a useful hard-constraint proof; Mar'li egg interaction is a useful GameObject/assignment proof), then add further mechanics only after the generic layer is reusable. Each slice must include source/DBC/Core evidence, observation, hard-constraint/assignment behavior, normal Core action, success/failure terminal, recovery and cleanup. Do not claim full boss or instance support from a single mechanic fixture.

**Zul'Gurub acceptance bar:** ZG is a 20-player raid, so policy acceptance must include a mixed 20-member Human/Bot Group across multiple Map partitions, a single global assignment namespace, subgroup-order invariance, human Main Tank and mechanic contribution, hard-constraint enforcement, spatial/GameObject outcomes, reassignment under lifecycle failures, and actual Core result reconciliation. Existing 20/40-member four-Map coordination fixtures validate the substrate only; existing five-Player DPS/Tank fixtures validate only those bounded policies. A 40-member scale test remains useful regression coverage, not a substitute for the 20-member ZG encounter scenario.
