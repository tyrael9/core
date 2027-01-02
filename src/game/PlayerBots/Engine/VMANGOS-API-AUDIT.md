# vMaNGOS API and update-context audit

## Baseline inspected

Repository: tyrael9/core, based on vmangos/core.
Implementation branch: work/partybot-engine-foundation.
Pinned deployment Core revision: 0e3ff01e76d4758e8a7c3108b2717cc785ed56fa.
Client: Vanilla 1.12.1 / build 5875.
Language: C++14.

This audit records existing APIs and integration seams; it is not yet a complete implementation specification.

## 1. Existing PartyBot update lifecycle

### Update cadence

PartyBotAI::UpdateAI(uint32 const diff) is the host update method. It advances m_updateTimer and returns until the timer passes. It then resets the timer to PB_UPDATE_INTERVAL (1000 ms) and begins a DecisionTrace tick. The constructor initially sets the timer to 2000 ms.

The method handles initialization, owner/group availability and reconnect grace, battleground/taxi handling, crowd-control/death recovery, current casts, food/drink, follow/teleport, out-of-combat behavior, target acquisition, movement/follow and finally combat behavior.

### Exact update call chain verified

1. MapManager::Update schedules one DoUpdate task for each active instance Map object.
2. Map::DoUpdate calls Map::Update.
3. Map::UpdatePlayers iterates that map's player references and calls WorldObject::UpdateHelper::UpdateRealTime.
4. UpdateHelper invokes the virtual WorldObject::Update on the Player object.
5. Player::Update calls Unit::Update, then invokes m_AI->UpdateAI(p_time) when an AI is attached.
6. PartyBotAI::UpdateAI therefore runs as part of that Player's map update task.

Map::UpdatePlayers is called twice during Map::Update. PartyBotAI's ShortTimeTracker throttles its decision work to approximately one-second intervals, so not every player update produces a PartyBot decision tick.

### Narrow combat seam

PartyBotAI::UpdateAI performs lifecycle and target/follow work. When the bot is in combat, or a healer is supporting same-map party combat, it calls PartyBotAI::UpdateInCombatAI(). That method currently handles tank assist/taunt, marked CC and dispels, then switches to per-class combat methods. UpdateOutOfCombatAI separately handles resurrection, CC/dispel and per-class out-of-combat behavior.

The first engine integration should preserve PartyBotAI::UpdateAI and intercept only deliberately migrated domains from UpdateInCombatAI. Tank-assist/taunt, CC and dispel must each be explicitly assigned to Legacy or Strategy; two decision authorities must never issue competing GCD actions.

## 2. Party and target APIs verified

Source files: src/game/PlayerBots/PartyBotAI.h/.cpp, src/game/Objects/Player.h, src/game/Group/Group.h, src/game/Maps/Map.h.

Verified APIs:
- Player::GetGroup() returns the current Group pointer.
- Group::GetFirstMember() returns a GroupReference iterator; source uses itr->getSource() to resolve a Player.
- Group::IsMember(ObjectGuid) checks whether a GUID remains in group member slots, including offline member slots.
- Group::GetLeaderGuid() returns the current leader GUID.
- Group::GetId() returns the group's runtime/database ID.
- Group::GetTargetWithIcon(RaidTargetIcon) returns the GUID associated with a raid target icon.
- Map::GetUnit(ObjectGuid) resolves a Unit on the current map; its declaration warns it should be used for objects on that map.
- Player::GetMap() and map/instance identity are available to scope party observations.

Group::Create assigns m_Id through ObjectMgr::GenerateGroupId(). Battleground groups have no normal persisted group ID (m_Id remains 0); the new coordinator should not use this path for battleground groups. A practical in-memory shard key is (group ID, map ID, instance ID), with group ID 0 excluded.

Implementation rule: snapshots and reservations store GUIDs and scalar facts. Resolve GUIDs against the current map immediately before executing an action. Never retain GroupReference, Unit* or Player* across update epochs.

## 3. Hostile and threat APIs verified

Source files: src/game/Objects/Unit.h and src/game/Threat/ThreatManager.h.

Verified Unit APIs:
- Unit::GetAttackers() returns a const AttackerSet reference containing units currently attacking this unit.
- Unit::GetVictim() returns the unit this unit is currently attacking.
- Unit::GetThreatManager() exposes the Unit's ThreatManager.
- Unit::GetAttackerForHelper() can return the current victim or an attacker.

Verified ThreatManager/HostileReference APIs:
- ThreatManager::getThreat(Unit*, bool) reads threat for a unit and optionally searches the offline container.
- ThreatManager::getThreatList() returns the active online ThreatList; the offline container is private.
- ThreatManager::getCurrentVictim() returns the current hostile reference.
- HostileReference exposes `getThreat()`, `getUnitGuid()`, `isOnline()`, `isAccessable()`, `getTarget()`, `getSource()` and `next()`.
- Unit::GetHostileRefManager() exposes the unit-side `HostileRefManager`; its `getFirst()` chain links every hostile source that currently holds a threat reference to the unit.
- `HostileReference::getSource()->getOwner()` resolves the hostile source Unit; `ThreatManager::getThreat(Unit*, true)` includes offline references.
- `HostileRefManager::threatAssist` divides the supplied amount by the reference count unless `pSingleTarget` is set, then calls `addThreat(..., isAssistThreat=true)` for every linked hostile source. Healing/assist impact therefore spans the entire member-side reference list, not just the current attacker. Stage F12 runtime CI `#44215877767` proves PartySnapshotBuilder discovers a hostile through this member-side list after it has switched its victim to an outside-Group unit, and also copies the Tank's reference after Core moves it to the offline threat container (`getThreat(tank, false) == 0`, `getThreat(tank, true)` retains the value). `getThreat()` returns the reference's current threat value, including any temporary threat modification currently applied by taunt. `isOnline()` and `isAccessable()` are distinct: the header documents cases where a target is online but inaccessible to melee movement while still attackable by range.

`Unit::CanReachWithMeleeAutoAttack(Unit const*)` is a public Core API. The implementation delegates to `CanReachWithMeleeAutoAttackAtPosition` and uses the hostile's combat reach, target combat reach, `BASE_MELEERANGE_OFFSET`, minimum `ATTACK_DISTANCE`, leeway and melee Z reach. PartySnapshotBuilder now calls this API on the hostile Creature for each online threat reference and copies only the resulting boolean; Stage F11 runtime CI validates both true and false cases.

