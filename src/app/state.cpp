#include "app/state.h"
#include <algorithm>
#include <charconv>
#include <cmath>

namespace tpl::app {

float clamp_scale(float scale) {
    if (!std::isfinite(scale) || scale <= 0.0f) return 1.0f;
    return std::clamp(scale, kMinScale, kMaxScale);
}

float step_scale(float scale, int direction) {
    const float steps = std::round(clamp_scale(scale) / kScaleStep) + static_cast<float>(direction);
    return clamp_scale(steps * kScaleStep);
}

int scale_percent(float scale) { return static_cast<int>(std::lround(clamp_scale(scale) * 100.0f)); }

std::string serialize_settings(const Settings& s) {
    std::string out;
    out += "theme=" + std::to_string(s.theme) + "\n";
    // Stored as a whole percentage so the file round-trips exactly.
    out += "ui_scale_percent=" + std::to_string(scale_percent(s.ui_scale)) + "\n";
    out += std::string("show_home=") + (s.show_home ? "1" : "0") + "\n";
    out += std::string("show_inspector=") + (s.show_inspector ? "1" : "0") + "\n";
    out += std::string("show_log=") + (s.show_log ? "1" : "0") + "\n";
    out += std::string("auto_stash=")+(s.auto_stash?"1\n":"0\n");
    out += std::string("auto_fetch=")+(s.auto_fetch?"1\n":"0\n");
    return out;
}

namespace {
std::string_view trim(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) text.remove_suffix(1);
    return text;
}

bool parse_int(std::string_view text, int& value) {
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

bool parse_bool(std::string_view text, bool& value) {
    if (text == "1" || text == "true") { value = true; return true; }
    if (text == "0" || text == "false") { value = false; return true; }
    return false;
}
}

bool parse_settings(std::string_view text, Settings& out, std::string& error) {
    Settings parsed = out;
    int line_number = 0;
    while (!text.empty()) {
        const size_t end = text.find('\n');
        const std::string_view line = trim(text.substr(0, end));
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        ++line_number;
        if (line.empty() || line.front() == '#') continue;
        const size_t equals = line.find('=');
        const auto fail = [&](const char* why) {
            error = "Settings line " + std::to_string(line_number) + ": " + why;
            return false;
        };
        if (equals == std::string_view::npos) return fail("expected key=value.");
        const std::string_view key = trim(line.substr(0, equals));
        const std::string_view value = trim(line.substr(equals + 1));
        if (key == "theme") {
            if (!parse_int(value, parsed.theme) || parsed.theme < 0) return fail("theme must be a non-negative whole number.");
        } else if (key == "ui_scale_percent") {
            int percent = 0;
            if (!parse_int(value, percent)) return fail("ui_scale_percent must be a whole number.");
            parsed.ui_scale = clamp_scale(static_cast<float>(percent) / 100.0f);
        } else if(key=="auto_stash") {
            if(!parse_bool(value,parsed.auto_stash))return fail("auto_stash must be 0 or 1.");
        } else if(key=="auto_fetch") {
            if(!parse_bool(value,parsed.auto_fetch))return fail("auto_fetch must be 0 or 1.");
        } else if (key == "show_home") {
            if (!parse_bool(value, parsed.show_home)) return fail("show_home must be 0 or 1.");
        } else if (key == "show_inspector") {
            if (!parse_bool(value, parsed.show_inspector)) return fail("show_inspector must be 0 or 1.");
        } else if (key == "show_log") {
            if (!parse_bool(value, parsed.show_log)) return fail("show_log must be 0 or 1.");
        }
    }
    out = parsed;
    return true;
}

void add_log(AppState& state, LogEntry::Level level, std::string text) {
    state.log.push_back({level, std::move(text)});
    if (state.log.size() > kLogLimit) state.log.erase(state.log.begin(), state.log.begin() + static_cast<std::ptrdiff_t>(state.log.size() - kLogLimit));
}

void set_theme(AppState& state, int theme, int theme_count) {
    if (theme_count <= 0) return;
    state.settings.theme = std::clamp(theme, 0, theme_count - 1);
}

void apply(AppState& state, Command command) {
    Settings& s = state.settings;
    switch (command) {
    case Command::None: break;
    case Command::Quit: state.quit_requested = true; break;
    case Command::ShowAbout: state.about_requested = true; break;
    case Command::ZoomIn: s.ui_scale = step_scale(s.ui_scale, +1); break;
    case Command::ZoomOut: s.ui_scale = step_scale(s.ui_scale, -1); break;
    case Command::ZoomReset: s.ui_scale = 1.0f; break;
    case Command::ResetLayout:
        state.reset_layout_requested = true;
        s.show_home = s.show_inspector = s.show_log = true;
        break;
    case Command::ClearLog: state.log.clear(); break;
    }
    if (command == Command::ZoomIn || command == Command::ZoomOut || command == Command::ZoomReset)
        state.status = "Interface scale " + std::to_string(scale_percent(s.ui_scale)) + "%";
}

}
