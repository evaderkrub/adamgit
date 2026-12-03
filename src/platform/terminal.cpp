#include "platform/terminal.h"
#include "platform/platform.h"
#include <vterm.h>
#include <algorithm>
#include <array>
#include <deque>
#include <SDL3/SDL_stdinc.h>
#include <thread>
#include <mutex>
#include <cstdlib>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
#ifdef __APPLE__
#include <util.h>
#else
#include <pty.h>
#endif
#endif

namespace tpl::platform {
struct Terminal::Impl {
    int rows = 20, cols = 80;
    VTerm *term = nullptr;
    VTermScreen *screen = nullptr;
    std::deque<std::string> history;
    VTermScreenCallbacks callbacks{};
#ifdef _WIN32
    HPCON console = nullptr;
    HANDLE input = nullptr, output = nullptr, process = nullptr;
    std::thread reader;
    std::mutex mutex;
    std::string received;
#else
    int fd = -1;
    pid_t pid = -1;
#endif
    ~Impl() {
#ifdef _WIN32
        if (process) {
            TerminateProcess(process, 0);
            CloseHandle(process);
        }
        if (input)
            CloseHandle(input);
        if (console)
            ClosePseudoConsole(console);
        if (reader.joinable())
            reader.join();
        if (output)
            CloseHandle(output);
#else
        if (fd >= 0)
            close(fd);
        if (pid > 0) {
            kill(pid, SIGHUP);
            kill(pid, SIGKILL);
            waitpid(pid, nullptr, 0);
        }
#endif
        if (term)
            vterm_free(term);
    }
    void write_bytes(const char *bytes, size_t size) {
#ifdef _WIN32
        DWORD written = 0;
        if (input)
            WriteFile(input, bytes, static_cast<DWORD>(size), &written, nullptr);
#else
        if (fd >= 0) {
            auto n = write(fd, bytes, size);
            (void)n;
        }
#endif
    }
};
Terminal::Terminal() : impl(std::make_unique<Impl>()) {}
Terminal::~Terminal() = default;
bool Terminal::start(const app::Tab &tab, std::string &error) {
    auto &v = *impl;
    v.rows = tab.terminal_rows;
    v.cols = tab.terminal_columns;
    v.term = vterm_new(v.rows, v.cols);
    if (!v.term) {
        error = "Could not allocate the terminal screen.";
        return false;
    }
    vterm_set_utf8(v.term, 1);
    v.screen = vterm_obtain_screen(v.term);
    vterm_screen_enable_altscreen(v.screen, 1);
    v.callbacks.sb_pushline = [](int cols, const VTermScreenCell *cells, void *user) {
        auto &lines = static_cast<Impl *>(user)->history;
        std::string line;
        for (int i = 0; i < cols; ++i) {
            if (cells[i].chars[0] == UINT32_MAX)
                continue;
            if (!cells[i].chars[0])
                line += ' ';
            for (auto cp : cells[i].chars) {
                if (!cp || cp == UINT32_MAX)
                    break;
                char bytes[8]{};
                auto *end = SDL_UCS4ToUTF8(cp, bytes);
                line.append(bytes, end);
            }
        }
        auto end = line.find_last_not_of(' ');
        line.resize(end == line.npos ? 0 : end + 1);
        lines.push_back(std::move(line));
        if (lines.size() > 1000)
            lines.pop_front();
        return 1;
    };
    v.callbacks.sb_clear = [](void *user) {
        static_cast<Impl *>(user)->history.clear();
        return 1;
    };
    vterm_screen_set_callbacks(v.screen, &v.callbacks, &v);
    vterm_screen_reset(v.screen, 1);
    vterm_output_set_callback(
        v.term, [](const char *data, size_t n, void *ctx) { static_cast<Impl *>(ctx)->write_bytes(data, n); }, &v);
#ifdef _WIN32
    auto fail = [&]() {
        error = "Could not open the Windows pseudoconsole (error " + std::to_string(GetLastError()) + ").";
        return false;
    };
    HANDLE child_in = nullptr, child_out = nullptr;
    if (!CreatePipe(&child_in, &v.input, nullptr, 0))
        return fail();
    if (!CreatePipe(&v.output, &child_out, nullptr, 0)) {
        CloseHandle(child_in);
        return fail();
    }
    auto hr = CreatePseudoConsole({static_cast<SHORT>(v.cols), static_cast<SHORT>(v.rows)}, child_in, child_out, 0,
                                  &v.console);
    CloseHandle(child_in);
    CloseHandle(child_out);
    if (FAILED(hr))
        return fail();
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<char> buffer(size);
    STARTUPINFOEXW info{};
    info.StartupInfo.cb = sizeof(info);
    info.lpAttributeList = reinterpret_cast<PPROC_THREAD_ATTRIBUTE_LIST>(buffer.data());
    if (!InitializeProcThreadAttributeList(info.lpAttributeList, 1, 0, &size))
        return fail();
    bool attr = UpdateProcThreadAttribute(info.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, v.console,
                                          sizeof(v.console), nullptr, nullptr) != 0;
    PROCESS_INFORMATION pi{};
    wchar_t system[MAX_PATH]{};
    GetSystemDirectoryW(system, MAX_PATH);
    auto shell = std::filesystem::path(system) / L"cmd.exe";
    // A launcher such as CTest may itself have redirected standard handles.
    // Bind the interactive shell explicitly to the attached pseudoconsole.
    std::wstring command = L"cmd.exe /D /S /C \"\"" + shell.wstring() + L"\" /D <CONIN$ >CONOUT$ 2>&1\"";
    bool ok = attr &&
              CreateProcessW(shell.c_str(), command.data(), nullptr, nullptr, FALSE, EXTENDED_STARTUPINFO_PRESENT,
                             nullptr, path_from_utf8(tab.repo.root).c_str(), &info.StartupInfo, &pi);
    DeleteProcThreadAttributeList(info.lpAttributeList);
    if (!ok)
        return fail();
    v.process = pi.hProcess;
    CloseHandle(pi.hThread);
    v.reader = std::thread([&v] {
        char bytes[8192];
        DWORD n;
        while (ReadFile(v.output, bytes, sizeof(bytes), &n, nullptr) && n) {
            std::lock_guard lock(v.mutex);
            v.received.append(bytes, n);
            if (v.received.size() > 2 * 1024 * 1024)
                v.received.erase(0, v.received.size() - 1024 * 1024);
        }
    });
#else
    struct winsize dims{};
    dims.ws_row = v.rows;
    dims.ws_col = v.cols;
    const char *shell = std::getenv("SHELL");
    if (!shell || shell[0] != '/')
        shell = "/bin/sh";
    v.pid = forkpty(&v.fd, nullptr, nullptr, &dims);
    if (v.pid < 0) {
        error = "Could not open a pseudoterminal.";
        return false;
    }
    if (v.pid == 0) {
        if (chdir(tab.repo.root.c_str()) < 0)
            _exit(126);
        setenv("TERM", "xterm-256color", 1);
        execl(shell, shell, "-i", static_cast<char *>(nullptr));
        _exit(127);
    }
    fcntl(v.fd, F_SETFL, fcntl(v.fd, F_GETFL) | O_NONBLOCK);
#endif
    return true;
}
bool Terminal::pump(app::Tab &t) {
    auto &v = *impl;
    if (v.cols != t.terminal_columns || v.rows != t.terminal_rows) {
        v.cols = t.terminal_columns;
        v.rows = t.terminal_rows;
        vterm_set_size(v.term, v.rows, v.cols);
#ifdef _WIN32
        ResizePseudoConsole(v.console, {static_cast<SHORT>(v.cols), static_cast<SHORT>(v.rows)});
#else
        struct winsize dims{};
        dims.ws_row = v.rows;
        dims.ws_col = v.cols;
        ioctl(v.fd, TIOCSWINSZ, &dims);
#endif
    }
    if (!t.terminal_input.empty()) {
        v.write_bytes(t.terminal_input.data(), t.terminal_input.size());
        t.terminal_input.clear();
    }
    std::string data;
#ifdef _WIN32
    {
        std::lock_guard lock(v.mutex);
        data.swap(v.received);
    }
    bool alive = WaitForSingleObject(v.process, 0) == WAIT_TIMEOUT;
#else
    char buf[8192];
    ssize_t n;
    while (data.size() < 1024 * 1024 && (n = read(v.fd, buf, sizeof(buf))) > 0)
        data.append(buf, static_cast<size_t>(n));
    bool alive = waitpid(v.pid, nullptr, WNOHANG) == 0;
    if (!alive)
        v.pid = -1;
#endif
    if (!data.empty()) {
        vterm_input_write(v.term, data.data(), data.size());
        vterm_screen_flush_damage(v.screen);
        std::string text;
        for (const auto &line : v.history) {
            text += line;
            text += '\n';
        }
        t.terminal_history_rows = static_cast<int>(v.history.size());
        std::vector<char> row(static_cast<size_t>(v.cols) * 16);
        for (int y = 0; y < v.rows; ++y) {
            auto len = vterm_screen_get_text(v.screen, row.data(), row.size(), {y, y + 1, 0, v.cols});
            text.append(row.data(), len);
            text += '\n';
        }
        t.terminal_output = std::move(text);
    }
    VTermPos pos{};
    vterm_state_get_cursorpos(vterm_obtain_state(v.term), &pos);
    t.terminal_cursor_column = pos.col;
    t.terminal_cursor_row = pos.row;
    return alive;
}
} // namespace tpl::platform
