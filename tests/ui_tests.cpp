// End-to-end tests: the real application, driven through its widgets by the
// Dear ImGui test engine.
#include "app/state.h"
#include "platform/repository.h"
#include <fstream>
#include <chrono>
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
void capture_test_frame(SDL_Renderer *renderer) {
    if (screenshot_request.empty())
        return;
    SDL_Surface *surface = SDL_RenderReadPixels(renderer, nullptr);
    screenshot_saved = surface && SDL_SaveBMP(surface, screenshot_request.c_str());
    SDL_DestroySurface(surface);
    screenshot_request.clear();
}

// Screenshots are opt-in: set APP_TEST_SCREENSHOTS to a folder to review the UI by eye.
static void capture(ImGuiTestContext *ctx, const char *name) {
    const char *folder = std::getenv("APP_TEST_SCREENSHOTS");
    if (!folder)
        return;
    std::filesystem::create_directories(folder);
    screenshot_request = (std::filesystem::path(folder) / (std::string(name) + ".bmp")).string();
    screenshot_saved = false;
    ctx->Yield(3);
    IM_CHECK(screenshot_saved);
}

static app::AppState &state(ImGuiTestContext *ctx) { return *static_cast<app::AppState *>(ctx->Test->UserData); }

static bool visible(const char *name) {
    const ImGuiWindow *window = ImGui::FindWindowByName(name);
    return window && window->WasActive && !window->Hidden;
}

static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

// Every test starts from the same defaults whatever the previous one left behind.
static void reset(ImGuiTestContext *ctx) {
    app::AppState &s = state(ctx);
    ctx->PopupCloseAll();
    s.settings = app::Settings{};
    s.error.clear();
    s.tabs.clear();
    s.active = -1;
    s.dialog.reset();
    s.pending.reset();
    s.quit_requested = false;
    s.reset_layout_requested = true;
    ctx->Yield(3);
}

