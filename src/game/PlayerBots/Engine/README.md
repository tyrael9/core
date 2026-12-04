# PartyBotEngine

Independent party-coordinated AI for the pinned Vanilla 1.12.1 / build 5875 vMaNGOS Core. The design borrows the Strategy / Trigger / Action / Value / Multiplier model from CMaNGOS PlayerBots and encounter-strategy ideas from AzerothCore, but all runtime behavior is implemented against the pinned vMaNGOS C++14 APIs.

## Current status (2026-12-03 PT)

**Overall position: Phase 6 / Healer in progress.** This is not yet a complete/playable autonomous combat AI. Phases 0–5 have established foundations and lifecycle coverage; Phase 7 combat coordination is partial; Phase 8 encounter strategies have not started.

**Latest diagnostic-damage runtime validation:** F58q's natural same-caster Shadow Word: Pain refresh/reapplication boundary passed trusted Core runtime [#46819278701](https://github.com/tyrael9/core/actions/runs/46819278701) on [2de5d15](https://github.com/tyrael9/core/commit/2de5d1596191d36904b790fd4701da1a46afee3a). It validated Aura identity retention, tick/timer reset, duration extension, complete event history, RefreshedDuringWindow rejection, no partial output and cleanup. F58q remains diagnostic-only; periodic damage is not admitted into F58d/F58n.

