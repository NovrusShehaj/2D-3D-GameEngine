// Scene3D B7 evidence: graphics-independent aggregation and serialization.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <locale>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/utsname.h>
#endif

namespace Lantern::Performance {

struct Size {
    std::size_t width = 0, height = 0;
    bool operator==(const Size &other) const {
        return width == other.width && height == other.height;
    }
};

struct Observation {
    double cpu = 0.0, interval = 0.0;
    Size framebuffer;
    std::uint64_t rendererFrame = 0, gpuFrame = 0;
    double gpu = -1.0;
};

inline std::string Escape(std::string_view text) {
    std::string escaped;
    escaped.reserve(text.size());
    for (const char character : text) {
        switch (character) {
        case '"':
            escaped += "\\\"";
            break;
        case '\\':
            escaped += "\\\\";
            break;
        case '\n':
            escaped += "\\n";
            break;
        case '\r':
            escaped += "\\r";
            break;
        case '\t':
            escaped += "\\t";
            break;
        default:
            if (static_cast<unsigned char>(character) < 0x20) {
                char buffer[8];
                std::snprintf(buffer, sizeof(buffer), "\\u%04x",
                              static_cast<unsigned int>(static_cast<unsigned char>(character)));
                escaped += buffer;
            } else {
                escaped += character;
            }
        }
    }
    return escaped;
}

inline std::string UtcTimestamp() {
    const std::time_t now = std::time(nullptr);
    std::tm utc{};
#if defined(_WIN32)
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &utc);
    return buffer;
}

inline std::string MachineOs() {
#if defined(_WIN32)
    return "Windows";
#elif defined(__APPLE__)
    return "macOS";
#elif defined(__linux__)
    return "Linux";
#else
    return "unknown";
#endif
}

inline std::string MachineArch() {
#if defined(__x86_64__) || defined(_M_X64)
    return "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
    return "arm64";
#elif defined(__i386__) || defined(_M_IX86)
    return "x86";
#else
    return "unknown";
#endif
}

inline std::string MachineKernel() {
#if defined(__unix__) || defined(__APPLE__)
    struct utsname info {};
    if (uname(&info) == 0) {
        return std::string(info.sysname) + " " + info.release;
    }
#endif
    return "unknown";
}

// The CPU model is the one field that most changes between reference
// machines, so it is read from the OS rather than guessed.
inline std::string MachineCpu() {
#if defined(__linux__)
    std::ifstream cpuinfo("/proc/cpuinfo");
    std::string line;
    while (std::getline(cpuinfo, line)) {
        constexpr std::string_view key = "model name";
        if (line.compare(0, key.size(), key) == 0) {
            const auto colon = line.find(':');
            if (colon != std::string::npos) {
                std::string model = line.substr(colon + 1);
                const auto first = model.find_first_not_of(" \t");
                const auto last = model.find_last_not_of(" \t");
                return first == std::string::npos ? "unknown"
                                                  : model.substr(first, last - first + 1);
            }
        }
    }
    return "unknown";
#else
    return "unknown";
#endif
}

inline double Percentile(std::vector<double> values, double p) {
    std::sort(values.begin(), values.end());
    const std::size_t index = std::min(
        values.size() - 1, static_cast<std::size_t>(p * static_cast<double>(values.size())));
    return values[index];
}

struct Breakdown {
    std::vector<double> interval, cpu, gpu, pairedCpu;
    std::size_t rendererFrames = 0;
    std::uint64_t maxResultLag = 0;
};

// Timestamp results arrive asynchronously and can repeat. Count each new
// renderer result once and pair it with CPU time from the frame measured,
// never the frame retrieving it. Unavailable queries are explicitly missing.
inline Breakdown Aggregate(const std::vector<Observation> &samples) {
    Breakdown result;
    std::map<std::uint64_t, double> pendingCpu;
    std::uint64_t lastRenderer = 0, lastGpu = 0;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const Observation &sample = samples[i];
        if (!std::isfinite(sample.cpu) || sample.cpu < 0 || !std::isfinite(sample.interval) ||
            sample.interval < 0 || !std::isfinite(sample.gpu)) {
            throw std::runtime_error("non-finite or invalid frame measurement");
        }
        const bool newRenderer = sample.rendererFrame > lastRenderer;
        if (sample.rendererFrame < lastRenderer) {
            throw std::runtime_error("renderer frame sequence reset during capture");
        }
        if (newRenderer) {
            lastRenderer = sample.rendererFrame;
        }
        if (i > 0) {
            result.cpu.push_back(sample.cpu);
            result.interval.push_back(sample.interval);
            if (newRenderer) {
                ++result.rendererFrames;
                pendingCpu.emplace(sample.rendererFrame, sample.cpu);
            }
        }
        if (sample.gpu >= 0 && (sample.gpuFrame == 0 || sample.gpuFrame >= sample.rendererFrame)) {
            throw std::runtime_error("GPU result does not refer to a prior renderer frame");
        }
        if (sample.gpu >= 0 && sample.gpuFrame > lastGpu) {
            lastGpu = sample.gpuFrame;
            const auto paired = pendingCpu.find(sample.gpuFrame);
            if (paired != pendingCpu.end()) {
                result.gpu.push_back(sample.gpu);
                result.pairedCpu.push_back(paired->second);
                result.maxResultLag =
                    std::max(result.maxResultLag, sample.rendererFrame - sample.gpuFrame);
            }
            pendingCpu.erase(pendingCpu.begin(), pendingCpu.upper_bound(sample.gpuFrame));
        }
    }
    return result;
}

