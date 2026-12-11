#include "utils.h"

#include <cctype>
#include <iostream>
#include <sstream>

std::vector<std::string> llog::utils::splitString(const std::string &inputString, char delimiter) {
    std::vector<std::string> words;
    std::stringstream ss(inputString); // Create a stringstream from the input string
    std::string word;

    // Extract words using getline with the specified delimiter
    while (std::getline(ss, word, delimiter)) {
        words.push_back(word);
    }
    return words;
}

std::string llog::utils::trim(const std::string &s) {
    const char *ws = " \t\r\n\f\v";
    auto begin = s.find_first_not_of(ws);
    if (begin == std::string::npos)
        return {};
    auto end = s.find_last_not_of(ws);
    return s.substr(begin, end - begin + 1);
}

std::optional<size_t> llog::utils::parse_size(const std::string &s) {
    size_t pos = 0;
    while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos])))
        pos++;

    // at most 9 digits: keeps the value well clear of overflow before the multiplier
    if (pos == 0 || pos > 9)
        return std::nullopt;

    size_t value = std::stoul(s.substr(0, pos));

    std::string suffix = s.substr(pos);
    for (auto &c : suffix)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    if (suffix.empty() || suffix == "b")
        return value;
    if (suffix == "k" || suffix == "kb")
        return value * 1024;
    if (suffix == "m" || suffix == "mb")
        return value * 1024 * 1024;

    return std::nullopt;
}

std::string llog::utils::strip_ansi(const std::string &s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\x1b' && i + 1 < s.size() && s[i + 1] == '[') {
            // skip parameter/intermediate bytes up to and including the final byte (0x40-0x7e)
            i += 2;
            while (i < s.size() && !(s[i] >= 0x40 && s[i] <= 0x7e))
                i++;
            continue;
        }
        out += s[i];
    }
    return out;
}

std::string llog::utils::create_session_path(const std::string &session_hint) {
    auto hint = session_hint;
    if (hint.empty()) {
        hint = "session_XXXXXX";
        mktemp(hint.data());
    }

    hint = "/tmp/" + hint;

    return hint;
}
