#include "cmd_parser_state.hpp"

#include "utils.h"

llog::CmdParserStatePtr llog::CmdParserState::create(Action action, const std::string &path) {
    CmdParserStatePtr r(new CmdParserState);
    r->m_action = action;
    r->m_path = path;
    return r;
}

llog::MessageType llog::CmdParserState::type() const {
    return MessageType::LOG_MSG_TYPE_SERVER_STATE_CHANGE;
}

llog::CmdParserState::Action llog::CmdParserState::action() const {
    return m_action;
}

const std::string & llog::CmdParserState::path() const {
    return m_path;
}

llog::MessagePtr llog::CmdParserStateParser::parse(const std::vector<std::string> &msg) {
    if (msg.size() < 2 || (msg[0] != "save" && msg[0] != "restore"))
        return {};

    // file paths may contain spaces: take the rest of the line, trimmed
    std::string path;
    for (size_t idx = 1; idx < msg.size(); idx++) {
        if (idx > 1)
            path += " ";
        path += msg[idx];
    }
    path = utils::trim(path);
    if (path.empty())
        return {};

    return CmdParserState::create(msg[0] == "save" ? CmdParserState::Action::SAVE : CmdParserState::Action::RESTORE, path);
}
