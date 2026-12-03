#include "platform/platform.h"
#include "platform/session.h"
#include "app_info.h"
#include "app/state.h"
#include "ui/theme.h"
#include "ui/workspace.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include <SDL3/SDL.h>
#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <system_error>
#ifdef TPL_TESTING
#include "imgui_test_engine/imgui_te_engine.h"
#include "imgui_test_engine/imgui_te_exporters.h"
void register_app_tests(ImGuiTestEngine *engine, tpl::app::AppState &state);
void capture_test_frame(SDL_Renderer *renderer);
#endif

namespace tpl::platform {

bool open_browser(const std::string &url, std::string &error) {
    if (!url.starts_with("https://")) {
        error = "A secure browser URL is required.";
        return false;
    }
    if (SDL_OpenURL(url.c_str()))
        return true;
    error = SDL_GetError();
    return false;
}

std::filesystem::path path_from_utf8(const std::string &text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::string path_to_utf8(const std::filesystem::path &path) {
    const auto value = path.u8string();
    return std::string(value.begin(), value.end());
}

bool read_file(const std::filesystem::path &path, std::string &content, std::string &error) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        error = "Could not open " + path_to_utf8(path.filename()) + ".";
        return false;
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    content = buffer.str();
    return true;
}

bool write_file(const std::filesystem::path &path, const std::string &content, std::string &error) {
    auto temporary = path;
    temporary += ".tmp";
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        stream.write(content.data(), static_cast<std::streamsize>(content.size()));
        stream.close();
        if (!stream) {
            error = "Could not write " + path_to_utf8(path.filename()) + ". Check that the folder is writable.";
            return false;
        }
    }
    std::error_code failed;
    std::filesystem::rename(temporary, path, failed);
    if (failed) {
        error = "Could not replace " + path_to_utf8(path.filename()) + ": " + failed.message();
        return false;
    }
    return true;
}

namespace {

constexpr const char *kSettingsFile = "settings.ini";
constexpr const char *kLayoutFile = "layout.ini";

float window_content_scale(SDL_Window *window) {
    // ImGui uses logical window coordinates and its SDL backend scales the
    // framebuffer separately. Exclude pixel density to avoid doubling Retina UI.
    const float display_scale = SDL_GetWindowDisplayScale(window);
    const float pixel_density = SDL_GetWindowPixelDensity(window);
    return display_scale > 0 && pixel_density > 0 ? display_scale / pixel_density : 1.0f;
}

// Fonts are read into memory by stream rather than handed to ImGui as a
// path, so the portable folder may sit under a non-ASCII directory.
ImFont *add_font(const std::filesystem::path &file, float size, bool merge_icons) {
    std::ifstream stream(file, std::ios::binary | std::ios::ate);
    if (!stream)
        return nullptr;
    const auto length = stream.tellg();
    if (length <= 0 || length > 16 * 1024 * 1024)
        return nullptr;
    void *data = IM_ALLOC(static_cast<size_t>(length));
    stream.seekg(0);
    stream.read(static_cast<char *>(data), length);
    if (!stream) {
        IM_FREE(data);
        return nullptr;
    }
    ImFontConfig config;
    config.MergeMode = merge_icons;
    config.PixelSnapH = true;
    static const ImWchar icon_ranges[] = {0xe000, 0xf8ff, 0};
    // Material glyphs sit high against Open Sans; nudge them onto the text baseline.
    if (merge_icons) {
        config.GlyphMinAdvanceX = size;
        config.GlyphOffset.y = size * 0.19f;
    }
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(data, static_cast<int>(length), size, &config,
                                                      merge_icons ? icon_ranges : nullptr);
}

bool load_fonts(const std::filesystem::path &base) {
    const auto dir = base / "assets" / "fonts";
    const auto icons = dir / "MaterialIcons-Regular.ttf";
    ui::Fonts fonts;
    // Icons are merged into every proportional face so any label can carry one.
    fonts.regular = add_font(dir / "OpenSans-Regular.ttf", 16.0f, false);
    if (!fonts.regular || !add_font(icons, 16.0f, true))
        return false;
    fonts.bold = add_font(dir / "OpenSans-SemiBold.ttf", 16.0f, false);
    if (!fonts.bold || !add_font(icons, 16.0f, true))
        return false;
    fonts.italic = add_font(dir / "OpenSans-Italic.ttf", 16.0f, false);
    fonts.mono = add_font(dir / "FiraCode-Regular.ttf", 16.0f, false);
    if (!fonts.italic || !fonts.mono || !add_font(icons, 16.0f, true))
        return false;
    ImGui::GetIO().FontDefault = fonts.regular;
    ui::set_fonts(fonts);
    return true;
}

struct Desktop {
    app::AppState state;
    Session session;
    SDL_Window *window = nullptr;
    SDL_Renderer *renderer = nullptr;
    SDL_Texture *gecko = nullptr;
    bool testing = false;
    int smoke_frames = 0;
    int frames = 0;
    int result = 0;
    int title_bar_theme = -1;
    std::chrono::steady_clock::time_point start;
    std::filesystem::path base;
    std::string layout_path;
    app::Settings saved;
#ifdef TPL_TESTING
    ImGuiTestEngine *engine = nullptr;
#endif

