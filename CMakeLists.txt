cmake_minimum_required(VERSION 3.24)
project(ChemLab VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(CHEMLAB_BUILD_TESTS "Build the chemistry library tests" ON)
option(CHEMLAB_BUILD_EXTENSION "Build the Godot extension that wraps the chemistry library" OFF)

if(CHEMLAB_BUILD_TESTS)
  enable_testing()
endif()

add_subdirectory(core)
if(CHEMLAB_BUILD_EXTENSION)
  add_subdirectory(extension)
endif()
