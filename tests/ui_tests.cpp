// End-to-end tests: the real application, driven through its widgets by the
// Dear ImGui test engine.
#include "app/state.h"
#include "ui/theme.h"
#include "ui/workspace.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_test_engine/imgui_te_context.h"
#include "imgui_test_engine/imgui_te_engine.h"
#include <SDL3/SDL.h>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string>

using namespace tpl;

static std::string screenshot_request;
static bool screenshot_saved = false;
void capture_test_frame(SDL_Renderer* renderer) {
    if (screenshot_request.empty()) return;
    SDL_Surface* surface = SDL_RenderReadPixels(renderer, nullptr);
    screenshot_saved = surface && SDL_SaveBMP(surface, screenshot_request.c_str());
    SDL_DestroySurface(surface);
    screenshot_request.clear();
}

// Screenshots are opt-in: set APP_TEST_SCREENSHOTS to a folder to review the UI by eye.
static void capture(ImGuiTestContext* ctx, const char* name) {
    const char* folder = std::getenv("APP_TEST_SCREENSHOTS");
    if (!folder) return;
    std::filesystem::create_directories(folder);
    screenshot_request = (std::filesystem::path(folder) / (std::string(name) + ".bmp")).string();
    screenshot_saved = false;
    ctx->Yield(3);
    IM_CHECK(screenshot_saved);
}

static app::AppState& state(ImGuiTestContext* ctx) { return *static_cast<app::AppState*>(ctx->Test->UserData); }

static bool visible(const char* name) {
    const ImGuiWindow* window = ImGui::FindWindowByName(name);
    return window && window->WasActive && !window->Hidden;
}

static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

// Every test starts from the same defaults whatever the previous one left behind.
static void reset(ImGuiTestContext* ctx) {
    app::AppState& s = state(ctx);
    ctx->PopupCloseAll();
    s.settings = app::Settings{};
    s.error.clear();
    s.clicks = 0;
    s.quit_requested = false;
    s.reset_layout_requested = true;
    ctx->Yield(3);
}

