// SaveGame.cpp
// P12: canonical save encoding, checksums, atomic writes, and checkpoints.
#include "Engine/Gameplay/SaveGame.hpp"

#include "AtomicFileDetail.hpp"
#include "Engine/Assets/JsonAsset.hpp"
#include "Engine/Core/Log.hpp"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <iomanip>
#include <locale>
#include <sstream>
#include <system_error>
#include <utility>

#if defined(_WIN32)
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace Engine::Gameplay {
namespace {

constexpr const char *kFormatName = "GameEngine.Save";

bool ValidKey(std::string_view key) noexcept {
    if (key.empty() || key.size() > 128) {
        return false;
    }
    for (const char character : key) {
        if (static_cast<unsigned char>(character) < 0x20u || character == 0x7f) {
            return false;
        }
    }
    return true;
}

std::string EncodeNumber(double value) {
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << std::setprecision(17) << value;
    return stream.str();
}

const char *TypeName(SaveData::Type type) noexcept {
    switch (type) {
    case SaveData::Type::Int:
        return "int";
    case SaveData::Type::Number:
        return "number";
    case SaveData::Type::Bool:
        return "bool";
    case SaveData::Type::String:
        return "string";
    }
    return "?";
}

bool ParseType(std::string_view name, SaveData::Type &out) noexcept {
    for (SaveData::Type type : {SaveData::Type::Int, SaveData::Type::Number, SaveData::Type::Bool,
                                SaveData::Type::String}) {
        if (name == TypeName(type)) {
            out = type;
            return true;
        }
    }
    return false;
}

std::string JsonEscape(std::string_view text) {
    std::string result;
    result.reserve(text.size() + 2);
    for (const char character : text) {
        switch (character) {
        case '"':
            result += "\\\"";
            break;
        case '\\':
            result += "\\\\";
            break;
        case '\n':
            result += "\\n";
            break;
        case '\r':
            result += "\\r";
            break;
        case '\t':
            result += "\\t";
            break;
        default:
            if (static_cast<unsigned char>(character) < 0x20u) {
                const char *digits = "0123456789abcdef";
                result += "\\u00";
                result += digits[(static_cast<unsigned char>(character) >> 4) & 0x0Fu];
                result += digits[static_cast<unsigned char>(character) & 0x0Fu];
            } else {
                result += character;
            }
            break;
        }
    }
    return result;
}

std::uint64_t Checksum(const SaveData &data) noexcept {
    std::uint64_t hash = 14695981039346656037ull;
    const auto mix = [&hash](std::string_view bytes) {
        for (const char character : bytes) {
            hash ^= static_cast<unsigned char>(character);
            hash *= 1099511628211ull;
        }
    };
    for (const auto &entry : data.GetFields()) {
        mix(entry.first);
        mix("\x1f");
        mix(TypeName(entry.second.type));
        mix("\x1f");
        mix(entry.second.text);
        mix("\x1e");
    }
    return hash;
}

std::string Hex64(std::uint64_t value) {
    char buffer[17];
    std::snprintf(buffer, sizeof(buffer), "%016llx", static_cast<unsigned long long>(value));
    return buffer;
}

std::filesystem::path WithSuffix(const std::filesystem::path &path, const char *suffix) {
    std::filesystem::path result = path;
    result += suffix;
    return result;
}

bool SyncFile(std::FILE *file) noexcept {
    if (std::fflush(file) != 0) {
        return false;
    }
#if defined(_WIN32)
    return _commit(_fileno(file)) == 0;
#else
    return ::fsync(::fileno(file)) == 0;
#endif
}

// ENG-P0-002: directory sync errors are reported, not ignored. On Windows the
// rename itself is the durability boundary (no directory handle to flush).
bool SyncDirectory(const std::filesystem::path &directory, std::string &error) noexcept {
#if !defined(_WIN32)
    const std::string native = directory.empty() ? std::string(".") : directory.string();
    const int descriptor = ::open(native.c_str(), O_RDONLY);
    if (descriptor < 0) {
        error = "could not open directory " + native + " to sync it";
        return false;
    }
    const bool synced = ::fsync(descriptor) == 0;
    (void)::close(descriptor);
    if (!synced) {
        error = "could not sync directory " + native;
        return false;
    }
#else
    (void)directory;
    (void)error;
#endif
    return true;
}

// Asks the test seam whether to fail at `stage`. Production never installs it.
bool Injected(GameplayDetail::AtomicWriteStage stage, bool &simulateCrash) noexcept {
    simulateCrash = false;
    return GameplayDetail::atomicWriteFailureHook != nullptr &&
           GameplayDetail::atomicWriteFailureHook(stage, simulateCrash);
}

void RemoveQuietly(const std::filesystem::path &path) noexcept {
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}

// Creates/truncates `target`, writes every byte, flushes and syncs it, then
// reads it back and compares. Removes the partial file on any failure.
bool WriteSyncedFile(const std::filesystem::path &target, std::string_view bytes,
                     std::string &error) {
    bool simulateCrash = false;
    const bool shortWrite =
        Injected(GameplayDetail::AtomicWriteStage::TempShortWrite, simulateCrash);
#if defined(_WIN32)
    std::FILE *file = _wfopen(target.c_str(), L"wb");
#else
    std::FILE *file = std::fopen(target.c_str(), "wb");
#endif
    if (file == nullptr) {
        error = "could not open " + target.u8string() + " for writing";
        return false;
    }
    // A disk-full injection writes half of the data, like a real ENOSPC would.
    const std::size_t count = shortWrite ? bytes.size() / 2 : bytes.size();
    const bool written =
        (count == 0 || std::fwrite(bytes.data(), 1, count, file) == count) && !shortWrite;
    const bool synced = written && SyncFile(file);
    const bool closed = std::fclose(file) == 0;
    if (!written || !synced || !closed) {
        if (!simulateCrash) {
            RemoveQuietly(target);
        }
        error = shortWrite ? "could not write " + target.u8string() + ": no space left (injected)"
                           : "could not write " + target.u8string();
        return false;
    }
    // Read back exactly the bytes written (bounded by their own size, so the
    // check works for any size the caller may write and rejects a longer file).
    std::string check;
    std::string readError;
    if (!ReadFile(target, check, readError, bytes.size()) || check != bytes) {
        RemoveQuietly(target);
        error = "verification of " + target.u8string() + " failed after writing";
        return false;
    }
    return true;
}

// What to do with an existing primary before it is replaced.
enum class PrimaryPolicy {
    Rotate, // the primary is a good generation: keep it as the new backup
    Keep,   // the primary is not a good generation: leave the existing backup alone
    Refuse  // the primary must not be replaced at all (e.g. written by a newer version)
};

struct AtomicWriteOptions {
    // Validates the bytes about to be committed (already read back from disk).
    bool (*verify)(std::string_view bytes, std::string &error) = nullptr;
    // Classifies the current primary's bytes. Null rotates any readable primary.
    PrimaryPolicy (*classify)(std::string_view bytes, std::string &reason) = nullptr;
};

// ENG-P0-002 transactional replace:
//   1. read and classify the current primary (refuse before touching disk);
//   2. write <path>.tmp, sync, read back and verify it;
//   3. when the primary is a good generation, stage it in <path>.bak.tmp, sync,
//      and rename it over <path>.bak, so the backup only ever changes to a
//      complete, validated generation;
//   4. rename <path>.tmp over <path> and sync the directory.
// A failure or crash after any step leaves the previous primary or backup
// readable; an unvalidated primary never replaces the backup.
bool ReplaceFile(const std::filesystem::path &path, std::string_view bytes,
                 const AtomicWriteOptions &options, std::string &error) {
    error.clear();
    if (path.empty() || !path.has_filename()) {
        error = "save path has no file name";
        return false;
    }
    std::error_code code;
    const std::filesystem::path directory = path.parent_path();
    if (!directory.empty()) {
        std::filesystem::create_directories(directory, code);
        if (code) {
            error = "could not create " + directory.u8string() + ": " + code.message();
            return false;
        }
    }

    PrimaryPolicy policy = PrimaryPolicy::Keep;
    std::string primaryBytes;
    if (std::filesystem::exists(path, code)) {
        std::string readError;
        if (ReadFile(path, primaryBytes, readError)) {
            std::string reason;
            policy = options.classify != nullptr ? options.classify(primaryBytes, reason)
                                                 : PrimaryPolicy::Rotate;
            if (policy == PrimaryPolicy::Refuse) {
                error = "refusing to replace " + path.u8string() + ": " + reason;
                return false;
            }
            if (policy == PrimaryPolicy::Keep) {
                Log::Warning("[save] ", path.u8string(), " is not a valid generation (", reason,
                             "); the existing backup is kept");
            }
        } else {
            Log::Warning("[save] could not read ", path.u8string(), " (", readError,
                         "); the existing backup is kept");
        }
    }

    const std::filesystem::path temp = WithSuffix(path, ".tmp");
    if (!WriteSyncedFile(temp, bytes, error)) {
        return false;
    }
    if (options.verify != nullptr && !options.verify(bytes, error)) {
        RemoveQuietly(temp);
        return false;
    }
    bool simulateCrash = false;
    const auto fail = [&](const char *message,
                          std::initializer_list<std::filesystem::path> staged) {
        if (!simulateCrash) {
            for (const auto &file : staged) {
                RemoveQuietly(file);
            }
        }
        error = message;
        return false;
    };
    if (Injected(GameplayDetail::AtomicWriteStage::TempWritten, simulateCrash)) {
        return fail("injected write failure before rename", {temp});
    }

    if (policy == PrimaryPolicy::Rotate) {
        const std::filesystem::path backup = WithSuffix(path, ".bak");
        const std::filesystem::path stagedBackup = WithSuffix(path, ".bak.tmp");
        std::string backupError;
        if (!WriteSyncedFile(stagedBackup, primaryBytes, backupError)) {
            // The primary is still intact; a stale backup only reduces recovery.
            Log::Warning("[save] could not stage a backup of ", path.u8string(), ": ", backupError);
        } else {
            if (Injected(GameplayDetail::AtomicWriteStage::BackupStaged, simulateCrash)) {
                return fail("injected write failure before rename", {temp, stagedBackup});
            }
            std::filesystem::rename(stagedBackup, backup, code);
            if (code) {
                Log::Warning("[save] could not commit the backup of ", path.u8string(), ": ",
                             code.message());
                RemoveQuietly(stagedBackup);
                code.clear();
            } else if (!SyncDirectory(directory, backupError)) {
                Log::Warning("[save] ", backupError, " after committing the backup");
            }
        }
    }
    if (Injected(GameplayDetail::AtomicWriteStage::BackupWritten, simulateCrash)) {
        return fail("injected write failure before rename", {temp});
    }

    std::filesystem::rename(temp, path, code);
    if (code) {
        error = "could not replace " + path.u8string() + ": " + code.message();
        RemoveQuietly(temp);
        return false;
    }
    if (Injected(GameplayDetail::AtomicWriteStage::DirectorySync, simulateCrash)) {
        error = path.u8string() + " was replaced but the directory sync failed (injected); "
                                  "the new data may not survive a power loss";
        return false;
    }
    std::string syncError;
    if (!SyncDirectory(directory, syncError)) {
        error = path.u8string() + " was replaced but " + syncError +
                "; the new data may not survive a power loss";
        return false;
    }
    return true;
}

} // namespace

// ---------------------------------------------------------------------------
// SaveData
// ---------------------------------------------------------------------------

bool SaveData::SetField(std::string_view key, Type type, std::string text) {
    if (!ValidKey(key)) {
        return false;
    }
    auto found = m_Fields.find(key);
    if (found != m_Fields.end()) {
        found->second = {type, std::move(text)};
    } else {
        m_Fields.emplace(std::string(key), Field{type, std::move(text)});
    }
    return true;
}

bool SaveData::SetInt(std::string_view key, std::int64_t value) {
    return SetField(key, Type::Int, std::to_string(value));
}

bool SaveData::SetNumber(std::string_view key, double value) {
    if (!std::isfinite(value)) {
        return false;
    }
    return SetField(key, Type::Number, EncodeNumber(value));
}

bool SaveData::SetBool(std::string_view key, bool value) {
    return SetField(key, Type::Bool, value ? "true" : "false");
}

bool SaveData::SetString(std::string_view key, std::string value) {
    return SetField(key, Type::String, std::move(value));
}

bool SaveData::Remove(std::string_view key) {
    auto found = m_Fields.find(key);
    if (found == m_Fields.end()) {
        return false;
    }
    m_Fields.erase(found);
    return true;
}

bool SaveData::Has(std::string_view key) const noexcept {
    return m_Fields.find(key) != m_Fields.end();
}

bool SaveData::Has(std::string_view key, Type type) const noexcept {
    const auto found = m_Fields.find(key);
    return found != m_Fields.end() && found->second.type == type;
}

std::int64_t SaveData::GetInt(std::string_view key, std::int64_t fallback) const {
    const auto found = m_Fields.find(key);
    if (found == m_Fields.end() || found->second.type != Type::Int) {
        return fallback;
    }
    std::int64_t value = 0;
    const std::string &text = found->second.text;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc() ? value : fallback;
}

double SaveData::GetNumber(std::string_view key, double fallback) const {
    const auto found = m_Fields.find(key);
    if (found == m_Fields.end() || found->second.type != Type::Number) {
        return fallback;
    }
    std::istringstream stream(found->second.text);
    stream.imbue(std::locale::classic());
    double value = fallback;
    stream >> value;
    return stream.fail() ? fallback : value;
}

bool SaveData::GetBool(std::string_view key, bool fallback) const {
    const auto found = m_Fields.find(key);
    if (found == m_Fields.end() || found->second.type != Type::Bool) {
        return fallback;
    }
    return found->second.text == "true";
}

std::string SaveData::GetString(std::string_view key, std::string fallback) const {
    const auto found = m_Fields.find(key);
    if (found == m_Fields.end() || found->second.type != Type::String) {
        return fallback;
    }
    return found->second.text;
}

const char *ToString(SaveStatus status) noexcept {
    switch (status) {
    case SaveStatus::Ok:
        return "ok";
    case SaveStatus::NotFound:
        return "not found";
    case SaveStatus::Corrupt:
        return "corrupt";
    case SaveStatus::VersionTooNew:
        return "version too new";
    case SaveStatus::IoError:
        return "I/O error";
    }
    return "?";
}

// ---------------------------------------------------------------------------
// SaveFile
// ---------------------------------------------------------------------------

std::string SaveFile::Serialize(const SaveData &data) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "{\n  \"format\": \"" << kFormatName << "\",\n  \"version\": " << kFormatVersion
        << ",\n  \"checksum\": \"" << Hex64(Checksum(data)) << "\",\n  \"fields\": [";
    bool first = true;
    for (const auto &entry : data.GetFields()) {
        out << (first ? "\n" : ",\n") << "    { \"key\": \"" << JsonEscape(entry.first)
            << "\", \"type\": \"" << TypeName(entry.second.type) << "\", \"value\": ";
        switch (entry.second.type) {
        case SaveData::Type::Int:
        case SaveData::Type::String:
            out << '"' << JsonEscape(entry.second.text) << '"';
            break;
        case SaveData::Type::Number:
        case SaveData::Type::Bool:
            out << entry.second.text;
            break;
        }
        out << " }";
        first = false;
    }
    out << (first ? "]" : "\n  ]") << "\n}\n";
    return out.str();
}