    bool init(int argc, char **argv);
    bool frame();
    void persist(bool force);
    int shutdown();
    void fail(const char *title, const std::string &message);
};

void Desktop::fail(const char *title, const std::string &message) {
    std::fprintf(stderr, "%s: %s\n", title, message.c_str());
    if (!testing && !smoke_frames)
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, message.c_str(), window);
}

bool Desktop::init(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        // A few frames then exit: proves the staged folder starts on a clean machine.
        if (arg == "--smoke")
            smoke_frames = 10;
    }
#ifdef TPL_TESTING
    testing = true;
#endif
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fail(APP_DISPLAY_NAME, SDL_GetError());
        return false;
    }
    base = executable_directory();
    session.init(state, base, !testing && !smoke_frames);
    if (!testing && argc == 2 && argv[1][0] != '-') {
        app::Request request;
        request.root = argv[1];
        state.pending = std::move(request);
    }

    // Tests always start from defaults so a developer's own settings cannot
    // make them pass or fail.
    if (!testing) {
        std::string text, error;
        if (read_file(base / kSettingsFile, text, error) && !app::parse_settings(text, state.settings, error))
            state.error = error + " Defaults are in use; the file is rewritten on exit.";
    }
    state.settings.theme = std::clamp(state.settings.theme, 0, ui::theme_count() - 1);
    saved = state.settings;

    state.dpi_scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    if (state.dpi_scale <= 0)
        state.dpi_scale = 1;
    const auto px = [&](int value) { return static_cast<int>(static_cast<float>(value) * state.dpi_scale); };
    window = SDL_CreateWindow(APP_DISPLAY_NAME, px(1280), px(800),
                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
    if (!window) {
        fail(APP_DISPLAY_NAME, SDL_GetError());
        SDL_Quit();
        return false;
    }
    state.dpi_scale = window_content_scale(window);
    SDL_SetWindowMinimumSize(window, 720, 480);
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    renderer = SDL_CreateRenderer(window, nullptr);
    if (!renderer) {
        fail(APP_DISPLAY_NAME, SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return false;
    }
    const auto icon_path = path_to_utf8(base / "assets" / "icons" / "gecko.bmp");
    if (SDL_Surface *icon = SDL_LoadBMP(icon_path.c_str())) {
        SDL_SetWindowIcon(window, icon);
        gecko = SDL_CreateTextureFromSurface(renderer, icon);
        SDL_DestroySurface(icon);
    }
    if (!gecko) {
        fail(APP_DISPLAY_NAME, "Could not load " + icon_path + ": " + SDL_GetError());
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return false;
    }
    host::decorate_window(window);
    // Tests run unthrottled; vsync would make the suite take as long as a person.
    SDL_SetRenderVSync(renderer, testing ? 0 : 1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    // ImGui would otherwise write imgui.ini into the working directory.
    io.IniFilename = nullptr;
    layout_path = path_to_utf8(base / kLayoutFile);
    if (!testing)
        ImGui::LoadIniSettingsFromDisk(layout_path.c_str());
    if (!load_fonts(base)) {
        fail(APP_DISPLAY_NAME, "Fonts are missing from " + path_to_utf8(base / "assets" / "fonts") +
                                   ". Keep the assets folder beside the executable.");
        ImGui::DestroyContext();
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return false;
    }
    ui::apply_appearance_now(state.settings.theme, state.settings.ui_scale, state.dpi_scale);
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);
    app::add_log(state, app::LogEntry::Level::Info,
                 std::string(APP_DISPLAY_NAME) + " " + APP_VERSION + " started");
    app::add_log(state, app::LogEntry::Level::Info, "Running from " + path_to_utf8(base));
    state.status = "Ready";
    SDL_ShowWindow(window);

#ifdef TPL_TESTING
    engine = ImGuiTestEngine_CreateContext();
    auto &test_io = ImGuiTestEngine_GetIO(engine);
    test_io.ConfigRunSpeed = ImGuiTestRunSpeed_Fast;
    test_io.ConfigVerboseLevel = ImGuiTestVerboseLevel_Info;
    test_io.ConfigVerboseLevelOnError = ImGuiTestVerboseLevel_Debug;
    test_io.ConfigLogToTTY = true;
    test_io.ConfigBreakOnError = false;
    // The software cursor would otherwise appear in every screenshot.
    test_io.ConfigMouseDrawCursor = std::getenv("APP_TEST_SCREENSHOTS") == nullptr;
    static std::string report;
    report = path_to_utf8(base / "ui-test-results.xml");
    test_io.ExportResultsFilename = report.c_str();
    test_io.ExportResultsFormat = ImGuiTestEngineExportFormat_JUnitXml;
    ImGuiTestEngine_Start(engine, ImGui::GetCurrentContext());
    register_app_tests(engine, state);
    ImGuiTestEngine_QueueTests(engine, ImGuiTestGroup_Tests);
#endif
    start = std::chrono::steady_clock::now();
    return true;
}

void Desktop::persist(bool force) {
    if (testing || smoke_frames)
        return;
    ImGuiIO &io = ImGui::GetIO();
    if (io.WantSaveIniSettings || force) {
        ImGui::SaveIniSettingsToDisk(layout_path.c_str());
        io.WantSaveIniSettings = false;
    }
    // Written as soon as it changes so a crash does not lose the user's choice.
    if (state.settings != saved || force) {
        std::string error;
        if (!write_file(base / kSettingsFile, app::serialize_settings(state.settings), error))
            app::add_log(state, app::LogEntry::Level::Warning, error);
        saved = state.settings;
    }
}

bool Desktop::frame() {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_USER && event.user.code == 0x4753 && event.user.data1) {
            if (state.dialog)
                state.input = static_cast<const char *>(event.user.data1);
            SDL_free(event.user.data1);
        }
        if (event.type == SDL_EVENT_DROP_FILE && event.drop.data && !state.busy) {
            app::Request request;
            request.root = event.drop.data;
            state.pending = std::move(request);
        }
        if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED && state.tab() && !state.busy && !state.dialog &&
            !testing) {
            app::Request request;
            request.root = state.tab()->repo.root;
            request.depth = state.tab()->depth;
            state.pending = std::move(request);
        }
        if (event.type == SDL_EVENT_QUIT)
            state.quit_requested = true;
        if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(window))
            state.quit_requested = true;
        if (event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED)
            state.dpi_scale = window_content_scale(window);
    }
    // Theme and scale changes requested during the last frame land here,
    // between frames, where replacing the style is safe.
    session.tick(state, window);
    ui::pump_appearance(state.settings.theme, state.settings.ui_scale, state.dpi_scale);
    if (title_bar_theme != ui::current_theme()) {
        title_bar_theme = ui::current_theme();
        host::set_dark_title_bar(window, ui::theme_at(title_bar_theme).dark);
    }
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    ui::draw_workspace(state, reinterpret_cast<ImTextureID>(gecko));
    ImGui::Render();
    const ImGuiIO &io = ImGui::GetIO();
    SDL_SetRenderScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    const ImVec4 clear = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
    SDL_SetRenderDrawColorFloat(renderer, clear.x, clear.y, clear.z, 1.0f);
    SDL_RenderClear(renderer);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
