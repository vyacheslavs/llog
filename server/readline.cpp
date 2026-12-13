#include "readline.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <readline/readline.h>
#include <readline/history.h>
#include <unistd.h>
#include "server_messages.hpp"

#include "log.hpp"
#include "msglog.hpp"
#include "completion/readline_completion_commands_gen.hpp"
#include "completion/readline_session_completion.hpp"
#include "parser/cmd_parser.hpp"
#include "parser/cmd_parser_severity.hpp"
#include "parser/cmd_parser_dedup.hpp"
#include "parser/cmd_parser_filterout.hpp"
#include "parser/cmd_parser_grep.hpp"
#include "parser/cmd_parser_session.hpp"
#include "parser/cmd_parser_state.hpp"
#include "parser/cmd_parser_capture.hpp"
#include "state_file.hpp"
#include "utils.h"

namespace {

    constexpr auto MAIN_SESSION_NAME = "main";
    constexpr size_t MIN_BUFFER_BYTES = llog::Session::MIN_BUFFER_BYTES;
    constexpr size_t MAX_BUFFER_BYTES = llog::Session::MAX_BUFFER_BYTES;
    std::string g_prompt = "llog> ";
    llog::HandlerChainLinkPtr handler_root;
    llog::Readline* g_readline = nullptr;

    // rows of pinned capture values currently drawn right above the prompt
    int g_pinned_rows = 0;

    // "keyword:value" on one terminal row: control characters become spaces and the line is cut
    // to the terminal width, so each pin takes exactly one row and the area can be erased reliably
    std::string render_pin(const llog::Captures::Capture &capture, int cols) {
        std::string text = capture.keyword + ":" + llog::utils::strip_ansi(*capture.value);
        for (auto &c : text) {
            if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f)
                c = ' ';
        }

        // count UTF-8 code points (continuation bytes don't take a column)
        const int max_cols = std::max(cols - 1, 1);
        int used = 0;
        size_t cut = text.size();
        for (size_t i = 0; i < text.size(); i++) {
            if ((static_cast<unsigned char>(text[i]) & 0xc0) == 0x80)
                continue;
            if (used == max_cols) {
                cut = i;
                break;
            }
            used++;
        }
        text.resize(cut);

