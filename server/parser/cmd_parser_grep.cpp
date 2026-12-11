#include "cmd_parser_grep.hpp"

#include <sstream>

#include "utils.h"

llog::CmdParserGrepPtr llog::CmdParserGrep::create(const std::string &filter_text) {
    llog::CmdParserGrepPtr r(new CmdParserGrep);
    r->m_grep_text = filter_text;
    return std::move(r);
}

llog::MessageType llog::CmdParserGrep::type() const {
    return MessageType::LOG_MSG_TYPE_SERVER_GREP_CHANGE;
}

const std::string & llog::CmdParserGrep::grep_text() const {
    return m_grep_text;
}

llog::MessagePtr llog::CmdParserGrepParser::parse(const std::vector<std::string> &msg) {
    if (msg.size() >=2 && msg[0] == "grep") {
        std::stringstream ss;
        for (auto idx = 0; idx < msg.size() - 1; idx++) {
            if (idx > 0)
                ss << " ";
            ss << msg[idx + 1];
        }
        // trimmed; whitespace-only becomes empty, which clears grep like bare "grep"
        return CmdParserGrep::create(llog::utils::trim(ss.str()));
    }
    if (msg.size() == 1 && msg[0] == "grep")
        return CmdParserGrep::create(std::string());
    return {};
}
