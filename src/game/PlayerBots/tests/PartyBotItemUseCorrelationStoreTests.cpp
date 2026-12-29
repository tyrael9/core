#include "PartyBotItemUseCorrelationStore.h"
#include <cassert>
namespace
{
PartyBotHost::ItemUseDispatchCorrelation MakeDispatch(std::uint64_t a,std::uint32_t m,std::uint32_t i,std::uint64_t l,std::uint64_t b,std::uint64_t u)
{ PartyBotHost::ItemUseDispatchCorrelation v;v.actorGuid=a;v.itemUseId=PartyBotEngine::ItemUseId(u);v.mapId=m;v.instanceId=i;v.mapLifetimeGeneration=l;v.mapBindingGeneration=b;return v; }
PartyBotHost::ItemUseChildCorrelation MakeChild(std::uint64_t a,std::uint32_t m,std::uint32_t i,std::uint64_t l,std::uint64_t b,std::uint64_t u,std::uint64_t c,std::uint32_t s)
{ PartyBotHost::ItemUseChildCorrelation v;v.actorGuid=a;v.itemUseId=PartyBotEngine::ItemUseId(u);v.childId=PartyBotEngine::ItemUseChildId(c);v.spellId=s;v.mapId=m;v.instanceId=i;v.mapLifetimeGeneration=l;v.mapBindingGeneration=b;return v; }
void TestDispatchRowsAreCopiedAndConsumedExactlyOnce()
{
 using namespace PartyBotHost;CoreRuntime::ItemUseDispatchId invalid{},id(101u);
 auto v=MakeDispatch(44u,1u,0u,9u,11u,55u);assert(!RecordPartyBotItemUseDispatchCorrelation(invalid,v));
 v.itemUseId=PartyBotEngine::ItemUseId{};assert(!RecordPartyBotItemUseDispatchCorrelation(id,v));
 v=MakeDispatch(44u,1u,0u,9u,11u,55u);v.mapLifetimeGeneration=0;assert(!RecordPartyBotItemUseDispatchCorrelation(id,v));
 v=MakeDispatch(44u,1u,0u,9u,11u,55u);v.mapBindingGeneration=0;assert(!RecordPartyBotItemUseDispatchCorrelation(id,v));
 v=MakeDispatch(44u,1u,0u,9u,11u,55u);assert(RecordPartyBotItemUseDispatchCorrelation(id,v));
 ItemUseDispatchCorrelation copy;assert(CopyPartyBotItemUseDispatchCorrelation(id,copy));
 assert(copy.actorGuid==44u&&copy.itemUseId==v.itemUseId&&copy.mapId==1u&&copy.instanceId==0u);
 assert(copy.mapLifetimeGeneration==9u&&copy.mapBindingGeneration==11u);
 copy.actorGuid=999u;assert(CopyPartyBotItemUseDispatchCorrelation(id,copy)&&copy.actorGuid==44u);
 assert(TakePartyBotItemUseDispatchCorrelation(id,copy)&&copy.itemUseId==v.itemUseId);
 assert(!TakePartyBotItemUseDispatchCorrelation(id,copy)&&!CopyPartyBotItemUseDispatchCorrelation(id,copy));
}
void TestChildRowsCanBeCopiedForMutationThenConsumedAtTerminal()
{
 using namespace PartyBotHost;CoreRuntime::SpellRuntimeId invalid{},id(202u);
 auto v=MakeChild(45u,2u,3u,10u,12u,56u,78u,133u);assert(!RecordPartyBotItemUseChildCorrelation(invalid,v));
 v.childId=PartyBotEngine::ItemUseChildId{};assert(!RecordPartyBotItemUseChildCorrelation(id,v));
 v=MakeChild(45u,2u,3u,10u,12u,56u,78u,133u);assert(RecordPartyBotItemUseChildCorrelation(id,v));
 ItemUseChildCorrelation copy;assert(CopyPartyBotItemUseChildCorrelation(id,copy)&&CopyPartyBotItemUseChildCorrelation(id,copy));
 assert(copy.actorGuid==45u&&copy.itemUseId==v.itemUseId&&copy.childId==v.childId&&copy.spellId==133u);
 ItemUseChildCorrelation terminal;assert(TakePartyBotItemUseChildCorrelation(id,terminal)&&terminal.childId==v.childId);
 assert(!TakePartyBotItemUseChildCorrelation(id,terminal)&&!CopyPartyBotItemUseChildCorrelation(id,copy));
}
void TestPlayerRemovalAndMapDestroyRetireOnlyExactLifetimes()
{
 using namespace PartyBotHost;
 CoreRuntime::ItemUseDispatchId d0(301u),dActor(302u),dInstance(303u);CoreRuntime::SpellRuntimeId c0(401u),cActor(402u),cLife(403u);
 assert(RecordPartyBotItemUseDispatchCorrelation(d0,MakeDispatch(70u,9u,10u,11u,100u,80u)));
 assert(RecordPartyBotItemUseDispatchCorrelation(dActor,MakeDispatch(71u,9u,10u,11u,101u,81u)));
 assert(RecordPartyBotItemUseDispatchCorrelation(dInstance,MakeDispatch(70u,9u,12u,11u,102u,82u)));
 assert(RecordPartyBotItemUseChildCorrelation(c0,MakeChild(70u,9u,10u,11u,100u,83u,84u,585u)));
 assert(RecordPartyBotItemUseChildCorrelation(cActor,MakeChild(71u,9u,10u,11u,101u,85u,86u,586u)));
 assert(RecordPartyBotItemUseChildCorrelation(cLife,MakeChild(70u,9u,10u,99u,102u,87u,88u,587u)));
 RetirePartyBotItemUseCorrelationsOnPlayerRemoval(70u,9u,10u,11u);
 ItemUseDispatchCorrelation dc;ItemUseChildCorrelation cc;
 assert(!CopyPartyBotItemUseDispatchCorrelation(d0,dc));
 assert(CopyPartyBotItemUseDispatchCorrelation(dActor,dc)&&CopyPartyBotItemUseDispatchCorrelation(dInstance,dc));
 assert(!CopyPartyBotItemUseChildCorrelation(c0,cc));
 assert(CopyPartyBotItemUseChildCorrelation(cActor,cc)&&CopyPartyBotItemUseChildCorrelation(cLife,cc));
 CoreRuntime::ItemUseDispatchId dm(304u),otherInstance(305u);CoreRuntime::SpellRuntimeId cm(404u);
 assert(RecordPartyBotItemUseDispatchCorrelation(dm,MakeDispatch(72u,9u,10u,11u,103u,89u)));
 assert(RecordPartyBotItemUseChildCorrelation(cm,MakeChild(72u,9u,10u,11u,103u,90u,91u,588u)));
 assert(RecordPartyBotItemUseDispatchCorrelation(otherInstance,MakeDispatch(72u,9u,12u,11u,104u,92u)));
 RetirePartyBotItemUseCorrelationsOnMapDestroying(9u,10u,11u);
 assert(!CopyPartyBotItemUseDispatchCorrelation(dm,dc)&&!CopyPartyBotItemUseChildCorrelation(cm,cc));
 assert(CopyPartyBotItemUseDispatchCorrelation(otherInstance,dc));
}
}
int main(){TestDispatchRowsAreCopiedAndConsumedExactlyOnce();TestChildRowsCanBeCopiedForMutationThenConsumedAtTerminal();TestPlayerRemovalAndMapDestroyRetireOnlyExactLifetimes();return 0;}
