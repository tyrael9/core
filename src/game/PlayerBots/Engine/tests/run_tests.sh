#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../../../.." && pwd)"
OUT="$(mktemp /tmp/partybot-engine-tests.XXXXXX)"
OUT_SOURCE_SET="$(mktemp /tmp/partybot-source-set-tests.XXXXXX)"
OUT_SPELL_RATE="$(mktemp /tmp/partybot-spell-rate-tests.XXXXXX)"
OUT_RAID_REDUCER="$(mktemp /tmp/partybot-raid-reducer-tests.XXXXXX)"
OUT_RAID_AUTHORITY="$(mktemp /tmp/partybot-raid-authority-tests.XXXXXX)"
OUT_ENCOUNTER_OBJECTIVES="$(mktemp /tmp/partybot-encounter-objectives-tests.XXXXXX)"
OUT_ENCOUNTER_OBJECTIVE_PROVIDERS="$(mktemp /tmp/partybot-encounter-objective-providers-tests.XXXXXX)"
OUT_ENCOUNTER_OBJECTIVE_HEADER="$(mktemp /tmp/partybot-encounter-objective-header-tests.XXXXXX)"
OUT_ENCOUNTER_OBJECTIVE_PROVIDER_HEADER="$(mktemp /tmp/partybot-encounter-objective-provider-header-tests.XXXXXX)"
OUT_RAID_CANDIDATES="$(mktemp /tmp/partybot-raid-candidates-tests.XXXXXX)"
OUT_ENCOUNTER_OBSERVATION="$(mktemp /tmp/partybot-encounter-observation-tests.XXXXXX)"
OUT_SPATIAL_GEOMETRY="$(mktemp /tmp/partybot-spatial-geometry-tests.XXXXXX)"
OUT_SPATIAL_FRAME="$(mktemp /tmp/partybot-spatial-frame-tests.XXXXXX)"
OUT_SPATIAL_RELATIONS="$(mktemp /tmp/partybot-spatial-relations-tests.XXXXXX)"
OUT_ENCOUNTER_PIPELINE="$(mktemp /tmp/partybot-encounter-pipeline-tests.XXXXXX)"
OUT_INSTANCE_ENCOUNTER="$(mktemp /tmp/instance-encounter-observation-tests.XXXXXX)"
OUT_DAMAGE_OBSERVER="$(mktemp /tmp/player-damage-observer-tests.XXXXXX)"
OUT_DAMAGE_ADAPTER="$(mktemp /tmp/partybot-damage-adapter-tests.XXXXXX)"
OUT_GROUP_LIFETIME="$(mktemp /tmp/group-lifetime-generation-tests.XXXXXX)"
OUT_RANDOM_REFRESH="$(mktemp /tmp/random-bot-refresh-schedule-tests.XXXXXX)"
OUT_SPELL_CORRELATION="$(mktemp /tmp/partybot-spell-correlation-store-tests.XXXXXX)"
OUT_ITEM_USE_CORRELATION="$(mktemp /tmp/partybot-item-use-correlation-store-tests.XXXXXX)"
OUT_ACTION_HEADER="$(mktemp /tmp/partybot-action-header-boundary-tests.XXXXXX)"
OUT_COMMAND_RUNTIME_HEADER="$(mktemp /tmp/partybot-command-runtime-header-tests.XXXXXX)"
OUT_TRIGGER_MULTIPLIER_HEADER="$(mktemp /tmp/partybot-trigger-multiplier-header-tests.XXXXXX)"
OUT_VALUE_HEADER="$(mktemp /tmp/partybot-value-header-tests.XXXXXX)"
OUT_DECISION_TRACE_HEADER="$(mktemp /tmp/partybot-decision-trace-header-tests.XXXXXX)"
OUT_GROUP_RAID_SPELL_ACTION="$(mktemp /tmp/group-raid-spell-action-tests.XXXXXX)"
OUT_GROUP_RAID_SPELL_ACTION_HEADER="$(mktemp /tmp/group-raid-spell-action-header-tests.XXXXXX)"
trap 'rm -f "$OUT" "$OUT_SOURCE_SET" "$OUT_SPELL_RATE" "$OUT_RAID_REDUCER" "$OUT_RAID_AUTHORITY" "$OUT_ENCOUNTER_OBJECTIVES" "$OUT_ENCOUNTER_OBJECTIVE_PROVIDERS" "$OUT_ENCOUNTER_OBJECTIVE_HEADER" "$OUT_ENCOUNTER_OBJECTIVE_PROVIDER_HEADER" "${OUT_RAID_CANDIDATES}" "$OUT_ENCOUNTER_OBSERVATION" "$OUT_SPATIAL_GEOMETRY" "$OUT_SPATIAL_FRAME" "$OUT_SPATIAL_RELATIONS" "$OUT_ENCOUNTER_PIPELINE" "$OUT_INSTANCE_ENCOUNTER" "$OUT_DAMAGE_OBSERVER" "$OUT_DAMAGE_ADAPTER" "$OUT_GROUP_LIFETIME" "$OUT_RANDOM_REFRESH" "$OUT_SPELL_CORRELATION" "$OUT_ITEM_USE_CORRELATION" "$OUT_ACTION_HEADER" "$OUT_COMMAND_RUNTIME_HEADER" "$OUT_TRIGGER_MULTIPLIER_HEADER" "$OUT_VALUE_HEADER" "$OUT_DECISION_TRACE_HEADER" "$OUT_GROUP_RAID_SPELL_ACTION" "$OUT_GROUP_RAID_SPELL_ACTION_HEADER"' EXIT
c++ -std=c++14 -Wall -Wextra -pedantic -pthread \
    -I "$ROOT/src/game" \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/PartyCoordinator.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/Action.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/PartyBotEngine.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/ProductionStrategies.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/GroupRaidOwnerReceiptEngine.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/GroupRaidWorldCoordinator.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/GroupRaidObservationStore.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/EncounterObservationStore.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/ObservedDamageNotification.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/ShadowStrategies.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotEngineTests.cpp" \
    -o "$OUT"
