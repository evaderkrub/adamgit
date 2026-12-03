#include "ui/workspace.h"
#include "app_info.h"
#include "ui/theme.h"
#include "ui/repo_ui.h"
#include "IconsMaterialDesign.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace tpl::ui {
namespace {

Fonts loaded_fonts;

ImVec4 col(ImU32 color) { return ImGui::ColorConvertU32ToFloat4(color); }

// Sizes are in multiples of the current font size so every hand-placed gap
// follows the interface scale without a separate multiplier.
float em(float value) { return value * ImGui::GetFontSize(); }

// "icon  Text###Text": the visible label carries the icon, the id is the
// plain text so tests and saved state can address it without the glyph.
std::string labelled(const char *icon, const char *text) { return std::string(icon) + "  " + text + "###" + text; }

bool menu_item(const char *icon, const char *text, const char *shortcut = nullptr, bool selected = false,
               bool enabled = true) {
    return ImGui::MenuItem(labelled(icon, text).c_str(), shortcut, selected, enabled);
}

void heading(const char *text, float size = 1.0f) {
    ImGui::PushFont(loaded_fonts.bold, ImGui::GetStyle().FontSizeBase * size);
    ImGui::PushStyleColor(ImGuiCol_Text, col(palette().heading));
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

void muted(const char *text) {
    ImGui::PushStyleColor(ImGuiCol_Text, col(palette().textMuted));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

bool accent_button(const char *label, ImVec2 size = ImVec2(0, 0)) {
    const Palette &p = palette();
    ImGui::PushStyleColor(ImGuiCol_Button, col(p.accent));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, col(p.accentHovered));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, col(p.accentActive));
    ImGui::PushStyleColor(ImGuiCol_Text, col(p.accentText));
    const bool pressed = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    return pressed;
}

void center_next_window() {
    // Always, not Appearing: an auto-resizing modal has no size on its first
    // frame, so a one-off centre lands it down and to the right.
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
}

void shortcuts(app::AppState &s) {
    // Global routing: zoom works whichever panel has focus, but a text field
    // that wants the same chord still wins because it claims the key first.
    constexpr ImGuiInputFlags global = ImGuiInputFlags_RouteGlobal;
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Equal, global) ||
        ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_KeypadAdd, global))
        app::apply(s, app::Command::ZoomIn);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Minus, global) ||
        ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_KeypadSubtract, global))
        app::apply(s, app::Command::ZoomOut);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_0, global) ||
        ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Keypad0, global))
        app::apply(s, app::Command::ZoomReset);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Q, global))
        app::apply(s, app::Command::Quit);
    if (ImGui::Shortcut(ImGuiKey_F1, global))
        app::apply(s, app::Command::ShowAbout);
    // Ctrl+wheel is the zoom gesture people expect from browsers and editors.
    const ImGuiIO &io = ImGui::GetIO();
    if (io.KeyCtrl && io.MouseWheel != 0.0f && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId))
        app::apply(s, io.MouseWheel > 0 ? app::Command::ZoomIn : app::Command::ZoomOut);
}

