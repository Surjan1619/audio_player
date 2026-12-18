# Минимальная версия CMake. 3.21+ нужна для удобных Qt-функций (qt_add_qml_module и др.)
# Qt нужен 6.8+ — с этой версии QtNetworkAuth умеет PKCE (этап 3).
#
# Предупреждения вида «The qml plugin 'qtquick2plugin' ... will not be linked» при cmake —
# безвредны: в системном Qt Ubuntu QML-плагины подгружаются при запуске, а не вкомпоновываются.
cmake_minimum_required(VERSION 3.21)

project(audio_player VERSION 0.1.0 LANGUAGES CXX)

# Стандарт C++: 20, без расширений компилятора (чистый ISO C++)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Ищем Qt 6 и нужные модули:
#   Widgets — QApplication и QSystemTrayIcon (трей)
#   Qml/Quick — движок QML для красивого UI с анимациями
#   Network — HTTP-запросы к Spotify; NetworkAuth — OAuth 2.0 + PKCE (пакет qt6-networkauth-dev)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Qml Quick Network NetworkAuth DBus)

# Включает moc/rcc автоматически и выставляет разумные политики Qt
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(audio_player
    src/main.cpp
    src/tray/TrayIcon.h
    src/tray/TrayIcon.cpp
    src/core/Settings.h
    src/core/Settings.cpp
    src/core/TokenStore.h
    src/core/TokenStore.cpp
    src/spotify/SpotifyAuth.h
    src/spotify/SpotifyAuth.cpp
    src/spotify/SpotifyApi.h
    src/spotify/SpotifyApi.cpp
    src/spotify/Models.h
    src/spotify/Models.cpp
    src/player/PlayerController.h
    src/player/PlayerController.cpp
    src/player/LibrespotProcess.h
    src/player/LibrespotProcess.cpp
    src/player/SpotifyClientProcess.h
    src/player/SpotifyClientProcess.cpp
    src/library/ListModels.h
    src/library/ListModels.cpp
    src/library/LibraryController.h
    src/library/LibraryController.cpp
    src/library/SearchController.h
    src/library/SearchController.cpp
    src/core/CachingNetworkFactory.h
    src/core/CachingNetworkFactory.cpp
    src/core/CoverColor.h
    src/core/CoverColor.cpp
    src/core/FrameMonitor.h
    src/core/FrameMonitor.cpp
    src/core/SingleInstance.h
    src/core/SingleInstance.cpp
    src/core/UnixSignals.h
    src/core/UnixSignals.cpp
    src/platform/TopBarController.h
    src/platform/TopBarController.cpp
    src/platform/MprisService.h
    src/platform/MprisService.cpp
)

# QtKeychain — хранение токенов в системном keyring (gnome-keyring / KWallet).
# Необязательная зависимость: без неё токены живут только в памяти (см. TokenStore.h).
# Поставить: sudo apt install qtkeychain-qt6-dev
find_package(Qt6Keychain QUIET)
if(Qt6Keychain_FOUND)
    message(STATUS "QtKeychain найден: токены будут храниться в системном keyring")
    target_link_libraries(audio_player PRIVATE qt6keychain)
    target_compile_definitions(audio_player PRIVATE HAVE_QTKEYCHAIN)
else()
    message(WARNING "QtKeychain НЕ найден: токены не будут сохраняться между запусками. "
                    "Поставь: sudo apt install qtkeychain-qt6-dev")
endif()

# QML-модуль: QML-файлы упаковываются прямо в бинарник (ресурсы Qt).
# В C++ модуль загружается по имени: engine.loadFromModule("AudioPlayer", "Main")
# Theme.qml — синглтон (pragma Singleton); CMake об этом нужно сказать отдельно.
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(audio_player
    URI AudioPlayer
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/Icon.qml
        qml/IconButton.qml
        qml/SeekBar.qml
        qml/CoverImage.qml
        qml/CrossfadeCover.qml
        qml/Equalizer.qml
        qml/Sidebar.qml
        qml/PlayerBar.qml
        qml/HomePage.qml
        qml/LibraryPage.qml
        qml/PlaylistPage.qml
        qml/SearchPage.qml
        qml/PlaceholderPage.qml
        qml/StatusPage.qml
        qml/LoginPage.qml
        qml/TopBar.qml
)

# src — чтобы писать #include "core/Settings.h".
# Папки с классами для QML (QML_ELEMENT) добавляем отдельно: сгенерированный Qt код
# регистрации типов подключает их заголовки просто по имени, например <SpotifyAuth.h>.
target_include_directories(audio_player PRIVATE
    src
    src/spotify
    src/player
    src/library
    src/platform
    src/core
)

target_link_libraries(audio_player PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::Network Qt6::NetworkAuth Qt6::DBus xcb
)

# Побольше предупреждений компилятора — они ловят ошибки раньше, чем запуск
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(audio_player PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Юнит-тесты: cmake --build build && ctest --test-dir build --output-on-failure
enable_testing()
add_subdirectory(tests)
