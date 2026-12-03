// Token-based theming.
//
// A theme is 17 semantic colors. Everything else -- the ~50 ImGui style
// colors and the style metrics -- is derived from them, so adding a theme
// means picking 17 colors rather than maintaining a 50-entry list by hand and
// hoping nothing was missed.
#pragma once
#include "imgui.h"

namespace tpl::ui {

struct ThemeTokens {
    const char* name;
    bool dark; // chooses the ImGui base style to layer over

    ImU32 background;    // window bg -- must be opaque
    ImU32 surface;       // panels, child regions
    ImU32 surfaceInput;  // text fields, buttons
    ImU32 surfacePopup;  // menus, combos, tooltips -- must be opaque
    ImU32 border;

    ImU32 text;
    ImU32 textMuted;
    ImU32 textFaint;

    ImU32 accent;
    ImU32 link;

    ImU32 codeBackground;
    ImU32 inlineCodeBackground;
    ImU32 inlineCodeText;

    ImU32 selection; // carries its own alpha; drawn over content

    ImU32 success;
    ImU32 warning;
    ImU32 danger;
};

// Colors custom widgets draw with. Rebuilt whenever a theme is applied.
struct Palette {
    ImU32 text, textMuted, textFaint;
    ImU32 heading;
    ImU32 rule;
    ImU32 link;

    ImU32 background;
    ImU32 surface, surfaceHovered, surfaceActive;
    ImU32 border, borderHovered;

    ImU32 codeBackground;

    ImU32 accent, accentHovered, accentActive, accentText;

    ImU32 success, warning, danger, neutral;

    // Status fills: the state color at low alpha, for filled backgrounds.
    ImU32 successFill, warningFill, dangerFill, neutralFill, accentFill;
};

int theme_count();
const ThemeTokens& theme_at(int index); // clamps to range
int theme_index_by_name(const char* name); // 0 if unknown

const Palette& palette();
Palette build_palette(const ThemeTokens& tokens);

// Blend toward white on dark themes, toward black on light ones, so one
// "slightly brighter on hover" rule reads correctly in both directions.
ImU32 lift(ImU32 color, float amount, bool dark);
ImU32 with_alpha(ImU32 color, int alpha);

// WCAG relative-luminance contrast ratio, 1.0 .. 21.0. Alpha is ignored.
float contrast_ratio(ImU32 a, ImU32 b);

// Rebuilds the whole ImGui style -- colors and metrics -- from the theme's
// tokens, then scales metrics by uiScale * dpiScale and fonts to match.
//
// Metrics are reset from constants on every call because ScaleAllSizes
// multiplies whatever is there; without the reset, every theme change would
// compound the scale.
//
// Call between frames only: replacing the style mid-frame leaves the rest of
// that frame with inconsistent metrics.
void apply_appearance_now(int theme, float uiScale, float dpiScale);

// Re-applies only when the theme, scale or DPI differ from what is live, so it
// is cheap to call immediately before every ImGui::NewFrame().
void pump_appearance(int theme, float uiScale, float dpiScale);

int current_theme();

// Number of times the style has actually been rebuilt. Lets tests prove a
// pump did (or did not) do work.
unsigned apply_count_for_tests();

}
