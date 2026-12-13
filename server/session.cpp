#include "session.hpp"

llog::Session::Session(std::string name, size_t buffer_limit)
    : m_name(std::move(name)), m_buffer_limit(buffer_limit) {
}

const std::string & llog::Session::name() const {
    return m_name;
}

bool llog::Session::accepts(const std::string &line) const {
    for (const auto &filter_out : m_filter_outs) {
        if (line.find(filter_out) != std::string::npos)
            return false;
    }

    if (m_grep.has_value() && !std::regex_search(line, m_grep.value()))
        return false;

    return true;
}

void llog::Session::store(const GenericMessagePtr &msg, DedupOnOff::DedupType dedup) {
    if (!accepts(msg->msg()))
        return;

    if (dedup != DedupOnOff::DedupType::OFF && !m_buffer.empty() && m_buffer.back().msg->msg() == msg->msg()) {
        if (dedup == DedupOnOff::DedupType::INFO)
            m_buffer.back().repeated++;
        return;
    }

    m_buffer.push_back({msg});
    m_buffer_bytes += msg->msg().size();
    evict();
}

void llog::Session::append(const GenericMessagePtr &msg, int repeated) {
    m_buffer.push_back({msg, repeated});
    m_buffer_bytes += msg->msg().size();
    evict();
}

void llog::Session::evict() {
    // always keep at least the newest line, even if it alone exceeds the limit
    while (m_buffer_bytes > m_buffer_limit && m_buffer.size() > 1) {
        m_buffer_bytes -= m_buffer.front().msg->msg().size();
        m_buffer.pop_front();
    }
}

const std::deque<llog::Session::Entry> & llog::Session::buffer() const {
    return m_buffer;
}

size_t llog::Session::buffer_bytes() const {
    return m_buffer_bytes;
}

size_t llog::Session::buffer_limit() const {
    return m_buffer_limit;
}

void llog::Session::set_buffer_limit(size_t limit) {
    m_buffer_limit = limit;
    evict();
}

std::list<std::string> & llog::Session::filter_outs() {
    return m_filter_outs;
}

const std::list<std::string> & llog::Session::filter_outs() const {
    return m_filter_outs;
}

void llog::Session::set_grep(const std::string &pattern) {
    m_grep = std::regex(pattern);
    m_grep_text = pattern;
}

void llog::Session::clear_grep() {
    m_grep = std::nullopt;
    m_grep_text.clear();
}

const std::string & llog::Session::grep_text() const {
    return m_grep_text;
}
