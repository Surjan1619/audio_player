# Tests for parsing Spotify JSON responses. No network needed: the responses are in tests/data/*.json.
#
# Run:
#   cmake --build build
#   ctest --test-dir build --output-on-failure
# or directly, with verbose output:
#   ./build/tests/test_models

find_package(Qt6 REQUIRED COMPONENTS Test)

qt_add_executable(test_models
    test_models.cpp
    ${CMAKE_SOURCE_DIR}/src/spotify/Models.cpp
)

target_include_directories(test_models PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_models PRIVATE Qt6::Core Qt6::Test)

# The path to the JSON samples folder is passed to the code as a macro, so the test works from any folder.
target_compile_definitions(test_models PRIVATE
    TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)

add_test(NAME test_models COMMAND test_models)

# The "main cover colour" algorithm (CoverColor::dominantColor), on drawn images.
qt_add_executable(test_cover_color
    test_cover_color.cpp
    ${CMAKE_SOURCE_DIR}/src/core/CoverColor.cpp
    ${CMAKE_SOURCE_DIR}/src/core/CoverColor.h
    ${CMAKE_SOURCE_DIR}/src/core/CachingNetworkFactory.cpp
)
target_include_directories(test_cover_color PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(test_cover_color PRIVATE Qt6::Gui Qt6::Network Qt6::Qml Qt6::Test)
add_test(NAME test_cover_color COMMAND test_cover_color)
