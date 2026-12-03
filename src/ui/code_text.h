#pragma once
#include "imgui.h"
#include <string_view>
namespace tpl::ui {
void draw_code_line(ImVec2 pos, std::string_view line, ImU32 normal);
}