SaveStatus SaveFile::Parse(std::string_view text, SaveData &out, std::string &error) {
    out.Clear();
    error.clear();
    Assets::JsonAsset document;
    std::string parseError;
    if (!document.Parse(text, parseError)) {
        error = "save is not valid JSON: " + parseError;
        return SaveStatus::Corrupt;
    }
    if (document.GetString("format") != kFormatName) {
        error = "save has an unknown format";
        return SaveStatus::Corrupt;
    }
    const double version = document.GetNumber("version", -1.0);
    if (document.GetKind("version") != Assets::JsonAsset::Kind::Number || !(version >= 1.0) ||
        std::floor(version) != version) {
        error = "save has a missing or invalid version";
        return SaveStatus::Corrupt;
    }
    if (version > static_cast<double>(kFormatVersion)) {
        error = "save version " + EncodeNumber(version) + " is newer than supported version " +
                std::to_string(kFormatVersion);
        return SaveStatus::VersionTooNew;
    }

    // ENG-P0-003: kinds are checked, never inferred from fallbacks.
    if (!document.IsArray("fields")) {
        error = "save fields are malformed";
        return SaveStatus::Corrupt;
    }
    if (document.GetKind("checksum") != Assets::JsonAsset::Kind::String) {
        error = "save has no checksum";
        return SaveStatus::Corrupt;
    }
    SaveData parsed;
    const std::size_t count = document.GetArraySize("fields");
    for (std::size_t i = 0; i < count; ++i) {
        const std::string base = "fields." + std::to_string(i);
        SaveData::Type type = SaveData::Type::Int;
        if (!document.IsObject(base) ||
            document.GetKind(base + ".key") != Assets::JsonAsset::Kind::String ||
            !ValidKey(document.GetString(base + ".key")) ||
            !ParseType(document.GetString(base + ".type"), type)) {
            error = "save field " + std::to_string(i) + " has an invalid key or type";
            return SaveStatus::Corrupt;
        }
        const std::string key = document.GetString(base + ".key");
        if (parsed.Has(key)) {
            error = "save field '" + key + "' appears twice";
            return SaveStatus::Corrupt;
        }
        const std::string valuePath = base + ".value";
        const Assets::JsonAsset::Kind kind = document.GetKind(valuePath);
        bool ok = false;
        switch (type) {
        case SaveData::Type::Int: {
            const std::string encoded = document.GetString(valuePath);
            std::int64_t value = 0;
            const auto result =
                std::from_chars(encoded.data(), encoded.data() + encoded.size(), value);
            ok = kind == Assets::JsonAsset::Kind::String && result.ec == std::errc() &&
                 result.ptr == encoded.data() + encoded.size() &&
                 std::to_string(value) == encoded && parsed.SetInt(key, value);
            break;
        }
        case SaveData::Type::Number: {
            const double value = document.GetNumber(valuePath);
            ok = kind == Assets::JsonAsset::Kind::Number && std::isfinite(value) &&
                 parsed.SetNumber(key, value);
            break;
        }
        case SaveData::Type::Bool:
            ok = kind == Assets::JsonAsset::Kind::Bool &&
                 parsed.SetBool(key, document.GetBool(valuePath));
            break;
        case SaveData::Type::String:
            ok = kind == Assets::JsonAsset::Kind::String &&
                 parsed.SetString(key, document.GetString(valuePath));
            break;
        }
        if (!ok) {
            error = "save field '" + key + "' has a value of the wrong type";
            return SaveStatus::Corrupt;
        }
    }
    const std::string checksum = document.GetString("checksum");
    if (checksum != Hex64(Checksum(parsed))) {
        error = "save checksum mismatch (file is truncated or modified)";
        return SaveStatus::Corrupt;
    }
    out = std::move(parsed);
    return SaveStatus::Ok;
}

