## Current Group/Raid validation status — master Phase 7C, refreshed 2026-12-12 PT

The Group/Raid track-local Phase 1–5 labels map to master 7C.1–7C.5; historical simulator marker names remain unchanged. The earlier Foundation Phases 0–5 and simulator Stages A–G are a separate, retained Engine/Core substrate.

**7C.6c Trusted baseline — candidate/coverage scope only:** Trusted [#48757427271](https://github.com/tyrael9/core/actions/runs/48757427271) passed the full ARM64/Vanilla 5875 build and Core-backed simulator after pure Engine tests, report collection, Configure, harness syntax and fixture-secret preflight. PR-safe [#48757436791](https://github.com/tyrael9/core/actions/runs/48757436791) passed public validation; its private simulator is intentionally skipped. This confirms Group-wide candidate production and reservation accounting, not a Core Heal cast or terminal result.

**7C.6d Trusted-runtime accepted — owning-Map Heal receipt/preflight only:** Trusted [#48843864968](https://github.com/tyrael9/core/actions/runs/48843864968) executed the corrected 40-member/four-Map fixture with actual partition rows 9/10/11/10. The exact-owner Priest Heal assignment was arbitrated; zero Mana triggered real Core `insufficient_power` preflight and left it Assigned; Mana recovery moved the same row to InFlight. No Core Spell, health change or Mana spend occurred. Pure tests, ARM64/Vanilla 5875 build, simulator `passed=1 exitCode=0`, GDB/timeout exit 0 and aggregate Runtime PASS succeeded. PR-safe [#48843878557](https://github.com/tyrael9/core/actions/runs/48843878557) passed public build/pure checks; the private runtime is intentionally skipped. This is not a Core Heal cast/terminal acceptance.
**7C.6e — real Heal CoreAction/Root Spell/Group-assignment terminal accepted at aggregate Trusted scope:** Trusted [#48879229408](https://github.com/tyrael9/core/actions/runs/48879229408) on [3007fcab](https://github.com/tyrael9/core/commit/3007fcabf53cacabfb6cc8209da8157f4cee1909) passed the complete Core-backed simulator and outer wrapper; PR-safe [#48879238721](https://github.com/tyrael9/core/actions/runs/48879238721) passed public validation on the same head (private simulator skipped by policy). The artifact confirms F53b `unaddressedAssignmentRejected=1`, `castCompleted=1`, `terminalMatched=1`; F54b `ownReservationCreated=1`, `ownReservationReleased=1`, `otherHealerPreserved=1`; and all six 7C.6e real Heal lifecycle fields equal 1, with simulator `passed=1 exitCode=0` and aggregate Runtime PASS. The earlier Trusted [#48868962869](https://github.com/tyrael9/core/actions/runs/48868962869) failure was a fixture-only F54b/F54c `GetReservedAmount(..., exceptOwner, ...)` argument error; [3007fcab](https://github.com/tyrael9/core/commit/3007fcabf53cacabfb6cc8209da8157f4cee1909) corrected both queries to exclude the other healer when measuring the Priest's own row. The real Core Heal/assignment behavior was unchanged.

**Complete Core simulator passed:** Trusted [#48711077043](https://github.com/tyrael9/core/actions/runs/48711077043) on [349d7c8](https://github.com/tyrael9/core/commit/349d7c87177974a542a4a5863f6d338079caa7c0) passed Linux ARM64 / Vanilla 5875 build, pure Engine tests, report collector and harness preflight. The simulator passed F62a/F62b (including real Taunt target switch, normalized threat, Aura lifecycle and cleanup), Phase 4 20/40-member four-Map arbitration, Phase 5a/5b lifecycle, all 7C.5c real Core Succeeded/Interrupted/Failed correlation/replay/wrong-action/event-retirement/no-side-effect markers, CoreMapLifecycle=1, top-level passed=1 exitCode=0, GDB inferior exit 0 and GDB/timeout wrapper exit 0. Artifact [#16486367094](https://github.com/tyrael9/core/actions/runs/48711077043/artifacts/16486367094).

**Corrected outer-wrapper acceptance:** after the earlier successful simulator exit, run-ci.sh had returned 1 because it searched for an obsolete exact Phase 5b PASS sentence. The simulator emitted the updated sentence that the separate Phase 5c fixture verifies real Core Failed action/result correlation. The runner expectation was corrected in [bed1645](https://github.com/tyrael9/core/commit/bed1645afac2d58ff48ad133555a4a0ef4bdebaa), and Trusted [#48713502224](https://github.com/tyrael9/core/actions/runs/48713502224) passed the corrected full wrapper; 7C.5c is accepted at that aggregate boundary.

**7C.6f additive Heal producer runtime — aggregate Trusted PASS:** commit [cc3d4ed](https://github.com/tyrael9/core/commit/cc3d4edab7229072dc81dffd55e645e2f28456ad), Trusted [#48884172982](https://github.com/tyrael9/core/actions/runs/48884172982), passed the full ARM64/Vanilla 5875 build and Core-backed simulator. The fixture attaches two live Priest Bot adapters on the recipient's owning Map in a 40-member/four-Map Raid, invokes the actual Group-wide candidate producer, requires two distinct same-recipient Heal slots with different owners, executes one genuine Root Core Heal/Group Succeeded terminal and verifies the second assignment remains Assigned. Pure tests, report collector, harness syntax, fixture-secret preflight, simulator and outer Runtime PASS all succeeded. PR-safe [#48884188316](https://github.com/tyrael9/core/actions/runs/48884188316) passed public validation and intentionally skipped the secret-backed runtime. The earlier fixture-scope compile failure at [f476871](https://github.com/tyrael9/core/commit/f47687122c1e6c5f6fa324955cdd6b73c12a0441) was corrected by [cc3d4ed](https://github.com/tyrael9/core/commit/cc3d4edab7229072dc81dffd55e645e2f28456ad).

**7C.6g — second real Group-wide Heal execution accepted at aggregate Trusted-runtime scope:** commit [8e4bc89](https://github.com/tyrael9/core/commit/8e4bc89b1990862539456f74c80721749918c492) passed Trusted [#48937749172](https://github.com/tyrael9/core/actions/runs/48937749172). The 40-member/four-Map Core-backed fixture executed the second exact-owner Priest Bot assignment on its owning Map, dispatched a separate Root Core Heal, observed the actual health gain and Mana spend, and matched the second ActionId/AssignmentId/Generation to its Group Succeeded terminal. Both cross-owner terminal attempts were rejected and the first healer's successful assignment remained intact (ownerStarted=1, actionDispatched=1, exactCoreSpellBound=1, healEffect=1, succeededTerminal=1, crossOwnerRejected=1, firstAssignmentPreserved=1). The full ARM64/Vanilla 5875 build, pure tests, report collector, harness, Core-backed simulator and outer Runtime PASS succeeded. PR-safe [#48937753548](https://github.com/tyrael9/core/actions/runs/48937753548) passed public build/pure/harness validation; the secret-backed runtime was correctly skipped by policy. This accepts the second real cast at the 40-member/four-Map fixture boundary only; it does not close 20-member overlap, genuine Group Heal Failed/Interrupted terminals or stale-terminal fencing after Bot MemberBindingGeneration rebind. No Core cast-safety gate was relaxed. Priest remains test-only/unregistered pending production Heal threat/proc closure.

**7C.6h — aggregate Trusted-runtime accepted (refreshed 2026-12-12 PT):** Trusted push [#4800](https://github.com/tyrael9/core/actions/runs/49021488999) on code head [231fa4a](https://github.com/tyrael9/core/commit/231fa4acd2263c24f1b6be861b2da9cd7a23bc97) passed the full Linux ARM64 / Vanilla 5875 build, pure Engine tests, report collector, simulator harness syntax, trusted fixture-secret preflight, Core-backed simulator, CoreMapLifecycle, GDB/timeout and outer Runtime PASS. The simulator reported `passed=1 exitCode=0`; the 20-member/four-Map dual-Root-Heal producer/core overlap passed with two separate ActionId/AssignmentId/Generation Succeeded terminals, cross-owner rejection, assignment preservation and finished SpellEvent reaping. F66e emitted its own PASS with `miss=0`, 18 HP damage and 18 ThreatManager delta, exact `threatParity=1`, shared SpellEntry restoration and cleanup; F66g, F66h, Mind Flay cancellation and F58q refresh gates also passed. The previous #4798 failure was solely the outer runner's transient `targetProcessed=1` assertion; test-only [231fa4a](https://github.com/tyrael9/core/commit/231fa4acd2263c24f1b6be861b2da9cd7a23bc97) corrected it without weakening landed-impact/threat/cleanup requirements. PR-safe [#4801](https://github.com/tyrael9/core/actions/runs/49021493167) passed public validation and skipped the private runtime by policy. **7C.6h is accepted at the aggregate Trusted-runtime boundary.**

**7C.6j — accepted at aggregate Trusted-runtime scope:** [8ee5610](https://github.com/tyrael9/core/commit/8ee561078945cfdcabedd8d844e3e28685845ef4) adds the Core-backed same-GUID Map detach/rebind regression; [5a7428e](https://github.com/tyrael9/core/commit/5a7428e5285005b7b661262b6b2a53f04220b6c2) fixes the fixture's strong-typed AssignmentId. Trusted [#49029819723](https://github.com/tyrael9/core/actions/runs/49029819723) passed the full Linux ARM64 / Vanilla 5875 build, pure tests, report collector, harness/secret preflight, Core simulator and outer wrapper. All 16 7C.6j fields were `1`: old Root Heal ActionId 209 remained pending across `Map::Remove(false)`/`Map::Add`; the same Bot GUID advanced from MemberBindingGeneration 210 to 235; predecessor AssignmentId 24 was cancelled and successor AssignmentId 25 was issued by the Group-wide producer/arbitrator; the actual delayed Failed terminal was captured and fenced as `StaleOwnerBinding`; no Heal effect occurred; every successor lifecycle/slot/action/terminal field remained unchanged; SpellEvent and pending correlation were reaped. `CoreMapLifecycle=1`, simulator `passed=1 exitCode=0`, GDB inferior/wrapper exits `0`, and aggregate Runtime PASS. PR-safe [#49029825044](https://github.com/tyrael9/core/actions/runs/49029825044) passed all public checks; its secret-backed runtime was correctly skipped by policy. No Core safety gate was relaxed. Priest production healing remains gated on direct-Heal threat/proc closure.

The detailed scenarios below are historical records at their respective dates; ROADMAP.md and GROUP-RAID-CONTRACT.md are the current status authorities.


## Historical validation record — F42/F66m and Group/Raid Phase 1 pure contract accepted (2026-12-09 PT)

F42/F66m predecessor gate: Trusted [#48218655598](https://github.com/tyrael9/core/actions/runs/48218655598) on [d7fc17a](https://github.com/tyrael9/core/commit/d7fc17aae68d176d07fd9aae6d26960e20af9199) passed the positive Minor Healing Potion child/mutation aggregate, zero-charge rejection, multi-slot fanout and delayed pre-/post-mutation cancellation; F66m's real Polymorph, competition, late-CC denial/no-side-effect and cleanup gates; outer CoreMapLifecycle, simulator/GDB/wrapper exits and aggregate Runtime PASS.

**Group/Raid Contract Phase 1 pure contract is fully CI accepted:**
- Slice 1 [517c2e6](https://github.com/tyrael9/core/commit/517c2e63eb344af336baf8d95ad062564c0498a8), Trusted [#48222383258](https://github.com/tyrael9/core/actions/runs/48222383258), artifact [#16246451670](https://github.com/tyrael9/core/actions/runs/48222383258/artifacts/16246451670).
- Slice 2 [74bf868](https://github.com/tyrael9/core/commit/74bf868fba4ef9abd745c054f49e0973c51387ca), Trusted [#48228870206](https://github.com/tyrael9/core/actions/runs/48228870206), artifact [#16250035508](https://github.com/tyrael9/core/actions/runs/48228870206/artifacts/16250035508), PR-safe [#48228876798](https://github.com/tyrael9/core/actions/runs/48228876798).

The slice 2 artifact confirms F42 Spell 439 healed 858→969 with one exact correlated ItemDestroyed mutation and no remaining item, F42 delayed cancellation before/after mutation, F66m acceptance gate fields (including initialGcdClear=1), final Group/session cleanup, CoreMapLifecycle=1, simulator passed=1/exitCode=0, GDB inferior and wrapper exit 0, and final aggregate Runtime PASS. The F66m pre-reset GCD field is diagnostic precondition data; the actual fixture gate uses the post-reset initial GCD-clear condition.

Historical statement superseded by the current status at the top of this document: Phases 2c/3/4/5a have since been accepted at their stated Trusted-runtime boundaries. Map shards remain data-collection/execution boundaries only.

### F66m — real Mage Polymorph Core Spell lifecycle (aggregate Trusted acceptance passed)

The simulator creates a separate humanoid hostile and a complete five-Player regression snapshot. MagePolymorphCrowdControlAction and its target-specific Trigger are registered only in a local test PartyBotEngine; ProductionStrategies is unchanged. The shared Mage Player is temporarily reattached to its original ranged-DPS PartyBotAI adapter for the F66m snapshot/cast, then restored to the pre-fixture AI. Both transitions are marker-gated.

The action reserves the exact target/owner/actionId/spellId before dispatch. Core has a distinct fail-closed CC deferred-impact admission mode, separate from healer and direct-damage paths. Vanilla Spell 118 is constrained as the exact three-effect profile: effect 0 APPLY_AURA/MOD_CONFUSE, effect 1 APPLY_AURA/TRANSFORM, and effect 2 DISPEL_MECHANIC; all three use the same hostile-unit target selector and must resolve as one hostile TargetInfo row with effect mask 0x07, no delay, miss, reflect, deletion or prior processing. Other targets, GO/Item fan-out, scripts, triggers, projectile/AoE/chain effects and extra effects are rejected. Prepare captures exact caster/target/Group/map/instance identity; the resolved-impact gate revalidates that context, live CC/immunity and the exact current reservation before GCD/cooldown/power/Aura commit. Polymorph's cast time is retained.

The F66m fixture asserts:
- local test action/trigger registration, fresh complete snapshot, candidate selection and real Core cast dispatch;
- exact Spell/action correlation and rejection of a competing owner while the Core Spell is pending;
- real applied Polymorph Aura and exact terminal release;
- a second in-flight cast denied after live CC changes, with no health/Mana/GCD/cooldown effect and exact reservation release;
- temporary Aura, spell/cast, coordinator, Group/map and actor cleanup.

**F66m is accepted at aggregate Trusted simulator scope** by [#48218655598](https://github.com/tyrael9/core/actions/runs/48218655598). Its standalone scenario and the F42 predecessor gate both passed in the same full run; the private PR-safe simulator remains intentionally skipped by policy.

### Historical Group/Raid implementation plan (superseded by the current status above)

Historical sequencing note: earlier Phase 2c/3/4/5 text and initial 7C.6i diagnostic failures are retained only as chronology. They are superseded by the accepted 7C.6i Trusted result #49025225590 and the current 7C.6j implementation/validation status at the top of this document.

At the time of this snapshot, Group/Raid Phases 1/2a were accepted at pure/CI scope and Phase 2b static roster publication was Trusted-validated by [#48243435261](https://github.com/tyrael9/core/actions/runs/48243435261), with PR-safe [#48243444711](https://github.com/tyrael9/core/actions/runs/48243444711). The later live Map collector, 20/40-member four-Map reduction and global authority work have since been accepted at the boundaries recorded at the top of this document. This older plan is not the current sequence.

### F66k — actual Core impact-boundary denial (accepted)

Trusted [#48140057895](https://github.com/tyrael9/core/actions/runs/48140057895) proved live Polymorph CC protection after Smite dispatch and a competing ThreatBudget hold after baseline headroom measurement. Both real Core Spell impact denials preserved HP/Mana/GCD/cooldown/ThreatManager; only the in-flight action's row was released, and the competing row remained until fixture cleanup. Aggregate Runtime PASS succeeded.

### F66l — action-scoped CC/Interrupt/Dispel reservation terminal plumbing (pure/CI accepted)

The current code's pure regression covers required actionId+spellId, exclusive per-target/type owner competition, same-owner successor replacement, stale terminal safety, exact release and unrelated-row preservation. It is reservation infrastructure, not proof of a CC cast.

## Historical aggregate baseline — F66i code head 44145ad

Trusted push [#48006924020](https://github.com/tyrael9/core/actions/runs/48006924020) on [44145ad](https://github.com/tyrael9/core/commit/44145adb0ca24f5771c2862300d64873497d012d) passed pure Engine tests, report collector tests, Configure, the full Linux ARM64 / Vanilla 5875 server/realm build, simulator harness syntax, trusted fixture-secret preflight, and the Core-backed simulator. The simulator ended `passed=1 exitCode=0`; GDB inferior and timeout wrapper exited 0; aggregate `Runtime PASS`. Artifact [#16144327922](https://github.com/tyrael9/core/actions/runs/48006924020/artifacts/16144327922).

PR-safe [#48006936114](https://github.com/tyrael9/core/actions/runs/48006936114) passed pure tests, report collection, Configure, full ARM64 / Vanilla 5875 build and harness syntax; the private fixture-backed runtime was skipped by policy. This is historical F66i regression evidence, not F66j acceptance. F66i's exact own-action-exclusion test is pure-policy evidence; the old aggregate runtime did not dispatch F66j's CoreAction.
## F66i — ThreatBudget upper-bound admission regression (pure-policy accepted)

The pure Engine regression constructs a complete F66h-shaped UpperBound with separate DirectDamage and FlatSpellThreat rows. It proves the budget accepts the 30-point bound under 50 points of ranged headroom; action-scoped revalidation excludes its own 30-point reservation but keeps a competing 10-point hold; an unrelated action ID cannot hide the other row; exact releases clear only the specified rows; and an old snapshot epoch is Unknown. This validates the new `exceptThreatActionId` policy contract, not a real Spell::prepare/impact flow.

# Core-backed PartyBot combat simulator

## Historical aggregate gate — explicit Core reflect outcome and passive-target isolation

The last historical full pass was Trusted push [#47791086492](https://github.com/tyrael9/core/actions/runs/47791086492) on code head [ac87329](https://github.com/tyrael9/core/commit/ac8732902e08710c86da8452280182a2db5749c7), which passed the full Core-backed simulator, GDB inferior and timeout-wrapper checks. F66c recorded a real Human Priest Smite 585 cast (hostile health 100000>99984; threat 0>16); F66d recorded caster HP 1717>1699 and original hostile unchanged. Later Trusted [#47892760904](https://github.com/tyrael9/core/actions/runs/47892760904) passed F66c, reported Player heal true, and captured original-target Core `TargetInfo`: `miss=11` (`SPELL_MISS_REFLECT`) and `reflectResult=0` (`SPELL_MISS_NONE`), caster HP 1717>1698 and unchanged target HP. That proves Core selected reflection. The runner failed only because it additionally required `TargetInfo.processed=1`, which the fixture had not sampled before the active Spell object disappeared. The independent matrix correctly reported `playerHeal=1 smiteDamage=0`. Commit [0c6ddf1](https://github.com/tyrael9/core/commit/0c6ddf1d82beb43d351faed4bb6d241106c2e06f) removes the unobservable processed requirement, verifies the static reflectability bit read by the Spell constructor, and sets the hostile Passive/clears combat to isolate reflected damage from unrelated melee. Trusted [#47895228459](https://github.com/tyrael9/core/actions/runs/47895228459) is pending; no F66d/F66e aggregate acceptance is claimed yet.

Matching PR-safe [#47791102276](https://github.com/tyrael9/core/actions/runs/47791102276) passed pure Engine tests, report collection, Configure, the full ARM64 / Vanilla 5875 build and harness syntax. Fixture-secret preflight and the private Core simulator were skipped by PR policy; this is not a second runtime pass. The docs-only branch commits above tested code head [ac87329](https://github.com/tyrael9/core/commit/ac8732902e08710c86da8452280182a2db5749c7) do not change the simulator source.


## Latest aggregate gate — F66d/e/g/h accepted on Trusted Core runtime

Trusted [#47997497878](https://github.com/tyrael9/core/actions/runs/47997497878) on [1cbf585](https://github.com/tyrael9/core/commit/1cbf585d1f24a6869025facc02bb5f2871115116) passed pure tests, report collection, Configure, Linux ARM64 / Vanilla 5875 server build, simulator harness syntax, fixture-secret preflight and the full Core-backed simulator. The simulator reported `passed=1 exitCode=0`; GDB inferior and timeout-wrapper exited 0; the outer runner emitted every F66c/d/e/g/h gate and aggregate `Runtime PASS`. Artifact [#16141226743](https://github.com/tyrael9/core/actions/runs/47997497878/artifacts/16141226743).

PR-safe [#47997505405](https://github.com/tyrael9/core/actions/runs/47997505405) passed pure Engine tests, report collection, Configure, the full ARM64 / Vanilla 5875 build and harness syntax. Fixture-secret preflight and Core runtime were skipped by PR policy; that run is not a second runtime pass. Generic CI Build was skipped by path rules.

F66d observed a real 100% reflection Aura: Core TargetInfo recorded `miss=11` (`SPELL_MISS_REFLECT`) and `reflectResult=0`; reflected Smite damage was dispatched to the caster (HP 1717→1699) while the isolated passive hostile stayed at 100000 HP. Aura/SpellEntry cleanup passed. F66e observed a normal real Smite hit (hostile HP 100000→99981; 19 damage) and reconciled the actual ThreatManager delta of 19 with expected direct damage threat 19. F66g rejected a landed impact before irreversible side effects, then authorized one real Smite impact and proved actual direct-threat parity. F66h bounded the same loaded spell before impact: maximum applied damage 30 and estimated threat 30 contained the observed 19 damage / 19 threat.

The exact artifact contains the simulator logs and supporting runtime files. These results accept only the named Core-backed slices; they do not imply a production DPS action, class rotation, live-realm gameplay quality or deployment.

## F66a — loaded direct-damage SpellEntry shape and class-skill discovery

The scanner uses the actually loaded Vanilla 5875 SpellEntry store. Its bounded shape admits one School Damage effect, explicit `TARGET_UNIT_ENEMY / TARGET_NONE`, at most one chain target, no effect radius, channel, script, triggered child, AoE, periodic side path or weapon-proc path, and only finite nonnegative projectile speed. Projectile speed and reflectability are recorded rather than silently filtering such profiles. Swipe ranks 769/779/780 remain rejected because their chain-target count is greater than one.

Class-skill provenance intersects SkillLineAbility with SkillRaceClassInfo, including race/class masks and `SKILL_CATEGORY_CLASS`. The prior 117-row audit and its two class-skill matches were superseded by F66b's broader complete inventory. Static shape and eligibility remain discovery evidence only.

## F66b — complete profile/acquisition-route inventory (Trusted-accepted diagnostic)

Trusted [#47775309649](https://github.com/tyrael9/core/actions/runs/47775309649) on [aacae9e](https://github.com/tyrael9/core/commit/aacae9e051857368838b540fdcd5901787a674b3), artifact [#16040118124](https://github.com/tyrael9/core/actions/runs/47775309649/artifacts/16040118124), emitted and gated all 592 profile rows. Summary: `staticCandidates=592`, `classSkillCandidates=108`, `candidatesWithAcquisitionRoute=159`. The per-candidate audit includes mapped skill category, pet-skill rows, class-skill rows, non-trainable flags, `learnOnGetSkill`, LEARN_SPELL/SpellLearnSpell parents, talent cost, playercreateinfo starting spell matches, quest `RewSpell`, separately reported `RewSpellCast`, `SpellMgr::IsSpellValid`, projectile speed and reflectability. The shell runner verifies both field coverage and exact candidate-count consistency.

**Limit:** these acquisition-route counts are global loaded-data matches; they are not tied to one concrete Player's race/class, level, spellbook or live casting state. A nonzero route count cannot promote a profile to an action. `RewSpellCast` does not count as learning. Projectile and reflectable spells still require explicit impact/deflection handling. No F66 action is implemented or registered.


## F66c — real Human Priest spellbook and Smite cast (aggregate Trusted-accepted)

Code [b5cff50](https://github.com/tyrael9/core/commit/b5cff50e0b8725d28f08b808fded71400643847a) creates a real Human Priest through Core `Player::Create`, verifies Smite rank 1 / Spell 585 in `Player::HasSpell`, checks class/race eligibility and Player-specific `SpellMgr::IsSpellValid`, then completes a non-triggered `Player::CastSpell` against a live hostile Creature.

The original HP-only pass [#47791086492](https://github.com/tyrael9/core/actions/runs/47791086492) was superseded by the full F66c/d/e/g/h aggregate revalidation in Trusted [#47997497878](https://github.com/tyrael9/core/actions/runs/47997497878). The latest run proves the learned Player cast, direct damage, ThreatManager credit and cleanup alongside the later direct-impact gates.

## F66d — reflected Smite impact (Trusted-runtime accepted)

Original code [efae554](https://github.com/tyrael9/core/commit/efae554321a3b1ccfd88123f501886ca08ffc317) attaches a real Core 100% `SPELL_AURA_REFLECT_SPELLS` Aura to a hostile Creature and casts learned Smite rank 1. In Trusted [#47892760904](https://github.com/tyrael9/core/actions/runs/47892760904), F66d captured `missCondition=SPELL_MISS_REFLECT` (enum 11), `reflectResult=SPELL_MISS_NONE` (enum 0), caster HP 1717>1698 and unchanged original-hostile HP 100000>100000. Core source confirms `SpellCaster::CastSpell` constructs `Spell(..., victim=nullptr,...)`, so `m_canReflect` uses the static `SpellEntry::Internal & SPELL_INTERNAL_REFLECTABLE` bit; the dynamic caster/victim overload alone is not sufficient. The runner's extra `processed=1` condition was not observed before the Spell object disappeared; it does not negate the direct reflect result. The earlier theory of a separate 4% caster-side Magic resist was incorrect: Core's reflected self-target check returns `SPELL_MISS_NONE` before the normal hit roll. Commit [0c6ddf1](https://github.com/tyrael9/core/commit/0c6ddf1d82beb43d351faed4bb6d241106c2e06f) removes the unobservable processed requirement, verifies static reflectability, makes the hostile `REACT_PASSIVE`, clears combat/threat and checks no victim so unrelated melee cannot satisfy the caster HP delta. Temporary `SPELL_ATTR_EX3_ALWAYS_HIT` only makes a non-reflect fallback hit the original hostile instead of randomly missing/resisting; the reflect Aura decision remains real. The runner requires exact `miss=11`, `reflectResult=0`, passive target, caster damage, unchanged original target, and SpellEntry/Aura cleanup. Trusted [#47895228459](https://github.com/tyrael9/core/actions/runs/47895228459) is pending.

The initial combined rerun exposed an observation race: `Map::Update` ran `Player::Update/RegenerateAll` after reflected self-damage and restored HP before the fixture sampled it. Commit [40f756f](https://github.com/tyrael9/core/commit/40f756f2409af71e4e87e0bccde37d67d686153d) changed only the test observation loop to call the caster's `Unit::Update`, preserving the real Core SpellEvent/Spell::finish path while sampling before Player regeneration. The corrected Trusted [#47997497878](https://github.com/tyrael9/core/actions/runs/47997497878) reported `miss=11 reflectResult=0 casterHealth=1717>min:1699>final:1699 originalTargetHealth=100000>100000 cleanup=1` and exact F66d PASS. No reflection or damage assertion was weakened.

## F66e — normal Smite damage and separate threat-component parity (Trusted-runtime accepted)

Code [9e6e27f](https://github.com/tyrael9/core/commit/9e6e27f487158a59b6ac098355a2e7ec070c94b4) implements a real non-triggered Human Priest Smite cast and captures Core `Spell::TargetInfo`, applied HP loss and ThreatManager delta. Commit [24d1987](https://github.com/tyrael9/core/commit/24d19876ad09e6d00ed5e3773e5c8dfff51739bd) moves F66c/d/e out of `RunEngineCorePlayerSpellHealSmokeTest` into a dedicated `RunEngineCoreSmiteDamageSmokeTest`; the Test-map matrix reports `playerHeal` and `smiteDamage` independently. The shared-helper attribution issue was fixed by giving the Smite fixture its own independent stage; the current Trusted aggregate [#47997497878](https://github.com/tyrael9/core/actions/runs/47997497878) records `playerHeal=1` and `smiteDamage=1`. F66e is accepted at the named single-target Smite damage/threat-parity scope.

It takes actual hostile health loss as the applied post-mitigation damage. It then computes two separate expected threat components with Core ThreatCalcHelper::CalcThreat:
- direct damage: actual applied damage × SpellMgr::GetSpellThreatMultiplier, using the captured crit outcome;
- flat spell threat: the loaded SpellThreatEntry::threat only when CanCauseThreatOnMask admits the hit effect, calculated independently as non-critical threat.

The sum must match the actual hostile ThreatManager delta within 0.02 threat points. This also catches unmodelled proc/threat side effects because the fixture does not accept unexplained positive delta. The runner requires a structured summary and exact F66e PASS marker. A miss, reflect, missing target record, failed cast, non-closed profile, nonzero spellpower/resistance, threat mismatch or cleanup failure leaves DPS impact admission closed.

Trusted [#47997497878](https://github.com/tyrael9/core/actions/runs/47997497878) emitted the exact F66e summary `health=100000>99981 appliedDamage=19 actualDelta=19.000 expectedDirect=19.000 expectedFlat=0.000 threatParity=1 cleanup=1` and the exact F66e PASS marker. This is one normal single-target spell's damage/threat parity, not a Priest rotation or production DPS strategy.



## F66f — typed direct-damage impact identity contract (pure/build accepted)

`DirectDamageImpactContract.h` models one fully resolved hostile Unit target independently from the healer self-target contract. It rejects wrong/duplicate Unit GUIDs, multi-recipient or GO/Item fan-out, delayed effects, miss/reflection, deleted or already-processed rows. Its separate live identity contract binds the original caster, exact hostile, caster's Group membership, same Map/instance shard, both actors in-world/alive, and an attackable hostile Creature. This is value-only identity validation; it does not cast, reserve threat or register a DPS strategy.

## F66g — typed Core direct-damage pre-impact admission (Trusted-runtime accepted; test-only)

Core records a dedicated direct-damage defer intent separate from the healer-only self-heal admission contract. At impact it revalidates the exact resolved one-hostile TargetInfo shape and captured caster/Group/Map/instance/hostile identity before calling `PlayerAI::OnDirectDamageSpellCastPreImpactAuthorize`. The fixture's simulator-specific PlayerAI rejects a landed Smite with unchanged health, mana, ThreatManager, GCD and cooldown, then allows a real Smite and verifies Core HP loss and exact direct-threat parity. Trusted [#47997497878](https://github.com/tyrael9/core/actions/runs/47997497878) passed the exact F66g marker and aggregate Runtime PASS. Production PartyBotAI does not opt into this hook; this is not live DPS enablement.

## F66h — deterministic Core direct-damage/threat upper bound (Trusted-runtime accepted; diagnostic)

`SpellCaster::CalculateSpellEffectValueUpperBound` reproduces Core's level, spell-modifier and effect-dice calculation using the maximum inclusive dice endpoint without consuming RNG. `EstimateSupportedDirectDamageThreatUpperBound` is intentionally narrow: one hostile direct magic school-damage effect, no second/child/AoE/weapon-proc/script/proc paths, no live Aura holders on either actor, no unclosed spellpower or resistance modifiers, and explicit positive snapshot epoch / reservation TTL. It includes the maximum ordinary/critical applied damage, spell threat multiplier, `ThreatCalcHelper`, and an eligible flat `SpellThreatEntry` as a separate row.

The static `SpellEntry::IsReflectableSpell()` flag alone is not a current reflection result. Smite is metadata-reflectable even when the target has no reflect Aura. Actual live reflection is excluded by the empty-Aura precondition and, independently, the typed Core pre-impact gate rejects `SPELL_MISS_REFLECT` / nonzero reflect results before irreversible effects. The earlier unconditional static rejection was removed in [1cbf585](https://github.com/tyrael9/core/commit/1cbf585d1f24a6869025facc02bb5f2871115116), retaining the live gates.

Trusted [#47997497878](https://github.com/tyrael9/core/actions/runs/47997497878) accepted F66h with `profile=1 maxEffect=19.500 upperBoundValid=1 estimateComplete=1 impactRows=1 maxAppliedDamage=30 actualDamage=19 damageWithin=1 estimatedThreat=30.000 actualThreat=19.000 threatWithin=1 cleanup=1`. The conservative bound contains the real damage/threat in this no-Aura Smite fixture. This is a diagnostic estimate only: the Engine has not yet passed it into an actual DPS CoreAction's budget admission or terminal-reservation lifecycle.

## F65b — MainTank assist intent continuity (aggregate Trusted runtime accepted)

The five-Player Core fixture retains the A attack candidate, changes the live MainTank victim to B before dispatch, and requires stale A to reject with `dps_assist_main_tank_target_changed` without changing DPS selection/target/victim, target-A health or threat. A fresh snapshot then proves B selection/attack handoff. The Core preflight resolves live Group ID/map/instance and actor/MainTank membership, verifies the unchanged MainTank assignment, and checks the same MainTank's current victim at both Select and Attack. Unsupported hosts fail closed.

The fixture history matters because the initial failures were test-state errors, not policy relaxation requests. [25f6d0c](https://github.com/tyrael9/core/commit/25f6d0c649c7b0579dbc0719205c58e21b7f232c) stopped only the off-tank's outgoing attack after real threat seeding, preserving the secondary add's positive Tank threat row and DPS victim. [24617e4](https://github.com/tyrael9/core/commit/24617e4f3f0b84e7a791cdb510d84d07821c63e9) corrected the fresh-snapshot assertion after Select, without changing production policy. Final aggregate evidence is Trusted [#47750875481](https://github.com/tyrael9/core/actions/runs/47750875481); the complete matrix, simulator, GDB, wrapper and Runtime PASS gates are all clean. Artifact [#16030381762](https://github.com/tyrael9/core/actions/runs/47750875481/artifacts/16030381762).

**Evidence boundary:** F65b accepts the named stale-intent/fresh-handoff behavior and the shared Tank/DPS regression matrix. It does not imply full DPS action behavior, class rotation, production registration, or gameplay quality.


## F64b — five-Player Tank/DPS lease arbitration (trusted-runtime accepted 2026-12-06 PT)

Trusted push [#47695467302](https://github.com/tyrael9/core/actions/runs/47695467302) on [055be21](https://github.com/tyrael9/core/commit/055be21e11aeb6fbe819e03178dc5464e61e4ada) passed the complete ARM64 / Vanilla 5875 build and Core-backed simulator. The isolated real five-Player Core Group fixture retained a real MainTank primary target, a healer-peel hostile and a secondary hostile targeting the MainTank. Two Tank bots acquired different assignments: one TankPeel and one SplitAdd. Both Core target selections executed. The fixture then retained the first Tank's Attack candidate, transferred the peel lease to the second Tank, and required the stale candidate to fail final Core dispatch with unchanged victim, health and threat. The second Tank successfully executed Attack against its current leased SplitAdd. DPS selected the MainTank primary and proposed neither Select nor Attack against the off-tank SplitAdd.

The F64b summary reported all 18 required fields as 1: obsolete actor cleanup, second Tank installation, complete snapshot, encounter start, MainTankPrimary, first TankPeel, second Tank SplitAdd, distinct owners, both selections, stale-candidate selection/rejection/no-side-effect, current SplitAdd attack, DPS MainTank selection/SplitAdd exclusion, second Tank restoration and cleanup. The complete Test-map stage matrix—including F59a/F59b, F60a–F60c, F61a–F61d and tankLeaseArbitration—was all 1. Top-level simulator result was passed=1 exitCode=0; GDB inferior and timeout wrapper both exited 0; aggregate Runtime PASS completed. Artifact [#16007501326](https://github.com/tyrael9/core/actions/runs/47695467302/artifacts/16007501326).

PR-safe [#47695472753](https://github.com/tyrael9/core/actions/runs/47695472753) passed pure tests, report collector, Configure, Linux ARM64 / Vanilla 5875 server+realm build and simulator harness syntax; fixture secrets and private runtime were skipped by policy, not counted as a runtime pass. This is automated Core evidence, not a manual test-realm run or deployment authorization.

**Boundary:** this fixture accepts only the named lease-arbitration and stale-dispatch behaviour. It does not prove a complete sustained Tank loop, every multi-add encounter pattern, class rotations, DPS damage/threat-budget policy, or full 7C CC/interrupt/dispel/healer integration. Combat policies remain unregistered in production.

## F63b1–F63b4 — Warrior defensive spell evidence boundary (trusted-runtime accepted 2026-12-06 PT)

F63b1 is accepted at its read-only spell-profile/snapshot scope. Trusted push [#47608372645](https://github.com/tyrael9/core/actions/runs/47608372645) passed exact DBC/snapshot parity, noCast=1, full simulator, clean GDB/wrapper exits and aggregate Runtime PASS; artifact [#15970562343](https://github.com/tyrael9/core/actions/runs/47608372645/artifacts/15970562343). PR-safe [#47608375880](https://github.com/tyrael9/core/actions/runs/47608375880) passed public checks and skipped private runtime by design.

F63b2 is trusted-runtime accepted at its bounded Engine-action scope. Trusted [#47616142716](https://github.com/tyrael9/core/actions/runs/47616142716) passed the full Core-backed simulator and exact stale-GCD/+75% Block Aura assertions with unchanged threat/victim; artifact [#15974160501](https://github.com/tyrael9/core/actions/runs/47616142716/artifacts/15974160501). PR-safe [#47616146748](https://github.com/tyrael9/core/actions/runs/47616146748) passed public checks and skipped private runtime by design. This proves the Aura application, not a real blocked melee roll.

F63b3 adds Warrior Shield Wall (871) as a separate Engine action. Its eligibility requires a Warrior Tank/MainTank below 40% health, complete hostile closure, a unique live non-CC hostile targeting the Tank, a shield, Defensive Stance and a unique supported spell row. The exact profile is caster-self -75% Mod Damage Percent Taken across all schools (mask 127), ten-second duration and 30-minute recovery. The simulator requires a GCD-race rejection without side effects, then fresh Engine dispatch applying the real -75 Aura while preserving threat/victim and cleaning up. F63b4 adds a paired measurement of positive post-mitigation outputs from Core `Unit::CalculateMeleeDamage()` for the same hostile before/after the Aura. All damaging attack-table outcomes count; zero-damage outcomes do not. At least 32 positive samples per side and a post/pre mean ratio in (0.10, 0.35) are required. Trusted [#47638672710](https://github.com/tyrael9/core/actions/runs/47638672710) passed the F63b3/F63b4 fixture: 256 positive post-mitigation melee samples per side, average `141.33→35.41`, ratio `0.251`. The exact F63b4 PASS marker, simulator `passed=1 exitCode=0`, GDB inferior/wrapper exit 0 and aggregate Runtime PASS completed. PR-safe [#47638676297](https://github.com/tyrael9/core/actions/runs/47638676297) passed public checks. Artifact [#15983037114](https://github.com/tyrael9/core/actions/runs/47638672710/artifacts/15983037114); the action remains unregistered in production.

## F61a–F61d — Tank multi-add retarget and stale-target safety (trusted runtime validated 2026-12-04 PT)

F61a and F61b were accepted on trusted push [#47461416116](https://github.com/tyrael9/core/actions/runs/47461416116) and matching PR-safe [#47461419576](https://github.com/tyrael9/core/actions/runs/47461419576). F61a selected a second DPS-aggro hostile while one add was already on Tank, used real Core threat to cross the all-party ranged 130% switch threshold (Tank threat 20→220 against the highest competing party threat 150, including healer assist-threat), changed the second hostile's actual Core victim to Tank and preserved the first. F61b independently repeated select → invalidate → fresh snapshot → attack for a third healer-aggro add; Tank threat rose 0→200 against zero competing threat, the third hostile's Core victim switched to Tank, and both prior victims remained Tank.

F61c was added to close target deletion after selection but before attack-stage reevaluation. The fixture starts a fourth hostile on the healer, builds a complete five-Player snapshot, selects the healer-peel candidate at priority 320, executes the Core selection action and verifies snapshot invalidation. It then destroys the Creature through real Core Map removal (`Map::Remove(false)` + detachment verification), invalidates/rebuilds a complete snapshot, and requires the fourth GUID to be absent while the first three hostiles remain alive and target Tank. A new evaluation must contain no `core_attack_target` candidate, no candidate of any kind for the removed GUID and no selected action.

Trusted push [#47484065345](https://github.com/tyrael9/core/actions/runs/47484065345) on source head [7064755](https://github.com/tyrael9/core/commit/7064755ead4edffa9a394bee760047bb47395eb9) passed the full trusted simulator. Exact F61c metrics: `fourthAddStarted=1`, `initialSnapshot=1`, `candidateSelected=1`, `candidatePriority=320.0`, `selectionExecuted=1`, `selectionInvalidated=1`, `fourthAddDestroyed=1`, `freshSnapshot=1`, `fourthHostileAbsent=1`, `staleAttackCandidateAbsent=1`, `anyCandidateAbsent=1`, `noSelectionAfterRemoval=1`, `priorVictimsPreserved=1`, `cleanup=1`. Test-map `tankMultiTargetRemoval=1`; final five-Player cleanup passed; top-level simulator `passed=1 exitCode=0`; `World::GetExitCode()=0`; GDB inferior and timeout wrapper both exited 0; aggregate `Runtime PASS` was emitted. Artifact [#15917264858](https://github.com/tyrael9/core/actions/runs/47484065345/artifacts/15917264858). Matching PR-safe run [#47484068642](https://github.com/tyrael9/core/actions/runs/47484068642) passed pure Engine tests, report collector, Configure, ARM64 build and harness syntax; private runtime was skipped as designed.

**F61c evidence boundary:** F61c establishes the post-selection, post-Map-removal fresh-snapshot path and proves the removed GUID cannot produce a new candidate/action. It is distinct from F61d's retained-report dispatch race.

### F61d — retained attack report rejected after target Map removal (trusted runtime validated)

The same real five-Player fixture first reaches the fourth healer-aggro add after the F61c selection/invalidation sequence. While that fourth target is still live and selected, the test builds a complete snapshot, evaluates Tank threat policy and retains a selected `core_attack_target` report at priority 320. It removes/destroys the Creature from the actual Core Map without rebuilding the report or replacing its `DecisionContext`, then directly calls `ExecuteSelected` on the retained report. `PartyBotAI::ResolveUnitContext` re-resolves the target on the actor's current Map and returns exact reason `core_action_target_not_found_on_actor_map`; `CoreAction::ExecuteDetailed` maps this to `ActionResult::Impossible` / `CandidateStatus::ExecutionFailed`, before `AttackTargetAction::ExecuteCore` can invoke `Player::Attack`. The first three hostiles remain alive and targeting Tank.

F61d passed trusted push [#47485218670](https://github.com/tyrael9/core/actions/runs/47485218670) on source head [a5b1f68](https://github.com/tyrael9/core/commit/a5b1f688195850096c766702319fd710cdd1ed63). The retained report was evaluated while the fourth healer-aggro target remained live and selected `core_attack_target` at priority 320; the Creature was then removed from the real Core Map without rebuilding or replacing the report/context. Dispatch was attempted against that retained candidate and Core runtime re-resolution rejected it with exact reason `core_action_target_not_found_on_actor_map` as `CandidateStatus::ExecutionFailed` / `ActionResult::Impossible`. Exact fixture fields: `snapshotValid=1`, `candidateSelected=1`, `candidatePriority=320.0`, `targetDestroyed=1`, `dispatchAttempted=1`, `candidateRejected=1`, `noSideEffect=1`, `priorVictimsPreserved=1`, `cleanup=1`. The Test-map matrix reported `tankMultiTargetStaleDispatch=1` and retained `tankMultiTargetRemoval=1`; top-level simulator `passed=1 exitCode=0`, GDB inferior and timeout wrapper exited 0, and aggregate Runtime PASS completed. Artifact [#15918522045](https://github.com/tyrael9/core/actions/runs/47485218670/artifacts/15918522045). Matching PR-safe [#47485224220](https://github.com/tyrael9/core/actions/runs/47485224220) passed pure Engine tests, report collector, Configure, Linux ARM64 / Vanilla 5875 server+realm build and harness syntax; its secret-backed runtime was skipped by design. Generic CI Build workflows [push #47485218641](https://github.com/tyrael9/core/actions/runs/47485218641) and [PR #47485224223](https://github.com/tyrael9/core/actions/runs/47485224223) were skipped by branch rules, not failed.
**Evidence boundary:** F61d closes the named synchronous AttackTargetAction dispatch-time stale-target race. It does not establish class-specific Tank rotations, Taunt/Growl, defensive skills, complete Tank-loop behavior, or party-wide add ownership/split arbitration.

## F56d — SpellScript lifecycle fixture (trusted runtime validated)

Trusted push [#2467](https://github.com/tyrael9/core/actions/runs/46241413276) on source/test HEAD a8bb948 passed the full Core runtime. The real Lesser Heal SpellEntry was temporarily wired to a ScriptMgr SpellScript: two script objects were created/initialized; one cast was accepted and exercised OnSuccessfulStart, OnCast, OnEffectExecute, OnHit, OnAfterHit and OnSuccessfulFinish; the second was rejected in OnCheckCast with no heal or success callbacks. The exact marker recorded healGain=55, rejectedHeal=0 and scriptSlotRestored=1, with all parity flags set. Final Runtime PASS and normal GDB exit; artifact [#15302591071](https://github.com/tyrael9/core/actions/runs/46241413276). PR-safe #2468 passed pure/build/syntax; runtime skipped by design.

## F56e — Flash of Light ScriptEffect child-heal/threat fixture (trusted runtime validated)

The pinned Core's Paladin `EffectScriptEffect` handler has a hard-coded Flash of Light branch gated by family/icon and invokes triggered child spell 19993. The fixture checks loaded spell 19750 is Paladin family, icon 242 and has the exact single ScriptEffect slot; child 19993 has the expected Heal effect. It temporarily instruments 19993 with a ScriptMgr SpellScript, executes the real root ScriptEffect, and checks child factory/init/effect/OnHit callback, positive effective healing, no positive flat spell-threat rows on root or child, per-hostile deltas on the healer/caster entry, unchanged healed-recipient entries, and exact ScriptMgr slot/SpellEntry restoration.

The first trusted run #2469 failed because it read `ThreatManager::getThreat(target)` rather than the healer entry. The corrected code on `c9a9c5d` passed PR-safe [#2485](https://github.com/tyrael9/core/actions/runs/46251755527) and trusted push [#2484](https://github.com/tyrael9/core/actions/runs/46251750754). Its marker showed `healGain=70`, expected per-hostile threat `17.500`, actual healer threat `17.500/17.500`, recipient threat delta `0.000/0.000`, callback/threat parity `1`, and ScriptMgr restoration `1`; the full run reached Runtime PASS. Artifact [#15306502615](https://github.com/tyrael9/core/actions/runs/46251750754/artifacts/15306502615).

Only this root/child pair is covered; all other hard-coded ScriptEffect and DB `spell_scripts` paths remain unsupported. This is not a Paladin adapter.


## F55c — deferred hostile-reference identity drift (trusted runtime validated 2026-11-28 PT)

F55c extends the real five-Player Core spell-admission fixture. The healer begins with exactly two live hostile-reference sources. The real instant self-targeted Desperate Prayer (19236) SpellEvent is queued and its captured hostile GUID set is inspected. While the event remains queued, the fixture adds threat from a third already-live hostile actor, proving the recipient's live hostile-reference set grows from two to three. It deliberately leaves the caster/recipient GUID, live Group and Map/Instance unchanged, so the new rejection cannot be attributed to the F55b context checks.

The Core impact check rejects the stale captured set before the pre-impact authorization callback or any deferred effect. The trusted run requires unchanged health, mana and threat deltas, no GCD/cooldown consumption, exactly one Failed (not Interrupted) terminal, cleared current Spell, reaped SpellEvent, restored original hostile-reference GUIDs/threat values and restored AI adapter. The observed F55c metrics include gate=1, castAccepted=1, queuedBeforeMutation=1, capturedSetMatches=1, lateReferenceAdded=1, currentSetExpanded=1, groupUnchanged=1, authorizeSkipped=1, terminalOnce=1, terminalFailed=1, currentSpellCleared=1, eventReaped=1, noEffects=1, spellReadyAfter=1, noGcdAfter=1, referenceSetRestored=1, adapterRestored=1 and expectedGroupId=6. The Core log reached the exact mismatch branch expectedCount=2 currentCount=3.

Source commit [6a2a1eed](https://github.com/tyrael9/core/commit/6a2a1eed3baeb2d0646df8ef199faa980aacc15b) is covered by PR-safe [#2385](https://github.com/tyrael9/core/actions/runs/46184737867) (success) and trusted push [#2384](https://github.com/tyrael9/core/actions/runs/46184732906) (success). The trusted run passed the pure Engine tests, report collector, Configure, full ARM64 Server/Realm build, fixture-secret preflight and Core-backed simulator; it reached final Runtime PASS and GDB exited normally. Artifact: [#15279712331](https://github.com/tyrael9/core/actions/runs/46184732906/artifacts/15279712331).

The earlier trusted run [#2378](https://github.com/tyrael9/core/actions/runs/46181763333) failed before F55c cast admission because F54n intentionally left a third hostile reference in the shared fixture (gate=0, refsBefore=3). The correction snapshots/restores that state and constructs the isolated two-reference baseline, so #2384 now closes this fixture setup issue. F55c proves hostile-reference identity stability only; it does not prove threat-value changes on stable references or the complete proc/child/script threat graph.


## F55d — queued same-reference threat-value drift (trusted runtime validated 2026-11-28 PT)

The five-Player Core fixture creates an isolated two-reference baseline and queues the real instant self-targeted Desperate Prayer (19236) deferred SpellEvent. After prepare captures the two hostile source GUIDs and raw threat values, the fixture increments the value on one already-present HostileReference. It verifies that the live GUID set remains identical (two references), while the captured value snapshot differs; Group, Map, Instance, caster and recipient identity remain unchanged.

At impact Core reaches the distinct `impact threat-recipient values changed` branch with matching expected/current counts and the changed hostile GUID plus expected/current raw float values. The mandatory runner assertions require authorization to be skipped, one Failed (not Interrupted) terminal, cleared current Spell, reaped event, unchanged health/mana and committed post-mutation threat values, no GCD/cooldown/effect side effects, restored AI adapter, and exact restoration of the original hostile-reference set and values.

Validation for source commit [b31e259](https://github.com/tyrael9/core/commit/b31e25960e1fa94c3474d6e98b5086738d5e8666):
- Trusted push [#2396](https://github.com/tyrael9/core/actions/runs/46200921254): **success**. The dedicated F55d PASS marker was present, aggregate `Runtime PASS` was reached, and GDB reported normal process exit.
- PR-safe [#2397](https://github.com/tyrael9/core/actions/runs/46200927420): **success** for pure tests, report collector, Configure, full ARM64 Server/Realm build and harness syntax. The simulator itself was skipped in the PR context because the private fixture credentials are intentionally unavailable there.
- Simulator log artifact: [#15286251728](https://github.com/tyrael9/core/actions/runs/46200921254/artifacts/15286251728).

This closes only same-reference raw-value revalidation for the self-recipient used by the existing instant self-heal safety path. It does not authorize cast-time or party-target healing, prove actual successful-heal threat deltas across every target's hostile-reference list, or close the helpful-proc/SpellScript/AuraScript/triggered-child graph. `HostileRefManager::threatAssist` fans out over the references attached to the healed target; a multi-target spell would require a separate snapshot/delta proof for every successful target. The `m_timer > 0` deferred-cast veto and the no-production-healer-registration rule remain in force.


## F55e — non-empty stable threat-snapshot positive comparison (trusted runtime validated 2026-11-28 PT)

The five-Player fixture queues the same real instant self-targeted Desperate Prayer (19236) deferred SpellEvent used by F55d. After Core prepare captures two live hostile-source GUID/raw-threat pairs, and before F55d mutates either reference, the simulator re-reads the target Player's live HostileRefManager. It canonicalizes the source GUID set and the (source GUID, raw Core threat float) pairs, then compares both with the exact value-only helpers used inside Core's protected impact-context method: `IsExactDirectHealThreatRecipientSet` and `IsExactDirectHealThreatRecipientSnapshot`. The fixture requires a non-empty two-reference set and exact equality. It does not call or expose Spell's protected impact-context method, authorize the spell or commit the heal; it is a read-only positive comparator probe immediately before the F55d negative mutation in the same queued SpellEvent.

Trusted push [#2408](https://github.com/tyrael9/core/actions/runs/46210865935) for source [274211f](https://github.com/tyrael9/core/commit/274211f55a3d16c09274bbb10a1af5c658d9affc) passed the full pipeline: pure Engine tests, report collector, Configure, ARM64 Server/Realm build, harness syntax, trusted fixture-secret preflight and Core-backed simulator. The log reports `stableSnapshotAccepted=1`, `sameGuidSet=1`, `snapshotChanged=1` after mutation, `groupUnchanged=1`, `authorizeSkipped=1`, `terminalOnce=1`, `terminalFailed=1`, `eventReaped=1`, `noEffects=1`, `referencesRestored=1` and `adapterRestored=1`. The F55e PASS marker and F55d rejection marker both appeared; final `Runtime PASS` was reached and GDB exited normally. Artifact: [#15290126589](https://github.com/tyrael9/core/actions/runs/46210865935/artifacts/15290126589).

The matching PR-safe [#2409](https://github.com/tyrael9/core/actions/runs/46210870373) passed pure Engine tests, report collector, Configure, full ARM64 Server/Realm build and harness syntax. Private-fixture runtime was intentionally skipped in PR context.

F55e is limited to the current self-recipient instant-heal fixture and the value-only comparator. It does not prove a committed positive heal, actual threat deltas across every successful target's hostile-reference list, multi-target support, helpful-proc/child/script closure, cast-time admission or terminal/resource/reservation lifecycle. Keep the `m_timer > 0` veto and no-production-healer-registration rule.

## F55f — successful direct-heal threat fan-out/deltas (trusted runtime validated 2026-11-28 PT)

The fixture executes a real direct instant heal against one recipient with exactly three live hostile references. It verifies the exact recipient set, confirms no positive `spell_threat` table bonus applies and all three hostile owners allow assist threat, then compares each actual ThreatManager delta with the Core-derived per-reference amount.

Trusted push [#2429](https://github.com/tyrael9/core/actions/runs/46211975563) measured `healGain=496`, `refCount=3`, expected and actual deltas `82.667/82.667/82.667`, and `deltaMatches=1`; artifact [#15289364772](https://github.com/tyrael9/core/actions/runs/46211975563/artifacts/15289364772). The F56a regression push [#2433](https://github.com/tyrael9/core/actions/runs/46217025980) repeated the fixture with `healGain=325` and `54.167/54.167/54.167`, again `deltaMatches=1`; artifact [#15292975909](https://github.com/tyrael9/core/actions/runs/46217025980/artifacts/15292975909). The full simulator reached final Runtime PASS and GDB exited normally.

This proves the actual assist-threat fan-out for one successful heal target and every hostile reference attached to that target. It does not prove arbitrary multi-target selector behavior, all possible spell threat bonuses, child/script closure or cast-time healing.

## F56a — typed fail-closed effect-closure risk inventory (trusted CI/runtime regression passed)

Commits [`c77dacb`](https://github.com/tyrael9/core/commit/c77dacbd73ad7ae08834cc096f65727b9d9cad30) and [`329b002`](https://github.com/tyrael9/core/commit/329b0025f817e19926f80c322476d0c8ae421441) added a bitwise inventory separating active AuraScript, hard-coded helpful proc, helpful-proc flags, configured SpellScript, TriggerSpell, TriggerMissile, Dummy and ScriptEffect. The estimator's existing bool predicates now delegate to these classifiers; compile-time and pure Engine tests verify each risk and combinations without changing the fail-closed outcome.

PR-safe [#2434](https://github.com/tyrael9/core/actions/runs/46217030337) and trusted push [#2433](https://github.com/tyrael9/core/actions/runs/46217025980) passed. The trusted run completed the full ARM64 build and simulator regression, including F54f/g/h and F55f; artifact [#15292975909](https://github.com/tyrael9/core/actions/runs/46217025980/artifacts/15292975909). This is an auditability/classification improvement only; it does not close arbitrary script or child paths and does not permit any additional cast shape.

## F56b — shared Core AuraProc result/charge contract (trusted and PR CI passed)

`AuraProcResultContract.h` extracts Core's interpretation of `SPELL_AURA_PROC_CANT_TRIGGER`, `SPELL_AURA_PROC_FAILED` and `SPELL_AURA_PROC_OK` into a shared value contract. Core's `HandleTriggers` path and standalone Engine tests consume the same helper. Tests cover charge consumption/retention and the `SPELL_ATTR_PROC_FAILURE_BURNS_CHARGE` exception. Trusted push [#2443](https://github.com/tyrael9/core/actions/runs/46222634634) and PR-safe [#2444](https://github.com/tyrael9/core/actions/runs/46222638723) passed. This shares semantics and tests; it does not authorize a new spell shape.

## F56c — AuraScript callback and child-heal fixture (trusted runtime validated)

The initial fixture used a non-triggered Desperate Prayer cast by a summoned Creature. Trusted push [#2455](https://github.com/tyrael9/core/actions/runs/46230394040) compiled successfully but failed its runtime assertion: `CastSpell` returned `SPELL_CAST_OK` without applying the Priest-only spell effect to the Creature; no root callback or child heal occurred.

Current HEAD [`75b25e7`](https://github.com/tyrael9/core/commit/75b25e7e2bcf3f6122c7e8cf8cdb199d394de5d7) dispatches synthetic `ProcSystemArguments` through the real Core `SpellCaster::ProcDamageAndSpell` entry point, applies the root through Core `DealHeal`, and lets the real AuraScript `OnProc` cast one triggered Lesser Heal child. Assertions cover the attacker/recipient OnCheckProc split, exactly one OnProc, no recursive child proc check, positive root/child effective gains and matching ThreatManager deltas across two hostile references. Deferred procs are drained only from the fixture Creature's own queue.

This proves a scoped Core callback-dispatch/child-effect path, not natural Player spell-cast proc generation or arbitrary AuraScript/SpellScript closure. Trusted push [#2461](https://github.com/tyrael9/core/actions/runs/46233412925) passed the full ARM64/Core simulator: rootGain=380, childGain=51, totalGain=431; both hostile ThreatManager deltas were exactly 107.750; callbackParity=1 and threatParity=1; final Runtime PASS and normal GDB exit. Artifact [#15299357992](https://github.com/tyrael9/core/actions/runs/46233412925/artifacts/15299357992). Matching PR-safe [#2462](https://github.com/tyrael9/core/actions/runs/46233416812) passed pure/build checks; private runtime was skipped by design.

## F54s — queued recipient leaves the Group (trusted runtime validated 2026-11-27 PT)

Trusted push [#46065342721](https://github.com/tyrael9/core/actions/runs/46065342721) on F54s code [9648f47](https://github.com/tyrael9/core/commit/9648f476cc1b2b6ff456b8b7b11e5e7413838627) passed the full Linux ARM64 / Vanilla 5875 Core-backed simulator through final Runtime PASS; GDB reported normal inferior exit. Matching PR-safe build [#46065350461](https://github.com/tyrael9/core/actions/runs/46065350461) passed.

The real five-Player fixture queued Desperate Prayer, changed the exact queued Spell selector to TARGET_UNIT_PARTY, set its explicit Unit target to a live non-leader recipient and called Core Group::RemoveMember(guid, GROUP_LEAVE) before impact. The Player remained live in its Map/World but no longer belonged to the Group. Core impact-time resolution produced this authoritative rejection:

```text
resolved self-heal shape rejected: spell=19236 caster=42 targetUnit=44 targetCount=0 goCount=0 itemCount=0 targetGuid=0 delay=0 effectMask=0 miss=0 reflect=0 deleted=0 processed=0
```

The F54s marker passed every lifecycle/effect gate: castAccepted=1 queuedBeforeRemoval=1 selectorChanged=1 inputTargetChanged=1 memberRemoved=1 recipientStillLive=1 membersAfterLeave=4 coreRejected=1 authorizeSkipped=1 terminalOnce=1 currentSpellCleared=1 eventReaped=1 healerHealth=858/858 recipientHealth=858/858 mana=2896/2896 threatDelta=0.000 noEffects=1 spellReadyBefore=1 noGcdBefore=1 spellReadyAfter=1 noGcdAfter=1 selectorRestored=1 memberRestored=1 subgroupRestored=1 instanceValidRestored=1 locationRestored=1 leaderRestored=1 assistantRestored=1 adapterRestored=1. The runner independently gates the original GUID, empty resolved set, all side-effect/restoration fields and dedicated F54s PASS marker.

## F54t — queued recipient leaves Map/World but remains in Group (trusted runtime validated)

F54t tests the lifecycle transition complementary to F54s: the target stays in the five-Player Group but is removed from the source Map/World. After queueing Desperate Prayer as a self-heal and redirecting the exact queued Spell to TARGET_UNIT_PARTY with the selected member's GUID, the fixture calls Core Map::Remove(player, false). The Player allocation and Group link remain intact, while Core removes the Player from the source Map and clears its current Map pointer. The fixture therefore checks the detached pointer with nullable FindMap(), not the asserting GetMap().

Trusted push [#46101473753](https://github.com/tyrael9/core/actions/runs/46101473753) passed the full Linux ARM64 / Vanilla 5875 build and fixture-backed Core simulator through final Runtime PASS; GDB reported [Inferior 1] exited normally. Artifact [#15245543306](https://github.com/tyrael9/core/actions/runs/46101473753/artifacts/15245543306). The exact marker reported expectedTargetGuid=44 mapRemoved=1 groupPreserved=1 queuedGuidRetained=1 coreCanceled=1 authorizeSkipped=1 terminalOnce=1 terminalInterrupted=1 currentSpellCleared=1 eventReaped=1 eventUpdates=4 healerHealth=858/858 recipientHealth=858/858 mana=2896/2896 threatDelta=0.000 noEffects=1 spellReadyBefore=1 noGcdBefore=1 spellReadyAfter=1 noGcdAfter=1 selectorRestored=1 mapRestored=1 worldRestored=1 locationRestored=1 groupRestored=1 subgroupRestored=1 instanceValidRestored=1 leaderRestored=1 assistantRestored=1 adapterRestored=1. The runner independently required the Core cancellation diagnostic to include the same GUID and targetUnit=0, followed by its dedicated F54t PASS marker.

The first trusted attempt [#46091586901](https://github.com/tyrael9/core/actions/runs/46091586901) passed secret preflight, build and F54o/F54q/F54r/F54s but aborted in the fixture: Map::Remove(false) reset m_currMap, then the fixture called GetMap(), triggering Core's non-null Map assertion. Commit [818b164](https://github.com/tyrael9/core/commit/818b164fc319dd2fc7436aa7b5ac56c1cc027cf4) changes only the two detached-target nullable checks to FindMap(); all behavior assertions remain unchanged. Commit [2bb57ae](https://github.com/tyrael9/core/commit/2bb57ae547d29e76142dd65d61c09dd97bda8de4) adds f54tPassed to the simulator-level aggregate return condition.

## F54u — queued Group recipient moves to another Map/instance (trusted runtime validated)

F54u keeps the selected non-leader live in World and linked to the original five-Player Group, but transfers it from the caster's source Map to a disposable Stockades (map 34) dungeon instance. The queued Spell retains the exact TARGET_UNIT_PARTY GUID. At impact the Player resolves from the destination Map, while both source-Map lookups fail. Core's `CheckCast(false)` rejects the queued cast before pre-impact authorization.

The terminal callback is observed exactly once with the matching action/encounter IDs, `engineAction=1`, `success=0`, and `interrupted=0`. This distinction matters: Core finishes this rejected cast as Failed; it does not call `Spell::cancel`, so it is not an interrupted terminal. The simulator additionally verifies no health/mana/per-hostile-threat/cooldown/GCD effects, current-spell clearing, event reaping, restoration to the source Map/instance/position, restored Group and PlayerAI state, released destination GroupBind and deletion of the temporary Map.

Trusted push [#46126127168](https://github.com/tyrael9/core/actions/runs/46126127168), HEAD [`ae1f3f9`](https://github.com/tyrael9/core/commit/ae1f3f9857caed9276b2b74d61b48057383f6162), passed the full Linux ARM64 / Vanilla 5875 build, fixture-backed simulator, final `Runtime PASS`, artifact upload and normal GDB exit. The exact marker recorded `expectedTargetGuid=45`, `sourceCannotResolve=1`, `liveOnDestination=1`, `coreRejected=1`, `authorizeSkipped=1`, `terminalOnce=1`, `terminalFailed=1`, `terminalSuccess=0`, `terminalInterrupted=0`, `terminalEngineAction=1`, `noEffects=1`, and all cleanup/restoration flags. Artifact [#15256176251](https://github.com/tyrael9/core/actions/runs/46126127168/artifacts/15256176251). Matching PR-safe run [#46126133153](https://github.com/tyrael9/core/actions/runs/46126133153) passed.

The previous run [#46120990673](https://github.com/tyrael9/core/actions/runs/46120990673) passed the C++ fixture gates but the shell parser incorrectly looked for F54t's missing-target log (`targetUnit=0`). F54u's target is still live, merely on another Map, so Core logs a `CheckCast(false)` rejection with `target=<guid>`. [`a482511`](https://github.com/tyrael9/core/commit/a482511b944ae274f814de4eb7f1156507fefe6a) / [`19801d8`](https://github.com/tyrael9/core/commit/19801d82788215a58568e1aeadd19a10be2a68b1) corrected the Failed terminal semantics and runner payload assertions; [`ae1f3f9`](https://github.com/tyrael9/core/commit/ae1f3f9857caed9276b2b74d61b48057383f6162) matched the exact `CheckCast(false)` log fields. The gate remains strict.


## Earlier trusted runtime — F54r late recipient re-resolution (2026-11-27 PT)

Trusted push [#45989668353](https://github.com/tyrael9/core/actions/runs/45989668353), source commit [`86f0159`](https://github.com/tyrael9/core/commit/86f015905e57dc307e0fbc0e8d8201d8d2bc5b43), passed pure PartyBotEngine tests, report collection, Configure, full Linux ARM64 / Vanilla 5875 Server+Realm build, simulator harness syntax, fixture-secret validation, the complete Core-backed simulator, artifact upload and teardown. The F54r marker and Core target-resolution log were present, the simulator emitted final `Runtime PASS`, and GDB reported normal inferior exit. Artifact [#15193014251](https://github.com/tyrael9/core/actions/runs/45989668353/artifacts/15193014251). Matching PR-safe build [#45989678389](https://github.com/tyrael9/core/actions/runs/45989678389) passed pure tests, report collection, Configure, full ARM64 compile and harness syntax; private fixture runtime is intentionally skipped in PR context.

**F54r — late deferred-recipient re-resolution.** The fixture accepted and queued an instant Desperate Prayer self-heal, then changed the exact queued SpellEntry selector from caster-only to `TARGET_UNIT_PARTY` and its explicit target to the live Group main tank. Core's `FillTargetMap` rebuilt the impact recipient set and the deferred self-heal shape gate rejected it before authorization. The authoritative Core line was:

```text
resolved self-heal shape rejected: spell=19236 caster=42 targetUnit=41 targetCount=1 goCount=0 itemCount=0 targetGuid=41 delay=219 effectMask=1 miss=0 reflect=0 deleted=0 processed=0
```

The simulator marker was:

```text
castAccepted=1 queuedBeforeMutation=1 selectorChanged=1 inputTargetChanged=1 terminalRejected=1 authorizeSkipped=1 terminalOnce=1 currentSpellCleared=1 eventReaped=1 eventUpdates=4 healerHealth=858/858 tankHealth=858/858 mana=2896/2896 threatDelta=0.000 noEffects=1 spellReadyBefore=1 noGcdBefore=1 spellReadyAfter=1 noGcdAfter=1 selectorRestored=1 adapterRestored=1 expectedTargetGuid=41
```

No heal, mana, hostile-threat, cooldown or GCD side effect occurred. The rejection terminal was correlated exactly once; the current-spell slot cleared; the event was reaped after four Core Unit updates; and the temporary SpellEntry selector and PlayerAI adapter were restored. F54p and F54q remain separately trusted-runtime validated by [#45985309581](https://github.com/tyrael9/core/actions/runs/45985309581) and [#45986860527](https://github.com/tyrael9/core/actions/runs/45986860527), with artifacts [#15191213498](https://github.com/tyrael9/core/actions/runs/45985309581/artifacts/15191213498) and [#15191944206](https://github.com/tyrael9/core/actions/runs/45986860527/artifacts/15191944206).



F54m remains trusted-runtime validated in [#45932033065](https://github.com/tyrael9/core/actions/runs/45932033065): four successful nested casts healed all five Group Players, both hostile ThreatManagers matched 253.000 incremental threat, the cyclic fifth child was rejected exactly five times and all temporary state was restored. Artifact: [#15168729927](https://github.com/tyrael9/core/actions/runs/45932033065/artifacts/15168729927). F54k's random HoT interval passed in [#45889183898](https://github.com/tyrael9/core/actions/runs/45889183898), artifact [#15150693633](https://github.com/tyrael9/core/actions/runs/45889183898/artifacts/15150693633). F54l's school-aware absorb matching passed in [#45909113490](https://github.com/tyrael9/core/actions/runs/45909113490), artifact [#15158903603](https://github.com/tyrael9/core/actions/runs/45909113490/artifacts/15158903603).

### Earlier aggregate simulator baseline — F55s and F56i–F56s accepted; F56p/F56q/F56r/F56s evidence is recorded below

The current source/test head [`da7f9a50`](https://github.com/tyrael9/core/commit/da7f9a50de6b753d390232ade882f89e1fa6b9c6) passed Trusted push [#5006](https://github.com/tyrael9/core/actions/runs/49076015037) and PR-safe [#5007](https://github.com/tyrael9/core/actions/runs/49076018926). Trusted completed pure Engine tests, report collector, Configure, full Linux ARM64 / Vanilla 5875 build, harness syntax, fixture-secret preflight, Core-backed simulator, log upload and cleanup. F55s transfer/HealReservation and F56m–F56o ScriptEffect child fixtures ran in that simulator; F56n accepted its positive callback path with decoyHealGain=76 and exact one-reference healer-threat delta 38.000. F56o accepted the post-CheckCast target-death race with `acceptedCheck=1 invalidated=1 controlHealth=1/1 decoyHealth=1/0 decoyHealGain=0`, zero measured threat deltas and complete callback/ScriptMgr/actor cleanup. CoreMapLifecycle=1, simulator passed=1/exitCode=0 and aggregate Runtime PASS. Artifact [#16660402490](https://github.com/tyrael9/core/actions/runs/49076015037/artifacts/16660402490). PR-safe passed public validation; its secret-backed simulator was skipped by policy. The F60c bounded sample recorded 14 attempts / ten real landed Core swings, three real DPS pressure events / 75 damage, DPS threat 25→100, healer threat 260→326.7 and Tank threat 399; strict lead, victim retention and cleanup were all 1. F60a/F60b repeated with ten natural swings, ten real heals / 400 effective healing and ten healer-threat increases. F61a–F61d all passed: retarget/fresh snapshot, repeated add churn, stale-target removal before attack, stale-dispatch rejection and prior-victim preservation. The complete Test-map matrix and CoreMapLifecycle passed; every top-level simulator stage reported success; simulator passed=1/exitCode=0, GDB inferior and 10-minute timeout wrapper exited 0, and aggregate Runtime PASS completed.

F56i remains accepted by Trusted [#49034097182](https://github.com/tyrael9/core/actions/runs/49034097182): targetRefs=2, decoyRefs=1, exactTarget=1, decoyUnhealed=1, recipientThreatPreserved=1, noThreatLeak=1, threatParity=1, callbackParity=1, ScriptMgr restoration and cleanup all passed. F56j is accepted at its named Core child-veto boundary by Trusted [#49036529987](https://github.com/tyrael9/core/actions/runs/49036529987): real child 19993 factory/init/check callbacks each ran once, OnCheckCast rejected it before effect/hit callbacks, and recipient/decoy HP plus all measured healer/recipient threat entries remained unchanged (noEffects=1). The full Core-backed simulator and aggregate Runtime PASS succeeded on code head [`9b95b09`](https://github.com/tyrael9/core/commit/9b95b090af6ae51a2c65cd77c1339b2554729644).

F55r is a targeted H3 lifecycle regression in a five-member/four-Bot Core Group fixture; it does not replace the 20/40-member/four-Map product-scale acceptance contract. The source fixture was corrected in [cf570f8](https://github.com/tyrael9/core/commit/cf570f8457e3955c134ae704251eff5a077bf7bb), and the Trusted runner now requires its fresh Group/coordinator/encounter preconditions as well as every teardown and HealReservation cleanup field ([ec05048](https://github.com/tyrael9/core/commit/ec05048f0e8073296e1cc6ba023c5308f079dce6)). The first attempt on [#49047100767](https://github.com/tyrael9/core/actions/runs/49047100767) exposed a fixture setup defect: F55r incorrectly reused the already-closed F52f wipe coordinator instead of starting a new observed encounter after the intervening Map-transfer fixtures. The revised fixture verifies a live five-member same-Map Group, reacquires one shared Coordinator on all four Bots, starts a fresh encounter through Core combat observation, and only then calls real Group::Disband. The corrected Trusted push [#49049897891](https://github.com/tyrael9/core/actions/runs/49049897891) accepted F55r: sourceReady, botCoordinatorsReacquired, coordinatorShared, encounterActiveBefore, all four row/disband/member/Bot-release/encounter-close/Heal-cleanup fields and the exact PASS marker all passed; CoreMapLifecycle=1, simulator passed=1 exitCode=0, GDB inferior exit=0, wrapper exit=0 and aggregate Runtime PASS. Artifact [#16648778000](https://github.com/tyrael9/core/actions/runs/49049897891/artifacts/16648778000). PR-safe runtime skipping cannot accept this scope by itself.

## F55s — cross-Map human Group target transfer (Trusted Core runtime accepted)

F55s transfers a non-PartyBot human Group member from the source Map through real `Map::Remove(player, false)` to a distinct Stockades dungeon Map through `Map::Add`, while retaining the Group slot. Source-roster reconciliation releases both owner HealReservations for the departed target and preserves an unrelated target row. The test then returns the human to the source Map and verifies new binding generations, Group restoration, released instance bind, destination Map deletion and cleanup.

Trusted [#49069964047](https://github.com/tyrael9/core/actions/runs/49069964047) on [cfc135ed](https://github.com/tyrael9/core/commit/cfc135eda790cb20e5a9a7e0449f2e6e84c935cb) passed all 16 F55s marker fields, CoreMapLifecycle, simulator, GDB/timeout and aggregate Runtime PASS; artifact [#16658186252](https://github.com/tyrael9/core/actions/runs/49069964047/artifacts/16658186252). PR-safe [#49069967653](https://github.com/tyrael9/core/actions/runs/49069967653) passed full public validation.

F56k's inverse-reference fixture was added in [acd3d09](https://github.com/tyrael9/core/commit/acd3d09e30349308e12205fe23d469fe3e097616) and runner-gated in [9c12a43](https://github.com/tyrael9/core/commit/9c12a43c6617bdf2ccfd357e1afd47d53bcec135). Trusted [#49045161754](https://github.com/tyrael9/core/actions/runs/49045161754) accepted it on [d68712da](https://github.com/tyrael9/core/commit/d68712daebde61276f87d64eb65ca3809ea0ff42): targetRefs=2, decoyRefs=1, targetHealth=1/1, decoyHealth=1/68, expected/actual decoy per-reference healer threat=33.500, target healer/recipient deltas=0, decoy recipient threat=0, callbackParity=1, noCrossRecipientThreat=1, threatParity=1, ScriptMgr restoration=1 and cleanup=1. F56k PASS, FlashOfLightScriptEffect=1, CoreMapLifecycle=1, simulator passed=1/exitCode=0, GDB inferior/wrapper exit 0 and aggregate Runtime PASS all completed. H3 remains in progress: these named F56i/j/k/l/m/n boundaries do not close broader supported script/effect graphs, positive timed-cast admission/revalidation or every reservation/resource lifecycle; keep the m_timer > 0 veto and production healer actions unregistered.

F55f proves measured actual direct-heal assist threat for one successful recipient and all three hostile references attached to that recipient. F54f/g/h/m prove their named delayed proc, target-trigger, nested and bounded child cases. F56a makes the remaining AuraScript/SpellScript/helpful-proc/secondary-effect risks explicit and independently testable, but preserves fail-closed classification.

These are scoped evidence, not complete action-level threat closure. Unknown or unmeasured script callbacks, recipient sets, effect/proc graphs and threat owners still veto the estimate. F56h (implementation [64a686f](https://github.com/tyrael9/core/commit/64a686f), Trusted runtime [#49031455094](https://github.com/tyrael9/core/actions/runs/49031455094) passed) adds a secondary-recipient-only hostile reference to the natural AuraScript child-heal fixture; shared refs matched 71.167 and the secondary-only ref matched 9.500, with reference-set exclusion, cleanup, CoreMapLifecycle and aggregate Runtime PASS. This closes only the named recipient/reference graph; broader script/effect closure remains open. The healer action and strategy remain unregistered. Next H3 gates are explicit Core callback/child fixtures, then timed-cast acceptance/rejection, then end-to-end reservation and resource/cooldown lifecycle. Core `m_timer > 0` deferred-cast veto remains in force.



**F56h accepted Trusted evidence:** Trusted [#49031455094](https://github.com/tyrael9/core/actions/runs/49031455094) on source [64a686f](https://github.com/tyrael9/core/commit/64a686f) passed the complete Linux ARM64/Vanilla 5875 build, harness and Core-backed simulator. The real Player Desperate Prayer/AuraScript callback triggered two distinct Lesser Heal children. The second recipient had three hostile references, two shared with the Player and one unique. Both shared refs received exactly `71.167` combined threat; the secondary-only ref received exactly `9.500`, was absent from the Player's set and had a clean pre-cast baseline. `threatParity=1`, `cleanup=1`, `CoreMapLifecycle=1`, simulator/GDB/wrapper exits 0 and aggregate Runtime PASS. The matching PR-safe [#49031460861](https://github.com/tyrael9/core/actions/runs/49031460861) passed public validation and skipped the private runtime by policy.

## F56i — Flash of Light ScriptEffect exact-recipient isolation (trusted Core runtime validated)

F56i extends the real Vanilla Flash of Light rank-1 (19750) → ScriptEffect → triggered child 19993 fixture with one separate friendly decoy and a hostile reference that belongs only to that decoy. Before the root cast, Core's complete HostileRefManager sets are enumerated and fixed: the actual recipient has exactly two hostile references; the decoy has exactly one. All healer-threat baselines are zero. The real root ScriptEffect executes once; the real recipient gains health, while the decoy health and its hostile's decoy-threat entry remain unchanged. The decoy-only hostile receives no threat against the healer. The two actual recipient ThreatManagers match the Core heal-assist formula divided by that recipient's exact two-reference set. The fixture also requires the recipient's original threat entries to remain unchanged, ScriptMgr slot restoration, and removal of all six temporary actors.

Trusted push [#49034097182](https://github.com/tyrael9/core/actions/runs/49034097182) on [6752e4d](https://github.com/tyrael9/core/commit/6752e4d413ebf1b0e43c652c64c6d4c93efee8aa) passed pure tests, report collector, Configure, full Linux ARM64 / Vanilla 5875 build, runner syntax, fixture-secret preflight and the complete Core-backed simulator. F56e measured `healGain=73` and actual healer threat `18.250/18.250`; F56i marker: `targetRefs=2 decoyRefs=1 exactTarget=1 decoyUnhealed=1 recipientThreatPreserved=1 noThreatLeak=1 threatParity=1 callbackParity=1 scriptSlotRestored=1 cleanup=1`. CoreMapLifecycle and the complete Test-map matrix passed; simulator `passed=1 exitCode=0`, GDB inferior and timeout wrapper exited 0, and aggregate Runtime PASS followed. Artifact [#16642586565](https://github.com/tyrael9/core/actions/runs/49034097182/artifacts/16642586565). Matching PR-safe [#49034099359](https://github.com/tyrael9/core/actions/runs/49034099359) passed public build/test/syntax and skipped only private runtime by policy.

**Boundary:** F56i closes only this named Flash of Light ScriptEffect/19993 exact-recipient and decoy-isolation case. It does not authorize other ScriptEffect spells, Holy Light, DB `spell_scripts`, arbitrary script/child graphs, timed casts or Paladin production registration.

## F56j — Flash of Light child OnCheckCast veto (Trusted Core runtime validated)

The fixture attaches a temporary SpellScript to the real Flash of Light root's triggered child 19993 and rejects that child in Core's real OnCheckCast callback. It requires one factory/init/check callback, one rejected CheckCast, and zero effect/effect-index-0/hit callbacks. The parent ScriptEffect still returns SPELL_CAST_OK, but primary/decoy health and all measured healer/recipient ThreatManager deltas remain unchanged. ScriptMgr slot restoration and fixture cleanup are mandatory.

Trusted [#49036529987](https://github.com/tyrael9/core/actions/runs/49036529987) on source [9b95b09](https://github.com/tyrael9/core/commit/9b95b090af6ae51a2c65cd77c1339b2554729644) passed the full Linux ARM64 / Vanilla 5875 build, pure tests, report collector, Core-backed simulator and outer Runtime wrapper. Marker: rootCastResult=255, factory=1, init=1, check=1, acceptedCheck=0, rejectedCheck=1, effect=0, effect0=0, hit=0, noEffects=1; recipient/decoy health were unchanged at 1/1, every measured threat delta was 0.000, and cleanup succeeded. This is a named negative child-veto proof only.

**Boundary:** F56j does not authorize arbitrary ScriptEffect child graphs, Holy Light, DB spell_scripts, positive timed casts or production Paladin healing.

## F56k — inverse Flash of Light recipient/reference split (Trusted Core runtime validated)

F56k reverses F56i's recipient roles: the two-reference Player is the unchanged control and the one-reference decoy is the actual ScriptEffect child recipient. The real child must heal that one-reference decoy and give its hostile reference the full per-reference Core heal-assist share. The two-reference target's health and both of its hostile entries must remain unchanged. Exact callback parity, no cross-recipient threat, ScriptMgr slot restoration and all actor cleanup remain hard requirements.

The fixture is implemented in [acd3d09](https://github.com/tyrael9/core/commit/acd3d09e30349308e12205fe23d469fe3e097616), and the complete log contract is gated in [9c12a43](https://github.com/tyrael9/core/commit/9c12a43c6617bdf2ccfd357e1afd47d53bcec135). Trusted [#49045161754](https://github.com/tyrael9/core/actions/runs/49045161754) on [d68712da](https://github.com/tyrael9/core/commit/d68712daebde61276f87d64eb65ca3809ea0ff42) passed the inverse recipient/reference fixture: the 2-reference target stayed at 1/1 health with zero healer/recipient threat deltas; the 1-reference decoy healed 1→68 and its healer-threat delta was exactly 33.500, matching the Core-derived expected 33.500; decoy recipient-threat delta remained zero; callbackParity, noCrossRecipientThreat, threatParity, ScriptMgr restoration and cleanup all reported 1. The explicit F56k PASS marker, FlashOfLightScriptEffect=1, CoreMapLifecycle=1, all simulator stage markers, passed=1/exitCode=0, GDB inferior exit 0, timeout wrapper exit 0 and aggregate Runtime PASS were observed. Matching PR-safe [#49045165593](https://github.com/tyrael9/core/actions/runs/49045165593) passed public validation.

**Boundary:** F56k, even if accepted, validates only this inverse recipient/reference arrangement. It does not close arbitrary ScriptEffect graphs, timed-cast admission or H3 as a whole.

## F56l — Flash of Light child OnEffectExecute veto (Trusted Core runtime accepted)

F56l executes the real Flash of Light rank-1 (19750) ScriptEffect and the triggered Lesser Heal child (19993), then vetoes the child Heal effect in Core's real `OnEffectExecute` callback before Heal SpellEffects dispatch. The callback path still reaches factory/init/check, accepted CheckCast, start, OnCast, effect/effect-index-0, OnHit and finish. The callback-completion extension additionally requires `OnAfterHit` exactly once after the suppressed effect (`afterHit=1`). The fixture requires no target or decoy health change, zero healer/recipient ThreatManager deltas on every measured hostile reference, no Heal effect, ScriptMgr slot restoration and complete actor cleanup.

The first Trusted attempt [#4965](https://github.com/tyrael9/core/actions/runs/49053778641) reached F56l but the runner incorrectly hard-coded health baselines as 1/1; the decoy's actual baseline was 72/72 and remained unchanged. This was a test-oracle defect. Commit [b56042aa](https://github.com/tyrael9/core/commit/b56042aa0faf571d400ed374294355d7bb3f2a8b) changed the gate to assert `targetHealthUnchanged=1` and `decoyHealthUnchanged=1`, while preserving all lifecycle, threat, no-effect, restoration and cleanup requirements. Trusted [#4971](https://github.com/tyrael9/core/actions/runs/49055309444) passed pure tests, report collection, Configure, full Linux ARM64 / Vanilla 5875 build, harness/secret preflight, the Core-backed simulator and aggregate Runtime PASS. The marker recorded `suppressedEffect=1`, both health-invariance fields, all healer/recipient threat deltas at 0.000, `noEffects=1`, `scriptSlotRestored=1` and `cleanup=1`. PR-safe [#4972](https://github.com/tyrael9/core/actions/runs/49055311374) passed the public build/test/harness path; its secret-backed simulator was skipped by policy. Callback-completion commit [4525d36f](https://github.com/tyrael9/core/commit/4525d36f9821abd3fa61755bea04a39a064a7914) adds an explicit OnAfterHit counter and runner hard gate [d8c01033](https://github.com/tyrael9/core/commit/d8c01033ea8146bf2afc316f0b9b89d7aeada042) requires `afterHit=1`. Trusted [#4980](https://github.com/tyrael9/core/actions/runs/49060776086) logged `hit=1 afterHit=1 finish=1`, `suppressedEffect=1`, target health 1/1 unchanged, decoy 77/77 unchanged, all measured healer/recipient threat deltas 0.000, `noEffects=1`, ScriptMgr restoration and cleanup. The full Test-map matrix, CoreMapLifecycle, simulator, GDB inferior and timeout wrapper exited 0, followed by aggregate Runtime PASS. PR-safe [#4981](https://github.com/tyrael9/core/actions/runs/49060778749) passed public validation; the private runtime was skipped by policy.

**Boundary:** this accepts only the real 19750 → 19993 `OnEffectExecute` veto path. It does not authorize other ScriptEffect graphs, positive cast-time admission, arbitrary callback closure, H3 completion or Paladin production healing. Unknown graphs remain fail-closed and the existing `m_timer > 0` deferred-cast veto remains in force.

## F56m — inverse-recipient ScriptEffect child CheckCast rejection (Trusted runtime accepted)

F56m combines F56k's inverse recipient/reference arrangement with a real Core `OnCheckCast` rejection of the Flash of Light child Lesser Heal (19993). The one-hostile-reference decoy is the actual ScriptEffect recipient, while the two-reference target is a separate control. Child factory/init/check each run once and CheckCast is rejected once; Start, OnCast, Heal effect/effect-index-0, OnHit, OnAfterHit and successful finish must all remain zero. Both recipient health values and all measured healer/recipient ThreatManager entries must remain unchanged. ScriptMgr restoration and fixture actor cleanup are mandatory.

Trusted [#4998](https://github.com/tyrael9/core/actions/runs/49069964047) on [`cfc135ed`](https://github.com/tyrael9/core/commit/cfc135eda790cb20e5a9a7e0449f2e6e84c935cb) passed the complete Core-backed simulator. The F56m marker recorded `rootCastResult=255 factory=1 init=1 check=1 acceptedCheck=0 rejectedCheck=1 start=0 onCast=0 effect=0 effect0=0 suppressedEffect=0 hit=0 afterHit=0 finish=0`; both health-invariance fields were 1, every healer/recipient ThreatManager delta was 0.000, and `noEffects=1 scriptSlotRestored=1 cleanup=1`. CoreMapLifecycle=1, simulator `passed=1 exitCode=0`, GDB/timeout exits 0 and aggregate Runtime PASS followed. Artifact [#16658186252](https://github.com/tyrael9/core/actions/runs/49069964047/artifacts/16658186252). PR-safe [#4999](https://github.com/tyrael9/core/actions/runs/49069967653) passed all public checks; its private simulator was skipped by policy.

**Boundary:** F56m closes only this named 19750→19993 child rejection for the inverse one-reference recipient arrangement. It does not prove general ScriptEffect failure propagation, arbitrary callback/child-graph closure, positive timed-cast admission or Paladin production support. Keep unknown graphs fail-closed, preserve `m_timer > 0`, and keep healer actions unregistered.



## F56n — successful Flash of Light child callback completion (Trusted Core runtime accepted)

F56n is the positive inverse-recipient counterpart to F56m. The real Vanilla Flash of Light rank 1 (19750) ScriptEffect dispatches its triggered Lesser Heal child (19993) to a one-hostile-reference decoy; a two-hostile-reference Player remains the unchanged control. The fixture requires child factory/init/check and accepted CheckCast, then Start, OnCast, effect/effect-index-0, OnHit, OnAfterHit and successful finish exactly once. The decoy receives 76 effective healing and its sole hostile reference gains 38.000 healer threat, exactly matching the Core-derived per-reference heal-assist amount. The control's health/threat and the decoy's recipient-side threat remain unchanged. Callback parity, threat parity, no cross-recipient threat, ScriptMgr restoration and fixture cleanup are required.

Trusted push [#5002](https://github.com/tyrael9/core/actions/runs/49071290501) on [2883bc62](https://github.com/tyrael9/core/commit/2883bc62b69fd5c799dd1f606f91e70b71202944) passed pure tests, report collection, Configure, Linux ARM64 / Vanilla 5875 build, harness syntax, fixture-secret preflight and the full Core-backed simulator. The required marker included `rootCastResult=255 factory=1 init=1 check=1 acceptedCheck=1 rejectedCheck=0 start=1 onCast=1 effect=1 effect0=1 suppressedEffect=0 hit=1 afterHit=1 finish=1`, `targetHealthUnchanged=1 decoyHealed=1 decoyHealGain=76`, `decoyHealerThreatDelta=38.000 expectedDecoyPerReference=38.000`, zero target/decoy recipient threat deltas, `callbackParity=1 threatParity=1 noCrossRecipientThreat=1 scriptSlotRestored=1 cleanup=1`. CoreMapLifecycle=1, simulator `passed=1 exitCode=0`, GDB inferior and wrapper exits 0 and aggregate Runtime PASS. PR-safe [#5003](https://github.com/tyrael9/core/actions/runs/49071294479) passed public validation; its private simulator was skipped by policy.

**Boundary:** F56n accepts one real 19750→19993 positive ScriptEffect child path and one inverse one-reference recipient/reference topology. It does not close arbitrary ScriptEffect/child graphs, other Paladin spells, timed-cast admission or H3 overall. Keep unknown graphs fail-closed, preserve the `m_timer > 0` veto and keep healer actions unregistered.

## F56o — child recipient death after accepted CheckCast (Trusted Core runtime accepted)

F56o exercises the real Vanilla Flash of Light rank 1 (19750) ScriptEffect → triggered Lesser Heal child (19993). The child CheckCast is accepted first; a temporary SpellScript marks its exact recipient dead from `OnSuccessfulStart`, before the child effect. The root returns `SPELL_CAST_OK` (`rootCastResult=255`), and factory/init/check/acceptedCheck/start/OnCast/invalidated/finish each run once. The independent control remains at health 1/1; the invalidated child recipient changes from 1 to 0; `decoyHealGain=0`; healer, decoy-healer and recipient-side ThreatManager deltas are all 0.000. The runner requires `callbacksOrdered=1 targetInvalidated=1 noHeal=1 noThreat=1 scriptSlotRestored=1 cleanup=1`.

Trusted push [#5006](https://github.com/tyrael9/core/actions/runs/49076015037) on code/test HEAD [da7f9a50](https://github.com/tyrael9/core/commit/da7f9a50de6b753d390232ade882f89e1fa6b9c6) passed pure Engine tests, report collection, Configure, Linux ARM64 / Vanilla 5875 build, harness syntax, trusted fixture-secret preflight and the full Core-backed simulator. The exact F56o marker passed; CoreMapLifecycle=1, simulator `passed=1 exitCode=0`, and aggregate Runtime PASS. Artifact [#16660402490](https://github.com/tyrael9/core/actions/runs/49076015037/artifacts/16660402490). PR-safe [#5007](https://github.com/tyrael9/core/actions/runs/49076018926) passed the public path; private simulator runtime was skipped by policy.

**Boundary:** this is one target-death race in one real 19750→19993 ScriptEffect child path. It does not establish arbitrary child-graph or universal target-revalidation closure, positive timed-cast admission, H3 completion or Paladin production support. Unknown graphs remain fail-closed, `m_timer > 0` remains vetoed, and no healer action is production-registered.

### Previous trusted slice — F54f generic proc-child parity

The earlier trusted push [#45716916204](https://github.com/tyrael9/core/actions/runs/45716916204), running source commit `35224fc61cb29e1c2bb832224611b8519d8ec08a`, passed the full Linux ARM64 / Vanilla 5875 build and complete Core-backed simulator through final `Runtime PASS`.

F54f executed real delayed `PROC_TRIGGER_SPELL` child heals for both helpful-proc sides. The final marker measured caster control/root/child/total = 48/48/77/125 and recipient = 48/47/76/123. Root + child exactly equals total on both paths; each hostile's healer/tank `ThreatManager` delta matched the Core-derived expectation. The estimator stayed fail-closed with no partial impacts while the proc Aura was active. Temporary root/child/Aura SpellEntry fields and SpellProcEvent data were restored, final five-Player Group/session cleanup passed, and GDB reported normal process exit.

The metric-gate correction in `35224fc` now parses the child-heal fields as numeric effective-health deltas (positive root, child >10, exact root + child = total) rather than incorrectly comparing them with boolean `1`. The trusted run proves the correction and all preceding gates. Artifact: [partybot-simulator-35224fc](https://github.com/tyrael9/core/actions/runs/45716916204/artifacts/15070412741). Matching PR build for docs head `946ea641`: [#45716989280](https://github.com/tyrael9/core/actions/runs/45716989280).


## F56p — post-CheckCast hostile-reference expansion (Trusted runtime accepted)

The fixture executes the real Vanilla Flash of Light rank-1 (19750) ScriptEffect and triggered Lesser Heal child (19993). The child's real `OnCheckCast` succeeds first; `OnSuccessfulStart` adds a second live hostile reference to the exact child recipient before Heal effect application. The C++ fixture derives expected per-reference healer threat from actual effective healing, Paladin threat modifier, loaded child SpellEntry threat multiplier and final reference count, then compares both current hostile ThreatManagers to that value and the unrelated hostile to zero. It also requires one reference before the callback, two after, full child callback order through OnAfterHit/finish, unchanged control/recipient-side threat, ScriptMgr restoration and actor cleanup.

Trusted [#49082404345](https://github.com/tyrael9/core/actions/runs/49082404345) on runner head [293641b](https://github.com/tyrael9/core/commit/293641b5d8fd3e3d081dee598d84ba73b2aef363) passed the full Linux ARM64 / Vanilla 5875 build and Core-backed simulator through aggregate Runtime PASS. F56p measured `decoyHealth=1/76`, `decoyHealGain=75`, `healerThreatDelta=18.750/0.000/18.750`, `expectedPerReference=18.750`; callback order, exact recipient reference set, threat parity, no-cross-recipient, ScriptMgr restoration and cleanup all passed. CoreMapLifecycle=1, simulator `passed=1 exitCode=0`, GDB/timeout exits 0. Artifact [#16663201286](https://github.com/tyrael9/core/actions/runs/49082404345/artifacts/16663201286). PR-safe [#49082410749](https://github.com/tyrael9/core/actions/runs/49082410749) passed public validation and intentionally skipped the private runtime.

This is a named ScriptEffect child/recipient-reference proof only. It does not close arbitrary proc/effect graphs or positive timed-cast admission. Preserve unknown-graph fail-closed behavior, the `m_timer > 0` veto and the unregistered status of healer actions.

## F56q — live hostile-reference contraction after accepted child CheckCast (aggregate Trusted runtime accepted)

F56q is the inverse of F56p. The preceding real 19750→19993 child fixture leaves the exact recipient with two live hostile references. After the child's real `OnCheckCast` accepts, the temporary child SpellScript calls Core's `HostileRefManager::deleteReference()` from `OnSuccessfulStart` to remove the secondary hostile reference before the Heal effect. The fixture requires the set to contract from two references to exactly the surviving hostile0 reference; positive Core healing; the full Core-derived heal-assist threat only on hostile0; zero healer threat on hostile1/hostile2; the removed hostile's recipient-side ThreatManager row to disappear; no change to control HP/threat or the surviving recipient-side row; callback order through OnAfterHit/finish; ScriptMgr restoration and actor cleanup.

Implementation [a530394](https://github.com/tyrael9/core/commit/a530394e045781a29b5ee52de0ac57cb294d4676) adds the Core fixture. Runner gate [696212](https://github.com/tyrael9/core/commit/69621249ae7c191795fc7f7daeafe579d8c2915c) and Python field-parser correction [0f9f1e5](https://github.com/tyrael9/core/commit/0f9f1e5fe48ac3258ef206e265077becf5944428) require dynamic effective-heal/remaining-reference threat parity and explicit removed-row cleanup. Trusted [#49086096668](https://github.com/tyrael9/core/actions/runs/49086096668) passed the complete Linux ARM64 / Vanilla 5875 build, pure Engine tests, report-collector tests, harness/fixture-secret preflight, Core-backed simulator and aggregate Runtime wrapper. F56q measured `initialRecipientRefs=2`, `finalRecipientRefs=1`, `decoyHealth=1/69` (`decoyHealGain=68`), and `healerThreatDelta=34.000/0.000/0.000` against `expectedPerReference=34.000`; the removed recipient-side threat row went from `100.000` to `0.000`. The exact callback chain through OnHit/OnAfterHit/finish, control invariance, threat parity, no-cross-recipient checks, ScriptMgr restoration and cleanup all passed. CoreMapLifecycle=1, simulator `passed=1 exitCode=0`, GDB inferior/timeout wrapper exits 0; artifact [#16664214034](https://github.com/tyrael9/core/actions/runs/49086096668/artifacts/16664214034). PR-safe [#49086102782](https://github.com/tyrael9/core/actions/runs/49086102782) passed public validation and correctly skipped only the secret-backed runtime by policy. F56q was accepted after the complete Trusted simulator and aggregate Runtime wrapper pass.

## F56r — effect-time hostile-reference contraction inside child OnEffectExecute (aggregate Trusted runtime accepted)

F56r is the next narrower timing boundary after F56q. It rebuilds the real 19750→19993 child's exact two-reference recipient topology, then removes the secondary hostile reference from the child SpellScript's OnEffectExecute(EFFECT_INDEX_0) callback—after OnCheckCast, OnSuccessfulStart and OnCast, immediately before Core dispatches the actual Heal effect. The fixture requires the recipient reference set to contract from two to exactly one; positive Core healing; full Core-derived heal-assist threat only on hostile0; zero healer threat on hostile1/hostile2; deletion of hostile2's recipient-side ThreatManager row; unchanged control HP/threat and surviving recipient row; the callback chain through OnHit/OnAfterHit/finish; ScriptMgr restoration and actor cleanup.

Implementation [bfb77c4](https://github.com/tyrael9/core/commit/bfb77c4d64e20637891627c4de9ce3121c9110a0); parser correction [c2d859f](https://github.com/tyrael9/core/commit/c2d859ffc6ace1a47f77a4f291f05176c11ab752). Trusted [#49088261858](https://github.com/tyrael9/core/actions/runs/49088261858) passed the full Linux ARM64 / Vanilla 5875 build, pure Engine tests, report collector, Configure, harness/fixture-secret preflight, Core-backed simulator and aggregate Runtime wrapper. F56r measured `initialRecipientRefs=2`, `finalRecipientRefs=1`, `decoyHealth=1/70` (`decoyHealGain=69`), `healerThreatDelta=34.500/0.000/0.000` against `expectedPerReference=34.500`; the removed hostile's recipient-side ThreatManager row went from `100.000` to `0.000`. `removedOnEffect=1`, callback order through OnHit/OnAfterHit/finish, control HP/threat invariance, threat parity, no-cross-recipient checks, ScriptMgr restoration and cleanup all passed. CoreMapLifecycle=1, simulator `passed=1 exitCode=0`, GDB inferior/timeout wrapper exits 0; F56r's dynamic outer-runner gate emitted PASS and the aggregate Runtime wrapper reported PASS. Artifact [#16665322093](https://github.com/tyrael9/core/actions/runs/49088261858/artifacts/16665322093). PR-safe [#49088265603](https://github.com/tyrael9/core/actions/runs/49088265603) passed public validation and skipped only the secret-backed runtime by policy. Parser fix [c2d859f](https://github.com/tyrael9/core/commit/c2d859ffc6ace1a47f77a4f291f05176c11ab752) corrected the F56r double-escaped whitespace regex to match the already-proven F56p/F56q parser.

**Boundary:** one named 19750→19993 effect-time hostile-reference contraction topology only. It does not establish arbitrary ScriptEffect/proc graphs, general threat recomputation safety, positive timed-cast admission or production Priest/Paladin healing. Unknown graphs remain fail-closed; preserve the `m_timer > 0` veto and keep healer actions unregistered.

**Boundary:** one named 19750→19993 post-CheckCast hostile-reference contraction topology only. It does not authorize arbitrary ScriptEffect/proc graphs, positive timed-cast admission or production Priest/Paladin healing. Unknown graphs remain fail-closed; preserve `m_timer > 0` and keep healer actions unregistered.


## F54g — SPELL_AURA_ADD_TARGET_TRIGGER (normal, immune, reflect and deleted-target branches trusted-runtime validated)

F54g exercises the non-channeled `Spell::finish` path. Core's `HandleAddTargetTriggerAuras()` processes each non-deleted successful `m_UniqueTargetInfo` recipient and casts the configured child; a successful `SPELL_MISS_REFLECT` redirects the child to the caster. This differs from F54f's delayed generic proc queue.

The five-Player Prayer of Healing (596) / Lesser Heal (2052) fixture has trusted Core evidence for four branches:
1. **Normal fan-out:** `rootTargets=5 childTargets=5 threatMatched=1`; child effective gains `78/76/77/77/77`; each member had two hostile references and both hostile ThreatManagers matched the per-recipient root+child healing-assist projection.
2. **Immune recipient:** a selected school-immune Group member received neither root nor child healing. Core reported `rootTargets=4 childTargets=4 immuneTargetUnhealed=1 threatMatched=1 auraRemoved=1 immunityCleared=1 spellRowsRestored=1`.
3. **Successful reflect-to-caster:** a real reflect Aura on a hostile Creature reflected Shadow Bolt; the target-trigger child healed the caster: `reflectedChildGain=75 reflectedDamage=13 targetUntouched=1 refs=2 hasHostile0=1 hasHostile1=1 threatMatched=1`. Both hostile ThreatManagers matched.
4. **Deleted target after projectile launch:** live control proved a real impact and child cast (`controlRootHit=1 controlChildGain=76 rootDamage=13 delayMs=250`). A second delayed projectile captured a live Creature GUID; that Creature was removed before impact. Core could no longer resolve it and recorded `targetRemoved=1 targetGuidUnresolved=1 casterUnhealed=1 remainingThreatUnchanged=1 auraRemoved=1 spellRowsRestored=1`. No child self-heal or extra healing-assist threat occurred.

The initial deleted-target run exposed a fixture clock defect. Tight `Map::Update(50)` calls do not guarantee Player updates under Map's wall-clock scheduler, while delayed SpellEvent execution belongs to the caster's Core `Unit::Update` / `EventProcessor`. Commit `94c3ad29` fixes the test by explicitly calling `healer->Unit::Update(50, 50)` for the live control and deleted-target impact windows. The fixture still uses Core's actual delayed Spell, TargetInfo GUID, impact resolution and target-trigger handler; the acceptance conditions were not relaxed.

Trusted push [#45771916821](https://github.com/tyrael9/core/actions/runs/45771916821) on `94c3ad298319be502186d43679b05151880ede71` passed pure PartyBotEngine tests, report collection, Configure, Linux ARM64 / Vanilla 5875 Server+Realm build, harness syntax, fixture-secret validation and the complete Core-backed simulator through final `Runtime PASS`. Artifact: [#15094118627](https://github.com/tyrael9/core/actions/runs/45771916821/artifacts/15094118627). Matching PR-safe build [#45771924350](https://github.com/tyrael9/core/actions/runs/45771924350) passed its available checks; secret-backed runtime is intentionally skipped in PR context. The run reached final `Runtime PASS`; temporary Aura/SpellEntry fields and health were restored, five-Player Group/session cleanup passed, and GDB exited normally. The PR-safe build [#45771924350](https://github.com/tyrael9/core/actions/runs/45771924350) passed its checks and skipped secret-backed runtime by design.

The four branches above are validated. F54h separately proves one real three-cast recursive chain; deeper/arbitrary nested closure and the complete action-level threat envelope remain open. Production healing remains disabled: neither `PriestDirectHealAction` nor a Priest Healing Strategy is registered, and the full direct-heal threat estimate remains Unknown.

### F54h — three-cast nested target-trigger chain (trusted-runtime validated)

- One temporary Aura SpellEntry (Inspiration 14892) carries two independently configured `SPELL_AURA_ADD_TARGET_TRIGGER` effects with disjoint family masks. Real Core execution follows `Prayer of Healing (596)` root → `Lesser Heal (2052)` child → `Greater Heal (2060)` grandchild. Root matches effect 0 / mask A; child has mask B and matches effect 1; grandchild retains neither mask, terminating the chain.
- Three measured stages isolate each level: root-only baseline; root + child with effect 1 disabled; then root + child + grandchild with both Aura effects active. Trusted marker: `rowReady=1 rootCast=1 rootTargets=5 stage2AuraAttached=1 stage2Cast=1 childTargets=5 stage2AuraRemoved=1 stage3AuraAttached=1 stage3Cast=1 grandchildTargets=5 threatMatched=1 stage3AuraRemoved=1`.
- Child effective gains across the five real Group Players: `76/78/77/77/77`. Grandchild effective gains: `756/755/755/755/755`. Both hostile Creatures' actual `ThreatManager` deltas matched the sum of separately calculated root, child and grandchild healing-assist threat for every recipient.
- The fixture restored both temporary Aura effect slots, every modified root/child/grandchild SpellEntry field, and all five Players' original health. It removed the Aura after each stage and verified `auraRowsRestored=1 rootRowRestored=1 childRowRestored=1 grandchildRowRestored=1`.
- Trusted push [#45774494967](https://github.com/tyrael9/core/actions/runs/45774494967) on `88aacb4984cc1eeda617df4524c9491bf7eca746` passed pure PartyBotEngine tests, report collector, Configure, full Linux ARM64 / Vanilla 5875 Server+Realm build, harness syntax, fixture-secret validation and the complete Core-backed simulator through final `Runtime PASS`. The nested-fixture implementation is in [code commit `137f301`](https://github.com/tyrael9/core/commit/137f30189c3c25e8e97306c9b917972683f7f7d8); its required runtime marker is enforced by `88aacb`. Runtime artifact: [#15095362705](https://github.com/tyrael9/core/actions/runs/45774494967/artifacts/15095362705). Matching PR-safe build [#45774502681](https://github.com/tyrael9/core/actions/runs/45774502681) passed; secret-backed runtime is intentionally skipped in PR context.
- This proves the representative three-cast recursive path, not every possible depth or proc/trigger combination. Deeper/arbitrary nested chains and the full Priest action-level threat envelope remain open; `PriestDirectHealAction` and the Priest Healing Strategy remain unregistered.

### F54i — real same-millisecond Core Heal/Damage ordering is observed; projection fails closed (trusted-runtime validated)

- The Core fixture synchronously executes a real `DealHeal(40)` → `DealDamage(30, SELF_DAMAGE)` → `DealHeal(40)` sequence against the same Player. It samples `WorldTimer::getMSTime()` immediately around each call and only accepts a fixture attempt when all six samples occupy one actual millisecond bucket.
- Latest trusted marker: `captured=1 attempts=1 coreOrder=1 sameTimestamp=1 projectionRejected=1 firstHeal=40 damage=30 secondHeal=40 observedHealth=1667 firstMs=73685 damageMs=73685 secondMs=73685`. The observed Core health deltas prove the synchronous H-D-H call order (40 / -30 / 40); all three snapshot timeline arrivals carry exactly the same timestamp.
- The fixture builds the three real observed events and requires `ProjectHealingTimeline` to reject the mixed Heal/Damage timestamp, return an invalid projection, and leave its projected event count/final health empty. This records the distinction: Core call order is observable in a live synchronous execution, but a value-only millisecond snapshot cannot infer that order later and must remain fail-closed.
- Code fixture: [`bf0f390`](https://github.com/tyrael9/core/commit/bf0f3905f8b0381df1040a8cc630476ded6871a4); the runner's mandatory F54i marker gate is in [`bd37b68`](https://github.com/tyrael9/core/commit/bd37b6846d5ea64d7d170433156709fd1c66005a).
- The same trusted runtime also revalidated the Mind Flay channel cancellation branch. The previous coarse 12 × 250 ms probe could miss the channel/Aura overlap; [`7db8d60`](https://github.com/tyrael9/core/commit/7db8d6038899b5b81801fd7af4b8924c25e184e7) now polls Core state at 100 ms intervals for up to 8 seconds, without relaxing the required conjunction of `CURRENT_CHANNELED_SPELL`, `SPELL_STATE_CASTING`, `IsChannelActive()` and the real target Aura. This run observed `rowPresent=1 isChannel=1 castResult=255 prepared=1 polls=2 sawChannelSlot=1 sawTargetAura=1 channelStarted=1`; every `CancelOwnCastAction` assertion, including threat veto, exact Core Interrupted terminal, Aura removal and no-further-ticks, was 1.
- Trusted push [#45779336244](https://github.com/tyrael9/core/actions/runs/45779336244) on `7db8d6038899b5b81801fd7af4b8924c25e184e7` passed pure PartyBotEngine tests, the read-only report collector, Configure, full Linux ARM64 / Vanilla 5875 Server+Realm build, simulator harness syntax, fixture-secret validation and the complete Core-backed simulator through final `Runtime PASS`. Runtime artifact: [#15096974787](https://github.com/tyrael9/core/actions/runs/45779336244/artifacts/15096974787). Matching PR-safe build [#45779345935](https://github.com/tyrael9/core/actions/runs/45779345935) passed its build and syntax checks; secret-backed runtime is intentionally skipped in PR context.


### F54j — live Damage Pushback, refreshed in-flight-heal snapshot and interruption invalidation (trusted-runtime validated)

- The real non-Engine Priest Lesser Heal (2052) was captured in PREPARING state. Its SpellEntry had `DAMAGE_PUSHBACK` set and `DAMAGE_CANCELS` clear (`spellFlags=15`).
- Real 1-point caster `SELF_DAMAGE` invoked Core `Spell::Delayed()`; the same Spell timer increased from 1,400 ms to 1,500 ms (+100 ms). The fixture compared the live Spell's `GetCastedTime()`, not a synthesized delay.
- After cache invalidation and rebuild, snapshot epoch advanced 4→5 and the value-only caster snapshot carried the exact 1,500 ms remainder. `AppendInFlightDirectHealForecastEvent` produced one event with that timestamp and this snapshot's recalculated amount. The amount may change between snapshot generations (52→50 here); it is only required to match its own snapshot.
- The exact Spell was interrupted through Core. A second cache invalidation/rebuild advanced epoch 5→6, emitted no active direct-heal amount or remaining-cast timer and produced an empty in-flight heal event list. The target health remained unchanged; original caster health/Mana and target health were restored.
- Mandatory trusted marker: `captured=1 spellEligible=1 castAccepted=1 preSnapshot=1 casterDamage=1 damageTaken=1 timerIncreased=1 castTimeMs=1500 beforeTimerMs=1400 afterTimerMs=1500 pushbackDeltaMs=100 postPushbackSnapshot=1 beforeEpoch=4 afterPushbackEpoch=5 interrupted=1 postInterruptSnapshot=1 afterInterruptEpoch=6 noStaleHealCredit=1 targetUnchanged=1 cleanup=1 spellFlags=15 beforeAmount=52 afterAmount=50`. Implementation and gate are in [commit `971d550`](https://github.com/tyrael9/core/commit/971d550444a9c4061dc2101a0d86f4b8ea623b62).
- Trusted push [#45878776639](https://github.com/tyrael9/core/actions/runs/45878776639) passed all gates through final `Runtime PASS`, including the full ARM64 / Vanilla 5875 build. Artifact [#15145363280](https://github.com/tyrael9/core/actions/runs/45878776639/artifacts/15145363280). Matching PR-safe build [#45878786314](https://github.com/tyrael9/core/actions/runs/45878786314) passed; extracted-data runtime is skipped in PR context by design.
- This fixture validates one real single-target direct-heal pushback/interruption path. F54k has since closed random HoT bounds and F54l has since closed known-school absorb matching. F54m now implements a bounded four-cast/cyclic-fifth fixture but still awaits trusted runtime; deeper/arbitrary nesting and whole-action threat closure remain open. Production Priest healing stays disabled.
---


## Latest Phase 6 runtime evidence — F54d (2026-11-24 PT / 2026-11-25 UTC)

The F54d timer/schedule slice passed trusted Core runtime in [push #45541255150](https://github.com/tyrael9/core/actions/runs/45541255150), confirming a 1,500 ms live direct-cast remainder and a real Renew schedule of first tick 3,000 ms, period 3,000 ms and five remaining ticks. Artifact [#14990075861](https://github.com/tyrael9/core/actions/runs/45541255150/artifacts/14990075861).

The actual effective-healing/concurrency slice passed in [push #45547778038](https://github.com/tyrael9/core/actions/runs/45547778038). The trusted log recorded direct actual gain 69/direct overheal 99, one actual Renew tick with effective gain 1 from an expected 9 and conservative overheal lower bound 8, and concurrent same-time healing effective total 150/overheal 50 with attribution unknown. The dedicated F54d PASS marker and final `Runtime PASS` were present. Artifact [#14992557137](https://github.com/tyrael9/core/actions/runs/45547778038/artifacts/14992557137).

These are isolated fixture-backed Core observations only. Push #45558184533 passed two Core DealHeal calls separated by SELF_DAMAGE DealDamage; projected effective=80/damage=30/overheal=0 matched observed and projected final HP 1667. This proves ordered health application for this fixture only, not hostile attack interleaving or full threat generation. F54i separately validates the same-millisecond mixed Heal/Damage fail-closed boundary. No Priest healing policy is enabled in production. F54j's tested direct-heal pushback/interruption path is trusted-runtime validated; F54k random HoT bounds and F54l known-school absorb matching have since passed trusted runtime. F54m's bounded child-chain fixture is implemented but awaits trusted runtime; complete Core ordering and whole-action threat/proc/recipient closure remain open.

---

## Historical Core runtime validation status (snapshot 2026-11-22)

**F46/F47/F48 are closed; F49

Implementation follow-up `2db0af075dc5ccb66ef561f927e6cf559befaa34` also extends both `PartyBotEngine.cpp` candidate identity comparisons with item GUID, entry, inventory position and requested ON_USE slot. This preserves distinct value-only inventory requests during continuation matching and pending-dispatch reconciliation. Trusted runtime validation remains pending. is being validated.** F46's 22,424-row SpellEntry audit found no ordinary positive self-utility spell with the required proc suppression. F47 inspected all 3,609 loaded item ON_USE slots and identified 29 fully bounded item-backed candidates. F48 executed Elixir of Minor Agility (item 2457 / spell 2374) through the actual Core Player item-use path and verified aura/stat application, typed child/root, stack mutation, cooldown rejection and cleanup; trusted push [#45097019380](https://github.com/tyrael9/core/actions/runs/45097019380) reached final `Runtime PASS`, with matching PR build [#45097024271](https://github.com/tyrael9/core/actions/runs/45097024271). F49 adds a simulator-only Engine-selected CoreAction contract with value-only item identity, live inventory/cooldown preflight, action-ID/root correlation and a stale-item race fixture. It is not registered in production NewEngine; trusted runtime validation remains pending.

**F42 is closed, including delayed cancellation ordering.** Trusted push [#44852141749](https://github.com/tyrael9/core/actions/runs/44852141749) passed pure tests, report collector, configure, full Linux ARM64 build, full fixture-backed Core simulator and final Runtime PASS. In addition to the real item-118 single-slot success/zero-charge rejection and synthetic two-ON_USE-slot prototype, it runs real Brimstone (item 1402) / Fireball (spell 143) delayed ON_USE cancellation before and after Core charge mutation. The fixture proves pre-mutation interruption leaves charges `-5>-5`; post-mutation interruption records `-5>-4` before effects, leaves target health unchanged and settles the child as Interrupted. Artifact: [partybot-simulator-dfdfdf0](https://github.com/tyrael9/core/actions/runs/44852141749/artifacts/14685618923).

**F43 now has seventeen generic Core adapters, all trusted-runtime validated.** All seventeen remain deliberately unregistered in production NewEngine. CancelOwnCastAction's PREPARING/replacement, delayed Fireball and channelled Mind Flay matrix passed trusted push [#45063532285](https://github.com/tyrael9/core/actions/runs/45063532285) with final Runtime PASS and artifact [#931b5e3](https://github.com/tyrael9/core/actions/runs/45063532285/artifacts/14770955128); PR ARM64 build [#45063539061](https://github.com/tyrael9/core/actions/runs/45063539061) passed. SelectHostileTargetAction accepts a live hostile and rejects a friendly Creature supplied by a stale positive HostileSnapshot without selection/target/victim side effects. ClearIdleTargetAction clears a deliberately stale, non-resolving Player selection GUID only after live preflight proves there is no victim, combat/melee state or active non-melee Spell. StopUnattackableTargetAction rejects stale negative victim snapshots and calls only AttackStop after a live Core recheck proves the current victim is no longer attackable. FollowPartyMemberAction uses a GUID-only current-follow snapshot, starts and retargets Core's native FollowMovementGenerator, rejects a repeated same-target request without restarting, and rejects a stale roster member after it is removed from the live Group. StopFollowingAction requires a live current Follow generator/target GUID match and uses lifetime-safe `MotionMaster::MovementExpired(false)`; trusted push [#44864122550](https://github.com/tyrael9/core/actions/runs/44864122550) verified `registered=1 snapshot=1 staleTargetRejected=1 stopped=1 pointMovementPreserved=1` and final Runtime PASS. Artifact: [partybot-simulator-221e5a3](https://github.com/tyrael9/core/actions/runs/44864122550/artifacts/14691023636).

Trusted push [#44864122550](https://github.com/tyrael9/core/actions/runs/44864122550) validated all five F43 adapters, passed the scoped F24 trace-detail gate and reached final Runtime PASS. StopFollowing marker: `registered=1 snapshot=1 staleTargetRejected=1 stopped=1 pointMovementPreserved=1`; existing Follow marker: `registered=1 firstStarted=1 followTargetCaptured=1 sameTargetNotRestarted=1 retargetRegistered=1 retargeted=1 firstLeaderRemoved=1 staleSelected=1 staleGroupRejected=1`. PR build [#44864129963](https://github.com/tyrael9/core/actions/runs/44864129963) passed full ARM64 build and harness checks. Artifact: [partybot-simulator-221e5a3](https://github.com/tyrael9/core/actions/runs/44864122550/artifacts/14691023636).

F42's required delayed ON_USE and cancellation-before/after-charge-mutation evidence is closed. Additional count-based expendable-item and item-as-reagent coverage is not yet included. F43's seventeen generic adapters, including CancelOwnCastAction, all have action-specific live preflight and trusted fixture-backed accepted/rejected/terminal/cleanup evidence. The complete PREPARING/replacement, delayed Fireball and channelled Mind Flay lifecycle matrix passed trusted push [#45063532285](https://github.com/tyrael9/core/actions/runs/45063532285) with final Runtime PASS; matching PR ARM64 build [#45063539061](https://github.com/tyrael9/core/actions/runs/45063539061) passed. All seventeen adapters remain unregistered in production NewEngine, and this does not establish playable NewEngine combat.

**F44 is trusted-runtime validated and closed as a simulator/test-only policy slice.** Push [#45074121261](https://github.com/tyrael9/core/actions/runs/45074121261) ran the real five-Player Group PartySnapshotBuilder scenario and emitted the required handoff PASS marker plus final Runtime PASS; the five-member roster, role IDs, Main Tank victim, healer-peel reference, staged selection/attack, action-driven invalidation, explicit host retarget invalidation, fresh handoff snapshot and complete cleanup all passed. Matching PR ARM64 build [#45074126327](https://github.com/tyrael9/core/actions/runs/45074126327) passed. Artifact: [partybot-simulator-f50c79e](https://github.com/tyrael9/core/actions/runs/45074121261/artifacts/14774942008). Initial pure policy matrix also passed; the policy remains unregistered in production NewEngine.

MoveDistanceAction is the sixteenth F43 generic adapter. It wraps Core MotionMaster::MoveDistance, delegates destination/LOS/PathFinder reachability to Core, and requires a live current victim plus matching current Chase or party Follow. Native DISTANCING_MOTION_TYPE temporarily overlays the existing targeted generator; Core retains and restores the same generator on expiry. Trusted push #44998862867 (https://github.com/tyrael9/core/actions/runs/44998862867) logged followStarted=1, followRosterCaptured=1, followSelected=1, followDistanceStarted=1, followPreserved=1, followRestored=1, chaseSelected=1, chaseStarted=1, chasePreserved=1, followStillPresent=1, chaseRestored=1, pointRejected=1, victimRaceRejected=1 and cleanup=1, plus the expected accepted Core reason and final Runtime PASS. Matching PR ARM64 build #44998866883 (https://github.com/tyrael9/core/actions/runs/44998866883) passed. Artifact: partybot-simulator-2beecf67 (https://github.com/tyrael9/core/actions/runs/44998862867/artifacts/14744887692).

## F43 — exact own-cast cancellation (trusted-runtime validated)

The real Core Player fixture attaches a PlayerAI observer that assigns unique Engine root action IDs to two successive non-triggered Lesser Heal casts. PartySnapshotBuilder must copy the current Spell's action ID, encounter ID, trace target, Engine-origin bit, Core unit-target GUID, state and current container as scalar values.

The fixture retains the first cast's snapshot, interrupts that cast through Core, and starts a replacement cast with the same spell ID and target. Executing the old snapshot must fail live preflight and leave the replacement current. A fresh snapshot must select CancelOwnCastAction; the adapter calls SpellCaster::InterruptSpell on the exact current Generic slot, and Core reports one matching Interrupted terminal. A second execution using the now-stale snapshot is rejected. Patient health and Player mana are required to remain unchanged, and group/player/creature teardown is asserted.

The trusted fixture validates PREPARING cancellation and stale/replaced/finished identity rejection. It drives Fireball (133) through the Core cast timer into DELAYED; Engine evaluation rejects the Unknown threat estimate, and an isolated CoreAction wrapper call proves the later projectile impact is suppressed. A real Mind Flay (15407) is advanced through Map::Update into CHANNELED/CASTING; Engine evaluation again rejects Unknown threat, while the isolated wrapper verifies the Interrupted terminal, empty current channel slot, zero UNIT_CHANNEL_SPELL field, target aura removal and no further periodic ticks. Direct wrapper calls validate Core lifecycle cleanup only and do not authorize normal Engine dispatch. PREPARING alone receives NoThreat. The fixture reports every identity, stale-race, fail-closed, terminal, effect-suppression, aura-removal and cleanup assertion as 1 and reached final Runtime PASS in trusted push [#45063532285](https://github.com/tyrael9/core/actions/runs/45063532285); matching PR ARM64 build [#45063539061](https://github.com/tyrael9/core/actions/runs/45063539061) passed. Artifact: [partybot-simulator-931b5e3](https://github.com/tyrael9/core/actions/runs/45063532285/artifacts/14770955128). State/action identity remains exact and the adapter remains unregistered in NewEngine.

## Purpose

Build a repeatable headless combat test environment that runs PartyBotEngine against the **real pinned vMaNGOS Core combat implementation**. It shortens the AI development loop: define a party, enemy behavior and encounter timeline; run deterministic ticks; inspect structured events; change strategy code and rerun without asking a player to construct the same fight in-game.

This is an integration-test layer between pure decision-engine tests and live realm validation, not a replacement for live testing.

## Non-negotiable properties

1. **Real Core semantics.** Damage, threat, victim selection, spells, auras, cooldowns, movement and death must come from the pinned Core. A toy combat model is acceptable only for pure strategy unit tests, never as evidence of Core combat behavior.
2. **Headless.** No WoW client or network client session is required.
3. **Isolated.** Tests run in a disposable process and isolated test data/database configuration. They must never connect to the Oracle realm, reuse its credentials, mutate its data volumes or run as part of deployment.
4. **Deterministic where controllable.** Scenario inputs, tick progression and RNG seed are explicit. Remaining nondeterminism (wall-clock, asynchronous map work, unordered iteration, DB-backed state) must be surfaced and reduced before a scenario is labelled deterministic.
5. **Observable.** Each run emits scenario ID, seed, tick, actor GUID, decision trace, Core action result, victim/threat/health/death transitions and a final assertion report.
6. **Safe by default.** A failed assertion or crash ends only the test process. No production server or persistent player/instance state is touched.

## Source audit: existing pinned-Core seams

The initial feasibility pass was performed against this branch's source.

### Useful APIs confirmed

- `MapManager::CreateTestMap(mapid, instanced, x, y)` and `DeleteTestMap(Map*)` are public. For an instanced map, the implementation allocates a fresh instance ID, constructs a `DungeonMap` for dungeon/raid map entries (otherwise `WorldMap`), calls `CreateInstanceData(false)` and registers the map. It deliberately does not call `SpawnActiveObjects()` in this test-map path.
- `Map` exposes public `Add(T*)`, `Update(uint32)`, `GetUnit(ObjectGuid)` and `GetCreature(ObjectGuid)`, candidate seams for adding actors and advancing a map without a client.
- `CreatureCreatePos` and `Creature::Create(..., CreatureInfo const*, ...)` construct a creature from a loaded Core creature template and explicit position.
- `Creature::AddToWorld()` registers the creature with its map and initializes AI if no AI was assigned. `Creature::AIM_Initialize()` initializes both the `MotionMaster` and template-selected AI. A test actor must call this lifecycle method first, then explicitly delete/replace the template AI with its probe AI; installing a custom AI before `Map::Add` skips `AIM_Initialize` and leaves an empty `MotionMaster`.
- `Unit::DealDamage` is the real damage/death path. `Unit::AddThreat` forwards to the owning unit's real `ThreatManager`; the manager exposes threat-list values and victim state.
- `Unit::Attack` performs Core attack-state and attacker-reference bookkeeping and rejects dead, deleted or out-of-world targets.

These are promising seams. They do **not** yet prove that a standalone binary can initialize all required global services or that the full combat update loop can be driven safely outside the normal world process.

### Initialization dependencies

The test-map constructor is not lightweight. It reads global Core services including map DBC storage, ObjectMgr temporary GUID state, terrain, persistent-state manager, world configuration, weather and creature-group services; continent maps may also create worker pools. `CreateTestMap` calls instance-data initialization.

Creature construction depends on initialized creature templates/DBC and world configuration. Adding a creature invokes map registration and AI initialization unless a test AI is installed first.

Therefore, do not instantiate `Map` directly (its constructor is protected), or write a fake Map. The harness must reuse normal Core startup initialization for the services required by the selected test map.

## Recommended execution architecture

### Stage A — isolated Core bootstrap smoke test

Implemented as a configuration-gated one-shot mode in the existing `mangosd` executable. It is intentionally smaller than the eventual simulator:

1. run the normal Core initialization path using a dedicated disposable configuration/database;
2. create a fresh dungeon/raid test map through `sMapMgr.CreateTestMap`;
3. assert that the map is registered and remains registered before the combat scenario;
4. delete it through `sMapMgr.DeleteTestMap` and assert the registry entry is gone;
5. set the process exit code from the assertions and reuse the normal WorldRunnable shutdown path.

The mode skips world/RA/SOAP listeners, realm-online/offline updates, daemon/PID-file behavior, account cleanup and mass-mail processing. Before connecting to any DB it verifies that all four configured schema names begin with `PartyBot.Simulator.DatabaseNamePrefix` (default `partybot_sim_`). This guard prevents accidental use of the ordinary realm schema names; the schemas must still be disposable copies.

This lifecycle check proves only that the real Core can create, register and delete an instance map in headless mode. It does not create actors or prove combat. The first map tick is deliberately deferred until Stage B has inserted actors with initialized movement state.

**Startup hook found:** `Master::Run()` calls `sWorld.SetInitialWorldSettings()` before it launches `WorldRunnable` and before `sWorldSocketMgr.StartWorldNetworking()`. This is the first practical hook: required world data/managers have been initialized, and the world listener has not yet been opened. A test-mode branch can therefore skip the listener and normal world loop while reusing the real startup path.

**Important caveat:** `SetInitialWorldSettings()` is not read-only. It writes startup/maintenance data (including the `uptime` record), starts background workers (character DB, async packets, anticheat and possibly LFG), and the Master has already started IO-context runner threads. Simulator mode must use a dedicated disposable database/configuration and reuse the normal shutdown/cleanup path. Simply returning from `Master::Run()` after a test would leak threads and leave services uncleanly stopped.

The map-level `Map::Update(diff)` accepts an explicit diff, but internally still reads wall-clock values and global services (including the movement broadcaster); it also updates sessions, cells, weather, scripts and instance data. A fixed diff alone does not make full-map ticks deterministic. Stage B must determine whether an instance-map tick can be driven safely or whether a test-only clock seam is required. Do not alter production tick semantics to simplify tests.

### Stage B — first real combat proof

Start small and avoid player/group complexity:

- one test-controlled tank-like creature;
- one test-controlled damage dealer;
- one hostile creature with a threat list;
- fixed RNG seed and explicit tick schedule.

Assertions must prove from Core-owned state:

- actors exist on the same real test map;
- `Unit::Attack` establishes actual attacker/victim state;
- `Unit::DealDamage` changes real health and reaches the real death path;
- `Unit::AddThreat` creates/updates real `ThreatManager` references;
- threat ordering and current victim change as expected when the actual Core selection/update path runs;
- cleanup removes every actor and the temporary map.

A test is not successful merely because a helper directly writes health or a fake threat number. Inspect Core-owned objects after Core methods/ticks run.

The exact mechanism for forcing victim reselection (normal CreatureAI update, threat-event processing or another Core update path) remains an implementation audit item. Do not substitute hand-coded target selection.

### Stage C — Engine-to-Core attack executor (runtime CI passing)

- Build a five-role value-only PartySnapshot from same-map simulator actors.
- Let PartyBotEngine select a tank-assist candidate and execute a real Core `Unit::Attack`.
- Verify the actual Core victim, action result and actor cleanup.

### Stage D — triggered spell-effect proof (runtime CI passing)

- Let the healer trigger select an injured party member.
- Execute Vanilla Lesser Heal (2050) through the real Core Spell/SpellEffects path as a triggered Creature cast.
- Verify the Core cast result and actual health increase.

### Stage E — normal Player spell lifecycle (runtime CI passing)

- Construct a real Core `Player` with a local `WorldSession` in the isolated simulator process.
- Require spellbook ownership and let the Engine select the heal.
- Call ordinary non-triggered `Player::CastSpell(..., false)`; verify acceptance, pending cast, GCD, mana cost, normal completion and actual healing.
- Logout and delete the Player through the Core session/map cleanup path.

This remains a simulator fixture, not a production-authenticated PlayerBot or five-member Core Group. Detailed assertions and limitations are recorded below.

### Stage F — movement and defensive action adapters

- [x] First Core point-movement primitive: PartyBotEngine derives a formation destination from the Main Tank snapshot, the adapter calls `MotionMaster::MovePoint`, and runtime CI verifies the real position reaches the destination.
- [x] Player movement-interrupt fixture: the Engine selects the formation destination, and the simulator models the inbound mover-relocation operation by calling `Player::SetPosition`. This enters the native `Player::SetPosition` → `Unit::HandleInterruptsOnMovement` path; the simulator does not inspect spell flags or cancel spells itself. Runtime CI run `#44145923142` proves `castCancelled=1`, patient health `50000>50000`, movement completion and cleanup.
- [x] Add continuous follow/formation tracking on native Core movement generators, Player cast pause/resume, Main Tank handoff and recovery after target removal. Runtime CI `#44159191502` and `#44163805016` pass these distinct Player/Creature slices.
- [x] Stage F6 action-time range/resource revalidation: CI `#44167535205` confirms Core rejects the stale out-of-range and late no-mana Player heals without side effects.
- [x] Stage F7: real dynamic GameObject LOS rejection and `CAN_NOT_MOVE`/`POSSESSED` movement rejection passed in CI `#44170264755`.
- [x] Stage F8: create and tear down a real five-member Core Group and verify production PartySnapshotBuilder reads its same-map Player roster. CI `#44175017402` passed with five members, accurate value copies, cache reuse, Group/ObjectMgr removal, Player session logout and Map detachment.

### Stage G — dungeon encounter simulation

After the action/executor layer and party-wide combat behavior are stable, evaluate loading a real dungeon map with instance scripts/data. This adds grid/terrain/vmap loading, instance state, scripted creature AI, doors and encounter lifecycle. Full dungeon loading is not a prerequisite for the current Core-backed action proofs.

## Scenario format

Use declarative scenario files (JSON or a small C++ builder initially) with scenario name/schema version, map ID and instance flag, RNG seed, actor templates/roles/positions/test AI, initial health/power/threat, timed events, expected assertions, maximum ticks and wall-clock timeout.

Initial scenarios:

| Scenario | Core behavior under test |
|---|---|
| `basic_damage_death` | Real damage, health transition and death cleanup |
| `threat_ordering` | Real threat list values and victim selection |
| `tank_loses_aggro` | Damage dealer overtakes tank and bot response |
| `healer_pulls_aggro` | Healing threat/hostile retarget and tank peel |
| `tank_dies` | Tank death, add retarget and party recovery |
| `healer_dies` | Healing coverage loss and response |
| `multiple_adds` | Multi-target coordination and target reservations |
| `healer_mana_low` | Real power state, spell costs and recovery policy |

## Determinism and performance

- Advance the map with fixed integer millisecond diffs; do not sleep to simulate time.
- Seed every Core RNG facility used. If RNG is process-global, run scenarios in separate processes or add a scoped test seed/reset API.
- Disable unrelated background services and map worker pools only where Core safely permits it; do not change production combat semantics.
- Start with one map and one update thread. No parallel scenarios until isolation is proven.
- Bound ticks, actors, event buffers and wall-clock duration. Emit the seed and complete scenario input on failure.
- Record compiler, Core SHA, data build and scenario schema version in every report.

## Boundaries and non-goals

- This harness is not an AI and must not grow strategy logic.
- It must not use the live Oracle host or its databases, configs, logs or volumes.
- It must not auto-publish or deploy a server image.
- It does not replace live tests for networking, disconnect persistence, client packets, real player behavior or long-duration stability.
- It must not claim deterministic replay until RNG, tick progression, map threading and external data dependencies are controlled.
- It does not replace pure C++14 decision tests; both layers are required.


### Stage B source audit — actor lifecycle and combat semantics

The pinned source audit now confirms the following exact lifecycle:

- Construct a temporary actor with `Creature::Create(guidLow, CreatureCreatePos(map, x, y, z, o), creatureInfo, firstCreatureId)`. The template must come from the loaded `sObjectMgr.GetCreatureTemplate(entry)`; reject a missing template and do not fabricate a `CreatureInfo`.
- Call `Creature::AIM_Initialize()` before installing the simulator-owned AI. This Core lifecycle method initializes the `MotionMaster` and creates the template-selected AI. `Creature::SetAI` is a raw pointer setter; explicitly delete the template AI before replacing it with the probe AI. Do this before `Map::Add(creature)` so `Creature::AddToWorld` does not replace the probe with a factory AI. The Creature destructor owns and deletes the currently installed AI.
- `Map::Add(Creature*)` sets the map, creates/loads the grid as required, inserts the creature into the grid, calls `AddToWorld`, adds active objects, registers the viewpoint and visibility, and invokes `CastSpawnSpell()`. Test templates must therefore be checked for spawn spells and other template-driven side effects; a custom AI alone does not suppress those.
- `Creature::AddToWorld` registers a normal unit GUID with the map before `Unit::AddToWorld`, then initializes AI only if none was supplied. Avoid database-spawn GUIDs and creature-group/linking behavior for simulator actors.

**Cleanup is safety-critical.** Do not call `Map::Remove(creature, true)` for a temporary simulator actor: the normal remove path calls `CleanupsBeforeDelete`, may call `SaveRespawnTime()`, and deletes the object. The test-specific sequence should be: stop the actor's combat/AI activity, call `Map::Remove(creature, false)` while it is still on the map, then delete the detached object explicitly. The `false` path calls `RemoveFromWorld`, unlinks it from the grid and resets its map without saving respawn time or deleting it. `Creature::~Creature` calls `Unit::CleanupsBeforeDelete` before destroying its AI, so references and combat state are cleaned during explicit destruction. Only after every actor is detached and destroyed may the harness call `MapManager::DeleteTestMap`; the map destructor unloads its remaining grids.

Combat API semantics confirmed:

- `Unit::Attack(victim, meleeAttack)` requires both units alive and the victim in-world; it establishes attack state and attacker references. It is not itself a damage event and does not by itself establish a victim threat entry.
- `Unit::DealDamage(..., DIRECT_DAMAGE, ...)` is the real health/death path. The normal hostile-damage path adds threat to the victim through `victim->AddThreat(attacker, threat, ...)`.
- `Unit::AddThreat` only forwards to `ThreatManager` when the receiving unit can own a threat list and both units are on the same map.
- `ThreatManager::getHostileTarget()` updates/sorts the real threat container and calls `ThreatContainer::selectNextVictim`. The pinned selector includes the normal 110% melee / 130% ranged switching thresholds and target-validity checks. A test that calls this method directly proves Core threat selection, but does not prove that a Creature AI automatically invokes it during a map tick.
- `CreatureAI::UpdateAI(diff)` is the intended test-AI update seam. The simulator must verify from the complete Creature/Map update path that this callback is reached on the selected map tick, rather than assuming that `Map::Update(50)` alone advances every creature.


A further tick-path constraint was confirmed in `Map::UpdateCells`: it visits cells around map players and active non-player objects. An ordinary temporary Creature in an otherwise empty headless instance is not enough to guarantee that its `Creature::Update` (and therefore `CreatureAI::UpdateAI`) is called. The simulator must mark its test actors active with `SetActiveObjectState(true)` before adding them, then assert the AI callback counter actually advances after a map tick. This uses the Core's existing active-object update path; it is not a substitute call to the AI. The cell-update cadence is wall-clock/config driven, so a single immediate `Map::Update(50)` may still not cross the configured cell-update interval. The harness needs a bounded way to satisfy that cadence and must report whether the tick updated the actor rather than assuming it did.

The first Stage B proof should be deliberately split into independently reported assertions: (1) template-backed actors can be created, inserted and found on the map; (2) real `DealDamage` changes health and creates the expected threat reference; (3) the real threat selector chooses and switches victims at the Core thresholds; (4) custom AI receives bounded updates; and (5) all actors are removed without respawn persistence before the test map is deleted. A passing direct-damage/threat proof must not be described as a full autonomous combat simulation.

### Stage B implementation now present (Core runtime assertions and push CI passing)

The simulator now contains a bounded first Core-backed Creature/threat scenario:

- Select a normal-rank creature template deterministically from loaded templates, requiring a display and excluding NPCs, civilians, racial leaders, pets, immune templates, and templates with spawn spells, totem spells, default auras, spell lists, scripts, named AI, invisibility or the no-threat-list flag.
- Select a mutually hostile faction-template pair from the loaded Core faction data, rather than hard-coding Vanilla faction IDs.
- Create one threat-owning Creature and two hostile Creature actors from that real template. Each is inserted with a Core-generated map-local GUID, first runs `AIM_Initialize()`, then has its template AI explicitly replaced with a small probe AI before insertion, is marked active before `Map::Add`, and is verified through both `IsInWorld()` and `Map::GetCreature(guid)`.
- Drive bounded real `Map::Update(50)` calls, paced with short wall-clock sleeps, and require all three probe AIs to receive `UpdateAI`.
- Emit exact health progression, applied damage, tank/DPS threat values, selected target GUIDs at each threshold step, AI update counts and per-actor cleanup results in the simulator log.
- Deal real direct damage to the threat owner from the two hostile actors (100, 105, then +10), verify health loss and damage-generated threat references, and check that the Core threat selector retains the first target below the 110% melee threshold and switches above it.
- Clear combat/threat references, detach each actor with `Map::Remove(actor, false)`, and verify it is no longer in-world or registered in the map before explicit destruction.

This Stage B section is deliberately a **Core Creature damage/threat smoke test**, not an autonomous encounter simulation. Later Stage C–E sections document the separately implemented Engine attack and spell/heal slices; movement, boss scripts and multi-phase encounter mechanics remain future work. The probe AI only counts update callbacks. Actor stats are normalized to a large health pool to keep the test damage non-lethal. The tick loop is bounded but still depends on Core wall-clock cell-update cadence; this does not establish deterministic replay.

## Current status and next gate (2026-11-20)

The simulator is now a substantial fixture-backed test layer for the pinned Vanilla 5875 Core; it is not a full autonomous dungeon/raid simulator and does not authenticate real production PlayerBots.

The most recent complete source-code validation is trusted Push CI [#44821298517](https://github.com/tyrael9/core/actions/runs/44821298517), source head `1fe34c90a848b589a042a8f2077b0647eb0b00ad`. It passed the standalone PartyBotEngine tests, report collector tests, Linux ARM64 `mangosd` + `realmd` build, simulator harness checks, full extracted-data fixture download/checksum, disposable-schema run and final Core simulator `Runtime PASS`. Runtime output proves F39 natural Player point arrival/continuation/forced interruption, F40 real potion effect and item consumption plus zero-charge rejection, and F41 CoreAction map-thread resolution with missing-target/stale-map/stale-instance rejection. Artifact [partybot-simulator-1fe34c9](https://github.com/tyrael9/core/actions/runs/44821298517/artifacts/14672696314) was uploaded. The follow-up pure C++14 resolver-propagation regression passed PR CI [#44822853602](https://github.com/tyrael9/core/actions/runs/44822853602); the matching trusted push runtime job is in progress for that same source head.

Fixture-backed coverage includes:

- Real Core map/Creature lifecycle, AI update, damage, ThreatManager references, native target selection and cleanup.
- Engine-selected `Unit::Attack`, triggered Creature healing and ordinary non-triggered Player Lesser Heal through Core cast acceptance, pending/GCD, mana, completion and actual health change. The Player uses a local no-socket WorldSession, not a production account/session.
- Real five-Player Core Group roster and production PartySnapshotBuilder; multi-add threatAssist/healer threat, Main Tank and healer death cleanup/recovery, companion Pet threat snapshots and stale-reference removal.
- Core-derived MovePoint and FollowMovementGenerator behavior, target handoff/recovery, follow pause/resume during no-movement casting, Core range/resource/LOS/control-state checks, and native relocation-driven cast interruption.
- Source/destination Map/instance transfer and teardown, encounter trace lifecycle, party-wide trace-budget overflow, ordinary member sampled health/death/resurrection, PartyBotAI per-hit damage/death, Trigger and candidate prioritization, Engine action-to-Core Spell terminal correlation and NewEngine authority isolation.
- F35 typed AND/alternative prerequisites, F36 mixed ActionResult + Core Spell terminal prerequisites, F37 idempotent settlement, F38 full-PendingActionQueue ready-backlog preservation and F39 correlated Player point-movement terminal results are covered by pure regressions and trusted push fixture runs. The F39 Player fixture verifies natural spline arrival within destination tolerance, movement-terminal continuation release and next-dispatch execution, plus forced ClearType cleanup producing Interrupted.

The fixture-backed Player and Group scenarios prove selected Core APIs and lifecycle seams; they are not a full authenticated production PlayerBot party, class rotation, continuous dungeon AI or boss encounter. Deterministic replay and Stage G dungeon/raid encounter scripting remain future work. F39 proves a typed terminal-result seam for opt-in Player point movement only. F42 is fully closed by trusted Runtime PASS [#44852141749](https://github.com/tyrael9/core/actions/runs/44852141749), including real-Core delayed-use cancellation before/after charge mutation. F41 proves the CoreAction resolver gate. F43's five generic target-maintenance/follow actions have real Core fixture coverage; trusted push [#44864122550](https://github.com/tyrael9/core/actions/runs/44864122550) passed all five adapter fixtures and reached final Runtime PASS, but none is registered as production policy. The simulator still does not establish playable NewEngine combat, class rotations, continuous dungeon AI or boss encounters.

The runner checks all four DB names are isolated under `partybot_sim_*`, reuses normal Core startup/shutdown while skipping public listeners, and never connects to or modifies the Oracle realm. The workflow has no image-publication or deployment step.

### Optional GitHub Actions runtime runner

The repository now contains `tools/partybot-simulator/run-ci.sh`, wired into the ARM64 build workflow as a push-only optional step. It is a no-op until both repository Actions secrets below are configured:

- `PARTYBOT_SIMULATOR_DATA_URL`: HTTPS read-only download URL for a `.tar.gz` archive of the complete extracted-data directory, preserving `5875/dbc/`, `maps/`, `vmaps/` and `mmaps/` at the archive root.
- `PARTYBOT_SIMULATOR_DATA_SHA256`: SHA-256 checksum of that archive.

The database readiness check deliberately requires a TCP connection to `127.0.0.1:3306`, not the container's local socket: the deployment image starts a temporary socket-only MariaDB during seed import before bringing up the normal TCP listener. This avoids launching `mangosd` while the database is still initializing.

The runner extracts the full archive into its isolated `DataDir` and checks that the required DBC files and all three world-data directories are present and nonempty. This supports later terrain, collision, navigation and map-content scenarios without uploading another fixture. It starts the same public vMangos database image used by the pinned deployment wrapper, clones its `mangos`, `characters`, `realmd` and `logs` schemas to `partybot_sim_*`, and points all four Core connections exclusively at those disposable copies. It then runs the one-shot `mangosd` simulator and uploads both console and file logs as a 14-day Actions artifact. It never reads or connects to the Oracle realm.

From the deployment directory, create a single archive while preserving the extracted-data directory structure:

```sh
tar -czf extracted-data-5875.tar.gz -C storage/mangosd/extracted-data maps mmaps vmaps 5875
sha256sum extracted-data-5875.tar.gz
```

On Windows PowerShell (run from the `vmangos-deploy` repository root):

```powershell
$source = ".\storage\mangosd\extracted-data"
tar.exe -czf .\extracted-data-5875.tar.gz -C $source maps mmaps vmaps 5875
if ($LASTEXITCODE -ne 0) { throw "tar failed" }
(Get-FileHash .\extracted-data-5875.tar.gz -Algorithm SHA256).Hash.ToLowerInvariant()
tar.exe -tzf .\extracted-data-5875.tar.gz | Select-Object -First 12
```

The archive listing should start with paths such as `maps/`, `mmaps/`, `vmaps/` and `5875/dbc/`. This is the extracted server data, not the original WoW client `Data` directory.

Upload the archive to a storage service that can supply a stable HTTPS download. Google Drive links are supported through the pinned `gdown` downloader; direct HTTPS object URLs are also supported through `curl`, including a read-only OCI Object Storage Pre-Authenticated Request (PAR). For OCI, keep the bucket private and create a read-only PAR scoped to this single archive object; the PAR URL is a bearer secret, so store it only in the repository Actions secret `PARTYBOT_SIMULATOR_DATA_URL` and never commit or print it. Put the archive SHA-256 in `PARTYBOT_SIMULATOR_DATA_SHA256`. The runner downloads, verifies SHA-256, checks the extracted directory layout and only then starts the disposable Core simulator. Each trusted push to this branch runs the simulator after the full ARM64 build. If either secret is absent, the workflow records a skip rather than attempting a partial runtime test. Google Drive currently rate-limits the selected 5875 archive after repeated runner downloads; a direct HTTPS object URL is the preferred stable source for future runtime runs.

**Runtime update (2026-11-17):** Stage F4 passed on push CI `#44159191502` (`5d3c9c5`): the Core Player FollowMovementGenerator remained paused during five no-movement-cast gate ticks, the ordinary Lesser Heal completed with mana cost, and following resumed to a final separation of `2.00` with cleanup. Stage F5 then passed on CI `#44163805016` (`cfdda0c`): target handoff to a new Main Tank, tracking the new leader instead of the old one, removal of the active target and recovery to the remaining Main Tank all succeeded; final separation was `4.55`, with Follow state and cleanup intact. Stage F6 passed on push CI `#44167535205` (`e52bea6`): stale-snapshot range rejection returned `SPELL_FAILED_OUT_OF_RANGE` (`89`) with no health/mana/cast/GCD side effects, and late mana depletion returned `SPELL_FAILED_NO_POWER` (`77`) with no heal/cast/GCD. Stage F7 passed on push CI `#44170264755` (`e46a246`): Core `Spell::CheckCast` rejected the heal through dynamic GameObject Entry `13965` (`testedModels=13`, `blockedLOS=1`, result `42`), LOS restored after removal, and Core rejected MovePoint for both `CAN_NOT_MOVE` and `POSSESSED`. Stage F8 passed on push CI `#44175017402` (`434231f`): the actual Core Group was registered with five members and a Main Tank assignment; production PartySnapshotBuilder returned all five same-map Player GUIDs and correct scalar state; cache reuse, Core Disband/ObjectMgr removal, session logout and Map detachment all passed, followed by final Runtime PASS. The first Stage F8 attempt (`#44172739682`) had emitted a fixture-local PASS but failed later; the accepted run moved Group teardown after the Player interruption scenario and added explicit Map GUID cleanup assertions. Stage F9 passed on push CI `#44182086347` (`02f0d80`): the single five-Player Group passed initial same-map roster/value/cache checks; two Core hostile adds initially targeted Main Tank; a 20%-max-health nonlethal hit left Tank alive at `343/1717`; ordinary Lesser Heal completed (`1374>1423`, mana `2896>2866`); Core `threatAssist(400)` distributed assist threat and both adds selected healer (`212.2` each); production snapshot copied both threats/victims and Group/session cleanup passed, followed by final Runtime PASS. Stage F10 passed on push CI `#44185236970` (`1a463d8`): after the real five-Player Group's two adds selected the healer through Core `threatAssist`, normal Core lethal damage killed the Main Tank and removed its references from both ThreatManagers; native `SelectHostileTarget` retained the living healer. A refreshed production snapshot marked the Tank dead and copied both healer victims/threat values. Killing the healer then removed both healer references; native selection moved both adds to the surviving DPS, and a second refreshed snapshot marked Tank+Healer dead, DPS alive, copied the DPS as both victims, and contained no stale dead-player threat entries. Group removal, all session cleanup and final Runtime PASS succeeded. Stage F11 adds Core-derived melee reachability to threat snapshots so the engine can distinguish Core's 110% melee and 130% ranged aggro thresholds. Do not jump to dungeon scripts.


## Stage C — PartyBotEngine-to-Core executor vertical slice

The next integration step keeps the simulator on the same isolated test map and reuses the real template-backed Core Creature lifecycle. It creates five party-role actors (tank, healer, melee DPS, ranged DPS and support) plus one mutually hostile target. The roster and hostile are projected into GUID/scalar-only `PartySnapshot` values; no live Core pointers are stored in the decision model.

A simulator Trigger emits a tank-assist candidate. `PartyBotEngine::Evaluate` performs the normal action lookup, eligibility checks and channel arbitration. The selected action adapter resolves the bot and target GUIDs back through the current `Map`, revalidates life/hostility, then calls the pinned Core `Unit::Attack`. The test requires the report to say `Executed`, the action result to be `Success`, and the tank's actual Core victim pointer to equal the hostile Creature. All six actors are detached and destroyed before map deletion.

This is deliberately a narrow proof:
- It validates the real Engine evaluation/execution boundary and one real Core action adapter.
- The five roster entries are simulator Creature actors, not authenticated `Player` objects or a Core `Group`.
- Stage C proves the Engine-to-Core attack boundary only; Stage D and Stage E separately prove triggered Creature healing and normal non-triggered Player healing.
- These slices still do not prove production PlayerBot authentication, real Group membership, movement generators, class rotations or a full dungeon AI. Stage F should add movement/formation and defensive actions with Core precondition revalidation.



## Stage D — PartyBotEngine healer triage and triggered Core spell effect

This completed vertical slice adds a healer-role trigger and a `core_heal` Action adapter. The trigger reads only the value snapshot and emits a healing candidate for an injured living party member. The action resolves caster/target GUIDs on the current test map, checks that the spell is a heal effect and that the two units are alive, friendly and the target is still injured.

The simulator uses Vanilla spell 2050 (Lesser Heal, Rank 1). It requires all of the following:
- PartyBotEngine registers the action, evaluates the healer trigger and selects the injured tank.
- The adapter calls the pinned Core `SpellCaster::CastSpell` API and receives `SPELL_CAST_OK`.
- The Core Spell / SpellEffects path increases the target's actual health; the measured delta is logged and checked.
- Both Creature actors are detached and destroyed before the test map is deleted.

**Important scope limitation:** this first fixture deliberately uses a triggered cast from a template-backed Creature. This still exercises the real Core spell implementation and healing effect, but bypasses player spellbook ownership, mana cost, GCD and cast-time progression. It is not proof that an authenticated PlayerBot can cast a known spell normally. A separate non-triggered Player-backed slice must cover those mechanics before this adapter is used by production PlayerBots.

The optional CI runner now requires both Stage D and Stage E PASS markers in addition to the Stage A/B and Stage C markers. It remains push-only, uses the complete extracted-data fixture and four disposable `partybot_sim_*` schemas, and has no image-publish or deployment side effects.


## Stage E — normal Player spell execution

Stage E adds an actual Core `Player` as the Engine healer. The simulator constructs it through the pinned Player creation path (`Player::Create`, real Player stats/default spell initialization, a local `WorldSession`, map insertion and ObjectAccessor registration), rather than disguising a Creature as a Player. The fixture is not authenticated against a production account and is never persisted; it uses the disposable simulator DB and logs out through `WorldSession::LogoutPlayer(false)` before map teardown.

The Engine candidate still comes from the same healer-triage trigger. The Player action adapter re-resolves the healer and patient GUIDs, requires the healer to actually know spell 2050, checks spell readiness/GCD/current-cast state and friendly living target state, then calls the ordinary non-triggered `Player::CastSpell(..., false)` path.

The runtime assertion distinguishes acceptance from completion:
- The Engine reports the action as executed and the Core returns `SPELL_CAST_OK`.
- A generic spell remains pending immediately after acceptance and the Player GCD is active.
- The Core map ticks advance the normal cast to completion.
- The patient Creature's actual health increases and the Player's mana decreases.
- The Player logs out and is deleted by the Core session/map cleanup path; the patient actor is also destroyed.

This is the first Player-backed spell slice, not yet a production PlayerBot integration. It does not yet exercise a five-member Core Group, concurrent bot casters, cast interruption/movement cancellation, target range/LOS failure matrices, or a full combat rotation. The local session is deliberately not registered as a live account session; all map, spell, and cleanup behavior is exercised on the isolated test map.


### Stage E timing detail

The first Player-backed run confirmed that `Map::Update(t_diff)` does not advance Player spell events merely because a synthetic diff is passed. `Map::UpdatePlayers()` and session movement/spell processing are throttled against the Core's monotonic `WorldTimer`. The fixture therefore waits between bounded map updates, allowing the normal Player update cadence and spell event processor to advance in real time. This is intentional: the simulator must not fake completion by directly advancing a cast timer or applying the heal itself.


## Stage F — Engine-selected Core movement and defensive-action foundations

### Stage F1 — Core point movement

The first movement slice adds a destination payload to `ActionCandidate` and a formation trigger that derives a 2.5-yard trailing position from the Main Tank's snapshot coordinates. The adapter re-resolves mover and leader GUIDs on the current map, checks life/faction/map/instance/control state and finite destination coordinates, then invokes `MotionMaster::MovePoint(..., MOVE_NONE)`.

The fixture uses two active Core Creature actors on the isolated map. Runtime CI requires the Engine to select the leader as the target, the action report to be Executed/Success, the real movement generator to become `POINT_MOTION_TYPE`, the mover's actual distance to decrease and its final position to reach the derived destination before both actors are detached and destroyed.

This proves one Core point-movement primitive and the Engine-to-Core movement boundary. Continuous follow and native Player cast interruption are covered by the later Stage F2/F3 fixtures; formation slot arbitration and defensive movement remain out of scope.


### Stage F2 — movement interrupts an in-flight Player cast

A second Stage F scenario starts an ordinary non-triggered Player Lesser Heal through the Engine, confirms that the cast is pending with GCD, then runs a separate Engine movement decision for the same Player. The formation trigger derives a destination from the Main Tank snapshot. For this Player fixture, the adapter models the inbound mover-relocation entry point by calling `Player::SetPosition` with that destination; the Core owns movement-interrupt policy.

Runtime CI `#44145923142` verifies the native `Player::SetPosition` -> `Unit::HandleInterruptsOnMovement` -> `SpellCaster::InterruptSpellsWithInterruptFlags` path cancels the cast, preserves target health (`50000>50000`), reaches the destination and cleans up the Player/session and Creature. The adapter does not duplicate spell-interruption policy or call `InterruptSpell` directly.

Stage F2 timing note: the fixture performs one ordinary Player/map update before the cast begins. This primes `Map::UpdatePlayers`' wall-clock cadence so the first post-movement update cannot carry a stale multi-second diff and complete the heal before a subsequent tick observes movement. The test relies on real Core Player relocation and movement-interrupt handling; it never advances cast state directly or applies healing itself.

### Stage F2 investigation history (superseded by the passing native-path runtime test)

The earlier failed runs are retained here as debugging history only. Attempts that manually inspected spell flags or called `InterruptSpell` from the simulator adapter were removed because they bypassed Core's native relocation path. Source audit established that inbound mover relocation enters `Player::SetPosition` and `Unit::HandleInterruptsOnMovement`, whereas server-side point movement updates the Player spline later in `Unit::Update`.

The accepted fixture models the inbound relocation seam through `Player::SetPosition`; it does not construct or inject a network movement packet, and it does not implement spell-interruption policy. Runtime CI `#44145923142` passed with the generic spell cleared, target health unchanged, movement complete and actor/session cleanup successful.

### Stage F3 — continuous follow through the native Core FollowMovementGenerator

The follow fixture adds a `core_follow` action and a Main-Tank follow trigger. The action re-resolves the follower and leader from the current map, validates life, faction, map/instance and movement-control state, then calls `MotionMaster::MoveFollow(leader, 2.5f, PI)`.

The simulator does not calculate per-tick movement or write positions. Core's `FollowMovementGenerator` owns path generation, movement updates and target tracking. The runtime scenario requires the Engine to select and execute the follow action, the follower to reach formation range, and then the Main Tank to move 10 yards using Core `MovePoint`. The follower must track that relocation, retain `FOLLOW_MOTION_TYPE`/`UNIT_STATE_FOLLOW`, and finish within 5 yards of the leader before both actors are cleaned up.

Runtime CI `#44153619126` on commit `ccb4707` passed: `initialCaughtUp=1`, `leaderReached=1`, `followerTracked=1`, final separation `1.87`, `followGenerator=1`, `cleanup=1`.

The fixture is still a Core-backed simulator proof using Creature actors, not production PlayerBot follow behavior or a real Core Group. Retargeting/recovery edge cases, formation slot arbitration, LOS/range checks and defensive movement remain future work.

### Stage F4 — Player follow pauses for a non-triggered cast

This fixture uses a Core `Player` with a local `WorldSession` as the follower and a template-backed Creature as the Main Tank. PartyBotEngine selects the normal `core_follow` action, which installs Core's `FollowMovementGenerator<Player>`. After the Player reaches the formation distance and stops, PartyBotEngine selects the existing Player-backed Lesser Heal action against the Main Tank. The leader then moves through its Core `PointMovementGenerator` while the Player's cast remains pending.

The intended Core behavior is the guard in `FollowMovementGenerator<T>::Update`: while `IsNoMovementSpellCasted()` is true, the Core stops the follower and does not start another movement spline. The test observes the real pending Player spell and Core Player position/state; it does not implement a simulator-side movement veto, write the Player position, or directly complete the cast. After the ordinary Core SpellEvent completes the heal and consumes mana, the same FollowMovementGenerator must resume tracking the moving Main Tank.

Acceptance requires the Engine-selected follow and heal actions, a pending/GCD cast over multiple Player updates, the Core `IsNoMovementSpellCasted()` gate returning true on at least two updates, the Player remaining within 0.25 yards of its pre-cast position while that gate is active, the leader reaching its destination, a real completed heal/mana cost, follow resuming after cast completion, final formation distance within 5 yards, the Follow generator remaining active, and Player/session plus Creature cleanup. The fixture waits for two consecutive position-stable samples within formation range, then resets the leader to half health immediately before triage so passive Creature regeneration during the approach cannot invalidate the heal candidate. Runtime CI `#44159191502` on commit `5d3c9c5` passed: `initialCaughtUpStable=1`, `stationarySamples=2`, `castAccepted=1`, `pendingTicks=6`, `coreNoMovementTicks=5`, `maxCastMove=0.00`, `castCompleted=1`, `leaderReached=1`, `followPaused=1`, `followedAfterCast=1`, `finalDistance=2.00`, `followRetained=1`, `cleanup=1`.

The first runtime attempt (`#44157542291`) compiled and ran all previous stages successfully, and showed the Player follow generator tracking the leader after relocation. The new fixture did not reach the cast phase: the Player's arrival condition used the Core `IsStopped()` flag, which did not serve as a reliable settled-position observation for this Player movement; during the approach the injured Creature also regenerated enough health that healer triage emitted no candidate. The revised fixture uses two consecutive position-stable samples and reapplies the half-health test condition immediately before evaluating healer triage. This remains a test-fixture correction; no Core combat policy is being reimplemented.

This is a Player-backed Core simulator fixture, but the test Player still uses a local unauthenticated session and is not a production PlayerBot or real Core Group member.


### Stage F5 — Follow target handoff and recovery

The simulator's `core_follow` action remembers the last successfully selected target GUID. A repeated candidate for the same active FollowMovementGenerator is a no-op; a candidate for a different Main Tank remains useful and is executed through the Core `MotionMaster::MoveFollow` API, which replaces the current movement generator with a new native `FollowMovementGenerator`.

The runtime fixture creates one follower and two friendly leader Creatures. It first follows Main Tank A, then changes the snapshot assignment to Main Tank B while the original FollowMovementGenerator is still active. It requires the Engine to select B and successfully execute the retarget action. Both leaders then move through Core `PointMovementGenerator`s in opposite directions; the follower must arrive within 5 yards of B and remain at least 15 yards from A, proving the Core generator tracks the new leader rather than the stale target.

Next, the fixture removes B while it is the active follow target, advances normal Core map updates, promotes the still-present A back to Main Tank, and requires the same Engine action to recover by installing a new Core FollowMovementGenerator for A. A moves again through Core `MovePoint`; the follower must track A, retain FOLLOW state and clean up all actors.

The simulator does not move the follower, rewrite positions, or synthesize target tracking. It only updates the scalar PartySnapshot, evaluates the Engine, and invokes Core movement APIs. Runtime acceptance also requires both leader movement generators, handoff and recovery decisions, followed-target removal, final formation range, and complete actor cleanup.





### Stage F8 — Real Core five-member Group and production snapshot builder

This fixture creates five real Core Player objects through the same local-session Player construction helper used by the Player spell tests. It creates a normal Core Group with the first Player as leader, registers that Group with ObjectMgr, and adds the other four Players through Group::AddMember. The group is a real five-slot party, not a hand-authored member vector.

The fixture calls the production PartySnapshotBuilder::GetOrBuild using the first Player and a real PartyCoordinator. It requires the resulting value snapshot to use the actual Group ID, Map ID and instance ID, contain exactly five members, and resolve every actual Player GUID through the Group member slots and current Map. It verifies online/alive state, Priest class/level, health/max health, power/max power and coordinates. The test Players have no PartyBotAI attached, so the expected role is explicitly Unknown; this is not misreported as a role-classification test.

A second GetOrBuild call inside the cache window must return the same snapshot epoch/capture time. The fixture then calls Core Group::Disband, verifies every Player has been unlinked, removes the Group from ObjectMgr, and logs out all five local sessions. Group and group_member rows are created/deleted only inside the runner's disposable partybot_sim_* database clones; no production character or group data is modified.

Runtime acceptance requires five unique same-map Player GUIDs, Group registration and membership, a five-member production snapshot, accurate scalar copies, cache reuse, Group/ObjectMgr removal and complete session cleanup.






### Stage F10 — Main Tank and healer death cleanup with multi-add recovery

This scenario continues inside the same five-Player Core Group and the same two hostile Creature threat lists used for F9; no second Player/session/Group fixture is created. A third Player first establishes lower real Core damage threat on both adds while the healer remains above the 130% ranged switch threshold.

The Main Tank is then killed by normal Core Creature DealDamage using its exact current health. The acceptance check requires the Player to enter the Core death state, both mobs' ThreatManager entries for the Tank to disappear through the Player HostileRefManager death cleanup, and native Unit::SelectHostileTarget to leave both adds on the still-living healer. A fresh production PartySnapshotBuilder call from the healer must contain five members, mark the Main Tank dead, and show both hostiles targeting the healer with the surviving threat entries copied.

Next the active healer is killed through another real Core DealDamage event. Its HostileRefManager must remove the healer from both hostile ThreatManagers; after native SelectHostileTarget calls, both mobs must select the remaining DPS. A final fresh production snapshot from that surviving DPS must show the Tank and healer dead, the DPS alive, exactly two hostile snapshots, both current victims set to the DPS, only the remaining live DPS threat entries, and no stale threat entries for either dead player.

The simulator does not remove references or set victims itself. Unit::DealDamage and Unit::SetDeathState own death; HostileRefManager::deleteReferences propagates the reference removals; Unit::SelectHostileTarget and ThreatManager own victim selection; PartySnapshotBuilder reads the resulting live Core state. Acceptance includes a single Group/ObjectMgr disband, both hostile Creature cleanups, all five Player session logouts, Map GUID detachment, and the full runtime PASS marker.


### Stage F9 — five-Player multi-add healer-threat projection

This fixture creates five real Core Player objects and local WorldSessions, registers a real Group, converts it to raid mode only so the pinned Group Main Tank assignment API is available, then marks the first Player as Main Tank. Two template-backed hostile Creatures are inserted on the same Map using the ordinary Core Creature lifecycle.

Both hostiles enter combat with the Main Tank and acquire their initial threat through real Player DealDamage calls. The second Player then completes a normal non-triggered Lesser Heal on the injured Main Tank. The fixture applies one explicit scripted assist-threat event through the Core HostileRefManager::threatAssist API on the healed tank; the API itself distributes that event over the two real hostile references, and each hostile ThreatManager::getHostileTarget must select the healer after the configured event crosses the actual Core threat-switch threshold. The simulator does not write threat values into either ThreatManager, sort a fake threat list, choose a victim itself or duplicate the Core selector.

The fixture then calls the production PartySnapshotBuilder::GetOrBuild from the real Group leader. It requires a five-member roster with the actual Main Tank marker, exactly two hostile snapshots, both hostile current victims set to the healer, and threat entries for Main Tank and healer copied exactly from the corresponding Core ThreatManager values.

The assist amount is an explicit scenario event (400 total across two hostile references), not a claim that this Core/database revision automatically derives threat from Lesser Heal's amount. The first F9 attempt (`#44178467285`, `c41721f`) applied 3000 damage to an unequipped level-60 Priest, killing the Tank before the heal; the zero-health/zero-mana-cost diagnostic and empty hostile-reference list came from Core's normal death cleanup. The next attempt (`#44180425226`) also confirmed that running two independent five-Player Group fixtures sequentially on this headless Map is not a valid lifecycle test. F9 now reuses one five-Player Group: initial roster/value/cache assertions run before combat; Tank damage is 20% of live max health and must leave the Tank alive and injured; the healer faces the target before the normal cast; final threat projection and the single Group/session cleanup run at the end. The intrusive HostileRefManager list is iterated directly, and both initial tank threat values remain in the diagnostics. The real heal is still performed through the ordinary spell pipeline, while the test separately targets the shared Core assist-threat path used for positive spell/buff/heal threat when such an event is emitted. Follow-up scenarios must still cover actual tank death, healer death and re-target recovery across multiple adds.

Acceptance also includes F8's initial same-map roster, Main Tank marker, copied scalar values and cached-snapshot reuse; then all hostile Creature threat references are removed, the single Group is disbanded/removed from ObjectMgr, all five sessions log out, every Player GUID disappears from the Map, and the entire simulator run reaches its final Runtime PASS marker.


### Stage F7 — Core LOS collision and movement-control safety

The LOS fixture creates a real Player healer and injured Creature target with a clear baseline ray. It discovers loaded Vanilla GameObject templates with a collision-bearing door or solid generic model, creates each candidate through GameObject::Create, and inserts it into the map so Core registers the model in the dynamic collision tree. The fixture keeps the first model/orientation that makes Player::IsWithinLOSInMap(target) return false. No simulator LOS flag or synthetic geometry result is used.

PartyBotEngine selects its ordinary Player Lesser Heal while the PartySnapshot still contains the same living injured target. After the closed GameObject model blocks the line, the action calls ordinary Player::CastSpell; Core Spell::CheckCast must return SPELL_FAILED_LINE_OF_SIGHT. The fixture requires no health change, mana cost, pending cast or GCD, then removes the GameObject through the non-persisting map remove path, verifies LOS is restored and cleans the Player/session and Creature.

The movement-control fixture creates a normal Engine formation candidate and evaluates the real SimulatorCoreMovePointAction while the Core mover has UNIT_STATE_CAN_NOT_MOVE, then UNIT_STATE_POSSESSED. Both candidates must be rejected as impossible before execution; no PointMovementGenerator may start and the mover's position must remain unchanged. The adapter's execution-time check applies the same state mask so stale selection cannot bypass the movement safety gate.

The simulator changes no combat or LOS policy. Core dynamic collision and Core Unit state are authoritative; the fixture only creates/removes a real GameObject and injects the corresponding Core unit-state bits to test the executor boundary. A real root/stun aura-to-state transition and additional crowd-control types remain future coverage.

Runtime CI `#44170264755` on `e46a246` passed: `registered=1`, `selected=1`, baseline LOS clear, `blockerTemplates=370`, `testedModels=13`, collision model `blockerEntry=13965`, `blockedLOS=1`, `executionFailed=1`, `castResult=42` (`SPELL_FAILED_LINE_OF_SIGHT`), health `50000>50000`, mana `2896>2896`, no pending/GCD, `losRestored=1`, `cleanup=1`. The movement fixture also passed with `rootedRejected=1`, `possessedRejected=1`, `noMovementStarted=1`, `positionUnchanged=1`, `cleanup=1`.


### Stage F6 — Player heal execution-time range and resource rejection

This fixture deliberately exercises the difference between a value snapshot and authoritative Core state. It first constructs an injured target 60 yards from a real Core Player healer, while the PartySnapshot still contains a stale nearby position for that target. PartyBotEngine is expected to select the heal candidate from the value snapshot; the Engine action then calls ordinary non-triggered Player::CastSpell, and the pinned Core Spell::CheckCast must return SPELL_FAILED_OUT_OF_RANGE. The action result must be ExecutionFailed/Failed, with no health change, mana consumption, pending cast, or GCD.

The second case evaluates a heal candidate while the Player has normal mana, then sets the Player's real mana to zero immediately before ExecuteSelected. The same action must reach Core Spell::CheckPower, which returns SPELL_FAILED_NO_POWER; again, the result must not be reported as success and there must be no health change, cast, GCD or resource consumption.

This is intentionally an execution-boundary proof, not a simulator implementation of spell range or mana-cost formulae. The fixture does not calculate range, LOS, or mana cost itself; it requires the pinned Core Spell pipeline to reject the action and reports that authoritative result separately from the Engine decision.

Runtime acceptance: both candidates are selected from their scalar snapshots, both execution attempts fail with the exact expected Core SpellCastResult, health remains unchanged, no cast/GCD starts, the first case consumes no mana, the second case remains at zero mana, and Player/session plus both Creature fixtures are cleaned up. LOS remains a separate open case until a deterministic blocked VMap line can be identified in the headless test map.

Runtime CI `#44167535205` on `e52bea6` passed. The stale-nearby snapshot/60-yard Core target case returned `SPELL_FAILED_OUT_OF_RANGE` (`89`) with `rangeSelected=1`, `rangeExecutionFailed=1`, health `50000>50000`, mana `2896>2896`, `rangeNoPending=1`, `rangeNoGcd=1`. The late resource depletion case returned `SPELL_FAILED_NO_POWER` (`77`) with `noPowerSelected=1`, `noPowerExecutionFailed=1`, health `50000>50000`, mana `0`, no pending cast/GCD, and `cleanup=1`.


Runtime CI `#44163805016` on commit `cfdda0c` passed: `aiReady=1`, `registered=1`, `initialSelected=1`, `initialFollow=1`, `initialCaughtUp=1`, `handoffSelected=1`, `handoffExecuted=1`, `handoffTargetChanged=1`, both leader movement generators started and reached destination, `followerTrackedNewLeader=1`, `oldLeaderRemoved=1`, `recoverySelected=1`, `recoveryExecuted=1`, `recoveryTargetRestored=1`, `recoveredToAvailableLeader=1`, final separation `4.55`, `followGenerator=1`, `cleanup=1`.



### Stage F11 — Core melee reachability on each threat reference

The production snapshot builder copies `HostileReference::getTarget()` reachability by calling the hostile Creature's native `Unit::CanReachWithMeleeAutoAttack`; it does not derive reachability from scalar distance or party-member-to-member geometry. Each `ThreatEntrySnapshot` keeps only the target GUID, Core threat value/status flags, and the Core-computed melee-reachability bit.

The F11 runtime fixture exercises the same four Main Tank/Healer references across two hostile Creatures. The first hostile is placed close enough for both Players to be melee-reachable; the second stays well outside melee reach. The simulator re-resolves each GUID from the hostile's Map and compares the copied snapshot bit with a fresh direct Core API call. Acceptance now requires exactly four parity matches with the expected coverage split: two reachable and two unreachable. The CI harness separately greps the explicit coverage counters, so a fixture that accidentally places all samples in one state cannot pass.

Runtime CI `#44213077421` on commit `6066306` passed on the Linux ARM64 / Vanilla 5875 runner. The F9 diagnostics reported `meleeReachability=4/4 reachable=2 unreachable=2`; every copied bit matched a fresh `CanReachWithMeleeAutoAttack` call for the same resolved Core Unit. The runner required the 2/2 coverage split, completed the full Core-backed simulator scenario, observed the final Runtime PASS and shut down cleanly. F11 is complete.


### Stage F12 — discover every hostile reference held by a party member

The production builder previously discovered hostiles through member current-victim and attacker relationships. That misses a hostile which still has a threat reference to a party member but has switched its current victim to an outsider or another non-party unit. This matters for healing/assist threat: Core `HostileRefManager::threatAssist` walks every reference held by the healed unit, not only mobs currently attacking it.

Stage F12 extends the builder to enumerate each Group member's `GetHostileRefManager().getFirst()` chain. Each reference's source ThreatManager resolves to the hostile owner; the builder adds that hostile to the snapshot even when no Group member currently has it as an attacker or target. It also merges a missing per-member threat entry from the linked reference itself. This preserves offline references which have been moved out of the hostile's active online `getThreatList()`, together with Core's `isOnline` and `isAccessable` flags.

The runtime fixture uses one real five-Player Group, two hostile Creatures and one same-faction Creature outside the Group. After the second hostile switches its current victim to the outsider, no Group member is its current attacker. The fixture then marks the Tank's reference offline through the Core HostileReference API, proves `getThreat(tank, false)` no longer sees it while `getThreat(tank, true)` still does, and requires PartySnapshotBuilder to discover the hostile from the Tank's HostileRefManager and copy the offline entry. It restores the reference and hostile target before F10's Tank/Healer death-recovery assertions. This direct status transition is a deterministic fixture seam to test the Core offline-container path; the builder itself does not mutate reference state.

Runtime CI `#44215877767` on commit `1a3aa02` passed on the Linux ARM64 / Vanilla 5875 runner. The fixture reported `outsideVictim=1 noPartyAttacker=1 tankRef=1 offlineSnapshot=1 nonVictimHostile=1 restored=1`; the runner required the explicit F12 PASS marker, the prior F10 death-recovery assertions, and the full simulator final Runtime PASS. The offline reference was toggled only through the Core HostileReference API to exercise the offline-container seam; PartySnapshotBuilder itself only read and copied Core state. F12 is complete.


### Stage F13 — shared PartyBotAI encounter trace budget overflow (passed)

The shared encounter budget is owned by the map/instance PartyCoordinator rather than by each bot. Stage F13 uses two distinct PartyBotAI objects attached to two real Players in the five-member Core Group fixture. Both AI objects share one PartyCoordinator and each alternates its actual Core victim between the same two live hostile Creature fixtures using `PartyBotAI::AttackStart`.

The fixture requests 512 successful victim switches from the first bot and 513 from the second. The coordinator must admit 1,024 detail events across both instances, then allow the first overflow to emit the one shared `trace_limit` marker. The simulator requires the combined successful switch count to equal 1,025 and verifies the coordinator suppresses any subsequent detail admission. The runner separately greps for exactly one formatted `event=trace_limit reason=detail_budget_exhausted` line and the explicit Stage F13 PASS marker.

This is a Core integration test of PartyBotAI's real target-change observer and shared encounter budget. It does not simulate combat damage or replace Core target selection. The scenario passed again as part of the full F13-F17 fixture-backed run [#44581612462](https://github.com/tyrael9/core/actions/runs/44581612462).




## Stage F17 — bounded trigger telemetry and originating-trigger correlation (passed)

The fixture registers the real candidate-only Shadow strategy set and evaluates it with a value-only party snapshot containing a healer and one injured party member. The expected report contains three Trigger observations: `healing_triage` active with one candidate, `tank_target` inactive and `dps_target` inactive. The candidate must retain both its strategy name and the originating `trigger_name=healing_triage`.

The fixture passes those observations through the production `DecisionTrace` formatters and the same coordinator detail admission used by encounter traces. `tools/partybot-simulator/run-ci.sh` requires the exact `trigger_summary` counts, all three formatted Trigger rows, the correlated candidate record and the dedicated F17 PASS marker. Trusted ARM64 / Vanilla 5875 push CI [#44581612462](https://github.com/tyrael9/core/actions/runs/44581612462), commit `0ce8cb28aa2e1af47982d8775728ba3b8d772f84`, passed the complete simulator and final Runtime PASS.

This proves bounded decision-observation formatting and Trigger-to-candidate correlation. It does not prove that these Shadow candidates execute or that Legacy policy has been replaced.

## P7.3b applied periodic threat-component fixtures (2026-11-18)

The existing simulator now carries separate bounded applied-event fixtures for periodic DoT, HoT, helpful power restoration and Mana Leech. These are **one completed Core tick** checks; none is a forecast of future ticks or a complete pre-action estimate.

- **Periodic damage:** real Shadow Word: Pain (10894) Aura tick through Core Aura scheduling and `Unit::DealDamage(DOT)`; 142 applied damage matched estimated/actual threat 142.000 (full runtime CI #529).
- **Periodic healing:** real Rejuvenation (9841) Aura tick; 189 effective health gain distributed 47.250 threat to each of two live hostile references, matching both ThreatManager deltas (full runtime CI #529).
- **Periodic power:** the pinned spell store has 13 ordinary Mana PERIODIC_ENERGIZE entries and 2 OBS_MOD_MANA entries, but no native ENERGY PERIODIC_ENERGIZE entry. To exercise all three Core switch branches without violating `Spell::Spell`'s pointer-identity assertion, the fixture keeps the original SpellMgr-owned Rejuvenation entry pointer and temporarily overrides only `EffectApplyAuraName[0]` and `EffectMiscValue[0]` inside an RAII guard. It restores both original DBC fields after the Aura is removed. The tested cases are Energy PERIODIC_ENERGIZE (assist threat), Mana PERIODIC_ENERGIZE (1.12 NoThreat exemption) and OBS_MOD_MANA (Mana assist threat). This is a bounded, isolated Core fixture technique, not a claim that the canonical DBC includes an Energy spell.
- **Periodic Mana Leech:** a native single-effect 5875 SPELL_AURA_PERIODIC_MANA_LEECH entry is selected from SpellMgr. A real triggered cast and Core Aura tick must drain target Mana, credit the caster's effective Mana gain, and match the direct 50%-assist threat component against the leeched hostile's own ThreatManager. The test excludes Mark of Kazzak's depletion explosion and Improved Drain Mana bonus-damage cases, because those are additional impact rows not covered by this component.

Runtime verification for the latest Power/Mana-Leech fixtures is still pending. ARM64 compile and pure Engine tests pass, but trusted push runs have not reached mangosd startup because Google Drive repeatedly returns its per-file download-quota error. `tools/partybot-simulator/run-ci.sh` now accepts a direct HTTPS archive URL via `curl` as well as Drive via `gdown`; an OCI Object Storage read-only PAR is the preferred repeatable source. The archive SHA-256 is checked before extraction. No runtime PASS claim is made until the dedicated markers and the final simulator Runtime PASS are present.



### Periodic-life-leech composite runtime slice (fixture-backed runtime passed)

A further fixture covers Core's shared `SPELL_AURA_PERIODIC_LEECH` damage/self-heal path. It creates one friendly caster and two real hostile references on that caster, applies a native ordinary periodic-leech Aura to hostile A, and waits for one real Core tick. The fixture compares hostile A's ThreatManager delta against the sum of its applied periodic-damage component plus half of the caster's actual self-heal assist, and compares hostile B against the other half of the heal-assist fan-out. It reuses the damage/heal component rows and deliberately leaves the full action estimate Unknown. The CI runner requires a dedicated PASS marker. Trusted push CI [#44556650342](https://github.com/tyrael9/core/actions/runs/44556650342) passed this fixture together with the complete ARM64/Vanilla 5875 runtime and final simulator Runtime PASS. The later full regression run [#44716873212](https://github.com/tyrael9/core/actions/runs/44716873212) also passed the simulator-wide suite.


## Stage F14 — sampled non-PlayerBots member health and lifecycle trace

F14 validates sampled state-delta tracing for an ordinary Player without `CombatBotBaseAI` in the real five-Player Group. The fixture captures a baseline through `PartySnapshotBuilder`, applies actual Core `Unit::DealDamage` for nonlethal and lethal health changes, then calls `Player::ResurrectPlayer`. A fresh map-thread snapshot after each Core operation is diffed by a PartyCoordinator and emitted through the same DecisionTrace formatter/admission path used by PartyBotAI.

The runtime runner requires exactly one `party_member_health`, `party_member_death`, and `party_member_resurrect` record for the same member GUID. Initial baselines and unchanged snapshots emit nothing. PartyBot members are excluded because their PlayerAI callbacks are authoritative. These are sampled health/alive deltas, not a per-hit damage stream.

## Stage F19 — Engine action ID through Core Spell::prepare/finish (passed)

The Player-backed healer fixture uses a real `PartyBotAI` as both the Engine action observer and Core PlayerAI. A PartyBotEngine-selected direct Player heal adapter runs through the real `Player::CastSpell` path. The fixture requires one nonzero 64-bit action ID and the same encounter ID on `engine_action_attempt`, `engine_action_result` and the later `cast_terminal`; the terminal sequence must follow the adapter result. It also checks known-spell ownership, accepted pending cast/GCD, Mana consumption, actual Lesser Heal health gain, cleared active/pending correlation state and Player/session cleanup.

Trusted push CI [#44594126823](https://github.com/tyrael9/core/actions/runs/44594126823), commit `3ad73a5d58effdb019540e8f10861122171165f4`, passed full Linux ARM64 / Vanilla 5875 build and fixture runtime. The observed trace used encounter_id=1/action_id=1 with attempt/result/terminal sequence numbers 2/3/4. This explicitly distinguishes synchronous adapter acceptance from asynchronous Core Spell completion.

## Stage F20 — full-report bounded decision summary (passed)

The `DecisionSummary` projection counts every candidate outcome in the full report: arbitration-selected, executed, execution-failed, lower-priority same-channel, missing-action, impossible, useless, multiplier-veto, invalid-priority, threat-unknown and threat-budget-veto. The Core Player heal fixture emits a summary after `ExecuteSelected`, proving that the selected count survives the status transition to Executed and that the fixed-width key/value record is produced under the coordinator's shared detail budget. Pure tests populate every bucket, including a non-arbitration NotSelected row that must not inflate the channel-loser count.

Trusted push CI [#44612693003](https://github.com/tyrael9/core/actions/runs/44612693003), head `97c5e6017a15df4ab0e2695e4b653ab590e43602`, passed the pure Engine suite, report collector, full ARM64/Vanilla 5875 build, fixture-backed runtime and the final simulator `Runtime PASS`. Runtime evidence included one complete summary (`candidates=1 selected=1 executed=1 execution_failed=0`, all rejection buckets zero), the real Core Lesser Heal effect, Mana `2896>2866`, active LastManaUse and one action_id correlating Engine attempt/result with the later successful Core cast terminal. The fixture's PartyBotAI is intentionally pre-initialized and its Legacy update deferred because this scenario tests the real PlayerAI observer boundary, not legacy bot startup.

## Stage F21 — real member combat state and hostile template identity (passed)

`PartyMemberSnapshot` now copies shapeshift form, current generic/channelled/autorepeat spell ID, Core spell state, current spell type, Unit target GUID, orientation and position. `HostileSnapshot` copies Creature template entry, rank and world-boss flag. These remain value-only fields; no live Unit, Creature or Spell pointer is retained in the snapshot.

The real five-Player Group fixture verifies the initial Cat Form value, then captures a real pending Core Lesser Heal and compares spell ID/state/type/target GUID with the live Spell. It also compares hostile entry/rank/world-boss identity with the two live Core Creature templates and checks position/orientation. The test copies the pending-cast snapshot through a separate PartyCoordinator so it cannot replace the snapshot epoch used by F9's heal-assist estimate. The formatter emits all new facts in the existing 1,600-character bounded `party_snapshot` payload.

Trusted push CI [#44620034025](https://github.com/tyrael9/core/actions/runs/44620034025), commit `2a901df92ef060823917e11da88b145921c0cd76`, passed the full Linux ARM64 / Vanilla 5875 runtime. The log contained `form=1`, pending `cast=2050:1:1:<target-guid>`, member positions, and hostile `entry=29,rank=0,boss=0`; F8/F9/F12 threat and death recovery, F19/F20 and final `Runtime PASS` also passed.

## Stage F22 — per-hit Player damage health deltas (passed)

Core `Unit::DealDamage` now notifies the victim's `PlayerAI` after a real Player health decrease. The callback carries attacker GUID, actual health delta, health before/after, Spell ID (zero for non-spell damage) and damage type. `PartyBotAI` invalidates its decision cache and emits a bounded `damage_taken` detail record only when the bot is attached to an active matching encounter coordinator. Non-PlayerAI group members continue to use the F14 heartbeat lifecycle sampling.

The fixture's real hostile Creature deals lethal direct damage to a PartyBotAI-controlled tank. The expected event reports attacker GUID `17379390962509588093`, damage `1717`, health `1717 → 0`, spell `0`, damage type `0`; the existing death/resurrection callbacks still fire exactly once. Because `Kill` emits the death callback before `Unit::DealDamage` emits the final damage delta, the death event may have the earlier sequence number; the damage event still records the actual final health state.

F22 consumes the shared encounter detail budget. The F13 overflow fixture now uses a fresh isolated coordinator so the damage event cannot shift the exact 1,024-detail admission/overflow boundary. Trusted push CI [#44622617708](https://github.com/tyrael9/core/actions/runs/44622617708), commit `a50c718ad0d12360cb9221588788ed9e73aa6dc5`, passed the complete Linux ARM64 / Vanilla 5875 runtime, including F19-F21, F8/F9/F12 and final Runtime PASS.

## Stage F23 — prioritized bounded Trigger trace sample (passed)

The real Shadow Trigger observation fixture now includes one active healer Trigger producing a candidate, one active Trigger with no candidates, two inactive role Triggers, and three interval-limited Triggers evaluated twice to produce cadence-skipped observations. The production selector must retain the most actionable four: healing_triage, active-empty, tank_target and dps_target. The summary must report `total=7 evaluated=4 active=2 inactive=2 cadence_skipped=3 omitted=0 detail_limit=4 detail_omitted=3`, explicitly separating Engine observation-cap truncation from the four-row logging cap.

Trusted push CI [#44628997647](https://github.com/tyrael9/core/actions/runs/44628997647), head `c0197bfe4b211ced03837e855e19fa80368149eb`, passed the pure suite, full Linux ARM64 / Vanilla 5875 build and fixture-backed runtime. The log contained the exact summary and row order, the dedicated F23 PASS marker, and the complete simulator Runtime PASS. F23 is complete.

## Stage F24 — selected-first bounded candidate detail (passed)

The Player-backed Engine heal fixture now registers one valid `core_player_heal` action plus four candidates whose action names are intentionally unregistered. The full report therefore contains five rows while only the real heal is selected. After `ExecuteSelected` changes the winner's status to `Executed`, the formatter must still retain that candidate first by consulting the report's authoritative `selectedIndices`, not by looking for a mutable `Selected` status. The remaining two detail slots use descending finite final priority with stable original-order ties; the two unlogged alternatives are counted explicitly.

Acceptance requires `candidate_detail_limit=3`, `candidate_detail_omitted=2`, exactly three formatted candidate records, the executed `core_player_heal` row as the first candidate record, and the complete decision summary `candidates=5 selected=1 executed=1 execution_failed=0 missing_action=4`. This is a bounded diagnostic sample, not a replacement for the complete in-memory DecisionReport or a claim that omitted candidates were not evaluated.

Trusted push CI [#44630978690](https://github.com/tyrael9/core/actions/runs/44630978690), commit `ee47cf65fe8153f6eb079c880a275cc90321642a`, passed the pure suite, read-only collector, full Linux ARM64 / Vanilla 5875 build, 1.21 GB extracted-data fixture download and complete simulator runtime. The log contains the exact summary, three candidate rows, the dedicated F24 PASS marker and final Runtime PASS.


## Stage F29 — real PartyBotAI NewEngine authority isolation (passed)

The five-Player Core fixture now temporarily installs a separate `PartyBotAI` instance on the real tank Player, sets a per-instance simulator authority override to NewEngine, and calls the production `PartyBotAI::UpdateAI` entry point. The global simulator configuration remains Shadow-enabled so the surrounding F17/F27 scenarios retain their existing behavior. The fixture requires one NewEngine tick and one `ExecuteDecisionCycle`, zero candidates, no Shadow probe strategies, zero entries into the Legacy policy branch, zero Legacy combat/out-of-combat dispatches, and a live coordinator matching the fixture map/instance. The previous PlayerAI is restored before the fixture performs its normal teardown.

Trusted Push CI [#44673953340](https://github.com/tyrael9/core/actions/runs/44673953340), head `18b17cc7bd6a2aecebe51409b832e0f31104546e`, passed full Linux ARM64 server/realm compilation, pure Engine tests, report collector tests, simulator harness syntax and the real Vanilla 5875 fixture. The runtime log reported `newEngineTicks=1 legacyEntries=0 legacyDispatches=0 decisionCycles=1 candidates=0 shadowPoliciesRegistered=0 coordinator=1`, emitted the dedicated F29 PASS marker and reached final `Runtime PASS`. PR CI [#44673960390](https://github.com/tyrael9/core/actions/runs/44673960390) passed the build/test path. This proves authority isolation and deliberate no-op behavior; it does not claim production class/role adapters or gameplay readiness. Simulator artifact: [partybot-simulator-18b17cc](https://github.com/tyrael9/core/actions/runs/44673953340/artifacts/14601312322).


## Stage F33 — PendingActionQueue starvation resistance (passed)

The pure Engine suite verifies priority ordering just before the fairness boundary (2,999 ms), age promotion at exactly 3,000 ms, oldest-first ordering among promoted actions despite different priorities, and behavior across uint32 millisecond wrap. The Engine-level fixture queues a low-priority same-channel action first and a much higher-priority action at age 2,999 ms; at 3,000 ms the older action is selected and executed, while the newer action is requeued without extending its original TTL and executes on the following tick. The post-revalidation sort uses the same comparator and current revalidated priority, so dynamic multiplier changes remain effective for entries that have not been age-promoted.

Push CI [#44680955006](https://github.com/tyrael9/core/actions/runs/44680955006), head 5ae65fd4167779a9d98f0c7ccdc34c0aab024e69, passed pure tests, ARM64 server/realm compilation, simulator harness syntax and the complete trusted Vanilla 5875 runtime. The run also passed the F32 terminal-listener shell gate and final Runtime PASS. PR CI [#44680961189](https://github.com/tyrael9/core/actions/runs/44680961189) passed the pure/build path.

F33 affects only the Engine-owned pending queue. It does not change Legacy or Shadow scheduling/execution behavior.


## Stage F34 — Core-terminal-gated action continuation (passed)

The real Engine-selected Player Lesser Heal action registers a core_spell_terminal_followup before invoking Core CastSpell. The continuation stores the root action ID, encounter, target and spell identity plus a bounded TTL and owner group/map/instance/bot scope. The root Spell reaches Spell::finish; only its matching successful terminal event moves the follow-up to the Engine PendingActionQueue. The fixture then calls the next pending dispatch and requires one selected/executed child, with no rejected or stale entries. A failed/interrupted or mismatched event cannot unlock the child, and the queue still revalidates all normal action and threat conditions at dispatch time.

The simulator healer helper enables this branch only for the F34 fixture; older Player follow/cast, range/LOS and movement-interrupt fixtures continue to use the original path. The fixture now uses WorldTimer's monotonic clock for snapshot capture, encounter start and Engine context so the Core Spell terminal timestamp and continuation TTL share a clock domain.

Trusted Push CI [#44689339405](https://github.com/tyrael9/core/actions/runs/44689339405), head e3be7ef90743b06953ce5caba23ea59de6280c30, passed pure Engine tests, full Linux ARM64 server/realm build and the complete Vanilla 5875 simulator. The log reported continuationResult=0 coreTerminal=1 continuationWaiters=0 pendingBeforeDispatch=1 dispatchSelected=1 dispatchExecuted=1 dispatchRejected=0 dispatchStale=0 continuationExecuted=1 continuationEnqueued=1 continuationDispatched=1, emitted the dedicated F34 marker, passed the F32 terminal-listener marker and reached final Runtime PASS. PR CI [#44689346106](https://github.com/tyrael9/core/actions/runs/44689346106) passed the pure/build validation.

F34 verifies generic terminal-gated continuation mechanics only; it does not claim class/role rotations or NewEngine gameplay readiness.


## F44 — real five-Player DPS assist handoff (trusted-runtime validated)

A dedicated Core fixture creates a five-Player Group, assigns a Main Tank via the Group API, and installs real PartyBotAI role providers for the DPS actor and healer. The policy consumes copies of PartySnapshotBuilder output rather than hand-constructing the group roster or the primary assist targets. It checks Main Tank victim, healer-peel victim, role IDs, and all five live Group members. The crowd-control veto remains a clearly scoped test-only value overlay because PartySnapshotBuilder does not currently derive that flag from live aura state.

The fixture runs the two-stage select-then-attack sequence, requires each successful action to invalidate the shared PartyCoordinator cache, then changes the Main Tank's target while the DPS bot is still attacking the old target. It proves the cached old view remains observable until explicitly invalidated, the rebuilt snapshot carries the new Main Tank victim and old DPS victim, and the DPS bot selects then attacks the new Main Tank target. The trusted Push workflow is gated on the exact PASS marker plus complete Group/session/actor cleanup. External non-Engine Player target changes still depend on an explicit invalidation call or the production 250ms snapshot freshness bound; this fixture does not claim a Core-wide player target-change callback.

F44 trusted-run closure evidence: the exact gate marker was present in trusted Push #45074121261, followed by the final simulator Runtime PASS. The diagnostic recorded every group, role, selection, cache invalidation, Main Tank retarget, new-target attack and cleanup condition as successful. Matching PR #45074126327 passed the full Linux ARM64 build and harness checks (runtime secrets are intentionally not exposed to the PR job). Artifact: [partybot-simulator-f50c79e](https://github.com/tyrael9/core/actions/runs/45074121261/artifacts/14774942008).


## F45 — count-based item-use mutation fixtures (trusted-runtime validated)

F45 extends F42's charge-focused Core item-use baseline without changing its closure status. A real stackable item 118 / spell 439 cast from a two-item stack must heal, leave the same stack at count one, and emit exactly one CountChanged / BeforeEffects record with Item GUID and 2→1. This is the Core-observed delayed phase: the Player potion heal is subject to spell-effect batching, and TakeCastItem classifies the count mutation before the batched effect resolves. A separate real Player casts from a three-item stack while the item itself is also a two-count spell reagent; Core should consume all three in TakeReagents, clear the CastItem pointer, and emit a single GUID-less ReagentConsumed / BeforeEffects record 3→0, with no duplicate TakeCastItem event. The test restores the shared SpellEntry reagent arrays and verifies full Player/session cleanup. Pure tracker tests cover both event forms and GUID validation. Trusted CI evidence is pending.


Trusted Push [#45076438039](https://github.com/tyrael9/core/actions/runs/45076438039) emitted the exact F45 PASS marker, reported all stack/reagent/cleanup diagnostic flags successful, and reached final Runtime PASS. Matching PR ARM64 build [#45076443461](https://github.com/tyrael9/core/actions/runs/45076443461) passed. Artifact [partybot-simulator-945ad2f](https://github.com/tyrael9/core/actions/runs/45076438039/artifacts/14775915604). F45 is closed; no production item-use action or NewEngine item strategy was registered.

## F48 — real Core item-backed self-utility execution

Trusted push [#45097019380](https://github.com/tyrael9/core/actions/runs/45097019380) verified the real Vanilla Elixir of Minor Agility (item 2457 / spell 2374) via `Player::CastItemUseSpell`: Core `CanUseItem` and initial readiness passed; the caster-only Lesser Agility aura increased actual Player agility 40→44; one ItemUse child succeeded; a separate CountChanged event recorded the same Item GUID and stack 2→1. Clearing GCD did not clear the item cooldown: the immediate retry ended in one failed child with no mutation or additional effect. All roots and Player/session/AI resources were cleaned up and the complete simulator reached final `Runtime PASS`. Matching PR build [#45097024271](https://github.com/tyrael9/core/actions/runs/45097024271) passed.

## F49 — simulator-only Engine-selected item-use action (runtime validation pending)

The Engine candidate carries only value data (Item GUID, entry, encoded inventory position, ON_USE slot). The simulator action resolves the current inventory object at evaluation and repeats exact identity, owner, usability, complete fan-out, combat/cast and cooldown validation in the final CoreAction preflight. Only the strict F47 item-backed self-aura path receives a NoThreat estimate. The fixture tests selection-time-to-dispatch item removal, then a fresh Engine-selected Core item use with action-ID correlation into ItemUseTerminal, actual aura/stat and CountChanged effects, and cooldown rejection before a repeat can be dispatched. It remains an isolated simulator adapter and does not authorize production registration.


## F54d — hostile Creature damage between two real Lesser Heal arrivals (trusted-runtime validated 2026-11-24)

The F54d hostile interleaving fixture uses real Core Players, a real hostile Creature and two hostile references on the healed Player. It captures two ordinary non-triggered Lesser Heal casts and applies a real hostile `Creature::DealDamage` event between the two successful Spell arrivals. The disposable database configures the Lesser Heal flat `spell_threat` row to zero for this case, isolating the ordinary healing-assist path.

Trusted push [#45561037244](https://github.com/tyrael9/core/actions/runs/45561037244) emitted: `captured=1 firstCast=1 firstHeal=58 hostileDamage=30 secondCast=1 secondHeal=51 healRefs=2 flatThreatZero=1 healthMatches=1 threatMatches=1 actualThreat=27.25/27.25 expectedThreat=27.25/27.25 observedHealth=937 projectedHealth=937 projectedEffective=109 projectedDamage=30 projectedOverheal=0`. The per-hostile value matches `(58 + 51) * 0.5 / 2`; the actual Core health after the complete ordered sequence matched the pure projection exactly. The fixture restored temporary database state and the aggregate simulator reached final `Runtime PASS`. Artifact: [partybot-simulator-3a43fca0](https://github.com/tyrael9/core/actions/runs/45561037244/artifacts/14998456148).

This validates only the tested ordered arrival sequence and assist-threat recipients. It does not prove all possible caster/recipient proc auras, SpellScript/AuraScript callbacks, `SPELL_AURA_ADD_TARGET_TRIGGER` child casts, nested children or complete action-level threat closure. Those remain F54e work; the production Priest healing action and strategy remain disabled.


### Historical F54f development notes (superseded by the trusted PASS above)

The earlier entries below record the fixture's intermediate lifecycle, delayed-proc and shell-gate failures. They are historical debugging notes only. The final corrected runner was validated by trusted push #45716916204 and reached the simulator's final `Runtime PASS`; do not interpret the earlier “pending” wording in those notes as current status.

## Runner gate note — F22 damage_taken marker (2026-11-25)

The trusted runtime log showed the actual lethal Player event (`damage_taken`, nonzero attacker and damage, health transition 1717→0, spell 0, damage type 0), and GDB reported normal process exit. The shell gate had incorrectly required a fixture-emitted PASS sentence before checking that same structured event; the fixture emits the event but not that sentence. The runner now checks for exactly one matching structured event first, then prints the PASS sentence itself. The count and field constraints remain strict; only the redundant impossible marker prerequisite was removed. A fresh trusted run is required to validate the revised gate.


## Player alive-state observer marker correction (2026-11-25)

The latest log audit found three shell-gated PASS sentences absent from the fixture output even though the corresponding assertions already existed and contributed to the final F10 acceptance conjunction: death/CORPSE callback filtering, one resurrection observer transition, and PartyBotAI encounter-correlated death/resurrection records. Commit `6519359` adds each PASS sentence conditionally under its existing assertion. This is a fixture observability correction only; it does not bypass or weaken any assertion. Trusted runtime validation is pending.


## F54f runner metric-type correction — resolved

Trusted run [#45716916204](https://github.com/tyrael9/core/actions/runs/45716916204) executed the corrected `run-ci.sh` on commit `35224fc`, validated numeric child-heal accounting for caster and recipient sides, passed all simulator gates, emitted final `Runtime PASS`, completed Group/session cleanup and exited normally under GDB. The current branch head also has a passing PR build [#45716989280](https://github.com/tyrael9/core/actions/runs/45716989280).


## Historical F59a fixture note (superseded by the trusted-runtime validation below)

The F59a simulator extends the five-Player Group DPS assist fixture with a distinct Tank-role off-tank while preserving the assigned human Main Tank. It creates one hostile whose live Core victim is the human Main Tank and a separate hostile attacking the healer. The healer applies real damage to seed competing ThreatManager threat. The complete Group snapshot must include both hostiles, the Tank role, Main Tank assignment and the actual hostile victim GUID. TankThreatTrigger must skip the human Main Tank's target, choose the healer-peel hostile, execute SelectHostileTargetAction and AttackTargetAction against fresh snapshots, then a real Core Unit::DealDamage from the bot must increase its threat above the healer's and make it Core's hostile target. The fixture restores borrowed PlayerAI pointers, combat state, Group membership and all temporary actors.

The first trusted attempt [#47218829057](https://github.com/tyrael9/core/actions/runs/47218829057) failed the new fixture because it set the human Player's outgoing target instead of making the hostile Creature attack the human. Commit [4a1687e](https://github.com/tyrael9/core/commit/4a1687e1a15bd9ec866e860c70461ac5d7870ff5) corrects the fixture direction with the hostile Creature AI's AttackStart(mainTank), adds a live victim precondition, and separates dpsGroupSnapshot from tankThreatAcquisition in the stage matrix so one result cannot mask the other. PR-safe [#47230974372](https://github.com/tyrael9/core/actions/runs/47230974372) passed build and harness syntax; its secret-backed runtime was skipped by design. At the time of this earlier historical note, trusted push [#47230963674](https://github.com/tyrael9/core/actions/runs/47230963674) was still running; it later passed, as recorded in the validated F59a section below.

This fixture is a scoped threat-acquisition proof only. Controlled damage is applied through Core Unit::DealDamage; it does not validate a full class rotation or timed auto-attack loop. Aggro-loss recovery, class-specific Taunt/Growl, defensive actions, multiple-add arbitration, live CC collection, production registration and in-game play remain open.


## F59a — Tank-role threat acquisition (trusted Core runtime validated)

The five-Player fixture installs a Tank-role bot as an off-tank while retaining a separate human Group Main Tank. The Main Tank target remains protected. The bot selects a hostile attacking the healer, then executes the existing Core target/attack actions against fresh PartySnapshot generations. Real Unit::DealDamage establishes 140 Tank threat against 60 healer threat. Trusted push [#47230963674](https://github.com/tyrael9/core/actions/runs/47230963674) reported tankDamage=140, tankThreatBefore=0.0, tankThreatAfter=140.0, healerThreat=60.0, threatIncreased=1, aggroEstablished=1 and cleanup=1, an all-one Test-map stage matrix, GDB/wrapper exit 0, and aggregate Runtime PASS. Artifact [#15787327304](https://github.com/tyrael9/core/actions/runs/47230963674/artifacts/15787327304). PR-safe [#47230974372](https://github.com/tyrael9/core/actions/runs/47230974372) passed the public build/test/syntax pipeline. This validates bounded normal threat acquisition only, not Taunt, defenses, sustained tanking or a production action.

## F59b — Tank normal-threat aggro recovery (trusted Core runtime validated)

TankAggroRecoveryTrigger and pure regressions distinguish recovery from acquisition: the Tank must already hold a unique, online, accessible and finite nonzero threat row; the live hostile must currently attack a same-shard non-Tank party member; current Main Tank victims, CC-protected rows, stale/incomplete snapshots and malformed threat references are rejected. The policy uses the shared ThreatBudget projection and Core's strict 110% melee / 130% ranged challenger threshold. At equality Core has not yet crossed its strict > boundary; above the threshold, no redundant recovery attack is proposed while Core target selection catches up.

The fixture first establishes F59a threat, then adds real healer damage until Core's SelectHostileTarget switches the hostile's actual victim from Tank to healer. It stops the Tank's outgoing attack, restores the explicit selected-target GUID, rebuilds the immutable Group snapshot and evaluates the recovery trigger. The existing AttackTargetAction re-engages; a subsequent real Tank damage event crosses the ranged 130% threshold and Core SelectHostileTarget switches actual Creature GetVictim back to the Tank. On HEAD [36cc02b](https://github.com/tyrael9/core/commit/36cc02b0923734bbaf68e15c7f5698838eef1b9d), the runtime reported `tankThreatBefore=140`, `tankThreatAfter=360`, `healerThreat=260`, `threshold=338`, `victimRestored=1`, `cleanup=1` and `tankAggroRecovery=1`; all other Test-map stages were 1, GDB/wrapper exited 0, and the simulator top-level result passed. The shell runner then rejected the run because the PASS text printed `hreat` instead of `threat`: unescaped `%` characters in the `sLog.Out` printf format consumed characters. Commit [0598144](https://github.com/tyrael9/core/commit/05981449345d93a19a9460fb5c08938036bb0111) doubles the percent signs, and [1a64d88](https://github.com/tyrael9/core/commit/1a64d881db60db99fc56ce8e7e899c5063f8bd9d) prints the observed line on future mismatches without weakening the gate. The corrected code/test head [44475b9](https://github.com/tyrael9/core/commit/44475b9e897c10a39834a6416bca0e982bf5d03f) passed PR-safe [#47249087320](https://github.com/tyrael9/core/actions/runs/47249087320) and trusted push [#47249078890](https://github.com/tyrael9/core/actions/runs/47249078890). The trusted simulator reported `lossObserved=1`, `snapshotValid=1`, `candidateSelected=1`, `attackExecuted=1`, Tank threat `140→360`, healer threat `260`, ranged threshold `338`, `threatIncreased=1`, `victimRestored=1` and `cleanup=1`. Its Test-map matrix was all ones, the GDB inferior and wrapper both exited 0, and the runner reached aggregate Runtime PASS. Artifact [#15797741128](https://github.com/tyrael9/core/actions/runs/47249078890/artifacts/15797741128). The corrected printf marker and diagnostic gate are therefore validated on the corrected code head. The new pure regression also covers a mixed hostile list and duplicate hostile identity, but that is not a Core-backed multiple-add proof.

This is an accepted single-hostile / controlled direct-damage normal-threat recovery proof. It does not implement Taunt/Growl, a sustained auto-attack scheduler, defensive cooldown use, Core-backed multiple-add arbitration, live CC collection or production registration.

**Two-hostile follow-on (trusted Core runtime validated):** [4c3e255f](https://github.com/tyrael9/core/commit/4c3e255f4b4c4703180778939a3a2d292b77f162) adds a second live hostile attacking a separate RangedDamage party member. The fixture checks snapshot closure, 320/260 acquisition and 400/340 recovery priority, and requires the secondary hostile's actual Core victim to remain the DPS while the Tank reacquires the healer add. The initial trusted run [#47250973186](https://github.com/tyrael9/core/actions/runs/47250973186) failed because early second-add seeding contaminated the earlier F44 DPS handoff snapshot; [822efe3](https://github.com/tyrael9/core/commit/822efe388308dbbab634195f4713530a28675c02) moved the seed after that handoff. Corrected trusted [#47256570775](https://github.com/tyrael9/core/actions/runs/47256570775) and PR-safe [#47256578707](https://github.com/tyrael9/core/actions/runs/47256578707) passed. The simulator reported F44 handoff success, F59a `0→140` Tank threat against healer `60`, F59b Tank threat `140→360` against healer `260` with ranged threshold `338`, second-add candidate/preservation during both phases, an all-one Test-map matrix, GDB/wrapper exit 0 and final `passed=1 exitCode=0`. Artifact [#15805821473](https://github.com/tyrael9/core/actions/runs/47256570775/artifacts/15805821473). This proves only one bounded two-hostile priority/victim-isolation case, not explicit add ownership/split policy, broader multiple-add arbitration, Taunt/Growl, sustained attack scheduling, defenses, live CC collection or production registration.

## F59c — Tank acquisition ambiguous-identity guard (pure Engine regression)

Commit [15097ad](https://github.com/tyrael9/core/commit/15097adec852268c78098d8c2db4285ae4413ece) makes `TankThreatTrigger` reject duplicate hostile GUID rows and refuses to resolve a hostile victim or fallback threat owner through duplicated Group member GUIDs. `TestTankThreatPolicyComposition` verifies both ambiguous-identity cases produce no candidate. Trusted [#47281589047](https://github.com/tyrael9/core/actions/runs/47281589047) and PR-safe [#47281597712](https://github.com/tyrael9/core/actions/runs/47281597712) passed; the trusted run also re-ran the full existing Core simulator through final Runtime PASS (artifact [#15816214072](https://github.com/tyrael9/core/actions/runs/47281589047/artifacts/15816214072)). The duplicate-identity negative cases themselves are pure Engine assertions, not a separate Core-backed malformed snapshot fixture.


## F56s — two independent ScriptEffect roots with overlapping exact-recipient hostile-reference sets (aggregate Trusted runtime accepted)

F56s runs two distinct real Flash of Light 19750 roots sequentially in one Core-backed fixture. Root A heals `target`, whose exact hostile-reference set is `{hostile0, hostile1}`; Root B heals `decoyTarget`, whose exact set is `{hostile0, hostile2}`. `hostile0` is shared across both recipients, while `hostile1` and `hostile2` are recipient-specific. The simulator snapshots each hostile's healer-threat row after Root A and again after Root B, requiring Root A to credit only the target's two-reference share, Root B to credit only the decoy's two-reference share, and the shared hostile's total to equal the sum of those two root-local shares. Both recipients must actually heal only under their own root; all four recipient-side ThreatManager rows and both reference sets must remain unchanged; both child callback chains must complete independently and ScriptMgr/actors must be restored.

Implementation [09ab5a6](https://github.com/tyrael9/core/commit/09ab5a6add6f5e6ce7c180add778652618634123) passed Trusted [#49090502428](https://github.com/tyrael9/core/actions/runs/49090502428), including the full Linux ARM64 / Vanilla 5875 build, pure Engine tests, report collector, harness/fixture-secret preflight, Core-backed simulator and aggregate Runtime PASS. F56s measured two independent real Flash of Light roots: Root A healed 75 HP and credited 18.750/18.750/0.000; Root B healed 77 HP and credited 19.250/0.000/19.250. The shared hostile total was exactly 38.000, equal to the two root-local shares; both recipient-side ThreatManager rows remained unchanged, both callback chains completed, both hostile-reference sets stayed exact, and ScriptMgr/actor cleanup passed. The dynamic runner emitted F56s PASS and the top-level simulator reported passed=1 exitCode=0. Artifact [#16665409637](https://github.com/tyrael9/core/actions/runs/49090502428/artifacts/16665409637). PR-safe [#49090595493](https://github.com/tyrael9/core/actions/runs/49090595493) passed public validation and skipped the secret-backed runtime by policy.

**Boundary:** one named two-root ScriptEffect overlap topology only. F56s does not establish arbitrary proc graphs, general threat recomputation safety, positive timed-cast admission or production Priest/Paladin healing. Unknown graphs remain fail-closed; preserve the m_timer > 0 veto and keep healer actions unregistered.


## F56t — a failed child root followed by an independent successful root (aggregate Trusted runtime accepted)

F56t extends the F56o post-CheckCast target-death race across a subsequent independent Flash of Light root in the same Core-backed fixture. The first 19750-to-19993 child invalidates its exact recipient after CheckCast acceptance and must produce no Heal or healer-threat delta. A second root then heals the still-live recipient with hostile references {hostile0, hostile1}, while the first recipient's unique hostile hostile2 receives no healer threat. The test checks the complete second-child callback chain, exact recipient reference identity, per-hostile Core heal-assist parity, unchanged recipient-side threat rows, ScriptMgr restoration and actor cleanup.

Implementation [0b2b3c6](https://github.com/tyrael9/core/commit/0b2b3c6b8bce9972cd24c92c214d22f6b0f56fed) passed Trusted push [#49096079568](https://github.com/tyrael9/core/actions/runs/49096079568), including full Linux ARM64 / Vanilla 5875 build, pure Engine tests, report collector, simulator harness syntax, fixture-secret preflight, Core-backed simulator and aggregate Runtime wrapper. The fixture measured a post-CheckCast-invalidated first recipient (health 1→0) with no Heal or healer-threat delta, then a second independent root healed the live recipient by 77 HP and credited exactly 19.250/19.250/0.000 to {hostile0, hostile1, hostile2}. Both recipient-side threat rows remained unchanged; complete child callbacks, exact references, ScriptMgr restoration and actor cleanup passed. The log recorded CoreMapLifecycle=1, simulator passed=1 exitCode=0, GDB inferior/wrapper exit 0 and aggregate Runtime PASS. Artifact [#16669176686](https://github.com/tyrael9/core/actions/runs/49096079568/artifacts/16669176686). Matching PR-safe [#49096083512](https://github.com/tyrael9/core/actions/runs/49096083512) passed public build/harness validation; its secret-backed runtime was skipped by policy.

**Boundary:** this is one named failed-target-root followed by independent-successful-root sequence. It does not establish arbitrary ScriptEffect/proc closure, positive timed-cast admission or production Priest/Paladin healing. Keep unknown graphs fail-closed, preserve m_timer > 0 veto and leave all healer strategies unregistered.


## F56u — suppressed child Heal effect followed by independent-root recovery (aggregate Trusted runtime accepted)

F56u exercises an effect-execution failure distinct from recipient death. The first 19750→19993 child passes CheckCast and reaches OnEffectExecute, where the fixture suppresses the Heal effect. The child callback chain completes, but recipient HP, all healer ThreatManager rows and recipient-side threat rows remain unchanged. A fresh child-script state then runs a second independent root against the same live recipient. That root heals the recipient by 72 HP and credits exactly 18.000/18.000/0.000 healer threat to {hostile0, hostile1, hostile2}; recipient-side rows remain unchanged.

Implementation [553235a](https://github.com/tyrael9/core/commit/553235a951c2b7b5ee7e9338b7e4e7a28902bc9c) passed Trusted push [#49097465542](https://github.com/tyrael9/core/actions/runs/49097465542), including Linux ARM64 / Vanilla 5875 build, pure Engine tests, report collector, simulator harness syntax, fixture-secret preflight, Core-backed simulator, dynamic numeric assertions and aggregate Runtime wrapper. The artifact [#16669710563](https://github.com/tyrael9/core/actions/runs/49097465542/artifacts/16669710563) records F56u targetHealth=1/1/73, validRootHealGain=72, suppressed-root threat 0.000/0.000/0.000, successful-root threat 18.000/18.000/0.000, and callback/reference/recipient-row/script-restoration/cleanup gates all equal to 1. CoreMapLifecycle=1, simulator passed=1 exitCode=0, GDB inferior and timeout wrapper exit 0, followed by aggregate Runtime PASS.

**Boundary:** this is one named accepted-child OnEffectExecute suppression followed by independent-root recovery. It does not establish arbitrary ScriptEffect/proc closure, general threat recomputation safety, positive timed-cast admission or production healer permission. Keep unknown graphs fail-closed, preserve the m_timer > 0 veto and leave healer actions unregistered.

## F56v — rejected child CheckCast followed by independent-root recovery (implemented; Trusted validation pending)

F56v complements F56u with the earlier rejection boundary. The first real Flash of Light 19750→19993 child is rejected by Core OnCheckCast. Factory/init/check run exactly once, while accepted-check, Start, OnCast, effect/effect-index-0, OnHit, OnAfterHit and successful-finish callbacks remain zero; the same live recipient stays at 1 HP and all healer threat deltas remain zero. A fresh child-script state then executes a second independent root against that recipient. The second root must complete its full callback chain, produce a positive effective Heal, preserve recipient-side ThreatManager rows and allocate the exact Core heal-assist share across {hostile0, hostile1}, with hostile2 unchanged.

Implementation and the dynamic numeric runner gate are committed in [10040d5](https://github.com/tyrael9/core/commit/10040d5ae122761fdb56a2e2767b95498446fee5). F56v is not accepted until the Trusted Linux ARM64 / Vanilla 5875 build, Core-backed simulator, rejected-root zero-impact assertions, positive-root HP/threat parity and aggregate Runtime wrapper all pass. This remains a named CheckCast-rejection/independent-root recovery proof only; it does not broaden H3 closure or permit production healer registration. Keep unknown graphs fail-closed and preserve the m_timer > 0 veto.
