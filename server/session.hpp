#pragma once

#include <cstddef>
#include <deque>
#include <list>
#include <optional>
#include <regex>
#include <string>

#include "msglog.hpp"
#include "parser/cmd_parser_dedup.hpp"

namespace llog {

    // A named view over the incoming log stream: its own filterout/grep
    // filters plus a byte-capped memory buffer of the lines that passed them.
    class Session {
        public:
            static constexpr size_t DEFAULT_BUFFER_BYTES = 50 * 1024;
            static constexpr size_t MIN_BUFFER_BYTES = 1024;
            static constexpr size_t MAX_BUFFER_BYTES = 512 * 1024 * 1024;

            explicit Session(std::string name, size_t buffer_limit = DEFAULT_BUFFER_BYTES);

            [[nodiscard]] const std::string& name() const;

            // true if the line passes this session's filterout and grep filters
            [[nodiscard]] bool accepts(const std::string& line) const;

            // a buffered line plus how many times it was repeated right after itself
            // (recorded in dedup info mode, so a replay can show the repeat note)
            struct Entry {
                GenericMessagePtr msg;
                int repeated {0};
            };

            // buffers the message if it passes the filters; evicts oldest lines past the byte limit.
            // a line identical to the last buffered one is dropped in dedup on mode,
            // counted on that entry in dedup info mode, and stored again in dedup off mode
            void store(const GenericMessagePtr& msg, DedupOnOff::DedupType dedup);

            // appends an entry as is, bypassing filters and dedup (used when restoring saved state);
            // evicts oldest lines past the byte limit
            void append(const GenericMessagePtr& msg, int repeated);

            [[nodiscard]] const std::deque<Entry>& buffer() const;
            [[nodiscard]] size_t buffer_bytes() const;
            [[nodiscard]] size_t buffer_limit() const;
            // evicts the oldest lines right away if the buffer is now over the limit
            void set_buffer_limit(size_t limit);

            std::list<std::string>& filter_outs();
            [[nodiscard]] const std::list<std::string>& filter_outs() const;

            // throws std::regex_error on an invalid pattern, leaving the old grep in place
            void set_grep(const std::string& pattern);
            void clear_grep();
            [[nodiscard]] const std::string& grep_text() const;

        private:
            void evict();

            std::string m_name;
            size_t m_buffer_limit;
            size_t m_buffer_bytes {0};
            std::deque<Entry> m_buffer;

            std::list<std::string> m_filter_outs;
            std::optional<std::regex> m_grep;
            std::string m_grep_text;
    };
}
