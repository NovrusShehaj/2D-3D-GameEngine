// Soak RSS attribution probe: headless deterministic OpenWorld laps (no GL driver),
// printing RSS and glibc heap statistics at each lap boundary.
#include "SandboxGame.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <malloc.h>
#include <string>

namespace {
long Status(const char *key) {
    std::ifstream f("/proc/self/status");
    std::string line;
    while (std::getline(f, line))
        if (line.rfind(key, 0) == 0)
            return std::stol(line.substr(std::strlen(key))) * 1024;
    return -1;
}
void Print(const char *tag, std::uint64_t lap, const OpenWorld::SandboxTelemetry &t) {
    const struct mallinfo2 m = mallinfo2();
    std::cout << tag << " lap=" << lap << " rss=" << Status("VmRSS:")
              << " heap_in_use=" << (m.uordblks + m.hblkhd) << " heap_free=" << m.fordblks
              << " arena=" << m.arena << " mmapped=" << m.hblkhd << " bodies=" << t.bodies
              << " nav_tiles=" << t.navTiles << " resident=" << t.streaming.residentCells
              << " stream_bytes=" << t.streamBytes << " loads=" << t.streaming.loads << std::endl;
}
} // namespace

int main(int argc, char **argv) {
    OpenWorld::SandboxOptions o;
    o.archive = argv[1];
    o.deterministic = true;
    const std::uint64_t laps = argc > 2 ? std::stoull(argv[2]) : 8;
    OpenWorld::SandboxGame g(o);
    g.SetAutopilot(true);
    std::uint64_t last = 0;
    Print("start", 0, g.GetTelemetry());
    while (g.GetTelemetry().laps < laps) {
        g.Step({});
        const auto &t = g.GetTelemetry();
        if (t.laps != last) {
            last = t.laps;
            Print("lap", last, t);
            malloc_trim(0);
            Print("trimmed", last, t);
        }
    }
    std::cout << "shutdown clean=" << g.Shutdown() << std::endl;
}
