// SaveGame.hpp
//
// P12: versioned save files with corruption detection and atomic writes, plus
// a checkpoint tracker that stores itself in a save.
//
// File format (JSON, format "GameEngine.Save", version 1):
//   { "format": "GameEngine.Save", "version": 1, "checksum": "<16 hex>",
//     "fields": [ { "key": "level", "type": "int", "value": "2" }, ... ] }
// Fields are written in key order. Types are int (64-bit, stored as a decimal
// string so it round-trips exactly), number (finite double), bool, and string.
// The checksum is FNV-1a 64 over the canonical field encoding, so truncation,
// edits, or bit rot are reported as Corrupt instead of loading wrong data.
//
// Atomic write (WriteFileAtomic / SaveFile::Write), ENG-P0-002:
//   1. read the current <path>, if any. SaveFile::Write parses it: a valid save
//      may become the backup, a corrupt one may not, and one written by a newer
//      version is never replaced (Write fails before anything is written);
//   2. write <path>.tmp, fsync it, read it back and verify it (a save must
//      parse back to the same data);
//   3. when the current <path> is a good generation, write it to <path>.bak.tmp,
//      fsync, and rename that over <path>.bak, so <path>.bak only ever changes
//      to a complete, validated generation;
//   4. rename <path>.tmp over <path> (atomic on POSIX; replace-existing on
//      Windows), then fsync the directory where supported.
// A failure or crash at any step leaves at least one readable generation: the
// previous <path>, the existing <path>.bak, or the new data. Sync failures are
// reported: when the final directory sync fails, Write returns false even
// though <path> already holds the new bytes, because durability is unknown.
// Read() ignores stale .tmp/.bak.tmp files and falls back to <path>.bak when
// <path> is missing or corrupt, reporting that it did so.
//
// Versioning: Read rejects files whose format version is newer than
// SaveFile::kFormatVersion (VersionTooNew) and Write never replaces them (it
// fails with an error instead, leaving every file untouched). Game data
// schemas are the caller's: store a schema number in a field and migrate after
// loading.
//
// Main-thread only. Paths are used as given; nothing is resolved against the
// asset root (saves are user data, not assets).
#pragma once

#include "Engine/Math/Vec2.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace Engine::Gameplay {

class SaveData {
  public:
    enum class Type { Int, Number, Bool, String };

    // Keys are 1-128 characters without control characters. Invalid keys or a
    // non-finite number are rejected (returns false, data unchanged).
    bool SetInt(std::string_view key, std::int64_t value);
    bool SetNumber(std::string_view key, double value);
    bool SetBool(std::string_view key, bool value);
    bool SetString(std::string_view key, std::string value);
    bool Remove(std::string_view key);
    void Clear() noexcept { m_Fields.clear(); }

    bool Has(std::string_view key) const noexcept;
    bool Has(std::string_view key, Type type) const noexcept;
    // Returns fallback when absent or of a different type.
    std::int64_t GetInt(std::string_view key, std::int64_t fallback = 0) const;
    double GetNumber(std::string_view key, double fallback = 0.0) const;
    bool GetBool(std::string_view key, bool fallback = false) const;
    std::string GetString(std::string_view key, std::string fallback = {}) const;

    std::size_t GetSize() const noexcept { return m_Fields.size(); }
    friend bool operator==(const SaveData &a, const SaveData &b) noexcept {
        return a.m_Fields == b.m_Fields;
    }
    friend bool operator!=(const SaveData &a, const SaveData &b) noexcept { return !(a == b); }

    struct Field {
        Type type = Type::Int;
        std::string text; // canonical encoding of the value
        friend bool operator==(const Field &a, const Field &b) noexcept {
            return a.type == b.type && a.text == b.text;
        }
    };
    const std::map<std::string, Field, std::less<>> &GetFields() const noexcept { return m_Fields; }

  private:
    friend class SaveFile;
    bool SetField(std::string_view key, Type type, std::string text);
    std::map<std::string, Field, std::less<>> m_Fields;
};

enum class SaveStatus { Ok, NotFound, Corrupt, VersionTooNew, IoError };

const char *ToString(SaveStatus status) noexcept;

struct SaveReadResult {
    SaveStatus status = SaveStatus::NotFound;
    bool fromBackup = false; // the primary file was missing/corrupt
    std::string error;
    bool Ok() const noexcept { return status == SaveStatus::Ok; }
};

class SaveFile {
  public:
    static constexpr std::uint32_t kFormatVersion = 1;
    // Largest save file Read/Write will handle (ENG-P0-005).
    static constexpr std::uintmax_t kMaxFileBytes = 8u * 1024u * 1024u;

    static std::string Serialize(const SaveData &data);
    // Ok, Corrupt (malformed/checksum/type errors), or VersionTooNew.
    static SaveStatus Parse(std::string_view text, SaveData &out, std::string &error);

    static bool Write(const std::filesystem::path &path, const SaveData &data, std::string &error);
    // On failure `out` is cleared.
    static SaveReadResult Read(const std::filesystem::path &path, SaveData &out);
    // Removes <path>, <path>.bak, <path>.tmp and <path>.bak.tmp. Returns false on
    // I/O error.
    static bool Delete(const std::filesystem::path &path, std::string &error);
};

// Writes bytes through the temp-file/fsync/backup/rename sequence described
// above. Creates the parent directory when needed.
bool WriteFileAtomic(const std::filesystem::path &path, std::string_view bytes, std::string &error);
// ENG-P0-005 (F08): reads are bounded. A file larger than maxBytes is rejected
// before it is buffered (and a file that grows past it while being read).
inline constexpr std::uintmax_t kMaxReadFileBytes = 64u * 1024u * 1024u;

// Reads a whole file of at most maxBytes; false with an error message when it
// cannot be read or is too large (`out` is then empty).
bool ReadFile(const std::filesystem::path &path, std::string &out, std::string &error,
              std::uintmax_t maxBytes = kMaxReadFileBytes);

// Per-user writable data directory for an application name restricted to
// [A-Za-z0-9 _.-]: $XDG_DATA_HOME/<name> or ~/.local/share/<name> on Linux,
// ~/Library/Application Support/<name> on macOS, %APPDATA%\<name> on Windows.
// Falls back to "<cwd>/<name>-data" when no home directory is known.
std::filesystem::path DefaultSaveDirectory(std::string_view application);

// Last activated checkpoint for one level.
class CheckpointTracker {
  public:
    // Starts a level: no checkpoint, respawn at the level spawn.
    void Reset(Vec2 spawn) noexcept;
    // Returns true when this activates a different checkpoint.
    bool Activate(std::string_view id, Vec2 respawn);

    bool HasCheckpoint() const noexcept { return !m_Id.empty(); }
    const std::string &GetId() const noexcept { return m_Id; }
    Vec2 GetRespawn() const noexcept { return m_Respawn; }

    // Stores/loads "<prefix>.id", "<prefix>.x", "<prefix>.y".
    void Store(SaveData &data, std::string_view prefix) const;
    // False (tracker unchanged) when the fields are missing or invalid.
    bool Restore(const SaveData &data, std::string_view prefix);

  private:
    std::string m_Id;
    Vec2 m_Respawn;
};

} // namespace Engine::Gameplay
