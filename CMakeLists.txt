cmake_minimum_required(VERSION 3.24)
project(PitWall-ETS2 VERSION 0.11.0 LANGUAGES C CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra -fms-extensions -Wno-language-extension-token -Wno-microsoft)
# Overridden only to test updating from an older version.
set(FAKE_VERSION "" CACHE STRING "Version the program reports instead of its own")
set(APP_VERSION "${PROJECT_VERSION}")
if(FAKE_VERSION)
    set(APP_VERSION "${FAKE_VERSION}")
endif()
add_compile_definitions(PITWALL_VERSION="${APP_VERSION}" UNICODE _UNICODE _WIN32_WINNT=0x0A00)
add_link_options(-static -s)

# Encryption of the link between the driver and the engineer.
add_library(monocypher STATIC thirdparty/monocypher/monocypher.c)
target_include_directories(monocypher SYSTEM PUBLIC thirdparty/monocypher)

# Telemetry plugin loaded by the game.
add_library(ets2-pitwall SHARED src/plugin/plugin.cpp)
set_target_properties(ets2-pitwall PROPERTIES PREFIX "")
target_include_directories(ets2-pitwall PRIVATE src/shared)
target_include_directories(ets2-pitwall SYSTEM PRIVATE thirdparty/scs-sdk/include)

# Race logic and storage: no windows, no UI.
add_library(core STATIC
    src/core/track.cpp src/core/run.cpp src/core/race_engine.cpp src/core/files.cpp
    src/core/store.cpp src/core/road_graph.cpp src/core/game_map.cpp src/core/game_graph.cpp src/core/saves.cpp src/core/demo.cpp
    src/core/archive.cpp src/core/save_cipher.cpp src/core/sii.cpp src/core/garage.cpp src/core/setups.cpp src/core/team.cpp src/core/pit_stop.cpp src/core/standings.cpp src/core/race_event.cpp src/core/sound.cpp)
target_include_directories(core PUBLIC src/core src/shared)
target_include_directories(core SYSTEM PUBLIC thirdparty/nlohmann)

if(EXISTS "${CMAKE_SOURCE_DIR}/src/app/main.cpp")
    # The single executable carries the UI, the plugin and the WebView2 loader as resources.
    add_executable(PitWall-ETS2 WIN32
        src/app/main.cpp src/app/app.cpp src/app/pit.cpp src/app/race.cpp src/app/event.cpp src/app/room.cpp src/app/game.cpp src/app/hud.cpp src/app/telemetry_source.cpp
        src/app/updater.cpp src/app/lang.cpp src/app/channel.cpp src/app/link.cpp src/app/screens.cpp src/app/input.cpp src/app/plugin_file.cpp src/app/game_sound.cpp src/app/sound_capture.cpp
        src/app/resources.rc)
    target_include_directories(PitWall-ETS2 PRIVATE src/app)
    target_include_directories(PitWall-ETS2 SYSTEM PRIVATE thirdparty/webview2)
    target_link_libraries(PitWall-ETS2 PRIVATE core monocypher ole32 shell32 shlwapi gdiplus comdlg32 uuid dwmapi winhttp winmm bcrypt ws2_32 iphlpapi)
    set(UI_JS i18n.js base.js panel.js cities.js world.js map.js widgets.js race.js board.js garage.js team.js room.js atlas.js tracks.js runs.js radio.js screens.js panels.js pit.js pages.js selftest.js main.js)
    list(TRANSFORM UI_JS PREPEND "${CMAKE_SOURCE_DIR}/src/ui/")
    add_custom_command(OUTPUT app.bundle.js COMMAND ${CMAKE_COMMAND} -E cat ${UI_JS} > app.bundle.js DEPENDS ${UI_JS} VERBATIM)
    set(UI_FILES ${CMAKE_SOURCE_DIR}/src/ui/index.html ${CMAKE_SOURCE_DIR}/src/ui/phone.html ${CMAKE_SOURCE_DIR}/src/ui/panel.js ${CMAKE_SOURCE_DIR}/src/ui/app.css ${CMAKE_BINARY_DIR}/app.bundle.js)
    set_source_files_properties(src/app/resources.rc PROPERTIES
        COMPILE_FLAGS "-DPITWALL_NUMBERS=${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0 -I${CMAKE_BINARY_DIR} -I${CMAKE_SOURCE_DIR}"
        OBJECT_DEPENDS "${UI_FILES};${CMAKE_SOURCE_DIR}/assets/pitwall.ico;${CMAKE_BINARY_DIR}/ets2-pitwall.dll")
    add_dependencies(PitWall-ETS2 ets2-pitwall)
endif()

# Car setups from the command line.
add_executable(car src/tools/car.cpp src/app/game.cpp src/app/plugin_file.cpp)
target_include_directories(car PRIVATE src/app)
target_link_libraries(car PRIVATE core ole32 shell32 uuid)
target_link_options(car PRIVATE -municode)

enable_testing()
add_executable(core-tests tests/core_tests.cpp)
target_link_libraries(core-tests PRIVATE core)
add_test(NAME core COMMAND core-tests)
add_executable(plugin-tests tests/plugin_tests.cpp src/app/telemetry_source.cpp)
target_include_directories(plugin-tests PRIVATE src/app src/shared)
target_include_directories(plugin-tests SYSTEM PRIVATE thirdparty/scs-sdk/include)
add_test(NAME plugin COMMAND plugin-tests $<TARGET_FILE:ets2-pitwall>)
add_executable(link-tests tests/link_tests.cpp src/app/channel.cpp src/app/room.cpp)
target_include_directories(link-tests PRIVATE src/app)
target_link_libraries(link-tests PRIVATE core monocypher bcrypt ws2_32 iphlpapi)
add_test(NAME link COMMAND link-tests)
add_executable(screens-tests tests/screens_tests.cpp src/app/screens.cpp)
target_include_directories(screens-tests PRIVATE src/app)
target_link_libraries(screens-tests PRIVATE ws2_32)
add_test(NAME screens COMMAND screens-tests)
add_executable(sound-tests tests/sound_tests.cpp src/app/sound_capture.cpp)
target_include_directories(sound-tests PRIVATE src/app)
target_link_libraries(sound-tests PRIVATE core ole32 uuid)
add_test(NAME sound COMMAND sound-tests)