"$OUT"

c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/ObservedDamageSourceSetTests.cpp" \
    -o "$OUT_SOURCE_SET"
"$OUT_SOURCE_SET"

c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/ObservedSpellDamageRateTests.cpp" \
    -o "$OUT_SPELL_RATE"
"$OUT_SPELL_RATE"

c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidObservationReducerTests.cpp" \
    -o "$OUT_RAID_REDUCER"
"$OUT_RAID_REDUCER"

c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/EncounterObservationContractTests.cpp" \
    -o "$OUT_ENCOUNTER_OBSERVATION"
"$OUT_ENCOUNTER_OBSERVATION"

c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/EncounterSpatialGeometryContractTests.cpp" \
    -o "$OUT_SPATIAL_GEOMETRY"

c++ -std=c++14 -Wall -Wextra -pedantic -pthread \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/EncounterSpatialGeometryFrameTests.cpp" \
    -o "$OUT_SPATIAL_FRAME"
"$OUT_SPATIAL_FRAME"
c++ -std=c++14 -Wall -Wextra -pedantic -pthread \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/EncounterSpatialPositionRelationFrameTests.cpp" \
    -o "$OUT_SPATIAL_RELATIONS"
"$OUT_SPATIAL_RELATIONS"
"$OUT_SPATIAL_GEOMETRY"

c++ -std=c++14 -Wall -Wextra -pedantic -pthread \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/EncounterObservationStore.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/tests/EncounterObservationPipelineTests.cpp" \
    -o "$OUT_ENCOUNTER_PIPELINE"
"$OUT_ENCOUNTER_PIPELINE"

c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game" \
    "$ROOT/src/game/Maps/tests/InstanceEncounterObservationTests.cpp" \
    -o "$OUT_INSTANCE_ENCOUNTER"
"$OUT_INSTANCE_ENCOUNTER"

c++ -std=c++14 -Wall -Wextra -pedantic -pthread -I "$ROOT/src/game/PlayerBots/Engine" "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidAssignmentAuthorityTests.cpp" -o "$OUT_RAID_AUTHORITY"
"$OUT_RAID_AUTHORITY"

c++ -std=c++14 -Wall -Wextra -pedantic -I "$ROOT/src/game/PlayerBots/Engine" "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidEncounterObjectiveContractTests.cpp" -o "$OUT_ENCOUNTER_OBJECTIVES"
"$OUT_ENCOUNTER_OBJECTIVES"

