#pragma once
#include "app/state.h"
#include "imgui.h"

namespace tpl::ui {

struct Fonts {
    ImFont *regular = nullptr;
    ImFont *bold = nullptr;
    ImFont *italic = nullptr;
    ImFont *mono = nullptr;
};
void set_fonts(Fonts fonts);
const Fonts &fonts();

// Window titles double as test-engine references, so they live in one place.
inline constexpr const char *kWelcomeWindow = "Repositories";
inline constexpr const char *kHomeWindow = "History";
inline constexpr const char *kInspectorWindow = "Changes";
inline constexpr const char *kLogWindow = "Patch";
inline constexpr const char *kAboutPopup = "About";
inline constexpr const char *kErrorPopup = "Something went wrong";

// Draws one frame of the whole interface. Reads and edits `state` but owns
// nothing; everything persistent lives in app::AppState.
void draw_workspace(app::AppState &state, ImTextureID icon);

} // namespace tpl::ui
