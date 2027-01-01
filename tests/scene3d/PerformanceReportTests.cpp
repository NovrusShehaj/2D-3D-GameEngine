#include "PerformanceReport.hpp"

#include <iostream>
#include <limits>

using Lantern::Performance::Aggregate;
using Lantern::Performance::Capture;
using Lantern::Performance::Observation;

namespace {
void Check(bool ok, const char *message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}
} // namespace

int main(int argc, char **) {
    try {
        // Frame 1 is initialization; frame 2 result arrives at 4 and repeats
        // on 5. Frame 3 is missing; frame 4 result arrives on 6.
        const std::vector<Observation> observations = {
            {100, 100, {1920, 1080}, 1, 0, -1}, {2, 12, {1920, 1080}, 2, 1, 99},
            {3, 13, {1920, 1080}, 3, 1, 99},    {4, 14, {1920, 1080}, 4, 2, 7},
            {5, 15, {1920, 1080}, 5, 2, 7},     {6, 16, {1920, 1080}, 6, 4, 11}};
        const auto result = Aggregate(observations);
        Check(result.cpu == std::vector<double>{2, 3, 4, 5, 6}, "exclude initialization CPU");
        Check(result.interval.size() == 5, "exclude initialization interval");
        Check(result.rendererFrames == 5, "renderer coverage");
        Check(result.gpu == std::vector<double>{7, 11}, "unique delayed GPU results");
        Check(result.pairedCpu == std::vector<double>{2, 4}, "CPU paired to measured frame");
        Check(result.maxResultLag == 2, "lag from actual measured frame");

        auto unavailable = observations;
        for (auto &sample : unavailable) {
            sample.gpu = -1;
            sample.gpuFrame = 0;
        }
        const auto noGpu = Aggregate(unavailable);
        Check(noGpu.gpu.empty() && noGpu.pairedCpu.empty(), "unavailable is not zero");

        auto malformed = observations;
        malformed[2].cpu = std::numeric_limits<double>::infinity();
        bool rejected = false;
        try {
            (void)Aggregate(malformed);
        } catch (const std::runtime_error &) {
            rejected = true;
        }
        Check(rejected, "nonfinite measurements must fail");
        malformed = observations;
        malformed[3].gpuFrame = malformed[3].rendererFrame;
        rejected = false;
        try {
            (void)Aggregate(malformed);
        } catch (const std::runtime_error &) {
            rejected = true;
        }
        Check(rejected, "future/current GPU results must fail");

        Capture capture;
        capture.vsync = false;
        capture.requested = {1920, 1080};
        capture.victory = true;
        capture.hash = "97471a34fb57eaac";
        capture.renderer = "fixture driver";
        for (const auto &sample : observations) {
            capture.Add(sample);
        }
        const std::string json = capture.ToJson();
        Check(json.find("\"gpu_missing_frames\": 3") != std::string::npos, "coverage report");
        Check(json.find("\"b7_status\": \"not passed\"") != std::string::npos, "gate not passed");
        if (argc > 1) {
            std::cout << json; // independent Python validation
        } else {
            std::cout << "Scene3D performance report checks passed\n";
        }
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