`ThreatManager::getHostileTarget()` updates the threat container and calls `ThreatContainer::selectNextVictim(attacker, currentVictim)`. The container sorts references by descending threat. The selector validates attack targets, immediately aborts selection for a target outside the threat area, and makes a first pass that skips low-priority targets (melee-school immune, secondary threat target and certain immobilized/chase-distance cases), followed by a fallback pass that allows those targets. Relative to a valid current victim, the top eligible challenger must exceed 1.3 times current threat to switch regardless of range, or exceed 1.1 times current threat while `CanReachWithMeleeAutoAttack(challenger)` is true. Both comparisons are strict `>` checks. If the current victim is invalid/removed or no longer eligible, this threshold comparison may not apply.

Threat-based tank decisions must use the actual hostile creature's threat list and distinguish offline/inaccessible references. Do not infer threat rank solely from current victim, and do not reimplement Core's entire victim selector in PartyBotEngine.

## 4. Spell eligibility and execution APIs verified

Source files: src/game/PlayerBots/CombatBotBaseAI.h/.cpp, src/game/Spells/Spell.h and PartyBotAI.

Existing public CombatBotBaseAI methods include CanTryToCastSpell(Unit const*, SpellEntry const*) const, DoCastSpell(Unit*, SpellEntry const*) -> SpellCastResult, heal/dispel target selection and validation helpers.

CanTryToCastSpell currently checks casting prevention, spell readiness, GCD, caster/target aura-state requirements, power cost, target spell immunity, shapeshift restrictions, duplicate aura application and min/max range.

It is not a complete universal target validator: line of sight, friendly/hostile relationship, encounter safety, CC reservations and effect-specific target restrictions remain explicit action checks or are validated by the spell system.

DoCastSpell is the existing execution authority. It sets facing/target, removes mount aura when needed, calls Player::CastSpell and returns the actual SpellCastResult. That result is authoritative. A candidate target or successful eligibility check must never be reported as a successful cast.

The existing code also uses SpellEntry::IsTargetInRange and Player::IsWithinLOSInMap for specific actions. Include these where appropriate rather than assuming CanTryToCastSpell covers them.

## 5. Movement, attack and action-adapter APIs verified

Source files: src/game/Movement/MotionMaster.h and PartyBotAI.cpp.

Existing methods include Player::Attack(Unit*, bool), PartyBotAI::AttackStart(Unit*), MotionMaster::MoveChase, MoveFollow, MovePoint, MoveDistance and MoveIdle, plus Player::StopMoving and MotionMaster::Clear.

### MoveDistanceAction — F43 sixteenth adapter (trusted runtime passed 2026-11-22)

Core MotionMaster::MoveDistance(Unit const*, float) computes a target-relative near point, rejects transport, destinations more than ten yards above the mover, destination LOS failure, zero-distance movement, PathFinder PATHFIND_NOPATH and non-normal shortcuts, then pushes DISTANCING_MOTION_TYPE. Core's MotionMaster stack semantics deliberately preserve a current Chase/Follow under Distancing and restore that exact generator when Distancing expires; this is distinct from ordinary targeted-generator expiry. The generic adapter requires a live current victim and a matching current Chase or party Follow backed by a current online/alive snapshot member. Trusted simulator #44998862867 (https://github.com/tyrael9/core/actions/runs/44998862867) proves Follow and Chase stack preservation/restoration, combat/threat state preservation, unrelated Point and victim-race rejection, cleanup and final Runtime PASS; PR ARM64 build #44998866883 (https://github.com/tyrael9/core/actions/runs/44998866883) passed.

### Own-cast cancellation — seventeenth adapter trusted-runtime validated

The adapter uses `SpellCaster::GetCurrentSpell(CurrentSpellTypes)` and the value-only root correlation already carried on Core `Spell` objects. `PartySnapshotBuilder` now copies the current Spell's Engine action ID, encounter ID, trace target GUID and Engine-origin bit alongside its existing spell ID/state/container/Unit-target GUID. `CancelOwnCastAction` accepts only Generic or Channeled slots and requires exact equality against the live Spell's caster, spell ID, current slot, action ID, encounter ID, trace target and Unit-target GUID. The candidate is actor-only: the cast target is an expected identity fact, not a resolver target, so a stale/missing healing target cannot redirect or prevent cancellation of the bot's own cast.

