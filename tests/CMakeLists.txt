# Тесты разбора JSON-ответов Spotify. Сеть не нужна: ответы лежат в tests/data/*.json.
#
# Запуск:
#   cmake --build build
#   ctest --test-dir build --output-on-failure
# или напрямую, с подробным выводом:
#   ./build/tests/test_models

find_package(Qt6 REQUIRED COMPONENTS Test)

qt_add_executable(test_models
    test_models.cpp
    ${CMAKE_SOURCE_DIR}/src/spotify/Models.cpp
)

target_include_directories(test_models PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_models PRIVATE Qt6::Core Qt6::Test)

# Путь к папке с JSON-примерами передаём в код как макрос, чтобы тест работал из любой папки.
target_compile_definitions(test_models PRIVATE
    TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)

add_test(NAME test_models COMMAND test_models)

# Алгоритм «главного цвета обложки» (CoverColor::dominantColor) — на нарисованных картинках.
qt_add_executable(test_cover_color
    test_cover_color.cpp
    ${CMAKE_SOURCE_DIR}/src/core/CoverColor.cpp
    ${CMAKE_SOURCE_DIR}/src/core/CoverColor.h
    ${CMAKE_SOURCE_DIR}/src/core/CachingNetworkFactory.cpp
)
target_include_directories(test_cover_color PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(test_cover_color PRIVATE Qt6::Gui Qt6::Network Qt6::Qml Qt6::Test)
add_test(NAME test_cover_color COMMAND test_cover_color)
