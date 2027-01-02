#include "GroupRaidObservedSpellAction.h"

#include <type_traits>

using namespace PartyBotEngine::GroupRaid;

static_assert(std::is_trivially_copyable<GroupRaidSpellActionTerminalObservation>::value,
              "Core spell terminal observation must remain a detached value");
static_assert(std::is_trivially_copyable<GroupRaidObservedSpellAction>::value,
              "accepted spell contribution must remain a detached value");
static_assert(std::is_trivially_copyable<GroupRaidSpellActionPendingObservation>::value,
              "prepare-time spell identity must remain a detached value");
static_assert(MaxGroupRaidObservedSpellActions == 256u,
              "per-Group positive spell evidence must remain bounded");
static_assert(sizeof(GroupRaidObservedSpellActionFrame) > 0,
              "shared spell evidence frame must be a complete value contract");
