// ActionRecording.cpp
// P12: run-length encoded action recordings with strict parsing.
#include "Engine/Input/ActionRecording.hpp"

#include <charconv>
#include <cstdlib>
#include <iomanip>
#include <locale>
#include <sstream>
#include <system_error>

namespace Engine {
namespace {

bool ValidKey(std::string_view key) noexcept {
    if (key.empty() || key.size() > 64) {
        return false;
    }
    for (const char character : key) {
        if (character == ' ' || character == '\t' || character == '\n' || character == '\r') {
            return false;
        }
    }
    return true;
}

std::vector<std::string_view> SplitWords(std::string_view line) {
    std::vector<std::string_view> words;
    std::size_t position = 0;
    while (position < line.size()) {
        while (position < line.size() && (line[position] == ' ' || line[position] == '\t')) {
            ++position;
        }
        const std::size_t start = position;
        while (position < line.size() && line[position] != ' ' && line[position] != '\t') {
            ++position;
        }
        if (position > start) {
            words.push_back(line.substr(start, position - start));
        }
    }
    return words;
}

template <typename T> bool ParseInteger(std::string_view text, T &out, int base = 10) {
    if (text.empty()) {
        return false;
    }
    const char *begin = text.data();
    const char *end = text.data() + text.size();
    const auto result = std::from_chars(begin, end, out, base);
    return result.ec == std::errc() && result.ptr == end;
}

} // namespace

void ActionRecording::Clear() noexcept {
    m_Runs.clear();
    m_FrameCount = 0;
    m_Cursor = 0;
    m_Metadata.clear();
}

void ActionRecording::Append(const ActionFrame &frame) {
    if (!m_Runs.empty() && m_Runs.back().frame == frame) {
        ++m_Runs.back().count;
    } else {
        m_Runs.push_back({m_FrameCount, 1, frame});
    }
    ++m_FrameCount;
}

bool ActionRecording::GetFrame(std::size_t index, ActionFrame &out) const noexcept {
    out.Clear();
    if (index >= m_FrameCount || m_Runs.empty()) {
        return false;
    }
    if (m_Cursor >= m_Runs.size()) {
        m_Cursor = 0;
    }
    const Run &cached = m_Runs[m_Cursor];
    if (index >= cached.start && index < cached.start + cached.count) {
        out = cached.frame;
        return true;
    }
    if (m_Cursor + 1 < m_Runs.size()) {
        const Run &next = m_Runs[m_Cursor + 1];
        if (index >= next.start && index < next.start + next.count) {
            m_Cursor = m_Cursor + 1;
            out = next.frame;
            return true;
        }
    }
    std::size_t low = 0;
    std::size_t high = m_Runs.size();
    while (low + 1 < high) {
        const std::size_t middle = (low + high) / 2;
        if (m_Runs[middle].start <= index) {
            low = middle;
        } else {
            high = middle;
        }
    }
    m_Cursor = low;
    out = m_Runs[low].frame;
    return true;
}

bool ActionRecording::SetMetadata(std::string key, std::string value) {
    if (!ValidKey(key) || value.find('\n') != std::string::npos ||
        value.find('\r') != std::string::npos) {
        return false;
    }
    for (auto &entry : m_Metadata) {
        if (entry.first == key) {
            entry.second = std::move(value);
            return true;
        }
    }
    m_Metadata.emplace_back(std::move(key), std::move(value));
    return true;
}

std::string ActionRecording::GetMetadata(std::string_view key, std::string fallback) const {
    for (const auto &entry : m_Metadata) {
        if (entry.first == key) {
            return entry.second;
        }
    }
    return fallback;
}

std::string ActionRecording::Serialize() const {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "GameEngine.ActionRecording " << kFormatVersion << '\n';
    for (const auto &entry : m_Metadata) {
        out << "meta " << entry.first << ' ' << entry.second << '\n';
    }
    out << "frames " << m_FrameCount << '\n';
    for (const Run &run : m_Runs) {
        out << run.count << std::hex << ' ' << run.frame.GetDownBits() << ' '
            << run.frame.GetPressedBits() << ' ' << run.frame.GetReleasedBits() << std::dec;
        for (std::size_t id = 0; id < ActionFrame::kMaxActions; ++id) {
            const int value = run.frame.GetRawValue(static_cast<ActionId>(id));
            if (value != 0) {
                out << ' ' << id << ':' << value;
            }
        }
        out << '\n';
    }
    out << "end\n";
    return out.str();
}

bool ActionRecording::Deserialize(std::string_view text, std::string &error) {
    error.clear();
    ActionRecording parsed;
    std::size_t declaredFrames = 0;
    bool haveFrames = false;
    bool ended = false;
    std::size_t lineNumber = 0;
    std::size_t position = 0;

    const auto fail = [&](const std::string &message) {
        error = "recording line " + std::to_string(lineNumber) + ": " + message;
        return false;
    };

    while (position < text.size()) {
        std::size_t newline = text.find('\n', position);
        if (newline == std::string_view::npos) {
            newline = text.size();
        }
        std::string_view line = text.substr(position, newline - position);
        position = newline + 1;
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        if (ended) {
            if (!line.empty()) {
                return fail("data after 'end'");
            }
            continue;
        }
        if (lineNumber == 1) {
            const auto words = SplitWords(line);
            std::uint32_t version = 0;
            if (words.size() != 2 || words[0] != "GameEngine.ActionRecording" ||
                !ParseInteger(words[1], version) || version == 0) {
                return fail("missing 'GameEngine.ActionRecording <version>' header");
            }
            if (version > kFormatVersion) {
                return fail("version " + std::to_string(version) +
                            " is newer than supported version " + std::to_string(kFormatVersion));
            }
            continue;
        }
        if (line.empty()) {
            continue;
        }
        if (!haveFrames) {
            if (line.rfind("meta ", 0) == 0) {
                const std::string_view rest = line.substr(5);
                const std::size_t space = rest.find(' ');
                const std::string_view key = rest.substr(0, space);
                const std::string_view value =
                    space == std::string_view::npos ? std::string_view() : rest.substr(space + 1);
                if (!parsed.SetMetadata(std::string(key), std::string(value))) {
                    return fail("invalid metadata entry");
                }
                continue;
            }
            const auto words = SplitWords(line);
            if (words.size() != 2 || words[0] != "frames" ||
                !ParseInteger(words[1], declaredFrames)) {
                return fail("expected 'frames <total>'");
            }
            haveFrames = true;
            continue;
        }
        if (line == "end") {
            ended = true;
            continue;
        }
        const auto words = SplitWords(line);
        if (words.size() < 4) {
            return fail("frame run needs '<repeat> <down> <pressed> <released>'");
        }
        std::size_t repeat = 0;
        std::uint32_t down = 0;
        std::uint32_t pressed = 0;
        std::uint32_t released = 0;
        if (!ParseInteger(words[0], repeat) || repeat == 0 || !ParseInteger(words[1], down, 16) ||
            !ParseInteger(words[2], pressed, 16) || !ParseInteger(words[3], released, 16)) {
            return fail("invalid frame run fields");
        }
        ActionFrame frame;
        frame.SetBits(down, pressed, released);
        for (std::size_t i = 4; i < words.size(); ++i) {
            const std::string_view entry = words[i];
            const std::size_t colon = entry.find(':');
            std::uint32_t id = 0;
            int value = 0;
            if (colon == std::string_view::npos || !ParseInteger(entry.substr(0, colon), id) ||
                !ParseInteger(entry.substr(colon + 1), value) || id >= ActionFrame::kMaxActions ||
                value < -127 || value > 127 || value == 0) {
                return fail("invalid action value '" + std::string(entry) + "'");
            }
            frame.SetRawValue(id, static_cast<std::int8_t>(value));
        }
        if (repeat > declaredFrames - std::min(declaredFrames, parsed.m_FrameCount)) {
            return fail("runs exceed the declared frame total");
        }
        if (!parsed.m_Runs.empty() && parsed.m_Runs.back().frame == frame) {
            parsed.m_Runs.back().count += repeat;
        } else {
            parsed.m_Runs.push_back({parsed.m_FrameCount, repeat, frame});
        }
        parsed.m_FrameCount += repeat;
    }

    if (lineNumber == 0) {
        return fail("empty recording");
    }
    if (!haveFrames) {
        return fail("missing 'frames' line");
    }
    if (!ended) {
        return fail("missing 'end' line (truncated recording)");
    }
    if (parsed.m_FrameCount != declaredFrames) {
        return fail("runs total " + std::to_string(parsed.m_FrameCount) + " frames, declared " +
                    std::to_string(declaredFrames));
    }
    *this = std::move(parsed);
    return true;
}

} // namespace Engine
