#ifndef MANGOS_PARTYBOT_PARTY_COORDINATOR_TRACE_LIMITS_H
#define MANGOS_PARTYBOT_PARTY_COORDINATOR_TRACE_LIMITS_H

#include <cstdint>

namespace PartyBotEngine
{
// Shared value-only hard caps. The owning-Map Host uses these to clamp
// configuration without importing the concrete Coordinator implementation.
constexpr std::uint32_t kPartyCoordinatorHardMaxDetailTraceEvents = 4096u;
constexpr std::uint32_t kPartyCoordinatorHardMaxImportantTraceEvents = 1024u;
}

#endif
