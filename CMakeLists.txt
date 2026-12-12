# nhl3on3 - ReXGlue Recompiled Project
#
# SDK boilerplate lives in generated/rexglue.cmake.

cmake_minimum_required(VERSION 3.25)
project(nhl3on3 LANGUAGES CXX)

set(REXGLUE_HOST_CODEGEN "" CACHE FILEPATH "Path to host rexglue executable for cross-compilation")
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)  # compile_commands.json for clangd

# -O3 breaks the in-game scoreboard; Release uses -O2 like RelWithDebInfo, which renders correctly.
string(REPLACE "-O3" "-O2" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")

include(generated/rexglue.cmake)

# Sources
set(NHL3ON3_SOURCES
    src/main.cpp
    src/kernel_stubs.cpp
    # --- online play (ported from startupandhold/3on3ArcadeRecomp, MIT) ---
    src/nhl3on3_net.cpp
    src/nhl3on3_lockstep_relay.cpp
    src/nhl3on3_dist_trace.cpp
    src/nhl3on3_team_lobby.cpp
    src/nhl3on3_roster.cpp
    src/nhl3on3_guest_log.cpp
    # --- front-end mod and saved options (also from 3on3ArcadeRecomp) ---
    src/nhl3on3_ui.cpp
    src/nhl3on3_ui_patch.cpp
    src/nhl3on3_settings.cpp
    src/nhl3on3_video_settings.cpp
    src/nhl3on3_boot_key.cpp
    src/nhl3on3_frame_rate.cpp
    src/nhl3on3_request_wait.cpp
    src/nhl3on3_gpu_wait.cpp
    src/nhl3on3_achievements.cpp
    src/nhl3on3_crash.cpp
    src/nhl3on3_overlay.cpp
    src/nhl3on3_discord.cpp
    src/nhl3on3_helmets.cpp
    src/nhl3on3_jersey.cpp
    src/nhl3on3_gear.cpp
    src/nhl3on3_rw4.cpp
    src/nhl3on3_secrets.cpp
)

if(WIN32)
    add_executable(nhl3on3 WIN32 ${NHL3ON3_SOURCES})
else()
    add_executable(nhl3on3 ${NHL3ON3_SOURCES})
endif()

rexglue_setup_target(nhl3on3 GPU_PLUGINS xenos)

# Dock UI: the overlays' shared look (toasts, achievements panel, glass), shared with the other
# recomps (thirdparty/dock-ui, https://github.com/DockingOnly/dock-ui).
add_subdirectory(thirdparty/dock-ui)
target_link_libraries(nhl3on3 PRIVATE dock_ui_rex)

# Online play uses Winsock on Windows; BSD sockets are in libc on Linux.
if(WIN32)
    target_link_libraries(nhl3on3 PRIVATE ws2_32 dbghelp ole32 windowscodecs)
endif()

# Default settings, read by the runtime from the executable's folder.
add_custom_command(TARGET nhl3on3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/nhl3on3.toml
        $<TARGET_FILE_DIR:nhl3on3>/nhl3on3.toml
    VERBATIM
)