**Latest completed trusted runtime baseline:** F59a code commit [`4a1687e`](https://github.com/tyrael9/core/commit/4a1687e1a15bd9ec866e860c70461ac5d7870ff5) passed trusted push [#47230963674](https://github.com/tyrael9/core/actions/runs/47230963674): pure PartyBotEngine tests, report collector, Configure, full Linux ARM64 / Vanilla 5875 build, harness syntax, fixture-secret preflight and Core-backed simulator. The F59a marker recorded `tankDamage=140`, Tank threat `0.0→140.0`, healer threat `60.0`, `aggroEstablished=1` and `cleanup=1`; the Test-map stage matrix was all ones, GDB inferior and wrapper exited 0, and aggregate Runtime PASS followed. Artifact [#15787327304](https://github.com/tyrael9/core/actions/runs/47230963674/artifacts/15787327304). Matching PR-safe [#47230974372](https://github.com/tyrael9/core/actions/runs/47230974372) passed pure tests, report collector, Configure, full ARM64 build and harness syntax; the private runtime was skipped by design. This is the latest trusted-runtime-validated code baseline; current F59b work is not yet trusted-runtime validated.
**Latest reservation-lifecycle milestone:** F55q extends the F55p live Group-removal proof. It removes a non-PartyBot human member from its source Map using real `Map::Remove(player, false)` while retaining that member's Group slot and with no PartyBotAI `OnMapLeave` callback. `PartySnapshotBuilder::GetOrBuild()` reconciles the live Map roster, removes the leaving member's target and owner HealReservations across Bots, preserves an unrelated target, then the fixture restores the player to the same Map and Group. Trusted push [#47213999342](https://github.com/tyrael9/core/actions/runs/47213999342) and PR-safe [#47214010640](https://github.com/tyrael9/core/actions/runs/47214010640) passed at their respective trusted/PR-safe scopes. F55p covers same-Map `Group::RemoveMember`; F55q covers off-Map Group-slot retention.


**Latest completed reservation-lifecycle CI baseline before F59a:** trusted push [#47213999342](https://github.com/tyrael9/core/actions/runs/47213999342) and PR-safe [#47214010640](https://github.com/tyrael9/core/actions/runs/47214010640) passed at their respective trusted/PR-safe scopes; generic CI Build was skipped by branch rules. The latest F59a code-bearing CI results are [trusted #47230963674](https://github.com/tyrael9/core/actions/runs/47230963674) and [PR-safe #47230974372](https://github.com/tyrael9/core/actions/runs/47230974372), both successful.

**F59b validation status:** F59b adds `TankAggroRecoveryTrigger`, strict Core-threshold pure tests, a five-Player live healer-pull / Tank-return fixture and mandatory runner gates. The first trusted run [#47238418837](https://github.com/tyrael9/core/actions/runs/47238418837) executed the fixture with `tankThreatBefore=140`, `tankThreatAfter=360`, `healerThreat=260`, `threshold=338`, `victimRestored=1`, `cleanup=1`, an all-one Test-map matrix, GDB/wrapper exit 0 and simulator top-level `passed=1 exitCode=0`; the workflow failed because the required PASS sentence contained `hreat` after printf interpreted unescaped `%` characters. The format string is corrected in [0598144](https://github.com/tyrael9/core/commit/05981449345d93a19a9460fb5c08938036bb0111); [1a64d88](https://github.com/tyrael9/core/commit/1a64d881db60db99fc56ce8e7e899c5063f8bd9d) prints the observed PASS line on mismatch while preserving the exact gate. Both earlier code-bearing trusted workflow attempts [#47241378090](https://github.com/tyrael9/core/actions/runs/47241378090) and [#47241947899](https://github.com/tyrael9/core/actions/runs/47241947899) were cancelled by later pushes. Corrected-head PR-safe [#47249087320](https://github.com/tyrael9/core/actions/runs/47249087320) passed on [44475b9](https://github.com/tyrael9/core/commit/44475b9e897c10a39834a6416bca0e982bf5d03f), including pure tests and the full ARM64 / Vanilla 5875 server/realm build. The matching trusted push [#47249078890](https://github.com/tyrael9/core/actions/runs/47249078890) is still running the secret-backed Core simulator; F59b cannot be marked accepted until that runtime passes its mandatory marker, stage matrix, GDB/wrapper and aggregate Runtime gates. The pure policy suite now also covers a multi-hostile snapshot, including positive healer/DPS peels and Main Tank/CC/current-target/duplicate-identity exclusions; this is not the separate Core-backed multi-hostile acceptance fixture.

**PR:** [#1](https://github.com/tyrael9/core/pull/1) remains Open / Draft against validation/partybot-engine-base-0e3ff01.

**Healer boundary:** F58a is not wired into production selection. F58d supports only the tested ordinary melee DIRECT_DAMAGE evidence; it does not model natural attack-table outcomes, spell-direct damage, DoTs, source/regime changes or incoming heals. Its TTD value is conditional diagnostic evidence, not a production deadline. The existing m_timer > 0 deferred-cast veto remains. No healer, combat or encounter action is production-enabled; only FollowPartyMemberAction and StopFollowingAction are registered in production NewEngine. Legacy remains the default runtime mode.

For authoritative phase status, remaining acceptance gates, and the F58c/F58d evidence boundary, see ROADMAP.md.


## Validation snapshot

- F42 PR CI [#44839755150](https://github.com/tyrael9/core/actions/runs/44839755150) passed pure Engine tests, report collector, configure, full ARM64 Core build and harness syntax. Trusted push [#44839748022](https://github.com/tyrael9/core/actions/runs/44839748022) additionally ran the full fixture-backed two-ON_USE-slot aggregate and reached final Runtime PASS, closing the initial root/child/mutation aggregation slice. The final delayed ON_USE cancellation-before/after-charge-mutation coverage and full F42 closure are validated by [#44852141749](https://github.com/tyrael9/core/actions/runs/44852141749) below.
- F43 seventh generic action / AttackTargetAction: PR [#44886273992](https://github.com/tyrael9/core/actions/runs/44886273992) and trusted push [#44886268553](https://github.com/tyrael9/core/actions/runs/44886268553) passed. The Core runtime reported `registered=1 selected=1 accepted=1 noImmediateDamageOrThreat=1 staleFriendlyRejected=1 selectionDriftRejected=1`, the AttackTargetAction PASS marker and final `Runtime PASS`. Artifact: [partybot-simulator-ca634bc](https://github.com/tyrael9/core/actions/runs/44886268553/artifacts/14699344464).
- F43 sixth generic action: PR [#44874582915](https://github.com/tyrael9/core/actions/runs/44874582915) and trusted push [#44874579164](https://github.com/tyrael9/core/actions/runs/44874579164) passed. FaceTarget verified `requestAccepted=1 facingComplete=1 positionPreserved=1 targetStatePreserved=1 alreadyFacingNoOp=1 staleFriendlyRejected=1 movingRejected=1` and final Runtime PASS. Artifact: [partybot-simulator-f6986c8](https://github.com/tyrael9/core/actions/runs/44874579164/artifacts/14695646802).
- F43 first generic action PR [#44845475962](https://github.com/tyrael9/core/actions/runs/44845475962) and trusted runtime [#44845469020](https://github.com/tyrael9/core/actions/runs/44845469020) passed.
- F43 two-action head [#44847028717](https://github.com/tyrael9/core/actions/runs/44847028717) passed PR tests/build; trusted push [#44847023073](https://github.com/tyrael9/core/actions/runs/44847023073) passed full Core simulator, including idle selection cleanup, hostile acceptance, stale-friendly rejection and cleanup.
- F43 three-action head [#44849541737](https://github.com/tyrael9/core/actions/runs/44849541737) passed PR tests/build; trusted push [#44849535626](https://github.com/tyrael9/core/actions/runs/44849535626) passed full Core simulator with `registered=1 attackableNotProposed=1 staleSelected=1 staleRejected=1 liveUnattackable=1 selected=1 stoppedOnly=1` and final Runtime PASS.
- F42 delayed-use/cancellation closure / head `dfdfdf08628d64517f0e1b25e17e6029acd31c44`: PR [#44852146750](https://github.com/tyrael9/core/actions/runs/44852146750) and trusted push [#44852141749](https://github.com/tyrael9/core/actions/runs/44852141749) passed. The trusted runtime proves pre-mutation cancel (`-5>-5`), post-mutation cancel (`-5>-4`), Interrupted child terminals, mutation-before-effects ordering, no delayed target effect, and final Runtime PASS. Artifact: [partybot-simulator-dfdfdf0](https://github.com/tyrael9/core/actions/runs/44852141749/artifacts/14685618923).
- Fourth generic action / head `f73001882d3bdde5695e481e7af06e6964faba52`: PR [#44860033826](https://github.com/tyrael9/core/actions/runs/44860033826) and trusted push [#44860028963](https://github.com/tyrael9/core/actions/runs/44860028963) passed. Follow fixture marker: `registered=1 firstStarted=1 followTargetCaptured=1 sameTargetNotRestarted=1 retargetRegistered=1 retargeted=1 firstLeaderRemoved=1 staleSelected=1 staleGroupRejected=1`; F24 trace scoping and final Runtime PASS also passed. Artifact: [partybot-simulator-f730018](https://github.com/tyrael9/core/actions/runs/44860028963/artifacts/14689004218).
- Fifth generic action / head `221e5a30f7ecdf8b29c05bc060cc63379dabe8d5`: PR build [#44864129963](https://github.com/tyrael9/core/actions/runs/44864129963) and trusted push [#44864122550](https://github.com/tyrael9/core/actions/runs/44864122550) passed. The trusted runtime emitted `registered=1 snapshot=1 staleTargetRejected=1 stopped=1 pointMovementPreserved=1`, passed F24 and reached final Runtime PASS. Artifact: [partybot-simulator-221e5a3](https://github.com/tyrael9/core/actions/runs/44864122550/artifacts/14691023636).
- Current F43 tenth adapter / MovePointAction: PR [#44943026168](https://github.com/tyrael9/core/actions/runs/44943026168) passed the ARM64 build; trusted push [#44943021972](https://github.com/tyrael9/core/actions/runs/44943021972) passed the full simulator with a matching typed Reached terminal and final Runtime PASS. Artifact [partybot-simulator-1f21304216cb6cf349bcede7c5e486def015722b](https://github.com/tyrael9/core/actions/runs/44943021972/artifacts/14722896312).
- Current F43 eleventh adapter / StopPointMovementAction: PR [#44945186718](https://github.com/tyrael9/core/actions/runs/44945186718) passed ARM64 build; trusted push [#44945182411](https://github.com/tyrael9/core/actions/runs/44945182411) passed the full Core simulator with A/B movement-stack, stale-snapshot rejection, legacy exclusion and exact C cancellation assertions. Artifact [partybot-simulator-22b6b5cc57845e54ed09ba5f921be8316aa15817](https://github.com/tyrael9/core/actions/runs/44945182411/artifacts/14723521850).
- Current F43 twelfth adapter / DismountForCombatAction: PR [#44964399919](https://github.com/tyrael9/core/actions/runs/44964399919) passed the full ARM64 build; trusted push [#44964395002](https://github.com/tyrael9/core/actions/runs/44964395002) passed the fixture-backed simulator with a DBC-backed mount, accepted dismount, already-dismounted rejection, live target-selection drift rejection, cleanup and taxi-flight exclusion, then final `Runtime PASS`. Artifact [partybot-simulator-3fb1621fccbaecd5ef0f88313bf66af3cfdaa034](https://github.com/tyrael9/core/actions/runs/44964395002/artifacts/14731595715).
- Current F43 fifteenth adapter / StopChaseAction and sixteenth / MoveDistanceAction: trusted push #44998862867 (https://github.com/tyrael9/core/actions/runs/44998862867) and PR ARM64 build #44998866883 (https://github.com/tyrael9/core/actions/runs/44998866883) passed; MoveDistance verified exact Follow and Chase preservation/restoration, Point and victim-race rejection, cleanup and final Runtime PASS. Artifact: partybot-simulator-2beecf67 (https://github.com/tyrael9/core/actions/runs/44998862867/artifacts/14744887692).
- Historical F43 fourteenth adapter / StopStaleChaseAction: trusted push [#44991193867](https://github.com/tyrael9/core/actions/runs/44991193867) passed exact-generator cleanup, underlying Follow expiry, unrelated Point rejection/preservation, replacement-Chase race rejection and cleanup, then final Runtime PASS. Matching PR ARM64 build [#44991198073](https://github.com/tyrael9/core/actions/runs/44991198073) passed. ChaseTargetAction's complete matrix is also closed by trusted push [#44990342234](https://github.com/tyrael9/core/actions/runs/44990342234).
- PR #1 remains Draft on the pinned Vanilla 5875 validation base. No image was published and no Oracle deployment or live-realm test was performed.

## Phase status

See [ROADMAP.md](ROADMAP.md) for the full Phase 0–8 status matrix and acceptance gaps.

- **Phases 0–2.5:** pinned baseline, lifecycle-host foundation, generic decision engine and Core-backed fixture infrastructure are established.
- **Phase 3:** trace/reporting is useful but intentionally bounded; richer AI/Boss state and deployment-side integration remain open.
- **Phase 4:** exclusive NewEngine execution and 17 generic CoreAction adapters are tested; production registration remains limited to Follow and StopFollowing.
- **Phase 5:** party formation and death/resurrection/map-instance lifecycle slice is closed.
- **Phase 6:** healer work is active. H1/H2 are complete at policy/profile scope; H3 has scoped trusted Core-runtime gates F55a–F55h, F55j–F55k and F55n–F55q, plus pure Engine F55i party-wipe, F55l timeout/clock-wrap and F55m encounter-teardown regressions. F55n/o cover a real pending Lesser Heal timeout/late-terminal and encounter-teardown path; F55p covers live same-Map Group removal; F55q covers off-Map removal while the Group slot remains and no PartyBotAI leave callback runs. F54f/g/h/m cover named proc/target-trigger/bounded child paths. F56a/F56b cover typed risk and AuraProc result semantics; F56c synthetic AuraScript dispatch, F56d Lesser Heal SpellScript lifecycle/veto, and F56e Flash of Light ScriptEffect/19993 child-heal cover their named trusted scopes. Natural Player-cast AuraScript proc generation and the named two-recipient child-heal fan-out are covered by F56f/F56g. F58p/F58q provide trusted diagnostic-only mixed direct/periodic and SW:P-refresh boundary evidence; they do not enable periodic forecasts or healer selection. Remaining H3 work is broader supported effect/child closure, live target/threat revalidation before any future positive timed-cast admission, Group disband/transfer and other target-invalidation modes beyond F55j/k/p/q, and timeout/teardown variants beyond the named F55n/o fixture. No healer strategy is production-enabled.
- **Phase 7:** combat coordination is partial. 7A has trusted-runtime evidence for F59a bounded threat acquisition; F59b normal-threat aggro recovery is implemented with pure tests and a Core fixture, but its trusted runtime is pending. Tank/DPS behavior remains test-only and is not registered in production NewEngine.
- **Phase 8:** encounter strategies are not started.

## Design documents

- `ARCHITECTURE.md`: runtime authority, responsibilities, strategy composition and execution boundary.
- `ROADMAP.md`: phases, milestones, open gates and acceptance criteria.
- `ACTION-QUEUE.md`: immediate/pending dispatch, continuations, prerequisites and bounded-queue semantics.
- `DECISION-TRACE.md`: encounter event schema, budgets and post-fight analysis contract.
- `VMANGOS-API-AUDIT.md`: pinned Core update/threading and action-adapter API audit.
- `CORE-COMBAT-SIMULATOR.md`: isolated fixture-backed simulator and its exact evidence boundaries.
- `ITEM-USE-AGGREGATE.md`: F40 Core API audit and F42's implemented, runtime-validated multi-spell root/child/mutation contract, including delayed cancellation before/after charge mutation.
- `TESTING.md`: CI paths, simulator execution, test-realm checks and validation vocabulary.
- `THREAT-BUDGETS.md`: Core-authoritative aggro semantics and intentionally fail-closed threat-impact estimation.
- `RESEARCH-CMANGOS.md` / `RESEARCH-AZEROTHCORE.md`: architectural research only; no foreign runtime dependency or WotLK data is imported.

## Pinned baseline

- Core: `0e3ff01e76d4758e8a7c3108b2717cc785ed56fa`
- Deploy wrapper reference: `ebaa560951459419c35140e20d787ec5db2905b8`
- Client/data: Vanilla 1.12.1 / build 5875
- Language: C++14
- Target: Linux ARM64, Oracle A1 (1 OCPU / 6 GB)

Do not rebase onto moving upstream without auditing PartyBot, lifecycle and database changes.

## Build and test

Run the standalone C++14 decision-engine harness from the repository root:

```sh
bash src/game/PlayerBots/Engine/tests/run_tests.sh
```

The focused PartyBot Core workflow also runs report-collector tests and a full Linux ARM64 / Vanilla 5875 Core build. Trusted branch pushes additionally run the fixture-backed simulator when the extracted-data URL and checksum secrets are available. PR jobs deliberately do not receive those fixture secrets.

A CI pass is not an in-game test and does not authorize deployment.

## Operational boundaries

The simulator uses disposable `partybot_sim_*` database schemas and never connects to the Oracle realm. Repository development does not publish an image, restart a server, change deployment configuration or mutate live database volumes. Image publication and deployment remain separate, explicitly authorized operations.


### F54e–F54h triggered-heal boundary

F54e recipient-side helpful-proc discovery/classification was validated in trusted Core runtime. F54f executed real delayed `PROC_TRIGGER_SPELL` child heals on both caster and recipient sides; root + child effective healing reconciled and each hostile ThreatManager matched the Core-derived deltas (trusted push [#45716916204](https://github.com/tyrael9/core/actions/runs/45716916204)). F54g validated `SPELL_AURA_ADD_TARGET_TRIGGER` for the normal five-recipient Prayer of Healing fan-out, an immune recipient being skipped, a successful reflected root redirecting the child heal to the caster, and a projectile target deleted before impact (trusted push [#45771916821](https://github.com/tyrael9/core/actions/runs/45771916821)). F54h validated one real root → child → grandchild healing chain across five recipients with matching hostile ThreatManager deltas (trusted push [#45774494967](https://github.com/tyrael9/core/actions/runs/45774494967), artifact [#15095362705](https://github.com/tyrael9/core/actions/runs/45774494967/artifacts/15095362705)); F54m separately covers a bounded four-cast child chain and loop/depth protection.

These fixtures close their named Core execution paths only. They do not prove arbitrary AuraScript/SpellScript callback behavior or arbitrary-depth nested child closure. F56a's typed risk inventory keeps those unproven paths fail-closed. `PriestDirectHealAction` remains unregistered and its whole-action threat estimate remains Unknown.
