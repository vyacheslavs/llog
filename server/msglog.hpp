#pragma once

#include <chrono>

#include "log.hpp"
#include "handler_chain.hpp"
#include "message.hpp"

namespace llog {

    using GenericMessagePtr = std::shared_ptr<class GenericMessage>;
    class GenericMessage : public Message {
        public:
            static GenericMessagePtr create(severity sev, const std::string& id, const std::string& msg);
            static GenericMessagePtr create(const std::string& id, const uint8_t* payload, size_t size);
            // a message with a given timestamp (used when restoring saved state)
            static GenericMessagePtr create(severity sev, const std::string& id, const std::string& msg,
                                            std::chrono::system_clock::time_point time);

            [[nodiscard]] MessageType type() const override;
            [[nodiscard]] std::string formatted() const;
            [[nodiscard]] const std::string& msg() const;
            [[nodiscard]] severity sev() const;
            [[nodiscard]] const std::string& id() const;
            [[nodiscard]] std::chrono::system_clock::time_point time() const;

        private:
            GenericMessage() = default;

            std::chrono::system_clock::time_point m_time;
            std::string m_msg;
            severity m_severity {severity::DEBUG};
            std::string m_id;
    };

    using MsgLogPtr = std::shared_ptr<class MsgLog>;
    class MsgLog : public Log {
    public:
        static MsgLogPtr create(HandlerChainLinkPtr h, const std::string& id);

        bool log(severity, const std::string &message) override;

    private:
        MsgLog() = default;
        HandlerChainLinkPtr m_handler;
        std::string m_id;
    };
}
