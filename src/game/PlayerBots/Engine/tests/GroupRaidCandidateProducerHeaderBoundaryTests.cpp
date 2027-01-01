#include "GroupRaidCandidateProducer.h"

#include <type_traits>
#include <vector>

using namespace PartyBotEngine::GroupRaid;

static_assert(sizeof(GroupRaidCandidateBatch) > 0,
              "candidate production must expose a complete detached batch");
static_assert(std::is_same<
                  decltype(&BuildGroupRaidCandidateBatch),
                  CandidateProductionResult (*)(GroupRaidObservation const&,
                      std::uint32_t, std::uint32_t,
                      GroupRaidCandidateBatch&)>::value,
              "candidate production must consume observation DTOs directly");
static_assert(std::is_same<
                  decltype(&AppendGroupRaidObjectiveCandidates),
                  CandidateProductionResult (*)(GroupRaidObservation const&,
                      std::vector<EncounterObjectiveCandidate> const&,
                      std::vector<AuthorizedAssignment> const&,
                      std::uint32_t, std::uint32_t, GroupRaidCandidateBatch&)>::value,
              "objective producer consumes the shared Group observation and active seats");
static_assert(std::is_same<
                  decltype(&AppendGroupRaidHealCandidates),
                  CandidateProductionResult (*)(GroupRaidObservation const&,
                      std::vector<AuthorizedAssignment> const&,
                      std::uint32_t, std::uint32_t,
                      GroupRaidCandidateBatch&)>::value,
              "heal candidate production must consume assignment values directly");
