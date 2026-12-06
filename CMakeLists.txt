cmake_minimum_required(VERSION 3.24)
project(Vitsika LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.zip
)
FetchContent_MakeAvailable(raylib)

add_executable(vitsika
    src/main.cpp
    src/render/TerrainRenderer.cpp
 "src/world/RoomTemplates.h" "src/world/RoomPlacement.h" "src/world/Pathfinding.h" "src/entities/Queen.h" "src/entities/Worker.h")
target_include_directories(vitsika PRIVATE src)
target_link_libraries(vitsika PRIVATE raylib)
