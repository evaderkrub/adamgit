#pragma once
#include "app/state.h"
#include <future>
#include <map>
#include "platform/terminal.h"
#include "platform/hosting.h"
#include <filesystem>
struct SDL_Window;
namespace tpl::platform {
class Session {
    struct Result {
        app::Snapshot snapshot;
        std::string error, root;
        app::Action action = app::Action::Refresh;
        bool applied = false, background = false;
    };
    std::future<Result> job;
    std::future<HostResult> host_job;
    std::string host_root;
    uint64_t next_refresh = 0, next_fetch = 0;
    std::map<std::string, std::unique_ptr<Terminal>> terminals;
    std::vector<std::string> saved_recent;
    std::filesystem::path base;

  public:
    void init(app::AppState &state, std::filesystem::path directory, bool persist);
    void tick(app::AppState &state, SDL_Window *window);
};
bool list_files(app::Tab &tab, std::string &error);
bool edit_file(app::Tab &tab, const std::string &file, std::string &error);
bool save_file(app::Tab &tab, std::string &error);
} // namespace tpl::platform
