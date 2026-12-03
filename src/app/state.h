// Application state. Plain structs and free functions with no window or
// ImGui dependency, so every rule here is testable from a console binary.
#pragma once
#include "app/repository.h"
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tpl::app {

// User zoom range. 70% is the smallest size at which the default font stays
// legible; 200% is where a 1080p screen stops fitting the default layout.
constexpr float kMinScale = 0.7f;
constexpr float kMaxScale = 2.0f;
constexpr float kScaleStep = 0.1f;

float clamp_scale(float scale);
// Moves one step up (+1) or down (-1) and snaps to the step grid, so repeated
// zooming never drifts into values like 1.2999999.
float step_scale(float scale, int direction);
int scale_percent(float scale);

// Everything that survives a restart. Written beside the executable so the
// staged folder carries its own settings when it is copied.
struct Settings {
    int theme = 0;
    float ui_scale = 1.0f;
    bool auto_stash = true, auto_fetch = false;
    bool show_home = true;
    bool show_inspector = true;
    bool show_log = true;
    bool operator==(const Settings &) const = default;
};

std::string serialize_settings(const Settings &settings);
// key=value lines. Unknown keys are skipped so an older build can read a newer
// file. A malformed value fails the whole parse and leaves `out` untouched,
// because a half-applied settings file is harder to diagnose than defaults.
bool parse_settings(std::string_view text, Settings &out, std::string &error);

enum class Command {
    None,
    Quit,
    ShowAbout,
    ZoomIn,
    ZoomOut,
    ZoomReset,
    ResetLayout,
    ClearLog,
};

struct LogEntry {
    enum class Level { Info, Success, Warning, Error };
    Level level = Level::Info;
    std::string text;
};

struct AppState {
    Settings settings;
    float dpi_scale = 1.0f; // monitor content scale, separate from user zoom

    // One-shot requests the interface consumes on its next frame.
    bool about_requested = false;
    bool reset_layout_requested = false;
    bool quit_requested = false;

    std::string error;  // shown in a modal until dismissed
    std::string status; // one line in the status bar
    std::vector<LogEntry> log;
    std::vector<Tab> tabs;
    std::vector<HostAccount> accounts;
    bool vault_exists = false, vault_unlocked = false, vault_requested = false;
    std::string vault_password;
    std::vector<std::string> recent;
    int active = -1;
    bool busy = false, browse = false, show_activity = false;
    std::optional<Request> pending;
    std::optional<Action> dialog;
    std::string dialog_title, input, extra, user, secret;
    std::string open_folder;
    bool focus_dialog = false, search_open = false, confirm_exit = false, discard_on_exit = false;
    std::string search;
    Tab *tab() { return active >= 0 && active < static_cast<int>(tabs.size()) ? &tabs[active] : nullptr; }
};

void apply(AppState &state, Command command);
void set_theme(AppState &state, int theme, int theme_count);
void add_log(AppState &state, LogEntry::Level level, std::string text);

// Oldest entries are dropped beyond this so a chatty session cannot grow without bound.
constexpr size_t kLogLimit = 500;

} // namespace tpl::app
