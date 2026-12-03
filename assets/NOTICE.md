# Bundled assets

| File | Source | License |
| --- | --- | --- |
| `fonts/OpenSans-Regular.ttf`, `OpenSans-SemiBold.ttf`, `OpenSans-Italic.ttf` | Open Sans, Google Fonts | SIL Open Font License 1.1 (`licenses/OFL-OpenSans.txt`) |
| `fonts/FiraCode-Regular.ttf` | Fira Code, github.com/tonsky/FiraCode | SIL Open Font License 1.1 (`licenses/OFL-FiraCode.txt`) |
| `fonts/MaterialIcons-Regular.ttf` | Material Icons, github.com/google/material-design-icons | Apache 2.0 (`licenses/Material-Icons.txt`) |
| `icons/IconsMaterialDesign.h` | IconFontCppHeaders, github.com/juliettef/IconFontCppHeaders | zlib |
| `icons/gecko.png`, `icons/gecko.bmp`, `icons/app.ico` | Original GitSlop gecko artwork, packaged by `tools/make_icon.ps1` | Same as this project |

SDL3, Dear ImGui and the Dear ImGui Test Engine are fetched at configure time;
their licenses are in `licenses/`. The test engine is linked only into the
separate `ui_tests` binary, never into the application that is staged.

The staged license directory also includes notices for libgit2 and its bundled
components, libssh2, libcurl, nlohmann/json, libvterm and ImGuiColorTextEdit.
The `openpgp/` subdirectory contains the license files distributed with the
locked rPGP dependency tree. GitSlop uses these libraries for Git storage,
network transport, the code editor, terminal emulation and commit signing.
