#pragma once

#include <functional>
#include <string>
#include <vector>

#include "readline_completion_handler.hpp"

namespace llog {
    struct session_completion : completion_handler {
        completion_generator can_complete(const std::vector<std::string>& cmd) override;
    };

    // supplies the current session names for "session switch/remove <name>" completion
    using session_names_provider = std::function<std::vector<std::string>()>;
    void set_session_names_provider(session_names_provider provider);
}