        const size_t prefix = std::min(capture.keyword.size() + 1, text.size());
        return "\e[1;36m" + text.substr(0, prefix) + "\e[0;37m" + text.substr(prefix);
    }

    // expects the cursor at column 0 of the row right below the pinned area
    void erase_pins() {
        if (g_pinned_rows > 0)
            printf("\033[%dA\r\033[J", g_pinned_rows);
        g_pinned_rows = 0;
    }

    void draw_pins() {
        if (!g_readline)
            return;

        int rows = 0, cols = 0;
        rl_get_screen_size(&rows, &cols);
        if (cols <= 0)
            cols = 80;

        for (const auto &capture : g_readline->captures().list()) {
            if (!capture.value)
                continue;
            printf("%s\n", render_pin(capture, cols).c_str());
            g_pinned_rows++;
        }
    }

    void line_handler(char *line) {
        llog::MessagePtr cmd;
        if (line) {
            if (handler_root) {
                std::string line_s(line);
                line_s.erase(line_s.find_last_not_of(" \t") + 1);
                if (!line_s.empty()) {
                    cmd = llog::parse_cmd(line_s);
                }
            }

            if (strlen(line) > 0) {
                add_history(line); // Add to history
            }

            // the entered line moved the cursor below it, leaving the prompt row(s) between
            // the pinned area and the new prompt: move the echoed command above the pins
            if (g_pinned_rows > 0) {
                int rows = 0, cols = 0;
                rl_get_screen_size(&rows, &cols);
                size_t width = g_prompt.size();
                for (const char *p = line; *p; p++) {
                    if ((static_cast<unsigned char>(*p) & 0xc0) != 0x80)
                        width++;
                }
                // a line exactly filling the last row still wraps the cursor to the next one
                int echo_rows = cols > 0 ? static_cast<int>(width / static_cast<size_t>(cols)) + 1 : 1;
                printf("\033[%dA\r\033[J%s%s\n", g_pinned_rows + echo_rows, g_prompt.c_str(), line);
                g_pinned_rows = 0;
                draw_pins();
                fflush(stdout);
            }
            free(line); // Free the memory allocated by readline
        }
        // Re-install handler for next line
        rl_callback_handler_install(g_prompt.c_str(), line_handler);

        if (cmd)
            llog::process_chain(handler_root, cmd);

    }

    // Temporarily hides the prompt, the line being typed and the pinned captures, runs `print`,
    // then redraws the pins, the prompt (picking up any prompt change) and the typed line.
    template <typename F>
    void print_above_prompt(F &&print) {
        char *saved_line = rl_copy_text(0, rl_end);
        int saved_point = rl_point;

        rl_save_prompt();
        rl_replace_line("", 0);
        rl_redisplay();

        erase_pins();
        print();
        draw_pins();
        fflush(stdout);

        rl_restore_prompt();
        rl_set_prompt(g_prompt.c_str());
        rl_replace_line(saved_line, 0);
        rl_point = saved_point;
        rl_redisplay();
        free(saved_line);
    }

    template <int N>
    int switch_session_key(int, int) {
        if (g_readline)
            g_readline->switch_session(N);
        return 0;
    }

    // Ctrl+0..9 are only distinguishable from plain digits on terminals that
    // report modified keys (kitty / CSI-u, or xterm modifyOtherKeys); Alt+0..9
    // works everywhere and is bound as a fallback.
    void bind_session_keys() {
        static rl_command_func_t *funcs[] = {
            switch_session_key<0>, switch_session_key<1>, switch_session_key<2>, switch_session_key<3>,
            switch_session_key<4>, switch_session_key<5>, switch_session_key<6>, switch_session_key<7>,
            switch_session_key<8>, switch_session_key<9>,
        };

        for (int digit = 0; digit <= 9; digit++) {
            const int code = '0' + digit;
            const std::string seqs[] = {
                "\\e[" + std::to_string(code) + ";5u",          // CSI-u: Ctrl+digit
                "\\e[27;5;" + std::to_string(code) + "~",       // xterm modifyOtherKeys: Ctrl+digit
                "\\e" + std::to_string(digit),                  // Alt+digit
            };
            for (const auto &seq : seqs)
                rl_bind_keyseq(seq.c_str(), funcs[digit]);
        }
    }

    std::string format_kb(size_t bytes) {
        if (bytes < 1024)
            return std::to_string(bytes) + " B";
        char buf[32];
        if (bytes < 1024 * 1024)
            snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(bytes) / 1024.0);
        else
            snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
        return buf;
    }

    bool is_number(const std::string &s) {
        return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); });
    }

    // expands a leading ~ and makes the path absolute; on failure returns nullopt and sets ec
    std::optional<std::filesystem::path> resolve_path(const std::string &path_text, std::error_code &ec) {
        std::string expanded = path_text;
        if (expanded == "~" || expanded.rfind("~/", 0) == 0) {
            if (const char *home = getenv("HOME"))
                expanded = home + expanded.substr(1);
        }

        auto path = std::filesystem::absolute(expanded, ec);
        if (ec)
            return std::nullopt;
        return path;
    }

}

llog::ReadlinePtr llog::Readline::create(HandlerChainLinkPtr _handler_root) {

    rl_callback_handler_install(g_prompt.c_str(), line_handler);
    rl_attempted_completion_function = llog::rl_completion;
    bind_session_keys();

    handler_root = std::move(_handler_root);
    ReadlinePtr rl(new Readline);

    rl->m_severity_settings = std::vector<bool>(static_cast<int>(severity::SEVERITY_MAX), true);
    rl->m_sessions.push_back(std::make_unique<Session>(MAIN_SESSION_NAME));
    g_readline = rl.get();
    set_session_names_provider([] {
        return g_readline ? g_readline->session_names() : std::vector<std::string>{};
    });
    return rl;
}

