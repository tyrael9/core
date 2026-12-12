# Group/Raid Observation and Assignment Contract

Status: normative implementation contract, refreshed 2026-12-12 PT. This document implements master Phase 7C. One complete Core Group/Raid is the only tactical domain; Maps and subgroups never create independent planners or assignment namespaces.

### Canonical Phase 7C crosswalk

| Historical Group/Raid track label in source/CI | Master roadmap ID | Scope |
|---|---|---|
| Phase 1 | 7C.1 | Identity and pure contract |
| Phase 2a/2b/2c | 7C.2 | Roster, Core publication and Map-owned live observation |
| Phase 3 | 7C.3 | Global reduction and Map-local consumption |
| Phase 4 | 7C.4 | Group-wide candidate production and assignment authority |
| Phase 5a/5b/5c | 7C.5 | Addressed Bot receipt, owner lifecycle and real Core action/result correlation |
| New Group/Raid extension | 7C.6 | Additive Heal responsibility and Core action/terminal binding |

The track-local labels remain in existing simulator markers and historical CI artifacts for traceability; current planning names the master IDs above. The earlier Foundation Phases 0–5 are a separate, retained Engine/Core substrate and are not renamed or replaced by this contract.

**Current acceptance state — refreshed 2026-12-11 PT.** This document implements master Phase 7C. Historical Group/Raid track-local Phase 1–5 labels map to 7C.1–7C.5; those marker names remain for traceability.

