cmake_minimum_required(VERSION 3.16)
project(ChessForge3D VERSION 3.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
find_package(Threads REQUIRED)

add_executable(chessforge3d
    src/main.cpp
    src/chess.cpp
    src/engine.cpp
)

target_include_directories(chessforge3d PRIVATE src)
target_link_libraries(chessforge3d PRIVATE PkgConfig::SDL2 Threads::Threads)
target_compile_options(chessforge3d PRIVATE -Wall -Wextra -Wpedantic -Wconversion)

option(CHESSFORGE_BUILD_TESTS "Build the standalone chess-rule regression test" OFF)
if(CHESSFORGE_BUILD_TESTS)
    add_executable(chess_rules_tests
        tests/chess_tests.cpp
        src/chess.cpp
        src/engine.cpp
        src/analysis.cpp
        src/lessons.cpp
    )
    target_include_directories(chess_rules_tests PRIVATE src)
    target_compile_options(chess_rules_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()

install(TARGETS chessforge3d RUNTIME DESTINATION bin)



