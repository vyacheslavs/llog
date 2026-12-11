#include "readline_filterout_completion.hpp"

namespace {
    const char* filterout_values[] = {
        "add",
        "remove",
        "list",
        "clear",
        nullptr
    };

    char * filterout_generator(const char *text, int state) {
        static int list_index, len;
        return llog::generator_generic(text, state, filterout_values, list_index, len);
    }

}

llog::completion_generator llog::filterout_completion::can_complete(const std::vector<std::string> &cmd) {

    if (cmd.size() == 1 && cmd[0] == "filterout")
        return filterout_generator;

    if (cmd.size() == 2 && cmd[0] == "filterout") {
        if (any_of_starts_with(cmd[1], filterout_values))
            return filterout_generator;
    }

    return nullptr;
}