bool llog::Readline::handle(MessagePtr msg) {

    switch (msg->type()) {
        case MessageType::LOG_MSG_GENERIC:
            if (auto msg_cast = std::dynamic_pointer_cast<GenericMessage>(msg)) {
                // captured lines only update their pinned value: not shown, not buffered
                if (m_captures.capture(msg_cast->msg())) {
                    print_above_prompt([] {});
                    break;
                }

                // every session buffers what passes its own filters, active or not;
                // repeated lines are dropped (dedup on) or counted (dedup info)
                for (auto &session : m_sessions)
                    session->store(msg_cast, m_dedup);

                if (m_severity_settings[static_cast<int>(msg_cast->sev())] && active().accepts(msg_cast->msg()))
                    display(msg_cast);
            }
            break;

        case MessageType::LOG_MSG_TYPE_SERVER_SEVERITY_CHANGE:
            if (auto msg_cast = std::dynamic_pointer_cast<SeverityOnOff>(msg)) {
                auto [sev, onoff] = msg_cast->sev_change();
                m_severity_settings[static_cast<int>(sev)] = onoff;
            }
            break;

        case MessageType::LOG_MSG_TYPE_SERVER_DEDUP_CHANGE:
            if (auto msg_cast = std::dynamic_pointer_cast<DedupOnOff>(msg))
                m_dedup = msg_cast->onoff();
            break;

        case MessageType::LOG_MSG_TYPE_SERVER_FILTEROUT_CHANGE:
            handle_filterout(msg);
            break;

        case MessageType::LOG_MSG_TYPE_SERVER_GREP_CHANGE:
            handle_grep(msg);
            break;

        case MessageType::LOG_MSG_TYPE_SERVER_SESSION_CHANGE:
            handle_session(msg);
            break;

        case MessageType::LOG_MSG_TYPE_SERVER_CAPTURE_CHANGE:
            handle_capture(msg);
            break;

        case MessageType::LOG_MSG_TYPE_SERVER_STATE_CHANGE:
            if (auto msg_cast = std::dynamic_pointer_cast<CmdParserState>(msg)) {
                if (msg_cast->action() == CmdParserState::Action::SAVE)
                    save_state(msg_cast->path());
                else
                    restore_state(msg_cast->path());
            }
            break;

        default:
            break;
    }

    return false;
}

void llog::Readline::display(const GenericMessagePtr &msg) {
    const auto &line = msg->msg();

    bool same_line = m_last_line == line;
    m_last_line = line;

    if (same_line)
        m_last_line_repeated++;

    if (same_line && m_dedup == DedupOnOff::DedupType::ON)
        return;

    if (same_line && m_dedup == DedupOnOff::DedupType::INFO && m_last_line_repeated > 4)
        return;

    print_above_prompt([&] {
        if (m_dedup == DedupOnOff::DedupType::OFF) {
            printf("%s\n", msg->formatted().c_str());
        } else {
            if (same_line) {
                // line repeated
                if (m_dedup == DedupOnOff::DedupType::INFO) {
                    // print how much it has been repeated
                    if (m_last_line_repeated == 1)
                        printf("\n");

                    if (m_last_line_repeated <= 3)
                        printf(m_last_line_repeated == 1 ? "\033[A (repeated %d more time)\n" : "\033[A (repeated %d times)      \n", m_last_line_repeated);
                    else
                        printf("\033[A (repeating ...)              \n");
                }
            } else {
                if (m_prev_same_line != same_line) {
                    printf(m_last_line_repeated == 1 ? "\033[A (repeated %d more time)\n" : "\033[A (repeated %d times)      \n", m_last_line_repeated);
                }
                m_last_line_repeated = 0;
                printf("%s\n", msg->formatted().c_str());
            }
            m_prev_same_line = same_line;
        }
    });
}

void llog::Readline::report(const std::string &text) const {
    // printed directly so the active session's filters can't hide command feedback
    auto formatted = GenericMessage::create(severity::INFO, "system", text)->formatted();
    print_above_prompt([&] {
        printf("%s\n", formatted.c_str());
    });
}

void llog::Readline::reset_dedup() {
    m_last_line_repeated = 0;
    m_last_line.clear();
    m_prev_same_line = false;
}

void llog::Readline::update_prompt() const {
    const auto &name = m_sessions[m_active]->name();
    g_prompt = m_active == 0 ? "llog> " : "llog:" + name + "> ";
}

std::vector<std::string> llog::Readline::session_names() const {
    std::vector<std::string> names;
    names.reserve(m_sessions.size());
    for (const auto &session : m_sessions)
        names.push_back(session->name());
    return names;
}

const llog::Captures & llog::Readline::captures() const {
    return m_captures;
}

llog::Session & llog::Readline::active() {
    return *m_sessions[m_active];
}

