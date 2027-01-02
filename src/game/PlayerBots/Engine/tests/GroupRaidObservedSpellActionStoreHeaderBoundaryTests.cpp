#include "GroupRaidObservedSpellActionStore.h"

using namespace PartyBotEngine::GroupRaid;

static_assert(MaxPublishedGroupRaidSpellActionFrames == 256u,
              "published positive action frames must remain bounded");
static_assert(sizeof(GroupRaidObservedSpellActionStore) > 0,
              "the World-frame evidence store must be a complete type");
