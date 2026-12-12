cmake_minimum_required(VERSION 3.20)
project(Capturer LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR "Capturer requires Windows (Media Foundation / Direct3D 11).")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(capturer)
add_subdirectory(renderer)
add_subdirectory(tool)
