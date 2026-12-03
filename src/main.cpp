#ifndef SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#endif
#include "platform/platform.h"

int main(int argc, char** argv) {
    return tpl::platform::run(argc, argv);
}
