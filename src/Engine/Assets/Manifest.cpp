#include "Engine/Assets/Manifest.hpp"
#include "JsonParser.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <functional>
#include <map>
#include <set>

namespace Engine::Assets {
namespace {
using Detail::JsonDocument;
using Detail::JsonKind;
using Detail::JsonNode;

bool Fail(std::string &error, const char *message) {
    error = message;
    return false;
}

bool Read(const std::filesystem::path &path, std::size_t limit, std::string &bytes) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec) || ec)
        return false;
    std::ifstream file(path, std::ios::binary);
    std::array<char, 8192> buffer{};
    bytes.clear();
    while (file) {
        file.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        auto size = static_cast<std::size_t>(file.gcount());
        if (size > limit - bytes.size())
            return false;
        bytes.append(buffer.data(), size);
    }
    return file.eof() && !file.bad();
}

constexpr std::array<std::uint32_t, 64> K{
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
std::uint32_t Rot(std::uint32_t x, unsigned n) { return (x >> n) | (x << (32u - n)); }
// FIPS 180-4 SHA-256 over a bounded byte string.
std::string Hash(std::string bytes) {
    const std::uint64_t bits = static_cast<std::uint64_t>(bytes.size()) * 8u;
    bytes.push_back(static_cast<char>(0x80));
    while (bytes.size() % 64 != 56)
        bytes.push_back(0);
    for (int i = 7; i >= 0; --i)
        bytes.push_back(static_cast<char>((bits >> (static_cast<unsigned>(i) * 8u)) & 255u));
    std::array<std::uint32_t, 8> h{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                   0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    for (std::size_t offset = 0; offset < bytes.size(); offset += 64) {
        std::array<std::uint32_t, 64> w{};
        for (std::size_t i = 0; i < 16; ++i)
            for (std::size_t j = 0; j < 4; ++j)
                w[i] = (w[i] << 8u) | static_cast<unsigned char>(bytes[offset + 4 * i + j]);
        for (std::size_t i = 16; i < 64; ++i) {
            auto x = w[i - 15], y = w[i - 2];
            w[i] = w[i - 16] + (Rot(x, 7) ^ Rot(x, 18) ^ (x >> 3u)) + w[i - 7] +
                   (Rot(y, 17) ^ Rot(y, 19) ^ (y >> 10u));
        }
        auto a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (std::size_t i = 0; i < 64; ++i) {
            auto t1 =
                hh + (Rot(e, 6) ^ Rot(e, 11) ^ Rot(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
            auto t2 = (Rot(a, 2) ^ Rot(a, 13) ^ Rot(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        std::array<std::uint32_t, 8> v{a, b, c, d, e, f, g, hh};
        for (std::size_t i = 0; i < 8; ++i)
            h[i] += v[i];
    }
    std::string out;
    for (auto x : h)
        for (int i = 7; i >= 0; --i)
            out.push_back("0123456789abcdef"[(x >> (static_cast<unsigned>(i) * 4u)) & 15u]);
    return out;
}
bool Portable(std::string_view s, bool path) {
    if (s.empty() || s.size() > 512)
        return false;
    for (char c : s)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '_' || c == '-' || c == '.' || (path && c == '/')))
            return false;
    std::size_t begin = 0;
    while (begin <= s.size()) {
        auto end = s.find('/', begin);
        auto part = s.substr(begin, end == s.npos ? s.size() - begin : end - begin);
        if (part.empty() || part == "." || part == ".." || part.back() == '.')
            return false;
        std::string stem(part.substr(0, part.find('.')));
        for (char &c : stem)
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char>(c + ('a' - 'A'));
        if (path &&
            (stem == "con" || stem == "prn" || stem == "aux" || stem == "nul" ||
             (stem.size() == 4 && (stem.substr(0, 3) == "com" || stem.substr(0, 3) == "lpt") &&
              stem[3] >= '1' && stem[3] <= '9')))
            return false;
        if (end == s.npos)
            break;
        begin = end + 1;
    }
    return true;
}
std::string Fold(std::string s) {
    for (char &c : s)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c + ('a' - 'A'));
    return s;
}
const JsonNode *Member(const JsonDocument &doc, const JsonNode &node, const char *key,
                       JsonKind kind) {
    const auto it = node.members.find(key);
    if (it == node.members.end())
        return nullptr;
    const auto &value = doc.nodes[it->second];
    return value.kind == kind ? &value : nullptr;
}
} // namespace

const ManifestEntry *Manifest::Find(std::string_view id) const noexcept {
    auto it = std::lower_bound(
        entries_.begin(), entries_.end(), id,
        [](const ManifestEntry &entry, std::string_view value) { return entry.id < value; });
    return it != entries_.end() && it->id == id ? &*it : nullptr;
}
bool Manifest::ReadEntry(std::string_view id, std::filesystem::path &resolved, std::string &bytes,
                         std::string &error, std::size_t maxBytes) const {
    resolved.clear();
    error.clear();
    auto entry = Find(id);
    if (!entry)
        return Fail(error, "unknown asset ID");
    std::error_code ec;
    // Reject aliases, including symlinked directory components. This also
    // guarantees unambiguous cache paths on all supported platforms.
    auto component = root_;
    for (const auto &part : std::filesystem::path(entry->path)) {
        component /= part;
        const auto status = std::filesystem::symlink_status(component, ec);
        if (ec || std::filesystem::is_symlink(status))
            return Fail(error, "asset path missing or aliased");
    }
    auto candidate = std::filesystem::canonical(root_ / entry->path, ec);
    if (ec)
        return Fail(error, "asset missing");
    auto r = root_.begin(), c = candidate.begin();
    for (; r != root_.end(); ++r, ++c)
        if (c == candidate.end() || *r != *c)
            return Fail(error, "asset outside product root");
    if (!Read(candidate, std::min(maxBytes, std::size_t{64u * 1024u * 1024u}), bytes))
        return Fail(error, "asset unreadable or exceeds size limit");
    if (Hash(bytes) != entry->sha256)
        return Fail(error, "asset checksum mismatch");
    resolved = std::move(candidate);
    return true;
}
bool Manifest::Resolve(std::string_view id, std::filesystem::path &resolved,
                       std::string &error) const {
    std::string bytes;
    return ReadEntry(id, resolved, bytes, error, 64u * 1024u * 1024u);
}
bool Manifest::ReadVerified(std::string_view id, std::vector<unsigned char> &out,
                            std::string &error, std::size_t maxBytes) const {
    out.clear();
    std::string bytes;
    std::filesystem::path resolved;
    if (!ReadEntry(id, resolved, bytes, error, maxBytes))
        return false;
    out.assign(bytes.begin(), bytes.end());
    return true;
}
bool Manifest::DependencyOrder(std::vector<std::string> &order, std::string &error) const {
    order.clear();
    error.clear();
    std::map<std::string, unsigned> state;
    std::vector<std::string> next;
    std::function<bool(const ManifestEntry &, unsigned)> visit = [&](const ManifestEntry &entry,
                                                                     unsigned depth) {
        if (depth > 128)
            return Fail(error, "dependency depth exceeds limit");
        auto &s = state[entry.id];
        if (s == 1)
            return Fail(error, "dependency cycle");
        if (s == 2)
            return true;
        s = 1;
        for (const auto &dep : entry.dependencies) {
            const auto *other = Find(dep);
            if (!other)
                return Fail(error, "unknown dependency");
            if (!visit(*other, depth + 1))
                return false;
        }
        s = 2;
        next.push_back(entry.id);
        return true;
    };
    for (const auto &entry : entries_)
        if (!visit(entry, 0))
            return false;
    order = std::move(next);
    return true;
}
bool Manifest::Load(const std::filesystem::path &file, const std::filesystem::path &root,
                    Manifest &out, std::string &error) {
    error.clear();
    Manifest next;
    std::error_code ec;
    if (!root.is_absolute() || !file.is_absolute())
        return Fail(error, "absolute product root and manifest required");
    next.root_ = std::filesystem::canonical(root, ec);
    if (ec || !std::filesystem::is_directory(next.root_, ec) || ec)
        return Fail(error, "invalid product root");
    std::string bytes;
    if (!Read(file, 4u * 1024u * 1024u, bytes))
        return Fail(error, "manifest unreadable or exceeds size limit");
    JsonDocument doc;
    if (!Detail::ParseJson(bytes, doc, error))
        return false;
    const auto &top = doc.nodes.front();
    auto schema = Member(doc, top, "schema", JsonKind::String),
         assets = Member(doc, top, "assets", JsonKind::Array);
    if (top.kind != JsonKind::Object || top.members.size() != 2 || !schema ||
        schema->string != "gameengine.asset_manifest.v1" || !assets ||
        assets->elements.size() > 4096)
        return Fail(error, "invalid manifest schema");
    std::set<std::string> ids, paths;
    for (auto index : assets->elements) {
        const auto &node = doc.nodes[index];
        auto id = Member(doc, node, "id", JsonKind::String),
             path = Member(doc, node, "path", JsonKind::String),
             hash = Member(doc, node, "sha256", JsonKind::String),
             req = Member(doc, node, "required", JsonKind::Bool),
             deps = Member(doc, node, "dependencies", JsonKind::Array);
        if (node.kind != JsonKind::Object || node.members.size() != 5 || !id || !path || !hash ||
            !req || !deps || !Portable(id->string, false) || !Portable(path->string, true) ||
            hash->string.size() != 64 ||
            hash->string.find_first_not_of("0123456789abcdef") != std::string::npos ||
            !ids.insert(Fold(id->string)).second || !paths.insert(Fold(path->string)).second)
            return Fail(error, "invalid or duplicate manifest entry");
        ManifestEntry entry{id->string, path->string, hash->string, req->boolean, {}};
        for (auto dep : deps->elements) {
            if (doc.nodes[dep].kind != JsonKind::String)
                return Fail(error, "invalid dependency");
            entry.dependencies.push_back(doc.nodes[dep].string);
        }
        std::sort(entry.dependencies.begin(), entry.dependencies.end());
        if (std::adjacent_find(entry.dependencies.begin(), entry.dependencies.end()) !=
            entry.dependencies.end())
            return Fail(error, "duplicate dependency");
        next.entries_.push_back(std::move(entry));
    }
    std::sort(next.entries_.begin(), next.entries_.end(),
              [](const auto &a, const auto &b) { return a.id < b.id; });
    std::vector<std::string> order;
    if (!next.DependencyOrder(order, error))
        return false;
    for (const auto &entry : next.entries_) {
        std::filesystem::path resolved;
        auto component = next.root_;
        bool missing = false;
        for (const auto &part : std::filesystem::path(entry.path)) {
            component /= part;
            auto status = std::filesystem::symlink_status(component, ec);
            if (status.type() == std::filesystem::file_type::not_found) {
                missing = true;
                ec.clear();
                break;
            }
            if (ec || std::filesystem::is_symlink(status))
                return Fail(error, "asset path unreadable or aliased");
        }
        if (!entry.required && missing)
            continue;
        if (!next.Resolve(entry.id, resolved, error))
            return false;
    }
    out = std::move(next);
    return true;
}
} // namespace Engine::Assets