std::optional<size_t> llog::Readline::find_session(const std::string &name_or_index) const {
    for (size_t idx = 0; idx < m_sessions.size(); idx++) {
        if (m_sessions[idx]->name() == name_or_index)
            return idx;
    }

    // names can't be numeric (enforced on create), so a number is always an index
    if (is_number(name_or_index) && name_or_index.size() < 6) {
        auto idx = std::stoul(name_or_index);
        if (idx < m_sessions.size())
            return idx;
    }

    return std::nullopt;
}

void llog::Readline::switch_session(size_t index) {
    if (index >= m_sessions.size()) {
        report("session: no session " + std::to_string(index));
        return;
    }

    m_active = index;
    reset_dedup();
    update_prompt();
    replay_active();
}

void llog::Readline::replay_active() {
    const auto &session = active();

    print_above_prompt([&] {
        // clear the visible screen (scrollback is kept) and redraw from the session's buffer
        printf("\033[H\033[2J");
        printf("%s\n", GenericMessage::create(severity::INFO, "system",
            "session " + std::to_string(m_active) + ": " + session.name() +
            " (" + format_kb(session.buffer_bytes()) + " buffered)")->formatted().c_str());

        const std::string *prev = nullptr;
        // repeats recorded on the entries (dedup info at receive time) are always shown;
        // adjacent identical entries are collapsed by the current mode
        int recorded = 0;
        int collapsed = 0;
        auto flush_repeated = [&] {
            int repeated = recorded + (m_dedup == DedupOnOff::DedupType::INFO ? collapsed : 0);
            if (repeated > 0)
                printf(repeated == 1 ? " (repeated %d more time)\n" : " (repeated %d times)\n", repeated);
            recorded = 0;
            collapsed = 0;
        };

        for (const auto &entry : session.buffer()) {
            const auto &msg = entry.msg;
            // filters may have changed since the line was buffered
            if (!m_severity_settings[static_cast<int>(msg->sev())] || !session.accepts(msg->msg()))
                continue;

            if (m_dedup != DedupOnOff::DedupType::OFF && prev && *prev == msg->msg()) {
                collapsed++;
                recorded += entry.repeated;
                continue;
            }

            flush_repeated();
            printf("%s\n", msg->formatted().c_str());
            prev = &msg->msg();
            recorded = entry.repeated;
        }
        flush_repeated();
    });
}

void llog::Readline::save_active(const std::string &path_text) {
    namespace fs = std::filesystem;

    std::error_code ec;
    auto resolved = resolve_path(path_text, ec);
    if (!resolved) {
        report("session: can't resolve path '" + path_text + "': " + ec.message());
        return;
    }
    const auto &path = *resolved;

    if (fs::exists(path, ec)) {
        report("session: file already exists, not overwriting: " + path.string());
        return;
    }

    std::ofstream out(path);
    if (!out) {
        report("session: can't open '" + path.string() + "': " + strerror(errno));
        return;
    }

    // same lines a switch would replay (current filters and severity), without dedup collapsing;
    // repeats recorded in dedup info mode are written as a note after their line
    const auto &session = active();
    size_t lines = 0;
    for (const auto &entry : session.buffer()) {
        const auto &msg = entry.msg;
        if (!m_severity_settings[static_cast<int>(msg->sev())] || !session.accepts(msg->msg()))
            continue;
        out << utils::strip_ansi(msg->formatted()) << '\n';
        if (entry.repeated > 0)
            out << (entry.repeated == 1 ? " (repeated 1 more time)" : " (repeated " + std::to_string(entry.repeated) + " times)") << '\n';
        lines++;
    }

    out.close();
    if (!out) {
        report("session: failed writing '" + path.string() + "': " + strerror(errno));
        return;
    }

    report("session: saved " + std::to_string(lines) + " line(s) of " + session.name() + " to " + path.string());
}

