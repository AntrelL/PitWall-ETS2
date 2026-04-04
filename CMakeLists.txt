cmake_minimum_required(VERSION 3.20)
project(PitWall-ETS2 VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(WEBVIEW2_DIR "${CMAKE_SOURCE_DIR}/thirdparty/webview2")
set(SCSSDK_DIR   "${CMAKE_SOURCE_DIR}/thirdparty/scs-sdk")

# ── Plugin DLL ────────────────────────────────────────────────────────────────
add_library(ets2-pitwall SHARED src/plugin/plugin.cpp)
set_target_properties(ets2-pitwall PROPERTIES
    OUTPUT_NAME "ets2-pitwall"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)
target_include_directories(ets2-pitwall PRIVATE
    "${SCSSDK_DIR}"
    "${CMAKE_SOURCE_DIR}/src/plugin"
)
if(MSVC)
    target_compile_options(ets2-pitwall PRIVATE /W3 /utf-8)
endif()

# ── Embed plugin DLL into a C++ source file ───────────────────────────────────
set(PLUGIN_DATA_CPP "${CMAKE_BINARY_DIR}/plugin_data.cpp")

add_custom_command(
    OUTPUT  "${PLUGIN_DATA_CPP}"
    COMMAND "${CMAKE_COMMAND}"
            "-DINPUT_FILE=$<TARGET_FILE:ets2-pitwall>"
            "-DOUTPUT_FILE=${PLUGIN_DATA_CPP}"
            -DSYMBOL_NAME=PLUGIN_DLL
            -P "${CMAKE_SOURCE_DIR}/cmake/embed_binary.cmake"
    DEPENDS "$<TARGET_FILE:ets2-pitwall>"
    COMMENT "Embedding ets2-pitwall.dll into plugin_data.cpp"
    VERBATIM
)

set_source_files_properties("${PLUGIN_DATA_CPP}" PROPERTIES GENERATED TRUE)

# ── Main executable ───────────────────────────────────────────────────────────
add_executable(PitWall-ETS2 WIN32
    src/main.cpp
    "${PLUGIN_DATA_CPP}"
)

add_dependencies(PitWall-ETS2 ets2-pitwall)

target_include_directories(PitWall-ETS2 PRIVATE
    "${WEBVIEW2_DIR}/include"
    "${CMAKE_SOURCE_DIR}/src/plugin"
    "${CMAKE_BINARY_DIR}"
)

target_link_libraries(PitWall-ETS2 PRIVATE
    "${WEBVIEW2_DIR}/lib/x64/WebView2LoaderStatic.lib"
    shlwapi ole32 oleaut32 version comdlg32
)

if(MSVC)
    target_compile_options(PitWall-ETS2 PRIVATE /W4 /utf-8)
    set_target_properties(PitWall-ETS2 PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS")
endif()
