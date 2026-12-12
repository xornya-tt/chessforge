cmake_minimum_required(VERSION 3.16)
project(ChessForge3D VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

# Everything except the SDL user interface: rules, Chess960, engine, game record, analysis, lessons, texts.
set(CHESSFORGE_CORE_SOURCES
    src/chess.cpp
    src/engine.cpp
    src/game.cpp
    src/analysis.cpp
    src/lessons.cpp
    src/lesson_texts.cpp
    src/font.cpp
    src/i18n.cpp
)

option(CHESSFORGE_BUILD_TESTS "Build the standalone regression tests (rules, Chess960, analysis, lessons, translations, button mapping, 3D pieces)" OFF)

if(NOT CHESSFORGE_BUILD_TESTS_ONLY)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)

    add_executable(chessforge3d
        src/main.cpp
        ${CHESSFORGE_CORE_SOURCES}
        src/input_map.cpp
        src/pieces3d.cpp
    )
    target_include_directories(chessforge3d PRIVATE src)
    target_link_libraries(chessforge3d PRIVATE PkgConfig::SDL2 Threads::Threads)
    target_compile_options(chessforge3d PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
    install(TARGETS chessforge3d RUNTIME DESTINATION bin)
endif()

if(CHESSFORGE_BUILD_TESTS)
    add_executable(chess_rules_tests tests/chess_tests.cpp src/chess.cpp)
    add_executable(feature_tests tests/feature_tests.cpp ${CHESSFORGE_CORE_SOURCES})
    # A tiny UCI engine so that the Stockfish connection can be tested without Stockfish.
    add_executable(fake_uci tests/fake_uci.cpp src/chess.cpp src/engine.cpp)
    add_executable(ui_tests tests/ui_tests.cpp ${CHESSFORGE_CORE_SOURCES} src/input_map.cpp src/pieces3d.cpp)
    foreach(target chess_rules_tests feature_tests fake_uci ui_tests)
        target_include_directories(${target} PRIVATE src)
        target_link_libraries(${target} PRIVATE Threads::Threads)
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
    endforeach()
endif()