void main_menu(app::AppState &s) {
    if (!ImGui::BeginMainMenuBar())
        return;
    // Brand mark: the accent-colored glyph and name read as an application
    // title bar rather than a debug overlay's menu strip.
    ImGui::PushFont(loaded_fonts.bold, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, col(palette().accent));
    ImGui::TextUnformatted(ICON_MD_SPACE_DASHBOARD);
    ImGui::PopStyleColor();
    ImGui::SameLine(0, em(0.4f));
    ImGui::TextUnformatted(APP_DISPLAY_NAME);
    ImGui::PopFont();
    ImGui::SameLine(0, em(1.2f));

    if (ImGui::BeginMenu("File")) {
        repo_file_menu(s);
        ImGui::Separator();
        if (menu_item(ICON_MD_EXIT_TO_APP, "Exit", "Ctrl+Q"))
            app::apply(s, app::Command::Quit);
        ImGui::EndMenu();
    }
    repo_menus(s);
    if (ImGui::BeginMenu("View")) {
        app::Settings &settings = s.settings;
        ImGui::MenuItem("History", nullptr, &settings.show_home);
        ImGui::MenuItem("Changes", nullptr, &settings.show_inspector);
        ImGui::MenuItem("Patch", nullptr, &settings.show_log);
        ImGui::MenuItem("Activity", nullptr, &s.show_activity);
        ImGui::Separator();
        if (ImGui::BeginMenu(labelled(ICON_MD_PALETTE, "Theme").c_str())) {
            for (int i = 0; i < theme_count(); ++i)
                if (ImGui::MenuItem(theme_at(i).name, nullptr, settings.theme == i))
                    app::set_theme(s, i, theme_count());
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(labelled(ICON_MD_FIT_SCREEN, "Interface scale").c_str())) {
            if (menu_item(ICON_MD_ZOOM_IN, "Zoom in", "Ctrl+=", false, settings.ui_scale < app::kMaxScale))
                app::apply(s, app::Command::ZoomIn);
            if (menu_item(ICON_MD_ZOOM_OUT, "Zoom out", "Ctrl+-", false, settings.ui_scale > app::kMinScale))
                app::apply(s, app::Command::ZoomOut);
            if (ImGui::MenuItem("Actual size###Actual size", "Ctrl+0"))
                app::apply(s, app::Command::ZoomReset);
            ImGui::Separator();
            for (const int percent : {75, 100, 125, 150, 175, 200}) {
                const std::string label = std::to_string(percent) + "%";
                if (ImGui::MenuItem(label.c_str(), nullptr, app::scale_percent(settings.ui_scale) == percent))
                    settings.ui_scale = app::clamp_scale(static_cast<float>(percent) / 100.0f);
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (menu_item(ICON_MD_RESTART_ALT, "Reset layout"))
            app::apply(s, app::Command::ResetLayout);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (menu_item(ICON_MD_INFO, "About", "F1"))
            app::apply(s, app::Command::ShowAbout);
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

void status_bar(app::AppState &s) {
    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar;
    const float height = ImGui::GetFrameHeight();
    ImGui::PushStyleColor(ImGuiCol_MenuBarBg, col(palette().surface));
    if (ImGui::BeginViewportSideBar("##StatusBar", ImGui::GetMainViewport(), ImGuiDir_Down, height, flags)) {
        if (ImGui::BeginMenuBar()) {
            ImGui::PushStyleColor(ImGuiCol_Text, col(palette().success));
            ImGui::TextUnformatted(ICON_MD_CIRCLE);
            ImGui::PopStyleColor();
            ImGui::SameLine(0, em(0.4f));
            ImGui::TextUnformatted(s.status.c_str());
            const std::string right = std::string(theme_at(s.settings.theme).name) + "   " +
                                      std::to_string(app::scale_percent(s.settings.ui_scale)) + "%   " +
                                      std::to_string(static_cast<int>(std::lround(ImGui::GetIO().Framerate))) +
                                      " fps";
            ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::CalcTextSize(right.c_str()).x - em(1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, col(palette().textMuted));
            ImGui::TextUnformatted(right.c_str());
            ImGui::PopStyleColor();
            ImGui::EndMenuBar();
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();
}

void build_default_layout(ImGuiID dockspace, bool open) {
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);
    ImGuiID main = dockspace;
    if (!open) {
        ImGui::DockBuilderDockWindow(kWelcomeWindow, main);
        ImGui::DockBuilderFinish(dockspace);
        return;
    }
    const ImGuiID left = ImGui::DockBuilderSplitNode(main, ImGuiDir_Left, 0.17f, nullptr, &main);
    ImGui::DockBuilderDockWindow("Repository", left);
    const ImGuiID right = ImGui::DockBuilderSplitNode(main, ImGuiDir_Right, 0.28f, nullptr, &main);
    const ImGuiID bottom = ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.39f, nullptr, &main);
    ImGui::DockBuilderDockWindow(kHomeWindow, main);
    ImGui::DockBuilderDockWindow(kInspectorWindow, right);
    ImGui::DockBuilderDockWindow(kLogWindow, bottom);
    // Each tab already has its own close button; the per-node close and
    // window-menu buttons only duplicate it and make the chrome look busy.
    // These are per-node flags (saved in layout.ini), so set them on every leaf.
    for (const ImGuiID id : {main, left, right, bottom})
        if (ImGuiDockNode *node = ImGui::DockBuilderGetNode(id))
            node->LocalFlags |= ImGuiDockNodeFlags_NoWindowMenuButton | ImGuiDockNodeFlags_NoCloseButton;
    ImGui::DockBuilderFinish(dockspace);
}

void dialogs(app::AppState &s) {
    const Palette &p = palette();
    if (s.about_requested) {
        ImGui::OpenPopup(kAboutPopup);
        s.about_requested = false;
    }
    center_next_window();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em(1.6f), em(1.4f)));
    // About is always modal: it blocks the rest of the interface until closed.
    if (ImGui::BeginPopupModal(kAboutPopup, nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoTitleBar)) {
        ImGui::PushFont(loaded_fonts.bold, ImGui::GetStyle().FontSizeBase * 2.4f);
        ImGui::TextColored(col(p.accent), ICON_MD_SPACE_DASHBOARD);
        ImGui::PopFont();
        heading(APP_DISPLAY_NAME, 1.6f);
        ImGui::PushStyleColor(ImGuiCol_Text, col(p.textMuted));
        ImGui::TextUnformatted("Version " APP_VERSION);
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0, em(0.6f)));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + em(26.0f));
        ImGui::TextWrapped("A native Git client for exploring history, reviewing patches, staging changes "
                           "and managing branches. Built with libgit2, SDL3 and Dear ImGui.");
        ImGui::Dummy(ImVec2(0, em(0.4f)));
        muted("Open Sans, Fira Code and Material Icons are bundled under their own licenses. "
              "See the assets/licenses folder beside the executable.");
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, em(0.8f)));
        if (accent_button("Close", ImVec2(em(7.0f), 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    if (!s.error.empty() && !ImGui::IsPopupOpen(kErrorPopup))
        ImGui::OpenPopup(kErrorPopup);
    center_next_window();
    if (ImGui::BeginPopupModal(kErrorPopup, nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.6f);
        ImGui::TextColored(col(p.danger), ICON_MD_ERROR_OUTLINE);
        ImGui::PopFont();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + em(26.0f));
        ImGui::TextWrapped("%s", s.error.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, em(0.6f)));
        if (accent_button("OK", ImVec2(em(7.0f), 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            app::add_log(s, app::LogEntry::Level::Error, s.error);
            s.error.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

} // namespace

void set_fonts(Fonts value) { loaded_fonts = value; }
const Fonts &fonts() { return loaded_fonts; }

void draw_workspace(app::AppState &s) {
    shortcuts(s);
    main_menu(s);
    repo_toolbar(s);
    status_bar(s);
    const ImGuiID dockspace = ImGui::GetID(s.tab() ? "MainDockSpace" : "WelcomeDockSpace");
    if (s.reset_layout_requested || !ImGui::DockBuilderGetNode(dockspace)) {
        build_default_layout(dockspace, s.tab() != nullptr);
        s.reset_layout_requested = false;
    }
    ImGui::DockSpaceOverViewport(dockspace, ImGui::GetMainViewport());
    draw_repository(s);
    dialogs(s);
}

} // namespace tpl::ui
