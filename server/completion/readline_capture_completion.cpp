#include "readline_capture_completion.hpp"

namespace {
    const char* capture_values[] = {
        "add",
        "remove",
        "list",
        nullptr
    };

    char * capture_generator(const char *text, int state) {
        static int list_index, len;
        return llog::generator_generic(text, state, capture_values, list_index, len);
    }

}

llog::completion_generator llog::capture_completion::can_complete(const std::vector<std::string> &cmd) {

    if (cmd.size() == 1 && cmd[0] == "capture")
        return capture_generator;

    if (cmd.size() == 2 && cmd[0] == "capture") {
        if (any_of_starts_with(cmd[1], capture_values))
            return capture_generator;
    }

    return nullptr;
}
