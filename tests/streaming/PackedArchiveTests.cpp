#include "Engine/Assets/PackedArchive.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace {
using Engine::Assets::PackedArchive;
namespace fs = std::filesystem;
void Expect(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}
template <typename F> void Reject(F action) {
    bool rejected = false;
    try {
        action();
    } catch (const std::exception &) {
        rejected = true;
    }
    Expect(rejected, "unexpected archive success");
}
std::vector<unsigned char> Bytes(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    Expect(bool(in), "test read failed");
    return {std::istreambuf_iterator<char>(in), {}};
}
void Write(const fs::path &path, const std::string &contents) {
    std::ofstream out(path, std::ios::binary);
    out << contents;
    out.close();
    Expect(bool(out), "test write failed");
}
void Test(const fs::path &root) {
    const auto output = root / "archive.pack";
    Write(root / "empty", "");
    Write(root / "a", "alpha");
    Write(root / "b", "beta");
    Write(root / "archive.pack.tmp", "unrelated file");
    PackedArchive::Cook(root, {{"z", "a"}, {"a", "b"}, {"empty", "empty"}}, output);
    PackedArchive original(output);
    original.VerifyAll();
    const auto before = Bytes(output);
    PackedArchive::Cook(root, {{"empty", "empty"}, {"a", "b"}, {"z", "a"}}, root / "other.pack");
    Expect(before == Bytes(root / "other.pack"), "noncanonical archive ordering");
    const auto sentinel = Bytes(root / "archive.pack.tmp");
    Expect(std::string(sentinel.begin(), sentinel.end()) == "unrelated file",
           "cook touched unrelated temporary file");

    std::vector<std::string> visited;
    PackedArchive::CookGenerated(root / "ordered.pack", {"z", "a"}, [&](const std::string &name) {
        visited.push_back(name);
        return std::vector<unsigned char>{static_cast<unsigned char>(name[0])};
    });
    Expect(visited == std::vector<std::string>{"z", "a", "a", "z"},
           "first pass dependency order or canonical publication order changed");

    // Fail after writing an earlier entry in the second pass, not just in
    // preliminary validation. The pre-existing output remains unchanged.
    unsigned calls = 0;
    Reject([&] {
        PackedArchive::CookGenerated(output, {"b", "a"}, [&](const std::string &name) {
            ++calls;
            if (calls == 4)
                return std::vector<unsigned char>{42, 43};
            return std::vector<unsigned char>{static_cast<unsigned char>(name[0])};
        });
    });
    Expect(calls == 4 && before == Bytes(output), "nondeterministic cook replaced output");
    calls = 0;
    Reject([&] {
        PackedArchive::CookGenerated(output, {"b", "a"}, [&](const std::string &name) {
            if (++calls == 4)
                throw std::runtime_error("simulated generator error");
            return std::vector<unsigned char>{static_cast<unsigned char>(name[0])};
        });
    });
    Expect(calls == 4 && before == Bytes(output), "failed generator damaged prior archive");
    original.VerifyAll();
    for (const auto &entry : fs::directory_iterator(root))
        Expect(entry.path().filename().u8string().find(".gepack-cook-") != 0,
               "failed cook left a staging directory");

    PackedArchive::CookGenerated(
        output, {"a"}, [](const std::string &) { return std::vector<unsigned char>{1, 2, 3}; });
    PackedArchive replacement(output);
    replacement.VerifyAll();
    Expect(replacement.Read("a") == std::vector<unsigned char>{1, 2, 3},
           "replacement contents mismatch");
    std::cout << "archive ordering, replacement, rollback, staging and verification passed\n";
}
} // namespace
int main() {
    const auto root = fs::temp_directory_path() /
                      ("engine-packed-archive-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        Expect(fs::create_directory(root), "test directory unavailable");
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    try {
        Test(root);
        fs::remove_all(root);
        return 0;
    } catch (const std::exception &error) {
        std::error_code ignored;
        fs::remove_all(root, ignored);
        std::cerr << error.what() << '\n';
        return 1;
    }
}
