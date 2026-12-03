#include "platform/session.h"
#include "app_info.h"
#include "platform/git_internal.h"
#include "platform/platform.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <sstream>
#include <iomanip>

namespace tpl::platform {
namespace {
void SDLCALL folder_result(void *, const char *const *files, int) {
    if (!files || !*files)
        return;
    SDL_Event event{};
    event.type = SDL_EVENT_USER;
    event.user.code = 0x4753;
    event.user.data1 = SDL_strdup(files[0]);
    if (!SDL_PushEvent(&event))
        SDL_free(event.user.data1);
}
std::filesystem::path editable_path(const app::Tab &tab, const std::string &name) {
    const auto root = std::filesystem::canonical(path_from_utf8(tab.repo.root));
    const auto file = std::filesystem::canonical(root / path_from_utf8(name));
    const auto relative = file.lexically_relative(root);
    if (relative.empty() || *relative.begin() == ".." || relative.is_absolute() ||
        !std::filesystem::is_regular_file(file))
        throw std::runtime_error("Choose a regular file inside the working tree.");
    for (const auto &part : relative)
        if (SDL_strcasecmp(path_to_utf8(part).c_str(), ".git") == 0)
            throw std::runtime_error("Repository metadata cannot be edited here.");
    return file;
}
} // namespace
void Session::init(app::AppState &s, std::filesystem::path directory, bool persist) {
    if (!persist)
        return;
    base = std::move(directory);
    std::error_code ec;
    s.vault_exists = std::filesystem::exists(base / "accounts.vault", ec);
    std::string data, error;
    if (read_file(base / "recent.txt", data, error)) {
        std::istringstream in(data);
        std::string p;
        while (s.recent.size() < 12 && in >> std::quoted(p))
            if (!p.empty())
                s.recent.push_back(p);
        saved_recent = s.recent;
    }
}
void Session::tick(app::AppState &s, SDL_Window *window) {
    auto save_vault = [&]() {
        std::string bytes;
        if (!account_vault(true, s.vault_password, s.accounts, bytes, s.error) ||
            !write_file(base / "accounts.vault", bytes, s.error))
            return false;
        s.vault_exists = s.vault_unlocked = true;
        return true;
    };
    if (s.vault_requested) {
        s.vault_requested = false;
        if (s.vault_exists && !s.vault_unlocked) {
            std::string bytes;
            if (read_file(base / "accounts.vault", bytes, s.error)) {
                std::vector<app::HostAccount> restored;
                if (account_vault(false, s.vault_password, restored, bytes, s.error)) {
                    for (auto &a : restored)
                        if (std::none_of(s.accounts.begin(), s.accounts.end(),
                                         [&](auto &b) { return a.origin == b.origin && a.login == b.login; }))
                            s.accounts.push_back(std::move(a));
                    s.vault_unlocked = true;
                }
            }
        } else if (!base.empty())
            save_vault();
    }
    if (host_job.valid() && host_job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        auto result = host_job.get();
        auto it = std::find_if(s.tabs.begin(), s.tabs.end(), [&](auto &t) { return t.repo.root == host_root; });
        if (it != s.tabs.end()) {
            bool open = it->hosting.open;
            it->hosting = std::move(result.state);
            it->hosting.busy = false;
            it->hosting.open = open;
            if (result.save_account) {
                auto account = std::find_if(s.accounts.begin(), s.accounts.end(), [&](auto &a) {
                    return a.origin == result.account.origin && a.login == result.account.login;
                });
                if (account == s.accounts.end()) {
                    s.accounts.emplace_back();
                    account = s.accounts.end() - 1;
                }
                *account = std::move(result.account);
                if (s.vault_unlocked)
                    save_vault();
                it->hosting.account = static_cast<int>(account - s.accounts.begin());
            }
        }
        if (!result.error.empty())
            s.error = result.error;
    }
    if (auto *tab = s.tab(); tab && !host_job.valid()) {
        auto &h = tab->hosting;
        const auto now =
            std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
                .count();
        if (h.open && h.waiting && now >= h.poll_at)
            h.request = app::HostAction::Poll;
        if (h.request != app::HostAction::Idle) {
            app::HostAccount account;
            if (h.account >= 0 && h.account < static_cast<int>(s.accounts.size()))
                account = s.accounts[h.account];
            h.busy = true;
            host_root = tab->repo.root;
            host_job = std::async(std::launch::async, host_request, h, std::move(account));
            h.request = app::HostAction::Idle;
        }
    }
    std::erase_if(terminals, [&](const auto &entry) {
        return std::none_of(s.tabs.begin(), s.tabs.end(),
                            [&](const auto &t) { return t.repo.root == entry.first && t.terminal_open; });
    });
    for (auto &t : s.tabs) {
        if (!t.terminal_open) {
            t.terminal_running = false;
            continue;
        }
        auto &shell = terminals[t.repo.root];
        if (!shell) {
            shell = std::make_unique<Terminal>();
            t.terminal_running = shell->start(t, s.error);
            if (!t.terminal_running) {
                t.terminal_open = false;
                continue;
            }
        }
        if (t.terminal_running)
            t.terminal_running = shell->pump(t);
    }
    if (s.browse) {
        s.browse = false;
        SDL_ShowOpenFolderDialog(folder_result, nullptr, window, nullptr, false);
    }
    if (job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        Result result = job.get();
        s.busy = false;
        if (!result.error.empty()) {
            if (result.background)
                app::add_log(s, app::LogEntry::Level::Warning, result.error);
            else {
                s.error = result.error;
                s.status = "Repository operation failed";
            }
        }
        if (!result.snapshot.root.empty()) {
            auto it = std::find_if(s.tabs.begin(), s.tabs.end(),
                                   [&](const auto &t) { return t.repo.root == result.snapshot.root; });
            if (result.background && it == s.tabs.end())
                return;
            if (it == s.tabs.end()) {
                s.tabs.emplace_back();
                it = s.tabs.end() - 1;
            }
            if (!result.background)
                s.active = static_cast<int>(it - s.tabs.begin());
            auto old_behind = it->repo.behind;
            it->repo = std::move(result.snapshot);
            it->files_loaded = false;
            it->details_key.clear();
            if (result.applied && (result.action == app::Action::Commit || result.action == app::Action::Amend))
                it->message.clear();
            if (!it->path.empty() && it->selected.empty() &&
                std::none_of(it->repo.changes.begin(), it->repo.changes.end(),
                             [&](const auto &c) { return c.path == it->path && c.staged == it->staged; }))
                it->path.clear();
            if (result.error.empty() && (!result.background || &*it == s.tab())) {
                s.status = it->repo.name + "   /   " + it->repo.branch;
                if (it->repo.ahead || it->repo.behind)
                    s.status +=
                        "    ↑ " + std::to_string(it->repo.ahead) + "   ↓ " + std::to_string(it->repo.behind);
            }
            if (it->repo.behind > old_behind)
                app::add_log(s, app::LogEntry::Level::Info, "Incoming commits on " + it->repo.branch);
            if (result.applied && !result.background)
                app::add_log(s, app::LogEntry::Level::Success, s.status);
            std::erase(s.recent, it->repo.root);
            s.recent.insert(s.recent.begin(), it->repo.root);
            if (s.recent.size() > 12)
                s.recent.resize(12);
        }
    }
    auto *active = s.tab();
    auto tick = SDL_GetTicks();
    if (!base.empty() && active && !s.dialog && !s.pending && !job.valid() && tick >= next_refresh) {
        app::Request q;
        q.root = active->repo.root;
        q.depth = active->depth;
        q.background = true;
        if (s.settings.auto_fetch && !active->repo.remotes.empty() && tick >= next_fetch) {
            q.action = app::Action::Fetch;
            q.value = active->repo.remotes.front().name;
            next_fetch = tick + 300000;
        }
        s.pending = std::move(q);
    }
    if (s.pending && !job.valid()) {
        auto q = std::move(*s.pending);
        s.pending.reset();
        s.busy = !q.background;
        q.auto_stash = s.settings.auto_stash;
        next_refresh = tick + 10000;
        if (auto *t = s.tab(); t && t->repo.root == q.root) {
            q.history_path = t->history_path;
            if (!q.background) {
                q.signing_key = t->signing_key;
                q.passphrase = t->passphrase;
            }
        }
        bool transfer = q.action == app::Action::Clone || q.action == app::Action::Fetch ||
                        q.action == app::Action::Pull || q.action == app::Action::Push ||
                        q.action == app::Action::PushTag;
        if (transfer && q.token.empty()) {
            std::string url = q.action == app::Action::Clone ? q.value : "";
            if (auto *t = s.tab(); t && q.action != app::Action::Clone)
                for (const auto &remote : t->repo.remotes)
                    if (remote.name == q.value)
                        url = remote.id;
            app::HostProject project;
            if (app::parse_remote(url, project)) {
                const app::HostAccount *account = nullptr;
                if (auto *t = s.tab();
                    t && t->hosting.account >= 0 && t->hosting.account < static_cast<int>(s.accounts.size())) {
                    auto &candidate = s.accounts[t->hosting.account];
                    if (candidate.origin == project.origin)
                        account = &candidate;
                }
                if (account) {
                    q.username = account->login;
                    q.token = account->token;
                    q.credential_origin = account->origin;
                }
            }
        }
        if (!q.background)
            s.status = "Reading repository…";
        job = std::async(std::launch::async, [q = std::move(q)] {
            Result result;
            result.background = q.background;
            result.action = q.action;
            result.root = q.root;
            result.applied = execute(q, result.snapshot, result.error);
            if (!result.applied && q.action != app::Action::Refresh && q.action != app::Action::Init &&
                q.action != app::Action::Clone) {
                // Merge and rebase can leave a useful conflict state even on failure.
                std::string ignored;
                app::Request refresh;
                refresh.root = q.root;
                refresh.depth = q.depth;
                execute(refresh, result.snapshot, ignored);
            }
            return result;
        });
    }
    if (!base.empty() && saved_recent != s.recent) {
        std::ostringstream out;
        for (const auto &p : s.recent)
            out << std::quoted(p) << '\n';
        std::string error;
        if (!write_file(base / "recent.txt", out.str(), error))
            app::add_log(s, app::LogEntry::Level::Warning, error);
        saved_recent = s.recent;
    }
}
bool list_files(app::Tab &t, std::string &error) {
    try {
        git::Runtime runtime;
        auto r = git::open(t.repo.root);
        auto i = git::index(r);
        std::vector<std::string> paths;
        for (size_t n = 0; n < git_index_entrycount(i); ++n)
            paths.emplace_back(git_index_get_byindex(i, n)->path);
        for (const auto &c : t.repo.changes)
            if (!c.staged && c.status == 'A')
                paths.push_back(c.path);
        std::sort(paths.begin(), paths.end());
        paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
        t.files = std::move(paths);
        t.files_loaded = true;
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}
bool edit_file(app::Tab &t, const std::string &name, std::string &error) {
    try {
        if (t.editor_text != t.editor_saved && t.editor_path != name)
            throw std::runtime_error("Save or discard the open edit before opening another file.");
        if (t.editor_path == name)
            return true;
        auto p = editable_path(t, name);
        if (std::filesystem::file_size(p) > 8 * 1024 * 1024)
            throw std::runtime_error("The text editor accepts files up to 8 MiB.");
        std::string content;
        if (!read_file(p, content, error))
            return false;
        if (content.find('\0') != content.npos)
            throw std::runtime_error("This is a binary file.");
        t.editor_path = name;
        t.editor_text = t.editor_saved = std::move(content);
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}
bool save_file(app::Tab &t, std::string &error) {
    try {
        auto p = editable_path(t, t.editor_path);
        std::string current;
        if (!read_file(p, current, error))
            return false;
        if (current != t.editor_saved)
            throw std::runtime_error("The file changed on disk. Copy your edit before reloading.");
        // Keep the original file permissions when replacing the working copy.
        auto temporary = p;
        temporary += "." APP_NAME "-" + std::to_string(SDL_GetPerformanceCounter()) + ".tmp";
        if (!write_file(temporary, t.editor_text, error))
            return false;
        std::filesystem::permissions(temporary, std::filesystem::status(p).permissions());
        std::error_code ec;
        std::filesystem::rename(temporary, p, ec);
        if (ec) {
            std::filesystem::remove(temporary);
            throw std::runtime_error(ec.message());
        }
        t.editor_saved = t.editor_text;
        t.details_key.clear();
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}
} // namespace tpl::platform
