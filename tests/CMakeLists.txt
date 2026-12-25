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

# The "main cover colour" algorithm (dominantColor), on drawn images.
qt_add_executable(test_cover_color
    test_cover_color.cpp
    ${CMAKE_SOURCE_DIR}/src/core/CoverColor.cpp
)
target_include_directories(test_cover_color PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/src/core)
target_link_libraries(test_cover_color PRIVATE Qt6::Gui Qt6::Test)
add_test(NAME test_cover_color COMMAND test_cover_color)

# The island: views, hovering, clicks, dragging and hiding, without a real screen.
qt_add_executable(test_island
    test_island.cpp
    ${CMAKE_SOURCE_DIR}/src/island/Island.h
    ${CMAKE_SOURCE_DIR}/src/island/Island.cpp
    ${CMAKE_SOURCE_DIR}/src/island/IslandPaint.cpp
    ${CMAKE_SOURCE_DIR}/src/island/Effects.cpp
    ${CMAKE_SOURCE_DIR}/src/island/IconPath.cpp
    ${CMAKE_SOURCE_DIR}/src/platform/InputShape.cpp
    ${CMAKE_SOURCE_DIR}/src/core/CoverColor.cpp
    ${CMAKE_SOURCE_DIR}/src/platform/TopBarController.h
    ${CMAKE_SOURCE_DIR}/src/platform/TopBarController.cpp
)
target_include_directories(test_island PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_island PRIVATE Qt6::Widgets Qt6::Test xcb)
# The tests wait for real animations, so each one is registered separately: `ctest -j` runs them
# side by side. Every test keeps its settings in its own folder.
foreach(name windowKeepsItsSize glowAtAnySize likeCoverQueueAndSleep wheelSeeksOverTheProgressBar noFramesWhenPausedOrHidden
             peeksOnTrackChange opensOnlyOnTheCapsule buttons dragMovesAndIsRemembered
             staysOnScreenAndSnapsToTop hidesWhenThrownUp loginPrompt)
    add_test(NAME island_${name} COMMAND test_island ${name})
    set_tests_properties(island_${name} PROPERTIES
        ENVIRONMENT "XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/config-${name}")
endforeach()

# Login, polling and commands against a fake Spotify on this computer.
# Built without HAVE_QTKEYCHAIN on purpose: the real keyring must not be touched.
qt_add_executable(test_session test_session.cpp)
foreach(name core/Settings core/TokenStore player/PlayerController spotify/Models spotify/SpotifyApi
             spotify/SpotifyAuth)
    target_sources(test_session PRIVATE ${CMAKE_SOURCE_DIR}/src/${name}.cpp ${CMAKE_SOURCE_DIR}/src/${name}.h)
endforeach()
target_include_directories(test_session PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_session PRIVATE Qt6::Gui Qt6::Network Qt6::NetworkAuth Qt6::Test)
target_compile_definitions(test_session PRIVATE TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
foreach(name likeAndQueue sleepAtTheEndOfTheTrack loginShowsTheTrack commands playWithoutActiveDevice rateLimitStopsRequests
             restoresSessionQuietly networkFailureKeepsTheToken revokedTokenAsksToLogIn neverLoggedIn)
    add_test(NAME session_${name} COMMAND test_session ${name})
    set_tests_properties(session_${name} PROPERTIES
        ENVIRONMENT "XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/config-session-${name}")
endforeach()
