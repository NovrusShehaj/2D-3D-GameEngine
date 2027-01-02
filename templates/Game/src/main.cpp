#include "game.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;

int main(int argc, char **argv) {
    try {
        // Invoke by full or relative executable path (not just a PATH alias).
        // An explicit --assets root is supported for development.
        fs::path assets;
        bool check = false;
        int frames = 0;
        for (int arg = 1; arg < argc; ++arg) {
            const std::string flag = argv[arg];
            if (flag == "--check-assets") {
                check = true;
            } else if (flag == "--assets" && arg + 1 < argc) {
                assets = fs::u8path(argv[++arg]);
            } else if (flag == "--frames" && arg + 1 < argc) {
                const std::string count = argv[++arg];
                std::size_t consumed = 0;
                frames = std::stoi(count, &consumed);
                if (consumed != count.size() || frames < 1 || frames > 100000)
                    throw std::invalid_argument("--frames must be in [1, 100000]");
            } else {
                throw std::invalid_argument(
                    "Usage: ExternalGame [--assets ROOT] [--check-assets] [--frames N]");
            }
        }
        if (assets.empty()) {
            const fs::path executable = fs::u8path(argv[0]);
            if (!executable.has_parent_path())
                throw std::runtime_error("Invoke with an executable path or supply --assets ROOT");
            assets = fs::canonical(executable).parent_path() / "assets";
        }
        const fs::path titlePath = assets / "title.txt";
        std::ifstream file(titlePath, std::ios::binary);
        std::string title;
        for (char c; file.get(c) && c != '\n';) {
            if (title.size() >= 128)
                throw std::runtime_error("Asset title.txt is too long");
            title += c;
        }
        if (!title.empty() && title.back() == '\r')
            title.pop_back();
        if (title.empty())
            throw std::runtime_error("Missing or empty required asset: " + titlePath.u8string());
        std::cout << "Assets ready: " << title << '\n';
        return check ? 0 : RunGame(title, frames);
    } catch (const std::exception &error) {
        std::cerr << "ExternalGame: " << error.what() << '\n';
        return 1;
    }
}
