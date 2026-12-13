#include "state_file.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <istream>
#include <iterator>
#include <limits>
#include <ostream>
#include <regex>

#include "log.hpp"
#include "msglog.hpp"
#include "utils.h"

// File format: a text file of space-separated records, one per line.
//
//   llog-state 2                    (version 1 files, without capture records, are read too)
//   dedup on|off|info
//   severity <name> on|off          (one per severity)
//   active <index>
//   capture <keyword> [<value>]     (zero or more, in order; the value is the pinned one, if any)
//   session <name>                  (starts a session block; the first one is main)
//   limit <bytes>
//   filterout <text>                (zero or more, in order)
//   grep <pattern>                  (optional)
//   entry <severity> <ms since epoch> <repeated> <id> <text>
//   end                             (closes the session block)
//
// Free text fields are escaped so they hold a single token: \\ \n \r \t and \s (space);
// an empty string is written as \_.

namespace {

    constexpr auto MAGIC = "llog-state";
    constexpr int VERSION = 2;
    // oldest version this build can read; version 1 has no capture records
    constexpr int MIN_VERSION = 1;

    const char *severity_names[] = {"error", "warning", "info", "verbose", "debug", "trace"};
    static_assert(std::size(severity_names) == static_cast<size_t>(llog::severity::SEVERITY_MAX));

    std::string escape(const std::string &s) {
        if (s.empty())
            return "\\_";

        std::string out;
        out.reserve(s.size());
        for (char c : s) {
            switch (c) {
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                case ' ':  out += "\\s"; break;
                default:   out += c; break;
            }
        }
        return out;
    }

    std::optional<std::string> unescape(const std::string &s) {
        if (s == "\\_")
            return std::string();

        std::string out;
        out.reserve(s.size());
        for (size_t i = 0; i < s.size(); i++) {
            if (s[i] != '\\') {
                out += s[i];
                continue;
            }
            if (++i == s.size())
                return std::nullopt;
            switch (s[i]) {
                case '\\': out += '\\'; break;
                case 'n':  out += '\n'; break;
                case 'r':  out += '\r'; break;
                case 't':  out += '\t'; break;
                case 's':  out += ' '; break;
                default:   return std::nullopt;
            }
        }
        return out;
    }

    const char *dedup_name(llog::DedupOnOff::DedupType dedup) {
        switch (dedup) {
            case llog::DedupOnOff::DedupType::ON:   return "on";
            case llog::DedupOnOff::DedupType::OFF:  return "off";
            case llog::DedupOnOff::DedupType::INFO: return "info";
        }
        return "on";
    }

    // parses a non-negative integer that fits the given maximum
    template <typename T>
    std::optional<T> parse_uint(const std::string &s, T max) {
        if (s.empty() || s.size() > 19 || !std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); }))
            return std::nullopt;
        auto value = std::stoull(s);
        if (value > static_cast<unsigned long long>(max))
            return std::nullopt;
        return static_cast<T>(value);
    }

}

void llog::write_state(std::ostream &out, DedupOnOff::DedupType dedup, const std::vector<bool> &severity_settings,
                       size_t active, const std::vector<std::unique_ptr<Session>> &sessions, const Captures &captures) {
    out << MAGIC << ' ' << VERSION << '\n';
    out << "dedup " << dedup_name(dedup) << '\n';
    for (size_t idx = 0; idx < std::size(severity_names) && idx < severity_settings.size(); idx++)
        out << "severity " << severity_names[idx] << ' ' << (severity_settings[idx] ? "on" : "off") << '\n';
    out << "active " << active << '\n';
    for (const auto &capture : captures.list()) {
        out << "capture " << escape(capture.keyword);
        if (capture.value)
            out << ' ' << escape(*capture.value);
        out << '\n';
    }

    for (const auto &session : sessions) {
        out << "session " << escape(session->name()) << '\n';
        out << "limit " << session->buffer_limit() << '\n';
        for (const auto &filter_out : session->filter_outs())
            out << "filterout " << escape(filter_out) << '\n';
        if (!session->grep_text().empty())
            out << "grep " << escape(session->grep_text()) << '\n';
        for (const auto &entry : session->buffer()) {
            const auto &msg = entry.msg;
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(msg->time().time_since_epoch()).count();
            out << "entry " << static_cast<int>(msg->sev()) << ' ' << ms << ' ' << entry.repeated << ' '
                << escape(msg->id()) << ' ' << escape(msg->msg()) << '\n';
        }
        out << "end\n";
    }
}

