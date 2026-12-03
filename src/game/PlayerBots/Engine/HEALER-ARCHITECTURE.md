# Cross-class healer architecture

Status: design contract and rollout plan, refreshed 2026-12-01. This document does not claim that Priest healing is production-enabled or that Paladin/Shaman/Druid adapters already exist; the F56e Flash of Light fixture is a Core behavior probe, not a Paladin adapter.

## Decision

Build one shared PartyBotEngine healing pipeline with explicit per-class adapters. Do not create four independent healer engines, and do not treat class-neutral infrastructure as proof that every spell is supported.

Priest remains the first safety vertical slice. Shaman Lesser Healing Wave is the next adapter trial because its six ranks use an ordinary single-target Heal effect that fits the generic profile model. Paladin follows as a separate scripted-heal capability: Holy Light and Flash of Light are not ordinary Heal-effect profiles and require explicit Core script-effect/child-cast auditing before they can enter the shared action path. Druid follows after the direct-heal contract survives another class.

## Verified current state

The branch already contains useful shared infrastructure:

- `PartySnapshot` carries class/role identity, party health and resources, map/instance identity, in-flight spell data, value-only direct-heal spell rows, bounded periodic-heal forecasts and bounded school-absorb forecasts.
- `HealingForecast` models ordered Heal/Damage events and lower/upper outcome bounds. HoT tick values preserve Core random-dither bounds rather than inventing an exact future tick.
- `PartyCoordinator` reservations prevent multiple bots from independently claiming the same uncovered heal deficit.
- `Action::EstimateThreatImpact` defaults to `Unknown`; the threat budget accepts only an epoch-matched complete estimate or explicit `NoThreat`. Unknown/incomplete fan-out remains fail-closed.
- `PlayerAI` exposes generic spell lifecycle/admission hooks, but admission is opt-in and the defaults do not authorize a cast.

These are shared mechanisms, not yet a complete shared healer implementation. Important current Priest-only gates remain:

1. `PartySnapshotBuilder.cpp` collects value-only direct-heal profiles for healer-role Paladin, Shaman, Priest and Druid bots. Rows contain spell ID, positive direct-heal base amount, Core-calculated mana cost, actor-adjusted Core cast time and a strict `supportedSingleTargetDirect` effect-shape flag. This catalog is validated at build/runtime fixture level; its shape flag is not whole-action safety.
2. `HealerPolicy.h` now owns class-neutral uncovered-health accounting, incoming-credit, target triage, Heal-reservation and deterministic direct-heal rank selection. `PriestHealingPolicy.h` preserves Priest-named compatibility wrappers and the explicit Priest class gate.
3. `PriestDirectHealAction.h` and `PartyBotAI::CanCastDirectHeal` remain Priest-only. No Paladin/Shaman/Druid action adapter exists yet; a later adapter must apply its own spell allow-list and class-specific policy.
4. No healing action/strategy is registered in production NewEngine. Default spell-cast admission remains `Unmanaged`; whole-action healing threat remains fail-closed until complete proc/child-effect fan-out and the relevant Core admission shape are proven.

## Non-negotiable safety boundaries

### Spell-shape support is explicit

A class adapter may select only spell profiles whose behavior is explicitly modeled and tested. At minimum the profile must distinguish:

- direct single-target friendly healing;
- self-only healing;
- periodic healing (HoT);
- direct multi-target/group healing;
- jump/chain healing;
- hybrid direct-plus-periodic effects;
- channelled healing;
- triggered/child casts and scripted effects.

Unknown target selectors, scripts, AuraScripts, triggered child graphs, projectiles, effect fan-out or unresolved spell data do not silently degrade to a single-target heal. They are unsupported and must be rejected or remain diagnostic-only.

### F54o is not a universal healing-cast permission

The currently validated deferred-admission path is intentionally narrow: a non-triggered, non-scripted, zero-projectile-speed, instant single-effect Mana heal whose sole resolved recipient is the caster, with no delayed effect. The generic hook names do not make party-target casts, cast-time heals, chained heals, AoE heals or scripted effects safe. Expanding that Core admission shape requires its own fixtures and threat/effect proof.

### F54u is a negative safety proof

F54u validates that a queued spell targeting a Group member who moved to another Map/instance is rejected before authorization, with exactly one Failed terminal and no side effects. It does not validate successful cross-Map healing and does not broaden the admission contract.

### Whole-action threat must be complete

The estimate must enumerate every hostile/actual-recipient pair affected by the root cast and every supported triggered/child/proc effect. It is not enough to estimate only the nominal heal target or only the root spell. If any effect, recipient or threat owner is unknown, the entire action estimate is `Unknown` and the action remains blocked. A zero estimate is allowed only when the adapter can prove `NoThreat` for the complete action.

## Shared pipeline contract

The shared engine owns the lifecycle and party-level math:

1. Build an immutable, value-only party snapshot. Collect supported healer-class direct-heal spell profiles and preserve Core-calculated cost/cast time plus a conservative shape classification. No Core object pointers escape snapshot construction.
2. Compute each member's raw missing health and supported incoming healing/absorb credit. Use only conservative lower bounds for uncertain future healing.
3. Subtract current in-flight heals and active Heal reservations without double-counting the acting bot's own reservation.
4. Produce a triage candidate using generic policy inputs: effective health fraction, uncovered deficit, role priority, and deterministic tie-breaks.
5. Ask the class adapter to choose a spell from the actor's supported spell catalog and current resource budget.
6. Re-resolve live Core actor/target/spell state immediately before cast. Re-check Group membership, Map/instance, alive/online state, range, LOS, cast state, GCD/cooldown and mana cost.
7. Obtain a complete action-level threat envelope and assess all hostile/recipient pairs against current Core threat, reservations and other candidates in the report.
8. Reserve the target deficit with action/encounter correlation, start the Core cast, then reconcile/release reservations on every terminal outcome (success, failure, interruption, actor/target removal or timeout).

Shared code must not contain per-class spell IDs or assume that every healer uses mana, direct heals, one target, or the same ranking policy.

## Survival-first healing priority (accepted design)

The intended healer decision order is survival-first, not threat-first:

1. **Emergency rescue (P0):** treat any party member as an emergency when conservative effective/projected health is at or below the configured critical floor, or a trustworthy time-to-death estimate falls inside the selected heal's landing time plus a configurable rescue lead. This overrides ordinary role preference: a non-tank who will die before the heal lands outranks a tank who is below (but not imminently losing) the tank safety line.
2. **Tank safety (P1):** when no P0 rescue is active, stabilize the Tank/Main Tank if effective health is below the configured tank safety floor, or a complete lower-bound forecast projects it below that floor by heal arrival.
3. **Party stabilization (P2):** heal the remaining members according to normalized effective health, trustworthy remaining survival time and uncovered deficit. A tank preference is only a deterministic tie-break here, not a hard tank-first rule.
4. **Mana efficiency (P3):** choose the least costly spell that still meets the required survival outcome. A cheaper under-heal must not be selected when it allows a preventable death; mana reserve/regen optimization follows survival constraints and is not yet implemented.
5. **Threat handling (P4):** threat is a lower-order tactical concern, not a reason to suppress a known lifesaving heal. A complete, quantified threat envelope may eventually permit an explicit emergency risk override of the ordinary threat budget. **Unknown/incomplete effect, recipient or threat-owner closure remains a hard fail-closed admission blocker** and can never be overridden by a priority label. Live Core validation and impact revalidation remain mandatory.

