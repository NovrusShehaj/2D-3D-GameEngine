// ActionRecording.hpp
//
// P12: record and replay ActionFrame sequences (one frame per fixed tick) for
// deterministic playthrough tests, attract/demo modes, and bug reports.
//
// Format (text, line-oriented, version 1):
//   GameEngine.ActionRecording 1
//   meta <key> <value to end of line>        (zero or more)
//   frames <total>
//   <repeat> <down hex> <pressed hex> <released hex> [<action>:<raw value> ...]
//   end
// Identical consecutive frames are run-length encoded. Raw values are the
// quantized ActionFrame values (-127..127); only nonzero values are written.
//
// Contract:
//  * Deserialize is transactional: malformed text, a newer version, a frame
//    total that does not match the runs, or trailing data leaves the recording
//    unchanged and reports the line.
//  * Metadata keys are 1-64 characters without whitespace; values are one line.
//  * GetFrame is O(log runs); sequential playback is O(1) amortized.
#pragma once

#include "ActionMap.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Engine {

class ActionRecording {
  public:
    static constexpr std::uint32_t kFormatVersion = 1;

    void Clear() noexcept;
    void Append(const ActionFrame &frame);
    std::size_t GetFrameCount() const noexcept { return m_FrameCount; }
    std::size_t GetRunCount() const noexcept { return m_Runs.size(); }
    // False (and `out` cleared) when index >= GetFrameCount().
    bool GetFrame(std::size_t index, ActionFrame &out) const noexcept;

    // Rejects invalid keys or values containing a newline.
    bool SetMetadata(std::string key, std::string value);
    std::string GetMetadata(std::string_view key, std::string fallback = {}) const;
    const std::vector<std::pair<std::string, std::string>> &GetAllMetadata() const noexcept {
        return m_Metadata;
    }

    std::string Serialize() const;
    bool Deserialize(std::string_view text, std::string &error);

  private:
    struct Run {
        std::size_t start = 0;
        std::size_t count = 0;
        ActionFrame frame;
    };

    std::vector<Run> m_Runs;
    std::size_t m_FrameCount = 0;
    mutable std::size_t m_Cursor = 0;
    std::vector<std::pair<std::string, std::string>> m_Metadata;
};

} // namespace Engine
