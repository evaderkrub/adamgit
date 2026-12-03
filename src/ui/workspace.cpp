#include "ui/workspace.h"
#include "app_info.h"
#include "ui/theme.h"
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
std::string labelled(const char* icon, const char* text) {
    return std::string(icon) + "  " + text + "###" + text;
}

bool menu_item(const char* icon, const char* text, const char* shortcut = nullptr, bool selected = false, bool enabled = true) {
    return ImGui::MenuItem(labelled(icon, text).c_str(), shortcut, selected, enabled);
}

void heading(const char* text, float size = 1.0f) {
    ImGui::PushFont(loaded_fonts.bold, ImGui::GetStyle().FontSizeBase * size);
    ImGui::PushStyleColor(ImGuiCol_Text, col(palette().heading));
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

void muted(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, col(palette().textMuted));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

// Small uppercase-style section caption, the way modern settings panes group controls.
void section(const char* text) {
    ImGui::Dummy(ImVec2(0, em(0.3f)));
    ImGui::PushFont(loaded_fonts.bold, ImGui::GetStyle().FontSizeBase * 0.85f);
    ImGui::PushStyleColor(ImGuiCol_Text, col(palette().textFaint));
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, em(0.1f)));
}

bool accent_button(const char* label, ImVec2 size = ImVec2(0, 0)) {
    const Palette& p = palette();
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

void shortcuts(app::AppState& s) {
    // Global routing: zoom works whichever panel has focus, but a text field
    // that wants the same chord still wins because it claims the key first.
    constexpr ImGuiInputFlags global = ImGuiInputFlags_RouteGlobal;
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Equal, global) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_KeypadAdd, global)) app::apply(s, app::Command::ZoomIn);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Minus, global) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_KeypadSubtract, global)) app::apply(s, app::Command::ZoomOut);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_0, global) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Keypad0, global)) app::apply(s, app::Command::ZoomReset);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Q, global)) app::apply(s, app::Command::Quit);
    if (ImGui::Shortcut(ImGuiKey_F1, global)) app::apply(s, app::Command::ShowAbout);
    // Ctrl+wheel is the zoom gesture people expect from browsers and editors.
    const ImGuiIO& io = ImGui::GetIO();
    if (io.KeyCtrl && io.MouseWheel != 0.0f && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId))
        app::apply(s, io.MouseWheel > 0 ? app::Command::ZoomIn : app::Command::ZoomOut);
}

