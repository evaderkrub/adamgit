#pragma once
#include <filesystem>
#include <string>

struct SDL_Window;

namespace tpl::platform {

// Window, renderer and frame loop. Returns the process exit code.
int run(int argc, char **argv);
bool open_browser(const std::string &url, std::string &error);

// Every runtime path hangs off this, never the working directory, so the
// staged folder works from a shortcut, another drive or a test harness.
std::filesystem::path executable_directory();

std::filesystem::path path_from_utf8(const std::string &text);
std::string path_to_utf8(const std::filesystem::path &path);
bool read_file(const std::filesystem::path &path, std::string &content, std::string &error);
// Writes to a sibling temporary file and renames it over the target, so a
// crash mid-write cannot leave a truncated settings file behind.
bool write_file(const std::filesystem::path &path, const std::string &content, std::string &error);

// Native pieces, implemented per operating system.
namespace host {
void decorate_window(SDL_Window *window);
// Matches the system title bar to the theme so a light caption never sits above a dark interface.
void set_dark_title_bar(SDL_Window *window, bool dark);
} // namespace host

} // namespace tpl::platform
