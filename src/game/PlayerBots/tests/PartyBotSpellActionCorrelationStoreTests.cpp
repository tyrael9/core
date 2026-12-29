#include "PartyBotSpellActionCorrelationStore.h"
#include <cassert>
#include <cstdint>
#include <vector>
namespace
{
PartyBotEngine::SpellActionCorrelation Make(std::uint64_t actor,std::uint32_t map,
 std::uint32_t instance,std::uint64_t life,std::uint32_t spell)
{
 PartyBotEngine::SpellActionCorrelation v; v.actorGuid=actor;v.actionId=spell+1000u;
 v.encounterId=700u;v.targetGuid=900u;v.spellId=spell;v.mapId=map;
 v.instanceId=instance;v.mapLifetimeGeneration=life;v.engineAction=true;return v;
}
void TestCorrelationStoreRejectsIncompleteIdentityAndCopiesExactOrigin()
{
 using namespace PartyBotHost;
 CoreRuntime::SpellRuntimeId invalid{};CoreRuntime::SpellRuntimeId id(10001u);
 auto value=Make(11u,2u,3u,4u,133u);
 assert(!RecordPartyBotSpellActionCorrelationValue(invalid,value));
 value.actorGuid=0;assert(!RecordPartyBotSpellActionCorrelationValue(id,value));
 value.actorGuid=11u;value.mapLifetimeGeneration=0;
 assert(!RecordPartyBotSpellActionCorrelationValue(id,value));
 value=Make(11u,2u,3u,4u,133u);
 assert(RecordPartyBotSpellActionCorrelationValue(id,value));
 PartyBotEngine::SpellActionCorrelation copied;
 assert(CopyPartyBotSpellActionCorrelationValue(id,11u,2u,3u,4u,copied));
 assert(copied.actionId==value.actionId&&copied.targetGuid==value.targetGuid&&copied.spellId==value.spellId);
 copied.actionId=777u;
 assert(!CopyPartyBotSpellActionCorrelationValue(id,12u,2u,3u,4u,copied)&&copied.actionId==777u);
 assert(!CopyPartyBotSpellActionCorrelationValue(id,11u,9u,3u,4u,copied));
 assert(!CopyPartyBotSpellActionCorrelationValue(id,11u,2u,9u,4u,copied));
 assert(!CopyPartyBotSpellActionCorrelationValue(id,11u,2u,3u,9u,copied));
 PartyBotEngine::SpellActionCorrelation taken;
 assert(TakePartyBotSpellActionCorrelationValue(id,taken)&&taken.actionId==value.actionId);
 assert(!TakePartyBotSpellActionCorrelationValue(id,taken));
 assert(!CopyPartyBotSpellActionCorrelationValue(id,11u,2u,3u,4u,copied));
}
void TestPlayerRemovalPreservesOnlyLiveRootSpellAndMapDestroyKeepsDetached()
{
 using namespace PartyBotHost;
 CoreRuntime::SpellRuntimeId live(11001u),stale(11002u),otherActor(11003u),otherMap(11004u);
 assert(RecordPartyBotSpellActionCorrelationValue(live,Make(21u,7u,8u,9u,585u)));
 assert(RecordPartyBotSpellActionCorrelationValue(stale,Make(21u,7u,8u,9u,586u)));
 assert(RecordPartyBotSpellActionCorrelationValue(otherActor,Make(22u,7u,8u,9u,587u)));
 assert(RecordPartyBotSpellActionCorrelationValue(otherMap,Make(21u,70u,8u,90u,588u)));
 std::vector<CoreRuntime::SpellRuntimeId> current{live};
 RetirePartyBotSpellActionCorrelationsOnPlayerRemoval(21u,7u,8u,9u,current);
 PartyBotEngine::SpellActionCorrelation copied;
 assert(CopyPartyBotSpellActionCorrelationValue(live,21u,7u,8u,9u,copied));
 assert(!CopyPartyBotSpellActionCorrelationValue(stale,21u,7u,8u,9u,copied));
 assert(CopyPartyBotSpellActionCorrelationValue(otherActor,22u,7u,8u,9u,copied));
 assert(CopyPartyBotSpellActionCorrelationValue(otherMap,21u,70u,8u,90u,copied));
 RetirePartyBotSpellActionCorrelationsOnMapDestroying(7u,8u,9u);
 assert(CopyPartyBotSpellActionCorrelationValue(live,21u,7u,8u,9u,copied));
 assert(!CopyPartyBotSpellActionCorrelationValue(otherActor,22u,7u,8u,9u,copied));
 assert(CopyPartyBotSpellActionCorrelationValue(otherMap,21u,70u,8u,90u,copied));
 assert(TakePartyBotSpellActionCorrelationValue(live,copied));
 assert(!CopyPartyBotSpellActionCorrelationValue(live,21u,7u,8u,9u,copied));
}
void TestRecordClearsDetachedMarkerAndRetireRequiresExactOwnerBinding()
{
 using namespace PartyBotHost;
 CoreRuntime::SpellRuntimeId rebound(12001u),exactRetire(12002u);
 PartyBotEngine::SpellActionCorrelation copied;
 assert(RecordPartyBotSpellActionCorrelationValue(rebound,Make(31u,10u,11u,12u,133u)));
 std::vector<CoreRuntime::SpellRuntimeId> current{rebound};
 RetirePartyBotSpellActionCorrelationsOnPlayerRemoval(31u,10u,11u,12u,current);
 assert(RecordPartyBotSpellActionCorrelationValue(rebound,Make(31u,10u,11u,12u,134u)));
 RetirePartyBotSpellActionCorrelationsOnMapDestroying(10u,11u,12u);
 assert(!CopyPartyBotSpellActionCorrelationValue(rebound,31u,10u,11u,12u,copied));
 assert(RecordPartyBotSpellActionCorrelationValue(exactRetire,Make(32u,13u,14u,15u,135u)));
 RetirePartyBotSpellActionCorrelationValue(exactRetire,99u,13u,14u,15u);
 RetirePartyBotSpellActionCorrelationValue(exactRetire,32u,99u,14u,15u);
 RetirePartyBotSpellActionCorrelationValue(exactRetire,32u,13u,99u,15u);
 RetirePartyBotSpellActionCorrelationValue(exactRetire,32u,13u,14u,99u);
 assert(CopyPartyBotSpellActionCorrelationValue(exactRetire,32u,13u,14u,15u,copied));
 RetirePartyBotSpellActionCorrelationValue(exactRetire,32u,13u,14u,15u);
 assert(!CopyPartyBotSpellActionCorrelationValue(exactRetire,32u,13u,14u,15u,copied));
}
}
int main()
{
 TestCorrelationStoreRejectsIncompleteIdentityAndCopiesExactOrigin();
 TestPlayerRemovalPreservesOnlyLiveRootSpellAndMapDestroyKeepsDetached();
 TestRecordClearsDetachedMarkerAndRetireRequiresExactOwnerBinding();
 return 0;
}