void main_menu(app::AppState& s) {
    if (!ImGui::BeginMainMenuBar()) return;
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
        if (menu_item(ICON_MD_EXIT_TO_APP, "Exit", "Ctrl+Q")) app::apply(s, app::Command::Quit);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        app::Settings& settings = s.settings;
        ImGui::MenuItem("Home", nullptr, &settings.show_home);
        ImGui::MenuItem("Inspector", nullptr, &settings.show_inspector);
        ImGui::MenuItem("Log", nullptr, &settings.show_log);
        ImGui::Separator();
        if (ImGui::BeginMenu(labelled(ICON_MD_PALETTE, "Theme").c_str())) {
            for (int i = 0; i < theme_count(); ++i)
                if (ImGui::MenuItem(theme_at(i).name, nullptr, settings.theme == i)) app::set_theme(s, i, theme_count());
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(labelled(ICON_MD_FIT_SCREEN, "Interface scale").c_str())) {
            if (menu_item(ICON_MD_ZOOM_IN, "Zoom in", "Ctrl+=", false, settings.ui_scale < app::kMaxScale)) app::apply(s, app::Command::ZoomIn);
            if (menu_item(ICON_MD_ZOOM_OUT, "Zoom out", "Ctrl+-", false, settings.ui_scale > app::kMinScale)) app::apply(s, app::Command::ZoomOut);
            if (ImGui::MenuItem("Actual size###Actual size", "Ctrl+0")) app::apply(s, app::Command::ZoomReset);
            ImGui::Separator();
            for (const int percent : {75, 100, 125, 150, 175, 200}) {
                const std::string label = std::to_string(percent) + "%";
                if (ImGui::MenuItem(label.c_str(), nullptr, app::scale_percent(settings.ui_scale) == percent))
                    settings.ui_scale = app::clamp_scale(static_cast<float>(percent) / 100.0f);
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (menu_item(ICON_MD_RESTART_ALT, "Reset layout")) app::apply(s, app::Command::ResetLayout);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (menu_item(ICON_MD_INFO, "About", "F1")) app::apply(s, app::Command::ShowAbout);
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

void status_bar(app::AppState& s) {
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar;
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
                                      std::to_string(static_cast<int>(std::lround(ImGui::GetIO().Framerate))) + " fps";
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

void build_default_layout(ImGuiID dockspace) {
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);
    ImGuiID main = dockspace;
    const ImGuiID right = ImGui::DockBuilderSplitNode(main, ImGuiDir_Right, 0.28f, nullptr, &main);
    const ImGuiID bottom = ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.28f, nullptr, &main);
    ImGui::DockBuilderDockWindow(kHomeWindow, main);
    ImGui::DockBuilderDockWindow(kInspectorWindow, right);
    ImGui::DockBuilderDockWindow(kLogWindow, bottom);
    // Each tab already has its own close button; the per-node close and
    // window-menu buttons only duplicate it and make the chrome look busy.
    // These are per-node flags (saved in layout.ini), so set them on every leaf.
    for (const ImGuiID id : {main, right, bottom})
        if (ImGuiDockNode* node = ImGui::DockBuilderGetNode(id))
            node->LocalFlags |= ImGuiDockNodeFlags_NoWindowMenuButton | ImGuiDockNodeFlags_NoCloseButton;
    ImGui::DockBuilderFinish(dockspace);
}

void card(const char* icon, const char* title, const char* body, const char* action, bool* pressed) {
    const Palette& p = palette();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, col(p.surface));
    ImGui::PushStyleColor(ImGuiCol_Border, col(p.border));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em(1.0f), em(0.9f)));
    ImGui::BeginChild(title, ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    // A tinted round badge behind the icon is what makes a card read as a
    // card instead of a framed block of widgets.
    const float badge = em(2.2f);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + badge, at.y + badge), p.accentFill, badge * 0.3f);
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.3f);
    const ImVec2 glyph = ImGui::CalcTextSize(icon);
    ImGui::GetWindowDrawList()->AddText(ImVec2(at.x + (badge - glyph.x) * 0.5f, at.y + (badge - glyph.y) * 0.5f), p.accent, icon);
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(badge, badge));
    ImGui::Dummy(ImVec2(0, em(0.2f)));
    heading(title, 1.08f);
    muted(body);
    ImGui::Dummy(ImVec2(0, em(0.3f)));
    if (ImGui::Button(action)) *pressed = true;
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
}

void home_window(app::AppState& s) {
    if (!s.settings.show_home) return;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em(1.6f), em(1.4f)));
    const bool open = ImGui::Begin(kHomeWindow, &s.settings.show_home);
    ImGui::PopStyleVar();
    if (!open) { ImGui::End(); return; }

    heading("Welcome", 2.0f);
    muted("A blank SDL3 + Dear ImGui application. Replace these panels with your own; the theme, "
          "scaling, docking, settings and test harness are already wired up.");
    ImGui::Dummy(ImVec2(0, em(0.8f)));

    // Cards reflow from three columns down to one as the panel narrows.
    const float min_card = em(15.0f);
    const int columns = std::clamp(static_cast<int>(ImGui::GetContentRegionAvail().x / min_card), 1, 3);
    bool hello = false, theme = false, about = false;
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(em(0.4f), em(0.4f)));
    if (ImGui::BeginTable("cards", columns, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextColumn();
        card(ICON_MD_WAVING_HAND, "Say hello", "Adds a line to the log so you can see state flow from a button into another panel.", labelled(ICON_MD_ADD, "Say hello").c_str(), &hello);
        ImGui::TableNextColumn();
        card(ICON_MD_PALETTE, "Themes", "Five token-based themes. Every ImGui color is derived from seventeen semantic tokens.", labelled(ICON_MD_CONTRAST, "Next theme").c_str(), &theme);
        ImGui::TableNextColumn();
        card(ICON_MD_INFO, "About", "Version, credits and licenses, shown in a modal dialog.", labelled(ICON_MD_OPEN_IN_NEW, "Open About").c_str(), &about);
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();

    if (hello) {
        ++s.clicks;
        app::add_log(s, app::LogEntry::Level::Success, "Hello #" + std::to_string(s.clicks));
        s.status = "Said hello " + std::to_string(s.clicks) + (s.clicks == 1 ? " time" : " times");
    }
    if (theme) app::set_theme(s, (s.settings.theme + 1) % theme_count(), theme_count());
    if (about) app::apply(s, app::Command::ShowAbout);

    ImGui::Dummy(ImVec2(0, em(0.8f)));
    section("KEYBOARD");
    if (ImGui::BeginTable("keys", 2, ImGuiTableFlags_SizingFixedFit)) {
        const auto row = [](const char* keys, const char* what) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::PushFont(loaded_fonts.mono, 0.0f);
            ImGui::TextUnformatted(keys);
            ImGui::PopFont();
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, col(palette().textMuted));
            ImGui::TextUnformatted(what);
            ImGui::PopStyleColor();
        };
        row("Ctrl + =  /  Ctrl + -", "Scale the interface up or down");
        row("Ctrl + 0", "Back to 100%");
        row("Ctrl + wheel", "Scale with the mouse");
        row("F1", "About");
        row("Ctrl + Q", "Exit");
        ImGui::EndTable();
    }
    ImGui::End();
}

