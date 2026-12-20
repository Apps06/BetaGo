cmake_minimum_required(VERSION 3.16)
project(go_engine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options($<$<CONFIG:Release>:/O2>)
else()
    set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native")
    set(CMAKE_CXX_FLAGS_DEBUG "-g -O0 -fsanitize=address,undefined")
endif()

include_directories(include)

add_executable(go_engine
    src/main.cpp
    src/config.cpp
    src/board.cpp
    src/rules.cpp
    src/game.cpp
    src/mcts.cpp
    src/mcts_uct.cpp
    src/mcts_rave.cpp
    src/alpha_beta.cpp
    src/server.cpp
)

if(WIN32)
    target_link_libraries(go_engine PRIVATE ws2_32)
endif()
add_executable(go_benchmark
    src/benchmark.cpp
    src/config.cpp
    src/board.cpp
    src/rules.cpp
    src/game.cpp
    src/mcts.cpp
    src/mcts_uct.cpp
    src/mcts_rave.cpp
    src/alpha_beta.cpp
)

add_custom_command(TARGET go_engine POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_SOURCE_DIR}/config $<TARGET_FILE_DIR:go_engine>/config
)