- **7C.1–7C.4:** accepted at documented identity/contract, complete roster, four-Map observation/reduction and global producer/arbitration Trusted-runtime boundaries. Product-scale acceptance includes mixed 20/40-member Groups across four Maps.
- **7C.5a/7C.5b:** accepted at bounded Trusted-runtime scope, including exact-owner delivery, lifecycle leases, stale-generation/membership fencing, target-death Succeeded, victim-drift Interrupted and real owner-side 5/20/40 scale.
- **7C.5c Succeeded/Interrupted/Failed:** accepted at aggregate Trusted-wrapper scope by [#48713502224](https://github.com/tyrael9/core/actions/runs/48713502224) on [bed1645](https://github.com/tyrael9/core/commit/bed1645afac2d58ff48ad133555a4a0ef4bdebaa). The corrected outer harness passed the real Core action/result correlation, replay, wrong-ActionId rejection, FINISHED SpellEvent retirement, no-side-effect checks and preserved InFlight responsibility.
- **7C.6a additive Heal assignment cardinality:** pure authority regression accepted. Different healer Bots can own distinct coverage slots for the same recipient; candidates competing for the same exact slot have one deterministic winner.
- **7C.6b Map-owned Heal observations and spell profiles:** implemented as value-only per-Map facts, including health/resources, healer identity/role, supported in-flight direct-Heal target/spell/amount/timing/ActionId, conservative HoT/absorb credit and class/role-gated direct-Heal profiles. The initial Heal observations passed Trusted [#48717535543](https://github.com/tyrael9/core/actions/runs/48717535543); profile publication passed the Trusted build/simulator at [#48722139611](https://github.com/tyrael9/core/actions/runs/48722139611). Core SpellEntry pointers do not cross the owning-Map boundary.
- **7C.6c Group-wide Heal coverage production:** implemented at the pure producer and World-thread integration boundary. Trusted [#48757427271](https://github.com/tyrael9/core/actions/runs/48757427271) passed the complete pure/ARM64/Vanilla 5875/Core-backed simulator pipeline; PR-safe [#48757436791](https://github.com/tyrael9/core/actions/runs/48757436791) passed public validation, with its private simulator skipped by policy. The producer uses one complete Group observation and appends Heal plus AddOwnership to one candidate batch with one arbitration. It credits supported HoT/absorb and same-Map independent in-flight direct heals, subtracts active global Heal coverage without double-counting Engine-owned casts, observes Mana, preserves already-paid InFlight coverage, and assigns distinct per-healer slots so multiple Bots can cover one recipient. Candidate owners and recipients must share Map, instance and Map lifetime; a complete observation retires the old reservation after a Map transfer. Until another class adapter exists, only Priest-class Bot proposals are emitted. This is candidate/coverage evidence, not a Core Heal cast or terminal result.
- **7C.6d owning-Map Heal receipt/preflight — Trusted-runtime accepted at bounded scope:** `PartyBotAI::ProcessAddressedGroupRaidAssignments()` consumes the exact owner's Healer assignment on its owning Map, revalidates Group/membership/owner binding/generations, source epoch, same Map/instance/lifetime, live recipient and Priest profile, then invokes real Core `CanCastDirectHeal()` preflight. Trusted [#48843864968](https://github.com/tyrael9/core/actions/runs/48843864968) passed the corrected 40-member/four-Map 9/10/11/10 fixture: zero Mana caused real `insufficient_power` while the assignment remained Assigned; restoring Mana moved the same owner/assignment to InFlight without a Core cast or HP/Mana side effects. The complete pure/ARM64/Vanilla 5875/Core-backed simulator pipeline passed with `passed=1 exitCode=0`, clean GDB/timeout and aggregate Runtime PASS; PR-safe [#48843878557](https://github.com/tyrael9/core/actions/runs/48843878557) passed public validation. This is receipt/preflight acceptance only, not a Core Heal cast.

- **7C.6e — real Heal CoreAction/Root Spell/Group-assignment terminal accepted at aggregate Trusted scope:** Trusted [#48879229408](https://github.com/tyrael9/core/actions/runs/48879229408) on [3007fcab](https://github.com/tyrael9/core/commit/3007fcabf53cacabfb6cc8209da8157f4cee1909) passed the complete Core-backed simulator and outer wrapper; PR-safe [#48879238721](https://github.com/tyrael9/core/actions/runs/48879238721) passed public validation (private runtime skipped by policy). The artifact confirms the real Core Heal effect, exact Root Spell/assignment Succeeded correlation, wrong-action rejection, duplicate replay and legacy reservation gates. The earlier Trusted [#48868962869](https://github.com/tyrael9/core/actions/runs/48868962869) issue was a fixture-only owner-exclusion assertion corrected in [3007fcab](https://github.com/tyrael9/core/commit/3007fcabf53cacabfb6cc8209da8157f4cee1909); no production Heal behavior changed.

**7C.6f — Group-wide producer-backed additive Heal allocation and first real cast accepted:** commit [cc3d4ed](https://github.com/tyrael9/core/commit/cc3d4edab7229072dc81dffd55e645e2f28456ad) passed Trusted [#48884172982](https://github.com/tyrael9/core/actions/runs/48884172982) and PR-safe [#48884188316](https://github.com/tyrael9/core/actions/runs/48884188316). In a 40-member/four-Map Raid, the actual Group-wide candidate producer assigned two distinct same-recipient Heal slots to two Priest Bot owners; one executed a genuine Root Core Heal with exact Group Succeeded terminal correlation, while the second assignment remained Assigned. The complete ARM64/Vanilla 5875 build, pure tests, harness, fixture-secret preflight, Core-backed simulator and outer Runtime PASS succeeded. This does not prove two casts or 20-member overlap.

**7C.6g — second real Group-wide Heal execution accepted at aggregate Trusted-runtime scope:** commit [8e4bc89](https://github.com/tyrael9/core/commit/8e4bc89b1990862539456f74c80721749918c492) passed Trusted [#48937749172](https://github.com/tyrael9/core/actions/runs/48937749172). The 40-member/four-Map Core-backed fixture executed the second exact-owner Priest Bot assignment on its owning Map, dispatched a separate Root Core Heal, observed the actual health gain and Mana spend, and matched the second ActionId/AssignmentId/Generation to its Group Succeeded terminal. Both cross-owner terminal attempts were rejected and the first healer's successful assignment remained intact (ownerStarted=1, actionDispatched=1, exactCoreSpellBound=1, healEffect=1, succeededTerminal=1, crossOwnerRejected=1, firstAssignmentPreserved=1). The full ARM64/Vanilla 5875 build, pure tests, report collector, harness, Core-backed simulator and outer Runtime PASS succeeded. PR-safe [#48937753548](https://github.com/tyrael9/core/actions/runs/48937753548) passed public build/pure/harness validation; the secret-backed runtime was correctly skipped by policy. This accepts the second real cast at the 40-member/four-Map fixture boundary only; it does not close 20-member overlap, genuine Group Heal Failed/Interrupted terminals or stale-terminal fencing after Bot MemberBindingGeneration rebind. No Core cast-safety gate was relaxed. Priest remains test-only/unregistered pending production Heal threat/proc closure.

**7C.6h — aggregate Trusted-runtime accepted (refreshed 2026-12-12 PT):** Trusted push [#4800](https://github.com/tyrael9/core/actions/runs/49021488999) on code head [231fa4a](https://github.com/tyrael9/core/commit/231fa4acd2263c24f1b6be861b2da9cd7a23bc97) passed the full Linux ARM64 / Vanilla 5875 build, pure Engine tests, report collector, simulator harness syntax, trusted fixture-secret preflight, Core-backed simulator, CoreMapLifecycle, GDB/timeout and outer Runtime PASS. The simulator reported `passed=1 exitCode=0`; the 20-member/four-Map dual-Root-Heal producer/core overlap passed with two separate ActionId/AssignmentId/Generation Succeeded terminals, cross-owner rejection, assignment preservation and finished SpellEvent reaping. F66e emitted its own PASS with `miss=0`, 18 HP damage and 18 ThreatManager delta, exact `threatParity=1`, shared SpellEntry restoration and cleanup; F66g, F66h, Mind Flay cancellation and F58q refresh gates also passed. The previous #4798 failure was solely the outer runner's transient `targetProcessed=1` assertion; test-only [231fa4a](https://github.com/tyrael9/core/commit/231fa4acd2263c24f1b6be861b2da9cd7a23bc97) corrected it without weakening landed-impact/threat/cleanup requirements. PR-safe [#4801](https://github.com/tyrael9/core/actions/runs/49021493167) passed public validation and skipped the private runtime by policy. **7C.6h is accepted at the aggregate Trusted-runtime boundary.**

**Current next execution — complete 7C.6i Trusted validation, then implement 7C.6j:** The 7C.6i pre-dispatch failure was diagnosed from Trusted [#4828](https://github.com/tyrael9/core/actions/runs/49023896588): both attempts were correctly rejected at live Heal preflight stage 3 because the fixture recipient was already full health (1717/1717) after the successful 7C.6g Heal. The test then stopped before Root Spell binding; this was a fixture setup defect, not a Core Failed/Interrupted callback defect. Commit [ef78398](https://github.com/tyrael9/core/commit/ef78398cebb824a1d932011267b38f3d3c65d69b) fixes only the simulator fixture by restoring an explicitly injured recipient before each negative attempt and refreshing the Map-owned observations; production Heal gates remain unchanged. PR-safe [#4843](https://github.com/tyrael9/core/actions/runs/49025230636) passed the full public ARM64/Vanilla 5875 build, pure Engine tests, report collector and harness syntax. Trusted [#4842](https://github.com/tyrael9/core/actions/runs/49025225590) has passed build, pure tests, report collector, Configure and harness/secret preflight and is currently running the Core-backed simulator; **7C.6i remains pending until the Trusted simulator, cleanup/GDB wrapper and aggregate Runtime PASS all succeed.** After acceptance, prove that the actual pre-rebind Heal terminal cannot modify a new assignment after the same Bot GUID receives a newer MemberBindingGeneration (7C.6j). Keep one complete Group/Raid authority and owning-Map execution. Preserve LOS, range, audited spell profile, cooldown, GCD, power and exact-owner checks; do not register Priest production healing until direct-Heal threat/proc closure is Complete.

A genuine Core Failed terminal remains distinct from EventProcessor cleanup: Spell::finish(false) may report Failed while the SpellEvent is still queued. The fixture must observe the event as FINISHED, advance only the owning Bot's Unit::Update(50u, 50u), then verify the matching SpellEvent is gone and CURRENT_GENERIC_SPELL is clear. Never use Player::Update here because it also advances Bot/Player AI behavior.

One complete Group/Raid remains one observation/assignment context and one shared authority; Bot-local execution occurs only on the owning Map. 7C.4 is accepted at its tested producer/arbitration boundary, not as an autonomous combat system. The World-thread submits one complete candidate batch per Group observation epoch; Partial/Unknown evidence closes the decision gate. 7C.5 and 7C.6 require exact Group, membership, owner binding, assignment ID/generation and source observation validation before any side effect. Do not widen PartyCoordinatorRegistry or introduce per-Map/per-subgroup arbitration.

## 1. Non-negotiable model

One complete Core Group is one tactical domain, whether its current roster is a five-player party, a 20-player raid or a 40-player raid.

- One Group/Raid observation context describes every member, including human Players and Bots in every subgroup.
- One Group/Raid assignment authority arbitrates shared targets, responsibilities, reservations and mechanic work.
- Each Bot has its own local executor and action lifecycle, but cannot independently choose a competing tactical plan, owner, target or responsibility outside the assignments it receives.
- Subgroup IDs are descriptive game metadata. They may be inputs to a verified Vanilla rule (for example, a party-limited spell), but never create a separate planner, coordinator or ownership namespace.
- Map/instance partitions may collect observations and execute Core actions on their owning map thread. They are data/ownership boundaries, not tactical boundaries.
- Five-member tests remain fast regression fixtures. Product-scope contract acceptance includes mixed human/Bot rosters at 20 and 40 members.

The Group/Raid identity, observation, global authority and addressed-owner foundations in 7C.1–7C.5 are accepted at their documented Trusted boundaries. Heal slices 7C.6a–7C.6h are accepted at their stated pure/observation/producer/receipt/real-Core boundaries; aggregate 7C.6h passed Trusted #4800 with two genuine Root Core Heals on a 20-member/four-Map roster, independent ActionId/AssignmentId/Generation Succeeded terminals, cross-owner rejection, per-assignment preservation, CoreMapLifecycle and outer Runtime PASS. Diagnostic Trusted #4828 showed a fixture-only full-health rejection (1717/1717) at live Heal preflight stage 3; the production gate correctly rejected it. Simulator-only commit ef78398 restores an injured recipient before each negative attempt. PR-safe #4843 passed public validation; Trusted #4842 is executing the full Core-backed simulator. 7C.6i remains pending until aggregate Runtime PASS. 7C.6j remains the next stale-terminal rejection after Bot MemberBindingGeneration rebind. Priest remains test-only/unregistered until production threat/proc closure.

## 2. Identity and generations
## 2. Identity and generations

The global context must distinguish the lifetime of a Group from the lifetime of its membership and encounter:

- GroupIdentity: Core Group ID plus a generation that changes when the Group is recreated or its identity is otherwise invalidated.
- MembershipGeneration: monotonically advances when the authoritative roster GUID set changes (join, leave, removal, disband/recreate). Subgroup movement/reordering is metadata-only and does not change membership identity. A snapshot or assignment from an older membership generation cannot silently apply to a newer roster.
- MemberBindingGeneration: a per-member generation that advances when the live Player/Bot actor binding is replaced (disconnect/reconnect, session/AI rebind or Map transfer where the executing actor instance changes). A GUID can remain the same while its actor binding changes; old map observations and late action terminals must not be accepted as current merely because the GUID matches.
- EncounterIdentity: Group identity plus encounter ID/generation and the active instance/map topology relevant to that encounter.
- ObservationEpoch: monotonically advances for accepted observation publications. It is not a substitute for MembershipGeneration or EncounterIdentity.
- AssignmentId and AssignmentGeneration: stable identity for a responsibility and a generation that changes on ownership transfer or materially changed assignment.

All IDs crossing map threads are scalar/value identities (GUIDs, IDs, enums, timestamps, bounded arrays). No Core object pointer, iterator, reference or map-owned container may cross a map-thread boundary.

A GUID alone is not sufficient authority. Every assignment is scoped to the Group generation and MembershipGeneration; executable owner work also carries the owner's MemberBindingGeneration. Encounter-specific work includes EncounterIdentity. Map/instance identity is additionally checked by the executing adapter.

## 3. Group roster observation

The roster is the authoritative membership view, separate from the subset currently eligible to act in an encounter. Each member record must represent, with explicit known/unknown values where applicable:

- GUID and participant kind (human Player, Bot or explicitly Unknown) with provenance;
- MemberBindingGeneration, separate from MembershipGeneration;
- subgroup metadata, class, level and role with provenance/known state;
- online, in-world, alive, connected and combat state;
- current map/instance, position, movement and whether the member is currently in the encounter shard;
- health and power values with timestamps/freshness;
- current target/victim, cast/channel and interruption state when observable;
- relevant auras, control states, threat relationships and observed mechanic contributions;
- actor capabilities and restrictions needed to determine whether an assignment is executable;
- per-field validity, source, sample time and observation completeness.

Offline, dead, disconnected, crowd-controlled, out-of-instance or otherwise unavailable members remain in the global roster. They are not eligible actors merely because their GUID remains in the Group. Availability is a derived, time-bounded assessment.

Human and Bot members use the same observation schema. The engine never issues a Core action on behalf of a human. It observes human target, cast, aura, position, threat and mechanic behavior so global assignments do not duplicate work already visibly being performed.

## 4. Encounter and world observation

The encounter observation is a value-only projection associated with the Group context. At minimum it must support:

- encounter/instance identity, active state, phase and authoritative phase-transition evidence;
- boss/add identity, entry, life/health, victim and target-switch facts;
- hostile-to-member and member-to-hostile relationships, including sufficient threat provenance to reject ambiguous ownership;
- relevant casts, channels, spell IDs, start/finish/cancel state and freshness;
- relevant auras/debuffs/control effects with caster, target, apply/remove/expiry evidence;
- spawn, summon, death, despawn and replacement identity;
- GameObject identity, kind, state, location and interaction availability;
- spatial hazard/region observations with geometry, source, time window and confidence;
- encounter counters or instance-script state that affect phase or mechanic eligibility.

Every collection has an explicit completeness state. Unknown, unavailable, stale and not-observed are distinct from false or absent. Incomplete observation must not release a live assignment, declare a mechanic complete, infer that a hostile is safe, or authorize an action whose preconditions depend on missing data.

An encounter participant set is a derived view over the complete Group roster. It does not replace the roster and must be recomputed as members move, die, disconnect or change instance.

## 5. Observation publication and map partitions

Map-local collectors publish immutable value snapshots with:
- GroupIdentity and MembershipGeneration;
- map/instance partition identity;
- ObservationEpoch and sample time;
- explicit coverage/completeness for each field family;
- member/hostile/object records and source provenance.

The global observation reducer accepts only data matching the current Group generation. It must reject older generations, stale samples and duplicate/out-of-order publications deterministically. A missing map partition is represented as incomplete; it is never silently treated as an empty partition.

No map thread synchronously inspects objects owned by another Map. Cross-map data is transferred as bounded value messages. The global reducer may combine those messages into one tactical context without granting a collector authority to assign work.

A Group membership change invalidates all affected membership-derived views and triggers reconciliation. Map transfer invalidates old map-local observations and causes a new partition publication; it does not create a new tactical Group or an independent planner.

### Core 5875 ownership and roster-source audit

The pinned Core already exposes an authoritative, offline-preserving roster surface: `Group::GetMemberSlots()` returns every `MemberSlot`, whose value fields are GUID, name, subgroup and assistant. A missing Player object does not remove that slot. Subgroup changes are handled by `Group::ChangeMembersGroup`, including offline members; they update the slot's subgroup metadata without changing the roster GUID set.

The threading contract is explicit in [PacketProcessing.h](https://github.com/tyrael9/core/blob/work/partybot-engine-foundation/src/game/PacketProcessing.h): `PACKET_PROCESS_GROUP` aliases `PACKET_PROCESS_WORLD`, and the Group packet handlers run in the world-session processing stage. [World::Update](https://github.com/tyrael9/core/blob/work/partybot-engine-foundation/src/game/World.cpp) processes sessions before calling `MapManager::Update`; the MapManager then dispatches Map updates to its worker pools. Core documents Group reads as safe on a Map thread but Group writes as World-thread-only. Therefore roster metadata is stable/read-only during the parallel Map-update pass.

The current [PartySnapshotBuilder](https://github.com/tyrael9/core/blob/work/partybot-engine-foundation/src/game/PlayerBots/Engine/PartySnapshotBuilder.cpp) iterates the Group member slots but resolves each GUID via the current `map->GetUnit` and filters to the current map/instance. It is intentionally a shard-local observation, not a complete roster. A Map collector must not compensate by calling [ObjectAccessor::FindPlayer](https://github.com/tyrael9/core/blob/work/partybot-engine-foundation/src/game/ObjectAccessor.h) to dereference another Map's Player: Map-owned live state must be read on its owning Map thread and copied to values.

Implementation consequence:
- capture/copy the full Group member-slot metadata at the World→Map update boundary, preserving offline and out-of-shard members;
- classify human/Bot only from an authoritative source with provenance; use Unknown rather than guessing when participant kind is unavailable;
- each Map publishes live status only for Players it owns, as bounded value records keyed by GroupIdentity, MembershipGeneration, MemberBindingGeneration and partition identity;
- reduce those publications into one Group context; an absent or delayed partition is Unknown/incomplete, never proof that a member or object disappeared;
- keep subgroup in the member metadata for verified Vanilla rules, but never use it as a planner, coordinator or assignment namespace.


## 6. Global assignment authority

Only the Group/Raid assignment authority may create, renew, replace, transfer or release a shared assignment. Its namespace is the complete Group generation, not (Group, subgroup), (Bot, map) or a local PartyCoordinator instance.
**Historical 7C.4/7C.5 implementation snapshot (before the 7C.5c Succeeded/Interrupted correlation was added):** `GroupRaidAssignmentAuthorityRegistry::Instance()` is the process-wide acquisition point. It keys the authority by Core Group ID and Group-lifetime generation, returns the same shared authority to concurrent callers, rejects stale generations, and retires/fences previous or absent Group lifetimes. After Map fan-out joins, `MapManager` reads the published Group/Raid observation and calls `BuildGroupRaidCandidateBatch` once for the whole Group; the narrow producer turns complete Bot in-combat victim observations into `AddOwnership` proposals. The complete batch is submitted once to the authority for deterministic cross-subgroup/Map slot arbitration. Phase 4 20/40-member four-Map producer/arbitration remains accepted at Trusted [#48464390376](https://github.com/tyrael9/core/actions/runs/48464390376). Phase 5a exact-owner receipt/preflight/InFlight remains accepted at [#48473308672](https://github.com/tyrael9/core/actions/runs/48473308672). The supported Phase 5b lifecycle set — pre-Start rejection, lease/expiry/reacquisition, Core death/drift terminals/replay, stale binding/membership fencing, 40→39→40 rejoin and real owner lifecycle at 5/20/40 — passed together at current head in Trusted [#48659714373](https://github.com/tyrael9/core/actions/runs/48659714373), with aggregate Runtime PASS and artifact [#16462142912](https://github.com/tyrael9/core/actions/runs/48659714373/artifacts/16462142912). PR-safe [#48659723430](https://github.com/tyrael9/core/actions/runs/48659723430) passed public validation. This remains bounded ownership continuation, not a new action-dispatch path; `Failed` awaits genuine Core action/result correlation.

**7C.5b — supported owner-lifecycle cases accepted at bounded Trusted-runtime scope; overall 7C.5 remains partially open pending aggregate acceptance of the Failed action/result case.** Trusted [#48659714373](https://github.com/tyrael9/core/actions/runs/48659714373) passed owner pre-Start `Rejected`; InFlight lease renewal/expiry, expired terminal rejection and target-only reacquisition; Group membership retirement at 40→39, stale old-membership terminal rejection and rejoin with fresh owner work; Core target-death `Succeeded`, victim-drift `Interrupted` and exact replay; and real owner receipt/InFlight/Core Succeeded/replay at 5/20/40 members. The marker reported every supported Phase 5b field as 1 and the full simulator reached aggregate Runtime PASS. The fixture identity ordering bug found by [#48647147635](https://github.com/tyrael9/core/actions/runs/48647147635) was corrected in [20155df](https://github.com/tyrael9/core/commit/20155dfdfd2976b5a9a530ed2ed0325fb1c9f0b7); no runtime assertion was weakened. Missing/incomplete observations remain fail-closed. `Failed` awaits real Core action/result correlation, so Phase 5 as a whole is not accepted.

An assignment record must carry at least:

- GroupIdentity, MembershipGeneration and optional EncounterIdentity;
- AssignmentId and AssignmentGeneration;
- typed responsibility (initial categories include primary target, add ownership/peel, DPS assist target, healer responsibility, CC, interrupt, dispel and encounter mechanic);
- owner GUID and owner kind (human-observed contribution or Bot execution assignment);
- owner MemberBindingGeneration for Bot execution, so a terminal from a previous actor/session binding cannot complete successor work;
- subject/target GUIDs and any anchor/reference GUIDs;
- required capability/role constraints and action-family constraints;
- source ObservationEpoch and the exact preconditions used for assignment;
- state, priority, exclusivity/capacity and deterministic tie-break data;
- creation/renewal/expiry times and transfer/release reason.

A human-observed contribution is not a Bot assignment and is not an instruction accepted by a human. It is evidence that an objective is in progress or satisfied. The authority can use it to avoid assigning duplicate work to a Bot, but only authoritative observation can advance that contribution's state.

For exclusive work, at most one live owner exists for a given assignment key across all subgroups. Multi-actor responsibilities must declare capacity and distinct slots explicitly; they must not emulate exclusivity with several local leases.

**Healing is additive, not exclusive per target.** A Group member may have several concurrent Heal assignments from different healer Bots. Each individual Heal coverage slot (responsibility Healer, recipient GUID and a distinct discriminator) has exactly one owner; a second Bot competing for that same slot loses deterministic arbitration. Additional slots for the same recipient may be assigned to other healers when the projected uncovered deficit justifies them. The authority must never interpret Healer responsibility as a target-wide lock. The producer must account conservatively for current health, supported incoming HoTs/absorbs, in-flight direct heals and already active Heal coverage before adding another slot. Map-local range/LOS/cast checks remain mandatory at execution.

This preserves the established PartyCoordinator Heal semantics: different healer owners can hold additive reservations for one target, while a healer's successor cast replaces only that healer's own reservation. The global migration changes the namespace and arbitration point, not the ability to stack useful healing.

Ownership transfer is atomic at the assignment authority. The new AssignmentGeneration supersedes the prior generation. A delayed terminal, renewal or release from the old generation cannot clear or mutate the new owner's row. Renewals are idempotent for the same owner and generation. Competing claims are resolved deterministically against one current Group observation and one revision, not independently on each Bot tick.

Assignments expire or are released only on authoritative evidence: completion, owner unavailability, target/object disappearance, encounter/Group generation change, changed preconditions, explicit transfer or bounded timeout. Incomplete observation alone is not proof that the target or assignment disappeared.

## 7. Bot execution contract

Each Bot executes only assignments addressed to it. Local code may choose the safe mechanical details of carrying out an assignment (for example, movement path or a supported cast adapter) but may not independently choose a different tactical target, claim shared ownership, or create a conflicting role/mechanic responsibility.

Before any side effect, the actor's owning map thread must re-resolve GUIDs and revalidate:

1. GroupIdentity and current MembershipGeneration;
2. assignment ID/generation, owner GUID and current live state;
3. EncounterIdentity and relevant map/instance identity;
4. source observation freshness and the assignment's required completeness;
5. target/subject existence, life, map, range, LOS and current game-state preconditions;
6. spell/item/action capability, cooldown/resource and action-specific safety constraints.

The adapter returns a typed result correlated to the exact AssignmentId/Generation: accepted/started, succeeded, failed, interrupted, cancelled, stale/rejected or unknown. A terminal from a predecessor generation must not release a successor assignment. Side effects are executed only on the owning Map thread.

When the current observation is incomplete, stale or contradictory, the Bot does not invent a replacement plan. It waits, completes only safe local recovery behavior already allowed by policy, or reports a typed rejection/unknown result to the global authority.

## 8. Assignment lifecycle and reconciliation

The minimum lifecycle is:

Unassigned → Proposed → Assigned → InFlight → Satisfied

with explicit alternatives Rejected, Failed, Interrupted, Expired, Cancelled and Transferred. Human-observed contribution uses a separate observation-backed state and never shares Bot acceptance semantics.

Reconciliation runs against one current Group observation and one membership generation. It must handle:
- member join/leave/removal, disconnect/reconnect and Bot teardown;
- member death/resurrection and control/CC changes;
- member map/instance departure or arrival;
- target/add/object death, despawn, replacement and target-switch changes;
- role/capability changes, encounter phase transitions and precondition drift;
- assignment timeout, action terminal and stale predecessor events.

Reconciliation must be idempotent. Repeating the same observation cannot create a new assignment generation or duplicate ownership. A changed owner/precondition must advance generation. Assignment cleanup is exact by Group generation, assignment ID/generation, owner and subject.

## 9. Required invariants

The implementation and tests must enforce:

1. One Group identity maps to one tactical context regardless of subgroup count or roster size.
2. MembershipGeneration changes only for roster identity changes; subgroup movement does not split or recreate membership.
3. A same-GUID actor rebind advances MemberBindingGeneration; prior-binding observations and terminals cannot apply to the new binding.
4. No subgroup, Bot or map-local collector can independently grant shared assignment ownership.
5. Every human and Bot member is represented in the complete roster, including unavailable members with explicit state.
6. Subgroup reordering does not change global assignment results unless a verified game rule makes subgroup relevant.
7. An observed human Main Tank or mechanic contribution prevents duplicate Bot assignment when the evidence is complete and fresh.
8. An exclusive target/mechanic responsibility has at most one live owner across all subgroups.
9. Assignment transfer is generation-safe; delayed predecessor events cannot release successor work.
10. Incomplete/stale data is Unknown, not absence or permission.
11. Each Bot's Core action executes on its owning map thread and revalidates the global assignment immediately before side effects.
12. No Core pointers cross map threads; queues, caches, messages, reservations and traces are bounded.
13. Replaying the same observation and event sequence is deterministic and idempotent.
14. The same semantics hold for 5-, 20- and 40-member Groups.

## 10. Implementation and acceptance sequence

Phases 1, 2a and 2b are accepted at their documented pure/CI and World-thread publication scopes. Phase 2c collection/partition lifecycle is accepted at the five-member and 20/40-member four-Map fixture boundaries. Phase 3 Group/Raid-wide reduction and Map-local PartySnapshot/DecisionContext consumption is accepted at the tested Trusted runtime boundary by [#48442867758](https://github.com/tyrael9/core/actions/runs/48442867758).

Implementation and acceptance sequence:
1. **Phase 4 — accepted:** preserve the Trusted producer/arbitration contract established by [#48464390376](https://github.com/tyrael9/core/actions/runs/48464390376): one shared Group-lifetime authority, one complete candidate batch per Group epoch, mixed 20/40-member four-Map sourcing, deterministic global slot winners, binding fencing, Partial/Unknown fail-closed behavior, recovery and Group teardown retirement. Synthetic victim GUIDs remain limited to copied observation values in the contention fixture; no foreign-Map Core pointer is resolved.
2. **Phase 5a — addressed assignment receipt/preflight (accepted at its bounded Trusted-runtime scope):** each Bot reads only bounded assignments addressed to its exact GUID and MemberBindingGeneration. On its owning Map thread it revalidates GroupIdentity, MembershipGeneration, the current shared observation epoch, assignment ID/generation, owner binding, local victim/subject identity and target availability before reporting Start to the authority. Trusted [#48473308672](https://github.com/tyrael9/core/actions/runs/48473308672) accepted the real-Bot 40-member/four-Map receipt, wrong-owner rejection, InFlight acknowledgement, transfer cancellation, stale-binding rejection and cleanup; this still does not choose a target or issue a new combat action.
3. **7C.5b — supported owner lifecycle (accepted at bounded Trusted-runtime scope; overall 7C.5 remains open pending aggregate 7C.5c Failed acceptance):** the exact track-local Phase 5b marker and real Core owner-side 5/20/40 scale passed Trusted [#48659714373](https://github.com/tyrael9/core/actions/runs/48659714373), including pre-Start Reject, lease renewal/expiry/reacquisition, stale terminal rejection after membership retirement, 40→39→40 rejoin, Core target-death Succeeded, victim-drift Interrupted and exact terminal replay. Artifact [#16462142912](https://github.com/tyrael9/core/actions/runs/48659714373/artifacts/16462142912). The genuine Core Failed action/result fixture and complete Core-backed simulator now pass in Trusted [#48711077043](https://github.com/tyrael9/core/actions/runs/48711077043), including F62b and CoreMapLifecycle. The outer wrapper failed only on an obsolete exact Phase 5b success sentence; commit [bed1645](https://github.com/tyrael9/core/commit/bed1645afac2d58ff48ad133555a4a0ef4bdebaa) corrects the matching expectation. Failed must never be synthesized for acknowledgement-only AddOwnership.
4. **7C.6a — additive Heal assignment cardinality (pure contract):** prove that two distinct Heal coverage slots for the same recipient can be assigned to two different healer Bots, while competing candidates for one exact slot still resolve to one owner. This is an authority/contract test, not a Core cast or healing-policy acceptance.
5. **7C.6b–7C.6e — Heal vertical slice:** extend Map-owned observations with healer capability, target health and supported in-flight Heal facts; build one complete Group-wide World-thread coverage batch using incoming credit and already active assignments; deliver each slot only to its owner on the owning Map; bind the exact Core Heal ActionId and terminal to that assignment; then validate 20/40-member four-Map scale, failures, interruptions, replay and Bot rebind. Multiple slots may address the same target.
6. **Later:** CC/Interrupt/Dispel execution and encounter mechanics migrate behind the same authority; no local planners are introduced.

HealReservation, CC, Interrupt, Dispel and encounter mechanics remain downstream of the Group-wide authority. Do not create separate local planners or move encounter-specific mechanics ahead of this contract.

## 11. Explicit non-goals for the contract milestone

- No new production combat strategy or class rotation.
- No production registration of F66m's test-only Polymorph action.
- No Interrupt/Dispel execution or expansion of spell-effect admission scope.
- No HealReservation policy rewrite or weakened healer safety; 7C.6 moves ownership to the global namespace while preserving additive per-target semantics.
- No boss-specific Zul'Gurub implementation.
- No independent subgroup planners or map-local assignment authorities.
- No manual test-realm dependency, merge, image publication or deployment authorization.

The contract milestone is accepted only when its pure, Core-backed and scale-specific assertions all pass at their stated evidence levels. A five-member runtime pass alone cannot establish Group/Raid-wide support.

## 12. Current source gap map (refreshed 2026-12-12 PT; 7C.1–7C.5 and 7C.6a–7C.6h accepted; 7C.6i Trusted validation pending)

The Group/Raid identity, observation, global authority and addressed-owner foundations in 7C.1–7C.5 are accepted at their documented Trusted boundaries. Heal slices 7C.6a–7C.6h are accepted at their stated pure/observation/producer/receipt/real-Core boundaries; aggregate 7C.6h passed Trusted #4800 with two genuine Root Core Heals on a 20-member/four-Map roster, independent ActionId/AssignmentId/Generation Succeeded terminals, cross-owner rejection, per-assignment preservation, CoreMapLifecycle and outer Runtime PASS. Diagnostic Trusted #4828 showed a fixture-only full-health rejection (1717/1717) at live Heal preflight stage 3; the production gate correctly rejected it. Simulator-only commit ef78398 restores an injured recipient before each negative attempt. PR-safe #4843 passed public validation; Trusted #4842 is executing the full Core-backed simulator. 7C.6i remains pending until aggregate Runtime PASS. 7C.6j remains the next stale-terminal rejection after Bot MemberBindingGeneration rebind. Priest remains test-only/unregistered until production threat/proc closure.

- **Roster identity/publication — implemented:** Core `Group::MemberSlot` supplies the offline-preserving Group roster. `MapManager::Update()` copies scalar/string values on the World thread into `GroupRosterRegistry`, keyed by Group ID plus object-lifetime generation. Participant kind/provenance is authoritatively classified through `PlayerBotMgr`; no foreign-Map Player pointer is dereferenced.
- **Map-owned live observations — Trusted-runtime accepted at the documented scale boundary:** each Map publishes only the live member values it owns. The mixed 20/40-member four-Raid-Map fixture [#48428086661](https://github.com/tyrael9/core/actions/runs/48428086661) validates exactly-once roster ownership, Map transfer/rebind, Unknown expiry, fresh-epoch recovery and cleanup. Five-member scenarios remain regression fixtures, not the product-scale boundary.
- **Group/Raid reduction and local consumption — Trusted-runtime accepted at tested scope:** [#48442867758](https://github.com/tyrael9/core/actions/runs/48442867758) verifies one reduced Group observation and a common epoch chain consumed by all four Map-local PartySnapshot/DecisionContext paths, including 20/40 members, transfer/rebind, Partial/Unknown expiry and recovery.
- **Global assignment authority — Trusted-runtime accepted for the initial narrow producer:** [#48464390376](https://github.com/tyrael9/core/actions/runs/48464390376) verifies one process-wide Group-lifetime authority, one complete candidate batch per epoch, mixed 20/40-member candidates sourced from four Maps, deterministic exclusive `AddOwnership` winners, Bot binding fencing, Partial cancellation, Complete recovery and Group teardown retirement; matching PR-safe public validation is [#48464397150](https://github.com/tyrael9/core/actions/runs/48464397150). This first producer only proposes observed-Bot-victim `AddOwnership`; it neither selects a new target nor executes an action.
- **Addressed Bot receipt/preflight — Phase 5a Trusted-runtime accepted:** `CopyPendingAssignmentsForOwner` returns bounded value rows only for the exact owner GUID and MemberBindingGeneration. The NewEngine host in `PartyBotAI` rechecks Group lifetime, membership, current shared observation, owner binding, assignment identity and a live same-Map victim/subject before reporting Start/InFlight. Trusted [#48473308672](https://github.com/tyrael9/core/actions/runs/48473308672) passed the real-Bot 40-member/four-Map fixture (exact owner, wrong owner, InFlight, transfer cancellation, stale binding and cleanup), plus aggregate Runtime PASS. This proves receipt/preflight, not sustained action execution.
- **7C.5b supported owner-lifecycle boundary — Trusted-runtime accepted:** PartyBotAI polls exact-owner InFlight AddOwnership work, renews a bounded lease, translates Core target death/victim drift into typed terminals and fences stale old bindings. Trusted [#48659714373](https://github.com/tyrael9/core/actions/runs/48659714373) passed pre-Start Reject, lease expiry/reacquisition, late terminal rejection, InFlight 40→39→40 membership retirement/stale terminal/rejoin and real owner-side 5/20/40 scale, with CoreMapLifecycle and aggregate Runtime PASS. The prior `found=0` fixture issue was owner GUID/binding capture after the scale slices, fixed by [20155df](https://github.com/tyrael9/core/commit/20155dfdfd2976b5a9a530ed2ed0325fb1c9f0b7).
- **7C.5c real Core action/result correlation — aggregate Trusted-wrapper accepted:** corrected Trusted [#48713502224](https://github.com/tyrael9/core/actions/runs/48713502224) passed after [bed1645](https://github.com/tyrael9/core/commit/bed1645afac2d58ff48ad133555a4a0ef4bdebaa) refreshed the stale exact Phase 5b runner marker. Real Core Succeeded, prepare-time Failed and victim-drift Interrupted terminals were correlated to exact ActionId/target/spell and Group/Raid AssignmentId/Generation; duplicate replay, wrong-action rejection, FINISHED SpellEvent retirement, no-side-effect checks, preserved InFlight responsibility, F62b, CoreMapLifecycle and the outer Trusted wrapper all passed.
- **7C.6a–7C.6h accepted Heal slices:** additive slot cardinality is pure-contract accepted; 7C.6b value-only healer/health/profile/in-flight observations passed Trusted [#48717535543](https://github.com/tyrael9/core/actions/runs/48717535543) and [#48722139611](https://github.com/tyrael9/core/actions/runs/48722139611); 7C.6c Group-wide coverage production passed Trusted [#48757427271](https://github.com/tyrael9/core/actions/runs/48757427271); 7C.6d exact-owner receipt/live Core preflight passed Trusted [#48843864968](https://github.com/tyrael9/core/actions/runs/48843864968); 7C.6e real Core Heal ActionId/Root Spell/Group terminal passed Trusted [#48879229408](https://github.com/tyrael9/core/actions/runs/48879229408); 7C.6f actual Group-wide producer assigned two distinct same-recipient slots to two Priest Bot owners and completed the first genuine Heal in Trusted [#48884172982](https://github.com/tyrael9/core/actions/runs/48884172982); 7C.6g completed the second genuine Heal with independent ActionId/AssignmentId/Generation, both cross-owner terminal attempts rejected and first-assignment preservation in Trusted [#48937749172](https://github.com/tyrael9/core/actions/runs/48937749172) on [8e4bc89](https://github.com/tyrael9/core/commit/8e4bc89b1990862539456f74c80721749918c492). 7C.6h's 20-member/four-Map two-real-Heal overlap then passed aggregate Trusted #4800, with independent Succeeded terminals, cross-owner rejection, per-assignment preservation, CoreMapLifecycle and outer Runtime PASS. Remaining 7C.6 gaps are genuine assignment Failed/Interrupted Core terminals (7C.6i; simulator-only fixture fix ef78398 is under Trusted #4842 after PR-safe #4843 passed) and stale-terminal rejection after Bot rebind (7C.6j). Priest remains unregistered until production threat/proc impact is Complete.
- **Remaining migration gaps:** `PartyCoordinatorRegistry` remains keyed by `(groupId,mapId,instanceId)` and its snapshots/reservations/encounter data are local observation/execution partitions. HealReservation and CC/Interrupt/Dispel reservations/actions have not yet been migrated to the process-wide authority. Raid-wide mechanic ownership, spatial/GameObject assignments and encounter-specific strategies remain future work. These local caches are not independent tactical authorities.

The architecture invariant remains unchanged: one complete Group/Raid owns one tactical domain and one assignment namespace; Maps and subgroups are only data/ownership partitions. Preserve owning-Map execution and value-only cross-Map exchange. Healing remains additive per recipient and single-owner only per exact assignment slot. Aggregate 7C.6h passed Trusted #4800 with two genuine Root Core Heals and independent Group assignment terminals. The 7C.6i diagnostic Trusted #4828 run failed before Root Spell binding because the target was full health at live Heal preflight stage 3; simulator-only ef78398 re-injures it before each negative attempt. PR-safe #4843 passed public checks and Trusted #4842 is still running. Proceed to 7C.6j stale-terminal rejection after Bot MemberBindingGeneration rebind only after 6i acceptance; incomplete or stale evidence remains fail-closed.

## Implementation status update — 2026-12-12 PT

**7C.6f — Trusted runtime accepted:** [#48884172982](https://github.com/tyrael9/core/actions/runs/48884172982) on [cc3d4ed](https://github.com/tyrael9/core/commit/cc3d4edab7229072dc81dffd55e645e2f28456ad) validated the real Group-wide Heal candidate producer in a 40-member/four-Map Raid, additive same-recipient slots with distinct Priest Bot owners, one genuine Core Heal/Succeeded terminal, and preservation of the second Assigned slot. The Trusted build, pure tests, simulator and aggregate Runtime PASS succeeded. This did not yet establish two real casts or 20-member Heal overlap.

**7C.6g — second real Group-wide Heal execution accepted at aggregate Trusted-runtime scope:** commit [8e4bc89](https://github.com/tyrael9/core/commit/8e4bc89b1990862539456f74c80721749918c492) passed Trusted [#48937749172](https://github.com/tyrael9/core/actions/runs/48937749172). The 40-member/four-Map Core-backed fixture executed the second exact-owner Priest Bot assignment on its owning Map, dispatched a separate Root Core Heal, observed the actual health gain and Mana spend, and matched the second ActionId/AssignmentId/Generation to its Group Succeeded terminal. Both cross-owner terminal attempts were rejected and the first healer's successful assignment remained intact (ownerStarted=1, actionDispatched=1, exactCoreSpellBound=1, healEffect=1, succeededTerminal=1, crossOwnerRejected=1, firstAssignmentPreserved=1). The full ARM64/Vanilla 5875 build, pure tests, report collector, harness, Core-backed simulator and outer Runtime PASS succeeded. PR-safe [#48937753548](https://github.com/tyrael9/core/actions/runs/48937753548) passed public build/pure/harness validation; the secret-backed runtime was correctly skipped by policy. This accepts the second real cast at the 40-member/four-Map fixture boundary only; it does not close 20-member overlap, genuine Group Heal Failed/Interrupted terminals or stale-terminal fencing after Bot MemberBindingGeneration rebind. No Core cast-safety gate was relaxed. Priest remains test-only/unregistered pending production Heal threat/proc closure.

**7C.6h — aggregate Trusted-runtime accepted (refreshed 2026-12-12 PT):** Trusted push [#4800](https://github.com/tyrael9/core/actions/runs/49021488999) on code head [231fa4a](https://github.com/tyrael9/core/commit/231fa4acd2263c24f1b6be861b2da9cd7a23bc97) passed the full Linux ARM64 / Vanilla 5875 build, pure Engine tests, report collector, simulator harness syntax, trusted fixture-secret preflight, Core-backed simulator, CoreMapLifecycle, GDB/timeout and outer Runtime PASS. The simulator reported `passed=1 exitCode=0`; the 20-member/four-Map dual-Root-Heal producer/core overlap passed with two separate ActionId/AssignmentId/Generation Succeeded terminals, cross-owner rejection, assignment preservation and finished SpellEvent reaping. F66e emitted its own PASS with `miss=0`, 18 HP damage and 18 ThreatManager delta, exact `threatParity=1`, shared SpellEntry restoration and cleanup; F66g, F66h, Mind Flay cancellation and F58q refresh gates also passed. The previous #4798 failure was solely the outer runner's transient `targetProcessed=1` assertion; test-only [231fa4a](https://github.com/tyrael9/core/commit/231fa4acd2263c24f1b6be861b2da9cd7a23bc97) corrected it without weakening landed-impact/threat/cleanup requirements. PR-safe [#4801](https://github.com/tyrael9/core/actions/runs/49021493167) passed public validation and skipped the private runtime by policy. **7C.6h is accepted at the aggregate Trusted-runtime boundary.**

**Current next execution — complete 7C.6i Trusted validation, then implement 7C.6j:** The 7C.6i pre-dispatch failure was diagnosed from Trusted [#4828](https://github.com/tyrael9/core/actions/runs/49023896588): both attempts were correctly rejected at live Heal preflight stage 3 because the fixture recipient was already full health (1717/1717) after the successful 7C.6g Heal. The test then stopped before Root Spell binding; this was a fixture setup defect, not a Core Failed/Interrupted callback defect. Commit [ef78398](https://github.com/tyrael9/core/commit/ef78398cebb824a1d932011267b38f3d3c65d69b) fixes only the simulator fixture by restoring an explicitly injured recipient before each negative attempt and refreshing the Map-owned observations; production Heal gates remain unchanged. PR-safe [#4843](https://github.com/tyrael9/core/actions/runs/49025230636) passed the full public ARM64/Vanilla 5875 build, pure Engine tests, report collector and harness syntax. Trusted [#4842](https://github.com/tyrael9/core/actions/runs/49025225590) has passed build, pure tests, report collector, Configure and harness/secret preflight and is currently running the Core-backed simulator; **7C.6i remains pending until the Trusted simulator, cleanup/GDB wrapper and aggregate Runtime PASS all succeed.** After acceptance, prove that the actual pre-rebind Heal terminal cannot modify a new assignment after the same Bot GUID receives a newer MemberBindingGeneration (7C.6j). Keep one complete Group/Raid authority and owning-Map execution. Preserve LOS, range, audited spell profile, cooldown, GCD, power and exact-owner checks; do not register Priest production healing until direct-Heal threat/proc closure is Complete.