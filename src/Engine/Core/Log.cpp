// Log.cpp
// P03: the only engine source that writes directly to stderr (the default sink).
#include "Engine/Core/Log.hpp"

#include <cstdlib>
#include <iostream>

#if (defined(__unix__) || defined(__APPLE__)) && __has_include(<execinfo.h>)
#define ENGINE_HAS_BACKTRACE 1
#include <execinfo.h>
#include <unistd.h>
#endif

namespace Engine::Log {
namespace {

// Function-local state avoids static-initialization-order issues if an
// Application or logger user is constructed before main.
Level &LevelState() noexcept {
    static Level level = Level::Info;
    return level;
}

Sink &SinkState() noexcept {
    static Sink sink;
    return sink;
}

const char *LevelName(Level level) noexcept {
    switch (level) {
    case Level::Trace:
        return "trace";
    case Level::Debug:
        return "debug";
    case Level::Info:
        return "info";
    case Level::Warning:
        return "warning";
    case Level::Error:
        return "error";
    case Level::Fatal:
        return "fatal";
    }
    return "unknown";
}

void DefaultSink(Level level, std::string_view message) noexcept {
    try {
        std::cerr << '[' << LevelName(level) << "] " << message << '\n';
    } catch (...) {
        // stderr is best-effort; diagnostics never throw.
    }
}

} // namespace

void SetLevel(Level level) noexcept { LevelState() = level; }

Level GetLevel() noexcept { return LevelState(); }

bool ShouldLog(Level level) noexcept {
    return static_cast<int>(level) >= static_cast<int>(LevelState());
}

void SetSink(Sink sink) noexcept {
    try {
        SinkState() = std::move(sink);
    } catch (...) {
        // Keep the previous sink; a failed diagnostic setup must not throw.
    }
}

void ResetSink() noexcept { SetSink(Sink{}); }

void Write(Level level, std::string_view message) noexcept {
    if (!ShouldLog(level)) {
        return;
    }
    try {
        if (SinkState()) {
            SinkState()(level, message);
        } else {
            DefaultSink(level, message);
        }
    } catch (...) {
        // A throwing custom sink falls back to stderr. A throwing fallback is
        // swallowed as well; the process must not terminate from diagnostics.
        try {
            DefaultSink(level, message);
        } catch (...) {
        }
    }
}

void FatalMessage(std::string_view message, const char *file, int line) noexcept {
    std::string formatted;
    try {
        if (file != nullptr) {
            formatted = std::string(file) + ':' + std::to_string(line) + ": ";
        }
        formatted.append(message.data(), message.size());
    } catch (...) {
        formatted = "fatal error";
    }

    Write(Level::Fatal, formatted);

#ifdef ENGINE_HAS_BACKTRACE
    Write(Level::Fatal, "Stack trace:");
    void *frames[64];
    const int count = backtrace(frames, 64);
    if (count > 0) {
        // Deliberately writes to stderr rather than through a user sink: a
        // custom sink may itself be implicated in the fatal path.
        backtrace_symbols_fd(frames, count, STDERR_FILENO);
    }
#endif

    std::abort();
}

const char *ToString(Level level) noexcept { return LevelName(level); }

void WriteDefault(Level level, std::string_view message) noexcept { DefaultSink(level, message); }

} // namespace Engine::Log