c++ -std=c++14 -Wall -Wextra -pedantic -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidObservedSpellActionTests.cpp" \
    -o "$OUT_GROUP_RAID_SPELL_ACTION"
"$OUT_GROUP_RAID_SPELL_ACTION"

c++ -std=c++14 -Wall -Wextra -pedantic -pthread -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidEncounterObjectiveProviderCatalogTests.cpp" \
    -o "$OUT_ENCOUNTER_OBJECTIVE_PROVIDERS"
"$OUT_ENCOUNTER_OBJECTIVE_PROVIDERS"

c++ -std=c++14 -Wall -Wextra -pedantic -pthread -I "$ROOT/src/game/PlayerBots/Engine" "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidCandidateProducerTests.cpp" -o "$OUT_RAID_CANDIDATES"
"$OUT_RAID_CANDIDATES"

c++ -std=c++14 -Wall -Wextra -pedantic -pthread \
    -I "$ROOT/src/game" \
    "$ROOT/src/game/AI/PlayerDamageObserver.cpp" \
    "$ROOT/src/game/Maps/MapRuntimeObserver.cpp" \
    "$ROOT/src/game/AI/tests/PlayerDamageObserverTests.cpp" \
    -o "$OUT_DAMAGE_OBSERVER"
"$OUT_DAMAGE_OBSERVER"

c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game" \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/PartyBotDamageObservationAdapterTests.cpp" \
    -o "$OUT_DAMAGE_ADAPTER"
"$OUT_DAMAGE_ADAPTER"

c++ -std=c++14 -Wall -Wextra -pedantic -pthread \
    -I "$ROOT/src/game/Group" \
    "$ROOT/src/game/Group/tests/GroupLifetimeGenerationTests.cpp" \
    -o "$OUT_GROUP_LIFETIME"
"$OUT_GROUP_LIFETIME"

c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game" \
    -I "$ROOT/src/game/PlayerBots" \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/PartyBotSpellActionCorrelationStore.cpp" \
    "$ROOT/src/game/PlayerBots/tests/PartyBotSpellActionCorrelationStoreTests.cpp" \
    -o "$OUT_SPELL_CORRELATION"
"$OUT_SPELL_CORRELATION"

c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game" \
    -I "$ROOT/src/game/PlayerBots" \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/PartyBotItemUseCorrelationStore.cpp" \
    "$ROOT/src/game/PlayerBots/tests/PartyBotItemUseCorrelationStoreTests.cpp" \
    -o "$OUT_ITEM_USE_CORRELATION"
"$OUT_ITEM_USE_CORRELATION"

c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game/PlayerBots" \
    "$ROOT/src/game/PlayerBots/tests/RandomBotRefreshScheduleTests.cpp" \
    -o "$OUT_RANDOM_REFRESH"
"$OUT_RANDOM_REFRESH"

# Prove the public Action header is usable with DecisionContext incomplete.
# Action.cpp owns the default implementation that needs the complete context.
c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game" \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/Action.cpp" \
    "$ROOT/src/game/PlayerBots/Engine/tests/ActionHeaderBoundaryTests.cpp" \
    -o "$OUT_ACTION_HEADER"
"$OUT_ACTION_HEADER"

# CoreCommandRuntime uses detached identity values by reference. Its own
# header must be complete without including DecisionContext.h.
c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game" \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/CoreCommandRuntimeHeaderBoundaryTests.cpp" \
    -o "$OUT_COMMAND_RUNTIME_HEADER"
"$OUT_COMMAND_RUNTIME_HEADER"

# Trigger and Multiplier accept DecisionContext only by reference, while
# Strategy stores Trigger behind shared_ptr. All three headers must stand alone.
c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/TriggerMultiplierHeaderBoundaryTests.cpp" \
    -o "$OUT_TRIGGER_MULTIPLIER_HEADER"
"$OUT_TRIGGER_MULTIPLIER_HEADER"

# The Value<T> interface accepts DecisionContext only by reference. The
# CachedValue template implementation lives separately and owns the full context.
c++ -std=c++14 -Wall -Wextra -pedantic \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/ValueHeaderBoundaryTests.cpp" \
    -o "$OUT_VALUE_HEADER"