std::optional<llog::SavedState> llog::read_state(std::istream &in, std::string &error) {
    SavedState state;
    state.severity_settings = std::vector<bool>(static_cast<size_t>(severity::SEVERITY_MAX), true);

    std::optional<size_t> active;
    Session *current = nullptr;
    bool header = false;
    std::string line;
    size_t line_no = 0;

    auto fail = [&](const std::string &what) -> std::optional<SavedState> {
        error = "line " + std::to_string(line_no) + ": " + what;
        return std::nullopt;
    };

    while (std::getline(in, line)) {
        line_no++;
        if (line.empty())
            continue;

        auto tok = utils::splitString(line, ' ');
        const auto &key = tok[0];

        if (!header) {
            if (tok.size() != 2 || key != MAGIC)
                return fail("not an llog state file");
            auto version = parse_uint<int>(tok[1], VERSION);
            if (!version || *version < MIN_VERSION)
                return fail("unsupported state file version " + tok[1]);
            header = true;
            continue;
        }

        if (key == "dedup" && tok.size() == 2 && !current) {
            if (tok[1] == "on") state.dedup = DedupOnOff::DedupType::ON;
            else if (tok[1] == "off") state.dedup = DedupOnOff::DedupType::OFF;
            else if (tok[1] == "info") state.dedup = DedupOnOff::DedupType::INFO;
            else return fail("invalid dedup mode: " + tok[1]);

        } else if (key == "severity" && tok.size() == 3 && !current) {
            auto it = std::find(std::begin(severity_names), std::end(severity_names), tok[1]);
            if (it == std::end(severity_names))
                return fail("unknown severity: " + tok[1]);
            if (tok[2] != "on" && tok[2] != "off")
                return fail("invalid severity setting: " + tok[2]);
            state.severity_settings[it - std::begin(severity_names)] = tok[2] == "on";

        } else if (key == "active" && tok.size() == 2 && !current) {
            active = parse_uint<size_t>(tok[1], 1u << 20);
            if (!active)
                return fail("invalid active session: " + tok[1]);

        } else if (key == "capture" && (tok.size() == 2 || tok.size() == 3) && !current) {
            auto keyword = unescape(tok[1]);
            if (!keyword || keyword->empty() || keyword->find_first_of(": \t\r\n") != std::string::npos)
                return fail("invalid capture keyword");
            std::optional<std::string> value;
            if (tok.size() == 3) {
                value = unescape(tok[2]);
                if (!value)
                    return fail("invalid capture value");
            }
            if (!state.captures.add(*keyword, value))
                return fail("duplicate capture: " + *keyword);

        } else if (key == "session" && tok.size() == 2 && !current) {
            auto name = unescape(tok[1]);
            if (!name || name->empty() || name->find_first_of(" \t\r\n") != std::string::npos)
                return fail("invalid session name");
            if (std::all_of(name->begin(), name->end(), [](unsigned char c) { return std::isdigit(c); }))
                return fail("session name can't be a number: " + *name);
            for (const auto &s : state.sessions) {
                if (s->name() == *name)
                    return fail("duplicate session: " + *name);
            }
            state.sessions.push_back(std::make_unique<Session>(*name));
            current = state.sessions.back().get();

        } else if (key == "limit" && tok.size() == 2 && current) {
            auto limit = parse_uint<size_t>(tok[1], Session::MAX_BUFFER_BYTES);
            if (!limit || *limit < Session::MIN_BUFFER_BYTES)
                return fail("invalid buffer limit: " + tok[1]);
            current->set_buffer_limit(*limit);

        } else if (key == "filterout" && tok.size() == 2 && current) {
            auto text = unescape(tok[1]);
            if (!text || text->empty())
                return fail("invalid filterout");
            current->filter_outs().push_back(*text);

        } else if (key == "grep" && tok.size() == 2 && current) {
            auto pattern = unescape(tok[1]);
            if (!pattern || pattern->empty())
                return fail("invalid grep");
            try {
                current->set_grep(*pattern);
            } catch (std::exception &e) {
                return fail("invalid grep '" + *pattern + "': " + e.what());
            }

        } else if (key == "entry" && tok.size() == 6 && current) {
            auto sev = parse_uint<int>(tok[1], 0xffff);
            auto ms = parse_uint<long long>(tok[2], std::numeric_limits<long long>::max());
            auto repeated = parse_uint<int>(tok[3], std::numeric_limits<int>::max());
            auto id = unescape(tok[4]);
            auto text = unescape(tok[5]);
            if (!sev || !ms || !repeated || !id || !text)
                return fail("invalid entry");
            auto time = std::chrono::system_clock::time_point(std::chrono::milliseconds(*ms));
            current->append(GenericMessage::create(static_cast<severity>(*sev), *id, *text, time), *repeated);

        } else if (key == "end" && tok.size() == 1 && current) {
            current = nullptr;

        } else {
            return fail("unexpected record: " + key);
        }
    }

    auto fail_at_end = [&](const std::string &what) -> std::optional<SavedState> {
        error = what;
        return std::nullopt;
    };

    if (in.bad())
        return fail_at_end("read error");
    if (!header)
        return fail_at_end("not an llog state file");
    if (current)
        return fail_at_end("session '" + current->name() + "' is not closed (file truncated?)");
    if (state.sessions.empty())
        return fail_at_end("no sessions");

    state.active = active.value_or(0);
    if (state.active >= state.sessions.size())
        return fail_at_end("active session " + std::to_string(state.active) + " does not exist");

    return state;
}
