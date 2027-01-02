#include "GroupRaidEncounterObjectiveProviderCatalog.h"

#include <type_traits>
#include <vector>

using namespace PartyBotEngine::GroupRaid;

static_assert(sizeof(GroupRaidEncounterObjectiveProviderCatalog) > 0,
              "the objective provider catalog must be a complete bounded Engine value");
static_assert(std::is_same<
                  decltype(&GroupRaidEncounterObjectiveProviderCatalog::RegisterProvider),
                  bool (GroupRaidEncounterObjectiveProviderCatalog::*)(
                      std::uint32_t, EncounterObjectiveProviderFunction)>::value,
              "providers register only a stable ID and stateless value callback");
static_assert(std::is_same<
                  decltype(&GroupRaidEncounterObjectiveProviderCatalog::BuildCandidates),
                  EncounterObjectiveProviderResult (GroupRaidEncounterObjectiveProviderCatalog::*)(
                      GroupRaidObservation const&, EncounterObservationFrame const&,
                      std::uint32_t, std::vector<EncounterObjectiveCandidate>&) const>::value,
              "provider outputs are detached values bound to one Group and Encounter observation");
