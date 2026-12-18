// AssertionDeathTest.cpp
// P03: verifies the fatal path emits an assertion/verification message and
// aborts. CTest expects this process to fail and matches the output.
#include "Engine/Core/Log.hpp"

#include "CrtReports.hpp"

int main() {
    EngineTest::SendCrtReportsToStderr();
#ifndef NDEBUG
    ENGINE_ASSERT(false);
#else
    ENGINE_VERIFY(false);
#endif
    return 0;
}
