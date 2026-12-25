# Minimum CMake version. 3.21+ is needed for the convenient Qt functions
# Qt 6.8+ is required: since that version QtNetworkAuth supports PKCE (stage 3).
#
cmake_minimum_required(VERSION 3.21)

project(surplay VERSION 0.1.0 LANGUAGES CXX)

# C++ standard: 20, without compiler extensions (plain ISO C++)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Where `cmake --install build` puts the program. By default: ~/.local, so the binary lands in
# ~/.local/bin, which Ubuntu already has in PATH: you just type `surplay` in a terminal,
# and no sudo is needed. For a system-wide install: cmake -B build -DCMAKE_INSTALL_PREFIX=/usr/local
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "$ENV{HOME}/.local" CACHE PATH "Install prefix" FORCE)
endif()
include(GNUInstallDirs)

# Without a build type CMake passes no optimisation flags at all.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Find Qt 6 and the required modules:
#   Widgets: the island window (QWidget + QPainter) and the tray icon
#   Network: HTTP requests to Spotify; NetworkAuth: OAuth 2.0 + PKCE (package qt6-networkauth-dev)
#   DBus: MPRIS (the GNOME menu and media keys)
# No Qml/Quick on purpose: the QML engine and the GPU driver took most of the memory.
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Network NetworkAuth DBus)

# Enables moc/rcc automatically and sets sensible Qt policies
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(surplay
    src/main.cpp
    src/tray/TrayIcon.h
    src/tray/TrayIcon.cpp
    src/core/Settings.h
    src/core/Settings.cpp
    src/core/TokenStore.h
    src/core/TokenStore.cpp
    src/core/LegacyMigration.h
    src/core/LegacyMigration.cpp
    src/spotify/SpotifyAuth.h
    src/spotify/SpotifyAuth.cpp
    src/spotify/SpotifyApi.h
    src/spotify/SpotifyApi.cpp
    src/spotify/Models.h
    src/spotify/Models.cpp
    src/player/PlayerController.h
    src/player/PlayerController.cpp
    src/core/CoverLoader.h
    src/core/CoverLoader.cpp
    src/core/CoverColor.h
    src/core/CoverColor.cpp
    src/core/SingleInstance.h
    src/core/SingleInstance.cpp
    src/core/UnixSignals.h
    src/core/UnixSignals.cpp
    src/island/IconPath.h
    src/island/IconPath.cpp
    src/island/Island.h
    src/island/Island.cpp
    src/island/IslandPaint.cpp
    src/island/IslandStyle.h
    src/island/Effects.h
    src/island/Effects.cpp
    src/platform/InputShape.h
    src/platform/InputShape.cpp
    src/core/Autostart.h
    src/core/Autostart.cpp
    src/platform/TopBarController.h
    src/platform/TopBarController.cpp
    src/platform/MprisService.h
    src/platform/MprisService.cpp
)

# QtKeychain: storing tokens in the system keyring (gnome-keyring / KWallet).
# Optional dependency: without it tokens live in memory only (see TokenStore.h).
# Install: sudo apt install qtkeychain-qt6-dev
find_package(Qt6Keychain QUIET)
if(Qt6Keychain_FOUND)
    message(STATUS "QtKeychain found: tokens will be stored in the system keyring")
    target_link_libraries(surplay PRIVATE qt6keychain)
    target_compile_definitions(surplay PRIVATE HAVE_QTKEYCHAIN)
else()
    message(WARNING "QtKeychain NOT found: tokens will not be kept between runs. "
                    "Install: sudo apt install qtkeychain-qt6-dev")
endif()

# src, so we can write #include "core/Settings.h".
target_include_directories(surplay PRIVATE src)

target_link_libraries(surplay PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::NetworkAuth Qt6::DBus xcb
)

# More compiler warnings: they catch bugs earlier than running the program
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(surplay PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Install: cmake --install build  →  ~/.local/bin/surplay
install(TARGETS surplay RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# Unit tests: cmake --build build && ctest --test-dir build --output-on-failure
enable_testing()
add_subdirectory(tests)
