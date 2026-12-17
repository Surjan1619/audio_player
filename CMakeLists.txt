# Минимальная версия CMake. 3.21+ нужна для удобных Qt-функций (qt_add_qml_module и др.)
cmake_minimum_required(VERSION 3.21)

project(audio_player VERSION 0.1.0 LANGUAGES CXX)

# Стандарт C++: 20, без расширений компилятора (чистый ISO C++)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Ищем Qt 6 и нужные модули:
#   Widgets — QApplication и QSystemTrayIcon (трей)
#   Qml/Quick — движок QML для красивого UI с анимациями
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Qml Quick)

# Включает moc/rcc автоматически и выставляет разумные политики Qt
qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(audio_player
    src/main.cpp
    src/tray/TrayIcon.h
    src/tray/TrayIcon.cpp
)

# QML-модуль: QML-файлы упаковываются прямо в бинарник (ресурсы Qt).
# В C++ модуль загружается по имени: engine.loadFromModule("AudioPlayer", "Main")
qt_add_qml_module(audio_player
    URI AudioPlayer
    VERSION 1.0
    QML_FILES
        qml/Main.qml
)

target_include_directories(audio_player PRIVATE src)

target_link_libraries(audio_player PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick
)

# Побольше предупреждений компилятора — они ловят ошибки раньше, чем запуск
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(audio_player PRIVATE -Wall -Wextra -Wpedantic)
endif()