Thresholds and emergency lead time are explicit policy configuration, not hard-coded universal health percentages. A time-to-death estimate can establish the P0 heal deadline only when the selected spell's heal-arrival time is also explicitly known; an incomplete or missing arrival forecast must not be treated as a zero-millisecond heal. Projected health at arrival is the conservative lower bound before the candidate heal itself lands. Within the same urgency tier, a known shorter time-to-death wins; then lower normalized effective health, Main Tank/Tank tie-breaks, larger uncovered deficit and stable GUID order resolve ties.

### Current implementation boundary

The existing HealerPolicy.h picker still selects by effective-health ratio, with Tank/Main Tank only as an exact-ratio tie-break. F58c current-hostile/source-identity closure, F58d's narrow observed-melee pressure/conditional TTD diagnostic, F58e natural Core melee outcome/armor evidence and F58f spell-direct absorb/resist evidence are trusted-runtime validated. F58d still derives its conditional rate from the separate injected-CleanDamage observation fixture; F58e validates attack-table/mitigation calculation but does not yet feed those samples into the rate estimator. F58f's real Shadow Bolt/Power Word: Shield fixture recorded `damageType=1`, `hpLoss=476`, `absorbed=48`, `spellMitigationKnown=1` and `physicalMitigationKnown=0` in trusted push [#46544491009](https://github.com/tyrael9/core/actions/runs/46544491009). The same run passed the independent F56f natural proc, F56f/Player-heal LOS regression, complete Test-map stage matrix and final Runtime PASS. Spell-direct remains excluded from F58d. DoT, source/regime changes and incoming heal arrival remain unsupported. HealingForecast still projects only explicit caller-supplied Heal/Damage timeline events. F58a remains a separate pure ranking helper; it does not replace the current picker, derive a generally trustworthy forecast, authorize casts or register a healer action. Broader damage mechanics, spell landing forecasts and Core-side impact revalidation remain prerequisites for live integration.

This is an accepted target policy and staged engineering plan, not a claim that all five priorities are already active in game.

## F58a — survival-first target ranking (pure policy)

F58a adds `HealerSurvivalPolicy.h` as an independent deterministic policy primitive. It consumes value-only candidate assessments and caller-supplied emergency/tank safety thresholds. Its ordering is Emergency rescue → Tank safety → Party stability, followed by known TTD, normalized effective health, Tank/Main Tank tie-breaks, uncovered deficit and stable GUID.

The helper requires `healArrivalKnown` before comparing TTD with a rescue deadline. If an arrival forecast is marked complete while its heal-arrival instant is unknown, the candidate is invalid. The projected health-at-arrival field means the conservative lower bound immediately before this candidate's heal effects land; the candidate must never credit its own pending heal to establish its priority.

Pure tests cover emergency non-tank rescue over tank safety, tank safety over routine stabilization, earliest known TTD, normalized health across different max-health pools, incomplete arrival forecast, unknown arrival with known TTD, deterministic ties, duplicate identity and malformed roles/thresholds.

Validation: pure Engine tests passed; PR-safe [#46350698026](https://github.com/tyrael9/core/actions/runs/46350698026) and trusted current-head [#46350692518](https://github.com/tyrael9/core/actions/runs/46350692518) passed. The trusted run's Core-backed simulator reached aggregate `Runtime PASS` and normal GDB exit; that simulator covers the existing Core regression suite, while F58a itself is validated by pure tests and compilation, not a dedicated runtime dispatch.

**Boundary:** this helper does not replace HealerPolicy.h existing effective-health picker, dispatch a spell, relax the hard threat gate or register a healer action. F58b supplies historical HP-loss observations; F58c validates current hostile-source closure; F58d adds a narrow observed-melee pressure/conditional TTD diagnostic; F58e validates natural melee attack-table outcomes and armor response in a separate Core fixture. F58e does not turn F58d into a general future-damage forecast or connect any TTD input to production. Spell-direct damage, DoTs, source/target/mechanism transitions, incoming heal arrival and live Core revalidation remain prerequisites before F58a can influence production.

## F58b — actual damage observation input (trusted runtime validated)

F58b's implementation is [`4b82c71`](https://github.com/tyrael9/core/commit/4b82c71f1fa2af1f9db6244793e66f2386c4de8a). `Unit::DealDamage`'s post-health-change callback writes the true `healthBefore - healthAfter` loss into the active party-shard coordinator. It uses a non-creating registry lookup and observes grouped human Players as well as Bots, without relying on the victim having a `PlayerAI`. The original Bot diagnostic callback remains intact.

The coordinator retains at most 128 records over 8 seconds, isolated by Group/Map/Instance and active encounter. Overflow, invalid deltas and missing attacker identity mark the observation interval incomplete. Queries reject incomplete intervals and return a valid empty list only when that interval was fully observed. Pure tests cover overflow recovery, wrap-safe timestamps, reset boundaries and registry lookup semantics.

Trusted push [#46369907396](https://github.com/tyrael9/core/actions/runs/46369907396) passed the full ARM64 / Vanilla 5875 build and actual Core simulator. In the live fixture, an ordinary grouped Player's AI pointer was set to null before a real hostile Creature `Unit::DealDamage`; the shared coordinator recorded one exact event with `victimNoAI=1`, `coordinator=1`, `encounterActive=1`, `eventWindowComplete=1`, `eventCount=1`, `damageObserved=1`, `healthDamage=100`, and matching before/after health and attacker GUID. The same member passed the F14 health/death/resurrection trace; both F14 and F58b markers were present, the aggregate simulator reached `Runtime PASS` and GDB exited normally. Artifact [#15353544180](https://github.com/tyrael9/core/actions/runs/46369907396). PR-safe [#46369913804](https://github.com/tyrael9/core/actions/runs/46369913804) passed pure tests, build and syntax; private runtime skipped by design.

**Boundary:** F58b remains historical damage capture only. It does not calculate TTD or change production selection.

## F58c — current hostile-source closure (trusted Core runtime validated)

Implementation head [7004021](https://github.com/tyrael9/core/commit/7004021a35a4b2113122135a8af6003098b29a13) completes the dedicated Core fixture for the policy introduced in [04604c4](https://github.com/tyrael9/core/commit/04604c4f5a2fde4fc0d9b99b98828654c245e089). It adds PartySnapshot.hostilesComplete, Group/Map/Instance shard identity to stored ObservedDamageEvent rows, and AssessObservedDamageSourceClosure in HostileDamageSourcePolicy.h. The gate reconciles every live hostile still targeting the target member against fresh, distinct-time observations from that exact shard and current source set; missing samples, incomplete enumeration, stale/foreign data, malformed deltas and source drift return typed rejection reasons and no partial result.

The Core simulator builds a real snapshot after two live hostile Creatures each deal two actual Unit::DealDamage hits to the same Group member. It calls the production snapshot builder, coordinator event-copy API and closure policy. It requires a positive two-source closure and verifies negative IncompleteHostileSet and ForeignObservedSource cases. The runner requires the dedicated F58c PASS marker.

Trusted push [#46459311478](https://github.com/tyrael9/core/actions/runs/46459311478) re-exercised F58c after healer regressions with two new hostile actors and eight observations: two live sources, four samples each, complete enumeration and both fail-closed negatives. GDB exited normally and aggregate Runtime PASS followed. Artifact [#15399296377](https://github.com/tyrael9/core/actions/runs/46459311478/artifacts/15399296377). PR-safe [#46459331804](https://github.com/tyrael9/core/actions/runs/46459331804) passed tests and full ARM64 / Vanilla 5875 build; private runtime skipped by design.

This validates the tested current-source completeness path only. It does not classify every Vanilla damage mechanic, infer a source damage rate, forecast future hits or calculate TTD. Next: separately validate a mitigation-aware rate/TTD estimator and spell landing model. Keep F58a disconnected from production selection, keep unknown effects fail-closed and do not register healer actions.


## F58d — conservative observed melee pressure rate (trusted Core runtime validated)

Head [8b3ac71](https://github.com/tyrael9/core/commit/8b3ac7166b98abe6aa84eada776c549fac51b1db) adds the value-only ObservedDamageRatePolicy. The Unit::DealDamage observer copies physical mitigation, absorb and resist from non-null Core CleanDamage only for ordinary DIRECT_DAMAGE and only when resist evidence is non-negative. The policy requires F58c source closure, rejects spell-direct/DoT/unsupported damage types and missing mitigation detail, evaluates two age bands per current source, takes the larger rate per source and sums current sources. It ignores incoming heals when calculating the conditional health-depletion lower bound.

The trusted fixture runs after F54n/F55f and uses two newly created hostile actors in a fresh coordinator encounter, then restores DPS health and cleans up both actors. Eight real Unit::DealDamage events (four per hostile) pass through the observer. The fixture passes a known CleanDamage value into the real DealDamage call; this exercises evidence capture but is not a natural auto-attack roll/armor simulation.

Trusted push [#46459311478](https://github.com/tyrael9/core/actions/runs/46459311478) passed the full Core runtime. F58d diagnostic: samples=8, source rates=320/320 per second, total=640 per second, current HP=1517, ttdLowerBoundMs=2370, DoT and missing-mitigation rejection both 1, actor create/cleanup both 1. F58c also passed with complete current hostile closure and eight events. F54n's live preflight and two-hostile set were restored (livePreflight=1, uniqueHostiles=2); F55f matched all three real healer-threat deltas at 57.000. GDB exited normally and aggregate Runtime PASS followed. Artifact [#15399296377](https://github.com/tyrael9/core/actions/runs/46459311478/artifacts/15399296377). PR-safe [#46459331804](https://github.com/tyrael9/core/actions/runs/46459331804) passed tests/build/syntax; private runtime skipped by design.

This is a narrow stable-regime melee diagnostic, not a general Vanilla damage forecast and not wired to F58a or production healing. It does not model natural melee hit rolls, arbitrary armor/crit/blocks, spell-direct damage, DoTs, source changes or future healing/absorbs. The next gate is broader Core-measured damage mechanics and regime-transition handling before any TTD deadline can influence target selection.

## F58e — natural melee attack-table and armor evidence (trusted Core runtime validated)

Code commit [1d86795](https://github.com/tyrael9/core/commit/1d867956583e56ddc8a46c30770a12201b5efc9f) adds an isolated fixture that samples `Unit::CalculateMeleeDamage` and the resulting `CalcDamageInfo` through Core. It covers equal-level Creature Normal/Crit/Block outcomes, a higher-level Creature Crushing outcome, Player Glancing against a higher-level Creature, and armor reduction across zero versus 12,000 armor. Landed Creature results are applied through `DealMeleeDamage` and verified by actual target HP loss.

Trusted push [#46503429080](https://github.com/tyrael9/core/actions/runs/46503429080) passed full ARM64 / Vanilla 5875 build and the entire Core simulator. Counts were normal=1559, crit=101, block=97, crushing=301, glancing=817, appliedHits=1757 and hpLoss=88653. Average normal damage in the two armor conditions was 49.58 versus 14.96; average physical mitigation was 34.15. Artifact [#15420415657](https://github.com/tyrael9/core/actions/runs/46503429080/artifacts/15420415657). PR-safe [#46503442691](https://github.com/tyrael9/core/actions/runs/46503442691) passed the available build/test/syntax checks; secret-backed runtime is skipped in PR context.

**Boundary:** this is a controlled natural Core melee-resolution test, not a full timed auto-attack scheduler proof and not a future damage-rate estimator. It does not validate spell-direct, DoT, source/target/mechanism transitions or heal-arrival timing. F58d's conditional TTD remains diagnostic/test-only and is not fed into F58a or the production picker.

## Class adapter contract

Each adapter supplies explicit, independently testable policy for:

- **Eligibility:** supported actor class, healer role, resource model and any class state that gates healing (for example, Druid form).
- **Spell catalog:** ranks actually known by the bot, Core-calculated cost, cast time, range, effect/target shape and a support classification. Store scalar/value data only.
- **Spell selection:** class-specific rank/cost trade-offs and healing style; never assume the highest base amount is always best.
- **Forecast contribution:** the supported healing interval and timing shape of the spell; do not credit unknown scripts or triggers.
- **Threat closure:** every hostile target and threat owner affected by root and child effects, or an explicit Unknown result.
- **Live cast validation:** re-resolve Core spell and target, then verify every supported precondition. Unsupported shapes fail closed.
- **Terminal handling:** consume the shared action/encounter lifecycle and reservation contract without reinterpreting Failed as Interrupted or vice versa.

The adapter returns a value-only candidate/description to the common pipeline; it does not own a separate scheduler, reservation store, snapshot clock or threat-budget implementation.

## Second adapter: Shaman Lesser Healing Wave MVP

Use Shaman Lesser Healing Wave (six known ranks) as the next pure class-adapter trial. The Vanilla 1.12 spell profiles identify these ranks as one friendly-target Heal effect; the rank allow-list is explicit:

- 8004, 8008, 8010, 10469, 10470, 10471;
- use only rows whose snapshot also has `supportedSingleTargetDirect=true`;
- exclude Chain Heal, Healing Wave ranks with unsupported target metadata, totems, proc-triggered spells and all other Shaman healing abilities from this first adapter.

The pure adapter owns only the class/rank allow-list and shared triage/rank-selection composition. It preserves Core-calculated mana cost and cast time. It is not a Core action and cannot dispatch spells. These ranks have nonzero cast time; the current whole-action threat estimator remains instant-only, and F54o's proven admission shape remains self-only. A future action therefore stays blocked until Core cast-time recipient/threat closure and pre-impact admission are separately implemented and trusted-runtime tested.

Acceptance gates:

1. Pure tests cover the Shaman class/role guard, all six known LHW rank IDs, mana affordability, selected rank/base amount/cast time, and rejection of Chain Heal or unrelated direct-heal IDs.
2. Snapshot collection includes the learned ranks only as value data; no Core pointers escape the snapshot.
3. Core-backed tests prove a real accepted cast only after cast-time target/recipient re-resolution, terminal outcomes, mana/GCD/cooldown, complete effect/proc closure and full hostile threat fan-out are modeled.
4. Production registration remains off until all gates pass and a separate review explicitly enables it.

## Paladin scripted-heal follow-on

Holy Light (for example spell 635) and Flash of Light (for example spell 19750) are `SPELL_EFFECT_SCRIPT_EFFECT` carriers in the Vanilla 1.12 spell data, not ordinary `SPELL_EFFECT_HEAL` rows. The pinned Core's `Spell::EffectScriptEffect` contains a Paladin Flash of Light path (spell icon 242) that calculates a dithered amount, applies the Libram of Divinity/Light modifiers and triggers spell 19993 on the recipient. The generic one-target Heal profile must keep rejecting this shape. Holy Light's script-effect/DB script path also requires its own trace from the source spell through the actual child heal before an adapter may claim support.

Paladin remains in scope, but its first implementation must be a separately audited ScriptEffect adapter. Do not whitelist all Paladin ScriptEffect spells, and do not infer action-level threat closure from the nominal heal amount alone.

## Follow-on class slices

- **Shaman:** first implement the bounded Lesser Healing Wave rank family through the ordinary Heal-effect profile. Chain Heal is a separate multi-target/fan-out capability and must model jump order, range, recipient selection and per-hostile threat. Healing Wave ranks need target-mode audit where the profile is not single-target; totems are a separate subsystem.
- **Druid:** Healing Touch is a direct-heal slice; Rejuvenation is periodic; Regrowth is hybrid. Form exit/entry and mana policy are class adapter responsibilities. Tranquility is a later channelled/AoE capability.
- **Shared expansion:** add additional spell shapes only when at least one real class adapter supplies a complete profile and both pure and Core-backed fixtures validate it. Never broaden support by class label alone.

## Rollout sequence

| Milestone | Scope | Exit condition |
|---|---|---|
| H0 (this document) | Record the shared-engine / class-adapter contract and current support limits | Docs agree with current code and trusted evidence |
| H1 | Extract class-neutral missing-health, incoming-credit and reservation helpers without changing Priest decisions | Existing Priest unit/fixture behavior stays identical; generic helper tests pass |
| H2 | Implement a non-production Shaman Lesser Healing Wave profile adapter with an explicit six-rank allow-list | Pure tests prove class/rank filtering, mana and cast-time metadata; no Core dispatch |
| H3 | Extend and validate Core cast-time admission/threat closure for the Shaman direct-heal MVP | **In progress:** F55/F56/F57 retain scoped trusted Core-runtime gates; F55g validates Failed/Interrupted HealReservation and resource outcomes, F55h validates owner-only cleanup on death and source-Map departure, F55j validates cross-owner cleanup when a target Bot leaves its source Map, and F55i remains pure-engine party-wipe cleanup coverage. F58a remains pure-policy-only; F58b grouped-human damage capture, F58c source closure, F58d melee pressure diagnostic, F58e natural melee resolution/armor, F58f direct-spell observation, F58g periodic-damage observation, and F58i/F58m source/target transition proofs have scoped trusted runtime evidence. F58n's separate two-window direct-spell policy passed trusted runtime [#46750327116](https://github.com/tyrael9/core/actions/runs/46750327116) using eight natural Shadow Bolt impacts from two current hostiles. F58o's natural per-source rank-change negative fixture passed trusted runtime [#46754849548](https://github.com/tyrael9/core/actions/runs/46754849548); the policy returned `UnsupportedDamageMechanic` with no partial pressure/TTD output. PR-safe [#46754863142](https://github.com/tyrael9/core/actions/runs/46754863142) passed. Still open: broader periodic/direct mechanic and refresh/overlap closure, confidence calibration, heal-arrival/TTD timing, broader supported heal effect/child closure and live target/threat revalidation, plus HealReservation cleanup for target-invalidation modes beyond F55j's source-Map Map::Remove path, explicit encounter teardown and timeout edges beyond F54b/F55g/F55h/F55j; F55i adds pure party-wipe coverage. No healer action enabled. |
| H4 | Reassess Priest adapter against the common contract; enable neither class by default | Review confirms parity and complete threat closure |
| H5 | Add the separate Paladin Holy Light / Flash of Light ScriptEffect adapter | Core script/child-cast behavior and complete threat effects are audited and trusted-tested |
| H6 | Add Druid direct / HoT / hybrid slices, then separately channel/AoE | Timing, form and multi-target acceptance gates pass |

## H3 progress — F55a–F55j trusted Core gates plus F55i pure reservation regression

F55a extracts Core's exact resolved single Unit-target shape into `DirectHealImpactContract.h` and reuses it from the narrow F54o deferred self-heal gate. Pure tests cover exact GUID, single Unit count, zero GO/Item targets, effect mask, 64-bit zero delay, miss/reflect, and deleted/processed state. F55a does not enable party-target or cast-time healing.

F55b adds a captured impact context to the existing deferred self-heal path: caster/recipient GUID, Group ID, Map ID and Instance ID. At Core impact, after actual target-list resolution but before authorization and effects, Core re-resolves the Players and verifies both remain alive/in World, in the same exact Group and Group membership, and on the same captured Map/Instance. Pure contract tests cover Group/member/GUID/Map/Instance/World/Alive drift and valid zero-valued world Map/Instance IDs.

Trusted PR-safe [#46177348656](https://github.com/tyrael9/core/actions/runs/46177348656) and push [#46177343863](https://github.com/tyrael9/core/actions/runs/46177343863) for commit [`2390efe`](https://github.com/tyrael9/core/commit/2390efe42e8456f2bb329459f0a05354ea0376f4) both passed. The trusted Core simulator exercised both the F54o accepted positive context path and the new F55b live negative path: after a self-targeted SpellEvent was queued, the caster was removed from its real Group while remaining alive/in World on the same Map/Instance. Core emitted the new impact-context rejection for matching caster/recipient GUID and captured Group ID; authorization was skipped, failed terminal fired exactly once, there was no heal/mana/threat/cooldown/GCD effect, the event was reaped and Group/player state restored. Artifact: [#15276392748](https://github.com/tyrael9/core/actions/runs/46177343863/artifacts/15276392748). GDB exited normally and the run reached final `Runtime PASS`.

F55c adds a narrow identity-stability check to that deferred self-heal path. Core captures the exact sorted set of live hostile-reference source GUIDs attached to the recipient when prepare accepts the deferred shape. After rebuilding the impact target list but before pre-impact authorization or deferred effects, Core recollects and validates the same canonical set. Zero/duplicate GUIDs, stale or invalid sources, and any reference add/remove/replace drift veto the cast. The trusted fixture queues the spell before mutation, adds a third live hostile actor's threat reference, preserves Group/Map identity, and requires the Core mismatch branch expectedCount=2 currentCount=3 plus no heal/mana/threat/GCD/cooldown effects, one Failed terminal, event reaping and reference/resource/adapter cleanup. Pure identity-contract tests passed. PR-safe [#2385](https://github.com/tyrael9/core/actions/runs/46184737867) and trusted push [#2384](https://github.com/tyrael9/core/actions/runs/46184732906) both passed; the trusted run reached the exact Core rejection, all negative assertions, final Runtime PASS and normal GDB exit. Artifact: [#15279712331](https://github.com/tyrael9/core/actions/runs/46184732906/artifacts/15279712331).

F55c's identity sub-gate must not be confused with complete dynamic threat closure. F55d now snapshots the exact raw Core threat value for each captured hostile source GUID and rejects an impact when the GUID set is unchanged but any value differs. Pure tests reject same-GUID numeric drift and negative/non-finite values. The real queued instant self-heal fixture mutates one existing reference while preserving both hostile GUIDs and Group/Map/Instance identity. Trusted push [#2396](https://github.com/tyrael9/core/actions/runs/46200921254) reached the dedicated values-changed rejection, skipped authorization/effects, delivered exactly one Failed terminal, reaped the event, restored fixture state, reached final Runtime PASS and exited normally under GDB. Matching PR-safe [#2397](https://github.com/tyrael9/core/actions/runs/46200927420) passed tests/build; its simulator was skipped because private fixture credentials are not exposed to PR runs. Artifact: [#15286251728](https://github.com/tyrael9/core/actions/runs/46200921254/artifacts/15286251728).

F55g's real Core Failed/Interrupted HealReservation fixture is trusted-runtime validated by [#47056826695](https://github.com/tyrael9/core/actions/runs/47056826695). The live Priest casts non-triggered Lesser Heal rank 1 (2050) through Player::CastSpell with an exact action-scoped Heal reservation. Failed-at-impact and explicit Interrupted paths both emitted exactly one matching Core terminal, released the exact reservation, preserved decoy rows, applied no heal, and reaped the SpellEvent. The Failed path retained the prepare-time GCD and left cooldown ready; Interrupted reset the GCD while Mana and cooldown remained unchanged. The actual 1.5-second cast and 30-Mana cost were retained, and SpellEntry::StartRecoveryTime was restored exactly. The same trusted run passed F53b, F52g-C1 through C8, the full Test-map matrix, GDB exit 0 and aggregate Runtime PASS; PR-safe [#47056832939](https://github.com/tyrael9/core/actions/runs/47056832939) passed pure tests/build/syntax. The clock correction anchors SpellCaster::AddGCD to the owning Map clock when available, matching Unit::Update expiry; the fixture's recovery extension and GCD resets are test-only.

F55d validates only same-reference numeric drift on the single self-recipient used by the current instant self-heal path. It does not prove actual successful-heal threat deltas across every target's hostile-reference list, helpful procs, Script/Aura triggers or child casts, or cast-time recipient stability; it does not enable party-target or cast-time healing. PartyBotAI registers a per-bot HealReservationTerminalListener, and OnSpellCastFinished publishes Engine terminal events before diagnostic trace gates.

**F55h — owner cleanup on Core death and source-Map departure.** The simulator extends F52g-C5/C6 with additive same-target Heal reservations owned by the departing Bot and by a second Bot. Trusted push [#47067165024](https://github.com/tyrael9/core/actions/runs/47067165024) required and passed deathRowsSeeded=1, deathOwnerReleased=1, deathOtherPreserved=1, mapLeaveRowsSeeded=1, mapLeaveOwnerReleased=1 and mapLeaveOtherPreserved=1; the full simulator reached Runtime PASS with GDB inferior/wrapper exit 0. Artifact [#15701445128](https://github.com/tyrael9/core/actions/runs/47067165024/artifacts/15701445128). PR-safe [#47067174674](https://github.com/tyrael9/core/actions/runs/47067174674) passed the full ARM64 / Vanilla 5875 build and runner syntax.
**F55i — party-wipe cleanup (pure Engine regression).** The extended `TestEncounterWipeClosesImmediatelyAndClearsReservations` holds two additive Heal rows for one target (35 + 45) across a single-member death, then verifies that a full online-roster wipe clears them and resets the aggregate reserved Heal amount to zero. Pure Engine tests passed in trusted push [#47070111820](https://github.com/tyrael9/core/actions/runs/47070111820) and PR-safe [#47070121288](https://github.com/tyrael9/core/actions/runs/47070121288); PR-safe full ARM64 build and harness syntax passed. This is not a trusted Core-runtime proof.

**F55j — cross-owner target-departure cleanup.** F55j extends the real Core F52g-C7 source-Map target-removal fixture: two Bots own additive Heal rows for the departing Player, while one of those healers also owns a row for a different target. The target Bot shares the same shard coordinator; real Core `Map::Remove` invokes its `PartyBotAI::OnMapLeave`, which now clears reservations by target GUID before clearing rows by owner. Trusted push [#47073447560](https://github.com/tyrael9/core/actions/runs/47073447560) passed targetCoordinatorShared=1, rowsSeeded=1, targetRowsReleased=1 and unrelatedOwnerTargetRowPreserved=1, plus the original F52g-C7 interruption/restoration assertions, GDB inferior/wrapper exit 0 and aggregate Runtime PASS. Artifact [#15704086829](https://github.com/tyrael9/core/actions/runs/47073447560/artifacts/15704086829). PR-safe [#47073462167](https://github.com/tyrael9/core/actions/runs/47073462167) passed the full ARM64 / Vanilla 5875 build and runner syntax.


These are scoped proofs, not full healer completion. F54b covers a real Succeeded HealReservation path; F55g covers the named Failed/Interrupted Lesser Heal resource path; F55h covers owner-only cleanup on Bot death/source-Map departure; F55i covers pure-engine party-wipe cleanup; and F55j covers cross-owner cleanup when a target Bot leaves its source Map. Broader recipient/effect closure and live target/threat revalidation for future positive timed-cast admission remain open; other target-invalidation modes, explicit encounter teardown and timeout cleanup remain open. Shaman LHW remains non-dispatchable; no healer strategy/action is registered. Keep the m_timer > 0 deferred-cast veto and Legacy default unchanged.




## F55d preparation — heal reservation terminal-status matrix (pure tests)

The standalone Engine test TestPriestHealReservationStartRollbackAndTerminalRelease now verifies that the reservation created for a successfully started adapter action is released for all three Core terminal statuses: Succeeded, Failed and Interrupted. Each terminal is correlated by the exact heal type, target, owner, action ID and spell ID; another healer's reservation remains intact, and duplicate terminal delivery is harmless. The separate exact-reservation test continues to cover mismatched action/spell/target/encounter events.

This closes only the pure listener contract. F54b/F55g add scoped real-Core evidence for Succeeded and Failed/Interrupted direct-heal resource outcomes; F55h covers owner death/map-leave cleanup; F55j covers cross-owner reservations targeting a Player leaving its source Map; F55i is the pure party-wipe regression. These cases do not prove every target/encounter/timeout boundary or authorize positive deferred-cast admission. The current m_timer > 0 deferred-spell guard remains, and no healer dispatch is enabled.



## F55d — same-reference threat-value snapshot (trusted runtime validated)

The deferred instant self-heal now captures each live HostileReference as a canonical (hostile GUID, raw Core threat float) pair at prepare and recollects the same pairs after Core rebuilds the impact target list. The GUID-set check remains separate so F55c keeps its exact historical diagnostic. If the GUID set is unchanged but any existing reference's raw value changes, the new impact-value gate rejects before authorization, GCD/cooldown, power, threat/proc or healing effects. Values must be finite and nonnegative; snapshots are sorted by nonzero unique GUID. The comparison is exact because both samples come from the same Core float storage, not independently calculated estimates.

Pure test TestDirectHealThreatRecipientSetIdentity covers a stable GUID set with one changed threat amount, duplicate/zero GUIDs and negative/NaN/infinite values. The real queued-cast fixture changing only an existing HostileReference value is trusted-runtime validated by push [#2396](https://github.com/tyrael9/core/actions/runs/46200921254): dedicated F55d PASS, final Runtime PASS and normal GDB exit. PR-safe [#2397](https://github.com/tyrael9/core/actions/runs/46200927420) passed its build/test path; simulator skipped for missing PR fixture credentials. Artifact: [#15286251728](https://github.com/tyrael9/core/actions/runs/46200921254/artifacts/15286251728). This remains a self-recipient instant-heal snapshot only; it does not prove threat fan-out to all Group members or proc/child/script closure.

## F55e — non-empty stable threat-snapshot positive comparison (trusted runtime validated)

The queued instant self-heal fixture re-reads the same two live HostileReference entries captured at prepare. It constructs canonical source-GUID and (source GUID, raw Core threat float) vectors and checks them against the captured vectors using `IsExactDirectHealThreatRecipientSet` and `IsExactDirectHealThreatRecipientSnapshot`, the value-only comparison helpers used inside Core's protected impact-context predicate. This is a read-only probe; it neither calls that protected method nor authorizes/commits the queued spell. F55d then mutates one existing reference and retains its negative drift assertions.

Trusted push [#2408](https://github.com/tyrael9/core/actions/runs/46210865935) for source commit [274211f](https://github.com/tyrael9/core/commit/274211f55a3d16c09274bbb10a1af5c658d9affc) passed all tests/build/runtime steps. The F55e marker confirmed the non-empty unchanged snapshot was accepted by the comparator; F55d then confirmed same-reference value drift was rejected with no authorization/effects, exactly one Failed terminal, event reaping, exact threat/reference and adapter restoration. The aggregate run reached final `Runtime PASS`; GDB exited normally. Artifact: [#15290126589](https://github.com/tyrael9/core/actions/runs/46210865935/artifacts/15290126589). PR-safe [#2409](https://github.com/tyrael9/core/actions/runs/46210870373) passed tests/build; private-fixture runtime was skipped by design.

The scope remains a non-empty snapshot-comparator positive check for the existing self-recipient instant-heal fixture. It does not prove a committed heal, each successful target's actual threat fan-out/delta, proc/child/script closure, party-target/multi-target support or cast-time admission. No healer action/strategy is production-registered; the `m_timer > 0` deferred-cast veto remains.

## Latest H3 status — 2026-12-01

H1/H2 remain complete only at pure policy/profile scope. F55/F56/F57 evidence remains deliberately narrow: the existing trusted fixtures prove named Core cast, proc, child-heal, threat and negative deferred-cast behaviors, not universal script/effect closure or a production healer.

F58a is a separate survival-first ranker with pure ordering/invalid-input tests; it is not connected to the runtime picker. The accepted ordering remains Emergency rescue → Tank safety → Party stabilization → mana efficiency → threat handling. Unknown/incomplete effect, recipient or threat-owner closure is still a hard admission blocker; priority does not override missing safety evidence.

F58b records real post-mitigation HP loss for grouped human Players as well as Bots, independently of PlayerAI, and passed trusted Core runtime. F58c stamps observations with Group/Map/Instance identity, requires complete current hostile enumeration and reconciles the target-facing hostile set against fresh source-attributed events. F58d adds a narrow observed-melee pressure rate and conditional TTD lower bound; this remains a stable-regime melee-only diagnostic. F58e separately validates natural Core melee outcomes and armor response. F58f validates one real spell-direct Shadow Bolt absorb/resist path. **F58g is trusted-runtime validated** in [#46585479160](https://github.com/tyrael9/core/actions/runs/46585479160): two natural SW:P rank-8 ticks (spell 10894), exact caster/target/shard and live Aura tick/timer reconciliation, 236 actual HP loss, 48 periodic absorb, plus F58f/F58g Weakened Soul cleanup restoration and aggregate Runtime PASS. This is one bounded non-scripted periodic-damage spell proof, not general DoT closure and not an input to F58d. F58h then adds a 2,000ms newest-sample freshness fence to the F58d melee-rate policy; code [66f6c22](https://github.com/tyrael9/core/commit/66f6c22ba2d030e7dff34db1df03706343188a9) and pure regressions [6725f93](https://github.com/tyrael9/core/commit/6725f9303aada387ed00aa86d535efa4636bd9ae) passed trusted CI [#46589252796](https://github.com/tyrael9/core/actions/runs/46589252796) and PR-safe CI [#46589258379](https://github.com/tyrael9/core/actions/runs/46589258379). F58i adds encounter-wide history and rejects current hostile target switches in pure source-closure/rate policies. Its live Core switch-away/return fixture passed trusted push [#46601366907](https://github.com/tyrael9/core/actions/runs/46601366907) and PR-safe [#46601373214](https://github.com/tyrael9/core/actions/runs/46601373214); all nine transition/history/rejection flags were 1, GDB and wrapper exited 0, and aggregate Runtime PASS succeeded. F58j's real same-source melee-to-Shadow-Bolt fixture passed trusted Core runtime [#46604626595](https://github.com/tyrael9/core/actions/runs/46604626595), with `castAccepted=1 hpLoss=16 sameSourceMeleeSamples=4 eventHistoryComplete=1 directSpellEvent=1 sourceClosureComplete=1 mixedMechanismRejected=1`; source closure remained complete while the melee-rate policy rejected the mixed window. PR-safe validation [#46604634921](https://github.com/tyrael9/core/actions/runs/46604634921) also passed.

F58k adds a per-source adjacent-window rate stability fence to the diagnostic melee policy. Its default previous/recent ratio cap is 3:1; a source that exceeds its own limit returns `UnstableSourceRate` even when other sources remain stable. Pure tests exercise this isolated-source rejection and invalid configuration. Trusted push [#46608893818](https://github.com/tyrael9/core/actions/runs/46608893818) and PR-safe [#46608901968](https://github.com/tyrael9/core/actions/runs/46608901968) passed; the trusted run included the full ARM64 / Vanilla 5875 build and existing Core simulator, with F58d's two-source baseline unchanged at 320/320 per second, F58i/F58j markers passing, GDB exit 0 and aggregate Runtime PASS. Artifact [#15466878916](https://github.com/tyrael9/core/actions/runs/46608893818/artifacts/15466878916). This validates F58k at pure-policy/build scope; it is not a natural Core burst fixture or statistical confidence interval, and is not wired to healing selection.

F58l's pure source-set churn policy and F58m's live Core despawn/replacement path are now validated; trusted push [#46744448750](https://github.com/tyrael9/core/actions/runs/46744448750) passed F58m's exact old-GUID/new-GUID assertions, F58j natural spell damage parity, the all-one stage matrix, cleanup and aggregate Runtime PASS. F58n's separate direct-spell pressure policy now has a trusted Core-runtime proof [#46750327116](https://github.com/tyrael9/core/actions/runs/46750327116): eight natural Shadow Bolt impacts from two current hostiles across two adjacent windows, all with spell-mitigation metadata. The model produced 48/s and 46/s per-source pressure and a conditional 14,627ms lower-bound TTD; it remains diagnostic-only. F58o's natural 686→695 spell-rank-change negative fixture passed trusted runtime [#46754849548](https://github.com/tyrael9/core/actions/runs/46754849548) with `UnsupportedDamageMechanic` and no partial estimate; PR-safe [#46754863142](https://github.com/tyrael9/core/actions/runs/46754863142) passed. Still required are broader periodic/direct mechanic and refresh closure, stronger statistical confidence beyond the 3:1 stability fence, and heal-arrival/impact timing. Only after those inputs are independently trusted should a conservative damage forecast be compared with actual heal landing times for F58a. Also continue broader supported effect/child closure, live target/threat revalidation for any future cast-time admission, and reservation/resource cleanup for target-removal, encounter-teardown and timeout edges beyond F54b/F55g/F55h. Keep `m_timer > 0`, keep unsupported mechanics Unknown, and keep healer actions unregistered.


F58l adds pure-policy coverage and clearer closure diagnostics for source-set changes. Retained damage from a despawned/removed hostile or an old runtime GUID after same-template replacement returns SourceSetChangedDuringWindow; a newly current hostile without its own distinct-time samples returns UnprovenCurrentHostileSource. The previous enum names remain aliases for compatibility. The rate estimator must expose no partial rate or TTD after these closure failures. F58m supplies the complementary trusted Core despawn/replacement fixture; F58a/healer production behavior remain unchanged.
F58m's real Core despawn/replacement regression passed trusted runtime [#46744448750](https://github.com/tyrael9/core/actions/runs/46744448750): removed old GUID absent from snapshot, retained old history rejected, same-template replacement under a new GUID observed, newcomer-without-history rejected, mandatory marker passed and all actors cleaned. The same run validated F58j's bounded natural Shadow Bolt retry with actual event/HP parity. F58n's independent direct-spell estimator now has a trusted two-window natural Core fixture [#46750327116](https://github.com/tyrael9/core/actions/runs/46750327116); it requires one spell ID per current source and complete spell-mitigation evidence and rejects cross-mechanism mixtures. F58o now has a trusted natural per-source spell-rank transition rejection [#46754849548](https://github.com/tyrael9/core/actions/runs/46754849548); all eight spell events carried mitigation evidence and no partial estimate escaped. All remain diagnostics only; F58a is disconnected and healer actions stay unregistered.

## F58n — separate direct-spell pressure policy (trusted Core-runtime validated; diagnostic-only)

F58n adds a separate value-only policy for `SPELL_DIRECT_DAMAGE`; it does not relax F58d's melee-only contract. Each current hostile must contribute one consistent spell ID across both adjacent windows, with `spellMitigationDetailsKnown` on every sample. The estimator uses actual HP loss plus Core-recorded spell absorb and positive resist as a bounded pre-mitigation pressure proxy, then applies the existing sample/span, freshness and per-source 3:1 stability fences. A changed spell ID, melee event, periodic event, target transition, source churn or missing mitigation evidence rejects the whole result and clears partial rates/TTD. Pure tests cover positive arithmetic and these fail-closed boundaries. Trusted push [#46750327116](https://github.com/tyrael9/core/actions/runs/46750327116) passed eight natural Shadow Bolt impacts (spell 686) across two live current hostiles and two adjacent windows, all with spell-mitigation metadata; pressure was 48/s and 46/s per source, with a conditional 14,627ms lower-bound TTD. PR-safe [#46750338033](https://github.com/tyrael9/core/actions/runs/46750338033) passed tests/build/syntax; its private runtime was skipped by design. This remains a separate diagnostic input, not an F58a or production input. The combined F58n/F58o trusted rerun [#46754849548](https://github.com/tyrael9/core/actions/runs/46754849548) re-exercised it at 45/s and 46/s per source (91/s total; conditional lower-bound TTD 15,120ms).

## F58o — per-source spell-rank transition rejection (trusted Core-runtime validated)

F58o uses natural Shadow Bolt 686 impacts from both current hostiles in the older event-age window, then switches source 0 to 695 in the recent window while source 1 remains on 686. The assertions classify actual impacts by `occurredAtMs`; this is necessary because Core can resolve a projectile after a later cast begins. Trusted push [#46754849548](https://github.com/tyrael9/core/actions/runs/46754849548) observed source 0 rank totals 3/1, including at least two rank-1 impacts in the older window and a rank-2 impact in the recent window; source 1 contributed two rank-1 impacts in each window. All eight direct-spell events had spell-mitigation evidence. The estimator returned `UnsupportedDamageMechanic`, `noPartial=1`, and no partial source/rate/TTD output. Mandatory simulator/runner markers, the all-one Test-map matrix, GDB exit 0 and aggregate Runtime PASS succeeded; PR-safe [#46754863142](https://github.com/tyrael9/core/actions/runs/46754863142) passed tests/build/syntax while skipping private runtime by design. Artifact [#15544723595](https://github.com/tyrael9/core/actions/runs/46754849548/artifacts/15544723595). F58o does not make mixed-rank estimates usable or enable any healer action.
## Production rule

Until a class adapter has a complete spell-shape profile, live Core preflight, complete threat envelope, terminal reconciliation and trusted Core-backed acceptance, it stays unregistered. Missing NewEngine healer behavior remains a safe no-op; it must never fall through to Legacy healer decisions.


## H1 implementation note — generalized value-only spell catalog

The follow-up to the common-policy extraction records direct-heal profiles for all four supported Vanilla healer classes (Paladin, Shaman, Priest and Druid) when their CombatBot role is Healer. Each profile now carries the learned spell ID, positive base direct-heal amount, Core-calculated mana cost, actor-adjusted Core cast time, and a `supportedSingleTargetDirect` shape bit computed from the pinned Core spell definition.

The shape bit is deliberately narrow: one positive single-target direct-heal effect with a supported explicit friendly/self target mode, excluding AoE, chain/fan-out selectors, extra non-heal effects, scripts, weapon procs, reflects and channels. It is a candidate/profile filter only. It does not prove the active aura/proc graph, child-cast closure, full hostile threat set, or whether F54o's deferred pre-impact admission hook accepts the spell. In particular, nonzero cast-time party heals are still blocked by the current threat/admission path.

The shared pure rank selector ignores profile rows without this shape bit. Priest compatibility entry points remain class-gated; a later class adapter must apply its own explicit spell allow-list and class-specific rank/cast-time policy.

## 2026-11-29 evidence update — F56d / F56e

F56d passed trusted Core runtime on source/test HEAD a8bb948: the real ScriptMgr SpellScript factory/init/check/success callback lifecycle for Lesser Heal was observed; a second cast was vetoed in OnCheckCast without healing or success callbacks; and the temporary script slot plus SpellEntry ScriptId were restored. See ROADMAP.md and TESTING.md for the run and artifact.

F56e is a narrow Core behavior probe for Flash of Light rank 1 (19750), not a class adapter. It follows only the pinned Core's hard-coded Paladin family / SpellIconID 242 SCRIPT_EFFECT branch to child spell 19993 and passed trusted push #2484: `healGain=70`, per-hostile healer threat `17.500/17.500`, recipient threat delta `0.000/0.000`, child callbacks, threat parity and ScriptMgr restoration all passed. This does not authorize other ScriptEffect IDs, Holy Light, DB spell_scripts, natural Player proc generation, cast-time admission or end-to-end reservation/resource lifecycle. No Paladin or other healer action is production-registered.

## 2026-11-29 evidence update — F56f implementation

F56f's natural Player-cast proc-generation fixture is implemented in source/test commit e05f312, with CAST_END/full-reference correction in b1b3a2e. It uses an in-world Priest Player's normal non-triggered Desperate Prayer (19236) cast while a temporary AuraScript is attached to that Player, rejects the cast-end-only proc, then requires Core to produce the natural helpful heal-impact proc and run one triggered Lesser Heal child. The fixture checks attacker/recipient OnCheckProc parity, exactly one OnProc, no recursive child proc, separate effective root/child healing, complete live HostileRefManager coverage and every per-hostile healer-threat delta, root-spell settlement from the Player's active non-melee slots, and restoration of the Player aura, ScriptMgr slot, SpellEntry ScriptId and temporary actors. Trusted #2558 validated the full simulator: root/child gains 346/55, refs=3, expected threat 66.833 per reference, noPendingRootCast=1, all parity/cleanup fields=1, final Runtime PASS and normal GDB exit.

The latest source correction advances the isolated Player's own `Unit::Update` twice (configured proc delay + 250 ms per tick). This executes the queued Core `SpellEvent` before the natural deferred proc is drained; calling only `UpdatePendingProcs` would not execute the root cast. The fixture intentionally avoids synthetic `ProcSystemArguments`, direct `ProcDamageAndSpell`, and synthetic root `DealHeal` calls.

Trusted push #2558 completed the full Core-backed simulator and F56f's exact marker: rootCheck=2, castEndCheck=1, attackerCheck=1, recipientCheck=1, onProc=1, childCast=1, refs=3, hostileRefCoverage=1, allThreatRefsMatch=1, noPendingRootCast=1, root/child gains=346/55 and all cleanup flags=1. Final aggregate Runtime PASS and normal GDB exit were observed. PR-safe #2559 passed the full ARM64 build, pure tests, report collector and runner syntax; private runtime was skipped as expected.

## 2026-11-30 evidence update — F56g two-recipient child-heal fan-out

F56g extends the real F56f Player-cast proc callback to a second distinct friendly Creature recipient. The fixture records the actual primary victim passed to OnProc, executes two triggered Lesser Heal children to distinct recipients, and validates each recipient's complete HostileRefManager set. Core's heal-assist path adds threat to the real caster/healer GUID, not the healed target GUID. The Player's three-ref fan-out (two shared hostile refs plus one pre-existing ref) and the second recipient's exact two-ref fan-out are modeled separately; both shared hostile managers must show the sum of the Player recipient's full-set share and the second recipient's two-ref share, while the Player-only third reference must show only the primary component.

Trusted push #2564 on 6e4e88f passed the complete simulator. F56f marker: root/child gains 342/49, refs=3, expected primary per ref=65.167, secondary per ref=14.500, combined shared-hostile expected=79.667, actual=79.667/79.667, all parity/cleanup and noPendingRootCast flags=1. F56g marker: two successful child casts, primary/secondary recipient identities=1, child gains=49/58, primary refs=3, secondary refs=2, exact coverage and threat parity=1, combined shared actual=79.667/79.667, noFlatThreat=1 and cleanup=1. Final Runtime PASS and normal GDB exit were observed. PR-safe #2565 passed the full ARM64 build, pure tests, report collector and runner syntax; private runtime skipped as expected.

F56f/F56g remain named, bounded fixture proofs—not universal AuraScript, SpellScript or secondary-effect closure. Do not widen the production supported spell set, do not authorize cast-time heals, keep `m_timer > 0`, keep unknown graphs fail-closed, and keep every healer action/strategy unregistered until the remaining H3 gates pass.

## F57a — deferred cast-time veto regression (trusted runtime validated)

F57a is a negative safety regression for the existing Core guard in `Spell::prepare` that rejects deferred Engine heal effects when the resolved cast timer is nonzero. It does not remove that guard and does not authorize a timed heal.

The simulator borrows the live Vanilla Lesser Healing Wave rank 1 (spell 8004) `CastingTimeIndex`, verifies that the Player-resolved cast time is exactly 1500ms, and temporarily applies only that index to the otherwise supported Desperate Prayer self-heal test row. The effect selector/target shape remains the existing self-only shape, so the fixture isolates the cast-time branch rather than exercising party-target acceptance. It then uses the real Player `CastSpell` path and requires prepare to return `SPELL_FAILED_ERROR` before pre-impact authorization.

The negative contract requires one intent callback, zero authorization callbacks, exactly one Failed (not Interrupted) terminal, no active generic cast, no surviving fixture-owned `SpellEvent`, unchanged health/mana/threat/cooldown/GCD, and restoration of the Player AI, health/mana and original `CastingTimeIndex`. The fixture is part of the aggregate Core simulator success gate.

Validation status: trusted push [#2574](https://github.com/tyrael9/core/actions/runs/46332493536) passed the full build and Core-backed simulator. Its log recorded `timingProfile=1 castTimeMs=1500 intentSeen=1 rejectedAtPrepare=1 authorizationSkipped=1 terminalFailedOnce=1 currentSpellCleared=1 eventReaped=1 eventUpdates=2`, unchanged health/mana/threat/cooldown/GCD, the F57a PASS marker, aggregate `Runtime PASS` and normal GDB exit. PR-safe [#2575](https://github.com/tyrael9/core/actions/runs/46332498510) also passed build/tests/syntax and skipped the private runtime by design.

This proves only that the current timed-cast veto remains active and side-effect-free for this synthetic test shape. Positive timed-cast admission, party-target recipient revalidation and full threat closure remain unproven. F54b/F55g/F55h provide only the scoped reservation lifecycle proofs documented above. Keep `m_timer > 0`, keep Shaman LHW non-dispatchable, and keep all healer actions unregistered.