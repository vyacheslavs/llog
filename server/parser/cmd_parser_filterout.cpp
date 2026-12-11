#include "cmd_parser_filterout.hpp"

#include <sstream>

#include "utils.h"

llog::CmdParserFilterOutPtr llog::CmdParserFilterOut::create(Action action, const std::string &filter_text) {
    CmdParserFilterOutPtr r(new CmdParserFilterOut);
    r->m_action = action;
    r->m_filter_text = filter_text;
    return r;
}

llog::MessageType llog::CmdParserFilterOut::type() const {
    return MessageType::LOG_MSG_TYPE_SERVER_FILTEROUT_CHANGE;
}

llog::CmdParserFilterOut::Action llog::CmdParserFilterOut::action() const {
    return m_action;
}

const std::string & llog::CmdParserFilterOut::filter_text() const {
    return m_filter_text;
}

namespace {
    // joins msg[from..] with single spaces so filters may contain spaces;
    // leading/trailing whitespace is trimmed
    std::string join_tail(const std::vector<std::string> &msg, size_t from) {
        std::stringstream ss;
        for (auto idx = from; idx < msg.size(); idx++) {
            if (idx > from)
                ss << " ";
            ss << msg[idx];
        }
        return llog::utils::trim(ss.str());
    }
}

llog::MessagePtr llog::CmdParserFilterOutParser::parse(const std::vector<std::string> &msg) {
    if (msg.empty() || msg[0] != "filterout")
        return {};

    using Action = CmdParserFilterOut::Action;

    // bare "filterout" lists active filters
    if (msg.size() == 1)
        return CmdParserFilterOut::create(Action::LIST);

    const auto &sub = msg[1];

    if (sub == "list" && msg.size() == 2)
        return CmdParserFilterOut::create(Action::LIST);

    if (sub == "clear" && msg.size() == 2)
        return CmdParserFilterOut::create(Action::CLEAR);

    if (sub == "add" && msg.size() >= 3) {
        auto text = join_tail(msg, 2);
        if (!text.empty())
            return CmdParserFilterOut::create(Action::ADD, text);
    }

    if (sub == "remove" && msg.size() >= 3) {
        auto text = join_tail(msg, 2);
        if (!text.empty())
            return CmdParserFilterOut::create(Action::REMOVE, text);
    }

    return {};
}
