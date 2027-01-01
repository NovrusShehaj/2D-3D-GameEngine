#include "Engine/Assets/PackedArchive.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>
#include <string_view>
namespace Engine::Assets {
namespace {
constexpr std::size_t MaxIndex = 64u * 1024u * 1024u, MaxEntry = 64u * 1024u * 1024u;
constexpr std::size_t MaxEntries = 1000000;
void Need(bool b, const char *s) {
    if (!b)
        throw std::runtime_error(s);
}
bool ValidUtf8(std::string_view s) {
    for (std::size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i++]);
        if (c < 0x80)
            continue;
        std::size_t extra = 0;
        std::uint32_t cp = 0;
        if ((c & 0xE0) == 0xC0) {
            extra = 1;
            cp = c & 0x1F;
            if (cp < 2)
                return false;
        } else if ((c & 0xF0) == 0xE0) {
            extra = 2;
            cp = c & 0x0F;
        } else if ((c & 0xF8) == 0xF0) {
            extra = 3;
            cp = c & 0x07;
            if (cp > 4)
                return false;
        } else {
            return false;
        }
        if (i + extra > s.size())
            return false;
        for (std::size_t k = 0; k < extra; ++k) {
            const auto next = static_cast<unsigned char>(s[i++]);
            if ((next & 0xC0) != 0x80)
                return false;
            cp = (cp << 6) | (next & 0x3F);
        }
        if ((extra == 2 && cp < 0x800) || (extra == 3 && (cp < 0x10000 || cp > 0x10FFFF)) ||
            (cp >= 0xD800 && cp <= 0xDFFF))
            return false;
    }
    return true;
}
bool Name(const std::string &s) {
    if (s.empty() || s.size() > 1024 || s.find('\0') != s.npos || s.find('\\') != s.npos ||
        s.find(':') != s.npos || !ValidUtf8(s))
        return false;
    std::filesystem::path p;
    try {
        p = std::filesystem::u8path(s);
    } catch (const std::system_error &) {
        return false;
    }
    if (p.is_absolute() || p.has_root_name() || p.has_root_directory() || p.filename().empty())
        return false;
    for (const auto &part : p)
        if (part == ".." || part == "." || part.empty())
            return false;
    return p.generic_u8string() == s;
}
std::uint64_t Hash(const std::vector<unsigned char> &v) {
    std::uint64_t h = 14695981039346656037ull;
    for (auto b : v) {
        h ^= b;
        h *= 1099511628211ull;
    }
    return h;
}
void Put(std::ostream &o, std::uint64_t v, unsigned n) {
    for (unsigned i = 0; i < n; ++i)
        o.put(static_cast<char>((v >> (i * 8)) & 255));
}
std::uint64_t Get(std::istream &in, unsigned n) {
    std::uint64_t out = 0;
    for (unsigned i = 0; i < n; ++i) {
        int b = in.get();
        Need(b >= 0, "truncated archive");
        out |= std::uint64_t(b) << (i * 8);
    }
    return out;
}
std::vector<unsigned char> ReadBytes(std::istream &in, std::size_t size) {
    std::vector<unsigned char> bytes(size);
    if (size)
        Need(bool(in.read(reinterpret_cast<char *>(bytes.data()),
                          static_cast<std::streamsize>(size))),
             "archive read failed");
    return bytes;
}
std::vector<unsigned char> ReadRange(const std::filesystem::path &path, std::uint64_t offset,
                                     std::size_t size) {
    std::ifstream in(path, std::ios::binary);
    Need(bool(in), "archive source unavailable");
    in.seekg(static_cast<std::streamoff>(offset));
    Need(bool(in), "archive seek failed");
    return ReadBytes(in, size);
}
std::vector<unsigned char> ReadSource(const std::filesystem::path &root,
                                      const std::string &source) {
    // Explicit cooker root, independent of runtime asset-root lookup and devices.
    // Resolve the path again on each pass; reject escapes and non-regular files.
    Need(Name(source), "cook path rejected");
    std::error_code error;
    const auto path = std::filesystem::canonical(root / std::filesystem::u8path(source), error);
    Need(!error, "cook source unavailable");
    const auto relative = path.lexically_relative(root);
    Need(!relative.empty() && relative != ".", "cook path rejected");
    for (const auto &part : relative)
        Need(part != "..", "cook path rejected");
    Need(std::filesystem::is_regular_file(path, error) && !error, "cook source is not a file");
    const auto size = std::filesystem::file_size(path, error);
    Need(!error && size <= MaxEntry, "cook source size limit");
    std::ifstream in(path, std::ios::binary);
    Need(bool(in), "cook source unavailable");
    auto bytes = ReadBytes(in, static_cast<std::size_t>(size));
    Need(in.peek() == std::char_traits<char>::eof() && in.eof() && !in.bad(),
         "cook source changed or read failed");
    return bytes;
}
// Reserve a unique staging directory on the destination filesystem. Old
// .tmp files and concurrent cooks cannot collide; never remove the destination.
class Stage {
  public:
    explicit Stage(const std::filesystem::path &output) {
        Need(!output.empty() && output.has_filename(), "invalid archive destination");
        static std::atomic<unsigned long long> sequence{0};
        auto parent = output.parent_path();
        if (parent.empty())
            parent = ".";
        for (int i = 0; i < 64; ++i) {
            auto candidate =
                parent /
                (".gepack-cook-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" +
                 std::to_string(sequence.fetch_add(1, std::memory_order_relaxed)));
            auto candidateFile = candidate / "archive.pack";
            std::error_code error;
            if (std::filesystem::create_directory(candidate, error)) {
                directory = std::move(candidate);
                file = std::move(candidateFile);
                return;
            }
            if (error && error != std::errc::file_exists)
                throw std::system_error(error, "cook staging directory");
        }
        throw std::runtime_error("could not reserve cook staging directory");
    }
    Stage(const Stage &) = delete;
    Stage &operator=(const Stage &) = delete;
    ~Stage() {
        std::error_code ignored;
        std::filesystem::remove(file, ignored);
        std::filesystem::remove(directory, ignored);
    }
    const std::filesystem::path &Path() const noexcept { return file; }

