cmake_minimum_required(VERSION 3.24)
cmake_policy(SET CMP0091 NEW)
# Renaming the app: change the project name and APP_DISPLAY_NAME here; every
# window title, log line and staged folder follows from these two values.
project(adamgit VERSION 0.1.0 LANGUAGES C CXX)
set(APP_DISPLAY_NAME "adamgit")

# Keep libgit2's cached C90/strict defaults from leaking into SDL and libssh2.
set(CMAKE_C_STANDARD 11 CACHE STRING "C standard for native dependencies" FORCE)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON CACHE BOOL "Native dependencies require POSIX/GNU C extensions" FORCE)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Static CRT: the staged folder must run on a machine with no redistributable installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(FATAL_ERROR "Use an out-of-source build directory (see README.md)")
endif()

include(FetchContent)
include(CTest)
set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
# Pinned to exact commits (SDL 3.2.28, Dear ImGui 1.92.x docking, matching test
# engine) that are known to build together; a moving branch would let an
# upstream change break a build nobody touched.
FetchContent_Declare(SDL3 URL https://github.com/libsdl-org/SDL/archive/7f3ae3d57459e59943a4ecfefc8f6277ec6bf540.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(imgui URL https://github.com/ocornut/imgui/archive/9acdfbf46810c0c74ab281ce04122c4149ae8bd1.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(textedit URL https://github.com/goossens/ImGuiColorTextEdit/archive/e110457ce10761b4568189765cbe7fb0dc39c47b.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(SDL3 imgui textedit)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_CLI OFF CACHE BOOL "" FORCE)
set(STATIC_CRT ON CACHE BOOL "" FORCE)
set(USE_BUNDLED_ZLIB ON CACHE BOOL "" FORCE)
set(REGEX_BACKEND builtin CACHE STRING "" FORCE)
if(UNIX AND NOT APPLE)
  set(OPENSSL_USE_STATIC_LIBS TRUE)
endif()
set(ADAMGIT_TESTING ${BUILD_TESTING})
set(BUILD_TESTING OFF)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_STATIC_LIBS ON CACHE BOOL "" FORCE)
set(ENABLE_ZLIB_COMPRESSION OFF CACHE BOOL "" FORCE)
if(WIN32)
  set(CRYPTO_BACKEND WinCNG CACHE STRING "" FORCE)
  set(ENABLE_ECDSA_WINCNG ON CACHE BOOL "" FORCE)
else()
  set(CRYPTO_BACKEND OpenSSL CACHE STRING "" FORCE)
  set(OPENSSL_USE_STATIC_LIBS TRUE)
