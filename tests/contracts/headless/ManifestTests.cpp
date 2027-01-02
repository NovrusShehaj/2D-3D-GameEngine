#include "Engine/Assets/Manifest.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
using Engine::Assets::Manifest;
namespace fs = std::filesystem;
void Check(bool value) {
    if (!value)
        throw std::runtime_error("manifest assertion failed");
}
void Write(const fs::path &path, const std::string &bytes) {
    std::ofstream file(path, std::ios::binary);
    file << bytes;
    Check(static_cast<bool>(file));
}
std::string
Entry(std::string id, std::string path, std::string deps = "[]", bool required = true,
      std::string hash = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") {
    return "{\"id\":\"" + id + "\",\"path\":\"" + path + "\",\"sha256\":\"" + hash +
           "\",\"required\":" + (required ? "true" : "false") + ",\"dependencies\":" + deps + "}";
}
int main() {
    auto root = fs::temp_directory_path() /
                ("manifest-contract-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code ec;
            fs::remove_all(path, ec);
        }
    } cleanup{root};
    Write(root / "one.txt", "abc");
    Write(root / "two.txt", "abc");
    auto file = root / "manifest.json";
    Manifest m;
    std::string error;
    auto load = [&](const std::string &entries) {
        Write(file, "{\"schema\":\"gameengine.asset_manifest.v1\",\"assets\":[" + entries + "]}");
        return Manifest::Load(file, root, m, error);
    };
    Check(load(Entry("b", "two.txt", "[\"a\"]") + "," + Entry("a", "one.txt")));
    std::vector<std::string> order;
    Check(m.DependencyOrder(order, error) && order == std::vector<std::string>({"a", "b"}));
    fs::path path;
    Check(m.Resolve("a", path, error) && path == fs::canonical(root / "one.txt"));
    std::vector<unsigned char> data;
    Check(m.ReadVerified("a", data, error) && data.size() == 3);
    Check(!m.ReadVerified("a", data, error, 2) && data.empty());
    Check(!load(Entry("a", "one.txt") + "," + Entry("A", "two.txt")));
    Check(!load(Entry("a", "one.txt") + "," + Entry("b", "ONE.TXT")));
    Check(!load(Entry("a", "../one.txt")));
    Check(!load(Entry("a", "missing.txt")));
    Check(!load(Entry("a", "one.txt", "[\"a\"]")));
    Check(!load(Entry("a", "one.txt", "[\"nope\"]")));
    Check(m.Entries().size() == 2);
    Write(root / "one.txt", "changed");
    Check(!m.Resolve("a", path, error) && path.empty());
    Check(!load(Entry("a", "one.txt")));
    Check(load(Entry("a", "missing.txt", "[]", false)));
    Check(!m.Resolve("a", path, error));
    Write(root / "empty.txt", "");
    Check(load(Entry("empty", "empty.txt", "[]", true,
                     "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855")));
    Write(root / "long.txt", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq");
    Check(load(Entry("long", "long.txt", "[]", true,
                     "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1")));
    Check(!Manifest::Load(file, ".", m, error));
    std::cout << "manifest contracts passed\n";
}
