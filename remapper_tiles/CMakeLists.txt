cmake_minimum_required(VERSION 3.16)
project(reproject LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_BUILD_TYPE Release)

include(FetchContent)

FetchContent_Declare(
    glm
    GIT_REPOSITORY  https://github.com/g-truc/glm.git
    GIT_TAG         1.0.1
)
FetchContent_MakeAvailable(glm)

find_package(SQLite3 REQUIRED)
find_package(PkgConfig REQUIRED)

pkg_check_modules(TURBOJPEG REQUIRED IMPORTED_TARGET libturbojpeg)        

add_executable(reproject
    main.cpp
    converter.h
    converter.cpp
    defines.h
    helpers.hpp
    tile_reader.h
    timer.h
    tile_visitor.h
    tile_writer.h
)
target_link_libraries(reproject PRIVATE
    PkgConfig::TURBOJPEG
    SQLite::SQLite3
    glm::glm
)