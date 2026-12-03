#include "ui/theme.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace tpl::ui {
namespace {

constexpr ImU32 rgb(int r, int g, int b) { return IM_COL32(r, g, b, 255); }
constexpr ImU32 rgba(int r, int g, int b, int a) { return IM_COL32(r, g, b, a); }

// Ember note: the accent is red, so `danger` cannot rely on hue alone to stand
// apart. The accent is the deeper red; danger is brighter and more saturated.
const ThemeTokens kThemes[] = {
    {"Ember Dark", true,
     /* background   */ rgb(22, 23, 27),
     /* surface      */ rgb(25, 26, 31),
     /* surfaceInput */ rgb(39, 41, 49),
     /* surfacePopup */ rgb(30, 32, 38),
     /* border       */ rgb(52, 56, 66),
     /* text         */ rgb(228, 230, 235),
     /* textMuted    */ rgb(150, 156, 168),
     /* textFaint    */ rgb(108, 114, 126),
     /* accent       */ rgb(200, 48, 48),
     /* link         */ rgb(255, 120, 120),
     /* codeBg       */ rgb(18, 19, 23),
     /* inlineCodeBg */ rgb(48, 52, 64),
     /* inlineCodeFg */ rgb(236, 196, 141),
     /* selection    */ rgba(200, 48, 48, 90),
     /* success      */ rgb(102, 187, 122),
     /* warning      */ rgb(226, 173, 88),
     /* danger       */ rgb(255, 92, 92)},

    {"Slate Dark", true,
     rgb(22, 23, 27), rgb(25, 26, 31), rgb(39, 41, 49), rgb(30, 32, 38), rgb(52, 56, 66),
     rgb(228, 230, 235), rgb(150, 156, 168), rgb(108, 114, 126),
     rgb(88, 140, 236), rgb(110, 168, 254),
     rgb(18, 19, 23), rgb(48, 52, 64), rgb(236, 196, 141),
     rgba(88, 140, 236, 90),
     rgb(102, 187, 122), rgb(226, 173, 88), rgb(226, 106, 106)},

    {"Light", false,
     rgb(247, 248, 250), rgb(255, 255, 255), rgb(236, 238, 242), rgb(255, 255, 255), rgb(213, 217, 224),
     rgb(26, 28, 34), rgb(82, 89, 102), rgb(138, 145, 158),
     rgb(36, 100, 216), rgb(26, 88, 198),
     rgb(243, 244, 248), rgb(232, 234, 240), rgb(166, 62, 22),
     rgba(36, 100, 216, 70),
     rgb(24, 132, 68), rgb(168, 106, 8), rgb(198, 48, 48)},

    // Near-black, easy on an OLED panel.
    {"Midnight", true,
     rgb(8, 9, 12), rgb(13, 14, 18), rgb(25, 27, 33), rgb(18, 20, 25), rgb(38, 41, 50),
     rgb(226, 230, 238), rgb(140, 148, 162), rgb(96, 103, 116),
     rgb(96, 150, 250), rgb(118, 172, 255),
     rgb(4, 5, 7), rgb(34, 38, 48), rgb(240, 190, 130),
     rgba(96, 150, 250, 90),
     rgb(94, 190, 118), rgb(230, 176, 84), rgb(232, 100, 100)},

    {"Nord", true,
     rgb(46, 52, 64), rgb(52, 58, 72), rgb(59, 66, 82), rgb(59, 66, 82), rgb(67, 76, 94),
     rgb(216, 222, 233), rgb(166, 178, 196), rgb(126, 138, 158),
     rgb(136, 192, 208), rgb(143, 188, 187),
     rgb(38, 43, 54), rgb(67, 76, 94), rgb(235, 203, 139),
     rgba(136, 192, 208, 90),
     rgb(163, 190, 140), rgb(235, 203, 139), rgb(191, 97, 106)},
};

constexpr int kThemeCount = static_cast<int>(sizeof(kThemes) / sizeof(kThemes[0]));

Palette gPalette;
int gTheme = -1;
float gUiScale = 0, gDpiScale = 0;
unsigned gApplyCount = 0;

float channel(ImU32 c, int shift) { return static_cast<float>((c >> shift) & 0xFF) / 255.0f; }

// WCAG 2.x linearization.
float srgb_to_linear(float c) { return c <= 0.03928f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

float relative_luminance(ImU32 c) {
    return 0.2126f * srgb_to_linear(channel(c, IM_COL32_R_SHIFT)) +
           0.7152f * srgb_to_linear(channel(c, IM_COL32_G_SHIFT)) +
           0.0722f * srgb_to_linear(channel(c, IM_COL32_B_SHIFT));
}

int clamp_theme(int index) { return std::clamp(index, 0, kThemeCount - 1); }

float sane(float value) { return std::isfinite(value) && value > 0.0f ? value : 1.0f; }

} // namespace

int theme_count() { return kThemeCount; }
const ThemeTokens& theme_at(int index) { return kThemes[clamp_theme(index)]; }

int theme_index_by_name(const char* name) {
    if (!name) return 0;
    for (int i = 0; i < kThemeCount; ++i)
        if (std::strcmp(name, kThemes[i].name) == 0) return i;
    return 0;
}

ImU32 with_alpha(ImU32 color, int alpha) {
    return (color & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha & 0xFF) << IM_COL32_A_SHIFT);
}

