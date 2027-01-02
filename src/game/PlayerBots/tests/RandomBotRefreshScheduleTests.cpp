#include "RandomBotRefreshSchedule.h"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>

namespace
{
void TestNonpositiveRefreshIntervalsDisablePeriodicBalancing()
{
    assert(MaNGOS::NormalizeRandomBotRefreshInterval(0) == 0);
    assert(MaNGOS::NormalizeRandomBotRefreshInterval(-1) == 0);
    assert(MaNGOS::NormalizeRandomBotRefreshInterval(-60000) == 0);
    assert(MaNGOS::CountDueRandomBotRefreshes(100000, 0, 0) == 0);
}

void TestPositiveRefreshIntervalsRemainMilliseconds()
{
    assert(MaNGOS::NormalizeRandomBotRefreshInterval(60000) == 60000u);
    assert(MaNGOS::CountDueRandomBotRefreshes(59999, 0, 60000) == 0);
    assert(MaNGOS::CountDueRandomBotRefreshes(60000, 0, 60000) == 1);
    assert(MaNGOS::CountDueRandomBotRefreshes(180000, 0, 60000) == 3);
}

void TestRefreshSchedulePreservesUnsignedElapsedWrap()
{
    std::uint32_t const last = std::numeric_limits<std::uint32_t>::max() - 15u;
    assert(MaNGOS::CountDueRandomBotRefreshes(30u, last, 20u) == 2u);
}
} // namespace

int main()
{
    TestNonpositiveRefreshIntervalsDisablePeriodicBalancing();
    TestPositiveRefreshIntervalsRemainMilliseconds();
    TestRefreshSchedulePreservesUnsignedElapsedWrap();
    std::cout << "Random Bot refresh schedule tests passed\n";
    return 0;
}
