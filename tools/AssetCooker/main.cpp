#include "Engine/World/WorldStreaming.hpp"
#include <cmath>
#include <iostream>
using namespace Engine;
namespace {
int Dimension(const char *value) {
    const std::string text(value);
    std::size_t consumed = 0;
    const int number = std::stoi(text, &consumed);
    if (consumed != text.size() || number < 1 || number > 512)
        throw std::invalid_argument("invalid world dimensions");
    return number;
}
void PrintArchive(const std::filesystem::path &path, const char *label, bool verify) {
    Assets::PackedArchive archive(path);
    if (verify)
        archive.VerifyAll();
    std::cout << label << archive.GetEntries().size() << " archive_bytes=" << archive.GetSize()
              << '\n';
}
} // namespace
int main(int argc, char **argv) {
    try {
        const std::string command = argc > 1 ? argv[1] : "";
        if (command == "--verify" && argc == 3) {
            PrintArchive(std::filesystem::path(argv[2]), "verified entries=", true);
            return 0;
        }
        if (command == "--files" && argc >= 6 && (argc - 4) % 2 == 0) {
            std::vector<Assets::CookInput> inputs;
            for (int i = 4; i < argc; i += 2)
                inputs.push_back({argv[i], argv[i + 1]});
            const auto output = std::filesystem::path(argv[3]);
            Assets::PackedArchive::Cook(std::filesystem::path(argv[2]), std::move(inputs), output);
            PrintArchive(output, "cooked entries=", false);
            return 0;
        }
        if (argc != 5 || command != "--terrain-grid")
            throw std::invalid_argument("AssetCooker --terrain-grid OUTPUT WIDTH HEIGHT | "
                                        "--files ROOT OUTPUT NAME SOURCE [NAME SOURCE ...] | "
                                        "--verify ARCHIVE");
        const int width = Dimension(argv[3]), height = Dimension(argv[4]);
        std::vector<std::string> names;
        for (int z = 0; z < height; ++z)
            for (int x = 0; x < width; ++x)
                names.push_back(World::CellName({x, z}));
        const auto output = std::filesystem::path(argv[2]);
        Assets::PackedArchive::CookGenerated(output, std::move(names), [](const std::string &name) {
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
        PrintArchive(output, "cooked cells=", false);
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
