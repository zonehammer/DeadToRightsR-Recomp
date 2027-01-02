# One Xbox 360 game, statically recompiled

cmake_minimum_required(VERSION 3.25)
project(game LANGUAGES C CXX)

# the C and C++ runtimes inside the programs: nothing to install beside them
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# the SDK: sdk/ here, two folders up inside the SDK's templates, a checkout beside this repository, else downloaded
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/sdk/cmake/XexRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/sdk)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/XexRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/../..)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../Xbox360XEX-Recomp/cmake/XexRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/../Xbox360XEX-Recomp)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../Xbox360XEXRecomp/cmake/XexRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/../Xbox360XEXRecomp)
else()
    include(FetchContent)
    FetchContent_Declare(xex_sdk GIT_REPOSITORY https://github.com/TGP482/Xbox360XEX-Recomp.git GIT_TAG main)
    FetchContent_MakeAvailable(xex_sdk)
    set(SDK ${xex_sdk_SOURCE_DIR})
endif()
include(${SDK}/cmake/XexRecomp.cmake)

file(GLOB XEX_HOST_SOURCES CONFIGURE_DEPENDS src/*/*.cpp)
list(FILTER XEX_HOST_SOURCES EXCLUDE REGEX "/src/game/")

# build.bat passes GAME_XEX and scans it with the target `symbols`
if(GAME_XEX)
    add_xex_scan(${GAME_XEX} game.toml)
endif()

# no config yet: the scan writes it, the change reconfigures
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS config/game.toml)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/config/game.toml)
    file(STRINGS config/game.toml GAME_SYMBOLS REGEX "^\\[symbols\\]")
endif()
if(NOT GAME_SYMBOLS)
    message(STATUS "config/game.toml is not written yet, run build.bat")
    return()
endif()

# the game's names and partitions, as config/game.toml has them
xex_config_value(GAME_PATH game.toml path)
xex_config_value(GAME_LIBRARY game.toml library)
xex_config_value(GAME_TITLE game.toml title_name)
xex_config_value(GAME_PARTITIONS game.toml partitions)
xex_config_list(GAME_LANGUAGES game.toml languages)
list(TRANSFORM GAME_LANGUAGES PREPEND "app::k")
list(JOIN GAME_LANGUAGES ", " GAME_LANGUAGES)
get_filename_component(GAME_XEX "${GAME_PATH}" NAME)
get_filename_component(GAME_EXE "${GAME_LIBRARY}" NAME_WLE)

# for build.bat and release.bat, and for src/common/game_info.cpp
file(WRITE ${CMAKE_BINARY_DIR}/game_exe.txt "${GAME_EXE}\n")
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/names/game_names.h @ONLY CONTENT
"#define GAME_TITLE \"${GAME_TITLE}\"
#define GAME_EXE \"${GAME_EXE}\"
#define GAME_XEX \"${GAME_XEX}\"
#define GAME_LANGUAGES ${GAME_LANGUAGES}
")

add_xex_image(${GAME_EXE} ${GAME_XEX} game.toml ${GAME_PARTITIONS} game)
target_include_directories(${GAME_EXE} PRIVATE ${CMAKE_BINARY_DIR}/names)

# the pictures of the F1 menu and the shaders go into the program as they are (.incbin)
target_compile_definitions(${GAME_EXE} PRIVATE DTR_ART_DIR="${CMAKE_CURRENT_SOURCE_DIR}/src/dtr")

# the version, from src/dtr/version.h, for the programs' properties and the launcher
file(STRINGS src/dtr/version.h DTR_VERSION REGEX "DTR_VERSION_SHOWN")
string(REGEX MATCH "([0-9]+)[.]([0-9]+)[.]([0-9]+)" DTR_VERSION "${DTR_VERSION}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/dtr/version.h)
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/names/dtr_version.h CONTENT
"#pragma once\n#define DTR_VERSION \"${DTR_VERSION}\"\n#define DTR_VERSION_SHOWN DTR_VERSION\n")
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/names/dtr_version_rc.h CONTENT
"#pragma once\n#define DTR_VER_MAJOR ${CMAKE_MATCH_1}\n#define DTR_VER_MINOR ${CMAKE_MATCH_2}\n#define DTR_VER_PATCH ${CMAKE_MATCH_3}\n#define DTR_VER_STRING \"${DTR_VERSION}\"\n")

target_sources(${GAME_EXE} PRIVATE launcher/game.rc)
set_source_files_properties(launcher/game.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/launcher/game.ico;${CMAKE_CURRENT_SOURCE_DIR}/launcher/versioninfo.rc;${CMAKE_BINARY_DIR}/names/dtr_version_rc.h")

# the launcher: the settings window that edits dtr.ini and starts the game
file(GLOB DTR_LAUNCHER_ART CONFIGURE_DEPENDS launcher/art/*)
add_executable(DTRLauncher WIN32 launcher/launcher.cpp launcher/launcher.rc)
target_compile_definitions(DTRLauncher PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN LAUNCHER_HAVE_SDL=1)
target_include_directories(DTRLauncher PRIVATE ${CMAKE_BINARY_DIR}/names src/dtr)
target_link_libraries(DTRLauncher PRIVATE SDL3::SDL3-static comctl32 comdlg32 shell32 winhttp advapi32 winmm ole32 windowscodecs uuid dxgi gdiplus gdi32 user32 bcrypt)
set_source_files_properties(launcher/launcher.rc PROPERTIES OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/launcher/game.ico;${CMAKE_CURRENT_SOURCE_DIR}/launcher/versioninfo.rc;${CMAKE_BINARY_DIR}/names/dtr_version_rc.h;${DTR_LAUNCHER_ART}")
target_link_libraries(DTRLauncher PRIVATE "-Wl,/MANIFEST:NO")   # launcher.rc carries it; after CMake's own /MANIFEST:EMBED

# Setup: one file with the programs in it (no game code), which installs the game from the player's own disc. Built on
# its own, after the rest: cmake --build <dir> --target DTRSetup
set(DTR_SETUP_FILES DTRRetribution.exe DTRLauncher.exe dxcompiler.dll dxil.dll avcodec-62.dll avutil-60.dll
    swresample-6.dll FFmpeg-LICENSE.txt LICENSE-XexRecomp.txt THIRD_PARTY.txt compiler)
add_custom_target(setup_files
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${SDK}/LICENSE ${CMAKE_BINARY_DIR}/LICENSE-XexRecomp.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${SDK}/THIRD_PARTY.txt ${CMAKE_BINARY_DIR}/THIRD_PARTY.txt
    COMMAND ${CMAKE_COMMAND} -E tar cf ${CMAKE_BINARY_DIR}/names/setup-files.zip --format=zip ${DTR_SETUP_FILES}
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR} BYPRODUCTS ${CMAKE_BINARY_DIR}/names/setup-files.zip VERBATIM)
add_dependencies(setup_files ${GAME_EXE} DTRLauncher compiler_files xex_recomp)
add_executable(DTRSetup WIN32 EXCLUDE_FROM_ALL launcher/setup.cpp launcher/setup.rc)
target_compile_definitions(DTRSetup PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_include_directories(DTRSetup PRIVATE ${CMAKE_BINARY_DIR}/names)
target_link_libraries(DTRSetup PRIVATE comctl32 comdlg32 shell32 ole32 uuid windowscodecs gdi32 user32 advapi32 "-Wl,/MANIFEST:NO")
add_dependencies(DTRSetup setup_files)
set_source_files_properties(launcher/setup.rc PROPERTIES OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/launcher/versioninfo.rc;${CMAKE_BINARY_DIR}/names/dtr_version_rc.h;${CMAKE_BINARY_DIR}/names/setup-files.zip")