ImU32 lift(ImU32 color, float amount, bool dark) {
    const float target = dark ? 1.0f : 0.0f;
    const int shifts[3] = {IM_COL32_R_SHIFT, IM_COL32_G_SHIFT, IM_COL32_B_SHIFT};
    int c[3];
    for (int i = 0; i < 3; ++i) {
        float v = channel(color, shifts[i]);
        v += (target - v) * amount;
        c[i] = std::clamp(static_cast<int>(v * 255.0f + 0.5f), 0, 255);
    }
    return IM_COL32(c[0], c[1], c[2], (color >> IM_COL32_A_SHIFT) & 0xFF);
}

float contrast_ratio(ImU32 a, ImU32 b) {
    const float la = relative_luminance(a), lb = relative_luminance(b);
    return (std::max(la, lb) + 0.05f) / (std::min(la, lb) + 0.05f);
}

Palette build_palette(const ThemeTokens& t) {
    Palette p{};
    const bool d = t.dark;
    p.text = t.text;
    p.textMuted = t.textMuted;
    p.textFaint = t.textFaint;
    // Headings sit above body text in contrast on dark themes and below it on
    // light ones -- which is the direction each needs.
    p.heading = lift(t.text, 0.18f, d);
    p.rule = t.border;
    p.link = t.link;
    p.background = t.background;
    p.surface = t.surface;
    p.surfaceHovered = lift(t.surfaceInput, 0.12f, d);
    p.surfaceActive = lift(t.surfaceInput, 0.20f, d);
    p.border = t.border;
    p.borderHovered = lift(t.border, 0.25f, d);
    p.codeBackground = t.codeBackground;
    p.accent = t.accent;
    p.accentHovered = lift(t.accent, 0.15f, d);
    p.accentActive = lift(t.accent, 0.28f, d);
    // Text on an accent fill: whichever of the theme's own extremes contrasts
    // more, rather than assuming white reads on every accent.
    p.accentText = contrast_ratio(t.accent, t.text) >= contrast_ratio(t.accent, t.background) ? t.text : t.background;
    p.success = t.success;
    p.warning = t.warning;
    p.danger = t.danger;
    p.neutral = t.textFaint;
    p.successFill = with_alpha(t.success, 56);
    p.warningFill = with_alpha(t.warning, 56);
    p.dangerFill = with_alpha(t.danger, 56);
    p.neutralFill = with_alpha(t.textFaint, 40);
    p.accentFill = with_alpha(t.accent, 56);
    return p;
}

const Palette& palette() { return gPalette; }
int current_theme() { return gTheme; }
unsigned apply_count_for_tests() { return gApplyCount; }

