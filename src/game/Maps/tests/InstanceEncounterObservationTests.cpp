#include "Maps/InstanceEncounterObservation.h"

#include <cstdlib>
#include <iostream>

namespace
{
int failures = 0;

void Check(bool condition, char const* name)
{
    if (condition)
        return;
    std::cerr << "FAIL: " << name << std::endl;
    ++failures;
}

void TestUnknownDefaultIsExplicit()
{
    InstanceEncounterSourceSnapshot snapshot;
    Check(snapshot.IsValid() &&
          snapshot.completeness == InstanceEncounterSourceCompleteness::Unknown &&
          snapshot.sources.empty(),
          "default snapshot is a valid explicit Unknown");
}

void TestCompleteAndPartialSourceSets()
{
    InstanceEncounterSourceSnapshot snapshot;
    snapshot.sourceSetId = 309;
    snapshot.schemaVersion = 1;
    snapshot.completeness = InstanceEncounterSourceCompleteness::Complete;
    snapshot.sources.push_back({1, InstanceEncounterSourceState::Completed, 14515});
    snapshot.sources.push_back({2, InstanceEncounterSourceState::InProgress});
    snapshot.sources.push_back({3, InstanceEncounterSourceState::NotStarted});
    Check(snapshot.IsValid(), "complete stable source set is accepted");
    Check(snapshot.sources.front().subjectEntry == 14515,
          "optional source-to-Creature entry mapping is retained as a value");
    snapshot.sources.front().progressGroupId = 7;
    Check(snapshot.IsValid() && snapshot.sources.front().progressGroupId == 7,
          "optional progress-group membership is retained as a detached scalar");
    snapshot.sources.front().progressGroupId = 0;
    snapshot.sources.front().phaseEvidenceAuraSpellId = 24190;
    snapshot.sources.front().positivePhaseId = 1;
    Check(snapshot.IsValid(), "paired positive Phase 1 marker is accepted");
    snapshot.sources.front().positivePhaseId = 2;
    Check(snapshot.IsValid(), "paired positive Phase 2 marker is accepted");
    snapshot.sources.front().positivePhaseId = 0;
    Check(!snapshot.IsValid(), "phase evidence marker cannot omit its positive phase ID");
    snapshot.sources.front().positivePhaseId = 2;
    snapshot.sources.front().subjectEntry = 0;
    Check(!snapshot.IsValid(), "phase evidence marker requires an audited subject entry");
    snapshot.sources.front().subjectEntry = 14515;

    snapshot.completeness = InstanceEncounterSourceCompleteness::Partial;
    snapshot.sources.pop_back();
    Check(snapshot.IsValid(), "partial source set retains explicit positive rows");

    snapshot.sources[0].state = InstanceEncounterSourceState::Unknown;
    Check(snapshot.IsValid(), "unknown row state does not erase source identity");

    InstanceEncounterSourceSnapshot observerSnapshot;
    observerSnapshot.sourceSetId = 309;
    observerSnapshot.schemaVersion = 6;
    observerSnapshot.completeness = InstanceEncounterSourceCompleteness::Complete;
    InstanceEncounterSourceObservation member;
    member.sourceId = 10;
    member.state = InstanceEncounterSourceState::Completed;
    member.progressGroupId = 7;
    observerSnapshot.sources.push_back(member);
    InstanceEncounterSourceObservation observer;
    observer.sourceId = 11;
    observer.subjectEntry = 14834;
    observer.progressObserverGroupId = 7;
    observer.progressObserverAuraSpellId = 24692;
    observerSnapshot.sources.push_back(observer);
    Check(observerSnapshot.IsValid(),
          "progress observer references an existing group and audited subject/Aura");
    observerSnapshot.sources.back().progressObserverGroupId = 8;
    Check(!observerSnapshot.IsValid(),
          "progress observer cannot reference an undeclared group");
    observerSnapshot.sources.back().progressObserverGroupId = 7;
    observerSnapshot.sources.back().progressObserverAuraSpellId = 0;
    Check(!observerSnapshot.IsValid(),
          "progress observer cannot omit its Aura identity");
    observerSnapshot.sources.back().progressObserverAuraSpellId = 24692;
    InstanceEncounterSourceObservation duplicateObserver = observerSnapshot.sources.back();
    duplicateObserver.sourceId = 12;
    observerSnapshot.sources.push_back(duplicateObserver);
    Check(!observerSnapshot.IsValid(),
          "a progress group cannot declare multiple competing Aura observers");
}

void TestInvalidSnapshotShapesAreRejected()
{
    InstanceEncounterSourceSnapshot snapshot;
    snapshot.sourceSetId = 309;
    snapshot.schemaVersion = 1;
    snapshot.completeness = InstanceEncounterSourceCompleteness::Complete;
    snapshot.sources.push_back({1, InstanceEncounterSourceState::Completed});
    snapshot.sources.push_back({1, InstanceEncounterSourceState::InProgress});
    Check(!snapshot.IsValid(), "duplicate source IDs are rejected");

    snapshot.sources.pop_back();
    snapshot.schemaVersion = 0;
    Check(!snapshot.IsValid(), "source snapshots require a schema version");

    snapshot.schemaVersion = 1;
    snapshot.sources.clear();
    Check(!snapshot.IsValid(), "Complete cannot claim an empty curated roster");

    snapshot.completeness = InstanceEncounterSourceCompleteness::Unknown;
    Check(!snapshot.IsValid(), "Unknown cannot carry a claimed source set");
}
}

int main()
{
    TestUnknownDefaultIsExplicit();
    TestCompleteAndPartialSourceSets();
    TestInvalidSnapshotShapesAreRejected();
    if (failures)
    {
        std::cerr << "Instance encounter observation failures: "
                  << failures << std::endl;
        return EXIT_FAILURE;
    }
    std::cout << "Instance encounter observation tests passed" << std::endl;
    return EXIT_SUCCESS;
}
