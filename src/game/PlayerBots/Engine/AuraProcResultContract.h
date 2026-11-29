#ifndef MANGOS_AURA_PROC_RESULT_CONTRACT_H
#define MANGOS_AURA_PROC_RESULT_CONTRACT_H

// Value-only description of the pinned Core's AuraProcResult handling.
// Unit::HandleTriggers uses this to decide whether an Aura's processing is
// skipped, counted as a proc, and allowed to consume a charge. Both an
// AuraScript::OnProc override and the fallback AuraProcHandler pass through
// the same result semantics.
namespace AuraProcResultContract
{
struct Resolution
{
    bool skipCurrentAura;
    bool markAnyAuraProc;
    bool updateChargeUsage;
    bool consumeCharge;
};

template <typename ProcResult>
constexpr Resolution ResolveOnProcResult(
    ProcResult result,
    ProcResult cantTrigger,
    ProcResult failed,
    bool hasCharges,
    bool failureBurnsCharge)
{
    if (result == cantTrigger)
        return {true, false, false, false};

    if (!hasCharges)
        return {false, true, false, false};

    if (result == failed)
        return {false, true, true, failureBurnsCharge};

    // SPELL_AURA_PROC_OK: successful proc consumes a charge unless the spell
    // explicitly says a failed attempt burns the charge instead.
    return {false, true, true, !failureBurnsCharge};
}
} // namespace AuraProcResultContract

#endif
