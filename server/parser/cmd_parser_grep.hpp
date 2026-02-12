#pragma once

#include "cmd_parser_common.hpp"
#include "log.hpp"

namespace llog {
    using CmdParserGrepPtr = std::shared_ptr<class CmdParserGrep>;
    class CmdParserGrep : public Message {
    public:
        static CmdParserGrepPtr create(const std::string& filter_text);
        [[nodiscard]] MessageType type() const override;
        [[nodiscard]] const std::string& grep_text() const;

    private:
        CmdParserGrep() = default;
        std::string m_grep_text;
    };

    struct CmdParserGrepParser : public parser {
        MessagePtr parse(const std::vector<std::string>& msg) override;
    };
}