void inspector_window(app::AppState& s) {
    if (!s.settings.show_inspector) return;
    if (!ImGui::Begin(kInspectorWindow, &s.settings.show_inspector)) { ImGui::End(); return; }
    const Palette& p = palette();

    section("THEME");
    for (int i = 0; i < theme_count(); ++i) {
        const ThemeTokens& t = theme_at(i);
        const bool selected = s.settings.theme == i;
        const std::string id = std::string("##theme-") + t.name;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float h = ImGui::GetFrameHeight();
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0, 0.5f));
        if (ImGui::Selectable(id.c_str(), selected, 0, ImVec2(0, h))) app::set_theme(s, i, theme_count());
        ImGui::PopStyleVar();
        // A swatch of the theme's own background and accent previews it
        // without the user having to switch to see it.
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const float r = h * 0.28f;
        const ImVec2 center(at.x + em(0.4f) + r, at.y + h * 0.5f);
        draw->AddCircleFilled(center, r, t.background);
        draw->AddCircle(center, r, p.border);
        draw->AddCircleFilled(ImVec2(center.x + r * 0.9f, center.y), r * 0.62f, t.accent);
        draw->AddText(ImVec2(center.x + r * 2.4f, at.y + (h - ImGui::GetFontSize()) * 0.5f), selected ? p.text : p.textMuted, t.name);
        if (selected) {
            const ImVec2 check = ImGui::CalcTextSize(ICON_MD_CHECK);
            draw->AddText(ImVec2(at.x + ImGui::GetContentRegionAvail().x - check.x - em(0.4f), at.y + (h - check.y) * 0.5f), p.accent, ICON_MD_CHECK);
        }
    }

    section("INTERFACE SCALE");
    int percent = app::scale_percent(s.settings.ui_scale);
    if (ImGui::Button(ICON_MD_REMOVE "###Scale down", ImVec2(ImGui::GetFrameHeight(), 0))) app::apply(s, app::Command::ZoomOut);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x);
    // Edits apply on release: re-scaling mid-drag moves the slider under the cursor.
    ImGui::SliderInt("###Scale", &percent, static_cast<int>(app::kMinScale * 100), static_cast<int>(app::kMaxScale * 100), "%d%%");
    if (ImGui::IsItemDeactivatedAfterEdit()) s.settings.ui_scale = app::clamp_scale(static_cast<float>(percent / 5 * 5) / 100.0f);
    ImGui::SameLine();
    if (ImGui::Button(ICON_MD_ADD "###Scale up", ImVec2(ImGui::GetFrameHeight(), 0))) app::apply(s, app::Command::ZoomIn);

    section("PANELS");
    ImGui::Checkbox("Home", &s.settings.show_home);
    ImGui::Checkbox("Log", &s.settings.show_log);
    ImGui::Dummy(ImVec2(0, em(0.3f)));
    if (ImGui::Button(labelled(ICON_MD_RESTART_ALT, "Reset layout").c_str())) app::apply(s, app::Command::ResetLayout);
    ImGui::End();
}

