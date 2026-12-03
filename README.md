# C++ App Template

![The template's docked workspace in the Ember Dark theme](docs/screenshot.png)

A blank native desktop application to start new tools from: C++20, SDL3 for the
window and input, and Dear ImGui (docking branch) for the interface. It opens a
docked workspace with a Home page, an Inspector and a Log, a menu bar and a
status bar, five themes, interface scaling and a modal About box. There is no
real functionality yet; that is the point. Replace the panels with your own.

The build is portable: one folder holding the executable and its assets, with
SDL3, Dear ImGui and the C runtime linked statically. Copy the folder to another
Windows machine and run it; no redistributable or installer is needed.

## What is already wired up

- **Docking workspace** with a default layout, saved to `layout.ini` beside the
  executable. *View > Reset layout* rebuilds it.
- **Themes**: Ember Dark, Slate Dark, Light, Midnight and Nord. Each is 17
  semantic color tokens; every ImGui color and the widget palette are derived
  from them (`src/ui/theme.cpp`). The Windows title bar follows the theme.
- **Interface scaling** from 70% to 200%: *View > Interface scale*, the
  Inspector's slider, Ctrl+= / Ctrl+- / Ctrl+0, or Ctrl+mouse wheel. Fonts are
  re-rasterised at the new size, so text stays sharp. Monitor DPI is applied
  separately and on top.
- **Settings** (theme, scale, panel visibility) in `settings.ini` beside the
  executable, written as soon as they change. A malformed file is reported in a
  modal and replaced with defaults rather than half-applied.
- **Modal dialogs**: About (Help > About, F1) and a general error modal driven
  by `AppState::error`.
- **Fonts and icons**: Open Sans, Fira Code and Material Icons, with icons
  merged into the proportional faces so any label can carry one.
- **Tests**: console model tests, a smoke run of the staged app, and end-to-end
  tests that drive the real interface through the Dear ImGui Test Engine.

## Building

Requires Visual Studio 2022 or later with the C++ workload (MSVC, CMake 3.24+
and Ninja ship with it) and an internet connection for the first configure.

```powershell
./build.ps1              # configure, build, run all tests (Release)
./build.ps1 -SkipTests
./build.ps1 debug
```

`build.ps1` enters the Visual Studio developer shell itself. From a developer
prompt you can also use the presets directly:

```powershell
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Build output goes to `C:/buildfiles/<folder name>/<config>`. The application is
staged in `portable/davecpptemplate/` inside that directory:

```
portable/davecpptemplate/
  davecpptemplate.exe
  README.md
  assets/fonts/      Open Sans, Fira Code, Material Icons
  assets/licenses/   upstream licenses
```

Every runtime path is resolved from the executable's own directory, never the
working directory, so the folder works from a shortcut or another drive.

## Tests

| Test | What it proves |
| --- | --- |
| `model` | `tests/model_tests.cpp`: scale rules, settings parsing and round-trip, commands, log limit. No window. |
| `smoke` | The staged executable starts from its own folder, renders ten frames and exits cleanly. |
| `ui_end_to_end` | `tests/ui_tests.cpp`: the real app with the test engine linked in. Panels dock, buttons update state, About is modal, scaling and themes apply to the live style, panels toggle, errors show modally, Exit is requested. Runs from a different working directory on purpose. |

Set `APP_TEST_SCREENSHOTS` to a folder before running `ui_tests.exe` to save a
BMP of each key screen for review.

## Layout

```
CMakeLists.txt          project name, display name, version, pinned dependencies
src/main.cpp            entry point, nothing else
src/app_info.h.in       names and version, generated into the build directory
src/app/                application state and logic, no ImGui calls
src/ui/                 everything that draws: workspace, theme
src/platform/           frame loop, files, Windows-specific window touches
assets/                 fonts, icons, licenses
tests/                  console and end-to-end test binaries
tools/make_icon.ps1     regenerates assets/icons/app.ico
```

Conventions: `/W4 /permissive-` with warnings treated as real; drawing code
reads application state but does not own it; no exceptions cross module
boundaries (failures come back as `bool` plus an error string); comments say
why, not what.

## Starting a new app from this template

1. Copy the repository (or use it as a GitHub template) into a new folder.
2. In `CMakeLists.txt` change `project(davecpptemplate ...)` and
   `APP_DISPLAY_NAME`. The executable, staged folder, window title, About box
   and file properties all follow.
3. Optionally recolor the icon in `tools/make_icon.ps1` and run it.
4. Put your state in `src/app/`, your panels in `src/ui/`, and add them to the
   default dock layout in `build_default_layout()` (`src/ui/workspace.cpp`).
5. Add model tests for the state and UI tests for the panels.

## Dependencies

Fetched by CMake at pinned commits and linked statically:

- [SDL 3.2](https://github.com/libsdl-org/SDL) (zlib license)
- [Dear ImGui 1.92, docking](https://github.com/ocornut/imgui) (MIT)
- [Dear ImGui Test Engine](https://github.com/ocornut/imgui_test_engine), test binary only (see its license)

Bundled fonts and icons are listed with their licenses in `assets/NOTICE.md`.

## License

MIT, see [LICENSE](LICENSE). Third-party components keep their own licenses
(`assets/licenses/`). Note that the Dear ImGui Test Engine, used only by the
test binary, has its own license with conditions for commercial use.
