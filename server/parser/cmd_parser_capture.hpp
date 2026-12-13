#pragma once

#include "cmd_parser_common.hpp"
#include "log.hpp"

namespace llog {
    // "capture add <keyword>" / "capture remove <keyword|index>" / "capture list" (or bare "capture")
    using CmdParserCapturePtr = std::shared_ptr<class CmdParserCapture>;
    class CmdParserCapture : public Message {
        public:
            enum class Action {
                ADD,
                REMOVE,
                LIST,
            };

            static CmdParserCapturePtr create(Action action, const std::string& keyword = {});
            [[nodiscard]] MessageType type() const override;
            [[nodiscard]] Action action() const;
            [[nodiscard]] const std::string& keyword() const;

        private:
            CmdParserCapture() = default;
            Action m_action {Action::LIST};
            std::string m_keyword;
    };

    struct CmdParserCaptureParser : public parser {
        MessagePtr parse(const std::vector<std::string>& msg) override;
    };
}