void register_app_tests(ImGuiTestEngine* engine, app::AppState& shared) {
    const auto add = [&](const char* name, void (*fn)(ImGuiTestContext*)) {
        ImGuiTest* test = IM_REGISTER_TEST(engine, "app", name);
        test->UserData = &shared;
        test->TestFunc = fn;
    };

    add("workspace_opens_with_all_panels", [](ImGuiTestContext* ctx) {
        reset(ctx);
        IM_CHECK(visible(ui::kHomeWindow));
        IM_CHECK(visible(ui::kInspectorWindow));
        IM_CHECK(visible(ui::kLogWindow));
        const ui::Fonts& f = ui::fonts();
        IM_CHECK(f.regular && f.bold && f.italic && f.mono);
        // The three panels share one dockspace rather than floating.
        IM_CHECK(ImGui::FindWindowByName(ui::kHomeWindow)->DockNode != nullptr);
        IM_CHECK(ImGui::FindWindowByName(ui::kLogWindow)->DockNode != nullptr);
        capture(ctx, "01-workspace");
    });

    add("button_updates_state_and_log", [](ImGuiTestContext* ctx) {
        reset(ctx);
        app::AppState& s = state(ctx);
        const size_t before = s.log.size();
        ctx->SetRef(ui::kHomeWindow);
        ctx->ItemClick("**/###Say hello");
        ctx->ItemClick("**/###Say hello");
        IM_CHECK_EQ(s.clicks, 2);
        IM_CHECK_EQ(s.log.size(), before + 2);
        IM_CHECK(s.log.back().text == "Hello #2");
        IM_CHECK(s.status == "Said hello 2 times");
    });

    add("about_box_is_modal", [](ImGuiTestContext* ctx) {
        reset(ctx);
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("Help/###About");
        ctx->Yield(2);
        ImGuiWindow* about = ImGui::FindWindowByName(ui::kAboutPopup);
        IM_CHECK(about != nullptr && about->Active);
        IM_CHECK((about->Flags & ImGuiWindowFlags_Modal) != 0);
        IM_CHECK(ImGui::GetTopMostPopupModal() == about);
        capture(ctx, "02-about");
        // While it is open the rest of the interface must not take clicks.
        // Moving over Home and clicking proves it: the modal keeps hover and the click does nothing.
        const int clicks = state(ctx).clicks;
        ImGuiWindow* home = ImGui::FindWindowByName(ui::kHomeWindow);
        ctx->MouseMoveToPos(ImVec2(home->Pos.x + 30, home->Pos.y + home->Size.y - 30));
        ctx->Yield(2);
        IM_CHECK(ImGui::GetCurrentContext()->HoveredWindow != home);
        ctx->MouseClick(0);
        ctx->Yield(2);
        IM_CHECK(ImGui::GetTopMostPopupModal() == about);
        IM_CHECK_EQ(state(ctx).clicks, clicks);
        ctx->SetRef(ui::kAboutPopup);
        ctx->ItemClick("Close");
        ctx->Yield(2);
        IM_CHECK(ImGui::GetTopMostPopupModal() == nullptr);
        // F1 opens it too, and Escape closes it.
        ctx->KeyPress(ImGuiKey_F1);
        ctx->Yield(2);
        IM_CHECK(ImGui::GetTopMostPopupModal() == ImGui::FindWindowByName(ui::kAboutPopup));
        ctx->KeyPress(ImGuiKey_Escape);
        ctx->Yield(2);
        IM_CHECK(ImGui::GetTopMostPopupModal() == nullptr);
    });

    add("interface_scales_from_menu_keys_and_slider_buttons", [](ImGuiTestContext* ctx) {
        reset(ctx);
        app::AppState& s = state(ctx);
        const float base_font = ImGui::GetFontSize();
        const float base_padding = ImGui::GetStyle().FramePadding.x;
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("View/###Interface scale/150%");
        ctx->Yield(3);
        IM_CHECK(near(s.settings.ui_scale, 1.5f));
        // The live style follows the setting: fonts and metrics both grow.
        IM_CHECK(near(ImGui::GetStyle().FontScaleMain, 1.5f));
        IM_CHECK(ImGui::GetFontSize() > base_font * 1.4f);
        IM_CHECK(ImGui::GetStyle().FramePadding.x > base_padding * 1.4f);
        capture(ctx, "03-scaled");
        ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Minus);
        IM_CHECK(near(s.settings.ui_scale, 1.4f));
        ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Equal);
        ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Equal);
        IM_CHECK(near(s.settings.ui_scale, 1.6f));
        ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_0);
        IM_CHECK(near(s.settings.ui_scale, 1.0f));
        ctx->SetRef(ui::kInspectorWindow);
        ctx->ItemClick("**/###Scale up");
        IM_CHECK(near(s.settings.ui_scale, 1.1f));
        ctx->ItemClick("**/###Scale down");
        ctx->ItemClick("**/###Scale down");
        IM_CHECK(near(s.settings.ui_scale, 0.9f));
        ctx->Yield(3);
        IM_CHECK(near(ImGui::GetStyle().FontScaleMain, 0.9f));
    });

    add("theme_changes_from_menu_and_inspector", [](ImGuiTestContext* ctx) {
        reset(ctx);
        app::AppState& s = state(ctx);
        const ImVec4 dark_bg = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("View/###Theme/Light");
        ctx->Yield(3);
        const int light = ui::theme_index_by_name("Light");
        IM_CHECK_EQ(s.settings.theme, light);
        IM_CHECK_EQ(ui::current_theme(), light);
        IM_CHECK(ImGui::GetStyle().Colors[ImGuiCol_WindowBg].x > dark_bg.x + 0.5f);
        capture(ctx, "04-light");
        ctx->SetRef(ui::kInspectorWindow);
        ctx->ItemClick("**/##theme-Nord");
        ctx->Yield(3);
        IM_CHECK_EQ(ui::current_theme(), ui::theme_index_by_name("Nord"));
        // Re-applying the same theme every frame would be wasted work.
        const unsigned applies = ui::apply_count_for_tests();
        ctx->Yield(5);
        IM_CHECK_EQ(ui::apply_count_for_tests(), applies);
    });

    add("panels_toggle_and_layout_resets", [](ImGuiTestContext* ctx) {
        reset(ctx);
        app::AppState& s = state(ctx);
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("View/Log");
        ctx->Yield(2);
        IM_CHECK(!s.settings.show_log);
        IM_CHECK(!visible(ui::kLogWindow));
        ctx->SetRef(ui::kInspectorWindow);
        ctx->ItemClick("**/Home");
        ctx->Yield(2);
        IM_CHECK(!visible(ui::kHomeWindow));
        ctx->ItemClick("**/###Reset layout");
        ctx->Yield(3);
        IM_CHECK(visible(ui::kHomeWindow) && visible(ui::kLogWindow));
    });

    add("errors_show_in_a_modal_until_dismissed", [](ImGuiTestContext* ctx) {
        reset(ctx);
        app::AppState& s = state(ctx);
        s.error = "Settings line 3: theme must be a non-negative whole number.";
        ctx->Yield(2);
        ImGuiWindow* problem = ImGui::FindWindowByName(ui::kErrorPopup);
        IM_CHECK(problem && problem->Active && (problem->Flags & ImGuiWindowFlags_Modal));
        ctx->SetRef(ui::kErrorPopup);
        ctx->ItemClick("OK");
        ctx->Yield(2);
        IM_CHECK(s.error.empty());
        IM_CHECK(ImGui::GetTopMostPopupModal() == nullptr);
        IM_CHECK(s.log.back().level == app::LogEntry::Level::Error);
    });

    add("quit_is_requested_from_file_menu", [](ImGuiTestContext* ctx) {
        reset(ctx);
        app::AppState& s = state(ctx);
        IM_CHECK(!s.quit_requested);
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("File/###Exit");
        IM_CHECK(s.quit_requested);
        s.quit_requested = false;
        ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Q);
        IM_CHECK(s.quit_requested);
    });
}
