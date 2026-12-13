#pragma once

#include <optional>
#include <string>
#include <vector>

namespace llog {

    // "capture add <keyword>": lines starting with "<keyword>:" are taken out of the log stream
    // (not displayed, not buffered by any session); the rest of the line after the prefix is
    // the capture's value, pinned above the prompt and replaced by each new captured line.
    class Captures {
        public:
            struct Capture {
                std::string keyword;
                // empty until the first matching line arrives
                std::optional<std::string> value;
            };

            // false if the keyword is already captured
            bool add(const std::string& keyword, std::optional<std::string> value = std::nullopt);
            // by keyword, or by 1-based index as shown in "capture list"; returns the removed keyword
            std::optional<std::string> remove(const std::string& keyword_or_index);

            // if the line starts with a captured "<keyword>:", stores the rest as its value and
            // returns true; the first matching capture (in the order they were added) wins
            bool capture(const std::string& line);

            [[nodiscard]] const std::vector<Capture>& list() const;
            [[nodiscard]] bool empty() const;

        private:
            std::vector<Capture> m_captures;
    };
}
