#pragma once

#include "cmd_parser_common.hpp"
#include "log.hpp"

namespace llog {
    // "save <file>" / "restore <file>": writes or loads all sessions with their filters,
    // buffers and the global display settings
    using CmdParserStatePtr = std::shared_ptr<class CmdParserState>;
    class CmdParserState : public Message {
        public:
            enum class Action {
                SAVE,
                RESTORE,
            };

            static CmdParserStatePtr create(Action action, const std::string& path);
            [[nodiscard]] MessageType type() const override;
            [[nodiscard]] Action action() const;
            [[nodiscard]] const std::string& path() const;

        private:
            CmdParserState() = default;
            Action m_action {Action::SAVE};
            std::string m_path;
    };

    struct CmdParserStateParser : public parser {
        MessagePtr parse(const std::vector<std::string>& msg) override;
    };
}
