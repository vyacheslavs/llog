#pragma once

#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "session.hpp"
#include "parser/cmd_parser_dedup.hpp"

namespace llog {

    // Everything "save" writes and "restore" brings back: all sessions (name, buffer limit,
    // filterouts, grep, buffered lines with their repeat counts), the active session,
    // the dedup mode and the severity on/off settings.
    struct SavedState {
        DedupOnOff::DedupType dedup {DedupOnOff::DedupType::ON};
        std::vector<bool> severity_settings;
        size_t active {0};
        std::vector<std::unique_ptr<Session>> sessions;
    };

    void write_state(std::ostream& out, DedupOnOff::DedupType dedup, const std::vector<bool>& severity_settings,
                     size_t active, const std::vector<std::unique_ptr<Session>>& sessions);

    // parses and validates a whole state file; on failure returns nullopt and sets error
    std::optional<SavedState> read_state(std::istream& in, std::string& error);
}
