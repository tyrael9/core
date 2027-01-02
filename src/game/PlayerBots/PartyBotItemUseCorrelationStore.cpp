#include "PartyBotItemUseCorrelationStore.h"
#include <map>
#include <mutex>
namespace
{
class ItemUseCorrelationStore final
{
public:
    bool RecordDispatch(CoreRuntime::ItemUseDispatchId id, PartyBotHost::ItemUseDispatchCorrelation const& v)
    {
        if (!id || !v.actorGuid || !v.itemUseId || !v.mapLifetimeGeneration || !v.mapBindingGeneration) return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        m_dispatches[id] = v;
        return true;
    }
    bool CopyDispatch(CoreRuntime::ItemUseDispatchId id, PartyBotHost::ItemUseDispatchCorrelation& v) const
    {
        if (!id) return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto const it=m_dispatches.find(id);
        if(it==m_dispatches.end()) return false;
        v=it->second;
        return true;
    }
    bool TakeDispatch(CoreRuntime::ItemUseDispatchId id, PartyBotHost::ItemUseDispatchCorrelation& v)
    {
        if (!id) return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto const it=m_dispatches.find(id);
        if(it==m_dispatches.end()) return false;
        v=it->second;
        m_dispatches.erase(it);
        return true;
    }
    bool RecordChild(CoreRuntime::SpellRuntimeId id, PartyBotHost::ItemUseChildCorrelation const& v)
    {
        if (!id || !v.actorGuid || !v.itemUseId || !v.childId || !v.mapLifetimeGeneration || !v.mapBindingGeneration) return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        m_children[id]=v;
        return true;
    }
    bool CopyChild(CoreRuntime::SpellRuntimeId id, PartyBotHost::ItemUseChildCorrelation& v) const
    {
        if (!id) return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto const it=m_children.find(id);
        if(it==m_children.end()) return false;
        v=it->second;
        return true;
    }
    bool TakeChild(CoreRuntime::SpellRuntimeId id, PartyBotHost::ItemUseChildCorrelation& v)
    {
        if (!id) return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto const it=m_children.find(id);
        if(it==m_children.end()) return false;
        v=it->second;
        m_children.erase(it);
        return true;
    }
    void OnPlayerRemoval(std::uint64_t actor, std::uint32_t map, std::uint32_t instance, std::uint64_t life)
    {
        if (!actor || !life) return;
        std::lock_guard<std::mutex> lock(m_mutex);
        for(auto it=m_dispatches.begin();it!=m_dispatches.end();)
        {
            auto const& value=it->second;
            if(value.actorGuid==actor && value.mapId==map && value.instanceId==instance && value.mapLifetimeGeneration==life) it=m_dispatches.erase(it);
            else ++it;
        }
        for(auto it=m_children.begin();it!=m_children.end();)
        {
            auto const& value=it->second;
            if(value.actorGuid==actor && value.mapId==map && value.instanceId==instance && value.mapLifetimeGeneration==life) it=m_children.erase(it);
            else ++it;
        }
    }
    void OnMapDestroying(std::uint32_t map, std::uint32_t instance, std::uint64_t life)
    {
        if (!life) return;
        std::lock_guard<std::mutex> lock(m_mutex);
        for(auto it=m_dispatches.begin();it!=m_dispatches.end();)
        {
            auto const& value=it->second;
            if(value.mapId==map && value.instanceId==instance && value.mapLifetimeGeneration==life) it=m_dispatches.erase(it);
            else ++it;
        }
        for(auto it=m_children.begin();it!=m_children.end();)
        {
            auto const& value=it->second;
            if(value.mapId==map && value.instanceId==instance && value.mapLifetimeGeneration==life) it=m_children.erase(it);
            else ++it;
        }
    }
private:
    mutable std::mutex m_mutex;
    std::map<CoreRuntime::ItemUseDispatchId,PartyBotHost::ItemUseDispatchCorrelation> m_dispatches;
    std::map<CoreRuntime::SpellRuntimeId,PartyBotHost::ItemUseChildCorrelation> m_children;
};
ItemUseCorrelationStore& Store()
{
    static ItemUseCorrelationStore store;
    return store;
}
}
namespace PartyBotHost
{
bool RecordPartyBotItemUseDispatchCorrelation(CoreRuntime::ItemUseDispatchId id, ItemUseDispatchCorrelation const& v){return Store().RecordDispatch(id,v);}
bool CopyPartyBotItemUseDispatchCorrelation(CoreRuntime::ItemUseDispatchId id, ItemUseDispatchCorrelation& v){return Store().CopyDispatch(id,v);}
bool TakePartyBotItemUseDispatchCorrelation(CoreRuntime::ItemUseDispatchId id, ItemUseDispatchCorrelation& v){return Store().TakeDispatch(id,v);}
bool RecordPartyBotItemUseChildCorrelation(CoreRuntime::SpellRuntimeId id, ItemUseChildCorrelation const& v){return Store().RecordChild(id,v);}
bool CopyPartyBotItemUseChildCorrelation(CoreRuntime::SpellRuntimeId id, ItemUseChildCorrelation& v){return Store().CopyChild(id,v);}
bool TakePartyBotItemUseChildCorrelation(CoreRuntime::SpellRuntimeId id, ItemUseChildCorrelation& v){return Store().TakeChild(id,v);}
void RetirePartyBotItemUseCorrelationsOnPlayerRemoval(std::uint64_t a,std::uint32_t m,std::uint32_t i,std::uint64_t l){Store().OnPlayerRemoval(a,m,i,l);}
void RetirePartyBotItemUseCorrelationsOnMapDestroying(std::uint32_t m,std::uint32_t i,std::uint64_t l){Store().OnMapDestroying(m,i,l);}
}
