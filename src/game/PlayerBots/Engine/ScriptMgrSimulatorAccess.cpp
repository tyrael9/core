/*
 * Test-only ScriptMgr registry slot exchange.
 *
 * The registry remains owned by ScriptMgr.cpp. This helper is compiled only
 * into partybot_simulator, never into the normal game library or mangosd.
 */

#include "Common.h"
#include "ScriptMgrSimulatorAccess.h"

#include <vector>

class Script;
extern std::vector<Script*> m_scripts;

Script* ExchangeScriptForSimulator(uint32 scriptId, Script* replacement)
{
    if (scriptId >= m_scripts.size())
        m_scripts.resize(scriptId + 1, nullptr);

    Script* previous = m_scripts[scriptId];
    m_scripts[scriptId] = replacement;
    return previous;
}