bool SaveFile::Write(const std::filesystem::path &path, const SaveData &data, std::string &error) {
    const std::string serialized = Serialize(data);
    if (serialized.size() > kMaxFileBytes) {
        error = "save data exceeds " + std::to_string(kMaxFileBytes) + " bytes";
        return false;
    }
    // ENG-P0-002: only a primary that parses as a supported save may become the
    // backup; a corrupt primary leaves the (possibly only good) backup alone,
    // and a primary written by a newer version is never replaced.
    AtomicWriteOptions options;
    options.verify = [](std::string_view bytes, std::string &verifyError) {
        SaveData check;
        if (Parse(bytes, check, verifyError) != SaveStatus::Ok) {
            verifyError = "the written save does not parse back: " + verifyError;
            return false;
        }
        return true;
    };
    options.classify = [](std::string_view bytes, std::string &reason) {
        SaveData existing;
        switch (Parse(bytes, existing, reason)) {
        case SaveStatus::Ok:
            return PrimaryPolicy::Rotate;
        case SaveStatus::VersionTooNew:
            return PrimaryPolicy::Refuse;
        case SaveStatus::NotFound:
        case SaveStatus::Corrupt:
        case SaveStatus::IoError:
            break;
        }
        return PrimaryPolicy::Keep;
    };
    return ReplaceFile(path, serialized, options, error);
}

