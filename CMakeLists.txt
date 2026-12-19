cmake_minimum_required(VERSION 3.20)
project(chess)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(SDL3 REQUIRED CONFIG)
find_package(SDL3_ttf REQUIRED CONFIG)

add_executable(chess
    src/main.cpp
    src/board.cpp
    src/gui.cpp
    src/movegen.cpp
    src/eval.cpp
    src/search.cpp
)

target_include_directories(chess PRIVATE src)

target_link_libraries(chess
    PRIVATE
    SDL3::SDL3
    SDL3_ttf::SDL3_ttf
)

add_custom_command(TARGET chess POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    "$<TARGET_FILE_DIR:chess>/assets"
)

if(WIN32)
    add_custom_command(TARGET chess POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_RUNTIME_DLLS:chess> $<TARGET_FILE_DIR:chess>
        COMMAND_EXPAND_LISTS)
endif()