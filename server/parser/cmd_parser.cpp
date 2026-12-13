#include "cmd_parser.hpp"

#include "cmd_parser_common.hpp"
#include "cmd_parser_severity.hpp"
#include "msglog.hpp"
#include "server_messages.hpp"
#include "utils.h"
#include "cmd_parser_dedup.hpp"
#include "cmd_parser_filterout.hpp"
#include "cmd_parser_grep.hpp"
#include "cmd_parser_session.hpp"
#include "cmd_parser_state.hpp"
#include "cmd_parser_capture.hpp"

llog::MessagePtr llog::parse_cmd(const std::string &cmd) {

    static std::unique_ptr<parser> parsers[] = {
        std::make_unique<SeverityParser>(),
        std::make_unique<DedupOnOffParser>(),
        std::make_unique<CmdParserFilterOutParser>(),
        std::make_unique<CmdParserGrepParser>(),
        std::make_unique<CmdParserSessionParser>(),
        std::make_unique<CmdParserStateParser>(),
        std::make_unique<CmdParserCaptureParser>(),
    };

    if (cmd == "q" || cmd == "exit" || cmd == "quit")
        return ServerShutdownMessage::create();

    auto cmd_v = llog::utils::splitString(cmd, ' ');

    for (auto& parser : parsers)
        if (auto msg = parser->parse(cmd_v))
            return msg;

    return GenericMessage::create(severity::WARNING, "llog-server", "Unknown command '"+cmd+"'");
}