void apply_appearance_now(int theme, float uiScale, float dpiScale) {
    ++gApplyCount;
    gTheme = clamp_theme(theme);
    gUiScale = sane(uiScale);
    gDpiScale = sane(dpiScale);
    const ThemeTokens& t = kThemes[gTheme];
    const bool d = t.dark;
    gPalette = build_palette(t);

    // Start from a matching base so any ImGui color not named below stays
    // legible if a future ImGui adds new ones.
    if (d) ImGui::StyleColorsDark(); else ImGui::StyleColorsLight();
    ImGuiStyle& s = ImGui::GetStyle();

    // Metrics: assigned from constants, never read-modify-write, so a re-apply
    // lands on exactly the same numbers before scaling.
    s.WindowPadding = ImVec2(12, 12);
    s.FramePadding = ImVec2(10, 6);
    s.CellPadding = ImVec2(6, 4);
    s.ItemSpacing = ImVec2(8, 7);
    s.ItemInnerSpacing = ImVec2(6, 5);
    s.IndentSpacing = 21.0f;
    s.ScrollbarSize = 12.0f;
    s.GrabMinSize = 10.0f;
    s.WindowBorderSize = 0.0f;
    s.ChildBorderSize = 1.0f;
    s.FrameBorderSize = 0.0f;
    s.PopupBorderSize = 1.0f;
    s.TabBorderSize = 0.0f;
    s.WindowRounding = 6.0f;
    s.ChildRounding = 8.0f;
    s.FrameRounding = 6.0f;
    s.PopupRounding = 6.0f;
    s.ScrollbarRounding = 6.0f;
    s.GrabRounding = 6.0f;
    s.TabRounding = 6.0f;
    s.WindowTitleAlign = ImVec2(0.0f, 0.5f);

    // ScaleAllSizes also scales these. They keep ImGui's own defaults, but must
    // still be assigned here or they carry the previous apply's scaled value
    // into the next ScaleAllSizes and compound. ImGuiStyle::ImGuiStyle() in
    // imgui.cpp is the authority for every value below.
    s.WindowMinSize = ImVec2(32, 32);
    s.WindowBorderHoverPadding = 4.0f;
    s.TouchExtraPadding = ImVec2(0, 0);
    s.ColumnsMinSpacing = 6.0f;
    s.LogSliderDeadzone = 4.0f;
    s.ImageBorderSize = 0.0f;
    s.TabCloseButtonMinWidthSelected = -1.0f;
    s.TabCloseButtonMinWidthUnselected = 0.0f;
    s.TabBarOverlineSize = 1.0f;
    s.TabMinWidthBase = 1.0f;
    s.TabMinWidthShrink = 80.0f;
    s.SeparatorTextPadding = ImVec2(20.0f, 3.0f);
    s.DockingSeparatorSize = 2.0f;
    s.DisplayWindowPadding = ImVec2(19, 19);
    s.DisplaySafeAreaPadding = ImVec2(3, 3);
    s.MouseCursorScale = 1.0f;
    s.ScrollbarPadding = 2.0f;
    s.ImageRounding = 0.0f;
    s.TabBarBorderSize = 1.0f;
    s.TreeLinesSize = 1.0f;
    s.TreeLinesRounding = 0.0f;
    s.DragDropTargetRounding = 0.0f;
    s.DragDropTargetBorderSize = 2.0f;
    s.DragDropTargetPadding = 3.0f;
    s.ColorMarkerSize = 3.0f;
    s.SeparatorSize = 1.0f;
    s.SeparatorTextBorderSize = 3.0f;

    auto V = [](ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); };
    auto L = [&](ImU32 c, float amount) { return V(lift(c, amount, d)); };
    auto A = [&](ImU32 c, float alpha) { ImVec4 v = V(c); v.w = alpha; return v; };

    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = V(t.text);
    c[ImGuiCol_TextDisabled] = V(t.textFaint);
    c[ImGuiCol_TextSelectedBg] = V(t.selection);
    c[ImGuiCol_TextLink] = V(t.link);
    c[ImGuiCol_WindowBg] = V(t.background);
    c[ImGuiCol_ChildBg] = V(t.surface);
    c[ImGuiCol_PopupBg] = V(t.surfacePopup);
    c[ImGuiCol_Border] = V(t.border);
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = V(t.surfaceInput);
    c[ImGuiCol_FrameBgHovered] = L(t.surfaceInput, 0.08f);
    c[ImGuiCol_FrameBgActive] = L(t.surfaceInput, 0.14f);
    c[ImGuiCol_TitleBg] = V(t.background);
    c[ImGuiCol_TitleBgActive] = V(t.surface);
    c[ImGuiCol_TitleBgCollapsed] = V(t.background);
    c[ImGuiCol_MenuBarBg] = V(t.surface);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = L(t.surfaceInput, 0.10f);
    c[ImGuiCol_ScrollbarGrabHovered] = L(t.surfaceInput, 0.20f);
    c[ImGuiCol_ScrollbarGrabActive] = L(t.surfaceInput, 0.30f);
    c[ImGuiCol_CheckMark] = V(t.accent);
    c[ImGuiCol_SliderGrab] = V(t.accent);
    c[ImGuiCol_SliderGrabActive] = L(t.accent, 0.20f);
    c[ImGuiCol_Button] = V(t.surfaceInput);
    c[ImGuiCol_ButtonHovered] = L(t.surfaceInput, 0.12f);
    c[ImGuiCol_ButtonActive] = L(t.surfaceInput, 0.20f);
    c[ImGuiCol_Header] = V(t.surfaceInput);
    c[ImGuiCol_HeaderHovered] = L(t.surfaceInput, 0.12f);
    c[ImGuiCol_HeaderActive] = L(t.surfaceInput, 0.20f);
    c[ImGuiCol_Separator] = V(t.border);
    c[ImGuiCol_SeparatorHovered] = V(t.accent);
    c[ImGuiCol_SeparatorActive] = V(t.accent);
    c[ImGuiCol_ResizeGrip] = A(t.border, 0.60f);
    c[ImGuiCol_ResizeGripHovered] = V(t.accent);
    c[ImGuiCol_ResizeGripActive] = V(t.accent);
    c[ImGuiCol_InputTextCursor] = V(t.text);
    c[ImGuiCol_Tab] = V(t.background);
    c[ImGuiCol_TabHovered] = L(t.surfaceInput, 0.14f);
    c[ImGuiCol_TabSelected] = V(t.surfaceInput);
    c[ImGuiCol_TabSelectedOverline] = V(t.accent);
    c[ImGuiCol_TabDimmed] = V(t.background);
    c[ImGuiCol_TabDimmedSelected] = V(t.surface);
    c[ImGuiCol_TabDimmedSelectedOverline] = A(t.accent, 0.0f);
    c[ImGuiCol_DockingPreview] = A(t.accent, 0.55f);
    c[ImGuiCol_DockingEmptyBg] = V(t.background);
    c[ImGuiCol_PlotLines] = V(t.textMuted);
    c[ImGuiCol_PlotLinesHovered] = V(t.accent);
    c[ImGuiCol_PlotHistogram] = V(t.warning);
    c[ImGuiCol_PlotHistogramHovered] = L(t.warning, 0.20f);
    c[ImGuiCol_TableHeaderBg] = V(t.surfaceInput);
    c[ImGuiCol_TableBorderStrong] = V(t.border);
    c[ImGuiCol_TableBorderLight] = A(t.border, 0.55f);
    c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt] = d ? ImVec4(1, 1, 1, 0.035f) : ImVec4(0, 0, 0, 0.025f);
    c[ImGuiCol_DragDropTarget] = V(t.accent);
    c[ImGuiCol_NavCursor] = V(t.accent);
    c[ImGuiCol_NavWindowingHighlight] = A(t.text, 0.70f);
    c[ImGuiCol_NavWindowingDimBg] = d ? ImVec4(0.20f, 0.20f, 0.20f, 0.35f) : ImVec4(0.80f, 0.80f, 0.80f, 0.35f);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.04f, 0.04f, 0.05f, 0.65f);
    // A translucent window or popup background renders wrongly once a window
    // is torn out into its own platform window, so force them opaque here
    // rather than relying on every theme author remembering.
    c[ImGuiCol_WindowBg].w = 1.0f;
    c[ImGuiCol_PopupBg].w = 1.0f;

    // ScaleAllSizes also accumulates into the style's internal _MainScale;
    // reset it with the metrics or it compounds across theme changes.
    s._MainScale = 1.0f;
    const float sizeScale = gUiScale * gDpiScale;
    if (sizeScale != 1.0f) s.ScaleAllSizes(sizeScale);
    // Fonts scale separately (ImGui 1.92 dynamic fonts), so user zoom and
    // monitor DPI stay independent and text re-rasterises sharply.
    s.FontScaleMain = gUiScale;
    s.FontScaleDpi = gDpiScale;
}

void pump_appearance(int theme, float uiScale, float dpiScale) {
    if (clamp_theme(theme) == gTheme && sane(uiScale) == gUiScale && sane(dpiScale) == gDpiScale) return;
    apply_appearance_now(theme, uiScale, dpiScale);
}

}
