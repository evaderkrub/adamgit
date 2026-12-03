#include "platform/platform.h"
#include <SDL3/SDL.h>

namespace tpl::platform {
std::filesystem::path executable_directory() { return path_from_utf8(SDL_GetBasePath()); }
namespace host {
void decorate_window(SDL_Window *) {}
void set_dark_title_bar(SDL_Window *, bool) {}
} // namespace host
} // namespace tpl::platform
