#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace llog::utils {
    std::vector<std::string> splitString(const std::string& inputString, char delimiter);
    std::string trim(const std::string& s);
    // parses a byte size: plain bytes, or with a k/K/kb or m/M/mb suffix (1024-based)
    std::optional<size_t> parse_size(const std::string& s);
    // removes ANSI CSI escape sequences (colors, cursor movement)
    std::string strip_ansi(const std::string& s);
    std::string create_session_path(const std::string& session_hint);
}

