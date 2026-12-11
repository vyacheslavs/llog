#pragma once

#include "cmd_parser_common.hpp"
#include "log.hpp"

namespace llog {
    using CmdParserFilterOutPtr = std::shared_ptr<class CmdParserFilterOut>;
    class CmdParserFilterOut : public Message {
        public:
            enum class Action {
                ADD,
                REMOVE,
                LIST,
                CLEAR,
            };

            static CmdParserFilterOutPtr create(Action action, const std::string& filter_text = {});
            [[nodiscard]] MessageType type() const override;
            [[nodiscard]] Action action() const;
            [[nodiscard]] const std::string& filter_text() const;

        private:
            CmdParserFilterOut() = default;
            Action m_action {Action::LIST};
            std::string m_filter_text;
    };

    struct CmdParserFilterOutParser : public parser {
        MessagePtr parse(const std::vector<std::string>& msg) override;
    };
}