void llog::Readline::save_state(const std::string &path_text) {
    namespace fs = std::filesystem;

    std::error_code ec;
    auto resolved = resolve_path(path_text, ec);
    if (!resolved) {
        report("save: can't resolve path '" + path_text + "': " + ec.message());
        return;
    }
    const auto &path = *resolved;

    if (fs::exists(path, ec)) {
        report("save: file already exists, not overwriting: " + path.string());
        return;
    }

    std::ofstream out(path);
    if (!out) {
        report("save: can't open '" + path.string() + "': " + strerror(errno));
        return;
    }

    write_state(out, m_dedup, m_severity_settings, m_active, m_sessions, m_captures);

    out.close();
    if (!out) {
        report("save: failed writing '" + path.string() + "': " + strerror(errno));
        return;
    }

    report("save: saved " + std::to_string(m_sessions.size()) + " session(s) to " + path.string());
}

void llog::Readline::restore_state(const std::string &path_text) {
    std::error_code ec;
    auto resolved = resolve_path(path_text, ec);
    if (!resolved) {
        report("restore: can't resolve path '" + path_text + "': " + ec.message());
        return;
    }
    const auto &path = *resolved;

    std::ifstream in(path);
    if (!in) {
        report("restore: can't open '" + path.string() + "': " + strerror(errno));
        return;
    }

    // the whole file is parsed and validated before anything is replaced
    std::string error;
    auto state = read_state(in, error);
    if (!state) {
        report("restore: " + path.string() + ": " + error + "; nothing restored");
        return;
    }

    m_sessions = std::move(state->sessions);
    m_dedup = state->dedup;
    m_severity_settings = std::move(state->severity_settings);
    m_captures = std::move(state->captures);
    switch_session(state->active);

    report("restore: restored " + std::to_string(m_sessions.size()) + " session(s) from " + path.string());
}

void llog::Readline::handle_filterout(const MessagePtr &msg) {
    auto msg_cast = std::dynamic_pointer_cast<CmdParserFilterOut>(msg);
    if (!msg_cast)
        return;

    auto &filter_outs = active().filter_outs();
    const auto &text = msg_cast->filter_text();

    switch (msg_cast->action()) {
        case CmdParserFilterOut::Action::ADD:
            if (std::find(filter_outs.begin(), filter_outs.end(), text) != filter_outs.end()) {
                report("filterout: already present: " + text);
            } else {
                filter_outs.push_back(text);
                report("filterout: added: " + text);
            }
            break;

        case CmdParserFilterOut::Action::REMOVE: {
            // exact text match first, then fall back to 1-based index from "filterout list"
            auto it = std::find(filter_outs.begin(), filter_outs.end(), text);
            if (it == filter_outs.end() && is_number(text) && text.size() < 6) {
                auto idx = std::stoul(text);
                if (idx >= 1 && idx <= filter_outs.size())
                    it = std::next(filter_outs.begin(), static_cast<long>(idx - 1));
            }
            if (it == filter_outs.end()) {
                report("filterout: not found: " + text);
            } else {
                report("filterout: removed: " + *it);
                filter_outs.erase(it);
            }
            break;
        }

        case CmdParserFilterOut::Action::LIST:
            if (filter_outs.empty()) {
                report("filterout: no active filters in session " + active().name());
            } else {
                report("filterout: " + std::to_string(filter_outs.size()) + " active filter(s) in session " + active().name() + ":");
                int idx = 1;
                for (const auto &f : filter_outs)
                    report("  " + std::to_string(idx++) + ": " + f);
            }
            break;

        case CmdParserFilterOut::Action::CLEAR:
            filter_outs.clear();
            report("filterout: filters are cleared");
            break;
    }
}

void llog::Readline::handle_capture(const MessagePtr &msg) {
    auto msg_cast = std::dynamic_pointer_cast<CmdParserCapture>(msg);
    if (!msg_cast)
        return;

    const auto &keyword = msg_cast->keyword();

    // report() redraws the pinned area, so a removed capture's pin goes away with it
    switch (msg_cast->action()) {
        case CmdParserCapture::Action::ADD:
            if (m_captures.add(keyword))
                report("capture: added: lines starting with '" + keyword + ":' are pinned");
            else
                report("capture: already present: " + keyword);
            break;

        case CmdParserCapture::Action::REMOVE:
            if (auto removed = m_captures.remove(keyword))
                report("capture: removed: " + *removed);
            else
                report("capture: not found: " + keyword);
            break;

        case CmdParserCapture::Action::LIST: {
            const auto &list = m_captures.list();
            if (list.empty()) {
                report("capture: no captures");
                break;
            }
            report("capture: " + std::to_string(list.size()) + " capture(s):");
            int idx = 1;
            for (const auto &c : list)
                report("  " + std::to_string(idx++) + ": " + c.keyword + (c.value ? "" : "  (nothing captured yet)"));
            break;
        }
    }
}

