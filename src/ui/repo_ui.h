#pragma once
#include "app/state.h"
#include "imgui.h"
namespace tpl::ui {
void repo_file_menu(app::AppState &);
void repo_menus(app::AppState &);
void repo_toolbar(app::AppState &);
void draw_repository(app::AppState &, ImTextureID icon);
void repo_dialog(app::AppState &, app::Action, std::string value = {}, std::string extra = {});
void repo_run(app::AppState &, app::Action, std::string value = {}, std::string extra = {});
void hosted_window(app::AppState &, app::Tab &);
void repo_dialogs(app::AppState &);
void repo_select(app::Tab &, std::string revision, std::string path = {}, bool staged = false);
} // namespace tpl::ui
