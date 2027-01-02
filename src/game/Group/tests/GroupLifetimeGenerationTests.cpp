#include "GroupLifetimeGeneration.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <iostream>
#include <limits>
#include <thread>
#include <vector>

namespace
{
using MaNGOS::GroupLifetimeGenerationCounter;

void TestGroupLifetimeGenerationStartsAtOneAndIsMonotonic()
{
    GroupLifetimeGenerationCounter counter;
    assert(counter.Next() == 1);
    assert(counter.Next() == 2);
    assert(counter.Next() == 3);
}

void TestGroupLifetimeGenerationExhaustionDoesNotWrapOrReuse()
{
    using Value = GroupLifetimeGenerationCounter::Value;
    Value const maximum = std::numeric_limits<Value>::max();
    GroupLifetimeGenerationCounter counter(maximum - 2);

    assert(counter.Next() == maximum - 1);
    assert(counter.Next() == maximum);
    assert(counter.Next() == 0);
    assert(counter.Next() == 0);
}

void TestGroupLifetimeGenerationConcurrentAllocationsAreUnique()
{
    constexpr std::size_t threadCount = 8;
    constexpr std::size_t valuesPerThread = 256;
    constexpr std::size_t totalValues = threadCount * valuesPerThread;

    GroupLifetimeGenerationCounter counter;
    std::vector<GroupLifetimeGenerationCounter::Value> values(totalValues);
    std::vector<std::thread> workers;
    workers.reserve(threadCount);

    for (std::size_t worker = 0; worker < threadCount; ++worker)
    {
        workers.emplace_back([worker, valuesPerThread, &counter, &values]()
        {
            std::size_t const begin = worker * valuesPerThread;
            for (std::size_t offset = 0; offset < valuesPerThread; ++offset)
                values[begin + offset] = counter.Next();
        });
    }

    for (std::thread& worker : workers)
        worker.join();

    std::sort(values.begin(), values.end());
    for (std::size_t index = 0; index < values.size(); ++index)
        assert(values[index] == index + 1);
}
} // namespace

int main()
{
    TestGroupLifetimeGenerationStartsAtOneAndIsMonotonic();
    TestGroupLifetimeGenerationExhaustionDoesNotWrapOrReuse();
    TestGroupLifetimeGenerationConcurrentAllocationsAreUnique();
    std::cout << "Group lifetime generation tests passed\n";
    return 0;
}
