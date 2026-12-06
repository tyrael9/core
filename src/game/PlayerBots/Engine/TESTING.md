## F55a — exact resolved single-recipient impact contract (validated)

Code commit [`f7d5201`](https://github.com/tyrael9/core/commit/f7d52013803ad3fa7b34a6330a200f9a54530b25) adds `DirectHealImpactContract.h`, a Core-independent value contract shared by the pure Engine tests and `Spell::IsSafePartyBotDeferredSelfHealShape()`.

The test `TestExactSingleResolvedDirectHealTargetContract` verifies the accepted row and rejects: missing/wrong expected GUID, zero or multiple Unit targets, any GameObject or Item target, nonzero impact delay (including `1ULL << 32`), an unexpected effect mask, miss, reflection, deleted target rows and already-processed rows. The helper stores the Core `TargetInfo::timeDelay` as `uint64`; no narrowing conversion is permitted.

The F54o caller still requires the caster's exact GUID, exactly one Unit target and no GO/Item target. This refactor does not enable Group recipients, cast-time spells, Shaman LHW, or any healer action. It deliberately does not certify Group/map/instance membership, dynamic HostileRefManager recipients, proc/child-cast closure or complete threat impact.

Validation for the F55a code revision:
- PR-safe [#46132022118](https://github.com/tyrael9/core/actions/runs/46132022118): success; pure Engine tests, report collector, CMake configure, full Linux ARM64 Vanilla 5875 Server/Realm build and simulator-harness syntax passed.
- Trusted push [#46132017347](https://github.com/tyrael9/core/actions/runs/46132017347): success; full fixture-backed Core simulator reached final `Runtime PASS`, included F54o/F54u regressions and GDB exited normally. Artifact: [partybot-simulator-f7d5201](https://github.com/tyrael9/core/actions/runs/46132017347/artifacts/15258368151).

There is no dedicated F55a simulator marker or successful party-target cast-time-heal fixture in this run; its direct behavior coverage is the pure contract test plus full Core compile. Trusted simulator success confirms the existing runtime regression suite remains intact.

## F55b — impact-time Group/map/instance identity gate (validated)

Code in `DirectHealImpactContract.h`, `Spell.h` and `Spell.cpp` captures the expected caster/recipient GUID, Group ID, Map ID and Instance ID when the existing deferred self-heal shape is accepted. At impact, after `FillTargetMap` resolves the actual target rows and before `OnSpellCastPreImpactAuthorize` or any deferred effects are committed, Core re-resolves both Players and validates exact GUID continuity, same Group identity, both live Group memberships, same Map and Instance, and both Players alive/in World.

The old resolved-target shape rejection intentionally remains first so F54r/s/t/u target-resolution and CheckCast diagnostics are unchanged. The impact-context rejection then fails closed before authorization and therefore before GCD/cooldown, power, threat, proc or healing effects. World/Alive checks occur before `GetMap()`; detached Players must not reach Core's asserting Map accessor. The existing F54o static self-heal shape remains unchanged; this work does not enable a Group recipient or a cast-time heal.

Pure test `TestResolvedDirectHealImpactContextRequiresSameLiveGroupShard` accepts a valid same-Group/Map/Instance context, including legitimate Map 0 / Instance 0, and rejects expected/current GUID changes, Group ID or group-sharing changes, either member's removal, Map/Instance drift, out-of-World state and death.

The trusted Core simulator now provides the live negative fixture. It starts the real self-targeted Desperate Prayer (19236) cast and verifies exactly one SpellEvent is queued with `TARGET_UNIT_CASTER` and the original caster GUID intact. It then removes that same caster from the real five-member Group using `Group::RemoveMember(GROUP_LEAVE)` while the Player remains alive, in World and on the same Map/Instance. Four Core update ticks process the queued event. The log confirms the exact F55b rejection: `spell=19236 expectedCaster=42 expectedRecipient=42 expectedGroup=6 expectedMap=33 expectedInstance=101`. The adapter's pre-impact authorization hook is not called; exactly one Failed (not Interrupted) terminal is observed; current spell clears and the queued event is reaped; health/mana/threat and cooldown/GCD state remain unchanged; the original Group ID/count/membership/subgroup/leader/assistant, `m_instanceValid`, location and AI are restored. This proves the new identity-gate rejection branch, not merely the older target-resolution cancellation gates.

Validation of code commit [`2390efe`](https://github.com/tyrael9/core/commit/2390efe42e8456f2bb329459f0a05354ea0376f4):
- PR-safe [#46177348656](https://github.com/tyrael9/core/actions/runs/46177348656): success; pure Engine tests, report collector, Configure, full Linux ARM64 Vanilla 5875 Server/Realm build and harness syntax passed.
- Trusted push [#46177343863](https://github.com/tyrael9/core/actions/runs/46177343863): success; fixture-backed simulator checked both the positive F54o context gate and negative F55b Group-drift branch, passed final `Runtime PASS`, and GDB exited normally. Artifact: [partybot-simulator-2390efe](https://github.com/tyrael9/core/actions/runs/46177343863/artifacts/15276392748).

F55b is complete at this scoped identity-gate level. Separately, PartyBotAI registers a per-bot HealReservationTerminalListener, and OnSpellCastFinished publishes Engine terminal events before diagnostic-trace gates; pure tests exercise exact reservation matching. The F55b simulator fixture itself does not create a heal reservation or prove a cast-time reservation lifecycle. No Group-target/cast-time heal is authorized, Shaman LHW is not registered, and no healer action is production-enabled.



## F55c — deferred hostile-reference identity gate (trusted runtime validated)

Code commit 87baa1c adds a canonical value-only hostile-reference GUID-set contract to DirectHealImpactContract.h, stores the captured set on the deferred Spell, and captures/revalidates it in Core's prepare-to-impact path. The trusted simulator fixture and runner gate, including cross-fixture state isolation, are in 6a2a1eed.

The identity helper requires sorted, nonzero, unique GUIDs and exact expected/current equality. The live Core collector requires each reference to resolve to a live, in-world, same-Map hostile source targeting the exact recipient. It captures the set at prepare and re-collects it after Core rebuilds the impact target list but before authorization or deferred effects. Any missing, additional, replaced, duplicate, zero, stale or invalid reference fails closed. An empty set is allowed as a stable identity snapshot only; it does not mean NoThreat.

Pure test TestDirectHealThreatRecipientSetIdentity covers stable non-empty and empty sets plus missing, extra, replaced, unordered, duplicate, zero-GUID and noncanonical expected sets. The simulator queues a real deferred self-targeted Desperate Prayer (19236), verifies its captured two-hostile identity set, then adds a third live hostile reference before impact while Group/Map/caster identity stays unchanged. Core must reject with expectedCount=2 currentCount=3, skip authorization, deliver one Failed terminal, clear the current Spell, reap the SpellEvent, preserve health/mana/threat/GCD/cooldown, and restore the original references, threat values and AI adapter. These metrics and the exact Core rejection are mandatory for aggregate Runtime PASS.

Validation for source commit 6a2a1eed:
- PR-safe #2385: success; pure Engine tests, report collector, Configure, full Linux ARM64 Server/Realm build and simulator-harness syntax passed.
- Trusted push #2384: success; pure tests, report collector, Configure, full ARM64 build and fixture-backed Core simulator passed. The exact Core mismatch branch and no-side-effect/terminal/cleanup assertions passed, the run reached final Runtime PASS, and GDB exited normally. Artifact: #15279712331.
- Historical trusted #2378 exposed fixture coupling before cast admission (gate=0, refsBefore=3); the #2384 result confirms the isolated two-reference baseline and exact restoration fix.

This closes the hostile-reference identity sub-gate. F55d adds a value-only snapshot

## F55d preparation — HealReservation terminal status matrix (pure tests)

The standalone test TestPriestHealReservationStartRollbackAndTerminalRelease now exercises Succeeded, Failed and Interrupted Core terminal statuses after the adapter reports a successful cast start. Each terminal is correlated by exact heal type, target, owner, action ID and spell ID; another healer's reservation remains intact, and duplicate terminal delivery is harmless. The companion reservation test covers mismatched action/spell/target/encounter events.

This is a pure listener/action-contract test, not a Core-backed cast-time-heal fixture. The live PartyBotAI registration and terminal-forwarding path exists, but an end-to-end timed cast still needs trusted positive/negative admission, target/threat revalidation, no-side-effect rejection, and mana/GCD/cooldown plus reservation cleanup assertions. Keep the Core m_timer > 0 deferred-cast veto until those tests pass; no healer dispatch is enabled.



## F55d — same-reference threat-value snapshot (trusted runtime validated)

The deferred instant self-heal captures each live HostileReference as a canonical (hostile source GUID, raw Core threat float) pair at prepare and recollects the same pairs after Core rebuilds the impact target list. The GUID-set identity check remains separate so F55c retains its exact historical diagnostic. If the GUID set is unchanged but an existing reference's raw value changes, the impact-value gate rejects before authorization, GCD/cooldown, power, threat/proc or healing effects. Values must be finite and nonnegative; snapshots are sorted by nonzero unique source GUID. Comparison is exact because both samples come from the same Core float storage, not independent estimates.

Pure test `TestDirectHealThreatRecipientSetIdentity` covers a stable GUID set with one changed threat amount, duplicate/zero GUIDs and negative/NaN/infinite values. The real simulator fixture queues the instant self-heal, verifies the captured two-reference baseline, changes only one existing HostileReference value, verifies the hostile GUID set remains identical, and asserts Core's dedicated values-changed rejection, authorization/effects skipped, exactly-once Failed terminal, current-spell clearing, event reaping, exact threat/reference restoration and AI adapter restoration.

Trusted push [#2396](https://github.com/tyrael9/core/actions/runs/46200921254) for source commit [b31e259](https://github.com/tyrael9/core/commit/b31e25960e1fa94c3474d6e98b5086738d5e8666) passed the full ARM64 build and trusted Core simulator. The F55d PASS marker, aggregate final `Runtime PASS` and normal GDB exit were observed. Matching PR-safe [#2397](https://github.com/tyrael9/core/actions/runs/46200927420) passed pure tests, report collector, Configure, ARM64 build and harness syntax; its simulator was skipped because the PR workflow does not receive the private fixture credentials. Artifact: [#15286251728](https://github.com/tyrael9/core/actions/runs/46200921254/artifacts/15286251728).

This proves only same-reference numeric drift rejection for the one self-recipient in the existing instant self-heal path. It does not prove actual successful-heal threat deltas across each successful target's hostile-reference list, nor helpful-proc/child/script closure. The pure HealReservation terminal-status matrix covers Succeeded/Failed/Interrupted and exact correlation, but this fixture is not an end-to-end cast-time reservation/resource/cooldown test.
## F55e — non-empty stable threat-snapshot positive comparison (trusted runtime validated)

The queued instant self-heal fixture re-reads the same two live HostileReference entries captured at prepare. It builds canonical source-GUID and (source-GUID, raw-threat-float) vectors, then compares them with the captured vectors using `IsExactDirectHealThreatRecipientSet` and `IsExactDirectHealThreatRecipientSnapshot`, the same value-only helpers used inside Core's protected impact-context method. This is a read-only comparator probe: it does not call the protected method, authorize the spell or commit heal effects. The runner requires both `stableSnapshotAccepted=1` and the dedicated F55e PASS marker before the existing F55d drift-negative assertions can pass.

For source commit [274211f](https://github.com/tyrael9/core/commit/274211f55a3d16c09274bbb10a1af5c658d9affc), trusted push [#2408](https://github.com/tyrael9/core/actions/runs/46210865935) passed pure Engine tests, report collector, Configure, full ARM64 build, harness syntax, fixture-secret preflight and Core-backed simulator. The log recorded `stableSnapshotAccepted=1` with a non-empty two-reference snapshot, then changed one raw threat value while keeping the GUID set and Group stable; the F55d branch rejected it before authorization/effects. The runner also confirmed one Failed terminal, event reaping, no side effects and exact reference/adapter restoration. Both F55e and F55d PASS markers appeared, final `Runtime PASS` was reached, and GDB exited normally. Artifact: [#15290126589](https://github.com/tyrael9/core/actions/runs/46210865935/artifacts/15290126589).

PR-safe [#2409](https://github.com/tyrael9/core/actions/runs/46210870373) passed pure tests, report collector, Configure, full ARM64 Server/Realm build and harness syntax. Its private-fixture runtime was skipped by design in PR context.

F55e is only a positive snapshot-comparator check for the existing two-reference self-recipient instant self-heal fixture. It does not prove a committed positive heal, per-target threat delta fan-out, party-target/multi-target support, helpful-proc or script/child closure, cast-time admission or end-to-end reservation/resource/cooldown lifecycle. Keep the deferred cast-time veto and no-production-healer-registration rule.

## F55f — successful direct-heal target threat fan-out/delta (trusted runtime validated)

Trusted push [#2429](https://github.com/tyrael9/core/actions/runs/46211975563) executed one real direct instant heal and measured `healGain=496`, exact three-reference recipient identity, no positive spell_threat table bonus, assist-threat owner eligibility, expected per-reference threat `82.667` and actual deltas `82.667/82.667/82.667`; `deltaMatches=1`. Artifact [#15289364772](https://github.com/tyrael9/core/actions/runs/46211975563/artifacts/15289364772).

The F56a regression trusted push [#2433](https://github.com/tyrael9/core/actions/runs/46217025980) reran the same real Core path with a measured gain of 325 and expected/actual deltas `54.167/54.167/54.167`; recipient identity, no-spell-bonus and owner eligibility assertions all passed. It reached final Runtime PASS and normal GDB exit. Artifact [#15292975909](https://github.com/tyrael9/core/actions/runs/46217025980/artifacts/15292975909).

F55f closes the actual assist-threat fan-out for one successful heal target and the hostile references attached to that target. It does not prove every target selector, multi-target spell, scripted effect or child graph.

## F55g — real Core HealReservation Failed/Interrupted resource lifecycle (trusted Core runtime and aggregate simulator passed)

The fixture runs inside the existing five-Player RunEngineCoreRealGroupThreatSnapshotSmokeTest group and reuses the live Priest PartyBotAI, PartyCoordinator, CaptureCoreSpellTerminalListener and registered HealReservationTerminalListener. Each test spell is a real, non-triggered Lesser Heal rank 1 (2050) PREPARING Spell with a queued Core SpellEvent and a matching Engine action trace. No Spell::cast bypass or synthetic terminal is used.

- **Failed at impact:** after Core accepts the cast-time Spell with sufficient Mana, the test changes current Mana to manaCost - 1 and lets the owning Player EventProcessor execute it. Core CheckPower fails before cooldown/power/effects commit. The fixture requires one exact Failed terminal, no health gain, no additional Mana spent, exact Heal reservation removal, preserved decoy owner/action rows, prepare-time GCD retained, spell cooldown ready, current-spell slot cleared and SpellEvent reaped.
- **Interrupted before impact:** accept the same PREPARING Spell with full Mana, call Core InterruptSpell, and let the Player EventProcessor reap it. The fixture requires one exact Interrupted terminal (not Failed), no heal, unchanged Mana, exact Heal reservation removal, preserved decoy rows, GCD reset by Core cancellation, cooldown ready and SpellEvent reaped.
- The GCD deadline is anchored by SpellCaster::AddGCD to the owning Map's current clock when available, matching Unit::Update expiry via Map::GetCurrentClockTime(). This resolves the simulator's roughly 57-year Map-minus-World clock offset. The test-only SpellEntry::StartRecoveryTime is at least real cast time + configured MapUpdateInterval + 1,500ms; the actual 1.5-second cast time and 30-Mana cost remain unchanged, and the exact original recovery-time value is restored and asserted.
- Trusted [#47056826695](https://github.com/tyrael9/core/actions/runs/47056826695) emitted the full F55g matrix with every flag 1, including failedGcdRetained=1, interruptedGcdReset=1 and recoveryTimeRestored=1. The same run passed F53b and F52g-C1 through C8, the all-one Test-map matrix, GDB inferior/wrapper exit 0 and aggregate Runtime PASS. Artifact [#15695717744](https://github.com/tyrael9/core/actions/runs/47056826695/artifacts/15695717744). PR-safe [#47056832939](https://github.com/tyrael9/core/actions/runs/47056832939) passed tests/build/syntax; private runtime was skipped by design.

This complements F54b's trusted real Succeeded HealReservation path and F55d's pure three-status listener matrix. F55g remains limited to this Lesser Heal Failed/Interrupted path; it does not grant positive timed-cast admission or production healer registration.

## F55h — HealReservation owner cleanup on death and source-Map departure (trusted Core runtime passed)

F55h extends F52g-C5/C6 with two additive Heal reservations for the same target: one owned by the Bot whose lifecycle ends and one owned by another Bot. The real Core death path reaches PartyBotAI::OnAliveStateChanged; the real source-Map removal path reaches PartyBotAI::OnMapLeave. Both paths must remove only the departing owner's Heal row and preserve the other Bot's same-target row.

Trusted push [#47067165024](https://github.com/tyrael9/core/actions/runs/47067165024) passed the mandatory F55h marker with all six flags equal to 1: deathRowsSeeded, deathOwnerReleased, deathOtherPreserved, mapLeaveRowsSeeded, mapLeaveOwnerReleased and mapLeaveOtherPreserved. The same Core-backed simulator reached Runtime PASS and GDB inferior/wrapper exit 0. Artifact [#15701445128](https://github.com/tyrael9/core/actions/runs/47067165024/artifacts/15701445128). PR-safe [#47067174674](https://github.com/tyrael9/core/actions/runs/47067174674) passed pure tests, report collector, Configure, full ARM64 / Vanilla 5875 build and harness syntax; private runtime was skipped by design.

This is owner-lifecycle evidence only. It does not authorize positive timed-cast admission, party-target healing or production healer registration.


## F55i — party wipe clears additive HealReservations (pure Engine regression)

`TestEncounterWipeClosesImmediatelyAndClearsReservations` now seeds two additive Heal reservations for target 78, owned by different healer GUIDs, with 35 and 45 points respectively. A partial online-party death must leave all three rows (the existing Target row plus both Heal rows) intact and preserve the 80-point Heal total. When every online roster member is dead, `ObserveEncounter` closes with `party_wipe`, clears all reservations and returns zero reserved Heal amount. Repeated wipe remains idempotent; a resurrected member alone does not reopen an encounter.

Pure PartyBotEngine tests passed in trusted push [#47070111820](https://github.com/tyrael9/core/actions/runs/47070111820) and PR-safe [#47070121288](https://github.com/tyrael9/core/actions/runs/47070121288). Trusted push completed the full ARM64 / Vanilla 5875 build and Core-backed simulator with aggregate Runtime PASS and GDB inferior/wrapper exit 0; artifact [#15700494490](https://github.com/tyrael9/core/actions/runs/47070111820/artifacts/15700494490). Matching PR-safe completed the full ARM64 build and harness syntax. F55i's own proof remains the pure Coordinator assertion; the successful aggregate Core simulator is a regression check, not a Core target-wipe callback fixture.


## F55j — target departure clears all owners' HealReservations (trusted Core runtime passed)

The existing real Core F52g-C7 target-departure fixture now seeds two additive Heal reservations for the same departing target, owned by different Bots, plus a separate Heal reservation owned by the same healer for another target. It verifies that the target Bot shares the source shard's coordinator, then removes that target Player through real source-Map `Map::Remove`. The target's `PartyBotAI::OnMapLeave` now calls `PartyCoordinator::ReleaseReservationsForTarget(leavingGuid)` before owner cleanup. The fixture requires every row targeting the departed Player to disappear, while the same healer's unrelated-target row survives; the original resurrection cast must still interrupt and its exact Resurrection reservation must still release.

Trusted push [#47073447560](https://github.com/tyrael9/core/actions/runs/47073447560) passed F55j with targetCoordinatorShared=1, rowsSeeded=1, targetRowsReleased=1 and unrelatedOwnerTargetRowPreserved=1. F52g-C7's other target-removal, terminal and restoration flags also passed. The full Linux ARM64 / Vanilla 5875 build, runner syntax, fixture-secret preflight and Core-backed simulator succeeded; GDB inferior/wrapper exit 0 and aggregate Runtime PASS. Artifact [#15704086829](https://github.com/tyrael9/core/actions/runs/47073447560/artifacts/15704086829). Matching PR-safe [#47073462167](https://github.com/tyrael9/core/actions/runs/47073462167) passed pure tests, report collector, Configure, full ARM64 / Vanilla 5875 build and harness syntax; secret-backed runtime skipped by design.

F55j proves the source-Map target-departure path, not every target invalidation mechanism. It adds no party-target or timed-cast permission and does not change the production healer-registration boundary.

## F55k — target death clears cross-owner HealReservations (trusted Core runtime passed)

The real F52g-C5 resurrection-caster death fixture now seeds a HealReservation owned by another Bot but targeting the caster who is about to die. That same other healer also owns a HealReservation for a different, still-valid target. The fixture drives the real Core death transition through `Player::KillPlayer`, which calls `PartyBotAI::OnAliveStateChanged(false)`. The callback clears reservations targeting the deceased member across owners before its existing owner-scoped cleanup. The test requires the dead-target reservation to disappear while the other healer's unrelated-target reservation survives.

Trusted push [#47075977627](https://github.com/tyrael9/core/actions/runs/47075977627) passed the mandatory F55k PASS marker with targetHealReservation=1, targetHealReleased=1 and unrelatedTargetHealPreserved=1. The full F52g-C5 matrix also passed: the resurrection cast started, Core interrupted it on caster death, the owner's rows were released, other-owner same-target work on a different target was preserved and no resurrection offer was created. The full ARM64 / Vanilla 5875 build, harness syntax, fixture-secret preflight and Core-backed simulator succeeded; GDB inferior/wrapper exit 0 and aggregate Runtime PASS. Artifact [#15703458760](https://github.com/tyrael9/core/actions/runs/47075977627/artifacts/15703458760). Matching PR-safe [#47075989179](https://github.com/tyrael9/core/actions/runs/47075989179) passed pure tests, report collector, Configure, full build and harness syntax; secret-backed runtime skipped by design.

F55k proves the in-world Bot-death target invalidation path only. It does not prove all target invalidation modes, explicit encounter teardown or timeout cleanup, and it does not authorize party-target/timed healing or production healer registration.


## F55l — per-owner HealReservation timeout and wrap-safe expiry (pure Engine regression)

F55l adds `TestHealReservationTimeoutPrunesPerOwnerAndHandlesClockWrap`. It seeds two additive Heal reservations for one target with distinct owners and deadlines (35 points expire at 1500ms; 45 points expire at 2500ms), plus a third reservation for a different target. The test verifies the aggregate is 80 immediately before the first deadline, drops to 45 at the inclusive first expiry without removing the second owner's row, then reaches zero at the second deadline while the unrelated target's reservation remains. A new healer can claim the released target after expiry. A separate coordinator case starts near `UINT32_MAX` and verifies a short future deadline across millisecond-clock wrap remains live before wrap and expires exactly at the wrapped deadline.

Pure PartyBotEngine tests passed in trusted push [#47078222169](https://github.com/tyrael9/core/actions/runs/47078222169) and PR-safe [#47078231923](https://github.com/tyrael9/core/actions/runs/47078231923). Trusted push also completed the full Linux ARM64 / Vanilla 5875 build and the Core-backed regression simulator; GDB inferior/wrapper both exited 0 and aggregate Runtime PASS. Artifact [#15706221288](https://github.com/tyrael9/core/actions/runs/47078222169/artifacts/15706221288). PR-safe passed the full ARM64 build and harness syntax; secret-backed runtime was skipped by design.

F55l proves pure Coordinator timeout/expiry semantics, including staggered owners and clock wrap. F55m adds pure Coordinator encounter-teardown coverage. F55n supplies a trusted Core no-terminal timeout/recovery fixture for one Priest Lesser Heal path, F55o adds a trusted Core integration proof for encounter teardown while that spell is pending, F55p covers live same-Map Group::RemoveMember, and F55q covers off-Map Map::Remove while the Group slot remains and no PartyBotAI leave callback runs; broader timeout/teardown and target-invalidation variants remain open.


## F55m — explicit encounter teardown releases in-flight HealReservations (pure Engine regression)

F55m adds `TestClosingEncounterClearsInFlightHealAndThreatReservations`. It seeds additive Heal reservations across multiple owners and targets plus a ThreatReservation, calls `CloseEncounter()`, and verifies that all in-flight Heal rows and the threat row are cleared. It then opens a successor encounter, seeds a new Heal reservation, and delivers a late terminal carrying the old encounter ID; the successor reservation must remain untouched. The test uses a stable local copy of `GetReservations()` for iterator pairing.

Trusted push [#47156412805](https://github.com/tyrael9/core/actions/runs/47156412805) passed pure PartyBotEngine tests, the read-only report collector, Configure, the full Linux ARM64 / Vanilla 5875 build, simulator harness syntax, fixture-secret preflight and the existing Core-backed simulator through aggregate Runtime PASS. Matching PR-safe [#47156426606](https://github.com/tyrael9/core/actions/runs/47156426606) passed pure tests, report collector, Configure, full build and harness syntax; private simulator runtime was skipped by design.

F55m proves `PartyCoordinator::CloseEncounter()` teardown semantics at the pure Engine layer. It is not a Core-backed encounter-teardown integration fixture and does not prove a missing Core spell-terminal timeout callback. Production behavior remains unchanged.

## F55n — Core pending-heal timeout and late terminal (trusted Core runtime validated)

F55n holds a real non-triggered Priest Lesser Heal rank 1 (2050) SpellEvent in PREPARING with its action-correlated HealReservation. The fixture advances only the Coordinator's reservation clock to the reservation deadline and verifies that no Core terminal has arrived while the real SpellEvent remains queued and PREPARING. After the old reservation expires, a different Bot successfully reserves the same recipient. The fixture then interrupts the original Core spell through `Player::InterruptSpell` and requires exactly one matching Interrupted terminal, preservation of the successor owner's HealReservation, unchanged recipient health/Mana, and normal SpellEvent reaping.

Trusted push [#47160527019](https://github.com/tyrael9/core/actions/runs/47160527019) passed pure PartyBotEngine tests, report collector, Configure, full Linux ARM64 / Vanilla 5875 build, simulator harness syntax and fixture-secret preflight. The Core-backed simulator emitted the F55n marker with `castAccepted=1`, `traceBound=1`, `noTerminalBeforeExpiry=1`, `reservationExpiredBeforeTerminal=1`, `spellStillPendingAfterExpiry=1`, `successorReservationCreated=1`, `lateTerminalMatched=1`, `successorReservationPreserved=1`, `noHealOrManaSpend=1`, `spellEventReaped=1` and `cleanup=1`; aggregate Runtime PASS followed, GDB inferior exit code and wrapper status were both 0. Artifact [#15753539970](https://github.com/tyrael9/core/actions/runs/47160527019/artifacts/15753539970). Matching PR-safe [#47160545671](https://github.com/tyrael9/core/actions/runs/47160545671) passed pure tests, report collector, Configure, full build and harness syntax; private runtime was skipped by design.

F55n is a trusted Core no-terminal timeout/recovery fixture for this named Priest direct-heal path. Its clock advancement is Coordinator-only and is not evidence that real-time server scheduling stalled or that arbitrary spell shapes are safe. It does not register production healer actions or relax the `m_timer > 0` veto.

## F55o — Core encounter teardown with a pending HealReservation (trusted Core runtime validated)

F55o starts a real non-triggered Priest Lesser Heal rank 1 (2050) while the old encounter is active and verifies that the root Spell is PREPARING, its Core SpellEvent is queued, and its action/encounter identity is bound. The fixture calls `PartyCoordinator::CloseEncounter()` before the Core spell terminates. It requires the old encounter to close and release its HealReservation while the real SpellEvent remains pending and no terminal has arrived. It then starts a successor encounter with a different encounter ID, allows another Bot to reserve the same recipient, and interrupts the original spell through Core. The late terminal must retain the old encounter ID and must not remove the successor encounter's reservation. Recipient health/Mana remain unchanged, the SpellEvent is reaped, and the successor encounter remains active.

Trusted push [#47199067002](https://github.com/tyrael9/core/actions/runs/47199067002) passed pure PartyBotEngine tests, the read-only report collector, Configure, the full Linux ARM64 / Vanilla 5875 build, simulator harness syntax and fixture-secret preflight. The Core-backed simulator emitted `castAccepted=1`, `traceBound=1`, `oldReservationSeeded=1`, `encounterClosed=1`, `oldReservationReleased=1`, `spellStillPendingAfterTeardown=1`, `successorEncounterStarted=1`, `successorReservationCreated=1`, `lateTerminalMatched=1`, `successorReservationPreserved=1`, `noHealOrManaSpend=1`, `spellEventReaped=1` and `cleanup=1`. Aggregate Runtime PASS followed; GDB inferior exit code and timeout-wrapper status were both 0. Artifact [#15772301295](https://github.com/tyrael9/core/actions/runs/47199067002/artifacts/15772301295). Matching PR-safe [#47199076378](https://github.com/tyrael9/core/actions/runs/47199076378) passed pure tests, report collector, Configure, full build and harness syntax; private simulator runtime was skipped by design.

F55o is a trusted Core integration proof for explicit encounter teardown with one pending Priest Lesser Heal path. It does not authorize production healer registration, change Legacy behavior or relax the `m_timer > 0` veto; broader spell shapes and teardown/target-invalidation variants remain separate work.

## F55p — live Group-member removal reconciles HealReservations (trusted Core runtime validated)

F55p adds `PartyCoordinator::ReconcileHealReservationsForMembers`, invoked by `PartySnapshotBuilder::GetOrBuild()` on the owning Map thread before returning even a still-fresh cached snapshot. The builder collects the live same-Map Group roster and removes only Heal reservations whose target or owner is no longer a current member. If rows are removed, the cached snapshot is invalidated and rebuilt. Non-Heal reservation types are preserved; an empty/unavailable roster is not treated as authoritative and causes no destructive cleanup.

The pure test `TestHealReservationRosterReconciliationRemovesDepartedTargetsAndOwners` verifies that a departed target and departed owner both invalidate Heal rows, a valid owner/target row remains, a non-Heal Target reservation remains, and an empty roster is a no-op. The trusted Core fixture seeds Heal rows owned by two different Bots for a Tank, plus a Heal row owned by that Tank for another target. It installs a fresh cached snapshot, removes the still-alive Tank from the real Core `Group::RemoveMember()` path while the Tank remains in World on the same Map/Instance, and calls `GetOrBuild()` inside the cache freshness window. The fixture requires the snapshot to be rebuilt without the departing Tank, both cross-owner target rows and the departing-owner row to be released, the unrelated target row to remain, and the Group roster to be restored before cleanup.

Trusted push [#47204017934](https://github.com/tyrael9/core/actions/runs/47204017934) passed pure PartyBotEngine tests, report collector, Configure, full Linux ARM64 / Vanilla 5875 build, simulator harness syntax and fixture-secret preflight. The Core runtime marker reported `rowsSeeded=1`, `removeSucceeded=1`, `memberStillLive=1`, `rosterRebuilt=1`, `targetRowsReleased=1`, `leavingOwnerRowsReleased=1`, `unrelatedTargetPreserved=1`, `groupRestored=1` and `cleanup=1`; aggregate Runtime PASS followed, with GDB inferior and wrapper exits both 0. Artifact [#15772614522](https://github.com/tyrael9/core/actions/runs/47204017934/artifacts/15772614522). Matching PR-safe [#47204031392](https://github.com/tyrael9/core/actions/runs/47204031392) passed pure tests, report collector, Configure, full build and harness syntax; private simulator runtime was skipped by design.

F55p proves the named same-Map Group-removal path only. It does not cover every Group disband/transfer/roster transition or other target-invalidaton mode; it preserves Map-thread Coordinator confinement and does not change production healer registration, the `m_timer > 0` veto or Legacy default.

## F55q — off-Map Group-member removal reconciles HealReservations (trusted Core runtime validated)

F55q exercises the removal path that F55p does not cover: a non-PartyBot human member leaves the current Map through real Map::Remove(player, false), but its Group member slot remains. The fixture requires the member to have no PartyBotAI, so no AI OnMapLeave cleanup can mask a missing roster reconciliation. It seeds two HealReservations owned by different Bots targeting the departing member, one HealReservation owned by the departing member targeting another party member, and an unrelated target reservation. With a fresh cached snapshot already installed, PartySnapshotBuilder::GetOrBuild() must rebuild the live same-Map Group roster inside the cache freshness window, omit the off-Map member, remove all target/owner rows tied to that member, and preserve the unrelated target. It then restores the player to the same Map/Group and verifies that all fixture reservations are cleaned.

Trusted push [#47213999342](https://github.com/tyrael9/core/actions/runs/47213999342) passed pure PartyBotEngine tests, report collector, Configure, full Linux ARM64 / Vanilla 5875 build, simulator harness syntax, fixture-secret preflight and Core-backed runtime. The F55q marker reported rowsSeeded=1, freshSnapshotBefore=1, mapRemoveSucceeded=1, memberStillGrouped=1, noPartyBotAI=1, rosterRebuilt=1, targetRowsReleased=1, leavingOwnerRowsReleased=1, unrelatedTargetPreserved=1, mapRestored=1, groupPreserved=1 and cleanup=1; the PASS marker followed, GDB inferior/wrapper both exited 0, and aggregate Runtime PASS followed. Artifact [#15778604646](https://github.com/tyrael9/core/actions/runs/47213999342/artifacts/15778604646). Matching PR-safe [#47214010640](https://github.com/tyrael9/core/actions/runs/47214010640) passed pure tests, report collector, Configure, full build and harness syntax; private simulator runtime was skipped by design.

F55q proves this named Map::Remove / retained Group-slot transition only. Group disband/transfer and other target-invalidation modes remain open; the test does not authorize production healer actions or change the m_timer > 0 veto or Legacy default.

## F56a — typed fail-closed effect-closure classifier (trusted CI/runtime regression passed)

Commits [`c77dacb`](https://github.com/tyrael9/core/commit/c77dacbd73ad7ae08834cc096f65727b9d9cad30) and [`329b002`](https://github.com/tyrael9/core/commit/329b0025f817e19926f80c322476d0c8ae421441) added `DirectHealEffectClosureRisk` categories for active AuraScript, hard-coded helpful proc, helpful-proc flags, configured SpellScript, TriggerSpell, TriggerMissile, Dummy and ScriptEffect. The existing estimator helpers retain their boolean fail-closed contract but derive it from the typed classifiers.

`TestDirectHealHelpfulProcRiskClassifier` now verifies individual AuraScript/proc/SpellScript/effect categories and combined independent bits; compile-time assertions cover all category mappings. PR-safe [#2434](https://github.com/tyrael9/core/actions/runs/46217030337) passed pure Engine tests, report collector, Configure, full ARM64 build and harness syntax. Trusted push [#2433](https://github.com/tyrael9/core/actions/runs/46217025980) passed the same checks plus the fixture-backed simulator, final Runtime PASS and normal GDB exit. Artifact [#15292975909](https://github.com/tyrael9/core/actions/runs/46217025980/artifacts/15292975909).

F56a does not claim callback/child closure and does not authorize a spell; it makes the remaining independent unknowns explicit and testable. Keep the Core `m_timer > 0` deferred-cast veto and no-production-healer-registration rule.

## F56b — shared Core AuraProc result/charge contract (trusted and PR CI passed)

The new `AuraProcResultContract.h` is consumed by both Core's `HandleTriggers` implementation and the standalone tests. It preserves Core's existing meanings of `SPELL_AURA_PROC_CANT_TRIGGER`, `SPELL_AURA_PROC_FAILED` and `SPELL_AURA_PROC_OK`, including `SPELL_ATTR_PROC_FAILURE_BURNS_CHARGE`. Tests cover charge retention/consumption for the relevant outcomes. Trusted push [#2443](https://github.com/tyrael9/core/actions/runs/46222634634) and PR-safe [#2444](https://github.com/tyrael9/core/actions/runs/46222638723) passed. No new cast shape is authorized.

## F56c — AuraScript callback/child-heal fixture (trusted runtime validated)

The first trusted attempt [#2455](https://github.com/tyrael9/core/actions/runs/46230394040) failed at runtime after the non-triggered Desperate Prayer Creature cast returned `SPELL_CAST_OK` without applying its Priest-only effect; the AuraScript callback and child heal therefore did not run.

Current HEAD [`75b25e7`](https://github.com/tyrael9/core/commit/75b25e7e2bcf3f6122c7e8cf8cdb199d394de5d7) calls Core `SpellCaster::ProcDamageAndSpell` with synthetic `ProcSystemArguments`, applies root effective healing via Core `DealHeal`, and lets AuraScript `OnProc` cast one real triggered Lesser Heal child. Mandatory assertions cover the attacker/recipient OnCheckProc split, one OnProc, no recursive child proc, positive root/child effective gains, exact combined healing and two hostile ThreatManager deltas. Only the fixture Creature's deferred proc queue is advanced.

PR-safe [#2462](https://github.com/tyrael9/core/actions/runs/46233416812) passed pure tests, report collector, Configure, ARM64 Server/Realm build and harness syntax; private runtime was skipped by design. Trusted push [#2461](https://github.com/tyrael9/core/actions/runs/46233412925) passed the full fixture-backed Core simulator, with `rootGain=380`, `childGain=51`, `totalGain=431`, one OnProc, correct attacker/recipient OnCheckProc split and exact `107.750/107.750` ThreatManager deltas. Final Runtime PASS and normal GDB exit; artifact [#15299357992](https://github.com/tyrael9/core/actions/runs/46233412925/artifacts/15299357992). The fixture is a Core callback-dispatch test with an explicitly synthetic root proc event; it is not natural Player spell-cast proc-generation coverage.

## F56d — real SpellScript factory/callback/rejection lifecycle (trusted runtime validated)

The simulator temporarily assigns a ScriptMgr entry to the real Vanilla Lesser Heal SpellEntry and creates actual SpellScript instances through Core. It requires two factory/OnInit calls and two OnCheckCast calls: the first cast is accepted and runs OnSuccessfulStart, OnCast, OnEffectExecute (effect index zero), OnHit, OnAfterHit and OnSuccessfulFinish exactly once; the second cast is rejected with SPELL_FAILED_BAD_TARGETS, applies no healing, and runs no success/effect callbacks. Core ScriptMgr slot and SpellEntry ScriptId restoration are mandatory.

Trusted push [#2467](https://github.com/tyrael9/core/actions/runs/46241413276) on a8bb948 passed full ARM64/Core runtime. F56d measured factory=2 init=2 check=2 acceptedCheck=1 rejectedCheck=1 start=1 onCast=1 effect=1 effect0=1 hit=1 afterHit=1 finish=1 acceptedResult=255 rejectedResult=10 healGain=55 rejectedHeal=0; all parity and restoration flags were 1. Final Runtime PASS and normal GDB exit; artifact [#15302591071](https://github.com/tyrael9/core/actions/runs/46241413276/artifacts/15302591071). PR-safe [#2468](https://github.com/tyrael9/core/actions/runs/46241416933) passed pure/build/syntax; private runtime skipped by design.

This is the exact tested Lesser Heal SpellScript behavior, not an authorization for other spells or arbitrary script code.

## F56e — Flash of Light ScriptEffect to child 19993 (trusted runtime validated)

Core's Flash of Light special branch is gated by the Paladin family and SpellIconID 242, calculates the heal plus any Libram modifier, then invokes triggered child spell 19993. The F56e fixture validates loaded data for Flash of Light rank 1 (19750) and child 19993, temporarily attaches a SpellScript to the exact child row, executes the real root ScriptEffect, and requires one child factory/init/effect/OnHit sequence, effective target healing, no positive flat spell-threat rows, per-hostile healer/caster threat, unchanged recipient threat entries, and exact ScriptMgr/SpellEntry restoration.

The first trusted push [#2469](https://github.com/tyrael9/core/actions/runs/46249822077) found an incorrect test lookup key (recipient rather than healer). The correction in [`c9a9c5d`](https://github.com/tyrael9/core/commit/c9a9c5dace9274097661c6e3683d709942c2f5ed) passed PR-safe [#2485](https://github.com/tyrael9/core/actions/runs/46251755527) and trusted push [#2484](https://github.com/tyrael9/core/actions/runs/46251750754). The trusted marker reported `healGain=70`, expected `17.500`, actual healer threat `17.500/17.500`, recipient threat delta `0.000/0.000`, `callbackParity=1`, `threatParity=1` and `scriptSlotRestored=1`; final Runtime PASS. Artifact [#15306502615](https://github.com/tyrael9/core/actions/runs/46251750754/artifacts/15306502615).

This closes only the rank-1 Flash of Light → 19993 path. Other ScriptEffect IDs, Holy Light and database `spell_scripts` dispatch remain fail-closed. No Paladin adapter or production action is enabled.

## F56f — natural Player-cast AuraScript proc generation (trusted runtime validated)

The fixture uses a real in-world Priest Player that knows Desperate Prayer (19236), plus the loaded AuraScript and Lesser Heal child SpellEntries. It attaches a temporary AuraScript to the Player's aura, creates two F56f-owned hostile ThreatManager references to the Player, and casts Desperate Prayer as a normal **non-triggered Player cast**. The reused Priest already has one hostile reference from the enclosing LOS fixture, so the complete live set in trusted run #2558 contained three references; the fixture enumerates the entire live HostileRefManager rather than assuming its two new hostiles are the whole denominator.

The Player is isolated from the Map active-object update list. SPELL_CAST_OK initially queues a real Core SpellEvent, so draining only UpdatePendingProcs is insufficient. Source/test HEAD e05f312 advances that Player's own Unit::Update twice, each by the configured proc delay plus 250 ms, allowing Core to execute the queued root spell before its natural helpful proc. The fixture is invoked from RunEngineCorePlayerHealLosSmokeTest using that LOS fixture's Priest/session; f56fPassed gates the LOS fixture's PASS, and playerHealLosPassed remains part of the aggregate Core map stage matrix.

The AuraScript callback rejects and counts attacker-side PROC_EX_CAST_END, accepting only the natural heal-impact proc. It requires one attacker-side and one recipient-side root OnCheckProc, exactly one OnProc, no recursive child proc check and one accepted triggered Lesser Heal child. After the two Player updates it requires !Player::IsNonMeleeSpellCasted(false), proving the root spell has left the Player's active non-melee cast slots.

Trusted push #2558 [passed](https://github.com/tyrael9/core/actions/runs/46321294472) the Core-backed simulator. Marker: rootCheck=2, castEndCheck=1, attackerCheck=1, recipientCheck=1, onProc=1, childCast=1, root/child gains=346/55, refs=3, hostileRefCoverage=1, allThreatRefsMatch=1, expectedPerReference=66.833, noPendingRootCast=1 and all cleanup/restoration flags=1. Final Runtime PASS and normal GDB exit were observed. Earlier #2556 failed only after GDB exit because a stale exact-string LOS matcher did not accept the appended F56f note; the stable-prefix correction in 9308b7b made #2558 green.

PR-safe PartyBot build #2559 [passed](https://github.com/tyrael9/core/actions/runs/46321301755) pure tests, report collector, Configure, full ARM64 / Vanilla 5875 build and runner syntax; private runtime was skipped as expected.

## F56g — natural Player-cast AuraScript child-heal fan-out to a second recipient (trusted runtime validated)

F56g extends the same real non-triggered Desperate Prayer (19236) Player cast and natural AuraScript OnProc callback to a second, distinct friendly Creature recipient. The fixture records the actual primary victim passed into OnProc, verifies two accepted triggered Lesser Heal (2050) children, measures their separate effective gains and confirms the exact recipient set: the healer Player and the second Creature.

Core's heal-assist path adds threat to the real caster/healer GUID, not the healed target GUID: Spell::DoAllEffectOnTarget calls the healed Unit's HostileRefManager::threatAssist with the real caster as its target. Two hostile actors are references on both recipients. The Player's complete ref set has three entries (the two shared hostiles plus one pre-existing reference); the second Creature's set has exactly the two shared references. Each shared hostile entry must equal the sum of the primary Player recipient's full-set heal-assist share and the secondary recipient's two-ref share. The Player-only third reference must equal only the primary component.

Trusted push #2564 [passed](https://github.com/tyrael9/core/actions/runs/46327490159) on 6e4e88f. F56f marker simultaneously passed with root/child gains=342/49, refs=3, expectedPerReference=65.167, secondaryExpectedPerReference=14.500, combinedExpectedOnSharedRefs=79.667 and actualThreat=79.667/79.667; noPendingRootCast and all cleanup flags=1. F56g marker: childCasts=2, primaryRecipient=1, secondaryRecipient=1, child gains=49/58, primary refs=3, primaryThreatParity=1, secondary refs=2, secondaryRefCoverage=1, secondaryExpectedPerReference=14.500, secondaryCombinedExpected=79.667, secondaryThreat=79.667/79.667, secondaryThreatParity=1, exactRecipientSet=1, noFlatThreat=1 and cleanup=1. Final aggregate Runtime PASS and normal GDB exit were observed; artifact [#15337230162](https://github.com/tyrael9/core/actions/runs/46327490159/artifacts/15337230162).

PR-safe PartyBot build #2565 [passed](https://github.com/tyrael9/core/actions/runs/46327495743) pure tests, report collector, Configure, full Linux ARM64 / Vanilla 5875 server+realm build and runner syntax. The PR context intentionally skipped fixture-secret preflight and Core-backed runtime.

This is a named, measured fixture graph, not generalized AuraScript/script closure or permission to whitelist arbitrary multi-recipient heals. Unknown effect graphs remain fail-closed; no healer action is production-registered.

F56f/F56g are narrow natural-proc and two-recipient fan-out proofs, not universal AuraScript/SpellScript/effect closure, not cast-time admission, and not authorization for a healer action.
## F57a — deferred cast-time veto regression (trusted runtime validated)

F57a adds a negative regression for the existing `Spell::prepare` guard that rejects deferred Engine heal effects when Core has resolved a nonzero cast timer. The guard remains unchanged; the fixture does not accept or authorize a cast-time heal.

The fixture borrows Vanilla Lesser Healing Wave rank 1 (spell 8004)'s live `CastingTimeIndex`, verifies its Player-resolved duration is exactly 1500ms, and temporarily copies that index onto the existing Desperate Prayer self-heal test row. It leaves the self-targeted spell effect/selector shape intact so the test isolates cast-time rejection. A real Player `CastSpell` then must return `SPELL_FAILED_ERROR` during prepare before the pre-impact authorization callback.

Required F57a assertions:
- Core resolves a 1500ms timer from the actual Vanilla spell timing row.
- Admission intent is observed once, pre-impact authorization is never called, and exactly one terminal callback reports Failed (not Interrupted).
- The generic current-spell slot is clear and any SpellEvent owned by this fixture is reaped through Core's update path.
- Health, mana, hostile threat, spell readiness/cooldown and GCD are unchanged by the rejected attempt.
- The test adapter, original health/mana and original `CastingTimeIndex` are restored; the fixture is a required part of the aggregate simulator gate.

CI status: trusted push [#2574](https://github.com/tyrael9/core/actions/runs/46332493536) completed successfully, including pure Engine tests, report-collector tests, Configure, full Linux ARM64 / Vanilla 5875 server+realm build, simulator-runner syntax and the Core-backed simulator. The trusted runtime step passed; the aggregate simulator reached `Runtime PASS` and GDB exited normally. PR-safe [#2575](https://github.com/tyrael9/core/actions/runs/46332498510) also passed the build/test/syntax path and intentionally skipped fixture-secret preflight and Core-backed runtime.

F57a is closed as a negative regression of the current `m_timer > 0` veto. It does not permit timed healing. Positive timed-cast admission and live recipient/threat revalidation remain open. F54b proves one real Succeeded HealReservation path; F55g proves the named Lesser Heal Failed/Interrupted Mana/GCD/cooldown outcomes; F55h proves owner-only cleanup on Bot death/source-Map departure; F55i proves pure-engine party-wipe cleanup; F55j proves cross-owner cleanup for a real source-Map target departure; F55k proves cross-owner cleanup for an in-world Bot-death target; and F55l proves pure per-owner timeout/clock-wrap semantics. Other target-invalidation modes, explicit encounter teardown and a trusted Core no-terminal timeout fixture remain separate H3 work. Do not dispatch Shaman LHW or register a healer action.

## F58a — survival-first healer target priority (pure policy)

F58a adds `HealerSurvivalPolicy.h` as a separate deterministic ranker over explicit, value-only per-target assessments. The policy accepts configured critical/tank-safety floors, effective health, uncovered deficit, the selected spell's heal-arrival time, optional complete projected health at arrival, and an explicitly-valid time-to-death value.

Pure tests cover emergency-over-tank ordering, earliest known death, tank-safety-over-routine ordering, normalized health across different max-health pools, incomplete forecast handling, deterministic ties and invalid-input rejection. Emergency non-tank rescue overrides non-emergency tank safety; Tank/Main Tank is not a hard first rule. Unknown time-to-death is not compared with a default zero arrival: `healArrivalKnown` is mandatory for the TTD rescue-deadline check, and a complete arrival-health forecast without that flag is rejected. The projected arrival HP is defined before this candidate heal lands.

CI validation: PR-safe [#46350698026](https://github.com/tyrael9/core/actions/runs/46350698026) passed pure Engine tests, report collector, Configure, full ARM64 / Vanilla 5875 build and runner syntax. Trusted push [#46350692518](https://github.com/tyrael9/core/actions/runs/46350692518) passed the same stages plus fixture-secret preflight and aggregate Core-backed simulator `Runtime PASS` with normal GDB exit. Artifact: [#15346895112](https://github.com/tyrael9/core/actions/runs/46350692518/artifacts/15346895112). The aggregate simulator does not directly invoke this new pure selector; its own behavior is covered by pure tests and compile validation.

**Boundary:** F58a is a pure policy primitive only. It does not add hostile damage prediction to `PartySnapshotBuilder`, calculate time-to-death, choose/dispatch a spell, bypass the current hard threat budget, or register a healer action. The current runtime target picker remains unchanged until a trusted damage-input producer, spell landing forecast and Core revalidation path exist.
## F58b — bounded actual-damage event history

The `PartyCoordinator` event window is tested for: active-encounter-only recording; exact target/attacker/actual-health-delta/spell/type/time fields; valid complete empty windows; rejection of an undersized/overlong interval; invalid and unattributed damage creating a completeness gap; encounter-close/start isolation; bounded 128-event overflow and recovery when the dropped interval ages outside the query window; uint32 clock wrap; and `GetExisting` returning only a live registry entry without creating one.

The production hook in `Unit::DealDamage` records only after actual health changes and uses the HP delta, not the incoming damage parameter. It shares the active Group/Map/Instance coordinator; Battleground/group-zero and missing coordinator cases are skipped without allocation. Human and Bot Players are covered; the existing Bot diagnostic callback remains.

The Core-backed F14 fixture was extended to prove the live hook reaches the shared registry coordinator even when the ordinary grouped victim has no `PlayerAI`. It temporarily clears the victim's AI pointer, calls real hostile Creature `Unit::DealDamage`, restores the pointer, and verifies exact target/attacker identity, actual HP delta, before/after health, spell ID, damage type and timestamp. The runtime diagnostic requires `victimNoAI=1 coordinator=1 encounterActive=1 eventWindowComplete=1 eventCount=1 damageObserved=1 healthDamage=100 healthRecord=1 deathRecord=1 resurrectionRecord=1`. The simulator runner requires both the legacy F14 non-PlayerBots health/death/resurrection marker (including its member GUID) and the new F58b no-PlayerAI marker; it then requires aggregate `Runtime PASS`.

Validation: trusted push [#46369907396](https://github.com/tyrael9/core/actions/runs/46369907396) passed pure Engine tests, report collector, Configure, full Linux ARM64 / Vanilla 5875 build, harness syntax, secret preflight and Core-backed simulator. Both F14 and F58b markers were emitted, GDB exited normally and aggregate `Runtime PASS` was reached. Artifact [#15353544180](https://github.com/tyrael9/core/actions/runs/46369907396/artifacts/15353544180). PR-safe [#46369913804](https://github.com/tyrael9/core/actions/runs/46369913804) passed pure tests, report collector, Configure, full ARM64 / Vanilla 5875 build and runner syntax; private runtime was skipped by design.

**Boundary:** F58b proves historical actual HP-loss capture only. It does not calculate TTD, infer future damage, wire the survival-first selector into production selection or enable healer behavior. Missing/incomplete records remain Unknown.

## F58c — current hostile-source closure (trusted Core runtime validated)

Implementation commit [04604c4](https://github.com/tyrael9/core/commit/04604c4f5a2fde4fc0d9b99b98828654c245e089) adds HostileDamageSourcePolicy.h, shard identity (groupId/mapId/instanceId) to ObservedDamageEvent, and PartySnapshot.hostilesComplete. PartyCoordinator stamps the active encounter shard and filters cross-shard rows; PartySnapshotBuilder marks hostile collection incomplete when it encounters invalid, unresolved or foreign source data.

AssessObservedDamageSourceClosure requires a fresh same-shard snapshot, complete hostile enumeration, a live same-shard target, unique live current hostiles still targeting that target, and the configured minimum (default two) of fresh samples at distinct timestamps from every source. Fresh events must be well-formed and map to that exact current source set. Failures return typed reasons and clear partial assessment data. This is a source-set completeness gate, not a damage-rate/TTD estimator.

Pure test TestObservedDamageSourceClosureRequiresCompleteCurrentHostileSet covers the positive two-hostile/two-sample case and rejects incomplete collection, missing/new/switched sources, same-time/stale samples, foreign shard, stale/missing/dead target/hostile, duplicate GUID, malformed HP delta and invalid configuration.

The trusted Core simulator fixture in CoreCombatSimulator.cpp exercises the real snapshot builder and shared coordinator in a five-Player Group scene. Two live hostile Creatures already targeting the same member each deliver two real Unit::DealDamage hits; the fixture requires a complete snapshot, four fresh events and a closed assessment with two samples per source. It also mutates a snapshot to hostilesComplete=false and injects a foreign attacker, requiring IncompleteHostileSet and ForeignObservedSource rejection. tools/partybot-simulator/run-ci.sh requires the dedicated F58c PASS marker.

Validation on head 7004021a: trusted push [#46385784535](https://github.com/tyrael9/core/actions/runs/46385784535) passed pure Engine tests, report collector, Configure, full Linux ARM64 / Vanilla 5875 build, simulator harness syntax, fixture-secret preflight and Core-backed simulator. The live diagnostic was liveHits=1 snapshotBuilt=1 hostilesComplete=1 liveSources=2 events=4 eventWindowComplete=1 closed=1 source0Samples=2 source1Samples=2 incompleteRejected=1 foreignSourceRejected=1; the dedicated F58c marker appeared, GDB exited normally and aggregate Runtime PASS followed. Artifact [#15360269537](https://github.com/tyrael9/core/actions/runs/46385784535/artifacts/15360269537). PR-safe [#46385795471](https://github.com/tyrael9/core/actions/runs/46385795471) passed pure tests, report collector, Configure, full build and runner syntax; private runtime skipped by design.

**Evidence boundary:** this validates the tested two-source same-shard closure and two fail-closed negatives. It does not prove arbitrary spell/DoT coverage, predict future hits, estimate a mitigation-aware damage rate or calculate TTD. Keep production healing unchanged until those separate models and all admission/effect/resource gates pass.
## F58d — conservative melee pressure rate and conditional TTD lower bound (trusted Core runtime validated)

Implementation head [8b3ac71](https://github.com/tyrael9/core/commit/8b3ac7166b98abe6aa84eada776c549fac51b1db) adds ObservedDamageRatePolicy.h and optional CleanDamage fields to ObservedDamageEvent. The Unit::DealDamage post-health-change observer records these components only for DIRECT_DAMAGE with a non-null Core CleanDamage pointer and non-negative resist. Missing mitigation data remains explicitly unknown.

Pure test TestObservedDamageRateRequiresTwoCompleteMeleeWindows verifies two current hostile sources across two age bands, per-source ceiling-rounded pressure rates, summed pressure and current-HP lower-bound arithmetic. Negative cases reject a missing source/window sample, insufficient sample span, DOT, SPELL_DIRECT_DAMAGE, nonzero spell ID, missing CleanDamage evidence, foreign source, short configuration window and stale snapshot. The pure test is registered in PartyBotEngineTests.cpp and passed in trusted and PR-safe runs.

The trusted fixture runs after the existing F54n/F55f healer regressions. It creates two new hostile Creatures, starts a fresh coordinator encounter, applies eight real Unit::DealDamage calls (four per source) with explicit known CleanDamage values, copies coordinator history, builds a fresh Core snapshot, then restores DPS health, closes the encounter and destroys both actors. This exercises the production observer and cleanup lifecycle, but the supplied CleanDamage values do not constitute a natural weapon-roll/armor/crit test.

Runtime validation on head 8b3ac71: trusted push [#46459311478](https://github.com/tyrael9/core/actions/runs/46459311478) passed pure tests, report collector, Configure, full Linux ARM64 / Vanilla 5875 build, harness syntax, fixture-secret preflight and Core-backed simulator. F58d diagnostic: complete=1, samples=8, mitigationSamples=8, sources=2, source0PerSecond=320, source1PerSecond=320, totalPerSecond=640, health=1517, ttdLowerBoundMs=2370, dotRejected=1, missingMitigationRejected=1, actorsCreated=1, actorsCleaned=1. F58c also passed with two current sources/four samples each and incomplete/foreign negatives. F54n passed with livePreflight=1 and uniqueHostiles=2; F55f matched actual 57.000 threat on all three references. The F58c/F58d runner markers appeared, GDB exited normally and aggregate Runtime PASS followed. Artifact [#15399296377](https://github.com/tyrael9/core/actions/runs/46459311478/artifacts/15399296377). PR-safe [#46459331804](https://github.com/tyrael9/core/actions/runs/46459331804) passed pure tests, report collector, Configure, full build and runner syntax; private runtime skipped by design.

**Evidence boundary:** F58d covers only the tested ordinary melee DIRECT_DAMAGE path. It rejects DoT, direct spells and missing CleanDamage metadata; it does not predict arbitrary damage mechanics, natural attack-table outcomes, future source changes or future healing/absorbs. ttdLowerBoundMs is a conditional diagnostic under the observed sample regime, not a guaranteed death deadline and not an input to production healer selection.

## F58e — natural Vanilla melee outcome and armor validation (trusted Core runtime validated)

Implementation commit [1d86795](https://github.com/tyrael9/core/commit/1d867956583e56ddc8a46c30770a12201b5efc9f) adds `NaturalMeleeDamageSimulator.cpp`, declares the fixture in `CoreCombatSimulator.h`, adds it to the game target and runs it from the opt-in mangosd simulator chain. The fixture selects a loaded Creature template but excludes special cases `CREATURE_STATIC_FLAG_NO_DEFENSE`, `CREATURE_STATIC_FLAG_2_NO_CRUSHING_BLOWS` and `CREATURE_FLAG_EXTRA_ALWAYS_CRUSH`; this avoids accidentally treating a no-defense/always-crush training template as a representative attack-table target.

The fixture directly samples `Unit::CalculateMeleeDamage(victim, 0, &damageInfo, BASE_ATTACK)` and reads Core's `CalcDamageInfo.hitOutCome`, critical/glancing/crushing hit flags, blocked amount, total damage and CleanDamage. It does not inject a CleanDamage record. Equal-level Creature attacks sample ordinary Normal/Crit/Block, a level-63 Creature against a level-60 target samples Crushing, and a level-50 Player against a level-60 Creature samples Glancing. Armor is compared across 512 normal-hit samples at zero armor and 512 at 12,000 armor. Landed Creature results are applied with `Unit::DealMeleeDamage` and verified against actual victim HP.

Trusted push [#46503429080](https://github.com/tyrael9/core/actions/runs/46503429080) passed pure PartyBotEngine tests, report collector, Configure, full Linux ARM64 / Vanilla 5875 build, runner syntax, fixture-secret preflight and the Core-backed simulator. Runtime marker:
`armor=1 normal=1559 crit=101 block=97 blocked=3201 crushing=301 glancing=817 other=0 playerReady=1 appliedHits=1757 hpLoss=88653 armorAvg=49.58/14.96 armorCleanAvg=34.15`.
The armor comparison reduced average normal damage from 49.58 to 14.96, with 34.15 average physical mitigation; the landed Creature path applied 1,757 hits for 88,653 total HP loss. Artifact [#15420415657](https://github.com/tyrael9/core/actions/runs/46503429080/artifacts/15420415657). Matching PR-safe [#46503442691](https://github.com/tyrael9/core/actions/runs/46503442691) passed pure tests, report collector, Configure, full build and runner syntax; private runtime skipped by design. Generic CI Build was skipped by the branch-specific workflow exclusion, not failed.

**Evidence boundary:** this is a controlled Core melee-resolution test, not proof of the full timed auto-attack scheduler or every creature template. Weapon base damage is a controlled fixture input; outcome rolls, armor mitigation and final landed damage are calculated by Core. F58e does not connect the resulting observations to F58d's rate estimator or F58a, and does not validate spell-direct, DoT, source/target/mechanism transitions or heal-arrival timing. No production behavior is changed.


## F58f — spell-direct damage evidence (trusted Core runtime validated)

The Vanilla 5875 direct-spell path remains distinct from the F58e natural melee path. `Spell::DoAllEffectOnTarget` calculates the spell, applies `CalculateAbsorbResistBlock` and forwards to `SpellCaster::DealSpellDamage`; that method calls `Unit::DealDamage` with `SPELL_DIRECT_DAMAGE` and a `CleanDamage` whose physical `damage` field is zero but whose absorb/resist fields carry the spell mitigation result.

The observer stores spell mitigation in three dedicated value fields on `ObservedDamageEvent`: `spellAbsorbedAmount`, `spellResistedAmount` and `spellMitigationDetailsKnown`. The existing `physicalMitigationAmount`, `absorbedAmount`, `resistedAmount` and `mitigationDetailsKnown` remain specific to ordinary melee `DIRECT_DAMAGE`; spell-direct samples must not be relabeled as armor mitigation.

The F58f Core fixture runs from the opt-in natural Player-cast simulator. That simulator's Priest is initially ungrouped, so the fixture now creates and registers a temporary real one-member Core Group around the same live Player, opens a fresh Group/Map/Instance coordinator encounter, applies a real Power Word: Shield, then has a hostile Core Creature perform the real Shadow Bolt rank-10 (25307) cast. It requires `SPELL_DIRECT_DAMAGE`, exact attacker/target/spell identity, positive actual health loss, positive spell absorb, explicit known spell mitigation, and no physical mitigation metadata. It reads the stored event back from bounded coordinator history, removes the temporary shield and Creature, restores Player health, disbands/removes the temporary Group, and verifies the Player is ungrouped again.

Pure Engine tests verify that the new fields survive coordinator history and that a spell-direct event carrying complete spell absorb/resist evidence is still rejected by `AssessObservedDamageRate` as `UnsupportedDamageMechanic`. Thus F58d remains melee-only and no TTD estimator input has been broadened.

**Trusted validation:** push [#46544491009](https://github.com/tyrael9/core/actions/runs/46544491009) passed the full Linux ARM64 / Vanilla 5875 build and Core-backed simulator. The F58f marker recorded `castResult=255 spellId=25307 damageType=1 hpLoss=476 absorbed=48 resisted=0 matched=1 spellMitigationKnown=1 physicalMitigationKnown=0 coordinator=1 eventCount=1 cleanup=1 spellAttempts=2 pendingBeforeUpdate=0 groupBindingsRestored=1 instanceBindingsRestored=1 instanceValidityRestored=1`; this is a real Core Shadow Bolt event with spell-specific absorb evidence and no physical-melee mitigation claim. F58e emitted positive Normal/Crit/Block/Crushing/Glancing and landed-damage samples. The independent F56f natural AuraScript proc passed, and the chained Player-heal LOS regression reported `f56fNaturalProc=1`, `losRestored=1`, `cleanup=1`. The Test-map stage matrix contained only `1` values, all five top-level simulator gates returned success, Master/GDB/wrapper exit codes were `0`, and the log ended with aggregate `Runtime PASS`. Matching PR-safe [#46544499786](https://github.com/tyrael9/core/actions/runs/46544499786) passed tests, report collector, full build and runner syntax.

The fixture creates/registers a temporary real one-member Group around the same in-world Player and restores its original Group state, all instance bindings and `m_instanceValid` before releasing the temporary Group. A real Shadow Bolt cast is attempted through Core; the fixture only advances `attacker->Unit::Update(4000u, 4000u)` while the cast is pending, never virtual `Creature::Update`, so unrelated Creature AI melee cannot contaminate the spell sample. Up to 16 natural Core casts are allowed to obtain a non-miss result; no damage, CleanDamage or observation is injected. The runner still requires positive HP loss, positive spell absorb, exact spell-direct type/source/target/spell match, physical mitigation unknown and complete cleanup.

**Safety:** no F58a integration, no healer action registration, no change to `m_timer > 0`, and no DoT support in F58f.

## F58g — first natural periodic-damage observation slice (trusted Core runtime validated)

The Core audit established the relevant update path: `Aura::Update` advances `m_periodicTimer`; when it expires Core increments `m_periodicTick` and calls `Aura::PeriodicTick`. For `SPELL_AURA_PERIODIC_DAMAGE`, Core resolves the live caster, calculates the tick, applies school absorb/resist and passes the resulting `CleanDamage` to `Unit::DealDamage(..., DOT, ...)`. `Aura::Refresh` resets the tick counter and recalculates timing/amount, so refresh/reapplication is a new observation regime.

### Implemented first slice

- `ObservedDamageEvent` now has independent periodic absorb/resist fields. `Unit::DealDamage` fills them only for a successful post-health-change `DOT` event with Core `CleanDamage`; the physical melee and spell-direct evidence fields remain separate.
- `PeriodicDamageObservationPolicy.h` is a Core-pointer-free value contract. It requires one finite, live, caster-resolved, non-scripted, non-area `SPELL_AURA_PERIODIC_DAMAGE` Aura and reconciles its exact spell/caster/target/group/map/instance identity, application time, remaining duration, tick counter, next-tick timer and cadence against every copied event.
- `NaturalPeriodicDamageSimulator.cpp` adds a real Core fixture for Vanilla Shadow Word: Pain rank 8 (spell **10894**): a hostile Creature casts it on a grouped Player protected by a real Power Word: Shield; the fixture advances the target's Core Unit update path twice, then compares the live Aura counters/timers with the two actual `DOT` health-change events. It restores Player health, shield/Aura state, temporary Creature/Group state and instance bindings.
- The runner now requires exactly two observed ticks, the selected spell ID, complete history, cleanup, and positive HP loss/period/absorb before it emits the F58g PASS marker. The fixture is chained after F58f in the opt-in Core simulator.

### Pure-policy rejection coverage

The pure test accepts a matching two-tick window and rejects incomplete history, missing/unresolved caster, scripted/area/wrong Aura shape, unknown duration or period, overlapping same-spell applications, refreshed/reapplied Auras, tick counter reset, duplicate timestamps, cadence mismatch, caster or shard drift, missing periodic mitigation evidence and event/tick count mismatch. The policy intentionally uses the scalar `DOT=2` value corresponding to Core's `DamageEffectType::DOT`, so the standalone pure test does not need the Core `SharedDefines.h` include path.

### Trusted CI result

The earlier trusted attempts [#46574590820](https://github.com/tyrael9/core/actions/runs/46574590820) exposed that F58f's Power Word: Shield setup left its real secondary Weakened Soul Aura (spell 6788), so the following F58g shield cast was rejected with `SPELL_FAILED_TARGET_AURASTATE`. This was a fixture teardown defect, not a DoT-observation failure. F58f now snapshots and restores the pre-existing Weakened Soul state via [6d002f4](https://github.com/tyrael9/core/commit/6d002f4b729b72d7fbb073989f99cb0769b02999), with mandatory runner assertions in [d244ffc](https://github.com/tyrael9/core/commit/d244ffcf46ab63b214b52322d8d4dc8c3defce80). F58g applies the same fail-closed cleanup contract through [0975f68](https://github.com/tyrael9/core/commit/0975f686f80ad497a583bfe3476ef05f29df42f2), enforced by [dedc148](https://github.com/tyrael9/core/commit/dedc148ea3ba047bea677c1b129f133783c6bada).

Trusted push [#46585479160](https://github.com/tyrael9/core/actions/runs/46585479160) passed pure tests, report collector, Configure, the full Linux ARM64 / Vanilla 5875 Server/Realm build, simulator harness syntax, fixture-secret preflight and the Core-backed simulator. The F58f marker recorded `castResult=255`, `hpLoss=483`, `absorbed=48`, `weakenedSoulBefore=0` and `weakenedSoulRestored=1`. F58g recorded `spellId=10894`, `periodMs=3000`, `ticksBefore=0`, `ticksAfter=2`, `events=2`, `hpLoss=236`, `absorbed=48`, `historyComplete=1`, `cleanup=1`, `weakenedSoulBefore=0` and `weakenedSoulRestored=1`; PWS and SW:P both returned `SPELL_CAST_OK`, and the real Aura cadence/timer and exact caster/target/shard identity reconciled. The Test-map stage matrix passed, all five top-level simulator results passed and the log ended with aggregate `Runtime PASS`. PR-safe [#46585484338](https://github.com/tyrael9/core/actions/runs/46585484338) passed pure tests, report collector, Configure, full ARM64 build and harness syntax; secret-backed runtime was skipped by design.

The most recent HEAD's documentation-only push/PR checks [#46585643877](https://github.com/tyrael9/core/actions/runs/46585643877) / [#46585652108](https://github.com/tyrael9/core/actions/runs/46585652108) also passed their documentation validation; the ARM64 job was correctly skipped because those commits changed documentation only.

**Boundary:** this is one simple, non-scripted periodic-damage spell shape, not a general DoT forecast. It does not admit DOT into F58d, handle periodic leech/percent-health/area/weapon-based/ramping damage, merge overlapping caster sources, infer future ticks through refreshes, or invalidate all attacker/target/mechanism regime changes. Keep unknown mechanics Unknown; F58a remains disconnected, healer actions remain unregistered, and the Core `m_timer > 0` deferred-cast veto remains unchanged.

## F58h — per-source recent-sample freshness guard (trusted CI validated; pure-policy scope)

F58h adds `maximumNewestSampleAgeMs=2000` to `ObservedDamageRateConfig`. After source closure and both per-source age-band rate calculations succeed, every current hostile must have a recent-window sample no older than this threshold; otherwise `AssessObservedDamageRate` rejects with `StaleRecentWindow`. A zero threshold or one greater than half the total observation window is invalid configuration and fails closed.

The pure regression intentionally preserves all F58d source-closure, sample-count and minimum-span requirements while placing the two samples in each recent window at ages 4,000ms and 3,000ms. Both windows are structurally valid, but the newest sample is too old and must reject as `StaleRecentWindow`. A separate test sets the configured freshness age above half the window and requires `InvalidConfig`. Implementation [66f6c22](https://github.com/tyrael9/core/commit/66f6c22ba2d030e7dff34db1df03706343188a9) and tests [6725f93](https://github.com/tyrael9/core/commit/6725f9303aada387ed00aa86d535efa4636bd9ae) are committed.

Trusted push [#46589252796](https://github.com/tyrael9/core/actions/runs/46589252796) passed pure tests, report collector, Configure, full Linux ARM64 / Vanilla 5875 build, simulator harness syntax, fixture-secret preflight and the existing Core-backed simulator. PR-safe [#46589258379](https://github.com/tyrael9/core/actions/runs/46589258379) passed its public validation. This confirms the pure policy and build integration; the existing Core run re-exercised F58d, but did not add a separate natural-source stale-sample runtime marker.

**Boundary:** this guard rejects stale recent melee-rate evidence. It does not identify why a source went quiet, detect attacker/target/mechanism transitions, combine spell-direct or periodic events into F58d, or authorize production healing.

## F58i — encounter-wide hostile target-switch invalidation (trusted Core runtime validated)

The target-filtered history API was insufficient for transition detection: after a current hostile hit another Group member and then returned to the assessed member, the earlier off-target event could not be seen by a target-filtered copy. `PartyCoordinator::CopyRecentEncounterObservedDamageEvents` now returns the bounded encounter window across all targets while retaining the same encounter-active, incomplete-history, age-wrap, shard and event-integrity gates.

Pure tests verify:
- encounter-wide history contains events for multiple targets, while target-filtered copies remain isolated;
- a currently enumerated hostile that hit another party member during the window makes source closure reject with `TargetChangedDuringWindow`;
- the F58d rate policy propagates the same source-closure rejection;
- an unrelated, non-current attacker hitting a different Group member does not contaminate the selected target's estimate.

The pure tests and first full build passed trusted [#46594902266](https://github.com/tyrael9/core/actions/runs/46594902266) and PR-safe [#46594912849](https://github.com/tyrael9/core/actions/runs/46594912849). The new simulator now uses encounter-wide history for F58c/F58d and has a mandatory real Core scenario: a live hostile switches from the assessed DPS Player to the healer, applies real `Unit::DealDamage`, returns to DPS and lands another real hit. A freshly rebuilt Core snapshot confirms the current victim is DPS; encounter-wide history retains the healer hit; both `AssessObservedDamageSourceClosure` and `AssessObservedDamageRate` reject with `TargetChangedDuringWindow`.

Trusted push [#46601366907](https://github.com/tyrael9/core/actions/runs/46601366907) passed the full ARM64 / Vanilla 5875 pipeline and dedicated Core-backed fixture. F58i reported `sourceSwitchedAway=1`, `otherTargetHit=1`, `sourceReturned=1`, `returnHit=1`, `eventHistoryComplete=1`, `switchedTargetEvent=1`, `currentTargetRestored=1`, `closureRejected=1` and `rateRejected=1`; the same run retained the F58d baseline (`samples=8`, `mitigationSamples=8`, `sources=2`, `320/320`, `640/s`, HP `1517`, lower bound `2370ms`, DoT/missing-mitigation rejects and actor cleanup). GDB inferior and wrapper both exited `0`, the F58i runner marker passed and aggregate `Runtime PASS` followed. PR-safe [#46601373214](https://github.com/tyrael9/core/actions/runs/46601373214) passed pure tests, report collector, Configure, full ARM64 build and harness syntax; secret-backed runtime was skipped by design.

This closes the tested target-switch path only. It does not prove all threat-list transitions, source replacement/despawn, damage-mechanism changes, future damage schedules or production healer selection.

## F58j — same-source mixed melee / spell-direct regime rejection (trusted Core runtime validated)

F58j tests a source/mechanism regime transition that F58d must not average together. After the same current hostile has contributed ordinary melee samples to the DPS target, the fixture asks that live Creature to cast real Shadow Bolt (spell 686) at that same target. Both source-closure and rate assessments consume the same complete encounter-wide event vector. Source closure must remain complete, while `AssessObservedDamageRate` rejects the mixed melee/spell-direct window with `UnsupportedDamageMechanic`.

The scenario uses real Core `Creature::CastSpell` and advances the caster's `Unit::Update` event clock so the normal projectile/damage path completes. `PartyCoordinator::CopyRecentEncounterObservedDamageEvents` must return the real attributed spell-damage observation, alongside the same hostile's preceding melee events. No target-filtered substitute vector is passed to the policies.

Trusted push [#46604626595](https://github.com/tyrael9/core/actions/runs/46604626595) passed the full ARM64 / Vanilla 5875 build and Core-backed simulator. The exact marker recorded `castAccepted=1 hpLoss=16 sameSourceMeleeSamples=4 eventHistoryComplete=1 directSpellEvent=1 sourceClosureComplete=1 mixedMechanismRejected=1`; the runner F58j gate passed, GDB inferior and wrapper exited `0`, and aggregate `Runtime PASS` followed. Artifact [#15466325299](https://github.com/tyrael9/core/actions/runs/46604626595/artifacts/15466325299). PR-safe [#46604634921](https://github.com/tyrael9/core/actions/runs/46604634921) passed pure tests, report collector, Configure, full ARM64 build and harness syntax; secret-backed runtime was skipped by design.

**Boundary:** F58j proves one same-source, same-target melee-to-Shadow-Bolt transition. It does not add Shadow Bolt or other spell damage to the melee rate, create a per-source spell pressure model, combine F58f/F58g evidence into F58d, or validate all mechanism/target transitions. The intended mixed-window result is `UnsupportedDamageMechanic`; F58a remains disconnected.

## F58k — per-source adjacent-window rate stability fence (pure policy)

The pure melee-rate policy now requires each current hostile's two adjacent observation-window rates to remain within a configurable ratio. The default maximum is 3:1 (`maximumAdjacentWindowRateRatioBasisPoints=30000`), with configuration constrained to 1:1–10:1. The comparison is performed independently per source; a stable second hostile cannot mask one source's unstable rate. A violation returns `UnstableSourceRate` and fails closed.

The regression extends `TestObservedDamageRateRequiresTwoCompleteMeleeWindows`: it preserves the two-source/eight-event baseline, changes only one source's recent-window damage so its per-source rate exceeds the cap, and requires source closure to remain complete while the rate assessment rejects. It also asserts that partial source rates and the TTD lower bound are cleared, and that a ratio below 1:1 is invalid configuration.

This is a pure-policy gate only. It is not a natural Core burst/quieting fixture, statistical confidence interval or future-damage schedule, and is not connected to production healer selection. Trusted push [#46608893818](https://github.com/tyrael9/core/actions/runs/46608893818) passed `PartyBotEngine tests passed`, the read-only report collector, Configure, full ARM64 / Vanilla 5875 build, harness syntax, fixture-secret preflight and the Core-backed simulator. The simulator revalidated F58d's `samples=8 mitigationSamples=8 sources=2 source0PerSecond=320 source1PerSecond=320 totalPerSecond=640 health=1517 ttdLowerBoundMs=2370` baseline, the F58i target-switch marker and the F58j mixed-mechanism marker; `World::GetExitCode()=0`, GDB inferior/wrapper exit 0 and aggregate `Runtime PASS` followed. Artifact [#15466878916](https://github.com/tyrael9/core/actions/runs/46608893818/artifacts/15466878916). PR-safe [#46608901968](https://github.com/tyrael9/core/actions/runs/46608901968) passed pure tests, report collector, Configure, full build and harness syntax; its secret-backed runtime was skipped by design. The runtime run does not claim a new F58k-specific natural-burst marker.

## F58l — source-set churn rejection contract (pure policy)

The source-closure policy now names two failure classes explicitly while retaining the original enum spellings as compatibility aliases:

- SourceSetChangedDuringWindow: target-facing samples in the retained window belong to a GUID missing from the current hostile set. This covers the policy response when an observed hostile has despawned, stopped targeting the assessed member, or been replaced.
- UnprovenCurrentHostileSource: a currently enumerated hostile lacks enough distinct-time samples of its own; samples from a prior GUID or same-template Creature cannot be inherited.

ObservedDamageSourceSetTests.cpp is compiled and run as a second standalone suite by tests/run_tests.sh. It covers despawn with retained samples, same-template replacement under a new GUID, a newly current source without its own samples, and propagation into AssessObservedDamageRate. Rejected rate assessments must clear source summaries, aggregate pressure and the conditional TTD lower bound.

This is pure-policy evidence. The complementary live Core spawn/despawn/replacement path is now validated by F58m in trusted push [#46744448750](https://github.com/tyrael9/core/actions/runs/46744448750). No forecast is connected to F58a or production healer selection.
## F58m — Core hostile source despawn and same-template replacement (trusted runtime validated)

The fixture runs inside the existing F58c/F58d live encounter so it can inspect actual source-attributed damage rows after a source disappears:

1. Save the original hostile GUID/template entry and require a real retained damage sample from that GUID against the assessed DPS member.
2. Destroy the hostile through the existing Core Map actor-removal helper; require Map::GetCreature(oldGuid) to be null and a newly built complete snapshot to omit the old hostile.
3. Assess the retained encounter history and require SourceSetChangedDuringWindow.
4. Create a Creature from the same loaded template; require the replacement GUID to differ and the live snapshot to include it as a current hostile.
5. Reassess the full history and require source-set rejection again. Then filter only the obsolete GUID's rows and require UnprovenCurrentHostileSource for the new current GUID, with no partial summaries or TTD.
6. Let the existing F58d teardown remove the replacement and stable hostile; both are covered by the final actor-cleanup gate.

tools/partybot-simulator/run-ci.sh requires the exact F58m PASS marker, and F58m is part of the simulator's aggregate success condition. Trusted push [#46744448750](https://github.com/tyrael9/core/actions/runs/46744448750) passed all ten transition flags (old removal, retained event, despawn snapshot/rejection, same-template new GUID, live replacement, replacement rejection and newcomer-without-history rejection), followed by actor cleanup, an all-one Test-map stage matrix and aggregate Runtime PASS. The fixture covers the tested despawn/replacement/new-source path only.

### F58j natural Shadow Bolt fixture hardening

The previous one-shot cast incorrectly treated SPELL_CAST_OK as a landed hit; one trusted run accepted the cast but observed hpLoss=0 and no Spell 686 damage event. The fixture now raises the temporary caster to at least level 63, permits at most 16 real Core cast attempts for miss/resist outcomes, processes the actual Unit event queue after each attempt, restores the original level, and still requires exact same-source/same-target Spell 686 event damage to equal the target HP loss. This is a bounded natural retry, not injected or synthetic damage.

## H2 — Shaman Lesser Healing Wave profile adapter (pure policy)

This adapter is deliberately limited to Shaman Lesser Healing Wave ranks 8004, 8008, 8010, 10469, 10470 and 10471. It calls the shared healer rank selector through an explicit spell-ID allow-list and retains the snapshot's Core-calculated mana cost and cast time. It rejects Chain Heal and unrelated direct-heal spell IDs even when their synthetic profile row has a larger base amount.

The new pure test verifies Shaman class/role eligibility, affordable rank selection, under-heal fallback, cast-time propagation and the explicit allow-list. This is a policy/profile adapter only: it does not register a Core action, cast a spell or claim that the current instant-only threat/admission path supports a 1.5-second party-target cast. Core cast-time admission and complete per-hostile threat closure remain a separate required milestone.

Paladin's main heals are not the same shape: Holy Light and Flash of Light use `SPELL_EFFECT_SCRIPT_EFFECT` in Vanilla 1.12 spell data. The pinned Core has a special Flash of Light effect path that triggers child spell 19993 after applying the rank amount and Libram modifiers. That path stays outside the generic Heal-effect catalog. F56e adds a narrow Flash of Light rank-1 ScriptEffect/19993 child-heal and hostile-threat fixture. Trusted push [#2484](https://github.com/tyrael9/core/actions/runs/46251750754) passed with `healGain=70`, exact `17.500/17.500` healer threat, unchanged recipient entries, callback/threat parity and ScriptMgr restoration; this remains a scoped Core behavior probe, not a Paladin adapter, and no production action is enabled.

## H1 — class-neutral healer policy and value-only class spell catalog

Commit `b6f3b05` extracted the common missing-health, incoming-credit, target triage, Heal-reservation and direct-heal rank-selection policy to `HealerPolicy.h`. Priest entry points remain compatibility wrappers and continue to reject a non-Priest healer.

The follow-up catalog change extends `PartySnapshotBuilder` to collect learned direct-heal rows for healer-role Paladin, Shaman, Priest and Druid bots. Rows contain only scalar data: spell ID, base heal amount, Core-calculated mana cost, actor-adjusted cast time and `supportedSingleTargetDirect`. The shape flag means only that the pinned Core SpellEntry describes one supported single-target direct-heal effect; it is not proof of proc closure, whole-action threat completeness or admission safety.

Pure tests use a synthetic Paladin profile with cast-time ranks and a deliberately larger unsupported-shape row. The generic rank selector must skip the unsupported row, preserve cast-time metadata for the class adapter and maintain the pre-existing Priest-only compatibility gate. The Core-backed snapshot collector itself is covered by the ARM64 build; no healer action is registered or dispatched by this catalog milestone.

Trusted validation of the catalog change is pending on the new HEAD. PR-safe CI must pass the pure Engine tests, report collector, full ARM64 Server/Realm build and harness syntax. Trusted push must additionally pass the full Core-backed simulator through final `Runtime PASS` and normal GDB exit.

# PartyBot Core build, runtime and trace testing

## F54p — deferred-admission cooldown/GCD commit boundary (trusted runtime validated)

The real F54o simulator fixture checks the denial boundary immediately after authorization is rejected and before the next cast trial resets state: `IsSpellReady()` must remain true and no GCD may be active. After the accepted path, applicability is derived from the live SpellEntry's `RecoveryTime` / `CategoryRecoveryTime` and `StartRecoveryTime` / `StartRecoveryCategory`, and Core must have committed each applicable cooldown. Health, mana, hostile threat, accepted healing, terminal callback and adapter restoration remain mandatory.

Trusted push [#45985309581](https://github.com/tyrael9/core/actions/runs/45985309581) passed the full ARM64 / Vanilla 5875 build, fixture-backed Core simulator, independent F54p marker and final `Runtime PASS`; GDB reported normal inferior exit. The exact boundary fields were all 1: rejection kept readiness/no-GCD before and after the next trial reset; authorized success committed applicable cooldown and GCD. Artifact [#15191213498](https://github.com/tyrael9/core/actions/runs/45985309581/artifacts/15191213498). Matching PR-safe build [#45985315927](https://github.com/tyrael9/core/actions/runs/45985315927) passed; secret-backed simulator runtime is intentionally skipped in PR context.

The first trusted follow-up [#45982411756](https://github.com/tyrael9/core/actions/runs/45982411756) ran the Core fixture successfully but the shell runner then failed its stale full-line F54o PASS comparison. Commit `f36f938` corrected the harness to check every F54p boundary field explicitly and emit its own PASS marker; it did not relax the behavioral checks.

## F54q — queued deferred-cast interruption (trusted runtime validated)

Commit [`8a132f8`](https://github.com/tyrael9/core/commit/8a132f8b86789048311d0e7bbe88a0be2da53ce9) adds a real Core cancellation fixture. It requires an accepted non-triggered cast to remain in `SPELL_STATE_PREPARING` with exactly one matching queued `SpellEvent`; neither pre-impact authorization nor terminal notification may have run. The test invokes Core's `InterruptSpell(CURRENT_GENERIC_SPELL, true)` API and requires the slot to clear, the Spell to finish as interrupted, authorization to remain uncalled, and exactly one matching interrupted terminal. The still-queued event must remain owned by EventProcessor until a later Core Unit update reaps it. No health, mana, hostile threat, cooldown or GCD change is allowed; the temporary PlayerAI adapter must be restored.

The runner requires all of `castAccepted`, `queuedBeforeCancel`, `interruptApi`, `currentSpellCleared`, `spellFinished`, `eventRetained`, `terminalInterrupted`, `authorizeSkipped`, `terminalOnce`, `eventReaped`, `noEffects`, zero `threatDelta`, spell-ready/no-GCD before and after, and `adapterRestored`, followed by a dedicated F54q PASS marker. Trusted push [#45986860527](https://github.com/tyrael9/core/actions/runs/45986860527) passed the full ARM64 / Vanilla 5875 build and fixture-backed Core runtime, including final `Runtime PASS` and normal GDB exit; artifact [#15191944206](https://github.com/tyrael9/core/actions/runs/45986860527/artifacts/15191944206). The actual marker reported `castAccepted=1 queuedBeforeCancel=1 interruptApi=1 currentSpellCleared=1 spellFinished=1 eventRetained=1 terminalInterrupted=1 authorizeSkipped=1 terminalOnce=1 eventReaped=1 eventUpdates=2 health=858/858 mana=2896/2896 threatDelta=0.000 noEffects=1 spellReadyBefore=1 noGcdBefore=1 spellReadyAfter=1 noGcdAfter=1 adapterRestored=1`. Matching PR-safe build [#45986869787](https://github.com/tyrael9/core/actions/runs/45986869787) passed full ARM64 compile and harness syntax; its private fixture runtime is intentionally skipped.

## F54r — late deferred-recipient re-resolution (trusted runtime validated)

Commit [`86f0159`](https://github.com/tyrael9/core/commit/86f015905e57dc307e0fbc0e8d8201d8d2bc5b43) extends the real Core-backed deferred Spell fixture. It first accepts and queues Desperate Prayer as a self-heal; before the queued SpellEvent executes, the test changes the exact queued SpellEntry's implicit selector to `TARGET_UNIT_PARTY` and sets the explicit target to the live Group main tank. Core rebuilds its target map at impact and the narrow self-heal admission gate rejects the changed recipient before calling the adapter's pre-impact authorization.

The Core log proves the resolved target rather than merely the mutated input: `spell=19236 caster=42 targetUnit=41 targetCount=1 targetGuid=41 delay=219 effectMask=1`. The runner correlates both target GUID fields to the simulator's expected main-tank GUID and requires exactly one recipient.

The simulator marker reported `castAccepted=1 queuedBeforeMutation=1 selectorChanged=1 inputTargetChanged=1 terminalRejected=1 authorizeSkipped=1 terminalOnce=1 currentSpellCleared=1 eventReaped=1 eventUpdates=4 healerHealth=858/858 tankHealth=858/858 mana=2896/2896 threatDelta=0.000 noEffects=1 spellReadyBefore=1 noGcdBefore=1 spellReadyAfter=1 noGcdAfter=1 selectorRestored=1 adapterRestored=1 expectedTargetGuid=41`. No healing, mana, hostile threat, cooldown or GCD side effect occurred.

Trusted push [#45989668353](https://github.com/tyrael9/core/actions/runs/45989668353) passed the full Linux ARM64 / Vanilla 5875 build and fixture-backed Core simulator through final `Runtime PASS`; GDB reported normal inferior exit. Artifact [#15193014251](https://github.com/tyrael9/core/actions/runs/45989668353/artifacts/15193014251). Matching PR-safe build [#45989678389](https://github.com/tyrael9/core/actions/runs/45989678389) passed pure tests, report collection, full ARM64 Server/Realm compile and harness syntax; secret-backed simulator runtime is intentionally skipped in PR context.

## F54s — queued recipient leaves the Group (trusted runtime validated)

The fixture selects a live non-leader from the actual five-Player Group, queues Desperate Prayer, changes the exact queued Spell to TARGET_UNIT_PARTY with that member as explicit target, then invokes Core Group::RemoveMember(guid, GROUP_LEAVE) before impact. The target remains in the Map/World but is no longer in the Group. Core rebuilt its target map at impact, preserved the original explicit target GUID in the rejection diagnostic, resolved an empty recipient set (targetCount=0 targetGuid=0) and rejected before pre-impact authorization.

Trusted push [#46065342721](https://github.com/tyrael9/core/actions/runs/46065342721) passed the full Linux ARM64 / Vanilla 5875 build, fixture-backed Core simulator and final Runtime PASS; GDB reported normal inferior exit. The marker passed castAccepted=1 queuedBeforeRemoval=1 selectorChanged=1 inputTargetChanged=1 memberRemoved=1 recipientStillLive=1 membersAfterLeave=4 coreRejected=1 authorizeSkipped=1 terminalOnce=1 currentSpellCleared=1 eventReaped=1 healerHealth=858/858 recipientHealth=858/858 mana=2896/2896 threatDelta=0.000 noEffects=1 spellReadyBefore=1 noGcdBefore=1 spellReadyAfter=1 noGcdAfter=1 selectorRestored=1 memberRestored=1 subgroupRestored=1 instanceValidRestored=1 locationRestored=1 leaderRestored=1 assistantRestored=1 adapterRestored=1. Matching PR-safe build [#46065350461](https://github.com/tyrael9/core/actions/runs/46065350461) passed.

The initial diagnostic run [#46057372504](https://github.com/tyrael9/core/actions/runs/46057372504) exposed that fixed players[2] was actually the Group leader (nonLeader=0), so it never entered the cast path. Commit [9648f47](https://github.com/tyrael9/core/commit/9648f476cc1b2b6ff456b8b7b11e5e7413838627) now chooses by current Group identity and GetLeaderGuid(); the assertion was retained.

## F54t — queued recipient leaves Map/World but remains in Group (trusted runtime validated)

This fixture is distinct from F54s: it keeps Group::IsMember(guid) and Player::GetGroup() intact, but removes the selected Player from its current Map using Core Map::Remove(player, false). The target allocation remains alive for safe cleanup, while IsInWorld() becomes false, GetMap() becomes null and the source Map no longer resolves the GUID. The queued Spell retains the explicit GUID; Core's normal Spell update refreshes its target pointer through ObjectAccessor, logs the missing live target, then cancels the Spell as interrupted before target-map construction and before pre-impact authorization.

The runner requires the Group link/count to remain intact while the target is detached, exactly one interrupted terminal, no authorization, a cleared current-spell slot, reaped SpellEvent, zero health/mana/threat/cooldown/GCD side effects, and successful `Map::Add` restoration with original location, instance-valid, subgroup, assistant, leader and PlayerAI state. Trusted push [#46101473753](https://github.com/tyrael9/core/actions/runs/46101473753) passed the complete Linux ARM64 / Vanilla 5875 Core-backed simulator through final `Runtime PASS`, with GDB normal inferior exit; artifact [#15245543306](https://github.com/tyrael9/core/actions/runs/46101473753/artifacts/15245543306). Its exact marker reported `expectedTargetGuid=44 mapRemoved=1 groupPreserved=1 queuedGuidRetained=1 coreCanceled=1 authorizeSkipped=1 terminalOnce=1 terminalInterrupted=1 currentSpellCleared=1 eventReaped=1 eventUpdates=4 healerHealth=858/858 recipientHealth=858/858 mana=2896/2896 threatDelta=0.000 noEffects=1 spellReadyBefore=1 noGcdBefore=1 spellReadyAfter=1 noGcdAfter=1 selectorRestored=1 mapRestored=1 worldRestored=1 locationRestored=1 groupRestored=1 subgroupRestored=1 instanceValidRestored=1 leaderRestored=1 assistantRestored=1 adapterRestored=1`. The first trusted attempt [#46091586901](https://github.com/tyrael9/core/actions/runs/46091586901) hit a fixture-only assertion because `GetMap()` is invalid after `Map::Remove(false)` clears `m_currMap`; [`818b164`](https://github.com/tyrael9/core/commit/818b164fc319dd2fc7436aa7b5ac56c1cc027cf4) changed only the two nullable checks to `FindMap()`, retaining all behavioral gates. [`2bb57ae`](https://github.com/tyrael9/core/commit/2bb57ae547d29e76142dd65d61c09dd97bda8de4) adds F54t to the Core-level aggregate acceptance gate.

## F54v — queued instant direct-heal timeline event at zero milliseconds (Core runtime fixture added; CI pending)

A non-triggered instant direct heal remains in Core `PREPARING` with `GetCastedTime()==0` while its `SpellEvent` is queued for the next update. The pure regression verifies that `AppendInFlightDirectHealForecastEvent` preserves this as `arrivalMs=0`, projects its effective healing, and still rejects Engine-owned casts, target mismatch and zero heal amount.

The new trusted-runtime fixture uses Vanilla Priest Desperate Prayer (19236), whose DBC row is an instant, non-scripted, one-effect `SPELL_EFFECT_HEAL` explicitly targeting the caster. It invokes ordinary non-triggered `Player::CastSpell`, proves the live `Spell` remains in `PREPARING` with a zero timer and an owning queued `SpellEvent`, builds a fresh `PartySnapshot`, verifies the positive non-Engine direct-heal amount and one timeline event at `arrivalMs=0`, then lets Core's `EventProcessor` run the queued `SpellEvent`. The fixture requires the Core spell to leave the current slot, actual health to increase, its `SpellEvent` to be reaped, and Player health/mana plus cooldown/GCD fixture state to be restored. It never calls `Spell::cast` directly and makes no change to cast admission or healer production registration.

This implementation and its mandatory shell runner assertions are awaiting the current Push/PR CI. Until a successful trusted runtime run is recorded, do not mark the fixture complete.

## F54u — queued Group recipient moves to another Map/instance (trusted runtime validated)

F54u is distinct from F54t. The selected non-leader remains allocated, in World and in the original five-Player Group, but Core `Map::Remove` / destination `DungeonMap::Add` moves the Player into a disposable Stockades (map 34) instance. The exact explicit TARGET_UNIT_PARTY GUID remains on the queued Spell. At impact, the target resolves on the destination Map but not from the caster's source Map; Core rejects `CheckCast(false)` before pre-impact authorization.

The terminal observer receives exactly one matching event: `actionId=4115595275`, `encounterId=4115595276`, `engineAction=1`, `success=0`, `interrupted=0`. The cast therefore finishes as Failed, not as `Spell::cancel` interruption. The fixture also requires the current-spell slot to clear, SpellEvent to be reaped, no health/mana/per-hostile-threat/cooldown/GCD changes, exact selector and PlayerAI adapter restoration, return to the original source Map/instance/position, restoration of Group/subgroup/leader/assistant/instance-valid state, release of the destination GroupBind and deletion of the empty test Map.

Trusted push [#46126127168](https://github.com/tyrael9/core/actions/runs/46126127168) passed the full Linux ARM64 / Vanilla 5875 Core-backed simulator through final `Runtime PASS`; GDB reported `[Inferior 1] exited normally`. The marker included `gatePassed=1`, `sourceRemoved=1`, `groupPreserved=1`, `destinationAdded=1`, `liveOnDestination=1`, `sourceCannotResolve=1`, `queuedGuidRetained=1`, `coreRejected=1`, `authorizeSkipped=1`, `terminalOnce=1`, `terminalFailed=1`, `terminalCalls=1`, `terminalSuccess=0`, `terminalInterrupted=0`, `terminalEngineAction=1`, `noEffects=1`, `eventReaped=1` and every restoration flag. Artifact [#15256176251](https://github.com/tyrael9/core/actions/runs/46126127168/artifacts/15256176251). Matching PR-safe run [#46126133153](https://github.com/tyrael9/core/actions/runs/46126133153) passed.

The previous trusted attempt [#46120990673](https://github.com/tyrael9/core/actions/runs/46120990673) had already passed the C++ fixture but the shell wrapper still expected F54t's missing-live-target message (`targetUnit=0`). That expectation was wrong for F54u because the target is still live on the destination Map. Commits [`a482511`](https://github.com/tyrael9/core/commit/a482511b944ae274f814de4eb7f1156507fefe6a) and [`19801d8`](https://github.com/tyrael9/core/commit/19801d82788215a58568e1aeadd19a10be2a68b1) corrected terminal semantics and payload assertions; [`ae1f3f9`](https://github.com/tyrael9/core/commit/ae1f3f9857caed9276b2b74d61b48057383f6162) corrected the shell diagnostic to require the exact GUID in Core's `CheckCast(false)` rejection log (`skipCheck=0`, `state=1`). No behavioral gate was relaxed.


## F54o — Core-owned deferred pre-impact admission (trusted runtime validated)

Trusted push [#45976622135](https://github.com/tyrael9/core/actions/runs/45976622135) passed the Linux ARM64 / Vanilla 5875 build, simulator harness, fixture-backed Core runtime, clean shutdown and final `Runtime PASS`. Artifact: [partybot-simulator-f2a1106](https://github.com/tyrael9/core/actions/runs/45976622135/artifacts/15186994795). The mandatory fixture marker reported:

```
rejectIntent=1 rejectAuthorize=1 rejectTerminal=1 rejectNoEffects=1 rejectThreatDelta=0.000
rejectSpellReady=1 rejectNoGcd=1 rejectHealth=858/858 rejectMana=2896/2896
acceptIntent=1 acceptAuthorize=1 acceptTerminal=1 acceptHeal=1
acceptSpellReady=1 acceptNoGcd=1 acceptHealth=858/1192 acceptMana=2896/2896
adapterRestored=1
```

The rejection path therefore reached the real authorization callback and terminal notification without changing health, mana or hostile threat; the explicitly authorized path completed the self-heal. The full Test-map matrix reported every fixture as 1, including `groupThreatSnapshot=1`; final five-Player Group/session cleanup was `passed=1`. Matching PR-safe build [#45976630677](https://github.com/tyrael9/core/actions/runs/45976630677) passed its available checks; the secret-backed runtime is intentionally skipped in PR context.

The first trusted attempt [#45971844860](https://github.com/tyrael9/core/actions/runs/45971844860) revealed that Desperate Prayer (19236) had `m_delayed=1` despite `speed=0`. This flag is coarse batching eligibility, not the resolved target's actual impact delay; for the non-chain self-target, `GetSpellBatchingEffectDelay()` returns zero. Commit `70b1181` removed only that premature global gate; the resolved target check still requires exactly one caster recipient and `TargetInfo.timeDelay == 0`.

The next trusted attempt reached `Spell::CheckCast(true)` but returned result 60, `SPELL_FAILED_NOT_READY`. F54n had just cast the same spell on the same temporary simulator Player, leaving its legitimate spell/category cooldown active. Commit `f2a1106` isolates F54o's trials by clearing the temporary Player's spell cooldown, category cooldown (when nonzero) and matching GCD before each trial; it does not alter the shared SpellEntry or bypass Core readiness checks.

**Test-map aggregate clarification:** the earlier failing run [#45974197713](https://github.com/tyrael9/core/actions/runs/45974197713) printed `groupThreatSnapshot=0`, but that value propagated the nested F54o failure through `RunEngineCoreRealGroupThreatSnapshotSmokeTest()`; it was not an independent Group fixture failure. The later successful run's matrix is fully green, and the final Group/session cleanup assertion passed.

Keep the admission path narrow and fail-closed. Default PlayerAI remains `Unmanaged`; PartyBotAI still has no admission override; `PriestDirectHealAction` and Priest Healing Strategy remain unregistered; whole-action threat estimate remains `Unknown`. F54o validates the opt-in Core seam, not production healing policy.

## F54d damage-aware healing forecast runtime evidence

Trusted Core push [#45558184533](https://github.com/tyrael9/core/actions/runs/45558184533) passed the real health-order fixture: two `SpellCaster::DealHeal` calls with an intervening Core `Unit::DealDamage` SELF_DAMAGE event. The observed deltas were +40 / -30 / +40; the explicit timeline projected effective healing 80, damage 30, overheal 0 and final health 1667, matching observed final health 1667. Artifact [#14996164672](https://github.com/tyrael9/core/actions/runs/45558184533/artifacts/14996164672).

This validates ordered Core health application for direct calls only. It does not validate hostile Creature damage, spell cast arrival order, helpful-threat fan-out, procs, absorb-school matching or simultaneous Heal/Damage order. Those remain separate gates.

## Automated compile CI

The focused workflow at .github/workflows/partybot-core-build.yml runs the standalone PartyBot Engine tests, Python unit tests for the read-only encounter report collector, and builds the pinned Vanilla 1.12.1 / build 5875 C++14 Core on Linux ARM64, matching the Oracle A1 target. Trusted branch pushes and manual full-validation dispatches run the fixture-backed simulator. Both extracted-data URL and checksum secrets are mandatory in those contexts; the workflow preflight fails if either is missing, so a green trusted run cannot silently skip runtime. PR jobs deliberately skip the fixture runtime because secrets are not exposed.

A successful run proves configure/compile/link in that CI environment. It does not prove runtime behavior, live snapshot correctness, instance persistence, database compatibility beyond compilation or successful operation on the Oracle realm. It is not permission to deploy.

## Publishing and deployment

The ARM64 image workflow is maintained at .github/workflows/publish-partybot-image.yml. Always use the exact tag and Core SHA from the successful workflow run; do not infer a tag from an earlier run or from this document.

Publishing an image does not deploy it. Deployment is a separate user-authorized operation through the helper in tyrael9/vmangos-deploy/scripts/partybot-deploy.sh. Do not replace database images or touch database volumes. Players should log out before a server-image replacement because it disconnects active clients.

No CI task, documentation edit or image publish grants permission to restart or modify the Oracle server.

## Lifecycle regression — Legacy host

Owner-disconnect persistence was runtime-tested on the Oracle test realm on 2026-11-15:
- owner reconnect within the grace period preserved party membership, bot positions and instance state;
- intentional owner leave removed the bots;
- expiry beyond the grace period cleaned up the bots.

This validates the existing lifecycle-host/Legacy path only. Keep it as a regression test when modifying PartyBotAI host integration.

## Runtime authority and safe smoke-test boundary

The runtime exposes three explicit values through `PlayerBot.EngineAuthority`:

- `0` Legacy (default): the existing PartyBot runtime remains authoritative.
- `1` Shadow: evaluate and log Engine observations; Legacy remains the sole executor.
- `2` NewEngine: exclusive Engine authority; `PartyBotAI::UpdateAI` returns before Legacy follow/heal/combat/class policy.

`PlayerBot.EngineShadow` remains a backward-compatible read-only opt-in while authority is Legacy. NewEngine excludes the observational `shadow_*` probes from executable policy. Its decision cycle and pending dispatcher are wired, but no production class/role Core adapters are registered. An empty NewEngine registry deliberately does nothing; it never falls back to Legacy. Keep the default at Legacy.

The trusted Core fixture for F29 invokes the real `PartyBotAI::UpdateAI` under a per-instance NewEngine override and requires one Engine decision cycle, zero Shadow probe strategies, zero Legacy policy entries/dispatches and a valid coordinator. This proves authority isolation and deliberate no-op behavior, not gameplay readiness.

## F41 CoreAction resolver and context-copy regression

The standalone C++14 suite uses a fake `CoreActionRuntime` and a concrete test `CoreAction`. It proves the resolver remains present in Engine-created contexts for candidate evaluation, immediate execution, pending enqueue/revalidation and pending execution. The test action succeeds only after the final CoreAction wrapper receives a resolved actor/target/map; the pending action executes only after fresh eligibility checks and final Core resolution.

The real Core simulator preflight requires `resolved=1 selfTarget=1 missingTargetRejected=1 staleMapRejected=1 staleInstanceRejected=1`. Trusted push CI [#44821298517](https://github.com/tyrael9/core/actions/runs/44821298517) passed the fixture-backed simulator through final `Runtime PASS`; artifact [partybot-simulator-1fe34c9](https://github.com/tyrael9/core/actions/runs/44821298517/artifacts/14672696314). The added pure resolver-propagation regression passed PR CI [#44822853602](https://github.com/tyrael9/core/actions/runs/44822853602); the matching trusted push run is validating the same test plus full runtime.

This validates the generic resolver seam and context transport only. It is not a registered production combat action and does not replace per-adapter Core acceptance/rejection tests or live-realm/in-game testing.

## Current encounter trace evidence and open gates

The structured encounter stream now includes encounter boundaries/IDs/sequences, party snapshots and Core threat references, sampled Trigger and candidate details, target changes, Engine threat-reservation outcomes, action-attempt/ActionResult/Core Spell terminal correlation, Player damage records, bot alive-state records, ordinary Group-member sampled health/death/resurrection, a shared detail/important-event budget, terminal/overflow handling and shutdown flush. The local read-only report collector is implemented and unit-tested.

The trace is bounded, sampled and not lossless. Remaining gaps include richer class/AI state-machine facts, primary boss selection, more arbitration alternatives than the bounded candidate sample, per-hit health deltas for ordinary non-PlayerBots Group members, complete cross-map/instance closure and integration into the deployment diagnostics command. The wrapper integration exists in Draft `tyrael9/vmangos-deploy` PR #1 and has syntax/collector CI evidence, but remains unmerged and has not been tested on the live Oracle host.

For the full event schema and fixture acceptance records see DECISION-TRACE.md. Do not treat Shadow candidates as proof of action execution or cast acceptance.

## Post-fight collection workflow

Target experience:
1. Finish the Boss encounter.
2. Run one read-only diagnostics command on the Oracle host.
3. Attach the encounter report and raw matching log lines in chat.
4. Analysis classifies failures as perception, policy, coordination, eligibility, execution, encounter-model or trace-gap issues.

The repository-local collector is available from the Core checkout:

```sh
python3 tools/partybot_trace_report.py /path/to/mangosd.log --encounter-id 12345 --output-dir ./partybot-reports
```

When the encounter ID is unknown, a time window can discover encounters represented in that period:

```sh
python3 tools/partybot_trace_report.py /path/to/log-directory --since 2026-11-19T05:00:00Z --until 2026-11-19T06:00:00Z --output-dir ./partybot-reports
```

The tool writes a Markdown timeline/diagnostic summary and a companion raw log containing all available trace lines for the selected encounter IDs. Input files are never changed. Time-window arguments must use the same timezone style as source log timestamps. Integration is present in Draft `tyrael9/vmangos-deploy` PR #1, including exact-ID/time-window selectors and a mode-restricted report directory; its isolated workflow passed syntax/collector checks, but the PR remains unmerged and has not been exercised on the Oracle host. The wrapper must remain read-only: it must not restart containers, change configuration, run SQL, access/mutate database volumes or deploy images.

The deployment repository's Draft PR #1 contains the read-only report collector integration. Until that PR is merged and run on the live host, the existing deployed command must not be assumed to provide full encounter reports.

## Pure decision-engine tests

Run from the repository root:

    bash src/game/PlayerBots/Engine/tests/run_tests.sh

Current test coverage includes deterministic priority ordering, one action per channel, Possible/Useful rejection, missing action registration, reservation conflicts/expiry, non-finite priority rejection, snapshot cache freshness, registry identity and role-aware candidate generation.

These tests cover pure decision logic only. They do not validate live PartyBotAI integration, map-thread safety or vMaNGOS action execution.

## New Engine acceptance gates

### Generic engine/runtime foundations — implemented and tested

- Value cache, trigger cadence, lifecycle invalidation and reset hooks.
- Bounded immediate and pending queues, fresh dequeue revalidation, one shared eight-action decision-cycle budget, channel and aggregate threat admission.
- Exclusive NewEngine authority with an explicit empty-registry no-op and zero Legacy policy fallback.
- Bounded ActionResult/Core Spell terminal listeners; typed AND/alternative dependencies; late event registration; idempotency tombstones; starvation resistance; ready-backlog preservation under queue pressure.
- Core-backed spell, movement/follow, range/LOS/resource, Group/death recovery and NewEngine authority fixtures.

## F43 CoreAction executor and seventeen generic adapters

### F43 exact own-cast cancellation (trusted-runtime validated)

The trusted Core simulator creates a real Player in a one-member Group, starts two successive non-triggered Player spells with the same spell ID and target, and captures unique Engine action/encounter/target identities through PlayerAI::OnSpellCastPreparing. PartySnapshotBuilder must copy those identities as values. A stale first-cast snapshot is then executed while the second cast owns the same Core slot; the action must reject the mismatched action ID and leave the replacement untouched. A fresh snapshot then cancels the replacement through SpellCaster::InterruptSpell, requiring one matching Interrupted Core terminal and no target-health or Player-mana effects. Repeating the old request after cancellation must be rejected. The fixture asserts Group, Player and Creature cleanup. This covers real PREPARING cancellation; Engine arbitration also rejects real DELAYED Fireball and CHANNELED/CASTING Mind Flay snapshots as RejectedThreatUnknown. The fixture separately invokes the CoreAction wrapper in isolation to validate actual Core cleanup: delayed Fireball impact suppression, Mind Flay Interrupted terminal, cleared current channel slot and UNIT_CHANNEL_SPELL, target aura removal and no further ticks. Only PREPARING receives NoThreat; isolated calls do not grant Engine eligibility. The trusted runtime logged snapshotIdentity=1, firstInterrupted=1, replacementIdentity=1, preparingNoThreat=1, delayedUnknown=1, castingUnknown=1, delayedStateDriftRejected=1, castingStateDriftRejected=1, staleRejected=1, replacementPreserved=1, selected=1, cancelled=1, repeatedRejected=1, noEffects=1, fireballDelayed=1, fireballThreatRejected=1, fireballCancelled=1, fireballImpactSuppressed=1, mindFlayChannel=1, mindFlayThreatRejected=1, mindFlayCancelled=1, mindFlayAuraRemoved=1, mindFlayNoFurtherTicks=1 and cleanup=1. Trusted push [#45063532285](https://github.com/tyrael9/core/actions/runs/45063532285) reached final Runtime PASS; matching PR ARM64 build [#45063539061](https://github.com/tyrael9/core/actions/runs/45063539061) passed. Artifact: [partybot-simulator-931b5e3](https://github.com/tyrael9/core/actions/runs/45063532285/artifacts/14770955128). Nothing is registered in production NewEngine.

### F44 initial DPS assist policy-composition coverage (simulator/test-only)

The trusted Core fixture [#44992135927](https://github.com/tyrael9/core/actions/runs/44992135927) proves Main Tank target priority over a healer-peel candidate, crowd-control exclusion, and staged dispatch through the existing SelectHostileTargetAction then AttackTargetAction. The pure C++14 regression now also covers:
- Main Tank (300) versus healer peel (260), and non-Main-Tank Tank assist (280) versus healer peel (260).
- Selection-to-attack progression after a fresh snapshot, including switching to the Main Tank target while the bot's current victim is different.
- Suppression of the bot's already-current victim and crowd-control-protected targets.
- Fallback to online, accessible party threat references when the hostile's victim is not a party member; offline/inaccessible references are ignored.
- No proposal when only dead/offline members assist, no party member can be resolved as victim/assist, or the bot is not an online living DPS role.

This remains simulator/test-only. No production Strategy registration, generic action registration or NewEngine execution is enabled.

The common CoreAction wrapper requires a nonzero action ID, fresh map-thread actor/target/map resolution and a concrete ValidateCoreAction pass before ExecuteCore. ActionExecutionResult and ExecuteDetailed preserve exact validation/execution reasons in candidate state and traces. Pure C++14 regression coverage proves immediate and pending dispatch both use the action-specific preflight, a veto prevents ExecuteCore, and the exact veto reason survives into the candidate result.

SelectHostileTargetAction only calls Player::SetSelectionGuid for a live target that passes Core Unit::CanAttack. It does not call Unit::Attack, cast, move, deal damage or generate threat. The fixture proves a real hostile can be selected and a friendly Creature falsely present in a stale positive HostileSnapshot is rejected by the final live check, leaving selection/target/victim unchanged.

ClearIdleTargetAction clears a stale selection only when the Player is genuinely idle:
- Snapshot eligibility requires alive, nonzero selection GUID, no victim, no combat flag/current spell and no candidate target GUID.
- The final live preflight verifies the snapshot selection still matches both live Player selection and target GUIDs; it rejects an active victim, combat, melee attack state or any current non-melee Spell slot.
- The only side effect is Player::SetSelectionGuid(ObjectGuid()). It does not call AttackStop, CombatStop or interrupt casts.
- The real Core fixture sets a non-resolving selection GUID on a live Player, dispatches the action and proves the stale selection/target becomes empty while victim stays null and combat stays false. It then re-runs hostile acceptance and stale-friendly rejection in the same fixture.

ClearStaleTargetAction is distinct from idle selection cleanup: it removes a selected GUID whose Unit has disappeared, died or left the actor's Map while preserving a different live combat victim:
- Snapshot eligibility requires a non-self selected Unit GUID distinct from the current victim and an active combat/victim state.
- Final preflight verifies the exact live selection/TargetGuid, victim GUID and combat bit, rejects selection drift, still-live selections, and every active non-melee Spell slot.
- Execute only calls `Player::SetSelectionGuid(ObjectGuid())`; it does not stop the victim or alter melee state, combat, attacker references, health or threat.
- The real Core fixture covers a selection race to a different live friendly target, then the accepted stale-selection path. It requires `registered=1 selected=1 driftRejected=1 cleared=1 victimPreserved=1 combatPreserved=1 attackersPreserved=1 threatUnchanged=1`. Trusted push [#44945182411](https://github.com/tyrael9/core/actions/runs/44945182411) emitted the dedicated PASS marker and completed final `Runtime PASS`.



StopUnattackableTargetAction handles a stale current victim without confusing `AttackStop` and `CombatStop`:
- The value-only party snapshot copies the current victim GUID and a `victimAttackable` boolean from live Core state. The action is proposed only when a victim GUID exists and that snapshot boolean is false.
- Final Core preflight resolves that GUID again on the actor's Map, checks that it is still the Player's exact current victim, and re-runs live `CanAttack` plus GM/evade checks. If the snapshot is stale and the victim remains attackable, it returns Useless before any side effect.
- For a live unattackable victim, the action calls only `Unit::AttackStop()`. Postconditions require null victim, empty target GUID, cleared melee state, no actor entry in the victim's attacker set and unchanged Player combat flag. It does not call `CombatStop`, clear other attackers or interrupt non-melee casts.
- The real Core fixture proves an attackable hostile is not proposed, a deliberately stale negative snapshot is rejected without disturbing the attack, and a live faction change makes the target unattackable so AttackStop detaches only the actor reference.

FollowPartyMemberAction starts or retargets only the native Core `FollowMovementGenerator<Player>`:
- PartySnapshotBuilder copies the current FOLLOW target GUID into value-only `followTargetGuid`; neither the generator nor a Core object pointer enters the snapshot.
- Snapshot eligibility requires a live same-map/instance party Player and an idle/no-victim/no-current-spell bot.
- Final Core preflight re-resolves the Player, verifies both Players still belong to the exact same live non-BG Group, rechecks map/instance/alive/friendly/control/cast state, and refuses to overwrite unrelated active movement.
- Same-target follow returns Useless without restarting the generator. A request for a different member retargets only an already-active Follow generator or an idle/default movement slot.
- The real three-Player Group fixture verifies first follow start, snapshot target capture, same-target no-op, retarget to a second member, and stale-snapshot rejection after the first member is removed from the live Group. The teardown explicitly removes its synthetic instance bind before Disband so the shared simulator Map is not reset.

StopFollowingAction expires only a matching current native FollowMovementGenerator:
- Snapshot eligibility requires an alive bot with a nonzero value-only `followTargetGuid` and no target argument.
- Final Core preflight requires the live current generator to be FOLLOW and its target GUID/map/instance to match the snapshot; changed target identity is rejected before mutation, while an already-replaced non-FOLLOW movement returns Useless.
- The adapter calls `MotionMaster::MovementExpired(false)`, not `MoveIdle`, `Clear` or `ClearType`. Core finalizes/deletes the active generator immediately or defers deletion safely while `MotionMaster` is updating.
- The Core fixture rejects a stale target GUID, successfully expires a matching follow, then proves a stale stop request cannot replace an unrelated PointMovementGenerator. Trusted push [#44864122550](https://github.com/tyrael9/core/actions/runs/44864122550) emitted `registered=1 snapshot=1 staleTargetRejected=1 stopped=1 pointMovementPreserved=1` and reached final Runtime PASS.

FaceTargetAction corrects the orientation of a selected, live hostile through Core's own facing-only spline:
- `HostileSnapshot` includes finite value-only x/y/z plus a `positionValid` bit. `IsUseful` follows Core `WorldObject::HasInArc(target)` semantics (pi-radian/180-degree front arc) to avoid repeatedly dispatching an already-satisfied request.
- Final Core preflight resolves the actor/target on the same live Map/instance, confirms both selection and target GUIDs still match, re-runs `CanAttack`, rejects GM/evading targets, moving actors, lost-control state and active non-melee Spells.
- `ExecuteCore` calls `Unit::SetFacingToObject`. Core applies orientation asynchronously through the facing-only spline, so `ActionResult::Success` means the request was accepted, not that the final orientation has already changed. The simulator drives the Player's normal `Update` path, then asserts completed facing, unchanged coordinates, selection/target/victim/combat state and no Spell side effects.
- The accepted/rejected fixture also covers already-facing no-op, a stale positive friendly snapshot rejected by live `CanAttack`, and a moving actor rejected without replacing its PointMovementGenerator. Cleanup is asserted. Threat impact is explicitly `NoThreat`; the adapter only changes orientation.

AttackTargetAction starts Core auto-attack only against the currently selected hostile:
- It uses CoreAction's map-thread resolver and repeats live actor/target/map/instance, selection/target GUID and `CanAttack` validation immediately before dispatch; GM and evading targets are refused.
- It refuses mounted Players and `SPELL_AURA_MOD_UNATTACKABLE`, because Core's `Unit::Attack` rejects mounted Players and otherwise removes that aura as an implicit side effect.
- It calls Core `Unit::Attack` directly, not Legacy `PartyBotAI::AttackStart`. It checks that the Player's victim and selection/target remain the requested Unit and that the synchronous request did not change target health or its ThreatManager value. Subsequent auto-attack swings, damage and threat remain Core-owned; `NoThreat` describes only this synchronous request, not those future swings.
- The fixture proves accepted request, stale-positive friendly snapshot rejected by live `CanAttack`, post-evaluation selection drift rejected before dispatch, no synchronous health/threat change and cleanup. Its immediate success result means Core accepted the attack start; it does not claim a melee swing has already landed.
- Trusted push [#44886268553](https://github.com/tyrael9/core/actions/runs/44886268553) reported `registered=1 selected=1 accepted=1 noImmediateDamageOrThreat=1 staleFriendlyRejected=1 selectionDriftRejected=1`, emitted the AttackTargetAction PASS marker and reached final `Runtime PASS`; PR build [#44886273992](https://github.com/tyrael9/core/actions/runs/44886273992) passed. Artifact: [partybot-simulator-ca634bc](https://github.com/tyrael9/core/actions/runs/44886268553/artifacts/14699344464).

StopAutoAttackAction is the ninth generic adapter. It is actor-only and binds the request to the snapshot victim GUID; final preflight re-resolves that exact Unit on the actor's Map/instance and verifies the live victim/TargetGuid identity, melee state and reverse attacker reference. It refuses to run while a non-melee Spell is active, then calls only `Unit::AttackStop()` (not `CombatStop`). The real Core fixture verifies accepted stop, no-victim no-op and post-evaluation victim-drift rejection while preserving the replacement victim and attacker reference. The accepted stop clears victim/TargetGuid/melee state and detaches the actor, while selection, combat, victim health and ThreatManager remain unchanged. A new real Player matrix now covers that refusal: a non-triggered Lesser Heal (2050) is active while the bot auto-attacks, but the snapshot deliberately says no current spell so the action is selected. Live Core preflight returns `Useless` with `stop_auto_attack_non_melee_spell_in_progress`, while preserving the exact current Spell, victim, TargetGuid, melee state, selection, combat state and reverse attacker reference; the fixture then interrupts the cast for cleanup. Trusted push [#44961184939](https://github.com/tyrael9/core/actions/runs/44961184939) logged `activeCastSelected=1 activeCastRejected=1 activeCastCleanup=1` and final `Runtime PASS`.

Trusted push [#44932408831](https://github.com/tyrael9/core/actions/runs/44932408831) emitted `registered=1 selected=1 stoppedOnly=1 noVictimNotProposed=1 victimDriftRejected=1`; its following FaceTarget fixture reported `setupRestored=1 registered=1 selected=1 requestAccepted=1 facingComplete=1 positionPreserved=1 targetStatePreserved=1 alreadyFacingNoOp=1 staleFriendlyRejected=1 movingRejected=1`. The complete fixture-backed simulator reached final `Runtime PASS`; artifact [partybot-simulator-b4b78eab82979d638c36c5f42b5a316d030a53cf](https://github.com/tyrael9/core/actions/runs/44932408831/artifacts/14718730755). PR ARM64 build [#44932414447](https://github.com/tyrael9/core/actions/runs/44932414447) passed pure tests, report collector, configure, full server/realm build and runtime-harness syntax; its fixture-backed simulator was skipped as expected because PR jobs do not receive repository fixture secrets.

MovePointAction is the tenth generic adapter. It operates on the resolved Player itself and requires an actor-only candidate (targetGuid=0), in-bounds snapshot and destination coordinates via Core MaNGOS::IsValidMapCoord, the same Map/instance and active encounter, a live Player with no victim/combat state or active non-melee Spell, no lost-control/cannot-move/possessed state, and a stopped idle/default movement generator. It returns Useless for an already-reached destination and refuses to replace any unrelated active movement. Execute calls only Core MotionMaster::MovePointForEngine, passing the Engine action ID, encounter ID, generated point ID and arrival tolerance. The synchronous ActionResult::Success means only that Core accepted the request; arrival is separate and must be proven by the typed PointMovementTerminalEvent::Reached with matching action ID, encounter ID, mover GUID, point ID and final-distance tolerance. The NoThreat estimate is scoped to the synchronous request itself; future aggro due to path proximity is not predicted by this adapter.

The trusted fixture verifies actor-only resolution, snapshot eligibility, already-there no-op, out-of-bounds rejection, rejection of unrelated movement and preservation of the exact existing MovementGenerator instance, accepted Engine request, matching Reached terminal, final distance and unchanged Player selection/target/victim/combat/health/power. It advances only the local-session Player using Core Unit::Update, so it does not tick unrelated actors in the shared Map. Trusted push [#44943021972](https://github.com/tyrael9/core/actions/runs/44943021972) emitted `registered=1 actorOnly=1 snapshotEligible=1 alreadyThereNoOp=1 outOfBoundsRejected=1 unrelatedMovementRejected=1 sameGeneratorPreserved=1 accepted=1 reached=1 statePreserved=1` and reached final `Runtime PASS`; artifact [partybot-simulator-1f21304216cb6cf349bcede7c5e486def015722b](https://github.com/tyrael9/core/actions/runs/44943021972/artifacts/14722896312). PR build [#44943026168](https://github.com/tyrael9/core/actions/runs/44943026168) passed pure tests, report collector, full Linux ARM64 Vanilla 5875 server/realm build and harness syntax; its fixture runtime was skipped because PR jobs do not receive fixture secrets.

StopPointMovementAction cancels only the Engine-owned current PointMovementGenerator whose value snapshot action ID, encounter ID and point ID all match the live generator. PartySnapshotBuilder copies those scalar fields only from a current POINT_MOTION_TYPE; ordinary Core/Legacy Point generators have zero Engine IDs and are not eligible. Final CoreAction preflight is actor-only and also requires the active encounter Map/instance to match; Execute calls only MotionMaster::MovementExpired(false), never ClearType/MoveIdle/global reset. It asserts Player selection/target/victim/combat/health/power/current Spell slots stay unchanged.

The trusted Core fixture follows MotionMaster::Mutate exactly: pushing Engine move B over A calls A::Interrupt but leaves A lower in the stack without finalizing it. A stale stop for A is rejected while B remains current; expiring B emits B's matching Interrupted event and restores A; expiring A then emits A's own Interrupted event. It also proves a legacy Point move is not proposed/preserved, and a fresh Engine move C is stopped with its exact matching Interrupted terminal. The fixture reports `registered=1 moveAStarted=1 snapshotCaptured=1 selected=1 moveAStacked=1 noPrematureTerminal=1 replacementBStarted=1 staleRejected=1 replacementPreserved=1 replacementInterrupted=1 moveAResumed=1 moveAInterrupted=1 legacyNotProposed=1 legacyPreserved=1 moveCStarted=1 snapshotPossible=1 selectedC=1 stopExecuted=1 stopInterrupted=1 statePreserved=1` and reaches final `Runtime PASS` in trusted push [#44945182411](https://github.com/tyrael9/core/actions/runs/44945182411). Artifact: [partybot-simulator-22b6b5cc57845e54ed09ba5f921be8316aa15817](https://github.com/tyrael9/core/actions/runs/44945182411/artifacts/14723521850). PR build [#44945186718](https://github.com/tyrael9/core/actions/runs/44945186718) passed pure tests, report collector, full Linux ARM64 Vanilla 5875 server/realm build and harness syntax; PR runtime skipped because fixture secrets are not exposed to PR jobs.

DismountForCombatAction is the twelfth generic adapter. It is target-bound rather than an unconditional movement cleanup: its candidate must name the currently selected live hostile and the value-only PartyMemberSnapshot must report `mounted=true`, `taxiFlying=false`. PartySnapshotBuilder captures both fields directly from Core Player state. Final CoreAction preflight re-resolves the exact target on the same Map/instance, rechecks target life, selection/TargetGuid, `CanAttack`, GM/evade exclusions, taxi-flight state, lost control and all non-melee Spell slots. The only intended Core mutation is `Player::Unmount()`; the adapter does not strip mount auras manually or run Legacy policy. Its threat estimate is scoped to the dismount request and is `NoThreat`.

The fixture locates a valid CreatureDisplayInfo DBC row, mounts the real simulator Player through `Player::Mount`, then runs the production adapter through PartyBotEngine/CoreAction. It asserts `mountStarted=1 registered=1 selected=1 accepted=1`, and verifies mount ID becomes zero while selection/TargetGuid, victim/combat, Player health/power, hostile health and ThreatManager remain unchanged. It also replays the old mounted snapshot after success and requires a live-state Useless rejection, changes selection after evaluation and requires a side-effect-free Impossible rejection plus explicit dismount cleanup, and confirms taxi-flight snapshot state produces no candidate. Trusted push [#44964395002](https://github.com/tyrael9/core/actions/runs/44964395002) logged `display=4 mountStarted=1 registered=1 selected=1 accepted=1 alreadyDismountedRejected=1 selectionDriftRejected=1 raceCleanup=1 taxiNotProposed=1` and reached final `Runtime PASS`. Artifact: [partybot-simulator-3fb1621fccbaecd5ef0f88313bf66af3cfdaa034](https://github.com/tyrael9/core/actions/runs/44964395002/artifacts/14731595715); matching PR build [#44964399919](https://github.com/tyrael9/core/actions/runs/44964399919) passed the full Linux ARM64 / Vanilla 5875 build.

Coverage update (2026-11-22; all seventeen generic adapters trusted-runtime validated):

- The five-Player Group-backed point-movement snapshot integration in `RunEngineCoreRealGroupThreatSnapshotSmokeTest` starts Engine-owned and legacy Point generators on distinct real Group members, retains an idle member and invokes the production `PartySnapshotBuilder::GetOrBuild`. Trusted push [#44961184939](https://github.com/tyrael9/core/actions/runs/44961184939) logged `group=1 engineStarted=1 engineCopied=1 legacyStarted=1 legacyUnowned=1 idleEmpty=1 engineRestored=1 legacyRestored=1 idleUnchanged=1` and the dedicated PASS marker. Implementation: `a7297c0`; hard failure gate: `846d00b`.
- `StopAutoAttackAction` now has a trusted-runtime-validated active-cast refusal case. Commit `cfdab47` starts a real non-triggered Player Lesser Heal (2050) while the bot is attacking, deliberately leaves `currentSpellId=0` in the snapshot, and confirms live Core preflight rejects with `stop_auto_attack_non_melee_spell_in_progress`. The trusted log reports `activeCastSelected=1 activeCastRejected=1 activeCastCleanup=1`; the cast, victim, melee state, selection, combat state and reverse attacker reference remain intact until explicit test cleanup.
- Both new gates passed the full fixture-backed Vanilla 5875 simulator on code head `cfdab47` in trusted push [#44961184939](https://github.com/tyrael9/core/actions/runs/44961184939), which reached final `Runtime PASS`. Its matching PR build [#44961189357](https://github.com/tyrael9/core/actions/runs/44961189357) passed pure Engine tests, report collector, configure, full Linux ARM64 server/realm build and harness syntax. Simulator artifact: [partybot-simulator-cfdab4714ff69223b4e56c57e144bf0556c5b92f](https://github.com/tyrael9/core/actions/runs/44961184939/artifacts/14730086190).

Current-head validation:
- PR CI [#44874582915](https://github.com/tyrael9/core/actions/runs/44874582915) passed pure tests, report collector, configure, full Linux ARM64 Core build and harness syntax.
- Trusted push [#44874579164](https://github.com/tyrael9/core/actions/runs/44874579164) passed the same stages and the complete fixture-backed Vanilla 5875 simulator through final `Runtime PASS`. FaceTarget reported `requestAccepted=1 facingComplete=1 positionPreserved=1 targetStatePreserved=1 alreadyFacingNoOp=1 staleFriendlyRejected=1 movingRejected=1`; the enclosing target fixture reported `cleanup=1`.
- Artifact [partybot-simulator-f6986c8](https://github.com/tyrael9/core/actions/runs/44874579164/artifacts/14695646802) contains the complete trusted runtime logs.
All seventeen adapters remain deliberately unregistered in the production NewEngine registry and have trusted Core runtime fixtures. CancelOwnCastAction's full PREPARING/replacement, DELAYED Fireball, CHANNELED Mind Flay and fail-closed threat matrix passed push [#45063532285](https://github.com/tyrael9/core/actions/runs/45063532285). These demonstrate narrow generic operations, not a complete target policy or playable combat AI.
## Production action readiness — still open

- Register audited production generic/class/role Core adapters with structured outcomes.
- Revalidate GUID, target life/relationship, map/instance, range, LOS, spell, resource, cooldown and control state immediately before every adapter side effect.
- Typed PointMovementTerminal and ItemUseTerminal sources are implemented, bounded and correlated; do not infer completion from generic generator finalization or adapter return. Add a dedicated typed terminal/result source for each future asynchronous Core action kind before exposing dependent continuations.
- Complete action-specific threat forecasts and hard safety policy before enabling actions which can cause threat/CC/resource/movement side effects.
- Extend trace facts for missing state-machine/boss context and close remaining cross-map/deployment diagnostics gaps.
- Add in-game tests separately from fixture-backed CI, and keep Legacy as the default until an explicitly approved test-realm validation.

## Validation vocabulary

- Committed: source and documentation are present in the branch.
- CI passed: the latest relevant workflow run completed successfully.
- In-game tested: a scenario was exercised on a test realm.
- Deployed: the user explicitly approved and performed the intended server update.

A CI pass is never an in-game test and never authorizes deployment.


## Core-backed headless combat simulator

The simulator design and pinned-Core API audit are in CORE-COMBAT-SIMULATOR.md. This is intended as a third test layer:

1. pure decision-engine tests (fast, isolated policy logic);
2. Core-backed headless scenarios (real vMaNGOS damage/threat/target/death behavior, no client);
3. live realm tests (networking, client, lifecycle and long-duration behavior).

The initial audit confirmed a useful seam: `MapManager::CreateTestMap` / `DeleteTestMap`, public `Map::Add` / `Map::Update`, `Creature::Create`, `Unit::Attack`, `Unit::DealDamage`, `Unit::AddThreat` and `ThreatManager`. However, test-map construction depends on initialized global Core services (DBC/ObjectMgr, terrain, persistent state, world configuration and related managers). A standalone object-only test is insufficient.

The opt-in `PartyBot.Simulator.Enable = 1` mode runs a real Core map create/register/delete lifecycle check plus a Stage B actor/update/combat scenario, then exits through the normal WorldRunnable shutdown path. It refuses to start unless `WorldDatabase.Info`, `CharacterDatabase.Info`, `LoginDatabase.Info` and `LogsDatabase.Info` all point to schema names beginning with `PartyBot.Simulator.DatabaseNamePrefix` (default `partybot_sim_`). Simulator mode also skips PID-file creation, realm-online/offline updates, account cleanup, mass-mail processing and all client-facing listeners. Set `PartyBot.Simulator.MapId` to a valid dungeon/raid map (default 33). Run `mangosd` with a disposable copy of all four DBs and the normal client data directory; it does not open the world, RA or SOAP listeners. A successful exit requires map registration/cleanup and the Stage B Core actor/update/damage/threat/target-switch/cleanup assertions. The startup audit found a candidate hook in `Master::Run`: immediately after `sWorld.SetInitialWorldSettings()`, before `WorldRunnable` and before the world listener is opened. Startup already performs DB writes and starts background workers, so simulator mode must use a dedicated disposable DB/configuration and reuse normal shutdown/cleanup; it cannot simply return early. `Map::Update(diff)` takes an explicit diff but still reads wall-clock/global services, so fixed diffs alone do not prove deterministic full-map ticks. The implementation must test or isolate those dependencies. The fixture-backed runtime test has now exercised the temporary Creature scenario; see the current status below. Do not connect the PartyBotEngine executor until the wrapper reports a clean end-to-end pass.


The Stage B source audit has now verified the temporary-Creature lifecycle contract:
- Create actors only from loaded `CreatureInfo` templates and explicit test positions.
- Call `Creature::AIM_Initialize()` before replacing the template AI. It initializes the `MotionMaster` as well as selecting AI. `Creature::SetAI` is a raw pointer setter; delete the prior AI explicitly before installing the simulator-owned probe AI.
- Do not tick the map before Stage B actor setup; the first meaningful map tick occurs after all simulator actors have valid movement generators.
- In an empty headless instance, ordinary non-active Creatures are not guaranteed to receive `Creature::Update`: `Map::UpdateCells` visits cells around players and active non-player objects. Mark simulator actors active before `Map::Add`, and assert the custom AI update counter advances after a tick. Respect the configured wall-clock cell-update cadence; do not count an empty map tick as an actor update.
- Check template-driven spawn spells: `Map::Add` invokes `Creature::CastSpawnSpell()` after insertion.
- Detach temporary actors with `Map::Remove(creature, false)`, then explicitly destroy them. Never use `remove=true` for these actors because that path can save respawn time.
- Remove/destroy every actor before `MapManager::DeleteTestMap`.

The first Core-backed scenario must report separate assertions for actor insertion/lookup, real `Unit::DealDamage` health/death effects, real threat references, `ThreatManager::getHostileTarget` selection and switching, custom `CreatureAI::UpdateAI` callback delivery, and cleanup. Calling a Core method directly is valid evidence for that method's semantics, but must not be presented as proof that a full autonomous combat loop or map tick executed it.


### Stage B Core Creature damage/threat smoke test (runtime and runner gate passed)

The opt-in simulator now attempts a three-Creature scenario on its isolated test map. It chooses an ordinary non-NPC, non-civilian, non-pet normal-rank template with no immunities or spawn/script side effects, plus a mutually hostile faction-template pair from the loaded DB/DBC data. It creates a threat owner plus two hostile actors and verifies each actor is registered by `Map::GetCreature`. Each actor first runs `Creature::AIM_Initialize()` and then replaces the template AI with a probe AI before insertion. The actors are active objects; bounded real map ticks must increment all three AI update counters.

The damage sequence uses real `Unit::DealDamage`: target A deals 100, target B deals 105, then B deals 10 more to the threat owner. The assertions require health loss, damage-generated threat references, target A retained below the 110% melee threshold, and target B selected after crossing it. Logs include exact health/damage/threat values, selected GUIDs, AI update counts and cleanup results. The actors are detached with `Map::Remove(actor, false)`, their threat references are cleared, and map lookup must return null before explicit destruction.

This test uses Creature actors, not Player actors, and does not yet exercise spell casts, healing, movement, PartyBotEngine decisions/execution or encounter scripts. It is a smoke test of real Core damage/threat/update paths only. The bounded tick loop uses wall-clock pacing and is not yet a deterministic replay facility. The implementation passed full Linux ARM64 / Vanilla 5875 compile/link CI; this is build evidence only. The optional GitHub Actions runtime runner is implemented in `tools/partybot-simulator/run-ci.sh`. It runs only on trusted branch pushes and only performs runtime work when both Actions secrets are configured: `PARTYBOT_SIMULATOR_DATA_URL` (HTTPS Google Drive share URL to a tar.gz containing the full extracted-data tree: `5875/dbc`, `maps`, `vmaps`, `mmaps`) and `PARTYBOT_SIMULATOR_DATA_SHA256`. The runner validates those directories, starts the deployment's public vMangos database image, clones all four schemas to the required `partybot_sim_*` prefix, runs `mangosd` against those clones and uploads console/file logs for 14 days. It does not access the Oracle realm. If the secrets are not configured, the workflow explicitly skips runtime execution.

The first configured-fixture run exposed and fixed the empty-`MotionMaster` lifecycle bug. The next run confirmed the fix and passed the actual Core scenario: AI update counters `1/1/1`, health reduction, damage-generated threat, 110% target switch, three successful actor cleanups and map deletion. `mangosd` exited successfully. The workflow was marked failed only because the shell runner still matched the old final PASS string containing `ticked`; the runner was corrected to check the actual combat, actor-cleanup and map-lifecycle PASS lines. The later full fixture-backed push run `#44238072768` on `d23d865` passed the corrected runner and the complete simulator, including all P7.3d budget/race assertions.

The Core Creature update/damage/threat scenario and the fixture-backed Stage A-F12 simulator passed on disposable schemas and real 5875 data in push run `#44238072768`; Stage F13 adds a party-shared encounter trace-budget overflow regression with two real PartyBotAI instances. F13 runtime verification is pending the current push CI.

Do not treat the existing pure tests as Core combat coverage. Do not use mocked damage/threat or direct state mutation as proof of Core behavior. The simulator must be bounded, seedable and explicit about remaining nondeterminism. It must not publish or deploy images.


## Threat-impact reservation coverage

The standalone C++14 suite in src/game/PlayerBots/Engine/tests/run_tests.sh now covers the P7.3c coordinator contract without constructing live Core objects: action fan-out across hostiles and actual threat owners, idempotent row refresh, aggregate pending threat, action completion cleanup, bot-owner cleanup when threat is attributed to a pet GUID, wrap-safe deadline expiry, invalid/expired input rejection, and the bounded 128-row fail-closed capacity. This validates only the reservation data structure and lifecycle; P7.3d still needs to connect these values to action eligibility and prove the result against real Core-generated threat.


## Threat budget policy and Engine admission

The standalone suite exercises the P7.3d policy path as well as the P7.3c reservation container. Complete estimates are aggregated per hostile and actual threat recipient; admission subtracts existing in-flight reservations and higher-priority candidates from the same report. Tests cover multi-hostile fan-out, unresolved/duplicate/offline companion and missing-owner cases, primary Pet GUID threshold projection, Pet-targeted reservations with Player-owner cleanup, current-victim handling, stale epochs, execution-time reservation, failed-action rollback and no-selection when projected threat exceeds headroom. Positive complete estimates require a finite bounded reservation duration. Full-fixture generic admission/race coverage passed in push CI #44238072768; direct-heal assist upper-bound coverage passed in #44242344188; primary controlled Pet identity/budget/runtime cleanup passed in #44255823652.


## Core-backed threat budget admission scenario

The combined production five-Player Group/two-add simulator fixture includes the P7.3d budget/race checks and direct-heal-assist component validation. The generic path creates real assist-threat references through Core, reads hostile/member entries with PartySnapshotBuilder, checks 110% melee and 130% ranged projections, and evaluates over-budget and safe Engine candidates. It verifies no ThreatManager/current-victim mutation before damage, compares the Core damage delta with ThreatCalcHelper, tests execution-time reservation races and releases the action reservation. A second snapshot is built immediately before a real non-triggered Player Lesser Heal; the test estimates its direct-heal assist fan-out using current missing health, then compares each hostile's actual ThreatManager delta to its per-hostile upper bound. Push `#44242344188` passed with `upper=85.8/85.8`, `delta=14.5/14.5`. The helper also now enumerates a positive flat `spell_threat` row for the same healed target when Core's effect mask permits it, but this fixture's Lesser Heal has no nonzero flat entry; push `#44251387021` validates the effect-mask integration and full runtime regression only, not a nonzero flat-threat example. Both trusted pushes reached the full simulator `Runtime PASS` and uploaded logs.


Additional P7.3d regressions cover the gap between selection and execution: a competing bot reservation inserted after Evaluate must cause ExecuteSelected to revalidate and refuse execution. The bounded-capacity test starts with 127 unrelated rows and attempts a two-recipient reservation; the first partial row must be rolled back when the second cannot fit, leaving all 127 original rows intact.


## Primary controlled Pet threat snapshot and budget scenario

The production snapshot builder records the online primary Pet returned by each same-map Group Player as a separate companion value. The actual threat owner remains the Pet GUID. Its owner Player GUID is checked against the Group roster and is used only for logical-action cleanup; it is never substituted as the ThreatManager recipient.

The pure suite covers a valid Pet threat row using the Pet's own online/accessible/melee-reachability values and the Core 110%/130% threshold, plus duplicate companion rows, missing/offline owner, offline Pet, Pet current victim, Pet GUID reservation and Player owner ReleaseOwner cleanup.

The full F9 Core fixture creates a real temporary Pet(SUMMON_PET) owned by the Healer, registers it through the Core Pet/Map lifecycle, inserts a 30-point threat reference through Core, and rebuilds the normal five-Player Group snapshot. Assertions require petCreated=1, petSnapshot=1, petBudget=1, petThreat=30, petHeadroom=80, and petMelee=1; Pet is then detached after its HostileReference is removed and without saving or unsummoning persistent pet data. Trusted push CI #44255823652 on 295368c passed against the full Vanilla 5875 fixture, reached the simulator-wide Runtime PASS, and uploaded artifact partybot-simulator-295368c68574cd8f5e3c0e6de8e36aa21a5017e0.

Scope is limited to the primary controlled Pet. Guardians, totems, temporary summoned creatures and charmed units remain Unknown until equivalent owner/companion snapshot support exists.

## Running the full fixture-backed simulator

The PartyBot Core build workflow keeps Google Drive fixture secrets out of pull-request jobs. On this development branch, the full runtime, secret-presence checks and log-artifact upload are push-only. The workflow also declares workflow_dispatch for future use, but GitHub only exposes that manual trigger after the workflow file exists on the repository default branch; this Draft PR has not added it there. The job reports only whether the URL/checksum secrets are present, never their values; it downloads the archive, verifies SHA-256, runs disposable schemas and uploads simulator logs. It has no image-publish or deployment step.

## Encounter trace lifecycle and heartbeat coverage
The encounter lifecycle suite also verifies shard isolation: once a coordinator has an active encounter, snapshots with a different group ID, map ID or instance ID are ignored whether they report combat or idle. They cannot refresh the active encounter's settle clock or close it. A matching source-shard idle snapshot still closes at the exact configured settle boundary. This is pure coordinator ownership coverage; the Core-backed source/destination Map transition fixture remains open.


The pure C++14 suite covers the shared encounter lifecycle and initial roster heartbeat contract without Core object pointers. It verifies process-unique encounter start, party-member/companion combat detection, duplicate start suppression, quiet-settle end, explicit close, uint32 clock wrap, and monotonic sequence allocation. Heartbeat regressions verify that a map/instance coordinator emits once for all bots, rejects invalid intervals, enforces the configured cadence, shares the encounter sequence, resets its gate for a new encounter and remains wrap-safe. The runtime Shadow integration logs one bounded `party_snapshot` line per active encounter interval; it caps members/companions/hostiles at 5/5/8 and includes explicit omitted counts plus a payload-truncated flag.

The heartbeat is an observational trace only. It does not execute actions, alter Core threat/victim state, retain Core pointers, or make the existing Shadow evaluation authoritative. Full bot-state, trigger/action lifecycle, threat samples, and post-fight collection remain separate Phase 3 work.

## Encounter-correlated Shadow decision trace coverage

During an active encounter, the read-only Shadow evaluation emits one bounded decision summary and at most three prioritized candidate records inside the existing per-bot ten-second detail window. Each record receives its sequence from the shared PartyCoordinator, so party heartbeat, summaries and candidates can be ordered under one encounter ID. Candidate fields include snapshot epoch, role, strategy/action, spell ID, action channel, target GUID, finite-priority validity, status and a token-safe reason. Correlated decision records are separately bounded by the ten-second Shadow window (one summary and at most three candidates) and therefore are not silently dropped by the ordinary per-tick legacy diagnostic quota. The event source is `PartyBotEngine::Evaluate` only; it does not call `ExecuteSelected` and is not evidence that a spell/movement action was attempted or accepted.

These records currently rely on the existing pure evaluation/cadence tests plus ARM64 compile/runtime regression. A dedicated log-format parser test and authoritative action-result correlation remain open.

## Encounter-correlated Legacy cast request result trace

The existing `CombatBotBaseAI::DoCastSpell` path invokes `TraceDecision("spell_cast_attempt", ...)` immediately before the real `Player::CastSpell` call, then invokes `TraceDecision("spell_cast_result", ...)` with the actual synchronous `SpellCastResult`. PartyBotAI emits paired `cast_request_attempt` / `cast_request_result` records sharing an `action_id`. During Core `Spell::prepare`, the owning PlayerAI binds that attempt once to the root Spell object by matching spell ID and any Unit target GUID Core exposes. Destination-location spells intentionally have no Core Unit target GUID, so the original PartyBot target GUID is copied into the Spell trace context separately without changing Core targeting behavior. The root Spell carries only numeric action/encounter IDs and the original trace target GUID; nested triggered spells do not inherit the context. At `Spell::finish`, the PlayerAI callback emits `cast_terminal` with the authoritative `ok` state; `Spell::cancel` sets an interrupted flag before finishing. This handles both synchronous instant completion (terminal can occur before the request-result callback) and asynchronous cast/channel completion (terminal occurs later). Cast lifecycle records consume the shared encounter-wide important-event budget (256 by default, with a hard cap of 1,024) across all PartyBots; the first overflow emits one shared `trace_limit` marker. Runtime limits are configured through `PlayerBot.EngineEncounterMaxImportantEvents`. `SPELL_CAST_OK` still means the request was accepted, while `cast_terminal` reports final Spell outcome; neither means target damage/healing was necessarily applied.

Validation in this slice consists of the C++14/API build plus the full fixture-backed Core regression. The simulator independently proves the Core Player cast acceptance, pending-cast/GCD, completion, interruption, mana and healing semantics, but it does not yet assert the PartyBotAI structured log line itself. A dedicated trace-output parser/integration assertion remains open. Direct raw `Player::CastSpell` sites outside `DoCastSpell`, terminal events after encounter closure and downstream damage/heal application are not yet traced by this hook.

## Encounter heartbeat threat samples and target-change trace

The existing immutable `PartySnapshot` already copies each hostile's real `ThreatManager` references on the map thread. The encounter `party_snapshot` record now emits up to two references per hostile, including unit GUID, threat value in tenths, and online/accessibility/melee-reachability bits. It includes each hostile's total reference count and omitted count; the complete payload remains capped at 1600 characters with the existing `truncated` marker. It does not sort or infer references beyond the order supplied by the Core snapshot.

After a successful `PartyBotAI::AttackStart`, the trace compares the actual Core `GetVictim()` before and after `me->Attack`. During an active encounter, a changed victim emits one `target_change` record with old/new victim GUID, `source=legacy_attack_start`, and the shared encounter sequence. Same-target calls and failed Attack attempts do not emit target-change records. Target changes consume the shared encounter-wide detail budget (1,024 by default, with a hard cap of 4,096) across all PartyBots; runtime limits are configured through `PlayerBot.EngineEncounterMaxDetailEvents`.

This slice does not yet emit coordinator reservation acquire/release/conflict events, health/death transitions, or target changes initiated by other Core sources. No threat values are reconstructed from health or inferred from the selected Shadow candidate.

## Engine threat reservation trace coverage

`DecisionContext` accepts an optional `ReservationTraceSink`; the Legacy PartyBotAI supplies its encounter `DecisionTrace`, while standalone callers and Shadow-only evaluation can leave it null. `PartyBotEngine::ExecuteSelected` emits events at the real budget/reservation coordinator boundaries: budget veto, per-row reservation attempt and accepted/rejected result, partial fan-out rollback, and release after action execution failure. Events preserve action ID, logical owner GUID, actual threat-owner GUID, hostile GUID, threat/headroom/reserved values, expiry and reservation-row count. They are observational; they do not claim that a later Core effect applied.

The pure C++14 suite verifies accepted acquisition, action-failure release, a competing reservation inserted between Evaluate and Execute (budget veto with no second action), and partial multi-recipient capacity failure with rollback of the already-acquired row. It asserts event order, action identity, owner/hostile identity, quantities, rejection reason and release row count. Reservation outcomes consume the shared encounter-wide important-event budget across all PartyBots; the first overflow emits one shared `trace_limit` record. The full fixture-backed ARM64 runtime remains the integration gate for this slice.


## F27 source-to-destination instance transfer regression

The fixture creates a real Stockades dungeon Map (map ID 34) while the source is Razorfen Kraul (map ID 33). This uses a different dungeon map ID because Core rejects entry into another instance of a dungeon map ID while the Group remains bound to the previous instance. It moves the complete five-Player Core Group through `Map::Remove(Player*, false)` and `Map::Add(Player*)`, with two real PartyBotAI observer instances attached. The source encounter must remain active while one PartyBotAI remains on the source Map and close exactly once when the final bot leaves. Both PartyBotAI coordinator references must be cleared by the source `OnMapLeave` callbacks.

After destination insertion, the fixture calls the normal `PartyBotAI::UpdatePartyBotEngineShadow` entry point (Shadow is enabled only in the disposable simulator config). It requires both bots to reacquire the same new `(group,map,instance)` registry shard, verifies a real five-member destination snapshot, and requires a distinct active encounter ID. It then moves every Player back to the source Map, requires the destination encounter's one-shot terminal admission to be consumed, verifies both bot references are cleared and all five Players are restored, and explicitly removes the disposable GroupBind for map 34, then deletes the temporary destination Map. The CI runner requires the F27 PASS marker and exactly three `last_partybot_left_map` end records: the existing F16 regression plus the F27 source and destination closures.

This is a different-Map-ID dungeon transfer regression. It does not yet cover a different Map ID or every production teleport/instance-script ordering. Trusted push CI [#44645889761](https://github.com/tyrael9/core/actions/runs/44645889761) emitted the F27 PASS marker and completed source/destination teardown successfully. The first aggregate runner attempt failed on an F17 trigger-order grep that was not scoped to F17's encounter ID. The gate was corrected; trusted push CI [#44647149956](https://github.com/tyrael9/core/actions/runs/44647149956) later passed the complete ARM64 fixture-backed simulator and final `Runtime PASS`.


## F28 Engine-owned pending action integration

The pure Engine suite covers the Engine-owned cross-tick queue, not only the standalone storage primitive. A concrete Action opts in through GetPendingLifetimeMs; the default is zero, so actions that do not explicitly request a bounded lifetime remain immediate-only. Queue entries contain copied ActionCandidate fields and a context key for group/map/instance/bot/encounter, not Core pointers.

The Engine validates current eligibility at enqueue and repeats Possible/Useful, threat-impact estimation, multiplier priority, channel arbitration and threat-budget assessment when processing the pending queue with a new DecisionContext. Same-channel losers and temporary threat-budget failures can be deferred, but Requeue preserves the original expiry and FIFO ordinal. ResetDecisionState clears pending work; ordinary decision invalidation leaves it for fresh revalidation. PartyBotAI encounter boundaries, map leave, party/instance replacement and shutdown use clear/reset paths.

The tests exercise an action becoming useless after enqueue, a foreign group/map/instance context, priority ordering across same-channel pending actions, and expiry after a deferral. The queue APIs remain disconnected from Legacy and read-only Shadow ticks; F30 invokes the decision-cycle dispatcher only under explicit NewEngine authority.


F28 verification: trusted push CI [#44652673352](https://github.com/tyrael9/core/actions/runs/44652673352) reported `PartyBotEngine tests passed`, completed the Linux ARM64 server/realm build and simulator harness checks, and reached the final Core simulator `Runtime PASS`. PR CI [#44652680243](https://github.com/tyrael9/core/actions/runs/44652680243) also passed the build/test path. The fixture validates Core lifecycle compatibility with pending-queue teardown hooks; direct pending dispatch is exercised by pure C++ tests and is now wired only into the explicit NewEngine decision cycle (F30), not Legacy or Shadow.


## F29 execution authority mode

The runtime exposes three explicit modes through `PlayerBot.EngineAuthority`:

- `0` Legacy: existing behavior and default.
- `1` Shadow: read-only PartyBotEngine evaluation; Legacy remains the sole executor.
- `2` NewEngine: exclusive Engine authority. `PartyBotAI::UpdateAI` returns before Legacy follow/healing/combat/class policy. Unknown settings resolve to Legacy.

The old `PlayerBot.EngineShadow` boolean remains a backward-compatible way to enable read-only evaluation while the authority is Legacy. NewEngine forces Engine evaluation, does not register `shadow_*` candidate probes as executable strategy policy, and processes only actual registered Engine work and pending actions. A reusable generic SelectHostileTargetAction is now implemented and Core-tested but deliberately not registered; no production class/role Core action adapters are registered. An empty registry therefore still deliberately does nothing rather than invoking Legacy. Pure C++ tests cover mode selection; trusted Core-backed runtime Push CI [#44673953340](https://github.com/tyrael9/core/actions/runs/44673953340) now drives the real `PartyBotAI::UpdateAI` with a per-instance NewEngine override and asserts `newEngineTicks=1`, `decisionCycles=1`, `candidates=0`, `shadowPoliciesRegistered=0`, `legacyEntries=0`, `legacyDispatches=0`, and a valid coordinator. The full simulator emitted the dedicated F29 PASS marker and final `Runtime PASS`; PR CI [#44673960390](https://github.com/tyrael9/core/actions/runs/44673960390) passed ARM64 build/tests.


## F30 NewEngine decision-cycle integration

The pure Engine suite exercises the single `ExecuteDecisionCycle` entry point. A selected TTL-enabled action is routed through the Engine-owned pending queue and reflected back into the source report as Executed when same-tick pending dispatch succeeds. Immediate actions reserve their channels before pending dispatch; a pending action on the same channel stays queued and expires at its original deadline if the channel remains occupied. The pending dispatcher shares the immediate action budget and accumulates selected threat impact across pending candidates before evaluating subsequent entries.

The fixture-backed Vanilla runtime still validates Core lifecycle compatibility; live NewEngine action execution remains opt-in and lacks production class adapters.


F30 additionally verifies pending-dispatch threat aggregation. Two different-channel pending actions each estimate 12 threat points to the same hostile/recipient pair; the first is selected and executes, while the combined second projection is deferred and expires at its original deadline.


F30 CI acceptance: trusted push run [#44664709181](https://github.com/tyrael9/core/actions/runs/44664709181) passed the pure suite, report collector, ARM64 build and fixture-backed Vanilla 5875 simulator through final `Runtime PASS`. The F20 shell fixture assertion was updated to require the new `pending_queued=0` field in the complete decision-summary schema; the expected F20 PASS marker appeared on this run. PR run [#44664715713](https://github.com/tyrael9/core/actions/runs/44664715713) passed the pure/build path and correctly skipped the push-only runtime fixture.


## F31 synchronous action result listeners

The Engine exposes a per-instance registry of at most 32 `ActionResultListener` objects. Null, duplicate and over-capacity registration is rejected. Each final dispatcher result emits a value-only `ActionResultEvent` with the copied candidate, nonzero action ID when allocated, result, whether `Action::Execute` was actually attempted, snapshot epoch, dispatch timestamp and reason. The event is delivered even when neither trace nor observer sink is installed. Listener pointers are snapshotted before callback dispatch; registering another listener during a callback only affects later results.

The event represents an Engine dispatch result or synchronous `Action::Execute` return. It does not prove a later Core Spell finished successfully; async Core-terminal events require a separate action-ID correlation and explicit completion stage.


F31 verification: pure regressions cover listener delivery without trace sinks, dispatcher metadata/action ID, null/duplicate/full-capacity rejection and callback-time registration semantics. Current trusted Push CI [#44673953340](https://github.com/tyrael9/core/actions/runs/44673953340) passed those tests, the ARM64 build and full Vanilla 5875 simulator; PR CI [#44673960390](https://github.com/tyrael9/core/actions/runs/44673960390) passed the build/test path. This validates the synchronous dispatcher-result listener boundary only; it does not turn the later `Spell::finish` terminal into the same event.


## F32 Core Spell terminal-result listeners

The Engine owns a bounded CoreSpellTerminalListener registry. Core Spell::prepare binds the current Engine action ID and source bit to the root Spell; Spell::finish later sends a value-only event back through the same PartyBotAI-owned Engine. This terminal stage is distinct from the synchronous ActionResultEvent emitted when Action::Execute returns. The event contains action ID, encounter ID, target GUID, spell ID, completion time and Succeeded/Failed/Interrupted status, with no Core pointer or retained DecisionContext. Listener delivery is independent of DecisionTrace; callbacks use a stable listener snapshot.

Pure tests cover value retention, Succeeded/Interrupted status, null/duplicate/full registration and callback-time registration. Trusted Push CI #44677767691 passed the pure suite, ARM64 build and complete Vanilla 5875 simulator. The real Player heal fixture registered the listener on the same PartyBotAI Engine and received one successful terminal correlated to the original action/encounter/target/spell. PR CI #44677772862 passed the pure/build path and intentionally skipped the push-only fixture. This completes terminal-result transport, not production action adapters or gameplay readiness.

## F33 PendingActionQueue starvation resistance

The queue uses a bounded 3,000 ms age-promotion threshold. Entries waiting less than the threshold retain current revalidated priority-first/FIFO ordering. Once an unexpired entry reaches the threshold, it outranks all not-yet-promoted entries; among promoted entries, the longest wait wins and original FIFO ordinal breaks ties. Unsigned elapsed-time arithmetic is safe across uint32 millisecond wrap because every live TTL is less than 2^31 ms. Duplicate refresh and requeue preserve the original enqueue time, ordinal and expiry.

The executor uses the same comparator after revalidation and refreshes the local priority from the current candidate evaluation before sorting. Pure tests cover the 2,999/3,000 ms boundary, continuous higher-priority arrivals, ordering among promoted entries and clock wrap. An Engine integration test uses same-channel queued work to prove that a long-waiting lower-priority action executes first and the fresh higher-priority action is deferred to the next tick.

Trusted Push CI [#44680955006](https://github.com/tyrael9/core/actions/runs/44680955006), head 5ae65fd4167779a9d98f0c7ccdc34c0aab024e69, passed pure Engine tests, report collector, full Linux ARM64 build and fixture-backed Vanilla 5875 runtime through final Runtime PASS. The same run enforced the F32 terminal-listener marker introduced in run-ci.sh. PR CI [#44680961189](https://github.com/tyrael9/core/actions/runs/44680961189) passed the pure/build path.


## F34 Core-terminal-gated action continuations

An Engine action may register one follow-up candidate through the const ActionContinuationSink in its Engine-owned DecisionContext before starting its root Spell. The queue is bounded to 32 value-only entries and keyed by parent action ID plus encounter, while retaining the parent target/spell identity and owner group/map/instance/bot scope. A matching CoreSpellTerminalEvent with Succeeded status releases the child into the normal PendingActionQueue; Failed, Interrupted, wrong target/spell, foreign encounter, expired TTL or queue teardown must never release it. A small bounded recent-terminal ledger also handles instant spells that finish before a continuation registration call returns.

Released work remains subject to normal PendingActionQueue dequeue revalidation, threat budget, channel arbitration and owner-context checks. It is not executed inside Spell::finish. The simulator's generic heal adapter makes continuation opt-in, preserving unrelated existing heal fixtures. All timestamps in the F34 Core fixture use WorldTimer's monotonic clock so registration TTL and Core terminal timestamps share one time domain.

Pure tests cover the successful path, failure/interruption, identity/context mismatch, expiry, capacity, duplicate parent, late terminal registration and stale post-release context. Trusted Push CI [#44689339405](https://github.com/tyrael9/core/actions/runs/44689339405), head e3be7ef90743b06953ce5caba23ea59de6280c30, passed pure tests, ARM64 build and full Vanilla 5875 runtime. The runtime line logged continuationResult=0 coreTerminal=1 pendingBeforeDispatch=1 dispatchSelected=1 dispatchExecuted=1 dispatchRejected=0 dispatchStale=0 continuationExecuted=1 continuationEnqueued=1 continuationDispatched=1; F34 and F32 markers and final Runtime PASS were present. PR CI [#44689346106](https://github.com/tyrael9/core/actions/runs/44689346106) passed the pure/build path.

## F35–F38 typed dependency and queue-pressure acceptance (complete)

Pure C++ regressions cover AND prerequisites, mixed success/failure and event sources, alternative atomicity and priority/FIFO selection, rejected branches, late registration, out-of-order prerequisites, latest-terminal TTL origin, uint32 clock wrap, failed-parent rejection, expiry, capacity, duplicate/tombstone behavior, stale context, teardown and ready-backlog preservation under a full PendingActionQueue. Trusted fixture-backed runs [#44702889745](https://github.com/tyrael9/core/actions/runs/44702889745), [#44704096882](https://github.com/tyrael9/core/actions/runs/44704096882), [#44713147805](https://github.com/tyrael9/core/actions/runs/44713147805), [#44715114823](https://github.com/tyrael9/core/actions/runs/44715114823) and [#44716873212](https://github.com/tyrael9/core/actions/runs/44716873212) passed the required runtime gates. The last run passed pure tests, report collector, ARM64 server/realm build and the complete Vanilla 5875 simulator through final Runtime PASS.

## F39 movement terminal semantics — implemented and runtime-verified

The Engine-only `MotionMaster::MovePointForEngine` path preserves legacy `MovePoint` and `MovementInform` behavior. The correlated PointMovementGenerator records natural spline completion and emits `Reached` only when the final Player position is within the configured 3D tolerance; forced cleanup emits `Interrupted`, and natural completion outside tolerance emits `Failed`. The pure suite verifies late registration, successful dispatch, Interrupted rejection and Failed/destination-mismatch rejection. Trusted Push CI [#44795113292](https://github.com/tyrael9/core/actions/runs/44795113292) proves a real Player reached the destination, released and dispatched its follow-up, and emitted Interrupted when `ClearType` forced cleanup. PR CI [#44795123687](https://github.com/tyrael9/core/actions/runs/44795123687) passed pure tests and ARM64 build.

## F40 item-use lifecycle audit — source behavior and initial Core baseline

`HandleUseItemOpcode` performs pre-cast validation and may bind an item before `CastItemUseSpell`. `Player::CastItemUseSpell` fans one request out across all valid ON_USE prototype slots; later children are triggered. `Spell::finish` / `Spell::cancel` are per-child outcomes, not an item-use root result. `TakeCastItem` and `TakeReagents` mutate charges/counts independently and at different points for immediate and delayed casts.

The first Core fixture (item 118 / Spell 439) proved a real potion effect and item consumption, plus a fresh zero-charge rejection that retained the item. That fixture was single-slot evidence only.

## F42 item-use aggregate — pure tests and multi-slot Core fixture

The implemented bounded value-only tracker separates:
- The root request (`itemUseId`) and ON_USE fan-out-close boundary.
- Each registered child Spell (child ID, prototype slot, Spell ID, triggered bit and authoritative finish/cancel terminal).
- Independent item mutation facts from `TakeCastItem` / `TakeReagents`.

Each child is registered before Core `Spell::prepare`, so synchronous terminals are safely correlated. The root publishes only after dispatch is closed and all registered children have settled; delayed children remain pending until their terminal or bounded expiry. Invalid SpellEntry slots are marked skipped rather than miscounted as failed children. Mutation events do not imply spell success, and spell success does not imply mutation. Inventory mutation also invalidates cached Engine decisions.

The Engine publishes a value-only `ItemUseTerminal` event and supports a typed continuation prerequisite matched by root ID/status/history. Continuations still enter the normal bounded pending queue and undergo fresh next-dispatch eligibility/context checks.

Pure C++14 coverage in `tests/PartyBotEngineTests.cpp` includes:
- Synchronous multi-child fan-out where the first child terminal occurs before dispatch close.
- Delayed child settlement and mixed/all failure/interruption aggregate outcomes.
- Separate mutation evidence, including interruption after a mutation.
- Capacity, skipped slots, duplicate reports, bounded TTL, late-child expiry and uint32 clock wrap.
- ItemUseTerminal correlation, recent-terminal history, queued-success handling and ordinary pending continuation dispatch.

The Core simulator fixture retains the real single-slot success/zero-charge rejection cases and adds a disposable two-ON_USE-slot prototype. It checks two actual Core child Spells, first child non-triggered and second triggered, the root aggregate, both independently observed finite-charge mutations and cleanup/restoration of the modified prototype. Trusted push [#44839748022](https://github.com/tyrael9/core/actions/runs/44839748022) passed this multi-slot stage.

The follow-up real delayed ON_USE fixture uses Vanilla item 1402 (Brimstone) and spell 143 (Fireball, 2,000 ms cast time). It runs two isolated Player/item cases through the real Core item-use/Spell lifecycle. In the first, the cast is prepared and interrupted before `TakeCastItem`; the item remains at `-5` charges. In the second, Core performs the delayed-cast charge mutation first (`-5` to `-4`), the fixture then cancels the pending Spell before impact, and verifies the mutation event identity/phase, Interrupted child terminal, unchanged target health and no pending root. Both Players and the target are cleaned up.

Trusted push [#44852141749](https://github.com/tyrael9/core/actions/runs/44852141749) passed the complete ARM64 build and fixture-backed run. Its log reported `preInterrupted=1 preUnmutated=1 preCharge=-5>-5 postInterrupted=1 postMutation=1 mutationBeforeEffects=1 mutationIdentity=1 mutationCount=1 postCharge=-5>-4 postNoImpact=1 postTerminals=1 cleanup=1/1/1`, followed by the F42 PASS marker and final Runtime PASS. Artifact: [partybot-simulator-dfdfdf0](https://github.com/tyrael9/core/actions/runs/44852141749/artifacts/14685618923).

CI evidence:
- PR CI [#44839755150](https://github.com/tyrael9/core/actions/runs/44839755150) passed pure Engine tests, report collector, configure, full Linux ARM64 Core build and runtime-harness syntax. The fixture runtime was skipped on PR by design.
- Trusted push [#44839748022](https://github.com/tyrael9/core/actions/runs/44839748022) is the corrected-gate closure run: all pure tests, report collector, configure, ARM64 build, fixture-backed simulator and final Runtime PASS succeeded. F42's required delayed-use/cancellation evidence is now fully CI-closed by trusted push [#44852141749](https://github.com/tyrael9/core/actions/runs/44852141749); the two real-Core cancellation cases verified both sides of charge mutation.

Remaining optional item-use coverage: a separate count-based stackable consumable and item-as-reagent mutation fixture have not been added. The real-Core delayed charge-based ON_USE cancellation-before/after-mutation scenarios required for F42 have passed.

## Production action readiness — still open

Seventeen reusable generic adapters are implemented and have action-specific Core preflight, trusted-runtime fixture coverage and matching PR ARM64 build coverage. ChaseTargetAction's thirteenth-adapter matrix covers live-victim MoveChase acceptance, same-target suppression, stale Follow rejection, valid Follow supersession, Core's Chase-expiry cleanup of the prior Follow, already-melee-reachable no-op, live UNIT_STATE_CAN_NOT_MOVE rejection after candidate selection, stale-victim rejection and unrelated Point preservation; trusted push [#44990342234](https://github.com/tyrael9/core/actions/runs/44990342234) reached final Runtime PASS. StopStaleChaseAction (fourteenth) and StopChaseAction (fifteenth) each have trusted accepted/rejected/cleanup matrices; StopChase trusted push [#44994895905](https://github.com/tyrael9/core/actions/runs/44994895905) reached final Runtime PASS. MoveDistanceAction (sixteenth) wraps Core MotionMaster::MoveDistance; trusted push #44998862867 (https://github.com/tyrael9/core/actions/runs/44998862867) verifies live Follow and Chase preservation/restoration, state/threat invariants, unrelated Point rejection, victim-drift rejection and cleanup, then final Runtime PASS; matching PR #44998866883 (https://github.com/tyrael9/core/actions/runs/44998866883) passed ARM64 build. CancelOwnCastAction is the seventeenth; its PREPARING/replacement, delayed Fireball and channelled Mind Flay matrices all passed trusted runtime [#45063532285](https://github.com/tyrael9/core/actions/runs/45063532285), including fail-closed Unknown-threat dispatch, matching Interrupted terminals, delayed-impact suppression, channel aura removal and cleanup. All seventeen remain intentionally unregistered in NewEngine; Legacy remains the default and NewEngine has no Legacy fallback.

StopChaseAction is the fifteenth F43 adapter. It cancels only a current native Chase whose live target still equals the Player's current victim and snapshot GUID. Core MovementExpired(false) also expires contiguous underlying Chase/Follow generators, so unrelated movement below the Chase is rejected before mutation and Follow must be reissued by policy. Postconditions preserve victim, selection, target, combat/melee flags, current Spell slots, health/power, attacker reference and ThreatManager state. Trusted push [#44994895905](https://github.com/tyrael9/core/actions/runs/44994895905) verifies accepted stop, Follow cleanup, stale-snapshot rejection, unrelated Point preservation, victim drift between evaluation and dispatch and cleanup, then final Runtime PASS.

MoveDistanceAction is the sixteenth F43 generic adapter. It wraps Core MotionMaster::MoveDistance, delegates destination/LOS/PathFinder reachability to Core, and requires a live current victim plus matching current Chase or party Follow. Native DISTANCING_MOTION_TYPE temporarily overlays the existing targeted generator; Core retains and restores the same generator on expiry. Trusted push #44998862867 (https://github.com/tyrael9/core/actions/runs/44998862867) logged followStarted=1, followRosterCaptured=1, followSelected=1, followDistanceStarted=1, followPreserved=1, followRestored=1, chaseSelected=1, chaseStarted=1, chasePreserved=1, followStillPresent=1, chaseRestored=1, pointRejected=1, victimRaceRejected=1 and cleanup=1, plus the expected accepted Core reason and final Runtime PASS. Matching PR ARM64 build #44998866883 (https://github.com/tyrael9/core/actions/runs/44998866883) passed. Artifact: partybot-simulator-2beecf67 (https://github.com/tyrael9/core/actions/runs/44998862867/artifacts/14744887692).


## F44 — five-member Group DPS assist handoff and snapshot invalidation

The F44 Core fixture uses five real Players in a Core Group, assigns the Main Tank through Group::SetMainTank, and attaches PartyBotAI role providers to the DPS bot and healer. PartySnapshotBuilder supplies the five-member roster, live role IDs, Main Tank victim, healer-peel hostile reference, and current bot victim/selection. A test-only CC row is overlaid on the copied value snapshot because the current builder does not yet infer CC protection from live auras.

The scenario stages Main Tank target selection, rebuilds a new snapshot, starts Core auto-attack, and checks that both successful actions invalidate the coordinator cache. It then captures the cached old target, retargets the Main Tank through Core, explicitly invalidates the cache, and verifies the rebuilt snapshot sees the new Main Tank target while the DPS bot still attacks the old one. The same DpsAssistTrigger stages selection and auto-attack to hand the bot to the new target. The fixture requires full Group disband, five Player session cleanup, adapter restoration and hostile actor cleanup.

## F44 — trusted five-Player Main Tank assist handoff

Trusted Push [#45074121261](https://github.com/tyrael9/core/actions/runs/45074121261) emitted the required exact PASS marker and completed the final Core simulator Runtime PASS. The scenario uses five real Core Group Players, real PartyBotAI role providers for the ranged-DPS bot and healer, Group::SetMainTank, and PartySnapshotBuilder snapshots. It verifies the healer role and healer-peel victim, Main Tank victim priority, CC veto overlay, staged Core selection then auto-attack, immediate cache invalidation after both successful Engine actions, stale cached view before explicit host invalidation, fresh five-member snapshot after the Main Tank retarget, and DPS attack handoff from its prior victim to the new Main Tank target. Full Group, Player session, AI-adapter and hostile actor cleanup is required.

Matching PR ARM64 build [#45074126327](https://github.com/tyrael9/core/actions/runs/45074126327) passed. Artifact: [partybot-simulator-f50c79e](https://github.com/tyrael9/core/actions/runs/45074121261/artifacts/14774942008). External human Player target changes still need a host invalidation signal or the 250ms snapshot freshness bound. The CC-protected row remains a test-only overlay because the builder does not yet infer CC protection from live auras. DpsAssistTrigger remains unregistered in production NewEngine.


## F45 — count-based item-use mutation coverage (trusted-runtime validated)

The Core fixture adds a real stackable Minor Healing Potion item 118 / spell 439 case. It casts from a stack of two and requires successful healing, a surviving one-item stack, and exactly one CountChanged mutation with the same Item GUID, BeforeEffects phase and count 2→1; the Core fixture's Player heal is delayable under spell batching, so TakeCastItem records the stack decrement before the effect resolves.

A second isolated Player temporarily uses the same spell with item 118 configured as a reagent of count two. Core's cast-item/reagent special case requires three units including the cast item, clears m_CastItem during TakeReagents, consumes the stack 3→0, and must emit one GUID-less ReagentConsumed event in BeforeEffects with no duplicate TakeCastItem event. The fixture restores the SpellEntry reagent arrays and requires session cleanup. Pure C++ tests accept both mutation shapes and reject a GUID-less CountChanged.


Trusted Push [#45076438039](https://github.com/tyrael9/core/actions/runs/45076438039) completed the F45 real-Core fixture and final Runtime PASS. Its diagnostic was `prototype=1 stackUse=1 stackCount=2>1 stackHeal=858>969 stackMutation=1 stackKind=CountChanged stackPhase=BeforeEffects stackCleanup=1 reagentConfigured=1 reagentUse=1 reagentCount=3>0 reagentHeal=858>969 reagentMutation=1 reagentKind=ReagentConsumed reagentPhase=BeforeEffects reagentGuidZero=1 reagentCleanup=1`. The exact PASS marker is required by `tools/partybot-simulator/run-ci.sh`. Matching PR ARM64 build [#45076443461](https://github.com/tyrael9/core/actions/runs/45076443461) passed. Artifact [partybot-simulator-945ad2f](https://github.com/tyrael9/core/actions/runs/45076438039/artifacts/14775915604).

## F46 — bounded self-utility spell discovery audit

The trusted Core simulator now enumerates the loaded Vanilla 5875 SpellEntry table and emits only positive, non-passive, self-targeted aura spells that satisfy the strict audit profile: safe stat/resistance/speed/water-breathing aura types only; target A is caster and target B is empty; both caster and target procs are suppressed; no SpellScript/ScriptMgr entry or spell-script-target row; no SpellThreatEntry or SpellProcEvent; no proc fields; no trigger-child spell; no periodic damage/healing aura; no area/chained targets; no reagents or totems. Each candidate includes Core spell ID/name, family, aura type, mana/power, cast time, range, GCD and recovery fields.

This is a discovery/audit gate only, not a playable Engine action. Trusted push [#45092309299](https://github.com/tyrael9/core/actions/runs/45092309299) scanned 22,424 SpellEntry rows and found 140 positive self-aura shapes, but `casterProcSuppressed=0`, `targetProcSuppressed=0` and `strictCandidates=0`. Core's ordinary non-triggered positive casts may set helpful-ability proc flags; F46 therefore records a legitimate zero-candidate outcome and does not infer NoThreat from positive aura metadata. The item-backed path is audited separately in F47.


## F47 — bounded item-backed utility discovery audit (trusted-runtime validated)

Core's `Spell::prepareDataForTriggerSystem` takes a different proc path when the spell carries `m_CastItem`: a positive item spell sets `m_canTrigger=false`. Core contains narrow family-specific exceptions, so the audit explicitly excludes Mage, Warlock, Hunter, Paladin and Priest rather than assuming every positive item spell is proc-free.

The trusted simulator enumerates the loaded `ItemPrototypeMap`, inspects every ON_USE slot and accepts an item only when its complete ON_USE fan-out consists of positive, non-passive caster-only safe aura spells with no ScriptMgr/script-target rows, spell-threat/proc-event rows, proc fields, trigger children, periodic paths, reagents, totems, area or chained targets. Trusted push [#45094674738](https://github.com/tyrael9/core/actions/runs/45094674738) passed the full simulator through final Runtime PASS: 17,707 item prototypes, 3,609 items with ON_USE slots, 3,609 ON_USE slots inspected, 29 eligible item prototypes. Artifact [partybot-simulator-83b1541](https://github.com/tyrael9/core/actions/runs/45094674738/artifacts/14781869809).

This is still candidate discovery, not a production item action. It deliberately preserves the ordinary spell-path zero-candidate result from F46 and does not relax the threat/proc gate.

## F48 — real item-backed utility execution (trusted-runtime validated)

Trusted push [#45097019380](https://github.com/tyrael9/core/actions/runs/45097019380) passed the full Linux ARM64 / Vanilla 5875 build and fixture-backed simulator on commit `7ed010c35f940d9625b62b5bd0444f8d351093a2`, ending with final `Runtime PASS`; matching PR build [#45097024271](https://github.com/tyrael9/core/actions/runs/45097024271) passed. The real Vanilla Elixir of Minor Agility (item 2457 / spell 2374) passed Core prototype, CanUseItem and readiness checks; Core applied the self-targeted Lesser Agility aura and agility increased 40→44. The typed root reported one successful non-triggered child and one independent CountChanged mutation for the original Item GUID, stack 2→1. After clearing only GCD, the actual item/category cooldown made `IsSpellReady` false; an immediate second `CastItemUseSpell` produced one failed child, no mutation, no second stat change and count remained one. Pending roots cleared and the Player/session/AI cleaned up. Artifact [partybot-simulator-7ed010c](https://github.com/tyrael9/core/actions/runs/45097019380/artifacts/14783966868).

F48 remains Core runtime evidence only: it did not add a production item-use action or strategy.

## F49

Implementation follow-up `2db0af075dc5ccb66ef561f927e6cf559befaa34` also extends both `PartyBotEngine.cpp` candidate identity comparisons with item GUID, entry, inventory position and requested ON_USE slot. This preserves distinct value-only inventory requests during continuation matching and pending-dispatch reconciliation. Trusted runtime validation remains pending. — Engine-selected item-backed utility action contract (implementation in progress)

The simulator-only `CoreAction` adds stable value-only item identity to `ActionCandidate`: item GUID, item entry, encoded inventory position and requested ON_USE slot. Evaluation resolves the current Player-owned item and requires the exact inventory identity, Core `CanUseItem`, a fully bounded ON_USE fan-out, no current combat/cast and current Core spell readiness. The `NoThreat` estimate is available only for the F47 positive item-cast path; ordinary positive non-triggered spells remain excluded by F46. The final CoreAction preflight repeats item identity, ownership, position, slot, fan-out and cooldown checks on the map thread before calling `Player::CastItemUseSpell`.

The fixture first selects a valid item then destroys it before dispatch, requiring side-effect-free rejection with no ItemUse root or mutation. It then executes a fresh item through the real Engine selection/executor, checks the Engine action ID in the resulting ItemUseTerminal, Core aura/stat/count effects, and a cooldown-blocked repeat rejected during evaluation. The simulator-only class is not registered in production NewEngine. Await trusted CI/runtime results before closing F49.




## F61a — multi-add Tank retarget and complete competitor-threat gate (trusted-runtime accepted)

Trusted Core run [#47461416116](https://github.com/tyrael9/core/actions/runs/47461416116) passed the repeat of F61a: Tank threat 20→220, DPS threat 60, healer threat 150 and highest other party threat 150. Tank exceeded the 130% ranged threshold (195), Core switched the second add's actual victim to Tank, preserved the first add, retained CC/Main Tank vetoes and cleaned up. The Test-map stage matrix reported `tankMultiTargetRetarget=1`; GDB/wrapper exited 0 and aggregate Runtime PASS completed. Matching PR-safe [#47461419576](https://github.com/tyrael9/core/actions/runs/47461419576) passed pure tests, report collector, Configure, full ARM64 / Vanilla 5875 build and harness syntax; private runtime skipped by policy.

The initial trusted attempt [#47432682508](https://github.com/tyrael9/core/actions/runs/47432682508) remains negative evidence: Tank threat 20→80 passed the DPS-only comparison but failed against the healer's possible assist-threat row, so Core retained the DPS victim. F61a is accepted only at its bounded simulator scope; no production Tank action or strategy is registered.

## F61b — repeated multi-add Tank target churn (trusted-runtime accepted)

Trusted run [#47461416116](https://github.com/tyrael9/core/actions/runs/47461416116) passed the second independent select/invalidate/fresh-snapshot/attack sequence. A third hostile attacked the healer; the Tank selected the healer-priority candidate (320), raised real Core threat 0→200 against zero competing threat, became the third add's actual victim and preserved both earlier Tank victims. The Test-map matrix included `tankMultiTargetChurn=1`; all five Players, actors and sessions cleaned up, GDB/wrapper exited 0 and aggregate Runtime PASS completed. Artifact [#15907716521](https://github.com/tyrael9/core/actions/runs/47461416116/artifacts/15907716521).

**Boundary:** F61b demonstrates consecutive target acquisition and prior-victim retention in a controlled five-Player simulator, but the third add began with no competing threat row (highest other-party threat 0). It does not add a second round of contested healer-threat arbitration, autonomous rotations or production Tank behavior.

## F61c — stale-target removal before attack (trusted-runtime accepted)

The Core fixture starts a fourth live hostile on the healer after F61b has acquired the third add. The Engine selects that fourth GUID; the test then removes its Creature from the actual Core Map before the separate attack stage. After cache invalidation and rebuilding a complete snapshot, the fourth GUID must be absent. Re-evaluation must not produce a `core_attack_target` candidate or any candidate for the removed GUID, and must select no action, while the first three adds remain alive and continue targeting Tank. Safe Map removal, cleanup and a dedicated Test-map stage are mandatory.

F61c's trusted Core-runtime acceptance passed in [#47484065345](https://github.com/tyrael9/core/actions/runs/47484065345), with matching PR-safe validation [#47484068642](https://github.com/tyrael9/core/actions/runs/47484068642). F61d's retained-report dispatch rejection and F62a's Warrior Taunt Core lifecycle subsequently passed together on code head [2246c1b](https://github.com/tyrael9/core/commit/2246c1bef51f52724711697f11ca41acee805955), trusted [#47502634880](https://github.com/tyrael9/core/actions/runs/47502634880), PR-safe [#47502638962](https://github.com/tyrael9/core/actions/runs/47502638962).
## F62a — Warrior Taunt Core lifecycle (trusted Core runtime validated)

The combined trusted run [#47502634880](https://github.com/tyrael9/core/actions/runs/47502634880) on code head [2246c1b](https://github.com/tyrael9/core/commit/2246c1bef51f52724711697f11ca41acee805955) runs this fixture after the F61 multi-add tests but before the real five-Player Group/session teardown, keeping the instance Map alive for the complete scenario. The fixture casts Warrior Defensive Stance (71) and Vanilla Taunt (355) through real non-triggered Core `CastSpell`: form becomes 18; the hostile switches its actual victim from the party member to the Warrior; Core sets Tank and prior-victim threat to 100; the Taunt Aura is observed, removed, and temporary threat remains 0 while permanent threat is retained. The marker requires the stance/spell-known and spell-shape checks, no-damage-effects check, seeded threat, accepted cast, victim switch, threat normalization, Aura application/removal, permanent-threat retention and full cleanup. All fields were 1; `tankTauntCore=1`, the full Test-map matrix and five-Player cleanup passed, simulator `passed=1 exitCode=0`, GDB/wrapper exit 0 and aggregate Runtime PASS completed. Artifact [#15925781106](https://github.com/tyrael9/core/actions/runs/47502634880/artifacts/15925781106). Matching PR-safe [#47502638962](https://github.com/tyrael9/core/actions/runs/47502638962) passed public tests/build/harness; private fixture runtime skipped by design.

**Boundary:** F62a validates only the named Warrior stance/Taunt Core spell lifecycle; it is not an Engine action.

## F62b — Warrior Taunt Engine action and Core dispatch (bounded trusted-runtime accepted)

F62b adds the first Engine-facing class-specific Tank action over the existing PartyBotEngine. PartySnapshot carries a value-only Warrior Taunt spell profile (spell ID, accepted shape, power type/cost, readiness and GCD); PartySnapshotBuilder discovers spell 355 from the existing Warrior Tank spell list and captures live hostile CC protection from Core Aura state. TankTauntTrigger proposes a candidate only for a unique, current same-Map/instance hostile attacking a unique, live, non-Tank party member. TankTauntAction is a CoreAction; final map-thread PartyBotAI preflight re-resolves Group/victim/Map/instance identity and re-checks Defensive Stance, spellbook, readiness/GCD, resource, immunity, range, LOS and CC before non-triggered Core CastSpell. The exact SPELL_EFFECT_ATTACK_ME permanent-threat delta is included in the existing threat budget/reservation path. Missing, duplicate or unreadable spell/threat facts fail closed. This slice is deliberately limited to Warrior Taunt 355; no Tank/DPS/Healer combat strategy or Taunt action is production-registered.

Pure tests cover positive candidate selection, exact threat delta, missing/duplicate threat and spell facts, wrong resource/unaffordable/unsupported spell profiles, CC/Main Tank/current-victim rejection and CoreAction final-preflight/cast rejection. The trusted Core fixture on [f4c0c65](https://github.com/tyrael9/core/commit/f4c0c657ad17ac28b238c016b2f87345dc9ec051) proves Group/setup and Defensive Stance; real snapshot/profile and candidate selection; an injected same-category live GCD; final preflight rejection with no Aura/threat/victim side effects; refreshed positive candidate; successful non-triggered Taunt; victim switch; threat normalization; Aura removal; permanent threat retention; and complete cleanup. The marker reported every field as 1, including `gcdInjected=1`, `liveGcdRejected=1`, `rejectionNoSideEffect=1`, `refreshedCandidateSelected=1`, `castAccepted=1`, `targetSwitched=1`, `threatNormalized=1`, `auraRemoved=1`, `permanentThreatRetained=1` and `cleanup=1`. Observed threat was Tank 26→100, prior victim 100, temporary threat after Aura removal 0.

Trusted push [#47553022522](https://github.com/tyrael9/core/actions/runs/47553022522) passed pure tests, report collector, Configure, Linux ARM64 / Vanilla 5875 build, harness syntax, fixture-secret preflight and the full Core-backed simulator. The Test-map matrix was all ones, final five-Player Group/session cleanup passed, simulator reported `passed=1 exitCode=0`, GDB inferior and timeout wrapper exited 0, and aggregate Runtime PASS completed. Artifact [#15946279854](https://github.com/tyrael9/core/actions/runs/47553022522/artifacts/15946279854). Matching PR-safe [#47553028305](https://github.com/tyrael9/core/actions/runs/47553028305) passed the public tests/build/harness path; its secret-backed simulator was skipped by design.

**Boundary:** F62b is accepted only for this bounded Warrior Taunt decision/dispatch lifecycle. It is not a complete Tank policy, class rotation or add-ownership/split strategy. Keep production combat registration disabled. Additional Core-backed defensive-action scenarios and explicit multi-hostile ownership remain open.

### F62b follow-up — live CC / stale-dispatch integration regression (trusted Core runtime accepted)

After the initial F62b acceptance, the combined five-Player DpsAssistGroupSnapshot fixture was hardened so its Polymorph target is selected by a real Core GetCreatureType()==CREATURE_TYPE_HUMANOID check rather than assuming the first generic safe Creature template is polymorphable. The fixture now records and hard-gates target type, range and the actual Core cast result. On code head [368c73e](https://github.com/tyrael9/core/commit/368c73ec333e90bb40c7aead0bfbcb3fb4dd1d61), trusted push [#47561515300](https://github.com/tyrael9/core/actions/runs/47561515300) reported ccTargetTypeValid=1, ccTargetCreatureType=7, ccTargetInRange=1, ccCastResult=255, ccCastAccepted=1, ccAuraApplied=1, ccSnapshotCaptured=1, ccSelectRaceRejected=1, ccSelectRaceNoSideEffect=1, ccFreshSnapshotExcluded=1, ccAttackRaceRejected=1, ccAttackRaceNoSideEffect=1 and cleanup=1. Thus a real breakable CC Aura was captured into the snapshot, a pre-CC selected target was rejected at both selection and attack dispatch with no side effect, and a fresh snapshot excluded the controlled hostile.

The same trusted run re-executed the full F59a–F61d, F62a and F62b Core matrix; every Test-map field was 1, final five-Player Group/session cleanup passed, simulator passed=1 exitCode=0, GDB inferior exit 0, timeout-wrapper exit 0 and aggregate Runtime PASS completed. Artifact [#15951235108](https://github.com/tyrael9/core/actions/runs/47561515300/artifacts/15951235108). Matching PR-safe [#47561522556](https://github.com/tyrael9/core/actions/runs/47561522556) passed pure tests, report collector, Configure, Linux ARM64 / Vanilla 5875 build and harness syntax; its private Core fixture runtime was skipped by design. This commit changes only the simulator fixture and its CI assertions, not production AI registration.

## Phase 7 role acceptance status — 2026-12-05

The role-specific scope and acceptance matrix are maintained in [COMBAT-COORDINATION.md](COMBAT-COORDINATION.md). This section records what existing tests actually prove; it does not upgrade test-only work to production behavior.

| Track | Existing evidence | Still required before scoped completion |
|---|---|---|
| **7A Tank AI** | Trusted Core fixtures validate F59a/F59b acquisition/recovery, bounded F60a–F60c threat maintenance/pressure, F61a–F61d multi-add retarget/stale-target safety, F62a Core Taunt lifecycle and bounded F62b Engine Taunt dispatch. F62b's GCD-race rejection/no-side-effect and positive Core cast sequence passed trusted [#47553022522](https://github.com/tyrael9/core/actions/runs/47553022522); PR-safe [#47553028305](https://github.com/tyrael9/core/actions/runs/47553028305) passed public validation. F59c–F59e remain pure fail-closed identity guards. F62c adds an automated Shadow diagnostic fixture; its public CI passed and trusted simulator validation is pending on [#47573866398](https://github.com/tyrael9/core/actions/runs/47573866398). These remain named slices, not a complete Tank policy. | Complete F62c trusted runtime acceptance; continue one defensive CoreAction at a time with explicit threat accounting; then implement contested multi-add ownership/split rules, broader class action profiles and a sustained Tank decision loop. Keep all Tank combat actions unregistered until those automated scenarios are accepted. No manual user-run dungeon test is required for these implementation gates. |
| **7B DPS AI** | F44 pure tests and trusted Core fixtures cover Main Tank target priority over healer-peel candidates, CC-candidate exclusion, staged SelectHostileTargetAction → AttackTargetAction, and retarget/handoff after a Main Tank change. | Replace the test-only CC row overlay with live Core CC-state collection; cover missing-Main-Tank fallback, stale/dead/friendly/inaccessible targets, select→attack target drift, actual damage/threat-budget outcomes and supported class/resource action policies. |
| **7C Party Coordination** | Shared snapshot/cache invalidation, deterministic arbitration, action lifecycle and reservations exist as reusable primitives. | Add explicit target/add ownership, exclusive CC/interrupt/dispel assignment and lease release/reassignment, Phase 6 HealReservation integration, and a five-Player Core fixture proving cross-role conflict resolution against final Core state. |

### F44 scope fence

F44 is a **DPS assist prototype**, not a complete Tank or DPS implementation and not a party-wide coordinator. Its trusted fixture uses five real Group Players and Main Tank assignment to prove target-selection/attack handoff. The CC-protected target is supplied through a test-only overlay because live CC inference is not yet in the snapshot builder. DpsAssistTrigger and the related actions remain unregistered in production NewEngine.

For every Phase 7 gate, retain separate evidence for pure policy, PR-safe build/test/syntax, and trusted Core runtime. A skipped secret-backed runtime is not a runtime pass. Generic adapters and simulator-only policy tests do not authorize production registration. Manual test-realm participation is not a prerequisite for implementation acceptance.


## F58n — separate direct-spell pressure policy (trusted Core-runtime validated; diagnostic-only)

`ObservedSpellDamageRatePolicy.h` accepts only `SPELL_DIRECT_DAMAGE` records (`damageType=1`) with nonzero spell IDs and complete spell-specific absorb/resist evidence. Each current hostile must retain one spell ID throughout the two adjacent windows. Each source is checked for minimum sample count/span, recent sample age and the existing 3:1 stability ratio. Pressure uses actual HP loss plus spell absorb and positive resist. The F58d melee policy is unchanged; direct-spell estimation remains a separate policy.

`ObservedSpellDamageRateTests.cpp` covers the positive two-hostile/single-spell baseline and exact pressure/TTD arithmetic, plus missing mitigation, changed spell ID, melee/periodic/mixed damage, source rate instability and stale-window rejection. The Core-backed fixture also passed eight natural Shadow Bolt (686) impacts across two current hostiles and two adjacent windows, with four samples per source and complete spell-mitigation metadata. It measured 48/s and 46/s per-source pressure (94/s total) and a conditional 14,627ms lower-bound TTD. Trusted push [#46750327116](https://github.com/tyrael9/core/actions/runs/46750327116) passed the mandatory simulator marker and aggregate Runtime PASS; matching PR-safe [#46750338033](https://github.com/tyrael9/core/actions/runs/46750338033) passed tests/build/syntax while skipping private runtime by design. Every rejection clears partial rate and TTD output. This remains diagnostic-only; no production healer registration or F58a integration is implied. The combined F58n/F58o trusted rerun [#46754849548](https://github.com/tyrael9/core/actions/runs/46754849548) again passed the F58n marker with 45/s and 46/s per-source pressure (91/s total) and 15,120ms conditional lower-bound TTD; these are live observed values, not fixture constants. Matching PR-safe [#46754863142](https://github.com/tyrael9/core/actions/runs/46754863142) passed.

## F58o — per-source spell-rank identity change (trusted Core-runtime validated)

The Core-backed negative fixture records eight natural direct-spell impacts from two current hostiles. Source 0 changes from Shadow Bolt rank 1 (spell 686) in the older event-age window to rank 2 (spell 695) in the recent window; source 1 remains on 686 in both windows. Because a projectile may land after a later cast starts, assertions use each event's `occurredAtMs` rather than assuming cast-call order equals impact order. Trusted push [#46754849548](https://github.com/tyrael9/core/actions/runs/46754849548) observed source 0 rank counts 3/1 overall, at least two rank-1 events in the older window and at least one rank-2 event in the recent window; source 1 had 2/2 rank-1 events across old/recent windows. All eight had spell-mitigation evidence. The policy rejected with `UnsupportedDamageMechanic`, `noPartial=1`, and all partial pressure/TTD fields empty. The mandatory F58o simulator/runner markers, all-one stage matrix, GDB exit 0 and aggregate Runtime PASS passed; artifact [#15544723595](https://github.com/tyrael9/core/actions/runs/46754849548/artifacts/15544723595). PR-safe [#46754863142](https://github.com/tyrael9/core/actions/runs/46754863142) passed tests/build/syntax and skipped secret-backed runtime by design. It does not authorize mixed spell identities or production forecasting.

## F58p — natural direct/periodic mixed-mechanism rejection (trusted Core runtime validated)

The Core fixture requires eight natural direct Shadow Bolt (spell 686) hits across two current hostiles and two age windows, followed by one real Shadow Word: Pain (spell 10894) periodic tick from a current source. It validates direct spell-specific mitigation, periodic mitigation, exact source/target/spell attribution, a real tick-counter/timer transition, actual HP loss, complete event history and actor/Aura cleanup. The policy rejects the mixed history with UnsupportedDamageMechanic and leaves source rows, pressure and conditional TTD empty. It is not a periodic-damage estimator.

The initial trusted attempts found three fixture defects: one missing direct event [#46765376780](https://github.com/tyrael9/core/actions/runs/46765376780), HP-only false attribution [#46787231381](https://github.com/tyrael9/core/actions/runs/46787231381), and a delayed spell-695 event crossing the F58o/F58p boundary [#46791209386](https://github.com/tyrael9/core/actions/runs/46791209386). Commit [c7f9204](https://github.com/tyrael9/core/commit/c7f92045a0dc4cc3af7294f0a5ce3bdfce420f43) established exact +1 event correlation per direct cast. Commit [129fb8b](https://github.com/tyrael9/core/commit/129fb8b4f1d516d7b8ae1c82d794e06786cecd11) drains the hostile Unit event queues twice and ages any delayed prior impacts out before measurement.

Trusted push [#46807948697](https://github.com/tyrael9/core/actions/runs/46807948697) passed: exactly 8 direct + 1 periodic event, source0/source1 previous/recent counts 2/2 each, 8 direct mitigation records, one periodic mitigation record, HP/event damage parity 142, onlyExpected=1, complete hostile closure, UnsupportedDamageMechanic and noPartial=1. The all-one Test-map stage matrix, final five-Player cleanup, GDB/wrapper exit 0 and aggregate Runtime PASS all succeeded. Artifact [#15568454924](https://github.com/tyrael9/core/actions/runs/46807948697/artifacts/15568454924). PR-safe [#46807955540](https://github.com/tyrael9/core/actions/runs/46807955540) passed tests/build/syntax and skipped the private runtime by design.

## F58q — natural SW:P refresh/reapplication boundary (trusted Core runtime validated)

The pure periodic-observation policy rejects refreshed duration, application-time change and tick-counter reset as `RefreshedDuringWindow`. The live Core fixture exercises this boundary: one hostile caster applies SW:P (10894), the target receives one natural periodic tick, then the same caster reapplies the same spell before expiry. The fixture verifies that Core refreshes the same Aura pointer, advances application time, resets the periodic tick counter and timer, and extends holder duration. It reconciles the complete pre-refresh damage-event history and requires `AssessPeriodicDamageObservation` to reject the before/after window as `RefreshedDuringWindow` with no partial output.

Trusted push [#46819278701](https://github.com/tyrael9/core/actions/runs/46819278701) passed the exact runner gate: `encounter=1 initialCast=1 attempts=1 initialAura=1 naturalTick=1 tickHpLoss=142 refreshCast=1 sameAura=1 applyTimeAdvanced=1 tickReset=1 timerReset=1 durationExtended=1 eventHistoryComplete=1 events=1 tickEventDamage=142 refreshRejected=1 rejectionReason=11 noPartial=1 cleanup=1`. The aggregate simulator reported Runtime PASS and normal GDB/wrapper exit. Matching PR-safe [#46819286458](https://github.com/tyrael9/core/actions/runs/46819286458) passed pure tests, report collector, Configure, full ARM64 / Vanilla 5875 build and runner syntax; private runtime was skipped by design.

This is a diagnostic-only, single-spell refresh proof. It does not admit DoT into F58d/F58n, create a general periodic forecast, or connect F58a to production. Retain exact target health/resistance/Aura/actor cleanup; unsupported damage and forecast regimes remain Unknown.

## F62c — Shadow-only Warrior Taunt observability and Core-backed fixture (trusted runtime pending)

F62c adds a candidate-only diagnostic action to Shadow strategies; it is not registered by `RegisterInitialNewEngineStrategies`. The trigger retains eligible healer/DPS-aggro situations even when the Warrior Taunt snapshot reports GCD, readiness or resource rejection. The action reports those gates separately, then asks `CoreActionRuntime::GetWarriorTauntPreflightRejectionReason` for the same read-only live Core checks used before a real Taunt: current Group/Map/victim identity, spellbook/castability, live CC, range and LOS. It never starts a cast; `Execute` returns `Skipped`.

Pure regression `TestShadowWarriorTauntDiagnosticIsReadOnlyAndExplainsLiveGates` verifies candidate selection with zero StartWarriorTaunt calls, live range rejection and separate snapshot GCD rejection. Core fixture [d697dd9](https://github.com/tyrael9/core/commit/d697dd983107c08eaa4947cd10dc330c37268153) reuses a real Group, Tank PartyBotAI, hostile Creature, ThreatManager and PartySnapshotBuilder. It executes only the selected Shadow diagnostic and requires `Skipped`, unchanged victim/threat/Aura state and no remaining reservation. The fixture then moves the actual Creature out of range while retaining the prior snapshot and requires exact `warrior_taunt_out_of_range` rejection without side effects. PR-safe [#47573871436](https://github.com/tyrael9/core/actions/runs/47573871436) passed public tests/build/harness; trusted [#47573866398](https://github.com/tyrael9/core/actions/runs/47573866398) passed public build and fixture-secret preflight, with its Core simulator still running.

**Boundary:** PR-safe tests/build prove the code compiles; trusted Core runtime must prove the fixture's exact read-only and live-rejection assertions. A Shadow `Selected` record is not an attempted or accepted spell. No production Taunt registration is permitted.


## F63a — Warrior Last Stand CoreAction (trusted-runtime acceptance pending)

The scope is a single supported Vanilla spell: Warrior Last Stand 12975, used by a live Warrior Tank on itself only while in combat and strictly below 20% health. In the pinned 5875 Core, 12975 is a Dummy wrapper which triggers spell 12976; the supported profile validates this exact caster-self wrapper/child increase-health Aura chain. The production spell resolver must populate `m_spells.warrior.pLastStand` from the player's learned spellbook; the simulator fixture therefore teaches 12975 before `PopulateSpellData()`. The snapshot contains only value data (spell ID, power type/cost, ready/GCD state and validated wrapper/child shape). Unknown, duplicate or nonmatching profiles fail closed.

The Engine candidate uses a nonzero Core action identity. `CoreAction::ExecuteDetailed` re-resolves actor/target/Map, performs final live preflight and only then dispatches 12975 through `DoCastSpell(me, spell)`. The stale-candidate fixture first selects at <20%, raises live health to at least 20% before dispatch, and requires exact rejection `warrior_last_stand_live_health_above_threshold` with no Aura/max-health/ThreatManager/victim side effect. It then restores low health, stops the Tank's unrelated outgoing auto-attack without clearing combat, verifies the hostile still targets the original victim, rebuilds the snapshot, executes the same Engine action, and requires the real 12976 Aura and max-health increase while both hostile threat rows and the hostile's current victim remain unchanged. The outgoing-attack isolation is required because the Player updates used to finish the Dummy→child cast can otherwise land a separate melee swing. Cleanup and the all-stage/GDB/wrapper/aggregate Runtime PASS are mandatory.

`run-ci.sh` hard-gates the F63a summary fields (`snapshotValid`, `profileValid`, `actionRegistered`, `tankAttackStopped`, `combatPreserved`, `candidateSelected`, `staleRejected`, `staleNoSideEffect`, `castAccepted`, `auraApplied`, `healthIncreased`, `threatPreserved`, `victimPreserved` and `cleanup`) plus the exact PASS marker and numeric before/after threat parity. Trusted [#47586583025](https://github.com/tyrael9/core/actions/runs/47586583025) on [339b527](https://github.com/tyrael9/core/commit/339b5276caae8ffcf1c07633ae55a9588fab1fac) exposed unrelated melee threat `26.0→93.6`; [1472232](https://github.com/tyrael9/core/commit/14722320b30ec29e7899db6296cea90aaae1da0e) adds the isolation and stronger marker. Corrected full trusted validation is pending. All acceptance is automated; manual in-game testing is not a prerequisite.

**Boundary:** the Last Stand action remains unregistered from production and Shadow strategies until the named automated acceptance gates pass. No Tank rotation or general defensive spell selection is implied.