void llog::Readline::handle_grep(const MessagePtr &msg) {
    auto msg_cast = std::dynamic_pointer_cast<CmdParserGrep>(msg);
    if (!msg_cast)
        return;

    const auto &pattern = msg_cast->grep_text();
    if (pattern.empty()) {
        active().clear_grep();
        report("GREP: cleanup");
        return;
    }

    try {
        active().set_grep(pattern);
        report("GREP: " + pattern);
    } catch (std::exception &e) {
        report("GREP: failed to set grep: " + pattern + ": " + e.what());
    }
}

void llog::Readline::handle_session(const MessagePtr &msg) {
    auto msg_cast = std::dynamic_pointer_cast<CmdParserSession>(msg);
    if (!msg_cast)
        return;

    const auto &target = msg_cast->target();

    switch (msg_cast->action()) {
        case CmdParserSession::Action::CREATE:
            if (is_number(target)) {
                report("session: name can't be a number: " + target);
            } else if (find_session(target)) {
                report("session: already exists: " + target);
            } else {
                m_sessions.push_back(std::make_unique<Session>(target));
                auto idx = m_sessions.size() - 1;
                std::string hint = idx <= 9 ? " (Ctrl+" + std::to_string(idx) + " / Alt+" + std::to_string(idx) + ")" : "";
                report("session: created " + std::to_string(idx) + ": " + target + hint);
            }
            break;

        case CmdParserSession::Action::REMOVE: {
            auto idx = find_session(target);
            if (!idx) {
                report("session: not found: " + target);
            } else if (*idx == 0) {
                report("session: the main session can't be removed");
            } else {
                auto name = m_sessions[*idx]->name();
                bool was_active = *idx == m_active;
                if (*idx < m_active)
                    m_active--;
                m_sessions.erase(m_sessions.begin() + static_cast<long>(*idx));
                if (was_active)
                    switch_session(0);
                report("session: removed: " + name);
            }
            break;
        }

        case CmdParserSession::Action::LIST:
            for (size_t idx = 0; idx < m_sessions.size(); idx++) {
                const auto &s = *m_sessions[idx];
                std::string line = (idx == m_active ? "* " : "  ") + std::to_string(idx) + ": " + s.name() +
                    "  [" + format_kb(s.buffer_bytes()) + " / " + format_kb(s.buffer_limit()) + "]";
                if (!s.filter_outs().empty())
                    line += "  filterout: " + std::to_string(s.filter_outs().size());
                if (!s.grep_text().empty())
                    line += "  grep: " + s.grep_text();
                report(line);
            }
            break;

        case CmdParserSession::Action::BUFFER: {
            auto &session = active();
            if (target.empty()) {
                report("session: " + session.name() + " buffer: " + format_kb(session.buffer_bytes()) +
                       " used of " + format_kb(session.buffer_limit()));
                break;
            }

            auto size = utils::parse_size(target);
            if (!size) {
                report("session: invalid size '" + target + "' (examples: 65536, 100k, 2m)");
            } else if (*size < MIN_BUFFER_BYTES || *size > MAX_BUFFER_BYTES) {
                report("session: buffer size must be between " + format_kb(MIN_BUFFER_BYTES) +
                       " and " + format_kb(MAX_BUFFER_BYTES));
            } else {
                session.set_buffer_limit(*size);
                report("session: " + session.name() + " buffer set to " + format_kb(*size) +
                       " (" + format_kb(session.buffer_bytes()) + " used)");
            }
            break;
        }

        case CmdParserSession::Action::SAVE:
            save_active(target);
            break;

        case CmdParserSession::Action::SWITCH: {
            auto idx = find_session(target);
            if (!idx)
                report("session: not found: " + target);
            else
                switch_session(*idx);
            break;
        }
    }
}

int llog::Readline::fd() const {
    return STDIN_FILENO;
}

void llog::Readline::read() {
    rl_callback_read_char();
}

llog::Readline::~Readline() {
    if (g_readline == this)
        g_readline = nullptr;
    rl_callback_handler_remove();
}