#ifdef TPL_TESTING
    capture_test_frame(renderer);
#endif
    SDL_RenderPresent(renderer);
    ++frames;
    if (smoke_frames && frames >= smoke_frames) {
        std::printf("%s smoke run: %d frames rendered\n", APP_NAME, frames);
        return false;
    }
#ifdef TPL_TESTING
    ImGuiTestEngine_PostSwap(engine);
    if (frames > 5 && ImGuiTestEngine_IsTestQueueEmpty(engine)) {
        int total = 0, succeeded = 0;
        ImGuiTestEngine_GetResult(engine, total, succeeded);
        result = total > 0 && total == succeeded ? 0 : 1;
        std::printf("%s UI tests: %d/%d passed\n", APP_NAME, succeeded, total);
        return false;
    }
#endif
    if (testing && std::chrono::steady_clock::now() - start > std::chrono::seconds(150)) {
        std::printf("%s UI tests: timed out\n", APP_NAME);
        result = 2;
        return false;
    }
    persist(false);
    // A minimized window still pumps events but has nothing worth drawing at 60 Hz.
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)
        SDL_Delay(30);
    // Under test, Exit is checked through state; the binary ends when the queue drains.
    if (!testing && !state.discard_on_exit && state.quit_requested &&
        std::any_of(state.tabs.begin(), state.tabs.end(),
                    [](auto &t) { return t.editor_text != t.editor_saved; })) {
        state.quit_requested = false;
        state.confirm_exit = true;
    }
    return testing || !state.quit_requested;
}

int Desktop::shutdown() {
#ifdef TPL_TESTING
    ImGuiTestEngine_Stop(engine);
#endif
    persist(true);
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
#ifdef TPL_TESTING
    ImGuiTestEngine_DestroyContext(engine);
#endif
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}

} // namespace

int run(int argc, char **argv) {
    SDL_SetMainReady();
    SDL_SetAppMetadata(APP_DISPLAY_NAME, APP_VERSION, nullptr);
    Desktop desktop;
    if (!desktop.init(argc, argv))
        return 1;
    while (desktop.frame()) {
    }
    return desktop.shutdown();
}

} // namespace tpl::platform
