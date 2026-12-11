#include "cmd_parser_session.hpp"

#include "utils.h"

llog::CmdParserSessionPtr llog::CmdParserSession::create(Action action, const std::string &target) {
    CmdParserSessionPtr r(new CmdParserSession);
    r->m_action = action;
    r->m_target = target;
    return r;
}

llog::MessageType llog::CmdParserSession::type() const {
    return MessageType::LOG_MSG_TYPE_SERVER_SESSION_CHANGE;
}

llog::CmdParserSession::Action llog::CmdParserSession::action() const {
    return m_action;
}

const std::string & llog::CmdParserSession::target() const {
    return m_target;
}

llog::MessagePtr llog::CmdParserSessionParser::parse(const std::vector<std::string> &msg) {
    if (msg.empty() || msg[0] != "session")
        return {};

    using Action = CmdParserSession::Action;

    // bare "session" lists sessions
    if (msg.size() == 1)
        return CmdParserSession::create(Action::LIST);

    const auto &sub = msg[1];

    if (sub == "list" && msg.size() == 2)
        return CmdParserSession::create(Action::LIST);

    if (sub == "buffer" && msg.size() == 2)
        return CmdParserSession::create(Action::BUFFER);

    // file paths may contain spaces: take the rest of the line, trimmed
    if (sub == "save" && msg.size() >= 3) {
        std::string path;
        for (size_t idx = 2; idx < msg.size(); idx++) {
            if (idx > 2)
                path += " ";
            path += msg[idx];
        }
        path = utils::trim(path);
        if (!path.empty())
            return CmdParserSession::create(Action::SAVE, path);
    }

    // session names are single tokens
    if (msg.size() == 3 && !msg[2].empty()) {
        if (sub == "create")
            return CmdParserSession::create(Action::CREATE, msg[2]);
        if (sub == "remove")
            return CmdParserSession::create(Action::REMOVE, msg[2]);
        if (sub == "switch")
            return CmdParserSession::create(Action::SWITCH, msg[2]);
        if (sub == "buffer")
            return CmdParserSession::create(Action::BUFFER, msg[2]);
    }

    return {};
}
