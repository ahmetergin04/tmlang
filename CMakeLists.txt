cmake_minimum_required(VERSION 3.16) 
project(tmlang)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

file(GLOB_RECURSE SRC CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_SOURCE_DIR}/src/*.hpp"
    "${CMAKE_SOURCE_DIR}/include/*.h"
    "${CMAKE_SOURCE_DIR}/include/*.hpp"
    "${CMAKE_SOURCE_DIR}/libs/source/*.cpp"
    "${CMAKE_SOURCE_DIR}/libs/source/*.h"
    "${CMAKE_SOURCE_DIR}/libs/source/*.hpp"
)

add_executable(${PROJECT_NAME} ${SRC})

# Header files of libraries
target_include_directories(${PROJECT_NAME} PRIVATE
    # "${CMAKE_SOURCE_DIR}/libs/source"
    "${CMAKE_SOURCE_DIR}/include"
)

# ---- GUI dependencies (debugger): GLFW + OpenGL + Dear ImGui ----
# Everything is compiled into the tmlang executable; nothing is installed or shipped separately.
# Sources are downloaded once at configure time into build/_deps.
include(FetchContent)

# GLFW: window, OpenGL context and input. Built as a static library and linked into tmlang.
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
# Linux: X11 only. It also works on Wayland desktops through XWayland and needs fewer
# dev packages. Set to ON for native Wayland (needs libwayland-dev, libxkbcommon-dev).
set(GLFW_BUILD_WAYLAND  OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw
    URL https://github.com/glfw/glfw/archive/refs/tags/3.4.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# Dear ImGui has no CMake build of its own: fetch it and compile the needed files below.
FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.92.9b.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# Read-only source view with line markers. No release tags upstream, so a commit is pinned.
FetchContent_Declare(text_editor
    URL https://github.com/goossens/ImGuiColorTextEdit/archive/17981ba721317e27b84f5c0e1db7b9c53a1cdb55.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

FetchContent_MakeAvailable(glfw imgui text_editor)

# OpenGL comes with the system: opengl32 on Windows, libGL on Linux.
# No loader (glad/glew) is needed: imgui_impl_opengl3 carries its own.
find_package(OpenGL REQUIRED)

target_sources(${PROJECT_NAME} PRIVATE
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/imgui_demo.cpp"     # ImGui::ShowDemoWindow(), handy while building the UI
    "${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp"
    "${text_editor_SOURCE_DIR}/TextEditor.cpp"
)
target_include_directories(${PROJECT_NAME} PRIVATE
    "${imgui_SOURCE_DIR}"
    "${imgui_SOURCE_DIR}/backends"
    "${text_editor_SOURCE_DIR}"
)
target_link_libraries(${PROJECT_NAME} PRIVATE glfw OpenGL::GL ${CMAKE_DL_LIBS})

# Prebuilt libraries to link
# file(GLOB PREBUILT_LIBS CONFIGURE_DEPENDS
# )
target_link_libraries(${PROJECT_NAME} PRIVATE ${PREBUILT_LIBS})

# Precompiled dynamic library dlls
# file(GLOB ALL_DLLS CONFIGURE_DEPENDS
# )

if(ALL_DLLS)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${ALL_DLLS}
                "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
        COMMAND_EXPAND_LISTS
        VERBATIM
    )
endif()

add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND "$<$<CONFIG:Release>:${CMAKE_COMMAND};-E;copy_directory_if_different;${CMAKE_SOURCE_DIR}/assets;$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets>"
    COMMAND_EXPAND_LISTS
    VERBATIM
)
 

enable_testing()

file(GLOB TEST_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/cs302-407/*.tm"
)

foreach(TEST_FILE ${TEST_FILES})
    get_filename_component(TEST_NAME ${TEST_FILE} NAME_WE)

    add_test(
        NAME ${TEST_NAME}
        COMMAND $<TARGET_FILE:${PROJECT_NAME}> ${TEST_FILE}
    )
endforeach()
