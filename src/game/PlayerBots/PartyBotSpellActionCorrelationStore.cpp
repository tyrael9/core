#include "PartyBotSpellActionCorrelationStore.h"
#include "PartyBotMapObserver.h"
#include <algorithm>
#include <map>
#include <mutex>
#include <set>
namespace
{
class SpellActionCorrelationStore final
{
public:
    bool Record(CoreRuntime::SpellRuntimeId id, PartyBotEngine::SpellActionCorrelation const& value)
    {
        if (!id || !value.actorGuid || !value.mapLifetimeGeneration) return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        m_detachedSpellCorrelations.erase(id);
        m_spellCorrelations[id]=value;
        return true;
    }
    bool Take(CoreRuntime::SpellRuntimeId id, PartyBotEngine::SpellActionCorrelation& value)
    {
        if (!id) return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it=m_spellCorrelations.find(id);
        if(it==m_spellCorrelations.end()) return false;
        value=it->second;
        m_spellCorrelations.erase(it);
        m_detachedSpellCorrelations.erase(id);
        return true;
    }
    bool Copy(CoreRuntime::SpellRuntimeId id, std::uint64_t actorGuid,
              std::uint32_t mapId, std::uint32_t instanceId,
              std::uint64_t mapLifetimeGeneration,
              PartyBotEngine::SpellActionCorrelation& value) const
    {
        if (!id || !actorGuid) return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it=m_spellCorrelations.find(id);
        if(it==m_spellCorrelations.end()) return false;
        auto const& stored=it->second;
        if(stored.actorGuid!=actorGuid || stored.mapId!=mapId ||
           stored.instanceId!=instanceId ||
           stored.mapLifetimeGeneration!=mapLifetimeGeneration) return false;
        value=stored;
        return true;
    }
    void Retire(CoreRuntime::SpellRuntimeId id, std::uint64_t actorGuid,
                std::uint32_t mapId, std::uint32_t instanceId,
                std::uint64_t mapLifetimeGeneration)
    {
        if(!id || !actorGuid) return;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it=m_spellCorrelations.find(id);
        if(it!=m_spellCorrelations.end() && it->second.actorGuid==actorGuid &&
           it->second.mapId==mapId && it->second.instanceId==instanceId &&
           it->second.mapLifetimeGeneration==mapLifetimeGeneration)
        {
            m_spellCorrelations.erase(it);
            m_detachedSpellCorrelations.erase(id);
        }
    }
    void OnPlayerRemoval(std::uint64_t actorGuid, std::uint32_t mapId,
                         std::uint32_t instanceId, std::uint64_t mapLifetimeGeneration,
                         std::vector<CoreRuntime::SpellRuntimeId> const& currentSpellRuntimeIds)
    {
        if(!actorGuid || !mapLifetimeGeneration) return;
        std::lock_guard<std::mutex> lock(m_mutex);
        for(auto it=m_spellCorrelations.begin();it!=m_spellCorrelations.end();)
        {
            bool const matches=it->second.actorGuid==actorGuid &&
                it->second.mapId==mapId && it->second.instanceId==instanceId &&
                it->second.mapLifetimeGeneration==mapLifetimeGeneration;
            if(!matches){++it;continue;}
            // Map::Remove(false) leaves an in-flight root SpellEvent alive.
            // Preserve only runtime identities copied from current-Spell slots.
            bool const liveRootSpell=std::find(currentSpellRuntimeIds.begin(),
                currentSpellRuntimeIds.end(),it->first)!=currentSpellRuntimeIds.end();
            if(liveRootSpell){m_detachedSpellCorrelations.insert(it->first);++it;}
            else{m_detachedSpellCorrelations.erase(it->first);it=m_spellCorrelations.erase(it);}
        }
    }
    void OnMapDestroying(std::uint32_t mapId, std::uint32_t instanceId,
                         std::uint64_t mapLifetimeGeneration)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for(auto it=m_spellCorrelations.begin();it!=m_spellCorrelations.end();)
        {
            bool const matches=it->second.mapId==mapId &&
                it->second.instanceId==instanceId &&
                it->second.mapLifetimeGeneration==mapLifetimeGeneration;
            if(matches && m_detachedSpellCorrelations.find(it->first)==m_detachedSpellCorrelations.end())
            {m_detachedSpellCorrelations.erase(it->first);it=m_spellCorrelations.erase(it);}
            else ++it;
        }
    }
private:
    mutable std::mutex m_mutex;
    std::map<CoreRuntime::SpellRuntimeId,PartyBotEngine::SpellActionCorrelation> m_spellCorrelations;
    std::set<CoreRuntime::SpellRuntimeId> m_detachedSpellCorrelations;
};
SpellActionCorrelationStore& Store(){static SpellActionCorrelationStore value;return value;}
}
namespace PartyBotHost
{
bool RecordPartyBotSpellActionCorrelationValue(CoreRuntime::SpellRuntimeId id,PartyBotEngine::SpellActionCorrelation const& v){return Store().Record(id,v);}
bool TakePartyBotSpellActionCorrelationValue(CoreRuntime::SpellRuntimeId id,PartyBotEngine::SpellActionCorrelation& v){return Store().Take(id,v);}
bool CopyPartyBotSpellActionCorrelationValue(CoreRuntime::SpellRuntimeId id,std::uint64_t actor,std::uint32_t map,std::uint32_t instance,std::uint64_t life,PartyBotEngine::SpellActionCorrelation& v){return Store().Copy(id,actor,map,instance,life,v);}
void RetirePartyBotSpellActionCorrelationValue(CoreRuntime::SpellRuntimeId id,std::uint64_t actor,std::uint32_t map,std::uint32_t instance,std::uint64_t life){Store().Retire(id,actor,map,instance,life);}
void RetirePartyBotSpellActionCorrelationsOnPlayerRemoval(std::uint64_t actor,std::uint32_t map,std::uint32_t instance,std::uint64_t life,std::vector<CoreRuntime::SpellRuntimeId> const& ids){Store().OnPlayerRemoval(actor,map,instance,life,ids);}
void RetirePartyBotSpellActionCorrelationsOnMapDestroying(std::uint32_t map,std::uint32_t instance,std::uint64_t life){Store().OnMapDestroying(map,instance,life);}
}
namespace PartyBotEngine
{
bool RecordPartyBotSpellActionCorrelation(CoreRuntime::SpellRuntimeId id,SpellActionCorrelation const& value){return PartyBotHost::RecordPartyBotSpellActionCorrelationValue(id,value);}
bool CopyPartyBotSpellActionCorrelation(CoreRuntime::SpellRuntimeId id,std::uint64_t actor,std::uint32_t map,std::uint32_t instance,std::uint64_t life,SpellActionCorrelation& value){return PartyBotHost::CopyPartyBotSpellActionCorrelationValue(id,actor,map,instance,life,value);}
void RetirePartyBotSpellActionCorrelation(CoreRuntime::SpellRuntimeId id,std::uint64_t actor,std::uint32_t map,std::uint32_t instance,std::uint64_t life){PartyBotHost::RetirePartyBotSpellActionCorrelationValue(id,actor,map,instance,life);}
}
