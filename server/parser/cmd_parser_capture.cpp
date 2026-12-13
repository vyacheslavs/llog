#include "cmd_parser_capture.hpp"

llog::CmdParserCapturePtr llog::CmdParserCapture::create(Action action, const std::string &keyword) {
    CmdParserCapturePtr r(new CmdParserCapture);
    r->m_action = action;
    r->m_keyword = keyword;
    return r;
}

llog::MessageType llog::CmdParserCapture::type() const {
    return MessageType::LOG_MSG_TYPE_SERVER_CAPTURE_CHANGE;
}

llog::CmdParserCapture::Action llog::CmdParserCapture::action() const {
    return m_action;
}

const std::string & llog::CmdParserCapture::keyword() const {
    return m_keyword;
}

llog::MessagePtr llog::CmdParserCaptureParser::parse(const std::vector<std::string> &msg) {
    if (msg.empty() || msg[0] != "capture")
        return {};

    using Action = CmdParserCapture::Action;

    // bare "capture" lists captures
    if (msg.size() == 1 || (msg.size() == 2 && msg[1] == "list"))
        return CmdParserCapture::create(Action::LIST);

    // keywords are single tokens; "capture add temp:" is accepted as "temp"
    if (msg.size() == 3 && (msg[1] == "add" || msg[1] == "remove")) {
        auto keyword = msg[2];
        if (msg[1] == "add" && keyword.size() > 1 && keyword.back() == ':')
            keyword.pop_back();
        if (keyword.empty() || (msg[1] == "add" && keyword.find(':') != std::string::npos))
            return {};
        return CmdParserCapture::create(msg[1] == "add" ? Action::ADD : Action::REMOVE, keyword);
    }

    return {};
}
