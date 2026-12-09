# Group/Raid Observation and Assignment Contract

Status: normative implementation contract, refreshed 2026-12-09 PT. This document defines the architecture and staged implementation boundary for one complete Core Group/Raid tactical domain.

**Predecessor gate accepted:** Trusted [#48218655598](https://github.com/tyrael9/core/actions/runs/48218655598) on [d7fc17a](https://github.com/tyrael9/core/commit/d7fc17aae68d176d07fd9aae6d26960e20af9199) passed the F42 positive Minor Healing Potion path (Spell 439 Succeeded child, exact correlated ItemDestroyed mutation 1→0, item absent, aggregate root closed and no pending use), zero-charge rejection, multi-slot aggregation and real delayed Brimstone/Fireball cancellation before and after Core's charge mutation. F66m passed every Polymorph action marker, including actual Aura application, competing-owner rejection, late-CC denial without side effects, exact reservation release and cleanup. The same Trusted run reported CoreMapLifecycle=1, simulator passed=1/exitCode=0, GDB inferior exit 0, GDB/timeout wrapper exit 0 and final aggregate Runtime PASS. This closes the F42/F66m prerequisite and opens Phase 1.

**Phase 1 slice 1 implemented; fresh CI validation pending:** Group/Raid Contract Phase 1 slice 1 is implemented in GroupRaidContract.h: value-only GroupIdentity, MembershipGeneration, EncounterIdentity, ObservationEpoch, AssignmentId and AssignmentGeneration; typed Unknown/Partial/Complete observation completeness; monotonic observation cursor; deterministic assignment transitions with transfer-generation fencing, stale-event rejection, idempotent terminal handling and wrap-safe expiry. Six pure regression tests are registered in the existing PartyBotEngine test suite. This slice does not collect the complete roster, aggregate cross-Map observations, or create the global runtime Assignment authority. No combat mechanics or HealReservation/CC/Interrupt/Dispel migration is part of Phase 1.

## 1. Non-negotiable model

One complete Core Group is one tactical domain, whether its current roster is a five-player party, a 20-player raid or a 40-player raid.

- One Group/Raid observation context describes every member, including human Players and Bots in every subgroup.
- One Group/Raid assignment authority arbitrates shared targets, responsibilities, reservations and mechanic work.
- Each Bot has its own local executor and action lifecycle, but cannot independently choose a competing tactical plan, owner, target or responsibility outside the assignments it receives.
- Subgroup IDs are descriptive game metadata. They may be inputs to a verified Vanilla rule (for example, a party-limited spell), but never create a separate planner, coordinator or ownership namespace.
- Map/instance partitions may collect observations and execute Core actions on their owning map thread. They are data/ownership boundaries, not tactical boundaries.
- Five-member tests remain fast regression fixtures. Product-scope contract acceptance includes mixed human/Bot rosters at 20 and 40 members.

The first Group/Raid contract milestone is foundational infrastructure, not a new boss action. Do not expand Interrupt/Dispel execution, HealReservation integration or encounter-specific mechanics ahead of this contract.

## 2. Identity and generations

The global context must distinguish the lifetime of a Group from the lifetime of its membership and encounter:

- GroupIdentity: Core Group ID plus a generation that changes when the Group is recreated or its identity is otherwise invalidated.
- MembershipGeneration: monotonically advances for authoritative roster changes (join, leave, removal, relevant reconnect/rebind). A snapshot or assignment created for an older generation cannot silently apply to a newer roster.
- EncounterIdentity: Group identity plus encounter ID/generation and the active instance/map topology relevant to that encounter.
- ObservationEpoch: monotonically advances for accepted observation publications. It is not a substitute for MembershipGeneration or EncounterIdentity.
- AssignmentId and AssignmentGeneration: stable identity for a responsibility and a generation that changes on ownership transfer or materially changed assignment.

All IDs crossing map threads are scalar/value identities (GUIDs, IDs, enums, timestamps, bounded arrays). No Core object pointer, iterator, reference or map-owned container may cross a map-thread boundary.

A GUID alone is not sufficient authority. Every assignment must be scoped to the Group generation and, when encounter-specific, the encounter generation. Map/instance identity is additionally checked by the executing adapter.

## 3. Group roster observation

The roster is the authoritative membership view, separate from the subset currently eligible to act in an encounter. Each member record must represent, with explicit known/unknown values where applicable:

- GUID and participant kind (human Player or Bot);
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

## 6. Global assignment authority

Only the Group/Raid assignment authority may create, renew, replace, transfer or release a shared assignment. Its namespace is the complete Group generation, not (Group, subgroup), (Bot, map) or a local PartyCoordinator instance.

An assignment record must carry at least:

- GroupIdentity, MembershipGeneration and optional EncounterIdentity;
- AssignmentId and AssignmentGeneration;
- typed responsibility (initial categories include primary target, add ownership/peel, DPS assist target, healer responsibility, CC, interrupt, dispel and encounter mechanic);
- owner GUID and owner kind (human-observed contribution or Bot execution assignment);
- subject/target GUIDs and any anchor/reference GUIDs;
- required capability/role constraints and action-family constraints;
- source ObservationEpoch and the exact preconditions used for assignment;
- state, priority, exclusivity/capacity and deterministic tie-break data;
- creation/renewal/expiry times and transfer/release reason.

A human-observed contribution is not a Bot assignment and is not an instruction accepted by a human. It is evidence that an objective is in progress or satisfied. The authority can use it to avoid assigning duplicate work to a Bot, but only authoritative observation can advance that contribution's state.

For exclusive work, at most one live owner exists for a given assignment key across all subgroups. Multi-actor responsibilities must declare capacity and distinct slots explicitly; they must not emulate exclusivity with several local leases.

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
2. No subgroup, Bot or map-local collector can independently grant shared assignment ownership.
3. Every human and Bot member is represented in the complete roster, including unavailable members with explicit state.
4. Subgroup reordering does not change global assignment results unless a verified game rule makes subgroup relevant.
5. An observed human Main Tank or mechanic contribution prevents duplicate Bot assignment when the evidence is complete and fresh.
6. An exclusive target/mechanic responsibility has at most one live owner across all subgroups.
7. Assignment transfer is generation-safe; delayed predecessor events cannot release successor work.
8. Incomplete/stale data is Unknown, not absence or permission.
9. Each Bot's Core action executes on its owning map thread and revalidates the global assignment immediately before side effects.
10. No Core pointers cross map threads; queues, caches, messages, reservations and traces are bounded.
11. Replaying the same observation and event sequence is deterministic and idempotent.
12. The same semantics hold for 5-, 20- and 40-member Groups.

## 10. Implementation and acceptance sequence

F66m remains the immediate predecessor gate and must first achieve aggregate Trusted Core-runtime acceptance. No later mechanic/action milestone can substitute for that result.

After F66m:
1. **Contract types and pure state machine:** introduce GroupIdentity, MembershipGeneration, ObservationEpoch, EncounterIdentity, AssignmentId/Generation, typed completeness and assignment state/result types. Add deterministic pure tests for identity drift, Unknown, generation transfer, duplicate/out-of-order observations, idempotency, expiry and stale terminals.
2. **Complete Group roster collection:** observe human and Bot members across every subgroup, including unavailable members and explicit metadata provenance. Validate 5/20/40 roster cardinalities and stable identity under subgroup reorder.
3. **Observation aggregation:** publish map-local value partitions and reduce them into one Group/Raid observation. Test membership and map/instance transitions, stale and missing partitions, cross-map safety and bounded scheduling.
4. **Global assignment arbitration:** move target/add and responsibility ownership behind the one Group authority. Test cross-subgroup competition, human Main Tank evidence, human-observed work, owner transfer, stale terminal and reconnect/death/despawn cleanup.
5. **Bot execution adapter:** consume addressed assignments only, enforce final map-thread preflight, and return exact generation-correlated Core terminals. A local executor cannot create alternative shared plans.
6. **Scale acceptance:** retain the existing five-member scenes as regression tests; add 20- and 40-member mixed human/Bot tests for roster completeness, cross-subgroup exclusivity, reassignment and bounded CPU/memory/update/trace cost.

Only after these contracts pass should follow-on slices integrate HealReservation with the global authority, add Interrupt/Dispel/CC mechanic execution beyond the bounded F66m proof, implement hard mechanic constraints/spatial tactics/GameObject interaction, and then add encounter-specific strategies such as Zul'Gurub. Do not turn the 5-member fixture into an intermediate product architecture or implement encounter mechanics ahead of global observation and assignment semantics.

## 11. Explicit non-goals for the contract milestone

- No new production combat strategy or class rotation.
- No production registration of F66m's test-only Polymorph action.
- No Interrupt/Dispel execution or expansion of spell-effect admission scope.
- No HealReservation policy rewrite or weakened healer safety.
- No boss-specific Zul'Gurub implementation.
- No independent subgroup planners or map-local assignment authorities.
- No manual test-realm dependency, merge, image publication or deployment authorization.

The contract milestone is accepted only when its pure, Core-backed and scale-specific assertions all pass at their stated evidence levels. A five-member runtime pass alone cannot establish Group/Raid-wide support.

## 12. Current source gap map (audited 2026-12-08)

The existing implementation is useful input to the migration, but it does not yet satisfy this contract:

- `PartySnapshot` currently carries scalar `groupId/mapId/instanceId/epoch/capturedAtMs`, member/companion/hostile vectors and a hostile-scan completeness flag. It has no Group generation, MembershipGeneration, ObservationEpoch with cross-partition ordering, subgroup identity/provenance or field-family completeness for the full roster.
- Core `Group::MemberSlot` already exposes value metadata for every roster slot: GUID, name, subgroup index (`group`) and assistant flag. `Group` also exposes the member-slot list, member count, subgroup lookup, and the Vanilla bounds of 40 raid members / 8 subgroups. This is enough to seed a roster-identity record without dereferencing a foreign-map Player object; the current `PartySnapshotBuilder` does not copy the subgroup or assistant fields into the snapshot.
- `PartySnapshotBuilder.cpp` enumerates `Group::MemberSlots`, then resolves each member only through the current `Map::GetUnit(guid)`. Members not resolvable on that Map are omitted from the `members` vector. This is a same-map actor/encounter observation partition; it is not a complete roster observation. The builder must not be widened by dereferencing foreign-map Player pointers from another Map thread.
- The current member vector carries value fields for members that are live/resolvable on the builder's Map, and derives `isPlayerBot` from the local CombatBot AI. It does not preserve unavailable/out-of-shard members as roster entries with explicit availability/Unknown state, and the current member record does not carry subgroup metadata. The first observation slice should keep roster identity and per-map live-state projections as separate collections.
- `PartyCoordinatorRegistry` is explicitly keyed by `(groupId,mapId,instanceId)`. Its coordinator owns local snapshots, reservations, encounter IDs and hostile leases. Its encounter identity currently records Group ID plus one map/instance, and reconciliation rejects snapshots from another shard. This is valid map-thread ownership for local collection/execution, but it is not the required global assignment authority.
- Existing hostile lease IDs and action IDs already provide useful stale-terminal protection within their bounded scopes. They are not substitutes for Group generation, membership generation, a global assignment namespace or cross-shard atomic ownership transfer.
- Existing F64 target/add leases, F66l action-scoped control reservations and Phase 6 HealReservation primitives should be treated as migration inputs. Do not duplicate their policy or introduce parallel ledgers; reconcile them behind one Group-wide authority after the observation and assignment contract has landed.

The first code change after F66m must therefore be additive and value-oriented: define the typed Group/observation/assignment identities and pure deterministic state machine without changing the current shard's Core object access. Next, add complete roster/partition collection and reduction; only then move shared ownership state behind the Group authority. Preserve the existing local Map-thread executor boundary throughout.
