#include "GroupRosterRegistry.h"

#include <cstddef>
#include <type_traits>
#include <vector>

using PartyBotEngine::GroupRosterRegistry;
using namespace PartyBotEngine::GroupRaid;

using PublishFrameSignature =
    std::size_t (GroupRosterRegistry::*)(
        std::vector<GroupRosterObservation> const&);
using CopyCurrentCompleteSignature =
    bool (GroupRosterRegistry::*)(
        GroupIdentity const&, GroupRosterCursor&) const;
using CopyAllCurrentCompleteSignature =
    std::size_t (GroupRosterRegistry::*)(
        std::vector<GroupRosterCursor>&) const;

static_assert(std::is_same<
                  decltype(&GroupRosterRegistry::PublishFrame),
                  PublishFrameSignature>::value,
              "the World-frame publisher must consume detached roster observations");
static_assert(std::is_same<
                  decltype(&GroupRosterRegistry::CopyCurrentComplete),
                  CopyCurrentCompleteSignature>::value,
              "single-Group reads must return the complete roster cursor by value");
static_assert(std::is_same<
                  decltype(&GroupRosterRegistry::CopyAllCurrentComplete),
                  CopyAllCurrentCompleteSignature>::value,
              "bulk World-thread reads must expose only detached roster cursors");
static_assert(std::is_same<
                  decltype(&GroupRosterRegistry::ClearForTests),
                  void (GroupRosterRegistry::*)()>::value,
              "test cleanup must remain an explicit registry operation");
