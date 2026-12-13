#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "captures.hpp"
#include "handler_chain.hpp"
#include "descriptor.hpp"
#include "session.hpp"
#include "parser/cmd_parser_dedup.hpp"

namespace llog {
    using ReadlinePtr = std::shared_ptr<class Readline>;
    class Readline : public DescriptorUsable {
        public:
            static ReadlinePtr create(HandlerChainLinkPtr handler_root);
            bool handle(MessagePtr msg) override;

            [[nodiscard]] int fd() const override;
            void read();
            ~Readline() override;

            // switches to the session at the given index (0 = main) and replays its buffer
            void switch_session(size_t index);
            [[nodiscard]] std::vector<std::string> session_names() const;
            [[nodiscard]] const Captures& captures() const;

        private:
            Readline() = default;

            void display(const GenericMessagePtr& msg);
            void report(const std::string& text) const;
            void replay_active();
            void reset_dedup();
            void update_prompt() const;

            void handle_filterout(const MessagePtr& msg);
            void handle_grep(const MessagePtr& msg);
            void handle_session(const MessagePtr& msg);
            void handle_capture(const MessagePtr& msg);
            void save_active(const std::string& path);
            // "save"/"restore": all sessions, their filters and buffers, plus dedup and severity settings
            void save_state(const std::string& path);
            void restore_state(const std::string& path);

            // resolves a session by name, or by index as shown in "session list"
            [[nodiscard]] std::optional<size_t> find_session(const std::string& name_or_index) const;
            [[nodiscard]] Session& active();

            std::vector<bool> m_severity_settings;
            DedupOnOff::DedupType m_dedup {DedupOnOff::DedupType::ON};
            // global: captured lines are taken out before any session sees them
            Captures m_captures;

            // m_sessions[0] is the main session and is never removed
            std::vector<std::unique_ptr<Session>> m_sessions;
            size_t m_active {0};

            // dedup display state for the active session
            int m_last_line_repeated {0};
            std::string m_last_line;
            bool m_prev_same_line {false};
    };
}