  private:
    std::filesystem::path directory, file;
};
using Provider = std::function<std::vector<unsigned char>(const std::string &)>;
void WriteArchive(const std::filesystem::path &output, std::vector<PackedEntry> entries,
                  const Provider &provider) {
    // GEPACK1 requires a lexically sorted index and contiguous payloads regardless
    // of the dependency ordering used to validate the source manifest.
    std::sort(entries.begin(), entries.end(),
              [](const auto &a, const auto &b) { return a.name < b.name; });
    std::uint64_t indexSize = 0;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto &e = entries[i];
        Need(Name(e.name) && (i == 0 || entries[i - 1].name < e.name),
             "invalid/duplicate cook name");
        indexSize += 28 + e.name.size();
        Need(indexSize <= MaxIndex && e.size <= MaxEntry, "cook index/entry limit");
    }
    std::uint64_t offset = 24 + indexSize;
    for (auto &e : entries) {
        Need(e.size <= std::uint64_t(std::numeric_limits<std::streamoff>::max()) - offset,
             "archive output size limit");
        e.offset = offset;
        offset += e.size;
    }

    Stage stage(output);
    const auto &temp = stage.Path();
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    Need(bool(out), "cook output unavailable");
    out.write("GEPACK1\0", 8);
    Put(out, 1, 4);
    Put(out, entries.size(), 4);
    Put(out, indexSize, 8);
    for (const auto &e : entries) {
        Put(out, e.name.size(), 2);
        Put(out, 0, 2);
        Put(out, e.offset, 8);
        Put(out, e.size, 8);
        Put(out, e.checksum, 8);
        out.write(e.name.data(), static_cast<std::streamsize>(e.name.size()));
    }
    for (const auto &e : entries) {
        const auto bytes = provider(e.name);
        Need(bytes.size() == e.size && Hash(bytes) == e.checksum,
             "cook source changed or generator not deterministic");
        if (!bytes.empty())
            out.write(reinterpret_cast<const char *>(bytes.data()),
                      static_cast<std::streamsize>(bytes.size()));
        Need(bool(out), "cook output failed");
    }
    out.close();
    Need(bool(out), "cook output failed");
    // Read back every checksum, not just the index. Atomic rename replaces
    // the complete file or fails. Never delete an existing destination first.
    PackedArchive(temp).VerifyAll();
    std::filesystem::rename(temp, output);
}
} // namespace
struct PackedArchive::Impl {
    std::filesystem::path path;
    std::uint64_t size;
    std::vector<PackedEntry> entries;
};
PackedArchive::PackedArchive(std::filesystem::path path) {
    auto p = std::make_shared<Impl>();
    p->path = std::move(path);
    std::error_code ec;
    p->size = std::filesystem::file_size(p->path, ec);
    Need(!ec && p->size >= 24 &&
             p->size <= std::uint64_t(std::numeric_limits<std::streamoff>::max()),
         "invalid archive file size");
    std::ifstream in(p->path, std::ios::binary);
    std::array<char, 8> magic{};
    in.read(magic.data(), 8);
    Need(magic == std::array<char, 8>{'G', 'E', 'P', 'A', 'C', 'K', '1', 0},
         "invalid archive magic");
    Need(Get(in, 4) == 1, "unsupported archive version");
    const auto count = Get(in, 4), indexSize = Get(in, 8);
    Need(count <= MaxEntries && indexSize <= MaxIndex && indexSize <= p->size - 24,
         "archive index limit");
    std::uint64_t used = 0, expected = 24 + indexSize;
    for (std::uint64_t i = 0; i < count; ++i) {
        Need(used <= indexSize && indexSize - used >= 28, "truncated archive index");
        const auto len = Get(in, 2);
        Need(Get(in, 2) == 0, "archive flags unsupported");
        PackedEntry e;
        e.offset = Get(in, 8);
        e.size = Get(in, 8);
        e.checksum = Get(in, 8);
        used += 28;
        Need(len > 0 && len <= 1024 && len <= indexSize - used, "archive name limit");
        e.name.resize(static_cast<std::size_t>(len));
        in.read(e.name.data(), static_cast<std::streamsize>(len));
        used += len;
        Need(bool(in) && Name(e.name) && (p->entries.empty() || p->entries.back().name < e.name),
             "invalid/duplicate/unsorted archive name");
        Need(e.offset == expected && e.offset <= p->size && e.size <= MaxEntry &&
                 e.size <= p->size - e.offset,
             "archive range invalid");
        expected += e.size;
        p->entries.push_back(std::move(e));
    }
    Need(used == indexSize && expected == p->size, "archive index/trailing data mismatch");
    m_Impl = std::move(p);
}
const std::vector<PackedEntry> &PackedArchive::GetEntries() const { return m_Impl->entries; }
std::uint64_t PackedArchive::GetSize() const { return m_Impl->size; }
std::vector<unsigned char> PackedArchive::Read(const std::string &name,
                                               std::size_t maxBytes) const {
    const auto &v = m_Impl->entries;
    const auto i = std::lower_bound(v.begin(), v.end(), name,
                                    [](const auto &e, const auto &n) { return e.name < n; });
    if (i == v.end() || i->name != name)
        throw PackedArchiveContentError("archive entry missing");
    if (i->size > maxBytes)
        throw PackedArchiveContentError("archive entry budget");
    auto bytes = ReadRange(m_Impl->path, i->offset, static_cast<std::size_t>(i->size));
    if (Hash(bytes) != i->checksum)
        throw PackedArchiveContentError("archive checksum mismatch");
    return bytes;
}
void PackedArchive::VerifyAll() const {
    std::ifstream in(m_Impl->path, std::ios::binary);
    Need(bool(in), "archive source unavailable");
    // Entries are sorted and contiguous; one stream, one bounded entry buffer.
    const auto offset = m_Impl->entries.empty() ? 24 : m_Impl->entries.front().offset;
    in.seekg(static_cast<std::streamoff>(offset));
    Need(bool(in), "archive seek failed");
    for (const auto &e : m_Impl->entries) {
        if (Hash(ReadBytes(in, static_cast<std::size_t>(e.size))) != e.checksum)
            throw PackedArchiveContentError("archive checksum mismatch");
    }
    Need(in.peek() == std::char_traits<char>::eof() && in.eof() && !in.bad(),
         "archive trailing data/read failure");
}
void PackedArchive::Cook(const std::filesystem::path &root, std::vector<CookInput> inputs,
                         const std::filesystem::path &output) {
    Need(inputs.size() <= MaxEntries && !root.empty(), "invalid cook inputs");
    std::error_code error;
    const auto canonicalRoot = std::filesystem::canonical(root, error);
    Need(!error && std::filesystem::is_directory(canonicalRoot, error) && !error,
         "invalid cook root");
    std::map<std::string, std::string, std::less<>> sources;
    std::vector<PackedEntry> entries;
    std::uint64_t indexSize = 0;
    // Validate in the supplied order, e.g. topological manifest order, but
    // the on-disk order is canonical and independent of input ordering.
    for (auto &i : inputs) {
        Need(Name(i.name) && sources.emplace(i.name, i.source).second,
             "invalid/duplicate cook name");
        indexSize += 28 + i.name.size();
        Need(indexSize <= MaxIndex, "cook index limit");
        const auto bytes = ReadSource(canonicalRoot, i.source);
        entries.push_back({std::move(i.name), 0, bytes.size(), Hash(bytes)});
    }
    WriteArchive(output, std::move(entries), [&](const std::string &name) {
        return ReadSource(canonicalRoot, sources.at(name));
    });
}

void PackedArchive::CookGenerated(
    const std::filesystem::path &output, std::vector<std::string> names,
    const std::function<std::vector<unsigned char>(const std::string &)> &generate) {
    Need(bool(generate) && names.size() <= MaxEntries, "invalid generated archive inputs");
    std::sort(names.begin(), names.end());
    std::vector<PackedEntry> entries;
    std::uint64_t indexSize = 0;
    for (const auto &name : names) {
        Need(Name(name) && (entries.empty() || entries.back().name < name),
             "invalid generated archive name");
        indexSize += 28 + name.size();
        Need(indexSize <= MaxIndex, "generated index limit");
        const auto bytes = generate(name);
        Need(bytes.size() <= MaxEntry, "generated entry too large");
        entries.push_back({name, 0, bytes.size(), Hash(bytes)});
    }
    WriteArchive(output, std::move(entries), generate);
}
} // namespace Engine::Assets
