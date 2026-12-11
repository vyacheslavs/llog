#pragma once

#include "cmd_parser_common.hpp"
#include "log.hpp"

namespace llog {
    using CmdParserSessionPtr = std::shared_ptr<class CmdParserSession>;
    class CmdParserSession : public Message {
        public:
            enum class Action {
                CREATE,
                REMOVE,
                LIST,
                SWITCH,
                BUFFER,
                SAVE,
            };

            // target is a session name, or (for remove/switch) its index from "session list";
            // for BUFFER it is the new size (empty = show the current size); for SAVE the file path
            static CmdParserSessionPtr create(Action action, const std::string& target = {});
            [[nodiscard]] MessageType type() const override;
            [[nodiscard]] Action action() const;
            [[nodiscard]] const std::string& target() const;

        private:
            CmdParserSession() = default;
            Action m_action {Action::LIST};
            std::string m_target;
    };

    struct CmdParserSessionParser : public parser {
        MessagePtr parse(const std::vector<std::string>& msg) override;
    };
}