"$OUT_VALUE_HEADER"

# PartyCoordinatorCommandAccess declares Coordinator/Party/snapshot/lease
# dependencies opaquely; verify the adapter header stands alone.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/PartyCoordinatorCommandAccessHeaderBoundaryTests.cpp"

# DecisionTrace is an observer/trace interface. Its header must not import
# the concrete DecisionContext object graph merely to expose reference APIs.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/framework" \
    -I "$ROOT/src/shared" \
    -I "$ROOT/src/game" \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/DecisionTraceHeaderBoundaryTests.cpp"

# DecisionContext accepts PartyCoordinator only through references. Its public
# header must compile without importing the complete Coordinator implementation.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/DecisionContextHeaderBoundaryTests.cpp"

# Coordinator encounter lifecycle/trace payloads are detached Engine value
# contracts. Compile them without importing the Coordinator implementation.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/PartyCoordinatorEncounterEventsHeaderBoundaryTests.cpp"

# Coordinator reservation rows are detached Engine values. Compile their DTO
# header without importing the Coordinator implementation or registry.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/PartyCoordinatorReservationTypesHeaderBoundaryTests.cpp"

# Concrete assignment-aware triggers own the HostileOwnership value contract
# they inspect; compile them without PartyCoordinator.h in the include chain.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/HostileAssignmentTriggerHeaderBoundaryTests.cpp"

# PartySnapshot's Group/Raid view needs detached observation values, not the
# reducer algorithm header. Compile the view contract in isolation.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/PartySnapshotGroupObservationHeaderBoundaryTests.cpp"

# The Store facade publishes detached observation/result values; it must not
# pull the reducer algorithm implementation into ordinary storage consumers.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidObservationStoreHeaderBoundaryTests.cpp"

# Assignment Authority consumes the observation DTOs but does not run reduction.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidAssignmentAuthorityHeaderBoundaryTests.cpp"

# PartySnapshot owns the complete observation payload as a value, not reducer logic.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/PartySnapshotHeaderBoundaryTests.cpp"

# Candidate production consumes assignment/observation values, not the authority.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidCandidateProducerHeaderBoundaryTests.cpp"

# Owner Receipt owns its DTO dependencies explicitly and remains reducer-opaque.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidOwnerReceiptEngineHeaderBoundaryTests.cpp"

# Group/Raid identity/generation values form a lightweight standalone contract.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidIdentityTypesHeaderBoundaryTests.cpp"

# Encounter Objective candidates are detached Group-wide provider values;
# their contract must compile without Coordinator or Map implementation headers.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidEncounterObjectiveContractHeaderBoundaryTests.cpp"

# Positive spell contribution evidence is a detached shared Group/Map value contract.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidObservedSpellActionStoreHeaderBoundaryTests.cpp"

c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidObservedSpellActionHeaderBoundaryTests.cpp"

# Assignment lifecycle rows/events and transition policy do not require the
# complete roster/map GroupRaid contract.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidAssignmentContractHeaderBoundaryTests.cpp"

# Encounter objective Providers consume the complete Group and Encounter value frames.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidEncounterObjectiveProviderCatalogHeaderBoundaryTests.cpp"

# Candidate/authorized assignment payloads must compile from their DTO header.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidAssignmentTypesHeaderBoundaryTests.cpp"

# Group roster and owning-Map source observations are value DTOs. Their
# contract header must compile without importing GroupRaidContract algorithms.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidSourceObservationTypesHeaderBoundaryTests.cpp"

# The observation reducer depends on a focused pure algorithm header, not the
# compatibility aggregate or a transitive include from another subsystem.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRaidSourceObservationAlgorithmsHeaderBoundaryTests.cpp"

# The World-thread roster registry imports only the source-observation algorithm
# contract required by PublishFrame; it does not need assignment lifecycle state.
c++ -std=c++14 -Wall -Wextra -pedantic -fsyntax-only \
    -I "$ROOT/src/game/PlayerBots/Engine" \
    "$ROOT/src/game/PlayerBots/Engine/tests/GroupRosterRegistryHeaderBoundaryTests.cpp"