Execution calls only `SpellCaster::InterruptSpell(slot, true)`. This canonical Core method calls `Spell::cancel()`, handles re-entrant cancellation, and clears the current-slot reference. The adapter never stores a Spell pointer in snapshots/candidates/queues, never calls `Spell::cancel()` directly and verifies after return that the original action ID is no longer current. The trusted real-Core Player fixture starts two successive casts of the same spell and proves an old snapshot rejects the replacement action ID; a matching fresh snapshot cancels only the exact root, reports one Interrupted terminal and applies no heal or mana effects. A repeated stale request after completion is rejected. The threat estimator returns NoThreat only for PREPARING; DELAYED and CASTING remain Unknown and Engine arbitration rejects both. The fixture drives Fireball (133) into DELAYED through normal Core cast timing, records the Engine rejection, then invokes the wrapper in isolation to verify the exact Interrupted terminal and suppression of the later projectile impact. It also drives Mind Flay (15407) through SpellEvent into CHANNELED/CASTING, records the Unknown-threat Engine rejection, and invokes the wrapper in isolation to verify the matching Interrupted terminal, cleared channel slot and UNIT_CHANNEL_SPELL, removal of the caster-owned target aura and no further ticks. Live preflight also compares exact Core Spell state with snapshot state, rejecting stale transitions between estimate and execution. The fixture summary reports all PREPARING, replacement, DELAYED, CHANNELED, fail-closed, terminal, effect, aura and cleanup assertions as 1; trusted push [#45063532285](https://github.com/tyrael9/core/actions/runs/45063532285) reached final Runtime PASS (artifact [#931b5e3](https://github.com/tyrael9/core/actions/runs/45063532285/artifacts/14770955128)), and matching PR ARM64 [#45063539061](https://github.com/tyrael9/core/actions/runs/45063539061) passed. The adapter remains deliberately unregistered.

Movement needs its own arbitration lane. A mechanic escape or forced reposition must not be canceled by routine chase/follow/facing behavior. Do not assume a Move* request succeeded merely because it was issued.

### F39 typed movement terminal implementation

The Engine-only `MotionMaster::MovePointForEngine` entry point carries action/encounter IDs and destination tolerance into `PointMovementGenerator<Player>`; ordinary `MovePoint` and legacy `PlayerAI::MovementInform` remain unchanged. `Update()` records natural spline completion. `Finalize()` emits `Reached` only when the final finite 3D distance is within tolerance, `Interrupted` on forced cleanup/cancellation and `Failed` if the spline naturally completes outside tolerance. PartyBotAI forwards the value-only result to the Engine's bounded event ledger and typed continuation source. Pure tests cover late registration and rejection of both Interrupted and Failed terminals when Reached is required; trusted Push CI #44795113292 proves natural arrival, continuation dispatch and forced ClearType interruption in the real Core Player fixture.

### F40 item-use lifecycle audit

`WorldSession::HandleUseItemOpcode` validates the item-use request and can bind the item before spell preparation. `Player::CastItemUseSpell` creates one Spell per valid ON_USE item spell slot; later slots are triggered and invalid spell IDs are skipped. Thus one item-use request fans out into multiple Spell lifecycles. `Spell::IsCastByItem()` exposes only a boolean, while `m_CastItem` is private and the existing PlayerAI observer has no cast-item GUID/root-request correlation. `TakeCastItem` can decrement charges or destroy expendable items at different points for delayed and immediate spells; `TakeReagents` may clear the cast item when it is also a reagent. A Spell terminal, effect application, charge mutation and item destruction are distinct outcomes. A future aggregate must carry root item-use identity plus per-spell child results and separately observe item mutation; no item-use aggregate source is implemented.

## 6. Map update and threading observations

Source files: src/game/Maps/MapManager.cpp, src/game/Maps/Map.cpp, src/game/Maps/Map.h, src/game/Objects/Object.h and src/game/Objects/Player.cpp.

MapManager::Update constructs one DoUpdate task for each active instance Map object and submits those tasks to the instance thread pool. Different instance maps can update in parallel. Each task calls DoUpdate on its own Map object, which calls Map::Update.

Map::UpdatePlayers iterates the map's player references, creates a WorldObject::UpdateHelper for each Player and calls UpdateRealTime. UpdateHelper invokes the virtual object's Update method. Player::Update calls Unit::Update, then m_AI->UpdateAI(p_time), on that map update path.

Consequences:
- PartyBots in the same Map object execute in that map's update task.
- Different maps/instances may update in parallel.
- Coordinator state must be sharded by group identity plus map/instance identity.
- Do not add global static mutable party state or share raw pointers across map shards.
- Map::UpdatePlayers runs twice per Map::Update; PartyBotAI's independent one-second timer means bots may tick at different offsets.
- Snapshot cache epoch/expiry and reservation expiry must be explicit.

### Group roster read/write safety verified

The pinned Core explicitly documents the packet-thread contract in src/game/PacketProcessing.h:

- PACKET_PROCESS_MAP is safe to read and iterate Groups, but unsafe to write Groups.
- PACKET_PROCESS_GROUP is an alias of PACKET_PROCESS_WORLD and is allowed to read/modify/add/remove Groups.
- Group opcodes such as CMSG_GROUP_INVITE and CMSG_GROUP_ACCEPT are registered with PACKET_PROCESS_GROUP in src/game/Server/Protocol/Opcodes.cpp.
- Map::ProcessSessionPackets uses MapSessionFilter for map/spell/movement processing; group mutation handlers are not assigned to those map packet classes.
- World::UpdateSessions processes world packets before sMapMgr.Update schedules the map tasks.

This resolves the earlier concern for the normal group packet path: Group roster writes are serialized in the World packet phase, while map tasks may safely read/iterate Groups. PACKET_PROCESS_ASYNC can overlap map updates, but group mutation opcodes are classified as PACKET_PROCESS_GROUP, not ASYNC.

Phase 2b now uses that boundary directly: `MapManager::Update()` runs on the World thread after session/group packet processing and delayed Player teleports, then copies the complete `Group::GetMemberSlots()` values (GUID/name/subgroup/assistant plus Group lifetime identity) into `GroupRosterRegistry` before `asyncMapUpdating = true` and parallel `Map::DoUpdate()` fan-out. The registry publishes only value-owned `GroupRosterObservation` / `GroupRosterCursor` data; it never stores `GroupReference`, Player or Unit pointers. `PartySnapshot` copies the current GroupIdentity and full static roster cursor.

The implemented `PartySnapshotBuilder` still resolves live Unit state through the owning `Map::GetUnit()` and includes only current-map/current-instance players; these dynamic `members` values and hostile/threat observations remain a Map-local partition. It does not attempt foreign-Map Player access. PartyBotAI calls `PartySnapshotBuilder::GetOrBuild` from the NewEngine map-thread update path before `ExecuteDecisionCycle`; the five-Player Core fixture validates the existing local snapshot behavior. Trusted runtime additionally tests that two real Core Group objects receive distinct nonzero lifetime generations, but does not execute a full live ObjectMgr-to-registry/20-40-member cross-Map collection fixture.

This conclusion relies on preserving the Core packet-processing classifications. If a future change reclassifies group mutation handlers as MAP or ASYNC, the snapshot safety contract must be revisited.

## 7. Build integration and tests

New game source files are registered in src/game/CMakeLists.txt. Every new Engine .cpp must be added there.

The repository has no dedicated game unit-test target. A standalone C++14 harness under Engine/tests covers pure policy/queue/coordinator semantics. Separately, the opt-in headless simulator constructs real pinned-Core Maps, Players, Groups, Creatures, spells, threat references and movement generators on disposable schemas; it verifies the production snapshot builder and selected Core integration paths. These fixtures are not authenticated production PlayerBots or live-realm tests.

## 8. Current reusable seams

- PartyBotAI::TraceDecision / DecisionTrace.
- PartyBotAI::GetRole and class/role classification helpers.
- PartyBotAI::GetMarkedTarget, SelectPartyAttackTarget and CombatBotBaseAI target validation.
- CombatBotBaseAI::CanTryToCastSpell and DoCastSpell.
- PartyBotAI::UpdateInCombatAI as the narrow integration point.
- Group/Map GUID resolution, Unit::GetAttackers and ThreatManager.

These are integration seams, not a reason to keep old class routines as the main decision engine.

## 9. Remaining action-adapter audit

The earlier Group roster serialization, same-map GUID resolution, hostile reference discovery, offline threat reference handling and PartySnapshotBuilder cache/lifecycle prerequisites are now implemented and covered by Core fixtures. They are no longer blockers for the first generic adapter.

Remaining audit work is action-specific:

- Spell heal, taunt, interrupt, CC, dispel, resurrection and AoE must each prove exact target relation, target state, range, LOS, immunity/control, resource, GCD/cooldown and resulting Core outcome.
- Threat estimates must remain fail-closed until the complete set of Core side effects, recipient fan-out, SpellScript/AuraScript/proc and triggered effects is enumerated. Current component parity fixtures do not make whole-action forecasts complete.
- Player point movement now has a typed terminal source on the opt-in `MotionMaster::MovePointForEngine` path. Natural spline completion plus destination tolerance emits Reached; forced cleanup emits Interrupted; natural completion outside tolerance emits Failed. Legacy MovePoint and MovementInform semantics remain unchanged. F39 pure and real-Core regressions are recorded in ROADMAP.md and TESTING.md.
- F40 completes the item-use lifecycle audit and proves one immediate potion consumption plus zero-charge rejection in the real Core simulator. A typed aggregate source for multi-spell fan-out, delayed impacts, cancellation and separately observed item mutation remains unimplemented.
- `MotionMaster::MovementExpired(false)` expires the active generator through Core's direct or deferred update-safe path, calls `Finalize`, deletes dynamic generators, and preserves the base generator without resetting it. For a top targeted generator, Core also removes stored lower CHASE/FOLLOW generators as part of its existing targeted-movement cleanup; non-targeted movement entries remain. By contrast, `MotionMaster::ClearType` finalizes and erases matching entries but currently does not delete dynamic generators, so new adapters must not use it for allocated movement generators. `StopFollowingAction` checks that the current native FOLLOW generator and target GUID match its value snapshot before calling `MovementExpired(false)`.
- Complete source/destination map and instance lifecycle closure remains open for all production teleport/script paths.
- Preserve the Core packet-processing classifications that make Group roster reads safe from map tasks; revisit the snapshot contract if group mutation opcodes are reclassified.

## 10. Role and target snapshot adapter

The role-aware snapshot adapter reads `Player::AI()` on the current Map and uses `dynamic_cast<CombatBotBaseAI*>` before reading `GetRole()`. The role enum mapping is explicit: `ROLE_TANK`, `ROLE_HEALER`, `ROLE_RANGE_DPS` and `ROLE_MELEE_DPS`; other PlayerAI types and `ROLE_INVALID` remain Unknown. The Group's `GetMainTankGuid()` is copied separately into `PartyMemberSnapshot::isMainTank`.

Hostiles are copied from both each member's current `GetVictim()` and `GetAttackers()`. The builder rejects a Group member as a hostile, requires the Unit to belong to the current Map, and stores only GUID/scalar data. Threat-list GUIDs are resolved to snapshot members in the pure engine; current victim is preferred and threat is a fallback only when the victim does not resolve to an available group member.

This slice intentionally does not expose live Unit pointers to strategies, infer roles for human players, inspect pet attackers as a distinct entity, or treat the hostile set as a complete nearby-enemy scan. It also does not prove role assignments or target quality in-game; those require Shadow decision logs and operator comparison.


## 7. Spell execution audit — simulator Stage D

Additional source inspection for the pinned revision:

- \`SpellCaster::CastSpell(SpellCaster*, SpellEntry const*, bool triggered, ...)\` returns the authoritative \`SpellCastResult\`.
- \`SpellEntry::Effect[0..2]\` identifies the spell effect slots; the simulator validates that its configured spell includes \`SPELL_EFFECT_HEAL\`.
- \`Unit::GetHealth()\` / \`GetMaxHealth()\` expose the resulting target state. The simulator does not synthesize a heal by calling \`ModifyHealth\` or \`SetHealth\` after casting.
- The existing \`CombatBotBaseAI::DoCastSpell\` confirms the normal PlayerBot path uses \`Player::CastSpell(target, spell, false)\` and treats \`SPELL_CAST_OK\` as the authoritative immediate result. Its companion \`CanTryToCastSpell\` performs additional readiness, GCD, power, aura, immunity, shapeshift and range checks.

Stage D currently uses spell 2050 (Lesser Heal, Rank 1) with \`triggered=true\` on a same-faction simulator Creature. This makes the test deterministic and proves the Core Spell/SpellEffects heal path, but intentionally does not validate player spell ownership, normal mana/GCD/cast-time rules, interruption, or completion events. Those remain mandatory before production PlayerBot spell execution.


## 8. Player-backed non-triggered spell execution — simulator Stage E

Pinned Core source supports a test Player without inventing a parallel fake player type:

- \`Player(WorldSession*)\` initializes the real Player object and its session-backed menu; \`Player::Create\` initializes class/race data, stats, default spells and a Core player GUID.
- \`ObjectMgr::GeneratePlayerLowGuid\` supplies a Core-generated low GUID; the simulator uses \`Player::SelectRandomAppearance\` and the normal Player creation API.
- The fixture mirrors \`PlayerBotAI::SpawnNewPlayer\` for location, MotionMaster, packet broadcaster, map insertion, ObjectMgr cache and ObjectAccessor registration. It uses a local \`WorldSession\` with no socket and no production account; no DB character row is created.
- \`SpellCaster::IsSpellReady\`, \`HasGCD\`, \`GetCurrentSpell\` and non-triggered \`CastSpell\` are used to distinguish readiness, GCD, pending cast and completion.
- \`WorldSession::LogoutPlayer(false)\` performs normal in-world Player removal/deletion; the fixture checks the session's Player pointer is cleared before deleting the remaining Creature actor.

The Stage E runtime assertion requires a known Priest Lesser Heal (2050), a successful non-triggered Core cast result, a pending generic spell/GCD immediately after acceptance, subsequent cast completion, an actual target health increase and mana consumption. This validates one normal Player spell lifecycle. It does not establish production bot session authentication or production class/role adapter completeness. Separate simulator scenarios cover five-member Group behavior, movement/follow, interruption through Core's native relocation path and selected range/LOS/resource rejection cases; those do not substitute for per-adapter acceptance matrices.


Stage E runtime note: \`Map::Update(uint32 t_diff)\` calls \`UpdatePlayers()\`, but that method compares the real \`WorldTimer::getMSTime()\` against \`m_lastPlayersUpdate\` and the configured player-update interval. The synthetic \`t_diff\` alone does not force a Player update. The simulator sleeps for a bounded 250 ms between map updates so the real monotonic cadence advances; the normal \`Player::Update -> Unit::Update -> EventProcessor\` path completes the cast.


## 9. Core movement adapter audit — simulator Stage F

- \`MotionMaster::MovePoint(id, x, y, z, options, speed, finalOrientation)\` is the pinned Core primitive for one-shot movement to a point.
- \`MOVE_NONE\` uses the Core \`PointMovementGenerator\` and \`MoveSplineInit::MoveTo\` without requiring the pathfinder/navmesh. The spline and resulting Unit position remain Core-owned; the simulator does not directly relocate the actor.
- The Engine adapter re-resolves mover and leader GUIDs on the test map, checks life, faction, map/instance, lost-control state and finite destination coordinates before invoking the movement generator.
- \`Unit::Update\` advances \`MotionMaster::UpdateMotion\`; the headless map fixture must mark Creature actors active and advance the real wall-clock map update cadence.
- Runtime CI verifies the movement generator becomes \`POINT_MOTION_TYPE\`, the actor reaches the snapshot-derived formation destination and both actors are detached before test-map deletion.

This proves only one point movement. Continuous \`MoveFollow\`, pathfinding, cast interruption on movement and defensive movement remain separate acceptance criteria.


Stage F2 confirms the pinned \`Spell::update\` movement-interrupt rule: while a non-triggered cast with \`SPELL_INTERRUPT_FLAG_MOVEMENT\` / moving-cancel semantics is pending, a real Player position change is detected against the cast-start position and Core cancels the spell. The simulator invokes only the real Engine movement action and waits for normal Player/Unit update cadence; it does not call \`InterruptSpell\` directly.


Stage F2 requires a priming Player update before casting because \`Map::UpdatePlayers\` computes its diff from the previous real wall-clock player update. The fixture ensures the first post-MovePoint update is a normal bounded tick, allowing \`Spell::update\` to observe the new position before the cast timer expires.


The Core source condition for movement cancellation requires a Player cast with a nonzero timer, a position delta greater than 0.5 yards, and one of the spell's movement interrupt flags. The runtime fixture must prove that its selected spell actually has the relevant DBC flag before treating a no-heal outcome as expected. Lesser Heal (2050) currently completed after movement, so its data flags and effective cast time are being logged rather than assumed.


## 10. Item-use lifecycle audit — F40

Pinned source path:

- `WorldSession::HandleUseItemOpcode` in `src/game/Handlers/SpellHandler.cpp` validates the self-mover condition, item position/prototype, selected spell slot and `ITEM_SPELLTRIGGER_ON_USE`, equipment state, `CanUseItem`, trade state, combat restrictions, target validity and shapeshift restrictions. Binding-on-use can mutate the item before `Player::CastItemUseSpell` begins.
- `Player::CastItemUseSpell` in `src/game/Objects/Player.cpp` iterates all item prototype spell slots. Each valid ON_USE slot creates a separate `Spell` and calls `prepare`. Subsequent slots use the triggered flag; missing SpellEntry records are logged and skipped. One item request is therefore a fan-out, not a single Spell lifecycle.
- `Spell::IsCastByItem()` exposes only whether a cast item exists. The `m_CastItem` pointer is private in `Spell.h`; current PlayerAI spell observer callbacks receive Spell/action/spell/target data but no cast-item GUID or item-use root identity.
- `Spell::TakeCastItem` changes charges and may destroy expendable items. For delayed spells it is called before delayed impact; for immediate spells it is called after effects. `TakeReagents` can clear the cast item when the same item is also a reagent. Thus `Spell::finish(true)`, actual effect application, charge mutation and item destruction are distinct facts.

**Design consequence (implemented in F42/F45):** an item-use result must not equate one child Spell terminal with one item-use success or consumption. The value-only root carries the item-use request/action identity and item GUID/entry/position/slot; each ON_USE child is registered before `Spell::prepare`, dispatch closure waits for the full prototype fan-out, and a typed aggregate terminal is published only after all child terminals settle. Charge/count/destruction/reagent mutations are independently observed and do not imply spell success. Pure and trusted Core fixtures cover synchronous and delayed children, multi-slot fan-out, cancellation around mutation, stack decrement and item-as-reagent consumption. F48 additionally executes one native positive item-backed self-utility end to end. F49

Implementation follow-up `2db0af075dc5ccb66ef561f927e6cf559befaa34` also extends both `PartyBotEngine.cpp` candidate identity comparisons with item GUID, entry, inventory position and requested ON_USE slot. This preserves distinct value-only inventory requests during continuation matching and pending-dispatch reconciliation. Trusted runtime validation remains pending. is adding the first Engine-selected simulator-only CoreAction contract; none of this registers a production item strategy. Existing CoreSpellTerminal remains per-Spell evidence only.


## F41 CoreAction map-thread resolution boundary

`CoreAction` in `Engine/CoreAction.h` makes `Execute(DecisionContext&, ActionCandidate const&)` final. It requires a nonzero Engine action ID, an available `CoreActionRuntime`, a resolved current actor and map, and a resolved target whenever the candidate includes a target GUID. Only then does it call the adapter's `ExecuteCore` implementation. This prevents a derived adapter from accidentally omitting the common actor/target resolution gate.

The live `PartyBotAI::ResolveUnitContext` implementation resolves the actor and target from the current `Player::GetMap()` on the owning map thread. It validates the snapshot bot GUID/online bit, actor `IsInWorld`, current Map identity, Map ID and instance ID against both bot and party snapshot, active encounter shard scope, target presence on the actor's current Map, target `IsInWorld`, target Map identity/Map ID and target instance. It returns only a short-lived `CoreActionResolution`; raw Player/Unit/Map pointers must not escape the synchronous CoreAction call.

All four internal context-copy sites in `PartyBotEngine.cpp` must propagate `context.coreActionRuntime`: `Evaluate`, `ExecuteSelected`, `QueuePendingAction` and `ExecutePendingActions`. Omitting it is a fail-closed no-op at `CoreAction::Execute`, but can silently suppress real actions; F41 adds a pure fake-runtime regression covering both immediate and pending dispatch to prevent that regression. The trusted Core fixture separately proves a valid self-target resolves and missing-target/stale-map/stale-instance cases are rejected before the real movement adapter runs.

F41 is not the complete production executor contract. Each concrete adapter must still validate action-specific live state (alive/hostility/friendliness), range, LOS, known spell, resource, cooldown/GCD and movement/control state immediately before the side effect. No production class/role action adapters are registered yet.

## F48/F49 item utility boundary update (2026-11-22)

F48 trusted Core runtime proves one native Vanilla item-backed positive self-aura end to end: Core applied the aura/stat change, emitted a successful child terminal and independent stack mutation, and rejected an immediate repeat through the item's actual cooldown. The exact evidence is recorded in `TESTING.md` and `CORE-COMBAT-SIMULATOR.md`.

F49 adds a simulator-only CoreAction that transports Item GUID, entry, inventory position and ON_USE slot as scalar candidate data. It re-resolves the actual Player inventory item at the final CoreAction preflight and only calls `Player::CastItemUseSpell` after fresh ownership, identity, usability, bounded fan-out and cooldown checks. The strict F47 item-backed NoThreat boundary remains separate from ordinary positive Player casts. Do not register the action in production NewEngine before trusted runtime and a broader inventory/error contract are reviewed.


## 11. World-thread Group/Raid coordination boundary — aggregate Trusted-accepted 2026-12-22 PT

The Core's `MapRuntimeObserver` invokes `OnWorldMapUpdateFinished()` after Map update workers have joined. The Core bridge samples two detached clock values and calls `PartyBotEngine::GroupRaid::ProcessGroupRaidWorldFrame()`; it no longer reads Group roster/Map partition/Group observation/assignment-authority registries or produces/arbitrates candidates in that callback.

`Engine/GroupRaidWorldCoordinator.cpp` owns the World-thread phase: copy complete Group roster values, reduce the latest value-only Map partitions into one Group/Raid observation, publish the observation to the process-wide Group authority, produce AddOwnership and Heal coverage candidates from the same raid-wide view, arbitrate once per Group, and retire authorities for absent Groups. Map-thread `OnMapUpdateFinished(Map&)` remains the owning-Map capture boundary for live Player/Unit facts and publishes detached partition values. No Core object pointer crosses into the Engine coordinator; five-member parties and 20/40-member raids continue to use one Group-wide planner/assignment namespace.

Source candidate [`50c7a5e`](https://github.com/tyrael9/core/commit/50c7a5ebb3f0dd92752b3b2c0fd53e0a88090c3f) adds the absent-Group retirement regression and a boundary ratchet that keeps registry, candidate-production and arbitration logic out of the Core callback. Trusted [#51248846059](https://github.com/tyrael9/core/actions/runs/51248846059) passed the ARM64/5875 build and the Core-backed simulator (`CoreMapLifecycle=1`, `passed=1 exitCode=0`, aggregate Runtime PASS); PR-safe [#51248852865](https://github.com/tyrael9/core/actions/runs/51248852865) passed public validation/build. This accepts the World-frame ownership boundary, not the entire observer or session lifecycle audit.

## 12. Passive damage-observer routing — aggregate Trusted-accepted 2026-12-22 PT

The generic Core `PlayerDamageObserver` contract publishes a detached `PlayerDamageObservation` value. Its PartyBot bridge, `PartyBotDamageObserver::OnPlayerDamageObserved()`, performs only the adapter conversion through `MakePartyBotObservedDamageEvent()` and calls `PartyBotEngine::NotifyObservedDamage()`; it no longer includes `PartyCoordinator.h`, reads `PartyCoordinatorRegistry`, checks encounter state or invokes the coordinator directly.

The value DTO `ObservedDamageEvent` carries attacker/victim GUIDs, actual damage amount, before/after health, spell ID, timestamp and damage type, plus separate known/value groups for ordinary melee, spell-direct and periodic mitigation. It also preserves Group ID, Map ID and Instance ID from the generic event. Unknown mitigation values are zero-normalized only alongside explicit `*MitigationDetailsKnown` flags in the PartyBot adapter.

Engine-side `NotifyObservedDamage()` rejects missing Group/target/attacker identity, zero damage and events without an actual health decrease. It resolves only the already-existing coordinator for the exact `(Group, Map, Instance)` key, requires an active encounter and exact encounter shard identity, then calls `RecordObservedDamage()`. It does not create a coordinator from a passive notification. `TestObservedDamageNotificationRoutesOnlyExactActiveEncounterShard()` covers accepted recording and rejection of wrong Group/Map/Instance and malformed attacker identity; the adapter projection regression and source ratchet preserve shard provenance and keep Core callback policy out of the bridge.

Source head [`0b174c5`](https://github.com/tyrael9/core/commit/0b174c5595e26e2b5dfea7074c7ed04d600c9b26) passed Trusted [#51254072415](https://github.com/tyrael9/core/actions/runs/51254072415), including pure tests, source ratchet, ARM64/Vanilla 5875 production build and Core-backed simulator aggregate Runtime PASS. PR-safe [#51254082360](https://github.com/tyrael9/core/actions/runs/51254082360) passed public validation/build. This accepts only the passive damage notification route; other passive observers and DB-backed Session/login/Map lifecycle remain open.


## 13. Session-owned AI login and World lifecycle boundary — aggregate Trusted-accepted 2026-12-22 PT

`WorldSession::LoginPlayer(ObjectGuid)` is an asynchronous query submission boundary, not a synchronous character-load result. It constructs a `LoginQueryHolder`; if `Initialize()` fails it deletes the holder and returns `false` without setting `m_playerLoading`. If initialization succeeds it sets the loading flag, submits `HandlePlayerLoginCallback` with `CharacterDatabase.DelayQueryHolderUnsafe`, and returns `true` to indicate submission. Both `PlayerBotAI::OnSessionLoaded()` and `PartyBotAI::OnSessionLoaded()` (for the DB-backed/non-template branch) return this value directly.

When the adapter returns `false`, `PlayerBotMgr::Update()` uses its established failure branch: log, call `DeleteBot(iter)`, and `OnBotLogout()` marks the Entry's neutral `SessionOwnedAIContext` Offline. Generic `WorldSession::Update()` observes that offline context and calls `LogoutPlayer(CanSavePlayerData())`; Core does not branch on the concrete Bot type. This closes the previously silent “query holder did not initialize but Manager marks the Session Online” path. The exact signature/result chain is protected by `tools/partybot-core-boundary/check-source.sh`.

The surrounding lifecycle is source-traced: `Player::LoadFromDB()` validates the database account through `WorldSessionPolicy::CanLoadCharacterForSession()`; after initial map/instance selection it invokes `SessionOwnedAIContext::GetPlayerAI()->BeforeAddToMap(player)`, but later dungeon and invalid-taxi fallback branches can still reselect the Map before the final login insertion. `BeforeAddToMap()` must therefore bind any destination it chooses, while final identity still needs verification after the full load/login path. `Map::Add(Player*)` binds a fresh Map-binding generation and Map pointer before calling `Player::AddToWorld()`; `AddToWorld()` binds Session-owned AI in the order `SetAI` → `SetPlayer` → `OnPlayerLogin`. `Player::SaveToDB()` is guarded by `IsSavingDisabled()`, whose Session capability is controlled by `WorldSessionPolicy::CanSavePlayerData()`. `Map::Remove(Player*, false)` notifies the observer, clears the Map-binding generation, invokes `OnMapLeave`, and detaches the Player without deleting the Session-owned AI. World shutdown stops Map updates, invokes the lifecycle service (PartyBot flush/delete/unregister), then `KickAll()`; observer unregistration therefore happens after the Map workers have stopped.

Source fix [`5dcf6ac`](https://github.com/tyrael9/core/commit/5dcf6acc6a0f25de905c5a6e26401b8273770158) plus the source ratchet at [`a94304a`](https://github.com/tyrael9/core/commit/a94304ad46ffd72bccc43488ae3f3f7cfe560be8) passed Trusted [#51260956617](https://github.com/tyrael9/core/actions/runs/51260956617) and PR-safe [#51260962550](https://github.com/tyrael9/core/actions/runs/51260962550). Trusted passed ARM64/5875 build and Core-backed simulator aggregate Runtime PASS. The Session fixture verifies generic non-Bot `OnPlayerLogin` after real `Player::AddToWorld()` binding and subsequent `LogoutPlayer(false)` cleanup.

**Acceptance limit at this historical 2026-12-22 checkpoint:** the source trace alone did not prove query-holder initialization failure, DB-backed `LoadFromDB()`/SaveToDB persistence, exact DB account/GUID mismatch, or `BeforeAddToMap()` execution during DB login. The successful login/save/account-mismatch path was subsequently exercised by the disposable-DB fixture in §16 (Trusted #51650908094). That later fixture does not deliberately fail LoginQueryHolder initialization, cover later dungeon/taxi fallback, execute the actual PopulateAreaBotAI callback inside DB login or prove replacement-Session reattach. Temporary `PlayerControlledAI` restoration remains accepted separately in §25.

## 14. Generic Spell prepare/terminal observer boundary — aggregate Trusted-accepted 2026-12-22 PT

`Spell::prepare()` constructs a value-only `PlayerSpellPreparingObservation` carrying opaque Spell runtime identity, actor GUID, Map/Instance ID, Map lifetime generation, spell ID and target GUID, then calls the generic `NotifyPlayerSpellPreparing()`. `Spell::finish()` emits a `PlayerSpellTerminalObservation` with actor/spell/runtime identity and copied target-result values. The `Spell.cpp` implementation has no PartyBot/PlayerBot/Coordinator/Engine policy dependency.

The PartyBot bridge handles the optional observation in `PartyBotMapObserver`: it re-resolves the actor by GUID, verifies the current Map/Instance and exact Map lifetime generation, then binds the opaque Spell runtime identity to Bot-owned action metadata. The terminal observer removes the correlation and forwards the result to the current PartyBot AI. The preparing callback contains no cast/attack/command dispatch; the Core Spell path remains the ordinary Core cast lifecycle, and the bridge does not grant a special admission or alter it. The ratchet checks both the generic detached event contract and the adapter's correlation-only behavior.

Trusted [#51260956617](https://github.com/tyrael9/core/actions/runs/51260956617) passed the ARM64/5875 build and full Core-backed simulator aggregate Runtime PASS; PR-safe [#51260962550](https://github.com/tyrael9/core/actions/runs/51260962550) passed public tests/build and skipped secret-backed runtime by policy. This accepts the generic Spell observation/adapter boundary only; the remaining generic observer inventory is still open.



## 15. Core-backed Heal/threat runtime estimators — Host ownership migration (aggregate Trusted-runtime accepted)

The previous `PlayerBots/Engine/CoreHealObservation.h` and `CoreThreatImpactEstimator.h` combined pure policy data with owning-Map Core reads. The Heal observer accepted `Spell*`/`Unit*`; the threat estimator directly read `Player*`, `Creature*`, `Unit*`, DBC `SpellEntry`, `SpellMgr` and `ThreatManager` state. Their production callsites are Host operations: `PartyBotAI` performs final runtime estimates, `PartySnapshotBuilder` captures current spell/profile facts, and `PartyBotMapObserver` captures the in-flight direct-Heal amount.

Both adapters now reside in `src/game/PlayerBots` under `PartyBotHost`. Existing Core reads and calculations are preserved; outputs remain detached scalars and Engine-owned `ThreatImpactEstimate` values. `PartyBotEngine` continues to own threat-budget and assignment policy, and the value-only `DirectHealThreatComponents` contract remains in Engine. `CoreCombatSimulator.cpp` imports the Host estimator explicitly for test infrastructure.

Trusted [#6963](https://github.com/tyrael9/core/actions/runs/51291408896) at source head [`a3c91ea`](https://github.com/tyrael9/core/commit/a3c91ea5f8edc056e16daf329436f533d38a6612) passed pure tests, source ratchet, report collector, Configure, Linux ARM64 / Vanilla 5875 build and the Core-backed simulator aggregate Runtime PASS; artifact [#17644483132](https://github.com/tyrael9/core/actions/runs/51291408896/artifacts/17644483132). PR-safe [#6964](https://github.com/tyrael9/core/actions/runs/51291420879) passed public build/test validation and skipped the private simulator by policy.

This accepts the bounded estimator migration and unchanged formulas only. It neither closes the complete Core dependency inventory nor authorizes new spell profiles, timed-cast admission or production healer strategies.


## 16. Live Core crowd-control check — Host ownership migration (aggregate Trusted-runtime accepted)

`Engine/CrowdControlPolicy.h` formerly exposed `IsLiveCrowdControlProtected(Unit const*)`, which queried live Core breakable CC and Confuse/Fear/Stun/Root/Polymorph Auras. The live check now resides in `PlayerBots/CoreCrowdControlPolicy.h` in namespace `PartyBotHost`.

Production `PartyBotAI.cpp` uses the Host helper for its four final owning-Map validations. `PartySnapshotBuilder.cpp` uses it when projecting the live hostile's Aura state into the detached `HostileSnapshot::crowdControlProtected` fact. Engine strategy/actions consume only that snapshot value and do not receive a Core Unit pointer. The old Engine-path header is a thin compatibility bridge used only by the Core-backed simulator, protected by the source ratchet.

The exact Aura set and null behavior are unchanged. Trusted [#51294981217](https://github.com/tyrael9/core/actions/runs/51294981217) passed the complete Core-backed simulator with aggregate Runtime PASS at source head [`5595b9d`](https://github.com/tyrael9/core/commit/5595b9d53bdd3981162103be4a6e5753f55468af); artifact [#17646797661](https://github.com/tyrael9/core/actions/runs/51294981217/artifacts/17646797661). This accepts the bounded live-CC Host ownership migration only, not the complete Engine/Core audit.

## 17. Warrior DBC spell-profile inspection — Host ownership migration (source-integrated; Trusted runtime pending)

The original `Engine/WarriorDefensiveSpellProfile.h` included `Spell.h` and exposed three Core `SpellEntry*` profile validators. They verify the exact Vanilla DBC shapes for Last Stand's Dummy wrapper/child pair, Shield Block's caster-self Block Aura and Shield Wall's damage-reduction Aura. The six production calls were all in owning-Map code: three final `PartyBotAI` preflight checks and three `PartySnapshotBuilder` snapshot projections.

The functions now live under `PlayerBots/CoreWarriorDefensiveSpellProfile.h` in namespace `PartyBotHost`. Host callers invoke them explicitly; Engine actions receive only detached support booleans. The scalar Warrior spell ID values remain Engine-owned. The original Engine header is a simulator-only compatibility bridge and no longer exposes Core spell types.

All DBC predicates are preserved. PR-safe [#51297749691](https://github.com/tyrael9/core/actions/runs/51297749691) passed pure tests, ratchet, Configure and ARM64/Vanilla 5875 build; Trusted [#51297741995](https://github.com/tyrael9/core/actions/runs/51297741995) has passed the same steps and is running the Core-backed simulator. Runtime acceptance is pending.

## 14. BeforeAddToMap is an early load hook, not a final Map-binding guarantee

The actual lifecycle is: `Player::LoadFromDB()` selects an initial Map/instance and invokes the Session-owned `PlayerAI::BeforeAddToMap()`; later load-time dungeon and invalid-taxi fallback branches can still change the Map before `WorldSession::HandlePlayerLogin()` inserts via `pCurrChar->GetMap()->Add(pCurrChar)`. Therefore this callback must bind any destination Map it selects, but tests must still inspect the Player after the complete load/login path. In particular, `WorldObject::SetLocationMapId()` changes only the scalar ID, whereas `WorldObject::SetMap()` binds the Map pointer and copies both MapId and InstanceId. `MapManager::CreateMap()` returns a Map but does not perform that binding.

The audit found that `PopulateAreaBotAI::BeforeAddToMap()` previously used a destination Map to choose a random position, then called only `SetLocationMapId()`; the later login insertion could still use the source `GetMap()`. Source fixes `09269fc` and `6bc5731` now select the destination continent instance, update the instance before Map creation, bound walk-position selection to 64 attempts with rollback on failure, and call `SetMap(map)` after relocation. The standalone Core fixture Trusted [#51558268409](https://github.com/tyrael9/core/actions/runs/51558268409) verifies exact destination Map pointer/MapId/InstanceId and sampled position. The actual production callback is now also invoked inside real DB-backed login by `SimulatorPopulateAreaBotAIProbe`, whose override calls `PopulateAreaBotAI::BeforeAddToMap(player)` directly. Trusted [#51654126758](https://github.com/tyrael9/core/actions/runs/51654126758) verified `populationSourceChanged=1 populationDestinationBound=1 populationDestinationPosition=1`, `CoreMapLifecycle=1` and aggregate `Runtime PASS`. Later dungeon/taxi fallback ordering remains a separate gate.

## 15. Session-owned PlayerAI across Map detach/re-add — aggregate Trusted-runtime accepted

`Map::Remove(Player*, false)` invalidates the Player's Map-binding generation, invokes `PlayerAI::OnMapLeave()`, removes the Player from World/grid and calls `ResetMap()`; it does not itself retire the WorldSession or clear its Session-owned AI context. A later `Map::Add(Player*)` assigns a new binding generation and Map pointer, then calls `Player::AddToWorld()`, which resolves the current Session-owned AI and performs `SetAI()` → `SetPlayer()` → `OnPlayerLogin()` again. The new Core fixture exercises the same Player and Session through that actual detach/re-add pair, checks the old binding becomes zero, the new generation is nonzero and different, and the exact Session-owned AI receives a second login callback. The corresponding source ratchet binds the fixture to the real Map remove/add implementations. Trusted [#51646328415](https://github.com/tyrael9/core/actions/runs/51646328415) passed the Core-backed simulator with `mapDetachRemoved=1 sessionOwnerSurvivedDetach=1 mapReAdd=1 mapBindingAdvanced=1 mapReAddIdentity=1 mapReAddCallback=1`, `CoreMapLifecycle=1` and aggregate `Runtime PASS`. This accepts same-Player online Map detach/re-add only; the generic DB-backed login path is separately accepted in §16.

## 16. Real database-backed Session login/load/save with production PopulationAreaBotAI — aggregate Trusted-runtime accepted

Trusted [#51650908094](https://github.com/tyrael9/core/actions/runs/51650908094) first accepted the generic asynchronous `LoginQueryHolder` → `CharacterHandler::HandlePlayerLoginCallback()` → `WorldSession::HandlePlayerLogin()` → `Player::LoadFromDB()` → Session-owned `BeforeAddToMap()` → `Map::Add()` → `Player::AddToWorld()` path. The integrated follow-up Trusted [#51654126758](https://github.com/tyrael9/core/actions/runs/51654126758) replaces the generic probe with `SimulatorPopulateAreaBotAIProbe : PopulateAreaBotAI`; its `BeforeAddToMap()` override calls the production base method. The disposable DB Bot row starts on Kalimdor Map 1, while the configured target is a valid Human race-start continent location. The fixture verifies source Map change, exact destination Map/instance, selected position, Player/Session/AI identity, and the login callback after Map insertion. Ordinary Player SaveToDB money readback and wrong-account rejection remain part of the same end-to-end run.

The original 21 DB login/save/account-mismatch diagnostics remained all `1`; the integrated production-PopulationAreaAI fixture added `populationSourceChanged=1 populationDestinationBound=1 populationDestinationPosition=1`. Trusted [#51654126758](https://github.com/tyrael9/core/actions/runs/51654126758) passed pure Engine tests, Core Boundary ratchet, report collector, Configure, ARM64/Vanilla 5875 production build, simulator harness/secret preflight and the full Core-backed simulator; aggregate result `CoreMapLifecycle=1`, `passed=1 exitCode=0`, GDB inferior exit 0, timeout-wrapper exit 0 and `Runtime PASS`; artifact [#17796717720](https://github.com/tyrael9/core/actions/runs/51654126758/artifacts/17796717720). Integrated AI probe commit `e1b6591`, sentinel correction `4e1f489`, source ratchet `6c9568d`.

**Acceptance limit:** the production PopulationAreaBotAI callback is now executed inside successful DB-backed login on a normal race-start continent path. Later dungeon persistent-state/invalid-taxi fallback after the callback is not covered. LoginQueryHolder initialization/worker-submission failure remains source-ratcheted rather than deliberately fault-injected, and online Player reattach through a replacement Session remains open.

## 18. Remaining DB-backed load-order and replacement-Session edges

The actual PopulationAreaBotAI callback now runs inside DB-backed LoadFromDB and is accepted on the tested continent start-location path. The remaining runtime proof is the later dungeon persistent-state and malformed/expired Taxi fallback ordering, including the final Map/instance selected after those branches. Separately, exercise online Player reattach through the `alreadyOnline` branch with a replacement WorldSession and prove exact Player/account/AI identity, MasterPlayer transfer and safe retirement of the old disconnected Session. Deliberate LoginQueryHolder initialization or worker-submission failure also remains a negative-path fixture; the existing propagation path is source-ratcheted but was not fault-injected here.
