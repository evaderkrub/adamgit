// Console tests for application state: no window, no ImGui.
#include "app/state.h"
#include <cmath>
#include <cstdio>
#include <string>

using namespace tpl::app;

static int failures = 0;
#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #condition);   \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

static void scale_rules() {
    CHECK(near(clamp_scale(1.0f), 1.0f));
    CHECK(near(clamp_scale(0.1f), kMinScale));
    CHECK(near(clamp_scale(9.0f), kMaxScale));
    CHECK(near(clamp_scale(NAN), 1.0f));
    CHECK(near(clamp_scale(-2.0f), 1.0f));
    CHECK(near(step_scale(1.0f, +1), 1.1f));
    CHECK(near(step_scale(1.0f, -1), 0.9f));
    CHECK(near(step_scale(kMaxScale, +1), kMaxScale));
    CHECK(near(step_scale(kMinScale, -1), kMinScale));
    // Off-grid values snap onto the step grid instead of drifting.
    CHECK(near(step_scale(1.23f, +1), 1.3f));
    float scale = 1.0f;
    for (int i = 0; i < 7; ++i) scale = step_scale(scale, +1);
    for (int i = 0; i < 7; ++i) scale = step_scale(scale, -1);
    CHECK(scale_percent(scale) == 100);
    CHECK(scale_percent(1.25f) == 125);
}

static void settings_round_trip() {
    Settings original;
    original.theme = 3;
    original.ui_scale = 1.5f;
    original.show_log = false;
    Settings loaded;
    std::string error;
    CHECK(parse_settings(serialize_settings(original), loaded, error));
    CHECK(error.empty());
    CHECK(loaded == original);
}

static void settings_tolerates_comments_unknown_keys_and_crlf() {
    Settings loaded;
    std::string error;
    CHECK(parse_settings("# saved by a newer build\r\ntheme = 2\r\nfuture_option=7\r\n\r\nshow_home=false\r\n", loaded, error));
    CHECK(loaded.theme == 2 && !loaded.show_home && loaded.show_inspector);
}

static void settings_rejects_bad_values_without_partial_apply() {
    Settings loaded;
    loaded.theme = 1;
    std::string error;
    CHECK(!parse_settings("theme=4\nui_scale_percent=big\n", loaded, error));
    CHECK(loaded.theme == 1); // the good first line must not have been applied
    CHECK(error.find("line 2") != std::string::npos);
    error.clear();
    CHECK(!parse_settings("theme=-1\n", loaded, error));
    CHECK(!parse_settings("no equals sign\n", loaded, error));
    CHECK(!parse_settings("show_log=maybe\n", loaded, error));
    // Out-of-range scale is clamped, not rejected: it is a valid number.
    CHECK(parse_settings("ui_scale_percent=900\n", loaded, error));
    CHECK(near(loaded.ui_scale, kMaxScale));
}

static void commands() {
    AppState state;
    apply(state, Command::ZoomIn);
    CHECK(near(state.settings.ui_scale, 1.1f));
    CHECK(state.status == "Interface scale 110%");
    apply(state, Command::ZoomReset);
    CHECK(near(state.settings.ui_scale, 1.0f));
    apply(state, Command::ShowAbout);
    CHECK(state.about_requested);
    state.settings.show_log = false;
    apply(state, Command::ResetLayout);
    CHECK(state.reset_layout_requested && state.settings.show_log);
    apply(state, Command::Quit);
    CHECK(state.quit_requested);
    set_theme(state, 99, 5);
    CHECK(state.settings.theme == 4);
    set_theme(state, -3, 5);
    CHECK(state.settings.theme == 0);
}

static void log_is_bounded() {
    AppState state;
    for (size_t i = 0; i < kLogLimit + 25; ++i) add_log(state, LogEntry::Level::Info, std::to_string(i));
    CHECK(state.log.size() == kLogLimit);
    CHECK(state.log.front().text == "25"); // oldest dropped first
    apply(state, Command::ClearLog);
    CHECK(state.log.empty());
}

int main() {
    scale_rules();
    settings_round_trip();
    settings_tolerates_comments_unknown_keys_and_crlf();
    settings_rejects_bad_values_without_partial_apply();
    commands();
    log_is_bounded();
    std::printf(failures ? "model tests: %d failure(s)\n" : "model tests: all passed\n", failures);
    return failures ? 1 : 0;
}
