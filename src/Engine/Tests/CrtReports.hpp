// CrtReports.hpp
// Test executables only. The MSVC runtime shows a modal dialog for abort() and
// for debug CRT errors, which hangs an unattended run until its timeout and
// hides the message. Send those reports to stderr instead; the process still
// fails. A no-op on every other platform.
#pragma once

#if defined(_MSC_VER)
#include <crtdbg.h>
#include <cstdlib>
#include <initializer_list>
#endif

namespace EngineTest {
inline void SendCrtReportsToStderr() {
#if defined(_MSC_VER)
    _set_abort_behavior(0, _CALL_REPORTFAULT);
#if defined(_DEBUG)
    for (const int type : {_CRT_WARN, _CRT_ERROR, _CRT_ASSERT}) {
        _CrtSetReportMode(type, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(type, _CRTDBG_FILE_STDERR);
    }
#endif
#endif
}
} // namespace EngineTest