endif()
FetchContent_Declare(sshcore URL https://github.com/libssh2/libssh2/archive/a312b43325e3383c865a87bb1d26cb52e3292641.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(sshcore)
set(BUILD_TESTING ${ADAMGIT_TESTING})
set(LIBSSH2_INCLUDE_DIR "${sshcore_SOURCE_DIR}/include")
set(LIBSSH2_LIBRARY libssh2_static)
set(USE_SSH libssh2 CACHE STRING "" FORCE)
# libgit2 probes system pkg-config before checking CMake targets. Select the
# fetched SSH library explicitly, including on machines with a MinGW SDK.
FetchContent_Declare(gitcore URL https://github.com/libgit2/libgit2/archive/f7164261c9bc0a7e0ebf767c584e5192810a8b24.tar.gz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE SOURCE_SUBDIR adamgit-managed)
FetchContent_MakeAvailable(gitcore)
set(ssh_selector "${gitcore_SOURCE_DIR}/cmake/SelectSSH.cmake")
file(READ "${ssh_selector}" ssh_selection)
if(ssh_selection MATCHES "find_pkglibraries\\(LIBSSH2 libssh2\\)")
  string(REPLACE "find_pkglibraries(LIBSSH2 libssh2)" "set(LIBSSH2_FOUND TRUE)\n  set(LIBSSH2_LIBRARIES libssh2_static)\n  set(LIBSSH2_INCLUDE_DIRS \"\${sshcore_SOURCE_DIR}/include\")" ssh_selection "${ssh_selection}")
  file(WRITE "${ssh_selector}" "${ssh_selection}")
endif()
add_subdirectory("${gitcore_SOURCE_DIR}" "${gitcore_BINARY_DIR}" EXCLUDE_FROM_ALL)
target_include_directories(libgit2package INTERFACE "$<BUILD_INTERFACE:${gitcore_BINARY_DIR}/include>")


FetchContent_Declare(vterm URL https://github.com/neovim/libvterm/archive/934bc2fbf21800ac3458a499df8820ca5fb45fd3.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(vterm)
file(GLOB VTERM_SOURCES CONFIGURE_DEPENDS "${vterm_SOURCE_DIR}/src/*.c")
add_library(terminal_screen STATIC ${VTERM_SOURCES})
target_include_directories(terminal_screen PUBLIC "${vterm_SOURCE_DIR}/include")
set_target_properties(terminal_screen PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED YES)
if(MSVC)
  target_compile_definitions(terminal_screen PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

set(BUILD_CURL_EXE OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING_SAVED ${BUILD_TESTING})
set(BUILD_TESTING OFF)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_LIBCURL_DOCS OFF CACHE BOOL "" FORCE)
set(BUILD_MISC_DOCS OFF CACHE BOOL "" FORCE)
set(ENABLE_CURL_MANUAL OFF CACHE BOOL "" FORCE)
foreach(protocol DICT FILE FTP GOPHER IMAP IPFS LDAP LDAPS MQTT POP3 RTSP SMB SMTP TELNET TFTP WS)
  set(CURL_DISABLE_${protocol} ON CACHE BOOL "" FORCE)
endforeach()
set(CURL_USE_LIBPSL OFF CACHE BOOL "" FORCE)
set(CURL_USE_LIBSSH2 OFF CACHE BOOL "" FORCE)
set(CURL_USE_LIBSSH OFF CACHE BOOL "" FORCE)
set(CURL_ZLIB OFF CACHE STRING "" FORCE)
set(CURL_BROTLI OFF CACHE STRING "" FORCE)
set(CURL_ZSTD OFF CACHE STRING "" FORCE)
set(USE_NGHTTP2 OFF CACHE BOOL "" FORCE)
set(USE_LIBIDN2 OFF CACHE BOOL "" FORCE)
if(WIN32)
  set(CURL_USE_SCHANNEL ON CACHE BOOL "" FORCE)
  set(CURL_USE_OPENSSL OFF CACHE BOOL "" FORCE)
else()
  set(OPENSSL_USE_STATIC_LIBS TRUE)
endif()
FetchContent_Declare(curl URL https://github.com/curl/curl/archive/3163ec065643ba20709f190111f42c3e1fe95273.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(json URL https://github.com/nlohmann/json/archive/55f93686c01528224f448c19128836e7df245f72.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(curl json)
set(BUILD_TESTING ${BUILD_TESTING_SAVED})

# One generated header carries the names to C++ and the resource compiler alike.
configure_file(src/app_info.h.in "${CMAKE_BINARY_DIR}/generated/app_info.h" @ONLY)

function(app_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
  target_include_directories(${target} PRIVATE "${CMAKE_BINARY_DIR}/generated")
endfunction()

include(cmake/OpenPGP.cmake)

# Application state has no window or ImGui dependency, so console tests link it alone.
add_library(app_core STATIC src/app/state.cpp src/app/graph.cpp src/app/conflict.cpp src/app/hosting.cpp src/platform/hosting.cpp
  src/platform/git_sign.cpp src/platform/git_actions.cpp src/platform/git_replay.cpp src/platform/git_diff.cpp src/platform/git_remote.cpp
  src/platform/git_snapshot.cpp)
target_include_directories(app_core PUBLIC src)
target_link_libraries(app_core PUBLIC openpgp libgit2package CURL::libcurl nlohmann_json::nlohmann_json)
app_warnings(app_core)

set(IMGUI_SOURCES ${textedit_SOURCE_DIR}/TextEditor.cpp ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp
  ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp)
# Built twice: once plain for the app, once with the test-engine hooks for the
# UI test binary, so the shipped executable carries no test code.
function(make_imgui target)
  add_library(${target} STATIC ${IMGUI_SOURCES})
  target_include_directories(${target} PUBLIC ${textedit_SOURCE_DIR} ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends ${imgui_SOURCE_DIR}/misc/cpp)
  target_link_libraries(${target} PUBLIC SDL3::SDL3-static)
endfunction()
make_imgui(app_imgui)

set(DESKTOP_SOURCES src/main.cpp src/platform/desktop.cpp src/platform/session.cpp src/platform/terminal.cpp src/ui/workspace.cpp src/ui/repo_commands.cpp src/ui/repo_panels.cpp src/ui/code_text.cpp src/ui/hosting.cpp src/ui/theme.cpp)
if(WIN32)
  list(APPEND DESKTOP_SOURCES src/platform/host_windows.cpp)
  set(HOST_LIBRARIES dwmapi terminal_screen)
  set(APP_RESOURCE src/platform/app.rc)
  set_property(SOURCE ${APP_RESOURCE} APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/assets/icons/app.ico")
else()
  list(APPEND DESKTOP_SOURCES src/platform/host_sdl.cpp)
  set(HOST_LIBRARIES terminal_screen)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND HOST_LIBRARIES util)
  endif()
endif()

set(STAGE_DIR "${CMAKE_BINARY_DIR}/portable/${PROJECT_NAME}")
function(stage_gecko target)
  set(icon "${CMAKE_SOURCE_DIR}/assets/icons/gecko.bmp")
  set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${icon}")
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${target}>/assets/icons"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${icon}" "$<TARGET_FILE_DIR:${target}>/assets/icons/gecko.bmp")
endfunction()
add_executable(${PROJECT_NAME} WIN32 ${DESKTOP_SOURCES} ${APP_RESOURCE})
stage_gecko(${PROJECT_NAME})
target_link_libraries(${PROJECT_NAME} PRIVATE app_core app_imgui ${HOST_LIBRARIES})
target_include_directories(${PROJECT_NAME} PRIVATE assets/icons)
app_warnings(${PROJECT_NAME})
set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY LINK_DEPENDS
  "${CMAKE_SOURCE_DIR}/README.md" "${CMAKE_SOURCE_DIR}/assets/NOTICE.md" "${CMAKE_SOURCE_DIR}/docs/screenshot.png")
# Everything the app needs at runtime is staged into this one folder.
set_target_properties(${PROJECT_NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${STAGE_DIR}")
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/docs"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/docs/screenshot.png" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/docs/screenshot.png"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/LICENSE" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/LICENSE"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/assets/NOTICE.md" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets/NOTICE.md"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/fonts" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets/fonts"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/licenses" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets/licenses"
  COMMAND ${CMAKE_COMMAND} "-DCARGO=${CARGO}" "-DMANIFEST=${pgp_manifest}" "-DDEST=$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets/licenses/openpgp" -P "${CMAKE_SOURCE_DIR}/cmake/StageCryptoLicenses.cmake"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${sshcore_SOURCE_DIR}/COPYING" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets/licenses/libssh2.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${textedit_SOURCE_DIR}/LICENSE" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets/licenses/texteditor.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${curl_SOURCE_DIR}/COPYING" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets/licenses/curl.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${json_SOURCE_DIR}/LICENSE.MIT" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets/licenses/json.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${vterm_SOURCE_DIR}/LICENSE" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets/licenses/libvterm.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${gitcore_SOURCE_DIR}/COPYING" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets/licenses/libgit2.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/README.md" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/README.md")

if(BUILD_TESTING)
  add_executable(repository_tests tests/repository_tests.cpp)
  target_link_libraries(repository_tests PRIVATE app_core)
  app_warnings(repository_tests)
  add_test(NAME repository COMMAND repository_tests)
  add_executable(model_tests tests/model_tests.cpp)
  target_link_libraries(model_tests PRIVATE app_core)
  app_warnings(model_tests)
  add_test(NAME model COMMAND model_tests)

  # The staged app must start and render from its own folder.
  add_test(NAME smoke COMMAND ${PROJECT_NAME} --smoke)
  set_tests_properties(smoke PROPERTIES TIMEOUT 60 WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")

  FetchContent_Declare(imgui_test_engine URL https://github.com/ocornut/imgui_test_engine/archive/fdc1cb0930fa9bc2bef1d884bf2c10b570d29170.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(imgui_test_engine)
  make_imgui(app_imgui_testing)
  target_compile_definitions(app_imgui_testing PUBLIC IMGUI_ENABLE_TEST_ENGINE IMGUI_TEST_ENGINE_ENABLE_COROUTINE_STDTHREAD_IMPL=1 IMGUI_TEST_ENGINE_ENABLE_CAPTURE=0)
  file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS "${imgui_test_engine_SOURCE_DIR}/imgui_test_engine/*.cpp")
  add_library(app_test_engine STATIC ${ENGINE_SOURCES})
  target_include_directories(app_test_engine PUBLIC ${imgui_test_engine_SOURCE_DIR})
  target_link_libraries(app_test_engine PUBLIC app_imgui_testing)
  target_compile_definitions(app_test_engine PRIVATE _CRT_SECURE_NO_WARNINGS)

  # The end-to-end binary is the real application with the test engine linked in.
  add_executable(ui_tests ${DESKTOP_SOURCES} tests/ui_tests.cpp)
  stage_gecko(ui_tests)
  target_compile_definitions(ui_tests PRIVATE TPL_TESTING SDL_MAIN_HANDLED)
  target_include_directories(ui_tests PRIVATE assets/icons)
  target_link_libraries(ui_tests PRIVATE app_core app_test_engine ${HOST_LIBRARIES})
  app_warnings(ui_tests)
  set_target_properties(ui_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
  add_custom_command(TARGET ui_tests POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/fonts" "$<TARGET_FILE_DIR:ui_tests>/assets/fonts")
  add_test(NAME ui_end_to_end COMMAND ui_tests)
  # Run from a directory other than the executable's so asset lookup is
  # proven independent of the working directory.
  set_tests_properties(ui_end_to_end PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