SaveReadResult SaveFile::Read(const std::filesystem::path &path, SaveData &out) {
    out.Clear();
    SaveReadResult result;
    const auto tryRead = [&out](const std::filesystem::path &candidate, SaveReadResult &attempt) {
        std::error_code exists;
        if (!std::filesystem::exists(candidate, exists)) {
            attempt.status = SaveStatus::NotFound;
            attempt.error = "no save at " + candidate.u8string();
            return false;
        }
        std::string text;
        if (!ReadFile(candidate, text, attempt.error, kMaxFileBytes)) {
            attempt.status = SaveStatus::IoError;
            return false;
        }
        attempt.status = Parse(text, out, attempt.error);
        return attempt.status == SaveStatus::Ok;
    };

    if (tryRead(path, result)) {
        return result;
    }
    if (result.status == SaveStatus::VersionTooNew) {
        // A newer game wrote this; never fall back to older data silently.
        return result;
    }
    SaveReadResult backup;
    if (tryRead(WithSuffix(path, ".bak"), backup)) {
        Log::Warning("[save] ", path.u8string(), " is ", ToString(result.status),
                     "; recovered from backup");
        backup.fromBackup = true;
        backup.error = result.error;
        return backup;
    }
    out.Clear();
    return result;
}

bool SaveFile::Delete(const std::filesystem::path &path, std::string &error) {
    error.clear();
    bool ok = true;
    for (const char *suffix : {"", ".bak", ".tmp", ".bak.tmp"}) {
        std::error_code code;
        std::filesystem::remove(WithSuffix(path, suffix), code);
        if (code) {
            error =
                "could not remove " + WithSuffix(path, suffix).u8string() + ": " + code.message();
            ok = false;
        }
    }
    return ok;
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------

bool ReadFile(const std::filesystem::path &path, std::string &out, std::string &error,
              std::uintmax_t maxBytes) {
    out.clear();
    std::error_code code;
    const std::uintmax_t size = std::filesystem::file_size(path, code);
    if (!code && size > maxBytes) {
        error = path.u8string() + " is larger than " + std::to_string(maxBytes) + " bytes";
        return false;
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "could not open " + path.u8string();
        return false;
    }
    // Read in bounded chunks so a file that grows while it is read (or whose
    // size could not be queried) still cannot exceed the limit.
    std::string buffer;
    char chunk[64 * 1024];
    while (input) {
        input.read(chunk, sizeof(chunk));
        const auto count = static_cast<std::size_t>(input.gcount());
        if (count > maxBytes - buffer.size()) {
            error = path.u8string() + " is larger than " + std::to_string(maxBytes) + " bytes";
            return false;
        }
        buffer.append(chunk, count);
    }
    if (input.bad()) {
        error = "could not read " + path.u8string();
        return false;
    }
    out = std::move(buffer);
    return true;
}

bool WriteFileAtomic(const std::filesystem::path &path, std::string_view bytes,
                     std::string &error) {
    // Generic callers (bindings, recordings) have no format validator: any
    // readable primary is staged as the backup, never copied in place.
    return ReplaceFile(path, bytes, AtomicWriteOptions{}, error);
}

std::filesystem::path DefaultSaveDirectory(std::string_view application) {
    std::string name;
    for (const char character : application) {
        const bool ok = (character >= 'a' && character <= 'z') ||
                        (character >= 'A' && character <= 'Z') ||
                        (character >= '0' && character <= '9') || character == ' ' ||
                        character == '_' || character == '.' || character == '-';
        name += ok ? character : '_';
    }
    if (name.empty() || name == "." || name == "..") {
        name = "GameEngine";
    }
#if defined(_WIN32)
    // P01-T01: read the wide variable. The narrow copy is in the ANSI code page,
    // which replaces characters outside it (for example in a non-ASCII user
    // name) with '?', so the save directory could not be created.
    const wchar_t *appData = _wgetenv(L"APPDATA");
    if (appData != nullptr && appData[0] != L'\0') {
        return std::filesystem::path(appData) / name;
    }
#else
    const auto environment = [](const char *variable) -> std::filesystem::path {
        const char *value = std::getenv(variable);
        return value != nullptr && value[0] != '\0' ? std::filesystem::path(value)
                                                    : std::filesystem::path();
    };
#if defined(__APPLE__)
    const std::filesystem::path home = environment("HOME");
    if (!home.empty()) {
        return home / "Library" / "Application Support" / name;
    }
#else
    const std::filesystem::path dataHome = environment("XDG_DATA_HOME");
    if (!dataHome.empty() && dataHome.is_absolute()) {
        return dataHome / name;
    }
    const std::filesystem::path home = environment("HOME");
    if (!home.empty()) {
        return home / ".local" / "share" / name;
    }
#endif
#endif
    std::error_code code;
    const std::filesystem::path working = std::filesystem::current_path(code);
    return (code ? std::filesystem::path(".") : working) / (name + "-data");
}

// ---------------------------------------------------------------------------
// CheckpointTracker
// ---------------------------------------------------------------------------

void CheckpointTracker::Reset(Vec2 spawn) noexcept {
    m_Id.clear();
    m_Respawn = spawn;
}

bool CheckpointTracker::Activate(std::string_view id, Vec2 respawn) {
    if (id.empty() || !std::isfinite(respawn.x) || !std::isfinite(respawn.y) || m_Id == id) {
        return false;
    }
    m_Id = std::string(id);
    m_Respawn = respawn;
    return true;
}

void CheckpointTracker::Store(SaveData &data, std::string_view prefix) const {
    const std::string base(prefix);
    data.SetString(base + ".id", m_Id);
    data.SetNumber(base + ".x", static_cast<double>(m_Respawn.x));
    data.SetNumber(base + ".y", static_cast<double>(m_Respawn.y));
}

bool CheckpointTracker::Restore(const SaveData &data, std::string_view prefix) {
    const std::string base(prefix);
    if (!data.Has(base + ".id", SaveData::Type::String) ||
        !data.Has(base + ".x", SaveData::Type::Number) ||
        !data.Has(base + ".y", SaveData::Type::Number)) {
        return false;
    }
    const double x = data.GetNumber(base + ".x");
    const double y = data.GetNumber(base + ".y");
    if (!std::isfinite(x) || !std::isfinite(y) || std::fabs(x) > 1.0e7 || std::fabs(y) > 1.0e7) {
        return false;
    }
    m_Id = data.GetString(base + ".id");
    m_Respawn = {static_cast<float>(x), static_cast<float>(y)};
    return true;
}

} // namespace Engine::Gameplay
