#include "captures.hpp"

#include <algorithm>
#include <cctype>

bool llog::Captures::add(const std::string &keyword, std::optional<std::string> value) {
    auto it = std::find_if(m_captures.begin(), m_captures.end(), [&](const Capture &c) { return c.keyword == keyword; });
    if (it != m_captures.end())
        return false;
    m_captures.push_back({keyword, std::move(value)});
    return true;
}

std::optional<std::string> llog::Captures::remove(const std::string &keyword_or_index) {
    auto it = std::find_if(m_captures.begin(), m_captures.end(), [&](const Capture &c) { return c.keyword == keyword_or_index; });

    if (it == m_captures.end() && !keyword_or_index.empty() && keyword_or_index.size() < 6 &&
        std::all_of(keyword_or_index.begin(), keyword_or_index.end(), [](unsigned char c) { return std::isdigit(c); })) {
        auto idx = std::stoul(keyword_or_index);
        if (idx >= 1 && idx <= m_captures.size())
            it = m_captures.begin() + static_cast<long>(idx - 1);
    }

    if (it == m_captures.end())
        return std::nullopt;

    auto keyword = it->keyword;
    m_captures.erase(it);
    return keyword;
}

bool llog::Captures::capture(const std::string &line) {
    for (auto &c : m_captures) {
        const auto &kw = c.keyword;
        if (line.size() > kw.size() && line.compare(0, kw.size(), kw) == 0 && line[kw.size()] == ':') {
            c.value = line.substr(kw.size() + 1);
            return true;
        }
    }
    return false;
}

const std::vector<llog::Captures::Capture> & llog::Captures::list() const {
    return m_captures;
}

bool llog::Captures::empty() const {
    return m_captures.empty();
}