void register_app_tests(ImGuiTestEngine *engine, app::AppState &shared) {
    const auto add = [&](const char *name, void (*fn)(ImGuiTestContext *)) {
        ImGuiTest *test = IM_REGISTER_TEST(engine, "app", name);
        test->UserData = &shared;
        test->TestFunc = fn;
    };

    add("open_stage_commit_and_review", [](ImGuiTestContext *ctx) {
        reset(ctx);
        auto root = std::filesystem::temp_directory_path() /
                    ("gitslop-ui-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        struct Cleanup {
            std::filesystem::path p;
            ~Cleanup() {
                std::error_code ec;
                std::filesystem::remove_all(p, ec);
            }
        } cleanup{root};
        std::string err;
        app::Snapshot snapshot;
        app::Request q;
        q.root = root.string();
        q.action = app::Action::Init;
        IM_CHECK(platform::execute(q, snapshot, err));
        q.action = app::Action::Identity;
        q.value = "UI Tester";
        q.extra = "ui@example.test";
        IM_CHECK(platform::execute(q, snapshot, err));
        std::ofstream(root / "notes.txt") << "First change\n";
        auto &s = state(ctx);
        const auto idle = [&]() {
            for (int i = 0; i < 800 && (s.busy || s.pending); ++i)
                ctx->Yield();
            ctx->Yield(3);
        };
        ctx->SetRef(ui::kWelcomeWindow);
        capture(ctx, "01-welcome");
        ctx->ItemClick("###Open repository");
        ctx->SetRef("###Repository action");
        ctx->ItemClick("##Value");
        ctx->KeyChars(root.string().c_str());
        ctx->ItemClick("Apply");
        idle();
        IM_CHECK(s.error.empty());
        IM_CHECK(s.tab() != nullptr);
        IM_CHECK(visible(ui::kHomeWindow) && visible(ui::kInspectorWindow) && visible(ui::kLogWindow));
        IM_CHECK(ImGui::FindWindowByName(ui::kHomeWindow)->DockNode != nullptr);
        ctx->SetRef(ui::kInspectorWindow);
        ctx->ItemClick("**/Stage all");
        idle();
        IM_CHECK(s.tab()->repo.changes.size() == 1 && s.tab()->repo.changes[0].staged);
        ctx->ItemClick("**/##Message");
        ctx->KeyChars("First native commit");
        ctx->ItemClick("**/Commit staged changes");
        idle();
        IM_CHECK(s.error.empty());
        IM_CHECK(s.tab()->repo.changes.empty());
        IM_CHECK(s.tab()->repo.history.size() == 1 && s.tab()->repo.history[0].subject == "First native commit");
        ctx->SetRef(ui::kHomeWindow);
        ctx->ItemClick("**/##revision");
        ctx->Yield(3);
        IM_CHECK(s.tab()->patch.text.find("+First change") != std::string::npos);
        capture(ctx, "02-repository");
        ctx->SetRef(ui::kInspectorWindow);
        ctx->ItemClick("**/notes.txt");
        ctx->Yield(3);
        ctx->SetRef(ui::kLogWindow);
        ctx->ItemClick("Edit file");
        ctx->Yield(3);
        IM_CHECK(s.tab()->editor_path == "notes.txt");
        auto *edit_window = ImGui::FindWindowByName(ui::kLogWindow);
        ctx->MouseMoveToPos(
            {edit_window->Pos.x + edit_window->Size.x * .55f, edit_window->Pos.y + edit_window->Size.y * .60f});
        ctx->MouseClick(0);
        ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_End);
        ctx->KeyChars("Second change");
        ctx->Yield(3);
        IM_CHECK(s.tab()->editor_text.find("Second change") != std::string::npos);
        ctx->ItemClick("Save");
        idle();
        IM_CHECK(s.error.empty());
        IM_CHECK(s.tab()->repo.changes.size() == 1);
        std::ifstream edited(root / "notes.txt");
        std::string contents((std::istreambuf_iterator<char>(edited)), {});
        IM_CHECK(contents.find("Second change") != std::string::npos);
        ctx->ItemClick("Close editor");
        ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_GraveAccent);
        ctx->Yield(5);
        IM_CHECK(s.tab()->terminal_open && s.tab()->terminal_running);
        for (int i = 0; i < 400 && s.tab()->terminal_output.find('>') == std::string::npos; ++i) {
            SDL_Delay(10);
            ctx->Yield();
        }
        auto* terminal=ImGui::FindWindowByName("Terminal");
        IM_CHECK(terminal && terminal->Active);
        ctx->MouseMoveToPos(ImVec2(terminal->Pos.x+terminal->Size.x*.5f,terminal->Pos.y+terminal->Size.y*.5f));
        ctx->MouseClick(0);
#ifdef _WIN32
        ctx->KeyChars("set /a 872*9");
#else
        ctx->KeyChars("echo $((872*9))");
#endif
        ctx->KeyPress(ImGuiKey_Enter);
        for (int i = 0; i < 400 && s.tab()->terminal_output.find("7848") == std::string::npos; ++i) {
            SDL_Delay(10);
            ctx->Yield();
        }
        if (s.tab()->terminal_output.find("7848") == std::string::npos)
            std::printf("Terminal screen: [%s]\n", s.tab()->terminal_output.c_str());
        IM_CHECK(s.tab()->terminal_output.find("7848") != std::string::npos);
        s.tab()->terminal_open = false;
        ctx->Yield(3);
    });

    if (const char *source = std::getenv("GITSLOP_SCREENSHOT_REPO"); source && *source)
        add("review_existing_repository", [](ImGuiTestContext *ctx) {
            reset(ctx);
            auto &s = state(ctx);
            app::Request q;
            q.root = std::getenv("GITSLOP_SCREENSHOT_REPO");
            s.pending = q;
            for (int i = 0; i < 1500 && (s.pending || s.busy); ++i) {
                SDL_Delay(2);
                ctx->Yield();
            }
            ctx->Yield(4);
            IM_CHECK(s.tab() != nullptr);
            ctx->SetRef(ui::kHomeWindow);
            ctx->ItemClick("**/##revision");
            ctx->Yield(3);
            capture(ctx, "git-workspace");
        });

    add("about_box_is_modal", [](ImGuiTestContext *ctx) {
        reset(ctx);
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("Help/###About");
        ctx->Yield(2);
        ImGuiWindow *about = ImGui::FindWindowByName(ui::kAboutPopup);
        IM_CHECK(about != nullptr && about->Active);
        IM_CHECK((about->Flags & ImGuiWindowFlags_Modal) != 0);
        IM_CHECK(ImGui::GetTopMostPopupModal() == about);
        capture(ctx, "02-about");
        // While it is open the rest of the interface must not take clicks.
        // Moving over Home and clicking proves it: the modal keeps hover and the click does nothing.

        ImGuiWindow *home = ImGui::FindWindowByName(ui::kWelcomeWindow);
        ctx->MouseMoveToPos(ImVec2(home->Pos.x + 30, home->Pos.y + home->Size.y - 30));
        ctx->Yield(2);
        IM_CHECK(ImGui::GetCurrentContext()->HoveredWindow != home);
        ctx->MouseClick(0);
        ctx->Yield(2);
        IM_CHECK(ImGui::GetTopMostPopupModal() == about);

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

    add("interface_scales_from_menu_and_keys", [](ImGuiTestContext *ctx) {
        reset(ctx);
        app::AppState &s = state(ctx);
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
    });

    add("theme_changes_from_menu", [](ImGuiTestContext *ctx) {
        reset(ctx);
        app::AppState &s = state(ctx);
        const ImVec4 dark_bg = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("View/###Theme/Light");
        ctx->Yield(3);
        const int light = ui::theme_index_by_name("Light");
        IM_CHECK_EQ(s.settings.theme, light);
        IM_CHECK_EQ(ui::current_theme(), light);
        IM_CHECK(ImGui::GetStyle().Colors[ImGuiCol_WindowBg].x > dark_bg.x + 0.5f);
        capture(ctx, "04-light");
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("View/###Theme/Nord");
        ctx->Yield(3);
        IM_CHECK_EQ(ui::current_theme(), ui::theme_index_by_name("Nord"));
        // Re-applying the same theme every frame would be wasted work.
        const unsigned applies = ui::apply_count_for_tests();
        ctx->Yield(5);
        IM_CHECK_EQ(ui::apply_count_for_tests(), applies);
    });

    add("errors_show_in_a_modal_until_dismissed", [](ImGuiTestContext *ctx) {
        reset(ctx);
        app::AppState &s = state(ctx);
        s.error = "Settings line 3: theme must be a non-negative whole number.";
        ctx->Yield(2);
        ImGuiWindow *problem = ImGui::FindWindowByName(ui::kErrorPopup);
        IM_CHECK(problem && problem->Active && (problem->Flags & ImGuiWindowFlags_Modal));
        ctx->SetRef(ui::kErrorPopup);
        ctx->ItemClick("OK");
        ctx->Yield(2);
        IM_CHECK(s.error.empty());
        IM_CHECK(ImGui::GetTopMostPopupModal() == nullptr);
        IM_CHECK(s.log.back().level == app::LogEntry::Level::Error);
    });

    add("quit_is_requested_from_file_menu", [](ImGuiTestContext *ctx) {
        reset(ctx);
        app::AppState &s = state(ctx);
        IM_CHECK(!s.quit_requested);
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("File/###Exit");
        IM_CHECK(s.quit_requested);
        s.quit_requested = false;
        ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Q);
        IM_CHECK(s.quit_requested);
    });
}
