#include "Engine/World/WorldStreaming.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
using namespace Engine;
int main(int argc, char **argv) {
    try {
        if (argc != 5 || std::string(argv[1]) != "--terrain-grid")
            throw std::invalid_argument("AssetCooker --terrain-grid OUTPUT WIDTH HEIGHT");
        const int width = std::stoi(argv[3]), height = std::stoi(argv[4]);
        if (width < 1 || height < 1 || width > 512 || height > 512)
            throw std::invalid_argument("invalid world dimensions");
        std::vector<std::string> names;
        for (int z = 0; z < height; ++z)
            for (int x = 0; x < width; ++x)
                names.push_back(World::CellName({x, z}));
        Assets::PackedArchive::CookGenerated(
            argv[2], std::move(names), [](const std::string &name) {
                const auto slash = name.find('/'), under = name.find('_'), dot = name.find('.');
                const auto x = std::stoi(name.substr(slash + 1, under - slash - 1)),
                           z = std::stoi(name.substr(under + 1, dot - under - 1));
                World::TerrainTile t;
                t.samples = 17;
                t.spacing = 2;
                t.heights.reserve(17 * 17);
                for (int j = 0; j < 17; ++j)
                    for (int i = 0; i < 17; ++i) {
                        const double gx = double(x) * 32 + i * 2, gz = double(z) * 32 + j * 2;
                        t.heights.push_back(float(1.5 * std::sin(gx * .075) * std::cos(gz * .055) +
                                                  .4 * std::sin(gx * .19 + gz * .12)));
                    }
                std::vector<Vec3> props;
                for (int n = 0; n < 4; ++n) {
                    const float px = 6 + float(n % 2) * 16, pz = 6 + float(n / 2) * 16;
                    props.push_back({px, t.Height(px, pz), pz});
                }
                return World::CookCell(t, props);
            });
        Assets::PackedArchive archive(argv[2]);
        std::cout << "cooked cells=" << archive.GetEntries().size()
                  << " archive_bytes=" << archive.GetSize() << '\n';
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