void log_window(app::AppState& s) {
    if (!s.settings.show_log) return;
    if (!ImGui::Begin(kLogWindow, &s.settings.show_log)) { ImGui::End(); return; }
    const Palette& p = palette();
    if (ImGui::Button(labelled(ICON_MD_DELETE_SWEEP, "Clear").c_str())) app::apply(s, app::Command::ClearLog);
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, col(p.textFaint));
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%d entries", static_cast<int>(s.log.size()));
    ImGui::PopStyleColor();

    ImGui::PushStyleColor(ImGuiCol_ChildBg, col(p.codeBackground));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em(0.6f), em(0.4f)));
    if (ImGui::BeginChild("entries", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding)) {
        ImGui::PushFont(loaded_fonts.mono, ImGui::GetStyle().FontSizeBase * 0.92f);
        for (const app::LogEntry& entry : s.log) {
            const char* icon = ICON_MD_INFO;
            ImU32 tint = p.textFaint;
            switch (entry.level) {
            case app::LogEntry::Level::Info: break;
            case app::LogEntry::Level::Success: icon = ICON_MD_CHECK_CIRCLE; tint = p.success; break;
            case app::LogEntry::Level::Warning: icon = ICON_MD_WARNING; tint = p.warning; break;
            case app::LogEntry::Level::Error: icon = ICON_MD_ERROR; tint = p.danger; break;
            }
            ImGui::PushStyleColor(ImGuiCol_Text, col(tint));
            ImGui::TextUnformatted(icon);
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ImGui::TextUnformatted(entry.text.c_str());
        }
        // Follow new entries only while the user is already at the bottom.
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f) ImGui::SetScrollHereY(1.0f);
        ImGui::PopFont();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::End();
}

void dialogs(app::AppState& s) {
    const Palette& p = palette();
    if (s.about_requested) { ImGui::OpenPopup(kAboutPopup); s.about_requested = false; }
    center_next_window();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em(1.6f), em(1.4f)));
    // About is always modal: it blocks the rest of the interface until closed.
    if (ImGui::BeginPopupModal(kAboutPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar)) {
        ImGui::PushFont(loaded_fonts.bold, ImGui::GetStyle().FontSizeBase * 2.4f);
        ImGui::TextColored(col(p.accent), ICON_MD_SPACE_DASHBOARD);
        ImGui::PopFont();
        heading(APP_DISPLAY_NAME, 1.6f);
        ImGui::PushStyleColor(ImGuiCol_Text, col(p.textMuted));
        ImGui::TextUnformatted("Version " APP_VERSION);
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0, em(0.6f)));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + em(26.0f));
        ImGui::TextWrapped("A starting point for native desktop tools: C++20, SDL3 and Dear ImGui with docking, "
                           "themes, interface scaling and end-to-end tests.");
        ImGui::Dummy(ImVec2(0, em(0.4f)));
        muted("Open Sans, Fira Code and Material Icons are bundled under their own licenses. "
              "See the assets/licenses folder beside the executable.");
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, em(0.8f)));
        if (accent_button("Close", ImVec2(em(7.0f), 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    if (!s.error.empty() && !ImGui::IsPopupOpen(kErrorPopup)) ImGui::OpenPopup(kErrorPopup);
    center_next_window();
    if (ImGui::BeginPopupModal(kErrorPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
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
const Fonts& fonts() { return loaded_fonts; }

void draw_workspace(app::AppState& s) {
    shortcuts(s);
    main_menu(s);
    status_bar(s);
    const ImGuiID dockspace = ImGui::GetID("MainDockSpace");
    if (s.reset_layout_requested || !ImGui::DockBuilderGetNode(dockspace)) {
        build_default_layout(dockspace);
        s.reset_layout_requested = false;
    }
    ImGui::DockSpaceOverViewport(dockspace, ImGui::GetMainViewport());
    home_window(s);
    inspector_window(s);
    log_window(s);
    dialogs(s);
}

}
