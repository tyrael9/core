/*
 * Optional Player spell-admission capability.
 *
 * Keep this separate from PlayerAI: the Core Spell pipeline discovers it only
 * when an AI explicitly implements the capability. Ordinary PlayerAI users do
 * not inherit a deferred-cast transaction or its authorization semantics.
 */
#ifndef MANGOS_PLAYERSPELLCASTADMISSION_H
#define MANGOS_PLAYERSPELLCASTADMISSION_H

#include "Common.h"

class Spell;

enum class PlayerSpellCastAdmissionPolicy : uint8
{
    Unmanaged,
    // Transitional healer-only contract: the resolved recipient must be the caster.
    DeferEffectsUntilImpact,
};

class PlayerSpellCastAdmission
{
public:
    virtual ~PlayerSpellCastAdmission() = default;
    virtual PlayerSpellCastAdmissionPolicy OnSpellCastAdmissionIntent(Spell const* spell) = 0;
    virtual bool OnSpellCastPreImpactAuthorize(Spell const* spell) = 0;
};

#endif
