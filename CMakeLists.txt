cmake_minimum_required(VERSION 3.24)
project(Arena LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive-)
endif()

# Game rules shared by both programs. Must never depend on graphics or sockets.
add_library(sim STATIC src/sim/tick.cpp)
target_include_directories(sim PUBLIC src/sim/include)

add_executable(client src/client/main.cpp)
target_link_libraries(client PRIVATE sim)

add_executable(server src/server/main.cpp)
target_link_libraries(server PRIVATE sim)