inline void SizeJson(std::ostream &out, const Size &size) {
    out << "{\"width\": " << size.width << ", \"height\": " << size.height << "}";
}

inline void PercentilesJson(std::ostream &out, const std::vector<double> &values) {
    if (values.empty()) {
        out << "null";
        return;
    }
    out << "{\"p50\": " << Percentile(values, 0.5) << ", \"p95\": " << Percentile(values, 0.95)
        << ", \"p99\": " << Percentile(values, 0.99) << ", \"max\": " << Percentile(values, 1.0)
        << "}";
}

struct Capture {
    bool vsync = true;
    double frameLimiterFps = 0.0;
    Size requested;
    std::string renderer = "unavailable";
    bool victory = false;
    std::string hash;

    void Add(const Observation &observation) { m_Samples.push_back(observation); }

    std::string ToJson() const {
        if (m_Samples.size() < 2 || !std::isfinite(frameLimiterFps) || frameLimiterFps < 0 ||
            requested.width == 0 || requested.height == 0) {
            throw std::runtime_error("insufficient or invalid frame report data");
        }
        const Breakdown data = Aggregate(m_Samples);
        const Size first = m_Samples.front().framebuffer, last = m_Samples.back().framebuffer;
        Size minimum = first, maximum = first;
        for (const Observation &sample : m_Samples) {
            minimum.width = std::min(minimum.width, sample.framebuffer.width);
            minimum.height = std::min(minimum.height, sample.framebuffer.height);
            maximum.width = std::max(maximum.width, sample.framebuffer.width);
            maximum.height = std::max(maximum.height, sample.framebuffer.height);
        }
        constexpr double budget = 16.6;
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << std::setprecision(17) << std::boolalpha;
        out << "{\n  \"schema\": \"gameengine.scene3d_frame_time_report.v1\",\n"
            << "  \"sample\": \"Scene3D\",\n  \"gate_item\": \"B7\",\n"
            << "  \"generated_utc\": \"" << UtcTimestamp() << "\",\n"
            << "  \"frames\": " << data.interval.size() << ",\n"
            << "  \"rendered_frames\": " << m_Samples.size() << ",\n"
            << "  \"frame_interval_ms\": ";
        PercentilesJson(out, data.interval);
        out << ",\n  \"frame_cpu_ms\": ";
        PercentilesJson(out, data.cpu);
        out << ",\n  \"renderer_gpu_ms\": ";
        PercentilesJson(out, data.gpu);
        out << ",\n  \"paired_frame_cpu_ms\": ";
        PercentilesJson(out, data.pairedCpu);
        out << ",\n  \"renderer_frames\": " << data.rendererFrames
            << ",\n  \"gpu_samples\": " << data.gpu.size()
            << ",\n  \"gpu_missing_frames\": " << data.rendererFrames - data.gpu.size()
            << ",\n  \"max_gpu_result_lag_frames\": " << data.maxResultLag
            << ",\n  \"budget_ms\": " << budget
            << ",\n  \"budget_met_at_p99\": " << (Percentile(data.interval, 0.99) <= budget)
            << ",\n  \"vsync\": " << vsync << ",\n  \"frame_limiter_fps\": " << frameLimiterFps
            << ",\n  \"requested_size\": ";
        SizeJson(out, requested);
        out << ",\n  \"framebuffer_size\": ";
        SizeJson(out, last);
        out << ",\n  \"framebuffer_size_first\": ";
        SizeJson(out, first);
        out << ",\n  \"framebuffer_size_min\": ";
        SizeJson(out, minimum);
        out << ",\n  \"framebuffer_size_max\": ";
        SizeJson(out, maximum);
        out << ",\n  \"resolution_matches_request\": " << (last == requested)
            << ",\n  \"resized_during_run\": " << !(minimum == maximum) << ",\n  \"renderer\": \""
            << Escape(renderer) << "\",\n"
            << "  \"machine\": {\"os\": \"" << Escape(MachineOs()) << "\", \"kernel\": \""
            << Escape(MachineKernel()) << "\", \"arch\": \"" << Escape(MachineArch())
            << "\", \"cpu\": \"" << Escape(MachineCpu()) << "\"},\n"
            << "  \"outcome\": {\"victory\": " << victory << ", \"hash\": \"" << Escape(hash)
            << "\"},\n"
            << "  \"reference_machine_named\": false,\n  \"b7_status\": \"not passed\",\n"
            << "  \"note\": \"Local capture only; CPU is application work before present, GPU "
               "is Renderer3D passes (not UI/present). The GPU subset is paired by renderer frame "
               "index; missing timestamps are not zero-valued samples. B7 requires the owner-named "
               "reference machine and a full 1920x1080 run.\"\n}\n";
        return out.str();
    }

  private:
    std::vector<Observation> m_Samples;
};

} // namespace Lantern::Performance
