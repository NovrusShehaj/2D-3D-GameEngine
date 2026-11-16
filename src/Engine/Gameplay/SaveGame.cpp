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

void SyncDirectory(const std::filesystem::path &directory) noexcept {
#if !defined(_WIN32)
    const std::string native = directory.empty() ? std::string(".") : directory.string();
    const int descriptor = ::open(native.c_str(), O_RDONLY);
    if (descriptor >= 0) {
        (void)::fsync(descriptor);
        (void)::close(descriptor);
    }
#else
    (void)directory;
#endif
}

bool InjectFailure(GameplayDetail::AtomicWriteStage stage, const std::filesystem::path &temp,
                   std::string &error) noexcept {
    if (GameplayDetail::atomicWriteFailureHook == nullptr) {
        return false;
    }
    bool simulateCrash = false;
    if (!GameplayDetail::atomicWriteFailureHook(stage, simulateCrash)) {
        return false;
    }
    if (!simulateCrash) {
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
    }
    error = "injected write failure before rename";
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
    if (!(version >= 1.0) || std::floor(version) != version) {
        error = "save has a missing or invalid version";
        return SaveStatus::Corrupt;
    }
    if (version > static_cast<double>(kFormatVersion)) {
        error = "save version " + EncodeNumber(version) + " is newer than supported version " +
                std::to_string(kFormatVersion);
        return SaveStatus::VersionTooNew;
    }

    SaveData parsed;
    const std::size_t count = document.GetArraySize("fields");
    for (std::size_t i = 0; i < count; ++i) {
        const std::string base = "fields." + std::to_string(i);
        const std::string key = document.GetString(base + ".key");
        SaveData::Type type = SaveData::Type::Int;
        if (!ValidKey(key) || !ParseType(document.GetString(base + ".type"), type)) {
            error = "save field " + std::to_string(i) + " has an invalid key or type";
            return SaveStatus::Corrupt;
        }
        if (parsed.Has(key)) {
            error = "save field '" + key + "' appears twice";
            return SaveStatus::Corrupt;
        }
        const std::string valuePath = base + ".value";
        bool ok = false;
        switch (type) {
        case SaveData::Type::Int: {
            const std::string encoded = document.GetString(valuePath, "\x01");
            std::int64_t value = 0;
            const auto result =
                std::from_chars(encoded.data(), encoded.data() + encoded.size(), value);
            ok = result.ec == std::errc() && result.ptr == encoded.data() + encoded.size() &&
                 std::to_string(value) == encoded && parsed.SetInt(key, value);
            break;
        }
        case SaveData::Type::Number: {
            const double value = document.GetNumber(valuePath, std::nan(""));
            ok = std::isfinite(value) && parsed.SetNumber(key, value);
            break;
        }
        case SaveData::Type::Bool: {
            const bool a = document.GetBool(valuePath, false);
            const bool b = document.GetBool(valuePath, true);
            ok = a == b && parsed.SetBool(key, a);
            break;
        }
        case SaveData::Type::String: {
            // Two different fallbacks agree only when the value is a real string.
            const std::string a = document.GetString(valuePath, "\x01");
            const std::string b = document.GetString(valuePath, "\x02");
            ok = a == b && parsed.SetString(key, a);
            break;
        }
        }
        if (!ok) {
            error = "save field '" + key + "' has a value of the wrong type";
            return SaveStatus::Corrupt;
        }
    }
    if (count == 0 && document.Has("fields.0")) {
        error = "save fields are malformed";
        return SaveStatus::Corrupt;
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
    return WriteFileAtomic(path, Serialize(data), error);
}

SaveReadResult SaveFile::Read(const std::filesystem::path &path, SaveData &out) {
    out.Clear();
    SaveReadResult result;
    const auto tryRead = [&out](const std::filesystem::path &candidate, SaveReadResult &attempt) {
        std::error_code exists;
        if (!std::filesystem::exists(candidate, exists)) {
            attempt.status = SaveStatus::NotFound;
            attempt.error = "no save at " + candidate.string();
            return false;
        }
        std::string text;
        if (!ReadFile(candidate, text, attempt.error)) {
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
        Log::Warning("[save] ", path.string(), " is ", ToString(result.status),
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
    for (const char *suffix : {"", ".bak", ".tmp"}) {
        std::error_code code;
        std::filesystem::remove(WithSuffix(path, suffix), code);
        if (code) {
            error = "could not remove " + WithSuffix(path, suffix).string() + ": " + code.message();
            ok = false;
        }
    }
    return ok;
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------

bool ReadFile(const std::filesystem::path &path, std::string &out, std::string &error) {
    out.clear();
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "could not open " + path.string();
        return false;
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    if (input.bad()) {
        error = "could not read " + path.string();
        return false;
    }
    out = buffer.str();
    return true;
}

bool WriteFileAtomic(const std::filesystem::path &path, std::string_view bytes,
                     std::string &error) {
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
            error = "could not create " + directory.string() + ": " + code.message();
            return false;
        }
    }

    const std::filesystem::path temp = WithSuffix(path, ".tmp");
    {
#if defined(_WIN32)
        std::FILE *file = _wfopen(temp.c_str(), L"wb");
#else
        std::FILE *file = std::fopen(temp.c_str(), "wb");
#endif
        if (file == nullptr) {
            error = "could not open " + temp.string() + " for writing";
            return false;
        }
        const bool written =
            bytes.empty() || std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
        const bool synced = written && SyncFile(file);
        const bool closed = std::fclose(file) == 0;
        if (!written || !synced || !closed) {
            std::filesystem::remove(temp, code);
            error = "could not write " + temp.string();
            return false;
        }
    }
    if (InjectFailure(GameplayDetail::AtomicWriteStage::TempWritten, temp, error)) {
        return false;
    }

    if (std::filesystem::exists(path, code)) {
        std::filesystem::copy_file(path, WithSuffix(path, ".bak"),
                                   std::filesystem::copy_options::overwrite_existing, code);
        if (code) {
            // The primary is still intact; a missing backup only reduces recovery.
            Log::Warning("[save] could not refresh backup for ", path.string(), ": ",
                         code.message());
            code.clear();
        }
    }
    if (InjectFailure(GameplayDetail::AtomicWriteStage::BackupWritten, temp, error)) {
        return false;
    }

    std::filesystem::rename(temp, path, code);
    if (code) {
        error = "could not replace " + path.string() + ": " + code.message();
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
        return false;
    }
    SyncDirectory(directory);
    return true;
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
    const auto environment = [](const char *variable) -> std::filesystem::path {
        const char *value = std::getenv(variable);
        return value != nullptr && value[0] != '\0' ? std::filesystem::path(value)
                                                    : std::filesystem::path();
    };
#if defined(_WIN32)
    const std::filesystem::path appData = environment("APPDATA");
    if (!appData.empty()) {
        return appData / name;
    }
#elif defined(__APPLE__)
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
