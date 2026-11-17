// Log.hpp
//
// Core diagnostics (P03). Thread-safe logging with a pluggable sink, level
// filtering, a default stderr sink, and a fatal path that prints a stack trace
// where the platform provides one.
//
// Contract:
//  * Logging never throws, including from platform C callbacks and destructors.
//    Formatting and sink failures are contained; the default sink is used as
//    a fallback.
//  * Level filtering is inclusive: a message is emitted when its level is at
//    least the configured level. The default is Info.
//  * Level access is atomic. Sink replacement and invocation are serialized;
//    callbacks can log/reconfigure reentrantly, but must not wait on jobs that
//    may themselves log. ResetSink waits for in-flight callback completion.
//  * FatalMessage logs and aborts. It is used by ENGINE_ASSERT and
//    ENGINE_VERIFY; it is not a signal handler and is not async-signal-safe.
#pragma once

#include <functional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

namespace Engine::Log {

enum class Level { Trace = 0, Debug, Info, Warning, Error, Fatal };

using Sink = std::function<void(Level, std::string_view)>;

void SetLevel(Level level) noexcept;
Level GetLevel() noexcept;
bool ShouldLog(Level level) noexcept;

// An empty sink restores the default stderr sink. Assignment failures keep
// the previous sink and never escape.
void SetSink(Sink sink) noexcept;
void ResetSink() noexcept;

// P19: lower-case level name ("info", "warning", ...) and direct access to the
// default stderr sink, for sinks that add a destination without replacing it.
const char *ToString(Level level) noexcept;
void WriteDefault(Level level, std::string_view message) noexcept;

void Write(Level level, std::string_view message) noexcept;

namespace Detail {
template <typename... Args> std::string Format(Args &&...args) {
    std::ostringstream stream;
    (stream << ... << std::forward<Args>(args));
    return stream.str();
}
} // namespace Detail

// Formats with operator<< and writes at the requested level. Formatting and
// allocation failures are contained.
template <typename... Args> void Writef(Level level, Args &&...args) noexcept {
    if (!ShouldLog(level)) {
        return;
    }
    try {
        Write(level, Detail::Format(std::forward<Args>(args)...));
    } catch (...) {
        // Diagnostics must never break the caller.
    }
}

template <typename... Args> void Trace(Args &&...args) noexcept {
    Writef(Level::Trace, std::forward<Args>(args)...);
}
template <typename... Args> void Debug(Args &&...args) noexcept {
    Writef(Level::Debug, std::forward<Args>(args)...);
}
template <typename... Args> void Info(Args &&...args) noexcept {
    Writef(Level::Info, std::forward<Args>(args)...);
}
template <typename... Args> void Warning(Args &&...args) noexcept {
    Writef(Level::Warning, std::forward<Args>(args)...);
}
template <typename... Args> void Error(Args &&...args) noexcept {
    Writef(Level::Error, std::forward<Args>(args)...);
}

// Logs a fatal message, prints a stack trace where supported, then aborts.
[[noreturn]] void FatalMessage(std::string_view message, const char *file = nullptr,
                               int line = 0) noexcept;

template <typename... Args> [[noreturn]] void Fatal(Args &&...args) noexcept {
    std::string message;
    try {
        message = Detail::Format(std::forward<Args>(args)...);
    } catch (...) {
        message = "fatal error (message formatting failed)";
    }
    FatalMessage(message, nullptr, 0);
}

} // namespace Engine::Log

// ENGINE_ASSERT is a debug assertion: it is compiled out under NDEBUG and the
// condition is not evaluated. ENGINE_VERIFY always evaluates its condition and
// fails in every configuration. Both route through the fatal handler.
#ifndef NDEBUG
#define ENGINE_ASSERT(condition)                                                                   \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            ::Engine::Log::FatalMessage("Assertion failed: " #condition, __FILE__, __LINE__);      \
        }                                                                                          \
    } while (false)
#else
#define ENGINE_ASSERT(condition) ((void)0)
#endif

#define ENGINE_VERIFY(condition)                                                                   \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            ::Engine::Log::FatalMessage("Verification failed: " #condition, __FILE__, __LINE__);   \
        }                                                                                          \
    } while (false)
