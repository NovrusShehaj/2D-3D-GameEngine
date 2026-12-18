// LogTest.cpp
// P03: level filtering, pluggable sink capture, formatting containment, and
// the documented ENGINE_ASSERT/ENGINE_VERIFY evaluation rules.
#include "Engine/Core/Log.hpp"

#include "TestFramework.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace {
struct Captured {
    Engine::Log::Level level;
    std::string message;
};

std::vector<Captured> g_Captured;

void Capture(Engine::Log::Level level, std::string_view message) {
    g_Captured.push_back({level, std::string(message)});
}

void ResetLog() {
    g_Captured.clear();
    Engine::Log::ResetSink();
    Engine::Log::SetLevel(Engine::Log::Level::Info);
}

struct LogGuard {
    LogGuard() { ResetLog(); }
    ~LogGuard() { ResetLog(); }
};
} // namespace

ENGINE_TEST(log, levels_and_sink) {
    LogGuard guard;
    Engine::Log::SetSink(Capture);
    Engine::Log::SetLevel(Engine::Log::Level::Trace);

    Engine::Log::Trace("trace ", 1);
    Engine::Log::Debug("debug ", 2);
    Engine::Log::Info("info ", 3);
    Engine::Log::Warning("warning ", 4);
    Engine::Log::Error("error ", 5);

    REQUIRE(g_Captured.size() == 5);
    CHECK(g_Captured[0].level == Engine::Log::Level::Trace);
    CHECK(g_Captured[0].message == "trace 1");
    CHECK(g_Captured[1].level == Engine::Log::Level::Debug);
    CHECK(g_Captured[1].message == "debug 2");
    CHECK(g_Captured[2].level == Engine::Log::Level::Info);
    CHECK(g_Captured[2].message == "info 3");
    CHECK(g_Captured[3].level == Engine::Log::Level::Warning);
    CHECK(g_Captured[3].message == "warning 4");
    CHECK(g_Captured[4].level == Engine::Log::Level::Error);
    CHECK(g_Captured[4].message == "error 5");
}

ENGINE_TEST(log, level_filtering) {
    LogGuard guard;
    Engine::Log::SetSink(Capture);
    Engine::Log::SetLevel(Engine::Log::Level::Warning);

    CHECK(!Engine::Log::ShouldLog(Engine::Log::Level::Info));
    CHECK(Engine::Log::ShouldLog(Engine::Log::Level::Warning));
    CHECK(Engine::Log::ShouldLog(Engine::Log::Level::Error));

    Engine::Log::Info("hidden");
    Engine::Log::Warning("shown");
    Engine::Log::Error("also shown");

    REQUIRE(g_Captured.size() == 2);
    CHECK(g_Captured[0].message == "shown");
    CHECK(g_Captured[1].message == "also shown");
}

ENGINE_TEST(log, formatting_and_sink_reset_are_contained) {
    LogGuard guard;
    Engine::Log::SetSink(Capture);
    Engine::Log::SetLevel(Engine::Log::Level::Trace);

    CHECK_NOTHROW(Engine::Log::Info("value=", 42, " ratio=", 1.5, " text=", "ok"));
    REQUIRE(g_Captured.size() == 1);
    CHECK(g_Captured[0].message == "value=42 ratio=1.5 text=ok");

    Engine::Log::ResetSink();
    CHECK_NOTHROW(Engine::Log::Info("default sink is best effort"));
}

ENGINE_TEST(log, assert_and_verify_evaluation_rules) {
    LogGuard guard;
    ENGINE_ASSERT(true);
    const std::string text = "ok"; // Not a constant expression (MSVC C4127).
    ENGINE_VERIFY(text.size() == 2);

    int assertSideEffects = 0;
    int verifySideEffects = 0;
    ENGINE_ASSERT(++assertSideEffects == 1);
    ENGINE_VERIFY(++verifySideEffects == 1);

#ifndef NDEBUG
    CHECK(assertSideEffects == 1);
#else
    CHECK(assertSideEffects == 0); // ENGINE_ASSERT is compiled out in Release.
#endif
    CHECK(verifySideEffects == 1); // ENGINE_VERIFY always evaluates.
}
