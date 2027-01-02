#include "PartySnapshot.h"

#include <type_traits>

using namespace PartyBotEngine;

static_assert(sizeof(PartySnapshot) > 0,
              "PartySnapshot must remain a complete value type");
static_assert(std::is_same<
                  decltype(PartySnapshot::groupRaidObservation),
                  GroupRaid::GroupRaidObservation>::value,
              "PartySnapshot must own the detached Group/Raid observation DTO");
