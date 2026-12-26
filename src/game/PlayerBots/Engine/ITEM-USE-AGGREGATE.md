# F42 design — aggregate Core item-use lifecycle

## Status

The F42 tracker, Core hooks, synchronous/multi-slot aggregation, delayed cancellation paths, F45 count/reagent mutation cases and F48 real Elixir case retain their previously accepted named scopes. The production item-use action adapter is **not implemented**.

Trusted [#48218655598](https://github.com/tyrael9/core/actions/runs/48218655598) on [d7fc17a](https://github.com/tyrael9/core/commit/d7fc17aae68d176d07fd9aae6d26960e20af9199) passed the F42 positive Minor Healing Potion path (Spell 439 Succeeded child, exact correlated ItemDestroyed mutation 1→0, item absent, aggregate root closed and no pending use), zero-charge rejection, multi-slot aggregation and real delayed Brimstone/Fireball cancellation before and after Core's charge mutation. F66m passed every Polymorph action marker, including actual Aura application, competing-owner rejection, late-CC denial without side effects, exact reservation release and cleanup. The same Trusted run reported CoreMapLifecycle=1, simulator passed=1/exitCode=0, GDB inferior exit 0, GDB/timeout wrapper exit 0 and final aggregate Runtime PASS.

F42 status is now **accepted**. The follow-up Phase 1 code commit 6500035 changes the positive diagnostic log severity from unconditional Error to conditional Error on failed predicates; it does not alter item-use behavior or weaken terminal/mutation acceptance.

## Observed Vanilla 5875 call path

- `WorldSession::HandleUseItemOpcode` validates the actor, bag/slot item, prototype, requested packet spell slot and ON_USE trigger, equipment requirements and `Player::CanUseItem`; it can reject before entering `Player::CastItemUseSpell`.
- The handler then calls `Player::CastItemUseSpell(item, targets)`. The current method signature does not carry `packet.spellSlot`; it loops every prototype spell slot and casts every valid ON_USE slot. Do not silently change this fan-out while adding telemetry.
- For each valid slot with a resolvable SpellEntry, `Player::CastItemUseSpell` creates a separate `Spell` and calls `prepare`. The first valid child is non-triggered; subsequent valid children are triggered. Missing/invalid SpellEntry rows are skipped.
- `Spell::prepare` can complete a child synchronously, or leave it pending. A failed pre-cast check still reaches `Spell::finish(false)`; `Spell::cancel` marks interruption and then finishes the child. Multiple child terminals can therefore occur before the outer item-use loop has finished dispatching all children.
- `Spell::IsCastByItem()` exposes only a boolean. The `m_CastItem` pointer is private to Spell.
- `Spell::TakeReagents` runs before spell effects and may clear the cast-item pointer and destroy reagent counts when the cast item is also a reagent. `Spell::TakeCastItem` decrements charges or destroys an expendable item; for delayed spells it runs before delayed impact, while for immediate spells it runs after effects. These mutations are not equivalent to the child Spell terminal.

## Required identifiers and retained data

All retained state must be bounded and value-only. No `Player*`, `Spell*`, `Item*`, `Unit*` or `Map*` may be stored in the aggregate.

**Identity domains are intentionally separate and now use distinct compile-time types:** `Player::CastItemUseSpell` returns `CoreRuntime::ItemUseDispatchId`, used only by the passive observer bridge to match `Started` / child / `DispatchFinished` callbacks. Each `Spell` carries a distinct `CoreRuntime::SpellRuntimeId`, used to key child finish/mutation callbacks. `ItemUseAggregateTracker` allocates its own Engine-local `PartyBotEngine::ItemUseId` and `PartyBotEngine::ItemUseChildId`. All four are `StrongIdentity<Tag>` specializations with explicit construction and no integer conversion; they cannot be assigned, compared or passed across domains by accident. The bridge is the only place that correlates Core IDs to Engine IDs.

Root request record:

- Unique nonzero `itemUseId` for the logical invocation.
- Optional enclosing Engine `actionId` and `encounterId`; an item use initiated outside NewEngine has no synthetic Engine action.
- Actor GUID, item GUID, item entry, bag/slot when available, item count/charge snapshot and request source.
- The requested client spell slot, when the originating WorldSession packet is available. The current `CastItemUseSpell` signature does not receive it; plumbing that scalar must not change the Core's actual all-ON_USE fan-out behavior.
- Begin timestamp, dispatch-closed flag, total valid child count, completed child count, skipped slot count and aggregate terminal state.

Child record, created before calling each child `Spell::prepare`:

- Unique child ID, parent `itemUseId`, prototype slot index, Spell ID and whether Core marks it triggered.
- Core prepare outcome and eventual Core Spell terminal (Succeeded / Failed / Interrupted), correlated by child ID.
- Target identity copied as GUID/scalars only. A terminal child does not imply a projectile/effect was applied to every intended target.

Item mutation record, separately emitted around Core mutation sites:

- Parent `itemUseId` and source child ID when known.
- Item GUID/entry, mutation kind (charge change, stack/count change, item destruction or reagent consumption), slot index if applicable, before/after count/charges and whether the item still exists after Core completes the mutation.
- Mutation timestamp and mutation phase relative to dispatch/child terminals.
- No inference that a successful Spell terminal consumed the item, or that an item mutation proves the spell effect succeeded.

## Dispatch and aggregation rules

1. Open the root request before fan-out. Allocate/register each child before entering its `Spell::prepare`; this is required because instant triggered spells may finish synchronously.
2. Close fan-out only after `Player::CastItemUseSpell` has processed all prototype slots. Invalid or absent SpellEntry slots are counted as skipped, not as failed children.
3. Buffer child terminals received before fan-out closes. Aggregate only after dispatch is closed **and** every registered child has a terminal. A child prepare rejection is a failed child, not a missing callback.
4. A bounded root result reports child totals and a distinct aggregate outcome (all succeeded, partial success, all failed, or all interrupted). Keep the child list bounded by the fixed item prototype spell-slot maximum.
5. Emit item mutation independently. If no mutation is observed, report `mutation=none_observed`; do not manufacture a consumption result from child Spell status.
6. If a delayed child remains active, the root stays pending until that child reaches a Core terminal or the root's bounded timeout/teardown policy closes it as unknown/expired. Do not declare root completion when the dispatch loop returns.
7. Cancellation before mutation and cancellation after mutation must produce different evidence. An `Interrupted` child may have consumed a charge, and a `Failed` child may still have caused a mutation earlier in its lifecycle.
8. Any continuation that requires the whole item request must depend on the new `ItemUseTerminal` aggregate source. `CoreSpellTerminal` remains the per-child source; optional mutation-dependent continuations need a separately typed mutation prerequisite.

## Preflight failures and direct callers

The network handler can reject an item request before `CastItemUseSpell` is reached. For a NewEngine adapter, its synchronous `ActionResult` must report those preflight failures; if encounter diagnostics also need those rejected attempts, add a handler-scoped begin/reject callback that closes on every early return.

The simulator and internal callers may invoke `Player::CastItemUseSpell` directly. The root hook therefore belongs at the Core method boundary, with optional source/requested-slot metadata supplied by the handler through a value-only scoped context. Do not depend exclusively on the network opcode path.

## Bounded lifecycle and thread rules

- Root records are owned by the acting PartyBotAI/Engine on the Player's map thread.
- Capacity is fixed and overflow fails closed with an explicit drop/overflow counter; never evict an active root in favor of a new request.
- Root and child IDs are monotonic/nonzero and cannot be reused while a matching tombstone is retained.
- TTL arithmetic is wrap-safe and shorter than half the uint32 clock range.
- Map leave, actor removal, encounter closure and server shutdown settle/flush or explicitly mark outstanding roots unknown before clearing their value-only state.
- Core hooks do not dispatch continuations or run another action. They only append/settle bounded value events; normal Engine pending dispatch performs later work.

## Required pure regressions

- Single child: synchronous success and synchronous prepare failure.
- Multi-slot fan-out: first child finishes before the second is registered/finished; the root must remain open until fan-out closure.
- Invalid SpellEntry slot skipped without inflating expected child count.
- Mixed child results and deterministic aggregate status.
- Delayed child: root remains pending after dispatch closes and settles only on its eventual child terminal.
- Interrupted child before any mutation versus interruption after a recorded charge/count mutation.
- Item charge decrement, stack consumption, expendable item destruction and item-as-reagent consumption.
- Duplicate/late terminal, unknown child/root, duplicate root ID, TTL expiry, uint32 wrap, full root capacity and teardown with outstanding roots.
- Callback-time reentrancy must not execute actions or mutate the active root container unsafely.

## Required Core simulator coverage

1. Preserve current single-potion and zero-charge tests.
2. Add a real item with at least two ON_USE spell slots and assert exact child fan-out, trigger flags and root aggregation despite synchronous child completion.
3. Add a delayed ON_USE spell and verify item mutation and child terminal order independently. **Completed:** real Brimstone (item 1402) / Fireball (spell 143, cast time 2,000 ms) fixture runs two real Core cancellations around `TakeCastItem`.
4. Interrupt one scenario before item mutation and another after mutation; assert root status and mutation evidence differ. **Completed:** pre-mutation charge stays `-5`; post-mutation charge changes `-5` to `-4` before impact, and the interrupted spell leaves target health unchanged.
5. Exercise at least one charge-based item and one stack/count-based expendable item, including item destruction and item-as-reagent if a native Vanilla item fixture supports it.
6. Require final Core health/effect state from Core-owned objects; never accept trace counts as proof that the spell effect applied.

## F42 implementation status

Implemented in the current branch:
- Fixed-capacity, value-only root/child/mutation tracker with bounded recent IDs/tombstones and deadline handling. Engine root/child IDs are allocated inside the adapter; Core dispatch and Spell runtime identities are separate observer-correlation keys.
- Per-child registration before Core `Spell::prepare`, per-child `finish/cancel` correlation, and a dispatch-close barrier so synchronous child terminals cannot prematurely finalize a fan-out.
- Skipped-slot accounting, delayed-child waiting, aggregate AllSucceeded / PartialSuccess / AllFailed / AllInterrupted outcomes, and Expired settlement.
- Independent mutation events for the Core item-charge/reagent mutation hooks; no inference between mutation and Spell terminal.
- PartyBotEngine ItemUseTerminal listeners, recent-terminal history and typed continuation prerequisite support. A continuation remains subject to normal pending-queue dispatch/revalidation.
- Inventory mutation invalidation of cached decisions. `Player::CastItemUseSpell` returns only the opaque Core dispatch identity; the Engine's `ItemUseId` is created by `PartyBotAI::OnItemUsePreparing` after the passive `Started` event, so callers register dependent work against Engine events rather than reusing the Core token.

Pure tests in `tests/PartyBotEngineTests.cpp` cover fan-out closure, synchronous children, delayed children, partial/all-failure/interruption outcomes, independent mutation facts, capacity, TTL/uint32 wrap, late-child expiry, listener publication and continuation correlation/history.

The Core simulator's two-slot prototype fixture has emitted:
`multiRoot=1 multiChildren=2 firstTriggered=0 secondTriggered=1 multiMutations=2 multiChargesConsumed=1 cleanup=1/1/1`.
It temporarily modifies a disposable prototype to exercise two actual Core child Spells and restores the modified prototype fields before returning. The run also retains the single-potion success and zero-charge rejection checks.

F42's required runtime coverage was finally closed by trusted Push CI [#44852141749](https://github.com/tyrael9/core/actions/runs/44852141749): pure tests, report collector, configure, full ARM64 build and fixture-backed runtime all passed, ending with final Runtime PASS. That run verifies the single-slot success/zero-charge rejection, two-ON_USE-slot aggregate, and real delayed Brimstone/Fireball cancellation both before and after charge mutation. The original corrected multi-slot gate run [#44839748022](https://github.com/tyrael9/core/actions/runs/44839748022) remains valid historical evidence for the first closure slice.

The real-Core delayed fixture logs `preInterrupted=1 preUnmutated=1 preCharge=-5>-5 postInterrupted=1 postMutation=1 mutationBeforeEffects=1 mutationIdentity=1 mutationCount=1 postCharge=-5>-4 postNoImpact=1 postTerminals=1 cleanup=1/1/1`, followed by the F42 PASS marker and final Runtime PASS. Runtime artifact: [partybot-simulator-dfdfdf0](https://github.com/tyrael9/core/actions/runs/44852141749/artifacts/14685618923). Count-based expendable stack consumption and item-as-reagent mutation were completed as a separate F45 follow-up in trusted Core runtime [#45076438039](https://github.com/tyrael9/core/actions/runs/45076438039) and matching PR ARM64 build [#45076443461](https://github.com/tyrael9/core/actions/runs/45076443461). Artifact [partybot-simulator-945ad2f](https://github.com/tyrael9/core/actions/runs/45076438039/artifacts/14775915604). The stack case proved CountChanged / BeforeEffects / same Item GUID / 2→1 under Player spell batching; the reagent case proved GUID-less ReagentConsumed / BeforeEffects / 3→0 without a duplicate TakeCastItem event.



## Non-goals for F42

F42 does not register NewEngine class rotations, infer item success from a single child, alter the underlying Vanilla ON_USE fan-out, or implement generic inventory optimization. A production item-use action adapter remains future work. F45 adds trusted count-based stack and cast-item-as-reagent fixture coverage only; it does not implement an inventory policy or enable production item-use execution.

## F48/F49

Implementation follow-up `2db0af075dc5ccb66ef561f927e6cf559befaa34` also extends both `PartyBotEngine.cpp` candidate identity comparisons with item GUID, entry, inventory position and requested ON_USE slot. This preserves distinct value-only inventory requests during continuation matching and pending-dispatch reconciliation. Trusted runtime validation remains pending. integration evidence

F48 trusted runtime used Vanilla Elixir of Minor Agility (item 2457 / spell 2374) through the real Core Player item-use path. It observed the self aura/stat effect, one successful root child, a separate CountChanged event for the same Item GUID with stack 2→1, and a failed immediate repeat after clearing only GCD because Core's item cooldown remained active. Trusted push [#45097019380](https://github.com/tyrael9/core/actions/runs/45097019380) reached final `Runtime PASS`; matching PR build [#45097024271](https://github.com/tyrael9/core/actions/runs/45097024271) passed.

F49 adds a simulator-only Engine action contract. The selected candidate carries Item GUID, entry, encoded inventory position and requested ON_USE slot as scalar values. Live Core preflight must re-resolve the exact inventory item, ownership, entry, position, use slot, entire bounded ON_USE fan-out, current CanUseItem state and spell/item cooldown before execution. The action then calls the native `Player::CastItemUseSpell`; the PartyBotAI observer supplies the nonzero Engine action ID to the aggregate root. A stale-item race must fail without opening a root or emitting mutation. F49 remains unregistered and its trusted runtime gate is pending.
