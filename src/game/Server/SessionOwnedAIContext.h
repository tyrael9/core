#ifndef MANGOS_SESSION_OWNED_AI_CONTEXT_H
#define MANGOS_SESSION_OWNED_AI_CONTEXT_H

class PlayerAI;

// Opaque lifetime/identity adapter for an AI attached to a WorldSession.
// Generic session code sees only this contract, never the concrete owner type.
class SessionOwnedAIContext
{
    public:
        virtual ~SessionOwnedAIContext() = default;

        virtual PlayerAI* GetPlayerAI() const = 0;
        virtual bool IsBotSession() const = 0;
        virtual bool IsOffline() const = 0;
        virtual void RequestRemoval() = 0;
};

#endif
