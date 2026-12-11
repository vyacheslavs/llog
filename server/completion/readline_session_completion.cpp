#include "readline_session_completion.hpp"

#include <cstring>
#include <readline/readline.h>

namespace {
    const char* session_values[] = {
        "create",
        "remove",
        "list",
        "switch",
        "buffer",
        "save",
        nullptr
    };

    // subcommands whose argument is an existing session
    const char* session_name_subcommands[] = {
        "remove",
        "switch",
        nullptr
    };

    llog::session_names_provider names_provider;

    char * session_generator(const char *text, int state) {
        static int list_index, len;
        return llog::generator_generic(text, state, session_values, list_index, len);
    }

    char * session_name_generator(const char *text, int state) {
        static std::vector<std::string> names;
        static size_t list_index, len;

        if (!state) {
            names = names_provider ? names_provider() : std::vector<std::string>{};
            list_index = 0;
            len = strlen(text);
        }

        while (list_index < names.size()) {
            const auto &name = names[list_index++];
            if (name.compare(0, len, text) == 0)
                return strdup(name.c_str());
        }

        return nullptr;
    }

    // true if the cursor sits after a space, i.e. a new word is being started
    bool at_new_word() {
        return rl_point > 0 && rl_line_buffer[rl_point - 1] == ' ';
    }

}

void llog::set_session_names_provider(session_names_provider provider) {
    names_provider = std::move(provider);
}

llog::completion_generator llog::session_completion::can_complete(const std::vector<std::string> &cmd) {

    if (cmd.empty() || cmd[0] != "session")
        return nullptr;

    if (cmd.size() == 1)
        return session_generator;

    if (cmd.size() == 2) {
        // "session switch |" completes a name; "session swi|" completes the subcommand
        if (any_of(cmd[1], session_name_subcommands) && at_new_word())
            return session_name_generator;
        if (any_of_starts_with(cmd[1], session_values))
            return session_generator;
    }

    if (cmd.size() == 3 && any_of(cmd[1], session_name_subcommands) && !at_new_word())
        return session_name_generator;

    return nullptr;
}
