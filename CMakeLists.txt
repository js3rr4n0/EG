cmake_minimum_required(VERSION 3.20)
project(EmberEngine VERSION 4.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(EMBER_BUILD_EDITOR "Build the Ember editor" ON)
if(ANDROID)
  set(EMBER_BUILD_EDITOR OFF)
endif()

include(FetchContent)
set(FETCHCONTENT_QUIET ON)

# ---- Third-party dependencies (pinned) -------------------------------------
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
if(ANDROID)   # only its header: engine/android/AndroidMain.cpp does the work of GLFW there
  FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git GIT_TAG 3.4 GIT_SHALLOW TRUE SOURCE_SUBDIR _no_cmake_)
else()
  FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git GIT_TAG 3.4 GIT_SHALLOW TRUE)
endif()
FetchContent_Declare(glm GIT_REPOSITORY https://github.com/g-truc/glm.git GIT_TAG 1.0.1 GIT_SHALLOW TRUE)
FetchContent_Declare(entt GIT_REPOSITORY https://github.com/skypjack/entt.git GIT_TAG v3.13.2 GIT_SHALLOW TRUE)
FetchContent_Declare(json GIT_REPOSITORY https://github.com/nlohmann/json.git GIT_TAG v3.11.3 GIT_SHALLOW TRUE)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.93.1-docking GIT_SHALLOW TRUE SOURCE_SUBDIR _no_cmake_)
FetchContent_Declare(imguizmo GIT_REPOSITORY https://github.com/CedricGuillemet/ImGuizmo.git GIT_TAG 5b473bc30438dc128520b90b688745bca85c4a91 SOURCE_SUBDIR _no_cmake_)
FetchContent_Declare(miniaudio GIT_REPOSITORY https://github.com/mackron/miniaudio.git GIT_TAG 0.11.21 GIT_SHALLOW TRUE SOURCE_SUBDIR _no_cmake_)
FetchContent_Declare(cgltf GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git GIT_TAG v1.15 GIT_SHALLOW TRUE SOURCE_SUBDIR _no_cmake_)
FetchContent_Declare(ufbx GIT_REPOSITORY https://github.com/ufbx/ufbx.git GIT_TAG v0.24.0 GIT_SHALLOW TRUE SOURCE_SUBDIR _no_cmake_)
FetchContent_Declare(stb GIT_REPOSITORY https://github.com/nothings/stb.git GIT_TAG master GIT_SHALLOW TRUE SOURCE_SUBDIR _no_cmake_)
FetchContent_Declare(lua GIT_REPOSITORY https://github.com/lua/lua.git GIT_TAG v5.4.7 GIT_SHALLOW TRUE SOURCE_SUBDIR _no_cmake_)

set(JSON_BuildTests OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(glfw glm entt json imgui imguizmo miniaudio stb cgltf ufbx lua)

if(ANDROID)
  add_library(glfw INTERFACE)
  target_include_directories(glfw INTERFACE ${glfw_SOURCE_DIR}/include)
endif()

# Lua 5.4 (4.0: scripts), the library without its stand-alone programs and tests
file(GLOB LUA_SOURCES ${lua_SOURCE_DIR}/*.c)
list(FILTER LUA_SOURCES EXCLUDE REGEX "/(lua|luac|onelua|ltests)\\.c$")
add_library(lua STATIC ${LUA_SOURCES})
target_include_directories(lua PUBLIC ${lua_SOURCE_DIR})
set_target_properties(lua PROPERTIES C_STANDARD 99 LINKER_LANGUAGE C)
if(UNIX AND NOT APPLE)
  target_compile_definitions(lua PRIVATE LUA_USE_LINUX)
endif()

# glad (generated for OpenGL 3.3 core, vendored)
option(EMBER_GLES "Draw with OpenGL ES 3 (phones; also runs on Linux to test it)" ${ANDROID})
if(EMBER_GLES)
  add_library(glad STATIC third_party/glad_es/src/gles2.c)
  target_include_directories(glad PUBLIC third_party/glad_es/include)
  target_compile_definitions(glad PUBLIC EMBER_GLES=1 IMGUI_IMPL_OPENGL_ES3)
else()
  add_library(glad STATIC third_party/glad/src/gl.c)
  target_include_directories(glad PUBLIC third_party/glad/include)
endif()

# ---- Engine library ---------------------------------------------------------
file(GLOB_RECURSE EMBER_SOURCES CONFIGURE_DEPENDS engine/src/*.cpp)
add_library(ember STATIC ${EMBER_SOURCES} ${ufbx_SOURCE_DIR}/ufbx.c)
target_include_directories(ember PUBLIC engine/include
  ${miniaudio_SOURCE_DIR} ${stb_SOURCE_DIR} ${cgltf_SOURCE_DIR} ${ufbx_SOURCE_DIR})
target_link_libraries(ember PUBLIC glfw glad glm::glm EnTT::EnTT nlohmann_json::nlohmann_json)
if(ANDROID)
  target_link_libraries(ember PUBLIC android log EGL GLESv3 dl m)
elseif(UNIX AND NOT APPLE)
  target_link_libraries(ember PUBLIC pthread dl m)
endif()
target_compile_definitions(ember PUBLIC GLM_ENABLE_EXPERIMENTAL GLFW_INCLUDE_NONE
  EMBER_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets")

# ---- Game code (native scripts shared by player and editor) ----------------
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS game/*.cpp)
add_library(ember_game OBJECT ${GAME_SOURCES})  # OBJECT so script registration is never stripped
target_link_libraries(ember_game PUBLIC ember lua)

# ---- Dear ImGui (editor UI + in-game HUD/menus) -----------------------------
add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/imgui_demo.cpp
  $<$<NOT:$<BOOL:${ANDROID}>>:${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp>
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
  ${imguizmo_SOURCE_DIR}/src/ImGuizmo.cpp)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends ${imguizmo_SOURCE_DIR}/src)
target_link_libraries(imgui PUBLIC glfw)

# Built-in options menu / performance overlay for games (Dear ImGui)
add_library(ember_ui STATIC engine/ui/SettingsMenu.cpp engine/ui/GameHud.cpp engine/ui/GameMenu.cpp)
target_link_libraries(ember_ui PUBLIC ember imgui)

# ---- Player (standalone runtime) --------------------------------------------
if(ANDROID)   # a library that the app loads (android/): libember_player.so
  add_library(ember_player SHARED player/main.cpp engine/android/AndroidMain.cpp ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)
  target_include_directories(ember_player PRIVATE ${ANDROID_NDK}/sources/android/native_app_glue)
  target_link_options(ember_player PRIVATE -u ANativeActivity_onCreate -Wl,-z,max-page-size=16384)
  target_link_libraries(ember_player PRIVATE ember_game ember_ui)
  return()
endif()
add_executable(ember_player player/main.cpp)
target_link_libraries(ember_player PRIVATE ember_game ember_ui)

# ---- Editor ----------------------------------------------------------------
if(EMBER_BUILD_EDITOR)

  file(GLOB_RECURSE EDITOR_SOURCES CONFIGURE_DEPENDS editor/*.cpp)
  add_executable(ember_editor ${EDITOR_SOURCES})
  target_link_libraries(ember_editor PRIVATE ember_game ember_ui)
endif()

# Ship the assets folder next to the binaries
add_custom_target(copy_assets ALL
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:ember_player>/assets
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/samples $<TARGET_FILE_DIR:ember_player>/samples)

if(WIN32)
  target_link_libraries(ember PUBLIC psapi)
endif()

# ---- Tests (headless) --------------------------------------------------------
enable_testing()
add_executable(ember_tests tests/engine_tests.cpp)
target_link_libraries(ember_tests PRIVATE ember_game ember_ui)
add_test(NAME engine_tests COMMAND ember_tests WORKING_DIRECTORY $<TARGET_FILE_DIR:ember_tests>)

# Windows: an icon and version information in every program (Properties > Details). Unsigned programs
# without them look suspicious to antivirus heuristics.
if(WIN32)
  enable_language(RC)
  target_sources(ember_player PRIVATE engine/res/player.rc)
  target_sources(ember_tests PRIVATE engine/res/tests.rc)
  if(EMBER_BUILD_EDITOR)
    target_sources(ember_editor PRIVATE engine/res/editor.rc)
  endif()
endif()
